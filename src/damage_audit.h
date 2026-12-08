/* Optional diagnostic observation only. Never drops, sends or replays native
 * damage RPCs, and never removes host authority checks to mask a missing path. */
#include "hellforge_rpcs.h"
static unsigned damage_audit_rpc_count,damage_audit_apply_count;
static bool audit_combat_target(uint32_t entity,HfRef *resource,uint32_t *network)
{
    uint32_t stored=0;const void *descriptor=describe_entity && entity ? describe_entity(entity) : NULL;
    if (!read_value(descriptor,8,&stored,4) || stored!=entity || !read_value(descriptor,0,resource,8) || !*resource ||
        !read_value(descriptor,16,network,4)) return false;
    return *resource==boss_resource || *resource==familiar_resource || *resource==small_stone_resource ||
        *resource==native_prop_resources[0] || *resource==native_prop_resources[1] || *resource==phase_shield_resource;
}
static bool audit_rpc_integer(const HfRpcEvent *event,unsigned index,int32_t *out)
{
    HfRpcArg argument;
    return event && event->count<=64 && index<event->count &&
        read_value(event->args,index*sizeof argument,&argument,sizeof argument) && argument.kind==HF_RPC_KIND_INT &&
        argument.size==4 && !api->read((uintptr_t)argument.value,out,4);
}
static int audit_native_damage_rpc(HfMod *mod,const HfRpcEvent *event,void *user)
{
    (void)user;
    if (!PATCHOULI_DIAGNOSTICS || !initialization_committed || !event || !api->entity_of_network ||
        api->game_state(owner)!=HF_STATE_MISSION) return HF_RPC_KEEP;
    const bool damage=event->rpc==HF_RPC_SYNCED_HEALTH_DAMAGE_REQUEST;
    const bool health=event->rpc==HF_RPC_SYNCED_HEALTH_REQUEST;
    const bool zones=event->rpc==HF_RPC_DAMAGE_ZONES_STATE_CHANGED;
    const bool ability=event->rpc==HF_RPC_SYNCED_ABILITY_HIT;
    if (!damage && !health && !zones && !ability) return HF_RPC_KEEP;
    int32_t target_network=0,raw[3]={0};
    if (!audit_rpc_integer(event,0,&target_network) || target_network<=0 || target_network>=INVALID_NETWORK) return HF_RPC_KEEP;
    if ((damage && event->count!=4) || ((health || ability) && event->count!=2)) return HF_RPC_KEEP;
    const uint32_t entity=api->entity_of_network(owner,(uint32_t)target_network);
    HfRef resource=0;uint32_t network=0;
    if (!audit_combat_target(entity,&resource,&network) || network!=(uint32_t)target_network) return HF_RPC_KEEP;
    for (unsigned i=0;i<3 && i+1<event->count;++i) audit_rpc_integer(event,i+1,&raw[i]);
    if (damage_audit_rpc_count++<256) api->log(mod,
        "[DAMAGE-RPC] rx tick=%llu peer=%llu rpc=%08x network=%u entity=%08x resource=%016llx argc=%u raw_i1=%d raw_i2=%d raw_i3=%d authority=%d",
        GetTickCount64(),(unsigned long long)event->sender,event->rpc,network,entity,(unsigned long long)resource,event->count,
        raw[0],raw[1],raw[2],api->is_authority(owner,entity));
    return HF_RPC_KEEP;
}
typedef struct {bool active,have_before;uint32_t entity,network,unit,kind,dealer,attacker;HfRef resource;int32_t amount,before;ULONGLONG at;const char *decision;} DamageAudit;
static DamageAudit audit_damage_begin(uint32_t target,uint32_t kind,uint32_t dealer,uint32_t attacker,int32_t amount)
{
    DamageAudit result={0};
    if (!PATCHOULI_DIAGNOSTICS || !initialization_committed || damage_audit_apply_count>=256 ||
        !audit_combat_target(target,&result.resource,&result.network)) return result;
    result.active=true;result.entity=target;result.unit=entity_unit(target);result.kind=kind;result.dealer=dealer;result.attacker=attacker;result.amount=amount;
    result.at=GetTickCount64();result.decision="native";uint32_t life;
    result.have_before=native_prop_health(target,&result.before,&life);return result;
}
static void audit_damage_end(DamageAudit *trace)
{
    if (!trace->active) return;
    int32_t after=0;uint32_t life=0,network=0;HfRef resource=0;
    const bool same=audit_combat_target(trace->entity,&resource,&network) && resource==trace->resource && network==trace->network &&
        (!trace->unit || entity_unit(trace->entity)==trace->unit);
    const bool have_after=same && native_prop_health(trace->entity,&after,&life);
    ++damage_audit_apply_count;
    api->log(owner,"[DAMAGE-APPLY] tick=%llu network=%u entity=%08x resource=%016llx kind=%u dealer=%u attacker=%u amount=%d before=%d after=%d have_before=%u have_after=%u life=%u decision=%s authority=%d",
        trace->at,trace->network,trace->entity,(unsigned long long)trace->resource,trace->kind,trace->dealer,trace->attacker,
        trace->amount,trace->before,after,trace->have_before,have_after,life,trace->decision,api->is_authority(owner,trace->entity));
}
static void register_damage_audit(HfMod *mod)
{
    if (!PATCHOULI_DIAGNOSTICS || !api->rpc_listen) return;
    const uint32_t events[]={HF_RPC_SYNCED_HEALTH_DAMAGE_REQUEST,HF_RPC_SYNCED_HEALTH_REQUEST,
        HF_RPC_DAMAGE_ZONES_STATE_CHANGED,HF_RPC_SYNCED_ABILITY_HIT};
    for (unsigned i=0;i<sizeof events/sizeof events[0];++i)
        if (api->rpc_listen(mod,events[i],audit_native_damage_rpc,NULL,0)) api->log(mod,"[DAMAGE-RPC] listener unavailable %08x",events[i]);
}
