/* Exercises production peer/ownership/replay and native link/drop paths. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(c) do {if (!(c)) {fprintf(stderr,"FAIL equipment %d: %s\n",__LINE__,#c);exit(1);}} while (0)
static uint8_t players[0x500],health_rows[2][0x1b8],wielder_rows[2][0x1d0],descriptors[6][24],objects[6][0x200],mission[32];
static HfHealthManager health_manager;static HfWielderManager wielders;static HfGameMode game_mode;static HfEngineCore engine;
static HfShieldManager shields;static HfShield fixture_shield_settings;
static uint32_t shield_map[1][2]={{401,0}};static uint8_t shield_rows[0x88],shield_live[0x14];
static void *shield_bindings[1]={&fixture_shield_settings},*shield_ptr=&shields;
static void *player_ptr=players,*health_ptr=&health_manager,*wielder_ptr=&wielders,*mode_ptr=&game_mode,*engine_ptr=&engine,*entity_manager_ptr=players;
static uint32_t buckets[8][2];static bool link_succeeds,spawn_succeeds=true,reenter_spawn;
static unsigned local_writes,spawn_calls,remove_calls;static void *spawn_contexts[8];
static bool shield_unit_present=true,reenter_remove;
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
 if (!strcmp(name,"ShieldManager"))return (uintptr_t)&shield_ptr;
 return 0;
}
static void native_link(void *world,void *child,int32_t node,void *parent,uint16_t parent_node)
{(void)world;(void)node;(void)parent_node;if(link_succeeds)memcpy((uint8_t *)child+0x1d0,&parent,8);}
static void position(uint32_t handle,int32_t node,const float *p) {(void)handle;(void)node;(void)p;++local_writes;}
static void rotation(uint32_t handle,int32_t node,const float *q) {(void)handle;(void)node;(void)q;}
static const float *node_pos(uint32_t handle,int32_t node) {(void)handle;(void)node;static float p[3]={2,3,4};return p;}
static uint32_t *spawn(uint32_t *out,uint64_t resource,void *info)
{
 assert(resource==HF_ENTITY_SUPPLIES);assert(spawn_calls<8);
 memcpy(&spawn_contexts[spawn_calls],(uint8_t *)info+0x48,8);++spawn_calls;
 if(reenter_spawn)assert(!drop_pack_supply(301,(float[3]){1,2,3},GetTickCount64()));
 *out=spawn_succeeds ? 500+spawn_calls : 0;
 return out;
}
static void remove_native(void *manager,uint32_t entity)
{(void)manager;assert(entity==401);++remove_calls;if(reenter_remove)retire_ally_shield(&ally_barriers[0]);memset(descriptors[5],0,8);}
static uint8_t *shield_record_of(void *binding) {return binding;}
static void make_descriptor(unsigned i,uint32_t id,uint32_t net,HfRef resource,void *world)
{uint32_t handle=1000+id;if(i==5)shield_unit_present=true;memcpy(descriptors[i],&resource,8);memcpy(descriptors[i]+8,&id,4);memcpy(descriptors[i]+12,&handle,4);memcpy(descriptors[i]+16,&net,4);memcpy(objects[i]+0x18,&world,8);}
int main(void)
{
 HfApi mock={.size=sizeof(HfApi),.log=log_nothing,.read=memread,.write=memwrite,.global=global,.is_authority=authority,.entity_of_network=resolve};
 const HfApi *pointer=&mock;owner=(HfMod *)&pointer;api=&mock;initialization_committed=true;
 elemental_ally_entity=0x1111;experimental_pack_entity=0x2222;ally_barrier_entity=0x3333;
 void *world=mission;game_mode.mission=world;uint32_t one=1,two=2;memcpy(mission+0x14,&one,4);engine.world_count=1;engine.worlds=&world;
 make_descriptor(0,101,11,HELLDIVER_AVATAR,world);make_descriptor(1,102,12,HELLDIVER_AVATAR,world);
 make_descriptor(2,201,21,elemental_ally_entity,world);make_descriptor(3,202,22,elemental_ally_entity,world);
 make_descriptor(4,301,31,experimental_pack_entity,world);make_descriptor(5,401,41,ally_barrier_entity,world);
 memcpy(players+0x84,&two,4);
 for(unsigned i=0;i<2;++i) {uint64_t peer=900+i;void *d=descriptors[i];memcpy(players+0x2c8+0x38*i,&peer,8);memcpy(players+0xe8+8*i,&d,8);}
 for(unsigned i=0;i<8;++i)buckets[i][0]=UINT32_MAX;
 buckets[101%8][0]=101;buckets[101%8][1]=0;buckets[102%8][0]=102;buckets[102%8][1]=1;
 struct {void *b;uint32_t capacity,empty,multiplier;} map={buckets,8,UINT32_MAX,1};
 memcpy((uint8_t *)&health_manager+0x1030,&map,20);health_manager.count=2;health_manager.records=health_rows;
 memcpy((uint8_t *)&wielders+0x30,&map,20);wielders.slots=wielder_rows;
 for(unsigned i=0;i<2;++i) {int32_t hp=100;uint32_t held=201+i;memcpy(health_rows[i]+0x14,&hp,4);memcpy(wielder_rows[i],&held,4);}
 describe_entity=describe;unit_from_handle=unit;node_position=node_pos;original_world_link=native_link;
 set_local_position=position;set_local_rotation=rotation;remove_entity=remove_native;request_entity_spawn=spawn;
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
 equipment_probe.avatar=102;tick_finale_blind(blind_now);assert(!finale_blind_visible());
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
 clear_finale_blind();equipment_probe.avatar=101;
 assert(barrier_peer_owns_avatar(900,101) && !barrier_peer_owns_avatar(900,102));equipment_epoch=77;
 BarrierRequest request={COMBAT_WIRE_MAGIC,COMBAT_WIRE_VERSION,WIRE_BARRIER_REQUEST,1,11,21,1,77};
 HfMessageEvent event={.info={.size=sizeof event},.from=900,.bytes=sizeof request};memcpy(event.data,&request,sizeof request);
 accept_barrier_request(&event);assert(barrier_inputs[1].enabled && barrier_inputs[1].sequence==1);
 request.sequence=2;request.epoch=76;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(barrier_inputs[1].sequence==1);
 request.epoch=77;event.from=901;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(!barrier_inputs[2].peer);
 event.from=900;request.sequence=1;request.enabled=0;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(barrier_inputs[1].enabled);
 request.sequence=2;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(!barrier_inputs[1].enabled);
 request=(BarrierRequest){COMBAT_WIRE_MAGIC,COMBAT_WIRE_VERSION,WIRE_BARRIER_REQUEST,1,12,22,1,77};event.from=901;memcpy(event.data,&request,sizeof request);
 accept_barrier_request(&event);assert(barrier_inputs[2].enabled && barrier_inputs[2].weapon==22);
 uint32_t transferred=201;memcpy(wielder_rows[1],&transferred,4);memset(wielder_rows[0],0,4);
 request.sequence=2;request.weapon=21;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(barrier_inputs[2].weapon==21);
 request.avatar=11;request.sequence=3;event.from=900;memcpy(event.data,&request,sizeof request);accept_barrier_request(&event);assert(!barrier_inputs[1].enabled);
 AllyBarrierState shield={.entity=401,.weapon=201};
 assert(!link_ally_shield(&shield,201) && !local_writes);
 link_succeeds=true;assert(link_ally_shield(&shield,201) && local_writes==1);
 engine.world_count=0;assert(!link_ally_shield(&shield,201));engine.world_count=1;
 shields.map=shield_map;shields.capacity=1;shields.bindings=shield_bindings;shields.rows=shield_rows;shields.live=shield_live;
 fixture_shield_settings.durability=250;uint32_t body=1;memcpy(shield_rows,&body,4);shield_record=shield_record_of;
 shield.linked=true;BarrierChargeCache *charge=barrier_charge_cache(201,true);assert(charge);
 /* An initialized body with zero charge but no broken/previous-positive
  * evidence is still waiting, not an accepted shield break. */
 update_ally_shield(&shield,201,1000);assert(!charge->known && !remove_calls);
 float energy=250;memcpy(shield_live+4,&energy,4);charge->known=true;charge->health=120;
 update_ally_shield(&shield,201,1100);memcpy(&energy,shield_live+4,4);assert(energy==120 && charge->health==120);
 energy=80;memcpy(shield_live+4,&energy,4);update_ally_shield(&shield,201,1200);assert(charge->health==80);
 update_ally_shield(&shield,0,1300);assert(remove_calls==1 && charge->health==80);
 assert(charge->retiring_entity==401 && !barrier_previous_retired(charge));
 update_ally_shield(&shield,0,1350);assert(shield.entity==401 && remove_calls==1);
 shield_unit_present=false;assert(barrier_previous_retired(charge));
 update_ally_shield(&shield,0,1400);assert(!shield.entity && charge==barrier_charge_cache(201,false));
 make_descriptor(5,401,42,ally_barrier_entity,world);shield=(AllyBarrierState){.entity=401,.weapon=201,.linked=true};
 energy=250;memcpy(shield_live+4,&energy,4);update_ally_shield(&shield,201,1500);
 memcpy(&energy,shield_live+4,4);assert(energy==80); /* transfer/aim release cannot refill the gun */
 energy=0;memcpy(shield_live+4,&energy,4);shield_live[2]=1;update_ally_shield(&shield,201,1600);
 assert(charge->broken_until==7600 && remove_calls==2);
 update_ally_shield(&shield,201,1700);assert(shield.entity==401 && shield.next_spawn==7600);
 shield_unit_present=false;update_ally_shield(&shield,201,1800);assert(!shield.entity && shield.next_spawn==7600);
 make_descriptor(5,401,43,ally_barrier_entity,world);shield=(AllyBarrierState){.entity=401,.weapon=201};
 assert(link_ally_shield(&shield,201));uint32_t recycled=44;memcpy(descriptors[5]+16,&recycled,4);
 const unsigned writes=local_writes;retire_ally_shield(&shield);
 assert(remove_calls==2 && !shield.remove_requested && !link_ally_shield(&shield,201) && local_writes==writes);
 update_ally_shield(&shield,0,1900);assert(shield.entity==401); /* old unit still owned by this slot */
 make_descriptor(5,401,45,ally_barrier_entity,world);shield=(AllyBarrierState){.entity=401,.weapon=201};assert(link_ally_shield(&shield,201));
 engine.world_count=0;retire_ally_shield(&shield);assert(remove_calls==2);engine.world_count=1;
 ally_barriers[0]=(AllyBarrierState){.entity=401,.weapon=201};assert(link_ally_shield(&ally_barriers[0],201));
 ally_barriers[0].context[0]=0xa5;reenter_remove=true;reset_equipment_actions();reenter_remove=false;
 assert(remove_calls==3 && ally_barriers[0].entity==401 && ally_barriers[0].retiring && ally_barriers[0].context[0]==0xa5);
 update_ally_shield(&ally_barriers[0],201,2000);assert(ally_barriers[0].entity==401 && remove_calls==3);
 shield_unit_present=false;update_ally_shield(&ally_barriers[0],0,2100);assert(!ally_barriers[0].entity);
 supply_package_ready=true;const ULONGLONG now=GetTickCount64();reenter_spawn=true;
 assert(drop_pack_supply(301,(float[3]){1,2,3},now));reenter_spawn=false;
 assert(spawn_calls==1 && !drop_pack_supply(301,(float[3]){1,2,3},now));
 for(unsigned i=1;i<4;++i)assert(drop_pack_supply(301,(float[3]){1,2,3},now+700*i));
 assert(spawn_calls==4 && !drop_pack_supply(301,(float[3]){1,2,3},now+4000));
 for(unsigned i=0;i<4;++i)for(unsigned j=i+1;j<4;++j)assert(spawn_contexts[i]!=spawn_contexts[j]);
 uint32_t new_identity=32;memcpy(descriptors[4]+16,&new_identity,4);spawn_succeeds=false;
 assert(!drop_pack_supply(301,(float[3]){1,2,3},now+5000) && pack_supplies[0].dropped==0);
 puts("PASS: equipment peer/avatar/weapon ownership; independent players; stale epoch/replay/disable; transfer refusal; link-result/world refusal; shield unready/real charge/aim-release-transfer preservation/break cooldown; four charges per pack; per-charge contexts; reentrant cooldown; reused network identity; failed spawn keeps charge");
 return 0;
}
