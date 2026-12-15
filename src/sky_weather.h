/* Weather can write again after the game-thread tick. Recolor the incoming
 * values at the same native setter that queues them, so the render queue
 * never receives alternating weather and boss colors for a bound field.
 * Only the encounter thread can touch the slot cache. During our own writes,
 * teardown, nested dispatch or a different world the chain is transparent. */
static NativeRenderSet original_sky_property;
static volatile LONG sky_update_thread;
static bool sky_dispatching;
static void sky_suspend_weather(void)
{
    InterlockedExchange(&sky_update_thread,0);
}
static RenderProperty sky_blended(const SkyField *field,const RenderProperty *base,unsigned f,float t)
{
    RenderProperty wanted=sky_target(base,f,sky.mode);
    if (t<1.0f) {
        for (unsigned c=0;c<wanted.count;++c)
            wanted.values[c]=field->from.values[c]+(wanted.values[c]-field->from.values[c])*t;
    }
    return wanted;
}
static bool sky_decode_weather(const NativeRenderVariant *input,unsigned f,NativeRenderVariant *copy,RenderProperty *raw)
{
    const unsigned n=sky_specs[f].channels;
    if (!read_value(input,0,copy,sizeof *copy) || copy->kind!=(n>1 ? 4u : 2u)) return false;
    *raw=(RenderProperty){.kind=copy->kind,.count=n};
    if (n==1) raw->values[0]=copy->value.number;
    else if (copy->count!=n || !read_value(copy->value.array,0,raw->values,n*sizeof(float))) return false;
    for (unsigned j=0;j<n;++j) if (!isfinite(raw->values[j])) return false;
    return true;
}
static SkyField *sky_weather_field(uint32_t index,uint32_t key,const NativeRenderVariant *input,unsigned *field)
{
    for (unsigned i=0;i<SKY_SLOTS;++i) {
        SkySlot *slot=&sky.slots[i];
        if (!slot->used || slot->identity.slot!=index || slot->identity.manager!=sky.manager) continue;
        /* Revoking an active pass or changing its texture disarms the old tint. */
        if (key==0x214b0356u || key==0x05f6691cu) {
            NativeRenderVariant flag;
            if (!read_value(input,0,&flag,sizeof flag) || flag.kind!=1 || !(flag.value.raw&0xffu)) slot->armed=0;
            return NULL;
        }
        if (key==0xaf186ce9u) {
            slot->armed=0;
            return NULL;
        }
        for (unsigned f=0;f<SKY_FIELDS;++f) {
            if (!(slot->armed&(1u<<f)) || sky_specs[f].key!=key) continue;
            unsigned profile=SKY_PROFILES;
            if (!sky_read_profile(&slot->identity,&profile) || profile!=slot->profile) return NULL;
            *field=f;
            return &slot->field[f];
        }
        return NULL;
    }
    return NULL;
}
static void sky_weather_property(void *manager,uint32_t index,uint32_t key,const NativeRenderVariant *input)
{
    if ((DWORD)InterlockedCompareExchange(&sky_update_thread,0,0)!=GetCurrentThreadId() ||
        sky_dispatching || manager!=sky.manager || !sky.world ||
        (sky.mode!=SKY_PURPLE && sky.mode!=SKY_METEOR)) {
        original_sky_property(manager,index,key,input);
        return;
    }
    sky_dispatching=true;
    unsigned f=0;
    SkyField *field=sky_weather_field(index,key,input,&f);
    NativeRenderVariant copy;
    RenderProperty raw,wanted;
    const NativeRenderVariant *forward=input;
    if (field && sky_decode_weather(input,f,&copy,&raw) &&
        !(field->unconfirmed && render_property_equal(&raw,&field->attempt)) &&
        !(field->owned && render_property_equal(&raw,&field->last))) {
        /* Preserve the latest untinted weather, including a change just before
         * death. Retain the transition anchor when weather updates mid-fade. */
        field->base=raw;
        wanted=sky_blended(field,&raw,f,sky.blend);
        if (!render_property_equal(&wanted,&raw)) {
            if (copy.kind==2) copy.value.number=wanted.values[0];
            else copy.value.array=wanted.values;
            field->attempt=wanted;
            field->unconfirmed=true;
            forward=&copy;
        }
    }
    /* The reviewed setter synchronously copies the payload. Never modify the
     * weather system's own arrays or cache the next function in the chain. */
    original_sky_property(manager,index,key,forward);
    sky_dispatching=false;
}
