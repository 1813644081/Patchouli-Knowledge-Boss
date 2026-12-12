/* Unchanged native moon trajectory, shared by ordinary and finale shots. */
static float moon_impact_radius(unsigned index,unsigned count,unsigned wave,bool scattered,unsigned sequence)
{
    if (!count || index>=count) return 0;
    const unsigned cluster=count*3u/4u;
    const uint32_t seed=index+wave*37u+sequence*151u;
    return !index ? 0 : index<cluster ? .12f+2.45f*sqrtf((float)index/cluster) :
        (scattered ? 4.7f : 3.2f)+1.4f*spread_sample(seed);
}
