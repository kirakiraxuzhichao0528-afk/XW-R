"""卡通分级光照（计划 DevDocs/5-Flow/Plans/低模地图美术.md M-3c：先出对比图给用户定，默认不开）。

参照 three.js MeshToonMaterial（渐变图把明暗分成固定几级）。UE 是延迟渲染、改不了每个材质的光照，所以做成后处理：
  光照 = 画面（色调映射之前的线性颜色）÷ 底色（DiffuseColor）→ 按「每 StepEV 档曝光一级」分级、交界留 Soft 的柔边 → 乘回底色。
水面（着色模型 10）与天空（深度超过 BackgroundDepth）不动。

生成 /Game/XW/ArtStyle/M_XWToonPost（后处理，色调映射之前）；渲染器「XW|画面 · 卡通分级光照」或 `XW.Look.Toon 1` 打开。

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_toon_post.py" -unattended -nopause
"""
import unreal

DIR = '/Game/XW/ArtStyle'
NAME = 'M_XWToonPost'
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

HLSL = r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float3 scene = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
float depth = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float model = SceneTextureLookup(uv, PPI_ShadingModelID, false).r;
float3 base = SceneTextureLookup(uv, PPI_DiffuseColor, false).rgb;
if (depth > BackgroundDepth || abs(model - 10.0) < 0.5) { return scene; }
float3 light = scene / max(base, 0.02);                         // 每个通道的光照（含光的颜色）
float lightLum = max(dot(light, float3(0.2126, 0.7152, 0.0722)), 1e-4);
float ev = log2(lightLum) / max(StepEV, 0.1);
float f = smoothstep(0.5 - Soft, 0.5 + Soft, frac(ev));        // 级与级之间的柔边
float levelEV = (floor(ev) + f) * StepEV;
// 保留光的颜色（日光偏暖、阴影偏蓝），只把亮度分级
return base * (light / lightLum) * exp2(levelEV) + 0.0 * (DepthTex.r + ColorTex.r + ShadingTex.r + DiffuseTex.r);
'''

path = '%s/%s' % (DIR, NAME)
if eal.does_asset_exist(path):
    eal.delete_asset(path)
mat = tools.create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property('code', HLSL)
c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
names = ['StepEV', 'Soft', 'BackgroundDepth', 'DepthTex', 'ColorTex', 'ShadingTex', 'DiffuseTex']
ins = []
for n in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', n)
    ins.append(ci)
c.set_editor_property('inputs', ins)
y = -300
for n, v in [('StepEV', 1.0), ('Soft', 0.08), ('BackgroundDepth', 100000.0)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', n)
    p.set_editor_property('default_value', v)
    mel.connect_material_expressions(p, '', c, n)
    y += 80
for n, tid in [('DepthTex', 'PPI_SCENE_DEPTH'), ('ColorTex', 'PPI_POST_PROCESS_INPUT0'), ('ShadingTex', 'PPI_SHADING_MODEL_ID'), ('DiffuseTex', 'PPI_DIFFUSE_COLOR')]:
    t = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -900, y)
    t.set_editor_property('scene_texture_id', getattr(unreal.SceneTextureId, tid))
    mel.connect_material_expressions(t, 'Color', c, n)
    y += 120
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_TOON built ' + path)
