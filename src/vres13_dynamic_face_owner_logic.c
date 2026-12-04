#include "vres13_dynamic_face_owner_logic.h"

#include <string.h>

enum vres13_dynamic_face_blank_action vres13_dynamic_face_blank_next(
	struct vres13_dynamic_face_blank_retry *retry,
	const struct vres13_identity *pending,
	const struct vres13_publication_controller_snapshot *snapshot)
{
	if (retry == NULL || pending == NULL || snapshot == NULL)
		return VRES13_DYNAMIC_FACE_BLANK_FAULT;
	if (!snapshot->staged_candidate_valid ||
	    !vres13_identity_equal(&snapshot->staged_candidate, pending))
		return VRES13_DYNAMIC_FACE_BLANK_NONE;
	if (snapshot->blank_candidate_valid &&
	    vres13_identity_equal(&snapshot->blank_candidate, pending))
		return VRES13_DYNAMIC_FACE_BLANK_NONE;
	if (!retry->identity_valid || !vres13_identity_equal(&retry->identity, pending)) {
		retry->identity = *pending;
		retry->identity_valid = true;
		retry->failures = 0U;
	}
	return retry->failures < VRES13_DYNAMIC_FACE_BLANK_MAX_FAILURES ?
		VRES13_DYNAMIC_FACE_BLANK_ATTEMPT : VRES13_DYNAMIC_FACE_BLANK_FAULT;
}

void vres13_dynamic_face_blank_result(
	struct vres13_dynamic_face_blank_retry *retry,
	enum vres13_dynamic_face_blank_outcome outcome)
{
	if (retry == NULL) return;
	if (outcome != VRES13_DYNAMIC_FACE_BLANK_DRIVER_FAILED)
		retry->failures = 0U;
	else if (retry->failures < UINT32_MAX)
		++retry->failures;
}

enum vres13_dynamic_face_blank_outcome vres13_dynamic_face_blank_classify(
	enum vres13_dop_status begin_status, bool driver_attempted,
	int driver_result, enum vres13_dop_status complete_status,
	bool blank_record_valid, bool blank_policy_valid)
{
	if (driver_attempted && driver_result != 0)
		return VRES13_DYNAMIC_FACE_BLANK_DRIVER_FAILED;
	if (begin_status == VRES13_DOP_OK && driver_attempted &&
	    complete_status == VRES13_DOP_OK && blank_record_valid &&
	    blank_policy_valid)
		return VRES13_DYNAMIC_FACE_BLANK_SUCCEEDED;
	return VRES13_DYNAMIC_FACE_BLANK_CANCELLED;
}
