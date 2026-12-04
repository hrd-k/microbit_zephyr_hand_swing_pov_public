#ifndef VRES13_ANIMATION_CONTROLLER_H
#define VRES13_ANIMATION_CONTROLLER_H
#include "vres13_publication_state.h"
#include "vres13_web3_protocol.h"

enum vres13_animation_status {
  VRES13_ANIM_OK,
  VRES13_ANIM_NO_CHANGE,
  VRES13_ANIM_REQUESTED,
  VRES13_ANIM_RECOVERY,
  VRES13_ANIM_SYNC_CHANGED,
  VRES13_ANIM_FAULT,
  VRES13_ANIM_EXHAUSTED
};
struct vres13_animation_controller {
  struct vres13_identity published, pending;
  uint16_t frames[VRES13_WEB3_MAX_FRAMES][VRES13_WIDTH];
  uint16_t staged_frames[VRES13_WEB3_MAX_FRAMES][VRES13_WIDTH];
  uint64_t runtime_instance_id;
  uint32_t frame_generation, next_request_generation, held_cycles;
  uint32_t accepted_boundary_sequence, publication_sequence,
      observed_stop_sequence;
  uint8_t frame_count, hold_cycles, staged_frame_count, staged_hold_cycles;
  uint8_t current_index, pending_index;
  bool configured, published_valid, pending_valid, pending_reissue;
  bool recovery_needed, stopped, faulted;
  bool staged_replacement_valid;
};
void vres13_animation_init(struct vres13_animation_controller *, uint64_t);
bool vres13_animation_configure(struct vres13_animation_controller *,
                                const struct vres13_web3_upload *);
enum vres13_animation_status
vres13_animation_replace(struct vres13_animation_controller *,
                         struct vres13_publication_state *,
                         const struct vres13_web3_upload *, uint32_t);
enum vres13_animation_status
vres13_animation_bootstrap(struct vres13_animation_controller *,
                           struct vres13_publication_state *, uint32_t);
enum vres13_animation_status
vres13_animation_update(struct vres13_animation_controller *,
                        struct vres13_publication_state *);
enum vres13_animation_status
vres13_animation_resume(struct vres13_animation_controller *,
                        struct vres13_publication_state *, uint32_t);
bool vres13_animation_published_request(
    const struct vres13_animation_controller *,
    const struct vres13_identity *, uint32_t publication_before);
#endif
