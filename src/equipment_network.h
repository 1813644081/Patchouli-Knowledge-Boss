/* Equipment works outside the boss encounter. Its own mission epoch prevents
 * delayed requests binding to a new mission's reused network ids. */
static const uint64_t equipment_epoch_key=UINT64_C(0x7061746368657100),barrier_rows_key=UINT64_C(0x7061746368627200);
typedef struct {uint32_t magic,version,kind,sequence,avatar,weapon,enabled,epoch;} BarrierRequest;
typedef struct {uint32_t version,epoch,avatar,weapon,shield,sequence;} BarrierBinding;
static struct {uint64_t peer;uint32_t avatar,weapon,sequence;bool enabled;ULONGLONG expires;} barrier_inputs[MAX_BOSS_PLAYERS];
static uint32_t barrier_request_sequence,barrier_binding_sequence,last_barrier_weapon,last_barrier_avatar;
static ULONGLONG next_barrier_request,next_barrier_publish;
static bool equipment_epoch_published;

static void reset_barrier_network(void)
{
    if (host_mission() && api->share_set) {
        if (api->share_set(owner,equipment_epoch_key,NULL,0)) api->log(owner,"[EQUIPMENT-NET] epoch cleanup refused");
        for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i)
            if (api->share_set(owner,barrier_rows_key+i,NULL,0)) api->log(owner,"[EQUIPMENT-NET] barrier cleanup refused slot=%u",i);
    }
    memset(barrier_inputs,0,sizeof barrier_inputs);equipment_epoch=0;equipment_epoch_published=false;
    barrier_request_sequence=barrier_binding_sequence=last_barrier_weapon=last_barrier_avatar=0;
    next_barrier_request=next_barrier_publish=0;
}
static bool barrier_peer_owns_avatar(uint64_t peer,uint32_t avatar)
{
    const HfPlayerManager *players=hf_global_PlayerManager(owner);
    for (unsigned i=0;i<player_count(players);++i) {
        uint64_t actual=0;void *descriptor=NULL;uint32_t entity=0;
        if (read_value(players,0x2C8u+0x38u*i,&actual,8) && actual==peer &&
            read_value(players,0xE8u+8u*i,&descriptor,sizeof descriptor) && read_value(descriptor,8,&entity,4) && entity==avatar) return true;
    }
    return false;
}
static void accept_barrier_request(const HfMessageEvent *event)
{
    if (!host_mission() || !api->entity_of_network || event->bytes!=sizeof(BarrierRequest)) return;
    BarrierRequest request;memcpy(&request,event->data,sizeof request);
    if (!equipment_epoch || request.epoch!=equipment_epoch || request.enabled>1 ||
        !request.avatar || request.avatar>=INVALID_NETWORK || (request.enabled && (!request.weapon || request.weapon>=INVALID_NETWORK))) return;
    const uint32_t avatar=api->entity_of_network(owner,request.avatar),weapon=request.enabled ? api->entity_of_network(owner,request.weapon) : 0;
    if (!barrier_peer_owns_avatar(event->from,avatar) || !living_avatar(avatar) ||
        (request.enabled && (equipment_resource(weapon)!=elemental_ally_entity || current_wielded_weapon(avatar)!=weapon))) return;
    for (unsigned i=1;i<MAX_BOSS_PLAYERS;++i) {
        if (barrier_inputs[i].peer && barrier_inputs[i].peer!=event->from &&
            GetTickCount64()>=barrier_inputs[i].expires && !ally_barriers[i].entity) {
            const uint32_t old=api->entity_of_network(owner,barrier_inputs[i].avatar);
            if (!barrier_peer_owns_avatar(barrier_inputs[i].peer,old)) memset(&barrier_inputs[i],0,sizeof barrier_inputs[i]);
        }
        if (barrier_inputs[i].peer && barrier_inputs[i].peer!=event->from) continue;
        if (barrier_inputs[i].peer && !encounter_sequence_after(request.sequence,barrier_inputs[i].sequence)) return;
        barrier_inputs[i].peer=event->from;barrier_inputs[i].sequence=request.sequence;
        barrier_inputs[i].avatar=request.avatar;barrier_inputs[i].weapon=request.weapon;
        barrier_inputs[i].enabled=request.enabled!=0;barrier_inputs[i].expires=GetTickCount64()+1500u;return;
    }
}
static void tick_ally_barriers(uint32_t avatar,uint32_t weapon,ULONGLONG now)
{
    if (host_mission()) {
        if (!equipment_epoch) {equipment_epoch=(uint32_t)now^GetCurrentProcessId();if (!equipment_epoch) equipment_epoch=1;}
        HfSession session={.role=HF_SESSION_SOLO};if (api->session) api->session(owner,&session);
        if (session.role==HF_SESSION_SOLO) equipment_epoch_published=false;
        if (session.role==HF_SESSION_HOST && !equipment_epoch_published && api->share_set) {
            const uint32_t epoch[2]={COMBAT_WIRE_VERSION,equipment_epoch};
            equipment_epoch_published=!api->share_set(owner,equipment_epoch_key,epoch,sizeof epoch);
        }
        barrier_inputs[0].avatar=network_of_entity(avatar);barrier_inputs[0].weapon=network_of_entity(weapon);
        barrier_inputs[0].enabled=weapon!=0;barrier_inputs[0].expires=now+1500u;
        for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
            uint32_t player=i==0 ? avatar : (api->entity_of_network ? api->entity_of_network(owner,barrier_inputs[i].avatar) : 0);
            uint32_t held=i==0 ? weapon : (api->entity_of_network ? api->entity_of_network(owner,barrier_inputs[i].weapon) : 0);
            if (!barrier_inputs[i].enabled || now>=barrier_inputs[i].expires || !living_avatar(player) ||
                equipment_resource(held)!=elemental_ally_entity || current_wielded_weapon(player)!=held ||
                (i && !barrier_peer_owns_avatar(barrier_inputs[i].peer,player))) held=0;
            update_ally_shield(&ally_barriers[i],held,now);
        }
        if (session.role==HF_SESSION_HOST && now>=next_barrier_publish && api->share_set) {
            bool failed=false;
            for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
                const AllyBarrierState *state=&ally_barriers[i];
                const BarrierBinding binding={COMBAT_WIRE_VERSION,equipment_epoch,barrier_inputs[i].avatar,
                    network_of_entity(state->weapon),network_of_entity(state->entity),++barrier_binding_sequence};
                failed|=api->share_set(owner,barrier_rows_key+i,state->entity && !state->retiring ? &binding : NULL,
                    state->entity && !state->retiring ? sizeof binding : 0)!=0;
            }
            next_barrier_publish=now+(failed ? 200u : 100u);
        }
        return;
    }
    uint32_t epoch[2];
    if (!api->share_get || api->share_get(owner,equipment_epoch_key,epoch,sizeof epoch)!=sizeof epoch || epoch[0]!=COMBAT_WIRE_VERSION || !epoch[1]) return;
    if (equipment_epoch!=epoch[1]) {
        memset(ally_barriers,0,sizeof ally_barriers);equipment_epoch=epoch[1];next_barrier_request=0;
    }
    if (avatar && (now>=next_barrier_request || weapon!=last_barrier_weapon || avatar!=last_barrier_avatar)) {
        const BarrierRequest request={COMBAT_WIRE_MAGIC,COMBAT_WIRE_VERSION,WIRE_BARRIER_REQUEST,++barrier_request_sequence,
            network_of_entity(avatar),network_of_entity(weapon),weapon!=0,equipment_epoch};
        const bool sent=!combat_send(HF_TO_HOST,&request,sizeof request);
        next_barrier_request=now+(sent ? 200u : 100u);
        if (sent) {last_barrier_weapon=weapon;last_barrier_avatar=avatar;}
    }
    for (unsigned i=0;i<MAX_BOSS_PLAYERS;++i) {
        BarrierBinding binding;AllyBarrierState *state=&ally_barriers[i];
        if (api->share_get(owner,barrier_rows_key+i,&binding,sizeof binding)!=sizeof binding ||
            binding.version!=COMBAT_WIRE_VERSION || binding.epoch!=equipment_epoch || !api->entity_of_network) {
            memset(state,0,sizeof *state);continue;
        }
        if (state->sequence_received && binding.sequence!=state->sequence && !encounter_sequence_after(binding.sequence,state->sequence)) continue;
        const uint32_t shield=api->entity_of_network(owner,binding.shield),held=api->entity_of_network(owner,binding.weapon),
            player=api->entity_of_network(owner,binding.avatar);
        if (equipment_resource(shield)!=ally_barrier_entity || equipment_resource(held)!=elemental_ally_entity ||
            !living_avatar(player) || current_wielded_weapon(player)!=held) continue;
        if (state->entity!=shield || state->weapon!=held) {
            memset(state,0,sizeof *state);state->entity=shield;state->weapon=held;
        }
        state->sequence=binding.sequence;state->sequence_received=true;state->network=binding.shield;
        if (!state->linked && now>=state->next_link) {state->next_link=now+150u;state->linked=link_ally_shield(state,held);}
    }
}
