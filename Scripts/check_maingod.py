"""守着 FPerson::MainGod 只由立场模块写（重做落地 1c-b，2026-10-17 用户定乙）：
MainGod 是信仰度的缓存，别处直接写会让它和信仰度对不上。发现别处有 `.MainGod =` / `->MainGod =` 就报错退出 1。"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ALLOWED = {'Source/XWCore/Private/World/Stances.cpp'}
PATTERN = re.compile(r'(\.|->)MainGod\s*=(?!=)')

bad = []
for path in (ROOT / 'Source').rglob('*'):
    if path.suffix not in ('.cpp', '.h'):
        continue
    rel = path.relative_to(ROOT).as_posix()
    if rel in ALLOWED or '/Tests/' in rel:
        continue
    for n, line in enumerate(path.read_text(encoding='utf-8', errors='replace').splitlines(), 1):
        code = line.split('//', 1)[0]
        if PATTERN.search(code):
            bad.append(f'{rel}:{n}: {line.strip()}')

if bad:
    print('MainGod is written outside XWStances::SetBelief:')
    print('\n'.join(bad))
    sys.exit(1)
print('MainGod: only XWStances::SetBelief writes it')
