/* Runs the production AI/controller against native-layout records and a
 * collision-resolving MoveObject double. This is not an in-game acceptance. */
#include <windows.h>
static ULONGLONG fixture_time=10000;
static ULONGLONG fixture_clock(void) {return fixture_time;}
#define GetTickCount64 fixture_clock
#include "../src/ring_warden.c"
#undef GetTickCount64
#define CHECK(x) do {if (!(x)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}} while (0)
#define CHECK_CLOSE(a,b) CHECK(fabsf((a)-(b))<.001f)
static HfMotionManager motion;
static HfGameMode mode;
static HfEngineCore core;
static HfHealthManager health;
static void *motion_ptr=&motion,*mode_ptr=&mode,*core_ptr=&core,*health_ptr=&health;
static uint8_t mission[32],objects[3][32],descriptors[3][24],component[24];
static void *worlds[1],*motion_descriptors[2];
static uint8_t records[2*0x84],positions[2*0xA4],sources[2*0x2C],health_records[2*0x1B8];
static uint32_t motion_buckets[8][2],health_buckets[8][2];
static float actual[3][3],submitted[3],commands[2][7],consumed[3];
static unsigned velocity_calls,root_calls,native_calls,mutation;
static bool wall,read_fail;
static bool wrong_layout;
static uintptr_t fixture_module(const char *name,size_t *size)
{*size=0x600000;return !strcmp(name,"game.dll") ? 0x10000000 : 0;}
static int fixture_signature(uintptr_t address,const char *pattern)
{return address>=0x1059FED0 && address<0x105A1894 && pattern && !wrong_layout;}
static int authority=1;
static uint8_t share_bytes[64];static uint32_t share_size;static int share_error;
static int memory_read(uintptr_t p,void *out,size_t n) {if (!p || read_fail) return 1;memcpy(out,(void *)p,n);return 0;}
static void quiet_log(HfMod *m,const char *format,...) {(void)m;(void)format;}
static int is_authority(HfMod *m,uint32_t e) {(void)m;(void)e;return authority;}
#include "boss_sweep.h"
static uintptr_t global(HfMod *m,const char *name)
{
    (void)m;
    if (!strcmp(name,"ProjectileSystem")) return (uintptr_t)&path_pool_ptr;
    if (!strcmp(name,"MotionManager")) return (uintptr_t)&motion_ptr;
    if (!strcmp(name,"GameMode")) return (uintptr_t)&mode_ptr;
    if (!strcmp(name,"EngineCore")) return (uintptr_t)&core_ptr;
    if (!strcmp(name,"HealthManager")) return (uintptr_t)&health_ptr;
    return 0;
}
static uint8_t *descriptor(uint32_t e) {return e>=42 && e<=44 ? descriptors[e-42] : NULL;}
static void *unit(uint32_t u) {return u>=90 && u<=92 ? objects[u-90] : NULL;}
static uint64_t resource(uint32_t u) {return u==90 ? unit_resource : 0;}
static const float *point(uint32_t u,int32_t n) {(void)n;return u>=90 && u<=92 ? actual[u-90] : NULL;}
static void root(uint32_t u,int32_t n,const float *p) {CHECK(u==90 && n==0);memcpy(actual[0],p,12);++root_calls;}
static int share_set(HfMod *m,uint64_t k,const void *p,uint32_t n)
{(void)m;(void)k;CHECK(n<=64);if (n) memcpy(share_bytes,p,n);share_size=n;return share_error;}
static uint32_t share_get(HfMod *m,uint64_t k,void *p,uint32_t n)
{(void)m;(void)k;if (n<share_size) return 0;memcpy(p,share_bytes,share_size);return share_size;}
static void velocity(void *unused,uint32_t e,const float *v)
{
    (void)unused;CHECK(e==42);uint32_t i;CHECK(native_index((uint8_t *)&motion+0x48A0,42,&i));
    memcpy((uint8_t *)motion.records+i*0x84,v,12);memcpy((uint8_t *)motion.positions+i*0xA4+12,v,12);memcpy(submitted,v,12);++velocity_calls;
}
static void native_move(void *m,uint32_t i,float dt,uint64_t a,uint64_t b,uint64_t c)
{
    (void)a;(void)b;(void)c;CHECK(m==&motion);++native_calls;
    float *out=(float *)((uint8_t *)motion.positions+i*0xA4);
    float *from=(float *)((uint8_t *)motion.sources+i*0x2C);
    float *v=(float *)((uint8_t *)motion.records+i*0x84);
    /* Build 25480438 reads a separate 28-byte motion command before
     * resolving travel. The old mock incorrectly integrated the velocity
     * record itself, so SetVelocity alone always passed the test. */
    float *input=NULL;memcpy(&input,(uint8_t *)&motion+0x48C0,sizeof input);
    uint8_t *source=(uint8_t *)motion.sources+i*0x2C;
    if (!source[0x20] || !input) return;
    input+=7*i;
    for (unsigned j=0;j<3;++j) {
        consumed[j]=input[j]*input[3]+input[4+j];input[4+j]=0;
        v[j]=consumed[j];out[j]=from[j]+v[j]*dt;
    }
    if (wall) out[0]=from[0]; // represents a wall hit resolved by the game
    out[2]-=2; // gravity/ground result; only the Boss hover axis is overridden
    memcpy(from,out,12);
    if (mutation==1) ++combat_epoch;
    if (mutation==2) motion.sources=NULL;
    if (mutation==3) memcpy(descriptors[0]+12,&(uint32_t){91},4);
}
static void map_setup(void *header,uint32_t buckets[8][2],uint32_t key,uint32_t index)
{
    struct {void *b;uint32_t capacity,empty,multiplier;} h={buckets,8,0,1};
    memset(buckets,0,8*8);buckets[key%8][0]=key;buckets[key%8][1]=index;memcpy(header,&h,20);
}
static void locate(unsigned index)
{
    motion_buckets[42%8][1]=index;motion_descriptors[index]=component;
    memcpy(records+index*0x84+0x3C,&(int32_t){-1},4);
    sources[index*0x2C+0x20]=1;sources[index*0x2C+0x1C]=4;
    memcpy(sources+index*0x2C,actual[0],12);memcpy(positions+index*0xA4,actual[0],12);
}
static void reset(void)
{
    static HfApi mock={.module_base=fixture_module,.code_matches=fixture_signature,.size=sizeof(HfApi),.read=memory_read,.global=global,.log=quiet_log,.is_authority=is_authority,.share_set=share_set,.share_get=share_get};
    static const HfApi *pointer=&mock;api=&mock;owner=(HfMod *)&pointer;
    memset(&boss,0,sizeof boss);memset(&last_spell,0,sizeof last_spell);
    memset(records,0,sizeof records);memset(positions,0,sizeof positions);memset(sources,0,sizeof sources);
    memset(&boss_motion_intent,0,sizeof boss_motion_intent);memset(&boss_motion_result,0,sizeof boss_motion_result);
    memset(observed_players,0,sizeof observed_players);memset(&health,0,sizeof health);
    clear_motion_navigation();initialization_committed=runtime_core_ready=true;combat_authority_lost=false;
    boss_xy_layout=0;wrong_layout=false;
    authority=1;read_fail=false;wall=false;mutation=0;fixture_time=10000;velocity_calls=root_calls=native_calls=0;
    combat_epoch=99;boss_resource=0xB055;unit_resource=0xCAFE;
    boss.entity=42;boss.network=INVALID_NETWORK;boss.phase=1;boss.has_target=true;boss.target=43;
    boss.hover_initialized=true;boss.motion_index=UINT32_MAX;
    memcpy(boss.hover_anchor,(float[3]){0,0,2.8f},12);memcpy(boss.hover_target,(float[3]){45,0,0},12);
    memcpy(actual[0],(float[3]){0,0,5},12);memcpy(actual[1],(float[3]){45,0,0},12);memcpy(actual[2],(float[3]){35,20,0},12);
    for (unsigned i=0;i<3;++i) {
        memcpy(descriptors[i],&boss_resource,8);memcpy(descriptors[i]+8,&(uint32_t){42+i},4);
        memcpy(descriptors[i]+12,&(uint32_t){90+i},4);memcpy(descriptors[i]+16,&(uint32_t){77+i},4);
        memcpy(descriptors[i]+20,&(uint32_t){1},4);memcpy(objects[i]+24,&(void *){mission},8);
    }
    memcpy(component,descriptors[0],24);worlds[0]=mission;core.world_count=1;core.worlds=worlds;
    mode.mission=mission;memcpy(mission+0x14,&(uint32_t){1},4);
    motion=(HfMotionManager){.count=2,.descriptors=motion_descriptors,.records=records,.positions=positions,.sources=sources};
    memset(commands,0,sizeof commands);memset(consumed,0,sizeof consumed);
    memcpy((uint8_t *)&motion+0x48C0,&(void *){commands},sizeof(void *));
    map_setup((uint8_t *)&motion+0x48A0,motion_buckets,42,0);locate(0);
    health.count=2;health.records=health_records;memset(health_records,0,sizeof health_records);
    map_setup((uint8_t *)&health+0x1030,health_buckets,43,0);health_buckets[44%8][0]=44;health_buckets[44%8][1]=1;
    memcpy(health_records+0x14,&(int32_t){100},4);memcpy(health_records+0x1B8+0x14,&(int32_t){100},4);
    unit_from_handle=unit;unit_resource_name=resource;describe_entity=descriptor;node_position=point;
    set_local_position=root;set_velocity=velocity;original_move_object=native_move;path_reset();
    familiar_defeated=false;familiar_return_until=0;familiar_entity=0;finale_lock=0;
    hover_motion_index=hover_position_written=0;remote_flight_active=remote_flight_received=false;
    next_flight_share=flight_sequence=0;share_error=0;extended_party=extended_roster_valid=false;
}
static void frame(void)
{
    steer_boss(actual[0],.1f);uint32_t i;CHECK(native_index((uint8_t *)&motion+0x48A0,42,&i));
    move_object(&motion,i,.1f,0,0,0);apply_flight_root(90);
    fixture_time+=100;
}
static void identities(void)
{
    reset();BossMotionBinding binding;CHECK(motion_matches(motion.descriptors,0));CHECK(boss_motion_binding(&motion,0,&binding));
    boss.network=78;CHECK(!motion_matches(motion.descriptors,0));boss.network=77;CHECK(motion_matches(motion.descriptors,0));
    for (unsigned off=0;off<=20;off+=4) {
        uint32_t saved;memcpy(&saved,component+off,4);uint32_t bad=off==20 ? 0 : saved+1;
        memcpy(component+off,&bad,4);CHECK(!motion_matches(motion.descriptors,0));memcpy(component+off,&saved,4);
    }
    core.world_count=0;CHECK(!motion_matches(motion.descriptors,0));core.world_count=1;
    steer_boss(actual[0],.1f);CHECK(velocity_calls==1 && boss.motion_index==0);
    motion.count=0;steer_boss(actual[0],.1f);CHECK(velocity_calls==1 && !hover_motion_index);
    motion.count=2;locate(1);motion_descriptors[0]=NULL;
    steer_boss(actual[0],.1f);CHECK(velocity_calls==2 && boss.motion_index==1 && hover_motion_index==2);
    read_fail=true;steer_boss(actual[0],.1f);CHECK(velocity_calls==2);read_fail=false;
    steer_boss(actual[0],.1f);CHECK(velocity_calls==3);
    authority=0;steer_boss(actual[0],.1f);CHECK(velocity_calls==3);
    puts("PASS: live network identity, unit/resource/world/live guards, record disappearance and relocation recovery, authority loss");
}
static void movement(void)
{
    reset();frame();CHECK(actual[0][0]>0 && boss.motion_state==MOVE_APPROACH && motion_navigation.status==NAV_CLEAR);
    for (unsigned i=0;i<60;++i) frame();CHECK(actual[0][0]>10);CHECK(hypotf(submitted[0],submitted[1])<=4.001f);
    reset();wall=true;for (unsigned i=0;i<30;++i) frame();CHECK_CLOSE(actual[0][0],0);CHECK(fabsf(actual[0][1])>.1f);
    reset();memcpy(boss.hover_target,(float[3]){24,0,0},12);frame();CHECK(boss.motion_state==MOVE_ORBIT && fabsf(submitted[1])>.1f);
    reset();memcpy(boss.hover_target,(float[3]){8,0,0},12);frame();CHECK(boss.motion_state==MOVE_SIDESTEP);
    reset();boss.has_target=false;actual[0][0]=20;locate(0);frame();CHECK(submitted[0]<0 && boss.motion_state==MOVE_RETURN);
    reset();boss.motion_recover_until=fixture_time+500;frame();CHECK(!submitted[0] && !submitted[1] && boss.motion_state==MOVE_RECOVER);
    reset();boss.phase=3;boss.casting=true;
    for (unsigned i=0;i<60;++i) frame();CHECK_CLOSE(actual[0][2],50);CHECK_CLOSE(actual[0][0],0);CHECK(boss.motion_state==MOVE_CAST_LOCK);
    // Familiar not yet spawned or temporarily absent must not fake its death.
    CHECK(!familiar_entity && !familiar_defeated);frame();CHECK_CLOSE(actual[0][2],50);
    familiar_defeated=true;familiar_return_until=fixture_time+12000;boss.casting=false;boss.preparing_bolt=true;
    for (unsigned i=0;i<60;++i) frame();CHECK_CLOSE(actual[0][2],5);CHECK_CLOSE(actual[0][0],0);
    puts("PASS: approach/orbit/sidestep/return, verified paths, native wall XY preserved, speed cap, casting rise and confirmed-death descent");
}
static void commit_guards(void)
{
    for (unsigned change=1;change<=3;++change) {
        reset();boss.phase=3;steer_boss(actual[0],.1f);mutation=change;
        move_object(&motion,0,.1f,0,0,0);CHECK(!hover_position_written && native_calls==1);
        apply_flight_root(90);CHECK(!root_calls);
    }
    reset();frame();const unsigned before=root_calls;fixture_time+=600;apply_flight_root(90);CHECK(root_calls==before);
    reset();steer_boss(actual[0],.1f);BossMotionTick tick=boss_motion_begin(&motion,0,.1f);CHECK(tick.active);
    void *readonly=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);CHECK(readonly);
    memcpy(readonly,positions,sizeof positions);motion.positions=readonly;
    tick=boss_motion_begin(&motion,0,.1f);DWORD old;CHECK(VirtualProtect(readonly,4096,PAGE_READONLY,&old));
    boss_motion_commit(&tick,&motion,0);CHECK(!hover_position_written);CHECK(VirtualFree(readonly,0,MEM_RELEASE));
    puts("PASS: original called once; reentrant epoch/unit/buffer changes, readonly results and stale root samples cannot commit");
}
static void targeting_and_sync(void)
{
    reset();observed_players[0]=43;observed_players[1]=44;boss.target=INVALID_ENTITY;
    CHECK(select_target(actual[0],boss.hover_target) && boss.target==44);
    memcpy(health_records+0x1B8+0x14,&(int32_t){0},4);CHECK(select_target(actual[0],boss.hover_target) && boss.target==43);
    actual[1][0]=200;CHECK(!select_target(actual[0],boss.hover_target));
    reset();boss.phase=3;boss.casting=true;frame();sync_flight_height(fixture_time);
    CHECK(share_size>=sizeof(FlightSnapshot) && share_size<=64);
    // Encounter generation is scoped in the shared row key.
    FlightSnapshot packet;memcpy(&packet,share_bytes,sizeof packet);
    CHECK(packet.protocol==3 && packet.phase==3);CHECK_CLOSE(packet.position[2],actual[0][2]);CHECK_CLOSE(packet.target_z,50);
    CHECK(packet.position[2]<packet.target_z);
    authority=0;boss.phase=1;boss.flight_target_z=0;sync_flight_height(fixture_time);
    CHECK(remote_flight_active && boss.phase==3);CHECK_CLOSE(boss.flight_target_z,50);
    packet.target_z=NAN;memcpy(share_bytes,&packet,sizeof packet);sync_flight_height(fixture_time);CHECK(!remote_flight_active);
    authority=1;share_error=1;next_flight_share=0;sync_flight_height(fixture_time);CHECK(next_flight_share==fixture_time+250);
    puts("PASS: living target selection/reselection/range, actual versus target altitude snapshot, invalid snapshot and send-failure backoff");
}
static void motion_input(void)
{
    reset();
    for (unsigned i=0;i<60;++i) {
        steer_boss(actual[0],1.f/60);CHECK(!commands[0][4] && !commands[0][5]);
        move_object(&motion,0,1.f/60,0,0,0);apply_flight_root(90);
        CHECK_CLOSE(consumed[0],submitted[0]);CHECK_CLOSE(consumed[1],submitted[1]);
        CHECK(!commands[0][4] && !commands[0][5]);fixture_time+=17;
    }
    CHECK(actual[0][0]>3 && actual[0][0]<=4.001f);
    printf("PASS: mode 4, 60 native steps, %.3f m horizontal in one second, one-shot cleared\n",actual[0][0]);
    reset();commands[0][4]=-1.25f;commands[0][6]=.5f;frame();
    CHECK_CLOSE(consumed[0],-1.25f);CHECK_CLOSE(consumed[2],.5f);CHECK_CLOSE(actual[0][0],-.125f);
    reset();commands[0][1]=1;commands[0][3]=2;frame();CHECK_CLOSE(consumed[0],0);CHECK_CLOSE(consumed[1],2);
    reset();commands[0][6]=.25f;frame();CHECK(consumed[0]>0);CHECK_CLOSE(consumed[2],.25f);
    reset();locate(1);commands[0][4]=.875f;frame();CHECK_CLOSE(commands[0][4],.875f);CHECK(actual[0][0]>0);
    reset();wrong_layout=true;boss.phase=3;frame();CHECK_CLOSE(actual[0][0],0);CHECK(actual[0][2]>5);
    reset();sources[0x1C]=3;frame();CHECK_CLOSE(actual[0][0],0);
    reset();sources[0x21]=1;frame();CHECK_CLOSE(actual[0][0],0);
    reset();records[0xD]=1;frame();CHECK_CLOSE(actual[0][0],0);
    reset();memcpy(records,&(float){30},4);frame();CHECK_CLOSE(actual[0][0],0);
    reset();steer_boss(actual[0],.1f);fixture_time+=151;
    move_object(&motion,0,.1f,0,0,0);CHECK_CLOSE(consumed[0],0);
    reset();steer_boss(actual[0],.1f);boss.casting=true;move_object(&motion,0,.1f,0,0,0);CHECK_CLOSE(consumed[0],0);
    reset();steer_boss(actual[0],.1f);authority=0;move_object(&motion,0,.1f,0,0,0);CHECK_CLOSE(consumed[0],0);
    reset();steer_boss(actual[0],.1f);++combat_epoch;move_object(&motion,0,.1f,0,0,0);CHECK_CLOSE(consumed[0],0);
    reset();steer_boss(actual[0],.1f);CHECK(!boss_motion_begin(&motion,1,.1f).active);
    void *ro=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READONLY);CHECK(ro);
    memcpy((uint8_t *)&motion+0x48C0,&ro,sizeof ro);
    CHECK(boss_motion_begin(&motion,0,.1f).drive==XY_BUFFER);CHECK(VirtualFree(ro,0,MEM_RELEASE));
    puts("PASS: preserves base/impulse/Z and other rows, mode/layout/flags/knockback/age/lock/authority/epoch/readonly guards");
}
#include "boss_walls.h"
int main(void) {identities();movement();motion_input();commit_guards();targeting_and_sync();test_boss_walls();return 0;}
