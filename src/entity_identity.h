/* Cleanup must identify the same native object, not merely an authority-owned
 * integer which may now name something else. Never destroy through a retired
 * unit world. All getters below are the reviewed SDK functions. */
typedef struct {HfRef resource;uint32_t entity,unit,network;void *world;} NativeIdentity;
static bool native_observe_life(bool *seen_alive,int32_t hp,uint32_t life)
{
    if (hp>0 && life<2) *seen_alive=true;
    return life>=2 || (*seen_alive && hp<=0);
}
static bool native_identity(uint32_t entity,HfRef resource,uint32_t network,uint32_t unit,void *world,NativeIdentity *out)
{
    NativeIdentity current={0};
    const void *descriptor=describe_entity && entity && entity!=INVALID_ENTITY ? describe_entity(entity) : NULL;
    if (!resource || !read_value(descriptor,0,&current.resource,8) || current.resource!=resource ||
        !read_value(descriptor,8,&current.entity,4) || current.entity!=entity ||
        !read_value(descriptor,12,&current.unit,4) || !current.unit ||
        !read_value(descriptor,16,&current.network,4) ||
        (network && network<INVALID_NETWORK && current.network!=network) || (unit && current.unit!=unit) ||
        !unit_from_handle || !read_value(unit_from_handle(current.unit),0x18,&current.world,sizeof current.world) ||
        (world && current.world!=world) || !visual_world_active(current.world)) return false;
    if (out) *out=current;
    return true;
}
static bool remove_native_identity(const NativeIdentity *identity)
{
    if (!identity || !remove_entity || !api->is_authority || api->is_authority(owner,identity->entity)!=1 ||
        !native_identity(identity->entity,identity->resource,identity->network,identity->unit,identity->world,NULL)) return false;
    void *manager=hf_global_EntityManager(owner);
    if (!manager) return false;
    remove_entity(manager,identity->entity);return true;
}
static bool native_retirement_live(uint32_t entity,HfRef resource,uint32_t network,uint32_t unit,void *world)
{
    if (!entity || (world && !visual_world_active(world))) return false;
    const void *descriptor=describe_entity ? describe_entity(entity) : NULL;
    HfRef actual=0;uint32_t id=0,current_network=0;
    if (read_value(descriptor,0,&actual,8) && actual==resource && read_value(descriptor,8,&id,4) && id==entity &&
        read_value(descriptor,16,&current_network,4) && current_network==network) return true;
    void *unit_world=NULL;
    return unit && unit_from_handle && read_value(unit_from_handle(unit),0x18,&unit_world,sizeof unit_world) && unit_world==world;
}
