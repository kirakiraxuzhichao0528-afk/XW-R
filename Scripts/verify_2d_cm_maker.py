"""Verify the character-maker back end (CM2D.S5b).

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/verify_2d_cm_maker.py"

The core check is a ROUND TRIP: apply a known preset, export the character back
out, and see whether the export reproduces what went in. Saving an authored
character is exactly this export plus a file write, so if the round trip holds,
the part that could silently corrupt data is covered.

⚠️ What this canNOT cover: the Slate panel and the JSON write both need a real
game world (a PlayerController, a viewport), which a commandlet does not have.
Those only get exercised by actually playing L_XWMaker.
"""
import io
import json
import os
import re

import unreal

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker\_parsed'
DATA = '/Game/XW/CharacterMaker2D/Data'
LEVEL = '/Game/XW/Maps/L_XWMaker'

# Driven by other parts, not by the preset itself -- see SyncArrow/SyncHelmetHair.
DERIVED = {'Arrow', 'HelmetHair'}
PARTS_TYPE = [
    'Eye', 'Hair', 'Helmet', 'Beard', 'Chest', 'Sword', 'Axe', 'Bow', 'Shield',
    'Wand', 'Staff', 'Spear', 'Blunt', 'Crossbow', 'SubItem', 'Arrow',
    'HelmetHair', 'Skin',
]



def to_ue_enum(name):
    """C++ enumerator name -> the spelling UE's Python binding uses.

    It splits PascalCase into SNAKE_CASE, so `SubItem` arrives as `SUB_ITEM`
    and `HelmetHair` as `HELMET_HAIR`. Plain upper() misses both.
    """
    return re.sub(r'(?<!^)(?=[A-Z])', '_', name).upper()


def enum_name(value):
    """Bare name of a UE Python enum value.

    str() on one of these carries the numeric value too -- something like
    "XWCM2DPartsType.EYE: 0" or "<XWCM2DPartsType.EYE: 0>" -- so splitting on
    '.' alone leaves "EYE: 0>" and every lookup silently misses.
    """
    text = str(value).split('.')[-1]
    return text.split(':')[0].strip('<> ').upper()


def main():
    unreal.log('========== CM2D maker verification ==========')
    checks = []
    notes = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    lib = unreal.EditorAssetLibrary
    check('maker level exists', lib.does_asset_exist(LEVEL), True)

    presets_json = {('Preset_%02d' % p['index']): p for p in
                    json.load(io.open(os.path.join(RAW, 'presets.json'),
                                      encoding='utf-8'))['presets']}
    parts_json = {c['typeName']: c for c in
                  json.load(io.open(os.path.join(RAW, 'parts.json'),
                                    encoding='utf-8'))['categories']}

    editor_actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = editor_actors.spawn_actor_from_class(
        unreal.XWCM2DCharacterActor, unreal.Vector(0.0, 0.0, 0.0))
    comp = actor.get_editor_property('character')
    comp.build_rig()
    check('rig built', comp.is_built(), True)

    # ---- round trip over every preset ----
    unreal.log('')
    unreal.log('--- apply preset -> export -> compare ---')
    mismatches = []
    compared = 0
    logged_sample = [False]
    for row_name, pj in presets_json.items():
        if not comp.apply_preset(row_name):
            mismatches.append((row_name, 'apply_preset returned False'))
            continue
        exported = comp.export_current_as_preset()
        slots = {enum_name(s.get_editor_property('type')):
                 s.get_editor_property('index')
                 for s in exported.get_editor_property('parts')}
        if not logged_sample[0]:
            unreal.log('  enum str() sample: %r -> %r'
                       % (str(exported.get_editor_property('parts')[0]
                              .get_editor_property('type')),
                          enum_name(exported.get_editor_property('parts')[0]
                                    .get_editor_property('type'))))
            logged_sample[0] = True

        for slot in pj['parts']:
            name = slot['typeName']
            if name in DERIVED:
                continue      # visibility comes from Bow/Crossbow/Helmet, not the preset
            if parts_json[name]['partCount'] == 0:
                continue      # Skin has nothing to pick
            want = slot['usedIndex'] if slot['equipped'] else -1
            got = slots.get(to_ue_enum(name))
            compared += 1
            if got != want:
                mismatches.append(('%s/%s' % (row_name, name),
                                   'exported %s, preset had %s' % (got, want)))

        colors = exported.get_editor_property('colors')
        if len(colors) != 4:
            mismatches.append((row_name, 'expected 4 colour targets, got %d' % len(colors)))

    check('presets round-tripped', len(presets_json), 10)
    unreal.log('  compared %d part slots across %d presets' % (compared, len(presets_json)))
    check('round-trip mismatches', len(mismatches), 0)
    for m in mismatches[:8]:
        notes.append('%s: %s' % m)

    # ---- export shape ----
    exported = comp.export_current_as_preset()
    check('exported part slots', len(exported.get_editor_property('parts')), 18)
    check('exported colour targets', len(exported.get_editor_property('colors')), 4)

    # An unequipped category must come back as -1, which is how the JSON marks it.
    comp.unequip_part(unreal.XWCM2DPartsType.cast(PARTS_TYPE.index('Helmet')))
    exported = comp.export_current_as_preset()
    helmet = [s for s in exported.get_editor_property('parts')
              if enum_name(s.get_editor_property('type')) == 'HELMET']
    check('unequipped exports as -1',
          helmet[0].get_editor_property('index') if helmet else None, -1)

    editor_actors.destroy_actor(actor)

    notes.append('Slate panel and JSON writing need a real game world; '
                 'they are only exercised by playing L_XWMaker')

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %-12s / %-12s %s'
                   % (width, label, str(got)[:12], str(want)[:12], 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]
    if notes:
        unreal.log('')
        unreal.log('NOTES (%d):' % len(notes))
        for n in notes:
            unreal.log('  ' + n)
    unreal.log('')
    if failed:
        unreal.log_warning('S5b: %d of %d CHECKS FAILED' % (len(failed), len(checks)))
        for label, got, want, _ in failed:
            unreal.log_warning('  %s: got %s want %s' % (label, got, want))
    else:
        unreal.log('S5b: all %d checks passed' % len(checks))
    unreal.log('=================================================')


main()
