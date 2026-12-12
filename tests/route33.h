static void test_route33(void)
{
    prepare32();ray_behavior=2;
    next32(1);CHECK(!requests && flight.sweep.status==NAV_PENDING);
    fixture_time+=450;tick_familiar_flight(fixture_time);
    CHECK(!requests && flight.sweep.status==NAV_IDLE && flight.attempt==1);
    prepare32();ray_behavior=1;
    next32(1);next32(200);CHECK(requests==0 && flight.attempt>=1);
    ray_behavior=2;next32(450);CHECK(requests==0);
    ray_behavior=0;next32(500);next32(110);CHECK(requests==1 && familiar_entity==43);
    memcpy(actual[1],(float[3]){61,0,11.5f},12);
    ray_behavior=1;
    for (int i=0;i<80;++i) {fixture_time+=20;tick_familiar_flight(fixture_time);}
    CHECK_CLOSE(actual[1][0],61);CHECK_CLOSE(actual[1][1],0);
    CHECK(flight.sign==-1 || flight.mode!=FLY_ORBIT);
    ray_behavior=0;
    for (int i=0;i<250;++i) {
        float p[3];memcpy(p,actual[1],12);
        fixture_time+=20;tick_familiar_flight(fixture_time);
        CHECK(hypotf(horizontal_range(p,actual[1]),p[2]-actual[1][2])<=.081f);
    }
    CHECK(fabsf(actual[1][1])>2.0f);
    flight.sweep.status=NAV_IDLE;flight.mode=FLY_ORBIT;flight.sign=1;
    float p[3],end[3];memcpy(p,actual[1],12);memcpy(end,p,12);end[0]+=2;
    CHECK(flight_begin(p,end,43,fixture_time));
    uint32_t ticket=flight.sweep.rays[2].ticket&(PROJECTILE_SLOTS-1);
    memcpy(pool33+PROJECTILE_TYPE+4*ticket,&(uint32_t){0},4);
    CHECK(flight_poll(fixture_time+10)==NAV_PENDING && flight_poll(fixture_time+500)==NAV_IDLE);
    CHECK(flight_begin(p,end,43,fixture_time+501));
    float lower[3];memcpy(lower,flight.sweep.rays[1].start,12);lower[0]+=.8f;
    CHECK(consume_collision_query(flight_blast,lower));
    CHECK(flight_poll(fixture_time+510)==NAV_BLOCKED);
    flight_detour(fixture_time+510);CHECK(flight.mode==FLY_LEFT && flight.low_only);
    flight_plan_segment(boss.hover_target,fixture_time,end);CHECK(end[1]>p[1]);
    flight.mode=FLY_WIDE_RIGHT;flight_detour(fixture_time+600);CHECK(flight.mode==FLY_RISE);
    flight_plan_segment(boss.hover_target,fixture_time,end);CHECK(end[2]>p[2]);
    flight.low_only=false;flight.mode=FLY_WIDE_RIGHT;
    flight_detour(fixture_time+700);CHECK(flight.mode==FLY_REVERSE);
    /* Real frame steps. A point still inside a segment must stay pending,
     * including vertical clearance and the longer spawn corridor. */
    for (unsigned i=0;i<4;++i) {
        const unsigned ms=((unsigned[]){16,33,67,100})[i];
        for (unsigned j=0;j<3;++j) {
            memcpy(end,p,12);end[j==1?2:0]+=j==2 ? 76.0f : 2.1f;
            const ULONGLONG begin=fixture_time+1000u;
            CHECK(flight_begin(p,end,43,begin));
            for (unsigned t=ms;t<1050;t+=ms) {
                const float travelled=t*.001f*flight_query_speed;
                for (unsigned k=0;k<FLIGHT_RAYS;++k) {
                    const MotionRay *r=&flight.sweep.rays[k];
                    const unsigned index=r->ticket&(PROJECTILE_SLOTS-1);
                    float point[3];
                    for (unsigned a=0;a<3;++a) point[a]=r->start[a]+flight.sweep.dir[a]*travelled;
                    memcpy(pool33+PROJECTILE_FLIGHT+index*PROJECTILE_FLIGHT_STRIDE,point,12);
                }
                const unsigned result=flight_poll(begin+t);
                if (travelled<flight.sweep.distance+.32f) CHECK(result==NAV_PENDING);
                else {CHECK(result==NAV_CLEAR);break;}
            }
            CHECK(flight.sweep.status==NAV_CLEAR);
        }
    }
    CHECK(flight_begin(p,end,43,fixture_time+701));++combat_epoch;
    CHECK(flight_poll(fixture_time+702)==NAV_IDLE);
    puts("PASS: blocked spawn, nine probes, closed hover, missing receipt, bounded motion, side route, low rise, tall reversal, stale epoch, 10-60 FPS sweeps");
}
