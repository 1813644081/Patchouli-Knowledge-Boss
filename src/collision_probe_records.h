/* add_damage(scale=0) keeps the donor's damage. A probe becomes harmless only
 * after its exact private damage link and zeroed settings have been verified. */
static bool prepare_collision_probe(uint32_t projectile,uint32_t damage_id,uint32_t explosion)
{
    if (!projectile || !damage_id || !explosion || !api->projectile_row || !api->damage_row || !api->explosion_row) return false;
    const uintptr_t at=api->projectile_row(projectile),damage_at=api->damage_row(damage_id),blast_at=api->explosion_row(explosion);
    HfProjectileSettings round;HfDamageInfo damage;HfExplosionSettings blast;uint32_t blast_type=0;
    if (!read_value((void *)at,0,&round,sizeof round) || round.type!=projectile || round.damage!=damage_id ||
        !read_value((void *)damage_at,0,&damage,sizeof damage) || damage.id!=damage_id ||
        !read_value((void *)blast_at,0,&blast,sizeof blast) || blast.damage!=damage_id) return false;
    memcpy(&blast_type,&blast,4);if (blast_type!=explosion) return false;
    round.velocity=1500;round.lifetime=.25f;round.gravity=round.drag=round.lifetime_variance=0;
    round.spawn_effect=round.flight_effect=round.expiry_explosion=round.ricochets=0;
    round.impact_explosion=explosion;
    damage.standard_damage=damage.durable_damage=damage.demolition=damage.push_force=damage.stagger=0;
    damage.status_1_type=damage.status_2_type=damage.status_3_type=damage.status_4_type=0;
    damage.status_1_strength=damage.status_2_strength=damage.status_3_strength=damage.status_4_strength=0;
    /* Damage first: a failed projectile configuration must never leave a
     * newly armed probe pointing at an unverified donor-damage copy. */
    return record_write_verified(damage_at,&damage,sizeof damage) && record_write_verified(at,&round,sizeof round);
}
