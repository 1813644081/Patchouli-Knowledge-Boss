/* Build 25480438 renderer properties. Layout, setter and render-queue copies
 * audited from current EXE 2dd5e0/1f7000/1f7280 and Lua 466840. No Lua runtime. */
typedef struct {
    uint32_t kind,pad;union {float number;const float *array;uint64_t raw;} value;
    uint32_t count,pad2;
} NativeRenderVariant;
_Static_assert(sizeof(NativeRenderVariant)==24,"native renderer variant");
typedef void (*NativeRenderSet)(void *manager,uint32_t slot,uint32_t key,const NativeRenderVariant *value);
typedef struct {uint32_t kind,count;float values[4];char text[112];} RenderProperty;
typedef struct {void *world,*manager;uint32_t slot,entity,instance;} RenderIdentity;
static NativeRenderSet render_set_property;
static bool render_property_equal(const RenderProperty *a,const RenderProperty *b)
{
    return a->kind==b->kind && a->count==b->count && a->count<=4 &&
        !memcmp(a->values,b->values,a->count*sizeof(float));
}
static bool render_manager(void *world,void **out,uint32_t *count)
{
    void *manager=NULL,*owner_world=NULL,*vtable=NULL;NativeRenderSet method=NULL;uint32_t capacity=0;
    if (!render_set_property || !visual_world_active(world) ||
        !read_value(world,0x230c78,&manager,sizeof manager) || !manager ||
        !read_value(manager,0xe0,&owner_world,sizeof owner_world) || owner_world!=world ||
        !read_value(manager,0,&vtable,sizeof vtable) ||
        !read_value(vtable,0x28,&method,sizeof method) || method!=render_set_property ||
        !read_value(manager,0xb8,count,4) || !read_value(manager,0xbc,&capacity,4) ||
        *count>capacity || capacity>65536 || *count>8192) return false;
    *out=manager;return true;
}
static bool render_slot(void *world,void *manager,uint32_t slot,RenderIdentity *out)
{
    void *current=NULL,*entities=NULL,*instances=NULL;uint32_t count=0;
    RenderIdentity id={.world=world,.manager=manager,.slot=slot};
    if (!render_manager(world,&current,&count) || current!=manager || !slot || slot>=count ||
        !read_value(manager,0xc8,&entities,sizeof entities) || !read_value(manager,0xd0,&instances,sizeof instances) ||
        !read_value(entities,slot*4u,&id.entity,4) || !id.entity ||
        !read_value(instances,slot*4u,&id.instance,4)) return false;
    if (out) *out=id;return true;
}
static bool render_identity_current(const RenderIdentity *id)
{
    RenderIdentity current={0};
    return id && render_slot(id->world,id->manager,id->slot,&current) &&
        current.entity==id->entity && current.instance==id->instance;
}
static bool render_identity_gone(const RenderIdentity *id)
{
    if (!visual_world_active(id->world)) return true;
    void *manager=NULL,*entities=NULL,*instances=NULL;uint32_t count=0,entity=0,instance=0;
    if (!read_value(id->world,0x230c78,&manager,sizeof manager)) return false;
    if (manager!=id->manager) return true;
    if (!read_value(manager,0xb8,&count,4) || count>8192) return false;
    if (id->slot>=count) return true;
    if (!read_value(manager,0xc8,&entities,sizeof entities) || !read_value(manager,0xd0,&instances,sizeof instances) ||
        !read_value(entities,id->slot*4u,&entity,4) || !read_value(instances,id->slot*4u,&instance,4)) return false;
    return entity!=id->entity || instance!=id->instance;
}
static bool render_read_property(const RenderIdentity *id,uint32_t key,RenderProperty *out)
{
    void *buffers=NULL,*buffer=NULL;uint32_t header[4];
    *out=(RenderProperty){0};
    if (!render_identity_current(id) || !read_value(id->manager,0xe8,&buffers,sizeof buffers) ||
        !read_value(buffers,id->slot*sizeof buffer,&buffer,sizeof buffer) || !buffer ||
        !read_value(buffer,0,header,sizeof header) || header[0]<16 || header[0]>65536 || header[1]>256 ||
        16u+20u*header[1]>header[0] || header[2]>header[0] || header[3]>header[0]) return false;
    /* The weather callback may run many times per frame. Read the bounded
     * key table in one SDK call, never retain a pointer across a setter. */
    uint32_t keys[256];
    if (header[1] && !read_value(buffer,16u,keys,header[1]*sizeof *keys)) return false;
    for (unsigned i=0;i<header[1];++i) {
        if (keys[i]!=key) continue;
        uint8_t value[16];
        if (!read_value(buffer,16u+header[1]*4u+i*16u,value,sizeof value)) return false;
        memcpy(&out->kind,value,4);
        /* Native boolean gates are read-only. Never force an absent pass on. */
        if (out->kind==1) {out->count=1;out->values[0]=value[8] ? 1.0f : 0.0f;}
        else if (out->kind==2) {out->count=1;memcpy(out->values,value+8,4);}
        else if (out->kind==3 || out->kind==4) {
            uint16_t offset=0,size=0;memcpy(&offset,value+8,2);memcpy(&size,value+10,2);
            if (offset<16u+20u*header[1] || (uint32_t)offset+size>header[0]) return false;
            if (out->kind==3) {
                if (!size || size>=sizeof out->text || !read_value(buffer,offset,out->text,size) || !memchr(out->text,0,size)) return false;
            } else {
                if (!size || size%4 || size>sizeof out->values || !read_value(buffer,offset,out->values,size)) return false;
                out->count=size/4;
            }
        } else return out->kind==0;
        for (unsigned j=0;j<out->count;++j) if (!isfinite(out->values[j])) return false;
        return true;
    }
    return true; /* no explicit override */
}
static bool render_write_property(const RenderIdentity *id,uint32_t key,const RenderProperty *value)
{
    if (!render_identity_current(id) || !((value->kind==2 && value->count==1) ||
        (value->kind==4 && value->count>=1 && value->count<=4))) return false;
    for (unsigned i=0;i<value->count;++i) if (!isfinite(value->values[i])) return false;
    NativeRenderVariant native={.kind=value->kind,.count=value->count};
    if (value->kind==2) native.value.number=value->values[0];else native.value.array=value->values;
    /* The reviewed method copies both CPU and queued renderer payloads before
     * returning; no borrowed pointer is retained beyond this call. */
    render_set_property(id->manager,id->slot,key,&native);
    RenderProperty actual;
    return render_read_property(id,key,&actual) && render_property_equal(value,&actual);
}
