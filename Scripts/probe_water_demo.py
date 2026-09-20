"""Read how the Stylized Water pack's own demo levels set water up.

We currently just assign MI_Water_Lightweight to a thin hex slab and
MI_Water_Classic_River to cube boxes. The pack ships BP_StylizedWater /
BP_StylizedRiver blueprints, a global material parameter collection, stencil
variants and colour curves - any of which our hand-rolled geometry may be
bypassing or breaking.

Dumps, for each demo level: the actors, which mesh + material each water piece
uses, the blueprint's exposed variables, and whether custom depth / stencil is
enabled on it. Then dumps the MPC and the master material's parameters.
"""
import unreal

PACK = '/Game/SoStylized'
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

MAPS = ['Demonstration_Water_Classic', 'Demonstration_Water_Lightweight',
        'Tutorial_Rivers', 'Overview_Water']


def log(m):
    unreal.log_warning('XW_W %s' % m)


def fmt(v):
    if isinstance(v, unreal.LinearColor):
        return '(%.3f,%.3f,%.3f)' % (v.r, v.g, v.b)
    if isinstance(v, unreal.Vector):
        return '(%.1f,%.1f,%.1f)' % (v.x, v.y, v.z)
    if isinstance(v, float):
        return '%.4f' % v
    if hasattr(v, 'get_name'):
        try:
            return v.get_name()
        except Exception:
            pass
    return str(v)


def get(o, n, d='<none>'):
    try:
        return o.get_editor_property(n)
    except Exception:
        return d


# --- 1. the demo levels -----------------------------------------------------
for m in MAPS:
    path = '%s/Maps/Water/%s' % (PACK, m)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        log('======== %s <missing>' % m)
        continue
    LES.load_level(path)
    log('======== %s' % m)

    counts = {}
    for a in EAS.get_all_level_actors():
        cls = a.get_class().get_name()
        counts[cls] = counts.get(cls, 0) + 1

        if 'Water' not in cls and 'River' not in cls:
            continue

        log('  %-28s %-24s loc=%s scale=%s'
            % (cls, a.get_actor_label(), fmt(a.get_actor_location()),
               fmt(a.get_actor_scale3d())))

        # blueprint-exposed variables worth knowing about
        for n in ('water_material', 'material', 'water_preset', 'subdiv_level',
                  'subdivision', 'ocean_extensions', 'size', 'extent',
                  'wave_height', 'depth', 'is_ocean', 'ocean', 'river_width',
                  'spline_points', 'use_custom_depth', 'custom_depth'):
            v = get(a, n, None)
            if v is not None:
                log('     var %-22s = %s' % (n, fmt(v)))

        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            mats = []
            for i in range(c.get_num_materials()):
                mi = c.get_material(i)
                if mi is None:
                    continue
                p = mi
                if isinstance(mi, unreal.MaterialInstanceDynamic):
                    p = get(mi, 'parent', mi)
                mats.append(p.get_name() if p else 'None')
            if not mats:
                continue
            sm = get(c, 'static_mesh', None)
            log('     comp %-22s mesh=%-22s mats=%s'
                % (c.get_name(), sm.get_name() if sm else '-', mats))
            log('        renderCustomDepth=%s stencil=%s castShadow=%s'
                % (get(c, 'render_custom_depth'),
                   get(c, 'custom_depth_stencil_value'),
                   get(c, 'cast_shadow')))

    log('  actor census: %s'
        % sorted(counts.items(), key=lambda kv: -kv[1])[:12])

# --- 2. the global material parameter collection ---------------------------
mpc = unreal.EditorAssetLibrary.load_asset(
    '%s/Environment/MPC_GlobalEnvironment' % PACK)
if mpc:
    log('======== MPC_GlobalEnvironment')
    for kind in ('scalar_parameters', 'vector_parameters'):
        for p in get(mpc, kind, []) or []:
            log('  %-7s %-30s default=%s'
                % (kind[:6], get(p, 'parameter_name'),
                   fmt(get(p, 'default_value'))))
else:
    log('MPC_GlobalEnvironment MISSING')

# --- 3. the master water material ------------------------------------------
mat = unreal.EditorAssetLibrary.load_asset(
    '%s/Environment/Water/Materials/M_StylizedWater' % PACK)
if mat:
    log('======== M_StylizedWater')
    log('  blend=%s shading=%s two_sided=%s used_with_instanced_static_meshes=%s'
        % (get(mat, 'blend_mode'), get(mat, 'shading_model'),
           get(mat, 'two_sided'),
           get(mat, 'used_with_instanced_static_meshes')))
    mel = unreal.MaterialEditingLibrary
    for label, fn in (('scalar', mel.get_scalar_parameter_names),
                      ('vector', mel.get_vector_parameter_names),
                      ('switch', mel.get_static_switch_parameter_names)):
        try:
            names = [str(n) for n in fn(mat)]
            log('  %s (%d): %s' % (label, len(names), sorted(names)))
        except Exception as exc:
            log('  %s list failed: %s' % (label, exc))

log('---- DONE ----')
