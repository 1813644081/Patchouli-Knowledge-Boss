/* Mod messages carry visual shots only. Native host projectiles own all damage. */
enum { COMBAT_WIRE_MAGIC=0x32544350u, COMBAT_WIRE_VERSION=4,
       WIRE_SHOTS=1, WIRE_SUPPLY=2, WIRE_CLOCK_REQUEST=3, WIRE_CLOCK_REPLY=4,
       WIRE_RECOVER_REQUEST=5, WIRE_RECOVER_SHOTS=6, WIRE_RECOVER_DONE=7, WIRE_BARRIER_REQUEST=8,
       WIRE_BATCH=20, WIRE_QUEUE=512, REMOTE_SHOTS=640 };
typedef struct {
    uint32_t ticket,variant,age;
    float speed,lifetime,origin[3],ray[3];
} WireShot;
typedef struct {
    uint32_t magic,version,kind,network,epoch,sequence,count,host_tick;
    WireShot shots[WIRE_BATCH];
} ShotPacket;
/* 20 shots fit in the SDK's 1024-byte limit, including the header. */
enum { WIRE_HEADER=offsetof(ShotPacket,shots) };
_Static_assert(sizeof(ShotPacket)<=HF_MESSAGE_MAX,"shot wire size");
typedef struct {WireShot shot;ULONGLONG fired;} QueuedWireShot;
static QueuedWireShot wire_queue[WIRE_QUEUE];
static unsigned wire_head,wire_count;
static uint32_t wire_sequence,remote_wire_sequence;
static bool remote_wire_received;
static ULONGLONG next_wire_flush;
static const uint64_t combat_epoch_key=UINT64_C(0x706174636865706f);
static struct {uint32_t unit,ticket;WireShot shot;ULONGLONG start;} remote_shots[REMOTE_SHOTS];
typedef struct {uint32_t magic,version,kind,sequence,avatar,pack,epoch;} SupplyPacket;
static struct {uint64_t peer;uint32_t sequence;} supply_replay[MAX_BOSS_PLAYERS];
static uint32_t supply_sequence;
static void accept_barrier_request(const HfMessageEvent *event);
static bool message_from_host(uint64_t from);
#include "combat_recovery.h"

static bool message_from_host(uint64_t from)
{
    uint64_t host=0;
    return from && read_value(hf_global_LocalUser(owner),offsetof(HfLocalUser,host_peer),&host,8) && host==from;
}

static bool remote_shot_valid(const WireShot *shot)
{
    if (shot->variant==UINT32_MAX) return true; /* native-flight termination */
    if (shot->variant>MOON+3 || shot->variant==MOON+2 || shot->age>10000 ||
        !isfinite(shot->speed) || shot->speed<=0 || shot->speed>5000 ||
        !isfinite(shot->lifetime) || shot->lifetime<=0 || shot->lifetime>15 ||
        !encounter_point_valid(shot->origin)) return false;
    float length=0;
    for (unsigned a=0;a<3;++a) {if (!isfinite(shot->ray[a])) return false;length+=shot->ray[a]*shot->ray[a];}
    return length>.95f && length<1.05f;
}

static void clear_combat_transport(void)
{
    for (unsigned i=0;i<REMOTE_SHOTS;++i) {
        if (remote_shots[i].unit)
            remove_visual_unit(remote_shots[i].unit,bolt_mesh_resources[remote_shots[i].shot.variant]);
        memset(&remote_shots[i],0,sizeof remote_shots[i]);
    }
    clear_encounter_rows();
    memset(host_live_shots,0,sizeof host_live_shots);
    memset(recovery_peers,0,sizeof recovery_peers);
    memset(remote_ended_tickets,0,sizeof remote_ended_tickets);
    combat_clock_valid=false;combat_clock_offset=0;next_clock_request=next_recovery_request=0;
    recovery_complete=false;epoch_published=false;
    wire_head=wire_count=0;wire_sequence=remote_wire_sequence=combat_epoch=0;next_wire_flush=0;
    remote_wire_received=false;
    if (host_mission() && api->share_set) api->share_set(owner,combat_epoch_key,NULL,0);
}

