#ifndef VRES13_DYNAMIC_FACE_CONTROLLER_H
#define VRES13_DYNAMIC_FACE_CONTROLLER_H

#include "vres13_publication_state.h"

#define VRES13_DYNAMIC_FACE_HOLD_FULL_CYCLES 4U

enum vres13_dynamic_face_logical_frame {
	VRES13_DYNAMIC_FACE_FRAME = 0,
	VRES13_DYNAMIC_FACE_ROBOT_FACE = 1
};

enum vres13_dynamic_face_status {
	VRES13_DYNAMIC_FACE_OK = 0,
	VRES13_DYNAMIC_FACE_NO_CHANGE,
	VRES13_DYNAMIC_FACE_REQUESTED,
	VRES13_DYNAMIC_FACE_RECOVERY_NEEDED,
	VRES13_DYNAMIC_FACE_SYNC_CHANGED,
	VRES13_DYNAMIC_FACE_FAULT,
	VRES13_DYNAMIC_FACE_EXHAUSTED
};

struct vres13_dynamic_face_controller {
	struct vres13_identity published;
	struct vres13_identity pending;
	uint64_t runtime_instance_id;
	uint32_t frame_generation;
	uint32_t next_request_generation;
	uint32_t held_cycles;
	uint32_t accepted_boundary_sequence;
	uint32_t publication_sequence;
	uint32_t observed_stop_sequence;
	enum vres13_dynamic_face_logical_frame expected_next;
	bool published_valid;
	bool pending_valid;
	bool pending_reissue;
	bool recovery_needed;
	bool stopped;
	bool faulted;
};

void vres13_dynamic_face_init(struct vres13_dynamic_face_controller *controller,
	uint64_t runtime_instance_id);
enum vres13_dynamic_face_status vres13_dynamic_face_start(
	struct vres13_dynamic_face_controller *controller,
	struct vres13_publication_state *publication);
enum vres13_dynamic_face_status vres13_dynamic_face_bootstrap_start(
	struct vres13_dynamic_face_controller *controller,
	struct vres13_publication_state *publication,
	uint32_t accepted_sync_epoch);
enum vres13_dynamic_face_status vres13_dynamic_face_update(
	struct vres13_dynamic_face_controller *controller,
	struct vres13_publication_state *publication);
enum vres13_dynamic_face_status vres13_dynamic_face_resume(
	struct vres13_dynamic_face_controller *controller,
	struct vres13_publication_state *publication, uint32_t accepted_sync_epoch);

#endif
