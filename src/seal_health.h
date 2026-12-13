/* SDK 20 / 25480438. HealthZoneOfNode stops on the FIRST zero zone ID
 * (+0x60), then scans a zero-terminated array of at most 24 hit names.
 * Hit events can name the scene node or a concrete shape. Cover both
 * without ever editing a donor, borrowing a body zone or paying twice. */
enum { SEAL_ID=0x60, SEAL_NODES=0x1c8, SEAL_KEYS=24, SEAL_ROWS=2 };
_Static_assert(SEAL_NODES+4*SEAL_KEYS==HEALTH_ZONE_STRIDE,"zone key count");
_Static_assert(HEALTH_ZONE_FIRST+HEALTH_ZONE_COUNT*HEALTH_ZONE_STRIDE<=sizeof(HfHealth),"zone table bounds");
_Static_assert(sizeof rear_circle_actor_names/sizeof *rear_circle_actor_names==33,"private seal geometry");
static unsigned seal_count(bool familiar) {return familiar ? 25u : 33u;}
static uint32_t seal_key(unsigned index)
{return index ? rear_circle_actor_names[index-1] : REAR_CIRCLE_NODE_HASH;}
static bool seal_hit_name(bool familiar,uint32_t node)
{
    if (!node) return false;
    for (unsigned j=0;j<=seal_count(familiar);++j) if (seal_key(j)==node) return true;
    return false;
}
static uint32_t seal_word(const uint8_t *row,unsigned start)
{uint32_t value;memcpy(&value,row+start,4);return value;}
static uintptr_t zone_address(const HfHealth *health,unsigned z)
{return (uintptr_t)health+HEALTH_ZONE_FIRST+(size_t)z*HEALTH_ZONE_STRIDE;}
static bool seal_zone_valid(const HfHealth *health,uintptr_t zone,bool familiar,uint32_t key)
{
    if (!health || !key || !health_zone_address(health,zone)) return false;
    uint32_t name,armor;float share;
    if (!read_value((const void *)zone,SEAL_ID,&name,4) ||
        !read_value((const void *)zone,HEALTH_ZONE_ARMOR_OFFSET,&armor,4) ||
        !read_value((const void *)zone,0xf8,&share,4) || armor!=ARMOR_MAGIC_CIRCLE || share!=.5f) return false;
    for (unsigned k=0;k<=seal_count(familiar);++k)
        if (seal_key(k)==key) return name==seal_key((k/SEAL_KEYS)*SEAL_KEYS);
    return false;
}
static bool seal_tables_valid(const HfHealth *health,bool familiar)
{
    if (!zone_of_node || !health) return false;
    for (unsigned k=0;k<=seal_count(familiar);++k) {
        const uint32_t key=seal_key(k);
        const uintptr_t addr=(uintptr_t)zone_of_node(0,(void *)health,key);
        if (!seal_zone_valid(health,addr,familiar,key)) return false;
    }
    return true;
}
static bool configure_rear_circle(HfHealth *health,bool familiar)
{
    if (!health || !zone_of_node) return false;
    /* Idempotent across entity reloads, including a second armor pass. */
    unsigned base=0;
    for (;base<HEALTH_ZONE_COUNT;++base) {
        uint32_t id;
        if (api->read(zone_address(health,base)+SEAL_ID,&id,4)) return false;
        if (!id || id==REAR_CIRCLE_NODE_HASH) break;
        if (seal_hit_name(familiar,id)) return false;
    }
    if (base+SEAL_ROWS>HEALTH_ZONE_COUNT) return false;
    uint8_t previous[SEAL_ROWS][HEALTH_ZONE_STRIDE],next[SEAL_ROWS][HEALTH_ZONE_STRIDE];
    const uintptr_t start=zone_address(health,base);
    if (api->read(start,previous,sizeof previous)) return false;
    memcpy(next,previous,sizeof previous);
    for (unsigned n=0;n<SEAL_ROWS;++n) {
        const unsigned first=n*SEAL_KEYS;
        const uint32_t id=seal_key(first),armor=ARMOR_MAGIC_CIRCLE;
        const int32_t hp=INT32_MAX;
        const float ratio=.5f;
        uint8_t *row=next[n];
        const uint32_t old=seal_word(row,SEAL_ID);
        if (old && old!=id) return false;
        for (unsigned j=0;j<SEAL_KEYS;++j) {
            const uint32_t key=first+j<=seal_count(familiar) ? seal_key(first+j) : 0;
            const unsigned at=SEAL_NODES+j*4;
            const uint32_t was=seal_word(row,at);
            if (was && was!=key) return false;
            memcpy(row+at,&key,4);
        }
        memcpy(row+SEAL_ID,&id,4);
        memcpy(row+HEALTH_ZONE_ARMOR_OFFSET,&armor,4);
        memcpy(row+0xe8,&hp,4);memcpy(row+0xf8,&ratio,4);
        row[0xf3]=row[0xf4]=row[0x154]=0;
        /* Direct hits share health. Do not add an extra explosion receiver. */
        row[0x143]=0;
    }
    bool ok=record_write_verified(start,next,sizeof next);
    for (unsigned k=0;ok && k<=seal_count(familiar);++k)
        ok=(uintptr_t)zone_of_node(0,health,seal_key(k))==zone_address(health,base+k/SEAL_KEYS);
    if (!ok || !seal_tables_valid(health,familiar)) {
        const bool restored=record_write_verified(start,previous,sizeof previous);
        PW_LOG(api, owner,"[SEAL-ZONE] role=%s verification failed base=%u rollback=%u",familiar?"koakuma":"boss",base,restored);
        return false;
    }
    PW_LOG(api, owner,"[SEAL-ZONE] role=%s bone=96 zones=%u/%u names=%u armor=%u share=0.5 verified=1",
             familiar?"koakuma":"boss",base,base+1,seal_count(familiar)+1u,ARMOR_MAGIC_CIRCLE);
    return true;
}
