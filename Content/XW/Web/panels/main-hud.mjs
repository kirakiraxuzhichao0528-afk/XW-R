// 局内主界面（第一版落地 L9a-2）：照批一样张（RawAssets/UIProto/batch1.html）的右侧朝政入口、左上世界动向、右下心声圆钮与结束回合缎带、
// 心声提示条。数据读话题 hud（控制器给的局内界面状态）；点了发「界面动作」（开 Slate 面板、点通知、结束回合）。
// 敕令面板 L9a-4 才做：敕令格先提示。地图心声气泡在 Slate（跟着镜头每帧挪）。
import { t, needText, subscribe, action, ico, reportRects } from '../xw.mjs';

// 左下小地图与透镜（2026-11-01 用户提）：地形一格一点、本国疆域描金、视野框；透镜都收在小地图上面一排
const LENSES = [['None', 'compass'], ['Improve', 'hammer_drop'], ['Faith', 'sunpriest'], ['Posts', 'idcard']];   // 岗位透镜点格子挑人锁岗；产出与资源图标 2026-11-07 起玩家不能开（看右键「看这一格」）
const KEYS = ['CourtNav.Memorials', 'CourtNav.MemorialsEn', 'CourtNav.Policy', 'CourtNav.PolicyEn', 'CourtNav.Oracle', 'CourtNav.OracleEn',
  'CourtNav.StarChart', 'CourtNav.StarChartEn', 'Web.Nav.Edicts', 'Web.Nav.EdictsEn', 'Web.Nav.Diplo', 'Web.Nav.DiploEn', 'Web.Nav.People', 'Web.Nav.PeopleEn',
  'Web.Feed.Title', 'Web.Feed.En', 'Web.Feed.Todo', 'Web.Feed.News', 'NotifyBar.Dismiss', 'NotifyBar.PutOff', 'NotifyBar.PutOffTip',
  'Web.Turn.En', 'Web.Voice.Label', 'Web.Voice.Hint', 'Web.Nav.Dispatch', 'Web.Nav.DispatchEn', 'Web.Nav.Log', 'Web.Nav.LogEn', 'Web.Nav.Market', 'Web.Nav.MarketEn', 'Web.Mini.Title', ...LENSES.map(x => 'Web.Mini.Lens.' + x[0])];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const TAG = [['!', 'var(--crimson)'], ['·', 'var(--gold)'], ['', 'var(--bone)']];
const TERRAIN = { w: '#16303d', s: '#20485a', g: '#4a5a33', p: '#6b6a3c', f: '#2f4a2c', h: '#6a5a45', m: '#8a8580', d: '#9c8456', t: '#7a8a86', u: '#0b0709' };

