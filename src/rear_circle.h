/* The two private character units share this exported node mapping. */
static bool rear_circle_unit_valid(uint32_t unit)
{
    void *world=NULL;
    if (!unit || !unit_from_handle || !unit_resource_name || !node_count ||
        !read_value(unit_from_handle(unit),0x18,&world,sizeof world) || !visual_world_active(world)) return false;
    const HfRef resource=unit_resource_name(unit);
    if (!resource || (resource!=unit_resource && resource!=familiar_unit_resource) || node_count(unit)!=100u) return false;
    /* Do not apply node 96 to an old/mismatched asset. The name lookup is an
     * extra check where available; the shipped private units have 100 nodes. */
    if (unit_has_node && unit_node &&
        (!unit_has_node(unit,REAR_CIRCLE_NODE_HASH) || unit_node(unit,REAR_CIRCLE_NODE_HASH)!=REAR_CIRCLE_NODE_INDEX)) return false;
    return true;
}

static bool rear_circle_visibility(uint32_t unit,bool visible)
{
    if (!set_local_scale || !rear_circle_unit_valid(unit)) return false;
    const float s=visible ? 1.0f : .0001f,scale[3]={s,s,s};
    set_local_scale(unit,REAR_CIRCLE_NODE_INDEX,scale);
    return true;
}

static bool restore_live_rear_circle(uint32_t unit)
{
    int32_t hp=0,maximum=0;uint32_t life=0;
    const bool familiar=unit && unit==(uint32_t)familiar_unit;
    const uint32_t entity=familiar ? (uint32_t)familiar_entity : boss.entity;
    const HfRef resource=familiar ? familiar_resource : boss_resource;
    const uint32_t network=familiar ? familiar_life.network : boss.network;
    if (!native_identity(entity,resource,network,unit,NULL,NULL) ||
        !(familiar ? read_familiar_health(&hp,&maximum,&life) : read_boss_health(&hp,&maximum,&life)) ||
        hp<=0 || life>=2) return false;
    return rear_circle_visibility(unit,true);
}

/* The delayed corpse check may run after a unit slot has been reused. Keep
 * the identity of that death, so it cannot hide the new owner's circle. */
static NativeIdentity circle_corpse_identity;
static void *circle_corpse_object;
static uint32_t circle_corpse_epoch;
static bool circle_corpse_current(void)
{
    const NativeIdentity *id=&circle_corpse_identity;
    return id->entity && id->entity==corpse_entity && id->unit==corpse_unit &&
        circle_corpse_epoch==combat_epoch &&
        native_identity(id->entity,id->resource,id->network,id->unit,id->world,NULL) &&
        unit_from_handle(id->unit)==circle_corpse_object;
}
