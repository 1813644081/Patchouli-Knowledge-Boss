/* Native hunt fixture. Only the SDK callbacks and game-owned data are synthetic. */
#include "../src/ring_warden.c"
#include <stdio.h>
#include <stdarg.h>
#define CHECK(c) do { if (!(c)) {fprintf(stderr,"FAIL hunt %d: %s\n",__LINE__,#c);exit(1);} } while (0)

enum { HUNT_MARKER=0x00400372u, HUNT_BOSS=0x6deu, HUNT_UNIT=0x802114u, HUNT_FIELD=0x998 };
static const HfRef fixture_kind=UINT64_C(0x52B7F9E280503F1D),fixture_stock=UINT64_C(0x965EAE5A51ACDD4A);
static uint8_t *pages[2], *live;
static void *entity_store;
static uint8_t mission[0x80],manager[0x80],instances[2][0x1078],descriptor[32],enemy[32],object[96];
static HfGameMode mode;
static uint32_t behaviour_stage;
static void *mode_cell=&mode,*manager_cell=manager,*descriptors[2]={descriptor,&behaviour_stage};
static uint32_t stride=2768;
static unsigned additions,writes_hunt,stages,updates;
static uint32_t test_state=HF_STATE_MISSION;
static int write_fault,add_fault;
static bool show_trace,nested_update;
static void set32(void *p,uint32_t x) {memcpy(p,&x,4);}
static void set64(void *p,uint64_t x) {memcpy(p,&x,8);}
static void setptr(void *p,const void *v) {memcpy(p,&v,sizeof v);}
static uint32_t read32(const void *p) {uint32_t x;memcpy(&x,p,4);return x;}
static uint64_t read64(const void *p) {uint64_t x;memcpy(&x,p,8);return x;}
static void page_mode(void *where,DWORD flags)
{DWORD before;CHECK(VirtualProtect(where,4096,flags,&before));}
static DWORD flags_at(const void *where)
{MEMORY_BASIC_INFORMATION p;CHECK(VirtualQuery(where,&p,sizeof p));return p.Protect;}
static void trace(HfMod *unused,const char *format,...)
{
    if (!show_trace) return;
    va_list ap;va_start(ap,format);vprintf(format,ap);va_end(ap);putchar('\n');
}
static int test_read(uintptr_t at,void *out,size_t size)
{
    if (at<65536 || !assassination_readable_span(at,size)) return 1;
    memcpy(out,(void*)at,size);return 0;
}
static int test_write(uintptr_t at,const void *data,size_t len)
{
    CHECK(len==8 && (at==(uintptr_t)live+HUNT_FIELD ||
          (at>=(uintptr_t)instances && at+len<=(uintptr_t)instances+sizeof instances)));
    ++writes_hunt;
    const int fail=write_fault;write_fault=0;
    if (fail==1) return 1;
    if (fail==2) return 0;
    DWORD old,ignored;
    CHECK(VirtualProtect((void *)at,len,PAGE_READWRITE,&old));
    memcpy((void *)at,data,fail==3 ? len/2 : len);
    CHECK(VirtualProtect((void *)at,len,old,&ignored));
    return fail ? 1 : 0;
}
static uintptr_t test_global(HfMod *unused,const char *key)
{
    if (!strcmp(key,"EntityManager")) return (uintptr_t)&entity_store;
    if (!strcmp(key,"GameMode")) return (uintptr_t)&mode_cell;
    if (!strcmp(key,"ObjectiveManager")) return (uintptr_t)&manager_cell;
    return 0;
}
static uintptr_t test_component(const char *name,HfRef resource,uint32_t *size)
{
    CHECK(!strcmp(name,"ObjectiveComponentData") && resource==fixture_kind);
    *size=stride;return entity_store ? 0 : (uintptr_t)live;
}
static uint8_t *test_descriptor(uint32_t id) {return id==HUNT_BOSS ? enemy : id==HUNT_MARKER ? descriptor : NULL;}
static void *test_handle(uint32_t u) {return u==HUNT_UNIT ? object : NULL;}
static HfRef test_unit_resource(uint32_t u) {return u==HUNT_UNIT ? unit_resource : 0;}
static uint32_t test_game_state(HfMod *unused) {return test_state;}
static int test_authority(HfMod *unused,uint32_t id) {return id==HUNT_BOSS;}
static void test_add(void *m,void *row,uint32_t u,uint8_t a,uint8_t b)
{
    CHECK(m==manager && u==HUNT_UNIT && !a && !b && row==(void*)read64(manager+0x60));
    CHECK(read64(live+HUNT_FIELD)==unit_resource);
    ++additions;
    uint8_t *r=row;const uint32_t n=read32(r+8);
    CHECK(n<256);
    if (add_fault==1) return;
    set32(r+0x10+16*n,u);set64(r+0x18+16*n,add_fault==2 ? 9999 : unit_resource);
    if (add_fault!=3) set32(r+8,n+1);
}
static void test_stage(void *ctx,uint32_t id,uint32_t stage)
{
    CHECK(id==412 && stage==2 && ctx==descriptors);++stages;
    behaviour_stage=2;
    if (nested_update) assassination_update(ctx,id,.016f);
}
static void test_update(void *ctx,uint32_t id,float dt) {++updates;}
static HfApi sdk={.size=sizeof sdk,.version=20,.read=test_read,.write=test_write,.component_record=test_component,
    .log=trace,.global=test_global,.game_state=test_game_state,.is_authority=test_authority};
