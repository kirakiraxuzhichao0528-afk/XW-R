"""Import the voxelised base tiles and check they can stand in for the originals.

The voxel pack keeps the source names and, per its own README, "保留 FBXLoader
读取后的原始尺寸、朝向和原点". If that holds, swapping asset sets is only a path
change. If it does not, every geometry constant in the renderer (circumradius
115.4701, layer height 100, HexInRadius 95 for the river carve) is wrong for
the voxel set.

So: import the six base tiles, then measure them against the originals.
"""
import unreal

SRC = r'E:/epic/XW/RawAssets/体素化版KayKit/Models/tiles/base'
DST = '/Game/XW/KayKitVoxel/Tiles/Base'
ORIG = '/Game/XW/KayKit/Tiles/Base'

TILES = ['hex_grass', 'hex_grass_bottom', 'hex_grass_sloped_high',
         'hex_grass_sloped_low', 'hex_transition', 'hex_water']


def log(m):
    unreal.log_warning('XW_VOX %s' % m)


# ⚠️⚠️ **Do not** use AssetTools.import_asset_tasks for GLB. FBX goes through the
#    legacy importer, but glTF goes through Interchange, whose completion handler
#    calls SyncBrowserToAssets -> FSlateApplication::Get() -> hard assert in a
#    headless commandlet (measured: the editor crashed outright).
#    InterchangeManager.import_asset skips that path.
manager = unreal.InterchangeManager.get_interchange_manager_scripted()

for name in TILES:
    src = '%s/%s.glb' % (SRC, name)
    source_data = unreal.InterchangeManager.create_source_data(src)
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('destination_name', name)
    result = manager.import_asset(DST, source_data, params)
    log('import %-24s -> %s' % (name, 'ok' if result else 'FAILED'))

unreal.EditorAssetLibrary.save_directory(DST, only_if_is_dirty=False,
                                         recursive=True)

# Interchange may produce the mesh under a sub-path; find whatever landed.
imported = unreal.EditorAssetLibrary.list_assets(DST, recursive=True)
log('imported %d assets under %s' % (len(imported), DST))


def measure(path):
    m = unreal.EditorAssetLibrary.load_asset(path)
    if not isinstance(m, unreal.StaticMesh):
        return None
    b = m.get_bounds()
    try:
        v, t, _n, _uv, _g = (
            unreal.ProceduralMeshLibrary.get_section_from_static_mesh(m, 0, 0))
        nv, nt = len(v), len(t) // 3
        zs = [p.z for p in v]
        zmin, zmax = min(zs), max(zs)
    except Exception:
        nv = nt = 0
        zmin = zmax = 0.0
    return dict(name=m.get_name(), ext=(b.box_extent.x, b.box_extent.y,
                                        b.box_extent.z),
                org=(b.origin.x, b.origin.y, b.origin.z),
                verts=nv, tris=nt, zmin=zmin, zmax=zmax,
                sections=m.get_num_sections(0))


log('%-24s %-8s %-30s %-24s %8s %9s %s'
    % ('mesh', 'set', 'extent(x,y,z)', 'origin', 'verts', 'tris', 'z range'))
for name in TILES:
    for label, root in (('原始', ORIG), ('体素', DST)):
        # the voxel import may nest the mesh, so search by name
        path = '%s/%s' % (root, name)
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            hit = [p for p in unreal.EditorAssetLibrary.list_assets(
                root, recursive=True) if p.rsplit('.', 1)[-1] == name]
            path = hit[0] if hit else None
        d = measure(path) if path else None
        if not d:
            log('%-24s %-8s <missing>' % (name, label))
            continue
        log('%-24s %-8s (%7.2f,%7.2f,%7.2f)  (%6.2f,%6.2f,%6.2f) %8d %9d  %.1f..%.1f'
            % (name, label, d['ext'][0], d['ext'][1], d['ext'][2],
               d['org'][0], d['org'][1], d['org'][2],
               d['verts'], d['tris'], d['zmin'], d['zmax']))

log('---- DONE ----')
