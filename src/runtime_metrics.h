/* Bounded ownership accounting, not an estimate of every engine object.
 * Queued destruction remains live until the handle or its world is gone. */
enum { METRIC_VISUAL_CAP=4096,METRIC_FRAME_CAP=4096 };
static struct {
    uint32_t unit;HfRef resource;void *world;
#if !PATCHOULI_PLAYER
    bool retiring;
#endif
} metric_visuals[METRIC_VISUAL_CAP];
static SRWLOCK metric_visual_lock=SRWLOCK_INIT;
#if !PATCHOULI_PLAYER
static unsigned metric_visual_live,metric_visual_peak,metric_visual_created,metric_visual_released,metric_world_reclaimed,metric_capacity_refused;
#endif
static unsigned metric_sweep_cursor;
#if !PATCHOULI_PLAYER
static float metric_frame_ms[METRIC_FRAME_CAP],metric_cpu_ms[METRIC_FRAME_CAP];
static unsigned metric_frame_count,metric_frame_cursor,metric_stalls;
static ULONGLONG metric_next_report,metric_end_report;
static unsigned metric_extra_native_entities(void);
static unsigned metric_event_queue_size(void);
typedef struct {LARGE_INTEGER started;unsigned slot;bool sampled;} MetricTimer;
#endif
static bool metric_visual_add(uint32_t unit,void *world,HfRef resource)
{
    bool done=false;unsigned slot=METRIC_VISUAL_CAP;AcquireSRWLockExclusive(&metric_visual_lock);
    for (unsigned i=0;i<METRIC_VISUAL_CAP;++i) {
        if (metric_visuals[i].unit==unit) {done=true;break;}
        if (!metric_visuals[i].unit && slot==METRIC_VISUAL_CAP) slot=i;
    }
    if (!done && slot<METRIC_VISUAL_CAP) {
        metric_visuals[slot].unit=unit;metric_visuals[slot].world=world;metric_visuals[slot].resource=resource;
#if !PATCHOULI_PLAYER
        metric_visuals[slot].retiring=false;++metric_visual_live;++metric_visual_created;
        if (metric_visual_live>metric_visual_peak) metric_visual_peak=metric_visual_live;
#endif
        done=true;
    }
#if !PATCHOULI_PLAYER
    if (!done) ++metric_capacity_refused;
#endif
    ReleaseSRWLockExclusive(&metric_visual_lock);return done;
}
#if !PATCHOULI_PLAYER
static void metric_visual_retire(uint32_t unit)
{
    AcquireSRWLockExclusive(&metric_visual_lock);
    for (unsigned i=0;i<METRIC_VISUAL_CAP;++i) if (metric_visuals[i].unit==unit) {metric_visuals[i].retiring=true;break;}
    ReleaseSRWLockExclusive(&metric_visual_lock);
}
#endif
static void metric_sweep_visuals(void)
{
    for (unsigned n=0;n<64;++n) {
        const unsigned i=metric_sweep_cursor++%METRIC_VISUAL_CAP;
        uint32_t unit;HfRef resource;void *world;
        AcquireSRWLockShared(&metric_visual_lock);
        unit=metric_visuals[i].unit;resource=metric_visuals[i].resource;world=metric_visuals[i].world;
        ReleaseSRWLockShared(&metric_visual_lock);
        if (!unit) continue;
        const bool world_gone=!visual_world_active(world);
        if (!world_gone && unit_from_handle && unit_from_handle(unit) && unit_resource_name && unit_resource_name(unit)==resource) continue;
        AcquireSRWLockExclusive(&metric_visual_lock);
        if (metric_visuals[i].unit==unit && metric_visuals[i].world==world) {
            memset(&metric_visuals[i],0,sizeof metric_visuals[i]);
            PW_DEV(--metric_visual_live; ++metric_visual_released);
#if !PATCHOULI_PLAYER
            if (world_gone) ++metric_world_reclaimed;
#endif
        }
        ReleaseSRWLockExclusive(&metric_visual_lock);
    }
}
#if !PATCHOULI_PLAYER
static MetricTimer metric_begin(float dt)
{
    MetricTimer result={0};QueryPerformanceCounter(&result.started);
    if (isfinite(dt) && dt>=.25f) ++metric_stalls;
    if (isfinite(dt) && dt>0 && dt<10) {
        result.slot=metric_frame_cursor;result.sampled=true;
        metric_frame_ms[result.slot]=dt*1000;metric_cpu_ms[result.slot]=-1;
        if (metric_frame_count<METRIC_FRAME_CAP) ++metric_frame_count;
    }
    return result;
}
static void metric_finish(MetricTimer *timer)
{
    LARGE_INTEGER now,frequency;
    if (timer->sampled && timer->started.QuadPart && QueryPerformanceCounter(&now) && QueryPerformanceFrequency(&frequency) && frequency.QuadPart>0) {
        metric_cpu_ms[timer->slot]=(float)(1000.0*(double)(now.QuadPart-timer->started.QuadPart)/(double)frequency.QuadPart);
        metric_frame_cursor=(metric_frame_cursor+1u)%METRIC_FRAME_CAP;
    }
}
static int metric_compare_float(const void *a,const void *b)
{const float x=*(const float *)a,y=*(const float *)b;return (x>y)-(x<y);}
static void metric_poll(ULONGLONG now)
{
    metric_sweep_visuals();
    if (!metric_next_report) metric_next_report=now+30000u;
    if (now<metric_next_report && (!metric_end_report || now<metric_end_report)) return;
    const bool ended=metric_end_report && now>=metric_end_report;
    metric_next_report=now+30000u;metric_end_report=0;
    unsigned entities=boss.entity!=INVALID_ENTITY,anchors=0,pending=0;
    entities+=(uint32_t)familiar_entity!=0;entities+=(uint32_t)phase_shield_entity!=0;
    for (unsigned i=0;i<NATIVE_PROP_COUNT;++i) {entities+=native_props[i].entity!=0;anchors+=native_props[i].anchor!=0;}
    for (unsigned i=0;i<SMALL_STONE_LIMIT;++i) entities+=small_stones[i].entity!=0;
    entities+=metric_extra_native_entities();
    unsigned shared_rows=0;
    if (api->share_row) {
        uint8_t value[HF_SHARE_VALUE_MAX];uint64_t key;uint32_t bytes;
        while (shared_rows<HF_SHARE_ROWS && api->share_row(owner,shared_rows,&key,value,sizeof value,&bytes)) ++shared_rows;
    } else shared_rows=encounter_written_count;
    AcquireSRWLockShared(&metric_visual_lock);
    const unsigned visuals=metric_visual_live,peak=metric_visual_peak,created=metric_visual_created,released=metric_visual_released,reclaimed=metric_world_reclaimed;
    for (unsigned i=0;i<METRIC_VISUAL_CAP;++i) pending+=metric_visuals[i].unit && metric_visuals[i].retiring;
    ReleaseSRWLockShared(&metric_visual_lock);
    float frame[METRIC_FRAME_CAP],cpu[METRIC_FRAME_CAP];unsigned count=0;
    for (unsigned i=0;i<metric_frame_count;++i) if (metric_frame_ms[i]>0 && isfinite(metric_frame_ms[i]) && metric_cpu_ms[i]>=0 && isfinite(metric_cpu_ms[i])) {
        frame[count]=metric_frame_ms[i];cpu[count++]=metric_cpu_ms[i];
    }
    qsort(frame,count,sizeof *frame,metric_compare_float);qsort(cpu,count,sizeof *cpu,metric_compare_float);
    const unsigned p50=count ? count/2u : 0,p95=count ? (count-1u)*95u/100u : 0;
    PW_LOG(api, owner,"[METRICS] %s phase=%u targets=%u native_bolt_visuals=%u tracked_entities=%u visuals=%u retiring=%u peak=%u created=%u released=%u world_reclaimed=%u anchors=%u share_rows=%u queues=%u refused=%u sky_overrides=%u",
        ended ? "encounter-end" : "sample",boss.phase,target_count,bolt_mesh_count,entities,visuals,pending,peak,created,released,reclaimed,anchors,
        shared_rows,metric_event_queue_size(),metric_capacity_refused,sky_owned_fields());
    if (count) PW_LOG(api, owner,"[PERF] samples=%u callback_dt_ms p50=%.3f p95=%.3f mod_tick_cpu_ms p50=%.3f p95=%.3f stalls_ge250ms=%u",
        count,frame[p50],frame[p95],cpu[p50],cpu[p95],metric_stalls);
}
#endif
