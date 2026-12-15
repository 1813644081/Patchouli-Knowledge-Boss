/* A tower's native hit actor is keyframed. Simulate gravity on its one
 * authoritative world root, not on the mesh or the actor separately.
 * The normal pose/readback path supplies the beam and the wire position. */
static void reset_tower_drop(unsigned slot)
{
    TowerDrop *d=&arcane_towers[slot].drop;
    if (d->query) {
        for (unsigned i=0;i<TERRAIN_QUERY_COUNT;++i)
            if (terrain_queries[i].key==d->query) terrain_queries[i].state=0;
    }
    *d=(TowerDrop){0};
}

static void spawn_falling_tower(unsigned slot,const float floor[3],ULONGLONG now)
{
    if (slot>=TOWER_COUNT || !encounter_point_valid(floor)) return;
    NativeProp *p=&native_props[slot];
    if (p->entity || p->remote || p->retiring) return;
    const uint32_t epoch=combat_epoch;
    const float start[]={floor[0],floor[1],floor[2]+TOWER_CENTER_ABOVE_FLOOR+2.0f};
    if (!encounter_point_valid(start)) return;
    spawn_native_prop(slot,PROP_TOWER,start,now);
    if (!p->entity || p->kind!=PROP_TOWER || !p->generation || p->epoch!=epoch ||
        combat_epoch!=epoch || p->remote || p->retiring || memcmp(p->goal,start,sizeof start)) return;
    reset_tower_drop(slot);
    memcpy(arcane_towers[slot].base,floor,sizeof start);
    memcpy(arcane_towers[slot].origin,start,sizeof start);
    arcane_towers[slot].drop=(TowerDrop){.epoch=epoch,.generation=p->generation};
}

/* The launch query already established a support. Never turn a delayed,
 * lost or invalid response into permission to fall through the level. */
static void tick_tower_drop(unsigned slot,ULONGLONG now)
{
    TowerDrop *d=&arcane_towers[slot].drop;
    NativeProp *p=&native_props[slot];
    if (!d->generation || p->kind!=PROP_TOWER || p->remote || p->state!=PROP_BOUND ||
        p->generation!=d->generation || d->epoch!=p->epoch || p->killed || !prop_owner(p)) return;
    float *floor=arcane_towers[slot].base;
    if (!encounter_point_valid(floor) || !encounter_point_valid(p->goal) ||
        horizontal_range(floor,p->goal)>.02f) return;
    if (!d->integrated_at || d->integrated_at<p->bound_at) d->integrated_at=now;
    if (now<d->integrated_at) return;
    const float dt=fminf(.1f,.001f*(float)(now-d->integrated_at));
    d->integrated_at=now;
    const float rest=floor[2]+TOWER_CENTER_ABOVE_FLOOR;
    if (p->goal[2]>rest) {
        const float gravity=9.81f;
        const float distance=(d->speed+.5f*gravity*dt)*dt;
        p->goal[2]=fmaxf(rest,p->goal[2]-distance);
        d->speed+=gravity*dt;
        if (p->goal[2]>rest) return;
        d->speed=0;
        d->check_at=now+90u*slot;
    }
    if (now<d->check_at) return;
    if (d->query) {
        float hit[3];bool pending;
        if (terrain_query_result(d->query,now,hit,&pending)) {
            /* Ignore self contacts, jitter, and out-of-level reports. */
            if (encounter_point_valid(hit) && horizontal_range(floor,hit)<.15f &&
                hit[2]<floor[2]-.04f && floor[2]-hit[2]<=60.0f) floor[2]=hit[2];
        } else if (pending) return;
        d->query=0;
        d->check_at=now+450;
        return;
    }
    /* The capsule ends 1.40 m below the origin. Begin just below it, use
     * the tower as the excluded source, and recheck each support independently.
     * Retiring the life cancels the key, including during a native callback. */
    static unsigned serial;
    const float start[3]={floor[0],floor[1],floor[2]+.02f},down[3]={0,0,-1};
    const unsigned key=0x80000000u | (++serial & 0x7fffffffu);
    d->query=key;
    if (!terrain_query_start(key,start,down,now,(uint32_t)p->entity) && d->query==key) {
        d->query=0;d->check_at=now+450;
    }
}
