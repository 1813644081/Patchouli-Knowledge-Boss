/* Exercise production hooks, native Health writes, slots and packet handling
 * with independent presence of descriptor, object and network mapping. */
static HfHealthManager prop33_manager;
static void *prop33_manager_ptr=&prop33_manager;
static uint8_t prop33_hp[0x1B8],prop33_ext[0x1C],prop33_boss[24],prop33_object[0x30],prop33_budget[0x16B0];
static void *prop33_descriptor=fixture_descriptor;
static bool prop33_have_desc,prop33_have_object,prop33_have_net,prop33_cancel,prop33_fail,prop33_prebind;
static bool prop33_readonly,prop33_bad_unit,prop33_fail_send;
static int prop33_authority_bit;
static uint32_t prop33_net,prop33_count,prop33_removed,prop33_budgeted,prop33_sent;
static ConstructPacket prop33_packet;
static unsigned prop33_expected;
static uint32_t prop33_state_value=HF_STATE_MISSION;
static uint32_t prop33_state(HfMod *mod) {(void)mod;return prop33_state_value;}
static uintptr_t prop33_global(HfMod *mod,const char *name)
{
    if (!strcmp(name,"HealthManager")) return (uintptr_t)&prop33_manager_ptr;
    return fixture_global(mod,name);
}
static bool prop33_alternate;
static unsigned prop33_reactivations;
static uint32_t tower_handle=79;
static bool tower_armed;
static int tower_unexpected_bulk_query(uint32_t unit,uint32_t mask,uint8_t *out)
{
    (void)unit;(void)mask;(void)out;
    assert(!"Tower activation must not toggle every inherited actor");
    return 0;
}
static uint8_t prop33_new_object[0x30];
static void prop33_teleport(uint32_t unit,int32_t node,const float *goal)
{
    if (unit==124) {assert(prop33_alternate && !node);memcpy(prop_pending,goal,12);return;}
    prop_teleport(unit,node,goal);
}
static void prop33_submit(void *world,void *object)
{
    if (prop33_expected==PROP_TOWER) tower_armed=false; /* Native pose refreshed the actor list. */
    if (object==prop33_new_object) {assert(world==fixture_mission && prop33_alternate);memcpy(prop_actual,prop_pending,12);return;}
    prop_update(world,object);
}
static void *prop33_unit(uint32_t handle)
{
    if (handle==789) return prop33_object;
    if (handle==124) return prop33_alternate ? prop33_new_object : NULL;
    if (handle!=123 || !prop33_have_object) return NULL;
    return prop33_bad_unit ? prop33_object : fixture_unit_object;
}
static uint8_t *prop33_describe(uint32_t id)
{ return id==66 ? prop33_boss : prop33_have_desc && id==42 ? fixture_descriptor : NULL; }
static int prop33_authority(HfMod *mod,uint32_t entity)
{ (void)mod;return entity==66 ? 1 : entity==42 ? prop33_authority_bit : -1; }
static uint32_t prop33_network(HfMod *mod,uint32_t network)
{ (void)mod;return prop33_have_net && network==prop33_net ? 42 : INVALID_ENTITY; }
static int prop33_write(uintptr_t at,const void *data,size_t bytes)
{
    assert(at==(uintptr_t)prop33_hp+0x14 || at==(uintptr_t)prop33_ext+0x14);
    if (prop33_readonly && at==(uintptr_t)prop33_hp+0x14) return 1;
    return fixture_write(at,data,bytes);
}
static void prop33_remove(void *manager,uint32_t entity)
{assert(manager==fixture_manager_object && (entity==42 || entity==87));++prop33_removed;}
static void prop33_budget_remove(void *budget,uint32_t entry)
{assert(budget==prop33_budget && entry<=2);++prop33_budgeted;}
static uint32_t prop33_actor(uint32_t unit,uint32_t name,uint32_t *index)
{
    assert((unit==123 || (unit==124 && prop33_alternate)) && name==native_construct_actor_names[prop33_expected] && !index);
    if (unit==124) ++prop33_reactivations;
    return prop33_expected==PROP_TOWER ? tower_handle : 79;
}
static void prop33_enable(const uint32_t *handles,uint32_t count,int enabled)
{
    assert(count==1 && enabled==1);
    if (prop33_expected==PROP_TOWER) {
        assert(*handles==tower_handle && *handles && *handles!=UINT32_MAX);
        tower_armed=true;
    } else assert(*handles==79);
}
static int prop33_publish(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{
    (void)mod;
    if (!bytes) return 0;
    assert(key==encounter_row_key(prop_slot_key+(prop33_expected==PROP_BOOK?3:0)));
    assert(bytes==sizeof prop33_packet && bytes<=64);
    if (prop33_fail_send) return 1;
    memcpy(&prop33_packet,data,bytes);++prop33_sent;return 0;
}
static void prop33_values(int32_t hp,int32_t total,uint32_t life)
{
    memcpy(prop33_hp+0x14,&hp,4);memcpy(prop33_ext+0x14,&total,4);memcpy(prop33_hp+0x19C,&life,4);
}
static uint32_t *prop33_spawn(uint32_t *out,uint64_t resource,void *data)
{
    const unsigned slot=prop33_expected==PROP_BOOK?3:0;
    PropRequest *r=&prop_requests[slot];
    void *context=NULL;memcpy(&context,(uint8_t *)data+0x48,sizeof context);
    assert(r->busy && r->input==data && context==r->context);
    assert(resource==native_prop_resources[prop33_expected]);
    ++prop33_count;
    spawn_native_prop(slot,prop33_expected,(float[]){2,3,4},99999999u);
    if (prop33_fail) {*out=INVALID_ENTITY;return out;}
    *out=42;
    prop33_have_desc=prop33_have_object=prop33_have_net=prop33_prebind;
    prop33_authority_bit=prop33_prebind?1:-1;
    memcpy(fixture_descriptor,&resource,8);memcpy(fixture_descriptor+8,out,4);
    memcpy(fixture_descriptor+12,&(uint32_t){123},4);memcpy(fixture_descriptor+16,&prop33_net,4);
    if (prop33_prebind) {
        HfSpawnEvent e={.entity=42,.network=prop33_net,.resource=resource,.authority=1};
        e.info.update=100u+prop33_count;
        assert(construct_spawn_event(&e));
    }
    if (prop33_cancel) retire_native_prop(slot,true);
    return out;
}
static void test_prop33_host(unsigned kind)
{
    const unsigned slot=kind==PROP_BOOK?3:0;
    NativeProp *p=&native_props[slot];
    const int32_t total=prop_limit(kind);
    const float goal[]={3,14,17};
    prop33_expected=kind;prop33_net=kind==PROP_TOWER ? 90 : 91;
    prop33_count=prop33_removed=prop33_budgeted=prop33_sent=0;
    prop33_prebind=prop33_fail=prop33_cancel=prop33_readonly=prop33_bad_unit=prop33_fail_send=false;
    prop33_values(total,total,0);memcpy(prop33_budget+0x1690,&(uint32_t){42},4);
    ULONGLONG n=15000;
    spawn_native_prop(slot,kind,goal,n);
    assert(p->entity==42 && prop33_count==1 && p->generation);
    const uint32_t first=p->generation;
    /* No early generation replacement while just one old binding survives. */
    tick_native_props(n+1);prop33_have_net=true;p->network=prop33_net;
    tick_native_props(n+6100);tick_native_props(n+15000);
    assert(p->entity==42 && !prop_can_emit(p) && !prop33_removed && p->state==PROP_LOST);
    prop33_have_desc=prop33_have_object=true;prop33_authority_bit=1;
    n+=16000;
    prop33_values(total-63,total,0);
    tick_native_props(n);
    assert(p->state==PROP_BOUND && p->generation==first && p->health==total-63 && prop_can_emit(p));
    prop33_fail_send=true;sync_constructs(n);
    assert(!prop33_sent);prop33_fail_send=false;sync_constructs(n+300);
    assert(prop33_sent==1 && prop33_packet.generation==first && prop33_packet.network==prop33_net &&
           prop33_packet.epoch==combat_epoch && prop33_packet.state==PROP_BOUND && prop33_packet.sequence==2);
    const unsigned writes_before=writes;
    if (kind==PROP_TOWER) {
        assert(total==3000 && tower_respawn_ms==25000 && tower_armed);
        unit_physics_handles=tower_unexpected_bulk_query;
        for (unsigned j=0;j<2;++j) {
            tower_handle=j ? UINT32_MAX : 0;
            tick_native_props(++n);
            assert(!tower_armed && !p->initialized && !prop_can_emit(p) && !p->visual);
            tick_native_props(++n);
            assert(!prop_can_emit(p) && p->generation==first && p->entity==42);
            tower_handle=107+j;
            tick_native_props(++n);
            assert(tower_armed && prop_can_emit(p) && p->health==total-63 && p->generation==first);
        }
    }
    /* Real callbacks once a simulated second for 10 minutes. */
    for (unsigned j=0;j<600;++j) {
        n+=1000;
        remove_entity_unless_boss(fixture_manager_object,42);budget_despawn(prop33_budget,0);
        if (kind==PROP_TOWER) tower_handle=200+j;
        prop_actual[2]-=3;tick_native_props(n);
        if (kind==PROP_TOWER) assert(tower_armed);
        assert(!prop33_removed && !prop33_budgeted && prop_can_emit(p) && p->health==total-63 &&
            p->generation==first && !memcmp(p->goal,prop_actual,12));
    }
    assert(writes==writes_before);
    if (kind==PROP_TOWER) {
        unit_physics_handles=NULL;
        puts("PASS tower rearm: 600 post-update handle replacements, no bulk activation, missing handles block emission, recovery preserves generation and HP");
    }
    remove_entity_unless_boss(fixture_manager_object,87);budget_despawn(prop33_budget,2);
    assert(prop33_removed==1 && prop33_budgeted==1);
    prop33_state_value=HF_STATE_PREPARE_MISSION;assert(!guard_prop_removal(42,false));prop33_state_value=HF_STATE_MISSION;
    prop33_authority_bit=0;assert(!guard_prop_removal(42,false));prop33_authority_bit=1;
    prop33_bad_unit=true;assert(!guard_prop_removal(42,false));prop33_bad_unit=false;
    last_spell.start=123;assert(!guard_prop_removal(42,true));last_spell.start=0;
    ++combat_epoch;assert(!guard_prop_removal(42,true));--combat_epoch;
    ++prop33_net;memcpy(fixture_descriptor+16,&prop33_net,4);
    assert(!guard_prop_removal(42,true));tick_native_props(++n);
    assert(!prop_can_emit(p) && p->generation==first);
    --prop33_net;memcpy(fixture_descriptor+16,&prop33_net,4);
    tick_native_props(++n);assert(prop_can_emit(p));
    boss.has_target=false;arsenal_start=n;actor_by_name=NULL;tick_arsenal(++n);actor_by_name=prop33_actor;
    assert(p->entity==42 && p->generation==first);boss.has_target=true;
    uint8_t previous_desc[24];memcpy(previous_desc,fixture_descriptor,24);
    memcpy(previous_desc+16,&(uint32_t){999},4);prop33_descriptor=previous_desc;
    prop33_values(0,total,2);tick_native_props(++n);
    assert(p->entity && !p->killed && !prop_can_emit(p) && !guard_prop_removal(42,false));
    prop33_descriptor=fixture_descriptor;prop33_values(total-63,total,0);
    tick_native_props(++n);assert(prop_can_emit(p));
    prop33_alternate=true;prop33_reactivations=0;memcpy(fixture_descriptor+12,&(uint32_t){124},4);
    tick_native_props(++n);assert(p->unit==123 && !prop_can_emit(p));
    prop33_have_object=false;tick_native_props(++n);
    assert(prop_can_emit(p) && p->unit==124 && p->object==prop33_new_object && prop33_reactivations==(kind==PROP_TOWER ? 2u : 1u));
    prop33_alternate=false;prop33_have_object=true;memcpy(fixture_descriptor+12,&(uint32_t){123},4);
    tick_native_props(++n);assert(prop_can_emit(p) && p->unit==123 && p->generation==first);
    prop33_have_desc=false;tick_native_props(++n);
    assert(!prop_can_emit(p) && p->state==PROP_LOST);
    prop33_have_object=prop33_have_net=false;tick_native_props(n+=7000);assert(p->entity);
    prop33_have_desc=prop33_have_net=prop33_have_object=true;
    tick_native_props(++n);assert(prop_can_emit(p) && p->generation==first && p->health==total-63 && writes==writes_before);

    /* Negative authority alone is insufficient. Keep the original handle
     * as long as either its object or its network binding is still present. */
#if PATCHOULI_PLAYER
    /* The last hit can land just before the entity disappears. No
     * diagnostic receipt is available to the player variant. */
    PropDamageKey key=begin_prop_damage(42,18);
    assert(key.epoch==combat_epoch && key.slot==OBS_PROP+slot && key.generation==first);
    assert(!begin_prop_damage(42,0).epoch && !begin_prop_damage(boss.entity,18).epoch);
    assert(!begin_prop_damage(INVALID_ENTITY,1).epoch);
    prop33_values(total-81,total,0);
    PropDamageKey stale=key; ++stale.generation;end_prop_damage(stale);
    assert(observed_hp[key.slot].hp==total-63);
    stale=key;++stale.epoch;end_prop_damage(stale);
    assert(observed_hp[key.slot].hp==total-63);
    end_prop_damage(key);
    assert(observed_hp[key.slot].hp==total-81);
#else
    watch_health(OBS_PROP+slot,42,total-81,0,677,0);
#endif
    prop33_authority_bit=-1;prop33_have_desc=false;tick_native_props(++n);
    tick_native_props(n+=7000);assert(p->entity && !p->absent_since);
    prop33_have_object=false;tick_native_props(n+=4000);assert(p->entity && !p->absent_since);
    prop33_have_net=false;tick_native_props(++n);tick_native_props(n+=1999);
    assert(p->entity==42);tick_native_props(++n);
    assert(!p->entity && p->restore_health==total-81 && p->retry_at==n+1500 && prop33_removed==1);
    assert(prop33_packet.state==PROP_ENDED && prop33_packet.generation==first);
    spawn_native_prop(slot,kind,goal,n+1499);assert(prop33_count==1);
    prop33_fail=true;spawn_native_prop(slot,kind,goal,n+=1500);
    assert(!p->entity && p->restore_health==total-81 && p->retry_at==n+3000);
    prop33_fail=false;prop33_prebind=true;prop33_net+=10;prop33_values(total+500,total+500,0);
    spawn_native_prop(slot,kind,goal,n+=3000);
    assert(p->entity==42 && prop33_count==3 && p->generation!=first && p->spawn_update==103);
    prop33_readonly=true;tick_native_props(++n);prop33_readonly=false;
    assert(!p->health_initialized && !prop_can_emit(p) && !memcmp(prop33_ext+0x14,&(int32_t){total+500},4));
    tick_native_props(++n);
    assert(prop_can_emit(p) && p->health==total-81 && !p->restore_health && p->network==prop33_net);
    HfKillEvent k={.victim=42,.dealer=87};k.info.update=104;killed(owner,&k,NULL);assert(!p->killed);
    prop33_values(0,total,2);k.info.update=102;killed(owner,&k,NULL);assert(!p->killed);
    k.info.update=105;killed(owner,&k,NULL);assert(p->killed && !prop_can_emit(p));
    assert(!guard_prop_removal(42,true));tick_native_props(++n);
    const ULONGLONG cooldown=(kind==PROP_TOWER ? tower_respawn_ms : 15000);
    assert(!p->entity && !p->restore_health && prop33_removed==2 && !native_prop_retired(p));
    assert((slot<3?arcane_towers[slot].respawn_at:drone_respawn[slot-3])==n+cooldown);
    killed(owner,&k,NULL);tick_native_props(n+100);
    assert(prop33_removed==2 && !p->entity);
    prop33_have_desc=prop33_have_object=prop33_have_net=false;prop33_authority_bit=-1;
    assert(native_prop_retired(p));
    prop33_cancel=true;spawn_native_prop(slot,kind,goal,n+=cooldown);
    assert(!p->entity && !prop_requests[slot].busy && prop33_count==4 && prop33_removed==3);
    prop33_have_desc=prop33_have_object=prop33_have_net=false;prop33_authority_bit=-1;
    assert(native_prop_retired(p));prop33_cancel=false;forget_construct_binding(slot);
}
static const float *prop33_node(uint32_t unit,int32_t node)
{
    if (unit==789) {static const float root[]={3,2,1};return root;}
    if (unit==124) {assert(prop33_alternate && !node);return prop_actual;}
    return prop_node(unit,node);
}
static uint32_t prop33_remote_share(HfMod *mod,uint64_t key,void *out,uint32_t size)
{
    (void)mod;
    if (key!=encounter_row_key(prop_slot_key+prop_remote_packet.slot) || size!=sizeof prop_remote_packet) return 0;
    memcpy(out,&prop_remote_packet,size);return size;
}
static void test_prop33_remote(unsigned kind)
{
    HfApi net=*api;const HfApi *saved=api;api=&net;
    const unsigned slot=kind==PROP_TOWER ? 0u : 3u;
    const int32_t hp=prop_limit(kind)-60;
    net.is_authority=prop_remote_authority;net.share_get=prop33_remote_share;
    memset(fixture_mission+0x14,0,4);
    prop33_expected=kind;prop33_have_net=false;prop33_have_desc=prop33_have_object=true;
    memcpy(fixture_descriptor,&native_prop_resources[kind],8);
    prop33_net=88;memcpy(fixture_descriptor+16,&prop33_net,4);
    prop33_values(hp,prop_limit(kind),0);
    prop_remote_packet=(ConstructPacket){.version=PROP_WIRE_VERSION,.generation=41,.sequence=9,.network=88,
        .kind=kind,.slot=slot,.state=PROP_BOUND,.epoch=combat_epoch,.origin={9,2,7}};
    /* receive_prop polls all slots. Keep time monotonic across both sequences. */
    ULONGLONG n=kind==PROP_TOWER ? 900000u : 1000000u;NativeProp *p=&native_props[slot];
    const unsigned before=writes;
    sync_constructs(n);assert(!p->entity);
    n+=18000;prop33_have_net=true;sync_constructs(n);tick_native_props(n);
    assert(p->remote && p->generation==41 && p->entity==42 && prop_can_emit(p) && p->health==hp);
    if (kind==PROP_TOWER) {
        assert(tower_armed);
        tower_handle=0;tick_native_props(++n);
        assert(!prop_can_emit(p) && !p->initialized && !p->visual && !tower_armed);
        tower_handle=1004;tick_native_props(++n);
        assert(prop_can_emit(p) && tower_armed && p->generation==41 && p->health==hp);
    }
    prop_remote_packet.origin[2]=55;
    sync_constructs(n+=100);assert(p->goal[2]==7);
    --prop_remote_packet.epoch;prop_remote_packet.sequence=12;sync_constructs(n+=100);assert(p->goal[2]==7);
    ++prop_remote_packet.epoch;--prop_remote_packet.generation;sync_constructs(n+=100);assert(p->goal[2]==7);
    ++prop_remote_packet.generation;prop_remote_packet.version=0;sync_constructs(n+=100);assert(p->goal[2]==7);
    prop_remote_packet.version=PROP_WIRE_VERSION;prop_remote_packet.state=PROP_LOST;
    sync_constructs(n+=100);tick_native_props(n);assert(!prop_can_emit(p) && p->entity && p->remote_hold);
    prop_remote_packet.state=PROP_BOUND;prop_remote_packet.sequence=13;
    sync_constructs(n+=100);tick_native_props(n);assert(prop_can_emit(p) && p->goal[2]==55);
    tick_native_props(n+=1800);assert(!prop_can_emit(p));tick_native_props(n+=18000);assert(p->entity);
    ++prop_remote_packet.sequence;sync_constructs(n+=100);tick_native_props(n);assert(prop_can_emit(p));
    prop_remote_packet.state=PROP_ENDED;++prop_remote_packet.sequence;
    sync_constructs(n+=100);assert(!p->entity);
    prop_remote_packet.state=PROP_BOUND;++prop_remote_packet.sequence;
    sync_constructs(n+=100);assert(!p->entity);
    ++prop_remote_packet.generation;prop_remote_packet.sequence=1;
    sync_constructs(n+=100);tick_native_props(n);assert(prop_can_emit(p) && p->generation==42);
    prop33_have_net=false;prop_remote_packet.generation=43;
    sync_constructs(n+=100);assert(!p->entity);
    prop_remote_packet.generation=42;prop_remote_packet.sequence=100;prop33_have_net=true;
    sync_constructs(n+=100);assert(!p->entity);
    prop_remote_packet.generation=43;prop_remote_packet.sequence=1;
    sync_constructs(n+=100);tick_native_props(n);assert(p->generation==43 && prop_can_emit(p));
    assert(before==writes);
    retire_native_prop(slot,false);forget_construct_binding(slot);api=saved;
    if (kind==PROP_TOWER)
        puts("PASS remote tower: late spawn, lost actor, rebind, stale packet, ended generation, no client Health writes");
}
#if !PATCHOULI_PLAYER
static HfRef prop33_infantry_model(uint32_t unit)
{assert(unit==123);return seaf_infantry_unit;}
#endif
#include "tower_gravity.h"
static void test_prop33(void)
{
    const HfApi *saved=api;HfMod *old=owner;HfApi mock=*api;api=&mock;
    const HfApi *table=&mock;owner=(HfMod *)&table;
    mock.global=prop33_global;mock.write=prop33_write;mock.game_state=prop33_state;
    mock.is_authority=prop33_authority;mock.entity_of_network=prop33_network;mock.share_set=prop33_publish;
    mock.session=NULL;
    unit_from_handle=prop33_unit;describe_entity=prop33_describe;node_position=prop33_node;
    unit_teleport_local_position=prop33_teleport;original_update_unit=prop33_submit;
    original_budget_despawn=prop33_budget_remove;remove_entity=prop33_remove;
    actor_by_name=prop33_actor;enable_unit_actors=prop33_enable;unit_physics_handles=NULL;
    request_entity_spawn=prop33_spawn;unit_resource_name=fixture_resource;
    unit_resource=0xABCD;native_prop_resources[0]=0x3021;native_prop_resources[1]=0x3022;
    prop33_manager=(HfHealthManager){.descriptors=&prop33_descriptor,.records=prop33_hp,.ext=prop33_ext,.count=1};
    void *world=fixture_mission;fixture_mode.mission=world;fixture_core.worlds=&world;fixture_core.world_count=1;
    memcpy(fixture_mission+0x14,&(uint32_t){1},4);
    memcpy(prop33_new_object+0x18,&world,sizeof world);memcpy(prop33_new_object+8,&(uint32_t){124},4);
    memcpy(prop33_object+0x18,&world,sizeof world);memcpy(fixture_unit_object+0x18,&world,sizeof world);
    memcpy(prop33_boss+8,&(uint32_t){66},4);memcpy(prop33_boss+12,&(uint32_t){789},4);
    memcpy(prop33_budget+0x1664,&(uint32_t){1},4);
    boss.entity=66;boss.network=55;combat_epoch=675;encounter_over=combat_authority_lost=false;
    last_spell=(LastSpell){0};remote_finale_stage=0;
    memset(native_props,0,sizeof native_props);memset(construct_network,0,sizeof construct_network);
    memset(prop_wire,0,sizeof prop_wire);
    test_tower_gravity();
    test_prop33_host(PROP_TOWER);test_prop33_host(PROP_BOOK);test_prop33_remote(PROP_TOWER);test_prop33_remote(PROP_BOOK);
#if !PATCHOULI_PLAYER
    const HfRef unrelated=0xFFAA;
    memcpy(fixture_descriptor,&unrelated,8);unit_resource_name=prop33_infantry_model;
    assert(!strcmp(origin_label(42,unrelated),"SEAF-infantry"));
    prop33_have_object=false;
    assert(!strcmp(origin_label(42,unrelated),"unknown"));
#endif
    api=saved;owner=old;
    puts("PASS rc33 props: 600s each, no-target, removal scopes, late bind, Health/handle reuse, proven loss, HP cap and rollback, stale kill, 25/15 s death, request reentry, late join, stale/ended packets, failed send");
}
