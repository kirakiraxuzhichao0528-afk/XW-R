"""Drive every water preset and read back what actually landed.

Checks three things the details panel cannot show:
  1. each preset resolves to real assets (a wrong path is silent - LoadObject
     returns null and the slot keeps its old value);
  2. the sea-bed depth does NOT follow the style any more (2026-09-16): it keeps
     its own default of 500, deeper than every style's Shallow Damping Depth
     (Lightweight 100 / Classic 250 / Fantasy 300 / Pirate 100 / Retro 400);
  3. the river slot honours the "_River variant" switch.

Also confirms MPC_GlobalEnvironment's Sun Light Direction is actually driven -
its default is (0,0,1), which points the water's specular straight up.

Expected values measured 2026-09-15 by Scripts/probe_water_demo.py.
"""
import unreal

WIDTH, HEIGHT, SEED = 20, 14, 777

# enum name -> style
EXPECT = [
    ('LIGHTWEIGHT', 'Lightweight'),
    ('CLASSIC', 'Classic'),
    ('FANTASY', 'Fantasy'),
    ('PIRATE', 'Pirate'),
    ('RETRO', 'Retro'),
]

# the class default; switching presets must leave it untouched
DEPTH = 500.0

fails = []


def log(m):
    unreal.log_warning('XW_WV %s' % m)


for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if isinstance(a, unreal.XWMapRenderer):
        unreal.EditorLevelLibrary.destroy_actor(a)

actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.XWMapRenderer, unreal.Vector(0, 0, 0))
actor.set_editor_property('use_kay_kit_meshes', True)
actor.set_editor_property('seed', SEED)
actor.set_editor_property('map_width', WIDTH)
actor.set_editor_property('map_height', HEIGHT)

log('%-13s %-8s %-30s %-30s %8s' % ('preset', 'variant', 'sea material',
                                    'river material', 'depth'))

for use_variant in (False, True):
    actor.set_editor_property('xw_water_use_river_variant', use_variant)
    for enum_name, style in EXPECT:
        val = getattr(unreal.XWWaterPreset, enum_name, None)
        if val is None:
            fails.append('%s missing from EXWWaterPreset' % enum_name)
            log('%-13s *** enum value missing ***' % enum_name)
            continue
        actor.set_editor_property('xw_water_preset', val)
        actor.regenerate_from_stored_params()

        sea = actor.get_editor_property('kay_kit_water_material')
        river = actor.get_editor_property('kay_kit_river_material')
        got_depth = actor.get_editor_property('kay_kit_sea_bed_depth')

        sea_name = sea.get_name() if sea else 'None'
        river_name = river.get_name() if river else 'None'
        want_sea = 'MI_Water_%s' % style
        want_river = want_sea + ('_River' if use_variant else '')

        bad = []
        if sea_name != want_sea:
            bad.append('sea %s != %s' % (sea_name, want_sea))
        if river_name != want_river:
            bad.append('river %s != %s' % (river_name, want_river))
        if abs(got_depth - DEPTH) > 0.01:
            bad.append('depth %s != %s' % (got_depth, DEPTH))

        log('%-13s %-8s %-30s %-30s %8.1f  %s'
            % (enum_name, 'River' if use_variant else 'plain', sea_name,
               river_name, got_depth, 'OK' if not bad else '<-- ' + '; '.join(bad)))
        if bad:
            fails.append('%s(%s): %s' % (enum_name, use_variant, '; '.join(bad)))

# --- is the water's sun direction actually driven? -------------------------
# Its default is (0,0,1); if nothing writes it the water's specular points at
# the zenith no matter where the level's sun actually is.
# ⚠️ The direction now comes from the level's own DirectionalLight (the lighting
#    preset path was deleted 2026-09-15), so the level under test must have one
#    - otherwise UpdateWaterSunDirection() returns early and logs nothing.
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if not any(a.get_class().get_name() == 'DirectionalLight'
           for a in EAS.get_all_level_actors()):
    EAS.spawn_actor_from_class(unreal.DirectionalLight,
                               unreal.Vector(0, 0, 10000))
    log('spawned a DirectionalLight so the sun direction has a source')
actor.regenerate_from_stored_params()

# ⚠️ These python bindings expose no way to READ a material parameter
#    collection (no KismetMaterialLibrary, no world.get_parameter_collection_
#    instance). So UpdateLightingPreset() writes the value and reads it straight
#    back in C++, logging both as `XW_MPCSUN wrote=... readback=...`.
#    Check that line in the same log file as this script's output:
#
#        grep XW_MPCSUN <log>
#
#    readback must NOT be (0.000,0.000,1.000) - that is the untouched default,
#    which points the water's specular at the zenith - and its Z must be
#    negative, since DaySunny's sun is pitched -45.86 downwards.
log('MPC sun direction: see the XW_MPCSUN line in this log (python cannot read '
    'an MPC, so the readback is done and logged from C++)')

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)

unreal.EditorLevelLibrary.destroy_actor(actor)
log('---- DONE ----')
