#include "vres13_publication_state.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
	fprintf(stderr, "CHECK failed: %s:%d: %s\n", __FILE__, __LINE__, #x); \
	exit(1); \
} } while (0)

struct fixture {
	struct vres13_publication_state s;
	struct vres13_lock_ops locks;
	uint32_t lock_depth;
	uint32_t max_lock_depth;
	uint32_t samples;
	uint32_t events;
	uint64_t now;
};

static const struct vres13_qeb_policy policy = {
	.qualifier_policy_id = 1U,
	.observation_age_enabled = true,
	.max_observation_age_us = 10000U,
	.boundary_age_enabled = true,
	.max_boundary_age_us = 10000U
};
static const uint8_t zeros[VRES13_DISPLAY_FRAME_BYTES] = { 0U };

static vres13_lock_key_t lock_control(void *context)
{
	struct fixture *f = context;
	++f->lock_depth;
	if (f->lock_depth > f->max_lock_depth) f->max_lock_depth = f->lock_depth;
	CHECK(f->lock_depth == 1U);
	return 0U;
}

static void unlock_control(void *context, vres13_lock_key_t key)
{
	struct fixture *f = context;
	(void)key;
	CHECK(f->lock_depth == 1U);
	--f->lock_depth;
}

static void init_fixture(struct fixture *f, uint64_t instance)
{
	memset(f, 0, sizeof(*f));
	f->locks.context = f;
	f->locks.lock = lock_control;
	f->locks.unlock = unlock_control;
	f->now = 100000U;
	CHECK(vres13_publication_init(&f->s, instance, 1U, &policy, &f->locks));
}

static struct vres13_identity robot(uint32_t frame, uint32_t request,
	uint32_t epoch)
{
	static const uint16_t bitmap[VRES13_WIDTH] = {
		0x07fcU, 0x0ffeU, 0x1c07U, 0x1803U,
		0x1b9bU, 0x1bdbU, 0x1adbU, 0x1bc3U,
		0x1bc3U, 0x1adbU, 0x1bdbU, 0x1b9bU,
		0x1803U, 0x1c07U, 0x0ffeU, 0x07fcU
	};
	struct vres13_identity id = vres13_runtime_boot_identity();
	memcpy(id.bitmap, bitmap, sizeof(bitmap));
	id.frame_or_step = 1U;
	id.frame_generation = frame;
	id.request_generation = request;
	id.sync_epoch = epoch;
	return id;
}

static enum vres13_publication_reason observe(struct fixture *f,
	struct vres13_qeb_observation *o)
{
	o->runtime_instance_id = f->s.runtime_instance_id;
	o->sample_sequence = ++f->samples;
	o->sample_t_us = f->now;
	return vres13_publication_observe(&f->s, o, f->now);
}

static void acquire(struct fixture *f, uint32_t epoch)
{
	struct vres13_qeb_observation o = { 0 };
	o.sync_epoch = epoch;
	o.interval_status = VRES13_QEB_INTERVAL_NONE;
	o.sync_state = VRES13_QEB_SYNC_OK;
	o.sync_transition = VRES13_QEB_SYNC_TO_OK;
	++f->now;
	CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	/* A STOP/loss recovery may require the first fresh post-transition sample
	 * before the aggregate publication lifecycle becomes running. */
	if (!f->s.running && f->s.qualifier.sync_ok) {
		memset(&o, 0, sizeof(o));
		o.sync_epoch = epoch;
		o.interval_status = VRES13_QEB_INTERVAL_NONE;
		o.sync_state = VRES13_QEB_SYNC_OK;
		++f->now;
		CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	}
}

static void stop(struct fixture *f)
{
	struct vres13_qeb_observation o = { 0 };
	o.sync_epoch = f->s.qualifier.current_epoch;
	o.interval_status = VRES13_QEB_INTERVAL_NONE;
	o.sync_state = VRES13_QEB_SYNC_OK;
	o.stop = true;
	++f->now;
	CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	CHECK(!f->s.running && !f->s.synchronized && f->s.display.stopped);
}

