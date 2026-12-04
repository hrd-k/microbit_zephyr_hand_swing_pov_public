#include "vres13_web3_protocol.h"

#include <limits.h>
#include <string.h>

static bool decimal(const char *p, const char *end, uint32_t *out) {
  uint32_t v = 0;
  if (p == end)
    return false;
  for (; p != end; ++p) {
    if (*p < '0' || *p > '9' || v > (UINT32_MAX - (uint32_t)(*p - '0')) / 10U)
      return false;
    v = v * 10U + (uint32_t)(*p - '0');
  }
  *out = v;
  return true;
}
static int hex(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}
static bool hex32(const char *p, const char *end, uint32_t *out) {
  uint32_t v = 0;
  if (end - p != 8)
    return false;
  for (; p != end; ++p) {
    int h = hex(*p);
    if (h < 0)
      return false;
    v = (v << 4) | (uint32_t)h;
  }
  *out = v;
  return true;
}

enum vres13_web3_parse_status
vres13_web3_parse_line(const char *line, size_t length,
                       struct vres13_web3_record *r) {
  const char *f[7], *e[7], *p, *limit;
  unsigned n = 0;
  uint32_t got;
  if (!r)
    return VRES13_WEB3_PARSE_FORMAT;
  memset(r, 0, sizeof(*r));
  if (!line)
    return VRES13_WEB3_PARSE_FORMAT;
  if (length > VRES13_WEB2_LINE_MAX)
    return VRES13_WEB3_PARSE_OVERSIZE;
  while (length && (line[length - 1] == '\n' || line[length - 1] == '\r'))
    --length;
  if (length < 2 || line[0] != '@')
    return VRES13_WEB3_PARSE_FORMAT;
  p = line + 1;
  limit = line + length;
  while (p <= limit && n < 7) {
    f[n] = p;
    while (p < limit && *p != ',')
      ++p;
    e[n++] = p;
    if (p == limit)
      break;
    ++p;
  }
  if (p != limit || n < 5 || e[0] - f[0] != 2 || memcmp(f[0], "V3", 2))
    return VRES13_WEB3_PARSE_FORMAT;
  if (!decimal(f[1], e[1], &r->sequence) || r->sequence == 0)
    return VRES13_WEB3_PARSE_SEQUENCE;
  if (!hex32(f[n - 1], e[n - 1], &got) ||
      vres13_web2_crc32(f[0], (size_t)(e[n - 2] - f[0])) != got)
    return VRES13_WEB3_PARSE_CHECKSUM;
  if (e[2] - f[2] == 5 && !memcmp(f[2], "BEGIN", 5) && n == 6) {
    r->command = VRES13_WEB3_BEGIN;
    if (!decimal(f[3], e[3], &r->count) || r->count < 1 ||
        r->count > VRES13_WEB3_MAX_FRAMES)
      return VRES13_WEB3_PARSE_CAPACITY;
    if (!decimal(f[4], e[4], &r->hold) || r->hold < VRES13_WEB3_HOLD_MIN ||
        r->hold > VRES13_WEB3_HOLD_MAX)
      return VRES13_WEB3_PARSE_HOLD;
    return VRES13_WEB3_PARSE_OK;
  }
  if (e[2] - f[2] == 5 && !memcmp(f[2], "FRAME", 5) && n == 6) {
    r->command = VRES13_WEB3_FRAME;
    if (!decimal(f[3], e[3], &r->index))
      return VRES13_WEB3_PARSE_ORDER;
    if (e[4] - f[4] != VRES13_WEB2_PAYLOAD_HEX)
      return VRES13_WEB3_PARSE_BITMAP;
    for (unsigned c = 0; c < VRES13_WIDTH; c++) {
      uint16_t v = 0;
      for (unsigned k = 0; k < 4; k++) {
        int h = hex(f[4][c * 4U + k]);
        if (h < 0)
          return VRES13_WEB3_PARSE_BITMAP;
        v = (uint16_t)((v << 4) | (uint16_t)h);
      }
      if (v & 0xe000U)
        return VRES13_WEB3_PARSE_BITMAP;
      r->columns[c] = v;
    }
    return VRES13_WEB3_PARSE_OK;
  }
  if (e[2] - f[2] == 6 && !memcmp(f[2], "COMMIT", 6) && n == 5) {
    r->command = VRES13_WEB3_COMMIT;
    if (!hex32(f[3], e[3], &r->transaction_crc))
      return VRES13_WEB3_PARSE_CHECKSUM;
    return VRES13_WEB3_PARSE_OK;
  }
  return VRES13_WEB3_PARSE_FORMAT;
}

void vres13_web3_upload_reset(struct vres13_web3_upload *u) {
  if (u)
    memset(u, 0, sizeof(*u));
}
uint32_t vres13_web3_transaction_crc(const struct vres13_web3_upload *u) {
  uint8_t bytes[2U + VRES13_WEB3_MAX_FRAMES * VRES13_WIDTH * 2U];
  size_t n = 0;
  bytes[n++] = u->count;
  bytes[n++] = u->hold;
  for (unsigned i = 0; i < u->count; i++)
    for (unsigned c = 0; c < VRES13_WIDTH; c++) {
      bytes[n++] = (uint8_t)u->frames[i][c];
      bytes[n++] = (uint8_t)(u->frames[i][c] >> 8);
    }
  return vres13_web2_crc32(bytes, n);
}
enum vres13_web3_parse_status
vres13_web3_upload_apply(struct vres13_web3_upload *u,
                         const struct vres13_web3_record *r) {
  if (!u || !r)
    return VRES13_WEB3_PARSE_FORMAT;
  if (r->command == VRES13_WEB3_BEGIN) {
    if (u->open)
      return VRES13_WEB3_PARSE_ORDER;
    vres13_web3_upload_reset(u);
    u->open = true;
    u->sequence = r->sequence;
    u->count = (uint8_t)r->count;
    u->hold = (uint8_t)r->hold;
    return VRES13_WEB3_PARSE_OK;
  }
  if (!u->open || r->sequence != u->sequence)
    return VRES13_WEB3_PARSE_SEQUENCE;
  if (r->command == VRES13_WEB3_FRAME) {
    if (r->index != u->received || r->index >= u->count)
      return VRES13_WEB3_PARSE_ORDER;
    memcpy(u->frames[u->received++], r->columns, sizeof(r->columns));
    return VRES13_WEB3_PARSE_OK;
  }
  if (r->command == VRES13_WEB3_COMMIT) {
    if (u->received != u->count)
      return VRES13_WEB3_PARSE_ORDER;
    if (r->transaction_crc != vres13_web3_transaction_crc(u))
      return VRES13_WEB3_PARSE_CHECKSUM;
    return VRES13_WEB3_PARSE_OK;
  }
  return VRES13_WEB3_PARSE_FORMAT;
}
const char *vres13_web3_parse_status_string(enum vres13_web3_parse_status s) {
  static const char *const n[] = {"OK",       "FORMAT",   "SEQUENCE",
                                  "CAPACITY", "HOLD",     "ORDER",
                                  "BITMAP",   "CHECKSUM", "OVERSIZE"};
  return s < sizeof(n) / sizeof(n[0]) ? n[s] : "FORMAT";
}
