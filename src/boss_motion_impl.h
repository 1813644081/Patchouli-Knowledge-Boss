/* Boss-only movement. MoveObject resolves pre-checked XY steps. The
 * spawn event carries the request's network id; compare motion to the current
 * entity descriptor, retaining any known network identity from the spawn. */
typedef struct {
    const HfMotionManager *manager;
    const void *descriptors,*descriptor,*records,*positions,*sources;
    NativeIdentity identity;
    uint32_t epoch,index;
    float source[3],velocity[3];
} BossMotionBinding;

typedef struct {
    volatile LONG sequence,epoch,entity,unit,network,index,origin[3],point[3],xy[2],drive;
    volatile LONG64 tick;
} BossMotionMailbox;
typedef struct {uint32_t epoch,entity,unit,network,index;float origin[3],point[3],xy[2];LONG drive;ULONGLONG tick;} BossMotionSample;
static BossMotionMailbox boss_motion_intent,boss_motion_result;
#if !PATCHOULI_PLAYER
static ULONGLONG boss_motion_log_after;
#endif
enum {XY_IDLE,XY_READY,XY_SENT,XY_LAYOUT,XY_MODE,XY_BUSY,XY_BUFFER,XY_EXPIRED,XY_PAUSED};
static LONG boss_xy_layout;

/* Build 25480438, mode 4. SetVelocity updates observations, but MoveObject
 * takes travel from a separate native command. Check the actual reader,
 * stride, consume-and-clear instructions and mode dispatch once on the
 * simulation thread. A different build retains the independent Z controller. */
static bool boss_xy_supported(void)
{
    if (boss_xy_layout) return boss_xy_layout>0;
    size_t size=0;
    const uintptr_t base=api->module_base ? api->module_base("game.dll",&size) : 0;
    const bool ok=base && size>=0x5A1894 && api->code_matches &&
        api->code_matches(base+0x59FF3D,"80 7C 08 20 00") &&
        api->code_matches(base+0x59FF6B,"49 8B 84 24 C0 48 00 00") &&
        api->code_matches(base+0x59FFBA,"49 6B F7 1C") &&
        api->code_matches(base+0x5A0046,"80 7C 08 21 00") &&
        api->code_matches(base+0x5A00BD,"49 8B 84 24 C0 48 00 00") &&
        api->code_matches(base+0x5A00D7,"F3 44 0F 58 6C 06 10 F3 44 0F 58 74 06 14 F3 44 0F 58 7C 06 18") &&
        api->code_matches(base+0x5A00F5,"F2 0F 11 44 06 10 89 4C 06 18") &&
        api->code_matches(base+0x5A03B2,"8B 44 10 1C FF C8 83 F8 06") &&
        api->code_matches(base+0x5A1890,"70 0B 5A 00") &&
        api->code_matches(base+0x5A0E27,"E8 F4 DA FF FF");
    boss_xy_layout=ok ? 1 : -1;
    return ok;
}

