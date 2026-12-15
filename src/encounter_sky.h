/* Runtime sky for the verified encounter world only. Property IDs come from
 * Build 25480438 shading-environment mappings, checked against shader reflection.
 * The game owns the textures, sun, exposure, fog and post-processing. */
#include "native_render_properties.h"
enum { SKY_NORMAL,SKY_PURPLE,SKY_METEOR,SKY_RESTORE,SKY_SLOTS=16,SKY_FADE_MS=1200 };
enum { SKY_ATMOSPHERE,SKY_CLOUD_LIGHT,SKY_CLOUD_DYNAMIC,SKY_DAYLIGHT,SKY_BOX,SKY_PROFILES };
enum {
    SKY_BETA,SKY_MIE,SKY_SATURATION,SKY_CLOUD_COLOR,SKY_COVERAGE,SKY_HIGH_COVERAGE,
    SKY_SHARPNESS,SKY_WIND,SKY_RAYLEIGH,SKY_VISTA,SKY_AIR_LIGHT,SKY_HIGH_LIGHT,
    SKY_BOX_LOW,SKY_BOX_MID,SKY_BOX_HIGH,SKY_BOX_INTENSITY,SKY_FIELDS
};
static const char sky_atmosphere_mapping[]="core/stingray_renderer/shading_environment_components/atmosphere";
static const char *const sky_mappings[SKY_PROFILES]={
    sky_atmosphere_mapping,
    "core/stingray_renderer/shading_environment_components/volumetric_clouds_lighting",
    "core/stingray_renderer/shading_environment_components/volumetric_clouds_dynamic",
    "rendering/components/time_of_day_utility",
    "rendering/components/skybox_effect"
};
static const struct {uint32_t key;unsigned profile,channels;} sky_specs[SKY_FIELDS]={
    [SKY_BETA]         ={0x42951e83u,SKY_ATMOSPHERE,3}, /* rayleigh_beta: fallback on older profiles */
    [SKY_MIE]          ={0x2dde1926u,SKY_ATMOSPHERE,3},
    [SKY_SATURATION]   ={0x8c8790ecu,SKY_ATMOSPHERE,1},
    [SKY_CLOUD_COLOR]  ={0x820acc70u,SKY_CLOUD_LIGHT,3},
    [SKY_COVERAGE]     ={0xfc2fcd83u,SKY_CLOUD_DYNAMIC,1},
    [SKY_HIGH_COVERAGE]={0x77715be0u,SKY_CLOUD_DYNAMIC,1},
    [SKY_SHARPNESS]    ={0x6bf1f834u,SKY_CLOUD_DYNAMIC,1},
    [SKY_WIND]         ={0xe4a08cfcu,SKY_CLOUD_DYNAMIC,2},
    [SKY_RAYLEIGH]     ={0x74d0d89au,SKY_ATMOSPHERE,3}, /* rayleigh_tint_hax */
    [SKY_VISTA]        ={0xc9a9673eu,SKY_CLOUD_DYNAMIC,3},
    [SKY_AIR_LIGHT]    ={0x6e06bf4du,SKY_DAYLIGHT,3},
    [SKY_HIGH_LIGHT]   ={0x41420681u,SKY_DAYLIGHT,3},
    [SKY_BOX_LOW]      ={0x49287e51u,SKY_BOX,3}, /* skybox_effect_color0..2 */
    [SKY_BOX_MID]      ={0x049727deu,SKY_BOX,3},
    [SKY_BOX_HIGH]     ={0xf94e518bu,SKY_BOX,3},
    [SKY_BOX_INTENSITY]={0xd960df09u,SKY_BOX,1}
};
typedef struct {
    bool owned,unconfirmed;
    unsigned mode;
    RenderProperty base,last,from,attempt;
} SkyField;
typedef struct {RenderIdentity identity;SkyField field[SKY_FIELDS];bool used;unsigned profile,armed;} SkySlot;
_Static_assert(SKY_FIELDS<=32,"sky field mask");
static struct {
    SkySlot slots[SKY_SLOTS];
    void *world,*manager;
    ULONGLONG next,transition,rediscover;
    unsigned mode,cursor,count;
    float blend;
#if !PATCHOULI_PLAYER
    bool logged,missing_logged,restore_warned;
#endif
} sky;
#if !PATCHOULI_PLAYER
static unsigned sky_owned_fields(void)
{
    unsigned count=0;
    for (unsigned i=0;i<SKY_SLOTS;++i)
        for (unsigned f=0;f<SKY_FIELDS;++f) count+=sky.slots[i].field[f].owned;
    return count;
}
#endif

