"""游戏地图的风格化地表（计划 DevDocs/5-Flow/Plans/_Done/低模地图美术.md M-3b；美术总纲 A1-01 地表混合、A1-02 平涂、A1-10 远景干净）。

用户 2026-10-19 定「甲：平涂加大尺度明暗」：每种地形一深一浅两色，按几米大小的平滑噪声混合（不按格重复），
零星点缀几处画上去的小色斑（远处淡掉）；地形交界是一条被噪声推弯的线；沙滩、河带、格线、崖壁沿用像素地表的距离规则。
借的思路：Godot「带过渡的六边形地块」（数据图存每格地形、噪声打乱交界，CC0）。

1. 生成两张小图（ArtGen/terrain/）并导入 /Game/XW/ArtStyle/：
   T_XWTerrainPalette —— 11 × 2：每列一种（ETerrainType 0 ~ 7 · 崖壁 · 沙滩 · 河水），第 0 行深色、第 1 行浅色；最近邻
   T_XWTerrainNoise   —— 256 × 256 四方连续的平滑值噪声，R / G / B 三个通道互不相关；双线性、带 mip、线性色
2. 生成 /Game/XW/ArtStyle/M_XWTerrain：输入沿用像素化尝试时的那一套（TileInfo 一格一像素：R 地形 · G 地貌 · B 河流边 · A 临水边）

2026-10-25 地图美术重做 R-8b：用户在地形样例（RawAssets/UIProto/terrain.html）里挑了「乙 · 手绘」（咩咩式笔触与阴影），
在甲上面加一层（参数 HandDrawn = 1 开，0 退回甲）：大块明暗斑、草地 / 沼泽的短草叶笔触、平原 / 苔原的干草点、沙漠风纹、雪地蓝紫影斑与闪点、
沼泽积水洼、河带流纹与岸边白沫、沙滩边更大的起伏、崖壁地层线、背光面偏紫（SunDir 是画阴影用的太阳方向，不是场景里的灯）；离远了细节淡掉（A1-10）

UnrealEditor-Cmd.exe XW.uproject -ExecutePythonScript="E:/epic/XW/Scripts/create_xw_terrain.py" -unattended -nopause
"""
import os
import struct
import zlib
import random
import math
import unreal

DIR = '/Game/XW/ArtStyle'
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'ArtGen', 'terrain')
DEFAULT_TEX = '/Engine/EngineResources/DefaultTexture'

# 每列：深色、浅色（sRGB）。顺序 = ETerrainType（草原 平原 沙漠 苔原 雪原 海岸 大洋 湖泊）+ 崖壁 + 沙滩 + 河水
# 画风重做（用户 2026-11-01 放行的地表样张 Scripts/three/style_ground.html 的色板）：四季各一套，顺序同上；每季一行深一行浅；最后一列是河床（河流 R-4：水面下看到的颜色，压深靠近海的深水色）
def _hx(h):
    return (int(h[1:3], 16), int(h[3:5], 16), int(h[5:7], 16))
#            草原                   平原                   沙漠                   苔原                   雪原                   海岸（浅海底）         大洋（深海底）         湖泊（湖底）           崖壁                   沙滩                   河水
_SEASONS = [
    ['#86a062/#97b06c', '#b0a85e/#bcb46c', '#d4945a/#dc9e5e', '#76927f/#82a08e', '#d8dce8/#e4e8f0', '#48aaa2/#4fb0a8', '#2a7884/#2d7f8a', '#3f8a86/#4a9a94', '#605550/#706458', '#dcc8a0/#ecdcb6', '#14344c/#1c425e'],   # 春
    ['#7c9a58/#86a062', '#b0a050/#bca85a', '#d08c54/#d8945a', '#70887a/#7a9486', '#d6d8e4/#e2e4ee', '#44a49c/#48aaa2', '#287280/#2a7884', '#3a8480/#44928c', '#605550/#706458', '#dcc8a0/#ecdcb6', '#14344c/#1c425e'],   # 夏
    ['#9a9054/#a49a5c', '#bc904a/#c89a52', '#c8844e/#d48c56', '#90805e/#9c8c6a', '#d8d6e0/#e4e2ec', '#409a94/#44a09a', '#286a7a/#2a7080', '#3a7c78/#448a84', '#605550/#706458', '#dcc8a0/#ecdcb6', '#14344c/#1c425e'],   # 秋
    ['#d4d2de/#e2e0ea', '#d6d0d6/#e4dfe4', '#c89868/#d4a070', '#dfe1e8/#eceef4', '#e6e6ee/#eeeef6', '#529c9e/#5aa6aa', '#2c6476/#2f6a7c', '#9cb4c4/#b8ccd8', '#605550/#706458', '#d8d2cc/#e8e2dc', '#14344c/#1c425e'],   # 冬（结冰的湖、河偏白）
]
PALETTE4 = [[tuple(_hx(c) for c in col.split('/')) for col in season] for season in _SEASONS]
PALETTE = PALETTE4[1]


