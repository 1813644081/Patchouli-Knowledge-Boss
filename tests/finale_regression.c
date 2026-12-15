/* The ordinary AI fixture supplies native row layouts, a controllable clock
 * and an engine step with gravity. No installed game or r79 DLL is needed. */
#define main movement_test_entry
#include "boss_ai_regression.c"
#undef main
#include <stdarg.h>

typedef struct {ULONGLONG at;uint32_t type;float pos[3],dir[3];} Emission36;
typedef struct {ULONGLONG at,removed;float pos[3],scale;} Warning36;
typedef struct {
    Emission36 shots[15000];
    Warning36 marks[512];
    unsigned count,warnings,impacts;
} Trace36;
static Trace36 reference36,actual36;
static HfProjectileSystem pool36;
static void *poolptr36=&pool36;
static uint8_t vtable36[0x1c0],obj36[530][32],hp_ext36[2*0x1c];
static void *hp_desc36[2];
static bool alive36[530],missing_marker36,drop_root36,interrupt36;
static unsigned objects36,anchor_count36,abandoned36,health_writes36,dead_writes36;
static float center36[3];
static uint8_t rows36[8][64];
static uint32_t sizes36[8],replays36;
static unsigned landing_logs,warning_logs,firing_logs,impact_logs;
/* The player DLL has no instrumentation. Observe the actual entrance into
 * combat after a committed landing, even with a silent or absent logger. */
static unsigned landed_state36(void)
{
    if (!PATCHOULI_PLAYER) return landing_logs;
    CHECK(!landing_logs && !warning_logs && !firing_logs && !impact_logs);
    return last_spell.start && !last_spell.waiting_target && !last_spell.descend_until &&
           last_spell.next_ring && last_spell.next_bomb!=UINT64_MAX;
}
#if PATCHOULI_PLAYER
static unsigned pending_marks36(void)
{
    unsigned pending=0;
    for (unsigned i=0;i<FINALE_BOMB_LIMIT;++i) pending+=last_spell.barrage[i].due!=0;
    CHECK(!abandoned36 && !warning_logs && !firing_logs && !impact_logs);
    return pending;
}
#endif
static void add_shot36(Trace36 *t,uint32_t type,const float *p,const float *d)
{
    CHECK(t->count<15000 && type);
    Emission36 *e=&t->shots[t->count++];
    e->at=fixture_time;e->type=type;
    memcpy(e->pos,p,12);memcpy(e->dir,d,12);
    if (type==impact_bolts[0]) ++t->impacts;
}
static void r79_record_shot(void *s,uint32_t type,const float *p,const float *v)
{CHECK(s==&pool36);add_shot36(&reference36,type,p,v);}
static uint32_t r79_warning(uint64_t resource,const float p[3],float scale,bool upright)
{
    CHECK(resource==finale_seal_resource && upright && reference36.warnings<512);
    Warning36 *w=&reference36.marks[reference36.warnings++];
    w->at=fixture_time;w->scale=scale;memcpy(w->pos,p,12);return reference36.warnings;
}
static void r79_remove(uint32_t handle,uint64_t resource)
{
    CHECK(resource==finale_seal_resource && handle && handle<=reference36.warnings);
    reference36.marks[handle-1].removed=fixture_time;
}
#include "finale_r79_reference.h"
/* Model.6 changes only the barrage period. Preserve the frozen r79 trace source. */
_Static_assert(FINALE_BOMB_INTERVAL_MS*2==700*3, "two thirds of the original frequency");
_Static_assert(FINALE_BOMB_FIRST_MS==540 && FINALE_WARNING_MS==1500 && LAST_BARRAGE_MS==30000 &&
               FINALE_RING_FIRST_MS==370 && FINALE_RING_INTERVAL_MS==425 && FINALE_STOP_BEFORE_END_MS==880,
               "keep the rest of the finale timeline");

