/* Independent, zero-damage swept probes for a unit that can lack a native
 * motion record. Only traversed segments are positive evidence of clearance.
 * A contact, timeout, counter gap, world change or slot reuse never is. */
static uint32_t flight_bolt,flight_damage,flight_blast;
static bool register_flight_query(const HfApi *hf,HfMod *mod)
{
    const HfDamage d={.size=sizeof d,.base=HF_DAMAGE_WORLD_METEOR,.name="patchouli_familiar_sweep",.scale=0};
    flight_damage=hf->add_damage(mod,&d);
    if (!flight_damage || flight_damage==motion_probe_damage || flight_damage==terrain_probe_damage) return false;
    const HfExplosion b={.size=sizeof b,.base=HF_EXPLOSION_G23_STUN_DETONATION,.name="patchouli_familiar_sweep",
        .damage=flight_damage,.inner_radius=.001f,.outer_radius=.001f,.shockwave_radius=.001f};
    flight_blast=hf->add_explosion(mod,&b);
    if (!flight_blast || flight_blast==motion_probe_blast || flight_blast==terrain_probe_blast) return false;
    const HfProjectile p={.size=sizeof p,.base=HF_PROJECTILE_AR23_LIBERATOR,.name="patchouli_familiar_sweep",
        .damage=flight_damage,.impact_explosion=flight_blast};
    flight_bolt=hf->add_projectile(mod,&p);
    return flight_bolt && flight_bolt!=motion_probe_bolt && flight_bolt!=terrain_probe_bolt;
}
/* Sample short clearances before a distant surface removes the projectile.
 * Only this private row differs from the existing terrain and Boss probes. */
static const float flight_query_speed=90.0f;
static bool prepare_flight_query(void)
{
    if (!prepare_collision_probe(flight_bolt,flight_damage,flight_blast)) return false;
    const uintptr_t address=api->projectile_row(flight_bolt);
    HfProjectileSettings q;
    if (!read_value((void *)address,0,&q,sizeof q) || q.type!=flight_bolt ||
        q.damage!=flight_damage || q.impact_explosion!=flight_blast) return false;
    q.velocity=flight_query_speed;q.lifetime=1.05f;
    return record_write_verified(address,&q,sizeof q);
}
enum { FLIGHT_RAYS=9, FLY_ORBIT=0, FLY_LEFT, FLY_RIGHT, FLY_WIDE_LEFT, FLY_WIDE_RIGHT,
       FLY_RISE, FLY_REVERSE, FLY_HOLD };
