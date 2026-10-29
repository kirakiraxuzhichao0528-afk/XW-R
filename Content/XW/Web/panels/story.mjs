// 剧情页（第一版落地 L9a-13）：用户定 C1 乙——全屏视觉小说式。开场页：上面是图、下面是文字、右上跳过；对话：左边大立绘（没有立绘是名字菱形）、
// 下面一块文字框（说话人名牌、主线段标、标题），选项一排在文字框里（没有选项是「继续」）。顾问还是游戏的 Slate 小卡。
// 数据：本局话题 story（控制器 ShowStoryPage 填好当前这一页）。选了回 action('story.choose', 第几个；-1 = 继续)，跳过回 action('story.skip')。
// 键盘：回车 / 空格继续（没有选项时），数字键选第几项。
import { t, needText, subscribe, action, ico, onOpen, reportRects, isGame, ready } from '../xw.mjs';

const KEYS = ['Web.Story.Main', 'Web.Story.Ending', 'Web.Story.Skip', 'Web.Story.Narrator', 'Web.Story.Page'];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const imgUrl = p => !p ? '' : isGame() ? p : '../Text/Story/' + p.replace(/^story\//, '');   // 游戏里 /story/ 映射到 Content/XW/Text/Story

export function mountStory(root) {
  const page = document.createElement('section');
  page.className = 'story-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, unsub = [], serial = -1, busy = false;

  function render() {
    if (page.hidden || !data.valid) return;
    const d = data;
    const speaker = d.speaker || t('Web.Story.Narrator');
    const opts = d.options || [];
    const buttons = opts.length
      ? `<div class="opts">${opts.map((o, i) => `<button class="opt" data-i="${i}"><span class="k num">${i + 1}</span><span>${esc(o)}</span></button>`).join('')}</div>`
      : `<button class="jb red next" data-i="-1"><span class="jd">${ico('foot')}</span><span class="jt"><b>${esc(d.cont)}</b><small>CONTINUE</small></span></button>`;
    const tags = `${d.main ? `<span class="pill g">${esc(t('Web.Story.Main'))}</span>` : ''}${d.ending ? `<span class="pill r">${esc(t('Web.Story.Ending'))}</span>` : ''}${d.title ? `<span class="pill">${esc(d.title)}</span>` : ''}${d.total > 1 ? `<span class="pg num">${esc(t('Web.Story.Page', { Now: d.page, All: d.total }))}</span>` : ''}`;
    if (d.kind === 'Opening') {
      page.innerHTML = `<div class="art">${d.image ? `<img src="${esc(imgUrl(d.image))}" alt="">` : ''}</div>
        <button class="skip" data-skip>${ico('hand')}${esc(t('Web.Story.Skip'))}</button>
        <div class="tbox open"><div class="tags">${tags}</div><p class="body">${esc(d.body)}</p>${buttons}</div>`;
    } else {
      page.innerHTML = `<div class="stage">${d.image ? `<img class="portrait" src="${esc(imgUrl(d.image))}" alt="">` : `<span class="dia big"><b>${esc(speaker[0])}</b></span>`}</div>
        <div class="tbox"><div class="plate"><b>${esc(speaker)}</b>${tags}</div><p class="body">${esc(d.body)}</p>${buttons}</div>`;
    }
    page.querySelectorAll('[data-i]').forEach(b => b.onclick = () => choose(+b.dataset.i));
    const sk = page.querySelector('[data-skip]'); if (sk) sk.onclick = () => { if (!busy) { busy = true; action('story.skip'); } };
    reportRects();
  }

  function choose(i) {
    if (busy) return;
    busy = true;   // 等下一页的话题来了再放开，免得连点翻两页
    action('story.choose', String(i));
  }

  function onKey(e) {
    if (page.hidden) return;
    const opts = data.options || [];
    if ((e.key === 'Enter' || e.key === ' ') && !opts.length) { e.preventDefault(); e.stopPropagation(); choose(-1); return; }
    const n = +e.key;
    if (n >= 1 && n <= opts.length) { e.preventDefault(); e.stopPropagation(); choose(n - 1); return; }
    e.stopPropagation();   // 剧情开着时别的键不给游戏
  }

  async function show(on) {
    if (on === !page.hidden) return;
    if (on) {
      await needText(KEYS);
      addEventListener('keydown', onKey, true);
      page.hidden = false;
      document.body.dataset.page = 'story';
      action('page', 'story');
      render();
    } else {
      removeEventListener('keydown', onKey, true);
      page.hidden = true;
      if (document.body.dataset.page === 'story') delete document.body.dataset.page;
      action('page', document.body.dataset.page || '');
      reportRects();
    }
  }

  // 一直订着：读档、重建界面时网页会重载，游戏那一声「open」可能落空；话题说有一页在播就自己打开
  ready.then(() => subscribe('story', d => {
    data = d || { valid: false };
    if (!data.valid) { if (!page.hidden) show(false); return; }
    if (page.hidden && (isGame() || location.hash === '#story')) { serial = data.serial; busy = false; show(true); return; }
    if (data.serial !== serial) { serial = data.serial; busy = false; render(); }
  }));
  onOpen('story', show);
  return { show };
}

const CSS = `
.story-page { position: absolute; inset: 0; z-index: 30; background: radial-gradient(ellipse at 30% 40%, rgba(143,115,230,.18), transparent 60%), linear-gradient(180deg, #120c10, #0b0709); animation: stIn .4s ease; }
@keyframes stIn { from { opacity: 0; } to { opacity: 1; } }
.story-page .art { position: absolute; left: 0; right: 0; top: 0; height: 60%; background: linear-gradient(160deg, #2a1d24, #120c10); overflow: hidden; }
.story-page .art img { width: 100%; height: 100%; object-fit: cover; }
.story-page .art::after { content: ""; position: absolute; inset: 0; background: linear-gradient(180deg, transparent 60%, #0b0709); }
.story-page .stage { position: absolute; left: 6%; top: 6%; bottom: 0; width: 38%; display: flex; align-items: flex-end; justify-content: center; }
.story-page .portrait { max-height: 100%; max-width: 100%; object-fit: contain; filter: drop-shadow(0 20px 40px rgba(0,0,0,.6)); }
.story-page .dia.big { width: 200px; height: 200px; margin-bottom: 38%; transform: rotate(45deg); border: 2px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; box-shadow: 0 0 60px rgba(233,185,73,.15); }
.story-page .dia.big b { transform: rotate(-45deg); font-family: var(--f-display); font-weight: 900; font-size: 84px; color: var(--gold); }
.story-page .tbox { position: absolute; left: 4%; right: 4%; bottom: 4%; min-height: 30%; padding: 22px 32px; box-sizing: border-box; background: rgba(11,7,9,.88); border-top: 2px solid var(--gold); display: flex; flex-direction: column; gap: 12px; }
.story-page .tbox.open { top: 62%; bottom: 4%; min-height: 0; background: transparent; border: 0; }
.story-page .plate { display: flex; align-items: center; gap: 10px; }
.story-page .plate b { font-family: var(--f-display); font-weight: 900; font-size: 24px; letter-spacing: 4px; color: var(--gold); margin-right: 8px; }
.story-page .tags { display: flex; gap: 8px; align-items: center; }
.story-page .pill { padding: 1px 10px; border: 1px solid var(--bone-faint); font-size: 12px; color: var(--bone-dim); }
.story-page .pill.g { border-color: rgba(233,185,73,.6); color: var(--gold); }
.story-page .pill.r { border-color: rgba(201,74,90,.7); color: var(--rose); }
.story-page .pg { font-size: 12px; color: var(--bone-dim); margin-left: auto; }
.story-page .body { margin: 0; max-width: 1100px; font-family: var(--f-display); font-size: 21px; line-height: 1.9; color: #efe4cc; white-space: pre-wrap; }
.story-page .opts { display: flex; flex-direction: column; gap: 8px; margin-top: auto; }
.story-page .opt { display: flex; gap: 12px; align-items: center; padding: 10px 16px; border: 1px solid var(--bone-faint); background: rgba(239,228,204,.05); text-align: left; cursor: pointer; color: var(--bone); font-size: 16px; max-width: 900px; }
.story-page .opt:hover { border-color: var(--gold); background: rgba(233,185,73,.08); }
.story-page .opt .k { width: 22px; height: 22px; display: flex; align-items: center; justify-content: center; border: 1px solid var(--gold); color: var(--gold); font-size: 12px; }
.story-page .next { align-self: flex-end; margin-top: auto; }
.story-page .skip { position: absolute; right: 28px; top: 24px; display: inline-flex; align-items: center; gap: 6px; height: 32px; padding: 0 14px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-line); color: var(--bone); cursor: pointer; font-size: 13px; z-index: 2; }
.story-page .skip .ico { color: var(--gold); }
`;
