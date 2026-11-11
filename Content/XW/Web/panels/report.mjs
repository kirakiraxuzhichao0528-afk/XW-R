// 年报（2.0 落地 C2-1、C2-2）：推进一年以后弹出，看上一年的急报、大事、进展、知悉；能用的最小页面，好看的留给 C3。
// 数据：话题 report（XWWebTopicsReport.cpp）。每进一个新回合弹一次（上一年有内容才弹）；点「继续」或回车关。预览时地址加 #report。
import { t, needText, subscribe, action, reportRects, ready, isGame } from '../xw.mjs';

const COLS = ['Header', 'Urgent', 'News', 'Orders', 'Inform'];   // 页头（神谕牌）、今年急报、天下见闻、谕令进展、知悉（用户 11-11）
const KEYS = ['Web.Report.Title', 'Web.Report.Continue', 'Web.Report.Empty', ...COLS.map(c => 'Web.Report.' + c)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountReport(root) {
  const page = document.createElement('section');
  page.className = 'report-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  let shownFor = -1;

  function onKey(e) { if (page.hidden) return; if (e.key === 'Enter' || e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); close(); } }

  function close() {
    page.hidden = true;
    removeEventListener('keydown', onKey, true);
    if (document.body.dataset.page === 'report') delete document.body.dataset.page;
    action('page', document.body.dataset.page || '');
    reportRects();
  }

  function open(d) {
    const lines = d.lines || [];
    page.innerHTML = `<header><b>${esc(t('Web.Report.Title', { Year: d.year }))}</b></header>
      ${COLS.map(c => { const ls = lines.filter(l => l.column === c); return ls.length ? `<h3 class="${c}">${esc(t('Web.Report.' + c))}</h3><ul>${ls.map(l => `<li>${esc(l.text)}</li>`).join('')}</ul>` : ''; }).join('')
        || `<p class="dim">${esc(t('Web.Report.Empty'))}</p>`}
      <button class="b">${esc(t('Web.Report.Continue'))}</button>`;
    page.querySelector('.b').onclick = close;
    page.hidden = false;
    addEventListener('keydown', onKey, true);
    document.body.dataset.page = 'report';
    action('page', 'report');
    reportRects();
  }

  ready.then(() => needText(KEYS).then(() => subscribe('report', d => {
    if (!d) return;
    const preview = !isGame() && location.hash === '#report';
    if (!preview && (!d.year || d.year < 1 || shownFor === d.turnNow || !(d.lines || []).length)) return;
    shownFor = d.turnNow;
    open(d);
  })));
  return {};
}

const CSS = `
.report-page { position: absolute; inset: 60px 160px; z-index: 36; overflow: auto; padding: 16px 24px; background: rgba(11,7,9,.95); border: 1px solid var(--gold); color: var(--bone); font-size: 14px; }
.report-page header b { font-family: var(--f-display); font-size: 20px; color: var(--gold); }
.report-page h3 { margin: 12px 0 4px; font-size: 15px; color: var(--gold); }
.report-page h3.Urgent { color: #e07a6e; }
.report-page ul { margin: 0 0 0 18px; padding: 0; }
.report-page li { margin: 2px 0; }
.report-page .dim { color: var(--bone-dim); }
.report-page .b { margin-top: 12px; background: transparent; border: 1px solid var(--gold); color: var(--gold); cursor: pointer; padding: 4px 16px; }
`;
