/* Exercises production peer/ownership/replay and native link/drop paths. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(c) do {if (!(c)) {fprintf(stderr,"FAIL equipment %d: %s\n",__LINE__,#c);exit(1);}} while (0)
static uint8_t players[0x500],health_rows[2][0x1b8],wielder_rows[2][0x1d0],descriptors[6][24],objects[6][0x200],mission[32];
static HfHealthManager health_manager;static HfWielderManager wielders;static HfGameMode game_mode;static HfEngineCore engine;
static void *player_ptr=players,*health_ptr=&health_manager,*wielder_ptr=&wielders,*mode_ptr=&game_mode,*engine_ptr=&engine,*entity_manager_ptr=players;
static uint32_t buckets[8][2];
static bool shield_unit_present=true;
static unsigned blind_draws;
static void blind_rect(float x0,float y0,float x1,float y1,HfColour fill,HfColour outline,float thickness)
{(void)fill;(void)outline;(void)thickness;assert(x0==0 && y0==0 && x1==1920 && y1==1080);++blind_draws;}
static void log_nothing(HfMod *m,const char *f,...) {(void)m;(void)f;}
static int memread(uintptr_t p,void *v,size_t n) {if (!p)return 1;memcpy(v,(void *)p,n);return 0;}
static int memwrite(uintptr_t p,const void *v,size_t n) {if (!p)return 1;memcpy((void *)p,v,n);return 0;}
static uint8_t *describe(uint32_t entity)
{for (unsigned i=0;i<6;++i) {uint32_t id;memcpy(&id,descriptors[i]+8,4);if (entity==id) return descriptors[i];}return NULL;}
static uint32_t resolve(HfMod *m,uint32_t network)
{(void)m;for (unsigned i=0;i<6;++i) {uint32_t id,n;memcpy(&id,descriptors[i]+8,4);memcpy(&n,descriptors[i]+16,4);if (n==network)return id;}return 0;}
static void *unit(uint32_t handle)
{for (unsigned i=0;i<6;++i) {uint32_t h;memcpy(&h,descriptors[i]+12,4);if(h==handle && (i!=5 || shield_unit_present))return objects[i];}return NULL;}
static int authority(HfMod *m,uint32_t entity) {(void)m;return describe(entity)?1:-1;}
static uintptr_t global(HfMod *m,const char *name)
{
 (void)m;
 if (!strcmp(name,"PlayerManager"))return (uintptr_t)&player_ptr;
 if (!strcmp(name,"HealthManager"))return (uintptr_t)&health_ptr;
 if (!strcmp(name,"WielderManager"))return (uintptr_t)&wielder_ptr;
 if (!strcmp(name,"GameMode"))return (uintptr_t)&mode_ptr;
 if (!strcmp(name,"EngineCore"))return (uintptr_t)&engine_ptr;
 if (!strcmp(name,"EntityManager"))return (uintptr_t)&entity_manager_ptr;
 return 0;
}
static const float *node_pos(uint32_t handle,int32_t node) {(void)handle;(void)node;static float p[3]={2,3,4};return p;}
static void make_descriptor(unsigned i,uint32_t id,uint32_t net,HfRef resource,void *world)
{uint32_t handle=1000+id;if(i==5)shield_unit_present=true;memcpy(descriptors[i],&resource,8);memcpy(descriptors[i]+8,&id,4);memcpy(descriptors[i]+12,&handle,4);memcpy(descriptors[i]+16,&net,4);memcpy(objects[i]+0x18,&world,8);}
#include "encounter_cues.h"
int main(void)
{
 HfApi mock={.size=sizeof(HfApi),.log=log_nothing,.read=memread,.write=memwrite,.global=global,.is_authority=authority,.entity_of_network=resolve};
 const HfApi *pointer=&mock;owner=(HfMod *)&pointer;api=&mock;initialization_committed=true;

 void *world=mission;game_mode.mission=world;uint32_t one=1,two=2;memcpy(mission+0x14,&one,4);engine.world_count=1;engine.worlds=&world;
 make_descriptor(0,101,11,HELLDIVER_AVATAR,world);make_descriptor(1,102,12,HELLDIVER_AVATAR,world);
 make_descriptor(2,201,21,UINT64_C(0x1111),world);make_descriptor(3,202,22,UINT64_C(0x1111),world);
 make_descriptor(4,301,31,UINT64_C(0x2222),world);make_descriptor(5,401,41,UINT64_C(0x3333),world);
 memcpy(players+0x84,&two,4);
 for(unsigned i=0;i<2;++i) {uint64_t peer=900+i;void *d=descriptors[i];memcpy(players+0x2c8+0x38*i,&peer,8);memcpy(players+0xe8+8*i,&d,8);}
 for(unsigned i=0;i<8;++i)buckets[i][0]=UINT32_MAX;
 buckets[101%8][0]=101;buckets[101%8][1]=0;buckets[102%8][0]=102;buckets[102%8][1]=1;
 struct {void *b;uint32_t capacity,empty,multiplier;} map={buckets,8,UINT32_MAX,1};
 memcpy((uint8_t *)&health_manager+0x1030,&map,20);health_manager.count=2;health_manager.records=health_rows;
 memcpy((uint8_t *)&wielders+0x30,&map,20);wielders.slots=wielder_rows;
 for(unsigned i=0;i<2;++i) {int32_t hp=100;uint32_t held=201+i;memcpy(health_rows[i]+0x14,&hp,4);memcpy(wielder_rows[i],&held,4);}
 describe_entity=describe;unit_from_handle=unit;node_position=node_pos;
 test_encounter_cues(&mock);
 /* Independent two-second blindness: absolute clock, only selected living
  * avatars, replay cannot extend it; no native status table write is needed. */
 const ULONGLONG blind_now=GetTickCount64();
 FinaleBlindPacket blind={.serial=1,.host_tick=combat_host_tick(blind_now)-300u,.duration=2000,.count=1,.networks={11}};
 assert(finale_blind_packet_valid(&blind));accept_finale_blind(&blind,101,blind_now);
 assert(finale_blind_visible() && finale_blind_visual.end==blind_now+1700 && finale_blind_visual.avatar==101);
 const ULONGLONG deadline=finale_blind_visual.end;accept_finale_blind(&blind,101,blind_now+500);assert(finale_blind_visual.end==deadline);
 assert(!finale_blind_opacity(1000,1000,3000) && fabsf(finale_blind_opacity(1080,1000,3000)-.96f)<.001f &&
     finale_blind_opacity(2999,1000,3000)<.01f && !finale_blind_opacity(3000,1000,3000));
 HfDraw draw={.size=sizeof draw,.width=1920,.height=1080,.rect=blind_rect};draw_finale_blind(&draw);assert(blind_draws==1);
 local_player_avatar=102;tick_finale_blind(blind_now);assert(!finale_blind_visible());
 clear_finale_blind();blind.serial=2;blind.host_tick=combat_host_tick(blind_now)-1500u;
 accept_finale_blind(&blind,101,blind_now);assert(finale_blind_visual.end==blind_now+500);
 clear_finale_blind();blind.serial=3;blind.host_tick=combat_host_tick(blind_now)-2200u;
 accept_finale_blind(&blind,101,blind_now);assert(!finale_blind_visible());
 blind.serial=4;blind.host_tick=combat_host_tick(blind_now);blind.networks[0]=12;
 accept_finale_blind(&blind,101,blind_now);assert(!finale_blind_visible());
 blind.serial=5;blind.networks[0]=11;blind.count=2;blind.networks[1]=11;assert(!finale_blind_packet_valid(&blind));
 blind.count=1;blind.duration=8000;assert(!finale_blind_packet_valid(&blind));
 clear_finale_blind();blind.serial=6;blind.duration=2000;blind.host_tick=combat_host_tick(blind_now)+1000;
 accept_finale_blind(&blind,101,blind_now);assert(!finale_blind_has_received && !finale_blind_visible());
 accept_finale_blind(&blind,101,blind_now+800);assert(finale_blind_visual.start==blind_now+1000 && finale_blind_visual.end==blind_now+3000);
 clear_finale_blind();local_player_avatar=101;
 puts("PASS: Boss blindness clock/targets/replay/death isolation");
 return 0;
}
