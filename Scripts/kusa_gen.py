"""KusArt 生图工具：按批次单调 B2B API 出图、下载、拼缩略图。

流程与目录见 DevDocs/4-Engineering/生图工作流.md，步骤总表在 DevDocs/5-Flow/Plans/_Done/美术生图工作流.md。

Usage:
  py -3 Scripts/kusa_gen.py styles                     拉 Kusa-Easy 风格目录、补下预览图、重拼目录图
  py -3 Scripts/kusa_gen.py run <批次单.json> [--dry] [--only a,b]
                                                       逐条建任务、轮询、下载；已出过的跳过，中断后重跑接着来
  py -3 Scripts/kusa_gen.py sheet <目录>               把目录里的图重拼成 _sheet.jpg

密钥：环境变量 XW_KUSA_API_KEY 优先，否则读 Saved/XW/Kusa.ini 的 ApiKey=（Saved/ 不进 Git）。密钥不打印。
批次单引用 ArtGen/presets/<预设>.json：风格组合、通用正负提示词、尺寸都在预设里，批次单只写每张图的主体。
只用标准库，拼图用 Pillow。
"""
import argparse
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEY_INI = ROOT / 'Saved' / 'XW' / 'Kusa.ini'
PRESETS = ROOT / 'ArtGen' / 'presets'
OUT_ROOT = ROOT / 'RawAssets' / 'AIGen'
STYLES_DIR = OUT_ROOT / '_styles'

BASE = 'https://api.kusa.pics/api/go/b2b'
UA = 'XW-ArtGen/1.0'
POLL_SECONDS = 5
POLL_TIMEOUT = 900
JST = timezone(timedelta(hours=9))

CODE_NO_CREDIT = 42002


class ApiError(Exception):
    def __init__(self, code, message):
        super().__init__(f'code {code}: {message}')
        self.code = code


def load_key():
    key = os.environ.get('XW_KUSA_API_KEY', '').strip()
    if key:
        return key
    if KEY_INI.exists():
        for line in KEY_INI.read_text(encoding='utf-8').splitlines():
            name, sep, value = line.partition('=')
            if sep and name.strip() == 'ApiKey' and value.strip():
                return value.strip()
    sys.exit(f'No API key: set XW_KUSA_API_KEY or write ApiKey=... into {KEY_INI}')


def post(path, body, key):
    data = json.dumps(body).encode('utf-8')
    req = urllib.request.Request(f'{BASE}/{path}', data=data, method='POST', headers={
        'Content-Type': 'application/json', 'X-API-Key': key, 'User-Agent': UA})
    try:
        with urllib.request.urlopen(req, timeout=120) as resp:
            payload = json.loads(resp.read().decode('utf-8'))
    except urllib.error.HTTPError as e:
        # 业务错误也可能带非 200；能解析就按 code 报
        try:
            payload = json.loads(e.read().decode('utf-8'))
        except Exception:
            raise ApiError(e.code, f'HTTP {e.code}')
    if payload.get('code') != 0:
        raise ApiError(payload.get('code'), payload.get('message', ''))
    return payload.get('data') or {}


def download(url, dest):
    req = urllib.request.Request(url, headers={'User-Agent': UA})
    with urllib.request.urlopen(req, timeout=120) as resp:
        dest.write_bytes(resp.read())


def now():
    return datetime.now(JST).isoformat(timespec='seconds')


def write_json(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=1), encoding='utf-8')


# ---------- 拼图 ----------

