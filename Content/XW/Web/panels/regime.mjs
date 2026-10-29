// 体制与朝廷页（第一版落地 L9a-8）：照批二样张（RawAssets/UIProto/batch2.html 的 #regime），用户定 B2 甲「一页看全」——
// 上面一排政体；左边职位与换人；中间国策（槽、立着的、在推的、能立的）与派系；右边方略与圣训、教会、三级持有与截留 / 贪。
// 数据：本局话题 regime（XWWebTopicsRegime.cpp，把 Slate 体制面板三页并起来）。政体、方略、换人照 Slate 面板的序号走：
// action('regime.regime' | 'regime.method' | 'regime.officer' | 'regime.candidate', '页 序号 [序号]')；国策走指令 EnactPolicy / RevokePolicy。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', ...['En', 'Title', 'Regimes', 'Offices', 'Replace', 'Cancel', 'Policies', 'Slots', 'Pushing', 'PushStage', 'Enact', 'Revoke', 'NoPolicy',
  'Factions', 'NoFaction', 'Power', 'Discontent', 'Backlash', 'Petition', 'Methods', 'Church', 'Holdings', 'King', 'Treasury', 'CityPurse', 'Withhold', 'Graft', 'Exposed', 'NoCity'].map(k => 'Web.Regime.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const pct = v => Math.round(v * 100) + '%';
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountRegime(root) {
  const page = document.createElement('section');
  page.className = 'regime-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, unsub = [], result = '', busy = false;

  const choiceBtn = (c, act) => c.button ? `<button class="btn ${c.current ? 'cur' : ''}" data-act="${act}" ${c.enabled ? '' : `disabled title="${esc(c.why)}"`}>${ico(c.current ? 'crown' : 'quill')}${esc(c.button)}</button>` : '';

  function regimesHtml() {
    return `<div class="regs">${(data.regimes || []).map((c, i) => `<div class="reg glass ${c.current ? 'cur' : ''} ${c.enabled || c.current ? '' : 'lock'}"><span class="big">${ico('columns')}</span>
      <b>${esc(c.title)}</b>${(c.lines || []).slice(0, 2).map(l => `<small>${esc(l)}</small>`).join('')}${!c.enabled && c.why && !c.current ? `<small class="why">${esc(c.why)}</small>` : ''}${choiceBtn(c, `regime.regime|0 ${i}`)}</div>`).join('')}</div>`;
  }

  function officesHtml() {
    const offs = (data.officers || []).map((c, i) => `<div class="off"><span class="dia"><b>${esc((c.lines?.[0] || c.title || '?')[0])}</b></span><span class="tx"><b>${esc(c.title)}</b>${(c.lines || []).map(l => `<small>${esc(l)}</small>`).join('')}</span>${choiceBtn(c, `regime.officer|0 ${i}`)}</div>`).join('');
    const cands = data.replaceTitle ? `<div class="repl">${sec('idcard', data.replaceTitle)}${(data.candidates || []).map((c, i) => `<div class="off"><span class="tx"><b>${esc(c.title)}</b>${(c.lines || []).map(l => `<small>${esc(l)}</small>`).join('')}</span>${choiceBtn(c, `regime.candidate|0 ${i}`)}</div>`).join('')}
      <button class="btn" data-act="regime.officer|0 -1">${ico('hand')}${esc(t('Web.Regime.Cancel'))}</button></div>` : '';
    return `${sec('podium', t('Web.Regime.Offices'), 'OFFICES')}${data.priceLine ? `<p class="note">${esc(data.priceLine)}</p>` : ''}${cands}<div class="offs">${offs}</div>`;
  }

  function policiesHtml() {
    const p = data.policies || {};
    const slots = [];
    for (const e of p.enacted || []) slots.push(`<div class="slot"><b>${esc(e.name)}</b><small>${esc(e.desc)}</small><button class="btn" data-rev="${esc(e.id)}" ${e.canRevoke ? '' : `disabled title="${esc(e.why)}"`}>${ico('hand')}${esc(t('Web.Regime.Revoke'))}</button>${!e.canRevoke && e.why ? `<small class="why">${esc(e.why)}</small>` : ''}</div>`);
    if (p.pushing) slots.push(`<div class="slot push"><b>${esc(p.pushing.name)}</b> <span class="pill v">${esc(t('Web.Regime.Pushing'))}</span><small>${esc(t('Web.Regime.PushStage', { Stage: p.pushing.stage, Blocked: p.pushing.blocked }))}</small><button class="btn" data-rev="${esc(p.pushing.id)}">${ico('hand')}${esc(t('Web.Regime.Revoke'))}</button></div>`);
    while (slots.length < (p.slots || 0)) slots.push(`<div class="slot empty">${esc(t('Web.Regime.NoPolicy'))}</div>`);
    const avail = (p.available || []).map(a => `<button class="pchip ${a.ok ? '' : 'off'}" data-enact="${esc(a.id)}" ${a.ok ? '' : 'disabled'} title="${esc(a.ok ? a.desc : a.why)}">${esc(a.name)}${a.ok ? '' : `<small>${esc(a.why)}</small>`}</button>`).join('');
    return `${sec('vote', t('Web.Regime.Policies'), 'POLICIES')}<p class="note">${esc(t('Web.Regime.Slots', { Used: p.used || 0, Slots: p.slots || 0 }))}</p><div class="slots">${slots.join('')}</div><div class="pchips">${avail}</div>`;
  }

  function factionsHtml() {
    const line = data.powerLine || 0.8;
    const max = Math.max(1.2, line * 1.5);
    const f = (data.factions || []).map(x => `<div class="fac"><b>${esc(x.head)}</b>${x.members.length ? `<small>+ ${esc(x.members.join('、'))}</small>` : ''}
      <div class="powerbar"><i style="width:${Math.min(100, x.power / max * 100)}%"></i><span class="line" style="left:${line / max * 100}%"></span></div>
      <div class="row"><span>${esc(t('Web.Regime.Power', { Power: Math.round(x.power * 100) / 100, Line: line }))}</span><span>${esc(t('Web.Regime.Discontent', { Value: Math.round(x.discontent) }))}</span></div>
      ${x.backlash ? `<span class="pill r">${esc(t('Web.Regime.Backlash', { Turns: x.backlash }))}</span>` : ''}${x.petition ? `<span class="pill g">${esc(t('Web.Regime.Petition'))}</span>` : ''}</div>`).join('');
    return `${sec('fist', t('Web.Regime.Factions'), 'FACTIONS')}${f ? `<div class="facs">${f}</div>` : `<p class="none">${esc(t('Web.Regime.NoFaction'))}</p>`}`;
  }

  function rightHtml() {
    const ch = data.church || {};
    const methods = (data.methods || []).map((g, l) => `<div class="mg ${g.unlocked ? '' : 'lock'}"><b>${esc(g.title)}</b><div class="mch">${(g.choices || []).map((c, i) => `<button class="mbtn ${c.current ? 'cur' : ''}" data-act="regime.method|1 ${l} ${i}" ${c.enabled ? '' : 'disabled'} title="${esc([...(c.lines || []), c.why].filter(Boolean).join(' · '))}">${esc(c.title)}</button>`).join('')}</div></div>`).join('');
    const church = `${(ch.lines || []).map(l => `<p class="ln">${esc(l)}</p>`).join('')}${(ch.sects || []).map(s => `<div class="sect ${s.strongest ? 'top' : ''}"><b>${esc(s.title)}</b>${(s.lines || []).map(l => `<small>${esc(l)}</small>`).join('')}</div>`).join('')}
      ${(ch.regimes || []).length ? `<div class="mch">${ch.regimes.map((c, i) => `<button class="mbtn ${c.current ? 'cur' : ''}" data-act="regime.regime|2 ${i}" ${c.enabled ? '' : 'disabled'} title="${esc(c.why)}">${esc(c.title)}</button>`).join('')}</div>` : ''}${ch.notice ? `<p class="note">${esc(ch.notice)}</p>` : ''}`;
    const h = data.holdings || {};
    const hold = `<div class="purses"><div class="purse"><small>${esc(t('Web.Regime.King'))}</small><b class="num">${Math.round(h.king || 0)}</b></div><div class="purse"><small>${esc(t('Web.Regime.Treasury'))}</small><b class="num">${Math.round(h.treasury || 0)}</b></div></div>
      ${(h.cities || []).length ? `<table class="tbl"><tr><th></th><th>${esc(t('Web.Regime.CityPurse'))}</th><th>${esc(t('Web.Regime.Withhold'))}</th><th>${esc(t('Web.Regime.Graft'))}</th><th>${esc(t('Web.Regime.Exposed'))}</th></tr>
      ${h.cities.map(c => `<tr><td>${esc(c.name)}<small>${esc(c.governor)}</small></td><td class="num">${Math.round(c.gold)}</td><td class="num">${pct(c.withhold)}</td><td class="num">${pct(c.graft)}</td><td class="num">${Math.round(c.exposed)}</td></tr>`).join('')}</table>` : `<p class="none">${esc(t('Web.Regime.NoCity'))}</p>`}`;
    return `${sec('scroll', t('Web.Regime.Methods'), 'METHODS · PRECEPTS')}${methods}${sec('sunpriest', t('Web.Regime.Church'), 'CHURCH')}${church}${sec('bank', t('Web.Regime.Holdings'), 'HOLDINGS')}${hold}`;
  }

  function render() {
    if (!data.valid) return;
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('regime')}</span><span><h1>${esc(t('Web.Regime.Title'))}</h1><span class="en">${esc(t('Web.Regime.En'))}</span></span>
        <span class="ghost">POLITY</span><span class="grow"></span><span class="chip">${ico('crown')}${esc(data.header)}</span></header>
      <div class="rtop">${sec('columns', t('Web.Regime.Regimes'), 'POLITY')}${data.notice ? `<p class="note">${esc(data.notice)}</p>` : ''}${regimesHtml()}</div>
      <div class="rcol glass cut-br">${officesHtml()}</div>
      <div class="rcol glass cut-br">${policiesHtml()}${factionsHtml()}<small class="res">${esc(result)}</small></div>
      <div class="rcol glass cut-br">${rightHtml()}</div>`;
    wire();
    reportRects();
  }

  function wire() {
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-act]').forEach(b => b.onclick = () => { const [name, arg] = b.dataset.act.split('|'); action(name, arg); });
    page.querySelectorAll('[data-enact]').forEach(b => b.onclick = () => run({ Verb: 'EnactPolicy', Id: b.dataset.enact }));
    page.querySelectorAll('[data-rev]').forEach(b => b.onclick = () => run({ Verb: 'RevokePolicy', Id: b.dataset.rev }));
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

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('regime', d => { data = d || { valid: false }; render(); }));
      addEventListener('keydown', onKey, true);
    } else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'regime'; else delete document.body.dataset.page;
    action('page', on ? 'regime' : '');
    result = '';
    if (on) render(); else reportRects();
  }

  onOpen('regime', show);
  return { show };
}

const CSS = `
.regime-page { position: absolute; inset: 0; display: grid; grid-template-columns: 400px minmax(0,1fr) 440px; grid-template-rows: auto minmax(0,1fr); gap: 14px; padding: 86px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.45); animation: rgIn .3s ease; }
@keyframes rgIn { from { opacity: 0; transform: scale(.985); } to { opacity: 1; transform: none; } }
.regime-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.regime-page .phead .grow { flex: 1; }
.regime-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.regime-page .phead .chip { position: relative; display: inline-flex; align-items: center; gap: 6px; font-size: 13px; }
.regime-page .phead .chip .ico { color: var(--gold); }
.regime-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.regime-page .rtop { grid-column: 1 / -1; }
.regime-page .rcol { min-width: 0; min-height: 0; overflow: auto; padding: 12px 16px; display: flex; flex-direction: column; gap: 6px; }
.regime-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 6px 0 4px; }
.regime-page .sec > .ico { color: var(--gold); align-self: center; }
.regime-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.regime-page .regs { display: grid; grid-template-columns: repeat(6, minmax(0,1fr)); gap: 10px; }
.regime-page .reg { position: relative; display: flex; flex-direction: column; gap: 3px; padding: 10px 12px; border: 1px solid var(--bone-faint); overflow: hidden; min-height: 96px; }
.regime-page .reg.cur { border-color: var(--gold); box-shadow: inset 0 0 0 1px rgba(233,185,73,.4), 0 0 30px rgba(233,185,73,.12); }
.regime-page .reg.lock { opacity: .55; }
.regime-page .reg b { font-family: var(--f-display); font-size: 15px; }
.regime-page .reg small { font-size: 11px; line-height: 1.4; color: var(--bone-dim); }
.regime-page .reg .big { position: absolute; right: -6px; bottom: -12px; font-size: 64px; color: rgba(233,185,73,.08); }
.regime-page .reg .btn { margin-top: auto; }
.regime-page .why { color: var(--rose) !important; }
.regime-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 28px; padding: 0 10px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); white-space: nowrap; align-self: flex-start; }
.regime-page .btn .ico { color: var(--gold); font-size: 14px; }
.regime-page .btn.cur { border-color: var(--gold); color: var(--gold); }
.regime-page .btn:disabled { opacity: .45; cursor: not-allowed; }
.regime-page .offs, .regime-page .repl { display: flex; flex-direction: column; }
.regime-page .repl { padding: 8px; border: 1px dashed rgba(233,185,73,.5); margin-bottom: 8px; }
.regime-page .off { display: grid; grid-template-columns: auto minmax(0,1fr) auto; gap: 8px; align-items: center; padding: 6px 0; border-top: 1px solid var(--bone-faint); }
.regime-page .repl .off { grid-template-columns: minmax(0,1fr) auto; }
.regime-page .off .dia { width: 28px; height: 28px; margin: 4px; transform: rotate(45deg); border: 1px solid var(--gold); display: flex; align-items: center; justify-content: center; }
.regime-page .off .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-size: 12px; color: var(--gold); }
.regime-page .off .tx b { font-family: var(--f-display); font-size: 14px; }
.regime-page .off .tx small { display: block; font-size: 12px; color: var(--bone-dim); }
.regime-page .slots { display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 10px; }
.regime-page .slot { display: flex; flex-direction: column; gap: 4px; padding: 10px 12px; border: 1px solid rgba(233,185,73,.5); min-height: 80px; }
.regime-page .slot.push { border-color: rgba(143,115,230,.6); }
.regime-page .slot.empty { border-style: dashed; border-color: var(--bone-faint); align-items: center; justify-content: center; color: var(--bone-dim); font-size: 13px; }
.regime-page .slot b { font-family: var(--f-display); font-size: 15px; }
.regime-page .slot small { font-size: 12px; line-height: 1.4; color: var(--bone-dim); }
.regime-page .pchips { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 8px; }
.regime-page .pchip { display: inline-flex; flex-direction: column; align-items: flex-start; padding: 4px 10px; background: transparent; border: 1px solid var(--bone-faint); font-size: 12px; cursor: pointer; color: var(--bone); }
.regime-page .pchip:hover:not(:disabled) { border-color: var(--gold); color: var(--gold); }
.regime-page .pchip.off { opacity: .55; cursor: not-allowed; }
.regime-page .pchip small { font-size: 10px; color: var(--rose); }
.regime-page .pill { display: inline-block; padding: 1px 8px; border: 1px solid var(--bone-faint); font-size: 11px; color: var(--bone-dim); margin-right: 4px; }
.regime-page .pill.v { border-color: rgba(143,115,230,.6); color: #c9b8ff; }
.regime-page .pill.r { border-color: rgba(255,138,150,.6); color: var(--rose); }
.regime-page .pill.g { border-color: rgba(233,185,73,.6); color: var(--gold); }
.regime-page .facs { display: grid; grid-template-columns: repeat(2, minmax(0,1fr)); gap: 10px; }
.regime-page .fac { padding: 10px 12px; border: 1px solid var(--bone-faint); }
.regime-page .fac b { font-family: var(--f-display); font-size: 15px; }
.regime-page .fac small { display: block; font-size: 12px; color: var(--bone-dim); }
.regime-page .powerbar { position: relative; height: 8px; background: rgba(239,228,204,.1); margin: 6px 0; }
.regime-page .powerbar i { display: block; height: 100%; background: var(--violet); }
.regime-page .powerbar .line { position: absolute; top: -4px; bottom: -4px; width: 2px; background: var(--rose); }
.regime-page .row { display: flex; justify-content: space-between; gap: 10px; font-size: 12px; color: var(--bone-dim); }
.regime-page .mg { padding: 6px 0; border-top: 1px solid var(--bone-faint); }
.regime-page .mg b { font-size: 13px; font-weight: 500; }
.regime-page .mg.lock { opacity: .5; }
.regime-page .mch { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 4px; }
.regime-page .mbtn { display: inline-flex; align-items: center; gap: 6px; height: 26px; padding: 0 10px; background: transparent; border: 1px solid var(--bone-faint); font-size: 12px; cursor: pointer; color: var(--bone); }
.regime-page .mbtn::before { content: ""; width: 6px; height: 6px; transform: rotate(45deg); border: 1px solid currentColor; }
.regime-page .mbtn.cur { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.regime-page .mbtn.cur::before { background: var(--gold); }
.regime-page .mbtn:disabled { opacity: .45; cursor: not-allowed; }
.regime-page .ln { margin: 2px 0; font-size: 13px; }
.regime-page .sect { padding: 6px 0; border-top: 1px solid var(--bone-faint); }
.regime-page .sect.top b { color: var(--gold); }
.regime-page .sect small { display: block; font-size: 12px; color: var(--bone-dim); }
.regime-page .purses { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
.regime-page .purse { padding: 8px 12px; border: 1px solid var(--bone-faint); }
.regime-page .purse small { display: block; font-size: 12px; color: var(--bone-dim); }
.regime-page .purse b { font-size: 22px; color: var(--gold); }
.regime-page .tbl { border-collapse: collapse; width: 100%; font-size: 12px; margin-top: 8px; }
.regime-page .tbl th { font-weight: 400; color: var(--bone-dim); text-align: right; padding: 3px 6px; }
.regime-page .tbl td { padding: 4px 6px; border-top: 1px solid var(--bone-faint); text-align: right; }
.regime-page .tbl td:first-child { text-align: left; }
.regime-page .tbl td small { display: block; color: var(--bone-dim); }
.regime-page .note, .regime-page .none { margin: 2px 0; font-size: 12px; color: var(--bone-dim); }
.regime-page .res { min-height: 16px; font-size: 12px; color: var(--bone-dim); margin-top: auto; }
`;
