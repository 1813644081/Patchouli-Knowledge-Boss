/* Shared trajectory and timing rules for native projectiles and their warnings. */
enum { FINALE_WARNING_MS=1500,FINALE_BOMB_INTERVAL_MS=700,MOON_FALL_MAX_MS=2200,
       ATTACK_MAX_LATE_MS=250 };
static float moon_impact_radius(unsigned index,unsigned count,unsigned wave,bool scattered,unsigned sequence)
{
    if (!count || index>=count) return 0;
    const unsigned cluster=count*3u/4u;
    const uint32_t seed=index+wave*37u+sequence*151u;
    return !index ? 0 : index<cluster ? .12f+2.45f*sqrtf((float)index/cluster) :
        (scattered ? 4.7f : 3.2f)+1.4f*spread_sample(seed);
}
static float moon_warning_radius(unsigned count,unsigned wave,bool scattered,unsigned sequence)
{
    float radius=0;
    for (unsigned i=0;i<count;++i) radius=fmaxf(radius,fabsf(moon_impact_radius(i,count,wave,scattered,sequence)));
    return radius+1.85f+.20f; /* the actual native outer blast radius + visual margin */
}
static bool attack_window_valid(ULONGLONG now,ULONGLONG due)
{return now>=due && now-due<=ATTACK_MAX_LATE_MS;}
static bool finale_can_schedule(ULONGLONG age)
{return age+FINALE_WARNING_MS+MOON_FALL_MAX_MS+ATTACK_MAX_LATE_MS<LAST_BARRAGE_MS;}
static unsigned finale_original_layer_count(unsigned layer,unsigned ring)
{
    unsigned count=0;for (unsigned ray=0;ray<38;++ray) count+=(ray+layer*2+ring)%10u>=2u;
    return count;
}
static bool finale_ray_enabled(unsigned layer,unsigned ring,unsigned ray)
{
    if (layer>=4 || ray>=38) return false;
    const unsigned gap=(10u-ring%10u)%10u;
    const int delta=(int)finale_original_layer_count(layer,ring)-(int)finale_original_layer_count(0,ring);
    const bool enabled=(ray+ring)%10u>=2u;
    /* Keep one common two-ray corridor in every layer. Compensate at the far
     * end so each layer retains exactly its original native projectile count. */
    if (delta>0 && !enabled && ray!=gap && ray!=gap+1u) {
        unsigned rank=0;
        for (unsigned r=ray+1;r<38;++r) if ((r+ring)%10u<2u && r!=gap && r!=gap+1u) ++rank;
        return rank<(unsigned)delta;
    }
    if (delta<0 && enabled) {
        unsigned rank=0;for (unsigned r=ray+1;r<38;++r) rank+=(r+ring)%10u>=2u;
        if (rank<(unsigned)-delta) return false;
    }
    return enabled;
}
