/* Native constructs. A failed lookup is neither a kill nor permission to
 * replace an entity. Keep the generation until every old binding is gone. */
static bool prop_network_valid(uint32_t network) {return network && network<INVALID_NETWORK;}
static int32_t prop_limit(unsigned kind) {return kind==PROP_TOWER ? 3000 : 250;}
static bool prop_can_emit(const NativeProp *p)
{
    return p->entity && p->epoch==combat_epoch && p->state==PROP_BOUND && p->pose_ready &&
        !p->killed && !p->remote_hold && p->initialized && p->health_initialized && p->health>0;
}
static bool prop_owner(const NativeProp *p)
{
    return !p->remote && p->generation && p->epoch && p->epoch==combat_epoch &&
        !encounter_over && !last_spell.start && !last_spell.finishing && !combat_authority_lost &&
        boss.entity!=INVALID_ENTITY && api->game_state && api->game_state(owner)==HF_STATE_MISSION &&
        host_simulates_boss() && p->world && p->world==boss_world() && visual_world_active(p->world);
}
static bool prop_matches(const NativeProp *p,NativeIdentity *identity)
{
    return p->kind<=PROP_BOOK && p->entity && (!p->epoch || p->epoch==combat_epoch) &&
        native_identity((uint32_t)p->entity,native_prop_resources[p->kind],p->network,p->unit,p->world,identity) &&
        (!p->object || (p->unit && unit_from_handle(p->unit)==p->object));
}
static bool prop_resolve(NativeProp *p,NativeIdentity *id)
{
    if (prop_matches(p,id)) return true;
    /* Streaming can replace a unit on the same entity. Rebind only when the
     * last handle is gone and both network lookups agree on the old ID. */
    if (!p->unit || !p->object || p->killed || p->removal_seen || !prop_network_valid(p->network) ||
        !unit_from_handle || unit_from_handle(p->unit) || !api->entity_of_network ||
        api->entity_of_network(owner,p->network)!=(uint32_t)p->entity ||
        p->kind>PROP_BOOK || !native_identity((uint32_t)p->entity,native_prop_resources[p->kind],
            p->network,0,p->world,id) || id->unit==p->unit) return false;
    p->initialized=false;p->pose_ready=false;
    return true;
}
static bool prop_same(const NativeProp *p,uint32_t entity,uint32_t generation)
{
    return (uint32_t)p->entity==entity && p->generation==generation && !p->retiring &&
        (!p->epoch || p->epoch==combat_epoch);
}
#include "tower_gravity.h"
static void detach_prop_graphic(unsigned slot)
{
    NativeProp *p=&native_props[slot];
    uint32_t visual=p->visual,anchor=p->anchor;
    p->anchor=p->visual=0;p->linked=p->pose_ready=false;
    if (slot<3) {arcane_towers[slot].visual=0;arcane_towers[slot].health=0;}
    else {drones[slot-3]=0;drone_health[slot-3]=0;drone_alive[slot-3]=false;}
    remove_visual_unit(visual,p->kind==PROP_TOWER ? small_stone_visuals[METAL] : grimoire_resource);
    remove_visual_unit(anchor,seal_resource);
}
static void retire_native_prop(unsigned slot,bool despawn)
{
    if (slot>=NATIVE_PROP_COUNT) return;
    NativeProp *p=&native_props[slot];
    if (prop_requests[slot].busy) prop_requests[slot].cancelled=true;
    if (p->retiring) return;
    p->retiring=true;
    if (slot<TOWER_COUNT) reset_tower_drop(slot);
    NativeIdentity id={0};
    const bool same=despawn && !p->remote && p->kind<=PROP_BOOK &&
        native_identity((uint32_t)p->entity,native_prop_resources[p->kind],p->network,p->unit,p->world,&id) &&
        (!p->object || unit_from_handle(id.unit)==p->object);
    const uint32_t entity=(uint32_t)InterlockedExchange(&p->entity,0);
    if (same) {
        p->retiring_entity=id.entity;p->retiring_unit=id.unit;
        p->retiring_network=id.network;p->retiring_world=id.world;
    }
    if (entity && p->generation && p->epoch && !p->remote && host_mission()) publish_prop(slot,GetTickCount64(),true);
    p->state=PROP_ENDED;
    detach_prop_graphic(slot);
    clear_construct_metadata(entity);
    if (same) remove_native_identity(&id);
    /* Reserve the old identity until the deferred native removal completes. */
    *p=(NativeProp){.kind=p->kind,.state=PROP_ENDED,.retiring_entity=p->retiring_entity,
        .retiring_unit=p->retiring_unit,.retiring_network=p->retiring_network,.retiring_world=p->retiring_world};
}
static void prop_retry(NativeProp *p,ULONGLONG now)
{
    if (p->failures<4) ++p->failures;
    p->retry_at=now+(p->failures==1 ? 1500 : p->failures==2 ? 3000 : 5000);
}
static void spawn_native_prop(unsigned slot,unsigned kind,const float point[3],ULONGLONG now)
{
    if (slot>=NATIVE_PROP_COUNT || kind>PROP_BOOK || (slot<3)!=(kind==PROP_TOWER) ||
        !encounter_point_valid(point) || !combat_epoch || encounter_over || last_spell.start) return;
    NativeProp *p=&native_props[slot];
    PropRequest *request=&prop_requests[slot];
    if (request->busy || p->retiring || p->entity || p->retry_at>now || !native_prop_retired(p) ||
        !host_simulates_boss() || !request_entity_spawn || !native_prop_resources[kind]) return;
    void *world=boss_world();
    if (!visual_world_active(world)) return;
    const uint32_t epoch=combat_epoch;
    if (!++request->serial) ++request->serial;
    const uint32_t generation=request->serial;
    request->busy=true;request->cancelled=false;
    *p=(NativeProp){.kind=kind,.world=world,.generation=generation,.epoch=epoch,.deadline=now+6000u,
        .restore_health=p->restore_health,.failures=p->failures};
    memcpy(p->goal,point,sizeof p->goal);
    memset(request->context,0,sizeof request->context);
    void *context=request->context;
    const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,point[0],point[1],point[2],1};
    uint8_t *spawn=request->input;
    memset(spawn,0,sizeof request->input);spawn[0]=1;
    const uint32_t no_network=INVALID_NETWORK;
    memcpy(spawn+4,&no_network,4);memcpy(spawn+8,pose,sizeof pose);memcpy(spawn+0x48,&context,sizeof context);
    uint32_t entity=0;
    request_entity_spawn(&entity,native_prop_resources[kind],spawn);
    const bool valid=entity && entity!=INVALID_ENTITY;
    if (request->cancelled || p->generation!=generation || epoch!=combat_epoch || !prop_owner(p)) {
        NativeIdentity old;
        if (valid && native_identity(entity,native_prop_resources[kind],0,0,world,&old)) {
            p->kind=kind;p->retiring_entity=entity;p->retiring_unit=old.unit;
            p->retiring_network=old.network;p->retiring_world=old.world;
            clear_construct_metadata(entity);
            remove_native_identity(&old);
        }
        request->busy=false;
        return;
    }
    request->busy=false;
    if (!valid) {
        p->deadline=0;prop_retry(p,now);
        PW_LOG(api, owner,"[PROP-REQUEST] slot=%u gen=%u failed retry_ms=%llu",slot,generation,p->retry_at-now);
        return;
    }
    InterlockedExchange(&p->entity,(LONG)entity);
    construct_observed(slot);
    PW_LOG(api, owner,"[PROP-REQUEST] slot=%u epoch=%u gen=%u entity=%08x hp_cap=%d",
        slot,epoch,generation,entity,p->restore_health);
}

