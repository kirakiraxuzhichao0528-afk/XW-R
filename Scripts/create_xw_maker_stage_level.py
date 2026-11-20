"""建捏人台关卡 L_XWMakerStage（WS · 工坊，2026-09-19）。

跑法：
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/create_xw_maker_stage_level.py"

⭐ 关卡本身**几乎是空的**：平台、角色、天空、水面、环绕相机全部由
   AXWMakerStageGameMode 在 BeginPlay 里以 RF_Transient 生成。
   ⚠️ 所以关卡里没有任何会**过时**的东西 —— 骨架改了、部件表改了、
   水体参数改了，下次进关卡自动就是新的，不用手工维护关卡内容。

⚠️⚠️ 它取代了 L_XWMaker（用户 2026-09-19 定）。旧关卡与
   create_xw_maker_level.py 已删除。

照工程既有的建关卡脚本写（create_xw_frontend_levels.py；当时还有一个复制 demo 关卡的光照关卡脚本，2026-11-21 已删）。
"""
import unreal

LEVEL_PATH = '/Game/XW/Maps/L_XWMakerStage'
GAME_MODE = '/Script/XW.XWMakerStageGameMode'
OLD_LEVEL = '/Game/XW/Maps/L_XWMaker'


def main():
    unreal.log('========== create L_XWMakerStage ==========')

    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    lib = unreal.EditorAssetLibrary

    if lib.does_asset_exist(LEVEL_PATH):
        unreal.log('  level already exists, loading it to re-apply settings')
        level_editor.load_level(LEVEL_PATH)
    else:
        level_editor.new_level(LEVEL_PATH)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    settings = world.get_world_settings()
    gm_class = unreal.load_class(None, GAME_MODE)
    if gm_class is None:
        unreal.log_warning('  could not load %s -- is the editor built?' % GAME_MODE)
    else:
        settings.set_editor_property('default_game_mode', gm_class)
        unreal.log('  default game mode set to XWMakerStageGameMode')

    level_editor.save_current_level()

    # ⚠️ 旧关卡就地删掉（用户 2026-09-19 定：「新建 L_XWMakerStage 删除 L_XWMaker」）。
    #    ⭐ 放在新关卡存盘之后 —— 万一上面哪一步失败了，旧的还在。
    if lib.does_asset_exist(OLD_LEVEL):
        if lib.delete_asset(OLD_LEVEL):
            unreal.log('  ⭐ 已删除旧关卡 %s' % OLD_LEVEL)
        else:
            unreal.log_warning('  ⚠️ 删不掉 %s —— 是不是还开着？' % OLD_LEVEL)

    unreal.log('========== done ==========')


main()
