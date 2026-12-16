#pragma once
/* Game-thread binding. This never reads boss.has_target or the host's
 * engagement distance: each machine evaluates only its own living avatar. */
static bool pw_alert_text_ready(ULONGLONG now)
{
    static bool verified;
    static ULONGLONG retry;
    if (verified) return true;
    if (now<retry) return false;
    retry=now+1000;
    const PwAlertEvent *ev=&pw_alert_events[PW_NEAR_PATCHOULI];
    HfFn_EngineText resolve=hf_fn_EngineText(owner);
    if (!resolve) return false;
    const uint8_t *text=resolve(ev->text_id);
    char copy[sizeof ev->label];
    const size_t length=strlen(ev->label)+1;
    verified=length>1 && length<=sizeof copy && read_value(text,0,copy,length) &&
             !memcmp(copy,ev->label,length);
    return verified;
}

static void pw_tick_alert(uint32_t state,ULONGLONG now)
{
    const uint32_t avatar=local_player_avatar;
    if (state!=HF_STATE_MISSION || !encounter_can_begin() || combat_authority_lost ||
        encounter_over || boss_departure.active || !avatar || avatar==INVALID_ENTITY ||
        !boss.entity || boss.entity==INVALID_ENTITY) {
        if (pw_next_alert_sample || pw_alert_state.inside) pw_reset_alert();
        return;
    }
    if (!pw_alert_installed) pw_poll_alert_binding(now);
    if (!pw_alert_installed || !pw_alert_slot_next || now<pw_next_alert_sample) return;
    pw_next_alert_sample=now+50;
    NativeIdentity body;
    float viewer[3],target[3];
    void *world=NULL;
    int32_t hp=0,maximum=0;
    uint32_t life=0;
    const uint32_t unit=entity_unit(avatar);
    if (!unit || !living_avatar(avatar) || !boss_body_identity(&body) ||
        !read_value(unit_from_handle(unit),0x18,&world,sizeof world) || !world || body.world!=world ||
        !entity_position(avatar,viewer) || !entity_position(body.entity,target) ||
        !read_boss_health(&hp,&maximum,&life) || life>=2 || (hp<=0 && life!=0)) {
        pw_alert_state=(PwAlertState){0};
        InterlockedExchange64(&pw_alert_until,0);
        return;
    }
    const PwAlertIdentity who={avatar,unit,body.entity,body.unit,boss_exit_generation,boss_spawn_update};
    const bool inside=pw_alert_sample(&pw_alert_state,&pw_alert_events[PW_NEAR_PATCHOULI],&who,viewer,target);
    /* A short renewable lease closes the event if tick callbacks stop.
     * The HUD thread receives no positions, entity handles or game pointers. */
    const bool submit=inside && pw_alert_text_ready(now);
    InterlockedExchange64(&pw_alert_until,submit ? (LONG64)(now+1500u) : 0);
}
