#include "vres13_animation_controller.h"
#include <limits.h>
#include <string.h>

static struct vres13_identity identity_bitmap(const uint16_t bitmap[VRES13_WIDTH],
                                              uint8_t index, uint32_t fg,
                                              uint32_t req, uint32_t epoch) {
  struct vres13_identity id = vres13_runtime_boot_identity();
  id.content_id = 3U;
  id.content_generation = fg;
  id.frame_or_step = index;
  id.frame_generation = fg;
  id.request_generation = req;
  id.sync_epoch = epoch;
  memcpy(id.bitmap, bitmap, sizeof(id.bitmap));
  return id;
}
static struct vres13_identity identity(struct vres13_animation_controller *c,
                                       uint8_t index, uint32_t fg, uint32_t req,
                                       uint32_t epoch) {
  return identity_bitmap(c->frames[index], index, fg, req, epoch);
}
static bool upload_valid(const struct vres13_web3_upload *u) {
  if (!u || !u->open || u->received != u->count || u->count < 1 ||
      u->count > VRES13_WEB3_MAX_FRAMES || u->hold < 1)
    return false;
  for (uint8_t i = 0U; i < u->count; ++i)
    for (uint8_t x = 0U; x < VRES13_WIDTH; ++x)
      if ((u->frames[i][x] & 0xe000U) != 0U)
        return false;
  return true;
}
static enum vres13_animation_status fail(struct vres13_animation_controller *c,
                                         struct vres13_publication_state *p,
                                         enum vres13_animation_status s) {
  vres13_publication_fail_closed(p);
  c->faulted = true;
  c->pending_valid = false;
  c->staged_replacement_valid = false;
  c->held_cycles = 0;
  return s;
}
void vres13_animation_init(struct vres13_animation_controller *c,
                           uint64_t instance) {
  if (!c)
    return;
  memset(c, 0, sizeof(*c));
  c->runtime_instance_id = instance;
  c->next_request_generation = 1;
}
bool vres13_animation_configure(struct vres13_animation_controller *c,
                                const struct vres13_web3_upload *u) {
  /* configure() is bootstrap-only.  Active replacement must use replace(),
   * which stages source content until certified publication. */
  if (!c || !upload_valid(u) || c->pending_valid || c->published_valid ||
      c->faulted)
    return false;
  memcpy(c->frames, u->frames, sizeof(c->frames));
  c->frame_count = u->count;
  c->hold_cycles = u->hold;
  c->configured = true;
  return true;
}
static enum vres13_animation_status
submit(struct vres13_animation_controller *c,
       struct vres13_publication_state *p, uint8_t index, uint32_t fg,
       uint32_t epoch) {
  if (index >= c->frame_count || c->next_request_generation == UINT32_MAX)
    return fail(c, p, VRES13_ANIM_EXHAUSTED);
  c->pending = identity(c, index, fg, c->next_request_generation, epoch);
  enum vres13_runtime_status s =
      vres13_publication_submit_candidate(p, &c->pending);
  if (s != VRES13_RUNTIME_OK)
    return fail(c, p,
                s == VRES13_RUNTIME_EXHAUSTED ? VRES13_ANIM_EXHAUSTED
                                              : VRES13_ANIM_FAULT);
  c->pending_index = index;
  c->pending_valid = true;
  c->next_request_generation++;
  return VRES13_ANIM_REQUESTED;
}
enum vres13_animation_status
vres13_animation_replace(struct vres13_animation_controller *c,
                         struct vres13_publication_state *p,
                         const struct vres13_web3_upload *u, uint32_t epoch) {
  struct vres13_identity candidate;
  enum vres13_runtime_status rs;
  uint32_t next_frame_generation;
  if (!c || !p || !u || epoch == 0 || c->pending_valid || c->faulted)
    return VRES13_ANIM_FAULT;
  /* A retained STOP latch is a transient recovery state, not malformed new
   * content.  The owner keeps the accepted request and retries only after the
   * certified replay has completed. */
  if (c->stopped || c->recovery_needed)
    return VRES13_ANIM_RECOVERY;
  if (!upload_valid(u))
    return VRES13_ANIM_FAULT;
  if (!c->published_valid) {
    if (!vres13_animation_configure(c, u))
      return VRES13_ANIM_FAULT;
    return vres13_animation_bootstrap(c, p, epoch);
  }
  if (c->frame_generation == UINT32_MAX)
    return fail(c, p, VRES13_ANIM_EXHAUSTED);
  if (c->next_request_generation == UINT32_MAX)
    return fail(c, p, VRES13_ANIM_EXHAUSTED);
  next_frame_generation = c->frame_generation + 1U;
  candidate = identity_bitmap(u->frames[0], 0U, next_frame_generation,
                              c->next_request_generation, epoch);
  rs = vres13_publication_submit_candidate(p, &candidate);
  if (rs != VRES13_RUNTIME_OK)
    return fail(c, p, rs == VRES13_RUNTIME_EXHAUSTED
                          ? VRES13_ANIM_EXHAUSTED
                          : VRES13_ANIM_FAULT);
  /* Keep the replacement in a second bounded source bank until this exact
   * candidate is certified ACTIVE.  Compiler rejection, STOP, or supersession
   * cannot partially mutate the accepted animation's playback source. */
  memcpy(c->staged_frames, u->frames, sizeof(c->staged_frames));
  c->staged_frame_count = u->count;
  c->staged_hold_cycles = u->hold;
  c->staged_replacement_valid = true;
  c->pending = candidate;
  c->pending_index = 0U;
  c->pending_valid = true;
  c->next_request_generation++;
  return VRES13_ANIM_REQUESTED;
}
enum vres13_animation_status
vres13_animation_bootstrap(struct vres13_animation_controller *c,
                           struct vres13_publication_state *p, uint32_t epoch) {
  struct vres13_identity logical, candidate;
  struct vres13_publication_controller_snapshot s;
  if (!c || !p || !c->configured || epoch == 0 || c->pending_valid ||
      c->published_valid)
    return VRES13_ANIM_FAULT;
  logical = identity(c, 0, 1, 0, 0);
  /* Uploaded animation content is external bitmap content, not the canonical
   * boot FRAME.  Use the external first-publication transaction so arbitrary
   * validated frame zero is admitted without weakening the publication gate. */
  enum vres13_publication_bootstrap_status bs =
      vres13_publication_bootstrap_web2_candidate(p, &logical, epoch,
                                                  &candidate);
  if (bs == VRES13_PUBLICATION_BOOTSTRAP_SYNC_CHANGED)
    return VRES13_ANIM_SYNC_CHANGED;
  if (bs != VRES13_PUBLICATION_BOOTSTRAP_OK)
    return fail(c, p,
                bs == VRES13_PUBLICATION_BOOTSTRAP_EXHAUSTED
                    ? VRES13_ANIM_EXHAUSTED
                    : VRES13_ANIM_FAULT);
  c->pending = candidate;
  c->pending_index = 0;
  c->pending_valid = true;
  c->frame_generation = 1;
  c->next_request_generation = candidate.request_generation + 1;
  vres13_publication_get_controller_snapshot(p, &s);
  c->observed_stop_sequence = s.stop_sequence;
  return VRES13_ANIM_REQUESTED;
}
enum vres13_animation_status
vres13_animation_update(struct vres13_animation_controller *c,
                        struct vres13_publication_state *p) {
  struct vres13_publication_controller_snapshot s;
  bool changed = false;
  if (!c || !p || c->faulted)
    return VRES13_ANIM_FAULT;
  vres13_publication_get_controller_snapshot(p, &s);
  if (s.failed_closed)
    return fail(c, p, VRES13_ANIM_FAULT);
  bool interrupted = s.stop_sequence != c->observed_stop_sequence;
  c->observed_stop_sequence = s.stop_sequence;
  if (s.active_valid &&
      s.active.publication_sequence != c->publication_sequence) {
    if (!c->pending_valid ||
        !vres13_identity_equal(&s.active.identity, &c->pending) ||
        s.active.runtime_instance_id != c->runtime_instance_id)
      return fail(c, p, VRES13_ANIM_FAULT);
    c->published = c->pending;
    c->published_valid = true;
    c->publication_sequence = s.active.publication_sequence;
    c->accepted_boundary_sequence = s.active.boundary_sequence;
    c->held_cycles = 0;
    c->current_index = c->pending_index;
    c->pending_valid = false;
    if (c->staged_replacement_valid) {
      memcpy(c->frames, c->staged_frames, sizeof(c->frames));
      c->frame_count = c->staged_frame_count;
      c->hold_cycles = c->staged_hold_cycles;
      c->configured = true;
      c->staged_replacement_valid = false;
    }
    if (!c->pending_reissue)
      c->frame_generation = c->published.frame_generation;
    c->pending_reissue = false;
    c->recovery_needed = false;
    changed = true;
  }
  if (c->published_valid &&
      (!s.active_valid ||
       s.active.publication_sequence != c->publication_sequence ||
       !vres13_identity_equal(&s.active.identity, &c->published)))
    return fail(c, p, VRES13_ANIM_FAULT);
  if (interrupted || !s.running || !s.synchronized) {
    c->held_cycles = 0;
    /* Idle before the first admitted publication is not a STOP transaction.
     * The owner calls update while stationary, so latching stopped here would
     * permanently reject the first replace().  Once content is pending or has
     * been published, retain the real STOP latch and certified replay path. */
    if (c->published_valid || c->pending_valid) {
      c->stopped = true;
      c->recovery_needed = true;
      if (c->pending_valid)
        c->pending_reissue = true;
      c->staged_replacement_valid = false;
    }
    return c->recovery_needed ? VRES13_ANIM_RECOVERY : VRES13_ANIM_NO_CHANGE;
  }
  if (c->stopped)
    return VRES13_ANIM_RECOVERY;
  if (changed)
    return VRES13_ANIM_OK;
  if (!c->published_valid || c->pending_valid || !s.boundary_valid ||
      !s.boundary.qualified ||
      s.boundary.sync_epoch != c->published.sync_epoch ||
      s.boundary.boundary_sequence <= c->accepted_boundary_sequence)
    return VRES13_ANIM_NO_CHANGE;
  c->accepted_boundary_sequence = s.boundary.boundary_sequence;
  if (++c->held_cycles < c->hold_cycles)
    return VRES13_ANIM_OK;
  /* A one-frame animation is already displaying its only immutable frame.
   * Keep consuming qualified boundaries, but never manufacture an identical
   * publication merely because another hold interval elapsed.  STOP/RESUME
   * remains a separate certified replay path. */
  if (c->frame_count == 1U) {
    c->held_cycles = 0U;
    return VRES13_ANIM_OK;
  }
  if (c->frame_generation == UINT32_MAX)
    return fail(c, p, VRES13_ANIM_EXHAUSTED);
  return submit(c, p, (uint8_t)((c->current_index + 1U) % c->frame_count),
                c->frame_generation + 1, c->published.sync_epoch);
}
enum vres13_animation_status
vres13_animation_resume(struct vres13_animation_controller *c,
                        struct vres13_publication_state *p, uint32_t epoch) {
  struct vres13_publication_controller_snapshot snapshot;
  if (!c || !p || !c->recovery_needed || !c->stopped)
    return VRES13_ANIM_FAULT;
  if (!c->published_valid) {
    c->pending_valid = false;
    enum vres13_animation_status s = submit(c, p, 0, 1, epoch);
    if (s == VRES13_ANIM_REQUESTED) {
      vres13_publication_get_controller_snapshot(p, &snapshot);
      c->observed_stop_sequence = snapshot.stop_sequence;
      c->stopped = false;
      c->recovery_needed = false;
    }
    return s;
  }
  struct vres13_identity replay;
  enum vres13_runtime_status rs = vres13_publication_resume_active(
      p, &c->published, c->next_request_generation, epoch, &replay);
  if (rs != VRES13_RUNTIME_OK)
    return rs == VRES13_RUNTIME_EXHAUSTED ? fail(c, p, VRES13_ANIM_EXHAUSTED)
                                          : VRES13_ANIM_RECOVERY;
  c->next_request_generation++;
  c->pending = replay;
  c->pending_index = c->current_index;
  c->pending_valid = true;
  c->pending_reissue = true;
  vres13_publication_get_controller_snapshot(p, &snapshot);
  c->observed_stop_sequence = snapshot.stop_sequence;
  c->stopped = false;
  return VRES13_ANIM_REQUESTED;
}
bool vres13_animation_published_request(
    const struct vres13_animation_controller *c,
    const struct vres13_identity *request, uint32_t publication_before) {
  return c && request && c->published_valid &&
         c->publication_sequence != publication_before &&
         vres13_identity_equal(&c->published, request);
}
