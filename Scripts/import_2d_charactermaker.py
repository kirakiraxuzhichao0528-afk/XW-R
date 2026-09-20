"""Import Layer Lab's "2D Minimal - Character Maker" sprite set into XW.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/import_2d_charactermaker.py"

899 PNGs land as Texture2D under /Game/XW/CharacterMaker2D/Textures, keeping the
pack's own split (Parts / Character / Thumbnail / Common). The 443 part images
additionally get a PaperSprite each: the runtime paper doll swaps parts through
SetSprite(), and every part has its own pixel size, which PaperSprite carries
along with the centred pivot.

Thumbnails (401) and UI art (55) stay Texture2D only -- they are UMG brushes, so
a PaperSprite each would be 456 dead assets.

Texture settings follow the pack's own .meta (no mipmaps, sRGB, centred pivot at
100 PPU) plus one call of our own: UserInterface2D / uncompressed. The art is
flat vector with black outlines and antialiased edges, and DXT5 visibly smears
those. Sprites use the translucent material for the same reason -- the masked
one hard-cuts the antialiased edge.

PixelsPerUnrealUnit is 1 (see Config/DefaultEngine.ini), so one source pixel is
one Unreal unit and a Unity position of 1.0 becomes 100 uu. Final on-screen size
is the consumer's call, made with Actor scale, not baked in here.
"""
import os

import unreal

SRC_ROOT = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker'
DEST_ROOT = '/Game/XW/CharacterMaker2D'
TEX_ROOT = DEST_ROOT + '/Textures'
SPR_ROOT = DEST_ROOT + '/Sprites'
TEX_PREFIX = 'T_CM2D_'
SPR_PREFIX = 'SPR_CM2D_'
TRANSLUCENT_MAT = '/Paper2D/TranslucentUnlitSpriteMaterial'
BATCH = 100

PACK = os.path.join(SRC_ROOT, 'Extenstions', 'Parts Pack Base')

# (source subtree, dest subfolder, build a PaperSprite too)
GROUPS = [
    (os.path.join(PACK, 'Parts'), 'Parts', True),
    (os.path.join(PACK, 'Character'), 'Character', True),
    (os.path.join(PACK, 'Thumbnail'), 'Thumbnail', False),
    (os.path.join(SRC_ROOT, 'Common', 'Sprites'), 'Common', False),
]

EXPECTED = {'Parts': 353, 'Character': 90, 'Thumbnail': 401, 'Common': 55}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def collect():
    """Walk the four source subtrees, mirroring their folder layout."""
    items = []
    for src, sub, make_sprite in GROUPS:
        assert os.path.isdir(src), 'Missing source dir: ' + src
        for root, _dirs, files in os.walk(src):
            rel = os.path.relpath(root, src).replace('\\', '/')
            rel = '' if rel == '.' else '/' + rel
            for f in sorted(files):
                if not f.lower().endswith('.png'):
                    continue
                # One thumbnail ships as "..._Orange.psd.png" -- the pack author
                # left the .psd in the name. A dot is a subobject separator in a
                # UE asset name, so strip everything from the first one. That
                # also lines the thumbnail's name back up with its part image,
                # which is how S2 pairs the two.
                # Common/Other is not UI art despite living under Common: it
                # holds character sprites the prefab references directly (death
                # effects, the stun/defeat eyes). Those need PaperSprites.
                # Common/UI and Common/_Sample really are UMG brushes only.
                rel_folder = sub + rel
                needs_sprite = make_sprite or rel_folder == 'Common/Other'
                items.append({
                    'png': os.path.join(root, f),
                    'name': os.path.splitext(f)[0].split('.')[0],
                    'raw': os.path.splitext(f)[0],
                    'group': sub,
                    'rel': rel_folder,
                    'sprite': needs_sprite,
                })
    return items


def import_textures(items):
    tasks = []
    for it in items:
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', it['png'])
        t.set_editor_property('destination_path', TEX_ROOT + '/' + it['rel'])
        t.set_editor_property('destination_name', TEX_PREFIX + it['name'])
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    for i in range(0, len(tasks), BATCH):
        asset_tools.import_asset_tasks(tasks[i:i + BATCH])
        unreal.log('  textures %d/%d' % (min(i + BATCH, len(tasks)), len(tasks)))
    return tasks


