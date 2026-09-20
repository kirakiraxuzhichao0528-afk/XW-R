"""Create the two shell levels for MF (游戏外壳).

Run:
  UnrealEditor-Cmd.exe XW.uproject -run=pythonscript -script="E:/epic/XW/Scripts/create_xw_frontend_levels.py"

  /Game/XW/Maps/L_XWFront  -> GameMode override AXWFrontGameMode (main menu)
  /Game/XW/Maps/L_XWGame   -> GameMode override AXWDemoGameMode  (one demo game)

Both are empty, non-World-Partition levels. Everything visible is brought in at
runtime: the sky and lighting by streaming an XWLook_* level (UXWLookSubsystem),
the map by the GameMode. Re-running the script recreates them from scratch.
"""
import unreal

LEVELS = [
    ('/Game/XW/Maps/L_XWFront', unreal.XWFrontGameMode),
    ('/Game/XW/Maps/L_XWGame', unreal.XWDemoGameMode),
]

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

fails = []


def log(m):
    unreal.log_warning('XW_MAPS %s' % m)


for path, mode in LEVELS:
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # can't delete the level that is currently open - step off it first
        LES.new_level('/Temp/XW_Scratch', False)
        unreal.EditorAssetLibrary.delete_asset(path)

    if not LES.new_level(path, False):
        fails.append('%s: new_level failed' % path)
        log('%-28s *** new_level failed ***' % path)
        continue

    world = UES.get_editor_world()
    settings = world.get_world_settings()
    settings.set_editor_property('default_game_mode', mode)

    if not LES.save_current_level():
        fails.append('%s: save failed' % path)

    # read back from disk, not from the in-memory object we just edited
    LES.load_level(path)
    got = UES.get_editor_world().get_world_settings().get_editor_property('default_game_mode')
    got_name = got.get_name() if got else 'None'
    actors = sorted(set(a.get_class().get_name() for a in EAS.get_all_level_actors()))
    partitioned = UES.get_editor_world().get_world_partition() is not None \
        if hasattr(UES.get_editor_world(), 'get_world_partition') else 'n/a'
    log('%-28s mode=%s partitioned=%s actors=%s' % (path, got_name, partitioned, actors))
    if got_name != mode.static_class().get_name():
        fails.append('%s: game mode %s != %s' % (path, got_name, mode.static_class().get_name()))

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)
log('---- DONE ----')
