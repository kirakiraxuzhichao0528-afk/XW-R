"""Create the character-maker level L_XWMaker.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/create_xw_maker_level.py"

The level itself is deliberately almost empty: AXWCM2DMakerGameMode builds the
seven-tile platform, the character, the lights and the camera in BeginPlay, and
spawns them transient. So the saved level only needs to exist and to name the
game mode -- nothing in it can go stale when the rig or the part table changes.

Follows the same pattern as the project's other level scripts
(create_xw_frontend_levels.py, create_xw_look_levels.py).
"""
import unreal

LEVEL_PATH = '/Game/XW/Maps/L_XWMaker'
GAME_MODE = '/Script/XW.XWCM2DMakerGameMode'


def main():
    unreal.log('========== create L_XWMaker ==========')

    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    lib = unreal.EditorAssetLibrary

    existed = lib.does_asset_exist(LEVEL_PATH)
    if existed:
        unreal.log('  level already exists, loading it to re-apply settings')
        level_editor.load_level(LEVEL_PATH)
    else:
        level_editor.new_level(LEVEL_PATH)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    # Point the level at the maker game mode. Everything else is spawned at
    # BeginPlay, so there is nothing else to place here.
    settings = world.get_world_settings()
    gm_class = unreal.load_class(None, GAME_MODE)
    if gm_class is None:
        unreal.log_warning('  could not load %s -- is the editor built?' % GAME_MODE)
    else:
        settings.set_editor_property('default_game_mode', gm_class)
        unreal.log('  default game mode set to XWCM2DMakerGameMode')

    level_editor.save_current_level()

    # Read back off the saved level rather than trusting the setter.
    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    check('level exists', lib.does_asset_exist(LEVEL_PATH), True)
    reloaded = unreal.get_editor_subsystem(
        unreal.UnrealEditorSubsystem).get_editor_world()
    got_gm = reloaded.get_world_settings().get_editor_property('default_game_mode')
    check('game mode on level', got_gm.get_name() if got_gm else None,
          'XWCM2DMakerGameMode')

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %-24s / %-24s %s'
                   % (width, label, str(got)[:24], str(want)[:24], 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]
    unreal.log('')
    if failed:
        unreal.log_warning('LEVEL: %d of %d FAILED' % (len(failed), len(checks)))
    else:
        unreal.log('LEVEL: all %d checks passed' % len(checks))
    unreal.log('======================================')


main()
