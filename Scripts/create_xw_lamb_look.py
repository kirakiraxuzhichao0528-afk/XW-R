"""画风重做 G-2 / G-4（DevDocs/5-Flow/Plans/画风重做.md）：地图的自做天空与三阶 + 墨线后处理，同 Scripts/three/style/kit.mjs 的样张做法。

生成：
  /Game/XW/Materials/M_XWLambSky   天空球（无光照、双面）：上下渐变、太阳方向的晕、日盘、月盘、星星；参数由 UXWLambLookComponent 按昼夜关键帧写
  /Game/XW/Materials/M_XWToonPost  后处理（色调映射之前）：
    三阶色 —— 场景色 ÷ 底色 = 受光，受光亮度按两道门槛分三档（门槛附近软一点），乘回底色；自发光（受光远超一档的）、天空不动
    墨线 —— 深度（1/z 的拉普拉斯，同样张）+ 法线差，线宽随距离变细、远处淡出

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/create_xw_lamb_look.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/Materials'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def fresh(name):
    path = '%s/%s' % (DIR, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return path, tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())


def custom(mat, code, names, out=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    c.set_editor_property('code', code)
    c.set_editor_property('output_type', out)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    c.set_editor_property('inputs', ins)
    return c


def params(mat, c, scalars, vectors, y=-400):
    for n, v in scalars:
        p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
        p.set_editor_property('parameter_name', n)
        p.set_editor_property('default_value', v)
        mel.connect_material_expressions(p, '', c, n)
        y += 70
    for n, v in vectors:
        p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
        p.set_editor_property('parameter_name', n)
        p.set_editor_property('default_value', v)
        mel.connect_material_expressions(p, 'RGB', c, n)
        y += 120
    return y


# ---------- 天空 ----------
SKY_HLSL = r'''
float3 d = -normalize(CamVec);   // 从镜头看出去的方向（UE：Z 朝上）
float y = d.z;
float3 c = y > 0.0 ? lerp(Hor, Top, pow(smoothstep(0.0, 0.7, y), 0.8)) : lerp(Hor, Bot, smoothstep(0.0, 0.18, -y));
float3 sd = normalize(SunDir);
float s = dot(d, sd);
c += SunCol * pow(saturate(s), 6.0) * 0.35 * step(-0.05, y);
c = lerp(c, SunDisc, smoothstep(0.9975, 0.998, s) * DiscOn * step(-0.02, y));
float m = dot(d, normalize(MoonDir));
c = lerp(c, MoonDisc, smoothstep(0.9982, 0.9986, m) * MoonOn * step(-0.02, y));
if (y > 0.02)
{
    float3 q = floor(d * 220.0);
    float h = frac(sin(dot(q, float3(127.1, 311.7, 74.7))) * 43758.5453);
    c += float3(0.95, 0.9, 1.0) * step(0.9965, h) * Stars * smoothstep(0.02, 0.2, y);
}
return c * Bright;
'''
path, sky = fresh('M_XWLambSky')
sky.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
sky.set_editor_property('two_sided', True)
try:
    sky.set_editor_property('is_sky', True)
except Exception:
    pass
c = custom(sky, SKY_HLSL, ['CamVec', 'Top', 'Hor', 'Bot', 'SunDir', 'SunCol', 'SunDisc', 'MoonDir', 'MoonDisc', 'Stars', 'DiscOn', 'MoonOn', 'Bright'])
mel.connect_material_expressions(mel.create_material_expression(sky, unreal.MaterialExpressionCameraVectorWS, -900, -500), '', c, 'CamVec')
params(sky, c, [('Stars', 0.0), ('DiscOn', 1.0), ('MoonOn', 0.0), ('Bright', 1.0)],
       [('Top', unreal.LinearColor(0.11, 0.32, 0.69, 1)), ('Hor', unreal.LinearColor(0.58, 0.77, 0.85, 1)), ('Bot', unreal.LinearColor(0.004, 0.003, 0.006, 1)),
        ('SunDir', unreal.LinearColor(0.5, 0.2, 0.8, 0)), ('SunCol', unreal.LinearColor(1.0, 0.88, 0.69, 1)), ('SunDisc', unreal.LinearColor(1.0, 0.89, 0.58, 1)),
        ('MoonDir', unreal.LinearColor(-0.5, -0.2, 0.8, 0)), ('MoonDisc', unreal.LinearColor(0.8, 0.82, 1.0, 1))])
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(sky)
eal.save_asset(path)
unreal.log_warning('XW_LAMB built ' + path)

# ---------- 三阶色 + 墨线 ----------
TOON_HLSL = r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float2 tx = View.BufferSizeAndInvSize.zw;
float3 sc = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
float depth = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float3 base = SceneTextureLookup(uv, PPI_BaseColor, false).rgb;
bool bSky = depth > 1.0e5;   // 天空：自做天空球在 2 千米外（画风重做），地图最远不到 1 千米
float3 col = sc;
// 三阶色：受光 = 场景色 ÷ 底色（预曝光以后的值），亮度相对「一档满光」LightRef 分三档
float lb = dot(base, float3(0.3, 0.59, 0.11));
if (!bSky && lb > 0.015 && ToonOn > 0.5)
{
    float3 light = sc / max(base, 0.02);
    float L = dot(light, float3(0.3, 0.59, 0.11)) / max(LightRef * View.PreExposure, 1e-4);
    if (L < EmissiveCut)
    {
        float q = lerp(Low, Mid, smoothstep(T1 - Soft, T1 + Soft, L));
        q = lerp(q, 1.0, smoothstep(T2 - Soft, T2 + Soft, L));
        col = base * light * (q / max(L, 1e-3));
    }
}
// 墨线：深度（1/z 的拉普拉斯，相对值）+ 法线差；远处变细、淡出
// 写自定义深度的（理性之树，还有深渊边的崖壁）本像素或上下左右有一个是它，就不描：树变淡时是抖动镂空，
// 这一步在抗锯齿之前，不跳过会给每个镂空的小孔描一圈黑边，混出一层乱麻麻的颗粒（用户 2026-11-02 指出）
float wc = Width * lerp(1.0, 0.6, smoothstep(FadeNear * 0.3, FadeNear, max(depth, 1.0)));
float2 cx = float2(tx.x * wc, 0.0), cy = float2(0.0, tx.y * wc);
bool bCustom = false;   // 同迷雾后处理的判法：自定义深度 ≤ 场景深度 + 1 = 那一点画的就是它
for (int k = 0; k < 5; k++)
{
    float2 o = k == 0 ? float2(0.0, 0.0) : k == 1 ? -cx : k == 2 ? cx : k == 3 ? -cy : cy;
    if (SceneTextureLookup(uv + o, PPI_CustomDepth, false).r <= SceneTextureLookup(uv + o, PPI_SceneDepth, false).r + 1.0) { bCustom = true; }
}
if (!bSky && !bCustom && InkOn > 0.5)
{
    float z0 = max(depth, 1.0);
    float w = Width * lerp(1.0, 0.6, smoothstep(FadeNear * 0.3, FadeNear, z0));
    float2 ox = float2(tx.x * w, 0.0), oy = float2(0.0, tx.y * w);
    float c0 = 1.0 / z0;
    float l = 1.0 / max(SceneTextureLookup(uv - ox, PPI_SceneDepth, false).r, 1.0);
    float r = 1.0 / max(SceneTextureLookup(uv + ox, PPI_SceneDepth, false).r, 1.0);
    float u = 1.0 / max(SceneTextureLookup(uv + oy, PPI_SceneDepth, false).r, 1.0);
    float dn = 1.0 / max(SceneTextureLookup(uv - oy, PPI_SceneDepth, false).r, 1.0);
    float lap = (abs(l + r - 2.0 * c0) + abs(u + dn - 2.0 * c0)) / max(c0, 1e-8);
    float de = smoothstep(DepthLo, DepthHi, lap);
    float3 n0 = SceneTextureLookup(uv, PPI_WorldNormal, false).rgb;
    float3 nl = SceneTextureLookup(uv - ox, PPI_WorldNormal, false).rgb;
    float3 nr = SceneTextureLookup(uv + ox, PPI_WorldNormal, false).rgb;
    float3 nu = SceneTextureLookup(uv + oy, PPI_WorldNormal, false).rgb;
    float3 nd = SceneTextureLookup(uv - oy, PPI_WorldNormal, false).rgb;
    float ne = max(max(1.0 - dot(n0, nl), 1.0 - dot(n0, nr)), max(1.0 - dot(n0, nu), 1.0 - dot(n0, nd)));
    ne = smoothstep(NormLo, NormHi, ne);
    float e = max(de, ne) * (1.0 - smoothstep(FadeNear, FadeFar, z0));
    col = lerp(col, Ink * View.PreExposure * InkBright, e * 0.92);
}
return col;
'''
path, pp = fresh('M_XWToonPost')
pp.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
pp.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_DOF)
pp.set_editor_property('blendable_priority', -10)   # 排在迷雾后处理（M_XWFogPost，0）前面：深渊、没见过的地方盖在墨线上
SCALARS = [('ToonOn', 1.0), ('LightRef', 3.0), ('T1', 0.42), ('T2', 0.78), ('Soft', 0.04), ('Low', 0.45), ('Mid', 0.75), ('EmissiveCut', 3.0),
           ('InkOn', 1.0), ('Width', 1.4), ('DepthLo', 0.015), ('DepthHi', 0.05), ('NormLo', 0.35), ('NormHi', 0.6), ('FadeNear', 9000.0), ('FadeFar', 22000.0), ('InkBright', 0.04)]
VECTORS = [('Ink', unreal.LinearColor(0.012, 0.006, 0.009, 1))]
c = custom(pp, TOON_HLSL, ['ColorTex', 'DepthTex', 'BaseTex', 'NormalTex', 'CustomDepthTex'] + [n for n, _ in SCALARS] + [n for n, _ in VECTORS])
y = params(pp, c, SCALARS, VECTORS)
for n, tid in [('ColorTex', 'PPI_POST_PROCESS_INPUT0'), ('DepthTex', 'PPI_SCENE_DEPTH'), ('BaseTex', 'PPI_BASE_COLOR'), ('NormalTex', 'PPI_WORLD_NORMAL'), ('CustomDepthTex', 'PPI_CUSTOM_DEPTH')]:
    t = mel.create_material_expression(pp, unreal.MaterialExpressionSceneTexture, -900, y)
    t.set_editor_property('scene_texture_id', getattr(unreal.SceneTextureId, tid))
    mel.connect_material_expressions(t, 'Color', c, n)
    y += 120
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(pp)
eal.save_asset(path)
unreal.log_warning('XW_LAMB built ' + path)

# ---------- 鱼眼（用户 2026-11-02：咩咩启示录那种中间高、四周往下弯的镜头，配合深渊）----------
# 色调映射之后、整张画面一起弯：屏幕上的一点 d（以屏幕高的一半为 1）取渲染图里 d × (1 + K·|d|²) × Z 处的颜色，
# Z = 1 / (1 + K·角上半径²) 让四角对上四角、不露黑边。中间被放大（显得高、近），四周被压缩（往下、往远处弯）。
# 点格子、城名标签用同一个公式换算（Source/XW/Public/Render/XWLambLook.h 的 XWFisheye），改一处要两处一起改
FISH_HLSL = r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
if (K <= 0.0) { return SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb; }
float2 vs = View.ViewSizeAndInvSize.xy;
float2 vp = (uv * View.BufferSizeAndInvSize.xy - View.ViewRectMin.xy) * View.ViewSizeAndInvSize.zw;   // 0 ~ 1 视口坐标
float aspect = vs.x / vs.y;
float2 d = (vp - 0.5) * float2(aspect, 1.0) * 2.0;
float Z = 1.0 / (1.0 + K * (aspect * aspect + 1.0));
float2 s = d * (1.0 + K * dot(d, d)) * Z;
float2 vps = s / (float2(aspect, 1.0) * 2.0) + 0.5;
float2 uvs = (vps * vs + View.ViewRectMin.xy) * View.BufferSizeAndInvSize.zw;
return SceneTextureLookup(uvs, PPI_PostProcessInput0, true).rgb;
'''
path, fish = fresh('M_XWFisheyePost')
fish.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
fish.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
c = custom(fish, FISH_HLSL, ['ColorTex', 'K'])
params(fish, c, [('K', 0.12)], [])
t = mel.create_material_expression(fish, unreal.MaterialExpressionSceneTexture, -900, 300)
t.set_editor_property('scene_texture_id', unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
mel.connect_material_expressions(t, 'Color', c, 'ColorTex')
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(fish)
eal.save_asset(path)
unreal.log_warning('XW_LAMB built ' + path)
