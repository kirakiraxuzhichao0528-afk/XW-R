"""Render a contact sheet of the imported CM2D sprites, for eyeball review.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/shoot_2d_charactermaker_sheet.py"

S1 was signed off on script readings alone -- counts, dimensions, non-zero
bounds. None of that can tell you whether the edges are clean, whether the
alpha reads right, or whether translucent was the correct material choice over
masked. This puts the actual sprites in front of a camera and writes a PNG.

Sprites are laid out on the XZ plane (where Paper2D puts them) and shot with an
orthographic capture from -Y, so what lands in the PNG is the sprite's own
pixels at a known scale, not a perspective view of them.
"""
import os

import unreal

SPR_ROOT = '/Game/XW/CharacterMaker2D/Sprites'
OUT_DIR = r'E:\epic\XW\Saved\CM2DReview'
OUT_NAME = 'cm2d_contact_sheet'
SHOT_LEVEL = '/Game/__CM2DShot/L_CM2DShot'

# Picked to cover the range: tiny and thin, big and round, hard black outlines,
# and one of the flat colour fills.
SAMPLES = [
    ('Character/Default/SPR_CM2D_Body', 'Body'),
    ('Character/Default/SPR_CM2D_Head', 'Head'),
    ('Character/Hair/SPR_CM2D_Body_Hair_001', 'Hair_001'),
    ('Character/Eye/SPR_CM2D_Body_Eye_001', 'Eye_001'),
    ('Character/Beard/SPR_CM2D_Body_Beard_001', 'Beard_001'),
    ('Parts/Helmet/SPR_CM2D_FA_Helmet_001_Brown', 'Helmet_001'),
    ('Parts/Chest/SPR_CM2D_FA_Chest_001_Silver', 'Chest_001'),
    ('Parts/HandRight/Sword/SPR_CM2D_FA_WP_Main_Sword_001_Blue', 'Sword_001'),
    ('Parts/HandRight/Bow/SPR_CM2D_Bow_Line_Up', 'Bow_Line_Up'),
    ('Parts/HandLeft/Shield/SPR_CM2D_FA_WP_Sub_Shield_001_WoodYellow', 'Shield_001'),
]

COLS = 5
CELL = 190.0          # uu between cell centres; biggest sprite is ~120 uu wide
CAM_DIST = 1200.0


def resolve(rel):
    """Return the sprite at rel, or the first asset in its folder as a stand-in."""
    path = SPR_ROOT + '/' + rel
    spr = unreal.load_asset(path)
    if spr is not None:
        return spr, rel.split('/')[-1]
    folder = SPR_ROOT + '/' + rel.rsplit('/', 1)[0]
    entries = sorted(unreal.EditorAssetLibrary.list_assets(
        folder, recursive=False, include_folder=False))
    if not entries:
        return None, rel
    alt = entries[0].split('.')[0]
    return unreal.load_asset(alt), alt.split('/')[-1] + ' (代替)'


def main():
    unreal.log('========== CM2D contact sheet ==========')
    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    unreal_subsys = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

    # Shoot in a scratch empty level. Spawning into whatever level the editor
    # opens means the project's own terrain and skydome are in frame -- the
    # first attempt came back solid black under a "scene contains a skydome
    # mesh" banner, with the sprites lost behind it and clear_color overridden.
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    level_editor.new_level(SHOT_LEVEL)
    world = unreal_subsys.get_editor_world()

    spawned = []
    placed = 0
    for i, (rel, label) in enumerate(SAMPLES):
        spr, shown = resolve(rel)
        if spr is None:
            unreal.log_warning('  missing, skipped: %s' % rel)
            continue
        col = placed % COLS
        row = placed // COLS
        loc = unreal.Vector((col - (COLS - 1) / 2.0) * CELL, 0.0, -row * CELL)
        actor = editor_actors.spawn_actor_from_class(unreal.PaperSpriteActor, loc)
        comp = actor.get_editor_property('render_component')
        comp.set_mobility(unreal.ComponentMobility.MOVABLE)
        if not comp.set_sprite(spr):
            unreal.log_warning('  set_sprite refused: %s' % rel)
        dim = spr.get_editor_property('source_dimension')
        unreal.log('  [%d,%d] %-28s %dx%d px' % (row, col, shown, int(dim.x), int(dim.y)))
        spawned.append(actor)
        placed += 1

    if not placed:
        unreal.log_warning('nothing placed, aborting')
        return

    rows = (placed + COLS - 1) // COLS
    centre_z = -(rows - 1) * CELL / 2.0
    ortho_width = COLS * CELL

    # Orthographic capture from -Y looking at +Y: Paper2D sprites face -Y.
    cap = editor_actors.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0.0, -CAM_DIST, centre_z))
    cap.set_actor_rotation(unreal.Rotator(0.0, 90.0, 0.0), False)
    cc = cap.get_editor_property('capture_component2d')
    cc.set_editor_property('projection_type', unreal.CameraProjectionMode.ORTHOGRAPHIC)
    cc.set_editor_property('ortho_width', ortho_width)
    cc.set_editor_property('capture_source',
                           unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)

    px_w = 1500
    px_h = max(1, int(px_w * rows * CELL / ortho_width))
    # RTF_RGBA8, not the RTF_RGBA16f default: export_render_target picks its
    # container from the pixel format, and an HDR target silently writes an
    # OpenEXR file no matter what you name it.
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, px_w, px_h, unreal.TextureRenderTargetFormat.RTF_RGBA8,
        # Mid grey so both the black outlines and the pale fills stay readable.
        unreal.LinearColor(0.35, 0.36, 0.40, 1.0))
    cc.set_editor_property('texture_target', rt)
    cc.set_editor_property('capture_every_frame', False)
    cc.set_editor_property('capture_on_movement', False)

    # Control object: an engine cube placed in frame. If the cube does not show
    # up either, the capture is what is broken, not the sprites -- same reason
    # the verification script keeps a control sprite around.
    cube = editor_actors.spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(-(COLS - 1) / 2.0 * CELL, 0.0, CELL))
    cube_mesh = unreal.load_asset('/Engine/BasicShapes/Cube')
    if cube_mesh is not None:
        cube_comp = cube.get_editor_property('static_mesh_component')
        cube_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
        cube_comp.set_static_mesh(cube_mesh)
        cube.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
        spawned.append(cube)
        unreal.log('  control cube placed at top-left')

    # A light, so anything lit (the cube) is not black. Sprites are unlit and
    # do not need it.
    lightbulb = editor_actors.spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0.0, -600.0, 400.0))
    lightbulb.set_actor_rotation(unreal.Rotator(-35.0, 60.0, 0.0), False)
    spawned.append(lightbulb)

    # Capture twice: the first call on a freshly made target can come back empty.
    cc.capture_scene()
    cc.capture_scene()

    if not os.path.isdir(OUT_DIR):
        os.makedirs(OUT_DIR)
    unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, OUT_NAME + '.png')
    unreal.log('')
    unreal.log('wrote %s  (%dx%d, %d sprites, %d rows)' % (
        os.path.join(OUT_DIR, OUT_NAME + '.png'), px_w, px_h, placed, rows))

    for a in spawned:
        editor_actors.destroy_actor(a)
    editor_actors.destroy_actor(cap)
    unreal.log('========================================')
    # The scratch level is not worth keeping; the PNG is the deliverable.
    if unreal.EditorAssetLibrary.does_asset_exist(SHOT_LEVEL):
        unreal.EditorAssetLibrary.delete_asset(SHOT_LEVEL)


main()
