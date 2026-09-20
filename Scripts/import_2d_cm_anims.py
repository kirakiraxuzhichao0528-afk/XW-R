"""Fill DA_CM2D_Anims from the JSON produced by the animation parser.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/import_2d_cm_anims.py"

Prerequisite:
  python Scripts/parse_unity_cm_anims.py

Produces /Game/XW/CharacterMaker2D/Data/DA_CM2D_Anims -- one UXWCM2DAnimSetAsset
holding all 16 clips, because the source Animator drives them as 16 states of a
single controller with no transitions between them.

Unlike the part tables this is a DataAsset, so it is filled property by property
rather than through DataTable JSON. That is fine here: the payload is numbers,
not asset references, so nothing gets loaded as a side effect.
"""
import io
import json
import os

import unreal

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker\_parsed'
DEST = '/Game/XW/CharacterMaker2D/Data'
ANIM_ASSET = 'DA_CM2D_Anims'

KIND = {'Position': 0, 'Euler': 1, 'Scale': 2, 'ColorAlpha': 3}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def setp(obj, name, value):
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    errors = []
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return
        except Exception as exc:
            errors.append('  %-22s %s' % (n, exc))
    raise RuntimeError('setting %s.%s failed:\n%s'
                       % (type(obj).__name__, name, '\n'.join(errors)))


def getp(obj, name):
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    for n in names:
        try:
            return obj.get_editor_property(n)
        except Exception:
            continue
    raise KeyError('%s has no property %s' % (type(obj).__name__, name))


def make_curve(rows):
    curve = unreal.XWCM2DAnimCurve()
    keys = []
    for t, v, si, so in rows:
        k = unreal.XWCM2DAnimKey()
        setp(k, 'time', float(t))
        setp(k, 'value', float(v))
        # Named arrive/leave rather than in/out: UE's Python binding strips a
        # leading "In" as if it were an argument prefix, so an InSlope field
        # would arrive here as 'slope' while OutSlope stayed 'out_slope'.
        setp(k, 'arrive_tangent', float(si))
        setp(k, 'leave_tangent', float(so))
        keys.append(k)
    setp(curve, 'keys', keys)
    return curve


def main():
    unreal.log('========== CM2D anim import ==========')
    path = os.path.join(RAW, 'anims.json')
    if not os.path.isfile(path):
        raise SystemExit('missing %s -- run parse_unity_cm_anims.py first' % path)
    data = json.load(io.open(path, encoding='utf-8'))

    report = []
    full = DEST + '/' + ANIM_ASSET
    asset = unreal.load_asset(full)
    if asset is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.XWCM2DAnimSetAsset)
        asset = asset_tools.create_asset(ANIM_ASSET, DEST, unreal.XWCM2DAnimSetAsset, factory)
    if asset is None:
        raise SystemExit('could not create ' + full)

    clips = []
    for c in data['clips']:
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
    unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)

    # Read back off the saved asset.
    back = unreal.load_asset(full)
    got_clips = getp(back, 'clips') if back else []
    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    check('clips', len(got_clips), 16)
    n_tracks = 0
    n_keys = 0
    idle_pos = None
    for c in got_clips:
        tracks = getp(c, 'tracks')
        n_tracks += len(tracks)
        for t in tracks:
            for ax in ('x', 'y', 'z'):
                n_keys += len(getp(getp(t, ax), 'keys'))
        if str(getp(c, 'name')) == 'Idle':
            idle_pos = [t for t in tracks
                        if getp(t, 'kind') == unreal.XWCM2DTrackKind.POSITION]
    check('tracks', n_tracks, 372)
    check('channel entries', n_keys, 3536)
    check('events', sum(len(getp(c, 'events')) for c in got_clips), 4)
    check('Idle position tracks', len(idle_pos) if idle_pos is not None else None, 4)

    # A tangent must survive the round trip, otherwise the curves are linear.
    nonzero = 0
    for c in got_clips:
        for t in getp(c, 'tracks'):
            for ax in ('x', 'y', 'z'):
                for k in getp(getp(t, ax), 'keys'):
                    if abs(getp(k, 'arrive_tangent')) > 1e-9 or abs(getp(k, 'leave_tangent')) > 1e-9:
                        nonzero += 1
    check('keys with a tangent', nonzero > 0, True)
    unreal.log('  (keys carrying a non-zero tangent: %d)' % nonzero)

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %8s / %-8s %s' % (width, label, got, want, 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]
    if report:
        unreal.log('')
        for line in report:
            unreal.log('  ' + line)
    unreal.log('')
    if failed:
        unreal.log_warning('ANIM IMPORT: %d of %d FAILED' % (len(failed), len(checks)))
    else:
        unreal.log('ANIM IMPORT: all %d checks passed' % len(checks))
    unreal.log('======================================')


main()
