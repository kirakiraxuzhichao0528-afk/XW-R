"""List the Python property names of the CM2D animation structs.

Run:
  UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="Scripts/probe_cm2d_anim_props.py"

Written instead of guessing a second time: the import failed on 'in_slope',
and the naming rule UE applies to struct fields is easier to read off the
engine than to infer.
"""
import unreal

for type_name in ('XWCM2DAnimKey', 'XWCM2DAnimCurve', 'XWCM2DAnimTrack',
                  'XWCM2DAnimClip', 'XWCM2DAnimEvent'):
    cls = getattr(unreal, type_name, None)
    unreal.log('=== %s ===' % type_name)
    if cls is None:
        unreal.log_warning('    not exposed to Python')
        continue
    inst = cls()
    names = [m for m in dir(inst) if not m.startswith('_')]
    unreal.log('    dir(): %s' % names)
    # Which of those actually behave as editor properties
    ok = []
    for n in names:
        try:
            inst.get_editor_property(n)
            ok.append(n)
        except Exception:
            pass
    unreal.log('    editor properties: %s' % ok)
