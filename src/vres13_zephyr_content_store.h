#ifndef VRES13_ZEPHYR_CONTENT_STORE_H
#define VRES13_ZEPHYR_CONTENT_STORE_H
#include "vres13_content_store.h"
bool vres13_zephyr_content_store_init(void);
enum vres13_store_status vres13_zephyr_content_store_load(
    struct vres13_web3_upload *, uint32_t *);
enum vres13_store_status vres13_zephyr_content_store_save(
    const struct vres13_web3_upload *, uint32_t *);
#endif
