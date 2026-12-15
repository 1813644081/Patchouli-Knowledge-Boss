/* Production native buffer parser and sky lifecycle, with a native setter spy. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(c) do {if (!(c)) {fprintf(stderr,"FAIL sky %d: %s\n",__LINE__,#c);exit(1);}} while (0)
static HfEngineCore core;static void *core_ptr=&core;
static uint8_t manager[0x100],table[0x40],buffers[3][512];
enum { SCENE_SLOTS=85, SCENE_BYTES=16384 };
static void *buffer_ptrs[SCENE_SLOTS]={NULL,buffers[1],buffers[2]},*world;
static uint32_t entities[SCENE_SLOTS]={0,100,200},instances[SCENE_SLOTS]={0,10,20};
static unsigned calls;static bool drop_write;
static bool scene_testing,fail_once;
static uint32_t fail_after_key,drop_key,box_writes;
static uintptr_t blocked_address;
static int memory_read(uintptr_t at,void *out,size_t bytes) {if(fail_once){fail_once=false;return 1;}if(!at||at==blocked_address)return 1;memcpy(out,(void *)at,bytes);return 0;}
static uintptr_t globals(HfMod *mod,const char *name) {(void)mod;return !strcmp(name,"EngineCore") ? (uintptr_t)&core_ptr : 0;}
static void logger(HfMod *mod,const char *message,...) {(void)mod;(void)message;}
static void put32(void *p,uint32_t v) {memcpy(p,&v,4);}
static void original_buffer(uint8_t *b,const char *mapping)
{
    memset(b,0,512);put32(b,512);put32(b+4,4);
    uint32_t keys[]={0x8e63db56,sky_specs[0].key,sky_specs[1].key,sky_specs[2].key};memcpy(b+16,keys,sizeof keys);
    for(unsigned i=0;i<4;++i) {
        uint8_t *v=b+32+16*i;put32(v,i==0?3:i==3?2:4);
        if(i==3) {float n=1;memcpy(v+8,&n,4);continue;}
        uint16_t off=(uint16_t)(128+i*112),bytes=i==0 ? (uint16_t)(strlen(mapping)+1) : 12;
        memcpy(v+8,&off,2);memcpy(v+10,&bytes,2);
        if(i==0)memcpy(b+off,mapping,bytes);
        else {float x[]={1,2,3};if(i==2)x[1]=x[2]=1;memcpy(b+off,x,12);}
    }
}
static void setter(void *m,uint32_t slot,uint32_t key,const NativeRenderVariant *value)
{
    assert(m==manager && (slot==1 || (scene_testing && slot>0 && slot<SCENE_SLOTS)) && (value->kind==2 || (value->kind==4 && value->count>=2 && value->count<=3)));++calls;
    if (slot==84) ++box_writes;
    if(drop_write || drop_key==key)return;
    if(fail_after_key==key) {fail_after_key=0;fail_once=true;}
    uint8_t *b=buffer_ptrs[slot];
    uint32_t count;memcpy(&count,b+4,4);
    for(unsigned i=0;i<count;++i) {uint32_t found;memcpy(&found,b+16+4*i,4);if(found!=key)continue;
        uint8_t *v=b+16+count*4+16*i;
        if(value->kind==2)memcpy(v+8,&value->value.number,4);
        else {uint16_t off;memcpy(&off,v+8,2);memcpy(b+off,value->value.array,value->count*4);}return;
    }
    assert(false);
}
static RenderProperty property(unsigned field)
{RenderIdentity id;assert(render_slot(world,manager,1,&id));RenderProperty p;assert(render_read_property(&id,sky_specs[field].key,&p));return p;}
static void weather(float a,float b,float c)
{float v[]={a,b,c};memcpy(buffers[1]+352,v,sizeof v);}
static void cloud_buffer(unsigned profile)
{
    uint8_t *b=buffers[1];memset(b,0,512);put32(b,512);
    const unsigned count=profile==SKY_CLOUD_LIGHT ? 2 : 5;put32(b+4,count);
    put32(b+16,0x8e63db56);
    uint8_t *v=b+16+count*4;put32(v,3);uint16_t off=160,size=(uint16_t)(strlen(sky_mappings[profile])+1);
    memcpy(v+8,&off,2);memcpy(v+10,&size,2);memcpy(b+off,sky_mappings[profile],size);
    for(unsigned i=1;i<count;++i) {
        const unsigned field=profile==SKY_CLOUD_LIGHT ? 3 : i+3;
        put32(b+16+i*4,sky_specs[field].key);v=b+16+count*4+i*16;
        put32(v,field==3 || field==7 ? 4 : 2);
        if(field==3 || field==7) {float values[]={1,1,1};if(field==7){values[0]=.04f;values[1]=-.03f;}
            off=(uint16_t)(272+i*16);size=field==3 ? 12 : 8;memcpy(v+8,&off,2);memcpy(v+10,&size,2);memcpy(b+off,values,size);
        } else {float n=field==6 ? .1f : .7f;memcpy(v+8,&n,4);}
    }
}
static void check_clouds(void)
{
    for(unsigned profile=SKY_CLOUD_LIGHT;profile<=SKY_CLOUD_DYNAMIC;++profile) {
        cloud_buffer(profile);uint8_t original[512];memcpy(original,buffers[1],512);
        update_encounter_sky(world,SKY_PURPLE,13000);update_encounter_sky(world,SKY_PURPLE,14200);
        if(profile==SKY_CLOUD_LIGHT) {RenderProperty color=property(3);assert(color.values[0]>color.values[1] && color.values[2]>color.values[1]);}
        else {RenderProperty coverage=property(4);assert(fabsf(coverage.values[0]-.7f)<.0001f);}
        update_encounter_sky(world,SKY_METEOR,14300);update_encounter_sky(world,SKY_METEOR,15500);
        if(profile==SKY_CLOUD_DYNAMIC) {
            RenderProperty coverage=property(4),high=property(5),edge=property(6),speed=property(7);
            assert(coverage.values[0]>.4f && coverage.values[0]<.5f && high.values[0]<.4f);
            assert(edge.values[0]>.27f && edge.values[0]<.29f && speed.count==2 && speed.values[0]>.08f && speed.values[1]<-.06f);
            update_encounter_sky(world,SKY_PURPLE,15600);update_encounter_sky(world,SKY_PURPLE,16800);
            coverage=property(4);assert(fabsf(coverage.values[0]-.7f)<.0001f);
        }
        reset_encounter_sky();assert(!sky.world && !memcmp(original,buffers[1],512));
    }
}
static void scene_tests(void);
static void weather_frame_tests(void);
static uint64_t test_resource_hash(const char *s)
{return !strcmp(s,"content/art_shared/textures/noise_ion2") ? UINT64_C(0x2574e7817702f77c) : 0;}
int main(void)
{
    HfApi mock={.size=sizeof mock,.read=memory_read,.resource_hash=test_resource_hash,.global=globals,.log=logger};const HfApi *ptr=&mock;api=&mock;owner=(HfMod *)&ptr;
    world=calloc(1,0x230c80);assert(world);core.world_count=1;core.worlds=&world;
    void *m=manager,*v=table;memcpy((uint8_t *)world+0x230c78,&m,8);memcpy(manager,&v,8);memcpy(manager+0xe0,&world,8);
    render_set_property=setter;memcpy(table+0x28,&render_set_property,8);put32(manager+0xb8,3);put32(manager+0xbc,3);
    v=entities;memcpy(manager+0xc8,&v,8);v=instances;memcpy(manager+0xd0,&v,8);v=buffer_ptrs;memcpy(manager+0xe8,&v,8);
    original_buffer(buffers[1],sky_atmosphere_mapping);original_buffer(buffers[2],"core/stingray_renderer/shading_environment_components/vignette");
    uint8_t unrelated[512];memcpy(unrelated,buffers[2],512);
    RenderProperty base[3];for(unsigned i=0;i<3;++i)base[i]=property(i);
    update_encounter_sky(world,SKY_PURPLE,1000);assert(!calls);
    update_encounter_sky(world,SKY_PURPLE,2200);RenderProperty purple=property(1);
    assert(calls==3 && purple.values[0]>purple.values[1] && purple.values[2]>purple.values[1]);
    update_encounter_sky(world,SKY_METEOR,2300);RenderProperty start=property(1);assert(render_property_equal(&purple,&start));
    update_encounter_sky(world,SKY_METEOR,3500);RenderProperty dark=property(1);assert(dark.values[0]<purple.values[0] && dark.values[2]<purple.values[2]);
    reset_encounter_sky();for(unsigned i=0;i<3;++i){RenderProperty current=property(i);assert(render_property_equal(&current,&base[i]));}
    assert(!memcmp(unrelated,buffers[2],512));
    update_encounter_sky(world,SKY_PURPLE,2400);update_encounter_sky(world,SKY_PURPLE,3600);
    drop_write=true;reset_encounter_sky();assert(sky.world==world && sky.mode==SKY_RESTORE);
    drop_write=false;reset_encounter_sky();assert(!sky.world);for(unsigned i=0;i<3;++i){RenderProperty restored=property(i);assert(render_property_equal(&restored,&base[i]));}
    update_encounter_sky(world,SKY_PURPLE,4000);update_encounter_sky(world,SKY_PURPLE,5200);weather(2,3,4);
    update_encounter_sky(world,SKY_PURPLE,5400);reset_encounter_sky();RenderProperty current=property(1);assert(current.values[0]==2 && current.values[1]==3 && current.values[2]==4);
    update_encounter_sky(world,SKY_PURPLE,6000);update_encounter_sky(world,SKY_PURPLE,7200);weather(5,6,7);reset_encounter_sky();current=property(1);assert(current.values[0]==5 && current.values[1]==6 && current.values[2]==7);
    update_encounter_sky(world,SKY_PURPLE,8000);update_encounter_sky(world,SKY_PURPLE,9200);unsigned before=calls;entities[1]=999;reset_encounter_sky();assert(calls==before);entities[1]=100;
    original_buffer(buffers[1],sky_atmosphere_mapping);update_encounter_sky(world,SKY_PURPLE,10000);update_encounter_sky(world,SKY_PURPLE,11200);before=calls;core.world_count=0;reset_encounter_sky();assert(calls==before && !sky.world);core.world_count=1;
    original_buffer(buffers[1],sky_atmosphere_mapping);RenderIdentity id;assert(render_slot(world,manager,1,&id));
    uint32_t malformed=0xffffffff;put32(buffers[1],malformed);RenderProperty p;assert(!render_read_property(&id,sky_specs[0].key,&p));
    original_buffer(buffers[1],sky_atmosphere_mapping);p=property(1);p.values[0]=NAN;assert(!render_write_property(&id,sky_specs[1].key,&p));
    p=property(1);p.values[0]=.2f;drop_write=true;assert(!render_write_property(&id,sky_specs[1].key,&p));drop_write=false;
    NativeRenderSet missing=NULL;memcpy(table+0x28,&missing,8);before=calls;update_encounter_sky(world,SKY_PURPLE,12000);assert(calls==before);
    memcpy(table+0x28,&render_set_property,8);reset_encounter_sky();check_clouds();scene_tests();weather_frame_tests();free(world);
    puts("PASS: production native property parser/types/bounds/identity/backend/writeback; exact atmosphere/cloud color/coverage/edge/speed fields; purple/meteor continuous transition; weather rebase/conditional restore/retry; reused slot/retired world; unrelated post effects untouched");
    return 0;
}

/* Run a sparse test scene by default. A developer can also replay a local
 * full mission capture using PATCHOULI_SKY_CAPTURE. */
