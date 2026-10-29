// 神谕全屏页（第一版落地 L9a-5）：照批一样张（RawAssets/UIProto/batch1.html 的 #oracle）与闪卡样张（holo.html）——
// 神的开头语；摆着待挑的三条是大阿卡纳闪卡（WebGL，开不了就用网页画的牌）；下面手上的主线、支线与献上。
// 数据：话题 oracle（XWWebTopicsOracle.cpp）。下令走指令：领受 ChooseOracle（Slot；支线 −1 = 都不接）、献上 Sacrifice（Item / Target）、
// 办神谕 IssueEdict PursueOracle（Actor 队长、People 队员）、欺瞒 IssueEdict DeceiveOracle（Flag：false 拖着、true 谎报完成）。
// 假神谕：网页不知道真假，心声开着时游戏才推那句心声与 tell（这张在心声下露馅）。
// 办成的结算牌（碎瓶，DevDocs/3-Art/UI/碎瓶结算.md）要规则侧给结构化的抽奖结果，还没有：现在办成只进世界动向。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';
import { ARCANA } from '../arcana.mjs';
import { createHolo } from '../holo.mjs';

const SUITS = ['Wands', 'Cups', 'Swords', 'Pentacles'];
const KEYS = ['CourtNav.Oracle', 'Web.Memo.Close', ...SUITS.map(s => 'Web.Tarot.' + s),
  ...['En', 'MustChoose', 'SideChoose', 'Skip', 'Chosen', 'None', 'Main', 'Side', 'MainEn', 'SideEn', 'Tier', 'Due', 'Goal', 'Suits', 'TierN', 'DueTurns', 'Progress',
    'Pips', 'Pursue', 'Leader', 'Members', 'Send', 'Busy', 'NoErrand', 'Squad', 'Drag', 'Lie', 'Dragging', 'Lied', 'DeceitNote', 'LieMark', 'Offer', 'OfferEn',
    'OfferNone', 'OfferNote', 'Laugh', 'Chaos', 'Dual', 'Cancel', 'NoTeam', 'Voice'].map(k => 'Web.Oracle.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const ROMAN = n => n === 0 ? '0' : ['', 'I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII', 'IX', 'X', 'XI', 'XII', 'XIII', 'XIV', 'XV', 'XVI', 'XVII', 'XVIII', 'XIX', 'XX', 'XXI'][n] || String(n);
const arcSvg = (id, cls = '') => `<svg class="asvg ${cls}" viewBox="0 0 512 512" aria-hidden="true"><path fill="currentColor" d="${ARCANA[id] || ''}"/></svg>`;
const num = v => Math.round(v * 10) / 10;

export function mountOracle(root) {
  const page = document.createElement('section');
  page.className = 'oracle-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  const body = document.createElement('div');   // 内容区：每次重画只换它，闪卡画布挂在 page 上不动
  body.className = 'obody';
  page.appendChild(body);
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = {}, unsub = [], result = '', busy = false, holo = null, holoKey = '';
  let held = null;                  // 刚领受的那一组：多摆 1.6 秒演完特效再换
  const team = { open: false, leader: '', members: new Set() };

  // 牌面数据（闪卡和网页画的牌共用）
  const cardText = c => ({
    arcana: c.arcana, number: c.number ?? 0, arcanaName: c.arcanaName, name: c.name, words: c.words + (c.second ? ' / ' + c.second.words : ''),
    tierText: t('Web.Oracle.TierN', { Tier: c.tier }), dueText: t('Web.Oracle.DueTurns', { Turns: c.turnsLeft }), goalText: String(num(c.goal)),
    suits: c.suits || [], inner: c.inner, tell: c.tell
  });

  function tarotHtml(c, i, pickIdx) {
    const o = cardText(c);
    return `<button class="tarot ${pickIdx === i ? 'pick' : ''}" data-slot="${c.slot}" data-i="${i}"><span class="face">
      <span class="num">${ROMAN(o.number)}</span>${arcSvg(o.arcana, 'emb')}<span class="an">${esc(o.arcanaName)}</span><span class="pos">${esc((o.arcana || '').replace(/([a-z])([A-Z])/g, '$1 $2').toUpperCase())}</span>
      <h3>${esc(o.name)}</h3><span class="words">「${esc(o.words)}」</span>${o.inner ? `<span class="tin ${o.tell ? 'tell' : ''}">${esc(o.inner)}</span>` : ''}
      <dl><dt>${esc(t('Web.Oracle.Tier'))}</dt><dd>${esc(o.tierText)}</dd><dt>${esc(t('Web.Oracle.Due'))}</dt><dd>${esc(o.dueText)}</dd>
      <dt>${esc(t('Web.Oracle.Goal'))}</dt><dd>${esc(o.goalText)}</dd><dt>${esc(t('Web.Oracle.Suits'))}</dt><dd>${esc(o.suits.map(s => t('Web.Tarot.' + s)).join(' · ') || '—')}</dd></dl></span></button>`;
  }

  function handHtml(c, line) {
    if (!c) return '';
    const p = Math.round(Math.min(1, c.progress) * 100);
    const isMain = line === 'Main';
    const er = c.errand;
    let act = '';
    if (isMain) {
      if (er) act = `<small>${esc(t('Web.Oracle.Squad', { Leader: er.leader, Count: er.members + 1, Exposed: er.exposures }))}</small>`;
      else act = `<button data-team>${ico('foot')}${esc(t('Web.Oracle.Pursue'))}</button><small>${esc(t('Web.Oracle.NoErrand'))}</small>`;
      const dg = data.drag || {}, lc = data.lieCheck || {};
      if (c.deceit === 1) act += `<small class="warn">${esc(t('Web.Oracle.Dragging'))}</small>`;
      else act += `<button data-deceive="0" ${dg.ok ? '' : `disabled title="${esc(dg.why)}"`}>${ico('hourglass')}${esc(t('Web.Oracle.Drag'))}</button>`;
      act += `<button data-deceive="1" ${lc.ok ? '' : `disabled title="${esc(lc.why)}"`}>${ico('masks')}${esc(t('Web.Oracle.Lie'))}</button>`;
      if (!lc.ok && lc.why) act += `<small class="warn">${esc(lc.why)}</small>`;   // CEF 里悬停提示不一定出来：不能下的原因直接写
    }
    else if (er) act = `<small>${esc(t('Web.Oracle.Squad', { Leader: er.leader, Count: er.members + 1, Exposed: er.exposures }))}</small>`;
    const teamHtml = isMain && team.open && !er ? teamPicker() : '';
    return `<div class="hcard glass cut-br ${isMain ? 'main' : ''}"><span class="hart">${arcSvg(c.arcana)}</span>
      <div class="row"><span class="en">${esc(t(isMain ? 'Web.Oracle.MainEn' : 'Web.Oracle.SideEn'))}</span><span class="dim">${esc(t(isMain ? 'Web.Oracle.Main' : 'Web.Oracle.Side'))} · ${esc(c.god)}</span></div>
      <b>${esc(c.arcanaName)} · ${esc(c.name)}</b>
      <p class="words">「${esc(c.words)}」</p>${c.second ? `<p class="words">${esc(t('Web.Oracle.Dual', { God: c.second.god }))}「${esc(c.second.words)}」</p>` : ''}
      ${c.inner ? `<p class="tin ${c.tell ? 'tell' : ''}">${esc(c.inner)}</p>` : ''}
      <div class="row"><span>${esc(t('Web.Oracle.Progress', { Pct: p }))}</span><span>${esc(t('Web.Oracle.DueTurns', { Turns: c.turnsLeft }))} · T${c.deadline}</span></div>
      <div class="segbar"><i style="width:${p}%"></i></div>
      <div class="row"><span class="dim">${esc(t('Web.Oracle.Goal'))} ${num(c.goal)}</span><span class="pips">${(c.suits || []).map(s => `<i class="suit">${ico(SUIT_ICON[s])}</i>`).join('')}${esc(t('Web.Oracle.Pips', { Pips: num(c.pips), Need: num(c.pipsNeed) }))}</span></div>
      ${act ? `<div class="dec">${act}</div>` : ''}${isMain && !er ? `<small class="note">${esc(t('Web.Oracle.DeceitNote'))}</small>` : ''}${teamHtml}</div>`;
  }

  function teamPicker() {
    const list = (data.team || []).slice().sort((a, b) => a.busy - b.busy);
    if (!list.length) return `<p class="none">${esc(t('Web.Oracle.NoTeam'))}</p>`;
    const chip = (x, role) => {
      const on = role === 'leader' ? team.leader === x.h : team.members.has(x.h);
      const dis = x.busy || (role === 'member' && team.leader === x.h);
      return `<button data-${role}="${x.h}" aria-pressed="${on}" ${dis ? 'disabled' : ''} title="${x.busy ? esc(t('Web.Oracle.Busy')) : ''}">${esc(x.name)}</button>`;
    };
    return `<div class="team"><div class="sec"><b>${esc(t('Web.Oracle.Leader'))}</b><span class="dots"></span></div><div class="tg">${list.map(x => chip(x, 'leader')).join('')}</div>
      <div class="sec"><b>${esc(t('Web.Oracle.Members'))}</b><span class="dots"></span></div><div class="tg">${list.map(x => chip(x, 'member')).join('')}</div>
      <div class="dec"><button class="go" data-send ${team.leader ? '' : 'disabled'}>${ico('foot')}${esc(t('Web.Oracle.Send'))}</button><button data-team>${esc(t('Web.Oracle.Cancel'))}</button></div></div>`;
  }

  function offerHtml() {
    const list = data.offers || [];
    const rows = list.slice(0, 8).map(o => `<div class="orow">${ico(o.kind === 'item' ? 'chalice' : 'person')}<span>${esc(o.name)}</span>
      <button data-offer="${o.kind}|${o.h}" ${o.ok ? '' : `disabled title="${esc(o.why)}"`}>${ico('candle')}${esc(t('Web.Oracle.Offer'))}</button></div>`).join('');
    return `<div class="hcard glass cut-br offer"><span class="hart">${ico('chalice')}</span>
      <div class="row"><span class="en">${esc(t('Web.Oracle.OfferEn'))}</span><span class="dim">${esc(t('Web.Oracle.Offer'))}</span></div>
      ${rows || `<p class="none">${esc(t('Web.Oracle.OfferNone'))}</p>`}<small class="note">${esc(t('Web.Oracle.OfferNote'))}</small></div>`;
  }

  function render() {
    const ch = held ? held.choosing : data.choosing;
    const pickIdx = held ? held.i : -1;
    const chip = ch ? `<span class="chip ${ch.line === 'Main' ? 'hot' : ''}">${esc(t(ch.line === 'Main' ? 'Web.Oracle.MustChoose' : 'Web.Oracle.SideChoose', { Turns: ch.left }))}</span>` : '';
    const cards = ch ? ch.cards.map((c, i) => tarotHtml(c, i, pickIdx)).join('') : '';
    body.classList.toggle('idle', !ch);
    body.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('cards')}</span><span><h1>${esc(t('CourtNav.Oracle'))}</h1><span class="en">${esc(t('Web.Oracle.En'))}</span></span>
        <span class="ghost">ORACLE</span><span class="grow"></span>${chip}</header>
      <p class="ospeak"><small>${esc(data.god || '')}${data.path ? ' · ' + esc(String(data.path).replace(/^Path\./, '').toUpperCase()) : ''}</small>${esc(data.opener || '')}</p>
      ${ch ? `<div class="ocards ${pickIdx >= 0 ? 'chosen' : ''}">${cards}</div>${ch.line === 'Side' && pickIdx < 0 ? `<div class="dec center"><button data-skip>${ico('hand')}${esc(t('Web.Oracle.Skip'))}</button></div>` : ''}`
        : !data.main ? `<p class="none center">${esc(t('Web.Oracle.None', { Turn: data.next ?? '?' }))}</p>` : ''}
      ${data.lie ? `<p class="liemark">${ico('masks')}${esc(t('Web.Oracle.LieMark', { Name: data.lie.name, Turn: data.lie.until }))}</p>` : ''}
      <div class="ohand">${handHtml(data.main, 'Main')}${handHtml(data.side, 'Side')}${offerHtml()}</div>
      <small class="res">${esc(result)}</small>`;
    wire();
    syncHolo(ch, pickIdx);
    reportRects();
  }

  // 闪卡：牌组一变（换了一组、心声露馅变了）就重画贴图；挑中的那张亮、别的变暗
  function syncHolo(ch, pickIdx) {
    const slots = [...page.querySelectorAll('.tarot')];
    const key = ch ? JSON.stringify(ch.cards.map(c => [c.slot, c.name, c.words, c.turnsLeft, c.inner, c.tell])) : '';
    if (!key) { if (holo) { holo.dispose(); holo = null; } holoKey = ''; return; }
    if (!holo) { holo = createHolo(page); holoKey = ''; }
    if (!holo) return;                             // 开不了 WebGL：网页画的牌照旧
    if (key !== holoKey) { holoKey = key; holo.setCards(ch.cards.map((c, i) => ({ el: slots[i], card: cardText(c) }))); }
    else holo.reattach(slots);
    ch.cards.forEach((c, i) => holo.state(i, { dim: pickIdx >= 0 && i !== pickIdx ? 1 : 0, sel: i === pickIdx ? 1 : 0, tell: c.tell }));
    holo.voice(!!data.voice);
  }

  function wire() {
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('.tarot').forEach(b => b.onclick = async () => {
      const ch = data.choosing;
      if (!ch || busy || held) return;
      const i = +b.dataset.i;
      busy = true;
      const r = await command({ Verb: 'ChooseOracle', Slot: +b.dataset.slot });
      busy = false;
      result = r.ok ? t('Web.Oracle.Chosen', { Name: ch.cards[i].name }) : (r.text || r.code);
      if (r.ok) {
        held = { choosing: ch, i };
        holo && holo.pick(i, ch.cards[i].tell);
        setTimeout(() => { held = null; render(); }, 1600);
      }
      render();
    });
    const skip = page.querySelector('[data-skip]');
    if (skip) skip.onclick = () => run({ Verb: 'ChooseOracle', Slot: -1 });
    page.querySelectorAll('[data-team]').forEach(b => b.onclick = () => { team.open = !team.open; render(); });
    page.querySelectorAll('[data-leader]').forEach(b => b.onclick = () => { team.leader = b.dataset.leader; team.members.delete(team.leader); render(); });
    page.querySelectorAll('[data-member]').forEach(b => b.onclick = () => { const h = b.dataset.member; team.members.has(h) ? team.members.delete(h) : team.members.add(h); render(); });
    const send = page.querySelector('[data-send]');
    if (send) send.onclick = async () => { if (await run({ Verb: 'IssueEdict', Id: 'PursueOracle', Actor: team.leader, People: [...team.members] })) { team.open = false; team.leader = ''; team.members.clear(); render(); } };
    page.querySelectorAll('[data-deceive]').forEach(b => b.onclick = () => run({ Verb: 'IssueEdict', Id: 'DeceiveOracle', Flag: b.dataset.deceive === '1' }));
    page.querySelectorAll('[data-offer]').forEach(b => b.onclick = () => { const [kind, h] = b.dataset.offer.split('|'); run(kind === 'item' ? { Verb: 'Sacrifice', Item: h } : { Verb: 'Sacrifice', Target: h }); });
  }

  async function run(c) {
    if (busy) return false;
    busy = true;
    const r = await command(c);
    busy = false;
    result = r.text || r.code || '';
    render();
    return r.ok;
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
      unsub.push(subscribe('oracle', d => { data = d || {}; if (!held) render(); }));
      addEventListener('keydown', onKey, true);
    } else {
      removeEventListener('keydown', onKey, true);
      if (holo) { holo.dispose(); holo = null; holoKey = ''; }
      held = null; result = ''; team.open = false;
    }
    page.hidden = !on;
    if (on) document.body.dataset.page = 'oracle'; else delete document.body.dataset.page;
    action('page', on ? 'oracle' : '');
    if (on) render(); else reportRects();
  }

  onOpen('oracle', show);
  return { show };
}

const SUIT_ICON = { Pentacles: 'pentacle', Cups: 'chalice', Wands: 'staff', Swords: 'swords' };

const CSS = `
.oracle-page { position: absolute; inset: 0; background: rgba(11,7,9,.5); animation: orIn .35s ease; overflow: hidden; }
.oracle-page .obody { position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; gap: 14px; padding: 88px 28px 20px; box-sizing: border-box; }
.oracle-page::before { content: ""; position: absolute; inset: 0; background: radial-gradient(ellipse at 50% 40%, rgba(143,115,230,.22), rgba(11,7,9,0) 62%); pointer-events: none; }
@keyframes orIn { from { opacity: 0; transform: scale(.98); } to { opacity: 1; transform: none; } }
.oracle-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; z-index: 3; }
.oracle-page .phead .grow { flex: 1; }
.oracle-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.oracle-page .phead .chip { position: relative; font-size: 13px; }
.oracle-page .phead .chip.hot { border-color: var(--rose); color: #ffb3bc; }
.oracle-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.oracle-page .ospeak { position: relative; max-width: 900px; margin: 0; text-align: center; font-family: var(--f-display); font-size: 18px; line-height: 1.6; color: #d9ccff; }
.oracle-page .ospeak small { display: block; font-family: var(--f-tech); font-size: 11px; letter-spacing: 4px; color: rgba(201,184,255,.6); }
.oracle-page .ocards { position: relative; display: flex; gap: 28px; }
.oracle-page .tarot { position: relative; width: 264px; height: 422px; padding: 0; border: 0; background: transparent; cursor: pointer; transition: transform .35s cubic-bezier(.2,.8,.2,1), filter .3s, opacity .3s; animation: orDeal .7s cubic-bezier(.2,.8,.2,1) both; }
.oracle-page .tarot:nth-child(2) { animation-delay: .08s; } .oracle-page .tarot:nth-child(3) { animation-delay: .16s; }
@keyframes orDeal { from { opacity: 0; transform: translateY(60px) rotate(-4deg); } to { opacity: 1; transform: none; } }
.oracle-page:not(.holo-on) .tarot:hover { transform: translateY(-10px); }
.oracle-page .tarot .face { position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; padding: 16px 18px; box-sizing: border-box; background: #150d12 url(tex/velvet.jpg) center/420px; background-blend-mode: multiply; border: 1px solid rgba(233,185,73,.7); box-shadow: inset 0 0 0 6px #150d12, inset 0 0 0 7px rgba(233,185,73,.35), 0 20px 50px rgba(0,0,0,.5); text-align: center; color: var(--bone); }
.oracle-page.holo-on .tarot { animation: none; }
.oracle-page.holo-on .tarot .face { opacity: 0; }
.oracle-page .tarot .num { font-family: var(--f-display); font-size: 15px; letter-spacing: 4px; color: var(--gold); }
.oracle-page .tarot .emb { width: 108px; height: 108px; margin: 6px 0 2px; color: var(--gold); }
.oracle-page .tarot .an { font-family: var(--f-display); font-weight: 900; font-size: 16px; letter-spacing: 3px; }
.oracle-page .tarot .pos { font-size: 10px; color: var(--bone-dim); letter-spacing: 2px; }
.oracle-page .tarot h3 { margin: 8px 0 4px; font-family: var(--f-display); font-weight: 900; font-size: 26px; letter-spacing: 6px; }
.oracle-page .tarot .words { font-family: var(--f-display); font-weight: 600; font-size: 14px; line-height: 1.6; }
.oracle-page .tin { margin: 4px 0 0; font-family: var(--f-hand); font-size: 16px; line-height: 1.4; color: #bff3e7; }
.oracle-page .tin.tell { color: #7ff5dc; }
.oracle-page .tarot dl { margin: auto 0 0; width: 100%; display: grid; grid-template-columns: auto 1fr; gap: 3px 12px; font-size: 12px; text-align: left; padding-top: 8px; border-top: 1px solid var(--bone-faint); }
.oracle-page .tarot dt { color: var(--bone-dim); } .oracle-page .tarot dd { margin: 0; text-align: right; }
.oracle-page .ocards.chosen .tarot { opacity: .35; filter: grayscale(.6); }
.oracle-page .ocards.chosen .tarot.pick { opacity: 1; filter: none; }
.oracle-page.holo-on .ocards.chosen .tarot { opacity: 1; filter: none; }
.oracle-page .ohand { position: relative; display: flex; justify-content: center; gap: 14px; width: min(1240px, 100%); margin-top: auto; z-index: 3; }
.oracle-page .obody.idle .ohand { margin: auto 0; }
.oracle-page .hcard { position: relative; flex: 1; min-width: 0; padding: 12px 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 6px; overflow: hidden; }
.oracle-page .hcard.offer { flex: .75; max-width: 440px; }
.oracle-page .hcard .hart { position: absolute; right: -14px; top: -10px; width: 110px; height: 110px; color: rgba(233,185,73,.08); pointer-events: none; }
.oracle-page .hcard .hart svg, .oracle-page .hcard .hart .ico { width: 100%; height: 100%; }
.oracle-page .hcard .row { display: flex; justify-content: space-between; gap: 12px; font-size: 13px; }
.oracle-page .hcard .dim { color: var(--bone-dim); }
.oracle-page .hcard b { font-family: var(--f-display); font-size: 17px; letter-spacing: 1px; }
.oracle-page .hcard .words { margin: 0; font-family: var(--f-display); font-size: 13px; line-height: 1.5; color: var(--bone); }
.oracle-page .hcard .en { font-size: 10px; letter-spacing: 3px; }
.oracle-page .pips { display: inline-flex; align-items: center; gap: 4px; color: #c9b8ff; }
.oracle-page .pips .suit { font-size: 14px; color: var(--gold); }
.oracle-page .segbar { position: relative; height: 6px; background: rgba(239,228,204,.12); overflow: hidden; }
.oracle-page .segbar i { display: block; height: 100%; background: linear-gradient(90deg, var(--violet), #c9b8ff); }
.oracle-page .segbar::after { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(90deg, transparent 0 9px, rgba(11,7,9,.9) 9px 11px); }
.oracle-page .dec { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
.oracle-page .dec.center { justify-content: center; }
.oracle-page .dec button, .oracle-page .orow button { display: inline-flex; align-items: center; gap: 6px; height: 30px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 12px; cursor: pointer; color: var(--bone); }
.oracle-page .dec button:hover:not(:disabled), .oracle-page .orow button:hover:not(:disabled) { background: rgba(239,228,204,.1); }
.oracle-page .dec button:disabled, .oracle-page .orow button:disabled { opacity: .45; cursor: not-allowed; }
.oracle-page .dec button .ico, .oracle-page .orow button .ico { font-size: 14px; color: var(--gold); }
.oracle-page .dec button.go { border-color: var(--gold); color: var(--gold); }
.oracle-page .dec small, .oracle-page .note { font-size: 12px; color: var(--bone-dim); }
.oracle-page .warn { color: var(--rose) !important; }
.oracle-page .orow { display: flex; align-items: center; gap: 8px; padding: 4px 0; border-top: 1px solid var(--bone-faint); font-size: 13px; }
.oracle-page .orow > .ico { font-size: 18px; color: var(--bone-dim); }
.oracle-page .orow span { flex: 1; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.oracle-page .team { display: flex; flex-direction: column; gap: 6px; padding-top: 6px; border-top: 1px solid var(--bone-faint); }
.oracle-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 13px; }
.oracle-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.oracle-page .tg { display: flex; gap: 6px; flex-wrap: wrap; max-height: 74px; overflow: auto; }
.oracle-page .tg button { display: inline-flex; align-items: center; gap: 6px; height: 26px; padding: 0 10px; background: transparent; border: 1px solid var(--bone-faint); font-size: 12px; cursor: pointer; color: var(--bone); }
.oracle-page .tg button::before { content: ""; width: 6px; height: 6px; transform: rotate(45deg); border: 1px solid currentColor; }
.oracle-page .tg button[aria-pressed="true"] { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.oracle-page .tg button[aria-pressed="true"]::before { background: var(--gold); }
.oracle-page .tg button:disabled { opacity: .4; cursor: not-allowed; }
.oracle-page .none { color: var(--bone-dim); font-size: 13px; margin: 0; }
.oracle-page .center { text-align: center; }
.oracle-page .liemark { display: flex; align-items: center; gap: 8px; margin: 0; font-size: 13px; color: var(--rose); }
.oracle-page .res { position: relative; min-height: 16px; font-size: 12px; color: var(--bone-dim); z-index: 3; }
.oracle-page .asvg { display: block; }
`;
