static uint32_t enable_native_prop_actor(uint32_t unit,unsigned kind)
{
    if (!unit || kind>PROP_STONE || !actor_by_name || !enable_unit_actors) return UINT32_MAX;
    const uint32_t actor=actor_by_name(unit,native_construct_actor_names[kind],NULL);
    if (!actor || actor==UINT32_MAX) return UINT32_MAX;
    /* The private tower has one authored hurt capsule. Do not enable the
     * inherited Watcher actors as extra targets when arming it. */
    if (kind!=PROP_TOWER) toggle_unit_hit_actors(unit,true);
    enable_unit_actors(&actor,1,1);
    return actor;
}

/* Entity slots in Health can move independently of the descriptor table.
 * Never read a previous network instance as damage to the current prop. */
static bool prop_health_descriptor(const NativeProp *p,const void *desc)
{
    uint32_t entity=0,unit=0,network=0;HfRef resource=0;
    return p && p->entity && p->kind<=PROP_BOOK &&
        read_value(desc,8,&entity,4) && entity==(uint32_t)p->entity &&
        read_value(desc,0,&resource,8) && resource==native_prop_resources[p->kind] &&
        read_value(desc,12,&unit,4) && unit && (!p->unit || p->unit==unit) &&
        read_value(desc,16,&network,4) && (!prop_network_valid(p->network) || network==p->network);
}
static bool native_prop_health(uint32_t entity,int32_t *hp,uint32_t *life)
{
    const HfHealthManager *manager=hf_global_HealthManager(owner);
    uint32_t count; void *descriptors=NULL,*records=NULL;
    if (!entity || !read_value(manager,offsetof(HfHealthManager,count),&count,sizeof count) || count>65536 ||
        !read_value(manager,offsetof(HfHealthManager,descriptors),&descriptors,sizeof descriptors) ||
        !read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) || !descriptors || !records) return false;
    /* Prefer the native index already verified by the companion reader.
     * Check the descriptor even on a cache hit. A migrated row can lag the
     * map for a frame; keep the bounded scan for that case. */
    uint32_t mapped=0;
    const NativeProp *tracked=NULL;
    for (unsigned slot=0;slot<NATIVE_PROP_COUNT;++slot)
        if ((uint32_t)native_props[slot].entity==entity) {tracked=&native_props[slot];break;}
    const bool indexed=native_index((const uint8_t *)manager+0x1030u,entity,&mapped) && mapped<count;
    for (uint32_t pass=0;pass<count;++pass) {
        const uint32_t i=!indexed ? pass : pass==0 ? mapped : pass<=mapped ? pass-1 : pass;
        void *descriptor=NULL; uint32_t id;
        if (!read_value(descriptors,(size_t)i*sizeof descriptor,&descriptor,sizeof descriptor) ||
            !read_value(descriptor,8,&id,sizeof id) || id!=entity ||
            (tracked && !prop_health_descriptor(tracked,descriptor))) continue;
        return read_value(records,(size_t)i*0x1B8u+0x14u,hp,sizeof *hp) &&
               read_value(records,(size_t)i*0x1B8u+0x19Cu,life,sizeof *life);
    }
    return false;
}

/* r79's root teleport + UpdateUnit also works for a carrier without a motion
 * record. All prop positioning goes through this entry, never through Boss
 * parenting or MoveObject's unrelated output arrays. */
static bool prop_pose_current(const NativeProp *prop,const NativeIdentity *id,void *object,
                              uint32_t epoch,uint32_t generation)
{
    return epoch==combat_epoch && prop->generation==generation && (uint32_t)prop->entity==id->entity &&
        !prop->retiring && !prop->killed && prop->unit==id->unit && prop->world==id->world &&
        native_identity(id->entity,id->resource,id->network,id->unit,id->world,NULL) && unit_from_handle(id->unit)==object;
}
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
        if ((prop->epoch && prop->epoch!=combat_epoch) || (prop->object && prop->object!=object) ||
            prop->killed || prop->linked || prop->anchor || prop->kind>PROP_BOOK || prop->world!=world ||
            !encounter_point_valid(prop->goal) ||
            !native_identity((uint32_t)prop->entity,native_prop_resources[prop->kind],prop->network,unit,world,&identity) ||
            unit_from_handle(unit)!=object) return false;
        int32_t hp=0;uint32_t life=0;
        if (native_prop_health(identity.entity,&hp,&life) && (life>=2 || (prop->seen_alive && hp<=0))) return false;
        const uint32_t epoch=combat_epoch,generation=prop->generation;
        float goal[3];memcpy(goal,prop->goal,sizeof goal);
        native_prop_pose_busy=true;
        if (unit_teleport_local_position) unit_teleport_local_position(unit,0,goal);
        else set_local_position(unit,0,goal);
        /* A native callback may retire/reuse this slot. Never submit a stale
         * object after the teleport returns. The original bypasses our hook. */
        bool same=prop_pose_current(prop,&identity,object,epoch,generation);
        if (same) original_update_unit(world,object);
        same=same && prop_pose_current(prop,&identity,object,epoch,generation);
        float actual[3];
        if (same && entity_position(identity.entity,actual) && prop->state!=PROP_LOST && !prop->remote_hold &&
            fabsf(actual[0]-goal[0])<.05f && fabsf(actual[1]-goal[1])<.05f && fabsf(actual[2]-goal[2])<.05f) {
            if (prop->kind==PROP_TOWER && prop->state==PROP_BOUND && prop->initialized) {
                /* UpdateUnit can rebuild the actor list. Reacquire the single
                 * keyframed receiver after the root has actually committed. */
                const uint32_t actor=enable_native_prop_actor(unit,PROP_TOWER);
                if (prop_pose_current(prop,&identity,object,epoch,generation)) {
                    prop->initialized=actor!=UINT32_MAX;
                    prop->pose_ready=prop->initialized && prop->state==PROP_BOUND && !prop->remote_hold;
                }
            } else prop->pose_ready=true;
        }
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
    if (prop_network_valid(prop->retiring_network) && api->entity_of_network &&
        api->entity_of_network(owner,prop->retiring_network)==prop->retiring_entity) return false;
    HfRef resource=0;uint32_t id=0,network=0;
    const void *descriptor=describe_entity ? describe_entity(prop->retiring_entity) : NULL;
    if (read_value(descriptor,0,&resource,8) && prop->kind<=PROP_BOOK && resource==native_prop_resources[prop->kind] &&
        read_value(descriptor,8,&id,4) && id==prop->retiring_entity &&
        read_value(descriptor,16,&network,4) &&
        (!prop_network_valid(prop->retiring_network) || network==prop->retiring_network)) return false;
    void *world=NULL;
    if (prop->retiring_unit && unit_from_handle &&
        read_value(unit_from_handle(prop->retiring_unit),0x18,&world,sizeof world) && world==prop->retiring_world) return false;
released:
    prop->retiring_entity=prop->retiring_unit=prop->retiring_network=0;prop->retiring_world=NULL;
    return true;
}
#include "prop_lifecycle.h"

#include "construct_sync.h"
