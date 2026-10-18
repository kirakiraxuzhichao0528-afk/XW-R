"""用代码拼的低模（计划 DevDocs/5-Flow/Plans/像素化3D落地.md L-4g ②）：素材库里没有的地貌装饰与民居。

每个模型由几种基础形体拼成（棱台 / 锥、方块、低面球、不规则板、火山口环），平面着色（每个三角形各用各的顶点与法线），
颜色全走一张调色板图 ArtGen/prim/palette.png（8 × 8 色块，每块 8 像素；最下一行是自发光色，材质里乘亮度）。
输出 ArtGen/prim/<名字>.glb（glTF 2.0：米、Y 朝上；导进 UE 后是厘米、Z 朝上），再用 Scripts/import_prim_models.py 导入。

尺寸直接按厘米写成游戏里的实际大小（MapDecor.csv 的缩放填 1 左右）。依据 A1-07：装饰不高过 40 厘米；
水上的（珊瑚、浮冰）以水面为 z = 0，一部分沉在水下。民居按装饰的比例先做（宽约 30 厘米），城市用时再缩放。

py -3 Scripts/gen_prim_models.py
"""
import json
import math
import random
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'ArtGen' / 'prim'

# ---------- 调色板 ----------
# (名字, RGB)；顺序即色块编号，第 56 号起（最下一行）是自发光色
PALETTE = [
    ('reed', (112, 140, 62)), ('reed_dark', (78, 104, 46)), ('reed_dry', (168, 150, 88)), ('cattail', (104, 66, 38)),
    ('coral_pink', (228, 112, 122)), ('coral_orange', (238, 150, 72)), ('coral_purple', (150, 92, 168)), ('coral_cream', (232, 214, 170)),
    ('ice_top', (236, 246, 250)), ('ice_side', (168, 210, 230)), ('ice_deep', (120, 172, 205)), ('snow', (248, 250, 252)),
    ('basalt', (56, 50, 56)), ('rock_ash', (112, 102, 96)), ('rock', (138, 130, 120)), ('mud', (118, 94, 74)),
    ('sulfur', (226, 206, 72)), ('sulfur_dark', (176, 150, 48)), ('steam', (236, 236, 236)), ('steam_shade', (204, 208, 212)),
    ('adobe', (204, 162, 112)), ('adobe_dark', (166, 126, 86)), ('adobe_light', (226, 194, 150)), ('wood', (132, 92, 56)),
    ('wood_dark', (88, 60, 40)), ('thatch', (192, 166, 96)), ('thatch_dark', (150, 126, 70)), ('sod', (96, 126, 60)),
    ('sod_dark', (72, 98, 46)), ('felt', (226, 216, 196)), ('felt_shade', (196, 184, 162)), ('felt_red', (168, 60, 50)),
    ('stone', (142, 140, 134)), ('door', (70, 50, 34)), ('window', (44, 40, 40)), ('log_end', (176, 136, 90)),
]
EMISSIVE = [('lava', (255, 112, 30)), ('lava_hot', (255, 196, 70)), ('ember', (214, 60, 22))]
COLS = 8
SWATCH = 8
INDEX = {}
for i, (name, _) in enumerate(PALETTE):
    INDEX[name] = i
for i, (name, _) in enumerate(EMISSIVE):
    INDEX[name] = 56 + i
assert len(PALETTE) <= 56


def write_palette(path):
    size = COLS * SWATCH
    pix = [[(255, 0, 255)] * size for _ in range(size)]
    for name, rgb in PALETTE + EMISSIVE:
        k = INDEX[name]
        cx, cy = (k % COLS) * SWATCH, (k // COLS) * SWATCH
        for y in range(cy, cy + SWATCH):
            for x in range(cx, cx + SWATCH):
                pix[y][x] = rgb
    raw = b''.join(b'\x00' + bytes(c for p in row for c in p) for row in pix)

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 2, 0, 0, 0)) \
        + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    path.write_bytes(png)


