/* Standalone subset of the mission property layout. Sparse indices exercise
 * late discovery. No archive extracts or private runtime capture are needed. */
typedef struct {
    uint32_t key,kind,count;
    float value[3];
    const char *text;
} SceneProperty;
static void make_test_profile(unsigned slot,const char *mapping,const SceneProperty *fields,unsigned count)
{
    const unsigned total=count+1;
    uint8_t *b=original[slot];
    unsigned end=16u+20u*total;
    put32(b+4,total);
    for(unsigned i=0;i<total;++i) {
        const SceneProperty p=i ? fields[i-1] : (SceneProperty){.key=0x8e63db56u,.kind=3,.text=mapping};
        put32(b+16+4*i,p.key);
        uint8_t *v=b+16+4*total+16*i;
        put32(v,p.kind);
        if(p.kind==1) {v[8]=p.value[0]!=0;continue;}
        if(p.kind==2) {memcpy(v+8,p.value,4);continue;}
        assert(p.kind==3 || (p.kind==4 && p.count>0 && p.count<=3));
        const unsigned bytes=p.kind==3 ? (unsigned)strlen(p.text)+1 : p.count*4;
        assert(end+bytes<=SCENE_BYTES);
        put32(v+8,end|(bytes<<16));
        if(p.kind==3)memcpy(b+end,p.text,bytes);else memcpy(b+end,p.value,bytes);
        end+=(bytes+3u)&~3u;
    }
    put32(b,end);put32(b+8,16+20*total);put32(b+12,end);
}
static void compact_scene(void)
{
    const SceneProperty light[]={
        {0x6e06bf4du,4,3,{.0161370076f,.0142601524f,.0067355395f}},
        {0x41420681u,4,3,{.0161370076f,.0142601524f,.0067355395f}},
        {0xed74c69cu,4,3,{1,.9f,.6f}}
    };
    const SceneProperty dynamic[]={
        {0xfc2fcd83u,2,1,{.7f}},{0x77715be0u,2,1,{1}},{0x6bf1f834u,2,1,{.1f}},
        {0xe4a08cfcu,4,2,{.0639909431f,.018702304f}},{0xc9a9673eu,4,3,{1,1,1}}
    };
    const SceneProperty cloud[]={{0x820acc70u,4,3,{.313726f,1,.85098f}}};
    const SceneProperty air[]={
        {0x214b0356u,1,1,{1}},{0x42951e83u,4,3,{13,13,11}},
        {0x2dde1926u,4,3,{.86f,5.55f,5.8f}},{0x8c8790ecu,2,1,{.95f}},
        {0x74d0d89au,4,3,{1.74f,3.8f,3.8f}},{0x6d8e4cc2u,2,1,{3}}
    };
    const SceneProperty box[]={
        {0x05f6691cu,1,1,{1}},{0xd960df09u,2,1,{0}},
        {0x49287e51u,4,3,{.0979321f,.4075751f,1}},
        {0x049727deu,4,3,{.02763757f,.2691616f,1}},
        {0xf94e518bu,4,3,{.1600431f,.2382555f,1}},
        {.key=0xaf186ce9u,.kind=3,.text="content/art_shared/textures/noise_ion2"}
    };
    /* Same property number in a different profile must remain untouched. */
    const SceneProperty unrelated[]={{0x74d0d89au,4,3,{.5f,.3f,.4f}}};
#define PROFILE(i,path,array) make_test_profile(i,path,array,sizeof(array)/sizeof((array)[0]))
    PROFILE(2,"core/stingray_renderer/shading_environment_components/vignette",unrelated);
    PROFILE(55,"rendering/components/time_of_day_utility",light);
    PROFILE(72,"core/stingray_renderer/shading_environment_components/volumetric_clouds_dynamic",dynamic);
    PROFILE(74,"core/stingray_renderer/shading_environment_components/volumetric_clouds_lighting",cloud);
    PROFILE(80,"core/stingray_renderer/shading_environment_components/atmosphere",air);
    PROFILE(84,"rendering/components/skybox_effect",box);
#undef PROFILE
}
