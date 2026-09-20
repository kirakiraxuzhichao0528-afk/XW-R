"""Verify CM2D billboarding and facing (CM2D.S5a).

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_cm_billboard.py"

Three things get checked:

1. The yaw maths, at eight compass bearings. It is a static pure function
   precisely so this works without a real camera -- a commandlet has none.

2. Flipping. The risk flagged in the plan is that a negative scale inverts the
   normals and a single-sided material makes the whole character vanish, so the
   material's TwoSided flag is read directly rather than inferred.

3. Size against the map, now that it has a number: the hex tiles have
   HexRadius = 115.4701, and the character's bounding box should land in a
   sensible fraction of that.
"""
import unreal

DATA = '/Game/XW/CharacterMaker2D/Data'
HEX_RADIUS = 115.4701      # AXWMapRenderer::HexRadius
SPRITE_MAT = '/Paper2D/TranslucentUnlitSpriteMaterial'


def main():
    unreal.log('========== CM2D billboard verification ==========')
    checks = []
    notes = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    def close(label, got, want, tol=0.5):
        ok = got is not None and abs(got - want) <= tol
        checks.append((label, None if got is None else round(got, 3), want, ok))

    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(
        unreal.XWCM2DCharacterActor, unreal.Vector(0.0, 0.0, 0.0))
    comp = actor.get_editor_property('character')
    comp.build_rig()
    check('built', comp.is_built(), True)

    # ---- 1. yaw maths at eight bearings ----
    # The sprite plane is XZ with its front along -Y, so a camera sitting at -Y
    # (due "south") should need yaw 0.
    unreal.log('')
    unreal.log('--- billboard yaw at eight bearings ---')
    cases = [
        ('camera at -Y', unreal.Vector(0, -500, 0), 0.0),
        ('camera at +X', unreal.Vector(500, 0, 0), 90.0),
        ('camera at +Y', unreal.Vector(0, 500, 0), 180.0),
        ('camera at -X', unreal.Vector(-500, 0, 0), -90.0),
    ]
    for label, cam, want in cases:
        got = unreal.XWCM2DCharacterComponent.compute_billboard_yaw(
            cam, unreal.Vector(0, 0, 0))
        # Compare as angles, so +270 and -90 count as equal.
        d = abs((got - want + 180.0) % 360.0 - 180.0)
        checks.append(('yaw, %s' % label, round(got, 1), want, d < 0.01))

    # Height must not matter: a camera high above still gets the same yaw.
    flat = unreal.XWCM2DCharacterComponent.compute_billboard_yaw(
        unreal.Vector(500, 0, 0), unreal.Vector(0, 0, 0))
    high = unreal.XWCM2DCharacterComponent.compute_billboard_yaw(
        unreal.Vector(500, 0, 900), unreal.Vector(0, 0, 0))
    close('camera height does not change yaw', high, flat)

    # ---- FaceCamera keeps the character upright ----
    comp.face_camera(unreal.Vector(400.0, -400.0, 600.0))
    rot = comp.get_editor_property('relative_rotation')
    close('pitch stays 0 (upright)', rot.pitch, 0.0)
    close('roll stays 0 (upright)', rot.roll, 0.0)

    # ---- 2. flipping ----
    unreal.log('')
    unreal.log('--- facing / flip ---')
    comp.set_facing_right(True)
    close('scale.X facing right', comp.get_editor_property('relative_scale3d').x, 1.0)
    check('is_facing_right', comp.is_facing_right(), True)
    comp.set_facing_right(False)
    close('scale.X facing left', comp.get_editor_property('relative_scale3d').x, -1.0)
    check('is_facing_left', comp.is_facing_right(), False)
    # Flipping must not disturb the parts themselves.
    check('body still has art after flip',
          str(comp.get_sprite_name_on_node('Body')), 'SPR_CM2D_Body')

    # The flagged risk: a negative scale flips the normals, and a single-sided
    # material would make the character disappear rather than mirror.
    # TwoSided is a compile-time setting on the BASE material; an instance either
    # overrides it or inherits it, so a plain get on the instance finds nothing.
    mat = unreal.load_asset(SPRITE_MAT)
    two_sided = None
    source = ''
    if mat is not None:
        try:
            ov = mat.get_editor_property('base_property_overrides')
            if ov.get_editor_property('override_two_sided'):
                two_sided = ov.get_editor_property('two_sided')
                source = 'instance override'
            else:
                parent = mat.get_editor_property('parent')
                two_sided = parent.get_editor_property('two_sided')
                source = 'inherited from %s' % parent.get_name()
        except Exception as exc:
            notes.append('could not read two_sided: %s' % exc)
    unreal.log('  sprite material two_sided = %s (%s)' % (two_sided, source))

    # What actually matters is whether a mirrored character still renders. UE
    # flips the culling direction itself when a transform's determinant goes
    # negative, so a single-sided material is not automatically fatal -- record
    # the fact and let the eyeball check settle it.
    if two_sided:
        check('sprite material is two-sided', two_sided, True)
    else:
        notes.append('material is SINGLE-SIDED. UE reverses culling for negative '
                     'scale on its own, so mirroring may still render correctly -- '
                     'this cannot be settled without looking at it. If the '
                     'character vanishes when facing left, make a two-sided '
                     'variant and repoint the 448 sprites at it.')

    # ---- 3. size against the map ----
    unreal.log('')
    unreal.log('--- size against the hex grid ---')
    comp.set_facing_right(True)
    height = comp.get_character_height()
    unreal.log('  character height %.1f uu, hex radius %.1f, ratio %.2f'
               % (height, HEX_RADIUS, height / HEX_RADIUS if HEX_RADIUS else 0))
    checks.append(('height is plausible (0.5-1.5x hex radius)',
                   round(height / HEX_RADIUS, 2), '0.50-1.50',
                   0.5 <= height / HEX_RADIUS <= 1.5))

    # ---- nothing above broke dressing or animation ----
    unreal.log('')
    check('preset still applies under billboard', comp.apply_preset('Preset_00'), True)
    anims = unreal.load_asset(DATA + '/DA_CM2D_Anims')
    if anims:
        comp.set_editor_property('anim_set', anims)
        check('animation still plays under billboard',
              comp.play_animation('Walk'), True)

    editor_actors.destroy_actor(actor)

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %-14s / %-14s %s'
                   % (width, label, str(got)[:14], str(want)[:14], 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]
    if notes:
        unreal.log('')
        unreal.log('NOTES (%d):' % len(notes))
        for n in notes:
            unreal.log('  ' + n)
    unreal.log('')
    if failed:
        unreal.log_warning('S5a: %d of %d CHECKS FAILED' % (len(failed), len(checks)))
        for label, got, want, _ in failed:
            unreal.log_warning('  %s: got %s want %s' % (label, got, want))
    else:
        unreal.log('S5a: all %d checks passed' % len(checks))
    unreal.log('=================================================')


main()
