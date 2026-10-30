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
#include "World/Crafting.h"
#include "World/Diplomacy.h"
#include "World/Disasters.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Pacts.h"
#include "World/ResourceTypes.h"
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

namespace
{
	TMap<FCityHandle, TArray<FItemHandle>>*& ListedCache() { static TMap<FCityHandle, TArray<FItemHandle>>* Cache = nullptr; return Cache; }
}

FListedCacheScope::FListedCacheScope()
{
	if (!ListedCache()) { ListedCache() = &Cache; bOwner = true; }   // 套着开只认最外层
}

FListedCacheScope::~FListedCacheScope()
{
	if (bOwner) { ListedCache() = nullptr; }
}

void InvalidateListedCache()
{
	if (ListedCache()) { ListedCache()->Reset(); }
}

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
	if (ListedCache())
	{
		if (const TArray<FItemHandle>* Hit = ListedCache()->Find(City)) { Out = *Hit; return; }
	}
	Out.Reset();
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, City, Stock);
	Stock.Sort();
	Stock.RemoveAll([&World](FItemHandle H) { return XWCommerce::IsOnAuction(World, H); });   // 挂在拍卖会上的不上集市（L9c T5）
	if (HoldBack()) { HoldBack()(World, City, Stock); }
	Out = MoveTemp(Stock);
	for (const FConsignment& C : World.Commerce.Consignments)   // 寄卖的（挂的先后，L9c 交易第二轮）
	{
		if (C.City == City && IsConsigned(World, C.Item)) { Out.Add(C.Item); }
	}
	if (ListedCache()) { ListedCache()->Add(City, Out); }
}

bool CanReach(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City)
{
	const FPerson* B = World.GetEntities().FindPerson(Buyer);
	const FCity* C = World.GetCities().Find(City);
	if (!B || !C) { return false; }
	if (B->Civilization.IsSet() && C->Civilization.IsSet())
	{
		if (B->Civilization == C->Civilization) { return true; }   // 全国集市
		if (XWPacts::AreAllies(World, B->Civilization, C->Civilization)
			|| XWDiplomacy::HasAgreement(World, C->Civilization, B->Civilization, EDealItemKind::OpenBorders)) { return true; }   // 同盟、对方给我们开放了边界
	}
	return GetMarketOf(World, Buyer) == City;
}

void GetMarketsFor(const FXWWorld& World, FPersonHandle Buyer, TArray<FCityHandle>& Out)
{
	Out.Reset();
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle City : All) { if (CanReach(World, Buyer, City)) { Out.Add(City); } }
}

FCityHandle GetListingCity(const FXWWorld& World, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	if (!It) { return FCityHandle(); }
	if (It->Where.Place == EItemPlace::City) { return It->Where.City; }
	const FConsignment* C = World.Commerce.Consignments.FindByPredicate([Item](const FConsignment& X) { return X.Item == Item; });
	return C && IsConsigned(World, Item) ? C->City : FCityHandle();
}

bool IsConsigned(const FXWWorld& World, FItemHandle Item)
{
	const FConsignment* C = World.Commerce.Consignments.FindByPredicate([Item](const FConsignment& X) { return X.Item == Item; });
	const FItemInstance* It = C ? World.Items.Find(Item) : nullptr;
	const FCity* City = C ? World.GetCities().Find(C->City) : nullptr;
	const FPerson* S = C ? World.GetEntities().FindPerson(C->Seller) : nullptr;
	return It && City && S && It->Where.Place == EItemPlace::Held && It->Where.Person == C->Seller && S->Civilization == City->Civilization;
}

FCommandResult CheckConsign(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item, FCityHandle City, bool bWithdraw)
{
	const FPerson* S = Trader(World, Seller);
	if (!S) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (bWithdraw)
	{
		const FConsignment* C = World.Commerce.Consignments.FindByPredicate([Item](const FConsignment& X) { return X.Item == Item; });
		return C && C->Seller == Seller ? Ok() : Result(false, TEXT("NotConsigned"), TEXT("Command.MarketNotConsigned"));
	}
	if (!Carries(World, Seller, Item)) { return Result(false, TEXT("NotCarried"), TEXT("Command.MarketNotCarried")); }
	if (IsConsigned(World, Item) || XWCommerce::IsOnAuction(World, Item)) { return Result(false, TEXT("AlreadyListed"), TEXT("Command.AuctionAlreadyListed")); }
	const FCity* C = World.GetCities().Find(City);
	if (!C || C->Civilization != S->Civilization) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }   // 只挂本国的集市
	if (XWCommerce::GetGoodsKey(World, Item).IsNone() || ValueOf(World, C->Civilization, C->Civilization, Item) <= 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	return Ok();
}

