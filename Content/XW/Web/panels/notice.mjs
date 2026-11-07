// 布告卡与顾问卡（L9a-16，用户定甲：网页层是唯一的界面，原 Slate 的 SXWNoticeCard 与顾问小卡搬过来）。
// 布告：正中一张，压着整个画面，「知道了」回 action('notice.ok')（回车也行）；后面还排着的接着出（第几 / 共几）。数据：话题 notice。
// 顾问：右下一张小卡，不挡操作；有选项列选项（action('advisor.choose', 第几个)），没有是「继续 / 知道了」（-1），右上 × 跳过（advisor.skip）。数据：话题 advisor。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['Widgets.Cancel', 'NoticeCard.Dismiss', 'NoticeCard.Progress', 'Web.Story.Skip', 'Bargain.Title', 'Bargain.TermsHead', 'Bargain.Accept', 'Bargain.Decline'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const imgUrl = p => !p ? '' : isGame() ? p : '../Text/Story/' + p.replace(/^story\//, '');

export function mountNotice(root) {
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  const notice = document.createElement('section');
  notice.className = 'notice-layer';
  notice.hidden = true;
  notice.setAttribute('data-hit', '');
  root.appendChild(notice);

  const advisor = document.createElement('section');
  advisor.className = 'advisor-card glass cut-br';
  advisor.hidden = true;
  advisor.setAttribute('data-hit', '');
  root.appendChild(advisor);

  const bargain = document.createElement('section');   // 讨价还价卡（L9a-16，原 Slate SXWBargainCard）：他开的条件，答应 / 不答应（action('bargain.answer', 1 / 0)）
  bargain.className = 'bargain-card glass cut-br';
  bargain.hidden = true;
  bargain.setAttribute('data-hit', '');
  root.appendChild(bargain);

  const place = document.createElement('section');   // 放置提示条与确认框（L9a-16，原 Slate）：顶上居中一行提示；有后果时正中一张确认框（place.ok / place.cancel）
  place.className = 'place-layer';
  place.hidden = true;
  root.appendChild(place);

  let n = { valid: false }, a = { valid: false }, b = { valid: false }, pl = { valid: false };

  function drawPlace() {
    place.hidden = !pl.valid;
    if (pl.valid) {
      const c = pl.confirm;
      place.innerHTML = `${pl.prompt ? `<div class="pprompt glass">${esc(pl.prompt)}</div>` : ''}
        ${c ? `<div class="pconfirm glass cut-br" data-hit><h3>${esc(c.title)}</h3><p>${esc(c.text).replace(/\n/g, '<br>')}</p>
          <div class="opts"><button class="ok" data-p="ok">${esc(c.ok)}</button><button data-p="cancel">${esc(t('Widgets.Cancel'))}</button></div></div>` : ''}`;
      place.querySelectorAll('[data-p]').forEach(x => x.onclick = () => action('place.' + x.dataset.p));
    }
    reportRects();
  }

  function drawBargain() {
    bargain.hidden = !b.valid;
    if (b.valid) {
      bargain.innerHTML = `<div class="bh">${esc(t('Bargain.Title'))}</div><b class="bt">${esc(b.title)}</b><p>${esc(b.text)}</p>
        ${(b.terms || []).length ? `<div class="bth">${esc(t('Bargain.TermsHead'))}</div><ul>${b.terms.map(x => `<li>${esc(x)}</li>`).join('')}</ul>` : ''}
        <div class="opts"><button class="opt ok" data-ans="1" ${b.canAccept ? '' : 'disabled'} title="${esc(b.why)}">${esc(t('Bargain.Accept'))}</button><button class="opt" data-ans="0">${esc(t('Bargain.Decline'))}</button></div>
        ${b.canAccept ? '' : `<small class="why">${esc(b.why)}</small>`}`;
      bargain.querySelectorAll('[data-ans]').forEach(x => x.onclick = () => action('bargain.answer', x.dataset.ans));
    }
    reportRects();
  }

  function drawNotice() {
    notice.hidden = !n.valid;
    if (n.valid) {
      notice.innerHTML = `<div class="ncard glass cut-br"><h2>${esc(n.title)}</h2><p>${esc(n.body).replace(/\n/g, '<br>')}</p>
        <div class="nfoot">${n.total > 1 ? `<small>${esc(t('NoticeCard.Progress', { Index: n.index, Total: n.total }))}</small>` : '<span></span>'}<button class="ok">${esc(t('NoticeCard.Dismiss'))}</button></div></div>`;
      notice.querySelector('.ok').onclick = () => action('notice.ok');
    }
    reportRects();
  }

  function drawAdvisor() {
    advisor.hidden = !a.valid;
    if (a.valid) {
      const opts = (a.options || []).length ? a.options.map((o, i) => `<button class="opt" data-i="${i}">${esc(o)}</button>`).join('') : `<button class="opt" data-i="-1">${esc(a.cont)}</button>`;
      advisor.innerHTML = `<button class="x" title="${esc(t('Web.Story.Skip'))}">${ico('hand')}</button>
        <div class="ah">${a.image ? `<img src="${esc(imgUrl(a.image))}" alt="">` : ''}<b>${esc(a.speaker)}</b>${a.total > 1 ? `<small>${a.page} / ${a.total}</small>` : ''}</div>
        <p>${esc(a.body).replace(/\n/g, '<br>')}</p><div class="opts">${opts}</div>`;
      advisor.querySelector('.x').onclick = () => action('advisor.skip');
      advisor.querySelectorAll('[data-i]').forEach(b => b.onclick = () => action('advisor.choose', b.dataset.i));
    }
    reportRects();
  }

  addEventListener('keydown', e => {
    if (notice.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); e.stopPropagation(); action('notice.ok'); }
  }, true);

  ready.then(async () => {
    await needText(KEYS);
    subscribe('notice', d => { n = d || { valid: false }; drawNotice(); });
    subscribe('advisor', d => { a = d || { valid: false }; drawAdvisor(); });
    subscribe('bargain', d => { b = d || { valid: false }; drawBargain(); });
    subscribe('place', d => { pl = d || { valid: false }; drawPlace(); });
  });
}

