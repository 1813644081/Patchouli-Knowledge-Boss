/* Host-owned arcane attacks. Bullets retain the game's terrain collision. */
#include "asset_geometry.h"
static HfRef back_circle_resource;
static HfRef grimoire_resource;
static uint32_t back_circle_unit;
static const float patchouli_circle_radius=3.25f;
/* Damage is owned by the independent native entities in native_props. */
enum { TOWER_COUNT = 3, TOWER_HEALTH = 3000 };
static const float tower_visual_scale = 4.5f;

static const uint32_t tower_respawn_ms = 25000;
static struct {
    float origin[3];
    uint32_t visual;
    int32_t health;
    ULONGLONG respawn_at;
    bool hit_logged;
    ULONGLONG last_hit, native_hit_at;
    unsigned placement_attempt;
    float base[3],muzzle[3];
} arcane_towers[TOWER_COUNT];
static uint32_t drones[6];
static float drone_positions[6][3];
static bool drone_alive[6];
static int32_t drone_health[6];
static ULONGLONG drone_respawn[6];
static ULONGLONG arsenal_start, next_laser, next_drone;
static bool laser_configured;
static bool tower_site_ready;
static float tower_site[3];

static const uint64_t arsenal_share_key=UINT64_C(0x7061746368617273);
static ULONGLONG next_arsenal_share;
typedef struct {
    float points[3][3];
    int32_t health[3];
    uint32_t age, phase;
} ArsenalPacket;
_Static_assert(sizeof(ArsenalPacket)<=64,"Arsenal packet exceeds shared table");

static void sync_arsenal(ULONGLONG now)
{
    ArsenalPacket packet;
    if (!api->share_get || encounter_share_get(owner,arsenal_share_key,&packet,sizeof packet)!=sizeof packet ||
        packet.phase<1 || packet.phase>4 || packet.age>3600000u) return;
    for (unsigned i=0;i<TOWER_COUNT;++i)
        for (unsigned j=0;j<3;++j)
            if (!isfinite(packet.points[i][j]) || fabsf(packet.points[i][j])>100000) return;
    arsenal_start=now-packet.age;
    for (unsigned i=0;i<TOWER_COUNT;++i) {
        memcpy(arcane_towers[i].origin,packet.points[i],sizeof packet.points[i]);
        arcane_towers[i].health=packet.health[i];
    }
}
static float main_laser_aim[3];
#include "native_props_impl.h"
typedef struct {
    float target[3];
    float locked[3];
} LaserAim;
enum { TOWER_RAYS = 4, LASER_COUNT = 1 + TOWER_COUNT * TOWER_RAYS };
static const float laser_range = 39.0f;
static uint32_t laser_units[LASER_COUNT];
static bool laser_visible[LASER_COUNT];
static const uint64_t laser_aim_share_key = UINT64_C(0x70617463686c6173);

/* The visible beam has a fixed muzzle and rotates as one piece. The engine
 * resolves each damage pulse against terrain using the private projectile. */
static void show_laser(unsigned slot, const float origin[3], const float direction[3], float width,
                       bool pulse, HfProjectileSystem *system)
{
    laser_visible[slot] = true;
    if (pulse && fire_projectile) fire_projectile(system, laser_bolt, origin, direction, boss.entity, 0, 0);
    const HfRef resource = bolt_mesh_resources[MOON + 2];
    if (!set_local_scale || !set_local_rotation || !set_local_position || !can_get_resource ||
        !can_get_resource(UNIT_RESOURCE_TYPE, resource)) return;
    float pose[16];
    oriented_pose(origin, direction, 1.0f, pose);
    if (!laser_units[slot]) laser_units[slot] = spawn_visual(boss_world(), resource, pose);
    const uint32_t unit = laser_units[slot];
    if (!unit) return;
    const float basis[9] = {pose[0], pose[1], pose[2], pose[4], pose[5], pose[6], pose[8], pose[9], pose[10]};
    _Alignas(16) float rotation[4];
    rotation_quaternion(basis, rotation);
    const float scale[3] = {width, laser_range / 7.5f, width};
    set_local_position(unit, 0, origin);
    set_local_rotation(unit, 0, rotation);
    set_local_scale(unit, 0, scale);
}

static void clear_inactive_lasers(void)
{
    for (unsigned i = 0; i < LASER_COUNT; ++i) {
        if (laser_visible[i] || !laser_units[i]) continue;
        remove_visual_unit(laser_units[i], bolt_mesh_resources[MOON + 2]);
        laser_units[i] = 0;
    }
}

