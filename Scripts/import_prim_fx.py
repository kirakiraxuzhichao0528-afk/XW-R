"""地图效果层的材质与网格（2026-10-25 地图美术重做 R-8；照 Scripts/three/fx.mjs 的粒子、雾、特殊着色面移植）。

Source: ArtGen/three/Prim_FX_Disc.glb、Prim_FX_Quad.glb（Scripts/three/models/fx_meshes.mjs）
Dest:   /Game/XW/Prim/Meshes/Prim_FX_*、/Game/XW/Prim/Materials/M_XWPrimFX_ParticleAdd、M_XWPrimFX_ParticleAlpha、M_XWPrimFX_Surface

不用 Niagara：一颗粒子 = 四方面片 Prim_FX_Quad 的一个实例，世界位置偏移里转向镜头、按时间算轨迹（同 fx.mjs 粒子的顶点着色器），
像素按到面片中心的距离做圆形柔边（同 fx.mjs 点精灵的片元着色器；2026-10-26 由小八面体换来，地图渲染器卡「新设计：效果层的烟」）；
雾、眼、岩浆池、水池、原生质池、漩涡、半透明水面、符文圈 = 圆盘 Prim_FX_Disc 的一个实例，按本地坐标算颜色（同 fx.mjs 的 SURFACES）。
实例数据的排法与渲染器 AXWMapRenderer 的效果层一致（XWModelFX.h），改一处要两处一起改。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/import_prim_fx.py" -unattended -nopause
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
    unreal.log_warning('XW_PRIMFX %s' % m)


NOISE = ('struct XWN { '
         'float h21(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); } '
         'float vn(float2 p) { float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f); '
         'return lerp(lerp(h21(i), h21(i + float2(1.0, 0.0)), f.x), lerp(h21(i + float2(0.0, 1.0)), h21(i + float2(1.0, 1.0)), f.x), f.y); } '
         'float fbm(float2 p) { float s = 0.0; float a = 0.5; for (int i = 0; i < 5; i++) { s += a * vn(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; } '
         'float3 lin(float3 c) { return pow(c, 2.2); } }; XWN n; ')


def new_material(name, blend):
    path = '%s/Materials/%s' % (DEST, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset(name, DEST + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('used_with_instanced_static_meshes', True)
    m.set_editor_property('blend_mode', blend)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    return m, path


def custom(m, code, names, x, y, out=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    e = mel.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property('code', code)
    e.set_editor_property('output_type', out)
    ins = []
    for name in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', name)
        ins.append(ci)
    e.set_editor_property('inputs', ins)
    return e


def data(m, index, default, x, y):
    d = mel.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, x, y)
    d.set_editor_property('data_index', index)
    d.set_editor_property('const_default_value', default)
    return d


def vec3(m, a, b, c, x, y):
    ab = mel.create_material_expression(m, unreal.MaterialExpressionAppendVector, x, y)
    mel.connect_material_expressions(a, '', ab, 'A')
    mel.connect_material_expressions(b, '', ab, 'B')
    abc = mel.create_material_expression(m, unreal.MaterialExpressionAppendVector, x + 120, y)
    mel.connect_material_expressions(ab, '', abc, 'A')
    mel.connect_material_expressions(c, '', abc, 'B')
    return abc


def local_pos(m, x, y):
    try:
        e = mel.create_material_expression(m, unreal.MaterialExpressionLocalPosition, x, y)
        log('LocalPosition node ok')
        return e
    except Exception:
        log('LocalPosition node missing, falling back to WorldPosition - ObjectPositionWS (includes instance scale)')
        wp = mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, x - 200, y)
        op = mel.create_material_expression(m, unreal.MaterialExpressionObjectPositionWS, x - 200, y + 80)
        s = mel.create_material_expression(m, unreal.MaterialExpressionSubtract, x, y)
        mel.connect_material_expressions(wp, '', s, 'A')
        mel.connect_material_expressions(op, '', s, 'B')
        return s


# ---------------------------------------------------------------- 粒子
# 实例数据：0 种类（fx.mjs 的 PARTICLE_KINDS）· 1 种子 · 2 半径 · 3 高度 · 4 速度 · 5 只在点击时出现 · 6 点击时刻 · 7~9 颜色 · 10~12 第二颜色 ·
# 13 面片半边（厘米）· 14 实例缩放（只为撑大包围盒、免得粒子飘离发射点后被剔掉；顶点偏移里抵掉）
# 轨迹算在 UE 坐标里：three 的 (x, y, z) → UE (x, z, y)，y 朝上换成 z 朝上
PARTICLE_CORE = NOISE + (
    'float k = Kind; float3 s = float3(Seed, frac(Seed * 7.13 + 0.31), frac(Seed * 13.7 + 0.77)); '
    'float burst = (T >= Click) ? saturate(1.0 - (T - Click) / 2.5) : 0.0; '
    'float sp = Speed * (1.0 + burst * 2.5); '
    'float t = frac(s.x + T * sp * (0.05 + s.y * 0.06)); '
    'float3 p = float3(0.0, 0.0, 0.0); float a = 1.0; '
    'if (k < 0.5) { float ang = s.z * 6.2832 + t * 7.0; float rad = 3.0 + t * R * (0.4 + s.y); p = float3(cos(ang) * rad, sin(ang) * rad, t * H); a = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.6, 1.0, t)); } '
    'else if (k < 1.5) { float ang = s.x * 6.2832 + T * 0.08 * (s.y - 0.5) * sp; float rad = R * (0.6 + s.y * 0.4); p = float3(cos(ang) * rad, sin(ang) * rad, H * (0.2 + s.z * 0.6) + sin(T * 1.3 + s.x * 20.0) * 8.0); a = 0.5 + 0.5 * sin(T * 2.0 + s.z * 30.0); } '
    'else if (k < 2.5 || (k > 8.5 && k < 9.5)) { float r0 = R * sqrt(s.y); p = float3(cos(s.z * 6.28) * r0 + sin(t * 6.0 + s.x * 9.0) * 6.0 * t, sin(s.z * 6.28) * r0 + cos(t * 5.0 + s.y * 9.0) * 6.0 * t, t * H); a = (1.0 - t) * smoothstep(0.0, 0.1, t); } '
    'else if (k < 4.5 || (k > 5.5 && k < 6.5) || k > 9.5) { float r0 = R * sqrt(s.y); float fall = k > 9.5 ? 1.6 : 1.0; float sway = (k > 5.5 && k < 6.5) ? 10.0 : 4.0; '
    'p = float3(cos(s.z * 6.28) * r0 + sin(t * 9.0 + s.x * 7.0) * sway, sin(s.z * 6.28) * r0 + cos(t * 7.0) * 4.0, H * (1.0 - frac(t * fall))); a = smoothstep(0.0, 0.1, t) * (1.0 - smoothstep(0.85, 1.0, t)); } '
    'else if (k < 5.5) { float r0 = R * sqrt(s.y); p = float3(cos(s.z * 6.28) * r0, sin(s.z * 6.28) * r0 + sin(t * 10.0) * 1.5, t * H); a = 1.0 - t; } '
    'else if (k < 7.5) { p = float3((s.x - 0.5) * 2.0 * R + sin(T * 0.3 + s.y * 9.0) * 6.0, (s.z - 0.5) * 2.0 * R, s.y * H + sin(T * 0.5 + s.z * 9.0) * 4.0); a = 0.4 + 0.4 * sin(T + s.x * 30.0); } '
    'else { p = float3(sin(t * 3.0 + s.x * 6.0) * 3.0 * t + t * 10.0, cos(t * 2.0 + s.y * 6.0) * 3.0 * t, t * H); a = (1.0 - t) * smoothstep(0.0, 0.15, t) * 0.6; } '
    'if (BurstOnly > 0.5) { a *= burst; } else { a *= 1.0 + burst * 1.5; } ')
PARTICLE_INPUTS = ('Kind', 'Seed', 'R', 'H', 'Speed', 'BurstOnly', 'T', 'Click')
# 广告牌：面片的角在本地 (±1, ±1, 0)；先抵掉网格本身（本地坐标 × 实例缩放），再沿镜头的右、上两个方向摆出半边 Half 的方块。
# 烟、蒸汽越飘越大（1 + 3t），点格时大 0.6 倍（同 fx.mjs 的 gl_PointSize）
BILLBOARD = ('float3 cr = ResolvedView.ViewToTranslatedWorld[0].xyz; float3 cu = ResolvedView.ViewToTranslatedWorld[1].xyz; '
             'float g = (k > 7.5 && k < 9.5) ? (1.0 + t * 3.0) : 1.0; float hs = Half * g * (1.0 + burst * 0.6); '
             'float2 c = sign(L.xy); return p + (cr * c.x + cu * c.y) * hs - L * Scale;')
# 圆形柔边：UV 是顶点着色器算的角（−1 ~ 1），d = 到中心的距离（0 ~ 0.5 对上 gl_PointCoord − 0.5）；落叶压扁成椭圆
SHAPE = ('float2 c = UV * 0.5; float shape = 1.0 - smoothstep(0.15, 0.5, length(c)); '
         'if (Kind > 5.5 && Kind < 6.5) { shape = 1.0 - smoothstep(0.2, 0.5, length(c * float2(1.0, 2.2))); } ')


def particle_material(name, blend, additive):
    m, path = new_material(name, blend)
    t_time = mel.create_material_expression(m, unreal.MaterialExpressionTime, -1300, 0)
    d = [data(m, i, 0.0, -1300, 80 + 60 * i) for i in range(15)]
    c1 = vec3(m, d[7], d[8], d[9], -1100, 700)
    c2 = vec3(m, d[10], d[11], d[12], -1100, 800)
    lp = local_pos(m, -1100, 1000)

    def wire(e, extra):
        for i, pin in enumerate(PARTICLE_INPUTS[:6]):
            mel.connect_material_expressions(d[i], '', e, pin)
        mel.connect_material_expressions(t_time, '', e, 'T')
        mel.connect_material_expressions(d[6], '', e, 'Click')
        for src, pin in extra:
            mel.connect_material_expressions(src, '', e, pin)

    wpo = custom(m, PARTICLE_CORE + BILLBOARD, PARTICLE_INPUTS + ('L', 'Half', 'Scale'), -500, 600)
    wire(wpo, [(lp, 'L'), (d[13], 'Half'), (d[14], 'Scale')])
    mel.connect_material_property(wpo, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    # 面片的角（−1 ~ 1）在顶点着色器里算、插值给像素（顶点插值节点）
    corner = custom(m, 'return sign(L.xy);', ('L',), -900, 1100, unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    mel.connect_material_expressions(lp, '', corner, 'L')
    uv = mel.create_material_expression(m, unreal.MaterialExpressionVertexInterpolator, -700, 1100)
    mel.connect_material_expressions(corner, '', uv, 'VS')

    glow = '(k < 2.5 ? 1.6 : 1.0) * 2.0' if additive else '1.0'
    emi = custom(m, PARTICLE_CORE + SHAPE + 'float3 cc = lerp(C1, C2, t) * %s; return %s;' % (glow, 'cc * saturate(a) * shape' if additive else 'cc'),
                 PARTICLE_INPUTS + ('C1', 'C2', 'UV'), -500, 0)
    wire(emi, [(c1, 'C1'), (c2, 'C2'), (uv, 'UV')])
    mel.connect_material_property(emi, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if not additive:
        op = custom(m, PARTICLE_CORE + SHAPE + 'return saturate(a) * shape;', PARTICLE_INPUTS + ('UV',), -500, 300, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        wire(op, [(uv, 'UV')])
        mel.connect_material_property(op, '', unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_asset(path)
    log('material %s' % path)
    return m


particle_material('M_XWPrimFX_ParticleAdd', unreal.BlendMode.BLEND_ADDITIVE, True)
particle_material('M_XWPrimFX_ParticleAlpha', unreal.BlendMode.BLEND_TRANSLUCENT, False)

# ---------------------------------------------------------------- 特殊着色面与雾（圆盘，半径 100 厘米 × 实例缩放）
# 实例数据：0 种类（0 眼 · 1 岩浆 · 2 水池 · 3 原生质 · 4 漩涡 · 5 半透明水面 · 6 符文圈 · 7 雾）· 1 点击时刻 · 2~4 颜色 A（hot / shallow / 雾色）·
# 5~7 颜色 B（cool / deep）· 8 雾内圈（占半径的比例）· 9 雾不透明度
# P = 圆盘上的点（÷ 半径，−1 ~ 1；three 的 CircleGeometry 转平后 vP.y = −z，UE 里 three 的 z 是 Y，所以取 (X, −Y)）
SURFACE = NOISE + (
    'float2 p = float2(L.x, -L.y) / 100.0; float r = length(p); float m = Mode; '
    'float pulse = (T >= Click) ? saturate(1.0 - (T - Click) * 0.55) : 0.0; '
    'float3 col = float3(0.0, 0.0, 0.0); float alpha = 1.0; '
    'if (m < 0.5) { '
    '  float2 c = p; float rc = length(c); float ang = atan2(c.y, c.x); '
    '  float pupilR = 0.17 * (1.0 - pulse * 0.45) + 0.012 * sin(T * 1.3); '
    '  float3 shal = n.lin(float3(0.16, 0.62, 0.58)); float3 sand = n.lin(float3(0.93, 0.86, 0.76)); '
    '  float caust = pow(abs(sin(n.fbm(p * 6.0 + float2(T * 0.15, T * 0.1)) * 9.0)), 6.0); '
    '  col = lerp(shal, n.lin(float3(0.08, 0.36, 0.46)), smoothstep(0.98, 0.62, r)); '
    '  col += caust * 0.1 * smoothstep(0.62, 0.95, r); '
    '  col = lerp(col, sand, smoothstep(0.93, 1.0, r)); '
    '  float foam = 1.0 - smoothstep(0.0, 0.025, abs(r - 0.94 - 0.012 * sin(ang * 7.0 + T * 1.5))); '
    '  col = lerp(col, float3(1.0, 1.0, 1.0), foam * 0.8); '
    '  float limb = smoothstep(0.58, 0.62, rc); '
    '  float fib = n.fbm(float2(ang * 7.0 + T * 0.05, rc * 9.0 - T * 0.08)); '
    '  float streak = pow(abs(sin(ang * 46.0 + n.fbm(float2(ang * 3.0, rc * 4.0)) * 6.0)), 3.0); '
    '  float3 irisA = n.lin(float3(0.05, 0.30, 0.78)); float3 irisB = n.lin(float3(0.30, 0.85, 1.0)); float3 irisC = n.lin(float3(0.72, 0.98, 1.0)); '
    '  float3 iris = lerp(irisA, irisB, smoothstep(0.25, 0.75, fib)); '
    '  iris = lerp(iris, irisC, streak * 0.35 * smoothstep(pupilR, 0.5, rc)); '
    '  iris = lerp(iris, irisC, (1.0 - smoothstep(0.0, 0.04, abs(rc - pupilR - 0.07))) * 0.35); '
    '  iris *= 0.55 + 0.35 * (1.0 - rc / 0.6); '
    '  iris = lerp(iris, n.lin(float3(0.02, 0.08, 0.22)), smoothstep(0.5, 0.6, rc)); '
    '  iris *= 1.0 + pulse * 1.2; '
    '  col = lerp(iris, col, limb); '
    '  float pm = 1.0 - smoothstep(pupilR - 0.012, pupilR + 0.012, rc); '
    '  float2 sp = float2(ang * 3.0 + T * 0.04, rc * 40.0); '
    '  float star = step(0.985, n.h21(floor(sp * float2(6.0, 1.0)))) * smoothstep(pupilR, 0.0, rc); '
    '  float3 abyss = n.lin(float3(0.03, 0.01, 0.05)) + n.lin(float3(0.45, 0.30, 0.85)) * star * (0.6 + 0.4 * sin(T * 3.0 + n.h21(floor(sp)) * 6.0)); '
    '  abyss += n.lin(float3(0.25, 0.10, 0.40)) * smoothstep(pupilR, 0.0, rc) * 0.15; '
    '  col = lerp(col, abyss, pm); '
    '  float wave = pulse > 0.0 ? (1.0 - smoothstep(0.0, 0.03, abs(r - (1.0 - pulse)))) * pulse : 0.0; '
    '  col += n.lin(float3(0.6, 1.0, 0.95)) * wave * 1.5; '
    '  float spec = 1.0 - smoothstep(0.0, 0.05, length((p - float2(-0.2, 0.22)) * float2(1.0, 1.6))); '
    '  col += float3(1.0, 1.0, 1.0) * spec * 0.6; '
    '  alpha = 1.0 - smoothstep(0.995, 1.0, r); '
    '} else if (m < 1.5) { '
    '  float nn = n.fbm(p * 4.0 + float2(T * 0.12, -T * 0.08)); float mm = n.fbm(p * 9.0 - float2(T * 0.2, T * 0.05)); '
    '  float crack = smoothstep(0.42, 0.5, nn) * (1.0 - smoothstep(0.5, 0.62, nn)); '
    '  float hot = smoothstep(0.35, 0.75, mm) * (1.0 - r * 0.6) + crack + pulse * 0.8; '
    '  col = lerp(B, A, saturate(hot)) * (1.0 + pulse * 1.5 + crack * 1.5) * (1.0 + 0.4 * smoothstep(0.7, 1.0, 1.0 - r)); '
    '  alpha = 1.0 - smoothstep(0.96, 1.0, r); '
    '} else if (m < 2.5) { '
    '  col = lerp(B, A, smoothstep(0.3, 1.0, r)); '
    '  col += pow(abs(sin(n.fbm(p * 7.0 + T * 0.1) * 9.0)), 6.0) * 0.12; '
    '  col += (1.0 - smoothstep(0.0, 0.04, abs(r - (1.0 - pulse) * 0.8))) * pulse * 0.6; '
    '  alpha = 0.92 * (1.0 - smoothstep(0.97, 1.0, r)); '
    '} else if (m < 3.5) { '
    '  float nn = n.fbm(p * 5.0 + float2(sin(T * 0.3), cos(T * 0.25)) * 0.6); '
    '  float cell = smoothstep(0.55, 0.62, n.fbm(p * 12.0 + T * 0.05)); '
    '  col = lerp(n.lin(float3(0.32, 0.24, 0.40)), n.lin(float3(0.78, 0.62, 0.74)), nn) - cell * 0.15; '
    '  float pus = step(0.92, n.h21(floor(p * 18.0))) * (0.6 + 0.4 * sin(T * 2.0 + n.h21(floor(p * 18.0)) * 9.0)); '
    '  col += n.lin(float3(0.75, 0.5, 1.0)) * pus * 1.5 * (1.0 + pulse * 2.0); '
    '  alpha = 1.0 - smoothstep(0.95, 1.0, r); '
    '} else if (m < 4.5) { '
    '  float a = atan2(p.y, p.x); float s = frac((a + log(r + 0.05) * 2.6 + T * (0.6 + pulse)) / 6.2832 * 3.0); '
    '  col = lerp(n.lin(float3(0.06, 0.18, 0.30)), n.lin(float3(0.18, 0.38, 0.52)), smoothstep(0.2, 1.0, r)); '
    '  col = lerp(col, float3(0.92, 0.92, 0.92), smoothstep(0.86, 0.94, s) * smoothstep(0.08, 0.3, r)); '
    '  col *= smoothstep(0.0, 0.25, r) * 0.9 + 0.1; '
    '  alpha = 1.0 - smoothstep(0.96, 1.0, r); '
    '} else if (m < 5.5) { '
    '  col = A + pow(abs(sin(n.fbm(p * 6.0 + T * 0.1) * 9.0)), 6.0) * 0.15; '
    '  alpha = 0.38 * smoothstep(0.5, 0.55, r) * (1.0 - smoothstep(0.97, 1.0, r)); '
    '} else if (m < 6.5) { '
    '  float a = atan2(p.y, p.x) + T * 0.1; '
    '  float band = smoothstep(0.8, 0.84, r) * (1.0 - smoothstep(0.96, 1.0, r)); '
    '  float glyph = step(0.5, n.h21(floor(float2(a * 12.0, r * 10.0)))) * band; '
    '  float ring = (1.0 - smoothstep(0.0, 0.01, abs(r - 0.78))) + (1.0 - smoothstep(0.0, 0.01, abs(r - 0.98))); '
    '  col = A * (1.5 + pulse * 2.0); '
    '  alpha = saturate(glyph * 0.9 + ring) * (0.7 + 0.3 * sin(T * 2.0)); '
    '} else { '
    '  float a = atan2(p.y, p.x); '
    '  float nn = n.fbm(float2(a * 3.0 + T * 0.06, r * 3.3 - T * 0.05)); '
    '  float band = smoothstep(Inner, Inner + (1.0 - Inner) * 0.4, r) * (1.0 - smoothstep(1.0 - (1.0 - Inner) * 0.3, 1.0, r)); '
    '  col = A; alpha = band * smoothstep(0.45, 0.8, nn) * Op; '
    '} ')
SURFACE_INPUTS = ('L', 'Mode', 'T', 'Click', 'A', 'B', 'Inner', 'Op')

sm, spath = new_material('M_XWPrimFX_Surface', unreal.BlendMode.BLEND_TRANSLUCENT)
s_time = mel.create_material_expression(sm, unreal.MaterialExpressionTime, -1300, 0)
sd = [data(sm, i, 0.0, -1300, 80 + 60 * i) for i in range(10)]
s_a = vec3(sm, sd[2], sd[3], sd[4], -1100, 700)
s_b = vec3(sm, sd[5], sd[6], sd[7], -1100, 800)
s_l = local_pos(sm, -1100, 900)


def wire_surface(e):
    for src, pin in ((s_l, 'L'), (sd[0], 'Mode'), (s_time, 'T'), (sd[1], 'Click'), (s_a, 'A'), (s_b, 'B'), (sd[8], 'Inner'), (sd[9], 'Op')):
        mel.connect_material_expressions(src, '', e, pin)


s_col = custom(sm, SURFACE + 'return col;', SURFACE_INPUTS, -500, 0)
wire_surface(s_col)
mel.connect_material_property(s_col, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
s_op = custom(sm, SURFACE + 'return saturate(alpha);', SURFACE_INPUTS, -500, 300, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
wire_surface(s_op)
mel.connect_material_property(s_op, '', unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(sm)
eal.save_asset(spath)
log('material %s' % spath)

# ---------------------------------------------------------------- 网格
manager = unreal.InterchangeManager.get_interchange_manager_scripted()
mesh_dir = DEST + '/Meshes'
for name in ('Prim_FX_Disc', 'Prim_FX_Quad'):
    src = os.path.join(SRC, name + '.glb')
    if not os.path.isfile(src):
        log('MISSING source ' + src)
        continue
    source_data = unreal.InterchangeManager.create_source_data(src)
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('destination_name', name)
    manager.import_asset(mesh_dir, source_data, params)
    nested = '%s/%s/StaticMeshes/%s' % (mesh_dir, name, name)
    flat = '%s/%s' % (mesh_dir, name)
    if eal.does_asset_exist(nested):
        if eal.does_asset_exist(flat):
            eal.delete_asset(flat)
        eal.rename_asset(nested, flat)
    mesh = unreal.load_asset(flat)
    if not isinstance(mesh, unreal.StaticMesh):
        log('MISSING ' + name)
        continue
    mat = unreal.load_asset('%s/Materials/%s' % (DEST, 'M_XWPrimFX_Surface' if name == 'Prim_FX_Disc' else 'M_XWPrimFX_ParticleAdd'))
    for i in range(mesh.get_num_sections(0)):
        mesh.set_material(i, mat)
    ns = mesh.get_editor_property('nanite_settings')
    if ns.get_editor_property('enabled'):
        ns.set_editor_property('enabled', False)
        mesh.set_editor_property('nanite_settings', ns)
    eal.save_asset(flat)
    if eal.does_directory_exist('%s/%s' % (mesh_dir, name)):
        eal.delete_directory('%s/%s' % (mesh_dir, name))
    b = mesh.get_bounding_box()
    log('BOUNDS %s %.0f x %.0f x %.0f' % (name, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z))
log('DONE')

# 2026-10-26 粒子由小八面体换成面片，旧网格删掉（靠 Git 兜底）
if eal.does_asset_exist(mesh_dir + '/Prim_FX_Spark'):
    eal.delete_asset(mesh_dir + '/Prim_FX_Spark')
    log('deleted Prim_FX_Spark')

# 不加 -NullRHI 跑时顺手把模型母材质也重编一遍：自定义 HLSL 写错了日志里会有「Failed to compile Material」
vc = unreal.load_asset(DEST + '/Materials/M_XWPrimVC')
if vc:
    mel.recompile_material(vc)
    log('recompiled M_XWPrimVC')
