/* This file is included once, after the native entity and encounter helpers. */
#include "koakuma_actors.h"
static const uint64_t familiar_share_key=UINT64_C(0x6b6f616b756d6131);
#if PATCHOULI_PLAYER
static ULONGLONG familiar_next_share;
#else
static ULONGLONG familiar_next_share,familiar_invalid_since,familiar_invalid_log,familiar_guard_log;
#endif
static unsigned familiar_cast_waves,familiar_cast_stage,familiar_recoveries;
static uint32_t familiar_network,familiar_generation_counter,familiar_sequence;
static void *familiar_world;
static uint32_t familiar_retiring_entity,familiar_retiring_unit,familiar_retiring_network;
static void *familiar_retiring_world;
static uint32_t remote_familiar_sequence,remote_familiar_generation,remote_familiar_epoch;
static bool remote_familiar_received;
static uint32_t remote_pending_generation,remote_pending_epoch;
enum {FAMILIAR_PROTOCOL=4};
typedef struct {
    float heading;
    uint32_t cast_age,moving,network,stage,protocol,boss_network,sequence;
    float position[3];
    uint32_t epoch,generation;
} FamiliarSnapshot;
_Static_assert(sizeof(FamiliarSnapshot)<=HF_SHARE_VALUE_MAX,"familiar snapshot size");
static struct {
    NativeIdentity identity;
    uint32_t epoch,generation;
    void *object;
    ULONGLONG retire;
    bool host;
} familiar_dead;
static struct {
    uint32_t generation,event_entity;
    uint64_t update;
    bool cancelled;
    _Alignas(16) uint8_t context[0x8a0];
    _Alignas(16) uint8_t input[0x58];
} familiar_request;
static bool familiar_actors_ready;
static ULONGLONG familiar_actor_check;

