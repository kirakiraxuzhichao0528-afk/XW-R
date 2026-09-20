"""Turn the Unity source of the 2D Minimal Character Maker into JSON for UE.

Run (plain Python, no Unreal, no third-party packages):
  python Scripts/parse_unity_charactermaker.py

Reads, from RawAssets/2DMinimal-CharacterMaker:
  Common/Prefabs/Character.prefab   the 43-node paper doll hierarchy
  Common/Scenes/DemoScene.unity     the part table, already Auto Setup'd
  Common/PresetData/PresetData.asset  ten preset outfits
  _parsed/guid_map.json             guid -> source file, built at import time

Writes, to that same _parsed/ folder:
  rig.json      nodes with UE-space transforms and draw order
  parts.json    18 categories, each part carrying its UE asset paths
  presets.json  the presets, resolved against the part table

Why the part table comes from the scene and not from the C# editor script: the
scene holds the result the pack's author actually produced by running Auto
Setup, in the exact array order PresetData's indices refer to. Re-deriving that
order from PartsManagerEditor.cs would mean reimplementing its Crossbow
body/_Down pairing, its Bow "Line" filtering and its OrdinalIgnoreCase sort, and
any discrepancy shows up only as "the character is wearing the wrong thing".

Coordinates: Unity's XY sprite plane maps to UE's XZ, 1 Unity unit = 100 uu
(PixelsPerUnrealUnit is 1, and the pack authors at 100 pixels per unit). Y
becomes the depth axis, derived from sortingOrder.
"""
import json
import io
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unity_yaml as uy

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker'
OUT = os.path.join(RAW, '_parsed')

PREFAB = os.path.join(RAW, 'Common', 'Prefabs', 'Character.prefab')
SCENE = os.path.join(RAW, 'Common', 'Scenes', 'DemoScene.unity')
PRESETS = os.path.join(RAW, 'Common', 'PresetData', 'PresetData.asset')
GUID_MAP = os.path.join(OUT, 'guid_map.json')

CONTENT = '/Game/XW/CharacterMaker2D'
CONTENT_DIR = r'E:\epic\XW\Content'
UNITY_TO_UU = 100.0
# Each sortingOrder step nudges the layer this far along the depth axis, so the
# translucent sprites keep a stable order even where sort priority ties.
DEPTH_STEP = -0.5

PARTS_TYPE = [
    'Eye', 'Hair', 'Helmet', 'Beard', 'Chest', 'Sword', 'Axe', 'Bow', 'Shield',
    'Wand', 'Staff', 'Spear', 'Blunt', 'Crossbow', 'SubItem', 'Arrow',
    'HelmetHair', 'Skin',
]
COLOR_TARGET = ['Skin', 'Hair', 'Eye', 'Beard']

# From UICategoryConfig in PartsType.cs. Arrow and HelmetHair are deliberately
# absent: they are not chosen by the player, they follow Bow/Crossbow and Helmet.
UI_CATEGORY = {
    'Hair': ['Hair'],
    'Eye': ['Eye'],
    'Beard': ['Beard'],
    'Skin': ['Skin'],
    'Helmet': ['Helmet'],
    'Chest': ['Chest'],
    'HandRight': ['Sword', 'Axe', 'Bow', 'Wand', 'Staff', 'Spear', 'Blunt', 'Crossbow'],
    'HandLeft': ['Shield', 'SubItem'],
}
UI_OF_TYPE = {t: ui for ui, types in UI_CATEGORY.items() for t in types}

# Source subtree -> the folder the import script placed it under.
GROUP_PREFIX = [
    ('Extenstions/Parts Pack Base/Parts/', 'Parts/'),
    ('Extenstions/Parts Pack Base/Character/', 'Character/'),
    ('Extenstions/Parts Pack Base/Thumbnail/', 'Thumbnail/'),
    ('Common/Sprites/', 'Common/'),
]
# Which imported folders got PaperSprites built. Must match the same decision in
# import_2d_charactermaker.py. Common/Other is in the list because it holds
# character art the prefab references directly (Bone, Gravestone, Ghost and the
# stun/defeat eyes), not UI brushes like the rest of Common.
SPRITE_GROUPS = ('Parts/', 'Character/', 'Common/Other/')


