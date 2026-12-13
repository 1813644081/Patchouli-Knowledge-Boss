/* Actual atmospheric scattering/cloud parameters, isolated to the boss world.
 * Meteor cloud openings use native coverage/edge parameters, not a filter.
 * Their visual shape still requires game acceptance on each weather type. */
#include "native_render_properties.h"
enum { SKY_NORMAL,SKY_PURPLE,SKY_METEOR,SKY_RESTORE,SKY_FIELDS=8,SKY_SLOTS=16 };
enum { SKY_ATMOSPHERE,SKY_CLOUD_LIGHT,SKY_CLOUD_DYNAMIC,SKY_PROFILES };
static const char sky_atmosphere_mapping[]="core/stingray_renderer/shading_environment_components/atmosphere";
static const char *const sky_mappings[SKY_PROFILES]={sky_atmosphere_mapping,
    "core/stingray_renderer/shading_environment_components/volumetric_clouds_lighting",
    "core/stingray_renderer/shading_environment_components/volumetric_clouds_dynamic"};
/* Current raw mapping f2ad6786f781e1b8 links these property IDs to the named
 * rayleigh_beta, mie_tint_hax and atmosphere_saturation shader constants. */
static const uint32_t sky_field_keys[SKY_FIELDS]={UINT32_C(0x42951e83),UINT32_C(0x2dde1926),UINT32_C(0x8c8790ec),
    UINT32_C(0x820acc70),UINT32_C(0xfc2fcd83),UINT32_C(0x77715be0),UINT32_C(0x6bf1f834),UINT32_C(0xe4a08cfc)};
/* cloud_color, cloud_coverage, high_alt_cloud_coverage, high_alt_cloud_sharpness,
 * cloud_speed: current raw lighting/dynamic mappings, not guessed CB offsets. */
