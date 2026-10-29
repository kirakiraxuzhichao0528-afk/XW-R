// 召见对话页（第一版落地 L9a-11）：照批二样张（RawAssets/UIProto/batch2.html 的 #talk），用户定 B4 甲——像聊天群：头像菱形、名字，一句一行；
// 心声开着时每句下一行他心里的话（手写体）；等大模型时「……」；下面挑对谁说、意图、补一句、说。右边在场的人与他们对王的敬与怨。
// 数据：话题 dialogue（XWWebTopicsDialogue.cpp）。一直订着：主角开了一场新的召见（敕令「召见」）就自己打开；说走指令 Speak。
// 每句的好 / 中 / 坏与改了什么（需求总表 G3）规则侧还没有，先不画。讨价还价卡还是游戏的 Slate 卡。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', ...['Title', 'En', 'Present', 'Respect', 'Resentment', 'To', 'Intent', 'Extra', 'Say', 'SayEn', 'Left', 'Waiting', 'Closed', 'VoiceHint'].map(k => 'Web.Talk.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountTalk(root) {
  const page = document.createElement('section');
  page.className = 'talk-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { open: false }, seen = -1, result = '', busy = false, to = '', intent = 'Persuade', extra = '';

  function render() {
    if (page.hidden) return;
    if (!data.open) {
      page.innerHTML = `<header class="phead glass"><button class="back">${ico('hand')}</button><span><h1>${esc(t('Web.Talk.Title'))}</h1></span></header><p class="none center">${esc(t('Web.Talk.Closed'))}</p>`;
      page.querySelector('.back').onclick = () => show(false);
      reportRects();
      return;
    }
    const guests = data.guests || [];
    if (!guests.some(g => g.h === to)) to = guests[0]?.h || '';
    const left = Math.max(0, (data.rounds || 0) - (data.spoken || 0));
    const msgs = (data.lines || []).map(l => l.me
      ? `<div class="msg me"><div><div class="who">${esc(l.name)}</div><div class="bub">${esc(l.said)}</div></div><span class="dia me"><b>${esc((l.name || '?')[0])}</b></span></div>`
      : `<div class="msg"><span class="dia"><b>${esc((l.name || '?')[0])}</b></span><div><div class="who"><b>${esc(l.name)}</b></div><div class="bub">${esc(l.said)}${l.inner ? `<span class="inner">${esc(l.inner)}</span>` : ''}</div></div></div>`).join('')
      + (data.waiting ? `<div class="msg"><span class="dia"><b>${esc(data.waiting[0])}</b></span><div><div class="who"><b>${esc(data.waiting)}</b></div><div class="bub"><span class="typing"><i></i><i></i><i></i></span> <small>${esc(t('Web.Talk.Waiting'))}</small></div></div></div>` : '');
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('conversation')}</span><span><h1>${esc(t('Web.Talk.Title'))}</h1><span class="en">${esc(t('Web.Talk.En'))}</span></span><span class="ghost">AUDIENCE</span><span class="grow"></span>
        <span class="chip">${ico('hourglass')}${esc(t('Web.Talk.Left', { Count: left }))}</span>${data.voice ? `<span class="chip">${ico('voice')}${esc(t('Web.Talk.VoiceHint'))}</span>` : ''}</header>
      <div class="chat glass cut-br"><div class="msgs">${msgs}</div>
        <div class="compose">
          <div class="row"><span class="lbl">${esc(t('Web.Talk.To'))}</span><span class="tg">${guests.map(g => `<button aria-pressed="${g.h === to}" data-to="${g.h}">${esc(g.name)}</button>`).join('')}</span></div>
          <div class="row"><span class="lbl">${esc(t('Web.Talk.Intent'))}</span><span class="tg">${(data.intents || []).map(i => `<button aria-pressed="${i.id === intent}" data-intent="${i.id}">${esc(i.name)}</button>`).join('')}</span></div>
          <div class="row"><input id="talkExtra" maxlength="80" placeholder="${esc(t('Web.Talk.Extra'))}" value="${esc(extra)}">
            <button class="jb red" id="say" ${left > 0 && !data.waiting && to ? '' : 'disabled'}><span class="jd">${ico('bubble')}</span><span class="jt"><b>${esc(t('Web.Talk.Say'))}</b><small>${esc(t('Web.Talk.SayEn'))}</small></span></button></div>
          <small class="res">${esc(result)}</small></div></div>
      <aside class="tside glass cut-br">${sec('people', t('Web.Talk.Present'), 'PRESENT')}${guests.map(g => `<div class="g"><span class="dia"><b>${esc((g.name || '?')[0])}</b></span><span><b>${esc(g.name)}</b><small>${esc(t('Web.Talk.Respect'))} ${Math.round(g.respect)} · ${esc(t('Web.Talk.Resentment'))} ${Math.round(g.resentment)}</small></span></div>`).join('')}</aside>`;
    const box = page.querySelector('.msgs'); box.scrollTop = box.scrollHeight;
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-to]').forEach(b => b.onclick = () => { to = b.dataset.to; render(); });
    page.querySelectorAll('[data-intent]').forEach(b => b.onclick = () => { intent = b.dataset.intent; render(); });
    const inp = page.querySelector('#talkExtra'); inp.oninput = () => { extra = inp.value; };
    page.querySelector('#say').onclick = say;
    reportRects();
  }

  async function say() {
    if (busy || !data.open) return;
    busy = true;
    const c = { Verb: 'Speak', Slot: data.id, Target: to, Id: intent };
    if (extra.trim()) c.Reason = extra.trim();
    const r = await command(c);
    busy = false;
    result = r.ok ? '' : (r.text || r.code || '');
    if (r.ok) extra = '';
    render();
  }

  function onKey(e) {
    if (page.hidden) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); return; }
    if (e.target.closest && e.target.closest('input,textarea')) { e.stopPropagation(); }   // 打字时别把键交给游戏
  }

  async function show(on) {
    if (on === !page.hidden) return;
    if (on) { await needText(KEYS); addEventListener('keydown', onKey, true); } else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'talk'; else delete document.body.dataset.page;
    action('page', on ? 'talk' : '');
    result = '';
    if (on) render(); else reportRects();
  }

  // 一直订着：开了一场新的召见就自己打开
  ready.then(() => subscribe('dialogue', d => {
    data = d || { open: false };
    if (data.open && data.id !== seen && (isGame() || location.hash === '#talk')) { seen = data.id; show(true); return; }   // 预览里只在 #talk 时自己开
    render();
  }));
  onOpen('talk', show);
  return { show };
}

const CSS = `
.talk-page { position: absolute; inset: 0; display: grid; grid-template-columns: minmax(0,1fr) 340px; gap: 16px; padding: 92px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.5); animation: tkIn .3s ease; }
@keyframes tkIn { from { opacity: 0; transform: scale(.985); } to { opacity: 1; transform: none; } }
.talk-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.talk-page .phead .grow { flex: 1; }
.talk-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.talk-page .phead .chip { position: relative; display: inline-flex; align-items: center; gap: 6px; font-size: 13px; }
.talk-page .phead .chip .ico { color: var(--gold); }
.talk-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.talk-page .chat { display: flex; flex-direction: column; min-width: 0; min-height: 0; padding: 16px 22px; }
.talk-page .msgs { flex: 1; min-height: 0; overflow: auto; display: flex; flex-direction: column; gap: 12px; padding-right: 6px; }
.talk-page .msg { display: grid; grid-template-columns: 48px minmax(0,1fr); gap: 10px; max-width: 860px; }
.talk-page .msg.me { margin-left: auto; grid-template-columns: minmax(0,1fr) 48px; }
.talk-page .who { font-size: 12px; color: var(--bone-dim); margin-bottom: 2px; }
.talk-page .msg.me .who { text-align: right; }
.talk-page .who b { font-family: var(--f-display); color: var(--bone); font-size: 14px; }
.talk-page .bub { padding: 10px 14px; background: rgba(239,228,204,.08); border: 1px solid var(--bone-faint); font-size: 15px; line-height: 1.6; }
.talk-page .msg.me .bub { background: rgba(215,38,58,.14); border-color: rgba(215,38,58,.45); }
.talk-page .bub .inner { display: block; margin-top: 6px; padding-top: 6px; border-top: 1px dashed rgba(191,243,231,.3); font-family: var(--f-hand); font-size: 16px; color: #bff3e7; }
.talk-page .bub small { font-size: 12px; color: var(--bone-dim); }
.talk-page .dia { width: 34px; height: 34px; margin: 6px; transform: rotate(45deg); border: 1px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; }
.talk-page .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-weight: 900; font-size: 14px; color: var(--gold); }
.talk-page .dia.me { border-color: var(--crimson); } .talk-page .dia.me b { color: var(--rose); }
.talk-page .typing { display: inline-flex; gap: 4px; }
.talk-page .typing i { width: 6px; height: 6px; border-radius: 50%; background: var(--bone-dim); animation: ty 1.2s infinite; }
.talk-page .typing i:nth-child(2) { animation-delay: .2s; } .talk-page .typing i:nth-child(3) { animation-delay: .4s; }
@keyframes ty { 0%,60%,100% { opacity: .25; } 30% { opacity: 1; } }
.talk-page .compose { display: flex; flex-direction: column; gap: 8px; padding-top: 12px; border-top: 1px solid var(--bone-faint); }
.talk-page .row { display: flex; align-items: center; gap: 10px; }
.talk-page .lbl { width: 56px; font-size: 12px; color: var(--bone-dim); }
.talk-page .tg { display: flex; gap: 6px; flex-wrap: wrap; }
.talk-page .tg button { display: inline-flex; align-items: center; gap: 6px; height: 28px; padding: 0 10px; background: transparent; border: 1px solid var(--bone-faint); font-size: 12px; cursor: pointer; color: var(--bone); }
.talk-page .tg button::before { content: ""; width: 6px; height: 6px; transform: rotate(45deg); border: 1px solid currentColor; }
.talk-page .tg button[aria-pressed="true"] { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.talk-page .tg button[aria-pressed="true"]::before { background: var(--gold); }
.talk-page input { flex: 1; height: 36px; padding: 0 10px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-faint); color: var(--bone); font: inherit; font-size: 13px; }
.talk-page .tside { padding: 12px 16px; overflow: auto; }
.talk-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 4px 0 6px; }
.talk-page .sec > .ico { color: var(--gold); align-self: center; }
.talk-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.talk-page .g { display: flex; gap: 8px; align-items: center; padding: 6px 0; border-top: 1px solid var(--bone-faint); }
.talk-page .g b { font-family: var(--f-display); font-size: 15px; display: block; }
.talk-page .g small { font-size: 12px; color: var(--bone-dim); }
.talk-page .res { min-height: 14px; font-size: 12px; color: var(--rose); }
.talk-page .none { color: var(--bone-dim); font-size: 14px; }
.talk-page .center { grid-column: 1 / -1; text-align: center; margin-top: 120px; }
`;