static enum vres13_publication_reason cycle(struct fixture *f)
{
	struct vres13_qeb_observation o = { 0 };
	o.sync_epoch = f->s.qualifier.current_epoch;
	o.interval_status = VRES13_QEB_INTERVAL_VALID;
	o.sync_state = VRES13_QEB_SYNC_OK;
	o.event = VRES13_QEB_EVENT_POS_TO_NEG;
	o.event_sequence = ++f->events;
	f->now += 100000U;
	CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	o.event = VRES13_QEB_EVENT_NEG_TO_POS;
	o.event_sequence = ++f->events;
	f->now += 100000U;
	CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	o.event = VRES13_QEB_EVENT_POS_TO_NEG;
	o.event_sequence = ++f->events;
	o.full_period_us = 200000U;
	o.period_quality = VRES13_QEB_PERIOD_CLEAN;
	f->now += 100000U;
	return observe(f, &o);
}

static void blank(struct fixture *f)
{
	struct vres13_dop_operation_token token;
	CHECK(vres13_publication_blank_begin_locked(&f->s, zeros, &token) ==
		VRES13_DOP_OK);
	CHECK(vres13_publication_blank_complete_locked(&f->s, &token, 0) ==
		VRES13_DOP_OK);
}

static void stage(struct fixture *f, const struct vres13_identity *id)
{
	CHECK(vres13_runtime_submit(&f->s.runtime, id) == VRES13_RUNTIME_OK);
	CHECK(vres13_runtime_compile_one(&f->s.runtime) == VRES13_RUNTIME_OK);
	CHECK(vres13_dop_set_candidate_desired_locked(&f->s.display, id) ==
		VRES13_DOP_OK);
	CHECK(vres13_dop_set_sync_locked(&f->s.display, id->sync_epoch) ==
		VRES13_DOP_OK);
}

static struct vres13_identity publish_frame(struct fixture *f)
{
	struct vres13_identity frame = vres13_runtime_boot_identity();
	stage(f, &frame);
	acquire(f, 1U);
	blank(f);
	CHECK(cycle(f) == VRES13_PUBLICATION_NONE);
	return frame;
}

static void reacquire(struct fixture *f, uint32_t epoch)
{
	struct vres13_qeb_observation o = { 0 };
	stop(f);
	o.sync_epoch = epoch;
	o.interval_status = VRES13_QEB_INTERVAL_NONE;
	o.sync_state = VRES13_QEB_SYNC_LOST;
	o.sync_transition = VRES13_QEB_SYNC_TO_LOST;
	++f->now;
	CHECK(observe(f, &o) == VRES13_PUBLICATION_NOT_BOUNDARY);
	acquire(f, epoch);
	CHECK(f->s.running && f->s.synchronized && f->s.qualifier.sync_ok);
}

static struct vres13_identity resume(struct fixture *f,
	const struct vres13_identity *active, uint32_t request, uint32_t epoch)
{
	struct vres13_identity replay;
	CHECK(vres13_publication_resume_active(&f->s, active, request, epoch,
		&replay) == VRES13_RUNTIME_OK);
	CHECK(replay.frame_generation == active->frame_generation);
	CHECK(replay.request_generation == request && replay.sync_epoch == epoch);
	CHECK(f->max_lock_depth == 1U && f->lock_depth == 0U);
	return replay;
}

static void verify_replay_plan(const struct fixture *f,
	const struct vres13_identity *replay)
{
	const struct vres13_plan_slot *slot =
		&f->s.runtime.ownership.slots[f->s.active_index];
	CHECK(vres13_identity_equal(&slot->identity, replay));
	CHECK(slot->validation_certified && vres13_plan_valid(&slot->plan));
	CHECK(slot->plan.forward.event_count > 0U &&
		slot->plan.reverse.event_count > 0U);
	CHECK(slot->plan.forward.event_count == slot->plan.reverse.event_count);
	CHECK(slot->plan.content_generation == replay->content_generation);
	CHECK(slot->plan.geometry_generation == replay->geometry_generation);
}

