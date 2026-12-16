#pragma once
/* Display-only candidates. The original briefing designation remains the
 * proximity text. Two unspawned private definitions hold the four titles. */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <string.h>

typedef struct {
    char label[64];
    uint32_t text_id;
    float enter_m, leave_m;
    uint32_t priority;
    float colour[4];
} PwAlertEvent;

enum { PW_NEAR_PATCHOULI, PW_PHASE_2, PW_PHASE_3, PW_PHASE_4, PW_LAST_SPELL, PW_ALERT_COUNT };
enum { PW_TITLE_MS=20000, PW_TITLE_LAST=7, PW_TITLE_MASK=7 };
_Static_assert(PW_ALERT_COUNT<=8,"alert lease stores a three-bit event index");
#define PW_PHASE_NAME_A "codex/ring_warden/alerts/phase_alert_a"
#define PW_PHASE_NAME_B "codex/ring_warden/alerts/phase_alert_b"
#define PW_PHASE_2_ID UINT32_C(0xd9be40df)
#define PW_PHASE_3_ID UINT32_C(0xd9be40da)
#define PW_PHASE_4_ID UINT32_C(0xc1c770c2)
#define PW_LAST_SPELL_ID UINT32_C(0xc1c770c7)
#define PW_ENCOUNTER_COLOUR {1.0f,1.0f,188.0f/255.0f,18.0f/255.0f}
#define PW_BRIEFING_NAME "codex/ring_warden/objective/briefing"
#define PW_NEAR_TEXT_ID UINT32_C(0x9dd80a06) /* high32(Murmur64A(name+"#text")) ^ 4 */
static const PwAlertEvent pw_alert_events[PW_ALERT_COUNT] = {
    [PW_NEAR_PATCHOULI] = {
        .label = "Unknown Energy Source Detected", .text_id = PW_NEAR_TEXT_ID,
        .enter_m = 100.0f, .leave_m = 115.0f,
        .priority=0u,.colour=PW_ENCOUNTER_COLOUR
    },
    /* Ordinary proximity is priority 0. Native evacuation timers are 10. */
    [PW_PHASE_2]={.label="Phase 2",.text_id=PW_PHASE_2_ID,.priority=1u,.colour=PW_ENCOUNTER_COLOUR},
    [PW_PHASE_3]={.label="Phase 3",.text_id=PW_PHASE_3_ID,.priority=1u,.colour=PW_ENCOUNTER_COLOUR},
    [PW_PHASE_4]={.label="Phase 4",.text_id=PW_PHASE_4_ID,.priority=1u,.colour=PW_ENCOUNTER_COLOUR},
    [PW_LAST_SPELL]={.label="Last Spell",.text_id=PW_LAST_SPELL_ID,.priority=1u,.colour=PW_ENCOUNTER_COLOUR},
};
#undef PW_ENCOUNTER_COLOUR

static inline bool pw_is_alert_text(uint32_t id)
{
    for (unsigned i=0;i<PW_ALERT_COUNT;++i) if (id==pw_alert_events[i].text_id) return true;
    return false;
}

/* Only stable identities cross samples. Never retain world, HUD or unit pointers. */
typedef struct {
    uint32_t player, player_unit, target, target_unit, generation;
    uint64_t spawn_update;
} PwAlertIdentity;
typedef struct { PwAlertIdentity who; bool inside; } PwAlertState;

static inline bool pw_alert_sample(PwAlertState *s,const PwAlertEvent *e,
                                   const PwAlertIdentity *who,const float viewer[3],const float target[3])
{
    if (!who || !who->player || !who->target || !who->player_unit || !who->target_unit ||
        who->player==UINT32_MAX || who->target==UINT32_MAX || who->player==who->target ||
        !viewer || !target || !e || !isfinite(e->enter_m) || !isfinite(e->leave_m) ||
        e->enter_m<=0 || e->enter_m>=e->leave_m) {
        *s=(PwAlertState){0};
        return false;
    }
    const bool continuous=s->inside && who->player==s->who.player && who->player_unit==s->who.player_unit &&
        who->target==s->who.target && who->target_unit==s->who.target_unit &&
        who->generation==s->who.generation && who->spawn_update==s->who.spawn_update;
    double square=0;
    for (unsigned i=0;i<3;++i) {
        const double delta=(double)viewer[i]-target[i];
        square+=delta*delta;
    }
    const double radius=continuous ? e->leave_m : e->enter_m;
    s->inside=isfinite(square) && square<=radius*radius;
    s->who=*who;
    return s->inside;
}

/* Build 25480438. The HUD owns both arrays. Only an unused transient row
 * and its count can be written. Keep the last 15 opaque bytes like vanilla. */
