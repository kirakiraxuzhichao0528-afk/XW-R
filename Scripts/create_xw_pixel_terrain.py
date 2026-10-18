"""游戏地图的像素地块（计划 DevDocs/5-Flow/Plans/像素化3D落地.md L-1a / L-1c）。

1. 把 ArtGen/pixel/terrain_atlas.png（Scripts/art_style_textures.py 生成）导入成
   /Game/XW/ArtStyle/T_XWPixelTerrainAtlas：最近邻、不生成 mip、不压缩、sRGB。
2. 生成 /Game/XW/ArtStyle/M_XWPixelTerrain：
   顶面——按局部坐标的像素格（PixelCm）取样，坐标加两层像素级噪声扰动后反算所在格（尖顶 odd-r，
   与 AXWMapRenderer::LocalPointToTile 同一套公式），查「格子信息图」TileInfo（一格一像素：
   R 地形 · G 地貌 · B 河流边 · A 临水边，位序 = EHexDirection）拿地形编号，到图集里取那一格；
   没扰动的那一格里，离有河的边近就画河水、离临水的边近就画沙滩；离任意一条边很近就压暗一点当格线。
   侧面（法线不朝上）用崖上那一格的地表贴图整面包裹、乘 WallShade 压暗；崖壁两边格子的河带挨到的地方画河水（不压暗），水带才连得上。
   远景（一个屏幕像素盖住 FarStart ~ FarEnd 厘米）渐变到每种地形的平均色 T_XWPixelTerrainAvg，免得贴图细节在远处变成噪点。
   图集一行 11 格：ETerrainType 0 ~ 7 · 8 崖壁（现在没用）· 9 沙滩 · 10 河水。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_pixel_terrain.py" -unattended -nopause
"""
import os
import unreal

DIR = '/Game/XW/ArtStyle'
ATLAS_NAME = 'T_XWPixelTerrainAtlas'
MAT_NAME = 'M_XWPixelTerrain'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ATLAS_PNG = os.path.join(ROOT, 'ArtGen', 'pixel', 'terrain_atlas.png')
AVG_NAME = 'T_XWPixelTerrainAvg'
AVG_PNG = os.path.join(ROOT, 'ArtGen', 'pixel', 'terrain_avg.png')
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

# ---------- 图集 ----------
task = unreal.AssetImportTask()
task.set_editor_property('filename', ATLAS_PNG)
task.set_editor_property('destination_path', DIR)
task.set_editor_property('destination_name', ATLAS_NAME)
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
tools.import_asset_tasks([task])
atlas = unreal.load_asset('%s/%s' % (DIR, ATLAS_NAME))
assert atlas, 'atlas import failed: ' + ATLAS_PNG
atlas.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
atlas.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
atlas.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
atlas.set_editor_property('srgb', True)
atlas.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
unreal.EditorAssetLibrary.save_asset('%s/%s' % (DIR, ATLAS_NAME))

# 平均色：一行 11 像素，每种地形一个（远景渐变用，art_style_textures.py 生成）
task = unreal.AssetImportTask()
task.set_editor_property('filename', AVG_PNG)
task.set_editor_property('destination_path', DIR)
task.set_editor_property('destination_name', AVG_NAME)
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
tools.import_asset_tasks([task])
avg = unreal.load_asset('%s/%s' % (DIR, AVG_NAME))
assert avg, 'avg import failed: ' + AVG_PNG
avg.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
avg.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
avg.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
avg.set_editor_property('srgb', True)
avg.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
unreal.EditorAssetLibrary.save_asset('%s/%s' % (DIR, AVG_NAME))

