// 布告卡与顾问卡（L9a-16，用户定甲：网页层是唯一的界面，原 Slate 的 SXWNoticeCard 与顾问小卡搬过来）。
// 布告：正中一张，压着整个画面，「知道了」回 action('notice.ok')（回车也行）；后面还排着的接着出（第几 / 共几）。数据：话题 notice。
// 顾问：右下一张小卡，不挡操作；有选项列选项（action('advisor.choose', 第几个)），没有是「继续 / 知道了」（-1），右上 × 跳过（advisor.skip）。数据：话题 advisor。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame } from '../xw.mjs';

const KEYS = ['NoticeCard.Dismiss', 'NoticeCard.Progress', 'Web.Story.Skip'];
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

  let n = { valid: false }, a = { valid: false };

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
  });
}

const CSS = `
.notice-layer { position: absolute; inset: 0; z-index: 60; display: flex; align-items: center; justify-content: center; background: rgba(8,5,7,.55); }
.notice-layer .ncard { width: 520px; max-width: calc(100% - 32px); padding: 22px 28px 18px; box-sizing: border-box; text-align: center; }
.notice-layer h2 { margin: 0 0 12px; font-family: var(--f-display); font-size: 20px; color: var(--gold); letter-spacing: 2px; }
.notice-layer p { margin: 0 0 18px; font-size: 14px; line-height: 1.7; color: var(--bone); }
.notice-layer .nfoot { display: flex; align-items: center; justify-content: space-between; }
.notice-layer .nfoot small { color: var(--bone-dim); font-size: 12px; }
.notice-layer .ok { min-width: 148px; height: 32px; margin: 0 auto; border: 0; background: var(--red, #d42a3e); color: #fff; font-size: 14px; cursor: pointer; }
.advisor-card { position: absolute; right: 24px; bottom: 130px; width: 380px; max-width: calc(100% - 32px); padding: 12px 16px; box-sizing: border-box; z-index: 30; font-size: 13px; }
.advisor-card .x { position: absolute; right: 8px; top: 8px; width: 24px; height: 24px; background: transparent; border: 1px solid rgba(239,228,204,.25); color: var(--bone-dim); cursor: pointer; font-size: 12px; }
.advisor-card .ah { display: flex; align-items: center; gap: 8px; margin-right: 28px; }
.advisor-card .ah img { width: 36px; height: 36px; object-fit: cover; border: 1px solid rgba(233,185,73,.5); }
.advisor-card .ah b { font-family: var(--f-display); font-size: 15px; color: var(--gold); }
.advisor-card .ah small { margin-left: auto; color: var(--bone-dim); }
.advisor-card p { margin: 8px 0 10px; line-height: 1.6; color: var(--bone); }
.advisor-card .opts { display: flex; flex-direction: column; gap: 4px; }
.advisor-card .opt { min-height: 28px; padding: 4px 10px; background: transparent; border: 1px solid rgba(239,228,204,.3); color: var(--bone); text-align: left; cursor: pointer; font-size: 13px; }
.advisor-card .opt:hover { border-color: var(--gold); color: var(--gold); }
`;
