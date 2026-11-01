// 晋升弹窗与打造弹窗（第一版落地 L9a-15 O4）：照批三样张（RawAssets/UIProto/batch3.html 的 #promote）。
// 晋升：从哪阶到哪阶（标题）、条件一格一项（够的绿、缺的红）、安抚物一件一槽（点槽「换…」）、神赐按打法分组、预览、「晋升」（缺条件灰着写原因）。
// 打造：图纸（凑不出的灰着写原因）、安抚物槽、奇珍、战略资源、预计、「挂上」。
// 数据：本局话题 promote / craft（XWWebTopicsPromote.cpp），一直订着：游戏打开了弹窗（valid）就自己打开，读档重载后也能接上。
// 按钮照 Slate 弹窗的代码走：action('promote.act' / 'craft.act', '代码 序号')；关 = action('promote.close' / 'craft.close')。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const P = 'PromotePanel.', C = 'CraftPanel.';
const KEYS = [...['Gates', 'Appeasements', 'GodSkill', 'Preview', 'Promote', 'Cancel', 'Swap', 'Pick', 'Picked', 'TakenBy', 'NoOption', 'Playstyle', 'PickGodSkill'].map(k => P + k),
  ...['Equipment', 'Appeasements', 'Luxury', 'Preview', 'Start', 'Cancel', 'Swap', 'NoOption', 'NoLuxury', 'PickEquipment'].map(k => C + k), 'CraftPanel.PatronHead',
  'Web.Promote.En', 'Web.Craft.En', ...['Team', 'Try', 'Cancel', 'Odds', 'LeaderFixed'].map(k => 'TrialPanel.' + k), 'Web.Trial.En'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

function mountDialog(root, topic, icon, ghost, renderBody) {
  const page = document.createElement('section');
  page.className = 'forge-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  let data = { valid: false }, under = '';   // under：打开时压在下面的整页（打造从城市页开）

  function render() {
    if (page.hidden || !data.valid) return;
    page.innerHTML = `<div class="fcard glass cut-br" data-blur>
      <header class="phead"><span class="hico">${ico(icon)}</span><span><h1>${esc(data.title)}</h1><span class="en">${esc(t({ promote: 'Web.Promote.En', craft: 'Web.Craft.En', trial: 'Web.Trial.En' }[topic]))}</span></span><span class="ghost">${ghost}</span></header>
      <div class="fbody">${renderBody(data)}</div></div>`;
    page.querySelectorAll('[data-a]').forEach(b => b.onclick = () => action(topic + '.act', b.dataset.a));
    page.querySelectorAll('[data-close]').forEach(b => b.onclick = () => close(true));
    reportRects();
  }

  function onKey(e) {
    if (page.hidden) return;
    e.stopPropagation();
    if (e.key === 'Escape') { e.preventDefault(); close(true); }
  }

  function open() {
    if (!page.hidden) { render(); return; }
    page.hidden = false;
    addEventListener('keydown', onKey, true);
    under = document.body.dataset.page || '';
    document.body.dataset.page = topic;
    action('page', topic);
    render();
  }

  // bTell：网页这边关的（Esc、取消），要告诉游戏；游戏那边已经关了（晋升成了、挂上了）就只收起
  function close(bTell) {
    if (page.hidden) return;
    page.hidden = true;
    removeEventListener('keydown', onKey, true);
    if (under) document.body.dataset.page = under; else delete document.body.dataset.page;
    action('page', under);   // 下面的城市页还开着就交回给它
    under = '';
    if (bTell) action(topic + '.close');
    reportRects();
  }

  ready.then(async () => {
    await needText(KEYS);
    subscribe(topic, d => {
      data = d || { valid: false };
      if (!data.valid) { close(false); return; }
      if (!isGame() && location.hash !== '#' + topic) return;   // 预览里只在 #promote / #craft 时开
      open();
    });
  });
  return { show: on => on ? open() : close(true) };
}

// 一件安抚物一槽；点槽展开「换…」，下面列能顶它的
function slots(d, swapCode, pickCode, prefix) {
  const cells = d.picks.map((r, i) => `<button class="slot ${r.filled ? 'fill' : ''} ${r.overtier ? 'over' : ''} ${d.openSlot === i ? 'open' : ''}" data-a="${swapCode} ${i}" title="${esc(t(prefix + 'Swap'))}">
      ${ico(r.filled ? 'chalice' : 'hand')}<small>${esc(r.label)}</small></button>`).join('');
  const opts = d.openSlot >= 0 ? `<div class="opts">${d.options.length ? d.options.map((o, i) => `<button class="opt ${o.current ? 'cur' : ''} ${o.overtier ? 'over' : ''}" data-a="${pickCode} ${i}" ${o.off ? 'disabled' : ''}>${ico('chalice')}<span>${esc(o.label)}${o.note ? `<small class="${o.off ? 'why' : 'dim'}">${esc(o.note)}</small>` : ''}</span></button>`).join('')
    : `<p class="dim">${esc(t(prefix + 'NoOption'))}</p>`}</div>` : '';
  return `<p class="dim">${esc(d.need)}</p><div class="slots">${cells}</div>${opts}`;
}

const sec = (icon, title) => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b><span class="dots"></span></div>`;

function promoteBody(d) {
  const parts = d.gates.map(g => `<div class="part ${g.ok ? 'ok' : 'miss'}">${ico(g.ok ? 'stars' : 'hand')}<small>${esc(g.text)}</small></div>`).join('');
  let skills = '';
  d.skills.forEach((s, i) => {
    if (i === 0 || d.skills[i - 1].group !== s.group) skills += `<div class="grp">${esc(t(P + 'Playstyle', { Name: s.group }))}</div>`;
    skills += `<div class="skill ${s.selected ? 'cur' : ''} ${s.taken ? 'taken' : ''}"><span><b>${esc(s.title)}</b><small>${esc(s.detail)}</small></span>
      <button class="btn" data-a="2 ${i}" ${s.taken ? `disabled title="${esc(t(P + 'TakenBy', { Holder: s.holder }))}"` : ''}>${esc(s.taken ? t(P + 'TakenBy', { Holder: s.holder }) : s.selected ? t(P + 'Picked') : t(P + 'Pick'))}</button></div>`;
  });
  return `<div class="cols"><div class="col">
      ${sec('stars', t(P + 'Gates'))}<div class="parts">${parts}</div>
      ${sec('chalice', t(P + 'Appeasements'))}${slots(d, 0, 1, P)}${d.stock ? `<p class="dim">${esc(d.stock)}</p>` : ''}${d.market ? `<p class="dim">${esc(d.market)}</p>` : ''}
      ${sec('', t(P + 'Preview'))}<p class="prev ${d.chance < 1 ? 'risk' : ''}">${esc(d.preview)}</p>
    </div>${d.skills.length ? `<div class="col skills">${sec('voice', t(P + 'GodSkill'))}${skills}</div>` : ''}</div>
    <div class="acts"><button class="jb red" data-a="10 0" ${d.canPromote ? '' : 'disabled'}><span class="jd">${ico('stars')}</span><span class="jt"><b>${esc(t(P + 'Promote'))}</b><small>ASCEND</small></span></button>
      <button class="jb blk" data-close><span class="jd">${ico('hand')}</span><span class="jt"><b>${esc(t(P + 'Cancel'))}</b><small>CANCEL</small></span></button>
      <small class="why">${esc(d.why)}</small></div>`;
}

function craftBody(d) {
  const cards = d.cards.map((c, i) => `<button class="gear ${c.selected ? 'cur' : ''} ${c.ready ? '' : 'off'} ${c.unfit ? 'unfit' : ''}" data-a="0 ${i}">${ico(c.ready ? 'crossed_swords' : 'broken_shield')}<span><b>${esc(c.title)}</b><small>${esc(c.detail)}</small>${c.fit ? `<small class="${c.unfit ? 'why' : 'fit'}">${esc(c.fit)}</small>` : ''}${c.ready ? '' : `<small class="why">${esc(c.why)}</small>`}</span></button>`).join('');
  const patrons = (d.patrons || []).length > 1 ? `${sec('gold', t('CraftPanel.PatronHead'))}<div class="tg">${d.patrons.map((p, i) => `<button aria-pressed="${p.selected}" data-a="4 ${i}">${esc(p.label)}</button>`).join('')}</div>` : '';   // 谁出钱：城库，或主角、神授的人（L9c）
  const lux = d.luxuries.length ? `<div class="tg">${d.luxuries.map((l, i) => `<button aria-pressed="${l.selected}" data-a="3 ${i}">${esc(l.label)}</button>`).join('')}</div>` : `<p class="dim">${esc(t(C + 'NoLuxury'))}</p>`;
  return `<div class="cols"><div class="col">${patrons}${sec('hammer_drop', t(C + 'Equipment'))}<div class="gears">${cards || `<p class="dim">${esc(t(C + 'PickEquipment'))}</p>`}</div></div>
    <div class="col">${sec('chalice', t(C + 'Appeasements'))}${slots(d, 1, 2, C)}
      ${sec('coins_pile', t(C + 'Luxury'))}${lux}<p class="dim">${esc(d.strategic)}</p>
      ${sec('', t(C + 'Preview'))}<p class="prev">${esc(d.preview)}</p>${d.patronCost ? `<p class="prev">${esc(d.patronCost)}</p>` : ''}</div></div>
    <div class="acts"><button class="jb red" data-a="10 0" ${d.canStart ? '' : 'disabled'}><span class="jd">${ico('hammer_drop')}</span><span class="jt"><b>${esc(t(C + 'Start'))}</b><small>QUEUE</small></span></button>
      <button class="jb blk" data-close><span class="jd">${ico('hand')}</span><span class="jt"><b>${esc(t(C + 'Cancel'))}</b><small>CANCEL</small></span></button>
      <small class="why">${esc(d.why)}</small></div>`;
}

// 闯关弹窗（L9a-16，原 Slate SXWTrialPanel）：这一关判什么、队伍（打开的人固定在队里，点别人勾 / 取消）、几率、失败的后果、收获；「派出去」
function trialBody(d) {
  const team = (d.members || []).map((m, i) => `<button class="mem ${m.selected || m.leader ? 'cur' : ''} ${m.canPick || m.leader ? '' : 'off'}" data-a="0 ${i}" ${m.leader ? 'disabled' : ''} title="${esc(m.why)}">
      ${ico(m.leader ? 'crown' : m.selected ? 'stars' : 'person')}<span>${esc(m.label)}${m.leader ? `<small>${esc(t('TrialPanel.LeaderFixed'))}</small>` : m.canPick ? '' : `<small class="why">${esc(m.why)}</small>`}</span></button>`).join('');
  return `<p class="dim">${esc(d.stage)}</p>${sec('person', t('TrialPanel.Team'))}<div class="mems">${team}</div>
    ${sec('stars', t('TrialPanel.Odds'))}<p class="prev ${d.chance < 0.5 ? 'risk' : ''}">${esc(d.chanceText)}</p>${d.fail ? `<p class="dim">${esc(d.fail)}</p>` : ''}${d.reward ? `<p class="prev">${esc(d.reward)}</p>` : ''}
    <div class="acts"><button class="jb red" data-a="10 0" ${d.canTry ? '' : 'disabled'}><span class="jd">${ico('foot')}</span><span class="jt"><b>${esc(t('TrialPanel.Try'))}</b><small>VENTURE</small></span></button>
      <button class="jb blk" data-close><span class="jd">${ico('hand')}</span><span class="jt"><b>${esc(t('TrialPanel.Cancel'))}</b><small>CANCEL</small></span></button>
      <small class="why">${esc(d.why)}</small></div>`;
}

export function mountPromote(root) {
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  return { promote: mountDialog(root, 'promote', 'stars', 'ASCEND', promoteBody), craft: mountDialog(root, 'craft', 'hammer_drop', 'CRAFT', craftBody), trial: mountDialog(root, 'trial', 'compass', 'VENTURE', trialBody) };
}

const CSS = `
.forge-page .mems { display: flex; flex-direction: column; gap: 4px; margin-bottom: 8px; }
.forge-page .mem { display: flex; align-items: center; gap: 8px; padding: 6px 10px; background: rgba(11,7,9,.45); border: 1px solid rgba(239,228,204,.2); color: var(--bone); text-align: left; cursor: pointer; font-size: 13px; }
.forge-page .mem.cur { border-color: var(--gold); } .forge-page .mem.off { opacity: .55; } .forge-page .mem small { display: block; font-size: 11px; color: var(--bone-dim); }
.forge-page .opt small { display: block; font-size: 11px; }
.forge-page .opt[disabled] { opacity: .55; cursor: not-allowed; }
.forge-page .gear.unfit { opacity: .7; }
.forge-page .gear .fit { color: var(--teal, #8fd3c7); }
.forge-page { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center; background: rgba(11,7,9,.78); z-index: 18; animation: fgIn .25s ease; }
@keyframes fgIn { from { opacity: 0; } to { opacity: 1; } }
.forge-page .fcard { background: rgba(20,14,18,.95); width: min(1180px, calc(100% - 48px)); max-height: calc(100% - 64px); display: flex; flex-direction: column; box-sizing: border-box; }
.forge-page .fbody { min-height: 0; overflow: auto; padding: 14px 20px 18px; display: flex; flex-direction: column; gap: 12px; }
.forge-page .cols { display: flex; gap: 18px; align-items: flex-start; }
.forge-page .col { flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 8px; }
.forge-page .col.skills { flex: .9; }
.forge-page .sec { margin-top: 6px; }
.forge-page .sec .ico { color: var(--gold); }
.forge-page .dim { margin: 0; font-size: 13px; line-height: 1.6; color: var(--bone-dim); }
.forge-page .parts { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 8px; }
.forge-page .part { display: flex; gap: 8px; align-items: flex-start; padding: 8px 10px; border: 1px solid var(--bone-faint); font-size: 12px; line-height: 1.5; }
.forge-page .part .ico { flex: none; margin-top: 2px; font-size: 14px; }
.forge-page .part.ok { border-color: rgba(143,224,166,.6); } .forge-page .part.ok .ico { color: var(--mint); }
.forge-page .part.miss { border-color: rgba(255,138,150,.5); } .forge-page .part.miss .ico { color: var(--rose); } .forge-page .part.miss small { color: #ffd0d6; }
.forge-page .slots { display: flex; flex-wrap: wrap; gap: 10px; }
.forge-page .slot { width: 132px; min-height: 92px; padding: 8px; box-sizing: border-box; border: 1px dashed var(--bone-faint); background: transparent; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 6px; cursor: pointer; color: var(--bone-dim); }
.forge-page .slot .ico { font-size: 28px; color: var(--bone-faint); }
.forge-page .slot small { font-size: 11px; line-height: 1.4; text-align: center; }
.forge-page .slot.fill { border-style: solid; border-color: #b58cff; color: var(--bone); } .forge-page .slot.fill .ico { color: #b58cff; }
.forge-page .slot.over { border-color: var(--gold); } .forge-page .slot.over .ico { color: var(--gold); }
.forge-page .slot.open, .forge-page .slot:hover { box-shadow: 0 0 0 1px var(--gold); }
.forge-page .opts { display: flex; flex-direction: column; gap: 4px; padding: 8px; border-left: 2px solid var(--gold); background: rgba(11,7,9,.4); }
.forge-page .opt { display: flex; align-items: center; gap: 8px; padding: 5px 8px; border: 1px solid transparent; background: transparent; text-align: left; font-size: 13px; cursor: pointer; color: var(--bone); }
.forge-page .opt:hover { border-color: var(--bone-faint); } .forge-page .opt.cur { border-color: #b58cff; } .forge-page .opt .ico { color: #b58cff; } .forge-page .opt.over .ico { color: var(--gold); }
.forge-page .grp { margin-top: 6px; font-family: var(--f-display); font-weight: 600; color: var(--gold); font-size: 14px; }
.forge-page .skill { display: grid; grid-template-columns: minmax(0,1fr) auto; gap: 10px; align-items: center; padding: 8px 10px; border: 1px solid var(--bone-faint); }
.forge-page .skill b { font-family: var(--f-display); font-size: 14px; } .forge-page .skill small { display: block; font-size: 12px; line-height: 1.5; color: var(--bone-dim); }
.forge-page .skill.cur { border-color: var(--gold); box-shadow: 0 0 20px rgba(233,185,73,.12); } .forge-page .skill.cur b { color: var(--gold); }
.forge-page .skill.taken { opacity: .5; }
.forge-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 30px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); white-space: nowrap; }
.forge-page .btn:disabled { cursor: not-allowed; opacity: .6; }
.forge-page .gears { display: flex; flex-direction: column; gap: 6px; }
.forge-page .gear { display: grid; grid-template-columns: 30px minmax(0,1fr); gap: 10px; align-items: start; padding: 9px 12px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); text-align: left; cursor: pointer; color: var(--bone); }
.forge-page .gear > .ico { font-size: 22px; color: var(--gold); }
.forge-page .gear b { font-family: var(--f-display); font-size: 15px; } .forge-page .gear small { display: block; font-size: 12px; line-height: 1.5; color: var(--bone-dim); }
.forge-page .gear.cur { border-color: var(--gold); box-shadow: 0 0 20px rgba(233,185,73,.12); }
.forge-page .gear.off { opacity: .6; }
.forge-page .tg { display: flex; flex-wrap: wrap; gap: 6px; }
.forge-page .tg button { height: 30px; padding: 0 12px; border: 1px solid var(--bone-faint); background: transparent; font-size: 12px; cursor: pointer; color: var(--bone); }
.forge-page .tg button[aria-pressed="true"] { border-color: var(--gold); background: rgba(233,185,73,.15); color: var(--gold); }
.forge-page .prev { margin: 0; font-size: 14px; line-height: 1.6; }
.forge-page .prev.risk { color: var(--gold); }
.forge-page .acts { display: flex; gap: 10px; align-items: center; margin-top: 4px; }
.forge-page .why { font-size: 12px; line-height: 1.5; color: var(--rose); }
.forge-page small.why { display: block; }
`;
