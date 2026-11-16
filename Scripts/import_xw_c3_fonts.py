"""Import Noto Sans SC as FontFace assets for the C3 Slate UI (XW_Sans; C3 step 0, user 11-16 question 84 A).

Run (full editor, NOT -run=pythonscript: the FontFace importer needs a Slate application):
  UnrealEditor.exe E:/epic/XW-redesign/XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/import_xw_c3_fonts.py" -unattended

Source: RawAssets/Fonts/NotoSansSC/ (notofonts/noto-cjk Sans/SubsetOTF/SC, SIL OFL 1.1, LICENSE.txt alongside;
the licence has to ship with the game and go into the credits).

XWTheme (Source/XW/Private/UI/C3/XWTheme.cpp) loads these two by path - keep the names in sync:
  /Game/XW/UI/Fonts/FF_NotoSansSC_Regular   (typeface "Regular")
  /Game/XW/UI/Fonts/FF_NotoSansSC_Bold      (typeface "Bold")
XW_Kai reuses the WenKai assets imported by import_xw_ui_fonts.py.
"""
import os

import unreal

SRC = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'RawAssets', 'Fonts', 'NotoSansSC')
DEST = '/Game/XW/UI/Fonts'

FONTS = [
    ('NotoSansSC-Regular.otf', 'FF_NotoSansSC_Regular'),
    ('NotoSansSC-Bold.otf', 'FF_NotoSansSC_Bold'),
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

# UFontFace::PostEditChangeProperty calls FSlateApplication::Get(), which asserts under -run=pythonscript,
# so this runs in the full editor via -ExecutePythonScript and closes it when done.
unreal.SystemLibrary.quit_editor()
