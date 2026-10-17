"""画风对比小样（R-1）：程序生成像素地表与崖壁贴图。

步骤总表 DevDocs/5-Flow/Plans/画风对比小样.md。
每张 64 × 64、四方连续、限定调色板；按 1 像素 = 4 厘米铺，一张覆盖 256 厘米。
输出到 RawAssets/ArtStyle/tex/（不进 Git，重跑本脚本即可还原）；小样 Actor 运行时直接读 PNG。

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
    v = tile_noise() * 0.75 + rng.random((N, N)) * 0.25
    img = quantize(v, [(52, 86, 46), (70, 112, 54), (92, 138, 62), (122, 164, 76)], [0.3, 0.52, 0.74])
    # 草簇：竖向 2 ~ 3 像素的深色 / 亮色短笔
    for _ in range(70):
        x, y = rng.integers(0, N, size=2)
        col = (44, 74, 40) if rng.random() < 0.6 else (148, 186, 92)
        for k in range(rng.integers(2, 4)):
            img[(y - k) % N, x] = col
    return img


def sand():
    v = tile_noise(base=1) * 0.8 + rng.random((N, N)) * 0.2
    img = quantize(v, [(170, 142, 98), (192, 166, 116), (212, 188, 138), (230, 210, 160)], [0.28, 0.5, 0.72])
    img = speckle(img, 0.02, (150, 124, 86))
    return speckle(img, 0.012, (242, 226, 182))


def snow():
    v = tile_noise(base=1) * 0.85 + rng.random((N, N)) * 0.15
    img = quantize(v, [(170, 184, 206), (200, 210, 226), (226, 232, 242), (246, 248, 252)], [0.22, 0.45, 0.7])
    return speckle(img, 0.006, (255, 255, 255))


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


for name, fn in [('grass', grass), ('sand', sand), ('snow', snow), ('cliff', cliff)]:
    save(name, fn())
print(f'textures -> {OUT}')