def configure_texture(tex):
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('mip_gen_settings',
                            unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('compression_settings',
                            unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property('never_stream', True)


def build_sprite(tex, pkg, name, mat, warn):
    """Create a PaperSprite covering the whole texture.

    UPaperSpriteFactory::InitialTexture carries no UPROPERTY, so Python cannot
    reach it and the factory only ever yields an empty sprite. SourceTexture is
    EditAnywhere though, so we create the empty asset and then assign it --
    set_editor_property runs PostEditChangeProperty, and UPaperSprite handles
    the rest: seeing a zero SourceDimension it sizes the sprite to the whole
    texture from GetImportedSize() and calls RefreshBakedData().

    Deliberately NOT setting SourceUV/SourceDimension ourselves. The obvious
    source for them, blueprint_get_size_x(), reports the current GPU size, which
    is a placeholder until the texture finishes loading -- a probe caught it
    returning 32x32 for a 44x48 texture. GetImportedSize() has no such window.
    """
    full = pkg + '/' + name
    if lib.does_asset_exist(full):
        lib.delete_asset(full)
    spr = asset_tools.create_asset(name, pkg, unreal.PaperSprite,
                                   unreal.PaperSpriteFactory())
    if spr is None:
        return None
    props = [
        ('source_texture', tex),
        ('pixels_per_unreal_unit', 1.0),
        ('default_material', mat),
    ]
    for prop, val in props:
        if val is None:
            continue
        try:
            spr.set_editor_property(prop, val)
        except Exception as exc:
            warn.setdefault(prop, str(exc))
    return spr


def png_size(path):
    """Width/height straight out of the PNG IHDR chunk.

    Checked against the file on disk rather than against the imported texture,
    because the engine-side size accessor can report a placeholder while the
    texture is still loading -- which is the very failure this guards against.
    """
    with open(path, 'rb') as fh:
        fh.seek(16)
        head = fh.read(8)
    return (int.from_bytes(head[0:4], 'big'), int.from_bytes(head[4:8], 'big'))


def verify_sprite(spr, png_path):
    """Good means: kept its texture, and covers the source PNG's full extent."""
    try:
        dim = spr.get_editor_property('source_dimension')
        src = spr.get_editor_property('source_texture')
    except Exception as exc:
        return 'readback failed: %s' % exc
    if src is None:
        return 'no source texture'
    want_w, want_h = png_size(png_path)
    if int(dim.x) != want_w or int(dim.y) != want_h:
        return 'dimension %dx%d != png %dx%d' % (
            int(dim.x), int(dim.y), want_w, want_h)
    return None


def main():
    items = collect()
    counts = {}
    for it in items:
        counts[it['group']] = counts.get(it['group'], 0) + 1
    unreal.log('=== source PNGs: %d %s' % (len(items), counts))
    for group, want in EXPECTED.items():
        got = counts.get(group, 0)
        assert got == want, 'group %s: expected %d PNGs, found %d' % (group, want, got)

    unreal.log('=== importing textures')
    import_textures(items)

    unreal.log('=== configuring textures')
    missing_tex = []
    for it in items:
        path = TEX_ROOT + '/' + it['rel'] + '/' + TEX_PREFIX + it['name']
        tex = lib.load_asset(path)
        if tex is None:
            missing_tex.append(path)
            continue
        configure_texture(tex)
        it['tex'] = tex

    mat = unreal.load_asset(TRANSLUCENT_MAT)
    if mat is None:
        unreal.log_warning('translucent sprite material not found: ' + TRANSLUCENT_MAT)

    unreal.log('=== building sprites')
    warn = {}
    made = 0
    failed = []
    for it in items:
        if not it['sprite'] or 'tex' not in it:
            continue
        pkg = SPR_ROOT + '/' + it['rel']
        path = pkg + '/' + SPR_PREFIX + it['name']
        spr = build_sprite(it['tex'], pkg, SPR_PREFIX + it['name'], mat, warn)
        if spr is None:
            failed.append(path + ' (not created)')
            continue
        bad = verify_sprite(spr, it['png'])
        if bad:
            failed.append(path + ' (' + bad + ')')
            continue
        made += 1
        it['spr'] = spr
        if made % 100 == 0:
            unreal.log('  sprites %d' % made)

    # Anything under DEST_ROOT that this run did not just produce is left over
    # from an earlier run with different naming, so drop it. Keeps a re-run
    # idempotent instead of accumulating renamed duplicates.
    unreal.log('=== pruning orphans')
    expected = set()
    for it in items:
        expected.add(TEX_ROOT + '/' + it['rel'] + '/' + TEX_PREFIX + it['name'])
        if it['sprite']:
            expected.add(SPR_ROOT + '/' + it['rel'] + '/' + SPR_PREFIX + it['name'])
    orphans = []
    for entry in lib.list_assets(DEST_ROOT, recursive=True, include_folder=False):
        path = entry.split('.')[0]
        if path not in expected:
            orphans.append(path)
            lib.delete_asset(path)

    unreal.log('=== saving')
    lib.save_directory(DEST_ROOT, only_if_is_dirty=False, recursive=True)

    unreal.log('')
    renamed = [it for it in items if it['raw'] != it['name']]
    unreal.log('================ S1 import report ================')
    unreal.log('textures requested : %d' % len(items))
    unreal.log('textures missing   : %d %s' % (len(missing_tex), missing_tex[:5]))
    unreal.log('sprites built+ok   : %d (expected 448)' % made)
    unreal.log('sprites failed     : %d %s' % (len(failed), failed[:5]))
    unreal.log('names sanitised    : %d %s' % (
        len(renamed), [(it['raw'], it['name']) for it in renamed]))
    unreal.log('orphans pruned     : %d %s' % (len(orphans), orphans[:5]))
    if warn:
        unreal.log_warning('property setters that failed: %s' % warn)

    # Spot-check one part texture and its sprite.
    for it in items:
        if it['name'] == 'Body' and it['group'] == 'Character' and 'tex' in it:
            tex = it['tex']
            unreal.log('  tex Body  %dx%d srgb=%s comp=%s mips=%s' % (
                tex.blueprint_get_size_x(), tex.blueprint_get_size_y(),
                tex.get_editor_property('srgb'),
                tex.get_editor_property('compression_settings'),
                tex.get_editor_property('mip_gen_settings')))
            if 'spr' in it:
                spr = it['spr']
                try:
                    unreal.log('  spr Body  ppu=%s pivot=%s dim=%s' % (
                        spr.get_editor_property('pixels_per_unreal_unit'),
                        spr.get_editor_property('pivot_mode'),
                        spr.get_editor_property('source_dimension')))
                except Exception as exc:
                    unreal.log_warning('  sprite readback failed: %s' % exc)
    unreal.log('=================================================')


main()
