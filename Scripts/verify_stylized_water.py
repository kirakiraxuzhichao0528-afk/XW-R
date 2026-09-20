"""Check that the Stylized Water assets resolve after the path move.

UE bakes reference paths into assets, so the pack only works when it sits at
exactly /Game/SoStylized/... - the folder it was authored under. This loads the
material the renderer would use plus the dependency that was erroring, and
reports what actually resolved.
"""
import unreal

ROOT = '/Game/SoStylized'

TARGETS = [
    ROOT + '/Environment/MPC_GlobalEnvironment',
    ROOT + '/Environment/Water/Materials/M_StylizedWater',
    ROOT + '/Environment/Water/Materials/Presets/Classic/MI_Water_Classic',
    ROOT + '/Environment/Water/Materials/Presets/Classic/MI_Water_Classic_Ocean',
    ROOT + '/Environment/Water/Materials/MF_Waterline',
    ROOT + '/Environment/Water/Materials/MF_RiverLines',
]

ok = 0
for path in TARGETS:
    exists = unreal.EditorAssetLibrary.does_asset_exist(path)
    asset = unreal.EditorAssetLibrary.load_asset(path) if exists else None
    cls = asset.get_class().get_name() if asset else '-'
    unreal.log_warning('XW_SW %-62s exists=%-5s class=%s'
                       % (path.replace(ROOT, '...'), exists, cls))
    if asset:
        ok += 1

unreal.log_warning('XW_SW resolved %d / %d' % (ok, len(TARGETS)))

# Count everything under the pack, and list water material instances so the
# user can see the real preset names rather than guessing.
reg = unreal.AssetRegistryHelpers.get_asset_registry()
assets = reg.get_assets_by_path(ROOT, recursive=True)
unreal.log_warning('XW_SW pack contains %d assets under %s' % (len(assets), ROOT))

mis = sorted(str(a.package_name) for a in assets
             if str(a.asset_class_path.asset_name) == 'MaterialInstanceConstant'
             and '/Water/' in str(a.package_name))
unreal.log_warning('XW_SW water material instances (%d):' % len(mis))
for p in mis[:24]:
    unreal.log_warning('XW_SW   %s' % p)

unreal.log_warning('XW_SW ---- DONE ----')