static void shot36(void *s,uint32_t type,const float *p,const float *v,uint32_t actor,uint32_t z,uint64_t z2)
{
    CHECK(s==&pool36 && actor==42 && !z && !z2 && authority==1);
    add_shot36(&actual36,type,p,v);
    if (interrupt36) {combat_authority_lost=true;interrupt36=false;}
}
static void *object36(uint32_t handle)
{
    if (handle>=400 && handle<930) return alive36[handle-400]?obj36[handle-400]:NULL;
    return unit(handle);
}
static uint64_t type36(uint32_t handle)
{return handle>=400 && handle<930 ? finale_seal_resource : resource(handle);}
static uint8_t available36(uint64_t t,uint64_t r)
{return !missing_marker36 && t==UNIT_RESOURCE_TYPE && r==finale_seal_resource;}
static void *spawn36(void *world,const uint64_t *res,const uint64_t *name,const float *pose,
                     uint32_t a,uint64_t b,uint8_t c,uint64_t d)
{
    CHECK(world==mission && *res==finale_seal_resource && objects36<530);
    const unsigned slot=objects36++;
    const uint32_t id=400+slot;
    uint8_t *out=obj36[slot];alive36[slot]=true;
    memcpy(out,&(void *){vtable36},8);memcpy(out+8,&id,4);memcpy(out+24,&world,8);
    CHECK(pose[0]==pose[5] && pose[0]==pose[10] && pose[15]==1);
    if (pose[0]==9) {
        memcpy(center36,pose+12,12);++anchor_count36;
        memcpy(out+12,&(unsigned){UINT_MAX},4);
    } else {
        CHECK(actual36.warnings<512);
        memcpy(out+12,&actual36.warnings,4);
        Warning36 *w=&actual36.marks[actual36.warnings++];
        w->at=fixture_time;w->scale=pose[0];memcpy(w->pos,pose+12,12);
    }
    return out;
}
static void destroy36(void *world,void *obj)
{
    uint32_t id,number;
    memcpy(&id,(uint8_t *)obj+8,4);memcpy(&number,(uint8_t *)obj+12,4);
    CHECK(world==mission && id>=400 && id<930 && alive36[id-400]);
    alive36[id-400]=false;
    if (number!=UINT_MAX) {
        CHECK(!actual36.marks[number].removed);
        actual36.marks[number].removed=fixture_time;
    }
}
static void log36(HfMod *mod,const char *fmt,...)
{
    if (strstr(fmt,"[FINALE-LAND]")) ++landing_logs;
    if (strstr(fmt,"[FINALE-WARN]")) ++warning_logs;
    if (strstr(fmt,"[FINALE-FIRE]")) ++firing_logs;
    if (strstr(fmt,"[FINALE-IMPACT]")) ++impact_logs;
    if (strstr(fmt,"[FINALE-CANCEL]")) ++abandoned36;
}
static void root36(uint32_t handle,int32_t bone,const float *p)
{if (!drop_root36) root(handle,bone,p);}
static uintptr_t global36(HfMod *mod,const char *key)
{return !strcmp(key,"ProjectileSystem") ? (uintptr_t)&poolptr36 : global(mod,key);}
static int write36(uintptr_t address,const void *value,size_t size)
{
    CHECK(address==(uintptr_t)(health_records+0x1b8+0x14) && size==4);
    memcpy((void *)address,value,size);++health_writes36;return 0;
}
static void damage36(void *manager,uint32_t target,uint32_t kind,uint32_t element,uint32_t dealer,
                     uint32_t attacker,uint64_t creditor,int32_t amount,uint32_t p9,float p10,
                     float *pos,float *d,uint32_t p13,uint8_t p14,uint8_t p15,uint32_t p16,uint32_t p17,uint32_t p18,uint8_t p19)
{
    CHECK(manager==&health && target==42 && dealer==43 && amount>0);++dead_writes36;
}
static int set36(HfMod *mod,uint64_t key,const void *data,uint32_t n)
{
    CHECK(n<=64);
    for (unsigned i=0;i<8;++i) if (key==encounter_row_key(finale_warning_share_key+i)) {
        if (share_error) return 1;
        sizes36[i]=n;if(n)memcpy(rows36[i],data,n);return 0;
    }
    return share_set(mod,key,data,n);
}
static uint32_t get36(HfMod *mod,uint64_t key,void *data,uint32_t n)
{
    for (unsigned i=0;i<8;++i) if (key==encounter_row_key(finale_warning_share_key+i)) {
        if (sizes36[i]>n) return 0;
        memcpy(data,rows36[i],sizes36[i]);return sizes36[i];
    }
    return share_get(mod,key,data,n);
}
static void setup36(void)
{
    reset();
    static HfApi h;
    static const HfApi *pointer=&h;
    h=*api;h.global=global36;h.log=log36;h.write=write36;h.share_set=set36;h.share_get=get36;
    owner=(HfMod *)&pointer;api=&h;
    unit_from_handle=object36;unit_resource_name=type36;
    set_local_position=root36;spawn_world_unit=spawn36;destroy_world_unit=destroy36;
    can_get_resource=available36;original_apply_damage=damage36;fire_projectile=shot36;
    pool36.running=1;bolt_pool_verified=false;
    for(unsigned i=0;i<ELEMENT_COUNT;++i) spell_bolts[i]=i+10;
    ready_rounds=(1u<<ELEMENT_COUNT)-1;impact_bolts[0]=101;impact_blasts[0]=201;impact_rounds_ready=true;
    finale_seal_resource=0x555;
    boss.spell_sequence=117;boss.phase=4;boss.has_target=true;boss.target=43;
    boss.waves_remaining=4;boss.casting=true;boss.preparing_bolt=true;
    observed_players[0]=43;
    hp_desc36[0]=descriptors[1];hp_desc36[1]=descriptors[0];
    health.ext=hp_ext36;health.descriptors=hp_desc36;
    memcpy(hp_ext36+0x1c+0x14,&(int32_t){150000},4);
    target_count=1;memcpy(targets[0].foot,actual[1],12);targets[0].entity=43;
    encounter_over=false;visual_unit=90;last_finale_shared_stage=0;remote_finale_stage=remote_finale_tick=0;
    last_circle=last_beam=0;share_size=0;PW_DEV(metric_visual_live=0);encounter_written_count=0;
    memset(metric_visuals,0,sizeof metric_visuals);memset(pending_shared,0,sizeof pending_shared);
    memset(&finale_command,0,sizeof finale_command);memset(&finale_committed,0,sizeof finale_committed);
    memset(&actual36,0,sizeof actual36);memset(&reference36,0,sizeof reference36);
    memset(alive36,0,sizeof alive36);memset(sizes36,0,sizeof sizes36);
    memset(finale_warning_seen,0,sizeof finale_warning_seen);
    finale_warning_next_share=0;combat_clock_valid=true;combat_clock_offset=0;
    landing_logs=warning_logs=firing_logs=impact_logs=0;
    missing_marker36=drop_root36=interrupt36=false;
    objects36=anchor_count36=health_writes36=dead_writes36=abandoned36=0;
}
static void landed36(ULONGLONG start)
{
    setup36();
    fixture_time=start;
    last_spell=(LastSpell){.start=start,.next_ring=start+FINALE_RING_FIRST_MS,.next_bomb=start+FINALE_BOMB_FIRST_MS,
        .epoch=combat_epoch,.entity=42,.network=77,.unit=90,.object=objects[0],.world=mission,
        .floor={-13,81,2.5f},.anchor={-13,81,2.85f}};
    finale_lock=1;
    r79_state=(LastSpell){.start=start,.next_ring=start+370,.next_bomb=start+540,.floor={-13,81,2.5f}};
    CHECK(finale_locked());
}
static void same3(const float *a,const float *b)
{
    for (unsigned k=0;k<3;++k) if (!(fabsf(a[k]-b[k])<.000005f)) {
        fprintf(stderr,"mismatch tick=%llu | %.8f %.8f %.8f vs %.8f %.8f %.8f\n",
            (unsigned long long)fixture_time,a[0],a[1],a[2],b[0],b[1],b[2]);exit(1);
    }
}
static void compare36(unsigned n,unsigned step,ULONGLONG from,bool variable)
{
    landed36(from);
    boss.spell_sequence=(uint32_t)from*117u+5u;
    for (unsigned elapsed=0;elapsed<30000;elapsed+=step?step:((elapsed*13+97)%39)+11) {
        fixture_time=from+elapsed;
        target_count=variable ? (elapsed/640u)%5u : n;
        for(unsigned i=0;i<target_count;++i) {
            targets[i].entity=i+43;
            targets[i].foot[0]=i*11.f+.0007f*elapsed;
            targets[i].foot[1]=i*2.2f-.0013f*elapsed;
            targets[i].foot[2]=(float)i-7.5f;
        }
        const unsigned prior_batches=r79_state.bombs;
        r79_tick(&pool36,fixture_time,elapsed);
        if (r79_state.bombs!=prior_batches) {
            CHECK(r79_state.bombs==prior_batches+1 && r79_state.next_bomb==fixture_time+700u);
            r79_state.next_bomb+=350u;
        }
        tick_finale_barrage(&pool36,fixture_time,elapsed);
        CHECK(actual36.count==reference36.count && actual36.warnings==reference36.warnings);
        CHECK(last_spell.rings==r79_state.rings && last_spell.bombs==r79_state.bombs);
        CHECK(last_spell.next_ring==r79_state.next_ring && last_spell.next_bomb==r79_state.next_bomb);
        if (elapsed%31==0) {
            const unsigned before=actual36.count,warnings=actual36.warnings;
            tick_finale_barrage(&pool36,fixture_time,elapsed);
            CHECK(before==actual36.count && warnings==actual36.warnings);
        }
    }
    for (unsigned i=0;i<actual36.count;++i) {
        const Emission36 *a=&actual36.shots[i],*b=&reference36.shots[i];
        CHECK(a->at==b->at && a->type==b->type && a->at<from+30000);
        same3(a->pos,b->pos);same3(a->dir,b->dir);
    }
    unsigned launched=0;
    for(unsigned i=0;i<actual36.warnings;++i) {
        const Warning36 *a=&actual36.marks[i],*b=&reference36.marks[i];
        CHECK(a->at==b->at && a->scale==b->scale && a->scale==3.f && a->removed==b->removed);
        same3(a->pos,b->pos);
        if (a->removed) {CHECK(a->removed>=a->at+1500 && a->removed<=a->at+1750);++launched;}
    }
#if PATCHOULI_PLAYER
    CHECK(!warning_logs && !firing_logs && !landing_logs && !impact_logs);
#else
    CHECK(warning_logs==actual36.warnings && firing_logs==launched);
#endif
    if (step==1) {
        CHECK(last_spell.rings==70 && last_spell.bombs==28);
        CHECK(launched==27*(n?n:1) && actual36.impacts==launched*(n>2?8:10));
        CHECK(actual36.marks[0].at==from+540 && actual36.marks[0].removed==from+2040);
        CHECK(actual36.warnings==28*(n?n:1) && actual36.count-actual36.impacts==8512);
        for(unsigned i=0;i<actual36.warnings;++i) {
            unsigned batch=i/(n?n:1);
            CHECK(actual36.marks[i].at==from+540+1050*batch);
            CHECK(actual36.marks[i].removed==(batch<27?from+2040+1050*batch:0));
        }
    }
    fixture_time=from+30000;
    tick_finale_barrage(&pool36,fixture_time,30000);
    expire_finale_bombs(fixture_time,true);
#if PATCHOULI_PLAYER
    CHECK(actual36.count==reference36.count && !pending_marks36());
    for (unsigned i=0;i<actual36.warnings;++i) {
        const ULONGLONG expected=reference36.marks[i].removed;
        CHECK(actual36.marks[i].removed==(expected ? expected : fixture_time));
    }
#else
    CHECK(actual36.count==reference36.count && abandoned36==actual36.warnings-launched);
#endif
    for (unsigned i=0;i<objects36;++i) CHECK(!alive36[i]);
    ++replays36;
    printf("Model6 n=%u step=%u variable=%u seed=%llu rings=%u ring_shots=%u batches=%u warnings=%u launched=%u bombs=%u canceled=%u\n",
        n,step,variable,(unsigned long long)from,last_spell.rings,actual36.count-actual36.impacts,last_spell.bombs,
#if PATCHOULI_PLAYER
        actual36.warnings,launched,actual36.impacts,actual36.warnings-launched);
#else
        actual36.warnings,launched,actual36.impacts,abandoned36);
