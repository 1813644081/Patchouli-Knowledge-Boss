/* Two support call-ins, each with its own rack and pickup. */
static const char elemental_ally_unit[] = "codex/ring_warden/weapon/elemental_ally";
static const char experimental_pack_name[] = "codex/ring_warden/entity/experimental_supply_pack";
static const HfRef directional_barrier = UINT64_C(0xB56FA3F5510000AB);
static const HfRef directional_barrier_package = UINT64_C(0x93FA804787551C15);
static const HfRef displacement_pack_package = UINT64_C(0x68F670405A504F68);
static const HfRef stalwart_package = UINT64_C(0x8F295B4D04C3A06C);
static const HfRef supply_box_package = UINT64_C(0x4D4C26C04A220CAA);
static const uint64_t support_hellpod = UINT64_C(0x73F8498BFFDCF415);
static const uint64_t stalwart_rack = UINT64_C(0x31C4DD88C1450282);
static const uint64_t warp_pack_rack = UINT64_C(0x4C7E4680FF843A1B);
enum { ALLY_FIRE, ALLY_GAS, ALLY_WATER, ALLY_AMMO_COUNT };
static HfRef elemental_ally_entity, experimental_pack_entity;
static uint32_t elemental_ally_stratagem;
static const char ally_selection_icon_name[] = "codex/ring_warden/icons/elemental_ally";
static HfRef ally_barrier_entity;
static uint32_t elemental_ally_weapon, elemental_ally_bolts[ALLY_AMMO_COUNT], elemental_ally_damages[ALLY_AMMO_COUNT];
static const struct {
    const char *damage, *projectile, *core, *trail;
    uint32_t status;
    float strength;
} elemental_ally_ammo[ALLY_AMMO_COUNT] = {
    [ALLY_FIRE] = {"ammo_fire", "bolt_fire", "bolt_core_ember", "ember_flight", HF_STATUS_FIRE, 2.0f},
    [ALLY_GAS] = {"ammo_gas", "bolt_gas", "bolt_core_wood", "wood_flight", HF_STATUS_GAS, 100.0f},
    [ALLY_WATER] = {"ammo_water", "bolt_water", "bolt_core_azure", "azure_flight", HF_STATUS_FLAMER_SLOWED, 2.0f},
};

static HfRef elemental_ally_effect(const HfApi *hf, const char *name)
{
    char path[72];
    snprintf(path, sizeof path, "codex/ring_warden/effect/%s", name);
    return hf->resource_hash(path);
}

/* register_entity remembers the address of the definition for the session. */
typedef struct {
    HfSet settings[3];
    HfEntityDef definition;
} SupportRack;
static SupportRack ally_delivery, pack_delivery;

static HfRef register_support_rack(const HfApi *hf, HfMod *mod, SupportRack *rack,
                                   const char *name, HfRef base, HfRef item)
{
    rack->settings[0] = (HfSet){HF_FIELD(HellpodRack, slot0_item), HF_U64(item)};
    rack->settings[1] = (HfSet){HF_FIELD(HellpodRack, spawn_count), HF_U32(1)};
    rack->definition = (HfEntityDef){.size = sizeof rack->definition, .name = name, .base = base, .set = rack->settings};
    return hf->register_entity(mod, &rack->definition);
}