def asset_paths(rel):
    """Source path relative to the pack -> (texture path, sprite path or None)."""
    rel = rel.replace('\\', '/')
    for src, dst in GROUP_PREFIX:
        if rel.startswith(src):
            tail = dst + rel[len(src):]
            break
    else:
        return None, None
    folder, fname = tail.rsplit('/', 1)
    # Mirrors the import script: drop the extension, then anything from the
    # first dot (one thumbnail ships as "..._Orange.psd.png").
    stem = os.path.splitext(fname)[0].split('.')[0]
    tex = '%s/Textures/%s/T_CM2D_%s' % (CONTENT, folder, stem)
    spr = None
    if tail.startswith(SPRITE_GROUPS):
        spr = '%s/Sprites/%s/SPR_CM2D_%s' % (CONTENT, folder, stem)
    return tex, spr


def build_rig(guid_map, report):
    docs = uy.load_documents(PREFAB)
    gos = {int(d.file_id): d for d in uy.find(docs, 1)}
    trs = {int(d.file_id): d for d in uy.find(docs, 4)}
    srs = {}
    for d in uy.find(docs, 212):
        srs[d.data['m_GameObject']['fileID']] = d

    roots = [f for f, t in trs.items() if t.data['m_Father']['fileID'] == 0]
    if len(roots) != 1:
        report.append('rig: expected exactly 1 root, found %d' % len(roots))

    nodes = []
    seen = set()

    def walk(fid, parent_path, depth):
        t = trs[fid].data
        go_id = t['m_GameObject']['fileID']
        go = gos[go_id].data
        sr = srs.get(go_id)
        name = go['m_Name']
        # Names are NOT unique: the pack has a grouping node "Bow" holding a
        # sprite node also called "Bow" (same for Crossbow), which Unity allows
        # under different parents. Parent links therefore have to be paths, or
        # "Bow"'s parent reads as "Bow". Sprite node names ARE unique among
        # themselves, so the parts table can keep referring to them by name.
        path = (parent_path + '/' + name) if parent_path else name
        seen.add(fid)

        pos = t['m_LocalPosition']
        scl = t['m_LocalScale']
        rot = t.get('m_LocalRotation') or {}

        # 2D rotation in Unity is about Z (the screen normal). Paper2D puts the
        # sprite in UE's XZ plane, whose normal is -Y, so the same turn is a
        # rotation about Y -- a Pitch. Eight nodes use this and all of them are
        # weapons (Sword/Axe/Blunt/Spear -15, Crossbow/Wand -30, Arrow -90,
        # Bolt -4.3): drop it and every weapon lies flat instead of being held
        # at an angle.
        qz = rot.get('z', 0.0) or 0.0
        qw = rot.get('w', 1.0) or 1.0
        angle_z = math.degrees(2.0 * math.atan2(qz, qw))
        # Taken from the quaternion rather than m_LocalEulerAnglesHint, which is
        # only an editor convenience field; they agree on this prefab.
        hint = t.get('m_LocalEulerAnglesHint') or {}
        if abs(angle_z) > 1e-6 and abs(angle_z - (hint.get('z') or 0.0)) > 0.01:
            report.append('rig: %s euler hint %s disagrees with quaternion %.3f'
                          % (name, hint.get('z'), angle_z))
        order = sr.data.get('m_SortingOrder', 0) if sr else None
        color = sr.data.get('m_Color') if sr else None

        # The sprite the prefab itself puts on this renderer. 19 of the 36
        # renderers have one, and for 13 of those it is the ONLY source of art:
        # Body, Head, Shadow, the Dead group and the stun/defeat eyes are never
        # touched by the parts table, so without this the character builds with
        # no body, no head and no shadow.
        default_sprite = None
        if sr:
            ref = sr.data.get('m_Sprite') or {}
            rel = guid_map.get(ref.get('guid'))
            if rel:
                tex, spr_path = asset_paths(rel)
                default_sprite = {
                    'name': os.path.splitext(os.path.basename(rel))[0].split('.')[0],
                    'texture': tex,
                    'sprite': spr_path,
                }

        nodes.append({
            'name': name,
            'path': path,
            'parent': parent_path,
            'depth': depth,
            'hasRenderer': sr is not None,
            'active': bool(go.get('m_IsActive', 1)),
            'sortingOrder': order,
            # Unity XY -> UE XZ. Y is the depth axis: draw order plus whatever
            # depth the prefab itself used (five nodes -- Ani_Eye and the four
            # expression eyes -- sit at z=+-0.0146 to order themselves against
            # the normal Eye, since they all share sortingOrder 5).
            'location': [
                round(pos['x'] * UNITY_TO_UU, 4),
                round((order or 0) * DEPTH_STEP + pos.get('z', 0.0) * UNITY_TO_UU, 4),
                round(pos['y'] * UNITY_TO_UU, 4),
            ],
            'scale': [scl['x'], scl['z'], scl['y']],
            # UE Rotator (Pitch, Yaw, Roll); only Pitch is ever used here.
            'rotation': [round(angle_z, 4), 0.0, 0.0],
            'defaultAlpha': round(color['a'], 4) if color else None,
            'defaultSprite': default_sprite,
        })
        for c in (t.get('m_Children') or []):
            walk(c['fileID'], path, depth + 1)

    walk(roots[0], None, 0)
    if len(seen) != len(trs):
        report.append('rig: %d of %d transforms unreachable from the root'
                      % (len(trs) - len(seen), len(trs)))
    return nodes, trs, srs, gos


