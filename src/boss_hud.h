/* The game thread publishes a complete snapshot for the overlay render thread. */
typedef struct {
    int32_t health, maximum, shield;
    uint32_t phase, finale;
    int32_t familiar_health, familiar_maximum;
    uint32_t familiar_stage;
    uint32_t interlude;
} BossHudSnapshot;
static SRWLOCK hud_lock=SRWLOCK_INIT;
static BossHudSnapshot hud_snapshot;
static int boss_hud_screen;
static bool boss_hud_open;
static int boss_warning_screen;
static bool boss_warning_visible;
#include "boss_warning.h"
static ULONGLONG next_hud_update;
static const uint64_t hud_share_key=UINT64_C(0x7061746368687564);
_Static_assert(sizeof(BossHudSnapshot)<=64,"HUD state exceeds shared table");

static int draw_boss_hud(void *user,const HfDraw *draw,const HfInput *input,float dt)
{
    (void)user;(void)dt;
    if (input->closing) return 0;
    draw_finale_blind(draw);
    BossHudSnapshot state;
    AcquireSRWLockShared(&hud_lock);
    state=hud_snapshot;
    ReleaseSRWLockShared(&hud_lock);
    if (state.maximum<=0 || state.health<=0) return 1;
    const float width=fminf(500,draw->width-80), left=(draw->width-width)*.5f;
    const float ratio=clampf((float)state.health/state.maximum,0,1);
    draw->text(left,204,"PATCHOULI",20,HF_FACE_TITLE,HF_ALIGN_LEFT,HF_RGBA(235,216,255,255));
    char label[96];
    if (state.finale) snprintf(label,sizeof label,"FINALE - STAGE 4");
    else snprintf(label,sizeof label,"STAGE %u / 4",state.phase);
    draw->text(left+width,204,label,18,HF_FACE_BODY,HF_ALIGN_RIGHT,HF_RGBA(224,197,255,255));
    draw->rect(left,221,left+width*ratio,236,HF_RGBA(170,77,213,255),0,0);
    snprintf(label,sizeof label,"%d / %d",state.health,state.maximum);
    draw->text(left,258,label,15,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(225,218,233,255));
    if (state.interlude)
        draw->text(left,280,"击败小恶魔以解除帕秋莉的无敌",16,HF_FACE_BODY,HF_ALIGN_LEFT,HF_RGBA(238,205,255,255));
    if (state.shield>0) {
        const int32_t shield_max=phase_shield_max(state.phase);
        const float shield=clampf((float)state.shield/shield_max,0,1);
        draw->rect(left,238,left+width*shield,245,HF_RGBA(115,82,232,255),0,0);
        snprintf(label,sizeof label,"SHIELD %d / %d",state.shield,shield_max);
        draw->text(left+width,258,label,15,HF_FACE_BODY,HF_ALIGN_RIGHT,HF_RGBA(196,170,255,255));
    }
    if (state.familiar_health>0 && state.familiar_maximum>0) {
        const float familiar_ratio=clampf((float)state.familiar_health/state.familiar_maximum,0,1);
        const float right=draw->width-32, familiar_width=fminf(240,draw->width*.20f);
        draw->text(right-familiar_width,204,"KOAKUMA",18,HF_FACE_TITLE,HF_ALIGN_LEFT,HF_RGBA(255,216,233,255));
        snprintf(label,sizeof label,"STAGE %u / 2",state.familiar_stage);
        draw->text(right,204,label,15,HF_FACE_BODY,HF_ALIGN_RIGHT,HF_RGBA(255,198,222,255));
        draw->rect(right-familiar_width,221,right-familiar_width+familiar_width*familiar_ratio,230,HF_RGBA(216,69,122,255),0,0);
        snprintf(label,sizeof label,"%d / %d",state.familiar_health,state.familiar_maximum);
        draw->text(right,249,label,14,HF_FACE_BODY,HF_ALIGN_RIGHT,HF_RGBA(238,214,229,255));
    }
    return 1;
}

static void reset_boss_hud(void)
{
    AcquireSRWLockExclusive(&hud_lock);
    hud_snapshot=(BossHudSnapshot){0};
    ReleaseSRWLockExclusive(&hud_lock);
    if (boss_hud_open && api->screen_show) api->screen_show(owner,boss_hud_screen,0);
    boss_hud_open=false;
    if (boss_warning_screen && api->ui_set &&
        !api->ui_set(owner,boss_warning_screen,"BossWarning","Visibility","Collapsed")) boss_warning_visible=false;
    if (host_mission() && api->share_set) encounter_share_set(owner,hud_share_key,NULL,0);
    next_hud_update=0;
}

static void tick_boss_hud(ULONGLONG now)
{
    if (!boss_hud_screen || now<next_hud_update) return;
    next_hud_update=now+150u;
    BossHudSnapshot snapshot={0};
    if (host_mission()) {
        int32_t health,maximum;uint32_t life;
        if (boss.entity!=INVALID_ENTITY && (boss.has_target || last_spell.start || familiar_entity) &&
            read_boss_health(&health,&maximum,&life) && life<2 && health>0) {
            snapshot=(BossHudSnapshot){.health=health,.maximum=maximum,.shield=shield_has_native_body ? boss.shield : 0,.phase=boss.phase,
                .finale=last_spell.start!=0,.interlude=meteor_interlude()};
            if (read_familiar_health(&health,&maximum,&life) && life<2 && health>0 && maximum>0) {
                snapshot.familiar_health=health;
                snapshot.familiar_maximum=maximum;
                snapshot.familiar_stage=familiar_stage ? familiar_stage : 1u;
            }
        }
        if (api->share_set) encounter_share_set(owner,hud_share_key,&snapshot,sizeof snapshot);
    } else if (api->share_get) {
        if (encounter_share_get(owner,hud_share_key,&snapshot,sizeof snapshot)!=sizeof snapshot)
            snapshot=(BossHudSnapshot){0};
    }
    if (snapshot.maximum<0 || snapshot.maximum>8*BOSS_HEALTH || snapshot.health>snapshot.maximum ||
        snapshot.phase<1 || snapshot.phase>4) snapshot=(BossHudSnapshot){0};
    if (snapshot.familiar_maximum>FAMILIAR_HEALTH || snapshot.familiar_health>snapshot.familiar_maximum ||
        snapshot.familiar_stage>2) snapshot.familiar_health=0;
    AcquireSRWLockExclusive(&hud_lock);
    hud_snapshot=snapshot;
    ReleaseSRWLockExclusive(&hud_lock);
    const bool visible=(snapshot.health>0 && snapshot.maximum>0) || finale_blind_visible();
    if (boss_warning_screen && api->ui_set && visible!=boss_warning_visible &&
        !api->ui_set(owner,boss_warning_screen,"BossWarning","Visibility",visible ? "Visible" : "Collapsed"))
        boss_warning_visible=visible;
    if (visible!=boss_hud_open && api->screen_show) {
        api->screen_show(owner,boss_hud_screen,visible);
        boss_hud_open=visible;
    }
}

static void register_boss_hud(void)
{
    if (!api->add_screen || !api->screen_show) return;
    const HfScreen screen={.size=sizeof screen,.name="Patchouli Boss HUD",.key=0,.flags=0,.draw=draw_boss_hud};
    boss_hud_screen=api->add_screen(owner,&screen);
    if (api->ui_open) boss_warning_screen=api->ui_open(owner,boss_warning_xaml,HF_UI_OVERLAY);
    PW_LOG(api, owner,"Boss non-modal HUD registration %d",boss_hud_screen);
}
