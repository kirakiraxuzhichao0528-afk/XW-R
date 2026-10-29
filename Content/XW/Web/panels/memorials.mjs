// 奏章全屏页（第一版落地 L9a-3）：照批一样张（RawAssets/UIProto/batch1.html 的 #memo）——左边待批列表、中间纸面奏章（层层上递的一串、
// 说出口的话、朱印、准 / 驳 / 留中带图标与英文副标）、右边心声（开着时并排，打开一本自动「读心声」，免费）。
// 数据读话题 memorials 与 meta；批走指令 Rescript（Approve / Reject / Hold / Read），读心声走指令 ReadInner。
// 游戏那边：所有「打开奏章页」的入口都转到这里（OpenPolicyPanel(3)）；开着时告诉游戏（action page），挡快捷键、主界面收起。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';

const KEYS = ['CourtNav.Memorials', 'Web.Memo.En', 'Web.Memo.Pending', 'Web.Memo.Cost', 'Web.Memo.VoiceOn', 'Web.Memo.VoiceOff', 'Web.Memo.VoiceIdle',
  'Web.Memo.True', 'Web.Memo.False', 'Web.Memo.King', 'Web.Memo.Deadline', 'Web.Memo.Close', 'Web.Btn.ApproveEn', 'Web.Btn.ReadEn', 'Web.Btn.RejectEn', 'Web.Btn.HoldEn',
  'PolicyPanel.MemoApprove', 'PolicyPanel.MemoReject', 'PolicyPanel.MemoHold', 'PolicyPanel.MemoRead', 'PolicyPanel.MemoNone',
  'PolicyPanel.MemoUrgent', 'PolicyPanel.MemoSecret', 'PolicyPanel.MemoHeld', 'PolicyPanel.MemoDelegated'];