def swatch_uv(name):
    k = INDEX[name]
    # glTF 与 UE 的 UV 原点都在左上，Interchange 不翻 V（2026-10-18 实测：翻了就取到没用的品红色块）
    return ((k % COLS + 0.5) / COLS, (k // COLS + 0.5) / COLS)


# ---------- 网格 ----------
class Mesh:
    """平面着色：每个三角形三个独立顶点。坐标厘米、Z 朝上。"""

    def __init__(self):
        self.tris = []   # [(p0, p1, p2, colour)]

    def tri(self, a, b, c, col):
        self.tris.append((a, b, c, col))

    def quad(self, a, b, c, d, col):
        self.tri(a, b, c, col)
        self.tri(a, c, d, col)

    def poly(self, ring, col):
        """凸多边形扇形三角化（按逆时针看是正面）"""
        for i in range(1, len(ring) - 1):
            self.tri(ring[0], ring[i], ring[i + 1], col)


def ring_pts(cx, cy, z, r, n, rot=0.0, jitter=0.0, rng=None):
    pts = []
    for i in range(n):
        a = rot + 2 * math.pi * i / n
        rr = r * (1 + (rng.uniform(-jitter, jitter) if rng and jitter else 0))
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a), z))
    return pts


def frustum(m, base, top, side_col, top_col=None, bottom_col=None):
    """两圈点数相同的棱台；top 可以是单点（锥）"""
    n = len(base)
    if len(top) == 1:
        for i in range(n):
            m.tri(base[i], base[(i + 1) % n], top[0], side_col)
    else:
        for i in range(n):
            j = (i + 1) % n
            m.quad(base[i], base[j], top[j], top[i], side_col)
        if top_col:
            m.poly(top, top_col)
    if bottom_col:
        m.poly(list(reversed(base)), bottom_col)


def prism(m, cx, cy, z0, z1, r0, r1, n, side_col, top_col=None, rot=0.0, lean=(0.0, 0.0), jitter=0.0, rng=None):
    base = ring_pts(cx, cy, z0, r0, n, rot, jitter, rng)
    if r1 <= 0:
        top = [(cx + lean[0], cy + lean[1], z1)]
    else:
        top = ring_pts(cx + lean[0], cy + lean[1], z1, r1, n, rot, jitter, rng)
    frustum(m, base, top, side_col, top_col or side_col)


def box(m, x0, y0, z0, x1, y1, z1, col, top_col=None, yaw=0.0, origin=(0.0, 0.0)):
    def r(x, y):
        c, s = math.cos(yaw), math.sin(yaw)
        return (origin[0] + x * c - y * s, origin[1] + x * s + y * c)

    b = [r(x0, y0), r(x1, y0), r(x1, y1), r(x0, y1)]
    base = [(x, y, z0) for x, y in b]
    top = [(x, y, z1) for x, y in b]
    frustum(m, base, top, col, top_col or col)


def blob(m, cx, cy, cz, rx, ry, rz, col, rng, jitter=0.15, top_col=None):
    """低面球：八面体细分一次，顶点随机推拉"""
    verts = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
    faces = [(0, 2, 4), (2, 1, 4), (1, 3, 4), (3, 0, 4), (2, 0, 5), (1, 2, 5), (3, 1, 5), (0, 3, 5)]
    cache = {}

    def mid(a, b):
        key = (min(a, b), max(a, b))
        if key not in cache:
            p = [(verts[a][k] + verts[b][k]) / 2 for k in range(3)]
            l = math.sqrt(sum(c * c for c in p))
            verts.append(tuple(c / l for c in p))
            cache[key] = len(verts) - 1
        return cache[key]

    sub = []
    for a, b, c in faces:
        ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
        sub += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
    scale = [1 + rng.uniform(-jitter, jitter) for _ in verts]
    pts = [(cx + v[0] * rx * s, cy + v[1] * ry * s, cz + v[2] * rz * s) for v, s in zip(verts, scale)]
    for a, b, c in sub:
        up = (pts[a][2] + pts[b][2] + pts[c][2]) / 3 > cz + rz * 0.45
        m.tri(pts[a], pts[b], pts[c], top_col if (top_col and up) else col)


