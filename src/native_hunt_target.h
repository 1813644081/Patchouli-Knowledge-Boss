/* Native ObjectiveManager instance records, verified against build 25480438.
 * +0x60 -> 0x1078-byte records; +8 count; +0x10 {unit handle, flags, unit resource}. */
static uintptr_t assassination_instance(void)
{
    const void *manager=hf_global_ObjectiveManager(owner);
    uint32_t count;void *descriptors=NULL,*records=NULL;
    if (!assassination_marker || !manager || !read_value(manager,0x24,&count,4) || count>256 ||
        !read_value(manager,0x50,&descriptors,sizeof descriptors) || !descriptors ||
        !read_value(manager,0x60,&records,sizeof records) || !records) return 0;
    for (uint32_t i=0;i<count;++i) {
        void *descriptor=NULL;uint32_t entity;
        if (read_value(descriptors,i*sizeof descriptor,&descriptor,sizeof descriptor) &&
            read_value(descriptor,8,&entity,4) && entity==assassination_marker)
            return (uintptr_t)records+i*0x1078u;
    }
    return 0;
}

static bool assassination_listed_target(uint32_t entity)
{
    const uint32_t unit=entity_unit(entity);
    const uintptr_t instance=assassination_instance();uint32_t count;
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

static void assassination_bind_target(void)
{
    if (!native_assassination_active() || !assassination_spawned_target || assassination_target_bound ||
        !assassination_add_target || !host_mission() || !matches_boss(assassination_spawned_target)) return;
    const uint32_t unit=entity_unit(assassination_spawned_target);
    if (!unit || !unit_resource_name || unit_resource_name(unit)!=unit_resource) return;
    if (!assassination_set_target_filter(true)) {
        static unsigned reported;
        if (reported++<3) api->log(owner,"[AS-HUNT-FILTER] binding deferred: current target record unavailable or not writable");
        return;
    }
    const uintptr_t instance=assassination_instance();uint32_t count;
    if (!instance || !read_value((void *)instance,8,&count,4) || count>=256) return;
    for (uint32_t i=0;i<count;++i) {
        uint32_t id;HfRef resource;
        if (!read_value((void *)instance,0x10u+i*16u,&id,4) || id!=unit) continue;
        if (!read_value((void *)instance,0x18u+i*16u,&resource,8)) return;
        if (resource!=unit_resource && resource!=assassination_stock_target) {
            api->log(owner,"[ASSASSINATION] refusing conflicting target-list resource for unit %08x",id);
            return;
        }
        if (resource!=unit_resource && api->write(instance+0x18u+i*16u,&unit_resource,8)) return;
        assassination_target_bound=true;
        api->log(owner,"[ASSASSINATION] native target list already owns Patchouli %08x",id);
        return;
    }
    /* The native helper queries the actual unit's resource and keeps normal
     * kill/death flag handling. Completion is still behavior 412's decision. */
    assassination_add_target(hf_global_ObjectiveManager(owner),(void *)instance,unit,0,0);
    uint32_t added;HfRef resource;
    if (read_value((void *)instance,0x10u+count*16u,&added,4) && added==unit &&
        read_value((void *)instance,0x18u+count*16u,&resource,8) && resource==unit_resource) {
        assassination_target_bound=true;
        api->log(owner,"[ASSASSINATION] Patchouli %08x bound through native target list, index=%u",added,count);
    }
}

typedef void *(*AssassinationCountTargets)(void *,void *,uint32_t,uint32_t,uint8_t);
static AssassinationCountTargets assassination_count_original;
static void *assassination_count(void *manager,void *out,uint32_t index,uint32_t stage,uint8_t bounds)
{
    void *result=assassination_count_original(manager,out,index,stage,bounds);
    if (assassination_target_scope) {
        uint32_t counts[2];static uint32_t previous[2]={UINT32_MAX,UINT32_MAX};
        if (read_value(out,0,counts,sizeof counts) && memcmp(counts,previous,sizeof counts)) {
            memcpy(previous,counts,sizeof counts);
            api->log(owner,"[AS-HUNT-COUNT] objective=%08x target=%08x bound=%u total=%u remaining=%u",
                assassination_marker,assassination_spawned_target,assassination_target_bound,counts[0],counts[1]);
        }
    }
    return result;
}
