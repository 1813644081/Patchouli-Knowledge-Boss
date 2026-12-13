/* Host Last Spell only. The mission tick publishes one pose, the native
 * movement callback commits it, and animation consumes that same result.
 * Identity tokens are compared with fresh lookups, never dereferenced. */
static BossMotionMailbox finale_command,finale_committed;

static bool finale_owner(void)
{
    const LastSpell *s=&last_spell;
    return s->start && s->epoch && s->epoch==combat_epoch && s->entity==boss.entity &&
        !encounter_over && initialization_committed && runtime_core_ready && host_simulates_boss() &&
        native_identity(s->entity,boss_resource,s->network,s->unit,s->world,NULL) &&
        unit_from_handle(s->unit)==s->object && unit_resource_name && unit_resource_name(s->unit)==unit_resource;
}
static bool finale_locked(void)
{
    return InterlockedCompareExchange(&finale_lock,0,0) && !last_spell.finishing && finale_owner();
}
static void finale_lock_floor(float ground,ULONGLONG now)
{
    last_spell.floor[2]=ground;
    last_spell.waiting_target=false;
    last_spell.landing_started=now;
    boss.flight_target_z=ground+finale_root_z;
    last_spell.descend_until=now+finale_descent_ms(last_spell.anchor[2],boss.flight_target_z);
    PW_LOG(api, owner,"[FINALE-DESCEND] epoch=%u tick=%llu xy=%.3f,%.3f from=%.3f ground=%.3f root=%.3f",
        combat_epoch,(unsigned long long)now,last_spell.anchor[0],last_spell.anchor[1],
        last_spell.anchor[2],ground,boss.flight_target_z);
}
#if PATCHOULI_PLAYER
#define finale_wait(reason,now) ((void)0)
#else
static void finale_wait(const char *reason,ULONGLONG now)
{
    if (now<last_spell.waiting_log) return;
    last_spell.waiting_log=now+1000u;
    PW_LOG(api, owner,"[FINALE-WAIT] epoch=%u entity=%08x tick=%llu reason=%s",
        combat_epoch,last_spell.entity,(unsigned long long)now,reason);
}
#endif
static bool finale_independent(const BossMotionBinding *b)
{
    uint32_t mode=0;
    return b->manager==hf_global_MotionManager(owner) && b->epoch==last_spell.epoch &&
        b->identity.entity==last_spell.entity && b->identity.unit==last_spell.unit &&
        b->identity.world==last_spell.world &&
        read_value(b->sources,b->index*0x2cu+0x1cu,&mode,4) && mode==4;
}
static bool finale_motion_begin(const HfMotionManager *manager,uint32_t index,float dt,BossMotionBinding *b)
{
    return InterlockedCompareExchange(&finale_lock,0,0) && dt>0 && dt<=.12f &&
        (uint32_t)InterlockedCompareExchange(&hover_motion_index,0,0)==index+1u &&
        finale_locked() && boss_motion_binding(manager,index,b) && finale_independent(b);
}
static bool finale_sample(BossMotionMailbox *box,const BossMotionBinding *b,BossMotionSample *s)
{
    if (!boss_motion_sample(box,s) || !boss_motion_sample_matches(s,b)) return false;
    const ULONGLONG now=GetTickCount64();
    return s->tick>=last_spell.landing_started && s->tick<=now &&
        now-s->tick<=FINALE_POSE_MAX_AGE_MS && s->drive==XY_PAUSED;
}
static void finale_motion_commit(const BossMotionBinding *before,HfMotionManager *manager,uint32_t index)
{
    BossMotionBinding b;
    BossMotionSample cmd;
    if (!finale_locked() || !boss_motion_binding(manager,index,&b) || !boss_motion_same(before,&b) ||
        !finale_independent(&b) || !finale_sample(&finale_command,&b,&cmd)) return;
    uint8_t *src=(uint8_t *)b.sources+index*0x2cu;
    uint8_t *dst=(uint8_t *)b.positions+index*0xa4u;
    float result[3];
    if (!read_value(dst,0,result,12) || !encounter_point_valid(result) ||
        !boss_motion_writable(src,12) || !boss_motion_writable(dst,12)) return;
    /* The native call may have moved or recycled the row. No unvalidated
     * position writes, and no second integration of the descent step. */
    BossMotionBinding check;
    if (!finale_locked() || !boss_motion_binding(manager,index,&check) ||
        !boss_motion_same(&b,&check) || !finale_independent(&check)) return;
    memcpy(dst,cmd.point,12);
    memcpy(src,cmd.point,12);
    const float stopped[2]={0,0};
    boss_motion_publish(&finale_committed,&check,cmd.point,stopped,XY_PAUSED);
    InterlockedExchange(&hover_position_written,1);
}
static bool finale_pose_near(const float a[3],const float b[3])
{
    return horizontal_range(a,b)<=.04f && fabsf(a[2]-b[2])<=.04f;
}
static void finale_apply_root(uint32_t unit)
{
    BossMotionBinding b;
    BossMotionSample pose;
    if (unit!=last_spell.unit || !finale_locked() || !set_local_position ||
        !boss_motion_binding(hf_global_MotionManager(owner),boss.motion_index,&b) ||
        !finale_independent(&b) || !finale_sample(&finale_committed,&b,&pose)) return;
    _Alignas(16) const float point[4]={pose.point[0],pose.point[1],pose.point[2],0};
    set_local_position(unit,0,point);
}
static bool finale_pose_tick(ULONGLONG now)
{
    if (!finale_locked() || now<last_spell.start) return false;
    if (last_spell.waiting_target) {
        if (now<last_spell.refresh_target) return false;
        last_spell.refresh_target=now+100u;
        boss.has_target=select_target(last_spell.anchor,boss.hover_target);
        if (!boss.has_target) { finale_wait("no-live-target",now);return false; }
        finale_lock_floor(boss.hover_target[2],now);
    }
    const HfMotionManager *manager=hf_global_MotionManager(owner);
    uint32_t index;
    BossMotionBinding b;
    float actual[3];
    if (!manager || !native_index((const uint8_t *)manager+0x48a0u,boss.entity,&index) ||
        !boss_motion_binding(manager,index,&b) || !finale_independent(&b) ||
        !entity_position(boss.entity,actual)) {
        InterlockedExchange(&hover_motion_index,0);
        finale_wait("motion-unready",now);return false;
    }
    boss.motion_index=index;
    const float goal=last_spell.floor[2]+finale_root_z;
    float z=goal;
    if (last_spell.descend_until && now<last_spell.descend_until) {
        const float t=(float)(now-last_spell.landing_started)/(float)(last_spell.descend_until-last_spell.landing_started);
        z=last_spell.anchor[2]+t*t*(3-2*t)*(goal-last_spell.anchor[2]);
    }
    /* Bound a recovery step after a long stall. Never steer toward player XY. */
    const float target[3]={last_spell.floor[0],last_spell.floor[1],fabsf(z-actual[2])<=2.f ? z : actual[2]+copysignf(2.f,z-actual[2])};
    const float stopped[3]={0,0,0};
    if (!encounter_point_valid(target)) return false;
    boss.hover_z=target[2];boss.flight_target_z=goal;
    memcpy(boss.flight_position,actual,12);
    boss_motion_publish(&finale_command,&b,target,stopped,XY_PAUSED);
    InterlockedExchange(&hover_motion_index,(LONG)index+1);
    InterlockedExchange(&visual_moving,0);
    if (set_velocity) set_velocity(NULL,boss.entity,stopped);
    if (now<last_spell.descend_until) {
        /* The game may skip an animation callback. Feed the last native
         * result to node 0 here too, never integrate the step twice. */
        finale_apply_root(last_spell.unit);
        return false;
    }
    const float landing[3]={last_spell.floor[0],last_spell.floor[1],goal};
    BossMotionSample pose;
    BossMotionBinding current;
    float result[3];
    if (!finale_locked() || !boss_motion_binding(manager,index,&current) || !boss_motion_same(&b,&current) ||
        !finale_independent(&current) || !finale_sample(&finale_committed,&current,&pose) ||
        !read_value(current.positions,index*0xa4u,result,12) || !encounter_point_valid(result)) {
        finale_wait("motion-unconfirmed",now);return false;
    }
    if (pose.point[2]!=goal || !finale_pose_near(landing,pose.point) || !finale_pose_near(landing,current.source) ||
        !finale_pose_near(landing,result)) {
        finale_apply_root(last_spell.unit);
        finale_wait("motion-not-at-landing",now);return false;
    }
    if (!finale_pose_near(landing,actual) || (last_spell.descend_until && fabsf(actual[2]-goal)>.002f)) {
        /* Apply only a committed result. The next tick must independently see
         * node 0 at the destination, after the engine has updated the unit. */
        finale_apply_root(last_spell.unit);
        finale_wait("root-not-at-landing",now);return false;
    }
    if (last_spell.descend_until) {
        last_spell.anchor[2]=goal;
        last_spell.start=now;
        last_spell.descend_until=0;
        last_spell.next_ring=now+FINALE_RING_FIRST_MS;
        last_spell.next_bomb=now+FINALE_BOMB_FIRST_MS;
        boss.turn_locked_until=now+LAST_EXIT_MS;
        PW_LOG(api, owner,"[FINALE-LAND] epoch=%u tick=%llu entity=%08x root=%.3f,%.3f,%.3f src_z=%.3f result_z=%.3f ground=%.3f descent_ms=%llu",
            combat_epoch,(unsigned long long)now,boss.entity,actual[0],actual[1],actual[2],current.source[2],result[2],
            last_spell.floor[2],(unsigned long long)(now-last_spell.landing_started));
    }
    return true;
}
