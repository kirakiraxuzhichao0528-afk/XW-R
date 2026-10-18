"""程序生成像素地表与崖壁贴图（占位，美术总纲 A1-01 / A0-04）。

每张 64 × 64、四方连续、限定调色板；按 1 像素 = 4 厘米铺，一张覆盖 256 厘米。
输出两份：
  RawAssets/ArtStyle/tex/*.png        画风对比小样用（不进 Git，运行时直接读）
  ArtGen/pixel/terrain_avg.png        图集每格的平均色（一行 11 像素，远景渐变用）
  ArtGen/pixel/terrain_atlas.png      游戏地图的地表图集（进 Git，`create_xw_pixel_terrain.py` 导入成资产）：
                                      一行 11 格，顺序 = ETerrainType（草原 平原 沙漠 苔原 雪原 海岸 大洋 湖泊）+ 崖壁 + 沙滩 + 河水
配色依据美术总纲第三节（惠特克群系）；正式贴图找到后替换图集里对应的格即可。

Usage:
  py -3 Scripts/art_style_textures.py
"""
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'RawAssets' / 'ArtStyle' / 'tex'
N = 64
rng = np.random.default_rng(20261018)


def tile_noise(octaves=4, base=2, persistence=0.55):
    """四方连续的分形噪声：整数频率的正弦叠加，值域 0..1。"""
    y, x = np.mgrid[0:N, 0:N] / N
    v = np.zeros((N, N))
    amp = 1.0
    for o in range(octaves):
        f = base * 2 ** o
        for _ in range(3):
            fx, fy = rng.integers(-f, f + 1, size=2)
            if fx == 0 and fy == 0:
                fx = f
            ph = rng.uniform(0, 2 * np.pi)
            v += amp * np.sin(2 * np.pi * (fx * x + fy * y) + ph)
        amp *= persistence
    return (v - v.min()) / (v.max() - v.min())


def calm(dark_p=0.10, light_p=0.10):
    """干净的地表底（L-4f，2026-10-18 用户：远看糊，HD-2D 那样清楚）：大部分像素是同一种底色，
    只零星点缀深 / 亮两档。不再叠低频噪声——一张图覆盖 256 厘米、约一格重复一次，大块深浅斑远看像格子被。
    返回 0 深 / 1 底 / 2 亮 三档的下标图"""
    v = tile_noise(octaves=2, base=6) * 0.35 + rng.random((N, N)) * 0.65
    lo, hi = np.quantile(v, [dark_p, 1 - light_p])
    return np.digitize(v, [lo, hi])


def tones(idx, palette):
    return np.array(palette, dtype=np.uint8)[idx]


def quantize(v, palette, cuts):
    idx = np.digitize(v, cuts)
    return np.array(palette, dtype=np.uint8)[idx]


def speckle(img, mask_p, color):
    m = rng.random((N, N)) < mask_p
    img[m] = color
    return img


def save(name, img):
    OUT.mkdir(parents=True, exist_ok=True)
    Image.fromarray(img, 'RGB').save(OUT / f'{name}.png')


def grass():
    img = tones(calm(), [(68, 108, 52), (86, 132, 60), (106, 152, 70)])
    # 草簇：竖向 2 ~ 3 像素的深色 / 亮色短笔
    for _ in range(40):
        x, y = rng.integers(0, N, size=2)
        col = (44, 74, 40) if rng.random() < 0.6 else (148, 186, 92)
        for k in range(rng.integers(2, 4)):
            img[(y - k) % N, x] = col
    return img


def sand():
    img = tones(calm(0.08, 0.08), [(186, 158, 110), (204, 178, 128), (220, 198, 148)])
    img = speckle(img, 0.012, (150, 124, 86))
    return speckle(img, 0.012, (242, 226, 182))


def snow():
    img = tones(calm(0.08, 0.06), [(196, 206, 224), (220, 228, 240), (240, 244, 250)])
    return speckle(img, 0.004, (255, 255, 255))


def cliff():
    y = np.mgrid[0:N, 0:N][0] / N
    strata = (np.sin(2 * np.pi * (y * 6 + tile_noise(octaves=2, base=1) * 0.6)) + 1) / 2
    v = strata * 0.6 + tile_noise() * 0.4
    img = quantize(v, [(62, 54, 54), (86, 76, 72), (112, 100, 92), (140, 128, 116)], [0.3, 0.52, 0.75])
    # 横向裂缝
    for _ in range(18):
        x0, y0 = rng.integers(0, N, size=2)
        for k in range(rng.integers(3, 8)):
            img[y0 % N, (x0 + k) % N] = (44, 38, 40)
    return img


def plains():
    img = tones(calm(), [(134, 140, 68), (154, 156, 80), (174, 172, 94)])
    for _ in range(32):                       # 丛生的针茅：浅色短笔
        x, y = rng.integers(0, N, size=2)
        for k in range(rng.integers(2, 4)):
            img[(y - k) % N, (x + k // 2) % N] = (212, 202, 132)
    return img


def grassland():
    img = grass()
    img = speckle(img, 0.006, (236, 232, 170))   # 野花
    return speckle(img, 0.004, (222, 160, 196))


def tundra():
    img = tones(calm(), [(104, 98, 82), (122, 114, 96), (140, 132, 112)])
    img = speckle(img, 0.018, (112, 128, 96))    # 苔藓、地衣
    return speckle(img, 0.01, (176, 178, 150))


def seabed(palette):
    v = tile_noise(base=1) * 0.8 + rng.random((N, N)) * 0.2
    return quantize(v, palette, [0.3, 0.55, 0.78])


def beach():
    img = tones(calm(0.08, 0.08), [(214, 196, 150), (228, 212, 168), (240, 228, 188)])
    return speckle(img, 0.01, (184, 162, 120))


def river():
    y, x = np.mgrid[0:N, 0:N] / N
    v = (np.sin(2 * np.pi * (x * 3 + y * 1)) + np.sin(2 * np.pi * (x * 1 - y * 4) + 1.3)) * 0.25 + 0.5
    v = v * 0.7 + rng.random((N, N)) * 0.3
    return quantize(v, [(40, 82, 132), (56, 106, 160), (76, 132, 184), (150, 196, 226)], [0.3, 0.58, 0.86])


for name, fn in [('grass', grass), ('sand', sand), ('snow', snow), ('cliff', cliff)]:
    save(name, fn())
print(f'textures -> {OUT}')

# 游戏地图的地表图集
cells = [grassland(), plains(), sand(), tundra(), snow(),
         seabed([(150, 172, 150), (170, 188, 160), (190, 202, 170), (210, 216, 184)]),   # 海岸：浅海底
         seabed([(44, 62, 82), (56, 76, 96), (70, 90, 110), (86, 106, 124)]),             # 大洋：深海底
         seabed([(84, 92, 64), (100, 108, 74), (118, 122, 86), (136, 138, 100)]),         # 湖泊：湖底
         cliff(), beach(), river()]
atlas = np.concatenate(cells, axis=1)
ATLAS = ROOT / 'ArtGen' / 'pixel'
ATLAS.mkdir(parents=True, exist_ok=True)
Image.fromarray(atlas, 'RGB').save(ATLAS / 'terrain_atlas.png')
# 每格的平均色（一行 11 像素）：远景渐变用（L-4f）
avg = np.stack([c.reshape(-1, 3).mean(axis=0) for c in cells])[None, :, :].round().astype(np.uint8)
Image.fromarray(avg, 'RGB').save(ATLAS / 'terrain_avg.png')
print(f'atlas {atlas.shape[1]}x{atlas.shape[0]} -> {ATLAS / "terrain_atlas.png"}')
