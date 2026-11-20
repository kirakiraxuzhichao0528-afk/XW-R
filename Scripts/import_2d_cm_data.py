"""Fill the CM2D data assets from the JSON produced by the parser.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/import_2d_cm_data.py"

Prerequisite:
  python Scripts/parse_unity_charactermaker.py

Produces, under /Game/XW/CharacterMaker2D/Data:
  DA_CM2D_Rig       UXWCM2DRigAsset,  43 nodes in pre-order
  DT_CM2D_Parts     FXWCM2DPartCategoryRow, 18 rows, one per part type
  DT_CM2D_Presets   FXWCM2DPresetRow, 10 rows

The row structs live in Source/XW/Public/CharacterMaker2D/XWCM2DTypes.h, so this
only runs against an editor built with that header compiled in.

Two engine-API facts shape how this is written (both found by probing with a
one-off script in 2026-09, since deleted):

  * There is no add_data_table_row in Python. Rows go in through
    fill_data_table_from_json_string, using UE's own DataTable JSON shape:
    a list of objects, "Name" is the row name, and the other keys are the
    C++ property names (not the Python snake_case ones).

  * That JSON route is also what keeps the sprite references soft. Assigning a
    TSoftObjectPtr property from Python needs the loaded object -- it refuses a
    SoftObjectPath -- so the direct route would drag all 443 sprites and their
    ~55 MB of textures into memory just to write the table. In JSON a soft
    reference is only a path string.

The rig is a DataAsset, not a table, so it is still filled property by property.
"""
import io
import json
import os

import unreal

RAW = r'E:\epic\XW\RawAssets\2DMinimal-CharacterMaker\_parsed'
DEST = '/Game/XW/CharacterMaker2D/Data'

RIG_ASSET = 'DA_CM2D_Rig'
PARTS_TABLE = 'DT_CM2D_Parts'
PRESETS_TABLE = 'DT_CM2D_Presets'

PARTS_TYPE_NAMES = [
    'Eye', 'Hair', 'Helmet', 'Beard', 'Chest', 'Sword', 'Axe', 'Bow', 'Shield',
    'Wand', 'Staff', 'Spear', 'Blunt', 'Crossbow', 'SubItem', 'Arrow',
    'HelmetHair', 'Skin',
]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def load(name):
    path = os.path.join(RAW, name)
    if not os.path.isfile(path):
        raise SystemExit('missing %s -- run parse_unity_charactermaker.py first' % path)
    return json.load(io.open(path, encoding='utf-8'))


def setp(obj, name, value):
    """set_editor_property, tolerating UE's bool naming.

    A C++ `bHasRenderer` reaches Python as `has_renderer` -- the b prefix is
    dropped. Both spellings are tried, and if neither works the real engine
    error is raised: collapsing every failure into "no such property" hides the
    common case, which is that the property exists and the VALUE was rejected.
    """
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    errors = []
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return
        except Exception as exc:
            errors.append('  %-24s %s' % (n, exc))
    raise RuntimeError('setting %s.%s failed:\n%s'
                       % (type(obj).__name__, name, '\n'.join(errors)))


def getp(obj, name):
    names = [name, name[2:]] if name.startswith('b_') else [name, 'b_' + name]
    for n in names:
        try:
            return obj.get_editor_property(n)
        except Exception:
            continue
    raise KeyError('%s has no property %s (tried %s)' % (type(obj).__name__, name, names))


def obj_path(game_path):
    """/Game/X/Foo -> /Game/X/Foo.Foo, the form a soft reference needs."""
    if not game_path:
        return ''
    return '%s.%s' % (game_path, game_path.rsplit('/', 1)[-1])


# ---------------------------------------------------------------- rig asset

def get_or_create(name, cls, factory, report):
    """Reuse the asset if it is already there, otherwise make it.

    Not delete-then-create: a deleted package lingers in memory, and the next
    create_asset then reports "already exists" and, being unattended, cannot
    ask the user and just fails. Overwriting in place is also what makes a
    re-run idempotent -- both writers here replace their contents wholesale.
    """
    path = DEST + '/' + name
    existing = unreal.load_asset(path)
    if existing is not None:
        return existing
    made = asset_tools.create_asset(name, DEST, cls, factory)
    if made is None:
        report.append('%s: create_asset returned None' % name)
    return made