static uint8_t scene[SCENE_SLOTS][SCENE_BYTES],original[SCENE_SLOTS][SCENE_BYTES];
static uint8_t body_descriptor[24],body_unit[40];
static uint8_t *scene_desc(uint32_t e) {return e==42 ? body_descriptor : NULL;}
static void *scene_unit(uint32_t u) {return u==90 ? body_unit : NULL;}
static uint64_t scene_resource(uint32_t u) {return u==90 ? unit_resource : 0;}
static uint32_t get_u32(const uint8_t *p) {uint32_t n;memcpy(&n,p,4);return n;}
static uint8_t *entry(unsigned slot,uint32_t key)
{
    uint8_t *p=scene[slot];
    unsigned count=get_u32(p+4);
    for (unsigned j=0;j<count;++j)
        if (get_u32(p+16+4*j)==key) return p+16+4*count+16*j;
    assert(false);return NULL;
}
static uint8_t *field_data(unsigned slot,uint32_t key)
{
    uint8_t *v=entry(slot,key);
    uint32_t kind=get_u32(v);
    return kind==4 || kind==3 ? scene[slot]+(get_u32(v+8)&0xffff) : v+8;
}
static RenderProperty sample(unsigned slot,unsigned f)
{
    RenderIdentity id;RenderProperty p;
    assert(render_slot(world,manager,slot,&id));
    assert(render_read_property(&id,sky_specs[f].key,&p));
    return p;
}
#include "sky_scene.h"
static bool full_capture;
static void load_scene(void)
{
    const wchar_t *path=_wgetenv(L"PATCHOULI_SKY_CAPTURE");
    const unsigned total=SCENE_SLOTS;
    full_capture=path && *path;
    if (full_capture) {
        FILE *fp=_wfopen(path,L"rb");
        assert(fp);
        unsigned count=0,props=0;
        assert(fread(&count,4,1,fp)==1 && count==total);
        for (unsigned i=1;i<total;++i) {
            uint32_t len=0;
            assert(fread(&len,4,1,fp)==1 && len>16 && len<=SCENE_BYTES);
            put32(original[i],len);
            assert(fread(original[i]+4,1,len-4,fp)==len-4);
            props+=get_u32(original[i]+4);
        }
        assert(props==1290 && fgetc(fp)==EOF);fclose(fp);
    } else compact_scene();
    for (unsigned i=1;i<total;++i) {
        buffer_ptrs[i]=scene[i];instances[i]=i*10;entities[i]=get_u32(original[i]) ? i*100 : 0;
    }
    memcpy(scene,original,sizeof original);
    put32(manager+0xb8,total);put32(manager+0xbc,total);
    scene_testing=true;
    initialization_committed=runtime_core_ready=runtime_records_ready=runtime_projectiles_ready=true;
    describe_entity=scene_desc;unit_from_handle=scene_unit;unit_resource_name=scene_resource;
    boss_resource=UINT64_C(1234567);unit_resource=UINT64_C(9876543);
    memcpy(body_descriptor,&boss_resource,8);put32(body_descriptor+8,42);put32(body_descriptor+12,90);
    memcpy(body_unit+0x18,&world,8);
    boss=(BossInstance){.entity=42,.target=INVALID_ENTITY,.phase=1};
    encounter_over=combat_authority_lost=false;
    assert(!boss.music_active && !boss.has_target && !last_spell.start);
    assert(matches_boss(42) && boss_world()==world && sample(84,SKY_BOX_INTENSITY).values[0]==0);
}
static void check_scene(bool meteor)
{
    static uint8_t compare[SCENE_SLOTS][SCENE_BYTES];
    static const unsigned slots[SKY_PROFILES]={80,74,72,55,84};
    memcpy(compare,scene,sizeof scene);
    unsigned edits=0;
    for (unsigned f=0;f<SKY_FIELDS;++f) {
        if (f==SKY_BETA || (!meteor && f>=SKY_COVERAGE && f<=SKY_WIND)) continue;
        unsigned slot=slots[sky_specs[f].profile];
        RenderProperty p=sample(slot,f);
        assert(p.count==sky_specs[f].channels);
        size_t offset=(size_t)(field_data(slot,sky_specs[f].key)-scene[slot]);
        assert(offset+4*p.count<=SCENE_BYTES);
        assert(memcmp(compare[slot]+offset,original[slot]+offset,4*p.count));
        memcpy(compare[slot]+offset,original[slot]+offset,4*p.count);
        if (p.count==3) {
            assert(p.values[2]>=p.values[0] && p.values[0]>p.values[1] && p.values[1]>0);
            if (f==SKY_RAYLEIGH) {
                assert(p.values[1]<.20f*p.values[2]);
                assert(p.values[0]>.32f*p.values[2] && p.values[0]<.45f*p.values[2]);
            }
            if (f==SKY_AIR_LIGHT || f==SKY_HIGH_LIGHT) assert(p.values[2]<.017f);
        }
        if (f==SKY_BOX_INTENSITY) assert(p.values[0]>0 && p.values[0]*75.0f<3.0f);
        printf("sample %s %u %08x",meteor?"meteor":"purple",slot,sky_specs[f].key);
        for (unsigned k=0;k<p.count;++k) printf(" %.9g",(double)p.values[k]);
        putchar('\n');++edits;
    }
    assert(edits==(meteor?15u:11u));
    /* All bytes outside the allowed values, including every other scene
     * component, key, type, object reference, direction and texture. */
    assert(!memcmp(original,compare,sizeof original));
}
static void begin_scene(ULONGLONG now)
{
    assert(!sky.world);
    tick_encounter_sky(HF_STATE_MISSION,now);
    tick_encounter_sky(HF_STATE_MISSION,now+SKY_FADE_MS);
    assert(sky.world==world && sky.mode==SKY_PURPLE);
}
static void restored(void)
{
    assert(!sky.world && !memcmp(scene,original,sizeof original));
}
static void scene_tests(void)
{
    load_scene();
    unsigned before=calls;
    tick_encounter_sky(HF_STATE_PREPARE_MISSION,20000);
    put32(body_descriptor+12,0);tick_encounter_sky(HF_STATE_MISSION,20100);
    put32(body_descriptor+12,90);put32(body_descriptor+8,43);tick_encounter_sky(HF_STATE_MISSION,20200);
    put32(body_descriptor+8,42);body_descriptor[0]^=1;tick_encounter_sky(HF_STATE_MISSION,20300);body_descriptor[0]^=1;
    assert(calls==before);restored();
    tick_encounter_sky(HF_STATE_MISSION,20400);
    assert(sky.world==world && sky.mode==SKY_PURPLE && calls==before);
    float start=sample(80,SKY_RAYLEIGH).values[1];
    tick_encounter_sky(HF_STATE_MISSION,21000);
    float middle=sample(80,SKY_RAYLEIGH).values[1];
    tick_encounter_sky(HF_STATE_MISSION,21600);
    check_scene(false);
    RenderProperty purple=sample(80,SKY_RAYLEIGH);
    assert(start>middle && middle>purple.values[1] && fabsf(2*middle-start-purple.values[1])<.0001f);
    before=calls;
    for(unsigned t=21700;t<22700;t+=100)tick_encounter_sky(HF_STATE_MISSION,t);
    assert(calls==before);
    boss.phase=3;familiar_defeated=false;
    tick_encounter_sky(HF_STATE_MISSION,22700);
    assert(sky.mode==SKY_METEOR && calls==before);
    tick_encounter_sky(HF_STATE_MISSION,23900);
    check_scene(true);
    assert(sample(80,SKY_RAYLEIGH).values[2]<purple.values[2]);
    familiar_defeated=true;
    tick_encounter_sky(HF_STATE_MISSION,24000);tick_encounter_sky(HF_STATE_MISSION,25200);
    assert(sky.mode==SKY_PURPLE);
    RenderProperty after=sample(80,SKY_RAYLEIGH);
    assert(render_property_equal(&purple,&after));
    boss.phase=1;
    boss_departure.active=true;tick_encounter_sky(HF_STATE_MISSION,25201);restored();boss_departure.active=false;
    begin_scene(26000);encounter_over=true;tick_encounter_sky(HF_STATE_MISSION,27201);restored();encounter_over=false;
    begin_scene(28000);tick_encounter_sky(HF_STATE_PREPARE_MISSION,29201);restored();
    begin_scene(30000);combat_authority_lost=true;tick_encounter_sky(HF_STATE_MISSION,31201);restored();combat_authority_lost=false;
    begin_scene(32000);runtime_records_ready=false;tick_encounter_sky(HF_STATE_MISSION,33201);restored();runtime_records_ready=true;
    begin_scene(34000);boss.entity=INVALID_ENTITY;tick_encounter_sky(HF_STATE_MISSION,35201);restored();boss.entity=42;
    begin_scene(36000);body_descriptor[0]^=1;tick_encounter_sky(HF_STATE_MISSION,37201);restored();body_descriptor[0]^=1;
    puts("PASS appearance without music/target, meteor, disappearance, transition, abort, authority loss and re-entry");

    /* Missing/disabled native passes must not be forced on. */
    field_data(84,0x05f6691cu)[0]=0;field_data(80,0x214b0356u)[0]=0;
    before=box_writes;begin_scene(38000);
    assert(box_writes==before && !memcmp(scene[55],original[55],SCENE_BYTES));
    assert(sample(80,SKY_RAYLEIGH).values[1]==start);
    assert(memcmp(scene[74],original[74],SCENE_BYTES));
    reset_encounter_sky();
    field_data(84,0x05f6691cu)[0]=1;field_data(80,0x214b0356u)[0]=1;restored();
    uint8_t *texture=field_data(84,0xaf186ce9u);
    texture[0]^=1;begin_scene(40000);
    assert(sample(84,SKY_BOX_INTENSITY).values[0]==0);
    reset_encounter_sky();texture[0]^=1;restored();
    uint8_t *mid=entry(84,sky_specs[SKY_BOX_MID].key);
    put32(mid,2);before=box_writes;begin_scene(42000);assert(box_writes==before);
    reset_encounter_sky();put32(mid,4);restored();
    drop_key=sky_specs[SKY_BOX_MID].key;begin_scene(44000);
    assert(!memcmp(scene[84],original[84],SCENE_BYTES));
    drop_key=0;tick_encounter_sky(HF_STATE_MISSION,45300);
    assert(sample(84,SKY_BOX_INTENSITY).values[0]>0);
    reset_encounter_sky();restored();
    fail_after_key=sky_specs[SKY_RAYLEIGH].key;begin_scene(46000);
    assert(!fail_after_key && !fail_once && sample(80,SKY_RAYLEIGH).values[1]==purple.values[1]);
    reset_encounter_sky();restored();
    begin_scene(48000);blocked_address=(uintptr_t)scene[84];before=box_writes;
    tick_encounter_sky(HF_STATE_PREPARE_MISSION,49201);
    assert(sky.world && sky.mode==SKY_RESTORE && box_writes==before);
    blocked_address=0;tick_encounter_sky(HF_STATE_PREPARE_MISSION,49301);restored();
    /* Same number of components: stream in a sky pass after the spawn. */
    uint8_t *mapping=field_data(84,0x8e63db56u);
    mapping[0]^=1;before=box_writes;begin_scene(50000);
    assert(before==box_writes);mapping[0]^=1;
    tick_encounter_sky(HF_STATE_MISSION,52300);
    assert(sample(84,SKY_BOX_INTENSITY).values[0]>0);
    /* Reusing a mapping at the same entity/instance must cancel ownership. */
    memcpy(scene[84],original[84],SCENE_BYTES);mapping[0]^=1;before=box_writes;
    tick_encounter_sky(HF_STATE_MISSION,52400);
    assert(before==box_writes);
    reset_encounter_sky();mapping[0]^=1;restored();
    begin_scene(54000);
    const float sun_set[]={.027f,.019f,.012f};
    uint8_t *light=field_data(55,sky_specs[SKY_AIR_LIGHT].key);
    memcpy(light,sun_set,sizeof sun_set);tick_encounter_sky(HF_STATE_MISSION,55300);
    assert(memcmp(light,sun_set,sizeof sun_set));reset_encounter_sky();
    assert(!memcmp(light,sun_set,sizeof sun_set));memcpy(scene[55],original[55],SCENE_BYTES);restored();
    before=calls;
    for(unsigned i=0;i<20;++i) {
        begin_scene(56000u+1800u*i);
        tick_encounter_sky(HF_STATE_PREPARE_MISSION,57201u+1800u*i);
        restored();
    }
    assert(calls==before+440);
    if(full_capture) puts("PASS skybox gradient + current mission 84 components / 1290 properties; 11 purple, 15 meteor; all remaining bytes identical");
    else puts("PASS standalone sky fixture; 11 purple, 15 meteor; all remaining bytes identical");
    puts("PASS skybox disabled/missing profile, fallback, malformed field, partial setter, interrupted readback, restoration retry, delayed load, reuse, weather, 20 restarts");
}

