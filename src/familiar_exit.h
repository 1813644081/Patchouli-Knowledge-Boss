/* The live rig has its own translated joints. Do not hand that pose to
 * the donor's unconstrained ragdoll. The short-lived exit model has a
 * separate unit key and no Physics, ragdoll profile, entity or Health. */
enum { FAMILIAR_HOLD_MS=140, FAMILIAR_EXIT_MS=760 };
typedef struct {
    uint32_t unit,epoch,generation,frame,cast;
    void *world,*object;
    float heading,glide,root[3];
    ULONGLONG start;
} FamiliarExit;
static FamiliarExit familiar_echo;
static volatile LONG familiar_echo_unit;
static struct {
    uint32_t unit,epoch,generation,entity,network,cast;
    void *world,*object;
    ULONGLONG stamp;
    float root[3],heading,glide;
} familiar_last_root;

static void familiar_remember_root(const float point[3],ULONGLONG now)
{
    if (!familiar_object_current(familiar_life.unit,familiar_life.object) || !encounter_point_valid(point)) return;
    familiar_last_root.unit=familiar_life.unit;familiar_last_root.generation=familiar_life.generation;
    familiar_last_root.epoch=combat_epoch;familiar_last_root.stamp=now;
    familiar_last_root.entity=familiar_life.entity;familiar_last_root.network=familiar_life.network;
    familiar_last_root.world=familiar_world;familiar_last_root.object=familiar_life.object;
    const LONG bits=InterlockedCompareExchange(&familiar_heading,0,0);
    memcpy(&familiar_last_root.heading,&bits,4);
    familiar_last_root.cast=(uint32_t)InterlockedCompareExchange(&familiar_cast,0,0);
    familiar_last_root.glide=clampf((float)InterlockedCompareExchange(&familiar_moving,0,0)*.001f,0,1);
    memcpy(familiar_last_root.root,point,12);
}
static bool familiar_echo_owned(const FamiliarExit *e)
{
    void *world=NULL;
    return e->unit && e->object && e->world && familiar_exit_resource && unit_from_handle && unit_resource_name &&
        unit_from_handle(e->unit)==e->object && read_value(e->object,0x18,&world,sizeof world) &&
        e->world==world && visual_world_active(world) && unit_resource_name(e->unit)==familiar_exit_resource;
}
static void familiar_remove_echo(void)
{
    const uint32_t unit=(uint32_t)InterlockedExchange(&familiar_echo_unit,0);
    const FamiliarExit old=familiar_echo;
    familiar_echo=(FamiliarExit){0};
    if (unit && unit==old.unit && familiar_echo_owned(&old)) remove_visual_unit(unit,familiar_exit_resource);
}
static bool familiar_render_echo(void *world,ULONGLONG now)
{
    const uint32_t unit=(uint32_t)InterlockedCompareExchange(&familiar_echo_unit,0,0);
    if (!unit) return false;
    const FamiliarExit e=familiar_echo;
    if (unit!=e.unit || world!=e.world || combat_epoch!=e.epoch || e.generation!=familiar_dead.generation ||
        encounter_over || combat_authority_lost || now<e.start || now-e.start>=FAMILIAR_EXIT_MS ||
        !familiar_echo_owned(&e) || !set_local_position || !set_local_rotation || !set_local_scale ||
        !node_count || node_count(unit)!=100u) return false;
    const float fraction=clampf(((float)(now-e.start)-FAMILIAR_HOLD_MS)/(FAMILIAR_EXIT_MS-FAMILIAR_HOLD_MS),0,1);
    const float t=fraction*fraction*(3-2*fraction);
    const float k=1.0f-.985f*t;
    _Alignas(16) const float hidden[4]={.0001f,.0001f,.0001f,0},scale[4]={k,k,k,0};
    /* Contract around the torso into the existing ring/burst, never stretch
     * individual joints or scale the live hit actors. */
    _Alignas(16) const float root[4]={e.root[0],e.root[1],e.root[2]+1.6f*(1-k),0};
    _Alignas(16) const float rotation[4]={0,0,sinf(e.heading*.5f),cosf(e.heading*.5f)};
    set_local_scale(unit,REAR_CIRCLE_NODE_INDEX,hidden);
    set_local_rotation(unit,0,rotation);set_local_position(unit,0,root);
    koakuma_pose_frame(unit,e.frame,e.cast,e.glide);
    set_local_scale(unit,0,scale);
    if ((uint32_t)InterlockedCompareExchange(&familiar_echo_unit,0,0)!=unit || !familiar_echo_owned(&e)) return false;
    if (original_update_unit) original_update_unit(world,e.object);
    return true;
}
static void familiar_start_echo(const float root[3],ULONGLONG now,bool cached)
{
    if (!familiar_exit_resource || !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE,familiar_exit_resource) ||
        !set_visibility || !original_update_unit || !set_local_position || !set_local_rotation || !set_local_scale ||
        !unit_from_handle || !unit_resource_name || !node_count || familiar_echo_unit || !familiar_world ||
        !visual_world_active(familiar_world) || familiar_world!=boss_world()) return;
    FamiliarExit e={.epoch=combat_epoch,.generation=familiar_dead.generation,.world=familiar_world,.start=now,
        .frame=(uint32_t)now,.cast=(uint32_t)InterlockedCompareExchange(&familiar_cast,0,0),
        .glide=clampf((float)InterlockedCompareExchange(&familiar_moving,0,0)*.001f,0,1)};
    LONG heading=InterlockedCompareExchange(&familiar_heading,0,0);
    memcpy(&e.heading,&heading,4);
    if (cached) {
        e.frame=(uint32_t)familiar_last_root.stamp;e.heading=familiar_last_root.heading;
        e.cast=familiar_last_root.cast;e.glide=familiar_last_root.glide;
    }
    if (!isfinite(e.heading)) return;
    e.heading+=FULL_TURN*.5f;
    memcpy(e.root,root,12);
    _Alignas(16) const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,root[0],root[1],root[2],1};
    e.unit=spawn_visual(e.world,familiar_exit_resource,pose);
    if (!e.unit) return;
    e.object=unit_from_handle(e.unit);
    if (!familiar_echo_owned(&e)) return;
    if (e.epoch!=combat_epoch || e.generation!=familiar_dead.generation || encounter_over || combat_authority_lost) {
        remove_visual_unit(e.unit,familiar_exit_resource);return;
    }
    familiar_echo=e;InterlockedExchange(&familiar_echo_unit,(LONG)e.unit);
    if (!familiar_render_echo(e.world,now)) familiar_remove_echo();
}
/* A native list can briefly contain only the legs even after all named
 * actors are available. Resolve this instance again, never reuse cached IDs. */
