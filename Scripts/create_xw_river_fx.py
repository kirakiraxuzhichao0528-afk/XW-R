"""河流的材质（计划 DevDocs/5-Flow/Plans/河流.md R-3、R-5；样张 Scripts/three/river.html，用户 2026-11-01 定）。

生成到 /Game/XW/ArtStyle/River/：
1. M_XWWaterfall —— 水帘：半透明、不受光、两面。UV0 = (横向 0 ~ 1, 往下 0 ~ 1)，UV1.x = 从崖边量起的长度（厘米）。
   两层拉长的噪声（大的慢、小的快）往下流，横向扭一扭，量化成 4 档硬边色阶；顶上翻边一道白、底下一段白（Foam 控浓淡）；两侧边缘淡出。
   参考：Harry Alisavakis《Unlit waterfall》、Unity 官方《Nature shaders with Shader Graph》、realtimevfx《How we made waterfall in Season》
2. M_XWFallFoam —— 崖脚、崖顶的白沫与白沫球：遮罩、不受光、两面。UV0 = 离白沫中心的偏移（厘米），UV1.x = 半径，UV1.y = 1 时整块白（白沫球）。
   两层胞状噪声相加 × 圆形渐变，一块一块的硬边白沫，越往外越碎（Season 的水花）
3. MI_XWRiver_<族> —— 水体预设 5 族各一个河流深水版：父材质是海面的 MI_Water_<族>，只改三项，让 1 厘米深的河也按深水上色、只在岸边起白沫：
   Distance to Edge 6、Distance to Edge Variance 2、Shallow Damping Depth 1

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
float3 dark = lerp(Deep, Shallow, 0.35);
float3 col = lerp(dark, float3(0.86, 0.93, 0.97), smoothstep(0.35, 1.0, band));
float top = step(f, 0.1 + 0.06 * (s2 - 0.5));
float bottom = step(0.82 + 0.1 * (s1 - 0.5), f);
col = lerp(col, float3(0.95, 0.97, 0.99), max(top, bottom) * Foam);
float a = (0.9 + 0.1 * band) * smoothstep(0.0, 0.1, u + wig * 0.3) * smoothstep(1.0, 0.9, u + wig * 0.3);
return float4(pow(col, 2.2), a);   // 颜色按显示值写（同样张），转成线性
'''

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


# --- 1. 水帘 ---
mat, path = rebuild('M_XWWaterfall')
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('two_sided', True)
c = custom_node(mat, WATERFALL_HLSL, ['Uv0', 'Uv1', 'Time', 'Foam', 'Deep', 'Shallow'])
mel.connect_material_expressions(uv(mat, 0, -400), '', c, 'Uv0')
mel.connect_material_expressions(uv(mat, 1, -330), '', c, 'Uv1')
mel.connect_material_expressions(time(mat, -260), '', c, 'Time')
p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, -190)
p.set_editor_property('parameter_name', 'Foam')
p.set_editor_property('default_value', 0.3)
mel.connect_material_expressions(p, '', c, 'Foam')
for i, (name, colr) in enumerate((('Deep', (0.11, 0.31, 0.44)), ('Shallow', (0.24, 0.52, 0.62)))):
    v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1100, -120 + i * 160)
    v.set_editor_property('parameter_name', name)
    v.set_editor_property('default_value', unreal.LinearColor(colr[0], colr[1], colr[2], 1.0))
    rgb = mask(mat, v, True, -120 + i * 160)
    mel.connect_material_expressions(rgb, '', c, name)
mel.connect_material_property(mask(mat, c, True, 0), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(mask(mat, c, False, 120), '', unreal.MaterialProperty.MP_OPACITY)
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
mel.connect_material_property(mask(mat, c, False, 120), '', unreal.MaterialProperty.MP_OPACITY_MASK)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_RIVER built %s' % path)

# --- 3. 河流深水版 ---
for style in ('Lightweight', 'Classic', 'Fantasy', 'Pirate', 'Retro'):
    parent = unreal.load_asset('/Game/SoStylized/Environment/Water/Materials/Presets/%s/MI_Water_%s' % (style, style))
    if not parent:
        unreal.log_warning('XW_RIVER missing parent for %s' % style)
        continue
    name = 'MI_XWRiver_%s' % style
    path = '%s/%s' % (DIR, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for pname, value in (('Distance to Edge', 6.0), ('Distance to Edge Variance', 2.0), ('Shallow Damping Depth', 1.0)):
        mel.set_material_instance_scalar_parameter_value(mi, pname, value)
    mel.update_material_instance(mi)
    eal.save_asset(path)
    unreal.log_warning('XW_RIVER built %s' % path)
