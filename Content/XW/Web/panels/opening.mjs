// 开局两步（第一版落地 L9a-15 O3）：照批三样张（RawAssets/UIProto/batch3.html 的 #opening）。
// 第一步选首都：左上一块说明与「下一个推荐」（地图上的推荐城址、透镜、跟着鼠标的悬停卡片仍是游戏画的）；点了一格能建的，在那一处弹确认卡（城名、建城、换一块）。
// 第二步亚当之子：全屏三张大卡（名字、性别年龄、理性容量、四维成长与百分位），点一张选中，下面起名、「就是他了」；开局以后的孕育多一个「以后再说」。
// 数据：本局话题 capital / child（XWWebTopicsOpening.cpp），一直订着、有就自己打开（读档重载后也能接上）。
// 回游戏：capital.next · capital.confirm 城名 · capital.cancel；child.confirm 序号|名字 · child.cancel。
import { t, needText, subscribe, action, ico, onOpen, reportRects, ready, isGame } from '../xw.mjs';

const CP = 'CapitalPicker.', AC = 'AdamChildPicker.';
const KEYS = [...['BannerTitle', 'BannerHint', 'ConfirmTitle', 'NameLabel', 'NameHint', 'NeedName', 'Build', 'Other', 'Terrain', 'Yields', 'Resource', 'Water', 'Score', 'ScoreRank', 'None', 'CanBuild'].map(k => CP + k),
  ...['Title', 'Hint', 'GrowthTitle', 'NameLabel', 'NameHint', 'NeedName', 'Confirm', 'Later'].map(k => AC + k),
  ...['En', 'Step1', 'Step2', 'ChildEn'].map(k => 'Web.Opening.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

function mountCapital(root) {
  const panel = document.createElement('section');
  panel.className = 'cap-panel glass cut-br';
  panel.hidden = true;
  panel.setAttribute('data-hit', '');
  panel.setAttribute('data-blur', '');
  root.appendChild(panel);
  const card = document.createElement('section');
  card.className = 'cap-card glass';
  card.hidden = true;
  card.setAttribute('data-hit', '');
  card.setAttribute('data-blur', '');
  root.appendChild(card);
  const hover = document.createElement('section');   // 悬停卡（L9a-16，原 Slate SXWTileInfoCard）：鼠标停的那一格，放在鼠标右下（贴边翻到另一侧），不挡点击
  hover.className = 'cap-hover glass';
  hover.hidden = true;
  root.appendChild(hover);
  let data = { valid: false }, shownTile = -1;

  function renderHover() {
    const h = data.valid && !data.confirm ? data.hover : null;
    hover.hidden = !h;
    if (!h) return;
    const row = (k, v) => `<span class="k">${esc(t(CP + k))}</span><span>${esc(v || t(CP + 'None'))}</span>`;
    hover.innerHTML = `<span class="en">TILE${h.rank ? ' · #' + h.rank : ''}</span>
      <div class="kv">${row('Terrain', h.terrain)}${row('Yields', h.yields)}${row('Resource', h.resource)}${row('Water', h.water)}${row('Score', h.rank ? t(CP + 'ScoreRank', { Score: h.score, Rank: h.rank }) : h.score)}</div>
      <p class="${h.why ? 'why' : 'ok'}">${esc(h.why || t(CP + 'CanBuild'))}</p>`;
    const W = innerWidth, H = innerHeight, w = 300, hh = hover.offsetHeight || 190;
    let x = h.x * W + 22, y = h.y * H + 22;
    if (x + w > W) x = h.x * W - 22 - w;
    if (y + hh > H) y = h.y * H - 22 - hh;
    hover.style.transform = `translate(${Math.max(0, x) | 0}px,${Math.max(0, y) | 0}px)`;
  }

  function renderPanel() {
    panel.innerHTML = `<span class="en">${esc(t('Web.Opening.En'))} · ${esc(t('Web.Opening.Step1'))}</span>
      <div class="sec">${ico('castle')}<b>${esc(t(CP + 'BannerTitle'))}</b><span class="dots"></span></div>
      <p class="dim">${esc(t(CP + 'BannerHint'))}</p>
      <button class="btn" data-next>${ico('compass')}${esc(data.next)}</button>`;
    panel.querySelector('[data-next]').onclick = () => action('capital.next');
  }

  function renderCard() {
    const d = data, i = d.info;
    const row = (k, v) => `<span class="k">${esc(t(CP + k))}</span><span>${esc(v || t(CP + 'None'))}</span>`;
    card.innerHTML = `<span class="en">CAPITAL${i.rank ? ' · #' + i.rank : ''}</span><b class="ttl">${esc(t(CP + 'ConfirmTitle'))}</b>
      <div class="kv">${row('Terrain', i.terrain)}${row('Yields', i.yields)}${row('Resource', i.resource)}${row('Water', i.water)}
        ${row('Score', i.rank ? t(CP + 'ScoreRank', { Score: i.score, Rank: i.rank }) : i.score)}</div>
      <label class="nm"><span>${esc(t(CP + 'NameLabel'))}</span><input maxlength="${d.maxLen}" placeholder="${esc(t(CP + 'NameHint'))}" value="${esc(d.name)}"></label>
      <div class="acts"><button class="btn go" data-ok>${ico('castle')}${esc(t(CP + 'Build'))}</button><button class="btn" data-no>${ico('hand')}${esc(t(CP + 'Other'))}</button><small class="why"></small></div>`;
    const input = card.querySelector('input'), ok = card.querySelector('[data-ok]'), why = card.querySelector('.why');
    const sync = () => { const empty = !input.value.trim(); ok.disabled = empty; why.textContent = empty ? t(CP + 'NeedName') : ''; };
    input.oninput = sync;
    input.onkeydown = e => { if (e.key === 'Enter') { e.preventDefault(); confirm(); } };
    ok.onclick = confirm;
    card.querySelector('[data-no]').onclick = cancel;
    sync();
    // 摆在点的那一处的右下（贴边翻到另一侧）
    const W = innerWidth, H = innerHeight, cw = 340, ch = 330;
    let x = d.x * W + 24, y = d.y * H + 24;
    if (x + cw > W - 16) x = d.x * W - 24 - cw;
    if (y + ch > H - 16) y = Math.max(16, d.y * H - 24 - ch);
    card.style.left = Math.max(16, x) + 'px';
    card.style.top = Math.max(80, y) + 'px';
    action('focus');
    requestAnimationFrame(() => { input.focus(); input.select(); });
  }

  function confirm() {
    const name = card.querySelector('input')?.value.trim();
    if (!name) return;
    action('capital.confirm', name);
  }
  function cancel() { action('capital.cancel'); }

  function onKey(e) {
    if (card.hidden) return;
    e.stopPropagation();
    if (e.key === 'Escape') { e.preventDefault(); cancel(); }
  }

  function setCard(on) {
    if (on === !card.hidden) return;
    card.hidden = !on;
    if (on) { addEventListener('keydown', onKey, true); action('page', 'capital'); }
    else { removeEventListener('keydown', onKey, true); action('page', ''); shownTile = -1; }
  }

  // 游戏那边按 Esc（键盘焦点在地图上时）= 换一块
  onOpen('capital', on => { if (!on && !card.hidden) cancel(); });

  ready.then(async () => {
    await needText(KEYS);
    subscribe('capital', d => {
      data = d || { valid: false };
      if (!isGame() && location.hash !== '#capital') return;
      panel.hidden = !data.valid;
      renderHover();
      if (!data.valid) { setCard(false); reportRects(); return; }
      renderPanel();
      if (data.confirm) { if (shownTile !== data.info.tile) { shownTile = data.info.tile; renderCard(); } setCard(true); }
      else setCard(false);
      reportRects();
    });
  });
}

function mountChild(root) {
  const page = document.createElement('section');
  page.className = 'kid-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  let data = { valid: false }, pick = 0, lastPick = -1, name = '';

  function render() {
    const d = data;
    const cards = d.candidates.map((c, k) => `<button class="kid glass ${k === pick ? 'cur' : ''}" data-kid="${k}">
        <span class="face">${ico(['hooded', 'person', 'sword'][k % 3])}</span><b>${esc(c.name)}</b><span class="dim">${esc(c.who)}</span>
        <span class="rsn"><span>${esc(c.reason)}</span><small class="${c.reasonPct.tier}">${esc(c.reasonPct.pct)}</small></span>
        <span class="en">${esc(t(AC + 'GrowthTitle'))}</span>
        ${c.attrs.map(a => `<span class="attr"><span>${esc(a.name)}</span><i class="bar ${a.tier}"><i style="width:${Math.round(a.bar * 100)}%"></i></i><span class="num">${esc(a.growth)}</span><small class="${a.tier}">${esc(a.pct)}</small></span>`).join('')}
      </button>`).join('');
    page.innerHTML = `<header class="phead glass"><span class="hico">${ico('family_tree')}</span><span><h1>${esc(t(AC + 'Title'))}</h1><span class="en">${esc(t('Web.Opening.ChildEn'))}${d.later ? '' : ' · ' + esc(t('Web.Opening.Step2'))}</span></span><span class="ghost">GENESIS</span></header>
      <div class="kbody"><p class="dim">${esc(t(AC + 'Hint'))}</p><div class="kids">${cards}</div>
        <div class="acts"><label class="nm"><span>${esc(t(AC + 'NameLabel'))}</span><input maxlength="${d.maxLen}" placeholder="${esc(t(AC + 'NameHint'))}"></label>
          <button class="jb red" data-ok><span class="jd">${ico('shaking_hands')}</span><span class="jt"><b>${esc(t(AC + 'Confirm'))}</b><small>CONFIRM</small></span></button>
          ${d.later ? `<button class="jb blk" data-later><span class="jd">${ico('hand')}</span><span class="jt"><b>${esc(t(AC + 'Later'))}</b><small>LATER</small></span></button>` : ''}
          <small class="why"></small></div></div>`;
    const input = page.querySelector('input'), ok = page.querySelector('[data-ok]'), why = page.querySelector('.why');
    input.value = name;
    const sync = () => { const empty = !input.value.trim(); ok.disabled = empty; why.textContent = empty ? t(AC + 'NeedName') : ''; };
    input.oninput = () => { name = input.value; sync(); };
    input.onkeydown = e => { if (e.key === 'Enter') { e.preventDefault(); confirm(); } };
    ok.onclick = confirm;
    page.querySelector('[data-later]')?.addEventListener('click', () => action('child.cancel'));
    page.querySelectorAll('[data-kid]').forEach(b => b.onclick = () => select(+b.dataset.kid));
    sync();
    reportRects();
  }

  // 选中一张：名字框换成他的名字（同 Slate 选人卡）
  function select(k) {
    pick = k;
    name = data.candidates[k]?.name || '';
    render();
  }

  function confirm() {
    const n = (page.querySelector('input')?.value || '').trim();
    if (!n) return;
    action('child.confirm', pick + '|' + n);
  }

  function onKey(e) { if (!page.hidden) { e.stopPropagation(); if (e.key === 'Escape') { e.preventDefault(); if (data.later) action('child.cancel'); } } }

  ready.then(async () => {
    await needText(KEYS);
    subscribe('child', d => {
      data = d || { valid: false };
      if (!data.valid) {
        if (!page.hidden) { page.hidden = true; removeEventListener('keydown', onKey, true); delete document.body.dataset.page; action('page', ''); reportRects(); }
        lastPick = -1;
        return;
      }
      if (!isGame() && location.hash !== '#child') return;
      if (page.hidden) {
        page.hidden = false;
        pick = Math.max(0, data.pick); lastPick = data.pick; name = data.candidates[pick]?.name || '';
        addEventListener('keydown', onKey, true);
        document.body.dataset.page = 'child';
        action('page', 'child');
        render();
        action('focus');
        return;
      }
      if (data.pick !== lastPick) { lastPick = data.pick; if (data.pick >= 0) { select(data.pick); return; } }   // 开发命令挑的
      render();
    });
  });
}

export function mountOpening(root) {
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  mountCapital(root);
  mountChild(root);
  return {};
}

const CSS = `
.cap-hover { position: absolute; left: 0; top: 0; width: 300px; padding: 10px 14px; box-sizing: border-box; pointer-events: none; z-index: 25; font-size: 12px; }
.cap-hover .en { font-size: 10px; letter-spacing: 2px; color: var(--bone-dim); }
.cap-hover .kv { display: grid; grid-template-columns: 4.5em 1fr; gap: 2px 8px; margin: 6px 0; }
.cap-hover .kv .k { color: var(--bone-dim); } .cap-hover .why { margin: 0; color: var(--rose); } .cap-hover .ok { margin: 0; color: var(--mint, #8fd3a7); }
.cap-panel { position: absolute; left: 30px; top: 232px; width: 360px; padding: 14px 18px 16px; box-sizing: border-box; display: flex; flex-direction: column; gap: 8px; z-index: 6; }
.cap-panel .sec .ico { color: var(--gold); }
.cap-panel .dim, .cap-card .dim, .kid-page .dim { margin: 0; font-size: 13px; line-height: 1.6; color: var(--bone-dim); }
.cap-panel .btn, .cap-card .btn { display: inline-flex; align-items: center; gap: 8px; align-self: flex-start; height: 34px; padding: 0 14px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 13px; cursor: pointer; color: var(--bone); }
.cap-panel .btn .ico, .cap-card .btn .ico { color: var(--gold); }
.cap-card .btn.go { background: rgba(215,38,58,.85); border-color: var(--crimson); color: #fff; } .cap-card .btn.go .ico { color: #fff; }
.cap-card .btn:disabled { opacity: .5; cursor: not-allowed; }
.cap-card { position: absolute; width: 340px; padding: 12px 16px 14px; box-sizing: border-box; border-top: 2px solid var(--gold); display: flex; flex-direction: column; gap: 8px; z-index: 19; animation: cpIn .2s ease; }
@keyframes cpIn { from { opacity: 0; transform: translateY(6px); } to { opacity: 1; transform: none; } }
.cap-card .ttl { font-family: var(--f-display); font-size: 18px; }
.cap-card .kv { display: grid; grid-template-columns: 56px minmax(0,1fr); gap: 3px 10px; font-size: 13px; line-height: 1.5; }
.cap-card .kv .k { color: var(--bone-dim); }
.cap-card .nm, .kid-page .nm { display: flex; align-items: center; gap: 10px; font-size: 13px; color: var(--bone-dim); }
.cap-card .nm input, .kid-page .nm input { flex: 1; min-width: 0; height: 34px; padding: 0 10px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-faint); color: var(--bone); font: inherit; font-size: 14px; user-select: text; }
.cap-card .nm input:focus, .kid-page .nm input:focus { outline: none; border-color: var(--gold); }
.cap-card .acts, .kid-page .acts { display: flex; gap: 10px; align-items: center; flex-wrap: wrap; }
.cap-card .why, .kid-page .why { font-size: 12px; color: var(--rose); }
.kid-page { position: absolute; inset: 0; z-index: 19; background: rgba(11,7,9,.9); animation: cpIn .25s ease; }
.kid-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; box-sizing: border-box; }
.kid-page .phead .ghost { left: 340px; right: auto; bottom: 6px; font-size: 60px; }
.kid-page .kbody { position: absolute; left: 50%; top: 96px; bottom: 28px; width: min(1180px, calc(100% - 64px)); transform: translateX(-50%); display: flex; flex-direction: column; gap: 14px; }
.kid-page .kids { flex: 1; min-height: 0; display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 16px; }
.kid-page .kid { position: relative; display: flex; flex-direction: column; gap: 7px; padding: 16px 18px; border: 1px solid var(--bone-faint); background: rgba(20,14,18,.92); text-align: left; cursor: pointer; overflow: auto; color: var(--bone); }
.kid-page .kid:hover { border-color: var(--bone-line); }
.kid-page .kid.cur { border-color: var(--gold); box-shadow: 0 0 30px rgba(233,185,73,.15); }
.kid-page .face { height: 130px; display: flex; align-items: center; justify-content: center; background: radial-gradient(circle, rgba(143,115,230,.25), transparent 70%); }
.kid-page .face .ico { font-size: 96px; color: rgba(239,228,204,.7); }
.kid-page .kid > b { font-family: var(--f-display); font-size: 22px; }
.kid-page .kid.cur > b { color: var(--gold); }
.kid-page .rsn { display: flex; flex-direction: column; font-size: 13px; }
.kid-page .en { margin-top: 4px; }
.kid-page .attr { display: grid; grid-template-columns: 44px minmax(0,1fr) 40px; gap: 2px 8px; align-items: center; font-size: 12px; }
.kid-page .attr small { grid-column: 2 / 4; }
.kid-page small { font-size: 11px; color: var(--bone-dim); }
.kid-page small.high { color: var(--gold); } .kid-page small.top { color: var(--rose); }
.kid-page .bar { display: block; height: 6px; background: rgba(239,228,204,.1); }
.kid-page .bar > i { display: block; height: 100%; background: var(--bone-dim); }
.kid-page .bar.high > i { background: var(--gold); } .kid-page .bar.top > i { background: var(--crimson); }
.kid-page .acts .nm { width: 360px; }
`;
