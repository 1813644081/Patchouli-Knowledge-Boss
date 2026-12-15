/* Executes actual production functions in an isolated process, without the game. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(condition) do { if (!(condition)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#condition); exit(1); } } while (0)

static uint8_t *fixture_record;
static unsigned writes, removed_rows;
static bool fixture_drop_writes,fixture_reject_writes,fixture_combat_records;
static HfHealth *fixture_health[5],fixture_donor_health;
static HfInventory *fixture_inventory[5],fixture_donor_inventory;
static HfBehavior *fixture_behavior[2],fixture_donor_behavior;
static HfShield *fixture_private_shield,fixture_donor_shield;
static bool fixture_shared_shield;
static const HfRef fixture_combat_ids[]={1001,1002,1003,1004,1005};
static unsigned completed_stages;
static uint8_t fixture_descriptor[24];
static uint8_t *fixture_describe(uint32_t entity) {return entity==42 ? fixture_descriptor : NULL;}
static void fixture_motion(void *m,uint32_t i,float dt,uint64_t a,uint64_t b,uint64_t c)
{(void)m;(void)i;(void)dt;(void)a;(void)b;(void)c;}
static unsigned send_calls,unhook_calls;
static int fixture_send(HfMod *mod,uint64_t to,const void *data,uint32_t bytes)
{(void)mod;(void)to;(void)data;assert(bytes<=HF_MESSAGE_MAX);++send_calls;return 0;}
static uintptr_t fixture_function(HfMod *mod,const char *name) {(void)mod;(void)name;return 0;}
static int fixture_hook(HfMod *mod,uintptr_t target,void *detour,void **original)
{(void)mod;(void)target;*original=detour;return 0;}
static int fixture_unhook(HfMod *mod,uintptr_t target) {(void)mod;assert(target);++unhook_calls;return 0;}
static void fixture_stage(void *ctx,uint32_t id,uint32_t stage)
{(void)ctx;assert(id==412 && stage==2);++completed_stages;}
static HfGameMode fixture_mode;
static HfLocalUser fixture_user;
static HfEngineCore fixture_core;
static void *fixture_mode_ptr=&fixture_mode,*fixture_user_ptr=&fixture_user;
static void *fixture_core_ptr=&fixture_core;
static void *fixture_projectile_ptr;
static uint8_t fixture_manager_object[8];
static void *fixture_manager_ptr=fixture_manager_object;
static unsigned fixture_remove_count;
static int fixture_authority(HfMod *mod,uint32_t entity) {(void)mod;(void)entity;return 1;}
static void fixture_remove(void *manager,uint32_t entity)
{assert(manager==fixture_manager_object && entity==42);++fixture_remove_count;}
static uint8_t fixture_unit_object[0x30],fixture_unit_vtable[0x1C0];
static unsigned destroyed_visuals,hidden_visuals;
static void *fixture_unit(uint32_t unit) {return unit==123 ? fixture_unit_object : NULL;}
static HfRef fixture_resource(uint32_t unit) {(void)unit;return 0xABCD;}
static void fixture_hide(uint32_t unit,uint8_t node,uint8_t visible)
{(void)node;assert(unit==123 && !visible);++hidden_visuals;}
static void fixture_destroy(void *world,void *object)
{assert(world==fixture_mode.mission && object==fixture_unit_object);++destroyed_visuals;}
static uint8_t fixture_mission[32];
static uint32_t fixture_state(HfMod *mod) {(void)mod;return HF_STATE_MISSION;}
static uintptr_t fixture_global(HfMod *mod,const char *name)
{
    (void)mod;
    if (!strcmp(name,"GameMode")) return (uintptr_t)&fixture_mode_ptr;
    if (!strcmp(name,"LocalUser")) return (uintptr_t)&fixture_user_ptr;
    if (!strcmp(name,"EngineCore")) return (uintptr_t)&fixture_core_ptr;
    if (!strcmp(name,"ProjectileSystem")) return (uintptr_t)&fixture_projectile_ptr;
    if (!strcmp(name,"EntityManager")) return (uintptr_t)&fixture_manager_ptr;
    return 0;
}
static unsigned visual_shot_count(void)
{unsigned n=0;for (unsigned i=0;i<REMOTE_SHOTS;++i) n+=remote_shots[i].start!=0;return n;}
static void quiet_log(HfMod *mod,const char *format,...) {(void)mod;(void)format;}
static int fixture_read(uintptr_t address,void *out,size_t size)
{
    if (!address) return 1;
    memcpy(out,(const void *)address,size); return 0;
}
static int fixture_write(uintptr_t address,const void *value,size_t size)
{
    ++writes;
    if (fixture_reject_writes) return 1;
    if (!fixture_drop_writes) memcpy((void *)address,value,size);
    return 0;
}
static HfProjectileSettings *fixture_probe_round;
static HfDamageInfo *fixture_probe_damage;
static HfExplosionSettings *fixture_probe_blast;
static uintptr_t fixture_probe_projectile_row(uint32_t id) {return id==9001 ? (uintptr_t)fixture_probe_round : 0;}
static uintptr_t fixture_probe_damage_row(uint32_t id) {return id==9002 ? (uintptr_t)fixture_probe_damage : 0;}
static uintptr_t fixture_probe_blast_row(uint32_t id) {return id==9003 ? (uintptr_t)fixture_probe_blast : 0;}
static void test_collision_probe_records(void)
{
    HfApi mock=*api;const HfApi *saved=api;api=&mock;
    mock.projectile_row=fixture_probe_projectile_row;mock.damage_row=fixture_probe_damage_row;mock.explosion_row=fixture_probe_blast_row;
    fixture_probe_round=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    fixture_probe_damage=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    fixture_probe_blast=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(fixture_probe_round && fixture_probe_damage && fixture_probe_blast);
    *fixture_probe_round=(HfProjectileSettings){.type=9001,.damage=9002,.velocity=10,.gravity=9,.drag=1,.ricochets=1,.spawn_effect=5,.flight_effect=6,.expiry_explosion=7};
    *fixture_probe_damage=(HfDamageInfo){.id=9002,.standard_damage=50,.durable_damage=99,.demolition=5,.push_force=6,.stagger=7,
        .status_1_type=1,.status_2_type=2,.status_3_type=3,.status_4_type=4,.status_1_strength=5,.status_4_strength=8};
    fixture_probe_blast->damage=9002;memcpy(fixture_probe_blast,&(uint32_t){9003},4);
    const HfProjectileSettings old=*fixture_probe_round;const unsigned before=writes;
    fixture_probe_round->damage=123;assert(!prepare_collision_probe(9001,9002,9003) && writes==before);fixture_probe_round->damage=9002;
    fixture_probe_blast->damage=123;assert(!prepare_collision_probe(9001,9002,9003) && writes==before);fixture_probe_blast->damage=9002;
    memcpy(fixture_probe_blast,&(uint32_t){123},4);assert(!prepare_collision_probe(9001,9002,9003) && writes==before);memcpy(fixture_probe_blast,&(uint32_t){9003},4);
    DWORD protection;assert(VirtualProtect(fixture_probe_damage,4096,PAGE_READONLY,&protection));
    assert(!prepare_collision_probe(9001,9002,9003) && writes==before);assert(VirtualProtect(fixture_probe_damage,4096,protection,&protection));
    fixture_reject_writes=true;assert(!prepare_collision_probe(9001,9002,9003));fixture_reject_writes=false;
    fixture_drop_writes=true;assert(!prepare_collision_probe(9001,9002,9003));fixture_drop_writes=false;
    assert(!memcmp(&old,fixture_probe_round,sizeof old) && fixture_probe_damage->standard_damage==50);
    assert(prepare_collision_probe(9001,9002,9003));
    assert(!fixture_probe_damage->standard_damage && !fixture_probe_damage->durable_damage && !fixture_probe_damage->demolition && !fixture_probe_damage->push_force && !fixture_probe_damage->stagger);
    assert(!fixture_probe_damage->status_1_type && !fixture_probe_damage->status_2_type && !fixture_probe_damage->status_3_type && !fixture_probe_damage->status_4_type && !fixture_probe_damage->status_1_strength && !fixture_probe_damage->status_4_strength);
    assert(fixture_probe_round->damage==9002 && fixture_probe_round->impact_explosion==9003 && fixture_probe_round->velocity==1500 && fixture_probe_round->lifetime==.25f);
    assert(!fixture_probe_round->gravity && !fixture_probe_round->drag && !fixture_probe_round->ricochets && !fixture_probe_round->spawn_effect && !fixture_probe_round->flight_effect && !fixture_probe_round->expiry_explosion);
    VirtualFree(fixture_probe_round,0,MEM_RELEASE);VirtualFree(fixture_probe_damage,0,MEM_RELEASE);VirtualFree(fixture_probe_blast,0,MEM_RELEASE);api=saved;
}
static uintptr_t fixture_component(const char *name,uint64_t resource,uint32_t *stride)
{
    (void)resource;
    if (fixture_combat_records) {
        if (!strcmp(name,"ShieldComponentData")) {if (stride) *stride=sizeof(HfShield);return (uintptr_t)&fixture_donor_shield;}
        if (!strcmp(name,"HealthComponentData")) {if (stride) *stride=sizeof(HfHealth);return (uintptr_t)&fixture_donor_health;}
        if (!strcmp(name,"InventoryComponentData")) {if (stride) *stride=sizeof(HfInventory);return (uintptr_t)&fixture_donor_inventory;}
        if (!strcmp(name,"BehaviorComponentData")) {if (stride) *stride=sizeof(HfBehavior);return (uintptr_t)&fixture_donor_behavior;}
        return 0;
    }
    if (stride) *stride=2768;return (uintptr_t)fixture_record;
}
static void *fixture_private_record(HfMod *mod,HfRef resource,const char *name,uint32_t layout,uint32_t size)
{
    (void)mod;assert(layout==25480438);
    if (resource==1006 && !strcmp(name,"ShieldComponentData")) {assert(size==sizeof(HfShield));return fixture_shared_shield ? &fixture_donor_shield : fixture_private_shield;}
    for (unsigned i=0;i<5;++i) if (resource==fixture_combat_ids[i]) {
        if (!strcmp(name,"HealthComponentData")) {assert(size==sizeof(HfHealth));return fixture_health[i];}
        if (!strcmp(name,"InventoryComponentData")) {assert(size==sizeof(HfInventory));return fixture_inventory[i];}
        if (!strcmp(name,"BehaviorComponentData")) {assert(size==sizeof(HfBehavior) && i<2);return fixture_behavior[i];}
    }
    return NULL;
}
static bool fixture_bad_zone,fixture_missing_tower_shape;
#include "zone_directory.h"
static void *fixture_zone(uint64_t unused,void *record,uint32_t node)
{
    if (fixture_missing_tower_shape && record==fixture_health[3] && node==0x98c1e6ecu)
        return (uint8_t *)record+0x40;
    return (uint8_t *)lookup_directory(record,node)+(fixture_bad_zone ? 1u : 0u);
}
static void reset_fixture_health(void)
{
    for (unsigned i=0;i<5;++i) {
        memset(fixture_health[i],0,sizeof(HfHealth));
        if (i<2) body_directory(fixture_health[i]);
        for (unsigned z=0;z<=HEALTH_ZONE_COUNT;++z) {
            const uint32_t receiver=INHERITED_HIT_RECEIVER;
            const size_t offset=z ? HEALTH_RECEIVER_FIRST+(z-1)*HEALTH_ZONE_STRIDE : HEALTH_RECEIVER_DEFAULT;
            memcpy((uint8_t *)fixture_health[i]+offset,&receiver,4);
        }
    }
}
static void test_private_records(HfApi *mock)
{
    fixture_combat_records=true;mock->record=fixture_private_record;zone_of_node=fixture_zone;
    boss_resource=fixture_combat_ids[0];familiar_resource=fixture_combat_ids[1];small_stone_resource=fixture_combat_ids[2];
    native_prop_resources[0]=fixture_combat_ids[3];native_prop_resources[1]=fixture_combat_ids[4];
    phase_shield_resource=1006;fixture_private_shield=VirtualAlloc(NULL,sizeof(HfShield),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(fixture_private_shield);
    memcpy((uint8_t *)&fixture_donor_shield+SHIELD_NODE,&(uint32_t){0x1D769877},4);
    memcpy((uint8_t *)&fixture_donor_shield+SHIELD_HIT_EFFECT,&(uint32_t){7},4);
    *fixture_private_shield=fixture_donor_shield;
    for (unsigned i=0;i<ELEMENT_COUNT;++i) small_stone_entities[i]=small_stone_resource;
    const uint32_t donor_receiver=INHERITED_HIT_RECEIVER;
    memcpy((uint8_t *)&fixture_donor_health+HEALTH_RECEIVER_DEFAULT,&donor_receiver,4);
    for (unsigned i=0;i<5;++i) {
        fixture_health[i]=VirtualAlloc(NULL,sizeof(HfHealth),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        fixture_inventory[i]=VirtualAlloc(NULL,sizeof(HfInventory),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        assert(fixture_health[i] && fixture_inventory[i]);
        if (i<2) {fixture_behavior[i]=VirtualAlloc(NULL,sizeof(HfBehavior),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);assert(fixture_behavior[i]);}
    }
    reset_fixture_health();
    const HfHealth donor_before=fixture_donor_health;
    const HfInventory inventory_before=fixture_donor_inventory;
    HfInventory *saved=fixture_inventory[4];fixture_inventory[4]=fixture_inventory[3];
    unsigned before=writes;prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    assert(!runtime_records_ready && writes==before);
    fixture_inventory[4]=&fixture_donor_inventory;
    prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(!runtime_records_ready && writes==before);
    fixture_inventory[4]=saved;
    fixture_shared_shield=true;prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(!runtime_records_ready && writes==before);
    fixture_shared_shield=false;
    DWORD old;assert(VirtualProtect(saved,sizeof *saved,PAGE_READONLY,&old));
    prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(!runtime_records_ready && writes==before);
    assert(VirtualProtect(saved,sizeof *saved,PAGE_READWRITE,&old));
    fixture_drop_writes=true;prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    assert(!runtime_records_ready);fixture_drop_writes=false;
    fixture_reject_writes=true;prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    assert(!runtime_records_ready);fixture_reject_writes=false;
    fixture_bad_zone=true;prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    assert(!runtime_records_ready);fixture_bad_zone=false;
    reset_fixture_health();fixture_missing_tower_shape=true;
    prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    assert(!runtime_records_ready);fixture_missing_tower_shape=false;
    reset_fixture_health();prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(runtime_records_ready);
    assert(!strcmp(native_construct_definitions[PROP_TOWER].unit,"codex/ring_warden/unit/tower_hit"));
    for (unsigned i=PROP_BOOK;i<=PROP_STONE;++i)
        assert(!strcmp(native_construct_definitions[i].unit,"codex/ring_warden/unit/arcane_construct_hit"));
    assert(native_construct_actor_names[PROP_TOWER]==0x98c1e6ecu);
    assert(native_construct_actor_names[PROP_BOOK]==0xf3d072eau && native_construct_actor_names[PROP_STONE]==0x2f01ee0du);
    const uintptr_t first=zone_address(fixture_health[3],0);
    assert((uintptr_t)lookup_directory(fixture_health[3],0x4a182741u)==first);
    assert((uintptr_t)lookup_directory(fixture_health[3],0x98c1e6ecu)==first);
    assert((uintptr_t)lookup_directory(fixture_health[3],0xa7deecb5u)==(uintptr_t)fixture_health[3]+0x40);
    for (unsigned i=2;i<=4;i+=2)
        assert((uintptr_t)lookup_directory(fixture_health[i],0x98c1e6ecu)==(uintptr_t)fixture_health[i]+0x40);
    assert(record_bytes_match(first+0xd8,&(uint32_t){0},4) && record_bytes_match(first+0xf8,&(float){1.0f},4));
    /* Simulate a donor that already supplied an initial ID. Keep that ID
     * while replacing the hit keys, even across an entity data reload. */
    body_directory(fixture_health[3]);
    prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(runtime_records_ready);
    assert(record_bytes_match(first+0x60,&(uint32_t){0x8c5570c9u},4));
    assert((uintptr_t)lookup_directory(fixture_health[3],0x98c1e6ecu)==first);
    assert((uintptr_t)lookup_directory(fixture_health[3],0x4a182741u)==first);
    assert((uintptr_t)lookup_directory(fixture_health[3],0x8c5570c9u)==(uintptr_t)fixture_health[3]+0x40);
    puts("PASS tower Health: dedicated carrier, root + capsule resolve to one native row, full share, zero armor, missing shape refused, book and stone isolated");
    for (unsigned i=0;i<2;++i) {
        assert(fixture_health[i]->armor==ARMOR_HEAD);
        const uintptr_t circle=(uintptr_t)fixture_health[i]+HEALTH_ZONE_FIRST+27u*HEALTH_ZONE_STRIDE;
        assert((uintptr_t)lookup_directory(fixture_health[i],REAR_CIRCLE_NODE_HASH)==circle);
        assert(seal_tables_valid(fixture_health[i],i==1));
        assert((uintptr_t)lookup_directory(fixture_health[i],rear_circle_actor_names[i ? 24 : 32])==circle+0x228);
        assert((uintptr_t)lookup_directory(fixture_health[i],0x8c5570c9u)==zone_address(fixture_health[i],0));
        assert((uintptr_t)lookup_directory(fixture_health[i],0x37ef0820u)==zone_address(fixture_health[i],1));
        assert(record_bytes_match(circle+0xD8,&(uint32_t){ARMOR_MAGIC_CIRCLE},4));
        assert(record_bytes_match(circle+0xF8,&(float){.5f},4));
        assert(record_bytes_match(circle+0x1C8,&(uint32_t){REAR_CIRCLE_NODE_HASH},4));
    }
    prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);assert(runtime_records_ready); /* idempotent */
    assert(!memcmp(&donor_before,&fixture_donor_health,sizeof donor_before));
    assert(!memcmp(&inventory_before,&fixture_donor_inventory,sizeof inventory_before));
    for (unsigned i=0;i<5;++i) {
        VirtualFree(fixture_health[i],0,MEM_RELEASE);VirtualFree(fixture_inventory[i],0,MEM_RELEASE);
        if (i<2) VirtualFree(fixture_behavior[i],0,MEM_RELEASE);
    }
    fixture_combat_records=false;
    VirtualFree(fixture_private_shield,0,MEM_RELEASE);fixture_private_shield=NULL;
}
static int fixture_share(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{(void)mod;(void)key;(void)data;assert(bytes==0);++removed_rows;return 0;}
static FinaleSync captured_finale;
static int fixture_finale_share(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{(void)mod;(void)key;assert(bytes==sizeof captured_finale);memcpy(&captured_finale,data,bytes);return 0;}
static unsigned fixture_native_shots;
static void fixture_fire(void *system,uint32_t type,const float *position,const float *direction,uint32_t entity,uint32_t zero,uint64_t zero2)
{
    (void)direction;(void)zero;(void)zero2;
    uint32_t counter;memcpy(&counter,(uint8_t *)system+PROJECTILE_COUNTER,4);
    const unsigned slot=counter&(PROJECTILE_SLOTS-1u);
    memcpy((uint8_t *)system+PROJECTILE_FLAGS+slot*2,&(uint16_t){PROJECTILE_IN_FLIGHT},2);
    memcpy((uint8_t *)system+PROJECTILE_TYPE+slot*4,&type,4);
    memcpy((uint8_t *)system+PROJECTILE_SOURCE+slot*PROJECTILE_SOURCE_STRIDE,&entity,4);
    memcpy((uint8_t *)system+PROJECTILE_FLIGHT+slot*PROJECTILE_FLIGHT_STRIDE,position,12);
    ++counter;memcpy((uint8_t *)system+PROJECTILE_COUNTER,&counter,4);++fixture_native_shots;
}
static unsigned navigation_fire_mode;
static void fixture_navigation_fire(void *system,uint32_t type,const float *position,const float *direction,uint32_t entity,uint32_t zero,uint64_t zero2)
{
    if (navigation_fire_mode==1) return; // native pool silently refused spawn
    fixture_fire(system,type,position,direction,entity,zero,zero2);
    if (navigation_fire_mode==2) clear_terrain_queries(); // reentrant encounter clear
}
static void advance_navigation_rays(void *pool,float distance)
{
    for (unsigned i=0;i<motion_navigation.count;++i) {
        const BossProbe *q=&motion_navigation.rays[i];float point[3];
        for (unsigned a=0;a<3;++a) point[a]=q->start[a]+q->dir[a]*distance;
        memcpy((uint8_t *)pool+PROJECTILE_FLIGHT+(q->ticket&(PROJECTILE_SLOTS-1))*PROJECTILE_FLIGHT_STRIDE,point,12);
    }
}
static void test_motion_navigation(HfApi *mock)
{
    const BossInstance saved_boss=boss;const uint32_t saved_epoch=combat_epoch;
    const HfApi saved_api=*mock;const unsigned saved_shots=fixture_native_shots;
    const bool saved_init=initialization_committed,saved_authority=combat_authority_lost;
    const bool saved_probe_ready=terrain_probe_ready,saved_pool_verified=bolt_pool_verified;
    const uint32_t saved_probe=terrain_probe_bolt;const HfFn_FireProjectile saved_fire=fire_projectile;
    const bool saved_motion_ready=motion_probe_ready;const uint32_t saved_motion_probe=motion_probe_bolt;
    const uint32_t saved_motion_blast=motion_probe_blast,saved_terrain_blast=terrain_probe_blast;
    const HfGameMode saved_mode=fixture_mode;uint32_t saved_flags;memcpy(&saved_flags,fixture_mission+0x14,4);
    uint8_t *pool=calloc(1,PROJECTILE_TYPE+PROJECTILE_SLOTS*4);assert(pool);
    fixture_projectile_ptr=pool;pool[offsetof(HfProjectileSystem,running)]=1;
    fixture_mode.mission=fixture_mission;memcpy(fixture_mission+0x14,&(uint32_t){1},4);
    mock->is_authority=fixture_authority;initialization_committed=true;runtime_core_ready=true;combat_authority_lost=false;
    boss.entity=42;boss.network=22;boss.move_sequence=0;combat_epoch=19;
    motion_probe_ready=true;motion_probe_bolt=7007;motion_probe_blast=7011;terrain_probe_blast=7012;
    bolt_pool_verified=true;fire_projectile=fixture_navigation_fire;
    clear_motion_navigation();fixture_native_shots=0;
    const float position[3]={10,20,5};float velocity[3]={4,0,0};
    motion_navigate(position,velocity,.016f,1000);
    assert(!velocity[0] && !velocity[1] && fixture_native_shots==18 && motion_navigation.active && !motion_navigation.certified);
    float crossing[3];memcpy(crossing,motion_navigation.rays[0].start,12);crossing[0]+=2;
    terrain_queries[0]=(TerrainQuery){.state=1,.generation=terrain_query_generation,.key=0x1000,.started=GetTickCount64(),
        .start={crossing[0],crossing[1],60},.ray={0,0,-1}};
    assert(consume_collision_query(motion_probe_blast,crossing));
    assert(motion_navigation.rays[0].state==3 && terrain_queries[0].state==1);
    /* Reset every intersecting ray for the independent terrain test.
     * A vertical eave sample can share this horizontal contact. */
    bool cross_probe=false;
    for (unsigned i=0;i<motion_navigation.count;++i) {
        if (i>=12 && motion_navigation.rays[i].state==3) cross_probe=true;
        motion_navigation.rays[i].state=1;
    }
    assert(cross_probe);
    assert(consume_collision_query(terrain_probe_blast,crossing));
    assert(terrain_queries[0].state==2);
    for (unsigned i=0;i<motion_navigation.count;++i) assert(motion_navigation.rays[i].state==1);
    assert(!consume_collision_query(999,crossing));terrain_queries[0].state=0;
    advance_navigation_rays(pool,2.9f);velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,1001);
    assert(!velocity[0] && !motion_navigation.certified); // too short for body clearance
    advance_navigation_rays(pool,6);velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,1002);
    assert(velocity[0]==4 && !velocity[1] && motion_navigation.certified);
    float near_limit[3]={11.49f,20,5};velocity[0]=4;velocity[1]=0;motion_navigate(near_limit,velocity,.016f,1003);
    assert(velocity[0]==4 && motion_navigation.active); // prefetch within the remaining verified section
    velocity[0]=4;velocity[1]=0;motion_navigate(near_limit,velocity,.016f,1151);
    assert(velocity[0]==4 && motion_navigation.certified && fixture_native_shots==36); // refresh before expiry
    float hit[3];for (unsigned a=0;a<3;++a) hit[a]=motion_navigation.rays[0].start[a]+2*motion_navigation.scan.dir[a];
    motion_probe_contact(hit);velocity[0]=4;velocity[1]=0;motion_navigate(near_limit,velocity,.016f,1152);
    assert(!velocity[0] && motion_navigation.turn==1 && !motion_navigation.active);
    velocity[0]=4;velocity[1]=0;motion_navigate(near_limit,velocity,.016f,1253);assert(!velocity[0] && !velocity[1] && !motion_navigation.certified);
    advance_navigation_rays(pool,6);velocity[0]=4;velocity[1]=0;motion_navigate(near_limit,velocity,.016f,1254);
    assert(velocity[0]>2 && velocity[1]>2 && hypotf(velocity[0],velocity[1])<=4.001f);
    clear_terrain_queries();velocity[0]=4;velocity[1]=0;navigation_fire_mode=1;
    motion_navigate(position,velocity,.016f,2000);assert(!velocity[0] && !motion_navigation.certified);
    velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,2651);assert(!velocity[0] && !motion_navigation.active);
    clear_motion_navigation();navigation_fire_mode=2;velocity[0]=4;velocity[1]=0;
    const unsigned before=fixture_native_shots;motion_navigate(position,velocity,.016f,3000);
    assert(!velocity[0] && !motion_navigation.active && fixture_native_shots==before+1);
    navigation_fire_mode=0;velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,4000);
    advance_navigation_rays(pool,6);
    const unsigned slot=motion_navigation.rays[0].ticket&(PROJECTILE_SLOTS-1);
    memcpy(pool+PROJECTILE_TYPE+slot*4,&(uint32_t){999},4);velocity[0]=4;velocity[1]=0;
    motion_navigate(position,velocity,.016f,4001);assert(!velocity[0] && !motion_navigation.certified); // wrong native identity refuses clearance
    ++combat_epoch;velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,4002);assert(!velocity[0] && !motion_navigation.certified);
    combat_authority_lost=true;velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,4003);
    assert(!velocity[0] && !motion_navigation.active);combat_authority_lost=false;
    velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,5000);advance_navigation_rays(pool,6);
    velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,5001);assert(velocity[0]==4);
    const size_t pool_bytes=PROJECTILE_TYPE+PROJECTILE_SLOTS*4;
    uint8_t *replacement=malloc(pool_bytes);assert(replacement);memcpy(replacement,pool,pool_bytes);
    fixture_projectile_ptr=replacement;velocity[0]=4;velocity[1]=0;const unsigned replaced_shots=fixture_native_shots;
    motion_navigate(position,velocity,.016f,5002);assert(!velocity[0] && !motion_navigation.certified && fixture_native_shots==replaced_shots+18);
    fixture_projectile_ptr=pool;free(replacement);
    clear_motion_navigation();
    ULONGLONG cycle_time=7000;
    for (unsigned attempt=0;attempt<8;++attempt,cycle_time+=102) {
        velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,cycle_time);
        assert(motion_navigation.active && !motion_navigation.certified && !velocity[0] && !velocity[1]);
        float contact[3];for (unsigned a=0;a<3;++a) contact[a]=motion_navigation.rays[0].start[a]+2*motion_navigation.scan.dir[a];
        consume_collision_query(motion_probe_blast,contact);
        velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,cycle_time+1);
        assert(!motion_navigation.active && !velocity[0] && motion_navigation.turn==(attempt+1)%8);
    }
    velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,cycle_time);
    assert(motion_navigation.scan.dir[0]>.999f && fabsf(motion_navigation.scan.dir[1])<.001f); // retry forward after a complete turn
    advance_navigation_rays(pool,6);velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,cycle_time+1);
    assert(velocity[0]==4); // corridor opens after a transient obstruction
    clear_motion_navigation();velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,9000);advance_navigation_rays(pool,6);
    velocity[0]=4;velocity[1]=0;motion_navigate(position,velocity,.016f,9651);
    assert(!velocity[0] && !motion_navigation.active); // old positive sample cannot certify clearance
    clear_motion_navigation();velocity[0]=4;velocity[1]=0;const unsigned edge_shots=fixture_native_shots;
    motion_navigate((float[3]){99999.8f,0,99999.8f},velocity,.016f,10000);
    assert(!velocity[0] && fixture_native_shots==edge_shots && !motion_navigation.active);
    clear_motion_navigation();velocity[0]=velocity[1]=0;velocity[2]=8;
    motion_navigate(position,velocity,.016f,11000);
    assert(!velocity[2] && motion_navigation.count==9);
    advance_navigation_rays(pool,6);velocity[2]=8;motion_navigate(position,velocity,.016f,11020);
    assert(velocity[2]==8 && motion_navigation.certified);
    velocity[2]=-8;motion_navigate(position,velocity,.016f,11040);
    assert(!velocity[2] && !motion_navigation.certified);
    advance_navigation_rays(pool,6);velocity[2]=-8;motion_navigate(position,velocity,.016f,11060);
    assert(velocity[2]==-8 && motion_navigation.certified);
    velocity[0]=4;velocity[2]=1.2f;motion_navigate(position,velocity,.016f,11080);
    assert(!velocity[0] && !velocity[2] && motion_navigation.count==MOTION_RAYS);
    clear_motion_navigation();fixture_projectile_ptr=NULL;free(pool);
    fixture_mode=saved_mode;memcpy(fixture_mission+0x14,&saved_flags,4);boss=saved_boss;combat_epoch=saved_epoch;
    *mock=saved_api;fixture_native_shots=saved_shots;initialization_committed=saved_init;combat_authority_lost=saved_authority;
    terrain_probe_ready=saved_probe_ready;bolt_pool_verified=saved_pool_verified;terrain_probe_bolt=saved_probe;fire_projectile=saved_fire;
    motion_probe_ready=saved_motion_ready;motion_probe_bolt=saved_motion_probe;motion_probe_blast=saved_motion_blast;terrain_probe_blast=saved_terrain_blast;
}
static void test_finale_timeline(void)
{
    for (unsigned ring=0;ring<120;++ring) for (unsigned layer=0;layer<4;++layer) {
        for (unsigned ray=0;ray<38;++ray)
            assert(finale_ray_enabled(layer,ring,ray)==((ray+layer*2+ring)%10u>=2u));
        assert(!finale_ray_enabled(layer,ring,38) && !finale_ray_enabled(4,ring,0));
    }
    assert(finale_on_time(1500,1500) && finale_on_time(1750,1500) && !finale_on_time(1751,1500));
    assert(!finale_on_time(1499,1500) && finale_can_schedule(29119) && !finale_can_schedule(29120));
    uint8_t *pool=calloc(1,PROJECTILE_TYPE+PROJECTILE_SLOTS*4);assert(pool);
    fire_projectile=fixture_fire;bolt_pool_verified=true;impact_rounds_ready=true;impact_bolts[0]=7001;
    const float center[3]={1,2,3};
    moon_bombardment_count(pool,center,1,false,10);
    assert(fixture_native_shots==10);
    /* Native lifetime remains independently checked, but r79 warnings
     * are gone at launch even while the projectiles are in flight. */
    BoltVisual shot={.ticket=9,.type=7001,.entity=boss.entity};
    float sample[3];
    assert(bolt_mesh_position((void *)pool,10,&shot,sample));
    memset(pool+PROJECTILE_FLAGS,0,20);
    assert(!bolt_mesh_position((void *)pool,10,&shot,sample));
    memcpy(pool+PROJECTILE_FLAGS+18,&(uint16_t){PROJECTILE_IN_FLIGHT},2);
    memcpy(pool+PROJECTILE_SOURCE+9*PROJECTILE_SOURCE_STRIDE,&(uint32_t){12345},4);
    assert(!bolt_mesh_position((void *)pool,10,&shot,sample));
    free(pool);fire_projectile=NULL;bolt_pool_verified=false;impact_rounds_ready=false;impact_bolts[0]=0;element_pool=NULL;
}

