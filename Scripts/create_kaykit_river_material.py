"""Rebuild the KayKit palette material with an edge-based river band.

User's idea (2026-09-15), and it is the right one: rivers stay EDGE properties.
Instead of adding geometry, each tile instance carries its 6 river-edge flags as
per-instance custom data; the material measures the pixel's distance to the
nearest flagged edge and paints a water band within a tunable width.

Why min() and not a sum: where two river edges meet at a hex corner, taking the
minimum distance blends them into one smooth junction. Adding them would double
the intensity at exactly the corner - the "stacking" the user warned about.

Geometry (pointy-top, R = 115.4701, inradius = 100):
    edge i has outward normal at azimuth -60*i, and sits 100 from the centre,
    so distance(P, edge i) = 100 - dot(P, dir_i).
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

if unreal.EditorAssetLibrary.does_asset_exist(MASTER):
    unreal.EditorAssetLibrary.delete_asset(MASTER)

mat = asset_tools.create_asset(
    'M_KayKit_Palette', MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
assert mat, 'could not create master material'


def expr(cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)


# --- palette sample (unchanged): TexCoord + UVOffset -> tex * Tint ----------
uv = expr(unreal.MaterialExpressionTextureCoordinate, -1500, -200)

uv_off = expr(unreal.MaterialExpressionVectorParameter, -1500, -40)
uv_off.set_editor_property('parameter_name', 'UVOffset')
uv_off.set_editor_property('default_value', unreal.LinearColor(0, 0, 0, 0))

uv_mask = expr(unreal.MaterialExpressionComponentMask, -1280, -40)
uv_mask.set_editor_property('r', True)
uv_mask.set_editor_property('g', True)
uv_mask.set_editor_property('b', False)
uv_mask.set_editor_property('a', False)
mel.connect_material_expressions(uv_off, '', uv_mask, '')

uv_add = expr(unreal.MaterialExpressionAdd, -1100, -160)
mel.connect_material_expressions(uv, '', uv_add, 'A')
mel.connect_material_expressions(uv_mask, '', uv_add, 'B')

tex = expr(unreal.MaterialExpressionTextureSampleParameter2D, -900, -220)
tex.set_editor_property('parameter_name', 'PaletteTex')
tex.texture = base_tex
mel.connect_material_expressions(uv_add, '', tex, 'UVs')

tint = expr(unreal.MaterialExpressionVectorParameter, -900, 20)
tint.set_editor_property('parameter_name', 'Tint')
tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))

terrain = expr(unreal.MaterialExpressionMultiply, -680, -160)
mel.connect_material_expressions(tex, '', terrain, 'A')
mel.connect_material_expressions(tint, '', terrain, 'B')

# --- position of the shaded pixel inside its own hex ------------------------
#
# ⚠️⚠️ Two wrong attempts before this one, both failing SILENTLY in different
#    ways - worth recording so nobody repeats them:
#
#    1. TransformPosition(World->Local): for an ISM/HISM that matrix belongs to
#       the COMPONENT, not the instance. Every tile measured from the same
#       origin, the band condition almost never held -> rivers simply absent.
#
#    2. AbsoluteWorldPosition - ObjectPositionWS: ObjectPosition ALSO resolves
#       to the component on instanced meshes, so the difference was the tile's
#       huge offset from the map origin. 'best' went strongly negative, making
#       smoothstep return 0 and alpha 1 -> the WHOLE hex turned blue, which is
#       precisely what the user saw.
#
# ⭐ LocalPosition is the one that is genuinely per-instance: it is the vertex
#    position in the mesh's own space, i.e. already centred on the hex.
#    It also excludes instance scale, so HexInRadius stays the raw 95.0.
local_pos = expr(unreal.MaterialExpressionLocalPosition, -1500, 260)

local_xy = expr(unreal.MaterialExpressionComponentMask, -1280, 260)
local_xy.set_editor_property('r', True)
local_xy.set_editor_property('g', True)
local_xy.set_editor_property('b', False)
local_xy.set_editor_property('a', False)
mel.connect_material_expressions(local_pos, '', local_xy, '')

# Z of the same point, to stop the band running all the way down the cliff.
local_z = expr(unreal.MaterialExpressionComponentMask, -1280, 350)
local_z.set_editor_property('r', False)
local_z.set_editor_property('g', False)
local_z.set_editor_property('b', True)
local_z.set_editor_property('a', False)
mel.connect_material_expressions(local_pos, '', local_z, '')

# --- per-instance river flags (6 edges) ------------------------------------
edge_nodes = []
for i in range(7):
    # slot 6 = "may this instance carve?" - only top tiles may; skirts
    #   must colour the band but NOT cut, or every stacked layer gets a
    #   hollow notch with no water in it (user, 2026-09-15).
    n = expr(unreal.MaterialExpressionPerInstanceCustomData, -1500, 380 + i * 70)
    # Property spellings vary by UE version; set what exists, ignore the rest.
    for prop, val in (('data_index', i), ('constant_value', 0.0),
                      ('default_value', 0.0)):
        try:
            n.set_editor_property(prop, val)
        except Exception:
            pass
    edge_nodes.append(n)

width = expr(unreal.MaterialExpressionScalarParameter, -1500, 820)
width.set_editor_property('parameter_name', 'RiverWidth')
width.set_editor_property('default_value', 20.0)

feather = expr(unreal.MaterialExpressionScalarParameter, -1500, 900)
feather.set_editor_property('parameter_name', 'RiverFeather')
feather.set_editor_property('default_value', 6.0)

inradius = expr(unreal.MaterialExpressionScalarParameter, -1500, 980)
inradius.set_editor_property('parameter_name', 'HexInRadius')
inradius.set_editor_property('default_value', 100.0)

band_depth = expr(unreal.MaterialExpressionScalarParameter, -1500, 1060)
band_depth.set_editor_property('parameter_name', 'RiverBandDepth')
band_depth.set_editor_property('default_value', 0.0)

# River bed depth: how much of the tile to cut away above the bed.
carve_depth = expr(unreal.MaterialExpressionScalarParameter, -1500, 1140)
carve_depth.set_editor_property('parameter_name', 'RiverDepth')
carve_depth.set_editor_property('default_value', 25.0)

bed_strength = expr(unreal.MaterialExpressionScalarParameter, -1500, 1220)
bed_strength.set_editor_property('parameter_name', 'RiverBedStrength')
bed_strength.set_editor_property('default_value', 0.0)

# 1 = cut through the whole block height (river must pierce the stack).
carve_full = expr(unreal.MaterialExpressionScalarParameter, -1500, 1300)
carve_full.set_editor_property('parameter_name', 'RiverCarveFull')
carve_full.set_editor_property('default_value', 1.0)

# One Custom node keeps this readable; 6 edges as nodes would be ~40 boxes.
hlsl = r"""
// Distance from P to each hex edge; edge i normal is at azimuth -60*i and the
// edge sits InR from the centre, so dist = InR - dot(P, dir_i).
// ** min() across flagged edges ** - so two rivers meeting at a corner blend
// into one junction instead of stacking to double strength.
float2 D0 = float2( 1.0,  0.0);
float2 D1 = float2( 0.5, -0.8660254);
float2 D2 = float2(-0.5, -0.8660254);
float2 D3 = float2(-1.0,  0.0);
float2 D4 = float2(-0.5,  0.8660254);
float2 D5 = float2( 0.5,  0.8660254);