# ---------- 材质 ----------
HLSL = r'''
float pc = max(PixelCm, 0.5);
float R = HexRadius;
float apo = 0.8660254 * R;
float colStep = 1.7320508 * R;
float3 L = LocalPos;
float3 n = normalize(Normal);
float2 cell = floor(L.xy / pc);
float2 p = (cell + 0.5) * pc;

float h1 = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);
float h2 = frac(sin(dot(cell, float2(39.3468, 11.1351))) * 24634.6345);
float2 c6 = floor(cell / 6.0);
float g1 = frac(sin(dot(c6, float2(27.619, 57.583))) * 13758.937);
float g2 = frac(sin(dot(c6, float2(63.726, 10.873))) * 31415.926);

const float cells = 11.0;
float3 col;
// 远景渐变到平均色（L-4f，2026-10-19 用户：中远视距太噪）：一个屏幕像素盖住多少厘米地面，
// FarStart 起过渡、FarEnd 全是这种地形的平均色（像素后期一格 3 屏幕像素：约 6 → 16 厘米）
float fp = max(length(ddx(L)), length(ddy(L)));
float farT = saturate((fp - FarStart) / max(FarEnd - FarStart, 0.01));
if (n.z > 0.5)
{
    // 扰动后的坐标 → 所在格 → 地形
    float2 q = p + (float2(g1, g2) - 0.5) * NoiseCm + (float2(h1, h2) - 0.5) * NoiseCm * 0.35;
    float qf = (0.57735027 * q.x - q.y / 3.0) / R;
    float rf = (0.66666667 * q.y) / R;
    float sf = -qf - rf;
    float rq = round(qf), rr = round(rf), rs = round(sf);
    float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
    if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
    float row = clamp(rr, 0.0, MapH - 1.0);
    float c = rq + floor(rr * 0.5);
    c = c - MapW * floor(c / MapW);
    float4 info = Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(c, row) + 0.5) / float2(MapW, MapH), 0);
    float idx = round(info.r * 255.0);

    // 没扰动的那一格：河水、沙滩、格线
    qf = (0.57735027 * p.x - p.y / 3.0) / R;
    rf = (0.66666667 * p.y) / R;
    sf = -qf - rf;
    rq = round(qf); rr = round(rf); rs = round(sf);
    dq = abs(rq - qf); dr = abs(rr - rf); ds = abs(rs - sf);
    if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
    float c0 = rq + floor(rr * 0.5);
    float2 centre = float2((c0 + (abs(fmod(rr, 2.0)) > 0.5 ? 0.5 : 0.0)) * colStep, rr * 1.5 * R);
    float row0 = clamp(rr, 0.0, MapH - 1.0);
    float cw = c0 - MapW * floor(c0 / MapW);
    float4 own = Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(cw, row0) + 0.5) / float2(MapW, MapH), 0);
    float riverBits = round(own.b * 255.0);
    float waterBits = round(own.a * 255.0);
    float2 v = p - centre;
    float dmin = 1e9, driver = 1e9, dbeach = 1e9;
    for (int D = 0; D < 6; D++)
    {
        float ang = -1.0471976 * D;                 // 与 EHexDirection 同序：东、东北、西北、西、西南、东南（北 = −Y）
        float d = apo - dot(v, float2(cos(ang), sin(ang)));
        dmin = min(dmin, d);
        float bit = exp2((float)D);
        if (fmod(floor(riverBits / bit), 2.0) > 0.5) { driver = min(driver, d); }
        if (fmod(floor(waterBits / bit), 2.0) > 0.5) { dbeach = min(dbeach, d); }
    }
    float wob = (h1 - 0.5) * pc * 1.5 + (g1 - 0.5) * pc * 3.0;
    if (dbeach < BeachCm + wob) { idx = 9.0; }
    if (driver < RiverCm + wob * 0.5) { idx = 10.0; }

    float2 tuv = frac((cell + 0.5) / 64.0);
    tuv.y = 1.0 - tuv.y;
    col = Texture2DSampleLevel(Atlas, AtlasSampler, float2((idx + tuv.x) / cells, tuv.y), 0).rgb;
    col = lerp(col, Texture2DSampleLevel(AvgTex, AvgTexSampler, float2((idx + 0.5) / cells, 0.5), 0).rgb, farT);
    if (dmin < pc * 0.75) { col *= 1.0 - GridAlpha; }
}
else
{
    // 崖壁（用户 2026-10-18 定）：用崖上那一格自己的地表贴图整面包裹，不另用岩层贴图（会成斑马纹）；稍压暗分出侧面
    // 河（L-4f）：崖壁两边的格子（后面高的、前面低的）各算一下这一点到它们河边的距离，落在河带宽度以内就画水——
    // 与顶面画河带同一套，整条是河的边、拐角挨到的那一截、河流到崖脚的那一截都接得上
    float idx = 0.0;
    float driver = 1e9;
    for (int S = 0; S < 2; S++)
    {
        float2 q = L.xy + n.xy * (S == 0 ? -6.0 : 6.0);   // 0：崖上那一格（背后）· 1：崖下那一格（前面）
        float qf = (0.57735027 * q.x - q.y / 3.0) / R;
        float rf = (0.66666667 * q.y) / R;
        float sf = -qf - rf;
        float rq = round(qf), rr = round(rf), rs = round(sf);
        float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
        if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
        float row = clamp(rr, 0.0, MapH - 1.0);
        float c0 = rq + floor(rr * 0.5);
        float c = c0 - MapW * floor(c0 / MapW);
        float4 info = Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(c, row) + 0.5) / float2(MapW, MapH), 0);
        if (S == 0) { idx = round(info.r * 255.0); }
        float2 centre = float2((c0 + (abs(fmod(rr, 2.0)) > 0.5 ? 0.5 : 0.0)) * colStep, rr * 1.5 * R);
        float2 v = L.xy - centre;
        float bits = round(info.b * 255.0);
        for (int D = 0; D < 6; D++)
        {
            if (fmod(floor(bits / exp2((float)D)), 2.0) < 0.5) { continue; }
            float ang = -1.0471976 * D;
            driver = min(driver, apo - dot(v, float2(cos(ang), sin(ang))));
        }
    }
    float shade = WallShade;
    float wob = (h1 - 0.5) * pc * 1.5 + (g1 - 0.5) * pc * 3.0;
    if (driver < RiverCm + wob * 0.5) { idx = 10.0; shade = 1.0; }
    float2 pp = abs(n.x) > abs(n.y) ? float2(cell.y, floor(L.z / pc)) : float2(cell.x, floor(L.z / pc));
    float2 tuv = frac((float2(pp.x, -pp.y) + 0.5) / 64.0);
    col = Texture2DSampleLevel(Atlas, AtlasSampler, float2((idx + tuv.x) / cells, tuv.y), 0).rgb;
    col = lerp(col, Texture2DSampleLevel(AvgTex, AvgTexSampler, float2((idx + 0.5) / cells, 0.5), 0).rgb, farT) * shade;
}
return col;
'''

