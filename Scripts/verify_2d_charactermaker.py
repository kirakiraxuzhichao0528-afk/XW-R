"""Verify the S1 import of the 2D Minimal Character Maker set.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_charactermaker.py"

Two independent checks, because each alone can lie:

1. SourceDimension against the PNG's own IHDR header. Read off the file on
   disk, so it cannot be fooled by the engine-side size accessor returning a
   placeholder while a texture is still loading.

2. Actor bounds, which is the only way to observe that the render geometry was
   actually rebuilt -- an empty sprite still reports a texture and a dimension.
   UPaperSpriteComponent::SetSprite refuses to do anything on a Static
   component and just returns false, so the probe actor is forced to Movable.
   A control sprite shipped by the engine is measured first: if the control
   reads zero, the measurement is broken and this script says so instead of
   blaming the assets.
"""
import os

import unreal

SRC_ROOT = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker'
DEST_ROOT = '/Game/XW/CharacterMaker2D'
TEX_ROOT = DEST_ROOT + '/Textures'
SPR_ROOT = DEST_ROOT + '/Sprites'
CONTROL = '/Paper2D/DummySprite'

EXPECTED_TEX = {'Parts': 353, 'Character': 90, 'Thumbnail': 401, 'Common': 55}
EXPECTED_SPR = {'Parts': 353, 'Character': 90}

PACK = os.path.join(SRC_ROOT, 'Extenstions', 'Parts Pack Base')
# Sprite package folder -> source folder holding the PNGs it came from.
SPRITE_SOURCES = {
    'Parts': os.path.join(PACK, 'Parts'),
    'Character': os.path.join(PACK, 'Character'),
}

lib = unreal.EditorAssetLibrary


def png_size(path):
    with open(path, 'rb') as fh:
        fh.seek(16)
        head = fh.read(8)
    return (int.from_bytes(head[0:4], 'big'), int.from_bytes(head[4:8], 'big'))


def index_source_pngs():
    """name (sans extension, sans any dotted suffix) -> (w, h), per group."""
    sizes = {}
    for group, src in SPRITE_SOURCES.items():
        for root, _dirs, files in os.walk(src):
            for f in files:
                if not f.lower().endswith('.png'):
                    continue
                key = os.path.splitext(f)[0].split('.')[0]
                sizes[(group, key)] = png_size(os.path.join(root, f))
    return sizes


def count_under(root):
    counts = {}
    for entry in lib.list_assets(root, recursive=True, include_folder=False):
        rel = entry[len(root) + 1:]
        counts[rel.split('/')[0]] = counts.get(rel.split('/')[0], 0) + 1
    return counts


def main():
    unreal.log('============ S1 verification ============')

    tex_counts = count_under(TEX_ROOT)
    spr_counts = count_under(SPR_ROOT)
    unreal.log('textures on disk : %s (total %d)' % (tex_counts, sum(tex_counts.values())))
    unreal.log('sprites  on disk : %s (total %d)' % (spr_counts, sum(spr_counts.values())))
    counts_ok = tex_counts == EXPECTED_TEX and spr_counts == EXPECTED_SPR
    unreal.log('counts match     : %s' % counts_ok)

    # ---- check 1: dimensions against the source PNGs ----
    unreal.log('')
    unreal.log('--- dimensions vs source PNG headers ---')
    sizes = index_source_pngs()
    dim_bad = []
    dim_checked = 0
    no_tex = []
    for entry in lib.list_assets(SPR_ROOT, recursive=True, include_folder=False):
        path = entry.split('.')[0]
        spr = unreal.load_asset(path)
        if spr is None:
            dim_bad.append((path, 'load failed'))
            continue
        if spr.get_editor_property('source_texture') is None:
            no_tex.append(path)
            continue
        name = path.split('/')[-1]
        if not name.startswith('SPR_CM2D_'):
            continue
        group = path[len(SPR_ROOT) + 1:].split('/')[0]
        key = (group, name[len('SPR_CM2D_'):])
        want = sizes.get(key)
        if want is None:
            dim_bad.append((path, 'no matching source PNG'))
            continue
        dim = spr.get_editor_property('source_dimension')
        dim_checked += 1
        if (int(dim.x), int(dim.y)) != want:
            dim_bad.append((path, '%dx%d != png %dx%d' % (
                int(dim.x), int(dim.y), want[0], want[1])))
    unreal.log('dimensions checked : %d' % dim_checked)
    unreal.log('missing texture    : %d %s' % (len(no_tex), no_tex[:5]))
    unreal.log('dimension mismatch : %d %s' % (len(dim_bad), dim_bad[:5]))

    # ---- check 2: render geometry, via a Movable probe actor ----
    unreal.log('')
    unreal.log('--- render geometry (actor bounds) ---')
    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(unreal.PaperSpriteActor,
                                                 unreal.Vector(0.0, 0.0, 0.0))
    geom_ok = False
    zero = []
    geom_checked = 0
    if actor is None:
        unreal.log_warning('GEOMETRY NOT CHECKED: could not spawn probe actor')
    else:
        comp = actor.get_editor_property('render_component')
        comp.set_mobility(unreal.ComponentMobility.MOVABLE)

        control = unreal.load_asset(CONTROL)
        cx = cz = 0.0
        if control is not None:
            accepted = comp.set_sprite(control)
            _o, ext = actor.get_actor_bounds(False)
            cx, cz = ext.x, ext.z
            unreal.log('  control DummySprite: set_sprite=%s extent=%.1f x %.1f'
                       % (accepted, cx, cz))

        if cx <= 0.0 and cz <= 0.0:
            unreal.log_warning('  control reads zero -> measurement unusable,'
                               ' geometry NOT verified (assets not implicated)')
        else:
            for entry in lib.list_assets(SPR_ROOT, recursive=True, include_folder=False):
                path = entry.split('.')[0]
                spr = unreal.load_asset(path)
                if spr is None:
                    continue
                comp.set_sprite(spr)
                _o, ext = actor.get_actor_bounds(False)
                geom_checked += 1
                if ext.x <= 0.0 or ext.z <= 0.0:
                    zero.append(path)
            geom_ok = geom_checked == 443 and not zero
            unreal.log('  sprites measured : %d' % geom_checked)
            unreal.log('  zero geometry    : %d %s' % (len(zero), zero[:5]))
        editor_actors.destroy_actor(actor)

    unreal.log('')
    verdict = counts_ok and dim_checked == 443 and not dim_bad and not no_tex and geom_ok
    unreal.log('S1 VERDICT       : %s' % ('PASS' if verdict else 'NOT PASS'))
    if not verdict:
        unreal.log('  counts_ok=%s dims=%d/443 dim_bad=%d no_tex=%d geom_ok=%s' % (
            counts_ok, dim_checked, len(dim_bad), len(no_tex), geom_ok))
    unreal.log('=========================================')


main()