/* Only a tracked, living, same-world object in an active host encounter may
 * veto a generic cleanup. An ordinary removal request is not a death event. */
static bool guard_prop_removal(uint32_t entity,bool budget)
{
    if (!entity || entity==INVALID_ENTITY || !initialization_committed || !runtime_core_ready) return false;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {
        NativeProp *p=&native_props[i];
        if ((uint32_t)p->entity!=entity) continue;
        if (!prop_owner(p) || !prop_matches(p,NULL) || api->is_authority(owner,entity)!=1) return false;
        int32_t hp=0;uint32_t life=UINT32_MAX;
        const bool sampled=native_prop_health(entity,&hp,&life);
        const bool live=sampled && !p->killed && life==0 && hp>0 && hp<=prop_limit(p->kind);
        if (sampled && p->health_initialized && life<=16) {
            watch_health(OBS_PROP+i,entity,hp,life,0,0);
            if (live) {p->health=hp;p->seen_alive=true;}
            if (p->seen_alive && (hp<=0 || life>=2)) p->killed=true;
        }
        if (!live && !budget) p->removal_seen=true;
#if !PATCHOULI_PLAYER
        const ULONGLONG now=GetTickCount64();
        if (now>=p->next_guard_log || !live) {
            p->next_guard_log=now+5000;
            PW_LOG(api, owner,"[PROP-REMOVE] source=%s slot=%u gen=%u entity=%08x net=%u unit=%08x sampled=%u hp=%d life=%u protected=%u",
                budget?"budget":"ordinary",i,p->generation,entity,p->network,p->unit,sampled,hp,life,live);
        }
#endif
        return live;
    }
    return false;
}
static void observe_prop_kill(unsigned slot,const HfKillEvent *event)
{
    NativeProp *p=&native_props[slot];
    int32_t hp=0;uint32_t life=0;
    if (!prop_owner(p) || p->killed || !p->seen_alive || !prop_matches(p,NULL) ||
        (event->info.update && p->spawn_update && event->info.update<p->spawn_update) ||
        api->is_authority(owner,event->victim)!=1 ||
        !native_prop_health(event->victim,&hp,&life) || life>16 || (hp>0 && life<2)) return;
    watch_health(OBS_PROP+slot,event->victim,hp,life,0,0);
#if !PATCHOULI_PLAYER
    death_evidence(event->victim,event,"notification");
#endif
    p->killed=true;p->pose_ready=false;
}
static void prop_defeated(unsigned slot,ULONGLONG now)
{
    NativeProp *p=&native_props[slot];
    const uint32_t entity=(uint32_t)p->entity,epoch=p->epoch;
#if !PATCHOULI_PLAYER
    const uint32_t generation=p->generation;
#endif
    const unsigned kind=p->kind;
    float point[3];memcpy(point,p->goal,sizeof point);
    if (prop_matches(p,NULL)) entity_position(entity,point);
    p->killed=true;p->pose_ready=false;
#if !PATCHOULI_PLAYER
    death_evidence(entity,NULL,"prop-confirmed");
#endif
    const unsigned cooldown=kind==PROP_TOWER ? tower_respawn_ms : 15000u;
    PW_DEV(PW_LOG(api, owner,"[PROP-DEFEATED] slot=%u gen=%u entity=%08x cooldown_ms=%u",slot,generation,entity,cooldown));
    retire_native_prop(slot,true);
    if (epoch!=combat_epoch || encounter_over || last_spell.start || p->entity) return;
    if (slot<3) arcane_towers[slot].respawn_at=now+cooldown;
    else drone_respawn[slot-3]=now+cooldown;
    if (encounter_point_valid(point)) emit_element_burst(point,kind==PROP_TOWER ? METAL : (slot-3)%ELEMENT_COUNT,now);
}
static bool prop_absent(const NativeProp *p)
{
    const uint32_t entity=(uint32_t)p->entity;
    if (!prop_owner(p) || !describe_entity || !api->is_authority ||
        api->is_authority(owner,entity)>=0) return false;
    const void *desc=describe_entity(entity);uint32_t stored=0;
    if (desc && (!read_value(desc,8,&stored,4) || stored==entity)) return false;
    if (p->unit && (!unit_from_handle || unit_from_handle(p->unit))) return false;
    if (prop_network_valid(p->network)) {
        if (!api->entity_of_network) return false;
        const uint32_t local=api->entity_of_network(owner,p->network);
        if (local && local!=INVALID_ENTITY) return false;
    }
    return true;
}
static void prop_missing(unsigned slot,ULONGLONG now,const char *why)
{
    NativeProp *p=&native_props[slot];
    const uint32_t entity=(uint32_t)p->entity,generation=p->generation,epoch=p->epoch;
    const bool entering=p->state!=PROP_LOST;
    if (entering) {
        if (p->state==PROP_BOUND) p->deadline=now+6000;
        p->state=PROP_LOST;PW_DEV(p->next_notice=0);
    }
    p->pose_ready=false;
    if (!prop_absent(p)) p->absent_since=0;
    else if (!p->absent_since) p->absent_since=now;
#if !PATCHOULI_PLAYER
    if (now>=p->next_notice) {
        p->next_notice=now+5000;
        PW_LOG(api, owner,"[PROP-MISSING] slot=%u gen=%u entity=%08x net=%u unit=%08x reason=%s hp=%d seen=%u removal=%u absent_ms=%llu",
            slot,generation,entity,p->network,p->unit,why,p->health,p->seen_alive,p->removal_seen,
            p->absent_since ? now-p->absent_since : 0ULL);
    }
#endif
    if (now<p->deadline) return;
    if (p->visual || p->anchor) detach_prop_graphic(slot);
    if (!prop_same(p,entity,generation) || !p->absent_since || now-p->absent_since<2000 ||
        !prop_absent(p)) return;
    int32_t hp=p->seen_alive ? p->health : p->restore_health;
    /* Damage can be delivered after the last tick and immediately before
     * removal. Consume the matching post-hit sample, never a prior generation. */
    const ObservedHealth *obs=&observed_hp[OBS_PROP+slot];
    if (p->seen_alive && obs->sampled && obs->epoch==epoch && obs->generation==generation && obs->entity==entity) {
        if (obs->hp<=0 || obs->life>=2) {prop_defeated(slot,now);return;}
        if (hp>obs->hp) hp=obs->hp;
    }
    const unsigned failures=p->failures;
    retire_native_prop(slot,false);
    if (epoch!=combat_epoch || encounter_over || last_spell.start || p->entity) return;
    p->restore_health=hp>0 ? hp : 0;p->failures=failures;
    prop_retry(p,now);
    PW_LOG(api, owner,"[PROP-RECOVER] slot=%u old_gen=%u old_entity=%08x hp_cap=%d retry_ms=%llu",
        slot,generation,entity,p->restore_health,p->retry_at-now);
}

