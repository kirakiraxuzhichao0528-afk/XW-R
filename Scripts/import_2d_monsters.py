"""Import Layer Lab's "2D Minimal - Enemy Monster" packs 1 and 2 into XW.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/import_2d_monsters.py" -unattended -nopause

Prerequisite:
  py -3 Scripts/parse_unity_monsters.py   (writes RawAssets/2DMinimal-EnemyMonster_parsed/)

Produces, under /Game/XW/Monsters2D (plan DevDocs/5-Flow/Plans/_Done/低模地图美术.md M-4a):
  Textures/<Species>/<Variant>/T_Mon_*     836 Texture2D
  Sprites/<Species>/<Variant>/SPR_Mon_*    one PaperSprite each
  Rigs/<Species>/DA_Mon_<Variant>          100 UXWCM2DRigAsset, every node's DefaultSprite filled
  Anims/DA_MonAnim_<Species>               34 UXWCM2DAnimSetAsset, five clips each

Texture and sprite settings are the paper doll's (import_2d_charactermaker.py):
no mipmaps, sRGB, uncompressed UI group, translucent unlit sprite material, one
pixel per unreal unit. Rig and clip fields are filled the way import_2d_cm_data.py
and import_2d_cm_anims.py do it. Two track kinds are new with the monsters:
Active (m_IsActive, a step) and Sprite (frame-by-frame sprite swap, the track's
Sprites list holds the frames). The player does not evaluate them yet; that is
written when monsters go on the map (with the monster redo).
"""
import io
import json
import os

import unreal

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT_DIR, 'RawAssets', '2DMinimal-EnemyMonster_parsed')
DEST_ROOT = '/Game/XW/Monsters2D'
TRANSLUCENT_MAT = '/Paper2D/TranslucentUnlitSpriteMaterial'
BATCH = 100
KIND = {'Position': 0, 'Euler': 1, 'Scale': 2, 'ColorAlpha': 3, 'Active': 4, 'Sprite': 5}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def log(msg):
    unreal.log_warning('XW_MON ' + msg)


def load(name):
    path = os.path.join(RAW, name)
    if not os.path.isfile(path):
        raise SystemExit('missing %s -- run Scripts/parse_unity_monsters.py first' % path)
    return json.load(io.open(path, encoding='utf-8'))


def setp(obj, name, value):
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    errors = []
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return
        except Exception as exc:
            errors.append('  %-24s %s' % (n, exc))
    raise RuntimeError('setting %s.%s failed:\n%s' % (type(obj).__name__, name, '\n'.join(errors)))


def getp(obj, name):
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    for n in names:
        try:
            return obj.get_editor_property(n)
        except Exception:
            continue
    raise KeyError('%s has no property %s' % (type(obj).__name__, name))


def split(game_path):
    pkg, name = game_path.rsplit('/', 1)
    return pkg, name


def png_size(path):
    with open(path, 'rb') as fh:
        fh.seek(16)
        head = fh.read(8)
    return int.from_bytes(head[0:4], 'big'), int.from_bytes(head[4:8], 'big')


# ---------------------------------------------------------------- textures and sprites

def import_textures(sprites):
    tasks = []
    for s in sprites:
        pkg, name = split(s['texture'])
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(ROOT_DIR, s['source']))
        t.set_editor_property('destination_path', pkg)
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    for i in range(0, len(tasks), BATCH):
        asset_tools.import_asset_tasks(tasks[i:i + BATCH])
        log('textures %d/%d' % (min(i + BATCH, len(tasks)), len(tasks)))


def configure_texture(tex):
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property('never_stream', True)


def build_sprite(tex, game_path, mat):
    """Same route as import_2d_charactermaker.build_sprite: empty sprite, then SourceTexture (sizes itself)"""
    pkg, name = split(game_path)
    if lib.does_asset_exist(game_path):
        lib.delete_asset(game_path)
    spr = asset_tools.create_asset(name, pkg, unreal.PaperSprite, unreal.PaperSpriteFactory())
    if spr is None:
        return None
    spr.set_editor_property('source_texture', tex)
    spr.set_editor_property('pixels_per_unreal_unit', 1.0)
    if mat is not None:
        spr.set_editor_property('default_material', mat)
    return spr


# ---------------------------------------------------------------- data assets

