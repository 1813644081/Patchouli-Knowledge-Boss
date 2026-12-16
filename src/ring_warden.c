#ifndef PATCHOULI_NATIVE_MISSION
#define PATCHOULI_NATIVE_MISSION 1
#endif
#ifndef PATCHOULI_DIAGNOSTICS
#define PATCHOULI_DIAGNOSTICS 0
#endif
#ifndef PATCHOULI_BUILD_VERSION
#define PATCHOULI_BUILD_VERSION "development"
#endif
#include "runtime_mode.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <math.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "hellforge_mod.h"
#include "combat.h"
#include "encounter_geometry.h"
#include "encounter_motion.h"
#include "companion_lifecycle.h"
#include "donor_pose.h"
#include "patchouli_limb_fit.h"
#include "music_stream.h"

#define BOSS_GROUP "codex/ring_warden/patrol_group"
#define BOSS_MIN_LEVEL 1
#define BOSS_MAX_LEVEL 10
#define INVALID_ENTITY UINT32_MAX
#define INVALID_NETWORK 0x7FFFu
#define PATROL_PLAN_OFFSET 0x3A538u
#define PATROL_COUNT_OFFSET 0x5187Cu
#define PATROL_ENTRY_SIZE 0xD8u
#define PATROL_MAX_ENTRIES 96u
#define PLAN_SOURCE_ROW_OFFSET 0xA8u

#define NATIVE_BOLT 274u
#define PATCHOULI_UNIT "codex/ring_warden/unit/patchouli"
#define KOAKUMA_UNIT "codex/ring_warden/unit/koakuma"
#define PATCHOULI_EXIT_UNIT "codex/ring_warden/effect/patchouli_exit"
#define KOAKUMA_EXIT_UNIT "codex/ring_warden/effect/koakuma_exit"
#define SPELL_SEAL_UNIT "codex/ring_warden/effect/spell_seal"
#define FINALE_SEAL_UNIT "codex/ring_warden/effect/finale_seal"
#define SPELL_STONE_UNIT "codex/ring_warden/effect/spell_stone"
#define FINALE_FLASH_UNIT "codex/ring_warden/effect/finale_flash"
#define FINALE_BEAM_UNIT "codex/ring_warden/effect/finale_beam"
#define SPELL_SEAL_MATERIAL "codex/ring_warden/effect/m_seal"
#define UNIT_RESOURCE_TYPE UINT64_C(0xe0a48d0be9a7453f)
#define MATERIAL_RESOURCE_TYPE UINT64_C(0xeac0b497876adedf)
#define PARTICLES_RESOURCE_TYPE UINT64_C(0xa8193123526fad64)

static HfRef purple_barrier_resource;
#define HARVESTER_BUBBLE purple_barrier_resource
#define SHIELD_IMPACT_UNIT "codex/ring_warden/effect/shield_impact"
enum { BOLT_PATTERN_COUNT = 3, BOLT_MESH_LIMIT = 640, SHIELD_FLASH_LIMIT = 4, FINALE_BOMB_LIMIT = 24, SMALL_STONE_LIMIT = MAX_SMALL_STONES, MAX_BOSS_PLAYERS = 8 };
#include "finale_rules.h"
static const float engagement_range = 150.0f;
static const uint64_t engagement_share_key = UINT64_C(0x7061746368616767);
static const float shield_radius = 4.20f, shield_damage_scale = .85f;
static const uint32_t elemental_effects[] = {HF_STATUS_FIRE,HF_STATUS_FLAMER_SLOWED,HF_STATUS_GAS_CONFUSION,HF_STATUS_STUN_SMALL,HF_STATUS_FLAMER_SLOWED};
static const float round_speed[] = {7.0f, 7.45f, 6.4f, 7.4f, 6.2f, 9.1f, 12.2f,243.75f};
static const float round_lifetime[] = {6.3f, 6.0f, 6.8f, 6.0f, 7.0f, 2.0f, 4.0f,.16f};
#define BOLT_FLIGHT_EFFECT "codex/ring_warden/effect/bolt_flight"
#define OVERSEER_RIFLE_UNIT UINT64_C(0x0cf9b9b95edfef81)
#define OVERSEER_GRENADE_UNIT UINT64_C(0xb5ef9100ec51c961)
#define OVERSEER_GRENADE_ENTITY UINT64_C(0xc222e5f15e289e85)
#define HELLDIVER_AVATAR UINT64_C(0x4D1C334D294DFA97)
#include "audio_paths.h"
static wchar_t bgm_opening[AUDIO_PATH_CAP], bgm_final[AUDIO_PATH_CAP];
static wchar_t voice_folder[AUDIO_PATH_CAP], cue_folder[AUDIO_PATH_CAP];
#define BGM_OPENING bgm_opening
#define BGM_FINAL bgm_final
#define VOICE_FOLDER voice_folder
#define CUE_FOLDER cue_folder
#define HEALTH_RECEIVER_DEFAULT 0x198u
#define HEALTH_RECEIVER_FIRST 0x360u
#define HEALTH_ZONE_STRIDE 0x228u
#define HEALTH_ZONE_COUNT 38u
#define HELLDIVER_HIT_RECEIVER 17u
#define OVERSEER_ARMOR_HIT_RECEIVER 21u
#define INHERITED_HIT_RECEIVER 29u
#define POSE_JOINT_COUNT (sizeof pose_joints / sizeof pose_joints[0])
enum { LOCAL_CLIPS = 7, LOCAL_SAMPLES = 48, HAND_CLIPS = 6, HAND_NODES = 26 };

enum { FIRE, WATER, WOOD, METAL, EARTH, MOON = ELEMENT_COUNT };
static const char *const spell_names[] = {"fire", "water", "wood", "metal", "earth", "moon"};
static const char *const stone_burst_units[ELEMENT_COUNT] = {
    "codex/ring_warden/effect/stone_burst_fire", "codex/ring_warden/effect/stone_burst_water",
    "codex/ring_warden/effect/stone_burst_wood", "codex/ring_warden/effect/stone_burst_metal",
    "codex/ring_warden/effect/stone_burst_earth"
};
static const char *const bolt_names[] = {"ember", "azure", "wood", "metal", "earth", "lunar", "elemental"};
static const char *const spell_flights[] = {
    "codex/ring_warden/effect/ember_flight", "codex/ring_warden/effect/azure_flight",
    "codex/ring_warden/effect/wood_flight", "codex/ring_warden/effect/metal_flight",
    "codex/ring_warden/effect/earth_flight", "codex/ring_warden/effect/lunar_flight",
};

