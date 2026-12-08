static bool prepare_meteor_probe(void)
{
    if (meteor_probe_ready) return true;
    meteor_probe_ready=prepare_collision_probe(meteor_probe_bolt,meteor_probe_damage,meteor_probe_blast);
    return meteor_probe_ready;
}

static void probe_meteor_ground(void *system,float x,float y,float ceiling,ULONGLONG now)
{
    if (!prepare_meteor_probe()) return;
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) {
        MeteorWarning *mark=&meteor_warnings[i];
        if (InterlockedCompareExchange(&mark->state,-1,0)!=0) continue;
        mark->point[0]=x;mark->point[1]=y;mark->point[2]=ceiling;
        mark->ceiling=ceiling;mark->start=now;mark->fired=0;mark->light=UINT_MAX;
        InterlockedExchange(&mark->state,1);
        const float ray[3]={0,0,-1};
        /* This is an invisible, harmless native collision query. Its private
         * explosion request is intercepted before the engine creates it. */
        fire_projectile(system,meteor_probe_bolt,mark->point,ray,boss.entity,0,0);
        return;
    }
}

static void meteor_probe_contact(const float point[3])
{
    float hit[3];
    if (!read_value(point,0,hit,sizeof hit)) return;
    for (unsigned a=0;a<3;++a) if (!isfinite(hit[a]) || fabsf(hit[a])>100000) return;
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) {
        MeteorWarning *mark=&meteor_warnings[i];
        if (mark->state!=1 || fabsf(mark->point[0]-hit[0])>.25f || fabsf(mark->point[1]-hit[1])>.25f ||
            hit[2]>mark->ceiling || mark->ceiling-hit[2]>375) continue;
        if (InterlockedCompareExchange(&mark->state,-1,1)!=1) continue;
        memcpy(mark->point,hit,sizeof hit);mark->start=GetTickCount64();
        InterlockedExchange(&mark->state,2);
        return;
    }
}

static void clear_meteor_warnings(void)
{
    remove_visual_unit(meteor_overhead_unit,meteor_overhead_resource);
    meteor_overhead_unit=0;meteor_overhead_fade_at=0;meteor_overhead_radius=0;
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) {
        MeteorWarning *mark=&meteor_warnings[i];
        if (mark->unit && mark->light<METEOR_LIGHT_STEPS)
            remove_visual_unit(mark->unit,meteor_warning_resources[mark->light]);
        mark->unit=0; InterlockedExchange(&mark->state,0);
    }
    if (host_mission() && api->share_set)
        for (unsigned batch=0;batch<METEOR_WARNING_LIMIT/4;++batch)
            encounter_share_set(owner,meteor_warning_share_key+batch,NULL,0);
    meteor_next_share=0;
}

