"""导入理性之树与天空屏障（第一版落地 L9d；设计见地图渲染器卡「理性之树与天空屏障」；模型由 Scripts/three/build_reason.mjs 导出）。

Source: ArtGen/three/Reason_*.glb
Dest:   /Game/XW/Reason/Meshes/<名字> · /Game/XW/Reason/Materials/M_XW*
着色器照样张 RawAssets/UIProto/tree.html 第 3 版的 GLSL 改写成 HLSL（three 的 y 朝上 → UE 的 z 朝上，米 → 厘米）：
  M_XWReasonTree   树：无光照、遮罩 + 抖动（不进半透明排序）；菲涅尔边光、树皮竖纹、光纹沿枝往上流、脉络；高处、离镜头近处淡掉
  M_XWReasonLeaf   光叶：加亮；世界位置偏移把面片转成朝镜头的柔光点，闪
  M_XWReasonFall   落叶：同上，材质里按时间落下、左右飘
  M_XWReasonRay    光束锥面：加亮、双面
  M_XWReasonMist   贴地薄雾与树根下的光圈：加亮
  M_XWBarrier      天上的枝（屏障）：无光照、预乘混合（夜里加亮，「白天」= 1 时盖一层偏实心的白）、不受雾
  M_XWOuterStar    屏障外的外神：加亮，实例数据 0 = 颜色（0 暗红 · 1 紫）、1 = 相位
参数（标量参数，Render/XWReasonTree 建动态材质实例每帧 / 每回合写）：TreeOpacity、RayAmount、MistAmount、BarrierCover、BarrierStrength、Sanity、Day、Glow。
网格：全精度 UV（沿枝长度到 5000 多）、不生成光照 UV、不留退化三角形、不开 Nanite。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/import_reason_tree.py" -unattended -nopause
"""
import os
import unreal

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT_DIR, 'ArtGen', 'three')
DEST = '/Game/XW/Reason'
MAT_DIR = DEST + '/Materials'
MESH_DIR = DEST + '/Meshes'
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
NAMES = ['Reason_Tree', 'Reason_Leaves', 'Reason_Fall', 'Reason_Rays', 'Reason_Mist', 'Reason_Sky', 'Reason_Star']


def log(m):
    unreal.log_warning('XW_REASON %s' % m)


for n in NAMES:
    assert os.path.isfile(os.path.join(SRC, n + '.glb')), 'Missing %s.glb (run node Scripts/three/build_reason.mjs first)' % n

# ---------- 公共 HLSL：值噪声、fbm（同样张 NOISE；Custom 节点里用结构体带函数）----------
NOISE = (
    'struct NZ { '
    'float h(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); } '
    'float n(float3 x) { float3 i = floor(x); float3 f = frac(x); f = f * f * (3.0 - 2.0 * f); '
    'return lerp(lerp(lerp(h(i), h(i + float3(1, 0, 0)), f.x), lerp(h(i + float3(0, 1, 0)), h(i + float3(1, 1, 0)), f.x), f.y), '
    'lerp(lerp(h(i + float3(0, 0, 1)), h(i + float3(1, 0, 1)), f.x), lerp(h(i + float3(0, 1, 1)), h(i + float3(1, 1, 1)), f.x), f.y), f.z); } '
    'float fbm(float3 p) { float a = 0.5, s = 0.0; for (int k = 0; k < 4; k++) { s += a * n(p); p *= 2.03; a *= 0.5; } return s; } '
    '}; NZ Z; ')