/* The original hit volumes are still used. They must not bypass the phase and shield loop. */
#define NONFATAL(n) {HF_FIELD(Health, zone_##n##_fatal), HF_U8(0)}
#define BODY_ZONE(n, share) \
    {HF_FIELD(Health, zone_##n##_armor), HF_U32(1)}, \
    {HF_FIELD(Health, zone_##n##_health), HF_I32(BOSS_HEALTH * 16)}, \
    {HF_FIELD(Health, zone_##n##_affects_main_health), HF_F32(share)}
static const HfSet boss_settings[] = {
    {HF_FIELD(Behavior, behavior_id), HF_U32(0)},
    {HF_FIELD(Health, health), HF_I32(BOSS_HEALTH)},
    /* Keep authored body actors alive for the main HP pool. Zone 26 is the
     * extra fatal volume on the donor, separate from its head, torso and arms. */
    {HF_FIELD(Health, health_2f0), HF_I32(BOSS_HEALTH * 16)},
    {HF_FIELD(Health, affects_main_health), HF_F32(1.0f)},
    {HF_FIELD(Health, health_2), HF_I32(BOSS_HEALTH * 16)},
    {HF_FIELD(Health, armor_2), HF_U32(1)},
    {HF_FIELD(Health, zone_1_affects_main_health), HF_F32(1.0f)},
    BODY_ZONE(2, 0.7f), BODY_ZONE(3, 0.7f),
    BODY_ZONE(4, 0.7f), BODY_ZONE(5, 0.7f),
    BODY_ZONE(6, 0.75f), BODY_ZONE(7, 0.75f), BODY_ZONE(8, 0.75f), BODY_ZONE(9, 0.75f),
    BODY_ZONE(10, 0.75f), BODY_ZONE(11, 0.75f), BODY_ZONE(12, 0.75f), BODY_ZONE(13, 0.75f),
    BODY_ZONE(14, 0.75f), BODY_ZONE(15, 0.75f), BODY_ZONE(16, 0.75f), BODY_ZONE(17, 0.75f),
    BODY_ZONE(18, 0.75f), BODY_ZONE(19, 0.75f), BODY_ZONE(20, 0.75f), BODY_ZONE(21, 0.75f),
    BODY_ZONE(22, 1.0f), BODY_ZONE(23, 1.0f), BODY_ZONE(24, 1.0f), BODY_ZONE(25, 1.0f), BODY_ZONE(26, 1.0f),
    {HF_FIELD(Health, zone_26_downs_on_death), HF_U8(0)},
    NONFATAL(0), NONFATAL(1), NONFATAL(2), NONFATAL(3), NONFATAL(4), NONFATAL(5),
    NONFATAL(6), NONFATAL(7), NONFATAL(8), NONFATAL(9), NONFATAL(10), NONFATAL(11),
    NONFATAL(12), NONFATAL(13), NONFATAL(14), NONFATAL(15), NONFATAL(16), NONFATAL(17),
    NONFATAL(18), NONFATAL(19), NONFATAL(20), NONFATAL(21), NONFATAL(22), NONFATAL(23),
    NONFATAL(24), NONFATAL(25), NONFATAL(26), NONFATAL(27), NONFATAL(28), NONFATAL(29),
    NONFATAL(30), NONFATAL(31), NONFATAL(32), NONFATAL(33), NONFATAL(34), NONFATAL(35),
    NONFATAL(36), NONFATAL(37),
    {0},
};
#undef NONFATAL
#undef BODY_ZONE

/* Copy a mapped member to give the registration its own inventory record. */
static const HfCopy boss_copy_fields[] = {
    {HF_ENTITY_ELEVATED_OVERSEER, HF_FIELD(Inventory, stims_from_supply)},
    {0},
};

 #include "native_props.h"
#include "native_circle_actors.h"

/* Keep the Harvester component list and a private copy of its complete unit.
 * Its shield anchor and physics must belong to the same skeleton. */
static const HfEntityPart shield_parts[] = {{"ShieldComponentData",UINT64_C(0x965EAE5A51ACDD4A)},{0}};
enum {
    SHIELD_NODE = 0x04, SHIELD_MODEL_SHAPE = 0x08, SHIELD_STARTER_CHARGE = 0x64,
    SHIELD_VISUAL = 0x78, SHIELD_FIRST_SOUND = 0x88, SHIELD_START_OFFLINE = 0xB0,
    SHIELD_RECHARGE_SOUND = 0xB4, SHIELD_HIT_EFFECT = 0xD8,
    SHIELD_CHARGE_EVENTS = 0xF0,
    SHIELD_SHAPE = 0x144, SHIELD_SPECIAL_MODE = 0x150,
};
static const HfSet shield_settings[] = {
    {HF_FIELD(Behavior, behavior_id), HF_U32(0)},
    {HF_FIELD(Shield, radius), HF_F32(5.85f)},
    {HF_FIELD(Shield, durability), HF_F32(PHASE_SHIELD/.85f)},
    {HF_FIELD(Shield, armor), HF_F32(0.0f)},
    {HF_FIELD(Shield, recharge_delay), HF_F32(3600.0f)},
    {HF_FIELD(Shield, broken_recharge_delay), HF_F32(3600.0f)},
    {HF_FIELD(Shield, recharge_rate), HF_F32(0.0f)},
    {HF_FIELD(Shield, blocks_grenades), HF_U8(1)},
    {HF_FIELD(Shield, blocks_enemies), HF_U8(0)},
    {0},
};
static const HfEntityDef phase_shield_definition = {
    .size=sizeof(HfEntityDef), .name="codex/ring_warden/entity/phase_shield",
    /* Use the full original Harvester unit, not the cloned carrier: the clone's
     * physics resource 822168AF8F04AAFD crashes the game at +0x7FE9C5 on the
     * phase transition (the same fault r8 removed). */
    .base=UINT64_C(0x965EAE5A51ACDD4A), .set=shield_settings, .parts=shield_parts,
    .title="Patchouli Barrier",
};

/* Both donors already own component 318. Its 64-byte movement record has
 * the ground-mode byte clear on Watchers, Gunships, and Pelicans. Taking the
 * Watcher record keeps the base's component list and network type. */
static const HfEntityPart boss_flight_parts[] = {
    {"#318", HF_ENTITY_WATCHER}, {0},
};

static const HfEntityDef boss_definition = {
    .size = sizeof(HfEntityDef),
    .name = "codex/ring_warden/entity",
    .base = HF_ENTITY_ELEVATED_OVERSEER,
    .unit = PATCHOULI_UNIT,
    .copy = boss_copy_fields,
    .set = boss_settings,
    .parts = boss_flight_parts,
    .title = "Patchouli Knowledge", .designation = "P-01",
};

static HfSet familiar_settings[sizeof boss_settings / sizeof boss_settings[0]];
static const HfEntityDef familiar_definition = {
    .size=sizeof(HfEntityDef), .name="codex/ring_warden/entity/koakuma", .base=HF_ENTITY_ELEVATED_OVERSEER,
    .unit=KOAKUMA_UNIT, .copy=boss_copy_fields, .set=familiar_settings, .parts=boss_flight_parts, .title="Koakuma",
};
static HfRef familiar_resource, familiar_unit_resource, familiar_exit_resource;
static volatile LONG familiar_entity, familiar_unit, familiar_heading, familiar_cast, familiar_moving;
static ULONGLONG familiar_next_spawn, familiar_next_attack, familiar_next_spell, familiar_cast_at;
static bool familiar_spawned;
static volatile LONG familiar_defeated;
static uint32_t familiar_stage;
static uint32_t familiar_circle;
static uint32_t familiar_corpse, familiar_corpse_unit;
static CompanionLife familiar_life;
static uint32_t familiar_death_generation;
static bool familiar_guard_removal(uint32_t entity,bool budget);
static bool familiar_corpse_matches(uint32_t entity);
static bool familiar_object_current(uint32_t unit,const void *object);
static bool familiar_bound(void);
static bool familiar_render_echo(void *world,ULONGLONG now);
#if !PATCHOULI_PLAYER
static void familiar_log_hit(uint32_t generation,uint32_t node,int32_t before);
#endif
static int32_t familiar_restore_health;
static ULONGLONG familiar_return_until;
static HfRef entrance_pillar_resource;
typedef struct { uint32_t entity, ring[2], pillar; ULONGLONG start; } EntranceEffect;
static EntranceEffect entrances[2];

typedef struct BossInstance {
    uint32_t entity;
    uint32_t network;
    uint32_t health_index;
    uint32_t target, motion_index;
    unsigned phase, shared_music_phase;
    volatile LONG64 phase_title;
    int32_t shield;
    ULONGLONG next_bolt, next_spell, next_wave, turn_locked_until, next_flinch, hover_started;
    ULONGLONG next_random_moon, next_tracked_moon, swap_target_at;
    unsigned waves_remaining, spell_sequence, bolts_fired, bolt_wave;
    ULONGLONG shield_recover_at, stone_due[ELEMENT_COUNT];
    uint32_t legs_ready_unit;
    ULONGLONG next_leg_check;
    unsigned stone_element;
    uint32_t blast_victims[8];
    unsigned blast_victim_count;
    float spell_aim[3], spell_position[3], stone_origin[3], spell_seal_center[3];
    float hover_anchor[3], hover_target[3], heading, hover_z, glide;
    float flight_position[3], flight_target_z;
    float move_goal[3];
    unsigned move_sequence;
    ULONGLONG next_reposition, blocked_until, chase_until;
    ULONGLONG motion_recover_until;
    EncounterMove motion_state;
#if !PATCHOULI_PLAYER
    bool move_logged;
#endif
    bool hover_initialized, has_target, facing_initialized, music_active;
    bool casting, preparing_bolt;
#if !PATCHOULI_PLAYER
    bool motion_logged, stock_pellet_logged;
    unsigned logged_bolt_patterns;
#endif
#if !PATCHOULI_PLAYER
    unsigned logged_hit_bands;
    bool leg_actors_logged;
#endif
} BossInstance;

typedef struct {
    uint32_t kind, element, dealer, attacker, s9, s13, s16, s17, s18;
    uint64_t creditor;
    uint8_t s14, s15, s19;
    float s10, hit_offset[3], direction[3];
} FinaleHit;

typedef struct {
    float point[3];
    uint32_t warning,serial;
    ULONGLONG due;
    void *object,*world; /* equality tokens only; resolve live objects before use */
} FinaleBomb;

typedef struct {
    ULONGLONG start, descend_until, next_ring, next_bomb, pulse_at, flash_at, blind_at, next_finish;
    float floor[3];
    float anchor[3];
    uint32_t epoch,entity,network,unit;
    void *world,*object;
#if PATCHOULI_PLAYER
    ULONGLONG landing_started,refresh_target;
#else
    ULONGLONG waiting_log,landing_started,refresh_target;
#endif
    bool waiting_target;
#if !PATCHOULI_PLAYER
    unsigned warnings,fired_points,skipped_points,impacts;
#endif
    FinaleHit hit;
    FinaleBomb barrage[FINALE_BOMB_LIMIT];
    uint32_t blind_entities[MAX_BOSS_PLAYERS];
    unsigned blind_count;
    unsigned rings, bombs;
    bool pulse_sent, flash_sent, blind_sent, finishing;
} LastSpell;

typedef struct {
    uint32_t stage,host_tick;
    float floor[3];
} FinaleSync;

static const HfApi *api;
static HfMod *owner;
static bool initialization_committed,runtime_core_ready,runtime_records_ready,runtime_projectiles_ready;
static bool runtime_game_seen,runtime_entities_seen,runtime_projectiles_seen,runtime_adapters_started;
#if PATCHOULI_PLAYER
static bool runtime_optional_checked;
static ULONGLONG runtime_retry_at;
#else
static bool runtime_optional_checked,runtime_startup_reported;
static ULONGLONG runtime_retry_at,runtime_wait_log_at;
#endif
static void poll_runtime_startup(ULONGLONG now);
static void verify_core_projectiles(HfMod *,HfEvent,void *);
static bool encounter_can_begin(void)
{return initialization_committed && runtime_core_ready && runtime_records_ready && runtime_projectiles_ready;}
static HfRef boss_resource,boss_exit_resource;
static uint32_t group_key;
static BossInstance boss = {.entity = INVALID_ENTITY, .health_index = UINT32_MAX};
static LastSpell last_spell;
static unsigned last_finale_shared_stage;
static bool encounter_over;
static volatile LONG pending_boss_death;
static uint32_t combat_epoch;
static uint32_t local_player_avatar;
static bool combat_authority_lost;
static bool combat_clock_valid;
static int32_t combat_clock_offset;
static uint32_t combat_host_tick(ULONGLONG now);
static int encounter_share_set(HfMod *,uint64_t,const void *,uint32_t);
static uint32_t encounter_share_get(HfMod *,uint64_t,void *,uint32_t);
static void assassination_force_complete(void);
static unsigned remote_finale_stage;
static uint32_t remote_finale_tick;
typedef struct {
    uint32_t entity;
    float foot[3];
} BossTarget;
static BossTarget targets[MAX_BOSS_PLAYERS];
static unsigned target_count;
static uint32_t observed_players[MAX_BOSS_PLAYERS];
static uint64_t observed_peers[MAX_BOSS_PLAYERS];
static ULONGLONG status_due[MAX_BOSS_PLAYERS][ELEMENT_COUNT];
static ULONGLONG status_until[MAX_BOSS_PLAYERS][ELEMENT_COUNT], next_status_refresh;
static uint32_t status_targets[MAX_BOSS_PLAYERS];
static uint32_t flash_unit, corpse_entity, corpse_unit;
static ULONGLONG flash_started, corpse_recheck;
static void end_encounter(ULONGLONG now);
static bool boss_render_echo(void *world,ULONGLONG now);
static HfRef finale_flash_resource;
typedef struct {
    float points[MAX_BOSS_PLAYERS][3];
    uint32_t marks[MAX_BOSS_PLAYERS], sky_marks[MAX_BOSS_PLAYERS], serial, count;
    ULONGLONG due;
} MoonBatch;
static MoonBatch regular_moons[2], remote_moons[2];
static const uint64_t moon_share_keys[2] = {UINT64_C(0x70617463686d6f30),UINT64_C(0x70617463686d6f31)};
static uint32_t moon_serial;
static const uint64_t finale_share_key = UINT64_C(0x706174636873706c);
static HfFn_PickPatrolComposition original_pick_patrol;
static HfFn_SpawnSquad original_spawn_squad;
static HfFn_RealizePellet original_pellet;
static HfFn_ApplyDamage original_apply_damage;
static HfFn_RequestEntitySpawn request_entity_spawn;
static HfFn_RemoveEntity remove_entity;
static HfFn_AiEnemyBudgetDespawn original_budget_despawn;
static HfFn_RequestExplosion original_request_explosion;
static HfFn_FireProjectile fire_projectile,native_fire_projectile;
static void replicated_fire_projectile(void *,uint32_t,const float *,const float *,uint32_t,uint32_t,uint64_t);
static void clear_combat_transport(void);
static void replicate_shot_end(uint32_t ticket);
static HfFn_QueueDamage queue_damage;
static HfFn_QueueStatusRequest queue_status;
static HfFn_EntityDescriptor describe_entity;
static HfFn_VehicleSettings vehicle_settings;
static HfFn_UnitFromHandle unit_from_handle;
static HfFn_UnitNodeWorldPosition node_position;
static HfFn_SetVelocity set_velocity;
static HfFn_MoveObject original_move_object;
static HfFn_StartAbility original_start_ability;
static HfFn_UpdateUnit original_update_unit;
static HfFn_WorldUpdateAnimations original_world_animations;
static HfFn_WorldLinkUnit original_world_link;
static HfFn_UnitSetUnitVisibility set_visibility;
static HfFn_UnitResourceName unit_resource_name;
static HfFn_UnitNumSceneGraphItems node_count;
static HfFn_UnitSetLocalRotation set_local_rotation;
static HfFn_UnitSetLocalPosition set_local_position;
static HfFn_UnitTeleportLocalPosition teleport_root;
static HfFn_UnitSetLocalScale set_local_scale;
#if !PATCHOULI_PLAYER
static HfFn_UnitLocalPose get_local_pose;
#endif
static HfFn_UnitActorByName actor_by_name;
static HfFn_UnitHasNode unit_has_node;
static HfFn_UnitNode unit_node;
static HfFn_HealthZoneOfNode zone_of_node;
static HfFn_UnitWorldPose circle_world_pose;
static void (*enable_unit_actors)(const uint32_t *handles, uint32_t count, int enabled);
static HfFn_ShieldRecord shield_record;
static HfRef phase_shield_resource;
static int (*unit_physics_handles)(uint32_t unit, uint32_t mask, uint8_t *out);
static HfFn_UnitTeleportLocalPosition unit_teleport_local_position;

static HfFn_CanGetResource can_get_resource;
static HfFn_WorldSpawnUnit spawn_world_unit;
static HfFn_WorldDestroyUnit destroy_world_unit;
static HfFn_WorldQueueUnitsDestroy queue_world_unit_destroy;
static HfRef unit_resource;
static HfRef seal_resource, stone_resource, finale_beam_resource, finale_seal_resource, displayed_seal_resource, seal_material;
static HfRef bolt_flight_resource, spell_flight_resources[MOON + 1];
static HfRef bolt_cores[MOON + 2], bolt_mesh_resources[MOON + 4];
typedef struct {
    uint32_t unit, ticket, type, entity;
    unsigned variant;
} BoltVisual;
typedef struct {
    BoltVisual slot;
    float origin[3], ray[3];
    ULONGLONG fired;
} ElementShot;
static BoltVisual bolt_meshes[BOLT_MESH_LIMIT];
static unsigned bolt_mesh_count, bolt_mesh_available;
static HfProjectileSystem *bolt_mesh_pool;
static void *bolt_mesh_world;
static bool bolt_pool_verified;
#if !PATCHOULI_PLAYER
static bool bolt_mesh_logged, bolt_end_logged, bolt_slot_missed;
#endif
enum {
    PROJECTILE_SLOTS = 2048, PROJECTILE_COUNTER = 0x30, PROJECTILE_FLAGS = 0x203C,
    PROJECTILE_FLIGHT = 0x3040, PROJECTILE_FLIGHT_STRIDE = 0x70,
    PROJECTILE_SOURCE = 0x3B04C, PROJECTILE_SOURCE_STRIDE = 0x24, PROJECTILE_TYPE = 0xE5040,
    PROJECTILE_IN_FLIGHT = 2
};
static ElementShot element_shots[PROJECTILE_SLOTS];
static HfProjectileSystem *element_pool;
static HfRef shield_impact_resource;
static HfRef small_stone_resource, small_stone_entities[ELEMENT_COUNT], small_stone_visuals[ELEMENT_COUNT];
static bool is_small_stone_resource(HfRef resource)
{
    for (unsigned i=0;i<ELEMENT_COUNT;++i) if (resource && resource==small_stone_entities[i]) return true;
    return false;
}
static volatile LONG active_small_stones;
static struct {
    volatile LONG entity;
    uint32_t visual,unit,network,retiring_entity,retiring_unit,retiring_network;
    void *world,*retiring_world;
    unsigned element;
    bool hidden,death_notified,health_initialized,seen_alive;
    float origin[3];
    ULONGLONG next_attack, spawn_deadline, native_hit_at, visual_hit_at;
    _Alignas(16) uint8_t spawn_context[0x8A0];
} small_stones[SMALL_STONE_LIMIT];
static const char *const small_stone_names[] = {
    "codex/ring_warden/effect/small_stone_fire", "codex/ring_warden/effect/small_stone_water",
    "codex/ring_warden/effect/small_stone_wood", "codex/ring_warden/effect/small_stone_metal",
    "codex/ring_warden/effect/small_stone_earth",
};
static struct {
    uint32_t unit;
    ULONGLONG start;
    float direction[3];
} shield_flashes[SHIELD_FLASH_LIMIT];
static bool shield_impact_pending;
static float shield_impact_direction[3];
static ULONGLONG shield_next_flash;
#if !PATCHOULI_PLAYER
static bool shield_hit_logged;
static bool vehicle_hit_logged;
#endif
static float shield_center[3];
static HfRef stone_burst_resources[ELEMENT_COUNT];
static uint32_t last_circle, last_beam;
static struct {
    uint32_t unit;
    HfRef resource;
    ULONGLONG start;
    float radius;
    void *exit_world,*exit_object;
} stone_bursts[16];
static uint32_t laser_bolt, laser_damage;
static uint32_t impact_bolts[2], impact_blasts[2], impact_damages[2];
static bool impact_rounds_ready;
#include "meteor_warning.h"
static ULONGLONG next_impact_prepare;
static HfRef moon_ring_resource;
static struct { uint32_t unit; ULONGLONG start; float radius; } moon_rings[56];
static uint32_t hand_bolt, spell_bolts[MOON + 1], hand_damage, spell_damage[MOON + 1];
static uint32_t seal_unit;
static uint32_t shield_visual_unit;
static volatile LONG phase_shield_entity, shield_motion_point[3];
static uint32_t retired_shield_entity,retired_shield_unit,retired_shield_network;
static void *retired_shield_world,*phase_shield_world;
static uint32_t phase_shield_unit,phase_shield_network;
static uint32_t shield_map_slot = UINT32_MAX;
static ULONGLONG native_shield_deadline, native_shield_next_probe;
static bool shield_has_native_body, shield_native_spawn_attempted, shield_load_requested;
static float native_shield_health_seen = -1.0f;
static _Alignas(16) uint8_t shield_spawn_context[0x8A0];
static unsigned shield_phase;
static ULONGLONG shield_visual_retry;
static ULONGLONG seal_until;
static unsigned ready_rounds;
static ULONGLONG next_round_check;
static volatile LONG visual_unit, visual_cast, visual_hand_style;
static volatile LONG visual_heading;
static volatile LONG visual_hit;
static volatile LONG visual_moving;
static volatile LONG hover_motion_index, hover_altitude;
static volatile LONG flight_coordinates[3];
static volatile LONG hover_position_written, finale_lock;
static const uint64_t flight_share_key = UINT64_C(0x7061746368666c79);
static ULONGLONG next_flight_share;
#if !PATCHOULI_PLAYER
static ULONGLONG next_flight_measurement;
#endif
static uint32_t flight_sequence,remote_flight_sequence;
static bool remote_flight_received;
static volatile LONG remote_flight_active;
static volatile LONG remote_flight_z;
static volatile LONG pending_cue;
static volatile LONG pending_shot;
#if !PATCHOULI_PLAYER
static volatile LONG pose_logged;
static volatile LONG pose_probe_count;
static volatile LONG pose_cast_verified;
#endif
static wchar_t sound_folder[AUDIO_PATH_CAP];
#if !PATCHOULI_PLAYER
static unsigned reported_cues;
#endif
#include "finale_blind_visual.h"
static void clear_finale_blind(void);
static void republish_finale_blind(void);
static float health_poll;
static bool mission_spawn_used;
static uint32_t monolith_entity = INVALID_ENTITY;
static bool monolith_anchor_ready;
static float monolith_anchor[3];
static _Alignas(16) uint8_t boss_spawn_context[0x8A0];
static unsigned stone_cap = ELEMENT_COUNT;
static bool extended_party, party_checked;
static bool extended_roster_valid;
static unsigned extended_roster_count;
static ULONGLONG next_roster_poll;
static uint64_t session_peers[MAX_BOSS_PLAYERS];
static uint32_t world_avatars[MAX_BOSS_PLAYERS];
static ULONGLONG next_avatar_poll;
static uint32_t finale_blast, finale_blast_damage;
static bool finale_blast_ready, finale_package_resident;
static ULONGLONG next_finale_prepare;
#if !PATCHOULI_PLAYER
static bool combat_records_logged;
static bool hit_receiver_logged;
static ULONGLONG next_pose_probe;
#endif
static ULONGLONG next_patrol_attempt;
static float local_animation[LOCAL_CLIPS][LOCAL_SAMPLES][POSE_JOINT_COUNT][9];
static const uint8_t animation_data[] = {
#embed "patchouli_pose.bin"
};
_Static_assert(sizeof animation_data == 16 + sizeof local_animation, "Invalid Patchouli animation size");
static uint32_t hand_nodes[HAND_NODES];
static float hand_animation[HAND_CLIPS][LOCAL_SAMPLES][HAND_NODES][12];
static const uint8_t hand_data[] = {
#embed "patchouli_hands.bin"
};
_Static_assert(sizeof hand_data == 16 + sizeof hand_nodes + sizeof hand_animation, "Invalid Patchouli hand animation size");
#define KOAKUMA_JOINT_COUNT (POSE_JOINT_COUNT + 22u)
static uint32_t koakuma_nodes[KOAKUMA_JOINT_COUNT];
static float koakuma_animation[3][LOCAL_SAMPLES][KOAKUMA_JOINT_COUNT][12];
static const uint8_t koakuma_data[] = {
#embed "koakuma_pose.bin"
};
_Static_assert(sizeof koakuma_data == 16u + sizeof koakuma_nodes + sizeof koakuma_animation,
               "Invalid Koakuma animation size");
static void remove_phase_shield(void);
static void clear_small_stones(bool despawn);
static void update_bolt_meshes(bool clear);
static bool bolt_mesh_position(const HfProjectileSystem *pool,uint32_t counter,const BoltVisual *bolt,float point[3]);
static void clear_regular_moons(bool broadcast);
static void clear_arsenal(void);
static void update_moon_rings(ULONGLONG now,bool clear);
static void reset_combat_session(void);
static void clear_familiar(bool despawn);
static void familiar_defeat(ULONGLONG now);
static bool read_familiar_health(int32_t *health, int32_t *maximum, uint32_t *life);
static void observe_familiar_health(void);
static void tag_element_hit(const HfDamageEvent *hit, ULONGLONG now);
static bool native_index(const void *header,uint32_t key,uint32_t *index);
static bool host_simulates_boss(void);
static bool host_mission(void);
static bool visual_world_active(const void *world);
static void reset_encounter_sky(void);
#if !PATCHOULI_PLAYER
static unsigned sky_owned_fields(void);
#endif
#if PATCHOULI_NATIVE_MISSION
static bool native_assassination_active(void);
#endif
static bool living_avatar(uint32_t avatar);
static bool configure_private_shield(HfShield *shield,float capacity,uint32_t carrier_node);
static void reset_encounter_cues(void);
#ifdef PATCHOULI_MISSION_TEST
static void reset_assassination(void);
static void assassination_confirm_death(uint32_t victim);
static void assassination_landed(uint32_t entity);
#endif
static uintptr_t reviewed_engine_entry(uintptr_t rva, const char *code);
static void remove_seal(void);
static void clear_finale_visuals(void);
static void tick_entrances(ULONGLONG now, bool clear);

static void update_stone_bursts(ULONGLONG now, bool clear);
static void damage_players_near(const float center[3], float radius, int32_t low, int32_t high, bool stone);

static void load_local_animation(void)
{
    memcpy(local_animation, animation_data + 16, sizeof local_animation);
    memcpy(hand_nodes, hand_data + 16, sizeof hand_nodes);
    memcpy(hand_animation, hand_data + 16 + sizeof hand_nodes, sizeof hand_animation);
    memcpy(koakuma_nodes, koakuma_data + 16, sizeof koakuma_nodes);
    memcpy(koakuma_animation, koakuma_data + 16 + sizeof koakuma_nodes, sizeof koakuma_animation);
    PW_LOG(api, owner, "Animation libraries ready: Patchouli body and hands, Koakuma hover and cast");
}

static bool read_value(const void *base, size_t offset, void *value, size_t size)
{
    return base && api->read((uintptr_t)base + offset, value, size) == 0;
}
#include "encounter_shared.h"
static bool record_write_verified(uintptr_t at,const void *value,size_t size);
#include "collision_probe_records.h"
static void clear_motion_navigation(void);
#include "terrain_queries.h"
#include "motion_navigation.h"
#include "familiar_flight.h"
#include "runtime_metrics.h"

static bool writable_record(const void *record,size_t bytes)
{
    uintptr_t at=(uintptr_t)record;
    if (!at || bytes>UINTPTR_MAX-at) return false;
    const uintptr_t end=at+bytes;
    while (at<end) {
        MEMORY_BASIC_INFORMATION region;
        if (!VirtualQuery((void *)at,&region,sizeof region) || region.State!=MEM_COMMIT ||
            (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)) ||
            !(region.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        const uintptr_t next=(uintptr_t)region.BaseAddress+region.RegionSize;
        if (next<=at) return false;
        at=next;
    }
    return true;
}

#include "native_alert_hud.h"

static uintptr_t installed_direct_hooks[64];
static unsigned installed_direct_hook_count;
static int tracked_hook(HfMod *mod,uintptr_t target,void *detour,void **original)
{
    if (installed_direct_hook_count>=64 || !target || !api->hook) return 1;
    const int result=api->hook(mod,target,detour,original);
    if (!result) installed_direct_hooks[installed_direct_hook_count++]=target;
    return result;
}
static bool reviewed_hook(uintptr_t rva,const char *signature,void *detour,void **original)
{
    size_t size=0;const uintptr_t game=api->module_base("game.dll",&size);
    return game && rva<size && size-rva>=32 && api->code_matches(game+rva,signature) &&
        !tracked_hook(owner,game+rva,detour,original);
}
static void rollback_core_hooks(void)
{
    runtime_core_ready=false;
    if (!api || !api->function || !api->unhook) return;
    const char *names[]={"PickPatrolComposition","SpawnSquad","RemoveEntity","RealizePellet","ApplyDamage",
        "RequestExplosion","StartAbility","MoveObject","UpdateUnit","WorldLinkUnit",
#if !PATCHOULI_PLAYER
        "InitHitInfo",
#endif
#if PATCHOULI_NATIVE_MISSION && PATCHOULI_DIAGNOSTICS
        "SendMissionEndTelemetry",
#endif
        "SpawnEntity","UpdateMissionCardDuration"};
    unsigned removed=0;
    for (unsigned i=0;i<sizeof names/sizeof names[0];++i) {
        const uintptr_t address=api->function(owner,names[i]);
        if (address && !api->unhook(owner,address)) ++removed;
    }
    while (installed_direct_hook_count) {
        const uintptr_t address=installed_direct_hooks[--installed_direct_hook_count];
        if (!api->unhook(owner,address)) ++removed;
    }
    PW_LOG(api, owner,"[INIT] declined runtime; removed %u available core hooks, queued callbacks remain disabled",removed);
}

static int level_from(const void *object, size_t offset)
{
    void *level = NULL;
    uint8_t value = 0;
    if (!read_value(object, offset, &level, sizeof level) ||
        !read_value(level, 0xF9, &value, sizeof value)) return 0;
    return value;
}

static int mission_level(void)
{
    const int level = level_from(hf_global_HiveMindManager(owner), offsetof(HfHiveMindManager, level));
    return level ? level : level_from(hf_global_Game(owner), offsetof(HfGame, level));
}

static bool matches_boss(uint32_t entity)
{
    uint64_t resource = 0;
    return describe_entity && entity != INVALID_ENTITY &&
           read_value(describe_entity(entity), 0, &resource, sizeof resource) && resource == boss_resource;
}

static bool is_boss_patrol(const void *composition)
{
    const void *row = NULL;
    uint32_t group = 0;
    return read_value(composition, PLAN_SOURCE_ROW_OFFSET, &row, sizeof row) &&
           read_value(row, 0, &group, sizeof group) && group == group_key;
}

_Static_assert(offsetof(HfHealth, zone_0_main_health_capped) + 4u == HEALTH_RECEIVER_FIRST, "Health zone layout");
_Static_assert(offsetof(HfHealth, zone_1_main_health_capped) - offsetof(HfHealth, zone_0_main_health_capped) ==
               HEALTH_ZONE_STRIDE, "Health zone stride");

#define HEALTH_ZONE_FIRST 0x208u
#define HEALTH_ZONE_ARMOR_OFFSET 0xD8u

#include "combat_records.h"

typedef struct PatrolPlan {
    void *boss_entry;
    void *ordinary_entry;
    uint32_t count;
} PatrolPlan;

static PatrolPlan find_patrols(void *director)
{
    PatrolPlan plan = {0};
    uint32_t count = 0;
    if (!read_value(director, PATROL_COUNT_OFFSET, &count, sizeof count) || count > PATROL_MAX_ENTRIES) return plan;
    plan.count = count;
    for (uint32_t i = 0; i < count; ++i) {
        void *entry = (uint8_t *)director + PATROL_PLAN_OFFSET + i * PATROL_ENTRY_SIZE;
        if (is_boss_patrol(entry)) {
            plan.boss_entry = entry;
        } else if (!plan.ordinary_entry) {
            plan.ordinary_entry = entry;
        }
    }
    return plan;
}

static bool boss_level(int level)
{
    return level >= BOSS_MIN_LEVEL && level <= BOSS_MAX_LEVEL;
}

static bool can_spawn_boss(int level, ULONGLONG now)
{
    return boss_level(level) && !mission_spawn_used && boss.entity == INVALID_ENTITY && now >= next_patrol_attempt;
}

static void *pick_patrol(void *director, uint32_t rdx, void *r8, uint32_t r9)
{
    void *chosen = original_pick_patrol(director, rdx, r8, r9);
    if (initialization_committed && runtime_core_ready && chosen && is_boss_patrol(chosen)) return find_patrols(director).ordinary_entry;
    return chosen;
}

static void *spawn_squad(void *director, void *composition, const float *position, uint32_t r9, uint32_t flags,
                         uint64_t s6, uint64_t s7, uint64_t s8, float s9, uint32_t s10)
{
    if (initialization_committed && runtime_core_ready && is_boss_patrol(composition)) return NULL;
    return original_spawn_squad(director, composition, position, r9, flags, s6, s7, s8, s9, s10);
}

static void set_encounter_music(bool active, unsigned phase)
{
    if (boss.music_active != active) {
        boss.music_active = active;
        if (!active) music_stream_stop();
        else if (!music_stream_start(BGM_OPENING, BGM_FINAL, phase >= 4))
            PW_LOG(api, owner, "Boss BGM could not start audio worker");
    }
    if (active && phase >= 4) music_stream_enter_final();
}

static void update_music(void)
{
#if PATCHOULI_PLAYER
    /* Reap the worker and start any pending track without polling diagnostic events. */
    music_stream_events(NULL);
#else
    unsigned error = 0;
    const unsigned events = music_stream_events(&error);
    if (events & MUSIC_MISSING_OPENING) PW_LOG(api, owner, "Boss BGM missing or invalid: audio/patchouli-bgm-locked-girl.wav");
    if (events & MUSIC_MISSING_FINAL) PW_LOG(api, owner, "Boss BGM missing or invalid: audio/patchouli-bgm.wav");
    if (events & MUSIC_PLAYING_OPENING) PW_LOG(api, owner, "Boss BGM playback advancing: Locked Girl");
    if (events & MUSIC_PLAYING_FINAL) PW_LOG(api, owner, "Boss BGM playback advancing: Voile, the Magic Library");
    if (events & MUSIC_DEVICE_ERROR) PW_LOG(api, owner, "Boss BGM playback failed, waveOut status %u", error);
#endif
}

enum { NO_CUE, PHASE_CUE, EXIT_CUE };

static bool play_cue_file(const wchar_t *folder, const wchar_t *file, const wchar_t *alias)
{
    wchar_t path[AUDIO_PATH_CAP], mci_path[AUDIO_PATH_CAP], command[AUDIO_PATH_CAP + 80];
    if (!folder[0] || swprintf(path, AUDIO_PATH_CAP, L"%ls\\%ls.wav", folder, file) < 0) return false;
    const DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    swprintf(command, sizeof command / sizeof command[0], L"close %ls", alias);
    mciSendStringW(command, NULL, 0, NULL);
    if (!audio_mci_path(path,mci_path,AUDIO_PATH_CAP)) {
        PW_LOG(api, owner,"[AUDIO] cue path exceeds waveaudio limit and has no short filename");return false;
    }
    swprintf(command, sizeof command / sizeof command[0], L"open \"%ls\" type waveaudio alias %ls", mci_path, alias);
    if (mciSendStringW(command, NULL, 0, NULL)) return false;
    swprintf(command, sizeof command / sizeof command[0], L"play %ls from 0", alias);
    return mciSendStringW(command, NULL, 0, NULL) == 0;
}

static void update_cue(void)
{
    const LONG cue = InterlockedExchange(&pending_cue, NO_CUE);
    const LONG shot = InterlockedExchange(&pending_shot, 0);
    if (cue != NO_CUE) {
        const wchar_t *name = cue == PHASE_CUE ? L"phase" : L"exit";
        mciSendStringW(L"close patchouli_shot", NULL, 0, NULL);
        const bool local = play_cue_file(CUE_FOLDER, name, L"patchouli_sfx");
#if PATCHOULI_PLAYER
        if (!local) (void)play_cue_file(sound_folder, cue == PHASE_CUE ? L"cast" : L"exit", L"patchouli_sfx");
#else
        const bool sound = local || play_cue_file(sound_folder, cue == PHASE_CUE ? L"cast" : L"exit", L"patchouli_sfx");
#endif
        if (cue == EXIT_CUE) play_cue_file(VOICE_FOLDER, L"exit", L"patchouli_voice");
#if !PATCHOULI_PLAYER
        const unsigned bit = 1u << cue;
        if (!(reported_cues & bit)) {
            reported_cues |= bit;
            PW_LOG(api, owner, "Boss %ls audio: %s", name, local ? "New Classic" : sound ? "fallback" : "unavailable");
        }
#endif
    } else if (shot) {
        static const wchar_t *const files[] = {L"", L"bolt_flower", L"bolt_cross", L"bolt_levels", L"spell"};
#if PATCHOULI_PLAYER
        (void)play_cue_file(CUE_FOLDER, files[shot], L"patchouli_shot");
#else
        const bool sound = play_cue_file(CUE_FOLDER, files[shot], L"patchouli_shot");
#endif
#if !PATCHOULI_PLAYER
        const unsigned bit = 1u << (shot + 4);
        if (!(reported_cues & bit)) {
            reported_cues |= bit;
            PW_LOG(api, owner, "Boss attack audio %ls: %s", files[shot], sound ? "New Classic" : "unavailable");
        }
#endif
    }
}

static void signal_hit(ULONGLONG now)
{
    if (now < boss.next_flinch) return;
    boss.next_flinch = now + 320u;
    InterlockedExchange(&visual_hit, (LONG)(uint32_t)now);
}

static void release_boss_pose(void)
{
    InterlockedExchange(&visual_unit, 0);
    InterlockedExchange(&hover_motion_index, 0);
    InterlockedExchange(&finale_lock, 0);
    InterlockedExchange(&visual_cast, 0);
    InterlockedExchange(&visual_moving, 0);
}

static void clear_boss(void)
{
    pw_reset_alert();
    reset_encounter_sky();
    encounter_over=true;
#if !PATCHOULI_PLAYER
    metric_end_report=GetTickCount64()+1200u;
#endif
    boss.casting=boss.preparing_bolt=false;boss.waves_remaining=0;
    clear_terrain_queries();
    familiar_return_until=0;
    clear_combat_transport();
    reset_combat_session();
    InterlockedExchange(&pending_boss_death,0);
    clear_familiar(host_mission());
    reset_encounter_cues();
    release_boss_pose();
    if (boss.entity != INVALID_ENTITY) PW_LOG(api, owner, "Boss encounter ended, entity %08x", boss.entity);
    if (last_spell.start && api->share_set) encounter_share_set(owner, finale_share_key, NULL, 0);
    if (api->share_set && host_mission()) encounter_share_set(owner, engagement_share_key, NULL, 0);
    remote_finale_stage=remote_finale_tick=0;
    clear_finale_visuals();
    clear_regular_moons(true);
    clear_arsenal();
    update_moon_rings(0,true);
    update_bolt_meshes(true);
    target_count = 0;
    memset(status_targets,0,sizeof status_targets);
    memset(status_due,0,sizeof status_due);
    memset(status_until,0,sizeof status_until);
    element_pool = NULL;
    clear_finale_blind();
    remove_seal();
    update_stone_bursts(0, true);
    bolt_mesh_world = NULL;
    bolt_mesh_available = 0;
#if !PATCHOULI_PLAYER
    bolt_mesh_logged = bolt_end_logged = bolt_slot_missed = false;
    vehicle_hit_logged = false;
#endif
    clear_small_stones(boss.entity != INVALID_ENTITY && remove_entity && host_simulates_boss());
    clear_meteor_warnings();
    remove_phase_shield();
    shield_phase = 0;
    shield_load_requested = false;
    InterlockedExchange(&visual_hit, 0);
    InterlockedExchange(&pending_shot, 0);
    InterlockedExchange(&hover_position_written, 0);
    InterlockedExchange(&remote_flight_active, 0);
    if (host_mission() && api->share_set) encounter_share_set(owner,flight_share_key,NULL,0);
    next_flight_share = 0;
    PW_DEV(next_flight_measurement = 0);
    flight_sequence=remote_flight_sequence=0;remote_flight_received=false;
#if !PATCHOULI_PLAYER
    InterlockedExchange(&pose_logged, 0);
    InterlockedExchange(&pose_probe_count, 0);
    InterlockedExchange(&pose_cast_verified, 0);
#endif
    boss = (BossInstance){.entity = INVALID_ENTITY, .health_index = UINT32_MAX};
    combat_authority_lost=false;
    last_spell = (LastSpell){0};
    last_finale_shared_stage=0;
    music_stream_stop();
}

static bool health_descriptor(const void *descriptors, uint32_t index)
{
    void *descriptor = NULL;
    uint64_t resource = 0;
    uint32_t entity = INVALID_ENTITY;
    return read_value(descriptors, sizeof descriptor * index, &descriptor, sizeof descriptor) &&
           read_value(descriptor, 0, &resource, sizeof resource) && resource == boss_resource &&
           read_value(descriptor, 8, &entity, sizeof entity) && entity == boss.entity;
}

static bool boss_health_addresses(uintptr_t *health, uintptr_t *maximum, uintptr_t *life)
{
    const HfHealthManager *manager = hf_global_HealthManager(owner);
    uint32_t count = 0;
    void *descriptors = NULL, *records = NULL, *ext = NULL;
    if (!read_value(manager, offsetof(HfHealthManager, count), &count, sizeof count) || count > 65536 ||
        !read_value(manager, offsetof(HfHealthManager, descriptors), &descriptors, sizeof descriptors) ||
        !read_value(manager, offsetof(HfHealthManager, records), &records, sizeof records) ||
        !read_value(manager, offsetof(HfHealthManager, ext), &ext, sizeof ext) || !descriptors || !records || !ext) {
        return false;
    }
    uint32_t index = boss.health_index;
    if (index >= count || !health_descriptor(descriptors, index)) {
        for (index = 0; index < count; ++index) {
            if (health_descriptor(descriptors, index)) break;
        }
        if (index == count) return false;
        boss.health_index = index;
    }
    *health = (uintptr_t)records + (size_t)index * 0x1B8 + 0x14;
    *life = (uintptr_t)records + (size_t)index * 0x1B8 + 0x19C;
    *maximum = (uintptr_t)ext + (size_t)index * 0x1C + 0x14;
    return true;
}

static bool read_boss_health(int32_t *health, int32_t *maximum, uint32_t *life)
{
    uintptr_t hp, max, state;
    return boss_health_addresses(&hp, &max, &state) &&
           read_value((void *)hp, 0, health, sizeof *health) &&
           read_value((void *)max, 0, maximum, sizeof *maximum) &&
           read_value((void *)state, 0, life, sizeof *life);
}

static bool familiar_health_addresses(uintptr_t *health, uintptr_t *maximum, uintptr_t *life)
{
    const uint32_t entity = (uint32_t)InterlockedCompareExchange(&familiar_entity,0,0);
    const HfHealthManager *manager = hf_global_HealthManager(owner);
    uint32_t count, index;
    const void *records, *ext, *descriptors=NULL, *descriptor=NULL;
    uint32_t stored=0,unit=0,network=0;HfRef resource=0;
    if (!(entity && entity==familiar_life.entity && familiar_life.epoch==combat_epoch &&
        familiar_life.boss_id==boss.entity && manager && native_index((const uint8_t *)manager+0x1030u,entity,&index) &&
        read_value(manager,offsetof(HfHealthManager,count),&count,sizeof count) && index < count &&
        read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) &&
        read_value(manager,offsetof(HfHealthManager,ext),&ext,sizeof ext) && records && ext &&
        read_value(manager,offsetof(HfHealthManager,descriptors),&descriptors,sizeof descriptors) &&
        read_value(descriptors,index*sizeof descriptor,&descriptor,sizeof descriptor) &&
        read_value(descriptor,0,&resource,sizeof resource) && resource==familiar_resource &&
        read_value(descriptor,8,&stored,sizeof stored) && stored==entity &&
        read_value(descriptor,12,&unit,4) && unit && unit==familiar_life.unit &&
        read_value(descriptor,16,&network,4) && network==familiar_life.network &&
        familiar_bound())) return false;
    *health=(uintptr_t)records+(size_t)index*0x1b8u+0x14u;
    *life=(uintptr_t)records+(size_t)index*0x1b8u+0x19cu;
    *maximum=(uintptr_t)ext+(size_t)index*0x1cu+0x14u;
    return true;
}

static bool read_familiar_health(int32_t *health, int32_t *maximum, uint32_t *life)
{
    uintptr_t hp,max,state;
    return familiar_health_addresses(&hp,&max,&state) && !api->read(hp,health,sizeof *health) &&
        !api->read(max,maximum,sizeof *maximum) && !api->read(state,life,sizeof *life);
}

#include "health_snapshot.h"
#if !PATCHOULI_PLAYER
#include "encounter_damage_log.h"
#endif
static void observe_familiar_health(void)
{
    const uint32_t entity=(uint32_t)InterlockedCompareExchange(&familiar_entity,0,0);
    int32_t health,maximum;uint32_t life;
    if (!entity || entity!=familiar_life.entity || familiar_defeated || !host_simulates_boss() ||
        api->is_authority(owner,entity)!=1 || !read_familiar_health(&health,&maximum,&life) ||
        maximum!=FAMILIAR_HEALTH || (familiar_restore_health>0 && life<2 && health>0)) return;
#if !PATCHOULI_PLAYER
    watch_health(OBS_FAMILIAR,entity,health,life,0,0);
#endif
    /* One contradictory sample is not conclusive. Recheck on a later
     * update, or accept the matching native kill notification below. */
    if (life>16) return;
    if ((life>=2)!=(health<=0) && !familiar_life.native_kill) {
        const ULONGLONG now=GetTickCount64();
        if (!familiar_life.suspect_death) {familiar_life.suspect_death=now;return;}
        if (now-familiar_life.suspect_death<32) return;
    } else familiar_life.suspect_death=0;
    companion_observe(&familiar_life,health,maximum,life);
    if (familiar_life.death_confirmed) familiar_death_generation=familiar_life.generation;
}

static bool meteor_interlude(void)
{
    return boss.phase == 3 && !familiar_defeated;
}

static bool host_mission(void)
{
    const HfGameMode *mode = hf_global_GameMode(owner);
    void *mission = NULL;
    uint32_t flags = 0;
    return read_value(mode, offsetof(HfGameMode, mission), &mission, sizeof mission) &&
           read_value(mission, 0x14, &flags, sizeof flags) && (flags & 1u) != 0;
}

static bool host_simulates_boss(void)
{
    return !combat_authority_lost && api->is_authority(owner, boss.entity) == 1 && host_mission();
}

static void remove_entity_unless_boss(void *world, uint32_t entity)
{
    if (!initialization_committed || !runtime_core_ready) {remove_entity(world,entity);return;}
    if (entity && entity==(uint32_t)familiar_entity && familiar_guard_removal(entity,false)) return;
    if (guard_prop_removal(entity,false)) return;
    if (entity == boss.entity && entity != INVALID_ENTITY &&
        api->game_state(owner) == HF_STATE_MISSION && !last_spell.finishing &&
        host_simulates_boss() && matches_boss(entity)) return;
    remove_entity(world, entity);
}

static void budget_despawn(void *budget, uint32_t entry)
{
    uint32_t count, entity;
    if (initialization_committed && runtime_core_ready && host_mission() &&
        read_value(budget,0x1664,&count,4) && count<=4096u && entry<count &&
        read_value(budget,0x1690+16u*entry,&entity,4)) {
        if (boss.entity!=INVALID_ENTITY && entity==boss.entity && matches_boss(entity)) return;
        if (entity && entity==(uint32_t)familiar_entity && familiar_guard_removal(entity,true)) return;
        if (guard_prop_removal(entity,true)) return;
    }
    original_budget_despawn(budget, entry);
}

#include "encounter_cues.h"

static uint32_t entity_unit(uint32_t entity)
{
    uint32_t unit = 0, stored = 0;
    if (entity == 0 || entity == INVALID_ENTITY || !describe_entity || !unit_from_handle) return 0;
    const void *descriptor = describe_entity(entity);
    if (!read_value(descriptor, 8, &stored, sizeof stored) || stored != entity ||
        !read_value(descriptor, 12, &unit, sizeof unit) || !unit || !unit_from_handle(unit)) return 0;
    return unit;
}

#include "entity_identity.h"
#include "rear_circle.h"


static void release_corpse_hit_actors(uint32_t unit)
{
    if (!unit || !unit_from_handle || !unit_from_handle(unit) || !unit_resource_name ||
        !unit_physics_handles || !enable_unit_actors) return;
    const HfRef resource=unit_resource_name(unit);
    if (!resource || (resource!=unit_resource && resource!=familiar_unit_resource)) return;
    rear_circle_visibility(unit,false);
    _Alignas(16) uint8_t info[0x60]={0};
    if (unit_physics_handles(unit,5,info)<=0) return;
    const uint32_t *handles;
    uint32_t count,ids[64];
    memcpy(&handles,info,sizeof handles);
    memcpy(&count,info+0x38,sizeof count);
    if (count && count<=sizeof ids/sizeof ids[0] && read_value(handles,0,ids,count*sizeof ids[0]))
        enable_unit_actors(ids,count,0);
}

static bool entity_position(uint32_t entity, float position[3])
{
    const uint32_t unit = entity_unit(entity);
    if (!unit || !node_position || !read_value(node_position(unit, 0), 0, position, 3 * sizeof(float))) return false;
    for (unsigned i = 0; i < 3; ++i) {
        if (!isfinite(position[i]) || fabsf(position[i]) > 100000.0f) return false;
    }
    return true;
}

static uint32_t player_network(const HfPlayerManager *manager, uint32_t slot)
{
    uint32_t state, network;
    if (!read_value(manager, 0x2E0u + 0x38u * slot, &state, sizeof state) || state != 3 ||
        !read_value(manager, 0x3A8u + 0x20u * slot, &network, sizeof network) ||
        !network || network >= INVALID_NETWORK) return INVALID_NETWORK;
    return network;
}

static uint32_t player_count(const HfPlayerManager *manager)
{
    uint32_t count;
    if (!read_value(manager, offsetof(HfPlayerManager, count), &count, sizeof count)) return 0;
    return count < 4 ? count : 4;
}

static bool roster_has_peer(const uint64_t peers[MAX_BOSS_PLAYERS], unsigned count, uint64_t peer)
{
    for (unsigned i = 0; i < count; ++i)
        if (peers[i] == peer) return true;
    return false;
}

static void poll_extended_roster(void)
{
    const ULONGLONG now = GetTickCount64();
    if (now < next_roster_poll) return;
    next_roster_poll = now + 500u;
    /* 8PM can keep PlayerManager at four slots with five or more connected.
       Reuse the transport/session layout checked by HellForge's netreap.c. */
    typedef uint8_t (*SessionMember)(void *, uint64_t);
    const uintptr_t member = reviewed_engine_entry(0x292C60u, "44 8B 89 38 01 00 00 45 33 C0");
    const uintptr_t exe = member ? member - 0x292C60u : 0;
    const void *manager, *transport, *session, *vtable, *connections;
    uintptr_t session_member;
    uint64_t local_peer;
    uint32_t count;
    if (!exe || !read_value((const void *)exe, 0x1A10278u, &manager, sizeof manager) ||
        !read_value(manager, 0x98, &transport, sizeof transport) ||
        !read_value(manager, 0xA8, &session, sizeof session) ||
        !read_value(transport, 0, &vtable, sizeof vtable) || (uintptr_t)vtable != exe + 0x1676270u ||
        !read_value(session, 0, &vtable, sizeof vtable) || (uintptr_t)vtable != exe + 0x1675B70u ||
        !read_value(vtable, 0x80, &session_member, sizeof session_member) || session_member != member ||
        !read_value(hf_global_LocalUser(owner), offsetof(HfLocalUser, peer), &local_peer, sizeof local_peer) ||
        !local_peer || !read_value(transport, 0xA0, &count, sizeof count) || count > 64u ||
        !read_value(transport, 0xA8, &connections, sizeof connections)) return;
    uint64_t peers[MAX_BOSS_PLAYERS] = {local_peer};
    unsigned listed = 1;
    for (uint32_t i = 0; i < count && listed < MAX_BOSS_PLAYERS; ++i) {
        const void *connection;
        uint64_t peer;
        if (!read_value(connections, i * sizeof connection, &connection, sizeof connection) ||
            !read_value(connection, 0x10, &peer, sizeof peer)) return;
        if (peer && !roster_has_peer(peers, listed, peer) && ((SessionMember)member)((void *)session, peer))
            peers[listed++] = peer;
    }
    memcpy(session_peers, peers, sizeof session_peers);
    extended_roster_count = listed;
    extended_roster_valid = true;
}

static unsigned poll_world_avatars(void)
{
    const ULONGLONG now = GetTickCount64();
    if (now >= next_avatar_poll) {
        next_avatar_poll = now + 500u;
        const HfHealthManager *manager = hf_global_HealthManager(owner);
        const void *descriptors;
        uint32_t count;
        if (read_value(manager, offsetof(HfHealthManager, count), &count, sizeof count) && count <= 65536 &&
            read_value(manager, offsetof(HfHealthManager, descriptors), &descriptors, sizeof descriptors)) {
            unsigned found = 0;
            memset(world_avatars, 0, sizeof world_avatars);
            for (uint32_t i = 0; i < count && found < MAX_BOSS_PLAYERS; ++i) {
                const void *entry;
                uint64_t resource;
                uint32_t entity;
                if (read_value(descriptors, i * sizeof entry, &entry, sizeof entry) &&
                    read_value(entry, 0, &resource, sizeof resource) && resource == HELLDIVER_AVATAR &&
                    read_value(entry, 8, &entity, sizeof entity) && living_avatar(entity))
                    world_avatars[found++] = entity;
            }
        }
    }
    unsigned count = 0;
    while (count < MAX_BOSS_PLAYERS && world_avatars[count]) ++count;
    return count;
}

static void tune_party(int32_t *health, int32_t *maximum)
{
    if (!party_checked) {
        HfModInfo info = {.size = sizeof info};
        for (uint32_t i = 0; api->mods && api->mods(owner, i, &info) == 1; ++i) {
            if (info.loaded && info.id && strcmp(info.id, "aht.eight-player-expansion") == 0) {
                extended_party = true;
                break;
            }
        }
        party_checked = true;
    }
    uint32_t count = 0;
    read_value(hf_global_PlayerManager(owner), offsetof(HfPlayerManager, count), &count, sizeof count);
    if (extended_party) {
        poll_extended_roster();
        if (extended_roster_valid) count = extended_roster_count;
        else {
            const unsigned observed = poll_world_avatars();
            if (observed > count) count = observed;
        }
    }
    if (count == 0 || count > MAX_BOSS_PLAYERS || *health <= 0 || *maximum <= 0) return;
    const PartyTuning party = party_tuning(count, extended_party);
    stone_cap = party.stones;
    if (*maximum == party.health) return;
    uintptr_t hp, max, life;
    if (!boss_health_addresses(&hp, &max, &life)) return;
    const int32_t scaled = rescaled_health(*health, *maximum, party.health);
    if (api->write(max, &party.health, sizeof party.health) != 0) return;
    if (api->write(hp, &scaled, sizeof scaled) != 0) {
        api->write(max, maximum, sizeof *maximum);
        return;
    }
    *health = scaled;
    *maximum = party.health;
    PW_LOG(api, owner, "Boss party: %u players, 8PM %u, HP %d/%d, small stone cap %u",
             count, extended_party, scaled, party.health, party.stones);
}

static bool living_avatar(uint32_t avatar)
{
    const HfHealthManager *manager = hf_global_HealthManager(owner);
    const void *records;
    uint32_t index,count,life;
    int32_t hp;
    return manager && native_index((const uint8_t *)manager+0x1030u,avatar,&index) &&
           read_value(manager,offsetof(HfHealthManager,count),&count,sizeof count) && index < count &&
           read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) &&
           read_value(records,(size_t)index*0x1B8u+0x14u,&hp,sizeof hp) && hp > 0 &&
           read_value(records,(size_t)index*0x1B8u+0x19Cu,&life,sizeof life) && life == 0;
}

static void collect_target(uint32_t avatar, const float center[3])
{
    if (!avatar || avatar == INVALID_ENTITY || target_count == MAX_BOSS_PLAYERS) return;
    for (unsigned i=0; i<target_count; ++i) if (targets[i].entity==avatar) return;
    float point[3];
    if (!living_avatar(avatar) || !entity_position(avatar,point) ||
        hypotf(horizontal_range(point,center), point[2]-center[2]) > engagement_range) return;
    targets[target_count].entity=avatar;
    memcpy(targets[target_count++].foot,point,sizeof point);
}

static bool select_target(const float from[3], float to[3])
{
    target_count=0;
    const HfPlayerManager *manager=hf_global_PlayerManager(owner);
    for (uint32_t i=0;i<player_count(manager);++i) {
        const uint32_t network=player_network(manager,i);
        if (network!=INVALID_NETWORK) collect_target(api->entity_of_network(owner,network),from);
    }
    for (unsigned i=0;i<(extended_party ? MAX_BOSS_PLAYERS : 4);++i) {
        if (!extended_roster_valid || roster_has_peer(session_peers, extended_roster_count, observed_peers[i]))
            collect_target(observed_players[i],from);
    }
    if (extended_party && (!extended_roster_valid || extended_roster_count > 4)) {
        const unsigned count = poll_world_avatars();
        for (unsigned i = 0; i < count; ++i) collect_target(world_avatars[i], from);
    }
    const uint32_t previous=boss.target;
    unsigned chosen=target_count;
    float best=INFINITY;
    const ULONGLONG now=GetTickCount64();
    for (unsigned i=0;i<target_count;++i) {
        const float score=hypotf(horizontal_range(from,targets[i].foot),1.3f*(targets[i].foot[2]-from[2])) -
            (targets[i].entity==previous ? (now < boss.swap_target_at ? 14.0f : 4.0f) : 0.0f);
        if (score<best) {chosen=i;best=score;}
    }
    if (chosen == target_count) {
        boss.target=INVALID_ENTITY;
        return false;
    }
    boss.target=targets[chosen].entity;
    memcpy(to,targets[chosen].foot,sizeof targets[chosen].foot);
    if (boss.target!=previous) {
        boss.swap_target_at=now+2200u;
        PW_LOG(api, owner,"Boss target %08x, %u living players in range",boss.target,target_count);
    }
    return true;
}

#ifndef PATCHOULI_MISSION_TEST
static bool remember_monolith(uint32_t entity, uint32_t unit)
{
    float position[3];
    if (!entity_position(entity, position)) {
        if (!unit || !unit_from_handle || !unit_from_handle(unit) || !node_position ||
            !read_value(node_position(unit, 0), 0, position, sizeof position)) return false;
        for (unsigned i = 0; i < 3; ++i)
            if (!isfinite(position[i]) || fabsf(position[i]) > 100000.0f) return false;
    }
    /* Put the spawn beside the stone, three meters above its base. */
    monolith_anchor[0] = position[0] + 11.0f;
    monolith_anchor[1] = position[1];
    monolith_anchor[2] = position[2] + 3.0f;
    monolith_anchor_ready = true;
    return true;
}

static bool find_monolith(void)
{
    if (monolith_anchor_ready) return true;
    if (monolith_entity != INVALID_ENTITY && remember_monolith(monolith_entity, entity_unit(monolith_entity))) return true;
    const HfDestructibles *objects = hf_global_Destructibles(owner);
    uint32_t count = 0;
    const void *descriptors[1024];
    if (!read_value(objects, offsetof(HfDestructibles, count), &count, sizeof count) ||
        !count || count > sizeof descriptors / sizeof descriptors[0] ||
        !read_value(objects, 0x4030u, descriptors, count * sizeof descriptors[0])) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const void *descriptor = descriptors[i];
        uint64_t resource = 0;
        uint32_t entity, unit;
        if (read_value(descriptor, 0, &resource, sizeof resource) && resource == HF_ENTITY_MONOLITH &&
            read_value(descriptor, 8, &entity, sizeof entity) && read_value(descriptor, 12, &unit, sizeof unit) &&
            remember_monolith(entity, unit)) return true;
    }
    return false;
}

#endif

static uint32_t spawn_boss_at(const float position[3])
{
    if (!request_entity_spawn || !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE, unit_resource)) return 0;
    prepare_combat_records(owner, HF_EVENT_ENTITIES_READY, NULL);
    if (!encounter_can_begin()) return 0;
    if (!can_get_resource(UNIT_RESOURCE_TYPE,meteor_overhead_resource)) {
        PW_LOG(api, owner,"[INIT] required meteor overhead visual unavailable; spawn deferred");return 0;
    }
    const float pose[16] = {2.25f,0,0,0,0,2.25f,0,0,0,0,2.25f,0,
                            position[0],position[1],position[2],1};
    _Alignas(16) uint8_t spawn[0x58] = {1};
    const uint32_t no_network = INVALID_NETWORK;
    void *context = boss_spawn_context;
    memset(boss_spawn_context, 0, sizeof boss_spawn_context);
    memcpy(spawn + 4, &no_network, sizeof no_network);
    memcpy(spawn + 8, pose, sizeof pose);
    memcpy(spawn + 0x48, &context, sizeof context);
    uint32_t entity = 0;
    request_entity_spawn(&entity, boss_resource, spawn);
    if (!entity || entity == INVALID_ENTITY) return 0;
    mission_spawn_used = true;
    PW_LOG(api, owner, "Boss spawn reserved %08x at %.1f %.1f %.1f", entity,position[0],position[1],position[2]);
    return entity;
}

#ifdef PATCHOULI_MISSION_TEST
#include "assassination_test.h"
#else
static void try_monolith_spawn(ULONGLONG now)
{
    if (!encounter_can_begin()) return;
#if PATCHOULI_NATIVE_MISSION
    if (native_assassination_active()) return;
#endif
    if (!request_entity_spawn || !host_mission() || !can_spawn_boss(mission_level(), now)) return;
    next_patrol_attempt = now + 1250u;
    if (find_monolith()) spawn_boss_at(monolith_anchor);
}
#endif

static void track_local_player(uint32_t entity)
{
    if (entity!=local_player_avatar) pw_reset_alert();
    local_player_avatar=entity;
}
static void local_weapon_changed(HfMod *mod,const HfWeaponEvent *event,void *user)
{(void)mod;(void)user;if(initialization_committed && event->avatar)track_local_player(event->avatar);}

static void player_arrived(HfMod *mod,const HfPlayerEvent *event,void *user)
{
    if (!initialization_committed) return;
    (void)mod;(void)user;
    if (event->local) {
        track_local_player(event->entity);
        reset_encounter_cues();
    }
#ifdef PATCHOULI_MISSION_TEST
    assassination_landed(event->entity);
#endif
    if (!event->entity || !event->peer) return;
    unsigned slot=MAX_BOSS_PLAYERS;
    for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
        if (observed_peers[i]==event->peer) {slot=i;break;}
        if (slot==MAX_BOSS_PLAYERS && (!observed_peers[i] ||
            (extended_roster_valid && !roster_has_peer(session_peers, extended_roster_count, observed_peers[i])))) slot=i;
    }
    if (slot<MAX_BOSS_PLAYERS) {
        observed_players[slot]=event->entity;
        observed_peers[slot]=event->peer;
    }
}

static void player_fell(HfMod *mod,const HfPlayerEvent *event,void *user)
{
    if (!initialization_committed) return;
    (void)mod;(void)user;
    if (event->local) track_local_player(0);
    for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i)
        if (event->peer && observed_peers[i]==event->peer) observed_players[i]=0;
}

typedef struct {
    const void *descriptors, *records, *positions;
    uint32_t count;
} MotionRecords;

static MotionRecords motion_records(void)
{
    const HfMotionManager *manager = hf_global_MotionManager(owner);
    MotionRecords m = {0};
    if (!read_value(manager, offsetof(HfMotionManager, descriptors), &m.descriptors, sizeof m.descriptors) ||
        !read_value(manager, offsetof(HfMotionManager, records), &m.records, sizeof m.records) ||
        !read_value(manager, offsetof(HfMotionManager, positions), &m.positions, sizeof m.positions) ||
        !read_value(manager, offsetof(HfMotionManager, count), &m.count, sizeof m.count) ||
        !m.descriptors || !m.records || !m.positions || m.count > 65536) return (MotionRecords){0};
    return m;
}

static unsigned push_nearby(const float center[3], float radius, float low, float high, uint32_t only)
{
    if (!set_velocity || !describe_entity || !api->is_authority) return 0;
    const MotionRecords m = motion_records();
    unsigned pushed = 0;
    for (uint32_t i = 0; i < m.count; ++i) {
        const void *descriptor = NULL;
        uint32_t entity, flags;
        int32_t parent;
        float p[3], velocity[3];
        if (!read_value(m.descriptors, i * sizeof descriptor, &descriptor, sizeof descriptor) ||
            !read_value(descriptor, 8, &entity, sizeof entity) || !entity || entity == INVALID_ENTITY || entity == boss.entity ||
            (only != INVALID_ENTITY && entity != only) ||
            !read_value(descriptor, 0x14, &flags, sizeof flags) || !(flags & 1u) ||
            !read_value(m.records, (size_t)i * 0x84u + 0x3Cu, &parent, sizeof parent) || parent != -1 ||
            !read_value(m.positions, (size_t)i * 0xA4u, p, sizeof p)) continue;
        const float dx = p[0] - center[0], dy = p[1] - center[1];
        const float h = hypotf(dx, dy), dz = p[2] - center[2];
        const float distance = hypotf(h, dz);
        uint32_t current_entity;
        if (!(distance <= radius) || !read_value(describe_entity(entity), 8, &current_entity, sizeof current_entity) ||
            current_entity != entity || api->is_authority(owner, entity) != 1 ||
            !read_value(m.records, (size_t)i * 0x84u, velocity, sizeof velocity) ||
            !isfinite(velocity[0]) || !isfinite(velocity[1]) || !isfinite(velocity[2])) continue;
        const float impulse = low + (high-low) * (1.0f - distance / radius);
        velocity[0] = clampf(velocity[0] + impulse * (h > .03f ? dx/h : 0), -24, 24);
        velocity[1] = clampf(velocity[1] + impulse * (h > .03f ? dy/h : 1), -24, 24);
        velocity[2] = clampf(fmaxf(velocity[2], (radius > 20.0f ? .72f : .21f) * impulse), -18, 14);
        set_velocity(NULL, entity, velocity);
        ++pushed;
        if (only != INVALID_ENTITY) break;
    }
    return pushed;
}

static unsigned push_finale(const float center[3])
{
    unsigned pushed = push_nearby(center, 50.0f, 13.0f, 23.0f, INVALID_ENTITY);
    if (!set_velocity || !api->entity_of_network || !api->is_authority) return pushed;
    const HfPlayerManager *manager = hf_global_PlayerManager(owner);
    for (uint32_t i = 0; i < player_count(manager); ++i) {
        const uint32_t network = player_network(manager, i);
        if (network == INVALID_NETWORK) continue;
        const uint32_t entity = api->entity_of_network(owner, network);
        float p[3];
        if (!entity_position(entity, p) || api->is_authority(owner, entity) != 1) continue;
        const float dx = p[0]-center[0], dy = p[1]-center[1], h = hypotf(dx,dy);
        const float range = hypotf(h,p[2]-center[2]);
        if (range > 50.0f) continue;
        const float impulse = 14.0f + 9.0f*(1.0f-range/50.0f);
        const float v[3] = {h > .01f ? dx*impulse/h : impulse, h > .01f ? dy*impulse/h : 0, impulse*.65f};
        set_velocity(NULL, entity, v);
        ++pushed;
    }
    return pushed;
}

static void damage_players_near(const float center[3], float radius, int32_t low, int32_t high, bool stone)
{
    if (!queue_damage || !actor_by_name) return;
    const HfPlayerManager *manager = hf_global_PlayerManager(owner);
    const HfCombatQueues *queue = hf_global_CombatQueues(owner);
    uint32_t queued;
    if (!read_value(queue, offsetof(HfCombatQueues, damage_count), &queued, sizeof queued) || queued > 4088) return;
    const uint32_t count = player_count(manager);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t network = player_network(manager, i);
        if (network == INVALID_NETWORK) continue;
        const uint32_t avatar = api->entity_of_network(owner, network);
        float hit[3];
        if (!entity_position(avatar, hit)) continue;
        hit[2] += .95f;
        const float distance = hypotf(horizontal_range(center, hit), hit[2] - center[2]);
        if (!(distance <= radius)) continue;
        if (stone) {
            unsigned victim = 0;
            while (victim < boss.blast_victim_count && boss.blast_victims[victim] != avatar) ++victim;
            if (victim < boss.blast_victim_count || victim == sizeof boss.blast_victims / sizeof boss.blast_victims[0]) continue;
        }
        const uint32_t unit = entity_unit(avatar);
        const uint32_t actor = unit ? actor_by_name(unit, 0x37EF0820u, NULL) : UINT32_MAX; /* Helldiver chest */
        if (actor == UINT32_MAX) continue;
        const float length = fmaxf(distance, .01f);
        const float ray[3] = {(hit[0]-center[0])/length, (hit[1]-center[1])/length, (hit[2]-center[2])/length};
        const uint32_t amount = (uint32_t)lroundf(low + (high-low) * (1.0f-distance/radius));
        queue_damage(NULL, 6, 0, avatar, amount, 1, boss.network, boss.network, 0, 0, 0, 0, 0, ray, hit, actor, 9, 0, 1);
        if (stone) {
            boss.blast_victims[boss.blast_victim_count++] = avatar;
            push_nearby(center, radius, 4.0f, 8.0f, avatar);
        }
    }
}

