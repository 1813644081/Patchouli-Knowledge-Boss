/* Stock and custom equipment action tracing. Reads only, limited to mission equipment tests. */
#include "hellforge_rpcs.h"

enum { TRACE_SHIELD, TRACE_WARP, TRACE_SUPPLY, TRACE_ALLY, EQUIPMENT_TRACE_COUNT };
static struct {
    HfRef weapon, backpack, barrier;
    uint32_t avatar, held, pack, action;
    uint64_t flags[2];
    unsigned equipment, samples[EQUIPMENT_TRACE_COUNT], abilities[EQUIPMENT_TRACE_COUNT], messages;
    unsigned missing;
    bool sampled;
} equipment_probe;
static uint32_t equipment_avatar_index_offset, equipment_action_context_offset;

static void reset_equipment_probe(void)
{
    const HfRef barrier = equipment_probe.barrier;
    memset(&equipment_probe, 0, sizeof equipment_probe);
    equipment_probe.barrier = barrier;
}

static void inspect_equipment_definitions(HfMod *mod, HfEvent event, void *user)
{
    (void)event;
    (void)user;
    if (!api->component_record) return;
    const uintptr_t controller = api->component_record("ShieldControllerComponentData", HF_ENTITY_SH51_DIRECTIONAL_SHIELD, NULL);
    const uintptr_t stock_warp = api->component_record("DisplacementComponentData", HF_ENTITY_LIFT182_WARP_PACK, NULL);
    const uintptr_t custom_warp = experimental_pack_entity ? api->component_record("DisplacementComponentData", experimental_pack_entity, NULL) : 0;
    const uintptr_t deposit = experimental_pack_entity ? api->component_record("DepositComponentData", experimental_pack_entity, NULL) : 0;
    uint32_t supply_action = 0;
    equipment_probe.barrier = 0;
    read_value((void *)controller, 0, &equipment_probe.barrier, sizeof equipment_probe.barrier);
    read_value((void *)deposit, 0x24, &supply_action, sizeof supply_action);
    api->log(mod, "Equipment trace definitions: SH-51 controller=%d barrier=%016llx; LIFT-182 displacement=%d; B-1X displacement=%d deposit action=%u",
             controller != 0, (unsigned long long)equipment_probe.barrier, stock_warp != 0, custom_warp != 0, supply_action);
}

static void probe_local_avatar(uint32_t entity)
{
    if (equipment_probe.avatar == entity) return;
    equipment_probe.avatar = entity;
    equipment_probe.sampled = false;
    if (entity) api->log(owner, "Equipment trace local avatar=%08x", entity);
}

static void probe_held_weapon(HfMod *mod, const HfWeaponEvent *event, void *user)
{
    if (!initialization_committed) return;
    (void)mod;
    (void)user;
    if (event->avatar) probe_local_avatar(event->avatar);
    equipment_probe.held = event->entity;
    equipment_probe.weapon = event->resource;
    equipment_probe.sampled = false;
}

static bool equipment_map_index(const void *manager, size_t offset, uint32_t entity, uint32_t *index)
{
    typedef struct { const uint32_t *buckets; uint32_t capacity, empty, multiplier; } IndexMap;
    IndexMap map;
    if (!read_value(manager, offset, &map, offsetof(IndexMap, multiplier) + sizeof map.multiplier) ||
        !map.buckets || !map.capacity || map.capacity > 1048576) return false;
    const uint32_t start = entity * map.multiplier;
    for (uint32_t probe = 0; probe < map.capacity && probe < 4096; ++probe) {
        uint32_t bucket[2];
        if (!read_value(map.buckets, ((start + probe) % map.capacity) * sizeof bucket, bucket, sizeof bucket) ||
            bucket[0] == map.empty) return false;
        if (bucket[0] != entity) continue;
        *index = bucket[1];
        return bucket[1] != UINT32_MAX;
    }
    return false;
}

/* Read the same live displacement fields HellForge uses in moved_fields.c.
 * Expanded player slots can relocate both fields in the avatar manager. */
static bool resolve_equipment_avatar_layout(void)
{
    if (equipment_avatar_index_offset && equipment_action_context_offset) return true;
    size_t size;
    const uintptr_t game = api->module_base("game.dll", &size);
    uint32_t map, context;
    if (!game || size < 0x97EE95u || !api->code_matches ||
        !api->code_matches(game + 0x97EE6Fu, "49 8D 8E") ||
        !api->code_matches(game + 0x97EE8Eu, "49 8D BE") ||
        api->read(game + 0x97EE72u, &map, sizeof map) ||
        api->read(game + 0x97EE91u, &context, sizeof context) ||
        map < 0x70u || map > 0x100000u || context < 0x100000u || context > 0x2000000u) return false;
    equipment_avatar_index_offset = map;
    equipment_action_context_offset = context;
    api->log(owner, "Equipment trace avatar layout map=0x%x action=0x%x", map, context);
    return true;
}

static void note_equipment_probe_gap(unsigned bit, const char *stage)
{
    if (equipment_probe.missing & bit) return;
    equipment_probe.missing |= bit;
    api->log(owner, "Equipment trace unavailable at %s", stage);
}