def write_png(path, w, h, rows_rgb):
    raw = b''.join(b'\x00' + bytes(c for px in row for c in px) for row in rows_rgb)

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) \
        + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


def tile_value_noise(size, grid, seed):
    """四方连续的平滑值噪声：grid × grid 个随机点、smoothstep 插值，值 0 ~ 255"""
    rnd = random.Random(seed)
    g = [[rnd.random() for _ in range(grid)] for _ in range(grid)]
    out = []
    for y in range(size):
        fy = y / size * grid
        y0 = int(fy) % grid; y1 = (y0 + 1) % grid; ty = fy - int(fy); ty = ty * ty * (3 - 2 * ty)
        row = []
        for x in range(size):
            fx = x / size * grid
            x0 = int(fx) % grid; x1 = (x0 + 1) % grid; tx = fx - int(fx); tx = tx * tx * (3 - 2 * tx)
            a = g[y0][x0] + (g[y0][x1] - g[y0][x0]) * tx
            b = g[y1][x0] + (g[y1][x1] - g[y1][x0]) * tx
            row.append(a + (b - a) * ty)
        out.append(row)
    return out


os.makedirs(OUT, exist_ok=True)
pal_png = os.path.join(OUT, 'terrain_palette.png')
write_png(pal_png, len(PALETTE), 8, [row for season in PALETTE4 for row in ([c[0] for c in season], [c[1] for c in season])])   # 第 2s 行深、2s+1 行浅（s = 季节）

N = 256
chans = []
for seed, grids in ((1, (8, 16)), (2, (8, 16)), (3, (16, 32))):
    layers = [tile_value_noise(N, gsz, seed * 10 + k) for k, gsz in enumerate(grids)]
    chans.append([[0.65 * layers[0][y][x] + 0.35 * layers[1][y][x] for x in range(N)] for y in range(N)])
noise_png = os.path.join(OUT, 'terrain_noise.png')
write_png(noise_png, N, N, [[tuple(int(round(chans[c][y][x] * 255)) for c in range(3)) for x in range(N)] for y in range(N)])

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_tex(path, name, nearest, srgb, mips):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', path)
    t.set_editor_property('destination_path', DIR)
    t.set_editor_property('destination_name', name)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    tools.import_asset_tasks([t])
    tex = unreal.load_asset('%s/%s' % (DIR, name))
    assert tex, 'import failed: ' + path
    tex.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST if nearest else unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP if mips else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON if nearest else unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    tex.set_editor_property('srgb', srgb)
    eal.save_asset('%s/%s' % (DIR, name))
    return tex


palette = import_tex(pal_png, 'T_XWTerrainPalette', True, True, False)
noise = import_tex(noise_png, 'T_XWTerrainNoise', False, False, True)