static void clear_arsenal(void)
{
    clear_terrain_queries();
    memset(laser_visible, 0, sizeof laser_visible);
    clear_inactive_lasers();
    next_laser = next_drone = next_arsenal_share = 0;
    if (host_mission() && api->share_set) encounter_share_set(owner, laser_aim_share_key, NULL, 0);
    remove_visual_unit(back_circle_unit,back_circle_resource);
    back_circle_unit=0;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {
        retire_native_prop(i,true);
        forget_construct_binding(i);
    }
    for (unsigned i=0;i<TOWER_COUNT;++i) {
        memset(&arcane_towers[i],0,sizeof arcane_towers[i]);
    }
    for (unsigned i=0;i<6;++i) {
        drones[i]=0;
        drone_alive[i]=false;
        drone_health[i]=0;
        drone_respawn[i]=0;
    }
    arsenal_start=0;
    tower_site_ready=false;
    if (host_mission() && api->share_set) encounter_share_set(owner,arsenal_share_key,NULL,0);
}

static bool rear_circle_pose(uint32_t entity,float radius,float pose[16])
{
    const uint32_t unit=entity_unit(entity);
    if (!rear_circle_unit_valid(unit) || !node_position) return false;
    /* Visual vertices and Physics share the exported node in every LOD. This pose
     * is only an emission origin; never reconstruct it from a target heading. */
    memset(pose,0,16*sizeof(float));pose[0]=pose[5]=pose[10]=radius;pose[15]=1;
    return read_value(node_position(unit,REAR_CIRCLE_NODE_INDEX),0,pose+12,3*sizeof(float)) && encounter_point_valid(pose+12);
}

static void enable_rear_circle_actors(uint32_t unit)
{
    if (!actor_by_name || !enable_unit_actors || !restore_live_rear_circle(unit)) return;
    uint32_t actors[sizeof rear_circle_actor_names/sizeof rear_circle_actor_names[0]],count=0;
    const bool familiar=unit==(uint32_t)familiar_unit;
    const unsigned expected=seal_count(familiar);
    for (unsigned i=0;i<expected;++i) {
        const uint32_t actor=actor_by_name(unit,rear_circle_actor_names[i],NULL);
        if (!actor || actor==UINT32_MAX) continue;
        bool duplicate=false;
        for (unsigned j=0;j<count;++j) if (actors[j]==actor) duplicate=true;
        if (!duplicate) actors[count++]=actor;
    }
    if (count) enable_unit_actors(actors,count,1);
#if !PATCHOULI_PLAYER
    static uint32_t reported[2],reported_count[2];
    const unsigned slot=unit==(uint32_t)familiar_unit ? 1u : 0u;
    if (reported[slot]!=unit || reported_count[slot]!=count) {
        PW_LOG(api, owner,"%s rear-circle bone %u, native hit actors %u/%u on unit %08x",slot ? "Koakuma" : "Patchouli",REAR_CIRCLE_NODE_INDEX,count,expected,unit);
        const HfHealth *record=api->record ? hf_record(owner,familiar ? familiar_resource : boss_resource,HfHealth) : NULL;
        PW_LOG(api, owner,"[SEAL-BODY] role=%s epoch=%u unit=%08x actors=%u/%u verified=%u",
            familiar ? "koakuma" : "boss",combat_epoch,unit,count,expected,
            count==expected && seal_tables_valid(record,familiar));
        reported[slot]=unit;reported_count[slot]=count;
    }
#endif
}

static void configure_laser(void)
{
    if (laser_configured || !laser_bolt || !api->projectile_row || !api->damage_row) return;
    const uintptr_t row = api->projectile_row(laser_bolt);
    const uintptr_t damage_row=api->damage_row(laser_damage);
    HfProjectileSettings pulse;
    HfDamageInfo damage;
    if (!row || !damage_row || api->read(row,&pulse,sizeof pulse) || api->read(damage_row,&damage,sizeof damage) ||
        pulse.type!=laser_bolt || pulse.damage!=laser_damage || damage.id!=laser_damage) return;
    pulse.velocity=round_speed[MOON+2]; pulse.lifetime=round_lifetime[MOON+2];
    pulse.gravity=pulse.drag=pulse.lifetime_variance=0;
    pulse.ricochets=0;
    pulse.spawn_effect=pulse.flight_effect=0;
    damage.standard_damage=damage.durable_damage=11;
    laser_configured=record_write_verified(damage_row,&damage,sizeof damage) && record_write_verified(row,&pulse,sizeof pulse);
}