static void poll_equipment_actions(void)
{
    const uint32_t avatar = equipment_probe.avatar;
    if (!avatar || avatar == INVALID_ENTITY || !describe_entity) return;
    const HfInventoryManager *inventory = hf_global_InventoryManager(owner);
    const void *records = NULL;
    uint32_t inventory_index, pack = 0;
    HfRef resource = 0;
    if (!equipment_map_index(inventory, 0x28, avatar, &inventory_index) || inventory_index >= 0x10000 ||
        !read_value(inventory, offsetof(HfInventoryManager, records), &records, sizeof records) ||
        !read_value(records, inventory_index * 0x30u + 0x0C, &pack, sizeof pack)) {
        note_equipment_probe_gap(1u, "local inventory");
        return;
    }
    if (pack && pack != INVALID_ENTITY)
        read_value(describe_entity(pack), 0, &resource, sizeof resource);
    if (equipment_probe.pack != pack || equipment_probe.backpack != resource) {
        equipment_probe.sampled = false;
        if (resource == HF_ENTITY_SH51_DIRECTIONAL_SHIELD || resource == HF_ENTITY_LIFT182_WARP_PACK)
            api->log(owner, "Equipment trace native backpack equipped: pack=%08x resource=%016llx", pack, (unsigned long long)resource);
    }
    equipment_probe.pack = pack;
    equipment_probe.backpack = resource;
    if (!PATCHOULI_DIAGNOSTICS) return;
    unsigned equipment;
    if (resource == HF_ENTITY_SH51_DIRECTIONAL_SHIELD) equipment = TRACE_SHIELD;
    else if (resource == HF_ENTITY_LIFT182_WARP_PACK || (experimental_pack_entity && resource == experimental_pack_entity)) equipment = TRACE_WARP;
    else if (resource == HF_ENTITY_B1_SUPPLY_PACK) equipment = TRACE_SUPPLY;
    else if (elemental_ally_entity && equipment_probe.weapon == elemental_ally_entity) equipment = TRACE_ALLY;
    else return;
    if (equipment_probe.samples[equipment] >= 40) return;

    const HfAvatarManager *avatars = hf_global_AvatarManager(owner);
    uint32_t simulated, index;
    if (!resolve_equipment_avatar_layout() ||
        !read_value(avatars, offsetof(HfAvatarManager, simulated), &simulated, sizeof simulated) ||
        !equipment_map_index(avatars, equipment_avatar_index_offset, avatar, &index) || index >= simulated || index >= 16) {
        note_equipment_probe_gap(2u, "local avatar map or action layout");
        return;
    }
    const size_t context = equipment_action_context_offset + index * 0x1238u;
    uint32_t header[3];
    uint64_t flags[2];
    if (!read_value(avatars, context, header, sizeof header) || header[0] != avatar ||
        !read_value(avatars, context + 0x710u, flags, sizeof flags)) {
        note_equipment_probe_gap(4u, "local avatar action context");
        return;
    }
    if (equipment_probe.sampled && header[2] == equipment_probe.action && !memcmp(flags, equipment_probe.flags, sizeof flags)) return;
    equipment_probe.sampled = true;
    equipment_probe.equipment = equipment;
    equipment_probe.action = header[2];
    memcpy(equipment_probe.flags, flags, sizeof flags);
    ++equipment_probe.samples[equipment];
    api->log(owner, "Equipment trace avatar=%08x held=%016llx pack=%016llx action=%u flags=%016llx/%016llx",
             avatar, (unsigned long long)equipment_probe.weapon, (unsigned long long)resource, header[2],
             (unsigned long long)flags[0], (unsigned long long)flags[1]);
}

static void probe_equipment_ability(uint32_t entity, uint32_t ability, uint32_t mode)
{
    if (!PATCHOULI_DIAGNOSTICS) return;
    if (!equipment_probe.sampled || !entity || equipment_probe.abilities[equipment_probe.equipment] >= 24 ||
        (entity != equipment_probe.avatar && entity != equipment_probe.pack && entity != equipment_probe.held)) return;
    ++equipment_probe.abilities[equipment_probe.equipment];
    api->log(owner, "Equipment trace StartAbility entity=%08x ability=%u mode=%u", entity, ability, mode);
}

static int probe_equipment_rpc(HfMod *mod, const HfRpcEvent *event, void *user)
{
    (void)user;
    if (equipment_probe.messages >= 32 || api->game_state(owner) != HF_STATE_MISSION) return HF_RPC_KEEP;
    ++equipment_probe.messages;
    api->log(mod, "Equipment trace co-op RPC=%08x args=%u", event->rpc, event->count);
    return HF_RPC_KEEP;
}

static void register_equipment_observers(HfMod *mod)
{
    if (hf_on_weapon(mod, probe_held_weapon, NULL, 0) || (PATCHOULI_DIAGNOSTICS && hf_on_entities_ready(mod, inspect_equipment_definitions, NULL)))
        api->log(mod, "Equipment trace: a local listener is unavailable");
    if (!PATCHOULI_DIAGNOSTICS || !api->rpc_listen) return;
    const uint32_t events[] = {HF_RPC_SET_AIMING_WEAPON, HF_RPC_DISPLACEMENT_START, HF_RPC_DISPLACEMENT_TELEPORT,
                               HF_RPC_DISPLACEMENT_ACTIVATED, HF_RPC_ENABLE_AND_SHOW_SHIELD_ZONE_ACTORS};
    for (size_t i = 0; i < sizeof events / sizeof events[0]; ++i)
        api->rpc_listen(mod, events[i], probe_equipment_rpc, NULL, 0);
}
