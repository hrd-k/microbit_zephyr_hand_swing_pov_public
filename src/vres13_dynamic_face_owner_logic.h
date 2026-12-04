#ifndef VRES13_DYNAMIC_FACE_OWNER_LOGIC_H
#define VRES13_DYNAMIC_FACE_OWNER_LOGIC_H

#include "vres13_publication_state.h"

#define VRES13_DYNAMIC_FACE_BLANK_MAX_FAILURES 3U

struct vres13_dynamic_face_blank_retry {
	struct vres13_identity identity;
	uint32_t failures;
	bool identity_valid;
};

enum vres13_dynamic_face_blank_action {
	VRES13_DYNAMIC_FACE_BLANK_NONE = 0,
	VRES13_DYNAMIC_FACE_BLANK_ATTEMPT,
	VRES13_DYNAMIC_FACE_BLANK_FAULT
};

enum vres13_dynamic_face_blank_outcome {
	VRES13_DYNAMIC_FACE_BLANK_SUCCEEDED = 0,
	VRES13_DYNAMIC_FACE_BLANK_CANCELLED,
	VRES13_DYNAMIC_FACE_BLANK_DRIVER_FAILED
};

enum vres13_dynamic_face_blank_action vres13_dynamic_face_blank_next(
	struct vres13_dynamic_face_blank_retry *retry,
	const struct vres13_identity *pending,
	const struct vres13_publication_controller_snapshot *snapshot);
enum vres13_dynamic_face_blank_outcome vres13_dynamic_face_blank_classify(
	enum vres13_dop_status begin_status, bool driver_attempted,
	int driver_result, enum vres13_dop_status complete_status,
	bool blank_record_valid, bool blank_policy_valid);
void vres13_dynamic_face_blank_result(
	struct vres13_dynamic_face_blank_retry *retry,
	enum vres13_dynamic_face_blank_outcome outcome);

#endif
