// 敕令全屏页（第一版落地 L9a-4）：照批一样张（RawAssets/UIProto/batch1.html 的 #edict）——左边八类、中间敕令牌（小阿卡纳：花色 = 花哪类精力、
// 点数；要不要过审；锁着的写原因）与办着的差事（拨动命运）、右边拟令（对象、过审投票卡、许诺 / 施压 / 强行颁布、颁布）。
// 数据：话题 edicts（敕令表、候选、谋划、差事）与 edictDraft（拟着的那道能不能下、过审怎么投；网页用 action('param', 'edictDraft|…') 报拟令）。
// 下令走指令：没包旧指令的是 IssueEdict（Id = 敕令 Id），包了的照原指令；拨动命运是 YogFate（Slot = 差事 Id）。
// 规则侧还没给每一票的理由（需求总表 G2）：先只写赞成 / 反对与意愿。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';

const CLASSES = ['Policy', 'Appoint', 'Dispatch', 'Rescript', 'Reward', 'Rite', 'Foreign'];   // 差遣与密谕 L9c 合成「派遣」
const GROUPS = ['Post', 'Build', 'Explore', 'People', 'Faith', 'Military', 'Plot'];   // 派遣树七小类（L9c 第 11 行界面）
// 敕令页只放王拍板、不属于别的页的（L9c 第 11 行界面，2026-11-01 用户定）：国内 = 大赦、改元、拨内帑、减免上交；对人 = 赏罚。
// 国策任免在体制页、对外在外交页、神谕相关在神谕页、对城的在城市页、派遣在派遣页（规则层照样是敕令）
const TABS = ['Home', 'Person', 'Dispatch'];   // 派遣只剩一整队的几样，合进敕令页（2026-11-01 用户定）
const HOME_IDS = new Set(['Amnesty', 'ChangeEra', 'PrivyGrant']);
// 对一座城下的（城市页「对这座城下令…」进来）；对外的从外交页「对这一国下令…」进来：两个页签只在从那边进来时出现，拟令照旧在这里（2026-11-01 用户定一件事只留一处入口）
const CITY_IDS = new Set(['Quarantine', 'Reopen', 'Shelter', 'Construct', 'Subsidize', 'AdoptPlan', 'Remission']);
const tabOf = e => e.cls === 'Reward' ? 'Person' : HOME_IDS.has(e.id) ? 'Home' : CITY_IDS.has(e.id) ? 'City' : e.cls === 'Foreign' ? 'Foreign'
  : e.cls === 'Dispatch' && !e.solo && e.id !== 'Recall' ? 'Dispatch' : '';   // 一个人的事在神授的人的人物卡上；国策任免在体制页，神谕相关在神谕页
