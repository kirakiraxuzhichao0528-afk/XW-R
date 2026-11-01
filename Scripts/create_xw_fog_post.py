"""迷雾后处理（计划 DevDocs/5-Flow/Plans/迷雾.md F-1、F-4；设计见地图渲染器卡「新设计：迷雾」，样张 Scripts/three/fog_thin.html）。

按深度取每个像素的世界坐标 → 减去地图原点 → 反算所在格（尖顶 odd-r，同 M_XWTerrain / AXWMapRenderer::LocalPointToTile），
坐标先按噪声扭一下，取本格与 6 个邻格的迷雾图（R 看得见 · G 见过）按到格中心的距离加权：
  见过但现在看不见：降饱和、压暗、略偏冷；
  没见过：压成蓝灰云底 —— 平涂 + 很淡、慢慢流动的云纹（BaseTex），不带明暗，看不出底下的地形（F-4，用户 2026-10-29 定「丁」）；
  云影：看得见的地面上，朝太阳那边按下层云片的高度偏一段，那里有下层薄云就压暗；
  薄云（F-4）：两层云片（全图最高地块 + LayerZ0 / LayerZ1 的水平面）不画网格，在这里按视线和云片的交点算薄云的透明度，
    真半透明地叠在云底上（先下层后上层）。用户看过抖动透空在云流动时留下的网点后定的；
    没见过的像素不管深度都叠（高的模型和周围叠同一片云、同一个底色，看不出轮廓），看得见的按深度判断前后（理性之树、高的模型挡在云片前就不叠）；
    天空像素视线朝下时也算云底 + 薄云：地图像浮在云里。
  理性之树写自定义深度：不压色，照样按前后叠薄云。
参数由 UXWMapFogComponent 按 Content/XW/Data/Fog.csv 写进来。云贴图 T_XWFogCloud 由 create_xw_fog_cloud.py 导入，先跑它。

生成 /Game/XW/Materials/M_XWFogPost（后处理，色调映射之前）。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/create_xw_fog_post.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/Materials'
NAME = 'M_XWFogPost'
NOISE = '/Game/XW/ArtStyle/T_XWTerrainNoise'
CLOUD_TEX = '/Game/XW/Materials/T_XWFogCloud'
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

HLSL = r'''
struct FXWThinCloud
{
    // 一层薄云在 p（地图局部坐标）处的 (透明度, 明暗)；同 Scripts/three/fog_thin.html 的 thinCloud
    float2 Eval(Texture2D C, SamplerState CS, Texture2D M, SamplerState MS, float2 p, float t,
                float2 mmin, float mstep, float2 msize, float tileA, float tileB, float angle, float seed,
                float flow, float cover, float opacity, float emin, float emax, float warp)
    {
        // 遮罩取样位置按扭动通道推一下（文章：扰动遮罩 UV），边缘跟着云的形状走；看得见的地方（e = 0）不再往下算
        float w = Texture2DSample(C, CS, p / tileA + 0.5 + seed).b - 0.5;
        float m = Texture2DSampleLevel(M, MS, ((p + w * 2.0 * warp * float2(0.8, -0.6) - mmin) / mstep + 0.5) / msize, 0).r;
        float e = smoothstep(emin, emax, m);
        if (e <= 0.0) { return float2(0.0, 0.5); }
        float2 dir = float2(cos(angle), sin(angle));
        float4 a = Texture2DSample(C, CS, (p - t * flow * dir) / tileA + seed);
        float4 b = Texture2DSample(C, CS, (p + t * flow * 1.4 * dir.yx) / tileB + seed * 1.7 + 0.37);
        float thick = a.g * 0.6 + b.g * 0.4;
        float lum = a.r * 0.6 + b.r * 0.4;
        float d = thick - (1.0 - e) * 0.45;   // 越靠近交界越稀
        float cov = smoothstep(1.0 - cover - 0.16, 1.0 - cover + 0.16, d);
        return float2(cov * opacity * min(e * 2.5, 1.0), lum);
    }
    // 白里带淡蓝：亮处近白，暗处、薄处往蓝灰云底靠
    float3 Colour(float2 c, float a, float3 lit, float3 shade)
    {
        float3 col = lerp(shade, lit, smoothstep(0.15, 0.85, c.y));
        return lerp(shade * 1.05, col, smoothstep(0.0, 0.7, a));
    }
};
FXWThinCloud F;
float2 mmin = float2(MaskMinX, MaskMinY);
float2 msize = float2(MaskW, MaskH);

float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float3 scene = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
float depth = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float customDepth = SceneTextureLookup(uv, PPI_CustomDepth, false).r;
float3 L = P / MapScale;
float3 Cam = (CamPos - Origin) / MapScale;
bool bSky = depth > 1.0e5;   // 天空：自做天空球在 2 千米外（画风重做），地图最远不到 1 千米
bool bTree = !bSky && customDepth <= depth + 1.0;   // 理性之树（写自定义深度）：不压色
float3 ray = L - Cam;
float dist = length(ray);
float3 dir = ray / max(dist, 1e-3);
// 视线和两层云片的交点（t ≤ 0 = 碰不到）
float t0 = abs(dir.z) > 1e-4 ? (LayerZ0 - Cam.z) / dir.z : -1.0;
float t1 = abs(dir.z) > 1e-4 ? (LayerZ1 - Cam.z) / dir.z : -1.0;
float2 h0 = Cam.xy + dir.xy * max(t0, 0.0);
float2 h1 = Cam.xy + dir.xy * max(t1, 0.0);

float3 col = scene;
float seen = 1.0;
if (!bSky && !bTree)
{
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
    seen = f.y;

    float lum = dot(scene, float3(0.2126, 0.7152, 0.0722));
    float3 seenCol = lerp(float3(lum, lum, lum), scene, SeenSaturation) * SeenBrightness * SeenTint.rgb;
    col = lerp(seenCol, scene, f.x);

    // 云影：朝太阳那边（按下层云片的高度偏）有云就压暗
    if (ShadowStrength > 0.0 && f.y > 0.0)
    {
        float2 sp = L.xy + SunXY.xy * max(LayerZ0 - L.z, 0.0);
        float sh = F.Eval(CloudTex, CloudTexSampler, CloudMask, CloudMaskSampler, sp, T, mmin, MaskStep, msize,
                          TileA0, TileB0, Angle0, Seed0, Flow, Cover, Opacity, EdgeMin, EdgeMax, CloudWarp).x * Alpha0;
        col *= 1.0 - ShadowStrength * sh * f.y;
    }
}
// 深渊（画风重做，用户 2026-11-01 定，样张 Scripts/three/style_abyss.html）：没见过的格子地表挖空（M_XWTerrain 的遮罩），
// 见过的格子边上有落下去的崖壁（写自定义深度，这里不压色）；剩下没见过的一切 —— 天空朝下、水面、站在没见过格子上的模型 ——
// 压成暗紫色的深渊：慢慢流的云纹越往深处越暗，飘着紫色光点，黑暗里一对对红眼在眨。纹样取在深渊底那个水平面的交点
bool bAbyssPx = Abyss > 0.5 && !bTree && (!bSky || dir.z < 0.0);
if (bAbyssPx)
{
    float ta = abs(dir.z) > 1e-4 ? (AbyssZ - Cam.z) / dir.z : -1.0;
    float2 ap = ta > 0.0 ? Cam.xy + dir.xy * ta : L.xy;
    float n1 = Texture2DSample(CloudTex, CloudTexSampler, ap / 5200.0 + T * float2(0.0009, 0.0005)).r;
    float n2 = Texture2DSample(CloudTex, CloudTexSampler, ap / 2100.0 - T * float2(0.0013, 0.0008) + 0.3).r;
    float c = n1 * 0.6 + n2 * 0.4;
    float3 ab = lerp(AbyssDeep.rgb, AbyssGlow.rgb, smoothstep(0.35, 0.9, c));
    // 光点：每 70 厘米一格，少数格子里一颗，按时间慢慢往上（这里是往一个方向漂）并闪
    float2 mp = ap / 70.0 + float2(0.0, T * 0.15);
    float2 mc = floor(mp), mf = frac(mp) - 0.5;
    float mh = frac(sin(dot(mc, float2(127.1, 311.7))) * 43758.5453);
    ab += AbyssGlow.rgb * 2.5 * step(0.93, mh) * smoothstep(0.12, 0.0, length(mf)) * (0.6 + 0.4 * sin(T * 2.0 + mh * 40.0));
    // 红眼：每 900 厘米一格，一成格子里有一对，按自己的节奏眨
    float2 ep = ap / 900.0;
    float2 ec = floor(ep), ef = frac(ep);
    float eh = frac(sin(dot(ec, float2(269.5, 183.3))) * 43758.5453);
    if (eh > 0.9)
    {
        float2 o = float2(0.3 + 0.4 * frac(eh * 13.7), 0.3 + 0.4 * frac(eh * 7.3));
        float open = step(0.06, frac(T / (4.0 + 5.0 * frac(eh * 3.1)) + eh));
        for (int k = -1; k <= 1; k += 2)
        {
            float2 d2 = (ef - o - float2(k * 0.045, 0.0)) / float2(0.03, 0.016 * open + 0.001);
            ab += EyeColor.rgb * 6.0 * smoothstep(1.0, 0.4, length(d2));
        }
    }
    ab *= View.PreExposure * AbyssBright;
    col = bSky ? ab : lerp(ab, col, smoothstep(0.0, 0.85, seen));
    if (bSky) { seen = 1.0; }   // 天空朝下已经画成深渊，下面的薄云不叠
}
if (!bTree && Abyss < 0.5 && (!bSky || (dir.z < 0.0 && t0 > 0.0)))
{
    // 蓝灰云底：平涂 + 很淡的云纹，慢慢流动；纹样取在下层云片的交点（高的模型和周围地面取到同一处，看不出轮廓）
    float2 bp = t0 > 0.0 ? h0 : L.xy;
    float bt = Texture2DSample(CloudTex, CloudTexSampler, bp / 6000.0 + T * float2(0.0011, 0.0006)).r * 0.6
             + Texture2DSample(CloudTex, CloudTexSampler, bp / 2400.0 - T * float2(0.0016, 0.0009) + 0.3).r * 0.4;
    float3 voidCol = VoidColor.rgb * VoidIntensity * (1.0 + (bt - 0.5) * 2.0 * BaseTex);
    col = bSky ? voidCol : lerp(voidCol, col, smoothstep(0.0, 0.85, seen));
    if (bSky) { seen = 0.0; }
}

// 薄云：先下层后上层；没见过的像素不管深度都叠，看得见的按深度判断前后
float pre = View.PreExposure * Brightness;
bool bAny = Abyss < 0.5 && (seen < 0.5 || bSky);   // 深渊时不叠薄云
if (Abyss < 0.5 && t0 > 0.0 && (bAny || t0 < dist))
{
    float2 c0 = F.Eval(CloudTex, CloudTexSampler, CloudMask, CloudMaskSampler, h0, T, mmin, MaskStep, msize,
                       TileA0, TileB0, Angle0, Seed0, Flow, Cover, Opacity, EdgeMin, EdgeMax, CloudWarp);
    float a0 = c0.x * Alpha0;
    col = lerp(col, F.Colour(c0, a0, LitColor.rgb * Lit0, ShadeColor.rgb) * pre, a0);
}
if (Abyss < 0.5 && t1 > 0.0 && (bAny || t1 < dist))
{
    float2 c1 = F.Eval(CloudTex, CloudTexSampler, CloudMask, CloudMaskSampler, h1, T, mmin, MaskStep, msize,
                       TileA1, TileB1, Angle1, Seed1, Flow, Cover, Opacity, EdgeMin, EdgeMax, CloudWarp);
    float a1 = c1.x * Alpha1;
    col = lerp(col, F.Colour(c1, a1, LitColor.rgb * Lit1, ShadeColor.rgb) * pre, a1);
}
return col + 0.0 * (DepthTex.r + ColorTex.r + CustomDepthTex.r);
'''

SCALARS = [('MapW', 1.0), ('MapH', 1.0), ('HexRadius', 115.4701), ('MapScale', 1.0), ('SeenSaturation', 0.35), ('SeenBrightness', 0.78),
           ('VoidIntensity', 1.0), ('EdgeWarp', 46.0), ('BaseTex', 0.3),
           ('MaskMinX', 0.0), ('MaskMinY', 0.0), ('MaskStep', 50.0), ('MaskW', 1.0), ('MaskH', 1.0),
           ('LayerZ0', 0.0), ('TileA0', 3200.0), ('TileB0', 1300.0), ('Angle0', 0.55), ('Seed0', 0.0), ('Alpha0', 0.85), ('Lit0', 0.92),
           ('LayerZ1', 0.0), ('TileA1', 5120.0), ('TileB1', 2080.0), ('Angle1', 3.7), ('Seed1', 0.41), ('Alpha1', 0.7), ('Lit1', 1.0),
           ('Flow', 25.0), ('Cover', 0.5), ('Opacity', 0.7), ('EdgeMin', 0.3), ('EdgeMax', 0.9), ('CloudWarp', 140.0),
           ('Brightness', 1.0), ('ShadowStrength', 0.0), ('Abyss', 1.0), ('AbyssZ', -900.0), ('AbyssBright', 1.0)]
VECTORS = [('AbyssDeep', unreal.LinearColor(0.004, 0.0015, 0.008, 1.0)), ('AbyssGlow', unreal.LinearColor(0.05, 0.012, 0.09, 1.0)), ('EyeColor', unreal.LinearColor(1.0, 0.05, 0.03, 1.0)),
           ('SeenTint', unreal.LinearColor(0.93, 0.97, 1.07, 1.0)), ('VoidColor', unreal.LinearColor(0.27, 0.30, 0.40, 1.0)),
           ('LitColor', unreal.LinearColor(0.97, 0.975, 0.99, 1.0)), ('ShadeColor', unreal.LinearColor(0.60, 0.65, 0.78, 1.0)),
           ('SunXY', unreal.LinearColor(-0.58, 0.58, 0.0, 0.0))]   # 同云贴图烘明暗的太阳（-0.45, 0.45, 0.77）：每抬高 1 厘米水平偏多少

path = '%s/%s' % (DIR, NAME)
if eal.does_asset_exist(path):
    eal.delete_asset(path)
mat = tools.create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_DOF)   # 色调映射之前、半透明（水面）已合进来

c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property('code', HLSL)
c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
names = ['P', 'Origin', 'CamPos', 'T', 'FogInfo', 'NoiseTex', 'CloudTex', 'CloudMask', 'DepthTex', 'ColorTex', 'CustomDepthTex'] \
    + [n for n, _ in SCALARS] + [n for n, _ in VECTORS]
ins = []
for n in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', n)
    ins.append(ci)
c.set_editor_property('inputs', ins)

# P = 像素世界坐标 − 地图原点（后处理里世界坐标按深度反算）；Origin、CamPos 给视线用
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
mel.connect_material_expressions(mask, '', c, 'Origin')
mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, -1100, -700), '', c, 'CamPos')
mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionTime, -900, -700), '', c, 'T')

y = -400
for n, v in SCALARS:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', c, n)
    y += 70
for n, v in VECTORS:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', c, n)
    y += 120
for n in ('FogInfo', 'CloudMask'):
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
    t.set_editor_property('parameter_name', n)
    t.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
    mel.connect_material_expressions(t, '', c, n)
    y += 160
for n, asset in (('NoiseTex', NOISE), ('CloudTex', CLOUD_TEX)):
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -900, y)
    t.set_editor_property('texture', unreal.load_asset(asset))
    mel.connect_material_expressions(t, '', c, n)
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