// No flagged edge -> nothing to draw. Early out keeps the common case cheap
// and guarantees a clean 0 rather than relying on the sentinel below.
if (E0 + E1 + E2 + E3 + E4 + E5 < 0.5) return float2(0.0, 1.0);

float best = 100000.0;
if (E0 > 0.5) best = min(best, InR - dot(P, D0));
if (E1 > 0.5) best = min(best, InR - dot(P, D1));
if (E2 > 0.5) best = min(best, InR - dot(P, D2));
if (E3 > 0.5) best = min(best, InR - dot(P, D3));
if (E4 > 0.5) best = min(best, InR - dot(P, D4));
if (E5 > 0.5) best = min(best, InR - dot(P, D5));

// ⚠️ Guard: a negative distance means P landed outside the hex, which should
// not happen. Without the clamp smoothstep returns 0 and alpha becomes 1, i.e.
// the ENTIRE tile floods blue - the exact failure seen when P was being fed
// component-space coordinates. Clamping makes that degrade to "no river"
// instead of "everything is river".
best = max(best, 0.0);

// inside the band -> 1, outside -> 0, feathered in between
float band = 1.0 - smoothstep(W, W + max(F, 0.01), best);

// ⭐ BedStrength = 0 means "do not paint the riverbed at all" (the water
// box already carries the look). ⚠️ Applied to the COLOUR band only -
// the carve test below uses the raw distance, so turning the colour off
// never stops the channel from being cut open.

