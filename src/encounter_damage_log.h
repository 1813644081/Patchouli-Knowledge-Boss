/* Passive per-victim observations. SDK 20 damage source IDs are NETWORK
 * IDs. KillDispatch supplies an ENTITY ID. Never use either as the other.
 * An unresolved source is kept unknown, including in solo play. */
enum { OBS_BOSS=0, OBS_FAMILIAR=1, OBS_PROP=2, OBS_COUNT=OBS_PROP+NATIVE_PROP_COUNT };
typedef struct {
    uint32_t epoch,entity,generation,last_event,last_node;
    int32_t hp;
    uint32_t life;
    ULONGLONG at;
    bool sampled;
} ObservedHealth;
typedef struct {
    unsigned slot;
    uint32_t entity,epoch,generation,kind,element,node,dealer,attacker,number;
    int32_t amount,before;
    bool valid;
    const char *decision;
} DamageReceipt;
static ObservedHealth observed_hp[OBS_COUNT];
static volatile LONG receipt_number;
static _Thread_local uint32_t applying_entity;
static unsigned victim_slot(uint32_t entity)
{
    if (!entity || entity==INVALID_ENTITY) return OBS_COUNT;
    if (entity==boss.entity) return OBS_BOSS;
    if (entity==(uint32_t)familiar_entity) return OBS_FAMILIAR;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i)
        if ((uint32_t)native_props[i].entity==entity) return OBS_PROP+i;
    return OBS_COUNT;
}
static uint32_t victim_generation(unsigned slot)
{
    if (slot==OBS_BOSS) return combat_epoch;
    if (slot==OBS_FAMILIAR) return familiar_life.generation;
    return slot<OBS_COUNT ? native_props[slot-OBS_PROP].generation : 0;
}
static HfRef victim_resource(unsigned slot)
{
    if (slot==OBS_BOSS) return boss_resource;
    if (slot==OBS_FAMILIAR) return familiar_resource;
    if (slot>=OBS_COUNT) return 0;
    const unsigned kind=native_props[slot-OBS_PROP].kind;
    return kind<=PROP_BOOK ? native_prop_resources[kind] : 0;
}
static HfRef resolved_resource(uint32_t entity)
{
    if (!entity || entity==INVALID_ENTITY || !describe_entity) return 0;
    const void *d=describe_entity(entity);uint32_t actual=0;HfRef resource=0;
    if (!read_value(d,8,&actual,4) || actual!=entity || !read_value(d,0,&resource,8)) return 0;
    return resource;
}
static uint32_t local_source(uint32_t net)
{
    if (!net || net>=INVALID_NETWORK || !api->entity_of_network) return INVALID_ENTITY;
    return api->entity_of_network(owner,net);
}
/* Build 25480438, archive 792b2a2ba11ae85d, resource type unit.
 * Some infantry variants share the model under a different entity hash.
 * Group by the verified model only, never by a guessed faction or name. */
