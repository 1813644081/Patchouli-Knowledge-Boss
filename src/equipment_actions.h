/* The gun's native directional shield and the warp pack's supply-box action. */
static bool barrier_package_ready, warp_package_ready, supply_package_ready, supply_key_down;
static struct {
    uint32_t entity,network;uint8_t dropped;ULONGLONG next_drop;
    _Alignas(16) uint8_t context[4][0x8a0];
} pack_supplies[32];
static ULONGLONG next_supply_drop;
static uint32_t ally_icon_state_applied=UINT32_MAX;
typedef struct {
    uint32_t entity,weapon,network,unit,sequence,map_slot;void *world;
    bool linked,retiring,remove_requested,wait_logged,charge_restored,charge_seen,sequence_received;
    ULONGLONG deadline,next_spawn,next_link;
    _Alignas(16) uint8_t context[0x8a0];
} AllyBarrierState;
static AllyBarrierState ally_barriers[MAX_BOSS_PLAYERS];
static ULONGLONG next_equipment_packages;
static void tick_ally_barriers(uint32_t avatar,uint32_t weapon,ULONGLONG now);
static void reset_barrier_network(void);

static void verify_equipment_records(HfMod *mod, HfEvent event, void *user)
{
    if (!initialization_committed) return;
    (void)event;
    (void)user;
    if (!api->component_record) return;
    uint32_t stride=0;
    float distance=0;
    const uintptr_t warp=experimental_pack_entity ?
        api->component_record("DisplacementComponentData",experimental_pack_entity,&stride) : 0;
    const bool present=stride==sizeof(HfDisplacement) &&
        read_value((const void *)warp,offsetof(HfDisplacement,distance),&distance,sizeof distance) && isfinite(distance) && distance>0;
    api->log(mod,"B-1X native Warp Pack record %s, distance %.2f",present ? "ready" : "unavailable",distance);
    if (!elemental_ally_entity) return;
    const uintptr_t gun=api->component_record("UnitComponentData",elemental_ally_entity,NULL);
    const HfRef stock_unit=HF_ENTITY_M105_STALWART;
    HfRef unit=0;
    if (read_value((const void *)gun,0,&unit,sizeof unit) &&
        (unit==stock_unit || (unit==elemental_ally_entity && !api->write(gun,&stock_unit,sizeof stock_unit))))
        api->log(mod,"Elemental Ally stock Stalwart unit bound: %016llx",(unsigned long long)stock_unit);
}

static void retain_equipment_packages(ULONGLONG now)
{
    if (!api->load_package || (barrier_package_ready && warp_package_ready && supply_package_ready) ||
        now < next_equipment_packages) return;
    next_equipment_packages=now+1500u;
    if (ally_barrier_entity && !barrier_package_ready) {
        barrier_package_ready=api->load_package(owner,directional_barrier_package)==HF_PACKAGE_RESIDENT;
        if (barrier_package_ready) api->log(owner,"Elemental Ally native SH-51 package resident");
    }
    if (experimental_pack_entity && !warp_package_ready)
        warp_package_ready=api->load_package(owner,displacement_pack_package)==HF_PACKAGE_RESIDENT;
    if (experimental_pack_entity && !supply_package_ready)
        supply_package_ready=api->load_package(owner,supply_box_package)==HF_PACKAGE_RESIDENT;
}

static void set_ally_icon(uint32_t state)
{
    if (state==ally_icon_state_applied || !elemental_ally_stratagem || !api->stratagem_row) return;
    const bool hud=state==HF_STATE_MISSION;
    if (!hud && state!=HF_STATE_SHIP && state!=HF_STATE_PREPARE_SHIP && state!=HF_STATE_PREPARE_MISSION) return;
    const uintptr_t row=api->stratagem_row(elemental_ally_stratagem);
    const size_t field=offsetof(HfStratagemSettings,icon);
    const HfRef selection=api->resource_hash(ally_selection_icon_name);
    const HfRef gameplay=api->resource_hash("codex/ring_warden/icons/elemental_ally_hud");
    HfRef current;
    uint32_t type;
    const HfRef wanted=hud ? gameplay : selection;
    if (!read_value((const void *)row,0,&type,sizeof type) || type!=elemental_ally_stratagem ||
        !read_value((const void *)row,field,&current,sizeof current) ||
        (current!=selection && current!=gameplay)) return;
    if (current==wanted || !api->write(row+field,&wanted,sizeof wanted)) {
        ally_icon_state_applied=state;
        if (current!=wanted) api->log(owner,"Elemental Ally icon switched to %s",hud ? "native two-mask HUD art" : "full-color selection art");
    }
}

