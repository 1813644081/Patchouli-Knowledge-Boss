#ifndef PATCHOULI_ENCOUNTER_MOTION_H
#define PATCHOULI_ENCOUNTER_MOTION_H
#include "encounter_geometry.h"
typedef enum { MOVE_RETURN,MOVE_APPROACH,MOVE_SIDESTEP,MOVE_ORBIT,MOVE_CAST_LOCK,MOVE_RECOVER } EncounterMove;
/* All inputs/outputs are world coordinates. Rotation and pose never change the
 * goal's coordinate space. Keep attack windows stationary and travel bounded. */
static inline bool encounter_motion_goal(const float position[3],const float target[3],const float home[3],
    bool engaged,bool locked,bool recovering,bool blocked,int side,float goal[3],EncounterMove *state)
{
    if (!encounter_point_valid(position) || !encounter_point_valid(home) ||
        (engaged && !encounter_point_valid(target))) return false;
    for (unsigned a=0;a<3;++a) goal[a]=position[a];
    if (locked || recovering) {*state=locked ? MOVE_CAST_LOCK : MOVE_RECOVER;return true;}
    if (!engaged) {
        for (unsigned a=0;a<3;++a) goal[a]=home[a];
        *state=MOVE_RETURN;return true;
    }
    const float dx=position[0]-target[0],dy=position[1]-target[1],distance=hypotf(dx,dy);
    const float bearing=distance>.01f ? atan2f(dy,dx) : 0;
    const float direction=side<0 ? -1.0f : 1.0f;
    *state=blocked || distance<18 ? MOVE_SIDESTEP : distance>28 ? MOVE_APPROACH : MOVE_ORBIT;
    const float turn=*state==MOVE_APPROACH ? 0 : direction*(blocked ? .85f : .35f);
    goal[0]=target[0]+24.0f*cosf(bearing+turn);
    goal[1]=target[1]+24.0f*sinf(bearing+turn);
    return encounter_point_valid(goal);
}
static inline void encounter_horizontal_step(float position[3],const float velocity[3],float dt,float limit)
{
    if (!isfinite(dt) || dt<=0 || !isfinite(limit) || limit<=0) return;
    dt=fminf(dt,.1f);
    const float length=hypotf(velocity[0],velocity[1]);
    if (!isfinite(length)) return;
    const float scale=length>limit ? limit/length : 1;
    for (unsigned a=0;a<2;++a) position[a]+=velocity[a]*scale*dt;
}
#endif
