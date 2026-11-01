// 人物卡与人物页（第一版落地 L9a-6）：照批二样张（RawAssets/UIProto/person.html，草稿 DevDocs/5-Flow/Plans/方案草稿/L9a-6-人物面板.md）。
// 地图上选中一个人：左下一张人物卡（名字、在哪、差事进度、心声一行、前两个能做的事、「人物页」）；
// 点「人物页」打开整页：左边闪卡大卡（holo.mjs，流光按序列六档），右边六个页签（概况、关系、他心里、人生、家族、装备与术式），底下一排能做的事。
// 数据：话题 person（控制器登记，拼法在 XWWebTopicsPerson.cpp）。按钮与槽照 Slate 人物面板的序号报给游戏（action person.act / person.slot），
// 选目标、晋升与探索弹窗、传教确认卡都在游戏那边；别国的人只能看面板（指令 YogPanel）与送礼。
// 别国的人没看面板时话题只推身份、位置、序列；「他心里」只看心声开关（用户定 P5 甲）。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects } from '../xw.mjs';
import { createHolo, rankLook } from '../holo.mjs';

const TABS = [['over', 'idcard'], ['bond', 'chainheart'], ['inner', 'voice'], ['life', 'scroll'], ['kin', 'tree'], ['gear', 'swords']];
const KEYS = ['Web.Memo.Close', ...['Aptitude', 'Frozen', 'FitLine', 'Holdings', 'ToMarket', 'Gold', 'Qizhen', 'Held', 'Consign', 'Withdraw', 'NoHeld', ...['Blade', 'Shield', 'Polearm', 'Bow', 'Focus'].map(k => 'Synergy.' + k)].map(k => 'Web.Person.' + k), 'Web.Person.Dispatch', 'Web.Person.DispatchEn', 'Web.Edict.Recall', 'Web.Person.Grant', 'Web.Person.GrantEn', 'Web.Person.Revoke', 'Web.Person.GrantHint', 'Web.Person.Locked', 'CityPanel.Empty', 'Common.ListSep', ...['Love', 'Affection', 'Trust', 'Respect', 'Fear'].map(k => 'Web.Person.Legend.' + k),
  ...['Title', 'En', 'Open', 'Own', 'Foreign', 'OnMap', 'InCity', 'Busy', 'Sick', 'Protagonist', 'Divinity', 'Age', 'MainGod',
    ...TABS.flatMap(([k]) => ['Tab.' + k, 'Tab.' + k + 'En']),
    'Attrs', 'AttrsEn', 'Mbti', 'MbtiNone', 'Stack1', 'Stack2', 'Stack3', 'Stack4', 'Usual', 'Stress', 'Body', 'BodyEn', 'Wounded', 'Seq', 'Gaze', 'GazeLine', 'Gazed', 'Boon', 'BoonMark', 'NoGaze', 'Chosen', 'NotChosen',
    'Doing', 'DoingEn', 'Errand', 'ErrandNoEta', 'ErrandTarget', 'LeaveWarn', 'NoErrand', 'Move', 'Crafts', 'Adept', 'Mentor', 'NoCraft', 'Hidden', 'Rank',
    'Morale', 'MoraleSub', 'Tastes', 'Stances', 'Cared', 'Grudges', 'Others', 'Why', 'NoRel', 'Legend', 'LegendGrudge',
    'Affection', 'Grace', 'Dread', 'Hate', 'GraceEn', 'DreadEn', 'HateEn', 'GrudgeOf', 'Love', 'Envy', 'NoSecret', 'Secret', 'Faith', 'FaithLine', 'InnerNote', 'CardInner',
    'VoiceLock', 'VoiceLockNote', 'VoiceOn', 'ForeignLock', 'ForeignLockNote', 'Reveal', 'Revealed',
    'LifeExp', 'LifeChr', 'LifeTimes', 'LifeRange', 'LifeWith', 'NoLife', 'LifeNote',
    'Adam', 'AdamNote', 'AdamSibs', 'Gen0', 'Gen1', 'Gen2', 'Gen3', 'NoKids', 'KinTip', 'Political', 'Dead',
    'Gear', 'Skills', 'Change', 'Combat', 'Attacks', 'Range', 'Acts', 'ActsEn', 'Cannot', 'Gift', 'GiftEn', 'Chooser'].map(k => 'Web.Person.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const ACT_ICON = { Move: 'foot', Attack: 'swords', LeaveCity: 'foot', Promote: 'crystal', Preach: 'candle', StopPreach: 'candle', Trial: 'search', Standby: 'hourglass', Pass: 'hourglass',
  Acclaim: 'laurels', EnterCity: 'castle', Improve: 'village', TileAction: 'hand', Delegate: 'stopwatch' };
// 情感的颜色（关系网络 RelationKinds.csv 的 Emotion 一类）：亲近暖色、敌意冷红
const EMO = { Love: '#ea4f86', Lust: '#ea4f86', Affection: '#f3d27c', Trust: '#4fd8bd', Respect: '#e9b949', Gratitude: '#8fe0a6', Remembrance: '#c9b8ff',
  Rivalry: '#c9b8ff', Fear: '#8f73e6', Suspicion: '#9a8aa8', Dislike: '#9a8a80', Contempt: '#9a8a80', Resentment: '#ff8a96', Hatred: '#d7263a' };
const emoCol = id => EMO[id] || '#efe4cc';
const glyph = n => [...String(n || '?')][0];

export function mountPerson(root) {
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  const card = document.createElement('section');
  card.className = 'pcard glass';
  card.hidden = true;
  card.setAttribute('data-hit', '');
  card.setAttribute('data-blur', '');
  root.appendChild(card);
  const page = document.createElement('section');
  page.className = 'person-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  const body = document.createElement('div');
  body.className = 'pbody';
  page.appendChild(body);
  root.appendChild(page);

  let data = {}, hud = {}, tab = 'over', relSel = -1, result = '', busy = false, holo = null, holoKey = '', textReady = false;
  const see = () => !!data.see;
  const locked = k => k === 'inner' ? (data.voice ? '' : 'voice') : k !== 'over' && !see() ? 'foreign' : '';

  needText(KEYS).then(() => { textReady = true; draw(); });
  subscribe('person', d => { const h = data.h; data = d || {}; if (data.h !== h) { relSel = -1; result = ''; } draw(); });
  subscribe('hud', h => { hud = h || {}; draw(); });

  function draw() {
    if (!textReady) return;
    drawCard();
    if (!page.hidden) { if (!data.h) show(false); else render(); }
  }

  /* ---------- 左下人物卡 ---------- */
  function chips() {
    const L = [data.own ? t('Web.Person.Own') : t('Web.Person.Foreign', { Civ: data.civ }), data.rankName];
    if (data.protagonist) L.push(t('Web.Person.Protagonist'));
    L.push(data.errand ? t('Web.Person.Busy') : data.inCity ? t('Web.Person.InCity') : t('Web.Person.OnMap'));
    if (data.sick) L.push(t('Web.Person.Sick'));
    return `<div class="chipz">${L.map((c, i) => `<span class="${c === t('Web.Person.Sick') ? 'hot' : i === 1 && data.rank >= 3 ? 'gold' : ''}">${esc(c)}</span>`).join('')}</div>`;
  }
  function errandHtml(e) {
    if (!e) return '';
    const pct = Math.round(Math.min(100, e.progress));
    const line = e.eta >= 0 ? t('Web.Person.Errand', { Kind: e.kind, Pct: pct, Eta: e.eta, Turn: e.deadline }) : t('Web.Person.ErrandNoEta', { Kind: e.kind, Pct: pct, Turn: e.deadline });
    return `<div class="errand"><span>${esc(line)}</span><div class="segbar"><i style="width:${pct}%"></i></div>${e.tile ? `<small class="warn">${esc(t('Web.Person.LeaveWarn'))}</small>` : ''}</div>`;
  }
  function innerLine() {
    const n = data.inner; if (!n) return '';
    if (n.grudge) return t('Web.Person.GrudgeOf', { Name: n.grudge.name, V: n.grudge.v });
    return t('Web.Person.CardInner', { V: signed(n.affection), Grace: n.grace, Dread: n.dread, Hate: n.hate });
  }
  function drawCard() {
    const on = !!data.h && page.hidden && !hud.hidden;
    card.hidden = !on;
    if (!on) { reportRects(); return; }
    const R = rankLook(data.rank);
    const PREF = ['Move', 'LeaveCity', 'Standby', 'Pass', 'Attack', 'EnterCity'];   // 卡上只放两个：先放能做的走、待命这类，再放别的能做的
    const rank = a => (a.ok ? 0 : 10) + (PREF.includes(a.kind) ? PREF.indexOf(a.kind) : 6);
    const acts = (data.actions || []).map((a, i) => ({ ...a, i })).sort((x, y) => rank(x) - rank(y)).slice(0, 2);
    const ctrl = data.protagonist || data.granted;   // 神授（L9c）：直接操控的才给行动；本国没神授的给「神授」
    const btns = !data.own ? (data.panel ? revealBtn('btn') : '') : ctrl ? acts.map(a => actBtn(a, 'btn')).join('')
      : data.canGrant ? `<button class="btn" data-grant="1" title="${esc(t('Web.Person.GrantHint'))}">${ico('crystal')}<span>${esc(t('Web.Person.Grant'))}</span></button>` : '';
    card.innerHTML = `<button class="x" data-close aria-label="${esc(t('Web.Memo.Close'))}">×</button>
      <div class="who"><span class="dia" style="border-color:${R.line}"><b style="color:${R.line}">${esc(glyph(data.name))}</b></span>
        <span class="nm"><b>${esc(data.name)}</b><span class="en">${esc(R.rk)} · ${esc(data.civ)}</span><small>${esc(data.status || (data.inCity ? t('Web.Person.InCity') : t('Web.Person.OnMap')))}</small></span></div>
      ${chips()}${errandHtml(data.errand)}
      ${data.inner ? `<div class="inner1"><span class="tealk">${esc(t('Web.Person.Tab.inner'))}</span><span class="hand">${esc(innerLine())}</span></div>` : ''}
      <div class="btns">${btns}<button class="btn prime" data-open>${ico('idcard')}<span>${esc(t('Web.Person.Open'))}</span></button></div><span class="ghost">PERSON</span>`;
    wire(card);
    reportRects();
  }

  /* ---------- 人物页 ---------- */
  function render() {
    const R = rankLook(data.rank);
    const tabs = TABS.map(([k, ic]) => { const lk = locked(k);
      return `<button class="tab ${k === 'inner' ? 'teal' : ''} ${lk ? 'locked' : ''}" data-tab="${k}" aria-selected="${tab === k}">${ico(ic)}<span><b>${esc(t('Web.Person.Tab.' + k))}</b><small>${esc(t('Web.Person.Tab.' + k + 'En'))}</small></span>${lk ? `<i class="lk">${lk === 'voice' ? 'V' : ico('eye')}</i>` : ''}</button>`; }).join('');
    body.innerHTML = `
      <header class="phead glass"><button class="back" data-back aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('idcard')}</span><span><h1>${esc(data.name)}</h1><span class="en">${esc(R.rk)} · ${esc(t('Web.Person.En'))}</span></span>
        <span class="ghost">DOSSIER</span><span class="grow"></span>${result ? `<span class="res">${esc(result)}</span>` : ''}</header>
      <div class="pleft"><div class="pslot"><div class="pface" style="border-color:${R.line}"><b style="color:${R.line}">${esc(glyph(data.name))}</b><span>${esc(data.rankName)}</span></div></div>
        <div class="pstat">${leftStat()}</div></div>
      <nav class="ptabs">${tabs}</nav>
      <section class="pmain glass cut-br">${tabBody()}<span class="ghost">${({ over: 'OVERVIEW', bond: 'BONDS', inner: 'INNER VOICE', life: 'LIFE', kin: 'KIN', gear: 'GEAR' })[tab]}</span></section>
      <div class="pacts glass"><span class="lbl"><b>${esc(t('Web.Person.Acts'))}</b><span class="en">${esc(t('Web.Person.ActsEn'))}</span></span>${actsBar()}</div>`;
    wire(body);
    if (tab === 'bond' && see() && data.rel) drawWeb();
    if (tab === 'kin' && see() && data.family) drawTree();
    syncHolo();
    reportRects();
  }

  function leftStat() {
    const rows = [[data.inCity ? 'castle' : 'foot', data.status || (data.inCity ? t('Web.Person.InCity') : t('Web.Person.OnMap')), '']];
    if (see() && !data.inCity && data.moveMax) rows.push(['stopwatch', t('Web.Person.Move', { Left: num(data.moveLeft), Max: num(data.moveMax), Attacks: data.attacks, Range: data.range }), '']);
    if (data.sick) rows.push(['candle', t('Web.Person.Sick'), 'bad']);
    return rows.map(([i, s, k]) => `<div class="row ${k}">${ico(i)}<span>${esc(s)}</span></div>`).join('') + errandHtml(data.errand) +
      `<div class="chipz">${[data.sex, data.age != null ? t('Web.Person.Age') + ' ' + data.age : '', data.god ? t('Web.Person.MainGod') + ' ' + data.god : ''].filter(Boolean).map(c => `<span>${esc(c)}</span>`).join('')}</div>`;
  }

  function lockView(kind) {
    if (kind === 'voice') return `<div class="lock teal"><div class="big">${ico('voice')}</div><h3>${esc(t('Web.Person.VoiceLock'))}</h3><p>${esc(t('Web.Person.VoiceLockNote'))}</p>
      <button class="act teal" data-voice><span class="jd">${ico('voice')}</span><span class="t"><b>${esc(t('Web.Person.VoiceOn'))}</b><small>INNER VOICE · V</small></span></button></div>`;
    const p = data.panel || {};
    return `<div class="lock"><div class="big">${ico('eye')}</div><h3>${esc(t('Web.Person.ForeignLock'))}</h3><p>${esc(t('Web.Person.ForeignLockNote', { Name: data.name, Civ: data.civ }))}</p>
      ${revealBtn('act')}${p.ok ? '' : `<small class="warn">${esc(p.why)}</small>`}</div>`;
  }

  function tabBody() {
    const lk = locked(tab);
    if (lk) return lockView(lk);
    return ({ over: viewOver, bond: viewBond, inner: viewInner, life: viewLife, kin: viewKin, gear: viewGear })[tab]();
  }

  function head(k) { return `<div class="head"><b>${esc(t('Web.Person.' + k))}</b>${t('Web.Person.' + k + 'En') !== 'Web.Person.' + k + 'En' ? `<span class="en">${esc(t('Web.Person.' + k + 'En'))}</span>` : ''}<span class="dots"></span></div>`; }

  function viewOver() {
    const hide = !see();
    const attrs = hide ? [] : data.attrs || [];
    const m = data.mbti;
    const col1 = `<div class="box">${head('Attrs')}
      ${hide ? `<p class="none">${esc(t('Web.Person.Hidden'))}</p>` : `<div class="stat4">${attrs.map(a => `<div class="s"><div><span class="dim">${esc(a.name)}</span><span class="num">${a.v}</span></div><div class="bar"><i style="width:${Math.min(100, a.v)}%"></i></div></div>`).join('')}</div>`}
      ${!hide && m ? `<div class="mbti"><b>${esc(t('Web.Person.Mbti', { Type: m.type, Dom: m.stack[0]?.name }))}</b>
        <div class="stack">${m.stack.map((s, i) => `<span>${esc(s.id)}<small>${esc(t('Web.Person.Stack' + (i + 1)))} · ${s.v}</small></span>`).join('')}</div>
        <p class="dim">${esc(t('Web.Person.Usual', { Text: m.usual }))}<br>${esc(t('Web.Person.Stress', { Text: m.stress }))}</p></div>` : !hide ? `<p class="none">${esc(t('Web.Person.MbtiNone'))}</p>` : ''}</div>`;
    const ladder = `<div class="ladder">${[0, 1, 2, 3, 4, 5].map(i => `<span class="st ${i <= data.rank ? 'on' : ''} ${i === data.rank ? 'cur' : ''} ${i === 5 ? 'q' : ''}"><i></i></span>`).join('')}</div>`;
    const gaze = (data.gaze || []).map(g => `<div class="gaze"><span class="g">${ico(g.gazed ? 'eye' : 'moon')}</span><span class="nm"><b>${esc(g.god)}</b><br>${esc(t('Web.Person.GazeLine', { V: g.v, Gazed: g.gazed ? t('Web.Person.Gazed') : '' }))}${g.boon ? ' · ' + esc(t(g.mark ? 'Web.Person.BoonMark' : 'Web.Person.Boon')) : ''}</span><span class="num big">${g.v}</span></div>`).join('');
    const col2 = `<div class="box">${head('Body')}
      ${data.rel ? `<div class="meter"><span class="bignum">${data.rel.morale}</span><span><b class="lv">${esc(data.rel.level)}</b><br><small class="dim">${esc(t('Web.Person.MoraleSub', { Stances: signed(data.rel.fromStances), Moods: signed(data.rel.fromMoods) }))}</small></span></div>` : ''}
      <div class="kv"><span>${esc(t('Web.Person.Seq'))}</span><span>${esc(data.rankName)}</span></div>${ladder}
      ${hide ? `<p class="none">${esc(t('Web.Person.Hidden'))}</p>` : `
      <div class="kv"><span>${esc(t('Web.Person.Divinity'))}</span><span class="num">${data.cap ? `${data.div} / ${data.cap}` : data.div}</span></div>
      <div class="segbar"><i style="width:${data.cap ? Math.min(100, data.div / data.cap * 100) : 0}%"></i></div>
      <div class="kv"><span>${esc(t('Web.Person.Wounded'))}</span><span class="num">${data.wounded}</span></div>
      <div class="sec">${esc(t('Web.Person.Gaze'))}</div>${gaze || `<p class="none">${esc(t('Web.Person.NoGaze'))}</p>`}
      <div class="kv"><span>${esc(t('Web.Person.Chosen'))}</span><span>${esc(data.chosen || t('Web.Person.NotChosen'))}</span></div>`}</div>`;
    const crafts = (data.crafts || []).map(c => `<span>${esc(c.name)}${c.adept ? ` <small class="gold">${esc(t('Web.Person.Adept'))}</small>` : ''}</span><div class="segbar teal"><i style="width:${Math.min(100, c.v)}%"></i></div><span class="num">${c.v}</span>`).join('');
    const col3 = `<div class="box">${head('Doing')}
      <div class="kv"><span>${esc(t('Web.Person.Rank'))}</span><span>${esc(data.status || (data.inCity ? t('Web.Person.InCity') : t('Web.Person.OnMap')))}</span></div>
      ${data.errand ? `<div class="doing">${errandHtml(data.errand)}${data.errand.target ? `<small class="dim">${esc(t('Web.Person.ErrandTarget', { Target: data.errand.target }))}</small>` : ''}</div>` : `<p class="none">${esc(t('Web.Person.NoErrand'))}</p>`}
      ${hide ? '' : `<div class="sec">${esc(t('Web.Person.Crafts'))}</div>${crafts ? `<div class="craft">${crafts}</div>` : `<p class="none">${esc(t('Web.Person.NoCraft'))}</p>`}
      ${(data.mentors || []).length ? `<p class="dim">${esc(t('Web.Person.Mentor', { Name: data.mentors.join(t('Common.ListSep')) }))}</p>` : ''}`}</div>`;
    return `<div class="cols c3">${col1}${col2}${col3}</div>`;
  }

  function relList() { const r = data.rel || {}; return [...(r.cared || []).map(x => ({ ...x, g: 0 })), ...(r.grudges || []).map(x => ({ ...x, g: 1 }))]; }
  function viewBond() {
    const r = data.rel;
    if (!r) return `<p class="none">${esc(t('Web.Person.NoRel'))}</p>`;
    const all = relList();
    const row = (x, i) => `<button class="rrow ${relSel === i ? 'on' : ''}" data-rel="${i}"><span class="sd"><b>${esc(glyph(x.name))}</b></span><span class="nm"><b>${esc(x.name)}${x.dead ? esc(t('Web.Person.Dead')) : ''}</b><small>${esc(x.labels.join(t('Common.ListSep')))}</small></span>
      <span class="emo">${x.emo.map(e => `<span style="color:${emoCol(e.id)}">${esc(e.name)} ${e.v}</span>`).join('')}</span></button>
      ${relSel === i ? `<div class="why"><b>${esc(t('Web.Person.Why'))}</b><br>${x.why.map(w => esc(w)).join('<br>')}</div>` : ''}`;
    return `<div class="cols bond">
      <div class="cols c3 top">
        <div class="box">${head('Morale')}<div class="meter"><span class="bignum">${r.morale}</span><span><b class="lv">${esc(r.level)}</b><br><small class="dim">${esc(t('Web.Person.MoraleSub', { Stances: signed(r.fromStances), Moods: signed(r.fromMoods) }))}</small></span></div><p class="dim">${esc(r.moods)}</p></div>
        <div class="box">${head('Tastes')}<p>${esc(r.tastes)}</p><p class="dim">${esc(r.needs)}</p></div>
        <div class="box">${head('Stances')}${r.stances.map(s => `<p class="ln">${esc(s)}</p>`).join('')}</div>
      </div>
      <div class="cols split">
        <div class="box web" id="pweb"></div>
        <div class="box rel">
          <div class="sec">${esc(t('Web.Person.Cared'))}</div>${all.filter(x => !x.g).map(x => row(x, all.indexOf(x))).join('') || `<p class="none">${esc(t('Web.Person.NoRel'))}</p>`}
          ${r.grudges.length ? `<div class="sec">${esc(t('Web.Person.Grudges'))}</div>${all.filter(x => x.g).map(x => row(x, all.indexOf(x))).join('')}` : ''}
          ${r.otherCount ? `<div class="sec">${esc(t('Web.Person.Others', { Count: r.otherCount }))}</div><p class="dim small">${r.others.map(esc).join(' · ')}</p>` : ''}
        </div></div></div>`;
  }

  function drawWeb() {
    const el = page.querySelector('#pweb'); if (!el) return;
    const all = relList(), W = 560, H = 410, cx = 280, cy = 190;
    const care = all.filter(x => !x.g), grudge = all.filter(x => x.g);
    const pos = all.map(x => {
      const list = x.g ? grudge : care, k = list.indexOf(x), n = list.length;
      const a = x.g ? Math.PI / 2 + (k - (n - 1) / 2) * .5 : -Math.PI / 2 + (n > 1 ? (k - (n - 1) / 2) * (Math.PI * 1.3 / (n - 1)) : 0);
      return [cx + Math.cos(a) * (x.g ? 200 : 210), cy + Math.sin(a) * (x.g ? 150 : 140)];
    });
    const R = rankLook(data.rank);
    const lines = all.map((x, i) => { const e = x.emo[0] || { id: '', v: 1 }; return `<line x1="${cx}" y1="${cy}" x2="${pos[i][0]}" y2="${pos[i][1]}" stroke="${x.g ? '#d7263a' : emoCol(e.id)}" stroke-width="${1 + Math.min(6, e.v / 12)}" stroke-opacity=".75" ${x.g ? 'stroke-dasharray="6 5"' : ''}/>`; }).join('');
    const nodes = all.map((x, i) => `<g class="nd ${relSel === i ? 'on' : ''}" data-rel="${i}" transform="translate(${pos[i][0]},${pos[i][1]})"><rect x="-16" y="-16" width="32" height="32" transform="rotate(45)" fill="#1d1419" stroke="${x.g ? '#d7263a' : emoCol(x.emo[0]?.id)}" stroke-width="1.4"/>
      <text text-anchor="middle" y="5" class="g">${esc(glyph(x.name))}</text><text text-anchor="middle" y="38">${esc(x.name)}</text><text text-anchor="middle" y="53" class="s">${esc(x.labels[0] || '')}</text></g>`).join('');
    el.innerHTML = `<svg viewBox="0 0 ${W} ${H}"><circle cx="${cx}" cy="${cy}" r="150" fill="none" stroke="rgba(239,228,204,.08)"/><circle cx="${cx}" cy="${cy}" r="96" fill="none" stroke="rgba(239,228,204,.05)" stroke-dasharray="2 6"/>${lines}
      <g transform="translate(${cx},${cy})"><rect x="-24" y="-24" width="48" height="48" transform="rotate(45)" fill="#2a1d23" stroke="${R.line}" stroke-width="2"/><text text-anchor="middle" y="7" class="g big" style="fill:${R.line}">${esc(glyph(data.name))}</text></g>${nodes}</svg>
      <div class="legend">${['Love', 'Affection', 'Trust', 'Respect', 'Fear'].map(k => `<span><i style="background:${EMO[k]}"></i>${esc(t('Web.Person.Legend.' + k))}</span>`).join('')}<span><i style="background:#d7263a"></i>${esc(t('Web.Person.LegendGrudge'))}</span><span>${esc(t('Web.Person.Legend'))}</span></div>`;
    el.querySelectorAll('[data-rel]').forEach(g => g.onclick = () => { const i = +g.dataset.rel; relSel = relSel === i ? -1 : i; render(); });
  }

  function viewInner() {
    const n = data.inner;
    if (!n) return `<p class="none">${esc(t('Web.Person.VoiceLock'))}</p>`;
    const secrets = [n.love && ['#ea4f86', t('Web.Person.Love', { Name: n.love.name, V: n.love.v })], n.envy && ['#c9b8ff', t('Web.Person.Envy', { Name: n.envy.name, V: n.envy.v })]].filter(Boolean);
    return `<div class="cols c2">
      <div class="box">
        <div class="thought">「${esc(innerLine())}」</div>
        <div class="say2"><div><div class="dim">${esc(t('Web.Person.Affection'))}</div><div class="bignum teal">${signed(n.affection)}</div></div>
          <div class="ewh">${[['Grace', n.grace, '#8fe0a6'], ['Dread', n.dread, '#e9b949'], ['Hate', n.hate, '#d7263a']].map(([k, v, c]) => `<div><span class="k" style="color:${c}">${esc(t('Web.Person.' + k))}</span><span class="num">${v}</span><small class="en">${esc(t('Web.Person.' + k + 'En'))}</small></div>`).join('')}</div></div>
        ${n.grudge ? `<p class="ln">${esc(t('Web.Person.GrudgeOf', { Name: n.grudge.name, V: n.grudge.v }))}</p>` : ''}
      </div>
      <div class="box">${head('Secret')}${secrets.length ? secrets.map(([c, s]) => `<div class="secret"><span class="tg" style="color:${c}">${ico('heart')}</span><p>${esc(s)}</p></div>`).join('') : `<p class="none">${esc(t('Web.Person.NoSecret'))}</p>`}
        ${head('Faith')}${n.god ? `<p>${esc(t('Web.Person.FaithLine', { God: n.god, V: n.faith, Lead: n.lead }))}</p><div class="faithbar"><i style="width:${Math.min(100, n.faith)}%"></i><i class="sec2" style="left:${Math.max(0, Math.min(100, n.faith - n.lead))}%"></i></div>` : `<p class="none">—</p>`}
        <div class="kv"><span>${esc(t('Web.Person.Chosen'))}</span><span>${esc(n.chosen || t('Web.Person.NotChosen'))}</span></div>
        <p class="tealk">${esc(t('Web.Person.InnerNote'))}</p></div></div>`;
  }

  function viewLife() {
    const L = data.life || [];
    if (!L.length) return `<p class="none">${esc(t('Web.Person.NoLife'))}</p>`;
    return `<div class="cols lifec"><div class="box tl">${L.map(e => `<div class="ev ${e.kind}"><span class="tt">T${String(e.turn).padStart(2, '0')}</span><span class="m"></span>
      <span class="c"><span class="kd">${esc(t(e.kind === 'chr' ? 'Web.Person.LifeChr' : 'Web.Person.LifeExp'))}</span><b>${esc(e.text)}</b>
      ${e.kind === 'exp' ? `<small>${[e.other ? t('Web.Person.LifeWith', { Name: e.other }) : '', e.count > 1 ? t('Web.Person.LifeTimes', { Count: e.count }) : '', e.last > e.turn ? t('Web.Person.LifeRange', { From: e.turn, To: e.last }) : ''].filter(Boolean).map(esc).join(' · ')}</small>` : ''}</span>
      ${e.oh ? `<button class="mini" data-pick="${e.oh}">${ico('person')}</button>` : ''}</div>`).join('')}</div>
      <div class="box"><p class="dim">${esc(t('Web.Person.LifeNote'))}</p></div></div>`;
  }

  function viewKin() {
    const f = data.family;
    if (!f) return `<p class="none">—</p>`;
    return `<div class="cols kin"><div class="kinhead"><span class="dia sm"><b>${ico('tree')}</b></span><b>${esc(f.line)}</b><span class="grow"></span><small class="dim">${esc(t('Web.Person.KinTip'))}</small></div><div class="box tree" id="ptree"></div></div>`;
  }

  function drawTree() {
    const el = page.querySelector('#ptree'); if (!el) return;
    const f = data.family, W = 1080, rows = [62, 200, 338, 450];
    const nodes = [], links = [];
    const add = (x, y, n, sub, k = '') => { nodes.push({ x, y, n, sub, k }); return nodes.length - 1; };
    const desc = p => [p.role, p.sex, p.age != null ? p.age : ''].filter(v => v !== '' && v != null).join(' · ') + (p.dead ? t('Web.Person.Dead') : '');
    const me = add(W / 2, rows[1], { name: data.name }, data.age != null ? t('Web.Person.Age') + ' ' + data.age : '', 'self');
    if (f.adam) { const a = add(W / 2, rows[0], { name: t('Web.Person.Adam') }, t('Web.Person.AdamNote'), 'adam'); links.push(['line', a, me]); add(W / 2 - 260, rows[1], { name: t('Web.Person.AdamSibs') }, '', 'adam'); }
    else {
      const ps = f.parents.map((p, i) => add(W / 2 + (f.parents.length > 1 ? (i ? 90 : -90) : 0), rows[0], p, desc(p), p.dead ? 'dead' : ''));
      if (ps.length === 2) links.push(['pair', ps[0], ps[1]]);
      if (ps.length) links.push(['down', ps[0], ps[ps.length - 1], me]);
      f.siblings.slice(0, 5).forEach((s, i) => { const b = add(W / 2 - 200 - i * 140, rows[1], s, desc(s), s.dead ? 'dead' : ''); if (ps.length) links.push(['sib', b, ps[0], ps[ps.length - 1]]); });
    }
    const sp = f.spouses.slice(0, 2).map((s, i) => { const k = add(W / 2 + 190 + i * 150, rows[1], s, desc(s) + (s.political ? ' · ' + t('Web.Person.Political') : ''), s.dead ? 'dead' : ''); links.push(['pair', i ? nodes.length - 2 : me, k]); return k; });
    const kidX = sp.length ? (nodes[me].x + nodes[sp[0]].x) / 2 : W / 2;
    f.children.slice(0, 7).forEach((c, i, arr) => { const k = add(kidX + (i - (arr.length - 1) / 2) * 140, rows[2], c, desc(c), c.dead ? 'dead' : ''); links.push(['down', me, sp.length ? sp[0] : me, k]); });
    f.grandchildren.slice(0, 7).forEach((c, i, arr) => add(kidX + (i - (arr.length - 1) / 2) * 140, rows[3], c, desc(c), c.dead ? 'dead' : ''));
    const N = i => nodes[i];
    const path = l => {
      if (l[0] === 'pair') { const a = N(l[1]), b = N(l[2]); return `<line x1="${a.x + 26}" y1="${a.y}" x2="${b.x - 26}" y2="${b.y}" stroke="rgba(233,185,73,.6)" stroke-width="1.5"/>`; }
      if (l[0] === 'line') { const a = N(l[1]), b = N(l[2]); return `<line x1="${a.x}" y1="${a.y + 26}" x2="${b.x}" y2="${b.y - 26}" stroke="rgba(79,216,189,.5)" stroke-width="1.2" stroke-dasharray="4 4"/>`; }
      if (l[0] === 'down') { const a = N(l[1]), b = N(l[2]), c = N(l[3]), mx = (a.x + b.x) / 2, my = (a.y + c.y) / 2 + 4; return `<path d="M${mx} ${a.y} V${my} H${c.x} V${c.y - 26}" fill="none" stroke="rgba(239,228,204,.35)" stroke-width="1.2"/>`; }
      const s = N(l[1]), a = N(l[2]), b = N(l[3]), mx = (a.x + b.x) / 2, my = (a.y + s.y) / 2 + 4;
      return `<path d="M${s.x} ${s.y - 26} V${my} H${mx}" fill="none" stroke="rgba(239,228,204,.25)" stroke-width="1.2" stroke-dasharray="4 4"/>`;
    };
    const gen = [0, 1, 2, 3].map(i => `<text x="4" y="${rows[i] + 4}" class="s">${esc(t('Web.Person.Gen' + i))}</text>`).join('');
    const R = rankLook(data.rank);
    el.innerHTML = `<svg viewBox="0 0 ${W} 500">${gen}${links.map(path).join('')}${nodes.map(n => {
      const pick = n.n.h && n.n.pick && !n.n.dead && n.k !== 'self';
      const stroke = n.k === 'self' ? R.line : n.k === 'adam' ? '#4fd8bd' : 'rgba(239,228,204,.45)';
      return `<g class="nd ${n.k} ${pick ? 'pick' : ''}" ${pick ? `data-pick="${n.n.h}"` : ''} transform="translate(${n.x},${n.y})"><rect x="-18" y="-18" width="36" height="36" transform="rotate(45)" fill="${n.k === 'self' ? '#2a1d23' : '#1d1419'}" stroke="${stroke}" stroke-width="${n.k === 'self' ? 2 : 1.2}" ${n.k === 'adam' ? 'stroke-dasharray="3 3"' : ''}/>
        <text text-anchor="middle" y="5" class="g">${esc(glyph(n.n.name))}</text><text text-anchor="middle" y="44" class="nmx">${esc(n.n.name)}</text><text text-anchor="middle" y="60" class="s">${esc(n.sub)}</text></g>`; }).join('')}
      ${!f.children.length ? `<text x="${kidX}" y="${rows[2] + 4}" text-anchor="middle" class="s">${esc(t('Web.Person.NoKids'))}</text>` : ''}</svg>`;
    el.querySelectorAll('[data-pick]').forEach(g => g.onclick = () => action('person.pick', g.dataset.pick));
  }

  function slotRow(r, code, i, icon) {
    const own = data.own;
    const btns = [];
    if (r.remove && own) btns.push(`<button class="chg" data-slot="${code} ${i}" ${r.remove.ok ? '' : 'disabled'}>${esc(r.remove.label)}</button>`);
    if (r.choose && (own || r.gift)) btns.push(`<button class="chg ${r.gift ? 'gold' : ''}" data-slot="${code + 1} ${i}">${esc(r.gift ? t('Web.Person.Gift') : t('Web.Person.Change'))}</button>`);
    const open = data.chooser && data.chooser.kind === (code === 0 ? 1 : 2) && data.chooser.slot === i;
    const empty = r.content === t('CityPanel.Empty') || !r.content;
    return `<div class="gear ${empty ? 'empty' : ''} ${r.gift ? 'gift' : ''}"><span class="sl">${ico(r.gift ? 'heart' : icon)}</span><span class="nm"><b>${esc(r.slot)}</b><br>${esc(r.content)}${r.note ? `<br><small class="note">${esc(r.note)}</small>` : ''}${r.remove && !r.remove.ok && r.remove.why ? `<br><small class="dim">${esc(r.remove.why)}</small>` : ''}</span>${btns.join('')}</div>
      ${open ? chooserHtml() : ''}`;
  }
  function chooserHtml() {
    const c = data.chooser;
    return `<div class="chooser"><div class="sec">${esc(c.title)}</div>${c.options.map((o, i) => `<button class="opt" data-slot="4 ${i}" ${o.ok ? '' : 'disabled'}><span>${esc(o.label)}</span>${o.ok ? '' : `<small class="warn">${esc(o.why)}</small>`}</button>`).join('')}</div>`;
  }
  function viewGear() {
    const gear = data.gear || [], skills = data.skills || [];
    return `<div class="cols gearc">
      <div class="box scroll">${head('Gear')}${gear.map((r, i) => slotRow(r, 0, i, i === 0 ? 'sword' : 'pentacle')).join('')}
        <div class="sec">${esc(t('Web.Person.Combat'))}</div>
        <div class="combat"><div>${esc(t('Web.Person.Divinity'))}<b>${data.div}</b></div><div>${esc(t('Web.Person.Wounded'))}<b>${data.wounded}</b></div><div>${esc(t('Web.Person.Attacks'))}<b>${data.attacks}</b></div><div>${esc(t('Web.Person.Range'))}<b>${data.range}</b></div></div>
        ${aptHtml()}</div>
      <div class="box scroll">${head('Skills')}${skills.map((r, i) => slotRow(r, 2, i, 'book')).join('')}${holdHtml()}</div></div>`;
  }
  // 适性（L9c 配装，B7）：五类武器、三种甲 S ~ C 与分数，定没定型；穿着的合不合身；武器 × 术式的搭配
  function aptHtml() {
    const apt = data.aptitude || [];
    if (!apt.length) return '';
    return `<div class="sec">${esc(t('Web.Person.Aptitude'))}${data.frozen ? ` · ${esc(t('Web.Person.Frozen'))}` : ''}</div>
      <div class="apt">${apt.map(a => `<div class="${a.armor ? 'arm' : ''}"><small>${esc(a.name)}</small><b class="g${a.grade}">${esc(a.grade)}</b><small class="dim">${num(a.score)}</small></div>`).join('')}</div>
      ${(data.fits || []).map(f => `<p class="fitl">${esc(t('Web.Person.FitLine', { Item: f.name, Class: f.cls, Grade: f.grade, Mult: '×' + (Math.round(f.mult * 100) / 100) }))}</p>`).join('')}
      ${data.synergy ? `<p class="fitl syn">${esc(t('Web.Person.Synergy.' + data.synergy))}</p>` : ''}`;
  }
  // 个人持有（B7、C1 人物那半）：金币、奇珍份数、带着的东西；主角、神授的人能寄卖到所在的城、撤回
  function holdHtml() {
    if (data.gold == null) return '';
    const held = data.held || [], qz = data.qizhen || [];
    return `${head('Holdings')}<div class="combat"><div>${esc(t('Web.Person.Gold'))}<b>${Math.round(data.gold)}</b></div>${qz.map(q => `<div>${esc(q.name)}<b>${q.units}</b></div>`).join('')}</div>
      <div class="sec">${esc(t('Web.Person.Held'))}<button class="btn" data-market>${esc(t('Web.Person.ToMarket'))}</button></div>${held.length ? held.map((x, i) => `<div class="hld"><span>${esc(x.name)}</span><button class="btn ${x.ok ? '' : 'off'}" data-consign="${i}" title="${esc(x.why)}">${esc(t(x.consigned ? 'Web.Person.Withdraw' : 'Web.Person.Consign'))}</button></div>`).join('') : `<p class="dim">${esc(t('Web.Person.NoHeld'))}</p>`}`;
  }

  function actBtn(a, cls) {
    const ic = ACT_ICON[a.kind] || 'hand';
    if (cls === 'btn') return `<button class="btn ${a.ok ? '' : 'off'}" data-act="${a.i}" title="${esc(a.why)}">${ico(ic)}<span>${esc(a.label)}</span></button>`;
    return `<button class="act ${a.ok ? '' : 'off'}" data-act="${a.i}" title="${esc(a.why)}"><span class="jd">${ico(ic)}</span><span class="t"><b>${esc(a.label)}</b>${a.ok ? `<small>${esc(a.kind.toUpperCase())}</small>` : `<small class="why">${esc(t('Web.Person.Cannot', { Why: a.why }))}</small>`}</span></button>`;
  }
  function revealBtn(cls) {
    const p = data.panel || {};
    if (cls === 'btn') return `<button class="btn ${p.ok ? '' : 'off'}" data-reveal title="${esc(p.why)}">${ico('eye')}<span>${esc(t('Web.Person.Reveal'))}</span></button>`;
    return `<button class="act red ${p.ok ? '' : 'off'}" data-reveal><span class="jd">${ico('eye')}</span><span class="t"><b>${esc(t('Web.Person.Reveal'))}</b><small>REVEAL</small></span></button>`;
  }
  function actsBar() {
    if (!data.own) {
      const gift = (data.gear || []).findIndex(r => r.gift);
      return (data.panel ? revealBtn('act') : `<span class="act off"><span class="jd">${ico('eye')}</span><span class="t"><b>${esc(t('Web.Person.Revealed'))}</b></span></span>`) +
        (gift >= 0 ? `<button class="act" data-slot="1 ${gift}" data-giftjump><span class="jd">${ico('heart')}</span><span class="t"><b>${esc(t('Web.Person.Gift'))}</b><small>${esc(t('Web.Person.GiftEn'))}</small></span></button>` : '');
    }
    // 神授（L9c，2026-11-01 用户定）：没神授的本国人只给「神授」（他照自己的 AI 做事）；神授了的照主角那样直接操控，多一个「撤回神授」
    if (!data.protagonist && !data.granted)
      return data.canGrant ? `<button class="act gold" data-grant="1" title="${esc(t('Web.Person.GrantHint'))}"><span class="jd">${ico('crystal')}</span><span class="t"><b>${esc(t('Web.Person.Grant'))}</b><small>${esc(t('Web.Person.GrantEn'))}</small></span></button>` : '';
    const all = (data.actions || []).map((a, i) => ({ ...a, i }));
    const revoke = data.granted ? `<button class="act" data-grant="0"><span class="jd">${ico('hand')}</span><span class="t"><b>${esc(t('Web.Person.Revoke'))}</b><small>${data.locked ? esc(t('Web.Person.Locked')) : 'REVOKE'}</small></span></button>` : '';
    return revoke + [...all.filter(a => a.ok), ...all.filter(a => !a.ok)].map(a => actBtn(a, 'act')).join('');   // 能做的在前
  }

  /* ---------- 闪卡 ---------- */
  function syncHolo() {
    const slot = page.querySelector('.pslot');
    const c = { kind: 'person', rank: data.rank, rankName: data.rankName, glyph: glyph(data.name), name: data.name, role: data.status || data.civ, foreign: data.own ? '' : t('Web.Person.Foreign', { Civ: data.civ }),
      div: data.div ?? 0, cap: data.cap ?? 0, hideDiv: !see(), age: data.age, god: data.god, inner: data.inner ? innerLine() : '', model: data.model };
    const key = JSON.stringify(c);
    if (!holo) { holo = createHolo(page); holoKey = ''; }
    if (!holo) return;   // 开不了 WebGL：网页画的菱形头像照旧
    if (key !== holoKey) { holoKey = key; holo.setCards([{ el: () => page.querySelector('.pslot'), card: c }]); }   // 贴图画好前页面可能又重画了：占位格现取
    else holo.kick?.();
    holo.voice(!!data.inner);
  }

  /* ---------- 操作 ---------- */
  function wire(scope) {
    scope.querySelectorAll('[data-close]').forEach(b => b.onclick = () => action('person.close'));
    scope.querySelectorAll('[data-open]').forEach(b => b.onclick = () => show(true));
    scope.querySelectorAll('[data-back]').forEach(b => b.onclick = () => show(false));
    scope.querySelectorAll('[data-tab]').forEach(b => b.onclick = () => { tab = b.dataset.tab; render(); });
    scope.querySelectorAll('[data-voice]').forEach(b => b.onclick = () => action('voice'));
    scope.querySelectorAll('[data-rel]').forEach(b => b.onclick = () => { const i = +b.dataset.rel; relSel = relSel === i ? -1 : i; render(); });
    scope.querySelectorAll('[data-pick]').forEach(b => b.onclick = () => action('person.pick', b.dataset.pick));
    scope.querySelectorAll('[data-reveal]').forEach(b => b.onclick = () => reveal());
    scope.querySelectorAll('[data-market]').forEach(b => b.onclick = () => window.__xw.open('market', 'sell'));
    scope.querySelectorAll('[data-consign]').forEach(b => b.onclick = async () => {   // 寄卖 / 撤回（卖出拿九成）
      const x = (data.held || [])[+b.dataset.consign];
      if (!x || !x.ok) { result = x ? x.why : ''; draw(); return; }
      const r = await command({ Verb: 'MarketConsign', Issuer: data.h, Item: x.item, City: x.city, Flag: x.consigned });
      result = r.ok ? '' : (r.text || r.code || ''); draw();
    });
    scope.querySelectorAll('[data-grant]').forEach(b => b.onclick = async () => { const r = await command({ Verb: 'Grant', Target: data.h, Flag: b.dataset.grant === '1' }); result = r.ok ? '' : (r.text || r.code || ''); draw(); });   // 神授 / 撤回（L9c）
    scope.querySelectorAll('[data-act]').forEach(b => b.onclick = () => {
      const a = (data.actions || [])[+b.dataset.act]; if (!a) return;
      if (!a.ok) { result = a.why; draw(); return; }
      if (['Move', 'Attack', 'LeaveCity'].includes(a.kind) && !page.hidden) show(false);   // 要在地图上点格：先关页
      action('person.act', b.dataset.act);
    });
    scope.querySelectorAll('[data-slot]').forEach(b => b.onclick = () => { if (b.dataset.giftjump) tab = 'gear'; action('person.slot', b.dataset.slot); if (b.dataset.giftjump && page.hidden) show(true); });
  }
  async function reveal() {
    if (busy || !data.panel) return;
    busy = true;
    const r = await command({ Verb: 'YogPanel', Target: data.h });
    busy = false;
    result = r.text || r.code || '';
    draw();
  }

  async function show(on) {
    if (on === !page.hidden) return;
    if (on && !data.h) return;
    if (on) addEventListener('keydown', onKey, true);
    else { removeEventListener('keydown', onKey, true); if (holo) { holo.dispose(); holo = null; holoKey = ''; } result = ''; }
    page.hidden = !on;
    if (on) document.body.dataset.page = 'person'; else if (document.body.dataset.page === 'person') delete document.body.dataset.page;
    action('page', on ? 'person' : '');
    if (on) render();
    drawCard();
    reportRects();
  }
  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
    else if (/^[1-6]$/.test(e.key)) { e.preventDefault(); tab = TABS[+e.key - 1][0]; render(); }
  }

  onOpen('person', show);
  return { show };
}