static void ally_icon_state(HfMod *mod,const HfStateEvent *event,void *user)
{
    if (!initialization_committed) return;
    (void)mod; (void)user;
    set_ally_icon(event->to);
}

static bool equipment_game_focused(void)
{
    DWORD pid = 0;
    const HWND window = GetForegroundWindow();
    if (!window || !GetWindowThreadProcessId(window,&pid) || pid != GetCurrentProcessId()) return false;
    CURSORINFO cursor = {.cbSize = sizeof cursor};
    return GetCursorInfo(&cursor) && !(cursor.flags & CURSOR_SHOWING);
}

static HfRef equipment_resource(uint32_t entity)
{
    uint32_t stored = 0;
    HfRef resource = 0;
    const void *desc = entity && entity != INVALID_ENTITY && describe_entity ? describe_entity(entity) : NULL;
    if (read_value(desc,8,&stored,sizeof stored) && stored == entity)
        read_value(desc,0,&resource,sizeof resource);
    return resource;
}

static uint32_t current_wielded_weapon(uint32_t avatar)
{
    const HfWielderManager *wielders = hf_global_WielderManager(owner);
    const void *slots = NULL;
    uint32_t index, weapon = 0;
    if (equipment_map_index(wielders,0x30,avatar,&index) && index < 0x10000u &&
        read_value(wielders,offsetof(HfWielderManager,slots),&slots,sizeof slots))
        read_value(slots,(size_t)index*0x1d0u,&weapon,sizeof weapon);
    return weapon;
}
#include "shield_lifecycle.h"

static bool drop_pack_supply(uint32_t pack,const float foot[3],ULONGLONG now)
{
    if (!pack || !experimental_pack_entity || equipment_resource(pack)!=experimental_pack_entity || !request_entity_spawn ||
        !supply_package_ready || !encounter_point_valid(foot)) return false;
    uint32_t pack_network=INVALID_NETWORK;
    if (!read_value(describe_entity(pack),16,&pack_network,4)) return false;
    for (unsigned i=0;i<32;++i) if (pack_supplies[i].entity && api->is_authority &&
        (api->is_authority(owner,pack_supplies[i].entity)<0 ||
         (pack_supplies[i].entity==pack && pack_supplies[i].network!=pack_network))) memset(&pack_supplies[i],0,sizeof pack_supplies[i]);
    unsigned slot=0;
    while (slot<sizeof pack_supplies/sizeof pack_supplies[0] && pack_supplies[slot].entity && pack_supplies[slot].entity!=pack)
        ++slot;
    if (slot==sizeof pack_supplies/sizeof pack_supplies[0] || pack_supplies[slot].dropped>=4 || now<pack_supplies[slot].next_drop) return false;
    const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,foot[0],foot[1],foot[2]+.4f,1};
    const uint32_t network=INVALID_NETWORK;
    void *context=pack_supplies[slot].context[pack_supplies[slot].dropped];
    _Alignas(16) uint8_t spawn[0x58]={1};
    memset(context,0,sizeof pack_supplies[slot].context[0]);
    memcpy(spawn+4,&network,sizeof network);
    memcpy(spawn+8,pose,sizeof pose);
    memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity=0;
    /* Reserve the per-pack cooldown before invoking a re-entrant spawn path. */
    pack_supplies[slot].entity=pack;pack_supplies[slot].network=pack_network;
    pack_supplies[slot].next_drop=now+650;
    request_entity_spawn(&entity,HF_ENTITY_SUPPLIES,spawn);
    if (!entity || entity==INVALID_ENTITY) return false;
    pack_supplies[slot].entity=pack;
    ++pack_supplies[slot].dropped;
    api->log(owner,"B-1X dropped native supply box %08x, remaining %u",entity,4u-pack_supplies[slot].dropped);
    return true;
}

