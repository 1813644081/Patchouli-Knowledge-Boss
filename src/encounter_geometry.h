#ifndef PATCHOULI_ENCOUNTER_GEOMETRY_H
#define PATCHOULI_ENCOUNTER_GEOMETRY_H
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline bool encounter_point_valid(const float p[3])
{
    for (unsigned a=0;a<3;++a)
        if (!isfinite(p[a]) || fabsf(p[a])>=100000.0f) return false;
    return true;
}

/* Bounds include the full warning discs, including dispersed/sloped impacts. */
static inline bool encounter_overhead_bounds(const float (*points)[3],size_t count,
                                             float margin,float center[3],float *radius)
{
    if (!count || count>160 || !isfinite(margin) || margin<0) return false;
    float lo[3],hi[3];
    for (unsigned a=0;a<3;++a) lo[a]=hi[a]=points[0][a];
    for (size_t i=0;i<count;++i) {
        if (!encounter_point_valid(points[i])) return false;
        for (unsigned a=0;a<3;++a) {lo[a]=fminf(lo[a],points[i][a]);hi[a]=fmaxf(hi[a],points[i][a]);}
    }
    center[0]=(lo[0]+hi[0])*.5f;center[1]=(lo[1]+hi[1])*.5f;center[2]=hi[2]+45.0f;
    *radius=margin;
    for (size_t i=0;i<count;++i)
        *radius=fmaxf(*radius,hypotf(points[i][0]-center[0],points[i][1]-center[1])+margin);
    return true;
}

/* Wrap-safe ordering; valid for bounded per-encounter event windows. */
static inline bool encounter_sequence_after(uint32_t value,uint32_t previous)
{return (int32_t)(value-previous)>0;}
/* Integer scale reserves the entire requested radius; the fractional part is
 * decoded as true pixel alpha by the private transparent overhead shader. */
static inline float encounter_overhead_scale(float radius,float alpha)
{
    if (!isfinite(radius) || radius<=0 || radius>10000 || !isfinite(alpha)) return 0;
    return ceilf(radius/.9475f)+.02f+.96f*fminf(1,fmaxf(0,alpha));
}
#endif
