/* Native assassination mission, build 25480438. */
static uint32_t assassination_title;
static HfRef assassination_objective_resource;
/* The normal stamp and behaviour must keep their original network record.
 * Redirect only the target spawned by behaviour 412 in this mission. */
static const uint32_t assassination_stamp_id=0x690BD9FCu; /* Objective_il_assassinate_tripod, verified in live table row 86 */
static const HfEntityDef assassination_objective_definition={
    .size=sizeof(HfEntityDef),.name="codex/ring_warden/objective/kill_patchouli",
    .base=UINT64_C(0x52B7F9E280503F1D),
    .title="斩首邪能术士首领",
    .description="击杀帕秋莉",
};
static const HfEntityDef assassination_briefing_definition={
    .size=sizeof(HfEntityDef),.name=PW_BRIEFING_NAME,
    .base=UINT64_C(0x52B7F9E280503F1D),
    .title="击败帕秋莉",
    .designation=pw_alert_events[PW_NEAR_PATCHOULI].label,
    .description="超级地球情报部门已定位邪能恐怖分子教官兼首领帕秋莉。目标藏身于此地的光能族巨石附近，并持续训练威胁殖民地安全的武装人员。前往目标区域执行斩首，消灭目标后撤离。",
};
static uintptr_t assassination_definition_address;
static uint8_t assassination_definition_original[0xa0];
static bool assassination_definition_enabled;
/* Map markers use a real 256x256 atlas entry and a matching BC3 image + material.
 * The independent card and red-channel battle HUD must not be used as map sprites. */
static HfRef assassination_icon,assassination_board_icon,assassination_map_icon;
static HfFn_SetImageSprite mission_sprite_original;
static HfFn_SetImageSpriteOrTexture mission_image_original;
static HfFn_SetImageWithBase mission_base_original;
static HfFn_SetElementResourceSlot mission_image_slot;
static HfFn_UpdateImageUv mission_image_uv;
static _Thread_local bool assassination_card_scope,assassination_other_card;
static _Thread_local unsigned assassination_generation_scope;
static HfFn_GenerateMissionStampList assassination_stamps_original;
static HfFn_GenerateObjectiveLocations assassination_places_original;
static HfFn_RequestEntitySpawn assassination_spawn_original;
static HfFn_SpawnEntity assassination_native_spawn_original;
static HfFn_BehaviourUpdate assassination_update_original;
static HfFn_BehaviourStage assassination_stage_original;
static HfFn_EngineText assassination_text_original;
static HfFn_EngineText assassination_text_hook_original;
static uint32_t assassination_row=UINT32_MAX, assassination_selected=UINT32_MAX;
static bool assassination_installed, assassination_records_ready, assassination_complete;
static bool assassination_publication_fault;
/* Objective completion is deferred out of kill/finale callbacks.  The native
 * behaviour owns its context and may tear it down re-entrantly while a death
 * is being delivered; calling stage 2 from that callback was the last unsafe
 * operation before the standalone crash. */
static bool assassination_complete_pending;
static _Thread_local bool hunt_submitting;
#if PATCHOULI_PLAYER
static bool hunt_stage_submitted;
#else
static bool hunt_stage_submitted,hunt_stage_reported;
#endif
#if !PATCHOULI_PLAYER
static ULONGLONG hunt_confirmation_due;
#endif
static uint32_t assassination_complete_victim;
static uint32_t assassination_run_generation,assassination_pending_generation,assassination_pending_marker;
static ULONGLONG assassination_retry;
#if !PATCHOULI_PLAYER
static bool assassination_layout_logged;
#endif
static uint32_t assassination_template_row, assassination_map_row, assassination_donor_level;
static uint32_t assassination_entry_row=UINT32_MAX;
/* This entry was actually offered on the user's N10 board in r1/r2.
 * Its ID is only the board identity; objective and entity use Illuminate/Boss IDs. */
static const uint32_t assassination_entry_id=0x5E794ECFu;
typedef uint8_t (*AssassinationAvailability)(const uint8_t *,uint32_t,uint32_t,uint32_t,uint8_t);
typedef uint8_t (*AssassinationEligibility)(void *,uint32_t,uint32_t,uint32_t,const uint8_t *,uint32_t,uint32_t,uint8_t,void *);
static AssassinationAvailability assassination_availability_original;
static AssassinationEligibility assassination_eligibility_original;
static HfRef assassination_stock_target;
static size_t assassination_target_offset=0x998;
static uint32_t assassination_spawned_target;
static uintptr_t assassination_objective_record(HfRef resource);
static uint32_t assassination_marker;
static float assassination_anchor[3];
static bool assassination_anchor_ready,assassination_target_requested,assassination_target_bound;
typedef void (*AssassinationAddTarget)(void *,void *,uint32_t,uint8_t,uint8_t);
static AssassinationAddTarget assassination_add_target;
static _Thread_local unsigned assassination_target_scope;
static _Alignas(16) uint8_t assassination_monolith_context[0x8a0];
static bool assassination_monolith_requested;
static void assassination_place_monolith(void *spawn)
{
    if (!spawn || assassination_monolith_requested || !assassination_spawn_original) return;
    _Alignas(16) uint8_t info[0x58];
    if (!read_value(spawn,0,info,sizeof info)) return;
    /* RequestEntitySpawn's pose starts at +8. The target remains beside its authored marker. */
    float x;
    memcpy(&x,info+0x38,4);
    x-=11.0f;
    memcpy(info+0x38,&x,4);
    void *context=assassination_monolith_context;
    memcpy(info+0x48,&context,sizeof context);
    uint32_t result=0;
    assassination_spawn_original(&result,HF_ENTITY_MONOLITH,info);
    if (result && result!=INVALID_ENTITY) {
        assassination_monolith_requested=true;
        PW_LOG(api, owner,"[ASSASSINATION] Monolith %08x requested beside native hunt target",result);
    }
}
#include "native_mission_write.h"
#include "native_mission_delta.h"

static bool native_assassination_active(void)
{
    return assassination_installed && assassination_row!=UINT32_MAX &&
        !assassination_publication_fault && assassination_selected==assassination_row;
}

#include "native_hunt_filter.h"
#include "native_hunt_target.h"

static uint8_t assassination_availability(const uint8_t *row,uint32_t area,uint32_t variant,uint32_t operation,uint8_t dynamic)
{
    const uint8_t result=assassination_availability_original(row,area,variant,operation,dynamic);
    uint32_t id=0;
    if (assassination_publication_fault && read_value(row,0,&id,4) && id==assassination_entry_id) return 0;
    if (!assassination_installed || !read_value(row,0,&id,4) || id!=assassination_entry_id) return result;
    /* Custom entry availability belongs to this mod; outer native checks still
     * enforce faction, N10, mission kind and map compatibility. */
#if !PATCHOULI_PLAYER
    static unsigned seen;
    if (seen++<12) PW_LOG(api, owner,"[AS-BOARD-ENABLE] id=%08x native=%u custom=1 operation=%08x",id,result,operation);
#endif
    return 1;
}

static uint8_t assassination_eligibility(void *ctx,uint32_t area,uint32_t variant,uint32_t operation,
    const uint8_t *row,uint32_t faction,uint32_t level,uint8_t kind,void *map)
{
    const uint8_t result=assassination_eligibility_original(ctx,area,variant,operation,row,faction,level,kind,map);
    uint32_t id=0;
    if (assassination_publication_fault && read_value(row,0,&id,4) && id==assassination_entry_id) return 0;
#if !PATCHOULI_PLAYER
    static unsigned seen;
    if (assassination_installed && level==10 && seen<32 && read_value(row,0,&id,4) && id==assassination_entry_id) {
        ++seen;PW_LOG(api, owner,"[AS-BOARD-FILTER] id=%08x faction=%u level=%u kind=%u eligible=%u map=%u",id,faction,level,kind,result,map!=NULL);
    }
#endif
    return result;
}

