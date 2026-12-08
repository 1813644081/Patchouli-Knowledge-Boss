/* Three registered archetypes, independent native entity/Health instances.
 * Replicate slot and element by network id; local entity ids differ. */
typedef struct {
    uint32_t network,kind,slot,element,sequence;
    float origin[3];
} ConstructPacket;
_Static_assert(sizeof(ConstructPacket)<=64,"construct metadata packet");
static struct { uint32_t entity,network,kind,sequence; bool authority,resolved; ULONGLONG deadline,next_sync; } construct_network[32];
static const uint64_t construct_share_key=UINT64_C(0x7061746300000000);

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
        api->log(owner,"Construct %08x native HP initialized %d/%d",entity,initial,maximum);
        return true;
    }
    return false;
}

static bool construct_spawn_event(const HfSpawnEvent *event)
{
    if (!event->resource || (event->resource!=small_stone_resource &&
        event->resource!=native_prop_resources[0] && event->resource!=native_prop_resources[1]) ||
        !event->entity || event->entity==INVALID_ENTITY) return false;
    for (unsigned i=0;i<32;++i) if (construct_network[i].entity==event->entity) {
        if (construct_network[i].network==event->network) return true;
        clear_construct_metadata(event->entity);break;
    }
    const uint32_t unit=entity_unit(event->entity);
    if (unit) {
        if (set_visibility) set_visibility(unit,0,1);
        enable_native_prop_actor(unit,event->resource==small_stone_resource ? PROP_STONE :
            event->resource==native_prop_resources[0] ? PROP_TOWER : PROP_BOOK);
    }
    for (unsigned i=0;i<32;++i) {
        if (construct_network[i].entity) continue;
        construct_network[i].entity=event->entity;construct_network[i].network=event->network;
        construct_network[i].kind=event->resource==small_stone_resource ? PROP_STONE :
            event->resource==native_prop_resources[0] ? PROP_TOWER : PROP_BOOK;
        construct_network[i].authority=event->authority==1;construct_network[i].resolved=false;
        construct_network[i].deadline=GetTickCount64()+10000u;
        return true;
    }
    api->log(owner,"Construct metadata slots exhausted for %08x",event->entity);
    return true;
}

static void clear_construct_metadata(uint32_t entity)
{
    for (unsigned i=0;i<32;++i) if (entity && construct_network[i].entity==entity) {
        if (construct_network[i].authority && api->share_set)
            encounter_share_set(owner,construct_share_key+construct_network[i].network,NULL,0);
        memset(&construct_network[i],0,sizeof construct_network[i]);
    }
}

static void sync_constructs(ULONGLONG now)
{
    for (unsigned i=0;i<32;++i) {
        if (!construct_network[i].entity || now<construct_network[i].next_sync) continue;
        construct_network[i].next_sync=now+100u;
        const uint32_t entity=construct_network[i].entity,network=construct_network[i].network;
        ConstructPacket packet={.network=network,.sequence=construct_network[i].sequence+1u};bool found=false;
        if (construct_network[i].authority) {
            for (unsigned j=0;j<NATIVE_PROP_COUNT;++j) if ((uint32_t)native_props[j].entity==entity) {
                packet.kind=native_props[j].kind;packet.slot=j;
                memcpy(packet.origin,native_props[j].goal,sizeof packet.origin);found=true;break;
            }
            for (unsigned j=0;j<SMALL_STONE_LIMIT && !found;++j) if ((uint32_t)small_stones[j].entity==entity) {
                packet.kind=PROP_STONE;packet.slot=j;packet.element=small_stones[j].element;
                memcpy(packet.origin,small_stones[j].origin,sizeof packet.origin);found=true;
            }
            if (found) found=packet.kind==construct_network[i].kind && api->share_set && network!=INVALID_NETWORK && network &&
                !encounter_share_set(owner,construct_share_key+network,&packet,sizeof packet);
        } else if (api->share_get && encounter_share_get(owner,construct_share_key+network,&packet,sizeof packet)==sizeof packet) {
            bool valid=packet.network==network && packet.kind==construct_network[i].kind &&
                (!construct_network[i].resolved || encounter_sequence_after(packet.sequence,construct_network[i].sequence));
            for (unsigned a=0;a<3;++a) valid=valid && isfinite(packet.origin[a]) && fabsf(packet.origin[a])<100000;
            if (valid && packet.kind==PROP_STONE && packet.slot<SMALL_STONE_LIMIT && packet.element<ELEMENT_COUNT) {
                const unsigned j=packet.slot;
                if (!small_stones[j].entity) {
                    memset(&small_stones[j],0,sizeof small_stones[j]);small_stones[j].element=packet.element;
                    memcpy(small_stones[j].origin,packet.origin,sizeof packet.origin);small_stones[j].spawn_deadline=now+6000u;
                    InterlockedExchange(&small_stones[j].entity,(LONG)entity);InterlockedIncrement(&active_small_stones);
                }
                found=(uint32_t)small_stones[j].entity==entity;
            } else if (valid && packet.kind<PROP_STONE && packet.slot<NATIVE_PROP_COUNT &&
                (packet.kind==PROP_TOWER ? packet.slot<3 : packet.slot>=3)) {
                NativeProp *prop=&native_props[packet.slot];
                if ((uint32_t)prop->entity==entity && prop->network && prop->network!=network)
                    retire_native_prop(packet.slot,false);
                if (!prop->entity) {
                    memset(prop,0,sizeof *prop);prop->kind=packet.kind;prop->health=packet.kind==PROP_TOWER ? 3000 : 250;
                    memcpy(prop->goal,packet.origin,sizeof packet.origin);prop->deadline=now+6000u;
                    InterlockedExchange(&prop->entity,(LONG)entity);
                }
                found=(uint32_t)prop->entity==entity;
                if (found) {prop->network=network;memcpy(prop->goal,packet.origin,sizeof prop->goal);}
            }
        }
        if (found) {construct_network[i].resolved=true;construct_network[i].sequence=packet.sequence;}
        else if (now>=construct_network[i].deadline) {
            if (api->is_authority && api->is_authority(owner,entity)<0)
                clear_construct_metadata(entity);
            else construct_network[i].deadline=now+10000u;
        }
    }
}