static void start_hunt(void)
{
    static const HfApi *ptr=&sdk;
    api=&sdk;owner=(HfMod*)&ptr;
    describe_entity=test_descriptor;unit_from_handle=test_handle;unit_resource_name=test_unit_resource;
    assassination_add_target=test_add;assassination_stage_original=test_stage;assassination_update_original=test_update;
    initialization_committed=runtime_core_ready=true;
    assassination_installed=assassination_records_ready=true;
    assassination_publication_fault=false;assassination_selected=assassination_row=62;
    assassination_stock_target=fixture_stock;assassination_target_offset=HUNT_FIELD;
    boss_resource=UINT64_C(0xeca27a95fef1afa7);unit_resource=UINT64_C(0xabcd01234567fedc);
    *descriptors=descriptor;behaviour_stage=1;descriptors[1]=&behaviour_stage;
    mode.mission=mission;set32(mission+0x14,1);
    set64(descriptor,fixture_kind);set32(descriptor+8,HUNT_MARKER);
    set32(manager+0x24,1);setptr(manager+0x50,descriptors);setptr(manager+0x60,instances[0]);
    set64(enemy,boss_resource);set32(enemy+8,HUNT_BOSS);set32(enemy+12,HUNT_UNIT);set32(enemy+16,0x7fff);
    memset(instances,0,sizeof instances);
    for (unsigned i=0;i<2;++i) {
        page_mode(pages[i],PAGE_READWRITE);memset(pages[i],0,4096);
        set64(pages[i]+HUNT_FIELD,fixture_stock);page_mode(pages[i],PAGE_READONLY);
    }
    test_state=HF_STATE_PREPARE_MISSION;
    assassination_state(NULL,&(HfStateEvent){.from=HF_STATE_SHIP,.to=test_state},NULL);
    live=pages[0];stride=2768;test_state=HF_STATE_MISSION;
    assassination_marker=HUNT_MARKER;assassination_spawned_target=HUNT_BOSS;
    boss=(BossInstance){.entity=HUNT_BOSS,.network=0x7fff};
    stages=updates=additions=writes_hunt=0;add_fault=write_fault=0;
}
static void leave_hunt(void)
{
    test_state=HF_STATE_PREPARE_SHIP;
    assassination_state(NULL,&(HfStateEvent){.from=HF_STATE_MISSION,.to=test_state},NULL);
}
static void normal_hunt(void)
{
    start_hunt();show_trace=true;
    assassination_bind_target();assassination_bind_target();assassination_bind_target();
    assassination_force_complete();
    assassination_update(descriptors,412,.016f);
    printf("readonly=%u writes=%u registered=%u native_count=%u helper=%u completed=%u\n",
        flags_at(live)==PAGE_READONLY,writes_hunt,assassination_target_bound,read32(instances[0]+8),additions,stages);
#ifdef REPRO_RC36
    CHECK(!assassination_target_bound && !writes_hunt && !additions && !stages && !assassination_complete);
    puts("REPRO rc36: read-only valid record refused before SDK write, no target, no completion");
#else
    CHECK(assassination_target_bound && read32(instances[0]+8)==1 && additions==1);
    CHECK(stages==1 && hunt_stage_submitted && !assassination_complete);
    assassination_force_complete();assassination_update(descriptors,412,.016f);CHECK(stages==1 && assassination_complete);
    CHECK(flags_at(live)==PAGE_READONLY);
#endif
    leave_hunt();show_trace=false;
    CHECK(read64(live+HUNT_FIELD)==fixture_stock && flags_at(live)==PAGE_READONLY);
}
#ifndef REPRO_RC36
static void rescan(void)
{
    hunt_next_check=0;assassination_bind_target();
}
static void edit_field(uint8_t *p,unsigned offset,HfRef value)
{
    page_mode(p,PAGE_READWRITE);set64(p+offset,value);page_mode(p,PAGE_READONLY);
}
static void check_not_bound(void)
{
    CHECK(!assassination_target_bound && !assassination_complete && !assassination_complete_pending);
    CHECK(!additions && !stages && !writes_hunt);
}

