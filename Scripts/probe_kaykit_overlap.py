"""Find solid tiles that occupy the same space - the cause of surface flicker.

Two opaque meshes sharing a Z band in the same hex column z-fight: the GPU has
no tie-breaker, so the surface shimmers as the camera moves. That is exactly
what the coastline was doing.

This walks every KayKit HISM layer, converts each instance to the world Z band
it actually fills (mesh bounds x instance scale), buckets instances by hex
column, and reports every overlapping pair of *opaque* blocks.

Water layers (suffix _W) and the river water boxes are excluded on purpose -
they are meant to sit inside the terrain.
"""
import unreal

WIDTH, HEIGHT, SEED = 30, 20, 777
LAND_RATIO = 0.35

# Two bands must share more than this many cm to count as an overlap.
OVERLAP_EPS = 1.0
# Instances closer than this in XY belong to the same hex column.
COLUMN_EPS = 5.0


def fresh_renderer():
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if isinstance(a, unreal.XWMapRenderer):
            unreal.EditorLevelLibrary.destroy_actor(a)
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.XWMapRenderer, unreal.Vector(0, 0, 0))
    actor.set_editor_property('use_kay_kit_meshes', True)
    actor.set_editor_property('seed', SEED)
    actor.set_editor_property('map_width', WIDTH)
    actor.set_editor_property('map_height', HEIGHT)
    actor.set_editor_property('target_land_ratio', LAND_RATIO)
    actor.regenerate_from_stored_params()
    return actor


def zband(mesh, inst_z, scale_z):
    """World Z range this instance fills."""
    b = mesh.get_bounds()
    lo = (b.origin.z - b.box_extent.z) * scale_z
    hi = (b.origin.z + b.box_extent.z) * scale_z
    return (inst_z + min(lo, hi), inst_z + max(lo, hi))


actor = fresh_renderer()
layers = actor.get_components_by_class(
    unreal.HierarchicalInstancedStaticMeshComponent)

columns = {}
skipped = []
for comp in layers:
    name = comp.get_name()
    n = comp.get_instance_count()
    if n == 0:
        continue
    # Decor, water surfaces and river boxes are allowed to interpenetrate.
    if name.startswith('KKD_') or name.endswith('_W') or 'Cube' in name:
        skipped.append('%s(%d)' % (name, n))
        continue
    mesh = comp.get_editor_property('static_mesh')
    if not mesh:
        continue
    # hex_water is the sea surface slab. It floats above the sea bed by design,
    # and when no water material is assigned it lands in a plain terrain layer
    # with no _W suffix - so filter it by mesh, not by layer name.
    if mesh.get_name() == 'hex_water':
        skipped.append('%s(%d)' % (name, n))
        continue
    for i in range(n):
        t = comp.get_instance_transform(i, world_space=False)
        loc, scl = t.translation, t.scale3d
        lo, hi = zband(mesh, loc.z, scl.z)
        key = (round(loc.x / COLUMN_EPS), round(loc.y / COLUMN_EPS))
        columns.setdefault(key, []).append((lo, hi, name, mesh.get_name()))

unreal.log_warning('XW_OVL layers=%d columns=%d  skipped=%s'
                   % (len(layers), len(columns), ','.join(skipped) or '-'))

pairs = 0
exact = 0
tally = {}
samples = []
for key, items in columns.items():
    items.sort()
    for i in range(len(items)):
        for j in range(i + 1, len(items)):
            lo1, hi1, n1, m1 = items[i]
            lo2, hi2, n2, m2 = items[j]
            share = min(hi1, hi2) - max(lo1, lo2)
            if share <= OVERLAP_EPS:
                continue
            pairs += 1
            if abs(lo1 - lo2) < 0.5 and abs(hi1 - hi2) < 0.5:
                exact += 1
            k = '%s + %s' % (m1, m2)
            tally[k] = tally.get(k, 0) + 1
            if len(samples) < 8:
                samples.append(
                    'col(%6.0f,%6.0f)  %-22s z[%7.1f,%7.1f]  vs  %-22s '
                    'z[%7.1f,%7.1f]  share=%.1f'
                    % (key[0] * COLUMN_EPS, key[1] * COLUMN_EPS,
                       m1, lo1, hi1, m2, lo2, hi2, share))

unreal.log_warning('XW_OVL overlapping opaque pairs = %d  (of which exact '
                   'duplicates = %d)' % (pairs, exact))
for k in sorted(tally, key=lambda x: -tally[x]):
    unreal.log_warning('XW_OVL   %-50s %d' % (k, tally[k]))
for s in samples:
    unreal.log_warning('XW_OVL   %s' % s)

# --- the opposite failure: removing a skirt could leave a hole --------------
# Within one hex column the solid blocks must form an unbroken stack. A gap
# between two of them is a see-through slot in the cliff face.
gaps = 0
gap_samples = []
for key, items in columns.items():
    bands = sorted((lo, hi) for lo, hi, _n, _m in items)
    merged = [list(bands[0])]
    for lo, hi in bands[1:]:
        if lo <= merged[-1][1] + OVERLAP_EPS:
            merged[-1][1] = max(merged[-1][1], hi)
        else:
            gaps += 1
            if len(gap_samples) < 6:
                gap_samples.append(
                    'col(%6.0f,%6.0f)  gap z[%7.1f,%7.1f]  (%.1f cm)'
                    % (key[0] * COLUMN_EPS, key[1] * COLUMN_EPS,
                       merged[-1][1], lo, lo - merged[-1][1]))
            merged.append([lo, hi])

unreal.log_warning('XW_OVL vertical gaps inside a column = %d' % gaps)
for s in gap_samples:
    unreal.log_warning('XW_OVL   %s' % s)

unreal.EditorLevelLibrary.destroy_actor(actor)
unreal.log_warning('XW_OVL ---- DONE ----')
