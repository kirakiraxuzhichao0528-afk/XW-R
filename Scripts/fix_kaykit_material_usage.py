"""Turn on "Used with Instanced Static Meshes" on the KayKit master materials.

Run (either works):
  - in an open editor: Output Log -> Cmd -> py "E:/epic/XW/Scripts/fix_kaykit_material_usage.py"
  - headless (editor closed):
    UnrealEditor-Cmd.exe XW.uproject -run=pythonscript -script="E:/epic/XW/Scripts/fix_kaykit_material_usage.py"

Why (found 2026-09-16 during MF.1): AXWMapRenderer draws every KayKit tile as a
HISM instance with a MID of these masters. The editor silently sets the usage
flag on the fly, so PIE looks right - but a -game / packaged build logs

  Material ... missing bUsedWithInstancedStaticMeshes=True!
  Default Material will be used in game.

and every tile renders with the default checker material.

The three creation scripts now set the flag themselves; this script fixes the
assets that already exist without rebuilding them.
"""
import unreal

MASTERS = [
    '/Game/XW/KayKit/Materials/M_KayKit_Palette',          # masked (river carve)
    '/Game/XW/KayKit/Materials/M_KayKit_Palette_Opaque',   # opaque
]

mel = unreal.MaterialEditingLibrary
fails = []


def log(m):
    unreal.log_warning('XW_USAGE %s' % m)


for path in MASTERS:
    mat = unreal.EditorAssetLibrary.load_asset(path)
    if not mat:
        fails.append('%s missing' % path)
        log('%-50s *** missing ***' % path)
        continue

    before = mat.get_editor_property('used_with_instanced_static_meshes')
    mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)

    after = mat.get_editor_property('used_with_instanced_static_meshes')
    log('%-50s before=%s after=%s' % (path, before, after))
    if not after:
        fails.append('%s flag still off' % path)

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)
log('---- DONE ----')
