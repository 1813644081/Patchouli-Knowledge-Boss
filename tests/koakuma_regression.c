/* Exercise actual callbacks using the same mock world as the movement tests. */
#define main movement_test_entry
#include "boss_ai_regression.c"
#undef main
static unsigned requests,ordinary,budgeted,enabled,refresh,visible,hidden,write_count;
static void *manager32=mission;
#include "flight33.h"
static uintptr_t global32(HfMod *mod,const char *name)
{if (!strcmp(name,"ProjectileSystem")) return (uintptr_t)&pool33ptr;return !strcmp(name,"EntityManager") ? (uintptr_t)&manager32 : global(mod,name);}
static uint32_t state,network_id,actor_base;
static uint8_t hp_ext[2*0x1c],budget_bytes[0x1700];
static void *health_desc[2];
static HfHealth zones;
static bool entity_gone,unit_gone,fail_request,wrong_zone,reject_hp,late_head,aborted;
static int companion_authority;
static uint32_t game_state32(HfMod *mod) {return state;}
static uint64_t unit_type32(uint32_t u) {return u==90 ? unit_resource : u==91 || u==92 ? familiar_unit_resource : 0;}
static void *object32(uint32_t u) {return u==91 && unit_gone ? NULL : unit(u);}
static uint8_t *desc32(uint32_t e) {return e==43 && entity_gone ? NULL : descriptor(e);}
static int authority32(HfMod *m,uint32_t e) {return e==43 ? companion_authority : authority;}
static uint32_t resolve32(HfMod *m,uint32_t net) {return net==network_id && !entity_gone ? 43 : INVALID_ENTITY;}
static void *record32(HfMod *m,HfRef e,const char *name,uint32_t layout,uint32_t bytes)
{return e==familiar_resource && bytes==sizeof zones ? &zones : NULL;}
#include "zone_directory.h"
static void *zone32(uint64_t unused,void *record,uint32_t node)
{
    if (wrong_zone && node==0x8c5570c9u) return NULL;
    return lookup_directory(record,node);
}
static uint32_t actor32(uint32_t u,uint32_t name,uint32_t *index)
{
    CHECK(u==91 || u==92);
    for (unsigned i=0;i<56;++i) if (koakuma_actors[i].actor==name) {
        if (late_head && i==55) return UINT32_MAX;
        return actor_base+i;
    }
    return UINT32_MAX;
}
static void enable32(const uint32_t *ids,uint32_t n,int on)
{
    if (!on) return;
    for (unsigned i=0;i<n;++i) CHECK(ids[i]>=actor_base && ids[i]<actor_base+56);
    if (n==56) {++enabled;for (unsigned i=0;i<n;++i) CHECK(ids[i]==actor_base+i);}
}
static int physics32(uint32_t u,uint32_t mask,uint8_t *out)
{
    /* Delayed engine list containing legs only. Named lookup still resolves the full body. */
    static uint32_t legs[6];uint32_t *ptr=legs;
    for (unsigned i=0;i<6;++i) legs[i]=actor_base+6+i;
    memcpy(out,&ptr,8);memcpy(out+0x38,&(uint32_t){6},4);++refresh;return 1;
}
static void scale32(uint32_t u,int32_t n,const float *v)
{CHECK(n==96 && (u==91 || u==92));if (v[0]==1) ++visible;else ++hidden;}
static uint32_t count32(uint32_t u) {return 100;}
static void pos32(uint32_t u,int32_t n,const float *v) {CHECK(u==91 || u==92);memcpy(actual[u-90],v,12);}
static int write32(uintptr_t addr,const void *p,size_t n)
{
    if (addr>=(uintptr_t)&zones && addr+n<=(uintptr_t)&zones+sizeof zones) {memcpy((void *)addr,p,n);return 0;}
    CHECK(addr==(uintptr_t)(health_records+0x14) && n==4);++write_count;
    if (reject_hp) return 1;
    memcpy((void *)addr,p,n);return 0;
}
static uint8_t available32(uint64_t type,uint64_t name) {return type==UNIT_RESOURCE_TYPE && name==familiar_unit_resource;}
static void remove32(void *m,uint32_t e) {++ordinary;}
static void budget32(void *m,uint32_t i) {++budgeted;}
static void hp32(int32_t hp,uint32_t life)
{memcpy(health_records+0x14,&hp,4);memcpy(health_records+0x19c,&life,4);}
static uint32_t *request32(uint32_t *out,uint64_t type,void *input)
{
    CHECK(type==familiar_resource && input==familiar_request.input && familiar_request.generation);
    ++requests;CHECK(requests<10);
    if (fail_request) {*out=INVALID_ENTITY;return out;}
    *out=43;
    HfSpawnEvent event={.info.update=100*requests,.entity=43,.network=INVALID_NETWORK,.resource=type,.authority=1};
    spawned(owner,&event,NULL);spawned(owner,&event,NULL);
    tick_familiar(fixture_time,true);
    if (aborted) clear_familiar(false);
    return out;
}
static void prepare32(void)
{
    reset();static HfApi stub;stub=*api;
    stub.global=global32;stub.game_state=game_state32;stub.is_authority=authority32;stub.record=record32;stub.write=write32;
    stub.entity_of_network=resolve32;static const HfApi *ptr=&stub;owner=(HfMod *)&ptr;api=&stub;
    runtime_records_ready=runtime_projectiles_ready=true;
    pool_prepare33();
    entity_gone=unit_gone=fail_request=wrong_zone=reject_hp=late_head=aborted=false;
    ordinary=budgeted=enabled=refresh=visible=hidden=write_count=requests=0;
    state=HF_STATE_MISSION;companion_authority=1;network_id=78;actor_base=1000;
    node_count=count32;unit_resource_name=unit_type32;describe_entity=desc32;unit_from_handle=object32;
    set_local_scale=scale32;set_local_position=pos32;can_get_resource=available32;
    unit_physics_handles=physics32;actor_by_name=actor32;zone_of_node=zone32;enable_unit_actors=enable32;
    memset(&zones,0,sizeof zones);body_directory(&zones);
    CHECK(configure_rear_circle(&zones,true));
    request_entity_spawn=request32;remove_entity=remove32;original_budget_despawn=budget32;
    encounter_over=false;boss.phase=3;boss.network=77;
    clear_familiar(false);familiar_resource=0xABC;familiar_unit_resource=0xDEF;
    memcpy(descriptors[1],&familiar_resource,8);memcpy(descriptors[1]+16,&network_id,4);
    memset(hp_ext,0,sizeof hp_ext);memcpy(hp_ext+0x14,&(uint32_t){FAMILIAR_HEALTH},4);
    health_desc[0]=descriptors[1];health_desc[1]=descriptors[0];health.descriptors=health_desc;health.ext=hp_ext;hp32(FAMILIAR_HEALTH,0);
    memcpy(budget_bytes+0x1664,&(uint32_t){1},4);memcpy(budget_bytes+0x1690,&(uint32_t){43},4);
}
static void next32(unsigned dt)
{
    fixture_time+=dt;
    /* A completed clear-path sample may be consumed on the next call. */
    const bool pending=familiar_entity==0;
    tick_familiar(fixture_time,true);
    if (pending && !familiar_entity && flight.sweep.status==NAV_PENDING)
        tick_familiar(fixture_time,true);
}
static void guard32(void)
{
    prepare32();fail_request=true;next32(1);CHECK(requests==1 && !familiar_entity);
    fail_request=false;next32(1499);CHECK(requests==1);next32(1);
    CHECK(requests==2 && familiar_life.state==COMP_LIVE && familiar_network==78 && enabled && visible);
    HfSpawnEvent late={.entity=44,.resource=familiar_resource,.network=5};
    spawned(owner,&late,NULL);CHECK(familiar_entity==43 && familiar_life.spawn_update==200);
    for (unsigned i=0;i<6000;++i) {
        if (i%210==0) {remove_entity_unless_boss(mission,43);budget_despawn(budget_bytes,0);}
        next32(100);
    }
    CHECK(ordinary==0 && budgeted==0 && requests==2 && !familiar_defeated && enabled>100 && familiar_life.state==COMP_LIVE);
    remove_entity_unless_boss(mission,44);CHECK(ordinary==1);
    state=HF_STATE_PREPARE_MISSION;remove_entity_unless_boss(mission,43);budget_despawn(budget_bytes,0);
    CHECK(ordinary==2 && budgeted==1);
    prepare32();aborted=true;next32(10);CHECK(!familiar_entity && familiar_life.state==COMP_ENDED && ordinary==1);
    puts("PASS: reentrant spawn, failed request/backoff, mission exit, 600s simulated live protection, unrelated removal");
}
static void loss32(void)
{
    prepare32();late_head=true;next32(1);CHECK(!familiar_actors_ready && !enabled);
    late_head=false;wrong_zone=true;next32(250);CHECK(!familiar_actors_ready);
    wrong_zone=false;next32(250);CHECK(familiar_actors_ready);
    const uint32_t gen=familiar_life.generation;
    entity_gone=unit_gone=true;companion_authority=-1;next32(1);next32(8000);next32(60000);
    CHECK(requests==1 && familiar_entity==43 && !familiar_unit && familiar_life.state==COMP_MISSING);
    entity_gone=unit_gone=false;companion_authority=1;actor_base=2000;next32(100);
    CHECK(familiar_life.generation==gen && familiar_actors_ready && familiar_unit==91);
    unit_gone=true;memcpy(descriptors[1]+12,&(uint32_t){92},4);actor_base=3000;next32(100);
    CHECK(familiar_unit==92 && familiar_actors_ready && !familiar_object_current(91,objects[1]));
    core.world_count=0;next32(100);CHECK(!familiar_unit && !familiar_defeated);
    puts("PASS: late head/zone retry, transient loss >60s, unit rebound, retired world, current 56 actor handles");
}
static void recover32(void)
{
    prepare32();next32(1);hp32(7300,0);next32(100);
    CHECK(familiar_stage==2);uint32_t old=familiar_life.generation;
    /* Native removal reached the hook with its health component already detached. */
    health.count=0;remove_entity_unless_boss(mission,43);CHECK(ordinary==1 && familiar_life.removed);
    health.count=2;next32(100);CHECK(familiar_life.removed);
    entity_gone=true;companion_authority=-1;next32(1);next32(7000);CHECK(requests==1 && familiar_life.state==COMP_MISSING);
    unit_gone=true;next32(100);CHECK(familiar_life.state==COMP_REMOVED);
    next32(1001);CHECK(familiar_life.state==COMP_WAIT);next32(4999);CHECK(familiar_entity==43);
    next32(1);CHECK(!familiar_entity && familiar_restore_health==7300);
    authority=0;next32(3000);CHECK(requests==1);authority=1;
    entity_gone=unit_gone=false;companion_authority=1;health.count=2;hp32(FAMILIAR_HEALTH,0);
    network_id=321;memcpy(descriptors[1]+16,&network_id,4);actor_base=4000;
    reject_hp=true;next32(1);CHECK(familiar_restore_health==7300 && !familiar_unit);
    reject_hp=false;next32(100);
    CHECK(requests==2 && write_count==2 && familiar_stage==2 && familiar_life.health==7300 && familiar_actors_ready);
    CHECK(familiar_life.generation!=old && familiar_network==321 && familiar_unit==91);
#if !PATCHOULI_PLAYER
    familiar_log_hit(old,0x8c5570c9,8000);CHECK(!familiar_life.hit_groups);
    for (unsigned i=0;i<56;++i) familiar_log_hit(familiar_life.generation,koakuma_actors[i].node,8000);
    CHECK(familiar_life.hit_groups==255);
#endif
    HfKillEvent e={.victim=43,.info.update=100};killed(owner,&e,NULL);next32(100);CHECK(!familiar_defeated);
    e.info.update=201;killed(owner,&e,NULL);next32(100);CHECK(!familiar_defeated);
    hp32(0,2);boss.has_target=false;killed(owner,&e,NULL);next32(100);
    CHECK(familiar_defeated && !familiar_entity && hidden && familiar_life.state==COMP_DEAD && familiar_corpse_matches(43));
    unsigned h=hidden;next32(20000);CHECK(requests==2 && hidden==h);
    memcpy(descriptors[1]+16,&(uint32_t){99},4);CHECK(!familiar_corpse_matches(43));
    puts("PASS: witnessed removal and retirement, authority gate, health readback, stage 2 recovery, reused ID and stale kill, one terminal death");
}
static void remote32(void)
{
    prepare32();authority=0;
    FamiliarSnapshot n={.network=78,.stage=1,.protocol=FAMILIAR_PROTOCOL,.epoch=combat_epoch,.generation=10,.sequence=12,
        .boss_network=77,.position={6,4,6},.cast_age=UINT32_MAX};
    #define RECEIVE() do {share_set(owner,0,&n,sizeof n);tick_familiar(fixture_time,false);} while (0)
    entity_gone=true;RECEIVE();CHECK(!remote_familiar_received);
    entity_gone=false;RECEIVE();CHECK(familiar_unit==91 && remote_familiar_generation==10 && !requests);
    n.stage=3;RECEIVE();CHECK(!familiar_defeated);
    n.sequence=13;n.protocol=2;RECEIVE();CHECK(!familiar_defeated);
    n.protocol=FAMILIAR_PROTOCOL;n.epoch--;RECEIVE();CHECK(!familiar_defeated);
    n.epoch++;n.stage=2;n.generation=11;n.sequence=1;actor_base=5000;entity_gone=true;RECEIVE();
    CHECK(!familiar_entity && remote_pending_generation==11);
    n.generation=10;n.stage=3;n.sequence=55;RECEIVE();CHECK(!familiar_defeated);
    entity_gone=false;n.stage=2;n.generation=11;n.sequence=1;RECEIVE();
    CHECK(remote_familiar_generation==11 && familiar_stage==2 && familiar_actors_ready);
    n.generation=10;n.stage=3;n.sequence=999;RECEIVE();CHECK(!familiar_defeated);
    n.generation=11;n.sequence=2;RECEIVE();CHECK(familiar_defeated && !familiar_entity);
    n.sequence=3;n.stage=1;RECEIVE();CHECK(!familiar_entity && familiar_defeated);
    #undef RECEIVE
    puts("PASS: remote late resolve, protocol/epoch/generation/sequence rejection, terminal state, no client spawns");
}
#include "damage33.h"
#include "route33.h"
#include "wall34.h"
#include "root35.h"
#include "exit35.h"
int main(void) {guard32();loss32();recover32();remote32();test_damage33();test_boss_seal33();test_route33();test_long_wall34();test_root35();test_exit35();return 0;}
