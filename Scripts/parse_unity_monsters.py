"""Turn Layer Lab's "2D Minimal - Enemy Monster" packs 1 and 2 into JSON for UE.

Run (plain Python, no Unreal, no third-party packages):
  py -3 Scripts/parse_unity_monsters.py

Reads RawAssets/2DMinimal-EnemyMonster1 and RawAssets/2DMinimal-EnemyMonster2
(each unpacked from the .unitypackage in RawAssets/_packages/, which keeps the
pack's own Assets/... layout). Per pack:
  EnemyMonster N/Prefabs/<Species>/<Variant>.prefab    one rig per variant
  EnemyMonster N/Animations/<Species>/<Species>_<Clip>.anim   five clips per species
  every *.meta                                         guid -> file

Writes RawAssets/2DMinimal-EnemyMonster_parsed/:
  monsters.json   species -> variants, each variant a rig in the same node shape
                  as the paper doll's rig.json (parse_unity_charactermaker.py)
  anims.json      species -> clips, tracks in the same shape as the paper doll's
                  anims.json (parse_unity_cm_anims.py)
  sprites.json    every PNG the rigs use: source file + UE texture / sprite path

Plan: DevDocs/5-Flow/Plans/_Done/低模地图美术.md M-4a.

Same coordinate mapping as the paper doll: Unity XY -> UE XZ, 100 uu per Unity
unit, Unity's rotation about Z becomes a Pitch about UE's Y, and sortingOrder x
DepthStep goes into Location.Y. One difference: the paper doll has one rig, here
each variant has its own. The root node is renamed to "Monster" in every rig and
every track, so the clips of a species drive all its variants (the pack's root is
named after the variant, e.g. Wolf_Gray / Wolf_Demon, while the clip paths start
below it).
"""
import glob
import io
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unity_yaml as uy
from parse_unity_cm_anims import build_tracks

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT_DIR, 'RawAssets')
PACKS = [
    (1, os.path.join(RAW, '2DMinimal-EnemyMonster1', 'Assets', 'Layer Lab', '2D Minimal-EnemyMonster', 'EnemyMonster 1')),
    (2, os.path.join(RAW, '2DMinimal-EnemyMonster2', 'Assets', 'Layer Lab', '2D Minimal-EnemyMonster', 'EnemyMonster 2')),
]
OUT = os.path.join(RAW, '2DMinimal-EnemyMonster_parsed')

CONTENT = '/Game/XW/Monsters2D'
CONTENT_DIR = os.path.join(ROOT_DIR, 'Content')
UNITY_TO_UU = 100.0
DEPTH_STEP = -0.5
ROOT = 'Monster'
CLIPS = ('Idle', 'Walk', 'Attack', 'Hit', 'Dead')


def step_keys(cv):
    """m_IsActive keys -> [time, 0 / 1, 0, 0]; Unity stores the slopes as Infinity (a step), so they are dropped"""
    return [[round(k.get('time', 0.0) or 0.0, 6), 1.0 if (k.get('value') or 0) >= 0.5 else 0.0, 0.0, 0.0]
            for k in ((cv.get('curve') or {}).get('m_Curve') or [])]


def guid_map_of(pack_dir):
    """guid -> absolute path, from every .meta under the pack (and the shared _Common next to it)."""
    out = {}
    for base in (pack_dir, os.path.join(os.path.dirname(pack_dir), '_Common')):
        for meta in glob.glob(os.path.join(base, '**', '*.meta'), recursive=True):
            with io.open(meta, encoding='utf-8', errors='replace') as f:
                for line in f:
                    if line.startswith('guid:'):
                        out[line.split(':', 1)[1].strip()] = meta[:-len('.meta')]
                        break
    return out


def asset_names(png, pack_dir):
    """Source PNG -> (folder under Textures/ and Sprites/, asset stem).

    ResourcesData/Sprites/Wolf/Wolf_Demon/Arm.png -> ('Wolf/Wolf_Demon', 'Wolf_Demon_Arm');
    a sprite shared by the species (Wolf/Shadow.png) -> ('Wolf', 'Wolf_Shadow').
    """
    sprites_root = os.path.join(pack_dir, 'ResourcesData', 'Sprites')
    rel = os.path.relpath(png, sprites_root).replace('\\', '/')
    if rel.startswith('..'):
        rel = 'Common/' + os.path.basename(png)
    parts = rel.split('/')
    folder = '/'.join(parts[:-1])
    stem = os.path.splitext(parts[-1])[0].split('.')[0].replace(' ', '_')
    owner = parts[-2] if len(parts) >= 2 else 'Common'
    # The variant folder already starts with the species name; a file directly
    # under the species folder gets the species name in front.
    name = owner + '_' + stem
    return folder, name


