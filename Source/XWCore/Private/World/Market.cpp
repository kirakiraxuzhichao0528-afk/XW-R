// Copyright Epic Games, Inc. All Rights Reserved.

// 三级交易的城与人两级：集市与私下买卖（第一版落地 L8c6b；规则见 Market.h）

#include "World/Market.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "World/Captives.h"
#include "World/CityDefense.h"
#include "World/Commands.h"
#include "World/Commerce.h"
#include "World/Diplomacy.h"
#include "World/Disasters.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Pacts.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FMarketParams& MP() { return XWParams::Get<FMarketParams>(); }

	XWMarket::FHoldBack& HoldBack() { static XWMarket::FHoldBack Fn = nullptr; return Fn; }

	FCommandResult Result(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}

	FCommandResult Ok() { return Result(true, TEXT("Ok"), TEXT("Command.Ok")); }

	/** 能做买卖的人：活着、站着、不是怪物、不是囚 */
	const FPerson* Trader(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && P->IsStanding() && !XWCaptives::IsCaptive(World, H) ? P : nullptr;
	}

	/** 按卖方那一国估这件道具（外交交易的物价） */
	float ValueOf(const FXWWorld& World, FCivilizationHandle SellerCiv, FCivilizationHandle BuyerCiv, FItemHandle Item)
	{
		FDealItem D;
		D.Kind = (uint8)EDealItemKind::Item;
		D.Item = Item;
		return XWDiplomacy::ValueDealItem(World, SellerCiv, BuyerCiv, D, /*bReceives*/ false);
	}

	void NoteTrade(FXWWorld& World, EWorldEventKind Kind, FPersonHandle Person, FPersonHandle Other, FCityHandle City, FItemHandle Item, float Gold)
	{
		const FItemInstance* It = World.Items.Find(Item);
		const FPerson* P = World.GetEntities().FindPerson(Person);
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = Person;
		E.Other = Other;
		E.City = City;
		E.Civ = P ? P->Civilization : FCivilizationHandle();
		E.Id = It ? It->DefId : NAME_None;
		E.Amount = Gold;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 他身上带着（不是穿着）的这件 */
	bool Carries(const FXWWorld& World, FPersonHandle H, FItemHandle Item)
	{
		const FItemInstance* It = World.Items.Find(Item);
		return It && It->Where.Place == EItemPlace::Held && It->Where.Person == H;
	}
}

namespace XWMarket
{

const FMarketParams& GetParams() { return MP(); }

void SetHoldBack(FHoldBack Fn) { HoldBack() = Fn; }

FCityHandle GetMarketOf(const FXWWorld& World, FPersonHandle Person)
{
	const FCityHandle In = World.GetCities().GetCityOf(Person);
	if (In.IsSet()) { return In; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->IsOnMap()) { return FCityHandle(); }
	if (const FCityHandle Here = XWCityDefense::GetCityAtCenter(World, P->TileIndex); Here.IsSet()) { return Here; }
	TArray<int32> Ring;
	World.GetGrid().GetNeighbors(P->TileIndex, Ring);
	Ring.Sort();
	for (int32 T : Ring) { if (const FCityHandle C = XWCityDefense::GetCityAtCenter(World, T); C.IsSet()) { return C; } }
	return FCityHandle();
}

void GetListed(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out)
{
	Out.Reset();
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, City, Stock);
	Stock.Sort();
	Stock.RemoveAll([&World](FItemHandle H) { return XWCommerce::IsOnAuction(World, H); });   // 挂在拍卖会上的不上集市（L9c T5）
	if (HoldBack()) { HoldBack()(World, City, Stock); }
	Out = MoveTemp(Stock);
}

float GetPrice(const FXWWorld& World, FCityHandle City, FItemHandle Item, FPersonHandle Buyer)
{
	const FCity* C = World.GetCities().Find(City);
	const FPerson* B = World.GetEntities().FindPerson(Buyer);
	if (!C || !B) { return -1.0f; }
	const float Value = ValueOf(World, C->Civilization, B->Civilization, Item);
	if (Value <= 0.0f) { return -1.0f; }
	float Markup = MP().Markup;
	if (B->Civilization != C->Civilization)   // 外国人：关系值越低越贵
	{
		const float Opinion = B->Civilization.IsSet() ? XWDiplomacy::GetOpinion(World, C->Civilization, B->Civilization) : 0.0f;
		Markup += FMath::Max(MP().ForeignMarkup, MP().ForeignMarkup + MP().ForeignMarkupPer50 * (-Opinion / 50.0f));
	}
	return FMath::CeilToFloat(Value * XWCommerce::GetFactor(World, City, XWCommerce::GetGoodsKey(World, Item)) * (1.0f + Markup));   // 供需涨落（L9c T2）
}