HLSL = r'''
struct XWNoise
{
    float h21(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float vn(float2 p) { float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(h21(i), h21(i + float2(1.0, 0.0)), f.x), lerp(h21(i + float2(0.0, 1.0)), h21(i + float2(1.0, 1.0)), f.x), f.y); }
    float fbm(float2 p) { float s = 0.0; float a = 0.5; for (int i = 0; i < 4; i++) { s += a * vn(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
};
XWNoise nz;
float hand = HandDrawn;
float fade = 1.0 - smoothstep(1800.0, 4200.0, length(CamPos - WorldPos));   // 远处细节淡成平均色（A1-10）
float3 sunD = normalize(SunDir);
float R = HexRadius;
float apo = 0.8660254 * R;
// 到河道的距离（厘米，< 0 = 在水面下；河流 R-4，2026-11-01）：渲染器建图时烘的距离图，编码 d ∈ [−40, 87.5] → 0 ~ 1
float2 suv = (LocalPos.xy - SdfRect.xy) / max(float2(SdfRect.z, SdfSizeY), float2(1.0, 1.0));   // 向量参数进自定义节点只有 RGB，高度另走 SdfSizeY
float dRiv = (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) ? 99.0 : Texture2DSampleLevel(RiverSdf, RiverSdfSampler, suv, 0).r * 127.5 - 40.0;
float colStep = 1.7320508 * R;
float3 L = LocalPos;
float3 n = normalize(Normal);
const float cells = 11.0;
// 平滑噪声（噪声图一张有 8 ~ 16 个起伏，取样尺度 ÷ 8 ~ 16 才是起伏的大小）：
// 大尺度明暗（一个起伏约 2 ~ 4 米，不按格重复）、交界扰动（约 0.5 米）、沙滩 / 河带边缘的起伏（约 0.3 米）
// 2026-10-19 第一版取样尺度小了五倍，明暗成了半米的小斑、像迷彩
float big = Texture2DSample(NoiseTex, NoiseTexSampler, L.xy / 3200.0).r;
float2 edge = Texture2DSample(NoiseTex, NoiseTexSampler, L.xy / 500.0).rg - 0.5;
float wob = (Texture2DSample(NoiseTex, NoiseTexSampler, L.xy / 320.0).b - 0.5) * 2.0;
float fp = max(length(ddx(L)), length(ddy(L)));          // 一个屏幕像素盖住多少厘米

float sA = floor(Season), sB = fmod(sA + 1.0, 4.0), sT = Season - sA;   // 换季：两季的色板交叉过渡（画风重做）
float3 col;
if (n.z > 0.5)
{
    // 交界：坐标按噪声推弯后反算所在格 → 地形（尖顶 odd-r，与 AXWMapRenderer::LocalPointToTile 同一套）
    float2 q = L.xy + edge * 2.0 * NoiseCm;
    float qf = (0.57735027 * q.x - q.y / 3.0) / R;
    float rf = (0.66666667 * q.y) / R;
    float sf = -qf - rf;
    float rq = round(qf), rr = round(rf), rs = round(sf);
    float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
    if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
    float row = clamp(rr, 0.0, MapH - 1.0);
    float c = rq + floor(rr * 0.5);
    c = c - MapW * floor(c / MapW);
    float4 warped = Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(c, row) + 0.5) / float2(MapW, MapH), 0);
    float idx = round(warped.r * 255.0);
    float feat = round(warped.g * 255.0);   // EFeatureType：1 森林、2 雨林

    // 本格（不推弯）：河带、沙滩、格线
    qf = (0.57735027 * L.x - L.y / 3.0) / R;
    rf = (0.66666667 * L.y) / R;
    sf = -qf - rf;
    rq = round(qf); rr = round(rf); rs = round(sf);
    dq = abs(rq - qf); dr = abs(rr - rf); ds = abs(rs - sf);
    if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
    float c0 = rq + floor(rr * 0.5);
    float2 centre = float2((c0 + (abs(fmod(rr, 2.0)) > 0.5 ? 0.5 : 0.0)) * colStep, rr * 1.5 * R);
    float cw = c0 - MapW * floor(c0 / MapW);
    float4 own = Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(cw, clamp(rr, 0.0, MapH - 1.0)) + 0.5) / float2(MapW, MapH), 0);
    float waterBits = round(own.a * 255.0);
    float2 v = L.xy - centre;
    float dmin = 1e9, dbeach = 1e9;
    for (int D = 0; D < 6; D++)
    {
        float ang = -1.0471976 * D;                 // 与 EHexDirection 同序：东、东北、西北、西、西南、东南（北 = −Y）
        float d = apo - dot(v, float2(cos(ang), sin(ang)));
        dmin = min(dmin, d);
        float bit = exp2((float)D);
        if (fmod(floor(waterBits / bit), 2.0) > 0.5) { dbeach = min(dbeach, d); }
    }
    if (dbeach < BeachCm + wob * (hand > 0.5 ? 16.0 : 8.0)) { idx = 9.0; }
    if (dRiv < 0.0) { idx = 10.0; }                 // 水面下：河床（形状跟水面网格同一条中线）

    float u = (idx + 0.5) / cells;
    float3 dark = lerp(Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sA * 2.0 + 0.5) / 8.0), 0).rgb, Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sB * 2.0 + 0.5) / 8.0), 0).rgb, sT);
    float3 light = lerp(Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sA * 2.0 + 1.5) / 8.0), 0).rgb, Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sB * 2.0 + 1.5) / 8.0), 0).rgb, sT);
    col = lerp(dark, light, smoothstep(0.25, 0.75, big));
    // ---- 乙 · 手绘（R-8b，照 terrain.html 的乙画法）----
    if (hand > 0.5)
    {
        float2 p = L.xy;
        col *= 0.9 + 0.2 * nz.fbm(p * 0.0012 + 5.0);                       // 大块明暗斑
        if (idx == 0.0 || feat == 3.0)                                      // 草原、沼泽：短草叶笔触
        {
            float2 r = float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y);
            float stroke = smoothstep(0.78, 0.92, nz.vn(float2(r.x * 0.09, r.y * 0.025))) * fade;
            col = lerp(col, dark * 0.78, stroke * 0.55);
            col = lerp(col, light * 1.12, smoothstep(0.82, 0.95, nz.vn(p * 0.07 + 3.0)) * 0.35 * fade);
        }
        else if (idx == 1.0 || idx == 3.0)                                  // 平原、苔原：干草点
        {
            float3 hay = idx == 1.0 ? float3(0.672, 0.552, 0.223) : float3(0.305, 0.287, 0.184);   // sRGB (214,196,130) / (150,146,120)
            col = lerp(col, hay, smoothstep(0.8, 0.95, nz.vn(p * 0.08)) * 0.5 * fade);
        }
        else if (idx == 2.0)                                                // 沙漠：风纹
        {
            float sr = sin(p.x * 0.055 + p.y * 0.02 + nz.fbm(p * 0.004) * 9.0);
            col = lerp(col, dark * 0.9, smoothstep(0.82, 0.98, sr) * 0.55 * fade);
        }
        else if (idx == 4.0)                                                // 雪原：蓝紫影斑、零星闪点
        {
            col = lerp(col, float3(0.552, 0.617, 0.838), smoothstep(0.5, 0.75, nz.fbm(p * 0.003 + 9.0)) * 0.6);   // sRGB (196,206,236)
            col = lerp(col, float3(1.0, 1.0, 1.0), step(0.985, nz.h21(floor(p * 0.5))) * fade * 0.6);
        }
        if (feat == 3.0 && idx < 8.0)                                       // 沼泽：积水洼，水面有一点流光
        {
            float pud = smoothstep(0.58, 0.62, nz.fbm(p * 0.006 + 2.0));
            col = lerp(col, float3(0.027, 0.093, 0.107) + 0.08 * smoothstep(0.9, 0.96, frac(nz.vn(p * 0.02 + Time * 0.1) * 5.0)), pud);   // sRGB (46,86,92)
        }
        if (idx == 10.0) { col = lerp(light, dark, saturate(-dRiv / 12.0)); }   // 河床：岸边略浅、往里压深（流纹、白沫交给水面材质）
    }
    if (idx < 9.5 && dRiv >= 0.0 && dRiv < WetCm) { col *= lerp(0.62, 1.0, smoothstep(0.0, WetCm, dRiv)); }   // 水外一圈湿土
    // 地面按地貌染一层（低模地图美术 M-7c；美术总纲第三节「地表质感」）：雨林深色湿土、温带林落叶层；沙滩、河带不染
    if (idx < 8.0)
    {
        if (feat == 2.0) { col = lerp(col, float3(0.034, 0.048, 0.016), 0.45); }        // sRGB (52, 62, 34)
        else if (feat == 1.0 && idx < 2.0) { col = lerp(col, float3(0.155, 0.162, 0.034), 0.22); }   // sRGB (110, 112, 52)；只染草原、平原上的温带林
    }
    // 区域格踩实的土（画风重做，用户 2026-11-02 定）：DistrictInfo 一格一像素 R = 有区域；本格 + 6 邻格按到格心的距离加权（同迷雾后处理）、
    // 坐标按噪声推弯 → 一团边缘晕开的土，相邻的区域连成一片，格边不露六边形
    if (idx < 8.0)
    {
        float2 qe = L.xy + (Texture2DSample(NoiseTex, NoiseTexSampler, L.xy / 900.0).rg - 0.5) * 2.0 * EarthWarp;
        float qf2 = (0.57735027 * qe.x - qe.y / 3.0) / R, rf2 = (0.66666667 * qe.y) / R, sf2 = -qf2 - rf2;
        float aq0 = round(qf2), ar0 = round(rf2), as0 = round(sf2);
        float dq2 = abs(aq0 - qf2), dr2 = abs(ar0 - rf2), ds2 = abs(as0 - sf2);
        if (dq2 > dr2 && dq2 > ds2) { aq0 = -ar0 - as0; } else if (dr2 > ds2) { ar0 = -aq0 - as0; }
        float2 nd[7] = { float2(0, 0), float2(1, 0), float2(1, -1), float2(0, -1), float2(-1, 0), float2(-1, 1), float2(0, 1) };
        float eacc = 0.0, ewsum = 0.0;
        for (int k = 0; k < 7; k++)
        {
            float aq = aq0 + nd[k].x, ar = ar0 + nd[k].y;
            float2 ctr = float2(R * (1.7320508 * aq + 0.8660254 * ar), R * 1.5 * ar);
            float w = smoothstep(R * 1.3, R * 0.35, length(qe - ctr));
            float v = 0.0;
            if (ar >= 0.0 && ar < MapH) { float cc = aq + floor(ar * 0.5); cc = cc - MapW * floor(cc / MapW); v = Texture2DSampleLevel(DistrictInfo, DistrictInfoSampler, (float2(cc, ar) + 0.5) / float2(MapW, MapH), 0).r; }
            eacc += v * w; ewsum += w;
        }
        float earthW = smoothstep(0.22, 0.62, eacc / max(ewsum, 1e-4));
        float3 E[4] = { float3(0.33, 0.20, 0.11), float3(0.30, 0.19, 0.10), float3(0.32, 0.19, 0.10), float3(0.62, 0.57, 0.58) };   // sRGB (154,124,92) 一类踩实的土，冬天压雪
        float3 earth = lerp(E[(int)sA], E[(int)sB], sT) * (0.86 + 0.28 * big);
        col = lerp(col, earth, earthW * 0.92);
    }
    // 零星的小色斑：40 厘米一格，约 6% 的格里画一个圆点，离远了淡掉（A1-10）
    float2 dc = floor(L.xy / 40.0);
    float h = frac(sin(dot(dc, float2(12.9898, 78.233))) * 43758.5453);
    if (h < 0.06 && idx < 8.0)
    {
        float2 dp = (dc + 0.25 + 0.5 * frac(h * float2(91.7, 37.3))) * 40.0;
        float rad = 4.0 + 4.0 * frac(h * 53.1);
        float k = saturate((rad - length(L.xy - dp)) / max(fp, 0.5)) * saturate(1.0 - (fp - 2.0) / 3.0);
        col = lerp(col, col * (frac(h * 17.0) > 0.5 ? 1.12 : 0.86), k);
    }
    // 领土边界（画风重做，用户 2026-11-02 定「甲 · 染边」，样张 Scripts/three/style_border.html）：DistrictInfo G = 归哪个文明的配色 + 1，
    // B = 六条边里哪几条是边界（位序同临水边）。量到最近一条边界边的距离：领土内 50 厘米淡染 → 9 厘米实线 → 最外 2.2 厘米深描边
    if (BorderOn > 0.5)
    {
        float4 ti = Texture2DSampleLevel(DistrictInfo, DistrictInfoSampler, (float2(cw, clamp(rr, 0.0, MapH - 1.0)) + 0.5) / float2(MapW, MapH), 0);
        float bown = round(ti.g * 255.0), bbits = round(ti.b * 255.0);
        if (bown > 0.5 && bbits > 0.5)
        {
            float dB = 1e9;
            for (int D2 = 0; D2 < 6; D2++)
            {
                if (fmod(floor(bbits / exp2((float)D2)), 2.0) > 0.5) { float ang2 = -1.0471976 * D2; dB = min(dB, apo - dot(v, float2(cos(ang2), sin(ang2)))); }
            }
            float3 cc = bown < 1.5 ? CivCol0 : bown < 2.5 ? CivCol1 : bown < 3.5 ? CivCol2 : CivCol3;
            col = lerp(col, cc, 0.42 * smoothstep(50.0, 8.0, dB));
            col = lerp(col, lerp(cc, float3(1.0, 1.0, 1.0), 0.08), step(dB, 9.0));
            col = lerp(col, cc * 0.12, step(dB, 2.2));
        }
    }
    // 格线：细，随远近加宽一点免得闪
    float gw = max(GridCm, fp * 0.8);
    col *= 1.0 - GridAlpha * saturate((gw - dmin) / max(fp, 0.5));
}
else
{
    // 崖壁：用崖上那一格的地表深色、压暗。河流 R-4（2026-11-01）起不再把挨到河的崖面整面画成水：
    // 河贴着崖脚走的地方只在崖脚画一道湿痕（Uv0.x = 离崖底的高度）；水帘、河口那一截（崖面落在水带里）整面湿
    float idx = 0.0;
    {
        float2 q = L.xy - n.xy * 6.0;
        float qf = (0.57735027 * q.x - q.y / 3.0) / R;
        float rf = (0.66666667 * q.y) / R;
        float sf = -qf - rf;
        float rq = round(qf), rr = round(rf), rs = round(sf);
        float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
        if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
        float c0 = rq + floor(rr * 0.5);
        float c = c0 - MapW * floor(c0 / MapW);
        idx = round(Texture2DSampleLevel(TileInfo, TileInfoSampler, (float2(c, clamp(rr, 0.0, MapH - 1.0)) + 0.5) / float2(MapW, MapH), 0).r * 255.0);
    }
    float shade = WallShade;
    if (dRiv < -5.0) { shade *= 0.62; }
    else if (dRiv < WetCm + 8.0) { shade *= lerp(0.55, 1.0, smoothstep(2.0, 16.0, Uv0.x)); }
    float u = (idx + 0.5) / cells;
    float3 dark = lerp(Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sA * 2.0 + 0.5) / 8.0), 0).rgb, Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sB * 2.0 + 0.5) / 8.0), 0).rgb, sT);
    float3 light = lerp(Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sA * 2.0 + 1.5) / 8.0), 0).rgb, Texture2DSampleLevel(Palette, PaletteSampler, float2(u, (sB * 2.0 + 1.5) / 8.0), 0).rgb, sT);
    // 侧面按高度有一点层次（像土层），不做条纹
    float strata = Texture2DSample(NoiseTex, NoiseTexSampler, float2(L.x + L.y, L.z * 3.0) / 300.0).g;
    col = lerp(dark, light, strata * 0.5) * shade;
    if (hand > 0.5)
    {
        // 乙：地层线；背光面偏紫、向阳面偏暖（咩咩式阴影，terrain.html lightIt 的乙）
        float strataL = smoothstep(0.45, 0.5, frac(L.z * 0.06 + nz.vn(L.xy * 0.01) * 0.6));
        col *= 0.86 + 0.14 * strataL;
        col *= lerp(float3(0.80, 0.74, 0.96), float3(1.03, 1.0, 0.95), smoothstep(-0.05, 0.55, dot(n, sunD)));
    }
}
return col;
'''

