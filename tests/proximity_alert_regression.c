/* Compile with the real Windows x64 bridge and real runtime. The integration
 * fixture constructs SDK-layout player, entity, world and health records. */
#define main blind_fixture_main
#include "boss_blind_regression.c"
#undef main
#undef assert
static unsigned checks;
#define CHECK_ALERT(expr) do {++checks;if (!(expr)) {fprintf(stderr,"FAIL alert %d: %s\n",__LINE__,#expr);exit(1);}} while(0)
#define EVENT (&pw_alert_events[PW_NEAR_PATCHOULI])
#define MOCK_IMAGE ((uintptr_t)0x140000000ULL)
extern uint32_t pw_test_through_slot(void *hud,int match);
extern uint32_t pw_test_player_slot_next(void *players,uint32_t player);
uint32_t pw_test_next_calls;
static float points[4][3];
static bool return_text,wrong_hash,wrong_fn,wrong_image,refuse_slot;
static uintptr_t bad_pattern;
static unsigned hooked,text_queries,pattern_count,hook_requests;
static HfFn_PlayerSlot installed;
static const uint8_t *test_text(uint32_t id)
{
    ++text_queries;
    CHECK_ALERT(id==EVENT->text_id);
    static const char unavailable[64]="not-ready";
    return (const uint8_t *)(return_text ? assassination_briefing_definition.designation : unavailable);
}
static const float *test_point(uint32_t u,int32_t n)
{
    if (n!=0) return NULL;
    switch (u) {case 1101:return points[0];case 1102:return points[1];case 1201:return points[2];default:return NULL;}
}
static uint64_t test_unit_name(uint32_t u){return u==1201 ? unit_resource : 0;}
static uintptr_t test_module(const char *name,size_t *size)
{CHECK_ALERT(!strcmp(name,"game.dll"));*size=wrong_image ? 0x123 : 0x3000000;return MOCK_IMAGE;}
static uint64_t test_hash(const char *name)
{CHECK_ALERT(!strcmp(name,"codex/ring_warden/objective/briefing#text"));return wrong_hash ? 0 : UINT64_C(0x9dd80a0200000000);}
static int test_code(uintptr_t address,const char *pattern)
{++pattern_count;CHECK_ALERT(address>MOCK_IMAGE && strlen(pattern)>20);return address!=bad_pattern;}
static uintptr_t test_function(HfMod *mod,const char *name)
{
    if (!strcmp(name,"PlayerSlot")) return wrong_fn ? 0 : MOCK_IMAGE+PW_SLOT_RVA;
    if (!strcmp(name,"EngineText")) return (uintptr_t)test_text;
    return 0;
}
static int test_hook_slot(HfMod *mod,const char *name,void *detour,void **next,int32_t priority)
{
    CHECK_ALERT(!strcmp(name,"PlayerSlot") && priority==0 && detour==(void *)pw_alert_player_slot);
    ++hook_requests;
    if (refuse_slot) return 1;
    installed=(HfFn_PlayerSlot)detour;
    *next=(void *)pw_test_player_slot_next;
    ++hooked;
    return 0;
}
static void verify_install(void)
{
    wrong_image=true;CHECK_ALERT(!pw_install_alert());wrong_image=false;
    wrong_hash=true;CHECK_ALERT(!pw_install_alert());wrong_hash=false;
    wrong_fn=true;CHECK_ALERT(!pw_install_alert());wrong_fn=false;
    const unsigned contracts=sizeof pw_hud_contract/sizeof pw_hud_contract[0];
    for (unsigned i=0;i<contracts;++i) {
        bad_pattern=MOCK_IMAGE+pw_hud_contract[i].rva;
        CHECK_ALERT(!pw_install_alert() && !hooked && !pw_alert_return_pc);
    }
    bad_pattern=0;refuse_slot=true;
    pw_poll_alert_binding(2000);
    pw_poll_alert_binding(4000);
    CHECK_ALERT(!pw_alert_return_pc && !hooked && hook_requests==1 && pw_alert_refused);
    /* Simulate a separate session. The boss is ready before its HUD. */
    refuse_slot=pw_alert_refused=false;pw_alert_next_check=0;hook_requests=0;
    bad_pattern=MOCK_IMAGE+pw_hud_contract[0].rva;
    pw_poll_alert_binding(6000);
    CHECK_ALERT(!hook_requests && !pw_alert_refused && !pw_alert_installed);
    bad_pattern=0;pattern_count=0;
    initialization_committed=runtime_core_ready=runtime_records_ready=runtime_projectiles_ready=true;
    encounter_over=boss_departure.active=combat_authority_lost=false;
    boss.entity=201;local_player_avatar=101;
    pw_tick_alert(HF_STATE_MISSION,6999);
    CHECK_ALERT(!hook_requests && !pattern_count && !pw_alert_until);
    pw_tick_alert(HF_STATE_MISSION,7000);
    pw_poll_alert_binding(8000);
    CHECK_ALERT(pw_install_alert() && hooked==1 && pattern_count==contracts && hook_requests==1);
    HfFn_PlayerSlot saved=pw_alert_slot_next;pw_alert_slot_next=NULL;
    pw_tick_alert(HF_STATE_MISSION,10000);
    CHECK_ALERT(hook_requests==1 && !pw_alert_until);
    pw_alert_slot_next=saved;pw_reset_alert();
    local_player_avatar=0;boss.entity=INVALID_ENTITY;
    puts("PASS delayed HUD: first preflight miss, retry at 1 s, one SDK request, delayed next, no retries on refusal");
    CHECK_ALERT(pw_alert_return_pc==MOCK_IMAGE+PW_SLOT_RETURN && installed==pw_alert_player_slot);
    CHECK_ALERT(pw_alert_slot_next==pw_test_player_slot_next);
    CHECK_ALERT(assassination_ui_text_id(PW_NEAR_TEXT_ID)==PW_NEAR_TEXT_ID);
    CHECK_ALERT(!strcmp(assassination_briefing_definition.designation,"Unknown Energy Source Detected"));
    CHECK_ALERT(!strcmp(assassination_briefing_definition.title,"击败帕秋莉"));
    printf("PASS SDK contract: %u signatures, key, refusal, caller and idempotence\n",contracts);
}
static void verify_distances(void)
{
    PwAlertState s={0},peer={0};
    PwAlertIdentity k={101,1101,201,1201,1,300};
    float p[3]={0},b[3]={0};
    const float m[]={115,101,100,100.01f,114.99f,115,115.001f,110,100.01f,100,0,150};
    const bool expected[]={0,0,1,1,1,1,0,0,0,1,1,0};
    for (unsigned i=0;i<sizeof m/sizeof m[0];++i) {
        p[0]=m[i];CHECK_ALERT(pw_alert_sample(&s,EVENT,&k,p,b)==expected[i]);
    }
    p[0]=60;p[2]=80;CHECK_ALERT(pw_alert_sample(&s,EVENT,&k,p,b));
    p[2]=85;CHECK_ALERT(!pw_alert_sample(&peer,EVENT,&k,p,b));
    CHECK_ALERT(pw_alert_sample(&s,EVENT,&k,p,b));
    p[2]=100;CHECK_ALERT(!pw_alert_sample(&s,EVENT,&k,p,b));
    p[2]=0;
    for (unsigned i=0;i<6;++i) {
        p[0]=99;CHECK_ALERT(pw_alert_sample(&s,EVENT,&k,p,b));
        p[0]=106;
        switch(i){case 0:k.player++;break;case 1:k.player_unit++;break;case 2:k.target++;break;
            case 3:k.target_unit++;break;case 4:k.generation++;break;case 5:k.spawn_update++;break;}
        CHECK_ALERT(!pw_alert_sample(&s,EVENT,&k,p,b));
    }
    p[0]=NAN;CHECK_ALERT(!pw_alert_sample(&s,EVENT,&k,p,b));
    p[0]=INFINITY;CHECK_ALERT(!pw_alert_sample(&s,EVENT,&k,p,b));
    p[0]=1;CHECK_ALERT(pw_alert_sample(&s,EVENT,&k,p,b));
    CHECK_ALERT(!pw_alert_sample(&s,EVENT,NULL,p,b));
    p[0]=108;CHECK_ALERT(!pw_alert_sample(&s,EVENT,&k,p,b));
    puts("PASS 3D distance: exact 100 and 115, hysteresis, invalid and recycled ids, peer isolation");
}
static _Alignas(16) uint8_t test_hud[PW_FRAME_OFFSET+sizeof(PwHudFrame)+64];
static PwHudFrame *test_frame(void){return (PwHudFrame *)(test_hud+PW_FRAME_OFFSET);}
static void check_call(void *ptr,bool match)
{
    const uint32_t before=pw_test_next_calls;
    CHECK_ALERT(pw_test_through_slot(ptr,match)==3);
    CHECK_ALERT(pw_test_next_calls==before+1);
}
static void verify_abi(void)
{
    PwHudFrame *f=test_frame();
    memset(test_hud,0xa3,sizeof test_hud);
    f->retained_count=1;f->count=1;f->current[0].id=0x55a7d617;f->retained[0].id=0x55a7d617;
    static uint8_t copy[sizeof test_hud];
    memcpy(copy,test_hud,sizeof copy);
    pw_reset_alert();check_call(test_hud,true);CHECK_ALERT(!memcmp(copy,test_hud,sizeof copy));
    InterlockedExchange64(&pw_alert_until,(LONG64)GetTickCount64()+30000);
    check_call(test_hud,false);CHECK_ALERT(!memcmp(copy,test_hud,sizeof copy));
    check_call(NULL,true);check_call(test_hud+1,true);check_call((void *)(UINTPTR_MAX-3),true);
    CHECK_ALERT(!memcmp(copy,test_hud,sizeof copy));
    void *ro=VirtualAlloc(NULL,sizeof test_hud,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    CHECK_ALERT(ro!=NULL);DWORD old;
    CHECK_ALERT(VirtualProtect(ro,sizeof test_hud,PAGE_READONLY,&old));
    check_call(ro,true);CHECK_ALERT(!((PwHudFrame *)((uint8_t *)ro+PW_FRAME_OFFSET))->count);
    CHECK_ALERT(VirtualFree(ro,0,MEM_RELEASE));
    check_call(test_hud,true);CHECK_ALERT(f->count==2 && f->current[1].id==EVENT->text_id);
    CHECK_ALERT(!f->current[1].priority && !f->current[1].timed && f->current[1].seconds==0);
    CHECK_ALERT(!memcmp(f->current[1].colour,EVENT->colour,sizeof EVENT->colour));
    const size_t at=PW_FRAME_OFFSET+sizeof(PwHudRow);
    memcpy(copy+at,test_hud+at,offsetof(PwHudRow,opaque));
    memcpy(copy+PW_FRAME_OFFSET+offsetof(PwHudFrame,count),&f->count,4);
    CHECK_ALERT(!memcmp(copy,test_hud,sizeof copy));
    check_call(test_hud,true);CHECK_ALERT(!memcmp(copy,test_hud,sizeof copy));
    InterlockedExchange64(&pw_alert_until,(LONG64)GetTickCount64()-1);
    f->count=1;check_call(test_hud,true);CHECK_ALERT(f->count==1);
    pw_reset_alert();
    memset(f,0,sizeof *f);
    const uint64_t until=GetTickCount64()+30000u;
    InterlockedExchange64(&phase_title_frame,(LONG64)((until<<3)|PW_PHASE_3));
    check_call(test_hud,false);CHECK_ALERT(f->count==0);
    check_call(test_hud,true);CHECK_ALERT(f->count==1 && f->current[0].id==PW_PHASE_3_ID);
    InterlockedExchange64(&pw_alert_until,(LONG64)until);
    check_call(test_hud,true);CHECK_ALERT(f->count==2 && f->current[1].id==PW_NEAR_TEXT_ID);
    memset(f,0,sizeof *f);f->count=PW_ROW_LIMIT-PW_RESERVED_LATER-1;
    check_call(test_hud,true);
    CHECK_ALERT(f->count==PW_ROW_LIMIT-PW_RESERVED_LATER && f->current[f->count-1].id==PW_PHASE_3_ID);
    memset(f,0,sizeof *f);f->retained_count=2;
    f->retained[0].id=PW_NEAR_TEXT_ID;f->retained[1].id=0xcec6472fu;
    check_call(test_hud,true);CHECK_ALERT(!f->count && f->retained_count==2);
    f->retained[0]=f->retained[1];f->retained_count=1;
    check_call(test_hud,true);CHECK_ALERT(f->count==1 && f->current[0].id==PW_PHASE_3_ID);
    f->retained[0]=f->retained[1]=f->current[0];f->retained_count=2;f->count=0;
    check_call(test_hud,true);CHECK_ALERT(f->count==1 && f->current[0].id==PW_NEAR_TEXT_ID);
    memset(f,0,sizeof *f);f->current[0].id=0x55a7d617u;f->count=1;
    check_call(test_hud,true);
    CHECK_ALERT(f->count==2 && f->current[0].id==0x55a7d617u && f->current[1].id==PW_PHASE_3_ID);
    InterlockedExchange64(&phase_title_frame,0);pw_reset_alert();
    puts("PASS Win64 native phase-only, simultaneous proximity and phase, duplicate and last permitted slot");
    puts("PASS Win64: live XMM0..5, RAX, arguments, scratch, stack/return, original once, call site, read-only, lease");
}

static void verify_capacity(void)
{
    PwHudFrame f,copy;
    unsigned accepted=0;
    for (uint32_t n=0;n<=17;++n) for (uint32_t h=0;h<=17;++h)
        for (unsigned mode=0;mode<4;++mode) {
            memset(&f,0xe5,sizeof f);f.count=n;f.retained_count=h;
            for (unsigned i=0;i<PW_ROW_LIMIT;++i) {
                f.current[i].id=50+i; f.retained[i].id=(mode&1 ? 50 : 70)+i;
            }
            if (mode&2) f.retained[0].id=EVENT->text_id;
            memcpy(&copy,&f,sizeof copy);
            const bool appended=pw_alert_append(&f,EVENT);
            if (!appended) {CHECK_ALERT(!memcmp(&copy,&f,sizeof f));continue;}
            ++accepted;
            CHECK_ALERT(f.count==n+1 && f.count+5<=16 && h<=16 && f.current[n].id==EVENT->text_id);
            CHECK_ALERT(!memcmp(f.retained,copy.retained,sizeof f.retained) && f.retained_count==h);
            CHECK_ALERT(!memcmp(f.current,copy.current,n*sizeof(PwHudRow)));
            CHECK_ALERT(!pw_alert_append(&f,EVENT) && f.count==n+1);
            uint32_t unique[40],used=h;
            for (unsigned j=0;j<h;++j) unique[j]=f.retained[j].id;
            for (unsigned j=0;j<f.count;++j){
                unsigned k=0;while(k<used && unique[k]!=f.current[j].id) ++k;
                if (k==used) unique[used++]=f.current[j].id;
            }
            CHECK_ALERT(used+5<=16);
        }
    memset(&f,0,sizeof f);f.count=UINT32_MAX;
    CHECK_ALERT(!pw_alert_append(&f,EVENT));
    f.count=0;f.retained_count=UINT32_MAX;CHECK_ALERT(!pw_alert_append(&f,EVENT));
    memset(&f,0,sizeof f);f.retained_count=1;f.retained[0].id=EVENT->text_id;
    for (unsigned i=0;i<18000;++i){
        f.count=0;
        CHECK_ALERT(pw_alert_append(&f,EVENT) && f.count==1 && !pw_alert_append(&f,EVENT));
        CHECK_ALERT(f.retained_count==1 && f.retained[0].id==EVENT->text_id);
    }
    CHECK_ALERT(accepted>0);
    printf("PASS queue: 1296 capacity/overlap cases (%u admitted), 18000 renewals, no duplicates\n",accepted);
}

static void verify_runtime(void)
{
    static uint8_t rows[3][0x1b8],ext[3][0x1c];
    static void *desc[3],*world;
    world=mission;game_mode.mission=world;engine.world_count=1;engine.worlds=&world;
    const uint32_t ids[]={101,102,201};const uint32_t hp=150;
    boss_resource=0x7263;unit_resource=0x772200;
    for (unsigned i=0;i<8;++i)buckets[i][0]=UINT32_MAX;
    for (unsigned i=0;i<3;++i){
        make_descriptor(i,ids[i],i+21,i==2?boss_resource:HELLDIVER_AVATAR,world);
        desc[i]=descriptors[i];
        buckets[ids[i]%8][0]=ids[i];buckets[ids[i]%8][1]=i;
        memcpy(rows[i]+0x14,&hp,4);memcpy(ext[i]+0x14,&hp,4);
    }
    struct {void *b;uint32_t capacity,empty,multiplier;} map={buckets,8,UINT32_MAX,1};
    memcpy((uint8_t *)&health_manager+0x1030,&map,20);
    health_manager.count=3;health_manager.records=rows;health_manager.descriptors=desc;health_manager.ext=ext;
    describe_entity=describe;unit_from_handle=unit;node_position=test_point;unit_resource_name=test_unit_name;
    initialization_committed=runtime_core_ready=runtime_records_ready=runtime_projectiles_ready=true;
    boss=(BossInstance){.entity=201,.network=23,.target=102,.has_target=false,.health_index=UINT32_MAX};
    encounter_over=combat_authority_lost=boss_departure.active=false;boss_spawn_update=78;
    points[0][0]=150;points[1][0]=20;points[2][0]=0;
    track_local_player(101);
    ULONGLONG now=GetTickCount64();
#define FRAME(expected) do{now+=60;pw_tick_alert(HF_STATE_MISSION,now);CHECK_ALERT((pw_alert_until>0)==(expected));}while(0)
    FRAME(false);CHECK_ALERT(!text_queries);
    points[0][0]=100;FRAME(false);CHECK_ALERT(text_queries==1);
    return_text=true;now+=1050;FRAME(true);CHECK_ALERT(text_queries==2);
    points[0][0]=115;FRAME(true);points[0][0]=115.01f;FRAME(false);
    points[0][0]=108;FRAME(false);points[0][0]=20;FRAME(true);
    HfPlayerEvent down={.entity=102,.local=0};player_fell(owner,&down,NULL);
    FRAME(true);
    down.local=1;down.entity=101;player_fell(owner,&down,NULL);CHECK_ALERT(!pw_alert_until);FRAME(false);
    track_local_player(101);points[0][0]=106;FRAME(false);points[0][0]=100;FRAME(true);
    points[0][0]=105;++boss_spawn_update;FRAME(false);
    points[0][0]=1;FRAME(true);
    boss.network=99;FRAME(false);boss.network=23;FRAME(true);
    engine.world_count=0;FRAME(false);engine.world_count=1;FRAME(true);
    void *other=objects[4];memcpy(objects[0]+0x18,&other,8);FRAME(false);memcpy(objects[0]+0x18,&world,8);FRAME(true);
    points[0][0]=NAN;FRAME(false);points[0][0]=22;FRAME(true);
    rows[0][0x19c]=2;FRAME(false);rows[0][0x19c]=0;FRAME(true);
    rows[2][0x19c]=2;FRAME(false);rows[2][0x19c]=0;FRAME(true);
    boss_departure.active=true;FRAME(false);boss_departure.active=false;FRAME(true);
    combat_authority_lost=true;FRAME(false);combat_authority_lost=false;FRAME(true);
    encounter_over=true;FRAME(false);encounter_over=false;FRAME(true);
    runtime_projectiles_ready=false;FRAME(false);runtime_projectiles_ready=true;FRAME(true);
    pw_tick_alert(0,now);CHECK_ALERT(!pw_alert_until);
    points[0][0]=110;FRAME(false);
    track_local_player(102);FRAME(true);
    boss.entity=INVALID_ENTITY;FRAME(false);
    CHECK_ALERT(text_queries==2 && !boss.has_target && boss.target==102);
    CHECK_ALERT(!memcmp(rows[2]+0x14,&hp,4));
#undef FRAME
    puts("PASS runtime: real tick, text retry, own player vs peer, death, respawn, stale network, world, despawn, mission");
}
int main(void)
{
    HfApi mock={.size=sizeof(HfApi),.log=log_nothing,.read=memread,.global=global,.is_authority=authority,.entity_of_network=resolve,
        .module_base=test_module,.resource_hash=test_hash,.function=test_function,.hook_function=test_hook_slot,.code_matches=test_code};
    const HfApi *pointer=&mock;owner=(HfMod *)&pointer;api=&mock;
    verify_install();verify_distances();verify_capacity();verify_abi();verify_runtime();
    printf("PASS proximity runtime (%u checks)\n",checks);
    return 0;
}
