/* Only a confirmed kill enters this path. End-of-mission teardown, a lost
 * descriptor and combat transport resets are not evidence of a kill. */
typedef struct {
    NativeIdentity id;
    void *object;
    ULONGLONG stamp;
    CharacterExit pose;
} BossExitPose;
static BossExitPose boss_last_pose;
static uint32_t boss_exit_generation;
static uint64_t boss_spawn_update;
static volatile LONG boss_echo_unit;
static CharacterExit boss_echo;
static struct {
    bool active,host,hunt;
    uint32_t run;
    ULONGLONG started;
} boss_departure;

static bool boss_pose_due(ULONGLONG now)
{
    return !boss_last_pose.stamp || now-boss_last_pose.stamp>=50u;
}

static bool boss_body_identity(NativeIdentity *id)
{
    return native_identity(boss.entity,boss_resource,boss.network,0,NULL,id) &&
        unit_resource_name && unit_resource_name(id->unit)==unit_resource &&
        (!last_spell.start || (last_spell.entity==id->entity && last_spell.unit==id->unit &&
          last_spell.world==id->world && last_spell.object==unit_from_handle(id->unit)));
}

static void boss_remember_pose(ULONGLONG now)
{
    NativeIdentity id;
    if (encounter_over || combat_authority_lost || !boss_body_identity(&id) || !node_position) return;
    BossExitPose snapshot={.id=id,.object=unit_from_handle(id.unit),.stamp=now};
    CharacterExit *p=&snapshot.pose;
    if (!snapshot.object || !read_value(node_position(id.unit,0),0,p->root,12) ||
        !encounter_point_valid(p->root)) return;
    const LONG bits=InterlockedCompareExchange(&visual_heading,0,0);
    memcpy(&p->heading,&bits,sizeof bits);
    if (!isfinite(p->heading)) return;
    p->cast=(uint32_t)InterlockedCompareExchange(&visual_cast,0,0);
    p->hit=(uint32_t)InterlockedCompareExchange(&visual_hit,0,0);
    p->glide=clampf((float)InterlockedCompareExchange(&visual_moving,0,0)*.001f,0,1);
    p->companion_defeated=familiar_defeated;
    p->hand_style=InterlockedCompareExchange(&visual_hand_style,0,0)!=0;
    p->world=id.world;p->frame=(uint32_t)now;p->generation=boss_exit_generation;
    boss_last_pose=snapshot;
}

/* Hide only the still-owned donor. The last sampled pose can never grant
 * permission to write to a handle or remove an entity. */
static void boss_hide_body(void)
{
    if (!visual_world_active(circle_corpse_identity.world) || !circle_corpse_current() ||
        !unit_resource_name || unit_resource_name(corpse_unit)!=unit_resource) return;
    if (set_visibility) set_visibility(corpse_unit,0,1);
    if (!circle_corpse_current()) return;
    if (!unit_physics_handles || !enable_unit_actors) rear_circle_visibility(corpse_unit,false);
    else release_corpse_hit_actors(corpse_unit);
    /* Physics handle enumeration can return a partial list on the death
     * frame. Resolve the embedded seal actors by name on the same unit. */
    if (!actor_by_name || !enable_unit_actors || !circle_corpse_current()) return;
    uint32_t ids[sizeof rear_circle_actor_names/sizeof *rear_circle_actor_names];
    unsigned count=0;
    for (unsigned i=0;i<sizeof ids/sizeof *ids;++i) {
        const uint32_t actor=actor_by_name(corpse_unit,rear_circle_actor_names[i],NULL);
        if (!actor || actor==UINT32_MAX) continue;
        unsigned j=0;
        while (j<count && ids[j]!=actor) ++j;
        if (j==count) ids[count++]=actor;
    }
    if (count && circle_corpse_current()) enable_unit_actors(ids,count,0);
}

static void protect_corpse(const NativeIdentity *id,ULONGLONG now)
{
    corpse_entity=id->entity;corpse_unit=id->unit;corpse_recheck=now+110u;
    circle_corpse_identity=*id;circle_corpse_object=unit_from_handle(id->unit);
    circle_corpse_epoch=combat_epoch;
    boss_hide_body();
}

static void boss_remove_echo(void)
{
    const uint32_t unit=(uint32_t)InterlockedExchange(&boss_echo_unit,0);
    const CharacterExit e=boss_echo;
    boss_echo=(CharacterExit){0};
    if (unit && unit==e.unit && character_echo_owned(&e,boss_exit_resource))
        remove_visual_unit(unit,boss_exit_resource);
}

static bool boss_render_echo(void *world,ULONGLONG now)
{
    const uint32_t unit=(uint32_t)InterlockedCompareExchange(&boss_echo_unit,0,0);
    if (!unit) return false;
    const CharacterExit e=boss_echo;
    return e.unit==unit && e.world==world && boss_departure.active && encounter_over &&
        boss.entity==INVALID_ENTITY && e.generation==boss_exit_generation &&
        character_draw_echo(&e,boss_exit_resource,&boss_echo_unit,false,now);
}

static void boss_exit_reset(void)
{
    ++boss_exit_generation;boss_spawn_update=0;
    boss_remove_echo();
    if (boss_departure.active) update_stone_bursts(0,true);
    memset(&boss_departure,0,sizeof boss_departure);
    boss_last_pose=(BossExitPose){0};
    corpse_entity=corpse_unit=0;corpse_recheck=0;
    circle_corpse_identity=(NativeIdentity){0};
    circle_corpse_object=NULL;circle_corpse_epoch=0;
    InterlockedExchange(&pending_boss_death,0);
}

