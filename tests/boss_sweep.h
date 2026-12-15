/* Native pool double. In delayed mode the game's MoveObject does NOT
 * resolve walls: only the production controller can stop the actor. */
static uint8_t path_pool[PROJECTILE_TYPE+PROJECTILE_SLOTS*4];
static void *path_pool_ptr=path_pool;
static bool delayed_path,refuse_path,drop_path;
static uint32_t path_count;
typedef struct {float from[3],dir[3];ULONGLONG time;bool live;} PathShot;
static PathShot path_shots[PROJECTILE_SLOTS];
typedef struct {float lo[3],hi[3];} WallBox;
static WallBox box[4];
static unsigned boxes;

static void path_fire(void *system,uint32_t type,const float *pos,const float *dir,uint32_t entity,uint32_t a,uint64_t b)
{
    CHECK(system==path_pool && type==motion_probe_bolt && entity==42 && !a && !b);
    if (refuse_path) return;
    const uint32_t slot=path_count&(PROJECTILE_SLOTS-1u);
    PathShot *q=path_shots+slot;
    *q=(PathShot){.time=fixture_time,.live=delayed_path};
    memcpy(q->from,pos,12);memcpy(q->dir,dir,12);
    memcpy(path_pool+PROJECTILE_FLAGS+slot*2,&(uint16_t){PROJECTILE_IN_FLIGHT},2);
    memcpy(path_pool+PROJECTILE_TYPE+slot*4,&type,4);
    memcpy(path_pool+PROJECTILE_SOURCE+slot*PROJECTILE_SOURCE_STRIDE,&entity,4);
    float out[3];
    for (unsigned j=0;j<3;++j) out[j]=pos[j]+(delayed_path?0:8)*dir[j];
    memcpy(path_pool+PROJECTILE_FLIGHT+slot*PROJECTILE_FLIGHT_STRIDE,out,12);
    ++path_count;memcpy(path_pool+PROJECTILE_COUNTER,&path_count,4);
}
static void path_reset(void)
{
    path_count=boxes=0;delayed_path=refuse_path=drop_path=false;
    memset(path_pool,0,sizeof path_pool);memset(path_shots,0,sizeof path_shots);
    path_pool[offsetof(HfProjectileSystem,running)]=1;
    motion_probe_ready=bolt_pool_verified=true;motion_probe_bolt=707;motion_probe_blast=717;
    fire_projectile=path_fire;
}
static float path_hit(const WallBox *w,const PathShot *shot,float max)
{
    float near_hit=0,far_hit=max;
    for (unsigned j=0;j<3;++j) {
        const float v=shot->dir[j],start=shot->from[j];
        if (fabsf(v)<.000001f) {
            if (start<w->lo[j] || start>w->hi[j]) return max+1;
            continue;
        }
        const float a=(w->lo[j]-start)/v,b=(w->hi[j]-start)/v;
        near_hit=fmaxf(near_hit,fminf(a,b));far_hit=fminf(far_hit,fmaxf(a,b));
        if (near_hit>far_hit) return max+1;
    }
    return near_hit;
}
static void path_advance(void)
{
    for (unsigned i=0;i<PROJECTILE_SLOTS;++i) {
        PathShot *q=path_shots+i;
        if (!q->live) continue;
        float moved=(fixture_time-q->time)*.001f*motion_query_speed;
        float first=moved+1;
        for (unsigned j=0;j<boxes;++j) first=fminf(first,path_hit(box+j,q,moved));
        float point[3];
        for (unsigned j=0;j<3;++j) point[j]=q->from[j]+fminf(moved,first)*q->dir[j];
        memcpy(path_pool+PROJECTILE_FLIGHT+i*PROJECTILE_FLIGHT_STRIDE,point,12);
        if (first<=moved || moved>=.25f*motion_query_speed || drop_path) {
            memset(path_pool+PROJECTILE_FLAGS+i*2,0,2);q->live=false;
            if (first<=moved && !drop_path) CHECK(consume_collision_query(motion_probe_blast,point));
        }
    }
}
