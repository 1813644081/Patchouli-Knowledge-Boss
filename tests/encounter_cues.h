/* Exercise the real draw callback, including frames on which the SDK may
 * still have a closing screen. Only the interlude hint and flash may draw. */
static HfScreen cues_test_screen;
static unsigned cues_shows,cues_hides,cues_labels,cues_screens,cues_bytes,cues_bits;
static uint64_t cues_key;

static int capture_effects(HfMod *mod,const HfScreen *screen)
{
    (void)mod;
    assert(!screen->key && !screen->flags && screen->draw==draw_encounter_cues);
    assert(!strcmp(screen->name,"Patchouli Encounter Effects"));
    cues_test_screen=*screen;++cues_screens;return 12;
}
static int reject_banner(HfMod *mod,const char *source,uint32_t kind)
{(void)mod;(void)source;(void)kind;assert(!"unexpected XAML overlay");return 0;}
static void cue_switch(HfMod *mod,int screen,int visible)
{
    (void)mod;assert(screen==12);
    if (visible) ++cues_shows;else ++cues_hides;
}
static float cue_label(float x,float y,const char *text,float size,uint32_t face,uint32_t align,HfColour colour)
{
    (void)x;(void)y;(void)size;(void)face;(void)align;(void)colour;
    assert(!strcmp(text,"击败小恶魔以解除帕秋莉的无敌"));
    ++cues_labels;return 0;
}
static int capture_cues(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{
    (void)mod;
    assert(key==encounter_row_key(encounter_cue_key));
    assert(!bytes || bytes==sizeof(uint32_t));
    cues_bits=0;cues_key=key;cues_bytes=bytes;
    if (bytes) memcpy(&cues_bits,data,bytes);
    assert(!(cues_bits&~(CUE_GLOBE|CUE_INTERLUDE)));
    return 0;
}
static uint32_t retrieve_cues(HfMod *mod,uint64_t key,void *data,uint32_t capacity)
{
    (void)mod;
    if (key==encounter_row_key(phase_title_key)) {assert(capacity==sizeof(PhaseTitleRow));return 0;}
    assert(capacity==sizeof(uint32_t));
    if (key!=cues_key || !cues_bytes) return 0;
    memcpy(data,&cues_bits,sizeof cues_bits);return cues_bytes;
}
static void test_encounter_cues(HfApi *mock)
{
    HfApi original=*mock;
    mock->add_screen=capture_effects;mock->screen_show=cue_switch;mock->ui_open=reject_banner;
    mock->share_set=capture_cues;mock->share_get=retrieve_cues;
    register_encounter_cues();assert(cues_screens==1 && !cues_shows && !cue_screen_open);
    HfInput input={.size=sizeof input};
    HfDraw draw={.size=sizeof draw,.width=1920,.height=1080,.rect=blind_rect,.text=cue_label};
    const BossInstance prior=boss;
    const uint32_t epoch=combat_epoch;
    const bool old_defeated=familiar_defeated,old_native=shield_has_native_body;
    boss=(BossInstance){.entity=301,.network=31,.has_target=true,.phase=1};
    combat_epoch=789;encounter_over=false;familiar_defeated=false;
    ULONGLONG t=GetTickCount64();
    for (unsigned phase=1;phase<=4;++phase) {
        boss.phase=phase;boss.shield=phase_shield_max(phase);shield_has_native_body=phase>=2;
        familiar_defeated=phase>=3;
        tick_encounter_cues(t+=151);
        assert(cues_bytes==4 && cues_bits==(phase>=2?CUE_GLOBE:0) && !remote_globe_visible);
        assert(cues_test_screen.draw(NULL,&draw,&input,0)==1);
        assert(!cues_shows && !cues_labels && !blind_draws);
    }
    /* Repeatedly acquire and lose the player while the shield is active.
     * Only the world effect may change. No screen should ever be opened. */
    for (unsigned repeat=0;repeat<20;++repeat) {
        boss.has_target=false;tick_encounter_cues(t+=151);
        assert(!cues_bits && !cue_screen_open && !interlude_hint);
        assert(cues_test_screen.draw(NULL,&draw,&input,0)==1);
        boss.has_target=true;tick_encounter_cues(t+=151);
        assert(cues_bits==CUE_GLOBE && !cue_screen_open);
        assert(cues_test_screen.draw(NULL,&draw,&input,0)==1);
        assert(!cues_shows && !cues_labels && !blind_draws);
    }
    /* An ordinary shield hit never sends a health number or opens a panel. */
    boss.shield=1;tick_encounter_cues(t+=151);assert(cues_bits==CUE_GLOBE && !cues_shows);
    boss.phase=3;familiar_defeated=false;familiar_entity=401;
    tick_encounter_cues(t+=151);
    assert(cues_bits==(CUE_GLOBE|CUE_INTERLUDE) && cues_shows==1);
    cues_test_screen.draw(NULL,&draw,&input,0);
    assert(cues_labels==1 && !blind_draws);
    tick_encounter_cues(t+=151);assert(cues_shows==1);
    familiar_defeated=true;familiar_entity=0;tick_encounter_cues(t+=151);
    assert(cues_hides==1 && !cue_screen_open);
    assert(cues_bits==CUE_GLOBE);
    /* Joiner: the world globe has no dependency on a visible UI. */
    memset(mission+0x14,0,4);tick_encounter_cues(t+=151);
    assert(remote_globe_visible && !cue_screen_open && !interlude_hint);
    ++combat_epoch;tick_encounter_cues(t+=151);assert(!remote_globe_visible);
    --combat_epoch;cues_bits=UINT32_MAX;tick_encounter_cues(t+=151);
    assert(!remote_globe_visible && !cue_screen_open);
    cues_bits=CUE_GLOBE;cues_bytes=3;tick_encounter_cues(t+=151);assert(!remote_globe_visible);
    cues_bytes=4;tick_encounter_cues(t+=151);assert(remote_globe_visible);
    remote_finale_stage=1;tick_encounter_cues(t+=151);assert(!remote_globe_visible);
    remote_finale_stage=0;memcpy(mission+0x14,&(uint32_t){1},4);
    boss.shield=0;tick_encounter_cues(t+=151);assert(!cues_bits);
    /* Only the full-screen flash is drawn while the player is blinded. */
    const ULONGLONG now=GetTickCount64();
    finale_blind_visual.avatar=101;finale_blind_visual.start=now-100;finale_blind_visual.end=now+1900;
    tick_encounter_cues(t+=151);assert(cue_screen_open && cues_shows==2);
    cues_test_screen.draw(NULL,&draw,&input,0);assert(blind_draws==1 && cues_labels==1);
    input.closing=1;assert(!cues_test_screen.draw(NULL,&draw,&input,0) && blind_draws==1);
    clear_finale_blind_visual();tick_encounter_cues(t+=151);
    assert(!cue_screen_open && cues_hides==2);
    reset_encounter_cues();assert(!cues_bytes && !next_cue_sync && !remote_globe_visible && !interlude_hint);
    assert(!cue_screen_open && cues_hides==2);
    /* Join during the interlude. A new identity or epoch must suppress
     * the stale hint and globe before fresh host data is available. */
    input=(HfInput){.size=sizeof input};
    boss.phase=3;boss.shield=123;familiar_defeated=false;familiar_entity=401;
    tick_encounter_cues(t+=151);
    assert(cues_bits==(CUE_GLOBE|CUE_INTERLUDE) && cue_screen_open);
    memset(mission+0x14,0,4);reset_encounter_cues();
    assert(!cue_screen_open && cues_bytes==4);
    tick_encounter_cues(t+=151);
    assert(remote_globe_visible && cue_screen_open && interlude_hint);
    assert(cues_test_screen.draw(NULL,&draw,&input,0)==1 && cues_labels==2 && blind_draws==1);
    ++boss.network;tick_encounter_cues(t+=151);
    assert(!remote_globe_visible && !cue_screen_open && !interlude_hint);
    --boss.network;tick_encounter_cues(t+=151);
    assert(remote_globe_visible && cue_screen_open && interlude_hint);
    ++combat_epoch;tick_encounter_cues(t+=151);
    assert(!remote_globe_visible && !cue_screen_open && !interlude_hint);
    assert(cues_test_screen.draw(NULL,&draw,&input,0)==1 && cues_labels==2 && blind_draws==1);
    --combat_epoch;memcpy(mission+0x14,&(uint32_t){1},4);reset_encounter_cues();
    assert(cues_shows==cues_hides && !cues_bytes && !encounter_written_count);
    familiar_entity=0;
    boss=prior;combat_epoch=epoch;familiar_defeated=old_defeated;shield_has_native_body=old_native;
    *mock=original;cue_screen=0;blind_draws=0;
    puts("PASS 20 reacquisitions, interlude join and stale network/epoch suppression");
    puts("PASS combat cues: no bars, numeric labels or proximity banner in four phases; 4-byte flags, globe, interlude hint, flash and cleanup");
}
