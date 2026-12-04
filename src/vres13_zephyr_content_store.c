#include "vres13_zephyr_content_store.h"
#include <zephyr/storage/flash_map.h>
#include <zephyr/devicetree.h>

static const struct flash_area *area;
static int rd(void *c,size_t o,void *b,size_t n){return flash_area_read(c,o,b,n);}
static int er(void *c,size_t o,size_t n){return flash_area_erase(c,o,n);}
static int wr(void *c,size_t o,const void *b,size_t n){return flash_area_write(c,o,b,n);}
static struct vres13_store_io io={0,rd,er,wr};
bool vres13_zephyr_content_store_init(void){
  if (flash_area_open(FIXED_PARTITION_ID(web5_storage),&area)) return false;
  if (area->fa_size != VRES13_STORE_SLOT_SIZE*VRES13_STORE_SLOT_COUNT) return false;
  io.context=(void *)area; return true;
}
enum vres13_store_status vres13_zephyr_content_store_load(struct vres13_web3_upload *u,uint32_t *g){return area?vres13_store_load(&io,u,g):VRES13_STORE_IO;}
enum vres13_store_status vres13_zephyr_content_store_save(const struct vres13_web3_upload *u,uint32_t *g){return area?vres13_store_save(&io,u,g):VRES13_STORE_IO;}
