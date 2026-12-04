#ifndef VRES13_ZEPHYR_WEB3_OWNER_H
#define VRES13_ZEPHYR_WEB3_OWNER_H
#include "vres13_publication_state.h"
#include <stdbool.h>
bool vres13_zephyr_web3_owner_start(struct vres13_publication_state *,
                                    uint64_t);
void vres13_zephyr_web3_owner_notify(void);
#endif
