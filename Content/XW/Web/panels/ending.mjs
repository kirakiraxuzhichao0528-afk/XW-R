// 结局（第一版落地 L9a-13）：照批三样张（RawAssets/UIProto/batch3.html 的 #ending）。结局那一段旁白走剧情页（story.mjs，层「结局」标红）；
// 演完翻本朝史（用户定 C3：米色纸面，一段一页），合上是结束画面（大字细分死因、怎么死的、坚持了几回合、最后的大事、读档 / 回主菜单 / 留下来看地图）。
// 数据：本局话题 ending（XWWebTopicsLog.cpp），一直订着：失败画面一开（serial 变了）就自己打开；storyOpen 时等剧情演完。
// 再开一次失败画面（留下来看地图后又点了结束回合）直接到结束画面，不再翻本朝史。按钮回 action('ending.load' / 'ending.menu' / 'ending.stay')。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const CAUSES = ['OldAge', 'Sacrifice', 'Overwork', 'Assassinated', 'Usurped', 'Battle', 'Slain', 'Other'];
const KEYS = ['Web.Ending.History', 'Web.Ending.HistoryEn', 'Web.Ending.HistoryOf', 'Web.Ending.Page', 'Web.Ending.Prev', 'Web.Ending.Next', 'Web.Ending.CloseBook',
  'Web.Ending.Skip', 'Web.Ending.GameOver', 'Web.Ending.Again', 'GameOver.Load', 'GameOver.Menu', 'GameOver.Stay', 'GameOver.LastEvents', 'GameOver.NoEvents',
  ...CAUSES.map(c => 'Web.Ending.Cause.' + c)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountEnding(root) {
  const page = document.createElement('section');
  page.className = 'ending-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, serial = -1, waiting = false, step = 'end', at = 0, read = false;

  function render() {
    if (page.hidden || !data.valid) return;
    const d = data, hist = d.history || [];
    if (step === 'history' && hist.length) {
      const last = at >= hist.length - 1;
      page.innerHTML = `<button class="skip" data-k="skip">${ico('hourglass')}${esc(t('Web.Ending.Skip'))}</button>
        <div class="book"><span class="sub">${esc(t('Web.Ending.HistoryEn'))} · ${esc(t('Web.Ending.History'))}</span>
          <h2>${esc(d.who ? t('Web.Ending.HistoryOf', { Who: d.who }) : t('Web.Ending.History'))}</h2>
          <p>${esc(hist[at])}</p>
          <div class="pg"><button class="btn" data-k="prev" ${at > 0 ? '' : 'disabled'}>${ico('foot')}${esc(t('Web.Ending.Prev'))}</button>
            <span class="num">${esc(t('Web.Ending.Page', { Now: at + 1, All: hist.length }))}</span>
            <button class="btn ${last ? 'go' : ''}" data-k="${last ? 'close' : 'next'}">${ico(last ? 'book' : 'foot')}${esc(t(last ? 'Web.Ending.CloseBook' : 'Web.Ending.Next'))}</button></div></div>`;
    } else {
      const evs = d.events || [];
      page.innerHTML = `<div class="endcard"><span class="en">${esc(t('Web.Ending.GameOver', { Turn: d.turn }))}</span>
        <div class="big">${esc(d.causeText || d.title)}</div>
        <p class="msg">${esc(d.message)}</p><span class="line">${esc(d.turnLine)}</span>
        <div class="evs"><span class="en">${esc(t('GameOver.LastEvents'))}</span>${evs.length ? evs.map(e => `<div>${esc(e)}</div>`).join('') : `<div class="dim">${esc(t('GameOver.NoEvents'))}</div>`}</div>
        <span class="dim">${esc(d.counts)}</span>
        <div class="acts"><button class="jb red" data-k="load"><span class="jd">${ico('scroll')}</span><span class="jt"><b>${esc(t('GameOver.Load'))}</b><small>LOAD</small></span></button>
          <button class="jb blk" data-k="menu"><span class="jd">${ico('wooden_door')}</span><span class="jt"><b>${esc(t('GameOver.Menu'))}</b><small>MENU</small></span></button></div>
        <div class="acts small"><button class="btn" data-k="stay">${ico('eye')}${esc(t('GameOver.Stay'))}</button>
          ${hist.length ? `<button class="btn" data-k="again">${ico('book')}${esc(t('Web.Ending.Again'))}</button>` : ''}</div></div>`;
    }
    page.querySelectorAll('[data-k]').forEach(b => b.onclick = () => press(b.dataset.k));
    reportRects();
  }

  function press(k) {
    const hist = data.history || [];
    if (k === 'next' && at < hist.length - 1) { at++; render(); }
    else if (k === 'prev' && at > 0) { at--; render(); }
    else if (k === 'close' || k === 'skip') { step = 'end'; read = true; render(); }
    else if (k === 'again') { step = 'history'; at = 0; render(); }
    else if (k === 'load' || k === 'menu' || k === 'stay') { hide(); action('ending.' + k); }
  }

  function onKey(e) {
    if (page.hidden) return;
    e.stopPropagation();
    if (step !== 'history') return;
    if (e.key === 'Enter' || e.key === ' ' || e.key === 'ArrowRight') { e.preventDefault(); press(at >= (data.history || []).length - 1 ? 'close' : 'next'); }
    else if (e.key === 'ArrowLeft') { e.preventDefault(); press('prev'); }
  }

  async function open() {
    await needText(KEYS);
    step = !read && (data.history || []).length ? 'history' : 'end';
    at = 0;
    page.hidden = false;
    addEventListener('keydown', onKey, true);
    document.body.dataset.page = 'ending';
    action('page', 'ending');
    render();
  }

  function hide() {
    if (page.hidden) return;
    page.hidden = true;
    removeEventListener('keydown', onKey, true);
    if (document.body.dataset.page === 'ending') delete document.body.dataset.page;
    action('page', document.body.dataset.page || '');
    reportRects();
  }

  // 一直订着：读档、重建界面时网页会重载；结局那段剧情还在演（storyOpen）就等它，演完这个话题会变、再推一次
  ready.then(() => subscribe('ending', d => {
    data = d || { valid: false };
    if (!data.valid) { hide(); waiting = false; return; }
    if (!isGame() && location.hash !== '#ending') return;
    if (data.serial !== serial) { serial = data.serial; waiting = true; }
    if (waiting && !data.storyOpen) { waiting = false; open(); return; }
    render();
  }));
  return {};
}

const CSS = `
.ending-page { position: absolute; inset: 0; z-index: 41; background: radial-gradient(ellipse at 50% 40%, rgba(58,14,22,.96), rgba(11,7,9,.99) 65%);   /* 地图不能从中间透出来 */ animation: edIn .8s ease; display: flex; align-items: center; justify-content: center; }
@keyframes edIn { from { opacity: 0; } to { opacity: 1; } }
.ending-page .book { position: relative; width: min(820px, calc(100% - 48px)); min-height: 420px; padding: 40px 60px 28px; box-sizing: border-box; display: flex; flex-direction: column; background: #efe4cc; color: #2a1d17; box-shadow: 0 30px 80px rgba(0,0,0,.6); animation: bkIn .5s ease; }
.ending-page .book::before { content: ""; position: absolute; inset: 0; background: url(tex/plaster.jpg) center/512px, url(tex/linen.jpg) center/420px; opacity: .22; mix-blend-mode: multiply; pointer-events: none; }
.ending-page .book > * { position: relative; }
@keyframes bkIn { from { opacity: 0; transform: translateY(14px); } to { opacity: 1; transform: none; } }
.ending-page .book h2 { margin: 6px 0 0; font-family: var(--f-display); font-weight: 900; font-size: 30px; letter-spacing: 6px; text-align: center; }
.ending-page .book .sub { text-align: center; font-family: var(--f-tech); letter-spacing: 4px; font-size: 11px; color: #7a5a3a; }
.ending-page .book p { flex: 1; font-family: var(--f-display); font-size: 19px; line-height: 2.1; text-indent: 2em; margin: 22px 0; white-space: pre-wrap; }
.ending-page .book .pg { display: flex; justify-content: space-between; align-items: center; font-size: 13px; color: #7a5a3a; }
.ending-page .book .btn { color: #4a3424; border-color: rgba(74,52,36,.45); }
.ending-page .book .btn .ico { color: #7d1724; }
.ending-page .book .btn.go { border-color: #7d1724; color: #7d1724; }
.ending-page .book .btn[disabled] { opacity: .35; cursor: default; }
.ending-page .btn { display: inline-flex; align-items: center; gap: 8px; height: 34px; padding: 0 16px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); cursor: pointer; font-size: 14px; }
.ending-page .btn .ico { color: var(--gold); }
.ending-page .skip { position: absolute; right: 28px; top: 24px; display: inline-flex; align-items: center; gap: 6px; height: 32px; padding: 0 14px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-line); color: var(--bone); cursor: pointer; font-size: 13px; }
.ending-page .skip .ico { color: var(--gold); }
.ending-page .endcard { display: flex; flex-direction: column; align-items: center; gap: 12px; max-width: 900px; padding: 0 24px; text-align: center; }
.ending-page .big { font-family: var(--f-display); font-weight: 900; font-size: 72px; letter-spacing: 16px; color: var(--rose); text-shadow: 0 0 40px rgba(125,23,36,.6); }
.ending-page .msg { margin: 0; font-family: var(--f-display); font-size: 18px; line-height: 1.8; color: #efe4cc; white-space: pre-wrap; }
.ending-page .line { color: var(--gold); font-size: 14px; }
.ending-page .evs { display: flex; flex-direction: column; gap: 3px; margin-top: 8px; padding: 10px 18px; border-top: 1px solid var(--bone-faint); border-bottom: 1px solid var(--bone-faint); font-size: 13px; color: var(--bone); text-align: left; max-height: 220px; overflow: auto; }
.ending-page .evs .en { text-align: center; margin-bottom: 4px; }
.ending-page .dim { color: var(--bone-dim); font-size: 13px; }
.ending-page .acts { display: flex; gap: 14px; margin-top: 8px; }
.ending-page .acts.small { margin-top: 0; }
`;
