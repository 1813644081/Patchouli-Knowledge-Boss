/* Production startup callbacks and private projectile rows, no running game. */
#include "../src/ring_warden.c"
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL startup %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned aborts,unhooks,writes;
static int package_state=HF_PACKAGE_LOADING;
static HfProjectileSettings projectiles[64];
static HfDamageInfo damages[1024];
static HfExplosionSettings explosions[64];
static unsigned hook_calls,card_requests,spawn_requests,weather_calls;
static void log_test(HfMod *m,const char *fmt,...)
#if PATCHOULI_PLAYER
{(void)m;(void)fmt;abort(); /* Even a rejected setup must not use the SDK logger. */}
#else
{(void)m;if(strstr(fmt,"declined runtime") || strstr(fmt,"encounter disabled"))++aborts;}
#endif
static int read_test(uintptr_t a,void *p,size_t n){if(!a)return 1;memcpy(p,(void *)a,n);return 0;}
static int write_test(uintptr_t a,const void *p,size_t n){if(!a)return 1;memcpy((void *)a,p,n);++writes;return 0;}
static uintptr_t no_function(HfMod *m,const char *n){(void)m;(void)n;return 0;}
static uintptr_t no_module(const char *n,size_t *s){(void)n;*s=0;return 0;}
static int no_code(uintptr_t a,const char *p){(void)a;(void)p;return 0;}
static int unhook_test(HfMod *m,uintptr_t a){(void)m;(void)a;++unhooks;return 0;}
static int load_test(HfMod *m,uint64_t p){(void)m;(void)p;return package_state;}
static uintptr_t round_test(uint32_t i){return i<64 ? (uintptr_t)&projectiles[i]:0;}
static uintptr_t damage_test(uint32_t i){return i<1024 ? (uintptr_t)&damages[i]:0;}
static uintptr_t blast_test(uint32_t i){return i<64 ? (uintptr_t)&explosions[i]:0;}
static uintptr_t component_none(const char *n,uint64_t e,uint32_t *stride){(void)n;(void)e;if(stride)*stride=0;return 0;}
static uintptr_t mapped_function(HfMod *m,const char *n){(void)m;(void)n;return (uintptr_t)0x12345;}
static uintptr_t mapped_module(const char *n,size_t *size){(void)n;*size=0x2000000;return 0x10000000;}
static int matches(uintptr_t a,const char *p){(void)a;(void)p;return 1;}
static int hook_test(HfMod *m,uintptr_t a,void *detour,void **original){(void)m;
 if (detour==(void *)sky_weather_property) {
    CHECK(a==0x102dd5e0u && original==(void **)&original_sky_property);
    CHECK(!weather_calls++ && mission_card_original && assassination_native_spawn_original);
 } else ++hook_calls;
 *original=(void *)(a+1);return 0;}