static void rejected_fields(void)
{
    start_hunt();
    const uint32_t marker=assassination_marker;
    assassination_marker=0;rescan();assassination_marker=marker;
    set32(mission+0x14,0);rescan();set32(mission+0x14,1);
    assassination_selected=10;rescan();assassination_selected=62;
    test_state=HF_STATE_PREPARE_MISSION;rescan();test_state=HF_STATE_MISSION;
    set32(enemy+12,0);rescan();set32(enemy+12,HUNT_UNIT);
    set64(enemy,99);rescan();set64(enemy,boss_resource);
    boss.network=789;rescan();boss.network=0x7fff;
    set64(descriptor,12);rescan();set64(descriptor,fixture_kind);
    set32(manager+0x24,257);rescan();set32(manager+0x24,1);
    setptr(manager+0x60,NULL);rescan();setptr(manager+0x60,instances);
    set32(instances[0]+8,256);rescan();set32(instances[0]+8,257);rescan();set32(instances[0]+8,0);
    stride=2784;rescan();stride=0;rescan();stride=2768;
    live=NULL;rescan();live=pages[0];
    assassination_target_offset=2768;rescan();assassination_target_offset=HUNT_FIELD+1;rescan();
    assassination_target_offset=HUNT_FIELD;
    edit_field(live,HUNT_FIELD,0xBAD);rescan();
    edit_field(live,HUNT_FIELD,fixture_stock);edit_field(live,0x18,fixture_stock);rescan();
    edit_field(live,0x18,0);
    page_mode(live,PAGE_NOACCESS);rescan();
    page_mode(live,PAGE_READONLY|PAGE_GUARD);rescan();CHECK(flags_at(live)&PAGE_GUARD);
    page_mode(live,PAGE_READONLY);
    assassination_force_complete();assassination_update(descriptors,412,.016f);
    check_not_bound();
    rescan();CHECK(hunt_registered() && additions==1);
    leave_hunt();
    puts("PASS rc37 guard: inactive, nonhost, prepare, missing/foreign unit, network, marker, list limits, stride, offset, alias, conflict, noaccess, guard and recovery");
}
static void sdk_faults(void)
{
    for (int fault=1;fault<=3;++fault) {
        start_hunt();write_fault=fault;
        rescan();
        CHECK(!additions && !assassination_target_bound && !stages);
        CHECK(read64(live+HUNT_FIELD)==fixture_stock && flags_at(live)==PAGE_READONLY);
        CHECK(writes_hunt==(fault==3 ? 2 : 1));
        rescan();CHECK(additions==1 && hunt_registered());
        write_fault=fault;leave_hunt();
        CHECK(hunt_filter_owned && read64(live+HUNT_FIELD)==unit_resource && flags_at(live)==PAGE_READONLY);
        CHECK(assassination_set_target_filter(false) && !hunt_filter_owned);
        CHECK(read64(live+HUNT_FIELD)==fixture_stock && flags_at(live)==PAGE_READONLY);
    }
    start_hunt();edit_field(live,HUNT_FIELD,unit_resource);rescan();
    CHECK(additions==1 && hunt_registered() && !writes_hunt && !hunt_filter_owned);
    leave_hunt();CHECK(!writes_hunt && read64(live+HUNT_FIELD)==unit_resource);
    start_hunt();rescan();edit_field(live,HUNT_FIELD,0x12345);leave_hunt();
    CHECK(read64(live+HUNT_FIELD)==0x12345 && writes_hunt==1);
    edit_field(live,HUNT_FIELD,fixture_stock);CHECK(assassination_set_target_filter(false));
    puts("PASS rc37 sdk: failed, silent and partial SDK writes on bind and restore, verified rollback, retry, preserve foreign references");
}