def slab(m, cx, cy, z0, z1, r, n, top_col, side_col, rng, jitter=0.3, rot=0.0):
    """不规则板（浮冰）：底与顶同一圈轮廓，顶面稍内收"""
    angles = sorted(rot + 2 * math.pi * (i + rng.uniform(-0.3, 0.3)) / n for i in range(n))
    radii = [r * (1 + rng.uniform(-jitter, jitter)) for _ in range(n)]
    base = [(cx + rr * math.cos(a), cy + rr * math.sin(a), z0) for a, rr in zip(angles, radii)]
    top = [(cx + rr * 0.92 * math.cos(a), cy + rr * 0.92 * math.sin(a), z1) for a, rr in zip(angles, radii)]
    frustum(m, base, top, side_col, top_col)


# ---------- glb ----------
def write_glb(mesh, path):
    pos, nrm, uv = [], [], []
    for a, b, c, col in mesh.tris:
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        l = math.sqrt(sum(x * x for x in n)) or 1.0
        n = tuple(x / l for x in n)
        t = swatch_uv(col)
        for p in (a, b, c):
            # Z 朝上厘米 → glTF Y 朝上米：(x, y, z) → (x, z, -y)
            pos.append((p[0] / 100, p[2] / 100, -p[1] / 100))
            nrm.append((n[0], n[2], -n[1]))
            uv.append(t)
    count = len(pos)
    pbin = b''.join(struct.pack('<3f', *p) for p in pos)
    nbin = b''.join(struct.pack('<3f', *p) for p in nrm)
    tbin = b''.join(struct.pack('<2f', *p) for p in uv)
    blob_bytes = pbin + nbin + tbin
    mins = [min(p[k] for p in pos) for k in range(3)]
    maxs = [max(p[k] for p in pos) for k in range(3)]
    doc = {
        'asset': {'version': '2.0', 'generator': 'XW gen_prim_models.py'},
        'scene': 0, 'scenes': [{'nodes': [0]}],
        'nodes': [{'mesh': 0, 'name': path.stem}],
        'meshes': [{'name': path.stem, 'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}}]}],
        'buffers': [{'byteLength': len(blob_bytes)}],
        'bufferViews': [
            {'buffer': 0, 'byteOffset': 0, 'byteLength': len(pbin)},
            {'buffer': 0, 'byteOffset': len(pbin), 'byteLength': len(nbin)},
            {'buffer': 0, 'byteOffset': len(pbin) + len(nbin), 'byteLength': len(tbin)},
        ],
        'accessors': [
            {'bufferView': 0, 'componentType': 5126, 'count': count, 'type': 'VEC3', 'min': mins, 'max': maxs},
            {'bufferView': 1, 'componentType': 5126, 'count': count, 'type': 'VEC3'},
            {'bufferView': 2, 'componentType': 5126, 'count': count, 'type': 'VEC2'},
        ],
    }
    js = json.dumps(doc, separators=(',', ':')).encode('utf-8')
    js += b' ' * ((4 - len(js) % 4) % 4)
    blob_bytes += b'\x00' * ((4 - len(blob_bytes) % 4) % 4)
    out = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob_bytes))
    out += struct.pack('<II', len(js), 0x4E4F534A) + js
    out += struct.pack('<II', len(blob_bytes), 0x004E4942) + blob_bytes
    path.write_bytes(out)
    return len(mesh.tris), (maxs[1] - mins[1]) * 100


