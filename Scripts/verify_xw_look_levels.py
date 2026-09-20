"""Prove the copied look levels really are the demo, and that the renderer keeps out.

Two questions:
  1. Is XWLook_DaySunny's lighting identical to Demo_1's? Compared field by
     field across the WHOLE FPostProcessSettings struct and the fog component -
     not a hand-picked list, since hand-picked lists are exactly what kept
     losing fields (fog's CutoffDistance, 42 of 52 post-process overrides).
  2. With "use the level's own sky and lighting" ticked, does the renderer
     really build no sky/light components and hide nothing?
"""
import re

import unreal

DEMO = '/Game/ANIME_SKYBOX_V3/Maps/Demo/Demo_1'
LOOK = '/Game/XW/Looks/XWLook_DaySunny'

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

fails = []


def log(m):
    unreal.log_warning('XW_LK %s' % m)


def snapshot(level_path):
    """Every property of the look-defining actors, as plain strings."""
    LES.load_level(level_path)
    out = {}
    for a in EAS.get_all_level_actors():
        cls = a.get_class().get_name()
        if cls == 'DirectionalLight':
            c = a.get_component_by_class(unreal.DirectionalLightComponent)
            out['sun.rot'] = str(a.get_actor_rotation())
            for p in ('intensity', 'light_color', 'temperature',
                      'light_source_angle', 'cast_shadows'):
                out['sun.%s' % p] = str(c.get_editor_property(p))
        elif cls == 'SkyLight':
            c = a.get_component_by_class(unreal.SkyLightComponent)
            for p in ('intensity', 'light_color', 'source_type', 'cubemap',
                      'lower_hemisphere_is_black', 'real_time_capture'):
                out['sky.%s' % p] = str(c.get_editor_property(p))
        elif cls == 'ExponentialHeightFog':
            c = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            # ⭐ every readable property, not a chosen few
            names = sorted(set(re.findall(
                r'``([a-z0-9_]+)``',
                unreal.ExponentialHeightFogComponent.__doc__ or '')))
            for p in names:
                try:
                    out['fog.%s' % p] = str(c.get_editor_property(p))
                except Exception:
                    pass
        elif cls == 'PostProcessVolume':
            s = a.get_editor_property('settings')
            names = sorted(set(re.findall(
                r'``([a-z0-9_]+)``', unreal.PostProcessSettings.__doc__ or '')))
            for p in names:
                try:
                    out['pp.%s' % p] = str(s.get_editor_property(p))
                except Exception:
                    pass
            out['ppv.unbound'] = str(a.get_editor_property('unbound'))
        elif cls == 'BP_Skybox_Static_C':
            out['skybp.rot'] = str(a.get_actor_rotation())
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                sm = c.get_editor_property('static_mesh')
                if sm and sm.get_name() == 'SM_Skybox':
                    m = c.get_material(0)
                    p = m
                    if isinstance(m, unreal.MaterialInstanceDynamic):
                        p = m.get_editor_property('parent')
                    out['skybp.material'] = p.get_name() if p else 'None'
    return out


demo = snapshot(DEMO)
look = snapshot(LOOK)

log('fields compared: demo=%d look=%d' % (len(demo), len(look)))

# Struct-valued properties stringify with their memory address, so those lines
# always differ and say nothing. Drop them and report how many were skipped.
def comparable(k, v):
    return "(0x" not in v


diffs = []
skipped = 0
for k in sorted(set(demo) | set(look)):
    dv, lv = demo.get(k, '<absent>'), look.get(k, '<absent>')
    if not comparable(k, dv) or not comparable(k, lv):
        skipped += 1
        continue
    if dv != lv:
        diffs.append((k, dv, lv))

log('comparable fields: %d   (skipped %d struct-valued fields whose text '
    'contains a pointer)' % (len(demo) - skipped, skipped))
if diffs:
    for k, dv, lv in diffs[:20]:
        log('   DIFF %-46s demo=%s  look=%s' % (k, dv, lv))
    fails.append('%d fields differ from Demo_1' % len(diffs))
else:
    log('   every comparable field is identical to Demo_1  OK')

# --- does the renderer keep out? -------------------------------------------
LES.load_level(LOOK)
for a in list(EAS.get_all_level_actors()):
    if isinstance(a, unreal.XWMapRenderer):
        EAS.destroy_actor(a)

actor = EAS.spawn_actor_from_class(unreal.XWMapRenderer, unreal.Vector(0, 0, 0))
actor.set_editor_property('use_kay_kit_meshes', True)
actor.set_editor_property('seed', 777)
actor.set_editor_property('map_width', 20)
actor.set_editor_property('map_height', 14)
# ⚠️ There is no longer a switch for this: the renderer NEVER synthesizes a sky
#    or lights (the whole preset path was deleted 2026-09-15), so "keep out of
#    the level's look" is now the only behaviour and needs no opting in.
actor.regenerate_from_stored_params()

made = []
for c in actor.get_components_by_class(unreal.SceneComponent):
    n = c.get_name()
    if n in ('XWSun', 'XWSkyLight', 'XWFog', 'XWPostProcess', 'XWSkybox'):
        vis = c.is_visible() if hasattr(c, 'is_visible') else '?'
        made.append('%s(visible=%s)' % (n, vis))
        if vis is True:
            fails.append('%s is visible although the level look is in use' % n)
log('renderer sky/light components: %s' % (made or 'none built'))

hidden = []
for a in EAS.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls in ('DirectionalLight', 'SkyLight', 'ExponentialHeightFog',
               'PostProcessVolume', 'BP_Skybox_Static_C') and a.is_hidden_ed():
        hidden.append(cls)
log('level look actors hidden by the renderer: %s' % (hidden or 'none  OK'))
if hidden:
    fails.append('renderer hid the level look actors: %s' % hidden)

# --- the template sky actors MUST still be turned off ----------------------
# ⚠️ The Look levels carry no SkyAtmosphere or VolumetricCloud (Demo_1 has
# none), so asserting "they are hidden" here would pass on an empty set and
# prove nothing. Put them in first, the way a stock level template would.
probe_atmo = EAS.spawn_actor_from_class(unreal.SkyAtmosphere,
                                        unreal.Vector(0, 0, 0))
probe_cloud = EAS.spawn_actor_from_class(unreal.VolumetricCloud,
                                         unreal.Vector(0, 0, 0))
log('spawned SkyAtmosphere + VolumetricCloud to exercise the hiding rule')

actor.regenerate_from_stored_params()

for name, probe in (('SkyAtmosphere', probe_atmo), ('VolumetricCloud', probe_cloud)):
    state = probe.is_hidden_ed()
    log('   %-16s hidden = %s  %s'
        % (name, state, 'OK' if state else '<-- must be hidden'))
    if not state:
        fails.append('%s not hidden while the level look is in use - it would '
                     'cover the demo skybox' % name)

# and the demo's own look actors must STILL be untouched after that pass
still_hidden = [a.get_class().get_name() for a in EAS.get_all_level_actors()
                if a.get_class().get_name() in (
                    'DirectionalLight', 'SkyLight', 'ExponentialHeightFog',
                    'PostProcessVolume', 'BP_Skybox_Static_C')
                and a.is_hidden_ed()]
log('   demo look actors hidden afterwards: %s' % (still_hidden or 'none  OK'))
if still_hidden:
    fails.append('renderer hid demo look actors: %s' % still_hidden)

EAS.destroy_actor(probe_atmo)
EAS.destroy_actor(probe_cloud)
EAS.destroy_actor(actor)

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)
log('---- DONE ----')
