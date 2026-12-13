/* The compact directory and optional local snapshots exercise the same
 * released functions; the optional inputs never enter the source ZIP. */
static unsigned loss33,source33,result33,kill33,app33;
static void log33(HfMod *mod,const char *fmt,...)
{
    if (strstr(fmt,"[HP-CHANGE]")) ++loss33;
    if (strstr(fmt,"[DAMAGE-SOURCE]")) ++source33;
    if (strstr(fmt,"[DAMAGE-RESULT]")) ++result33;
    if (strstr(fmt,"[DEATH-CAUSE]")) ++kill33;
}
static void pay33(void *manager,uint32_t target,uint32_t kind,uint32_t element,uint32_t dealer,
                  uint32_t attacker,uint64_t creditor,int32_t amount,uint32_t s9,float s10,
                  float *position,float *direction,uint32_t key,uint8_t s14,uint8_t s15,
                  uint32_t s16,uint32_t s17,uint32_t s18,uint8_t s19)
{
    CHECK(target==43 && amount==200);++app33;
    int32_t old=0;memcpy(&old,health_records+0x14,4);
    const uint8_t *row=lookup_directory(&zones,key);
    float share;memcpy(&share,row+0xf8,4);
    if (kind==4) share=1;
    int32_t hp=old-(int32_t)(amount*share);
    hp32(hp,hp<=0?2:0);
}
static void test_damage33(void)
{
    prepare32();next32(1);
    HfApi local=*api;const HfApi *saved=api;HfMod *saved_mod=owner;
    local.log=log33;api=&local;owner=(HfMod *)&api;
    HfFn_ApplyDamage saved_apply=original_apply_damage;original_apply_damage=pay33;
    memset(observed_hp,0,sizeof observed_hp);
#if !PATCHOULI_PLAYER
    CHECK(!strcmp(origin_label(43,familiar_resource),"encounter"));
    CHECK(local_source(78)==43 && local_source(43)==INVALID_ENTITY && local_source(0x7fff)==INVALID_ENTITY);
    CHECK(!strcmp(origin_label(77,HF_ENTITY_SEAF_SAMSITE),"SEAF-facility"));
    CHECK(!strcmp(origin_label(77,seaf_infantry_unit),"SEAF-infantry"));
    CHECK(!strcmp(origin_label(77,0),"unknown"));
    CHECK(!strcmp(origin_label(77,0xABCE),"unknown"));
#endif
    for (unsigned i=0;i<2;++i) {
        memset(&zones,0,sizeof zones);body_directory(&zones);
        uint8_t *legacy=(uint8_t *)&zones+0x208+37*0x228;
        memcpy(legacy+0x1c8,&(uint32_t){REAR_CIRCLE_NODE_HASH},4);
        CHECK(lookup_directory(&zones,REAR_CIRCLE_NODE_HASH)==(uint8_t *)&zones+0x40);
        const char *snapshot=getenv(i ? "RC32_TEST_FAMILIAR" : "RC32_TEST_BOSS");
        if (snapshot) {
            FILE *f=fopen(snapshot,"rb");CHECK(f);
            CHECK(fread(&zones,sizeof zones,1,f)==1);CHECK(fgetc(f)==EOF);fclose(f);
            CHECK(lookup_directory(&zones,REAR_CIRCLE_NODE_HASH)==(uint8_t *)&zones+0x40);
        }
        HfHealth before=zones;
        CHECK(configure_rear_circle(&zones,i!=0));
        CHECK(!memcmp(&zones,&before,0x208+27*0x228));
        for (unsigned j=0;j<=(i?25:33);++j) {
            const uint32_t key=seal_key(j);
            const void *row=lookup_directory(&zones,key);
            CHECK((uintptr_t)row==zone_address(&zones,27+j/24));
            CHECK(seal_zone_valid(&zones,(uintptr_t)row,i!=0,key));
        }
        CHECK(configure_rear_circle(&zones,i!=0));
        CHECK(!memcmp((uint8_t *)&zones+0x208+29*0x228,(uint8_t *)&before+0x208+29*0x228,
                      sizeof zones-0x208-29*0x228));
    }
    uint32_t keys[]={REAR_CIRCLE_NODE_HASH,rear_circle_actor_names[24],0};
    for (unsigned i=0;i<3;++i)
        apply_damage(NULL,43,i==2?4:0,0,78,0x7fff,0,200,0,0,NULL,NULL,keys[i],0,0,0,0,0,0);
#if PATCHOULI_PLAYER
    CHECK(app33==3 && !source33 && !result33 && !loss33);
    CHECK(familiar_life.health==24600 && !familiar_life.hit_groups);
    hp32(21200,0);next32(100);CHECK(!loss33);
#else
    CHECK(app33==3 && source33==3 && result33==3 && !loss33);
    CHECK(familiar_life.health==24600 && (familiar_life.hit_groups&(1u<<K_CIRCLE)));
    hp32(21200,0);next32(100);CHECK(loss33==1);
#endif
    hp32(21200,2);next32(100);CHECK(!familiar_defeated);
    hp32(21200,0);next32(100);CHECK(!familiar_defeated);
    hp32(0,2);HfKillEvent dead={.victim=43,.dealer=INVALID_ENTITY,.kind=2};
#if PATCHOULI_PLAYER
    killed(owner,&dead,NULL);next32(100);CHECK(familiar_defeated && !kill33);
#else
    killed(owner,&dead,NULL);next32(100);CHECK(familiar_defeated && kill33==2);
#endif
    original_apply_damage=saved_apply;api=saved;owner=saved_mod;
#if PATCHOULI_PLAYER
    puts("PASS player: all native seal mappings, HP and death with no diagnostic callbacks");
#else
    puts("PASS: rc32 sentinel reproduced, 33/25 shapes plus bone, preserved body, native payment once, unmatched HP, death and source domains");
#endif
}

