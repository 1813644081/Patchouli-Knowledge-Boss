/* Pose-only units shared by the two deaths. No combat state is read by
 * the frozen pose sampler. In particular Patchouli has already ended her
 * encounter (and cleared her familiar and cast flags) at render time. */
enum { CHARACTER_HOLD_MS=140, CHARACTER_EXIT_MS=760 };
typedef struct {
    uint32_t unit,epoch,generation,frame,cast,hit;
    void *world,*object;
    float heading,glide,root[3];
    ULONGLONG start;
    bool companion_defeated,hand_style;
} CharacterExit;

static bool character_echo_owned(const CharacterExit *e,HfRef resource)
{
    void *world=NULL;
    return e->unit && e->object && e->world && resource && unit_from_handle && unit_resource_name &&
        visual_world_active(e->world) && unit_from_handle(e->unit)==e->object &&
        read_value(e->object,0x18,&world,sizeof world) && e->world==world && unit_resource_name(e->unit)==resource;
}

static bool character_draw_echo(const CharacterExit *e,HfRef resource,volatile LONG *published,
                                bool companion,ULONGLONG now)
{
    if (now<e->start || now-e->start>=CHARACTER_EXIT_MS || !character_echo_owned(e,resource) ||
        !set_local_position || !set_local_rotation || !set_local_scale ||
        !node_count || node_count(e->unit)!=100u || !original_update_unit) return false;
    const float fraction=clampf(((float)(now-e->start)-CHARACTER_HOLD_MS)/(CHARACTER_EXIT_MS-CHARACTER_HOLD_MS),0,1);
    const float t=fraction*fraction*(3-2*fraction);
    const float k=1.0f-.985f*t;
    _Alignas(16) const float hidden[4]={.0001f,.0001f,.0001f,0},scale[4]={k,k,k,0};
    /* Scale the entire detached model about its torso. The embedded seal
     * must not follow the shrinking model or appear at any intermediate size. */
    _Alignas(16) const float root[4]={e->root[0],e->root[1],e->root[2]+1.6f*(1-k),0};
    _Alignas(16) const float rotation[4]={0,0,sinf(e->heading*.5f),cosf(e->heading*.5f)};
    const uint32_t unit=e->unit;
    set_local_scale(unit,REAR_CIRCLE_NODE_INDEX,hidden);
    set_local_rotation(unit,0,rotation);set_local_position(unit,0,root);
    if (companion) koakuma_pose_frame(unit,e->frame,e->cast,e->glide);
    else patchouli_pose_frame(unit,e->frame,e->cast,e->hit,e->glide,e->companion_defeated,e->hand_style);
    set_local_scale(unit,0,scale);
    if ((uint32_t)InterlockedCompareExchange(published,0,0)!=unit || !character_echo_owned(e,resource)) return false;
    original_update_unit(e->world,e->object);
    return true;
}