# ---------- 模型 ----------
def reeds(seed):
    """芦苇 / 香蒲一丛：底半径 2.8 厘米的细锥（2026-10-18 实测 1.6 在玩家最近视角下只剩几个暗点），一部分顶上带棕色蒲棒"""
    rng = random.Random(seed)
    m = Mesh()
    for i in range(rng.randint(8, 10)):
        a = rng.uniform(0, 2 * math.pi)
        d = rng.uniform(0, 11)
        x, y = d * math.cos(a), d * math.sin(a)
        h = rng.uniform(17, 27)
        lean = (rng.uniform(-3, 3), rng.uniform(-3, 3))
        col = rng.choice(['reed', 'reed', 'reed_dry', 'reed_dark'])
        prism(m, x, y, -2, h, 2.8, 0, 3, col, rot=rng.uniform(0, 3), lean=lean)
        if i % 3 == 0:
            t = h * 0.72
            f = t / h
            hx, hy = x + lean[0] * f, y + lean[1] * f
            prism(m, hx, hy, t - 5, t, 3.2, 3.0, 4, 'cattail', rot=0.4)
    return m


def coral_branch(seed):
    """枝状珊瑚：一团底座 + 几根斜伸的锥枝，下半截在水下"""
    rng = random.Random(seed)
    m = Mesh()
    main = rng.choice(['coral_pink', 'coral_orange'])
    blob(m, 0, 0, -3, 8, 7, 4, 'coral_cream', rng)
    for i in range(rng.randint(5, 7)):
        a = 2 * math.pi * i / 6 + rng.uniform(-0.4, 0.4)
        r = rng.uniform(1, 5)
        x, y = r * math.cos(a), r * math.sin(a)
        h = rng.uniform(7, 12)
        out = rng.uniform(3, 6)
        prism(m, x, y, -4, h, 2.0, 0, 4, main if i % 2 else 'coral_pink', rot=a,
              lean=(out * math.cos(a), out * math.sin(a)))
    return m


def coral_table(seed):
    """桌状珊瑚 + 脑珊瑚：一张斜放的薄盘、旁边一个压扁的球"""
    rng = random.Random(seed)
    m = Mesh()
    prism(m, 0, 0, -5, 4, 2.5, 2, 5, 'coral_cream')
    prism(m, 0, 0, 4, 6, 9, 11, 7, 'coral_purple', top_col='coral_purple', jitter=0.15, rng=rng)
    blob(m, 9, 4, -1, 6, 6, 4.5, 'coral_orange', rng, top_col='coral_orange')
    blob(m, -7, 6, -2, 4, 4, 3.5, 'coral_pink', rng)
    return m


def ice_floe(seed):
    """浮冰：一两块不规则的扁板，水面以上 3 厘米，侧面浅蓝"""
    rng = random.Random(seed)
    m = Mesh()
    slab(m, 0, 0, -5, 3, rng.uniform(20, 26), 7, 'ice_top', 'ice_side', rng)
    if seed % 2:
        slab(m, 30, 8, -4, 2, rng.uniform(9, 12), 6, 'ice_top', 'ice_side', rng)
    blob(m, rng.uniform(-6, 6), rng.uniform(-6, 6), 3, 6, 5, 2.5, 'snow', rng)
    return m


def volcano_crater(seed):
    """火山口：外坡棱台（灰烬色顶圈）+ 内壁 + 发光熔岩池；山体本身靠高度层，这里只是格心一个 30 厘米的口"""
    rng = random.Random(seed)
    m = Mesh()
    n = 9
    base = ring_pts(0, 0, -2, 44, n, 0.2, 0.12, rng)
    mid = ring_pts(0, 0, 18, 28, n, 0.2, 0.1, rng)
    rim = ring_pts(0, 0, 30, 17, n, 0.2, 0.08, rng)
    inner = ring_pts(0, 0, 24, 11, n, 0.2)
    frustum(m, base, mid, 'basalt')
    frustum(m, mid, rim, 'rock_ash')
    for i in range(n):
        j = (i + 1) % n
        m.quad(rim[i], rim[j], inner[j], inner[i], 'basalt')   # 内壁朝里向下
    m.poly(inner, 'lava')
    blob(m, 0, 0, 24.5, 7, 7, 1.2, 'lava_hot', rng, jitter=0.25)
    # 两道熔岩痕：贴着外坡的细条
    for a in (0.6, 3.4):
        p0 = (16.5 * math.cos(a), 16.5 * math.sin(a), 29.5)
        p1 = (30 * math.cos(a), 30 * math.sin(a), 15)
        w = 2.4
        dx, dy = -math.sin(a) * w, math.cos(a) * w
        lift = 0.6
        m.quad((p0[0] - dx, p0[1] - dy, p0[2] + lift), (p1[0] - dx, p1[1] - dy, p1[2] + lift),
               (p1[0] + dx, p1[1] + dy, p1[2] + lift), (p0[0] + dx, p0[1] + dy, p0[2] + lift), 'ember')
    return m


