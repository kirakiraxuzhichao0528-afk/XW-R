// 城市页（第一版落地 L9a-7）：照批二样张（RawAssets/UIProto/batch2.html 的 #city），用户定 B1 甲——左栏分页、中间内容、右栏常驻民心 / 灾害 / 关着的人 / 城防。
// 选中本国的城时游戏打开它（__xw.open('city')）。数据：本局话题 city（XWWebTopicsCity.cpp）。
// 按钮照 Slate 城市面板的序号走：action('city.entry', 序号)。要回到地图上选格的（放区域、瞄准、出城、看位置）和弹别的窗的（打造、确认、看人）先把页收起、城仍选着；
// Esc / 返回 = 取消选城（action('city.close')）。关着的人、采纳献策走敕令。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';

// 页：用 Slate 面板的页号（0 产出 · 1 购买 · 2 人 · 3 城防 · 4 区域 · 5 库 · 6 民心），加网页自己的规划、灾害
const TABS = [
  { id: 'yield', page: 0, icon: 'wheat', en: 'YIELD' }, { id: 'districts', page: 4, icon: 'castle', en: 'DISTRICTS' },
  { id: 'plan', page: -1, icon: 'scroll', en: 'PLAN' }, { id: 'buy', page: 1, icon: 'purse', en: 'PURCHASE' },
  { id: 'people', page: 2, icon: 'people', en: 'PEOPLE' }, { id: 'vault', page: 5, icon: 'bank', en: 'VAULT · LEDGER' },
  { id: 'morale', page: 6, icon: 'chainheart', en: 'MORALE' }, { id: 'defense', page: 3, icon: 'tower', en: 'DEFENSE' },
  { id: 'disaster', page: -1, icon: 'plague_doctor_profile', en: 'DISASTER' }];
const YIELD_ICON = { Food: 'wheat', Production: 'hammer_drop', Gold: 'gold', Science: 'scroll_unfurled', Culture: 'laurels', Faith: 'faith', Divinity: 'div' };
const KEYS = ['Web.Memo.Close', 'Web.City.Edicts', ...TABS.map(x => 'Web.City.Tab.' + x.id), ...['En', 'Capital', 'Pop', 'Current', 'NoEntries', 'Morale', 'Disaster', 'Captives', 'Defense', 'NoCaptive',
  'NoDisaster', 'Plague', 'Drought', 'Immune', 'Fertile', 'Quarantined', 'PlanHead', 'NoPlan', 'Proposed', 'Adopt', 'PlanNote', 'Market', 'NoMarket', 'Ledger', 'ThisYear', 'LastYear',
  'Due', 'Paid', 'Withheld', 'Graft', 'Available', 'Release', 'Ransom', 'Recruit', 'Execute', 'Done', 'Gold',
  'HousingLine', 'ToMarket', 'FoodLine', 'Condense', 'Copy', 'CopyLack', 'CopyNone', 'Role.tile', 'Role.specialist', 'Role.out', 'Role.idle', 'Role.minor', 'Locked', 'Granted', 'PeopleHead'].map(k => 'Web.City.' + k)];
