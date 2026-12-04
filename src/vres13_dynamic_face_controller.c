#include "vres13_dynamic_face_controller.h"

#include <limits.h>
#include <string.h>

static const uint16_t frame_bitmap[VRES13_WIDTH] = {
	0x1fffU, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U,
	0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1001U, 0x1fffU
};
static const uint16_t robot_bitmap[VRES13_WIDTH] = {
	0x07fcU, 0x0ffeU, 0x1c07U, 0x1803U, 0x1b9bU, 0x1bdbU, 0x1adbU, 0x1bc3U,
	0x1bc3U, 0x1adbU, 0x1bdbU, 0x1b9bU, 0x1803U, 0x1c07U, 0x0ffeU, 0x07fcU
};

static struct vres13_identity make_identity(
	enum vres13_dynamic_face_logical_frame logical, uint32_t frame_generation,
	uint32_t request_generation, uint32_t sync_epoch)
{
	struct vres13_identity id = vres13_runtime_boot_identity();
	id.frame_or_step = (uint32_t)logical;
	id.frame_generation = frame_generation;
	id.request_generation = request_generation;
	id.sync_epoch = sync_epoch;
	memcpy(id.bitmap, logical == VRES13_DYNAMIC_FACE_FRAME ? frame_bitmap :
		robot_bitmap, sizeof(id.bitmap));
	return id;
}

static bool exact_canonical(const struct vres13_identity *id,
	enum vres13_dynamic_face_logical_frame logical, uint32_t frame_generation)
{
	struct vres13_identity expected = make_identity(logical, frame_generation,
		id->request_generation, id->sync_epoch);
	return vres13_identity_equal(id, &expected);
}

static enum vres13_dynamic_face_status fault(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p)
{
	vres13_publication_fail_closed(p);
	c->faulted = true;
	c->held_cycles = 0U;
	c->pending_valid = false;
	return VRES13_DYNAMIC_FACE_FAULT;
}

static enum vres13_dynamic_face_status exhausted(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p)
{
	vres13_publication_fail_closed(p);
	c->faulted = true;
	c->held_cycles = 0U;
	c->pending_valid = false;
	return VRES13_DYNAMIC_FACE_EXHAUSTED;
}

void vres13_dynamic_face_init(struct vres13_dynamic_face_controller *c,
	uint64_t runtime_instance_id)
{
	if (c == NULL) return;
	memset(c, 0, sizeof(*c));
	c->runtime_instance_id = runtime_instance_id;
	c->next_request_generation = 1U;
	c->expected_next = VRES13_DYNAMIC_FACE_FRAME;
}

static enum vres13_dynamic_face_status submit(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p,
	enum vres13_dynamic_face_logical_frame logical, uint32_t frame_generation,
	uint32_t epoch)
{
	enum vres13_runtime_status status;

	if (c->next_request_generation == UINT32_MAX)
		return exhausted(c, p);
	c->pending = make_identity(logical, frame_generation,
		c->next_request_generation, epoch);
	status = vres13_publication_submit_candidate(p, &c->pending);
	if (status != VRES13_RUNTIME_OK) {
		if (status == VRES13_RUNTIME_EXHAUSTED) {
			return exhausted(c, p);
		}
		return fault(c, p);
	}
	c->pending_valid = true;
	++c->next_request_generation;
	return VRES13_DYNAMIC_FACE_REQUESTED;
}

enum vres13_dynamic_face_status vres13_dynamic_face_start(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p)
{
	if (c == NULL || p == NULL || c->runtime_instance_id == 0U ||
	    c->pending_valid || c->published_valid || c->faulted)
		return VRES13_DYNAMIC_FACE_FAULT;
	{
		enum vres13_dynamic_face_status status = submit(c, p,
			VRES13_DYNAMIC_FACE_FRAME, 1U, 1U);
		if (status == VRES13_DYNAMIC_FACE_REQUESTED) {
			struct vres13_publication_controller_snapshot snapshot;
			c->frame_generation = 1U;
			vres13_publication_get_controller_snapshot(p, &snapshot);
			c->observed_stop_sequence = snapshot.stop_sequence;
		}
		return status;
	}
}

