/* rc.34's setter fixture turned a queued local write directly into a world
 * position. Here the world remains stationary until UpdateUnit. The engine
 * then overwrites it again during native movement and animation. */
static float staged35[3],spawn35[3];
static unsigned scene_updates35,local_writes35;
static bool ignore35;
static void stage35(uint32_t u,int32_t n,const float *v)
{
    CHECK(u==91);
    if (n==0) {memcpy(staged35,v,12);++local_writes35;}
}
static void update35(void *w,void *o)
{
    CHECK(w==mission && o==objects[1]);
    ++scene_updates35;
    if (!ignore35) memcpy(actual[1],staged35,12);
}
static void overwrite35(void *w,float dt)
{
    CHECK(w==mission);
    memcpy(staged35,spawn35,12);memcpy(actual[1],spawn35,12);
}
static void rotation35(uint32_t u,int32_t n,const float *v) {CHECK(u==91);}
static void test_root35(void)
{
    prepare32();next32(1);CHECK(familiar_entity==43 && familiar_unit==91);
    memcpy(objects[1]+8,&(uint32_t){91},4);
    memcpy(spawn35,(float[3]){55,0,11.5f},12);memcpy(actual[1],spawn35,12);
    memcpy(boss.hover_target,(float[3]){56,0,0},12);
    set_local_position=stage35;set_local_rotation=rotation35;
    original_update_unit=update35;original_world_animations=overwrite35;
    local_writes35=scene_updates35=0;ignore35=false;
    /* The production pose normally reads the clip file. Use valid identities. */
    for (unsigned j=0;j<KOAKUMA_JOINT_COUNT;++j) {
        koakuma_nodes[j]=j+1;
        for (unsigned k=0;k<3;++k) for (unsigned t=0;t<LOCAL_SAMPLES;++t)
            koakuma_animation[k][t][j][0]=koakuma_animation[k][t][j][4]=koakuma_animation[k][t][j][8]=1;
    }
    uint8_t row[24];memcpy(row,descriptors[1],24);motion_descriptors[1]=row;
    motion_buckets[43%8][0]=43;motion_buckets[43%8][1]=1;
    int32_t parent=-1;memcpy(records+0x84+0x3c,&parent,4);
    float *src=(float *)(sources+0x2c),*dst=(float *)(positions+0xa4);
    memcpy(src,spawn35,12);memcpy(dst,spawn35,12);
    memcpy(sources+0x2c+0x1c,&(uint32_t){4},4);
    float travel=0;
    for (unsigned tick=0;tick<450;++tick) {
        float prev[3];memcpy(prev,actual[1],12);
        fixture_time+=20;tick_familiar_flight(fixture_time);
        CHECK(familiar_root_active && scene_updates35);
        /* A native vertical step must not leave the body falling while
         * the planner and the visual move sideways. */
        dst[2]-=.053f;
        move_object(&motion,1,.02f,0,0,0);
        CHECK(!memcmp(src,flight.position,12) && !memcmp(dst,src,12));
        world_animations(mission,.02f);
        CHECK(!memcmp(actual[1],flight.position,12));
        float step=familiar_distance(prev,actual[1]);
        CHECK(step<.0802f);travel+=step;
        if (tick==220) {hp32(11000,0);next32(1);CHECK(familiar_stage==2);}
    }
    CHECK(travel>8 && scene_updates35>=900 && local_writes35>=900);
#if !PATCHOULI_PLAYER
    CHECK(!flight.rebases);
#endif
    float keep[3];memcpy(keep,actual[1],12);
    /* The copied component descriptor may differ in address. Nothing may
     * apply to a stale, linked, moved, dead or authority-lost row. */
    src[0]+=.11f;float x=src[0];
    #define NO_COMMIT35() do {move_object(&motion,1,.02f,0,0,0);CHECK_CLOSE(src[0],x);} while (0)
    row[16]++;NO_COMMIT35();row[16]--;
    row[20]=0;NO_COMMIT35();row[20]=1;
    sources[0x2c+0x1c]=3;NO_COMMIT35();sources[0x2c+0x1c]=4;
    dst[2]-=2.0f;NO_COMMIT35();dst[2]+=2.0f;
    records[0x84+0x3c]=1;NO_COMMIT35();memcpy(records+0x84+0x3c,&parent,4);
    motion_buckets[43%8][1]=0;NO_COMMIT35();motion_buckets[43%8][1]=1;
    companion_authority=0;NO_COMMIT35();companion_authority=1;
    ++familiar_life.generation;NO_COMMIT35();--familiar_life.generation;
    ++combat_epoch;NO_COMMIT35();--combat_epoch;
    familiar_life.death_confirmed=true;NO_COMMIT35();familiar_life.death_confirmed=false;
    fixture_time+=181;NO_COMMIT35();
    #undef NO_COMMIT35
    /* No motion record: the world update alone must commit the step.
     * Simulate a renderer silently dropping writes for two seconds. */
    motion_descriptors[1]=NULL;ignore35=true;
    for (unsigned i=0;i<100;++i) {
        fixture_time+=20;tick_familiar_flight(fixture_time);
        CHECK(familiar_distance(flight.position,keep)<.081f);
    }
#if !PATCHOULI_PLAYER
    CHECK(flight.rebases>0 && flight.unconfirmed>0);
#endif
    ignore35=false;
    for (unsigned i=0;i<80;++i) {fixture_time+=20;tick_familiar_flight(fixture_time);}
    CHECK(familiar_distance(actual[1],keep)>.1f);
    companion_authority=0;fixture_time+=20;tick_familiar_flight(fixture_time);
    CHECK(!familiar_root_active && !familiar_apply_root(91,objects[1]));
    companion_authority=1;
    original_update_unit=NULL;original_world_animations=NULL;set_local_rotation=NULL;set_local_position=pos32;
    memset(objects[1]+8,0,4);
    printf("PASS rc35 root: 450 queued poses, post-animation rollback, stale rows, missing motion, rejected writes, authority and stage 2, travel %.2f\n",travel);
}
