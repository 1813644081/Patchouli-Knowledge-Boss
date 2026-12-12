#ifndef PATCHOULI_COMPANION_LIFECYCLE_H
#define PATCHOULI_COMPANION_LIFECYCLE_H
#include <stdbool.h>
#include <stdint.h>
/* A vanished unit is not proof of a kill. Preserve the last confirmed HP for
 * recovery, and latch native death evidence before component removal. */
typedef enum {
    COMP_IDLE,COMP_SPAWNING,COMP_LIVE,COMP_MISSING,COMP_REMOVED,COMP_WAIT,COMP_DEAD,COMP_ENDED
} CompanionState;
typedef struct {
    CompanionState state;
    uint32_t epoch,generation,boss_id;
    uint64_t spawn_update,absent_since,removal_requested;
    uint32_t hit_groups;
    uint64_t suspect_death;
    bool native_kill;
    void *object;
    uint32_t entity,network,unit,life;
    int32_t health,maximum;
    bool seen_alive,health_valid,death_confirmed,removed;
} CompanionLife;
static inline void companion_observe(CompanionLife *state,int32_t health,int32_t maximum,uint32_t life)
{
    if (state->death_confirmed || maximum<=0 || health>maximum || life>16) return;
    const bool was_alive=state->seen_alive;
    state->health=health;state->maximum=maximum;state->life=life;state->health_valid=true;
    if (health>0 && life<2) state->seen_alive=true;
    if (life>=2 || (was_alive && health<=0)) state->death_confirmed=true;
}
static inline int32_t companion_recovery_health(const CompanionLife *state,int32_t full)
{
    return state->health_valid && state->health>0 && state->health<=full ? state->health : full;
}
#endif