#endif
}

static FinaleHit accepted36(void)
{
    return (FinaleHit){.kind=0,.dealer=43,.attacker=43,.creditor=7,.direction={0,0,-1},.hit_offset={11,-5,8}};
}
static void start36(bool target)
{
    setup36();
    memcpy(actual[0],(float[3]){11,-5,18.2f},12);locate(0);
    memcpy(actual[1],(float[3]){70,24,-4.3f},12);
    boss.has_target=target;
    if (!target) {observed_players[0]=0;boss.target=INVALID_ENTITY;}
    CHECK(begin_last_spell(accepted36(),fixture_time));
    CHECK(health_writes36==1 && !begin_last_spell(accepted36(),fixture_time));
    CHECK(!boss.preparing_bolt && !boss.casting && !boss.waves_remaining && !boss.shield);
    CHECK(!last_spell.rings && last_spell.waiting_target!=target && health_writes36==1);
    if (target) CHECK_CLOSE(last_spell.floor[2],-4.3f);
    tick_last_spell(fixture_time);
}
static void advance36(unsigned ms)
{
    fixture_time+=ms;
    uint32_t index;CHECK(native_index((uint8_t *)&motion+0x48a0,42,&index));
    if (motion.count && index<motion.count) move_object(&motion,index,ms*.001f,0,0,0);
    apply_flight_root(90);
    tick_last_spell(fixture_time);
}
static void landing36(void)
{
    start36(true);
    const ULONGLONG predicted=last_spell.descend_until;
    /* Neither a timer nor a written source row is a measured landing.
     * Hold animation at spawn for longer than the predicted descent. */
    drop_root36=true;
    for (unsigned f=0;f<90;++f) {
        if (f==20) locate(1);
        if (f==40) {motion.count=0;}
        if (f==45) {motion.count=2;locate(0);}
        advance36(50);
        CHECK(!actual36.count && !anchor_count36 && !landed_state36() && !actual36.warnings);
    }
    CHECK(fixture_time>predicted && last_spell.descend_until && !last_finale_shared_stage);
    drop_root36=false;
    for(unsigned f=0;f<40 && last_spell.descend_until;++f) advance36(50);
    CHECK(!last_spell.descend_until && landed_state36()==1 && last_spell.start==fixture_time);
    CHECK(last_spell.next_ring==fixture_time+370 && last_spell.next_bomb==fixture_time+540);
    CHECK(last_finale_shared_stage==1 && anchor_count36==1);
    same3(actual[0],(float[3]){11,-5,-3.95f});
    same3(actual[0],last_spell.anchor);
    float point[3];
    memcpy(point,sources,12);same3(point,actual[0]);memcpy(point,positions,12);same3(point,actual[0]);
    same3(center36,(float[3]){11,-5,-3.58f});
    sync_flight_height(fixture_time);
    FlightSnapshot packet;CHECK(share_size==sizeof packet);memcpy(&packet,share_bytes,sizeof packet);
    same3(packet.position,actual[0]);CHECK_CLOSE(packet.target_z,actual[0][2]);
    for(unsigned i=0;i<3;++i) advance36(100);
    advance36(69);CHECK(!actual36.count);advance36(1);
    CHECK(actual36.count==122 && actual36.shots[0].at==last_spell.start+370);
    same3(actual36.shots[0].pos,(float[3]){11,-5,-3.94f});
    advance36(100);advance36(70);
    CHECK(actual36.warnings==1 && !actual36.impacts);
    const ULONGLONG launch=fixture_time+1500;
    while(fixture_time<launch-10) {advance36(10);CHECK(!actual36.impacts);}
    advance36(10);CHECK(actual36.impacts==10 && actual36.marks[0].removed==fixture_time);
    moon_impact(NULL,&(HfExplosionEvent){.source=42,.owner=42,.type=201,.position={10,11,0}},NULL);
#if PATCHOULI_PLAYER
    CHECK(!impact_logs && actual36.impacts==10 && actual36.marks[0].removed==fixture_time);
#else
    CHECK(impact_logs==1 && last_spell.impacts==1 && last_spell.fired_points==1);
#endif
    const unsigned rings=last_spell.rings;
    /* Intentionally keep the root away after landing. No firing aloft. */
    drop_root36=true;actual[0][2]=9;
    for(unsigned i=0;i<13;i++) advance36(50);
    CHECK(last_spell.rings==rings && landed_state36()==1);
    drop_root36=false;
    for(unsigned i=0;i<8;i++) advance36(50);
    CHECK(last_spell.rings==rings+1 && landed_state36()==1);
    CHECK(!dead_writes36);
    start36(false);
    for(unsigned i=0;i<80;++i) {fixture_time+=50;tick_last_spell(fixture_time);}
    CHECK(last_spell.waiting_target && !last_spell.rings && !last_spell.bombs && !landed_state36());
    observed_players[0]=43;fixture_time+=100;tick_last_spell(fixture_time);CHECK(!last_spell.waiting_target);
    for(unsigned i=0;i<95 && !landed_state36();++i) advance36(50);
    CHECK(landed_state36()==1 && !last_spell.rings);
    same3(actual[0],(float[3]){11,-5,-3.95f});
    puts("PASS rc36 landing: target reacquisition, 22.15 m descent, gravity, animation rollback, moved rows, root/source/result, actual flight snapshot, one timer and fixed XY");
}
static void guard36(void)
{
    for(unsigned change=1;change<=3;++change) {
        start36(true);mutation=change;
        move_object(&motion,0,.01f,0,0,0);
        CHECK(!finale_committed.sequence);
        apply_flight_root(90);CHECK(!root_calls);
    }
    start36(true);fixture_time+=251;
    move_object(&motion,0,.016f,0,0,0);
    CHECK(!finale_committed.sequence);
    start36(true);memcpy(records+0x3c,&(int32_t){0},4);
    move_object(&motion,0,.012f,0,0,0);CHECK(!finale_committed.sequence);
    start36(true);sources[0x1c]=3;
    move_object(&motion,0,.012f,0,0,0);CHECK(!finale_committed.sequence);
    start36(true);BossMotionBinding b;CHECK(finale_motion_begin(&motion,0,.016f,&b));
    void *ro=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);CHECK(ro);
    memcpy(ro,positions,sizeof positions);motion.positions=ro;
    CHECK(finale_motion_begin(&motion,0,.016f,&b));DWORD old;
    CHECK(VirtualProtect(ro,4096,PAGE_READONLY,&old));finale_motion_commit(&b,&motion,0);
    CHECK(!finale_committed.sequence);motion.positions=positions;CHECK(VirtualFree(ro,0,MEM_RELEASE));
    landed36(50000);authority=0;tick_finale_barrage(&pool36,50600,600);
    authority=1;core.world_count=0;tick_finale_barrage(&pool36,50600,600);
    core.world_count=1;++combat_epoch;tick_finale_barrage(&pool36,50600,600);
    CHECK(!actual36.count && !actual36.warnings && !health_writes36 && !dead_writes36);
    landed36(50000);interrupt36=true;tick_finale_barrage(&pool36,50600,600);
    CHECK(actual36.count==1 && !actual36.warnings && !dead_writes36);
    landed36(50000);fixture_time=50540;tick_finale_barrage(&pool36,fixture_time,540);
    last_spell.next_ring=54000;interrupt36=true;fixture_time=52040;
    tick_finale_barrage(&pool36,fixture_time,2040);
    CHECK(actual36.impacts==1);
    const unsigned before=actual36.count;moon_bombardment(&pool36,targets[0].foot,1,false);CHECK(actual36.count==before);
    setup36();moon_bombardment(&pool36,targets[0].foot,1,false);CHECK(actual36.count==5);
    start36(true);
    for(unsigned i=0;i<115 && !landed_state36();++i) {
        fixture_time+=50;move_object(&motion,0,.05f,0,0,0);tick_last_spell(fixture_time);
    }
    CHECK(landed_state36()==1 && anchor_count36==1);
    puts("PASS rc36 binding: reentrant changes, readonly, expired, attached, wrong mode/epoch/world, client and authority loss rejected");
}
static void timing36(void)
{
    landed36(40000);
    for(unsigned i=0;i<3;i++) {
        fixture_time=40540u+1050u*i;tick_finale_barrage(&pool36,fixture_time,fixture_time-40000);
    }
    CHECK(actual36.warnings==3 && !actual36.impacts);
    fixture_time=44000;tick_finale_barrage(&pool36,fixture_time,4000);
#if PATCHOULI_PLAYER
    CHECK(actual36.warnings==4 && pending_marks36()==2 && !actual36.impacts && actual36.marks[0].removed==42640 && actual36.marks[1].removed==44000);
#else
    CHECK(actual36.warnings==4 && abandoned36==2 && !actual36.impacts);
#endif
    const unsigned count=actual36.count;tick_finale_barrage(&pool36,fixture_time,4000);
    CHECK(actual36.count==count && actual36.warnings==4);
    fixture_time=44140;tick_finale_barrage(&pool36,fixture_time,4140);
    CHECK(actual36.impacts==10 && actual36.marks[2].removed==fixture_time);
    fixture_time=49000;tick_finale_barrage(&pool36,fixture_time,9000);
#if PATCHOULI_PLAYER
    CHECK(actual36.impacts==10 && actual36.warnings==5 && pending_marks36()==1 && actual36.marks[3].removed==49000);
#else
    CHECK(actual36.impacts==10 && actual36.warnings==5 && abandoned36==3);
#endif
    landed36(40000);missing_marker36=true;
    fixture_time=40540;tick_finale_barrage(&pool36,fixture_time,540);
#if PATCHOULI_PLAYER
    CHECK(!actual36.warnings && !pending_marks36() && !actual36.impacts);
#else
    CHECK(!actual36.warnings && abandoned36==1);
#endif
    missing_marker36=false;fixture_time=42040;tick_finale_barrage(&pool36,fixture_time,2040);
    CHECK(actual36.warnings==1 && !actual36.impacts);
    alive36[0]=false;fixture_time=43540;tick_finale_barrage(&pool36,fixture_time,3540);
#if PATCHOULI_PLAYER
    CHECK(!actual36.impacts && pending_marks36()==1 && !alive36[0]);
#else
    CHECK(!actual36.impacts && abandoned36==2);
#endif
    landed36(40000);fixture_time=40540;tick_finale_barrage(&pool36,fixture_time,540);
    impact_rounds_ready=false;fixture_time=42040;tick_finale_barrage(&pool36,fixture_time,2040);
#if PATCHOULI_PLAYER
    CHECK(!actual36.impacts && pending_marks36()==1 && actual36.marks[0].removed==fixture_time);
#else
    CHECK(!actual36.impacts && abandoned36==1);
#endif
    clear_finale_visuals();
    for(unsigned i=0;i<objects36;++i) CHECK(!alive36[i]);
    CHECK(!dead_writes36);
    puts("PASS rc36 timing: stalls skip expired groups, one current group, no catch-up, no invisible launch, clean abort");
}

