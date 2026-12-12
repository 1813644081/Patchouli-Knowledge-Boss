#include "koakuma_lifecycle.h"
#include "koakuma_binding.h"

static void familiar_defeat(ULONGLONG now)
{
    if (familiar_defeated || !familiar_owner() || !familiar_generation_current() ||
        familiar_death_generation!=familiar_life.generation || !familiar_life.death_confirmed) return;
    familiar_life.state=COMP_DEAD;
    familiar_defeated=true;
    if (familiar_bound()) {
        familiar_corpse=familiar_life.entity;familiar_corpse_unit=familiar_life.unit;
        familiar_dead.identity=(NativeIdentity){familiar_resource,familiar_corpse,familiar_corpse_unit,
                                                familiar_network,familiar_world};
        familiar_dead.epoch=combat_epoch;familiar_dead.generation=familiar_life.generation;
        familiar_dead.object=familiar_life.object;
        float burst[3];
        if (entity_position(familiar_corpse,burst)) {
            burst[2]+=1.6f;
            emit_arcane_burst(burst,stone_burst_resources[FIRE],5.0f,now);
            emit_arcane_burst(burst,moon_ring_resource,6.5f,now);
        }
        if (familiar_bound()) release_corpse_hit_actors(familiar_corpse_unit);
        if (familiar_bound()) activate_boss_ragdoll(familiar_corpse_unit);
    }
    familiar_publish_end();
    familiar_forget_instance();
    familiar_spawned=true;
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
    FamiliarSnapshot net={.cast_age=UINT32_MAX,.protocol=FAMILIAR_PROTOCOL,.boss_network=boss.network,.epoch=combat_epoch};
    if (host) {
        if (!familiar_owner() || familiar_defeated || familiar_request.generation) return;
        summon_familiar(now);
    } else if (!familiar_receive(&net)) return;
    if (!familiar_generation_current()) return;
    const uint32_t entity=familiar_life.entity;
    if (host && familiar_life.death_confirmed) {familiar_defeat(now);return;}
    NativeIdentity identity;
    if (!familiar_bind_unit(entity,&identity,now) || (host && api->is_authority(owner,entity)!=1)) {
        familiar_missing(now,host);return;
    }
    const uint32_t unit=identity.unit;
    int32_t hp=0,max_hp=0;uint32_t life=0;
    if (!read_familiar_health(&hp,&max_hp,&life) || max_hp!=FAMILIAR_HEALTH || hp>max_hp || life>16) {
        familiar_missing(now,host);return;
    }
    if (host) {
        if (hp<=0 || life>=2) {
            observe_familiar_health();
            if (familiar_life.death_confirmed) familiar_defeat(now);
            return;
        }
        if (!familiar_restore(hp,max_hp,life)) return;
        observe_familiar_health();
        if (familiar_life.death_confirmed) {familiar_defeat(now);return;}
        hp=familiar_life.health;
    } else if (hp<=0 || life>=2) {familiar_detach_pose();return;}
    float position[3];
    if (!familiar_bound() || !entity_position(entity,position) || !encounter_point_valid(position)) {
        familiar_missing(now,host);return;
    }
    familiar_invalid_since=0;familiar_life.absent_since=0;
    /* RemoveEntity is deferred. One intervening live tick is not a rejection
     * of the request. Discard a stale request after sustained healthy updates. */
    if (familiar_life.removed && now-familiar_life.removal_requested>=5000u) familiar_life.removed=false;
    familiar_life.state=COMP_LIVE;
    InterlockedExchange(&familiar_unit,(LONG)unit);
    familiar_enable_body(unit,now);
    if (!familiar_bound() || familiar_life.death_confirmed) return;
    if (host) {
        if (familiar_stage==1 && life==0 && hp>0 && hp<=FAMILIAR_HEALTH/2) {
            familiar_stage=2;
            familiar_next_spell=now+1150u;
            api->log(owner,"Koakuma stage 2: %d/%d, two counter-rotating crowns",hp,max_hp);
        }
        if (!boss.has_target) return;
        net.network=familiar_network;net.generation=familiar_life.generation;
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
        if (api->share_set && net.network && net.network<INVALID_NETWORK && now>=familiar_next_share &&
            familiar_generation_current() && familiar_life.generation==net.generation && !familiar_life.death_confirmed) {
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
}
