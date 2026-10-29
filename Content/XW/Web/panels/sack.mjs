// 城破处置（第一版落地 L9a-12）：照批二样张（RawAssets/UIProto/batch2.html 的 #battle 右侧），用户定 B5 乙——正中弹窗，选完才能做别的。
// 数据：话题 sack（XWWebTopicsSack.cpp），一直订着：本国这一回合刚攻下、还没处置的城有就弹。
// 占领 = 不下令（照旧占着，这一座这一回合不再弹）；劫掠、屠城走敕令 Pillage / Massacre（TargetCity）；焚城走指令 Raze（City）。
import { t, needText, subscribe, command, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['Web.Sack.' + 'Title', ...['En', 'Hint', 'Occupy', 'OccupyNote', 'Pillage', 'PillageNote', 'Massacre', 'MassacreNote', 'Raze', 'RazeNote', 'Pop'].map(k => 'Web.Sack.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountSack(root) {
  const page = document.createElement('section');
  page.className = 'sack-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  const handled = new Set();   // 这一回合处置过（或选了占领）的城：城句柄 + 回合
  let cur = null, result = '', busy = false;

  function render() {
    if (!cur) return;
    const opt = (k, icon, bad, extra = '') => `<button class="fopt ${bad ? 'bad' : ''}" data-k="${k}" ${extra}>${ico(icon)}<span><b>${esc(t('Web.Sack.' + k))}</b><small>${esc(t('Web.Sack.' + k + 'Note'))}</small></span></button>`;
    page.innerHTML = `<div class="card glass"><span class="en">${esc(t('Web.Sack.En'))}</span><h3>${esc(t('Web.Sack.Title', { City: cur.name }))}</h3>
      <p class="hint">${esc(t('Web.Sack.Hint'))} · ${esc(t('Web.Sack.Pop', { Pop: cur.pop }))}</p>
      ${opt('Occupy', 'flag_objective', false)}${opt('Pillage', 'coins_pile', false)}${opt('Massacre', 'skull_crossed_bones', true)}
      <button class="btn red" data-k="Raze" ${cur.canRaze ? '' : `disabled title="${esc(cur.razeWhy)}"`}>${ico('burning_embers')}${esc(t('Web.Sack.Raze'))}<small>${esc(cur.canRaze ? t('Web.Sack.RazeNote') : cur.razeWhy)}</small></button>
      <small class="res">${esc(result)}</small></div>`;
    page.querySelectorAll('[data-k]').forEach(b => b.onclick = () => pick(b.dataset.k));
    reportRects();
  }

  async function pick(k) {
    if (!cur || busy) return;
    const key = cur.h + '@' + cur.turn;
    if (k === 'Occupy') { handled.add(key); hide(); return; }
    busy = true;
    const c = k === 'Raze' ? { Verb: 'Raze', City: cur.h } : { Verb: 'IssueEdict', Id: k, TargetCity: cur.h };
    const r = await command(c);
    busy = false;
    if (r.ok) { handled.add(key); hide(); return; }
    result = r.text || r.code || '';
    render();
  }

  function onKey(e) { if (!page.hidden) { e.stopPropagation(); if (e.key === 'Escape') e.preventDefault(); } }   // 选完才能做别的：键都吃掉

  function hide() {
    if (page.hidden) return;
    page.hidden = true;
    removeEventListener('keydown', onKey, true);
    delete document.body.dataset.page;
    action('page', '');
    cur = null;
    reportRects();
  }

  async function open(c) {
    await needText(KEYS);
    cur = c;
    result = '';
    if (page.hidden) {
      page.hidden = false;
      addEventListener('keydown', onKey, true);
      document.body.dataset.page = 'sack';
      action('page', 'sack');
    }
    render();
  }

  ready.then(() => subscribe('sack', d => {
    const next = (d?.cities || []).find(c => !handled.has(c.h + '@' + c.turn));
    if (!next) { hide(); return; }
    if (!isGame() && location.hash !== '#sack') return;   // 预览里只在 #sack 时弹
    if (!cur || cur.h !== next.h) open(next); else { cur = next; render(); }
  }));
  return {};
}

const CSS = `
.sack-page { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center; background: rgba(11,7,9,.6); z-index: 20; animation: skIn .25s ease; }
@keyframes skIn { from { opacity: 0; } to { opacity: 1; } }
.sack-page .card { width: 520px; padding: 22px 26px; box-sizing: border-box; border-top: 3px solid var(--crimson); display: flex; flex-direction: column; gap: 10px; }
.sack-page h3 { margin: 0; font-family: var(--f-display); font-weight: 900; font-size: 26px; letter-spacing: 3px; }
.sack-page .hint { margin: 0; font-size: 13px; color: var(--bone-dim); }
.sack-page .fopt { display: grid; grid-template-columns: 40px minmax(0,1fr); gap: 12px; align-items: center; padding: 12px 14px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); text-align: left; cursor: pointer; color: var(--bone); }
.sack-page .fopt:hover { border-color: var(--gold); background: rgba(233,185,73,.06); }
.sack-page .fopt > .ico { font-size: 28px; color: var(--gold); }
.sack-page .fopt.bad > .ico { color: var(--rose); }
.sack-page .fopt b { font-family: var(--f-display); font-size: 18px; }
.sack-page .fopt small { display: block; font-size: 12px; line-height: 1.5; color: var(--bone-dim); }
.sack-page .btn { display: inline-flex; align-items: center; gap: 8px; align-self: flex-start; height: 32px; padding: 0 12px; background: transparent; border: 1px solid var(--rose); color: #ffb3bc; font-size: 13px; cursor: pointer; }
.sack-page .btn .ico { color: var(--rose); }
.sack-page .btn small { font-size: 11px; color: var(--bone-dim); }
.sack-page .btn:disabled { opacity: .5; cursor: not-allowed; }
.sack-page .res { min-height: 14px; font-size: 12px; color: var(--rose); }
`;
