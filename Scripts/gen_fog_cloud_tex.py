"""迷雾云海的云贴图（计划 DevDocs/5-Flow/Plans/迷雾.md F-4a；做法照 MarxZYWang《SLG 大地图迷雾实现思路》：一张云贴图取两次、反向流动）。

不下载素材，程序生成一张 1024 × 1024 四方连续的图，存到 ArtGen/fog/fog_cloud.png：
  R —— 烘好的明暗：云团高度场算法线，光从 SunDir（同 M_XWFogCloud 的默认值，世界 −X、+Y 上方）打下来，凹处压暗；
  G —— 厚度（0 薄 ~ 1 厚），材质拿它让边缘的薄处先透；
  B —— 另一层不相关的噪声，给遮罩扭动用。
云团 = 六个八度的 billow 噪声（顶上圆、谷里尖）、坐标扭过、按大块覆盖率调高低，团间的缝压暗；都按周期算，左右上下无缝。

用系统 Python 跑（UE 里的 Python 没有 numpy），导入在 Scripts/create_xw_fog_cloud.py：
py -3 Scripts/gen_fog_cloud_tex.py
"""
import os

import numpy as np
from PIL import Image

N = 1024
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'ArtGen', 'fog')
SUN = np.array([-0.45, 0.45, 0.77])   # 同 M_XWFogCloud 的 SunDir；贴图 x = 世界 X、y = 世界 Y


def spectral(rng, lo, hi, beta):
    """周期频谱噪声：频率 lo ~ hi 圈 / 张，振幅 ∝ 1 / f^beta，归一到 0 ~ 1"""
    f = np.fft.fftfreq(N) * N
    fx, fy = np.meshgrid(f, f)
    r = np.sqrt(fx * fx + fy * fy)
    amp = np.where((r >= lo) & (r <= hi), 1.0 / np.maximum(r, 1.0) ** beta, 0.0)
    phase = np.exp(2j * np.pi * rng.random((N, N)))
    v = np.real(np.fft.ifft2(amp * phase))
    return (v - v.min()) / (v.max() - v.min())


def blur(v, r):
    """周期高斯模糊（频域），r 为像素"""
    f = np.fft.fftfreq(N)
    fx, fy = np.meshgrid(f, f)
    return np.real(np.fft.ifft2(np.fft.fft2(v) * np.exp(-2.0 * (np.pi * r) ** 2 * (fx * fx + fy * fy))))


def norm(v):
    return (v - v.min()) / (v.max() - v.min())


def sample(v, x, y):
    """周期双线性取样，x / y 为像素坐标（可越界）"""
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    tx, ty = x - x0, y - y0
    x0 %= N; y0 %= N
    x1, y1 = (x0 + 1) % N, (y0 + 1) % N
    return (v[y0, x0] * (1 - tx) + v[y0, x1] * tx) * (1 - ty) + (v[y1, x0] * (1 - tx) + v[y1, x1] * tx) * ty


rng = np.random.default_rng(20261029)
# 云团：billow（|2v − 1|，顶上圆、谷里尖 = 云团挤在一起的缝）六个八度相加，低八度权重大
height = np.zeros((N, N))
for o, f in enumerate((2, 4, 8, 16)):
    v = spectral(rng, f * 0.7, f * 2.2, 1.0)
    height += 0.5 ** o * np.abs(2.0 * v - 1.0) ** 0.8
height = norm(height)
# 坐标扭一下：云团带卷、不成颗粒（周期噪声扭周期图，仍然无缝）
wx, wy = spectral(rng, 1, 4, 1.5), spectral(rng, 1, 4, 1.5)
yy, xx = np.mgrid[0:N, 0:N].astype(float)
height = sample(height, xx + (wx - 0.5) * 70.0, yy + (wy - 0.5) * 70.0)
cover = spectral(rng, 1, 3, 1.5)                # 大块：这里云多还是少
height = norm(height * (0.55 + 0.45 * cover))
height = blur(height, 1.5) * 0.05               # 高度按一张的宽度算：一张 2400 厘米、起伏约 120 厘米

# 法线：高度与 x / y 同一单位（一张的宽度），中心差分（周期）；按模糊过的高度算 —— 光在云里散开，明暗是软的
soft = blur(height, 5.0)
gx = (np.roll(soft, -1, axis=1) - np.roll(soft, 1, axis=1)) * 0.5 * N
gy = (np.roll(soft, -1, axis=0) - np.roll(soft, 1, axis=0)) * 0.5 * N
n = np.stack([-gx, -gy, np.ones_like(height)], axis=-1)
n /= np.linalg.norm(n, axis=-1, keepdims=True)
sun = SUN / np.linalg.norm(SUN)
ndl = np.clip(n @ sun, -1.0, 1.0)
lit = (ndl * 0.5 + 0.5) ** 1.3                  # 包裹光：背光面不死黑
cavity = np.clip((blur(height, 8) - height) * 60.0, 0.0, 1.0)   # 团与团之间的缝压暗
shade = norm(lit * (1.0 - 0.45 * cavity) * (0.7 + 0.3 * blur(norm(height), 24.0)))   # 大团整体比团间亮
height = norm(height)

warp = spectral(rng, 3.0, 24.0, 1.0)

os.makedirs(OUT, exist_ok=True)
img = np.stack([shade, height, warp], axis=-1)
Image.fromarray(np.round(img * 255.0).astype(np.uint8), 'RGB').save(os.path.join(OUT, 'fog_cloud.png'))
print('fog_cloud.png written', N, 'x', N)
