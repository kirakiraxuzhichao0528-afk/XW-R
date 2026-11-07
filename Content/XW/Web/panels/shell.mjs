// 外壳：主菜单（前台）与暂停菜单（局内 Esc）共用（第一版落地 L9a-15 O1、O2）：照批三样张（RawAssets/UIProto/batch3.html 的 #shell、#settings）。
// 左边竖排菜单（标题、按钮带图标与英文），右边换着显示读档、存档、设置、光照与天空；退出、删除、覆盖先确认；数据表有错时弹错误列表；切关卡前「正在进入……」。
// 数据：话题 shell（UI/XWWebShell.cpp），一直订着；局内只在暂停菜单开着时 valid。回游戏：shell.view 页 · continue / resume / new / workshop / front / quit ·
// load 路径 · delete 路径 · save 旧档路径|名字 · look 序号 · apply 设置JSON · keep / revert（显示模式确认）· key 密钥（不进日志）。
// 话题 prefs：减少动态（body.reduce-motion，网页不放动效）、心声气泡。
import { t, needText, subscribe, action, ico, reportRects, ready, isGame, dropHtml, bindDrops } from '../xw.mjs';

const KEYS = [
  ...['Continue', 'ContinueHint', 'NewGame', 'Load', 'Settings', 'Workshop', 'Quit', 'QuitTitle', 'QuitMsg', 'QuitConfirm', 'GameTitle', 'Loading', 'NoSaves',
    'DataErrorsTitle', 'DataErrorsHint', 'DataErrorsBack'].map(k => 'MainMenu.' + k),
  ...['Resume', 'Save', 'Load', 'Looks', 'LooksTitle', 'Settings', 'ToFront', 'Quit', 'QuitTitle', 'QuitMsg', 'QuitConfirm', 'Back', 'PauseTitle'].map(k => 'GameUI.' + k),
  ...['Title', 'Load', 'Delete', 'DeleteTitle', 'DeleteMsg', 'DeleteConfirm', 'Empty', 'Back'].map(k => 'LoadPage.' + k),
  ...['Title', 'NewSave', 'NameLabel', 'Save', 'Overwrite', 'OverwriteMsg', 'DeleteMsg', 'Delete', 'ConfirmTitle', 'ConfirmOk', 'Target', 'Back'].map(k => 'SavePage.' + k),
  ...['Title', 'Apply', 'Defaults', 'Back', 'Language', 'Resolution', 'WindowMode', 'Quality', 'VSync', 'UIScale', 'Autosave', 'AutosaveNote', 'Tutorial', 'LLM', 'ApiKey',
    'SaveKey', 'KeyHint', 'On', 'Off', 'TabDisplay', 'TabInterface', 'TabGame', 'TabKeys', 'KeysNote', 'KeepTitle', 'KeepMsg', 'Keep', 'Revert', 'EditorNote'].map(k => 'Settings.' + k),
  ...['ReduceMotion', 'QuickAnimations', 'Bubbles', 'LLMLanguage', 'Endpoint', 'EndpointHint', 'EndpointUsed', 'Status', 'StatusLine', 'StatusOk', 'StatusNo', 'StatusOff'].map(k => 'Web.Settings.' + k),
  'Web.Shell.Subtitle',
];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

// 菜单按钮：键 → 图标、英文；名字前台与局内各用各的文字键
const ITEMS = {
  continue: ['hourglass', 'CONTINUE', 'MainMenu.Continue'], resume: ['hourglass', 'CONTINUE', 'GameUI.Resume'],
  new: ['foot', 'NEW GAME', 'MainMenu.NewGame'], load: ['scroll', 'LOAD', 'MainMenu.Load'], save: ['quill', 'SAVE', 'GameUI.Save'],
  looks: ['stars', 'LIGHT & SKY', 'GameUI.LooksTitle'], workshop: ['hammer_drop', 'WORKSHOP', 'MainMenu.Workshop'], settings: ['menu', 'SETTINGS', 'MainMenu.Settings'],
  front: ['castle', 'MAIN MENU', 'GameUI.ToFront'], quit: ['wooden_door', 'QUIT', 'MainMenu.Quit'],
};
const VIEWS = ['load', 'save', 'settings', 'looks'];