class Builder:
    """建一个材质：按名字缓存输入节点，Custom 节点按输入名自动接线。"""

    def __init__(self, name, blend, two_sided=False, isms=False):
        path = '%s/%s' % (MAT_DIR, name)
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        self.path = path
        self.mat = tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
        m = self.mat
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        m.set_editor_property('blend_mode', blend)
        m.set_editor_property('two_sided', two_sided)
        if isms:
            m.set_editor_property('used_with_instanced_static_meshes', True)
        if blend != unreal.BlendMode.BLEND_MASKED:
            for prop in ('use_translucency_vertex_fog', 'apply_fogging'):   # 天穹在 2.8 公里外，不让高度雾糊掉
                try:
                    m.set_editor_property(prop, False)
                except Exception:
                    pass
        self.nodes = {}
        self.y = 0

    def node(self, key):
        if key in self.nodes:
            return self.nodes[key]
        self.y += 90
        m = self.mat
        if key.startswith('UV'):
            e = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -1400, self.y)
            e.set_editor_property('coordinate_index', int(key[2:]))
        elif key == 'T':
            e = mel.create_material_expression(m, unreal.MaterialExpressionTime, -1400, self.y)
        elif key == 'W':
            e = mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -1400, self.y)
        elif key == 'O':
            e = mel.create_material_expression(m, unreal.MaterialExpressionObjectPositionWS, -1400, self.y)
        elif key == 'Cam':
            e = mel.create_material_expression(m, unreal.MaterialExpressionCameraPositionWS, -1400, self.y)
        elif key == 'N':
            e = mel.create_material_expression(m, unreal.MaterialExpressionVertexNormalWS, -1400, self.y)
        elif key.startswith('ICD'):
            e = mel.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, -1400, self.y)
            e.set_editor_property('data_index', int(key[3:]))
        else:   # 标量参数：名字 = 键，默认值见 DEFAULTS
            e = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1400, self.y)
            e.set_editor_property('parameter_name', key)
            e.set_editor_property('default_value', DEFAULTS[key])
        self.nodes[key] = e
        return e

    def custom(self, code, inputs, out_type, y):
        e = mel.create_material_expression(self.mat, unreal.MaterialExpressionCustom, -500, y)
        e.set_editor_property('code', code)
        e.set_editor_property('output_type', out_type)
        ins = []
        for name in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property('input_name', name)
            ins.append(ci)
        e.set_editor_property('inputs', ins)
        for name in inputs:
            mel.connect_material_expressions(self.node(name), '', e, name)
        return e

    def finish(self):
        mel.recompile_material(self.mat)
        eal.save_asset(self.path)
        log('material %s' % self.path)
        return self.mat


F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
DEFAULTS = {'TreeOpacity': 1.0, 'RayAmount': 0.0, 'MistAmount': 0.0, 'BarrierCover': 0.55, 'BarrierStrength': 1.0,
            'Sanity': 1.0, 'Day': 1.0, 'Glow': 1.0, 'Half': 47.0}
EMI = unreal.MaterialProperty.MP_EMISSIVE_COLOR

# ---------- 树 ----------
# UV0 = 沿枝长度（米）· 绕枝角度，UV1.x = 种子；L = 相对树底座的位置（厘米，z 朝上）
TREE_COMMON = NOISE + (
    'float along = UV0.x; float around = UV0.y; float seed = UV1.x; float3 L = W - O; '
    'float3 V = normalize(Cam - W); float3 Nn = normalize(N); float fres = abs(dot(Nn, V)); '
    'float ridge = 0.5 + 0.5 * sin(around * 6.2832 * 4.0 + along * 0.012 + seed * 9.0); ')
b = Builder('M_XWReasonTree', unreal.BlendMode.BLEND_MASKED)
emi = b.custom(TREE_COMMON + (
    'float bark = 0.75 + 0.25 * ridge; '
    'float3 base = lerp(float3(0.2, 0.34, 0.6), float3(0.78, 0.9, 1.0), fres * fres) * bark; '
    'float sky = 0.5 + 0.5 * Nn.z; float rim = pow(1.0 - fres, 2.6); '
    'float streak = pow(0.5 + 0.5 * sin(along * 0.04 - T * 1.4 + seed * 12.0), 14.0) * smoothstep(0.55, 1.0, ridge); '
    'float vein = smoothstep(0.6, 0.8, Z.n(float3(along * 0.06, around * 6.0, T * 0.25 + seed * 5.0))); '
    'float mad = 1.0 - Sanity; '
    'float3 col = base * (0.22 + 0.12 * sky) + float3(0.42, 0.78, 1.0) * rim * 0.65 + float3(0.82, 0.95, 1.0) * (streak * 1.1 + vein * 0.22); '
    'col = lerp(col, col * float3(0.75, 0.55, 0.95), mad * 0.6); '
    'col *= lerp(1.0, 1.6, Day); return col * Glow;'),
    ['UV0', 'UV1', 'W', 'O', 'Cam', 'N', 'T', 'Sanity', 'Day', 'Glow'], F3, 0)
