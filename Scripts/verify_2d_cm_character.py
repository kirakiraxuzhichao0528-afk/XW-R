"""Verify the CM2D paper doll component (CM2D.S3).

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_cm_character.py"

Builds one character, then checks three things:

1. The component tree matches the rig: 43 nodes, 36 of them sprite nodes.

2. All ten presets apply, and every node ends up holding the sprite the parser
   said it would. This is the first check that looks at the CONTENT of the 450
   sprite references rather than counting them -- S2 could only confirm the
   count. A preset that dresses the character in the wrong thing shows up here
   as a name mismatch instead of as "looks odd" much later.

3. The three rules carried over from PartsManager.cs actually fire:
   short-array fallback, Arrow/Bolt following Bow/Crossbow, and the three-state
   Hair/Helmet swap.

Screenshots are not an option -- SceneCapture produces nothing in a headless
editor (see 踩坑日志 2026-09-18) -- so everything here is read back through the
component's query API.
"""
import io
import json
import os

import unreal

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker\_parsed'
DATA = '/Game/XW/CharacterMaker2D/Data'

SPRITE_PREFIX = 'SPR_CM2D_'

PARTS_TYPE = [
    'Eye', 'Hair', 'Helmet', 'Beard', 'Chest', 'Sword', 'Axe', 'Bow', 'Shield',
    'Wand', 'Staff', 'Spear', 'Blunt', 'Crossbow', 'SubItem', 'Arrow',
    'HelmetHair', 'Skin',
]


def ptype(name):
    return unreal.XWCM2DPartsType.cast(PARTS_TYPE.index(name))


def load_json(name):
    return json.load(io.open(os.path.join(RAW, name), encoding='utf-8'))


