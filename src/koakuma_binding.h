/* Resolve from the live descriptor. The spawn event's requested network can
 * still be 0x7fff even after the game has assigned a real network number. */
static bool familiar_bind_unit(uint32_t entity,NativeIdentity *id,ULONGLONG now)
{
    if (!familiar_generation_current() || !familiar_world || familiar_world!=boss_world() ||
        !native_identity(entity,familiar_resource,familiar_network,0,familiar_world,id) ||
        !unit_resource_name || unit_resource_name(id->unit)!=familiar_unit_resource) return false;
    void *object=unit_from_handle(id->unit);
    if (!object) return false;
    if (familiar_life.object && (familiar_life.unit!=id->unit || familiar_life.object!=object)) {
        if (familiar_life.removed || unit_from_handle(familiar_life.unit)==familiar_life.object ||
            id->network!=familiar_life.network || id->unit==familiar_life.unit) return false;
        familiar_detach_pose();
    }
    const bool first=!familiar_life.unit;
    familiar_life.unit=id->unit;familiar_life.object=object;
    familiar_network=familiar_life.network=id->network;
    if (first) {
        familiar_clear_entrance();
        entrances[1]=(EntranceEffect){.entity=entity,.start=now};
    }
    return familiar_bound();
}

static void familiar_enable_body(uint32_t unit,ULONGLONG now)
{
    if (!familiar_bound() || unit!=familiar_life.unit) return;
    /* Refresh the native list even when a delayed actor is still unavailable.
     * A slot or an actor handle from an earlier body is never reused. */
    toggle_unit_hit_actors(unit,true);
    if (now<familiar_actor_check || !actor_by_name || !enable_unit_actors || !zone_of_node || !api->record) return;
    const HfHealth *health=hf_record(owner,familiar_resource,HfHealth);
    if (!health || !rear_circle_unit_valid(unit)) return;
#if PATCHOULI_PLAYER
    unsigned count=0,invalid=0;
#else
    unsigned found[K_GROUPS]={0},count=0,defaults=0,invalid=0,bad_seal=0;
    uint32_t first_bad=0;
#endif
    uint32_t ids[sizeof koakuma_actors/sizeof *koakuma_actors];
    for (unsigned i=0;i<sizeof ids/sizeof *ids;++i) {
        const uint32_t handle=actor_by_name(unit,koakuma_actors[i].actor,NULL);
        const unsigned group=koakuma_actors[i].group;
        if (!handle || handle==UINT32_MAX) continue;
        bool duplicate=false;
        for (unsigned j=0;j<count;++j) if (ids[j]==handle) duplicate=true;
        if (duplicate) continue;
        const uintptr_t zone=(uintptr_t)zone_of_node(0,(void *)health,koakuma_actors[i].node);
        const bool seal=group==K_CIRCLE;
        const bool body_default=zone==(uintptr_t)health+0x40u && group!=K_HEAD && !seal;
        bool valid=health_zone_address(health,zone);
        if (seal) {
            const uint32_t actor=koakuma_actors[i].actor;
            const uintptr_t shape=(uintptr_t)zone_of_node(0,(void *)health,actor);
            valid=seal_zone_valid(health,zone,true,REAR_CIRCLE_NODE_HASH) &&
                  seal_zone_valid(health,shape,true,actor);
        } else if (body_default) {PW_DEV(++defaults);valid=true;}
        else if (valid) {
            uint32_t id=0;
            valid=read_value((const void *)zone,SEAL_ID,&id,4) && !seal_hit_name(true,id);
        }
        if (!valid) {PW_DEV(if (!invalid) first_bad=koakuma_actors[i].actor; bad_seal+=seal); ++invalid;}
        ids[count++]=handle;PW_DEV(++found[group]);
    }
    if (!familiar_bound() || unit!=familiar_life.unit) return;
    if (count) enable_unit_actors(ids,count,1);
    const bool ready=count==sizeof ids/sizeof *ids && !invalid && restore_live_rear_circle(unit);
    if (!ready) enable_rear_circle_actors(unit);
#if !PATCHOULI_PLAYER
    if (!familiar_actor_check || ready!=familiar_actors_ready || (!ready && now>=familiar_invalid_log)) {
        PW_LOG(api, owner,"[KOAKUMA-BODY] gen=%u entity=%08x unit=%08x actors=%u/56 head=%u torso=%u arms=%u/%u legs=%u/%u seal=%u/25 aux=%u default_zone=%u invalid_zone=%u ready=%u invalid_seal=%u first_bad_actor=%08x",
            familiar_life.generation,familiar_life.entity,unit,count,found[K_HEAD],found[K_TORSO],found[K_ARM_A],
            found[K_ARM_B],found[K_LEG_A],found[K_LEG_B],found[K_CIRCLE],found[K_AUX],defaults,invalid,ready,bad_seal,first_bad);
        if (!ready) familiar_invalid_log=now+5000;
    }
#endif
    familiar_actors_ready=ready;
    familiar_actor_check=now+(ready ? 500u : 200u);
}

#if !PATCHOULI_PLAYER
/* A resolved actor is not proof of a hit. Log the first observed HP decrease
 * per node group for this summon, leaving the game's damage path untouched. */
