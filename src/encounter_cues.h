/* The original globe/interlude flags keep their four-byte layout.
 * The title has its own scoped row. Neither carries health or shield values. */
enum { CUE_GLOBE=1u, CUE_INTERLUDE=2u };
static const uint64_t encounter_cue_key=UINT64_C(0x7061746368667873);
static ULONGLONG next_cue_sync;
static bool remote_globe_visible;
static volatile LONG interlude_hint;
static int cue_screen;
static bool cue_screen_open;
#include "phase_title.h"

static int draw_encounter_cues(void *user,const HfDraw *draw,const HfInput *input,float dt)
{
    (void)user;(void)dt;
    if (input && input->closing) return 0;
    draw_finale_blind(draw);
    if (draw && draw->text && InterlockedCompareExchange(&interlude_hint,0,0)) {
        const float left=(draw->width-fminf(500,draw->width-80))*.5f;
        draw->text(left,280,"击败小恶魔以解除帕秋莉的无敌",16,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(238,205,255,255));
    }
    return 1;
}

static void show_encounter_cues(bool hint,bool blind)
{
    InterlockedExchange(&interlude_hint,hint);
    const bool visible=hint || blind;
    if (cue_screen && api->screen_show && visible!=cue_screen_open) {
        api->screen_show(owner,cue_screen,visible);
        cue_screen_open=visible;
    }
}

static void reset_encounter_cues(void)
{
    reset_phase_title();
    show_encounter_cues(false,false);
    if (next_cue_sync && host_mission() && api->share_set)
        encounter_share_set(owner,encounter_cue_key,NULL,0);
    next_cue_sync=0;
    remote_globe_visible=false;
}

static void tick_encounter_cues(ULONGLONG now)
{
    const uint64_t title_before=(uint64_t)InterlockedCompareExchange64(&phase_title_frame,0,0);
    if (!InterlockedExchange(&phase_title_dirty,0) && now<next_cue_sync &&
        (!title_before || now<(title_before>>3))) return;
    uint32_t flags=0;
    const bool host=host_mission();
    publish_phase_title(sample_phase_title(now,host),now);
    next_cue_sync=now+150u;
    if (host) {
        if (boss.entity!=INVALID_ENTITY && !encounter_over && !last_spell.start &&
            (boss.has_target || familiar_entity)) {
            if (shield_has_native_body && boss.shield>0) flags|=CUE_GLOBE;
            if (meteor_interlude()) flags|=CUE_INTERLUDE;
        }
        if (combat_epoch && api->share_set)
            encounter_share_set(owner,encounter_cue_key,&flags,sizeof flags);
    } else if (boss.entity==INVALID_ENTITY || encounter_over || remote_finale_stage ||
               encounter_share_get(owner,encounter_cue_key,&flags,sizeof flags)!=sizeof flags ||
               (flags & ~(CUE_GLOBE|CUE_INTERLUDE))) {
        flags=0;
    }
    remote_globe_visible=!host && (flags&CUE_GLOBE);
    show_encounter_cues((flags&CUE_INTERLUDE)!=0,finale_blind_visible());
}

static void register_encounter_cues(void)
{
    if (!api->add_screen || !api->screen_show) return;
    const HfScreen screen={.size=sizeof screen,.name="Patchouli Encounter Effects",.draw=draw_encounter_cues};
    cue_screen=api->add_screen(owner,&screen);
}
