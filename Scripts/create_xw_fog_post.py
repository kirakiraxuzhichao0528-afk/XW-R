"""迷雾后处理（计划 DevDocs/5-Flow/Plans/迷雾.md F-1；设计见地图渲染器卡「新设计：迷雾」）。

按深度取每个像素的世界坐标 → 减去地图原点 → 反算所在格（尖顶 odd-r，同 M_XWTerrain / AXWMapRenderer::LocalPointToTile），
坐标先按噪声扭一下，取本格与 6 个邻格的迷雾图（R 看得见 · G 见过）按到格中心的距离加权：
  见过但现在看不见：降饱和、压暗、略偏冷；
  没见过：压成云底色（只压云层底以下的像素，天空不压；云海写自定义深度，云自己的像素也不压）。
参数由 UXWMapFogComponent 按 Content/XW/Data/Fog.csv 写进来。

生成 /Game/XW/Materials/M_XWFogPost（后处理，色调映射之前）。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_fog_post.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/Materials'
NAME = 'M_XWFogPost'
NOISE = '/Game/XW/ArtStyle/T_XWTerrainNoise'
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

HLSL = r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float3 scene = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
float depth = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float customDepth = SceneTextureLookup(uv, PPI_CustomDepth, false).r;
float3 L = P / MapScale;
if (depth > 1.0e6 || L.z > CloudFloorZ) { return scene; }   // 天空、云层以上不动
if (customDepth <= depth + 1.0) { return scene; }             // 这个像素是云（云海写自定义深度，F-2b）：不压色

float R = HexRadius;
float2 q = L.xy + (Texture2DSampleLevel(NoiseTex, NoiseTexSampler, L.xy / 500.0, 0).rg - 0.5) * 2.0 * EdgeWarp;
float qf = (0.57735027 * q.x - q.y / 3.0) / R;
float rf = (0.66666667 * q.y) / R;
float sf = -qf - rf;
float rq = round(qf), rr = round(rf), rs = round(sf);
float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }

// 本格 + 6 邻格（轴坐标），按到格中心的距离加权：离中心半格以内只看本格，边缘软而窄
float2 dirs[7] = { float2(0, 0), float2(1, 0), float2(1, -1), float2(0, -1), float2(-1, 0), float2(-1, 1), float2(0, 1) };
float2 acc = float2(0, 0);
float wsum = 0.0;
for (int i = 0; i < 7; i++)
{
    float aq = rq + dirs[i].x, ar = rr + dirs[i].y;
    float2 centre = float2(R * (1.7320508 * aq + 0.8660254 * ar), R * 1.5 * ar);
    float w = smoothstep(R * 1.195, R * 0.502, length(q - centre));
    float2 v = float2(0, 0);   // 图外 = 没见过
    if (ar >= 0.0 && ar < MapH)
    {
        float c = aq + floor(ar * 0.5);
        c = c - MapW * floor(c / MapW);   // 东西环绕
        v = Texture2DSampleLevel(FogInfo, FogInfoSampler, (float2(c, ar) + 0.5) / float2(MapW, MapH), 0).rg;
    }
    acc += v * w;
    wsum += w;
}
float2 f = acc / max(wsum, 1e-4);

float lum = dot(scene, float3(0.2126, 0.7152, 0.0722));
float3 seenCol = lerp(float3(lum, lum, lum), scene, SeenSaturation) * SeenBrightness * SeenTint.rgb;
float3 col = lerp(seenCol, scene, f.x);
col = lerp(VoidColor.rgb * VoidIntensity, col, smoothstep(0.0, 0.85, f.y));
return col + 0.0 * (DepthTex.r + ColorTex.r + CustomDepthTex.r);
'''

path = '%s/%s' % (DIR, NAME)
if eal.does_asset_exist(path):
    eal.delete_asset(path)
mat = tools.create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_DOF)   # 色调映射之前、半透明（水面）已合进来

c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property('code', HLSL)
c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
names = ['P', 'FogInfo', 'NoiseTex', 'MapW', 'MapH', 'HexRadius', 'MapScale', 'SeenSaturation', 'SeenBrightness', 'SeenTint',
         'VoidColor', 'VoidIntensity', 'EdgeWarp', 'CloudFloorZ', 'DepthTex', 'ColorTex', 'CustomDepthTex']
ins = []
for n in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', n)
    ins.append(ci)
c.set_editor_property('inputs', ins)

# P = 像素世界坐标 − 地图原点（后处理里世界坐标按深度反算）
wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1300, -600)
origin = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1300, -500)
origin.set_editor_property('parameter_name', 'MapOrigin')
origin.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 0))
mask = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1100, -500)
for ch in ('r', 'g', 'b'):
    mask.set_editor_property(ch, True)
mask.set_editor_property('a', False)
mel.connect_material_expressions(origin, '', mask, '')
sub = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -900, -600)
mel.connect_material_expressions(wp, '', sub, 'A')
mel.connect_material_expressions(mask, '', sub, 'B')
mel.connect_material_expressions(sub, '', c, 'P')

y = -400
for n, v in [('MapW', 1.0), ('MapH', 1.0), ('HexRadius', 115.4701), ('MapScale', 1.0), ('SeenSaturation', 0.35), ('SeenBrightness', 0.78),
             ('VoidIntensity', 1.0), ('EdgeWarp', 46.0), ('CloudFloorZ', 100000.0)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', c, n)
    y += 70
for n, v in [('SeenTint', unreal.LinearColor(0.93, 0.97, 1.07, 1.0)), ('VoidColor', unreal.LinearColor(0.27, 0.30, 0.40, 1.0))]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', c, n)
    y += 120
fog = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
fog.set_editor_property('parameter_name', 'FogInfo')
fog.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
mel.connect_material_expressions(fog, '', c, 'FogInfo')
y += 160
noise = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -900, y)
noise.set_editor_property('texture', unreal.load_asset(NOISE))
mel.connect_material_expressions(noise, '', c, 'NoiseTex')
y += 160
for n, tid in [('DepthTex', 'PPI_SCENE_DEPTH'), ('ColorTex', 'PPI_POST_PROCESS_INPUT0'), ('CustomDepthTex', 'PPI_CUSTOM_DEPTH')]:
    t = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -900, y)
    t.set_editor_property('scene_texture_id', getattr(unreal.SceneTextureId, tid))
    mel.connect_material_expressions(t, 'Color', c, n)
    y += 120
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_FOGPOST built ' + path)