MAT_NAME = 'M_XWTerrain'
path = '%s/%s' % (DIR, MAT_NAME)
if eal.does_asset_exist(path):
    eal.delete_asset(path)
mat = tools.create_asset(MAT_NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
c.set_editor_property('code', HLSL)
c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
names = ['LocalPos', 'Normal', 'WallShade', 'HexRadius', 'MapW', 'MapH', 'NoiseCm', 'BeachCm', 'WetCm', 'GridAlpha', 'GridCm',
         'TileInfo', 'Palette', 'NoiseTex', 'HandDrawn', 'Time', 'CamPos', 'WorldPos', 'SunDir', 'RiverSdf', 'SdfRect', 'SdfSizeY', 'Uv0', 'Season', 'EarthWarp', 'DistrictInfo',
         'BorderOn', 'CivCol0', 'CivCol1', 'CivCol2', 'CivCol3']
inputs = []
for name in names:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    inputs.append(ci)
c.set_editor_property('inputs', inputs)

PARAM_EXPR = {}
lp = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, -500)
mel.connect_material_expressions(lp, '', c, 'LocalPos')
vn = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, -430)
mel.connect_material_expressions(vn, '', c, 'Normal')
y = -360
for name, value in [('WallShade', 0.8), ('HexRadius', 115.4701), ('MapW', 1.0), ('MapH', 1.0), ('NoiseCm', 22.0),
                    ('BeachCm', 26.0), ('WetCm', 7.0), ('GridAlpha', 0.12), ('GridCm', 1.5), ('SdfSizeY', 1.0), ('Season', 1.0), ('EarthWarp', 70.0), ('BorderOn', 0.0)]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', value)
    mel.connect_material_expressions(p, '', c, name)
    PARAM_EXPR[name] = p
    y += 70
