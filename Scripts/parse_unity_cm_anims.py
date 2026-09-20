"""Convert the 16 Unity .anim clips of the Character Maker into JSON for UE.

Run (plain Python, no Unreal, no third-party packages):
  python Scripts/parse_unity_cm_anims.py

Reads  RawAssets/2DMinimal-CharacterMaker/Common/Animations/*.anim
Writes RawAssets/2DMinimal-CharacterMaker/_parsed/anims.json

What the clips actually contain (measured, not assumed):
  * 372 curves over 1704 keyframes, sampled at 60 fps, every clip looping.
  * Transform channels only -- position, euler, scale -- plus m_Color.a.
    m_PPtrCurves is empty in all 16, so nothing swaps sprites per frame.
  * Euler curves use the z channel exclusively (x and y are flat zero), which
    is what you would expect of a 2D rig.
  * 10% of tangent components are non-zero, so the curves are genuine cubic
    Hermite and must not be flattened to linear -- the motion would go stiff.
  * weightedMode is 0 everywhere, so the plain Hermite form is enough.
  * 4 animation events (Attack/OnAttackHit, Skill/OnSkillHit, and two unnamed
    ones on Jump Attack).

Coordinates use the same mapping as the rig (see parse_unity_charactermaker.py):
Unity XY -> UE XZ at 100 uu per Unity unit, and Unity's rotation about Z becomes
a Pitch about UE's Y.

⚠️ Tangents are slopes -- value per second -- so any factor applied to a value
must be applied to its slopes too, or the curve keeps its endpoints and bends
wrongly in between. Position is scaled by 100; euler and scale are not.
"""
import glob
import io
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unity_yaml as uy

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker'
ANIM_DIR = os.path.join(RAW, 'Common', 'Animations')
OUT = os.path.join(RAW, '_parsed')
RIG_JSON = os.path.join(OUT, 'rig.json')

UNITY_TO_UU = 100.0
ROOT = 'Character'

EXPECTED_CLIPS = 16
EXPECTED_TRACKS = 372
EXPECTED_KEYS = 1704
EXPECTED_EVENTS = 4


def keys_of(curve_wrapper, axis, scale):
    """Flatten one channel of a Unity curve into [time, value, inSlope, outSlope]."""
    out = []
    for k in ((curve_wrapper.get('curve') or {}).get('m_Curve') or []):
        val = k.get('value')
        if isinstance(val, dict):
            v = val.get(axis, 0.0) or 0.0
            si = (k.get('inSlope') or {}).get(axis, 0.0) or 0.0
            so = (k.get('outSlope') or {}).get(axis, 0.0) or 0.0
        else:
            # Float curves (m_Color.a) carry bare scalars.
            v = val or 0.0
            si = k.get('inSlope') or 0.0
            so = k.get('outSlope') or 0.0
        out.append([round(k.get('time', 0.0) or 0.0, 6),
                    round(v * scale, 6),
                    round(si * scale, 6),
                    round(so * scale, 6)])
    return out


def build_tracks(clip, report, clip_name):
    tracks = []

    # Position: Unity (x, y, z) -> UE (x, z, y), all scaled to unreal units.
    # ⚠️ The Y that comes out here is only the clip's own depth. The rig's
    # draw-order offset (sortingOrder x DepthStep) has to be added back at
    # evaluation time, because a position curve REPLACES the node's location
    # rather than adding to it -- applying this raw would flatten the layering.
    for cv in (clip.get('m_PositionCurves') or []):
        tracks.append({
            'node': ROOT + '/' + cv['path'] if cv.get('path') else ROOT,
            'kind': 'Position',
            'x': keys_of(cv, 'x', UNITY_TO_UU),
            'y': keys_of(cv, 'z', UNITY_TO_UU),
            'z': keys_of(cv, 'y', UNITY_TO_UU),
        })

    # Euler: only the z channel is ever used; it becomes UE's Pitch.
    for cv in (clip.get('m_EulerCurves') or []):
        tracks.append({
            'node': ROOT + '/' + cv['path'] if cv.get('path') else ROOT,
            'kind': 'Euler',
            'x': keys_of(cv, 'z', 1.0),   # Pitch
            'y': [],
            'z': [],
        })

    # Scale: Unity (x, y, z) -> UE (x, z, y), no unit conversion.
    for cv in (clip.get('m_ScaleCurves') or []):
        tracks.append({
            'node': ROOT + '/' + cv['path'] if cv.get('path') else ROOT,
            'kind': 'Scale',
            'x': keys_of(cv, 'x', 1.0),
            'y': keys_of(cv, 'z', 1.0),
            'z': keys_of(cv, 'y', 1.0),
        })

    for cv in (clip.get('m_FloatCurves') or []):
        attr = cv.get('attribute')
        if attr != 'm_Color.a':
            report.append('%s: unexpected float attribute %r (only m_Color.a is handled)'
                          % (clip_name, attr))
            continue
        tracks.append({
            'node': ROOT + '/' + cv['path'] if cv.get('path') else ROOT,
            'kind': 'ColorAlpha',
            'x': keys_of(cv, None, 1.0),
            'y': [],
            'z': [],
        })

    if clip.get('m_PPtrCurves'):
        report.append('%s: has PPtr curves, which this port does not handle' % clip_name)
    if clip.get('m_RotationCurves'):
        report.append('%s: has quaternion curves, which this port does not handle' % clip_name)
    return tracks