// ⭐ Depth = 0 (the default) lets the band run the FULL height of the tile,
// which is what gives the waterfall look where a river crosses a cliff -
// the user asked for exactly this. Set a positive Depth only if some case
// needs the band to stop short below the top face.
if (Depth > 0.01)
{
    band *= 1.0 - smoothstep(0.0, Depth, -Z);
}

// ⭐⭐ Opacity mask: CUT AWAY the tile where the river channel is.
// Without this the solid tile surface stays put and fights the water box for
// the same depth - the flicker the user reported, which no amount of raising
// the water could fix because the ground was simply still there.
// Only the part ABOVE the river bed is removed; everything deeper stays and
// serves as the opaque bottom that SINGLE_LAYER_WATER needs to read depth from.
// ⚠️ Cut EXACTLY the width the water box fills - not band>0.5.
// band crosses 0.5 at W + F/2 (the feather midpoint), so using it cut a
// few cm wider than the water, leaving a visible gap between river and
// tile (user, 2026-09-15). Compare the raw distance instead.
float mask = 1.0;
// ⭐⭐ CarveFull = 1 -> cut the river channel through the ENTIRE block height,
// not just the top Carve cm.
// ⚠️ This is what "the river must go through the whole stack" needs. The water
// box already spans the full stack, but with the depth limit the skirts stayed
// solid and buried everything below the top ~25 cm - so the river looked like
// it stopped one layer down (user, 2026-09-15, repeatedly).
if (best < W && (CarveFull > 0.5 || Z > -Carve) && MayCarve > 0.5)
{
    mask = 0.0;
}
return float2(band * BedStrength, mask);
"""

custom = expr(unreal.MaterialExpressionCustom, -700, 500)
custom.set_editor_property('code', hlsl)
custom.set_editor_property('description', 'RiverEdgeMask')
custom.set_editor_property(
    'output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT2)

inputs = []
for name in ('P', 'Z', 'E0', 'E1', 'E2', 'E3', 'E4', 'E5',
             'W', 'F', 'InR', 'Depth', 'Carve', 'MayCarve',
             'BedStrength', 'CarveFull'):
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    inputs.append(ci)
custom.set_editor_property('inputs', inputs)

mel.connect_material_expressions(local_xy, '', custom, 'P')
mel.connect_material_expressions(local_z, '', custom, 'Z')
for i, n in enumerate(edge_nodes[:6]):
    mel.connect_material_expressions(n, '', custom, 'E%d' % i)
mel.connect_material_expressions(width, '', custom, 'W')
mel.connect_material_expressions(feather, '', custom, 'F')
mel.connect_material_expressions(inradius, '', custom, 'InR')
mel.connect_material_expressions(band_depth, '', custom, 'Depth')
mel.connect_material_expressions(carve_depth, '', custom, 'Carve')
mel.connect_material_expressions(edge_nodes[6], '', custom, 'MayCarve')
mel.connect_material_expressions(bed_strength, '', custom, 'BedStrength')
mel.connect_material_expressions(carve_full, '', custom, 'CarveFull')

# --- blend river colour over the terrain colour -----------------------------
river_col = expr(unreal.MaterialExpressionVectorParameter, -700, 780)
river_col.set_editor_property('parameter_name', 'RiverColor')
# KayKit palette shallow blue (#568FC7) in linear-ish terms
river_col.set_editor_property('default_value',
                              unreal.LinearColor(0.106, 0.290, 0.580, 1.0))

# Split the Custom float2: .x = river band strength, .y = opacity mask.
band_out = expr(unreal.MaterialExpressionComponentMask, -560, 480)
band_out.set_editor_property('r', True)
band_out.set_editor_property('g', False)
band_out.set_editor_property('b', False)
band_out.set_editor_property('a', False)
mel.connect_material_expressions(custom, '', band_out, '')

mask_out = expr(unreal.MaterialExpressionComponentMask, -560, 580)
mask_out.set_editor_property('r', False)
mask_out.set_editor_property('g', True)
mask_out.set_editor_property('b', False)
mask_out.set_editor_property('a', False)
mel.connect_material_expressions(custom, '', mask_out, '')
mel.connect_material_property(
    mask_out, '', unreal.MaterialProperty.MP_OPACITY_MASK)

blend = expr(unreal.MaterialExpressionLinearInterpolate, -420, -100)
mel.connect_material_expressions(terrain, '', blend, 'A')
mel.connect_material_expressions(river_col, '', blend, 'B')
mel.connect_material_expressions(band_out, '', blend, 'Alpha')
mel.connect_material_property(blend, '', unreal.MaterialProperty.MP_BASE_COLOR)

# --- carve the river channel down via WPO -----------------------------------
#
# ⚠️ The tile top face has only 7 verts (centre + 6 corners), so this cannot
#    cut a crisp channel - it pulls down the corners of the flagged edge and
#    reads more like a valley. Enough to give the water surface some depth,
#    which is what SINGLE_LAYER_WATER needs to show refraction at all.
carve = expr(unreal.MaterialExpressionScalarParameter, -700, 1140)
carve.set_editor_property('parameter_name', 'RiverCarveDepth')
carve.set_editor_property('default_value', 12.0)

carve_amt = expr(unreal.MaterialExpressionMultiply, -420, 1160)
mel.connect_material_expressions(band_out, '', carve_amt, 'A')
mel.connect_material_expressions(carve, '', carve_amt, 'B')

carve_neg = expr(unreal.MaterialExpressionMultiply, -260, 1160)
neg_one = expr(unreal.MaterialExpressionConstant, -420, 1240)
neg_one.set_editor_property('r', -1.0)
mel.connect_material_expressions(carve_amt, '', carve_neg, 'A')
mel.connect_material_expressions(neg_one, '', carve_neg, 'B')

carve_vec = expr(unreal.MaterialExpressionAppendVector, -120, 1160)
zero2 = expr(unreal.MaterialExpressionConstant2Vector, -260, 1240)
zero2.set_editor_property('r', 0.0)
zero2.set_editor_property('g', 0.0)
mel.connect_material_expressions(zero2, '', carve_vec, 'A')
mel.connect_material_expressions(carve_neg, '', carve_vec, 'B')
mel.connect_material_property(
    carve_vec, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

# River surface reads smoother than the matte terrain.
rough_land = expr(unreal.MaterialExpressionConstant, -700, 980)
rough_land.set_editor_property('r', 0.9)
rough_water = expr(unreal.MaterialExpressionConstant, -700, 1040)
rough_water.set_editor_property('r', 0.15)
rough_mix = expr(unreal.MaterialExpressionLinearInterpolate, -420, 1000)
mel.connect_material_expressions(rough_land, '', rough_mix, 'A')
mel.connect_material_expressions(rough_water, '', rough_mix, 'B')
mel.connect_material_expressions(band_out, '', rough_mix, 'Alpha')
mel.connect_material_property(rough_mix, '', unreal.MaterialProperty.MP_ROUGHNESS)

mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property('opacity_mask_clip_value', 0.33)
# ⚠️ HISM instances need this flag, or -game / packaged builds fall back to the default material (2026-09-16)
mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(MASTER)
unreal.log_warning('XW_RIVMAT master rebuilt with per-instance river band')

# --- terrain instances (unchanged offsets) ---------------------------------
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
    mi_name = 'MI_KayKit_%s' % name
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
    unreal.log_warning('XW_RIVMAT %-22s uOffset=%+.4f' % (mi_name, du))

unreal.log_warning('XW_RIVMAT ---- DONE ----')
