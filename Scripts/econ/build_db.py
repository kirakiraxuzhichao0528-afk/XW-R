# -*- coding: utf-8 -*-
"""
资源链与关系网络的链条库（第一版落地 L9c-E2）：从游戏的数据表与规则代码抽出，建 SQLite。

    py -3 Scripts/econ/build_db.py            生成 Saved/econ/chains.db
    py -3 Scripts/econ/build_db.py --summary  另打印每张表多少行
    py -3 Scripts/econ/build_db.py --snapshot 另把代码流量写成 Scripts/econ/code_flows.csv（提交；devdocs.py 拿它比，代码里新加的写入没进快照就报警告）

表
    raw_<表名>      每张数据表原样（全部列都是文本）；JSON 进 raw_json
    pools          池子：关系种类、计数、产出种类、安抚物品级
    flows          流量：关系事件表的行 + 代码里往关系网络 / 持有的账 / 信仰写入的地方（谁写、写哪个池子、量的表达式、出处）
    reads          读法：代码里读关系 / 倾向 / 计数并和一条线比的地方，考量（Considerations.csv）读的输入
    params         Params.csv 与 AIRules.csv 的每一个数
    yields         数据表里按产出种类写的产出与花费（列名是产出 Id、或带 Cost / Upkeep / Gold 的列）
    code_numbers   规则代码里还写死的数（E1 扫描），带分类：moved（已挪）· default（结构体默认值）· algorithm（算法常数）· rule（规则数，待挪）

只用标准库。出处一律写成「表名:行号」或「文件:行号」，库重生成就跟着代码与表走。
"""
import csv, io, json, os, re, sqlite3, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')
SRC = os.path.join(ROOT, 'Source', 'XWCore', 'Private')
OUT = os.path.join(ROOT, 'Saved', 'econ', 'chains.db')

YIELD_IDS = ['Food', 'Production', 'Gold', 'Science', 'Culture', 'Faith', 'Divinity']


def read_csv(path):
	"""数据表：跳过 # 注释行（含 BOM），返回 (表头, [(行号, {列: 值})])"""
	text = open(path, encoding='utf-8-sig').read()
	lines = text.split('\n')
	body, numbers = [], []
	for n, line in enumerate(lines, 1):
		s = line.lstrip('﻿')
		if not s.strip() or s.startswith('#'):
			continue
		body.append(s)
		numbers.append(n)
	if not body:
		return [], []
	rows = list(csv.reader(io.StringIO('\n'.join(body))))
	head = [h.strip() for h in rows[0]]
	out = []
	for n, r in zip(numbers[1:], rows[1:]):
		out.append((n, {head[i]: (r[i].strip() if i < len(r) else '') for i in range(len(head))}))
	return head, out


def table_name(rel):
	return 'raw_' + re.sub(r'[^A-Za-z0-9]', '_', rel[:-4] if rel.endswith('.csv') else rel)


WRITE_RE = re.compile(r'(XWNetwork::(?:Add|SetValue|SetLabel|AddCount)|XWHoldings::(?:Add|Transfer|Spend|Take|Pay)|XWStances::(?:AddFaith|SetFaith)|AddFrom)\s*\((.*)')
CONST_RE = re.compile(r'(?:const\s+)?FName\s+(\w+)\s*\(\s*TEXT\("([A-Za-z]+)"\)\s*\)')


