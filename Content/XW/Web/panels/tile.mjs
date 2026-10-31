// 「看这一格」小卡（第一版落地 L9a-14 补，用户定 1 甲）：地图右键菜单点「看这一格」，在菜单那里出一张小卡——
// 地形、产出、资源、水、改良或工地、归属的城、站着谁、探索点；没探明的格只写「还没探明」。不挡地图别的操作，点 × 或 Esc 关。
// 数据：本局话题 tile（XWWebTopicsTile.cpp，控制器记着看哪一格）；关 = action('tile.close')。
import { t, needText, subscribe, action, command, ico, onOpen, reportRects, ready } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', 'Web.Tile.Unexplored', 'Web.Tile.Terrain', 'Web.Tile.Yields', 'Web.Tile.Resource', 'Web.Tile.Water', 'Web.Tile.Improvement',
  'Web.Tile.Work', 'Web.Tile.Owner', 'Web.Tile.People', 'Web.Tile.Site', 'Web.Tile.Down', 'Web.Tile.None', 'Web.Tile.Post', 'Web.Tile.PostNow', 'Web.Tile.PostPick', 'Web.Tile.Unlock', 'Web.Tile.Lock', 'Web.Person.Locked'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountTile(root) {
  const card = document.createElement('section');
  card.className = 'tile-card glass cut-br';
  card.hidden = true;
  card.setAttribute('data-hit', '');
  card.setAttribute('data-blur', '');
  root.appendChild(card);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, open = false, msg = '';

  // 岗位（L9c 神授，用户定）：现在谁在这里干（锁没锁、能解锁）；城里能挑的人点一下就派过来并锁住
  function postHtml(p) {
    if (!p) return '';
    const now = (p.now || []).map(x => `<span class="pp mine">${esc(x.name)}${x.locked ? ` <button class="mini" data-unlock="${x.h}">${esc(t('Web.Tile.Unlock'))}</button>` : ` <button class="mini" data-lock="${x.h}">${esc(t('Web.Tile.Lock'))}</button>`}</span>`).join('') || esc(t('Web.Tile.None'));
    const pick = (p.people || []).map(x => `<button class="mini" data-put="${x.h}">${esc(x.name)}${x.locked ? ' · ' + esc(t('Web.Person.Locked')) : ''}</button>`).join('');
    return `<div class="tr gold"><span>${esc(t('Web.Tile.Post'))}</span><b>${esc(t('Web.Tile.PostNow'))}</b></div><div class="pl">${now}</div>
      <div class="tr"><span>${esc(t('Web.Tile.PostPick'))}</span></div><div class="pl">${pick}</div>`;
  }

  async function putHere(h) {   // 派过来（耕这块 / 当这里的专家），再锁岗
    const p = data.post;
    const r = await command({ Verb: 'IssueEdict', Id: p.kind === 'district' ? 'AssignSpecialist' : 'AssignTile', Actor: h, Tiles: [JSON.parse(p.at)], TargetCity: p.city });
    if (r.ok) { const l = await command({ Verb: 'LockPost', Target: h, Flag: true }); msg = l.ok ? '' : (l.text || l.code || ''); } else msg = r.text || r.code || '';
    render();
  }

  function render() {
    const d = data;
    if (!open || !d.valid) { card.hidden = true; reportRects(); return; }
    const row = (k, v, cls = '') => v ? `<div class="tr ${cls}"><span>${esc(t(k))}</span><b>${esc(v)}</b></div>` : '';
    const people = (d.people || []).map(p => `<span class="pp ${p.mine ? 'mine' : ''}">${esc(p.name)}${p.down ? ' · ' + esc(t('Web.Tile.Down')) : ''}</span>`).join('');
    card.innerHTML = `<header><span class="hi">${ico('search')}</span><b>${esc(d.title)}</b><button class="x" aria-label="${esc(t('Web.Memo.Close'))}">×</button></header>
      ${!d.explored ? `<p class="none">${esc(t('Web.Tile.Unexplored'))}</p>` : `
      ${row('Web.Tile.Terrain', d.terrain)}${row('Web.Tile.Yields', d.yields || t('Web.Tile.None'))}${row('Web.Tile.Resource', d.resource)}${row('Web.Tile.Water', d.water)}
      ${row('Web.Tile.Improvement', d.improvement)}${row('Web.Tile.Work', d.work, 'gold')}${row('Web.Tile.Owner', d.owner, d.mine ? 'gold' : '')}
      ${people ? `<div class="tr"><span>${esc(t('Web.Tile.People'))}</span><span class="pl">${people}</span></div>` : ''}
      ${row('Web.Tile.Site', d.site, d.siteDone ? 'dim' : 'teal')}${postHtml(d.post)}`}${msg ? `<p class="none">${esc(msg)}</p>` : ''}`;
    // 放在菜单那里，出屏就往回挪
    card.hidden = false;
    const w = card.offsetWidth, h = card.offsetHeight;
    card.style.left = Math.max(8, Math.min(innerWidth - w - 8, d.atX * innerWidth + 12)) + 'px';
    card.style.top = Math.max(8, Math.min(innerHeight - h - 8, d.atY * innerHeight + 12)) + 'px';
    card.querySelector('.x').onclick = () => show(false);
    card.querySelectorAll('[data-put]').forEach(b => b.onclick = () => putHere(b.dataset.put));
    card.querySelectorAll('[data-lock],[data-unlock]').forEach(b => b.onclick = async () => { const r = await command({ Verb: 'LockPost', Target: b.dataset.lock || b.dataset.unlock, Flag: !!b.dataset.lock }); msg = r.ok ? '' : (r.text || r.code || ''); render(); });
    reportRects();
  }

  function onKey(e) { if (open && e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); } }

  async function show(on) {
    if (on) {
      await needText(KEYS);
      open = true;
      addEventListener('keydown', onKey, true);
      render();
    } else if (open) {
      open = false;
      removeEventListener('keydown', onKey, true);
      action('tile.close');
      render();
    }
  }

  // 一直订着（话题只在开着时有数据）：换一格看时游戏再 open 一次，数据跟着换
  ready.then(() => subscribe('tile', d => { data = d || { valid: false }; if (!data.valid && open) { open = false; removeEventListener('keydown', onKey, true); } render(); }));
  onOpen('tile', show);
  return { show };
}

