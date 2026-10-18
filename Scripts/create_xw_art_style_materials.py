"""画风对比小样（R-1 / R-2 / R-4）的三个材质，步骤总表 DevDocs/5-Flow/Plans/画风对比小样.md。

/Game/XW/ArtStyle/M_XWArtStyleTerrain    地块：顶面按顶点色权重 + 像素级噪声在三种像素地表里挑一种（地表混合），
                                          侧面贴崖壁；都按世界坐标 1 像素 = PixelCm 厘米对齐取样
/Game/XW/ArtStyle/M_XWArtStylePixelPost  甲：像素化后处理。移植自溪间四时 app/pixel-renderer.ts（MIT，annac777/xi4u）：
                                          按块采样、墨线（轮廓 / 深度分离 / 弱折痕，线落在近的一侧、只压暗）、
                                          色阶（饱和度 ×1.08、亮度 44 级混 0.35、每通道 64 级 + 4×4 Bayer 抖动）
/Game/XW/ArtStyle/M_XWArtStyleSprite     乙：烘焙纸片。遮罩、双面、受光；法线用世界空间（烘焙时拍下来的真实法线）

贴图都在运行时由小样 Actor 读 PNG 塞进动态实例，这里的默认图只是占位。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_art_style_materials.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/ArtStyle'
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def new_material(name):
    path = '%s/%s' % (DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    assert mat, 'could not create ' + name
    return mat, path


def custom_node(mat, code, inputs, output_type, x=-300, y=0):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property('code', code)
    c.set_editor_property('output_type', output_type)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    c.set_editor_property('inputs', ins)
    return c


def scalar(mat, custom, name, value, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', value)
    mel.connect_material_expressions(p, '', custom, name)


def vector(mat, custom, name, value, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', unreal.LinearColor(*value))
    mel.connect_material_expressions(p, '', custom, name)


def finish(mat, path):
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log_warning('XW_ARTSTYLE_MAT built ' + path)


# ---------------- 地块 ----------------
TERRAIN_HLSL = r'''
float3 cell = floor(WorldPos / max(PixelCm, 0.1));
float3 n = normalize(Normal);
float h1 = frac(sin(dot(cell.xy, float2(12.9898, 78.233))) * 43758.5453);
float2 c5 = floor(cell.xy / 5.0);
float h5 = frac(sin(dot(c5, float2(39.346, 11.135))) * 24634.6345);
float3 col;
if (n.z > 0.5)
{
    float2 uv = frac((cell.xy + 0.5) / TexPixels);
    uv.y = 1.0 - uv.y;
    float3 jitter = (float3(h1, frac(h1 * 7.13), frac(h1 * 3.71)) - 0.5) * NoiseAmp * 0.5
                  + (float3(h5, frac(h5 * 5.31), frac(h5 * 9.17)) - 0.5) * NoiseAmp;
    float3 w = Weights.rgb + jitter;
    if (w.r >= w.g && w.r >= w.b)      col = Texture2DSample(GrassTex, GrassTexSampler, uv).rgb;
    else if (w.g >= w.b)               col = Texture2DSample(SandTex, SandTexSampler, uv).rgb;
    else                               col = Texture2DSample(SnowTex, SnowTexSampler, uv).rgb;
}
else
{
    float2 p = abs(n.x) > abs(n.y) ? cell.yz : cell.xz;
    float2 uv = frac((float2(p.x, -p.y) + 0.5) / TexPixels);
    col = Texture2DSample(CliffTex, CliffTexSampler, uv).rgb;
}
return col;
'''

mat, path = new_material('M_XWArtStyleTerrain')
c = custom_node(mat, TERRAIN_HLSL,
                ['WorldPos', 'Normal', 'Weights', 'PixelCm', 'TexPixels', 'NoiseAmp',
                 'GrassTex', 'SandTex', 'SnowTex', 'CliffTex'],
                unreal.CustomMaterialOutputType.CMOT_FLOAT3)
wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, -400)
mel.connect_material_expressions(wp, '', c, 'WorldPos')
vn = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, -330)
mel.connect_material_expressions(vn, '', c, 'Normal')
vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, -260)
mel.connect_material_expressions(vc, '', c, 'Weights')
scalar(mat, c, 'PixelCm', 4.0, -190)
scalar(mat, c, 'TexPixels', 64.0, -120)
scalar(mat, c, 'NoiseAmp', 0.35, -50)
y = 40
for t in ['GrassTex', 'SandTex', 'SnowTex', 'CliffTex']:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
    p.set_editor_property('parameter_name', t)
    p.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
    mel.connect_material_expressions(p, '', c, t)
    y += 150
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 200)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
finish(mat, path)


# ---------------- 甲：像素化后处理 ----------------
PIXEL_HLSL = r'''
float2 size = View.BufferSizeAndInvSize.xy;
float2 inv = View.BufferSizeAndInvSize.zw;
float B = max(BlockPx, 1.0);
float2 px = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0) * size;
// 像素对齐（L-2b）：格子跟着世界走——按镜头在视平面上的位置算出格子的零头偏移，
// 平移时格子与地面一起动，不再在屏幕上爬；FocusDist = 0 时退回固定在屏幕上的格子
float2 off = 0;
if (FocusDist > 0.0)
{
    float wpp = 2.0 * FocusDist / (View.ViewToClip[0][0] * size.x);   // 焦点处一个屏幕像素的世界长度
    float bw = B * wpp;
    float3 right = View.ViewToTranslatedWorld[0].xyz;
    float3 up = View.ViewToTranslatedWorld[1].xyz;
    // 零头相对锚点算（L-4f，2026-10-18）：镜头坐标有几万厘米，缩放过渡中格长每帧在变，拿世界原点算的零头会每帧乱跳；
    // 渲染器在焦点距离变化时把锚点设成镜头当前位置（缩放中格子固定在屏幕上），停下后锚点不动（平移时格子跟着地面走）
    float3 rel = CamPos - GridAnchor;
    off.x = frac(dot(rel, right) / bw) * B;
    off.y = frac(-dot(rel, up) / bw) * B;
}
float2 cellId = floor((px + off) / B);
float2 uv = ((cellId + 0.5) * B - off) * inv;
float2 stepUV = B * inv;

float3 col = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
float d = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float3 n = SceneTextureLookup(uv, PPI_WorldNormal, false).rgb;
bool bg = d > BackgroundDepth;
// 单层水（着色模型 10）不描墨线：水面的波纹与透出的海底格子会被当成边，满屏黑点
bool water = abs(SceneTextureLookup(uv, PPI_ShadingModelID, false).r - 10.0) < 0.5;

// 墨线：四个正方向各 1 格、四个斜方向 0.8 格（权重 0.82）；线落在离镜头近的一侧
float stroke = 0;
if (!bg && !water)
{
    float2 dirs[8] = { float2(1,0), float2(-1,0), float2(0,1), float2(0,-1),
                       float2(0.8,0.8), float2(-0.8,0.8), float2(0.8,-0.8), float2(-0.8,-0.8) };
    for (int i = 0; i < 8; i++)
    {
        float wt = i < 4 ? 1.0 : 0.82;
        float2 o = dirs[i] * stepUV;
        float da = SceneTextureLookup(uv + o, PPI_SceneDepth, false).r;
        float db = SceneTextureLookup(uv - o, PPI_SceneDepth, false).r;
        float s;
        if (da > BackgroundDepth)
        {
            s = 1.0;                                          // 轮廓：邻居是背景
        }
        else
        {
            float jump = (da - d) / d;                        // 深度用相对值（溪间四时是绝对值，场景尺度不同）
            float slope = max(0.0, (d - db) / d);
            float disc = max(0.0, jump - 1.4 * slope);        // 扣掉普通斜面
            float sep = smoothstep(SepLow, SepHigh, disc) * 0.91;
            float3 nn = SceneTextureLookup(uv + o, PPI_WorldNormal, false).rgb;
            float crease = jump >= 0.0
                ? smoothstep(0.22, 0.62, 1.0 - dot(n, nn)) * (1.0 - smoothstep(0.01, 0.04, abs(jump))) * CreaseStrength
                : 0.0;
            s = max(sep, crease);
        }
        stroke = max(stroke, s * wt);
    }
}
col = lerp(col, min(col, InkColor), stroke);              // 墨只压暗、不提亮

// 色阶：饱和度 ×1.08，亮度 44 级混 0.35，每通道 64 级 + 4×4 Bayer
float luma = dot(col, float3(0.2126, 0.7152, 0.0722));
col = lerp(luma.xxx, col, 1.08);
luma = dot(col, float3(0.2126, 0.7152, 0.0722));
col += (floor(luma * 43.0 + 0.5) / 43.0 - luma) * 0.35;
const float bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
int2 bi = int2(fmod(cellId, 4.0));
float dth = bayer[bi.y * 4 + bi.x] / 16.0 - 0.5;
col = floor(saturate(col) * 63.0 + 0.5 + dth * 0.15) / 63.0;
return col + 0 * (DepthTex.r + NormalTex.r + ColorTex.r + ShadingTex.r);
'''

mat, path = new_material('M_XWArtStylePixelPost')
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
c = custom_node(mat, PIXEL_HLSL,
                ['BlockPx', 'BackgroundDepth', 'SepLow', 'SepHigh', 'CreaseStrength', 'FocusDist', 'CamPos', 'GridAnchor', 'InkColor',
                 'DepthTex', 'NormalTex', 'ColorTex', 'ShadingTex'],
                unreal.CustomMaterialOutputType.CMOT_FLOAT3)
scalar(mat, c, 'BlockPx', 3.0, -400)
scalar(mat, c, 'BackgroundDepth', 100000.0, -330)
scalar(mat, c, 'SepLow', 0.02, -260)
scalar(mat, c, 'SepHigh', 0.06, -190)
scalar(mat, c, 'CreaseStrength', 0.075, -120)
scalar(mat, c, 'FocusDist', 0.0, -85)
cam = mel.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, -900, 20)
mel.connect_material_expressions(cam, '', c, 'CamPos')
vector(mat, c, 'GridAnchor', (0.0, 0.0, 0.0, 0.0), 60)
vector(mat, c, 'InkColor', (0.157, 0.141, 0.169, 1.0), -50)          # 溪间四时的墨色 #28242b
y = 100
for name, tid in [('DepthTex', 'PPI_SCENE_DEPTH'), ('NormalTex', 'PPI_WORLD_NORMAL'), ('ColorTex', 'PPI_POST_PROCESS_INPUT0'), ('ShadingTex', 'PPI_SHADING_MODEL_ID')]:
    t = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -900, y)
    t.set_editor_property('scene_texture_id', getattr(unreal.SceneTextureId, tid))
    mel.connect_material_expressions(t, 'Color', c, name)
    y += 120
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish(mat, path)


# ---------------- 乙：烘焙纸片 ----------------
mat, path = new_material('M_XWArtStyleSprite')
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('tangent_space_normal', False)
base = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, -150)
base.set_editor_property('parameter_name', 'BaseTex')
base.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
mel.connect_material_property(base, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(base, 'A', unreal.MaterialProperty.MP_OPACITY_MASK)
nrm = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 150)
nrm.set_editor_property('parameter_name', 'NormalTex')
nrm.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
# 运行时塞进来的法线图关了 sRGB，取出来就是线性值；这里解码 0..1 → −1..1
dec = custom_node(mat, 'return normalize(N * 2.0 - 1.0);', ['N'], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 150)
mel.connect_material_expressions(nrm, 'RGB', dec, 'N')
mel.connect_material_property(dec, '', unreal.MaterialProperty.MP_NORMAL)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -350, 320)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
finish(mat, path)