static void reposition_after_attack(const float position[3], ULONGLONG now)
{
    if (now < boss.next_reposition) return;
    ++boss.move_sequence;
    encounter_motion_goal(position,boss.hover_target,boss.hover_anchor,boss.has_target,false,false,
        now<boss.blocked_until,boss.move_sequence%2 ? -1 : 1,boss.move_goal,&boss.motion_state);
    boss.next_reposition = now + 4200u;
}

static void toggle_unit_hit_actors(uint32_t unit, bool enabled)
{
    if (!unit_physics_handles || !enable_unit_actors) return;
    _Alignas(16) uint8_t info[0x60] = {0};
    if (unit_physics_handles(unit, 5, info) <= 0) return;
    const uint32_t *handles;
    uint32_t count, ids[64];
    memcpy(&handles, info, sizeof handles);
    memcpy(&count, info+0x38, sizeof count);
    if (count && count <= 64 && read_value(handles, 0, ids, count*sizeof ids[0]))
        enable_unit_actors(ids, count, enabled);
}

#include "boss_motion_impl.h"
#include "finale_pose.h"
#include "familiar_root.h"

#include "motion_audit.h"

static void move_object(void *motion, uint32_t index, float dt, uint64_t r9, uint64_t s5, uint64_t s6)
{
    const BossMotionTick boss_step=boss_motion_begin(motion,index,dt);
    BossMotionBinding descending;
    const bool was_finale=finale_motion_begin(motion,index,dt,&descending);
#if PATCHOULI_DIAGNOSTICS
    const MotionAudit trace = audit_motion_begin(motion,index,dt);
#endif
    original_move_object(motion, index, dt, r9, s5, s6);
#if PATCHOULI_DIAGNOSTICS
    audit_motion_end(&trace,motion,index);
#endif
    if (!initialization_committed || !runtime_core_ready) return;
    if (!motion || dt <= 0.0f || dt > 0.12f) return;
    HfMotionManager *manager = motion;
    if (manager->count>65536 || index>=manager->count || !manager->positions || !manager->sources || !manager->records) return;
    uint8_t *result = (uint8_t *)manager->positions + index * 0xA4u;
    if ((uint32_t)InterlockedCompareExchange(&hover_motion_index, 0, 0) != index + 1) {
        const uint32_t shield = (uint32_t)InterlockedCompareExchange(&phase_shield_entity,0,0);
        const uint32_t familiar = (uint32_t)InterlockedCompareExchange(&familiar_entity,0,0);
        /* Props also pass through the native motion controller. */
        const void *descriptor = NULL;
        uint64_t resource;
        uint32_t entity;
        if (!read_value(manager->descriptors, sizeof descriptor*index, &descriptor, sizeof descriptor) ||
            !read_value(descriptor, 0, &resource, sizeof resource) ||
            !read_value(descriptor, 8, &entity, sizeof entity)) return;
        if (resource == phase_shield_resource && shield == entity) {
            int32_t parent;
            LONG center[3];
            for (unsigned i = 0; i < 3; ++i) center[i] = InterlockedCompareExchange(&shield_motion_point[i],0,0);
            memcpy(result,center,sizeof center);
            if (read_value(manager->records,(size_t)index*0x84u+0x3Cu,&parent,sizeof parent) && parent == -1)
                memcpy((uint8_t *)manager->sources + (size_t)index*0x2Cu,center,sizeof center);
            return;
        }
        if (familiar && entity==familiar && resource==familiar_resource) {
            familiar_motion_commit(manager,index,descriptor);
            return;
        }
        if (!is_small_stone_resource(resource) || !host_mission()) return;
        for (unsigned i = 0; i < SMALL_STONE_LIMIT; ++i) {
            if ((uint32_t)InterlockedCompareExchange(&small_stones[i].entity,0,0) == entity) {
                int32_t parent;
                if (read_value(manager->records,(size_t)index*0x84u+0x3Cu,&parent,sizeof parent) && parent == -1)
                    memcpy((uint8_t *)manager->sources + (size_t)index*0x2Cu, small_stones[i].origin,
                           sizeof small_stones[i].origin);
                memcpy(result, small_stones[i].origin, sizeof small_stones[i].origin);
                return;
            }
        }
        return;
    }
    if (!motion_matches(manager->descriptors, index)) return;
    if (InterlockedCompareExchange(&finale_lock,0,0)) {
        if (was_finale) finale_motion_commit(&descending,manager,index);
        return;
    }
    boss_motion_commit(&boss_step,manager,index);

}

static void face_player(const float position[3], float dt, ULONGLONG now)
{
    if (!boss.has_target || now < boss.turn_locked_until || horizontal_range(position, boss.hover_target) < 5.0f) return;
    const float wanted = atan2f(position[0] - boss.hover_target[0], boss.hover_target[1] - position[1]);
    boss.heading = boss.facing_initialized ? facing_step(boss.heading, wanted, dt) : wanted;
    boss.facing_initialized = true;
    LONG packed;
    memcpy(&packed, &boss.heading, sizeof packed);
    InterlockedExchange(&visual_heading, packed);
}

static void pose_signal(unsigned mode, ULONGLONG now)
{
    InterlockedExchange(&visual_cast, (LONG)(((uint32_t)now & ~7u) | mode));
}

static void normalize3(float row[3])
{
    const float scale = 1.0f / sqrtf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
    for (unsigned i = 0; i < 3; ++i) row[i] *= scale;
}

static void rotation_quaternion(const float matrix[9], float q[4])
{
    const float trace = matrix[0] + matrix[4] + matrix[8];
    if (trace > 0.0f) {
        const float scale = 2.0f * sqrtf(trace + 1.0f);
        q[0] = (matrix[5] - matrix[7]) / scale;
        q[1] = (matrix[6] - matrix[2]) / scale;
        q[2] = (matrix[1] - matrix[3]) / scale;
        q[3] = 0.25f * scale;
        return;
    }
    unsigned i = matrix[4] > matrix[0] ? 1u : 0u;
    if (matrix[8] > matrix[4 * i]) i = 2;
    const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
    const float scale = 2.0f * sqrtf(fmaxf(0.001f, 1.0f + matrix[i * 4] - matrix[j * 4] - matrix[k * 4]));
    q[i] = 0.25f * scale;
    q[j] = (matrix[i * 3 + j] + matrix[j * 3 + i]) / scale;
    q[k] = (matrix[i * 3 + k] + matrix[k * 3 + i]) / scale;
    q[3] = (matrix[j * 3 + k] - matrix[k * 3 + j]) / scale;
}

static void interpolate_rotation(const float idle[9], const float casting[9], float blend, float rotation[4])
{
    float pose[9];
    for (unsigned i = 0; i < 3; ++i) {
        pose[i] = idle[i] + (casting[i] - idle[i]) * blend;
        pose[i + 3] = idle[i + 3] + (casting[i + 3] - idle[i + 3]) * blend;
    }
    if (hypotf(hypotf(pose[0], pose[1]), pose[2]) < 0.05f) memcpy(pose, idle, 6 * sizeof(float));
    normalize3(pose);
    const float projection = pose[0] * pose[3] + pose[1] * pose[4] + pose[2] * pose[5];
    for (unsigned i = 0; i < 3; ++i) pose[i + 3] -= pose[i] * projection;
    if (hypotf(hypotf(pose[3], pose[4]), pose[5]) < 0.05f) memcpy(pose, idle, 6 * sizeof(float));
    normalize3(pose + 3);
    pose[6] = pose[1] * pose[5] - pose[2] * pose[4];
    pose[7] = pose[2] * pose[3] - pose[0] * pose[5];
    pose[8] = pose[0] * pose[4] - pose[1] * pose[3];
    rotation_quaternion(pose, rotation);
}

static void pose_joint(uint32_t unit, const PoseJoint *joint, const float idle[9], const float casting[9],
                       float blend, float vertical)
{
    _Alignas(16) float rotation[4];
    interpolate_rotation(idle, casting, blend, rotation);
    set_local_rotation(unit, joint->node, rotation);
    if (set_local_position && (joint->node == 53 || joint->node == 89 || joint->node == 90)) {
        float point[3];
        for (unsigned i = 0; i < 3; ++i) point[i] = joint->rest_position[i] + joint->up[i] * vertical;
        set_local_position(unit, joint->node, point);
    }
}

static void sample_hand(unsigned clip, size_t joint, float time, float pose[12])
{
    const float frame = clampf(time, 0, 1) * (LOCAL_SAMPLES - 1);
    const unsigned first = (unsigned)frame, second = first + (first + 1 < LOCAL_SAMPLES);
    const float *from = hand_animation[clip][first][joint], *to = hand_animation[clip][second][joint];
    for (unsigned i = 0; i < 12; ++i) pose[i] = from[i] + (to[i] - from[i]) * (frame-first);
}

static void apply_hand_pose(uint32_t unit, unsigned mode, float idle_time, float cast_time, float blend,bool hand_style)
{
    if (!set_local_position) return;
    const unsigned style = hand_style ? 2u : 0u;
    const unsigned clip = mode >= 3 ? 5u : mode ? mode + style : 0u;
    for (unsigned i = 0; i < HAND_NODES; ++i) {
        float idle[12], cast[12];
        sample_hand(0, i, idle_time, idle);
        sample_hand(clip, i, cast_time, cast);
        _Alignas(16) float rotation[4];
        interpolate_rotation(idle, cast, blend, rotation);
        set_local_rotation(unit, (int32_t)hand_nodes[i], rotation);
        float position[3];
        for (unsigned j = 0; j < 3; ++j) position[j] = idle[9+j] + (cast[9+j]-idle[9+j])*blend;
        set_local_position(unit, (int32_t)hand_nodes[i], position);
    }
}

static void sample_pose(unsigned clip, size_t joint, float time, float basis[9])
{
    const float frame = clampf(time, 0.0f, 1.0f) * (LOCAL_SAMPLES - 1);
    const unsigned first = (unsigned)frame;
    const unsigned second = first + (first + 1 < LOCAL_SAMPLES);
    const float *from = local_animation[clip][first][joint], *to = local_animation[clip][second][joint];
    for (unsigned i = 0; i < 9; ++i) basis[i] = from[i] + (to[i] - from[i]) * (frame - (float)first);
}

static void koakuma_pose_frame(uint32_t unit,uint32_t now,uint32_t mark,float glide)
{
    const uint32_t elapsed = now - (mark & ~7u);
    const bool casting = mark && elapsed < 1150u;
    const float time = casting ? (float)elapsed / 1150.0f : (float)(now % 2333u) / 2333.0f;
    const float frame = time * (LOCAL_SAMPLES - 1);
    const unsigned first = (unsigned)frame;
    const unsigned second = first + (first + 1u < LOCAL_SAMPLES);
    const float blend = frame - (float)first;
    const float moving = casting ? 0 : glide;
    for (size_t i = 0; i < KOAKUMA_JOINT_COUNT; ++i) {
        const int32_t node = (int32_t)koakuma_nodes[i];
        _Alignas(16) float rotation[4];
        const float *start = koakuma_animation[casting][first][i];
        const float *end = koakuma_animation[casting][second][i];
        float blended_start[12], blended_end[12];
        if (moving > 0) {
            for (unsigned channel=0;channel<12;++channel) {
                blended_start[channel]=start[channel]+(koakuma_animation[2][first][i][channel]-start[channel])*moving;
                blended_end[channel]=end[channel]+(koakuma_animation[2][second][i][channel]-end[channel])*moving;
            }
            start=blended_start;
            end=blended_end;
        }
        interpolate_rotation(start, end, blend, rotation);
        set_local_rotation(unit, node, rotation);
        if (set_local_position) {
            _Alignas(16) float position[4] = {0};
            for (unsigned axis = 0; axis < 3; ++axis)
                position[axis] = start[9 + axis] + (end[9 + axis] - start[9 + axis]) * blend;
            set_local_position(unit, node, position);
        }
    }
}

static void patchouli_pose_frame(uint32_t unit,uint32_t now,uint32_t mark,uint32_t hit,float glide,bool companion_defeated,bool hand_style)
{
    /* The animation graph reuses the donor's joint translations. Supply
     * this rig's local pivots every frame, including the detached exit model.
     * Arms below the collar already have a full translation/rotation track. */
    if (set_local_position) {
        for (size_t j=0;j<sizeof patchouli_limb_nodes/sizeof *patchouli_limb_nodes;++j)
            set_local_position(unit,patchouli_limb_nodes[j],patchouli_limb_local[j]);
    }
    const unsigned raw_mode = mark & 7u;
    const unsigned mode = raw_mode < LOCAL_CLIPS ? raw_mode : 0;
    const float elapsed = (float)(now - (mark & ~7u));
    const PhaseTuning *tuning = mode == 4 && companion_defeated ? &phase_three_regular : &phase_tuning[mode >= 3 ? mode - 2 : 0];
    const float duration = mode >= 3 ? (float)spell_pose_ms(tuning) : 420.0f;
    const float rise = mode >= 3 ? (float)tuning->windup * 0.64f : 100.0f;
    const float blend = mode ? pose_envelope(elapsed, duration, rise, 260.0f) : 0.0f;
    const float flinch = hit ? pose_envelope((float)(now - hit), 280.0f, 42.0f, 238.0f) : 0.0f;
    const float breathe = 0.6f + 0.4f * sinf((float)(now % 2330u) * (6.283185307f / 2330.0f));
    const float idle_time = (float)(now % 2333u) / 2333.0f;
    for (size_t i = 0; i < POSE_JOINT_COUNT; ++i) {
        const PoseJoint *joint = &pose_joints[i];
        const float idle = joint->node == 53 ? 0.009f * breathe * (1.0f - blend) : 0.0f;
        if (joint->node == 89 || joint->node == 90) {
            const float face = (joint->node == 89 ? -0.020f : -0.012f) * blend * (1.0f - flinch) - 0.030f * flinch;
            pose_joint(unit, joint, joint->basis[0], joint->basis[0], 0.0f, face);
        } else {
            float idle_basis[9], cast_basis[9];
            sample_pose(0, i, idle_time, idle_basis);
            if (glide > 0.0f) {
                sample_pose(1, i, idle_time, cast_basis);
                for (unsigned j = 0; j < 9; ++j) idle_basis[j] += (cast_basis[j] - idle_basis[j]) * glide;
            }
            if (joint->node == 88 && flinch > 0.0f)
                pose_joint(unit, joint, idle_basis, joint->basis[6], flinch * 0.60f, idle);
            else if (blend > 0.0f) {
                sample_pose(mode < 3 ? mode + 1 : mode, i, elapsed / duration, cast_basis);
                pose_joint(unit, joint, idle_basis, cast_basis, blend, idle);
            } else pose_joint(unit, joint, idle_basis, idle_basis, 0.0f, idle);
        }
    }
    apply_hand_pose(unit, mode, idle_time, duration > 0 ? elapsed / duration : 0, blend,hand_style);
}

static void apply_boss_pose(void *object)
{
    const uint32_t boss_unit = (uint32_t)InterlockedCompareExchange(&visual_unit, 0, 0);
    const uint32_t familiar = (uint32_t)InterlockedCompareExchange(&familiar_unit, 0, 0);
    uint32_t object_handle = 0;
    if (!set_local_rotation || !read_value(object, 8, &object_handle, sizeof object_handle) || !object_handle ||
        (object_handle != boss_unit && object_handle != familiar)) return;
    const uint32_t unit = object_handle;
    if (!unit_from_handle || !unit_from_handle(unit)) return;
    const bool is_familiar = unit == familiar;
    if (is_familiar) {
        if (!familiar_object_current(unit,object)) return;
        familiar_apply_root(unit,object);
        if (!familiar_object_current(unit,object)) return;
    }
    if (node_count && node_count(unit) < 100u) return;
    LONG packed = InterlockedCompareExchange(is_familiar ? &familiar_heading : &visual_heading, 0, 0);
    float heading;
    memcpy(&heading, &packed, sizeof heading);
    if (is_familiar) heading += FULL_TURN * 0.5f;
    _Alignas(16) const float rotation[4] = {0.0f, 0.0f, sinf(0.5f * heading), cosf(0.5f * heading)};
    set_local_rotation(unit, 0, rotation);
    if (is_familiar) {
        koakuma_pose_frame(unit,(uint32_t)GetTickCount64(),
            (uint32_t)InterlockedCompareExchange(&familiar_cast,0,0),
            (float)InterlockedCompareExchange(&familiar_moving,0,0)*.001f);
        return;
    }
    const uint32_t mark=(uint32_t)InterlockedCompareExchange(&visual_cast,0,0);
    const uint32_t now=(uint32_t)GetTickCount64();
    const uint32_t hit=(uint32_t)InterlockedCompareExchange(&visual_hit,0,0);
    const float glide=(float)InterlockedCompareExchange(&visual_moving,0,0)*.001f;
    patchouli_pose_frame(unit,now,mark,hit,glide,familiar_defeated,InterlockedCompareExchange(&visual_hand_style,0,0)!=0);
#if !PATCHOULI_PLAYER
    if (InterlockedCompareExchange(&pose_logged, 1, 0) == 0)
        PW_LOG(api, owner, "Boss upright pose applied, unit %08x, %u driven joints",
                 unit, (unsigned)(sizeof pose_joints / sizeof pose_joints[0]));
#endif
}

static void apply_flight_root(uint32_t unit)
{
    if (!set_local_position || !unit || !node_position || !unit_resource_name ||
        unit_resource_name(unit) != unit_resource) return;
    if (InterlockedCompareExchange(&finale_lock,0,0)) {
        finale_apply_root(unit);
        return;
    }
    const bool local = InterlockedCompareExchange(&hover_motion_index,0,0)!=0;
    if (!local && !InterlockedCompareExchange(&remote_flight_active,0,0)) return;
    const LONG packed = local ? InterlockedCompareExchange(&hover_altitude,0,0) :
                                InterlockedCompareExchange(&remote_flight_z,0,0);
    float goal, point[3];
    memcpy(&goal,&packed,sizeof goal);
    if (!isfinite(goal) || !read_value(node_position(unit,0),0,point,sizeof point) ||
        !isfinite(point[0]) || !isfinite(point[1]) || !isfinite(point[2]) ||
        fabsf(goal-point[2]) > 70.0f) return;
    if (local) {
        /* Only copy the native resolved pose; never the planned XY path. */
        if (!boss_motion_committed(unit,point)) return;
    } else {
        LONG coordinates[3];float remote[3];
        for (unsigned i=0;i<3;++i) coordinates[i]=InterlockedCompareExchange(&flight_coordinates[i],0,0);
        memcpy(remote,coordinates,sizeof remote);
        if (!encounter_point_valid(remote)) return;
        const float distance=hypotf(horizontal_range(remote,point),remote[2]-point[2]);
        for (unsigned i=0;i<3;++i) point[i]=distance>20.0f ? remote[i] : point[i]+(remote[i]-point[i])*.25f;
    }
    if (set_local_position) set_local_position(unit,0,point);
}

typedef struct {
    uint32_t protocol,network,sequence,phase,cast_mode,cast_age;
    float position[3],heading,target_z;
} FlightSnapshot;
_Static_assert(sizeof(FlightSnapshot)<=HF_SHARE_VALUE_MAX,"flight snapshot too large");

static void sync_flight_height(ULONGLONG now)
{
    if (host_simulates_boss()) {
        /* During the descent and the barrage publish the measured root as
         * usual, never the altitude that the host has only requested. */
        if (last_spell.finishing || (last_spell.start && !finale_owner())) {
            if (next_flight_share && api->share_set) encounter_share_set(owner,flight_share_key,NULL,0);
            next_flight_share=0;
        } else if (boss.hover_initialized && now>=next_flight_share && api->share_set) {
            const uint32_t cast=(uint32_t)InterlockedCompareExchange(&visual_cast,0,0);
            FlightSnapshot packet={.protocol=3,.network=boss.network,.sequence=++flight_sequence,
                .phase=boss.phase,.cast_mode=cast&7u,
                .cast_age=cast ? (uint32_t)now-(cast&~7u) : UINT32_MAX,
                .heading=boss.heading,.target_z=boss.flight_target_z};
            if (!entity_position(boss.entity,packet.position)) {next_flight_share=now+100u;return;}
            const int result=encounter_share_set(owner,flight_share_key,&packet,sizeof packet);
            next_flight_share=now+(result ? 250u : 100u);
        }
        return;
    }
    FlightSnapshot packet;
    const bool available=api->share_get &&
        encounter_share_get(owner,flight_share_key,&packet,sizeof packet)==sizeof packet &&
        packet.protocol==3 && packet.network==boss.network && packet.phase>=1 && packet.phase<=4 &&
        packet.cast_mode<LOCAL_CLIPS && isfinite(packet.heading) && encounter_point_valid(packet.position) &&
        isfinite(packet.target_z) && fabsf(packet.target_z)<100000.0f;
    if (available && (!remote_flight_received || encounter_sequence_after(packet.sequence,remote_flight_sequence))) {
        remote_flight_sequence=packet.sequence;remote_flight_received=true;
        for (unsigned i=0;i<3;++i) {LONG bits;memcpy(&bits,&packet.position[i],4);InterlockedExchange(&flight_coordinates[i],bits);}
        LONG bits;memcpy(&bits,&packet.position[2],4);InterlockedExchange(&remote_flight_z,bits);
        memcpy(&bits,&packet.heading,4);InterlockedExchange(&visual_heading,bits);
        boss.heading=packet.heading;boss.phase=packet.phase;boss.flight_target_z=packet.target_z;
        const uint32_t cast=packet.cast_mode && packet.cast_age<10000u ?
            (((uint32_t)now-packet.cast_age)&~7u)|packet.cast_mode : 0;
        InterlockedExchange(&visual_cast,(LONG)cast);
    }
    InterlockedExchange(&remote_flight_active,available);
}

static void assassination_force_complete(void);
static void unit_update(void *world, void *object)
{
    if (!initialization_committed || !runtime_core_ready) {original_update_unit(world,object);return;}
    uint32_t unit=0;
    const bool have_unit=read_value(object,8,&unit,sizeof unit);
    if (have_unit && native_prop_pose(unit,world,object)) return;
    if (original_world_animations && have_unit && unit && unit==(uint32_t)familiar_unit)
        familiar_apply_root(unit,object);
    if (!original_world_animations) {
        if (have_unit && unit==(uint32_t)InterlockedCompareExchange(&visual_unit,0,0))
            apply_flight_root(unit);
        apply_boss_pose(object);
    }
    original_update_unit(world, object);
}

static void world_animations(void *world, float dt)
{
    original_world_animations(world, dt);
    if (!initialization_committed || !runtime_core_ready) return;
    const volatile LONG *slots[] = {&visual_unit,&familiar_unit};
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t unit = (uint32_t)*slots[i];
        void *object = unit && unit_from_handle ? unit_from_handle(unit) : NULL;
        void *unit_world = NULL;
        if (i && !familiar_object_current(unit,object)) continue;
        if (world && original_update_unit && read_value(object, 0x18, &unit_world, sizeof unit_world) && unit_world == world) {
            if (i == 0) apply_flight_root(unit);
            apply_boss_pose(object);
            original_update_unit(world, object);
        }
    }
    const ULONGLONG now=GetTickCount64();
    familiar_render_echo(world,now);
    boss_render_echo(world,now);
}

#if !PATCHOULI_PLAYER
static void probe_pose(uint32_t unit, ULONGLONG now)
{
    if (!unit || !node_position || now < next_pose_probe) return;
    const uint32_t mark = (uint32_t)InterlockedCompareExchange(&visual_cast, 0, 0);
    const uint32_t elapsed = (uint32_t)now - (mark & ~7u);
    const bool casting = (mark & 7u) && elapsed < 390u;
    if (InterlockedCompareExchange(&pose_probe_count, 0, 0) >= 3 &&
        (!casting || InterlockedCompareExchange(&pose_cast_verified, 0, 0))) return;
    float shoulder[3], elbow[3], hip[3], knee[3], local[3];
    if (!read_value(node_position(unit, 57), 0, shoulder, sizeof shoulder) ||
        !read_value(node_position(unit, 58), 0, elbow, sizeof elbow) ||
        !read_value(node_position(unit, 32), 0, hip, sizeof hip) ||
        !read_value(node_position(unit, 33), 0, knee, sizeof knee)) return;
    if (!get_local_pose || !read_value(get_local_pose(unit, 57), 0, local, sizeof local)) memset(local, 0, sizeof local);
    next_pose_probe = now + 480u;
    InterlockedIncrement(&pose_probe_count);
    if (casting) InterlockedExchange(&pose_cast_verified, 1);
    PW_LOG(api, owner, "Boss pose readback: cast %u, arm %.3f/%.3f/%.3f, leg %.3f/%.3f/%.3f, shoulder %.3f/%.3f/%.3f",
             casting ? mark & 7u : 0u, elbow[0] - shoulder[0], elbow[1] - shoulder[1], elbow[2] - shoulder[2],
             knee[0] - hip[0], knee[1] - hip[1], knee[2] - hip[2], local[0], local[1], local[2]);
}
#endif