static unsigned familiar_disable_named(uint32_t unit)
{
    if (!actor_by_name || !enable_unit_actors || !familiar_bound() || familiar_life.unit!=unit) return 0;
    uint32_t handles[sizeof koakuma_actors/sizeof *koakuma_actors];
    unsigned count=0;
    for (unsigned i=0;i<sizeof handles/sizeof *handles;++i) {
        const uint32_t id=actor_by_name(unit,koakuma_actors[i].actor,NULL);
        if (!id || id==UINT32_MAX) continue;
        unsigned j=0;
        while (j<count && handles[j]!=id) ++j;
        if (j==count) handles[count++]=id;
    }
    if (!count || !familiar_bound() || familiar_life.unit!=unit) return 0;
    enable_unit_actors(handles,count,0);
    return count;
}
static void familiar_begin_exit(ULONGLONG now,bool host)
{
    /* Only a confirmed death or a matching terminal snapshot can enter.
     * A recent pose may outlive the native entity by one frame. It can
     * drive a visual, never a hide or deletion of a reused handle. */
    if (!familiar_generation_current() || (host && !familiar_life.death_confirmed) ||
        (familiar_dead.epoch==combat_epoch && familiar_dead.generation==familiar_life.generation)) return;
    const bool bound=familiar_bound();
    const bool recent=familiar_last_root.unit && familiar_last_root.unit==familiar_life.unit &&
        familiar_last_root.entity==familiar_life.entity && familiar_last_root.network==familiar_life.network &&
        familiar_last_root.object==familiar_life.object && familiar_last_root.world==familiar_world &&
        familiar_last_root.epoch==combat_epoch && familiar_last_root.generation==familiar_life.generation &&
        now>=familiar_last_root.stamp && now-familiar_last_root.stamp<=350 &&
        familiar_world && visual_world_active(familiar_world) && familiar_world==boss_world();
    if (!bound && !recent) return;
    familiar_corpse=bound ? familiar_life.entity : 0;
    familiar_corpse_unit=bound ? familiar_life.unit : 0;
    familiar_dead.identity=(NativeIdentity){familiar_resource,familiar_corpse,familiar_corpse_unit,
                                            familiar_network,familiar_world};
    familiar_dead.epoch=combat_epoch;familiar_dead.generation=familiar_life.generation;
    familiar_dead.object=bound ? familiar_life.object : NULL;familiar_dead.host=host;
    familiar_dead.retire=host && bound ? now+FAMILIAR_EXIT_MS+100 : 0;
    InterlockedExchange(&familiar_root_active,0);
    float root[3];
    if (recent) memcpy(root,familiar_last_root.root,12);
    const bool have_root=recent || (bound && entity_position(familiar_corpse,root) && encounter_point_valid(root));
    if (bound && familiar_bound() && set_visibility) set_visibility(familiar_corpse_unit,0,1);
    const unsigned disabled=bound ? familiar_disable_named(familiar_corpse_unit) : 0;
    if (bound && familiar_bound()) release_corpse_hit_actors(familiar_corpse_unit);
    if (have_root && visual_world_active(familiar_world) && familiar_world==boss_world()) {
        familiar_start_echo(root,now,recent);
        root[2]+=1.6f;
        emit_arcane_burst(root,stone_burst_resources[FIRE],5.0f,now);
        emit_arcane_burst(root,moon_ring_resource,6.5f,now);
    }
    PW_LOG(api, owner,"[KOAKUMA-EXIT] gen=%u entity=%08x host=%u source=%s echo=%08x duration_ms=%u bound=%u named_disabled=%u",
        familiar_dead.generation,familiar_life.entity,host,recent?"live":have_root?"root":"missing",
        (uint32_t)familiar_echo_unit,FAMILIAR_EXIT_MS,bound,disabled);
}
static void familiar_exit_tick(ULONGLONG now)
{
    if (familiar_echo_unit && !familiar_render_echo(familiar_echo.world,now)) familiar_remove_echo();
    if (!familiar_dead.retire || now<familiar_dead.retire) return;
    familiar_dead.retire=0;
    if (!familiar_dead.host || !familiar_defeated || !host_simulates_boss() || encounter_over ||
        combat_authority_lost || !familiar_corpse_matches(familiar_corpse)) return;
    /* RemoveEntity is deferred. Submit once, on the authority only, after
     * all kill callbacks have returned. A reused descriptor is never removed. */
    const NativeIdentity identity=familiar_dead.identity;
    const bool queued=remove_native_identity(&identity);
    PW_LOG(api, owner,"[KOAKUMA-EXIT] gen=%u entity=%08x echo_released=%u retire_queued=%u",
        familiar_dead.generation,identity.entity,!familiar_echo_unit,queued);
}