#include "prop_pose_regression.h"
#include "prop33.h"
#include "rear_circle_regression.h"

int main(void)
{
    HfApi mock={.log=quiet_log,.read=fixture_read,.write=fixture_write,
        .component_record=fixture_component,.share_set=fixture_share};
    api=&mock;
    test_collision_probe_records();
    assassination_target_offset=0x998;
    assassination_stock_target=hunt_stock_kind;
    mock.size=sizeof mock;const HfApi *scope_api=&mock;owner=(HfMod *)&scope_api;
    mock.global=fixture_global;mock.game_state=fixture_state;
    fixture_mode.mission=fixture_mission;memcpy(fixture_mission+0x14,&(uint32_t){1},4);
    assassination_installed=assassination_records_ready=true;
    assassination_selected=assassination_row=62;assassination_marker=77;assassination_spawned_target=42;
    unit_resource=0x2222;
    uint8_t *first=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    uint8_t *second=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(first && second);
    memcpy(first+0x998,&assassination_stock_target,8);
    memcpy(second+0x998,&assassination_stock_target,8);
    fixture_record=first;
    assert(assassination_set_target_filter(true));
    assert(!memcmp(first+0x998,&unit_resource,8));
    /* The component table moved: never modify the old record again. */
    fixture_record=second;
    DWORD old;
    assert(VirtualProtect(first,4096,PAGE_READONLY,&old));
    assert(assassination_set_target_filter(true));
    assert(!memcmp(second+0x998,&unit_resource,8));
    assert(assassination_set_target_filter(false));
    assert(VirtualProtect(second,4096,PAGE_READONLY,&old));
    unsigned before=writes;
    /* Read-only data outside this hunt stays untouchable. The SDK write and
     * protection-restore path in a selected hunt is covered separately. */
    assassination_selected=UINT32_MAX;
    assert(!assassination_set_target_filter(true));
    assassination_selected=62;
    assert(writes==before);
    assert(VirtualProtect(second,4096,PAGE_READWRITE,&old));
    uint64_t unrelated=0x3333;
    memcpy(second+0x998,&unrelated,8);
    assert(!assassination_set_target_filter(true));
    assert(writes==before);

    assassination_installed=assassination_records_ready=false;
    assassination_marker=assassination_spawned_target=0;
    assassination_selected=assassination_row=UINT32_MAX;
    fixture_mode.mission=NULL;memset(fixture_mission,0,sizeof fixture_mission);
    mock.size=0;mock.global=NULL;mock.game_state=NULL;owner=NULL;
    combat_epoch=19;
    NativeProp *prop=&native_props[3];
    prop->entity=42;prop->unit=12;prop->anchor=13;prop->visual=14;
    prop->linked=prop->initialized=prop->health_initialized=true;
    prop->deadline=900;prop->health=250;
    construct_network[0].entity=42;construct_network[0].network=77;
    construct_network[0].authority=true;construct_network[0].kind=PROP_STONE;
    retire_native_prop(3,false);
    assert(!prop->entity && !prop->unit && !prop->anchor && !prop->visual);
    assert(!prop->linked && !prop->initialized && !prop->health_initialized);
    assert(!prop->deadline && !prop->health && !construct_network[0].entity);
    assert(removed_rows==1);
    retire_native_prop(3,false);
    assert(removed_rows==1); /* idempotent */
    /* Physical props have exactly one motion commit, with a root/world pose.
     * A linked parent or reused network identity must leave it untouched. */
    initialization_committed=true;runtime_core_ready=true;
    native_prop_resources[PROP_BOOK]=0xB00;
    prop->entity=42;prop->kind=PROP_BOOK;prop->network=77;prop->goal[0]=7;prop->goal[1]=8;prop->goal[2]=9;
    const uint32_t prop_id=42,prop_net=77;const HfRef prop_type=0xB00;
    memcpy(fixture_descriptor,&prop_type,8);memcpy(fixture_descriptor+8,&prop_id,4);memcpy(fixture_descriptor+16,&prop_net,4);
    describe_entity=fixture_describe;original_move_object=fixture_motion;
    void *motion_descriptor=fixture_descriptor;uint8_t motion_record[0x84]={0},prop_motion_position[0xA4]={0},motion_source[0x2C]={0};
    HfMotionManager motion={.count=1,.descriptors=&motion_descriptor,.records=motion_record,.positions=prop_motion_position,.sources=motion_source};
    int32_t parent=-1;memcpy(motion_record+0x3C,&parent,4);
    move_object(&motion,0,.016f,0,0,0);
    assert(!memcmp(prop_motion_position,(float[3]){0},12) && !memcmp(motion_source,(float[3]){0},12)); /* props no longer write motion arrays */
    memset(prop_motion_position,0,12);memset(motion_source,0,12);parent=0;memcpy(motion_record+0x3C,&parent,4);
    move_object(&motion,0,.016f,0,0,0);assert(!memcmp(prop_motion_position,(float[3]){0},12));
    parent=-1;memcpy(motion_record+0x3C,&parent,4);prop->network=78;
    move_object(&motion,0,.016f,0,0,0);assert(!memcmp(prop_motion_position,(float[3]){0},12));
    memset(prop,0,sizeof *prop);

    assert(phase_for(1,105000,150000)==2);
    assert(phase_for(1,75000,150000)==3);
    assert(phase_for(1,45000,150000)==4);
    assert(phase_for(4,150000,150000)==4);
    const float landings[3][3]={{-40,-30,2},{40,30,8},{0,0,3}};
    float center[3],radius;
    assert(encounter_overhead_bounds(landings,3,9,center,&radius));
    assert(center[2]==53 && radius>=59);
    for (unsigned i=0;i<3;++i) assert(hypotf(landings[i][0]-center[0],landings[i][1]-center[1])+9<=radius+.001f);
    assert(!encounter_overhead_bounds(landings,0,9,center,&radius));
    const float invalid[1][3]={{NAN,0,0}};
    assert(!encounter_overhead_bounds(invalid,1,9,center,&radius));
    for (unsigned r=9;r<150;++r) for (unsigned alpha=0;alpha<=10;++alpha) {
        const float scale=encounter_overhead_scale((float)r,alpha*.1f);
        assert(scale*.9475f>=r);
        assert(fabsf(((scale-floorf(scale))-.02f)/.96f-alpha*.1f)<.0001f);
    }
    assert(!encounter_overhead_scale(NAN,1) && !encounter_overhead_scale(1,NAN));
    assert(encounter_sequence_after(1,UINT32_MAX));
    assert(!encounter_sequence_after(UINT32_MAX,1));
    assert(!encounter_sequence_after(10,10));
    const float motion_position[3]={24,0,7},motion_target[3]={0,0,0},motion_home[3]={0,30,7};
    float motion_goal[3];EncounterMove movement;
    assert(encounter_motion_goal(motion_position,motion_target,motion_home,true,false,false,false,1,motion_goal,&movement));
    assert(movement==MOVE_ORBIT && fabsf(hypotf(motion_goal[0],motion_goal[1])-24)<.001f);
    assert(encounter_motion_goal(motion_position,motion_target,motion_home,true,true,false,false,1,motion_goal,&movement));
    assert(movement==MOVE_CAST_LOCK && !memcmp(motion_goal,motion_position,sizeof motion_goal));
    assert(encounter_motion_goal(motion_position,motion_target,motion_home,false,false,false,false,1,motion_goal,&movement));
    assert(movement==MOVE_RETURN && !memcmp(motion_goal,motion_home,sizeof motion_goal));
    float travel[3]={0,0,7};const float fast[3]={50,0,0};
    encounter_horizontal_step(travel,fast,.1f,4);assert(fabsf(travel[0]-.4f)<.001f && travel[2]==7);
    CompanionLife companion={.entity=42,.network=17};
    companion_observe(&companion,25000,25000,0);
    companion_observe(&companion,7319,25000,0);
    companion.removed=true;
    assert(!companion.death_confirmed);
    assert(companion_recovery_health(&companion,25000)==7319);
    companion_observe(&companion,0,25000,2);
    assert(companion.death_confirmed);
    CompanionLife unready={0};
    companion_observe(&unready,0,0,0);
    companion_observe(&unready,0,25000,0);
    assert(!unready.death_confirmed);
    companion_observe(&unready,500,25000,0);
    companion_observe(&unready,0,25000,0);
    assert(unready.death_confirmed);
    assert(companion_recovery_health(&(CompanionLife){0},25000)==25000);
    /* Exercise the actual receive path. A valid visual event never calls the
     * native projectile function; spoofed, stale and malformed events refuse. */
    mock.size=sizeof mock;mock.global=fixture_global;mock.game_state=fixture_state;
    const HfApi *mock_pointer=&mock;owner=(HfMod *)&mock_pointer;
    test_private_records(&mock);
    test_motion_navigation(&mock);
    test_finale_timeline();
    mock.share_set=fixture_finale_share;boss.network=22;combat_epoch=19;
    last_spell.start=1000;last_spell.pulse_at=31000;last_spell.flash_at=32500;
    share_finale(3);assert(captured_finale.stage==3 && captured_finale.host_tick==32500);
    share_finale(3);assert(captured_finale.host_tick==32500); /* role-change republish cannot make an old flash fresh */
    share_finale(2);assert(captured_finale.host_tick==31000);
    share_finale(1);assert(captured_finale.host_tick==1000);
    last_spell=(LastSpell){0};last_finale_shared_stage=0;mock.share_set=fixture_share;
    fixture_mode.mission=fixture_mission;fixture_user.host_peer=1234;
    initialization_committed=true;runtime_core_ready=true;
    boss.entity=42;boss.network=22;combat_epoch=19;
    ShotPacket packet={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.kind=WIRE_SHOTS,
        .network=22,.epoch=19,.sequence=1,.count=1,
        .shots={{.ticket=71,.variant=FIRE,.speed=7,.lifetime=6,.origin={1,2,3},.ray={1,0,0}}}};
    HfMessageEvent message={.info={.size=sizeof message,.kind=HF_ON_MESSAGE},.from=1234,
        .bytes=WIRE_HEADER+sizeof(WireShot)};
    memcpy(message.data,&packet,message.bytes);
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1 && remote_wire_sequence==1);
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1);
    packet.sequence=2;packet.shots[0].ticket=72;memcpy(message.data,&packet,message.bytes);
    message.from=5678;combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1);
    message.from=1234;packet.epoch=18;memcpy(message.data,&packet,message.bytes);
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1 && remote_wire_sequence==1);
    packet.epoch=19;packet.shots[0].origin[0]=NAN;memcpy(message.data,&packet,message.bytes);
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1 && remote_wire_sequence==1);
    packet.shots[0].origin[0]=1;memcpy(message.data,&packet,message.bytes);--message.bytes;
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1);
    ++message.bytes;packet.shots[0]=(WireShot){.ticket=71,.variant=UINT32_MAX};memcpy(message.data,&packet,message.bytes);
    combat_message(owner,&message.info,NULL);assert(visual_shot_count()==0 && remote_wire_sequence==2);
    packet.kind=WIRE_RECOVER_SHOTS;packet.sequence=0;
    packet.shots[0]=(WireShot){.ticket=71,.variant=FIRE,.speed=7,.lifetime=6,.origin={1,2,3},.ray={1,0,0}};
    memcpy(message.data,&packet,message.bytes);combat_message(owner,&message.info,NULL);
    assert(!visual_shot_count()); /* a late recovery packet cannot revive a terminated native shot */
    packet.shots[0].ticket=72;memcpy(message.data,&packet,message.bytes);
    combat_message(owner,&message.info,NULL);combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1);
    packet.shots[0].ticket=73;packet.host_tick=(uint32_t)GetTickCount64()-3000u;combat_clock_valid=true;
    memcpy(message.data,&packet,message.bytes);combat_message(owner,&message.info,NULL);assert(visual_shot_count()==1);
    CombatControl clock={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.kind=WIRE_CLOCK_REPLY,.network=22,.epoch=19,
        .client_tick=(uint32_t)GetTickCount64()-100u,.host_tick=(uint32_t)GetTickCount64()+3000u};
    clock_request_tick=clock.client_tick;message.bytes=sizeof clock;memcpy(message.data,&clock,sizeof clock);
    combat_message(owner,&message.info,NULL);assert(combat_clock_valid && combat_clock_offset>=3000 && combat_clock_offset<3200);
    packet.kind=WIRE_SHOTS;packet.shots[0]=(WireShot){.ticket=999,.variant=UINT32_MAX};
    message.bytes=WIRE_HEADER+sizeof(WireShot);remote_wire_sequence=UINT32_MAX-1;remote_wire_received=true;
    packet.sequence=UINT32_MAX;memcpy(message.data,&packet,message.bytes);combat_message(owner,&message.info,NULL);assert(remote_wire_sequence==UINT32_MAX);
    packet.sequence=0;memcpy(message.data,&packet,message.bytes);combat_message(owner,&message.info,NULL);assert(remote_wire_sequence==0 && remote_wire_received);
    packet.sequence=UINT32_MAX;memcpy(message.data,&packet,message.bytes);combat_message(owner,&message.info,NULL);assert(remote_wire_sequence==0);
    mock.send=fixture_send;send_window_count=send_window_head=0;
    for (unsigned i=0;i<60;++i) assert(!combat_send(HF_TO_HOST,&clock,sizeof clock));
    assert(combat_send(HF_TO_HOST,&clock,sizeof clock) && send_calls==60);
    send_window_count=send_window_head=0;
    for (unsigned i=0;i<30;++i) assert(combat_take_message_slot(999));
    for (unsigned i=0;i<30;++i) assert(combat_take_message_slot(1001));
    assert(!combat_take_message_slot(1998));assert(combat_take_message_slot(1999) && send_window_count==31);
    const uint64_t old_key=encounter_row_key(123);++combat_epoch;
    assert(encounter_row_key(123)!=old_key);--combat_epoch;++boss.network;
    assert(encounter_row_key(123)!=old_key);--boss.network;
    HfSession joining={.role=HF_SESSION_JOINER};assert(combat_check_authority(&joining));
    fixture_user.host_peer=5678;assert(!combat_check_authority(&joining) && combat_authority_lost && !combat_epoch);
    reset_combat_session();fixture_user.host_peer=1234;
    mock.hook=fixture_hook;mock.unhook=fixture_unhook;mock.function=fixture_function;
    void *hook_original=NULL;
    for (unsigned i=0;i<64;++i) assert(!tracked_hook(owner,0x1000u+i,(void *)fixture_motion,&hook_original));
    assert(tracked_hook(owner,0x2000,(void *)fixture_motion,&hook_original));
    rollback_core_hooks();assert(unhook_calls==64 && !installed_direct_hook_count && !runtime_core_ready);
    uint32_t host_flags=1;memcpy(fixture_mission+0x14,&host_flags,4);
    uint8_t objective_type[16]={0};
    memcpy(objective_type,&hunt_objective_kind,8);memcpy(objective_type+8,&(uint32_t){77},4);
    uint32_t objective_stage=1;
    void *objective_descriptor[]={objective_type,&objective_stage};
    hunt_bound=(HuntBinding){.generation=12,.marker=77,.entity=42,.unit=123};
    assassination_stage_original=fixture_stage;
    assassination_installed=assassination_target_bound=true;
    assassination_selected=assassination_row=3;
    assassination_complete=false;assassination_complete_pending=true;
    assassination_spawned_target=assassination_complete_victim=42;
    assassination_marker=assassination_pending_marker=77;
    assassination_run_generation=12;assassination_pending_generation=11;
    assassination_flush_complete(&objective_descriptor);assert(!completed_stages && !assassination_complete_pending);
    assassination_complete_pending=true;assassination_pending_generation=12;
    assassination_complete_victim=43;
    assassination_flush_complete(&objective_descriptor);assert(!completed_stages && !assassination_complete_pending);
    assassination_complete_pending=true;assassination_complete_victim=42;
    assassination_flush_complete(&objective_descriptor);assert(completed_stages==1 && hunt_stage_submitted && !assassination_complete);
    objective_stage=2;hunt_observe_submission(&objective_descriptor);assert(assassination_complete);
    assassination_flush_complete(&objective_descriptor);assert(completed_stages==1);
    clear_terrain_queries();
    const ULONGLONG query_time=GetTickCount64();
    terrain_queries[0]=(TerrainQuery){.state=1,.generation=terrain_query_generation,.key=0x1001,.started=query_time,
        .start={1,2,60},.ray={0,0,-1}};
    const float ground_hit[3]={1,2,-4};terrain_query_contact(ground_hit);
    bool pending=false;float queried[3];
    assert(terrain_query_result(0x1001,query_time,queried,&pending) && !memcmp(queried,ground_hit,sizeof queried));
    terrain_queries[0]=(TerrainQuery){.state=1,.generation=terrain_query_generation-1,.key=0x1001,.started=query_time,
        .start={1,2,60},.ray={0,0,-1}};
    terrain_query_contact(ground_hit);assert(terrain_queries[0].state==1);
    terrain_queries[0].generation=terrain_query_generation;
    assert(!terrain_query_result(0x1001,query_time+601,queried,&pending) && !pending);
    assert(!required_api_available(&mock)); /* missing core functions decline before hook installation */
    assert(hellforge_mod_init(&mock,owner)==1);
    void *world=fixture_mission,*vtable=fixture_unit_vtable;
    memcpy(fixture_unit_object,&vtable,sizeof vtable);memcpy(fixture_unit_object+0x18,&world,sizeof world);
    fixture_core.world_count=1;fixture_core.worlds=&world;
    unit_from_handle=fixture_unit;unit_resource_name=fixture_resource;set_visibility=fixture_hide;destroy_world_unit=fixture_destroy;
    mock.is_authority=fixture_authority;remove_entity=fixture_remove;describe_entity=fixture_describe;
    const HfRef private_prop=0xB00;const uint32_t entity_id=42,unit_id=123,network_id=77;
    memcpy(fixture_descriptor,&private_prop,8);memcpy(fixture_descriptor+8,&entity_id,4);
    memcpy(fixture_descriptor+12,&unit_id,4);memcpy(fixture_descriptor+16,&network_id,4);
    NativeIdentity identity;
    assert(native_identity(42,private_prop,77,123,world,&identity));
    assert(!native_identity(42,private_prop+1,77,123,world,NULL));
    assert(!native_identity(42,private_prop,78,123,world,NULL));
    assert(!native_identity(42,private_prop,77,124,world,NULL));
    assert(!native_identity(42,private_prop,77,123,(uint8_t *)world+1,NULL));
    assert(remove_native_identity(&identity) && fixture_remove_count==1);
    native_prop_resources[PROP_BOOK]=private_prop;prop=&native_props[3];
    *prop=(NativeProp){.entity=42,.unit=123,.network=77,.kind=PROP_BOOK,.world=world};
    retire_native_prop(3,true);
    assert(!prop->entity && prop->retiring_entity==42 && prop->retiring_unit==123 && fixture_remove_count==2);
    assert(!native_prop_retired(prop));
    memcpy(fixture_descriptor+16,&(uint32_t){78},4);
    assert(!native_prop_retired(prop)); /* old unit still exists after descriptor retirement */
    assert(!remove_native_identity(&identity) && fixture_remove_count==2); /* same entity id, new network */
    bool seen=false;assert(!native_observe_life(&seen,0,0) && !seen);
    assert(!native_observe_life(&seen,500,0) && seen);assert(native_observe_life(&seen,0,0));
    seen=false;assert(native_observe_life(&seen,0,2));
    memcpy(fixture_descriptor+16,&network_id,4);
    small_stone_resource=small_stone_entities[FIRE]=private_prop;
    small_stones[0].entity=42;small_stones[0].unit=123;small_stones[0].network=77;
    small_stones[0].world=world;small_stones[0].element=FIRE;active_small_stones=1;
    retire_small_stone(0,true);assert(!small_stones[0].entity && active_small_stones==0 && fixture_remove_count==3);
    retire_small_stone(0,true);assert(active_small_stones==0 && fixture_remove_count==3);
    assert(stone_slot_occupied(0));
    phase_shield_entity=42;phase_shield_resource=0xCAFE;phase_shield_unit=123;phase_shield_network=77;phase_shield_world=world;
    boss.phase=4;boss.shield=5000;boss.shield_recover_at=0;shield_has_native_body=true;
    fail_native_shield(20000,"fixture identity mismatch");
    assert(!phase_shield_entity && !phase_shield_unit && !shield_has_native_body && !boss.shield &&
        boss.shield_recover_at==20000+SHIELD_RECOVERY_MS && fixture_remove_count==3);
    assert(metric_visual_add(123,world,0xABCD) && metric_visual_add(123,world,0xABCD));
