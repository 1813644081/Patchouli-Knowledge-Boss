/* Offline integration of the real kill callback, end_encounter, visual hooks
 * and deferred RemoveEntity using SDK-layout test objects. */
#define main movement_suite_main
#include "boss_ai_regression.c"
#undef main

static struct {
    uint8_t effects[3][32],table[0x1c0],recycled[32];
    unsigned submissions,updates,hits;
    unsigned spawned[3],destroyed[3],hide[3],hidden,seal,disable,retired,frames,rotations,positions;
    int32_t rotation_node[100];
    float scale,z,held[100][4],held_points[100][3];
    bool missing,gone,reused,wrong_count,substitute;
} ex;
static void *em=mission;
static uintptr_t global_ex(HfMod *mod,const char *s)
{return !strcmp(s,"EntityManager") ? (uintptr_t)&em : global(mod,s);}
static uint32_t state_ex(HfMod *mod){return HF_STATE_MISSION;}
static void stage_ex(void *ctx,uint32_t id,uint32_t stage){CHECK(id==412 && stage==2 && !ex.retired && !ex.submissions++);}
static void update_hunt_ex(void *ctx,uint32_t id,float dt)
{CHECK(id==412);++ex.updates;}
static uint8_t *descriptor_ex(uint32_t e){return e==42 && ex.gone ? NULL : descriptor(e);}
static void *unit_ex(uint32_t u)
{
    if (u==90 && ex.substitute) return ex.recycled;
    if (u<100 || u>102) return unit(u);
    return ex.reused ? ex.recycled : ex.effects[u-100];
}
static HfRef resource_ex(uint32_t u)
{
    if (u==100) return boss_exit_resource;
    if (u==101) return stone_burst_resources[FIRE];
    if (u==102) return moon_ring_resource;
    return resource(u);
}
static uint8_t available_ex(HfRef t,HfRef k)
{return t==UNIT_RESOURCE_TYPE && ((k==boss_exit_resource && !ex.missing) || k==stone_burst_resources[FIRE] || k==moon_ring_resource);}
static uint32_t nodes_ex(uint32_t u){CHECK(u==90 || u==100);return u==100 && ex.wrong_count ? 99 : 100;}
static void *spawn_ex(void *w,const HfRef *r,const HfRef *name,const float *p,uint32_t a,uint64_t b,uint8_t c,uint64_t d)
{
    CHECK(w==mission && encounter_over && boss.entity==INVALID_ENTITY && !combat_epoch && *r!=unit_resource);
    const unsigned j=*r==boss_exit_resource ? 0 : *r==stone_burst_resources[FIRE] ? 1 : 2;
    CHECK(resource_ex(100+j)==*r && !ex.spawned[j]++);
    CHECK_CLOSE(p[12],3);CHECK_CLOSE(p[13],7);CHECK_CLOSE(p[14],j ? 6.6f : 5.f);
    memcpy(ex.effects[j],&(void *){ex.table},8);memcpy(ex.effects[j]+8,&(uint32_t){100+j},4);
    memcpy(ex.effects[j]+24,&w,8);return ex.effects[j];
}
static void destroy_ex(void *w,void *p)
{
    CHECK(w==mission && core.world_count==1 && !ex.reused);
    for (unsigned i=0;i<3;++i) if (p==ex.effects[i]) {CHECK(ex.hide[i]==1 && !ex.destroyed[i]++);return;}
    CHECK(0);
}
static void queue_ex(void *w,const uint32_t *handles,uint32_t n){CHECK(0);}
static void hide_ex(uint32_t u,uint8_t visible,uint8_t recursive)
{
    CHECK(!visible && core.world_count==1);
    if (u==90) {CHECK(recursive && !ex.substitute && !ex.gone);++ex.hidden;return;}
    CHECK(!ex.reused && u>=100 && u<=102 && !recursive);++ex.hide[u-100];
}
static void scale_ex(uint32_t u,int32_t node,const float *v)
{
    CHECK(v[0]==v[1] && v[1]==v[2] && v[0]>0 && core.world_count==1);
    if (u==90) {CHECK(node==96 && v[0]<.001f && !ex.substitute);++ex.seal;return;}
    CHECK(!ex.reused && u>=100 && u<=102);
    if (u!=100) {CHECK(!node);return;}
    if (node==96) CHECK(v[0]<.001f);
    else {CHECK(!node && v[0]<=1);ex.scale=v[0];}
}
static void rotate_ex(uint32_t u,int32_t n,const float *v)
{
    CHECK(u==100 && n>=0 && n<100 && n!=96 && isfinite(v[3]));
    /* Six joints receive both body and hand overrides in each normal frame. */
    const unsigned i=ex.rotations++;
    CHECK(i<100);
    if (ex.frames) CHECK(ex.rotation_node[i]==n && !memcmp(ex.held[i],v,16));
    else {ex.rotation_node[i]=n;memcpy(ex.held[i],v,16);}
}
static void position_ex(uint32_t u,int32_t n,const float *v)
{
    CHECK(u==100 && n>=0 && n<100 && n!=96 && isfinite(v[2]));
    if (!n) {CHECK_CLOSE(v[0],3);CHECK_CLOSE(v[1],7);ex.z=v[2];return;}
    if (ex.frames) CHECK(!memcmp(ex.held_points[n],v,12));
    else memcpy(ex.held_points[n],v,12);
    ++ex.positions;
}
static void update_ex(void *w,void *p)
{
    CHECK(w==mission && p==ex.effects[0] && ex.rotations==POSE_JOINT_COUNT+HAND_NODES+1);
    CHECK(ex.positions>=HAND_NODES && !ex.reused);
    ex.rotations=ex.positions=0;++ex.frames;
}
static uint32_t actor_ex(uint32_t u,uint32_t name,uint32_t *index)
{
    CHECK(u==90 && !ex.substitute);
    for(unsigned i=0;i<33;++i) if (rear_circle_actor_names[i]==name) return i+1;
    return UINT32_MAX;
}
static int physics_ex(uint32_t u,uint32_t mask,uint8_t *out)
{
    static uint32_t body[64];
    CHECK(u==90 && mask==5 && !ex.substitute);
    memcpy(out,&(uint32_t *){body},8);memcpy(out+0x38,&(uint32_t){64},4);return 1;
}
static void disable_ex(const uint32_t *ids,uint32_t count,int on)
{CHECK(!on && (count==64 || count==33));++ex.disable;}
static void remove_ex(void *mgr,uint32_t e)
{CHECK(mgr==mission && e==42 && !ex.retired && !ex.substitute && !ex.gone && authority==1);++ex.retired;}

