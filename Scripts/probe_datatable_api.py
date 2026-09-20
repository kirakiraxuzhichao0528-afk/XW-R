"""List the DataTable-related Python API this engine build actually exposes.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/probe_datatable_api.py"

Written after guessing wrong twice (PaperSpriteFactory.InitialTexture, then
DataTableFunctionLibrary.add_data_table_row). Each wrong guess costs a full
editor start; listing the surface once is cheaper than a third guess.
"""
import unreal


def dump(label, obj, filt=None):
    names = [m for m in dir(obj) if not m.startswith('_')]
    if filt:
        names = [m for m in names if filt in m.lower()]
    unreal.log('--- %s (%d) ---' % (label, len(names)))
    for m in sorted(names):
        unreal.log('    ' + m)


unreal.log('========== DataTable API probe ==========')
dump('DataTableFunctionLibrary', unreal.DataTableFunctionLibrary)
dump('DataTable instance methods', unreal.DataTable)
dump('DataTableFactory props', unreal.DataTableFactory)

unreal.log('')
unreal.log('--- our struct is visible? ---')
for name in ('XWCM2DPartCategoryRow', 'XWCM2DPresetRow', 'XWCM2DRigNode',
             'XWCM2DRendererSlot', 'XWCM2DRigAsset', 'XWCM2DPartsType'):
    unreal.log('    %-24s %s' % (name, hasattr(unreal, name)))

unreal.log('')
unreal.log('--- soft ref property on a fresh struct ---')
slot = unreal.XWCM2DRendererSlot()
unreal.log('    sprites default: %r' % (slot.get_editor_property('sprites'),))
spr = unreal.load_asset(
    '/Game/XW/CharacterMaker2D/Sprites/Character/Default/SPR_CM2D_Body')
unreal.log('    loaded sprite: %r' % spr)
try:
    slot.set_editor_property('sprites', [spr])
    back = slot.get_editor_property('sprites')
    unreal.log('    after set: %r (len=%d)' % (back, len(back)))
except Exception as exc:
    unreal.log_warning('    set failed: %s' % exc)

unreal.log('')
unreal.log('--- anything named like row add/import, anywhere ---')
for mod in ('DataTableFunctionLibrary', 'EditorAssetLibrary', 'AssetToolsHelpers'):
    obj = getattr(unreal, mod, None)
    if obj is None:
        continue
    hits = [m for m in dir(obj)
            if not m.startswith('_')
            and any(k in m.lower() for k in ('row', 'json', 'csv', 'table'))]
    unreal.log('    %-22s %s' % (mod, hits))

unreal.log('========================================')