#if PATCHOULI_PLAYER
    assert(metric_visuals[0].unit==123 && metric_visuals[0].world==world && !metric_visuals[1].unit);
#else
    assert(metric_visual_live==1 && metric_visual_created==1);
#endif
    remove_visual_unit(123,0xABCD);assert(destroyed_visuals==1 && hidden_visuals==1);
#if PATCHOULI_PLAYER
    assert(metric_visuals[0].unit==123); /* pending native destruction */
#else
    assert(metric_visual_live==1 && metric_visuals[0].retiring); /* queued/native acknowledgement has not arrived */
#endif
    fixture_core.world_count=0;
    assert(!remove_native_identity(&identity) && native_prop_retired(prop) && !prop->retiring_entity);
    assert(!stone_slot_occupied(0));
    remove_visual_unit(123,0xABCD);assert(destroyed_visuals==1 && hidden_visuals==1);
#if PATCHOULI_PLAYER
    metric_sweep_cursor=0;metric_sweep_visuals();assert(!metric_visuals[0].unit);
#else
    metric_sweep_cursor=0;metric_sweep_visuals();assert(!metric_visual_live && metric_world_reclaimed==1 && metric_visual_released==1);
    MetricTimer measured=metric_begin(.016f);metric_finish(&measured);assert(metric_frame_count==1 && metric_cpu_ms[0]>=0);
    measured=metric_begin(NAN);metric_finish(&measured);assert(metric_frame_count==1 && metric_frame_cursor==1);
#endif
    VirtualFree(first,0,MEM_RELEASE);VirtualFree(second,0,MEM_RELEASE);
    test_prop_pose();
    test_rear_circle();
    test_prop33();
    puts("PASS: private component alias/read-only/write/readback/node-map refusal and donor preservation; native objective relocation/identity/generation/completion; prop retirement/world-motion/parent/network; movement; overhead; companion death/recovery; wire replay/host/epoch/malformed/termination; late-join dedup/tombstones; clock/latency; rolling 60-message budget; host-change suspension; complete direct-hook rollback; terrain; retired world; visual ownership/performance counters; r79 layer-specific gaps/native-slot completion/source identity/lateness/end-window");
    return 0;
}
