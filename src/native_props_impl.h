static uint32_t enable_native_prop_actor(uint32_t unit,unsigned kind)
{
    if (!unit || kind>PROP_STONE || !actor_by_name || !enable_unit_actors) return UINT32_MAX;
    const uint32_t actor=actor_by_name(unit,native_construct_actor_names[kind],NULL);
    if (!actor || actor==UINT32_MAX) return UINT32_MAX;
    toggle_unit_hit_actors(unit,true);
    if (enable_unit_actors) enable_unit_actors(&actor,1,1);
    return actor;
}

static bool native_prop_health(uint32_t entity,int32_t *hp,uint32_t *life)
{
    const HfHealthManager *manager=hf_global_HealthManager(owner);
    uint32_t count; void *descriptors=NULL,*records=NULL;
    if (!entity || !read_value(manager,offsetof(HfHealthManager,count),&count,sizeof count) || count>65536 ||
        !read_value(manager,offsetof(HfHealthManager,descriptors),&descriptors,sizeof descriptors) ||
        !read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) || !descriptors || !records) return false;
    for (uint32_t i=0;i<count;++i) {
        void *descriptor=NULL; uint32_t id;
        if (!read_value(descriptors,(size_t)i*sizeof descriptor,&descriptor,sizeof descriptor) ||
            !read_value(descriptor,8,&id,sizeof id) || id!=entity) continue;
        return read_value(records,(size_t)i*0x1B8u+0x14u,hp,sizeof *hp) &&
               read_value(records,(size_t)i*0x1B8u+0x19Cu,life,sizeof *life);
    }
    return false;
}

/* r79's root teleport + UpdateUnit also works for a carrier without a motion
 * record. All prop positioning goes through this entry, never through Boss
 * parenting or MoveObject's unrelated output arrays. */
static _Thread_local bool native_prop_pose_busy;
static bool native_prop_pose(uint32_t unit,void *world,void *object)
{
    if (native_prop_pose_busy || !initialization_committed || !runtime_core_ready || !unit ||
        !world || !object || !original_update_unit || (!unit_teleport_local_position && !set_local_position)) return false;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {
        NativeProp *prop=&native_props[i];
        if (prop->unit!=unit || !prop->entity) continue;
        prop->pose_ready=false;
        NativeIdentity identity;
        if (prop->killed || prop->linked || prop->anchor || prop->kind>PROP_BOOK || prop->world!=world ||
            !encounter_point_valid(prop->goal) ||
            !native_identity((uint32_t)prop->entity,native_prop_resources[prop->kind],prop->network,unit,world,&identity) ||
            unit_from_handle(unit)!=object) return false;
        int32_t hp=0;uint32_t life=0;
        if (native_prop_health(identity.entity,&hp,&life) && (life>=2 || (prop->seen_alive && hp<=0))) return false;
        const uint32_t epoch=combat_epoch;
        float goal[3];memcpy(goal,prop->goal,sizeof goal);
        native_prop_pose_busy=true;
        if (unit_teleport_local_position) unit_teleport_local_position(unit,0,goal);
        else set_local_position(unit,0,goal);
        /* A native callback may retire/reuse this slot. Never submit a stale
         * object after the teleport returns. The original bypasses our hook. */
        bool same=epoch==combat_epoch && (uint32_t)prop->entity==identity.entity && !prop->killed &&
            prop->unit==unit && prop->world==world &&
            native_identity(identity.entity,identity.resource,identity.network,unit,world,NULL) && unit_from_handle(unit)==object;
        if (same) original_update_unit(world,object);
        same=same && epoch==combat_epoch && (uint32_t)prop->entity==identity.entity && !prop->killed &&
            prop->unit==unit && prop->world==world &&
            native_identity(identity.entity,identity.resource,identity.network,unit,world,NULL) && unit_from_handle(unit)==object;
        float actual[3];
        if (same && entity_position(identity.entity,actual))
            prop->pose_ready=fabsf(actual[0]-goal[0])<.05f && fabsf(actual[1]-goal[1])<.05f && fabsf(actual[2]-goal[2])<.05f;
        native_prop_pose_busy=false;
        /* Consumed even if a callback retired it: the hook must not call the
         * original a second time or dereference the retired object. */
        return true;
    }
    return false;
}