static void world_link(void *world, void *child, int32_t child_node, void *parent, uint16_t parent_node)
{
    original_world_link(world, child, child_node, parent, parent_node);
    if (!initialization_committed || !runtime_core_ready) return;
    if (!set_visibility || !unit_resource_name) return;
    uint32_t child_handle = 0, parent_handle = 0;
    if (read_value(child, 8, &child_handle, sizeof child_handle) && child_handle &&
        read_value(parent, 8, &parent_handle, sizeof parent_handle) && parent_handle &&
        (unit_resource_name(parent_handle) == unit_resource ||
         unit_resource_name(parent_handle) == familiar_unit_resource)) {
        const uint64_t resource = unit_resource_name(child_handle);
        const bool equipment = resource == OVERSEER_RIFLE_UNIT || resource == OVERSEER_GRENADE_UNIT ||
                               parent_node == 53 || (parent_node >= 97 && parent_node <= 99);
        if (equipment) {
            set_visibility(child_handle, 0, 1);
            PW_LOG(api, owner, "Boss equipment hidden: resource %016llx, node %u",
                     (unsigned long long)resource, (unsigned)parent_node);
        }
    }
}

static void step_phase(int32_t health, int32_t maximum, ULONGLONG now)
{
    unsigned phase = phase_for(boss.phase, health, maximum);
    if (!familiar_defeated && phase >= 3 && boss.phase < 3) phase=3;
    if (meteor_interlude() && phase>3) return;
    if (phase == boss.phase) return;
    boss.phase = phase;
    record_phase_title(phase,now);
    InterlockedExchange(&pending_cue, PHASE_CUE);
    boss.shield = phase_shield_max(phase);
    boss.shield_recover_at = 0;
    boss.next_bolt = now + phase_tuning[phase-1u].bolt_interval;
    boss.next_spell = now + (phase == 3 ? 4100u : 970u);
    boss.next_random_moon = now + (phase == 4 ? 840u : 2100u);
    boss.next_tracked_moon = now + 1580u;
    if (phase == 4) {
        clear_familiar(host_mission());
        if (boss.music_active) music_stream_enter_final();
        for (unsigned i = 0; i < ELEMENT_COUNT; ++i) boss.stone_due[i] = now + 1100u + i * 750u;
    }
    boss.waves_remaining = 0;
    boss.casting = false;
    boss.preparing_bolt = false;
    boss.turn_locked_until = now;
    pose_signal(0, now);
    boss.spell_sequence = 0;
#if !PATCHOULI_PLAYER
    boss.logged_bolt_patterns = 0;
#endif
    boss.bolts_fired = 0;
    boss.bolt_wave = 0;
#if !PATCHOULI_PLAYER
    shield_hit_logged = false;
#endif
    PW_LOG(api, owner, "Boss phase %u, HP %d/%d, shield %d", phase, health, maximum, boss.shield);
}

static void share_finale(unsigned stage)
{
    if (stage<1 || stage>4) return;
    last_finale_shared_stage=stage;
    if (!api->share_set) return;
    const ULONGLONG event_tick=stage==1 ? last_spell.start : stage==2 ? last_spell.pulse_at : last_spell.flash_at;
    if (!event_tick) return;
    FinaleSync sync = {.stage=stage,.host_tick=(uint32_t)event_tick};
    memcpy(sync.floor,last_spell.floor,sizeof sync.floor);
    if (stage == 1) sync.floor[2] += finale_circle_z;
    encounter_share_set(owner,finale_share_key,&sync,sizeof sync);
}

static bool begin_last_spell(FinaleHit hit, ULONGLONG now)
{
    NativeIdentity id;
    float position[3];
    uintptr_t hp,max,life;
    if (last_spell.start || !original_apply_damage || !combat_epoch || encounter_over ||
        !host_simulates_boss() || !native_identity(boss.entity,boss_resource,boss.network,0,NULL,&id) ||
        !unit_resource_name || unit_resource_name(id.unit)!=unit_resource ||
        !entity_position(boss.entity,position) || !boss_health_addresses(&hp,&max,&life)) return false;
    void *object=unit_from_handle(id.unit);
    if (!object) return false;
    const int32_t held=1;
    if (api->write(hp,&held,sizeof held)) return false;
    for (unsigned i=0;i<3;++i)
        hit.hit_offset[i]=isfinite(hit.hit_offset[i]) ? clampf(hit.hit_offset[i]-position[i],-2.7f,2.7f) : 0;
    last_spell=(LastSpell){.start=now,.epoch=combat_epoch,.entity=id.entity,.unit=id.unit,.network=id.network,
        .object=object,.world=id.world,.waiting_target=true,.next_bomb=UINT64_MAX,
        .floor={position[0],position[1],position[2]},.anchor={position[0],position[1],position[2]},.hit=hit};
    InterlockedExchange(&finale_lock,1);
    record_phase_title(PW_TITLE_LAST,now);
    /* Reacquire on a mission tick if the lethal hit arrived between targets. */
    float foot[3];
    if (boss.has_target && boss.target && boss.target!=INVALID_ENTITY &&
        living_avatar(boss.target) && entity_position(boss.target,foot))
        finale_lock_floor(foot[2],now);
    boss.shield = 0;
    boss.casting = boss.preparing_bolt = false;
    boss.waves_remaining = 0;
    boss.turn_locked_until=UINT64_MAX;
    music_stream_enter_final();
    InterlockedExchange(&pending_cue, PHASE_CUE);
    pose_signal(6, now);
    clear_regular_moons(true);
    clear_meteor_warnings();
    clear_familiar(host_mission());
    clear_motion_navigation();
    PW_LOG(api, owner,"[FINALE-START] epoch=%u entity=%08x pos=%.3f,%.3f,%.3f target_pending=%u regular_waves=%u",
             combat_epoch,id.entity,position[0],position[1],position[2],(unsigned)last_spell.waiting_target,boss.waves_remaining);
    return true;
}

static bool read_bone(uint32_t unit, int32_t node, float point[3])
{
    return unit && node_position && read_value(node_position(unit,node),0,point,3*sizeof *point) &&
           isfinite(point[0]) && isfinite(point[1]) && isfinite(point[2]);
}

static float bone_segment_distance(const float point[3], const float a[3], const float b[3])
{
    float delta[3], bone[3], length = 0.0f, dot = 0.0f;
    for (unsigned i = 0; i < 3; ++i) {
        delta[i] = point[i] - a[i];
        bone[i] = b[i] - a[i];
        dot += delta[i] * bone[i];
        length += bone[i] * bone[i];
    }
    const float t = length > .001f ? clampf(dot/length,0.0f,1.0f) : 0.0f;
    return hypotf(hypotf(delta[0]-bone[0]*t,delta[1]-bone[1]*t),delta[2]-bone[2]*t);
}

static HitRegion boss_hit_region(uint32_t kind, const float *position)
{
    float root[3], point[3], head[3], pelvis[3], chest[3];
    const uint32_t unit = entity_unit(boss.entity);
    if ((kind != 0 && kind != 1 && kind != 3) || !read_bone(unit,0,root) ||
        !read_value(position,0,point,sizeof point) || !isfinite(point[2]) ||
        fabsf(point[2]-root[2]) > 4.0f || horizontal_range(root,point) > 4.0f)
        return HIT_TORSO;
    if (read_bone(unit,88,head)) {
        head[2] += .13f;
        if (bone_segment_distance(point,head,head) <= .60f && point[2] >= head[2]-.25f)
            return HIT_HEAD;
    }
    if (read_bone(unit,31,pelvis) && point[2] < pelvis[2]-.195f) return HIT_LIMB;
    if (!read_bone(unit,53,chest) || horizontal_range(point,chest) < .375f) return HIT_TORSO;
    static const int32_t arms[][3] = {{57,58,61},{73,74,76}};
    for (unsigned arm=0; arm<2; ++arm) {
        float shoulder[3],elbow[3],wrist[3];
        if (read_bone(unit,arms[arm][0],shoulder) && read_bone(unit,arms[arm][1],elbow) &&
            read_bone(unit,arms[arm][2],wrist) &&
            fminf(bone_segment_distance(point,shoulder,elbow),
                  bone_segment_distance(point,elbow,wrist)) <= .36f) return HIT_LIMB;
    }
    return HIT_TORSO;
}

static void enable_leg_hit_actors(uint32_t unit, ULONGLONG now)
{
    if (!unit || boss.legs_ready_unit == unit || now < boss.next_leg_check || !enable_unit_actors || !actor_by_name)
        return;
    boss.next_leg_check = now + 500u;
    /* The six original projectile actors on right thigh/knee/ankle, then left. */
    static const uint32_t actor_names[][2] = {
        {0xE07DA4FDu,0x981D9E0Bu},{0x052DD807u,0x0DC727F3u},{0x6E7BA67Cu,0x096BED59u},
        {0x9D972E0Fu,0xDBA7048Du},{0x453367B0u,0xE4101DB3u},{0xB7C6A1BDu,0x3E732594u}
    };
    uint32_t handles[6], count = 0;
    for (unsigned i = 0; i < 6; ++i) {
        uint32_t actor = actor_by_name(unit,actor_names[i][0],NULL);
        if (actor == UINT32_MAX) actor = actor_by_name(unit,actor_names[i][1],NULL);
        if (actor && actor != UINT32_MAX) handles[count++] = actor;
    }
    if (count) enable_unit_actors(handles,count,1);
#if !PATCHOULI_PLAYER
    if (count == 6 || !boss.leg_actors_logged) {
        PW_LOG(api, owner,"Boss leg collision: enabled %u/6 native hit actors on unit %08x",count,unit);
        boss.leg_actors_logged = true;
    }
#endif
    if (count == 6) boss.legs_ready_unit = unit;
}

static void flash_shield_towards(const float source[3], ULONGLONG now)
{
    if (now < shield_next_flash) return;
    float direction[3];
    for (unsigned axis = 0; axis < 3; ++axis) direction[axis] = source[axis] - shield_center[axis];
    const float length = hypotf(hypotf(direction[0], direction[1]), direction[2]);
    if (isfinite(length) && length > 0.01f) {
        for (unsigned axis = 0; axis < 3; ++axis) shield_impact_direction[axis] = direction[axis] / length;
    } else {
        shield_impact_direction[0] = -sinf(boss.heading);
        shield_impact_direction[1] = cosf(boss.heading);
        shield_impact_direction[2] = 0;
    }
    shield_next_flash = now + 85u;
    shield_impact_pending = true;
}

static bool native_index(const void *header,uint32_t key,uint32_t *index)
{
    struct {
        const uint32_t (*buckets)[2];
        uint32_t capacity, empty, multiplier;
    } map;
    if (!key || !read_value(header,0,&map,20) || !map.buckets ||
        !map.capacity || map.capacity > 1048576) return false;
    const uint32_t start = key * map.multiplier;
    const unsigned probes = map.capacity < 4096u ? map.capacity : 4096u;
    for (unsigned i=0;i<probes;++i) {
        uint32_t bucket[2];
        const uint32_t at=(start+i)%map.capacity;
        if (!read_value(map.buckets,(size_t)at*sizeof bucket,bucket,sizeof bucket) || bucket[0]==map.empty) return false;
        if (bucket[0]==key) {
            *index=bucket[1];
            return bucket[1]<1048576;
        }
    }
    return false;
}

static bool helldiver_faction(uint32_t entity)
{
    const HfFactionManager *factions=hf_global_FactionManager(owner);
    const uint32_t *masks;
    uint32_t index,mask;
    return factions && native_index((const uint8_t *)factions+0x12050u,entity,&index) &&
           read_value(factions,offsetof(HfFactionManager,masks),&masks,sizeof masks) &&
           read_value(masks,(size_t)index*sizeof mask,&mask,sizeof mask) && (mask&1u);
}

static bool helldiver_vehicle(uint32_t entity)
{
    void *descriptor = describe_entity ? describe_entity(entity) : NULL;
    uint64_t resource;
    uint32_t stored;
    if (!read_value(descriptor,0,&resource,sizeof resource) ||
        !read_value(descriptor,8,&stored,sizeof stored) || stored != entity) return false;
    switch (resource) {
    case HF_ENTITY_EXO45_PATRIOT_EXOSUIT:
    case HF_ENTITY_EXO49_EMANCIPATOR_EXOSUIT:
    case HF_ENTITY_EXO51_LUMBERER_EXOSUIT:
    case HF_ENTITY_EXO55_BREAKTHROUGH_EXOSUIT:
    case HF_ENTITY_M103_SUPPLY_FRV:
    case HF_ENTITY_M104_INCINERATOR_FRV:
    case HF_ENTITY_TD110_MAELSTROM:
    case HF_ENTITY_TD220_BASTION_MK_XVI:
        return true;
    default:
        return helldiver_faction(entity) &&
               ((vehicle_settings && vehicle_settings(descriptor)) ||
                (api->component_record && api->component_record("VehicleMotionComponentData",resource,NULL)));
    }
}

static void scale_bolt_vehicle_damage(HfDamageEvent *damage)
{
    if (damage->kind > 1 || damage->amount <= 0 || !boss.network || boss.network >= INVALID_NETWORK ||
        (damage->dealer != boss.network && damage->owner != boss.network) ||
        !api->is_authority || api->is_authority(owner,damage->target) != 1 || !helldiver_vehicle(damage->target)) return;
    damage->amount = scale_impact(damage->amount,300);
#if !PATCHOULI_PLAYER
    if (!vehicle_hit_logged) {
        PW_LOG(api, owner,"Boss bolt AP7 vehicle damage x3, target %08x, amount %d",damage->target,damage->amount);
        vehicle_hit_logged = true;
    }
#endif
}

static void note_shield_broken(ULONGLONG now)
{
    if (boss.phase == 4 && !last_spell.start && !boss.shield_recover_at) {
        boss.shield_recover_at = now + SHIELD_RECOVERY_MS;
        PW_LOG(api, owner,"Boss phase 4 shield broken; recovery in %u ms",SHIELD_RECOVERY_MS);
    } else if (boss.phase != 4) {
        PW_LOG(api, owner,"Boss shield broken, phase %u",boss.phase);
    }
}

static void block_shield_damage(HfMod *mod, HfDamagePreEvent *event, void *user)
{
    if (!initialization_committed) return;
    (void)mod;
    (void)user;
    if (event->cancel) return;
    if ((corpse_entity && event->damage.target==corpse_entity && circle_corpse_current()) ||
        familiar_corpse_matches(event->damage.target)) {
        event->cancel = 1;
        return;
    }
    if (boss.entity == INVALID_ENTITY) return;
    const uint32_t shield_entity = (uint32_t)InterlockedCompareExchange(&phase_shield_entity,0,0);
    if (shield_entity && event->damage.target == shield_entity) return;
    if (event->damage.target != boss.entity) {
        scale_bolt_vehicle_damage(&event->damage);
        tag_element_hit(&event->damage,GetTickCount64());
        return;
    }
#if !PATCHOULI_PLAYER
    static ULONGLONG next_damage_probe;
    const ULONGLONG now=GetTickCount64();
    if (now>=next_damage_probe) {
        next_damage_probe=now+500u;
        PW_LOG(api, owner,"[COOP-PROBE] Boss damage-pre target=%08x dealer=%08x owner=%08x amount=%d authority=%d",
                 event->damage.target,event->damage.dealer,event->damage.owner,event->damage.amount,
                 api->is_authority ? api->is_authority(owner,event->damage.target) : -1);
    }
#endif
    if (!host_simulates_boss()) return;
    if ((last_spell.start && !last_spell.finishing) || (meteor_interlude() && event->damage.amount>0)) {
        event->cancel = 1;
        return;
    }
}

#if !PATCHOULI_PLAYER
#include "damage_audit.h"
#endif

static void apply_damage(void *health, uint32_t target, uint32_t kind, uint32_t element, uint32_t dealer,
                         uint32_t attacker, uint64_t creditor, int32_t amount, uint32_t s9, float s10,
                         float *position, float *s12, uint32_t s13, uint8_t s14, uint8_t s15,
                         uint32_t s16, uint32_t s17, uint32_t s18, uint8_t s19)
{
#if !PATCHOULI_PLAYER
    __attribute__((cleanup(audit_damage_end))) DamageAudit audit=audit_damage_begin(target,kind,dealer,attacker,amount);
#endif
    if (!initialization_committed || !runtime_core_ready) {
        original_apply_damage(health,target,kind,element,dealer,attacker,creditor,amount,s9,s10,position,s12,s13,s14,s15,s16,s17,s18,s19);
        return;
    }
    /* ConsumeDamageEvent resolves the queued hit name into argument 13.
     * InitHitInfo's source +0x1c is a handle, not this hash. A thread-local
     * last hit can also belong to another shot by the time this queue drains. */
#if PATCHOULI_PLAYER
    const PropDamageKey prop_hit=begin_prop_damage(target,amount);
#else
    __attribute__((cleanup(end_receipt))) DamageReceipt receipt=begin_receipt(target,kind,element,dealer,attacker,amount,s13);
#endif
    const bool companion_hit=target && target==(uint32_t)familiar_entity && !familiar_defeated;
    if (companion_hit) observe_familiar_health();
    const uint32_t hit_generation=companion_hit ? familiar_life.generation : 0;
#if !PATCHOULI_PLAYER
    const uint32_t companion_node=companion_hit && (kind==0 || kind==1 || kind==3) ? s13 : 0;
    const int32_t companion_before=companion_hit ? familiar_life.health : 0;
#endif
    int32_t before = 0, hp = 0, maximum = 0;
    uint32_t life = 0;
    const bool tracked = (amount > 0 || amount == -1) && target == boss.entity && target != INVALID_ENTITY &&
                         host_simulates_boss() && read_boss_health(&before, &maximum, &life);
    const bool direct=kind==0 || kind==1 || kind==3;
    const bool circle=tracked && direct && seal_hit_name(false,s13);
#if !PATCHOULI_PLAYER
    /* Correlate the native damage event with its point in world space.
     * A zone/shape name alone cannot prove which part of the disc was hit.
     * Never synthesize a hit, change its shape ID or pay additional damage. */
    if (direct && receipt.number && (circle || (companion_hit && seal_hit_name(true,s13)))) {
        const bool koa=companion_hit;
        const uint32_t handle=(uint32_t)InterlockedCompareExchange(koa ? &familiar_unit : &visual_unit,0,0);
        float center[3],p[3];
        if (handle && node_count && (koa ? familiar_bound() && handle==familiar_life.unit :
            native_identity(target,boss_resource,boss.network,handle,NULL,NULL)) &&
            node_count(handle)==100 && read_bone(handle,REAR_CIRCLE_NODE_INDEX,center) &&
            read_value(position,0,p,sizeof p) && encounter_point_valid(p)) {
            const float dx=p[0]-center[0],dy=p[1]-center[1],dz=p[2]-center[2];
            PW_LOG(api, owner,"[SEAL-POINT] event=%u role=%s entity=%08x node=%08x delta=%.3f,%.3f,%.3f radius3d=%.3f",
                receipt.number,koa?"koakuma":"patchouli",target,s13,dx,dy,dz,hypotf(hypotf(dx,dy),dz));
        }
    }
#endif
    const bool head_hit=tracked && direct && (s13==UINT32_C(0x8c5570c9) || s13==UINT32_C(0x9c81ad7d));
    const HitRegion region = tracked && !circle ? (head_hit ? HIT_HEAD : boss_hit_region(kind,position)) : HIT_TORSO;
    if (tracked && !last_spell.finishing) {
        if (last_spell.start || meteor_interlude()) {PW_DEV(receipt.decision=audit.decision="invulnerable");return;}
        if (!life) tune_party(&before, &maximum);
        amount = scale_impact(amount,impact_multiplier(region));
        if (life==0 && before>0 && amount<0 && !familiar_defeated && boss.phase<3) amount=before-maximum*48/100;
        if (life==0 && before>0 && amount>before-maximum*48/100 && !familiar_defeated && boss.phase<3)
            amount=before-maximum*48/100;
        if (life == 0 && before > 0 && (amount < 0 || amount >= before)) {
            FinaleHit hit = {.kind=kind,.element=element,.dealer=dealer,.attacker=attacker,.creditor=creditor,
                             .s9=s9,.s10=s10,.s13=s13,.s14=s14,.s15=s15,.s16=s16,.s17=s17,.s18=s18,.s19=s19,
                             .hit_offset={NAN,NAN,NAN},.direction={0,0,-1}};
            read_value(position, 0, hit.hit_offset, sizeof hit.hit_offset);
            read_value(s12, 0, hit.direction, sizeof hit.direction);
            if (begin_last_spell(hit, GetTickCount64())) {PW_DEV(receipt.decision=audit.decision="begin-finale");return;}
        }
    }
    const uint32_t outer=applying_entity;
    applying_entity=target;
    original_apply_damage(health, target, kind, element, dealer, attacker, creditor, amount, s9, s10,
                          position, s12, s13, s14, s15, s16, s17, s18, s19);
    applying_entity=outer;
#if PATCHOULI_PLAYER
    end_prop_damage(prop_hit);
#else
    end_receipt(&receipt);receipt.number=0;
#endif
    if (companion_hit && target==(uint32_t)familiar_entity && hit_generation==familiar_life.generation) {
        observe_familiar_health();
#if !PATCHOULI_PLAYER
        if (companion_node) familiar_log_hit(hit_generation,companion_node,companion_before);
#endif
    }
    if (!tracked || target != boss.entity || !read_boss_health(&hp, &maximum, &life) || life >= 2 || hp >= before) return;
    const ULONGLONG now = GetTickCount64();
    signal_hit(now);
#if !PATCHOULI_PLAYER
    const unsigned log_band=circle ? 8u : (unsigned)region;
    if (!(boss.logged_hit_bands & log_band)) {
        boss.logged_hit_bands |= log_band;
        static const char *const zones[] = {[HIT_TORSO]="torso",[HIT_LIMB]="limb",[HIT_HEAD]="head"};
        PW_LOG(api, owner,"Boss %s hit x%.2f (armor %u) accepted, HP %d -> %d",circle ? "seal" : zones[region],
                 impact_multiplier(region)*.01f,circle ? ARMOR_MAGIC_CIRCLE : hit_armor(region),before,hp);
    }
#endif
    step_phase(hp, maximum, now);
}

static bool consume_collision_query(uint32_t type,const float *position)
{
    if (terrain_probe_blast && type==terrain_probe_blast) {terrain_query_contact(position);return true;}
    if (flight_blast && type==flight_blast) {flight_contact(position);return true;}
    if (motion_probe_blast && type==motion_probe_blast) {motion_probe_contact(position);return true;}
    return false;
}

static uint64_t request_explosion(void *queue, const float *position, uint32_t type, uint32_t source,
                                  uint32_t attacker, uint64_t creditor, uint64_t s7, uint64_t s8,
                                  uint64_t s9, uint64_t s10, uint64_t s11, uint64_t s12, uint64_t s13,
                                  uint64_t s14, uint64_t s15)
{
    if (!initialization_committed || !runtime_core_ready)
        return original_request_explosion(queue,position,type,source,attacker,creditor,s7,s8,s9,s10,s11,s12,s13,s14,s15);
    if (consume_collision_query(type,position)) return 0;
    if (meteor_probe_blast && type==meteor_probe_blast) {
        meteor_probe_contact(position);
        return 0;
    }
    const bool owned = boss.entity != INVALID_ENTITY && boss.network != INVALID_NETWORK &&
                       boss.network != UINT32_MAX && (attacker == boss.network || source == boss.network);
    if (owned && (type == HF_EXPLOSION_JET_CHAMPION_GRENADE_HE_DETONATION ||
                  type == HF_EXPLOSION_JET_CHAMPION_BEHAVIOR)) {
        PW_LOG(api, owner, "Boss donor explosion %u suppressed", type);
        return 0;
    }
    return original_request_explosion(queue, position, type, source, attacker, creditor,
                                      s7, s8, s9, s10, s11, s12, s13, s14, s15);
}


#if !PATCHOULI_PLAYER
static HfFn_InitHitInfo native_hit_original;

static void trace_native_hit(uint64_t context, void *hit, uint32_t kind, uint32_t arg,
                                     uint64_t s5, void *source, uint64_t s7)
{
    native_hit_original(context,hit,kind,arg,s5,source,s7);
    if (!initialization_committed || !runtime_core_ready || !hit || kind!=0 || !combat_epoch) return;
    uint32_t target=0,zone_id=0;
    if (!read_value(hit,0x20,&target,4) || (target!=boss.entity && target!=(uint32_t)familiar_entity) ||
        !read_value(hit,0x7c,&zone_id,4) || !seal_hit_name(target!=boss.entity,zone_id)) return;
    static _Thread_local ULONGLONG next[2];
    const unsigned slot=target==boss.entity ? OBS_BOSS : OBS_FAMILIAR;
    const ULONGLONG now=GetTickCount64();
    if (now>=next[slot]) {
        next[slot]=now+350u;
        PW_LOG(api, owner,"[HIT-ZONE] stage=contact entity=%08x seal=1 zone_id=%08x",target,zone_id);
    }
}
#endif

static uint64_t start_ability(void *manager, uint32_t entity, uint32_t ability, uint32_t mode,
                              float speed, uint64_t s6, uint64_t s7)
{
    if (!initialization_committed || !runtime_core_ready) return original_start_ability(manager,entity,ability,mode,speed,s6,s7);
    /* This range contains the Elevated Overseer casts seen in the 0.2.0 session. */
    if (ability >= 1733u && ability <= 1751u && (entity == boss.entity || matches_boss(entity))) {
        PW_LOG(api, owner, "Boss donor ability %u suppressed, mode %u", ability, mode);
        return 0;
    }
    return original_start_ability(manager, entity, ability, mode, speed, s6, s7);
}

static void realize_pellet(void *manager, uint32_t index, uint32_t type, const uint8_t *transform,
                           uint32_t shooter, float s6, uint32_t s7, uint8_t s8, float s9, float s10,
                           float s11, uint8_t s12)
{
    if (!initialization_committed || !runtime_core_ready) {
        original_pellet(manager,index,type,transform,shooter,s6,s7,s8,s9,s10,s11,s12);return;
    }
    if (shooter == INVALID_ENTITY || (shooter != boss.entity && (type != NATIVE_BOLT || !matches_boss(shooter)))) {
        original_pellet(manager, index, type, transform, shooter, s6, s7, s8, s9, s10, s11, s12);
        return;
    }
#if !PATCHOULI_PLAYER
    if (!boss.stock_pellet_logged) {
        boss.stock_pellet_logged = true;
        PW_LOG(api, owner, "Boss stock weapon pellet suppressed, projectile %u", type);
    }
#endif
}

static void casting_origin(const float position[3], const float aim[3], float lateral, float front,
                           float height, float origin[3])
{
    const float dx = aim[0] - position[0], dy = aim[1] - position[1];
    const float distance = fmaxf(hypotf(dx, dy), 0.01f);
    origin[0] = position[0] + (dx * front - dy * lateral) / distance;
    origin[1] = position[1] + (dy * front + dx * lateral) / distance;
    origin[2] = position[2] + height;
}

static bool visual_world_active(const void *world)
{
    if (!world) return false;
    const HfEngineCore *core=hf_global_EngineCore(owner);
    uint32_t count=0;void *worlds=NULL;
    if (!read_value(core,offsetof(HfEngineCore,world_count),&count,4) || count>64 ||
        !read_value(core,offsetof(HfEngineCore,worlds),&worlds,sizeof worlds) || !worlds) return false;
    for (uint32_t i=0;i<count;++i) {
        void *current=NULL;
        if (read_value(worlds,i*sizeof current,&current,sizeof current) && current==world) return true;
    }
    return false;
}

static void remove_visual_unit(uint32_t handle, HfRef resource)
{
    if (!handle || !unit_from_handle || !unit_resource_name) return;
    void *object = unit_from_handle(handle), *world = NULL, *vtable = NULL, *destroy_state = NULL;
    if (!object || !read_value(object, 0x18, &world, sizeof world) || !visual_world_active(world) ||
        unit_resource_name(handle) != resource ||
        !read_value(object, 0, &vtable, sizeof vtable) ||
        !read_value(vtable, 0x1B0, &destroy_state, sizeof destroy_state)) return;
    /* Hide immediately even when destruction is deferred. Never leave a
     * detached summon circle visible because one destruction entry is absent. */
    if (set_visibility) set_visibility(handle,0,0);
    if (destroy_state) {
        if (queue_world_unit_destroy) queue_world_unit_destroy(world, &handle, 1);
    } else if (destroy_world_unit) destroy_world_unit(world, object);
#if !PATCHOULI_PLAYER
    metric_visual_retire(handle);
#endif
}

static void remove_seal(void)
{
    remove_visual_unit(seal_unit, displayed_seal_resource);
    seal_unit = 0;
}

static void *boss_world(void)
{
    if (!unit_from_handle || !unit_resource_name) return NULL;
    const uint32_t unit = entity_unit(boss.entity);
    if (!unit || unit_resource_name(unit) != unit_resource) return NULL;
    void *world = NULL;
    return read_value(unit_from_handle(unit), 0x18, &world, sizeof world) ? world : NULL;
}

#include "encounter_sky.h"

static uint32_t spawn_visual(void *world, HfRef resource, const float pose[16])
{
    if (!spawn_world_unit || !visual_world_active(world)) return 0;
    const HfRef unnamed = 0;
    void *object = spawn_world_unit(world, &resource, &unnamed, pose, 0, 0, 1, 0);
    uint32_t handle = 0;
    if (!read_value(object,8,&handle,sizeof handle) || !handle) return 0;
    if (!metric_visual_add(handle,world,resource)) {
        PW_LOG(api, owner,"[VISUAL-LIMIT] ownership registry full; retiring new visual");remove_visual_unit(handle,resource);return 0;
    }
    return handle;
}

static void oriented_pose(const float position[3], const float forward[3], float scale, float pose[16])
{
    const float length = hypotf(forward[0], forward[1]);
    const float x = length > 0.01f ? forward[1] / length : 1.0f;
    const float y = length > 0.01f ? -forward[0] / length : 0.0f;
    const float matrix[16] = {x*scale,y*scale,0,0,
                               forward[0]*scale,forward[1]*scale,forward[2]*scale,0,
                               y*forward[2]*scale,-x*forward[2]*scale,(x*forward[1]-y*forward[0])*scale,0,
                               position[0],position[1],position[2],1};
    memcpy(pose, matrix, sizeof matrix);
}

static void retire_native_shield(void)
{
    const uint32_t entity=(uint32_t)InterlockedExchange(&phase_shield_entity,0);
    NativeIdentity identity;
    if (native_identity(entity,phase_shield_resource,phase_shield_network,phase_shield_unit,phase_shield_world,&identity)) {
        retired_shield_entity=identity.entity;retired_shield_unit=identity.unit;
        retired_shield_network=identity.network;retired_shield_world=identity.world;
        remove_native_identity(&identity);
    }
    phase_shield_unit=phase_shield_network=0;phase_shield_world=NULL;
    shield_has_native_body=false;native_shield_health_seen=-1;
    shield_map_slot=UINT32_MAX;native_shield_deadline=native_shield_next_probe=0;
}
static void fail_native_shield(ULONGLONG now,const char *reason)
{
    PW_LOG(api, owner,"[SHIELD-FAULT] %s; clearing unverified shield state",reason);
    retire_native_shield();boss.shield=0;note_shield_broken(now);
}

static bool native_shield_state(uint32_t entity, float *health, bool *broken)
{
    const HfShieldManager *manager = hf_global_ShieldManager(owner);
    const uint32_t (*map)[2];
    const void *rows,*bindings,*live;
    uint32_t capacity;
    if (!shield_record || !read_value(manager,offsetof(HfShieldManager,map),&map,sizeof map) || !map ||
        !read_value(manager,offsetof(HfShieldManager,capacity),&capacity,sizeof capacity) ||
        capacity > 65536 || !capacity ||
        !read_value(manager,offsetof(HfShieldManager,rows),&rows,sizeof rows) || !rows ||
        !read_value(manager,offsetof(HfShieldManager,bindings),&bindings,sizeof bindings) || !bindings ||
        !read_value(manager,offsetof(HfShieldManager,live),&live,sizeof live) || !live) return false;
    uint32_t pair[2];
    if (shield_map_slot >= capacity || !read_value(map,(size_t)shield_map_slot*sizeof pair,pair,sizeof pair) ||
        pair[0] != entity || pair[1] >= capacity) {
        shield_map_slot = UINT32_MAX;
        for (uint32_t i=0; i<capacity && shield_map_slot==UINT32_MAX; i+=64u) {
            uint32_t entries[64][2];
            const uint32_t count = capacity-i < 64u ? capacity-i : 64u;
            if (!read_value(map,(size_t)i*sizeof pair,entries,(size_t)count*sizeof pair)) return false;
            for (uint32_t j=0; j<count; ++j) {
                if (entries[j][0] != entity || entries[j][1] >= capacity) continue;
                memcpy(pair,entries[j],sizeof pair);
                shield_map_slot = i+j;
                break;
            }
        }
        if (shield_map_slot == UINT32_MAX) return false;
    }
    const uint32_t index = pair[1];
    void *binding;
    uint32_t body;
    uint8_t is_broken;
    float radius, durability;
    if (!read_value(bindings,(size_t)index*sizeof binding,&binding,sizeof binding) || !binding) return false;
    const HfShield *record = (const HfShield *)shield_record(binding);
    const float shield_native_capacity=phase_shield_max(boss.phase)/shield_damage_scale;
    if (!read_value(record,offsetof(HfShield,radius),&radius,sizeof radius) || radius < .1f ||
        !read_value(record,offsetof(HfShield,durability),&durability,sizeof durability) ||
        fabsf(durability-shield_native_capacity) > 1.0f ||
        !read_value(live,(size_t)index*0x14u+2,&is_broken,sizeof is_broken) || is_broken > 1 ||
        !read_value(live,(size_t)index*0x14u+4,health,sizeof *health) || !isfinite(*health) ||
        (!is_broken && (*health < 0.0f || (*health > 0.0f && *health < .00001f))) ||
        *health > shield_native_capacity+1.0f) return false;
    *broken = is_broken != 0;
    return read_value(rows,(size_t)index*0x88u,&body,sizeof body) && body && (body & 0xFFFFFFu) != 0xFFFFFFu;
}