static uint32_t network_of_entity(uint32_t entity)
{
    uint32_t network=INVALID_NETWORK;
    if (entity && entity!=INVALID_ENTITY) read_value(describe_entity(entity),16,&network,4);
    return network;
}

static bool request_pack_supply(uint32_t avatar,uint32_t pack)
{
    if (!api->send) return false;
    if (!supply_sequence) supply_sequence=(uint32_t)GetTickCount64();
    SupplyPacket packet={COMBAT_WIRE_MAGIC,COMBAT_WIRE_VERSION,WIRE_SUPPLY,++supply_sequence,
                         network_of_entity(avatar),network_of_entity(pack),equipment_epoch};
    if (!packet.epoch || !packet.avatar || packet.avatar>=INVALID_NETWORK || !packet.pack || packet.pack>=INVALID_NETWORK) return false;
    const int result=combat_send(HF_TO_HOST,&packet,sizeof packet);
    if (result) api->log(owner,"[SUPPLY-NET] request refused; press supply again when connected");
    return result==0;
}

static void accept_supply_request(const HfMessageEvent *event)
{
    if (!host_mission() || event->bytes!=sizeof(SupplyPacket) || !api->entity_of_network) return;
    SupplyPacket packet;memcpy(&packet,event->data,sizeof packet);
    if (!equipment_epoch || packet.epoch!=equipment_epoch) return;
    const uint32_t avatar=api->entity_of_network(owner,packet.avatar),pack=api->entity_of_network(owner,packet.pack);
    if (!living_avatar(avatar) || equipment_resource(pack)!=experimental_pack_entity) return;
    const HfPlayerManager *players=hf_global_PlayerManager(owner);
    bool owns=false;
    for (unsigned i=0;i<player_count(players);++i) {
        uint64_t peer=0;void *descriptor=NULL;uint32_t entity=0;
        if (read_value(players,0x2C8u+0x38u*i,&peer,8) && peer==event->from &&
            read_value(players,0xE8u+8u*i,&descriptor,sizeof descriptor) &&
            read_value(descriptor,8,&entity,4) && entity==avatar) owns=true;
    }
    if (!owns) return;
    const HfInventoryManager *inventory=hf_global_InventoryManager(owner);
    uint32_t index,actual_pack=0;void *records=NULL;
    if (!equipment_map_index(inventory,0x28,avatar,&index) || index>=0x10000 ||
        !read_value(inventory,offsetof(HfInventoryManager,records),&records,sizeof records) ||
        !read_value(records,index*0x30u+0x0Cu,&actual_pack,4) || actual_pack!=pack) return;
    unsigned slot=0;
    while (slot<MAX_BOSS_PLAYERS && supply_replay[slot].peer && supply_replay[slot].peer!=event->from) ++slot;
    if (slot==MAX_BOSS_PLAYERS || (supply_replay[slot].peer &&
        !encounter_sequence_after(packet.sequence,supply_replay[slot].sequence))) return;
    supply_replay[slot].peer=event->from;supply_replay[slot].sequence=packet.sequence;
    float foot[3];
    if (entity_position(avatar,foot)) drop_pack_supply(pack,foot,GetTickCount64());
}

