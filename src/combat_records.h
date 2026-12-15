/* All edits below are to SDK-owned private copies, after a complete preflight.
 * No failed write is allowed to silently enable an incomplete encounter. */
static bool record_bytes_match(uintptr_t at,const void *expected,size_t size)
{
    uint8_t actual[256];
    for (size_t offset=0;offset<size;) {
        const size_t part=size-offset<sizeof actual ? size-offset : sizeof actual;
        if (api->read(at+offset,actual,part) || memcmp(actual,(const uint8_t *)expected+offset,part)) return false;
        offset+=part;
    }
    return true;
}
static bool record_write_verified(uintptr_t at,const void *value,size_t size)
{
    return writable_record((void *)at,size) && !api->write(at,value,size) && record_bytes_match(at,value,size);
}
static bool record_ranges_overlap(const void *a,size_t a_size,const void *b,size_t b_size)
{
    const uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y ? y-x<a_size : x-y<b_size;
}
static bool health_zone_address(const HfHealth *health,uintptr_t zone)
{
    const uintptr_t first=(uintptr_t)health+HEALTH_ZONE_FIRST;
    return zone>=first && zone-first<HEALTH_ZONE_COUNT*HEALTH_ZONE_STRIDE &&
        (zone-first)%HEALTH_ZONE_STRIDE==0;
}
static bool set_health_armor(HfHealth *health,uint32_t body,uint32_t head,const char *label)
{
    if (!health) return false;
    const uintptr_t first=(uintptr_t)health+HEALTH_ZONE_FIRST;
    uintptr_t head_zone=0;
    if (head) {
        if (!zone_of_node) return false;
        head_zone=(uintptr_t)zone_of_node(0,health,UINT32_C(0x8c5570c9));
        const uintptr_t torso_zone=(uintptr_t)zone_of_node(0,health,UINT32_C(0x37ef0820));
        if (!health_zone_address(health,head_zone) || !health_zone_address(health,torso_zone) || head_zone==torso_zone) {
            PW_LOG(api, owner,"[INIT] %s head/torso Health zone mapping unavailable",label);return false;
        }
    }
    for (unsigned i=0;i<HEALTH_ZONE_COUNT;++i) {
        const uintptr_t zone=first+(size_t)i*HEALTH_ZONE_STRIDE;
        const uint32_t value=zone==head_zone ? head : body;
        if (!record_write_verified(zone+HEALTH_ZONE_ARMOR_OFFSET,&value,sizeof value)) return false;
    }
    return true;
}
#include "seal_health.h"
static bool configure_prop_health(HfHealth *health,bool tower)
{
    if (!health || (tower && !zone_of_node)) return false;
    const uint32_t root=UINT32_C(0x4A182741);
    for (unsigned i=0;i<HEALTH_ZONE_COUNT;++i) {
        uint8_t zone[HEALTH_ZONE_STRIDE];
        const uintptr_t at=(uintptr_t)health+HEALTH_ZONE_FIRST+i*HEALTH_ZONE_STRIDE;
        if (api->read(at,zone,sizeof zone)) return false;
        memset(zone+SEAL_NODES,0,SEAL_KEYS*sizeof(uint32_t));
        if (!i) {
            memcpy(zone+SEAL_NODES,&root,4);
            if (tower) {
                /* One Health row for the carrier root and its named capsule.
                 * A zero row ID terminates the native lookup before its keys. */
                if (!seal_word(zone,SEAL_ID)) memcpy(zone+SEAL_ID,&root,4);
                memcpy(zone+SEAL_NODES+4,&native_construct_actor_names[PROP_TOWER],4);
            }
        }
        const int32_t hp=INT32_MAX;const float ratio=1.0f;
        memcpy(zone+0xE8,&hp,4);memcpy(zone+0xF8,&ratio,4);
        zone[0xF3]=zone[0xF4]=zone[0x154]=0;
        if (!record_write_verified(at,zone,sizeof zone)) return false;
    }
    if (tower) {
        const uintptr_t first=zone_address(health,0);
        if ((uintptr_t)zone_of_node(0,health,root)!=first ||
            (uintptr_t)zone_of_node(0,health,native_construct_actor_names[PROP_TOWER])!=first) return false;
    }
    return true;
}
static bool set_boss_hit_receivers(HfHealth *health,uintptr_t donor_health,unsigned *configured)
{
    uint32_t donor_default=0;
    *configured=0;
    if (!health || !donor_health || (uintptr_t)health==donor_health ||
        api->read(donor_health+HEALTH_RECEIVER_DEFAULT,&donor_default,sizeof donor_default) ||
        donor_default!=INHERITED_HIT_RECEIVER) return false;
    const uint32_t receiver=HELLDIVER_HIT_RECEIVER;
    for (unsigned i=0;i<=HEALTH_ZONE_COUNT;++i) {
        const size_t offset=i ? HEALTH_RECEIVER_FIRST+(i-1u)*HEALTH_ZONE_STRIDE : HEALTH_RECEIVER_DEFAULT;
        const uintptr_t field=(uintptr_t)health+offset;
        uint32_t previous=0;uint8_t use_surface=0;
        if (api->read(field,&previous,sizeof previous) || api->read(field+4,&use_surface,1)) return false;
        /* A surface-selected receiver belongs to the authored material mapping. */
        if (use_surface) continue;
        if (previous!=receiver && previous!=INHERITED_HIT_RECEIVER && previous!=OVERSEER_ARMOR_HIT_RECEIVER) return false;
        if (!record_write_verified(field,&receiver,sizeof receiver)) return false;
        ++*configured;
    }
    return true;
}
static void prepare_combat_records(HfMod *mod,HfEvent event,void *user)
{
    (void)event;(void)user;
    runtime_records_ready=false;
    if (!initialization_committed) return;
    const HfRef required[]={boss_resource,familiar_resource,small_stone_resource,native_prop_resources[0],native_prop_resources[1]};
    HfHealth *health[5];HfInventory *inventory[5];HfBehavior *behavior[2];
    const char *names[]={"HealthComponentData","InventoryComponentData","BehaviorComponentData"};
    const size_t sizes[]={sizeof(HfHealth),sizeof(HfInventory),sizeof(HfBehavior)};
    const void *donors[3];
    for (unsigned c=0;c<3;++c) {
        uint32_t stride=0;
        donors[c]=(void *)api->component_record(names[c],HF_ENTITY_ELEVATED_OVERSEER,&stride);
        if (!donors[c] || stride<sizes[c]) {
            PW_LOG(api, owner,"[INIT] donor %s layout unavailable",names[c]);return;
        }
    }
    void *records[12];size_t record_sizes[12];unsigned count=0;
    for (unsigned i=0;i<5;++i) {
        if (!required[i] || required[i]==HF_ENTITY_ELEVATED_OVERSEER) return;
        for (unsigned j=0;j<i;++j) if (required[i]==required[j]) return;
        health[i]=hf_record(mod,required[i],HfHealth);inventory[i]=hf_record(mod,required[i],HfInventory);
        void *parts[]={health[i],inventory[i],i<2 ? (behavior[i]=hf_record(mod,required[i],HfBehavior)) : NULL};
        for (unsigned c=0;c<(i<2 ? 3u : 2u);++c) {
            if (!writable_record(parts[c],sizes[c])) {
                PW_LOG(api, owner,"[INIT] private %s unavailable/read-only at slot %u",names[c],i);return;
            }
            for (unsigned d=0;d<3;++d) if (record_ranges_overlap(parts[c],sizes[c],donors[d],sizes[d])) {
                PW_LOG(api, owner,"[INIT] %s aliases a vanilla record at slot %u",names[c],i);return;
            }
            for (unsigned j=0;j<count;++j) if (record_ranges_overlap(parts[c],sizes[c],records[j],record_sizes[j])) {
                PW_LOG(api, owner,"[INIT] private component records overlap at slot %u",i);return;
            }
            records[count]=parts[c];record_sizes[count++]=sizes[c];
        }
    }
    /* The five elemental appearances deliberately share one stone template. */
    for (unsigned i=0;i<ELEMENT_COUNT;++i) if (small_stone_entities[i]!=small_stone_resource) return;
    HfShield *private_shield=phase_shield_resource ? hf_record(mod,phase_shield_resource,HfShield) : NULL;
    uint32_t shield_stride=0,carrier_node=0;HfShield shield_copy;
    const void *shield_donor=(void *)api->component_record("ShieldComponentData",UINT64_C(0x965EAE5A51ACDD4A),&shield_stride);
    if (!writable_record(private_shield,sizeof(HfShield)) || !shield_donor || shield_stride<sizeof(HfShield) ||
        record_ranges_overlap(private_shield,sizeof(HfShield),shield_donor,sizeof(HfShield)) ||
        api->read((uintptr_t)private_shield,&shield_copy,sizeof shield_copy) ||
        !read_value(shield_donor,SHIELD_NODE,&carrier_node,sizeof carrier_node) ||
        !configure_private_shield(&shield_copy,EARLY_PHASE_SHIELD/shield_damage_scale,carrier_node)) {
        PW_LOG(api, owner,"[INIT] required private native shield record/layout unavailable; encounter disabled");return;
    }
    for (unsigned i=0;i<count;++i) if (record_ranges_overlap(private_shield,sizeof(HfShield),records[i],record_sizes[i])) return;
    /* Only validate a copy here: reloading entity data while a phase shield is
     * live must not reset its recharge state. The spawn path writes/readbacks. */
    unsigned receivers[2]={0};
    for (unsigned i=0;i<5;++i) {
        uint64_t equipment[6]={0};
        if (!i) {
            if (api->read((uintptr_t)inventory[i],equipment,sizeof equipment)) return;
            for (unsigned j=0;j<6;++j) if (equipment[j]==OVERSEER_RIFLE_UNIT || equipment[j]==OVERSEER_GRENADE_ENTITY) equipment[j]=0;
        }
        if (!record_write_verified((uintptr_t)inventory[i],equipment,sizeof equipment)) goto write_failed;
        if (i<2) {
            const uint32_t inactive=0;
            if (!record_write_verified((uintptr_t)&behavior[i]->behavior_id,&inactive,sizeof inactive) ||
                !set_boss_hit_receivers(health[i],(uintptr_t)donors[0],&receivers[i]) ||
                !set_health_armor(health[i],ARMOR_TORSO,ARMOR_HEAD,i ? "Koakuma" : "Patchouli") ||
                !configure_rear_circle(health[i],i==1)) goto write_failed;
        } else if (!configure_prop_health(health[i],required[i]==native_prop_resources[PROP_TOWER]) ||
            !set_health_armor(health[i],i==2 ? ARMOR_SMALL_STONE : 0,0,"construct")) goto write_failed;
    }
    runtime_records_ready=true;
#if !PATCHOULI_PLAYER
    if (!combat_records_logged) {
        PW_LOG(api, owner,"[INIT] 13 private records verified; receivers %u/%u, circle armor %u/share 0.5",
            receivers[0],receivers[1],ARMOR_MAGIC_CIRCLE);
        combat_records_logged=true;
    }
    hit_receiver_logged=receivers[0]!=0;
#endif
    return;
write_failed:
    PW_LOG(api, owner,"[INIT] private combat record write/readback failed; encounter disabled");
}
