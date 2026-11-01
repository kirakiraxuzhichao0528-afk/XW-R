// 集市页（L9c 界面统一更新 U6，用户定 11-01：买卖合成一个「集市」页）：三页签 买 / 卖·寄卖 / 拍卖会。
// 谁来买卖：王、主角、神授的人（顶上挑，action('market.buyer', 句柄)）；用自己的钱，王与城主还能用他管的那座城的库（国库）。
// 买：他够得着的集市（本国、同盟、开放边界）挂着的件（寄卖的写卖方）与奇珍按份。卖·寄卖：身上带的卖给所在的城、寄卖到所在的城（卖出拿九成）、撤回、交拍卖会。
// 拍卖会：名字、离开拍几回合、全部拍品（估价、起拍价、卖方）、出价（0 = 撤回）；开拍那回合弹结果卡（不管页开没开）。
// 数据：本局话题 market（XWWebTopicsMarket.cpp），页开着才列货。指令 MarketBuy / MarketSell / MarketConsign / AuctionSubmit / AuctionBid，Issuer 是挑的买家。
import { t, needText, subscribe, command, action, ico, onOpen, reportRects, ready } from '../xw.mjs';

const TABS = [['buy', 'coins_pile'], ['sell', 'trade'], ['auction', 'gavel']];
const KEYS = ['Web.Memo.Close', ...['Title', 'En', 'Buyer', 'Gold', 'CityPurse', 'UseCity', 'Own', 'Ally', 'Seller', 'MineListed', 'Buy', 'BuyUnit', 'Units', 'NoGoods', 'NoMarket',
  'StrategicUnits', 'Held', 'NoHeld', 'Sell', 'Buyback', 'Consign', 'Withdraw', 'Submit', 'OnAuction', 'Venue', 'NoVenue', 'Left', 'Lots', 'NoLots', 'Value', 'Reserve', 'MyBid', 'Bid', 'Cancel',
  'CannotJoin', 'OwnLot', 'Result', 'ResultLine', 'ResultTop', 'Ok', ...TABS.map(([k]) => 'Tab.' + k)].map(k => 'Web.Market.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const sec = (icon, title, en = '') => `<div class="sec">${icon ? ico(icon) : ''}<b>${esc(title)}</b>${en ? `<span class="en">${en}</span>` : ''}<span class="dots"></span></div>`;

export function mountMarket(root) {
  const page = document.createElement('section');
  page.className = 'market-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.setAttribute('data-blur', '');
  root.appendChild(page);
  const card = document.createElement('section');   // 拍卖会结果卡
  card.className = 'auction-card glass cut-br';
  card.hidden = true;
  card.setAttribute('data-hit', '');
  root.appendChild(card);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);

  let data = { valid: false }, tab = 'buy', useCity = false, result = '', busy = false, unsub = [], seenResult = -1;

  function buyHtml() {
    const ms = data.markets || [];
    if (!ms.length) return `<p class="none">${esc(t('Web.Market.NoMarket'))}</p>`;
    return ms.map(m => `${sec('coins_pile', m.name, m.own ? t('Web.Market.Own') : t('Web.Market.Ally'))}
      ${(m.items || []).length || (m.lux || []).length ? `<div class="rows">${(m.items || []).map(x => `<div class="row"><span class="nm">${esc(x.name)}${x.seller ? `<small>${esc(t(x.mine ? 'Web.Market.MineListed' : 'Web.Market.Seller', { Name: x.seller }))}</small>` : ''}</span>
          <span class="num">${esc(t('Web.Market.Gold', { Gold: x.price }))}</span>${x.mine ? '<span></span>' : `<button class="btn" data-buy="${x.item}">${ico('purse')}${esc(t('Web.Market.Buy'))}</button>`}</div>`).join('')}
        ${(m.lux || []).map(x => `<div class="row"><span class="nm">${esc(x.name)}<small>${esc(t(x.strategic ? 'Web.Market.StrategicUnits' : 'Web.Market.Units', { Units: x.units }))}</small></span>
          <span class="num">${esc(t('Web.Market.BuyUnit', { Gold: x.price }))}</span><button class="btn" data-lux="${esc(x.id)}" data-city="${m.h}">${ico('purse')}${esc(t('Web.Market.Buy'))}</button></div>`).join('')}</div>`
        : `<p class="none">${esc(t('Web.Market.NoGoods'))}</p>`}`).join('');
  }

  function sellHtml() {
    const held = data.held || [];
    if (!held.length) return `<p class="none">${esc(t('Web.Market.NoHeld'))}</p>`;
    const b = (ok, why, attr, label, icon) => `<button class="btn ${ok ? '' : 'off'}" ${attr} title="${esc(why)}">${ico(icon)}${esc(label)}</button>`;
    return sec('trade', t('Web.Market.Held'), 'CARRIED') + `<div class="rows">${held.map((x, i) => `<div class="row"><span class="nm">${esc(x.name)}${x.consigned ? `<small>${esc(t('Web.Market.Consign'))}</small>` : ''}${x.auction ? `<small>${esc(t('Web.Market.OnAuction'))}</small>` : ''}</span>
      <span class="num">${x.buyback ? esc(t('Web.Market.Buyback', { Gold: x.buyback })) : ''}</span>
      <span class="acts">${b(x.okSell, x.whySell, `data-sell="${i}"`, t('Web.Market.Sell'), 'gold')}${b(x.okConsign, x.whyConsign, `data-consign="${i}"`, t(x.consigned ? 'Web.Market.Withdraw' : 'Web.Market.Consign'), 'scroll')}${b(x.okSubmit, x.whySubmit, `data-submit="${i}"`, t('Web.Market.Submit'), 'gavel')}</span></div>`).join('')}</div>`;
  }

  function auctionHtml() {
    const a = data.auction || {};
    const head = `<div class="ahead"><b>${esc(a.venue || t('Web.Market.NoVenue'))}</b><span>${esc(t('Web.Market.Left', { Left: a.left ?? 0, Turn: a.turn ?? 0 }))}</span></div>`;
    const lots = a.lots || [];
    const canBid = a.canOwn || a.canCity;
    const rows = lots.length ? `<div class="rows">${lots.map(l => `<div class="row lot"><span class="nm">${esc(l.desc)}<small>${esc(t('Web.Market.Seller', { Name: l.seller }))}</small></span>
        <span class="num">${esc(t('Web.Market.Value', { Gold: l.value }))}<small>${esc(t('Web.Market.Reserve', { Gold: l.reserve }))}</small>${l.myBid ? `<small class="gold">${esc(t('Web.Market.MyBid', { Gold: l.myBid }))}</small>` : ''}</span>
        ${l.ownCiv ? `<small class="dim">${esc(t('Web.Market.OwnLot'))}</small>` : canBid ? `<span class="acts"><input type="number" min="0" step="1" value="${l.myBid || l.reserve}" data-amt="${l.id}"><button class="btn" data-bid="${l.id}">${ico('gavel')}${esc(t('Web.Market.Bid'))}</button>${l.myBid ? `<button class="btn" data-unbid="${l.id}">${esc(t('Web.Market.Cancel'))}</button>` : ''}</span>` : ''}</div>`).join('')}</div>`
      : `<p class="none">${esc(t('Web.Market.NoLots'))}</p>`;
    return head + (canBid ? '' : `<p class="note">${esc(t('Web.Market.CannotJoin'))}</p>`) + sec('gavel', t('Web.Market.Lots'), 'LOTS') + rows;
  }

  function render() {
    if (page.hidden) return;
    const buyers = data.buyers || [];
    page.innerHTML = `
      <header class="phead glass"><button class="back" aria-label="${esc(t('Web.Memo.Close'))}">${ico('hand')}</button>
        <span class="hico">${ico('coins_pile')}</span><span><h1>${esc(t('Web.Market.Title'))}</h1><span class="en">${esc(t('Web.Market.En'))}</span></span><span class="ghost">MARKET</span><span class="grow"></span>
        <span class="who"><small>${esc(t('Web.Market.Buyer'))}</small>${buyers.map(b => `<button class="chip ${b.cur ? 'cur' : ''}" data-buyer="${b.h}">${esc(b.name)} · ${esc(t('Web.Market.Gold', { Gold: b.gold }))}</button>`).join('')}
        ${data.governs ? `<label class="chip"><input type="checkbox" data-usecity ${useCity ? 'checked' : ''}>${esc(t('Web.Market.UseCity', { City: data.governs, Gold: data.cityGold }))}</label>` : ''}</span></header>
      <nav class="mtabs glass cut-br">${TABS.map(([k, icon]) => `<button class="${k === tab ? 'cur' : ''}" data-tab="${k}">${ico(icon)}<b>${esc(t('Web.Market.Tab.' + k))}</b></button>`).join('')}</nav>
      <div class="mbody glass cut-br">${!data.valid ? '' : tab === 'buy' ? buyHtml() : tab === 'sell' ? sellHtml() : auctionHtml()}${result ? `<p class="res">${esc(result)}</p>` : ''}</div>`;
    wire();
    reportRects();
  }

  async function run(c) {
    if (busy) return;
    busy = true;
    const r = await command({ Issuer: data.buyer, ...c });
    busy = false;
    result = r.ok ? t('Web.Market.Ok') : (r.text || r.code || '');
    render();
  }

  function wire() {
    page.querySelector('.back').onclick = () => show(false);
    page.querySelectorAll('[data-tab]').forEach(b => b.onclick = () => { tab = b.dataset.tab; result = ''; render(); });
    page.querySelectorAll('[data-buyer]').forEach(b => b.onclick = () => { result = ''; action('market.buyer', b.dataset.buyer); });
    const uc = page.querySelector('[data-usecity]'); if (uc) uc.onchange = () => { useCity = uc.checked; };
    const purse = () => (useCity && data.governs ? 1 : 0);
    page.querySelectorAll('[data-buy]').forEach(b => b.onclick = () => run({ Verb: 'MarketBuy', Item: b.dataset.buy, Slot: purse() }));
    page.querySelectorAll('[data-lux]').forEach(b => b.onclick = () => run({ Verb: 'MarketBuy', Id: b.dataset.lux, City: b.dataset.city, Amount: 1, Slot: purse() }));
    const held = i => (data.held || [])[+i];
    const guard = (x, ok, why, c) => { if (!x) return; if (!ok) { result = why; render(); return; } run(c); };
    page.querySelectorAll('[data-sell]').forEach(b => b.onclick = () => { const x = held(b.dataset.sell); guard(x, x?.okSell, x?.whySell, { Verb: 'MarketSell', Item: x?.item }); });
    page.querySelectorAll('[data-consign]').forEach(b => b.onclick = () => { const x = held(b.dataset.consign); guard(x, x?.okConsign, x?.whyConsign, { Verb: 'MarketConsign', Item: x?.item, City: x?.city, Flag: !!x?.consigned }); });
    page.querySelectorAll('[data-submit]').forEach(b => b.onclick = () => { const x = held(b.dataset.submit); guard(x, x?.okSubmit, x?.whySubmit, { Verb: 'AuctionSubmit', Item: x?.item, Slot: 0 }); });
    page.querySelectorAll('[data-bid]').forEach(b => b.onclick = () => {
      const amt = +(page.querySelector(`[data-amt="${b.dataset.bid}"]`)?.value || 0);
      run({ Verb: 'AuctionBid', Slot: +b.dataset.bid, Amount: amt, Tile: purse() });   // Tile：拿什么付（0 自己的钱 · 1 他管的城库）
    });
    page.querySelectorAll('[data-unbid]').forEach(b => b.onclick = () => run({ Verb: 'AuctionBid', Slot: +b.dataset.unbid, Amount: 0, Tile: purse() }));
  }

  // 拍卖会结果卡：开拍那回合与下一回合话题里有 result，同一场只弹一次
  function drawCard(r) {
    if (!r || r.turn === seenResult) { if (!r) card.hidden = true; return; }
    card.innerHTML = `${sec('gavel', t('Web.Market.Result', { Venue: r.venue }), 'AUCTION')}<p>${esc(t('Web.Market.ResultLine', { Sold: r.sold, Total: Math.round(r.total) }))}</p>
      ${r.top ? `<p class="dim">${esc(t('Web.Market.ResultTop', { Top: r.top }))}</p>` : ''}<button class="btn" data-ok>${esc(t('Web.Market.Ok'))}</button>`;
    card.hidden = false;
    card.querySelector('[data-ok]').onclick = () => { seenResult = r.turn; card.hidden = true; reportRects(); };
    reportRects();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); show(false); }
  }

  async function show(on, arg) {
    if (on && typeof arg === 'string' && TABS.some(([k]) => k === arg)) tab = arg;   // 从别的页进来指定页签（人物页「寄卖」、城市页「集市」）
    if (on === !page.hidden) { render(); return; }
    if (on) addEventListener('keydown', onKey, true); else removeEventListener('keydown', onKey, true);
    page.hidden = !on;
    if (on) document.body.dataset.page = 'market'; else if (document.body.dataset.page === 'market') delete document.body.dataset.page;
    action('page', on ? 'market' : '');
    result = '';
    if (on) render(); else reportRects();
  }

  ready.then(async () => {
    await needText(KEYS);
    unsub.push(subscribe('market', d => { data = d || { valid: false }; drawCard(data.result); render(); }));
  });
  onOpen('market', show);
  return { show };
}