def build_rig(prefab, guid_map, pack_dir, sprites, report):
    docs = uy.load_documents(prefab)
    gos = {int(d.file_id): d for d in uy.find(docs, 1)}
    trs = {int(d.file_id): d for d in uy.find(docs, 4)}
    srs = {d.data['m_GameObject']['fileID']: d for d in uy.find(docs, 212)}
    roots = [f for f, t in trs.items() if t.data['m_Father']['fileID'] == 0]
    if len(roots) != 1:
        report.append('%s: expected 1 root, found %d' % (os.path.basename(prefab), len(roots)))
    nodes = []
    seen = set()

    def walk(fid, parent_path, depth):
        t = trs[fid].data
        go_id = t['m_GameObject']['fileID']
        go = gos[go_id].data
        sr = srs.get(go_id)
        name = ROOT if parent_path is None else go['m_Name']
        path = (parent_path + '/' + name) if parent_path else name
        seen.add(fid)
        pos = t['m_LocalPosition']
        scl = t['m_LocalScale']
        rot = t.get('m_LocalRotation') or {}
        angle_z = math.degrees(2.0 * math.atan2(rot.get('z', 0.0) or 0.0, rot.get('w', 1.0) or 1.0))
        if abs(rot.get('x', 0.0) or 0.0) > 1e-6 or abs(rot.get('y', 0.0) or 0.0) > 1e-6:
            report.append('%s: %s rotates out of the sprite plane' % (os.path.basename(prefab), path))
        order = sr.data.get('m_SortingOrder', 0) if sr else None
        color = sr.data.get('m_Color') if sr else None
        if color and any(abs((color.get(c) or 0.0) - 1.0) > 1e-3 for c in 'rgb'):
            report.append('%s: %s tints its sprite rgb %s (only alpha is ported)'
                          % (os.path.basename(prefab), path, [color.get(c) for c in 'rgb']))
        if sr and (sr.data.get('m_FlipX') or sr.data.get('m_FlipY')):
            report.append('%s: %s flips its sprite (not ported)' % (os.path.basename(prefab), path))
        default_sprite = None
        if sr:
            g = (sr.data.get('m_Sprite') or {}).get('guid')
            png = guid_map.get(g)
            if png and png.lower().endswith('.png'):
                folder, stem = asset_names(png, pack_dir)
                tex = '%s/Textures/%s/T_Mon_%s' % (CONTENT, folder, stem)
                spr = '%s/Sprites/%s/SPR_Mon_%s' % (CONTENT, folder, stem)
                prev = sprites.get(spr)
                if prev and prev['source'] != png:
                    report.append('sprite name collision: %s from %s and %s' % (spr, prev['source'], png))
                sprites[spr] = {'source': png, 'texture': tex, 'sprite': spr}
                default_sprite = {'name': stem, 'texture': tex, 'sprite': spr}
            elif g:
                report.append('%s: %s sprite guid %s not found' % (os.path.basename(prefab), path, g))
        nodes.append({
            'name': name,
            'path': path,
            'parent': parent_path,
            'depth': depth,
            'hasRenderer': sr is not None,
            'active': bool(go.get('m_IsActive', 1)),
            'sortingOrder': order,
            'location': [
                round(pos['x'] * UNITY_TO_UU, 4),
                round((order or 0) * DEPTH_STEP + (pos.get('z', 0.0) or 0.0) * UNITY_TO_UU, 4),
                round(pos['y'] * UNITY_TO_UU, 4),
            ],
            'scale': [scl['x'], scl['z'], scl['y']],
            'rotation': [round(angle_z, 4), 0.0, 0.0],
            'defaultAlpha': round(color['a'], 4) if color else None,
            'defaultSprite': default_sprite,
        })
        for c in (t.get('m_Children') or []):
            walk(c['fileID'], path, depth + 1)

    walk(roots[0], None, 0)
    if len(seen) != len(trs):
        report.append('%s: %d transforms unreachable' % (os.path.basename(prefab), len(trs) - len(seen)))
    return gos[trs[roots[0]].data['m_GameObject']['fileID']].data['m_Name'], nodes