static void familiar_log_hit(uint32_t generation,uint32_t node,int32_t before)
{
    static const char *const names[K_GROUPS]={"head","torso","arm-a","arm-b","leg-a","leg-b","seal","aux"};
    if (!generation || generation!=familiar_life.generation || !familiar_generation_current() ||
        before<=0 || !familiar_life.health_valid || familiar_life.health>=before) return;
    for (unsigned i=0;i<sizeof koakuma_actors/sizeof *koakuma_actors;++i) if (koakuma_actors[i].node==node || koakuma_actors[i].actor==node) {
        const unsigned group=koakuma_actors[i].group;
        if (familiar_life.hit_groups&(1u<<group)) return;
        familiar_life.hit_groups|=1u<<group;
        PW_LOG(api, owner,"[KOAKUMA-HIT] gen=%u entity=%08x group=%s node=%08x hp=%d->%d",
            generation,familiar_life.entity,names[group],node,before,familiar_life.health);
        return;
    }
}
#endif

static void familiar_publish_end(void)
{
    if (!api->share_set || !host_simulates_boss() || !combat_epoch || !familiar_life.generation) return;
    const FamiliarSnapshot ended={.protocol=FAMILIAR_PROTOCOL,.epoch=combat_epoch,.generation=familiar_life.generation,
        .boss_network=boss.network,.stage=3,.network=familiar_life.network,.sequence=++familiar_sequence};
    encounter_share_set(owner,familiar_share_key,&ended,sizeof ended);
}

/* Nothing is committed until the new network ID resolves locally. A shared
 * row that arrived before the entity can be tried again on the next tick. */
static bool familiar_receive(FamiliarSnapshot *net)
{
    if (!combat_epoch || combat_authority_lost || !api->share_get ||
        encounter_share_get(owner,familiar_share_key,net,sizeof *net)!=sizeof *net ||
        net->protocol!=FAMILIAR_PROTOCOL || net->epoch!=combat_epoch || net->boss_network!=boss.network ||
        !net->generation || net->stage<1 || net->stage>3) return false;
    if (remote_pending_epoch==net->epoch && remote_pending_generation && net->generation!=remote_pending_generation &&
        !encounter_sequence_after(net->generation,remote_pending_generation)) return false;
    const bool known=remote_familiar_received && remote_familiar_epoch==net->epoch;
    const bool same=known && remote_familiar_generation==net->generation;
    if (known && (familiar_defeated || (!same && !encounter_sequence_after(net->generation,remote_familiar_generation)) ||
        (same && !encounter_sequence_after(net->sequence,remote_familiar_sequence)))) return false;
    if (same && familiar_network && net->network!=familiar_network) return false;
    if (net->stage==3) {
        if (same) familiar_begin_exit(GetTickCount64(),false);
        familiar_forget_instance();
        familiar_defeated=familiar_spawned=true;
        familiar_life=(CompanionLife){.generation=net->generation,.epoch=combat_epoch,.boss_id=boss.entity,
            .state=COMP_DEAD,.death_confirmed=true};
    } else {
        if (!isfinite(net->heading) || fabsf(net->heading)>FULL_TURN || net->moving>1000 ||
            !net->network || net->network>=INVALID_NETWORK || !encounter_point_valid(net->position) ||
            !api->entity_of_network || (net->cast_age!=UINT32_MAX && net->cast_age>1150u)) return false;
        /* A newer generation may reach us before its entity. Fence older
         * deaths immediately, but don't consume this sequence until bind. */
        if (!same) {
            remote_pending_generation=net->generation;remote_pending_epoch=net->epoch;
            if (known && familiar_entity) familiar_forget_instance();
        }
        const uint32_t resolved=api->entity_of_network(owner,net->network);
        NativeIdentity id;void *world=boss_world();
        if (!world || !native_identity(resolved,familiar_resource,net->network,0,world,&id) ||
            unit_resource_name(id.unit)!=familiar_unit_resource || (same && resolved!=familiar_life.entity)) return false;
        if (!same) {
            familiar_forget_instance();
            familiar_life=(CompanionLife){.epoch=combat_epoch,.boss_id=boss.entity,.generation=net->generation,
                .entity=resolved,.network=net->network,.state=COMP_SPAWNING};
            familiar_world=world;familiar_network=net->network;
            familiar_defeated=false;familiar_spawned=true;
            InterlockedExchange(&familiar_entity,(LONG)resolved);
        }
    }
    remote_pending_generation=remote_pending_epoch=0;
    remote_familiar_received=true;remote_familiar_epoch=net->epoch;
    remote_familiar_sequence=net->sequence;remote_familiar_generation=net->generation;
    return net->stage!=3;
}

static bool familiar_restore(int32_t hp,int32_t maximum,uint32_t life)
{
    if (!familiar_restore_health) return true;
    uintptr_t address,limit,state;
    if (life || hp<=0 || hp>maximum || maximum!=FAMILIAR_HEALTH || !familiar_owner() ||
        api->is_authority(owner,familiar_life.entity)!=1 || !familiar_health_addresses(&address,&limit,&state)) return false;
    /* Never heal legitimate hits received before the replacement was bound. */
    const int32_t restored=hp<familiar_restore_health ? hp : familiar_restore_health;
    if ((hp!=restored && !record_write_verified(address,&restored,4)) ||
        !read_familiar_health(&hp,&maximum,&life) || life || hp<=0 || hp>restored) return false;
    familiar_restore_health=0;
    companion_observe(&familiar_life,hp,maximum,life);
    return true;
}