static void boss_motion_publish(BossMotionMailbox *box,const BossMotionBinding *b,const float point[3],const float xy[2],LONG drive)
{
    InterlockedIncrement(&box->sequence);
    InterlockedExchange(&box->epoch,(LONG)b->epoch);
    InterlockedExchange(&box->entity,(LONG)b->identity.entity);
    InterlockedExchange(&box->unit,(LONG)b->identity.unit);
    InterlockedExchange(&box->network,(LONG)b->identity.network);
    InterlockedExchange(&box->index,(LONG)b->index);
    if (box==&boss_motion_intent)
        for (unsigned a=0;a<3;++a) {LONG bits;memcpy(&bits,b->source+a,4);InterlockedExchange(&box->origin[a],bits);}
    for (unsigned a=0;a<3;++a) {LONG bits;memcpy(&bits,point+a,4);InterlockedExchange(&box->point[a],bits);}
    for (unsigned a=0;a<2;++a) {LONG bits;memcpy(&bits,xy+a,4);InterlockedExchange(&box->xy[a],bits);}
    InterlockedExchange(&box->drive,drive);
    InterlockedExchange64(&box->tick,(LONG64)GetTickCount64());
    InterlockedIncrement(&box->sequence);
}
static bool boss_motion_sample(BossMotionMailbox *box,BossMotionSample *sample)
{
    const LONG seq=InterlockedCompareExchange(&box->sequence,0,0);
    if (!seq || (seq&1)) return false;
    sample->epoch=(uint32_t)InterlockedCompareExchange(&box->epoch,0,0);
    sample->entity=(uint32_t)InterlockedCompareExchange(&box->entity,0,0);
    sample->unit=(uint32_t)InterlockedCompareExchange(&box->unit,0,0);
    sample->network=(uint32_t)InterlockedCompareExchange(&box->network,0,0);
    sample->index=(uint32_t)InterlockedCompareExchange(&box->index,0,0);
    if (box==&boss_motion_intent)
        for (unsigned a=0;a<3;++a) {LONG bits=InterlockedCompareExchange(&box->origin[a],0,0);memcpy(sample->origin+a,&bits,4);}
    for (unsigned a=0;a<3;++a) {LONG bits=InterlockedCompareExchange(&box->point[a],0,0);memcpy(sample->point+a,&bits,4);}
    for (unsigned a=0;a<2;++a) {LONG bits=InterlockedCompareExchange(&box->xy[a],0,0);memcpy(sample->xy+a,&bits,4);}
    sample->drive=InterlockedCompareExchange(&box->drive,0,0);
    sample->tick=(ULONGLONG)InterlockedCompareExchange64(&box->tick,0,0);
    return seq==InterlockedCompareExchange(&box->sequence,0,0) && encounter_point_valid(sample->point);
}
static bool motion_matches(const void *descriptors,uint32_t index)
{
    const void *descriptor=NULL;HfRef resource=0;uint32_t entity=0,unit=0,network=0,flags=0;
    NativeIdentity identity;
    return read_value(descriptors,index*sizeof descriptor,&descriptor,sizeof descriptor) &&
        read_value(descriptor,8,&entity,4) && entity==boss.entity &&
        read_value(descriptor,0,&resource,8) && resource==boss_resource &&
        read_value(descriptor,12,&unit,4) && unit && unit!=UINT32_MAX &&
        read_value(descriptor,16,&network,4) &&
        read_value(descriptor,20,&flags,4) && (flags&1u) &&
        native_identity(entity,boss_resource,boss.network,unit,NULL,&identity) &&
        network==identity.network && unit_resource_name && unit_resource_name(unit)==unit_resource;
}
static bool boss_motion_binding(const HfMotionManager *manager,uint32_t index,BossMotionBinding *out)
{
    BossMotionBinding b={.manager=manager,.epoch=combat_epoch,.index=index};
    uint32_t count=0,mapped=UINT32_MAX;int32_t parent=0;
    if (!manager || !initialization_committed || !host_simulates_boss() ||
        !read_value(manager,offsetof(HfMotionManager,count),&count,4) || count>65536 || index>=count ||
        !native_index((const uint8_t *)manager+0x48A0u,boss.entity,&mapped) || mapped!=index ||
        !read_value(manager,offsetof(HfMotionManager,descriptors),&b.descriptors,sizeof b.descriptors) ||
        !motion_matches(b.descriptors,index) ||
        !read_value(b.descriptors,index*sizeof(void *),&b.descriptor,sizeof b.descriptor) ||
        !native_identity(boss.entity,boss_resource,boss.network,0,NULL,&b.identity) ||
        !read_value(manager,offsetof(HfMotionManager,records),&b.records,sizeof b.records) ||
        !read_value(manager,offsetof(HfMotionManager,positions),&b.positions,sizeof b.positions) || !b.positions ||
        !read_value(manager,offsetof(HfMotionManager,sources),&b.sources,sizeof b.sources) ||
        !read_value(b.records,index*0x84u+0x3Cu,&parent,4) || parent!=-1 ||
        !read_value(b.records,index*0x84u,b.velocity,12) || !encounter_point_valid(b.velocity) ||
        !read_value(b.sources,index*0x2Cu,b.source,12) || !encounter_point_valid(b.source)) return false;
    *out=b;return true;
}
static bool boss_motion_same(const BossMotionBinding *a,const BossMotionBinding *b)
{
    return a->epoch==b->epoch && a->index==b->index && a->manager==b->manager &&
        a->descriptors==b->descriptors && a->descriptor==b->descriptor && a->records==b->records &&
        a->positions==b->positions && a->sources==b->sources &&
        a->identity.entity==b->identity.entity && a->identity.unit==b->identity.unit &&
        a->identity.network==b->identity.network && a->identity.world==b->identity.world;
}
static bool boss_motion_sample_matches(const BossMotionSample *s,const BossMotionBinding *b)
{
    const ULONGLONG now=GetTickCount64();
    return s->epoch==b->epoch && s->entity==b->identity.entity && s->unit==b->identity.unit &&
        s->network==b->identity.network && s->index==b->index && now>=s->tick && now-s->tick<=500;
}
static bool boss_motion_committed(uint32_t unit,float point[3])
{
    BossMotionSample sample;BossMotionBinding b;
    if (!boss_motion_sample(&boss_motion_result,&sample) || sample.unit!=unit ||
        !boss_motion_binding(hf_global_MotionManager(owner),sample.index,&b) ||
        !boss_motion_sample_matches(&sample,&b)) return false;
    memcpy(point,sample.point,12);return true;
}
#if !PATCHOULI_PLAYER
static void boss_motion_diagnostic(const char *reason,const float actual[3],float target,ULONGLONG now)
{
    if (now<boss_motion_log_after) return;
    boss_motion_log_after=now+2000;
    BossMotionSample last;
    static const char *const states[]={"idle","ready","submitted","layout","mode","occupied","buffer","expired","paused"};
    if (boss_motion_sample(&boss_motion_result,&last) && last.epoch==combat_epoch && last.entity==boss.entity &&
        last.index==boss.motion_index && now>=last.tick && now-last.tick<=500 && (unsigned)last.drive<sizeof states/sizeof *states)
        PW_LOG(api, owner,"[BOSS-XY] entity=%08x input=%s resolved_step=%.4f,%.4f",
            last.entity,states[last.drive],last.xy[0],last.xy[1]);
    PW_LOG(api, owner,"[BOSS-AI] %s entity=%08x spawn_network=%u index=%u phase=%u state=%u target=%08x actual=%.2f,%.2f,%.2f requested_z=%.2f target_z=%.2f nav=%u",
        reason,boss.entity,boss.network,boss.motion_index,boss.phase,boss.motion_state,boss.target,
        actual[0],actual[1],actual[2],boss.hover_z,target,motion_navigation.status);
}
#endif
static bool boss_motion_writable(void *address,size_t size)
{
    MEMORY_BASIC_INFORMATION page;
    return VirtualQuery(address,&page,sizeof page) && page.State==MEM_COMMIT && !(page.Protect&PAGE_GUARD) &&
        (page.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)) &&
        (uintptr_t)address+size>=(uintptr_t)address &&
        (uintptr_t)address+size<=(uintptr_t)page.BaseAddress+page.RegionSize;
}
typedef struct {bool active,at_origin;BossMotionBinding binding;BossMotionSample intent;float dt;LONG drive;} BossMotionTick;
static LONG boss_motion_submit_xy(const BossMotionTick *t)
{
    const BossMotionBinding *b=&t->binding;
    if (t->intent.drive!=XY_READY) return t->intent.drive;
    if (!runtime_core_ready || InterlockedCompareExchange(&finale_lock,0,0) ||
        boss.casting || boss.preparing_bolt || hf_global_MotionManager(owner)!=b->manager) return XY_PAUSED;
    const ULONGLONG now=GetTickCount64();
    if (now<t->intent.tick || now-t->intent.tick>150) return XY_EXPIRED;
    if (now<boss.turn_locked_until || now<boss.motion_recover_until) return XY_PAUSED;
    const float speed=hypotf(t->intent.xy[0],t->intent.xy[1]);
    if (!(speed>.001f && speed<=4.001f)) return XY_IDLE;
    for (unsigned a=0;a<3;++a) if (fabsf(b->velocity[a])>25) return XY_BUSY;
    uint32_t mode=0;uint8_t flags[2],motion_flags[3];
    if (!read_value(b->sources,0x2Cu*b->index+0x1C,&mode,4) || mode!=4 ||
        !read_value(b->sources,0x2Cu*b->index+0x20,flags,2) || flags[0]!=1 || flags[1] ||
        !read_value(b->records,0x84u*b->index+0xD,motion_flags,3) || motion_flags[0] || motion_flags[2]) return XY_MODE;
    uint8_t *rows=NULL;float input[7];
    const size_t off=b->index*sizeof input;
    if (!read_value(b->manager,0x48C0,&rows,sizeof rows) || !rows ||
        (uintptr_t)rows>UINTPTR_MAX-off-sizeof input || ((uintptr_t)rows&3) ||
        !read_value(rows,off,input,sizeof input)) return XY_BUFFER;
    for (unsigned a=0;a<7;++a) if (!isfinite(input[a])) return XY_BUFFER;
    /* Don't add travel to a native driver or replace impulses. The original
     * call immediately consumes XY. It owns the base vector, Z and collision. */
    if ((input[3] && (input[0] || input[1])) || input[4] || input[5]) return XY_BUSY;
    uint8_t *xy=rows+off+16;
    if (!boss_motion_writable(xy,8)) return XY_BUFFER;
    memcpy(xy,t->intent.xy,8);
    return XY_SENT;
}
static BossMotionTick boss_motion_begin(const void *manager,uint32_t index,float dt)
{
    BossMotionTick t={0};
    if (!(dt>0 && dt<=.12f) || last_spell.start ||
        (uint32_t)InterlockedCompareExchange(&hover_motion_index,0,0)!=index+1 ||
        !boss_motion_binding(manager,index,&t.binding) ||
        !boss_motion_sample(&boss_motion_intent,&t.intent) || !boss_motion_sample_matches(&t.intent,&t.binding) ||
        !(t.intent.point[1]>0 && t.intent.point[1]<=8)) return t;
    /* A second native update can run before the next steering tick. Never
     * replay a checked step from another position, including on a climb. */
    const ULONGLONG now=GetTickCount64();
    t.active=true;t.dt=dt;
    t.at_origin=now>=t.intent.tick && now-t.intent.tick<=150 &&
        horizontal_range(t.binding.source,t.intent.origin)<.025f &&
        fabsf(t.binding.source[2]-t.intent.origin[2])<.025f;
    t.drive=t.at_origin ? boss_motion_submit_xy(&t) : XY_EXPIRED;
    return t;
}
static void boss_motion_commit(const BossMotionTick *t,const HfMotionManager *manager,uint32_t index)
{
    BossMotionBinding current;float resolved[3];
    if (!t->active || last_spell.start || !boss_motion_binding(manager,index,&current) ||
        !boss_motion_same(&t->binding,&current) || !boss_motion_sample_matches(&t->intent,&current) ||
        !read_value(current.positions,index*0xA4u,resolved,12) || !encounter_point_valid(resolved)) return;
    /* Native XY is never replaced by an integrated goal or a teleport. Z is
     * the bounded hover/phase controller, independent of horizontal casting. */
    const float limit=t->intent.point[1]*fminf(t->dt,.1f);
    float delta=t->at_origin ? t->intent.point[0]-t->intent.origin[2] : 0;
    const float x=t->intent.xy[0],y=t->intent.xy[1],length2=x*x+y*y;
    if (delta && length2>.000001f) {
        /* A diagonal sweep does not authorize a vertical shortcut. If the
         * native controller shortens, rejects or redirects XY, shorten Z too. */
        const float dx=resolved[0]-t->binding.source[0],dy=resolved[1]-t->binding.source[1];
        const float lateral=dx*y-dy*x;
        if (t->drive!=XY_SENT || lateral*lateral>.01f*length2 || !(t->intent.point[2]>0)) delta=0;
        else delta*=clampf((dx*x+dy*y)/(length2*t->intent.point[2]),0,1);
    }
    resolved[2]=t->binding.source[2]+clampf(delta,-limit,limit);
    uint8_t *result=(uint8_t *)current.positions+index*0xA4u;
    uint8_t *source=(uint8_t *)current.sources+index*0x2Cu;
    if (!boss_motion_writable(result+8,4) || !boss_motion_writable(source+8,4)) return;
    memcpy(result+8,resolved+2,4);memcpy(source+8,resolved+2,4);
    const float step[2]={resolved[0]-t->binding.source[0],resolved[1]-t->binding.source[1]};
    boss_motion_publish(&boss_motion_result,&current,resolved,step,t->drive);
    InterlockedExchange(&hover_position_written,1);
}