static void list_faults(void)
{
    start_hunt();
    uint8_t *r=instances[0];
    set32(r+8,1);set32(r+0x10,HUNT_UNIT);set64(r+0x18,0xABCDEF);
    rescan();check_not_bound();
    set32(r+8,2);set32(r+0x20,HUNT_UNIT);set64(r+0x28,fixture_stock);rescan();check_not_bound();
    set32(r+8,1);set64(r+0x18,fixture_stock);
    rescan();CHECK(hunt_registered() && !additions && read64(r+0x18)==unit_resource && read32(r+8)==1);
    rescan();CHECK(!additions && writes_hunt==2);leave_hunt();
    start_hunt();set32(r+8,1);set32(r+0x10,HUNT_UNIT);set64(r+0x18,unit_resource);
    rescan();CHECK(!additions && hunt_registered() && writes_hunt==1);leave_hunt();
    for (int fault=1;fault<=3;++fault) {
        start_hunt();add_fault=fault;rescan();
        CHECK(!assassination_target_bound && additions==1);
        assassination_force_complete();CHECK(!assassination_complete_pending);
        add_fault=0;
        if (fault==2) set64(r+0x18,unit_resource);
        if (fault==3) set32(r+8,1);
        rescan();CHECK(hunt_registered() && additions==(fault==1 ? 2 : 1) && read32(r+8)==1);
        for (unsigned i=0;i<100;++i) rescan();
        CHECK(read32(r+8)==1 && additions==(fault==1 ? 2 : 1));
        leave_hunt();
    }
    start_hunt();rescan();CHECK(additions==1);
    live=pages[1];memcpy(instances[1],instances[0],sizeof instances[0]);
    setptr(manager+0x60,instances[1]);
    page_mode(pages[0],PAGE_NOACCESS);
    rescan();CHECK(hunt_registered() && additions==1 && read64(live+HUNT_FIELD)==unit_resource);
    leave_hunt();CHECK(read64(live+HUNT_FIELD)==fixture_stock);
    CHECK(flags_at(pages[0])==PAGE_NOACCESS);
    puts("PASS rc37 list: existing target, stock conversion, duplicates, resource conflict, silent refusal, delayed count, 100 rescans, moved component and live list");
}

static void finish_cases(void)
{
    start_hunt();rescan();
    last_spell.start=1;last_spell.finishing=false;
    assassination_force_complete();CHECK(!assassination_complete_pending);
    last_spell.finishing=true;
    boss.entity=17;assassination_force_complete();CHECK(!assassination_complete_pending);boss.entity=HUNT_BOSS;
    boss.network=42;assassination_force_complete();CHECK(!assassination_complete_pending);boss.network=0x7fff;
    assassination_force_complete();assassination_force_complete();CHECK(assassination_complete_pending);
    /* The game recycles the victim; only the callback's own marker matters after the death was queued. */
    boss.entity=INVALID_ENTITY;last_spell=(LastSpell){0};
    uint8_t other[16]={0};void *other_ctx=other;
    set64(other,fixture_kind);set32(other+8,HUNT_MARKER+1);
    assassination_update(&other_ctx,412,.016f);assassination_update(NULL,412,.016f);
    assassination_update(descriptors,411,.016f);
    set64(other,123);set32(other+8,HUNT_MARKER);assassination_update(&other_ctx,412,.016f);
    CHECK(assassination_complete_pending && !stages && updates==4);
    nested_update=true;assassination_update(descriptors,412,.016f);nested_update=false;
    CHECK(stages==1 && !assassination_complete_pending && hunt_stage_submitted && !assassination_complete && updates==4);
    assassination_update(descriptors,412,.016f);
    CHECK(stages==1 && updates==5 && assassination_complete && !assassination_target_scope);leave_hunt();

    start_hunt();rescan();assassination_force_complete();
    assassination_stage(descriptors,412,2);
    assassination_update(descriptors,412,.016f);CHECK(stages==1 && !assassination_complete_pending && assassination_complete);leave_hunt();
    start_hunt();rescan();assassination_force_complete();
    descriptors[1]=NULL;assassination_update(descriptors,412,.016f);CHECK(assassination_complete_pending && !stages);
    descriptors[1]=&behaviour_stage;behaviour_stage=2;
    assassination_update(descriptors,412,.016f);CHECK(assassination_complete && !assassination_complete_pending && !stages);leave_hunt();
    start_hunt();rescan();assassination_force_complete();set32(mission+0x14,0);
    assassination_update(descriptors,412,.016f);CHECK(!assassination_complete_pending && !stages);leave_hunt();
    start_hunt();rescan();assassination_force_complete();const uint32_t generation=assassination_run_generation;
    leave_hunt();CHECK(!assassination_complete_pending && !assassination_target_bound && !assassination_marker && !hunt_filter_owned);
    start_hunt();CHECK(generation!=assassination_run_generation);assassination_update(descriptors,412,.016f);CHECK(!stages);
    rescan();CHECK(hunt_registered() && additions==1);
    assassination_force_complete();assassination_update(descriptors,412,.016f);CHECK(stages==1);
    leave_hunt();
    puts("PASS rc37 finish: active finale, wrong entity/network, stale and foreign contexts, duplicate kill, reentry, natural completion, host loss, abort and same-ID restart");
}

