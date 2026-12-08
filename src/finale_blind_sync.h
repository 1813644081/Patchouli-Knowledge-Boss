typedef struct {uint32_t serial,host_tick,duration,count,networks[MAX_BOSS_PLAYERS];} FinaleBlindPacket;
_Static_assert(sizeof(FinaleBlindPacket)<=HF_SHARE_VALUE_MAX,"blind visual shared row");
static const uint64_t finale_blind_share_key=UINT64_C(0x7061746368626c64);
static FinaleBlindPacket finale_local_blind;
static uint32_t finale_blind_sequence,finale_blind_received;
static bool finale_blind_has_received;
static void clear_finale_blind(void)
{
    clear_finale_blind_visual();memset(&finale_local_blind,0,sizeof finale_local_blind);
    finale_blind_received=0;finale_blind_has_received=false;
}
static bool finale_blind_packet_valid(const FinaleBlindPacket *packet)
{
    if (!packet->serial || packet->duration!=LAST_BLIND_MS || packet->count>MAX_BOSS_PLAYERS) return false;
    for (unsigned i=0;i<packet->count;++i) {
        if (!packet->networks[i] || packet->networks[i]>=INVALID_NETWORK) return false;
        for (unsigned j=0;j<i;++j) if (packet->networks[i]==packet->networks[j]) return false;
    }
    return true;
}
static void accept_finale_blind(const FinaleBlindPacket *packet,uint32_t avatar,ULONGLONG now)
{
    if (!finale_blind_packet_valid(packet) || (finale_blind_has_received &&
        !encounter_sequence_after(packet->serial,finale_blind_received))) return;
    const int32_t age=(int32_t)(combat_host_tick(now)-packet->host_tick);
    if (age<-250) return; /* retain eligibility while the clock is resampled */
    finale_blind_received=packet->serial;finale_blind_has_received=true;
    if (age>=(int32_t)packet->duration || !living_avatar(avatar)) return;
    const uint32_t network=network_of_entity(avatar);
    bool victim=false;for (unsigned i=0;i<packet->count;++i) victim|=packet->networks[i]==network;
    if (!victim) return;
    AcquireSRWLockExclusive(&finale_blind_lock);
    finale_blind_visual.start=age>=0 ? now-(uint32_t)age : now+(uint32_t)-age;
    finale_blind_visual.end=finale_blind_visual.start+packet->duration;finale_blind_visual.avatar=avatar;
    ReleaseSRWLockExclusive(&finale_blind_lock);
}
static void tick_finale_blind(ULONGLONG now)
{
    const uint32_t avatar=equipment_probe.avatar;
    AcquireSRWLockShared(&finale_blind_lock);const uint32_t bound=finale_blind_visual.avatar;ReleaseSRWLockShared(&finale_blind_lock);
    if (bound && (bound!=avatar || !living_avatar(bound))) clear_finale_blind_visual();
    if (host_mission()) {if (finale_local_blind.serial) accept_finale_blind(&finale_local_blind,avatar,now);return;}
    if (!combat_clock_valid) return;
    FinaleBlindPacket packet;
    if (encounter_share_get(owner,finale_blind_share_key,&packet,sizeof packet)==sizeof packet) accept_finale_blind(&packet,avatar,now);
}
static void republish_finale_blind(void)
{
    if (finale_blind_packet_valid(&finale_local_blind) &&
        (uint32_t)((uint32_t)GetTickCount64()-finale_local_blind.host_tick)<finale_local_blind.duration)
        encounter_share_set(owner,finale_blind_share_key,&finale_local_blind,sizeof finale_local_blind);
}
static void finale_blind(ULONGLONG now)
{
    FinaleBlindPacket packet={.serial=++finale_blind_sequence,.host_tick=(uint32_t)now,.duration=LAST_BLIND_MS};
    if (!packet.serial) packet.serial=++finale_blind_sequence;
    for (unsigned i=0;i<last_spell.blind_count && packet.count<MAX_BOSS_PLAYERS;++i) {
        const uint32_t entity=last_spell.blind_entities[i],network=network_of_entity(entity);
        if (!living_avatar(entity) || !network || network>=INVALID_NETWORK) continue;
        bool duplicate=false;for (unsigned j=0;j<packet.count;++j) duplicate|=packet.networks[j]==network;
        if (!duplicate) packet.networks[packet.count++]=network;
    }
    finale_local_blind=packet;
    encounter_share_set(owner,finale_blind_share_key,&packet,sizeof packet);
    accept_finale_blind(&packet,equipment_probe.avatar,now);
    api->log(owner,"[FINALE-BLIND] independent visual %u ms, victims %u; native status settings unchanged",LAST_BLIND_MS,packet.count);
}
