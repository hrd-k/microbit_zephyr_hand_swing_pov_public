#ifndef VRES13_ZEPHYR_WEB2_OWNER_H
#define VRES13_ZEPHYR_WEB2_OWNER_H

#include "vres13_publication_state.h"

#include <stdbool.h>
#include <stdint.h>

bool vres13_zephyr_web2_owner_start(struct vres13_publication_state *publication);
void vres13_zephyr_web2_owner_notify(void);

#endif