enum vres13_dynamic_face_status vres13_dynamic_face_bootstrap_start(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p, uint32_t accepted_sync_epoch)
{
	struct vres13_identity logical;
	struct vres13_identity candidate;
	enum vres13_publication_bootstrap_status status;

	if (c == NULL || p == NULL || c->runtime_instance_id == 0U ||
	    accepted_sync_epoch == 0U || c->pending_valid || c->published_valid ||
	    c->pending_reissue || c->recovery_needed || c->stopped || c->faulted ||
	    c->frame_generation != 0U || c->next_request_generation != 1U)
		return VRES13_DYNAMIC_FACE_FAULT;
	logical = make_identity(VRES13_DYNAMIC_FACE_FRAME, 1U, 0U, 0U);
	status = vres13_publication_bootstrap_candidate(p, &logical,
		c->runtime_instance_id, accepted_sync_epoch, &candidate);
	if (status == VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED)
		return VRES13_DYNAMIC_FACE_SYNC_CHANGED;
	if (status == VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED)
		return exhausted(c, p);
	if (status != VRES13_PUBLICATION_BOOTSTRAP_OK)
		return fault(c, p);
	if (!exact_canonical(&candidate, VRES13_DYNAMIC_FACE_FRAME, 1U) ||
	    candidate.sync_epoch != accepted_sync_epoch ||
	    candidate.request_generation == UINT32_MAX)
		return fault(c, p);
	c->pending = candidate;
	c->pending_valid = true;
	c->frame_generation = 1U;
	c->next_request_generation = candidate.request_generation + 1U;
	{
		struct vres13_publication_controller_snapshot snapshot;
		vres13_publication_get_controller_snapshot(p, &snapshot);
		c->observed_stop_sequence = snapshot.stop_sequence;
	}
	return VRES13_DYNAMIC_FACE_REQUESTED;
}

enum vres13_dynamic_face_status vres13_dynamic_face_update(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p)
{
	struct vres13_publication_controller_snapshot s;
	enum vres13_dynamic_face_logical_frame logical;
	bool publication_changed = false;
	bool lifecycle_interrupted;

