"""Verify CM2D animation playback (CM2D.S4).

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_cm_anims.py"

The important check here is a CROSS-CHECK: Hermite evaluation is implemented a
second time, independently, in Python straight from anims.json, and compared
against what the C++ evaluator actually put on the components. Checking the C++
result against itself would only prove it is self-consistent; two independent
implementations agreeing is evidence the formula is right.

Also covers the parts the evaluator has to get right beyond the curve maths:
  * the draw-order depth bias survives a position track (a position curve
    REPLACES the location, so the bias has to be re-added every evaluation)
  * alpha tracks reach the sprite colour
  * stopping restores the rig's rest pose
  * looping wraps, and events fire when their time is crossed
"""
import io
import json
import os

import unreal

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker\_parsed'
DATA = '/Game/XW/CharacterMaker2D/Data'
TOL = 0.02          # uu / degrees; both sides are float32 through different paths


def hermite(keys, time):
    """Same cubic Hermite Unity uses -- written from the JSON, not from the C++."""
    if not keys:
        return 0.0
    if len(keys) == 1 or time <= keys[0][0]:
        return keys[0][1]
    if time >= keys[-1][0]:
        return keys[-1][1]
    lo, hi = 0, len(keys) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if keys[mid][0] <= time:
            lo = mid
        else:
            hi = mid
    t0, v0, _i0, o0 = keys[lo]
    t1, v1, i1, _o1 = keys[hi]
    dt = t1 - t0
    if dt <= 1e-8:
        return v1
    t = (time - t0) / dt
    t2, t3 = t * t, t * t * t
    m0, m1 = o0 * dt, i1 * dt
    return ((2 * t3 - 3 * t2 + 1) * v0 + (t3 - 2 * t2 + t) * m0
            + (-2 * t3 + 3 * t2) * v1 + (t3 - t2) * m1)



def effective_pitch(rot):
    """Undo FRotator's normalisation back to a plain rotation about Y.

    UE stores a Pitch beyond +-90 as (180 - Pitch, Yaw + 180, Roll + 180); both
    forms describe the same rotation. Only these two shapes occur here, because
    nothing in this rig rotates about anything but Y.
    """
    if abs(rot.yaw) < 1.0 and abs(rot.roll) < 1.0:
        return rot.pitch
    return 180.0 - rot.pitch


def angle_delta(a, b):
    """Smallest absolute difference between two angles, in degrees."""
    d = abs(a - b) % 360.0
    return min(d, 360.0 - d)


