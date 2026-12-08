/* Local model attachments on the actual pickups. No collision geometry or
 * inventory fields belong to these meshes. Each client attaches its own. */
static HfRef equipment_meshes[2];
static struct {
    HfRef pickup;
    uint32_t entity, visual;
    unsigned style;
} equipment_details[24];

static void track_equipment_detail(const HfSpawnEvent *event)
{
    unsigned style;
    if (elemental_ally_entity && event->resource == elemental_ally_entity) style = 0;
    else if (experimental_pack_entity && event->resource == experimental_pack_entity) style = 1;
    else return;
    for (unsigned i = 0; i < sizeof equipment_details / sizeof equipment_details[0]; ++i) {
        if (equipment_details[i].entity == event->entity) return;
        if (equipment_details[i].entity) continue;
        equipment_details[i].pickup = event->resource;
        equipment_details[i].entity = event->entity;
        equipment_details[i].style = style;
        return;
    }
}

static void update_equipment_details(bool clear)
{
    if (!describe_entity || !unit_from_handle || !original_world_link || !set_local_position ||
        !set_local_rotation || !can_get_resource) return;
    static const float offsets[2][3] = {{0, .04f, .105f}, {0, .045f, .27f}};
    _Alignas(16) static const float rotation[4] = {0, 0, 0, 1};
    for (unsigned i = 0; i < sizeof equipment_details / sizeof equipment_details[0]; ++i) {
        const uint32_t entity = equipment_details[i].entity;
        if (!entity) continue;
        const unsigned style = equipment_details[i].style;
        const HfRef mesh = equipment_meshes[style];
        uint64_t resource;
        uint32_t stored;
        const void *descriptor = clear ? NULL : describe_entity(entity);
        if (!read_value(descriptor, 0, &resource, sizeof resource) || resource != equipment_details[i].pickup ||
            !read_value(descriptor, 8, &stored, sizeof stored) || stored != entity) {
            remove_visual_unit(equipment_details[i].visual, mesh);
            equipment_details[i].entity = equipment_details[i].visual = 0;
            continue;
        }
        if (equipment_details[i].visual || !can_get_resource(UNIT_RESOURCE_TYPE, mesh)) continue;
        const uint32_t parent_handle = entity_unit(entity);
        void *parent = parent_handle ? unit_from_handle(parent_handle) : NULL;
        void *world = NULL;
        float origin[3];
        if (!read_value(parent, 0x18, &world, sizeof world) || !world || !entity_position(entity, origin)) continue;
        const float pose[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, origin[0],origin[1],origin[2],1};
        const uint32_t visual = spawn_visual(world, mesh, pose);
        void *child = visual ? unit_from_handle(visual) : NULL;
        if (!child) continue;
        original_world_link(world, child, 0, parent, 0);
        set_local_position(visual, 0, offsets[style]);
        set_local_rotation(visual, 0, rotation);
        equipment_details[i].visual = visual;
    }
}
