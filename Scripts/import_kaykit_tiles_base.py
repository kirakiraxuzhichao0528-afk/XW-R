"""Import KayKit tiles/base FBX set and measure hex orientation / size.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/import_kaykit_tiles_base.py"

Imports the 6 base tile meshes plus the shared 16 KB palette texture, builds a
minimal lit material, then reports each mesh's bounds so we can tell whether
KayKit ships pointy-top (matching XW's odd-r layout) or flat-top hexes.
"""
import math
import os

import unreal

SRC_DIR = r'E:\epic\XW\RawAssets\KayKit-MedievalHexagon'
FBX_DIR = os.path.join(SRC_DIR, 'Models', 'tiles', 'base')
TEX_FILE = os.path.join(SRC_DIR, 'Textures', 'hexagons_medieval.png')

DEST_MESH = '/Game/XW/KayKit/Tiles/Base'
DEST_TEX = '/Game/XW/KayKit/Textures'
DEST_MAT = '/Game/XW/KayKit/Materials'
MAT_PATH = DEST_MAT + '/M_KayKit_Palette'

assert os.path.isdir(FBX_DIR), 'Missing source dir: ' + FBX_DIR
assert os.path.isfile(TEX_FILE), 'Missing texture: ' + TEX_FILE

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def make_mesh_task(path):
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
    # Leave scale/rotation untouched so the measurement below reports raw values.
    sm.set_editor_property('import_uniform_scale', 1.0)

    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', DEST_MESH)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    task.set_editor_property('options', opts)
    return task


fbx_files = sorted(
    os.path.join(FBX_DIR, f) for f in os.listdir(FBX_DIR)
    if f.lower().endswith('.fbx'))
assert fbx_files, 'No FBX found under ' + FBX_DIR
unreal.log_warning('XW_KAYKIT importing %d meshes' % len(fbx_files))

tasks = [make_mesh_task(p) for p in fbx_files]

tex_task = unreal.AssetImportTask()
tex_task.set_editor_property('filename', TEX_FILE)
tex_task.set_editor_property('destination_path', DEST_TEX)
tex_task.set_editor_property('automated', True)
tex_task.set_editor_property('replace_existing', True)
tex_task.set_editor_property('save', True)
tasks.append(tex_task)

asset_tools.import_asset_tasks(tasks)

# --- minimal material so the palette UVs are actually visible -------------
texture = unreal.EditorAssetLibrary.load_asset(
    DEST_TEX + '/hexagons_medieval')
assert texture, 'Texture import failed'
# Palette atlas: nearest sampling keeps the color cells crisp.
texture.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
unreal.EditorAssetLibrary.save_asset(DEST_TEX + '/hexagons_medieval')

if not unreal.EditorAssetLibrary.does_asset_exist(MAT_PATH):
    material = asset_tools.create_asset(
        'M_KayKit_Palette', DEST_MAT, unreal.Material,
        unreal.MaterialFactoryNew())
    sampler = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionTextureSample, -350, 0)
    sampler.texture = texture
    unreal.MaterialEditingLibrary.connect_material_property(
        sampler, '', unreal.MaterialProperty.MP_BASE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset(MAT_PATH)
else:
    material = unreal.EditorAssetLibrary.load_asset(MAT_PATH)

# --- measure ---------------------------------------------------------------
unreal.log_warning('XW_KAYKIT ---- MEASUREMENT ----')
unreal.log_warning(
    'XW_KAYKIT %-26s %9s %9s %9s  %-11s %9s' %
    ('mesh', 'sizeX', 'sizeY', 'sizeZ', 'orient', 'radius'))

for path in fbx_files:
    name = os.path.splitext(os.path.basename(path))[0]
    asset_path = '%s/%s' % (DEST_MESH, name)
    mesh = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not mesh:
        unreal.log_warning('XW_KAYKIT MISSING %s' % asset_path)
        continue

    mesh.set_material(0, material)
    unreal.EditorAssetLibrary.save_asset(asset_path)

    bounds = mesh.get_bounds()
    ext = bounds.box_extent
    sx, sy, sz = ext.x * 2.0, ext.y * 2.0, ext.z * 2.0

    # pointy-top: width(X) = sqrt(3)*R, height(Y) = 2R  -> Y > X
    # flat-top  : width(X) = 2R,        height(Y) = sqrt(3)*R -> X > Y
    if sy > sx:
        orient, radius = 'POINTY-TOP', sy / 2.0
    else:
        orient, radius = 'FLAT-TOP', sx / 2.0
    ratio = max(sx, sy) / max(min(sx, sy), 0.0001)

    unreal.log_warning(
        'XW_KAYKIT %-26s %9.2f %9.2f %9.2f  %-11s %9.2f  ratio=%.4f' %
        (name, sx, sy, sz, orient, radius, ratio))

unreal.log_warning('XW_KAYKIT expected ratio for a regular hex = %.4f'
                   % (2.0 / math.sqrt(3.0)))
unreal.log_warning('XW_KAYKIT XWMapRenderer.HexRadius is currently 100.0')
unreal.log_warning('XW_KAYKIT ---- DONE ----')