const num = v => Math.round((v || 0) * 10) / 10;
const signed = v => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(Math.round(v || 0));

const CSS = `
.person-page .apt { display: grid; grid-template-columns: repeat(5, minmax(0,1fr)); gap: 4px; margin: 6px 0; }
.person-page .apt > div { display: flex; flex-direction: column; align-items: center; padding: 4px 0; background: rgba(11,7,9,.45); }
.person-page .apt > div.arm { background: rgba(60,40,20,.35); }
.person-page .apt b { font-family: var(--f-display); font-size: 16px; }
.person-page .apt .gS { color: var(--gold); } .person-page .apt .gA { color: var(--bone); } .person-page .apt .gB { color: var(--bone-dim); } .person-page .apt .gC { color: var(--rose); }
.person-page .fitl { margin: 3px 0; font-size: 12px; color: var(--bone-dim); } .person-page .fitl.syn { color: var(--gold); }
.person-page .hld { display: flex; justify-content: space-between; align-items: center; gap: 8px; padding: 4px 0; font-size: 13px; border-bottom: 1px solid rgba(239,228,204,.06); }
.pcard { position: absolute; left: 380px; bottom: 24px; width: 356px; padding: 16px 18px 14px; box-sizing: border-box; border-top: 2px solid var(--crimson); clip-path: polygon(0 0,calc(100% - 18px) 0,100% 18px,100% 100%,0 100%); overflow: hidden; }
.pcard .x { position: absolute; right: 22px; top: 8px; width: 26px; height: 26px; background: transparent; border: 0; color: var(--bone-dim); font-size: 18px; cursor: pointer; }
.pcard .who, .person-page .kinhead { display: flex; gap: 14px; align-items: center; }
.pcard .nm { display: flex; flex-direction: column; min-width: 0; }
.pcard .nm b { font-family: var(--f-display); font-weight: 900; font-size: 21px; }
.pcard .nm small { font-size: 12px; color: var(--bone-dim); }
.person-page .dia, .pcard .dia { width: 48px; height: 48px; margin: 6px; flex: none; transform: rotate(45deg); border: 2px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; box-shadow: 0 0 0 4px rgba(233,185,73,.12); }
.person-page .dia b, .pcard .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-weight: 900; font-size: 20px; color: var(--gold); display: flex; }
.person-page .dia.sm { width: 26px; height: 26px; margin: 4px; box-shadow: none; } .person-page .dia.sm b { font-size: 14px; }
.chipz { display: flex; gap: 6px; flex-wrap: wrap; margin-top: 10px; }
.chipz span { font-size: 11px; padding: 1px 8px; border: 1px solid var(--bone-faint); color: var(--bone-dim); clip-path: polygon(6px 0,100% 0,100% 100%,0 100%,0 6px); white-space: nowrap; }
.chipz span.hot { border-color: rgba(215,38,58,.6); color: var(--rose); } .chipz span.gold { border-color: rgba(233,185,73,.6); color: var(--gold); }
.pcard .errand, .person-page .errand { margin-top: 10px; display: flex; flex-direction: column; gap: 6px; font-size: 13px; }
.pcard .segbar, .person-page .segbar { position: relative; height: 6px; background: rgba(239,228,204,.12); overflow: hidden; }
.pcard .segbar i, .person-page .segbar i { display: block; height: 100%; background: linear-gradient(90deg, var(--gold), #f3d27c); }
.person-page .segbar.teal i { background: linear-gradient(90deg, var(--teal), #bff3e7); }
.pcard .segbar::after, .person-page .segbar::after { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(90deg, transparent 0 9px, rgba(11,7,9,.9) 9px 11px); }
.pcard .warn, .person-page .warn { font-size: 11px; color: var(--rose); }
.pcard .inner1 { margin-top: 10px; padding: 8px 10px; border-left: 2px solid var(--teal); background: rgba(11,7,9,.5); display: flex; flex-direction: column; gap: 2px; }
.tealk { color: var(--teal); font-size: 12px; letter-spacing: 1px; }
.pcard .hand, .person-page .hand { font-family: var(--f-hand); font-size: 17px; line-height: 1.45; color: #bff3e7; }
.pcard .btns { display: flex; gap: 8px; margin-top: 12px; }
.pcard .btn { flex: 1; min-width: 0; height: 36px; display: flex; align-items: center; justify-content: center; gap: 6px; padding: 0 8px; background: transparent; border: 1px solid rgba(239,228,204,.4); font-size: 13px; cursor: pointer; white-space: nowrap; overflow: hidden; position: relative; }
.pcard .btn span { overflow: hidden; text-overflow: ellipsis; }
.pcard .btn:hover { background: rgba(239,228,204,.1); } .pcard .btn.off { opacity: .45; }
.pcard .btn .ico { font-size: 15px; color: var(--gold); flex: none; }
.pcard .btn.prime { background: var(--crimson); border-color: var(--crimson); color: #fff; } .pcard .btn.prime .ico { color: #fff; }
.pcard .btn.prime::before { content: ""; position: absolute; inset: 0; background: repeating-linear-gradient(135deg, rgba(0,0,0,.12) 0 3px, transparent 3px 9px); }
.pcard .btn.prime > * { position: relative; }
.pcard .ghost { font-size: 46px; bottom: -4px; }

.person-page { position: absolute; inset: 0; background: rgba(11,7,9,.55); animation: ppIn .35s ease; overflow: hidden; }
@keyframes ppIn { from { opacity: 0; transform: scale(.98); } to { opacity: 1; transform: none; } }
.person-page .pbody { position: absolute; inset: 0; }
.person-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; z-index: 3; }
.person-page .phead .grow, .person-page .grow { flex: 1; }
.person-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.person-page .phead .res { font-size: 13px; color: var(--bone-dim); max-width: 520px; text-align: right; }
.person-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.person-page .pleft { position: absolute; left: 28px; top: 92px; width: 340px; bottom: 24px; display: flex; flex-direction: column; gap: 14px; }
.person-page .pslot { position: relative; width: 320px; height: 512px; margin: 0 10px; flex: none; }
.person-page .pface { position: absolute; inset: 0; border: 2px solid; background: #241820; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 12px; }
.person-page.holo-on .pface { opacity: 0; }
.person-page .pface b { font-family: var(--f-display); font-size: 96px; font-weight: 900; } .person-page .pface span { font-family: var(--f-display); font-size: 20px; letter-spacing: 6px; }
.person-page .pstat { display: flex; flex-direction: column; gap: 8px; font-size: 13px; padding: 0 10px; min-height: 0; overflow: hidden; }
.person-page .pstat .row { display: flex; gap: 10px; align-items: center; } .person-page .pstat .row .ico { font-size: 16px; color: var(--gold); }
.person-page .pstat .row.bad .ico { color: var(--rose); }
.person-page .ptabs { position: absolute; left: 392px; right: 28px; top: 92px; height: 54px; display: flex; gap: 4px; z-index: 3; }
.person-page .tab { position: relative; flex: 1; min-width: 0; display: flex; align-items: center; gap: 10px; padding: 0 14px; background: rgba(11,7,9,.6); border: 0; border-bottom: 2px solid transparent; cursor: pointer; text-align: left; color: var(--bone); }
.person-page .tab > .ico { font-size: 22px; color: var(--bone-dim); }
.person-page .tab b { display: block; font-family: var(--f-display); font-weight: 600; font-size: 16px; white-space: nowrap; }
.person-page .tab small { display: block; font-family: var(--f-tech); font-size: 9px; letter-spacing: 2px; color: rgba(239,228,204,.45); text-transform: uppercase; white-space: nowrap; }
.person-page .tab:hover { background: rgba(48,34,40,.8); }
.person-page .tab[aria-selected="true"] { background: rgba(48,34,40,.92); border-bottom-color: var(--crimson); }
.person-page .tab[aria-selected="true"] > .ico { color: var(--gold); }
.person-page .tab.teal[aria-selected="true"] { border-bottom-color: var(--teal); } .person-page .tab.teal > .ico { color: var(--teal); }
.person-page .tab .lk { position: absolute; right: 8px; top: 6px; font-style: normal; font-size: 11px; color: rgba(239,228,204,.45); }
.person-page .tab.locked b, .person-page .tab.locked > .ico { opacity: .45; }
.person-page .pmain { position: absolute; left: 392px; right: 28px; top: 158px; bottom: 104px; padding: 20px 24px; box-sizing: border-box; overflow: hidden; z-index: 3; }
.person-page .pmain > .ghost { font-size: 80px; bottom: -10px; }
.person-page .pacts { position: absolute; left: 392px; right: 28px; bottom: 24px; height: 68px; display: flex; align-items: center; gap: 10px; padding: 0 16px; box-sizing: border-box; overflow-x: auto; overflow-y: hidden; scrollbar-width: none; z-index: 3; }
.person-page .pacts::-webkit-scrollbar { display: none; }
.person-page .pacts .lbl { display: flex; flex-direction: column; gap: 2px; margin-right: 6px; white-space: nowrap; } .person-page .pacts .lbl b { font-family: var(--f-display); font-size: 15px; }
.person-page .act { position: relative; flex: none; height: 48px; display: flex; align-items: center; gap: 9px; padding: 0 14px 0 10px; background: rgba(11,7,9,.75); border: 1px solid rgba(239,228,204,.35); cursor: pointer; white-space: nowrap; clip-path: polygon(0 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%); color: var(--bone); transition: background .2s, transform .15s; }
.person-page .act:hover { background: rgba(48,34,40,.9); transform: translateY(-2px); }
.person-page .act .jd { width: 24px; height: 24px; transform: rotate(45deg); border: 1px solid currentColor; display: flex; align-items: center; justify-content: center; transition: transform .35s cubic-bezier(.2,1.4,.4,1); }
.person-page .act .jd .ico { transform: rotate(-45deg); font-size: 14px; }
.person-page .act:hover .jd { transform: rotate(135deg); } .person-page .act:hover .jd .ico { transform: rotate(-135deg); }
.person-page .act .t { display: flex; flex-direction: column; line-height: 1.15; } .person-page .act .t b { font-size: 14px; font-weight: 500; }
.person-page .act .t small { font-family: var(--f-tech); font-size: 9px; letter-spacing: 2px; opacity: .6; }
.person-page .act .t small.why { font-family: var(--f-body); font-size: 11px; letter-spacing: 0; opacity: .9; color: var(--rose); max-width: 150px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.person-page .act.red { background: var(--crimson); border-color: var(--crimson); color: #fff; } .person-page .act.teal { border-color: var(--teal); color: var(--teal); }
.person-page .act.off { opacity: .5; } .person-page .act.off:hover { transform: none; }

.person-page .cols { display: grid; gap: 20px; height: 100%; min-height: 0; }
.person-page .cols.c3 { grid-template-columns: repeat(3, minmax(0,1fr)); } .person-page .cols.c2 { grid-template-columns: 1.1fr 1fr; }
.person-page .cols.bond { grid-template-rows: auto minmax(0,1fr); } .person-page .cols.bond .top { height: auto; }
.person-page .cols.split { grid-template-columns: minmax(0,1fr) minmax(0,1fr); }
.person-page .cols.lifec { grid-template-columns: minmax(0,1fr) 260px; } .person-page .cols.kin { grid-template-rows: auto minmax(0,1fr); }
.person-page .cols.gearc { grid-template-columns: minmax(0,1fr) minmax(0,1fr); }
.person-page .box { position: relative; min-width: 0; min-height: 0; font-size: 13px; }
.person-page .box.scroll, .person-page .box.rel, .person-page .box.tl { overflow: auto; padding-right: 6px; }
.person-page .head { display: flex; align-items: baseline; gap: 10px; margin-bottom: 10px; } .person-page .head b { font-family: var(--f-display); font-weight: 600; font-size: 16px; white-space: nowrap; }
.person-page .head .dots, .person-page .sec::after { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.person-page .sec { display: flex; align-items: center; gap: 8px; margin: 12px 0 6px; font-family: var(--f-display); font-size: 14px; color: var(--bone-dim); }
.person-page .sec::after { content: ""; }
.person-page .dim { color: var(--bone-dim); } .person-page .gold { color: var(--gold); } .person-page .teal { color: var(--teal); }
.person-page p { margin: 4px 0; line-height: 1.6; } .person-page .ln { margin: 3px 0; } .person-page .small { font-size: 12px; }
.person-page .none { color: var(--bone-dim); font-size: 13px; }
.person-page .num { font-family: var(--f-tech); font-variant-numeric: tabular-nums; }
.person-page .kv { display: flex; justify-content: space-between; gap: 14px; padding: 5px 0; } .person-page .kv span:first-child { color: var(--bone-dim); white-space: nowrap; } .person-page .kv span:last-child { text-align: right; }
.person-page .stat4 { display: grid; grid-template-columns: repeat(2, minmax(0,1fr)); gap: 10px 20px; }
.person-page .stat4 .s { display: flex; flex-direction: column; gap: 5px; } .person-page .stat4 .s div:first-child { display: flex; justify-content: space-between; }
.person-page .bar { height: 4px; background: var(--bone-faint); overflow: hidden; } .person-page .bar i { display: block; height: 4px; background: var(--bone); }
.person-page .mbti { margin-top: 14px; padding: 12px 14px; border: 1px solid rgba(233,185,73,.35); background: rgba(233,185,73,.05); }
.person-page .mbti b { font-family: var(--f-display); color: var(--gold); font-size: 15px; }
.person-page .stack { display: flex; gap: 6px; margin: 10px 0 6px; } .person-page .stack span { flex: 1; padding: 6px 0; text-align: center; border: 1px solid var(--bone-faint); font-family: var(--f-tech); font-size: 13px; }
.person-page .stack span:first-child { border-color: var(--gold); color: var(--gold); } .person-page .stack small { display: block; font-family: var(--f-body); font-size: 10px; color: var(--bone-dim); }
.person-page .meter { display: flex; align-items: center; gap: 12px; margin-bottom: 6px; } .person-page .bignum { font-family: var(--f-tech); font-weight: 600; font-size: 40px; line-height: 1; }
.person-page .lv { font-family: var(--f-display); font-size: 17px; font-weight: 600; }
.person-page .ladder { display: flex; margin: 6px 0 12px; } .person-page .ladder .st { flex: 1; position: relative; display: flex; justify-content: center; }
.person-page .ladder .st i { width: 14px; height: 14px; transform: rotate(45deg); border: 1px solid var(--bone-dim); background: var(--plum); position: relative; z-index: 1; }
.person-page .ladder .st.on i { background: var(--gold); border-color: var(--gold); } .person-page .ladder .st.cur i { box-shadow: 0 0 0 4px rgba(233,185,73,.25); }
.person-page .ladder .st.q.on i { background: var(--crimson); border-color: var(--crimson); }
.person-page .ladder .st:not(:last-child)::after { content: ""; position: absolute; left: 50%; right: -50%; top: 7px; height: 1px; background: var(--bone-faint); }
.person-page .gaze { display: flex; gap: 12px; align-items: center; padding: 8px 10px; background: rgba(11,7,9,.5); margin-bottom: 6px; }
.person-page .gaze .g { width: 30px; height: 30px; flex: none; display: flex; align-items: center; justify-content: center; border: 1px solid var(--teal); color: var(--teal); transform: rotate(45deg); }
.person-page .gaze .g .ico { transform: rotate(-45deg); font-size: 16px; } .person-page .gaze .nm { flex: 1; min-width: 0; line-height: 1.4; } .person-page .gaze .nm b { font-family: var(--f-display); font-size: 14px; }
.person-page .gaze .big { font-size: 22px; color: var(--teal); }
.person-page .craft { display: grid; grid-template-columns: 90px 1fr 40px; gap: 8px 12px; align-items: center; } .person-page .craft .num { text-align: right; }
.person-page .doing { padding: 10px 12px; background: rgba(11,7,9,.55); border-left: 2px solid var(--gold); }
.person-page .web svg { width: 100%; height: calc(100% - 24px); display: block; }
.person-page svg text { font-family: var(--f-body); font-size: 12px; fill: var(--bone); } .person-page svg text.g { font-family: var(--f-display); font-size: 14px; } .person-page svg text.g.big { font-size: 20px; font-weight: 900; }
.person-page svg text.s { font-size: 11px; fill: rgba(239,228,204,.55); } .person-page svg text.nmx { font-family: var(--f-display); font-size: 14px; font-weight: 600; }
.person-page .nd[data-rel], .person-page .nd.pick { cursor: pointer; } .person-page .nd[data-rel]:hover rect, .person-page .nd.on rect, .person-page .nd.pick:hover rect { stroke: var(--gold); stroke-width: 2; }
.person-page .nd.dead { opacity: .5; }
.person-page .legend { position: absolute; left: 0; bottom: 0; display: flex; flex-wrap: wrap; gap: 12px; font-size: 11px; color: var(--bone-dim); }
.person-page .legend i { display: inline-block; width: 14px; height: 3px; margin-right: 4px; vertical-align: middle; }
.person-page .rrow { display: flex; gap: 12px; align-items: center; width: 100%; padding: 8px 10px; border: 0; border-left: 2px solid transparent; background: transparent; text-align: left; cursor: pointer; color: var(--bone); box-sizing: border-box; }
.person-page .rrow:hover { background: rgba(239,228,204,.06); } .person-page .rrow.on { background: rgba(239,228,204,.1); border-left-color: var(--gold); }
.person-page .rrow .sd { width: 20px; height: 20px; flex: none; transform: rotate(45deg); border: 1px solid var(--bone-dim); display: flex; align-items: center; justify-content: center; }
.person-page .rrow .sd b { transform: rotate(-45deg); font-family: var(--f-display); font-size: 11px; }
.person-page .rrow .nm { flex: 1; min-width: 0; } .person-page .rrow .nm b { font-family: var(--f-display); font-weight: 600; font-size: 15px; } .person-page .rrow .nm small { display: block; font-size: 12px; color: var(--bone-dim); }
.person-page .emo { display: flex; gap: 5px; flex-wrap: wrap; justify-content: flex-end; } .person-page .emo span { font-size: 11px; padding: 1px 6px; border: 1px solid currentColor; white-space: nowrap; }
.person-page .why { margin: 0 0 6px 42px; padding: 8px 12px; border-left: 1px dashed var(--bone-faint); font-size: 12px; line-height: 1.8; color: var(--bone-dim); } .person-page .why b { color: var(--bone); font-weight: 500; }
.person-page .lock { position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 14px; text-align: center; color: var(--gold); }
.person-page .lock.teal { color: var(--teal); }
.person-page .lock .big { width: 80px; height: 80px; transform: rotate(45deg); border: 2px solid currentColor; display: flex; align-items: center; justify-content: center; }
.person-page .lock .big .ico { transform: rotate(-45deg); font-size: 38px; }
.person-page .lock h3 { margin: 6px 0 0; font-family: var(--f-display); font-size: 22px; letter-spacing: 2px; color: var(--bone); }
.person-page .lock p { max-width: 480px; font-size: 14px; color: var(--bone-dim); }
.person-page .thought { font-family: var(--f-hand); font-size: 26px; line-height: 1.6; color: #bff3e7; padding: 14px 20px; border-left: 3px solid var(--teal); background: rgba(11,7,9,.55); margin-bottom: 16px; }
.person-page .say2 { display: grid; grid-template-columns: 160px 1fr; gap: 14px; align-items: center; padding: 14px; border: 1px solid rgba(79,216,189,.35); background: rgba(79,216,189,.04); }
.person-page .ewh { display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 10px; }
.person-page .ewh > div { padding: 10px 12px; background: rgba(11,7,9,.55); } .person-page .ewh .k { font-family: var(--f-display); font-size: 19px; } .person-page .ewh .num { float: right; font-size: 24px; }
.person-page .ewh small { display: block; clear: both; margin-top: 4px; }
.person-page .secret { display: flex; gap: 12px; align-items: flex-start; padding: 8px 0; border-bottom: 1px dashed var(--bone-faint); } .person-page .secret .tg { font-size: 18px; }
.person-page .faithbar { position: relative; height: 12px; background: rgba(239,228,204,.08); margin: 8px 0; } .person-page .faithbar i { position: absolute; left: 0; top: 0; bottom: 0; background: linear-gradient(90deg, rgba(79,216,189,.3), var(--teal)); }
.person-page .faithbar i.sec2 { width: 2px; background: var(--rose); }
.person-page .tl::before { content: ""; position: absolute; left: 58px; top: 0; bottom: 0; width: 1px; background: repeating-linear-gradient(180deg, rgba(233,185,73,.4) 0 1px, transparent 1px 8px); }
.person-page .ev { position: relative; display: grid; grid-template-columns: 48px 22px 1fr auto; gap: 0 10px; align-items: start; padding: 6px 0; }
.person-page .ev .tt { font-family: var(--f-tech); font-size: 13px; color: var(--bone-dim); text-align: right; padding-top: 2px; }
.person-page .ev .m { width: 11px; height: 11px; margin: 5px 0 0 5px; transform: rotate(45deg); background: var(--plum); border: 1px solid var(--gold); }
.person-page .ev.chr .m { background: var(--crimson); border-color: var(--crimson); }
.person-page .ev .c b { font-weight: 500; font-size: 14px; } .person-page .ev .c small { display: block; font-size: 12px; color: var(--bone-dim); margin-top: 2px; }
.person-page .ev .kd { display: inline-block; font-size: 11px; padding: 0 6px; margin-right: 6px; border: 1px solid var(--bone-faint); color: var(--bone-dim); }
.person-page .ev.chr .kd { border-color: rgba(215,38,58,.6); color: var(--rose); }
.person-page .mini { width: 28px; height: 28px; background: transparent; border: 1px solid var(--bone-faint); color: var(--bone-dim); cursor: pointer; display: flex; align-items: center; justify-content: center; }
.person-page .tree svg { width: 100%; height: 100%; display: block; }
.person-page .gear { position: relative; display: flex; gap: 12px; align-items: center; padding: 10px 12px; background: rgba(11,7,9,.55); margin-bottom: 8px; }
.person-page .gear .sl { width: 38px; height: 38px; flex: none; border: 1px solid rgba(233,185,73,.5); display: flex; align-items: center; justify-content: center; color: var(--gold); transform: rotate(45deg); }
.person-page .gear .sl .ico { transform: rotate(-45deg); font-size: 20px; }
.person-page .gear.gift .sl { border-color: rgba(234,79,134,.6); color: var(--pink); }
.person-page .gear .nm { flex: 1; min-width: 0; line-height: 1.5; } .person-page .gear .nm b { font-family: var(--f-display); font-size: 14px; } .person-page .gear .note { color: #c9b8ff; }
.person-page .gear.empty { opacity: .6; }
.person-page .chg { flex: none; height: 28px; padding: 0 12px; background: transparent; border: 1px solid var(--bone-faint); font-size: 12px; cursor: pointer; color: var(--bone); }
.person-page .chg:hover:not(:disabled) { border-color: var(--gold); } .person-page .chg:disabled { opacity: .45; cursor: not-allowed; } .person-page .chg.gold { border-color: rgba(233,185,73,.6); color: var(--gold); }
.person-page .chooser { margin: -4px 0 10px 50px; padding: 6px 10px; border-left: 1px solid rgba(233,185,73,.5); }
.person-page .opt { display: flex; justify-content: space-between; gap: 10px; width: 100%; padding: 6px 4px; border: 0; border-bottom: 1px dashed var(--bone-faint); background: transparent; text-align: left; cursor: pointer; color: var(--bone); font-size: 13px; }
.person-page .opt:hover:not(:disabled) { background: rgba(239,228,204,.07); } .person-page .opt:disabled { opacity: .6; cursor: not-allowed; }
.person-page .combat { display: grid; grid-template-columns: repeat(4, minmax(0,1fr)); gap: 8px; } .person-page .combat div { padding: 8px 10px; background: rgba(11,7,9,.5); font-size: 12px; color: var(--bone-dim); }
.person-page .combat b { display: block; font-family: var(--f-tech); font-size: 20px; color: var(--bone); font-weight: 600; }
`;
