"""Verify the KayKit render path actually emits instances.

Spawns a renderer in a scratch level, switches it to the KayKit path, rebuilds
from a fixed seed, then counts instances per HISM layer. Compiling proves
nothing about whether tiles were placed, so this counts them.
"""
import unreal

WIDTH, HEIGHT, SEED = 24, 16, 777
EXPECTED = WIDTH * HEIGHT

world = unreal.EditorLevelLibrary.get_editor_world()
assert world, 'no editor world'

# Clean out renderers from any previous run.
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(a, unreal.XWMapRenderer):
        unreal.EditorLevelLibrary.destroy_actor(a)

actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.XWMapRenderer, unreal.Vector(0, 0, 0))
assert actor, 'could not spawn XWMapRenderer'

# The bool's python name differs between UE versions; try the known spellings.
flag_set = False
for prop in ('b_use_kay_kit_meshes', 'use_kay_kit_meshes',
             'bUseKayKitMeshes', 'use_kaykit_meshes'):
    try:
        actor.set_editor_property(prop, True)
        unreal.log_warning('XW_VERIFY flag set via "%s"' % prop)
        flag_set = True
        break
    except Exception:
        continue
assert flag_set, 'could not find the KayKit toggle property'

actor.set_editor_property('seed', SEED)
actor.set_editor_property('map_width', WIDTH)
actor.set_editor_property('map_height', HEIGHT)
actor.set_editor_property('target_land_ratio', 0.30)

actor.regenerate_from_stored_params()

layers = actor.get_components_by_class(
    unreal.HierarchicalInstancedStaticMeshComponent)
unreal.log_warning('XW_VERIFY HISM layers: %d' % len(layers))

top_total, skirt_total, decor_total, river_total, seabed_total = 0, 0, 0, 0, 0
rows = []
for comp in layers:
    name = comp.get_name()
    n = comp.get_instance_count()
    if n == 0:
        continue
    mesh = comp.static_mesh
    mat = comp.get_material(0)
    rows.append((name, n,
                 mesh.get_name() if mesh else '<none>',
                 mat.get_name() if mat else '<none>'))
    if name.startswith('KKD_'):
        decor_total += n
    elif ('hex_grass' in name
          and any(name.endswith('_' + t) for t in ('Ocean', 'Coast', 'Lake'))):
        # Sea bed: a land mesh placed UNDER water tiles, so it is an extra
        # layer, not the tile's own top face. Counting it as a top tile made
        # the total overshoot by exactly the water-tile count.
        seabed_total += n
    elif name == 'KK_RiverSurface' or name == 'KK_River':
        # River bars sit on tile EDGES, not on tiles - one per river edge.
        river_total += n
    elif 'hex_grass_bottom' in name:
        # Stacking skirts fill cliff sides; there is one per extra tier,
        # so these are NOT one-per-tile and must not count toward coverage.
        skirt_total += n
    else:
        top_total += n
base_total = top_total

rows.sort(key=lambda r: -r[1])
unreal.log_warning('XW_VERIFY %-34s %7s  %-26s %s'
                   % ('layer', 'count', 'mesh', 'material'))
for name, n, mesh, mat in rows:
    unreal.log_warning('XW_VERIFY %-34s %7d  %-26s %s' % (name, n, mesh, mat))

unreal.log_warning('XW_VERIFY top tiles = %d (expected %d)  %s'
                   % (top_total, EXPECTED,
                      'OK' if top_total == EXPECTED else '*** MISMATCH ***'))
unreal.log_warning('XW_VERIFY river water  = %d' % river_total)
unreal.log_warning('XW_VERIFY sea bed     = %d' % seabed_total)
unreal.log_warning('XW_VERIFY cliff skirts = %d' % skirt_total)
unreal.log_warning('XW_VERIFY decorations = %d' % decor_total)
unreal.log_warning('XW_VERIFY total instances = %d'
                   % (top_total + skirt_total + decor_total + river_total + seabed_total))

# Vertical spread tells us whether the relief actually varies.
zs = []
for comp in layers:
    for i in range(comp.get_instance_count()):
        xf = comp.get_instance_transform(i, world_space=False)
        zs.append(xf.translation.z)
if zs:
    unreal.log_warning('XW_VERIFY instance Z range: %.1f .. %.1f (spread %.1f)'
                       % (min(zs), max(zs), max(zs) - min(zs)))

unreal.EditorLevelLibrary.destroy_actor(actor)
unreal.log_warning('XW_VERIFY ---- DONE ----')