static void combat_message(HfMod *mod,const HfEventInfo *info,void *user)
{
    if (!initialization_committed) return;
    (void)mod;(void)user;
    if (!info || info->size<sizeof(HfMessageEvent) || api->game_state(owner)!=HF_STATE_MISSION) return;
    const HfMessageEvent *event=(const HfMessageEvent *)info;
    uint32_t header[3];
    if (event->bytes<sizeof header) return;
    memcpy(header,event->data,sizeof header);
    if (header[0]!=COMBAT_WIRE_MAGIC || header[1]!=COMBAT_WIRE_VERSION) return;
    if (header[2]==WIRE_SUPPLY) {accept_supply_request(event);return;}
    if (header[2]==WIRE_BARRIER_REQUEST) {accept_barrier_request(event);return;}
    if (combat_control(event,header[2])) return;
    const bool recovery=header[2]==WIRE_RECOVER_SHOTS;
    if ((header[2]!=WIRE_SHOTS && !recovery) || host_mission() || !message_from_host(event->from) || event->bytes<WIRE_HEADER) return;
    ShotPacket packet={0};
    if (event->bytes>sizeof packet) return;
    memcpy(&packet,event->data,event->bytes);
    if (!packet.epoch || packet.network!=boss.network || packet.count>WIRE_BATCH ||
        event->bytes!=WIRE_HEADER+packet.count*sizeof(WireShot) || !combat_epoch || packet.epoch!=combat_epoch ||
        (!recovery && remote_wire_received && !encounter_sequence_after(packet.sequence,remote_wire_sequence))) return;
    for (unsigned i=0;i<packet.count;++i) if (!remote_shot_valid(&packet.shots[i])) return;
    if (!recovery) {remote_wire_sequence=packet.sequence;remote_wire_received=true;}
    const ULONGLONG now=GetTickCount64();
    for (unsigned i=0;i<packet.count;++i) {
        WireShot *shot=&packet.shots[i];
        if (shot->variant==UINT32_MAX) {
            remote_ended_tickets[remote_end_cursor++%REMOTE_SHOTS]=(EndedTicket){shot->ticket,now};
            for (unsigned j=0;j<REMOTE_SHOTS;++j) if (remote_shots[j].start && remote_shots[j].ticket==shot->ticket) {
                remove_visual_unit(remote_shots[j].unit,bolt_mesh_resources[remote_shots[j].shot.variant]);
                memset(&remote_shots[j],0,sizeof remote_shots[j]);
            }
            continue;
        }
        bool exists=false;
        for (unsigned j=0;j<REMOTE_SHOTS;++j) {
            if (remote_shots[j].start && remote_shots[j].ticket==shot->ticket) exists=true;
            if (remote_ended_tickets[j].ended && now-remote_ended_tickets[j].ended<15000u && remote_ended_tickets[j].ticket==shot->ticket) exists=true;
        }
        if (exists) continue;
        if (combat_clock_valid) {
            const int32_t transit=(int32_t)(combat_host_tick(now)-packet.host_tick);
            if (transit>2000) continue;
            if (transit>0) shot->age+=(uint32_t)transit;
        }
        if ((float)shot->age*.001f>=shot->lifetime) continue;
        for (unsigned j=0;j<REMOTE_SHOTS;++j) if (!remote_shots[j].start) {
            remote_shots[j].shot=*shot;remote_shots[j].ticket=shot->ticket;
            remote_shots[j].start=now-shot->age;break;
        }
    }
}

static void replicated_fire_projectile(void *system,uint32_t type,const float *origin,const float *ray,
                                       uint32_t entity,uint32_t zero,uint64_t zero2)
{
    if (!native_fire_projectile) return;
    native_fire_projectile(system,type,origin,ray,entity,zero,zero2);
    if (!host_simulates_boss() || entity==INVALID_ENTITY ||
        (entity!=boss.entity && entity!=(uint32_t)familiar_entity) || !combat_epoch) return;
    unsigned variant=0;while (variant<=MOON && type!=spell_bolts[variant]) ++variant;
    if (type==hand_bolt) variant=MOON+1;
    else if (type==impact_bolts[0]) variant=MOON;
    else if (type==impact_bolts[1]) variant=MOON+3;
    else if (variant>MOON) return;
    HfProjectileSettings settings;
    if (!api->projectile_row || !read_value((void *)api->projectile_row(type),0,&settings,sizeof settings)) return;
    QueuedWireShot captured={0},*queued=&captured;
    uint32_t counter=0;
    if (!read_value(system,PROJECTILE_COUNTER,&counter,4) || !counter) return;
    queued->shot=(WireShot){.ticket=counter-1u,.variant=variant,.speed=settings.velocity,.lifetime=settings.lifetime};
    memcpy(queued->shot.origin,origin,12);memcpy(queued->shot.ray,ray,12);
    if (!remote_shot_valid(&queued->shot)) return;
    queued->fired=GetTickCount64();
    remember_host_shot(queued);
    if (wire_count<WIRE_QUEUE) {wire_queue[(wire_head+wire_count)%WIRE_QUEUE]=*queued;++wire_count;}
    else {++wire_dropped;}
}

