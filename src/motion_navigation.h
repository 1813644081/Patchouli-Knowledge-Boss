/* MoveObject mode 4 can fly through a solid wall. Authorize movement only
 * inside an observed, unexpired swept path. The separate familiar controller
 * shares the ray ticket type, never the boss path or its private query row. */
enum { MOTION_RAYS=24 };
enum { NAV_IDLE,NAV_PENDING,NAV_CLEAR,NAV_BLOCKED };
typedef struct {unsigned state;bool tracked;uint32_t ticket;float start[3];} MotionRay;
static uint32_t motion_probe_bolt,motion_probe_damage,motion_probe_blast;
static bool motion_probe_ready;
static bool register_motion_query(const HfApi *hf,HfMod *mod)
{
    const HfDamage damage={.size=sizeof damage,.base=HF_DAMAGE_WORLD_METEOR,.name="patchouli_motion_query",.scale=0};
    motion_probe_damage=hf->add_damage(mod,&damage);
    const HfExplosion blast={.size=sizeof blast,.base=HF_EXPLOSION_G23_STUN_DETONATION,.name="patchouli_motion_query",
        .damage=motion_probe_damage,.inner_radius=.001f,.outer_radius=.001f,.shockwave_radius=.001f};
    motion_probe_blast=hf->add_explosion(mod,&blast);
    const HfProjectile bolt={.size=sizeof bolt,.base=HF_PROJECTILE_AR23_LIBERATOR,.name="patchouli_motion_query",
        .damage=motion_probe_damage,.impact_explosion=motion_probe_blast};
    motion_probe_bolt=hf->add_projectile(mod,&bolt);
    return motion_probe_bolt && motion_probe_damage && motion_probe_blast && motion_probe_bolt!=terrain_probe_bolt &&
        motion_probe_blast!=terrain_probe_blast && motion_probe_damage!=terrain_probe_damage;
}
/* 1500 m/s can cross a whole room between two reads, losing the ticket on
 * the far wall. Slow only the boss query. Its effects and damage remain zero. */
static const float motion_query_speed=48.0f;
static bool prepare_motion_query(void)
{
    if (motion_probe_ready) return true;
    if (!prepare_collision_probe(motion_probe_bolt,motion_probe_damage,motion_probe_blast)) return false;
    const uintptr_t at=api->projectile_row(motion_probe_bolt);
    HfProjectileSettings q;
    if (!read_value((void *)at,0,&q,sizeof q) || q.type!=motion_probe_bolt ||
        q.damage!=motion_probe_damage || q.impact_explosion!=motion_probe_blast) return false;
    q.velocity=motion_query_speed;
    motion_probe_ready=record_write_verified(at,&q,sizeof q);
    return motion_probe_ready;
}

typedef struct {
    float start[3],wanted[3],dir[3],distance,pad;
} MotionLeg;
typedef struct {
    unsigned state;
    bool tracked;
    uint32_t ticket;
    float start[3],dir[3],distance;
} BossProbe;

typedef struct {
    const HfProjectileSystem *pool; /* identity only, never dereference a saved pool */
    uint32_t entity,network,epoch,generation;
    bool active,certified,have_progress;
    unsigned turn,status,count,alternate;
    int side;
    float detour_start[3],progress[3];
    ULONGLONG deadline,valid_until,retry,progress_at;
    MotionLeg scan,proof;
    BossProbe rays[MOTION_RAYS];
} MotionNavigation;
static MotionNavigation motion_navigation;
static void clear_motion_navigation(void) {memset(&motion_navigation,0,sizeof motion_navigation);}

static bool motion_current(const MotionNavigation *n)
{
    return n->entity==boss.entity && n->network==boss.network && n->epoch==combat_epoch &&
        n->generation==terrain_query_generation && initialization_committed && host_simulates_boss();
}

static float motion_projection(const float a[3],const float start[3],const float dir[3],float *error)
{
    float along=0;
    for (unsigned j=0;j<3;++j) along+=(a[j]-start[j])*dir[j];
    *error=0;
    for (unsigned j=0;j<3;++j) {
        const float d=a[j]-start[j]-along*dir[j];
        *error+=d*d;
    }
    return along;
}

static void motion_probe_contact(const float *point)
{
    MotionNavigation *n=&motion_navigation;
    if (!n->active || n->entity!=boss.entity || n->network!=boss.network ||
        n->epoch!=combat_epoch || n->generation!=terrain_query_generation) return;
    float hit[3];
    if (!read_value(point,0,hit,sizeof hit) || !encounter_point_valid(hit)) return;
    for (unsigned i=0;i<n->count;++i) {
        BossProbe *q=&n->rays[i];
        if (!q->state) continue;
        float error;
        const float along=motion_projection(hit,q->start,q->dir,&error);
        if (along>=-.1f && along<=q->distance && error<=.04f) q->state=3;
    }
}

/* A blocked diagonal tries level flight. Only fast climbs and descents
 * prefer a vertical escape to a sidestep. Pure
 * climbs (including cast lock) can never introduce a horizontal command. */
