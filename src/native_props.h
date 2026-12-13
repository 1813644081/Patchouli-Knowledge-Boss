/* Each prop owns a real entity, native Physics and Health components.  The
 * decorative unit has no actors; the carrier keeps its native hit actors. */
enum { NATIVE_PROP_COUNT=9, PROP_TOWER=0, PROP_BOOK=1, PROP_STONE=2 };
#include "native_prop_actor.h"
#include "native_construct_actors.h"
typedef enum { PROP_PENDING,PROP_BOUND,PROP_LOST,PROP_ENDED } PropState;
typedef struct {
    volatile LONG entity;
    unsigned kind;
    uint32_t visual;
    uint32_t unit;
    uint32_t network;
    uint32_t anchor;
    uint32_t generation,epoch;
    uint64_t spawn_update;
    PropState state;
    void *object;
    int32_t restore_health;
    unsigned failures;
#if PATCHOULI_PLAYER
    ULONGLONG absent_since,retry_at,last_packet,bound_at;
#else
    ULONGLONG absent_since,retry_at,next_notice,next_guard_log,last_packet,bound_at;
#endif
    bool removal_seen,remote,remote_hold,retiring;

    uint32_t retiring_entity,retiring_unit,retiring_network;
    void *world,*retiring_world;
    bool linked;
    int32_t health;
    float goal[3];
    ULONGLONG deadline;
    bool initialized,killed,health_initialized,seen_alive,pose_ready;
} NativeProp;
/* Request data outlives the caller, including synchronous spawn/clear reentry. */
typedef struct {
    uint32_t serial;
    bool busy,cancelled;
    _Alignas(16) uint8_t input[0x58],context[0x8A0];
} PropRequest;
static PropRequest prop_requests[NATIVE_PROP_COUNT];
static NativeProp native_props[NATIVE_PROP_COUNT];
static HfRef native_prop_resources[2];
#define PROP_ZONE(n) {HF_FIELD(Health,zone_##n##_fatal),HF_U8(0)}, \
    {HF_FIELD(Health,zone_##n##_health),HF_I32(1000000)}, \
    {HF_FIELD(Health,zone_##n##_armor),HF_U32(0)}, \
    {HF_FIELD(Health,zone_##n##_affects_main_health),HF_F32(1.0f)}
#define PROP_ZONES {HF_FIELD(Health,zone_0_fatal),HF_U8(0)}, \
    {HF_FIELD(Health,health_2f0),HF_I32(1000000)}, {HF_FIELD(Health,armor),HF_U32(0)}, \
    {HF_FIELD(Health,affects_main_health),HF_F32(1.0f)}, {HF_FIELD(Health,zone_1_fatal),HF_U8(0)}, \
    {HF_FIELD(Health,health_2),HF_I32(1000000)}, {HF_FIELD(Health,armor_2),HF_U32(0)}, \
    {HF_FIELD(Health,zone_1_affects_main_health),HF_F32(1.0f)}, PROP_ZONE(2),PROP_ZONE(3),PROP_ZONE(4),PROP_ZONE(5), \
    PROP_ZONE(6),PROP_ZONE(7),PROP_ZONE(8),PROP_ZONE(9),PROP_ZONE(10),PROP_ZONE(11), \
    PROP_ZONE(12),PROP_ZONE(13),PROP_ZONE(14),PROP_ZONE(15),PROP_ZONE(16),PROP_ZONE(17), \
    PROP_ZONE(18),PROP_ZONE(19),PROP_ZONE(20),PROP_ZONE(21),PROP_ZONE(22),PROP_ZONE(23), \
    PROP_ZONE(24),PROP_ZONE(25),PROP_ZONE(26),PROP_ZONE(27),PROP_ZONE(28),PROP_ZONE(29), \
    PROP_ZONE(30),PROP_ZONE(31),PROP_ZONE(32),PROP_ZONE(33),PROP_ZONE(34),PROP_ZONE(35),PROP_ZONE(36),PROP_ZONE(37)
static const HfSet native_tower_settings[]={
    {HF_FIELD(Health,health),HF_I32(3000)}, PROP_ZONES, {0}
};
static const HfSet native_book_settings[]={
    {HF_FIELD(Health,health),HF_I32(250)}, PROP_ZONES, {0}
};
static const HfSet native_stone_settings[]={
    {HF_FIELD(Health,health),HF_I32(500)}, PROP_ZONES, {0}
};
/* Three distinct native entity templates. Colours do not duplicate records.
 * Live r2: component 301 held 9 other records + 7 props, rejecting the Boss.
 * Three props + Boss use 13/16. Avoid Watcher's nearly full table 222. */
/* The Overseer base flies; take the Watcher's movement record so the unit
 * keeps the clear-ground-mode flag and does not sink through the floor. */
static const HfEntityPart native_prop_flight_parts[]={{"#318",HF_ENTITY_WATCHER},{0}};
/* Independent construct units: take the Watcher's flying behavior, not just its
 * movement record. Without this they keep the Overseer's ground behavior. */
static const HfCopy native_prop_copy_fields[]={
    {HF_ENTITY_ELEVATED_OVERSEER,HF_FIELD(Inventory,stims_from_supply)},
    {0}
};
static const HfEntityDef native_construct_definitions[3]={
    {.size=sizeof(HfEntityDef),.name="codex/ring_warden/entity/laser_tower",
     .base=HF_ENTITY_ELEVATED_OVERSEER,.copy=native_prop_copy_fields,.unit="codex/ring_warden/unit/arcane_construct_hit",
     .set=native_tower_settings,.parts=native_prop_flight_parts,.title="Arcane Laser Tower"},
    {.size=sizeof(HfEntityDef),.name="codex/ring_warden/entity/floating_grimoire",
     .base=HF_ENTITY_ELEVATED_OVERSEER,.copy=native_prop_copy_fields,.unit="codex/ring_warden/unit/arcane_construct_hit",
     .set=native_book_settings,.parts=native_prop_flight_parts,.title="Floating Grimoire"},
    {.size=sizeof(HfEntityDef),.name="codex/ring_warden/entity/small_sage_stone",
     .base=HF_ENTITY_ELEVATED_OVERSEER,.copy=native_prop_copy_fields,.unit="codex/ring_warden/unit/arcane_construct_hit",
     .set=native_stone_settings,.parts=native_prop_flight_parts,.title="Small Sage Stone"}
};
#undef PROP_ZONES
#undef PROP_ZONE
static bool native_prop_pose(uint32_t unit,void *world,void *object);
static void retire_native_prop(unsigned slot,bool despawn);
static bool native_prop_retired(NativeProp *prop);
static void spawn_native_prop(unsigned slot,unsigned kind,const float point[3],ULONGLONG now);
static bool native_prop_health(uint32_t entity,int32_t *hp,uint32_t *life);
static uint32_t enable_native_prop_actor(uint32_t unit,unsigned kind);

static bool initialize_construct_health(uint32_t entity,int32_t maximum);
static bool initialize_prop_health(NativeProp *prop,int32_t maximum);
static bool guard_prop_removal(uint32_t entity,bool budget);
static bool construct_observed(unsigned slot);
static bool prop_network_valid(uint32_t network);
static void forget_construct_binding(unsigned slot);
static void publish_prop(unsigned slot,ULONGLONG now,bool end);
static bool construct_spawn_event(const HfSpawnEvent *event);
static void sync_constructs(ULONGLONG now);
static void clear_construct_metadata(uint32_t entity);