def main():
    unreal.log('========== CM2D character verification ==========')
    checks = []
    notes = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    rig = unreal.load_asset(DATA + '/DA_CM2D_Rig')
    parts = unreal.load_asset(DATA + '/DT_CM2D_Parts')
    presets = unreal.load_asset(DATA + '/DT_CM2D_Presets')
    if not (rig and parts and presets):
        unreal.log_warning('missing data assets, aborting')
        return

    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(
        unreal.XWCM2DCharacterActor, unreal.Vector(0.0, 0.0, 0.0))
    if actor is None:
        unreal.log_warning('could not spawn XWCM2DCharacterActor, aborting')
        return

    comp = actor.get_editor_property('character')
    comp.set_editor_property('rig', rig)
    comp.set_editor_property('parts_table', parts)
    comp.set_editor_property('presets_table', presets)
    comp.build_rig()

    # ---- 1. tree shape ----
    check('built', comp.is_built(), True)
    check('node count', comp.get_node_count(), 43)

    rig_json = load_json('rig.json')
    # get_node_names returns PATHS -- short names collide (a grouping node "Bow"
    # holds a sprite node also called "Bow"), so paths are what identify a node.
    paths = [str(n) for n in comp.get_node_names()]
    check('node paths match rig',
          sorted(paths) == sorted(n['path'] for n in rig_json['nodes']), True)

    # Sprite lookups go by short name, which IS unique among sprite nodes.
    sprite_names = [n['name'] for n in rig_json['nodes'] if n['hasRenderer']]
    holding = [n for n in sprite_names if str(comp.get_sprite_name_on_node(n)) != 'None']
    check('sprite nodes holding a sprite', len(holding), 36)
    if len(holding) != len(sprite_names):
        notes.append('no sprite on: %s'
                     % [n for n in sprite_names if n not in holding])

    # The 13 nodes the parts table never touches must have got their art from
    # the prefab default instead.
    for node, want in (('Body', 'SPR_CM2D_Body'), ('Head', 'SPR_CM2D_Head'),
                       ('Shadow', 'SPR_CM2D_Shadow'), ('Bone', 'SPR_CM2D_Bone'),
                       ('Ghost', 'SPR_CM2D_Ghost'),
                       ('Eye_Stun', 'SPR_CM2D_Eye_Stun')):
        check('default art on %s' % node, str(comp.get_sprite_name_on_node(node)), want)

    # Weapon tilt: dropping the prefab's Z rotation made every weapon lie flat
    # in the first build, which is what the eyeball review caught.
    for node, want in (('Sword', -15.0), ('Axe', -15.0), ('Wand', -30.0),
                       ('Arrow', -90.0)):
        n = next((x for x in rig_json['nodes'] if x['name'] == node), None)
        check('%s pitch in rig' % node,
              round(n['rotation'][0], 1) if n else None, want)

    # ---- 2. all ten presets, node by node ----
    pj = load_json('presets.json')
    parts_json = load_json('parts.json')
    by_type = {c['typeName']: c for c in parts_json['categories']}

    preset_mismatches = []
    presets_applied = 0
    for p in pj['presets']:
        row = 'Preset_%02d' % p['index']
        if not comp.apply_preset(row):
            preset_mismatches.append((row, 'apply_preset returned False'))
            continue
        presets_applied += 1

        for slot in p['parts']:
            cat = by_type.get(slot['typeName'])
            if not cat or cat['partCount'] == 0:
                continue          # Skin has no swappable art
            if not slot['equipped']:
                continue          # index -1, nothing to check
            idx = slot['usedIndex']
            for r in cat['renderers']:
                sprites = r['sprites']
                if not sprites:
                    continue
                # Same fallback the component applies.
                use = idx if idx < len(sprites) else 0
                entry = sprites[use]
                if not entry:
                    continue
                want = SPRITE_PREFIX + entry['name']
                got = str(comp.get_sprite_name_on_node(r['node']))
                if got != want:
                    preset_mismatches.append(
                        ('%s/%s/%s' % (row, slot['typeName'], r['node']),
                         'got %s, want %s' % (got, want)))

    check('presets applied', presets_applied, 10)
    check('preset sprite mismatches', len(preset_mismatches), 0)
    for m in preset_mismatches[:8]:
        notes.append('mismatch %s: %s' % m)

    # ---- 3. the three carried-over rules ----

    # Short-array fallback: put on a late bow, the two strings must still show
    # their only sprite instead of going blank.
    comp.equip_from_group(unreal.XWCM2DUICategory.HAND_RIGHT, ptype('Bow'), 8)
    check('bow body at index 8',
          str(comp.get_sprite_name_on_node('Bow')),
          SPRITE_PREFIX + by_type['Bow']['renderers'][0]['sprites'][8]['name'])
    check('bow string kept (fallback to 0)',
          str(comp.get_sprite_name_on_node('Bow_Line_Up')) != 'None', True)

    # Arrow follows Bow, Bolt follows Crossbow.
    check('Arrow visible with bow', comp.is_node_visible('Arrow'), True)
    check('Bolt hidden with bow', comp.is_node_visible('Bolt'), False)

    comp.equip_from_group(unreal.XWCM2DUICategory.HAND_RIGHT, ptype('Crossbow'), 0)
    check('Bolt visible with crossbow', comp.is_node_visible('Bolt'), True)
    check('Arrow hidden with crossbow', comp.is_node_visible('Arrow'), False)
    check('Bow hidden by group swap', comp.is_node_visible('Bow'), False)

    # Hair / Helmet three-state.
    comp.equip_part(ptype('Hair'), 3)
    comp.unequip_part(ptype('Helmet'))
    check('no helmet: Hair shown', comp.is_node_visible('Hair'), True)
    check('no helmet: Hair_Helmet hidden', comp.is_node_visible('Hair_Helmet'), False)

    comp.equip_part(ptype('Helmet'), 0)
    check('helmet on: Hair hidden', comp.is_node_visible('Hair'), False)
    check('helmet on: Hair_Helmet shown', comp.is_node_visible('Hair_Helmet'), True)
    check('helmet hair follows hair index',
          comp.get_active_index(ptype('HelmetHair')), 3)

    comp.unequip_part(ptype('Hair'))
    check('hair off: both hidden',
          comp.is_node_visible('Hair') or comp.is_node_visible('Hair_Helmet'), False)

    # Colour, including the Eye group that is a decision rather than source data.
    comp.equip_part(ptype('Hair'), 3)
    comp.unequip_part(ptype('Helmet'))
    comp.set_color_target(unreal.XWCM2DColorTarget.HAIR, unreal.LinearColor(1.0, 0.0, 0.0, 1.0))
    hair_col = comp.get_node_color('Hair')
    check('hair tinted red', (round(hair_col.r), round(hair_col.g), round(hair_col.b)), (1, 0, 0))

    comp.set_color_target(unreal.XWCM2DColorTarget.SKIN, unreal.LinearColor(0.5, 0.25, 0.125, 1.0))
    body_col = comp.get_node_color('Body')
    check('skin tint reached Body', round(body_col.r, 2), 0.5)
    head_col = comp.get_node_color('Head')
    check('skin tint reached Head', round(head_col.r, 2), 0.5)

    comp.set_color_target(unreal.XWCM2DColorTarget.EYE, unreal.LinearColor(0.0, 1.0, 0.0, 1.0))
    eye_col = comp.get_node_color('Eye')
    check('eye tint applied (decision, not source data)', round(eye_col.g, 2), 1.0)

    # Shadow keeps its own alpha through tinting.
    shadow_col = comp.get_node_color('Shadow')
    check('Shadow alpha preserved', round(shadow_col.a, 3), 0.333)

    editor_actors.destroy_actor(actor)

    # ---- report ----
    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %-28s / %-28s %s'
                   % (width, label, str(got)[:28], str(want)[:28], 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]

    if notes:
        unreal.log('')
        unreal.log('NOTES (%d):' % len(notes))
        for n in notes:
            unreal.log('  ' + n)

    unreal.log('')
    if failed:
        unreal.log_warning('S3: %d of %d CHECKS FAILED' % (len(failed), len(checks)))
        for label, got, want, _ in failed:
            unreal.log_warning('  %s: got %s want %s' % (label, got, want))
    else:
        unreal.log('S3: all %d checks passed' % len(checks))
    unreal.log('=================================================')


main()
