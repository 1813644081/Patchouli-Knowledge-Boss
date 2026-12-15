/* r79 Last Spell only. Ground is the selected player's foot Z. Keep the
 * caster's original horizontal position. A fresh, measured landing starts
 * the clock; missed frames never accrue a debt of volleys. */
enum {
    FINALE_RING_FIRST_MS=370, FINALE_RING_INTERVAL_MS=425,
    FINALE_BOMB_FIRST_MS=540, FINALE_BOMB_INTERVAL_MS=1050,
    FINALE_WARNING_MS=1500, FINALE_STOP_BEFORE_END_MS=880,
    FINALE_MAX_LATE_MS=250, FINALE_POSE_MAX_AGE_MS=180,
    FINALE_LAYERS=4, FINALE_RAYS=38
};
_Static_assert(LAST_BARRAGE_MS==30000,"r79 barrage duration");
_Static_assert(FINALE_BOMB_LIMIT>=MAX_BOSS_PLAYERS*((FINALE_WARNING_MS+FINALE_BOMB_INTERVAL_MS-1)/FINALE_BOMB_INTERVAL_MS),
               "all simultaneous r79 warning points must fit");
static const float finale_layer_z[FINALE_LAYERS]={.36f,1.20f,2.29f,3.80f};
static const float finale_root_z=.35f,finale_circle_z=.72f,finale_warning_z=.58f,finale_warning_scale=3.0f;
static bool finale_ray_enabled(unsigned layer,unsigned ring,unsigned ray)
{
    return layer<FINALE_LAYERS && ray<FINALE_RAYS && (ray+layer*2u+ring)%10u>=2u;
}
static bool finale_can_schedule(ULONGLONG age)
{
    /* The last mark may expire with the barrage. Never fire it after 30 s. */
    return age<LAST_BARRAGE_MS-FINALE_STOP_BEFORE_END_MS;
}
static bool finale_on_time(ULONGLONG now,ULONGLONG due)
{
    return due && now>=due && now-due<=FINALE_MAX_LATE_MS;
}
static ULONGLONG finale_descent_ms(float from,float to)
{
    return (ULONGLONG)clampf(fabsf(from-to)*150.f,300.f,3200.f);
}