typedef struct {
    uint32_t epoch,entity,generation,world_generation,boss_id;
    const HfProjectileSystem *pool;
    float from[3],dir[3],distance;
    ULONGLONG until;
    unsigned status,hits;
    MotionRay rays[FLIGHT_RAYS];
} FlightSweep;
typedef struct {
    FlightSweep sweep;
    uint32_t epoch,generation,unit,attempt;
#if PATCHOULI_PLAYER
    ULONGLONG frame,retry;
#else
    ULONGLONG frame,retry,log_at;
#endif
    float position[3],angle,speed,look[2];
    int sign;
    unsigned mode;
    bool initialized,low_only;
    float remote_start[3],remote_goal[3];
#if PATCHOULI_PLAYER
    ULONGLONG received;
#else
    ULONGLONG received,root_log;
    unsigned rebases,unconfirmed;
#endif
    float observed_speed;
} FamiliarFlight;
static FamiliarFlight flight;
static volatile LONG familiar_root_active;
static void reset_flight(void)
{
    InterlockedExchange(&familiar_root_active,0);
    memset(&flight,0,sizeof flight);
}
#if PATCHOULI_PLAYER
#define flight_note(state,now) ((void)0)
#else
static void flight_note(const char *state,ULONGLONG now)
{
    if (flight.log_at>now) return;
    flight.log_at=now+900;
    PW_LOG(api, owner,"[FAMILIAR-NAV] %s gen=%u mode=%u side=%d pos=%.2f,%.2f,%.2f blocked_mask=%x",
        state,flight.generation,flight.mode,flight.sign,flight.position[0],flight.position[1],flight.position[2],flight.sweep.hits);
}
#endif
static void flight_contact(const float *where)
{
    FlightSweep *s=&flight.sweep;
    float point[3];
    if (s->status!=NAV_PENDING || !read_value(where,0,point,12) || !encounter_point_valid(point)) return;
    for (unsigned j=0;j<FLIGHT_RAYS;++j) {
        const MotionRay *q=&s->rays[j];
        if (!q->state) continue;
        float dot=0,err=0;
        for (unsigned a=0;a<3;++a) dot+=(point[a]-q->start[a])*s->dir[a];
        if (dot<-.08f || dot>s->distance+.32f) continue;
        for (unsigned a=0;a<3;++a) {float d=point[a]-q->start[a]-s->dir[a]*dot;err+=d*d;}
        if (err<.045f) s->hits|=1u<<j;
    }
}
static bool flight_current(const FlightSweep *s)
{
    return s->epoch && s->epoch==combat_epoch && s->world_generation==terrain_query_generation &&
        s->boss_id==boss.entity && !combat_authority_lost && host_simulates_boss() &&
        (s->entity==boss.entity ? !familiar_entity :
         (s->entity==(uint32_t)familiar_entity && s->generation==familiar_life.generation));
}
static bool flight_begin(const float start[3],const float end[3],uint32_t entity,ULONGLONG now)
{
    if (!runtime_projectiles_ready || !bolt_pool_verified || !fire_projectile || !flight_bolt ||
        !encounter_point_valid(start) || !encounter_point_valid(end)) return false;
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);uint8_t running=0;
    if (!read_value(system,offsetof(HfProjectileSystem,running),&running,1) || running!=1) return false;
    const float dist=hypotf(horizontal_range(start,end),end[2]-start[2]);
    if (!isfinite(dist) || dist<.02f || dist>80.0f) return false;
    FlightSweep *s=&flight.sweep;
    *s=(FlightSweep){.pool=system,.epoch=combat_epoch,.generation=familiar_life.generation,
        .world_generation=terrain_query_generation,.entity=entity,.boss_id=boss.entity,.until=now+240u+(ULONGLONG)ceilf((dist+.32f)*1000/flight_query_speed),
        .status=NAV_PENDING,.distance=dist};
    if (!flight_current(s)) {s->status=NAV_IDLE;return false;}
    memcpy(s->from,start,12);
    for (unsigned a=0;a<3;++a) s->dir[a]=(end[a]-start[a])/dist;
    const float h=hypotf(s->dir[0],s->dir[1]);
    const float right[2]={h>.01f ? -s->dir[1]/h : 1,h>.01f ? s->dir[0]/h : 0};
    for (unsigned j=0;j<FLIGHT_RAYS;++j) {
        MotionRay *q=&s->rays[j];
        const float across=((int)(j%3)-1)*.54f;
        q->start[0]=start[0]+right[0]*across;q->start[1]=start[1]+right[1]*across;
        q->start[2]=start[2]+.12f+.93f*(float)(j/3);
        if (h<.25f) { /* Vertical sweeps need a footprint, not parallel stacked rays. */
            q->start[0]=start[0]+across;q->start[1]=start[1]+((int)(j/3)-1)*.45f;
            q->start[2]=start[2]+(s->dir[2]>0 ? 1.98f : .12f);
        }
        uint32_t before,after;
        if (!read_value(system,PROJECTILE_COUNTER,&before,4)) {s->status=NAV_IDLE;return false;}
        q->state=1;
        fire_projectile(system,flight_bolt,q->start,s->dir,entity,0,0);
        if (s->status!=NAV_PENDING || !flight_current(s) || hf_global_ProjectileSystem(owner)!=system) {
            s->status=NAV_IDLE;return false;
        }
        q->tracked=read_value(system,PROJECTILE_COUNTER,&after,4) && after-before==1u;
        q->ticket=before;
    }
    return true;
}
static unsigned flight_poll(ULONGLONG now)
{
    FlightSweep *s=&flight.sweep;
    if (s->status==NAV_IDLE) return NAV_IDLE;
    if (!flight_current(s) || now>=s->until || hf_global_ProjectileSystem(owner)!=s->pool) {
        s->status=NAV_IDLE;return NAV_IDLE;
    }
    if (s->hits) return s->status=NAV_BLOCKED;
    if (s->status!=NAV_PENDING) return s->status;
    uint32_t counter;
    if (!read_value(s->pool,PROJECTILE_COUNTER,&counter,4)) return NAV_PENDING;
    bool clear=true;
    for (unsigned j=0;j<FLIGHT_RAYS;++j) {
        MotionRay *q=&s->rays[j];
        if (q->state==2) continue;
        float point[3];const BoltVisual shot={.ticket=q->ticket,.type=flight_bolt,.entity=s->entity};
        if (q->tracked && bolt_mesh_position(s->pool,counter,&shot,point)) {
            float along=0,error=0;
            for (unsigned a=0;a<3;++a) along+=(point[a]-q->start[a])*s->dir[a];
            for (unsigned a=0;a<3;++a) {float d=point[a]-q->start[a]-s->dir[a]*along;error+=d*d;}
            if (along>=s->distance+.32f && error<.09f) q->state=2;
        }
        if (q->state!=2) clear=false;
    }
    if (clear) {s->status=NAV_CLEAR;s->until=now+450;}
    return s->status;
}
