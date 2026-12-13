/* Host selects a tested spawn corridor. A pending or stale sample is
 * never interpreted as clear. Reprobe from another heading on obstruction. */
static bool familiar_site(ULONGLONG now,float out[3])
{
    if (flight.epoch!=combat_epoch) {reset_flight();flight.epoch=combat_epoch;}
    if (!familiar_owner() || !boss.has_target || now<flight.retry) return false;
    FlightSweep *s=&flight.sweep;
    if (s->status!=NAV_IDLE) {
        const unsigned state=flight_poll(now);
        if (state==NAV_PENDING) return false;
        if (state==NAV_CLEAR) {
            for (unsigned a=0;a<3;++a) out[a]=s->from[a]+s->dir[a]*s->distance;
            if (encounter_point_valid(out) && horizontal_range(out,boss.hover_target)<22 &&
                fabsf(out[2]-boss.hover_target[2])<=15) {reset_flight();return true;}
        }
        ++flight.attempt;s->status=NAV_IDLE;flight.retry=now+100;
        flight_note(state==NAV_BLOCKED ? "spawn-blocked" : "spawn-retry",now);
        return false;
    }
    /* Try the normal ring, then a closer ring. Alternate paths from the
     * hovering boss for players under cover. All endpoints still require
     * the same nine traversals. */
    const float angle=boss.heading+FULL_TURN*(float)(flight.attempt%8)/8;
    const float radius=(flight.attempt/8)%2 ? 7.0f : 11.0f;
    const float goal[]={boss.hover_target[0]+radius*cosf(angle),boss.hover_target[1]+radius*sinf(angle),
                        boss.hover_target[2]+9.0f};
    float start[]={boss.hover_target[0]+cosf(angle),boss.hover_target[1]+sinf(angle),boss.hover_target[2]+.25f};
    if (flight.attempt%2) {
        float root[3];
        if (entity_position(boss.entity,root) && encounter_point_valid(root)) memcpy(start,root,12);
    }
    if (!flight_begin(start,goal,boss.entity,now)) {
        ++flight.attempt;flight.retry=now+200;flight_note("spawn-unverified",now);return false;
    }
    return false;
}

static void flight_detour(ULONGLONG now)
{
    FlightSweep *s=&flight.sweep;
    if (flight.mode==FLY_ORBIT) {
        flight.low_only=s->hits && !(s->hits&~7u);
        flight.look[0]=s->dir[0];flight.look[1]=s->dir[1];
        flight.mode=FLY_LEFT;
    } else if (flight.mode==FLY_WIDE_RIGHT) {
        flight.mode=flight.low_only ? FLY_RISE : FLY_REVERSE;
    } else if (flight.mode<FLY_HOLD) ++flight.mode;
    if (flight.mode==FLY_REVERSE) flight.sign=-flight.sign;
    flight.retry=now+(flight.mode==FLY_HOLD ? 550u : 70u);
    flight.speed=0;
    flight_note(flight.mode==FLY_HOLD?"hover-and-retry":flight.mode==FLY_REVERSE?"reverse":"side-probe",now);
    s->status=NAV_IDLE;
}
static bool flight_plan_segment(const float target[3],ULONGLONG now,float out[3])
{
    static const float turns[]={0,.7853982f,-.7853982f,1.5707963f,-1.5707963f,0,3.14159265f,0};
    const float *p=flight.position;
    if (flight.mode==FLY_HOLD) {flight.mode=FLY_ORBIT;flight.angle=atan2f(p[1]-target[1],p[0]-target[0]);}
    const float angle=flight.angle+flight.sign*FULL_TURN*.48f/48.0f;
    const float z=target[2]+11.5f+1.5f*sinf((float)(now%16500u)*FULL_TURN/16500.0f);
    float dx=target[0]+16*cosf(angle)-p[0],dy=target[1]+16*sinf(angle)-p[1],dz=z-p[2];
    if (flight.mode==FLY_RISE) {
        dx=dy=0;dz=2.1f;
    } else if (flight.mode!=FLY_ORBIT) {
        const float a=turns[flight.mode]*flight.sign,c=cosf(a),s=sinf(a);
        float x=flight.look[0],y=flight.look[1];
        if (hypotf(x,y)<.2f) {x=cosf(angle);y=sinf(angle);}
        dx=2.2f*(x*c-y*s);dy=2.2f*(x*s+y*c);dz=0;
    }
    const float len=hypotf(hypotf(dx,dy),dz);
    const float scale=len>2.2f ? 2.2f/len : 1.0f;
    out[0]=p[0]+dx*scale;out[1]=p[1]+dy*scale;out[2]=p[2]+dz*scale;
    /* A long wall can reject the orbit on every sample. Repeated side
     * steps must not carry the familiar away from a stationary player.
     * Skip outward detours near the rim and test the opposite heading.
     * When the target moves away, only take detours that close the gap. */
    if (flight.mode==FLY_RISE) return out[2]<=target[2]+15.0f;
    if (flight.mode==FLY_ORBIT) return true;
    const float radius=horizontal_range(out,target);
    return radius<=19.0f || radius+.02f<horizontal_range(p,target);
}
static void flight_progress(ULONGLONG now,float dt)
{
    FlightSweep *s=&flight.sweep;
    if (s->status!=NAV_CLEAR || !(dt>0) || dt>.12f) return;
    const float speed=flight.mode==FLY_ORBIT ? clampf(s->distance/.48f,.25f,4.0f) : 3.2f;
    const float travelled=hypotf(horizontal_range(flight.position,s->from),flight.position[2]-s->from[2]);
    const float next=fminf(travelled+speed*dt,s->distance);
    for (unsigned i=0;i<3;++i) flight.position[i]=s->from[i]+s->dir[i]*next;
    flight.speed=speed;
    if (next+.001f>=s->distance || now+32>=s->until) {
        s->status=NAV_IDLE;
        if (flight.mode!=FLY_ORBIT) {
            flight.mode=FLY_ORBIT;
            flight.angle=atan2f(flight.position[1]-boss.hover_target[1],flight.position[0]-boss.hover_target[0]);
            flight_note("orbit-resumed",now);
        }
    }
}
/* Publish the accepted step only. A successful setter is not evidence that
 * the scene graph changed. Check again after submission and on the next tick. */