def build_rig(report):
    data = load('rig.json')
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.XWCM2DRigAsset)
    rig = get_or_create(RIG_ASSET, unreal.XWCM2DRigAsset, factory, report)
    if rig is None:
        return None

    nodes = []
    for n in data['nodes']:
        node = unreal.XWCM2DRigNode()
        setp(node, 'name', n['name'])
        # Path, not the short name, carries the hierarchy: the pack has a
        # grouping node "Bow" containing a sprite node also called "Bow".
        setp(node, 'path', n['path'])
        setp(node, 'parent', n['parent'] or 'None')
        setp(node, 'depth', n['depth'])
        setp(node, 'b_has_renderer', n['hasRenderer'])
        setp(node, 'b_active_by_default', n['active'])
        setp(node, 'sorting_order', n['sortingOrder'] or 0)
        loc = n['location']
        setp(node, 'location', unreal.Vector(loc[0], loc[1], loc[2]))
        scl = n['scale']
        setp(node, 'scale', unreal.Vector(scl[0], scl[1], scl[2]))
        # Pitch only -- Unity's 2D rotation about Z becomes a rotation about UE's Y.
        # ⚠️ Keyword arguments on purpose: unreal.Rotator's POSITIONAL order is
        # (roll, pitch, yaw), not C++'s FRotator(Pitch, Yaw, Roll). Passing them
        # positionally silently files the -15 degrees under roll, and the weapon
        # ends up unrotated in the plane that matters.
        rot = n.get('rotation') or [0.0, 0.0, 0.0]
        setp(node, 'rotation', unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        alpha = n['defaultAlpha']
        setp(node, 'default_alpha', 1.0 if alpha is None else alpha)
        # The prefab's own sprite for this renderer. For 13 nodes this is the
        # only art they ever get -- the parts table never addresses them.
        ds = n.get('defaultSprite')
        if ds and ds.get('sprite'):
            obj = unreal.load_asset(ds['sprite'])
            if obj is not None:
                setp(node, 'default_sprite', obj)
            else:
                report.append('default sprite failed to load: %s' % ds['sprite'])
        nodes.append(node)

    setp(rig, 'unity_to_uu', data['unityToUU'])
    setp(rig, 'depth_step', data['depthStep'])
    setp(rig, 'nodes', nodes)
    return rig


# ------------------------------------------------------------- data tables

def make_table(name, row_struct, report):
    factory = unreal.DataTableFactory()
    factory.set_editor_property('struct', row_struct)
    table = get_or_create(name, unreal.DataTable, factory, report)
    if table is not None:
        got = unreal.DataTableFunctionLibrary.get_data_table_row_struct(table)
        if got != row_struct:
            report.append('%s: existing table has row struct %s, expected %s'
                          % (name, got, row_struct))
    return table


def parts_rows(data, report):
    rows = []
    for c in data['categories']:
        renderers = []
        for r in c['renderers']:
            renderers.append({
                'Node': r['node'] or 'None',
                'Sprites': [obj_path(s['sprite']) if s else '' for s in r['sprites']],
            })
        # Arrow's 15 thumbnail refs are all dead in the source pack and nothing
        # reads them (Arrow never appears in the UI), so drop them rather than
        # writing 15 empty slots that look like a bug later.
        thumbs = c['thumbnails']
        if c['thumbnailsMissing'] and c['thumbnailsMissing'] == len(thumbs):
            report.append('%s: dropped %d thumbnails (dead refs in source pack)'
                          % (c['typeName'], c['thumbnailsMissing']))
            thumbs = []
        rows.append({
            'Name': c['typeName'],
            'Type': c['typeName'],
            'DisplayName': c['displayName'] or '',
            'UICategory': c['uiCategory'] or 'None',
            'bCanToggle': bool(c['canToggle']),
            'bCanChangeColor': bool(c['canChangeColor']),
            'ColorTarget': c['colorTarget'] or 'Skin',
            'bIsCommon': bool(c['isCommon']),
            'PartCount': c['partCount'],
            'Renderers': renderers,
            'Thumbnails': [obj_path(t['texture']) if t else '' for t in thumbs],
        })
    return rows


def preset_rows(data):
    rows = []
    for p in data['presets']:
        rows.append({
            'Name': 'Preset_%02d' % p['index'],
            'Parts': [{
                'Type': q['typeName'],
                'Index': q['index'],
                'UsedIndex': q['usedIndex'],
                'bClamped': bool(q['clamped']),
            } for q in p['parts']],
            'Colors': [{
                'Target': c['target'],
                'Color': {'R': c['rgba'][0], 'G': c['rgba'][1],
                          'B': c['rgba'][2], 'A': c['rgba'][3]},
            } for c in p['colors']],
        })
    return rows


def fill(table, rows, report):
    if table is None:
        return False
    payload = json.dumps(rows, ensure_ascii=False)
    ok = unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, payload)
    if not ok:
        report.append('%s: fill_data_table_from_json_string returned False'
                      % table.get_name())
    return ok


# ------------------------------------------------------------------- main