static bool sky_field_applies(unsigned profile,unsigned field)
{return profile==SKY_ATMOSPHERE ? field<3 : profile==SKY_CLOUD_LIGHT ? field==3 : field>=4;}
static unsigned sky_profile(const RenderIdentity *identity)
{
    for (unsigned p=0;p<SKY_PROFILES;++p) if (render_mapping(identity,sky_mappings[p])) return p;
    return SKY_PROFILES;
}
typedef struct {bool owned;unsigned mode;RenderProperty base,last,from;} SkyField;
typedef struct {RenderIdentity identity;SkyField field[SKY_FIELDS];bool used;unsigned profile;} SkySlot;
#if PATCHOULI_PLAYER
static struct {SkySlot slots[SKY_SLOTS];void *world;ULONGLONG next,transition;unsigned mode,cursor;} sky;
#else
static struct {SkySlot slots[SKY_SLOTS];void *world;ULONGLONG next,transition;unsigned mode,cursor;bool logged,missing_logged,restore_warned;} sky;
#endif
#if !PATCHOULI_PLAYER
static unsigned sky_owned_fields(void)
{
    unsigned count=0;for (unsigned i=0;i<SKY_SLOTS;++i) for (unsigned f=0;f<SKY_FIELDS;++f) count+=sky.slots[i].field[f].owned;
    return count;
}
#endif
static RenderProperty sky_tint(const RenderProperty *base,unsigned field,unsigned mode,float blend)
{
    RenderProperty value=*base;
    if (field==2) {value.values[0]*=1.0f+(mode==SKY_METEOR ? .18f : .10f)*blend;return value;}
    if (field>=4) {
        if (mode!=SKY_METEOR) return value;
        if (field==4 || field==5) value.values[0]*=field==4 ? .64f : .48f;
        else if (field==6) value.values[0]=clampf(value.values[0]+.18f,0,1);
        else for (unsigned j=0;j<value.count;++j) value.values[j]*=2.2f;
        for (unsigned j=0;j<value.count;++j) value.values[j]=base->values[j]+(value.values[j]-base->values[j])*blend;
        return value;
    }
    float mean=0;for (unsigned j=0;j<3;++j) mean+=fmaxf(base->values[j],0)/3.0f;
    const float tint[3]={mode==SKY_METEOR ? .48f : .92f,mode==SKY_METEOR ? .045f : .15f,mode==SKY_METEOR ? .66f : 1.16f};
    for (unsigned j=0;j<3;++j) value.values[j]=base->values[j]+(mean*tint[j]-base->values[j])*blend;
    return value;
}
static void reset_encounter_sky(void)
{
    sky.mode=SKY_RESTORE;
    bool pending=false;
    for (unsigned i=0;i<SKY_SLOTS;++i) if (sky.slots[i].used) {
        SkySlot *slot=&sky.slots[i];
        if (render_identity_gone(&slot->identity)) {memset(slot,0,sizeof *slot);continue;}
        RenderProperty mapping;
        if (render_read_property(&slot->identity,UINT32_C(0x8e63db56),&mapping) &&
            (mapping.kind!=3 || strcmp(mapping.text,sky_mappings[slot->profile]))) {memset(slot,0,sizeof *slot);continue;}
        for (unsigned f=0;f<SKY_FIELDS;++f) if (slot->field[f].owned) {
            RenderProperty current;
            /* Preserve a weather/other-mod update that arrived after our last
             * edit; an old encounter must not roll back a newer environment. */
            if (render_read_property(&slot->identity,sky_field_keys[f],&current) &&
                (!render_property_equal(&current,&slot->field[f].last) || render_write_property(&slot->identity,sky_field_keys[f],&slot->field[f].base)))
                slot->field[f].owned=false;
            else pending=true;
        }
    }
    if (pending) {
#if PATCHOULI_PLAYER
        return;
#else
        if (!sky.restore_warned) PW_LOG(api, owner,"[SKY] atmosphere restoration pending; retaining originals for retry");
        sky.restore_warned=true;return;
#endif
    }
#if !PATCHOULI_PLAYER
    if (sky.logged) PW_LOG(api, owner,"[SKY] original atmosphere restored where identity/value still matched");
#endif
    memset(&sky,0,sizeof sky);
}
static void update_encounter_sky(void *world,unsigned mode,ULONGLONG now)
{
    if (mode!=SKY_PURPLE && mode!=SKY_METEOR) {reset_encounter_sky();return;}
    if (sky.world && sky.world!=world) {reset_encounter_sky();if (sky.world) return;}
    sky.world=world;
    if (!render_set_property || !visual_world_active(world)) return;
    if (mode!=sky.mode) {sky.mode=mode;sky.transition=now;sky.next=0;}
    if (now<sky.next) return;
    sky.next=now+100u;
    void *manager=NULL;uint32_t count=0;
    if (!render_manager(world,&manager,&count)) {
#if PATCHOULI_PLAYER
        return;
#else
        if (!sky.missing_logged) PW_LOG(api, owner,"[SKY] current renderer layout unavailable; atmosphere unchanged");
        sky.missing_logged=true;return;
#endif
    }
    /* Bounded discovery across frames; normal worlds contain tens of entries. */
    for (unsigned n=0;n<128 && count>1;++n) {
        if (!sky.cursor || sky.cursor>=count) sky.cursor=1;
        RenderIdentity identity;const uint32_t slot_index=sky.cursor++;
        if (!render_slot(world,manager,slot_index,&identity)) continue;
        const unsigned profile=sky_profile(&identity);if (profile==SKY_PROFILES) continue;
        unsigned free_slot=SKY_SLOTS;bool known=false;
        for (unsigned i=0;i<SKY_SLOTS;++i) {
            if (!sky.slots[i].used && free_slot==SKY_SLOTS) free_slot=i;
            if (sky.slots[i].used && sky.slots[i].identity.manager==manager && sky.slots[i].identity.slot==identity.slot &&
                sky.slots[i].identity.entity==identity.entity && sky.slots[i].identity.instance==identity.instance) known=true;
        }
        if (!known && free_slot<SKY_SLOTS) sky.slots[free_slot]=(SkySlot){.identity=identity,.used=true,.profile=profile};
        if (sky.cursor>=count) break;
    }
#if !PATCHOULI_PLAYER
    unsigned edited=0;
#endif
    const float blend=clampf((float)(now-sky.transition)/1200.0f,0,1);
    for (unsigned i=0;i<SKY_SLOTS;++i) if (sky.slots[i].used) {
        SkySlot *slot=&sky.slots[i];
        if (!render_mapping(&slot->identity,sky_mappings[slot->profile])) {
            if (render_identity_gone(&slot->identity)) memset(slot,0,sizeof *slot);
            continue;
        }
        for (unsigned f=0;f<SKY_FIELDS;++f) {
            if (!sky_field_applies(slot->profile,f)) continue;
            SkyField *field=&slot->field[f];RenderProperty current;
            const unsigned channels=f<2 || f==3 ? 3 : f==7 ? 2 : 1;
            if (!render_read_property(&slot->identity,sky_field_keys[f],&current) ||
                current.kind!=(channels>1 ? 4u : 2u) || current.count!=channels) continue;
            if (!field->owned || !render_property_equal(&current,&field->last)) {field->base=current;field->from=current;}
            if (field->mode!=mode) {field->mode=mode;field->from=current;}
            RenderProperty wanted=sky_tint(&field->base,f,mode,1);
            for (unsigned c=0;c<wanted.count;++c) wanted.values[c]=field->from.values[c]+(wanted.values[c]-field->from.values[c])*blend;
            if (render_property_equal(&wanted,&current) || render_write_property(&slot->identity,sky_field_keys[f],&wanted)) {
                field->owned=true;field->last=wanted;PW_DEV(++edited);
            }
        }
    }
#if !PATCHOULI_PLAYER
    if (edited && !sky.logged) {
        PW_LOG(api, owner,"[SKY] native atmosphere/cloud parameters bound in encounter world; fields=%u (visual acceptance pending)",edited);sky.logged=true;
    }
#endif
}
