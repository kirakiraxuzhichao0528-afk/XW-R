// Copyright Epic Games, Inc. All Rights Reserved.

// 三级交易的城与人两级：集市与私下买卖（第一版落地 L8c6b；规则见 Market.h）

#include "World/Market.h"
#include "World/Modifiers.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Core/XWDiag.h"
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
#include "World/AppeasementTypes.h"
#include "World/Network.h"
#include "World/Pacts.h"
#include "World/ResourceTypes.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FMarketParams& MarketP() { return XWParams::Get<FMarketParams>(); }   // 不叫 MP：同一个合并编译单元里有民心的 MP（2026-11-01 加文件后撞名）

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

const FMarketParams& GetParams() { return MarketP(); }

void SetHoldBack(FHoldBack Fn) { HoldBack() = Fn; }

namespace
{
	/** 挂单缓存：只在 FListedCacheScope 开着时有；记着是哪个世界、哪一回合填的，换了就作废 */
	struct FListedCacheState
	{
		TMap<FCityHandle, TArray<FItemHandle>>* Cache = nullptr;
		const FXWWorld* World = nullptr;
		int32 Turn = INDEX_NONE;
		// 版本号全局单调递增、只给别处比相等、不进结果（跨世界留着无妨，CS-11 例外）
		int32 Stamp = 0;
	};
	FListedCacheState& Listed() { static FListedCacheState State; return State; }

	/** 缓存认这个世界、这一回合：头一次用就记下；换了世界或回合就清空、换版本 */
	void BindListedCache(const FXWWorld& World)
	{
		FListedCacheState& S = Listed();
		const int32 Turn = World.GetCurrentTurn();
		if (S.World == &World && S.Turn == Turn) { return; }
		if (S.World) { S.Cache->Reset(); ++S.Stamp; }
		S.World = &World;
		S.Turn = Turn;
	}
}

FListedCacheScope::FListedCacheScope()
{
	FListedCacheState& S = Listed();
	if (!S.Cache) { S.Cache = &Cache; S.World = nullptr; S.Turn = INDEX_NONE; bOwner = true; ++S.Stamp; }   // 套着开只认最外层；新开一层换版本
}

FListedCacheScope::~FListedCacheScope()
{
	if (bOwner) { Listed().Cache = nullptr; Listed().World = nullptr; }
}

void InvalidateListedCache()
{
	FListedCacheState& S = Listed();
	if (S.Cache) { S.Cache->Reset(); ++S.Stamp; }
}

void InvalidateListedCacheOf(FCityHandle City)
{
	FListedCacheState& S = Listed();
	if (S.Cache) { S.Cache->Remove(City); ++S.Stamp; }
}

int32 GetListedCacheStamp()
{
	return Listed().Cache ? Listed().Stamp : INDEX_NONE;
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

namespace
{
	/** 一座城集市上挂着的：城库里的（不在拍卖会上；bHoldBack 时去掉给晋升留的安抚物）+ 寄卖的（挂的先后） */
	void BuildListed(const FXWWorld& World, FCityHandle City, bool bHoldBack, TArray<FItemHandle>& Out)
	{
		Out.Reset();
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, City, Stock);
		Stock.Sort();
		Stock.RemoveAll([&World](FItemHandle H) { return XWCommerce::IsOnAuction(World, H); });   // 挂在拍卖会上的不上集市（L9c T5）
		if (bHoldBack && HoldBack()) { HoldBack()(World, City, Stock); }
		Out = MoveTemp(Stock);
		for (const FConsignment& C : World.Commerce.Consignments)   // 寄卖的（挂的先后，L9c 交易第二轮）
		{
			if (C.City == City && IsConsigned(World, C.Item)) { Out.Add(C.Item); }
		}
	}
}

