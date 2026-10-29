// 开局向导（第一版落地 L9a-15 O1，用户定 2 甲）：照批三样张（RawAssets/UIProto/batch3.html 的 #shell 右边「开局向导」）——左参数、右预览。
// 两页：地图（常用几项在上，其余按参数表分组折进「细调」；藏起来的不列）、美术（光照与天空、美术参数；右边露出 3D 地图，镜头能动）。
// 数据：话题 wizard（UI/XWWebWizard.cpp）。回游戏：wizard.set 键 值 · rset 键 值 · seed · regen · view ±1 · page n · look n · rdefaults · start · back；网页起来了报 wizard.ready。
// 拖滑块时不等话题推回来：输入框自己先变，停 0.15 秒才发；话题推回来时正在拖、正在打字的那一项不覆盖。
import { t, needText, subscribe, action, ico, reportRects, ready } from '../xw.mjs';

const KEYS = [...['WizardTitle', 'Start', 'Back', 'PreviewHint'].map(k => 'NewGameWizard.' + k),
  ...['RandomSeed', 'Regenerate', 'ResetDefaults', 'Generating', 'ValidOk'].map(k => 'MapGenPage.' + k),
  ...['Common', 'Fine', 'Hidden', 'Looks', 'Render', 'TabMap', 'TabLook'].map(k => 'Web.Wizard.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

export function mountWizard(root) {
  const page = document.createElement('section');
  page.className = 'wiz-page';
  page.hidden = true;
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = null, built = '', readySent = false, dragging = null;
  const timers = new Map();
  const openGroups = new Set();

  const fmt = (v, isInt, min, max) => isInt ? String(Math.round(v)) : (max - min >= 10 ? v.toFixed(1) : max - min >= 1 ? v.toFixed(2) : v.toFixed(3));
  const step = (isInt, min, max) => isInt ? 1 : (max - min) / 200;

  function paramRow(e, act) {
    return `<label class="prm ${e.hidden ? 'hid' : ''}" data-key="${esc(e.key)}" data-act="${act}"><span>${esc(e.label)}</span>
      <input type="range" min="${e.min}" max="${e.max}" step="${step(e.int, e.min, e.max)}" value="${e.value}">
      <input type="number" min="${e.min}" max="${e.max}" step="${step(e.int, e.min, e.max)}" value="${fmt(e.value, e.int, e.min, e.max)}"></label>`;
  }

  function renderParam(e, act) {
    if (e.kind === 'bool') return `<label class="prm" data-key="${esc(e.key)}" data-act="${act}" data-kind="bool"><span>${esc(e.label)}</span><span class="seg2">${[1, 0].map(v => `<button data-v="${v}" aria-pressed="${Math.round(e.value) === v}">${v ? 'ON' : 'OFF'}</button>`).join('')}</span></label>`;
    if (e.kind === 'enum') return `<label class="prm" data-key="${esc(e.key)}" data-act="${act}" data-kind="enum"><span>${esc(e.label)}</span><span class="seg2">${e.options.map((o, i) => `<button data-v="${i}" aria-pressed="${Math.round(e.value) === i}">${esc(o)}</button>`).join('')}</span></label>`;
    return paramRow({ ...e, int: e.int ?? e.kind === 'int' }, act);
  }

  const groupHtml = (g, i, prefix, act) => `<details class="grp" data-g="${prefix}${i}" ${openGroups.has(prefix + i) ? 'open' : ''}><summary>${esc(g.title)}</summary>${g.entries.map(e => renderParam(e, act)).join('')}</details>`;

  function build() {
    const d = data;
    const look = d.page === 1;
    const left = look
      ? `<div class="sec">${ico('stars')}<b>${esc(t('Web.Wizard.Looks'))}</b><span class="dots"></span></div>
         <div class="looks">${d.looks.map(l => `<button class="look ${l.cur ? 'cur' : ''}" data-look="${l.v}">${esc(l.label)}</button>`).join('')}</div>
         <div class="sec">${ico('div')}<b>${esc(t('Web.Wizard.Render'))}</b><span class="dots"></span></div>
         ${d.render.map((g, i) => groupHtml(g, i, 'r', 'rset')).join('')}
         <button class="btn" data-a="rdefaults">${ico('hand')}${esc(t('MapGenPage.ResetDefaults'))}</button>`
      : `<div class="sec">${ico('compass')}<b>${esc(t('Web.Wizard.Common'))}</b><span class="en">NEW WORLD</span><span class="dots"></span></div>
         ${d.common.map(e => paramRow(e, 'set')).join('')}
         <div class="sec">${ico('menu')}<b>${esc(t('Web.Wizard.Fine'))}</b><span class="dots"></span></div>
         ${d.groups.map((g, i) => groupHtml(g, i, 'm', 'set')).join('')}
         ${d.allParams ? `<p class="dim">${esc(t('Web.Wizard.Hidden'))}</p>` : ''}`;
    const right = look
      ? `<div class="lookhint"><span class="en">PREVIEW · 3D</span><span data-f="previewStatus"></span></div>`
      : `<div class="preview glass cut-br" data-blur data-hit><div class="vbar"><button class="btn" data-view="-1">‹</button><span data-f="view"></span><button class="btn" data-view="1">›</button></div>
           <div class="img"><img data-f="preview" alt=""><span class="gen" data-f="generating">${esc(t('MapGenPage.Generating'))}</span></div>
           <pre class="stats" data-f="stats"></pre></div>`;
    page.innerHTML = `<header class="phead glass" data-hit><span class="hico">${ico('compass')}</span><span><h1>${esc(t('NewGameWizard.WizardTitle'))}</h1><span class="en">NEW GAME · WIZARD</span></span><span class="ghost">GENESIS</span>
        <span class="tabs">${[t('Web.Wizard.TabMap'), t('Web.Wizard.TabLook')].map((n, i) => `<button class="tab" data-page="${i}" aria-selected="${d.page === i}">${esc(n)}</button>`).join('')}</span></header>
      <div class="left glass cut-br ${look ? 'narrow' : ''}" data-hit data-blur>${left}</div>${right}
      <footer class="foot glass" data-hit><button class="jb red" data-a="start"><span class="jd">${ico('foot')}</span><span class="jt"><b>${esc(t('NewGameWizard.Start'))}</b><small>START</small></span></button>
        ${look ? '' : `<button class="jb blk" data-a="seed"><span class="jd">${ico('dice_six_faces_six')}</span><span class="jt"><b>${esc(t('MapGenPage.RandomSeed'))}</b><small>REROLL</small></span></button>`}
        <button class="btn" data-a="back">${ico('hand')}${esc(t('NewGameWizard.Back'))}</button><small class="why" data-f="why"></small></footer>`;
    bind();
  }

  function bind() {
    page.querySelectorAll('[data-page]').forEach(b => b.onclick = () => action('wizard.page', b.dataset.page));
    page.querySelectorAll('[data-a]').forEach(b => b.onclick = () => action('wizard.' + b.dataset.a));
    page.querySelectorAll('[data-view]').forEach(b => b.onclick = () => action('wizard.view', b.dataset.view));
    page.querySelectorAll('[data-look]').forEach(b => b.onclick = () => action('wizard.look', b.dataset.look));
    page.querySelectorAll('details.grp').forEach(g => g.ontoggle = () => { if (g.open) openGroups.add(g.dataset.g); else openGroups.delete(g.dataset.g); reportRects(); });
    page.querySelectorAll('.prm').forEach(row => {
      const key = row.dataset.key, act = row.dataset.act;
      const send = v => { clearTimeout(timers.get(key)); timers.set(key, setTimeout(() => { timers.delete(key); action('wizard.' + act, key + ' ' + v); }, 150)); };
      if (row.dataset.kind) { row.querySelectorAll('button').forEach(b => b.onclick = e => { e.preventDefault(); action('wizard.' + act, key + ' ' + b.dataset.v); }); return; }
      const [range, num] = row.querySelectorAll('input');
      range.oninput = () => { num.value = range.value; send(range.value); };
      range.onpointerdown = () => { dragging = key; };
      range.onpointerup = () => { dragging = null; };
      num.onchange = () => { range.value = num.value; send(num.value); };
    });
  }

  // 话题推回来：只更新值、预览与状态，结构不变就不重画（免得打断拖动、折叠状态）
  function update() {
    const d = data;
    const sig = JSON.stringify([d.page, d.allParams, d.common.map(e => e.key), d.groups.map(g => g.entries.map(e => e.key)), d.render.map(g => g.entries.map(e => e.key)), d.looks.map(l => l.cur)]);
    if (sig !== built) { built = sig; build(); }
    const values = new Map();
    [...d.common, ...d.groups.flatMap(g => g.entries)].forEach(e => values.set('set:' + e.key, e));
    d.render.flatMap(g => g.entries).forEach(e => values.set('rset:' + e.key, e));
    page.querySelectorAll('.prm').forEach(row => {
      const e = values.get(row.dataset.act + ':' + row.dataset.key);
      if (!e || row.dataset.key === dragging || timers.has(row.dataset.key)) return;   // 正在拖、刚改还没发出去的不覆盖
      if (row.dataset.kind) { row.querySelectorAll('button').forEach(b => b.setAttribute('aria-pressed', String(Math.round(e.value) === Number(b.dataset.v)))); return; }
      const [range, num] = row.querySelectorAll('input');
      if (document.activeElement !== num) { const isInt = e.int ?? e.kind === 'int'; range.value = e.value; num.value = fmt(e.value, isInt, e.min, e.max); }
    });
    const f = n => page.querySelector(`[data-f="${n}"]`);
    if (f('view')) f('view').textContent = d.view;
    if (f('preview') && d.preview && f('preview').getAttribute('src') !== d.preview) f('preview').setAttribute('src', d.preview);
    if (f('generating')) f('generating').hidden = !d.generating;
    if (f('stats')) f('stats').textContent = d.stats;
    if (f('previewStatus')) f('previewStatus').textContent = d.previewStatus;
    f('why').textContent = d.canStart ? t('MapGenPage.ValidOk') : d.why;
    f('why').classList.toggle('ok', !!d.canStart);
    page.querySelector('[data-a="start"]').disabled = !d.canStart;
    reportRects();
  }

  function onKey(e) {
    if (page.hidden) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); action('wizard.back'); }
  }

  ready.then(async () => {
    await needText(KEYS);
    subscribe('wizard', d => {
      if (!d || !d.valid) { page.hidden = true; return; }
      data = d;
      if (page.hidden) { page.hidden = false; addEventListener('keydown', onKey, true); }
      update();
      if (!readySent) { readySent = true; action('wizard.ready'); }   // 网页起来了：游戏撤掉 Slate 向导
    });
  });
  return {};
}