/* A neighbouring card can be drawn while our mission is still selected. */
static bool assassination_ui_active(void)
{
    return !assassination_other_card && (assassination_card_scope || native_assassination_active());
}

static bool assassination_private_icon(HfRef key)
{
    return key && (key==assassination_icon || key==assassination_board_icon || key==assassination_map_icon);
}
static HfRef assassination_fallback_icon(void)
{
    HfRef resource=0;memcpy(&resource,assassination_definition_original+0x40,8);
    return assassination_private_icon(resource) ? 0 : resource;
}
static bool assassination_stock_icon(HfRef resource)
{
    /* +0x40 is the actual objective sprite, read by the native map and card.
     * This icon belongs only to the native Illuminate hunt used by this mod. */
    if (!resource || !assassination_definition_address) return false;
    /* Some UI paths request the alternate presentation resource at +0x48.
     * Remap it only when an image API actually receives that resource. */
    for (unsigned at=0x40;at<=0x48;at+=8) {
        HfRef stock;memcpy(&stock,assassination_definition_original+at,8);
        if (stock && resource==stock) return true;
    }
    return false;
}

typedef void (*AssassinationPreviewCache)(void *);
static AssassinationPreviewCache assassination_preview_original[2];
static void assassination_fix_preview(void *cache)
{
    if (!assassination_installed || assassination_publication_fault || !assassination_ui_active()) return;
    uint32_t title;HfRef icon;
    if (!read_value(cache,0x110,&title,4) || !read_value(cache,0x118,&icon,8)) return;
    bool belongs=assassination_stock_icon(icon) || assassination_private_icon(icon);
    for (unsigned at=0x34;at<=0x3C;at+=4) {
        uint32_t original;memcpy(&original,assassination_definition_original+at,4);
        belongs|=original && original==title;
    }
    if (!belongs) return;
    const uint32_t own=(uint32_t)(api->resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u;
    api->write((uintptr_t)cache+0x110,&own,4);
    /* +0x48 on this build is not a sprite. Leave alternate media and
     * unrelated previews intact. Only repair a missing, stock or stale icon. */
    if (assassination_map_icon && icon!=assassination_map_icon &&
        (!icon || icon==assassination_fallback_icon() || assassination_private_icon(icon)))
        api->write((uintptr_t)cache+0x118,&assassination_map_icon,8);
}
static void assassination_preview0(void *cache) {assassination_preview_original[0](cache);assassination_fix_preview(cache);}
static void assassination_preview1(void *cache) {assassination_preview_original[1](cache);assassination_fix_preview(cache);}

#if !PATCHOULI_PLAYER
static void assassination_probe_text(const char *where,uint32_t id,const uint8_t *text)
{
    if (!text) return;
    if (!assassination_ui_active()) return;
    char value[192]={0};
    for (unsigned i=0;i<sizeof value-1;++i) {
        if (api->read((uintptr_t)text+i,value+i,1)) break;
        if (!value[i]) break;
    }
    if (!strstr(value,"猎杀") && !strstr(value,"Harvester") && !strstr(value,"消灭") &&
        !strstr(value,"击杀") && !strstr(value,"摧毁") && !strstr(value,"Eliminate") &&
        !strstr(value,"Destroy") && !strstr(value,"Kill")) return;
    static uint32_t seen[64]; static unsigned count;
    for (unsigned i=0;i<count;++i) if (seen[i]==id) return;
    if (count>=sizeof seen/sizeof seen[0]) return;
    seen[count++]=id;
    PW_LOG(api, owner,"[AS-TEXT-HIT] %s id=%08x %s",where,id,value);
}
#endif

static uint32_t assassination_ui_text_id(uint32_t id);
static const uint8_t *assassination_text(uint32_t id)
{
    const uint8_t *result=assassination_text_hook_original(id);
    if (pw_is_alert_text(id) || !assassination_ui_active() || !result) return result;
#if !PATCHOULI_PLAYER
    assassination_probe_text("text",id,result);
#endif
    for (unsigned at=0x34;at<=0x3C;at+=4) {
        uint32_t native_id;memcpy(&native_id,assassination_definition_original+at,4);
        if (native_id && id==native_id) {
            const uint32_t own=(uint32_t)(api->resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u;
            const uint8_t *text=assassination_text_hook_original(own);
            return text ? text : result;
        }
    }
    const uint32_t summary=(uint32_t)(api->resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u;
    const uint32_t mapped=assassination_ui_text_id(id);
    if (mapped!=id) {
        const uint8_t *text=assassination_text_hook_original(mapped);
        return text ? text : result;
    }
    if (id==summary && !assassination_card_scope && api->game_state &&
        (api->game_state(owner)==HF_STATE_SHIP || api->game_state(owner)==HF_STATE_PREPARE_SHIP)) {
        const uint32_t brief=(uint32_t)(api->resource_hash("codex/ring_warden/objective/briefing#text")>>32)^3u;
        const uint8_t *long_text=assassination_text_hook_original(brief);
        return long_text ? long_text : result;
    }
    bool belongs=false;
    for (unsigned i=4;i+4<=0x98;i+=4) {
        uint32_t value;
        memcpy(&value,assassination_definition_original+i,4);
        belongs|=id==value;
    }
    if (!belongs) return result;
    char text[256]={0};
    if (api->read((uintptr_t)result,text,sizeof text-1)) return result;
    if (strstr(text,"Charger") || strstr(text,"CHARGER") || strstr(text,"强袭虫"))
        return (const uint8_t *)"消灭隐藏在此地的邪能恐怖分子头目";
    return result;
}

static HfFn_SetElementText assassination_ui_text_original[2];
static uint32_t assassination_ui_text_id(uint32_t id)
{
    if (pw_is_alert_text(id) || !assassination_ui_active() || !assassination_text_hook_original) return id;
    /* Build 25480438: the in-progress 0/1 action has a separate localized key.
     * Resolve it before the generic title heuristic and never cache a miss. */
    if (id==UINT32_C(0x5fec058a)) {
        const uint32_t action=(uint32_t)(api->resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u;
        const uint8_t *label=assassination_text_hook_original(action);
        uint8_t first=0;
        if (!label || api->read((uintptr_t)label,&first,1) || !first) return id;
#if !PATCHOULI_PLAYER
        static bool reported;
        if (!reported) {
            reported=true;
            PW_LOG(api, owner,"[AS-UI-ACTION] native=%08x own=%08x",id,action);
        }
#endif
        return action;
    }
    static struct {uint32_t id,mapped;} cache[64];static unsigned cursor;
    for (unsigned i=0;i<64;++i) if (id && cache[i].id==id) return cache[i].mapped;
    const uint8_t *text=assassination_text_hook_original(id);
    if (!text) return id;
#if !PATCHOULI_PLAYER
    assassination_probe_text("ui",id,text);
#endif
    char value[768]={0};
    /* These setters bypass game.dll's EngineText wrapper. Resolve the id here,
     * including variable templates; never rewrite another task outside scope. */
    for (unsigned i=0;i<sizeof value-1;++i) {
        if (api->read((uintptr_t)text+i,value+i,1)) return id;
        if (!value[i]) break;
    }
    const bool locate=strstr(value,"确认") || strstr(value,"确定") || strstr(value,"找到") || strstr(value,"Locate");
    const bool action=!strcmp(value,"解决猎杀器");
    const bool eliminate=!locate && (action || (strstr(value,"猎杀器") && (strstr(value,"摧毁") || strstr(value,"消灭") || strstr(value,"击杀"))) ||
        (strstr(value,"Harvester") && (strstr(value,"Destroy") || strstr(value,"Eliminate") || strstr(value,"Kill"))));
    if (!eliminate) {cache[cursor++%64]=(typeof(cache[0])){id,id};return id;}
    const bool briefing=action || strstr(value,"区域") || strstr(value,"area");
    const uint32_t own=(uint32_t)(api->resource_hash(briefing ? "codex/ring_warden/objective/kill_patchouli#text" :
        "codex/ring_warden/objective/briefing#text")>>32)^(briefing ? 3u : 1u);
    if (!assassination_text_hook_original(own)) return id;
#if !PATCHOULI_PLAYER
    static unsigned reported;
    if (reported++<12) PW_LOG(api, owner,"[AS-UI-TEXT] native=%08x own=%08x briefing=%u",id,own,briefing);
#endif
    cache[cursor++%64]=(typeof(cache[0])){id,own};
    return own;
}
static void assassination_ui_text0(void *element,uint32_t id) {assassination_ui_text_original[0](element,assassination_ui_text_id(id));}
static void assassination_ui_text1(void *element,uint32_t id) {assassination_ui_text_original[1](element,assassination_ui_text_id(id));}

/* Translate a map key, never a UI element. The native setter retains the
 * icon's full frame, material flags, sub-rect, and the parent's projection.
 * Direct references to our own new mission row work before selection. */
static HfRef assassination_map_request(HfRef key)
{
    if (!key) return 0;
    const bool private_key=assassination_private_icon(key);
    const bool ready=assassination_installed && !assassination_publication_fault &&
        assassination_map_icon && !assassination_other_card;
    if (private_key) {
        if (!ready) return assassination_fallback_icon();
        if (key==assassination_map_icon || assassination_ui_active()) return assassination_map_icon;
        return assassination_fallback_icon();
    }
    if (!ready || !assassination_ui_active() || key!=assassination_fallback_icon()) return key;
    return assassination_map_icon;
}
static HfRef custom_ui_image(HfRef resource)
{
    /* Only explicit card draws and combat use the two loose 2D textures.
     * In particular PrepareMission still renders projected atlas markers. */
    if (!resource || !assassination_installed || assassination_publication_fault ||
        !assassination_ui_active()) return 0;
    if (!assassination_private_icon(resource) && !assassination_stock_icon(resource)) return 0;
    if (assassination_card_scope) return assassination_board_icon;
    return api->game_state && api->game_state(owner)==HF_STATE_MISSION ? assassination_icon : 0;
}

#if !PATCHOULI_PLAYER
static void assassination_icon_log(unsigned method,HfRef request,HfRef icon,unsigned ready,bool bound)
{
    /* Normal map traffic used up the old diagnostic budget before the first
     * hunt card was drawn. Record each relevant route and outcome only once. */
    static _Thread_local unsigned seen[3][3];
    unsigned surface=icon==assassination_icon ? 2u : 1u;
    unsigned bit=1u<<(ready+(bound ? 4u : 0u));
    if (seen[surface][method]&bit) return;
    seen[surface][method]|=bit;
    PW_LOG(api, owner,"[AS-ICON-ROUTE] surface=%s method=%u request=%016llx icon=%016llx texture=%u material=%u bound=%u",
        surface==2 ? "hud" : "card",method,
        (unsigned long long)request,(unsigned long long)icon,ready&1u,(ready>>1u)&1u,bound);
}
#endif

static bool assassination_icon_image(void *element,HfRef icon,HfRef frame,uint8_t zero)
{
    /* SDK 20 difficulty_ui: preserve the native frame and the widget's base
     * rect. Only the atlas subrect spans the entire private board texture.
     * Keep the battle HUD's existing full-rect treatment. */
    const float uv[4]={0,0,1,1};
    float subrect[4],base[4];
    HfRef previous;
    const bool hud=icon==assassination_icon;
    if (!read_value(element,0x134,subrect,sizeof subrect) ||
        !read_value(element,0x150,&previous,sizeof previous) ||
        (hud && !read_value(element,0x114,base,sizeof base))) return false;
    const uintptr_t widget=(uintptr_t)element;
    const bool rect_ok=(!hud || !api->write(widget+0x114,uv,sizeof uv)) &&
        !api->write(widget+0x134,uv,sizeof uv);
    /* Bind before updating the engine's cached texture name, as in SDK 20. */
    if (rect_ok) mission_image_slot(element,0x3AA8B87Eu,icon,0,0);
    if (!rect_ok || api->write(widget+0x150,&icon,sizeof icon)) {
        if (hud) api->write(widget+0x114,base,sizeof base);
        api->write(widget+0x134,subrect,sizeof subrect);
        if (rect_ok) {
            api->write(widget+0x150,&previous,sizeof previous);
            mission_sprite_original(element,frame,zero);
            mission_image_uv(element);
        }
        return false;
    }
    mission_image_uv(element);
    return true;
}

static bool assassination_present_icon(void *element,HfRef request,HfRef base,uint8_t zero,unsigned method)
{
    const HfRef icon=custom_ui_image(request);
    if (!icon) {
        const HfRef sprite=assassination_map_request(request);
        /* Preserve stock base frames and ordinary texture requests. Only
         * private icon keys in the base slot can require conversion. */
        const HfRef frame=assassination_private_icon(base) ? assassination_map_request(base) : base;
        if (sprite==request && frame==base) return false;
        if (!element || (request && !sprite) || (base && !frame)) return true;
        if (method==2 && mission_base_original) mission_base_original(element,frame,sprite,zero);
        else if (method==1 && mission_image_original) mission_image_original(element,sprite);
        else if (mission_sprite_original) mission_sprite_original(element,sprite,zero);
        return true;
    }
    const HfRef frame=base && !assassination_private_icon(base) ? base : assassination_fallback_icon();
    if (!element || !frame || !mission_sprite_original) {
#if !PATCHOULI_PLAYER
        assassination_icon_log(method,request,icon,0,false);
#endif
        return true;
    }
    /* The native sprite API is atlas-only. Never pass a loose texture to it,
     * including while the session package is still being loaded. */
    mission_sprite_original(element,frame,zero);
    if (assassination_other_card || assassination_publication_fault || !assassination_installed) return true;
    unsigned ready=0;
    if (can_get_resource) {
        if (can_get_resource(UINT64_C(0xcd4238c6a0c69e32),icon)) ready|=1u;
        if (can_get_resource(MATERIAL_RESOURCE_TYPE,icon)) ready|=2u;
    }
#if PATCHOULI_PLAYER
    if (ready==3 && mission_image_slot && mission_image_uv)
        (void)assassination_icon_image(element,icon,frame,zero);
#else
    const bool bound=ready==3 && mission_image_slot && mission_image_uv && assassination_icon_image(element,icon,frame,zero);
    assassination_icon_log(method,request,icon,ready,bound);
#endif
    return true;
}

static void assassination_sprite(void *element,HfRef sprite,uint8_t zero)
{
    if (!assassination_present_icon(element,sprite,0,zero,0)) mission_sprite_original(element,sprite,zero);
}
static void assassination_image(void *element,HfRef resource)
{
    if (!assassination_present_icon(element,resource,0,0,1)) mission_image_original(element,resource);
}
static void assassination_base_image(void *element,HfRef base,HfRef resource,uint8_t zero)
{
    if (!assassination_present_icon(element,resource,base,zero,2)) mission_base_original(element,base,resource,zero);
}

static bool assassination_enable_definition(bool enabled)
{
    if (!assassination_definition_address || assassination_definition_enabled==enabled) return true;
    uint8_t record[0xa0];
    memcpy(record,assassination_definition_original,sizeof record);
    /* Only the active custom hunt gets the new atlas sprite. +0x48 and
     * the source definition are preserved. Disabling restores all bytes. */
    if (enabled) {
        const uint32_t hud_title=(uint32_t)(api->resource_hash("codex/ring_warden/objective/briefing#text")>>32)^1u;
        const uint32_t summary=(uint32_t)(api->resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u;
        memcpy(record+0x34,&hud_title,4);memcpy(record+0x38,&hud_title,4);
        memcpy(record+0x3C,&summary,4);
        if (assassination_map_icon) memcpy(record+0x40,&assassination_map_icon,8);
    }
    /* The native definition already accepts levels 1..11. Keep every gameplay field,
     * including its resource references and array descriptors, byte-for-byte. */
    uint8_t previous[0xa0];
    if (api->read(assassination_definition_address,previous,sizeof previous) ||
        api->write(assassination_definition_address,record,sizeof record)) return false;
    assassination_definition_enabled=enabled;
    return true;
}

static bool assassination_prepare_generation(void *pass,uintptr_t *list,unsigned *slots)
{
    void *level,*block;
    if (!read_value(pass,0x18,&level,sizeof level) ||
        !read_value(level,0x2c8,&block,sizeof block) || !block) return false;
    HfGenerationCapacity capacity={.size=sizeof capacity};
    size_t offset=0x8bc570u;
    if (api->size>=offsetof(HfApi,generation_capacity)+sizeof api->generation_capacity && api->generation_capacity &&
        !api->generation_capacity(owner,NULL,&capacity) && capacity.regions[HF_GEN_OBJECTIVE_LIST].at)
        offset=capacity.regions[HF_GEN_OBJECTIVE_LIST].at;
    uint32_t row;
    if (!read_value(block,offset,&row,sizeof row) || row!=assassination_row) return false;
    *list=(uintptr_t)block+offset;
    *slots=capacity.regions[HF_GEN_OBJECTIVE_LIST].places ? capacity.regions[HF_GEN_OBJECTIVE_LIST].places : 16u;
    assassination_enable_definition(true);
    return true;
}

static void assassination_stamps(void *a,void *b,void *pass)
{
    uintptr_t list=0;
    unsigned slots=16;
    const bool active=assassination_prepare_generation(pass,&list,&slots);
    if (active) ++assassination_generation_scope;
    assassination_stamps_original(a,b,pass);
    if (active) --assassination_generation_scope;
#if !PATCHOULI_PLAYER
    if (active) {
        bool found=false;
        const uintptr_t counts=slots>16 ? list-0xf0u : list+0x94u;
        for (unsigned i=0;i<slots && i<32;++i) {
            uint32_t id,count;
            if (!read_value((void *)list,4u+i*4u,&id,sizeof id) || id!=assassination_stamp_id) continue;
            if (!read_value((void *)counts,i*4u,&count,sizeof count)) break;
            PW_LOG(api, owner,"[ASSASSINATION] native main target slot %u generated %u candidate stamps",i,count);
            found=true;
        }
        if (!found) PW_LOG(api, owner,"[ASSASSINATION] main target missing from generator objective list");
    }
#endif
}
static void assassination_places(void *a,void *b,void *pass)
{
    uintptr_t list=0;
    unsigned slots=16;
    const bool active=assassination_prepare_generation(pass,&list,&slots);
    if (active) ++assassination_generation_scope;
    assassination_places_original(a,b,pass);
    if (active) --assassination_generation_scope;
    if (active) PW_LOG(api, owner,"[ASSASSINATION] native hunt location placement completed");
}

static uint32_t *assassination_spawn(uint32_t *out,uint64_t resource,void *spawn)
{
    const bool authored=resource==assassination_stock_target && assassination_authored_target(0,spawn);
    if ((assassination_target_scope || authored) && resource==assassination_stock_target) {
        assassination_target_requested=true;
        assassination_place_monolith(spawn);
        resource=boss_resource;
        PW_LOG(api, owner,"[ASSASSINATION] native hunt target request redirected to Patchouli");
    }
    uint32_t *result=assassination_spawn_original(out,resource,spawn);
    if (authored && (!out || !*out || *out==INVALID_ENTITY)) assassination_target_requested=false;
    return result;
}

static uint64_t assassination_native_spawn(void *manager,uint32_t entity,uint64_t resource,
                                           const uint8_t *info,uint64_t s5,uint64_t s6)
{
    /* A null resource reaches the native spawn and crashes at game.dll+0x5813e8.
     * Refuse it before forwarding; the caller already treats 0 as a failed spawn. */
    if (!resource) {
#if !PATCHOULI_PLAYER
        static unsigned null_seen;
        if (null_seen++ < 12)
            PW_LOG(api, owner,"[SPAWN-GUARD] null resource suppressed, entity %08x info %p",entity,(void*)info);
#endif
        return 0;
    }
    if (native_assassination_active() && resource==hunt_objective_kind &&
        (!assassination_marker || assassination_marker==entity)) {
        float point[3];bool valid=read_value(info,0x38,point,sizeof point);
        for (unsigned a=0;a<3 && valid;++a) valid=isfinite(point[a]) && fabsf(point[a])<=100000;
        assassination_marker=entity;
        if (valid) {memcpy(assassination_anchor,point,sizeof point);assassination_anchor_ready=true;}
    }
#if !PATCHOULI_PLAYER
    if (resource==assassination_stock_target && native_assassination_active()) {
        static unsigned seen;
        if (seen++<12) PW_LOG(api, owner,"[AS-HUNT-SPAWN] entity=%08x state=%u marker=%08x anchor=%u listed=%u reserved=%u",
            entity,api->game_state ? api->game_state(owner) : 0,assassination_marker,
            assassination_anchor_ready,assassination_listed_target(entity),assassination_target_requested);
    }
#endif
    if (native_assassination_active() && resource==boss_resource && !assassination_spawned_target) assassination_spawned_target=entity;
    const bool authored=resource==assassination_stock_target && assassination_authored_target(entity,info);
    if ((assassination_target_scope || authored) && resource==assassination_stock_target) {
        assassination_spawned_target=entity;resource=boss_resource;
        PW_LOG(api, owner,"[ASSASSINATION] authored Illuminate hunt target %08x -> Patchouli, original spawn/group retained",entity);
    }
    return assassination_native_spawn_original(manager,entity,resource,info,s5,s6);
}

/* A behaviour context is valid only for the native callback that supplied it. */
static bool assassination_context(void *ctx,uint32_t *marker)
{
    const void *descriptor=NULL;
    HfRef resource=0;
    return read_value(ctx,0,&descriptor,sizeof descriptor) &&
        read_value(descriptor,0,&resource,8) && resource==hunt_objective_kind &&
        read_value(descriptor,8,marker,4) && *marker && *marker!=INVALID_ENTITY;
}

static void assassination_stage(void *ctx,uint32_t id,uint32_t stage)
{
    uint32_t marker=0;
    const bool scoped=id==412 && native_assassination_active() && assassination_context(ctx,&marker) &&
        (!assassination_marker || marker==assassination_marker);
    if (scoped && stage==1) {
        float point[3];
        assassination_marker=marker;
        if (entity_position(marker,point)) {
            memcpy(assassination_anchor,point,sizeof point);assassination_anchor_ready=true;
        }
    }
    const uint32_t run=assassination_run_generation;
    if (scoped) {
        PW_LOG(api, owner,"[ASSASSINATION] native hunt behavior stage %u marker=%08x run=%u",stage,marker,run);
        ++assassination_target_scope;
        if (stage==2) assassination_complete_pending=false;
    }
    assassination_stage_original(ctx,id,stage);
    if (scoped) --assassination_target_scope;
    if (scoped && stage==2 && run==assassination_run_generation && marker==assassination_marker) {
        assassination_complete=true;
        PW_LOG(api, owner,"[ASSASSINATION] native kill objective complete");
    }
}

/* Called only by end_encounter on confirmed death, before clear_boss resets
 * the encounter. Despawn, loss of the world and cancellation do not call it. */
static void assassination_force_complete(void)
{
    if (!native_assassination_active() || assassination_complete || assassination_complete_pending || hunt_submitting || hunt_stage_submitted ||
        !assassination_stage_original || !host_mission() || !api->game_state ||
        api->game_state(owner)!=HF_STATE_MISSION) return;
    const uint32_t current=entity_unit(boss.entity);
    if (!hunt_registered() || boss.entity!=hunt_bound.entity || boss.network!=hunt_bound.network ||
        (current && (current!=hunt_bound.unit || !matches_boss(boss.entity))) ||
        (last_spell.start && !last_spell.finishing)) {
        PW_LOG(api, owner,"[AS-HUNT-END] no confirmed binding or finale unfinished run=%u marker=%08x entity=%08x bound=%u",
            assassination_run_generation,assassination_marker,boss.entity,assassination_target_bound);
        return;
    }
    assassination_complete_victim=hunt_bound.entity;
    assassination_pending_generation=hunt_bound.generation;
    assassination_pending_marker=hunt_bound.marker;
    assassination_complete_pending=true;
#if !PATCHOULI_PLAYER
    hunt_confirmation_due=GetTickCount64()+2500u;
#endif
    PW_LOG(api, owner,"[ASSASSINATION] boss death queued for native hunt completion, victim %08x marker=%08x run=%u",
             assassination_complete_victim,assassination_pending_marker,assassination_pending_generation);
}

/* SDK20 BehaviourUpdate supplies {EntityInfo *, behaviour record + 8}.
 * Check the current stage only on a fresh callback, never after a transition. */
static bool hunt_stage_number(const void *ctx,uint8_t *stage)
{
    const void *record=NULL;
    return read_value(ctx,sizeof(void *),&record,sizeof record) && read_value(record,0,stage,sizeof *stage);
}
static void hunt_observe_submission(void *ctx)
{
    uint8_t stage=0;
    if (!hunt_stage_submitted || assassination_complete || !hunt_stage_number(ctx,&stage)) return;
    if (stage==2) {
        assassination_complete=true;
#if PATCHOULI_PLAYER
    }
#else
        PW_LOG(api, owner,"[AS-HUNT-END] native stage 2 observed marker=%08x run=%u",
            assassination_marker,assassination_run_generation);
    } else if (!hunt_stage_reported) {
        hunt_stage_reported=true;
        PW_LOG(api, owner,"[AS-HUNT-END] awaiting native confirmation stage=%u marker=%08x run=%u",
            stage,assassination_marker,assassination_run_generation);
    }
#endif
}

static bool assassination_flush_complete(void *ctx)
{
    if (!assassination_complete_pending || assassination_complete || !assassination_stage_original) return false;
    if (!native_assassination_active() || assassination_pending_generation!=assassination_run_generation ||
        !hunt_registered() || assassination_spawned_target!=assassination_complete_victim ||
        assassination_marker!=assassination_pending_marker || !host_mission() ||
        !api->game_state || api->game_state(owner)!=HF_STATE_MISSION) {
        assassination_complete_pending=false;
        PW_LOG(api, owner,"[ASSASSINATION] stale completion rejected: task generation or target identity changed");
        return false;
    }
    uint32_t marker=0;
    if (!assassination_context(ctx,&marker) || marker!=assassination_pending_marker) return false;
    uint8_t stage=0;
    if (!hunt_stage_number(ctx,&stage) || (stage!=1 && stage!=2)) {
        hunt_wait("behaviour-stage");return false;
    }
    if (stage==2) {
        assassination_complete_pending=false;
        assassination_complete=true;
        PW_LOG(api, owner,"[AS-HUNT-END] native stage 2 already active marker=%08x",marker);
        return false;
    }
    /* Consume before entering the game. It can re-enter this callback, finish
     * naturally, or tear down the task while handling the stage transition. */
    const uint32_t run=assassination_run_generation;
    assassination_complete_pending=false;
    PW_LOG(api, owner,"[ASSASSINATION] boss death: applying native hunt stage 2, victim %08x marker=%08x run=%u",
             assassination_complete_victim,marker,run);
    hunt_submitting=true;
    assassination_stage_original(ctx,412,2);
    hunt_submitting=false;
    if (run==assassination_run_generation && marker==assassination_marker) {
        hunt_stage_submitted=true;
        PW_LOG(api, owner,"[AS-HUNT-END] native stage 2 submitted for marker=%08x run=%u",marker,run);
    }
    return true;
}

static void assassination_update(void *ctx,uint32_t id,float dt)
{
    uint32_t marker=0;
    const bool scoped=id==412 && native_assassination_active() && assassination_context(ctx,&marker) &&
        marker==assassination_marker;
    if (scoped && hunt_submitting) return;
    if (scoped) {
        ++assassination_target_scope;
        hunt_observe_submission(ctx);
    }
    /* A transition can invalidate ctx. Only skip the update which performed
     * it; subsequent game-owned callbacks must keep processing extraction. */
    if (!scoped || !assassination_flush_complete(ctx)) assassination_update_original(ctx,id,dt);
    if (scoped) --assassination_target_scope;
}

static uintptr_t assassination_objective_record(HfRef resource)
{
    uint32_t stride=0;
    const uintptr_t mapped=api->component_record ?
        api->component_record("ObjectiveComponentData",resource,&stride) : 0;
    if (mapped) return stride==HUNT_RECORD_BYTES ? mapped : 0;
    if (stride && stride!=HUNT_RECORD_BYTES) return 0;
    const HfEntityManager *state=hf_global_EntityManager(owner);
    uintptr_t table;
    if (!read_value(state,0xF12478u+92u*8u,&table,sizeof table) || !table) return 0;
    /* A shared base can have no exclusive SDK record. Use the pinned build's
     * component index only when the objective key resolves unambiguously. */
    struct { HfRef key; uint32_t index,padding; } slots[434];
    if (!assassination_readable_span(table,sizeof slots) || api->read(table,slots,sizeof slots)) return 0;
    uint32_t index=UINT32_MAX;
    for (unsigned i=0;i<434;++i) {
        if (slots[i].key!=resource) continue;
        if (index!=UINT32_MAX || slots[i].index>=8192) return 0;
        index=slots[i].index;
    }
    if (index==UINT32_MAX) return 0;
    const size_t offset=sizeof slots+(size_t)index*HUNT_RECORD_BYTES;
    return table<=UINTPTR_MAX-offset ? table+offset : 0;
}

static bool assassination_prepare_objective(void)
{
    if (!boss_resource || !assassination_objective_resource) return false;
    const uintptr_t stock=assassination_objective_record(UINT64_C(0x52B7F9E280503F1D));
    uint8_t donor[HUNT_RECORD_BYTES];
    if (!stock || api->read(stock,donor,sizeof donor)) return false;
    unsigned references=0,at=0;
    for (unsigned offset=0;offset+8<=sizeof donor;offset+=8) {
        HfRef value;
        memcpy(&value,donor+offset,8);
        if (value!=hunt_stock_kind) continue;
        ++references;
        at=offset;
    }
    if (references!=1) return false;

    size_t size=0;
    const uintptr_t game=api->module_base("game.dll",&size);
    uint8_t rows[162][0x380];
    if (!game || size<0x37b0000u || api->read(game+0x3773420u,rows,sizeof rows)) return false;
    unsigned donor_row=162, map_row=162;
    assassination_entry_row=UINT32_MAX;
    for (unsigned i=0;i<162;++i) {
        const uint8_t *row=rows[i];
        uint32_t entry_id;memcpy(&entry_id,row,4);
        if (entry_id==assassination_entry_id) {
            if (assassination_entry_row!=UINT32_MAX) return false;
            assassination_entry_row=i;continue;
        }
        if (!row[4] || row[0x34]!=1) continue;
        uint32_t faction,min,max;
        HfRef mode;
        memcpy(&faction,row+8,4);memcpy(&min,row+12,4);memcpy(&max,row+16,4);
        memcpy(&mode,row+0x360,8);
        if ((faction&255u)==4 && min<=10 && max>=10 && !mode && map_row==162) map_row=i;
        if (donor_row!=162) continue;
        for (unsigned j=0;j<32;++j) {
            uint32_t id,cls;
            memcpy(&id,row+0x40+0x18*j,4);memcpy(&cls,row+0x4c+0x18*j,4);
            if ((faction&255u)==4 && id==assassination_stamp_id && cls==0) {donor_row=i;break;}
        }
    }
    if (donor_row==162 || map_row==162 || assassination_entry_row==UINT32_MAX) return false;
    assassination_donor_level=10;
    for (unsigned i=1;i<153;++i) {
        uint32_t id,levels[2];
        const uintptr_t definition=game+0x32EF870u+i*0xa0u;
        if (!read_value((void *)definition,0,&id,4) || id!=assassination_stamp_id) continue;
        if (!assassination_definition_address) {
            if (api->read(definition,assassination_definition_original,sizeof assassination_definition_original)) return false;
            uint32_t native_race;memcpy(&native_race,assassination_definition_original+0x10,4);
            if (native_race!=4) return false;
            assassination_definition_address=definition;
#if !PATCHOULI_PLAYER
            for (unsigned at=0;at<sizeof assassination_definition_original;at+=16) {
                uint64_t words[2];memcpy(words,assassination_definition_original+at,16);
                PW_LOG(api, owner,"[AS-NATIVE-DEF] +%02x %016llx %016llx",at,(unsigned long long)words[0],(unsigned long long)words[1]);
            }

            PW_LOG(api, owner,"[ASSASSINATION] main definition captured: levels %u-%u layouts %u/%u/%u/%u/%u",
                *(uint32_t *)(assassination_definition_original+0x24),*(uint32_t *)(assassination_definition_original+0x28),
                assassination_definition_original[0x98],assassination_definition_original[0x99],
                assassination_definition_original[0x9a],assassination_definition_original[0x9b],assassination_definition_original[0x9c]);
#endif
        }
        if (read_value((void *)definition,0x24,levels,sizeof levels) &&
            levels[0]>=1 && levels[0]<=levels[1] && levels[1]<10) assassination_donor_level=levels[1];
        break;
    }
    if (!assassination_definition_address) return false;
    memcpy(&assassination_stock_target,donor+at,8);
    assassination_target_offset=at;
#if !PATCHOULI_PLAYER
    for (unsigned i=0;i<162;++i) {
        uint32_t faction;memcpy(&faction,rows[i]+8,4);
        if ((faction&255u)!=4 || !rows[i][4]) continue;
        for (unsigned j=0;j<32;++j) {
            uint32_t oid,cls;memcpy(&oid,rows[i]+0x40+j*0x18,4);memcpy(&cls,rows[i]+0x4c+j*0x18,4);
            if (!oid || cls!=0) continue;
            PW_LOG(api, owner,"[AS-ILLUMINATE-MAIN] mission=%u objective=%08x",i,oid);
        }
    }
    for (unsigned i=0;i<2;++i) {
        const unsigned r=i ? map_row : donor_row;
        uint64_t media[3];memcpy(media,rows[r]+0x348,sizeof media);
        PW_LOG(api, owner,"[AS-NATIVE-MEDIA] row=%u 348=%016llx 350=%016llx 358=%016llx",r,
            (unsigned long long)media[0],(unsigned long long)media[1],(unsigned long long)media[2]);
    }
#endif
    assassination_template_row=donor_row;
    assassination_map_row=map_row;
    PW_LOG(api, owner,"[ASSASSINATION] native Illuminate Harvester stamp %08x, kill row %u, Illuminate map row %u; private target %016llx",
             assassination_stamp_id,donor_row,map_row,(unsigned long long)boss_resource);
    return true;
}

static uintptr_t assassination_published_at;
static uint8_t assassination_original_row[0x380],assassination_published_row[0x380];
static bool assassination_install_table(void)
{
    if (assassination_publication_fault) return false;
    if (!assassination_records_ready || !assassination_text_original || !assassination_spawn_original ||
        !assassination_update_original || !assassination_stage_original || !assassination_native_spawn_original) return false;
    size_t size;
    const uintptr_t game=api->module_base("game.dll",&size);
    if (!game || size<0x37b0000u) return false;
    uint8_t rows[162][0x380];
    if (api->read(game+0x3773420u,rows,sizeof rows)) return false;
    const unsigned template_row=assassination_template_row;
    const unsigned free_row=assassination_entry_row;
    if (free_row>=162 || template_row>=162 || assassination_map_row>=162 || free_row==template_row || free_row==assassination_map_row) {
#if !PATCHOULI_PLAYER
        if (!assassination_layout_logged) {
            PW_LOG(api, owner,"[ASSASSINATION] no mission published: free slot=%u, kill template=%u (162=missing)",free_row,template_row);
            assassination_layout_logged=true;
        }
#endif
        return false;
    }
    uint32_t entry_id=0,map_faction=0,map_levels[2];
    memcpy(&entry_id,rows[free_row],4);memcpy(&map_faction,rows[assassination_map_row]+8,4);
    memcpy(map_levels,rows[assassination_map_row]+12,sizeof map_levels);
    if (entry_id!=assassination_entry_id || (map_faction&255u)!=4 || map_levels[0]>10 || map_levels[1]<10) return false;
    const uintptr_t destination=game+0x3773420u+free_row*0x380u;
    if (assassination_published_at==destination &&
        memcmp(rows[free_row],assassination_original_row,sizeof assassination_original_row) &&
        memcmp(rows[free_row],assassination_published_row,sizeof assassination_published_row)) {
        PW_LOG(api, owner,"[AS-TABLE] mission row changed by another owner; publication refused");return false;
    }
    uint8_t made[0x380];memcpy(made,rows[template_row],sizeof made);
    memcpy(made,rows[free_row],4);made[4]=1;
    const uint32_t faction=4,level=10;
    memcpy(made+8,&faction,4);
    memcpy(made+0xc,&level,4);memcpy(made+0x10,&level,4);
    memcpy(made+0x340,&assassination_title,4);
    const uint32_t briefing=(uint32_t)(api->resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^3u;
    memcpy(made+0x344,&briefing,4);
    /* Use the hunt's main objective and this faction's optional locations. */
    memset(made+0x40,0,32*0x18);
    unsigned objectives=0;
    for (unsigned i=0;i<32;++i) {
        const uint8_t *entry=rows[template_row]+0x40+i*0x18;
        uint32_t id;
        memcpy(&id,entry,4);
        if (id==assassination_stamp_id) {
            memcpy(made+0x40,entry,0x18);
            const uint32_t one=1;
            memcpy(made+0x50,&one,4);memcpy(made+0x54,&one,4);
            ++objectives;
        }
    }
    if (objectives!=1) return false;
    /* The planet builds its marker before any card is selected. Only
     * write to our private copy, never the donor row or shared atlas pages. */
    if (assassination_map_icon) memcpy(made+0x378,&assassination_map_icon,8);
    uint32_t id;
    memcpy(&id,made,4);
    uintptr_t lists[25];uint32_t originals[25][32][2],proposed[25][32][2];
    unsigned added=0;
    for (unsigned op=0;op<25;++op) {
        uint32_t faction,range[2],entries[32][2];
        const uintptr_t base=game+0x32FEF10u+op*0x490u;
        if (!read_value((void *)base,8,&faction,4) || (faction&255u)!=4) continue;
        if (!read_value((void *)base,0xC,range,sizeof range)) return false;
        if (range[0]>level || level>range[1]) continue;
        if (api->read(base+0x38,entries,sizeof entries)) return false;
        unsigned empty=0,existing=0;
        while (empty<32 && entries[empty][0]) ++empty;
        for (unsigned n=0;n<32;++n) if (entries[n][0]==id) ++existing;
        if (existing>1) return false;
        if (!existing && empty==32) continue;
        lists[added]=base+0x38;memcpy(originals[added],entries,sizeof entries);
        if (!existing) {
            const float priority=1e30f;
            memmove(entries+1,entries,empty*sizeof entries[0]);
            entries[0][0]=id;memcpy(&entries[0][1],&priority,4);
        }
        memcpy(proposed[added],entries,sizeof entries);++added;
    }
    if (!added) {
#if !PATCHOULI_PLAYER
        if (!assassination_layout_logged) {
            PW_LOG(api, owner,"[ASSASSINATION] no N10 Illuminate operation has room for mission row %u",free_row);
            assassination_layout_logged=true;
        }
#endif
        return false;
    }
    if (!assassination_native_table_span(destination,sizeof made) || !record_bytes_match(destination,rows[free_row],sizeof made)) return false;
    for (unsigned i=0;i<added;++i)
        if (!assassination_native_table_span(lists[i],sizeof originals[i]) || !record_bytes_match(lists[i],originals[i],sizeof originals[i])) return false;
    HfRef map_delta=0;memcpy(&map_delta,rows[assassination_map_row]+0x360,8);
    if (!assassination_make_delta(map_delta)) {
        PW_LOG(api, owner,"[AS-TABLE] private launch delta not ready; mission not published");return false;
    }
    memcpy(made+0x360,&assassination_delta,8);
    /* Recheck snapshots after delta preparation, before publishing any row. */
    if (!record_bytes_match(destination,rows[free_row],sizeof made)) return false;
    for (unsigned i=0;i<added;++i)
        if (!record_bytes_match(lists[i],originals[i],sizeof originals[i])) return false;
    unsigned attempted=0;
    bool row_ok=record_bytes_match(destination,made,sizeof made) || assassination_table_write(destination,made,sizeof made);
    unsigned written=0;
    for (;row_ok && written<added;++written) {
        attempted=written+1;
        if (!record_bytes_match(lists[written],proposed[written],sizeof proposed[written]) &&
            !assassination_table_write(lists[written],proposed[written],sizeof proposed[written])) break;
    }
    if (!row_ok || written!=added) {
        bool restored=true;
        /* A failing writer may have changed a prefix: include that attempt,
         * and confirm original bytes even when the API reports success. */
        for (unsigned i=0;i<attempted;++i)
            if (!record_bytes_match(lists[i],originals[i],sizeof originals[i]) &&
                !assassination_table_write(lists[i],originals[i],sizeof originals[i])) restored=false;
        if (!record_bytes_match(destination,rows[free_row],sizeof made) &&
            !assassination_table_write(destination,rows[free_row],sizeof made)) restored=false;
        if (!restored) {
            assassination_publication_fault=true;
            PW_LOG(api, owner,"[AS-TABLE] rollback could not be verified; custom entry disabled until session restart");
        }
        return false;
    }
    const bool changed=!assassination_installed || memcmp(rows[free_row],made,sizeof made);
    if (assassination_published_at!=destination) {
        assassination_published_at=destination;
        memcpy(assassination_original_row,rows[free_row],sizeof assassination_original_row);
    }
    memcpy(assassination_published_row,made,sizeof assassination_published_row);
    assassination_row=free_row;
    if (changed) PW_LOG(api, owner,"[ASSASSINATION] installed native hunt row=%u id=%08x N10 Illuminate operations=%u",free_row,id,added);
    return true;
}

static void assassination_entities(HfMod *mod,HfEvent event,void *user)
{
    if (!encounter_can_begin()) return;
    (void)mod;(void)event;(void)user;
    if (!assassination_records_ready) assassination_records_ready=assassination_prepare_objective();
    assassination_installed=assassination_install_table();
    if (!assassination_installed) PW_LOG(api, owner,"[ASSASSINATION] waiting for verified kill record and Illuminate layout");
}

static void assassination_state(HfMod *mod,const HfStateEvent *event,void *user)
{
    if (!initialization_committed) return;
    (void)mod;(void)user;
    const bool leaving=event->from==HF_STATE_MISSION ||
        (event->from==HF_STATE_PREPARE_MISSION && event->to!=HF_STATE_MISSION);
    const bool preparing=event->to==HF_STATE_PREPARE_MISSION;
    if (!leaving && !preparing) return;
    if (!assassination_set_target_filter(false) && hunt_filter_owned) {
        hunt_restore_retry=GetTickCount64()+500u;
        PW_LOG(api, owner,"[AS-HUNT-FILTER] restoration pending after mission transition");
    }
    ++assassination_run_generation;
    assassination_complete=assassination_complete_pending=false;
#if PATCHOULI_PLAYER
    hunt_stage_submitted=false;
#else
    hunt_stage_submitted=hunt_stage_reported=false;
#endif
#if !PATCHOULI_PLAYER
    hunt_filter_reason=hunt_binding_reason=NULL;
    hunt_confirmation_due=0;
#endif
    assassination_complete_victim=assassination_pending_marker=assassination_pending_generation=0;
    assassination_spawned_target=assassination_marker=0;
    assassination_anchor_ready=assassination_target_requested=assassination_target_bound=false;
    assassination_monolith_requested=false;
    hunt_bound=(HuntBinding){0};
#if !PATCHOULI_PLAYER
    hunt_binding_reports=hunt_filter_reports=0;
#endif
    hunt_next_check=0;
    if (leaving) {
        assassination_enable_definition(false);
        assassination_selected=UINT32_MAX;
    }
}

static void assassination_tick(ULONGLONG now)
{
    if (!encounter_can_begin()) return;
#if !PATCHOULI_PLAYER
    if (hunt_confirmation_due && now>=hunt_confirmation_due) {
        hunt_confirmation_due=0;
        if (!assassination_complete && (assassination_complete_pending || hunt_stage_submitted))
            PW_LOG(api, owner,"[AS-HUNT-END] native confirmation pending marker=%08x run=%u queued=%u submitted=%u",
                assassination_marker,assassination_run_generation,assassination_complete_pending,hunt_stage_submitted);
    }
#endif
    if (hunt_filter_owned && !native_assassination_active() && now>=hunt_restore_retry) {
        hunt_restore_retry=now+1000u;
        assassination_set_target_filter(false);
    }
    assassination_bind_target();
    if (native_assassination_active() && assassination_marker && !assassination_anchor_ready)
        assassination_anchor_ready=entity_position(assassination_marker,assassination_anchor);
    if (native_assassination_active() && host_mission() && !assassination_monolith_requested &&
        boss.entity!=INVALID_ENTITY && boss.hover_initialized) {
        _Alignas(16) uint8_t spawn[0x58]={1};
        const uint32_t network=INVALID_NETWORK;
        const float pose[16]={1,0,0,0,0,1,0,0,0,0,1,0,
            boss.hover_anchor[0],boss.hover_anchor[1],boss.hover_anchor[2]-2.8f,1};
        memcpy(spawn+4,&network,sizeof network);
        memcpy(spawn+8,pose,sizeof pose);
        assassination_place_monolith(spawn);
    }
    if (!assassination_installed && now>=assassination_retry) {
        assassination_retry=now+2000;
        if (assassination_spawn_original && !assassination_records_ready)
            assassination_records_ready=assassination_prepare_objective();
        if (assassination_records_ready)
            assassination_installed=assassination_install_table();
    }

}

static bool assassination_native_spawn_requested;
static void assassination_ready(void)
{
    size_t size;const uintptr_t game=api->module_base("game.dll",&size);
    if (!game || size<0x1757856u) return;
    if (api->code_matches(game+0x5D24D0u,"48 89 5C 24 08 57 48 83 EC 20 8B 42 08 41 0F B6 D9"))
        assassination_add_target=(AssassinationAddTarget)(game+0x5D24D0u);
#define AS_HOOK(rva,pin,name,original) \
    if (!(original) && api->code_matches(game+(rva),(pin))) tracked_hook(owner,game+(rva),(void *)(name),(void **)&(original))
    AS_HOOK(0xFD9710u,"4C 8B DC 49 89 5B 10 49 89 73 20 57 48 81 EC A0 00 00 00",assassination_spawn,assassination_spawn_original);
    AS_HOOK(0x472F60u,"4C 8B DC 55 57 49 8D AB D8 FE FF FF 48 81 EC 18 02 00 00",assassination_update,assassination_update_original);
    AS_HOOK(0x48EE50u,"40 55 53 57 48 8D AC 24 30 FF FF FF 48 81 EC D0 01 00 00",assassination_stage,assassination_stage_original);
#if !PATCHOULI_PLAYER
    AS_HOOK(0x5D6E30u,"48 89 5C 24 18 55 56 57 41 55 41 56 48 81 EC 90 00 00 00",assassination_count,assassination_count_original);
#endif
    AS_HOOK(0x17C5FB0u,"80 B9 24 01 00 00 00 4C 8B C9 0F 85 13 01",assassination_preview0,assassination_preview_original[0]);
    AS_HOOK(0x17C60E0u,"80 B9 24 01 00 00 00 4C 8B C9 0F 85 13 01",assassination_preview1,assassination_preview_original[1]);
    AS_HOOK(0x143BF90u,"48 83 EC 28 4C 8B D9 39 91 10 01 00 00 0F 84",assassination_ui_text0,assassination_ui_text_original[0]);
    AS_HOOK(0x1441720u,"48 83 EC 28 4C 8B D9 39 91 10 01 00 00 0F 84",assassination_ui_text1,assassination_ui_text_original[1]);
    AS_HOOK(0x11F96E0u,"4C 8B DC 55 57 41 56 48 81 EC 60 08 00 00",assassination_availability,assassination_availability_original);
    AS_HOOK(0x11E6800u,"40 53 57 48 83 EC 38 48 8B 7C 24 70 48 85",assassination_eligibility,assassination_eligibility_original);
#undef AS_HOOK
    assassination_text_original=hf_fn_EngineText(owner);
    if (!assassination_text_original && api->code_matches(game+0x17802E0u,"40 53 48 83 EC 20 48 8B 05 1B 60 BA 01 8B D9"))
        assassination_text_original=(HfFn_EngineText)(game+0x17802E0u);
    if(!assassination_native_spawn_requested)assassination_native_spawn_requested=!hf_hook_SpawnEntity(owner,assassination_native_spawn,&assassination_native_spawn_original,0);
    mission_image_slot=hf_fn_SetElementResourceSlot(owner);
    mission_image_uv=hf_fn_UpdateImageUv(owner);
    /* These API entries are call-only. Verify their published build-specific
     * entry bytes before installing the direct engine hooks. */
#define AS_IMAGE_HOOK(rva,pin,fn,original) \
    if (!(original) && api->code_matches(game+(rva),(pin))) tracked_hook(owner,game+(rva),(void *)(fn),(void **)&(original))
    if (mission_image_slot && mission_image_uv) {
        AS_IMAGE_HOOK(0x144F800u,"48 89 5C 24 08 57 48 83 EC 20 41 0F B6 F8 48 8B D9",assassination_sprite,mission_sprite_original);
        AS_IMAGE_HOOK(0x1450160u,"48 89 5C 24 10 57 48 83 EC 30 8B 01 48 8B DA",assassination_image,mission_image_original);
        AS_IMAGE_HOOK(0x1450230u,"48 89 5C 24 10 57 48 83 EC 30 49 8B D8 48 8B F9",assassination_base_image,mission_base_original);
    }
    AS_IMAGE_HOOK(0x17802E0u,"40 53 48 83 EC 20 48 8B 05 1B 60 BA 01 8B D9",assassination_text,assassination_text_hook_original);
    AS_IMAGE_HOOK(0xF8E530u,"48 89 54 24 10 48 89 4C 24 08 56 41 54 41 56",assassination_stamps,assassination_stamps_original);
    AS_IMAGE_HOOK(0xF8F1D0u,"48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57",assassination_places,assassination_places_original);
#undef AS_IMAGE_HOOK
#if !PATCHOULI_PLAYER
    PW_LOG(api, owner,"[ASSASSINATION] icon hooks %u/%u/%u generation %u/%u",
        mission_sprite_original!=NULL,mission_image_original!=NULL,mission_base_original!=NULL,
        assassination_stamps_original!=NULL,assassination_places_original!=NULL);
    PW_LOG(api, owner,"[ASSASSINATION] native hooks: request=%u create=%u update=%u stage=%u text=%u",
        assassination_spawn_original!=NULL,assassination_native_spawn_original!=NULL,
        assassination_update_original!=NULL,assassination_stage_original!=NULL,assassination_text_original!=NULL);
    PW_LOG(api, owner,"[ASSASSINATION] board availability=%u eligibility=%u stable entry=%08x",
        assassination_availability_original!=NULL,assassination_eligibility_original!=NULL,assassination_entry_id);
    PW_LOG(api, owner,"[ASSASSINATION] native target binding=%u counter=%u",assassination_add_target!=NULL,assassination_count_original!=NULL);
#endif
}

static bool register_native_assassination(void)
{
    assassination_objective_resource=api->register_entity(owner,&assassination_objective_definition);
    const HfRef briefing=api->register_entity(owner,&assassination_briefing_definition);
    if (!assassination_objective_resource || !briefing) return false;
    assassination_icon=api->resource_hash("codex/ring_warden/icons/assassination_hud");
    assassination_board_icon=api->resource_hash("codex/ring_warden/icons/assassination_board");
    assassination_map_icon=api->resource_hash("codex/ring_warden/icons/assassination_map");
    /* HellForge AddText's stable key. Its engine API slot serves these texts
     * to both direct UI callers and game.dll's EngineText wrapper. */
    assassination_title=(uint32_t)(api->resource_hash("codex/ring_warden/objective/kill_patchouli#text")>>32)^1u;
    return !hf_on_entities_ready(owner,assassination_entities,NULL) &&
        !hf_on_state(owner,assassination_state,NULL,0);
}