static void tick_native_props(ULONGLONG now)
{
#if !PATCHOULI_PLAYER
    static ULONGLONG next_prop_log;
    const bool log_props=PATCHOULI_DIAGNOSTICS && now>=next_prop_log;
    if (log_props) next_prop_log=now+1000u;
#endif
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {
        NativeProp *p=&native_props[i];
        const uint32_t entity=(uint32_t)p->entity,generation=p->generation;
        p->pose_ready=false;
        if (!entity || p->retiring || !prop_same(p,entity,generation)) continue;
        if (p->killed && prop_owner(p)) {prop_defeated(i,now);continue;}
        if (p->remote && (p->remote_hold || now>p->last_packet+1500)) {prop_missing(i,now,"host");continue;}
        NativeIdentity id;
        if (!prop_resolve(p,&id)) {prop_missing(i,now,"identity");continue;}
        if (!p->remote && p->epoch && api->is_authority(owner,entity)!=1) {prop_missing(i,now,"authority");continue;}
        p->world=id.world;p->unit=id.unit;p->object=unit_from_handle(id.unit);
        if (prop_network_valid(id.network)) p->network=id.network;
        if (!p->remote && p->epoch && !p->spawn_update && p->state==PROP_PENDING) construct_observed(i);
        const bool was_lost=p->state==PROP_LOST;
        const int32_t maximum=prop_limit(p->kind);
        if (!p->health_initialized && !p->remote && prop_owner(p)) {
            const bool ok=initialize_prop_health(p,maximum);
            if (!prop_same(p,entity,generation)) continue;
            p->health_initialized=ok;
        }
        if (!prop_same(p,entity,generation) || !prop_matches(p,NULL)) continue;
        int32_t hp=0;uint32_t life=UINT32_MAX;
        const bool sampled=native_prop_health(entity,&hp,&life) && life<=16;
        if (p->remote && sampled && hp>0 && hp<=maximum && life<2) p->health_initialized=true;
        if (sampled && p->health_initialized) {
            watch_health(OBS_PROP+i,entity,hp,life,0,0);
            if (p->seen_alive && (life>=2 || hp<=0)) {
                if (prop_owner(p)) prop_defeated(i,now);
                else prop_missing(i,now,"life");
                continue;
            }
            if (hp>0 && hp<=maximum && life<2) {p->health=hp;p->seen_alive=true;p->restore_health=0;}
        }
        /* An unresolved Health or actor never authorizes shots. Keep holding
         * the original native root even during late initialization. */
        if (!p->initialized) {
            if (set_visibility) set_visibility(id.unit,0,1);
            if (!prop_same(p,entity,generation) || !prop_matches(p,NULL)) continue;
            const uint32_t actor=enable_native_prop_actor(id.unit,p->kind);
            if (!prop_same(p,entity,generation) || !prop_matches(p,NULL)) continue;
            p->initialized=actor!=UINT32_MAX;
        }
        const bool ready=p->health_initialized && sampled && p->seen_alive && hp>0 && hp<=maximum && life<2 && p->initialized;
        if (ready) {
            if (p->state!=PROP_BOUND) {
                p->bound_at=now;
                PW_LOG(api, owner,"[PROP-BIND] slot=%u gen=%u entity=%08x net=%u unit=%08x hp=%d resumed=%u remote=%u",
                    i,generation,entity,p->network,p->unit,hp,was_lost,p->remote);
            }
            p->state=PROP_BOUND;p->absent_since=0;p->deadline=0;p->removal_seen=false;
            if (now-p->bound_at>=30000) p->failures=0;
        } else if (p->epoch && !p->remote && (p->state!=PROP_PENDING || now>=p->deadline)) {
            prop_missing(i,now,p->initialized ? "health" : "actor");
        } else if (p->remote && !ready && p->state==PROP_LOST) p->state=PROP_PENDING;
        if (!prop_same(p,entity,generation)) continue;
        if (ready && i<TOWER_COUNT && !p->remote) {
            tick_tower_drop(i,now);
            if (!prop_same(p,entity,generation)) continue;
        }
        native_prop_pose(id.unit,id.world,p->object);
        if (!prop_same(p,entity,generation)) continue;
        /* Do not expose a tower, including on a client, until its local
         * receiver exists. Retry on the same life without refilling HP. */
        if (p->kind==PROP_TOWER && !p->initialized) {
            if (p->visual) detach_prop_graphic(i);
            continue;
        }
        float point[3];
        if (!p->pose_ready || !entity_position(entity,point)) continue;
#if !PATCHOULI_PLAYER
        if (log_props) PW_LOG(api, owner,"[PROP-POSE] slot=%u entity=%08x unit=%08x goal=%.2f,%.2f,%.2f actual=%.2f,%.2f,%.2f",
            i,entity,id.unit,p->goal[0],p->goal[1],p->goal[2],point[0],point[1],point[2]);
#endif
        const HfRef graphic=p->kind==PROP_TOWER ? small_stone_visuals[METAL] : grimoire_resource;
        if (!p->visual && (ready || (p->remote && p->kind!=PROP_TOWER))) {
            const uint32_t visual=ground_visual(graphic,point,p->kind==PROP_TOWER ? tower_visual_scale : 1.8f,true);
            if (!prop_same(p,entity,generation)) {remove_visual_unit(visual,graphic);continue;}
            p->visual=visual;
            if (visual) toggle_unit_hit_actors(visual,false);
        }
        if (prop_same(p,entity,generation) && p->visual && set_local_position) set_local_position(p->visual,0,point);
        if (!prop_same(p,entity,generation)) continue;
        if (i<3) {
            memcpy(arcane_towers[i].origin,point,sizeof point);
            arcane_towers[i].visual=p->visual;arcane_towers[i].health=p->health;
        } else {drones[i-3]=p->visual;drone_health[i-3]=p->health;}
    }
}
