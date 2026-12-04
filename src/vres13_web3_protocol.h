#ifndef VRES13_WEB3_PROTOCOL_H
#define VRES13_WEB3_PROTOCOL_H

#include "vres13_runtime_compiler.h"
#include "vres13_web2_protocol.h"

#define VRES13_WEB3_MAX_FRAMES 4U
#define VRES13_WEB3_HOLD_MIN 1U
#define VRES13_WEB3_HOLD_MAX 255U
#define VRES13_WEB3_UPLOAD_TIMEOUT_MS 10000U

enum vres13_web3_command {
  VRES13_WEB3_BEGIN,
  VRES13_WEB3_FRAME,
  VRES13_WEB3_COMMIT
};
enum vres13_web3_parse_status {
  VRES13_WEB3_PARSE_OK,
  VRES13_WEB3_PARSE_FORMAT,
  VRES13_WEB3_PARSE_SEQUENCE,
  VRES13_WEB3_PARSE_CAPACITY,
  VRES13_WEB3_PARSE_HOLD,
  VRES13_WEB3_PARSE_ORDER,
  VRES13_WEB3_PARSE_BITMAP,
  VRES13_WEB3_PARSE_CHECKSUM,
  VRES13_WEB3_PARSE_OVERSIZE
};
struct vres13_web3_record {
  enum vres13_web3_command command;
  uint32_t sequence;
  uint32_t count;
  uint32_t hold;
  uint32_t index;
  uint32_t transaction_crc;
  uint16_t columns[VRES13_WIDTH];
};
struct vres13_web3_upload {
  uint32_t sequence;
  uint8_t count;
  uint8_t hold;
  uint8_t received;
  uint16_t frames[VRES13_WEB3_MAX_FRAMES][VRES13_WIDTH];
  bool open;
};

enum vres13_web3_parse_status
vres13_web3_parse_line(const char *line, size_t length,
                       struct vres13_web3_record *record);
const char *
vres13_web3_parse_status_string(enum vres13_web3_parse_status status);
void vres13_web3_upload_reset(struct vres13_web3_upload *upload);
enum vres13_web3_parse_status
vres13_web3_upload_apply(struct vres13_web3_upload *upload,
                         const struct vres13_web3_record *record);
uint32_t vres13_web3_transaction_crc(const struct vres13_web3_upload *upload);

#endif