#if PATCHOULI_PLAYER
static unsigned boss_pay_count;
#else
static unsigned boss_pay_count,contact_calls;
#endif
static void *record_boss33(HfMod *m,HfRef e,const char *name,uint32_t layout,uint32_t bytes)
{return e==boss_resource && bytes==sizeof zones ? &zones : NULL;}
static void pay_boss33(void *manager,uint32_t target,uint32_t kind,uint32_t element,uint32_t dealer,
                  uint32_t attacker,uint64_t creditor,int32_t amount,uint32_t s9,float s10,
                  float *position,float *direction,uint32_t key,uint8_t s14,uint8_t s15,
                  uint32_t s16,uint32_t s17,uint32_t s18,uint8_t s19)
{
    CHECK(target==42 && amount==200 && seal_hit_name(false,key));++boss_pay_count;
    int32_t hp=0;memcpy(&hp,health_records+0x1b8+0x14,4);
    const uint8_t *row=lookup_directory(&zones,key);
    float share;memcpy(&share,row+0xf8,4);CHECK(share==.5f);
    hp-=(int32_t)(amount*share);
    memcpy(health_records+0x1b8+0x14,&hp,4);
}
#if !PATCHOULI_PLAYER
static void contact33(uint64_t a,void *hit,uint32_t kind,uint32_t arg,uint64_t s5,void *source,uint64_t s7)
{
    ++contact_calls;
    memcpy((uint8_t *)hit+0x20,&(uint32_t){42},4);
    memcpy((uint8_t *)hit+0x7c,&(uint32_t){REAR_CIRCLE_NODE_HASH},4);
}
#endif
static void test_boss_seal33(void)
{
    prepare32();
    HfApi local=*api;const HfApi *saved=api;HfMod *saved_mod=owner;
    local.log=log33;local.record=record_boss33;api=&local;owner=(HfMod *)&api;
    HfFn_ApplyDamage saved_apply=original_apply_damage;original_apply_damage=pay_boss33;
#if !PATCHOULI_PLAYER
    HfFn_InitHitInfo saved_hit=native_hit_original;native_hit_original=contact33;
#endif
    memset(&zones,0,sizeof zones);body_directory(&zones);
    /* Refuse a partially occupied index. No overwrites even when a key is
     * already claimed by a body row and verification fails after writing. */
    uint8_t *row=(uint8_t *)zone_address(&zones,28);
    memcpy(row+SEAL_ID,&(uint32_t){0x123},4);
    HfHealth earlier=zones;CHECK(!configure_rear_circle(&zones,false) && !memcmp(&earlier,&zones,sizeof zones));
    memset(row+SEAL_ID,0,4);row=(uint8_t *)zone_address(&zones,0);
    memcpy(row+SEAL_NODES+4,&(uint32_t){REAR_CIRCLE_NODE_HASH},4);
    earlier=zones;CHECK(!configure_rear_circle(&zones,false) && !memcmp(&earlier,&zones,sizeof zones));
    memset(row+SEAL_NODES+4,0,4);CHECK(configure_rear_circle(&zones,false));
    const int32_t start=150000;int32_t hp,max;uint32_t life;
    memcpy(health_records+0x1b8+0x14,&start,4);memcpy(hp_ext+0x1c+0x14,&start,4);
    memset(observed_hp,0,sizeof observed_hp);last_spell=(LastSpell){0};
    boss.phase=1;familiar_defeated=false;boss.shield=0;PW_DEV(boss.logged_hit_bands=0);
#if !PATCHOULI_PLAYER
    uint8_t hit[0x90]={0},source[0x40]={0};
    memcpy(source+0x1c,&(uint32_t){0x8c5570c9},4);
    trace_native_hit(0,hit,0,0,0,source,0);CHECK(contact_calls==1 && boss_pay_count==0);
#endif
    for (unsigned j=0;j<3;++j) {
        const uint32_t key=seal_key(j==0 ? 0 : j==1 ? 1 : 33);
        apply_damage(NULL,42,j==2 ? 3 : j,0,78,INVALID_NETWORK,0,200,0,0,NULL,NULL,key,0,0,0,0,0,0);
        CHECK(read_boss_health(&hp,&max,&life) && life==0 && hp==start-(int32_t)(j+1)*100);
    }
#if PATCHOULI_PLAYER
    CHECK(boss_pay_count==3 && !source33 && !result33);
#else
    CHECK(boss_pay_count==3 && boss.logged_hit_bands==8);
#endif
    boss.phase=3;
    apply_damage(NULL,42,0,0,78,INVALID_NETWORK,0,200,0,0,NULL,NULL,seal_key(33),0,0,0,0,0,0);
    CHECK(boss_pay_count==3 && read_boss_health(&hp,&max,&life) && hp==start-300);
    familiar_defeated=true;last_spell.start=fixture_time;
    apply_damage(NULL,42,0,0,78,INVALID_NETWORK,0,200,0,0,NULL,NULL,seal_key(0),0,0,0,0,0,0);
    CHECK(boss_pay_count==3 && read_boss_health(&hp,&max,&life) && hp==start-300);
    last_spell.start=0;
    apply_damage(NULL,42,0,0,78,INVALID_NETWORK,0,200,0,0,NULL,NULL,seal_key(1),0,0,0,0,0,0);
    CHECK(boss_pay_count==4 && read_boss_health(&hp,&max,&life) && hp==start-400);
    PW_DEV(native_hit_original=saved_hit);original_apply_damage=saved_apply;api=saved;owner=saved_mod;
#if PATCHOULI_PLAYER
    puts("PASS player: collision rollback, one native payment, meteor/finale immunity and resume");
#else
    puts("PASS rc33 seal: Patchouli collision rollback, single native settlement, separate seal log, meteor/finale immunity and resume");
#endif
}
