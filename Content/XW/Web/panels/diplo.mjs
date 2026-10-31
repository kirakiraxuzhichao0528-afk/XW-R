// 外交页（第一版落地 L9a-9）：照批二样张（RawAssets/UIProto/batch2.html 的 #diplo），用户定 B3 乙——谈判桌点「交易」才打开（游戏的谈判桌压在网页层之上）。
// 左列认识的国（关系值是它对我们的，正绿负红，有提议待答的标点）；中间选中的国：关系值大字、来源逐项条形、往来情报、最近的事、能下的、对方的议和与交易提议。
// 数据：本局话题 diplo（XWWebTopicsDiplo.cpp）。按钮照 Slate 外交面板的序号走：action('diplo.act', 序号)；点左列换国 action('diplo.pick', 文明句柄)。
import { t, needText, subscribe, action, ico, onOpen, reportRects } from '../xw.mjs';

const KEYS = ['Web.Memo.Close', 'Web.Diplo.Edicts', ...['Title', 'En', 'Known', 'Theirs', 'Ours', 'Sources', 'Info', 'Recent', 'Actions', 'Peace', 'Deal', 'NoCiv', 'DealNote'].map(k => 'Web.Diplo.' + k)];
const VERB_ICON = { Guard: 'castle', LiftGuard: 'dove', SendDelegation: 'envelope', ProposeDeal: 'trade', FormalWar: 'crossed_swords', SurpriseWar: 'dagger', HolyWar: 'sunpriest',
  ProposePeace: 'dove', AcceptPeace: 'shaking_hands', RejectPeace: 'hand', OpenTradeRoute: 'trade' };
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const sgn = v => (v > 0 ? '+' : '') + Math.round(v);
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountDiplo(root) {
  const page = document.createElement('section');
  page.className = 'diplo-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { civs: [] }, unsub = [];

  function sourcesHtml(op) {
    const max = Math.max(10, ...(op.sources || []).map(s => Math.abs(s.value)));
    return `<div class="src">${(op.sources || []).map(s => `<div><span>${esc(s.name)}</span><span class="sbar"><i style="${s.value >= 0 ? `left:50%;width:${s.value / max * 50}%;background:var(--mint)` : `right:50%;width:${-s.value / max * 50}%;background:var(--rose)`}"></i></span><span class="num ${s.value >= 0 ? 'p' : 'n'}">${sgn(s.value)}</span></div>`).join('')}</div>`;
  }

  const actBtn = a => `<button class="act ${a.danger ? 'danger' : ''} ${a.deal ? 'deal' : ''}" data-i="${a.i}" ${a.enabled ? '' : `disabled title="${esc(a.why)}"`}>${ico(VERB_ICON[a.verb] || 'edict')}<span><b>${esc(a.label)}</b>${a.enabled ? '' : `<small>${esc(a.why)}</small>`}</span></button>`;

  function render() {
    const civs = data.civs || [];
    const left = civs.length ? civs.map(c => `<button class="civ ${c.cur ? 'cur' : ''}" data-civ="${c.h}"><span class="dia"><b>${esc((c.king || c.name || '?')[0])}</b></span>
      <span class="nm"><b>${esc(c.name)}</b><small>${esc(c.king)} · ${esc(c.stateName)}</small></span><span class="op num ${c.opinion >= 0 ? 'p' : 'n'}">${sgn(c.opinion)}</span>${c.pending ? '<span class="dot"></span>' : ''}</button>`).join('')
      : `<p class="none">${esc(t('Web.Diplo.NoCiv'))}</p>`;
    let mid = '';
    if (data.valid) {
      const th = data.theirs || {}, ou = data.ours || {};
      mid = `<div class="glass cut-br panel who"><span class="dia big"><b>${esc(data.initial)}</b></span><span class="tx"><span class="en">CIVILIZATION</span><h2>${esc(data.title)}</h2><small>${esc(data.subtitle)}</small></span>
          <span class="opbig"><span class="num ${th.total >= 0 ? 'p' : 'n'}">${sgn(th.total || 0)}</span><small>${esc(t('Web.Diplo.Theirs'))} · ${esc(th.level)}</small><small>${esc(t('Web.Diplo.Ours'))} ${sgn(ou.total || 0)} · ${esc(ou.level)}</small></span></div>
        ${data.leaderLine ? `<p class="line">「${esc(data.leaderLine)}」</p>` : ''}
        <div class="glass cut-br panel">${sec('chainheart', t('Web.Diplo.Sources'), 'OPINION')}${sourcesHtml(th)}</div>
        <div class="glass cut-br panel">${sec('edict', t('Web.Diplo.Actions'), 'ACTIONS')}<div class="acts">${(data.actions || []).map(actBtn).join('')}<button class="act" data-edicts>${ico('quill')}<span>${esc(t('Web.Diplo.Edicts'))}</span></button></div><p class="note">${esc(t('Web.Diplo.DealNote'))}</p>
          ${(data.peace || []).length ? `${sec('dove', t('Web.Diplo.Peace'), 'PEACE')}<div class="acts">${data.peace.map(actBtn).join('')}</div>` : ''}
          ${(data.dealLines || []).length ? `${sec('trade', t('Web.Diplo.Deal'), 'DEAL')}${data.dealLines.map(l => `<p class="ln">${esc(l)}</p>`).join('')}<div class="acts">${(data.dealAnswers || []).map(actBtn).join('')}</div>` : ''}</div>`;
    }
    const right = data.valid ? `<div class="glass cut-br panel">${sec('eye', t('Web.Diplo.Info'), 'INTEL')}${(data.info || []).map(l => `<p class="ln">${esc(l)}</p>`).join('')}</div>
      <div class="glass cut-br panel">${sec('scroll', t('Web.Diplo.Recent'), 'RECENT')}${(data.recent || []).map(l => `<p class="ln">${esc(l)}</p>`).join('')}</div>` : '';
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('diplo')}</span><span><h1>${esc(t('Web.Diplo.Title'))}</h1><span class="en">${esc(t('Web.Diplo.En'))}</span></span><span class="ghost">ENVOYS</span><span class="grow"></span></header>
      <nav class="dleft glass cut-br">${sec('', t('Web.Diplo.Known'), 'KNOWN')}${left}</nav>
      <div class="dmid">${mid}</div>
      <aside class="dright">${right}</aside>`;
    page.querySelector('.back').onclick = () => show(false);
    const ed = page.querySelector('[data-edicts]'); if (ed) ed.onclick = () => window.__xw.open('edicts', { tab: 'Foreign', h: data.h, name: data.title });   // 对这一国下令…（结盟、禁运、借贷、联姻……在敕令页拟）
    page.querySelectorAll('[data-civ]').forEach(b => b.onclick = () => action('diplo.pick', b.dataset.civ));
    page.querySelectorAll('[data-i]').forEach(b => b.onclick = () => action('diplo.act', b.dataset.i));
    reportRects();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      unsub.push(subscribe('diplo', d => { data = d || { civs: [] }; render(); }));
      addEventListener('keydown', onKey, true);
    } else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'diplo'; else delete document.body.dataset.page;
    action('page', on ? 'diplo' : '');
    if (on) render(); else reportRects();
  }

  onOpen('diplo', show);
  return { show };
}

const CSS = `
.diplo-page { position: absolute; inset: 0; display: grid; grid-template-columns: 300px minmax(0,1fr) 380px; gap: 16px; padding: 92px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.45); animation: dpIn .3s ease; }
@keyframes dpIn { from { opacity: 0; transform: scale(.985); } to { opacity: 1; transform: none; } }
.diplo-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; }
.diplo-page .phead .grow { flex: 1; }
.diplo-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.diplo-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.diplo-page .dleft { padding: 10px 0; overflow: auto; }
.diplo-page .dleft .sec { padding: 0 14px; }
.diplo-page .dmid, .diplo-page .dright { min-width: 0; min-height: 0; overflow: auto; display: flex; flex-direction: column; gap: 12px; }
.diplo-page .panel { padding: 12px 16px; }
.diplo-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 4px 0 6px; }
.diplo-page .sec > .ico { color: var(--gold); align-self: center; }
.diplo-page .sec .dots { flex: 1; align-self: center; height: 1px; background-image: linear-gradient(90deg, var(--bone-faint) 50%, transparent 0); background-size: 6px 1px; }
.diplo-page .civ { position: relative; display: grid; grid-template-columns: 40px minmax(0,1fr) auto; gap: 10px; align-items: center; width: 100%; padding: 8px 14px; border: 0; border-top: 1px solid var(--bone-faint); background: transparent; text-align: left; cursor: pointer; color: var(--bone); }
.diplo-page .civ:hover { background: rgba(239,228,204,.06); }
.diplo-page .civ.cur { background: rgba(239,228,204,.12); }
.diplo-page .civ.cur::before { content: ""; position: absolute; left: 0; top: 6px; bottom: 6px; width: 3px; background: var(--crimson); }
.diplo-page .civ .dot { position: absolute; right: 8px; top: 8px; width: 8px; height: 8px; border-radius: 50%; background: var(--crimson); }
.diplo-page .nm b { font-family: var(--f-display); font-size: 16px; display: block; }
.diplo-page .nm small { font-size: 11px; color: var(--bone-dim); }
.diplo-page .dia { width: 30px; height: 30px; margin: 5px; transform: rotate(45deg); border: 1px solid var(--gold); background: #2a1d23; display: flex; align-items: center; justify-content: center; }
.diplo-page .dia b { transform: rotate(-45deg); font-family: var(--f-display); font-weight: 900; font-size: 13px; color: var(--gold); }
.diplo-page .dia.big { width: 48px; height: 48px; margin: 10px; } .diplo-page .dia.big b { font-size: 20px; }
.diplo-page .num { font-family: var(--f-tech); }
.diplo-page .p { color: var(--mint); } .diplo-page .n { color: var(--rose); }
.diplo-page .op { font-size: 16px; }
.diplo-page .who { display: grid; grid-template-columns: auto minmax(0,1fr) auto; gap: 14px; align-items: center; }
.diplo-page .who h2 { margin: 0; font-family: var(--f-display); font-weight: 900; font-size: 26px; letter-spacing: 3px; }
.diplo-page .who small { display: block; font-size: 12px; color: var(--bone-dim); }
.diplo-page .opbig { text-align: right; }
.diplo-page .opbig .num { font-size: 34px; }
.diplo-page .line { margin: 0; font-family: var(--f-display); font-size: 15px; color: #e8dcc2; }
.diplo-page .src > div { display: grid; grid-template-columns: minmax(0,1fr) 180px 46px; gap: 10px; align-items: center; padding: 5px 0; border-top: 1px solid var(--bone-faint); font-size: 13px; }
.diplo-page .src .num { text-align: right; }
.diplo-page .sbar { position: relative; height: 6px; background: rgba(239,228,204,.08); }
.diplo-page .sbar::before { content: ""; position: absolute; left: 50%; top: -3px; bottom: -3px; width: 1px; background: var(--bone-line); }
.diplo-page .sbar i { position: absolute; top: 0; bottom: 0; }
.diplo-page .acts { display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 8px; }
.diplo-page .act { display: flex; align-items: center; gap: 10px; padding: 8px 10px; border: 1px solid var(--bone-faint); background: transparent; cursor: pointer; text-align: left; color: var(--bone); }
.diplo-page .act:hover:not(:disabled) { border-color: var(--gold); }
.diplo-page .act > .ico { font-size: 20px; color: var(--gold); }
.diplo-page .act b { font-family: var(--f-display); font-size: 14px; display: block; }
.diplo-page .act small { font-size: 11px; color: var(--rose); }
.diplo-page .act:disabled { opacity: .55; cursor: not-allowed; }
.diplo-page .act.danger { border-color: rgba(255,138,150,.5); } .diplo-page .act.danger > .ico { color: var(--rose); }
.diplo-page .act.deal { border-color: rgba(233,185,73,.6); }
.diplo-page .ln { margin: 3px 0; font-size: 13px; line-height: 1.5; }
.diplo-page .note, .diplo-page .none { margin: 6px 0 0; font-size: 12px; color: var(--bone-dim); padding: 0 14px; }
.diplo-page .panel .note { padding: 0; }
`;