static bool familiar_owner(void)
{
    return initialization_committed && runtime_core_ready && !encounter_over && !last_spell.start &&
        boss.entity && boss.entity!=INVALID_ENTITY && boss.phase==3 && combat_epoch &&
        api->game_state(owner)==HF_STATE_MISSION && host_simulates_boss() && matches_boss(boss.entity);
}
static bool familiar_generation_current(void)
{
    return familiar_life.generation && familiar_life.epoch==combat_epoch && familiar_life.boss_id==boss.entity &&
        familiar_life.entity && familiar_life.entity==(uint32_t)familiar_entity && !encounter_over && !combat_authority_lost;
}
static bool familiar_bound(void)
{
    NativeIdentity actual;
    return familiar_generation_current() && familiar_life.unit && familiar_life.object && familiar_world &&
        native_identity(familiar_life.entity,familiar_resource,familiar_life.network,familiar_life.unit,familiar_world,&actual) &&
        actual.network==familiar_life.network && unit_from_handle(actual.unit)==familiar_life.object &&
        unit_resource_name && unit_resource_name(actual.unit)==familiar_unit_resource;
}
static bool familiar_object_current(uint32_t unit,const void *object)
{
    return object && unit && unit==(uint32_t)familiar_unit && unit==familiar_life.unit &&
        object==familiar_life.object && familiar_life.state==COMP_LIVE && !familiar_life.death_confirmed &&
        familiar_bound();
}
static bool familiar_corpse_matches(uint32_t entity)
{
    return entity && entity==familiar_corpse && familiar_dead.epoch==combat_epoch &&
        familiar_dead.generation && (familiar_dead.host ? familiar_dead.generation==familiar_generation_counter :
        familiar_dead.generation==remote_familiar_generation && familiar_dead.epoch==remote_familiar_epoch) &&
        familiar_dead.identity.entity==entity && familiar_dead.identity.unit==familiar_corpse_unit &&
        entity!=(uint32_t)familiar_entity &&
        native_identity(entity,familiar_resource,familiar_dead.identity.network,familiar_corpse_unit,
                        familiar_dead.identity.world,NULL) && unit_from_handle(familiar_corpse_unit)==familiar_dead.object &&
        unit_resource_name && unit_resource_name(familiar_corpse_unit)==familiar_unit_resource;
}
#include "familiar_exit.h"
static void familiar_detach_pose(void)
{
    InterlockedExchange(&familiar_unit,0);
    InterlockedExchange(&familiar_cast,0);
    InterlockedExchange(&familiar_moving,0);
    reset_flight();
    familiar_actors_ready=false;familiar_actor_check=0;
}
static void familiar_clear_entrance(void)
{
    EntranceEffect old=entrances[1];entrances[1]=(EntranceEffect){0};
    for (unsigned i=0;i<2;++i) if (old.ring[i]) remove_visual_unit(old.ring[i],finale_seal_resource);
    if (old.pillar) remove_visual_unit(old.pillar,entrance_pillar_resource);
}
static void familiar_forget_instance(void)
{
    InterlockedExchange(&familiar_entity,0);
    familiar_detach_pose();
    familiar_clear_entrance();
    if (familiar_circle) remove_visual_unit(familiar_circle,back_circle_resource);
    familiar_circle=0;familiar_network=0;familiar_world=NULL;
    familiar_cast_at=familiar_next_attack=familiar_next_spell=familiar_next_share=0;
    familiar_cast_stage=familiar_cast_waves=0;
#if !PATCHOULI_PLAYER
    familiar_invalid_since=familiar_invalid_log=familiar_guard_log=0;
#endif
    familiar_death_generation=0;familiar_spawned=false;
}
static void clear_familiar(bool despawn)
{
    familiar_remove_echo();
    memset(&familiar_last_root,0,sizeof familiar_last_root);
    if (despawn && familiar_dead.host && familiar_dead.retire && host_mission() &&
        familiar_corpse_matches(familiar_corpse)) {
        const NativeIdentity dead=familiar_dead.identity;
        familiar_dead.retire=0;
        remove_native_identity(&dead);
    }
    NativeIdentity id={0};
    const bool same=familiar_life.entity && familiar_life.entity==(uint32_t)familiar_entity &&
        familiar_life.boss_id==boss.entity && familiar_world &&
        native_identity(familiar_life.entity,familiar_resource,familiar_network,familiar_life.unit,familiar_world,&id) &&
        (!familiar_life.object || unit_from_handle(id.unit)==familiar_life.object) &&
        unit_resource_name && unit_resource_name(id.unit)==familiar_unit_resource;
    if (despawn && same) {
        familiar_disable_named(id.unit);
        familiar_retiring_entity=id.entity;familiar_retiring_unit=id.unit;
        familiar_retiring_network=id.network;familiar_retiring_world=id.world;
    }
    if (familiar_request.generation) familiar_request.cancelled=true;
    familiar_life.state=COMP_ENDED;
    familiar_forget_instance();
    familiar_life=(CompanionLife){.state=COMP_ENDED};
    familiar_next_spawn=0;familiar_stage=familiar_recoveries=0;familiar_defeated=false;
    familiar_restore_health=0;familiar_sequence=remote_familiar_sequence=remote_familiar_generation=remote_familiar_epoch=0;
    remote_familiar_received=false;remote_pending_generation=remote_pending_epoch=0;
    familiar_corpse=familiar_corpse_unit=0;
    memset(&familiar_dead,0,sizeof familiar_dead);
    if (despawn && host_mission() && api->share_set) encounter_share_set(owner,familiar_share_key,NULL,0);
    if (despawn && same && native_identity(id.entity,id.resource,id.network,id.unit,id.world,NULL)) {
        release_corpse_hit_actors(id.unit);
        remove_native_identity(&id);
    }
}

/* Called by both native retirement paths. Never infer death or retirement
 * from a failed lookup. The ordinary hook witnesses a request, not its success. */