path = '%s/%s' % (DIR, MAT_NAME)
if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.EditorAssetLibrary.delete_asset(path)
mat = tools.create_asset(MAT_NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property('code', HLSL)
c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
inputs = []
names = ['LocalPos', 'Normal', 'WallShade', 'PixelCm', 'HexRadius', 'MapW', 'MapH', 'NoiseCm', 'BeachCm', 'RiverCm', 'GridAlpha', 'FarStart', 'FarEnd', 'TileInfo', 'Atlas', 'AvgTex']
for name in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    inputs.append(ci)
c.set_editor_property('inputs', inputs)

lp = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, -500)
mel.connect_material_expressions(lp, '', c, 'LocalPos')
vn = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, -430)
mel.connect_material_expressions(vn, '', c, 'Normal')
wsp = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, -680)
wsp.set_editor_property('parameter_name', 'WallShade')
wsp.set_editor_property('default_value', 0.85)
mel.connect_material_expressions(wsp, '', c, 'WallShade')
y = -360
for name, value in [('PixelCm', 4.0), ('HexRadius', 115.4701), ('MapW', 1.0), ('MapH', 1.0),
                    ('NoiseCm', 28.0), ('BeachCm', 26.0), ('RiverCm', 20.0), ('GridAlpha', 0.18),
                    ('FarStart', 2.0), ('FarEnd', 5.3)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', value)
    mel.connect_material_expressions(p, '', c, name)
    y += 70
for name, tex in [('TileInfo', unreal.load_asset(DEFAULT_TEX)), ('Atlas', atlas), ('AvgTex', avg)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('texture', tex)
    mel.connect_material_expressions(p, '', c, name)
    y += 160
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 200)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(path)
unreal.log_warning('XW_PIXEL_TERRAIN built %s and %s/%s' % (path, DIR, ATLAS_NAME))
