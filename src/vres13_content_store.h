#ifndef VRES13_CONTENT_STORE_H
#define VRES13_CONTENT_STORE_H
#include "vres13_web3_protocol.h"
#include <stddef.h>
#include <stdint.h>

#define VRES13_STORE_MAGIC UINT32_C(0x35525650)
#define VRES13_STORE_VERSION 1U
#define VRES13_STORE_SLOT_SIZE 4096U
#define VRES13_STORE_SLOT_COUNT 2U

struct vres13_store_io {
  void *context;
  int (*read)(void *, size_t, void *, size_t);
  int (*erase)(void *, size_t, size_t);
  int (*write)(void *, size_t, const void *, size_t);
};
enum vres13_store_status {
  VRES13_STORE_OK, VRES13_STORE_EMPTY, VRES13_STORE_IO,
  VRES13_STORE_INVALID, VRES13_STORE_CAPACITY
};
enum vres13_store_status vres13_store_load(const struct vres13_store_io *,
                                            struct vres13_web3_upload *,
                                            uint32_t *generation);
enum vres13_store_status vres13_store_save(const struct vres13_store_io *,
                                            const struct vres13_web3_upload *,
                                            uint32_t *generation);
#endif