def scan_code_writes():
	"""规则代码里往关系网络、持有的账、信仰写入的地方：[(文件, 行, 写法, 池子, 原因, 量的表达式)]（测试除外）"""
	files = []
	for root, _, fs in os.walk(SRC):
		if 'Tests' in root:
			continue
		files += [os.path.join(root, f) for f in fs if f.endswith('.cpp')]
	consts = {}
	for p in files:
		for m in CONST_RE.finditer(open(p, encoding='utf-8', errors='replace').read()):
			consts[m.group(1)] = m.group(2)
	out = []
	for p in sorted(files):
		rel = os.path.relpath(p, os.path.join(ROOT, 'Source')).replace(os.sep, '/')
		for n, line in enumerate(open(p, encoding='utf-8', errors='replace'), 1):
			m = WRITE_RE.search(line.split('//')[0])
			if not m:
				continue
			args = m.group(2)
			kinds = re.findall(r'TEXT\("([A-Za-z]+)"\)', args)
			names = [consts[w] for w in re.findall(r'(\w+Kind\w*|\w+Counter)', args) if w in consts]
			pool = (kinds + names + ['?'])[0]
			reason = (re.findall(r'TEXT\("([A-Za-z.]+)"\)', args) or [''])[-1]
			parts = [a.strip() for a in re.split(r',(?![^(]*\))', args)]
			amount = ''
			for a in parts[1:]:
				if re.search(r'\d|P\.\w|Params|Threshold|Amount|Value|Delta|Step|Gain|Gold|Cost', a) and 'TEXT(' not in a and 'FNetNode' not in a:
					amount = a
					break
			out.append((rel, n, m.group(1), pool, reason, amount[:120]))
	return out


SNAPSHOT = os.path.join(ROOT, 'Scripts', 'econ', 'code_flows.csv')


def write_snapshot():
	"""代码流量的快照（不记行号，代码挪行不算变）：E3 守门拿它比"""
	rows = sorted(set((f, w, p, r) for f, _, w, p, r, _ in scan_code_writes()))
	with open(SNAPSHOT, 'w', encoding='utf-8-sig', newline='') as fh:
		wr = csv.writer(fh)
		wr.writerow(['File', 'Write', 'Pool', 'Reason'])
		wr.writerows(rows)
	print('code_flows.csv: %d' % len(rows))


