"""游戏地图的像素地块（计划 DevDocs/5-Flow/Plans/像素化3D落地.md L-1a / L-1c）。

1. 把 ArtGen/pixel/terrain_atlas.png（Scripts/art_style_textures.py 生成）导入成
   /Game/XW/ArtStyle/T_XWPixelTerrainAtlas：最近邻、不生成 mip、不压缩、sRGB。
2. 生成 /Game/XW/ArtStyle/M_XWPixelTerrain：
   顶面——按局部坐标的像素格（PixelCm）取样，坐标加两层像素级噪声扰动后反算所在格（尖顶 odd-r，
   与 AXWMapRenderer::LocalPointToTile 同一套公式），查「格子信息图」TileInfo（一格一像素：
   R 地形 · G 地貌（低 4 位）与起伏（高 4 位）· B 河流边 · A 临水边，位序 = EHexDirection）拿地形编号，到图集里取那一格；
   没扰动的那一格里，离有河的边近就画河水、离临水的边近就画沙滩；离任意一条边很近就压暗一点当格线。
   侧面（法线不朝上）贴崖壁。
   图集一行 11 格：ETerrainType 0 ~ 7 · 8 崖壁 · 9 沙滩 · 10 河水。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_pixel_terrain.py" -unattended -nopause
"""
import os
import unreal

DIR = '/Game/XW/ArtStyle'
ATLAS_NAME = 'T_XWPixelTerrainAtlas'
MAT_NAME = 'M_XWPixelTerrain'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ATLAS_PNG = os.path.join(ROOT, 'ArtGen', 'pixel', 'terrain_atlas.png')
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
    // 山头（L-4c）：山脉格起伏抬高超过 RockCm 的地方混崖壁色（G 高 4 位 = 起伏，2 = 山脉）
    float elev = floor(round(own.g * 255.0) / 16.0);
    if (elev > 1.5 && Uv.x > RockCm + wob) { idx = 8.0; }
    if (dbeach < BeachCm + wob) { idx = 9.0; }
    if (driver < RiverCm + wob * 0.5) { idx = 10.0; }

    float2 tuv = frac((cell + 0.5) / 64.0);
    tuv.y = 1.0 - tuv.y;
    col = Texture2DSampleLevel(Atlas, AtlasSampler, float2((idx + tuv.x) / cells, tuv.y), 0).rgb;
    if (dmin < pc * 0.75) { col *= 1.0 - GridAlpha; }
}
else
{
    float2 pp = abs(n.x) > abs(n.y) ? float2(cell.y, floor(L.z / pc)) : float2(cell.x, floor(L.z / pc));
    float2 tuv = frac((float2(pp.x, -pp.y) + 0.5) / 64.0);
    col = Texture2DSampleLevel(Atlas, AtlasSampler, float2((8.0 + tuv.x) / cells, tuv.y), 0).rgb;

    // 檐边（L-1f）：崖顶往下 LipCm（加一点像素抖动）画成崖上那一格的地表色，再压暗一点，短崖读成台阶
    float lip = LipCm + (h1 - 0.5) * pc * 1.5;
    if (Uv.y < lip)
    {
        float2 q = L.xy - n.xy * 6.0;            // 崖壁朝外，崖上那一格在背后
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
        float2 luv = frac((float2(cell.x + cell.y, floor(L.z / pc)) + 0.5) / 64.0);
        col = Texture2DSampleLevel(Atlas, AtlasSampler, float2((idx + luv.x) / cells, luv.y), 0).rgb * 0.82;
    }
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
names = ['LocalPos', 'Normal', 'Uv', 'LipCm', 'RockCm', 'PixelCm', 'HexRadius', 'MapW', 'MapH', 'NoiseCm', 'BeachCm', 'RiverCm', 'GridAlpha', 'TileInfo', 'Atlas']
for name in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    inputs.append(ci)
c.set_editor_property('inputs', inputs)

lp = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, -500)
mel.connect_material_expressions(lp, '', c, 'LocalPos')
vn = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, -430)
mel.connect_material_expressions(vn, '', c, 'Normal')
tc = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, -600)
mel.connect_material_expressions(tc, '', c, 'Uv')
lipp = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, -680)
lipp.set_editor_property('parameter_name', 'LipCm')
lipp.set_editor_property('default_value', 10.0)
mel.connect_material_expressions(lipp, '', c, 'LipCm')
rockp = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, -760)
rockp.set_editor_property('parameter_name', 'RockCm')
rockp.set_editor_property('default_value', 32.0)
mel.connect_material_expressions(rockp, '', c, 'RockCm')
y = -360
for name, value in [('PixelCm', 4.0), ('HexRadius', 115.4701), ('MapW', 1.0), ('MapH', 1.0),
                    ('NoiseCm', 28.0), ('BeachCm', 26.0), ('RiverCm', 20.0), ('GridAlpha', 0.18)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', value)
    mel.connect_material_expressions(p, '', c, name)
    y += 70
for name, tex in [('TileInfo', unreal.load_asset(DEFAULT_TEX)), ('Atlas', atlas)]:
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