static int named_hook_test(HfMod *m,const char *name,void *d,void **original,int32_t priority)
{(void)m;(void)d;(void)original;(void)priority;if(!strcmp(name,"UpdateMissionCardDuration"))++card_requests;else if(!strcmp(name,"SpawnEntity"))++spawn_requests;else CHECK(false);return 0;}
static void named_originals(void)
{
#define SET(p) p=(typeof(p))(uintptr_t)0x54321
 SET(original_pick_patrol);SET(original_spawn_squad);SET(remove_entity);SET(original_pellet);SET(original_apply_damage);
 SET(original_request_explosion);SET(original_start_ability);SET(original_move_object);SET(original_update_unit);SET(original_world_link);PW_DEV(SET(native_hit_original));
#undef SET
}
static void rows(void)
{
 for(unsigned i=1;i<64;++i){projectiles[i]=(HfProjectileSettings){.type=i,.damage=500+i};*(uint32_t *)&explosions[i]=i;}
 for(unsigned i=1;i<1024;++i)damages[i]=(HfDamageInfo){.id=i,.standard_damage=35,.durable_damage=35};
 hand_bolt=1;laser_bolt=8;laser_damage=508;
 for(unsigned i=0;i<=MOON;++i){spell_bolts[i]=2+i;spell_damage[i]=502+i;}
 impact_bolts[0]=9;impact_bolts[1]=10;impact_damages[0]=709;impact_damages[1]=710;impact_blasts[0]=29;impact_blasts[1]=30;
 for(unsigned i=0;i<2;++i){projectiles[9+i].damage=spell_damage[i ? FIRE : MOON];projectiles[9+i].impact_explosion=29+i;explosions[29+i].damage=709+i;}
 meteor_probe_bolt=11;meteor_probe_damage=511;meteor_probe_blast=31;
 terrain_probe_bolt=12;terrain_probe_damage=512;terrain_probe_blast=32;
 motion_probe_bolt=13;motion_probe_damage=513;motion_probe_blast=33;
 flight_bolt=14;flight_damage=514;flight_blast=34;
 for(unsigned i=0;i<4;++i)explosions[31+i].damage=511+i;
 impact_rounds_ready=laser_configured=runtime_projectiles_ready=false;
}
int main(int argc,char **argv)
{
 HfApi mock={.size=sizeof mock,.read=read_test,.write=write_test,.log=log_test,.function=no_function,.module_base=no_module,
  .code_matches=no_code,.unhook=unhook_test,.load_package=load_test,.projectile_row=round_test,.damage_row=damage_test,.explosion_row=blast_test};
 const HfApi *ptr=&mock;owner=(HfMod *)&ptr;api=&mock;initialization_committed=true;
 (void)argc;(void)argv;
 ready(owner,HF_EVENT_GAME_LOADED,NULL);CHECK(!aborts && !unhooks && !runtime_core_ready);
 poll_runtime_startup(100);CHECK(!aborts && !unhooks && !runtime_core_ready && !hook_calls);
 named_originals();CHECK(runtime_named_hooks_ready(600));
 mock.function=mapped_function;mock.module_base=mapped_module;mock.code_matches=matches;mock.hook=hook_test;mock.hook_function=named_hook_test;mock.component_record=component_none;
 boss_hud_screen=1;
 poll_runtime_startup(600);CHECK(!runtime_core_ready && card_requests==1 && spawn_requests==1 && hook_calls);
 const unsigned installed=hook_calls;
 poll_runtime_startup(1100);CHECK(!runtime_core_ready && card_requests==1 && spawn_requests==1 && hook_calls==installed);
 mission_card_original=(HfFn_UpdateMissionCardDuration)(uintptr_t)0x33333;
 assassination_native_spawn_original=(HfFn_SpawnEntity)(uintptr_t)0x44444;
 CHECK(!weather_calls && !original_sky_property);
 poll_runtime_startup(1600);CHECK(weather_calls==1 && (uintptr_t)original_sky_property==0x102dd5e1u);
 CHECK(runtime_core_ready && !runtime_projectiles_ready && !encounter_can_begin() && hook_calls==installed && !unhooks);
 puts("PASS startup: actual late main/card/spawn hook delivery; no cancellation, duplicate hooks or premature readiness");
 rows();prepare_impact_rounds();CHECK(!impact_rounds_ready && !writes);
 package_state=HF_PACKAGE_RESIDENT;prepare_impact_rounds();CHECK(impact_rounds_ready);
 CHECK(projectiles[9].damage==spell_damage[MOON] && projectiles[10].damage==spell_damage[FIRE]);
 CHECK(damages[709].standard_damage==9 && damages[710].standard_damage==17 && projectiles[10].velocity==70);
 puts("PASS startup: package loading waits, separate contact/explosion damage rows configure successfully");
 impact_rounds_ready=false;unsigned saved=writes;projectiles[9].damage=709;prepare_impact_rounds();CHECK(!impact_rounds_ready && writes==saved);projectiles[9].damage=spell_damage[MOON];
 explosions[29].damage=710;prepare_impact_rounds();CHECK(!impact_rounds_ready && writes==saved);explosions[29].damage=709;
 DWORD old_protection;CHECK(VirtualProtect(&damages[709],sizeof damages[709],PAGE_READONLY,&old_protection));
 prepare_impact_rounds();CHECK(!impact_rounds_ready && writes==saved);DWORD ignored;CHECK(VirtualProtect(&damages[709],sizeof damages[709],old_protection,&ignored));
 rows();package_state=HF_PACKAGE_LOADING;
 projectiles_ready(owner,HF_EVENT_PROJECTILES_READY,NULL);poll_runtime_startup(2200);CHECK(!runtime_projectiles_ready && !encounter_can_begin());
 entities_ready(owner,HF_EVENT_ENTITIES_READY,NULL);CHECK(runtime_entities_seen && !runtime_records_ready);poll_runtime_startup(2800);CHECK(!encounter_can_begin());
 runtime_records_ready=true;runtime_retry_at=0;poll_runtime_startup(3400);CHECK(!runtime_projectiles_ready && laser_configured && !impact_rounds_ready && !encounter_can_begin());
 package_state=HF_PACKAGE_RESIDENT;poll_runtime_startup(4000);CHECK(runtime_projectiles_ready && encounter_can_begin());
 CHECK(projectiles[14].velocity==flight_query_speed && projectiles[14].lifetime==1.05f);
 CHECK(!damages[514].standard_damage && !damages[514].durable_damage && !damages[514].stagger);
 CHECK(projectiles[terrain_probe_bolt].velocity==1500 && projectiles[motion_probe_bolt].velocity==motion_query_speed);
 saved=writes;poll_runtime_startup(4600);CHECK(writes==saved && hook_calls==installed);
 projectiles_ready(owner,HF_EVENT_PROJECTILES_READY,NULL);CHECK(!runtime_projectiles_ready && !encounter_can_begin());poll_runtime_startup(5200);CHECK(encounter_can_begin());
 CHECK(!aborts && !unhooks && weather_calls==1);
 puts("PASS startup: projectile-before-entity ordering; pending/read-only identity refusal; resource loading recovery and data reload; all spawn gates remain enforced");
 return 0;
}
