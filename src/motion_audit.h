/* Raw observation around the original MoveObject, before our existing position
 * override. This does not interpret native displacement as a collision flag. */
#if PATCHOULI_DIAGNOSTICS
typedef struct {
    bool active;
    const void *descriptor,*positions,*sources,*records;
    uint32_t epoch,entity,network,unit,index,phase;
    int32_t parent;
    unsigned state,locked;
    float dt,source[3],before[3],velocity[3],planned[3];
} MotionAudit;
static ULONGLONG motion_audit_next;
static unsigned motion_audit_logs;

static MotionAudit audit_motion_begin(const void *motion,uint32_t index,float dt)
{
    MotionAudit a={0};uint32_t count=0;const void *descriptors=NULL;
    if (!initialization_committed || !motion || !(dt>0 && dt<=.12f) ||
        (uint32_t)InterlockedCompareExchange(&hover_motion_index,0,0)!=index+1 ||
        !read_value(motion,offsetof(HfMotionManager,count),&count,sizeof count) || count>65536 || index>=count ||
        !read_value(motion,offsetof(HfMotionManager,descriptors),&descriptors,sizeof descriptors) ||
        !motion_matches(descriptors,index) ||
        !read_value(descriptors,index*sizeof(void *),&a.descriptor,sizeof a.descriptor) ||
        !read_value(a.descriptor,12,&a.unit,4) ||
        !read_value(motion,offsetof(HfMotionManager,positions),&a.positions,sizeof a.positions) ||
        !read_value(motion,offsetof(HfMotionManager,sources),&a.sources,sizeof a.sources) ||
        !read_value(motion,offsetof(HfMotionManager,records),&a.records,sizeof a.records) ||
        !read_value(a.sources,index*0x2Cu,a.source,12) ||
        !read_value(a.positions,index*0xA4u,a.before,12) ||
        !read_value(a.records,index*0x84u,a.velocity,12) ||
        !read_value(a.records,index*0x84u+0x3Cu,&a.parent,4)) return a;
    LONG packed[3];for (unsigned i=0;i<3;++i) packed[i]=InterlockedCompareExchange(&flight_coordinates[i],0,0);
    memcpy(a.planned,packed,sizeof a.planned);
    if (!encounter_point_valid(a.source) || !encounter_point_valid(a.before) ||
        !encounter_point_valid(a.velocity) || !encounter_point_valid(a.planned)) return a;
    a.active=true;a.epoch=combat_epoch;a.entity=boss.entity;a.network=boss.network;
    a.index=index;a.phase=boss.phase;a.dt=dt;a.state=boss.motion_state;
    a.locked=InterlockedCompareExchange(&finale_lock,0,0)!=0 || boss.casting || boss.preparing_bolt ||
        GetTickCount64()<boss.turn_locked_until;
    return a;
}

static void audit_motion_end(const MotionAudit *a,const void *motion,uint32_t index)
{
    const ULONGLONG now=GetTickCount64();
    if (!a->active || !initialization_committed || a->epoch!=combat_epoch || a->entity!=boss.entity ||
        a->network!=boss.network || a->index!=index || motion_audit_logs>=1024 || now<motion_audit_next) return;
    const void *descriptors=NULL,*descriptor=NULL,*positions=NULL,*sources=NULL,*records=NULL;
    uint32_t count=0,unit=0;float after[3],source[3];int32_t parent;
    if (!read_value(motion,offsetof(HfMotionManager,count),&count,4) || count>65536 || index>=count ||
        !read_value(motion,offsetof(HfMotionManager,descriptors),&descriptors,sizeof descriptors) ||
        !motion_matches(descriptors,index) || !read_value(descriptors,index*sizeof(void *),&descriptor,sizeof descriptor) ||
        descriptor!=a->descriptor || !read_value(descriptor,12,&unit,4) || unit!=a->unit ||
        !read_value(motion,offsetof(HfMotionManager,positions),&positions,sizeof positions) || positions!=a->positions ||
        !read_value(motion,offsetof(HfMotionManager,sources),&sources,sizeof sources) || sources!=a->sources ||
        !read_value(motion,offsetof(HfMotionManager,records),&records,sizeof records) || records!=a->records ||
        !read_value(records,index*0x84u+0x3Cu,&parent,4) || parent!=a->parent ||
        !read_value(positions,index*0xA4u,after,12) || !encounter_point_valid(after) ||
        !read_value(sources,index*0x2Cu,source,12) || !encounter_point_valid(source)) return;
    motion_audit_next=now+2000;++motion_audit_logs;
    api->log(owner,"[MOTION-AUDIT] tick=%llu epoch=%u entity=%08x network=%u unit=%08x index=%u phase=%u state=%u locked=%u parent=%d dt=%.5f pre_source=%.3f,%.3f,%.3f pre_result=%.3f,%.3f,%.3f velocity=%.3f,%.3f,%.3f planned=%.3f,%.3f,%.3f native_result=%.3f,%.3f,%.3f native_source=%.3f,%.3f,%.3f",
        now,a->epoch,a->entity,a->network,a->unit,index,a->phase,a->state,a->locked,a->parent,a->dt,
        a->source[0],a->source[1],a->source[2],a->before[0],a->before[1],a->before[2],
        a->velocity[0],a->velocity[1],a->velocity[2],a->planned[0],a->planned[1],a->planned[2],
        after[0],after[1],after[2],source[0],source[1],source[2]);
}
#endif
