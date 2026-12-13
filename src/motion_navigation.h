/* Rays advise direction; they never authorize a horizontal teleport. Unknown
 * probes stay UNKNOWN while native velocity/collision keeps the Boss moving. */
enum { MOTION_RAYS=6 };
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
static bool prepare_motion_query(void)
{
    if (motion_probe_ready) return true;
    motion_probe_ready=prepare_collision_probe(motion_probe_bolt,motion_probe_damage,motion_probe_blast);
    return motion_probe_ready;
}
static struct {
    const HfProjectileSystem *pool; /* identity only; never dereference this saved pointer */
    uint32_t entity,network,epoch,generation;
    bool active,certified;
    unsigned turn,status;
    float start[3],base[2],ray[3],detour_start[3];
#if PATCHOULI_PLAYER
    ULONGLONG deadline,valid_until,retry;
#else
    ULONGLONG deadline,valid_until,retry,log_after;
#endif
    MotionRay rays[MOTION_RAYS];
    bool have_progress;
    float progress[3];
    ULONGLONG progress_at;
} motion_navigation;
static void clear_motion_navigation(void) {memset(&motion_navigation,0,sizeof motion_navigation);}

static void motion_navigation_velocity(const float wanted[2],float speed,float velocity[3])
{
    const unsigned turn=motion_navigation.turn;
    const float side=boss.move_sequence%2 ? -1.0f : 1.0f;
    const float angle=turn ? side*(turn<=4 ? (float)turn : -(float)(turn-4))*.7853981634f : 0;
    const float c=cosf(angle),s=sinf(angle),limited=fminf(speed,4);
    velocity[0]=(wanted[0]*c-wanted[1]*s)*limited;
    velocity[1]=(wanted[0]*s+wanted[1]*c)*limited;
}

static void motion_probe_contact(const float *point)
{
    if (!motion_navigation.active || motion_navigation.entity!=boss.entity ||
        motion_navigation.network!=boss.network || motion_navigation.epoch!=combat_epoch ||
        motion_navigation.generation!=terrain_query_generation) return;
    float hit[3];if (!read_value(point,0,hit,sizeof hit) || !encounter_point_valid(hit)) return;
    for (unsigned i=0;i<MOTION_RAYS;++i) {
        MotionRay *q=&motion_navigation.rays[i];if (!q->state) continue;
        float along=0,error=0;
        for (unsigned a=0;a<3;++a) along+=(hit[a]-q->start[a])*motion_navigation.ray[a];
        if (along<-.1f || along>5.0f) continue;
        for (unsigned a=0;a<3;++a) {const float d=hit[a]-q->start[a]-along*motion_navigation.ray[a];error+=d*d;}
        if (error<=.04f) q->state=3;
    }
}

static bool motion_probe_begin(HfProjectileSystem *system,const float position[3],const float wanted[2],ULONGLONG now)
{
    uint8_t running=0;
    if (!bolt_pool_verified || !fire_projectile || !prepare_motion_query() ||
        !read_value(system,offsetof(HfProjectileSystem,running),&running,1) || running!=1) return false;
    memset(motion_navigation.rays,0,sizeof motion_navigation.rays);
    memcpy(motion_navigation.start,position,12);memcpy(motion_navigation.base,wanted,8);
    const unsigned turn=motion_navigation.turn;
    const float side=boss.move_sequence%2 ? -1.0f : 1.0f;
    const float angle=turn ? side*(turn<=4 ? (float)turn : -(float)(turn-4))*.7853981634f : 0;
    const float c=cosf(angle),s=sinf(angle);
    motion_navigation.ray[0]=wanted[0]*c-wanted[1]*s;
    motion_navigation.ray[1]=wanted[0]*s+wanted[1]*c;motion_navigation.ray[2]=0;
    motion_navigation.active=true;motion_navigation.certified=false;motion_navigation.deadline=now+650;
    motion_navigation.pool=system;
    motion_navigation.generation=terrain_query_generation;
    const uint32_t entity=boss.entity,network=boss.network,epoch=combat_epoch,generation=terrain_query_generation;
    for (unsigned i=0;i<MOTION_RAYS;++i) {
        MotionRay *q=&motion_navigation.rays[i];const float lateral=((int)(i%3)-1)*.8f;
        q->state=1;
        q->start[0]=position[0]-motion_navigation.ray[1]*lateral;
        q->start[1]=position[1]+motion_navigation.ray[0]*lateral;
        q->start[2]=position[2]+(i<3 ? .55f : 1.65f);
        if (!encounter_point_valid(q->start)) {clear_motion_navigation();return false;}
        uint32_t before=0,after=0;
        const bool known=read_value(system,PROJECTILE_COUNTER,&before,4);
        fire_projectile(system,motion_probe_bolt,q->start,motion_navigation.ray,boss.entity,0,0);
        if (!initialization_committed || entity!=boss.entity || network!=boss.network || epoch!=combat_epoch ||
            generation!=terrain_query_generation || !motion_navigation.active || !host_simulates_boss() ||
            hf_global_ProjectileSystem(owner)!=system) {clear_motion_navigation();return false;}
        q->tracked=known && read_value(system,PROJECTILE_COUNTER,&after,4) && after-before==1u;
        q->ticket=before;
    }
    return true;
}