static void motion_detour(MotionNavigation *n,const float pos[3],bool xy,float vz,ULONGLONG now)
{
    n->active=n->certified=false;
    n->status=NAV_BLOCKED;
    n->retry=now+(xy ? 60u : 180u);
    n->progress_at=now;
    if (!xy) {n->turn=n->alternate=0;return;}
    if (!n->turn && !n->alternate) {
        memcpy(n->detour_start,pos,12);
        n->side=boss.move_sequence%2 ? -1 : 1;
    }
    const unsigned alternatives=fabsf(vz)>1.21f ? 2u : fabsf(vz)>.001f ? 1u : 0u;
    if (!n->turn && n->alternate<alternatives) ++n->alternate;
    else {n->turn=(n->turn+1)%8;n->alternate=0;}
    boss.motion_state=MOVE_SIDESTEP;
}

static bool motion_probe_begin(HfProjectileSystem *system,const float pos[3],const float wanted[3],
                               float speed,ULONGLONG now)
{
    MotionNavigation *n=&motion_navigation;
    uint8_t running=0;
    if (!bolt_pool_verified || !fire_projectile || !prepare_motion_query() ||
        !read_value(system,offsetof(HfProjectileSystem,running),&running,1) || running!=1) return false;
    static const int angles[]={0,1,-1,2,-2,3,-3,4};
    const float angle=n->side*angles[n->turn]*.7853981634f,c=cosf(angle),s=sinf(angle);
    MotionLeg *leg=&n->scan;
    memcpy(leg->start,pos,12);memcpy(leg->wanted,wanted,12);
    float *dir=leg->dir;
    dir[0]=wanted[0]*c-wanted[1]*s;
    dir[1]=wanted[0]*s+wanted[1]*c;
    dir[2]=wanted[2];
    if (n->turn || n->alternate==1) dir[2]=0;
    if (n->alternate==2) dir[0]=dir[1]=0;
    const float length=hypotf(hypotf(dir[0],dir[1]),dir[2]);
    if (!(length>0)) return false;
    for (unsigned a=0;a<3;++a) dir[a]/=length;
    const float h=hypotf(dir[0],dir[1]);
    const bool vertical=h<.001f;
    const float fx=vertical ? 1 : dir[0]/h,fy=vertical ? 0 : dir[1]/h;
    leg->pad=vertical ? .15f : .88f;
    leg->distance=leg->pad+fmaxf(.95f,speed*length*.55f);
    const unsigned parallel=vertical ? 9 : dir[2] ? 18 : 12;
    n->count=parallel+(vertical ? 0 : 6);
    memset(n->rays,0,sizeof n->rays);
    /* Model envelope, excluding the decorative rear circle: -0.01..2.66 m.
     * Four three-wide rows face a wall. On slopes also check the front and
     * back of the leading face. Vertical-only sweeps use the full 3x3 grid. */
    for (unsigned i=0;i<n->count;++i) {
        const float across=((int)(i%3)-1)*.72f;
        const float forward=vertical ? ((int)(i/3)-1)*.72f : i<12 ? 0 : i<15 ? -.72f : .72f;
        float *start=n->rays[i].start;
        start[0]=pos[0]-fy*across+fx*forward;
        start[1]=pos[1]+fx*across+fy*forward;
        start[2]=pos[2]+(!vertical && i<12 ? .04f+.89f*(i/3) : dir[2]>0 ? 2.71f : .04f);
        BossProbe *q=&n->rays[i];
        if (i<parallel) {
            memcpy(q->dir,dir,12);
            q->distance=leg->distance;
        } else {
            /* Thin eaves and awnings can fit entirely between horizontal
             * rows. Also sweep foot to hat halfway along and at the end. */
            const float travel=(leg->distance-leg->pad)*(i<parallel+3 ? .5f : 1);
            start[0]=pos[0]+dir[0]*travel-fy*across+fx*.72f;
            start[1]=pos[1]+dir[1]*travel+fx*across+fy*.72f;
            start[2]=pos[2]+dir[2]*travel+.04f;
            q->dir[2]=1;q->distance=2.67f;
        }
        if (!encounter_point_valid(start)) return false;
    }
    n->active=true;n->deadline=now+280;
    for (unsigned i=0;i<n->count;++i) {
        BossProbe *q=&n->rays[i];
        uint32_t before,after;
        if (!read_value(system,PROJECTILE_COUNTER,&before,4)) return false;
        q->state=1;
        fire_projectile(system,motion_probe_bolt,q->start,q->dir,n->entity,0,0);
        if (!n->active || !motion_current(n) || hf_global_ProjectileSystem(owner)!=system) return false;
        if (q->state==3) break;
        q->tracked=read_value(system,PROJECTILE_COUNTER,&after,4) && after-before==1u;
        if (!q->tracked) return false;
        q->ticket=before;
    }
    return true;
}