static bool flight_commit(const float point[3],const float before[3],bool host,ULONGLONG now)
{
    const uint32_t unit=flight.unit,generation=flight.generation,epoch=flight.epoch;
    void *object=familiar_life.object,*world=familiar_world;
    if (epoch!=combat_epoch || generation!=familiar_life.generation || !world ||
        !encounter_point_valid(point) || !encounter_point_valid(before) ||
        (host && familiar_distance(before,point)>.415f) || !familiar_object_current(unit,object)) return false;
    const BossMotionBinding key={.epoch=epoch,.index=generation,
        .identity={familiar_resource,familiar_life.entity,unit,familiar_life.network,world}};
    boss_motion_publish(&familiar_root_command,&key,point,before,host ? XY_READY:XY_IDLE);
    InterlockedExchange(&familiar_root_active,1);
    if (!familiar_apply_root(unit,object)) return false;
    if (original_update_unit && visual_world_active(world) && familiar_world==world)
        original_update_unit(world,object);
    if (epoch!=combat_epoch || generation!=familiar_life.generation || !familiar_object_current(unit,object) ||
        familiar_world!=world || (host && (!familiar_owner() || api->is_authority(owner,key.identity.entity)!=1))) return false;
    float after[3];
    const bool sampled=entity_position(key.identity.entity,after) && encounter_point_valid(after);
#if !PATCHOULI_PLAYER
    const float error=sampled ? familiar_distance(point,after) : -1.0f;
#endif
    if (sampled) familiar_remember_root(after,now);
#if !PATCHOULI_PLAYER
    if (!sampled || error>.008f) ++flight.unconfirmed;
    if (now>=flight.root_log) {
        flight.root_log=now+2000;
        PW_LOG(api, owner,"[KOAKUMA-ROOT] host=%u gen=%u entity=%08x unit=%08x before=%.3f,%.3f,%.3f goal=%.3f,%.3f,%.3f sampled=%u actual=%.3f,%.3f,%.3f err=%.4f native=%ld rebases=%u unconfirmed=%u",
            host,generation,key.identity.entity,unit,before[0],before[1],before[2],point[0],point[1],point[2],sampled,
            sampled?after[0]:0,sampled?after[1]:0,sampled?after[2]:0,error,
            (long)InterlockedExchange(&familiar_motion_updates,0),flight.rebases,flight.unconfirmed);
    }
#endif
    return sampled;
}
static void flight_remote_snapshot(const float position[3],const float goal[3],ULONGLONG now)
{
    const bool interpolate=flight.received && now-flight.received<=300 &&
        flight.unit==familiar_life.unit && flight.generation==familiar_life.generation &&
        hypotf(horizontal_range(position,goal),position[2]-goal[2])<=1.5f;
    flight.unit=familiar_life.unit;flight.generation=familiar_life.generation;flight.epoch=combat_epoch;
    memcpy(flight.remote_start,interpolate ? position : goal,12);
    memcpy(flight.remote_goal,goal,12);flight.received=now;
}
/* This tick alone advances movement. Both engine callbacks consume its
 * immutable step, never a second integrated target. */