mel.connect_material_property(emi, '', EMI)
op = b.custom(
    'float3 L = W - O; float hf = 1.0 - smoothstep(100000.0, 150000.0, L.z); '
    'float nearF = smoothstep(1200.0, 7000.0, distance(Cam, W)); return TreeOpacity * hf * nearF;',
    ['W', 'O', 'Cam', 'TreeOpacity'], F1, 400)
dither = mel.create_material_expression(b.mat, unreal.MaterialExpressionMaterialFunctionCall, -250, 400)   # DitherTemporalAA 是引擎自带的材质函数
dither.set_editor_property('material_function', unreal.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
mel.connect_material_expressions(op, '', dither, 'Alpha Threshold')
mel.connect_material_property(dither, '', unreal.MaterialProperty.MP_OPACITY_MASK)
b.finish()

# ---------- 光叶 / 落叶：四方面片 → 朝镜头的柔光点 ----------
# UV0 = 角（−1 / 1；面片铺在 UE 的 xy 平面上，three 的 xz），UV1 = 速度 · 相位；Half = 面片半边（厘米）
# 落叶：f = mod(t·速度 + 相位·600, 高)，往下落 f 米，左右飘 7 米（同样张）
def glow_material(name, fall):
    b = Builder(name, unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
    motion = (
        'float h = L0.z / 100.0; float f = fmod(T * sp + ph * 600.0, max(h, 1.0)); '
        'L0.z -= f * 100.0; L0.x += sin(T * 0.6 + ph * 30.0) * 700.0; L0.y += cos(T * 0.5 + ph * 20.0) * 700.0; ') if fall else ''
    wpo = b.custom(
        'float2 c = UV0; float sp = UV1.x; float ph = UV1.y; '
        'float3 L0 = (W - O) - float3(c.x, c.y, 0.0) * Half; ' + motion +
        'float3 ctr = O + L0; float3 fw = normalize(ctr - Cam); '
        'float3 rt = cross(fw, float3(0.0, 0.0, 1.0)); rt = dot(rt, rt) < 1e-4 ? float3(1.0, 0.0, 0.0) : normalize(rt); '
        'float3 up = cross(rt, fw); float s = Half * (0.6 + ph * 0.8); '
        'return ctr + (rt * c.x + up * c.y) * s - W;',
        ['UV0', 'UV1', 'W', 'O', 'Cam', 'T', 'Half'], F3, 600)
    mel.connect_material_property(wpo, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    if fall:
        alpha = 'float va = smoothstep(0.0, 40.0, (W.z - O.z) / 100.0) * 0.85; '
    else:
        alpha = 'float va = (0.35 + 0.65 * pow(0.5 + 0.5 * sin(T * sp * 0.5 + ph * 40.0), 3.0)) * TreeOpacity; '
    emi = b.custom(
        'float sp = UV1.x; float ph = UV1.y; ' + alpha +
        'va *= smoothstep(1000.0, 6000.0, distance(Cam, W)); '
        'float2 c = UV0 * 0.5; float d2 = dot(c, c); '
        'float a = (exp(-d2 * 28.0) + 0.35 * exp(-d2 * 6.0)) * va; '
        'return lerp(float3(0.62, 0.86, 1.0), float3(0.95, 0.98, 1.0), ph) * a * Glow;',
        ['UV0', 'UV1', 'W', 'O', 'Cam', 'T', 'TreeOpacity', 'Glow'], F3, 0)
    mel.connect_material_property(emi, '', EMI)
    return b.finish()


glow_material('M_XWReasonLeaf', False)
glow_material('M_XWReasonFall', True)

# ---------- 光束锥面 ----------
b = Builder('M_XWReasonRay', unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
emi = b.custom(NOISE + (
    'float vF = pow(abs(dot(normalize(N), normalize(Cam - W))), 1.5); '
    'float s = Z.n(float3(UV0.x * 44.0, UV0.y * 1.2 - T * 0.04, 1.0)); s = smoothstep(0.5, 0.95, s); '
    'float a = s * pow(UV0.y, 1.6) * (1.0 - smoothstep(0.8, 1.0, UV0.y)) * vF * 0.11 * RayAmount; '
    'return float3(0.66, 0.86, 1.0) * a * Glow;'),
    ['UV0', 'N', 'W', 'Cam', 'T', 'RayAmount', 'Glow'], F3, 0)
mel.connect_material_property(emi, '', EMI)
b.finish()

# ---------- 贴地薄雾（UV1 = 噪声偏移 · 半径米）与树根下的光圈（UV1.x = −1）----------
b = Builder('M_XWReasonMist', unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
emi = b.custom(NOISE + (
    'if (UV1.x < 0.0) { float dr = length(UV0 - 0.5) * 2.0; float ar = saturate(1.0 - dr); ar = ar * ar * (0.3 + 0.07 * sin(T * 1.3)); '
    'return float3(0.55, 0.85, 1.0) * ar * Glow; } '
    'float2 p = (W.xy - O.xy) / 100.0; float d = length(p); '
    'float n = Z.fbm(float3(p * 0.012, T * 0.03) + float3(UV1.x, 0.0, 0.0)); '
    'float a = smoothstep(0.42, 0.75, n) * (1.0 - smoothstep(60.0, UV1.y, d)) * 0.16 * MistAmount; '
    'return lerp(float3(0.55, 0.8, 1.0), float3(0.45, 0.35, 0.6), smoothstep(40.0, 260.0, d)) * a * Glow;'),
    ['UV0', 'UV1', 'W', 'O', 'T', 'MistAmount', 'Glow'], F3, 0)
mel.connect_material_property(emi, '', EMI)
b.finish()

# ---------- 天上的枝（屏障）----------
# UV0 = 横向 −1 / 1 · 沿枝长度（米），UV1 = 种子 · 宽度，UV2.x = 第几根主枝（9 根）；方向 = 相对天穹中心
# 预乘混合：结果 = 自发光 + 底色 ×（1 − 不透明度）。夜里不透明度 0 = 加亮；白天给不透明度 = 盖一层偏实心的白（第六节问题 5 丙）
BARRIER = NOISE + (
    'float3 dir = normalize(W - O); float x = UV0.x; float along = UV0.y; float seed = UV1.x; float wid = UV1.y; float limb = UV2.x; '
    'float core = exp(-x * x * 90.0); float halo = exp(-x * x * 7.0) * 0.22; '
    'float n = Z.fbm(dir * 2.3 + float3(T * 0.012, T * 0.02, -T * 0.009)); '
    'float thr = lerp(0.78, 0.22, BarrierCover); float reveal = smoothstep(thr - 0.08, thr + 0.08, n); '
    'float pulse = 0.5 + 0.9 * pow(0.5 + 0.5 * sin(along * 0.004 - T * 0.7 + seed * 6.283), 10.0); '
    'float slot = floor(T / 7.0); float act = fmod(slot * 5.0, 9.0); float ph = frac(T / 7.0); '
    'float flash = (abs(limb - act) < 0.5 ? 1.0 : 0.0) * exp(-pow((along - ph * 5200.0) / 380.0, 2.0)) * 3.0; '
    'float vis = max(reveal, saturate(flash)); '
    'float mad = 1.0 - Sanity; '
    'float flick = lerp(1.0, step(0.4, Z.h(float3(floor(T * 11.0), seed * 13.0, 1.0))), mad * 0.85); '
    'float3 col = lerp(float3(0.5, 0.76, 1.0), float3(0.93, 0.98, 1.0), core); '
    'float crack = step(0.62, Z.h(float3(seed * 7.0, 2.0, 3.0))); '
    'col = lerp(col, lerp(float3(0.56, 0.45, 0.9), float3(0.84, 0.15, 0.23), crack), mad * 0.85); '
    'float hor = smoothstep(0.03, 0.22, dir.z); float wn = 0.45 + 0.55 * saturate(wid / 13.0); '
    'float a = (core * 1.6 + halo) * vis * (pulse + flash) * flick * hor * wn * BarrierStrength; '
    'col = lerp(col, float3(1.0, 1.0, 1.0), 0.6 * Day); a = lerp(a, min(a * 0.8, 0.9), Day); ')
b = Builder('M_XWBarrier', unreal.BlendMode.BLEND_ALPHA_COMPOSITE, two_sided=True)
ins = ['UV0', 'UV1', 'UV2', 'W', 'O', 'T', 'BarrierCover', 'BarrierStrength', 'Sanity', 'Day', 'Glow']
emi = b.custom(BARRIER + 'return col * a * Glow;', ins, F3, 0)
mel.connect_material_property(emi, '', EMI)
opa = b.custom(BARRIER + 'return saturate(a * Day);', ins, F1, 400)
mel.connect_material_property(opa, '', unreal.MaterialProperty.MP_OPACITY)
b.finish()

# ---------- 外神的星：一片面片，按到中心的角距画柔光点（同样张背景天空里的那两层高斯）----------
b = Builder('M_XWOuterStar', unreal.BlendMode.BLEND_ADDITIVE, two_sided=True, isms=True)
emi = b.custom(
    'float dr = length(UV0 - 0.5) * 0.24; float k = dr * dr * 0.5; '
    'float g = exp(-k * 5000.0) * 0.9 + exp(-k * 260.0) * 0.07; '
    'float3 col = lerp(float3(0.84, 0.15, 0.23), float3(0.56, 0.45, 0.9), ICD0); '
    'return col * g * (0.7 + 0.3 * sin(T * 0.7 + ICD1)) * (1.0 - Day * 0.75) * Glow;',
    ['UV0', 'ICD0', 'ICD1', 'T', 'Day', 'Glow'], F3, 0)
mel.connect_material_property(emi, '', EMI)
b.finish()

MATS = {'Reason_Tree': 'M_XWReasonTree', 'Reason_Leaves': 'M_XWReasonLeaf', 'Reason_Fall': 'M_XWReasonFall', 'Reason_Rays': 'M_XWReasonRay',
        'Reason_Mist': 'M_XWReasonMist', 'Reason_Sky': 'M_XWBarrier', 'Reason_Star': 'M_XWOuterStar'}

# ---------- 网格 ----------
manager = unreal.InterchangeManager.get_interchange_manager_scripted()
for name in NAMES:
    source_data = unreal.InterchangeManager.create_source_data(os.path.join(SRC, name + '.glb'))
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('destination_name', name)
    ok = manager.import_asset(MESH_DIR, source_data, params)
    log('import %-14s %s' % (name, 'ok' if ok else 'FAILED'))
eal.save_directory(DEST, only_if_is_dirty=False, recursive=True)

sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for name in NAMES:
    nested = '%s/%s/StaticMeshes/%s' % (MESH_DIR, name, name)
    flat = '%s/%s' % (MESH_DIR, name)
    path = nested if eal.does_asset_exist(nested) else flat
    if path != flat:   # Interchange 放进 <名字>/StaticMeshes/ 下一层；挪到 Meshes/<名字>
        if eal.does_asset_exist(flat):
            eal.delete_asset(flat)
        if eal.rename_asset(path, flat):
            path = flat
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        log('MISSING ' + name)
        continue
    mat = unreal.load_asset('%s/%s' % (MAT_DIR, MATS[name]))
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, mat)
    bs = sme.get_lod_build_settings(mesh, 0)
    bs.set_editor_property('generate_lightmap_u_vs', False)
    bs.set_editor_property('use_full_precision_u_vs', True)
    bs.set_editor_property('remove_degenerates', False)
    sme.set_lod_build_settings(mesh, 0, bs)
    ns = mesh.get_editor_property('nanite_settings')
    if ns.get_editor_property('enabled'):
        ns.set_editor_property('enabled', False)
        mesh.set_editor_property('nanite_settings', ns)
    if name == 'Reason_Fall':   # 落叶在材质里往下落到地面，包围盒往下补 500 米，免得被裁掉
        mesh.set_editor_property('negative_bounds_extension', unreal.Vector(0.0, 0.0, 50000.0))
    eal.save_asset(path)
    if eal.does_directory_exist('%s/%s' % (MESH_DIR, name)):
        eal.delete_directory('%s/%s' % (MESH_DIR, name))
    bb = mesh.get_bounding_box()
    log('BOUNDS %s uv=%d verts=%d %.0f x %.0f x %.0f (z %.0f..%.0f)' % (
        name, sme.get_num_uv_channels(mesh, 0), mesh.get_num_vertices(0),
        bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z, bb.min.z, bb.max.z))

# Interchange 顺手建的默认材质 / 贴图，不是我们的就删掉
for p in eal.list_assets(DEST, recursive=True):
    obj = p.rsplit('.', 1)[0]
    base = obj.rsplit('/', 1)[-1]
    if obj.startswith(MESH_DIR) and base not in NAMES:
        log('remove extra ' + obj)
        eal.delete_asset(obj)
log('DONE')
