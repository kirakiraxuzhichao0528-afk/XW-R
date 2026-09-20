"""S2 (rev2): terrain colour by UV SHIFT, not by tinting.

Why the rewrite: the first version multiplied the green tile by a tint, which
turned every land terrain into a muddy yellow. That was wrong about how KayKit
works. The atlas is organised as:

    x = material kind          y = shading ramp (lit top -> dark side)
    [  0-127] BBC034 yellow-green   <- hex_grass samples x[48-89]
    [128-255] 009157 deep green
    [256-383] 919DA2 grey rock
    [384-639] DFB787 sand
    [640-767] EFDDCB snow
    [768-895] E44C2D red
    water band (hex_water, y[375-472]):
    [  0-127] 64A1D1 shallow blue
    [128-255] 2580BE deep blue     <- hex_water samples x[173-206]

So a terrain change is a horizontal slide to another cell. Sliding in U keeps
the y shading ramp intact, which is what gives the tiles their lit top and
darker sides.

Offsets are (target cell centre - source cell centre) in UV units.
Grassland takes the DEEP green and Plains the yellow-green, otherwise the two
are indistinguishable.
"""
import unreal

ROOT = '/Game/XW/KayKit'
MAT_DIR = ROOT + '/Materials'
TEX_DIR = ROOT + '/Textures'
MASTER = MAT_DIR + '/M_KayKit_Palette'

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

base_tex = unreal.EditorAssetLibrary.load_asset(TEX_DIR + '/hexagons_medieval')
winter_tex = unreal.EditorAssetLibrary.load_asset(
    TEX_DIR + '/hexagons_medieval_Winter')
assert base_tex and winter_tex, 'palette textures missing'

# --- master ----------------------------------------------------------------
if unreal.EditorAssetLibrary.does_asset_exist(MASTER):
    unreal.EditorAssetLibrary.delete_asset(MASTER)

material = asset_tools.create_asset(
    'M_KayKit_Palette', MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
assert material, 'could not create master material'

uv_node = mel.create_material_expression(
    material, unreal.MaterialExpressionTextureCoordinate, -1100, 0)

offset_param = mel.create_material_expression(
    material, unreal.MaterialExpressionVectorParameter, -1100, 180)
offset_param.set_editor_property('parameter_name', 'UVOffset')
offset_param.set_editor_property('default_value',
                                 unreal.LinearColor(0.0, 0.0, 0.0, 0.0))

# VectorParameter is 4-channel; take RG as the 2D offset.
mask = mel.create_material_expression(
    material, unreal.MaterialExpressionComponentMask, -880, 180)
mask.set_editor_property('r', True)
mask.set_editor_property('g', True)
mask.set_editor_property('b', False)
mask.set_editor_property('a', False)
mel.connect_material_expressions(offset_param, '', mask, '')

add = mel.create_material_expression(
    material, unreal.MaterialExpressionAdd, -700, 60)
mel.connect_material_expressions(uv_node, '', add, 'A')
mel.connect_material_expressions(mask, '', add, 'B')

tex_param = mel.create_material_expression(
    material, unreal.MaterialExpressionTextureSampleParameter2D, -480, 0)
tex_param.set_editor_property('parameter_name', 'PaletteTex')
tex_param.texture = base_tex
mel.connect_material_expressions(add, '', tex_param, 'UVs')

# Tint stays available for small nudges (lake vs coast), default white.
tint_param = mel.create_material_expression(
    material, unreal.MaterialExpressionVectorParameter, -480, 260)
tint_param.set_editor_property('parameter_name', 'Tint')
tint_param.set_editor_property('default_value',
                               unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

mul = mel.create_material_expression(
    material, unreal.MaterialExpressionMultiply, -220, 60)
mel.connect_material_expressions(tex_param, '', mul, 'A')
mel.connect_material_expressions(tint_param, '', mul, 'B')
mel.connect_material_property(mul, '', unreal.MaterialProperty.MP_BASE_COLOR)

rough = mel.create_material_expression(
    material, unreal.MaterialExpressionConstant, -220, 300)
rough.set_editor_property('r', 0.9)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)

# ⚠️ HISM instances need this flag, or -game / packaged builds fall back to the default material (2026-09-16)
mel.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
mel.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(MASTER)
unreal.log_warning('XW_MAT master rebuilt: TexCoord + UVOffset -> PaletteTex * Tint')

# --- per-terrain instances -------------------------------------------------
# Land cell centres (u): green .0625 | deepgreen .1875 | rock .3125
#                        sand .5     | snow .6875
# hex_grass sits in the .0625 cell, so offset = target - 0.0625
LAND = 0.0625
# hex_water sits in the deep-blue cell at .1875; shallow blue is at .0625
WATER = 0.1875

TERRAINS = [
    # name,        u offset,            tint,                 texture
    ('Grassland',  0.1875 - LAND,       (1.00, 1.00, 1.00),   None),   # deep green
    ('Plains',     0.0,                 (1.00, 1.00, 1.00),   None),   # yellow-green
    ('Desert',     0.5000 - LAND,       (1.00, 1.00, 1.00),   None),   # sand
    ('Tundra',     0.3125 - LAND,       (1.00, 1.00, 1.00),   None),   # grey rock
    ('Snow',       0.6875 - LAND,       (1.00, 1.00, 1.00),   None),   # snow white
    ('Coast',      0.0625 - WATER,      (1.00, 1.00, 1.00),   None),   # shallow blue
    ('Ocean',      0.0,                 (1.00, 1.00, 1.00),   None),   # deep blue
    ('Lake',       0.0625 - WATER,      (0.86, 1.02, 1.04),   None),   # shallow, slightly teal
    # ⭐ Decorations must NOT shift: trees/rocks/mountains carry their own
    #    correct UVs across the whole atlas. Shifting them would recolour
    #    trunks, foliage and stone all at once.
    ('Decor',      0.0,                 (1.00, 1.00, 1.00),   None),
]

for name, du, rgb, tex in TERRAINS:
    mi_name = 'MI_KayKit_%s' % name
    mi_path = '%s/%s' % (MAT_DIR, mi_name)
    if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
        unreal.EditorAssetLibrary.delete_asset(mi_path)
    mi = asset_tools.create_asset(
        mi_name, MAT_DIR, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    assert mi, 'could not create ' + mi_name
    mel.set_material_instance_parent(mi, material)
    mel.set_material_instance_vector_parameter_value(
        mi, 'UVOffset', unreal.LinearColor(du, 0.0, 0.0, 0.0))
    mel.set_material_instance_vector_parameter_value(
        mi, 'Tint', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    if tex is not None:
        mel.set_material_instance_texture_parameter_value(mi, 'PaletteTex', tex)
    unreal.EditorAssetLibrary.save_asset(mi_path)
    unreal.log_warning('XW_MAT %-22s uOffset=%+.4f  tint=(%.2f %.2f %.2f)'
                       % (mi_name, du, rgb[0], rgb[1], rgb[2]))

unreal.log_warning('XW_MAT ---- DONE ----')
