/* Exercise production prop ticks with no MotionManager at all. The mock unit
 * has distinct pending/world poses: local writes alone cannot stop falling. */
static float prop_pending[3],prop_actual[3];
static unsigned prop_teleports,prop_local_writes,prop_updates,prop_reentry;
static bool prop_retire_in_teleport,prop_drop_update;
static const float *prop_node(uint32_t unit,int32_t node)
{assert(unit==123 && node==0);return prop_actual;}
static void prop_local(uint32_t unit,int32_t node,const float *point)
{assert(unit==123 && node==0);++prop_local_writes;memcpy(prop_pending,point,12);}
static void prop_teleport(uint32_t unit,int32_t node,const float *point)
{
    assert(unit==123 && node==0);++prop_teleports;memcpy(prop_pending,point,12);
    if (prop_retire_in_teleport) memset(&native_props[3],0,sizeof native_props[3]);
}
static void prop_update(void *world,void *object)
{
    assert(world==fixture_mission && object==fixture_unit_object);++prop_updates;
    if (prop_reentry) {
        --prop_reentry;
        assert(!native_prop_pose(123,world,object));
    }
    if (!prop_drop_update) memcpy(prop_actual,prop_pending,12);
}
static ConstructPacket prop_remote_packet;
static int prop_remote_authority(HfMod *mod,uint32_t entity) {(void)mod;(void)entity;return 0;}
static uint32_t prop_remote_local(HfMod *mod,uint32_t network)
{(void)mod;return network==88 ? 42 : INVALID_ENTITY;}
static uint32_t prop_remote_share(HfMod *mod,uint64_t key,void *out,uint32_t size)
{
    (void)mod;
    if (key!=encounter_row_key(prop_slot_key+3) || size!=sizeof prop_remote_packet) return 0;
    memcpy(out,&prop_remote_packet,size);return size;
}
static void test_prop_pose(void)
{
    memset(native_props,0,sizeof native_props);
    initialization_committed=runtime_core_ready=true;
    const HfApi *saved_api=api;HfApi mock=*api;api=&mock;mock.is_authority=fixture_authority;
    void *world=fixture_mission;fixture_core.world_count=1;fixture_core.worlds=&world;
    memcpy(fixture_unit_object+8,&(uint32_t){123},4);
    memcpy(fixture_unit_object+0x18,&world,sizeof world);
    memcpy(fixture_descriptor,&(HfRef){0xB00},8);memcpy(fixture_descriptor+8,&(uint32_t){42},4);
    memcpy(fixture_descriptor+12,&(uint32_t){123},4);memcpy(fixture_descriptor+16,&(uint32_t){77},4);
    native_prop_resources[PROP_BOOK]=native_prop_resources[PROP_TOWER]=0xB00;
    unit_from_handle=fixture_unit;describe_entity=fixture_describe;node_position=prop_node;
    set_local_position=prop_local;unit_teleport_local_position=prop_teleport;original_update_unit=prop_update;
    /* No visual resources or health manager: hold a newly resolving carrier
     * without enabling fake actors, inventing health, or needing a visual. */
    grimoire_resource=0;small_stone_visuals[METAL]=0;
    set_visibility=NULL;actor_by_name=NULL;enable_unit_actors=NULL;
    NativeProp *p=&native_props[3];
    *p=(NativeProp){.entity=42,.unit=123,.network=77,.kind=PROP_BOOK,.world=world,
        .initialized=true,.health_initialized=true,.health=173,.goal={7,8,9}};
    const unsigned before_writes=writes;
    /* Simulate ten minutes of gravity before each production update. */
    for (unsigned tick=0;tick<6000;++tick) {
        prop_actual[2]-=2;p->goal[0]=7+2*sinf(tick*.01f);
        tick_native_props(10000u+tick*100u);
        assert(p->pose_ready && !memcmp(prop_actual,p->goal,12) && p->health==173);
    }
    assert(prop_teleports==6000 && prop_updates==6000 && writes==before_writes);
    unit_teleport_local_position=NULL;prop_actual[2]-=4;
    assert(native_prop_pose(123,world,fixture_unit_object) && p->pose_ready);
    assert(prop_local_writes==1 && !memcmp(prop_actual,p->goal,12));
    unit_teleport_local_position=prop_teleport;
    unsigned before=prop_updates;prop_reentry=1;
    assert(native_prop_pose(123,world,fixture_unit_object) && prop_updates==before+1 && !prop_reentry);
    before=prop_updates;prop_actual[2]-=3;
    unit_update(world,fixture_unit_object);
    assert(prop_updates==before+1 && p->pose_ready && !memcmp(prop_actual,p->goal,12));
    prop_drop_update=true;prop_actual[2]-=5;
    assert(native_prop_pose(123,world,fixture_unit_object) && !p->pose_ready);prop_drop_update=false;
    before=prop_teleports;
    p->linked=true;assert(!native_prop_pose(123,world,fixture_unit_object));p->linked=false;
    p->anchor=999;assert(!native_prop_pose(123,world,fixture_unit_object));p->anchor=0;
    p->killed=true;assert(!native_prop_pose(123,world,fixture_unit_object));p->killed=false;
    p->network=78;assert(!native_prop_pose(123,world,fixture_unit_object));p->network=77;
    p->goal[2]=NAN;assert(!native_prop_pose(123,world,fixture_unit_object));p->goal[2]=9;
    fixture_core.world_count=0;assert(!native_prop_pose(123,world,fixture_unit_object));fixture_core.world_count=1;
    assert(!native_prop_pose(123,world,fixture_unit_object+1));
    assert(prop_teleports==before);
    prop_retire_in_teleport=true;before=prop_updates;
    assert(native_prop_pose(123,world,fixture_unit_object) && prop_updates==before);
    prop_retire_in_teleport=false;
    /* Reuse the slot for a tower with a new network identity. */
    memcpy(fixture_descriptor+16,&(uint32_t){88},4);
    native_props[0]=(NativeProp){.entity=42,.unit=123,.network=88,.kind=PROP_TOWER,.world=world,
        .initialized=true,.health_initialized=true,.health=2999,.goal={-4,12,20}};
    prop_actual[2]=-40;tick_native_props(700000);
    assert(native_props[0].pose_ready && !memcmp(prop_actual,native_props[0].goal,12));
    assert(!memcmp(arcane_towers[0].origin,prop_actual,12) && native_props[0].health==2999);
    memset(native_props,0,sizeof native_props);memset(construct_network,0,sizeof construct_network);
    mock.is_authority=prop_remote_authority;mock.share_get=prop_remote_share;mock.entity_of_network=prop_remote_local;
    combat_epoch=123;combat_authority_lost=encounter_over=false;last_spell.start=0;remote_finale_stage=0;
    memset(fixture_mission+0x14,0,4);
    construct_network[0].entity=42;construct_network[0].network=88;construct_network[0].kind=PROP_BOOK;
    prop_remote_packet=(ConstructPacket){.version=PROP_WIRE_VERSION,.epoch=123,.generation=27,.state=PROP_BOUND,.network=88,.kind=PROP_BOOK,.slot=3,.sequence=1,.origin={21,22,23}};
    sync_constructs(710000);tick_native_props(710000);
    assert(native_props[3].pose_ready && !memcmp(prop_actual,prop_remote_packet.origin,12));
    prop_remote_packet.sequence=2;prop_remote_packet.origin[2]=30;
    sync_constructs(710100);tick_native_props(710100);
    assert(native_props[3].pose_ready && prop_actual[2]==30);
    prop_remote_packet.sequence=1;prop_remote_packet.origin[2]=-10;
    sync_constructs(710200);tick_native_props(710200);assert(prop_actual[2]==30);
    api=saved_api;
    puts("PASS props: production tick holds tower/book without motion records; 6000 gravity steps, committed world pose, local fallback, failed commit, reentry/retirement, identity/world/parent guards, slot reuse; client metadata/pose and stale sequence rejection; no Health writes");
}