def geo_vent(seed):
    """地热口：低矮的泥土丘，口边硫磺结晶，上面一缕蒸汽（几团白色低面球）"""
    rng = random.Random(seed)
    m = Mesh()
    prism(m, 0, 0, -1, 6, 15, 6, 7, 'mud', top_col='rock_ash', jitter=0.15, rng=rng)
    prism(m, 0, 0, 6, 5, 6, 3, 7, 'sulfur_dark', top_col='window')
    for i in range(rng.randint(4, 6)):
        a = rng.uniform(0, 2 * math.pi)
        r = rng.uniform(7, 13)
        prism(m, r * math.cos(a), r * math.sin(a), 2, rng.uniform(5, 8), 1.6, 0, 4, 'sulfur', rot=a)
    z = 10
    for k in range(3 if seed % 2 else 4):
        s = 4 + k * 1.3
        blob(m, rng.uniform(-2, 2) + k * 1.5, rng.uniform(-2, 2), z, s, s, s * 0.8, 'steam', rng, top_col='steam_shade')
        z += s * 1.3
    return m


def house_adobe(seed):
    """荒漠夯土房（参照普韦布洛 / 北非土屋）：平顶、女儿墙、伸出的木梁头，上面叠一个小块"""
    rng = random.Random(seed)
    m = Mesh()
    box(m, -15, -12, 0, 15, 12, 15, 'adobe', top_col='adobe_light')
    for (x0, y0, x1, y1) in ((-15, -12, 15, -10.5), (-15, 10.5, 15, 12), (-15, -12, -13.5, 12), (13.5, -12, 15, 12)):
        box(m, x0, y0, 15, x1, y1, 17, 'adobe_dark')
    box(m, -13, -9, 15, 1, 8, 25, 'adobe', top_col='adobe_light')
    for x in (-10, -5, 0, 5, 10):
        box(m, x - 0.8, -14, 12.2, x + 0.8, -12, 13.8, 'wood_dark')
    for x in (-10, -6, -2):
        box(m, x - 0.7, -11, 22.4, x + 0.7, -9, 23.8, 'wood_dark')
    box(m, 4, -12.4, 0, 9, -11.8, 9, 'door')
    box(m, -9, -12.4, 6, -5, -11.8, 10, 'window')
    box(m, -8, -9.4, 18, -4, -8.8, 21, 'window')
    return m


def house_stilt(seed):
    """热带干栏屋：木桩架高、平台、竹木墙、出檐很深的陡坡草顶"""
    rng = random.Random(seed)
    m = Mesh()
    for x in (-11, 0, 11):
        for y in (-8, 8):
            box(m, x - 1.2, y - 1.2, 0, x + 1.2, y + 1.2, 11, 'wood_dark')
    box(m, -14, -11, 10, 14, 11, 12, 'wood')
    box(m, -11, -8, 12, 11, 8, 22, 'thatch_dark', top_col='thatch_dark')
    eave = [(-17, -13, 21), (17, -13, 21), (17, 13, 21), (-17, 13, 21)]
    ridge = [(-9, 0, 36), (9, 0, 36)]
    m.quad(eave[0], eave[1], ridge[1], ridge[0], 'thatch')
    m.quad(eave[2], eave[3], ridge[0], ridge[1], 'thatch')
    m.tri(eave[1], eave[2], ridge[1], 'thatch_dark')
    m.tri(eave[3], eave[0], ridge[0], 'thatch_dark')
    m.poly(list(reversed(eave)), 'wood_dark')
    box(m, -3, -8.4, 12, 3, -7.8, 20, 'door')
    for k in range(4):   # 梯子
        z = 2.5 + k * 2.6
        box(m, -3, -14 + k * 1.2, z, 3, -12.6 + k * 1.2, z + 0.8, 'wood')
    return m


