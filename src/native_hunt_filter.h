/* The hunt uses the stock objective descriptor and a private unit. Change
 * only the one target reference identified in the current component record.
 * Never retain record addresses across game callbacks. */
enum { HUNT_RECORD_BYTES=2768 };
static const HfRef hunt_objective_kind=UINT64_C(0x52B7F9E280503F1D);
static const HfRef hunt_stock_kind=UINT64_C(0x965EAE5A51ACDD4A);
static bool hunt_filter_owned;
#if !PATCHOULI_PLAYER
static unsigned hunt_filter_reports;
static const char *hunt_filter_reason;
#endif
static ULONGLONG hunt_restore_retry;
static bool hunt_filter_error(const char *reason,uintptr_t record,HfRef previous,DWORD protection)
{
#if !PATCHOULI_PLAYER
    if (hunt_filter_reason && !strcmp(hunt_filter_reason,reason)) return false;
    hunt_filter_reason=reason;
    if (hunt_filter_reports++<12)
        PW_LOG(api, owner,"[AS-HUNT-FILTER] %s run=%u marker=%08x entity=%08x record=%p offset=%zu protection=%08lx previous=%016llx stock=%016llx unit=%016llx",
            reason,assassination_run_generation,assassination_marker,assassination_spawned_target,
            (void *)record,assassination_target_offset,(unsigned long)protection,(unsigned long long)previous,
            (unsigned long long)assassination_stock_target,(unsigned long long)unit_resource);
#endif
    return false;
}

/* Runtime lists must be writable. Only the verified component field below
 * can be in read-only data. SDK20 owns permission changes and restoration. */
static bool hunt_data_field(uintptr_t at,bool allow_readonly,DWORD *protection)
{
    MEMORY_BASIC_INFORMATION m;
    if (!at || at>UINTPTR_MAX-sizeof(HfRef) || !VirtualQuery((void *)at,&m,sizeof m)) return false;
    *protection=m.Protect;
    if (m.State!=MEM_COMMIT || (m.Protect&(PAGE_GUARD|PAGE_NOACCESS)) ||
        m.RegionSize<sizeof(HfRef) || at-(uintptr_t)m.BaseAddress>m.RegionSize-sizeof(HfRef)) return false;
    const DWORD mode=m.Protect&0xffu;
    return mode==PAGE_READWRITE || mode==PAGE_WRITECOPY || (allow_readonly && mode==PAGE_READONLY);
}

/* A failing SDK call can partially update an eight-byte field. Repair only
 * a prefix of our own write, never an unrelated value or a relocated row. */
static bool hunt_own_prefix(HfRef before,HfRef desired,HfRef actual)
{
    for (size_t n=1;n<=sizeof desired;++n) {
        HfRef partial=before;
        memcpy(&partial,&desired,n);
        if (partial==actual) return true;
    }
    return false;
}
static bool hunt_write_ref(uintptr_t at,HfRef before,HfRef desired,bool component)
{
    DWORD protect=0,after=0;
    const uintptr_t record=component ? at-assassination_target_offset : at;
    if (!hunt_data_field(at,component,&protect) || !record_bytes_match(at,&before,sizeof before))
        return hunt_filter_error("field-changed-or-inaccessible",record,before,protect);
    const int status=api->write(at,&desired,sizeof desired);
    if (component && assassination_objective_record(hunt_objective_kind)!=record)
        return hunt_filter_error("record-relocated",record,before,protect);
    HfRef actual=0;
    if (!hunt_data_field(at,component,&after) || api->read(at,&actual,sizeof actual))
        return hunt_filter_error("readback-failed",record,before,after);
    if (!status && actual==desired && after==protect) return true;
    if (actual!=before && hunt_own_prefix(before,desired,actual) &&
        record_bytes_match(at,&actual,sizeof actual)) {
        if (api->write(at,&before,sizeof before) || !record_bytes_match(at,&before,sizeof before))
            return hunt_filter_error("rollback-unverified",record,actual,after);
    }
    return hunt_filter_error(status ? "sdk-write-rejected" :
        after!=protect ? "protection-changed" : "readback-mismatch",record,actual,after);
}

static bool assassination_set_target_filter(bool enabled)
{
    if (!enabled && !hunt_filter_owned) return true;
    const size_t off=assassination_target_offset;
    if (!assassination_records_ready || assassination_stock_target!=hunt_stock_kind ||
        !unit_resource || unit_resource==hunt_stock_kind || off%8 || off>HUNT_RECORD_BYTES-8 ||
        (enabled && (!native_assassination_active() || !assassination_marker ||
                     !assassination_spawned_target || !api->game_state ||
                     api->game_state(owner)!=HF_STATE_MISSION || !host_mission())))
        return hunt_filter_error("scope-or-layout",0,0,0);
    const uintptr_t record=assassination_objective_record(hunt_objective_kind);
    HfRef snapshot[HUNT_RECORD_BYTES/sizeof(HfRef)];
    if (!record || !assassination_readable_span(record,sizeof snapshot) ||
        api->read(record,snapshot,sizeof snapshot))
        return hunt_filter_error("record-read-failed",record,0,0);
    const uintptr_t at=record+off;
    const HfRef previous=snapshot[off/8],desired=enabled ? unit_resource : assassination_stock_target;
    DWORD protection=0;
    if (!hunt_data_field(at,true,&protection))
        return hunt_filter_error("unsafe-page",record,previous,protection);
    if (previous!=assassination_stock_target && previous!=unit_resource) {
        if (!enabled) hunt_filter_owned=false; /* a foreign replacement is not ours to restore */
        return hunt_filter_error("reference-conflict",record,previous,protection);
    }
    /* A stale layout can have a plausible reference at the old offset. */
    for (unsigned i=0;i<HUNT_RECORD_BYTES/8;++i)
        if (i!=off/8 && (snapshot[i]==assassination_stock_target || snapshot[i]==unit_resource))
            return hunt_filter_error("ambiguous-reference",record,previous,protection);
    if (assassination_objective_record(hunt_objective_kind)!=record)
        return hunt_filter_error("record-relocated",record,previous,protection);
    if (previous==desired) {
        if (!enabled) hunt_filter_owned=false;
        return record_bytes_match(at,&desired,sizeof desired);
    }
    /* Keep restoration armed even when the SDK result cannot be verified. */
    if (enabled) hunt_filter_owned=true;
    if (!hunt_write_ref(at,previous,desired,true)) return false;
    hunt_filter_owned=enabled;PW_DEV(hunt_filter_reason=NULL);
    PW_LOG(api, owner,"[AS-HUNT-FILTER] %s verified run=%u marker=%08x entity=%08x offset=%zu protection=%08lx",
        enabled ? "target" : "restore",assassination_run_generation,assassination_marker,
        assassination_spawned_target,off,(unsigned long)protection);
    return true;
}
