// 网页界面层 ↔ 游戏的数据桥，网页这一头（第一版落地 L9a-1，2026-10-29）。游戏那一头：Source/XW/Private/UI/XWWebUI.cpp
//
// 游戏 → 网页：游戏调 window.__xw.receive(话题, 数据) / text(文字表) / result(编号, 结果) / dev(名字, 开关)
// 网页 → 游戏：window.ue.xw.hello / subscribe / unsubscribe / text / command / rects / log（UE 把函数名转成小写，调用是异步的）
//
// 在普通浏览器里打开（没有 window.ue）时走「预览」：话题读 mock/<话题>.json，文字读文字表 CSV（../Text/<语言>/*.csv），
// 方便不开游戏也能改样子。规矩：给玩家看的字一律 t(键)，不写死；网页处理了的键一律 preventDefault（不然会交回游戏）。

import { ICONS } from './icons.mjs';
import { ICONS2 } from './icons2.mjs';
import { ICONS3 } from './icons3.mjs';   // 批二样张用的（L9a-7 起）

const ALL_ICONS = { ...ICONS, ...ICONS2, ...ICONS3 };
export const ico = name => `<i class="ico"><svg viewBox="0 0 512 512" aria-hidden="true"><path fill="currentColor" d="${ALL_ICONS[name] || ''}"/></svg></i>`;

const listeners = new Map();   // 话题 → Set(回调)
const lastData = new Map();
const texts = {};
const textWaiters = [];
const pending = new Map();
const devHandlers = new Map();
let tagSeq = 0;
let mode = 'connecting';       // connecting · game · preview

const bridge = () => (window.ue && window.ue.xw) || null;

window.__xw = {
  receive(topic, data) { lastData.set(topic, data); (listeners.get(topic) || []).forEach(f => f(data)); },
  text(map) { Object.assign(texts, map); textWaiters.splice(0).forEach(f => f()); },
  result(tag, r) { const f = pending.get(tag); pending.delete(tag); if (f) f(r); },
  dev(name, on) { const f = devHandlers.get(name); if (f) f(on); }
};
window.__xw.last = lastData;
// 调试：报出视口某点上是哪个元素（XW.Web js window.__xw.probe('1420 127')；-ExecCmds 里不能有逗号，所以收一个字符串）
window.__xw.probe = s => { const [x, y] = String(s).split(' ').map(Number); const e = document.elementFromPoint(x, y);
  log('probe ' + s + ' -> ' + (e ? e.tagName + '.' + e.className + ' act=' + (e.closest('[data-act]')?.dataset.act || '') : 'none') + ' vw=' + innerWidth); };
// 整页面板（L9a-3 起）：游戏调 __xw.open('memorials') 打开、__xw.close('') 全关（Esc 落在游戏那边时）
const openHandlers = new Map();
window.__xw.open = (name, arg) => { const f = openHandlers.get(name); if (f) f(true, arg); };   // arg：页自己认的参数（如探索页看哪一处）
window.__xw.close = () => { openHandlers.forEach(f => f(false)); };
/** 登记一个整页面板的开关 */
export function onOpen(name, fn) { openHandlers.set(name, fn); }   // 调试：最近一次收到的各话题（XW.Web js 里看）

export const isGame = () => mode === 'game';

/** 文字：t('键', { Name: '…' })；没拿到的键先显示键本身 */
export function t(key, params) {
  let s = texts[key] ?? key;
  if (params) for (const k in params) s = s.split('{' + k + '}').join(params[k]);
  return s;
}

/** 声明要用的文字键；拿到后 resolve */
export async function needText(keys) {
  await ready;
  const missing = keys.filter(k => !(k in texts));
  if (!missing.length) return;
  return new Promise(res => {
    textWaiters.push(res);
    if (mode === 'game') bridge().text(JSON.stringify(missing));
    else if (mode === 'preview') previewText().then(() => window.__xw.text({}));
  });
}