void GetListed(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out)
{
	FListedCacheState& S = Listed();
	if (S.Cache)
	{
		BindListedCache(World);
		if (const TArray<FItemHandle>* Hit = S.Cache->Find(City)) { Out = *Hit; return; }
	}
	BuildListed(World, City, true, Out);
	if (S.Cache) { S.Cache->Add(City, Out); }
}

void GetListedIgnoringHoldBack(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out)
{
	BuildListed(World, City, false, Out);
}

bool IsOpenGoods(const FXWWorld& World, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
	return Def && Def->Category == XWItems::GetAppeasementCategory() && (It->Tier == (uint8)EAppeasementTier::Perfect || It->Tier == (uint8)EAppeasementTier::Mythic);
}

bool CanReach(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City)
{
	const FPerson* B = World.GetEntities().FindPerson(Buyer);
	const FCity* C = World.GetCities().Find(City);
	if (!B || !C) { return false; }
	if (B->Civilization.IsSet() && C->Civilization.IsSet())
	{
		if (B->Civilization == C->Civilization) { return true; }   // 全国集市
		return XWPacts::AreAllies(World, B->Civilization, C->Civilization)
			|| XWDiplomacy::HasAgreement(World, C->Civilization, B->Civilization, EDealItemKind::OpenBorders);   // 同盟、对方给我们开放了边界；别的外国人买不了（L9c 货物流通收拢 G3）
	}
	return GetMarketOf(World, Buyer) == City;   // 没有国籍的人站过去才能买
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
	if (!Civ || !Res || (Res->Class != EResourceClass::Luxury && Res->Class != EResourceClass::Strategic)) { return 0; }   // 战略资源也上（L9c 货物流通收拢 G3）
	int32 OnAuction = 0;
	for (const FAuctionLot& L : World.Commerce.Lots) { if (L.Kind == EAuctionLotKind::Luxury && L.Civ == C->Civilization && L.Thing == Resource) { OnAuction += L.Units; } }
	const int32 Keep = Res->Class == EResourceClass::Strategic ? MarketP().StrategicKeep : MarketP().LuxuryKeep;
	return FMath::Max(0, FMath::FloorToInt(Civ->GetStockpile(Resource)) - Keep - OnAuction);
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
		float Markup = MarketP().Markup;
		if (B->Civilization != C->Civilization)
		{
			const float Opinion = B->Civilization.IsSet() ? XWDiplomacy::GetOpinion(World, C->Civilization, B->Civilization) : 0.0f;
			Markup += FMath::Max(MarketP().ForeignMarkup, MarketP().ForeignMarkup + MarketP().ForeignMarkupPer50 * (-Opinion / 50.0f));
		}
		return FMath::CeilToFloat(Value * XWCommerce::GetFactor(World, City, XWCommerce::GetLuxuryKey(Resource)) * (1.0f + Markup));
	}
}

float GetLuxuryPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer) { return ResourcePrice(World, City, Resource, Buyer); }
float GetStrategicPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer) { return ResourcePrice(World, City, Resource, Buyer); }

namespace
{
	/** 这一笔拿谁的钱：自己的，或（bCityFunds）他管的那座城的库——王是首都（国库）；不是王也不是城主的返回 false */
	bool PayerOf(const FXWWorld& World, FPersonHandle Buyer, bool bCityFunds, FHolder& Out)
	{
		if (!bCityFunds) { Out = FHolder::OfPerson(Buyer); return true; }
		const FCityHandle Home = XWCommerce::GetGovernedCity(World, Buyer);
		if (!Home.IsSet()) { return false; }
		Out = FHolder::OfCity(Home);
		return true;
	}

	/** 买到的东西放哪：自己的钱买的到他身上；城库的钱买的进首都的库（国库，全国打造从这里挑料） */
	FItemLocation BoughtInto(const FXWWorld& World, FPersonHandle Buyer, bool bCityFunds)
	{
		const FPerson* P = World.GetEntities().FindPerson(Buyer);
		if (!bCityFunds || !P) { return FItemLocation::HeldBy(Buyer); }
		return FItemLocation::InCity(World.GetCities().GetCapitalOf(P->Civilization));
	}
}

