/* Native props have one row per physical slot. A delayed spawn event is
 * optional for readers: resolve the network id on this machine each time.
 * Stones retain the original network-keyed packet and its timing. */
typedef struct {
    uint32_t network,kind,slot,element,sequence;
    float origin[3];
} StonePacket;
enum { PROP_WIRE_VERSION=2 };
typedef struct {
    uint32_t version,epoch,generation,sequence,network,slot,kind,state;
    float origin[3];
} ConstructPacket;
_Static_assert(sizeof(ConstructPacket)<=HF_SHARE_VALUE_MAX && sizeof(StonePacket)==32,"construct metadata packet");
typedef struct {
    uint32_t entity,network,kind,sequence;
    bool authority,resolved;
    ULONGLONG deadline,next_sync;
    uint64_t update;
} ConstructBinding;
static ConstructBinding construct_network[32];
static struct PropWireState {
    uint32_t epoch,generation,sequence,network;
    ULONGLONG next;
    bool ended,waiting;
} prop_wire[NATIVE_PROP_COUNT];
static const uint64_t construct_share_key=UINT64_C(0x7061746300000000);
static const uint64_t prop_slot_key=UINT64_C(0x7061746300010000);

static bool initialize_construct_health(uint32_t entity,int32_t maximum)
{
    const HfHealthManager *manager=hf_global_HealthManager(owner);
    uint32_t count;void *descriptors=NULL,*records=NULL,*ext=NULL;
    if (!manager || !read_value(manager,offsetof(HfHealthManager,count),&count,4) || count>65536 ||
        !read_value(manager,offsetof(HfHealthManager,descriptors),&descriptors,sizeof descriptors) ||
        !read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) ||
        !read_value(manager,offsetof(HfHealthManager,ext),&ext,sizeof ext) || !descriptors || !records || !ext) return false;
    for (uint32_t i=0;i<count;++i) {
        void *descriptor=NULL;uint32_t id,life;int32_t hp,old_max;
        if (!read_value(descriptors,i*sizeof descriptor,&descriptor,sizeof descriptor) ||
            !read_value(descriptor,8,&id,4) || id!=entity) continue;
        const uintptr_t health=(uintptr_t)records+i*0x1B8u+0x14u,limit=(uintptr_t)ext+i*0x1Cu+0x14u;
        if (!read_value((void *)health,0,&hp,4) || !read_value((void *)limit,0,&old_max,4) ||
            !read_value(records,i*0x1B8u+0x19Cu,&life,4) || hp<=0 || life>=2 || old_max<=0) return false;
        /* Initialization only; keep damage already received. All later hits
         * and deaths remain entirely with the native Health component. */
        const int64_t remaining=(int64_t)maximum-((int64_t)old_max-hp);
        const int32_t initial=remaining<1 ? 1 : remaining>maximum ? maximum : (int32_t)remaining;
        if (api->write(limit,&maximum,4)) return false;
        if (api->write(health,&initial,4)) {api->write(limit,&old_max,4);return false;}
        PW_LOG(api, owner,"Construct %08x native HP initialized %d/%d",entity,initial,maximum);
        return true;
    }
    return false;
}

