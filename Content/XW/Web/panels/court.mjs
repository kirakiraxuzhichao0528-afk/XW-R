// 临世（2.0 落地 C1-11）：能走完一次临世的最小页面，只为下指令，好看的留给 C3（C3 暂停、要换风格）。
// 数据：话题 court（XWWebTopicsCourt.cpp）：第几次临世、哪一段、敕令与召见的次数、手上的神谕牌、案卷册。
// 下令：处理案 HandleCase（Slot 线号、Id 处理方式）、一并批准 HandleCase Act.ApproveAll、换牌 SwapOracle。
// 打开：在临世里时自动开（现在正式游戏全程托管，临世一开一散，多半看不到）；预览或开发时地址加 #court。
import { t, needText, subscribe, command, action, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['Web.Court.Title', 'Web.Court.Segment', 'Web.Court.Edicts', 'Web.Court.Summons', 'Web.Court.Cards', 'Web.Court.NoCard', 'Web.Court.Deadline',
  'Web.Court.Swap', 'Web.Court.Done', 'Web.Court.NotDone', 'Web.Court.Book', 'Web.Court.NoCase', 'Web.Court.Owner', 'Web.Court.Unowned', 'Web.Court.Sudden', 'Web.Court.Suggest', 'Web.Court.ApproveAll',
  'Web.Court.Close', 'Web.Court.Tutorial', 'Web.Court.NotInCourt', 'Web.Tarot.Wands', 'Web.Tarot.Cups', 'Web.Tarot.Swords', 'Web.Tarot.Pentacles'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountCourt(root) {
  const page = document.createElement('section');
  page.className = 'court-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  let data = {}, note = '', closedFor = -1;

  function close() {
    closedFor = data.courtNo ?? -1;
    page.hidden = true;
    if (document.body.dataset.page === 'court') delete document.body.dataset.page;
    action('page', document.body.dataset.page || '');
    reportRects();
  }

  async function run(cmd) {
    const r = await command(cmd);
    note = r && !r.ok ? (r.text || r.code || '') : '';
    render();
  }

  function render() {
    const d = data;
    // 四个花色都画：亮 = 这张牌允许的做法，暗 = 不允许（用户 11-12）
    const cards = (d.cards || []).map(c => `<div class="card"><b>${esc(c.name)}</b> <span class="dim">${esc(t('Web.Court.Deadline', { Court: c.deadline }))} · ${esc(t(c.done ? 'Web.Court.Done' : 'Web.Court.NotDone'))}</span>
      ${c.canSwap ? `<button class="b" data-swap>${esc(t('Web.Court.Swap'))}</button>` : ''}
      <ul>${(c.items || []).map(i => `<li class="${i.lit ? '' : 'off'}"><span class="dim">${esc(t('Web.Tarot.' + i.suit))}</span> ${esc(i.name)}</li>`).join('')}</ul></div>`).join('') || `<p class="dim">${esc(t('Web.Court.NoCard'))}</p>`;
    const book = (d.book || []).map(c => `<div class="case${c.sudden ? ' sudden' : ''}"><div><b>${esc(c.kind)}</b> · ${esc((c.asks || []).join(' / '))}
      ${c.subject ? ' · ' + esc(c.subject) : ''} · ${c.count}${c.sudden ? ` <span class="tag">${esc(t('Web.Court.Sudden'))}</span>` : ''}</div>
      <div class="dim">${esc(c.owner ? t('Web.Court.Owner', { Name: c.owner }) : t('Web.Court.Unowned'))} · ${esc(t('Web.Court.Suggest'))} ${esc(c.suggestName)}</div>
      ${c.brief ? `<div class="brief">${esc(c.brief)}</div>` : ''}
      <div class="acts">${(c.actions || []).map(a => `<button class="b" data-case="${c.thread}" data-act="${esc(a.id)}">${esc(a.name)}</button>`).join('')}</div></div>`).join('') || `<p class="dim">${esc(t('Web.Court.NoCase'))}</p>`;
    page.innerHTML = `<header><b>${esc(t('Web.Court.Title', { N: d.courtNo || 0 }))}</b>
      <span>${esc(d.inCourt ? t('Web.Court.Segment', { Name: d.segmentName }) : t('Web.Court.NotInCourt'))}</span>
      <span>${esc(t('Web.Court.Edicts', { Used: d.edictsUsed, Max: d.edictsMax }))}</span><span>${esc(t('Web.Court.Summons', { Used: d.summonsUsed, Max: d.summonsMax }))}</span>
      <button class="b" data-close>${esc(t('Web.Court.Close'))}</button></header>
      ${d.tutorial && d.inCourt ? `<p class="tut">${esc(t('Web.Court.Tutorial'))}</p>` : ''}
      <p class="segs dim">${(d.segments || []).map(esc).join(' → ')}</p>
      ${note ? `<p class="note">${esc(note)}</p>` : ''}
      <h3>${esc(t('Web.Court.Cards'))}</h3>${cards}
      <h3>${esc(t('Web.Court.Book'))} ${d.canApproveAll ? `<button class="b" data-all>${esc(t('Web.Court.ApproveAll'))}</button>` : ''}</h3>${book}`;
    page.querySelector('[data-close]').onclick = close;
    page.querySelectorAll('[data-swap]').forEach(b => { b.onclick = () => run({ Verb: 'SwapOracle' }); });
    page.querySelectorAll('[data-all]').forEach(b => { b.onclick = () => run({ Verb: 'HandleCase', Slot: -1, Id: 'Act.ApproveAll' }); });
    page.querySelectorAll('[data-case]').forEach(b => { b.onclick = () => run({ Verb: 'HandleCase', Slot: Number(b.dataset.case), Id: b.dataset.act }); });
    reportRects();
  }

  ready.then(() => needText(KEYS).then(() => subscribe('court', d => {
    data = d || {};
    const want = (!isGame() && location.hash === '#court') || (data.inCourt && closedFor !== data.courtNo);
    if (!want) { if (!page.hidden && !data.inCourt && isGame()) close(); return; }
    page.hidden = false;
    document.body.dataset.page = 'court';
    action('page', 'court');
    render();
  })));
  return {};
}

const CSS = `
.court-page { position: absolute; inset: 40px 80px; z-index: 35; overflow: auto; padding: 16px 22px; background: rgba(11,7,9,.95); border: 1px solid var(--gold); color: var(--bone); font-size: 14px; }
.court-page header { display: flex; gap: 18px; align-items: center; flex-wrap: wrap; }
.court-page header b { font-family: var(--f-display); font-size: 20px; color: var(--gold); }
.court-page h3 { margin: 14px 0 6px; font-size: 15px; color: var(--gold); }
.court-page .dim { color: var(--bone-dim); }
.court-page li.off { opacity: .35; }
.court-page .card, .court-page .case { border: 1px solid rgba(201,168,106,.35); padding: 8px 10px; margin: 6px 0; }
.court-page .case.sudden { border-color: #c0504d; }
.court-page .tag { color: #e07a6e; }
.court-page .brief { margin: 4px 0; font-style: italic; }
.court-page .acts { display: flex; gap: 6px; flex-wrap: wrap; margin-top: 4px; }
.court-page .b { background: transparent; border: 1px solid var(--gold); color: var(--gold); cursor: pointer; padding: 2px 10px; font-size: 13px; }
.court-page .note { color: #e07a6e; }
.court-page .tut { color: var(--gold); }
.court-page ul { margin: 4px 0 0 18px; padding: 0; }
`;