static void setup_ex(void)
{
    if (api) boss_exit_reset();
    reset();memset(&ex,0,sizeof ex);
    memset(metric_visuals,0,sizeof metric_visuals);PW_DEV(metric_visual_live=0);
    static HfApi stub;stub=*api;stub.global=global_ex;stub.game_state=state_ex;
    static const HfApi *ptr=&stub;api=&stub;owner=(HfMod *)&ptr;
    runtime_records_ready=runtime_projectiles_ready=true;
    unit_from_handle=unit_ex;unit_resource_name=resource_ex;describe_entity=descriptor_ex;
    spawn_world_unit=spawn_ex;destroy_world_unit=destroy_ex;queue_world_unit_destroy=queue_ex;
    set_visibility=hide_ex;set_local_scale=scale_ex;set_local_rotation=rotate_ex;set_local_position=position_ex;
    original_update_unit=update_ex;node_count=nodes_ex;actor_by_name=actor_ex;enable_unit_actors=disable_ex;
    unit_physics_handles=physics_ex;remove_entity=remove_ex;can_get_resource=available_ex;
    encounter_over=false;boss.network=77;boss_exit_resource=0xf001;
    stone_burst_resources[FIRE]=0xf002;moon_ring_resource=0xf003;
    assassination_installed=assassination_complete=assassination_complete_pending=hunt_stage_submitted=false;
    assassination_run_generation=3;assassination_row=assassination_selected=12;
    assassination_marker=61;assassination_spawned_target=42;assassination_target_bound=true;
    hunt_bound=(HuntBinding){3,61,42,90,77};assassination_stage_original=stage_ex;assassination_update_original=update_hunt_ex;
    boss.phase=4;familiar_defeated=true;visual_unit=90;visual_hand_style=1;visual_moving=420;
    visual_cast=(LONG)((fixture_time-80)|1);visual_hit=(LONG)fixture_time-54;
    memcpy(actual[0],(float[3]){3,7,5},12);
    /* Run the exact body and hand clips embedded in the player DLL. */
    load_local_animation();
    boss_remember_pose(fixture_time);
    CHECK(boss_last_pose.stamp==fixture_time);
}
static void kill_ex(void)
{
    const HfKillEvent ev={.victim=42};
    killed(owner,&ev,NULL);
    CHECK(pending_boss_death==42 && !ex.hidden && !ex.spawned[0]);
    tick(owner,.016f,NULL);
    CHECK(encounter_over && boss.entity==INVALID_ENTITY && !pending_boss_death && !visual_unit);
}
static void check_end_ex(void)
{
    setup_ex();assassination_installed=true;
    last_spell=(LastSpell){.start=9000,.epoch=99,.entity=42,.network=77,.unit=90,.world=mission,.object=objects[0]};
    end_encounter(fixture_time);
    CHECK(!ex.hidden && !ex.spawned[0] && !encounter_over && !assassination_complete_pending);
    last_spell.finishing=true;release_boss_pose();kill_ex();
    CHECK(ex.hidden==1 && ex.seal==1 && ex.disable==2 && circle_corpse_current() && !combat_epoch);
    CHECK(assassination_complete_pending && assassination_complete_victim==42 && !ex.retired);
    CHECK(ex.spawned[0] && ex.spawned[1] && ex.spawned[2] && ex.frames==1 && boss_echo_unit==100);
    CHECK_CLOSE(ex.scale,1);CHECK_CLOSE(ex.z,5);
    visual_cast=visual_hit=visual_moving=visual_hand_style=0;
    CHECK(boss_render_echo(mission,fixture_time+140));CHECK_CLOSE(ex.scale,1);
    CHECK(!boss_render_echo(ex.recycled,fixture_time+141));
    end_encounter(fixture_time+150);boss_exit_tick(fixture_time+450);
    CHECK(ex.hidden==2 && ex.disable==4 && ex.frames==3);
    CHECK_CLOSE(ex.scale,.5075f);CHECK_CLOSE(ex.z,5.788f);
    boss_exit_tick(fixture_time+510);CHECK(ex.destroyed[1] && ex.destroyed[2] && !ex.destroyed[0]);
    boss_exit_tick(fixture_time+759);CHECK(ex.scale<.016f && ex.z>6.57f);
    boss_exit_tick(fixture_time+760);CHECK(!boss_echo_unit && ex.destroyed[0]==1 && !ex.retired);
    boss_exit_tick(fixture_time+1000);CHECK(!ex.retired && boss_departure.active);
    /* Exercise the actual objective callbacks: submission alone is not
     * permission to release the target. Wait for an observed stage 2. */
    struct {HfRef resource;uint32_t id;} descriptor={hunt_objective_kind,61};
    uint8_t stage=1;void *ctx[]={&descriptor,&stage};
    assassination_update(ctx,412,.016f);
    CHECK(!assassination_complete && !assassination_complete_pending && hunt_stage_submitted && ex.submissions==1);
    boss_exit_tick(fixture_time+1050);CHECK(!ex.retired && boss_departure.active);
    assassination_update(ctx,412,.016f);CHECK(!assassination_complete && ex.updates==1);
    stage=2;assassination_update(ctx,412,.016f);
    CHECK(assassination_complete && ex.updates==2 && ex.submissions==1);
    boss_exit_tick(fixture_time+1200);boss_exit_tick(fixture_time+1500);
    CHECK(ex.retired==1 && !boss_departure.active);
    puts("PASS true death only, preserved target through hunt stage 2, 140/760 ms frozen whole rig, hidden seal, two bursts, single retirement");
}
static void check_safety_ex(void)
{
    setup_ex();boss_spawn_update=41;
    killed(owner,&(HfKillEvent){.victim=42,.info={.update=40}},NULL);
    CHECK(!pending_boss_death && !ex.hidden && !ex.spawned[0]);
    setup_ex();ex.substitute=true;memcpy(ex.recycled+24,&(void *){mission},8);
    kill_ex();boss_exit_tick(fixture_time+860);
    CHECK(!ex.hidden && !ex.retired && ex.destroyed[0]);
    setup_ex();ex.missing=true;kill_ex();CHECK(!boss_echo_unit && ex.hidden && ex.spawned[1] && ex.spawned[2]);
    boss_exit_tick(fixture_time+860);CHECK(ex.retired==1);
    setup_ex();ex.wrong_count=true;kill_ex();CHECK(!ex.frames && ex.destroyed[0] && ex.hidden);
    setup_ex();authority=0;memset(mission+0x14,0,4);kill_ex();boss_exit_tick(fixture_time+860);
    CHECK(!ex.retired && ex.hidden && ex.destroyed[0]);
    setup_ex();kill_ex();authority=0;boss_exit_tick(fixture_time+900);CHECK(!ex.retired);
    setup_ex();kill_ex();ex.substitute=ex.reused=true;
    memcpy(ex.recycled+24,&(void *){mission},8);
    boss_exit_tick(fixture_time+900);CHECK(ex.hidden==1 && !ex.retired && !ex.destroyed[0] && !ex.destroyed[1]);
    setup_ex();kill_ex();memcpy(descriptors[0]+16,&(uint32_t){78},4);
    boss_exit_tick(fixture_time+900);CHECK(ex.hidden==1 && !ex.retired && ex.destroyed[0]);
    setup_ex();kill_ex();core.world_count=0;
    boss_exit_tick(fixture_time+900);CHECK(!ex.retired && !ex.destroyed[0] && !ex.destroyed[1] && !boss_echo_unit);
    setup_ex();kill_ex();boss_exit_reset();boss_exit_tick(fixture_time+900);
    CHECK(!ex.retired && ex.destroyed[0] && ex.destroyed[1] && ex.destroyed[2] && !corpse_unit);
    setup_ex();ex.gone=true;fixture_time+=120;kill_ex();CHECK(!ex.hidden && ex.frames==1);
    boss_exit_tick(fixture_time+900);CHECK(!ex.retired && ex.destroyed[0]);
    setup_ex();ex.gone=true;fixture_time+=351;kill_ex();CHECK(!ex.hidden && !ex.spawned[0] && !ex.spawned[1]);
    setup_ex();assassination_installed=true;kill_ex();++assassination_run_generation;
    boss_exit_tick(fixture_time+900);CHECK(!ex.retired && !boss_departure.active);
    setup_ex();boss_exit_reset();clear_boss();CHECK(!ex.hidden && !ex.spawned[0] && !ex.retired);
    puts("PASS missing visual, wrong rig, client, authority loss, ID/object reuse, unloaded world, cancellation, cached last pose, stale pose and mission generation");
}
static unsigned kill_mode;
static void damage_ex(void *manager,uint32_t target,uint32_t kind,uint32_t element,uint32_t dealer,
                     uint32_t attacker,uint64_t creditor,int32_t amount,uint32_t p9,float p10,
                     float *pos,float *d,uint32_t p13,uint8_t p14,uint8_t p15,uint32_t p16,uint32_t p17,uint32_t p18,uint8_t p19)
{
    CHECK(manager==&health && target==42 && dealer==43 && amount==5000 && last_spell.finishing);
    ++ex.hits;
    if(!kill_mode) return;
    if(kill_mode!=2) {
        memcpy(health_records+0x14,&(uint32_t){0},4);
        memcpy(health_records+0x19c,&(uint32_t){2},4);
    }
    if(kill_mode!=1) {
        killed(owner,&(HfKillEvent){.victim=42},NULL);
        killed(owner,&(HfKillEvent){.victim=42},NULL);
    }
    CHECK(!ex.hidden && !ex.spawned[0] && !ex.retired);
}
static void check_finish_ex(void)
{
    for (kill_mode=0;kill_mode<5;++kill_mode) {
        setup_ex();
        void *hp_descriptors[]={descriptors[0],descriptors[1]};
        uint8_t ext[2*0x1c]={0};
        memcpy(ext+0x14,&(uint32_t){150000},4);
        health.descriptors=hp_descriptors;health.ext=ext;
        original_apply_damage=damage_ex;
        last_spell=(LastSpell){.start=9000,.epoch=99,.entity=42,.network=77,.unit=90,.world=mission,.object=objects[0]};
        last_spell.hit.dealer=43;
        if (kill_mode==4) memcpy(health_records+0x19c,&(uint32_t){2},4);
        finish_last_spell(fixture_time);
        if (!kill_mode) {
            CHECK(ex.hits==1 && !ex.hidden && !ex.spawned[0] && !encounter_over);
            finish_last_spell(fixture_time+400);
            CHECK(ex.hits==1 && !ex.hidden && !ex.spawned[0]);continue;
        }
        if(kill_mode==2) {
            CHECK(!ex.spawned[0] && !ex.hidden && pending_boss_death==42);
            fixture_time+=16;tick(owner,.016f,NULL);
        }
        CHECK(ex.hits==(kill_mode==4 ? 0 : 1));
        CHECK(encounter_over && ex.hidden==1 && ex.spawned[0]==1 && !pending_boss_death);
        killed(owner,&(HfKillEvent){.victim=42},NULL);
        boss_exit_tick(fixture_time+900);
        CHECK(!pending_boss_death && ex.destroyed[0]==1 && ex.retired==1);
    }
    setup_ex();kill_ex();mission_end(owner,NULL,NULL);
    CHECK(!boss_echo_unit && !boss_departure.active && !corpse_unit && !ex.retired);
    CHECK(ex.destroyed[0] && ex.destroyed[1] && ex.destroyed[2]);
    setup_ex();kill_ex();
    CHECK(hellforge_mod_unload(api,owner,0)==0 && !boss_echo_unit && !boss_departure.active && !corpse_unit);
    CHECK(ex.destroyed[0] && ex.destroyed[1] && ex.destroyed[2] && !ex.retired);
    puts("PASS unload while exit visuals are active and stale notification rejected");
    puts("PASS finish_last_spell with rejected damage, Health first, kill notification first, reentrant duplicates, already dead and real mission cleanup");
}
int main(void){check_end_ex();check_safety_ex();check_finish_ex();return 0;}