FCommandResult Consign(FXWWorld& World, FPersonHandle Seller, FItemHandle Item, FCityHandle City, bool bWithdraw)
{
	FCommandResult R = CheckConsign(World, Seller, Item, City, bWithdraw);
	if (!R.bOk) { return R; }
	World.Commerce.Consignments.RemoveAll([Item](const FConsignment& X) { return X.Item == Item; });
	if (bWithdraw) { return R; }
	FConsignment& C = World.Commerce.Consignments.AddDefaulted_GetRef();
	C.Item = Item;
	C.Seller = Seller;
	C.City = City;
	C.Turn = World.GetCurrentTurn();
	return R;
}

int32 GetLuxuryOnSale(const FXWWorld& World, FCityHandle City, FName Resource)
{
	const FCity* C = World.GetCities().Find(City);
	const FCivilization* Civ = C && C->bIsCapital ? World.GetEntities().FindCivilization(C->Civilization) : nullptr;
	const FResourceDefinition* Res = XWResources::Find(Resource);
	if (!Civ || !Res || Res->Class != EResourceClass::Luxury) { return 0; }
	int32 OnAuction = 0;
	for (const FAuctionLot& L : World.Commerce.Lots) { if (L.Kind == EAuctionLotKind::Luxury && L.Civ == C->Civilization && L.Thing == Resource) { OnAuction += L.Units; } }
	return FMath::Max(0, FMath::FloorToInt(Civ->GetStockpile(Resource)) - MP().LuxuryKeep - OnAuction);
}

namespace
{
	/** 一份资源（奇珍、战略资源）在这座城的集市卖他多少：估价 × 供需系数 ×（1 + 加价，外国人再加） */
	float ResourcePrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer)
	{
		const FCity* C = World.GetCities().Find(City);
		const FPerson* B = World.GetEntities().FindPerson(Buyer);
		if (!C || !B) { return -1.0f; }
		FDealItem D;
		D.Kind = (uint8)EDealItemKind::Resource;
		D.Id = Resource;
		D.Amount = 1.0f;
		const float Value = XWDiplomacy::ValueDealItem(World, C->Civilization, B->Civilization, D, /*bReceives*/ false);
		if (Value <= 0.0f) { return -1.0f; }
		float Markup = MP().Markup;
		if (B->Civilization != C->Civilization)
		{
			const float Opinion = B->Civilization.IsSet() ? XWDiplomacy::GetOpinion(World, C->Civilization, B->Civilization) : 0.0f;
			Markup += FMath::Max(MP().ForeignMarkup, MP().ForeignMarkup + MP().ForeignMarkupPer50 * (-Opinion / 50.0f));
		}
		return FMath::CeilToFloat(Value * XWCommerce::GetFactor(World, City, XWCommerce::GetLuxuryKey(Resource)) * (1.0f + Markup));
	}
}

float GetLuxuryPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer) { return ResourcePrice(World, City, Resource, Buyer); }
float GetStrategicPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer) { return ResourcePrice(World, City, Resource, Buyer); }

