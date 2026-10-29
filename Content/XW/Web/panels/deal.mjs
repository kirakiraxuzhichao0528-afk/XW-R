// 谈判桌（第一版落地 L9a-9 补，用户定「现在做」）：照批二样张（RawAssets/UIProto/batch2.html 的 #diplo 右栏）——外交页点「交易」或「看交易」时打开（用户定 B3 乙）。
// 两栏：我方给 / 对方给，桌上的点一下拿下，下面各自的池点一下放上去；对方的态度、王说的话、提出 / 让它更公平 / 清空；别国提来的那份：答应 / 拒绝 / 改一改再提。
// 数据：本局话题 deal（XWWebTopicsDeal.cpp）。按钮照 Slate 谈判桌的代码走：action('deal.act', '代码 序号')；关 = action('deal.close')。
import { t, needText, subscribe, action, ico, onOpen, reportRects } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', ...['Title', 'En', 'Give', 'Take', 'Pool', 'Attitude', 'Propose', 'Fairer', 'Clear', 'Accept', 'Reject', 'Edit', 'Empty', 'Demand'].map(k => 'Web.Deal.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountDeal(root) {
  const page = document.createElement('section');
  page.className = 'deal-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, unsub = [];

  const items = (list, code) => list.length ? list.map((r, i) => `<button class="ditem" data-a="${code} ${i}">${ico('trade')}<span>${esc(r.label)}</span>${r.step ? `<small>${esc(r.step)}</small>` : ''}</button>`).join('') : `<p class="none">${esc(t('Web.Deal.Empty'))}</p>`;

  function render() {
    if (page.hidden || !data.valid) return;
    const d = data;
    const buttons = d.incoming
      ? `<button class="jb red" data-a="20 0"><span class="jd">${ico('shaking_hands')}</span><span class="jt"><b>${esc(t('Web.Deal.Accept'))}</b><small>ACCEPT</small></span></button>
         <button class="jb blk" data-a="21 0"><span class="jd">${ico('hand')}</span><span class="jt"><b>${esc(t('Web.Deal.Reject'))}</b><small>REJECT</small></span></button>
         <button class="btn" data-a="22 0">${ico('quill')}${esc(t('Web.Deal.Edit'))}</button>`
      : `<button class="jb red" data-a="10 0" ${d.canSubmit ? '' : 'disabled'}><span class="jd">${ico('envelope')}</span><span class="jt"><b>${esc(t('Web.Deal.Propose'))}</b><small>PROPOSE</small></span></button>
         <button class="btn" data-a="11 0">${ico('scales')}${esc(t('Web.Deal.Fairer'))}</button><button class="btn" data-a="12 0">${ico('hand')}${esc(t('Web.Deal.Clear'))}</button>`;
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('trade')}</span><span><h1>${esc(d.title || t('Web.Deal.Title'))}</h1><span class="en">${esc(t('Web.Deal.En'))}${d.demand ? ' · ' + esc(t('Web.Deal.Demand')) : ''}</span></span><span class="ghost">NEGOTIATION</span><span class="grow"></span></header>
      <div class="dbody">
        <div class="who glass cut-br"><span class="dia"><b>${esc(d.theirInitial)}</b></span><span><b>${esc(d.theirName)}</b>${d.leaderLine ? `<p class="line">「${esc(d.leaderLine)}」</p>` : ''}</span>
          <span class="att"><small>${esc(t('Web.Deal.Attitude'))}</small><b>${esc(d.attitude)}</b></span></div>
        <div class="sides">
          <div class="dside glass cut-br"><span class="en">${esc(t('Web.Deal.Give'))} · ${esc(d.myName)}</span>${items(d.give || [], 2)}
            ${d.incoming ? '' : `<div class="pool"><span class="en">${esc(t('Web.Deal.Pool'))}</span>${items(d.givePool || [], 0)}</div>`}</div>
          <div class="dside glass cut-br"><span class="en">${esc(t('Web.Deal.Take'))} · ${esc(d.theirName)}</span>${items(d.want || [], 3)}
            ${d.incoming ? '' : `<div class="pool"><span class="en">${esc(t('Web.Deal.Pool'))}</span>${items(d.wantPool || [], 1)}</div>`}</div>
        </div>
        <div class="acts">${buttons}<small class="note">${esc(d.note || (!d.incoming && !d.canSubmit ? d.submitWhy : ''))}</small></div>
      </div>`;
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-a]').forEach(b => b.onclick = () => action('deal.act', b.dataset.a));
    reportRects();
  }

  function onKey(e) {
    if (page.hidden) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('deal', d => { data = d || { valid: false }; if (!data.valid && !page.hidden) { close(); return; } render(); }));
      addEventListener('keydown', onKey, true);
      page.hidden = false;
      action('page', 'deal');
      render();
    } else { close(); action('deal.close'); }
  }

  // 只收起页（游戏那边已经关了谈判桌时）；外交页还开着就交回给它
  function close() {
    if (page.hidden) return;
    unsub.splice(0).forEach(f => f());
    removeEventListener('keydown', onKey, true);
    page.hidden = true;
    action('page', document.body.dataset.page || '');
    reportRects();
  }

  onOpen('deal', show);
  return { show };
}

const CSS = `
.deal-page { position: absolute; inset: 0; z-index: 12; background: rgba(11,7,9,.6); animation: dlIn .25s ease; }
@keyframes dlIn { from { opacity: 0; } to { opacity: 1; } }
.deal-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.deal-page .phead .grow { flex: 1; }
.deal-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.deal-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.deal-page .dbody { position: absolute; left: 50%; top: 96px; bottom: 24px; width: min(1100px, calc(100% - 48px)); transform: translateX(-50%); display: flex; flex-direction: column; gap: 14px; }
.deal-page .who { display: grid; grid-template-columns: auto minmax(0,1fr) auto; gap: 14px; align-items: center; padding: 12px 18px; }
.deal-page .who b { font-family: var(--f-display); font-size: 20px; }
.deal-page .line { margin: 4px 0 0; font-family: var(--f-display); font-size: 15px; color: #e8dcc2; }
.deal-page .att { text-align: right; } .deal-page .att small { display: block; font-size: 12px; color: var(--bone-dim); } .deal-page .att b { color: var(--gold); }
.deal-page .dia { width: 44px; height: 44px; margin: 8px; transform: rotate(45deg); border: 1px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; }
.deal-page .dia b { transform: rotate(-45deg); font-size: 18px; color: var(--gold); }
.deal-page .sides { flex: 1; min-height: 0; display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.deal-page .dside { min-height: 0; overflow: auto; padding: 12px 16px; display: flex; flex-direction: column; gap: 6px; }
.deal-page .ditem { display: flex; align-items: center; gap: 8px; padding: 7px 10px; border: 1px solid rgba(233,185,73,.35); background: rgba(233,185,73,.08); text-align: left; cursor: pointer; color: var(--bone); font-size: 13px; }
.deal-page .ditem:hover { border-color: var(--gold); }
.deal-page .ditem .ico { color: var(--gold); }
.deal-page .ditem span { flex: 1; }
.deal-page .ditem small { font-family: var(--f-tech); color: var(--bone-dim); }
.deal-page .pool { display: flex; flex-direction: column; gap: 6px; margin-top: 10px; padding-top: 10px; border-top: 1px dashed var(--bone-faint); }
.deal-page .pool .ditem { background: transparent; border-color: var(--bone-faint); }
.deal-page .acts { display: flex; gap: 10px; align-items: center; }
.deal-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 34px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 13px; cursor: pointer; color: var(--bone); }
.deal-page .btn .ico { color: var(--gold); }
.deal-page .note { font-size: 12px; color: var(--rose); }
.deal-page .none { color: var(--bone-dim); font-size: 13px; margin: 2px 0; }
`;