def main():
    unreal.log('========== CM2D data import ==========')
    report = []

    build_rig(report)

    parts_table = make_table(PARTS_TABLE, unreal.XWCM2DPartCategoryRow.static_struct(), report)
    fill(parts_table, parts_rows(load('parts.json'), report), report)

    presets_table = make_table(PRESETS_TABLE, unreal.XWCM2DPresetRow.static_struct(), report)
    fill(presets_table, preset_rows(load('presets.json')), report)

    lib.save_directory(DEST, only_if_is_dirty=False, recursive=True)

    # Read everything back off the saved assets. A setter that silently no-ops,
    # or a JSON key the importer ignored, is indistinguishable from success
    # unless the values are fetched again.
    checks = []

    def check(label, got, want):
        checks.append((label, got, want, got == want))

    rig = unreal.load_asset(DEST + '/' + RIG_ASSET)
    nodes = getp(rig, 'nodes') if rig else []
    check('rig nodes', len(nodes), 43)
    if nodes:
        check('rig roots', sum(1 for n in nodes if str(getp(n, 'parent')) == 'None'), 1)
        check('rig paths unique', len({str(getp(n, 'path')) for n in nodes}), 43)
        # An unset TSoftObjectPtr still stringifies to something non-empty, so
        # "is the string truthy" counted all 43. Compare against the empty forms.
        def has_soft(v):
            t = str(v).strip()
            return t not in ('', 'None', 'None.None')
        check('rig rotated nodes',
              sum(1 for n in nodes if abs(getp(n, 'rotation').pitch) > 1e-6), 8)
        check('rig default sprites',
              sum(1 for n in nodes if has_soft(getp(n, 'default_sprite'))), 19)
        check('rig nodes with renderer',
              sum(1 for n in nodes if getp(n, 'b_has_renderer')), 36)
        shadow = [n for n in nodes if str(getp(n, 'name')) == 'Shadow']
        check('Shadow alpha kept', round(getp(shadow[0], 'default_alpha'), 3) if shadow else None, 0.333)

    # Read the tables back column by column.
    #
    # NOT via export_data_table_to_json_string: on these rows it trips an engine
    # assertion (Stack.Top() == EJson::Object in JsonWriter.h) and takes the
    # process down. That is a bug in the exporter, not in the data -- the import
    # side reported "0 Problems" -- but appError cannot be caught from Python,
    # so the call has to be avoided rather than guarded.
    dtfl = unreal.DataTableFunctionLibrary

    def column(table, name):
        try:
            return [str(v) for v in dtfl.get_data_table_column_as_string(table, name)]
        except Exception as exc:
            report.append('column %s unreadable: %s' % (name, exc))
            return []

    pt = unreal.load_asset(DEST + '/' + PARTS_TABLE)
    part_rows = [str(n) for n in dtfl.get_data_table_row_names(pt)] if pt else []
    check('parts rows', len(part_rows), 18)
    check('parts row names', sorted(part_rows) == sorted(PARTS_TYPE_NAMES), True)

    counts = column(pt, 'PartCount')
    check('parts total', sum(int(v) for v in counts if v.lstrip('-').isdigit()), 426)

    # The nested Renderers column comes back as serialised text; counting the
    # asset paths inside it is a crude but honest check that every sprite
    # reference survived the round trip.
    rend = column(pt, 'Renderers')
    check('sprite refs in table',
          sum(s.count('/Game/XW/CharacterMaker2D/Sprites/') for s in rend), 450)
    bow_text = next((s for s, n in zip(rend, part_rows) if n == 'Bow'), '')
    check('Bow renderer nodes in row',
          all(k in bow_text for k in ('Bow_Line_Up', 'Bow_Line_Down')), True)
    check('Bow part 0 present', 'FA_WP_Main_Bow_001_WoodGreen' in bow_text, True)

    prt = unreal.load_asset(DEST + '/' + PRESETS_TABLE)
    preset_rows_back = [str(n) for n in dtfl.get_data_table_row_names(prt)] if prt else []
    check('preset rows', len(preset_rows_back), 10)
    pcol = column(prt, 'Parts')
    check('preset part rows', sum(s.count('Type=') for s in pcol), 180)
    check('preset clamped rows',
          sum(s.count('bClamped=True') for s in pcol), 4)
    ccol = column(prt, 'Colors')
    check('preset colour rows', sum(s.count('Target=') for s in ccol), 40)

    unreal.log('')
    width = max(len(c[0]) for c in checks)
    for label, got, want, ok in checks:
        unreal.log('  %-*s %6s / %-6s %s' % (width, label, got, want, 'ok' if ok else 'MISMATCH'))
    failed = [c for c in checks if not c[3]]

    if report:
        unreal.log('')
        unreal.log('NOTES (%d):' % len(report))
        for line in report:
            unreal.log('  ' + line)

    unreal.log('')
    if failed:
        unreal.log_warning('S2 DATA: %d CHECK(S) FAILED' % len(failed))
    else:
        unreal.log('S2 DATA: all %d checks passed' % len(checks))
    unreal.log('======================================')


main()
