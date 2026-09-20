"""Build an OPAQUE twin of the palette material, for tiles with no river.

Why: the river channel is cut with an Opacity Mask, which forces the whole
material to BLEND_MASKED. Masked materials lose early-Z and shimmer under TAA -
that is the flicker the user reported along the coastline, and it appeared
exactly when the mask was introduced.

Only a handful of tiles actually carry a river, so the fix is to keep the
masked material for those and give everything else a plain opaque one. This
material is deliberately minimal: palette sample + tint, no river maths at all.
"""
import unreal

ROOT = '/Game/XW/KayKit'
MAT_DIR = ROOT + '/Materials'
TEX_DIR = ROOT + '/Textures'
MASTER = MAT_DIR + '/M_KayKit_Palette_Opaque'

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

base_tex = unreal.EditorAssetLibrary.load_asset(TEX_DIR + '/hexagons_medieval')
winter_tex = unreal.EditorAssetLibrary.load_asset(
    TEX_DIR + '/hexagons_medieval_Winter')
assert base_tex and winter_tex, 'palette textures missing'

if unreal.EditorAssetLibrary.does_asset_exist(MASTER):
    unreal.EditorAssetLibrary.delete_asset(MASTER)

mat = asset_tools.create_asset(
    'M_KayKit_Palette_Opaque', MAT_DIR, unreal.Material,
    unreal.MaterialFactoryNew())
assert mat, 'could not create opaque master material'


def expr(cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)


uv = expr(unreal.MaterialExpressionTextureCoordinate, -900, -160)

uv_off = expr(unreal.MaterialExpressionVectorParameter, -900, 0)
uv_off.set_editor_property('parameter_name', 'UVOffset')
uv_off.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 0))

uv_mask = expr(unreal.MaterialExpressionComponentMask, -700, 0)
uv_mask.set_editor_property('r', True)
uv_mask.set_editor_property('g', True)
uv_mask.set_editor_property('b', False)
uv_mask.set_editor_property('a', False)
mel.connect_material_expressions(uv_off, '', uv_mask, '')

uv_add = expr(unreal.MaterialExpressionAdd, -540, -120)
mel.connect_material_expressions(uv, '', uv_add, 'A')
mel.connect_material_expressions(uv_mask, '', uv_add, 'B')

tex = expr(unreal.MaterialExpressionTextureSampleParameter2D, -380, -180)
tex.set_editor_property('parameter_name', 'PaletteTex')
tex.texture = base_tex
mel.connect_material_expressions(uv_add, '', tex, 'UVs')

tint = expr(unreal.MaterialExpressionVectorParameter, -380, 60)
tint.set_editor_property('parameter_name', 'Tint')
tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))

mul = expr(unreal.MaterialExpressionMultiply, -180, -120)
mel.connect_material_expressions(tex, '', mul, 'A')
mel.connect_material_expressions(tint, '', mul, 'B')
mel.connect_material_property(mul, '', unreal.MaterialProperty.MP_BASE_COLOR)

rough = expr(unreal.MaterialExpressionConstant, -180, 120)
rough.set_editor_property('r', 0.9)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)

# BLEND_OPAQUE is the default, but set it explicitly - this is the whole point.
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
# ⚠️ HISM instances need this flag, or -game / packaged builds fall back to the default material (2026-09-16)
mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(MASTER)
unreal.log_warning('XW_OPQ opaque master built')

# Same UV offsets as the masked set - the two must stay in lockstep or a tile
# would change colour just because it happens to have a river on it.
LAND = 0.0625
WATER = 0.1875
TERRAINS = [
    ('Grassland', 0.1875 - LAND, (1.00, 1.00, 1.00), None),
    ('Plains',    0.0,           (1.00, 1.00, 1.00), None),
    ('Desert',    0.5000 - LAND, (1.00, 1.00, 1.00), None),
    ('Tundra',    0.3125 - LAND, (1.00, 1.00, 1.00), None),
    ('Snow',      0.6875 - LAND, (1.00, 1.00, 1.00), winter_tex),
    ('Coast',     0.0625 - WATER, (1.00, 1.00, 1.00), None),
    ('Ocean',     0.0,           (1.00, 1.00, 1.00), None),
    ('Lake',      0.0625 - WATER, (0.86, 1.02, 1.04), None),
    ('Decor',     0.0,           (1.00, 1.00, 1.00), None),
]

for name, du, rgb, tex_override in TERRAINS:
    mi_name = 'MI_KayKit_%s_Opaque' % name
    mi_path = '%s/%s' % (MAT_DIR, mi_name)
    if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
        unreal.EditorAssetLibrary.delete_asset(mi_path)
    mi = asset_tools.create_asset(
        mi_name, MAT_DIR, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, mat)
    mel.set_material_instance_vector_parameter_value(
        mi, 'UVOffset', unreal.LinearColor(du, 0, 0, 0))
    mel.set_material_instance_vector_parameter_value(
        mi, 'Tint', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    if tex_override is not None:
        mel.set_material_instance_texture_parameter_value(
            mi, 'PaletteTex', tex_override)
    unreal.EditorAssetLibrary.save_asset(mi_path)
    unreal.log_warning('XW_OPQ %-30s uOffset=%+.4f' % (mi_name, du))

unreal.log_warning('XW_OPQ ---- DONE ----')