static void retire_ally_shield(AllyBarrierState *state)
{
    if (!state->entity || state->remove_requested) return;
    state->retiring=true;
    NativeIdentity identity={0};
    if (native_identity(state->entity,ally_barrier_entity,state->network,state->unit,state->world,&identity)) {
        state->network=identity.network;state->unit=identity.unit;state->world=identity.world;
        BarrierChargeCache *charge=barrier_charge_cache(state->weapon,false);
        if (charge) {
            charge->retiring_entity=state->entity;
            charge->retiring_network=identity.network;charge->retiring_unit=identity.unit;charge->retiring_world=identity.world;
            charge->retiring_model=charge->retiring_unit && unit_resource_name ? unit_resource_name(charge->retiring_unit) : 0;
        }
        /* Reserve before RemoveEntity can re-enter an event callback. */
        state->remove_requested=true;
        if (!remove_native_identity(&identity)) state->remove_requested=false;
    }
}

static void reset_equipment_actions(void)
{
    for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
        AllyBarrierState *state=&ally_barriers[i];retire_ally_shield(state);
        if (native_retirement_live(state->entity,ally_barrier_entity,state->network,state->unit,state->world)) {
            /* Keep the slot's context and identity until the old native object
             * really leaves. A mission reset is not a release acknowledgement. */
            state->weapon=0;state->linked=false;state->retiring=true;
        } else memset(state,0,sizeof *state);
    }
    reset_barrier_network();
    memset(barrier_charges,0,sizeof barrier_charges);
    supply_key_down=false;next_equipment_packages=0;
    barrier_package_ready=warp_package_ready=supply_package_ready=false;
    next_supply_drop=0;memset(pack_supplies,0,sizeof pack_supplies);
}

static bool link_ally_shield(AllyBarrierState *state,uint32_t weapon)
{
    NativeIdentity identity={0};
    if (equipment_resource(weapon)!=elemental_ally_entity ||
        !native_identity(state->entity,ally_barrier_entity,state->network,state->unit,state->world,&identity)) return false;
    const uint32_t shield_unit = identity.unit;
    const uint32_t weapon_unit = entity_unit(weapon);
    void *child = shield_unit ? unit_from_handle(shield_unit) : NULL;
    void *parent = weapon_unit ? unit_from_handle(weapon_unit) : NULL;
    void *world = NULL, *child_world = NULL;
    if (!child || !parent || !original_world_link || !set_local_rotation || !set_local_position ||
        !read_value(parent,0x18,&world,sizeof world) || !world ||
        !visual_world_active(world) || !read_value(child,0x18,&child_world,sizeof child_world) || child_world != world) return false;
    state->network=identity.network;state->unit=identity.unit;state->world=identity.world;
    static const _Alignas(16) float offset[4] = {0,0.48f,-0.12f,0};
    /* The native barrier is already upright in its own local frame; the old
     * 90-degree X pitch laid it flat. Keep its native orientation. */
    static const _Alignas(16) float rotation[4] = {0,1.0f,0,0}; /* yaw 180 degrees */
    original_world_link(world,child,0,parent,0);
    void *actual_parent=NULL;
    if (!read_value(child,0x1D0,&actual_parent,sizeof actual_parent) || actual_parent!=parent) return false;
    set_local_position(shield_unit,0,offset);
    set_local_rotation(shield_unit,0,rotation);
    if (original_update_unit) original_update_unit(world,child);
    api->log(owner,"Elemental Ally native directional barrier attached: weapon %08x shield %08x",weapon,state->entity);
    return true;
}