static void test_exact_resume_and_staged_retirement(bool blank_before_stop)
{
	struct fixture f;
	struct vres13_identity frame, pending, replay;
	struct vres13_publication_audit audit;
	struct vres13_dop_blank_record old_blank;
	struct vres13_qeb_record old_boundary;
	uint32_t publications;
	uint8_t pending_slot = VRES13_PLAN_SLOT_COUNT;

	init_fixture(&f, blank_before_stop ? UINT64_C(0xb001) : UINT64_C(0xb002));
	frame = publish_frame(&f);
	audit = f.s.active_audit;
	publications = f.s.diagnostics.successes;
	pending = robot(2U, 2U, 1U);
	stage(&f, &pending);
	for (uint8_t i = 0U; i < VRES13_PLAN_SLOT_COUNT; ++i)
		if (f.s.runtime.ownership.slots[i].state == VRES13_SLOT_STAGED_PENDING)
			pending_slot = i;
	CHECK(pending_slot < VRES13_PLAN_SLOT_COUNT);
	if (blank_before_stop) blank(&f);
	old_blank = f.s.display.blank_record;
	old_boundary = f.s.qualifier.record;
	reacquire(&f, 2U);
	replay = resume(&f, &frame, 3U, 2U);
	CHECK(f.s.runtime.ownership.slots[pending_slot].state == VRES13_SLOT_FREE);
	CHECK(!f.s.display.blank_record_valid && !f.s.qualifier.record_present);
	CHECK(f.s.blank_output_inhibited);
	CHECK(memcmp(&audit, &f.s.active_audit, sizeof(audit)) == 0);
	CHECK(vres13_identity_equal(&f.s.runtime.mailbox, &replay));
	CHECK(vres13_identity_equal(&f.s.runtime.ownership.desired, &replay));
	CHECK(vres13_identity_equal(&f.s.display.candidate_desired, &replay));
	CHECK(!vres13_dop_blank_preflight_locked(&f.s.display, &old_blank));
	CHECK(!vres13_qeb_record_preflight_locked(&f.s.qualifier, &old_boundary,
		&policy, f.now));
	CHECK(vres13_runtime_compile_one(&f.s.runtime) == VRES13_RUNTIME_OK);
	blank(&f);
	CHECK(cycle(&f) == VRES13_PUBLICATION_NONE);
	CHECK(f.s.diagnostics.successes == publications + 1U);
	CHECK(vres13_identity_equal(&f.s.active_audit.identity, &replay));
	CHECK(memcmp(frame.bitmap, replay.bitmap, sizeof(frame.bitmap)) == 0);
	CHECK(frame.frame_generation == replay.frame_generation);
	CHECK(!f.s.blank_output_inhibited);
	verify_replay_plan(&f, &replay);
}

struct hook_context {
	struct fixture *f;
	struct vres13_identity active;
	struct vres13_identity replay;
	enum vres13_runtime_hook_point target;
	bool called;
};

static void recover_at_hook(struct vres13_runtime_compiler *runtime,
	enum vres13_runtime_hook_point point, void *context)
{
	struct hook_context *h = context;
	(void)runtime;
	if (point != h->target || h->called) return;
	h->called = true;
	CHECK(vres13_publication_resume_active(&h->f->s, &h->active, 3U, 2U,
		&h->replay) == VRES13_RUNTIME_OK);
}

static void test_compiling_token_stale_at_hooks(void)
{
	for (int point = VRES13_RUNTIME_HOOK_BEFORE_RESERVE;
	     point <= VRES13_RUNTIME_HOOK_BEFORE_STAGE; ++point) {
		struct fixture f;
		struct hook_context h;
		struct vres13_identity pending;
		init_fixture(&f, UINT64_C(0xc000) + (uint64_t)point);
		memset(&h, 0, sizeof(h));
		h.f = &f;
		h.active = publish_frame(&f);
		pending = robot(2U, 2U, 1U);
		CHECK(vres13_runtime_submit(&f.s.runtime, &pending) ==
			VRES13_RUNTIME_OK);
		reacquire(&f, 2U);
		h.target = (enum vres13_runtime_hook_point)point;
		vres13_runtime_set_test_hook(&f.s.runtime, recover_at_hook, &h);
		CHECK(vres13_runtime_compile_one(&f.s.runtime) == VRES13_RUNTIME_STALE);
		CHECK(h.called);
		CHECK(f.s.runtime.request_pending);
		CHECK(vres13_identity_equal(&f.s.runtime.mailbox, &h.replay));
		CHECK(vres13_runtime_compile_one(&f.s.runtime) == VRES13_RUNTIME_OK);
	}
}