const CSS = `
.tile-card .mini { height: 22px; margin: 2px 4px 2px 0; padding: 0 8px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 11px; cursor: pointer; color: var(--bone); }
.tile-card .mini:hover { border-color: var(--gold); color: var(--gold); }
.tile-card { position: absolute; z-index: 9; width: 300px; padding: 10px 14px 12px; box-sizing: border-box; display: flex; flex-direction: column; gap: 5px; font-size: 13px; animation: tcIn .18s ease; }
@keyframes tcIn { from { opacity: 0; transform: translateY(4px); } to { opacity: 1; transform: none; } }
.tile-card header { display: flex; align-items: center; gap: 8px; padding-bottom: 6px; border-bottom: 1px solid var(--bone-faint); }
.tile-card header b { flex: 1; font-family: var(--f-display); font-size: 15px; letter-spacing: 2px; }
.tile-card .hi { color: var(--gold); }
.tile-card .x { width: 22px; height: 22px; background: transparent; border: 1px solid var(--bone-faint); color: var(--bone); cursor: pointer; line-height: 1; }
.tile-card .tr { display: grid; grid-template-columns: 64px minmax(0,1fr); gap: 8px; align-items: baseline; }
.tile-card .tr > span:first-child { color: var(--bone-dim); font-size: 12px; }
.tile-card .tr b { font-weight: 500; color: var(--bone); }
.tile-card .tr.gold b { color: var(--gold); }
.tile-card .tr.teal b { color: #7fd3c4; }
.tile-card .tr.dim b { color: var(--bone-dim); }
.tile-card .pl { display: flex; flex-wrap: wrap; gap: 4px; }
.tile-card .pp { padding: 0 6px; border: 1px solid var(--bone-faint); font-size: 12px; }
.tile-card .pp.mine { border-color: rgba(233,185,73,.6); color: var(--gold); }
.tile-card .none { margin: 6px 0; color: var(--bone-dim); }
`;
