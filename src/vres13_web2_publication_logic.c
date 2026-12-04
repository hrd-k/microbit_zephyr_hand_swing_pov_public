#include "vres13_web2_publication_logic.h"

static bool same(const struct vres13_identity *a,
	const struct vres13_identity *b)
{
	return vres13_identity_equal(a, b);
}

enum vres13_web2_admission_action vres13_web2_admission_decide(
	uint32_t last_sequence, bool pending, uint32_t sequence)
{
	if (sequence <= last_sequence) return VRES13_WEB2_ADMIT_STALE;
	if (pending) return VRES13_WEB2_ADMIT_BUSY;
	return VRES13_WEB2_ADMIT;
}

struct vres13_web2_submit_outcome vres13_web2_submit_candidate(
	struct vres13_publication_state *state,
	const struct vres13_publication_controller_snapshot *snapshot,
	const struct vres13_identity *logical, uint32_t epoch)
{
	struct vres13_web2_submit_outcome out = {
		.status = VRES13_WEB2_SUBMIT_REJECTED,
		.reason = VRES13_WEB2_SUBMIT_STATE
	};
	if (state == NULL || snapshot == NULL || logical == NULL || epoch == 0U)
		return out;
	if (!snapshot->mailbox_valid) {
		enum vres13_publication_bootstrap_status status =
			vres13_publication_bootstrap_web2_candidate(state, logical,
				epoch, &out.identity);
		out.reason = VRES13_WEB2_SUBMIT_FIRST_BOOTSTRAP;
		if (status == VRES13_PUBLICATION_BOOTSTRAP_OK)
			out.status = VRES13_WEB2_SUBMIT_OK;
		else if (status == VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED) {
			out.status = VRES13_WEB2_SUBMIT_RETRY;
			out.reason = VRES13_WEB2_SUBMIT_SYNC_CHANGED;
		} else if (status == VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED) {
			out.status = VRES13_WEB2_SUBMIT_EXHAUSTED;
			out.reason = VRES13_WEB2_SUBMIT_CAPACITY;
		}
		return out;
	}
	out.identity = *logical;
	out.identity.request_generation = snapshot->mailbox.request_generation + 1U;
	out.identity.sync_epoch = epoch;
	if (snapshot->mailbox.request_generation == UINT32_MAX) {
		out.status = VRES13_WEB2_SUBMIT_EXHAUSTED;
		out.reason = VRES13_WEB2_SUBMIT_CAPACITY;
		return out;
	}
	out.reason = VRES13_WEB2_SUBMIT_ORDINARY;
	{
		enum vres13_runtime_status status =
			vres13_publication_submit_candidate(state, &out.identity);
		out.status = status == VRES13_RUNTIME_OK ? VRES13_WEB2_SUBMIT_OK :
			status == VRES13_RUNTIME_EXHAUSTED ?
			VRES13_WEB2_SUBMIT_EXHAUSTED : VRES13_WEB2_SUBMIT_REJECTED;
		if (status == VRES13_RUNTIME_EXHAUSTED)
			out.reason = VRES13_WEB2_SUBMIT_CAPACITY;
		else if (status != VRES13_RUNTIME_OK) {
			struct vres13_publication_controller_snapshot after;
			vres13_publication_get_controller_snapshot(state, &after);
			if (!after.running || !after.synchronized || !after.sync_ok ||
			    after.accepted_sync_epoch != epoch) {
				out.status = VRES13_WEB2_SUBMIT_RETRY;
				out.reason = VRES13_WEB2_SUBMIT_SYNC_CHANGED;
			} else {
				out.reason = VRES13_WEB2_SUBMIT_STATE;
			}
		}
	}
	return out;
}

const char *vres13_web2_submit_status_string(enum vres13_web2_submit_status status)
{
	static const char *const names[] = { "OK", "RETRY", "REJECTED", "EXHAUSTED" };
	return status < (sizeof(names) / sizeof(names[0])) ? names[status] : "INVALID";
}

const char *vres13_web2_submit_reason_string(enum vres13_web2_submit_reason reason)
{
	static const char *const names[] = {
		"first_bootstrap", "ordinary", "sync_changed", "state", "capacity"
	};
	return reason < (sizeof(names) / sizeof(names[0])) ? names[reason] : "invalid";
}

struct vres13_web2_pipeline_decision vres13_web2_pipeline_decide(
	const struct vres13_publication_controller_snapshot *s,
	bool pending, bool submitted, const struct vres13_identity *identity)
{
	struct vres13_web2_pipeline_decision d = {
		.action = VRES13_WEB2_PIPELINE_WAIT,
		.reason = VRES13_WEB2_BLOCK_NONE
	};
	if (s == NULL || identity == NULL) {
		d.action = VRES13_WEB2_PIPELINE_FAULT;
		d.reason = VRES13_WEB2_BLOCK_FAILED_CLOSED;
		return d;
	}
	if (!pending) { d.reason = VRES13_WEB2_BLOCK_NO_PENDING; return d; }
	if (s->failed_closed) {
		d.action = VRES13_WEB2_PIPELINE_FAULT;
		d.reason = VRES13_WEB2_BLOCK_FAILED_CLOSED;
		return d;
	}
	if (submitted && s->active_valid && same(&s->active.identity, identity)) {
		d.action = VRES13_WEB2_PIPELINE_PUBLISHED;
		return d;
	}
	if (submitted && (!s->running || !s->synchronized || !s->sync_ok ||
	    s->accepted_sync_epoch != identity->sync_epoch)) {
		d.action = VRES13_WEB2_PIPELINE_RETRY_EPOCH;
		d.reason = VRES13_WEB2_BLOCK_NOT_SYNCHRONIZED;
		return d;
	}
	if (!submitted) {
		if (s->running && s->synchronized && s->sync_ok &&
		    s->accepted_sync_epoch != 0U)
			d.action = VRES13_WEB2_PIPELINE_SUBMIT;
		else d.reason = VRES13_WEB2_BLOCK_NOT_SYNCHRONIZED;
		return d;
	}
	if (!s->staged_candidate_valid || !same(&s->staged_candidate, identity)) {
		d.reason = VRES13_WEB2_BLOCK_COMPILER;
		return d;
	}
	if (!s->blank_candidate_valid || !same(&s->blank_candidate, identity)) {
		d.action = VRES13_WEB2_PIPELINE_QUALIFIED_BLANK;
		d.reason = VRES13_WEB2_BLOCK_BLANK;
		return d;
	}
	d.reason = s->active_valid ? VRES13_WEB2_BLOCK_ACTIVE_MISMATCH :
		VRES13_WEB2_BLOCK_BOUNDARY;
	return d;
}

const char *vres13_web2_pipeline_reason_string(
	enum vres13_web2_pipeline_reason reason)
{
	static const char *const names[] = {
		"none", "no_pending", "not_synchronized", "compiler",
		"qualified_blank", "full_cycle_boundary", "active_mismatch",
		"failed_closed"
	};
	return reason < (sizeof(names) / sizeof(names[0])) ? names[reason] : "invalid";
}
