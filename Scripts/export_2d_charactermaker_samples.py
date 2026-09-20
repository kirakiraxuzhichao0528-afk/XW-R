"""Export imported CM2D textures back out as PNG, for eyeball review.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/export_2d_charactermaker_samples.py"

Exports what the engine actually holds after import, so the files can be looked
at and diffed against the originals in RawAssets. That covers the parts of S1 a
human needs to judge: edge quality, alpha, colour.

Not covered: how the sprite's material renders those pixels. Rendering a sheet
through SceneCapture2D was tried first and does not work in a windowless
-unattended editor -- a control cube placed in frame came out black too, which
is how we know it was the capture failing and not the assets.
"""
import os

import unreal

TEX_ROOT = '/Game/XW/CharacterMaker2D/Textures'
OUT_DIR = r'E:\epic\XW\Saved\CM2DReview'

SAMPLES = [
    'Character/Default/T_CM2D_Body',
    'Character/Default/T_CM2D_Head',
    'Character/Hair/T_CM2D_Body_Hair_001',
    'Parts/Helmet/T_CM2D_FA_Helmet_001_Brown',
    'Parts/HandRight/Sword/T_CM2D_FA_WP_Main_Sword_001_Blue',
    'Parts/HandRight/Bow/T_CM2D_Bow_Line_Up',
    'Thumbnail/Helmet/T_CM2D_FA_Helmet_001_Brown',
]


def main():
    unreal.log('========== CM2D sample export ==========')
    if not os.path.isdir(OUT_DIR):
        os.makedirs(OUT_DIR)

    written = []
    for rel in SAMPLES:
        path = TEX_ROOT + '/' + rel
        tex = unreal.load_asset(path)
        if tex is None:
            unreal.log_warning('  missing: %s' % path)
            continue
        # Flatten the folder into the filename so Thumbnail/ and Parts/ copies
        # of the same name do not overwrite each other.
        out_name = rel.replace('/', '__') + '.png'
        out_path = os.path.join(OUT_DIR, out_name)

        task = unreal.AssetExportTask()
        task.set_editor_property('object', tex)
        task.set_editor_property('filename', out_path)
        task.set_editor_property('automated', True)
        task.set_editor_property('prompt', False)
        task.set_editor_property('replace_identical', True)
        task.set_editor_property('exporter', unreal.TextureExporterPNG())
        ok = unreal.Exporter.run_asset_export_task(task)

        exists = os.path.isfile(out_path)
        size = os.path.getsize(out_path) if exists else 0
        unreal.log('  %-56s task=%-5s file=%-5s %6d B  %dx%d' % (
            rel, ok, exists, size,
            tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
        if exists:
            written.append(out_name)

    unreal.log('')
    unreal.log('exported %d/%d to %s' % (len(written), len(SAMPLES), OUT_DIR))
    unreal.log('========================================')


main()