static void net36(void)
{
    const ULONGLONG base=UINT64_C(0xfffffa00);
    landed36(base);
    fixture_time=base+540;
    share_error=1;tick_finale_barrage(&pool36,fixture_time,540);
    CHECK(actual36.warnings==1 && !sizes36[0]);
    share_error=0;next_shared_retry=0;
    for(int n=0;n<4 && !sizes36[0];++n) {
        fixture_time+=100;retry_encounter_rows(fixture_time);
    }
    CHECK(sizes36[0]==sizeof(FinaleWarningNet)*3 && sizes36[0]<=HF_SHARE_VALUE_MAX);
    FinaleWarningNet original[3];
    memcpy(original,rows36[0],sizeof original);
    CHECK(original[0].serial==1 && original[0].clock==(uint32_t)(base+2040));
    const unsigned shots=actual36.count;
    /* Simulate a new guest. Host and guest handles are deliberately distinct. */
    authority=0;memset(mission+0x14,0,4);finale_lock=0;last_spell=(LastSpell){0};
    memset(finale_warning_seen,0,sizeof finale_warning_seen);
    fixture_time=base+740;sync_finale_bombs(fixture_time);
    CHECK(actual36.warnings==2 && last_spell.barrage[0].due==base+2040);
    same3(actual36.marks[1].pos,actual36.marks[0].pos);
    CHECK(actual36.marks[1].scale==3);
    for (int i=0;i<5;++i) sync_finale_bombs(fixture_time+i);
    CHECK(actual36.warnings==2 && actual36.count==shots);
    fixture_time=base+2040;sync_finale_bombs(fixture_time);
    CHECK(!last_spell.barrage[0].due && actual36.marks[1].removed==fixture_time);
    fixture_time=base+2050;sync_finale_bombs(fixture_time);
    CHECK(actual36.warnings==2 && actual36.count==shots);
    FinaleWarningNet update[3]={0};update[0]=original[0];
    update[0].serial=25;update[0].clock=(uint32_t)(fixture_time+300);
    memcpy(rows36[0],update,sizeof update);
    sync_finale_bombs(fixture_time);CHECK(actual36.warnings==3);
    memcpy(rows36[0],original,sizeof original);
    sync_finale_bombs(fixture_time+100);CHECK(last_spell.barrage[0].serial==25);
    update[0].serial|=0x80000000u;memcpy(rows36[0],update,sizeof update);
    fixture_time+=125;sync_finale_bombs(fixture_time);CHECK(!last_spell.barrage[0].due);
    update[0].serial=25;memcpy(rows36[0],update,sizeof update);
    sync_finale_bombs(fixture_time);CHECK(!last_spell.barrage[0].due);
    update[0].serial=33;update[0].point[1]=NAN;memcpy(rows36[0],update,sizeof update);
    sync_finale_bombs(fixture_time);CHECK(!last_spell.barrage[0].due);
    update[0].point[1]=3;update[0].clock=(uint32_t)fixture_time+3000;memcpy(rows36[0],update,sizeof update);
    sync_finale_bombs(fixture_time);CHECK(!last_spell.barrage[0].due);
    update[0].clock=(uint32_t)fixture_time+900;memcpy(rows36[0],update,sizeof update);
    combat_clock_valid=false;sync_finale_bombs(fixture_time);CHECK(!last_spell.barrage[0].due);
    combat_clock_valid=true;
    FinaleSync stage={.stage=1,.host_tick=(uint32_t)base,.floor={-13,81,3.22f}};
    share_size=sizeof stage;memcpy(share_bytes,&stage,sizeof stage);sync_finale(fixture_time);
    CHECK(last_circle && last_spell.barrage[0].due && remote_finale_stage==1);
    fixture_time=base+30020;
    sync_finale(fixture_time);CHECK(!last_circle && !last_spell.barrage[0].due);
    sync_finale(fixture_time+10);CHECK(!last_circle && !last_spell.barrage[0].due);
    stage.stage=4;memcpy(share_bytes,&stage,sizeof stage);sync_finale(fixture_time);
    CHECK(!last_circle && !last_spell.barrage[0].due && remote_finale_stage==4);
    stage.stage=1;memcpy(share_bytes,&stage,sizeof stage);sync_finale(fixture_time);
    CHECK(!last_circle && !last_spell.barrage[0].due && remote_finale_stage==4);
    CHECK(actual36.count==shots);
    puts("PASS rc36 network: 200 ms late join across clock wrap, failed row retry, stale/duplicate/expired marks, cancellation, stage skip, no guest projectiles");
}
static void finish36(void)
{
    start36(true);
    for(unsigned i=0;i<110 && !landed_state36();++i) advance36(50);
    CHECK(landed_state36()==1);
    const ULONGLONG zero=last_spell.start;
    for (unsigned i=0;i<599;++i) advance36(50);
    CHECK(!last_spell.pulse_sent && !dead_writes36);
    const unsigned shots=actual36.count;
    advance36(50);
    CHECK(last_spell.pulse_sent && last_spell.pulse_at==zero+30000 && last_finale_shared_stage==2);
    CHECK(!last_circle && !dead_writes36);
    for (unsigned i=0;i<FINALE_BOMB_LIMIT;++i) CHECK(!last_spell.barrage[i].due);
    for (unsigned i=0;i<41;++i) advance36(50);
    CHECK(!last_spell.flash_sent && !last_spell.blind_sent);
    advance36(50);CHECK(last_spell.flash_sent && !last_spell.blind_sent);
    for (unsigned i=0;i<10;++i) advance36(50);
    CHECK(last_spell.blind_sent && !last_spell.finishing && !dead_writes36);
    for(unsigned i=0;i<64;++i) advance36(50);
    CHECK(last_spell.finishing && !finale_lock && dead_writes36==1 && actual36.count==shots);
    tick_last_spell(fixture_time);
    CHECK(dead_writes36==1 && health_writes36==1 && !encounter_over);
    ++combat_epoch;fixture_time+=500;tick_last_spell(fixture_time);
    CHECK(dead_writes36==1 && !encounter_over);
    puts("PASS rc36 finish: 30s boundary, cleanup, pulse, fallback, blind, replay once, no invented death or stale completion");
}
int main(void)
{
    const unsigned players[]={0,1,2,3,4,8};
    for(unsigned i=0;i<6;++i) {
        compare36(players[i],1,10000u+i*127u,false);
        compare36(players[i],16,UINT64_C(0xfffffb00)+i*355u,false);
        compare36(players[i],33,137777u+i*507u,false);
        compare36(players[i],0,200000u+i*432u,false);
    }
    compare36(0,16,517331u,true);
    compare36(0,0,4294997753ull,true);
    CHECK(replays36==26);
    puts("PASS Model6 1050ms: 26 complete traces, point/marker/shot time, origins, directions, types, count, target changes and rollover");
    landing36();guard36();timing36();net36();finish36();
    return 0;
}