enum { PW_FRAME_OFFSET=0x16400, PW_ROW_LIMIT=16, PW_RESERVED_LATER=5 };
typedef struct {
    uint32_t priority, id;
    float colour[4], seconds;
    uint8_t timed, opaque[15];
} PwHudRow;
typedef struct {
    PwHudRow current[PW_ROW_LIMIT];
    uint32_t count;
    PwHudRow retained[PW_ROW_LIMIT];
    uint32_t retained_count;
} PwHudFrame;
_Static_assert(sizeof(PwHudRow)==0x2c && offsetof(PwHudRow,id)==4 &&
               offsetof(PwHudRow,colour)==8 && offsetof(PwHudRow,seconds)==0x18 &&
               offsetof(PwHudRow,timed)==0x1c && offsetof(PwHudRow,opaque)==0x1d,"native row");
_Static_assert(PW_FRAME_OFFSET+offsetof(PwHudFrame,count)==0x166c0 &&
               PW_FRAME_OFFSET+offsetof(PwHudFrame,retained)==0x166c4 &&
               PW_FRAME_OFFSET+offsetof(PwHudFrame,retained_count)==0x16984 &&
               PW_FRAME_OFFSET+sizeof(PwHudFrame)==0x16988,"native frame");

static inline bool pw_alert_has_id(const PwHudRow *rows,uint32_t count,uint32_t id)
{
    for (uint32_t i=0;i<count;++i) if (rows[i].id==id) return true;
    return false;
}

static inline bool pw_alert_append(PwHudFrame *f,const PwAlertEvent *ev)
{
    if (!f || !ev || !ev->text_id) return false;
    const uint32_t n=f->count, old=f->retained_count;
    if (n>=PW_ROW_LIMIT-PW_RESERVED_LATER || old>PW_ROW_LIMIT ||
        pw_alert_has_id(f->current,n,ev->text_id)) return false;
    /* Native merge inserts new ids before it retires expired rows. Bound
     * the union as well as the input. Keep room for all later native paths. */
    uint32_t merged=old+!pw_alert_has_id(f->retained,old,ev->text_id);
    for (uint32_t i=0;i<n;++i)
        if (!pw_alert_has_id(f->retained,old,f->current[i].id) &&
            !pw_alert_has_id(f->current,i,f->current[i].id)) ++merged;
    if (merged+PW_RESERVED_LATER>PW_ROW_LIMIT) return false;
    PwHudRow row={.priority=ev->priority,.id=ev->text_id};
    memcpy(row.colour,ev->colour,sizeof row.colour);
    memcpy(&f->current[n],&row,offsetof(PwHudRow,opaque));
    f->count=n+1;
    return true;
}

/* With two native display slots, keep a slot for other game alerts. A
 * higher priority insertion in this build can duplicate an earlier row
 * while multiple lower priority rows are being shifted. Never rewrite the
 * retained list: stop renewing a duplicate until native removal catches up. */
static inline void pw_collect_alerts(PwHudFrame *f,unsigned event,bool nearby)
{
    if (!f || f->count>PW_ROW_LIMIT || f->retained_count>PW_ROW_LIMIT) return;
    const bool phase=event>PW_NEAR_PATCHOULI && event<PW_ALERT_COUNT;
    const PwAlertEvent *ev=phase ? &pw_alert_events[event] : NULL;
    unsigned old_phase=0,old_near=0,lower=0;
    unsigned other=0;
    for (unsigned i=0;i<f->retained_count;++i) {
        const PwHudRow *row=&f->retained[i];
        if (!row->id) continue;
        old_near+=row->id==PW_NEAR_TEXT_ID;
        old_phase+=phase && row->id==ev->text_id;
        lower+=phase && row->priority<ev->priority;
        other+=!pw_is_alert_text(row->id);
    }
    for (unsigned i=0;phase && i<f->count;++i) {
        const PwHudRow *row=&f->current[i];
        if (!row->id) continue;
        if (pw_alert_has_id(f->retained,f->retained_count,row->id) ||
            pw_alert_has_id(f->current,i,row->id)) continue;
        other+=!pw_is_alert_text(row->id);
        lower+=row->priority<ev->priority;
    }
    /* When both stock slots are busy, wait locally. The absolute expiry
     * is tested again at every collection, never on first admission. */
    if (phase && other<2 && (old_phase==1 || (!old_phase && lower<2)))
        (void)pw_alert_append(f,ev);
    if (nearby && old_near<2 && (!phase || !other))
        (void)pw_alert_append(f,&pw_alert_events[PW_NEAR_PATCHOULI]);
}
