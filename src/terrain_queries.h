/* Harmless native collision queries, separate from meteor warning probes. */
enum { TERRAIN_QUERY_COUNT=16 };
typedef struct {
    unsigned state,generation,key;
    float start[3],ray[3],hit[3];
    ULONGLONG started;
} TerrainQuery;
static TerrainQuery terrain_queries[TERRAIN_QUERY_COUNT];
static unsigned terrain_query_generation;
static uint32_t terrain_probe_bolt,terrain_probe_damage,terrain_probe_blast;
static bool terrain_probe_ready;
static bool register_terrain_query(const HfApi *hf,HfMod *mod)
{
    const HfDamage damage={.size=sizeof damage,.base=HF_DAMAGE_WORLD_METEOR,.name="patchouli_terrain_query",.scale=0};
    terrain_probe_damage=hf->add_damage(mod,&damage);
    const HfExplosion blast={.size=sizeof blast,.base=HF_EXPLOSION_G23_STUN_DETONATION,.name="patchouli_terrain_query",
        .damage=terrain_probe_damage,.inner_radius=.001f,.outer_radius=.001f,.shockwave_radius=.001f};
    terrain_probe_blast=hf->add_explosion(mod,&blast);
    const HfProjectile bolt={.size=sizeof bolt,.base=HF_PROJECTILE_AR23_LIBERATOR,.name="patchouli_terrain_query",
        .damage=terrain_probe_damage,.impact_explosion=terrain_probe_blast};
    terrain_probe_bolt=hf->add_projectile(mod,&bolt);
    return terrain_probe_bolt && terrain_probe_damage && terrain_probe_blast;
}
static void clear_terrain_queries(void)
{++terrain_query_generation;memset(terrain_queries,0,sizeof terrain_queries);clear_motion_navigation();}
static bool prepare_terrain_query(void)
{
    if (terrain_probe_ready) return true;
    terrain_probe_ready=prepare_collision_probe(terrain_probe_bolt,terrain_probe_damage,terrain_probe_blast);
    return terrain_probe_ready;
}
static bool terrain_query_start(unsigned key,const float start[3],const float ray[3],ULONGLONG now,uint32_t source)
{
    if (!host_simulates_boss() || !fire_projectile || !encounter_point_valid(start) || !prepare_terrain_query()) return false;
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);uint8_t running=0;
    if (!read_value(system,offsetof(HfProjectileSystem,running),&running,1) || running!=1) return false;
    for (unsigned i=0;i<TERRAIN_QUERY_COUNT;++i) {
        TerrainQuery *query=&terrain_queries[i];
        if (query->state && now-query->started>600) query->state=0;
        if (query->state) continue;
        *query=(TerrainQuery){.state=1,.generation=terrain_query_generation,.key=key,.started=now};
        memcpy(query->start,start,12);memcpy(query->ray,ray,12);
        fire_projectile(system,terrain_probe_bolt,start,ray,source,0,0);return true;
    }
    return false;
}
static bool terrain_query_result(unsigned key,ULONGLONG now,float hit[3],bool *pending)
{
    *pending=false;
    for (unsigned i=0;i<TERRAIN_QUERY_COUNT;++i) {
        TerrainQuery *query=&terrain_queries[i];
        if (!query->state || query->key!=key || query->generation!=terrain_query_generation) continue;
        if (now-query->started>600) {query->state=0;continue;}
        if (query->state==2) {memcpy(hit,query->hit,12);query->state=0;return true;}
        *pending=true;return false;
    }
    return false;
}
static void terrain_query_contact(const float *point)
{
    float hit[3];if (!read_value(point,0,hit,12) || !encounter_point_valid(hit)) return;
    const ULONGLONG now=GetTickCount64();
    for (unsigned i=0;i<TERRAIN_QUERY_COUNT;++i) {
        TerrainQuery *query=&terrain_queries[i];
        if (query->state!=1 || query->generation!=terrain_query_generation || now-query->started>600) continue;
        float along=0,error=0;
        for (unsigned a=0;a<3;++a) along+=(hit[a]-query->start[a])*query->ray[a];
        if (along<-.1f || along>375) continue;
        for (unsigned a=0;a<3;++a) {const float d=hit[a]-query->start[a]-along*query->ray[a];error+=d*d;}
        if (error>.04f) continue;
        memcpy(query->hit,hit,12);query->state=2;
    }
}
