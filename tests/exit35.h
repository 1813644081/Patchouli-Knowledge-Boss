/* A real actor belongs to the live generation. Only the separate, purely
 * graphical unit gets the frozen 47-joint pose and the contracting scale. */
static unsigned disabled35,echoes35,echo_hides35,body_hides35,echo_frames35,echo_joints35,echo_destroy35;
static uint8_t echo_table35[0x1c0],recycled35[32];
static bool echo_missing35,echo_reuse35;
static float echo_scale35,echo_pos35[3],joint35[3];
static void *exit_object35(uint32_t u)
{return u==92 && echo_reuse35 ? recycled35 : object32(u);}
static uint64_t exit_type35(uint32_t u)
{return u==92 ? familiar_exit_resource : unit_type32(u);}
static uint8_t exit_available35(uint64_t type,uint64_t n)
{return type==UNIT_RESOURCE_TYPE && (n==familiar_unit_resource || (n==familiar_exit_resource && !echo_missing35));}
static void *echo_spawn35(void *w,const uint64_t *res,const uint64_t *name,const float *pose,uint32_t a,uint64_t b,uint8_t c,uint64_t d)
{
    CHECK(*res==familiar_exit_resource && *res!=familiar_unit_resource && w==mission);
    CHECK_CLOSE(pose[12],45);CHECK_CLOSE(pose[14],0);
    ++echoes35;return objects[2];
}
static void echo_destroyed35(void *w,void *obj)
{CHECK(obj==objects[2] && w==mission);++echo_destroy35;}
static void echo_hide35(uint32_t u,uint8_t show,uint8_t recursive)
{
    CHECK(!show && (u==91 || u==92));
    if(u==91)++body_hides35;else ++echo_hides35;
}
static void echo_scale_call35(uint32_t u,int32_t n,const float *v)
{
    if(u==91) {scale32(u,n,v);return;}
    CHECK(u==92 && (n==0 || n==96) && v[0]==v[1] && v[1]==v[2]);
    if(n==96) {CHECK(v[0]<.001f);return;}
    CHECK(v[0]>0 && v[0]<=1);echo_scale35=v[0];
}
static void echo_rot35(uint32_t u,int32_t n,const float *v)
{CHECK(u==92 && n>=0 && n<100 && n!=96 && isfinite(v[3]));}
static void echo_local35(uint32_t u,int32_t n,const float *p)
{
    CHECK(u==92 && n>=0 && n<100 && n!=96);
    if(!n) {memcpy(echo_pos35,p,12);return;}
    if(n==1) {
        if (!echo_frames35) memcpy(joint35,p,12);
        else CHECK(!memcmp(p,joint35,12));
    }
    ++echo_joints35;
}
static void echo_update35(void *w,void *object)
{CHECK(w==mission && object==objects[2] && echo_joints35==KOAKUMA_JOINT_COUNT);echo_joints35=0;++echo_frames35;}
static void disable35(const uint32_t *ids,uint32_t count,int on)
{
    if (on) {enable32(ids,count,1);return;}
    if (count==6) return; /* Truncated native list in physics32. */
    CHECK(count==56);
    for (unsigned i=0;i<count;++i) CHECK(ids[i]==actor_base+i);
    ++disabled35;
}
static void echo_setup35(void)
{
    prepare32();
    enable_unit_actors=disable35;disabled35=0;
    echoes35=echo_destroy35=echo_frames35=body_hides35=echo_hides35=echo_joints35=0;
    echo_missing35=echo_reuse35=false;echo_scale35=0;
    memset(metric_visuals,0,sizeof metric_visuals);PW_DEV(metric_visual_live=0);
    memcpy(objects[2]+8,&(uint32_t){92},4);memcpy(objects[2],&(void *){echo_table35},8);
    familiar_exit_resource=0x8844;unit_resource_name=exit_type35;unit_from_handle=exit_object35;
    can_get_resource=exit_available35;
    spawn_world_unit=echo_spawn35;destroy_world_unit=echo_destroyed35;
    set_visibility=echo_hide35;set_local_scale=echo_scale_call35;
    set_local_rotation=echo_rot35;set_local_position=echo_local35;original_update_unit=echo_update35;
    for(unsigned i=0;i<LOCAL_SAMPLES;++i) koakuma_animation[0][i][0][9]=i*.01f;
}
static void echo_die35(void)
{
    next32(1);CHECK(familiar_unit==91);
    HfKillEvent e={.victim=43,.info.update=111};killed(owner,&e,NULL);
    CHECK(!familiar_defeated && !echoes35 && !body_hides35);
    hp32(0,2);actual[1][2]=-40;killed(owner,&e,NULL);next32(20);
    CHECK(familiar_defeated && !familiar_entity && !familiar_unit && !familiar_root_active && body_hides35==1);
    killed(owner,&e,NULL);CHECK(body_hides35==1 && disabled35==1);
}
static void test_exit35(void)
{
    echo_setup35();echo_die35();
    CHECK(echoes35==1 && familiar_echo_unit==92 && echo_frames35==1 && !ordinary && hidden);
    ULONGLONG t=fixture_time;
    familiar_exit_tick(t+120);CHECK_CLOSE(echo_scale35,1);CHECK_CLOSE(echo_pos35[2],0);
    familiar_exit_tick(t+450);CHECK(echo_scale35>.45f && echo_scale35<.55f && echo_pos35[2]>.6f);
    familiar_exit_tick(t+759);CHECK(echo_scale35<.02f && echo_destroy35==0);
    familiar_exit_tick(t+760);CHECK(!familiar_echo_unit && echo_hides35==1 && echo_destroy35==1);
    familiar_exit_tick(t+900);familiar_exit_tick(t+5000);CHECK(ordinary==1 && requests==1);
    clear_familiar(true);CHECK(ordinary==1 && echo_destroy35==1);
    echo_setup35();echo_missing35=true;echo_die35();
    CHECK(!echoes35 && !familiar_echo_unit && hidden);
    familiar_exit_tick(fixture_time+920);CHECK(ordinary==1);
    echo_setup35();echo_die35();echo_reuse35=true;
    memcpy(descriptors[1]+16,&(uint32_t){999},4);
    familiar_exit_tick(fixture_time+900);CHECK(!ordinary && !echo_destroy35 && !echo_hides35 && !familiar_echo_unit);
    echo_setup35();echo_die35();core.world_count=0;
    familiar_exit_tick(fixture_time+900);CHECK(!ordinary && !echo_destroy35 && !familiar_echo_unit);
    echo_setup35();echo_die35();clear_familiar(true);CHECK(ordinary==1 && echo_destroy35==1 && !familiar_echo_unit);
    /* A native despawn after an observed death does not erase the pose.
     * It must never trigger a second removal, even if a handle is recycled. */
    for (unsigned expired=0;expired<2;++expired) {
        echo_setup35();next32(1);
        const uint32_t saved=(uint32_t)fixture_time;
        HfKillEvent event={.victim=43,.info.update=111};
        hp32(0,2);killed(owner,&event,NULL);
        CHECK(familiar_life.death_confirmed && !echoes35);
        entity_gone=unit_gone=true;
        next32(expired?351:15);
        CHECK(familiar_defeated && !familiar_entity && !body_hides35 && !disabled35 && !ordinary);
        CHECK(echoes35==!expired && (expired || familiar_echo.frame==saved));
        familiar_exit_tick(fixture_time+1000);
        CHECK(!ordinary && echo_destroy35==!expired && !familiar_echo_unit);
    }
    echo_setup35();authority=0;companion_authority=0;
    FamiliarSnapshot n={.network=78,.stage=1,.protocol=FAMILIAR_PROTOCOL,.epoch=combat_epoch,.generation=11,
        .sequence=1,.boss_network=77,.position={45,0,0},.cast_age=UINT32_MAX};
    share_set(owner,0,&n,sizeof n);tick_familiar(fixture_time,false);CHECK(familiar_unit==91);
    hp32(0,2);++n.sequence;share_set(owner,0,&n,sizeof n);tick_familiar(fixture_time,false);
    CHECK(!echoes35 && !body_hides35 && !familiar_defeated);
    n.stage=3;++n.sequence;n.network=INVALID_NETWORK;share_set(owner,0,&n,sizeof n);tick_familiar(fixture_time,false);
    CHECK(!echoes35 && !body_hides35 && !familiar_defeated);
    n.network=78;share_set(owner,0,&n,sizeof n);tick_familiar(fixture_time,false);
    tick_familiar(fixture_time,false);CHECK(echoes35==1 && body_hides35==1 && !familiar_entity);
    familiar_exit_tick(fixture_time+1000);CHECK(!ordinary && echo_destroy35==1);
    clear_familiar(false);tick_familiar(fixture_time,false);
    CHECK(echoes35==1 && !familiar_echo_unit && !ordinary);
    authority=companion_authority=1;spawn_world_unit=NULL;destroy_world_unit=NULL;original_update_unit=NULL;
    set_visibility=NULL;set_local_rotation=NULL;familiar_exit_resource=0;
    puts("PASS rc35 exit: frozen joints, intact hold, visual-only contraction, all 56 detached, early despawn, one native retirement, stale ID/world, abort, remote and late join");
}
