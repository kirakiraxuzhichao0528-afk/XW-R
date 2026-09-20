"""Reduce Demo_1..20 to the distinct lighting sets, and diff their PostProcess.

Previous pass showed every Demo_N shares one sky (BP_Skybox_Static +
MI_SkyLerp_Inst, yaw 0) and differs only in lighting, with several demos
repeating the same setup. So the useful artefact is the DEDUPED list of lighting
sets, not 20 rows.

PostProcessVolume: the python bindings do not expose the bOverride_ booleans, so
"no overrides" could not be trusted. Here the volume's settings are compared
field by field against a freshly constructed default FPostProcessSettings, and
only the differing fields are printed.
"""
import re

import unreal

PACK = '/Game/ANIME_SKYBOX_V3'
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(m):
    unreal.log_warning('XW_LS %s' % m)


def fmt(v):
    if isinstance(v, unreal.LinearColor):
        return '(%.3f,%.3f,%.3f)' % (v.r, v.g, v.b)
    if isinstance(v, unreal.Color):
        return '#%02X%02X%02X' % (v.r, v.g, v.b)
    if isinstance(v, unreal.Rotator):
        return '(p=%.2f,y=%.2f,r=%.2f)' % (v.pitch, v.yaw, v.roll)
    if isinstance(v, float):
        return '%.4f' % v
    if hasattr(v, 'get_name'):
        try:
            return v.get_name()
        except Exception:
            pass
    return str(v)


def get(obj, name, default='?'):
    try:
        return obj.get_editor_property(name)
    except Exception:
        return default


# --- 1. dedupe the lighting sets -------------------------------------------
sets = {}          # signature -> [demo numbers]
order = []

for i in range(1, 21):
    path = '%s/Maps/Demo/Demo_%d' % (PACK, i)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        continue
    LES.load_level(path)

    sig = {}
    for a in EAS.get_all_level_actors():
        cls = a.get_class().get_name()
        if cls == 'DirectionalLight':
            c = a.get_component_by_class(unreal.DirectionalLightComponent)
            r = a.get_actor_rotation()
            sig['dirRot'] = (round(r.pitch, 2), round(r.yaw, 2), round(r.roll, 2))
            sig['dirInt'] = round(get(c, 'intensity', 0.0), 3)
            sig['dirCol'] = fmt(get(c, 'light_color'))
        elif cls == 'SkyLight':
            c = a.get_component_by_class(unreal.SkyLightComponent)
            # ⚠️ the component property is `intensity`, not `intensity_value`
            sig['skyInt'] = round(get(c, 'intensity', 0.0), 3)
            sig['skyCol'] = fmt(get(c, 'light_color'))
            cm = get(c, 'cubemap', None)
            sig['skyCube'] = cm.get_name() if cm else 'None'
            sig['skyLowerBlack'] = get(c, 'lower_hemisphere_is_black')
        elif cls == 'ExponentialHeightFog':
            c = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            sig['fogDensity'] = round(get(c, 'fog_density', 0.0), 4)
            sig['fogFalloff'] = round(get(c, 'fog_height_falloff', 0.0), 4)
            sig['fogInscatter'] = fmt(get(c, 'fog_inscattering_luminance'))
            sig['fogVolumetric'] = get(c, 'volumetric_fog')
            sig['fogMaxOpacity'] = round(get(c, 'fog_max_opacity', 0.0), 3)

    key = tuple(sorted((k, str(v)) for k, v in sig.items()))
    if key not in sets:
        sets[key] = []
        order.append(key)
    sets[key].append(i)

log('distinct lighting sets among Demo_1..20: %d' % len(order))
for n, key in enumerate(order, 1):
    log('--- set %d   used by Demo %s' % (n, sets[key]))
    for k, v in key:
        log('      %-16s %s' % (k, v))

# --- 2. does the PostProcessVolume override anything? ----------------------
# Compare against a default-constructed struct, field by field.
names = sorted(set(re.findall(r'``([a-z0-9_]+)``',
                              unreal.PostProcessSettings.__doc__ or '')))
log('PostProcessSettings fields visible to python: %d' % len(names))

LES.load_level('%s/Maps/Demo/Demo_1' % PACK)
default = unreal.PostProcessSettings()
for a in EAS.get_all_level_actors():
    if a.get_class().get_name() != 'PostProcessVolume':
        continue
    s = a.get_editor_property('settings')
    diffs = 0
    for n in names:
        try:
            got = s.get_editor_property(n)
            want = default.get_editor_property(n)
        except Exception:
            continue
        if str(got) != str(want):
            log('   PPV differs: %-42s %s   (default %s)'
                % (n, fmt(got), fmt(want)))
            diffs += 1
    log('   PPV fields differing from default: %d' % diffs)

log('---- DONE ----')