def contact_sheet(images, dest, cell=(260, 380), cols=6):
    from PIL import Image, ImageDraw, ImageFont
    if not images:
        return
    try:
        font = ImageFont.truetype('arial.ttf', 22)
    except OSError:
        font = ImageFont.load_default()
    w, h = cell
    label = 30
    rows = (len(images) + cols - 1) // cols
    sheet = Image.new('RGB', (min(cols, len(images)) * w, rows * (h + label)), 'white')
    draw = ImageDraw.Draw(sheet)
    for i, p in enumerate(images):
        im = Image.open(p).convert('RGB')
        im.thumbnail((w - 8, h))
        x, y = (i % cols) * w, (i // cols) * (h + label)
        sheet.paste(im, (x + (w - im.width) // 2, y + label))
        draw.text((x + 6, y + 4), p.stem, fill='red', font=font)
    sheet.save(dest, quality=88)


def image_files(folder):
    return sorted(p for p in folder.iterdir()
                  if p.suffix.lower() in ('.png', '.jpg', '.jpeg', '.webp') and not p.stem.startswith('_'))


# ---------- styles ----------

def cmd_styles(args):
    key = load_key()
    data = post('styles/list', {}, key)
    easy = next((c for c in data.get('categories', []) if c.get('name') == 'Easy-All'), None)
    if not easy:
        sys.exit('Category Easy-All not found in styles/list')
    styles = []
    for s in easy.get('styles', []):
        full = data.get('styles', {}).get(s.get('id'), s)
        styles.append({'name': full.get('name'), 'id': full.get('id'),
                       'url': full.get('preview_image_url') or full.get('image_url'),
                       'width': full.get('width'), 'height': full.get('height')})
    thumbs = STYLES_DIR / 'thumbs'
    thumbs.mkdir(parents=True, exist_ok=True)
    write_json(STYLES_DIR / 'easy_styles.json', styles)
    fetched = 0
    for s in styles:
        if not s['url']:
            continue
        ext = os.path.splitext(s['url'].split('?')[0])[1] or '.png'
        dest = thumbs / f"{s['name']}{ext}"
        if not dest.exists():
            download(s['url'], dest)
            fetched += 1
    def num(p):
        m = re.search(r'\d+', p.stem)
        return int(m.group()) if m else 0
    files = sorted(image_files(thumbs), key=num)
    for page in range(0, len(files), 36):
        contact_sheet(files[page:page + 36], STYLES_DIR / f'sheet_{page // 36 + 1}.jpg', cell=(200, 300), cols=9)
    print(f'{len(styles)} styles, {fetched} new previews, sheets in {STYLES_DIR}')


# ---------- run ----------

def build_params(preset, job, for_print=False):
    prompt = ', '.join(x for x in (preset.get('prompt_prefix', ''), job['prompt'],
                                   preset.get('prompt_suffix', '')) if x.strip())
    if preset.get('task_type', 'TEXT_TO_IMAGE_EASY') != 'TEXT_TO_IMAGE_EASY':
        # 图编辑类任务（API_TEXT_TO_IMAGE 等）：预设与批次单的 params 原样合进去，输入图转 base64
        params = {'prompt': prompt, 'watermark': False}
        params.update(preset.get('params', {}))
        params.update(job.get('params', {}))
        if job.get('input_image'):
            import base64
            raw = (ROOT / job['input_image']).read_bytes()
            params['b64_images'] = [f'<{len(raw)} bytes>' if for_print else base64.b64encode(raw).decode('ascii')]
        return params
    negative = ', '.join(x for x in (preset.get('negative', ''), job.get('negative_extra', '')) if x.strip())
    styles = [{'style_id': str(s['style_id']), 'priority': i + 1, 'weight': s.get('weight', 1)}
              for i, s in enumerate(job.get('styles') or preset['styles'])]
    params = {'prompt': prompt, 'styles': styles,
              'width': job.get('width', preset.get('width', 832)),
              'height': job.get('height', preset.get('height', 1216)),
              'amount': job.get('amount', 1),
              'watermark': False}
    if negative:
        params['negative_prompt'] = negative
    return params


def stored_request(body):
    # 旁注里不存整段 base64，只记字节数
    params = dict(body['params'])
    if 'b64_images' in params:
        params['b64_images'] = [f'<{len(x)} b64 chars>' for x in params['b64_images']]
    return {**body, 'params': params}


def wait_task(task_id, key):
    start = time.time()
    last = None
    while True:
        data = post('tasks/get', {'task_id': task_id}, key)
        status = data.get('status')
        if status != last:
            print(f'    {status}')
            last = status
        if status in ('COMPLETED', 'FAILED'):
            return data
        if time.time() - start > POLL_TIMEOUT:
            raise TimeoutError(f'task {task_id} still {status} after {POLL_TIMEOUT}s')
        time.sleep(POLL_SECONDS)


def cmd_run(args):
    batch_path = Path(args.batch)
    batch = json.loads(batch_path.read_text(encoding='utf-8'))
    preset = json.loads((PRESETS / f"{batch['preset']}.json").read_text(encoding='utf-8'))
    task_type = preset.get('task_type', 'TEXT_TO_IMAGE_EASY')
    jobs = batch['jobs']
    if args.only:
        wanted = set(args.only.split(','))
        jobs = [j for j in jobs if j['id'] in wanted]
    out = OUT_ROOT / batch.get('name', batch_path.stem)

    if args.dry:
        for j in jobs:
            print(json.dumps({'task_type': task_type, 'params': build_params(preset, j, for_print=True)},
                             ensure_ascii=False, indent=1))
        print(f'{len(jobs)} tasks, {sum(j.get("amount", 1) for j in jobs)} images (dry run, nothing sent)')
        return

    key = load_key()
    out.mkdir(parents=True, exist_ok=True)
    for j in jobs:
        side = out / f"{j['id']}.json"
        rec = json.loads(side.read_text(encoding='utf-8')) if side.exists() else None
        if rec and rec.get('status') == 'COMPLETED' and all((out / f).exists() for f in rec.get('files', [])):
            print(f"[skip] {j['id']}")
            continue
        print(f"[{j['id']}]")
        try:
            if rec and rec.get('task_id') and rec.get('status') not in ('FAILED',):
                task_id = rec['task_id']   # 建过任务但没收完：接着等，不重建（积分已冻结）
                data = wait_task(task_id, key)
            else:
                body = {'task_type': task_type, 'params': build_params(preset, j),
                        'context': {'page_source': 'xw-artgen'}}
                created = post('tasks/create', body, key)
                task_id = created['task_id']
                rec = {'id': j['id'], 'batch': batch.get('name'), 'preset': batch['preset'],
                       'request': stored_request(body), 'task_id': task_id, 'created_at': now(),
                       'status': created.get('status'), 'generation_params': created.get('generation_params')}
                write_json(side, rec)
                print(f'    task {task_id}, queue {created.get("queue_position")}')
                if created.get('status') == 'COMPLETED' and created.get('result'):
                    data = created   # 同步任务在 create 时就完成了
                else:
                    data = wait_task(task_id, key)
        except ApiError as e:
            print(f'    API error {e}')
            if e.code == CODE_NO_CREDIT:
                sys.exit('Out of credits, batch stopped')
            continue
        rec['status'] = data.get('status')
        rec['finished_at'] = now()
        if data.get('status') == 'FAILED':
            rec['error'] = data.get('error_message')
            write_json(side, rec)
            print(f"    FAILED: {rec['error']}")
            continue
        files = []
        for img in (data.get('result') or {}).get('images', []):
            url = img['display_url']
            ext = os.path.splitext(url.split('?')[0])[1] or '.png'
            name = f"{j['id']}_{img.get('index', len(files))}{ext}"
            download(url, out / name)
            files.append(name)
        rec['files'] = files
        rec['result'] = data.get('result')
        write_json(side, rec)
        print(f'    saved {", ".join(files)}')
    contact_sheet(image_files(out), out / '_sheet.jpg')
    print(f'done, sheet: {out / "_sheet.jpg"}')


def cmd_sheet(args):
    folder = Path(args.folder)
    contact_sheet(image_files(folder), folder / '_sheet.jpg')
    print(folder / '_sheet.jpg')


def main():
    ap = argparse.ArgumentParser(description='KusArt image generation for XW art assets')
    sub = ap.add_subparsers(dest='cmd', required=True)
    sub.add_parser('styles')
    r = sub.add_parser('run')
    r.add_argument('batch')
    r.add_argument('--dry', action='store_true')
    r.add_argument('--only', default='')
    s = sub.add_parser('sheet')
    s.add_argument('folder')
    args = ap.parse_args()
    {'styles': cmd_styles, 'run': cmd_run, 'sheet': cmd_sheet}[args.cmd](args)


if __name__ == '__main__':
    main()