static bool configure_private_shield(HfShield *shield, float capacity, uint32_t carrier_node)
{
    uint8_t *record = (uint8_t *)shield;
    uint32_t anchor, model_shape, shape, receiver;
    memcpy(&anchor, record + SHIELD_NODE, sizeof anchor);
    memcpy(&model_shape, record + SHIELD_MODEL_SHAPE, sizeof model_shape);
    memcpy(&shape, record + SHIELD_SHAPE, sizeof shape);
    memcpy(&receiver, record + SHIELD_HIT_EFFECT, sizeof receiver);
    if ((anchor != 0x1D769877u && anchor != carrier_node && anchor != 0x4A182741u) || model_shape || shape ||
        receiver != 7 || record[SHIELD_SPECIAL_MODE]) return false;

    /* 655346..65536A: native initial enabled = delay(+B0)<=0 && !offline(+AC).
     * Harvester AI normally enables it; this private carrier has no AI. Root
     * exists on every streamed carrier and is positioned at shield_center. */
    const uint32_t root=0x4A182741u;
    const float zero=0;
    memcpy(record+SHIELD_NODE,&root,4);
    record[0xAC]=0;
    memcpy(record+0xB0,&zero,4);
    shield->radius = shield_radius;
    shield->durability = capacity;
    shield->recharge_delay=0;
    shield->broken_recharge_delay=0;
    shield->recharge_rate=capacity*4.0f;

    return true;
}

static void try_native_shield(ULONGLONG now)
{
    if (phase_shield_entity || shield_native_spawn_attempted) return;
    if (!phase_shield_resource || !request_entity_spawn || !remove_entity || !shield_record ||
        !can_get_resource || !api->component_record) {
        shield_native_spawn_attempted = true;
        return;
    }
    if (native_retirement_live(retired_shield_entity,phase_shield_resource,retired_shield_network,retired_shield_unit,retired_shield_world)) return;
    retired_shield_entity=retired_shield_unit=retired_shield_network=0;retired_shield_world=NULL;
    const uintptr_t unit_row = api->component_record("UnitComponentData",phase_shield_resource,NULL);
    uint32_t shield_stride=0;
    const uintptr_t shield_row = api->component_record("ShieldComponentData",phase_shield_resource,&shield_stride);
    const uintptr_t carrier_shield = api->component_record("ShieldComponentData",UINT64_C(0x965EAE5A51ACDD4A),NULL);
    uint32_t carrier_node=0x1D769877u; /* Native Harvester shield anchor. */
    if (carrier_shield && !read_value((void *)carrier_shield,SHIELD_NODE,&carrier_node,sizeof carrier_node)) return;
    HfRef unit_name = UINT64_C(0x965EAE5A51ACDD4A);
    HfShield shield;
    const float capacity=phase_shield_max(boss.phase)/shield_damage_scale;
    if ((unit_row && !read_value((void *)unit_row,0,&unit_name,sizeof unit_name)) ||
        shield_row==carrier_shield || shield_stride != sizeof shield ||
        !read_value((void *)shield_row,0,&shield,sizeof shield) ||
        !isfinite(shield.radius) || !configure_private_shield(&shield,capacity,carrier_node)) {
        shield_native_spawn_attempted = true;
        PW_LOG(api, owner,"Boss shield refused unexpected Harvester sphere record (stride %u)",shield_stride);
        return;
    }
    if (unit_name && !can_get_resource(UNIT_RESOURCE_TYPE,unit_name)) {
        if (!shield_load_requested) {
            HfRef package = 0;
            const uintptr_t package_row = api->component_record("LoadoutPackageComponentData",UINT64_C(0x965EAE5A51ACDD4A),NULL);
            int requested=0;
            if (read_value((void *)package_row,offsetof(HfLoadoutPackage,package),&package,sizeof package) &&
                package && api->load_package) requested=api->load_package(owner,package);
            PW_LOG(api, owner,"Boss native shield gated by native Harvester carrier unit %016llx, package %016llx, request %d",
                     (unsigned long long)unit_name,(unsigned long long)package,requested);
            shield_load_requested = true;
        }
        return;
    }
    if (!record_write_verified(shield_row,&shield,sizeof shield)) {
        shield_native_spawn_attempted=true;
        PW_LOG(api, owner,"Boss native shield durability write rejected");
        return;
    }
    const float pose[16] = {1,0,0,0,0,1,0,0,0,0,1,0,shield_center[0],shield_center[1],shield_center[2],1};
    memset(shield_spawn_context,0,sizeof shield_spawn_context);
    _Alignas(16) uint8_t spawn[0x58] = {1};
    const uint32_t network = INVALID_NETWORK;
    void *context = shield_spawn_context;
    memcpy(spawn+4,&network,sizeof network);
    memcpy(spawn+8,pose,sizeof pose);
    memcpy(spawn+0x48,&context,sizeof context);
    uint32_t result = 0;
    shield_native_spawn_attempted = true;
    request_entity_spawn(&result,phase_shield_resource,spawn);
    if (!result || result == INVALID_ENTITY) {
        PW_LOG(api, owner,"Boss native shield entity spawn rejected");
        return;
    }
    InterlockedExchange(&phase_shield_entity,(LONG)result);
    phase_shield_world=boss_world();phase_shield_unit=phase_shield_network=0;
    native_shield_deadline = now + 6000u;
    PW_LOG(api, owner,"Boss phase %u Harvester sphere requested %08x, receiver 7, charge %.1f",boss.phase,result,capacity);
}

static void remove_phase_shield(void)
{
    retire_native_shield();
    shield_native_spawn_attempted = false;
    remove_visual_unit(shield_visual_unit, HARVESTER_BUBBLE);
    shield_visual_unit = 0;
    shield_visual_retry = 0;
    for (unsigned i = 0; i < SHIELD_FLASH_LIMIT; ++i) {
        remove_visual_unit(shield_flashes[i].unit, shield_impact_resource);
        shield_flashes[i].unit = 0;
    }
    shield_impact_pending = false;
    shield_next_flash = 0;
}

static void shield_surface(const float direction[3], float position[3])
{
    for (unsigned axis = 0; axis < 3; ++axis)
        position[axis] = shield_center[axis] + direction[axis] * (shield_radius + 0.08f);
}

static void draw_shield_hits(void *world, ULONGLONG now)
{
    /* Custom shield hit flashes removed: keep only the native shield shell. */
    (void)world; (void)now;
    return;
    if (!set_local_position || !set_local_scale) return;
    for (unsigned i = 0; i < SHIELD_FLASH_LIMIT; ++i) {
        if (!shield_flashes[i].unit) continue;
        const float age = (float)(now - shield_flashes[i].start) / 290.0f;
        if (age >= 1.0f) {
            remove_visual_unit(shield_flashes[i].unit, shield_impact_resource);
            shield_flashes[i].unit = 0;
        } else {
            float surface[3];
            shield_surface(shield_flashes[i].direction, surface);
            const float radius = 0.26f + 0.87f * age;
            const float scale[3] = {radius,radius,radius};
            set_local_position(shield_flashes[i].unit, 0, surface);
            set_local_scale(shield_flashes[i].unit, 0, scale);
        }
    }
    if (!shield_impact_pending) return;
    shield_impact_pending = false;
    if (!can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE, shield_impact_resource)) return;
    for (unsigned i = 0; i < SHIELD_FLASH_LIMIT; ++i) {
        if (shield_flashes[i].unit) continue;
        float surface[3], pose[16];
        shield_surface(shield_impact_direction, surface);
        oriented_pose(surface, shield_impact_direction, 0.26f, pose);
        shield_flashes[i].unit = spawn_visual(world, shield_impact_resource, pose);
        shield_flashes[i].start = now;
        memcpy(shield_flashes[i].direction, shield_impact_direction, sizeof shield_impact_direction);
        break;
    }
}

static void show_phase_shield_globe(void *world, const float center[3], int32_t shield, ULONGLONG now)
{
    if (shield > 0 && !shield_visual_unit && world && can_get_resource && now >= shield_visual_retry &&
        can_get_resource(UNIT_RESOURCE_TYPE,HARVESTER_BUBBLE)) {
        const float r = shield_radius;
        const float pose[16] = {r,0,0,0,0,r,0,0,0,0,r,0,center[0],center[1],center[2],1};
        shield_visual_retry = now + 500u;
        shield_visual_unit = spawn_visual(world,HARVESTER_BUBBLE,pose);
        if (shield_visual_unit && set_visibility) set_visibility(shield_visual_unit,1,0);
    }
    if (shield_visual_unit && shield <= 0) {
        remove_visual_unit(shield_visual_unit,HARVESTER_BUBBLE);
        shield_visual_unit = 0;
    }
    if (shield_visual_unit && set_local_position) set_local_position(shield_visual_unit,0,center);
}

static void disable_shield_carrier_body(uint32_t unit)
{
    if (!actor_by_name || !enable_unit_actors) return;
    static const uint32_t names[]={0xCABC21D4u,0xECF00ED4u,0xDF038F71u,0x84FFDD57u,0xC7134A8Cu,0xEE8B6459u,0x2434F4A4u,0x29CA953Eu,0xCD871CA9u,0x0410BAC8u,0xF2931585u,0x599C3F71u,0xA7E3257Eu,0x37236374u,0x7394DD4Eu,0xD48608A6u,0x764E448Du,0x1FCFCAE3u,0xCEC2D2EAu,0x0143255Au,0x4BCA1F07u,0xB875A8C9u,0x470CF2C5u,0x8FFB63DBu,0x43A3844Eu,0x9EE677A7u,0x285484CEu,0xB7FF9CB7u,0xFBB9EB3Du,0x918BC99Fu,0x53DB7FABu,0x58A98E8Au,0x9212FDD7u,0x251FE443u,0xF8720BF5u,0x105602E6u,0x3D43B4B1u};
    uint32_t actors[sizeof names/sizeof names[0]],count=0;
    for (unsigned i=0;i<sizeof names/sizeof names[0];++i) {
        uint32_t actor=actor_by_name(unit,names[i],NULL);
        if (actor && actor!=UINT32_MAX) actors[count++]=actor;
    }
    if (count) enable_unit_actors(actors,count,0);
}

static void update_phase_shield(void *world, const float position[3], ULONGLONG now)
{
    if (shield_phase != boss.phase) {
        const bool pending = shield_impact_pending;
        remove_phase_shield();
        shield_impact_pending = pending;
        shield_phase = boss.phase;
    }
    memcpy(shield_center, position, sizeof shield_center);
    shield_center[2] += 1.98f;
    for (unsigned i = 0; i < 3; ++i) {
        LONG coordinate;
        memcpy(&coordinate,&shield_center[i],sizeof coordinate);
        InterlockedExchange(&shield_motion_point[i],coordinate);
    }
    if (boss.phase == 4 && boss.shield == 0 && boss.shield_recover_at && now >= boss.shield_recover_at) {
        remove_phase_shield();
        boss.shield = PHASE_SHIELD;
        boss.shield_recover_at = 0;
#if !PATCHOULI_PLAYER
        shield_hit_logged = false;
#endif
        PW_LOG(api, owner,"Boss phase 4 shield reactivated at %u HP after break",PHASE_SHIELD);
    }
    if (phase_shield_entity && !boss.shield) retire_native_shield();
    if (boss.shield > 0 && world) try_native_shield(now);
    if (phase_shield_entity) {
        const uint32_t entity = (uint32_t)phase_shield_entity;
        NativeIdentity identity;
        if (!native_identity(entity,phase_shield_resource,phase_shield_network,0,phase_shield_world,&identity)) {
            if (now>=native_shield_deadline) fail_native_shield(now,"entity/unit/network/world binding unavailable");
            show_phase_shield_globe(world,shield_center,0,now);
            draw_shield_hits(world,now);
            return;
        }
        const uint32_t unit=identity.unit;
        if (phase_shield_unit && phase_shield_unit!=unit && unit_from_handle(phase_shield_unit)) return;
        phase_shield_unit=unit;phase_shield_network=identity.network;phase_shield_world=identity.world;
        if (unit && set_local_position) {
            if (set_visibility) set_visibility(unit,0,1);
            /* Retire the donor body's actors while its shield remains a
             * separate native Havok sphere. Align that sphere's named anchor. */
            disable_shield_carrier_body(unit);
            set_local_position(unit,0,shield_center);
            if (original_update_unit && unit_from_handle) {
                void *object = unit_from_handle(unit), *entity_world;
                if (read_value(object,0x18,&entity_world,sizeof entity_world) && entity_world == world)
                    original_update_unit(world,object);
            }
        }
        float native_health;
        bool broken;
        const bool probe = shield_has_native_body || now >= native_shield_next_probe;
        if (probe) native_shield_next_probe = now + 70u;
        if (probe && native_shield_state(entity,&native_health,&broken)) {
            if (!shield_has_native_body && (broken || native_health<phase_shield_max(boss.phase)/shield_damage_scale*.99f)) {
                if (now >= native_shield_deadline) {
                    retire_native_shield();
                    boss.shield=0;
                    note_shield_broken(now);
                    PW_LOG(api, owner,"Boss Harvester shield carrier node did not initialize a live body");
                }
            } else {
            if (!shield_has_native_body) {
                const uintptr_t settings=api->component_record("ShieldComponentData",phase_shield_resource,NULL);
                const float delay=3600,rate=0;
                if (settings) {
                    api->write(settings+offsetof(HfShield,recharge_delay),&delay,sizeof delay);
                    api->write(settings+offsetof(HfShield,broken_recharge_delay),&delay,sizeof delay);
                    api->write(settings+offsetof(HfShield,recharge_rate),&rate,sizeof rate);
                }
                shield_has_native_body = true;
                PW_LOG(api, owner,"Boss phase %u shield is a charged native Havok sphere, entity %08x HP %.1f",boss.phase,entity,native_health);
            }
            const float current = broken ? 0.0f : native_health;
            const int32_t current_hp = (int32_t)lroundf(current * shield_damage_scale);
            if (native_shield_health_seen >= 0 && current < native_shield_health_seen) {
                float source[3];
                if (boss.has_target) {
                    memcpy(source,boss.hover_target,sizeof source);
                    source[2] += 1.15f;
                } else memcpy(source,shield_center,sizeof source);
                flash_shield_towards(source,now);
#if !PATCHOULI_PLAYER
                if (!shield_hit_logged) {
                    PW_LOG(api, owner,"Boss native shield lost %.1f charge, %d effective HP remaining",native_shield_health_seen-current,current_hp);
                    shield_hit_logged=true;
                }
#endif
            }
            boss.shield=current_hp;
            native_shield_health_seen = current;
            if (broken) boss.shield = 0;
            if (!boss.shield) {
                retire_native_shield();
                note_shield_broken(now);
            }
            }
        } else if (now >= native_shield_deadline) {
            PW_LOG(api, owner,"Boss shield initialization failed: entity %08x unit %08x anchor %u map slot %u",
                entity,unit,unit && unit_has_node ? unit_has_node(unit,0x1D769877u) : 0,shield_map_slot);
            fail_native_shield(now,"native live physics body unavailable");
            PW_LOG(api, owner,"Boss shield entity did not acquire a live physics body");
        }
    }
    show_phase_shield_globe(world,shield_center,shield_has_native_body ? boss.shield : 0,now);
    draw_shield_hits(world, now);
}

enum { STONE_BURST_MS = 510 };

static void update_stone_bursts(ULONGLONG now, bool clear)
{
    for (unsigned i = 0; i < sizeof stone_bursts / sizeof stone_bursts[0]; ++i) {
        const uint32_t unit = stone_bursts[i].unit;
        if (!unit) continue;
        const HfRef resource = stone_bursts[i].resource;
        /* Exit bursts outlive the encounter. Neither recycled unit handles
         * nor a returning world may receive a scale or destruction request. */
        if (stone_bursts[i].exit_world) {
            void *world=NULL;
            if (!unit_from_handle || !unit_resource_name || !stone_bursts[i].exit_object ||
                !visual_world_active(stone_bursts[i].exit_world) ||
                unit_from_handle(unit)!=stone_bursts[i].exit_object ||
                !read_value(stone_bursts[i].exit_object,0x18,&world,sizeof world) ||
                world!=stone_bursts[i].exit_world || unit_resource_name(unit)!=resource) {
                stone_bursts[i].unit=0;continue;
            }
        }
        if (clear || now - stone_bursts[i].start >= STONE_BURST_MS) {
            remove_visual_unit(unit, resource);
            stone_bursts[i].unit = 0;
        } else if (set_local_scale && unit_from_handle(unit) && unit_resource_name(unit) == resource) {
            const float t = (float)(now - stone_bursts[i].start) / STONE_BURST_MS;
            const float rim = 0.25f + (stone_bursts[i].radius - 0.25f) * t * (2.0f - t);
            const float scale[3] = {rim, rim, rim};
            set_local_scale(unit, 0, scale);
        }
    }
}

static void emit_arcane_burst_in(void *exit_world,const float origin[3], HfRef resource, float radius, ULONGLONG now)
{
    if (!can_get_resource || !spawn_world_unit || !unit_from_handle || !unit_resource_name ||
        !queue_world_unit_destroy || !destroy_world_unit) return;
    const HfRef unnamed = 0;
    if (!can_get_resource(UNIT_RESOURCE_TYPE, resource)) return;
    unsigned slot = 0;
    const unsigned slots = sizeof stone_bursts / sizeof stone_bursts[0];
    while (slot < slots && stone_bursts[slot].unit) ++slot;
    if (slot == slots) return;
    void *world = exit_world;
    if (!world) {
        const uint32_t parent=entity_unit(boss.entity);
        if (!parent || !read_value(unit_from_handle(parent), 0x18, &world, sizeof world) || !world) return;
    } else if (!visual_world_active(world)) return;
    const float initial_scale = set_local_scale ? 0.25f : radius * .48f;
    const float pose[16] = {initial_scale,0,0,0, 0,initial_scale,0,0, 0,0,initial_scale,0,
                            origin[0],origin[1],origin[2],1};
    void *object = spawn_world_unit(world, &resource, &unnamed, pose, 0, 0, 1, 0);
    uint32_t unit = 0;
    if (!read_value(object, 8, &unit, sizeof unit) || !unit) return;
    stone_bursts[slot].unit = unit;
    stone_bursts[slot].resource = resource;
    stone_bursts[slot].start = now;
    stone_bursts[slot].radius = radius;
    stone_bursts[slot].exit_world=exit_world;
    stone_bursts[slot].exit_object=exit_world ? object : NULL;
}

static void emit_arcane_burst(const float origin[3], HfRef resource, float radius, ULONGLONG now)
{
    emit_arcane_burst_in(NULL,origin,resource,radius,now);
}

static void emit_element_burst(const float origin[3], unsigned element, ULONGLONG now)
{
    emit_arcane_burst(origin, stone_burst_resources[element], 6.8f, now);
}

static bool moon_spell(void)
{
    return boss.phase==2 || (boss.phase==3 && familiar_defeated && (boss.spell_sequence-1u)%4u==0);
}

static void move_cast_seal(const float position[3])
{
    float *center=boss.spell_seal_center;
    center[0]=position[0]-sinf(boss.heading)*2.6f;
    center[1]=position[1]+cosf(boss.heading)*2.6f;
    center[2]=position[2]+2.0f;
    if (seal_unit && set_local_position && unit_from_handle && unit_from_handle(seal_unit) &&
        unit_resource_name && unit_resource_name(seal_unit)==displayed_seal_resource)
        set_local_position(seal_unit,0,center);
}

static void draw_seal(const float position[3], ULONGLONG now, const PhaseTuning *tuning)
{
    const HfRef resource = boss.phase == 4 ? stone_resource : seal_resource;
    const float dx = -sinf(boss.heading), dy = cosf(boss.heading);
    remove_seal();
    move_cast_seal(position);
    const float *center = boss.spell_seal_center;
    if (!can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE, resource) ||
        !can_get_resource(MATERIAL_RESOURCE_TYPE, seal_material)) return;
    const float scale = boss.phase == 4 ? 1.8f : 1.35f;
    const float pose[16] = {dy * scale, -dx * scale, 0, 0, dx * scale, dy * scale, 0, 0,
                            0, 0, scale, 0, center[0], center[1], center[2], 1};
    seal_unit = spawn_visual(boss_world(), resource, pose);
    if (seal_unit) {
        displayed_seal_resource = resource;
        seal_until = now + tuning->windup + (tuning->waves - 1u) * tuning->wave_interval + 210u;
    }
}

static uint32_t ground_visual(HfRef resource, const float world_pos[3], float scale, bool upright)
{
    if (!spawn_world_unit || !can_get_resource || !unit_from_handle || !resource ||
        !can_get_resource(UNIT_RESOURCE_TYPE, resource)) return 0;
    const uint32_t unit = entity_unit(boss.entity);
    void *world = NULL;
    if (!unit || !read_value(unit_from_handle(unit), 0x18, &world, sizeof world) || !world) return 0;
    float pose[16] = {scale,0,0,0, 0,scale,0,0, 0,0,scale,0, world_pos[0],world_pos[1],world_pos[2],1};
    if (!upright) {
        pose[5] = pose[10] = 0;
        pose[6] = -scale;
        pose[9] = scale;
    }
    return spawn_visual(world,resource,pose);
}

static void tick_entrances(ULONGLONG now, bool clear)
{
    for (unsigned i=0;i<2;++i) {
        EntranceEffect *entry=&entrances[i];
        if (!entry->entity) continue;
        if (clear || now-entry->start>=2100u) {
            for (unsigned ring=0;ring<2;++ring) remove_visual_unit(entry->ring[ring],finale_seal_resource);
            remove_visual_unit(entry->pillar,entrance_pillar_resource);
            *entry=(EntranceEffect){0};
            continue;
        }
        float base[3];
        if (!entity_position(entry->entity,base)) continue;
        const float height=i ? 5.15f : 4.8f;
        void *world=boss_world();
        base[2]-=.35f;
        if (!entry->pillar) {
            const float pose[16]={1,0,0,0,0,1,0,0,0,0,height,0,base[0],base[1],base[2],1};
            if (can_get_resource && can_get_resource(UNIT_RESOURCE_TYPE,entrance_pillar_resource))
                entry->pillar=spawn_visual(world,entrance_pillar_resource,pose);
        }
        for (unsigned side=0;side<2;++side) {
            const float center[3]={base[0],base[1],base[2]+side*height};
            if (!entry->ring[side]) entry->ring[side]=ground_visual(finale_seal_resource,center,2.75f,true);
            const float angle=(side ? 1.0f : -1.0f)*(float)(now-entry->start)*.0013f;
            _Alignas(16) const float rotation[4]={0,0,sinf(angle*.5f),cosf(angle*.5f)};
            if (entry->ring[side] && set_local_rotation) set_local_rotation(entry->ring[side],0,rotation);
            if (entry->ring[side] && set_local_position) set_local_position(entry->ring[side],0,center);
        }
        if (entry->pillar && set_local_position) set_local_position(entry->pillar,0,base);
    }
}

static void spawn_finale_flash(const float floor[3],ULONGLONG now)
{
    remove_visual_unit(flash_unit,finale_flash_resource);
    const float origin[3]={floor[0],floor[1],floor[2]+.38f};
    flash_unit=ground_visual(finale_flash_resource,origin,.9f,true);
    flash_started=now;
}

static bool prepare_finale_blast(void)
{
    if (finale_blast_ready) return true;
    const uintptr_t damage = api->damage_row(finale_blast_damage);
    const uintptr_t blast = api->explosion_row(finale_blast);
    HfDamageInfo settings;
    HfExplosionSettings explosion;
    if (!read_value((const void *)damage, 0, &settings, sizeof settings) ||
        !read_value((const void *)blast, 0, &explosion, sizeof explosion) ||
        settings.id != finale_blast_damage || explosion.damage != finale_blast_damage ||
        explosion.shrapnel_count) return false;

    const uint32_t original_push = settings.push_force;
    const uint32_t demolition = settings.demolition;
    settings.standard_damage = settings.durable_damage = 0;
    settings.push_force = (uint32_t)(((uint64_t)original_push + 2) / 5);
    if (settings.stagger<80) settings.stagger=80;
    settings.status_1_type = settings.status_2_type = settings.status_3_type = settings.status_4_type = 0;
    settings.status_1_strength = settings.status_2_strength = settings.status_3_strength = settings.status_4_strength = 0;
    const float shockwave=50.0f;
    if (api->write(blast+offsetof(HfExplosionSettings,shockwave_radius),&shockwave,sizeof shockwave) ||
        api->write(damage, &settings, sizeof settings)) return false;
    HfDamageInfo verified;
    if (!read_value((const void *)damage, 0, &verified, sizeof verified) ||
        memcmp(&verified, &settings, sizeof settings)) return false;
    finale_blast_ready = true;
    PW_LOG(api, owner, "Boss Hellbomb %u: zero health damage, native push %u -> %u, demolition %u",
             finale_blast, original_push, settings.push_force, demolition);
    return true;
}

static void finish_meteor_warning(const float point[3]);

static void moon_impact(HfMod *mod, const HfExplosionEvent *event, void *user)
{
    (void)mod;
    (void)user;
    if (!event->type || (event->type != impact_blasts[0] && event->type != impact_blasts[1]) || boss.entity == INVALID_ENTITY) return;
#if !PATCHOULI_PLAYER
    if (last_spell.start && finale_owner() && encounter_point_valid(event->position)) {
        /* HF_ON_EXPLOSION reports a native request, not confirmed damage.
         * There is no projectile ticket on this event. Do not guess a batch. */
        if (event->type==impact_blasts[0]) ++last_spell.impacts;
        PW_LOG(api, owner,"[FINALE-IMPACT] epoch=%u tick=%llu type=%s source=%08x owner=%08x pos=%.3f,%.3f,%.3f",
            combat_epoch,(unsigned long long)GetTickCount64(),event->type==impact_blasts[0]?"moon":"meteor",
            event->source,event->owner,event->position[0],event->position[1],event->position[2]);
    }
#endif
    if (event->type==impact_blasts[1]) finish_meteor_warning(event->position);
    for (unsigned i = 0; i < sizeof moon_rings / sizeof moon_rings[0]; ++i) {
        if (moon_rings[i].unit) continue;
        moon_rings[i].unit = ground_visual(moon_ring_resource, event->position, .5f, true);
        moon_rings[i].start = GetTickCount64();
        moon_rings[i].radius = event->type==impact_blasts[1] ? 10.5f : 2.55f;
        break;
    }
}

static void update_moon_rings(ULONGLONG now, bool clear)
{
    for (unsigned i = 0; i < sizeof moon_rings / sizeof moon_rings[0]; ++i) {
        if (!moon_rings[i].unit) continue;
        const ULONGLONG age = now - moon_rings[i].start;
        if (clear || age >= 420u) {
            remove_visual_unit(moon_rings[i].unit, moon_ring_resource);
            moon_rings[i].unit = 0;
        } else if (set_local_scale) {
            const float r = .5f + moon_rings[i].radius * (float)age / 420.0f;
            const float scale[3] = {r,r,r};
            set_local_scale(moon_rings[i].unit, 0, scale);
        }
    }
}

static bool request_finale_blast(const float floor[3])
{
    HfExplosionQueue *queue = hf_global_ExplosionQueue(owner);
    uint32_t count;
    if (!finale_package_resident || !prepare_finale_blast() ||
        !read_value(queue, 0x20, &count, sizeof count) || count >= 256) return false;
    const float point[3] = {floor[0], floor[1], floor[2] + .38f};
    original_request_explosion(queue, point, finale_blast, boss.entity, boss.entity, 0,
                               0, 0, 1, 0, 0, 0, 0, 0, 0);
    return true;
}

static void update_finale_flash(ULONGLONG now)
{
    if (!flash_unit) return;
    const ULONGLONG age=now-flash_started;
    if (age>=1050u) {
        remove_visual_unit(flash_unit,finale_flash_resource);
        flash_unit=0;
    } else if (set_local_scale) {
        const float t=(float)age/1050.0f;
        const float spread=.9f+17.4f*t*(2.0f-t);
        const float scale[3]={spread,spread,.9f+8.2f*t};
        set_local_scale(flash_unit,0,scale);
    }
}

static void clear_finale_warning_rows(void);
static void retire_finale_bomb(FinaleBomb *bomb);

static void clear_finale_visuals(void)
{
    clear_finale_warning_rows();
    remove_visual_unit(flash_unit,finale_flash_resource);
    flash_unit=0;
    remove_visual_unit(last_circle, finale_seal_resource);
    remove_visual_unit(last_beam, finale_beam_resource);
    last_circle = last_beam = 0;
    for (unsigned i = 0; i < FINALE_BOMB_LIMIT; ++i) {
        retire_finale_bomb(&last_spell.barrage[i]);
    }
}

static void sync_finale_bombs(ULONGLONG now);

static void sync_finale(ULONGLONG now)
{
    if (!api->share_get || combat_authority_lost || !combat_epoch || host_simulates_boss()) return;
    FinaleSync sync={0};
    const uint32_t host_now=combat_host_tick(now);
    const bool available=encounter_share_get(owner,finale_share_key,&sync,sizeof sync)==sizeof sync &&
        sync.stage>=1 && sync.stage<=4 && encounter_point_valid(sync.floor);
    /* Expire a stalled stage-one row even if the next transition was lost.
     * Keep the stage number to prevent a delayed packet from replaying it. */
    if (remote_finale_stage==1 && combat_clock_valid &&
        (int32_t)(host_now-remote_finale_tick)>=LAST_BARRAGE_MS &&
        (!available || sync.stage==1)) {
        clear_finale_visuals();return;
    }
    if (!available || sync.stage<remote_finale_stage ||
        (sync.stage>=3 && remote_finale_stage>=3 && sync.stage!=remote_finale_stage)) {
        if (remote_finale_stage==1) sync_finale_bombs(now);
        return;
    }
    if (sync.stage==1 && combat_clock_valid && (int32_t)(host_now-sync.host_tick)>=LAST_BARRAGE_MS) return;
    if (remote_finale_stage!=sync.stage) {
        if (sync.stage==1 || remote_finale_stage==1) clear_finale_visuals();
        remote_finale_stage=sync.stage;remote_finale_tick=sync.host_tick;
        if (sync.stage == 1) {
            music_stream_enter_final();
            InterlockedExchange(&pending_cue,PHASE_CUE);
            pose_signal(6,now);
        } else if (sync.stage == 2 && combat_clock_valid &&
            (uint32_t)(combat_host_tick(now)-sync.host_tick)<600u) push_finale(sync.floor);
        else if (sync.stage == 3 && combat_clock_valid &&
            (uint32_t)(combat_host_tick(now)-sync.host_tick)<1000u) spawn_finale_flash(sync.floor,now);
    }
    if (sync.stage == 1) sync_finale_bombs(now);
    if (sync.stage == 1 && !last_circle) {
        last_circle = ground_visual(finale_seal_resource,sync.floor,9,true);
    } else if (sync.stage >= 2 && !last_beam) {
        last_beam = ground_visual(finale_beam_resource,sync.floor,1,true);
    }
}

/* Layout reviewed against build 25480438. A suffix of the spawn counter
 * selects the slot; the full counter distinguishes different uses of a slot. */
static bool bolt_mesh_position(const HfProjectileSystem *pool, uint32_t counter, const BoltVisual *bolt,
                               float point[3])
{
    if (counter - (bolt->ticket + 1u) >= PROJECTILE_SLOTS) return false;
    const uint32_t slot = bolt->ticket & (PROJECTILE_SLOTS - 1);
    uint16_t flags;
    uint32_t type, entity;
    if (!read_value(pool, PROJECTILE_FLAGS + slot * sizeof flags, &flags, sizeof flags) ||
        !(flags & PROJECTILE_IN_FLIGHT) ||
        !read_value(pool, PROJECTILE_TYPE + slot * sizeof type, &type, sizeof type) || type != bolt->type ||
        !read_value(pool, PROJECTILE_SOURCE + slot * PROJECTILE_SOURCE_STRIDE, &entity, sizeof entity) ||
        entity != bolt->entity ||
        !read_value(pool, PROJECTILE_FLIGHT + slot * PROJECTILE_FLIGHT_STRIDE, point, 3 * sizeof *point)) return false;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(point[axis]) || fabsf(point[axis]) > 100000.0f) return false;
    return true;
}

static void update_bolt_meshes(bool clear)
{
    uint32_t counter = 0;
    uint8_t running = 0;
    if (!bolt_mesh_count) {
        if (clear) bolt_mesh_pool = NULL;
        return;
    }
    const HfProjectileSystem *pool = bolt_mesh_pool;
    clear = clear || !set_local_position || pool != hf_global_ProjectileSystem(owner) ||
            !read_value(pool, offsetof(HfProjectileSystem, running), &running, sizeof running) || running != 1 ||
            !read_value(pool, PROJECTILE_COUNTER, &counter, sizeof counter);
    for (unsigned i = 0; i < bolt_mesh_count;) {
        const BoltVisual *bolt = &bolt_meshes[i];
        float position[3];
        if (!clear && bolt_mesh_position(pool, counter, bolt, position) &&
            unit_from_handle && unit_from_handle(bolt->unit)) {
            set_local_position(bolt->unit, 0, position);
            ++i;
        } else {
            if (!clear && boss.has_target && GetTickCount64()>=boss.blocked_until && bolt->variant == MOON+1) {
                const ElementShot *shot=&element_shots[bolt->ticket & (PROJECTILE_SLOTS-1u)];
                float end[3];
                if (shot->slot.ticket==bolt->ticket && GetTickCount64()-shot->fired < 650u &&
                    read_value(pool, PROJECTILE_FLIGHT+(bolt->ticket&(PROJECTILE_SLOTS-1u))*PROJECTILE_FLIGHT_STRIDE,end,sizeof end) &&
                    horizontal_range(end,boss.hover_target)>6.0f) {
                    boss.blocked_until=GetTickCount64()+1800u;
                    float root[3];
                    if (entity_position(boss.entity,root)) reposition_after_attack(root,GetTickCount64());
                }
            }
            if (!clear) replicate_shot_end(bolt->ticket);
            remove_visual_unit(bolt->unit, bolt_mesh_resources[bolt->variant]);
            bolt_meshes[i] = bolt_meshes[--bolt_mesh_count];
#if !PATCHOULI_PLAYER
            if (!clear && !bolt_end_logged) {
                bolt_end_logged = true;
                PW_LOG(api, owner, "Boss projectile mesh retired with its native flight slot");
            }
#endif
        }
    }
    if (clear) bolt_mesh_pool = NULL;
}


