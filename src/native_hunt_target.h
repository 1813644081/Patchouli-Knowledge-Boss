/* Native ObjectiveManager instance records, verified against build 25480438.
 * +0x60 -> 0x1078-byte records; +8 count; +0x10 {unit handle, flags, unit resource}. */
static uintptr_t assassination_find_instance(void **resolved_manager)
{
    void *manager=hf_global_ObjectiveManager(owner);
    uint32_t count;void *descriptors=NULL,*records=NULL;
    if (!assassination_marker || !manager || !read_value(manager,0x24,&count,4) || count>256 ||
        !read_value(manager,0x50,&descriptors,sizeof descriptors) || !descriptors ||
        !read_value(manager,0x60,&records,sizeof records) || !records) return 0;
    for (uint32_t i=0;i<count;++i) {
        void *descriptor=NULL;uint32_t entity;HfRef kind=0;
        if (read_value(descriptors,i*sizeof descriptor,&descriptor,sizeof descriptor) &&
            read_value(descriptor,8,&entity,4) && entity==assassination_marker &&
            read_value(descriptor,0,&kind,8) && kind==hunt_objective_kind) {
            if ((uintptr_t)records>UINTPTR_MAX-(i+1u)*0x1078u) return 0;
            if (resolved_manager) *resolved_manager=manager;
            return (uintptr_t)records+i*0x1078u;
        }
    }
    return 0;
}

static bool assassination_listed_target(uint32_t entity)
{
    const uint32_t unit=entity_unit(entity);
    const uintptr_t instance=assassination_find_instance(NULL);uint32_t count;
    if (!unit || !instance || !read_value((void *)instance,8,&count,4) || count>256) return false;
    for (uint32_t i=0;i<count;++i) {
        uint32_t id;HfRef resource;
        if (read_value((void *)instance,0x10u+i*16u,&id,4) && id==unit &&
            read_value((void *)instance,0x18u+i*16u,&resource,8) && resource==assassination_stock_target) return true;
    }
    return false;
}

static bool assassination_authored_target(uint32_t entity,const void *info)
{
    if (!native_assassination_active() || assassination_spawned_target || assassination_target_requested || !api->game_state) return false;
    const uint32_t state=api->game_state(owner);
    if (state!=HF_STATE_PREPARE_MISSION && state!=HF_STATE_MISSION) return false;
    if (assassination_listed_target(entity)) return true;
    /* Authored enemies stream after MISSION, often only when approached.
     * Only this hunt's marker area can supply the fallback target. */
    float point[3];
    if (!assassination_anchor_ready || !read_value(info,0x38,point,sizeof point)) return false;
    float distance=0;
    for (unsigned a=0;a<3;++a) {
        if (!isfinite(point[a]) || fabsf(point[a])>100000) return false;
        const float d=point[a]-assassination_anchor[a];distance+=d*d;
    }
    return distance<=75.0f*75.0f;
}

typedef struct {
    uint32_t generation,marker,entity,unit,network;
} HuntBinding;
static HuntBinding hunt_bound;
#if !PATCHOULI_PLAYER
static unsigned hunt_binding_reports;
static const char *hunt_binding_reason;
#endif
static ULONGLONG hunt_next_check;
static bool hunt_binding_busy;
#if PATCHOULI_PLAYER
#define hunt_wait(reason) ((void)0)
#else
static void hunt_wait(const char *reason)
{
    if (hunt_binding_reason && !strcmp(hunt_binding_reason,reason)) return;
    hunt_binding_reason=reason;
    if (hunt_binding_reports++<12)
        PW_LOG(api, owner,"[AS-HUNT-BIND] waiting=%s run=%u marker=%08x entity=%08x",
            reason,assassination_run_generation,assassination_marker,assassination_spawned_target);
}
#endif
static bool hunt_registered(void)
{
    return assassination_target_bound && hunt_bound.unit && hunt_bound.generation==assassination_run_generation &&
        hunt_bound.marker==assassination_marker && hunt_bound.entity==assassination_spawned_target;
}

/* Search the counted list, not the bytes after its end. The manager can
 * reallocate the array and the helper is not required to append in order. */
