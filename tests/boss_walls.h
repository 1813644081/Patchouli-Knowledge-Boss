static void path_tick(unsigned ms)
{
    CHECK(!wall); /* The native double will happily move through a wall. */
    const float dt=ms*.001f;
    float old[3];memcpy(old,actual[0],12);
    path_advance();steer_boss(actual[0],dt);
    move_object(&motion,0,dt,0,0,0);apply_flight_root(90);fixture_time+=ms;
    CHECK(horizontal_range(old,actual[0])<=4*dt+.0002f);
    CHECK(fabsf(actual[0][2]-old[2])<=8*dt+.0002f);
    CHECK(encounter_point_valid(actual[0]));
    for (unsigned i=0;i<boxes;++i) {
        const WallBox *w=box+i;
        if (actual[0][2]+2.65f<=w->lo[2] || actual[0][2]>=w->hi[2]) continue;
        float dist2=0;
        for (unsigned a=0;a<2;++a) {
            const float gap=actual[0][a]-clampf(actual[0][a],w->lo[a],w->hi[a]);
            dist2+=gap*gap;
        }
        if (dist2<.54f*.54f)
            fprintf(stderr,"overlap: t=%llu xyz=%.3f %.3f %.3f box=%u step=%u\n",fixture_time,actual[0][0],actual[0][1],actual[0][2],i,ms);
        CHECK(dist2>=.54f*.54f);
    }
}
static void test_boss_corners(unsigned ms)
{
    /* A single side grazes the corner. A center ray alone can pass. */
    reset();delayed_path=true;
    box[boxes++]=(WallBox){{5,.36f,-1},{8,5,25}};
    for (unsigned t=0;t<10500;t+=ms) path_tick(ms);
    CHECK(actual[0][0]>10);

    /* L-shaped building and a gap between two building faces. */
    reset();delayed_path=true;
    box[boxes++]=(WallBox){{7,-3,-1},{7.15f,5,27}};
    box[boxes++]=(WallBox){{3,4.85f,-1},{7,5,27}};
    for (unsigned t=0;t<18000;t+=ms) path_tick(ms);
    printf("L wall %ums end %.3f,%.3f queries %u\n",ms,actual[0][0],actual[0][1],path_count);
    CHECK(actual[0][0]>9);
    reset();delayed_path=true;
    box[boxes++]=(WallBox){{4,-10,-1},{10,-1,30}};
    box[boxes++]=(WallBox){{4,1,-1},{10,10,30}};
    for (unsigned t=0;t<6500;t+=ms) path_tick(ms);
    CHECK(actual[0][0]>15);

    /* Ascending past an eave must find a clear direction first. */
    reset();delayed_path=true;boss.phase=3;
    box[boxes++]=(WallBox){{-5,-5,12},{6,5,12.18f}};
    for (unsigned t=0;t<14500;t+=ms) path_tick(ms);
    printf("Eave %ums end %.3f,%.3f,%.3f queries %u\n",ms,actual[0][0],actual[0][1],actual[0][2],path_count);
    CHECK_CLOSE(actual[0][2],50);
    /* A moving target and an oblique approach, with a full-height building. */
    reset();delayed_path=true;boss.hover_target[1]=18;
    box[boxes++]=(WallBox){{7,-1,-20},{12,5,65}};
    for (unsigned t=0;t<14500;t+=ms) {
        boss.hover_target[1]=18+2*sinf(.002f*t);
        path_tick(ms);
    }
    CHECK(actual[0][0]>12);
}
static void test_oblique_paths(void)
{
    unsigned passes=0;
    for (unsigned i=0;i<96;++i) {
        reset();delayed_path=true;
        const float y=-17+34*(float)(i%24)/23;
        boss.hover_target[1]=y;
        const float x=5+(i*7%13)*.4f;
        const float corner=x*y/45+((int)(i%9)-4)*.18f;
        const float z=i<24?0:i<48?4:i<72?-2:9;
        boss.hover_target[2]=z;
        box[boxes++]=(WallBox){{x,corner-3,-5},{x+.12f,corner+3,40}};
        if (i>=72) box[boxes++]=(WallBox){{x-3,corner-3,11},{x+.15f,corner+3,11.2f}};
        for (unsigned k=0;fixture_time<22000;++k) {
            const unsigned dt=8+((i+23*k)%37);
            path_tick(dt);
        }
        if (actual[0][0]>x+.8f) ++passes;
        else fprintf(stderr,"DELAY i=%u xyz=%.2f,%.2f,%.2f x=%.2f corner=%.2f turn=%u alt=%u queries=%u\n",i,actual[0][0],actual[0][1],actual[0][2],x,corner,motion_navigation.turn,motion_navigation.alternate,path_count);
    }
    printf("Oblique approaches passed %u/96, no overlap\n",passes);
    CHECK(passes==96);
    reset();delayed_path=true;
    for (unsigned k=0;k<360;++k) {
        boss.hover_target[2]=(k&1 ? 1 : -1)*.004f;
        path_tick(8);
    }
    printf("Height jitter: %.3fm, %u probes\n",actual[0][0],path_count);
    CHECK(actual[0][0]>9 && path_count<250);
}
static void test_boss_walls(void)
{
    test_oblique_paths();
    const unsigned steps[]={8,16,33,50,100};
    for (unsigned k=0;k<sizeof steps/sizeof *steps;++k) {
        const unsigned ms=steps[k];
        test_boss_corners(ms);
        reset();delayed_path=true;
        for (unsigned t=0;t<3000;t+=ms) path_tick(ms);
        const float travel=actual[0][0];
        CHECK(travel>10 && travel<=12.41f);
        const unsigned shots=path_count;
        reset();delayed_path=true;
        box[boxes++]=(WallBox){{6,-4,-50},{6.05f,4,100}};
        bool went_around=false;
        for (unsigned t=0;t<12000;t+=ms) {
            path_tick(ms);
            if (actual[0][0]>=5.8f && actual[0][0]<6.3f && fabsf(actual[0][1])>4.5f) went_around=true;
        }
        printf("step=%ums open=%.2fm/3s probes=%u wall end=%.2f,%.2f detour=%u\n",ms,travel,shots,actual[0][0],actual[0][1],went_around);
        CHECK(went_around && actual[0][0]>12);
        /* Return with no living target must not bypass the very same wall. */
        boss.has_target=false;boss.hover_anchor[2]=5;
        for (unsigned t=0;t<18000;t+=ms) path_tick(ms);
        CHECK(horizontal_range(actual[0],boss.hover_anchor)<2);
        reset();delayed_path=true;
        /* Top, middle and bottom of the body, including a side-only edge. */
        const float heights[]={5.02f,5.87f,6.78f,7.60f};
        for (unsigned i=0;i<4;++i) {
            reset();delayed_path=true;
            box[boxes++]=(WallBox){{4,-100,heights[i]},{4.06f,100,heights[i]+.24f}};
            for (unsigned t=0;t<5500;t+=ms) {path_tick(ms);CHECK(actual[0][0]<3.47f);}
        }
        reset();delayed_path=true;boss.phase=3;boss.casting=true;
        box[boxes++]=(WallBox){{-4,-4,12},{4,4,12.2f}};
        for (unsigned t=0;t<3000;t+=ms) {path_tick(ms);CHECK(actual[0][2]<9.4f);}
        CHECK_CLOSE(actual[0][0],0);CHECK_CLOSE(actual[0][1],0);
        boxes=0;
        for (unsigned t=0;t<7200;t+=ms) path_tick(ms);
        CHECK_CLOSE(actual[0][2],50);
        familiar_defeated=true;familiar_return_until=fixture_time+19000;boss.casting=false;boss.preparing_bolt=true;
        box[boxes++]=(WallBox){{-4,-4,18},{4,4,18.05f}};
        for (unsigned t=0;t<6000;t+=ms) {path_tick(ms);CHECK(actual[0][2]>18.05f);}
        boxes=0;
        for (unsigned t=0;t<7200;t+=ms) path_tick(ms);
        CHECK_CLOSE(actual[0][2],5);
    }
    puts("PASS swept walls: 5 frame intervals, open flight, thin wall detour and return, 4 body heights, roof and landing, resumed ascent/descent");
    reset();delayed_path=true;refuse_path=true;
    memcpy(records,&(float){4},4);boss.phase=3;
    for (unsigned k=0;k<100;++k) path_tick(16);
    CHECK_CLOSE(actual[0][0],0);CHECK_CLOSE(actual[0][1],0);CHECK_CLOSE(actual[0][2],5);
    refuse_path=false;drop_path=true;
    for (unsigned k=0;k<100;++k) path_tick(16);
    CHECK_CLOSE(actual[0][0],0);CHECK_CLOSE(actual[0][1],0);CHECK_CLOSE(actual[0][2],5);
    drop_path=false;
    for (unsigned k=0;k<180;++k) path_tick(16);
    CHECK(actual[0][2]>7);
    reset();wall=true;boss.phase=3;frame();
    CHECK_CLOSE(actual[0][0],0);CHECK_CLOSE(actual[0][2],5); /* no diagonal shortcut */
    reset();frame();const float previous=actual[0][0];
    move_object(&motion,0,.1f,0,0,0);apply_flight_root(90);CHECK_CLOSE(actual[0][0],previous);
    puts("PASS blocked inputs: no forward drift from old velocity, failed spawn or vanished tickets, automatic restart and no stale step replay");
}