/* Reproduce the weather cadence independently of any private capture. */
static const unsigned weather_keys[]={SKY_AIR_LIGHT,SKY_HIGH_LIGHT,SKY_VISTA,SKY_CLOUD_COLOR,SKY_RAYLEIGH,SKY_MIE,SKY_SATURATION};
static const unsigned weather_profiles[]={55,55,72,74,80,80,80};
enum { WEATHER_FIELDS=sizeof weather_keys/sizeof *weather_keys };
static void weather_event(unsigned j,const float *v,bool direct)
{
    const unsigned f=weather_keys[j],slot=weather_profiles[j],n=sky_specs[f].channels;
    if(direct) {
        memcpy(field_data(slot,sky_specs[f].key),v,n*sizeof(float));
        return;
    }
    NativeRenderVariant incoming={.kind=n>1?4u:2u,.count=n};
    if(n==1)incoming.value.number=v[0];else incoming.value.array=v;
    NativeRenderVariant before=incoming;unsigned prev=calls;
    render_set_property(manager,slot,sky_specs[f].key,&incoming);
    assert(calls==prev+1 && !memcmp(&before,&incoming,sizeof before));
}
static void weather_frame(const float *data,bool direct)
{
    float copy[19];memcpy(copy,data,sizeof copy);
    for(unsigned j=0;j<WEATHER_FIELDS;++j) weather_event(j,copy+j*3,direct);
    assert(!memcmp(copy,data,sizeof copy));
}
static void verify_weather_frame(const float *data,unsigned mode)
{
    for(unsigned j=0;j<WEATHER_FIELDS;++j) {
        const unsigned f=weather_keys[j],slot=weather_profiles[j],n=sky_specs[f].channels;
        RenderProperty base={.kind=n>1?4u:2u,.count=n};
        memcpy(base.values,data+j*3,n*4);
        RenderProperty expected=mode==SKY_NORMAL?base:sky_target(&base,f,mode);
        RenderProperty actual=sample(slot,f);
        assert(render_property_equal(&actual,&expected));
    }
}
static void start_weather(ULONGLONG now,const float *raw)
{
    /* The live mission reporting flicker had no optional skybox effect. */
    put32(manager+0xb8,84);
    weather_frame(raw,true);begin_scene(now);
    verify_weather_frame(raw,SKY_PURPLE);
}
static void stop_weather(ULONGLONG now,const float *raw)
{
    tick_encounter_sky(HF_STATE_PREPARE_MISSION,now);
    assert(!sky.world && !sky_update_thread);
    verify_weather_frame(raw,SKY_NORMAL);
    put32(manager+0xb8,SCENE_SLOTS);
    for(unsigned j=0;j<WEATHER_FIELDS;++j) {
        const unsigned slot=weather_profiles[j];
        memcpy(scene[slot],original[slot],SCENE_BYTES);
    }
    restored();
}
static void weather_frame_tests(void)
{
    original_sky_property=setter;
    render_set_property=sky_weather_property;
    memcpy(table+0x28,&render_set_property,8);
    float raw[19]={25.97f,8.876f,.85f,25.97f,8.876f,.85f,1,1,1,.270665f,.229143f,.219915f,
                   1.33f,.65f,.44f,1,1,1,1.4f};
    const unsigned fps[]={30,60,120,144};
    ULONGLONG start=100000;
    unsigned frames=0;
    for(unsigned k=0;k<sizeof fps/sizeof *fps;++k) {
        start_weather(start,raw);
        for(unsigned n=1;n<=fps[k]*8;++n) {
            const ULONGLONG now=start+SKY_FADE_MS+n*1000u/fps[k];
            /* Direct buffer update before the tick, setter calls before or
             * after it, and a weather resend during the same millisecond. */
            raw[0]=25.97f+.0001f*n;raw[3]=raw[0];raw[9]=.24f+.00003f*n;
            if(n%3!=2)weather_frame(raw,n%3==0);
            tick_encounter_sky(HF_STATE_MISSION,now);
            weather_frame(raw,false);
            verify_weather_frame(raw,SKY_PURPLE);
            if(n%9==0) {weather_frame(raw,false);verify_weather_frame(raw,SKY_PURPLE);}
            ++frames;
        }
        /* A weather write after the final tick must survive teardown. */
        raw[12]+=.01f;weather_frame(raw,false);stop_weather(start+9201,raw);
        start+=11000;
    }
    assert(frames==2832);
    /* A branch writing buffers directly must be stable without the optional
     * native interception, including sub-100 ms updates. */
    original_sky_property=NULL;render_set_property=setter;memcpy(table+0x28,&render_set_property,8);
    start_weather(start,raw);
    for(unsigned i=1;i<=300;++i) {
        weather_frame(raw,true);tick_encounter_sky(HF_STATE_MISSION,start+SKY_FADE_MS+i*7u);
        verify_weather_frame(raw,SKY_PURPLE);
    }
    stop_weather(start+3400,raw);start+=5000;
    original_sky_property=setter;render_set_property=sky_weather_property;memcpy(table+0x28,&render_set_property,8);
    start_weather(start,raw);
    boss.phase=3;familiar_defeated=false;
    tick_encounter_sky(HF_STATE_MISSION,start+1300);
    float previous=sample(80,SKY_RAYLEIGH).values[2];
    for(unsigned i=1;i<=120;++i) {
        weather_frame(raw,false);tick_encounter_sky(HF_STATE_MISSION,start+1300+i*10);
        weather_frame(raw,false);
        float value=sample(80,SKY_RAYLEIGH).values[2];
        assert(value<=previous+.00001f);previous=value;
    }
    verify_weather_frame(raw,SKY_METEOR);
    familiar_defeated=true;tick_encounter_sky(HF_STATE_MISSION,start+2600);
    for(unsigned i=1;i<=120;++i) {
        weather_frame(raw,false);tick_encounter_sky(HF_STATE_MISSION,start+2600+i*10);
        weather_frame(raw,false);
        float value=sample(80,SKY_RAYLEIGH).values[2];
        assert(value>=previous-.00001f);previous=value;
    }
    verify_weather_frame(raw,SKY_PURPLE);boss.phase=1;
    /* An identical key in a different component cannot acquire the tint. */
    ++entities[80];weather_event(4,raw+12,false);
    assert(!memcmp(field_data(80,sky_specs[SKY_RAYLEIGH].key),raw+12,12));--entities[80];
    uint8_t *path=field_data(80,0x8e63db56u);
    path[0]^=1;weather_event(4,raw+12,false);
    assert(!memcmp(field_data(80,sky_specs[SKY_RAYLEIGH].key),raw+12,12));path[0]^=1;
    sky_dispatching=true;weather_frame(raw,false);verify_weather_frame(raw,SKY_NORMAL);sky_dispatching=false;
    tick_encounter_sky(HF_STATE_MISSION,start+3810);verify_weather_frame(raw,SKY_PURPLE);
    stop_weather(start+3811,raw);start+=5000;
    const wchar_t *trace_path=_wgetenv(L"PATCHOULI_SKY_WEATHER");
    if(trace_path && *trace_path) {
        FILE *file=_wfopen(trace_path,L"rb");assert(file);
        unsigned count=0;uint32_t tick_ms=0;
        while(fread(&tick_ms,sizeof tick_ms,1,file)==1) {
            assert(fread(raw,sizeof raw,1,file)==1);
            if(!count)start_weather(start,raw);
            for(unsigned j=0;j<WEATHER_FIELDS;++j)weather_event(j,raw+j*3,false);
            verify_weather_frame(raw,SKY_PURPLE);
            tick_encounter_sky(HF_STATE_MISSION,start+SKY_FADE_MS+tick_ms);
            verify_weather_frame(raw,SKY_PURPLE);
            weather_frame(raw,false);verify_weather_frame(raw,SKY_PURPLE);
            ++count;
        }
        assert(feof(file) && count==620);fclose(file);
        stop_weather(start+SKY_FADE_MS+tick_ms+1,raw);
        puts("PASS 620 sampled timepoints with weather resubmitted before and after tick; 0 untinted frames");
    }
    original_sky_property=NULL;render_set_property=setter;memcpy(table+0x28,&render_set_property,8);
    puts("PASS per-frame weather: 2832 frames at 30/60/120/144 FPS, 300 direct updates, phase transitions, reuse, reentry and latest-color restore");
}
