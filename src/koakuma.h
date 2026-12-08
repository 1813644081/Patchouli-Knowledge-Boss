static const uint64_t familiar_share_key = UINT64_C(0x6b6f616b756d6131);
static ULONGLONG familiar_next_share;
static unsigned familiar_cast_waves, familiar_cast_stage;
static uint32_t familiar_network;
static void *familiar_world;
static uint32_t familiar_retiring_entity,familiar_retiring_unit,familiar_retiring_network;
static void *familiar_retiring_world;
static uint32_t familiar_sequence,remote_familiar_sequence;
static bool remote_familiar_received;
typedef struct {float heading;uint32_t cast_age,moving,network,stage,protocol,boss_network,sequence;float position[3];} FamiliarSnapshot;
_Static_assert(sizeof(FamiliarSnapshot)<=HF_SHARE_VALUE_MAX,"familiar snapshot size");
static ULONGLONG familiar_invalid_since, familiar_invalid_log;
static _Alignas(16) uint8_t familiar_spawn_context[0x8a0];

static void clear_familiar(bool despawn)
{
    const uint32_t entity = (uint32_t)InterlockedExchange(&familiar_entity,0);
    const uint32_t unit=(uint32_t)InterlockedCompareExchange(&familiar_unit,0,0);
    NativeIdentity identity={0};
    const bool same=native_identity(entity,familiar_resource,familiar_network,unit,familiar_world,&identity) &&
        unit_resource_name && unit_resource_name(identity.unit)==familiar_unit_resource;
    if (despawn && same) {
        familiar_retiring_entity=identity.entity;familiar_retiring_unit=identity.unit;
        familiar_retiring_network=identity.network;familiar_retiring_world=identity.world;
    }
    if (same) release_corpse_hit_actors(identity.unit);
    InterlockedExchange(&familiar_unit,0);
    InterlockedExchange(&familiar_cast,0);
    InterlockedExchange(&familiar_moving,0);
    for (unsigned axis=0; axis<3; ++axis) InterlockedExchange(&familiar_goal[axis],0);
    remove_visual_unit(familiar_circle,back_circle_resource);
    familiar_circle = 0;
    familiar_cast_at = familiar_next_spawn = familiar_next_attack = familiar_next_spell = 0;
    familiar_next_share = 0;
    familiar_invalid_since=familiar_invalid_log=0;
    familiar_spawned = familiar_defeated = false;
    familiar_stage = familiar_cast_stage = familiar_cast_waves = 0;
    familiar_network=0;
    familiar_world=NULL;
    familiar_sequence=remote_familiar_sequence=0;
    remote_familiar_received=false;
    familiar_life=(CompanionLife){0};familiar_restore_health=0;
    InterlockedExchange(&familiar_death_entity,0);
    if (despawn && host_mission() && api->share_set) encounter_share_set(owner,familiar_share_key,NULL,0);
    if (despawn && same) remove_native_identity(&identity);
}

static void familiar_defeat(ULONGLONG now)
{
    if (familiar_defeated || !(uint32_t)familiar_entity || !familiar_life.death_confirmed) return;
    familiar_corpse=(uint32_t)InterlockedCompareExchange(&familiar_entity,0,0);
    familiar_corpse_unit=entity_unit(familiar_corpse);
    float burst[3];
    if (entity_position(familiar_corpse, burst)) {
        burst[2] += 1.6f;
        emit_arcane_burst(burst, stone_burst_resources[FIRE], 5.0f, now);
        emit_arcane_burst(burst, moon_ring_resource, 6.5f, now);
    }
    if (familiar_corpse_unit) {
        release_corpse_hit_actors(familiar_corpse_unit);
        activate_boss_ragdoll(familiar_corpse_unit);
    }
    const uint32_t network=familiar_network,sequence=familiar_sequence+1u;
    clear_familiar(false);
    if (host_mission() && api->share_set) {
        const FamiliarSnapshot ended={.protocol=2,.boss_network=boss.network,.network=network,.stage=3,.sequence=sequence};
        encounter_share_set(owner,familiar_share_key,&ended,sizeof ended);
    }
    familiar_spawned = familiar_defeated = true;
    familiar_return_until=now+12000u;
    if (boss.phase != 3 || !host_mission()) return;
    boss.casting = boss.preparing_bolt = false;
    boss.waves_remaining = boss.spell_sequence = 0;
    boss.turn_locked_until = now;
    boss.next_bolt = now+4000u;
    boss.next_spell = now+4500u;
    boss.next_random_moon = now+2500u;
    boss.next_tracked_moon = now+3400u;
    clear_meteor_warnings();
    remove_seal();
    pose_signal(0,now);
    api->log(owner,"[KOAKUMA-DEFEATED] confirmed death; invulnerability ends, Patchouli returns to 5-7 m hover at 8 m/s");
}

