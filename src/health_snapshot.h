/* The last trusted HP belongs to a specific entity, encounter and slot
 * generation. A prop can disappear between ApplyDamage and the next tick.
 * Keep its health cap and lethal-hit result even without damage tracing. */
enum { OBS_BOSS=0, OBS_FAMILIAR=1, OBS_PROP=2, OBS_COUNT=OBS_PROP+NATIVE_PROP_COUNT };
typedef struct {
#if PATCHOULI_PLAYER
    uint32_t epoch,entity,generation;
#else
    uint32_t epoch,entity,generation,last_event,last_node;
#endif
    int32_t hp;
    uint32_t life;
#if !PATCHOULI_PLAYER
    ULONGLONG at;
#endif
    bool sampled;
} ObservedHealth;
static ObservedHealth observed_hp[OBS_COUNT];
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
static void watch_health(unsigned slot,uint32_t entity,int32_t hp,uint32_t life,uint32_t event,uint32_t node)
{
    if (slot>=OBS_COUNT || !entity || life>16 || (!event && applying_entity==entity)) return;
    ObservedHealth *v=&observed_hp[slot];
    const uint32_t gen=victim_generation(slot);
    if (v->epoch!=combat_epoch || v->generation!=gen || v->entity!=entity)
        *v=(ObservedHealth){.epoch=combat_epoch,.generation=gen,.entity=entity};
#if !PATCHOULI_PLAYER
    if (v->sampled && !event && (v->hp!=hp || v->life!=life)) {
        PW_LOG(api, owner,"[HP-CHANGE] epoch=%u gen=%u entity=%08x hp=%d->%d life=%u->%u source=unmatched",
                 combat_epoch,gen,entity,v->hp,hp,v->life,life);
        v->last_event=v->last_node=0;
    }
    if (event && v->sampled && (hp<v->hp || life>v->life)) {
        v->last_event=event;v->last_node=node;v->at=GetTickCount64();
    }
#endif
    v->hp=hp;v->life=life;v->sampled=true;
}

#if PATCHOULI_PLAYER
typedef struct {
    unsigned slot;
    uint32_t entity,epoch,generation;
} PropDamageKey;

static PropDamageKey begin_prop_damage(uint32_t entity,int32_t amount)
{
    if (!amount || !combat_epoch || entity==boss.entity || entity==(uint32_t)familiar_entity)
        return (PropDamageKey){0};
    const unsigned slot=victim_slot(entity);
    if (slot<OBS_PROP || slot>=OBS_COUNT) return (PropDamageKey){0};
    const HfRef resource=victim_resource(slot);
    if (!resource || resolved_resource(entity)!=resource) return (PropDamageKey){0};
    const PropDamageKey key={slot,entity,combat_epoch,victim_generation(slot)};
    int32_t hp;uint32_t life;
    if (native_prop_health(entity,&hp,&life)) watch_health(slot,entity,hp,life,0,0);
    return key;
}

static void end_prop_damage(PropDamageKey key)
{
    if (!key.epoch || key.epoch!=combat_epoch || victim_slot(key.entity)!=key.slot ||
        victim_generation(key.slot)!=key.generation) return;
    const HfRef resource=victim_resource(key.slot);
    int32_t hp;uint32_t life;
    if (resource && resolved_resource(key.entity)==resource && native_prop_health(key.entity,&hp,&life))
        watch_health(key.slot,key.entity,hp,life,1,0);
}
#endif
