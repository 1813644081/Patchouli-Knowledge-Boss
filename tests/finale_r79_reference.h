/* Test only. Frozen from the supplied Patchouli_IndependentMission_Source_20261208
 * /src/ring_warden.c (SHA256 89dc0b53ebe888c2eca035ab6d5860b6e994d88c5278cdf799b40c6b35160fff)
 * and /src/combat.h (545df85968c50fc174fca753b646b3a79c0b78c84a8e6fba67e938c6d0174fca).
 * Only the launch block is extracted from tick_last_spell. Engine calls
 * are captured by the same recorder as production. This file is never
 * compiled into the mod DLL. The fixture supplies both clocks and targets. */
#define last_spell r79_state
#define fire_polar r79_polar
#define fire_round r79_record_shot
#define ring_angle r79_ring_angle
#define spread_sample r79_spread_sample
#define moon_bombardment_count r79_moon
#define tick_finale_bombs r79_bombs
#define remove_visual_unit r79_remove
#define ground_visual r79_warning
static LastSpell r79_state;

static float ring_angle(unsigned ray, unsigned count, float rotation)
{
    return FULL_TURN * (float)ray / (float)count + rotation;
}
static float spread_sample(uint32_t key)
{
    key ^= key >> 16;
    key *= 0x7feb352du;
    key ^= key >> 15;
    return (float)(key & 0xffffu) / 32767.5f - 1.0f;
}
static void fire_polar(void *system, uint32_t type, const float origin[3], float yaw, float pitch)
{
    const float ray[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
    fire_round(system, type, origin, ray);
}
static void moon_bombardment_count(void *system,const float center[3],unsigned wave,bool scattered,unsigned count)
{
    const unsigned cluster = count*3u/4u;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t seed = i + wave * 37u + boss.spell_sequence * 151u;
        const float angle = 2.39996323f * i + 0.47f * wave;
        const float radius = i == 0 ? 0.0f : i < cluster ? 0.12f + 2.45f * sqrtf((float)i / cluster) :
                             (scattered ? 4.7f : 3.2f) + 1.4f * spread_sample(seed);
        const float offset_x = cosf(angle) * radius, offset_y = sinf(angle) * radius;
        const float start[3] = {center[0] + 1.45f * offset_x + .10f * cosf(angle),
                                center[1] + 1.45f * offset_y + .10f * sinf(angle), center[2] + 8.1f + .38f * (i % 4u)};
        const float impact[3] = {center[0] + offset_x, center[1] + offset_y, center[2] - 0.85f};
        float ray[3];
        const float length = hypotf(horizontal_range(start, impact), impact[2] - start[2]);
        for (unsigned axis = 0; axis < 3; ++axis) ray[axis] = (impact[axis] - start[axis]) / length;
        if (impact_rounds_ready) fire_round(system, impact_bolts[0], start, ray);
    }
}
static void tick_finale_bombs(void *system, ULONGLONG now, ULONGLONG age)
{
    const unsigned points=target_count ? target_count : 1;
    const unsigned shots=points>2 ? 8u : 10u;
    for (unsigned i=0;i<FINALE_BOMB_LIMIT;++i) {
        FinaleBomb *bomb=&last_spell.barrage[i];
        if (!bomb->due || now<bomb->due) continue;
        moon_bombardment_count(system,bomb->point,last_spell.rings%3u,false,shots);
        remove_visual_unit(bomb->warning,finale_seal_resource);
        *bomb=(FinaleBomb){0};
    }
    if (now<last_spell.next_bomb || age>=LAST_BARRAGE_MS-880u) return;
    const unsigned sequence=last_spell.bombs++;
    const bool tracked=target_count && sequence%3u==2u;
    unsigned slot=0;
    for (unsigned i=0;i<points;++i) {
        while (slot<FINALE_BOMB_LIMIT && last_spell.barrage[slot].due) ++slot;
        if (slot==FINALE_BOMB_LIMIT) break;
        FinaleBomb *bomb=&last_spell.barrage[slot++];
        const uint32_t seed=sequence*907u+i*911u+(uint32_t)last_spell.start;
        const float angle=.5f*FULL_TURN*spread_sample(seed);
        const float *center=target_count ? targets[i].foot : last_spell.floor;
        const float offset=tracked ? 0.0f : 5.0f+4.0f*spread_sample(seed+31u);
        bomb->point[0]=center[0]+cosf(angle)*offset;
        bomb->point[1]=center[1]+sinf(angle)*offset;
        bomb->point[2]=center[2]+.58f;
        bomb->warning=ground_visual(finale_seal_resource,bomb->point,3.0f,true);
        bomb->due=now+1500u;
    }
    last_spell.next_bomb=now+700u;
}
static void r79_tick(void *system,ULONGLONG now,ULONGLONG age)
{
    if (age>=30000u) return;
    if (now >= last_spell.next_ring) {
        static const float heights[] = {.36f, 1.20f, 2.29f, 3.80f};
        static const unsigned elements[] = {EARTH, WOOD, WATER, FIRE};
        for (unsigned layer = 0; layer < 4; ++layer) {
            const float origin[3] = {last_spell.floor[0],last_spell.floor[1],last_spell.floor[2]+heights[layer]};
            for (unsigned ray = 0; ray < 38; ++ray) {
                if ((ray+layer*2+last_spell.rings)%10u < 2u) continue;
                const float angle = ring_angle(ray,38,.19f*last_spell.rings+.12f*layer);
                fire_polar(system,usable_spell(elements[(layer+last_spell.rings)%4]),origin,angle,
                           -.015f-.042f*layer);
            }
        }
        ++last_spell.rings;
        last_spell.next_ring = now + 425u;
        if (!(last_spell.rings % 3u)) InterlockedExchange(&pending_shot,4);
    }
    tick_finale_bombs(system,now,age);
}
#undef ground_visual
#undef remove_visual_unit
#undef tick_finale_bombs
#undef moon_bombardment_count
#undef spread_sample
#undef ring_angle
#undef fire_round
#undef fire_polar
#undef last_spell
