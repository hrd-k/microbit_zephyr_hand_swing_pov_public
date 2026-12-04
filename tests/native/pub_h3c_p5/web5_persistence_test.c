#include "vres13_content_store.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#define SIZE (VRES13_STORE_SLOT_SIZE*VRES13_STORE_SLOT_COUNT)
struct mock { unsigned char b[SIZE]; int fail_write; size_t truncate; bool corrupt_after_commit; unsigned writes,erases; };
struct record_layout { uint32_t magic; uint16_t version,header; uint32_t generation; uint16_t width,height; uint8_t count,hold; uint16_t reserved; uint16_t frames[4][16]; uint32_t crc,commit; };
static int rd(void *p,size_t o,void *b,size_t n){struct mock*m=p;if(o+n>SIZE||(m->truncate&&o+n>m->truncate))return -1;memcpy(b,m->b+o,n);return 0;}
static int er(void *p,size_t o,size_t n){struct mock*m=p;if(o+n>SIZE)return -1;memset(m->b+o,0xff,n);m->erases++;return 0;}
static int wr(void *p,size_t o,const void*b,size_t n){struct mock*m=p;if(m->fail_write--==1)return -1;if(o+n>SIZE)return -1;memcpy(m->b+o,b,n);m->writes++;if(m->corrupt_after_commit&&n==sizeof(uint32_t))m->b[o-sizeof(uint32_t)]^=1;return 0;}
static void init(struct mock*m){memset(m,0,sizeof(*m));memset(m->b,0xff,SIZE);}
static struct vres13_web3_upload upload(unsigned count,unsigned hold){struct vres13_web3_upload u={0};u.open=true;u.count=count;u.hold=hold;u.received=count;for(unsigned f=0;f<count;f++)for(unsigned c=0;c<16;c++)u.frames[f][c]=(uint16_t)((f+1)*(c+1)&0x1fff);return u;}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){struct mock m;struct vres13_store_io io={&m,rd,er,wr};struct vres13_web3_upload out,u;uint32_t g;
 init(&m);g=99;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_EMPTY&&g==0); /* fresh empty */
 u=upload(1,1);CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK&&g==1);CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_OK&&out.count==1); /* store/read, one frame */
 u=upload(4,4);CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK&&g==2);CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_OK&&out.count==4&&out.hold==4); /* four + HOLD */
 m.b[0]^=1;g=0;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_OK&&g==1); /* CRC corrupt newest -> stale valid record recovery */
 init(&m);g=0;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK);m.truncate=VRES13_STORE_SLOT_SIZE+20;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_EMPTY); /* truncated */
 init(&m);g=0;m.fail_write=2;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_IO);m.fail_write=0;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_EMPTY); /* interrupted before commit */
 init(&m);g=0;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK);m.b[VRES13_STORE_SLOT_SIZE+4]=2;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_EMPTY); /* old version */
 init(&m);g=0;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK);m.b[VRES13_STORE_SLOT_SIZE+12]=15;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_EMPTY); /* wrong geometry */
 init(&m);g=0;u=upload(1,1);CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK&&g==1);u=upload(4,4);CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK&&g==2);m.b[offsetof(struct record_layout,frames)+1]|=0xe0;{uint32_t crc=vres13_web2_crc32(m.b,offsetof(struct record_layout,crc));memcpy(m.b+offsetof(struct record_layout,crc),&crc,sizeof(crc));}g=0;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_OK&&g==1&&out.count==1); /* newest CRC-valid but semantic invalid -> older valid */
 init(&m);g=0;u=upload(1,1);m.corrupt_after_commit=true;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_IO&&g==0); /* committed bytes must read back exactly */
 u=upload(4,1);u.count=5;CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_INVALID); /* capacity */
 init(&m);g=0;u=upload(1,1);CHECK(vres13_store_save(&io,&u,&g)==VRES13_STORE_OK);unsigned writes=m.writes,erases=m.erases;CHECK(vres13_store_load(&io,&out,&g)==VRES13_STORE_OK);CHECK(m.writes==writes&&m.erases==erases); /* frame advance/STOP/load never writes */
 puts("WEB5_PERSIST_HOST=PASS");return 0;}
