// 试样面板（第一版落地 L9a-1）：奏章匣列表，能点「准」——用来验收数据桥（话题、文字、指令）、穿透、键盘、毛玻璃、帧率。
// 正式的奏章页在 L9a-3 照批一样张做。开发命令：XW.Web demo memo [off]
import { t, needText, subscribe, command, ico, reportRects } from '../xw.mjs';

const KEYS = ['Web.Trial.Title', 'Web.Trial.En', 'Web.Trial.Note', 'Web.Trial.Close', 'Web.Btn.ApproveEn', 'Web.Btn.ReadEn',
  'PolicyPanel.MemoApprove', 'PolicyPanel.MemoRead', 'PolicyPanel.MemoNone', 'PolicyPanel.MemoUrgent', 'PolicyPanel.MemoSecret', 'PolicyPanel.MemoHeld'];
const FORM_ICON = { secret: 'tiedscroll', urgent: 'letter', normal: 'scroll' };

const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountMemoTrial(root) {
  const el = document.createElement('section');
  el.className = 'memo-trial glass cut-br brk';
  el.hidden = true;
  el.setAttribute('data-hit', '');
  el.setAttribute('data-blur', '');
  root.appendChild(el);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { list: [] }, meta = { voice: false }, unsub = [], toastTimer = 0;

  function render() {
    const rows = data.list.map(m => {
      const kind = m.secret ? 'secret' : m.urgent ? 'urgent' : 'normal';
      const chips = [m.urgent && `<span class="chip urgent">${esc(t('PolicyPanel.MemoUrgent'))}</span>`,
        m.secret && `<span class="chip secret">${esc(t('PolicyPanel.MemoSecret'))}</span>`,
        m.held && `<span class="chip">${esc(t('PolicyPanel.MemoHeld'))}</span>`].filter(Boolean).join('');
      const label = m.readOnly ? t('PolicyPanel.MemoRead') : t('PolicyPanel.MemoApprove');
      const en = m.readOnly ? t('Web.Btn.ReadEn') : t('Web.Btn.ApproveEn');
      return `<li class="row ${kind}">
        <span class="mk"></span>${ico(FORM_ICON[kind])}
        <div class="tx"><div class="who"><b>${esc(m.form)}</b><span>${esc(m.author)}</span>${chips}</div>
          <p class="said">${esc(m.said)}</p>${m.inner && meta.voice ? `<p class="inner">「${esc(m.inner)}」</p>` : ''}</div>
        <button class="jb red" data-id="${m.id}" data-ro="${m.readOnly ? 1 : 0}" ${m.canApprove ? '' : 'disabled'} title="${esc(m.why)}">
          <span class="jd">${ico(m.readOnly ? 'book' : 'waxseal')}</span><span class="jt"><b>${esc(label)}</b><small>${esc(en)}</small></span></button>
      </li>`;
    }).join('');
    el.innerHTML = `<header class="phead"><span class="hico">${ico('scroll')}</span>
        <span><h1>${esc(t('Web.Trial.Title'))}</h1><span class="en">${esc(t('Web.Trial.En'))}</span></span>
        <span class="ghost">${esc(t('Web.Trial.En'))}</span>
        <button class="close" aria-label="${esc(t('Web.Trial.Close'))}">${ico('hand')}</button></header>
      <ul class="list">${rows || `<li class="empty">${esc(t('PolicyPanel.MemoNone'))}</li>`}</ul>
      <footer><span class="hatch"></span>${esc(t('Web.Trial.Note'))}</footer>
      <div class="toast" hidden></div>`;
    el.querySelector('.close').onclick = () => show(false);
    el.querySelectorAll('button[data-id]').forEach(b => b.onclick = async () => {
      b.disabled = true;
      const r = await command({ Verb: 'Rescript', Slot: +b.dataset.id, Id: b.dataset.ro === '1' ? 'Read' : 'Approve' });
      flash(r.text || r.code, !r.ok);
    });
    reportRects();
  }

  function flash(text, bad) {
    const tEl = el.querySelector('.toast');
    if (!tEl) return;
    tEl.textContent = text; tEl.classList.toggle('bad', !!bad); tEl.hidden = false;
    clearTimeout(toastTimer); toastTimer = setTimeout(() => { tEl.hidden = true; }, 2600);
  }

  function onKey(e) {
    // 网页处理了的键一律 preventDefault，不然会交回游戏（试验时 Esc 同时关了面板又开了暂停菜单）
    if (e.key === 'Escape' && !el.hidden) { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  async function show(on) {
    if (on === !el.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('meta', d => { meta = d; render(); }));
      unsub.push(subscribe('memorials', d => { data = d; render(); }));
      addEventListener('keydown', onKey);
    } else removeEventListener('keydown', onKey);
    el.hidden = !on;
    render();
  }

  return { show };
}

const CSS = `
.memo-trial { position: absolute; left: 24px; top: 150px; width: 460px; max-height: calc(100% - 300px); display: flex; flex-direction: column; border-top: 2px solid var(--crimson); }
.memo-trial .close { margin-left: auto; width: 32px; height: 32px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); cursor: pointer; font-size: 16px; position: relative; z-index: 1; }
.memo-trial .close:hover { background: rgba(239,228,204,.1); }
.memo-trial .list { list-style: none; margin: 0; padding: 6px 0; overflow: auto; }
.memo-trial .row { position: relative; display: grid; grid-template-columns: 4px 26px minmax(0,1fr) auto; gap: 12px; align-items: center; padding: 12px 18px 12px 14px; border-top: 1px solid var(--bone-faint); }
.memo-trial .row > .ico { font-size: 22px; color: var(--bone-dim); }
.memo-trial .row .mk { align-self: stretch; background: var(--gold); }
.memo-trial .row.urgent .mk { background: var(--crimson); }
.memo-trial .row.secret .mk { background: var(--violet); }
.memo-trial .who { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; font-size: 12px; color: var(--bone-dim); }
.memo-trial .who b { font-family: var(--f-display); font-size: 15px; color: var(--bone); }
.memo-trial .said { margin: 4px 0 0; font-family: var(--f-display); font-size: 14px; line-height: 1.6; display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical; overflow: hidden; }
.memo-trial .inner { margin: 4px 0 0; font-family: var(--f-hand); font-size: 16px; line-height: 1.45; color: #bff3e7; }
.memo-trial .jb { height: 42px; padding: 0 14px 0 16px; }
.memo-trial .empty { padding: 26px; text-align: center; color: var(--bone-dim); }
.memo-trial footer { position: relative; padding: 10px 76px 14px 18px; font-size: 11px; color: var(--bone-dim); border-top: 1px solid var(--bone-faint); }
.memo-trial footer .hatch { right: 18px; top: 12px; }
.memo-trial .toast { top: auto; bottom: -44px; }
`;