static uint32_t register_elemental_ally(const HfApi *hf, HfMod *mod, uint32_t page)
{
    for (unsigned i = 0; i < ALLY_AMMO_COUNT; ++i) {
        char damage_name[72], projectile_name[72];
        snprintf(damage_name, sizeof damage_name, "codex/ring_warden/weapon/%s", elemental_ally_ammo[i].damage);
        snprintf(projectile_name, sizeof projectile_name, "codex/ring_warden/weapon/%s", elemental_ally_ammo[i].projectile);
        const HfDamage damage = {.size = sizeof damage, .base = HF_DAMAGE_AR23_LIBERATOR_AND_3_OTHERS,
                                 .name = damage_name, .scale = 1.25f};
        elemental_ally_damages[i] = hf->add_damage(mod, &damage);
        if (!elemental_ally_damages[i]) return 0;
        const HfProjectile bolt = {
            .size = sizeof bolt, .base = HF_PROJECTILE_AR23_LIBERATOR, .visual_from = HF_PROJECTILE_LAS58_TALON,
            .name = projectile_name, .damage = elemental_ally_damages[i],
            .spawn_effect = elemental_ally_effect(hf, elemental_ally_ammo[i].core),
            .flight_effect = elemental_ally_effect(hf, elemental_ally_ammo[i].trail),
        };
        if (!bolt.spawn_effect || !bolt.flight_effect) return 0;
        elemental_ally_bolts[i] = hf->add_projectile(mod, &bolt);
        if (!elemental_ally_bolts[i]) return 0;
    }

    static const char *const own_components[] = {"WeaponMagazineComponentData", NULL};
    const HfWeapon weapon = {
        .size = sizeof weapon, .base = HF_ITEM_M105_STALWART, .unit = elemental_ally_unit,
        .designation = "M-105E", .name = "Elemental Ally",
        .description = "Stalwart with incendiary, toxic gas and slowing water rounds. Hold aim to deploy its directional shield.",
        .projectile = elemental_ally_bolts[0], .own_components = own_components,
    };
    elemental_ally_weapon = hf->add_weapon(mod, &weapon);
    if (!elemental_ally_weapon) return 0;
    const HfRef item = hf->weapon_entity(elemental_ally_weapon);
    if (!item) return 0;
    elemental_ally_entity = item;
    ally_barrier_entity = directional_barrier;
    const HfRef rack = register_support_rack(hf, mod, &ally_delivery, "codex/ring_warden/entity/elemental_ally_rack", stalwart_rack, item);
    if (!rack) return 0;
    const HfRef payload[] = {rack, support_hellpod};
    const HfStratagem stratagem = {
        .size = sizeof stratagem, .base = HF_STRATAGEM_M105_STALWART,
        .name = "codex/ring_warden/stratagem/elemental_ally", .title = "Elemental Ally",
        .description = weapon.description, .icon = ally_selection_icon_name,
        .code = "UDLRULDR", .payload = payload, .payload_count = 2,
        .package = stalwart_package, .loads_item = elemental_ally_weapon, .selection_category = page, .selection_order = 1,
    };
    return hf->add_stratagem(mod, &stratagem);
}

static uint32_t register_experimental_pack(const HfApi *hf, HfMod *mod, uint32_t page)
{
    static const HfCopy copies[] = {
        {HF_ENTITY_LIFT182_WARP_PACK, HF_FIELD(Displacement, distance)}, {0},
    };
    /* Keep the complete native Warp Pack network type and the stock pack input. */
    static const HfEntityDef pack = {
        .size = sizeof pack, .name = experimental_pack_name, .base = HF_ENTITY_LIFT182_WARP_PACK,
        .title = "Experimental Supply Pack", .designation = "B-1X", .copy = copies,
    };
    const HfRef item = hf->register_entity(mod, &pack);
    if (!item) return 0;
    experimental_pack_entity = item;
    const HfRef rack = register_support_rack(hf, mod, &pack_delivery, "codex/ring_warden/entity/supply_pack_rack", warp_pack_rack, item);
    if (!rack) return 0;
    const HfRef payload[] = {rack, support_hellpod};
    const HfStratagem stratagem = {
        .size = sizeof stratagem, .base = HF_STRATAGEM_LIFT182_WARP_PACK,
        .name = "codex/ring_warden/stratagem/experimental_supply_pack", .title = "Experimental Supply Pack",
        .description = "Hold Space to warp. Press 5 to drop a supply box, up to four per pack.",
        .icon = "codex/ring_warden/icons/experimental_supply_pack",
        .code = "ULDRURDL", .payload = payload, .payload_count = 2,
        .package = displacement_pack_package, .loads_item = HF_ITEM_LIFT182_WARP_PACK,
        .selection_category = page, .selection_order = 2,
    };
    return hf->add_stratagem(mod, &stratagem);
}

static bool register_touhou_page(const HfApi *hf, HfMod *mod)
{
    if (!hf->add_stratagem_category || !hf->add_stratagem || !hf->register_entity || !hf->weapon_entity ||
        !hf->add_weapon || !hf->add_damage || !hf->add_projectile || !hf->damage_row || !hf->resource_hash) return false;
    const HfStratagemCategory category = {.size = sizeof category, .name = "codex/ring_warden/touhou_stratagems",
                                          .title = "TOUHOU ENHANCED", .sort_order = 7};
    const uint32_t page = hf->add_stratagem_category(mod, &category);
    if (!page) return false;
    const uint32_t ally_type = register_elemental_ally(hf, mod, page);
    elemental_ally_stratagem = ally_type;
    const uint32_t pack_type = register_experimental_pack(hf, mod, page);
    hf->log(mod, "Touhou page %u: Elemental Ally type %u, Experimental Supply Pack type %u (0: refused)",
            page, ally_type, pack_type);
    return ally_type && pack_type;
}

