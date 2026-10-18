"""导入用代码拼的低模（计划 DevDocs/5-Flow/Plans/像素化3D落地.md L-4g ②；模型由 Scripts/gen_prim_models.py 生成）。

Source: ArtGen/prim/*.glb + palette.png
Dest:   /Game/XW/Prim/Meshes/<名字> · /Game/XW/Prim/Textures/T_XWPrimPalette · /Game/XW/Prim/Materials/M_XWPrim
材质：调色板最近邻取色、平涂受光；调色板最下一行（UV v > 7/8）是自发光色（熔岩），乘 EmissiveBoost。
⚠️ glb 走 Interchange，不能用 AssetTools.import_asset_tasks（无界面的命令行里会断言崩溃，见 import_kaykit_voxel_tiles.py）。
每个模型打一行 XW_PRIM_BOUNDS，MapDecor.csv 按它挑缩放。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/import_prim_models.py" -unattended -nopause
"""
import os
import unreal

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT_DIR, 'ArtGen', 'prim')
DEST = '/Game/XW/Prim'
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def log(m):
    unreal.log_warning('XW_PRIM %s' % m)


assert os.path.isdir(SRC), 'Missing ' + SRC + ' (run Scripts/gen_prim_models.py first)'

# ---------- 调色板 + 材质 ----------
task = unreal.AssetImportTask()
task.set_editor_property('filename', os.path.join(SRC, 'palette.png'))
task.set_editor_property('destination_path', DEST + '/Textures')
task.set_editor_property('destination_name', 'T_XWPrimPalette')
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
tools.import_asset_tasks([task])
tex_path = DEST + '/Textures/T_XWPrimPalette'
tex = unreal.load_asset(tex_path)
assert tex, 'palette import failed'
tex.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
tex.set_editor_property('srgb', True)
eal.save_asset(tex_path)

mat_path = DEST + '/Materials/M_XWPrim'
if eal.does_asset_exist(mat_path):
    eal.delete_asset(mat_path)
mat = tools.create_asset('M_XWPrim', DEST + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
# ⚠️ 地图装饰走 HISM：不勾这个，游戏里整片换成默认灰材质（编辑器里看不出来）
mat.set_editor_property('used_with_instanced_static_meshes', True)
ts = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, 0)
ts.set_editor_property('texture', tex)
mel.connect_material_property(ts, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -600, 250)
boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 350)
boost.set_editor_property('parameter_name', 'EmissiveBoost')
boost.set_editor_property('default_value', 4.0)
emi = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 250)
emi.set_editor_property('code', 'return UV.y > 0.875 ? Col * Boost : float3(0, 0, 0);')
emi.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
ins = []
for name in ('Col', 'UV', 'Boost'):
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    ins.append(ci)
emi.set_editor_property('inputs', ins)
mel.connect_material_expressions(ts, 'RGB', emi, 'Col')
mel.connect_material_expressions(uv, '', emi, 'UV')
mel.connect_material_expressions(boost, '', emi, 'Boost')
mel.connect_material_property(emi, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 450)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(mat)
eal.save_asset(mat_path)

# ---------- 模型 ----------
manager = unreal.InterchangeManager.get_interchange_manager_scripted()
names = sorted(f[:-4] for f in os.listdir(SRC) if f.endswith('.glb'))
mesh_dir = DEST + '/Meshes'
for name in names:
    source_data = unreal.InterchangeManager.create_source_data(os.path.join(SRC, name + '.glb'))
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('destination_name', name)
    ok = manager.import_asset(mesh_dir, source_data, params)
    log('import %-20s %s' % (name, 'ok' if ok else 'FAILED'))
eal.save_directory(DEST, only_if_is_dirty=False, recursive=True)

count = 0
for name in names:
    nested = '%s/%s/StaticMeshes/%s' % (mesh_dir, name, name)
    path = nested if eal.does_asset_exist(nested) else '%s/%s' % (mesh_dir, name)
    # Interchange 会放进 <名字>/StaticMeshes/ 下一层；挪到 Meshes/<名字>，MapDecor.csv 的路径短一点
    flat = '%s/%s' % (mesh_dir, name)
    if path and path != flat:
        if eal.does_asset_exist(flat):
            eal.delete_asset(flat)
        if eal.rename_asset(path, flat):
            path = flat
        eal.delete_directory('%s/%s' % (mesh_dir, name))
    mesh = unreal.load_asset(path) if path else None
    if not isinstance(mesh, unreal.StaticMesh):
        log('MISSING ' + name)
        continue
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, mat)
    ns = mesh.get_editor_property('nanite_settings')   # 几十个三角形用不着 Nanite，与 KayKit 那批一致
    if ns.get_editor_property('enabled'):
        ns.set_editor_property('enabled', False)
        mesh.set_editor_property('nanite_settings', ns)
    eal.save_asset(path)
    b = mesh.get_bounding_box()
    nanite = mesh.get_editor_property('nanite_settings').get_editor_property('enabled')
    log('BOUNDS %s %s nanite=%s %.0f x %.0f x %.0f (x %.0f..%.0f z %.0f..%.0f)' % (
        name, path, nanite, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, b.min.x, b.max.x, b.min.z, b.max.z))
    count += 1

# Interchange 可能顺手建了默认材质 / 贴图；不是我们的就删掉
for p in eal.list_assets(DEST, recursive=True):
    obj = p.rsplit('.', 1)[0]
    base = obj.rsplit('/', 1)[-1]
    if obj.startswith(mesh_dir) and base not in names:
        log('remove extra ' + obj)
        eal.delete_asset(obj)
log('DONE %d meshes' % count)
