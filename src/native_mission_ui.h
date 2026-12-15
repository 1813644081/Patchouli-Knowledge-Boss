/* Formal task selection/preview routing. Always compiled with native missions;
 * extraction telemetry and verbose probes live separately in mission_probe.h. */
static HfFn_SelectObjectives mission_select_original;
static HfFn_TelemetrySelectedMission mission_selected_original;
static HfFn_LaunchMission mission_launch_original;
static HfFn_UpdateMissionCardDuration mission_card_original;
static bool mission_card_hook_requested;
static _Thread_local unsigned mission_ui_scope;

static uint32_t mission_select(uint8_t *inputs,uint32_t *ids,uint32_t *classes)
{
    if (!runtime_core_ready) return mission_select_original(inputs,ids,classes);
    uint32_t row=UINT32_MAX;
    read_value(inputs,8,&row,4);
    const bool keep=native_assassination_active() && !mission_ui_scope;
    if (assassination_installed && !assassination_generation_scope &&
        !assassination_enable_definition(row==assassination_row || keep))
        PW_LOG(api, owner,"[ASSASSINATION] objective definition update failed");
    uint32_t count=mission_select_original(inputs,ids,classes);
    if (assassination_installed && row==assassination_row && ids && count<=32) {
        unsigned kept=0;
        for (unsigned i=0;i<count;++i) if (ids[i]==assassination_stamp_id) {
            ids[0]=assassination_stamp_id;if (classes) classes[0]=0;kept=1;break;
        }
        if (!kept) PW_LOG(api, owner,"[ASSASSINATION] native selector rejected the main hunt objective");
        count=kept;
    }
    if (mission_ui_scope) assassination_selected=row;
    if (PATCHOULI_DIAGNOSTICS && mission_ui_scope)
        PW_LOG(api, owner,"[MISSION-UI] scope=%u row=%u objectives=%u",mission_ui_scope,row,count);
    return count;
}
static uint8_t mission_selected(void *ctx,uint8_t arg)
{
    if (!runtime_core_ready) return mission_selected_original(ctx,arg);
    const unsigned previous=mission_ui_scope;mission_ui_scope=1;
    const uint8_t result=mission_selected_original(ctx,arg);
    mission_ui_scope=previous;return result;
}
static void mission_launch(void *ctx)
{
    if (!runtime_core_ready) {mission_launch_original(ctx);return;}
    const unsigned previous=mission_ui_scope;mission_ui_scope=2;
    mission_launch_original(ctx);mission_ui_scope=previous;
}
static void mission_card(void *card,uint64_t unused,const uint8_t *mission)
{
    if (!runtime_core_ready) {mission_card_original(card,unused,mission);return;}
    uint16_t row=UINT16_MAX;
    if (!read_value(mission,0x1A,&row,sizeof row) || row>=162) {mission_card_original(card,unused,mission);return;}
    const bool previous=assassination_card_scope,other=assassination_other_card;
    assassination_card_scope=assassination_installed && !assassination_publication_fault && row==assassination_row;
    assassination_other_card=!assassination_card_scope;
    /* A hovered or nested card must not leave the shared objective pointing
     * at its icon. Preserve the selected hunt across a neighbouring card. */
    const bool was_enabled=assassination_definition_enabled;
    const bool scoped=assassination_installed && !assassination_publication_fault &&
        !assassination_generation_scope && was_enabled!=assassination_card_scope;
    if (scoped) assassination_enable_definition(assassination_card_scope);
    mission_card_original(card,unused,mission);
    if (scoped) assassination_enable_definition(was_enabled);
    assassination_card_scope=previous;
    assassination_other_card=other;
}
static bool install_native_mission_ui(HfMod *mod)
{
    /* SDK exposes these three as call-only. Retain the r79 build-specific
     * adapters only when the decoded current build matches each entry pin. */
    const bool select=mission_select_original || reviewed_hook(0x1756730u,"4C 8B DC 55 53 57 49 8D AB A8 F1 FF FF 48 81 EC 40 0F 00 00",(void *)mission_select,(void **)&mission_select_original);
    const bool table=mission_selected_original || reviewed_hook(0x148F2A0u,"40 55 57 41 55 41 57 48 8D AC 24 78 FD FF FF 48 81 EC 88 03 00 00",(void *)mission_selected,(void **)&mission_selected_original);
    const bool launch=mission_launch_original || reviewed_hook(0xAD0010u,"40 55 41 54 41 55 48 8D AC 24 10 ED FF FF B8 F0 13 00 00",(void *)mission_launch,(void **)&mission_launch_original);
    if(!mission_card_hook_requested)mission_card_hook_requested=HF_HOOK(mod,UpdateMissionCardDuration,mission_card,&mission_card_original)==0;
    const bool card=mission_card_hook_requested;
    return select && table && launch && card && mission_select_original && mission_selected_original && mission_launch_original && mission_card_original;
}