const TAB_ICON = { Home: 'columns', Person: 'person', Dispatch: 'foot', Foreign: 'hands', City: 'castle' };
const CLASS_ICON = { Policy: 'columns', Appoint: 'idcard', Dispatch: 'foot', Rescript: 'waxseal', Reward: 'scales', Rite: 'sunpriest', Foreign: 'hands' };
const SUIT_SVG = {
  Pentacles: '<svg viewBox="0 0 32 32"><circle cx="16" cy="16" r="13" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="M16 5 L19.2 25 L4.6 12.6 H27.4 L12.8 25 Z" fill="none" stroke="currentColor" stroke-width="1.3"/></svg>',
  Swords: '<svg viewBox="0 0 32 32"><path d="M16 2 L18 6 V22 H14 V6 Z" fill="none" stroke="currentColor" stroke-width="1.5"/><path d="M9 22 H23 M16 22 V30" stroke="currentColor" stroke-width="1.8"/></svg>',
  Wands: '<svg viewBox="0 0 32 32"><path d="M10 29 L22 3" stroke="currentColor" stroke-width="2.2"/><path d="M19 9 l4 1 M15 17 l-4 -1 M21 5 l3 -2" stroke="currentColor" stroke-width="1.5"/></svg>',
  Cups: '<svg viewBox="0 0 32 32"><path d="M8 5 H24 C24 14 20 18 16 18 C12 18 8 14 8 5 Z" fill="none" stroke="currentColor" stroke-width="1.6"/><path d="M16 18 V26 M10 28 H22" stroke="currentColor" stroke-width="1.8"/></svg>'
};
const KEYS = ['Web.Nav.Edicts', 'Web.Edict.En', 'Web.Edict.Errands', 'Web.Edict.Draft', 'Web.Edict.Target', 'Web.Edict.Issue', 'Web.Edict.IssueEn',
  'Web.Edict.Force', 'Web.Edict.ForceEn', 'Web.Edict.ForceCost', 'Web.Edict.Pressure', 'Web.Edict.Promise', 'Web.Edict.Review', 'Web.Edict.Yes', 'Web.Edict.No',
  'Web.Edict.Locked', 'Web.Edict.Cooldown', 'Web.Edict.Schemes', 'Web.Edict.Fate', 'Web.Edict.Nudged', 'Web.Edict.NoErrand', 'Web.Edict.Pick', 'Web.Edict.Will',
  ...GROUPS.map(g => 'Web.Edict.Group.' + g), ...[...TABS, 'Foreign', 'City'].map(x => 'Web.Edict.Tab.' + x), 'Web.Edict.PickWho', 'Web.Edict.Suggested', 'Web.Edict.LockedMore', 'Web.Edict.SchemeNew', 'Web.Edict.SchemeLeft', 'Web.Edict.FondGrace', 'Web.Edict.Secret', 'Web.Edict.Method', 'Web.Edict.MethodAuto', 'Web.Edict.Ongoing', 'Web.Edict.Progress', 'Web.Edict.MethodNow', 'Web.Edict.PickTile', 'Web.Edict.Recall',
  'Web.Edict.Deadline', 'Web.Edict.Exposed', 'Web.Edict.NoTarget', 'Web.Edict.Gold', 'Web.Edict.Leader', 'Web.Edict.Where', 'Web.Edict.Members', 'Web.Explore.Open', ...['SchemeEn', 'SchemeHint', 'SchemeActive', 'SchemeOpen', 'SchemeClose', 'SchemeNone', 'SchemeYears', 'SchemeEdicts', 'SchemeAttach', 'SchemeNoAttach'].map(k => 'Web.Edict.' + k), 'Web.Memo.Close',
  ...CLASSES.map(c => 'Web.Edict.Class.' + c), ...['Instant', 'Errand', 'Play'].map(s => 'Web.Edict.Settle.' + s),
  ...['Wands', 'Cups', 'Swords', 'Pentacles'].map(s => 'Web.Tarot.' + s),
  ...['Ace', 'Two', 'Three', 'Four', 'Five', 'Six', 'Seven', 'Eight', 'Nine', 'Ten', 'Page', 'Knight', 'Queen', 'King'].map(r => 'Web.Tarot.Rank.' + r)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountEdicts(root) {
  const page = document.createElement('section');
  page.className = 'edict-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { list: [], energy: [], people: [], cities: [], civs: [], schemes: { list: [] }, errands: [] };
  let draftInfo = {}, cls = 'Foreign', sel = null, unsub = [], result = '', busy = false, tab = 'Person', who = '', showLocked = false, from = null;   // from：从外交页 / 城市页进来时的对象 { tab, kind, h, name }   // tab：国内 / 对人；who：对人挑的那个人
  const draft = { target: '', review: 0, promises: new Set(), leader: '', members: new Set(), scheme: -1, fixed: null, where: '', method: '' };   // method：挑的做法（L9c 第 11 行界面）   // fixed：地图右键「派人去」带来的格与 Id（L9a-14 补）
  let view = 'draft';                                   // 右栏：拟令 / 谋划（L9a-5 补谋划开关）
  const plan = { goal: '', target: '' };              // 拟着的新谋划

  const edict = id => data.list.find(e => e.id === id);
  const lockWhy = e => !e.unlocked ? t('Web.Edict.Locked') : e.cooldown > 0 ? t('Web.Edict.Cooldown', { Turns: e.cooldown }) : '';
  const arc = e => `<span class="arc">${SUIT_SVG[e.suit] || ''}<span>${esc(e.energy || t('Web.Tarot.' + e.suit))}</span><em>${e.cost ? esc(String(e.cost)) : ''}</em></span>`;   // 牌面写花哪类精力几点，不写塔罗点数（2026-11-01 用户定）

  function targetOptions(e) {
    const opt = (kind, list) => list.map(x => ({ kind, h: x.h, name: x.name }));
    switch (e.target) {
      case 'Person': return opt('Target', data.people);
      case 'City': return opt('TargetCity', data.cities);
      case 'Civ': return opt('TargetCiv', data.civs);
      case 'PersonOrCiv': return [...opt('TargetCiv', data.civs), ...opt('Target', data.people)];
      default: return [];
    }
  }

  const sendsOut = e => e.settle === 'Errand' || draft.fixed || (e.cls === 'Dispatch' && e.target === 'None');   // 要挑承办人的：差事、地图带来的、派人出去的派遣
  const needsTile = e => e.cls === 'Dispatch' && e.settle === 'Instant' && e.target === 'None' && !draft.fixed;   // 派出城的派遣要目标格：从地图右键「派人去」来

  function buildCommand(e) {
    const c = e.verb === 'IssueEdict' ? { Verb: 'IssueEdict', Id: e.id } : { Verb: e.verb };
    if (draft.target) { const [kind, h] = draft.target.split('|'); c[kind] = h; }
    if (draft.review) c.Review = draft.review;
    if (draft.promises.size) c.Promises = [...draft.promises];
    if (draft.scheme >= 0) c.Scheme = draft.scheme;   // 挂在哪个谋划下
    if (draft.fixed) Object.assign(c, draft.fixed);   // 差遣敕令的目标格、神迹 Id、目标城（地图右键「派人去」）
    if (sendsOut(e) && draft.leader) { c.Actor = draft.leader; if (draft.members.size) c.People = [...draft.members]; }   // 派人去办：承办人与队员
    if (draft.method) c.Method = draft.method;   // 挑的做法（规划网第一段）
    return c;
  }

  // 拟令一变就报给游戏（话题 edictDraft 按它算能不能下、过审怎么投）
  function sendDraft() {
    const e = sel && edict(sel);
    action('param', 'edictDraft|' + (e ? JSON.stringify(buildCommand(e)) : ''));
  }

  // 派人去办的敕令：挑承办人（一个）与队员（几个）；在办别的差事的、主角不能挑
  // 在办的差事（派遣页签下面）：进度、做法、召回、拨动命运、看探索
  function errandsHtml() {
    return (data.errands || []).map(r => {
      const p = r.progress <= 1 ? Math.round(r.progress * 100) : Math.round(r.progress);
      const when = r.ongoing ? t('Web.Edict.Ongoing') : t('Web.Edict.Deadline', { Turn: r.deadline });
      return `<div class="erow">${ico('hourglass')}<div><b>${esc(r.kind)}</b><small>${esc(r.leader)}${r.members ? ` +${r.members}` : ''}${r.target ? ' · ' + esc(r.target) : ''}${r.method ? ' · ' + esc(t('Web.Edict.MethodNow', { Method: r.method })) : ''}</small></div>
        <div><div class="row"><span class="num">${r.ongoing ? '' : p + '%'}</span><span>${esc(when)}${r.secret ? ' · ' + esc(t('Web.Edict.Exposed', { Count: r.exposures })) : ''}</span></div>${r.ongoing ? '' : `<div class="segbar"><i style="width:${Math.min(100, p)}%"></i></div>`}</div>
        ${r.kindId === 'Explore' ? `<button class="fate" data-explore>${ico('ancient_ruins')}<span>${esc(t('Web.Explore.Open'))}</span></button>` : ''}
        ${r.leaderH ? `<button class="fate" data-recall="${r.leaderH}">${ico('hand')}<span>${esc(t('Web.Edict.Recall'))}</span></button>` : ''}
        <button class="fate" data-fate="${r.id}" ${r.canNudge && !r.nudged ? '' : 'disabled'}>${ico('hourglass')}<span>${esc(t(r.nudged ? 'Web.Edict.Nudged' : 'Web.Edict.Fate'))}</span></button></div>`;
    }).join('') || `<p class="none">${esc(t('Web.Edict.NoErrand'))}</p>`;
  }

  function teamHtml() {
    const list = (data.people || []).filter(x => !x.hero).sort((a, b) => a.busy - b.busy);
    const sug = (sel && edict(sel)?.suggest) || null;
    const chip = (x, role) => `<button data-${role}="${x.h}" aria-pressed="${role === 'leader' ? draft.leader === x.h : draft.members.has(x.h)}" ${x.busy || (role === 'member' && draft.leader === x.h) ? 'disabled' : ''}>${esc(x.name)}${role === 'leader' && sug && sug.h === x.h ? ` · ${esc(t('Web.Edict.Suggested'))}` : ''}</button>`;
    return `<div class="sec"><b>${esc(t('Web.Edict.Leader'))}</b><span class="dots"></span></div>${sug && draft.leader === sug.h ? `<p class="none">${esc(sug.why)}</p>` : ''}<div class="tg">${list.map(x => chip(x, 'leader')).join('')}</div>
      <div class="sec"><b>${esc(t('Web.Edict.Members'))}</b><span class="dots"></span></div><div class="tg">${list.map(x => chip(x, 'member')).join('')}</div>`;
  }

  // 谋划：在谋的（放弃）与开新的（挑目标种类、对象）。谋划不花精力，敕令挂在它下面只做归类与记账
  function schemeHtml() {
    const sch = data.schemes || { list: [], goals: [] };
    const rows = (sch.list || []).map(s => `<div class="srow">${ico('flag')}<div><b>${esc(s.goal)} · ${esc(s.target)}</b><small>${esc(t('Web.Edict.Deadline', { Turn: s.deadline }))} · ${esc(t('Web.Edict.SchemeEdicts', { Count: s.edicts }))}</small></div>
      <button data-close-scheme="${s.id}">${ico('hand')}${esc(t('Web.Edict.SchemeClose'))}</button></div>`).join('') || `<p class="none">${esc(t('Web.Edict.SchemeNone'))}</p>`;
    const goal = (sch.goals || []).find(g => g.id === plan.goal);
    const targets = goal ? (goal.target === 'Person' ? (data.people || []).map(x => ['Target', x]) : (data.civs || []).map(x => ['TargetCiv', x])) : [];
    const full = (sch.active || 0) >= (sch.limit || 0);
    return `<span class="big">${ico('flag')}</span><span class="ghost">SCHEMES</span><div class="ruler"></div>
      <div class="dh"><div><span class="en">${esc(t('Web.Edict.SchemeEn'))}</span><h2>${esc(t('Web.Edict.Schemes', { Active: sch.active || 0, Limit: sch.limit || 0 }))}</h2></div></div>
      <p class="ddesc">${esc(t('Web.Edict.SchemeHint'))}</p>
      <div class="sec"><b>${esc(t('Web.Edict.SchemeActive'))}</b><span class="dots"></span></div>${rows}
      <div class="sec"><b>${esc(t('Web.Edict.SchemeOpen'))}</b><span class="dots"></span></div>
      <div class="tg">${(sch.goals || []).map(g => `<button aria-pressed="${plan.goal === g.id}" data-goal="${g.id}">${esc(g.name)} · ${esc(t('Web.Edict.SchemeYears', { Years: g.years }))}</button>`).join('')}</div>
      ${goal ? `<div class="sec"><b>${esc(t('Web.Edict.Target'))}</b><span class="dots"></span></div><div class="tg">${targets.map(([k, x]) => `<button aria-pressed="${plan.target === k + '|' + x.h}" data-plan-t="${k}|${x.h}">${esc(x.name)}</button>`).join('') || `<span class="none">${esc(t('Web.Edict.NoTarget'))}</span>`}</div>` : ''}
      <div class="issue"><button class="jb red" id="doScheme" ${plan.goal && plan.target && !full ? '' : 'disabled'}><span class="jd">${ico('flag')}</span><span class="jt"><b>${esc(t('Web.Edict.SchemeOpen'))}</b><small>SCHEME</small></span></button>
        <button class="jb blk" id="toDraft"><span class="jd">${ico('quill')}</span><span class="jt"><b>${esc(t('Web.Edict.Draft'))}</b><small>DRAFT</small></span></button>
        <small class="res">${esc(result)}</small></div>`;
  }

  function render() {
    const e = sel && edict(sel);
    const sch = data.schemes || { list: [] };
    const counts = Object.fromEntries([...TABS, 'Foreign', 'City'].map(x => [x, data.list.filter(y => tabOf(y) === x).length]));
    const cards = data.list.filter(y => tabOf(y) === tab);
    const shown = from ? [...TABS, from.tab] : TABS;
    const classes = shown.map(x => `<button class="crow ${x === tab ? 'cur' : ''}" data-tab="${x}">${ico(TAB_ICON[x])}<span class="cn"><b>${esc(t('Web.Edict.Tab.' + x))}</b><span class="en">${x === from?.tab ? esc(from.name) : { Home: 'REALM', Person: 'PEOPLE', Dispatch: 'DISPATCH' }[x]}</span></span><small class="num">${counts[x] || 0}</small></button>`).join('');
    const cardOne = x => {
      const why = lockWhy(x);
      return `<button class="ecard glass ${x.id === sel ? 'sel' : ''} ${why ? 'lock' : ''}" data-id="${esc(x.id)}"><span class="hatch"></span>${arc(x)}
        <span class="tx"><span class="en">${esc(x.id.replace(/([a-z])([A-Z])/g, '$1 $2'))}</span><b>${esc(x.name)}</b>${x.desc ? `<span class="desc">${esc(x.desc)}</span>` : ''}
        <span class="meta">${x.gold ? `<span class="pill">${esc(t('Web.Edict.Gold', { Gold: x.gold }))}</span>` : ''}${x.review ? `<span class="pill rv">${esc(t('Web.Edict.Review'))}</span>` : ''}${why ? `<span class="why">${esc(why)}</span>` : ''}</span></span></button>`;
    };
    const open = cards.filter(y => y.unlocked), locked = cards.filter(y => !y.unlocked);   // 没解锁的收起（2026-11-01 用户定）
    const byGroup = list => GROUPS.map(g => { const l = list.filter(y => y.group === g); return l.length ? `<div class="egrp"><b>${esc(t('Web.Edict.Group.' + g))}</b><span class="dots"></span></div>${l.map(cardOne).join('')}` : ''; }).join('') + list.filter(y => !GROUPS.includes(y.group)).map(cardOne).join('');
    const cardHtml = (tab === 'Dispatch' ? byGroup(open) : open.map(cardOne).join('')) + (locked.length ? `<button class="egrp more" data-more>${esc(t('Web.Edict.LockedMore', { Count: locked.length }))}${showLocked ? ' ▴' : ' ▾'}</button>${showLocked ? locked.map(cardOne).join('') : ''}` : '');
    // 对人：先挑人（职位 · 序列 · 王对他好感 / 他对王的恩），挑了再下令
    const whoHtml = tab === 'Person' ? `<div class="whos">${(data.people || []).filter(x => !x.hero).map(x => `<button class="who ${who === x.h ? 'on' : ''}" data-who="${x.h}"><b>${esc(x.name)}</b>
        <small>${esc([x.office, x.rank].filter(Boolean).join(' · '))}</small><small class="num">${esc(t('Web.Edict.FondGrace', { Fond: Math.round(x.fond ?? 0), Grace: Math.round(x.grace ?? 0) }))}</small></button>`).join('')}</div>
        ${who ? '' : `<p class="none">${esc(t('Web.Edict.PickWho'))}</p>`}` : '';
    // 谋划条（甲）：在谋的一行一张，点「开新谋划」右栏换成谋划
    const schemeBar = `<div class="sbar">${ico('flag')}<b>${esc(t('Web.Edict.Schemes', { Active: sch.active || 0, Limit: sch.limit || 0 }))}</b>
        ${(sch.list || []).map(x => `<span class="schip2">${esc(x.goal)} · ${esc(x.target)}<small>${esc(t('Web.Edict.SchemeLeft', { Years: x.years ?? '?', Count: x.edicts }))}</small></span>`).join('')}
        <button class="snew ${view === 'schemes' ? 'on' : ''}" id="toSchemes">${esc(t('Web.Edict.SchemeNew'))}</button></div>`;

    let draftHtml = `<p class="none">${esc(t('Web.Edict.Pick'))}</p>`;
    if (e) {
      const opts = targetOptions(e);
      const rv = draftInfo.review;
      const votes = rv ? rv.votes.map(v => `<div class="vrow"><span class="dia"><b>${esc((v.name || '?')[0])}</b></span><div><div class="nm">${esc(v.name)}</div><div class="rs">${esc(t('Web.Edict.Will', { Will: Math.round(v.will) }))}</div>
          ${!v.yes ? `<div class="vact"><button data-promise="${v.h}" class="${draft.promises.has(v.h) ? 'on' : ''}">${ico('hands')}${esc(t('Web.Edict.Promise'))}</button></div>` : ''}</div>
          <span class="vote ${v.yes ? 'y' : 'n'}">${esc(t(v.yes ? 'Web.Edict.Yes' : 'Web.Edict.No'))}</span></div>`).join('') : '';
      const n = rv ? rv.yes + rv.no : 0;
      draftHtml = `<span class="big">${ico(CLASS_ICON[e.cls])}</span><span class="ghost">DRAFT</span><div class="ruler"></div>
        <div class="dh">${arc(e)}<div><span class="en">${esc(t('Web.Edict.Tab.' + (tabOf(e) || 'Home')))}${e.energy ? ' · ' + esc(e.energy) + ' ' + e.cost : ''}</span><h2>${esc(e.name)}</h2></div></div>${e.desc ? `<p class="ddesc">${esc(e.desc)}</p>` : ''}
        ${opts.length ? `<div class="sec"><b>${esc(t('Web.Edict.Target'))}</b><span class="dots"></span></div><div class="tg">${opts.map(o => `<button aria-pressed="${draft.target === o.kind + '|' + o.h}" data-t="${o.kind}|${o.h}">${esc(o.name)}</button>`).join('')}</div>`
          : e.target !== 'None' ? `<p class="none">${esc(t('Web.Edict.NoTarget'))}</p>` : ''}
        ${draft.fixed ? `<div class="sec"><b>${esc(t('Web.Edict.Where', { Where: draft.where }))}</b><span class="dots"></span></div>` : ''}
        ${needsTile(e) && e.id !== 'Recall' ? `<p class="none">${esc(t('Web.Edict.PickTile'))}</p>` : ''}
        ${sendsOut(e) ? teamHtml() : ''}
        ${(e.methods || []).length ? `<div class="sec"><b>${esc(t('Web.Edict.Method'))}</b><span class="dots"></span></div><div class="tg"><button aria-pressed="${!draft.method}" data-method="">${esc(t('Web.Edict.MethodAuto'))}</button>${e.methods.map(m => `<button aria-pressed="${draft.method === m.id}" data-method="${esc(m.id)}">${esc(m.name)}${m.gold ? ' · ' + esc(t('Web.Edict.Gold', { Gold: m.gold })) : ''}</button>`).join('')}</div>` : ''}
        ${(sch.list || []).length ? `<div class="sec"><b>${esc(t('Web.Edict.SchemeAttach'))}</b><span class="dots"></span></div><div class="tg"><button aria-pressed="${draft.scheme < 0}" data-attach="-1">${esc(t('Web.Edict.SchemeNoAttach'))}</button>${sch.list.map(s => `<button aria-pressed="${draft.scheme === s.id}" data-attach="${s.id}">${esc(s.goal)} · ${esc(s.target)}</button>`).join('')}</div>` : ''}
        ${rv ? `<div class="sec"><b>${esc(t('Web.Edict.Review'))}</b><span class="dots"></span><span class="num ${rv.passed ? 'ok' : 'bad'}">${esc(t('Web.Edict.Yes'))} ${rv.yes} · ${esc(t('Web.Edict.No'))} ${rv.no}</span></div>
          <div class="tally"><i style="width:${n ? rv.yes / n * 100 : 0}%;background:#2d6b5e"></i><i style="width:${n ? rv.no / n * 100 : 0}%;background:var(--blood)"></i></div>
          <div class="votes">${votes}</div>
          <div class="tg"><button aria-pressed="${draft.review === 1}" data-review="1">${ico('fist')}${esc(t('Web.Edict.Pressure'))}</button></div>` : ''}
        <div class="issue">${draftInfo.ok === false && draftInfo.why ? `<small class="why">${esc(draftInfo.why)}</small>` : ''}
          <button class="jb red" id="doIssue" ${draftInfo.ok ? '' : 'disabled'}><span class="jd">${ico('waxseal')}</span><span class="jt"><b>${esc(t('Web.Edict.Issue'))}</b><small>${esc(t('Web.Edict.IssueEn'))}</small></span></button>
          ${rv && !rv.passed ? `<button class="jb blk" id="doForce"><span class="jd">${ico('fist')}</span><span class="jt"><b>${esc(t('Web.Edict.Force'))}</b><small>${esc(t('Web.Edict.ForceEn'))}</small></span></button><small>${esc(t('Web.Edict.ForceCost', { Cost: Math.round(rv.force) }))}</small>` : ''}
          <small class="res">${esc(result)}</small></div>`;
    }

    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('quill')}</span><span><h1>${esc(t('Web.Nav.Edicts'))}</h1><span class="en">${esc(t('Web.Edict.En'))}</span></span>
        <span class="ghost">ROYAL EDICTS</span><span class="grow"></span>
        <span class="cost">${(data.energy || []).map(x => `${esc(x.kind)} ${x.left}/${x.max}`).join(' · ')}</span></header>
      <aside class="ecls glass cut-br">${classes}</aside>
      <div class="emid">${schemeBar}${whoHtml}<div class="ecards">${cardHtml}</div>${tab === 'Dispatch' ? `<section class="errands glass cut-br"><div class="sec">${ico('hourglass')}<b>${esc(t('Web.Edict.Errands'))}</b><span class="en">ERRANDS</span><span class="dots"></span></div>${errandsHtml()}</section>` : ''}</div>
      <aside class="edraft glass">${view === 'schemes' ? schemeHtml() : draftHtml}</aside>`;

    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('.crow').forEach(b => b.onclick = () => { tab = b.dataset.tab; sel = null; result = ''; render(); });
    page.querySelectorAll('[data-who]').forEach(b => b.onclick = () => { who = b.dataset.who; if (sel && edict(sel)?.target === 'Person') { draft.target = 'Target|' + who; sendDraft(); } render(); });
    const more = page.querySelector('[data-more]'); if (more) more.onclick = () => { showLocked = !showLocked; render(); };
    page.querySelectorAll('.ecard').forEach(b => b.onclick = () => { view = 'draft'; sel = b.dataset.id; draft.scheme = -1; draft.target = ''; draft.review = 0; draft.promises.clear(); draft.leader = ''; draft.members.clear(); draft.fixed = null; draft.where = ''; draft.method = ''; result = ''; draftInfo = {}; if (who && edict(sel)?.target === 'Person') draft.target = 'Target|' + who; if (from && tab === from.tab) draft.target = from.kind + '|' + from.h; if (edict(sel)?.suggest && sendsOut(edict(sel))) draft.leader = edict(sel).suggest.h; sendDraft(); render(); });   // 自动填推荐的承办人
    page.querySelectorAll('[data-t]').forEach(b => b.onclick = () => { draft.target = b.dataset.t; sendDraft(); render(); });
    page.querySelectorAll('[data-method]').forEach(b => b.onclick = () => { draft.method = b.dataset.method; sendDraft(); render(); });
    page.querySelectorAll('[data-recall]').forEach(b => b.onclick = async () => { const r = await command({ Verb: 'IssueEdict', Id: 'Recall', Target: b.dataset.recall }); result = r.text || r.code; render(); });   // 召回（L9c 第 11 行界面）
    page.querySelectorAll('[data-promise]').forEach(b => b.onclick = () => { const h = b.dataset.promise; draft.promises.has(h) ? draft.promises.delete(h) : draft.promises.add(h); sendDraft(); render(); });
    page.querySelectorAll('[data-leader]').forEach(b => b.onclick = () => { draft.leader = b.dataset.leader; draft.members.delete(draft.leader); sendDraft(); render(); });
    page.querySelectorAll('[data-member]').forEach(b => b.onclick = () => { const h = b.dataset.member; draft.members.has(h) ? draft.members.delete(h) : draft.members.add(h); sendDraft(); render(); });
    page.querySelectorAll('[data-review]').forEach(b => b.onclick = () => { draft.review = draft.review === 1 ? 0 : 1; sendDraft(); render(); });
    page.querySelectorAll('[data-explore]').forEach(b => b.onclick = () => { show(false); window.__xw.open('explore'); });   // 看探索（L9a-11）
    page.querySelectorAll('[data-fate]').forEach(b => b.onclick = async () => { const r = await command({ Verb: 'YogFate', Slot: +b.dataset.fate }); result = r.text || r.code; render(); });
    const issue = async force => {
      const x = sel && edict(sel);
      if (!x || busy) return;
      busy = true;
      const c = buildCommand(x);
      if (force) c.Review = 2;
      const r = await command(c);
      busy = false;
      result = r.text || r.code;
      if (r.ok) { draft.target = ''; draft.review = 0; draft.promises.clear(); draft.leader = ''; draft.members.clear(); draft.fixed = null; draft.where = ''; draft.method = ''; sendDraft(); }
      render();
    };
    page.querySelector('#toSchemes').onclick = () => { view = view === 'schemes' ? 'draft' : 'schemes'; result = ''; render(); };
    const td = page.querySelector('#toDraft'); if (td) td.onclick = () => { view = 'draft'; result = ''; render(); };
    page.querySelectorAll('[data-goal]').forEach(b => b.onclick = () => { plan.goal = b.dataset.goal; plan.target = ''; render(); });
    page.querySelectorAll('[data-plan-t]').forEach(b => b.onclick = () => { plan.target = b.dataset.planT; render(); });
    page.querySelectorAll('[data-attach]').forEach(b => b.onclick = () => { draft.scheme = +b.dataset.attach; sendDraft(); render(); });
    page.querySelectorAll('[data-close-scheme]').forEach(b => b.onclick = async () => { const r = await command({ Verb: 'CloseScheme', Slot: +b.dataset.closeScheme }); result = r.text || r.code; render(); });
    const ds = page.querySelector('#doScheme');
    if (ds) ds.onclick = async () => {
      if (busy) return;
      busy = true;
      const [kind, h] = plan.target.split('|');
      const r = await command({ Verb: 'OpenScheme', Id: plan.goal, [kind]: h });
      busy = false;
      result = r.text || r.code;
      if (r.ok) { plan.goal = ''; plan.target = ''; }
      render();
    };
    const di = page.querySelector('#doIssue'); if (di) di.onclick = () => issue(false);
    const df = page.querySelector('#doForce'); if (df) df.onclick = () => issue(true);
    reportRects();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  // 地图右键「派人去」打开时带一道差遣：{ id, where, fixed: { Tiles, Ids, TargetCity } }
  function preset(a) {
    sel = a.id; view = 'draft'; result = ''; draftInfo = {};
    Object.assign(draft, { target: '', review: 0, leader: '', scheme: -1, fixed: a.fixed || null, where: a.where || '', method: '' });
    draft.promises.clear(); draft.members.clear();
    const e = edict(sel); if (e) cls = e.cls;
    sendDraft();
  }

  async function show(on, arg) {
    if (on && arg && typeof arg === 'object' && arg.id) { preset(arg); if (!page.hidden) { render(); return; } }
    if (on && arg && typeof arg === 'object' && arg.tab) { from = { tab: arg.tab, kind: arg.tab === 'City' ? 'TargetCity' : 'TargetCiv', h: arg.h, name: arg.name || '' }; tab = arg.tab; sel = null; view = 'draft'; result = ''; }   // 外交页「对这一国下令…」、城市页「对这座城下令…」
    else if (on && !(arg && arg.id)) { from = null; if (tab === 'Foreign' || tab === 'City') tab = 'Person'; }
    if (on && arg && typeof arg === 'object' && arg.leader) { cls = 'Dispatch'; view = 'draft'; sel = null; draft.leader = arg.leader; draft.members.clear(); draft.fixed = null; result = ''; }   // 人物页「派遣他…」：翻到派遣、承办人带好（L9c 只控主角）
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('edicts', d => { data = d; const e = draft.fixed && edict(sel); if (e) cls = e.cls; render(); }));
      unsub.push(subscribe('edictDraft', d => { if (!d.key || (sel && d.key === JSON.stringify(buildCommand(edict(sel) || {})))) { draftInfo = d; render(); } }));
      addEventListener('keydown', onKey, true);
    } else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'edicts'; else delete document.body.dataset.page;
    action('page', on ? 'edicts' : '');
    if (on) render(); else reportRects();
  }

  onOpen('edicts', show);
  return { show };
}

const CSS = `
.edict-page { position: absolute; inset: 0; display: flex; gap: 20px; padding: 96px 28px 28px; box-sizing: border-box; background: rgba(11,7,9,.45); animation: edIn .35s ease; }
@keyframes edIn { from { opacity: 0; transform: scale(.98); } to { opacity: 1; transform: none; } }
.edict-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.edict-page .phead .grow { flex: 1; }
.edict-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.edict-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.edict-page .cost { position: relative; font-size: 13px; color: var(--bone-dim); }
.edict-page .phead .chip { position: relative; font-size: 12px; }
.edict-page .schip { display: inline-flex; align-items: center; gap: 6px; cursor: pointer; background: transparent; }
.edict-page .schip .ico { color: var(--gold); }
.edict-page .schip:hover, .edict-page .schip.on { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.edict-page .srow { display: grid; grid-template-columns: 24px minmax(0,1fr) auto; gap: 10px; align-items: center; padding: 8px 0; border-top: 1px solid var(--bone-faint); }
.edict-page .srow > .ico { color: var(--gold); font-size: 18px; }
.edict-page .srow b { font-family: var(--f-display); font-size: 15px; } .edict-page .srow small { display: block; font-size: 12px; color: var(--bone-dim); }
.edict-page .srow button { display: inline-flex; align-items: center; gap: 6px; height: 28px; padding: 0 10px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; }
.edict-page .ecls { width: 196px; flex: none; display: flex; flex-direction: column; padding: 12px 0; }
.edict-page .crow { position: relative; display: flex; align-items: center; gap: 12px; height: 52px; padding: 0 18px; border: 0; background: transparent; text-align: left; cursor: pointer; }
.edict-page .crow:hover { background: rgba(239,228,204,.08); }
.edict-page .crow.cur { background: rgba(239,228,204,.14); }
.edict-page .crow.cur::before { content: ""; position: absolute; left: 0; top: 10px; bottom: 10px; width: 3px; background: var(--crimson); }
.edict-page .crow > .ico { font-size: 22px; color: var(--bone-dim); }
.edict-page .crow.cur > .ico { color: var(--gold); }
.edict-page .crow .cn { display: flex; flex-direction: column; line-height: 1.2; }
.edict-page .crow b { font-family: var(--f-display); font-weight: 900; font-size: 19px; letter-spacing: 3px; }
.edict-page .crow.cur b { color: var(--gold); }
.edict-page .crow .en { font-size: 9px; letter-spacing: 2px; }
.edict-page .crow small { margin-left: auto; font-size: 12px; color: var(--bone-dim); }
.edict-page .emid { flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 16px; }
.edict-page .ecards { display: grid; grid-template-columns: repeat(2, minmax(0,1fr)); gap: 10px; align-content: start; overflow: auto; max-height: 470px; }
.edict-page .ecard { position: relative; display: flex; gap: 14px; min-height: 104px; padding: 14px 16px; box-sizing: border-box; border: 0; text-align: left; cursor: pointer; overflow: hidden; transition: transform .2s, background .2s; }
.edict-page .ecard:hover { transform: translateY(-2px); background-color: rgba(48,34,40,.8); }
.edict-page .ecard.sel { box-shadow: inset 0 0 0 1px var(--gold); }
.edict-page .ecard.sel::after { content: ""; position: absolute; left: 0; top: 0; bottom: 0; width: 3px; background: var(--gold); }
.edict-page .ecard.lock .arc, .edict-page .ecard.lock b { opacity: .45; }
.edict-page .ecard .hatch { right: 0; top: 0; }
.edict-page .arc { flex: none; width: 52px; height: 80px; border: 1px solid rgba(233,185,73,.7); background: #1a1015; display: flex; flex-direction: column; align-items: center; justify-content: space-between; padding: 6px 0; box-sizing: border-box; color: var(--gold); }
.edict-page .arc svg { width: 26px; height: 26px; }
.edict-page .arc span { font-family: var(--f-display); font-size: 11px; color: var(--bone); }
.edict-page .arc em { font-style: normal; font-family: var(--f-display); font-size: 10px; color: var(--bone-dim); }
.edict-page .ecard .tx { min-width: 0; display: flex; flex-direction: column; gap: 4px; }
.edict-page .ecard .en { font-size: 9px; letter-spacing: 2px; }
.edict-page .ecard b { font-family: var(--f-display); font-weight: 900; font-size: 19px; letter-spacing: 2px; }
.edict-page .ecard .desc { font-size: 12px; line-height: 1.45; color: var(--bone-dim); }
.edict-page .meta { display: flex; gap: 8px; flex-wrap: wrap; font-size: 12px; }
.edict-page .pill { padding: 1px 8px; border: 1px solid var(--bone-faint); color: var(--bone-dim); }
.edict-page .pill.rv { border-color: rgba(233,185,73,.6); color: var(--gold); }
.edict-page .pill.sc { border-color: rgba(160,40,40,.7); color: #d58a8a; }
.edict-page .egrp { grid-column: 1 / -1; display: flex; align-items: center; gap: 8px; margin: 6px 2px 0; color: var(--bone-dim); font-size: 13px; letter-spacing: .08em; }
.edict-page .egrp .dots { flex: 1; border-bottom: 1px dotted var(--bone-faint); }
.edict-page .egrp.more { background: transparent; border: 1px dashed var(--bone-faint); padding: 6px 10px; cursor: pointer; justify-content: center; }
.edict-page .sbar { display: flex; align-items: center; flex-wrap: wrap; gap: 8px; padding: 10px 14px; border: 1px solid var(--bone-faint); background: rgba(26,16,21,.7); }
.edict-page .sbar > .ico { color: var(--gold); } .edict-page .sbar > b { font-family: var(--f-display); letter-spacing: 2px; margin-right: 6px; }
.edict-page .schip2 { display: inline-flex; align-items: baseline; gap: 6px; padding: 3px 10px; border: 1px solid rgba(233,185,73,.45); font-size: 13px; }
.edict-page .schip2 small { font-size: 11px; color: var(--bone-dim); }
.edict-page .snew { margin-left: auto; height: 28px; padding: 0 12px; background: transparent; border: 1px solid var(--gold); color: var(--gold); cursor: pointer; }
.edict-page .snew.on, .edict-page .snew:hover { background: rgba(233,185,73,.15); }
.edict-page .whos { display: grid; grid-template-columns: repeat(auto-fill, minmax(150px, 1fr)); gap: 8px; }
.edict-page .who { display: flex; flex-direction: column; align-items: flex-start; gap: 2px; padding: 8px 10px; background: rgba(26,16,21,.7); border: 1px solid var(--bone-faint); cursor: pointer; text-align: left; }
.edict-page .who b { font-family: var(--f-display); font-size: 15px; } .edict-page .who small { font-size: 11px; color: var(--bone-dim); }
.edict-page .who.on { border-color: var(--gold); box-shadow: inset 3px 0 0 var(--gold); }
.edict-page .why { font-size: 12px; color: var(--rose); }
.edict-page .errands { padding: 14px 18px; overflow: auto; }
.edict-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin-bottom: 6px; }
.edict-page .sec .ico { color: var(--gold); align-self: center; }
.edict-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.edict-page .sec .ok { color: var(--mint); } .edict-page .sec .bad { color: var(--rose); }
.edict-page .erow { display: grid; grid-template-columns: 28px minmax(0,1.4fr) minmax(0,1fr) auto auto; gap: 14px; align-items: center; padding: 9px 0; border-top: 1px solid var(--bone-faint); font-size: 13px; }
.edict-page .erow > .ico { font-size: 22px; color: var(--bone-dim); }
.edict-page .erow b { font-family: var(--f-display); font-size: 15px; }
.edict-page .erow small { display: block; color: var(--bone-dim); font-size: 12px; }
.edict-page .erow .row { display: flex; justify-content: space-between; font-size: 12px; color: var(--bone-dim); margin-bottom: 5px; }
.edict-page .segbar { position: relative; height: 6px; background: rgba(239,228,204,.12); overflow: hidden; }
.edict-page .segbar i { display: block; height: 100%; background: linear-gradient(90deg, var(--gold), #f3d27c); }
.edict-page .segbar::after { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(90deg, transparent 0 9px, rgba(11,7,9,.9) 9px 11px); }
.edict-page .fate { display: flex; align-items: center; justify-content: center; gap: 6px; height: 34px; border: 1px solid rgba(143,115,230,.7); background: rgba(143,115,230,.12); color: #c9b8ff; font-size: 12px; cursor: pointer; }
.edict-page .fate:disabled { cursor: not-allowed; opacity: .5; }
.edict-page .none { color: var(--bone-dim); font-size: 13px; }
.edict-page .edraft { position: relative; width: 460px; flex: none; display: flex; flex-direction: column; gap: 12px; padding: 18px 20px; box-sizing: border-box; border-top: 2px solid var(--gold); overflow: hidden; }
.edict-page .edraft .big { position: absolute; right: -30px; top: 30px; width: 200px; height: 200px; color: rgba(233,185,73,.06); transform: rotate(-12deg); pointer-events: none; }
.edict-page .edraft .big .ico { width: 100%; height: 100%; }
.edict-page .edraft .ghost { top: 8px; bottom: auto; font-size: 64px; }
.edict-page .dh { display: flex; gap: 14px; align-items: center; }
.edict-page .ddesc { margin: 0; font-size: 13px; line-height: 1.55; color: var(--bone-dim); }
.edict-page .edraft h2 { margin: 0; font-family: var(--f-display); font-weight: 900; font-size: 26px; letter-spacing: 3px; }
.edict-page .tg { display: flex; gap: 6px; flex-wrap: wrap; max-height: 120px; overflow: auto; }
.edict-page .tg button { display: inline-flex; align-items: center; gap: 6px; height: 30px; padding: 0 12px; background: transparent; border: 1px solid var(--bone-faint); font-size: 13px; cursor: pointer; }
.edict-page .tg button::before { content: ""; width: 6px; height: 6px; transform: rotate(45deg); border: 1px solid currentColor; }
.edict-page .tg button[aria-pressed="true"] { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.edict-page .tg button[aria-pressed="true"]::before { background: var(--gold); }
.edict-page .tg button:disabled { opacity: .4; cursor: not-allowed; }
.edict-page .tg .ico { font-size: 14px; color: var(--gold); }
.edict-page .tally { display: flex; height: 6px; background: var(--bone-faint); }
.edict-page .tally i { display: block; height: 6px; }
.edict-page .votes { overflow: auto; max-height: 220px; }
.edict-page .vrow { display: grid; grid-template-columns: 40px minmax(0,1fr) auto; gap: 10px; align-items: start; padding: 8px 0; border-top: 1px solid var(--bone-faint); }
.edict-page .dia { width: 28px; height: 28px; margin: 5px; transform: rotate(45deg); border: 1px solid var(--gold); display: flex; align-items: center; justify-content: center; }
.edict-page .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-size: 13px; color: var(--gold); }
.edict-page .vrow .nm { font-size: 14px; } .edict-page .vrow .rs { font-size: 12px; color: var(--bone-dim); }
.edict-page .vote { font-size: 12px; padding: 2px 8px; white-space: nowrap; }
.edict-page .vote.y { background: #2d6b5e; color: #e6fff6; } .edict-page .vote.n { background: var(--blood); color: #ffdfe3; }
.edict-page .vact { display: flex; gap: 6px; margin-top: 6px; }
.edict-page .vact button { display: inline-flex; align-items: center; gap: 6px; height: 26px; padding: 0 10px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; }
.edict-page .vact button.on { border-color: var(--gold); color: var(--gold); }
.edict-page .vact .ico { font-size: 14px; color: var(--gold); }
.edict-page .issue { display: flex; gap: 10px; align-items: center; flex-wrap: wrap; margin-top: auto; }
.edict-page .issue small { font-size: 12px; color: var(--bone-dim); }
.edict-page .issue .why { width: 100%; color: var(--rose); }
.edict-page .issue .res { width: 100%; }
`;
