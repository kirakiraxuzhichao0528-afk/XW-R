"""水的材质（河流计划 DevDocs/5-Flow/Plans/河流.md R-3、R-5；画风重做的卡通水，样张 Scripts/three/style_water.html，用户 2026-11-02 定）。

生成到 /Game/XW/ArtStyle/River/：
1. M_XWWaterfall —— 水帘：遮罩、受光、两面。UV0 = (横向 0 ~ 1, 往下 0 ~ 1)，UV1.x = 从崖边量起的长度（厘米）。
   两层拉长的噪声（大的慢、小的快）往下流，横向扭一扭，量化成卡通水的四档色 + 白沫色；顶上翻边一道白、底下一段白（Foam 控浓淡）；两侧边缘镂空。
   2026-11-02 起不再半透明：半透明不写深度，深渊（迷雾后处理）盖不住它
   参考：Harry Alisavakis《Unlit waterfall》、Unity 官方《Nature shaders with Shader Graph》、realtimevfx《How we made waterfall in Season》
2. M_XWFallFoam —— 崖脚、崖顶的白沫与白沫球：遮罩、不受光、两面。UV0 = 离白沫中心的偏移（厘米），UV1.x = 半径，UV1.y = 1 时整块白（白沫球）。
   两层胞状噪声相加 × 圆形渐变，一块一块的硬边白沫，越往外越碎（Season 的水花）
3. M_XWToonWater —— 卡通水（海、河共用，IsSea 分开）：遮罩（只挖没见过的格子）、受光、不读深度。
   「离岸多远」读渲染器烘的距离图：河读到河道的距离图（RiverSdf，同 M_XWTerrain），海读到海岸的距离图（CoastSdf）。
   海：四档硬边色、岸边白沫线、往外推的浪圈、稀疏的亮细纹；河：三档色、沿流向（UV0.y = 沿河米数）漂的短白纹、岸边实线 + 断续白沫。
   参考：Roystan《Toon Water Shader》、Tuts+《Creating Toon Water for the Web》、Godot Shaders「Toon Water」、CMU「Japanese water shader」
   原来的 MI_XWRiver_<族>（素材包水的河流深水版）删掉

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/create_xw_river_fx.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/ArtStyle/River'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

NOISE = r'''
struct XWRiverNoise
{
    float h21(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float vn(float2 p) { float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(h21(i), h21(i + float2(1.0, 0.0)), f.x), lerp(h21(i + float2(0.0, 1.0)), h21(i + float2(1.0, 1.0)), f.x), f.y); }
    float cellN(float2 p) { float2 i = floor(p); float2 f = frac(p); float d = 1.0;
        for (int y = -1; y <= 1; y++) { for (int x = -1; x <= 1; x++) { float2 g = float2(x, y); float2 o = float2(h21(i + g), h21(i + g + 17.0)); d = min(d, length(g + o - f)); } }
        return d; }
};
XWRiverNoise nz;
'''

WATERFALL_HLSL = NOISE + r'''
float u = Uv0.x, f = Uv0.y, len = max(Uv1.x, 0.0);
float wig = (nz.vn(float2(u * 3.0, len * 0.01 - Time * 0.7)) - 0.5) * 0.25;
float lp = pow(len, 0.8);
float s1 = nz.vn(float2((u + wig) * 8.0, lp * 0.035 - Time * 2.0));
float s2 = nz.vn(float2((u + wig) * 21.0 + 5.0, lp * 0.09 - Time * 3.4));
float band = floor((s1 * 0.6 + s2 * 0.4) * 4.0 + 0.5) / 4.0;
float t = 1.0 - band;   // 四档色：浅 → 深（颜色是渲染器填的线性值）
float3 col = band > 0.7 ? FoamCol : (t < 0.25 ? C0 : t < 0.5 ? C1 : t < 0.75 ? C2 : C3);
float top = step(f, 0.1 + 0.06 * (s2 - 0.5));
float bottom = step(0.82 + 0.1 * (s1 - 0.5), f);
col = lerp(col, FoamCol, max(top, bottom) * Foam);
float edgeU = min(u + wig * 0.3, 1.0 - u - wig * 0.3);
return float4(col, edgeU < 0.04 + 0.05 * s2 ? 0.0 : 1.0);   // 两侧镂空
'''

# 卡通水（样张 style_water.html 的 toon()，GLSL 照搬成 HLSL；坐标换成 UE 的 x、y 平面）
TOON_WATER_HLSL = r'''
struct XWToonWater
{
    float hh(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
    float vn(float2 p) { float2 i = floor(p); float2 f = frac(p); float2 u = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(hh(i), hh(i + float2(1.0, 0.0)), u.x), lerp(hh(i + float2(0.0, 1.0)), hh(i + float2(1.0, 1.0)), u.x), u.y); }
    // 胞状噪声的边（F2 − F1 小 = 两个胞的交界），胞心慢慢晃
    float cellEdge(float2 p, float t) { float2 i = floor(p); float2 f = frac(p); float d1 = 8.0, d2 = 8.0;
        for (int y = -1; y <= 1; y++) { for (int x = -1; x <= 1; x++) { float2 g = float2(x, y); float2 o = float2(hh(i + g), hh(i + g + 17.0));
            o = 0.5 + 0.4 * sin(t * 0.6 + 6.2831 * o); float d = length(g + o - f); if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) { d2 = d; } } }
        return d2 - d1; }
    float3 ramp(float t, float3 a, float3 b, float3 c, float3 d) { return t < 0.25 ? a : t < 0.5 ? b : t < 0.75 ? c : d; }
};
XWToonWater W;
float3 L = (WorldPos - MapOrigin) / max(MapScale, 1e-4);
float2 p = L.xy;
// 见过没有（同 M_XWTerrain）：没见过的格子挖掉，露出深渊
float seen = 1.0;
if (FogOn > 0.5)
{
    float R = HexRadius;
    float qf = (0.57735027 * p.x - p.y / 3.0) / R, rf = (0.66666667 * p.y) / R, sf = -qf - rf;
    float rq = round(qf), rr = round(rf), rs = round(sf);
    float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
    if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
    float c = rq + floor(rr * 0.5);
    c = c - MapW * floor(c / MapW);
    seen = (rr < 0.0 || rr > MapH - 1.0) ? 0.0 : Texture2DSampleLevel(FogInfo, FogInfoSampler, (float2(c, rr) + 0.5) / float2(MapW, MapH), 0).g;
}
float wob = W.vn(p * 0.03 + Time * 0.15) - 0.5;   // 色带交界跟着慢慢扭
float3 col;
if (IsSea > 0.5)
{
    float2 m = (p - CoastRect.xy) / max(float2(CoastRect.z, CoastSizeY), float2(1.0, 1.0));
    float d = (m.x < 0.0 || m.y < 0.0 || m.x > 1.0 || m.y > 1.0) ? 127.0 : Texture2DSampleLevel(CoastSdf, CoastSdfSampler, m, 0).r * 127.5;
    float t = d + wob * 18.0;
    col = W.ramp(t < 22.0 ? 0.1 : t < 60.0 ? 0.35 : t < 110.0 ? 0.6 : 0.9, C0, C1, C2, C3);
    // 亮细纹：浅水里密一点，慢慢漂；噪声断成一截一截，免得连成网像碎砖
    float ce = W.cellEdge(p * 0.011 + float2(Time * 0.02, Time * 0.012), Time);
    float seg = step(0.62, W.vn(p * 0.02 - Time * 0.05));
    col = lerp(col, lerp(col, FoamCol, 0.3), step(ce, 0.025 + 0.02 * smoothstep(110.0, 20.0, d)) * seg);
    // 浪圈：从岸边往外一圈圈推，越远越碎越淡
    float ring = frac((d + wob * 10.0) / 34.0 - Time * 0.18);
    float fade = smoothstep(95.0, 15.0, d) * Rings;
    float brk = W.vn(p * 0.05 + float2(Time * 0.1, 0.0));
    col = lerp(col, FoamCol, step(0.88, ring) * step(1.0 - fade, brk) * 0.9);
    // 岸边一道白沫线，宽窄起伏
    col = lerp(col, FoamCol, step(d + wob * 6.0, 7.0 + 5.0 * Foam));
    // 领土边界（同 M_XWTerrain 的「甲 · 染边」）：海里有主的格也画
    if (BorderOn > 0.5)
    {
        float R2 = HexRadius;
        float qf2 = (0.57735027 * p.x - p.y / 3.0) / R2, rf2 = (0.66666667 * p.y) / R2, sf2 = -qf2 - rf2;
        float rq2 = round(qf2), rr2 = round(rf2), rs2 = round(sf2);
        float dq2 = abs(rq2 - qf2), dr2 = abs(rr2 - rf2), ds2 = abs(rs2 - sf2);
        if (dq2 > dr2 && dq2 > ds2) { rq2 = -rr2 - rs2; } else if (dr2 > ds2) { rr2 = -rq2 - rs2; }
        float c02 = rq2 + floor(rr2 * 0.5);
        float cw2 = c02 - MapW * floor(c02 / MapW);
        float4 ti = Texture2DSampleLevel(DistrictInfo, DistrictInfoSampler, (float2(cw2, clamp(rr2, 0.0, MapH - 1.0)) + 0.5) / float2(MapW, MapH), 0);
        float bown = round(ti.g * 255.0), bbits = round(ti.b * 255.0);
        if (bown > 0.5 && bbits > 0.5)
        {
            float2 v2 = p - float2((c02 + (abs(fmod(rr2, 2.0)) > 0.5 ? 0.5 : 0.0)) * 1.7320508 * R2, rr2 * 1.5 * R2);
            float dB = 1e9;
            for (int D2 = 0; D2 < 6; D2++)
            {
                if (fmod(floor(bbits / exp2((float)D2)), 2.0) > 0.5) { float ang2 = -1.0471976 * D2; dB = min(dB, 0.8660254 * R2 - dot(v2, float2(cos(ang2), sin(ang2)))); }
            }
            float3 cc = bown < 1.5 ? CivCol0 : bown < 2.5 ? CivCol1 : bown < 3.5 ? CivCol2 : CivCol3;
            col = lerp(col, cc, 0.42 * smoothstep(50.0, 8.0, dB));
            col = lerp(col, lerp(cc, float3(1.0, 1.0, 1.0), 0.08), step(dB, 9.0));
            col = lerp(col, cc * 0.12, step(dB, 2.2));
        }
    }
}
else
{
    float2 m = (p - SdfRect.xy) / max(float2(SdfRect.z, SdfSizeY), float2(1.0, 1.0));
    float e = (m.x < 0.0 || m.y < 0.0 || m.x > 1.0 || m.y > 1.0) ? -20.0 : Texture2DSampleLevel(RiverSdf, RiverSdfSampler, m, 0).r * 127.5 - 40.0;   // < 0 在水里，越负离岸越远
    float t = saturate(-e / 16.0) + wob * 0.25;
    col = W.ramp(t < 0.25 ? 0.1 : t < 0.6 ? 0.35 : 0.6, C0, C1, C2, C3);
    // 流纹：沿流向拉长的噪声，取阈值成一截截短白纹，顺水往下漂
    float s1 = W.vn(float2(Uv0.x * 7.0 + wob, Uv0.y * 1.6 - Time * 0.9));
    float s2 = W.vn(float2(Uv0.x * 13.0 + 3.0, Uv0.y * 3.1 - Time * 1.5));
    col = lerp(col, lerp(col, FoamCol, 0.75), step(1.0 - 0.2 * Streak, s1 * 0.6 + s2 * 0.4) * smoothstep(-3.0, -8.0, e));
    // 岸边白沫：一道实线 + 往里一道断续的
    float eb = e + 2.5 * (W.vn(p * 0.08 + Time * 0.3) - 0.5);
    col = lerp(col, FoamCol, step(-2.5 - 3.0 * Foam, eb));
    col = lerp(col, FoamCol, step(abs(eb + 8.0), 0.9) * step(0.45, W.vn(p * 0.06 - Time * 0.4)) * Foam);
}
return float4(col, seen);
'''

# 卡通水的四档色 + 白沫色的默认值（血潮，sRGB → 线性；游戏里由渲染器按「水的色调」填）
PALETTE_DEFAULT = (('C0', '#d9897a'), ('C1', '#a8484a'), ('C2', '#7a2633'), ('C3', '#4a1424'), ('FoamCol', '#f6e6dc'))


def srgb(hex_):
    v = [int(hex_[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
    return unreal.LinearColor(*[(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4) for c in v], 1.0)


def palette_inputs(mat, c, x=-1100, y=-120):
    for i, (name, hex_) in enumerate(PALETTE_DEFAULT):
        v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y + i * 160)
        v.set_editor_property('parameter_name', name)
        v.set_editor_property('default_value', srgb(hex_))
        mel.connect_material_expressions(mask(mat, v, True, y + i * 160), '', c, name)


def scalar(mat, c, name, value, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', value)
    mel.connect_material_expressions(p, '', c, name)


def texparam(mat, c, name, y):
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
    t.set_editor_property('parameter_name', name)
    t.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/DefaultTexture'))
    mel.connect_material_expressions(t, '', c, name)

FOAM_HLSL = NOISE + r'''
float2 q = Uv0;
float r = length(q) / max(Uv1.x, 1.0);
float n = nz.cellN(q * 0.09 + float2(0.0, Time * 0.6)) * 0.6 + nz.cellN(q * 0.23 - Time * 1.1) * 0.4;
float m = (Uv1.y > 0.5 || n + r * r * 0.9 < 0.78) ? 1.0 : 0.0;
float3 col = float3(0.95, 0.97, 0.99) * (0.92 + 0.08 * n);
return float4(pow(col, 2.2), m);
'''


def rebuild(name):
    path = '%s/%s' % (DIR, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew()), path


def custom_node(mat, code, names):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    c.set_editor_property('code', code)
    c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    c.set_editor_property('inputs', inputs)
    return c


def mask(mat, src, rgb, y):
    m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, y)
    for ch, on in zip('rgba', (rgb, rgb, rgb, not rgb)):
        m.set_editor_property(ch, on)
    mel.connect_material_expressions(src, '', m, '')
    return m


def uv(mat, index, y):
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, y)
    t.set_editor_property('coordinate_index', index)
    return t


def time(mat, y):
    return mel.create_material_expression(mat, unreal.MaterialExpressionTime, -900, y)


# 深渊（画风重做，2026-11-02）：没见过的格子上的水帘、白沫不画。迷雾图同 M_XWTerrain / M_XWFogPost：一格一像素，G = 见过；
# 半透明的水帘不写深度，迷雾后处理按深度判格判不到它，只能材质自己挖掉
SEEN_HLSL = r'''
if (FogOn < 0.5) { return 1.0; }
float R = HexRadius;
float2 q = LocalPos.xy;
float qf = (0.57735027 * q.x - q.y / 3.0) / R;
float rf = (0.66666667 * q.y) / R;
float sf = -qf - rf;
float rq = round(qf), rr = round(rf), rs = round(sf);
float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
if (rr < 0.0 || rr > MapH - 1.0) { return 0.0; }
float c = rq + floor(rr * 0.5);
c = c - MapW * floor(c / MapW);
return Texture2DSampleLevel(FogInfo, FogInfoSampler, (float2(c, rr) + 0.5) / float2(MapW, MapH), 0).g;
'''


def seen_mul(mat, src):
    """src × 见过（渲染器在建图、刷新迷雾时填 FogInfo、FogOn、HexRadius、MapW、MapH）"""
    s = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 400)
    s.set_editor_property('code', SEEN_HLSL)
    s.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs = []
    for n in ['LocalPos', 'HexRadius', 'MapW', 'MapH', 'FogInfo', 'FogOn']:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    s.set_editor_property('inputs', inputs)
    mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, 400), '', s, 'LocalPos')
    for i, (n, v) in enumerate((('HexRadius', 115.4701), ('MapW', 1.0), ('MapH', 1.0), ('FogOn', 0.0))):
        p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 470 + i * 70)
        p.set_editor_property('parameter_name', n)
        p.set_editor_property('default_value', v)
        mel.connect_material_expressions(p, '', s, n)
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, 760)
    t.set_editor_property('parameter_name', 'FogInfo')
    t.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/DefaultTexture'))
    mel.connect_material_expressions(t, '', s, 'FogInfo')
    m = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 150, 200)
    mel.connect_material_expressions(src, '', m, 'A')
    mel.connect_material_expressions(s, '', m, 'B')
    return m


# --- 1. 水帘 ---
mat, path = rebuild('M_XWWaterfall')
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('two_sided', True)
c = custom_node(mat, WATERFALL_HLSL, ['Uv0', 'Uv1', 'Time', 'Foam', 'C0', 'C1', 'C2', 'C3', 'FoamCol'])
mel.connect_material_expressions(uv(mat, 0, -400), '', c, 'Uv0')
mel.connect_material_expressions(uv(mat, 1, -330), '', c, 'Uv1')
mel.connect_material_expressions(time(mat, -260), '', c, 'Time')
scalar(mat, c, 'Foam', 0.3, -190)
palette_inputs(mat, c, -1100, -120)
mel.connect_material_property(mask(mat, c, True, 0), '', unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(seen_mul(mat, mask(mat, c, False, 120)), '', unreal.MaterialProperty.MP_OPACITY_MASK)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 260)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_RIVER built %s' % path)

# --- 2. 白沫 ---
mat, path = rebuild('M_XWFallFoam')
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('two_sided', True)
c = custom_node(mat, FOAM_HLSL, ['Uv0', 'Uv1', 'Time'])
mel.connect_material_expressions(uv(mat, 0, -400), '', c, 'Uv0')
mel.connect_material_expressions(uv(mat, 1, -330), '', c, 'Uv1')
mel.connect_material_expressions(time(mat, -260), '', c, 'Time')
mel.connect_material_property(mask(mat, c, True, 0), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(seen_mul(mat, mask(mat, c, False, 120)), '', unreal.MaterialProperty.MP_OPACITY_MASK)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_RIVER built %s' % path)

# --- 3. 卡通水（海、河共用）---
mat, path = rebuild('M_XWToonWater')
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('used_with_instanced_static_meshes', True)   # 海面是实例化的六角薄片；不勾这个，实例上会换成引擎的灰色默认材质
c = custom_node(mat, TOON_WATER_HLSL, ['WorldPos', 'Uv0', 'Time', 'MapOrigin', 'MapScale', 'IsSea', 'RiverSdf', 'SdfRect', 'SdfSizeY', 'CoastSdf', 'CoastRect', 'CoastSizeY',
                                        'C0', 'C1', 'C2', 'C3', 'FoamCol', 'Foam', 'Rings', 'Streak', 'HexRadius', 'MapW', 'MapH', 'FogInfo', 'FogOn',
                                        'DistrictInfo', 'BorderOn', 'CivCol0', 'CivCol1', 'CivCol2', 'CivCol3'])
mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, -600), '', c, 'WorldPos')
mel.connect_material_expressions(uv(mat, 0, -530), '', c, 'Uv0')
mel.connect_material_expressions(time(mat, -460), '', c, 'Time')
for i, name in enumerate(('MapOrigin', 'SdfRect', 'CoastRect')):   # 向量参数进自定义节点只取 RGB；矩形的高另走标量
    v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1300, -900 + i * 120)
    v.set_editor_property('parameter_name', name)
    v.set_editor_property('default_value', unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    mel.connect_material_expressions(mask(mat, v, True, -900 + i * 120), '', c, name)
for i, (name, value) in enumerate((('MapScale', 1.0), ('IsSea', 0.0), ('SdfSizeY', 1.0), ('CoastSizeY', 1.0), ('Foam', 0.6), ('Rings', 0.6), ('Streak', 0.6),
                                   ('HexRadius', 115.4701), ('MapW', 1.0), ('MapH', 1.0), ('FogOn', 0.0), ('BorderOn', 0.0))):
    scalar(mat, c, name, value, 700 + i * 70)
for i, name in enumerate(('RiverSdf', 'CoastSdf', 'FogInfo', 'DistrictInfo')):
    texparam(mat, c, name, 1500 + i * 160)
for i in range(4):   # 领土边界的文明配色（渲染器填）
    v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1300, 2200 + i * 120)
    v.set_editor_property('parameter_name', 'CivCol%d' % i)
    v.set_editor_property('default_value', unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    mel.connect_material_expressions(mask(mat, v, True, 2200 + i * 120), '', c, 'CivCol%d' % i)
palette_inputs(mat, c, -1100, -120)
mel.connect_material_property(mask(mat, c, True, 0), '', unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(mask(mat, c, False, 120), '', unreal.MaterialProperty.MP_OPACITY_MASK)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 260)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 330)
spec.set_editor_property('r', 0.0)
mel.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_RIVER built %s' % path)

# 素材包水的河流深水版不再用（画风重做 2026-11-02）
for style in ('Lightweight', 'Classic', 'Fantasy', 'Pirate', 'Retro'):
    old = '%s/MI_XWRiver_%s' % (DIR, style)
    if eal.does_asset_exist(old):
        eal.delete_asset(old)
        unreal.log_warning('XW_RIVER deleted %s' % old)