def get_or_create(game_path, cls):
    existing = unreal.load_asset(game_path)
    if existing is not None:
        return existing
    pkg, name = split(game_path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    return asset_tools.create_asset(name, pkg, cls, factory)


def build_rig(game_path, variant, data, sprite_objs, report):
    rig = get_or_create(game_path, unreal.XWCM2DRigAsset)
    if rig is None:
        report.append('could not create ' + game_path)
        return None
    nodes = []
    for n in variant['nodes']:
        node = unreal.XWCM2DRigNode()
        setp(node, 'name', n['name'])
        setp(node, 'path', n['path'])
        setp(node, 'parent', n['parent'] or 'None')
        setp(node, 'depth', n['depth'])
        setp(node, 'b_has_renderer', n['hasRenderer'])
        setp(node, 'b_active_by_default', n['active'])
        setp(node, 'sorting_order', n['sortingOrder'] or 0)
        loc, scl = n['location'], n['scale']
        setp(node, 'location', unreal.Vector(loc[0], loc[1], loc[2]))
        setp(node, 'scale', unreal.Vector(scl[0], scl[1], scl[2]))
        rot = n.get('rotation') or [0.0, 0.0, 0.0]
        # Keywords on purpose: unreal.Rotator's positional order is (roll, pitch, yaw)
        setp(node, 'rotation', unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        setp(node, 'default_alpha', 1.0 if n['defaultAlpha'] is None else n['defaultAlpha'])
        ds = n.get('defaultSprite')
        if ds:
            obj = sprite_objs.get(ds['sprite'])
            if obj is None:
                report.append('%s: sprite missing %s' % (variant['name'], ds['sprite']))
            else:
                setp(node, 'default_sprite', obj)
        nodes.append(node)
    setp(rig, 'unity_to_uu', data['unityToUU'])
    setp(rig, 'depth_step', data['depthStep'])
    setp(rig, 'nodes', nodes)
    return rig


def make_curve(rows):
    curve = unreal.XWCM2DAnimCurve()
    keys = []
    for t, v, si, so in rows:
        k = unreal.XWCM2DAnimKey()
        setp(k, 'time', float(t))
        setp(k, 'value', float(v))
        setp(k, 'arrive_tangent', float(si))
        setp(k, 'leave_tangent', float(so))
        keys.append(k)
    setp(curve, 'keys', keys)
    return curve


def build_anims(game_path, clips_json, sprite_objs, report):
    asset = get_or_create(game_path, unreal.XWCM2DAnimSetAsset)
    if asset is None:
        report.append('could not create ' + game_path)
        return None
    clips = []
    for c in clips_json:
        clip = unreal.XWCM2DAnimClip()
        setp(clip, 'name', c['name'])
        setp(clip, 'duration', float(c['duration']))
        setp(clip, 'sample_rate', float(c['sampleRate']))
        setp(clip, 'b_loop', bool(c['loop']))
        tracks = []
        for t in c['tracks']:
            track = unreal.XWCM2DAnimTrack()
            setp(track, 'node', t['node'])
            setp(track, 'kind', unreal.XWCM2DTrackKind.cast(KIND[t['kind']]))
            setp(track, 'x', make_curve(t['x']))
            setp(track, 'y', make_curve(t['y']))
            setp(track, 'z', make_curve(t['z']))
            if t.get('sprites'):
                frames = [sprite_objs.get(p) for p in t['sprites']]
                if any(f is None for f in frames):
                    report.append('%s/%s: frame sprite missing' % (game_path, c['name']))
                setp(track, 'sprites', [f for f in frames if f is not None])
            tracks.append(track)
        setp(clip, 'tracks', tracks)
        events = []
        for e in c['events']:
            ev = unreal.XWCM2DAnimEvent()
            setp(ev, 'time', float(e['time']))
            setp(ev, 'name', e['name'] or 'None')
            events.append(ev)
        setp(clip, 'events', events)
        clips.append(clip)
    setp(asset, 'clips', clips)
    return asset


def main():
    monsters = load('monsters.json')
    anims = load('anims.json')
    sprites = load('sprites.json')['sprites']
    report = []
    log('=== %d sprites, %d species' % (len(sprites), len(monsters['species'])))

    import_textures(sprites)
    mat = unreal.load_asset(TRANSLUCENT_MAT)
    sprite_objs = {}
    bad = []
    for s in sprites:
        tex = lib.load_asset(s['texture'])
        if tex is None:
            bad.append(s['texture'] + ' (texture missing)')
            continue
        configure_texture(tex)
        spr = build_sprite(tex, s['sprite'], mat)
        if spr is None:
            bad.append(s['sprite'] + ' (not created)')
            continue
        dim = spr.get_editor_property('source_dimension')
        want = png_size(os.path.join(ROOT_DIR, s['source']))
        if (int(dim.x), int(dim.y)) != want:
            bad.append('%s (dimension %dx%d != png %dx%d)' % (s['sprite'], dim.x, dim.y, want[0], want[1]))
            continue
        sprite_objs[s['sprite']] = spr
    log('sprites ok %d / %d' % (len(sprite_objs), len(sprites)))

    expected = {s['texture'] for s in sprites} | {s['sprite'] for s in sprites}
    for sp, s in monsters['species'].items():
        for v in s['variants']:
            path = '%s/Rigs/%s/DA_Mon_%s' % (DEST_ROOT, sp, v['name'])
            build_rig(path, v, monsters, sprite_objs, report)
            expected.add(path)
        path = '%s/Anims/DA_MonAnim_%s' % (DEST_ROOT, sp)
        build_anims(path, anims['species'][sp], sprite_objs, report)
        expected.add(path)

    orphans = []
    for entry in lib.list_assets(DEST_ROOT, recursive=True, include_folder=False):
        path = entry.split('.')[0]
        if path not in expected:
            orphans.append(path)
            lib.delete_asset(path)

    lib.save_directory(DEST_ROOT, only_if_is_dirty=False, recursive=True)

    # Read back from disk-loaded assets, not the objects built above
    n_rigs = n_nodes = n_default = 0
    for sp, s in monsters['species'].items():
        for v in s['variants']:
            rig = unreal.load_asset('%s/Rigs/%s/DA_Mon_%s' % (DEST_ROOT, sp, v['name']))
            if rig is None:
                continue
            n_rigs += 1
            nodes = getp(rig, 'nodes')
            n_nodes += len(nodes)
            n_default += sum(1 for n in nodes if getp(n, 'default_sprite') is not None)
    n_sets = n_clips = n_tracks = n_frames = 0
    kinds = {}
    for sp in monsters['species']:
        a = unreal.load_asset('%s/Anims/DA_MonAnim_%s' % (DEST_ROOT, sp))
        if a is None:
            continue
        n_sets += 1
        for c in getp(a, 'clips'):
            n_clips += 1
            for t in getp(c, 'tracks'):
                n_tracks += 1
                k = str(getp(t, 'kind'))
                kinds[k] = kinds.get(k, 0) + 1
                n_frames += len(getp(t, 'sprites'))
    want_nodes = sum(len(v['nodes']) for s in monsters['species'].values() for v in s['variants'])
    want_default = sum(1 for s in monsters['species'].values() for v in s['variants'] for n in v['nodes'] if n.get('defaultSprite'))
    want_tracks = sum(len(c['tracks']) for cs in anims['species'].values() for c in cs)
    want_frames = sum(len(t.get('sprites') or []) for cs in anims['species'].values() for c in cs for t in c['tracks'])
    checks = [
        ('sprites built', len(sprite_objs), len(sprites)),
        ('rigs', n_rigs, 100),
        ('rig nodes', n_nodes, want_nodes),
        ('nodes with a default sprite', n_default, want_default),
        ('anim sets', n_sets, 34),
        ('clips', n_clips, 170),
        ('tracks', n_tracks, want_tracks),
        ('sprite frames on swap tracks', n_frames, want_frames),
    ]
    log('================ M-4a import report ================')
    for label, got, want in checks:
        log('  %-30s %6s / %-6s %s' % (label, got, want, 'ok' if got == want else 'MISMATCH'))
    log('  track kinds %s' % kinds)
    log('  orphans pruned %d %s' % (len(orphans), orphans[:5]))
    for b in (bad + report)[:20]:
        log('  NOTE ' + b)
    log('RESULT %s' % ('PASS' if all(g == w for _, g, w in checks) and not bad and not report else 'FAIL'))


main()