static bool native_prop_retired(NativeProp *prop)
{
    if (!prop->retiring_entity) return true;
    if (prop->retiring_world && !visual_world_active(prop->retiring_world)) goto released;
    HfRef resource=0;uint32_t id=0,network=0;
    const void *descriptor=describe_entity ? describe_entity(prop->retiring_entity) : NULL;
    if (read_value(descriptor,0,&resource,8) && prop->kind<=PROP_BOOK && resource==native_prop_resources[prop->kind] &&
        read_value(descriptor,8,&id,4) && id==prop->retiring_entity &&
        read_value(descriptor,16,&network,4) && network==prop->retiring_network) return false;
    void *world=NULL;
    if (prop->retiring_unit && unit_from_handle &&
        read_value(unit_from_handle(prop->retiring_unit),0x18,&world,sizeof world) && world==prop->retiring_world) return false;
released:
    prop->retiring_entity=prop->retiring_unit=prop->retiring_network=0;prop->retiring_world=NULL;
    return true;
}
static void retire_native_prop(unsigned slot,bool despawn)
{
    if (slot>=NATIVE_PROP_COUNT) return;
    NativeProp *prop=&native_props[slot];
    const uint32_t entity=(uint32_t)InterlockedExchange(&prop->entity,0);
    NativeIdentity identity={0};
    const bool same=prop->kind<=PROP_BOOK && native_identity(entity,native_prop_resources[prop->kind],prop->network,prop->unit,prop->world,&identity);
    if (despawn && same) {
        /* Reserve before the native call; RemoveEntity may re-enter callbacks. */
        prop->retiring_entity=identity.entity;prop->retiring_unit=identity.unit;
        prop->retiring_network=identity.network;prop->retiring_world=identity.world;
    }
    remove_visual_unit(prop->visual,prop->kind==PROP_TOWER ? small_stone_visuals[METAL] : grimoire_resource);
    prop->visual=0;
    remove_visual_unit(prop->anchor,seal_resource);
    prop->anchor=prop->unit=prop->network=0;
    prop->world=NULL;
    prop->linked=false;
    prop->deadline=0;
    prop->initialized=prop->pose_ready=false;
    clear_construct_metadata(entity);
    prop->health=0;
    prop->killed=prop->health_initialized=prop->seen_alive=false;
    if (despawn && same) remove_native_identity(&identity);
}

static void spawn_native_prop(unsigned slot,unsigned kind,const float point[3],ULONGLONG now)
{
    if (slot>=NATIVE_PROP_COUNT || kind>PROP_BOOK || !encounter_point_valid(point)) return;
    NativeProp *prop=&native_props[slot];
    if (prop->entity || !native_prop_retired(prop) || !host_simulates_boss() || !request_entity_spawn || !native_prop_resources[kind]) return;
    prop->kind=kind;
    prop->world=boss_world();
    if (!visual_world_active(prop->world)) return;
    memcpy(prop->goal,point,sizeof prop->goal);
    prop->deadline=now+6000u;
    memset(prop->context,0,sizeof prop->context);
    void *context=prop->context;
    const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,point[0],point[1],point[2],1};
    _Alignas(16) uint8_t spawn[0x58]={1};
    const uint32_t no_network=INVALID_NETWORK;
    memcpy(spawn+4,&no_network,4); memcpy(spawn+8,pose,sizeof pose); memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity=0;
    request_entity_spawn(&entity,native_prop_resources[kind],spawn);
    if (!entity || entity==INVALID_ENTITY) { prop->deadline=0; return; }
    InterlockedExchange(&prop->entity,(LONG)entity);
    prop->health=kind==PROP_TOWER ? 3000 : 250;
    api->log(owner,"Native %s entity %08x requested; engine Physics and Health own all hits",
        kind==PROP_TOWER ? "tower" : "grimoire",entity);
}

