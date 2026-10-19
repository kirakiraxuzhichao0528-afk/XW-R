# ⚠️ 低模地图美术 M-7b（2026-10-19）删了 KayKit 叠块旧画法，Tiles/Coast、Rivers、Roads 与 Base 里除 hex_grass、hex_water 以外的地块都删了；重跑本脚本会把它们导回来，导完要再删
"""Import the full KayKit Medieval Hexagon pack (404 FBX + 4 palette textures).

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/import_kaykit_all.py"

Mirrors RawAssets/KayKit-MedievalHexagon/Models/** into /Game/XW/KayKit/**,
assigns the shared palette material to every mesh, then reports bounds so we can
confirm the whole tile set matches the 200 x 230.94 pointy-top footprint that
XWMapRenderer::HexRadius = 115.4701 is now aligned to.
"""
import os

import unreal

SRC = r'E:\epic\XW\RawAssets\KayKit-MedievalHexagon'
MODELS = os.path.join(SRC, 'Models')
TEXDIR = os.path.join(SRC, 'Textures')

ROOT = '/Game/XW/KayKit'
DEST_TEX = ROOT + '/Textures'
MAT_PATH = ROOT + '/Materials/M_KayKit_Palette'

# Reference footprint measured from tiles/base on 2026-09-14.
REF_X, REF_Y = 200.0, 230.94
TOL = 0.5

assert os.path.isdir(MODELS), 'Missing ' + MODELS
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

material = unreal.EditorAssetLibrary.load_asset(MAT_PATH)
assert material, 'Run import_kaykit_tiles_base.py first (material missing)'


def dest_for(rel_dir):
    """Models/tiles/rivers/waterless -> /Game/XW/KayKit/Tiles/Rivers/Waterless"""
    parts = [p for p in rel_dir.replace('\\', '/').split('/') if p]
    return '/'.join([ROOT] + [p[:1].upper() + p[1:] for p in parts])


def mesh_task(path, dest):
    opts = unreal.FbxImportUI()
    opts.set_editor_property('import_mesh', True)
    opts.set_editor_property('import_as_skeletal', False)
    opts.set_editor_property('import_materials', False)
    opts.set_editor_property('import_textures', False)
    opts.set_editor_property('automated_import_should_detect_type', False)
    opts.set_editor_property('mesh_type_to_import',
                             unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = opts.static_mesh_import_data
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('generate_lightmap_u_vs', True)
    sm.set_editor_property('auto_generate_collision', True)
    sm.set_editor_property('import_uniform_scale', 1.0)

    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', dest)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    task.set_editor_property('options', opts)
    return task


# --- textures (the 3 remaining seasons) ------------------------------------
tex_tasks = []
for fn in sorted(os.listdir(TEXDIR)):
    if not fn.lower().endswith('.png'):
        continue
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(TEXDIR, fn))
    t.set_editor_property('destination_path', DEST_TEX)
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('save', True)
    tex_tasks.append(t)
if tex_tasks:
    asset_tools.import_asset_tasks(tex_tasks)
    for fn in sorted(os.listdir(TEXDIR)):
        if not fn.lower().endswith('.png'):
            continue
        p = '%s/%s' % (DEST_TEX, os.path.splitext(fn)[0])
        tex = unreal.EditorAssetLibrary.load_asset(p)
        if tex:
            # Palette atlas: nearest keeps the color cells crisp.
            tex.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
            unreal.EditorAssetLibrary.save_asset(p)
unreal.log_warning('XW_KAYKIT textures imported: %d' % len(tex_tasks))

# --- meshes, grouped per source folder -------------------------------------
groups = []
for cur, _dirs, files in os.walk(MODELS):
    fbx = sorted(f for f in files if f.lower().endswith('.fbx'))
    if not fbx:
        continue
    rel = os.path.relpath(cur, MODELS)
    groups.append((rel, dest_for(rel), [os.path.join(cur, f) for f in fbx]))
groups.sort()

total = sum(len(g[2]) for g in groups)
unreal.log_warning('XW_KAYKIT importing %d meshes in %d groups'
                   % (total, len(groups)))

imported = []
for rel, dest, paths in groups:
    asset_tools.import_asset_tasks([mesh_task(p, dest) for p in paths])
    unreal.log_warning('XW_KAYKIT group %-28s -> %-40s %3d'
                       % (rel.replace('\\', '/'), dest, len(paths)))
    for p in paths:
        imported.append(
            (rel.replace('\\', '/'),
             '%s/%s' % (dest, os.path.splitext(os.path.basename(p))[0])))

# --- assign material + measure ---------------------------------------------
unreal.log_warning('XW_KAYKIT ---- MEASUREMENT ----')
missing, offspec, ok = [], [], 0
per_group = {}

for rel, asset_path in imported:
    mesh = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not mesh:
        missing.append(asset_path)
        continue
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, material)
    unreal.EditorAssetLibrary.save_asset(asset_path)

    ext = mesh.get_bounds().box_extent
    sx, sy, sz = ext.x * 2.0, ext.y * 2.0, ext.z * 2.0
    fits = abs(sx - REF_X) <= TOL and abs(sy - REF_Y) <= TOL
    if fits:
        ok += 1
    per_group.setdefault(rel, [0, 0])
    per_group[rel][0] += 1
    per_group[rel][1] += 1 if fits else 0
    if rel.startswith('tiles') and not fits:
        offspec.append((asset_path, sx, sy, sz))

unreal.log_warning('XW_KAYKIT %-30s %6s %6s' % ('group', 'count', 'onGrid'))
for rel in sorted(per_group):
    c, f = per_group[rel]
    unreal.log_warning('XW_KAYKIT %-30s %6d %6d' % (rel, c, f))

unreal.log_warning(
    'XW_KAYKIT total=%d  matching %.0fx%.2f footprint=%d  missing=%d'
    % (len(imported), REF_X, REF_Y, ok, len(missing)))
for a in missing:
    unreal.log_warning('XW_KAYKIT MISSING %s' % a)
for a, sx, sy, sz in offspec:
    unreal.log_warning('XW_KAYKIT TILE-OFFSPEC %s  %.2f x %.2f x %.2f'
                       % (a, sx, sy, sz))
unreal.log_warning('XW_KAYKIT ---- DONE ----')