def main():
    report = []
    sprites = {}
    species = {}
    anims = {}
    for pack, pack_dir in PACKS:
        if not os.path.isdir(pack_dir):
            raise SystemExit('missing pack: ' + pack_dir + ' (unpack RawAssets/_packages/*.unitypackage first)')
        guid_map = guid_map_of(pack_dir)

        def register(png, pack_dir=pack_dir):
            folder, stem = asset_names(png, pack_dir)
            tex = '%s/Textures/%s/T_Mon_%s' % (CONTENT, folder, stem)
            spr = '%s/Sprites/%s/SPR_Mon_%s' % (CONTENT, folder, stem)
            prev = sprites.get(spr)
            if prev and prev['source'] != png:
                report.append('sprite name collision: %s from %s and %s' % (spr, prev['source'], png))
            sprites[spr] = {'source': png, 'texture': tex, 'sprite': spr}
            return spr
        for sp_dir in sorted(glob.glob(os.path.join(pack_dir, 'Prefabs', '*'))):
            sp = os.path.basename(sp_dir)
            if sp in species:
                report.append('species %s appears in both packs' % sp)
            variants = []
            for prefab in sorted(glob.glob(os.path.join(sp_dir, '*.prefab'))):
                root_name, nodes = build_rig(prefab, guid_map, pack_dir, sprites, report)
                variants.append({'name': os.path.splitext(os.path.basename(prefab))[0],
                                 'rootName': root_name, 'nodeCount': len(nodes), 'nodes': nodes})
            species[sp] = {'pack': pack, 'variants': variants}

            clips = []
            for f in sorted(glob.glob(os.path.join(pack_dir, 'Animations', sp, '*.anim'))):
                doc = uy.load_documents(f)[0].data
                name = doc.get('m_Name')
                settings = doc.get('m_AnimationClipSettings') or {}
                # m_IsActive (switching a part on / off: hit flashes, attack effects,
                # the Dead pieces) is something the paper doll's clips never do, so
                # build_tracks does not know it; it becomes an 'Active' track here
                # (a step curve, 1 = shown, 0 = hidden)
                floats = doc.get('m_FloatCurves') or []
                active = [cv for cv in floats if cv.get('attribute') == 'm_IsActive']
                doc['m_FloatCurves'] = [cv for cv in floats if cv.get('attribute') != 'm_IsActive']
                # m_PPtrCurves swap the sprite frame by frame (the flames of
                # Lizard / Snake / Bud / Walker); a 'Sprite' track keeps the frames'
                # sprite paths in 'sprites' and keys [time, frame index, 0, 0]
                swaps = doc.get('m_PPtrCurves') or []
                doc['m_PPtrCurves'] = []
                tracks = build_tracks(doc, report, name)
                for cv in swaps:
                    if cv.get('attribute') != 'm_Sprite':
                        report.append('%s: PPtr curve on %r not handled' % (name, cv.get('attribute')))
                        continue
                    frames, keys = [], []
                    for k in cv.get('curve') or []:
                        png = guid_map.get(((k.get('value') or {}).get('guid')))
                        if not png:
                            report.append('%s: sprite frame guid not found' % name)
                            continue
                        spr = register(png)
                        if spr not in frames:
                            frames.append(spr)
                        keys.append([round(k.get('time', 0.0) or 0.0, 6), float(frames.index(spr)), 0.0, 0.0])
                    tracks.append({'node': 'Character/' + cv['path'] if cv.get('path') else 'Character',
                                   'kind': 'Sprite', 'x': keys, 'y': [], 'z': [], 'sprites': frames})
                for cv in active:
                    tracks.append({'node': 'Character/' + cv['path'] if cv.get('path') else 'Character',
                                   'kind': 'Active', 'x': step_keys(cv), 'y': [], 'z': []})
                for t in tracks:   # build_tracks prefixes the paper doll's root
                    t['node'] = ROOT + t['node'][len('Character'):]
                clips.append({
                    'name': name[len(sp) + 1:] if name.lower().startswith(sp.lower() + '_') else name,
                    'sourceName': name,
                    'duration': round(settings.get('m_StopTime', 0.0) or 0.0, 6),
                    'sampleRate': doc.get('m_SampleRate', 60),
                    'loop': bool(settings.get('m_LoopTime')),
                    'tracks': tracks,
                    'events': [{'time': round(e.get('time', 0.0) or 0.0, 6), 'name': e.get('functionName') or ''}
                               for e in (doc.get('m_Events') or [])],
                })
            anims[sp] = clips

    os.makedirs(OUT, exist_ok=True)

    def write(name, payload):
        path = os.path.join(OUT, name)
        io.open(path, 'w', encoding='utf-8', newline='\n').write(json.dumps(payload, ensure_ascii=False, indent=1) + '\n')
        return os.path.getsize(path)

    rel = lambda p: os.path.relpath(p, ROOT_DIR).replace('\\', '/')
    sprite_list = sorted(({'source': rel(v['source']), 'texture': v['texture'], 'sprite': v['sprite']}
                          for v in sprites.values()), key=lambda s: s['sprite'])
    n1 = write('monsters.json', {'content': CONTENT, 'unityToUU': UNITY_TO_UU, 'depthStep': DEPTH_STEP,
                                 'root': ROOT, 'species': species})
    n2 = write('anims.json', {'unityToUU': UNITY_TO_UU, 'species': anims})
    n3 = write('sprites.json', {'content': CONTENT, 'sprites': sprite_list})
    n_var = sum(len(s['variants']) for s in species.values())
    print('monsters.json %8d B  %d species, %d variants' % (n1, len(species), n_var))
    print('anims.json    %8d B  %d clips' % (n2, sum(len(c) for c in anims.values())))
    print('sprites.json  %8d B  %d sprites' % (n3, len(sprite_list)))

    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    check('species', len(species), 34)
    check('variants', n_var, 100)
    check('species with 5 clips', sum(1 for c in anims.values() if len(c) == 5), 34)
    check('clip names', sum(1 for c in anims.values() if sorted(x['name'] for x in c) == sorted(CLIPS)), 34)
    # Variants of a species share one clip set. 12 species have variants with
    # extra parts (a tail, wings, a flame); the clips animate the union, and a
    # track whose node a variant lacks simply drives nothing on it.
    extra = 0
    for sp, s in species.items():
        trees = [set(n['path'] for n in v['nodes']) for v in s['variants']]
        extra += set.union(*trees) != set.intersection(*trees)
    check('species whose variants add parts', extra, 11)
    unknown = 0
    for sp, clips in anims.items():
        paths = {n['path'] for v in species[sp]['variants'] for n in v['nodes']}
        for c in clips:
            for t in c['tracks']:
                if t['node'] not in paths:
                    unknown += 1
                    report.append('%s/%s: track targets missing node %s' % (sp, c['name'], t['node']))
    check('tracks pointing at a real node', unknown, 0)
    kinds = {}
    for c in anims.values():
        for x in c:
            for t in x['tracks']:
                kinds[t['kind']] = kinds.get(t['kind'], 0) + 1
    print('  track kinds: %s' % kinds)
    check('active tracks', kinds.get('Active'), 599)
    check('sprite swap tracks', kinds.get('Sprite'), 20)
    renderers = [n for s in species.values() for v in s['variants'] for n in v['nodes'] if n['hasRenderer']]
    check('renderers that got a sprite', sum(1 for n in renderers if n['defaultSprite']), len(renderers))
    check('sprite sources on disk', sum(1 for s in sprite_list if os.path.isfile(os.path.join(ROOT_DIR, s['source']))), len(sprite_list))
    check('one root per rig', sum(1 for s in species.values() for v in s['variants'] if v['nodes'][0]['path'] == ROOT), n_var)

    print()
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        print('  %-*s %6s / %-6s %s' % (width, label, got, want, 'ok' if ok else 'MISMATCH'))
    if report:
        print('\nNOTES (%d):' % len(report))
        for line in report[:40]:
            print('  ' + line)
        if len(report) > 40:
            print('  ... %d more' % (len(report) - 40))
    failed = [c for c in checks if not c[3]]
    if failed:
        raise SystemExit('\n%d CHECK(S) FAILED' % len(failed))
    print('\nall %d checks passed' % len(checks))


if __name__ == '__main__':
    main()
