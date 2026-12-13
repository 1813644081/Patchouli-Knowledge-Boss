/* Koakuma has a single world-space target per frame. The motion row, when
 * present, and the post-animation root consume the SAME bounded, swept step.
 * Neither callback is allowed to advance the orbit. The sample's index holds
 * the summon generation, never a cached engine array subscript. */
static BossMotionMailbox familiar_root_command;
#if !PATCHOULI_PLAYER
static volatile LONG familiar_motion_updates;
#endif
static bool familiar_owner(void);
static float familiar_distance(const float a[3],const float b[3])
{
    return hypotf(horizontal_range(a,b),a[2]-b[2]);
}
static bool familiar_root_sample(uint32_t unit,void *object,BossMotionSample *cmd)
{
    if (!unit || unit!=(uint32_t)InterlockedCompareExchange(&familiar_unit,0,0) ||
        !InterlockedCompareExchange(&familiar_root_active,0,0) || !initialization_committed ||
        !runtime_core_ready || !boss_motion_sample(&familiar_root_command,cmd) ||
        cmd->unit!=unit || cmd->epoch!=combat_epoch || cmd->index!=familiar_life.generation ||
        cmd->entity!=familiar_life.entity || cmd->network!=familiar_life.network ||
        !familiar_object_current(unit,object)) return false;
    const ULONGLONG now=GetTickCount64();
    return now>=cmd->tick && now-cmd->tick<=180 && !familiar_defeated && !last_spell.start &&
        (cmd->drive==XY_READY ? familiar_owner() && api->is_authority(owner,cmd->entity)==1 :
                               cmd->drive==XY_IDLE && !host_simulates_boss());
}
static bool familiar_apply_root(uint32_t unit,void *object)
{
    BossMotionSample cmd;
    if (!familiar_root_sample(unit,object,&cmd)) return false;
    _Alignas(16) float point[4]={cmd.point[0],cmd.point[1],cmd.point[2],0};
    /* Ordinary pose updates must not teleport individual physics limbs. */
    if (set_local_position) set_local_position(unit,0,point);
    else if (unit_teleport_local_position) unit_teleport_local_position(unit,0,point);
    else return false;
    return familiar_object_current(unit,object) && cmd.index==familiar_life.generation &&
        cmd.epoch==combat_epoch && InterlockedCompareExchange(&familiar_root_active,0,0);
}
static void familiar_motion_commit(HfMotionManager *manager,uint32_t index,const void *descriptor)
{
    BossMotionSample cmd;
    uint32_t unit=0,network=0,mapped=UINT32_MAX,flags=0,entity=0;
    HfRef resource=0;
    int32_t parent=0;
    float source[3],resolved[3];
    uint32_t mode=0;
    if (!manager || !descriptor || !unit_from_handle || !manager->sources || !manager->positions ||
        !manager->records || index>=manager->count || manager->count>65536 ||
        !read_value(descriptor,12,&unit,4) || !unit ||
        !familiar_root_sample(unit,unit_from_handle(unit),&cmd) || cmd.drive!=XY_READY ||
        hf_global_MotionManager(owner)!=manager ||
        !native_index((const uint8_t *)manager+0x48a0u,cmd.entity,&mapped) || mapped!=index ||
        !read_value(descriptor,0,&resource,8) || resource!=familiar_resource ||
        !read_value(descriptor,8,&entity,4) || entity!=cmd.entity ||
        !read_value(descriptor,16,&network,4) || network!=cmd.network ||
        !read_value(descriptor,20,&flags,4) || !(flags&1u) ||
        !read_value(manager->records,(size_t)index*0x84u+0x3cu,&parent,4) || parent!=-1) return;
    uint8_t *src=(uint8_t *)manager->sources+(size_t)index*0x2cu;
    uint8_t *dst=(uint8_t *)manager->positions+(size_t)index*0xa4u;
    /* Independent movement only. Never drag a stale native record across a
     * door, a reassigned unit, a parent attachment or a changed world. */
    if (!read_value(src,0x1c,&mode,4) || mode!=4 ||
        !read_value(src,0,source,12) || !read_value(dst,0,resolved,12) ||
        !encounter_point_valid(source) || !encounter_point_valid(resolved) ||
        familiar_distance(cmd.point,source)>.55f || familiar_distance(cmd.point,resolved)>.65f ||
        !boss_motion_writable(src,12) || !boss_motion_writable(dst,12)) return;
    const void *again=NULL;
    if (!read_value(manager->descriptors,index*sizeof again,&again,sizeof again) || again!=descriptor ||
        !familiar_object_current(unit,unit_from_handle(unit)) || cmd.epoch!=combat_epoch ||
        cmd.index!=familiar_life.generation || !familiar_owner() ||
        api->is_authority(owner,cmd.entity)!=1 || !InterlockedCompareExchange(&familiar_root_active,0,0)) return;
    /* The component arrays can move on a native spawn. Resolve across
     * the last engine calls, then commit to that same record only. */
    if (index>=manager->count || !manager->positions || !manager->sources ||
        (uint8_t *)manager->sources+(size_t)index*0x2cu!=src ||
        (uint8_t *)manager->positions+(size_t)index*0xa4u!=dst ||
        !read_value(manager->descriptors,index*sizeof again,&again,sizeof again) || again!=descriptor ||
        !read_value(manager->records,(size_t)index*0x84u+0x3cu,&parent,4) || parent!=-1 ||
        !read_value(src,0x1c,&mode,4) || mode!=4) return;
    memcpy(dst,cmd.point,12);memcpy(src,cmd.point,12);
#if !PATCHOULI_PLAYER
    InterlockedIncrement(&familiar_motion_updates);
#endif
}
