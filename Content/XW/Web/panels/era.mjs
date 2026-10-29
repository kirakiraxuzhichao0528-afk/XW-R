// 时代全屏布告（第一版落地 L9a-13）：用户定 C2 甲——全屏大字时代名、第几回合、让世界走进这个时代的几个人与那一阶。
// 数据：话题 era（XWWebTopicsEra.cpp），一直订着：进这个时代的回合就是这一回合时弹一次（远古开局不弹）；点「继续」或回车关。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['Web.Era.En', 'Web.Era.Heralds', 'Web.Era.Continue', 'Web.Era.Turn'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountEra(root) {
  const page = document.createElement('section');
  page.className = 'era-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  const shown = new Set();

  function onKey(e) { if (page.hidden) return; e.stopPropagation(); if (e.key === 'Enter' || e.key === ' ' || e.key === 'Escape') { e.preventDefault(); close(); } }

  function close() {
    page.hidden = true;
    removeEventListener('keydown', onKey, true);
    if (document.body.dataset.page === 'era') delete document.body.dataset.page;
    action('page', document.body.dataset.page || '');
    reportRects();
  }

  async function open(d) {
    await needText(KEYS);
    page.innerHTML = `<span class="en">${esc(t('Web.Era.En'))} · ${esc(t('Web.Era.Turn', { Turn: d.turn }))}</span><div class="big">${esc(d.name)}</div>
      ${(d.heralds || []).length ? `<span class="dim">${esc(t('Web.Era.Heralds', { Rank: d.rank }))}</span><div class="three">${d.heralds.map(n => `<div class="who"><span class="dia"><b>${esc((n || '?')[0])}</b></span><b>${esc(n)}</b><span class="dim">${esc(d.rank)}</span></div>`).join('')}</div>` : ''}
      <button class="btn">${ico('foot')}${esc(t('Web.Era.Continue'))}</button>`;
    page.querySelector('.btn').onclick = close;
    page.hidden = false;
    addEventListener('keydown', onKey, true);
    document.body.dataset.page = 'era';
    action('page', 'era');
    reportRects();
  }

  ready.then(() => subscribe('era', d => {
    if (!d || !d.turn || d.turn <= 1 || shown.has(d.id)) return;
    if (d.turn !== d.turnNow && isGame()) { shown.add(d.id); return; }   // 读档到别的回合：当看过
    if (!isGame() && location.hash !== '#era') return;
    shown.add(d.id);
    open(d);
  }));
  return {};
}

const CSS = `
.era-page { position: absolute; inset: 0; z-index: 40; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 18px; background: radial-gradient(ellipse at 50% 45%, rgba(143,115,230,.28), rgba(11,7,9,.97) 65%); animation: erIn .9s ease; }
@keyframes erIn { from { opacity: 0; letter-spacing: 60px; } to { opacity: 1; } }
.era-page .big { font-family: var(--f-display); font-weight: 900; font-size: 128px; letter-spacing: 32px; color: var(--bone); text-shadow: 0 0 40px rgba(143,115,230,.5); }
.era-page .dim { color: var(--bone-dim); font-size: 14px; }
.era-page .three { display: flex; gap: 34px; }
.era-page .who { display: flex; flex-direction: column; align-items: center; gap: 6px; font-size: 15px; }
.era-page .who b { font-family: var(--f-display); }
.era-page .dia { width: 56px; height: 56px; margin: 12px; transform: rotate(45deg); border: 1px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; }
.era-page .dia b { transform: rotate(-45deg); font-size: 22px; color: var(--gold); }
.era-page .btn { display: inline-flex; align-items: center; gap: 8px; height: 36px; padding: 0 18px; background: transparent; border: 1px solid var(--gold); color: var(--gold); cursor: pointer; font-size: 14px; margin-top: 10px; }
`;