static void tick_meteor_warnings(ULONGLONG now)
{
    HfProjectileSystem *system=hf_global_ProjectileSystem(owner);
    const bool host=host_simulates_boss();
    if (!host && api->share_get) {
        for (unsigned batch=0;batch<METEOR_WARNING_LIMIT/4;++batch) {
            MeteorWarningNet packet[4];
            const bool available=encounter_share_get(owner,meteor_warning_share_key+batch,packet,sizeof packet)==sizeof packet;
            for (unsigned j=0;j<4;++j) {
                MeteorWarning *mark=&meteor_warnings[batch*4+j];
                const uint32_t clock=available ? packet[j].clock : 0;
                const uint32_t elapsed=(combat_host_tick(now)-(clock&0x7FFFFFFFu))&0x7FFFFFFFu;
                bool valid=combat_clock_valid && clock && elapsed<10000u;
                for (unsigned a=0;a<3 && valid;++a) valid=isfinite(packet[j].point[a]) && fabsf(packet[j].point[a])<100000;
                if (!valid) {
                    if (mark->unit && mark->light<METEOR_LIGHT_STEPS) remove_visual_unit(mark->unit,meteor_warning_resources[mark->light]);
                    mark->unit=0;InterlockedExchange(&mark->state,0);continue;
                }
                memcpy(mark->point,packet[j].point,sizeof mark->point);
                if (clock&0x80000000u) {mark->fired=now-elapsed;InterlockedExchange(&mark->state,3);}
                else {mark->start=now-elapsed;InterlockedExchange(&mark->state,2);}
            }
        }
    }
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) {
        MeteorWarning *mark=&meteor_warnings[i];
        LONG state=InterlockedCompareExchange(&mark->state,0,0);
        if (state<=0) continue;
        if ((state==1 && now-mark->start>500u) || (state==3 && now-mark->fired>2500u)) {
            if (mark->unit && mark->light<METEOR_LIGHT_STEPS) remove_visual_unit(mark->unit,meteor_warning_resources[mark->light]);
            mark->unit=0; InterlockedExchange(&mark->state,0);continue;
        }
        if (state==1) continue;
        if (state==2 && now-mark->start>=METEOR_WARNING_MS && system && host) {
            const float angle=FULL_TURN*(float)i/METEOR_WARNING_LIMIT+.37f;
            const float origin[3]={mark->point[0]+80*cosf(angle),mark->point[1]+80*sinf(angle),mark->point[2]+120};
            const float length=sqrtf(80.0f*80.0f+120.0f*120.0f);
            const float ray[3]={(mark->point[0]-origin[0])/length,(mark->point[1]-origin[1])/length,-120.0f/length};
            fire_round(system,impact_bolts[1],origin,ray);
            mark->fired=now;InterlockedExchange(&mark->state,3);state=3;
        }
        /* Vox-Engine style: one persistent ground glow at the predicted
         * impact point. It does not shrink; it only brightens as the missile
         * gets closer, then stays at full brightness through the impact. */
        const float progress=state==2 ? clampf((float)(now-mark->start)/METEOR_WARNING_MS,0,1) : 1.0f;
        const unsigned light=(unsigned)(progress*(METEOR_LIGHT_STEPS-1));
        if (light!=mark->light || !mark->unit) {
            if (mark->unit && mark->light<METEOR_LIGHT_STEPS) remove_visual_unit(mark->unit,meteor_warning_resources[mark->light]);
            const float point[3]={mark->point[0],mark->point[1],mark->point[2]+.055f};
            mark->light=light;
            mark->unit=ground_visual(meteor_warning_resources[light],point,9.0f,true);
            if (mark->unit) toggle_unit_hit_actors(mark->unit,false);
        }
    }
    {
        float points[METEOR_WARNING_LIMIT][3],center[3],radius;
        unsigned count=0;
        for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i)
            if (meteor_warnings[i].state==2 || meteor_warnings[i].state==3)
                memcpy(points[count++],meteor_warnings[i].point,sizeof points[0]);
        if (encounter_overhead_bounds(points,count,9.0f,center,&radius)) {
            /* Same GLB contour, an independent transparent native shader.
             * Alpha fades after the last native impact; size stays covering. */
            const float scale=encounter_overhead_scale(radius,1);
            meteor_overhead_fade_at=0;meteor_overhead_radius=radius;
            if (meteor_overhead_unit && (!unit_from_handle || !unit_from_handle(meteor_overhead_unit))) meteor_overhead_unit=0;
            if (!meteor_overhead_unit) {
                meteor_overhead_unit=ground_visual(meteor_overhead_resource,center,scale,true);
                if (meteor_overhead_unit) toggle_unit_hit_actors(meteor_overhead_unit,false);
            } else if (set_local_position && set_local_scale) {
                const float size[3]={scale,scale,scale};
                set_local_position(meteor_overhead_unit,0,center);
                set_local_scale(meteor_overhead_unit,0,size);
            }
        } else {
            if (meteor_overhead_unit) {
                if (!meteor_overhead_fade_at) meteor_overhead_fade_at=now;
                const float alpha=1-clampf((float)(now-meteor_overhead_fade_at)/600,0,1);
                const float scale=encounter_overhead_scale(meteor_overhead_radius,alpha);
                if (alpha<=0) {remove_visual_unit(meteor_overhead_unit,meteor_overhead_resource);meteor_overhead_unit=0;}
                else if (set_local_scale) {const float size[3]={scale,scale,scale};set_local_scale(meteor_overhead_unit,0,size);}
            }
        }
    }
    if (host && api->share_set && now>=meteor_next_share) {
        meteor_next_share=now+100u;
        for (unsigned batch=0;batch<METEOR_WARNING_LIMIT/4;++batch) {
            MeteorWarningNet packet[4]={0};
            for (unsigned j=0;j<4;++j) {
                const MeteorWarning *mark=&meteor_warnings[batch*4+j];
                if (mark->state!=2 && mark->state!=3) continue;
                memcpy(packet[j].point,mark->point,sizeof packet[j].point);
                packet[j].clock=(((uint32_t)(mark->state==2 ? mark->start : mark->fired)&0x7FFFFFFEu)|1u) |
                    (mark->state==3 ? UINT32_C(0x80000000) : 0u);
            }
            encounter_share_set(owner,meteor_warning_share_key+batch,packet,sizeof packet);
        }
    }
}

static void finish_meteor_warning(const float point[3])
{
    for (unsigned i=0;i<METEOR_WARNING_LIMIT;++i) {
        MeteorWarning *mark=&meteor_warnings[i];
        if (mark->state!=3 || fabsf(mark->point[0]-point[0])>.4f || fabsf(mark->point[1]-point[1])>.4f) continue;
        if (mark->unit && mark->light<METEOR_LIGHT_STEPS) remove_visual_unit(mark->unit,meteor_warning_resources[mark->light]);
        mark->unit=0;InterlockedExchange(&mark->state,0);return;
    }
}
