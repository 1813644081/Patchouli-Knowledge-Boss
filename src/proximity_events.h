#pragma once
/* A display-only event. No network entity, encounter, weather or health bar.
 * One compiled row per local condition. HellForge registers the label in
 * the otherwise unused designation of our private briefing text container. */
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

enum { PW_NEAR_PATCHOULI, PW_ALERT_COUNT };
#define PW_BRIEFING_NAME "codex/ring_warden/objective/briefing"
#define PW_NEAR_TEXT_ID UINT32_C(0x9dd80a06) /* high32(Murmur64A(name+"#text")) ^ 4 */
static const PwAlertEvent pw_alert_events[PW_ALERT_COUNT] = {
    [PW_NEAR_PATCHOULI] = {
        .label = "Unknown Energy Source Detected", .text_id = PW_NEAR_TEXT_ID,
        .enter_m = 100.0f, .leave_m = 115.0f,
        .priority = 0u, .colour = {1.0f, 1.0f, 188.0f/255.0f, 18.0f/255.0f}
    }
};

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