def house_logsod(seed):
    """寒带原木草皮屋（参照北欧草顶木屋）：低矮原木墙，转角露出木头端，人字顶铺草皮，石砌烟囱"""
    rng = random.Random(seed)
    m = Mesh()
    box(m, -15, -11, 0, 15, 11, 13, 'wood')
    for z in (2.5, 6.5, 10.5):   # 原木的横缝
        box(m, -15.3, -11.3, z, 15.3, 11.3, z + 0.8, 'wood_dark')
    for x in (-15, 15):
        for y in (-11, 11):
            for z in (1, 5, 9):
                box(m, x - 1.8, y - 1.8, z, x + 1.8, y + 1.8, z + 2.6, 'log_end')
    e = [(-17, -13.5, 12), (17, -13.5, 12), (17, 13.5, 12), (-17, 13.5, 12)]
    r = [(-17, 0, 22), (17, 0, 22)]
    m.quad(e[0], e[1], r[1], r[0], 'sod')
    m.quad(e[2], e[3], r[0], r[1], 'sod')
    m.tri((-15, 11, 12.5), (-15, -11, 12.5), (-15, 0, 21), 'wood_dark')
    m.tri((15, -11, 12.5), (15, 11, 12.5), (15, 0, 21), 'wood_dark')
    m.poly(list(reversed(e)), 'wood_dark')
    for k in range(5):   # 草皮边上几簇草
        x = -14 + k * 7 + rng.uniform(-1, 1)
        prism(m, x, -13, 12, 15, 1.6, 0, 3, 'sod_dark')
    box(m, 8, 2, 14, 12, 6, 27, 'stone', top_col='window')
    box(m, -3, -11.4, 0, 3, -10.8, 9, 'door')
    return m


def yurt(seed):
    """毡帐（参照蒙古包）：圆筒围壁、中段一圈红色绑带、矮锥顶、顶上木圈、红门"""
    m = Mesh()
    n = 12
    prism(m, 0, 0, 0, 12, 16, 16, n, 'felt', top_col='felt')
    prism(m, 0, 0, 5, 7, 16.4, 16.4, n, 'felt_red')
    prism(m, 0, 0, 12, 20, 17.5, 3.5, n, 'felt_shade', top_col='wood')
    prism(m, 0, 0, 20, 21, 3.5, 3, n, 'wood', top_col='wood_dark')
    box(m, -3, -16.6, 0, 3, -15.9, 9, 'felt_red')
    return m


MODELS = [
    ('Prim_Reeds_A', reeds, 11), ('Prim_Reeds_B', reeds, 12),
    ('Prim_Coral_A', coral_branch, 21), ('Prim_Coral_B', coral_table, 22), ('Prim_Coral_C', coral_branch, 23),
    ('Prim_IceFloe_A', ice_floe, 31), ('Prim_IceFloe_B', ice_floe, 32),
    ('Prim_VolcanoCrater', volcano_crater, 41),
    ('Prim_GeoVent_A', geo_vent, 51), ('Prim_GeoVent_B', geo_vent, 52),
    ('Prim_House_Adobe', house_adobe, 61), ('Prim_House_Stilt', house_stilt, 62),
    ('Prim_House_LogSod', house_logsod, 63), ('Prim_Yurt', yurt, 64),
]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    write_palette(OUT / 'palette.png')
    for name, fn, seed in MODELS:
        tris, h = write_glb(fn(seed), OUT / (name + '.glb'))
        print('%-20s %4d tris  height %.0f cm' % (name, tris, h))


if __name__ == '__main__':
    main()
