/* Clock samples and bounded late-join recovery use the same reliable channel
 * as live shots; recovery is visual only and never calls FireProjectile. */
typedef struct {uint32_t magic,version,kind,network,epoch,request,client_tick,host_tick;} CombatControl;
typedef struct {uint32_t ticket;ULONGLONG ended;} EndedTicket;
static QueuedWireShot host_live_shots[REMOTE_SHOTS];
static EndedTicket remote_ended_tickets[REMOTE_SHOTS];
static unsigned remote_end_cursor,wire_dropped,wire_send_failures;
static struct {uint64_t peer;unsigned cursor;uint32_t request;ULONGLONG next;} recovery_peers[MAX_BOSS_PLAYERS];
static ULONGLONG next_clock_request,next_recovery_request,send_slot_times[60];
static unsigned send_window_count,send_window_head,recovery_round_robin;
static uint32_t recovery_request,clock_request_tick;
static bool recovery_complete,epoch_published;
static uint64_t combat_initial_host;
static unsigned combat_initial_role;
static void reset_combat_session(void)
{
    combat_initial_role=0;combat_initial_host=0;combat_authority_lost=false;
    send_window_count=send_window_head=0;wire_dropped=wire_send_failures=0;
}
static bool combat_take_message_slot(ULONGLONG now)
{
    while (send_window_count && now-send_slot_times[send_window_head]>=1000u) {
        send_window_head=(send_window_head+1u)%60u;--send_window_count;
    }
    if (send_window_count==60u) return false;
    send_slot_times[(send_window_head+send_window_count)%60u]=now;++send_window_count;return true;
}
static int combat_send(uint64_t peer,const void *data,uint32_t bytes)
{
    if (!api->send || bytes>HF_MESSAGE_MAX || !combat_take_message_slot(GetTickCount64())) return 1;
    return api->send(owner,peer,data,bytes);
}
static bool recovery_peer_valid(uint64_t peer)
{
    const HfPlayerManager *players=hf_global_PlayerManager(owner);
    for (unsigned i=0;i<player_count(players);++i) {
        uint64_t value=0;if (read_value(players,0x2C8u+0x38u*i,&value,8) && value==peer) return true;
    }
    return false;
}
static void remember_host_shot(const QueuedWireShot *shot)
{
    unsigned slot=REMOTE_SHOTS;
    for (unsigned i=0;i<REMOTE_SHOTS;++i) {
        if (!host_live_shots[i].fired || shot->fired-host_live_shots[i].fired>=(ULONGLONG)(host_live_shots[i].shot.lifetime*1000)) {slot=i;break;}
    }
    if (slot<REMOTE_SHOTS) host_live_shots[slot]=*shot;
    else ++wire_dropped;
}
static bool combat_check_authority(const HfSession *session)
{
    uint64_t host=0;read_value(hf_global_LocalUser(owner),offsetof(HfLocalUser,host_peer),&host,8);
    if (combat_authority_lost) return false;
    if (!combat_initial_role) {combat_initial_role=session->role+1u;combat_initial_host=host;}
    const unsigned previous=combat_initial_role-1u;
    /* Solo -> host when friends join is supported. Moving battle ownership
     * between machines is not yet supported: suspend instead of using old state. */
    const bool owner_changed=(combat_initial_host && host && combat_initial_host!=host) ||
        (previous==HF_SESSION_JOINER && session->role!=HF_SESSION_JOINER) ||
        (previous!=HF_SESSION_JOINER && session->role==HF_SESSION_JOINER);
    if (owner_changed) {
        combat_authority_lost=true;
        clear_combat_transport();
        api->log(owner,"[NET-AUTHORITY] host changed during encounter; combat suspended, restart the mission");
        return false;
    }
    if (previous==HF_SESSION_SOLO && session->role==HF_SESSION_HOST) {
        epoch_published=false;boss.shared_music_phase=UINT32_MAX;
        next_flight_share=familiar_next_share=next_arsenal_share=meteor_next_share=next_hud_update=0;
        if (last_finale_shared_stage) share_finale(last_finale_shared_stage);
        republish_finale_blind();
        if (familiar_defeated) {
            const FamiliarSnapshot ended={.protocol=2,.boss_network=boss.network,.stage=3,.sequence=++familiar_sequence};
            encounter_share_set(owner,familiar_share_key,&ended,sizeof ended);
        }
        for (unsigned i=0;i<2;++i) if (regular_moons[i].count && regular_moons[i].due>GetTickCount64()) {
            const MoonPacket positions=pack_moons(&regular_moons[i]);
            const MoonTime timeline={regular_moons[i].serial,(uint32_t)regular_moons[i].due};
            encounter_share_set(owner,moon_share_keys[i]+2u,&timeline,sizeof timeline);
            encounter_share_set(owner,moon_share_keys[i],&positions,sizeof positions);
        }
    }
    combat_initial_role=session->role+1u;
    if (host) combat_initial_host=host;
    return true;
}
static bool combat_control(const HfMessageEvent *event,uint32_t kind)
{
    if (kind<WIRE_CLOCK_REQUEST || kind>WIRE_RECOVER_DONE || kind==WIRE_RECOVER_SHOTS) return false;
    if (event->bytes!=sizeof(CombatControl)) return true;
    CombatControl packet;memcpy(&packet,event->data,sizeof packet);
    if (!combat_epoch || packet.epoch!=combat_epoch || packet.network!=boss.network) return true;
    const ULONGLONG now=GetTickCount64();
    if (host_mission() && recovery_peer_valid(event->from)) {
        if (kind==WIRE_CLOCK_REQUEST) {
            packet.kind=WIRE_CLOCK_REPLY;packet.host_tick=(uint32_t)now;
            if (combat_send(event->from,&packet,sizeof packet)) ++wire_send_failures;
        } else if (kind==WIRE_RECOVER_REQUEST) {
            for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
                if (recovery_peers[i].peer && recovery_peers[i].peer!=event->from) continue;
                if (recovery_peers[i].peer && !encounter_sequence_after(packet.request,recovery_peers[i].request)) break;
                recovery_peers[i].peer=event->from;recovery_peers[i].request=packet.request;
                recovery_peers[i].cursor=0;recovery_peers[i].next=now;break;
            }
        }
    } else if (!host_mission() && message_from_host(event->from)) {
        if (kind==WIRE_CLOCK_REPLY && packet.client_tick==clock_request_tick) {
            const uint32_t rtt=(uint32_t)now-packet.client_tick;
            if (rtt<=2000u) {
                combat_clock_offset=(int32_t)(packet.host_tick+rtt/2u-(uint32_t)now);
                combat_clock_valid=true;
            }
        } else if (kind==WIRE_RECOVER_DONE && packet.request==recovery_request) recovery_complete=true;
    }
    return true;
}
static void tick_recovery_client(ULONGLONG now)
{
    CombatControl request={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.network=boss.network,.epoch=combat_epoch};
    if (now>=next_clock_request) {
        clock_request_tick=(uint32_t)now;request.kind=WIRE_CLOCK_REQUEST;request.client_tick=clock_request_tick;
        next_clock_request=now+(combat_clock_valid ? 5000u : 1000u);
        if (combat_send(HF_TO_HOST,&request,sizeof request)) next_clock_request=now+500u;
    }
    if (combat_clock_valid && !recovery_complete && now>=next_recovery_request) {
        request.kind=WIRE_RECOVER_REQUEST;request.request=++recovery_request;next_recovery_request=now+8000u;
        if (combat_send(HF_TO_HOST,&request,sizeof request)) next_recovery_request=now+500u;
    }
}
static void tick_recovery_host(ULONGLONG now)
{
    if (now<next_wire_flush) return;
    /* At most one recovery packet per 100 ms while live volleys are pending. */
    if (wire_count && now%100u>=20u) return;
    for (unsigned n=0;n<MAX_BOSS_PLAYERS;++n) {
        const unsigned i=(recovery_round_robin+n)%MAX_BOSS_PLAYERS;
        if (!recovery_peers[i].peer || now<recovery_peers[i].next) continue;
        unsigned cursor=recovery_peers[i].cursor;
        ShotPacket packet={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.kind=WIRE_RECOVER_SHOTS,
            .network=boss.network,.epoch=combat_epoch,.host_tick=(uint32_t)now};
        while (cursor<REMOTE_SHOTS && packet.count<WIRE_BATCH) {
            const QueuedWireShot *shot=&host_live_shots[cursor++];
            if (!shot->fired || now-shot->fired>=(ULONGLONG)(shot->shot.lifetime*1000)) continue;
            packet.shots[packet.count]=shot->shot;packet.shots[packet.count++].age=(uint32_t)(now-shot->fired);
        }
        int result;
        if (packet.count) result=combat_send(recovery_peers[i].peer,&packet,WIRE_HEADER+packet.count*sizeof(WireShot));
        else {
            const CombatControl done={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.kind=WIRE_RECOVER_DONE,
                .network=boss.network,.epoch=combat_epoch,.request=recovery_peers[i].request};
            result=combat_send(recovery_peers[i].peer,&done,sizeof done);
        }
        if (!result) {
            recovery_peers[i].cursor=cursor;
            if (!packet.count) recovery_peers[i].next=UINT64_MAX;
        } else {++wire_send_failures;recovery_peers[i].next=now+250u;}
        next_wire_flush=now+20u;recovery_round_robin=(i+1u)%MAX_BOSS_PLAYERS;return;
    }
}