export async function mountMainHud(root) {
  await needText(KEYS);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  const nav = el('nav', 'hud-nav');
  const feed = el('section', 'hud-feed');
  const act = el('div', 'hud-act');
  const hint = el('div', 'hud-hint');
  const mini = el('section', 'hud-mini glass cut-br');
  for (const e of [nav, feed, act, hint, mini]) root.appendChild(e);

  function el(tag, cls) { const e = document.createElement(tag); e.className = cls; return e; }

  function bigTile(id, icon, name, en, meta, badge, dot) {
    return `<button class="tile glass cut-br brk" data-act="${id}" data-hit data-blur>${ico(icon)}<span class="tx"><b>${esc(t(name))}</b><span class="en">${esc(t(en))}</span></span>
      ${badge ? `<span class="badge num">${badge}</span>` : `<span class="meta">${esc(meta)}</span>`}${dot ? '<span class="dot"></span>' : ''}<span class="ul"></span></button>`;
  }
  function smallTile(id, icon, name, en) {
    return `<button class="tile small glass" data-act="${id}" data-hit data-blur><span class="tx"><b>${esc(t(name))}</b><span class="en">${esc(t(en))}</span></span><span class="mi">${ico(icon)}</span><span class="ul"></span></button>`;
  }

  function render(h) {
    const hidden = !!h.hidden;
    nav.hidden = hidden || h.cityPanel;
    feed.hidden = hidden || !(h.events || []).length;
    act.hidden = hidden;
    hint.hidden = hidden || !h.voice;
    nav.style.top = (h.leaderBar ? 150 : 84) + 'px';

    // 大格：每回合要处理的（奏章、敕令、神谕；派遣合进敕令页）；小格：要用时才看的（星位图、体制、外交、人物、日志）（2026-11-01 用户定）
    nav.innerHTML = bigTile('memorials', 'scroll', 'CourtNav.Memorials', 'CourtNav.MemorialsEn', '', h.memoPending || 0, h.memoUrgent > 0)
      + bigTile('edicts', 'quill', 'Web.Nav.Edicts', 'Web.Nav.EdictsEn', '', 0, false)
      + bigTile('oracle', 'cards', 'CourtNav.Oracle', 'CourtNav.OracleEn', h.oracle, 0, /待|未|pending/i.test(h.oracle || ''))
      + `<div class="minor">${smallTile('stars', 'crystal', 'CourtNav.StarChart', 'CourtNav.StarChartEn')}${smallTile('regime', 'columns', 'CourtNav.Policy', 'CourtNav.PolicyEn')}`
      + `${smallTile('diplo', 'hands', 'Web.Nav.Diplo', 'Web.Nav.DiploEn')}${smallTile('king', 'person', 'Web.Nav.People', 'Web.Nav.PeopleEn')}${smallTile('market', 'coins_pile', 'Web.Nav.Market', 'Web.Nav.MarketEn')}${smallTile('log', 'book', 'Web.Nav.Log', 'Web.Nav.LogEn')}</div>`;
    drawMini(h);

    const evs = h.events || [];
    const todo = evs.filter(e => e.kind < 2), news = evs.filter(e => e.kind === 2);
    const row = e => `<div class="slip k${e.kind}" data-hit data-blur>
        <button class="go" data-note="${esc(e.key)}"><span class="tag" style="background:${TAG[e.kind][1]}"><i>${TAG[e.kind][0]}</i></span><p>${esc(e.text)}</p></button>
        ${e.putOff ? `<button class="x put" data-dismiss="${esc(e.key)}" title="${esc(t('NotifyBar.PutOffTip'))}">${esc(t('NotifyBar.PutOff'))}</button>`
          : e.dismissable ? `<button class="x" data-dismiss="${esc(e.key)}" aria-label="${esc(t('NotifyBar.Dismiss'))}">×</button>` : ''}</div>`;
    // 选中人时左下是人物面板（Slate，L9a-6 前还很高）：世界动向只留第一条，免得压上去
    const short = !!h.personPanel;
    feed.innerHTML = `<div class="head"><b>${esc(t('Web.Feed.Title'))}</b><span class="en">${esc(t('Web.Feed.En'))}</span><span class="dots"></span>${short && evs.length > 1 ? `<span class="more num">+${evs.length - 1}</span>` : ''}</div>`
      + (todo.length ? `${short ? '' : `<div class="grp">${esc(t('Web.Feed.Todo'))}</div>`}${todo.slice(0, short ? 1 : 6).map(row).join('')}` : '')
      + (news.length && !(short && todo.length) ? `<div class="grp">${esc(t('Web.Feed.News'))}</div>${news.slice(0, short ? 1 : 4).map(row).join('')}` : '');

    act.innerHTML = `<button class="ring ${h.voice ? 'on' : ''}" data-act="voice" data-hit aria-pressed="${!!h.voice}">${ico('voice')}<small>${esc(t('Web.Voice.Label'))}</small></button>
      <div class="endw">${h.warn ? `<span class="warn" data-hit>${esc(h.warn)}</span>` : ''}
      <button class="ribbon" data-act="endturn" data-hit><b>${esc(h.turnButton)}</b><span>${esc(t('Web.Turn.En'))}</span></button></div>`;
    hint.innerHTML = `${ico('bubble')}${esc(t('Web.Voice.Hint'))}`;

    root.querySelectorAll('.hud-nav [data-act], .hud-act [data-act]').forEach(b => b.onclick = () => b.dataset.act === 'market' ? window.__xw.open('market') : action(b.dataset.act));   // 集市页只在网页这边
    feed.querySelectorAll('[data-note]').forEach(b => b.onclick = () => action('notify', b.dataset.note));
    feed.querySelectorAll('[data-dismiss]').forEach(b => b.onclick = () => action('dismiss', b.dataset.dismiss));
    reportRects();
  }

  // 小地图：一格一个色块（地形 / 没探明），本国疆域描金，视野框白线；点一下镜头飞过去；人物卡开着时让出左下
  function drawMini(h) {
    const m = h.minimap;
    mini.hidden = !!h.hidden || !m;   // 人物卡挨在小地图右边，不再让开
    if (mini.hidden) return;
    const lens = h.lens || 'None';
    const on = id => id === 'Yield' ? !!h.yieldOn : lens === id;
    mini.innerHTML = `<div class="lenses">${LENSES.map(([id, icon]) => `<button class="${on(id) ? 'on' : ''}" data-lens="${id}" title="${esc(t('Web.Mini.Lens.' + id))}" data-hit>${ico(icon)}<small>${esc(t('Web.Mini.Lens.' + id))}</small></button>`).join('')}</div>
      <canvas width="${m.w * 4}" height="${m.h * 4}" data-hit></canvas>`;
    const cv = mini.querySelector('canvas'), g = cv.getContext('2d');
    for (let y = 0; y < m.h; ++y) for (let x = 0; x < m.w; ++x) {
      const c = m.cells[y * m.w + x];
      g.fillStyle = TERRAIN[c] || '#333';
      g.fillRect(x * 4 + (y % 2) * 2, y * 4, 4, 4);   // 六角格错行
      if ((m.own || '')[y * m.w + x] === '1') { g.fillStyle = 'rgba(233,185,73,.45)'; g.fillRect(x * 4 + (y % 2) * 2, y * 4, 4, 4); }
    }
    for (const c of m.cities || []) { g.fillStyle = c.own ? '#e9b949' : '#c0392b'; g.fillRect(c.x * 4 - 2, c.y * 4 - 2, 7, 7); }
    if (m.view) { g.strokeStyle = 'rgba(255,255,255,.85)'; g.lineWidth = 1.5; g.strokeRect(m.view[0] * 4, m.view[1] * 4, m.view[2] * 4, m.view[3] * 4); }
    cv.onclick = e => { const r = cv.getBoundingClientRect(); action('minimap', `${Math.floor((e.clientX - r.left) / r.width * m.w)} ${Math.floor((e.clientY - r.top) / r.height * m.h)}`); };
    mini.querySelectorAll('[data-lens]').forEach(b => b.onclick = () => action('lens', b.dataset.lens));
  }

  // 网页有键盘焦点时（点过网页上的东西）：V、Enter 照游戏的快捷键处理，并 preventDefault（不然会交回游戏再处理一次）
  addEventListener('keydown', e => {
    if (e.target.closest && e.target.closest('input,textarea')) return;
    if (e.key === 'v' || e.key === 'V') { e.preventDefault(); action('voice'); }
    else if (e.key === 'Enter') { e.preventDefault(); action('endturn'); }
  });

  subscribe('hud', render);
}