typedef struct {
    void *manager;
    uintptr_t instance;
    uint32_t count;
    uintptr_t field;
    HfRef resource;
} HuntList;
static bool hunt_list(uint32_t unit,HuntList *out)
{
    HuntList row={0};
    row.instance=assassination_find_instance(&row.manager);
    if (!row.instance || !read_value((void *)row.instance,8,&row.count,4) || row.count>256) return false;
    for (uint32_t i=0;i<row.count;++i) {
        uint32_t id=0;
        if (!read_value((void *)row.instance,0x10u+16u*i,&id,4)) return false;
        if (id!=unit) continue;
        if (row.field || !read_value((void *)row.instance,0x18u+16u*i,&row.resource,8)) return false;
        row.field=row.instance+0x18u+16u*i;
    }
    *out=row;
    return true;
}
static bool hunt_live_unit(uint32_t entity,uint32_t unit)
{
    if (!entity || entity==INVALID_ENTITY || entity!=assassination_spawned_target ||
        entity!=boss.entity || !matches_boss(entity) || !unit || entity_unit(entity)!=unit ||
        !unit_resource_name || unit_resource_name(unit)!=unit_resource) return false;
    uint32_t network=0;
    return !boss.network || boss.network>=INVALID_NETWORK ||
        (read_value(describe_entity(entity),16,&network,4) && network==boss.network);
}
static void hunt_try_binding(void)
{
    const uint32_t entity=assassination_spawned_target,unit=entity_unit(entity);
    if (!hunt_live_unit(entity,unit)) {hunt_wait("unit");return;}
    const HuntBinding candidate={assassination_run_generation,assassination_marker,entity,unit,boss.network};
    if (assassination_target_bound && (!hunt_registered() || unit!=hunt_bound.unit ||
        boss.network!=hunt_bound.network)) {hunt_wait("identity-changed");return;}
    HuntList row={0};
    if (!hunt_list(unit,&row)) {hunt_wait("objective-or-list");return;}
    if (row.field && row.resource!=unit_resource && row.resource!=assassination_stock_target) {
        hunt_wait("list-resource-conflict");return;
    }
    if (!row.field && (row.count>=256 || !writable_record((void *)(row.instance+8),8+16*(row.count+1)))) {
        hunt_wait("list-full-or-readonly");return;
    }
    if (!assassination_set_target_filter(true)) return;
    HuntList check={0};
    if (!hunt_list(unit,&check) || row.manager!=check.manager || row.instance!=check.instance ||
        row.count!=check.count || row.field!=check.field || row.resource!=check.resource ||
        candidate.generation!=assassination_run_generation || candidate.marker!=assassination_marker ||
        !hunt_live_unit(entity,unit)) {hunt_wait("list-changed");return;}
    if (!row.field) {
        /* Use the original helper only after verifying both the component
         * filter and the live, writable list belonging to this objective. */
        assassination_add_target(row.manager,(void *)row.instance,unit,0,0);
    } else if (row.resource!=unit_resource && !hunt_write_ref(row.field,row.resource,unit_resource,false)) {
        hunt_wait("existing-entry-write");return;
    }
    HuntList result={0};
    if (candidate.generation!=assassination_run_generation || candidate.marker!=assassination_marker ||
        !native_assassination_active() || !hunt_live_unit(entity,unit) ||
        !hunt_list(unit,&result) || !result.field || result.resource!=unit_resource ||
        !assassination_set_target_filter(true)) {hunt_wait("list-readback");return;}
    const bool first=!assassination_target_bound;
    hunt_bound=candidate;PW_DEV(hunt_binding_reason=NULL);
    assassination_target_bound=true;
    if (first || !row.field || row.resource!=unit_resource)
        PW_LOG(api, owner,"[ASSASSINATION] Patchouli %08x bound through native target list, run=%u marker=%08x entity=%08x network=%08x count=%u path=%s",
            unit,candidate.generation,candidate.marker,candidate.entity,candidate.network,result.count,
            !row.field ? "add" : row.resource==unit_resource ? "existing" : "convert");
}
static void assassination_bind_target(void)
{
    if (!native_assassination_active() || !assassination_spawned_target ||
        !assassination_add_target || assassination_complete_pending || assassination_complete || hunt_stage_submitted ||
        hunt_binding_busy || !api->game_state || api->game_state(owner)!=HF_STATE_MISSION ||
        !host_mission() || (assassination_target_bound && last_spell.finishing)) return;
    const ULONGLONG now=GetTickCount64();
    if (now<hunt_next_check) return;
    hunt_next_check=now+150u;
    if (!assassination_marker) {hunt_wait("marker");return;}
    if (api->is_authority && api->is_authority(owner,assassination_spawned_target)!=1) {
        hunt_wait("authority");return;
    }
    hunt_binding_busy=true;
    hunt_try_binding();
    hunt_binding_busy=false;
    hunt_next_check=now+(assassination_target_bound ? 1000u : 150u);
}

#if !PATCHOULI_PLAYER
typedef void *(*AssassinationCountTargets)(void *,void *,uint32_t,uint32_t,uint8_t);
static AssassinationCountTargets assassination_count_original;
static void *assassination_count(void *manager,void *out,uint32_t index,uint32_t stage,uint8_t bounds)
{
    void *result=assassination_count_original(manager,out,index,stage,bounds);
    if (assassination_target_scope) {
        uint32_t counts[2];static uint32_t previous[2]={UINT32_MAX,UINT32_MAX},run,marker,bound;
        if (run!=assassination_run_generation || marker!=assassination_marker || bound!=assassination_target_bound) {
            run=assassination_run_generation;marker=assassination_marker;bound=assassination_target_bound;
            previous[0]=previous[1]=UINT32_MAX;
        }
        if (read_value(out,0,counts,sizeof counts) && memcmp(counts,previous,sizeof counts)) {
            memcpy(previous,counts,sizeof counts);
            PW_LOG(api, owner,"[AS-HUNT-COUNT] objective=%08x target=%08x bound=%u total=%u remaining=%u",
                assassination_marker,assassination_spawned_target,assassination_target_bound,counts[0],counts[1]);
        }
    }
    return result;
}
#endif
