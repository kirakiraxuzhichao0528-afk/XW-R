"""迷雾云海材质（计划 DevDocs/5-Flow/Plans/迷雾.md F-2b；设计见地图渲染器卡「新设计：迷雾」，外观照 Scripts/three/fog_preview.html 甲 2）。

UXWMapFogComponent 的云海网格平铺在云底，这个材质读云遮罩（R 没见过程度，已模糊；G / B 附近最高 / 最低地面，按 HeightLo ~ HeightHi 归一）：
  顶点：肩部 s —— 交界处约 0.5 起、四分之一圆升到 1；
        云顶 = 附近最高地面 + Lift + 起伏 × Amp，卷边的底 = 附近最低地面 − Drop，高度 = lerp(底, 顶, s)；
        云跟着本地地形走，开口处的云边只有 Lift + 起伏 那么厚（用户 2026-10-20：原来按全图最高最低算，侧面像瀑布）；
        起伏是两层噪声、缓慢漂移；
  像素：同一套高度场在 ±60 厘米处取四次算法线（不跟三角形），硬切三档明暗、按高度略压暗、加亮边；
        不受场景光照（Unlit），纯云海：没有暖光、不切洞；s < 0.02（完全退下去）的地方不画。
参数由 UXWMapFogComponent 按 Content/XW/Data/Fog.csv 写进来。

生成 /Game/XW/Materials/M_XWFogCloud（不透明遮罩、双面、无光照）。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_fog_cloud.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/Materials'
NAME = 'M_XWFogCloud'
NOISE = '/Game/XW/ArtStyle/T_XWTerrainNoise'
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

# 顶点与像素共用的高度场（Custom 节点里用结构体带函数）
FNS = r'''
struct FXWCloudFns
{
    float Height(Texture2D N, SamplerState NS, float2 p, float t)
    {
        // 噪声图的值比预览的两层噪声分得开，先往中间收（0.2 ~ 0.8），坡才缓、暗档不碎
        float a = lerp(0.2, 0.8, Texture2DSampleLevel(N, NS, p / 7000.0 + t * float2(0.0012, 0.0007), 0).r);
        float b = lerp(0.2, 0.8, Texture2DSampleLevel(N, NS, p / 3000.0 - t * float2(0.0020, 0.0012) + 0.37, 0).g);
        return a * 0.55 + pow(saturate(b), 1.5) * 0.7;
    }
    float3 Mask(Texture2D M, SamplerState MS, float2 p, float2 mmin, float mstep, float2 msize)
    {
        return Texture2DSampleLevel(M, MS, ((p - mmin) / mstep + 0.5) / msize, 0).rgb;
    }
    float Shoulder(float m, Texture2D N, SamplerState NS, float2 p)
    {
        m += (Texture2DSampleLevel(N, NS, p / 2600.0 + 0.71, 0).b - 0.5) * 0.18;   // 轮廓鼓出、缩进
        float s = saturate((m - 0.5) / 0.48);
        s = s * s * (3.0 - 2.0 * s);
        return sqrt(max(1.0 - (1.0 - s) * (1.0 - s), 0.0));   // 四分之一圆：底下陡、肩部圆、顶上平
    }
    float Z(Texture2D M, SamplerState MS, Texture2D N, SamplerState NS, float2 p, float2 mmin, float mstep, float2 msize, float t,
            float lo, float hi, float lift, float drop, float amp)
    {
        float3 k = Mask(M, MS, p, mmin, mstep, msize);
        float top = lerp(lo, hi, k.g) + lift + Height(N, NS, p, t) * amp;
        float bottom = lerp(lo, hi, k.b) - drop;
        return lerp(bottom, top, Shoulder(k.r, N, NS, p));
    }
};
FXWCloudFns F;
float2 mmin = float2(MaskMinX, MaskMinY);
float2 msize = float2(MaskW, MaskH);
'''

ZARGS = 'mmin, MaskStep, msize, T, HeightLo, HeightHi, Lift, Drop, Amp'

WPO = FNS + r'''
float z = F.Z(Mask, MaskSampler, NoiseTex, NoiseTexSampler, L.xy, ''' + ZARGS + r''');
return float3(0.0, 0.0, (z - L.z) * MapScale);
'''

PIXEL = FNS + r'''
float2 p = P.xy;
float s = F.Shoulder(F.Mask(Mask, MaskSampler, p, mmin, MaskStep, msize).r, NoiseTex, NoiseTexSampler, p);
const float E = 60.0;   // 大于遮罩一格（50 厘米）：双线性插值的斜率在格边跳变，取样距离小于一格时明暗档逐格翻转成点
float zx0 = F.Z(Mask, MaskSampler, NoiseTex, NoiseTexSampler, p - float2(E, 0), ''' + ZARGS + r''');
float zx1 = F.Z(Mask, MaskSampler, NoiseTex, NoiseTexSampler, p + float2(E, 0), ''' + ZARGS + r''');
float zy0 = F.Z(Mask, MaskSampler, NoiseTex, NoiseTexSampler, p - float2(0, E), ''' + ZARGS + r''');
float zy1 = F.Z(Mask, MaskSampler, NoiseTex, NoiseTexSampler, p + float2(0, E), ''' + ZARGS + r''');
float3 n = normalize(float3(zx0 - zx1, zy0 - zy1, 2.0 * E));
float ndl = dot(n, normalize(SunDir.xyz));
float3 lit = float3(0.97, 0.97, 0.97), mid = float3(0.80, 0.82, 0.88), shade = float3(0.58, 0.62, 0.74);
float3 col = ndl > 0.72 ? lit : (ndl > 0.4 ? mid : shade);
col *= lerp(0.78, 1.0, saturate(F.Height(NoiseTex, NoiseTexSampler, p, T) * s));
float rim = pow(1.0 - saturate(dot(n, normalize(CamVec))), 3.0);
col += float3(0.18, 0.18, 0.2) * rim;
return float4(col * Brightness, s);
'''

SCALARS = [('MaskMinX', 0.0), ('MaskMinY', 0.0), ('MaskStep', 50.0), ('MaskW', 1.0), ('MaskH', 1.0),
           ('HeightLo', 0.0), ('HeightHi', 500.0), ('Lift', 90.0), ('Drop', 60.0), ('Amp', 60.0), ('MapScale', 1.0), ('Brightness', 1.0)]

path = '%s/%s' % (DIR, NAME)
if eal.does_asset_exist(path):
    eal.delete_asset(path)
mat = tools.create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('opacity_mask_clip_value', 0.02)
mat.set_editor_property('two_sided', True)


def custom(code, out_type, names, x, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property('code', code)
    c.set_editor_property('output_type', out_type)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    c.set_editor_property('inputs', ins)
    return c


common = [n for n, _ in SCALARS if n not in ('MapScale', 'Brightness')] + ['Mask', 'NoiseTex', 'T']
wpo = custom(WPO, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ['L', 'MapScale'] + common, -300, -300)
pix = custom(PIXEL, unreal.CustomMaterialOutputType.CMOT_FLOAT4, ['P', 'CamVec', 'SunDir', 'Brightness'] + common, -300, 300)

params = {}
y = -700
for n, v in SCALARS:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1300, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    params[n] = p
    y += 70
mask = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -1300, y)
mask.set_editor_property('parameter_name', 'Mask')
mask.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
params['Mask'] = mask
y += 160
noise = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -1300, y)
noise.set_editor_property('texture', unreal.load_asset(NOISE))
params['NoiseTex'] = noise
y += 160
params['T'] = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1300, y)
y += 80
sun = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1300, y)
sun.set_editor_property('parameter_name', 'SunDir')
sun.set_editor_property('default_value', unreal.LinearColor(-0.45, 0.45, 0.77, 0.0))
params['SunDir'] = sun

for n in ['MapScale'] + common:
    mel.connect_material_expressions(params[n], '', wpo, n)
for n in ['SunDir', 'Brightness'] + common:
    mel.connect_material_expressions(params[n], '', pix, n)

# 顶点：网格局部坐标（云海网格挂在渲染器根上、相对变换为单位，= 地图局部坐标）
lp = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, -400)
mel.connect_material_expressions(lp, '', wpo, 'L')
# 像素：(世界坐标 − 地图原点) ÷ 缩放（世界坐标已含顶点偏移）
wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, 500)
origin = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1300, 600)
origin.set_editor_property('parameter_name', 'MapOrigin')
origin.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 0))
omask = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1100, 600)
for ch in ('r', 'g', 'b'):
    omask.set_editor_property(ch, True)
omask.set_editor_property('a', False)
mel.connect_material_expressions(origin, '', omask, '')
sub = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -900, 500)
mel.connect_material_expressions(wp, '', sub, 'A')
mel.connect_material_expressions(omask, '', sub, 'B')
div = mel.create_material_expression(mat, unreal.MaterialExpressionDivide, -700, 500)
mel.connect_material_expressions(sub, '', div, 'A')
mel.connect_material_expressions(params['MapScale'], '', div, 'B')
mel.connect_material_expressions(div, '', pix, 'P')
cam = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -900, 650)
mel.connect_material_expressions(cam, '', pix, 'CamVec')

rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 250)
for ch in ('r', 'g', 'b'):
    rgb.set_editor_property(ch, True)
rgb.set_editor_property('a', False)
alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 400)
for ch in ('r', 'g', 'b'):
    alpha.set_editor_property(ch, False)
alpha.set_editor_property('a', True)
mel.connect_material_expressions(pix, '', rgb, '')
mel.connect_material_expressions(pix, '', alpha, '')
mel.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY_MASK)
mel.connect_material_property(wpo, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_FOGCLOUD built ' + path)
