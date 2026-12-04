#include <stdio.h>
#include <string.h>
#include "vres13_bitmap.h"
#include "web5_glyph_fixture.h"

struct sample { const char *name; uint16_t columns[16]; };
static const struct sample samples[] = {
 {"FRAME",{0x1fff,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1001,0x1fff}},
 {"G01",{448,1008,2040,3308,3532,6652,6654,7359,7357,6652,6652,3532,3308,2040,1008,448}},
 {"G02",{496,1016,2044,1916,3790,3278,3582,3582,3582,3582,3278,3790,1916,2044,1016,496}},
 {"G03",{0,16,6192,3696,2032,2040,1020,511,1020,2040,2032,3696,6192,16,0,0}},
 {"G04",{0,16,6192,3664,2448,1048,518,257,518,1048,2448,3664,6192,16,0,0}},
 {"G05",{1984,64,1984,64,2001,10,1924,586,593,1984,0,1159,1344,1344,576,0}},
 {"G06",{512,768,896,928,3056,7156,8190,8191,8190,7156,3056,928,896,768,512,0}},
 {"G07",{0,1664,2304,4532,4556,4487,4503,6055,4503,4487,4556,4532,2304,1664,0,0}},
 {"G08",{0,8120,8122,8125,8125,8125,8125,6,8125,8125,8125,8125,8122,8120,0,0}},
 {"G09",{3072,7680,7936,7936,8064,8079,8185,8185,8185,8185,8185,8185,8185,8185,4095,0}},
 {"G10",{1536,1920,2016,2040,2044,2046,8190,8191,8190,2046,2044,2040,2016,1920,1536,0}},
 {"G11",{0,0,2048,6144,6144,8160,8166,8175,8166,8160,6144,6144,2048,0,0,0}},
 {"G12",{0,0,4224,8128,8160,8176,5114,4607,5114,8176,8160,8128,4224,0,0,0}},
 {"G13",{0,64,64,224,224,496,2044,8191,2044,496,224,224,64,64,0,0}},
 {"G14",{8191,4097,4097,4097,4153,4665,4609,4609,4609,4609,4665,4153,4097,4097,4097,8191}},
 {"G15",{8191,4097,4097,4353,4665,5177,5121,5121,5121,5121,5177,4665,4353,4097,4097,8191}},
 {"G16",{8191,4097,4097,4369,4873,5385,5393,5377,5377,5393,5385,4873,4369,4097,4097,8191}},
 {"G17",{8191,4097,4097,4641,4377,4249,4225,4225,4225,4225,4249,4377,4641,4097,4097,8191}},
 {"HEART",{0x0000,0x0018,0x003c,0x007e,0x00fe,0x01fe,0x03fc,0x07f8,0x07f8,0x03fc,0x01fe,0x00fe,0x007e,0x003c,0x0018,0x0000}}
};
int main(void){
 for(size_t i=0;i<sizeof(samples)/sizeof(samples[0]);i++){
  struct vres13_geometry geometry=vres13_default_geometry; geometry.gain_q30=28811516U;
  struct vres13_bitmap bitmap={16,13,samples[i].columns}; struct vres13_compile_workspace workspace; struct vres13_plan plan;
  memset(&workspace,0,sizeof(workspace)); memset(&plan,0,sizeof(plan));
  enum vres13_status status=vres13_compile(&bitmap,&geometry,1,1,&workspace,&plan);
  if(status!=VRES13_OK||!vres13_plan_valid(&plan)||plan.forward.event_count>85||plan.reverse.event_count>85){fprintf(stderr,"%s status=%d forward=%u reverse=%u\n",samples[i].name,status,plan.forward.event_count,plan.reverse.event_count);return 1;}
  printf("%s forward=%u reverse=%u\n",samples[i].name,plan.forward.event_count,plan.reverse.event_count);
 }
 unsigned max_forward=0,max_reverse=0,max_forward_glyph=0,max_reverse_glyph=0;
 for(size_t i=0;i<297;i++){
  struct vres13_geometry geometry=vres13_default_geometry; geometry.gain_q30=28811516U;
  struct vres13_bitmap bitmap={16,13,web5_glyphs[i]}; struct vres13_compile_workspace workspace; struct vres13_plan plan;
  memset(&workspace,0,sizeof(workspace)); memset(&plan,0,sizeof(plan));
  enum vres13_status status=vres13_compile(&bitmap,&geometry,1,1,&workspace,&plan);
  printf("GLYPH_%03zu forward=%u reverse=%u\n",i,plan.forward.event_count,plan.reverse.event_count);
  if(status!=VRES13_OK||!vres13_plan_valid(&plan)||plan.forward.event_count>85||plan.reverse.event_count>85)return 2;
  if(plan.forward.event_count>max_forward){max_forward=plan.forward.event_count;max_forward_glyph=i;}
  if(plan.reverse.event_count>max_reverse){max_reverse=plan.reverse.event_count;max_reverse_glyph=i;}
 }
 printf("GLYPH_MAX forward=%u glyph=%u reverse=%u glyph=%u\n",max_forward,max_forward_glyph,max_reverse,max_reverse_glyph);
 return 0;
}