static void test_rejections_are_inhibited_and_atomic(void)
{
	struct fixture f;
	struct vres13_identity frame, pending, bad, unchanged_mailbox;
	struct vres13_publication_audit audit;

	init_fixture(&f, UINT64_C(0xd001));
	frame = publish_frame(&f);
	pending = robot(2U, 2U, 1U);
	stage(&f, &pending);
	reacquire(&f, 2U);
	unchanged_mailbox = f.s.runtime.mailbox;

	bad = frame; bad.bitmap[0] ^= 1U;
	CHECK(vres13_publication_resume_active(&f.s, &bad, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	bad = frame; bad.width--;
	CHECK(vres13_publication_resume_active(&f.s, &bad, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	bad = frame; bad.geometry.pitch_q30++;
	CHECK(vres13_publication_resume_active(&f.s, &bad, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	bad = frame; bad.content_id++;
	CHECK(vres13_publication_resume_active(&f.s, &bad, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_publication_resume_active(&f.s, &frame, 2U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_publication_resume_active(&f.s, &frame, 1U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_publication_resume_active(&f.s, &frame, 3U, 1U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_publication_resume_active(&f.s, &frame, 3U, 0U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_identity_equal(&f.s.runtime.mailbox, &unchanged_mailbox));
	CHECK(f.s.blank_output_inhibited && !f.s.display.blank_record_valid);

	audit = f.s.active_audit;
	f.s.active_audit.identity.content_generation++;
	CHECK(vres13_publication_resume_active(&f.s, &frame, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	f.s.active_audit = audit;
	f.s.runtime.ownership.slots[f.s.active_index].validation_certified = false;
	CHECK(vres13_publication_resume_active(&f.s, &frame, 3U, 2U, NULL) ==
		VRES13_RUNTIME_REJECTED);
	CHECK(vres13_identity_equal(&f.s.runtime.mailbox, &unchanged_mailbox));
	CHECK(f.max_lock_depth == 1U);
}

static void test_counter_exhaustion_fails_closed(void)
{
	struct fixture f;
	struct vres13_identity frame, pending;
	init_fixture(&f, UINT64_C(0xe001));
	frame = publish_frame(&f);
	pending = robot(2U, 2U, 1U);
	CHECK(vres13_runtime_submit(&f.s.runtime, &pending) == VRES13_RUNTIME_OK);
	reacquire(&f, 2U);
	f.s.runtime.diagnostics.requests = UINT32_MAX;
	CHECK(vres13_publication_resume_active(&f.s, &frame, 3U, 2U, NULL) ==
		VRES13_RUNTIME_EXHAUSTED);
	CHECK(f.s.runtime.failed_closed && f.s.reset_only_fault);
	CHECK(!f.s.running && !f.s.synchronized && f.s.display.stopped);
	CHECK(f.s.blank_output_inhibited && !f.s.display.blank_record_valid);
	CHECK(vres13_runtime_compile_one(&f.s.runtime) == VRES13_RUNTIME_EXHAUSTED);

	init_fixture(&f, UINT64_C(0xe002));
	frame = publish_frame(&f);
	pending = robot(2U, 2U, 1U);
	CHECK(vres13_runtime_submit(&f.s.runtime, &pending) == VRES13_RUNTIME_OK);
	reacquire(&f, 2U);
	CHECK(vres13_publication_resume_active(&f.s, &frame, UINT32_MAX, 2U,
		NULL) == VRES13_RUNTIME_EXHAUSTED);
	CHECK(f.s.reset_only_fault && f.s.blank_output_inhibited);
}

static void test_ordinary_submit_has_no_frame_rollback_privilege(void)
{
	struct fixture f;
	struct vres13_identity frame, pending, arbitrary;
	init_fixture(&f, UINT64_C(0xf001));
	frame = publish_frame(&f);
	pending = robot(2U, 2U, 1U);
	CHECK(vres13_runtime_submit(&f.s.runtime, &pending) == VRES13_RUNTIME_OK);
	arbitrary = frame;
	arbitrary.request_generation = 3U;
	arbitrary.sync_epoch = 1U;
	/* Ordinary submit remains monotonic in request but conveys no recovery
	 * authority: it cannot rebind display/sync, retire QEB/Blank, or publish. */
	CHECK(vres13_runtime_submit(&f.s.runtime, &arbitrary) == VRES13_RUNTIME_OK);
	CHECK(!vres13_identity_equal(&f.s.runtime.ownership.desired, &arbitrary));
	CHECK(f.s.display.candidate_desired.request_generation == 1U);
}

int main(void)
{
	test_exact_resume_and_staged_retirement(false);
	test_exact_resume_and_staged_retirement(true);
	test_compiling_token_stale_at_hooks();
	test_rejections_are_inhibited_and_atomic();
	test_counter_exhaustion_fails_closed();
	test_ordinary_submit_has_no_frame_rollback_privilege();
	puts("P5_DYNAMIC_FACE_HOST_B_RESUME=PASS");
	return 0;
}