static uint64_t staged_resource;
static uint64_t test_spawn(void *manager_arg,uint32_t entity,uint64_t resource,const uint8_t *info,uint64_t a,uint64_t b)
{
    CHECK(entity==HUNT_BOSS);staged_resource=resource;return 1;
}
static void mapped_hunt(void)
{
    /* Build 25480438's standard objective is shared with this mod's text
     * definitions. Exercise the index path when no private SDK row exists. */
    start_hunt();
    uint8_t *state=calloc(1,0xf13000);
    uint8_t *table=VirtualAlloc(NULL,16384,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    CHECK(state && table);
    entity_store=state;setptr(state+0xf12478+92*8,table);
    set64(table+16,fixture_kind);set32(table+24,0);
    live=table+434*16;set64(live+HUNT_FIELD,fixture_stock);
    page_mode(live,PAGE_READONLY);
    assassination_spawned_target=0;assassination_native_spawn_original=test_spawn;
    assassination_anchor_ready=true;
    memset(assassination_anchor,0,sizeof assassination_anchor);
    uint8_t info[0x58]={0};
    memcpy(info+0x38,&(float){150},4);
    CHECK(assassination_native_spawn(NULL,HUNT_BOSS,fixture_stock,info,0,0)==1);
    CHECK(staged_resource==fixture_stock && !assassination_spawned_target);
    memcpy(info+0x38,&(float){4},4);
    CHECK(assassination_native_spawn(NULL,HUNT_BOSS,fixture_stock,info,0,0)==1);
    CHECK(staged_resource==boss_resource && assassination_spawned_target==HUNT_BOSS);
    set64(table+32,fixture_kind);rescan();check_not_bound();set64(table+32,0);
    set32(table+24,8192);rescan();check_not_bound();set32(table+24,0);
    rescan();CHECK(hunt_registered() && additions==1 && read64(live+HUNT_FIELD)==unit_resource);
    assassination_force_complete();assassination_update(descriptors,412,.016f);CHECK(stages==1);
    behaviour_stage=1;
    for (unsigned i=0;i<5;++i) {
        assassination_force_complete();assassination_update(descriptors,412,.016f);
        CHECK(!assassination_complete && !assassination_complete_pending && stages==1);
    }
    behaviour_stage=2;assassination_update(descriptors,412,.016f);CHECK(assassination_complete);
    leave_hunt();CHECK(read64(live+HUNT_FIELD)==fixture_stock && flags_at(live)==PAGE_READONLY);
    entity_store=NULL;live=pages[0];free(state);VirtualFree(table,0,MEM_RELEASE);
    puts("PASS rc37 mapped: authored region, pinned shared-record index, duplicate key, invalid row, delayed confirmation without re-submission, cleanup");
}
#endif
int main(void)
{
    for (unsigned i=0;i<2;++i) {
        pages[i]=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);CHECK(pages[i]);
    }
    normal_hunt();
#ifndef REPRO_RC36
    rejected_fields();sdk_faults();list_faults();finish_cases();mapped_hunt();
#endif
    for (unsigned i=0;i<2;++i) VirtualFree(pages[i],0,MEM_RELEASE);
    return 0;
}