static void summon_familiar(ULONGLONG now)
{
    if (familiar_spawned || boss.phase != 3 || now < familiar_next_spawn || !familiar_resource ||
        !request_entity_spawn || !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE,familiar_unit_resource)) return;
    if (native_retirement_live(familiar_retiring_entity,familiar_resource,familiar_retiring_network,familiar_retiring_unit,familiar_retiring_world)) return;
    familiar_retiring_entity=familiar_retiring_unit=familiar_retiring_network=0;familiar_retiring_world=NULL;
    familiar_next_spawn = now + 1500u;
    const float start[3] = {boss.hover_target[0] + 11*cosf(boss.heading),
                            boss.hover_target[1] + 11*sinf(boss.heading), boss.hover_target[2]+9.0f};
    const float pose[16] = {1,0,0,0,0,1,0,0,0,0,1,0,start[0],start[1],start[2],1};
    memset(familiar_spawn_context,0,sizeof familiar_spawn_context);
    _Alignas(16) uint8_t spawn[0x58] = {1};
    const uint32_t network = INVALID_NETWORK;
    void *input = familiar_spawn_context;
    memcpy(spawn+4,&network,sizeof network);
    memcpy(spawn+8,pose,sizeof pose);
    memcpy(spawn+0x48,&input,sizeof input);
    uint32_t entity = 0;
    request_entity_spawn(&entity,familiar_resource,spawn);
    if (!entity || entity == INVALID_ENTITY) return;
    InterlockedExchange(&familiar_entity,(LONG)entity);
    familiar_world=boss_world();
    if (familiar_life.entity!=entity) familiar_life=(CompanionLife){.entity=entity};
    familiar_spawned = true;
    familiar_stage = 1;
    familiar_next_attack = now + 3000u;
    familiar_next_spell = now + 6000u;
    api->log(owner,"Koakuma summoned during stage 3: %08x, HP %u",entity,FAMILIAR_HEALTH);
}

static void fire_familiar_second_spell(void *system, uint32_t entity, const float origin[3], float yaw, unsigned wave)
{
    /* Two crowns turn in opposite directions and leave staggered gaps. */
    for (unsigned layer=0; layer<2; ++layer) {
        const float turn = yaw + (layer ? -.31f : .34f)*(float)wave + layer*.15f;
        const float pitch = layer ? .105f : -.065f;
        for (unsigned i=0;i<32;++i) {
            if ((i+2u*wave+layer)%6u==0) continue;
            const float angle=ring_angle(i,32,turn);
            const float ray[3]={cosf(angle)*cosf(pitch),sinf(angle)*cosf(pitch),sinf(pitch)};
            fire_projectile(system,usable_spell(layer ? MOON : FIRE),origin,ray,entity,0,0);
        }
    }
}

static void fire_familiar_spell(void *system, uint32_t entity, const float origin[3], float yaw)
{
    /* Broad red beads and crossing violet chains around two lanes. */
    for (unsigned lane = 0; lane < 4; ++lane) {
        const float direction = yaw + (lane & 1u ? .41f : -.41f) + (lane >= 2u ? FULL_TURN*.5f : 0);
        for (unsigned i = 0; i < 17; ++i) {
            const float angle = direction + fan_offset(i,17,.46f);
            const float pitch = (i & 1 ? .075f : -.045f);
            const float ray[3] = {cosf(angle)*cosf(pitch),sinf(angle)*cosf(pitch),sinf(pitch)};
            fire_projectile(system,usable_spell(i % 4u ? FIRE : MOON),origin,ray,entity,0,0);
        }
    }
}