def build_parts(guid_map, pre_sr, pre_go, report):
    docs = uy.load_documents(SCENE)
    managers = [d for d in uy.find(docs, 114)
                if isinstance(d.data, dict) and 'categories' in d.data]
    if len(managers) != 1:
        report.append('parts: expected 1 PartsManager in the scene, found %d'
                      % len(managers))
    scene_sr = {int(d.file_id): d for d in uy.find(docs, 212)}

    def node_of(scene_fid):
        """Scene renderer ref -> prefab node name (the refs are stripped)."""
        d = scene_sr.get(scene_fid)
        if d is None:
            return None
        src = (d.data.get('m_CorrespondingSourceObject') or {}).get('fileID')
        comp = pre_sr.get(src)
        if comp is None:
            return None
        go = pre_go.get(comp.data['m_GameObject']['fileID'])
        return go.data['m_Name'] if go else None

    def resolve(ref):
        g = (ref or {}).get('guid')
        rel = guid_map.get(g)
        if rel is None:
            return None
        tex, spr = asset_paths(rel)
        return {'source': rel, 'name': os.path.splitext(os.path.basename(rel))[0].split('.')[0],
                'texture': tex, 'sprite': spr}

    cats = []
    for c in managers[0].data['categories']:
        tid = c.get('type')
        tname = PARTS_TYPE[tid] if 0 <= tid < len(PARTS_TYPE) else '?%s' % tid

        renderers = []
        for r in (c.get('renderers') or []):
            node = node_of(r['renderer']['fileID'])
            if node is None:
                report.append('parts: %s renderer %s did not resolve to a node'
                              % (tname, r['renderer']['fileID']))
            entries = [resolve(s) for s in (r.get('sprites') or [])]
            unresolved = sum(1 for e in entries if e is None)
            if unresolved:
                report.append('parts: %s/%s has %d unresolved sprite guids'
                              % (tname, node, unresolved))
            renderers.append({'node': node, 'count': len(entries), 'sprites': entries})

        # SpriteCount in PartsCategory.cs: the max across renderers, so a static
        # decoration renderer holding one sprite cannot mask the real count.
        part_count = max([r['count'] for r in renderers] or [0])

        thumbs = [resolve(s) for s in (c.get('thumbnails') or [])]
        thumb_missing = sum(1 for t in thumbs if t is None)

        cats.append({
            'type': tid,
            'typeName': tname,
            'displayName': c.get('displayName'),
            'uiCategory': UI_OF_TYPE.get(tname),
            'canToggle': bool(c.get('canToggle')),
            'canChangeColor': bool(c.get('canChangeColor')),
            # Only meaningful when the category is tintable; otherwise the
            # serialised value is just the enum default (0 = Skin) and reads
            # like a real setting.
            'colorTarget': (COLOR_TARGET[c.get('colorTarget', 0)]
                            if c.get('canChangeColor') else None),
            'isCommon': bool(c.get('isCommon')),
            'partCount': part_count,
            'renderers': renderers,
            'thumbnails': thumbs,
            'thumbnailsMissing': thumb_missing,
        })
    return cats