const CSS = `
.wiz-page { position: absolute; inset: 0; pointer-events: none; }
.wiz-page > * { pointer-events: auto; }
.wiz-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; box-sizing: border-box; }
.wiz-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.wiz-page .tabs { margin-left: auto; display: flex; gap: 6px; }
.wiz-page .tab { height: 36px; padding: 0 18px; border: 1px solid var(--bone-faint); background: transparent; cursor: pointer; font-family: var(--f-display); font-size: 15px; letter-spacing: 3px; color: var(--bone); }
.wiz-page .tab[aria-selected="true"] { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.wiz-page .left { position: absolute; left: 30px; top: 92px; bottom: 92px; width: 520px; padding: 14px 18px; box-sizing: border-box; overflow: auto; display: flex; flex-direction: column; gap: 6px; }
.wiz-page .left.narrow { width: 460px; }
.wiz-page .sec { margin-top: 6px; } .wiz-page .sec .ico { color: var(--gold); }
.wiz-page .prm { display: grid; grid-template-columns: 150px minmax(0,1fr) 76px; gap: 10px; align-items: center; font-size: 13px; min-height: 30px; }
.wiz-page .prm.hid span:first-child { color: var(--rose); }
.wiz-page .prm > span:first-child { color: var(--bone-dim); }
.wiz-page .prm[data-kind] { grid-template-columns: 150px minmax(0,1fr); }
.wiz-page .prm input[type=range] { width: 100%; accent-color: var(--gold); }
.wiz-page .prm input[type=number] { height: 28px; padding: 0 6px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-faint); color: var(--bone); font: inherit; font-family: var(--f-tech); font-size: 12px; user-select: text; width: 100%; box-sizing: border-box; }
.wiz-page .grp summary { cursor: pointer; padding: 6px 0; font-family: var(--f-display); font-size: 14px; color: var(--bone); }
.wiz-page .grp[open] summary { color: var(--gold); }
.wiz-page .grp .prm { margin-left: 10px; }
.wiz-page .seg2 { display: inline-flex; flex-wrap: wrap; border: 1px solid var(--bone-faint); justify-self: start; }
.wiz-page .seg2 button { height: 28px; padding: 0 10px; border: 0; background: transparent; cursor: pointer; font-size: 12px; color: var(--bone); }
.wiz-page .seg2 button[aria-pressed="true"] { background: rgba(233,185,73,.15); color: var(--gold); }
.wiz-page .looks { display: grid; grid-template-columns: 1fr 1fr; gap: 6px; }
.wiz-page .look { height: 34px; padding: 0 10px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); cursor: pointer; color: var(--bone); font-size: 13px; text-align: left; }
.wiz-page .look.cur { border-color: var(--gold); color: var(--gold); }
.wiz-page .preview { position: absolute; left: 580px; right: 30px; top: 92px; bottom: 92px; padding: 14px 18px; box-sizing: border-box; display: flex; flex-direction: column; gap: 10px; background: rgba(20,14,18,.9); }
.wiz-page .vbar { display: flex; align-items: center; gap: 10px; font-family: var(--f-display); }
.wiz-page .img { position: relative; flex: 1; min-height: 0; display: flex; align-items: center; justify-content: center; background: #0b0709; border: 1px solid var(--bone-faint); }
.wiz-page .img img { max-width: 100%; max-height: 100%; image-rendering: pixelated; }
.wiz-page .gen { position: absolute; left: 12px; top: 10px; font-size: 13px; color: var(--gold); }
.wiz-page .stats { margin: 0; font-family: var(--f-tech); font-size: 11px; line-height: 1.5; color: var(--bone-dim); white-space: pre-wrap; max-height: 120px; overflow: auto; }
.wiz-page .lookhint { position: absolute; right: 30px; bottom: 100px; display: flex; flex-direction: column; align-items: flex-end; gap: 4px; padding: 8px 14px; background: rgba(11,7,9,.7); font-size: 13px; }
.wiz-page .foot { position: absolute; left: 0; right: 0; bottom: 0; height: 76px; padding: 0 30px; box-sizing: border-box; display: flex; align-items: center; gap: 12px; }
.wiz-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 34px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 13px; cursor: pointer; color: var(--bone); align-self: flex-start; }
.wiz-page .btn .ico { color: var(--gold); }
.wiz-page .foot .btn { align-self: center; }
.wiz-page .why { font-size: 13px; color: var(--rose); } .wiz-page .why.ok { color: var(--mint); }
.wiz-page .dim { margin: 4px 0; font-size: 12px; color: var(--rose); }
`;