static void tick_familiar(ULONGLONG now, bool host)
{
    FamiliarSnapshot net={.cast_age=UINT32_MAX,.network=familiar_network,.stage=familiar_stage,
        .protocol=2,.boss_network=boss.network};
    if (!host) {
        if (!api->share_get || encounter_share_get(owner,familiar_share_key,&net,sizeof net)!=sizeof net ||
            net.protocol!=2 || net.boss_network!=boss.network || net.stage<1 || net.stage>3 ||
            (remote_familiar_received && !encounter_sequence_after(net.sequence,remote_familiar_sequence))) return;
        remote_familiar_sequence=net.sequence;remote_familiar_received=true;
        if (net.stage==3) {
            clear_familiar(false);familiar_spawned=familiar_defeated=true;
            remote_familiar_sequence=net.sequence;remote_familiar_received=true;return;
        }
        if (!isfinite(net.heading) || fabsf(net.heading)>FULL_TURN || net.moving>1000u ||
            !net.network || net.network>=INVALID_NETWORK || !encounter_point_valid(net.position)) return;
        if (net.network!=familiar_network && api->entity_of_network) {
            const uint32_t resolved=api->entity_of_network(owner,net.network);
            HfRef resource=0;
            if (!read_value(describe_entity(resolved),0,&resource,8) || resource!=familiar_resource) return;
            clear_familiar(false);InterlockedExchange(&familiar_entity,(LONG)resolved);
            familiar_network=net.network;familiar_life=(CompanionLife){.entity=resolved,.network=net.network};
            familiar_spawned=true;remote_familiar_sequence=net.sequence;remote_familiar_received=true;
        }
    }
    if (host) summon_familiar(now);
    const uint32_t entity = (uint32_t)InterlockedCompareExchange(&familiar_entity,0,0);
    const uint32_t unit = entity ? entity_unit(entity) : 0;
    if (host) observe_familiar_health();
    const uint32_t dead=(uint32_t)InterlockedExchange(&familiar_death_entity,0);
    if (dead && dead==entity && familiar_life.entity==entity && familiar_life.death_confirmed) {
        familiar_defeat(now);return;
    }
    if (familiar_defeated) return;
    if ((!entity || !unit) && familiar_spawned && !familiar_defeated) {
        if (!familiar_invalid_since) familiar_invalid_since=now;
        if (now-familiar_invalid_since>=6000u && now>=familiar_invalid_log) {
            familiar_invalid_log=now+5000u;
            api->log(owner,"[KOAKUMA-FAULT] missing entity/unit %08x/%08x for %llu ms; not a confirmed defeat, authority=%d",
                entity,unit,(unsigned long long)(now-familiar_invalid_since),
                api->is_authority ? api->is_authority(owner,entity) : -1);
            remove_visual_unit(familiar_circle,back_circle_resource);
            familiar_circle=0;
        }
        /* A streamed-out/budget-retired live entity must not strand stage 3.
         * Recreate the same encounter participant with its last valid HP,
         * without granting a defeat or resetting the boss phase. */
        if (host && entity && now-familiar_invalid_since>=6000u && api->is_authority(owner,entity)<0) {
            const int32_t restore=companion_recovery_health(&familiar_life,FAMILIAR_HEALTH);
            api->log(owner,"[KOAKUMA-RECOVER] missing identity %08x; re-summoning with %d HP, defeat not awarded",entity,restore);
            clear_familiar(false);familiar_restore_health=restore;familiar_next_spawn=now+1000u;
        }
        return;
    }
    float position[3];
    NativeIdentity identity;
    if (!unit || !native_identity(entity,familiar_resource,familiar_network,unit,familiar_world,&identity) ||
        !unit_resource_name || unit_resource_name(unit)!=familiar_unit_resource || !entity_position(entity,position)) return;
    familiar_world=identity.world;
    familiar_invalid_since=0;
    familiar_life.unit=unit;
    InterlockedExchange(&familiar_unit,(LONG)unit);
    /* Enable every native hit actor, not just the leg-only name list. */
    toggle_unit_hit_actors(unit,true);
    enable_rear_circle_actors(unit);
    if (host) {net.network=familiar_network;net.stage=familiar_stage;}
    if (host) {
        if (familiar_restore_health>0) {
            uintptr_t hp,maximum,life;uint32_t state=0;
            if (!familiar_health_addresses(&hp,&maximum,&life) || api->read(life,&state,4) || state>=2 ||
                api->write(hp,&familiar_restore_health,4)) return;
            familiar_stage=familiar_restore_health<=FAMILIAR_HEALTH/2 ? 2 : 1;
            familiar_restore_health=0;observe_familiar_health();
        }
        int32_t hp, max_hp;
        uint32_t life;
        if (read_familiar_health(&hp,&max_hp,&life)) {
            companion_observe(&familiar_life,hp,max_hp,life);
            if (familiar_life.death_confirmed) {
                familiar_defeat(now);
                return;
            }
            if (familiar_stage==1 && life==0 && hp>0 && hp<=FAMILIAR_HEALTH/2) {
                familiar_stage=2;
                familiar_next_spell=now+1150u;
                api->log(owner,"Koakuma stage 2: %d/%d, two counter-rotating crowns",hp,max_hp);
            }
        }
        net.heading = atan2f(position[0]-boss.hover_target[0],boss.hover_target[1]-position[1]);
        const float altitude = boss.hover_target[2]+11.5f+1.5f*sinf((float)(now%16500u)*FULL_TURN/16500.0f);
        const float angle = (float)(now%48000u)*FULL_TURN/48000.0f;
        const float goal[3] = {boss.hover_target[0]+16.0f*cosf(angle),boss.hover_target[1]+16.0f*sinf(angle),altitude};
        memcpy(net.position,goal,sizeof goal);net.stage=familiar_stage;
        net.moving=(uint32_t)lroundf(clampf(horizontal_range(position,goal)*.42f,0,1)*1000);
        LONG bits[3];
        memcpy(bits,goal,sizeof bits);
        for (unsigned axis=0; axis<3; ++axis) InterlockedExchange(&familiar_goal[axis],bits[axis]);
        /* Koakuma is an independent unit with no motion record: teleport her to
         * the goal each tick so stage 2 cannot drop her through the world. */
        if (unit_teleport_local_position) unit_teleport_local_position(unit,0,goal);
        else if (set_local_position) set_local_position(unit,0,goal);
        HfProjectileSystem *system = hf_global_ProjectileSystem(owner);
        uint8_t running;
        if (fire_projectile && read_value(system,offsetof(HfProjectileSystem,running),&running,sizeof running) && running == 1 &&
            (ready_rounds & (1u << FIRE)) && usable_spell(MOON)) {
            if (!familiar_cast_at && now >= familiar_next_spell) {
                familiar_cast_at = now;
                familiar_cast_stage = familiar_stage;
                familiar_next_spell = now + (familiar_cast_stage==2 ? 5550u : 6600u);
                familiar_cast_waves = 0;
            }
            const unsigned waves = familiar_cast_stage == 2 ? 3u : 1u;
            if (familiar_cast_at && now-familiar_cast_at >= 520u+240u*familiar_cast_waves &&
                familiar_cast_waves < waves && now-familiar_cast_at <= 1150u) {
                const float origin[] = {position[0],position[1],boss.hover_target[2]+.93f};
                const float direction = net.heading+FULL_TURN*.25f;
                if (familiar_cast_stage == 2) fire_familiar_second_spell(system,entity,origin,direction,familiar_cast_waves);
                else fire_familiar_spell(system,entity,origin,direction);
                if (!familiar_cast_waves) api->log(owner,"Koakuma spell fired, stage %u, %u waves",familiar_cast_stage,waves);
                ++familiar_cast_waves;
                familiar_next_attack = now + (familiar_stage==2 ? 1800u : 2450u);
            }
            if (familiar_cast_at && now-familiar_cast_at >= 1150u) familiar_cast_at = 0;
            if (!familiar_cast_at && now >= familiar_next_attack) {
                const float origin[] = {position[0],position[1],position[2]+1.3f};
                const float aim[] = {boss.hover_target[0],boss.hover_target[1],boss.hover_target[2]+.93f};
                for (unsigned i = 0; i < 30; ++i) {
                    float ray[3];
                    if (cone_ray(origin,aim,fan_offset(i,30,.52f),i & 1u ? .026f : -.026f,ray))
                        fire_projectile(system,usable_spell(FIRE),origin,ray,entity,0,0);
                }
                familiar_next_attack = now + (familiar_stage==2 ? 1800u : 2450u);
            }
        }
        if (familiar_cast_at) net.cast_age = (uint32_t)(now-familiar_cast_at);
        if (api->share_set && now >= familiar_next_share) {
            net.sequence=++familiar_sequence;
            encounter_share_set(owner,familiar_share_key,&net,sizeof net);
            familiar_next_share = now + 100u;
        }
    }
    if (!host) {
        familiar_stage=net.stage;
        for (unsigned axis=0;axis<3;++axis) {LONG bits;memcpy(&bits,&net.position[axis],4);InterlockedExchange(&familiar_goal[axis],bits);}
        if (set_local_position) {
            float smooth[3];
            const float distance=hypotf(horizontal_range(position,net.position),position[2]-net.position[2]);
            for (unsigned axis=0;axis<3;++axis) smooth[axis]=distance>20 ? net.position[axis] : position[axis]+(net.position[axis]-position[axis])*.25f;
            set_local_position(unit,0,smooth);
        }
    }
    LONG packed;
    memcpy(&packed,&net.heading,sizeof packed);
    InterlockedExchange(&familiar_heading,packed);
    InterlockedExchange(&familiar_moving,(LONG)net.moving);
    InterlockedExchange(&familiar_cast,net.cast_age < 1150u ? (LONG)(((uint32_t)(now-net.cast_age)&~7u)|4u) : 0);
    enable_rear_circle_actors(entity_unit(entity));
}