def build(con):
	cur = con.cursor()
	tables = {}
	# --- 原样
	cur.execute('CREATE TABLE raw_json (file TEXT, content TEXT)')
	cur.execute('CREATE TABLE sources (name TEXT, path TEXT, rows INTEGER)')
	for root, _, files in os.walk(DATA):
		for f in sorted(files):
			p = os.path.join(root, f)
			rel = os.path.relpath(p, DATA).replace('\\', '/')
			if f.endswith('.json'):
				cur.execute('INSERT INTO raw_json VALUES (?, ?)', (rel, open(p, encoding='utf-8-sig').read()))
				cur.execute('INSERT INTO sources VALUES (?, ?, ?)', (rel, rel, 1))
				continue
			if not f.endswith('.csv'):
				continue
			head, rows = read_csv(p)
			if not head:
				continue
			name = table_name(rel)
			cols = ['_line INTEGER'] + ['"%s" TEXT' % h.replace('"', '') for h in head if h]
			cur.execute('CREATE TABLE "%s" (%s)' % (name, ', '.join(cols)))
			keys = [h for h in head if h]
			for n, r in rows:
				cur.execute('INSERT INTO "%s" VALUES (%s)' % (name, ', '.join('?' * (len(keys) + 1))), [n] + [r.get(k, '') for k in keys])
			tables[rel] = (head, rows)
			cur.execute('INSERT INTO sources VALUES (?, ?, ?)', (name, rel, len(rows)))

	# --- 池子
	cur.execute('CREATE TABLE pools (id TEXT, kind TEXT, module TEXT, grp TEXT, label INTEGER, target TEXT, decay_per_year REAL, origin TEXT)')
	for n, r in tables.get('RelationKinds.csv', ([], []))[1]:
		decay = r.get('DecayPerYear', '')
		cur.execute('INSERT INTO pools VALUES (?, ?, ?, ?, ?, ?, ?, ?)', (r.get('Id'), 'relation', r.get('Module'), r.get('Group'), 1 if r.get('Label') == 'Yes' else 0,
			r.get('Target'), float(decay) if decay else None, 'RelationKinds.csv:%d' % n))
	for n, r in tables.get('RelationCounters.csv', ([], []))[1]:
		cur.execute('INSERT INTO pools VALUES (?, ?, ?, ?, ?, ?, ?, ?)', (r.get('Id'), 'counter', None, None, 0, None, None, 'RelationCounters.csv:%d' % n))
	for y in YIELD_IDS:
		cur.execute('INSERT INTO pools VALUES (?, ?, ?, ?, ?, ?, ?, ?)', (y, 'yield', None, None, 0, None, None, 'EYieldType'))
	for t in ['Common', 'Fine', 'Flawless', 'Perfect', 'Legendary', 'Mythic']:
		cur.execute('INSERT INTO pools VALUES (?, ?, ?, ?, ?, ?, ?, ?)', ('Appeasement.' + t, 'item', None, None, 0, None, None, 'EAppeasementTier'))

	# --- 流量：关系事件表
	cur.execute('CREATE TABLE flows (origin TEXT, event TEXT, from_role TEXT, to_role TEXT, pool TEXT, amount_expr TEXT, amount REAL, condition TEXT, reason TEXT, ref TEXT)')
	for n, r in tables.get('RelationEvents.csv', ([], []))[1]:
		kind = r.get('Kind', '')
		pool = kind[len('Count.'):] if kind.startswith('Count.') else kind
		amt = r.get('Amount', '')
		try:
			a = float(amt)
		except ValueError:
			a = None
		cur.execute('INSERT INTO flows VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', ('RelationEvents', r.get('Event'), r.get('From'), r.get('To'), pool, amt, a, r.get('Condition'), r.get('Id'), 'RelationEvents.csv:%d' % n))

	# --- 流量与读法：规则代码
	kind_consts = {}   # FName XKind(TEXT("X")) 这类常量
	src_files = []
	for root, _, files in os.walk(SRC):
		if 'Tests' in root:
			continue
		for f in files:
			if f.endswith('.cpp'):
				src_files.append(os.path.join(root, f))
	const_re = re.compile(r'(?:const\s+)?FName\s+(\w+)\s*\(\s*TEXT\("([A-Za-z]+)"\)\s*\)')
	for p in src_files:
		for m in const_re.finditer(open(p, encoding='utf-8', errors='replace').read()):
			kind_consts[m.group(1)] = m.group(2)
	write_re = re.compile(r'(XWNetwork::(?:Add|SetValue|SetLabel|AddCount)|XWHoldings::(?:Add|Transfer|Spend|Take|Pay)|XWStances::(?:AddFaith|SetFaith)|AddFrom)\s*\((.*)')
	read_re = re.compile(r'(XWNetwork::(?:Get|Cares|GetCount|HasLabel)|XWBonds::(?:Get\w*)|Tend|GetTendency|T->Get|Tie\.Get|GetFaith)\s*\(([^;]*?)\)\s*(>=|<=|>|<)\s*([A-Za-z_:.()<>"\w]+)')
	cur.execute('CREATE TABLE reads (origin TEXT, reader TEXT, pool TEXT, op TEXT, line_expr TEXT, ref TEXT, code TEXT)')
	for p in src_files:
		rel = os.path.relpath(p, os.path.join(ROOT, 'Source')).replace('\\', '/')
		for n, line in enumerate(open(p, encoding='utf-8', errors='replace'), 1):
			code = line.split('//')[0]
			m = write_re.search(code)
			if m:
				args = m.group(2)
				kinds = re.findall(r'TEXT\("([A-Za-z]+)"\)', args)
				names = [kind_consts[w] for w in re.findall(r'\b(\w+Kind\w*|\w+Counter)\b', args) if w in kind_consts]
				pool = (kinds + names + ['?'])[0]
				reason = (re.findall(r'TEXT\("([A-Za-z.]+)"\)', args) or [''])[-1]
				parts = [a.strip() for a in re.split(r',(?![^(]*\))', args)]
				amount = ''
				for a in parts[1:]:
					if re.search(r'\d|P\.\w|Params|Threshold|Amount|Value|Delta|Step|Gain|Gold|Cost', a) and 'TEXT(' not in a and 'FNetNode' not in a:
						amount = a
						break
				cur.execute('INSERT INTO flows VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', ('code', m.group(1), None, None, pool, amount[:120], None, None, reason, '%s:%d' % (rel, n)))
			for r in read_re.finditer(code):
				kinds = re.findall(r'TEXT\("([A-Za-z]+)"\)', r.group(2)) + [kind_consts[w] for w in re.findall(r'\b(\w+Kind\w*)\b', r.group(2)) if w in kind_consts]
				tend = re.findall(r'ETendency::(\w+)', r.group(2))
				pool = (kinds + ['Tendency.' + t for t in tend] + ['?'])[0]
				cur.execute('INSERT INTO reads VALUES (?, ?, ?, ?, ?, ?, ?)', ('code', r.group(1), pool, r.group(3), r.group(4)[:80], '%s:%d' % (rel, n), code.strip()[:200]))
	for n, r in tables.get('AI/Considerations.csv', ([], []))[1]:
		cur.execute('INSERT INTO reads VALUES (?, ?, ?, ?, ?, ?, ?)', ('Considerations', r.get('Id'), r.get('Input'), r.get('Curve'), '%s..%s' % (r.get('Min'), r.get('Max')), 'AI/Considerations.csv:%d' % n, r.get('Note', '')[:200]))

	# --- 参数
	cur.execute('CREATE TABLE params (section TEXT, key TEXT, value TEXT, note TEXT, ref TEXT)')
	for n, r in tables.get('Params.csv', ([], []))[1]:
		cur.execute('INSERT INTO params VALUES (?, ?, ?, ?, ?)', (r.get('Section') or r.get(list(r.keys())[0]), r.get('Key'), r.get('Value'), r.get('Note'), 'Params.csv:%d' % n))
	for n, r in tables.get('AIRules.csv', ([], []))[1]:
		cur.execute('INSERT INTO params VALUES (?, ?, ?, ?, ?)', ('AIRules.' + r.get('Kind', ''), r.get('Key'), r.get('Value'), r.get('Note'), 'AIRules.csv:%d' % n))

	# --- 产出与花费
	cur.execute('CREATE TABLE yields (source TEXT, row_id TEXT, yield TEXT, value TEXT, column TEXT, ref TEXT)')
	cost_col = re.compile(r'(Cost|Upkeep|Price|Gold|Divinity|Faith|Yield)', re.I)
	for rel, (head, rows) in tables.items():
		cols = [h for h in head if h in YIELD_IDS or (cost_col.search(h) and h not in ('Note',))]
		if not cols:
			continue
		idcol = head[0]
		for n, r in rows:
			for c in cols:
				v = r.get(c, '')
				if v == '':
					continue
				y = c if c in YIELD_IDS else next((x for x in YIELD_IDS if x.lower() in c.lower()), '')
				cur.execute('INSERT INTO yields VALUES (?, ?, ?, ?, ?, ?)', (rel, r.get(idcol), y, v, c, '%s:%d' % (rel, n)))

	# --- 代码里还写死的数（E1 的扫描结果，表 Scripts/econ/code_numbers.csv）
	cur.execute('CREATE TABLE code_numbers (ref TEXT, value TEXT, category TEXT, note TEXT, code TEXT)')
	cn = os.path.join(ROOT, 'Scripts', 'econ', 'code_numbers.csv')
	if os.path.exists(cn):
		for r in csv.DictReader(open(cn, encoding='utf-8-sig')):
			cur.execute('INSERT INTO code_numbers VALUES (?, ?, ?, ?, ?)', (r['Ref'], r['Value'], r['Category'], r.get('Note', ''), r.get('Code', '')))
	con.commit()


def main():
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	if os.path.exists(OUT):
		os.remove(OUT)
	con = sqlite3.connect(OUT)
	build(con)
	cur = con.cursor()
	summary = {t: cur.execute('SELECT COUNT(*) FROM "%s"' % t).fetchone()[0] for t in ['sources', 'pools', 'flows', 'reads', 'params', 'yields', 'code_numbers']}
	print('chains.db:', ', '.join('%s %d' % kv for kv in summary.items()))
	if '--snapshot' in sys.argv:
		write_snapshot()
	if '--summary' in sys.argv:
		for name, path, rows in cur.execute('SELECT name, path, rows FROM sources ORDER BY path'):
			print('  %-40s %5d' % (path, rows))
	con.close()


if __name__ == '__main__':
	main()