	if (c == NULL || p == NULL || c->faulted) return VRES13_DYNAMIC_FACE_FAULT;
	vres13_publication_get_controller_snapshot(p, &s);
	if (s.failed_closed) return fault(c, p);
	lifecycle_interrupted = s.stop_sequence != c->observed_stop_sequence;
	c->observed_stop_sequence = s.stop_sequence;
	/* Reconcile a matching atomic publication before lifecycle state.  STOP may
	 * arrive immediately after the swap; recovery must then replay the newly
	 * published frame, never the older controller snapshot. */
	if (s.active_valid && s.active.publication_sequence != c->publication_sequence) {
		if (!c->pending_valid ||
		    !vres13_identity_equal(&s.active.identity, &c->pending) ||
		    s.active.runtime_instance_id != c->runtime_instance_id ||
		    s.active.boundary_sequence == 0U) return fault(c, p);
		logical = (enum vres13_dynamic_face_logical_frame)c->pending.frame_or_step;
		if (!exact_canonical(&c->pending, logical,
			c->pending.frame_generation)) return fault(c, p);
		c->published = c->pending;
		c->published_valid = true;
		c->publication_sequence = s.active.publication_sequence;
		c->accepted_boundary_sequence = s.active.boundary_sequence;
		c->held_cycles = 0U;
		c->pending_valid = false;
		if (!c->pending_reissue) {
			c->frame_generation = c->published.frame_generation;
			c->expected_next = logical == VRES13_DYNAMIC_FACE_FRAME ?
				VRES13_DYNAMIC_FACE_ROBOT_FACE : VRES13_DYNAMIC_FACE_FRAME;
		}
		c->pending_reissue = false;
		c->recovery_needed = false;
		publication_changed = true;
	}
	if (c->published_valid && (!s.active_valid ||
	    s.active.publication_sequence != c->publication_sequence ||
	    !vres13_identity_equal(&s.active.identity, &c->published)))
		return fault(c, p);
	if (lifecycle_interrupted || !s.running || !s.synchronized) {
		c->held_cycles = 0U;
		c->stopped = true;
		c->recovery_needed = c->published_valid || c->pending_valid;
		if (c->pending_valid) c->pending_reissue = true;
		return c->recovery_needed ? VRES13_DYNAMIC_FACE_RECOVERY_NEEDED :
			VRES13_DYNAMIC_FACE_NO_CHANGE;
	}
	if (c->stopped) return VRES13_DYNAMIC_FACE_RECOVERY_NEEDED;
	if (s.mailbox_valid && c->pending_valid &&
	    !vres13_identity_equal(&s.mailbox, &c->pending)) return fault(c, p);
	if (s.mailbox_valid && !c->pending_valid && c->published_valid &&
	    !vres13_identity_equal(&s.mailbox, &c->published)) return fault(c, p);
	if (publication_changed) return VRES13_DYNAMIC_FACE_OK;
	if (!c->published_valid || c->pending_valid || !s.boundary_valid ||
	    !s.boundary.qualified ||
	    s.boundary.runtime_instance_id != c->runtime_instance_id ||
	    s.boundary.sync_epoch != c->published.sync_epoch ||
	    s.boundary.qualifier_policy_id != s.active.qualifier_policy_id ||
	    s.boundary.boundary_sequence <= c->accepted_boundary_sequence)
		return VRES13_DYNAMIC_FACE_NO_CHANGE;
	c->accepted_boundary_sequence = s.boundary.boundary_sequence;
	if (c->held_cycles == UINT32_MAX) return fault(c, p);
	++c->held_cycles;
	if (c->held_cycles < VRES13_DYNAMIC_FACE_HOLD_FULL_CYCLES)
		return VRES13_DYNAMIC_FACE_OK;
	if (c->frame_generation == UINT32_MAX) {
		return exhausted(c, p);
	}
	return submit(c, p, c->expected_next, c->frame_generation + 1U,
		c->published.sync_epoch);
}

enum vres13_dynamic_face_status vres13_dynamic_face_resume(
	struct vres13_dynamic_face_controller *c,
	struct vres13_publication_state *p, uint32_t epoch)
{
	struct vres13_identity replay;
	enum vres13_runtime_status status;
	enum vres13_dynamic_face_status dynamic_status;

	if (c == NULL || p == NULL || c->faulted ||
	    !c->recovery_needed || !c->stopped)
		return VRES13_DYNAMIC_FACE_FAULT;
	if (!c->published_valid) {
		/* No certified ACTIVE exists to replay. Retire the stopped initial
		 * transaction by issuing the same canonical logical FRAME as a fresh
		 * ordinary monotonic request in the accepted epoch. */
		c->pending_valid = false;
		dynamic_status = submit(c, p, VRES13_DYNAMIC_FACE_FRAME, 1U, epoch);
		if (dynamic_status == VRES13_DYNAMIC_FACE_REQUESTED) {
			struct vres13_publication_controller_snapshot snapshot;
			c->pending_reissue = false;
			c->stopped = false;
			c->recovery_needed = false;
			vres13_publication_get_controller_snapshot(p, &snapshot);
			c->observed_stop_sequence = snapshot.stop_sequence;
		}
		return dynamic_status;
	}
	status = vres13_publication_resume_active(p, &c->published,
		c->next_request_generation, epoch, &replay);
	if (status != VRES13_RUNTIME_OK) {
		if (status == VRES13_RUNTIME_EXHAUSTED) {
			return exhausted(c, p);
		}
		return VRES13_DYNAMIC_FACE_RECOVERY_NEEDED;
	}
	++c->next_request_generation;
	c->pending = replay;
	c->pending_valid = true;
	c->pending_reissue = true;
	c->stopped = false;
	{
		struct vres13_publication_controller_snapshot snapshot;
		vres13_publication_get_controller_snapshot(p, &snapshot);
		c->observed_stop_sequence = snapshot.stop_sequence;
	}
	return VRES13_DYNAMIC_FACE_REQUESTED;
}