static bool initialize_prop_health(NativeProp *p,int32_t maximum)
{
    const HfHealthManager *manager=hf_global_HealthManager(owner);
    const uint32_t entity=(uint32_t)p->entity,generation=p->generation;
    uint32_t count;void *descriptors=NULL,*records=NULL,*ext=NULL;
    if (!manager || !prop_owner(p) || !prop_matches(p,NULL) || api->is_authority(owner,entity)!=1 ||
        !read_value(manager,offsetof(HfHealthManager,count),&count,4) || count>65536 ||
        !read_value(manager,offsetof(HfHealthManager,descriptors),&descriptors,sizeof descriptors) ||
        !read_value(manager,offsetof(HfHealthManager,records),&records,sizeof records) ||
        !read_value(manager,offsetof(HfHealthManager,ext),&ext,sizeof ext) || !descriptors || !records || !ext) return false;
    for (uint32_t i=0;i<count;++i) {
        void *descriptor=NULL;uint32_t id,life;int32_t hp,old_max;
        if (!read_value(descriptors,i*sizeof descriptor,&descriptor,sizeof descriptor) ||
            !read_value(descriptor,8,&id,4) || id!=entity || !prop_health_descriptor(p,descriptor)) continue;
        const uintptr_t health=(uintptr_t)records+i*0x1B8u+0x14u,limit=(uintptr_t)ext+i*0x1Cu+0x14u;
        if (!read_value((void *)health,0,&hp,4) || !read_value((void *)limit,0,&old_max,4) ||
            !read_value(records,i*0x1B8u+0x19Cu,&life,4) || hp<=0 || life>=2 || old_max<=0) return false;
        /* Preserve damage received before the first successful bind. On an
         * abnormal replacement, never raise the last verified native HP. */
        const int64_t remaining=(int64_t)maximum-((int64_t)old_max-hp);
        int32_t initial=remaining<1 ? 1 : remaining>maximum ? maximum : (int32_t)remaining;
        if (p->restore_health>0 && initial>p->restore_health) initial=p->restore_health;
        if (old_max!=maximum && !record_write_verified(limit,&maximum,4)) return false;
        if (!prop_same(p,entity,generation) || !prop_matches(p,NULL) ||
            !record_bytes_match(health,&hp,4) ||
            (hp!=initial && !record_write_verified(health,&initial,4))) {
            if (old_max!=maximum && prop_same(p,entity,generation) && prop_matches(p,NULL) &&
                record_bytes_match(limit,&maximum,4)) record_write_verified(limit,&old_max,4);
            return false;
        }
        if (!prop_same(p,entity,generation) || !prop_matches(p,NULL)) return false;
        PW_LOG(api, owner,"[PROP-HEALTH] gen=%u entity=%08x hp=%d/%d previous_cap=%d",generation,entity,initial,maximum,p->restore_health);
        return true;
    }
    return false;
}

static bool construct_observed(unsigned slot)
{
    NativeProp *p=&native_props[slot];
    for (unsigned i=0;i<32;++i) {
        ConstructBinding *b=&construct_network[i];
        if (!b->entity || b->entity!=(uint32_t)p->entity || b->kind!=p->kind ||
            (p->network && prop_network_valid(b->network) && p->network!=b->network)) continue;
        if (prop_network_valid(b->network)) p->network=b->network;
        if (b->update>p->spawn_update) p->spawn_update=b->update;
        b->resolved=true;
        return true;
    }
    return false;
}
static bool construct_spawn_event(const HfSpawnEvent *event)
{
    if (!event->resource || (event->resource!=small_stone_resource &&
        event->resource!=native_prop_resources[0] && event->resource!=native_prop_resources[1]) ||
        !event->entity || event->entity==INVALID_ENTITY) return false;
    const uint32_t kind=event->resource==small_stone_resource ? PROP_STONE :
        event->resource==native_prop_resources[0] ? PROP_TOWER : PROP_BOOK;
    for (unsigned i=0;i<32;++i) if (construct_network[i].entity==event->entity) {
        ConstructBinding *b=&construct_network[i];
        if (event->info.update && b->update>event->info.update) return true;
        if (b->network==event->network && b->kind==kind) return true;
        clear_construct_metadata(event->entity);break;
    }
    const uint32_t unit=entity_unit(event->entity);
    if (unit && (kind==PROP_STONE || native_identity(event->entity,event->resource,event->network,unit,NULL,NULL))) {
        if (set_visibility) set_visibility(unit,0,1);
        enable_native_prop_actor(unit,kind);
    }
    for (unsigned i=0;i<32;++i) {
        if (construct_network[i].entity) continue;
        construct_network[i]=(ConstructBinding){.entity=event->entity,.network=event->network,.kind=kind,
            .authority=event->authority==1,.deadline=GetTickCount64()+10000u,.update=event->info.update};
        if (kind!=PROP_STONE) for (unsigned j=0;j<NATIVE_PROP_COUNT;++j)
            if ((uint32_t)native_props[j].entity==event->entity) construct_observed(j);
        return true;
    }
    PW_LOG(api, owner,"Construct metadata slots exhausted for %08x",event->entity);
    return true;
}
static void clear_construct_metadata(uint32_t entity)
{
    for (unsigned i=0;i<32;++i) if (entity && construct_network[i].entity==entity) {
        if (construct_network[i].kind==PROP_STONE && construct_network[i].authority &&
            prop_network_valid(construct_network[i].network) && api->share_set)
            encounter_share_set(owner,construct_share_key+construct_network[i].network,NULL,0);
        memset(&construct_network[i],0,sizeof construct_network[i]);
    }
}

