#ifndef VRES13_WEB2_PUBLICATION_LOGIC_H
#define VRES13_WEB2_PUBLICATION_LOGIC_H

#include "vres13_publication_state.h"

enum vres13_web2_pipeline_action {
	VRES13_WEB2_PIPELINE_WAIT = 0,
	VRES13_WEB2_PIPELINE_SUBMIT,
	VRES13_WEB2_PIPELINE_QUALIFIED_BLANK,
	VRES13_WEB2_PIPELINE_PUBLISHED,
	VRES13_WEB2_PIPELINE_RETRY_EPOCH,
	VRES13_WEB2_PIPELINE_FAULT
};

enum vres13_web2_pipeline_reason {
	VRES13_WEB2_BLOCK_NONE = 0,
	VRES13_WEB2_BLOCK_NO_PENDING,
	VRES13_WEB2_BLOCK_NOT_SYNCHRONIZED,
	VRES13_WEB2_BLOCK_COMPILER,
	VRES13_WEB2_BLOCK_BLANK,
	VRES13_WEB2_BLOCK_BOUNDARY,
	VRES13_WEB2_BLOCK_ACTIVE_MISMATCH,
	VRES13_WEB2_BLOCK_FAILED_CLOSED
};

struct vres13_web2_pipeline_decision {
	enum vres13_web2_pipeline_action action;
	enum vres13_web2_pipeline_reason reason;
};

enum vres13_web2_admission_action {
	VRES13_WEB2_ADMIT = 0,
	VRES13_WEB2_ADMIT_STALE,
	VRES13_WEB2_ADMIT_BUSY
};

enum vres13_web2_admission_action vres13_web2_admission_decide(
	uint32_t last_sequence, bool pending, uint32_t sequence);

enum vres13_web2_submit_status {
	VRES13_WEB2_SUBMIT_OK = 0,
	VRES13_WEB2_SUBMIT_RETRY,
	VRES13_WEB2_SUBMIT_REJECTED,
	VRES13_WEB2_SUBMIT_EXHAUSTED
};

enum vres13_web2_submit_reason {
	VRES13_WEB2_SUBMIT_FIRST_BOOTSTRAP = 0,
	VRES13_WEB2_SUBMIT_ORDINARY,
	VRES13_WEB2_SUBMIT_SYNC_CHANGED,
	VRES13_WEB2_SUBMIT_STATE,
	VRES13_WEB2_SUBMIT_CAPACITY
};

struct vres13_web2_submit_outcome {
	enum vres13_web2_submit_status status;
	enum vres13_web2_submit_reason reason;
	struct vres13_identity identity;
};

struct vres13_web2_submit_outcome vres13_web2_submit_candidate(
	struct vres13_publication_state *state,
	const struct vres13_publication_controller_snapshot *snapshot,
	const struct vres13_identity *logical, uint32_t accepted_sync_epoch);
const char *vres13_web2_submit_status_string(enum vres13_web2_submit_status status);
const char *vres13_web2_submit_reason_string(enum vres13_web2_submit_reason reason);

struct vres13_web2_pipeline_decision vres13_web2_pipeline_decide(
	const struct vres13_publication_controller_snapshot *snapshot,
	bool pending, bool submitted, const struct vres13_identity *identity);
const char *vres13_web2_pipeline_reason_string(
	enum vres13_web2_pipeline_reason reason);

#endif