static void steer_boss(const float position[3],float dt)
{
    if (!encounter_point_valid(position) || !(dt>0 && dt<=.12f) || !host_simulates_boss()) return;
    const ULONGLONG now=GetTickCount64();
    const bool locked=boss.casting || boss.preparing_bolt || now<boss.turn_locked_until;
    const bool recovering=now<boss.motion_recover_until;
    const float floor=boss.has_target ? boss.hover_target[2] : boss.hover_anchor[2]-2.8f;
    const float excursion=boss.move_sequence%2u ? 7.0f : 5.0f;
    const float target=boss.has_target ? floor+(meteor_interlude() ? 50.0f : excursion) : floor+2.8f;
    const float previous_target_z=boss.flight_target_z;
    boss.flight_target_z=target;
    memcpy(boss.flight_position,position,12);
    if (locked || recovering || !boss.has_target || horizontal_range(position,boss.hover_target)<18 ||
        horizontal_range(position,boss.hover_target)>28 || horizontal_range(position,boss.move_goal)<.7f || now<boss.blocked_until) {
        if (!encounter_motion_goal(position,boss.hover_target,boss.hover_anchor,boss.has_target,locked,recovering,
            now<boss.blocked_until,boss.move_sequence%2 ? -1 : 1,boss.move_goal,&boss.motion_state)) return;
    }
    const HfMotionManager *manager=hf_global_MotionManager(owner);
    uint32_t index=UINT32_MAX;BossMotionBinding binding;
    /* Re-resolve the actual entity->index map every tick. SetVelocity uses the
     * same native map, so a moved, absent or recycled row cannot stay cached. */
    if (!set_velocity || !manager || !native_index((const uint8_t *)manager+0x48A0u,boss.entity,&index) ||
        !boss_motion_binding(manager,index,&binding)) {
        boss.motion_index=UINT32_MAX;boss.hover_z=position[2];
        InterlockedExchange(&hover_motion_index,0);
        PW_DEV(boss_motion_diagnostic("RECORD_UNREADY",position,target,now));return;
    }
    boss.motion_index=index;
    if (last_spell.start) {
        const float stopped[3]={0,0,0};
        InterlockedExchange(&hover_motion_index,(LONG)index+1);set_velocity(NULL,boss.entity,stopped);return;
    }
    float desired[3]={0};
    if (boss.has_target) {
        const float gx=boss.move_goal[0]-position[0],gy=boss.move_goal[1]-position[1];
        const float distance=fmaxf(hypotf(gx,gy),.01f),speed=clampf(distance*.65f,0,4);
        desired[0]=gx*speed/distance;desired[1]=gy*speed/distance;
    }
    const float dx=boss.hover_anchor[0]-position[0],dy=boss.hover_anchor[1]-position[1],home_distance=hypotf(dx,dy);
    if (!boss.has_target && home_distance>1.2f) {
        const float speed=clampf(home_distance-.65f,0,4);
        desired[0]=speed*dx/home_distance;desired[1]=speed*dy/home_distance;
    } else if (boss.has_target && home_distance>56) {
        const float outward=(desired[0]*-dx+desired[1]*-dy)/home_distance;
        const float correction=fmaxf(outward,0)+clampf((home_distance-56)*.6f,0,4);
        desired[0]+=correction*dx/home_distance;desired[1]+=correction*dy/home_distance;
    }
    const float speed=hypotf(desired[0],desired[1]);
    if (speed>4) for (unsigned a=0;a<2;++a) desired[a]*=4/speed;
    const float vertical_speed=meteor_interlude() || now<familiar_return_until ? 8.0f : 1.2f;
    const float seconds=fminf(dt,.1f);
    const bool can_steer=boss_xy_supported();
    if (locked || recovering || !can_steer || speed<.05f) desired[0]=desired[1]=0;
    const float dz=target-binding.source[2];
    /* Tiny alternating foot-height noise must not restart every sweep.
     * A stable target still finishes its full climb or descent. */
    desired[2]=(fabsf(dz)<.01f && target!=previous_target_z) ? 0 :
        clampf(dz/seconds,-vertical_speed,vertical_speed);
    /* Probe from the exact position consumed by MoveObject. Keep checking
     * headroom and the floor while a cast locks only horizontal motion. */
    motion_navigate(binding.source,desired,dt,now);
    BossMotionBinding after;
    if (!boss_motion_binding(manager,index,&after) || !boss_motion_same(&binding,&after)) {
        InterlockedExchange(&hover_motion_index,0);return;
    }
    if (horizontal_range(binding.source,after.source)>.025f || fabsf(binding.source[2]-after.source[2])>.025f)
        memset(desired,0,sizeof desired);
    /* Blend speed along a cleared heading only. Adding the old vector after
     * a stop or a turn used to carry the body into the blocked direction. */
    const float moving=hypotf(desired[0],desired[1]);
    if (moving>.001f) {
        const float projection=(desired[0]*after.velocity[0]+desired[1]*after.velocity[1])/(moving*moving);
        const float gain=.7f+.3f*clampf(projection,0,1);
        for (unsigned a=0;a<3;++a) desired[a]*=gain;
    }
    boss.hover_z=after.source[2]+desired[2]*seconds;
    desired[2]=0; /* only the validated altitude step above owns Z */
    LONG altitude;memcpy(&altitude,&boss.hover_z,4);InterlockedExchange(&hover_altitude,altitude);
    const float glide=clampf((hypotf(desired[0],desired[1])-.3f)/2.4f,0,1),step=3.8f*fminf(dt,.1f);
    boss.glide+=clampf(glide-boss.glide,-step,step);
    InterlockedExchange(&visual_moving,(LONG)lroundf(1000*boss.glide));
    bool knockback=false;
    for (unsigned a=0;a<3;++a) knockback|=fabsf(after.velocity[a])>25;
    const float intent[3]={boss.hover_z,vertical_speed,seconds};
    const LONG drive=knockback || locked || recovering ? XY_PAUSED : !can_steer ? XY_LAYOUT : XY_READY;
    boss_motion_publish(&boss_motion_intent,&after,intent,desired,drive);
    InterlockedExchange(&hover_motion_index,(LONG)index+1);
    if (!knockback) set_velocity(NULL,boss.entity,desired);
#if !PATCHOULI_PLAYER
    float committed[3];
    const char *reason=!boss_motion_committed(after.identity.unit,committed) ? "POSITION_UNCOMMITTED" :
        locked ? "HORIZONTAL_LOCK" : recovering ? "RECOVER" : !boss.has_target ? "NO_TARGET_RETURN" :
        motion_navigation.status==NAV_PENDING ? "NAV_WAITING_FOR_PATH" : "NATIVE_MOVE";
    boss_motion_diagnostic(reason,position,target,now);
#endif
}
