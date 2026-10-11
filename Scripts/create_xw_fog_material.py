"""Fog-of-war materials (玩家介入 E-5, 2026-10-11).

Two unlit, two-sided vertex-colour materials for the fog layer that
AXWMapRenderer draws above the tiles:

    M_XWFogSolid  opaque       - never-explored hexes (dark blocks, placeholder for clouds)
    M_XWFog       translucent  - explored-but-not-visible hexes (grey veil);
                                 colour = vertex RGB, opacity = vertex alpha

Run headless with the full editor:
    UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_fog_material.py" -unattended -nopause
"""
import unreal

MAT_DIR = '/Game/XW/Materials'

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def build(name, translucent):
    path = '%s/%s' % (MAT_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = asset_tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    assert mat, 'could not create ' + name
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)
    if translucent:
        mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -400, 0)
    mel.connect_material_property(vc, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if translucent:
        mel.connect_material_property(vc, 'A', unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    unreal.log_warning('XW_FOGMAT %s translucent=%s' % (name, translucent))


build('M_XWFogSolid', False)
build('M_XWFog', True)
unreal.log_warning('XW_FOGMAT ---- DONE ----')