static bool familiar_guard_removal(uint32_t entity,bool budget)
{
    if (!entity || entity!=(uint32_t)familiar_entity || !familiar_generation_current() ||
        familiar_defeated || !familiar_owner() || familiar_world!=boss_world() ||
        !familiar_bound() || api->is_authority(owner,entity)!=1) return false;
    observe_familiar_health();
    int32_t hp=0,max=0;uint32_t life=0;
    const bool live=!familiar_life.death_confirmed && read_familiar_health(&hp,&max,&life) &&
        hp>0 && hp<=max && max==FAMILIAR_HEALTH && life==0;
    const ULONGLONG now=GetTickCount64();
    if (!live && !budget) {
        familiar_life.removed=true;
        familiar_life.removal_requested=now;
    }
#if !PATCHOULI_PLAYER
    if (now>=familiar_guard_log || !live) {
        familiar_guard_log=now+5000;
        PW_LOG(api, owner,"[KOAKUMA-REMOVE] source=%s gen=%u entity=%08x network=%u unit=%08x hp=%d/%d life=%u protected=%u",
            budget ? "budget":"ordinary",familiar_life.generation,entity,familiar_network,familiar_life.unit,
            hp,max,life,live);
    }
#endif
    return live;
}
static bool familiar_retired(void)
{
    const CompanionLife *f=&familiar_life;
    if (!f->removed || !f->object || !f->unit || !familiar_world || !visual_world_active(familiar_world) ||
        !familiar_generation_current() || api->is_authority(owner,f->entity)>=0 ||
        unit_from_handle(f->unit)==f->object) return false;
    /* A retained entity descriptor, network binding or unit prevents a second
     * spawn, even when its authority or position temporarily disappears. */
    const void *desc=describe_entity(f->entity);
    uint32_t entity=0;
    if (desc && (!read_value(desc,8,&entity,4) || entity==f->entity)) return false;
    if (f->network && f->network<INVALID_NETWORK && api->entity_of_network &&
        api->entity_of_network(owner,f->network)==f->entity) return false;
    return true;
}
static void familiar_missing(ULONGLONG now,bool host)
{
    if (!familiar_generation_current()) return;
#if !PATCHOULI_PLAYER
    if (!familiar_invalid_since) familiar_invalid_since=now;
#endif
    familiar_detach_pose();
#if !PATCHOULI_PLAYER
    if (now>=familiar_invalid_log) {
        familiar_invalid_log=now+5000;
        PW_LOG(api, owner,"[KOAKUMA-MISSING] gen=%u entity=%08x unit=%08x net=%u hp=%d life=%u removal=%u age_ms=%llu",
            familiar_life.generation,familiar_life.entity,familiar_life.unit,familiar_network,
            familiar_life.health,familiar_life.life,familiar_life.removed,(unsigned long long)(now-familiar_invalid_since));
    }
#endif
    if (!host || !familiar_owner() || familiar_world!=boss_world() || !familiar_retired()) {
        familiar_life.absent_since=0;
        if (familiar_life.state!=COMP_SPAWNING) familiar_life.state=COMP_MISSING;
        return;
    }
    if (!familiar_life.absent_since) {
        familiar_life.absent_since=now;familiar_life.state=COMP_REMOVED;return;
    }
    if (now-familiar_life.absent_since<1000u) return;
    if (familiar_life.state!=COMP_WAIT) {
        familiar_life.state=COMP_WAIT;
        familiar_next_spawn=now+(5000u << (familiar_recoveries<4 ? familiar_recoveries : 4));
        PW_LOG(api, owner,"[KOAKUMA-RETIRED] gen=%u retry_ms=%llu",familiar_life.generation,
                 (unsigned long long)(familiar_next_spawn-now));
        return;
    }
    if (now<familiar_next_spawn || !boss.has_target) return;
    if (!familiar_restore_health) familiar_restore_health=companion_recovery_health(&familiar_life,FAMILIAR_HEALTH);
    ++familiar_recoveries;
    PW_LOG(api, owner,"[KOAKUMA-RECOVER] gen=%u hp=%d stage=%u",familiar_life.generation,familiar_restore_health,familiar_stage);
    familiar_forget_instance();
    familiar_life=(CompanionLife){.state=COMP_WAIT};
}
static void familiar_spawn_event(const HfSpawnEvent *event)
{
    /* Only the output ID returned by this request commits a spawn. A callback
     * can run inside it, again afterwards, or on a peer without any request. */
    if (familiar_request.generation && familiar_life.state==COMP_SPAWNING &&
        familiar_life.generation==familiar_request.generation && !familiar_request.event_entity) {
        familiar_request.event_entity=event->entity;familiar_request.update=event->info.update;
    } else if (familiar_generation_current() && event->entity==familiar_life.entity &&
               !familiar_life.spawn_update && familiar_life.state==COMP_SPAWNING)
        familiar_life.spawn_update=event->info.update;
}
#include "familiar_route.h"
static void summon_familiar(ULONGLONG now)
{
    if (familiar_request.generation || familiar_entity || familiar_spawned || familiar_defeated ||
        !boss.has_target || !familiar_owner() || now<familiar_next_spawn || !familiar_resource ||
        !request_entity_spawn || !can_get_resource || !can_get_resource(UNIT_RESOURCE_TYPE,familiar_unit_resource)) return;
    if (native_retirement_live(familiar_retiring_entity,familiar_resource,familiar_retiring_network,
                               familiar_retiring_unit,familiar_retiring_world)) return;
    void *world=boss_world();
    if (!visual_world_active(world)) return;
    familiar_retiring_entity=familiar_retiring_unit=familiar_retiring_network=0;familiar_retiring_world=NULL;
    float start[3];
    if (!familiar_site(now,start) || !familiar_owner() || boss_world()!=world) return;
    if (!++familiar_generation_counter) ++familiar_generation_counter;
    const uint32_t gen=familiar_generation_counter;
    familiar_life=(CompanionLife){.state=COMP_SPAWNING,.epoch=combat_epoch,.generation=gen,.boss_id=boss.entity};
    familiar_next_spawn=now+1500;
    const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,start[0],start[1],start[2],1};
    memset(&familiar_request,0,sizeof familiar_request);familiar_request.generation=gen;
    uint8_t *spawn=familiar_request.input;spawn[0]=1;
    const uint32_t network=INVALID_NETWORK;void *context=familiar_request.context;
    memcpy(spawn+4,&network,4);memcpy(spawn+8,pose,sizeof pose);memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity=0;
    request_entity_spawn(&entity,familiar_resource,spawn);
    familiar_request.generation=0;
    /* If teardown reentered the spawn, do not leave the returned entity
     * orphaned or touch an unverified ID in the next world. */
    if (familiar_request.cancelled || familiar_life.generation!=gen ||
        familiar_life.epoch!=combat_epoch || familiar_life.boss_id!=boss.entity) {
        NativeIdentity cancelled;
        if (familiar_request.cancelled && entity && entity==familiar_request.event_entity &&
            !familiar_entity && host_mission() && native_identity(entity,familiar_resource,0,0,world,&cancelled) &&
            unit_resource_name && unit_resource_name(cancelled.unit)==familiar_unit_resource)
            remove_native_identity(&cancelled);
        return;
    }
    /* A successful request already owns an entity. Keep its ID through
     * temporary failures of the next owner or world lookup. */
    if (!entity || entity==INVALID_ENTITY) {
        familiar_life.state=COMP_WAIT;
        PW_LOG(api, owner,"[KOAKUMA-SPAWN] gen=%u request failed",gen);return;
    }
    if (familiar_request.event_entity==entity) familiar_life.spawn_update=familiar_request.update;
    familiar_life.entity=entity;familiar_world=world;
    familiar_network=0;familiar_spawned=true;
    if (!familiar_stage) familiar_stage=1;
    InterlockedExchange(&familiar_entity,(LONG)entity);
    familiar_next_attack=now+3000;familiar_next_spell=now+6000;
    PW_LOG(api, owner,"[KOAKUMA-SPAWN] gen=%u entity=%08x restore=%d stage=%u",gen,entity,familiar_restore_health,familiar_stage);
}