static void tick_familiar_flight(ULONGLONG now)
{
    if (flight.sweep.status==NAV_PENDING && !familiar_entity) {
        /* Sample every frame, including projectiles that leave the pool
         * before the next slower summon tick. Do not lose the timeout. */
        if (flight_poll(now)==NAV_IDLE && flight.epoch==combat_epoch) {
            ++flight.attempt;flight.retry=now+70;flight_note("spawn-timeout",now);
        }
        return;
    }
    if (!familiar_entity || !familiar_unit || familiar_life.state!=COMP_LIVE ||
        !familiar_generation_current() || !familiar_bound() || familiar_life.death_confirmed) return;
    if (!host_simulates_boss()) {
        if (flight.received && flight.epoch==combat_epoch && flight.generation==familiar_life.generation &&
            flight.unit==familiar_life.unit && now-flight.received<500) {
            const float fraction=clampf((float)(now-flight.received)*.01f,0,1);
            float p[3];
            for (unsigned a=0;a<3;++a) p[a]=flight.remote_start[a]+(flight.remote_goal[a]-flight.remote_start[a])*fraction;
            float before[3];
            if (!entity_position(familiar_life.entity,before) || !flight_commit(p,before,false,now))
                InterlockedExchange(&familiar_root_active,0);
        }
        return;
    }
    if (!familiar_owner() || api->is_authority(owner,familiar_life.entity)!=1) {reset_flight();return;}
    float actual[3];
    if (!entity_position(familiar_life.entity,actual) || !encounter_point_valid(actual)) {reset_flight();return;}
    if (!flight.initialized || flight.epoch!=combat_epoch || flight.generation!=familiar_life.generation ||
        flight.unit!=familiar_life.unit) {
        reset_flight();flight.initialized=true;flight.epoch=combat_epoch;flight.unit=familiar_life.unit;
        flight.generation=familiar_life.generation;flight.sign=1;flight.frame=now;
        memcpy(flight.position,actual,12);
        flight.angle=atan2f(actual[1]-boss.hover_target[1],actual[0]-boss.hover_target[0]);
    }
    const bool expired=now<flight.frame || now-flight.frame>180;
    const float dt=expired ? 0 : fminf(.10f,(float)(now-flight.frame)*.001f);
    flight.frame=now;
    /* Account for engine rollback and external movement before another
     * segment is probed. A stale clearance cannot follow a displaced root. */
    BossMotionSample prior_root;
    flight.observed_speed=0;
    if (familiar_root_sample(flight.unit,familiar_life.object,&prior_root) && dt>0)
        flight.observed_speed=fminf(4.0f,hypotf(actual[0]-prior_root.xy[0],actual[1]-prior_root.xy[1])/dt);
    if (expired || familiar_distance(flight.position,actual)>.008f) {
#if !PATCHOULI_PLAYER
        ++flight.rebases;
#endif
        flight.sweep=(FlightSweep){0};flight.mode=FLY_ORBIT;flight.speed=0;
        flight.angle=atan2f(actual[1]-boss.hover_target[1],actual[0]-boss.hover_target[0]);
        memcpy(flight.position,actual,12);flight.retry=now;
        InterlockedExchange(&familiar_root_active,0);
    }
    if (!boss.has_target || !encounter_point_valid(boss.hover_target)) {
        flight.sweep.status=NAV_IDLE;flight.speed=0;
        if (!flight_commit(flight.position,actual,true,now)) reset_flight();
        return;
    }
    flight.angle=remainderf(flight.angle+dt*flight.sign*FULL_TURN/48.0f,FULL_TURN);
    FlightSweep *s=&flight.sweep;
    const unsigned previous=s->status;
    unsigned state=flight_poll(now);
    if (state==NAV_BLOCKED || (state==NAV_IDLE && previous==NAV_PENDING)) {
        flight_detour(now);
    } else if (state==NAV_CLEAR) {
        flight_progress(now,dt);
    } else if (state==NAV_IDLE && now>=flight.retry) {
        float end[3];
        if (!flight_plan_segment(boss.hover_target,now,end)) flight_detour(now);
        else if (!flight_begin(flight.position,end,familiar_life.entity,now)) {
            flight.speed=0;flight.retry=now+150;flight_note("unverified-hover",now);
        }
    }
    if (!flight_commit(flight.position,actual,true,now)) reset_flight();
}
