/* Only the native mission publisher uses these SDK writes. Private combat
 * records and the hunt target filter keep their stricter writable checks. */
static bool assassination_readable_span(uintptr_t at,size_t size)
{
    if (!at || !size || size>UINTPTR_MAX-at) return false;
    const uintptr_t end=at+size;
    while (at<end) {
        MEMORY_BASIC_INFORMATION page;
        if (!VirtualQuery((void *)at,&page,sizeof page) || page.State!=MEM_COMMIT ||
            (page.Protect&(PAGE_GUARD|PAGE_NOACCESS)) ||
            !(page.Protect&(PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|
                PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        const uintptr_t base=(uintptr_t)page.BaseAddress;
        if (page.RegionSize>UINTPTR_MAX-base || base+page.RegionSize<=at) return false;
        at=base+page.RegionSize<end ? base+page.RegionSize : end;
    }
    return true;
}
static bool assassination_native_table_span(uintptr_t at,size_t bytes)
{
    size_t size=0;const uintptr_t game=api->module_base("game.dll",&size);
    if (!game || size<0x37b0000u || at<game || bytes>size || at-game>size-bytes) return false;
    const uintptr_t offset=at-game;
    const bool row=offset>=0x3773420u && offset-0x3773420u<162u*0x380u &&
        bytes==0x380u && (offset-0x3773420u)%0x380u==0;
    const bool list=offset>=0x32fef48u && offset-0x32fef48u<25u*0x490u &&
        bytes==256 && (offset-0x32fef48u)%0x490u==0;
    if ((!row && !list) || !assassination_readable_span(at,bytes)) return false;
    MEMORY_BASIC_INFORMATION page;
    return VirtualQuery((void *)at,&page,sizeof page) && page.AllocationBase==(void *)game;
}
static bool assassination_write_verified(uintptr_t at,const void *value,size_t bytes)
{
    /* SDK20 temporarily changes page protection and restores it. Requiring
     * PAGE_READWRITE here would reject valid .rdata tables before that call. */
    return assassination_readable_span(at,bytes) && !api->write(at,value,bytes) &&
        record_bytes_match(at,value,bytes);
}
static bool assassination_table_write(uintptr_t at,const void *value,size_t bytes)
{
    return assassination_native_table_span(at,bytes) && assassination_write_verified(at,value,bytes);
}
