/* ShieldManager's reviewed live layout, independent of Boss shield tuning.
 * Preserve a gun's remaining charge across aim release, death and transfer. */
typedef struct {
    uint32_t weapon,network,retiring_entity,retiring_network,retiring_unit;HfRef retiring_model;
    void *retiring_world;float health;bool known;ULONGLONG broken_until;
} BarrierChargeCache;
typedef struct {float health,maximum;bool broken;uintptr_t address;} BarrierChargeReading;
static BarrierChargeCache barrier_charges[128];
static bool barrier_previous_retired(BarrierChargeCache *charge)
{
    if (!charge->retiring_entity) return true;
    if (native_retirement_live(charge->retiring_entity,ally_barrier_entity,charge->retiring_network,
        charge->retiring_unit,charge->retiring_world)) return false;
    charge->retiring_entity=charge->retiring_network=charge->retiring_unit=0;charge->retiring_model=0;charge->retiring_world=NULL;return true;
}
static BarrierChargeCache *barrier_charge_cache(uint32_t weapon,bool create)
{
    if (equipment_resource(weapon)!=elemental_ally_entity) return NULL;
    uint32_t network=0;if (!read_value(describe_entity(weapon),16,&network,4)) return NULL;
    unsigned free_slot=128;
    for (unsigned i=0;i<128;++i) {
        BarrierChargeCache *entry=&barrier_charges[i];
        if (entry->weapon && ((api->is_authority && api->is_authority(owner,entry->weapon)<0) ||
            (entry->weapon==weapon && entry->network!=network))) memset(entry,0,sizeof *entry);
        if (entry->weapon==weapon && entry->network==network) return entry;
        if (!entry->weapon && free_slot==128) free_slot=i;
    }
    if (!create || free_slot==128) return NULL;
    barrier_charges[free_slot]=(BarrierChargeCache){.weapon=weapon,.network=network};
    return &barrier_charges[free_slot];
}
static bool read_barrier_charge(AllyBarrierState *state,BarrierChargeReading *out)
{
    const HfShieldManager *manager=hf_global_ShieldManager(owner);
    uint32_t (*map)[2],capacity,network=0,pair[2];void *bindings=NULL,*rows=NULL,*live=NULL;
    if (!shield_record || equipment_resource(state->entity)!=ally_barrier_entity ||
        !read_value(describe_entity(state->entity),16,&network,4) || (state->network && state->network!=network) ||
        !read_value(manager,offsetof(HfShieldManager,map),&map,sizeof map) || !map ||
        !read_value(manager,offsetof(HfShieldManager,capacity),&capacity,4) || !capacity || capacity>65536 ||
        !read_value(manager,offsetof(HfShieldManager,bindings),&bindings,sizeof bindings) || !bindings ||
        !read_value(manager,offsetof(HfShieldManager,rows),&rows,sizeof rows) || !rows ||
        !read_value(manager,offsetof(HfShieldManager,live),&live,sizeof live) || !live) return false;
    if (state->map_slot>=capacity || !read_value(map,state->map_slot*sizeof pair,pair,sizeof pair) || pair[0]!=state->entity || pair[1]>=capacity) {
        state->map_slot=UINT32_MAX;
        for (uint32_t i=0;i<capacity && state->map_slot==UINT32_MAX;i+=64u) {
            uint32_t batch[64][2];const unsigned count=capacity-i<64u ? capacity-i : 64u;
            if (!read_value(map,i*sizeof pair,batch,count*sizeof pair)) return false;
            for (unsigned j=0;j<count;++j) if (batch[j][0]==state->entity && batch[j][1]<capacity) {
                state->map_slot=i+j;memcpy(pair,batch[j],sizeof pair);break;
            }
        }
        if (state->map_slot==UINT32_MAX) return false;
    }
    const uint32_t index=pair[1];void *binding=NULL;uint32_t body=0;uint8_t broken=0;
    if (!read_value(bindings,index*sizeof binding,&binding,sizeof binding) || !binding ||
        !read_value(rows,index*0x88u,&body,4) || !body || (body&0xFFFFFFu)==0xFFFFFFu) return false;
    const HfShield *record=(const HfShield *)shield_record(binding);
    if (!read_value(record,offsetof(HfShield,durability),&out->maximum,4) || !isfinite(out->maximum) || out->maximum<=0 || out->maximum>1000000 ||
        !read_value(live,index*0x14u+2u,&broken,1) || broken>1 ||
        !read_value(live,index*0x14u+4u,&out->health,4) || !isfinite(out->health) || out->health<0 || out->health>out->maximum+1) return false;
    state->network=network;out->broken=broken!=0;out->address=(uintptr_t)live+index*0x14u+4u;return true;
}