static void tag_element_hit(const HfDamageEvent *hit, ULONGLONG now)
{
    if (hit->kind>1 || hit->amount<=0 || !queue_status || !element_pool ||
        !host_simulates_boss() || !living_avatar(hit->target)) return;
    /* The shot-path match below already ties the hit to one of this boss's
     * rounds. Only demand the network owner when the spawn event carried one;
     * host-only spawns have no network id and used to drop every status. */
    if (boss.network && boss.network < INVALID_NETWORK &&
        hit->dealer!=boss.network && hit->owner!=boss.network &&
        hit->dealer!=boss.entity && hit->owner!=boss.entity) return;
    unsigned player=MAX_BOSS_PLAYERS;
    for (unsigned i=0;i<target_count;++i) if (targets[i].entity==hit->target) {player=i;break;}
    if (player==MAX_BOSS_PLAYERS) return;
    if (status_targets[player]!=hit->target) {
        status_targets[player]=hit->target;
        memset(status_due[player],0,sizeof status_due[player]);
    }
    uint32_t counter;
    if (!read_value(element_pool,PROJECTILE_COUNTER,&counter,sizeof counter)) return;
    unsigned element=ELEMENT_COUNT;
    float best=2.8f;
    const unsigned search=PROJECTILE_SLOTS;
    for (unsigned i=0;i<search;++i) {
        const uint32_t ticket=counter-1u-i;
        const ElementShot *shot=&element_shots[ticket&(PROJECTILE_SLOTS-1u)];
        const unsigned variant=shot->slot.variant;
        if (shot->slot.ticket!=ticket || shot->slot.entity!=boss.entity || !shot->fired ||
            variant>MOON+1 || now<shot->fired) continue;
        const float age=(float)(now-shot->fired)*.001f;
        if (age>round_lifetime[variant]+.13f) continue;
        float end[3];
        for (unsigned j=0;j<3;++j) end[j]=shot->origin[j]+shot->ray[j]*round_speed[variant]*(age+.14f);
        const float distance=bone_segment_distance(hit->position,shot->origin,end);
        const float travelled=hypotf(horizontal_range(hit->position,shot->origin),hit->position[2]-shot->origin[2]);
        const float score=distance+.025f*fabsf(travelled-round_speed[variant]*age);
        if (score<best) {best=score;element=variant;}
    }
    static const uint32_t effects[]={HF_STATUS_FIRE,HF_STATUS_FLAMER_SLOWED,HF_STATUS_GAS_CONFUSION,
                                     HF_STATUS_STUN_SMALL,HF_STATUS_FLAMER_SLOWED};
    if (element>=ELEMENT_COUNT || now<status_due[player][element]) return;
    uint32_t queued;
    const HfCombatQueues *queues=hf_global_CombatQueues(owner);
    if (!read_value(queues,offsetof(HfCombatQueues,status_count),&queued,sizeof queued) || queued>=4080) return;
    status_due[player][element]=now+(element==METAL ? 4500u : 2700u);
    status_until[player][element]=now+(element==METAL ? 650u : 2400u);
    queue_status(NULL,effects[element],hit->target,100.0f,boss.entity,0);
    PW_LOG(api, owner,"Boss elemental hit: status %u on %08x",effects[element],hit->target);
}

static void fire_round(void *system, uint32_t type, const float origin[3], const float ray[3])
{
    if (!type) return;
    unsigned variant = 0;
    while (variant <= MOON && spell_bolts[variant] != type) ++variant;
    if (type==impact_bolts[0]) variant=MOON;
    if (type==impact_bolts[1]) variant=MOON+3;
    uint32_t before = 0, after = 0;
    const bool follow=bolt_pool_verified && read_value(system,PROJECTILE_COUNTER,&before,sizeof before);
    fire_projectile(system, type, origin, ray, boss.entity, 0, 0);
    if (!follow || !read_value(system, PROJECTILE_COUNTER, &after, sizeof after)) return;
    const uint32_t advance = after - before;
    if (!advance || advance > PROJECTILE_SLOTS) return;
    BoltVisual bolt = {.ticket=after-1, .type=type, .entity=boss.entity, .variant=variant};
    float position[3], pose[16];
    if (!bolt_mesh_position(system, after, &bolt, position) ||
        hypotf(horizontal_range(origin,position),origin[2]-position[2]) > 2.0f) {
#if !PATCHOULI_PLAYER
        if (!bolt_slot_missed) {
            bolt_slot_missed = true;
            PW_LOG(api, owner, "Boss native projectile slot did not match the emitted round; particle remains active");
        }
#endif
        return;
    }
    element_pool=system;
    ElementShot *shot=&element_shots[bolt.ticket&(PROJECTILE_SLOTS-1u)];
    shot->slot=bolt;
    shot->fired=GetTickCount64();
    memcpy(shot->origin,position,sizeof shot->origin);
    memcpy(shot->ray,ray,sizeof shot->ray);
    if (bolt_mesh_count>=BOLT_MESH_LIMIT ||
        (variant==MOON+3 ? !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE,bolt_mesh_resources[variant]) :
                           !(bolt_mesh_available&(1u<<variant)))) return;
    if (!bolt_mesh_world) bolt_mesh_world=boss_world();
    if (!bolt_mesh_world) return;
    if (bolt_mesh_pool && bolt_mesh_pool != system) update_bolt_meshes(true);
    oriented_pose(position, ray, variant==MOON+3 ? 6.72f : .62f, pose);
    bolt.unit = spawn_visual(bolt_mesh_world, bolt_mesh_resources[variant], pose);
    if (!bolt.unit) return;
    bolt_mesh_pool = system;
    bolt_meshes[bolt_mesh_count++] = bolt;
#if !PATCHOULI_PLAYER
    if (!bolt_mesh_logged) {
        bolt_mesh_logged = true;
        PW_LOG(api, owner, "Boss textured mesh follows native projectile slots, available variants mask %02x", bolt_mesh_available);
    }
#endif
}

static void retire_small_stone(unsigned slot,bool despawn)
{
    if (slot>=SMALL_STONE_LIMIT) return;
    const uint32_t entity=(uint32_t)InterlockedExchange(&small_stones[slot].entity,0);
    if (!entity) return;
    const unsigned element=small_stones[slot].element;
    NativeIdentity identity={0};
    const bool same=element<ELEMENT_COUNT && native_identity(entity,small_stone_entities[element],small_stones[slot].network,
        small_stones[slot].unit,small_stones[slot].world,&identity);
    if (despawn && same) {
        small_stones[slot].retiring_entity=entity;small_stones[slot].retiring_unit=identity.unit;
        small_stones[slot].retiring_network=identity.network;small_stones[slot].retiring_world=identity.world;
    }
    clear_construct_metadata(entity);
    if (element<ELEMENT_COUNT) remove_visual_unit(small_stones[slot].visual,small_stone_visuals[element]);
    small_stones[slot].visual=small_stones[slot].unit=small_stones[slot].network=0;small_stones[slot].world=NULL;
    small_stones[slot].health_initialized=small_stones[slot].seen_alive=false;
    InterlockedDecrement(&active_small_stones);
    if (despawn && same) remove_native_identity(&identity);
}
static void clear_small_stones(bool despawn)
{for (unsigned i=0;i<SMALL_STONE_LIMIT;++i) retire_small_stone(i,despawn);}
static bool stone_slot_occupied(unsigned slot)
{
    if (small_stones[slot].entity) return true;
    if (native_retirement_live(small_stones[slot].retiring_entity,small_stone_resource,small_stones[slot].retiring_network,
        small_stones[slot].retiring_unit,small_stones[slot].retiring_world)) return true;
    small_stones[slot].retiring_entity=small_stones[slot].retiring_unit=small_stones[slot].retiring_network=0;
    small_stones[slot].retiring_world=NULL;return false;
}

static void trim_small_stones(void)
{
    unsigned total = 0, per_element[ELEMENT_COUNT] = {0};
    const unsigned element_cap = (stone_cap + ELEMENT_COUNT - 1) / ELEMENT_COUNT;
    for (unsigned i = 0; i < SMALL_STONE_LIMIT; ++i) {
        if (!small_stones[i].entity) continue;
        const unsigned element = small_stones[i].element;
        if (total >= stone_cap || per_element[element] >= element_cap) retire_small_stone(i, true);
        else {
            ++total;
            ++per_element[element];
        }
    }
}

static void summon_small_stone(ULONGLONG now)
{
    const unsigned element = boss.stone_element;
    if (element >= ELEMENT_COUNT || !visual_world_active(boss_world())) return;
    if (!request_entity_spawn || !remove_entity || !small_stone_resource) return;
    unsigned i = SMALL_STONE_LIMIT, total = 0, matching = 0;
    for (unsigned slot = 0; slot < SMALL_STONE_LIMIT; ++slot) {
        if (small_stones[slot].entity) {
            ++total;
            matching += small_stones[slot].element == element;
        } else if (i == SMALL_STONE_LIMIT && !stone_slot_occupied(slot)) i = slot;
    }
    if (i == SMALL_STONE_LIMIT || total >= stone_cap ||
        matching >= (stone_cap + ELEMENT_COUNT - 1) / ELEMENT_COUNT) return;
    const float angle = (float)(boss.waves_remaining * 2u + element + matching * ELEMENT_COUNT) * 2.39996323f;
    float *origin = small_stones[i].origin;
    origin[0] = boss.stone_origin[0] + 2.9f * cosf(angle);
    origin[1] = boss.stone_origin[1] + 2.9f * sinf(angle);
    origin[2] = boss.stone_origin[2] + .30f;
    const float size = 1.0f;
    const float pose[16] = {size,0,0,0,0,size,0,0,0,0,size,0,origin[0],origin[1],origin[2],1};
    _Alignas(16) uint8_t spawn[0x58] = {1};
    const uint32_t no_network = INVALID_NETWORK;
    memset(small_stones[i].spawn_context, 0, sizeof small_stones[i].spawn_context);
    void *context = small_stones[i].spawn_context;
    memcpy(spawn+4, &no_network, sizeof no_network);
    memcpy(spawn+8,pose,sizeof pose);
    memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity = 0;
    request_entity_spawn(&entity, small_stone_entities[element], spawn);
    if (!entity || entity == INVALID_ENTITY) {
        PW_LOG(api, owner, "Small stone native spawn was not accepted");
        return;
    }
    small_stones[i].element = element;
    small_stones[i].next_attack = now + 490u;
    small_stones[i].spawn_deadline = now + 6000u;
    small_stones[i].health_initialized=small_stones[i].seen_alive=false;
    small_stones[i].unit=small_stones[i].network=0;small_stones[i].world=boss_world();
    small_stones[i].hidden = false;
    small_stones[i].death_notified=false;
    small_stones[i].native_hit_at=0;
    small_stones[i].visual_hit_at=0;
    InterlockedExchange(&small_stones[i].entity, (LONG)entity);
    InterlockedIncrement(&active_small_stones);
    PW_LOG(api, owner, "Small stone %s, entity %08x, HP 500, independent stone slots %u/%u",
             spell_names[element], entity, total + 1, stone_cap);
}

static void fire_ray(void *system, uint32_t type, const float origin[3], const float aim[3], float yaw, float pitch)
{
    float ray[3];
    if (type && cone_ray(origin, aim, yaw, pitch, ray)) fire_round(system, type, origin, ray);
}

static uint32_t usable_spell(unsigned element);

static void tick_small_stones(ULONGLONG now)
{
    HfProjectileSystem *system = hf_global_ProjectileSystem(owner);
    uint8_t running;
    const bool can_fire = fire_projectile &&
        read_value(system, offsetof(HfProjectileSystem,running), &running, sizeof running) && running == 1;
    void *world = boss_world();
    for (unsigned i = 0; i < SMALL_STONE_LIMIT; ++i) {
        const uint32_t entity = (uint32_t)small_stones[i].entity;
        if (!entity) continue;
        if (small_stones[i].death_notified) {retire_small_stone(i,true);continue;}
        NativeIdentity identity;
        const unsigned expected_element=small_stones[i].element;
        if (expected_element>=ELEMENT_COUNT || !native_identity(entity,small_stone_entities[expected_element],small_stones[i].network,0,small_stones[i].world,&identity)) {
            if (now>=small_stones[i].spawn_deadline) {
                PW_LOG(api, owner,"Small stone %08x identity not ready/expired; refusing health or removal",entity);
                retire_small_stone(i,false);
            }
            continue;
        }
        const uint32_t unit=identity.unit;
        if (small_stones[i].unit && small_stones[i].unit!=unit && unit_from_handle(small_stones[i].unit)) continue;
        small_stones[i].unit=unit;small_stones[i].network=identity.network;small_stones[i].world=identity.world;
        if (unit) small_stones[i].spawn_deadline=now+6000u;
        int32_t native_hp; uint32_t native_life;
        if (native_prop_health(entity,&native_hp,&native_life)) {
            if (native_observe_life(&small_stones[i].seen_alive,native_hp,native_life)) {
            emit_element_burst(small_stones[i].origin,small_stones[i].element,now);
            retire_small_stone(i,true);
            continue;
            }
        }
        if (unit && host_simulates_boss() && !small_stones[i].health_initialized)
            small_stones[i].health_initialized=initialize_construct_health(entity,500);
        const unsigned element = small_stones[i].element;
        if (!host_simulates_boss() && unit) entity_position(entity,small_stones[i].origin);
        const float *origin = small_stones[i].origin;
        if (!small_stones[i].visual && world && can_get_resource &&
            can_get_resource(UNIT_RESOURCE_TYPE, small_stone_visuals[element])) {
            const float pose[16] = {1.5f,0,0,0,0,1.5f,0,0,0,0,1.5f,0,origin[0],origin[1],origin[2],1};
            small_stones[i].visual = spawn_visual(world, small_stone_visuals[element], pose);
            if (small_stones[i].visual) {
                toggle_unit_hit_actors(small_stones[i].visual,false);
                PW_LOG(api, owner,"Small stone %s visual linked to native entity %08x",spell_names[element],entity);
            }
        }
        if (unit && set_visibility && small_stones[i].visual && !small_stones[i].hidden) {
            set_visibility(unit,0,1);
            const uint32_t actor=enable_native_prop_actor(unit,PROP_STONE);
            small_stones[i].hidden=actor!=UINT32_MAX;
            if (small_stones[i].hidden) PW_LOG(api, owner,"Small stone native hurt actor %08x on unit %08x",actor,unit);
        }
        if (small_stones[i].visual) set_local_position(small_stones[i].visual,0,origin);
        if (!host_simulates_boss() || !unit || !can_fire || !boss.has_target || now < small_stones[i].next_attack) continue;
        const float aim[3] = {boss.hover_target[0],boss.hover_target[1],boss.hover_target[2]+.93f};
        const float emitter[3] = {origin[0],origin[1],origin[2]};
        for (unsigned ray = 0; ray < 9; ++ray)
            fire_ray(system, usable_spell(element), emitter, aim, fan_offset(ray,9,.26f), ray % 2 ? .025f : -.025f);
        small_stones[i].next_attack = now + 1420u;
    }
}

static void fire_polar(void *system, uint32_t type, const float origin[3], float yaw, float pitch);
#include "arcane_arsenal.h"

static void fire_bolts(void *system, const float position[3], const float aim[3], const PhaseTuning *tuning,
                       unsigned pattern, unsigned wave, bool left)
{
    if (encounter_over || last_spell.start || boss.entity==INVALID_ENTITY || last_spell.finishing) return;
    float origin[3];
    casting_origin(position, aim, left ? -0.42f : 0.42f, 0.77f, 1.15f, origin);
    const uint32_t unit = entity_unit(boss.entity);
    if (unit && unit_from_handle && unit_from_handle(unit) && node_position && node_count && node_count(unit) >= 100u) {
        float wrist[3];
        if (read_value(node_position(unit, left ? 61 : 76), 0, wrist, sizeof wrist) &&
            isfinite(wrist[2]) && fabsf(wrist[2] - position[2]) < 3.0f && horizontal_range(position, wrist) < 2.0f) {
            const float reach = fmaxf(horizontal_range(wrist, aim), 0.01f);
            origin[0] = wrist[0] + 0.38f * (aim[0] - wrist[0]) / reach;
            origin[1] = wrist[1] + 0.38f * (aim[1] - wrist[1]) / reach;
            origin[2] = wrist[2];
        }
    }
    const unsigned count = tuning->bolt_count;
    if (pattern == 0) {
        const unsigned petals = wave ? count / 3u : count;
        for (unsigned i = 0; i < petals; ++i) {
            const float angle = fan_offset(i, petals, wave ? .23f : .62f);
            const uint32_t round = wave ? usable_spell(WOOD) : hand_bolt;
            fire_ray(system, round ? round : hand_bolt, origin, aim, angle,
                     wave ? 0.0f : (i % 2 ? .035f : -.029f) * (fabsf(angle) * 3.0f + .10f));
        }
    } else if (pattern == 1) {
        const unsigned half = count / 2u + 2u;
        for (unsigned i = 0; i < half; ++i) {
            const float angle = fan_offset(i, half, .48f);
            const uint32_t round = usable_spell(wave ? FIRE : WATER);
            fire_ray(system, round ? round : hand_bolt, origin, aim, angle + (wave ? .052f : -.052f),
                     (wave ? -.22f : .22f) * angle);
        }
    } else {
        const unsigned width = count / 3u + 2u;
        const uint32_t round = usable_spell(wave == 0 ? EARTH : wave == 1 ? METAL : WATER);
        origin[2] += -.36f + .36f * wave;
        for (unsigned i = 0; i < width; ++i)
            fire_ray(system, round ? round : hand_bolt, origin, aim, fan_offset(i, width, .44f), -.03f + .026f * wave);
    }
    if (wave == 0) InterlockedExchange(&pending_shot, (LONG)pattern + 1);
}

static void fire_polar(void *system, uint32_t type, const float origin[3], float yaw, float pitch)
{
    const float ray[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
    fire_round(system, type, origin, ray);
}

static float spread_sample(uint32_t key)
{
    key ^= key >> 16;
    key *= 0x7feb352du;
    key ^= key >> 15;
    return (float)(key & 0xffffu) / 32767.5f - 1.0f;
}

static uint32_t usable_spell(unsigned element)
{
    return (ready_rounds & (1u << element)) ? spell_bolts[element] : 0;
}

#include "attack_timeline.h"

/* Only the native trajectory math is shared. Scheduling and player
 * counts are owned independently by regular moons and the Last Spell. */
static void moon_drop(void *system,const float center[3],unsigned wave,bool scattered,unsigned count,unsigned i)
{
    const float angle = 2.39996323f * i + 0.47f * wave;
    const float radius=moon_impact_radius(i,count,wave,scattered,boss.spell_sequence);
    const float offset_x = cosf(angle) * radius, offset_y = sinf(angle) * radius;
    const float start[3] = {center[0] + 1.45f * offset_x + .10f * cosf(angle),
                            center[1] + 1.45f * offset_y + .10f * sinf(angle), center[2] + 8.1f + .38f * (i % 4u)};
    const float impact[3] = {center[0] + offset_x, center[1] + offset_y, center[2] - 0.85f};
    float ray[3];
    const float length = hypotf(horizontal_range(start, impact), impact[2] - start[2]);
    for (unsigned axis = 0; axis < 3; ++axis) ray[axis] = (impact[axis] - start[axis]) / length;
    if (impact_rounds_ready) fire_round(system, impact_bolts[0], start, ray);
}

static void moon_bombardment_count(void *system,const float center[3],unsigned wave,bool scattered,unsigned count)
{
    for (unsigned i=0;i<count && !last_spell.start;++i)
        moon_drop(system,center,wave,scattered,count,i);
}

static void moon_bombardment(void *system, const float center[3], unsigned wave, bool scattered)
{
    moon_bombardment_count(system,center,wave,scattered,5u);
}

typedef struct {
    uint32_t serial,count;
    float points[MAX_BOSS_PLAYERS][3];
} MoonSync;

typedef struct {
    float origin[3];
    int16_t offsets[MAX_BOSS_PLAYERS][3];
    uint32_t packed;
} MoonPacket;
typedef struct {uint32_t serial,due;} MoonTime;
_Static_assert(sizeof(MoonPacket) == 64, "Moon packet must fit the shared table");

static MoonPacket pack_moons(const MoonBatch *batch)
{
    MoonPacket packet = {.packed = (batch->serial & 0x0fffffffu) | (batch->count << 28)};
    memcpy(packet.origin, batch->points[0], sizeof packet.origin);
    for (unsigned i=0;i<batch->count;++i)
        for (unsigned j=0;j<3;++j)
            packet.offsets[i][j] = (int16_t)lroundf(clampf((batch->points[i][j]-packet.origin[j])*16, -32767,32767));
    return packet;
}

static HfRef moon_marker_resource;

static void clear_moon_marks(MoonBatch *batch)
{
    for (unsigned i=0;i<batch->count;++i) {
        if (!unit_from_handle || unit_from_handle(batch->marks[i]))
            remove_visual_unit(batch->marks[i],moon_marker_resource);
        if (!unit_from_handle || unit_from_handle(batch->sky_marks[i]))
            remove_visual_unit(batch->sky_marks[i],seal_resource);
        batch->sky_marks[i]=0;
        batch->marks[i]=0;
    }
    batch->count=0;
    batch->due=0;
}

static void clear_regular_moons(bool broadcast)
{
    for (unsigned i=0;i<2;++i) {
        clear_moon_marks(&regular_moons[i]);
        clear_moon_marks(&remote_moons[i]);
        remote_moons[i].serial=0;
        if (broadcast && api->share_set && api->is_authority && boss.entity!=INVALID_ENTITY &&
            api->is_authority(owner,boss.entity)==1) encounter_share_set(owner,moon_share_keys[i],NULL,0);
    }
}

static void draw_moon_batch(MoonBatch *batch)
{
    for (unsigned i=0;i<batch->count;++i) {
        float mark[3];
        memcpy(mark,batch->points[i],sizeof mark);
        mark[2]+=.20f;
        batch->marks[i]=ground_visual(moon_marker_resource,mark,2.5f,true);
        mark[2]+=7.9f;
        batch->sky_marks[i]=ground_visual(seal_resource,mark,2.5f,false);
    }
}

static void sync_regular_moons(ULONGLONG now)
{
    if (!api->share_get) return;
    for (unsigned i=0;i<2;++i) {
        MoonBatch *batch=&remote_moons[i];
        MoonSync sync={0};
        MoonPacket packet={0};
        if (batch->due && now>=batch->due) clear_moon_marks(batch);
        if (encounter_share_get(owner,moon_share_keys[i],&packet,sizeof packet)!=sizeof packet) continue;
        MoonTime timeline;
        if (!combat_clock_valid || encounter_share_get(owner,moon_share_keys[i]+2u,&timeline,sizeof timeline)!=sizeof timeline ||
            timeline.serial!=(packet.packed&0x0fffffffu)) continue;
        const int32_t remaining=(int32_t)(timeline.due-combat_host_tick(now));
        if (remaining<=0 || remaining>3000) continue;
        sync.serial=packet.packed & 0x0fffffffu;
        sync.count=packet.packed >> 28;
        if (!sync.serial || sync.serial==batch->serial || !sync.count || sync.count>MAX_BOSS_PLAYERS) continue;
        for (unsigned j=0;j<sync.count;++j)
            for (unsigned axis=0;axis<3;++axis)
                sync.points[j][axis]=packet.origin[axis]+packet.offsets[j][axis]/16.0f;
        bool valid=true;
        for (unsigned j=0;j<sync.count;++j)
            for (unsigned axis=0;axis<3;++axis)
                valid=valid && isfinite(sync.points[j][axis]) && fabsf(sync.points[j][axis])<100000;
        if (!valid) continue;
        clear_moon_marks(batch);
        batch->serial=sync.serial;
        batch->count=sync.count;
        memcpy(batch->points,sync.points,sizeof batch->points);
        batch->due=now+(uint32_t)remaining;
        draw_moon_batch(batch);
    }
}

static void schedule_moons(unsigned mode,ULONGLONG now)
{
    MoonBatch *batch=&regular_moons[mode];
    if (batch->count || !target_count) return;
    batch->count=target_count;
    batch->serial=(++moon_serial & 0x0fffffffu);
    batch->due=now+(boss.phase==4 ? 2500 : MOON_WINDUP_MS);
    for (unsigned i=0;i<batch->count;++i) {
        memcpy(batch->points[i],targets[i].foot,sizeof batch->points[i]);
        if (mode==0) {
            const uint32_t seed=batch->serial*397u+i*431u;
            const float angle=FULL_TURN*.5f*spread_sample(seed);
            const float distance=46.0f*sqrtf(.5f+.5f*spread_sample(seed+9u));
            const float *center=boss.hover_initialized ? boss.hover_anchor : boss.spell_position;
            batch->points[i][0]=center[0]+cosf(angle)*distance;
            batch->points[i][1]=center[1]+sinf(angle)*distance;
        }
        batch->points[i][2]+=.58f;
    }
    draw_moon_batch(batch);
    if (api->share_set) {
        const MoonPacket sync=pack_moons(batch);
        const MoonTime timeline={batch->serial,(uint32_t)batch->due};
        encounter_share_set(owner,moon_share_keys[mode]+2u,&timeline,sizeof timeline);
        encounter_share_set(owner,moon_share_keys[mode],&sync,sizeof sync);
    }
}

static void tick_regular_moons(ULONGLONG now)
{
    if (meteor_interlude() || !impact_rounds_ready) return;
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);
    uint8_t running;
    if (!fire_projectile || !usable_spell(MOON) ||
        !read_value(system,offsetof(HfProjectileSystem,running),&running,sizeof running) || running!=1) return;
    for (unsigned i=0;i<2;++i) {
        MoonBatch *batch=&regular_moons[i];
        if (!batch->due || now<batch->due) continue;
        const unsigned count=5;
        for (unsigned j=0;j<batch->count;++j)
            moon_bombardment_count(system,batch->points[j],batch->serial%3u,i==0,count);
        clear_moon_marks(batch);
    }
    static const unsigned random_interval[]={9600,4300,2500,1750};
    if (now>=boss.next_random_moon && target_count) {
        schedule_moons(0,now);
        boss.next_random_moon=now+random_interval[boss.phase-1u];
    }
    if (boss.phase==4 && now>=boss.next_tracked_moon && target_count) {
        schedule_moons(1,now);
        boss.next_tracked_moon=now+3200u;
    }
}

static void fire_stone_wave(void *system, const PhaseTuning *tuning, unsigned wave)
{
    const unsigned element = boss.stone_element;
    const uint32_t type = usable_spell(element);
    const float forward = boss.heading + FULL_TURN * .25f;
    const float *origin = boss.stone_origin;
    switch (element) {
    case FIRE:
        for (unsigned arm = 0; arm < 4; ++arm) {
            const float angle = ring_angle(arm, 4, forward + .31f * wave);
            for (unsigned ray = 0; ray < 8; ++ray)
                fire_polar(system, type, origin, angle + fan_offset(ray, 8, .21f), -.075f - .14f*(ray % 2));
        }
        break;
    case WATER: {
        const float sweep = (wave - 1.5f) * .31f;
        for (unsigned rail = 0; rail < 2; ++rail)
            for (unsigned ray = 0; ray < 15; ++ray) {
                const float t = (float)ray / 14;
                const float spread = fan_offset(ray, 15, .78f);
                fire_polar(system, type, origin, forward + sweep + spread + (rail ? .112f : -.112f),
                           (rail ? .22f : -.08f) + .18f*sinf(t*3.14159265f + wave*.65f));
            }
        break;
    }
    case WOOD:
        for (unsigned lane = 0; lane < 12; ++lane) {
            float root = ring_angle(lane, 12, forward);
            fire_polar(system, type, origin, root + .35f * wave, -.18f + .023f * wave);
            fire_polar(system, type, origin, root - .35f * wave + .28f, .12f - .025f * wave);
        }
        break;
    case METAL:
        for (unsigned blade = 0; blade < 4; ++blade) {
            const float offset = (blade & 1u ? -.62f : .62f) + (blade >= 2 ? FULL_TURN*.5f : 0);
            const float yaw = forward + offset + (blade & 1u ? .16f : -.16f)*wave;
            for (unsigned ray = 0; ray < 8; ++ray)
                fire_polar(system, type, origin, yaw + fan_offset(ray, 8, .28f), -.10f + .05f*(ray % 3));
        }
        break;
    case EARTH: {
        const float pitch[] = {-.40f, -.24f, -.10f, .02f};
        for (unsigned i = 0; i < tuning->spell_rays; ++i) {
            const float angle = ring_angle(i, tuning->spell_rays, forward + .12f * wave);
            fire_polar(system, type, origin, angle, pitch[wave] + .075f*sinf(angle*3));
        }
        break;
    }
    }
}

static float meteor_random(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return (float)(*state >> 8) * 0x1p-24f;
}

 #include "meteor_warning_impl.h"

static void fire_arena_meteors(void *system, unsigned wave)
{
    if (!impact_bolts[1] || !target_count) return;
    const float *center=boss.spell_position;
    const float rim=50.0f, peak=boss.spell_aim[2];
    const unsigned count = 6u + (target_count < 3u ? target_count-1u : 2u);
    uint32_t random = (uint32_t)boss.hover_started ^ (boss.spell_sequence*0x9e3779b9u) ^ ((wave+1u)*0x85ebca6bu);
    if (!random) random=1;
    const float turn=FULL_TURN*meteor_random(&random);
    for (unsigned i=0;i<count;++i) {
        const float angle=turn+FULL_TURN*((float)i+meteor_random(&random))/(float)count;
        const float radius=rim*sqrtf(meteor_random(&random));
        const float x=center[0]+radius*cosf(angle), y=center[1]+radius*sinf(angle);
        probe_meteor_ground(system,x,y,peak+64.0f,GetTickCount64());
    }
}

static void fire_regular_stage_three(void *system, unsigned wave)
{
    const unsigned pattern=(boss.spell_sequence-1u)%4u;
    const float *origin=boss.spell_position;
    const float direction=atan2f(boss.spell_aim[1]-origin[1],boss.spell_aim[0]-origin[0]);
    if (!pattern) {
        if (!impact_rounds_ready) return;
        for (unsigned i=0;i<target_count;++i) {
            const float *foot=targets[i].foot;
            const float target[3]={foot[0],foot[1],foot[2]+.72f};
            moon_bombardment(system,target,wave,false);
        }
    } else if (pattern == 1u) {
        for (unsigned cross=0;cross<4;++cross)
            for (unsigned ray=0;ray<7;++ray)
                fire_polar(system,usable_spell(FIRE),origin,direction+ring_angle(cross,4,.22f*wave)+fan_offset(ray,7,.19f),
                           (float)wave*.065f-.07f);
    } else if (pattern == 2u) {
        for (unsigned ray=0;ray<28;++ray)
            fire_polar(system,usable_spell(EARTH),origin,ring_angle(ray,28,.12f*wave),(float)wave*.07f-.04f);
    } else {
        for (unsigned ray=0;ray<27;++ray)
            fire_polar(system,usable_spell(ray%3u ? MOON : METAL),origin,
                       direction+fan_offset(ray,27,.75f)+.08f*(float)wave,(float)wave*.075f-.065f);
    }
}

static void fire_spell_wave(void *system, const PhaseTuning *tuning)
{
    const unsigned wave = tuning->waves - boss.waves_remaining;
    if (boss.phase == 4) {
        fire_stone_wave(system, tuning, wave);
        return;
    }
    if (boss.phase == 3) {
        if (meteor_interlude()) {
            if (impact_rounds_ready) fire_arena_meteors(system,wave);
        } else fire_regular_stage_three(system,wave);
        return;
    }
    if (!impact_rounds_ready) return;
    for (unsigned i = 0; i < target_count; ++i) {
        float foot[3];
        memcpy(foot, targets[i].foot, sizeof foot);
        foot[2] += .72f;
        if (boss.phase == 2) moon_bombardment(system,foot,wave,false);
    }
}

#include "character_exit.h"
#include "koakuma.h"
#include "combat_transport.h"
#if !PATCHOULI_PLAYER
static unsigned metric_extra_native_entities(void)
{
    unsigned count=0;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) count+=!native_prop_retired(&native_props[i]);
    for (unsigned i=0;i<SMALL_STONE_LIMIT;++i) if (!small_stones[i].entity) count+=stone_slot_occupied(i);
    count+=native_retirement_live(retired_shield_entity,phase_shield_resource,retired_shield_network,retired_shield_unit,retired_shield_world);
    count+=native_retirement_live(familiar_retiring_entity,familiar_resource,familiar_retiring_network,familiar_retiring_unit,familiar_retiring_world);
    return count;
}
static unsigned metric_event_queue_size(void)
{
    unsigned count=wire_count;
    for (unsigned i=0;i<TERRAIN_QUERY_COUNT;++i) count+=terrain_queries[i].state!=0;
    for (unsigned i=0;i<HF_SHARE_ROWS;++i) count+=pending_shared[i].used;
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) count+=meteor_warnings[i].state==1;
    return count;
}
#endif

static void collect_finale_victims(void)
{
    float chosen[3];
    select_target(last_spell.floor,chosen);
    for (unsigned i=0;i<target_count;++i)
        if (hypotf(horizontal_range(targets[i].foot,last_spell.floor),targets[i].foot[2]-last_spell.floor[2])<=50)
            last_spell.blind_entities[last_spell.blind_count++]=targets[i].entity;
}

#include "finale_blind_sync.h"

#include "finale_warning.h"