static const HfRef seaf_infantry_unit=UINT64_C(0x75f7e96af7dcd303);
static bool seaf_model(uint32_t e,HfRef resource)
{
    if (!describe_entity || !unit_from_handle || !unit_resource_name) return false;
    const void *d=describe_entity(e);
    uint32_t stored=0,unit=0,handle=0;HfRef actual=0;
    if (!read_value(d,8,&stored,4) || stored!=e || !read_value(d,0,&actual,8) || actual!=resource ||
        !read_value(d,12,&unit,4) || !unit || unit==UINT32_MAX) return false;
    const void *object=unit_from_handle(unit);void *world=NULL;
    return read_value(object,8,&handle,4) && handle==unit &&
        read_value(object,0x18,&world,sizeof world) && visual_world_active(world) &&
        unit_resource_name(unit)==seaf_infantry_unit;
}
static const char *origin_label(uint32_t e,HfRef r)
{
    if (!e || e==INVALID_ENTITY) return "unknown";
    if (e==local_player_avatar) return "player";
    for (unsigned j=0;j<MAX_BOSS_PLAYERS;++j)
        if (observed_players[j]==e || (j<target_count && targets[j].entity==e)) return "player";
    if (!r) return "unknown";
    if (r==boss_resource || r==familiar_resource || r==native_prop_resources[0] ||
        r==native_prop_resources[1] || r==small_stone_resource) return "encounter";
    switch (r) {
    case HF_ENTITY_SEAF_SAMSITE: case HF_ENTITY_SEAF_ARTILLERY:return "SEAF-facility";
    case HF_ENTITY_GATLING_SENTRY:case HF_ENTITY_AAC8_AUTOCANNON_SENTRY:
    case HF_ENTITY_AFLAM40_FLAME_SENTRY:case HF_ENTITY_AGM17_GAS_MORTAR_SENTRY:
    case HF_ENTITY_ALAS98_LASER_SENTRY:case HF_ENTITY_AM12_MORTAR_SENTRY:
    case HF_ENTITY_AM23_EMS_MORTAR_SENTRY:case HF_ENTITY_AMG43_MACHINE_GUN_SENTRY:
    case HF_ENTITY_AMLS4X_ROCKET_SENTRY:case HF_ENTITY_AXAR23_GUARD_DOG:return "automatic";
    case HF_ENTITY_ELEVATED_OVERSEER:case HF_ENTITY_CRESCENT_OVERSEER:case HF_ENTITY_WATCHER:
    case HF_ENTITY_HIVE_GUARD:case HF_ENTITY_BILE_WARRIOR:case HF_ENTITY_PYRO_TROOPER:return "vanilla-enemy";
    default:return r==seaf_infantry_unit || seaf_model(e,r) ? "SEAF-infantry" : "unknown";
    }
}
static const char *damage_label(uint32_t kind)
{
    static const char *const kinds[]={"projectile","ricochet","status","beam","explosion","impact","ability","flat","drowning","bleeding"};
    return kind<sizeof kinds/sizeof *kinds ? kinds[kind] : "unknown";
}
static void watch_health(unsigned slot,uint32_t entity,int32_t hp,uint32_t life,uint32_t event,uint32_t node)
{
    if (slot>=OBS_COUNT || !entity || life>16 || (!event && applying_entity==entity)) return;
    ObservedHealth *v=&observed_hp[slot];
    const uint32_t gen=victim_generation(slot);
    if (v->epoch!=combat_epoch || v->generation!=gen || v->entity!=entity)
        *v=(ObservedHealth){.epoch=combat_epoch,.generation=gen,.entity=entity};
    if (v->sampled && !event && (v->hp!=hp || v->life!=life)) {
        api->log(owner,"[HP-CHANGE] epoch=%u gen=%u entity=%08x hp=%d->%d life=%u->%u source=unmatched",
                 combat_epoch,gen,entity,v->hp,hp,v->life,life);
        v->last_event=v->last_node=0;
    }
    if (event && v->sampled && (hp<v->hp || life>v->life)) {
        v->last_event=event;v->last_node=node;v->at=GetTickCount64();
    }
    v->hp=hp;v->life=life;v->sampled=true;
}
static bool victim_hp(unsigned slot,uint32_t entity,int32_t *hp,uint32_t *life)
{
    int32_t maximum;
    if (slot==OBS_BOSS) return read_boss_health(hp,&maximum,life);
    if (slot==OBS_FAMILIAR) return read_familiar_health(hp,&maximum,life);
    return slot<OBS_COUNT && native_prop_health(entity,hp,life);
}
static void log_hit_zone(unsigned slot,uint32_t entity,uint32_t node,uint32_t number,const char *stage)
{
    if (!node || !api->record || !zone_of_node || slot>=OBS_COUNT) return;
    const HfRef r=victim_resource(slot);if (!r) return;
    const HfHealth *health=hf_record(owner,r,HfHealth);
    if (!health) return;
    const uintptr_t at=(uintptr_t)zone_of_node(0,(void *)health,node);
    const bool specific=health_zone_address(health,at);
    if (!specific && at!=(uintptr_t)health+0x40u) return;
    const int index=specific ? (int)((at-zone_address(health,0))/HEALTH_ZONE_STRIDE) : -1;
    uint32_t armor=0;float share=0;
    if (api->read(at+0xd8,&armor,4) || api->read(at+0xf8,&share,4)) return;
    api->log(owner,"[HIT-ZONE] stage=%s event=%u entity=%08x node=%08x zone=%d armor=%u share=%.3f seal=%u",
        stage,number,entity,node,index,armor,share,slot<OBS_PROP && seal_hit_name(slot==OBS_FAMILIAR,node));
}
static DamageReceipt begin_receipt(uint32_t target,uint32_t kind,uint32_t element,
                                   uint32_t dealer,uint32_t attacker,int32_t amount,uint32_t node)
{
    DamageReceipt d={.slot=victim_slot(target),.entity=target,.decision="native"};
    if (d.slot>=OBS_COUNT || !combat_epoch || !api->log || !amount ||
        (d.slot==OBS_BOSS && !seal_hit_name(false,node)) ||
        !victim_resource(d.slot) || resolved_resource(target)!=victim_resource(d.slot)) return d;
    d.epoch=combat_epoch;d.generation=victim_generation(d.slot);d.kind=kind;d.element=element;
    d.dealer=dealer;d.attacker=attacker;d.amount=amount;d.node=node;
    uint32_t life=0;d.valid=victim_hp(d.slot,target,&d.before,&life);
    if (d.valid) watch_health(d.slot,target,d.before,life,0,0);
    d.number=(uint32_t)InterlockedIncrement(&receipt_number);
    const uint32_t source=local_source(dealer),parent=local_source(attacker);
    const HfRef r=resolved_resource(source),p=resolved_resource(parent);
    api->log(owner,"[DAMAGE-SOURCE] event=%u epoch=%u gen=%u entity=%08x kind=%u/%s element=%u requested=%d dealer_net=%u owner_net=%u dealer=%08x/%016llx/%s owner=%08x/%016llx/%s",
        d.number,d.epoch,d.generation,target,kind,damage_label(kind),element,amount,dealer,attacker,
        source,(unsigned long long)r,origin_label(source,r),parent,(unsigned long long)p,origin_label(parent,p));
    log_hit_zone(d.slot,target,node,d.number,"apply");
    return d;
}
static void end_receipt(DamageReceipt *d)
{
    if (!d->number) return;
    int32_t after=0;uint32_t life=0;
    const bool same=d->epoch==combat_epoch && victim_slot(d->entity)==d->slot &&
        victim_generation(d->slot)==d->generation && resolved_resource(d->entity)==victim_resource(d->slot);
    const bool got=same && victim_hp(d->slot,d->entity,&after,&life);
    api->log(owner,"[DAMAGE-RESULT] event=%u entity=%08x hp=%d->%d valid=%u/%u delta=%lld life=%u decision=%s",
        d->number,d->entity,d->before,after,d->valid,got,got && d->valid ? (long long)d->before-after : 0LL,life,d->decision);
    if (got) watch_health(d->slot,d->entity,after,life,d->number,d->node);
}
static void death_evidence(uint32_t entity,const HfKillEvent *kill,const char *step)
{
    const unsigned slot=victim_slot(entity);
    if (slot>=OBS_COUNT || !api->log) return;
    const ObservedHealth *v=&observed_hp[slot];
    const bool current=v->sampled && v->entity==entity && v->epoch==combat_epoch && v->generation==victim_generation(slot);
    const uint32_t dealer=kill ? kill->dealer : INVALID_ENTITY;
    const HfRef r=resolved_resource(dealer);
    api->log(owner,"[DEATH-CAUSE] stage=%s entity=%08x gen=%u sampled=%u hp=%d life=%u local_dealer=%08x resource=%016llx source=%s kind=%s last_loss_event=%u age_ms=%llu",
        step,entity,victim_generation(slot),current,current?v->hp:0,current?v->life:0,dealer,(unsigned long long)r,
        origin_label(dealer,r),kill?damage_label(kill->kind):"unknown",current?v->last_event:0u,
        current && v->last_event ? (unsigned long long)(GetTickCount64()-v->at) : 0ULL);
}