static void replicate_shot_end(uint32_t ticket)
{
    for (unsigned i=0;i<REMOTE_SHOTS;++i) if (host_live_shots[i].fired && host_live_shots[i].shot.ticket==ticket)
        host_live_shots[i].fired=0;
    HfSession session={0};if (api->session) api->session(owner,&session);
    if (session.role!=HF_SESSION_HOST || !host_simulates_boss() || !combat_epoch || wire_count==WIRE_QUEUE) return;
    QueuedWireShot *queued=&wire_queue[(wire_head+wire_count)%WIRE_QUEUE];
    queued->shot=(WireShot){.ticket=ticket,.variant=UINT32_MAX};queued->fired=GetTickCount64();++wire_count;
}

static void tick_combat_transport(ULONGLONG now)
{
    if (boss.entity==INVALID_ENTITY || encounter_over) return;
    HfSession session={0};if (api->session) api->session(owner,&session);
    if (!combat_check_authority(&session)) return;
    /* Allocate the encounter namespace in solo too; a peer can join later. */
    if (host_simulates_boss()) {
        if (!combat_epoch || !epoch_published) {
            if (!combat_epoch) {combat_epoch=(uint32_t)now^boss.network;if (!combat_epoch) combat_epoch=1;}
            const uint32_t snapshot[3]={COMBAT_WIRE_VERSION,boss.network,combat_epoch};
            if (session.role==HF_SESSION_HOST && (!api->share_set || api->share_set(owner,combat_epoch_key,snapshot,sizeof snapshot))) return;
            epoch_published=session.role==HF_SESSION_HOST;
        }
        tick_recovery_host(now);
        if (session.role==HF_SESSION_SOLO) {wire_head=wire_count=0;return;}
        if (!wire_count || now<next_wire_flush || !api->send) return;
        next_wire_flush=now+20u; /* <=50 messages/sec, leaving room for equipment requests */
        ShotPacket packet={.magic=COMBAT_WIRE_MAGIC,.version=COMBAT_WIRE_VERSION,.kind=WIRE_SHOTS,
            .network=boss.network,.epoch=combat_epoch,.sequence=++wire_sequence,.host_tick=(uint32_t)now};
        packet.count=wire_count<WIRE_BATCH ? wire_count : WIRE_BATCH;
        for (unsigned i=0;i<packet.count;++i) {
            QueuedWireShot *queued=&wire_queue[(wire_head+i)%WIRE_QUEUE];
            packet.shots[i]=queued->shot;packet.shots[i].age=(uint32_t)(now-queued->fired);
        }
        if (!combat_send(HF_TO_ALL,&packet,WIRE_HEADER+packet.count*sizeof(WireShot))) {
            wire_head=(wire_head+packet.count)%WIRE_QUEUE;wire_count-=packet.count;
        } else {++wire_send_failures;next_wire_flush=now+100u;}
        return;
    }
    uint32_t snapshot[3];
    if (!api->share_get || api->share_get(owner,combat_epoch_key,snapshot,sizeof snapshot)!=sizeof snapshot ||
        snapshot[0]!=COMBAT_WIRE_VERSION || snapshot[1]!=boss.network) {
        if (combat_epoch) clear_combat_transport();
        return;
    }
    if (combat_epoch!=snapshot[2]) {clear_combat_transport();combat_epoch=snapshot[2];}
    tick_recovery_client(now);
    for (unsigned i=0;i<REMOTE_SHOTS;++i) {
        if (!remote_shots[i].start) continue;
        WireShot *shot=&remote_shots[i].shot;
        const float age=(float)(now-remote_shots[i].start)*.001f;
        if (age>=shot->lifetime) {
            remove_visual_unit(remote_shots[i].unit,bolt_mesh_resources[shot->variant]);
            memset(&remote_shots[i],0,sizeof remote_shots[i]);continue;
        }
        float point[3],pose[16];for (unsigned a=0;a<3;++a) point[a]=shot->origin[a]+shot->ray[a]*shot->speed*age;
        if (!remote_shots[i].unit) {
            oriented_pose(point,shot->ray,.5f,pose);
            remote_shots[i].unit=spawn_visual(boss_world(),bolt_mesh_resources[shot->variant],pose);
            if (remote_shots[i].unit) toggle_unit_hit_actors(remote_shots[i].unit,false);
        } else if (unit_from_handle && unit_from_handle(remote_shots[i].unit) && set_local_position)
            set_local_position(remote_shots[i].unit,0,point);
    }
}
