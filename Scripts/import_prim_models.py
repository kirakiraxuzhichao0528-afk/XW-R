"""导入 three.js 搭的模型（计划 DevDocs/5-Flow/Plans/_Done/低模地图美术.md 起；2026-10-25 地图美术重做 R-8 加动画标记材质；模型由 Scripts/three/build_models.mjs 导出）。

Source: ArtGen/three/*.glb
Dest:   /Game/XW/Prim/Meshes/<名字> · /Game/XW/Prim/Materials/M_XWPrimVC
材质：顶点色取色、平涂受光；顶点色 A = 0 的面自发光，乘 EmissiveBoost；UV0 是动画标记（摆动、流动、闪烁、点格反应，见母材质那一段）。
⚠️ glb 走 Interchange，不能用 AssetTools.import_asset_tasks（无界面的命令行里会断言崩溃）。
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
vcol = mel.create_material_expression(vc, unreal.MaterialExpressionVertexColor, -900, 0)
# 文明色（低模地图美术 M-8，借 0 A.D. 的做法：texdiffuse *= mix(playerColor, 1, mask)）：
# 顶点色 A = 0.5 的面是文明色部分（浅灰），乘上每个实例传进来的文明色（实例数据 0 ~ 2，没传 = 白，不变色）；
# A = 0 的面自发光（熔岩、泉水），A = 1 是普通的面
civ = []
for i in range(3):
    d = mel.create_material_expression(vc, unreal.MaterialExpressionPerInstanceCustomData, -900, 150 + 70 * i)
    d.set_editor_property('data_index', i)
    d.set_editor_property('const_default_value', 1.0)
    civ.append(d)
rg = mel.create_material_expression(vc, unreal.MaterialExpressionAppendVector, -700, 180)
mel.connect_material_expressions(civ[0], '', rg, 'A')
mel.connect_material_expressions(civ[1], '', rg, 'B')
rgb = mel.create_material_expression(vc, unreal.MaterialExpressionAppendVector, -550, 200)
mel.connect_material_expressions(rg, '', rgb, 'A')
mel.connect_material_expressions(civ[2], '', rgb, 'B')


def custom(code, names, x, y):
    e = mel.create_material_expression(vc, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property('code', code)
    e.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for name in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', name)
        ins.append(ci)
    e.set_editor_property('inputs', ins)
    return e


# ---------- 动画标记（2026-10-25 地图美术重做 R-8；与 Scripts/three/fx.mjs 的 makeModelMaterial 同一套逻辑）----------
# 每个顶点的 UV0（与 UV1 相同）= (能动多少, 这一面是什么)：0 硬物 · 0.1 枝叶 · 0.2 布 · 0.3 窗光 · 0.4 水 · 0.5 岩浆 · 0.6 原生质 · 0.7 火苗 · 0.8 发光 · 0.9 触须
# 实例数据 3 = 这一格被点的时刻（世界秒，渲染器点格子时写；没写 = -1000，不反应）。点击的反应合乎现实：枝叶一阵沙沙、布一阵风、
# 窗从里往外一圈圈亮起来、水起涟漪、岩浆翻涌、原生质抽一下、火苗窜高、发光的亮一下、触须缩一下；不做整体形变（房子不弹）
anim_uv = mel.create_material_expression(vc, unreal.MaterialExpressionTextureCoordinate, -1100, 600)
anim_uv.set_editor_property('coordinate_index', 0)
t_time = mel.create_material_expression(vc, unreal.MaterialExpressionTime, -1100, 700)
click = mel.create_material_expression(vc, unreal.MaterialExpressionPerInstanceCustomData, -1100, 800)
click.set_editor_property('data_index', 3)
click.set_editor_property('const_default_value', -1000.0)
try:
    lpos = mel.create_material_expression(vc, unreal.MaterialExpressionLocalPosition, -1100, 900)
except Exception:   # 没有 LocalPosition 节点的版本：用世界坐标减物体坐标
    wp = mel.create_material_expression(vc, unreal.MaterialExpressionWorldPosition, -1300, 900)
    op = mel.create_material_expression(vc, unreal.MaterialExpressionObjectPositionWS, -1300, 980)
    lpos = mel.create_material_expression(vc, unreal.MaterialExpressionSubtract, -1100, 900)
    mel.connect_material_expressions(wp, '', lpos, 'A')
    mel.connect_material_expressions(op, '', lpos, 'B')
vnormal = mel.create_material_expression(vc, unreal.MaterialExpressionVertexNormalWS, -1100, 1000)

COMMON = 'float kind = UV.y; float flex = UV.x; float dt = T - Click; float gust = (dt > 0.0 && dt < 3.0) ? exp(-dt * 1.6) : 0.0; '

BASE_CODE = COMMON + (
    'float m = saturate(1.0 - abs(A - 0.5) * 4.0); float3 c = Col * lerp(float3(1.0, 1.0, 1.0), Civ, m); '
    'float flow = sin(L.x * 0.21 + L.y * 0.13 - T * 1.6) * sin(L.y * 0.17 - L.x * 0.09 + T * 1.1); '
    'if (abs(kind - 0.4) < 0.04) { c *= 0.86 + 0.18 * flow + 0.16 * smoothstep(0.75, 1.0, sin(L.x * 0.4 + L.y * 0.3 + T * 2.2)); '
    'float d = length(L.xy); c += ((dt > 0.0 && dt < 3.0) ? (1.0 - smoothstep(0.0, 2.5, abs(d - dt * 40.0))) * exp(-dt * 1.2) : 0.0) * 0.35; } '
    'if (abs(kind - 0.6) < 0.04) c *= 0.9 + 0.15 * sin(T * 2.0 + dot(L.xy, float2(0.05, 0.07)) * 5.0); '
    'return c;')
vbase = custom(BASE_CODE, ('Col', 'A', 'Civ', 'UV', 'T', 'Click', 'L'), -300, 0)
for src, pin in ((vcol, 'Col'), (rgb, 'Civ'), (anim_uv, 'UV'), (t_time, 'T'), (click, 'Click'), (lpos, 'L')):
    mel.connect_material_expressions(src, '', vbase, pin)
mel.connect_material_expressions(vcol, 'A', vbase, 'A')
mel.connect_material_property(vbase, '', unreal.MaterialProperty.MP_BASE_COLOR)

vboost = mel.create_material_expression(vc, unreal.MaterialExpressionScalarParameter, -600, 400)
vboost.set_editor_property('parameter_name', 'EmissiveBoost')
vboost.set_editor_property('default_value', 4.0)
EMI_CODE = COMMON + (
    'float ph = dot(L.xy, float2(0.05, 0.07)); float pulse = 1.0; '
    'float flow = sin(L.x * 0.21 + L.y * 0.13 - T * 1.6) * sin(L.y * 0.17 - L.x * 0.09 + T * 1.1); '
    'if (abs(kind - 0.3) < 0.04) { float h = frac(sin(dot(floor(L.xy * 0.3), float2(127.1, 311.7))) * 43758.5453); '
    'pulse = 0.75 + 0.12 * sin(T * 3.0 + h * 40.0) * step(0.7, frac(h * 7.13)); '
    'float d = length(L); pulse += ((dt > 0.0 && dt < 4.0) ? (1.0 - smoothstep(dt * 60.0, dt * 60.0 + 8.0, d)) * exp(-dt * 0.5) : 0.0) * 1.6; } '
    'if (abs(kind - 0.5) < 0.04) pulse = 0.55 + 0.7 * smoothstep(-0.3, 1.0, flow) + gust * 1.5; '
    'if (abs(kind - 0.7) < 0.04) pulse = 0.75 + 0.3 * sin(T * 17.0 + ph * 9.0) * sin(T * 7.0) + gust * 1.2; '
    'if (abs(kind - 0.8) < 0.04) pulse = 0.65 + 0.4 * sin(T * 2.2 + ph * 3.0) + gust * 2.0; '
    'return Col * saturate(1.0 - A * 4.0) * Boost * pulse;')
vemi = custom(EMI_CODE, ('Col', 'A', 'Boost', 'UV', 'T', 'Click', 'L'), -300, 300)
for src, pin in ((vcol, 'Col'), (vboost, 'Boost'), (anim_uv, 'UV'), (t_time, 'T'), (click, 'Click'), (lpos, 'L')):
    mel.connect_material_expressions(src, '', vemi, pin)
mel.connect_material_expressions(vcol, 'A', vemi, 'A')
mel.connect_material_property(vemi, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# 世界位置偏移：枝叶摆、布飘、原生质鼓动、火苗抖、触须扭（UE 坐标 Z 朝上；three 的 y → UE 的 z）
WPO_CODE = COMMON + (
    'float ph = dot(L.xy, float2(0.013, 0.017)) * 6.0; float3 o = float3(0.0, 0.0, 0.0); '
    'if (abs(kind - 0.1) < 0.04) o.xy += float2(sin(T * 1.6 + ph), cos(T * 1.3 + ph * 1.3)) * (1.0 + gust * 3.5 * sin(dt * 9.0)) * flex; '
    'if (abs(kind - 0.2) < 0.04) { o.xy += float2(sin(T * 6.0 + L.z * 0.3 + ph), cos(T * 5.0 + ph)) * 0.8 * (1.0 + gust * 2.5) * flex; o.z += sin(T * 7.0 + L.x * 0.5) * 0.35 * flex; } '
    'if (abs(kind - 0.6) < 0.04) o += N * (sin(T * 2.0 + ph * 3.0) * 0.6 + gust * 1.6 * sin(dt * 14.0)) * flex; '
    'if (abs(kind - 0.7) < 0.04) { o.xy += float2(sin(T * 11.0 + ph), cos(T * 9.0 + ph)) * 0.5 * flex; o.z += (sin(T * 13.0 + ph * 2.0) * 0.8 + gust * 4.0) * flex; } '
    'if (abs(kind - 0.9) < 0.04) o.xy += float2(sin(T * 1.8 + L.z * 0.15 + ph), cos(T * 1.5 + L.z * 0.12 + ph)) * 2.0 * flex * (1.0 - gust * 0.7); '
    'return o;')
vwpo = custom(WPO_CODE, ('UV', 'T', 'Click', 'L', 'N'), -300, 700)
for src, pin in ((anim_uv, 'UV'), (t_time, 'T'), (click, 'Click'), (lpos, 'L'), (vnormal, 'N')):
    mel.connect_material_expressions(src, '', vwpo, pin)
mel.connect_material_property(vwpo, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

# 粗糙度：水面光滑一点（能反光），其余全粗糙
vrough = custom('return (abs(UV.y - 0.4) < 0.04) ? 0.15 : 1.0;', ('UV',), -300, 500)
vrough.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
mel.connect_material_expressions(anim_uv, '', vrough, 'UV')
mel.connect_material_property(vrough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(vc)
eal.save_asset(vc_path)

# ---------- 模型 ----------
manager = unreal.InterchangeManager.get_interchange_manager_scripted()
all_names = sorted(f[:-4] for f in os.listdir(SRC) if f.endswith('.glb'))
# 只导一部分（画风重做 G-6c）：环境变量 XW_PRIM_PREFIX=Lamb_ 只导这个前缀的；收尾删多余资产时仍按全部 glb 认
names = [n for n in all_names if n.startswith(os.environ.get('XW_PRIM_PREFIX', ''))]
mesh_dir = DEST + '/Meshes'
for name in names:
    source_data = unreal.InterchangeManager.create_source_data(os.path.join(SRC, name + '.glb'))
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('destination_name', name)
    ok = manager.import_asset(mesh_dir, source_data, params)
    log('import %-28s %s' % (name, 'ok' if ok else 'FAILED'))
eal.save_directory(DEST, only_if_is_dirty=bool(os.environ.get('XW_PRIM_PREFIX')), recursive=True)   # 只导一部分时别把旧模型全部重存一遍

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
    # 光照 UV 不自动生成（会写进 UV1，盖掉动画标记那一套）；面数超过 2 万的开 Nanite（区域底座、构筑神迹、天然神迹主格这类），其余关
    try:
        sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        bs = sme.get_lod_build_settings(mesh, 0)
        if bs.get_editor_property('generate_lightmap_u_vs'):
            bs.set_editor_property('generate_lightmap_u_vs', False)
            sme.set_lod_build_settings(mesh, 0, bs)
    except Exception as e:
        log('lightmap uv setting failed %s: %s' % (name, e))
    try:
        tris = mesh.get_num_triangles(0)
    except Exception:
        tris = 0
    ns = mesh.get_editor_property('nanite_settings')
    want = tris > 20000
    if ns.get_editor_property('enabled') != want:
        ns.set_editor_property('enabled', want)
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
    if obj.startswith(mesh_dir) and base not in all_names:
        log('remove extra ' + obj)
        eal.delete_asset(obj)
log('DONE %d meshes' % count)
