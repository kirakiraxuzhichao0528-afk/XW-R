"""Confirm the per-instance river flags actually reach the instances.

The river band is drawn entirely in the material from custom data, so if the
data is missing the rivers silently vanish - no error, nothing in the log.
This checks NumCustomDataFloats and counts instances carrying a nonzero flag.
"""
import unreal

WIDTH, HEIGHT, SEED = 24, 16, 777

for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(a, unreal.XWMapRenderer):
        unreal.EditorLevelLibrary.destroy_actor(a)

actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.XWMapRenderer, unreal.Vector(0, 0, 0))
actor.set_editor_property('use_kay_kit_meshes', True)
actor.set_editor_property('seed', SEED)
actor.set_editor_property('map_width', WIDTH)
actor.set_editor_property('map_height', HEIGHT)
actor.set_editor_property('target_land_ratio', 0.30)
actor.regenerate_from_stored_params()

layers = actor.get_components_by_class(
    unreal.HierarchicalInstancedStaticMeshComponent)

total_inst = 0
with_river = 0
edge_tally = [0] * 6
bad_slots = 0

for comp in layers:
    name = comp.get_name()
    n = comp.get_instance_count()
    if n == 0:
        continue
    slots = comp.get_editor_property('num_custom_data_floats')
    if slots != 7 and not name.startswith('KKD_'):
        unreal.log_warning('XW_RIVDATA %-34s slots=%s  <-- expected 7'
                           % (name, slots))
        bad_slots += 1
    total_inst += n

unreal.log_warning('XW_RIVDATA layers=%d instances=%d badSlots=%d'
                   % (len(layers), total_inst, bad_slots))

# Read the raw custom data array off each layer.
for comp in layers:
    n = comp.get_instance_count()
    if n == 0:
        continue
    try:
        data = comp.get_editor_property('per_instance_sm_custom_data')
    except Exception as exc:
        unreal.log_warning('XW_RIVDATA cannot read custom data: %s' % exc)
        break
    slots = comp.get_editor_property('num_custom_data_floats')
    if not data or slots != 7:
        continue
    for i in range(n):
        base = i * 7
        if base + 6 >= len(data):
            break
        flags = [data[base + k] for k in range(6)]
        if any(f > 0.5 for f in flags):
            with_river += 1
            for k in range(6):
                if flags[k] > 0.5:
                    edge_tally[k] += 1

unreal.log_warning('XW_RIVDATA instances with >=1 river edge: %d' % with_river)
unreal.log_warning('XW_RIVDATA per-direction tally E/NE/NW/W/SW/SE = %s'
                   % edge_tally)
unreal.log_warning('XW_RIVDATA total flagged edges = %d (each river edge is '
                   'written on BOTH sides, so this is ~2x the edge count)'
                   % sum(edge_tally))

# --- slot 6: may this instance carve the tile open? -------------------------
# Top tiles must be 1 (the water box fills the notch); skirts must be 0,
# otherwise each stacked layer gets a hollow notch with no water in it.
unreal.log_warning('XW_CARVE %-34s %8s %8s' % ('layer', 'carve=1', 'carve=0'))
bad = 0
for comp in layers:
    n = comp.get_instance_count()
    if n == 0 or comp.get_name().startswith('KKD_'):
        continue
    try:
        data = comp.get_editor_property('per_instance_sm_custom_data')
        slots = comp.get_editor_property('num_custom_data_floats')
    except Exception:
        continue
    if not data or slots != 7:
        continue
    ones = zeros = 0
    for i in range(n):
        b = i * 7 + 6
        if b >= len(data):
            break
        if data[b] > 0.5:
            ones += 1
        else:
            zeros += 1
    nm = comp.get_name()
    unreal.log_warning('XW_CARVE %-34s %8d %8d' % (nm, ones, zeros))
    is_skirt = 'hex_grass_bottom' in nm
    # ⚠️ Skirts DO carve once "river through stack" is on - that is exactly what
    # lets the channel pierce every stacked layer. The old assertion ("skirts
    # must never carve") predates that mode and would now fire on correct
    # output, so it is gone. Kept as an informational count instead.
    if is_skirt and ones > 0:
        unreal.log_warning('XW_CARVE   (skirt carving = river pierces stack)')
    # ⚠️ The river water boxes (KK_RiverSurface) are WATER, not terrain - they
    # fill the notch the carving opens, so carve=0 is correct for them. The old
    # rule only excluded layers with "water" in the name and this one is called
    # RiverSurface, so it started reporting a false violation the moment the
    # water preset began auto-filling the river material (before that, no river
    # material meant the layer never existed and the gap went unnoticed).
    is_water = 'water' in nm.lower() or 'riversurface' in nm.lower()
    if (not is_skirt) and zeros > 0 and not is_water:
        unreal.log_warning('XW_CARVE   *** top layer should carve ***')
        bad += 1
unreal.log_warning('XW_CARVE violations = %d' % bad)

unreal.EditorLevelLibrary.destroy_actor(actor)
unreal.log_warning('XW_RIVDATA ---- DONE ----')