static void tick_native_props(ULONGLONG now)
{
    static ULONGLONG next_prop_log;
    const bool log_props = PATCHOULI_DIAGNOSTICS && now>=next_prop_log;
    if (log_props) next_prop_log=now+1000u;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {
        NativeProp *prop=&native_props[i];
        const uint32_t entity=(uint32_t)prop->entity;
        prop->pose_ready=false;
        if (!entity) continue;
        uint32_t stored=0,network=INVALID_NETWORK;HfRef resource=0;
        const void *descriptor=describe_entity ? describe_entity(entity) : NULL;
        const bool identity=read_value(descriptor,8,&stored,4) && stored==entity &&
            read_value(descriptor,0,&resource,8) && prop->kind<=PROP_BOOK && resource==native_prop_resources[prop->kind] &&
            read_value(descriptor,16,&network,4) && (!prop->network || prop->network==network);
        if (!identity) {
            if (now<prop->deadline) continue;
            api->log(owner,"[NATIVE-PROP] identity expired slot=%u entity=%08x; refusing health/motion/despawn",i,entity);
            retire_native_prop(i,false);
            if (i<3) {arcane_towers[i].visual=0;arcane_towers[i].health=0;arcane_towers[i].respawn_at=now+tower_respawn_ms;}
            else {drones[i-3]=0;drone_health[i-3]=0;drone_alive[i-3]=false;drone_respawn[i-3]=now+15000u;}
            continue;
        }
        const uint32_t unit=identity ? entity_unit(entity) : 0;
        NativeIdentity witnessed;
        if (unit && !native_identity(entity,resource,prop->network,0,prop->world,&witnessed)) continue;
        if (unit && prop->unit && unit!=prop->unit && unit_from_handle(prop->unit)) continue;
        if (unit) prop->world=witnessed.world;
        if (unit!=prop->unit) {prop->unit=unit;prop->initialized=prop->pose_ready=false;}
        if (network && network<INVALID_NETWORK) prop->network=network;
        /* Native root submission below does not require a MoveObject record. */
        if (log_props) api->log(owner,"[NATIVE-PROP] slot=%u entity=%08x network=%08x unit=%08x initialized=%u",i,entity,prop->network,unit,prop->initialized);
        int32_t hp; uint32_t life;
        if (prop->killed) {hp=0;life=2;}
        if (prop->killed || native_prop_health(entity,&hp,&life)) {
            prop->health=hp;
            if (prop->killed || native_observe_life(&prop->seen_alive,hp,life)) {
                float point[3]; memcpy(point,prop->goal,sizeof point);
                if (unit) entity_position(entity,point);
                emit_element_burst(point,prop->kind==PROP_TOWER ? METAL : (i-3)%ELEMENT_COUNT,now);
                retire_native_prop(i,true);
                if (i<3) { arcane_towers[i].visual=0; arcane_towers[i].health=0; arcane_towers[i].respawn_at=now+tower_respawn_ms; }
                else { drones[i-3]=0; drone_health[i-3]=0; drone_alive[i-3]=false; drone_respawn[i-3]=now+15000u; }
                continue;
            }
        }
        if (!unit) {
            if (now>=prop->deadline) {
                retire_native_prop(i,true);
                if (i<3) {arcane_towers[i].visual=0;arcane_towers[i].health=0;arcane_towers[i].respawn_at=now+tower_respawn_ms;}
                else {drones[i-3]=0;drone_alive[i-3]=false;drone_respawn[i-3]=now+15000u;}
            }
            continue;
        }
        if (!prop->health_initialized && host_simulates_boss())
            prop->health_initialized=initialize_construct_health(entity,prop->kind==PROP_TOWER ? 3000 : 250);
        if (!prop->initialized) {
            if (set_visibility) set_visibility(unit,0,1);
            const uint32_t actor=enable_native_prop_actor(unit,prop->kind);
            prop->initialized=actor!=UINT32_MAX;
            if (prop->initialized)
                api->log(owner,"Native prop %08x acquired unit %08x, HP %d, actual hurt actor %08x",entity,unit,prop->health,actor);
        }
        native_prop_pose(unit,prop->world,unit_from_handle(unit));
        float point[3];
        if (!prop->pose_ready || !entity_position(entity,point)) continue;
        if (log_props) api->log(owner,"[PROP-POSE] slot=%u entity=%08x unit=%08x goal=%.2f,%.2f,%.2f actual=%.2f,%.2f,%.2f",
            i,entity,unit,prop->goal[0],prop->goal[1],prop->goal[2],point[0],point[1],point[2]);
        const HfRef graphic=prop->kind==PROP_TOWER ? small_stone_visuals[METAL] : grimoire_resource;
        if (!prop->visual) {
            prop->visual=ground_visual(graphic,point,prop->kind==PROP_TOWER ? tower_visual_scale : 1.8f,true);
            if (prop->visual) toggle_unit_hit_actors(prop->visual,false);
        }
        if (prop->visual) set_local_position(prop->visual,0,point);
        if (i<3) {
            memcpy(arcane_towers[i].origin,point,sizeof point);
            arcane_towers[i].visual=prop->visual;arcane_towers[i].health=prop->health;
        }
        else { drones[i-3]=prop->visual; drone_health[i-3]=prop->health; }
    }
}

#include "construct_sync.h"
