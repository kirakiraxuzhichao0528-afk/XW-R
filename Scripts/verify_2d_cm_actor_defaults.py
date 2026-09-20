"""Check that a freshly placed CM2D actor is usable with no setup.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_cm_actor_defaults.py"

The point of the constructor defaults is that dragging AXWCM2DCharacterActor into
a level and pressing "Build Rig" just works. So this spawns one and calls
build_rig WITHOUT assigning anything -- if the defaults did not take, the rig
comes out empty and the check fails.
"""
import unreal

editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actor = editor_actors.spawn_actor_from_class(
    unreal.XWCM2DCharacterActor, unreal.Vector(0.0, 0.0, 0.0))

unreal.log('========== CM2D actor defaults ==========')
checks = []


def check(label, got, want):
    checks.append((label, got, want, got == want))


if actor is None:
    unreal.log_warning('could not spawn the actor')
else:
    comp = actor.get_editor_property('character')

    # Straight off the CDO, nothing assigned by hand.
    rig = comp.get_editor_property('rig')
    parts = comp.get_editor_property('parts_table')
    presets = comp.get_editor_property('presets_table')
    check('rig default', rig.get_name() if rig else None, 'DA_CM2D_Rig')
    check('parts table default', parts.get_name() if parts else None, 'DT_CM2D_Parts')
    check('presets table default', presets.get_name() if presets else None, 'DT_CM2D_Presets')

    anim = comp.get_editor_property('anim_set')
    check('anim set default', anim.get_name() if anim else None, 'DA_CM2D_Anims')

    # These two drive the PIE path: BuildRig makes RUNTIME components that are
    # not saved into the level, so without a BeginPlay rebuild the character is
    # empty the moment you press Play.
    check('builds on begin play by default',
          actor.get_editor_property('build_on_begin_play'), True)
    check('auto play clip empty by default',
          str(actor.get_editor_property('auto_play_clip')), 'None')

    comp.build_rig()
    check('builds with no setup', comp.is_built(), True)
    check('node count', comp.get_node_count(), 43)
    check('body has art', str(comp.get_sprite_name_on_node('Body')), 'SPR_CM2D_Body')
    check('preset applies', comp.apply_preset('Preset_00'), True)

    editor_actors.destroy_actor(actor)

width = max(len(c[0]) for c in checks) if checks else 10
for label, got, want, ok in checks:
    unreal.log('  %-*s %-18s / %-18s %s' % (width, label, str(got)[:18], str(want)[:18],
                                            'ok' if ok else 'MISMATCH'))
failed = [c for c in checks if not c[3]]
unreal.log('')
if failed:
    unreal.log_warning('ACTOR DEFAULTS: %d of %d FAILED' % (len(failed), len(checks)))
else:
    unreal.log('ACTOR DEFAULTS: all %d checks passed' % len(checks))
unreal.log('========================================')