/** 订阅话题；返回取消订阅的函数 */
export function subscribe(topic, fn) {
  if (!listeners.has(topic)) listeners.set(topic, new Set());
  const set = listeners.get(topic);
  set.add(fn);
  if (set.size === 1) sendSubscribe(topic, true);
  if (lastData.has(topic)) fn(lastData.get(topic));
  return () => { set.delete(fn); if (!set.size) { listeners.delete(topic); lastData.delete(topic); sendSubscribe(topic, false); } };
}

function sendSubscribe(topic, on) {
  if (mode === 'game') on ? bridge().subscribe(topic) : bridge().unsubscribe(topic);
  else if (mode === 'preview' && on) previewTopic(topic);
}

/** 下一条指令（字段同开发命令 XW.Cmd）；返回 {ok, code, text} */
export function command(cmd) {
  const tag = 'c' + (++tagSeq);
  return new Promise(res => {
    pending.set(tag, res);
    if (mode === 'game') bridge().command(JSON.stringify(cmd), tag);
    else window.__xw.result(tag, { ok: true, code: 'Preview', text: 'preview: ' + JSON.stringify(cmd) });
  });
}

/** 开发命令 XW.Web demo <名字> 打开 / 关掉的东西 */
export function onDev(name, fn) { devHandlers.set(name, fn); }

/** 只改界面的动作（开 Slate 面板、点通知、结束回合按钮……）；预览时打到控制台 */
export function action(name, arg = '') { if (mode === 'game') bridge().action(name, String(arg)); else console.log('action', name, arg); }

export function log(text) { if (mode === 'game') bridge().log(String(text)); else console.log(text); }

/* ---------- 可点区域与模糊区域：标了 data-hit / data-blur 的元素，按视口比例报给游戏 ---------- */
let rectQueued = false, lastRects = '';
export function reportRects() {
  if (rectQueued) return;
  rectQueued = true;
  requestAnimationFrame(() => {
    rectQueued = false;
    const W = innerWidth, H = innerHeight;
    const pick = sel => [...document.querySelectorAll(sel)].filter(el => el.offsetParent !== null).map(el => {
      const r = el.getBoundingClientRect();
      return [r.left / W, r.top / H, r.width / W, r.height / H].map(v => Math.round(v * 10000) / 10000);
    }).filter(r => r[2] > 0 && r[3] > 0);
    const json = JSON.stringify({ hit: pick('[data-hit]'), blur: pick('[data-blur]') });
    if (json === lastRects) return;
    lastRects = json;
    if (mode === 'game') bridge().rects(json);
  });
}
addEventListener('resize', reportRects);
new MutationObserver(reportRects).observe(document.documentElement, { subtree: true, childList: true, attributes: true, attributeFilter: ['class', 'style', 'hidden'] });
document.addEventListener('transitionend', reportRects);
document.addEventListener('animationend', reportRects);

/* ---------- 下拉框（2026-11-02）：网页里一律用这个，不用原生 <select> ----------
   原生 <select> 的弹窗在 CEF 显卡加速下关掉时引擎崩溃（SWebBrowserView::GetPopupRenderTransform 读失效的弹窗指针）。
   dropHtml(属性串, [{v, label}], 当前值) 拼一个；bindDrops(根, (元素, 值) => …) 绑上，选了才回调；元素的 dataset.value 是当前值 */
