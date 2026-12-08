/* Production native buffer parser and sky lifecycle, with a native setter spy. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(c) do {if (!(c)) {fprintf(stderr,"FAIL sky %d: %s\n",__LINE__,#c);exit(1);}} while (0)
static HfEngineCore core;static void *core_ptr=&core;
static uint8_t manager[0x100],table[0x40],buffers[3][512];
static void *buffer_ptrs[]={NULL,buffers[1],buffers[2]},*world;
static uint32_t entities[]={0,100,200},instances[]={0,10,20};
static unsigned calls;static bool drop_write;
static int memory_read(uintptr_t at,void *out,size_t bytes) {if(!at)return 1;memcpy(out,(void *)at,bytes);return 0;}
static uintptr_t globals(HfMod *mod,const char *name) {(void)mod;return !strcmp(name,"EngineCore") ? (uintptr_t)&core_ptr : 0;}
static void logger(HfMod *mod,const char *message,...) {(void)mod;(void)message;}
static void put32(void *p,uint32_t v) {memcpy(p,&v,4);}
static void original_buffer(uint8_t *b,const char *mapping)
{
    memset(b,0,512);put32(b,512);put32(b+4,4);
    uint32_t keys[]={0x8e63db56,sky_field_keys[0],sky_field_keys[1],sky_field_keys[2]};memcpy(b+16,keys,sizeof keys);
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
    assert(m==manager && slot==1 && (value->kind==2 || (value->kind==4 && value->count>=2 && value->count<=3)));++calls;
    if(drop_write)return;
    uint8_t *b=buffer_ptrs[slot];
    uint32_t count;memcpy(&count,b+4,4);
    for(unsigned i=1;i<count;++i) {uint32_t found;memcpy(&found,b+16+4*i,4);if(found!=key)continue;
        uint8_t *v=b+16+count*4+16*i;
        if(value->kind==2)memcpy(v+8,&value->value.number,4);
        else {uint16_t off;memcpy(&off,v+8,2);memcpy(b+off,value->value.array,value->count*4);}return;
    }
    assert(false);
}
static RenderProperty property(unsigned field)
{RenderIdentity id;assert(render_slot(world,manager,1,&id));RenderProperty p;assert(render_read_property(&id,sky_field_keys[field],&p));return p;}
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
        put32(b+16+i*4,sky_field_keys[field]);v=b+16+count*4+i*16;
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
int main(void)
{
    HfApi mock={.size=sizeof mock,.read=memory_read,.global=globals,.log=logger};const HfApi *ptr=&mock;api=&mock;owner=(HfMod *)&ptr;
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
    uint32_t malformed=0xffffffff;put32(buffers[1],malformed);RenderProperty p;assert(!render_read_property(&id,sky_field_keys[0],&p));
    original_buffer(buffers[1],sky_atmosphere_mapping);p=property(1);p.values[0]=NAN;assert(!render_write_property(&id,sky_field_keys[1],&p));
    p=property(1);p.values[0]=.2f;drop_write=true;assert(!render_write_property(&id,sky_field_keys[1],&p));drop_write=false;
    NativeRenderSet missing=NULL;memcpy(table+0x28,&missing,8);before=calls;update_encounter_sky(world,SKY_PURPLE,12000);assert(calls==before);
    memcpy(table+0x28,&render_set_property,8);reset_encounter_sky();check_clouds();free(world);
    puts("PASS: production native property parser/types/bounds/identity/backend/writeback; exact atmosphere/cloud color/coverage/edge/speed fields; purple/meteor continuous transition; weather rebase/conditional restore/retry; reused slot/retired world; unrelated post effects untouched");
    return 0;
}