const CSS = `
.place-layer { position: absolute; inset: 0; pointer-events: none; z-index: 45; }
.place-layer .pprompt { position: absolute; top: 96px; left: 50%; transform: translateX(-50%); padding: 8px 20px; font-size: 14px; color: var(--gold); white-space: nowrap; }
.place-layer .pconfirm { position: absolute; top: 50%; left: 50%; transform: translate(-50%, -50%); width: 440px; max-width: calc(100% - 32px); padding: 16px 20px; box-sizing: border-box; pointer-events: auto; }
.place-layer h3 { margin: 0 0 8px; font-family: var(--f-display); color: var(--gold); } .place-layer p { margin: 0 0 12px; font-size: 13px; line-height: 1.6; }
.place-layer .opts { display: flex; gap: 8px; } .place-layer .opts button { flex: 1; height: 30px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); cursor: pointer; }
.place-layer .opts .ok { border-color: var(--gold); color: var(--gold); }
.bargain-card { position: absolute; right: 24px; top: 160px; width: 400px; max-width: calc(100% - 32px); padding: 14px 18px; box-sizing: border-box; z-index: 40; font-size: 13px; }
.bargain-card .bh { font-size: 11px; letter-spacing: 2px; color: var(--bone-dim); }
.bargain-card .bt { display: block; margin: 4px 0 6px; font-family: var(--f-display); font-size: 16px; color: var(--gold); }
.bargain-card p { margin: 0 0 8px; line-height: 1.6; } .bargain-card .bth { color: var(--bone-dim); margin-bottom: 2px; }
.bargain-card ul { margin: 0 0 10px; padding-left: 18px; line-height: 1.6; }
.bargain-card .opts { display: flex; gap: 8px; } .bargain-card .opt { flex: 1; height: 30px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); cursor: pointer; }
.bargain-card .opt.ok { border-color: var(--gold); color: var(--gold); } .bargain-card .opt[disabled] { opacity: .5; cursor: not-allowed; }
.bargain-card .why { display: block; margin-top: 6px; color: var(--rose); font-size: 12px; }
.notice-layer { position: absolute; inset: 0; z-index: 60; display: flex; align-items: center; justify-content: center; background: rgba(8,5,7,.55); }
.notice-layer .ncard { width: 520px; max-width: calc(100% - 32px); padding: 22px 28px 18px; box-sizing: border-box; text-align: center; }
.notice-layer h2 { margin: 0 0 12px; font-family: var(--f-display); font-size: 20px; color: var(--gold); letter-spacing: 2px; }
.notice-layer p { margin: 0 0 18px; font-size: 14px; line-height: 1.7; color: var(--bone); }
.notice-layer .nfoot { display: flex; align-items: center; justify-content: space-between; }
.notice-layer .nfoot small { color: var(--bone-dim); font-size: 12px; }
.notice-layer .ok { min-width: 148px; height: 32px; margin: 0 auto; border: 0; background: var(--red, #d42a3e); color: #fff; font-size: 14px; cursor: pointer; }
body[data-page] .advisor-card { display: none; }   /* 整页开着时收起（原 Slate 顾问卡在整页之下） */
.advisor-card { position: absolute; left: 50%; bottom: 140px; transform: translateX(-50%); width: 520px; max-width: calc(100% - 32px); padding: 16px 22px; box-sizing: border-box; z-index: 30; font-size: 15px; }   /* 2026-11-02 用户定：右下太小，放大挪到底部居中 */
.advisor-card .x { position: absolute; right: 8px; top: 8px; width: 24px; height: 24px; background: transparent; border: 1px solid rgba(239,228,204,.25); color: var(--bone-dim); cursor: pointer; font-size: 12px; }
.advisor-card .ah { display: flex; align-items: center; gap: 8px; margin-right: 28px; }
.advisor-card .ah img { width: 48px; height: 48px; object-fit: cover; border: 1px solid rgba(233,185,73,.5); }
.advisor-card .ah b { font-family: var(--f-display); font-size: 18px; color: var(--gold); }
.advisor-card .ah small { margin-left: auto; color: var(--bone-dim); }
.advisor-card p { margin: 10px 0 14px; line-height: 1.7; color: var(--bone); }
.advisor-card .opts { display: flex; flex-direction: column; gap: 4px; }
.advisor-card .opt { min-height: 34px; padding: 6px 12px; background: transparent; border: 1px solid rgba(239,228,204,.3); color: var(--bone); text-align: left; cursor: pointer; font-size: 15px; }
.advisor-card .opt:hover { border-color: var(--gold); color: var(--gold); }
`;
