/* Port meaningful recovered r79 checks without its missing projectile harness.
 * Executes the current production installer/delta/UI, never the game. */
#include "../src/ring_warden.c"
#include <assert.h>
#undef assert
#define assert(c) do {if(!(c)){fprintf(stderr,"FAIL mission-table %d: %s\n",__LINE__,#c);exit(1);}}while(0)
static uint8_t *image,*state;
static void *state_cell;
static uintptr_t reject_at;
static unsigned fail_mode,failed,written;
static uint64_t launch_table[10],launch_index[8][2];
static int memory_read(uintptr_t at,void *value,size_t size)
{if(!at)return 1;memcpy(value,(void *)at,size);return 0;}
static int memory_write(uintptr_t at,const void *value,size_t size)
{
    ++written;
    const bool reject=at==reject_at && (fail_mode==4 || !failed++);
    if (reject && fail_mode==2) return 0; /* success without writing */
    uintptr_t pages[8];size_t lengths[8];DWORD previous[8];unsigned count=0;
    for (uintptr_t current=at;current<at+size;) {
        MEMORY_BASIC_INFORMATION page;assert(count<8 && VirtualQuery((void *)current,&page,sizeof page));
        const uintptr_t end=(uintptr_t)page.BaseAddress+page.RegionSize<at+size ?
            (uintptr_t)page.BaseAddress+page.RegionSize : at+size;
        pages[count]=current;lengths[count]=end-current;
        assert(VirtualProtect((void *)current,lengths[count],PAGE_READWRITE,&previous[count]));
        current=end;++count;
    }
    if (reject) {
        if (fail_mode==3 || (fail_mode==4 && !failed++)) memcpy((void *)at,value,size/2);
    } else memcpy((void *)at,value,size);
    DWORD ignored;while(count--)assert(VirtualProtect((void *)pages[count],lengths[count],previous[count],&ignored));
    return reject ? 1 : 0;
}
static void logger(HfMod *mod,const char *message,...) {(void)mod;(void)message;}
static uintptr_t module_base(const char *name,size_t *size)
{assert(!strcmp(name,"game.dll"));*size=0x4000000;return (uintptr_t)image;}
static uintptr_t global(HfMod *mod,const char *name)
{(void)mod;return !strcmp(name,"EntityManager") ? (uintptr_t)&state_cell : 0;}
static uint64_t resource_hash(const char *name)
{uint64_t h=UINT64_C(14695981039346656037);for(;*name;++name)h=(h^(uint8_t)*name)*UINT64_C(1099511628211);return h;}
#define ACTION_KEY UINT32_C(0x5fec058a)
static bool missing_label;
static uint32_t test_action_id(void)
{return (uint32_t)(resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u;}
static const uint8_t *text(uint32_t id)
{
    static const uint8_t locate[]="Locate Harvester",kill[]="Eliminate Harvester",summary[]="Destroy all Harvester in area",ordinary[]="Other mission";
    if (id==test_action_id()) return missing_label ? NULL : (const uint8_t *)"击杀帕秋莉";
    if (id==ACTION_KEY || id==103) return (const uint8_t *)"解决猎杀器";
    if (id==104) return (const uint8_t *)"找到目标的位置";
    if (id==105) return (const uint8_t *)"找到并消灭猎杀器";
    if (id==106) return (const uint8_t *)"解决猎杀器之外的威胁";
    return id==100 ? locate : id==101 ? kill : id==102 ? summary : ordinary;
}
static uint32_t *spawn(uint32_t *out,uint64_t resource,void *data) {(void)resource;(void)data;return out;}
static uint64_t native_spawn(void *m,uint32_t e,uint64_t r,const uint8_t *i,uint64_t a,uint64_t b)
{(void)m;(void)e;(void)r;(void)i;(void)a;(void)b;return 0;}
static void update(void *ctx,uint32_t id,float dt) {(void)ctx;(void)id;(void)dt;}
static void stage(void *ctx,uint32_t id,uint32_t s) {(void)ctx;(void)id;(void)s;}
static void put(void *p,uint32_t value) {memcpy(p,&value,4);}
static uint32_t get(const void *p) {uint32_t value;memcpy(&value,p,4);return value;}
static uint8_t *row(unsigned i) {return image+0x3773420u+i*0x380u;}
static uint8_t *op(unsigned i) {return image+0x32fef10u+i*0x490u;}
static void table_fixture(void)
{
    memset(image,0,0x4000000);reject_at=0;failed=written=0;
    for(unsigned i=0;i<162;++i){put(row(i),0x10000+i);row(i)[4]=1;put(row(i)+8,2);}
    put(row(62),assassination_entry_id);row(62)[4]=0;
    put(row(21)+8,4);row(21)[0x34]=1;put(row(21)+0x40,assassination_stamp_id);
    memcpy(row(21)+0x378,&(HfRef){UINT64_C(0xbc331844adf0042a)},8);
    put(row(21)+0x50,1);put(row(21)+0x54,1);row(21)[0x350]=0xB6;
    put(row(145)+8,4);put(row(145)+12,1);put(row(145)+16,10);row(145)[0x350]=0xA7;
    for(unsigned i=0;i<5;++i){put(op(i)+8,i==3 ? 2 : 4);put(op(i)+12,1);put(op(i)+16,i==2 ? 8 : 10);
        put(op(i)+0x38,0x10000+i);put(op(i)+0x3c,0x3f800000);
        if(i==4)for(unsigned n=1;n<32;++n){put(op(i)+0x38+n*8,0x20000+n);put(op(i)+0x3c+n*8,0x3f800000);}
    }
    assassination_template_row=21;assassination_entry_row=62;assassination_map_row=145;
    assassination_board_icon=UINT64_C(0x4f84e3fdd9337a38);
    assassination_map_icon=UINT64_C(0x74f27bede4c50e93);
    assassination_title=987;assassination_icon=UINT64_C(0x65f247aa7579309b);assassination_delta=0;assassination_delta_table=0;assassination_published_at=0;
    assassination_row=UINT32_MAX;assassination_installed=false;assassination_records_ready=true;assassination_publication_fault=false;
    assassination_text_original=text;assassination_spawn_original=spawn;assassination_native_spawn_original=native_spawn;
    assassination_update_original=update;assassination_stage_original=stage;assassination_definition_address=0;
    memset(launch_index,0,sizeof launch_index);memset(launch_table,0,sizeof launch_table);
    launch_table[0]=(uintptr_t)launch_index;launch_table[1]=8;
    void *t=launch_table;memcpy(state+0xF12E98,&t,8);
    assert(assassination_make_delta(0));written=0;

}
static void installation(void)
{
    uint8_t rows[162][0x380],lists[5][256];
    for(unsigned mode=1;mode<=3;++mode){table_fixture();memcpy(rows,row(0),sizeof rows);
        for(unsigned i=0;i<5;++i)memcpy(lists[i],op(i)+0x38,256);
        reject_at=(uintptr_t)op(1)+0x38;fail_mode=mode;
        assert(!assassination_install_table());assert(!memcmp(rows,row(0),sizeof rows));
        for(unsigned i=0;i<5;++i)assert(!memcmp(lists[i],op(i)+0x38,256));
    }
    table_fixture();reject_at=(uintptr_t)op(1)+0x38;fail_mode=4;
    assert(!assassination_install_table() && assassination_publication_fault);
    unsigned stopped=written;assert(!assassination_install_table() && written==stopped);
    table_fixture();assassination_map_row=162;assert(!assassination_install_table() && !written);
    table_fixture();DWORD old_protection;
    assert(VirtualProtect(op(1)+0x38,256,PAGE_READONLY,&old_protection));
    assert(!writable_record(op(1)+0x38,256)); /* old installer refused this valid SDK write */
    assert(assassination_install_table() && written);
    MEMORY_BASIC_INFORMATION page;assert(VirtualQuery(op(1)+0x38,&page,sizeof page) && page.Protect==PAGE_READONLY);
    assert(VirtualProtect(op(1)+0x38,256,old_protection,&old_protection));
    table_fixture();assert(VirtualProtect(row(62),0x380,PAGE_READONLY,&old_protection));
    assert(!writable_record(row(62),0x380) && assassination_install_table());
    assert(VirtualQuery(row(62),&page,sizeof page) && page.Protect==PAGE_READONLY);
    assert(VirtualProtect(row(62),0x380,old_protection,&old_protection));
    table_fixture();put(row(62),0xBAD);assert(!assassination_install_table() && !written);
    table_fixture();put(row(21)+0x40,0xBAD);assert(!assassination_install_table() && !written);
    table_fixture();memcpy(rows,row(0),sizeof rows);for(unsigned i=0;i<5;++i)memcpy(lists[i],op(i)+0x38,256);
    assert(assassination_install_table() && assassination_row==62);
    assert(!memcmp(row(62)+0x378,&assassination_map_icon,8));
    assert(!memcmp(row(21)+0x378,&(HfRef){UINT64_C(0xbc331844adf0042a)},8));
    assert(memcmp(row(62)+0x378,row(21)+0x378,8));
    assert(memcmp(row(62)+0x378,&assassination_board_icon,8));
    assert(memcmp(row(62)+0x378,&assassination_icon,8));
    assert(get(row(62)+12)==10 && get(row(62)+16)==10 && get(row(62)+8)==4);
    assert(get(row(62)+0x40)==assassination_stamp_id && get(row(62)+0x50)==1 && get(row(62)+0x54)==1);
    for(unsigned i=0;i<162;++i)if(i!=62)assert(!memcmp(rows[i],row(i),0x380));
    for(unsigned i=0;i<5;++i){if(i<2){assert(get(op(i)+0x38)==assassination_entry_id);assert(!memcmp(lists[i],op(i)+0x40,248));}
        else assert(!memcmp(lists[i],op(i)+0x38,256));}
    uint8_t published[2][256];for(unsigned i=0;i<2;++i)memcpy(published[i],op(i)+0x38,256);
    assassination_installed=true;assert(assassination_install_table());
    for(unsigned i=0;i<2;++i)assert(!memcmp(published[i],op(i)+0x38,256));
}
static void delta_copy(void)
{
    uint64_t table[10],index[8][2]={{0}};const uint64_t donor=UINT64_C(0x857C2CD17F827849);
    uint32_t delta[]={2,0},components[]={8,0,1,212,1,2},members[]={32,1,0,116,4,4,132,4,8};
    uint8_t data[12]={1};float old_time=1200,patrol=.4f;memcpy(data+4,&old_time,4);memcpy(data+8,&patrol,4);
    index[donor%8][0]=donor;
    uint64_t original[]={ (uintptr_t)index,8,(uintptr_t)delta,1,(uintptr_t)components,2,(uintptr_t)members,3,(uintptr_t)data,12 };
    memcpy(table,original,sizeof table);void *t=table;memcpy(state+0xF12E98,&t,8);assassination_delta=0;
    assert(assassination_make_delta(donor));assert(assassination_delta && table[3]==2 && table[5]==4 && table[7]==5);
    assert(!memcmp((void *)(uintptr_t)table[2],delta,sizeof delta) && !memcmp((void *)(uintptr_t)table[4],components,sizeof components));
    assert(!memcmp((void *)(uintptr_t)table[6],members,sizeof members) && !memcmp((void *)(uintptr_t)table[8],data,sizeof data));
    uint32_t *new_delta=(void *)(uintptr_t)(table[2]+8),*new_parts=(void *)(uintptr_t)(table[4]+24);
    assert(new_delta[0]==2 && new_delta[1]==2 && new_parts[0]==8 && new_parts[3]==212 && new_parts[5]==2);
    uint32_t *fields=(void *)(uintptr_t)(table[6]+12*new_parts[4]);float copied=0,seconds=0;
    assert(fields[0]==132 && fields[1]==4 && fields[3]==116 && fields[4]==4);
    memcpy(&copied,(void *)(uintptr_t)(table[8]+fields[2]),4);memcpy(&seconds,(void *)(uintptr_t)(table[8]+fields[5]),4);
    assert(copied==patrol && seconds==1500 && old_time==1200);
    unsigned before=written;assert(assassination_make_delta(donor) && written==before);
    /* Same hash without a matching owned record is a conflict, never adopted. */
    assassination_delta_table=0;assert(!assassination_make_delta(donor) && written==before);
}
static void delta_failures(void)
{
    const HfRef custom=resource_hash("codex/ring_warden/mission/assassination_1500");
    for (unsigned field=0;field<5;++field) for (unsigned mode=1;mode<=3;++mode) {
        table_fixture();
        memset(launch_table,0,sizeof launch_table);memset(launch_index,0,sizeof launch_index);
        launch_table[0]=(uintptr_t)launch_index;launch_table[1]=8;
        /* A vacant slot can carry a nonzero unused value: restore it exactly. */
        launch_index[custom%8][1]=1234;
        uint64_t before[10];memcpy(before,launch_table,sizeof before);
        reject_at=field==4 ? (uintptr_t)&launch_index[custom%8] : (uintptr_t)launch_table+16u+16u*field;
        fail_mode=mode;failed=written=0;
        assert(!assassination_make_delta(0));
        assert(!memcmp(before,launch_table,sizeof before) && !launch_index[custom%8][0] && launch_index[custom%8][1]==1234);
        assert(!assassination_publication_fault);
        reject_at=0;assert(assassination_make_delta(0));
        unsigned count=written;assert(assassination_make_delta(0) && count==written);
    }
    table_fixture();memset(launch_table+2,0,8*sizeof(uint64_t));memset(launch_index,0,sizeof launch_index);
    reject_at=(uintptr_t)launch_table+64;fail_mode=4;failed=0;
    assert(!assassination_make_delta(0) && assassination_publication_fault);
    unsigned count=written;assert(!assassination_install_table() && count==written);
    table_fixture();memset(launch_table+2,0,8*sizeof(uint64_t));memset(launch_index,0,sizeof launch_index);
    const size_t retained=assassination_delta_retained;assassination_delta_retained=128u*1024u*1024u;
    assert(!assassination_make_delta(0) && !written);assassination_delta_retained=retained;
}
static void registration_retry(void)
{
    table_fixture();uint8_t native[0x380];memcpy(native,row(62),sizeof native);
    assert(assassination_install_table());assassination_installed=true;
    unsigned count=written;assert(assassination_install_table() && count==written);
    /* Entities reloaded their row and launch manager but not the operation
     * lists. Repair the missing registration without prepending duplicates. */
    memcpy(row(62),native,sizeof native);memset(launch_table+2,0,8*sizeof(uint64_t));memset(launch_index,0,sizeof launch_index);
    assert(assassination_install_table());
    for (unsigned i=0;i<2;++i) {
        unsigned copies=0;for (unsigned n=0;n<32;++n)copies+=get(op(i)+0x38+8*n)==assassination_entry_id;
        assert(copies==1 && get(op(i)+0x40)==0x10000+i);
    }
    count=written;row(62)[0x350]^=1;assert(!assassination_install_table() && count==written);
    table_fixture();assert(assassination_install_table());assassination_installed=true;
    /* A full list already containing the mission is also idempotent. */
    put(op(4)+0x38+16,assassination_entry_id);uint8_t full[256];memcpy(full,op(4)+0x38,256);
    assert(assassination_install_table() && !memcmp(full,op(4)+0x38,256));
    /* Readonly delta descriptors/index use the same protection-aware SDK.
     * Separate pages avoid changing protections of the fixture's globals. */
    table_fixture();
    uint64_t *protected_table=VirtualAlloc(NULL,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(protected_table);uint64_t *protected_index=protected_table+512;
    protected_table[0]=(uintptr_t)protected_index;protected_table[1]=8;
    void *t=protected_table;memcpy(state+0xF12E98,&t,8);DWORD old;
    assert(VirtualProtect(protected_table,8192,PAGE_READONLY,&old));
    assert(assassination_make_delta(0));MEMORY_BASIC_INFORMATION page;
    assert(VirtualQuery(protected_table,&page,sizeof page) && page.Protect==PAGE_READONLY);
    assert(VirtualQuery(protected_index,&page,sizeof page) && page.Protect==PAGE_READONLY);
    VirtualFree(protected_table,0,MEM_RELEASE);
    table_fixture();
    assert(VirtualProtect(op(1)+0x38,256,PAGE_GUARD|PAGE_READWRITE,&old));
    assert(!assassination_native_table_span((uintptr_t)op(1)+0x38,256));
    assert(VirtualProtect(op(1)+0x38,256,old,&old));
    assert(!assassination_native_table_span((uintptr_t)image+0x2000,256));
}

static uint8_t availability(const uint8_t *r,uint32_t a,uint32_t b,uint32_t c,uint8_t d)
{(void)r;(void)a;(void)b;(void)c;(void)d;return 0;}
static uint8_t eligibility(void *ctx,uint32_t a,uint32_t b,uint32_t c,const uint8_t *r,uint32_t faction,uint32_t level,uint8_t kind,void *map)
{(void)ctx;(void)a;(void)b;(void)c;(void)r;return faction==4 && level==10 && kind==1 && map!=NULL;}
/* The fixture uses the real three rendering adapters with small SDK stand-ins.
 * The production character, registry and hunt completion code are unchanged. */
static uint32_t ui_game_state=HF_STATE_SHIP,shown_label;
static unsigned ready_mask,ui_slots,ui_refresh,native_sprites,native_images,native_bases;
static HfRef last_frame,slot_texture,last_native_resource,last_base;
static unsigned ui_queries;
static uint32_t fake_ui_state(HfMod *mod) {(void)mod;return ui_game_state;}
static uint8_t ui_available(uint64_t kind,HfRef key)
{
    ++ui_queries;
    assert(key==assassination_icon || key==assassination_board_icon);
    assert(kind==UINT64_C(0xcd4238c6a0c69e32) || kind==MATERIAL_RESOURCE_TYPE);
    return !!(ready_mask & (kind==MATERIAL_RESOURCE_TYPE ? 2u : 1u));
}
static void fake_sprite(void *element,HfRef sprite,uint8_t zero)
{
    assert(element && !zero && sprite!=assassination_icon && sprite!=assassination_board_icon);
    ++native_sprites;last_frame=sprite;memcpy((uint8_t *)element+0x148,&sprite,8);
}
static bool valid_frame(HfRef key) {return !assassination_private_icon(key) || key==assassination_map_icon;}
static void fake_image(void *element,HfRef resource)
{assert(element && valid_frame(resource));last_native_resource=resource;++native_images;}
static void fake_base(void *element,HfRef base,HfRef resource,uint8_t zero)
{assert(element && valid_frame(base) && valid_frame(resource) && !zero);
 last_native_resource=resource;last_base=base;++native_bases;}
static void fake_slot(void *element,uint32_t slot,HfRef key,uint8_t sprite,uint8_t zero)
{
    assert(element && slot==0x3AA8B87Eu && !sprite && !zero && ready_mask==3);
    ++ui_slots;slot_texture=key;
}
static void fake_uv(uint8_t *element)
{
    const float full[4]={0,0,1,1};
    assert(element && !memcmp(element+0x150,&slot_texture,8));
    assert(!memcmp(element+0x134,full,16));++ui_refresh;
}
static void fake_label(void *element,uint32_t id) {assert(element);shown_label=id;}
static void fake_mission_card(void *element,uint64_t unused,const uint8_t *desc)
{
    (void)unused;const bool selected=desc[0x1A]==62;
    assert(assassination_card_scope==selected && assassination_other_card!=selected);
    assert(assassination_ui_text_id(ACTION_KEY)==(selected ? test_action_id() : ACTION_KEY));
    assert(assassination_definition_enabled==selected);
    HfRef exposed=0;memcpy(&exposed,(void *)(assassination_definition_address+0x40),8);
    assert(exposed==(selected?assassination_map_icon:UINT64_C(0xc5643a851d1c1c85)));
    const unsigned before=ui_slots;
    assassination_sprite(element,exposed,0);
    assert(ui_slots==before+(unsigned)selected);
    if (selected) {
        uint8_t neighbour[0x30]={0};neighbour[0x1A]=21;
        mission_card(element,0,neighbour);
        assert(assassination_card_scope && !assassination_other_card && assassination_definition_enabled);
        assert(!memcmp((void *)(assassination_definition_address+0x40),&assassination_map_icon,8));
        assert(assassination_ui_text_id(ACTION_KEY)==test_action_id());
    }
}
static void check_rc38_ui(void)
{
    uint8_t widget[0x170]={0};const float crop[4]={.1f,.2f,.7f,.6f},full[4]={0,0,1,1};
    const HfRef stock=UINT64_C(0xc5643a851d1c1c85),aux=UINT64_C(0x46821e7f917d8195);
    memcpy(assassination_definition_original+0x48,&aux,8);
    assassination_ui_text_original[0]=fake_label;assassination_ui_text_original[1]=fake_label;
    assert(assassination_ui_text_id(ACTION_KEY)==test_action_id());
    assert(!strcmp((const char *)assassination_text(ACTION_KEY),"击杀帕秋莉"));
    assert(assassination_ui_text_id(103)==test_action_id() && assassination_ui_text_id(104)==104);
    assert(assassination_ui_text_id(105)==105 && assassination_ui_text_id(106)==106);
    assassination_ui_text0(widget,ACTION_KEY);assert(shown_label==test_action_id());
    missing_label=true;
    assassination_ui_text1(widget,ACTION_KEY);assert(shown_label==ACTION_KEY);
    assert(assassination_text(ACTION_KEY)==text(ACTION_KEY));
    missing_label=false;assassination_ui_text1(widget,ACTION_KEY);assert(shown_label==test_action_id());
    assassination_selected=21;
    assert(assassination_ui_text_id(ACTION_KEY)==ACTION_KEY && assassination_ui_text_id(103)==103);
    assert(assassination_text(ACTION_KEY)==text(ACTION_KEY));
    puts("PASS rc38 action: 5fec058a, localized fallback, both UI setters, EngineText, late labels, locate and other tasks");
    mission_sprite_original=fake_sprite;mission_image_original=fake_image;mission_base_original=fake_base;
    mission_image_slot=fake_slot;mission_image_uv=fake_uv;can_get_resource=ui_available;
    assert(assassination_board_icon && assassination_board_icon!=assassination_icon);
    assert(!custom_ui_image(stock) && !custom_ui_image(aux) && !custom_ui_image(0));
    memcpy(widget+0x114,crop,16);
    /* The original failure: rendering the holo marker after selecting the
     * custom mission must never bind a bare texture as a sprite. */
    memcpy(widget+0x134,crop,16);
    const HfRef cached=UINT64_C(0xbf345def12349888);
    memcpy(widget+0x150,&cached,8);
    uint8_t definition[0xa0];memcpy(definition,assassination_definition_original,sizeof definition);
    assassination_definition_address=(uintptr_t)definition;assassination_definition_enabled=false;
    for(unsigned n=0;n<4;n++) {
        assert(assassination_enable_definition(!(n%2)));
        assert(!memcmp(definition,assassination_definition_original,0x34));
        assert(!memcmp(definition+0x48,assassination_definition_original+0x48,sizeof definition-0x48));
        assert(!memcmp(definition+0x40,(n%2)?&stock:&assassination_map_icon,8));
        if(n%2)assert(!memcmp(definition,assassination_definition_original,sizeof definition));
    }
    puts("PASS Model.3 only active objective +0x40 uses the gem; disable restores stock bytes including alternate media");
    const HfRef gem=assassination_map_icon,base_frame=UINT64_C(0x9448536c2d6ae780);
    /* All three normal setters must take the same new atlas key. Neither
     * card texture availability nor selection timing should corrupt a map. */
    const unsigned stages[]={HF_STATE_SHIP,HF_STATE_PREPARE_MISSION,HF_STATE_PREPARE_SHIP};
    for(unsigned j=0;j<3;j++)for(unsigned m=0;m<3;m++){
        ui_game_state=stages[j];
        assassination_selected=m==0?UINT32_MAX:m==1?21:62;
        const HfRef expected=m==2 ? gem : stock;
        for(ready_mask=0;ready_mask<=3;ready_mask++){
            const unsigned old_s=native_sprites,old_i=native_images,old_b=native_bases,queries=ui_queries;
            assassination_sprite(widget,stock,0);
            assert(last_frame==expected);
            assassination_image(widget,stock);
            assert(last_native_resource==expected);
            assassination_base_image(widget,base_frame,stock,0);
            assert(last_base==base_frame && last_native_resource==expected);
            assassination_image(widget,aux);
            assert(last_native_resource==aux);
            assassination_sprite(widget,assassination_board_icon,0);
            assert(last_frame==expected);
            assassination_image(widget,assassination_icon);
            assert(last_native_resource==expected);
            assassination_base_image(widget,assassination_board_icon,assassination_icon,0);
            assert(last_base==expected && last_native_resource==expected);
            assassination_sprite(widget,gem,0);assert(last_frame==gem);
            assassination_image(widget,gem);assert(last_native_resource==gem);
            assassination_base_image(widget,base_frame,gem,0);
            assert(last_base==base_frame && last_native_resource==gem);
            assassination_image(widget,UINT64_C(0xb00cde));
            assert(last_native_resource==UINT64_C(0xb00cde));
            assert(native_sprites==old_s+3 && native_images==old_i+5 && native_bases==old_b+3);
            assert(!ui_slots && !ui_refresh && ui_queries==queries && !memcmp(widget+0x150,&cached,8));
            assert(!memcmp(widget+0x134,crop,16) && !memcmp(widget+0x114,crop,16));
        }
    }
    assassination_publication_fault=true;
    assassination_sprite(widget,gem,0);assert(last_frame==stock);
    assassination_publication_fault=false;
    assassination_other_card=true;
    assassination_sprite(widget,gem,0);assert(last_frame==stock);
    assassination_other_card=false;
    puts("PASS Model.3 36 native map state combinations, private planet sprite before selection, selected deployment gem, original frame/UV, no loose texture bind");
    native_sprites=native_images=native_bases=0;
    ui_game_state=HF_STATE_SHIP;
    assassination_selected=62;
    assassination_card_scope=true;
    for (ready_mask=0;ready_mask<=2;++ready_mask) {
        assassination_sprite(widget,stock,0);
        assert(!ui_slots && !ui_refresh && last_frame==stock);
    }
    assassination_sprite(widget,stock,0);
    assert(native_sprites==4 && ui_slots==1 && ui_refresh==1 && last_frame==stock);
    assert(slot_texture==assassination_board_icon && !memcmp(widget+0x114,crop,16));
    assassination_image(widget,aux);
    assert(ui_slots==2 && !native_images && slot_texture==assassination_board_icon);
    assassination_base_image(widget,0x1234,assassination_icon,0);
    assert(ui_slots==3 && last_frame==0x1234 && slot_texture==assassination_board_icon);
    assert(!memcmp(widget+0x114,crop,16));
    assassination_image(widget,0xBEEFu);assassination_base_image(widget,0x1234,0xBEEFu,0);
    assert(native_images==1 && native_bases==1 && ui_slots==3);
    /* The custom slot must remain untouched on a failed widget update. */
    uint8_t saved[sizeof widget];memcpy(saved,widget,sizeof saved);
    reject_at=(uintptr_t)widget+0x134;fail_mode=3;failed=0;
    assassination_base_image(widget,0x1234,assassination_board_icon,0);
    assert(ui_slots==3 && !memcmp(widget,saved,sizeof saved));
    const unsigned sprite_count=native_sprites;
    reject_at=(uintptr_t)widget+0x150;failed=0;
    assassination_base_image(widget,0x1234,assassination_board_icon,0);
    assert(ui_slots==4 && ui_refresh==4 && native_sprites==sprite_count+2 && !memcmp(widget,saved,sizeof saved));
    reject_at=0;failed=fail_mode=0;
    puts("PASS Model.3 scoped card, three APIs, preserve crop, stock fallback, material and texture gating");
    assassination_card_scope=false;
    ui_game_state=HF_STATE_MISSION;
    assassination_base_image(widget,0x1234,stock,0);
    assert(ui_slots==5 && last_frame==0x1234 && slot_texture==assassination_icon && !memcmp(widget+0x114,full,16));
    assassination_image(widget,gem);
    assert(ui_slots==6 && slot_texture==assassination_icon && ui_refresh==6);
    ui_game_state=HF_STATE_SHIP;runtime_core_ready=true;mission_card_original=fake_mission_card;
    uint8_t desc[0x30]={0};desc[0x1A]=21;
    mission_card(widget,0,desc);assert(ui_slots==6 && !assassination_other_card && !assassination_card_scope);
    assassination_selected=21;desc[0x1A]=62;
    mission_card(widget,0,desc);
    assert(!assassination_card_scope && !assassination_other_card && ui_slots==7 && slot_texture==assassination_board_icon);
    assert(assassination_ui_text_id(ACTION_KEY)==ACTION_KEY && !custom_ui_image(stock));
    assert(!assassination_definition_enabled && !memcmp(definition,assassination_definition_original,sizeof definition));
    assassination_selected=62;assert(assassination_enable_definition(true));
    desc[0x1A]=21;mission_card(widget,0,desc);
    assert(assassination_definition_enabled && !memcmp(definition+0x40,&gem,8));
    assert(assassination_enable_definition(false));
    assert(!memcmp(definition,assassination_definition_original,sizeof definition));
    puts("PASS rc38 card: correct frame, neighbour isolation and nested scope restoration, distinct in-mission red mask");
}
static void ui(void)
{
    table_fixture();assassination_installed=true;assassination_selected=assassination_row=62;
    assassination_availability_original=availability;assassination_eligibility_original=eligibility;
    assert(assassination_availability(row(62),1,2,3,1)==1 && assassination_availability(row(21),1,2,3,1)==0);
    assert(assassination_eligibility(NULL,1,2,3,row(62),4,10,1,row(62))==1);
    assert(!assassination_eligibility(NULL,1,2,3,row(62),2,10,1,row(62)) && !assassination_eligibility(NULL,1,2,3,row(62),4,9,1,row(62)));
    assassination_publication_fault=true;
    assert(!assassination_availability(row(62),1,2,3,1) && !assassination_eligibility(NULL,1,2,3,row(62),4,10,1,row(62)));
    assassination_publication_fault=false;
    assassination_text_hook_original=text;
    assert(assassination_ui_text_id(100)==100);
    assert(assassination_ui_text_id(101)==((uint32_t)(resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u));
    assert(assassination_ui_text_id(102)==((uint32_t)(resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u));
    assassination_selected=21;assert(assassination_ui_text_id(101)==101);
    assassination_selected=62;assassination_definition_address=(uintptr_t)row(62);
    assert(assassination_text(100)==text(100));
    assert(assassination_text(101)==text((uint32_t)(resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u));
    uint8_t preview[0x130]={0};const HfRef stock=UINT64_C(0xc5643a851d1c1c85);
    memcpy(assassination_definition_original+0x40,&stock,8);memcpy(preview+0x118,&stock,8);put(preview+0x110,777);preview[0x124]=1;
    assassination_fix_preview(preview);assert(get(preview+0x110)==((uint32_t)(resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u) && preview[0x124]==1);
    assert(!memcmp(preview+0x118,&assassination_map_icon,8));
    const HfRef alt=UINT64_C(0x46821e7f917d8195);
    memcpy(assassination_definition_original+0x48,&alt,8);
    memcpy(preview+0x118,&alt,8);assassination_fix_preview(preview);
    assert(!memcmp(preview+0x118,&alt,8));
    memcpy(preview+0x118,&assassination_board_icon,8);assassination_fix_preview(preview);
    assert(!memcmp(preview+0x118,&assassination_map_icon,8));
    memcpy(preview+0x118,&assassination_icon,8);assassination_fix_preview(preview);
    assert(!memcmp(preview+0x118,&assassination_map_icon,8));
    memcpy(preview+0x118,&stock,8);assassination_selected=21;assassination_fix_preview(preview);
    assert(!memcmp(preview+0x118,&stock,8));assassination_selected=62;
    put(preview+0x110,888);memcpy(preview+0x118,&(HfRef){0xDEAD},8);uint8_t before[sizeof preview];memcpy(before,preview,sizeof before);
    assassination_fix_preview(preview);assert(!memcmp(before,preview,sizeof before));
    check_rc38_ui();
}
int main(void)
{
    HfApi mock={.size=sizeof mock,.game_state=fake_ui_state,.version=20,.read=memory_read,.write=memory_write,.module_base=module_base,.global=global,.resource_hash=resource_hash,.log=logger};
    const HfApi *ptr=&mock;api=&mock;owner=(HfMod *)&ptr;
    image=VirtualAlloc(NULL,0x4000000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);state=calloc(1,0xF13000);state_cell=state;assert(image && state);
    installation();delta_copy();delta_failures();registration_retry();ui();VirtualFree(image,0,MEM_RELEASE);free(state);
    puts("PASS: production native mission readonly SDK writes/protection restore; row/list and delta descriptor/index failure/partial/silent-write rollback; retry budget; reload/idempotence/conflict guards; donor/faction/N10/full-list isolation; repeat installation; inherited private 1500s delta retains patrol and other components; locate/eliminate/summary UI scope and preview ownership");return 0;
}
