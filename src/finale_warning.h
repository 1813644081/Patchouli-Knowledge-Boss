/* Persistent warnings use the same native projectile lifetime and fixed point
 * as the host attack. A late join sees current warnings, never old explosions. */
typedef struct {float point[3];uint32_t clock;float radius;} FinaleWarningNet;
_Static_assert(3*sizeof(FinaleWarningNet)<=HF_SHARE_VALUE_MAX,"finale warning row");
static const uint64_t finale_warning_share_key=UINT64_C(0x7061746368667700);
static ULONGLONG finale_warning_next_share;
static void clear_finale_warning_rows(void)
{
    finale_warning_next_share=0;
    if (host_mission() && combat_epoch) for (unsigned i=0;i<FINALE_BOMB_LIMIT/3;++i)
        encounter_share_set(owner,finale_warning_share_key+i,NULL,0);
}
static void retire_finale_bomb(FinaleBomb *bomb)
{
    remove_visual_unit(bomb->warning,finale_seal_resource);*bomb=(FinaleBomb){0};
}
static void draw_finale_bomb(FinaleBomb *bomb)
{
    /* The original GLB's outer radius is .9905 m. Preserve its artwork. */
    const float scale=bomb->radius/.9905f;
    const float point[3]={bomb->point[0],bomb->point[1],bomb->point[2]-.525f};
    if (bomb->warning && unit_from_handle && !unit_from_handle(bomb->warning)) bomb->warning=0;
    if (!bomb->warning) bomb->warning=ground_visual(finale_seal_resource,point,scale,true);
    else if (set_local_position && set_local_scale) {
        const float size[3]={scale,scale,scale};
        set_local_position(bomb->warning,0,point);set_local_scale(bomb->warning,0,size);
    }
}
static void sync_finale_bombs(ULONGLONG now)
{
    if (!combat_clock_valid) return;
    for (unsigned batch=0;batch<FINALE_BOMB_LIMIT/3;++batch) {
        FinaleWarningNet packet[3]={0};
        const bool available=encounter_share_get(owner,finale_warning_share_key+batch,packet,sizeof packet)==sizeof packet;
        for (unsigned j=0;j<3;++j) {
            FinaleBomb *bomb=&last_spell.barrage[batch*3+j];
            const FinaleWarningNet *mark=&packet[j];
            int64_t age=(combat_host_tick(now)-(mark->clock&0x7FFFFFFFu))&0x7FFFFFFFu;
            if (age>=INT64_C(0x40000000)) age-=INT64_C(0x80000000);
            if (!available || !mark->clock || !encounter_point_valid(mark->point) ||
                !isfinite(mark->radius) || mark->radius<2 || mark->radius>8 ||
                age<-(int64_t)FINALE_WARNING_MS-2 || age>MOON_FALL_MAX_MS+ATTACK_MAX_LATE_MS) {
                retire_finale_bomb(bomb);continue;
            }
            memcpy(bomb->point,mark->point,sizeof bomb->point);
            bomb->due=(ULONGLONG)((int64_t)now-age);bomb->fired=(mark->clock&0x80000000u)!=0;
            bomb->radius=mark->radius;draw_finale_bomb(bomb);
        }
    }
}
static void publish_finale_bombs(ULONGLONG now)
{
    if (now<finale_warning_next_share) return;
    finale_warning_next_share=now+100u;
    for (unsigned batch=0;batch<FINALE_BOMB_LIMIT/3;++batch) {
        FinaleWarningNet packet[3]={0};
        for (unsigned j=0;j<3;++j) {
            const FinaleBomb *bomb=&last_spell.barrage[batch*3+j];
            if (!bomb->due) continue;
            memcpy(packet[j].point,bomb->point,sizeof bomb->point);packet[j].radius=bomb->radius;
            packet[j].clock=((uint32_t)bomb->due&0x7FFFFFFEu)|1u|(bomb->fired ? 0x80000000u : 0u);
        }
        encounter_share_set(owner,finale_warning_share_key+batch,packet,sizeof packet);
    }
}
static bool finale_bomb_native_live(void *system,const FinaleBomb *bomb,ULONGLONG now)
{
    if (now-bomb->due>MOON_FALL_MAX_MS+ATTACK_MAX_LATE_MS) return false;
    uint32_t counter=0;
    if (!bomb->ticket_count || !read_value(system,PROJECTILE_COUNTER,&counter,sizeof counter)) return true;
    for (unsigned i=0;i<bomb->ticket_count;++i) {
        const BoltVisual shot={.ticket=bomb->first_ticket+i,.type=impact_bolts[0],.entity=boss.entity};
        float point[3];if (bolt_mesh_position(system,counter,&shot,point)) return true;
    }
    return false;
}
static void tick_finale_bombs(void *system,ULONGLONG now,ULONGLONG age)
{
    for (unsigned i=0;i<FINALE_BOMB_LIMIT;++i) {
        FinaleBomb *bomb=&last_spell.barrage[i];
        if (!bomb->due || now<bomb->due) continue;
        if (bomb->fired) {if (!finale_bomb_native_live(system,bomb,now)) retire_finale_bomb(bomb);continue;}
        if (!attack_window_valid(now,bomb->due)) {retire_finale_bomb(bomb);continue;}
        uint32_t before=0,after=0;
        const bool tracked=bolt_pool_verified && read_value(system,PROJECTILE_COUNTER,&before,sizeof before);
        moon_bombardment_count(system,bomb->point,bomb->wave,false,bomb->shots);
        bomb->fired=true;
        if (tracked && read_value(system,PROJECTILE_COUNTER,&after,sizeof after) && after-before<=16u) {
            bomb->first_ticket=before;bomb->ticket_count=after-before;
        }
    }
    if (now>=last_spell.next_bomb && finale_can_schedule(age)) {
        const unsigned points=target_count ? target_count : 1,shots=points>2 ? 8u : 10u;
        const unsigned sequence=last_spell.bombs++;
        const bool tracked=target_count && sequence%3u==2u;
        unsigned slot=0;
        for (unsigned i=0;i<points && i<MAX_BOSS_PLAYERS;++i) {
            while (slot<FINALE_BOMB_LIMIT && last_spell.barrage[slot].due) ++slot;
            if (slot==FINALE_BOMB_LIMIT) break;
            FinaleBomb *bomb=&last_spell.barrage[slot++];
            const uint32_t seed=sequence*907u+i*911u+(uint32_t)last_spell.start;
            const float angle=.5f*FULL_TURN*spread_sample(seed);
            const float *center=target_count ? targets[i].foot : last_spell.floor;
            const float offset=tracked ? 0 : 5+4*spread_sample(seed+31u);
            bomb->point[0]=center[0]+cosf(angle)*offset;bomb->point[1]=center[1]+sinf(angle)*offset;bomb->point[2]=center[2]+.58f;
            bomb->wave=sequence%3u;bomb->shots=shots;
            bomb->radius=moon_warning_radius(shots,bomb->wave,false,boss.spell_sequence);
            bomb->due=now+FINALE_WARNING_MS;draw_finale_bomb(bomb);
        }
        last_spell.next_bomb=now+FINALE_BOMB_INTERVAL_MS;
    }
    publish_finale_bombs(now);
}
