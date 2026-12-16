#pragma once
/* Display-only, never derive a transition from a client's HP or from the
 * music state. 7 is a title discriminator, not another combat phase. */
static const uint64_t phase_title_key=UINT64_C(0x70777469746c6531);
typedef struct {uint32_t kind,until;} PhaseTitleRow;
_Static_assert(sizeof(PhaseTitleRow)==8 && sizeof(PhaseTitleRow)<=HF_SHARE_VALUE_MAX,"title row");
static volatile LONG phase_title_dirty;
static struct {
    uint32_t epoch,network;
    uint64_t published,received;
    bool attempted;
} phase_channel;

/* The game tick consumes the event. The damage path never creates a screen
 * or calls a network API. A packed word keeps the number and local deadline
 * together on the render thread, even through back-to-back transitions. */
static void record_phase_title(unsigned kind,ULONGLONG now)
{
    if (kind!=PW_TITLE_LAST && (kind<2 || kind>4 || last_spell.start)) return;
    const uint64_t title=kind==PW_TITLE_LAST ? PW_TITLE_LAST : ((now+PW_TITLE_MS)<<3)|kind;
    InterlockedExchange64(&boss.phase_title,(LONG64)title);
    InterlockedExchange(&phase_title_dirty,1);
}

static uint64_t live_phase_title(uint64_t title,ULONGLONG now)
{
    const unsigned kind=(unsigned)(title&PW_TITLE_MASK);
    if (title==PW_TITLE_LAST) return title;
    return kind>=2 && kind<=4 && now<(title>>3) ? title : 0;
}

static void reset_phase_title(void)
{
    if (phase_channel.attempted && phase_channel.epoch==combat_epoch &&
        phase_channel.network==boss.network && host_mission() && api->share_set)
        encounter_share_set(owner,phase_title_key,NULL,0);
    memset(&phase_channel,0,sizeof phase_channel);
    InterlockedExchange64(&phase_title_frame,0);
    InterlockedExchange(&phase_title_dirty,0);
}

static uint64_t sample_phase_title(ULONGLONG now,bool host)
{
    if (!boss.entity || boss.entity==INVALID_ENTITY || encounter_over || combat_authority_lost) return 0;
    if (phase_channel.epoch!=combat_epoch || phase_channel.network!=boss.network) {
        memset(&phase_channel,0,sizeof phase_channel);
        phase_channel.epoch=combat_epoch;
        phase_channel.network=boss.network;
    }
    if (host) {
        const uint64_t title=live_phase_title((uint64_t)InterlockedCompareExchange64(&boss.phase_title,0,0),now);
        /* A solo game can become a lobby. The transport resets next_cue_sync
         * on that edge, so publish the original deadline again, never extend it. */
        if (combat_epoch && api->share_set &&
            (title ? (!next_cue_sync || title!=phase_channel.published) : phase_channel.attempted)) {
            const PhaseTitleRow row={(uint32_t)(title&PW_TITLE_MASK),(uint32_t)(title>>3)};
            phase_channel.attempted=true;
            if (!encounter_share_set(owner,phase_title_key,title ? &row : NULL,title ? sizeof row : 0)) {
                phase_channel.published=title;
                phase_channel.attempted=title!=0;
            }
        }
        return title;
    }
    if (!combat_epoch) return 0;
    PhaseTitleRow row={0};
    if (encounter_share_get(owner,phase_title_key,&row,sizeof row)!=sizeof row) return 0;
    /* A peer joining halfway through the 20 s sees just the remaining time.
     * Clock wrap is intentional. Duplicate rows cannot restart a timer. */
    const uint32_t seen=(uint32_t)(phase_channel.received&PW_TITLE_MASK);
    if (row.kind==PW_TITLE_LAST && !row.until) phase_channel.received=PW_TITLE_LAST;
    else if (row.kind>=2 && row.kind<=4 && row.kind>seen) {
        if (!combat_clock_valid) return 0;
        const int32_t left=(int32_t)(row.until-combat_host_tick(now));
        if (left>PW_TITLE_MS) return 0;
        phase_channel.received=((now+(left>0 ? (unsigned)left : 0u))<<3)|row.kind;
    }
    return live_phase_title(phase_channel.received,now);
}

/* Publish to the native striped warning collector, never to HfDraw.
 * The 1.5 s lease is renewed by the game tick even during descent and the
 * finishing hit. A timed phase is never renewed beyond its original end. */
static void publish_phase_title(uint64_t title,ULONGLONG now)
{
    unsigned event=PW_ALERT_COUNT;
    switch (title&PW_TITLE_MASK) {
        case 2:event=PW_PHASE_2;break;
        case 3:event=PW_PHASE_3;break;
        case 4:event=PW_PHASE_4;break;
        case PW_TITLE_LAST:event=PW_LAST_SPELL;break;
    }
    uint64_t frame=0;
    if (event<PW_ALERT_COUNT && live_phase_title(title,now)) {
        if (!pw_alert_installed) pw_poll_alert_binding(now);
        if (pw_alert_installed && pw_alert_slot_next && pw_alert_text_ready(event,now)) {
            uint64_t until=now+1500u;
            if (title!=PW_TITLE_LAST && (title>>3)<until) until=title>>3;
            frame=(until<<3)|event;
        }
    }
    InterlockedExchange64(&phase_title_frame,(LONG64)frame);
}
