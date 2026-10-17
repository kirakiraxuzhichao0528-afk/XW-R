"""Ink-style post-process material (画风统一后处理小样 S-1, 2026-10-18).

M_XWInkPost  post process, after tonemapping. One Custom HLSL node does five things:
    1. outline   - Sobel on scene depth (relative) and world normal; colour / width / thresholds
    2. flat      - luminance quantised into a few bands (only on lit pixels)
    3. palette   - desaturate, then pull towards a tint colour
    4. scanlines - CRT style horizontal lines
    5. chroma    - small red / blue horizontal split

Unlit pixels (shading model id 0: 2D sprites, fog, sky) and single layer water (id 10) get no outline and no banding,
so hand-drawn sprites are not traced twice. AXWMapRenderer drives the parameters
through a dynamic instance (Category "XW|画风").

Run headless with the full editor:
    UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_ink_post_material.py" -unattended -nopause
"""
import unreal

MAT_DIR = '/Game/XW/Materials'
NAME = 'M_XWInkPost'

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

# 参数名、默认值 —— 与 AXWMapRenderer 的「XW|画风」属性一一对应
SCALARS = [
    ('OutlineWidth', 1.0),
    ('DepthThreshold', 0.15),
    ('NormalThreshold', 2.6),
    ('Bands', 3.0),
    ('Saturation', 0.75),
    ('TintAmount', 0.15),
    ('ScanlineStrength', 0.12),
    ('ScanlinePeriod', 3.0),
    ('ChromaShift', 1.2),
]
VECTORS = [
    ('OutlineColor', (0.03, 0.03, 0.05, 1.0)),
    ('Tint', (0.55, 0.62, 0.72, 1.0)),
]
SCENE_TEXTURES = [
    ('DepthTex', 'PPI_SCENE_DEPTH'),
    ('NormalTex', 'PPI_WORLD_NORMAL'),
    ('ColorTex', 'PPI_POST_PROCESS_INPUT0'),
    ('ShadingTex', 'PPI_SHADING_MODEL_ID'),
]

HLSL = r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float2 texel = View.BufferSizeAndInvSize.zw;

// 5. chroma split + base colour
float2 ca = float2(ChromaShift * texel.x, 0);
float3 col;
col.r = SceneTextureLookup(uv + ca, PPI_PostProcessInput0, false).r;
col.g = SceneTextureLookup(uv, PPI_PostProcessInput0, false).g;
col.b = SceneTextureLookup(uv - ca, PPI_PostProcessInput0, false).b;

float smid = SceneTextureLookup(uv, PPI_ShadingModelID, false).r;
bool lit = smid > 0.5 && abs(smid - 10.0) > 0.5;   // 0 unlit, 10 single layer water

// 1. outline: Sobel on depth (relative to centre) and on world normal
float outline = 0;
if (lit)
{
    float2 o = texel * OutlineWidth;
    float dc = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
    float d[9];
    float3 n[9];
    int k = 0;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            float2 p = uv + float2(x, y) * o;
            d[k] = SceneTextureLookup(p, PPI_SceneDepth, false).r / max(dc, 1.0);
            n[k] = SceneTextureLookup(p, PPI_WorldNormal, false).rgb;
            k++;
        }
    }
    float gxD = -d[0] - 2*d[3] - d[6] + d[2] + 2*d[5] + d[8];
    float gyD = -d[0] - 2*d[1] - d[2] + d[6] + 2*d[7] + d[8];
    float3 gxN = -n[0] - 2*n[3] - n[6] + n[2] + 2*n[5] + n[8];
    float3 gyN = -n[0] - 2*n[1] - n[2] + n[6] + 2*n[7] + n[8];
    float eD = sqrt(gxD*gxD + gyD*gyD);
    float eN = sqrt(dot(gxN, gxN) + dot(gyN, gyN));
    outline = saturate(max(saturate((eD - DepthThreshold) * 20.0), saturate((eN - NormalThreshold) * 4.0)));
}

// 2. flat bands (lit only): quantise luminance, keep hue
float lum = dot(col, float3(0.299, 0.587, 0.114));
if (lit && Bands >= 1.0)
{
    float q = floor(lum * Bands + 0.5) / Bands;
    col *= q / max(lum, 1e-3);
    lum = q;
}

// 3. palette: desaturate, then pull towards tint
col = lerp(lum.xxx, col, Saturation);
col = lerp(col, col * Tint * 1.6, TintAmount);

col = lerp(col, OutlineColor, outline);

// 4. scanlines
float py = uv.y * View.BufferSizeAndInvSize.y;
float s = 0.5 + 0.5 * sin(py * 6.2831853 / max(ScanlinePeriod, 1.0));
col *= 1.0 - ScanlineStrength * (1.0 - s);

// keep the dummy scene-texture inputs referenced so their buffers stay bound
return saturate(col) + 0 * (DepthTex.r + NormalTex.r + ColorTex.r + ShadingTex.r);
'''


def enum_value(enum, *names):
    for n in names:
        if hasattr(enum, n):
            return getattr(enum, n)
    raise AttributeError('%s has none of %s' % (enum, names))


path = '%s/%s' % (MAT_DIR, NAME)
if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.EditorAssetLibrary.delete_asset(path)
mat = asset_tools.create_asset(NAME, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
assert mat, 'could not create ' + NAME
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', enum_value(
    unreal.BlendableLocation, 'BL_SCENE_COLOR_AFTER_TONEMAPPING', 'BL_SceneColorAfterTonemapping'))

custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property('code', HLSL)
custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property('description', 'XW ink post')
names = [n for n, _ in SCALARS] + [n for n, _ in VECTORS] + [n for n, _ in SCENE_TEXTURES]
inputs = []
for n in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', n)
    inputs.append(ci)
custom.set_editor_property('inputs', inputs)

y = -600
for n, v in SCALARS:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -800, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', custom, n)
    y += 70
for n, v in VECTORS:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -800, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', unreal.LinearColor(*v))
    mel.connect_material_expressions(p, '', custom, n)
    y += 140
for n, tid in SCENE_TEXTURES:
    t = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -800, y)
    t.set_editor_property('scene_texture_id', getattr(unreal.SceneTextureId, tid))
    mel.connect_material_expressions(t, 'Color', custom, n)
    y += 120

mel.connect_material_property(custom, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(path)
unreal.log_warning('XW_INKMAT built %s with %d inputs' % (path, len(names)))