static void boss_remember_pose(ULONGLONG now);
static void finish_last_spell(ULONGLONG now)
{
    if (!last_spell.finishing) {
        boss_remember_pose(now);
        last_spell.finishing = true;
        /* Native completion is queued only after confirmed death. */
        release_boss_pose();
    }
    if (now < last_spell.next_finish || boss.entity == INVALID_ENTITY) return;
    HfHealthManager *health = hf_global_HealthManager(owner);
    if (!health || !original_apply_damage) return;
    const uint32_t entity = boss.entity;
    int32_t hp, maximum;
    uint32_t life;
    if (!read_boss_health(&hp,&maximum,&life)) return;
    if (life >= 2) {
        end_encounter(now);
        return;
    }
    last_spell.next_finish = now + 420u;
    FinaleHit hit = last_spell.hit;
    float position[3];
    if (!entity_position(entity, position)) memcpy(position,last_spell.anchor,sizeof position);
    for (unsigned i = 0; i < 3; ++i) position[i] += hit.hit_offset[i];
    if (set_velocity) {
        const float stopped[3] = {0,0,0};
        set_velocity(NULL, entity, stopped);
    }
    PW_LOG(api, owner, "Boss finale replays accepted hit context, HP %d, life %u, kind %u", hp, life, hit.kind);
    original_apply_damage(health, entity, hit.kind, hit.element, hit.dealer, hit.attacker, hit.creditor,
                          hp > 0 ? (hp > 5000 ? hp : 5000) : -1, hit.s9, hit.s10, position, hit.direction,
                          hit.s13, hit.s14, hit.s15, hit.s16, hit.s17, hit.s18, hit.s19);
    if (boss.entity==entity && read_boss_health(&hp,&maximum,&life) && life>=2)
        end_encounter(now);
}

static void tick_last_spell(ULONGLONG now)
{
    if (!finale_owner()) return;
    if (last_spell.finishing) {finish_last_spell(now);return;}
    const bool descending=last_spell.waiting_target || last_spell.descend_until;
    const bool landed=finale_pose_tick(now);
    if (last_spell.waiting_target || last_spell.descend_until || !finale_locked() || now<last_spell.start) return;
    if (descending) {
        share_finale(1);
        PW_LOG(api, owner,"Boss finale began at measured player height, barrage %u ms",LAST_BARRAGE_MS);
    }
    const ULONGLONG age=now-last_spell.start;
    if (age<LAST_BARRAGE_MS) {
        if (!last_circle && landed) {
            const float base[3]={last_spell.floor[0],last_spell.floor[1],last_spell.floor[2]+finale_circle_z};
            last_circle=ground_visual(finale_seal_resource,base,9.f,true);
        }
        void *system=hf_global_ProjectileSystem(owner);
        uint8_t running=0;
        if (landed && fire_projectile &&
            read_value(system,offsetof(HfProjectileSystem,running),&running,sizeof running) && running==1)
            tick_finale_barrage(system,now,age);
        else {
            /* Never restart the 30 s window or replay an overdue batch. */
            expire_finale_bombs(now,false);
            publish_finale_bombs(now);
        }
        if (age+450u>=LAST_BARRAGE_MS && last_circle && set_local_scale) {
            const float radius=.25f+8.75f*(float)(LAST_BARRAGE_MS-age)/450;
            const float scale[]={radius,radius,radius};
            set_local_scale(last_circle,0,scale);
        }
        return;
    }
    if (!last_spell.pulse_sent) {
        last_spell.pulse_sent = true;
        last_spell.pulse_at = now;
        expire_finale_bombs(now,true);
#if !PATCHOULI_PLAYER
        PW_LOG(api, owner,"[FINALE-END] epoch=%u tick=%llu elapsed=%llu rings=%u batches=%u warnings=%u launches=%u canceled=%u moon_requests=%u",
            combat_epoch,(unsigned long long)now,(unsigned long long)age,last_spell.rings,last_spell.bombs,
            last_spell.warnings,last_spell.fired_points,last_spell.skipped_points,last_spell.impacts);
#endif
        clear_finale_visuals();
        last_beam = ground_visual(finale_beam_resource, last_spell.floor, 1.0f, true);
        collect_finale_victims();
        const unsigned pushes = push_finale(last_spell.floor);
        share_finale(2);
        PW_LOG(api, owner, "Boss last spell: outward beams and 50 m zero-damage push, %u velocity requests", pushes);
    }
    if (!last_spell.flash_sent && now-last_spell.pulse_at>=LAST_FLASH_DELAY_MS) {
        const bool native = request_finale_blast(last_spell.floor);
        if (native || now-last_spell.pulse_at>=LAST_FLASH_DELAY_MS+600u) {
            last_spell.flash_sent=true;
            last_spell.flash_at=now;
            if (!native) spawn_finale_flash(last_spell.floor,now);
            share_finale(native ? 4 : 3);
            PW_LOG(api, owner, "Boss last spell: %s", native ? "native central NUX-223 blast" : "Hellbomb visual fallback");
        }
    }
    if (!last_spell.blind_sent && now-last_spell.pulse_at>=LAST_BLIND_DELAY_MS &&
        last_spell.flash_sent && now-last_spell.flash_at>=LAST_BLIND_DELAY_MS-LAST_FLASH_DELAY_MS) {
        last_spell.blind_sent = true;
        last_spell.blind_at = now;
        finale_blind(now);
    }
    if (last_spell.blind_sent && now - last_spell.blind_at >= LAST_BLIND_MS + LAST_BEAM_AFTER_BLIND_MS)
        finish_last_spell(now);
}

static unsigned ready_stone(ULONGLONG now)
{
    unsigned chosen = ELEMENT_COUNT;
    ULONGLONG due = now;
    for (unsigned i = 0; i < ELEMENT_COUNT; ++i) {
        if (boss.stone_due[i] <= due) {
            chosen = i;
            due = boss.stone_due[i];
        }
    }
    return chosen;
}

static void step_attack(const float position[3], const float target[3], ULONGLONG now)
{
    const float range = horizontal_range(position, target);
    if (!fire_projectile || !ready_rounds) return;
    if (!boss.casting && (!boss.has_target || (range > 47.0f && !meteor_interlude()))) {
        boss.preparing_bolt = false;
        return;
    }
    HfProjectileSystem *system = hf_global_ProjectileSystem(owner);
    uint8_t running = 0;
    if (!read_value(system, offsetof(HfProjectileSystem, running), &running, sizeof running) || running != 1) return;
    const PhaseTuning *phase = boss.phase==3 && familiar_defeated ? &phase_three_regular : &phase_tuning[boss.phase - 1];
    const PhaseTuning *tuning = boss.phase == 4 && boss.casting ? &stone_tuning[boss.stone_element] : phase;
    const float aim[3] = {target[0], target[1], target[2] + 0.93f};
    const unsigned stone = boss.phase == 4 ? ready_stone(now) : ELEMENT_COUNT;
    if (!boss.casting && !boss.preparing_bolt && now >= boss.next_spell &&
        (phase->spell_interval || stone < ELEMENT_COUNT)) {
        memcpy(boss.spell_aim, aim, sizeof aim);
        memcpy(boss.spell_position, position, sizeof boss.spell_position);
        boss.spell_position[2] = aim[2];
        reposition_after_attack(position, now);
        boss.casting = true;
        boss.preparing_bolt = false;
        if (boss.phase == 4) {
            boss.stone_element = stone;
            boss.stone_due[stone] = now + stone_cooldowns[stone];
            tuning = &stone_tuning[stone];
            boss.blast_victim_count = 0;
            memcpy(boss.stone_origin, boss.spell_position, sizeof boss.stone_origin);
        }
        boss.waves_remaining = meteor_interlude() ? 1u : tuning->waves;
        ++boss.spell_sequence;
        pose_signal(boss.phase + 1u, now);
        boss.turn_locked_until = now + spell_pose_ms(tuning);
        if (moon_spell()) schedule_moons(1,now);
        else draw_seal(position, now, tuning);
        boss.next_wave = now + (moon_spell() ? MOON_WINDUP_MS : tuning->windup);
        boss.next_spell = now + (meteor_interlude() ? 3000u : tuning->spell_interval);
    }
    if (boss.casting && now >= boss.next_wave) {
        if (boss.phase == 4) {
            memcpy(boss.stone_origin, position, sizeof boss.stone_origin);
            boss.stone_origin[2] = aim[2];
        }
        if (!moon_spell()) fire_spell_wave(system, tuning);
        InterlockedExchange(&pending_shot, 4);
        if (boss.phase == 4) {
            summon_small_stone(now);
            if (boss.waves_remaining == tuning->waves) {
                emit_element_burst(boss.stone_origin,boss.stone_element,now);
                emit_arcane_burst(boss.stone_origin,moon_ring_resource,6.8f,now);
            }
            damage_players_near(boss.stone_origin, 6.0f, 5, 18, true);
        }
        if (boss.waves_remaining == tuning->waves) {
            if (!moon_spell()) move_cast_seal(position);
            if (boss.phase != 4 && !moon_spell()) emit_arcane_burst(boss.spell_seal_center, moon_ring_resource, 2.3f, now);
            const char *name = boss.phase == 4 ? spell_names[boss.stone_element] :
                               boss.phase == 2 ? "five-moon bombardment" :
                               meteor_interlude() ? "arena meteor bombardment" : "regular stage three";
            PW_LOG(api, owner, "Boss spell fired, phase %u, %s, %u waves", boss.phase, name, tuning->waves);
        }
        boss.next_wave = now + (moon_spell() ? MOON_WINDUP_MS : tuning->wave_interval);
        if (--boss.waves_remaining == 0) {
            boss.casting = false;
            boss.motion_recover_until=now+600u;
            if (boss.next_bolt < now) boss.next_bolt = now + phase->bolt_interval;
            if (boss.phase == 4) boss.next_spell = now + STONE_REST_MS;
        } else if (boss.has_target && (boss.phase == 2 || boss.phase == 3)) {
            memcpy(boss.spell_aim, aim, sizeof aim);
            if (moon_spell()) schedule_moons(1,now);
        }
        return;
    }
    if (phase->bolt_interval && !boss.casting && range >= 1.0f && (ready_rounds & (1u << (MOON + 1))) && now >= boss.next_bolt) {
        const unsigned pattern = boss.bolts_fired % BOLT_PATTERN_COUNT;
        const bool left = ((boss.bolts_fired + (pattern == 1 ? boss.bolt_wave : 0u)) & 1u) != 0;
        if (!boss.preparing_bolt) {
            InterlockedExchange(&visual_hand_style, pattern != 1);
            pose_signal(boss.bolts_fired % 2u ? 2u : 1u, now);
            boss.turn_locked_until = now + 380u;
            reposition_after_attack(position, now);
            boss.preparing_bolt = true;
            boss.bolt_wave = 0;
            boss.next_bolt = now + 115u;
            return;
        }
        if (pattern == 1 && boss.bolt_wave == 1u) pose_signal(left ? 2u : 1u, now);
        fire_bolts(system, position, aim, tuning, pattern, boss.bolt_wave, left);
        if (++boss.bolt_wave < (pattern == 2 ? 3u : 2u)) {
            boss.next_bolt = now + (pattern == 1 ? 175u : 105u);
            return;
        }
        boss.preparing_bolt = false;
        boss.bolt_wave = 0;
        ++boss.bolts_fired;
#if !PATCHOULI_PLAYER
        if (!(boss.logged_bolt_patterns & (1u << pattern))) {
            static const char *const names[] = {"petal fan and follow-up", "alternating hands", "three rising layers"};
            boss.logged_bolt_patterns |= 1u << pattern;
            PW_LOG(api, owner, "Boss hand attack, phase %u, %s", boss.phase, names[pattern]);
        }
#endif
        const unsigned volley_ms = pattern == 2 ? 325u : pattern == 1 ? 290u : 220u;
        boss.next_bolt = now + tuning->bolt_interval - volley_ms;
    }
}


#if PATCHOULI_NATIVE_MISSION
#include "native_assassination.h"
#include "native_mission_ui.h"
#if PATCHOULI_DIAGNOSTICS
#include "mission_probe.h"
#endif
#endif

#include "boss_exit.h"
#include "proximity_runtime.h"

static void spawned(HfMod *mod, const HfSpawnEvent *event, void *user)
{
    if (!encounter_can_begin()) return;
    (void)mod;
    (void)user;
    const uint32_t state = api->game_state(owner);
    if (state != HF_STATE_MISSION && state != HF_STATE_PREPARE_MISSION) return;
#if PATCHOULI_NATIVE_MISSION && PATCHOULI_DIAGNOSTICS
    probe_spawn(event);
#endif
    if (construct_spawn_event(event)) return;

#ifdef PATCHOULI_MISSION_TEST
    if (event->resource == defense_rocket && event->entity != INVALID_ENTITY) assassination.rocket=event->entity;
#endif
    if (event->resource == familiar_resource && event->entity && event->entity != INVALID_ENTITY) {
        familiar_spawn_event(event);
        return;
    }
    if (event->resource == HF_ENTITY_MONOLITH && !monolith_anchor_ready) {
        monolith_entity = event->entity;
        return;
    }
    if (event->resource != boss_resource || event->entity == INVALID_ENTITY || boss.entity == event->entity) return;
    if (boss.entity != INVALID_ENTITY && matches_boss(boss.entity)) {
        PW_LOG(api, owner, "Unexpected additional Boss instance %08x while %08x is tracked", event->entity, boss.entity);
        return;
    }
    const ULONGLONG now = GetTickCount64();
    boss_exit_reset();
    pw_reset_alert();
    reset_phase_title();
    boss_spawn_update=event->info.update;
    mission_spawn_used = true;
    entrances[0]=(EntranceEffect){.entity=event->entity,.start=now};
    InterlockedExchange(&visual_heading, 0);
    encounter_over=false;
    flight_sequence=remote_flight_sequence=0;remote_flight_received=false;
    boss = (BossInstance){.entity = event->entity, .network = event->network, .next_random_moon = now + 7500u,
                          .health_index = UINT32_MAX, .target = INVALID_ENTITY, .motion_index = UINT32_MAX,
                          .phase = 1, .next_bolt = now + 1100u, .next_spell = now + 2600u, .hover_started = now};
    health_poll = 0;
#if !PATCHOULI_PLAYER
    PW_LOG(api, owner, "Boss spawned, entity %08x, network %08x, authority %u, level %d",
             boss.entity, boss.network, event->authority, mission_level());
    if (event->network == INVALID_NETWORK || event->authority != 1)
        PW_LOG(api, owner,"[COOP-PROBE] Boss spawn is remote/unnetworked; damage and projectile replication may be unavailable");
#endif
}

static void killed(HfMod *mod, const HfKillEvent *event, void *user)
{
    if (!initialization_committed) return;
    (void)mod;
    (void)user;
#if PATCHOULI_NATIVE_MISSION && PATCHOULI_DIAGNOSTICS
    probe_kill(event);
#endif
    if (event->victim && event->victim == (uint32_t)familiar_entity) {
        /* Kill notifications carry no generation. Only the current Health
         * record may latch this death, even if a numeric ID was recycled. */
        if ((!event->info.update || event->info.update>=familiar_life.spawn_update) && familiar_bound()) {
#if !PATCHOULI_PLAYER
            death_evidence(event->victim,event,"notification");
#endif
            familiar_life.native_kill=true;
            observe_familiar_health();
            familiar_life.native_kill=false;
        }
        return;
    }
    if (event->victim == boss.entity && boss.entity != INVALID_ENTITY) {
        if (event->info.update && event->info.update<boss_spawn_update) return;
        InterlockedExchange(&pending_boss_death,(LONG)event->victim);
        return;
    }
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i)
        if (event->victim && event->victim==(uint32_t)native_props[i].entity) {observe_prop_kill(i,event);return;}
    for (unsigned i = 0; i < SMALL_STONE_LIMIT; ++i)
        if ((uint32_t)small_stones[i].entity == event->victim && event->victim) {
            float center[3];
            memcpy(center, small_stones[i].origin, sizeof center);
            emit_element_burst(center, small_stones[i].element, GetTickCount64());
            small_stones[i].death_notified=true;
        }
}

static void mission_end(HfMod *mod, const HfStateEvent *event, void *user)
{
    pw_reset_alert();
    local_player_avatar=0;
    if (!initialization_committed) return;
    (void)mod;
    (void)event;
    (void)user;
    for (unsigned i=0;i<32;++i) if (construct_network[i].entity) clear_construct_metadata(construct_network[i].entity);
#if !PATCHOULI_PLAYER
    damage_audit_rpc_count=damage_audit_apply_count=0;
#endif
    boss_exit_reset();
    memset(observed_hp,0,sizeof observed_hp);
    tick_entrances(0,true);
    update_bolt_meshes(true);
    clear_arsenal();
    update_moon_rings(0,true);
    clear_meteor_warnings();
    clear_boss();
    InterlockedExchange(&pending_cue, NO_CUE);
    mciSendStringW(L"close patchouli_sfx", NULL, 0, NULL);
    mciSendStringW(L"close patchouli_voice", NULL, 0, NULL);
    mciSendStringW(L"close patchouli_shot", NULL, 0, NULL);
#if !PATCHOULI_PLAYER
    reported_cues = 0;
    next_pose_probe = 0;
#endif
    seal_unit = 0;
    ready_rounds = 0;
    next_round_check = 0;
    impact_rounds_ready = false;
    next_impact_prepare = 0;
    mission_spawn_used = false;
#ifdef PATCHOULI_MISSION_TEST
    reset_assassination();
#endif
    monolith_entity = INVALID_ENTITY;
    monolith_anchor_ready = false;
    stone_cap = ELEMENT_COUNT;
    party_checked = extended_party = false;
    extended_roster_valid = false;
    extended_roster_count = 0;
    next_roster_poll = 0;
    next_avatar_poll = 0;
    memset(world_avatars, 0, sizeof world_avatars);
    memset(observed_players,0,sizeof observed_players);
    memset(observed_peers,0,sizeof observed_peers);
    familiar_corpse=familiar_corpse_unit=0;
    next_patrol_attempt = 0;
}

static void configure_projectiles(ULONGLONG now)
{
    const unsigned full_mask = (1u << (MOON + 2)) - 1;
    if (now < next_round_check ||
        (ready_rounds == full_mask && (!bolt_pool_verified || (bolt_mesh_available & full_mask) == full_mask))) return;
    next_round_check = now + 1500u;
    if (!can_get_resource) return;
    static const uint32_t penetration[] = {7,7,7,7};
    unsigned applied = 0;
    for (unsigned i = 0; i <= MOON + 1; ++i) {
        const bool hand = i > MOON;
        const uint32_t type = hand ? hand_bolt : spell_bolts[i];
        const uint32_t damage_id = hand ? hand_damage : spell_damage[i];
        const HfRef visual = hand ? bolt_flight_resource : spell_flight_resources[i];
        const uintptr_t row = api->projectile_row(type), damage_row = api->damage_row(damage_id);
        if (bolt_pool_verified && spawn_world_unit && set_local_position &&
            !(bolt_mesh_available & (1u << i)) && can_get_resource(UNIT_RESOURCE_TYPE, bolt_mesh_resources[i]))
            bolt_mesh_available |= 1u << i;
        if ((ready_rounds & (1u << i)) || !type || !row || !damage_row ||
            !can_get_resource(PARTICLES_RESOURCE_TYPE, visual) ||
            !can_get_resource(PARTICLES_RESOURCE_TYPE, bolt_cores[i])) continue;
        applied += hf_live(owner, damage_id, DamageInfo, standard_damage, HF_I32(hand ? 9 : 8), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, durable_damage, HF_I32(7), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, demolition, HF_U32(0), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, stagger, HF_U32(0), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, push_force, HF_U32(0), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, status_1_type, HF_U32(i < ELEMENT_COUNT ? elemental_effects[i] : 0), 0) != 0;
        applied += hf_live(owner, damage_id, DamageInfo, status_1_strength, HF_F32(i < ELEMENT_COUNT ? 1.0f : 0.0f), 0) != 0;
        /* DamageInfo exposes this as a 16-byte array. Only our private rows are written. */
        applied += api->write(damage_row + offsetof(HfDamageInfo,armor_penetration), penetration, sizeof penetration) == 0;
        applied += hf_live(owner, type, ProjectileSettings, velocity, HF_F32(round_speed[i]), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, drag, HF_F32(0.0f), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, gravity, HF_F32(0.0f), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, lifetime, HF_F32(round_lifetime[i]), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, lifetime_variance, HF_F32(0.0f), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, impact_explosion, HF_U32(0), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, expiry_explosion, HF_U32(0), 0) != 0;
        applied += hf_live(owner, type, ProjectileSettings, ricochets, HF_U32(0), 0) != 0;
        HfProjectileSettings settings;
        HfDamageInfo damage;
        if (read_value((void *)row, 0, &settings, sizeof settings) && settings.damage == damage_id &&
            read_value((void *)damage_row, 0, &damage, sizeof damage) &&
            settings.spawn_effect == bolt_cores[i] && settings.flight_effect == visual &&
            damage.standard_damage == (hand ? 9 : 8) && damage.durable_damage == 7 &&
            !memcmp(damage.armor_penetration,penetration,sizeof penetration) &&
            damage.status_1_type == (i < ELEMENT_COUNT ? elemental_effects[i] : 0) &&
            damage.status_1_strength == (i < ELEMENT_COUNT ? 1.0f : 0.0f) &&
            fabsf(settings.velocity - round_speed[i]) < .01f &&
            !settings.impact_explosion && !settings.expiry_explosion && !settings.ricochets) ready_rounds |= 1u << i;
    }
    if (applied) PW_LOG(api, owner, "Boss projectile tuning wrote %u fields, Liberator collision and elemental status mask %02x", applied, ready_rounds);
}

static void prepare_impact_rounds(void)
{
    if (impact_rounds_ready || !api->explosion_row || !api->load_package ||
        api->load_package(owner, UINT64_C(0x543FF1FF0BD82B44)) != HF_PACKAGE_RESIDENT) return;
    for (unsigned i = 0; i < 2; ++i) {
        const uintptr_t row = api->projectile_row(impact_bolts[i]);
        const uintptr_t damage_row = api->damage_row(impact_damages[i]);
        HfProjectileSettings round;
        HfDamageInfo damage;
        HfExplosionSettings blast;
        if (!read_value((void *)row, 0, &round, sizeof round) || round.type != impact_bolts[i] || round.damage!=spell_damage[i ? FIRE : MOON] ||
            !read_value((void *)damage_row, 0, &damage, sizeof damage) || damage.id != impact_damages[i] ||
            !read_value((void *)api->explosion_row(impact_blasts[i]), 0, &blast, sizeof blast) ||
            blast.damage != damage.id || round.impact_explosion != impact_blasts[i]) return;
        const uintptr_t blast_row = api->explosion_row(impact_blasts[i]);
        const uint32_t no_shrapnel = 0;
        if (blast.shrapnel_count && !record_write_verified(blast_row+offsetof(HfExplosionSettings,shrapnel_count),&no_shrapnel,sizeof no_shrapnel)) return;
        damage.standard_damage = i ? 17 : 9;
        damage.durable_damage = i ? 12 : 7;
        damage.demolition = 0;
        damage.stagger = 55;
        damage.push_force = i ? 42 : 55;
        damage.status_1_type = damage.status_2_type = damage.status_3_type = damage.status_4_type = 0;
        damage.status_1_strength = damage.status_2_strength = damage.status_3_strength = damage.status_4_strength = 0;
        /* The arena meteor used the moon impact's 42 m/s body, which made a
         * warning ring linger without any impact tension.  Keep the probe and
         * explosion geometry unchanged, but bring the body to 70 m/s so the
         * visible fall reaches the warned ground point promptly. */
        round.velocity = i ? 70.0f : 7.6f;
        round.drag = round.gravity = round.lifetime_variance = 0;
        round.lifetime = i ? 4.5f : 2.2f;
        round.ricochets = round.expiry_explosion = 0;
        if (!record_write_verified(damage_row,&damage,sizeof damage) || !record_write_verified(row,&round,sizeof round)) return;
    }
    impact_rounds_ready = true;
    PW_LOG(api, owner, "Boss five-moon and meteor impacts ready, native collision and shockwaves");
}

static void retire_encounter_sky(ULONGLONG now)
{
    if (sky.world && (sky.mode!=SKY_RESTORE || now>=sky.next)) {
        reset_encounter_sky();
        if (sky.world) sky.next=now+100u;
    }
}

/* Use the local render world on both host and client. A spawn event can
 * precede unit creation, so wait for a live native body on the normal tick. */
static void tick_encounter_sky(uint32_t state,ULONGLONG now)
{
    if (state==HF_STATE_MISSION && encounter_can_begin() && !encounter_over &&
        !combat_authority_lost && !boss_departure.active && boss.entity &&
        boss.entity!=INVALID_ENTITY && matches_boss(boss.entity)) {
        void *world=boss_world();
        if (world && visual_world_active(world)) {
            update_encounter_sky(world,meteor_interlude() ? SKY_METEOR : SKY_PURPLE,now);
            return;
        }
    }
    retire_encounter_sky(now);
}

static void tick(HfMod *mod, float dt, void *user)
{
    poll_runtime_startup(GetTickCount64());
    if (!initialization_committed || !runtime_core_ready) {
        if (pw_next_alert_sample) pw_reset_alert();
        if (phase_title_frame) reset_encounter_cues();
        if (sky.world) retire_encounter_sky(GetTickCount64());
        return;
    }
#if !PATCHOULI_PLAYER
    __attribute__((cleanup(metric_finish))) MetricTimer timer=metric_begin(dt);
#endif
    (void)mod;
    (void)user;
    const uint32_t state = api->game_state(owner);
    const ULONGLONG now = GetTickCount64();
#if PATCHOULI_PLAYER
    metric_sweep_visuals();
#else
    metric_poll(now);
#endif
    const uint32_t death=(uint32_t)InterlockedExchange(&pending_boss_death,0);
    if (state!=HF_STATE_MISSION && boss_departure.active) boss_exit_reset();
    if (state==HF_STATE_MISSION && death && death==boss.entity && (!last_spell.start || last_spell.finishing)) {
        end_encounter(now);return;
    }
    retry_encounter_rows(now);
#if PATCHOULI_NATIVE_MISSION
    assassination_tick(now);
#endif
    if (state==HF_STATE_MISSION && boss_departure.active) boss_exit_tick(now);
    if (state!=HF_STATE_MISSION || !encounter_can_begin()) {
        if (pw_next_alert_sample) pw_reset_alert();
        if (phase_title_frame) reset_encounter_cues();
        tick_encounter_sky(state,now);
    }
    if (state != HF_STATE_MISSION && state != HF_STATE_PREPARE_MISSION) return;
    if (now >= next_finale_prepare && (!finale_package_resident || !finale_blast_ready)) {
        next_finale_prepare = now + 1500u;
        if (!finale_package_resident)
            finale_package_resident = api->load_package(owner, UINT64_C(0x681275AF9E93CB2C)) == HF_PACKAGE_RESIDENT;
        prepare_finale_blast();
    }
#if PATCHOULI_NATIVE_MISSION && PATCHOULI_DIAGNOSTICS
    if (state==HF_STATE_MISSION || state==HF_STATE_PREPARE_MISSION) probe_poll(now,false);
#endif
    if (state != HF_STATE_MISSION) return;
    if (!encounter_can_begin()) return;
    if (!impact_rounds_ready && now >= next_impact_prepare) {
        next_impact_prepare = now + 1200u;
        prepare_impact_rounds();
    }
    if (now>=next_status_refresh && queue_status && host_simulates_boss()) {
        next_status_refresh=now+200u;
        for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
            if (!living_avatar(status_targets[i])) continue;
            for (unsigned element=0;element<ELEMENT_COUNT;++element)
                if (now<status_until[i][element]) queue_status(NULL,elemental_effects[element],status_targets[i],100,boss.entity,0);
        }
    }
    tick_combat_transport(now);
    pw_tick_alert(state,now);
    tick_encounter_sky(state,now);
    if (combat_authority_lost) {
        if (InterlockedExchange(&finale_lock,0) || remote_finale_stage) {
            clear_finale_visuals();remote_finale_stage=remote_finale_tick=0;
        }
        if (familiar_echo_unit) familiar_remove_echo();
        clear_finale_blind_visual();reset_encounter_cues();return;
    }
    tick_finale_blind(now);
    sync_constructs(now);
    /* Keep visibility and entity removal out of the native hit callback.
     * Do not leave a donor corpse visible for the 100 ms health poll. */
    if (familiar_entity && familiar_life.death_confirmed && !familiar_defeated)
        familiar_defeat(now);
    familiar_exit_tick(now);
    tick_familiar_flight(now);
    tick_encounter_cues(now);
    tick_meteor_warnings(now);
#ifdef PATCHOULI_MISSION_TEST
    tick_assassination(now);
#endif
    update_music();
    update_cue();
    if (!boss_departure.active) update_stone_bursts(now, false);
    update_moon_rings(now,false);
    tick_entrances(now,false);
    update_bolt_meshes(false);
    update_finale_flash(now);
    if (boss.entity != INVALID_ENTITY && host_simulates_boss()) {
        tick_arsenal(now);

    }
    if (boss.entity == INVALID_ENTITY && (back_circle_unit || arsenal_start)) clear_arsenal();
    if (seal_unit && (boss.entity == INVALID_ENTITY || !boss.casting || now >= seal_until)) remove_seal();
    if (boss.entity == INVALID_ENTITY) {
#ifndef PATCHOULI_MISSION_TEST
        try_monolith_spawn(now);
#endif
        return;
    }

    if (host_simulates_boss()) {
        float position[3];
        if (!last_spell.finishing && entity_position(boss.entity, position)) {
            if (!boss.hover_initialized) {
                memcpy(boss.hover_anchor, monolith_anchor_ready ? monolith_anchor : position, sizeof position);
                boss.hover_z = position[2];
                memcpy(boss.flight_position,position,sizeof position);
                if (!monolith_anchor_ready) boss.hover_anchor[2] += 2.8f;
                boss.hover_initialized = true;
            }
            face_player(position, dt, now);
            if (!last_spell.start) steer_boss(position, dt);
            if (!last_spell.start) {
                const uint32_t unit=entity_unit(boss.entity);
                apply_flight_root(unit);
#if !PATCHOULI_PLAYER
                if (boss.has_target && now>=next_flight_measurement && entity_position(boss.entity,position)) {
                    next_flight_measurement=now+4000u;
                    PW_LOG(api, owner,"Boss altitude: actual Z %.2f, planned Z %.2f, target Z %.2f",
                             position[2],boss.hover_z,boss.hover_target[2]);
                }
#endif
            }
            if (boss.casting && !moon_spell() && seal_unit) move_cast_seal(position);
            if (!last_spell.start && (boss.shield || shield_phase > 1)) update_phase_shield(boss_world(), position, now);
            if (!last_spell.start && boss.phase == 4 && boss.has_target) tick_small_stones(now);
        }
    } else {
        InterlockedExchange(&hover_motion_index, 0);
        sync_finale(now);
        if (remote_finale_stage) clear_regular_moons(false);
        else sync_regular_moons(now);
    }
    sync_flight_height(now);
    if (!last_spell.finishing && boss_pose_due(now)) boss_remember_pose(now);
    if (last_spell.start && host_simulates_boss()) {
        clear_small_stones(true);
        if (!last_spell.finishing && !last_spell.pulse_sent && !last_spell.waiting_target &&
            now>=last_spell.next_bomb && finale_owner())
            boss.has_target=select_target(last_spell.anchor,boss.hover_target);
        if (shield_phase) {
            remove_phase_shield();
            shield_phase = 0;
        }
        tick_last_spell(now);
        return;
    }

    health_poll += fminf(fmaxf(dt, 0.0f), 0.2f);
    if (health_poll < 0.1f) return;
    health_poll = 0;
    if (!matches_boss(boss.entity)) return;

    int32_t health = 0, maximum = 0;
    uint32_t life = 0;
    if (!read_boss_health(&health, &maximum, &life)) return;
    if (life >= 2 || (health <= 0 && life != 0)) {
        end_encounter(now);
        return;
    }
    const uint32_t unit = entity_unit(boss.entity);
    InterlockedExchange(&visual_unit, (LONG)unit);
    if (host_simulates_boss()) enable_leg_hit_actors(unit,now);
#if !PATCHOULI_PLAYER
    probe_pose(unit, now);
#endif
    configure_projectiles(now);
    if (!host_simulates_boss()) {
        uint32_t music_phase = 0;
        if (api->share_get) encounter_share_get(owner, engagement_share_key, &music_phase, sizeof music_phase);
        set_encounter_music(music_phase != 0, remote_finale_stage ? 4 : music_phase);
        boss.has_target=music_phase!=0;
        boss.phase=phase_for(boss.phase,health,maximum);
        float center[3];
        if (entity_position(boss.entity,center)) {
            center[2] += 1.98f;
            show_phase_shield_globe(boss_world(),center,!remote_finale_stage && remote_globe_visible,now);
        }
        sync_arsenal(now);
        tick_arsenal(now);
        if (active_small_stones) tick_small_stones(now);
        if (!remote_finale_stage) tick_familiar(now,false);
        return;
    }
    if (!life) tune_party(&health, &maximum);
    if (host_simulates_boss()) trim_small_stones();

    const bool previously_engaged = boss.has_target;
    step_phase(health, maximum, now);
    float position[3];
    if (!entity_position(boss.entity, position)) return;
    boss.has_target = select_target(position, boss.hover_target);
    set_encounter_music(boss.has_target, boss.phase);
    const uint32_t music_phase = boss.has_target ? boss.phase : 0;
    if (api->share_set && boss.shared_music_phase != music_phase &&
        encounter_share_set(owner, engagement_share_key, &music_phase, sizeof music_phase) == 0)
        boss.shared_music_phase = music_phase;
    if (!boss.has_target && familiar_entity) tick_familiar(now,true);
    if (boss.has_target) {
        boss.chase_until = 0;
        if (!previously_engaged) {
            reposition_after_attack(position,now);
            boss.next_bolt = now + phase_tuning[boss.phase-1u].bolt_interval;
            boss.next_spell = now + 2600u;
            boss.next_random_moon = now + 3000u;
            boss.next_tracked_moon = now + 4500u;
        }
        tick_regular_moons(now);
        tick_familiar(now,true);
        step_attack(position, boss.hover_target, now);
    } else if (previously_engaged) {
        boss.preparing_bolt = false;
        boss.casting = false;
        boss.waves_remaining = 0;
        boss.turn_locked_until = now;
        clear_regular_moons(true);
        clear_small_stones(true);
        remove_seal();
        pose_signal(0, now);
        boss.chase_until = now + 8000u;
        memcpy(boss.move_goal, boss.hover_target, sizeof boss.move_goal);
        PW_LOG(api, owner, "Boss lost targets in 150 m, pursuing for 8 s before returning");
    }
}

