#ifndef PATCHOULI_COMBAT_H
#define PATCHOULI_COMBAT_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

enum {
    BOSS_HEALTH = 150000, FAMILIAR_HEALTH = 25000, PHASE_SHIELD = 5000, EARLY_PHASE_SHIELD = 10000,
    SHIELD_RECOVERY_MS = 25000, MOON_WINDUP_MS = 1770, MAX_VOLLEY = 64, ELEMENT_COUNT = 5,
    MAX_SMALL_STONES = 15,
    STONE_REST_MS = 3300, LAST_BARRAGE_MS = 30000, LAST_BLIND_DELAY_MS = 2000, LAST_FLASH_DELAY_MS = 1500, LAST_BLIND_MS = 2000,
    LAST_BEAM_AFTER_BLIND_MS = 1200, LAST_EXIT_MS = LAST_BARRAGE_MS + LAST_BLIND_DELAY_MS +
                                                 LAST_BLIND_MS + LAST_BEAM_AFTER_BLIND_MS,
    /* Armour classes on the game's 0-10 scale. */
    ARMOR_MAGIC_CIRCLE = 3, ARMOR_HEAD = 3, ARMOR_TORSO = 2, ARMOR_LIMB = 2,
    ARMOR_SMALL_STONE = 2, ARMOR_CRYSTAL_TURRET = 2
};
static inline int32_t phase_shield_max(unsigned phase) { return phase==4 ? PHASE_SHIELD : EARLY_PHASE_SHIELD; }
#define FULL_TURN 6.283185307f

/* Helldivers armour: penetration below the class ricochets, equal to it does
 * half damage, above it does full damage. The direct-angle value is used
 * because the supplement has no impact angle. */
static inline int32_t armor_impact(int32_t damage, uint32_t penetration, uint32_t armor)
{
    if (damage <= 0 || !armor) return damage > 0 ? damage : 0;
    if (penetration < armor) return 0;
    if (penetration == armor) return (damage + 1) / 2;
    return damage;
}


typedef struct {
    int32_t health;
    unsigned stones;
} PartyTuning;

static inline PartyTuning party_tuning(unsigned players, bool extended)
{
    if (extended && players >= 7) return (PartyTuning){8 * BOSS_HEALTH, MAX_SMALL_STONES};
    if (extended && players >= 5) return (PartyTuning){6 * BOSS_HEALTH, 12};
    if (players >= 3) return (PartyTuning){4 * BOSS_HEALTH, 10};
    return (PartyTuning){players == 2 ? 2 * BOSS_HEALTH : BOSS_HEALTH, ELEMENT_COUNT};
}

static inline int32_t rescaled_health(int32_t health, int32_t maximum, int32_t new_maximum)
{
    if (health >= maximum) return new_maximum;
    const int32_t scaled = (int32_t)(((int64_t)health * new_maximum + maximum / 2) / maximum);
    return scaled > 0 ? scaled : 1;
}

static inline bool disk_contact(const float start[3], const float end[3], const float center[3],
                                const float normal[3], float radius, float contact[3])
{
    float first=0, second=0;
    for (unsigned axis=0;axis<3;++axis) {
        first+=(start[axis]-center[axis])*normal[axis];
        second+=(end[axis]-center[axis])*normal[axis];
    }
    if (first*second>0 || fabsf(first-second)<.0001f) return false;
    const float fraction=first/(first-second);
    float squared=0;
    for (unsigned axis=0;axis<3;++axis) {
        contact[axis]=start[axis]+fraction*(end[axis]-start[axis]);
        squared+=(contact[axis]-center[axis])*(contact[axis]-center[axis]);
    }
    return isfinite(squared) && squared<=radius*radius;
}

typedef struct PhaseTuning {
    uint32_t bolt_interval, spell_interval, windup, wave_interval;
    unsigned bolt_count, waves, spell_rays;
} PhaseTuning;

static const PhaseTuning phase_tuning[] = {
    {3150,    0,   0,   0, 46, 0,  0},
    {1900, 6450, 1980, 630, 58, 3,  5},
    {0,    3950, 820, 560,  0, 3,  5},
    {1500,    0, 780, 460, 62, 4, 48},
};
static const PhaseTuning phase_three_regular = {1650, 5450, MOON_WINDUP_MS, 490, 58, 3, 32};