for name, tex in [('TileInfo', unreal.load_asset(DEFAULT_TEX)), ('Palette', palette), ('NoiseTex', noise), ('RiverSdf', unreal.load_asset(DEFAULT_TEX)), ('DistrictInfo', unreal.load_asset('/Engine/EngineResources/Black'))]:
    p = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y)
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('texture', tex)
    mel.connect_material_expressions(p, '', c, name)
    y += 160
# 领土边界的四种文明配色（渲染器按 GetCityColorRGB 填线性值）
for i, colr in enumerate(((0.045, 0.147, 0.716), (0.061, 0.402, 0.080), (0.578, 0.045, 0.045), (0.791, 0.515, 0.032))):
    v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1100, y)
    v.set_editor_property('parameter_name', 'CivCol%d' % i)
    v.set_editor_property('default_value', unreal.LinearColor(colr[0], colr[1], colr[2], 1.0))
    m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -900, y)
    for ch, on in zip('rgba', (True, True, True, False)):
        m.set_editor_property(ch, on)
    mel.connect_material_expressions(v, '', m, '')
    mel.connect_material_expressions(m, '', c, 'CivCol%d' % i)
    y += 120
# 乙 · 手绘（R-8b）的输入
p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
p.set_editor_property('parameter_name', 'HandDrawn')
p.set_editor_property('default_value', 1.0)
mel.connect_material_expressions(p, '', c, 'HandDrawn')
for cls, pin in ((unreal.MaterialExpressionTime, 'Time'), (unreal.MaterialExpressionCameraPositionWS, 'CamPos'), (unreal.MaterialExpressionWorldPosition, 'WorldPos')):
    y += 70
    e = mel.create_material_expression(mat, cls, -900, y)
    mel.connect_material_expressions(e, '', c, pin)
