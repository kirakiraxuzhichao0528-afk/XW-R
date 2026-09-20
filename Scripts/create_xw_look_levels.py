"""Copy the ANIME_SKYBOX_V3 demo levels wholesale, minus their scene props.

Transcribing values into a C++ table kept losing fields - fog's CutoffDistance,
42 of the 52 post-process overrides - and every miss changes the picture. This
takes the opposite approach: duplicate the demo .umap and DELETE the props. What
is left is the demo's own DirectionalLight / SkyLight / ExponentialHeightFog /
PostProcessVolume / BP_Skybox_Static, untouched, so nothing can be missed.

Open one of the generated levels and drop an XWMapRenderer into it with
"use the level's own sky and lighting" ticked.

Only the 9 demos that differ are copied (measured by
Scripts/probe_skybox_demo_lightsets.py); the other 11 duplicate one of these.
"""
import unreal

SRC_DIR = '/Game/ANIME_SKYBOX_V3/Maps/Demo'
OUT_DIR = '/Game/XW/Looks'

# demo number -> output level name (matches EXWLightingPreset's Chinese labels)
LOOKS = [
    (1, 'XWLook_DaySunny'),
    (2, 'XWLook_DaySoft'),
    (3, 'XWLook_DayBackLit'),
    (8, 'XWLook_DaySunnyDimBloom'),
    (4, 'XWLook_DuskWarm'),
    (5, 'XWLook_DuskDeepOrange'),
    (6, 'XWLook_DuskGreen'),
    (7, 'XWLook_NightDark'),
    (16, 'XWLook_NightBright'),
]

# Everything that defines the look. Anything else in the demo is scene dressing.
KEEP_CLASSES = {
    'DirectionalLight',
    'SkyLight',
    'ExponentialHeightFog',
    'PostProcessVolume',
    'BP_Skybox_Static_C',
    # World infrastructure that must not be deleted.
    'WorldSettings',
    'WorldDataLayers',
    'WorldPartitionMiniMap',
    'LevelBounds',
    'DefaultPhysicsVolume',
    'GameModeBase',
    'PlayerStart',
}

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(m):
    unreal.log_warning('XW_LOOK %s' % m)


fails = []

for demo_num, out_name in LOOKS:
    src = '%s/Demo_%d' % (SRC_DIR, demo_num)
    dst = '%s/%s' % (OUT_DIR, out_name)

    if not unreal.EditorAssetLibrary.does_asset_exist(src):
        log('%-26s source missing: %s' % (out_name, src))
        fails.append('%s: source missing' % out_name)
        continue

    if unreal.EditorAssetLibrary.does_asset_exist(dst):
        unreal.EditorAssetLibrary.delete_asset(dst)
    if not unreal.EditorAssetLibrary.duplicate_asset(src, dst):
        log('%-26s duplicate failed' % out_name)
        fails.append('%s: duplicate failed' % out_name)
        continue

    LES.load_level(dst)

    kept, removed = [], []
    for a in list(EAS.get_all_level_actors()):
        cls = a.get_class().get_name()
        if cls in KEEP_CLASSES:
            kept.append(cls)
        else:
            removed.append(cls)
            EAS.destroy_actor(a)

    LES.save_current_level()

    kept_set = sorted(set(kept))
    log('%-26s <- Demo_%-3d kept=%s' % (out_name, demo_num, kept_set))
    log('%-26s              removed %d actors: %s'
        % ('', len(removed), sorted(set(removed))))

    # The four that actually carry the look must all have survived.
    for needed in ('DirectionalLight', 'SkyLight', 'ExponentialHeightFog',
                   'PostProcessVolume', 'BP_Skybox_Static_C'):
        if needed not in kept_set:
            fails.append('%s: %s missing' % (out_name, needed))
            log('%-26s *** %s missing ***' % ('', needed))

log('---- %s ----' % ('ALL OK' if not fails else 'FAILURES: %d' % len(fails)))
for f in fails:
    log('   FAIL %s' % f)
log('---- DONE ----')
