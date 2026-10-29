// 探索页（第一版落地 L9a-11）：照批二样张（RawAssets/UIProto/batch2.html 的 #explore）——
// 左边这一章：地点、难度、可怕程度菱形、正文、选择（普通写考哪几项四维与期望，打的标红，特殊的标青）；右边队伍四维、这一章拿到线索的几率、正在探的几处。
// 数据：话题 explore（XWWebTopicsExplore.cpp），看哪一处用 action('param', 'exploreSite|Id') 报。等玩家选时能直接选：指令 ExploreChoose（Amount = 探索点、Id = 选择）。
// 入口：敕令页「办着的差事」里探索那一行的「看探索」；开发命令 XW.Web demo explore。办成的收获走碎瓶结算（还没做，需求总表 G5）。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', ...['Title', 'En', 'Sites', 'NoSite', 'Chapter', 'Difficulty', 'Dread', 'Clues', 'Choices', 'Fight', 'Special', 'Checks', 'Expected', 'Team', 'Leader',
  'Chance', 'Await', 'AwaitHint', 'Watching', 'Choose', 'Withdraw', 'Key', 'Fighting', 'Suggested', 'Turns'].map(k => 'Web.Explore.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountExplore(root) {
  const page = document.createElement('section');
  page.className = 'explore-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { sites: [] }, unsub = [], result = '', busy = false;

  function render() {
    const s = data.site;
    const sites = (data.sites || []).map(x => `<button class="site ${s && x.id === s.id ? 'cur' : ''}" data-site="${x.id}">${ico('ancient_ruins')}<span><b>${esc(x.name)}</b><small>${esc(x.kind)} · ${esc(t('Web.Explore.Chapter', { Now: x.chapter + 1, All: x.chapters }))}</small></span>${x.await ? '<span class="dot"></span>' : ''}</button>`).join('');
    let main = `<p class="none">${esc(t('Web.Explore.NoSite'))}</p>`, side = '';
    if (s) {
      const canChoose = s.await;
      const choices = (s.choices || []).map(c => `<button class="choice ${c.combat ? 'fight' : c.special ? 'special' : ''} ${s.suggested === c.id ? 'sug' : ''}" data-choice="${esc(c.id)}" ${canChoose ? '' : 'disabled'}>
        ${ico(c.combat ? 'crossed_swords' : c.special ? 'eye' : 'footprint')}<span><b>${esc(c.text)}</b><small>${c.combat ? esc(t('Web.Explore.Fight')) : `${c.special ? esc(t('Web.Explore.Special')) + ' · ' : ''}${esc(t('Web.Explore.Checks', { Attrs: (c.attrs || []).join('、') }))}${c.modifier ? ` · ${c.modifier > 0 ? '+' : ''}${c.modifier}` : ''}`}${s.suggested === c.id ? ' · ' + esc(t('Web.Explore.Suggested')) : ''}</small></span>
        <span class="exp num">${c.combat ? '—' : esc(t('Web.Explore.Expected', { Value: Math.round(c.expected * 10) / 10 }))}</span></button>`).join('');
      main = `<span class="art">${ico('dungeon_gate')}</span><span class="en">${esc(s.kindId)} · ${esc(s.kind)} · ${esc(t('Web.Explore.Difficulty', { Value: s.difficulty }))}</span><h2>${esc(s.name)}</h2>
        <div class="meta"><span>${esc(t('Web.Explore.Chapter', { Now: Math.min(s.chapter + 1, s.chapters), All: s.chapters }))}</span><span class="dread">${esc(t('Web.Explore.Dread'))} ${[0, 1, 2].map(k => `<i class="${k < (s.dread || 0) ? 'on' : ''}"></i>`).join('')}</span>
          <span>${esc(t('Web.Explore.Clues', { Count: s.clues }))}</span><span>${esc(t('Web.Explore.Turns', { Now: s.chapterTurns, All: s.turnsPerChapter }))}</span>${s.key ? `<span class="pill g">${esc(t('Web.Explore.Key'))}</span>` : ''}${s.fighting ? `<span class="pill r">${esc(t('Web.Explore.Fighting'))}</span>` : ''}</div>
        ${s.text ? `<p class="prose">${esc(s.text)}</p>` : ''}
        ${sec('', t('Web.Explore.Choices'), 'CHOICES')}${choices}
        <div class="foot">${canChoose ? `<span class="pill r">${ico('hourglass')}${esc(t('Web.Explore.Await'))}</span>` : `<span class="dim">${esc(t(s.memorial ? 'Web.Explore.AwaitHint' : 'Web.Explore.Watching'))}</span>`}
          ${canChoose ? `<button class="btn red" data-choice="Withdraw">${ico('hand')}${esc(t('Web.Explore.Withdraw'))}</button>` : ''}<small class="res">${esc(result)}</small></div>`;
      side = `<div class="glass cut-br panel">${sec('people', t('Web.Explore.Team'), 'PARTY')}${(s.team || []).map(m => `<div class="member"><span class="dia"><b>${esc((m.name || '?')[0])}</b></span><span><b>${esc(m.name)}</b>${m.leader ? ` <small class="dim">${esc(t('Web.Explore.Leader'))}</small>` : ''}
          <span class="attrs">${(m.attrs || []).map(a => `<span>${esc(a.name)}<b class="num">${Math.round(a.value)}</b></span>`).join('')}</span></span></div>`).join('')}
        <div class="row"><span class="dim">${esc(t('Web.Explore.Chance'))}</span><span class="num">${Math.round((s.chance || 0) * 100)}%</span></div></div>`;
    }
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('ancient_ruins')}</span><span><h1>${esc(t('Web.Explore.Title'))}</h1><span class="en">${esc(t('Web.Explore.En'))}</span></span><span class="ghost">EXPEDITION</span><span class="grow"></span></header>
      <div class="scene glass cut-br">${main}</div>
      <aside class="eside">${side}<div class="glass cut-br panel">${sec('compass', t('Web.Explore.Sites'), 'SITES')}${sites || `<p class="none">${esc(t('Web.Explore.NoSite'))}</p>`}</div></aside>`;
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-site]').forEach(b => b.onclick = () => { action('param', 'exploreSite|' + b.dataset.site); result = ''; });
    page.querySelectorAll('[data-choice]').forEach(b => b.onclick = () => choose(b.dataset.choice));
    reportRects();
  }

  async function choose(id) {
    const s = data.site;
    if (!s || busy) return;
    busy = true;
    const r = await command({ Verb: 'ExploreChoose', Amount: s.id, Id: id });
    busy = false;
    result = r.text || r.code || '';
    render();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  // 打开时可以带一处（敕令页的「看探索」）：__xw.open('explore', 探索点 Id)
  async function show(on, siteId) {
    if (on && siteId !== undefined && siteId !== null && siteId !== true) action('param', 'exploreSite|' + siteId);
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('explore', d => { data = d || { sites: [] }; render(); }));
      addEventListener('keydown', onKey, true);
    } else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'explore'; else delete document.body.dataset.page;
    action('page', on ? 'explore' : '');
    result = '';
    if (on) render(); else reportRects();
  }

  onOpen('explore', show);
  return { show };
}

const CSS = `
.explore-page { position: absolute; inset: 0; display: grid; grid-template-columns: minmax(0,1fr) 400px; gap: 16px; padding: 92px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.5); animation: exIn .3s ease; }
@keyframes exIn { from { opacity: 0; transform: scale(.985); } to { opacity: 1; transform: none; } }
.explore-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.explore-page .phead .grow { flex: 1; }
.explore-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.explore-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.explore-page .scene { position: relative; min-width: 0; overflow: auto; padding: 22px 28px; display: flex; flex-direction: column; gap: 6px; }
.explore-page .scene .art { position: absolute; right: -30px; top: -20px; font-size: 300px; color: rgba(79,216,189,.05); pointer-events: none; }
.explore-page .scene h2 { margin: 2px 0 0; font-family: var(--f-display); font-weight: 900; font-size: 30px; letter-spacing: 4px; }
.explore-page .meta { display: flex; flex-wrap: wrap; gap: 14px; align-items: center; font-size: 13px; color: var(--bone-dim); }
.explore-page .dread { display: inline-flex; gap: 4px; align-items: center; }
.explore-page .dread i { width: 9px; height: 9px; transform: rotate(45deg); border: 1px solid var(--rose); display: inline-block; }
.explore-page .dread i.on { background: var(--rose); }
.explore-page .prose { max-width: 760px; font-family: var(--f-display); font-size: 17px; line-height: 1.9; color: #e8dcc2; margin: 10px 0; }
.explore-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 6px 0 2px; }
.explore-page .sec > .ico { color: var(--gold); align-self: center; }
.explore-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.explore-page .choice { display: grid; grid-template-columns: 34px minmax(0,1fr) 130px; gap: 14px; align-items: center; width: 100%; padding: 12px 14px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); text-align: left; cursor: pointer; color: var(--bone); }
.explore-page .choice:hover:not(:disabled) { border-color: var(--gold); background: rgba(233,185,73,.06); }
.explore-page .choice:disabled { cursor: default; }
.explore-page .choice > .ico { font-size: 24px; color: var(--gold); }
.explore-page .choice.fight > .ico { color: var(--rose); } .explore-page .choice.special > .ico { color: var(--teal); }
.explore-page .choice.sug { box-shadow: inset 3px 0 0 var(--gold); }
.explore-page .choice b { font-family: var(--f-display); font-size: 16px; font-weight: 600; }
.explore-page .choice small { display: block; font-size: 12px; color: var(--bone-dim); }
.explore-page .exp { text-align: right; font-size: 13px; }
.explore-page .foot { display: flex; align-items: center; gap: 12px; margin-top: auto; padding-top: 10px; }
.explore-page .eside { display: flex; flex-direction: column; gap: 12px; min-width: 0; overflow: auto; }
.explore-page .panel { padding: 12px 16px; }
.explore-page .member { display: grid; grid-template-columns: 44px minmax(0,1fr); gap: 8px; align-items: center; padding: 8px 0; border-top: 1px solid var(--bone-faint); }
.explore-page .member b { font-family: var(--f-display); }
.explore-page .dia { width: 30px; height: 30px; margin: 5px; transform: rotate(45deg); border: 1px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; }
.explore-page .dia b { transform: rotate(-45deg); font-size: 13px; color: var(--gold); }
.explore-page .attrs { display: grid; grid-template-columns: repeat(4, 1fr); gap: 4px; font-size: 11px; color: var(--bone-dim); margin-top: 2px; }
.explore-page .attrs b { display: block; font-size: 14px; color: var(--bone); }
.explore-page .row { display: flex; justify-content: space-between; font-size: 13px; margin-top: 8px; }
.explore-page .site { position: relative; display: flex; gap: 10px; align-items: center; width: 100%; padding: 8px 6px; border: 0; border-top: 1px solid var(--bone-faint); background: transparent; text-align: left; cursor: pointer; color: var(--bone); }
.explore-page .site.cur { background: rgba(239,228,204,.1); }
.explore-page .site > .ico { font-size: 20px; color: var(--gold); }
.explore-page .site b { font-family: var(--f-display); font-size: 14px; display: block; }
.explore-page .site small { font-size: 11px; color: var(--bone-dim); }
.explore-page .site .dot { position: absolute; right: 8px; top: 10px; width: 8px; height: 8px; border-radius: 50%; background: var(--crimson); }
.explore-page .pill { display: inline-flex; align-items: center; gap: 4px; padding: 1px 8px; border: 1px solid var(--bone-faint); font-size: 12px; }
.explore-page .pill.g { border-color: rgba(233,185,73,.6); color: var(--gold); }
.explore-page .pill.r { border-color: rgba(255,138,150,.6); color: var(--rose); }
.explore-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 30px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); }
.explore-page .btn.red { border-color: var(--rose); color: #ffb3bc; }
.explore-page .btn .ico { color: var(--rose); }
.explore-page .dim, .explore-page .none { color: var(--bone-dim); font-size: 13px; }
.explore-page .res { font-size: 12px; color: var(--bone-dim); }
`;
