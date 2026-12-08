/* Opt-in integration test for the encounter on the stock defense map. */
enum { ASSASSINATION_WAIT_MS = 90000u, ASSASSINATION_POINTS = 32 };
static const HfRef defense_rocket = UINT64_C(0x7839BE4EDE24B92D);
static const uint64_t assassination_share_key = UINT64_C(0x7061746368617331);
static struct {
    ULONGLONG landed, deadline, next_sample, next_update, next_shuttle;
    uint32_t rocket, initial_player, victim, shuttle, state, count;
    float first_foot[3], candidates[ASSASSINATION_POINTS][3];
} assassination;
static int assassination_screen;
static bool assassination_screen_open;
static volatile LONG assassination_hud;

static bool illuminate_defense(void)
{
    uint32_t faction;
    return assassination.rocket != 0 && mission_level() == 10 &&
        read_value(hf_global_HiveMindManager(owner),0x518BCu,&faction,sizeof faction) && faction == 4;
}

static void assassination_landed(uint32_t entity)
{
    if (assassination.landed || !entity || entity == INVALID_ENTITY || !host_mission()) return;
    assassination.landed=GetTickCount64();
    assassination.initial_player=entity;
}

static int draw_assassination(void *user,const HfDraw *draw,const HfInput *input,float dt)
{
    (void)user; (void)dt;
    if (input->closing) return 0;
    const uint32_t status=(uint32_t)InterlockedCompareExchange(&assassination_hud,0,0);
    if (!status) return 1;
    const float x=draw->width*.5f;
    draw->text(x,48,"斩首邪能术士首领",20,HF_FACE_TITLE,HF_ALIGN_CENTRE,HF_RGBA(225,198,255,255));
    char line[64];
    if (status<=90) snprintf(line,sizeof line,"目标将在 %02u:%02u 后出现",status/60,status%60);
    else if (status==91) snprintf(line,sizeof line,"击杀帕秋莉·诺蕾姬");
    else if (status==92) snprintf(line,sizeof line,"帕秋莉已击败");
    else snprintf(line,sizeof line,"目标正在出现");
    draw->text(x,72,line,16,HF_FACE_BODY,HF_ALIGN_CENTRE,HF_RGBA(237,225,247,255));
    return 1;
}

static void show_assassination(uint32_t status)
{
    const bool visible=status!=0;
    InterlockedExchange(&assassination_hud,(LONG)status);
    if (assassination_screen && visible!=assassination_screen_open && api->screen_show) {
        api->screen_show(owner,assassination_screen,visible);
        assassination_screen_open=visible;
    }
}

static void register_assassination_hud(void)
{
    if (!api->add_screen || !api->screen_show) return;
    const HfScreen screen={.size=sizeof screen,.name="Patchouli Assassination Test",.key=0,.flags=0,.draw=draw_assassination};
    assassination_screen=api->add_screen(owner,&screen);
}

static void reset_assassination(void)
{
    memset(&assassination,0,sizeof assassination);
    show_assassination(0);
    if (host_mission() && api->share_set) encounter_share_set(owner,assassination_share_key,NULL,0);
}

static bool sample_assassination_ground(uint32_t entity)
{
    float ground[3];
    if (!living_avatar(entity) || !entity_position(entity,ground)) return false;
    if (!assassination.count) memcpy(assassination.first_foot,ground,sizeof ground);
    if (horizontal_range(ground,assassination.first_foot)>44.0f ||
        fabsf(ground[2]-assassination.first_foot[2])>7.0f) return false;
    for (unsigned i=0;i<assassination.count;++i)
        if (horizontal_range(ground,assassination.candidates[i])<5.0f) return true;
    if (assassination.count<ASSASSINATION_POINTS)
        memcpy(assassination.candidates[assassination.count++],ground,sizeof ground);
    return true;
}

static void assassination_confirm_death(uint32_t victim)
{
    if (assassination.state!=91 || !victim || victim!=assassination.victim || !host_mission()) return;
    assassination.state=92;
    assassination.next_update=0;
    api->log(owner,"Assassination test target %08x died; requesting transport Pelican",victim);
}

static void tick_assassination(ULONGLONG now)
{
    if (!host_mission()) {
        if (now<assassination.next_update) return;
        assassination.next_update=now+150u;
        uint32_t status=0;
        if (api->share_get) encounter_share_get(owner,assassination_share_key,&status,sizeof status);
        show_assassination(status<=93 ? status : 0);
        return;
    }
    if (!assassination.state) {
        if (!illuminate_defense() || !assassination.landed ||
            !sample_assassination_ground(assassination.initial_player)) return;
        assassination.deadline=assassination.landed+ASSASSINATION_WAIT_MS;
        assassination.state=90;
        api->log(owner,"Assassination test: first landing recorded, 90 s countdown, native defense director active");
    }
    if (assassination.state<=90 && now>=assassination.next_sample) {
        assassination.next_sample=now+700u;
        const unsigned players=poll_world_avatars();
        for (unsigned i=0;i<players;++i) sample_assassination_ground(world_avatars[i]);
    }
    if (assassination.state<=90 && now>=assassination.deadline && can_spawn_boss(10,now)) {
        next_patrol_attempt=now+1250u;
        /* Select a position already visited by a player on the defense map. */
        const unsigned sample=(unsigned)((assassination.landed ^ now) % assassination.count);
        memcpy(monolith_anchor,assassination.candidates[sample],sizeof monolith_anchor);
        monolith_anchor[2]+=3.0f;
        monolith_anchor_ready=true;
        const uint32_t accepted=spawn_boss_at(monolith_anchor);
        if (accepted) {
            assassination.victim=accepted;
            assassination.state=91;
        }
    }
    if (assassination.state==92 && !assassination.shuttle && api->spawn_pelican && now>=assassination.next_shuttle) {
        HfPelicanCall call={.size=sizeof call,.hover_seconds=12.0f};
        memcpy(call.position,assassination.first_foot,sizeof call.position);
        const int result=api->spawn_pelican(owner,&call,&assassination.shuttle);
        assassination.next_shuttle=now+700u;
        if (result!=HF_ACT_WAITING) {
            if (!assassination.shuttle) assassination.shuttle=UINT32_MAX;
            api->log(owner,"Assassination test transport Pelican result %d, entity %08x",result,assassination.shuttle);
        }
    }
    if (now<assassination.next_update) return;
    assassination.next_update=now+150u;
    uint32_t status=assassination.state;
    if (status<=90) status=now>=assassination.deadline ? 93u : (uint32_t)((assassination.deadline-now+999u)/1000u);
    show_assassination(status);
    if (api->share_set) encounter_share_set(owner,assassination_share_key,&status,sizeof status);
}
