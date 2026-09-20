"""Import LXGW WenKai (霞鹜文楷) as FontFace assets for the in-game Slate UI (MF.1).

Run:
  UnrealEditor.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/import_xw_ui_fonts.py" -unattended
  (NOT -run=pythonscript: the FontFace importer needs a Slate application)

Source: RawAssets/Fonts/LXGWWenKai/ (github.com/lxgw/LxgwWenKai v1.522, SIL OFL 1.1,
licence text alongside as OFL.txt).

Why FontFace assets and not raw .ttf under Content/: the editor's auto-reimport
monitors /Game/ and would turn any loose .ttf there into an asset on its own.
Importing explicitly keeps the result deterministic and packaging needs no
extra staging rules.

FXWStyle loads these two by path - keep the names in sync with XWStyle.cpp:
  /Game/XW/UI/Fonts/FF_LXGWWenKai_Regular   (typeface "Regular")
  /Game/XW/UI/Fonts/FF_LXGWWenKai_Medium    (typeface "Bold" - WenKai has no Bold weight)
"""
import os

import unreal

SRC = r'E:\epic\XW\RawAssets\Fonts\LXGWWenKai'
DEST = '/Game/XW/UI/Fonts'

FONTS = [
    ('LXGWWenKai-Regular.ttf', 'FF_LXGWWenKai_Regular'),
    ('LXGWWenKai-Medium.ttf', 'FF_LXGWWenKai_Medium'),
]

fails = []


def log(m):
    unreal.log_warning('XW_FONT %s' % m)


tasks = []
for filename, asset_name in FONTS:
    path = os.path.join(SRC, filename)
    if not os.path.isfile(path):
        fails.append('missing source %s' % path)
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', DEST)
    task.set_editor_property('destination_name', asset_name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    tasks.append((task, asset_name))

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for t, _ in tasks])

for task, asset_name in tasks:
    asset_path = '%s/%s' % (DEST, asset_name)
    asset = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not asset:
        fails.append('%s not created' % asset_path)
        log('%-28s *** not created ***' % asset_name)
        continue
    log('%-28s class=%s policy=%s' % (asset_name, asset.get_class().get_name(),
                                      asset.get_editor_property('loading_policy')))
    if asset.get_class().get_name() != 'FontFace':
        fails.append('%s is %s, expected FontFace' % (asset_path, asset.get_class().get_name()))

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)
log('---- DONE ----')

# ⚠️ UFontFace::PostEditChangeProperty calls FSlateApplication::Get(), which
#    asserts under `-run=pythonscript` (no Slate app). So this script has to run
#    in the full editor via -ExecutePythonScript, and closes it when done.
unreal.SystemLibrary.quit_editor()
