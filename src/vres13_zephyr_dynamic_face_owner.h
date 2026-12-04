#ifndef VRES13_ZEPHYR_DYNAMIC_FACE_OWNER_H
#define VRES13_ZEPHYR_DYNAMIC_FACE_OWNER_H

#include "vres13_publication_state.h"

bool vres13_zephyr_dynamic_face_owner_start(
	struct vres13_publication_state *publication, uint64_t runtime_instance_id);
void vres13_zephyr_dynamic_face_owner_notify(void);
#if defined(M6_VRES13_PUB_H3C_P5_DYNAMIC_FACE_HW1_DIAG)
void vres13_zephyr_dynamic_face_owner_diag_report(void);
#endif

#endif