static const PhaseTuning stone_tuning[ELEMENT_COUNT] = {
    {1420, 0, 780, 450, 16, 4, 32},
    {1420, 0, 880, 520, 16, 4, 30},
    {1420, 0, 760, 330, 16, 5, 24},
    {1420, 0, 810, 470, 16, 4, 32},
    {1420, 0, 900, 540, 16, 4, 32},
};
static const uint32_t stone_cooldowns[ELEMENT_COUNT] = {14200, 15800, 17700, 19400, 21600};

static unsigned phase_for(unsigned phase, int32_t health, int32_t maximum)
{
    if (health <= 0 || maximum <= 0) return phase;
    const int64_t percent = (int64_t)health * 100;
    const unsigned wanted = percent <= (int64_t)maximum * 30 ? 4u :
                            percent <= (int64_t)maximum * 50 ? 3u :
                            percent <= (int64_t)maximum * 70 ? 2u : 1u;
    return wanted > phase ? wanted : phase;
}

typedef enum HitRegion { HIT_TORSO = 1, HIT_LIMB = 2, HIT_HEAD = 4 } HitRegion;

static int32_t scale_impact(int32_t amount, unsigned percent)
{
    if (amount <= 0) return amount;
    const int64_t result = ((int64_t)amount * percent + 50) / 100;
    return result > INT32_MAX ? INT32_MAX : (int32_t)result;
}

static unsigned impact_multiplier(HitRegion region)
{
    return region == HIT_HEAD ? 300u : region == HIT_LIMB ? 75u : 100u;
}

static inline unsigned hit_armor(HitRegion region)
{
    return region == HIT_HEAD ? ARMOR_HEAD : region == HIT_LIMB ? ARMOR_LIMB : ARMOR_TORSO;
}

static float clampf(float x, float low, float high)
{
    return fminf(fmaxf(x, low), high);
}

static float facing_step(float heading, float wanted, float dt)
{
    const float turn = 6.283185307f;
    const float max_change = 1.65f * clampf(dt, 0.0f, 0.10f);
    return remainderf(heading + clampf(remainderf(wanted - heading, turn), -max_change, max_change), turn);
}

static uint32_t spell_pose_ms(const PhaseTuning *tuning)
{
    if (!tuning->waves) return 0;
    return tuning->windup + (tuning->waves - 1u) * tuning->wave_interval + 285u;
}

static float pose_envelope(float elapsed, float duration, float windup, float recovery)
{
    const float t = clampf(fminf(elapsed / windup, (duration - elapsed) / recovery), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float horizontal_range(const float from[3], const float to[3])
{
    return hypotf(to[0] - from[0], to[1] - from[1]);
}

static inline void hover_velocity(const float position[3], const float target[3], float lateral, float velocity[3])
{
    const float dx = target[0] - position[0], dy = target[1] - position[1];
    const float distance = hypotf(dx, dy);
    const float error = distance - clampf(distance, 18.0f, 28.0f);
    const float radial = clampf(1.0f * error, -4.0f, 7.0f);
    const float nx = distance > 0.01f ? dx / distance : 0.0f;
    const float ny = distance > 0.01f ? dy / distance : 0.0f;
    velocity[0] = nx * radial - ny * lateral;
    velocity[1] = ny * radial + nx * lateral;
    const float height = position[2] - target[2];
    const float vertical_error = height - clampf(height, 2.4f, 3.8f);
    velocity[2] = clampf(-1.6f * vertical_error, -5.5f, 2.5f);
}

/* Angles are about the line to the aim point, so rings retain their shape on slopes. */
static bool cone_ray(const float origin[3], const float aim[3], float yaw, float pitch, float ray[3])
{
    const float x = aim[0] - origin[0], y = aim[1] - origin[1], z = aim[2] - origin[2];
    const float ground = hypotf(x, y);
    if (!isfinite(ground) || !isfinite(z) || ground < 0.01f) return false;
    const float azimuth = atan2f(y, x) + yaw;
    const float altitude = clampf(atan2f(z, ground) + pitch, -1.45f, 1.45f);
    const float horizontal = cosf(altitude);
    ray[0] = cosf(azimuth) * horizontal;
    ray[1] = sinf(azimuth) * horizontal;
    ray[2] = sinf(altitude);
    return true;
}

static float fan_offset(unsigned ray, unsigned count, float spread)
{
    return count > 1 ? spread * (2.0f * (float)ray / (float)(count - 1) - 1.0f) : 0.0f;
}

static float ring_angle(unsigned ray, unsigned count, float rotation)
{
    return FULL_TURN * (float)ray / (float)count + rotation;
}
#endif
