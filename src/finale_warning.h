/* r79 warns for 1.5 s, then removes the mark at launch. The damage is
 * native and host-only. A client receives just the outstanding ground marks. */
typedef struct {float point[3];uint32_t clock,serial;} FinaleWarningNet;
_Static_assert(FINALE_BOMB_LIMIT%3==0 && 3*sizeof(FinaleWarningNet)<=HF_SHARE_VALUE_MAX,"finale warning row");
/* A separate key keeps old radius/flight packets out of this timeline. */
static const uint64_t finale_warning_share_key=UINT64_C(0x7061746368663600);
static ULONGLONG finale_warning_next_share;
static uint32_t finale_warning_seen[FINALE_BOMB_LIMIT];
static void clear_finale_warning_rows(void)
{
    finale_warning_next_share=0;
    memset(finale_warning_seen,0,sizeof finale_warning_seen);
    if (host_mission() && combat_epoch) for (unsigned i=0;i<FINALE_BOMB_LIMIT/3;++i)
        encounter_share_set(owner,finale_warning_share_key+i,NULL,0);
}
static bool finale_warning_owned(const FinaleBomb *bomb)
{
    void *world=NULL;
    return bomb->warning && bomb->object && bomb->world && unit_from_handle && unit_resource_name &&
        unit_from_handle(bomb->warning)==bomb->object &&
        read_value(bomb->object,0x18,&world,sizeof world) && world==bomb->world &&
        visual_world_active(world) && unit_resource_name(bomb->warning)==finale_seal_resource;
}
static void retire_finale_bomb(FinaleBomb *bomb)
{
    const FinaleBomb prior=*bomb;
    *bomb=(FinaleBomb){0};
    if (finale_warning_owned(&prior)) remove_visual_unit(prior.warning,finale_seal_resource);
}
static bool draw_finale_bomb(FinaleBomb *bomb)
{
    if (!encounter_point_valid(bomb->point) || !(bomb->world=boss_world())) return false;
    bomb->warning=ground_visual(finale_seal_resource,bomb->point,finale_warning_scale,true);
    bomb->object=bomb->warning && unit_from_handle ? unit_from_handle(bomb->warning) : NULL;
    return finale_warning_owned(bomb);
}
static void sync_finale_bombs(ULONGLONG now)
{
    if (host_simulates_boss() || combat_authority_lost || !combat_epoch) return;
    const uint32_t clock=combat_host_tick(now);
    for (unsigned batch=0;batch<FINALE_BOMB_LIMIT/3;++batch) {
        FinaleWarningNet packet[3]={0};
        const bool have=combat_clock_valid &&
            encounter_share_get(owner,finale_warning_share_key+batch,packet,sizeof packet)==sizeof packet;
        for (unsigned j=0;j<3;++j) {
            const unsigned slot=batch*3+j;
            FinaleBomb *bomb=&last_spell.barrage[slot];
            const FinaleWarningNet *mark=&packet[j];
            const uint32_t serial=mark->serial&0x7fffffffu;
            /* Expire from the original deadline even if the next row is lost. */
            if (bomb->due && (now>=bomb->due || !combat_clock_valid || !finale_warning_owned(bomb)))
                retire_finale_bomb(bomb);
            if (!have || !serial || serial>MAX_BOSS_PLAYERS*(1u+LAST_BARRAGE_MS/FINALE_BOMB_INTERVAL_MS) ||
                serial<finale_warning_seen[slot]) continue;
            if (mark->serial&0x80000000u) {
                finale_warning_seen[slot]=serial;
                retire_finale_bomb(bomb);continue;
            }
            if (serial==finale_warning_seen[slot] || !encounter_point_valid(mark->point)) continue;
            const uint32_t left=mark->clock-clock; /* unsigned subtraction handles a 32-bit clock wrap */
            if (left>FINALE_WARNING_MS && left<0x80000000u) continue;
            retire_finale_bomb(bomb);
            finale_warning_seen[slot]=serial;
            if (!left || left>FINALE_WARNING_MS) continue;
            *bomb=(FinaleBomb){.serial=serial,.due=now+left};
            memcpy(bomb->point,mark->point,sizeof bomb->point);
            if (!draw_finale_bomb(bomb)) retire_finale_bomb(bomb);
        }
    }
}
static void publish_finale_bombs(ULONGLONG now)
{
    if (!api->share_set || now<finale_warning_next_share) return;
    finale_warning_next_share=now+100u;
    for (unsigned batch=0;batch<FINALE_BOMB_LIMIT/3;++batch) {
        FinaleWarningNet packet[3]={0};
        for (unsigned j=0;j<3;++j) {
            const unsigned slot=batch*3+j;
            const FinaleBomb *bomb=&last_spell.barrage[slot];
            if (!bomb->due) {
                if (finale_warning_seen[slot]) packet[j].serial=0x80000000u|finale_warning_seen[slot];
                continue;
            }
            memcpy(packet[j].point,bomb->point,sizeof bomb->point);
            packet[j].serial=bomb->serial;
            packet[j].clock=(uint32_t)bomb->due;
        }
        /* encounter_share_set owns retry and replaces a queued stale row. */
        encounter_share_set(owner,finale_warning_share_key+batch,packet,sizeof packet);
    }
}
static void expire_finale_bombs(ULONGLONG now,bool all)
{
    for (unsigned slot=0;slot<FINALE_BOMB_LIMIT;++slot) {
        FinaleBomb *bomb=&last_spell.barrage[slot];
        if (!bomb->due || (!all && (now<bomb->due || finale_on_time(now,bomb->due)))) continue;
#if !PATCHOULI_PLAYER
        PW_LOG(api, owner,"[FINALE-CANCEL] epoch=%u serial=%u tick=%llu due=%llu reason=%s",combat_epoch,
            bomb->serial,(unsigned long long)now,(unsigned long long)bomb->due,all?"end":"late");
        ++last_spell.skipped_points;
#endif
        retire_finale_bomb(bomb);
        finale_warning_next_share=0;
    }
}
static void tick_finale_bombs(void *system,ULONGLONG now,ULONGLONG age)
{
    const unsigned points=target_count ? target_count : 1;
    const unsigned shots=points>2 ? 8u : 10u;
    /* r79 samples the current number of targets and ring index at LAUNCH,
     * not when the warning was first placed. The warned position stays fixed. */
    for (unsigned slot=0;slot<FINALE_BOMB_LIMIT;++slot) {
        FinaleBomb *bomb=&last_spell.barrage[slot];
        if (!bomb->due || now<bomb->due) continue;
        const FinaleBomb mark=*bomb;
        const unsigned wave=last_spell.rings%3u;
        const bool show=finale_warning_owned(&mark);
        retire_finale_bomb(bomb);
        finale_warning_next_share=0;
        if (!finale_locked()) return;
        if (!show || !impact_rounds_ready || !finale_on_time(now,mark.due)) {
#if !PATCHOULI_PLAYER
            ++last_spell.skipped_points;
            PW_LOG(api, owner,"[FINALE-CANCEL] epoch=%u serial=%u tick=%llu due=%llu reason=%s",combat_epoch,
                mark.serial,(unsigned long long)now,(unsigned long long)mark.due,
                !show?"marker-gone":!impact_rounds_ready?"round-unavailable":"late");
#endif
            continue;
        }
#if !PATCHOULI_PLAYER
        ++last_spell.fired_points;
        PW_LOG(api, owner,"[FINALE-FIRE] epoch=%u serial=%u tick=%llu lead_ms=%llu wave=%u shots=%u pos=%.3f,%.3f,%.3f",
            combat_epoch,mark.serial,(unsigned long long)now,(unsigned long long)(now-mark.due+FINALE_WARNING_MS),
            wave,shots,mark.point[0],mark.point[1],mark.point[2]);
#endif
        const uint32_t epoch=combat_epoch;
        for (unsigned i=0;i<shots;++i) {
            if (epoch!=combat_epoch || !finale_locked()) return;
            moon_drop(system,mark.point,wave,false,shots,i);
        }
        if (epoch!=combat_epoch || !finale_locked()) return;
    }
    if (now>=last_spell.next_bomb && finale_can_schedule(age)) {
        const unsigned sequence=last_spell.bombs++;
        const bool tracked=target_count && sequence%3u==2u;
        unsigned slot=0;
        last_spell.next_bomb=now+FINALE_BOMB_INTERVAL_MS;
        finale_warning_next_share=0;
        for (unsigned i=0;i<points && i<MAX_BOSS_PLAYERS;++i) {
            while (slot<FINALE_BOMB_LIMIT && last_spell.barrage[slot].due) ++slot;
            if (slot==FINALE_BOMB_LIMIT) break;
            const uint32_t seed=sequence*907u+i*911u+(uint32_t)last_spell.start;
            const float angle=.5f*FULL_TURN*spread_sample(seed);
            const float *center=target_count ? targets[i].foot : last_spell.floor;
            const float offset=tracked ? 0.f : 5.f+4.f*spread_sample(seed+31u);
            FinaleBomb mark={.serial=sequence*MAX_BOSS_PLAYERS+i+1,.due=now+FINALE_WARNING_MS,
                .point={center[0]+cosf(angle)*offset,center[1]+sinf(angle)*offset,center[2]+finale_warning_z}};
            const bool visible=draw_finale_bomb(&mark);
            if (!finale_locked()) {retire_finale_bomb(&mark);return;}
            if (!visible) {
                retire_finale_bomb(&mark);PW_DEV(++last_spell.skipped_points);
                PW_LOG(api, owner,"[FINALE-CANCEL] epoch=%u batch=%u slot=%u reason=no-warning",combat_epoch,sequence,i);
                continue;
            }
            last_spell.barrage[slot]=mark;
            finale_warning_seen[slot++]=mark.serial;
#if !PATCHOULI_PLAYER
            ++last_spell.warnings;
            PW_LOG(api, owner,"[FINALE-WARN] epoch=%u serial=%u batch=%u tick=%llu due=%llu pos=%.3f,%.3f,%.3f",
                combat_epoch,mark.serial,sequence,(unsigned long long)now,(unsigned long long)mark.due,
                mark.point[0],mark.point[1],mark.point[2]);
#endif
        }
    }
    publish_finale_bombs(now);
}
static void tick_finale_barrage(void *system,ULONGLONG now,ULONGLONG age)
{
    if (age>=LAST_BARRAGE_MS || last_spell.waiting_target || last_spell.descend_until ||
        last_spell.pulse_sent || !finale_locked()) return;
    if (now>=last_spell.next_ring) {
        const uint32_t epoch=combat_epoch;
        static const unsigned elements[FINALE_LAYERS]={EARTH,WOOD,WATER,FIRE};
        const unsigned ring=last_spell.rings++;
        last_spell.next_ring=now+FINALE_RING_INTERVAL_MS;
#if !PATCHOULI_PLAYER
        unsigned emitted=0;
#endif
        for (unsigned layer=0;layer<FINALE_LAYERS;++layer) {
            const float origin[3]={last_spell.floor[0],last_spell.floor[1],last_spell.floor[2]+finale_layer_z[layer]};
            const uint32_t type=usable_spell(elements[(layer+ring)%FINALE_LAYERS]);
            for (unsigned ray=0;ray<FINALE_RAYS;++ray) {
                if (!type || !finale_ray_enabled(layer,ring,ray)) continue;
                const float angle=ring_angle(ray,FINALE_RAYS,.19f*ring+.12f*layer);
                fire_polar(system,type,origin,angle,-.015f-.042f*layer);
#if !PATCHOULI_PLAYER
                ++emitted;
#endif
                if (!last_spell.start || epoch!=combat_epoch || encounter_over || combat_authority_lost ||
                    api->is_authority(owner,last_spell.entity)!=1) return;
            }
            if (!finale_locked()) return;
        }
#if !PATCHOULI_PLAYER
        PW_LOG(api, owner,"[FINALE-RING] epoch=%u ring=%u tick=%llu age=%llu emitted=%u",
            combat_epoch,ring,(unsigned long long)now,(unsigned long long)age,emitted);
#endif
        if (!(last_spell.rings%3u)) InterlockedExchange(&pending_shot,4);
    }
    tick_finale_bombs(system,now,age);
}