def build_presets(cats, report):
    docs = uy.load_documents(PRESETS)
    data = docs[0].data
    by_type = {c['type']: c for c in cats}
    out = []
    for pi, item in enumerate(data.get('items') or []):
        parts = []
        for p in (item.get('parts') or []):
            tid = p.get('type')
            idx = p.get('index')
            cat = by_type.get(tid)
            name = None
            used = idx
            clamped = False
            if idx is not None and idx >= 0 and cat is not None:
                # Index addresses the longest renderer's array -- the one the
                # player actually picks from.
                main = max(cat['renderers'], key=lambda r: r['count'], default=None)
                if main and main['sprites']:
                    if idx >= len(main['sprites']):
                        # What PartsManager.ApplySprites does at runtime:
                        #   idx = index < 0 ? 0 : (index < len ? index : 0)
                        # An out-of-range index silently shows part 0 rather
                        # than nothing, so the preset still renders. Preserved
                        # here so the port matches the pack's own behaviour.
                        used = 0
                        clamped = True
                        report.append(
                            'presets: preset %d %s index %d >= count %d'
                            ' -> clamped to 0 (matches PartsManager.cs:532)'
                            % (pi, cat['typeName'], idx, cat['partCount']))
                    entry = main['sprites'][used]
                    name = entry['name'] if entry else None
            parts.append({
                'type': tid,
                'typeName': PARTS_TYPE[tid] if 0 <= tid < len(PARTS_TYPE) else '?',
                'index': idx,
                'usedIndex': used,
                'clamped': clamped,
                'equipped': idx is not None and idx >= 0,
                'resolved': name,
            })
        colors = []
        for c in (item.get('colors') or []):
            col = c.get('color') or {}
            colors.append({
                'target': COLOR_TARGET[c.get('target', 0)],
                'rgba': [col.get('r'), col.get('g'), col.get('b'), col.get('a')],
            })
        out.append({'index': pi, 'parts': parts, 'colors': colors})
    return out