static void motion_navigate(const float position[3],float velocity[3],float dt,ULONGLONG now)
{
    const float speed=hypotf(velocity[0],velocity[1]);
    if (!encounter_point_valid(position) || !isfinite(speed) || speed<.05f || !(dt>0 && dt<=.12f)) {
        velocity[0]=velocity[1]=0;return;
    }
    const float wanted[2]={velocity[0]/speed,velocity[1]/speed};
    if (!initialization_committed || !host_simulates_boss()) {clear_motion_navigation();velocity[0]=velocity[1]=0;return;}
    if (motion_navigation.entity!=boss.entity || motion_navigation.network!=boss.network || motion_navigation.epoch!=combat_epoch ||
        motion_navigation.generation!=terrain_query_generation) {
        clear_motion_navigation();motion_navigation.entity=boss.entity;motion_navigation.network=boss.network;
        motion_navigation.epoch=combat_epoch;motion_navigation.generation=terrain_query_generation;
    }
    if (!motion_navigation.have_progress || horizontal_range(position,motion_navigation.progress)>=.25f) {
        memcpy(motion_navigation.progress,position,12);motion_navigation.progress_at=now;motion_navigation.have_progress=true;
    } else if (speed>=.5f && now-motion_navigation.progress_at>=1000u) {
        /* Lack of actual progress requests a new route. It is not represented
         * as a native collision result or as permission to cross an obstacle. */
        motion_navigation.turn=(motion_navigation.turn+1u)%8u;
        memcpy(motion_navigation.detour_start,position,12);
        motion_navigation.active=motion_navigation.certified=false;
        motion_navigation.progress_at=now;boss.blocked_until=now+900u;
    }
    motion_navigation.status=NAV_PENDING;
    motion_navigation_velocity(wanted,speed,velocity);
    const float moved=hypotf(position[0]-motion_navigation.start[0],position[1]-motion_navigation.start[1]);
    const float lateral=fabsf((position[0]-motion_navigation.start[0])*motion_navigation.ray[1]-
        (position[1]-motion_navigation.start[1])*motion_navigation.ray[0]);
    if (motion_navigation.active && (wanted[0]*motion_navigation.base[0]+wanted[1]*motion_navigation.base[1]<.94f ||
        fabsf(position[2]-motion_navigation.start[2])>.35f || lateral>.2f || moved>=1.5f ||
        (motion_navigation.certified && now>=motion_navigation.valid_until))) {
        motion_navigation.active=motion_navigation.certified=false;
    }
    if (motion_navigation.turn && hypotf(position[0]-motion_navigation.detour_start[0],position[1]-motion_navigation.detour_start[1])>=4) {
        motion_navigation.turn=0;motion_navigation.active=motion_navigation.certified=false;
    }
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);
    if (motion_navigation.active && motion_navigation.pool!=system) {
        motion_navigation.active=motion_navigation.certified=false;motion_navigation.turn=0;motion_navigation.retry=now;
    }
    if (!motion_navigation.active) {
        if (now<motion_navigation.retry) return;
        motion_navigation.retry=now+500;
        const uint32_t entity=boss.entity,network=boss.network,epoch=combat_epoch,generation=terrain_query_generation;
        if (!motion_probe_begin(system,position,wanted,now)) {
            if (!initialization_committed || !host_simulates_boss() || entity!=boss.entity || network!=boss.network ||
                epoch!=combat_epoch || generation!=terrain_query_generation) velocity[0]=velocity[1]=0;
            return;
        }
    }
    uint32_t counter=0;const bool have_counter=read_value(system,PROJECTILE_COUNTER,&counter,4);
    bool clear=true,blocked=false;
    for (unsigned i=0;i<MOTION_RAYS;++i) {
        MotionRay *q=&motion_navigation.rays[i];
        if (q->state==3) {blocked=true;clear=false;continue;}
        if (q->state!=2 && q->tracked && have_counter) {
            const BoltVisual shot={.ticket=q->ticket,.type=motion_probe_bolt,.entity=boss.entity};
            float point[3];
            if (bolt_mesh_position(system,counter,&shot,point)) {
                float along=0,error=0;
                for (unsigned a=0;a<3;++a) along+=(point[a]-q->start[a])*motion_navigation.ray[a];
                for (unsigned a=0;a<3;++a) {const float d=point[a]-q->start[a]-along*motion_navigation.ray[a];error+=d*d;}
                if (along>=5 && error<=.09f) q->state=2;
            }
        }
        if (q->state!=2) clear=false;
    }
    if (blocked || now>=motion_navigation.deadline) {
        if (blocked) {
            if (!motion_navigation.turn) memcpy(motion_navigation.detour_start,position,12);
            motion_navigation.turn=(motion_navigation.turn+1u)%8u;
            boss.motion_state=MOVE_SIDESTEP;
            motion_navigation.status=NAV_BLOCKED;
            velocity[0]=velocity[1]=0;
        }
        motion_navigation.active=motion_navigation.certified=false;motion_navigation.retry=now+100;
#if !PATCHOULI_PLAYER
        if (now>=motion_navigation.log_after) {
            PW_LOG(api, owner,"[NAV] %s; native motion/reprobe entity=%08x turn=%u",blocked ? "native near contact: repath" : "unverified query: collision remains native",boss.entity,motion_navigation.turn);
            motion_navigation.log_after=now+2000;
        }
#endif
        return;
    }
    if (!clear) return;
    if (!motion_navigation.certified) {motion_navigation.certified=true;motion_navigation.valid_until=now+400;}
    motion_navigation.status=NAV_CLEAR;
    const float allowed=fminf(speed,4);
    velocity[0]=motion_navigation.ray[0]*allowed;velocity[1]=motion_navigation.ray[1]*allowed;
}