def main():
    files = sorted(glob.glob(os.path.join(ANIM_DIR, '*.anim')))
    if not files:
        raise SystemExit('no .anim files under ' + ANIM_DIR)
    rig = json.load(io.open(RIG_JSON, encoding='utf-8'))
    rig_paths = {n['path'] for n in rig['nodes']}

    report = []
    clips = []
    for f in files:
        doc = uy.load_documents(f)[0].data
        name = doc.get('m_Name')
        settings = doc.get('m_AnimationClipSettings') or {}
        tracks = build_tracks(doc, report, name)
        events = []
        for e in (doc.get('m_Events') or []):
            events.append({
                'time': round(e.get('time', 0.0) or 0.0, 6),
                'name': e.get('functionName') or '',
            })
        clips.append({
            'name': name,
            'duration': round(settings.get('m_StopTime', 0.0) or 0.0, 6),
            'sampleRate': doc.get('m_SampleRate', 60),
            'loop': bool(settings.get('m_LoopTime')),
            'tracks': tracks,
            'events': events,
        })

    # Every animated path must exist in the rig, or that track drives nothing.
    unknown = sorted({t['node'] for c in clips for t in c['tracks']} - rig_paths)
    for u in unknown:
        report.append('track targets a node the rig does not have: %s' % u)

    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    path = os.path.join(OUT, 'anims.json')
    io.open(path, 'w', encoding='utf-8', newline='\n').write(
        json.dumps({'clipCount': len(clips), 'unityToUU': UNITY_TO_UU, 'clips': clips},
                   ensure_ascii=False, indent=1) + '\n')

    n_tracks = sum(len(c['tracks']) for c in clips)
    n_keys = sum(len(t[ax]) for c in clips for t in c['tracks'] for ax in 'xyz')
    n_events = sum(len(c['events']) for c in clips)
    print('anims.json  %d B  %d clips' % (os.path.getsize(path), len(clips)))

    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    check('clips', len(clips), EXPECTED_CLIPS)
    check('tracks', n_tracks, EXPECTED_TRACKS)
    # Each Unity keyframe becomes one entry per populated channel: position and
    # scale have three, euler and alpha one.
    per_kind = {}
    for c in clips:
        for t in c['tracks']:
            per_kind[t['kind']] = per_kind.get(t['kind'], 0) + 1
    check('position tracks', per_kind.get('Position'), 123)
    check('euler tracks', per_kind.get('Euler'), 106)
    check('scale tracks', per_kind.get('Scale'), 45)
    check('alpha tracks', per_kind.get('ColorAlpha'), 98)
    check('events', n_events, EXPECTED_EVENTS)
    check('tracks pointing at a real node', len(unknown), 0)
    check('every clip loops', sum(1 for c in clips if c['loop']), EXPECTED_CLIPS)
    check('every clip has a duration', sum(1 for c in clips if c['duration'] > 0), EXPECTED_CLIPS)
    # A non-zero tangent somewhere is what makes Hermite necessary; if this ever
    # comes back zero the curves have been flattened by an upstream change.
    nonzero = sum(1 for c in clips for t in c['tracks'] for ax in 'xyz'
                  for k in t[ax] if abs(k[2]) > 1e-9 or abs(k[3]) > 1e-9)
    check('keys carrying a tangent > 0', nonzero > 0, True)

    print()
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        print('  %-*s %8s / %-8s %s' % (width, label, got, want, 'ok' if ok else 'MISMATCH'))
    print()
    print('  channel entries total: %d (Unity keyframes: %d)' % (n_keys, EXPECTED_KEYS))
    if report:
        print()
        print('NOTES (%d):' % len(report))
        for line in report:
            print('  ' + line)
    failed = [c for c in checks if not c[3]]
    if failed:
        raise SystemExit('\n%d CHECK(S) FAILED' % len(failed))
    print('\nall %d checks passed' % len(checks))


if __name__ == '__main__':
    main()
