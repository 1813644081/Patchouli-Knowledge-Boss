/* Use the live C pose callbacks for both the normal and detached models. */
#define main movement_suite_main
#include "boss_ai_regression.c"
#undef main

static struct {
    float data[100][8]; /* xyz, xyzw, position-present */
    uint8_t writes[100];
    uint32_t handle,rotations,nodes;
} sample5;

static uint32_t count5(uint32_t u){CHECK(u==90);return sample5.nodes;}
static void record5(uint32_t u,int32_t n,const float *v) {
    CHECK(u==sample5.handle && n>0 && n<100 && n!=96);
    for (int i=0;i<3;i++) CHECK(isfinite(v[i]));
    CHECK(!sample5.writes[n]++);
    memcpy(sample5.data[n],v,3*sizeof(float));sample5.data[n][7]=1;
}
static void rotate5(uint32_t u,int32_t n,const float *q) {
    CHECK(u==sample5.handle && n>=0 && n<100 && n!=96);
    float d=0;
    for (int i=0;i<4;i++) {CHECK(isfinite(q[i]));d+=q[i]*q[i];}
    CHECK_CLOSE(d,1.f);
    ++sample5.rotations;
    if (n) memcpy(sample5.data[n]+3,q,4*sizeof(float));
}
static void fresh5(uint32_t u) {
    memset(&sample5,0,sizeof sample5);
    sample5.handle=u;sample5.nodes=100;
}
static void verify5(void) {
    static const int pivots[10]={32,33,34,35,42,43,44,45,55,72};
    CHECK(sample5.rotations==POSE_JOINT_COUNT+HAND_NODES+(sample5.handle==90));
    for (int i=0;i<10;i++) {
        int n=pivots[i];
        CHECK(n==patchouli_limb_nodes[i] && sample5.writes[n]==1);
        CHECK(!memcmp(sample5.data[n],patchouli_limb_local[i],12));
    }
    for (int i=0;i<HAND_NODES;i++) CHECK(sample5.writes[hand_nodes[i]]==1);
    int c=0;
    for (int i=0;i<100;i++) c+=sample5.writes[i];
    CHECK(c==HAND_NODES+3+10 && !sample5.writes[96]);
}
static void compare5(uint32_t now,uint32_t stamp,uint32_t hit,int slide,bool after,bool style,FILE *f) {
    fixture_time=now;visual_cast=(LONG)stamp;visual_hit=(LONG)hit;visual_hand_style=style;
    visual_moving=slide;familiar_defeated=after;
    fresh5(90); apply_boss_pose(objects[0]); verify5();
    float normal[100][8];memcpy(normal,sample5.data,sizeof normal);
    fresh5(100);patchouli_pose_frame(100,now,stamp,hit,(float)slide*.001f,after,style);verify5();
    CHECK(!memcmp(normal,sample5.data,sizeof normal));
    if (f) CHECK(fwrite(normal,1,sizeof normal,f)==sizeof normal);
}
int main(void) {
    reset();load_local_animation();node_count=count5;
    visual_unit=90;visual_heading=0;familiar_unit=0;
    memcpy(objects[0]+8,&(uint32_t){90},4);
    memcpy(objects[1]+8,&(uint32_t){91},4);
    set_local_rotation=rotate5;set_local_position=record5;
    fresh5(90);sample5.nodes=99;apply_boss_pose(objects[0]);CHECK(!sample5.rotations && !sample5.writes[32]);
    fresh5(90);apply_boss_pose(objects[1]);CHECK(!sample5.rotations && !sample5.writes[32]);
    const uint32_t base=2333u*40;
    for (unsigned i=0;i<2333;i++) compare5(base+i,0,0,0,false,false,NULL);
    for (uint32_t action=0;action<LOCAL_CLIPS;action++) for(unsigned j=0;j<96;j++)
        compare5(base+37*j,base|action,j%5==2 ? base+37*j-58 : 0,(int)(j*10),j%2,(j/2)%2,NULL);
    const uint32_t actions[][4]={{1250,1670,1,0},{2000,2420,2,0},{4000,7525,3,0},{8400,8820,2,1},
                                    {9180,9600,1,1},{10000,12225,4,0},{13000,15445,5,0}};
    FILE *f=fopen("build/player/model5-frames.bin","wb");CHECK(f!=NULL);
    for (uint32_t i=0;i<480;i++) {
        uint32_t ms=(i*1000+15)/30,stamp=0;bool style=false;
        for (unsigned j=0;j<sizeof actions/sizeof *actions;j++) {
            const uint32_t *a=actions[j];
            if (a[0]<=ms && ms<a[1]) {stamp=((base+a[0])&~7u)|a[2];style=a[3]!=0;}
        }
        float x=clampf(fminf(((float)ms-2480.f)/250.f,(3990.f-(float)ms)/300.f),0.f,1.f);
        int slide=(int)roundf(1000*x*x*(3-2*x));
        compare5(base+ms,stamp,ms>=7800 ? base+7800 : 0,slide,false,style,f);
    }
    CHECK(!fclose(f));
    puts("PASS limb pose: 2333 hover samples, 672 blends, 480 recorded frames, live/exit equal, short rigs and other units ignored.");
    return 0;
}
