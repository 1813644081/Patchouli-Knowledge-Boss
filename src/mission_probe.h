/* One-session diagnostics for the stock objective and extraction lifecycle. */
#include "hellforge_rpcs.h"

enum { MISSION_PROBE_ENTITY_LIMIT = 40 };
static HfFn_ObjectiveSpawnSetup probe_objective_original;
static HfFn_MissionResultReport probe_result_original;
static HfFn_SendMissionEndTelemetry probe_outcome_original;
static unsigned probe_mission;
static ULONGLONG probe_next_poll, probe_last_kill_at;
static uint32_t probe_objective_count=UINT32_MAX;
static uint32_t probe_kill_count;
static struct {
    uint32_t entity, stage;
    HfRef resource;
    bool extraction;
} probe_entities[MISSION_PROBE_ENTITY_LIMIT];

static const char *probe_state_name(uint32_t state)
{
    static const char *const names[]={"none","splash","title","ship","mission","prepare-ship","prepare-mission"};
    return state<sizeof names/sizeof names[0] ? names[state] : "unknown";
}

static void probe_track(uint32_t entity,HfRef resource,bool extraction)
{
    if (!entity || entity==INVALID_ENTITY) return;
    for (unsigned i=0;i<MISSION_PROBE_ENTITY_LIMIT;++i) {
        if (probe_entities[i].entity==entity) return;
        if (probe_entities[i].entity) continue;
        probe_entities[i].entity=entity;
        probe_entities[i].stage=UINT32_MAX;
        probe_entities[i].resource=resource;
        probe_entities[i].extraction=extraction;
        api->log(owner,"[MISSION-PROBE %s] entity=%08x resource=%016llx registered",
                 extraction ? "EXTRACT" : "WIN",entity,(unsigned long long)resource);
        return;
    }
}

static HfRef probe_entity_resource(uint32_t entity)
{
    const void *info=describe_entity ? describe_entity(entity) : NULL;
    HfRef resource=0;
    uint32_t stored;
    if (!read_value(info,8,&stored,sizeof stored) || stored!=entity) return 0;
    read_value(info,0,&resource,sizeof resource);
    return resource;
}

static void probe_objective(uint64_t arg,uint8_t *event,void *r8,void *r9,void *s5,void *s6)
{
    probe_objective_original(arg,event,r8,r9,s5,s6);
    uint32_t entity;
    if (read_value(event,8,&entity,sizeof entity)) probe_track(entity,probe_entity_resource(entity),false);
}

static void probe_reset(void)
{
    memset(probe_entities,0,sizeof probe_entities);
    probe_objective_count=UINT32_MAX;
    probe_next_poll=probe_last_kill_at=0;
    probe_kill_count=0;
}

static void probe_state(HfMod *mod,const HfStateEvent *event,void *user)
{
    (void)user;
    if (event->to==HF_STATE_PREPARE_MISSION) {
        probe_reset();
        ++probe_mission;
    }
    api->log(mod,"[MISSION-PROBE %s] run=%u state=%s -> %s",
             event->from==HF_STATE_MISSION ? "EXTRACT" : "MAP",probe_mission,
             probe_state_name(event->from),probe_state_name(event->to));
}

static void probe_spawn(const HfSpawnEvent *event)
{
    if (event->resource==assassination_objective_resource) {
        probe_track(event->entity,event->resource,false);
        return;
    }
    switch (event->resource) {
    case HF_ENTITY_ELIMINATE_BILE_TITAN: case HF_ENTITY_ELIMINATE_BROOD_COMMANDER:
    case HF_ENTITY_ELIMINATE_CHARGER: case HF_ENTITY_ELIMINATE_DEVASTATOR:
    case HF_ENTITY_ELIMINATE_FACTORY_STRIDER: case HF_ENTITY_ELIMINATE_HULK:
        probe_track(event->entity,event->resource,false);
        break;
    case HF_ENTITY_PELICAN_GUNSHIP:
        probe_track(event->entity,event->resource,true);
        break;
    default: break;
    }
}

static void probe_poll(ULONGLONG now,bool forced)
{
    if (!forced && now<probe_next_poll) return;
    probe_next_poll=now+125u;
    const HfObjectiveManager *objectives=hf_global_ObjectiveManager(owner);
    uint32_t count;
    if (read_value(objectives,offsetof(HfObjectiveManager,instance_count),&count,sizeof count) && count!=probe_objective_count) {
        probe_objective_count=count;
        api->log(owner,"[MISSION-PROBE WIN] objective instances=%u run=%u",count,probe_mission);
    }
    const HfBehaviourManager *behaviour=hf_global_BehaviourManager(owner);
    const void *handles,*records;
    if (!read_value(behaviour,offsetof(HfBehaviourManager,handles),&handles,sizeof handles) ||
        !read_value(behaviour,offsetof(HfBehaviourManager,records),&records,sizeof records)) return;
    for (unsigned i=0;i<MISSION_PROBE_ENTITY_LIMIT;++i) {
        const uint32_t entity=probe_entities[i].entity;
        uint32_t index,stored,stage;
        const void *descriptor;
        if (!entity || !native_index((const uint8_t *)behaviour+0x40,entity,&index) ||
            !read_value(handles,index*sizeof descriptor,&descriptor,sizeof descriptor) ||
            !read_value(descriptor,8,&stored,sizeof stored) || stored!=entity ||
            !read_value(records,index*0x1F8u+8u,&stage,sizeof stage) || stage==probe_entities[i].stage) continue;
        probe_entities[i].stage=stage;
        const ULONGLONG after_kill=probe_last_kill_at ? now-probe_last_kill_at : 0;
        api->log(owner,"[MISSION-PROBE %s] entity=%08x behavior-stage=%u kill-seq=%u since-kill-ms=%llu",
                 probe_entities[i].extraction ? "EXTRACT" : "WIN",entity,stage,probe_kill_count,
                 (unsigned long long)after_kill);
    }
}