static unsigned motion_poll(MotionNavigation *n,const HfProjectileSystem *system,ULONGLONG now)
{
    if (now>=n->deadline) return NAV_IDLE;
    uint32_t counter;
    if (!read_value(system,PROJECTILE_COUNTER,&counter,4)) return NAV_IDLE;
    bool complete=true;
    for (unsigned i=0;i<n->count;++i) {
        BossProbe *q=&n->rays[i];
        if (q->state==3) return NAV_BLOCKED;
        if (q->state==2) continue;
        float point[3],error;
        const BoltVisual shot={.ticket=q->ticket,.type=motion_probe_bolt,.entity=n->entity};
        if (q->tracked && bolt_mesh_position(system,counter,&shot,point)) {
            const float along=motion_projection(point,q->start,q->dir,&error);
            if (along>=q->distance && error<=.0225f) q->state=2;
        }
        if (q->state!=2) complete=false;
    }
    return complete ? NAV_CLEAR : NAV_PENDING;
}

/* The body must still be on the measured line. No new target, mode change,
 * large lateral displacement or old ticket can spend the unused distance. */
static bool motion_on_leg(const MotionLeg *leg,const float pos[3],const float wanted[3],float *left)
{
    if ((wanted[2]==0)!=(leg->wanted[2]==0) || wanted[2]*leg->wanted[2]<0 ||
        (!wanted[0] && !wanted[1])!=(!leg->wanted[0] && !leg->wanted[1])) return false;
    float dot=0,error;
    for (unsigned j=0;j<3;++j) dot+=wanted[j]*leg->wanted[j];
    if (dot<.962f) return false;
    const float along=motion_projection(pos,leg->start,leg->dir,&error);
    *left=leg->distance-leg->pad-along;
    return error<=.0225f && along>=-.06f && *left>0;
}

static void motion_navigate(const float position[3],float velocity[3],float dt,ULONGLONG now)
{
    MotionNavigation *n=&motion_navigation;
    const float speed_xy=hypotf(velocity[0],velocity[1]),vz=velocity[2];
    const float speed=hypotf(speed_xy,vz);
    float wanted[3];memcpy(wanted,velocity,12);
    memset(velocity,0,3*sizeof *velocity);
    if (!encounter_point_valid(position) || !isfinite(speed) || speed<.001f || !(dt>0 && dt<=.12f) ||
        !initialization_committed || !host_simulates_boss()) {clear_motion_navigation();return;}
    for (unsigned a=0;a<3;++a) wanted[a]/=speed;
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);
    if (!motion_current(n) || n->pool!=system) {
        clear_motion_navigation();
        n->entity=boss.entity;n->network=boss.network;n->epoch=combat_epoch;
        n->generation=terrain_query_generation;n->pool=system;
    }
    const bool xy=speed_xy>.001f,z=fabsf(vz)>.001f;
    if ((!xy && (n->turn || n->alternate)) || (!z && n->alternate) ||
        ((n->turn || n->alternate) &&
         hypotf(horizontal_range(position,n->detour_start),position[2]-n->detour_start[2])>=3.2f)) {
        n->turn=n->alternate=0;n->active=n->certified=false;n->retry=now;
    }
    if (!n->have_progress || hypotf(horizontal_range(position,n->progress),position[2]-n->progress[2])>=.25f) {
        memcpy(n->progress,position,12);n->progress_at=now;n->have_progress=true;
    } else if (speed>=.5f && now>=n->progress_at+1000u) {
        motion_detour(n,position,xy,vz,now);return;
    }
    n->status=NAV_PENDING;
    float left=0,remaining=0;
    if (n->certified && (now>=n->valid_until || !motion_on_leg(&n->proof,position,wanted,&left)))
        n->certified=false;
    if (n->active && !motion_on_leg(&n->scan,position,wanted,&remaining)) {
        n->active=false;
        n->retry=n->deadline-200u; /* At most one search per 80 ms during rapid target changes. */
    }
    /* Start the next sweep early. Its pending result can never extend the
     * previous proof. A hold, turn, retry or failure cannot leak old velocity. */
    const float route_speed=n->alternate==2 ? fabsf(vz) : n->turn || n->alternate==1 ? speed_xy : speed;
    if (!n->active && now>=n->retry &&
        (!n->certified || left<route_speed*.24f || now+170>=n->valid_until)) {
        if (!motion_probe_begin(system,position,wanted,speed,now)) {
            n->active=n->certified=false;n->retry=now+100;return;
        }
    }
    if (n->active) {
        const unsigned result=motion_poll(n,system,now);
        if (result==NAV_BLOCKED || result==NAV_IDLE) {
            motion_detour(n,position,xy,vz,now);return;
        }
        if (result==NAV_CLEAR) {
            n->active=false;n->proof=n->scan;n->valid_until=now+520;
            n->certified=motion_on_leg(&n->proof,position,wanted,&left);
        }
    }
    if (!n->certified) return;
    const float *ray=n->proof.dir;
    const float h=hypotf(ray[0],ray[1]);
    float limit=left/.12f;
    if (h>0) limit=fminf(limit,fminf(4,speed_xy)/h);
    if (ray[2]) limit=fminf(limit,fabsf(vz/ray[2]));
    for (unsigned a=0;a<3;++a) velocity[a]=ray[a]*limit;
    n->status=NAV_CLEAR;
}