/* Purple zenith, warmer violet haze, pale cloud crests. Keep HDR scaling and
 * the time-of-day brightness of each source. The skybox shader adds its own
 * 75x multiplier after applying the native noise mask, so keep the floor low. */
static RenderProperty sky_target(const RenderProperty *base,unsigned field,unsigned mode)
{
    const bool dark=mode==SKY_METEOR;
    RenderProperty value=*base;
    if (field==SKY_SATURATION) value.values[0]*=dark ? 1.18f : 1.10f;
    else if (field>=SKY_COVERAGE && field<=SKY_WIND) {
        if (!dark) return value;
        if (field==SKY_COVERAGE || field==SKY_HIGH_COVERAGE) value.values[0]*=field==SKY_COVERAGE ? .64f : .48f;
        else if (field==SKY_SHARPNESS) value.values[0]=clampf(value.values[0]+.18f,0,1);
        else for (unsigned j=0;j<value.count;++j) value.values[j]*=2.2f;
    } else if (field==SKY_BOX_INTENSITY) {
        value.values[0]=fmaxf(base->values[0],dark ? .024f : .036f);
    } else {
        static const float palette[SKY_FIELDS][3]={
            [SKY_BETA]      ={.86f,.28f,1.0f},
            [SKY_MIE]       ={.95f,.52f,1.0f},
            [SKY_CLOUD_COLOR]={.88f,.65f,1.0f},
            /* Warm sunlight boosts red by roughly 2x in the captured
             * atmosphere pass. Leave headroom for blue at midday. */
            [SKY_RAYLEIGH]  ={.46f,.16f,1.20f},
            [SKY_VISTA]     ={.81f,.57f,1.0f},
            [SKY_AIR_LIGHT] ={.96f,.81f,1.0f},
            [SKY_HIGH_LIGHT]={.90f,.75f,1.0f},
            [SKY_BOX_LOW]   ={.71f,.26f,1.0f},
            [SKY_BOX_MID]   ={.54f,.20f,.95f},
            [SKY_BOX_HIGH]  ={.89f,.44f,1.0f}
        };
        const float peak=fmaxf(0,fmaxf(base->values[0],fmaxf(base->values[1],base->values[2])));
        for (unsigned j=0;j<3;++j) {
            float tint=palette[field][j];
            if (dark && field!=SKY_AIR_LIGHT && field!=SKY_HIGH_LIGHT) tint*=j==1 ? .38f : .66f;
            value.values[j]=peak*tint;
        }
    }
    return value;
}
static bool sky_read_profile(const RenderIdentity *id,unsigned *profile)
{
    RenderProperty map;
    if (!render_read_property(id,0x8e63db56u,&map)) return false;
    *profile=SKY_PROFILES;
    if (map.kind==3) {
        for (unsigned p=0;p<SKY_PROFILES;++p)
            if (!strcmp(map.text,sky_mappings[p])) {*profile=p;break;}
    }
    return true;
}
static bool sky_read_field(const SkySlot *slot,unsigned f,RenderProperty *value)
{
    const unsigned channels=sky_specs[f].channels;
    return render_read_property(&slot->identity,sky_specs[f].key,value) &&
           value->kind==(channels==1 ? 2u : 4u) && value->count==channels;
}
#include "sky_weather.h"

/* A setter may have succeeded even if its immediate readback failed. Resolve
 * that case before treating the next observed color as a weather change. */
static void sky_observe(SkyField *field,const RenderProperty *current)
{
    if (field->unconfirmed) {
        field->unconfirmed=false;
        if (render_property_equal(current,&field->attempt)) {
            field->owned=true;
            field->last=field->attempt;
        }
    }
    if (field->owned && !render_property_equal(current,&field->last)) field->owned=false;
}
static bool sky_release_field(SkySlot *slot,unsigned f)
{
    SkyField *field=&slot->field[f];
    if (field->owned || field->unconfirmed) {
        RenderProperty current;
        if (!render_read_property(&slot->identity,sky_specs[f].key,&current)) return false;
        sky_observe(field,&current);
        /* Only undo the exact value set by this encounter. */
        if (field->owned && !render_property_equal(&current,&field->base) &&
            !render_write_property(&slot->identity,sky_specs[f].key,&field->base)) return false;
    }
    *field=(SkyField){0};
    return true;
}
static bool sky_release_slot(SkySlot *slot)
{
    slot->armed=0;
    bool ok=true;
    /* On shutdown reduce the overlay strength before restoring its colors. */
    for (unsigned n=SKY_FIELDS;n>0;--n)
        if (sky_specs[n-1].profile==slot->profile && !sky_release_field(slot,n-1)) ok=false;
    return ok;
}
static void reset_encounter_sky(void)
{
    sky_suspend_weather();
    sky.mode=SKY_RESTORE;
    bool pending=false;
    for (unsigned i=0;i<SKY_SLOTS;++i) if (sky.slots[i].used) {
        SkySlot *slot=&sky.slots[i];
        unsigned profile;
        if (!render_identity_gone(&slot->identity)) {
            if (!sky_read_profile(&slot->identity,&profile)) {pending=true;continue;}
            if (profile==slot->profile && !sky_release_slot(slot)) {pending=true;continue;}
        }
        *slot=(SkySlot){0};
    }
    if (pending) {
#if !PATCHOULI_PLAYER
        if (!sky.restore_warned) PW_LOG(api,owner,"[SKY] restoration pending; retaining originals for retry");
        sky.restore_warned=true;
#endif
        return;
    }
#if !PATCHOULI_PLAYER
    if (sky.logged) PW_LOG(api,owner,"[SKY] original sky restored where identity/value still matched");
#endif
    memset(&sky,0,sizeof sky);
}
/* One mapping read per candidate. Refresh known identities every update and
 * discover late-loaded components in bounded batches, even with a stable count. */
