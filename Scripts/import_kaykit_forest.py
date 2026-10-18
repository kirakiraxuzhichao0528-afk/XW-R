"""Import the free KayKit Forest Nature Pack 1.0 (CC0, kaylousberg.itch.io/kaykit-forest) for map decorations.

计划 DevDocs/5-Flow/Plans/像素化3D落地.md L-4b；美术总纲第三节（群系 → 植被）。

Source: RawAssets/KayKit-ForestNature/extracted/KayKit_Forest_Nature_Pack_1.0_FREE/Assets/fbx
Dest:   /Game/XW/KayKitForest/{Trees,Bushes,Rocks,Grass} + Materials/M_KayKitForest（一张渐变图集，平涂受光）
Only the *_Color1 models (the free tier ships one colour); the grass "Mesh" / single-sided variants are skipped.
Logs each mesh's bounds (XW_FOREST_BOUNDS) so MapDecor.csv can pick scales.

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/import_kaykit_forest.py" -unattended -nopause
"""
import os
import unreal

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT_DIR, 'RawAssets', 'KayKit-ForestNature', 'extracted', 'KayKit_Forest_Nature_Pack_1.0_FREE', 'Assets', 'fbx')
DEST = '/Game/XW/KayKitForest'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

assert os.path.isdir(SRC), 'Missing ' + SRC

# ---------- texture + material ----------
task = unreal.AssetImportTask()
task.set_editor_property('filename', os.path.join(SRC, 'forest_texture.png'))
task.set_editor_property('destination_path', DEST + '/Textures')
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', True)
tools.import_asset_tasks([task])
tex = unreal.load_asset(DEST + '/Textures/forest_texture')
assert tex, 'texture import failed'

mat_path = DEST + '/Materials/M_KayKitForest'
if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
    unreal.EditorAssetLibrary.delete_asset(mat_path)
mat = tools.create_asset('M_KayKitForest', DEST + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('two_sided', True)
# ⚠️ 地图装饰走 HISM：不勾这个，游戏里整片换成默认灰材质（编辑器里看不出来；2026-10-18 树一直是灰蓝色就是它）
mat.set_editor_property('used_with_instanced_static_meshes', True)
ts = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -400, 0)
ts.set_editor_property('texture', tex)
mel.connect_material_property(ts, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 200)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(mat_path)

# ---------- meshes ----------
def folder(name):
    if name.startswith('Tree'):
        return 'Trees'
    if name.startswith('Bush'):
        return 'Bushes'
    if name.startswith('Rock'):
        return 'Rocks'
    return 'Grass'

tasks = []
for f in sorted(os.listdir(SRC)):
    if not f.endswith('_Color1.fbx') or 'Singlesided' in f:
        continue
    opts = unreal.FbxImportUI()
    opts.set_editor_property('import_mesh', True)
    opts.set_editor_property('import_as_skeletal', False)
    opts.set_editor_property('import_materials', False)
    opts.set_editor_property('import_textures', False)
    opts.set_editor_property('automated_import_should_detect_type', False)
    opts.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = opts.static_mesh_import_data
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('auto_generate_collision', False)
    sm.set_editor_property('import_uniform_scale', 1.0)
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(SRC, f))
    t.set_editor_property('destination_path', DEST + '/' + folder(f))
    t.set_editor_property('destination_name', f[:-len('_Color1.fbx')])
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('save', True)
    t.set_editor_property('options', opts)
    tasks.append(t)
tools.import_asset_tasks(tasks)

count = 0
for t in tasks:
    path = '%s/%s/%s' % (DEST, folder(os.path.basename(t.get_editor_property('filename'))), t.get_editor_property('destination_name'))
    mesh = unreal.load_asset(path)
    if not mesh:
        unreal.log_warning('XW_FOREST_MISSING ' + path)
        continue
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, mat)
    unreal.EditorAssetLibrary.save_asset(path)
    b = mesh.get_bounding_box()
    unreal.log_warning('XW_FOREST_BOUNDS %s %.0f x %.0f x %.0f (z %.0f..%.0f)' % (
        t.get_editor_property('destination_name'), b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, b.min.z, b.max.z))
    count += 1
unreal.log_warning('XW_FOREST_DONE %d meshes' % count)
