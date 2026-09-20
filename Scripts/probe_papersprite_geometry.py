"""Probe how a PaperSprite gets its render geometry from Python.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/probe_papersprite_geometry.py"

The S1 verification measured zero bounds for all 443 imported sprites. That is
either real (the sprites are empty) or an artefact of measuring actor bounds in
a headless editor. This tells the two apart with a control: Paper2D ships
/Paper2D/DummySprite, which is known to have geometry. If the control measures
zero too, the measurement is what is broken, not the assets.

It also tries the two ways of filling a fresh sprite, to find which one the
import script should use.
"""
import unreal

PROBE_DIR = '/Game/__CM2DProbe'
TEX = '/Game/XW/CharacterMaker2D/Textures/Character/Default/T_CM2D_Body'
MINE = '/Game/XW/CharacterMaker2D/Sprites/Character/Default/SPR_CM2D_Body'
CONTROL = '/Paper2D/DummySprite'

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def measure(actor, comp, spr, label):
    ok = comp.set_sprite(spr)
    _origin, extent = actor.get_actor_bounds(False)
    dim = spr.get_editor_property('source_dimension')
    tex = spr.get_editor_property('source_texture')
    unreal.log('  %-34s set_sprite=%-5s extent=%7.1f x %7.1f  source_dim=%dx%d  tex=%s' % (
        label, ok, extent.x, extent.z, int(dim.x), int(dim.y),
        tex.get_name() if tex else '<none>'))
    return extent.x, extent.z


def main():
    unreal.log('========== PaperSprite geometry probe ==========')

    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(unreal.PaperSpriteActor,
                                                 unreal.Vector(0.0, 0.0, 0.0))
    comp = actor.get_editor_property('render_component')

    tex = unreal.load_asset(TEX)
    unreal.log('texture %s -> %dx%d' % (
        TEX.split('/')[-1], tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
    unreal.log('')

    # --- control: an engine sprite known to be non-empty ---
    control = unreal.load_asset(CONTROL)
    if control is None:
        unreal.log_warning('CONTROL MISSING -- cannot tell measurement from asset')
    else:
        cx, cz = measure(actor, comp, control, 'CONTROL DummySprite')
        if cx <= 0.0 and cz <= 0.0:
            unreal.log_warning('')
            unreal.log_warning('CONTROL MEASURES ZERO -> actor bounds are useless here.')
            unreal.log_warning('The 443 sprites are NOT proven empty; the test was wrong.')
        else:
            unreal.log('  control has non-zero bounds -> measurement works')
    unreal.log('')

    # --- the sprite the import script produced ---
    mine = unreal.load_asset(MINE)
    measure(actor, comp, mine, 'IMPORTED SPR_CM2D_Body')
    unreal.log('')

    # --- variant A: set only source_texture, let the engine size it ---
    if lib.does_directory_exist(PROBE_DIR):
        lib.delete_directory(PROBE_DIR)
    a = asset_tools.create_asset('SPR_ProbeA', PROBE_DIR, unreal.PaperSprite,
                                 unreal.PaperSpriteFactory())
    a.set_editor_property('source_texture', tex)
    measure(actor, comp, a, 'VARIANT A texture only')

    # --- variant B: what the import script does (texture, then uv+dimension) ---
    b = asset_tools.create_asset('SPR_ProbeB', PROBE_DIR, unreal.PaperSprite,
                                 unreal.PaperSpriteFactory())
    b.set_editor_property('source_texture', tex)
    b.set_editor_property('source_uv', unreal.Vector2D(0.0, 0.0))
    b.set_editor_property('source_dimension',
                          unreal.Vector2D(float(tex.blueprint_get_size_x()),
                                          float(tex.blueprint_get_size_y())))
    b.set_editor_property('pixels_per_unreal_unit', 1.0)
    measure(actor, comp, b, 'VARIANT B as import script does')

    # --- variant C: reload from disk, in case bounds only settle after a save ---
    lib.save_directory(PROBE_DIR, only_if_is_dirty=False, recursive=True)
    for name in ('SPR_ProbeA', 'SPR_ProbeB'):
        path = PROBE_DIR + '/' + name
        reloaded = unreal.load_asset(path)
        measure(actor, comp, reloaded, 'RELOADED ' + name)

    editor_actors.destroy_actor(actor)
    unreal.log('')
    unreal.log('probe assets left at %s -- delete after reading' % PROBE_DIR)
    unreal.log('===============================================')


main()