static void prepare_elemental_damage(HfMod *mod, HfEvent event, void *user)
{
    if (!initialization_committed) return;
    (void)event;
    (void)user;
    for (unsigned i = 0; i < ALLY_AMMO_COUNT; ++i) {
        const uint32_t id = elemental_ally_damages[i];
        if (!id) continue;
        const uintptr_t address = api->damage_row(id);
        HfDamageInfo damage;
        if (!address || api->read(address, &damage, sizeof damage) || damage.id != id) continue;
        for (unsigned angle = 0; angle < 4; ++angle) damage.armor_penetration[angle] = 3;
        damage.status_1_type = elemental_ally_ammo[i].status;
        damage.status_1_strength = elemental_ally_ammo[i].strength;
        /* Match the native gas projectile/blast pair: poison damage and disorientation. */
        damage.status_2_type = i == ALLY_GAS ? HF_STATUS_GAS_CONFUSION : 0;
        damage.status_2_strength = i == ALLY_GAS ? elemental_ally_ammo[i].strength : 0.0f;
        damage.status_3_type = damage.status_4_type = 0;
        damage.status_3_strength = damage.status_4_strength = 0.0f;
        HfDamageInfo actual_damage;
        if (api->write(address, &damage, sizeof damage) || api->read(address, &actual_damage, sizeof actual_damage) ||
            memcmp(&damage, &actual_damage, sizeof damage)) {
            api->log(mod, "Elemental Ally damage %u verification failed", id);
            continue;
        }
        HfProjectileSettings round;
        const uintptr_t shot = api->projectile_row ? api->projectile_row(elemental_ally_bolts[i]) : 0;
        const bool effects_ready = shot && !api->read(shot, &round, sizeof round) &&
            round.type == elemental_ally_bolts[i] && round.damage == id &&
            round.spawn_effect == elemental_ally_effect(api, elemental_ally_ammo[i].core) &&
            round.flight_effect == elemental_ally_effect(api, elemental_ally_ammo[i].trail);
        api->log(mod, "Elemental Ally type %u damage %u status %u %.1f, second %u %.1f, effects %s",
                 elemental_ally_bolts[i], id, damage.status_1_type, damage.status_1_strength,
                 damage.status_2_type, damage.status_2_strength, effects_ready ? "verified" : "unverified");
    }
}

static void prepare_elemental_magazine(HfMod *mod, HfEvent event, void *user)
{
    if (!initialization_committed) return;
    (void)event;
    (void)user;
    if (!elemental_ally_weapon || !api->component_record) return;
    const char *const component = "WeaponMagazineComponentData";
    const HfRef entity = api->weapon_entity(elemental_ally_weapon);
    uint32_t stride = 0;
    const uintptr_t address = entity ? api->component_record(component, entity, &stride) : 0;
    const uintptr_t donor = api->component_record(component, HF_ENTITY_M105_STALWART, NULL);
    HfWeaponMagazine magazine;
    if (!address || stride != sizeof magazine || address == donor || api->read(address, &magazine, sizeof magazine)) {
        api->log(mod, "Elemental Ally private magazine record unavailable");
        return;
    }
    if (magazine.magazine_type == 1 && magazine.first_projectile == elemental_ally_bolts[0] &&
        !memcmp(magazine.pattern, elemental_ally_bolts, sizeof elemental_ally_bolts) && !magazine.pattern[3]) return;
    uint32_t base = magazine.capacity;
    if (donor && api->read(donor + offsetof(HfWeaponMagazine, capacity), &base, sizeof base)) return;
    if (!base || base > 819) return;
    magazine.capacity = (base * 5u + 1u) / 2u;
    magazine.magazine_type = 1;
    memset(magazine.pattern, 0, sizeof magazine.pattern);
    memcpy(magazine.pattern, elemental_ally_bolts, sizeof elemental_ally_bolts);
    magazine.first_projectile = elemental_ally_bolts[0];
    if (!api->write(address, &magazine, sizeof magazine))
        api->log(mod, "Elemental Ally magazine %u -> %u, three-round elemental pattern", base, magazine.capacity);
}
