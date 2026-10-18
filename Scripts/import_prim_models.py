"""导入 three.js 搭的低模（计划 DevDocs/5-Flow/Plans/低模地图美术.md；模型由 Scripts/three/build_models.mjs 导出）。

Source: ArtGen/three/*.glb
Dest:   /Game/XW/Prim/Meshes/<名字> · /Game/XW/Prim/Materials/M_XWPrimVC
材质：顶点色取色、平涂受光；顶点色 A = 0 的面自发光（熔岩），乘 EmissiveBoost。
⚠️ glb 走 Interchange，不能用 AssetTools.import_asset_tasks（无界面的命令行里会断言崩溃，见 import_kaykit_voxel_tiles.py）。
每个模型打一行 XW_PRIM_BOUNDS，MapDecor.csv、WonderLook.csv 按它挑缩放。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/import_prim_models.py" -unattended -nopause
"""
import os
import unreal

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT_DIR, 'ArtGen', 'three')
DEST = '/Game/XW/Prim'
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def log(m):
    unreal.log_warning('XW_PRIM %s' % m)


assert os.path.isdir(SRC), 'Missing ' + SRC + ' (run node Scripts/three/build_models.mjs first)'

# ---------- 母材质 ----------
# 顶点色母材质：底色 = 顶点色；A = 0 的面自发光
vc_path = DEST + '/Materials/M_XWPrimVC'
if eal.does_asset_exist(vc_path):
    eal.delete_asset(vc_path)
vc = tools.create_asset('M_XWPrimVC', DEST + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
vc.set_editor_property('used_with_instanced_static_meshes', True)   # 地图装饰走 HISM（美术总纲 A2-05）
vcol = mel.create_material_expression(vc, unreal.MaterialExpressionVertexColor, -600, 0)
mel.connect_material_property(vcol, '', unreal.MaterialProperty.MP_BASE_COLOR)
vboost = mel.create_material_expression(vc, unreal.MaterialExpressionScalarParameter, -600, 250)
vboost.set_editor_property('parameter_name', 'EmissiveBoost')
vboost.set_editor_property('default_value', 4.0)
vemi = mel.create_material_expression(vc, unreal.MaterialExpressionCustom, -300, 200)
vemi.set_editor_property('code', 'return Col * (1.0 - A) * Boost;')
vemi.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
vins = []
for name in ('Col', 'A', 'Boost'):
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    vins.append(ci)
vemi.set_editor_property('inputs', vins)
mel.connect_material_expressions(vcol, '', vemi, 'Col')
mel.connect_material_expressions(vcol, 'A', vemi, 'A')
mel.connect_material_expressions(vboost, '', vemi, 'Boost')
mel.connect_material_property(vemi, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
vrough = mel.create_material_expression(vc, unreal.MaterialExpressionConstant, -300, 400)
vrough.set_editor_property('r', 1.0)
mel.connect_material_property(vrough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(vc)
eal.save_asset(vc_path)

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
    log('import %-28s %s' % (name, 'ok' if ok else 'FAILED'))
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
    mesh = unreal.load_asset(path) if path else None
    if not isinstance(mesh, unreal.StaticMesh):
        log('MISSING ' + name)
        continue
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, vc)
    ns = mesh.get_editor_property('nanite_settings')   # 几十个三角形用不着 Nanite，与 KayKit 那批一致
    if ns.get_editor_property('enabled'):
        ns.set_editor_property('enabled', False)
        mesh.set_editor_property('nanite_settings', ns)
    eal.save_asset(path)
    if eal.does_directory_exist('%s/%s' % (mesh_dir, name)):   # Interchange 顺手建的材质等，换成我们的材质之后再删
        eal.delete_directory('%s/%s' % (mesh_dir, name))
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
