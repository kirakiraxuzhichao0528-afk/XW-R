// 日志页（第一版落地 L9a-13）：照批三样张（RawAssets/UIProto/batch3.html 的 #log）——布告、编年史、剧情、战报四页，最新的在上。
// 编年史按分组筛（全部 / 文明 / 人物 / 世界 / 神）；剧情页能只看主线、只看犹格或别国；战报是编年史里战斗类的条目（L9b 定），按回合收拢。
// 数据：本局话题 log（XWWebTopicsLog.cpp，开着这一页才拼）。L 键打开，再按 L 或 Esc 关。
import { t, needText, subscribe, action, ico, onOpen, reportRects } from '../xw.mjs';

const TABS = [['notices', 'bell', 'NoticeLog.TabNotice'], ['chronicle', 'scroll', 'NoticeLog.TabChronicle'], ['stories', 'book', 'NoticeLog.TabStory'], ['battles', 'crossed_swords', 'Web.Log.Battle']];
const GROUPS = ['', 'Civ', 'Person', 'World', 'God'];
const STORY_FILTERS = [['', 'NoticeLog.StoryAll'], ['main', 'Web.Log.MainOnly'], ['yog', 'NoticeLog.StoryYog'], ['others', 'NoticeLog.StoryOthers']];
const BATTLE_ICON = { WarDeclared: 'crossed_swords', PeaceMade: 'dove', CityCaptured: 'flag', CityRazed: 'burning_embers', CityHeld: 'shield', CivilizationFell: 'skull_crossed_bones' };
const KEYS = ['Web.Memo.Close', 'Web.Log.Title', 'Web.Log.En', 'Web.Log.Battle', 'Web.Log.MainOnly', 'Web.Log.EmptyBattle', 'Web.Story.Main', 'Web.Story.Ending',
  'NoticeLog.TabNotice', 'NoticeLog.TabChronicle', 'NoticeLog.TabStory', 'NoticeLog.GroupAll', 'NoticeLog.StoryAll', 'NoticeLog.StoryYog', 'NoticeLog.StoryOthers',
  'NoticeLog.Empty', 'NoticeLog.EmptyChronicle', 'NoticeLog.EmptyStory', 'NoticeLog.TurnLabel', ...GROUPS.slice(1).map(g => 'Chronicle.Group.' + g)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountLog(root) {
  const page = document.createElement('section');
  page.className = 'log-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, unsub = [], tab = 'notices', group = '', storyFilter = '';

  const turn = n => esc(t('NoticeLog.TurnLabel', { Turn: n }));
  const empty = key => `<p class="none">${esc(t(key))}</p>`;
  const rowsNotices = list => list.length ? list.map(r => `<div class="lrow"><span class="t num">${turn(r.turn)}</span>${ico('bell')}
      <span class="tx">${r.title ? `<b>${esc(r.title)}</b>` : ''}<span>${esc(r.text)}</span></span></div>`).join('') : empty('NoticeLog.Empty');
  const rowsChronicle = list => {
    const rows = list.filter(r => !group || r.group === group);
    return rows.length ? rows.map(r => `<div class="lrow ${r.major ? 'major' : ''}"><span class="t num">${turn(r.turn)}</span><span class="pill">${esc(r.groupName)}</span>
      <span class="tx"><span>${esc(r.text)}</span></span></div>`).join('') : empty('NoticeLog.EmptyChronicle');
  };
  const rowsStories = list => {
    const rows = list.filter(r => storyFilter === 'main' ? r.main : storyFilter === 'yog' ? r.yog : storyFilter === 'others' ? !r.yog : true);
    return rows.length ? rows.map(r => `<div class="lrow ${r.awaiting ? 'major' : ''}"><span class="t num">${turn(r.turn)}</span>${ico('book')}
      <span class="tx"><b>${esc(r.text)}</b>${r.body ? `<span class="dim">${esc(r.body)}</span>` : ''}</span>
      <span class="tags">${r.main ? `<span class="pill g">${esc(t('Web.Story.Main'))}</span>` : ''}${r.ending ? `<span class="pill r">${esc(t('Web.Story.Ending'))}</span>` : ''}${r.civ ? `<span class="pill">${esc(r.civ)}</span>` : ''}</span></div>`).join('')
      : empty('NoticeLog.EmptyStory');
  };
  // 战报：同一回合的收成一块（每轮谁伤谁、谁投降被俘要等战斗记录，现在只有编年史里的几类）
  const rowsBattles = list => {
    if (!list.length) return empty('Web.Log.EmptyBattle');
    const blocks = [];
    for (const r of list) { const last = blocks[blocks.length - 1]; if (last && last.turn === r.turn) last.rows.push(r); else blocks.push({ turn: r.turn, rows: [r] }); }
    return blocks.map(b => `<div class="bblock"><span class="bt num">${turn(b.turn)}</span><div class="brows">${b.rows.map(r => `<div class="brow ${r.major ? 'major' : ''} ${r.mine ? 'mine' : ''}">${ico(BATTLE_ICON[r.kind] || 'crossed_swords')}<span>${esc(r.text)}</span></div>`).join('')}</div></div>`).join('');
  };

  function filters() {
    if (tab === 'chronicle') return `<div class="tg">${GROUPS.map(g => `<button aria-pressed="${group === g}" data-g="${g}">${esc(t(g ? 'Chronicle.Group.' + g : 'NoticeLog.GroupAll'))}</button>`).join('')}</div>`;
    if (tab === 'stories') return `<div class="tg">${STORY_FILTERS.map(([k, n]) => `<button aria-pressed="${storyFilter === k}" data-s="${k}">${esc(t(n))}</button>`).join('')}</div>`;
    return '';
  }

  function render() {
    if (page.hidden || !data.valid) return;
    const list = data[tab] || [];
    const body = tab === 'notices' ? rowsNotices(list) : tab === 'chronicle' ? rowsChronicle(list) : tab === 'stories' ? rowsStories(list) : rowsBattles(list);
    const scroll = page.querySelector('.lst')?.scrollTop || 0;
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('scroll_unfurled')}</span><span><h1>${esc(t('Web.Log.Title'))}</h1><span class="en">${esc(t('Web.Log.En'))}</span></span><span class="ghost">CHRONICLE</span></header>
      <div class="lbody glass cut-br">
        <div class="tabs">${TABS.map(([k, i, n]) => `<button aria-selected="${tab === k}" data-t="${k}">${ico(i)}${esc(t(n))}<small class="num">${(data[k] || []).length}</small></button>`).join('')}</div>
        ${filters()}
        <div class="lst">${body}</div>
      </div>`;
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-t]').forEach(b => b.onclick = () => { tab = b.dataset.t; render(); page.querySelector('.lst').scrollTop = 0; });
    page.querySelectorAll('[data-g]').forEach(b => b.onclick = () => { group = b.dataset.g; render(); });
    page.querySelectorAll('[data-s]').forEach(b => b.onclick = () => { storyFilter = b.dataset.s; render(); });
    page.querySelector('.lst').scrollTop = scroll;
    reportRects();
  }

  function onKey(e) {
    if (page.hidden) return;
    if (e.key === 'Escape' || e.key === 'l' || e.key === 'L') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('log', d => { data = d || { valid: false }; render(); }));
      addEventListener('keydown', onKey, true);
      page.hidden = false;
      document.body.dataset.page = 'log';
      action('page', 'log');
      render();
    } else {
      removeEventListener('keydown', onKey, true);
      page.hidden = true;
      if (document.body.dataset.page === 'log') delete document.body.dataset.page;
      action('page', document.body.dataset.page || '');
      reportRects();
    }
  }

  onOpen('log', show);
  return { show };
}

const CSS = `
.log-page { position: absolute; inset: 0; z-index: 12; background: rgba(11,7,9,.72); animation: lgIn .25s ease; }
@keyframes lgIn { from { opacity: 0; } to { opacity: 1; } }
.log-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.log-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.log-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.log-page .lbody { position: absolute; left: 50%; top: 96px; bottom: 24px; width: min(1000px, calc(100% - 48px)); transform: translateX(-50%); display: flex; flex-direction: column; gap: 10px; padding: 14px 20px; box-sizing: border-box; }
.log-page .tabs { display: flex; gap: 4px; border-bottom: 1px solid var(--bone-faint); }
.log-page .tabs button { display: inline-flex; align-items: center; gap: 8px; padding: 8px 18px; background: transparent; border: 0; border-bottom: 2px solid transparent; color: var(--bone-dim); cursor: pointer; font-size: 15px; font-family: var(--f-display); }
.log-page .tabs button[aria-selected="true"] { color: var(--gold); border-bottom-color: var(--gold); }
.log-page .tabs button .ico { color: var(--gold); }
.log-page .tabs small { font-size: 11px; color: var(--bone-dim); }
.log-page .tg { display: flex; gap: 6px; flex-wrap: wrap; }
.log-page .tg button { padding: 3px 12px; border: 1px solid var(--bone-faint); background: transparent; color: var(--bone-dim); cursor: pointer; font-size: 13px; }
.log-page .tg button[aria-pressed="true"] { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.08); }
.log-page .lst { flex: 1; min-height: 0; overflow: auto; display: flex; flex-direction: column; gap: 2px; padding-right: 6px; }
.log-page .lrow { display: grid; grid-template-columns: 96px auto minmax(0,1fr) auto; gap: 10px; align-items: start; padding: 8px 6px; border-bottom: 1px dashed rgba(239,228,204,.08); font-size: 14px; }
.log-page .lrow .t { color: var(--bone-dim); font-size: 12px; padding-top: 2px; }
.log-page .lrow > .ico { color: var(--gold); padding-top: 2px; }
.log-page .lrow .tx { display: flex; flex-direction: column; gap: 3px; white-space: pre-wrap; }
.log-page .lrow .tx b { font-family: var(--f-display); color: #f1d58f; }
.log-page .lrow .dim { color: var(--bone-dim); font-size: 13px; }
.log-page .lrow.major .tx > span:first-child, .log-page .lrow.major .tx b { color: var(--rose); }
.log-page .tags { display: flex; gap: 6px; }
.log-page .pill { padding: 1px 8px; border: 1px solid var(--bone-faint); font-size: 11px; color: var(--bone-dim); white-space: nowrap; }
.log-page .pill.g { border-color: rgba(233,185,73,.6); color: var(--gold); }
.log-page .pill.r { border-color: rgba(201,74,90,.7); color: var(--rose); }
.log-page .bblock { display: grid; grid-template-columns: 96px minmax(0,1fr); gap: 10px; padding: 10px 6px; border-bottom: 1px solid var(--bone-faint); }
.log-page .bt { color: var(--bone-dim); font-size: 12px; padding-top: 3px; }
.log-page .brows { display: flex; flex-direction: column; gap: 5px; }
.log-page .brow { display: flex; gap: 10px; align-items: center; font-size: 14px; }
.log-page .brow .ico { color: var(--bone-dim); }
.log-page .brow.mine .ico { color: var(--gold); }
.log-page .brow.major span { color: var(--rose); }
.log-page .none { color: var(--bone-dim); font-size: 14px; text-align: center; margin: 40px 0; }
`;