FCommandResult CheckBuyLuxury(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units)
{
	const FPerson* B = Trader(World, Buyer);
	if (!B) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	const FCity* C = World.GetCities().Find(City);
	if (!C || !CanReach(World, Buyer, City)) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }
	if (B->Civilization != C->Civilization && B->Civilization.IsSet()
		&& (XWRelations::IsAtWar(World.GetEntities(), B->Civilization, C->Civilization) || XWPacts::IsEmbargoed(World, B->Civilization, C->Civilization)))
	{
		return Result(false, TEXT("Closed"), TEXT("Command.MarketHostile"));
	}
	if (Units <= 0 || GetLuxuryOnSale(World, City, Resource) < Units) { return Result(false, TEXT("NotListed"), TEXT("Command.MarketNotListed")); }
	const float Price = GetLuxuryPrice(World, City, Resource, Buyer);
	if (Price < 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	if (XWHoldings::Get(World, FHolder::OfPerson(Buyer), EYieldType::Gold) < Price * Units) { return Result(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	return Ok();
}

FCommandResult BuyLuxury(FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units)
{
	FCommandResult R = CheckBuyLuxury(World, Buyer, City, Resource, Units);
	if (!R.bOk) { return R; }
	const FCity* C = World.GetCities().Find(City);
	FCivilization* Civ = World.GetEntities().FindCivilization(C->Civilization);
	float Total = 0.0f;
	for (int32 I = 0; I < Units; ++I)   // 一份一份买，每份之后系数 × 1.1
	{
		const float Price = GetLuxuryPrice(World, City, Resource, Buyer);
		Total += Price;
		PayCity(World, Buyer, City, Price, XWCommerce::GetLuxuryKey(Resource), TEXT("MarketBuyLuxury"));
	}
	Civ->ResourceStockpile.FindOrAdd(Resource) -= Units;
	XWHoldings::AddOwnLuxury(World, Buyer, Resource, Units);
	FWorldEvent E;
	E.Kind = EWorldEventKind::ItemBought;
	E.Person = Buyer;
	E.City = City;
	E.Civ = World.GetEntities().FindPerson(Buyer) ? World.GetEntities().FindPerson(Buyer)->Civilization : FCivilizationHandle();
	E.Id = Resource;
	E.Amount = Total;
	XWEvents::Note(World, MoveTemp(E));
	return R;
}

void PayCity(FXWWorld& World, FPersonHandle Buyer, FCityHandle City, float Gold, FName GoodsKey, FName Reason)
{
	if (Gold > 0.0f) { XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfCity(City), EYieldType::Gold, Gold, Reason, Buyer); }
	XWCommerce::NoteBought(World, City, GoodsKey);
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
	const FCityHandle City = GetListingCity(World, Item);   // 全国集市（L9c 交易第二轮）：东西挂在哪就是哪座城的集市
	const FCity* C = World.GetCities().Find(City);
	if (!C || !CanReach(World, Buyer, City)) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }
	if (Carries(World, Buyer, Item)) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }   // 不买自己寄卖的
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
	const FCityHandle City = GetListingCity(World, Item);
	const float Price = GetPrice(World, City, Item, Buyer);
	const FConsignment* Cons = World.Commerce.Consignments.FindByPredicate([Item](const FConsignment& X) { return X.Item == Item; });
	const FPersonHandle Seller = Cons && IsConsigned(World, Item) ? Cons->Seller : FPersonHandle();
	World.Commerce.Consignments.RemoveAll([Item](const FConsignment& X) { return X.Item == Item; });
	if (!XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Buyer))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	if (Seller.IsSet())   // 寄卖：卖方拿九成，其余进城库（L9c 交易第二轮）
	{
		const float ToSeller = FMath::FloorToFloat(Price * MP().ConsignSellerShare);
		XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfPerson(Seller), EYieldType::Gold, ToSeller, TEXT("Consign"), Buyer);
		XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfCity(City), EYieldType::Gold, Price - ToSeller, TEXT("ConsignFee"), Buyer);
	}
	else { XWHoldings::Transfer(World, FHolder::OfPerson(Buyer), FHolder::OfCity(City), EYieldType::Gold, Price, TEXT("MarketBuy"), Buyer); }
	XWCommerce::NoteBought(World, City, XWCommerce::GetGoodsKey(World, Item));   // 买走 × 1.1（L9c T2）
	NoteTrade(World, EWorldEventKind::ItemBought, Buyer, Seller, City, Item, Price);
	return R;
}

FCommandResult CheckSell(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item)
{
	const FPerson* S = Trader(World, Seller);
	if (!S) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (!Carries(World, Seller, Item)) { return Result(false, TEXT("NotCarried"), TEXT("Command.MarketNotCarried")); }
	if (XWCommerce::IsOnAuction(World, Item) || IsConsigned(World, Item)) { return Result(false, TEXT("OnAuction"), TEXT("Command.AuctionAlreadyListed")); }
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

// 个人出钱打造照集市当场买料（L9c 交易第二轮）：价钱与付钱登记给打造，打造不回头调集市
namespace
{
	float PatronMarketPrice(const FXWWorld& World, FCityHandle Market, FPersonHandle Buyer, FItemHandle Item, FName Resource)
	{
		return Item.IsSet() ? XWMarket::GetPrice(World, Market, Item, Buyer) : XWMarket::GetStrategicPrice(World, Market, Resource, Buyer);
	}

	void PatronMarketPay(FXWWorld& World, FPersonHandle Buyer, FCityHandle Market, float Gold, FItemHandle Item, FName Resource)
	{
		XWMarket::PayCity(World, Buyer, Market, FMath::Max(0.0f, Gold), Item.IsSet() ? XWCommerce::GetGoodsKey(World, Item) : XWCommerce::GetLuxuryKey(Resource), TEXT("CraftBuy"));
	}

	struct FPatronMarketHook { FPatronMarketHook() { XWCrafting::SetPatronMarket(&PatronMarketPrice, &PatronMarketPay); } } GPatronMarketHook;
}
