/* Give the warning enough lead time for the faster meteor body below. */
enum { METEOR_WARNING_LIMIT=160, METEOR_WARNING_MS=1600, METEOR_LIGHT_STEPS=8 };
typedef struct {
    volatile LONG state; /* 0 free, 1 native probe, 2 warning, 3 falling, -1 writing */
    float point[3],ceiling;
    ULONGLONG start,fired;
    uint32_t unit;
    unsigned light;
} MeteorWarning;
static MeteorWarning meteor_warnings[METEOR_WARNING_LIMIT];
static HfRef meteor_warning_resources[METEOR_LIGHT_STEPS];
static uint32_t meteor_probe_bolt,meteor_probe_blast,meteor_probe_damage;
static bool meteor_probe_ready;
static ULONGLONG meteor_next_share;
static uint32_t meteor_overhead_unit;
static HfRef meteor_overhead_resource;
static ULONGLONG meteor_overhead_fade_at;
static float meteor_overhead_radius;
static const uint64_t meteor_warning_share_key=UINT64_C(0x70617463686D7700);
typedef struct { float point[3]; uint32_t clock; } MeteorWarningNet;
_Static_assert(4*sizeof(MeteorWarningNet)==64,"meteor warning packet size");
static void meteor_probe_contact(const float point[3]);
static void clear_meteor_warnings(void);
static void tick_meteor_warnings(ULONGLONG now);

static bool register_meteor_probe(const HfApi *hf,HfMod *mod)
{
    const HfDamage damage={.size=sizeof damage,.base=HF_DAMAGE_WORLD_METEOR,.name="patchouli_ground_probe",.scale=0};
    meteor_probe_damage=hf->add_damage(mod,&damage);
    const HfExplosion blast={.size=sizeof blast,.base=HF_EXPLOSION_G23_STUN_DETONATION,
        .name="patchouli_ground_probe",.damage=meteor_probe_damage,.inner_radius=.001f,.outer_radius=.001f,.shockwave_radius=.001f};
    meteor_probe_blast=hf->add_explosion(mod,&blast);
    const HfProjectile bolt={.size=sizeof bolt,.base=HF_PROJECTILE_AR23_LIBERATOR,
        .name="patchouli_ground_probe",.damage=meteor_probe_damage,.impact_explosion=meteor_probe_blast};
    meteor_probe_bolt=hf->add_projectile(mod,&bolt);
    return meteor_probe_damage && meteor_probe_blast && meteor_probe_bolt;
}
