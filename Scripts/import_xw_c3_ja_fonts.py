"""Import the Japanese sub-families and the inner-voice handwriting font as FontFace assets (C3 step 22, spec-22 J1 ~ J3).

Run (full editor, NOT -run=pythonscript: the FontFace importer needs a Slate application):
  UnrealEditor.exe E:/epic/XW-redesign/XW.uproject -ExecutePythonScript="E:/epic/XW-redesign/Scripts/import_xw_c3_ja_fonts.py" -unattended

Sources under RawAssets/Fonts/ (all SIL OFL 1.1, licence files alongside; they ship with the game and go into the credits):
  KleeOne/     fontworks-fonts/Klee                      -> XW_Kai  ja  (Regular / SemiBold)
  NotoSansJP/  notofonts/noto-cjk Sans/SubsetOTF/JP      -> XW_Sans ja  (Regular / Bold)
  MaShanZheng/ copied from Content/XW/Web/fonts          -> XW_Voice default
  YujiMai/     Kinutafontfactory/Yuji                    -> XW_Voice ja

XWTheme (Source/XW/Private/UI/C3/XWTheme.cpp) loads these by path - keep the names in sync.
"""
import os

import unreal

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'RawAssets', 'Fonts')
DEST = '/Game/XW/UI/Fonts'

FONTS = [
    ('KleeOne/KleeOne-Regular.ttf', 'FF_KleeOne_Regular'),
    ('KleeOne/KleeOne-SemiBold.ttf', 'FF_KleeOne_SemiBold'),
    ('NotoSansJP/NotoSansJP-Regular.otf', 'FF_NotoSansJP_Regular'),
    ('NotoSansJP/NotoSansJP-Bold.otf', 'FF_NotoSansJP_Bold'),
    ('MaShanZheng/MaShanZheng-Regular.ttf', 'FF_MaShanZheng_Regular'),
    ('YujiMai/YujiMai-Regular.ttf', 'FF_YujiMai_Regular'),
]

fails = []


def log(m):
    unreal.log_warning('XW_FONT %s' % m)


tasks = []
for rel, asset_name in FONTS:
    path = os.path.join(ROOT, rel)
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

unreal.SystemLibrary.quit_editor()