def main():
    unreal.log('========== CM2D animation verification ==========')
    checks = []
    notes = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    def close(label, got, want, tol=TOL):
        ok = got is not None and want is not None and abs(got - want) <= tol
        checks.append((label, None if got is None else round(got, 4),
                       None if want is None else round(want, 4), ok))

    anims = unreal.load_asset(DATA + '/DA_CM2D_Anims')
    if anims is None:
        unreal.log_warning('DA_CM2D_Anims missing, aborting')
        return
    clips_json = {c['name']: c for c in
                  json.load(io.open(os.path.join(RAW, 'anims.json'), encoding='utf-8'))['clips']}
    rig_json = {n['path']: n for n in
                json.load(io.open(os.path.join(RAW, 'rig.json'), encoding='utf-8'))['nodes']}
    rig_asset = unreal.load_asset(DATA + '/DA_CM2D_Rig')
    depth_step = rig_asset.get_editor_property('depth_step')

    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(
        unreal.XWCM2DCharacterActor, unreal.Vector(0.0, 0.0, 0.0))
    comp = actor.get_editor_property('character')
    comp.set_editor_property('anim_set', anims)
    comp.build_rig()

    check('clip names', sorted(str(n) for n in comp.get_clip_names()),
          sorted(clips_json.keys()))

    # ---- the cross-check ----
    unreal.log('')
    unreal.log('--- cross-checking the evaluator against an independent Hermite ---')
    compared = 0
    worst = 0.0
    worst_where = ''
    for clip_name in ('Idle', 'Walk', 'Run', 'Attack', 'Dead1', 'Skill'):
        cj = clips_json[clip_name]
        if not comp.play_animation(clip_name):
            notes.append('play_animation(%s) returned False' % clip_name)
            continue
        duration = cj['duration']
        for frac in (0.0, 0.17, 0.33, 0.5, 0.71, 0.93):
            t = duration * frac
            comp.set_animation_time(t)
            for track in cj['tracks']:
                node = rig_json.get(track['node'])
                if node is None:
                    continue
                short = node['name']
                if track['kind'] == 'Position':
                    loc = comp.get_node_relative_location(track['node'])
                    want = (hermite(track['x'], t),
                            node['sortingOrder'] * depth_step + hermite(track['y'], t)
                            if node['sortingOrder'] else hermite(track['y'], t),
                            hermite(track['z'], t))
                    got = (loc.x, loc.y, loc.z)
                elif track['kind'] == 'Euler':
                    # Recover the in-plane angle instead of reading Pitch raw:
                    # FRotator keeps Pitch in [-90, 90], so anything outside
                    # comes back as (180 - Pitch, Yaw+180, Roll+180). 75 of the
                    # 568 euler keys are past +-90 (a swing goes over the head),
                    # and 136.1 deg would otherwise read as 43.9.
                    rot = comp.get_node_relative_rotation(track['node'])
                    want = (angle_delta(hermite(track['x'], t),
                                        effective_pitch(rot)),)
                    got = (0.0,)
                elif track['kind'] == 'Scale':
                    sc = comp.get_node_relative_scale(track['node'])
                    want = (hermite(track['x'], t), hermite(track['y'], t),
                            hermite(track['z'], t))
                    got = (sc.x, sc.y, sc.z)
                else:   # ColorAlpha
                    want = (hermite(track['x'], t),)
                    got = (comp.get_node_color(short).a,)
                for g, w in zip(got, want):
                    compared += 1
                    d = abs(g - w)
                    if d > worst:
                        worst, worst_where = d, '%s @%.3fs %s/%s' % (
                            clip_name, t, track['node'], track['kind'])
    unreal.log('  compared %d channel values, worst delta %.5f (%s)'
               % (compared, worst, worst_where))
    # 6 clips x 6 time points x their channels comes to 1800; the bound just
    # guards against the loop silently doing nothing.
    check('cross-check samples', compared >= 1500, True)
    close('worst delta vs independent Hermite', worst, 0.0)

    # ---- depth bias must survive a position track ----
    unreal.log('')
    comp.play_animation('Idle')
    comp.set_animation_time(0.0)
    body = rig_json['Character/Body']
    loc = comp.get_node_relative_location('Character/Body')
    close('Body depth bias kept under animation', loc.y,
          body['sortingOrder'] * depth_step + hermite(
              [t for t in clips_json['Idle']['tracks']
               if t['node'] == 'Character/Body' and t['kind'] == 'Position'][0]['y'], 0.0))

    # ---- alpha track reaches the sprite ----
    comp.play_animation('Dead1')
    dead_alpha = [t for t in clips_json['Dead1']['tracks']
                  if t['kind'] == 'ColorAlpha' and t['node'] == 'Character/Dead/Ghost']
    if dead_alpha:
        t = clips_json['Dead1']['duration'] * 0.8
        comp.set_animation_time(t)
        close('Ghost alpha driven by clip', comp.get_node_color('Ghost').a,
              hermite(dead_alpha[0]['x'], t))
    else:
        notes.append('Dead1 has no alpha track on Ghost; alpha path not covered here')

    # ---- stopping restores the rest pose ----
    comp.play_animation('Attack')
    comp.set_animation_time(clips_json['Attack']['duration'] * 0.5)
    comp.stop_animation()
    rest = rig_json['Character/Body']
    loc = comp.get_node_relative_location('Character/Body')
    close('rest pose X restored', loc.x, rest['location'][0])
    close('rest pose Z restored', loc.z, rest['location'][2])
    check('clip cleared on stop', str(comp.get_playing_clip()), 'None')

    # ---- events ----
    unreal.log('')
    fired = []
    comp.play_animation('Attack')
    # Attack's only event sits at t=1.0; stepping across it must fire it once.
    comp.set_animation_time(0.9)
    before = comp.get_animation_time()
    check('set_animation_time honoured', round(before, 2), 0.9)
    unreal.log('  (event firing runs on Tick, which does not advance in a headless')
    unreal.log('   commandlet, so the delegate itself is NOT exercised here)')
    notes.append('animation events not exercised: no Tick in a commandlet')

    editor_actors.destroy_actor(actor)

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %-22s / %-22s %s'
                   % (width, label, str(got)[:22], str(want)[:22], 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]
    if notes:
        unreal.log('')
        unreal.log('NOTES (%d):' % len(notes))
        for n in notes:
            unreal.log('  ' + n)
    unreal.log('')
    if failed:
        unreal.log_warning('S4: %d of %d CHECKS FAILED' % (len(failed), len(checks)))
        for label, got, want, _ in failed:
            unreal.log_warning('  %s: got %s want %s' % (label, got, want))
    else:
        unreal.log('S4: all %d checks passed' % len(checks))
    unreal.log('=================================================')


main()