static void forget_construct_binding(unsigned slot)
{
    struct PropWireState *w=&prop_wire[slot];
    if (w->epoch && w->epoch==combat_epoch && host_mission() && api->share_set)
        encounter_share_set(owner,prop_slot_key+slot,NULL,0);
    memset(w,0,sizeof *w);
}
static void publish_prop(unsigned slot,ULONGLONG now,bool end)
{
    NativeProp *p=&native_props[slot];
    struct PropWireState *w=&prop_wire[slot];
    if (!p->epoch || p->epoch!=combat_epoch || !p->generation || p->remote ||
        !prop_network_valid(p->network) || !api->share_set || !encounter_point_valid(p->goal)) return;
    if (w->epoch!=p->epoch || w->generation!=p->generation)
        *w=(struct PropWireState){.epoch=p->epoch,.generation=p->generation,.network=p->network};
    if (w->ended || (!end && now<w->next)) return;
    w->next=now+100u;
    /* A failed send is queued by encounter_share_set; never reuse its serial. */
    const uint32_t state=end ? PROP_ENDED : p->state==PROP_BOUND && !p->pose_ready ? PROP_LOST : p->state;
    ConstructPacket packet={.version=PROP_WIRE_VERSION,.epoch=p->epoch,.generation=p->generation,
        .sequence=++w->sequence,.network=p->network,.slot=slot,.kind=p->kind,.state=state};
    memcpy(packet.origin,p->goal,sizeof packet.origin);
    w->ended=end;
    if (encounter_share_set(owner,prop_slot_key+slot,&packet,sizeof packet)) w->next=now+250u;
}
static void receive_prop(unsigned slot,ULONGLONG now)
{
    struct PropWireState *w=&prop_wire[slot];
    if (w->epoch!=combat_epoch) *w=(struct PropWireState){.epoch=combat_epoch};
    if (now<w->next) return;
    w->next=now+100;
    ConstructPacket packet={0};
    if (encounter_share_get(owner,prop_slot_key+slot,&packet,sizeof packet)!=sizeof packet ||
        packet.version!=PROP_WIRE_VERSION || packet.epoch!=combat_epoch || !packet.generation ||
        packet.slot!=slot || packet.kind!=(slot<3 ? PROP_TOWER : PROP_BOOK) ||
        !prop_network_valid(packet.network) || packet.state>PROP_ENDED ||
        !encounter_point_valid(packet.origin)) return;
    if (w->generation==packet.generation) {
        if (w->ended || w->network!=packet.network ||
            (!(w->waiting && packet.sequence==w->sequence) && !encounter_sequence_after(packet.sequence,w->sequence))) return;
    } else if (w->generation && !encounter_sequence_after(packet.generation,w->generation)) return;
    NativeProp *p=&native_props[slot];
    if ((p->entity && !p->remote) || p->retiring || prop_requests[slot].busy) return;
    const bool newer=p->epoch!=combat_epoch || p->generation!=packet.generation;
    if (p->entity && (newer || packet.state==PROP_ENDED)) retire_native_prop(slot,false);
    /* Remember a newer generation even if its local spawn is late. Re-read
     * this exact packet on the next poll without accepting older generations. */
    w->network=packet.network;w->generation=packet.generation;w->sequence=packet.sequence;
    w->ended=packet.state==PROP_ENDED;w->waiting=!w->ended;
    if (packet.state!=PROP_ENDED) {
        if (!api->entity_of_network || !api->is_authority) return;
        const uint32_t entity=api->entity_of_network(owner,packet.network);
        NativeIdentity id;
        if (!entity || entity==INVALID_ENTITY || api->is_authority(owner,entity)!=0 ||
            !native_identity(entity,native_prop_resources[packet.kind],packet.network,0,NULL,&id)) return;
        void *world=boss_world();
        if (world && world!=id.world) return;
        if (p->entity && ((uint32_t)p->entity!=entity || p->network!=packet.network || p->unit!=id.unit)) {
            if (prop_matches(p,NULL)) return;
            retire_native_prop(slot,false);
        }
        if (!p->entity) {
            for (unsigned j=0;j<NATIVE_PROP_COUNT;++j) if (j!=slot && (uint32_t)native_props[j].entity==entity) return;
            *p=(NativeProp){.kind=packet.kind,.epoch=packet.epoch,.generation=packet.generation,.network=packet.network,
                .unit=id.unit,.world=id.world,.object=unit_from_handle(id.unit),.remote=true,.deadline=now+6000u};
            InterlockedExchange(&p->entity,(LONG)entity);
            construct_observed(slot);
        }
        p->last_packet=now;p->remote_hold=packet.state!=PROP_BOUND;
        if (p->remote_hold) p->pose_ready=false;
        memcpy(p->goal,packet.origin,sizeof p->goal);
    }
    w->waiting=false;
}
static void sync_constructs(ULONGLONG now)
{
    if (combat_epoch && !combat_authority_lost && !encounter_over && !last_spell.start && !remote_finale_stage) {
        const bool host=host_simulates_boss();
        for (unsigned j=0;j<NATIVE_PROP_COUNT;++j) {
            if (host) {
                if (native_props[j].entity) publish_prop(j,now,false);
            } else if (api->share_get && !host_mission()) receive_prop(j,now);
        }
    }
    for (unsigned i=0;i<32;++i) {
        ConstructBinding *b=&construct_network[i];
        if (!b->entity || now<b->next_sync) continue;
        b->next_sync=now+100u;
        const uint32_t entity=b->entity,network=b->network;
        StonePacket packet={.network=network,.sequence=b->sequence+1u};bool found=false;
        if (b->kind==PROP_STONE && b->authority) {
            for (unsigned j=0;j<SMALL_STONE_LIMIT && !found;++j) if ((uint32_t)small_stones[j].entity==entity) {
                packet.kind=PROP_STONE;packet.slot=j;packet.element=small_stones[j].element;
                memcpy(packet.origin,small_stones[j].origin,sizeof packet.origin);found=true;
            }
            if (found) found=api->share_set && prop_network_valid(network) &&
                !encounter_share_set(owner,construct_share_key+network,&packet,sizeof packet);
        } else if (b->kind==PROP_STONE && api->share_get && prop_network_valid(network) &&
                   encounter_share_get(owner,construct_share_key+network,&packet,sizeof packet)==sizeof packet) {
            bool valid=packet.network==network && packet.kind==PROP_STONE &&
                (!b->resolved || encounter_sequence_after(packet.sequence,b->sequence));
            for (unsigned a=0;a<3;++a) valid=valid && isfinite(packet.origin[a]) && fabsf(packet.origin[a])<100000;
            if (valid && packet.slot<SMALL_STONE_LIMIT && packet.element<ELEMENT_COUNT) {
                const unsigned j=packet.slot;
                if (!small_stones[j].entity) {
                    memset(&small_stones[j],0,sizeof small_stones[j]);small_stones[j].element=packet.element;
                    memcpy(small_stones[j].origin,packet.origin,sizeof packet.origin);small_stones[j].spawn_deadline=now+6000u;
                    InterlockedExchange(&small_stones[j].entity,(LONG)entity);InterlockedIncrement(&active_small_stones);
                }
                found=(uint32_t)small_stones[j].entity==entity;
            }
        }
        if (found) {b->resolved=true;b->sequence=packet.sequence;}
        else if (now>=b->deadline) {
            if (api->is_authority && api->is_authority(owner,entity)<0)
                clear_construct_metadata(entity);
            else b->deadline=now+10000u;
        }
    }
}
