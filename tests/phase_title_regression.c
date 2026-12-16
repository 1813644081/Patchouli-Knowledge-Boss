/* Exercise the production transition, game tick, SDK draw callback, scoped
 * share rows and clock wrap with a controlled monotonic clock. */
#define main ai_fixture_entry
#include "boss_ai_regression.c"
#undef main

static HfScreen title_screen;
static HfApi title_api;
static unsigned opens,closes,hints,title_writes;
static uint32_t saved_bytes;
static PhaseTitleRow saved_row;
static uint64_t saved_key;
static bool refuse,opened;
static _Alignas(16) unsigned char hud[PW_FRAME_OFFSET+sizeof(PwHudFrame)];
static unsigned registrations;
static bool reject_phase_a;
static uint64_t title_hash(const char *key)
{
    if (!strcmp(key,PW_PHASE_NAME_A "#text")) return UINT64_C(0xd9be40de00000000);
    CHECK(!strcmp(key,PW_PHASE_NAME_B "#text"));return UINT64_C(0xc1c770c300000000);
}
static HfRef title_register(HfMod *mod,const HfEntityDef *def)
{
    ++registrations;
    CHECK(def->base==assassination_briefing_definition.base && !def->unit && !def->parts);
    if (!strcmp(def->name,PW_PHASE_NAME_A)) {
        CHECK(!strcmp(def->title,"Phase 2") && !strcmp(def->designation,"Phase 3"));
        return reject_phase_a ? 0 : 101;
    }
    CHECK(!strcmp(def->name,PW_PHASE_NAME_B) && !strcmp(def->title,"Phase 4") && !strcmp(def->designation,"Last Spell"));
    return 102;
}
static const uint8_t *title_resolve(uint32_t id)
{
    CHECK(assassination_ui_text_id(id)==id);
    switch (id) {
        case PW_PHASE_2_ID:return (const uint8_t *)phase_text_definitions[0].title;
        case PW_PHASE_3_ID:return (const uint8_t *)phase_text_definitions[0].designation;
        case PW_PHASE_4_ID:return (const uint8_t *)phase_text_definitions[1].title;
        case PW_LAST_SPELL_ID:return (const uint8_t *)phase_text_definitions[1].designation;
        default:CHECK(0);return NULL;
    }
}
static uintptr_t resolve_title_function(HfMod *mod,const char *fn)
{ CHECK(!strcmp(fn,"EngineText"));return (uintptr_t)title_resolve; }
static uint32_t dummy_slot(void *players,uint32_t player) {return 0;}
static int register_title(HfMod *mod,const HfScreen *s)
{
    CHECK(s->draw && !s->flags && !s->key && s->draw==draw_encounter_cues);
    title_screen=*s;
    return 17;
}
static void title_switch(HfMod *mod,int id,int visible)
{
    CHECK(id==17 && opened!=!!visible);
    opened=!!visible;
    if (opened) ++opens; else ++closes;
}
static float title_text(float x,float y,const char *s,float size,uint32_t face,uint32_t align,HfColour colour)
{
    if (!strcmp(s,"击败小恶魔以解除帕秋莉的无敌")) {
        CHECK(y==280 && face==HF_FACE_BODY);++hints;return 0;
    }
    CHECK(!"Unexpected custom title drawing");return 0;
}
static int title_set(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{
    if (key!=encounter_row_key(phase_title_key)) return 0;
    ++title_writes;
    CHECK(bytes==0 || bytes==sizeof(PhaseTitleRow));
    if (refuse) return 1;
    saved_key=key;saved_bytes=bytes;
    if (bytes) memcpy(&saved_row,data,sizeof saved_row);
    return 0;
}
static uint32_t title_get(HfMod *mod,uint64_t key,void *data,uint32_t cap)
{
    if (key!=saved_key) return 0;
    CHECK(cap>=sizeof saved_row);
    memcpy(data,&saved_row,sizeof saved_row);
    return saved_bytes;
}
static void picture(const char *want,bool want_hint)
{
    HfInput in={.size=sizeof in};
    HfDraw draw={.size=sizeof draw,.width=1920,.height=1080,.text=title_text};
    hints=0;
    CHECK(title_screen.draw(NULL,&draw,&in,.016f)==1 && hints==(unsigned)want_hint);
    in.closing=1;
    CHECK(!title_screen.draw(NULL,&draw,&in,.016f));
    memset(hud,0,sizeof hud);
    PwHudFrame *f=(PwHudFrame *)(hud+PW_FRAME_OFFSET);
    const bool proximity=pw_alert_until>(LONG64)fixture_time;
    pw_alert_submit(hud);pw_alert_submit(hud);
    CHECK(f->count==(unsigned)!!want+(unsigned)proximity);
    if (want) {
        const PwHudRow *line=&f->current[0];
        CHECK(!strcmp((const char *)title_resolve(line->id),want) && line->priority==1u);
        CHECK(!line->timed && !line->seconds && !memcmp(line->colour,pw_alert_events[0].colour,sizeof line->colour));
    }
    if (proximity) CHECK(f->current[!!want].id==PW_NEAR_TEXT_ID);
}
static void title_tick(ULONGLONG t,const char *want,bool hint)
{
    fixture_time=t;
    tick_encounter_cues(t);
    CHECK(opened==hint);
    picture(want,hint);
}
static void setup_title(void)
{
    reset();
    title_api=*api;
    static const HfApi *p=&title_api;
    owner=(HfMod *)&p;api=p;
    title_api.resource_hash=title_hash;title_api.register_entity=title_register;
    title_api.function=resolve_title_function;pw_alert_installed=true;pw_alert_slot_next=dummy_slot;
    pw_text_mask=1;registrations=0;reject_phase_a=true;pw_register_phase_texts();
    CHECK(registrations==2 && pw_text_mask==25 && !pw_alert_text_ready(PW_PHASE_2,fixture_time));
    reject_phase_a=false;pw_register_phase_texts();CHECK(pw_text_mask==31);
    pw_reset_alert();
    title_api.add_screen=register_title;title_api.screen_show=title_switch;
    title_api.share_set=title_set;title_api.share_get=title_get;
    boss.network=77;encounter_over=false;combat_clock_valid=true;combat_clock_offset=0;
    remote_finale_stage=0;encounter_written_count=0;next_shared_retry=0;pending_share_cursor=0;
    memset(pending_shared,0,sizeof pending_shared);
    refuse=false;reset_encounter_cues();saved_bytes=title_writes=0;
    opens=closes=0;register_encounter_cues();
}
static void test_titles(void)
{
    setup_title();
    title_tick(10000,NULL,false);
    step_phase(105001,150000,10001);title_tick(10002,NULL,false);
    step_phase(105000,150000,10003);title_tick(10004,"Phase 2",false);
    CHECK(saved_row.kind==2 && saved_row.until==30003 && saved_bytes==8);
    boss.has_target=false;
    step_phase(100000,150000,11000);title_tick(13000,"Phase 2",false);
    boss.has_target=true;
    title_tick(30002,"Phase 2",false);
    CHECK(!opens && !closes && title_writes==1);
    fixture_time=30003;picture(NULL,false); /* render expiry, even between ticks */
    title_tick(30003,NULL,false);CHECK(!closes && !saved_bytes);
    step_phase(75000,150000,30100);title_tick(30101,"Phase 3",true);
    step_phase(45000,150000,31000);title_tick(31000,"Phase 3",true);
    CHECK(boss.phase==3);
    title_tick(50100,NULL,true);CHECK(opened);
    familiar_defeated=true;
    step_phase(74000,150000,50252);title_tick(50252,NULL,false);
    step_phase(45000,150000,50300);title_tick(50301,"Phase 4",false);
    title_tick(70299,"Phase 4",false);title_tick(70300,NULL,false);
    CHECK(opens==closes && !saved_bytes);
    puts("PASS 70/50/30 percent, 19999/20000 ms, native HUD only, interlude independence, no Phase 1, no music retrigger");
}
static void test_overlap(void)
{
    setup_title();
    step_phase(105000,150000,10000);title_tick(10000,"Phase 2",false);
    step_phase(74500,150000,10002);title_tick(10003,"Phase 3",true);
    familiar_defeated=true;
    step_phase(44000,150000,10004);title_tick(10005,"Phase 4",false);
    CHECK(opens==1 && closes==1);
    InterlockedExchange64(&pw_alert_until,50000);
    picture("Phase 4",false);
    record_phase_title(PW_TITLE_LAST,10008);
    title_tick(10009,"Last Spell",false);
    CHECK(saved_row.kind==PW_TITLE_LAST && !saved_row.until);
    pw_reset_alert();picture("Last Spell",false);
    last_spell.start=10100;last_spell.waiting_target=true;
    title_tick(40000,"Last Spell",false);
    last_spell.finishing=true;title_tick(90101,"Last Spell",false);
    CHECK(opens==1 && closes==1);
    fixture_time+=1500;picture(NULL,false);
    title_tick(fixture_time+1,"Last Spell",false);
    reset_encounter_cues();CHECK(!opened && !phase_title_frame && !saved_bytes);
    picture(NULL,false);
    setup_title();
    step_phase(60000,150000,11000);title_tick(11001,"Phase 3",true);
    CHECK(boss.phase==3 && title_writes==1);
    reset_encounter_cues();CHECK(!opened && !phase_title_frame && !interlude_hint);
    puts("PASS direct skip, native stripes only, one or two rows, independent lease, Last Spell replaces Phase 4 with no countdown, cleanup");
}
static void test_peers(void)
{
    setup_title();
    const ULONGLONG t=UINT64_C(0xfffff800);
    refuse=true;
    step_phase(104000,150000,t);title_tick(t,"Phase 2",false);
    CHECK(!saved_bytes);
    refuse=false;retry_encounter_rows(t+100);
    CHECK(saved_bytes==sizeof saved_row && saved_row.kind==2 && saved_row.until==(uint32_t)(t+20000));
    memset(mission+0x14,0,4);authority=0;
    reset_encounter_cues();combat_clock_offset=6500;combat_clock_valid=false;
    title_tick(t+2000,NULL,false);
    combat_clock_valid=true;boss.phase=4; /* local guess does not select the title */
    title_tick(t+2200,"Phase 2",false);
    title_tick(t+13499,"Phase 2",false);
    title_tick(t+13500,NULL,false);
    saved_row.until+=(uint32_t)20000;
    title_tick(t+14500,NULL,false); /* delayed duplicate cannot renew */
    saved_bytes=3;title_tick(t+14700,NULL,false);
    saved_bytes=8;saved_row.kind=1;title_tick(t+14900,NULL,false);
    saved_row.kind=5;title_tick(t+15100,NULL,false);
    saved_row.kind=3;title_tick(t+16300,"Phase 3",false);
    saved_row.kind=2;title_tick(t+17200,"Phase 3",false);
    saved_row=(PhaseTitleRow){PW_TITLE_LAST,0};combat_clock_valid=false;
    title_tick(t+18100,"Last Spell",false);
    saved_row=(PhaseTitleRow){4,20000};title_tick(t+88100,"Last Spell",false);
    ++combat_epoch;title_tick(t+88300,NULL,false);
    --combat_epoch;++boss.network;title_tick(t+88600,NULL,false);
    --boss.network;combat_clock_valid=true;
    saved_row=(PhaseTitleRow){4,(uint32_t)(t+40000)};
    title_tick(t+88800,NULL,false);
    saved_row=(PhaseTitleRow){PW_TITLE_LAST,0};title_tick(t+89000,"Last Spell",false);
    saved_bytes=0;title_tick(t+89200,NULL,false);
    CHECK(opens==closes);
    puts("PASS retry, late join, unsynchronised clock, 32-bit rollover, 8-byte row, stale data, new encounter, Last Spell end");
}
static void test_occupied_slots(void)
{
    for (unsigned free_at=15000;free_at<=20000;free_at+=5000) {
        setup_title();
        const ULONGLONG start=fixture_time;
        step_phase(105000,150000,start);
        for (unsigned age=0;age<free_at;age+=100) {
            fixture_time=start+age;
            tick_encounter_cues(fixture_time);
            PwHudFrame *f=(PwHudFrame *)(hud+PW_FRAME_OFFSET);
            memset(f,0,sizeof *f);
            f->count=2;
            f->current[0]=(PwHudRow){.id=0x389217cf,.priority=10};
            f->current[1]=(PwHudRow){.id=0xcec6472f,.priority=0};
            pw_alert_submit(hud);
            CHECK(f->count==2);
        }
        fixture_time=start+free_at;
        /* No new game tick: the native collector itself must enforce expiry. */
        picture(free_at==15000 ? "Phase 2" : NULL,false);
        if (free_at==15000) title_tick(start+19999,"Phase 2",false);
        fixture_time=start+20000;picture(NULL,false);
        title_tick(start+20500,NULL,false);
        CHECK(!opens && !closes);
    }
    puts("PASS occupied native slots: free at 15s gives only 5s, free at 20s never posts, no replay");
}
int main(void)
{
    test_titles();test_overlap();test_peers();test_occupied_slots();return 0;
}