export function mountShell(root, mode) {
  const page = document.createElement('section');
  page.className = 'shell-page ' + mode;
  page.hidden = true;
  page.setAttribute('data-hit', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, pick = '', modal = null, pending = null, pendingSerial = -1, readySent = false, lastView = '', saveName = null;

  const btn = (cls, icon, label, en, attrs = '') => `<button class="jb ${cls}" ${attrs}><span class="jd">${ico(icon)}</span><span class="jt"><b>${esc(label)}</b><small>${en}</small></span></button>`;
  const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;
  const seg = (name, options, value) => `<span class="seg2" data-seg="${name}">${options.map(o => `<button aria-pressed="${String(o.v) === String(value)}" data-v="${esc(o.v)}">${esc(o.label)}</button>`).join('')}</span>`;
  const sel = (name, options, value) => dropHtml(`data-sel="${name}"`, options, value);   // 不用原生 <select>（xw.mjs dropHtml）
  const onOff = () => [{ v: 'true', label: t('Settings.On') }, { v: 'false', label: t('Settings.Off') }];

  function menuHtml(d) {
    return `<nav class="menu"><div class="title">${esc(d.inGame ? t('GameUI.PauseTitle') : t('MainMenu.GameTitle'))}<small>${esc(t('Web.Shell.Subtitle'))}</small></div>
      ${d.menu.map(m => { const [icon, en, key] = ITEMS[m.k] || ['menu', '', m.k]; const label = d.inGame && m.k === 'load' ? t('GameUI.Load') : d.inGame && m.k === 'quit' ? t('GameUI.Quit') : t(key);
        return `<button class="mbtn2 ${m.k === d.view ? 'cur' : ''}" data-m="${m.k}" ${m.on ? '' : 'disabled'} title="${esc(m.hint)}">${ico(icon)}${esc(label)}<small>${en}</small></button>`; }).join('')}
      ${d.notice ? `<p class="notice">${esc(d.notice)}</p>` : ''}</nav>`;
  }

  function savesHtml(d) {
    const rows = (d.saves || []).map(s => `<div class="save ${s.path === pick ? 'cur' : ''} ${s.ok ? '' : 'bad'}" data-path="${esc(s.path)}"><span class="thumb">${ico('scroll')}</span>
        <span><b>${esc(s.name)}</b><small>${esc(s.info)} · ${esc(s.map)}</small></span><span class="dim num">${esc(s.time)}<small>${esc(s.version)}</small></span></div>`).join('');
    if (d.view === 'load') {
      const cur = (d.saves || []).find(s => s.path === pick);
      return `${sec('scroll', t('LoadPage.Title'), 'LOAD')}<div class="slots3">${rows || `<p class="dim">${esc(t('LoadPage.Empty'))}</p>`}</div>
        <div class="acts">${btn('red', 'scroll', t('LoadPage.Load'), 'LOAD', `data-a="load" ${cur && cur.ok ? '' : 'disabled'}`)}
          <button class="btn" data-a="delete" ${cur ? '' : 'disabled'}>${ico('hand')}${esc(t('LoadPage.Delete'))}</button><button class="btn" data-a="back">${ico('hand')}${esc(t('LoadPage.Back'))}</button></div>`;
    }
    const cur = (d.saves || []).find(s => s.path === pick);
    const name = saveName ?? (cur ? cur.name : d.defaultName);
    return `${sec('quill', t('SavePage.Title'), 'SAVE')}<div class="slots3"><div class="save new ${pick ? '' : 'cur'}" data-path=""><span class="thumb">${ico('quill')}</span><span><b>${esc(t('SavePage.NewSave'))}</b></span></div>${rows}</div>
      <div class="form"><label>${esc(t('SavePage.NameLabel'))}</label><input data-name maxlength="40" value="${esc(name)}"></div>
      <div class="acts">${btn('red', 'quill', pick ? t('SavePage.Overwrite') : t('SavePage.Save'), 'SAVE', 'data-a="save"')}
        <button class="btn" data-a="sdelete" ${cur ? '' : 'disabled'}>${ico('hand')}${esc(t('SavePage.Delete'))}</button><button class="btn" data-a="back">${ico('hand')}${esc(t('SavePage.Back'))}</button>
        <small class="why">${esc(d.saveError)}</small></div>`;
  }

  function settingsHtml(d) {
    const s = d.settings, p = pending, o = s.options, l = s.llm;
    const dirty = JSON.stringify(p) !== JSON.stringify(s.cur);
    const res = o['resolutions' + p.windowMode] || [];
    const status = !p.llm ? t('Web.Settings.StatusOff') : l.available ? t('Web.Settings.StatusOk') : t('Web.Settings.StatusNo');
    return `<div class="cols"><div class="col">
        ${sec('scroll', t('Settings.Language'), 'LANGUAGE')}
        <div class="form"><label>${esc(t('Settings.Language'))}</label>${seg('language', o.languages, p.language)}
          <label>${esc(t('Web.Settings.LLMLanguage'))}</label>${seg('llmLanguage', o.llmLanguages, p.llmLanguage)}</div>
        ${sec('div', t('Settings.TabDisplay'), 'DISPLAY')}
        <div class="form"><label>${esc(t('Settings.Resolution'))}</label>${sel('resolution', res, p.resolution)}
          <label>${esc(t('Settings.WindowMode'))}</label>${seg('windowMode', o.windowModes, p.windowMode)}
          <label>${esc(t('Settings.Quality'))}</label>${seg('quality', o.qualities, p.quality)}
          <label>${esc(t('Settings.VSync'))}</label>${seg('vsync', onOff(), p.vsync)}
          <label>${esc(t('Settings.UIScale'))}</label>${sel('uiScale', o.uiScales, p.uiScale)}
          <label>${esc(t('Web.Settings.ReduceMotion'))}</label>${seg('reduceMotion', onOff(), p.reduceMotion)}
          <label>${esc(t('Web.Settings.QuickAnimations'))}</label>${seg('quickAnimations', onOff(), p.quickAnimations)}
          <label>${esc(t('Web.Settings.Bubbles'))}</label>${seg('voiceBubbles', o.voiceBubbles, p.voiceBubbles)}
          ${s.editor ? `<label></label><small class="dim">${esc(t('Settings.EditorNote'))}</small>` : ''}</div>
        ${sec('hourglass', t('Settings.TabGame'), 'GAME')}
        <div class="form"><label>${esc(t('Settings.Autosave'))}</label>${sel('autosave', o.autosaves, p.autosave)}<label></label><small class="dim">${esc(t('Settings.AutosaveNote'))}</small>
          ${'tutorial' in p ? `<label>${esc(t('Settings.Tutorial'))}</label>${seg('tutorial', onOff(), p.tutorial)}` : ''}</div>
      </div><div class="col">
        ${sec('voice', t('Settings.LLM'), 'LANGUAGE MODEL')}
        <div class="form"><label>${esc(t('Settings.LLM'))}</label>${seg('llm', onOff(), p.llm)}
          <label>${esc(t('Web.Settings.Endpoint'))}</label><input data-text="llmEndpoint" value="${esc(p.llmEndpoint)}" placeholder="${esc(t('Web.Settings.EndpointHint'))}">
          <label></label><small class="dim">${esc(t('Web.Settings.EndpointUsed', { Endpoint: l.endpoint, Model: l.model }))}</small>
          <label>${esc(t('Settings.ApiKey'))}</label><span class="keyrow"><input type="password" data-key placeholder="${esc(t('Settings.KeyHint'))}"><button class="btn" data-a="key">${ico('waxseal')}${esc(t('Settings.SaveKey'))}</button></span>
          <label></label><small class="dim">${esc(l.key)}</small>
          <label>${esc(t('Web.Settings.Status'))}</label><span class="status"><span><i class="${p.llm && l.available ? '' : 'off'}"></i>${esc(status)}</span><span>${esc(t('Web.Settings.StatusLine', { InFlight: l.inFlight, Queued: l.queued }))}</span></span></div>
        <details class="keys"><summary>${ico('menu')}${esc(t('Settings.TabKeys'))}</summary><div class="klist">${s.keys.map(k => `<b>${esc(k.v)}</b><span>${esc(k.label)}</span>`).join('')}</div><small class="dim">${esc(t('Settings.KeysNote'))}</small></details>
        <div class="acts">${btn('red', 'waxseal', t('Settings.Apply'), 'APPLY', `data-a="apply" ${dirty ? '' : 'disabled'}`)}
          <button class="btn" data-a="defaults">${ico('hand')}${esc(t('Settings.Defaults'))}</button><button class="btn" data-a="back">${ico('hand')}${esc(t('Settings.Back'))}</button></div>
      </div></div>`;
  }

  function looksHtml(d) {
    return `${sec('stars', t('GameUI.LooksTitle'), 'LIGHT & SKY')}<div class="looks">${(d.looks || []).map(l => `<button class="look ${l.cur ? 'cur' : ''}" data-look="${l.v}">${ico('stars')}${esc(l.label)}</button>`).join('')}</div>
      <div class="acts"><button class="btn" data-a="back">${ico('hand')}${esc(t('GameUI.Back'))}</button></div>`;
  }

  function modalHtml() {
    if (data.loading) return `<div class="veil"><div class="loading">${esc(data.loading)}</div></div>`;
    if (data.errors && data.errors.length) return `<div class="veil"><div class="mcard glass"><b>${esc(t('MainMenu.DataErrorsTitle'))}</b><p class="dim">${esc(t('MainMenu.DataErrorsHint', { Count: data.errors.length }))}</p>
      <ul class="errs">${data.errors.map(e => `<li>${esc(e)}</li>`).join('')}</ul><div class="acts"><button class="btn" data-a="errback">${ico('hand')}${esc(t('MainMenu.DataErrorsBack'))}</button></div></div></div>`;
    if (data.view === 'settings' && data.settings && data.settings.confirming) return `<div class="veil"><div class="mcard glass"><b>${esc(t('Settings.KeepTitle'))}</b><p>${esc(t('Settings.KeepMsg', { Seconds: data.settings.secondsLeft }))}</p>
      <div class="acts"><button class="btn go" data-a="keep">${esc(t('Settings.Keep'))}</button><button class="btn" data-a="revert">${esc(t('Settings.Revert'))}</button></div></div></div>`;
    if (!modal) return '';
    return `<div class="veil"><div class="mcard glass"><b>${esc(modal.title)}</b><p>${esc(modal.msg)}</p><div class="acts"><button class="btn go" data-a="mok">${esc(modal.ok)}</button><button class="btn" data-a="mno">${esc(t('GameUI.Back'))}</button></div></div></div>`;
  }

  function render() {
    if (page.hidden) return;
    const d = data;
    if (d.view === 'settings' && d.settings && (pending === null || pendingSerial !== d.serial)) { pending = { ...d.settings.cur }; pendingSerial = d.serial; }
    if (d.view !== 'settings') pending = null;
    if (d.view !== lastView) { pick = ''; saveName = null; lastView = d.view; }
    const right = d.view === 'load' || d.view === 'save' ? savesHtml(d) : d.view === 'settings' && d.settings ? settingsHtml(d) : d.view === 'looks' ? looksHtml(d) : '';
    const keysOpen = !!page.querySelector('details.keys')?.open;   // 重画时留住「快捷键」展没展开
    const focused = document.activeElement && page.contains(document.activeElement) ? document.activeElement.getAttribute('data-text') || (document.activeElement.hasAttribute('data-name') ? 'name' : '') : '';
    page.innerHTML = `${menuHtml(d)}${right ? `<div class="panel glass cut-br v-${d.view}" data-blur>${right}</div>` : ''}${modalHtml()}`;
    bind();
    if (keysOpen) { const k = page.querySelector('details.keys'); if (k) k.open = true; }
    if (focused === 'name') page.querySelector('[data-name]')?.focus();
    else if (focused) page.querySelector(`[data-text="${focused}"]`)?.focus();
    reportRects();
  }

  function confirm(title, msg, ok, fn) { modal = { title, msg, ok, fn }; render(); }

  function bind() {
    page.querySelectorAll('[data-m]').forEach(b => b.onclick = () => {
      const k = b.dataset.m;
      if (VIEWS.includes(k)) { action('shell.view', data.view === k ? 'main' : k); return; }
      if (k === 'quit') { confirm(t(data.inGame ? 'GameUI.QuitTitle' : 'MainMenu.QuitTitle'), t(data.inGame ? 'GameUI.QuitMsg' : 'MainMenu.QuitMsg').replace(/\\n/g, '\n'), t(data.inGame ? 'GameUI.QuitConfirm' : 'MainMenu.QuitConfirm'), () => action('shell.quit')); return; }
      action('shell.' + k);
    });
    page.querySelectorAll('.save[data-path]').forEach(r => {
      r.onclick = () => { pick = r.dataset.path; saveName = null; render(); };
      r.ondblclick = () => { if (data.view === 'load') { const s = data.saves.find(x => x.path === r.dataset.path); if (s && s.ok) action('shell.load', s.path); } };
    });
    const name = page.querySelector('[data-name]');
    if (name) { name.oninput = () => { saveName = name.value; }; name.onkeydown = e => { if (e.key === 'Enter') { e.preventDefault(); doSave(); } }; }
    page.querySelectorAll('[data-seg]').forEach(g => g.querySelectorAll('button').forEach(b => b.onclick = () => setPending(g.dataset.seg, b.dataset.v)));
    bindDrops(page, (d, v) => setPending(d.dataset.sel, v));
    page.querySelectorAll('[data-text]').forEach(i => i.oninput = () => { pending[i.dataset.text] = i.value; const a = page.querySelector('[data-a="apply"]'); if (a) a.disabled = JSON.stringify(pending) === JSON.stringify(data.settings.cur); });
    page.querySelectorAll('[data-look]').forEach(b => b.onclick = () => action('shell.look', b.dataset.look));
    page.querySelectorAll('[data-a]').forEach(b => b.onclick = () => act(b.dataset.a));
  }

  // 改着的设置：数字的按数字存，开关按真假存（和游戏给的现值同一种写法，好比较有没有改）
  function setPending(k, v) {
    const cur = data.settings.cur[k];
    pending[k] = typeof cur === 'boolean' ? v === 'true' : typeof cur === 'number' ? Number(v) : v;
    if (k === 'windowMode') { const list = data.settings.options['resolutions' + pending.windowMode] || []; if (!list.some(r => r.v === pending.resolution) && list.length) pending.resolution = list[list.length - 1].v; }
    render();
  }

  function doSave() {
    const s = (data.saves || []).find(x => x.path === pick);
    const name = (page.querySelector('[data-name]')?.value || '').trim();
    const go = () => { saveName = null; action('shell.save', (pick || '') + '|' + name); };
    if (s) confirm(t('SavePage.ConfirmTitle'), t('SavePage.OverwriteMsg', { Target: t('SavePage.Target', { Name: s.name, Turn: s.turn }) }), t('SavePage.ConfirmOk'), go);
    else go();
  }

  function act(a) {
    const s = (data.saves || []).find(x => x.path === pick);
    if (a === 'back') action('shell.view', 'main');
    else if (a === 'load' && s && s.ok) action('shell.load', s.path);
    else if (a === 'delete' && s) confirm(t('LoadPage.DeleteTitle'), t('LoadPage.DeleteMsg', { Name: s.name, Turn: s.turn }), t('LoadPage.DeleteConfirm'), () => { pick = ''; action('shell.delete', s.path); });
    else if (a === 'sdelete' && s) confirm(t('SavePage.ConfirmTitle'), t('SavePage.DeleteMsg', { Target: t('SavePage.Target', { Name: s.name, Turn: s.turn }) }), t('SavePage.ConfirmOk'), () => { pick = ''; action('shell.delete', s.path); });
    else if (a === 'save') doSave();
    else if (a === 'apply' && pending) action('shell.apply', JSON.stringify(pending));
    else if (a === 'defaults' && pending) { pending = { ...pending, ...data.settings.defaults, language: pending.language }; render(); }   // 语言不跟着恢复（用户定）
    else if (a === 'key') { const i = page.querySelector('[data-key]'); if (i && i.value) { action('shell.key', i.value); i.value = ''; } }
    else if (a === 'keep' || a === 'revert') action('shell.' + a);
    else if (a === 'errback') action('shell.view', 'main');
    else if (a === 'mok') { const f = modal && modal.fn; modal = null; render(); if (f) f(); }
    else if (a === 'mno') { modal = null; render(); }
  }

  // Esc 逐层退：确认框 → 右边那一页 → （局内）回到游戏 /（前台）问退不退
  function onKey(e) {
    if (page.hidden) return;
    if (e.key !== 'Escape') { e.stopPropagation(); return; }
    e.preventDefault(); e.stopPropagation();
    if (data.view === 'settings' && data.settings && data.settings.confirming) { action('shell.revert'); return; }
    if (modal) { modal = null; render(); return; }
    if (data.errors && data.errors.length) { action('shell.view', 'main'); return; }
    if (data.view !== 'main') { action('shell.view', 'main'); return; }
    if (data.inGame) action('shell.resume');
    else confirm(t('MainMenu.QuitTitle'), t('MainMenu.QuitMsg'), t('MainMenu.QuitConfirm'), () => action('shell.quit'));
  }

  function show(on) {
    if (on === !page.hidden) return;
    page.hidden = !on;
    if (on) { addEventListener('keydown', onKey, true); if (mode === 'game') { document.body.dataset.page = 'shell'; action('page', 'shell'); } }
    else { removeEventListener('keydown', onKey, true); modal = null; if (mode === 'game') { delete document.body.dataset.page; action('page', ''); } }
    reportRects();
  }

  ready.then(async () => {
    await needText(KEYS);
    subscribe('shell', d => {
      data = d || { valid: false };
      if (!data.valid) { show(false); return; }
      if (!isGame() && mode === 'game' && location.hash !== '#pause') return;   // 预览里局内的只在 #pause 时开
      show(true);
      render();
      if (mode === 'front' && !readySent) { readySent = true; action('shell.ready'); }   // 前台：网页起来了，游戏收起 Slate 主菜单
    });
  });
  return { show };
}

/** 话题 prefs：减少动态（整页不放动效） */
export function mountPrefs() {
  const style = document.createElement('style');
  style.textContent = 'body.reduce-motion *, body.reduce-motion *::before, body.reduce-motion *::after { animation: none !important; transition: none !important; }';
  document.head.appendChild(style);
  ready.then(() => subscribe('prefs', p => document.body.classList.toggle('reduce-motion', !!(p && p.reduceMotion))));
}

const CSS = `
.shell-page { position: absolute; inset: 0; z-index: 30; }
.shell-page.game { background: rgba(11,7,9,.86); }
.shell-page.front { background: linear-gradient(90deg, rgba(11,7,9,.82), rgba(11,7,9,.35) 45%, rgba(11,7,9,.15)); }
.shell-page .menu { position: absolute; left: 80px; top: 50%; transform: translateY(-50%); display: flex; flex-direction: column; gap: 6px; width: 340px; }
.shell-page .menu .title { font-family: var(--f-display); font-weight: 900; font-size: 64px; letter-spacing: 12px; margin-bottom: 24px; line-height: 1.1; }
.shell-page .menu .title small { display: block; font-family: var(--f-tech); font-size: 12px; letter-spacing: 8px; color: var(--gold); }
.shell-page .mbtn2 { display: flex; align-items: center; gap: 14px; height: 52px; padding: 0 18px; border: 0; background: transparent; text-align: left; cursor: pointer; font-family: var(--f-display); font-size: 20px; letter-spacing: 4px; border-left: 2px solid transparent; color: var(--bone); }
.shell-page .mbtn2:hover:not(:disabled), .shell-page .mbtn2.cur { background: linear-gradient(90deg, rgba(215,38,58,.25), transparent); border-left-color: var(--crimson); }
.shell-page .mbtn2:disabled { opacity: .4; cursor: not-allowed; }
.shell-page .mbtn2 .ico { color: var(--gold); font-size: 22px; }
.shell-page .mbtn2 small { margin-left: auto; font-family: var(--f-tech); font-size: 10px; letter-spacing: 3px; color: var(--bone-dim); }
.shell-page .notice { margin: 10px 0 0 20px; font-size: 13px; color: var(--rose); }
.shell-page .panel { position: absolute; right: 60px; top: 90px; bottom: 50px; width: min(900px, calc(100% - 520px)); padding: 18px 22px; box-sizing: border-box; display: flex; flex-direction: column; gap: 12px; overflow: auto; }
.shell-page .panel.v-settings { width: min(1100px, calc(100% - 480px)); }
.shell-page .sec .ico { color: var(--gold); }
.shell-page .dim { color: var(--bone-dim); font-size: 12px; line-height: 1.6; margin: 0; }
.shell-page .slots3 { display: flex; flex-direction: column; gap: 6px; overflow: auto; min-height: 0; flex: 1; }
.shell-page .save { display: grid; grid-template-columns: 110px minmax(0,1fr) auto; gap: 12px; align-items: center; padding: 8px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); cursor: pointer; }
.shell-page .save:hover { border-color: var(--bone-line); }
.shell-page .save.cur { border-color: var(--gold); box-shadow: 0 0 20px rgba(233,185,73,.12); }
.shell-page .save.bad { opacity: .55; }
.shell-page .save .thumb { height: 56px; display: flex; align-items: center; justify-content: center; background: linear-gradient(160deg, #33452f, #1d3550); color: rgba(239,228,204,.5); font-size: 24px; }
.shell-page .save b { font-family: var(--f-display); font-size: 15px; } .shell-page .save small { display: block; font-size: 12px; color: var(--bone-dim); }
.shell-page .save .num { text-align: right; font-size: 12px; }
.shell-page .form { display: grid; grid-template-columns: 150px minmax(0,1fr); gap: 10px 16px; align-items: center; font-size: 14px; }
.shell-page .form label { color: var(--bone-dim); }
.shell-page .form input { height: 34px; padding: 0 10px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-faint); color: var(--bone); font: inherit; font-size: 13px; user-select: text; min-width: 0; }
.shell-page .form input:focus { outline: none; border-color: var(--gold); }
.shell-page .form .xdrop { height: 34px; font-size: 13px; min-width: 0; }
.shell-page .form .xd-btn { padding: 0 10px; background: rgba(11,7,9,.6); border-color: var(--bone-faint); }
.shell-page .seg2 { display: inline-flex; flex-wrap: wrap; border: 1px solid var(--bone-faint); justify-self: start; }
.shell-page .seg2 button { height: 32px; padding: 0 14px; border: 0; background: transparent; cursor: pointer; font-size: 13px; color: var(--bone); }
.shell-page .seg2 button[aria-pressed="true"] { background: rgba(233,185,73,.15); color: var(--gold); }
.shell-page .keyrow { display: flex; gap: 8px; } .shell-page .keyrow input { flex: 1; }
.shell-page .status { display: flex; flex-wrap: wrap; gap: 6px 16px; font-size: 13px; }
.shell-page .status span { display: flex; align-items: center; gap: 6px; }
.shell-page .status i { width: 8px; height: 8px; border-radius: 50%; background: var(--mint); } .shell-page .status i.off { background: var(--bone-dim); }
.shell-page .cols { display: flex; gap: 22px; align-items: flex-start; }
.shell-page .col { flex: 1; min-width: 0; display: flex; flex-direction: column; gap: 10px; }
.shell-page .keys summary { cursor: pointer; display: flex; align-items: center; gap: 8px; font-family: var(--f-display); color: var(--bone); }
.shell-page .keys summary .ico { color: var(--gold); }
.shell-page .klist { display: grid; grid-template-columns: 140px minmax(0,1fr); gap: 4px 12px; margin: 8px 0; font-size: 13px; } .shell-page .klist b { color: var(--gold); font-family: var(--f-tech); }
.shell-page .acts { display: flex; gap: 10px; align-items: center; flex-wrap: wrap; margin-top: 4px; }
.shell-page .btn { display: inline-flex; align-items: center; gap: 6px; height: 34px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); font-size: 13px; cursor: pointer; color: var(--bone); }
.shell-page .btn .ico { color: var(--gold); }
.shell-page .btn:disabled { opacity: .45; cursor: not-allowed; }
.shell-page .btn.go { background: rgba(215,38,58,.85); border-color: var(--crimson); color: #fff; }
.shell-page .why { font-size: 12px; color: var(--rose); }
.shell-page .looks { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 8px; }
.shell-page .look { display: flex; align-items: center; gap: 10px; height: 44px; padding: 0 14px; border: 1px solid var(--bone-faint); background: rgba(11,7,9,.45); cursor: pointer; color: var(--bone); font-size: 14px; text-align: left; }
.shell-page .look .ico { color: var(--gold); } .shell-page .look.cur { border-color: var(--gold); color: var(--gold); }
.shell-page .veil { position: absolute; inset: 0; display: flex; align-items: center; justify-content: center; background: rgba(11,7,9,.6); z-index: 2; }
.shell-page .mcard { width: 520px; max-height: 70%; overflow: auto; padding: 20px 24px; box-sizing: border-box; border-top: 3px solid var(--crimson); display: flex; flex-direction: column; gap: 10px; }
.shell-page .mcard b { font-family: var(--f-display); font-size: 22px; }
.shell-page .mcard p { margin: 0; white-space: pre-line; line-height: 1.6; }
.shell-page .errs { margin: 0; padding-left: 18px; font-size: 12px; color: #ffd0d6; line-height: 1.6; }
.shell-page .loading { font-family: var(--f-display); font-size: 28px; letter-spacing: 8px; }
`;
