#include "vres13_content_store.h"
#include "vres13_web2_protocol.h"
#include <stdbool.h>
#include <string.h>

#define STORE_COMMIT UINT32_C(0x434f4d54)
struct store_record {
  uint32_t magic;
  uint16_t version, header_size;
  uint32_t generation;
  uint16_t width, height;
  uint8_t count, hold;
  uint16_t reserved;
  uint16_t frames[VRES13_WEB3_MAX_FRAMES][VRES13_WIDTH];
  uint32_t crc, commit;
};

static bool valid_upload(const struct vres13_web3_upload *u) {
  if (!u || u->count < 1U || u->count > VRES13_WEB3_MAX_FRAMES ||
      u->hold < VRES13_WEB3_HOLD_MIN)
    return false;
  for (unsigned i = 0; i < u->count; ++i)
    for (unsigned c = 0; c < VRES13_WIDTH; ++c)
      if (u->frames[i][c] & UINT16_C(0xe000)) return false;
  return true;
}
static bool record_valid(const struct store_record *r) {
  struct vres13_web3_upload u = {0};
  if (!(r->magic == VRES13_STORE_MAGIC && r->version == VRES13_STORE_VERSION &&
    r->header_size == offsetof(struct store_record, frames) &&
    r->width == VRES13_WIDTH && r->height == VRES13_HEIGHT &&
    r->count >= 1U && r->count <= VRES13_WEB3_MAX_FRAMES &&
    r->hold >= VRES13_WEB3_HOLD_MIN && r->commit == STORE_COMMIT &&
    r->crc == vres13_web2_crc32(r, offsetof(struct store_record, crc))))
    return false;
  u.open=true; u.count=r->count; u.hold=r->hold; u.received=r->count;
  memcpy(u.frames,r->frames,sizeof(u.frames));
  return valid_upload(&u);
}
static bool newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }
enum vres13_store_status vres13_store_load(const struct vres13_store_io *io,
                                            struct vres13_web3_upload *u,
                                            uint32_t *generation) {
  struct store_record r[2]; bool ok[2] = {false, false};
  if (!io || !io->read || !u || !generation) return VRES13_STORE_INVALID;
  for (unsigned i=0;i<2;i++) if (!io->read(io->context,i*VRES13_STORE_SLOT_SIZE,&r[i],sizeof(r[i]))) ok[i]=record_valid(&r[i]);
  if (!ok[0] && !ok[1]) { memset(u,0,sizeof(*u)); *generation=0; return VRES13_STORE_EMPTY; }
  unsigned n = ok[0] && ok[1] ? (newer(r[1].generation,r[0].generation)?1U:0U) : (ok[1]?1U:0U);
  memset(u,0,sizeof(*u)); u->open=true; u->count=r[n].count; u->hold=r[n].hold; u->received=u->count;
  memcpy(u->frames,r[n].frames,sizeof(u->frames));
  if (!valid_upload(u)) { memset(u,0,sizeof(*u)); return VRES13_STORE_INVALID; }
  *generation=r[n].generation; return VRES13_STORE_OK;
}
enum vres13_store_status vres13_store_save(const struct vres13_store_io *io,
                                            const struct vres13_web3_upload *u,
                                            uint32_t *generation) {
  struct store_record r,verify; unsigned slot;
  if (!io || !io->read || !io->erase || !io->write || !generation || !valid_upload(u)) return VRES13_STORE_INVALID;
  if (sizeof(r)>VRES13_STORE_SLOT_SIZE) return VRES13_STORE_CAPACITY;
  memset(&r,0xff,sizeof(r)); r.magic=VRES13_STORE_MAGIC; r.version=VRES13_STORE_VERSION;
  r.header_size=offsetof(struct store_record,frames); r.generation=*generation+1U;
  r.width=VRES13_WIDTH; r.height=VRES13_HEIGHT; r.count=u->count; r.hold=u->hold;
  memset(r.frames,0,sizeof(r.frames)); memcpy(r.frames,u->frames,(size_t)u->count*sizeof(r.frames[0]));
  r.crc=vres13_web2_crc32(&r,offsetof(struct store_record,crc)); r.commit=UINT32_MAX;
  slot=r.generation%VRES13_STORE_SLOT_COUNT;
  if (io->erase(io->context,slot*VRES13_STORE_SLOT_SIZE,VRES13_STORE_SLOT_SIZE) ||
      io->write(io->context,slot*VRES13_STORE_SLOT_SIZE,&r,offsetof(struct store_record,commit))) return VRES13_STORE_IO;
  r.commit=STORE_COMMIT;
  if (io->write(io->context,slot*VRES13_STORE_SLOT_SIZE+offsetof(struct store_record,commit),&r.commit,sizeof(r.commit))) return VRES13_STORE_IO;
  if (io->read(io->context,slot*VRES13_STORE_SLOT_SIZE,&verify,sizeof(verify)) ||
      !record_valid(&verify) || memcmp(&verify,&r,sizeof(r))) return VRES13_STORE_IO;
  *generation=r.generation; return VRES13_STORE_OK;
}