def main():
    for p in (PREFAB, SCENE, PRESETS, GUID_MAP):
        if not os.path.isfile(p):
            raise SystemExit('missing source: ' + p)
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    guid_map = json.load(io.open(GUID_MAP, encoding='utf-8'))

    report = []
    nodes, trs, pre_sr_by_fid, pre_go = build_rig(guid_map, report)
    pre_sr = {int(d.file_id): d for d in
              uy.find(uy.load_documents(PREFAB), 212)}
    pre_go_by_fid = {int(d.file_id): d for d in
                     uy.find(uy.load_documents(PREFAB), 1)}
    cats = build_parts(guid_map, pre_sr, pre_go_by_fid, report)
    presets = build_presets(cats, report)

    def write(name, payload):
        path = os.path.join(OUT, name)
        io.open(path, 'w', encoding='utf-8', newline='\n').write(
            json.dumps(payload, ensure_ascii=False, indent=1) + '\n')
        return os.path.getsize(path)

    n1 = write('rig.json', {'unityToUU': UNITY_TO_UU, 'depthStep': DEPTH_STEP,
                            'nodeCount': len(nodes), 'nodes': nodes})
    n2 = write('parts.json', {'content': CONTENT, 'partsType': PARTS_TYPE,
                              'colorTarget': COLOR_TARGET,
                              'uiCategory': UI_CATEGORY, 'categories': cats})
    n3 = write('presets.json', {'presetCount': len(presets), 'presets': presets})

    print('rig.json     %6d B  %d nodes' % (n1, len(nodes)))
    print('parts.json   %6d B  %d categories, %d parts total'
          % (n2, len(cats), sum(c['partCount'] for c in cats)))
    print('presets.json %6d B  %d presets' % (n3, len(presets)))

    # Positive checks. An empty issue list only means nothing tripped a report()
    # call; these assert what the output must actually contain, so "no issues"
    # cannot come from a loop that never ran.
    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    check('rig nodes', len(nodes), 43)
    check('rig nodes with renderer', sum(1 for n in nodes if n['hasRenderer']), 36)
    check('rig nodes with a parent', sum(1 for n in nodes if n['parent']), 42)
    check('rig paths unique', len({n['path'] for n in nodes}), 43)
    # The parts table addresses renderers by bare name, so those must not collide
    # even though grouping nodes do (Bow, Crossbow).
    sprite_names = [n['name'] for n in nodes if n['hasRenderer']]
    check('sprite node names unique', len(set(sprite_names)), len(sprite_names))
    rotated = [n for n in nodes if abs(n['rotation'][0]) > 1e-6]
    check('nodes carrying a rotation', len(rotated), 8)
    sword = next((n for n in nodes if n['name'] == 'Sword'), None)
    check('Sword pitch', round(sword['rotation'][0], 1) if sword else None, -15.0)
    arrow = next((n for n in nodes if n['name'] == 'Arrow'), None)
    check('Arrow pitch', round(arrow['rotation'][0], 1) if arrow else None, -90.0)
    with_default = [n for n in nodes if n.get('defaultSprite')]
    check('nodes with a prefab default sprite', len(with_default), 19)
    check('those defaults all have a PaperSprite',
          sum(1 for n in with_default if n['defaultSprite']['sprite']), 19)
    # Every sprite node must end up with art from somewhere: either the parts
    # table addresses it, or the prefab gave it a default.
    covered = {n['name'] for n in with_default} | {
        r['node'] for c in cats for r in c['renderers'] if r['sprites']}
    check('sprite nodes that get art', len(set(sprite_names) & covered), 36)
    ref_nodes = {r['node'] for c in cats for r in c['renderers']}
    check('parts refs all resolve to a sprite node',
          ref_nodes.issubset(set(sprite_names)), True)
    check('categories', len(cats), 18)
    check('distinct part types', len({c['type'] for c in cats}), 18)
    check('parts total', sum(c['partCount'] for c in cats), 426)
    check('sprite refs resolved',
          sum(1 for c in cats for r in c['renderers'] for s in r['sprites'] if s),
          450)
    check('renderers mapped to a node',
          sum(1 for c in cats for r in c['renderers'] if r['node']),
          sum(len(c['renderers']) for c in cats))

    # The asset paths above are assembled from a naming rule, not looked up, so
    # a rule that drifts from the import script would produce plausible strings
    # pointing at nothing. Check them against the .uasset files on disk.
    refs = set()
    for c in cats:
        for r in c['renderers']:
            for s in r['sprites']:
                if s:
                    refs.add(s['sprite'])
                    refs.add(s['texture'])
        for t in c['thumbnails']:
            if t:
                refs.add(t['texture'])
    refs.discard(None)
    dangling = sorted(p for p in refs if not asset_on_disk(p))
    check('asset paths that exist', len(refs) - len(dangling), len(refs))
    if dangling:
        report.append('parts: %d asset paths point at nothing, e.g. %s'
                      % (len(dangling), dangling[:3]))
    check('presets', len(presets), 10)
    check('preset part rows', sum(len(p['parts']) for p in presets), 180)
    check('preset colour rows', sum(len(p['colors']) for p in presets), 40)
    # Every equipped, non-clamped row must name a real part.
    bad = sum(1 for p in presets for q in p['parts']
              if q['equipped'] and not q['clamped'] and q['resolved'] is None
              and by_type_count(cats, q['type']) > 0)
    check('equipped rows that resolved', bad, 0)

    print()
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        print('  %-*s %6s / %-6s %s' % (width, label, got, want, 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]

    print()
    if report:
        print('NOTES (%d):' % len(report))
        for line in report:
            print('  ' + line)
    if failed:
        raise SystemExit('\n%d CHECK(S) FAILED' % len(failed))
    print('all %d checks passed' % len(checks))


def asset_on_disk(game_path):
    """/Game/X/Y -> <project>/Content/X/Y.uasset"""
    if not game_path or not game_path.startswith('/Game/'):
        return False
    rel = game_path[len('/Game/'):].replace('/', os.sep)
    return os.path.isfile(os.path.join(CONTENT_DIR, rel + '.uasset'))


def by_type_count(cats, tid):
    for c in cats:
        if c['type'] == tid:
            return c['partCount']
    return 0


if __name__ == '__main__':
    main()