const CSS = `
.hud-mini { position: absolute; left: 24px; bottom: 24px; width: 344px; padding: 10px; box-sizing: border-box; display: flex; flex-direction: column; gap: 8px; }
.hud-mini .lenses { display: flex; gap: 4px; }
.hud-mini .lenses button { flex: 1; display: flex; flex-direction: column; align-items: center; gap: 2px; padding: 5px 0; background: transparent; border: 1px solid var(--bone-faint); cursor: pointer; color: var(--bone-dim); }
.hud-mini .lenses button .ico { font-size: 18px; } .hud-mini .lenses button small { font-size: 10px; }
.hud-mini .lenses button.on, .hud-mini .lenses button:hover { border-color: var(--gold); color: var(--gold); background: rgba(233,185,73,.1); }
.hud-mini canvas { width: 100%; height: auto; image-rendering: pixelated; border: 1px solid var(--bone-faint); cursor: crosshair; }
.hud-nav { position: absolute; right: 24px; top: 84px; width: 300px; display: flex; flex-direction: column; gap: 8px; }
.hud-nav .tile { position: relative; display: flex; align-items: center; gap: 16px; height: 86px; padding: 0 20px; border: 0; text-align: left; cursor: pointer; overflow: hidden; transition: transform .2s cubic-bezier(.2,.8,.2,1), background .2s; }
.hud-nav .tile:hover { transform: translateX(-8px); background-color: rgba(48,34,40,.8); }
.hud-nav .tile > .ico { font-size: 36px; }
.hud-nav .tile .tx { display: flex; flex-direction: column; }
.hud-nav .tile b { font-family: var(--f-display); font-weight: 900; font-size: 24px; letter-spacing: 2px; }
.hud-nav .tile .meta { margin-left: auto; font-size: 12px; color: var(--bone-dim); text-align: right; max-width: 120px; }
.hud-nav .badge { margin-left: auto; min-width: 30px; height: 30px; padding: 0 6px; box-sizing: border-box; background: var(--crimson); display: flex; align-items: center; justify-content: center; font-weight: 600; font-size: 16px; color: #fff; }
.hud-nav .dot { position: absolute; right: 10px; top: 10px; width: 9px; height: 9px; border-radius: 50%; background: #ff3b52; box-shadow: 0 0 0 2px rgba(11,7,9,.9); }
.hud-nav .ul { position: absolute; left: 0; bottom: 0; height: 3px; width: 100%; background: var(--crimson); transform: scaleX(0); transform-origin: left; transition: transform .3s ease; }
.hud-nav .tile:hover .ul { transform: scaleX(1); }
.hud-nav .minor { display: grid; grid-template-columns: repeat(2, minmax(0,1fr)); gap: 8px; }
.hud-nav .tile.small { height: 62px; padding: 0 16px; }
.hud-nav .tile.small b { font-size: 17px; font-weight: 600; letter-spacing: 1px; }
.hud-nav .tile.small .ul { background: var(--gold); height: 2px; }
.hud-nav .tile.small .mi { position: absolute; right: 12px; top: 50%; transform: translateY(-50%); font-size: 28px; opacity: .38; transition: opacity .2s, transform .3s; }
.hud-nav .tile.small:hover .mi { opacity: .85; transform: translateY(-50%) rotate(-8deg) scale(1.1); }

.hud-feed { position: absolute; left: 24px; top: 250px; width: 356px; }
.hud-feed .head { display: flex; align-items: baseline; gap: 10px; margin-bottom: 8px; }
.hud-feed .head b { font-family: var(--f-display); font-weight: 600; font-size: 16px; }
.hud-feed .head .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.hud-feed .more { padding: 0 8px; background: var(--crimson); font-size: 12px; color: #fff; }
.hud-feed .grp { margin: 6px 0 4px; font-size: 11px; letter-spacing: 2px; color: var(--bone-dim); }
.hud-feed .slip { display: flex; align-items: stretch; margin-bottom: 6px; background: rgba(11,7,9,.84); clip-path: polygon(0 3px,6% 0,21% 2px,44% 0,70% 3px,93% 0,100% 4px,99% 52%,100% 96%,82% 100%,56% 98%,31% 100%,9% 97%,0 100%,1px 50%); }
.hud-feed .slip .go { flex: 1; display: flex; gap: 12px; align-items: center; padding: 9px 12px; border: 0; background: transparent; text-align: left; cursor: pointer; }
.hud-feed .slip .go:hover { background: rgba(239,228,204,.06); }
.hud-feed .slip p { margin: 0; font-size: 14px; line-height: 1.5; }
.hud-feed .slip.k2 p { color: var(--bone-dim); }
.hud-feed .tag { flex: none; width: 22px; height: 22px; transform: rotate(45deg); display: flex; align-items: center; justify-content: center; }
.hud-feed .tag i { transform: rotate(-45deg); font-style: normal; font-size: 12px; font-weight: 700; color: var(--ink); }
.hud-feed .x { flex: none; padding: 0 12px; border: 0; border-left: 1px solid var(--bone-faint); background: transparent; color: var(--bone-dim); cursor: pointer; font-size: 16px; }
.hud-feed .x.put { font-size: 12px; }
.hud-feed .x:hover { color: var(--bone); background: rgba(239,228,204,.08); }

.hud-act { position: absolute; right: 24px; bottom: 24px; display: flex; align-items: flex-end; gap: 18px; }
.hud-act .ring { position: relative; width: 78px; height: 78px; border-radius: 50%; background: rgba(11,7,9,.86); border: 4px solid rgba(239,228,204,.5); box-shadow: 0 0 0 2px rgba(11,7,9,.86); display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px; cursor: pointer; color: rgba(239,228,204,.6); transition: border-color .3s, transform .2s, color .3s; }
.hud-act .ring:hover { transform: scale(1.06); }
.hud-act .ring.on { border-color: var(--teal); color: var(--teal); }
.hud-act .ring > .ico { font-size: 30px; }
.hud-act .ring small { font-size: 11px; color: var(--bone); }
.hud-act .endw { display: flex; flex-direction: column; align-items: flex-end; gap: 8px; }
.hud-act .warn { padding: 4px 12px; background: rgba(11,7,9,.86); font-size: 13px; color: #ffb3bc; }
.hud-act .ribbon { position: relative; min-width: 268px; height: 78px; padding: 0 40px; border: 0; background: var(--crimson); clip-path: polygon(0 0,100% 0,92% 50%,100% 100%,0 100%,8% 50%); display: flex; flex-direction: column; align-items: center; justify-content: center; cursor: pointer; transition: filter .15s, transform .15s; }
.hud-act .ribbon::before { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(135deg, rgba(0,0,0,.1) 0 3px, transparent 3px 10px); }
.hud-act .ribbon:hover { filter: brightness(1.12); transform: translateY(-2px); }
.hud-act .ribbon b { position: relative; font-family: var(--f-display); font-weight: 900; font-size: 24px; letter-spacing: 4px; color: #fff; white-space: nowrap; }
.hud-act .ribbon span { position: relative; font-family: var(--f-tech); font-size: 11px; letter-spacing: 4px; color: #ffd9dd; }

.hud-hint { position: absolute; left: 50%; bottom: 28px; transform: translateX(-50%); display: flex; align-items: center; gap: 10px; padding: 10px 22px; background: rgba(13,9,11,.86); border: 1px solid var(--teal); font-size: 14px; color: #bff3e7; white-space: nowrap; pointer-events: none; }
.hud-hint .ico { font-size: 18px; color: var(--teal); }
`;