float GetBuyback(const FXWWorld& World, FCityHandle City, FItemHandle Item)
{
	const FCity* C = World.GetCities().Find(City);
	if (!C) { return 0.0f; }
	return FMath::FloorToFloat(ValueOf(World, C->Civilization, C->Civilization, Item) * XWCommerce::GetFactor(World, City, XWCommerce::GetGoodsKey(World, Item)) * MP().Buyback);
}

float GetAsk(const FXWWorld& World, FPersonHandle Seller, FPersonHandle Buyer, FItemHandle Item)
{
	const FPerson* S = World.GetEntities().FindPerson(Seller);
	const FPerson* B = World.GetEntities().FindPerson(Buyer);
	if (!S || !B) { return -1.0f; }
	const float Value = ValueOf(World, S->Civilization, B->Civilization, Item);
	if (Value <= 0.0f) { return -1.0f; }
	const float Fond = XWNetwork::Get(World, FNetNode::Of(Seller), TEXT("Affection"), FNetNode::Of(Buyer));
	const float Discount = FMath::Clamp(Fond / FMath::Max(1.0f, MP().PrivateAffectionDivisor), 0.0f, 0.5f);
	return FMath::CeilToFloat(Value * (1.0f - Discount));
}

FCommandResult CheckBuy(const FXWWorld& World, FPersonHandle Buyer, FItemHandle Item)
{
	const FPerson* B = Trader(World, Buyer);
	if (!B) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	const FCityHandle City = GetMarketOf(World, Buyer);
	const FCity* C = World.GetCities().Find(City);
	if (!C) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }
	TArray<FItemHandle> Listed;
	GetListed(World, City, Listed);
	if (!Listed.Contains(Item)) { return Result(false, TEXT("NotListed"), TEXT("Command.MarketNotListed")); }
	if (B->Civilization != C->Civilization)
	{
		if (B->Civilization.IsSet() && (XWRelations::IsAtWar(World.GetEntities(), B->Civilization, C->Civilization) || XWPacts::IsEmbargoed(World, B->Civilization, C->Civilization)))
		{
			return Result(false, TEXT("Closed"), TEXT("Command.MarketHostile"));
		}
	}
	if (XWDisasters::IsQuarantined(World, City) && World.GetCities().GetCityOf(Buyer) != City) { return Result(false, TEXT("Quarantined"), TEXT("Command.MarketQuarantined")); }   // 闭着的城只卖城里的人
	const float Price = GetPrice(World, City, Item, Buyer);
	if (Price < 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	if (XWHoldings::Get(World, FHolder::OfPerson(Buyer), EYieldType::Gold) < Price) { return Result(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	if (!XWItems::CanMoveTo(World, Item, FItemLocation::HeldBy(Buyer))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	return Ok();
}

FCommandResult Buy(FXWWorld& World, FPersonHandle Buyer, FItemHandle Item)
{
	FCommandResult R = CheckBuy(World, Buyer, Item);
	if (!R.bOk) { return R; }
	const FCityHandle City = GetMarketOf(World, Buyer);
	const float Price = GetPrice(World, City, Item, Buyer);
	if (!XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Buyer))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfCity(City), EYieldType::Gold, Price, TEXT("MarketBuy"), Buyer);
	XWCommerce::NoteBought(World, City, XWCommerce::GetGoodsKey(World, Item));   // 买走 × 1.1（L9c T2）
	NoteTrade(World, EWorldEventKind::ItemBought, Buyer, FPersonHandle(), City, Item, Price);
	return R;
}

FCommandResult CheckSell(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item)
{
	const FPerson* S = Trader(World, Seller);
	if (!S) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (!Carries(World, Seller, Item)) { return Result(false, TEXT("NotCarried"), TEXT("Command.MarketNotCarried")); }
	if (XWCommerce::IsOnAuction(World, Item)) { return Result(false, TEXT("OnAuction"), TEXT("Command.AuctionAlreadyListed")); }
	const FCityHandle City = GetMarketOf(World, Seller);
	const FCity* C = World.GetCities().Find(City);
	if (!C || C->Civilization != S->Civilization) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }
	const float Gold = GetBuyback(World, City, Item);
	if (Gold <= 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	if (XWHoldings::Get(World, FHolder::OfCity(City), EYieldType::Gold) < Gold) { return Result(false, TEXT("CityNoGold"), TEXT("Command.MarketCityNoGold")); }
	if (!XWItems::CanMoveTo(World, Item, FItemLocation::InCity(City))) { return Result(false, TEXT("CannotStore"), TEXT("Command.MarketCannotStore")); }
	return Ok();
}

FCommandResult Sell(FXWWorld& World, FPersonHandle Seller, FItemHandle Item)
{
	FCommandResult R = CheckSell(World, Seller, Item);
	if (!R.bOk) { return R; }
	const FCityHandle City = GetMarketOf(World, Seller);
	const float Gold = GetBuyback(World, City, Item);
	if (!XWItems::MoveTo(World, Item, FItemLocation::InCity(City))) { return Result(false, TEXT("CannotStore"), TEXT("Command.MarketCannotStore")); }
	XWHoldings::Transfer(World, FHolder::OfCity(City), FHolder::OfPerson(Seller), EYieldType::Gold, Gold, TEXT("MarketSell"), Seller);
	XWCommerce::NoteSold(World, City, XWCommerce::GetGoodsKey(World, Item));   // 卖进 × 0.9（L9c T2）
	NoteTrade(World, EWorldEventKind::ItemSold, Seller, FPersonHandle(), City, Item, Gold);
	return R;
}

FCommandResult CheckTrade(const FXWWorld& World, FPersonHandle Buyer, FPersonHandle Seller, FItemHandle Item, float Offer)
{
	const FPerson* B = Trader(World, Buyer);
	const FPerson* S = Trader(World, Seller);
	if (!B || !S || Buyer == Seller || S->bProtagonist) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (B->Civilization != S->Civilization && B->Civilization.IsSet() && S->Civilization.IsSet()
		&& World.GetRulerOf(B->Civilization) == Buyer && World.GetRulerOf(S->Civilization) == Seller)
	{
		return Result(false, TEXT("UseDiplomacy"), TEXT("Command.MarketUseDiplomacy"));   // 两国的王之间走外交交易
	}
	const FCityHandle CityB = World.GetCities().GetCityOf(Buyer), CityS = World.GetCities().GetCityOf(Seller);
	const bool bNear = CityB.IsSet() ? CityB == CityS : (B->IsOnMap() && S->IsOnMap() && World.GetGrid().GetDistance(B->TileIndex, S->TileIndex) <= 1);
	if (!bNear) { return Result(false, TEXT("TooFar"), TEXT("Command.MarketTooFar")); }
	if (!Carries(World, Seller, Item)) { return Result(false, TEXT("NotCarried"), TEXT("Command.MarketNotCarried")); }
	if (XWNetwork::Get(World, FNetNode::Of(Seller), TEXT("Hatred"), FNetNode::Of(Buyer)) >= MP().PrivateHateLimit) { return Result(false, TEXT("Refused"), TEXT("Command.MarketRefused")); }
	const float Ask = GetAsk(World, Seller, Buyer, Item);
	if (Ask < 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	const float Pay = Offer > 0.0f ? Offer : Ask;
	if (Pay < Ask) { return Result(false, TEXT("TooLow"), TEXT("Command.MarketTooLow")); }
	if (XWHoldings::Get(World, FHolder::OfPerson(Buyer), EYieldType::Gold) < Pay) { return Result(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	if (!XWItems::CanMoveTo(World, Item, FItemLocation::HeldBy(Buyer))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	return Ok();
}

FCommandResult Trade(FXWWorld& World, FPersonHandle Buyer, FPersonHandle Seller, FItemHandle Item, float Offer)
{
	FCommandResult R = CheckTrade(World, Buyer, Seller, Item, Offer);
	if (!R.bOk) { return R; }
	const float Pay = Offer > 0.0f ? Offer : GetAsk(World, Seller, Buyer, Item);
	if (!XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Buyer))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfPerson(Seller), EYieldType::Gold, Pay, TEXT("PrivateTrade"), Buyer);
	NoteTrade(World, EWorldEventKind::ItemTraded, Buyer, Seller, World.GetCities().GetCityOf(Buyer), Item, Pay);
	return R;
}

} // namespace XWMarket