const ROLES = ['tile', 'specialist', 'out', 'idle', 'minor'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const num = v => Math.round(v * 10) / 10;
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountCity(root) {
  const page = document.createElement('section');
  page.className = 'city-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, tab = 'yield', unsub = [], result = '', busy = false, seenSerial = 0;

  const entriesOf = p => (data.entries || []).filter(e => e.page === p);
  // 一页的按钮按分组排；只是一行字的（mode info）照行写
  function entryHtml(list) {
    if (!list.length) return `<p class="none">${esc(t('Web.City.NoEntries'))}</p>`;
    const groups = [];
    for (const e of list) { let g = groups.find(x => x.name === e.group); if (!g) groups.push(g = { name: e.group, items: [] }); g.items.push(e); }
    return groups.map(g => `${g.name ? sec('', g.name) : ''}<div class="ents">${g.items.map(e => e.mode === 'info'
      ? `<div class="info">${esc(e.label)}</div>`
      : `<button class="ent ${e.enabled ? '' : 'off'}" data-e="${e.i}" ${e.enabled ? '' : `title="${esc(e.reason)}"`}><b>${esc(e.label)}</b>${e.enabled ? (e.hint ? `<small>${esc(e.hint)}</small>` : '') : `<small class="why">${esc(e.reason)}</small>`}${e.mode === 'map' ? `<span class="tagm">${ico('foot')}</span>` : ''}</button>`).join('')}</div>`).join('');
  }

  function yieldsHtml() {
    return `<div class="yields">${(data.yields || []).map(y => `<div class="yld">${ico(YIELD_ICON[y.id] || 'stars')}<b class="num">${y.value >= 0 ? '+' : ''}${num(y.value)}</b><small>${esc(y.name)}</small></div>`).join('')}</div>
      <div class="row dim"><span>${esc(data.growth)}</span><span>${esc(data.housing)}</span></div>${growthHtml()}
      ${sec('hammer_drop', t('Web.City.Current'), 'IN PRODUCTION')}<div class="row"><b class="cur">${esc(data.current)}</b></div>
      ${data.progress >= 0 ? `<div class="bar seg"><i style="width:${Math.round(data.progress * 100)}%"></i></div>` : ''}`;
  }

  // 住房拆来源、粮拆产与吃（界面统一更新 B3）
  function growthHtml() {
    const g = data.growthInfo;
    if (!g) return '';
    return `<div class="lines gi"><p>${esc(t('Web.City.HousingLine', { Pop: g.pop, Housing: num(g.housing), Base: num(g.base), Buildings: num(g.buildings), Districts: num(g.districts), Improvements: num(g.improvements) }))}</p>
      <p>${esc(t('Web.City.FoodLine', { Produce: num(g.produce), Eat: num(g.eat), Net: (g.produce - g.eat >= 0 ? '+' : '') + num(g.produce - g.eat), Stock: num(g.stock), Need: num(g.need) }))}</p></div>`;
  }

  // 区域页顶上：凝固理性按本国现在的算（B2）；抄录图纸挑一张（C3）
  function districtsTop() {
    const c = data.condense, copy = data.copy || [];
    return `${c ? `<div class="lines"><p>${esc(t('Web.City.Condense', { Turns: c.turns, Faith: num(c.faith), Pieces: c.pieces }))}</p></div>` : ''}
      ${data.own !== false ? `${sec('scroll_unfurled', t('Web.City.Copy'), 'COPY BLUEPRINT')}${copy.length ? `<div class="pl">${copy.map(x => `<button class="mini" data-copy="${esc(x.id)}">${esc(x.grade)} · ${esc(x.name)}${x.lack ? ` <small>${esc(t('Web.City.CopyLack', { Count: x.lack }))}</small>` : ''}</button>`).join('')}</div>` : `<p class="none">${esc(t('Web.City.CopyNone'))}</p>`}` : ''}`;
  }

  // 市民一人一行，按耕地 / 专家 / 外派 / 闲着 / 未成年分组（B4）
  function peopleHtml() {
    const ps = data.people || [];
    if (!ps.length) return '';
    return sec('people', t('Web.City.PeopleHead'), 'CITIZENS') + ROLES.map(r => { const g = ps.filter(p => p.role === r); return g.length ? `<details class="pg" ${r === 'minor' ? '' : 'open'}><summary>${esc(t('Web.City.Role.' + r))} <span class="num">${g.length}</span></summary>${g.map(p => `<div class="pr" data-person="${p.h}"><b>${esc(p.name)}</b><span class="dim">${esc(p.rank)}</span><span>${esc(p.where)}</span>${p.locked ? `<span class="pill">${esc(t('Web.City.Locked'))}</span>` : ''}${p.granted ? `<span class="pill t">${esc(t('Web.City.Granted'))}</span>` : ''}</div>`).join('')}</details>` : ''; }).join('');
  }

  function planHtml() {
    const plan = data.plan || [], prop = data.proposed || [];
    return `${sec('scroll', t('Web.City.PlanHead'), 'PLAN')}${plan.length ? `<div class="lst">${plan.map((p, k) => `<div><span class="k num">${k + 1}</span><b>${esc(p.name)}</b>${p.done ? `<span class="pill t">${esc(t('Web.City.Done'))}</span>` : ''}</div>`).join('')}</div>` : `<p class="none">${esc(t('Web.City.NoPlan'))}</p>`}
      ${prop.length ? `${sec('quill', t('Web.City.Proposed'), 'PROPOSED')}<div class="lst">${prop.map((p, k) => `<div><span class="k num">${k + 1}</span><span>${esc(p)}</span></div>`).join('')}</div><button class="btn go" data-adopt>${ico('waxseal')}${esc(t('Web.City.Adopt'))}</button>` : ''}
      <p class="note">${esc(t('Web.City.PlanNote'))}</p>`;
  }

  function vaultExtra() {
    const L = data.ledger, m = data.market || [];
    const g = (o, k) => o ? num(o[k]?.Gold ?? 0) : 0;
    const ledger = L ? `${sec('scroll_unfurled', t('Web.City.Ledger'), 'LEDGER · GOLD')}<table class="tbl"><tr><th></th><th>${esc(t('Web.City.ThisYear'))}</th><th>${esc(t('Web.City.LastYear'))}</th></tr>
      ${[['Due', 'due', 'lastDue'], ['Paid', 'paid', 'lastPaid'], ['Withheld', 'withheld', 'lastWithheld'], ['Graft', 'graft', 'lastGraft']].map(([k, a, b]) => `<tr><td>${esc(t('Web.City.' + k))}</td><td class="num">${g(L, a)}</td><td class="num">${g(L, b)}</td></tr>`).join('')}</table>` : '';
    const market = `${sec('coins_pile', t('Web.City.Market'), 'MARKET')}<button class="mini" data-market>${esc(t('Web.City.ToMarket'))}</button>${m.length ? `<div class="lst">${m.map(x => `<div><b>${esc(x.name)}</b><span class="num">${esc(t('Web.City.Gold', { Gold: Math.round(x.price) }))}</span></div>`).join('')}</div>` : `<p class="none">${esc(t('Web.City.NoMarket'))}</p>`}`;
    return ledger + market;
  }

  function captivesHtml() {
    const c = data.captives || [];
    return `${sec('handcuffs', t('Web.City.Captives'), 'CAPTIVES')}${c.length ? `<div class="lst">${c.map(x => `<div><span><b>${esc(x.name)}</b><small>${esc(t('Web.City.Ransom'))} ${Math.round(x.ransom)}</small></span>
      <span class="acts"><button class="btn" data-cap="ReleaseCaptive|${x.h}">${ico('dove')}${esc(t('Web.City.Release'))}</button><button class="btn" data-cap="RansomCaptive|${x.h}">${ico('gold')}${esc(t('Web.City.Ransom'))}</button>
      <button class="btn" data-cap="RecruitCaptive|${x.h}">${ico('hands')}${esc(t('Web.City.Recruit'))}</button><button class="btn red" data-cap="ExecuteCaptive|${x.h}">${ico('skull_crossed_bones')}${esc(t('Web.City.Execute'))}</button></span></div>`).join('')}</div>` : `<p class="none">${esc(t('Web.City.NoCaptive'))}</p>`}`;
  }

  function disasterLines() {
    const d = data.disaster;
    const out = [];
    if (d?.plague) out.push(['r', t('Web.City.Plague', { Level: d.plague, Turns: d.plagueLeft })]);
    if (d?.droughtLeft) out.push(['r', t('Web.City.Drought', { Turns: d.droughtLeft })]);
    if (d?.quarantined) out.push(['r', t('Web.City.Quarantined')]);
    if (d?.immuneLeft) out.push(['t', t('Web.City.Immune', { Turns: d.immuneLeft })]);
    if (d?.fertileLeft) out.push(['t', t('Web.City.Fertile', { Count: d.fertileTiles, Turns: d.fertileLeft })]);
    return out;
  }

  function mainHtml() {
    const tb = TABS.find(x => x.id === tab) || TABS[0];
    switch (tb.id) {
      case 'yield': return yieldsHtml() + sec('castle', t('Web.City.Available'), 'AVAILABLE') + entryHtml(entriesOf(0));
      case 'plan': return planHtml();
      case 'vault': return entryHtml(entriesOf(5)) + vaultExtra();
      case 'morale': return `<div class="lines">${(data.morale || []).map(l => `<p>${esc(l)}</p>`).join('')}</div>` + entryHtml(entriesOf(6));
      case 'defense': return `<div class="lines">${(data.defense || []).map(l => `<p>${esc(l)}</p>`).join('')}</div>` + entryHtml(entriesOf(3)) + captivesHtml();
      case 'disaster': { const d = disasterLines(); return sec('plague_doctor_profile', t('Web.City.Disaster'), 'DISASTER') + (d.length ? d.map(([k, s]) => `<div class="warn ${k}">${esc(s)}</div>`).join('') : `<p class="none">${esc(t('Web.City.NoDisaster'))}</p>`); }
      case 'buy': return `<p class="dim">${esc(data.treasury)}</p>` + entryHtml(entriesOf(1));
      case 'districts': return districtsTop() + entryHtml(entriesOf(4));
      case 'people': return peopleHtml() + entryHtml(entriesOf(2));
      default: return entryHtml(entriesOf(tb.page));
    }
  }

  function render() {
    if (!data.valid) return;
    const dis = disasterLines();
    const mor = (data.morale || [])[0] || '';
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('castle')}</span><span><h1>${esc(data.name)}</h1><span class="en">${esc(t('Web.City.En'))}${data.capital ? ' · ' + esc(t('Web.City.Capital')) : ''}</span></span>
        <span class="ghost">CITADEL</span><span class="grow"></span>
        <span class="chip">${ico('people')}${esc(t('Web.City.Pop', { Pop: data.pop }))}</span>${data.treasury ? `<span class="chip">${ico('gold')}${esc(data.treasury)}</span>` : ''}
        ${data.own !== false ? `<button class="chip edc" data-edicts>${ico('quill')}${esc(t('Web.City.Edicts'))}</button>` : ''}</header>
      <nav class="crail glass cut-br">${TABS.map(x => `<button class="${x.id === tab ? 'cur' : ''}" data-tab="${x.id}">${ico(x.icon)}<span><b>${esc(t('Web.City.Tab.' + x.id))}</b><small>${x.en}</small></span></button>`).join('')}</nav>
      <div class="cmain glass cut-br">${mainHtml()}${(data.notes || []).length && tab === 'yield' ? `<div class="notes">${data.notes.map(n => `<p>${esc(n)}</p>`).join('')}</div>` : ''}<small class="res">${esc(result)}</small></div>
      <aside class="cside">
        <div class="glass panel cut-br">${sec('chainheart', t('Web.City.Morale'), 'MORALE')}<p class="mline">${esc(mor)}</p></div>
        <div class="glass panel cut-br">${sec('plague_doctor_profile', t('Web.City.Disaster'), 'DISASTER')}${dis.length ? dis.map(([k, s]) => `<div class="warn ${k}">${esc(s)}</div>`).join('') : `<p class="none">${esc(t('Web.City.NoDisaster'))}</p>`}</div>
        <div class="glass panel cut-br">${sec('handcuffs', t('Web.City.Captives'), 'CAPTIVES')}<p class="mline">${(data.captives || []).map(c => esc(c.name)).join(' · ') || esc(t('Web.City.NoCaptive'))}</p></div>
        <div class="glass panel cut-br">${sec('tower', t('Web.City.Defense'), 'DEFENSE')}${(data.defense || []).slice(0, 2).map(l => `<p class="mline">${esc(l)}</p>`).join('')}</div>
      </aside>`;
    wire();
    reportRects();
  }

  function wire() {
    page.querySelector('.back').onclick = () => show(false);
    const ed = page.querySelector('[data-edicts]'); if (ed) ed.onclick = () => window.__xw.open('edicts', { tab: 'City', h: data.h, name: data.name });   // 对这座城下令…（闭城、开城、收留、营建、拨款、采纳规划、减免）
    page.querySelectorAll('[data-tab]').forEach(b => b.onclick = () => { tab = b.dataset.tab; result = ''; render(); });
    page.querySelectorAll('[data-e]').forEach(b => b.onclick = () => {
      const e = (data.entries || []).find(x => x.i === +b.dataset.e);
      if (!e) return;
      if (e.enabled && (e.mode === 'map' || e.mode === 'popup')) hide();   // 回地图选格、或弹别的窗：页先收起，城仍选着
      action('city.entry', String(e.i));
    });
    page.querySelectorAll('[data-cap]').forEach(b => b.onclick = () => { const [id, h] = b.dataset.cap.split('|'); run({ Verb: 'IssueEdict', Id: id, Target: h }); });
    const ad = page.querySelector('[data-adopt]'); if (ad) ad.onclick = () => run({ Verb: 'IssueEdict', Id: 'AdoptPlan', TargetCity: data.h });
    const mk = page.querySelector('[data-market]'); if (mk) mk.onclick = () => window.__xw.open('market', 'buy');
    page.querySelectorAll('[data-copy]').forEach(b => b.onclick = () => run({ Verb: 'StartProject', City: data.h, Id: 'CopyBlueprint', Ids: [b.dataset.copy] }));   // 抄录图纸：Ids[0] 是哪张
    page.querySelectorAll('[data-person]').forEach(b => b.onclick = () => action('person.pick', b.dataset.person));   // 选中他：出人物卡
  }

  async function run(c) {
    if (busy) return;
    busy = true;
    const r = await command(c);
    busy = false;
    result = r.text || r.code || '';
    render();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  // 只收起页（回地图上操作），不取消选城
  function hide() {
    if (page.hidden) return;
    unsub.splice(0).forEach(f => f());
    removeEventListener('keydown', onKey, true);
    page.hidden = true;
    delete document.body.dataset.page;
    action('page', '');
    reportRects();
  }

  async function show(on) {
    if (!on) { const was = !page.hidden; hide(); if (was) action('city.close'); return; }
    if (!page.hidden) return;
    await needText(KEYS);
    unsub.push(subscribe('city', d => {
      data = d || { valid: false };
      if (!data.valid) { hide(); return; }
      if (data.openSerial && data.openSerial !== seenSerial) { seenSerial = data.openSerial; const tb = TABS.find(x => x.page === data.openTab); if (tb) tab = tb.id; }   // 事件跳过来要开哪一页
      render();
    }));
    addEventListener('keydown', onKey, true);
    page.hidden = false;
    document.body.dataset.page = 'city';
    action('page', 'city');
    result = '';
    render();
  }

  onOpen('city', show);
  return { show };
}

const CSS = `
.city-page .gi p { color: var(--bone-dim); }
.city-page .pl { display: flex; flex-wrap: wrap; gap: 4px; margin: 4px 0 10px; }
.city-page .mini { height: 26px; padding: 0 10px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); }
.city-page .mini:hover { border-color: var(--gold); color: var(--gold); }
.city-page .mini small { color: var(--bone-dim); }
.city-page .pg { margin: 4px 0; }
.city-page .pg summary { cursor: pointer; font-size: 13px; color: var(--gold); padding: 3px 0; }
.city-page .pr { display: grid; grid-template-columns: 9em 6em 1fr auto auto; gap: 8px; align-items: center; padding: 3px 8px; font-size: 13px; cursor: pointer; border-bottom: 1px solid rgba(239,228,204,.06); }
.city-page .pr:hover { background: rgba(233,185,73,.08); }
.city-page { position: absolute; inset: 0; display: grid; grid-template-columns: 196px minmax(0,1fr) 320px; gap: 16px; padding: 92px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.45); animation: ctIn .3s ease; }
@keyframes ctIn { from { opacity: 0; transform: scale(.985); } to { opacity: 1; transform: none; } }
.city-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.city-page .phead .grow { flex: 1; }
.city-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.city-page .phead .chip { position: relative; display: inline-flex; align-items: center; gap: 6px; font-size: 13px; }
.city-page .phead .chip .ico { color: var(--gold); }
.city-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.city-page .crail { display: flex; flex-direction: column; padding: 10px 0; overflow: auto; }
.city-page .crail button { position: relative; display: flex; align-items: center; gap: 12px; min-height: 46px; padding: 0 16px; border: 0; background: transparent; text-align: left; cursor: pointer; color: var(--bone); }
.city-page .crail button > .ico { font-size: 19px; color: var(--bone-dim); }
.city-page .crail b { font-family: var(--f-display); font-size: 15px; letter-spacing: 2px; }
.city-page .crail small { display: block; font-family: var(--f-tech); font-size: 8px; letter-spacing: 2px; color: var(--bone-dim); }
.city-page .crail button:hover { background: rgba(239,228,204,.06); }
.city-page .crail button.cur { background: rgba(239,228,204,.12); }
.city-page .crail button.cur > .ico, .city-page .crail button.cur b { color: var(--gold); }
.city-page .crail button.cur::before { content: ""; position: absolute; left: 0; top: 8px; bottom: 8px; width: 3px; background: var(--crimson); }
.city-page .cmain { min-width: 0; padding: 16px 20px; overflow: auto; display: flex; flex-direction: column; gap: 8px; }
.city-page .cside { display: flex; flex-direction: column; gap: 12px; min-width: 0; overflow: auto; }
.city-page .panel { padding: 12px 16px; }
.city-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 6px 0 2px; }
.city-page .sec > .ico { color: var(--gold); align-self: center; }
.city-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.city-page .yields { display: grid; grid-template-columns: repeat(7, 1fr); gap: 8px; }
.city-page .yld { display: flex; flex-direction: column; align-items: center; gap: 2px; padding: 10px 0; border: 1px solid var(--bone-faint); }
.city-page .yld > .ico { font-size: 22px; color: var(--gold); }
.city-page .yld b { font-size: 20px; }
.city-page .yld small { font-size: 11px; color: var(--bone-dim); }
.city-page .row { display: flex; justify-content: space-between; gap: 12px; font-size: 13px; }
.city-page .dim { color: var(--bone-dim); }
.city-page .cur { font-family: var(--f-display); font-size: 17px; }
.city-page .bar { position: relative; height: 6px; background: rgba(239,228,204,.12); overflow: hidden; }
.city-page .bar i { display: block; height: 100%; background: linear-gradient(90deg, var(--gold), #f3d27c); }
.city-page .bar.seg::after { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(90deg, transparent 0 9px, rgba(11,7,9,.9) 9px 11px); }
.city-page .ents { display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 8px; }
.city-page .ent { position: relative; display: flex; flex-direction: column; gap: 3px; padding: 10px 12px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.35); text-align: left; cursor: pointer; color: var(--bone); }
.city-page .ent:hover { border-color: rgba(233,185,73,.6); }
.city-page .ent b { font-family: var(--f-display); font-size: 14px; font-weight: 600; }
.city-page .ent small { font-size: 12px; line-height: 1.45; color: var(--bone-dim); }
.city-page .ent .why { color: var(--rose); }
.city-page .ent.off { opacity: .6; cursor: not-allowed; }
.city-page .ent .tagm { position: absolute; right: 8px; top: 8px; font-size: 13px; color: var(--gold); }
.city-page .info { grid-column: 1 / -1; font-size: 13px; color: var(--bone-dim); padding: 2px 0; }
.city-page .lines p, .city-page .notes p { margin: 3px 0; font-size: 13px; line-height: 1.5; }
.city-page .notes p { color: var(--bone-dim); }
.city-page .lst > div { display: flex; align-items: center; gap: 10px; padding: 8px 0; border-top: 1px solid var(--bone-faint); font-size: 13px; }
.city-page .lst > div > span:first-child:not(.k) { flex: 1; min-width: 0; }
.city-page .lst b { font-family: var(--f-display); font-size: 15px; flex: 1; }
.city-page .lst small { display: block; font-size: 12px; color: var(--bone-dim); }
.city-page .lst .k { width: 22px; color: var(--gold); }
.city-page .acts { display: flex; gap: 6px; flex-wrap: wrap; }
.city-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 28px; padding: 0 10px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); white-space: nowrap; align-self: flex-start; }
.city-page .btn .ico { color: var(--gold); font-size: 14px; }
.city-page .btn.go { border-color: var(--gold); color: var(--gold); }
.city-page .btn.red { border-color: var(--rose); color: #ffb3bc; } .city-page .btn.red .ico { color: var(--rose); }
.city-page .pill { padding: 1px 8px; border: 1px solid var(--bone-faint); font-size: 12px; color: var(--bone-dim); }
.city-page .pill.t { border-color: rgba(79,216,189,.6); color: var(--teal); }
.city-page .tbl { border-collapse: collapse; font-size: 13px; width: 100%; max-width: 420px; }
.city-page .tbl th { font-weight: 400; color: var(--bone-dim); text-align: right; padding: 4px 8px; }
.city-page .tbl td { padding: 4px 8px; border-top: 1px solid var(--bone-faint); text-align: right; }
.city-page .tbl td:first-child { text-align: left; }
.city-page .warn { margin: 6px 0; padding: 8px 12px; font-size: 13px; border-left: 3px solid var(--bone-dim); background: rgba(239,228,204,.05); }
.city-page .warn.r { border-color: var(--rose); background: rgba(215,38,58,.08); }
.city-page .warn.t { border-color: var(--teal); background: rgba(79,216,189,.06); }
.city-page .mline { margin: 4px 0; font-size: 13px; line-height: 1.5; }
.city-page .none { color: var(--bone-dim); font-size: 13px; margin: 4px 0; }
.city-page .note { color: var(--bone-dim); font-size: 12px; }
.city-page .res { min-height: 16px; font-size: 12px; color: var(--bone-dim); margin-top: auto; }
`;
