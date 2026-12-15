/* The epoch row is the only unscoped row. All combat, cue and attack rows use
 * the agreed encounter namespace, so old rows cannot drive a new battle. */
static uint64_t encounter_written_keys[HF_SHARE_ROWS];
static unsigned encounter_written_count;
#if !PATCHOULI_PLAYER
static ULONGLONG next_share_failure;
#endif
static struct {uint64_t key;uint8_t value[HF_SHARE_VALUE_MAX];uint32_t bytes;bool used;} pending_shared[HF_SHARE_ROWS];
static unsigned pending_share_cursor;
static ULONGLONG next_shared_retry;
static void queue_shared_retry(uint64_t key,const void *data,uint32_t bytes)
{
    unsigned slot=HF_SHARE_ROWS;
    for (unsigned i=0;i<HF_SHARE_ROWS;++i) {
        if (pending_shared[i].used && pending_shared[i].key==key) {slot=i;break;}
        if (!pending_shared[i].used && slot==HF_SHARE_ROWS) slot=i;
    }
    if (slot==HF_SHARE_ROWS) {PW_LOG(api, owner,"[NET-SHARE] retry queue exhausted");return;}
    pending_shared[slot].key=key;pending_shared[slot].bytes=bytes;pending_shared[slot].used=true;
    if (bytes) memcpy(pending_shared[slot].value,data,bytes);
}
static void forget_shared_retry(uint64_t key)
{for (unsigned i=0;i<HF_SHARE_ROWS;++i) if (pending_shared[i].used && pending_shared[i].key==key) pending_shared[i].used=false;}
static void remember_shared_result(uint64_t key,uint32_t bytes)
{
    unsigned i=0;while (i<encounter_written_count && encounter_written_keys[i]!=key) ++i;
    if (bytes && i==encounter_written_count && i<HF_SHARE_ROWS) encounter_written_keys[encounter_written_count++]=key;
    else if (!bytes && i<encounter_written_count) encounter_written_keys[i]=encounter_written_keys[--encounter_written_count];
}
static void retry_encounter_rows(ULONGLONG now)
{
    if (now<next_shared_retry || !host_mission() || !api->share_set) return;
    next_shared_retry=now+100u;
    for (unsigned n=0,done=0;n<HF_SHARE_ROWS && done<16u;++n) {
        const unsigned i=pending_share_cursor++%HF_SHARE_ROWS;
        if (!pending_shared[i].used) continue;
        ++done;
        if (!api->share_set(owner,pending_shared[i].key,pending_shared[i].value,pending_shared[i].bytes)) {
            remember_shared_result(pending_shared[i].key,pending_shared[i].bytes);pending_shared[i].used=false;
        }
    }
}
static uint32_t combat_host_tick(ULONGLONG now)
{return (uint32_t)now+(host_mission() ? 0 : (uint32_t)combat_clock_offset);}
static uint64_t encounter_row_key(uint64_t key)
{
    return key ^ ((uint64_t)combat_epoch*UINT64_C(0x9e3779b97f4a7c15)) ^ ((uint64_t)boss.network<<32);
}
static int encounter_share_set(HfMod *mod,uint64_t key,const void *data,uint32_t bytes)
{
    if (!api->share_set || bytes>HF_SHARE_VALUE_MAX || (bytes && !data)) return 1;
    HfSession session={.role=HF_SESSION_HOST};if (api->session) api->session(owner,&session);
    if (session.role!=HF_SESSION_HOST) return session.role==HF_SESSION_SOLO || !bytes ? 0 : 1;
    if (!combat_epoch) return bytes ? 1 : 0;
    key=encounter_row_key(key);
    unsigned i=0;while (i<encounter_written_count && encounter_written_keys[i]!=key) ++i;
    if (bytes && i==encounter_written_count && i==HF_SHARE_ROWS) return 1;
    const int result=api->share_set(mod,key,data,bytes);
    if (!result) {
        forget_shared_retry(key);remember_shared_result(key,bytes);
    } else {
        queue_shared_retry(key,data,bytes);
#if !PATCHOULI_PLAYER
        if (GetTickCount64()>=next_share_failure) {
            next_share_failure=GetTickCount64()+5000u;
            PW_LOG(api, owner,"[NET-SHARE] state publish failed; retained for retry, rows=%u",encounter_written_count);
        }
#endif
    }
    return result;
}
static uint32_t encounter_share_get(HfMod *mod,uint64_t key,void *data,uint32_t capacity)
{
    return combat_epoch && api->share_get ? api->share_get(mod,encounter_row_key(key),data,capacity) : 0;
}
static void clear_encounter_rows(void)
{
    /* Drop unpublished attacks from the old encounter, but retain failed
     * deletions until the host accepts them. */
    for (unsigned i=0;i<HF_SHARE_ROWS;++i) if (pending_shared[i].bytes) pending_shared[i].used=false;
    if (host_mission() && api->share_set) {
        for (unsigned i=0;i<encounter_written_count;++i) {
            if (api->share_set(owner,encounter_written_keys[i],NULL,0)) {
                queue_shared_retry(encounter_written_keys[i],NULL,0);
                PW_LOG(api, owner,"[NET-SHARE] cleanup refused row=%016llx",(unsigned long long)encounter_written_keys[i]);
            } else forget_shared_retry(encounter_written_keys[i]);
        }
    }
    encounter_written_count=0;PW_DEV(next_share_failure=0);
}