const FORM_ICON = { Report: 'letter', Request: 'bell', Proposal: 'book', Impeach: 'gavel', Petition: 'hands', Memo: 'scroll', Confession: 'candle' };
const MARK = { urgent: 'var(--crimson)', secret: 'var(--violet)', normal: 'var(--gold)' };
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountMemorials(root) {
  const page = document.createElement('section');
  page.className = 'memo-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { list: [] }, meta = { voice: false }, cur = -1, unsub = [], typer = 0, lastTyped = '', result = '', busy = false;
  const readAsked = new Set();

  const kind = m => m.secret ? 'secret' : m.urgent ? 'urgent' : 'normal';
  const current = () => data.list.find(m => m.id === cur) || data.list[0];

  function verdictButton(v, label, en, icon, ok, why, red) {
    return `<button class="jb ${red ? 'red' : 'blk'}" data-v="${v}" ${ok ? '' : 'disabled'} title="${esc(why)}"><span class="jd">${ico(icon)}</span><span class="jt"><b>${esc(t(label))}</b><small>${esc(t(en))}</small></span></button>`;
  }

  function render() {
    const m = current();
    if (m && !readAsked.has(m.id) && meta.voice && !m.innerRead) { readAsked.add(m.id); command({ Verb: 'ReadInner', Slot: m.id }); }   // 打开一本、心声开着：免费读心声
    const list = data.list.map(x => `<button class="mrow ${m && x.id === m.id ? 'cur' : ''}" data-id="${x.id}">
        <span class="mk" style="background:${MARK[kind(x)]}"></span>${ico(FORM_ICON[x.formId] || 'scroll')}
        <span class="tx"><b>${esc(x.form)} · ${esc(x.author)}</b><small>${x.urgent ? `<em class="u">${esc(t('PolicyPanel.MemoUrgent'))}</em>` : ''}${x.secret ? `<em class="s">${esc(t('PolicyPanel.MemoSecret'))}</em>` : ''}${x.held ? esc(t('PolicyPanel.MemoHeld')) : ''}${x.delegate ? esc(t('PolicyPanel.MemoDelegated', { Name: x.delegate })) : ''}</small></span>
        <span class="st num">T${String(x.turn).padStart(2, '0')}</span></button>`).join('');
    const paper = m ? `
      <div class="ptop"><span class="k">${esc(m.form)}</span>${m.urgent ? `<span class="u">${esc(t('PolicyPanel.MemoUrgent'))}</span>` : ''}${m.secret ? `<span class="s">${esc(t('PolicyPanel.MemoSecret'))}</span>` : ''}
        <span class="ln"></span>${m.deadline ? `<span>${esc(t('Web.Memo.Deadline', { Turn: m.deadline }))}</span>` : ''}<span class="num">TURN ${String(m.turn).padStart(2, '0')}</span></div>
      <h2>${esc(m.form)} · ${esc(m.author)}</h2>
      <div class="chain">${[...((m.chain && m.chain.length) ? m.chain : [m.author]), `<b>${esc(t('Web.Memo.King'))}</b>`].map((n, i, a) => i < a.length - 1 ? esc(n) : n).join(' <span aria-hidden="true">→</span> ')}</div>
      <div class="body">${String(m.said).split(/(?<=[。！？])/).filter(Boolean).map(p => `<p>${esc(p)}</p>`).join('')}</div>
      <div class="seal" hidden></div>
      <div class="jury">${m.readOnly
        ? verdictButton('Read', 'PolicyPanel.MemoRead', 'Web.Btn.ReadEn', 'book', m.canApprove, m.why, true)
        : verdictButton('Approve', 'PolicyPanel.MemoApprove', 'Web.Btn.ApproveEn', 'waxseal', m.canApprove, m.why, true)
          + verdictButton('Reject', 'PolicyPanel.MemoReject', 'Web.Btn.RejectEn', 'hand', m.canReject, m.whyReject, false)}
        ${verdictButton('Hold', 'PolicyPanel.MemoHold', 'Web.Btn.HoldEn', 'hourglass', m.canHold, m.whyHold, false)}
        <small class="res">${esc(result)}</small></div>` : `<p class="empty">${esc(t('PolicyPanel.MemoNone'))}</p>`;
    const inner = m && meta.voice ? `
        <div class="who"><span class="dia"><b>${esc((m.author || '?')[0])}</b></span><span><b>${esc(m.author)}</b><small>${esc(m.form)}</small></span></div>
        <p class="hand"></p>${m.truth ? `<span class="verdict ${m.truth === 'true' ? 'ok' : 'bad'}">${esc(t(m.truth === 'true' ? 'Web.Memo.True' : 'Web.Memo.False'))}</span>` : ''}`
      : `<p class="idle">${esc(t('Web.Memo.VoiceIdle'))}</p>`;

    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('scroll')}</span><span><h1>${esc(t('CourtNav.Memorials'))}</h1><span class="en">${esc(t('Web.Memo.En'))}</span></span>
        <span class="ghost">MEMORIALS</span><span class="grow"></span>
        ${m ? `<span class="cost">${esc(t('Web.Memo.Cost', { Energy: m.energy }))}</span>` : ''}</header>
      <aside class="mlist glass cut-br"><div class="sec"><b>${esc(t('Web.Memo.Pending'))}</b><span class="en">${data.list.length} PENDING</span><span class="dots"></span></div>${list}</aside>
      <article class="paper">${paper}</article>
      <aside class="inner">
        <button class="vbtn ${meta.voice ? 'on' : ''}">${ico('voice')}<span><b>${esc(t(meta.voice ? 'Web.Memo.VoiceOn' : 'Web.Memo.VoiceOff'))}</b><span class="en">INNER VOICE · V</span></span></button>
        <div class="ipanel glass">${inner}</div></aside>`;

    page.querySelector('.back').onclick = () => show(false);
    page.querySelector('.vbtn').onclick = () => action('voice');
    page.querySelectorAll('.mrow').forEach(b => b.onclick = () => { cur = +b.dataset.id; result = ''; render(); });
    page.querySelectorAll('.jb[data-v]').forEach(b => b.onclick = () => judge(m, b.dataset.v));
    typeInner(m);
    reportRects();
  }

  function typeInner(m) {
    clearInterval(typer);
    const el = page.querySelector('.hand');
    if (!el || !m) return;
    const txt = m.inner ? '「' + m.inner + '」' : '……';
    if (txt === lastTyped || matchMedia('(prefers-reduced-motion: reduce)').matches) { el.textContent = txt; lastTyped = txt; return; }
    lastTyped = txt;
    let n = 0;
    typer = setInterval(() => { n++; el.innerHTML = esc(txt.slice(0, n)) + '<span class="cur"></span>'; if (n >= txt.length) { clearInterval(typer); el.textContent = txt; } }, 45);
  }

  async function judge(m, v) {
    if (!m || busy) return;
    busy = true;
    const label = { Approve: 'PolicyPanel.MemoApprove', Reject: 'PolicyPanel.MemoReject', Hold: 'PolicyPanel.MemoHold', Read: 'PolicyPanel.MemoRead' }[v];
    const r = await command({ Verb: 'Rescript', Slot: m.id, Id: v });
    busy = false;
    result = r.text || r.code;
    if (r.ok) {
      const seal = page.querySelector('.seal');
      if (seal) { seal.textContent = t(label).slice(0, 1); seal.hidden = false; seal.classList.remove('go'); void seal.offsetWidth; seal.classList.add('go'); }
      const next = data.list.find(x => x.id !== m.id);
      setTimeout(() => { cur = next ? next.id : -1; result = ''; render(); }, 900);
    } else render();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
    else if (e.key === 'v' || e.key === 'V') { e.preventDefault(); e.stopPropagation(); action('voice'); }
  }

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('meta', d => { meta = d; render(); }));
      unsub.push(subscribe('memorials', d => { data = d; if (!data.list.some(x => x.id === cur)) { cur = data.list.length ? data.list[0].id : -1; } render(); }));
      addEventListener('keydown', onKey, true);
    } else {
      removeEventListener('keydown', onKey, true);
      clearInterval(typer);
    }
    page.hidden = !on;
    if (on) document.body.dataset.page = 'memorials'; else delete document.body.dataset.page;   // 整页开着时主界面收起（style.css）
    action('page', on ? 'memorials' : '');
    if (on) render(); else reportRects();
  }

  onOpen('memorials', show);
  return { show };
}

const CSS = `
.memo-page { position: absolute; inset: 0; display: flex; gap: 24px; padding: 96px 28px 28px; box-sizing: border-box; background: rgba(11,7,9,.45); animation: memoIn .35s ease; }
@keyframes memoIn { from { opacity: 0; transform: scale(.98); } to { opacity: 1; transform: none; } }
.memo-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.memo-page .phead .grow { flex: 1; }
.memo-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.memo-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.memo-page .back:hover { background: rgba(239,228,204,.12); }
.memo-page .cost { position: relative; font-size: 13px; color: var(--bone-dim); }

.memo-page .mlist { width: 360px; flex: none; display: flex; flex-direction: column; overflow: auto; padding-bottom: 12px; }
.memo-page .mlist .sec { padding: 16px 18px 8px; }
.memo-page .mlist .sec b { font-family: var(--f-display); font-size: 16px; }
.memo-page .mrow { display: grid; grid-template-columns: 4px 24px minmax(0,1fr) auto; gap: 12px; align-items: center; padding: 12px 18px; border: 0; background: transparent; text-align: left; cursor: pointer; transition: background .15s; }
.memo-page .mrow:hover { background: rgba(239,228,204,.08); }
.memo-page .mrow.cur { background: rgba(239,228,204,.14); }
.memo-page .mrow .mk { align-self: stretch; }
.memo-page .mrow > .ico { font-size: 22px; color: var(--bone-dim); }
.memo-page .mrow.cur > .ico { color: var(--gold); }
.memo-page .mrow .tx { display: flex; flex-direction: column; min-width: 0; }
.memo-page .mrow b { font-family: var(--f-display); font-weight: 600; font-size: 15px; }
.memo-page .mrow small { font-size: 12px; color: var(--bone-dim); }
.memo-page .mrow em { font-style: normal; } .memo-page .mrow em.u { color: var(--rose); } .memo-page .mrow em.s { color: #c9b8ff; }
.memo-page .mrow .st { font-size: 11px; color: rgba(239,228,204,.5); }

.memo-page .paper { position: relative; width: 640px; flex: none; box-sizing: border-box; padding: 36px 46px 30px; display: flex; flex-direction: column; color: #2a1d23;
  background: #efe4cc;
  clip-path: polygon(0 6px,8% 0,30% 4px,55% 0,78% 5px,100% 0,99.4% 40%,100% 99%,70% 100%,40% 98.6%,12% 100%,0 99%,.6% 50%); animation: unfold .5s cubic-bezier(.2,.8,.2,1); }
.memo-page .paper::before { content: ""; position: absolute; inset: 0; background: url(tex/plaster.jpg) center/512px, url(tex/linen.jpg) center/420px; opacity: .22; mix-blend-mode: multiply; pointer-events: none; }
@keyframes unfold { from { transform: rotateX(-12deg) translateY(24px); opacity: 0; } to { transform: none; opacity: 1; } }
.memo-page .ptop { position: relative; display: flex; align-items: center; gap: 12px; font-size: 13px; color: #6b5a50; }
.memo-page .ptop .k { padding: 2px 10px; background: #2a1d23; color: #efe4cc; }
.memo-page .ptop .u { color: #a3192b; } .memo-page .ptop .s { color: #5b4a9a; }
.memo-page .ptop .ln { flex: 1; height: 1px; background: rgba(42,29,35,.25); }
.memo-page .paper h2 { position: relative; margin: 20px 0 6px; font-family: var(--f-display); font-weight: 900; font-size: 28px; letter-spacing: 2px; text-wrap: balance; }
.memo-page .chain { position: relative; display: flex; align-items: center; gap: 8px; flex-wrap: wrap; font-size: 13px; color: #6b5a50; }
.memo-page .chain b { color: #a3192b; }
.memo-page .body { position: relative; flex: 1; margin-top: 20px; overflow: auto; font-family: var(--f-display); font-weight: 600; font-size: 18px; line-height: 2; }
.memo-page .body p { margin: 0 0 6px; }
.memo-page .empty { margin: auto; color: #6b5a50; }
.memo-page .jury { position: relative; display: flex; gap: 10px; align-items: center; padding-top: 14px; }
.memo-page .jury .jb { height: 52px; }
.memo-page .jury .res { margin-left: auto; max-width: 150px; font-size: 12px; color: #6b5a50; text-align: right; }
.memo-page .seal { position: absolute; right: 60px; top: 170px; width: 118px; height: 118px; border: 7px solid #c4162a; color: #c4162a; display: flex; align-items: center; justify-content: center; font-family: var(--f-display); font-weight: 900; font-size: 56px; opacity: 0; transform: rotate(-14deg) scale(1.8); pointer-events: none; mix-blend-mode: multiply; }
.memo-page .seal.go { animation: stamp .38s cubic-bezier(.2,1.6,.4,1) forwards; }
@keyframes stamp { to { opacity: .9; transform: rotate(-14deg) scale(1); } }

.memo-page .inner { flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 16px; }
.memo-page .vbtn { display: flex; align-items: center; gap: 14px; height: 64px; padding: 0 20px; border: 2px solid rgba(239,228,204,.45); background: rgba(11,7,9,.8); cursor: pointer; text-align: left; transition: border-color .3s; }
.memo-page .vbtn > .ico { font-size: 32px; color: var(--teal); }
.memo-page .vbtn.on { border-color: var(--teal); }
.memo-page .vbtn b { display: block; font-family: var(--f-display); font-weight: 900; font-size: 18px; }
.memo-page .ipanel { flex: 1; display: flex; flex-direction: column; gap: 16px; padding: 24px; border-left: 1px solid rgba(79,216,189,.5); }
.memo-page .ipanel .idle { margin: auto; font-size: 14px; color: var(--bone-dim); text-align: center; }
.memo-page .ipanel .who { display: flex; gap: 14px; align-items: center; }
.memo-page .ipanel .who b { display: block; font-size: 15px; }
.memo-page .ipanel .who small { font-size: 12px; color: var(--bone-dim); }
.memo-page .dia { width: 36px; height: 36px; margin: 4px; flex: none; transform: rotate(45deg); border: 2px solid var(--teal); display: flex; align-items: center; justify-content: center; }
.memo-page .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-size: 15px; color: var(--teal); }
.memo-page .hand { margin: 0; font-family: var(--f-hand); font-size: 22px; line-height: 1.75; color: #bff3e7; min-height: 5em; }
.memo-page .hand .cur { display: inline-block; width: 2px; height: 1em; background: var(--teal); vertical-align: -2px; }
.memo-page .verdict { align-self: flex-start; padding: 4px 12px; font-size: 13px; color: #fff; }
.memo-page .verdict.ok { background: #2d6b5e; } .memo-page .verdict.bad { background: var(--crimson); }
`;