static void boss_start_echo(CharacterExit e,ULONGLONG now)
{
    if (!boss_exit_resource || !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE,boss_exit_resource) ||
        !set_visibility || !original_update_unit || !set_local_position || !set_local_rotation || !set_local_scale ||
        !unit_from_handle || !unit_resource_name || !node_count || boss_echo_unit ||
        (!queue_world_unit_destroy && !destroy_world_unit) || !visual_world_active(e.world)) return;
    _Alignas(16) const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,e.root[0],e.root[1],e.root[2],1};
    e.start=now;
    e.unit=spawn_visual(e.world,boss_exit_resource,pose);
    if (!e.unit) return;
    e.object=unit_from_handle(e.unit);
    if (!character_echo_owned(&e,boss_exit_resource)) return;
    if (!boss_departure.active || e.generation!=boss_exit_generation || !encounter_over) {
        remove_visual_unit(e.unit,boss_exit_resource);return;
    }
    boss_echo=e;InterlockedExchange(&boss_echo_unit,(LONG)e.unit);
    if (!boss_render_echo(e.world,now)) boss_remove_echo();
}

static bool boss_pose_matches(ULONGLONG now,const NativeIdentity *current)
{
    const BossExitPose *p=&boss_last_pose;
    return p->stamp && now>=p->stamp && now-p->stamp<=350 && p->pose.generation==boss_exit_generation &&
        p->id.entity==boss.entity && p->id.resource==boss_resource && p->object &&
        (!boss.network || boss.network>=INVALID_NETWORK || boss.network==p->id.network) &&
        (!current || (p->id.unit==current->unit && p->id.network==current->network &&
                      p->id.world==current->world && p->object==unit_from_handle(current->unit))) &&
        visual_world_active(p->pose.world);
}

static void end_encounter(ULONGLONG now)
{
    if (encounter_over || boss.entity==INVALID_ENTITY || boss_departure.active ||
        (last_spell.start && !last_spell.finishing)) return;
    NativeIdentity id;
    /* A handle can be recycled between the kill callback and this tick.
     * Never transfer a recent kill to another instance with the same ID. */
    const bool recent=boss_pose_matches(now,NULL);
    const bool bound=boss_body_identity(&id) && (!recent || boss_pose_matches(now,&id));
    if (bound && !recent) boss_remember_pose(now);
    const bool have_pose=boss_pose_matches(now,bound ? &id : NULL);
    const CharacterExit pose=boss_last_pose.pose;
    const bool retire=bound && !combat_authority_lost && host_mission();
    const uint32_t generation=boss_exit_generation;
    /* Keep the native target intact through the original objective callback.
     * In a hunt, do not retire it until the game actually reports stage 2. */
    assassination_force_complete();
#ifdef PATCHOULI_MISSION_TEST
    assassination_confirm_death(boss.entity);
#endif
    boss_departure.active=true;boss_departure.started=now;boss_departure.host=retire;
#if PATCHOULI_NATIVE_MISSION
    boss_departure.hunt=native_assassination_active();
    boss_departure.run=assassination_run_generation;
#endif
    if (bound) protect_corpse(&id,now);
    clear_boss();
    if (!boss_departure.active || generation!=boss_exit_generation || !encounter_over) return;
    /* clear_boss() retires the combat epoch and ordinary burst pool. Keep
     * only the captured corpse identity and the separate exit generation. */
    if (bound) circle_corpse_epoch=combat_epoch;
    /* Start the visual clock after teardown, not while audio and gameplay
     * resources are being released on a busy frame. */
    const ULONGLONG after=GetTickCount64();
    if (after>now) now=after;
    boss_departure.started=now;
    InterlockedExchange(&pending_cue,EXIT_CUE);
    if (!have_pose || !visual_world_active(pose.world)) return;
    boss_start_echo(pose,now);
    if (!boss_departure.active || generation!=boss_exit_generation) return;
    const float center[3]={pose.root[0],pose.root[1],pose.root[2]+1.6f};
    emit_arcane_burst_in(pose.world,center,stone_burst_resources[FIRE],5.0f,now);
    emit_arcane_burst_in(pose.world,center,moon_ring_resource,6.5f,now);
}

static void boss_exit_tick(ULONGLONG now)
{
    if (!boss_departure.active) return;
    if (!encounter_over || boss.entity!=INVALID_ENTITY || now<boss_departure.started) {
        boss_exit_reset();return;
    }
    update_stone_bursts(now,false);
    if (boss_echo_unit && !boss_render_echo(boss_echo.world,now)) boss_remove_echo();
    if (corpse_recheck && now>=corpse_recheck) {
        corpse_recheck=0;boss_hide_body();
    }
    if (now-boss_departure.started<CHARACTER_EXIT_MS+100u) return;
    const bool owned=boss_departure.host && !combat_authority_lost && host_mission() &&
        visual_world_active(circle_corpse_identity.world) && circle_corpse_current() &&
        unit_resource_name && unit_resource_name(corpse_unit)==unit_resource;
#if PATCHOULI_NATIVE_MISSION
    if (owned && boss_departure.hunt) {
        if (!native_assassination_active() || boss_departure.run!=assassination_run_generation) {
            boss_departure.active=false;return;
        }
        if (!assassination_complete) return;
    }
#endif
    boss_departure.active=false;
    if (owned) {
        const NativeIdentity original=circle_corpse_identity;
        remove_native_identity(&original);
    }
}
