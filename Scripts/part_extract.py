"""部件化：素体模板、原位生成后的差分抠图、按层序叠图。

流程见 DevDocs/4-Engineering/生图工作流.md「部件化」，步骤在 DevDocs/5-Flow/Plans/_Done/美术生图工作流.md（P-x）。

Usage:
  py -3 Scripts/part_extract.py template <素体.png> <模板目录> [--size 832x1248]
      素体补白边到画布尺寸，量关键点，自动生成各槽位遮罩 masks/<槽位>.png 与 template.json
  py -3 Scripts/part_extract.py cut <模板目录> <槽位> <加了部件的图> <输出.png> [--thresh 48]
      只用「遮罩外、本来不该变的人体区域」对齐，再只在槽位遮罩里做差分，抠出透明部件
  py -3 Scripts/part_extract.py cut-raw <素体.png> <加了部件的图> <输出.png> [--region x0,y0,x1,y1]
      没有模板时的旧做法：全图对齐 + 矩形范围
  py -3 Scripts/part_extract.py compose <模板目录> <槽位=部件.png ...> -o <输出.png>
      按模板层序把部件和素体叠起来（素体的白底当透明）

对齐：编辑模型输出的尺寸、位置会略有出入（Nano 固定出 832 × 1248），在缩小图上搜缩放与平移，取差异最小的一组。
差分：逐像素取三通道最大差，超过阈值算部件；去零星噪点后稍外扩、羽化，让线条抗锯齿边缘也进来。
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

BG_LEVEL = 238          # 三个通道都高于它算白底；浅肤色的最小通道低于它，仍算人


# ---------- 小工具 ----------

def dilate(m, r):
    """二值图外扩 r 像素（菱形，逐次四邻域）。"""
    m = m.copy()
    for _ in range(r):
        n = m.copy()
        n[1:, :] |= m[:-1, :]
        n[:-1, :] |= m[1:, :]
        n[:, 1:] |= m[:, :-1]
        n[:, :-1] |= m[:, 1:]
        m = n
    return m


def erode(m, r):
    return ~dilate(~m, r)


def row_fill(m):
    """每行把最左到最右之间填满（把手臂和躯干之间的缝、两腿之间的缝都算进去）。"""
    out = np.zeros_like(m)
    for y in np.where(m.any(axis=1))[0]:
        xs = np.where(m[y])[0]
        out[y, xs.min():xs.max() + 1] = True
    return out


def flare(m, y0, rate):
    """y0 以下每行左右各再放宽 (y - y0) * rate 像素：长外套、裙摆往下会张开。"""
    out = m.copy()
    for y in range(y0, m.shape[0]):
        xs = np.where(m[y])[0]
        if len(xs):
            extra = int((y - y0) * rate)
            out[y, max(0, xs.min() - extra):min(m.shape[1], xs.max() + 1 + extra)] = True
    return out


def band(shape, y0, y1, x0=0, x1=None):
    b = np.zeros(shape, dtype=bool)
    b[max(0, y0):max(0, y1), max(0, x0):(x1 if x1 is not None else shape[1])] = True
    return b


def save_mask(m, path):
    Image.fromarray(m.astype(np.uint8) * 255, 'L').save(path)


def load_mask(path):
    return np.asarray(Image.open(path).convert('L')) > 127


def figure_mask(im):
    return np.asarray(im.convert('RGB')).min(axis=2) <= BG_LEVEL


# ---------- template ----------

def cmd_template(args):
    src = Image.open(args.base).convert('RGB')
    W, H = (int(v) for v in args.size.split('x'))
    if src.width > W or src.height > H:
        sys.exit(f'base {src.size} larger than canvas {W}x{H}')
    base = Image.new('RGB', (W, H), 'white')
    base.paste(src, ((W - src.width) // 2, (H - src.height) // 2))
    fg = figure_mask(base)
    fg = erode(dilate(fg, 2), 2)   # 合上线稿的小缺口
    rows = np.where(fg.any(axis=1))[0]
    top, bottom = int(rows.min()), int(rows.max())

    def width(y):
        xs = np.where(fg[y])[0]
        return (int(xs.min()), int(xs.max())) if len(xs) else (0, -1)

    head_rows = range(top + 20, top + 120)
    head_w = max(width(y)[1] - width(y)[0] for y in head_rows)
    neck = next(y for y in range(top + 60, top + 320) if width(y)[1] - width(y)[0] < 0.6 * head_w)
    neck_w = width(neck + 10)[1] - width(neck + 10)[0]
    shoulder = next(y for y in range(neck, neck + 200) if width(y)[1] - width(y)[0] > 2.5 * neck_w)
    hx = [width(y) for y in head_rows]
    head_x0, head_x1 = min(a for a, _ in hx), max(b for _, b in hx)
    cx = (head_x0 + head_x1) // 2
    # 胯：肩下方第一行，正中那一列是背景（两腿分开）
    crotch = next(y for y in range(shoulder + 200, bottom) if not fg[y, cx - 3:cx + 4].any())
    crotch_w = width(crotch)[1] - width(crotch)[0]
    hands = next(y for y in range(crotch, bottom) if width(y)[1] - width(y)[0] < 0.6 * crotch_w)
    keys = {'head_top': top, 'neck': neck, 'shoulder': shoulder, 'crotch': crotch,
            'hands_bottom': hands, 'feet_bottom': bottom, 'center_x': cx,
            'head_x0': head_x0, 'head_x1': head_x1}

    shape = fg.shape
    filled = row_fill(fg)
    head_sil = filled & band(shape, top, neck)
    masks = {
        'back':     ~dilate(fg, 6),
        'hair':     band(shape, 0, shoulder + 40, cx - 200, cx + 200),
        'face':     erode(head_sil & band(shape, top + 35, neck - 2), 8),
        'face_acc': band(shape, top + 30, neck + 5, head_x0 - 25, head_x1 + 26),
        'headwear': band(shape, 0, top + 75, cx - 200, cx + 200),
        'neck_acc': band(shape, neck - 10, shoulder + 220, cx - 120, cx + 120),
        'top':      dilate(filled & band(shape, neck, hands + 10), 25) & band(shape, neck - 15, H),
        'outer':    flare(row_fill(dilate(filled & band(shape, neck - 20, bottom - 60), 70)), crotch, 0.3)
                    & band(shape, neck - 30, H),
        'bottom':   dilate(filled & band(shape, crotch - 70, bottom - 40), 30),
        'shoes':    dilate(fg & band(shape, bottom - 90, H), 30),
    }
    slots = [
        # id, z, exclude（这些槽位的遮罩从本槽位里扣掉）, 生成时的提示词要点
        ('back', 0, [], 'something behind the character only, e.g. a cape, wings or a giant shadow'),
        ('body', 2, [], 'the base body itself'),
        ('face', 3, [], 'eyes, eyebrows and mouth only'),
        ('bottom', 4, [], 'trousers or skirt only'),
        ('shoes', 5, [], 'shoes or boots only'),
        ('top', 6, [], 'a shirt or inner top only'),
        ('outer', 7, ['face'], 'an outer coat or robe only'),
        ('neck_acc', 8, ['face'], 'a necklace or pendant only'),
        ('hair', 9, ['face'], 'hair only, keep the face unchanged'),
        ('face_acc', 10, [], 'glasses or a mask only'),
        ('headwear', 11, ['face'], 'a hat, crown or horns only'),
    ]
    out = Path(args.out)
    (out / 'masks').mkdir(parents=True, exist_ok=True)
    base.save(out / 'base.png')
    save_mask(fg, out / 'masks' / 'body.png')
    for k, m in masks.items():
        save_mask(m, out / 'masks' / f'{k}.png')
    tpl = {'canvas': [W, H], 'base': 'base.png', 'keypoints': keys,
           'slots': [{'id': i, 'z': z, 'mask': f'masks/{i}.png', 'exclude': ex, 'hint': hint}
                     for i, z, ex, hint in slots]}
    (out / 'template.json').write_text(json.dumps(tpl, ensure_ascii=False, indent=1), encoding='utf-8')
    # 遮罩总览图
    preview = []
    for i, *_ in slots:
        m = load_mask(out / 'masks' / f'{i}.png')
        tint = base.convert('RGBA')
        ov = Image.new('RGBA', base.size, (255, 0, 0, 0))
        ov.putalpha(Image.fromarray((m * 110).astype(np.uint8), 'L'))
        preview.append((i, Image.alpha_composite(tint, ov).convert('RGB')))
    contact(preview, out / '_masks.jpg')
    print(json.dumps(keys))
    print(f'template -> {out}')


def contact(items, dest, cell=(277, 416), cols=6):
    from PIL import ImageDraw
    rows = (len(items) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * cell[0], rows * cell[1]), 'white')
    d = ImageDraw.Draw(sheet)
    for n, (label, im) in enumerate(items):
        im = im.copy()
        im.thumbnail(cell)
        x, y = (n % cols) * cell[0], (n // cols) * cell[1]
        sheet.paste(im, (x, y))
        d.text((x + 6, y + 4), label, fill='red')
    sheet.save(dest, quality=88)


# ---------- 对齐与抠图 ----------

def place(im, size, s, dx, dy, k):
    """im 缩放 s 倍、左上角放在 (dx, dy)，整体再按 k 缩小，铺在白底上；返回灰度数组。"""
    w, h = im.size
    scaled = im.resize((max(1, round(w * s * k)), max(1, round(h * s * k))), Image.BILINEAR)
    canvas = Image.new('L', (max(1, round(size[0] * k)), max(1, round(size[1] * k))), 255)
    canvas.paste(scaled, (round(dx * k), round(dy * k)))
    return np.asarray(canvas, dtype=np.float32)


def align(base, edited, weight=None):
    """返回 (s, dx, dy, 平均差)。weight 为 True 的像素才参与比较（对齐用的「不该变」区域）。"""
    bw, bh = base.size
    ew, eh = edited.size
    bg, eg = base.convert('L'), edited.convert('L')
    s0 = (bw / ew + bh / eh) / 2
    cache = {}

    def target(k):
        if k not in cache:
            b = np.asarray(bg.resize((round(bw * k), round(bh * k)), Image.BILINEAR), dtype=np.float32)
            w = None
            if weight is not None:
                w = np.asarray(Image.fromarray(weight.astype(np.uint8) * 255).resize(b.shape[::-1], Image.BILINEAR)) > 127
            cache[k] = (b, w)
        return cache[k]

    def score(s, dx, dy, k):
        b, w = target(k)
        d = np.abs(b - place(eg, base.size, s, dx, dy, k))
        return float(d[w].mean()) if w is not None and w.any() else float(d.mean())

    best = None
    for s in np.arange(s0 - 0.08, s0 + 0.0801, 0.01):
        cx, cy = (bw - ew * s) / 2, (bh - eh * s) / 2
        for dx in range(-64, 65, 8):
            for dy in range(-64, 65, 8):
                v = score(s, cx + dx, cy + dy, 0.25)
                if best is None or v < best[3]:
                    best = (s, cx + dx, cy + dy, v)
    s1, x1, y1, _ = best
    best = None
    for s in np.arange(s1 - 0.01, s1 + 0.0101, 0.0025):
        for dx in range(-8, 9, 2):
            for dy in range(-8, 9, 2):
                v = score(s, x1 + dx, y1 + dy, 0.5)
                if best is None or v < best[3]:
                    best = (s, x1 + dx, y1 + dy, v)
    return best


def warp_rgb(im, size, s, dx, dy):
    w, h = im.size
    scaled = im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.LANCZOS)
    canvas = Image.new('RGB', size, 'white')
    canvas.paste(scaled, (round(dx), round(dy)))
    return canvas


def extract(base, edited, allow, weight, thresh, out, keep_dark=None):
    s, dx, dy, err = align(base, edited, weight)
    aligned = warp_rgb(edited, base.size, s, dx, dy)
    b = np.asarray(base, dtype=np.int16)
    e = np.asarray(aligned, dtype=np.int16)
    diff = np.abs(b - e).max(axis=2)
    mask = (diff > thresh) & allow
    if keep_dark is not None:
        darker = (b.mean(axis=2) - e.mean(axis=2) > 60) & (e.mean(axis=2) < 110)
        mask |= darker & keep_dark
        allow = allow | (keep_dark & dilate(darker, 3))
    m = Image.fromarray(mask.astype(np.uint8) * 255, 'L')
    m = m.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.MaxFilter(3))
    m = m.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1))
    m = Image.fromarray((np.asarray(m) * allow).astype(np.uint8), 'L')   # 外扩后再卡回允许范围
    part = aligned.convert('RGBA')
    part.putalpha(m)
    part.save(out)
    cover = float((np.asarray(m) > 128).mean())
    print(f'aligned: scale {s:.4f}, offset ({dx:.0f}, {dy:.0f}), mean diff on anchors {err:.2f}; '
          f'part covers {cover:.1%} -> {out}')
    viz = base.convert('RGBA')
    red = Image.new('RGBA', base.size, (255, 0, 0, 0))
    red.putalpha(m.point(lambda v: v // 2))
    Image.alpha_composite(viz, red).convert('RGB').save(str(out).rsplit('.', 1)[0] + '_mask.jpg', quality=85)


def load_template(folder):
    folder = Path(folder)
    tpl = json.loads((folder / 'template.json').read_text(encoding='utf-8'))
    return folder, tpl


def cmd_cut(args):
    folder, tpl = load_template(args.template)
    slots = {s['id']: s for s in tpl['slots']}
    if args.slot not in slots or args.slot == 'body':
        sys.exit(f'unknown slot {args.slot}; slots: {", ".join(k for k in slots if k != "body")}')
    slot = slots[args.slot]
    base = Image.open(folder / tpl['base']).convert('RGB')
    allow = load_mask(folder / slot['mask'])
    edited = Image.open(args.edited).convert('RGB')
    keep_dark = None
    for ex in slot['exclude']:
        ex_mask = load_mask(folder / slots[ex]['mask'])
        allow &= ~ex_mask
        keep_dark = ex_mask if keep_dark is None else keep_dark | ex_mask
    body = load_mask(folder / 'masks' / 'body.png')
    # 对齐只看人身上、离这个槽位够远的地方：那里本来就不该变
    weight = dilate(body, 4) & ~dilate(load_mask(folder / slot['mask']), 24)
    # 扣掉的区域（比如脸）里，变得明显更暗的像素仍算部件：刘海、鬓角压在脸上
    extract(base, edited, allow, weight, args.thresh, args.out, keep_dark)


def cmd_cut_raw(args):
    base = Image.open(args.base).convert('RGB')
    allow = np.ones((base.height, base.width), dtype=bool)
    if args.region:
        x0, y0, x1, y1 = (int(v) for v in args.region.split(','))
        allow[:] = False
        allow[y0:y1, x0:x1] = True
    extract(base, Image.open(args.edited).convert('RGB'), allow, None, args.thresh, args.out)


def cmd_compose(args):
    folder, tpl = load_template(args.template)
    z = {s['id']: s['z'] for s in tpl['slots']}
    base = Image.open(folder / tpl['base']).convert('RGBA')
    body_alpha = Image.fromarray(dilate(load_mask(folder / 'masks' / 'body.png'), 1).astype(np.uint8) * 255, 'L')
    base.putalpha(body_alpha)
    layers = [(z['body'], base)]
    for item in args.parts:
        slot, _, path = item.partition('=')
        if slot not in z:
            sys.exit(f'unknown slot {slot}')
        layers.append((z[slot], Image.open(path).convert('RGBA')))
    out = Image.new('RGBA', base.size, (255, 255, 255, 255))
    for _, layer in sorted(layers, key=lambda t: t[0]):
        out = Image.alpha_composite(out, layer)
    out.convert('RGB').save(args.o)
    print(args.o)


def main():
    ap = argparse.ArgumentParser(description='Part templates, in-place part cutting and composing')
    sub = ap.add_subparsers(dest='cmd', required=True)
    t = sub.add_parser('template')
    t.add_argument('base')
    t.add_argument('out')
    t.add_argument('--size', default='832x1248')
    c = sub.add_parser('cut')
    c.add_argument('template')
    c.add_argument('slot')
    c.add_argument('edited')
    c.add_argument('out')
    c.add_argument('--thresh', type=int, default=48)
    r = sub.add_parser('cut-raw')
    r.add_argument('base')
    r.add_argument('edited')
    r.add_argument('out')
    r.add_argument('--region', default='')
    r.add_argument('--thresh', type=int, default=48)
    p = sub.add_parser('compose')
    p.add_argument('template')
    p.add_argument('parts', nargs='+')
    p.add_argument('-o', required=True)
    args = ap.parse_args()
    {'template': cmd_template, 'cut': cmd_cut, 'cut-raw': cmd_cut_raw, 'compose': cmd_compose}[args.cmd](args)


if __name__ == '__main__':
    main()