static void update_ally_shield(AllyBarrierState *state,uint32_t weapon, ULONGLONG now)
{
    NativeIdentity identity={0};
    if (state->entity && !native_identity(state->entity,ally_barrier_entity,state->network,state->unit,state->world,&identity)) {
        if (!state->retiring && !state->linked && now<state->deadline) return;
        if (native_retirement_live(state->entity,ally_barrier_entity,state->network,state->unit,state->world)) {
            state->retiring=true;state->linked=false;return;
        }
        const bool broken = state->linked && !state->retiring;
        state->entity = state->weapon = 0;
        state->network=state->unit=0;state->world=NULL;state->map_slot=UINT32_MAX;state->charge_restored=state->charge_seen=false;
        state->linked=state->retiring=state->remove_requested=false;
        if (state->next_spawn<=now) state->next_spawn = now + (broken ? 6000u : 180u);
    }
    if (state->entity) {
        state->network=identity.network;state->unit=identity.unit;state->world=identity.world;
        if (state->retiring) {retire_ally_shield(state);return;}
        BarrierChargeReading reading;
        BarrierChargeCache *charge=barrier_charge_cache(state->weapon,true);
        if (!state->retiring && charge && read_barrier_charge(state,&reading) &&
            (reading.health>0 || reading.broken || state->charge_seen)) {
            if (!state->charge_restored && charge->known && charge->health>0 && charge->health<reading.health) {
                const float restored=fminf(charge->health,reading.maximum);
                if (!writable_record((void *)reading.address,4) || api->write(reading.address,&restored,4)) {
                    api->log(owner,"[ALLY-SHIELD] charge restoration failed; retiring shield");retire_ally_shield(state);return;
                }
                reading.health=restored;
            }
            state->charge_restored=true;charge->health=reading.health;charge->known=true;
            if (reading.health>0) state->charge_seen=true;
            if (reading.broken || reading.health<=0) {
                charge->broken_until=now+6000u;state->next_spawn=charge->broken_until;
                retire_ally_shield(state);return;
            }
        }
        if (weapon != state->weapon || (!state->linked && now >= state->deadline)) retire_ally_shield(state);
        else if (!state->retiring && !state->linked && now>=state->next_link) {
            state->next_link=now+150u;state->linked = link_ally_shield(state,weapon);
        }
        return;
    }
    if (!weapon || now < state->next_spawn || !ally_barrier_entity || !can_get_resource ||
        !request_entity_spawn || !remove_entity || !original_world_link || !set_local_position || !set_local_rotation) return;
    BarrierChargeCache *charge=barrier_charge_cache(weapon,true);
    if (!charge || !barrier_previous_retired(charge) || now<charge->broken_until) return;
    if (charge->broken_until) {charge->known=false;charge->broken_until=0;}
    if (!can_get_resource(UNIT_RESOURCE_TYPE,directional_barrier)) {
        if (!state->wait_logged) api->log(owner,"Elemental Ally waiting for native directional barrier unit, SH-51 package resident=%u",
                                               barrier_package_ready);
        state->wait_logged=true;
        state->next_spawn=now+300u;
        return;
    }
    state->wait_logged=false;
    float position[3];
    NativeIdentity held={0};
    if (!native_identity(weapon,elemental_ally_entity,0,0,NULL,&held) || !entity_position(weapon,position)) return;
    const float pose[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, position[0],position[1],position[2],1};
    const uint32_t network = INVALID_NETWORK;
    void *context = state->context;
    _Alignas(16) uint8_t spawn[0x58] = {1};
    memset(context,0,sizeof state->context);
    memcpy(spawn+4,&network,sizeof network);
    memcpy(spawn+8,pose,sizeof pose);
    memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity = 0;
    request_entity_spawn(&entity,ally_barrier_entity,spawn);
    if (!entity || entity == INVALID_ENTITY) {
        state->next_spawn = now+1500u;
        return;
    }
    api->log(owner,"Elemental Ally requested native SH-51 barrier %08x",entity);
    state->entity = entity;
    state->weapon = weapon;
    state->network=state->unit=0;state->world=held.world;state->retiring=state->remove_requested=false;
    state->deadline = now+1000u;
    state->linked = link_ally_shield(state,weapon);
}

static void tick_equipment_actions(ULONGLONG now)
{
    const uint32_t avatar = equipment_probe.avatar;
    const bool active = avatar && living_avatar(avatar) && api->is_authority &&
                        api->is_authority(owner,avatar) == 1 && equipment_game_focused();
    const bool resupply = (GetAsyncKeyState(0x35) & 0x8000) != 0;
    if (active && resupply && !supply_key_down) {
        float foot[3];
        if (host_mission()) {
            if (entity_position(avatar,foot)) drop_pack_supply(equipment_probe.pack,foot,now);
        } else request_pack_supply(avatar,equipment_probe.pack);
    }
    supply_key_down = resupply;
    uint32_t weapon = 0;
    if (active && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) && elemental_ally_entity) {
        weapon = current_wielded_weapon(avatar);
        if (equipment_resource(weapon) != elemental_ally_entity) weapon = 0;
    }
    tick_ally_barriers(avatar,weapon,now);
}
