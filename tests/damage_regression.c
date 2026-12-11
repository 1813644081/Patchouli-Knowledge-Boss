#define PATCHOULI_DIAGNOSTICS 1
#include "../src/ring_warden.c"
#define CHECK(x) do {if (!(x)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}} while (0)
static uint8_t descriptor[24];
static unsigned received_logs,apply_logs,listeners,motion_logs,motion_calls;
static int fixture_read(uintptr_t at,void *out,size_t bytes) {if (!at) return 1;memcpy(out,(void *)at,bytes);return 0;}
static void fixture_log(HfMod *mod,const char *format,...)
{(void)mod;received_logs+=!strncmp(format,"[DAMAGE-RPC] rx",15);apply_logs+=!strncmp(format,"[DAMAGE-APPLY]",14);
motion_logs+=!strncmp(format,"[MOTION-AUDIT]",14);}
static uint32_t fixture_state(HfMod *mod) {(void)mod;return HF_STATE_MISSION;}
static int fixture_authority(HfMod *mod,uint32_t entity) {(void)mod;(void)entity;return 1;}
static HfEngineCore fixture_core;
static void *fixture_core_ptr=&fixture_core;
static uint8_t fixture_object[32],fixture_world[8];
static void *fixture_worlds[1]={fixture_world};
static void *fixture_unit(uint32_t unit) {return unit==90 ? fixture_object : NULL;}
static HfRef fixture_resource(uint32_t unit) {return unit==90 ? unit_resource : 0;}
static uintptr_t fixture_global(HfMod *mod,const char *name)
{(void)mod;return !strcmp(name,"EngineCore") ? (uintptr_t)&fixture_core_ptr : 0;}
static uint32_t fixture_resolve(HfMod *mod,uint32_t network) {(void)mod;return network==77 ? 42 : 0;}
static uint8_t *fixture_descriptor(uint32_t entity) {return entity==42 ? descriptor : NULL;}
static int fixture_listener(HfMod *mod,uint32_t id,HfRpcListener callback,void *data,int32_t priority)
{(void)mod;(void)id;(void)data;(void)priority;CHECK(callback==audit_native_damage_rpc);++listeners;return 0;}
static void fixture_motion(void *manager,uint32_t index,float dt,uint64_t r9,uint64_t s5,uint64_t s6)
{
    (void)dt;(void)r9;(void)s5;(void)s6;++motion_calls;
    float *result=(float *)((uint8_t *)((HfMotionManager *)manager)->positions+index*0xA4u);
    result[0]+=0.03f;
}
static void check_motion_observation(void)
{
    fixture_core.world_count=1;fixture_core.worlds=fixture_worlds;
    memcpy(fixture_object+24,&fixture_worlds[0],8);
    unit_from_handle=fixture_unit;unit_resource_name=fixture_resource;unit_resource=0xABCD;
    float positions[0xA4/4]={10,20,30},sources[0x2C/4]={10,20,30};
    uint8_t records[0x84]={0};void *descriptors[]={descriptor};
    const int32_t parent=-1;memcpy(records+0x3C,&parent,4);
    HfMotionManager manager={.count=1,.descriptors=descriptors,.positions=positions,.sources=sources,.records=records};
    boss.entity=42;boss.network=77;boss.phase=2;combat_epoch=100;
    memcpy(descriptor,&boss_resource,8);memcpy(descriptor+12,&(uint32_t){90},4);memcpy(descriptor+20,&(uint32_t){1},4);
    InterlockedExchange(&hover_motion_index,1);
    const float planned[3]={11,22,33};
    for (unsigned i=0;i<3;++i) {LONG bits;memcpy(&bits,planned+i,4);InterlockedExchange(&flight_coordinates[i],bits);}
    CHECK(motion_matches(descriptors,0));
    for (unsigned offset=0;offset<=20;offset+=4) {
        if (offset==4) continue;
        uint32_t saved;memcpy(&saved,descriptor+offset,4);
        const uint32_t bad=offset==12 || offset==20 ? 0 : saved+1;memcpy(descriptor+offset,&bad,4);
        CHECK(!motion_matches(descriptors,0));memcpy(descriptor+offset,&saved,4);
    }
    CHECK(!audit_motion_begin(&manager,1,.016f).active);
    CHECK(!audit_motion_begin(&manager,0,NAN).active);
    CHECK(!audit_motion_begin(&manager,0,.13f).active);
    MotionAudit a=audit_motion_begin(&manager,0,.016f);CHECK(a.active && a.unit==90 && a.parent==-1);
    const HfMotionManager original_manager=manager;uint8_t original_records[sizeof records];memcpy(original_records,records,sizeof records);
    motion_audit_next=0;audit_motion_end(&a,&manager,0);CHECK(motion_logs==1);
    CHECK(!memcmp(positions,(float[3]){10,20,30},12) && !memcmp(sources,(float[3]){10,20,30},12));
    CHECK(!memcmp(&manager,&original_manager,sizeof manager) && !memcmp(records,original_records,sizeof records));
    audit_motion_end(&a,&manager,0);CHECK(motion_logs==1); // rate limit
    motion_audit_next=0;++combat_epoch;audit_motion_end(&a,&manager,0);CHECK(motion_logs==1);--combat_epoch;
    memcpy(descriptor+12,&(uint32_t){91},4);audit_motion_end(&a,&manager,0);CHECK(motion_logs==1);
    memcpy(descriptor+12,&(uint32_t){90},4);
    manager.sources=NULL;audit_motion_end(&a,&manager,0);CHECK(motion_logs==1);manager.sources=sources;
    positions[0]=NAN;audit_motion_end(&a,&manager,0);CHECK(motion_logs==1);positions[0]=10;
    original_move_object=fixture_motion;motion_audit_next=0;
    move_object(&manager,0,.016f,1,2,3);
    CHECK(motion_calls==1 && motion_logs==2 && positions[0]>10.02f && positions[0]<10.04f && !memcmp(sources,(float[3]){10,20,30},12));
    // Reused entity with a different resource is passed through only once.
    memcpy(descriptor,&(HfRef){0xCAFE},8);positions[0]=10;motion_audit_next=0;
    move_object(&manager,0,.016f,1,2,3);CHECK(motion_calls==2 && motion_logs==2 && positions[0]<10.04f);
    memcpy(descriptor,&boss_resource,8);InterlockedExchange(&hover_motion_index,0);
}
int main(void)
{
    HfApi mock={.size=sizeof(HfApi),.read=fixture_read,.log=fixture_log,.game_state=fixture_state,.entity_of_network=fixture_resolve,
        .is_authority=fixture_authority,.global=fixture_global,.rpc_listen=fixture_listener};
    const HfApi *pointer=&mock;owner=(HfMod *)&pointer;api=&mock;initialization_committed=true;runtime_core_ready=true;
    describe_entity=fixture_descriptor;boss_resource=0xB00;
    memcpy(descriptor,&boss_resource,8);memcpy(descriptor+8,&(uint32_t){42},4);memcpy(descriptor+16,&(uint32_t){77},4);
    int32_t values[4]={77,300,4,100};HfRpcArg args[4];
    for (unsigned i=0;i<4;++i) args[i]=(HfRpcArg){.kind=HF_RPC_KIND_INT,.size=4,.value=&values[i]};
    HfRpcEvent event={.sender=1234,.rpc=HF_RPC_SYNCED_HEALTH_DAMAGE_REQUEST,.count=4,.args=args};
    CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1 && received_logs==1);
    const HfRpcEvent unchanged=event;HfRpcArg unchanged_args[4];memcpy(unchanged_args,args,sizeof args);
    for (unsigned i=0;i<3;++i) {event.count=i;CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP);}
    event=unchanged;args[0].kind=HF_RPC_KIND_FLOAT;CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1);
    args[0]=unchanged_args[0];args[0].size=2;CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1);
    args[0]=unchanged_args[0];args[0].value=NULL;CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1);
    args[0]=unchanged_args[0];values[0]=78;CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1);
    values[0]=77;memcpy(descriptor,&(HfRef){0xCAFE},8);CHECK(audit_native_damage_rpc(owner,&event,NULL)==HF_RPC_KEEP && damage_audit_rpc_count==1);
    memcpy(descriptor,&boss_resource,8);CHECK(!memcmp(args,unchanged_args,sizeof args));
    register_damage_audit(owner);CHECK(listeners==4);
    DamageAudit trace=audit_damage_begin(42,0,3,4,300);CHECK(trace.active && !trace.have_before && trace.amount==300);
    trace.decision="invulnerable";audit_damage_end(&trace);CHECK(damage_audit_apply_count==1 && apply_logs==1);
    trace=audit_damage_begin(43,0,3,4,300);CHECK(!trace.active);
    check_motion_observation();
    puts("PASS: actual diagnostic damage RPC keeps native packets; no replay/send; boss motion identity rejects resource/network/unit/live conflicts; read-only raw motion observation, epoch/reentry/buffer/finite guards, rate limit, original MoveObject called once");
    return 0;
}