static void sky_discover(void *manager,uint32_t count,ULONGLONG now)
{
    if (manager!=sky.manager || count!=sky.count) {
        sky.manager=manager;sky.count=count;sky.cursor=1;sky.rediscover=0;
    }
    for (unsigned i=0;i<SKY_SLOTS;++i) {
        SkySlot *slot=&sky.slots[i];
        if (!slot->used) continue;
        unsigned profile;
        if (render_identity_gone(&slot->identity) ||
            (sky_read_profile(&slot->identity,&profile) && profile!=slot->profile)) {
            *slot=(SkySlot){0};
            sky.rediscover=0;
        }
    }
    if (now<sky.rediscover) return;
    for (unsigned n=0;n<128 && sky.cursor<count;++n) {
        const unsigned index=sky.cursor++;
        unsigned free_slot=SKY_SLOTS;
        bool known=false;
        for (unsigned i=0;i<SKY_SLOTS;++i) {
            if (!sky.slots[i].used && free_slot==SKY_SLOTS) free_slot=i;
            if (sky.slots[i].used && sky.slots[i].identity.slot==index) {known=true;break;}
        }
        if (known || free_slot==SKY_SLOTS) continue;
        RenderIdentity id;
        unsigned profile;
        if (render_slot(sky.world,manager,index,&id) && sky_read_profile(&id,&profile) && profile<SKY_PROFILES)
            sky.slots[free_slot]=(SkySlot){.identity=id,.used=true,.profile=profile};
    }
    if (sky.cursor>=count) {sky.cursor=1;sky.rediscover=now+1000u;}
}
static bool sky_apply_field(SkySlot *slot,unsigned f,const RenderProperty *current,float blend)
{
    SkyField *field=&slot->field[f];
    sky_observe(field,current);
    if (!field->owned) field->base=*current;
    if (f>=SKY_COVERAGE && f<=SKY_WIND && sky.mode==SKY_PURPLE &&
        (!field->mode || (field->mode!=SKY_METEOR && !field->owned && blend>=1.0f))) {
        /* Ordinary weather owns cloud motion outside the meteor transition. */
        *field=(SkyField){0};
        return true;
    }
    if (field->mode!=sky.mode) {
        /* A weather pass can replace current just before a phase switch. */
        field->from=field->last.kind==current->kind && field->last.count==current->count ? field->last : *current;
        field->mode=sky.mode;
    }
    RenderProperty wanted=sky_blended(field,&field->base,f,blend);
    const bool changed=!render_property_equal(&wanted,&field->base);
    if (render_property_equal(&wanted,current)) {
        if (changed) slot->armed|=1u<<f;
        field->last=wanted;
        return true;
    }
    if (!render_write_property(&slot->identity,sky_specs[f].key,&wanted)) {
        field->attempt=wanted;field->unconfirmed=true;
        return false;
    }
    field->owned=changed;
    if (changed) slot->armed|=1u<<f;
    field->last=wanted;
    return true;
}
static void sky_apply_box(SkySlot *slot,float blend)
{
    /* This pass is optional. Do not enable it, install textures or increase
     * brightness if the native gradient or its noise source is incomplete. */
    RenderProperty enabled,texture,values[4];
    if (!render_read_property(&slot->identity,0x05f6691cu,&enabled) ||
        !render_read_property(&slot->identity,0xaf186ce9u,&texture)) return;
    if (enabled.kind!=1 || !enabled.values[0] || texture.kind!=3 || !texture.text[0]) {
        sky_release_slot(slot);return;
    }
    for (unsigned f=SKY_BOX_LOW;f<=SKY_BOX_INTENSITY;++f) {
        if (!sky_read_field(slot,f,&values[f-SKY_BOX_LOW])) {sky_release_slot(slot);return;}
    }
    for (unsigned f=SKY_BOX_LOW;f<SKY_BOX_INTENSITY;++f) {
        if (!sky_apply_field(slot,f,&values[f-SKY_BOX_LOW],blend)) {sky_release_slot(slot);return;}
    }
    /* Only boost the verified noise_ion2 texture. Other active gradients
     * can take the palette while retaining their own authored brightness. */
    if (api->resource_hash && api->resource_hash(texture.text)==UINT64_C(0x2574e7817702f77c))
        sky_apply_field(slot,SKY_BOX_INTENSITY,&values[SKY_BOX_INTENSITY-SKY_BOX_LOW],blend);
    else sky_release_field(slot,SKY_BOX_INTENSITY);
}
static void sky_apply_scene(float blend)
{
    bool air=false,valid[SKY_SLOTS]={false};
    for (unsigned i=0;i<SKY_SLOTS;++i) {
        SkySlot *slot=&sky.slots[i];
        unsigned profile;
        slot->armed=0;
        if (!slot->used || !sky_read_profile(&slot->identity,&profile) || profile!=slot->profile) continue;
        if (profile==SKY_ATMOSPHERE) {
            RenderProperty enabled;
            if (!render_read_property(&slot->identity,0x214b0356u,&enabled)) continue;
            if (enabled.kind && (enabled.kind!=1 || !enabled.values[0])) {
                sky_release_slot(slot);continue;
            }
            air=true;
        }
        valid[i]=true;
    }
    for (unsigned i=0;i<SKY_SLOTS;++i) if (valid[i]) {
        SkySlot *slot=&sky.slots[i];
        if (slot->profile==SKY_BOX) {sky_apply_box(slot,blend);continue;}
        if (slot->profile==SKY_DAYLIGHT && !air) {sky_release_slot(slot);continue;}
        RenderProperty tint={0};
        if (slot->profile==SKY_ATMOSPHERE &&
            !render_read_property(&slot->identity,sky_specs[SKY_RAYLEIGH].key,&tint)) continue;
        for (unsigned f=0;f<SKY_FIELDS;++f) {
            if (sky_specs[f].profile!=slot->profile) continue;
            /* With dedicated tint available leave physical extinction alone. */
            if (f==SKY_BETA && tint.kind) {sky_release_field(slot,f);continue;}
            RenderProperty current;
            if (sky_read_field(slot,f,&current)) sky_apply_field(slot,f,&current,blend);
        }
    }
}
static void update_encounter_sky(void *world,unsigned mode,ULONGLONG now)
{
    sky_suspend_weather();
    if (mode!=SKY_PURPLE && mode!=SKY_METEOR) {reset_encounter_sky();return;}
    if (sky.world && (sky.world!=world || sky.mode==SKY_RESTORE)) {
        reset_encounter_sky();if (sky.world) return;
    }
    if (!render_set_property || !visual_world_active(world)) return;
    sky.world=world;
    if (mode!=sky.mode) {sky.mode=mode;sky.transition=now;sky.next=0;}
    void *manager=NULL;uint32_t count=0;
    if (!render_manager(world,&manager,&count)) {
#if !PATCHOULI_PLAYER
        if (!sky.missing_logged) PW_LOG(api,owner,"[SKY] renderer unavailable; sky unchanged");
        sky.missing_logged=true;
#endif
        return;
    }
    /* Discovery can be throttled. Color updates must follow every game
     * frame, including weather changes that bypass the property setter. */
    if (now>=sky.next || manager!=sky.manager || count!=sky.count) {
        sky_discover(manager,count,now);
        sky.next=now+100u;
    }
    const float t=clampf((float)(now-sky.transition)/(float)SKY_FADE_MS,0,1);
    sky.blend=t*t*(3.0f-2.0f*t);
    sky_apply_scene(sky.blend);
    if (original_sky_property && sky.world==world && sky.mode==mode)
        InterlockedExchange(&sky_update_thread,(LONG)GetCurrentThreadId());
#if !PATCHOULI_PLAYER
    if (!sky.logged && sky_owned_fields()) {
        PW_LOG(api,owner,"[SKY] native sky fields verified by readback: %u (visual acceptance pending)",sky_owned_fields());
        sky.logged=true;
    }
#endif
}
