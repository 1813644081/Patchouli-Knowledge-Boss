/* Production spawn, tick, native pose, health, sync and lifetime paths. */
static void test_tower_gravity(void)
{
    NativeProp *p=&native_props[0];
    const float floor[3]={-5.78923f,-266.48657f,4.05193f};
    const float rest=floor[2]+1.44f;
    const bool old_ready=terrain_probe_ready;
    const uint32_t old_probe=terrain_probe_bolt;
    HfFn_FireProjectile old_fire=fire_projectile;
    const unsigned previous_shots=fixture_native_shots;
    uint8_t *pool=calloc(1,PROJECTILE_TYPE+PROJECTILE_SLOTS*4);assert(pool && !fixture_projectile_ptr);
    pool[offsetof(HfProjectileSystem,running)]=1;fixture_projectile_ptr=pool;
    fire_projectile=fixture_fire;terrain_probe_bolt=234;terrain_probe_ready=true;
    clear_terrain_queries();
    prop33_expected=PROP_TOWER;prop33_prebind=true;prop33_net=954;prop33_authority_bit=1;
    prop33_fail=prop33_cancel=prop33_bad_unit=prop33_fail_send=prop33_readonly=prop33_alternate=false;
    prop33_values(2007,3000,0);
    ULONGLONG n=GetTickCount64();
    spawn_falling_tower(0,floor,n);
    assert(p->entity==42 && fabsf(p->goal[2]-rest-2)<.0001f);
    const unsigned generation=p->generation;
    tick_native_props(n);
    assert(prop_can_emit(p) && p->health==2007);
    const unsigned writes_before=writes;
    for (unsigned j=1;j<=14;++j) {
        n+=50;tick_native_props(n);
        float t=j*.05f,expected=rest+fmaxf(0,2-4.905f*t*t);
        assert(fabsf(p->goal[2]-expected)<.0001f && !memcmp(p->goal,prop_actual,12));
        assert(tower_armed && prop_can_emit(p) && !memcmp(prop_actual,arcane_towers[0].origin,12));
        if (!(j&1)) {publish_prop(0,n,false);assert(!memcmp(prop33_packet.origin,p->goal,12));}
        tick_native_props(n);assert(fabsf(p->goal[2]-expected)<.0001f);
    }
    assert(fixture_native_shots==previous_shots+1 && arcane_towers[0].drop.query);
    uint32_t from=0;memcpy(&from,pool+PROJECTILE_SOURCE,4);assert(from==42);
    /* A lower verified floor unlocks a second fall, capped even after a hitch. */
    TerrainQuery *q=&terrain_queries[0];assert(q->state==1 && q->key==arcane_towers[0].drop.query);
    assert(q->start[2]>floor[2] && q->start[2]<p->goal[2]-1.4f);
    q->state=2;memcpy(q->hit,floor,12);q->hit[2]-=4;
    tick_native_props(++n);
    assert(fabsf(p->goal[2]-rest)<.0001f);
    tick_native_props(n+=5600);assert(fabsf(p->goal[2]-(rest-.04905f))<.0001f);
    for (unsigned j=0;j<10;++j) tick_native_props(n+=100);
    assert(fabsf(p->goal[2]-(rest-4))<.0001f && arcane_towers[0].drop.query);
    /* Missed support samples, no target, and a replacement actor cannot sink or refill it. */
    for (unsigned j=0;j<16;++j) {
        tick_native_props(n+=100);assert(p->health==2007 && writes==writes_before && tower_armed);
        assert(fabsf(p->goal[2]-(rest-4))<.0001f);
    }
    assert(arcane_towers[0].drop.query);
    retire_native_prop(0,false);forget_construct_binding(0);
    assert(!arcane_towers[0].drop.query && !terrain_queries[0].state);
    ++prop33_net;prop33_values(3000,3000,0);
    spawn_falling_tower(0,floor,n+=25000);tick_native_props(n);
    assert(p->entity && p->generation!=generation && p->health==3000 && !arcane_towers[0].drop.speed);
    assert(fabsf(p->goal[2]-rest-2)<.0001f);
    /* Three independent supports. Remote and stale generations are read-only. */
    for (unsigned i=1;i<3;++i) {
        native_props[i]=*p;native_props[i].entity+=i;
        arcane_towers[i]=arcane_towers[0];
        arcane_towers[i].base[2]-=i*2.0f;
    }
    native_props[2].remote=true;--arcane_towers[1].drop.generation;
    tick_tower_drop(1,n+50);tick_tower_drop(2,n+50);
    assert(native_props[1].goal[2]==p->goal[2] && native_props[2].goal[2]==p->goal[2]);
    native_props[2].remote=false;++arcane_towers[1].drop.generation;
    for (unsigned j=0;j<15;++j) {
        n+=80;
        for (unsigned i=0;i<3;++i) tick_tower_drop(i,n);
    }
    for (unsigned i=0;i<3;++i) {
        assert(fabsf(native_props[i].goal[2]-(rest-2*i))<.0001f);
        assert(!arcane_towers[i].drop.speed);
        reset_tower_drop(i);
        if (i) native_props[i]=(NativeProp){0};
    }
    retire_native_prop(0,false);forget_construct_binding(0);
    memset(arcane_towers,0,sizeof arcane_towers);
    fixture_projectile_ptr=NULL;free(pool);fire_projectile=old_fire;
    terrain_probe_bolt=old_probe;terrain_probe_ready=old_ready;
    prop33_prebind=false;prop33_have_desc=prop33_have_net=prop33_have_object=false;
    prop33_authority_bit=-1;fixture_native_shots=previous_shots;
    puts("PASS tower gravity: native pose, single receiver, 10Hz wire, 3 independent floors, support loss, stale/remote guards, missed probes and respawn");
}