const escDrop = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
export function dropHtml(attrs, options, value) {
  const cur = options.find(o => String(o.v) === String(value)) || options[0] || { v: '', label: '' };
  return `<span class="xdrop" ${attrs} data-value="${escDrop(cur.v)}"><button type="button" class="xd-btn"><span class="xd-cur">${escDrop(cur.label)}</span><i class="xd-caret"></i></button>`
    + `<span class="xd-list" data-hit hidden>${options.map(o => `<button type="button" class="xd-opt" data-v="${escDrop(o.v)}" aria-selected="${String(o.v) === String(cur.v)}">${escDrop(o.label)}</button>`).join('')}</span></span>`;
}
let dropOpen = null, dropList = null;   // 开着的那个下拉框与它的列表（开着时列表挪到 body 下，免得被面板的 overflow、clip-path 裁掉）
const inDrop = t => !!dropOpen && (dropOpen.contains(t) || dropList.contains(t));
function closeDrop() {
  if (!dropOpen) return;
  dropList.hidden = true;
  dropOpen.appendChild(dropList);
  dropOpen.classList.remove('open');
  dropOpen = dropList = null;
  reportRects();
}
export function bindDrops(root, onChange) {
  root.querySelectorAll('.xdrop').forEach(d => {
    const list = d.querySelector('.xd-list');
    d.querySelector('.xd-btn').onclick = e => {
      e.stopPropagation();
      if (dropOpen === d) { closeDrop(); return; }
      closeDrop();
      const r = d.getBoundingClientRect();
      document.body.appendChild(list);
      list.hidden = false;   // 下面放不下就往上开
      const h = list.offsetHeight, below = innerHeight - r.bottom;
      list.style.left = Math.max(4, Math.min(r.left, innerWidth - list.offsetWidth - 4)) + 'px';
      list.style.top = (below < h + 8 && r.top > below ? r.top - h - 2 : r.bottom + 2) + 'px';
      list.style.minWidth = r.width + 'px';
      d.classList.add('open');
      dropOpen = d; dropList = list;
      reportRects();
    };
    list.querySelectorAll('.xd-opt').forEach(o => o.onclick = e => {
      e.stopPropagation();
      closeDrop();
      if (o.dataset.v === d.dataset.value) return;
      d.dataset.value = o.dataset.v;
      d.querySelector('.xd-cur').textContent = o.textContent;
      list.querySelectorAll('.xd-opt').forEach(x => x.setAttribute('aria-selected', String(x === o)));
      onChange(d, o.dataset.v);
    });
  });
}
document.addEventListener('pointerdown', e => { if (dropOpen && !inDrop(e.target)) closeDrop(); }, true);
addEventListener('keydown', e => { if (dropOpen && e.key === 'Escape') { e.preventDefault(); e.stopImmediatePropagation(); closeDrop(); } }, true);   // 先关列表，别让面板的 Esc 连页关掉
addEventListener('resize', closeDrop);
document.addEventListener('scroll', e => { if (dropOpen && !inDrop(e.target)) closeDrop(); }, true);   // 面板滚了，fixed 的列表会错位

/* ---------- 连上游戏；连不上就进预览 ---------- */
export const ready = new Promise(res => {
  const t0 = performance.now();
  const tryConnect = () => {
    if (bridge()) {
      mode = 'game';
      bridge().hello();
      for (const topic of listeners.keys()) bridge().subscribe(topic);
      reportRects();
      res(mode);
    } else if (performance.now() - t0 > 1500 && !/[?&]ingame\b/.test(location.search)) {
      mode = 'preview';
      document.body.classList.add('preview');
      for (const topic of listeners.keys()) previewTopic(topic);
      res(mode);
    } else setTimeout(tryConnect, 100);
  };
  tryConnect();
});

/* ---------- 预览：示例话题与文字表 ---------- */
async function previewTopic(topic) {
  try { const r = await fetch(`mock/${topic}.json`); if (r.ok) window.__xw.receive(topic, await r.json()); } catch (e) { console.warn('mock', topic, e); }
}
let textLoaded = null;
function previewText() {
  const lang = new URLSearchParams(location.search).get('lang') || 'zh-Hans';
  textLoaded ||= Promise.all(['Panels', 'Web', 'Game'].map(f => fetch(`../Text/${lang}/${f}.csv`).then(r => r.ok ? r.text() : '').catch(() => ''))).then(list => {
    for (const csv of list) for (const line of csv.split(/\r?\n/)) {
      if (!line || line[0] === '#' || line.startsWith('Key,')) continue;
      const i = line.indexOf(',');
      if (i > 0) texts[line.slice(0, i)] = line.slice(i + 1).replace(/^"|"$/g, '');
    }
  });
  return textLoaded;
}
