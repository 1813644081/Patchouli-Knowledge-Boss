/* Copy the map template's authored launch delta. Only its private timer changes. */
static HfRef assassination_delta;
static bool assassination_make_delta(HfRef template_delta)
{
    uintptr_t table;
    uint64_t arrays[10];
    const void *state=hf_global_EntityManager(owner);
    if (!read_value(state,0xF12E98,&table,sizeof table) || !table ||
        api->read(table,arrays,sizeof arrays)) return false;
    if (!arrays[1] || arrays[1]>0x100000 || arrays[3]>0x100000 ||
        arrays[5]>0x100000 || arrays[7]>0x100000 || arrays[9]>0x1000000) return false;
    const HfRef custom=api->resource_hash("codex/ring_warden/mission/assassination_1500");
    if (!custom || custom==template_delta) return false;
    uint32_t empty=UINT32_MAX;
    uint32_t slot=(uint32_t)(custom%arrays[1]);
    for (uint32_t n=0;n<arrays[1];++n,slot=(slot+1u)%arrays[1]) {
        uint64_t key;
        if (api->read(arrays[0]+16u*slot,&key,8)) return false;
        if (key==custom) return false;
        if (!key) {empty=slot;break;}
    }
    if (empty==UINT32_MAX) return false;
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
    if (!template_delta) {
        original[0]=1;
        components[0][0]=212;
    }
    uint32_t hive=UINT32_MAX,original_members=0;
    for (uint32_t i=0;i<original[0];++i) {
        if (components[i][0]!=212) continue;
        if (hive!=UINT32_MAX) return false;
        hive=i;
        original_members=components[i][2];
    }
    if (hive==UINT32_MAX || original_members>128 || (uint64_t)components[hive][1]+original_members>arrays[7]) return false;
    const uint32_t data_at=((uint32_t)arrays[9]+3u)&~3u;
    size_t bytes[4]={8u*(size_t)(arrays[3]+1),12u*(size_t)(arrays[5]+original[0]),
        12u*(size_t)(arrays[7]+original_members+1),data_at+4u};
    size_t total=0,offsets[4];
    for (unsigned i=0;i<4;++i) {offsets[i]=total;total+=(bytes[i]+15u)&~(size_t)15u;}
    uint8_t *block=VirtualAlloc(NULL,total,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!block) return false;
    uint8_t *moved[4];
    for (unsigned i=0;i<4;++i) {
        moved[i]=block+offsets[i];
        const size_t old_bytes=(size_t)arrays[2*i+3]*(i==0?8u:i==3?1u:12u);
        if (api->read(arrays[2*i+2],moved[i],old_bytes)) {
            VirtualFree(block,0,MEM_RELEASE);return false;
        }
    }
    const uint32_t delta[2]={original[0],(uint32_t)arrays[5]};
    const uint32_t previous_members=components[hive][1];
    uint32_t member_count=0;
    for (uint32_t i=0;i<original_members;++i) {
        uint32_t field[3];
        memcpy(field,moved[2]+12u*(previous_members+i),sizeof field);
        if (field[0]==offsetof(HfHiveMind,mission_duration) && field[1]==sizeof(float)) continue;
        memcpy(moved[2]+12u*(arrays[7]+member_count++),field,sizeof field);
    }
    components[hive][1]=(uint32_t)arrays[7];
    components[hive][2]=member_count+1;
    memcpy(moved[0]+8u*arrays[3],delta,sizeof delta);
    memcpy(moved[1]+12u*arrays[5],components,12u*original[0]);
    const uint32_t timer[3]={offsetof(HfHiveMind,mission_duration),sizeof(float),data_at};
    const float seconds=1500;
    memcpy(moved[2]+12u*(arrays[7]+member_count++),timer,sizeof timer);
    memcpy(moved[3]+data_at,&seconds,sizeof seconds);
    const uint32_t counts[4]={(uint32_t)arrays[3]+1,(uint32_t)arrays[5]+original[0],
        (uint32_t)arrays[7]+member_count,data_at+4};
    for (int i=3;i>=0;--i) {
        const uint64_t pair[2]={(uintptr_t)moved[i],counts[i]};
        if (!api->write(table+16u+16u*i,pair,sizeof pair)) continue;
        for (int j=i;j<4;++j) api->write(table+16u+16u*j,arrays+2u+2u*j,16);
        return false; /* retain allocations if a reader observed a copy */
    }
    const uint64_t index[2]={custom,arrays[3]};
    if (api->write(arrays[0]+16u*empty,index,sizeof index)) {
        const uint64_t cleared[2]={0};
        api->write(arrays[0]+16u*empty,cleared,sizeof cleared);
        for (unsigned j=0;j<4;++j) api->write(table+16u+16u*j,arrays+2u+2u*j,16);
        return false;
    }
    assassination_delta=custom;
    api->log(owner,"[ASSASSINATION] 1500-second mission timer registered");
    return true;
}
