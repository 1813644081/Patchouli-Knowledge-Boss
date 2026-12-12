static uint8_t pool33[PROJECTILE_TYPE+PROJECTILE_SLOTS*4];
static void *pool33ptr=pool33;
static int ray_behavior;
static void sweep33(void *pool,uint32_t type,const float *start,const float *dir,uint32_t actor,uint32_t z,uint64_t z2)
{
    if (type!=flight_bolt) return;
    uint8_t *p=pool;uint32_t total;
    memcpy(&total,p+PROJECTILE_COUNTER,4);
    const unsigned slot=total&(PROJECTILE_SLOTS-1);
    float point[3];
    for (unsigned a=0;a<3;++a) point[a]=start[a]+dir[a]*(ray_behavior==1 ? .7f : 85.0f);
    memcpy(p+PROJECTILE_FLAGS+2*slot,&(uint16_t){PROJECTILE_IN_FLIGHT},2);
    memcpy(p+PROJECTILE_TYPE+slot*4,&type,4);
    memcpy(p+PROJECTILE_SOURCE+PROJECTILE_SOURCE_STRIDE*slot,&actor,4);
    memcpy(p+PROJECTILE_FLIGHT+slot*PROJECTILE_FLIGHT_STRIDE,point,12);
    if (ray_behavior!=2) {++total;memcpy(p+PROJECTILE_COUNTER,&total,4);}
    if (ray_behavior==1) CHECK(consume_collision_query(flight_blast,point));
}
static void pool_prepare33(void)
{
    memset(pool33,0,sizeof pool33);
    pool33[offsetof(HfProjectileSystem,running)]=1;
    fire_projectile=sweep33;flight_bolt=8901;flight_blast=8902;
    ray_behavior=0;bolt_pool_verified=true;reset_flight();
}