/* The 0.5.0 loader caps its named function table at 512 entries. Resolve the
 * later, reviewed engine entries using their exact build pins. */
static uintptr_t reviewed_engine_entry(uintptr_t rva, const char *code)
{
    size_t size = 0;
    const uintptr_t base = api->module_base("helldivers2.exe", &size);
    if (!base || rva >= size || !api->code_matches(base + rva, code)) return 0;
    return base + rva;
}

/* These calls are pinned to build 25480438 by the SDK and the init check. */
static uintptr_t sdk_engine_entry(uintptr_t rva)
{
    size_t size = 0;
    const uintptr_t base = api->module_base("helldivers2.exe", &size);
    if (!base || rva >= size) return 0;
    MEMORY_BASIC_INFORMATION page;
    if (!VirtualQuery((void *)(base + rva), &page, sizeof page) || page.State != MEM_COMMIT ||
        page.AllocationBase != (void *)base || (page.Protect & PAGE_GUARD) ||
        !(page.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return 0;
    return base + rva;
}

static bool verify_projectile_pool(void)
{
    size_t size = 0;
    const uintptr_t game = api->module_base("game.dll", &size);
    /* Counter, slot mask, live bit, type, position (XY and Z) and source writers. */
    return game && size > 0x13AB258u &&
           api->code_matches(game + 0x13A986Au, "8B 41 30") &&
           api->code_matches(game + 0x13A989Bu, "41 81 E4 FF 07 00 00") &&
           api->code_matches(game + 0x13A9BB5u, "42 89 8C A6 40 50 0E 00") &&
           api->code_matches(game + 0x13A9E3Du, "F2 41 0F 11 84 37 40 30 00 00") &&
           api->code_matches(game + 0x13A9E4Du, "41 89 84 37 48 30 00 00") &&
           api->code_matches(game + 0x13AA4EEu, "89 84 96 4C B0 03 00") &&
           api->code_matches(game + 0x13AB250u, "F6 84 73 3C 20 00 00 02");
}

static bool finish_runtime_bindings(HfMod *mod)
{
    if (!initialization_committed) return false;
    describe_entity = hf_fn_EntityDescriptor(mod);
    vehicle_settings = hf_fn_VehicleSettings(mod);
    native_fire_projectile = hf_fn_FireProjectile(mod);
    fire_projectile = native_fire_projectile ? replicated_fire_projectile : NULL;
    bolt_pool_verified = verify_projectile_pool();
    PW_LOG(api, mod, "Boss native projectile mesh binding %s", bolt_pool_verified ? "verified" : "unavailable");
    queue_damage = hf_fn_QueueDamage(mod);
    queue_status = hf_fn_QueueStatusRequest(mod);
    actor_by_name = hf_fn_UnitActorByName(mod);
    if (!runtime_optional_checked) {unit_has_node=hf_fn_UnitHasNode(mod);unit_node=hf_fn_UnitNode(mod);}
    zone_of_node = hf_fn_HealthZoneOfNode(mod);
    if (!runtime_optional_checked) circle_world_pose=hf_fn_UnitWorldPose(mod);
    render_set_property=(NativeRenderSet)reviewed_engine_entry(0x2dd5e0,
        "40 53 55 41 55 41 57 48 83 EC 58 48 8B 81 E8 00 00 00 4C 8B F9 44 8B EA 49 8B E9");
    shield_record = hf_fn_ShieldRecord(mod);
    enable_unit_actors = (void (*)(const uint32_t *,uint32_t,int))reviewed_engine_entry(
        0x77F4F0u,"44 89 44 24 18 89 54 24 10 48 89 4C 24 08 53 56 57 48 81 EC B0 00 00 00");
    unit_from_handle = hf_fn_UnitFromHandle(mod);
    node_position = hf_fn_UnitNodeWorldPosition(mod);
    set_velocity = hf_fn_SetVelocity(mod);
    if (!runtime_optional_checked) node_count = hf_fn_UnitNumSceneGraphItems(mod);
    if (!node_count) node_count = (HfFn_UnitNumSceneGraphItems)reviewed_engine_entry(
        0x2047B0, "48 83 EC 28 E8 07 91 E9 FF 48 8B C8 48 8B 10 FF 92 E8 00 00 00 8B 40 10 48 83 C4 28 C3");
    set_local_rotation = hf_fn_UnitSetLocalRotation(mod);
    set_local_position = hf_fn_UnitSetLocalPosition(mod);
    teleport_root = hf_fn_UnitTeleportLocalPosition(mod);
    if (!teleport_root) teleport_root = (HfFn_UnitTeleportLocalPosition)reviewed_engine_entry(0x1FD3F0u,
        "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 81 EC 90 00 00 00 49 8B F8 48 63 F2 E8 AD 04 EA FF");
    set_local_scale = hf_fn_UnitSetLocalScale(mod);
#if !PATCHOULI_PLAYER
    if (!runtime_optional_checked) get_local_pose = hf_fn_UnitLocalPose(mod);
#endif
    runtime_optional_checked=true;
#if !PATCHOULI_PLAYER
    if (!get_local_pose) get_local_pose = (HfFn_UnitLocalPose)sdk_engine_entry(0x1FC520u);
#endif
    if(!unit_resource_name)unit_resource_name=hf_fn_UnitResourceName(mod);
    if(!unit_resource_name)unit_resource_name = (HfFn_UnitResourceName)reviewed_engine_entry(
        0x1FC120, "48 83 EC 28 E8 97 17 EA FF 48 8B 40 30 48 8B 00 48 83 C4 28 C3");
    /* Enumerate native hit actors for death cleanup. Never request a ragdoll. */
    unit_physics_handles = (int (*)(uint32_t,uint32_t,uint8_t *))reviewed_engine_entry(
        0x7E1C20u, "48 89 5C 24 20 55 48 83 EC 20 8B C1 4D 8B D0 25 FF FF 3F 00 8B EA 4C 8D 0C 40");
    if(!set_visibility)set_visibility=hf_fn_UnitSetUnitVisibility(mod);
    if(!set_visibility)set_visibility = (HfFn_UnitSetUnitVisibility)reviewed_engine_entry(
        0x205680, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 41 0F B6 F0 8B FA 8B D9 E8 24 82 E9 FF 4C 8B 50 18");
    can_get_resource = hf_fn_CanGetResource(mod);
    request_entity_spawn = hf_fn_RequestEntitySpawn(mod);
    spawn_world_unit = hf_fn_WorldSpawnUnit(mod);
    destroy_world_unit = hf_fn_WorldDestroyUnit(mod);
    queue_world_unit_destroy = hf_fn_WorldQueueUnitsDestroy(mod);
#if PATCHOULI_PLAYER
    bool available=true;
#define REQUIRED_CAP(value) do {if (!(value)) available=false;}while(0)
#else
    bool available=true;const ULONGLONG now=GetTickCount64();
    const bool report=now>=runtime_wait_log_at;
#define REQUIRED_CAP(value) do {if (!(value)) {available=false;if(report)PW_LOG(api, owner,"[INIT-WAIT] missing capability: %s",#value);}}while(0)
#endif
    REQUIRED_CAP(describe_entity);
    REQUIRED_CAP(native_fire_projectile);
    REQUIRED_CAP(bolt_pool_verified);
    REQUIRED_CAP(queue_status);
    REQUIRED_CAP(shield_record);
    REQUIRED_CAP(set_visibility);
    REQUIRED_CAP(request_entity_spawn);
    REQUIRED_CAP(unit_from_handle);
    REQUIRED_CAP(node_position);
    REQUIRED_CAP(node_count);
    REQUIRED_CAP(set_velocity);
    REQUIRED_CAP(set_local_position);
    REQUIRED_CAP(set_local_rotation);
    REQUIRED_CAP(set_local_scale);
    REQUIRED_CAP(actor_by_name);
    REQUIRED_CAP(enable_unit_actors);
    REQUIRED_CAP(unit_physics_handles);
    REQUIRED_CAP(zone_of_node);
    REQUIRED_CAP(unit_resource_name);
    REQUIRED_CAP(cue_screen); /* The finale flash is a combat effect. */
    REQUIRED_CAP(can_get_resource);
    REQUIRED_CAP(spawn_world_unit);
    REQUIRED_CAP((destroy_world_unit || queue_world_unit_destroy));
#undef REQUIRED_CAP
#if PATCHOULI_PLAYER
    if (!available) return false;
#else
    if(!available){if(report)runtime_wait_log_at=now+5000u;return false;}
#endif
    if (!runtime_adapters_started) {
        runtime_adapters_started=true;
    size_t game_size = 0;
    const uintptr_t game = api->module_base("game.dll", &game_size);
    const uintptr_t despawn = game + 0xA2C220u;
    const bool budget_guard = game && game_size > 0xA2C240u &&
        api->code_matches(despawn, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 55 41 56 41 57 48 83 EC 30 48 8B 81 88 16 00") &&
        tracked_hook(mod, despawn, (void *)budget_despawn, (void **)&original_budget_despawn) == 0;
    PW_LOG(api, owner, "Boss AI budget persistence guard %s", budget_guard ? "active" : "unavailable");
    spawn_world_unit = hf_fn_WorldSpawnUnit(mod);
    destroy_world_unit = hf_fn_WorldDestroyUnit(mod);
    queue_world_unit_destroy = hf_fn_WorldQueueUnitsDestroy(mod);
    const uintptr_t animations = sdk_engine_entry(0x1B0670u);
    const bool post_animation = animations && tracked_hook(mod, animations, (void *)world_animations,
                                                      (void **)&original_world_animations) == 0;
    PW_LOG(api, mod, "Boss post-animation pose %u, engine root flight %s, world visuals %s",
             post_animation, set_local_position ? "available" : "unavailable",
             spawn_world_unit && set_local_position ? "ready" : "missing");
    PW_LOG(api, mod, "Runtime mappings: entity=%s, fire=%s, position=%s, steer=%s, pose=%s, equipment=%s",
             describe_entity ? "ready" : "missing", fire_projectile ? "ready" : "missing",
             unit_from_handle && node_position ? "ready" : "missing", set_velocity ? "ready" : "missing",
             set_local_rotation ? "ready" : "missing",
             set_visibility && unit_resource_name ? "ready" : "missing");
    }
#if PATCHOULI_NATIVE_MISSION
    assassination_ready();
    if (!install_native_mission_ui(mod) || !assassination_add_target || !assassination_update_original || !assassination_stage_original || !assassination_native_spawn_original) {
#if !PATCHOULI_PLAYER
        if(now>=runtime_wait_log_at){runtime_wait_log_at=now+5000u;PW_LOG(api, owner,"[INIT-WAIT] native mission adapters or queued card/spawn hooks pending");}
#endif
        return false;
    }
#if PATCHOULI_DIAGNOSTICS
    install_mission_probe(mod);
#endif
#endif
    /* Optional, build-pinned weather pass. The game-thread refresh also
     * handles engines that update property buffers without this setter. */
    if (render_set_property && !original_sky_property)
        tracked_hook(mod,(uintptr_t)render_set_property,(void *)sky_weather_property,(void **)&original_sky_property);
    /* The optional proximity cue cannot block the boss or the mission. */
    pw_poll_alert_binding(GetTickCount64());
    runtime_core_ready=true;
    PW_LOG(api, mod,"[INIT] native runtime bindings and deferred hooks ready");
    return true;
}

static void ready(HfMod *mod,HfEvent event,void *user)
{
    (void)mod;(void)event;(void)user;
    if(!initialization_committed)return;
    runtime_game_seen=true;runtime_retry_at=0;
    PW_LOG(api, owner,"[INIT-WAIT] game code event received; waiting for deferred hook originals");
}
static void entities_ready(HfMod *mod,HfEvent event,void *user)
{
    if(!initialization_committed)return;
#if PATCHOULI_PLAYER
    runtime_entities_seen=true;runtime_projectiles_ready=false;runtime_retry_at=0;
#else
    runtime_entities_seen=true;runtime_projectiles_ready=false;runtime_startup_reported=false;runtime_retry_at=0;
#endif
    prepare_combat_records(mod,event,user);
}
static void projectiles_ready(HfMod *mod,HfEvent event,void *user)
{
    (void)mod;(void)event;(void)user;if(!initialization_committed)return;
#if PATCHOULI_PLAYER
    runtime_projectiles_seen=true;runtime_projectiles_ready=false;runtime_retry_at=0;
#else
    runtime_projectiles_seen=true;runtime_projectiles_ready=false;runtime_startup_reported=false;runtime_retry_at=0;
#endif
    terrain_probe_ready=motion_probe_ready=meteor_probe_ready=laser_configured=impact_rounds_ready=false;
}
static bool runtime_named_hooks_ready(ULONGLONG now)
{
#if PATCHOULI_PLAYER
    bool done=true;
#define WAIT_HOOK(value) do {if (!(value)) done=false;}while(0)
#else
    bool done=true;const bool report=now>=runtime_wait_log_at;
#define WAIT_HOOK(value) do {if(!(value)){done=false;if(report)PW_LOG(api, owner,"[INIT-WAIT] deferred hook: %s",#value);}}while(0)
#endif
    WAIT_HOOK(original_pick_patrol);WAIT_HOOK(original_spawn_squad);WAIT_HOOK(remove_entity);WAIT_HOOK(original_pellet);
    WAIT_HOOK(original_apply_damage);WAIT_HOOK(original_request_explosion);WAIT_HOOK(original_start_ability);
    WAIT_HOOK(original_move_object);WAIT_HOOK(original_update_unit);WAIT_HOOK(original_world_link);
#if !PATCHOULI_PLAYER
    WAIT_HOOK(native_hit_original);
#endif
#undef WAIT_HOOK
#if PATCHOULI_PLAYER
    (void)now;
#else
    if(!done && report)runtime_wait_log_at=now+5000u;
#endif
    return done;
}
static void poll_runtime_startup(ULONGLONG now)
{
    if(!initialization_committed || !runtime_game_seen || now<runtime_retry_at || encounter_can_begin())return;
    runtime_retry_at=now+500u;
    if(!runtime_core_ready && (!runtime_named_hooks_ready(now) || !finish_runtime_bindings(owner)))return;
    if(runtime_entities_seen && !runtime_records_ready)prepare_combat_records(owner,HF_EVENT_ENTITIES_READY,NULL);
    if(runtime_projectiles_seen && runtime_records_ready && !runtime_projectiles_ready)
        verify_core_projectiles(owner,HF_EVENT_PROJECTILES_READY,NULL);
#if PATCHOULI_PLAYER
    /* Readiness is computed from the live gates, with no log polling. */
#else
    if(encounter_can_begin()){
        runtime_startup_reported=true;
        PW_LOG(api, owner,"[INIT] all startup gates ready; Boss generation enabled");
    }else if(now>=runtime_wait_log_at){
        runtime_wait_log_at=now+5000u;
        PW_LOG(api, owner,"[INIT-WAIT] tables: entities_event=%u records=%u projectiles_event=%u projectiles=%u",runtime_entities_seen,runtime_records_ready,runtime_projectiles_seen,runtime_projectiles_ready);
    }
#endif
}

static bool register_attack_content(const HfApi *hf, HfMod *mod)
{
    HfDamage damage = {.size = sizeof damage, .base = 40u, .name = "patchouli_hand_damage", .scale = 0.4125f};
    hand_damage = hf->add_damage(mod, &damage);
    if (!hand_damage) return false;
    HfProjectile projectile = {
        .size = sizeof(HfProjectile),
        .base = HF_PROJECTILE_AR23_LIBERATOR,
        .name = "hand_bolt",
        .damage = hand_damage,
        .visual_from = HF_PROJECTILE_LAS58_TALON,
        .spawn_effect = bolt_cores[MOON+1],
        .flight_effect = bolt_flight_resource,
    };
    hand_bolt = hf->add_projectile(mod, &projectile);
    if (!hand_bolt) return false;
    static const char *const damage_names[] = {"patchouli_fire_damage","patchouli_water_damage",
        "patchouli_wood_damage","patchouli_metal_damage","patchouli_earth_damage","patchouli_moon_damage"};
    damage.scale = .375f;
    for (unsigned i = 0; i <= MOON; ++i) {
        damage.name = damage_names[i];
        spell_damage[i] = hf->add_damage(mod,&damage);
        if (!spell_damage[i]) return false;
        projectile.damage = spell_damage[i];
        projectile.name = spell_names[i];
        projectile.spawn_effect = bolt_cores[i];
        projectile.flight_effect = spell_flight_resources[i];
        spell_bolts[i] = hf->add_projectile(mod, &projectile);
        if (!spell_bolts[i]) return false;
    }
    damage.name="patchouli_laser_damage";
    damage.scale=.375f;
    laser_damage=hf->add_damage(mod,&damage);
    projectile.name="patchouli_rotating_laser";
    projectile.damage=laser_damage;
    projectile.spawn_effect=bolt_cores[METAL];
    projectile.flight_effect=spell_flight_resources[METAL];
    laser_bolt=hf->add_projectile(mod,&projectile);
    if (!laser_damage || !laser_bolt) return false;
    PW_LOG(hf, mod, "Boss registered hand %u and six spell projectiles (%u through %u)", hand_bolt,
            spell_bolts[0], spell_bolts[MOON]);
    return true;
}

static bool register_finale_blast(const HfApi *hf, HfMod *mod)
{
    const HfDamage damage = {.size = sizeof damage, .base = HF_DAMAGE_B100_PORTABLE_HELLBOMB_AND_3_OTHERS,
                             .name = "patchouli_finale_hellbomb_damage", .scale = 1.0f};
    finale_blast_damage = hf->add_damage(mod, &damage);
    if (!finale_blast_damage) return false;
    const HfExplosion blast = {.size = sizeof blast, .base = HF_EXPLOSION_NUX223_HELLBOMB_BEHAVIOR,
                               .name = "patchouli_finale_hellbomb", .damage = finale_blast_damage};
    finale_blast = hf->add_explosion(mod, &blast);
    return finale_blast != 0;
}

static bool register_impact_rounds(const HfApi *hf, HfMod *mod)
{
    static const char *const names[] = {"codex/ring_warden/moon_impact", "codex/ring_warden/meteor_impact"};
    for (unsigned i = 0; i < 2; ++i) {
        const HfDamage damage = {.size=sizeof damage, .base=HF_DAMAGE_WORLD_METEOR, .name=names[i], .scale=.05f};
        impact_damages[i] = hf->add_damage(mod,&damage);
        if (!impact_damages[i]) return false;
        const HfExplosion blast = {.size=sizeof blast, .base=HF_EXPLOSION_G23_STUN_DETONATION,
            .name=names[i], .damage=impact_damages[i], .inner_radius=i ? 3.0f : .70f, .outer_radius=i ? 9.0f : 1.85f,
            .shockwave_radius=i ? 10.5f : 2.55f};
        impact_blasts[i] = hf->add_explosion(mod,&blast);
        if (!impact_blasts[i]) return false;
        const HfProjectile bolt = {.size=sizeof bolt, .base=HF_PROJECTILE_AR23_LIBERATOR, .name=names[i],
            /* Arena meteor: moon sphere warhead + white core/flight particles, not the Talon missile mesh. */
            .visual_from=i ? HF_PROJECTILE_LAS99_QUASAR_CANNON : HF_PROJECTILE_LAS58_TALON, .damage=spell_damage[i ? FIRE : MOON], .impact_explosion=impact_blasts[i],
            .spawn_effect=i ? hf->resource_hash("codex/ring_warden/effect/white_meteor_core") : bolt_cores[MOON],
            .flight_effect=i ? hf->resource_hash("codex/ring_warden/effect/white_meteor_flight") : spell_flight_resources[MOON]};
        impact_bolts[i] = hf->add_projectile(mod,&bolt);
        if (!impact_bolts[i]) return false;
    }
    return true;
}

static void verify_core_projectiles(HfMod *mod,HfEvent event,void *user)
{
    (void)event;(void)user;
    if (!initialization_committed) return;
    runtime_projectiles_ready=false;
    const uint32_t rounds[]={hand_bolt,spell_bolts[0],spell_bolts[1],spell_bolts[2],spell_bolts[3],spell_bolts[4],spell_bolts[5],
        laser_bolt,impact_bolts[0],impact_bolts[1],meteor_probe_bolt,terrain_probe_bolt,motion_probe_bolt,flight_bolt};
    for (unsigned i=0;i<sizeof rounds/sizeof rounds[0];++i) {
        HfProjectileSettings settings;HfDamageInfo damage;
        if (!rounds[i] || !read_value((void *)api->projectile_row(rounds[i]),0,&settings,sizeof settings) || settings.type!=rounds[i] ||
            !settings.damage || !read_value((void *)api->damage_row(settings.damage),0,&damage,sizeof damage) || damage.id!=settings.damage) {
            PW_LOG(api, mod,"[INIT] required private projectile/damage row missing at slot %u",i);return;
        }
    }
    if (!prepare_terrain_query() || !prepare_motion_query() || !prepare_flight_query() || !prepare_meteor_probe()) {
        PW_LOG(api, mod,"[INIT] harmless native query settings/link/writeback unavailable");return;
    }
    configure_laser();prepare_impact_rounds();
    if (!laser_configured || !impact_rounds_ready) {
#if PATCHOULI_PLAYER
        return;
#else
        if(GetTickCount64()>=runtime_wait_log_at){runtime_wait_log_at=GetTickCount64()+5000u;PW_LOG(api, mod,"[INIT-WAIT] projectile finalization pending: laser=%u impacts=%u (resource package may be loading)",laser_configured,impact_rounds_ready);}return;
#endif
    }
    runtime_projectiles_ready=true;
    PW_LOG(api, mod,"[INIT] required private projectile/damage/query/laser/impact settings verified");
}

static bool required_api_available(const HfApi *hf)
{
    return hf && hf->version>=20 && hf->size>=sizeof(HfApi) && hf->build_id && !strcmp(hf->build_id(),"25480438") &&
        (PATCHOULI_PLAYER || hf->log) && hf->read && hf->write && hf->resource_hash && hf->mod_folder && hf->record && hf->component_record &&
        hf->register_entity && hf->add_damage && hf->add_projectile && hf->add_explosion && hf->add_enemy &&
        hf->projectile_row && hf->damage_row && hf->explosion_row && hf->hook_function && hf->function && hf->global &&
        hf->load_package && hf->entity_of_network && hf->add_screen && hf->screen_show &&
        hf->hook && hf->unhook && hf->on && hf->subscribe && hf->on_game_thread && hf->is_authority && hf->game_state &&
        hf->module_base && hf->code_matches && hf->send && hf->share_set && hf->share_get && hf->session;
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi *hf, HfMod *mod)
{
    if (!required_api_available(hf)) {
        if (hf && hf->size>=offsetof(HfApi,log)+sizeof hf->log && hf->log)
            PW_LOG(hf, mod,"[INIT] requires SDK20 / Build25480438 and all mandatory capabilities; initialization declined");
        return 1;
    }
    api = hf;
    owner = mod;
    PW_LOG(hf, mod,"[BUILD] Patchouli %s diagnostics=%u wire=%u SDK20 Build25480438",PATCHOULI_BUILD_VERSION,PATCHOULI_DIAGNOSTICS,COMBAT_WIRE_VERSION);
    initialization_committed=runtime_core_ready=runtime_records_ready=runtime_projectiles_ready=false;
#if PATCHOULI_PLAYER
    runtime_game_seen=runtime_entities_seen=runtime_projectiles_seen=runtime_adapters_started=runtime_optional_checked=false;
    runtime_retry_at=0;
#else
    runtime_game_seen=runtime_entities_seen=runtime_projectiles_seen=runtime_adapters_started=runtime_optional_checked=runtime_startup_reported=false;
    runtime_retry_at=runtime_wait_log_at=0;
#endif
    /* SDK callbacks are deferred until init returns. This callback also removes
     * any deferred named hooks if a later setup step fails. */
    if (hf_on_game_loaded(mod,ready,NULL)) goto init_failed;
    load_local_animation();
    register_encounter_cues();
#ifdef PATCHOULI_MISSION_TEST
    register_assassination_hud();
#endif
    purple_barrier_resource=hf->resource_hash("codex/ring_warden/effect/purple_barrier");
    group_key = (uint32_t)(hf->resource_hash(BOSS_GROUP) >> 32);
    unit_resource = hf->resource_hash(PATCHOULI_UNIT);
    familiar_unit_resource = hf->resource_hash(KOAKUMA_UNIT);
    boss_exit_resource = hf->resource_hash(PATCHOULI_EXIT_UNIT);
    familiar_exit_resource = hf->resource_hash(KOAKUMA_EXIT_UNIT);
    seal_resource = hf->resource_hash(SPELL_SEAL_UNIT);
    meteor_overhead_resource=hf->resource_hash("codex/ring_warden/effect/meteor_overhead");
    stone_resource = hf->resource_hash(SPELL_STONE_UNIT);
    finale_beam_resource = hf->resource_hash(FINALE_BEAM_UNIT);
    entrance_pillar_resource=hf->resource_hash("codex/ring_warden/effect/entrance_pillar");
    finale_flash_resource = hf->resource_hash(FINALE_FLASH_UNIT);
    finale_seal_resource = hf->resource_hash(FINALE_SEAL_UNIT);
    for (unsigned i = 0; i < ELEMENT_COUNT; ++i) stone_burst_resources[i] = hf->resource_hash(stone_burst_units[i]);
    seal_material = hf->resource_hash(SPELL_SEAL_MATERIAL);
    bolt_flight_resource = hf->resource_hash(BOLT_FLIGHT_EFFECT);
    for (unsigned i = 0; i <= MOON + 1; ++i) {
        char path[96];
        snprintf(path, sizeof path, "codex/ring_warden/effect/bolt_core_%s", bolt_names[i]);
        bolt_cores[i] = hf->resource_hash(path);
        snprintf(path, sizeof path, "codex/ring_warden/effect/bolt_mesh_%s", bolt_names[i]);
        bolt_mesh_resources[i] = hf->resource_hash(path);
    }
    bolt_mesh_resources[MOON+2]=hf->resource_hash("codex/ring_warden/effect/laser_mesh");
    bolt_mesh_resources[MOON+3]=hf->resource_hash("codex/ring_warden/effect/white_meteor_mesh");
    back_circle_resource=hf->resource_hash("codex/ring_warden/effect/back_circle");
    grimoire_resource=hf->resource_hash("codex/ring_warden/effect/hover_grimoire");
    for (unsigned i=0;i<METEOR_LIGHT_STEPS;++i) {
        char name[96];snprintf(name,sizeof name,"codex/ring_warden/effect/meteor_warning_%u",i);
        meteor_warning_resources[i]=hf->resource_hash(name);
    }
    moon_ring_resource=hf->resource_hash("codex/ring_warden/effect/moon_impact_ring");
    moon_marker_resource=hf->resource_hash("codex/ring_warden/effect/moon_marker");
    shield_impact_resource = hf->resource_hash(SHIELD_IMPACT_UNIT);
    for (unsigned i = 0; i < ELEMENT_COUNT; ++i) small_stone_visuals[i] = hf->resource_hash(small_stone_names[i]);
    for (unsigned i = 0; i <= MOON; ++i) spell_flight_resources[i] = hf->resource_hash(spell_flights[i]);

    const char *folder=hf->mod_folder(mod);
    const bool audio_paths=audio_path_from_utf8(folder,L"audio",sound_folder,AUDIO_PATH_CAP) &&
        audio_path_from_utf8(folder,L"audio\\patchouli-bgm-locked-girl.wav",bgm_opening,AUDIO_PATH_CAP) &&
        audio_path_from_utf8(folder,L"audio\\patchouli-bgm.wav",bgm_final,AUDIO_PATH_CAP) &&
        audio_path_from_utf8(folder,L"audio\\voice",voice_folder,AUDIO_PATH_CAP) &&
        audio_path_from_utf8(folder,L"audio\\cues",cue_folder,AUDIO_PATH_CAP);
    if (!audio_paths) {
        sound_folder[0]=bgm_opening[0]=bgm_final[0]=voice_folder[0]=cue_folder[0]=0;
        PW_LOG(hf, mod,"[AUDIO] invalid mod folder or path too long; audio disabled");
    }

    boss_resource = hf->register_entity(mod, &boss_definition);
    native_prop_resources[0]=hf->register_entity(mod,&native_construct_definitions[PROP_TOWER]);
    native_prop_resources[1]=hf->register_entity(mod,&native_construct_definitions[PROP_BOOK]);
    small_stone_resource=hf->register_entity(mod,&native_construct_definitions[PROP_STONE]);
    for (unsigned i=0;i<ELEMENT_COUNT;++i) small_stone_entities[i]=small_stone_resource;
    if (!boss_resource || !small_stone_resource || !native_prop_resources[0] || !native_prop_resources[1]) goto init_failed;
    memcpy(familiar_settings,boss_settings,sizeof familiar_settings);
    familiar_settings[1] = (HfSet){HF_FIELD(Health, health), HF_I32(FAMILIAR_HEALTH)};
    familiar_resource = hf->register_entity(mod,&familiar_definition);
    if (!familiar_resource) { PW_LOG(hf, mod,"Required Koakuma registration failed"); goto init_failed; }
    phase_shield_resource = hf->register_entity(mod,&phase_shield_definition);
    if (!phase_shield_resource) { PW_LOG(hf, mod,"Required shield registration failed"); goto init_failed; }
    if (hf_on_entities_ready(mod, entities_ready, NULL)) goto init_failed;
    if (!register_attack_content(hf, mod) || !register_finale_blast(hf, mod)) goto init_failed;
    if (!register_impact_rounds(hf, mod)) goto init_failed;
    if (!register_meteor_probe(hf,mod) || !register_terrain_query(hf,mod) || !register_motion_query(hf,mod) || !register_flight_query(hf,mod)) goto init_failed;
    else if (hf_on_explosion(mod, moon_impact, NULL, 0)) PW_LOG(hf, mod, "Boss moon visual impact listener unavailable");
    if (hf_on_weapon(mod,local_weapon_changed,NULL,0)) goto init_failed;
#if !PATCHOULI_PLAYER
    register_damage_audit(mod);
#endif
    if (!hf->subscribe || !hf->subscribe(mod,HF_ON_MESSAGE,combat_message,NULL,0)) goto init_failed;
    const HfEnemy enemy = {
        .size = sizeof(HfEnemy), .factions = HF_ENEMY_ILLUMINATE,
        .name = "codex/ring_warden/enemy", .unit = boss_resource, .group = BOSS_GROUP,
        .lowest_level = BOSS_MIN_LEVEL, .highest_level = BOSS_MAX_LEVEL,
        .weights = {1,1,1,1,1,1,1,1,1,1}, .cost = 10.0f, .budget = 2.0f,
        .alive_cap = 1, .size_class = 1,
    };
    if (hf->add_enemy(mod, &enemy)) goto init_failed;
#if PATCHOULI_NATIVE_MISSION
    if (!register_native_assassination()) goto init_failed;
#endif
    pw_register_phase_texts();
    if (!group_key || HF_HOOK(mod, PickPatrolComposition, pick_patrol, &original_pick_patrol) ||
        HF_HOOK(mod, SpawnSquad, spawn_squad, &original_spawn_squad) ||
        HF_HOOK(mod, RemoveEntity, remove_entity_unless_boss, &remove_entity) ||
        HF_HOOK(mod, RealizePellet, realize_pellet, &original_pellet) ||
        HF_HOOK(mod, ApplyDamage, apply_damage, &original_apply_damage) ||
        HF_HOOK(mod, RequestExplosion, request_explosion, &original_request_explosion) ||
        HF_HOOK(mod, StartAbility, start_ability, &original_start_ability) ||
        HF_HOOK(mod, MoveObject, move_object, &original_move_object) ||
        HF_HOOK(mod, UpdateUnit, unit_update, &original_update_unit) ||
        HF_HOOK(mod, WorldLinkUnit, world_link, &original_world_link) ||
        hf_on_spawn(mod, spawned, NULL, 0) ||
        hf_on_kill(mod, killed, NULL, 0) || hf_on_mission_end(mod, mission_end, NULL, 0) ||
        hf_on_player_spawn(mod,player_arrived,NULL,0) || hf_on_player_down(mod,player_fell,NULL,0) ||
        hf_on_damage_pre(mod, block_shield_damage, NULL, 100) ||
        hf_on_game_thread(mod, tick, NULL)) goto init_failed;

#if PATCHOULI_NATIVE_MISSION && PATCHOULI_DIAGNOSTICS
    subscribe_mission_probe(mod);
#endif
#if !PATCHOULI_PLAYER
    if (hf_hook_InitHitInfo(mod, trace_native_hit, &native_hit_original, 0)) goto init_failed;
#endif
    if (hf_on_projectiles_ready(mod,projectiles_ready,NULL)) goto init_failed;
    initialization_committed=true;
    PW_LOG(hf, mod, "Registered boss %016llx, group %08x, Illuminate monolith N%d-N%d, mission cap 1",
            (unsigned long long)boss_resource, group_key, BOSS_MIN_LEVEL, BOSS_MAX_LEVEL);
    return 0;
init_failed:
    initialization_committed=false;
    rollback_core_hooks();
    return 1;
}

HF_MOD_EXPORT int hellforge_mod_unload(const HfApi *hf, HfMod *mod, uint32_t reason)
{
    pw_reset_alert();
    if (initialization_committed && boss_departure.active) boss_exit_reset();
    reset_encounter_sky();
    (void)hf;
    (void)mod;
    reset_encounter_cues();
    music_stream_shutdown();
    clear_finale_blind();
    mciSendStringW(L"close patchouli_sfx", NULL, 0, NULL);
    mciSendStringW(L"close patchouli_voice", NULL, 0, NULL);
    mciSendStringW(L"close patchouli_shot", NULL, 0, NULL);
    return 0;
}