FCommandResult CheckBuyLuxury(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units, bool bCityFunds)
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
	const FResourceDefinition* Res = XWResources::Find(Resource);
	if (Res && Res->Class == EResourceClass::Strategic && !B->Civilization.IsSet()) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }   // 战略资源进本国库存，没国的人不能买
	const float Price = GetLuxuryPrice(World, City, Resource, Buyer);
	if (Price < 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	FHolder Payer;
	if (!PayerOf(World, Buyer, bCityFunds, Payer)) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (XWHoldings::Get(World, Payer, EYieldType::Gold) < Price * Units) { return Result(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	return Ok();
}

FCommandResult BuyLuxury(FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units, bool bCityFunds)
{
	FCommandResult R = CheckBuyLuxury(World, Buyer, City, Resource, Units, bCityFunds);
	if (!R.bOk) { return R; }
	const FCity* C = World.GetCities().Find(City);
	FCivilization* Civ = World.GetEntities().FindCivilization(C->Civilization);
	float Total = 0.0f;
	for (int32 I = 0; I < Units; ++I)   // 一份一份买，每份之后系数 × 1.1
	{
		const float Price = GetLuxuryPrice(World, City, Resource, Buyer);
		Total += Price;
		FHolder Payer;
		PayerOf(World, Buyer, bCityFunds, Payer);
		if (Price > 0.0f) { XWHoldings::Transfer(World, Payer, FHolder::OfCity(City), EYieldType::Gold, Price, TEXT("MarketBuyLuxury"), Buyer); }
		XWCommerce::NoteBought(World, City, XWCommerce::GetLuxuryKey(Resource));
	}
	Civ->ResourceStockpile.FindOrAdd(Resource) -= Units;
	const FResourceDefinition* Res = XWResources::Find(Resource);
	const FPerson* BP = World.GetEntities().FindPerson(Buyer);
	FCivilization* Home = Res && Res->Class == EResourceClass::Strategic && BP ? World.GetEntities().FindCivilization(BP->Civilization) : nullptr;
	if (!Home && bCityFunds && BP) { Home = World.GetEntities().FindCivilization(BP->Civilization); }   // 拿城库的钱买的奇珍也进国库
	if (Home) { Home->ResourceStockpile.FindOrAdd(Resource) += Units; }   // 战略资源进买家本国的库存（L9c 货物流通收拢 G3）
	else { XWHoldings::AddOwnLuxury(World, Buyer, Resource, Units); }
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
	float Markup = MarketP().Markup;
	if (const FItemInstance* It = World.Items.Find(Item); It && Buyer != World.GetRulerOf(C->Civilization))   // 圣座专卖令：个人买装备更贵（王用国库买不算；内容审核第 5 批）
	{
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		if (Def && Def->Category == XWItems::GetEquipmentCategory()) { Markup += XWModifiers::Get(World, FModifierTarget::OfCity(City), TEXT("GearPricePct")).Percent / 100.0f; }
	}
	if (B->Civilization != C->Civilization)   // 外国人：关系值越低越贵
	{
		const float Opinion = B->Civilization.IsSet() ? XWDiplomacy::GetOpinion(World, C->Civilization, B->Civilization) : 0.0f;
		Markup += FMath::Max(MarketP().ForeignMarkup, MarketP().ForeignMarkup + MarketP().ForeignMarkupPer50 * (-Opinion / 50.0f));
	}
	return FMath::CeilToFloat(Value * XWCommerce::GetFactor(World, City, XWCommerce::GetGoodsKey(World, Item)) * (1.0f + Markup));   // 供需涨落（L9c T2）
}

float GetValue(const FXWWorld& World, FCityHandle City, FItemHandle Item)
{
	const FCity* C = World.GetCities().Find(City);
	return C ? ValueOf(World, C->Civilization, C->Civilization, Item) : 0.0f;
}

float GetBuyback(const FXWWorld& World, FCityHandle City, FItemHandle Item)
{
	const FCity* C = World.GetCities().Find(City);
	if (!C) { return 0.0f; }
	return FMath::FloorToFloat(ValueOf(World, C->Civilization, C->Civilization, Item) * XWCommerce::GetFactor(World, City, XWCommerce::GetGoodsKey(World, Item)) * MarketP().Buyback);
}

FCommandResult CheckBuy(const FXWWorld& World, FPersonHandle Buyer, FItemHandle Item, bool bCityFunds)
{
	const FPerson* B = Trader(World, Buyer);
	if (!B) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	const FCityHandle City = GetListingCity(World, Item);   // 全国集市（L9c 交易第二轮）：东西挂在哪就是哪座城的集市
	const FCity* C = World.GetCities().Find(City);
	const bool bOpen = C && B->Civilization.IsSet() && C->Civilization.IsSet() && IsOpenGoods(World, Item);   // 完美、神话叶子任何一国都能买（用户 11-15 第 58 问乙）；交战、禁运下面照旧挡
	if (!C || !(bOpen || CanReach(World, Buyer, City))) { return Result(false, TEXT("NoMarket"), TEXT("Command.MarketNoMarket")); }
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
	const float Price = GetPrice(World, City, Item, Buyer);
	if (Price < 0.0f) { return Result(false, TEXT("NoValue"), TEXT("Command.MarketNoValue")); }
	FHolder Payer;
	if (!PayerOf(World, Buyer, bCityFunds, Payer)) { return Result(false, TEXT("BadPerson"), TEXT("Command.MarketBadPerson")); }
	if (XWHoldings::Get(World, Payer, EYieldType::Gold) < Price) { return Result(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	if (!XWItems::CanMoveTo(World, Item, BoughtInto(World, Buyer, bCityFunds))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	return Ok();
}

FCommandResult Buy(FXWWorld& World, FPersonHandle Buyer, FItemHandle Item, bool bCityFunds)
{
	FCommandResult R = CheckBuy(World, Buyer, Item, bCityFunds);
	if (!R.bOk) { return R; }
	const FCityHandle City = GetListingCity(World, Item);
	const float Price = GetPrice(World, City, Item, Buyer);
	if (const FItemInstance* It = World.Items.Find(Item); It && XWDiag::IsOn())   // 条件链通查：叶子买到多少（品级、本国 / 外国、国库 / 个人）
	{
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		const FPerson* B = World.GetEntities().FindPerson(Buyer);
		const FCity* C = World.GetCities().Find(City);
		if (Def && Def->Category == XWItems::GetAppeasementCategory() && B && C)
		{
			XWDiag::Count(TEXT("Leaf"), FName(*FString::Printf(TEXT("Bought.T%d.%s.%s"), (int32)It->Tier, B->Civilization == C->Civilization ? TEXT("own") : TEXT("foreign"), bCityFunds ? TEXT("treasury") : TEXT("person"))), B->Civilization.Index);
		}
	}
	const FConsignment* Cons = World.Commerce.Consignments.FindByPredicate([Item](const FConsignment& X) { return X.Item == Item; });
	const FPersonHandle Seller = Cons && IsConsigned(World, Item) ? Cons->Seller : FPersonHandle();
	World.Commerce.Consignments.RemoveAll([Item](const FConsignment& X) { return X.Item == Item; });
	if (!XWItems::MoveTo(World, Item, BoughtInto(World, Buyer, bCityFunds))) { return Result(false, TEXT("CannotCarry"), TEXT("Command.MarketCannotCarry")); }
	FHolder Payer;
	PayerOf(World, Buyer, bCityFunds, Payer);
	if (Seller.IsSet())   // 寄卖：卖方拿九成，其余进城库（L9c 交易第二轮）
	{
		const float ToSeller = FMath::FloorToFloat(Price * MarketP().ConsignSellerShare);
		XWHoldings::Transfer(World, Payer, FHolder::OfPerson(Seller), EYieldType::Gold, ToSeller, TEXT("Consign"), Buyer);
		XWHoldings::Transfer(World, Payer, FHolder::OfCity(City), EYieldType::Gold, Price - ToSeller, TEXT("ConsignFee"), Buyer);
	}
	else { XWHoldings::Transfer(World, Payer, FHolder::OfCity(City), EYieldType::Gold, Price, TEXT("MarketBuy"), Buyer); }
	XWCommerce::NoteBought(World, City, XWCommerce::GetGoodsKey(World, Item));   // 买走 × 1.1（L9c T2）
	NoteTrade(World, EWorldEventKind::ItemBought, Buyer, Seller, City, Item, Price);
	return R;
}

int32 BuyFor(FXWWorld& World, FPersonHandle King, FCityHandle City, FName Goods, float Budget)
{
	if (Budget <= 0.0f || !World.GetCities().Find(City) || Goods.IsNone()) { return 0; }
	int32 Count = 0;
	const FResourceDefinition* Res = XWResources::Find(Goods);
	if (Res && (Res->Class == EResourceClass::Luxury || Res->Class == EResourceClass::Strategic))   // 奇珍、战略资源：一份一份买
	{
		while (Budget > 0.0f)
		{
			const float Price = Res->Class == EResourceClass::Luxury ? GetLuxuryPrice(World, City, Goods, King) : GetStrategicPrice(World, City, Goods, King);
			if (Price <= 0.0f || Price > Budget || !CheckBuyLuxury(World, King, City, Goods, 1, true).bOk) { break; }
			if (!BuyLuxury(World, King, City, Goods, 1, true).bOk) { break; }
			Budget -= Price;
			++Count;
		}
	}
	else   // 道具：这座城集市上挂着的这一种，从便宜的买起
	{
		struct FOffer { FItemHandle Item; float Price; };
		TArray<FItemHandle> Listed;
		GetListed(World, City, Listed);
		TArray<FOffer> Offers;
		for (FItemHandle H : Listed)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!D || D->Category != Goods) { continue; }
			const float Price = GetPrice(World, City, H, King);
			if (Price >= 0.0f) { Offers.Add({ H, Price }); }
		}
		Offers.StableSort([](const FOffer& A, const FOffer& B) { return A.Price < B.Price || (A.Price == B.Price && A.Item < B.Item); });
		for (const FOffer& O : Offers)
		{
			if (O.Price > Budget || !CheckBuy(World, King, O.Item, true).bOk) { continue; }
			if (Buy(World, King, O.Item, true).bOk) { Budget -= O.Price; ++Count; }
		}
	}
	const TArray<FAuctionLot> Lots = World.Commerce.Lots;   // 拍卖会：这座城的拍品照预算代出价（先拷一份，出价会动拍卖会）
	for (const FAuctionLot& Lot : Lots)
	{
		if (Lot.City != City || Budget <= 0.0f) { continue; }
		bool bMatch = false;
		if (Lot.Kind == EAuctionLotKind::Item)
		{
			const FItemInstance* It = World.Items.Find(Lot.Item);
			const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
			bMatch = D && D->Category == Goods;
		}
		else if (Lot.Kind == EAuctionLotKind::Luxury) { bMatch = Lot.Thing == Goods; }
		if (!bMatch) { continue; }
		const float Offer = FMath::Min(Budget, XWCommerce::GetLotValue(World, Lot));
		if (Offer < XWCommerce::GetReserve(World, Lot)) { continue; }
		if (XWCommerce::CheckBid(World, King, Lot.Id, EAuctionPurse::City, Offer, FPersonHandle()).bOk && XWCommerce::Bid(World, King, Lot.Id, EAuctionPurse::City, Offer, FPersonHandle()).bOk)
		{
			Budget -= Offer;
			++Count;
		}
	}
	return Count;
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