y += 70
sun = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
sun.set_editor_property('parameter_name', 'SunDir')
sun.set_editor_property('default_value', unreal.LinearColor(0.45, -0.35, 0.82, 0.0))
sun_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -700, y)
sun_rgb.set_editor_property('r', True)
sun_rgb.set_editor_property('g', True)
sun_rgb.set_editor_property('b', True)
sun_rgb.set_editor_property('a', False)
mel.connect_material_expressions(sun, '', sun_rgb, '')
mel.connect_material_expressions(sun_rgb, '', c, 'SunDir')
# 河流 R-4（2026-11-01）：到河道的距离图所在的矩形（局部坐标 minX, minY, sizeX；sizeY 走标量 SdfSizeY）；崖壁顶点 UV.x = 离崖底的高度
y += 70
rect = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
rect.set_editor_property('parameter_name', 'SdfRect')
rect.set_editor_property('default_value', unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
mel.connect_material_expressions(rect, '', c, 'SdfRect')
y += 70
uv0 = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, y)
mel.connect_material_expressions(uv0, '', c, 'Uv0')
mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
# 深渊（画风重做，用户 2026-11-01 定）：没见过的格子整格挖空，露出下面的深渊（迷雾后处理画）。迷雾图同 M_XWFogPost：一格一像素，G = 见过。
# 墙（格边的崖）按法线往里挪 3 厘米再判格：墙属于高的那格
SEEN_HLSL = r'''
if (FogOn < 0.5) { return 1.0; }
float R = HexRadius;
float2 q = LocalPos.xy - normalize(Normal).xy * 3.0;
float qf = (0.57735027 * q.x - q.y / 3.0) / R;
float rf = (0.66666667 * q.y) / R;
float sf = -qf - rf;
float rq = round(qf), rr = round(rf), rs = round(sf);
float dq = abs(rq - qf), dr = abs(rr - rf), ds = abs(rs - sf);
if (dq > dr && dq > ds) { rq = -rr - rs; } else if (dr > ds) { rr = -rq - rs; }
if (rr < 0.0 || rr > MapH - 1.0) { return 0.0; }
float c = rq + floor(rr * 0.5);
c = c - MapW * floor(c / MapW);
return Texture2DSampleLevel(FogInfo, FogInfoSampler, (float2(c, rr) + 0.5) / float2(MapW, MapH), 0).g;
'''
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
seen = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 400)
seen.set_editor_property('code', SEEN_HLSL)
seen.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
seen_inputs = []
for name in ['LocalPos', 'Normal', 'HexRadius', 'MapW', 'MapH', 'FogInfo', 'FogOn']:
    ci = unreal.CustomInput()
    ci.set_editor_property('input_name', name)
    seen_inputs.append(ci)
seen.set_editor_property('inputs', seen_inputs)
mel.connect_material_expressions(lp, '', seen, 'LocalPos')
mel.connect_material_expressions(vn, '', seen, 'Normal')
fog_tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -900, y + 400)
fog_tex.set_editor_property('parameter_name', 'FogInfo')
fog_tex.set_editor_property('texture', unreal.load_asset(DEFAULT_TEX))
mel.connect_material_expressions(fog_tex, '', seen, 'FogInfo')
fog_on = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y + 560)
fog_on.set_editor_property('parameter_name', 'FogOn')
fog_on.set_editor_property('default_value', 0.0)
mel.connect_material_expressions(fog_on, '', seen, 'FogOn')
for name in ['HexRadius', 'MapW', 'MapH']:
    mel.connect_material_expressions(PARAM_EXPR[name], '', seen, name)
mel.connect_material_property(seen, '', unreal.MaterialProperty.MP_OPACITY_MASK)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 200)
rough.set_editor_property('r', 1.0)
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(mat)
eal.save_asset(path)
unreal.log_warning('XW_TERRAIN built %s' % path)
