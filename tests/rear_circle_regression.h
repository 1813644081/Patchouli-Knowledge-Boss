/* SDK boundary, real production visibility/actor path, and delayed cleanup. */
static HfHealthManager circle_manager;
static void *circle_manager_ptr=&circle_manager;
static uint8_t circle_record[0x1b8],circle_ext[0x1c];
static uint32_t circle_nodes_count=100,circle_named_node=96,circle_actor_limit=33;
static unsigned circle_scale_calls,circle_enabled_actors,circle_disabled_actors;
static HfRef circle_unit_resource;
static float circle_scale,circle_point[3]={7,8,9};
static bool circle_name_exists=true;
static uintptr_t circle_global(HfMod *mod,const char *name)
{return !strcmp(name,"HealthManager") ? (uintptr_t)&circle_manager_ptr : fixture_global(mod,name);}
static uint32_t circle_count(uint32_t unit) {assert(unit==123);return circle_nodes_count;}
static HfRef circle_resource(uint32_t unit) {assert(unit==123);return circle_unit_resource;}
static uint8_t circle_has_node(uint32_t unit,uint32_t name)
{assert(unit==123 && name==REAR_CIRCLE_NODE_HASH);return circle_name_exists;}
static uint32_t circle_node_index(uint32_t unit,uint32_t name)
{assert(unit==123 && name==REAR_CIRCLE_NODE_HASH && circle_name_exists);return circle_named_node;}
static void circle_set_scale(uint32_t unit,int32_t node,const float *scale)
{assert(unit==123 && node==96 && scale[0]==scale[1] && scale[1]==scale[2]);circle_scale=scale[0];++circle_scale_calls;}
static const float *circle_position(uint32_t unit,int32_t node)
{assert(unit==123 && node==96);return circle_point;}
static uint32_t circle_actor(uint32_t unit,uint32_t name,uint32_t *index)
{
    assert(unit==123);(void)index;
    for (unsigned i=0;i<circle_actor_limit;++i) if (name==rear_circle_actor_names[i]) return i+1;
    return 0;
}
static void circle_enable(const uint32_t *ids,uint32_t count,int enabled)
{assert(count==circle_actor_limit);for(unsigned i=0;i<count;++i)assert(ids[i]==i+1);if(enabled)circle_enabled_actors+=count;else circle_disabled_actors+=count;}
static void circle_health(int32_t hp,uint32_t life)
{memcpy(circle_record+0x14,&hp,4);memcpy(circle_record+0x19c,&life,4);}
static void test_rear_circle(void)
{
    const HfApi *saved=api;HfApi mock=*api;api=&mock;mock.global=circle_global;
    HfMod *saved_owner=owner;owner=(HfMod *)&api;
    void *world=fixture_mission,*descriptor=fixture_descriptor;
    fixture_core.worlds=&world;fixture_core.world_count=1;
    memcpy(fixture_unit_object+0x18,&world,sizeof world);
    boss=(BossInstance){.entity=42,.network=77,.health_index=0};boss_resource=0xB00;unit_resource=0xABCD;
    familiar_resource=0xC00;familiar_unit_resource=0xBCDE;familiar_entity=familiar_unit=0;
    memcpy(fixture_descriptor,&boss_resource,8);memcpy(fixture_descriptor+8,&(uint32_t){42},4);
    memcpy(fixture_descriptor+12,&(uint32_t){123},4);memcpy(fixture_descriptor+16,&(uint32_t){77},4);
    circle_manager=(HfHealthManager){.count=1,.descriptors=&descriptor,.records=circle_record,.ext=circle_ext};
    memcpy(circle_ext+0x14,&(int32_t){1000},4);circle_health(500,0);
    uint32_t bucket[1][2]={{42,0}};struct {void *buckets;uint32_t capacity,empty,multiplier;} map={bucket,1,0,1};
    memcpy((uint8_t *)&circle_manager+0x1030,&map,20);
    unit_from_handle=fixture_unit;describe_entity=fixture_describe;unit_resource_name=circle_resource;
    node_count=circle_count;node_position=circle_position;unit_has_node=circle_has_node;unit_node=circle_node_index;
    set_local_scale=circle_set_scale;actor_by_name=circle_actor;enable_unit_actors=circle_enable;
    unit_physics_handles=NULL;circle_unit_resource=unit_resource;
    const unsigned writes_before=writes;
    float pose[16];assert(rear_circle_pose(42,3.25f,pose) && !memcmp(pose+12,circle_point,12));
    enable_rear_circle_actors(123);assert(circle_enabled_actors==33 && circle_scale==1);
    circle_health(0,2);enable_rear_circle_actors(123);assert(circle_enabled_actors==33);
    NativeIdentity body;
    assert(native_identity(42,boss_resource,77,123,world,&body));
    HfFn_UnitSetUnitVisibility saved_hide=set_visibility;set_visibility=NULL;
    protect_corpse(&body,1000);set_visibility=saved_hide;
    assert(circle_scale<.001f && circle_corpse_current() && circle_disabled_actors==33);
    /* A new owner of the same entity/unit numbers must not inherit the hide. */
    memcpy(fixture_descriptor+16,&(uint32_t){78},4);boss.network=78;circle_health(500,0);
    assert(!circle_corpse_current());enable_rear_circle_actors(123);assert(circle_scale==1 && circle_enabled_actors==66);
    memcpy(fixture_descriptor+16,&(uint32_t){77},4);boss.network=77;assert(circle_corpse_current());
    ++combat_epoch;assert(!circle_corpse_current());--combat_epoch;
    circle_corpse_object=(uint8_t *)circle_corpse_object+1;assert(!circle_corpse_current());circle_corpse_object=(uint8_t *)circle_corpse_object-1;
    fixture_core.world_count=0;assert(!circle_corpse_current() && !rear_circle_visibility(123,false));fixture_core.world_count=1;
    for (unsigned count=99;count<=101;count+=2) {circle_nodes_count=count;assert(!rear_circle_visibility(123,true) && !rear_circle_pose(42,3.25f,pose));}
    circle_nodes_count=100;circle_name_exists=false;assert(!rear_circle_visibility(123,true));circle_name_exists=true;
    circle_named_node=99;assert(!rear_circle_visibility(123,true));circle_named_node=96;
    circle_unit_resource=0xBAD;assert(!rear_circle_visibility(123,false));circle_unit_resource=unit_resource;
    circle_point[2]=NAN;assert(!rear_circle_pose(42,3.25f,pose));circle_point[2]=9;
    /* Optional name APIs missing: exact 100-node private asset is still valid. */
    unit_has_node=NULL;unit_node=NULL;assert(rear_circle_visibility(123,true));
    /* Koakuma uses the same node, retaining all 25 native circle actors. */
    const bool prior_end=encounter_over,prior_loss=combat_authority_lost;
    encounter_over=combat_authority_lost=false;
    boss.entity=41;familiar_entity=42;familiar_unit=123;familiar_world=world;
    familiar_life=(CompanionLife){.entity=42,.network=77,.unit=123,.object=fixture_unit_object,
        .boss_id=41,.epoch=combat_epoch,.generation=1,.state=COMP_LIVE};
    memcpy(fixture_descriptor,&familiar_resource,8);circle_unit_resource=familiar_unit_resource;circle_actor_limit=25;
    ++familiar_life.epoch;assert(!restore_live_rear_circle(123));--familiar_life.epoch;
    familiar_life.object=NULL;assert(!restore_live_rear_circle(123));familiar_life.object=fixture_unit_object;
    enable_rear_circle_actors(123);assert(circle_enabled_actors==91 && circle_scale==1);
    circle_health(0,2);assert(!restore_live_rear_circle(123));assert(rear_circle_visibility(123,false) && circle_scale<.001f);
    circle_health(500,0);assert(restore_live_rear_circle(123) && circle_scale==1);
    familiar_entity=familiar_unit=0;familiar_world=NULL;familiar_life=(CompanionLife){0};
    encounter_over=prior_end;combat_authority_lost=prior_loss;boss.entity=INVALID_ENTITY;
    assert(writes==writes_before);api=saved;owner=saved_owner;
    puts("PASS rear circles: node 96 pose/visibility; 33/25 actors; restore on live identity, hide on death; stale network/object/epoch/world cleanup refused; 99/101-node and wrong-name assets refused; no Health writes");
}