static void probe_kill(const HfKillEvent *event)
{
    if (!api->game_state || api->game_state(owner)!=HF_STATE_MISSION) return;
    probe_last_kill_at=GetTickCount64();
    ++probe_kill_count;
    api->log(owner,"[MISSION-PROBE WIN] kill=%u entity=%08x resource=%016llx dealer=%08x kind=%u element=%u",
             probe_kill_count,event->victim,(unsigned long long)probe_entity_resource(event->victim),
             event->dealer,event->kind,event->element);
}

static void probe_result(void *ctx,void *result)
{
    api->log(owner,"[MISSION-PROBE EXTRACT] native mission result report entered run=%u",probe_mission);
    probe_result_original(ctx,result);
    api->log(owner,"[MISSION-PROBE EXTRACT] native mission result report returned run=%u",probe_mission);
}

static void probe_outcome(uint64_t unused,const uint8_t *outcome,uint8_t r8,uint8_t r9)
{
    char name[49]="unavailable";
    for (unsigned i=0;outcome && i+1<sizeof name;++i) {
        uint8_t ch;
        if (!read_value(outcome,i,&ch,sizeof ch)) break;
        name[i]=(char)(ch==0 || (ch>=32 && ch<=126) ? ch : '?');
        name[i+1]=0;
        if (!ch) break;
    }
    api->log(owner,"[MISSION-PROBE EXTRACT] native outcome=%s arg2=%u arg3=%u run=%u",name,r8,r9,probe_mission);
    probe_outcome_original(unused,outcome,r8,r9);
}

static int probe_rpc(HfMod *mod,const HfRpcEvent *event,void *user)
{
    const char *name=user;
    api->log(mod,"[MISSION-PROBE %s] received %s args=%u",
             event->rpc==HF_RPC_INCREMENT_OBJECTIVE_COUNTER ? "WIN" : "EXTRACT",name,event->count);
    if (event->rpc==HF_RPC_INCREMENT_OBJECTIVE_COUNTER) {
        HfRpc_increment_objective_counter progress;
        if (!hf_rpc_increment_objective_counter_read(event,&progress))
            api->log(mod,"[MISSION-PROBE WIN] objective network=%d delta=%.3f counter=%d",
                     progress.entity,progress.float_value,progress.unsigned_value);
    }
    if (event->rpc==HF_RPC_MISSION_OVER_RESULT) {
        HfRpc_mission_over_result result;
        if (!hf_rpc_mission_over_result_read(event,&result))
            api->log(mod,"[MISSION-PROBE EXTRACT] mission result code=%d",result.arg0);
    }
    return HF_RPC_KEEP;
}

static void install_mission_probe(HfMod *mod)
{
    const bool objective=reviewed_hook(0x5DEF00u,"48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57",(void *)probe_objective,(void **)&probe_objective_original);
    const bool result=reviewed_hook(0x1380840u,"48 89 5C 24 18 48 89 7C 24 20 55 48 8D AC 24 90 EA FF FF B8 70 16 00 00",(void *)probe_result,(void **)&probe_result_original);
    const bool outcome=HF_HOOK(mod,SendMissionEndTelemetry,probe_outcome,&probe_outcome_original)==0;
    api->log(mod,"[MISSION-PROBE READY] objective=%u result=%u outcome=%u",objective,result,outcome);
}

static void subscribe_mission_probe(HfMod *mod)
{
    if (hf_on_state(mod,probe_state,NULL,0)) api->log(mod,"[MISSION-PROBE] game-state listener unavailable");
    if (!api->rpc_listen) return;
    static const struct { uint32_t id; const char *name; } events[]={
        {HF_RPC_INCREMENT_OBJECTIVE_COUNTER,"objective-counter"}, {HF_RPC_SPAWN_EXTRACTION_BEACON_SFX,"beacon"},
        {HF_RPC_EXTRACTION_ZONE_DISCOVERED,"extraction-zone"}, {HF_RPC_SHUTTLE_EXTRACTION,"shuttle"},
        {HF_RPC_EXTRACT,"extract"}, {HF_RPC_LOAD_AND_PLAY_EXTRACTION_CUTSCENE,"extraction-cutscene"},
        {HF_RPC_MISSION_OVER_RESULT,"mission-over"}, {HF_RPC_MISSION_PROGRESSION_RESULT_RECEIVED,"progression-result"},
        {HF_RPC_MISSION_ACTIVITY_RESULT,"activity-result"}, {HF_RPC_MISSION_END_INFO_RESULT,"mission-end-info"},
    };
    for (unsigned i=0;i<sizeof events/sizeof events[0];++i)
        if (api->rpc_listen(mod,events[i].id,probe_rpc,(void *)events[i].name,0))
            api->log(mod,"[MISSION-PROBE] RPC listener unavailable: %s",events[i].name);
}
