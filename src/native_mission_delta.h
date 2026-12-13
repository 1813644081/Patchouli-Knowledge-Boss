/* Copy the map's authored delta; publish data first and its hash index last. */
static HfRef assassination_delta,assassination_delta_template;
static uintptr_t assassination_delta_table,assassination_delta_index;
static uint32_t assassination_delta_row,assassination_delta_shape[2];
static uint32_t assassination_delta_parts[16][3],assassination_delta_fields[129][3];
static uint32_t assassination_delta_hive,assassination_delta_timer;
/* Published copies may already have native readers. Retain them for the
 * session, including failed attempts, but bound retries to 128 MiB. */
static size_t assassination_delta_retained;
static bool assassination_delta_owned(uintptr_t table,const uint64_t arrays[10],
    HfRef custom,HfRef donor,const uint64_t entry[2])
{
    if (assassination_delta!=custom || assassination_delta_table!=table ||
        assassination_delta_index!=arrays[0] || assassination_delta_template!=donor ||
        entry[1]!=assassination_delta_row || entry[1]>=arrays[3] ||
        (uint64_t)assassination_delta_shape[1]+assassination_delta_shape[0]>arrays[5]) return false;
    const uint32_t *hive=assassination_delta_parts[assassination_delta_hive];
    const float seconds=1500;
    return (uint64_t)hive[1]+hive[2]<=arrays[7] && (uint64_t)assassination_delta_timer+4<=arrays[9] &&
        record_bytes_match(arrays[2]+8u*entry[1],assassination_delta_shape,8) &&
        record_bytes_match(arrays[4]+12u*assassination_delta_shape[1],assassination_delta_parts,12u*assassination_delta_shape[0]) &&
        record_bytes_match(arrays[6]+12u*hive[1],assassination_delta_fields,12u*hive[2]) &&
        record_bytes_match(arrays[8]+assassination_delta_timer,&seconds,4);
}
static bool assassination_make_delta(HfRef template_delta)
{
    uintptr_t table=0;uint64_t arrays[10];
    const void *state=hf_global_EntityManager(owner);
    if (!read_value(state,0xF12E98,&table,sizeof table) ||
        !assassination_readable_span(table,sizeof arrays) || api->read(table,arrays,sizeof arrays)) return false;
    if (!arrays[0] || !arrays[1] || arrays[1]>0x100000 || arrays[3]>=0x100000 ||
        arrays[5]>0x100000-16 || arrays[7]>0x100000-129 || arrays[9]>0x1000000-7) return false;
    const HfRef custom=api->resource_hash("codex/ring_warden/mission/assassination_1500");
    if (!custom || custom==template_delta) return false;
    uint32_t empty=UINT32_MAX;uint64_t original_index[2]={0};
    uint32_t slot=(uint32_t)(custom%arrays[1]);
    for (uint32_t n=0;n<arrays[1];++n,slot=(slot+1u)%arrays[1]) {
        uint64_t entry[2];
        if (api->read(arrays[0]+16u*slot,entry,sizeof entry)) return false;
        if (entry[0]==custom) return assassination_delta_owned(table,arrays,custom,template_delta,entry);
        if (!entry[0]) {empty=slot;memcpy(original_index,entry,sizeof entry);break;}
    }
    if (empty==UINT32_MAX || !assassination_readable_span(arrays[0]+16u*empty,16)) return false;
    uint32_t donor=UINT32_MAX;
    slot=(uint32_t)(template_delta%arrays[1]);
    for (uint32_t n=0;template_delta && n<arrays[1];++n,slot=(slot+1u)%arrays[1]) {
        uint64_t entry[2];
        if (api->read(arrays[0]+16u*slot,entry,sizeof entry) || !entry[0]) return false;
        if (entry[0]==template_delta && entry[1]<arrays[3]) {donor=(uint32_t)entry[1];break;}
    }
    uint32_t original[2]={0},components[16][3]={{0}};
    if (template_delta && (donor==UINT32_MAX || api->read(arrays[2]+8u*donor,original,sizeof original) ||
        !original[0] || original[0]>16 || (uint64_t)original[1]+original[0]>arrays[5] ||
        api->read(arrays[4]+12u*original[1],components,12u*original[0]))) return false;
    if (!template_delta) {original[0]=1;components[0][0]=212;}
    uint32_t hive=UINT32_MAX,original_members=0;
    for (uint32_t i=0;i<original[0];++i) {
        if ((uint64_t)components[i][1]+components[i][2]>arrays[7]) return false;
        if (components[i][0]!=212) continue;
        if (hive!=UINT32_MAX) return false;
        hive=i;original_members=components[i][2];
    }
    if (hive==UINT32_MAX || original_members>128) return false;
    const uint32_t data_at=((uint32_t)arrays[9]+3u)&~3u;
    const size_t bytes[4]={8u*(size_t)(arrays[3]+1),12u*(size_t)(arrays[5]+original[0]),
        12u*(size_t)(arrays[7]+original_members+1),data_at+4u};
    size_t total=0,offsets[4];
    for (unsigned i=0;i<4;++i) {offsets[i]=total;total+=(bytes[i]+15u)&~(size_t)15u;}
    if (total>128u*1024u*1024u-assassination_delta_retained) return false;
    uint8_t *block=VirtualAlloc(NULL,total,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!block) return false;
    uint8_t *moved[4];
    for (unsigned i=0;i<4;++i) {
        moved[i]=block+offsets[i];
        const size_t old_bytes=(size_t)arrays[2*i+3]*(i==0?8u:i==3?1u:12u);
        if (old_bytes && api->read(arrays[2*i+2],moved[i],old_bytes)) {
            VirtualFree(block,0,MEM_RELEASE);return false;
        }
    }
    const uint32_t delta[2]={original[0],(uint32_t)arrays[5]};
    const uint32_t previous_members=components[hive][1];uint32_t member_count=0;
    for (uint32_t i=0;i<original_members;++i) {
        uint32_t field[3];memcpy(field,moved[2]+12u*(previous_members+i),sizeof field);
        if ((uint64_t)field[2]+field[1]>arrays[9]) {VirtualFree(block,0,MEM_RELEASE);return false;}
        if (field[0]==offsetof(HfHiveMind,mission_duration) && field[1]==sizeof(float)) continue;
        memcpy(moved[2]+12u*(arrays[7]+member_count++),field,sizeof field);
    }
    components[hive][1]=(uint32_t)arrays[7];components[hive][2]=member_count+1;
    memcpy(moved[0]+8u*arrays[3],delta,sizeof delta);
    memcpy(moved[1]+12u*arrays[5],components,12u*original[0]);
    const uint32_t timer[3]={offsetof(HfHiveMind,mission_duration),sizeof(float),data_at};
    const float seconds=1500;
    memcpy(moved[2]+12u*(arrays[7]+member_count++),timer,sizeof timer);
    memcpy(moved[3]+data_at,&seconds,sizeof seconds);
    const uint32_t counts[4]={(uint32_t)arrays[3]+1,(uint32_t)arrays[5]+original[0],
        (uint32_t)arrays[7]+member_count,data_at+4};
    const uintptr_t index_at=arrays[0]+16u*empty;
    if (!record_bytes_match(table,arrays,sizeof arrays) || !record_bytes_match(index_at,original_index,16)) {
        VirtualFree(block,0,MEM_RELEASE);return false;
    }
    assassination_delta_retained+=total; /* first pointer write may expose it */
    int attempted=4;bool published=true,index_attempted=false;
    for (int i=3;i>=0;--i) {
        const uint64_t pair[2]={(uintptr_t)moved[i],counts[i]};attempted=i;
        if (!assassination_write_verified(table+16u+16u*i,pair,sizeof pair)) {published=false;break;}
    }
    const uint64_t index[2]={custom,arrays[3]};
    if (published) {index_attempted=true;published=assassination_write_verified(index_at,index,sizeof index);}
    if (!published) {
        bool restored=true;
        if (index_attempted && !record_bytes_match(index_at,original_index,16) &&
            !assassination_write_verified(index_at,original_index,16)) restored=false;
        /* Retract the index before restoring its backing arrays. Include a
         * failing writer because it may have modified only a prefix. */
        for (int j=attempted;j<4;++j)
            if (!record_bytes_match(table+16u+16u*j,arrays+2u+2u*j,16) &&
                !assassination_write_verified(table+16u+16u*j,arrays+2u+2u*j,16)) restored=false;
        if (!restored || !record_bytes_match(table,arrays,sizeof arrays) ||
            !record_bytes_match(index_at,original_index,16)) {
            assassination_publication_fault=true;
            PW_LOG(api, owner,"[AS-TABLE] launch delta rollback unverified; custom entry disabled until session restart");
        }
        return false;
    }
    assassination_delta=custom;assassination_delta_template=template_delta;
    assassination_delta_table=table;assassination_delta_index=arrays[0];assassination_delta_row=(uint32_t)arrays[3];
    memcpy(assassination_delta_shape,delta,sizeof delta);memcpy(assassination_delta_parts,components,12u*original[0]);
    memcpy(assassination_delta_fields,moved[2]+12u*arrays[7],12u*member_count);
    assassination_delta_hive=hive;assassination_delta_timer=data_at;
    PW_LOG(api, owner,"[ASSASSINATION] 1500-second mission timer registered and verified");return true;
}
