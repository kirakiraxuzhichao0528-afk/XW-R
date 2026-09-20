"""Can the voxel tiles stand in for the originals by adjusting constants?

Bounds alone showed the voxel set is one voxel (2 cm) larger and its top sits at
+2.3 instead of 0. Whether that is fixable with a per-set scale and Z offset
depends on three things the bounding box cannot tell us:

  1. Where is the top SURFACE - is there a dominant flat plane, or is the top
     ragged? The stacking math needs a single top height.
  2. What is the top face's inradius? The river carve compares LocalPosition
     against `HexInRadius` (95 for the original), so a wrong value cuts the
     channel in the wrong place.
  3. Is the shell hollow? Carving a notch out of a hollow shell with a
     single-sided material shows straight through the tile.
"""
import math

import unreal

PAIRS = [
    ('hex_grass', '/Game/XW/KayKit/Tiles/Base/hex_grass',
     '/Game/XW/KayKitVoxel/Tiles/Base/hex_grass/StaticMeshes/hex_grass'),
    ('hex_grass_bottom', '/Game/XW/KayKit/Tiles/Base/hex_grass_bottom',
     '/Game/XW/KayKitVoxel/Tiles/Base/hex_grass_bottom/StaticMeshes/hex_grass_bottom'),
    ('hex_water', '/Game/XW/KayKit/Tiles/Base/hex_water',
     '/Game/XW/KayKitVoxel/Tiles/Base/hex_water/StaticMeshes/hex_water'),
]


def log(m):
    unreal.log_warning('XW_FIT %s' % m)


def verts_of(path):
    m = unreal.EditorAssetLibrary.load_asset(path)
    if not m:
        return None, None
    out = []
    tris = []
    for sec in range(m.get_num_sections(0)):
        try:
            v, t, _n, _uv, _g = (
                unreal.ProceduralMeshLibrary.get_section_from_static_mesh(
                    m, 0, sec))
        except Exception:
            continue
        base = len(out)
        out.extend(v)
        tris.extend(int(i) + base for i in t)
    return out, tris


for label, orig_path, vox_path in PAIRS:
    log('======== %s' % label)
    for setname, path in (('原始', orig_path), ('体素', vox_path)):
        v, t = verts_of(path)
        if not v:
            log('  %-5s <missing %s>' % (setname, path))
            continue

        zs = sorted(p.z for p in v)
        zmax = zs[-1]

        # 1. top-surface histogram: how much of the mesh sits near the top
        bins = {}
        for p in v:
            bins[round(p.z)] = bins.get(round(p.z), 0) + 1
        top_bins = sorted((z for z in bins if z >= zmax - 6), reverse=True)
        hist = '  '.join('z=%+d:%d' % (z, bins[z]) for z in top_bins[:6])
        log('  %-5s zmax=%+.2f   顶部分布 %s' % (setname, zmax, hist))

        # 2. top-face inradius: the smallest distance from the axis to the
        #    boundary of the top plane, which is what the carve compares against
        top_z = max(bins, key=lambda z: (z >= zmax - 4, bins[z]))
        near_top = [p for p in v if abs(p.z - top_z) <= 1.5]
        if near_top:
            # inradius of a pointy-top hexagon = max |x| over the top ring
            inr = max(abs(p.x) for p in near_top)
            circ = max(math.hypot(p.x, p.y) for p in near_top)
            log('        顶面 z≈%+d  顶点数=%-6d 内切圆≈%.2f 外接圆≈%.2f'
                % (top_z, len(near_top), inr, circ))

        # 3. hollow? count vertices well inside the outer hull
        inner = sum(1 for p in v
                    if abs(p.x) < inr - 6 and abs(p.y) < inr - 6
                    and zs[0] + 6 < p.z < zmax - 6)
        log('        壳内部顶点（距外壳 >6cm）= %d / %d  %s'
            % (inner, len(v), '← 有内部几何' if inner else '← 无内部几何'))

log('---- DONE ----')