static void tick_arsenal(ULONGLONG now)
{
    float root[3],center[3];
    if (!entity_position(boss.entity,root)) return;
    enable_rear_circle_actors(entity_unit(boss.entity));
    if (last_spell.start || remote_finale_stage || boss.entity==INVALID_ENTITY) {
        if (arsenal_start || back_circle_unit) clear_arsenal();
        return;
    }
    /* No living target (e.g. reinforcement) is not an encounter teardown. */
    if (!boss.has_target && host_simulates_boss()) {
        if (arsenal_start) tick_native_props(now);
        memset(laser_visible,0,sizeof laser_visible);
        clear_inactive_lasers();
        return;
    }
    if (!arsenal_start) arsenal_start=now;
    tick_native_props(now);
    if (host_simulates_boss() && !tower_site_ready && target_count) {
        unsigned lowest=0;
        for (unsigned i=1;i<target_count;++i)
            if (targets[i].foot[2]<targets[lowest].foot[2]) lowest=i;
        /* Keep the height from the same position used to place the towers.
         * Capture it before the meteor ascent, and reuse it on tower respawn. */
        if (targets[lowest].foot[2] <= boss.hover_anchor[2]+8.0f) {
            memcpy(tower_site,targets[lowest].foot,sizeof tower_site);
            tower_site_ready=true;
        }
    }
    float pose[16];
    const float r=patchouli_circle_radius;
    if (rear_circle_pose(boss.entity,r,pose)) {
        memcpy(center,pose+12,sizeof center);
        enable_rear_circle_actors(entity_unit(boss.entity));
    } else memcpy(center,root,sizeof center);
    configure_laser();
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);
    uint8_t running;
    memset(laser_visible, 0, sizeof laser_visible);
    if (!fire_projectile || !read_value(system,offsetof(HfProjectileSystem,running),&running,sizeof running) || running!=1) {
        clear_inactive_lasers();
        return;
    }
    const unsigned drone_count=boss.phase;
    float emitters[6][3];
    for (unsigned i=0;i<drone_count;++i) {
        const float angle=FULL_TURN*(float)i/drone_count+(float)((now-arsenal_start)%30000u)*FULL_TURN/30000;
        emitters[i][0]=root[0]+(boss.phase==1 ? 3.5f : 6.0f)*cosf(angle);
        emitters[i][1]=root[1]+(boss.phase==1 ? 3.5f : 6.0f)*sinf(angle);
        emitters[i][2]=root[2]+2.0f+1.2f*sinf(angle*2);
        drone_alive[i]=false;
        if (host_simulates_boss()) memcpy(native_props[3+i].goal,emitters[i],sizeof emitters[i]);
        if (host_simulates_boss() && !native_props[3+i].entity && now>=drone_respawn[i])
            spawn_native_prop(3+i,PROP_BOOK,emitters[i],now);
        /* Shoot from the committed carrier, not next frame's orbit goal.
         * Clients keep the goal received through ConstructPacket. */
        if (drones[i] && prop_can_emit(&native_props[3+i]) &&
            entity_position((uint32_t)native_props[3+i].entity,emitters[i])) {
            memcpy(drone_positions[i],emitters[i],sizeof emitters[i]);
            drone_alive[i]=true;
        }
    }
    if (host_simulates_boss() && boss.phase != 3 && now>=next_drone) {
        const unsigned chosen=(unsigned)((now-arsenal_start)/1600u)%drone_count;
        float aim[3]={boss.hover_target[0],boss.hover_target[1],boss.hover_target[2]+1};
        if (drone_alive[chosen])
            for (unsigned i=0;i<5;++i) fire_ray(system,usable_spell(chosen%ELEMENT_COUNT),emitters[chosen],aim,fan_offset(i,5,.18f),0);
        next_drone=now+1600u;
    }
    const bool host = host_simulates_boss();
    const bool fire = host && laser_configured && now >= next_laser;
    if (fire) next_laser = now + 120u;
    const ULONGLONG main_cycle=(now-arsenal_start)%7500u;
    LaserAim aim_packet;
    bool has_aim = laser_configured;
    if (host) {
        memcpy(aim_packet.target, boss.hover_target, sizeof aim_packet.target);
        if (main_cycle < 1100u) {
            memcpy(main_laser_aim, aim_packet.target, sizeof main_laser_aim);
            main_laser_aim[2] += 1;
        }
        memcpy(aim_packet.locked, main_laser_aim, sizeof aim_packet.locked);
    } else {
        has_aim = api->share_get && encounter_share_get(owner, laser_aim_share_key, &aim_packet, sizeof aim_packet) == sizeof aim_packet;
        for (unsigned axis = 0; has_aim && axis < 3; ++axis)
            has_aim = isfinite(aim_packet.target[axis]) && fabsf(aim_packet.target[axis]) < 100000 &&
                      isfinite(aim_packet.locked[axis]) && fabsf(aim_packet.locked[axis]) < 100000;
    }
    const ULONGLONG cycle=(now-arsenal_start)%16000u;
    if (boss.phase>=3) {
        for (unsigned i=0;i<TOWER_COUNT;++i) {
            if (!arcane_towers[i].visual && (host_simulates_boss() ? now>=arcane_towers[i].respawn_at : arcane_towers[i].health>0)) {
                if (host && !native_props[i].entity && tower_site_ready) {
                    float floor[3];bool pending;
                    if (terrain_query_result(0x1000u+i,now,floor,&pending)) {
                        if (fabsf(floor[2]-tower_site[2])>20) {
                            ++arcane_towers[i].placement_attempt;arcane_towers[i].respawn_at=now+1000;continue;
                        }
                        memcpy(arcane_towers[i].base,floor,sizeof floor);
                        memcpy(arcane_towers[i].origin,floor,sizeof floor);
                        arcane_towers[i].origin[2]+=TOWER_CENTER_ABOVE_FLOOR;
                        spawn_native_prop(i,PROP_TOWER,arcane_towers[i].origin,now);
                        arcane_towers[i].respawn_at=now+1500u;
                        if (native_props[i].entity) {
                            arcane_towers[i].health=TOWER_HEALTH;arcane_towers[i].hit_logged=false;
                            PW_LOG(api, owner,"[TOWER-GROUND] slot=%u floor=%.2f center=%.2f, independent native probe",i,floor[2],arcane_towers[i].origin[2]);
                        }
                    } else if (!pending) {
                        const unsigned attempt=arcane_towers[i].placement_attempt++;
                        const float angle=FULL_TURN*i/TOWER_COUNT+.31f*(float)(attempt%5);
                        const float query[3]={tower_site[0]+12*cosf(angle),tower_site[1]+12*sinf(angle),tower_site[2]+60};
                        const float down[3]={0,0,-1};
                        terrain_query_start(0x1000u+i,query,down,now);
                    }
                }
            }
            if (!has_aim || !arcane_towers[i].visual || !prop_can_emit(&native_props[i]) || cycle<2000u || cycle>=12000u) continue;
            const float speed=(i%2 ? -.48f : .54f)*(boss.phase==4 ? 1.25f : 1.0f);
            const float angle=(float)(now-arsenal_start)*.001f*speed;
            memcpy(arcane_towers[i].muzzle,arcane_towers[i].origin,sizeof arcane_towers[i].muzzle);
            arcane_towers[i].muzzle[2]+=TOWER_MUZZLE_ABOVE_CENTER;
            for (unsigned ray = 0; ray < TOWER_RAYS; ++ray) {
                const float heading = angle + ray * FULL_TURN / TOWER_RAYS;
                const float direction[3] = {cosf(heading), sinf(heading), 0};
                show_laser(1 + i * TOWER_RAYS + ray, arcane_towers[i].muzzle, direction, 1.20f, fire, system);
            }
        }
    }
    if (host_simulates_boss() && api->share_set && now>=next_arsenal_share) {
        ArsenalPacket packet={.age=(uint32_t)(now-arsenal_start),.phase=boss.phase};
        for (unsigned i=0;i<TOWER_COUNT;++i) {
            memcpy(packet.points[i],arcane_towers[i].origin,sizeof packet.points[i]);
            packet.health[i]=arcane_towers[i].health;
        }
        encounter_share_set(owner,arsenal_share_key,&packet,sizeof packet);
        if (has_aim) encounter_share_set(owner,laser_aim_share_key,&aim_packet,sizeof aim_packet);
        next_arsenal_share=now+350u;
    }
    /* Telegraph locks the shot 400 ms before firing, followed by a recovery window. */
    if (has_aim && main_cycle >= 1100u && main_cycle < 2300u) {
        float ray[3];
        const bool active = main_cycle >= 1500u;
        float muzzle[3];
        if (cone_ray(center, aim_packet.locked, 0, 0, ray)) {
            for (unsigned axis = 0; axis < 3; ++axis) muzzle[axis] = center[axis] + .6f * ray[axis];
            show_laser(0, muzzle, ray, active ? 2.2f : .22f, active && fire, system);
        }
    }
    clear_inactive_lasers();
}