const CSS = `
.market-page { position: absolute; inset: 0; display: grid; grid-template-columns: 220px minmax(0,1fr); gap: 16px; padding: 92px 24px 20px; box-sizing: border-box; background: rgba(11,7,9,.45); }
.market-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 72px; padding: 0 28px; display: flex; align-items: center; gap: 12px; }
.market-page .phead .grow { flex: 1; }
.market-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.market-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.market-page .who { display: flex; align-items: center; gap: 6px; flex-wrap: wrap; }
.market-page .who small { color: var(--bone-dim); }
.market-page .chip { height: 28px; padding: 0 10px; display: inline-flex; align-items: center; gap: 6px; background: transparent; border: 1px solid rgba(239,228,204,.3); color: var(--bone); font-size: 12px; cursor: pointer; }
.market-page .chip.cur { border-color: var(--gold); color: var(--gold); }
.market-page .mtabs { display: flex; flex-direction: column; gap: 4px; padding: 10px; align-self: start; }
.market-page .mtabs button { display: flex; align-items: center; gap: 10px; height: 44px; padding: 0 12px; background: transparent; border: 1px solid transparent; color: var(--bone); cursor: pointer; font-family: var(--f-display); font-size: 15px; text-align: left; }
.market-page .mtabs button.cur { border-color: var(--gold); color: var(--gold); }
.market-page .mbody { min-width: 0; min-height: 0; overflow: auto; padding: 12px 16px; }
.market-page .sec { display: flex; align-items: baseline; gap: 10px; font-family: var(--f-display); font-size: 15px; margin: 10px 0 6px; }
.market-page .sec > .ico { color: var(--gold); align-self: center; }
.market-page .sec .en { font-size: 11px; color: var(--bone-dim); letter-spacing: 2px; }
.market-page .sec .dots { flex: 1; border-bottom: 1px dotted rgba(239,228,204,.2); }
.market-page .rows { display: flex; flex-direction: column; }
.market-page .row { display: grid; grid-template-columns: minmax(0,1fr) 150px auto; gap: 10px; align-items: center; padding: 6px 4px; border-bottom: 1px solid rgba(239,228,204,.06); font-size: 13px; }
.market-page .row .nm small, .market-page .row .num small { display: block; font-size: 11px; color: var(--bone-dim); }
.market-page .row .num { text-align: right; }
.market-page .row .gold { color: var(--gold); }
.market-page .acts { display: flex; gap: 4px; align-items: center; justify-content: flex-end; }
.market-page .acts input { width: 70px; height: 26px; background: rgba(11,7,9,.6); border: 1px solid var(--bone-faint); color: var(--bone); font: inherit; padding: 0 6px; }
.market-page .btn { height: 28px; padding: 0 10px; display: inline-flex; align-items: center; gap: 6px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); font-size: 12px; cursor: pointer; }
.market-page .btn:hover { border-color: var(--gold); color: var(--gold); }
.market-page .btn.off { opacity: .5; }
.market-page .ahead { display: flex; justify-content: space-between; align-items: baseline; font-size: 14px; margin: 4px 0; }
.market-page .ahead b { font-family: var(--f-display); font-size: 18px; color: var(--gold); }
.market-page .none, .market-page .note { color: var(--bone-dim); font-size: 13px; }
.market-page .res { margin-top: 10px; color: var(--gold); font-size: 13px; }
.auction-card { position: absolute; right: 24px; top: 160px; width: 340px; padding: 12px 16px; z-index: 30; font-size: 13px; }
.auction-card .sec { display: flex; align-items: baseline; gap: 8px; font-family: var(--f-display); font-size: 15px; }
.auction-card .sec .en { font-size: 11px; color: var(--bone-dim); } .auction-card .sec .dots { flex: 1; }
.auction-card .dim { color: var(--bone-dim); }
.auction-card .btn { height: 28px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); cursor: pointer; }
`;
