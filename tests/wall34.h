/* Exercise the real flight controller. Model constant probe travel, finite
 * and endless walls at x=60, lost tickets, target changes and recovery.
 * In particular a low frame rate can lose a probe beyond the requested
 * segment before the flight tick reads the pool. */
enum { TEST_OPEN, TEST_SHORT_WALL, TEST_LONG_WALL, TEST_REUSED_SLOT,
       TEST_MOVED_TARGET, TEST_LOST_PROBES, TEST_SCENARIOS };
static unsigned mode_audit;
static unsigned frames_audit, probes_audit, obstruct_audit, beyond_audit;
static ULONGLONG starts_audit[PROJECTILE_SLOTS];
static void audit_fire(void *pool,uint32_t type,const float *start,const float *direction,uint32_t entity,uint32_t a,uint64_t b)
{
    if(type!=flight_bolt) return;
    uint32_t ticket;memcpy(&ticket,(uint8_t *)pool+PROJECTILE_COUNTER,4);
    starts_audit[ticket&(PROJECTILE_SLOTS-1)]=fixture_time;
    ++probes_audit;sweep33(pool,type,start,direction,entity,a,b);
    const unsigned slot=ticket&(PROJECTILE_SLOTS-1);
    memcpy(pool33+PROJECTILE_FLIGHT+slot*PROJECTILE_FLIGHT_STRIDE,start,12);
}
static void audit_trace(void)
{
    FlightSweep *s=&flight.sweep;
    if(s->status!=NAV_PENDING || mode_audit==TEST_LOST_PROBES) return;
    for(unsigned k=0;k<FLIGHT_RAYS;++k) {
        MotionRay *r=&s->rays[k];
        if(r->state==2 || !r->tracked) continue;
        const unsigned slot=r->ticket&(PROJECTILE_SLOTS-1);
        uint16_t flags;
        memcpy(&flags,pool33+PROJECTILE_FLAGS+2*slot,2);
        if(!(flags&PROJECTILE_IN_FLIGHT)) continue;
        const float advance=(fixture_time-starts_audit[slot])*.001f*flight_query_speed;
        float t=INFINITY,point[3];
        if(fabsf(s->dir[0])>.0001f) t=(60-r->start[0])/s->dir[0];
        const bool wall=mode_audit==TEST_SHORT_WALL || mode_audit==TEST_LONG_WALL || mode_audit==TEST_REUSED_SLOT;
        const bool barrier=wall && t>=0 && t<=advance &&
              (mode_audit==TEST_LONG_WALL || fabsf(r->start[1]+t*s->dir[1])<5.0f);
        for(unsigned j=0;j<3;++j) point[j]=r->start[j]+s->dir[j]*(barrier ? t:advance);
        if(barrier) {
            ++obstruct_audit;CHECK(consume_collision_query(flight_blast,point));
            memcpy(pool33+PROJECTILE_FLAGS+2*slot,&(uint16_t){0},2);
            if(t>s->distance+.32f) ++beyond_audit;
        } else if (mode_audit==TEST_REUSED_SLOT && (r->ticket%53u)==3u) {
            memcpy(pool33+PROJECTILE_TYPE+4*slot,&(uint32_t){42},4);
        } else memcpy(pool33+PROJECTILE_FLIGHT+slot*PROJECTILE_FLIGHT_STRIDE,point,12);
    }
}
static void audit_route(unsigned dt,unsigned mode_select)
{
    prepare32();next32(1);CHECK(familiar_entity==43);
    float start[]={55,0,11.5f};
    memcpy(actual[1],start,12);
    memcpy(boss.hover_target,(float[3]){56,0,0},12);
    fire_projectile=audit_fire;mode_audit=mode_select;
    float max_side=0,travel=0,max_radius=0,recovered=0;
    if(mode_select==TEST_MOVED_TARGET) mode_audit=TEST_LONG_WALL;
    bool near_wall=false;
    for(unsigned elapsed=0;elapsed<90000;elapsed+=dt) {
        float prior[3];memcpy(prior,actual[1],12);
        if(mode_select>=TEST_MOVED_TARGET && elapsed>=30000) {
            mode_audit=TEST_OPEN;
            memcpy(boss.hover_target,(float[3]){92,20,1},12);
        }
        fixture_time+=dt;audit_trace();tick_familiar_flight(fixture_time);++frames_audit;
        float *next=actual[1];
        const float moved=hypotf(horizontal_range(prior,next),next[2]-prior[2]);
        CHECK(isfinite(moved) && moved<=4.0f*.001f*dt+.0001f);
        travel+=moved;
        if(next[0]>56.0f)near_wall=true;
        max_side=fmaxf(max_side,fabsf(next[1]));
        const float radius=horizontal_range(next,boss.hover_target);
        if(mode_select<TEST_MOVED_TARGET || elapsed<30000) {
            max_radius=fmaxf(max_radius,radius);
            CHECK(radius<=19.001f);
            if(mode_select==TEST_LOST_PROBES) CHECK(travel<.001f);
        } else if(elapsed>60000) {
            recovered+=moved;
            CHECK(radius<18.0f);
        }
        if(mode_audit!=TEST_OPEN && (prior[0]<60)!=(next[0]<60)) {
            const float cross=prior[1]+(60-prior[0])/(next[0]-prior[0])*(next[1]-prior[1]);
            CHECK(mode_audit!=TEST_LONG_WALL && fabsf(cross)>=5.0f);
        }
    }
    printf("frame_ms=%u scenario=%u path=%.2f lateral=%.2f radius=%.2f recovered=%.2f approach=%d\n",
        dt,mode_select,travel,max_side,max_radius,recovered,near_wall);
    if(mode_select>=TEST_MOVED_TARGET) CHECK(recovered>30.0f);
    CHECK(travel>15 && max_side>3.0f);
}
static void test_long_wall34(void)
{
    float end[3];
    prepare32();next32(1);
    memcpy(boss.hover_target,(float[3]){56,0,0},12);
    flight.mode=FLY_RISE;flight.sign=1;
    memcpy(flight.position,(float[3]){56,0,14.9f},12);
    CHECK(!flight_plan_segment(boss.hover_target,fixture_time,end));
    flight.position[2]=11.5f;
    CHECK(flight_plan_segment(boss.hover_target,fixture_time,end));
    flight.mode=FLY_REVERSE;flight.look[0]=1;flight.look[1]=0;
    flight.position[0]=88;
    CHECK(flight_plan_segment(boss.hover_target,fixture_time,end));
    flight.look[0]=-1;CHECK(!flight_plan_segment(boss.hover_target,fixture_time,end));
    const unsigned dt[]={16,33,67,100};
    for(unsigned i=0;i<4;++i)for(unsigned mode=0;mode<TEST_SCENARIOS;++mode)audit_route(dt[i],mode);
    CHECK(obstruct_audit>0 && beyond_audit>0);
    printf("PASS rc34: 24x90s wall, corridor, stale tickets and recovery, frames=%u probes=%u contacts=%u beyond=%u\n",
        frames_audit,probes_audit,obstruct_audit,beyond_audit);
}
