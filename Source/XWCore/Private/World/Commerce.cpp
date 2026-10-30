// Copyright Epic Games, Inc. All Rights Reserved.

// 供需涨落与拍卖会（第一版落地 L9c T2、T5；规则见 Commerce.h）

#include "World/Commerce.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "World/AppeasementKinds.h"
#include "World/Aging.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/EquipmentTypes.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/Market.h"
#include "World/Network.h"
#include "Entity/LifeStage.h"
#include "World/Items.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FCommerceParams& CommerceP() { return XWParams::Get<FCommerceParams>(); }

	XWCommerce::FGiftFn& GiftHook() { static XWCommerce::FGiftFn Fn = nullptr; return Fn; }

	FCommandResult CommerceResult(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}

	FCommandResult CommerceOk() { return CommerceResult(true, TEXT("Ok"), TEXT("Command.Ok")); }

	/** 能参加的人：活着、站着、不是怪物 */
	const FPerson* AuctionJoiner(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && P->IsStanding() ? P : nullptr;
	}

	/** 这种钱是谁的持有 */
	FHolder PurseHolder(FPersonHandle Person, EAuctionPurse Purse, FCityHandle City)
	{
		return Purse == EAuctionPurse::Own ? FHolder::OfPerson(Person) : FHolder::OfCity(City);
	}

	FCommerceFactor* FindCommerceFactor(FXWWorld& World, FCityHandle City, FName Key)
	{
		return World.Commerce.Factors.FindByPredicate([City, Key](const FCommerceFactor& F) { return F.City == City && F.Key == Key; });
	}

	void ScaleFactor(FXWWorld& World, FCityHandle City, FName Key, float By)
	{
		if (Key.IsNone() || !City.IsSet()) { return; }
		FCommerceFactor* F = FindCommerceFactor(World, City, Key);
		if (!F)
		{
			F = &World.Commerce.Factors.AddDefaulted_GetRef();
			F->City = City;
			F->Key = Key;
		}
		F->Value = FMath::Clamp(F->Value * By, CommerceP().FactorMin, CommerceP().FactorMax);
	}

	/** 年头：往 1 回落一半；城没了、离 1 不到 0.01 的删掉 */
	void ReturnFactors(FXWWorld& World)
	{
		for (FCommerceFactor& F : World.Commerce.Factors) { F.Value = 1.0f + (F.Value - 1.0f) * (1.0f - CommerceP().YearlyReturn); }
		World.Commerce.Factors.RemoveAll([&World](const FCommerceFactor& F)
		{
			return !World.GetCities().Find(F.City) || FMath::Abs(F.Value - 1.0f) < 0.01f;
		});
	}

	/** 这件拍品此刻还在不在卖方手上（交的时候与开拍时都查） */
	bool LotStillThere(const FXWWorld& World, const FAuctionLot& Lot)
	{
		const FPerson* Seller = AuctionJoiner(World, Lot.Seller);
		if (!Seller || Seller->Civilization != Lot.Civ) { return false; }
		if (Lot.Purse == EAuctionPurse::City && XWCommerce::GetGovernedCity(World, Lot.Seller) != Lot.City) { return false; }   // 不管那座城了
		const FCity* City = World.GetCities().Find(Lot.City);
		if (Lot.Purse == EAuctionPurse::City && (!City || City->Civilization != Lot.Civ)) { return false; }
		switch (Lot.Kind)
		{
		case EAuctionLotKind::Item:
		{
			const FItemInstance* It = World.Items.Find(Lot.Item);
			if (!It) { return false; }
			return Lot.Purse == EAuctionPurse::Own
				? It->Where.Place == EItemPlace::Held && It->Where.Person == Lot.Seller
				: It->Where.Place == EItemPlace::City && It->Where.City == Lot.City;
		}
		case EAuctionLotKind::Luxury:
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(Lot.Civ);
			return Civ && City && City->bIsCapital && Lot.Units > 0 && Civ->GetStockpile(Lot.Thing) >= Lot.Units;
		}
		case EAuctionLotKind::Original:
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(Lot.Civ);
			return Civ && City && City->bIsCapital && XWSkillResearch::IsUniqueGrade(World, Lot.Thing) && XWSkillResearch::HasBlueprint(*Civ, Lot.Thing);
		}
		default:
			return false;
		}
	}

	/** 年头：个人身上的奇珍给他自己的喜悦（用户定 B：不算国里有，给个人额外加）——每种 + HeldLuxuryJoy，喜欢的 + Like、最爱的 + Love，合计最多 Max */
	void HeldLuxuryJoy(FXWWorld& World)
	{
		const FCommerceParams& P = CommerceP();
		FRelationWriteOptions Options;
		Options.Reason = TEXT("HeldLuxury");
		Options.MergeTurns = 1 << 20;
		TMap<FPersonHandle, float> Joy;
		TArray<FPersonHandle> Order;
		for (const FPersonalLuxury& L : XWHoldings::GetAllOwnLuxuries(World))   // 登记序：确定
		{
			if (L.Units <= 0 || !World.GetEntities().FindPerson(L.Person)) { continue; }
			const ETasteTier Tier = XWInterests::GetTasteTier(XWInterests::GetTaste(World, L.Person, XWInterests::Find(L.Resource)));
			float& J = Joy.FindOrAdd(L.Person);
			if (J == 0.0f) { Order.Add(L.Person); }
			J += P.HeldLuxuryJoy + (Tier == ETasteTier::Love ? P.HeldLuxuryJoyLove : Tier == ETasteTier::Like ? P.HeldLuxuryJoyLike : 0.0f);
		}
		for (FPersonHandle H : Order)
		{
			const float J = FMath::Min(Joy.FindRef(H), P.HeldLuxuryJoyMax);
			if (J > 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Joy"), FNetNode::MakeSelf(), J, Options); }
		}
	}

	/** 人死了：身上的奇珍照金币那样继承——配偶一半（向下取整）、其余成年子女轮流分；都没有进他那一国的国库（没国就没了） */
	void OnCommerceDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle, FName)
	{
		TArray<TPair<FName, int32>> Have;
		XWHoldings::GetOwnLuxuries(World, Dead, Have);
		World.Commerce.Consignments.RemoveAll([Dead](const FConsignment& C) { return C.Seller == Dead; });
		if (Have.Num() == 0) { return; }
		const FPerson* D = World.GetEntities().FindPerson(Dead);
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Dead);
		TArray<FPersonHandle> Kids, Heirs;
		XWKin::GetChildren(World, Dead, Kids);
		for (FPersonHandle K : Kids) { const FPerson* P = World.GetEntities().FindPerson(K); if (P && XWLifeStage::IsAdult(*P)) { Heirs.Add(K); } }
		const bool bSpouse = Spouse.IsSet() && World.GetEntities().FindPerson(Spouse);
		for (const TPair<FName, int32>& L : Have)
		{
			int32 Left = L.Value;
			if (bSpouse)
			{
				const int32 Share = Heirs.Num() > 0 ? L.Value / 2 : L.Value;
				XWHoldings::AddOwnLuxury(World, Spouse, L.Key, Share);
				Left -= Share;
			}
			for (int32 I = 0; I < Left && Heirs.Num() > 0; ++I) { XWHoldings::AddOwnLuxury(World, Heirs[I % Heirs.Num()], L.Key, 1); }
			if (Heirs.Num() == 0 && Left > 0 && D && D->Civilization.IsSet())
			{
				if (FCivilization* Civ = World.GetEntities().FindCivilization(D->Civilization)) { Civ->ResourceStockpile.FindOrAdd(L.Key) += Left; }
			}
		}
		for (const TPair<FName, int32>& L : Have) { XWHoldings::AddOwnLuxury(World, Dead, L.Key, -L.Value); }   // 分完了，他身上的清掉
	}

	FXWEventListenerRegistrar GCommerceDeath(nullptr, nullptr, &OnCommerceDeath);

	/** 拍卖会的那座城：商路最多的那座城（作出发地或目的地都算；一样多按城登记序）；没有商路取登记序第一座 */
	FCityHandle PickVenue(const FXWWorld& World)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		FCityHandle Best;
		int32 BestRoutes = -1;
		for (FCityHandle H : Cities)
		{
			int32 Routes = 0;
			for (const FTradeRoute& R : World.TradeRoutes) { if (R.HomeCity == H || R.TargetCity == H) { ++Routes; } }
			if (Routes > BestRoutes) { Best = H; BestRoutes = Routes; }
		}
		return Best;
	}

	/** 拍到的东西交给买方 */
	void DeliverLot(FXWWorld& World, const FAuctionLot& Lot, const FAuctionBid& Bid)
	{
		const FPerson* Buyer = World.GetEntities().FindPerson(Bid.Bidder);
		const FCivilizationHandle BuyerCiv = Buyer ? Buyer->Civilization : FCivilizationHandle();
		switch (Lot.Kind)
		{
		case EAuctionLotKind::Item:
		{
			const FItemLocation To = Bid.Purse == EAuctionPurse::Own ? FItemLocation::HeldBy(Bid.Bidder) : FItemLocation::InCity(Bid.City);
			if (!XWItems::MoveTo(World, Lot.Item, To)) { XWItems::MoveTo(World, Lot.Item, FItemLocation::InCity(World.GetCities().GetCapitalOf(BuyerCiv))); }
			if (Bid.Recipient.IsSet() && Bid.Recipient != Bid.Bidder && Bid.Purse == EAuctionPurse::Own && GiftHook())   // 买来送人：照送礼算（好感、补上需求的感恩；爱好与需求登记的）
			{
				GiftHook()(World, Bid.Bidder, Bid.Recipient, Lot.Item);
			}
			break;
		}
		case EAuctionLotKind::Luxury:
		{
			FCivilization* From = World.GetEntities().FindCivilization(Lot.Civ);
			FCivilization* To = World.GetEntities().FindCivilization(BuyerCiv);
			if (From && To)
			{
				From->ResourceStockpile.FindOrAdd(Lot.Thing) -= Lot.Units;
				To->ResourceStockpile.FindOrAdd(Lot.Thing) += Lot.Units;
			}
			break;
		}
		case EAuctionLotKind::Original:
			XWSkillResearch::TransferOriginal(World, Lot.Civ, BuyerCiv, Lot.Thing);
			break;
		default:
			break;
		}
	}

	/** 开拍：拍品按 Id 序一件件算完，记编年史，清空，定下一场 */
	void RunAuction(FXWWorld& World)
	{
		FWorldCommerce& C = World.Commerce;
		if (C.Venue.IsEmpty())
		{
			C.VenueCity = PickVenue(World);
			const FCity* V = World.GetCities().Find(C.VenueCity);
			C.Venue = V ? V->Name : FString();
		}
		const FPersonHandle FeeTo = World.GetCities().Find(C.VenueCity) ? XWGovernor::GetGovernor(World, C.VenueCity) : FPersonHandle();   // 抽成给拍卖会所在城的城主（L9c 交易第二轮）
		++C.Held;
		int32 Sold = 0;
		float Total = 0.0f, Top = 0.0f;
		FString TopText;
		TArray<FAuctionLot> Lots = C.Lots;
		Lots.Sort([](const FAuctionLot& A, const FAuctionLot& B) { return A.Id < B.Id; });
		for (const FAuctionLot& Lot : Lots)
		{
			if (!LotStillThere(World, Lot)) { continue; }
			const float Value = XWCommerce::GetLotValue(World, Lot);
			const float Reserve = XWCommerce::GetReserve(World, Lot);
			TArray<FAuctionBid> Valid;
			for (const FAuctionBid& B : C.Bids)
			{
				if (B.Lot != Lot.Id || B.Amount < Reserve) { continue; }
				const FPerson* P = AuctionJoiner(World, B.Bidder);
				FCityHandle City;
				if (!P || P->Civilization == Lot.Civ || !XWCommerce::CanJoin(World, B.Bidder, B.Purse, &City) || (B.Purse == EAuctionPurse::City && City != B.City)) { continue; }
				if (XWHoldings::Get(World, PurseHolder(B.Bidder, B.Purse, B.City), EYieldType::Gold) < B.Amount) { continue; }   // 开拍时钱不够的不算
				Valid.Add(B);
			}
			if (Valid.Num() == 0) { continue; }
			Algo::StableSortBy(Valid, [](const FAuctionBid& B) { return -B.Amount; });   // 一样高先交的先
			const FAuctionBid& Win = Valid[0];
			const float Step = FMath::Max(1.0f, FMath::CeilToFloat(Value * CommerceP().AuctionStep));
			const float Price = Valid.Num() == 1 ? FMath::CeilToFloat(Reserve) : FMath::Min(Win.Amount, Valid[1].Amount + Step);
			const FHolder Payer = PurseHolder(Win.Bidder, Win.Purse, Win.City);
			const FHolder Payee = Lot.Purse == EAuctionPurse::Own ? FHolder::OfPerson(Lot.Seller) : FHolder::OfCity(Lot.City);
			const float ToSeller = FMath::FloorToFloat(Price * CommerceP().AuctionSellerShare);
			const FString What = XWCommerce::DescribeLot(World, Lot);
			DeliverLot(World, Lot, Win);
			XWHoldings::Transfer(World, Payer, Payee, EYieldType::Gold, ToSeller, TEXT("Auction"), Win.Bidder);
			if (FeeTo.IsSet()) { XWHoldings::Transfer(World, Payer, FHolder::OfPerson(FeeTo), EYieldType::Gold, Price - ToSeller, TEXT("AuctionFee"), FeeTo); }   // 抽成给城主
			else { XWHoldings::Spend(World, Payer, EYieldType::Gold, Price - ToSeller, TEXT("AuctionFee")); }   // 没城主：消失
			++Sold;
			Total += Price;
			const FPerson* BuyerP = World.GetEntities().FindPerson(Win.Bidder);
			if (Price > Top)
			{
				Top = Price;
				TopText = XWText::Fmt(TEXT("Chronicle.AuctionTop"), TEXT("Item"), FText::FromString(What), TEXT("Buyer"), FText::FromString(BuyerP ? BuyerP->Name : FString()), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Price)));
			}
			{
				FWorldEvent E;
				E.Kind = EWorldEventKind::ItemAuctioned;
				E.Person = Win.Bidder;
				E.Other = Lot.Seller;
				E.Civ = BuyerP ? BuyerP->Civilization : FCivilizationHandle();
				E.Id = Lot.Kind == EAuctionLotKind::Item ? (World.Items.Find(Lot.Item) ? World.Items.Find(Lot.Item)->DefId : NAME_None) : Lot.Thing;
				E.Amount = Price;
				XWEvents::Note(World, MoveTemp(E));
			}
			UE_LOG(LogTemp, Log, TEXT("[XW.Trade] auction %d lot %d %s sold %.0f (value %.0f, %d bids)"), C.Held, Lot.Id, *What, Price, Value, Valid.Num());
		}
		{
			FChronicleEntry E;
			E.Turn = World.GetCurrentTurn();
			E.Kind = EChronicleKind::Auction;
			E.SubjectName = C.Venue;
			E.OtherName = TopText;
			E.Count = Sold;
			E.Amount = Total;
			XWChronicle::Note(World, MoveTemp(E));
		}
		UE_LOG(LogTemp, Log, TEXT("[XW.Trade] auction %d at %s: %d lots, %d sold, %.0f gold"), C.Held, *C.Venue, C.Lots.Num(), Sold, Total);
		C.Lots.Reset();
		C.Bids.Reset();
	}
}

namespace XWCommerce
{

const FCommerceParams& GetParams() { return CommerceP(); }

void SetGiftHook(FGiftFn Fn) { GiftHook() = Fn; }

FName GetLuxuryKey(FName Resource) { return FName(*(TEXT("L.") + Resource.ToString())); }

FName GetGoodsKey(const FXWWorld& World, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
	if (!Def) { return NAME_None; }
	if (Def->Category == XWItems::GetAppeasementCategory())   // 品级 × 主属性
	{
		const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(It->DefId);
		const int32 Attr = Kind && Kind->Attributes.Num() > 0 ? (int32)Kind->Attributes[0] : 0;
		return FName(*FString::Printf(TEXT("A.%d.%d"), (int32)It->Tier, Attr));
	}
	if (Def->Category == XWItems::GetEquipmentCategory()) { return FName(*FString::Printf(TEXT("G.%d"), (int32)It->Tier)); }
	if (Def->Category == XWSkillResearch::CopyResultId) { return FName(*FString::Printf(TEXT("B.%d"), (int32)It->Tier)); }
	if (Def->Category == FName(TEXT("TreasureMap"))) { return FName(TEXT("M")); }
	return NAME_None;
}

float GetFactor(const FXWWorld& World, FCityHandle City, FName Key)
{
	const FCommerceFactor* F = World.Commerce.Factors.FindByPredicate([City, Key](const FCommerceFactor& X) { return X.City == City && X.Key == Key; });
	return F ? F->Value : 1.0f;
}

void NoteBought(FXWWorld& World, FCityHandle City, FName Key) { ScaleFactor(World, City, Key, CommerceP().BuyFactor); }
void NoteSold(FXWWorld& World, FCityHandle City, FName Key) { ScaleFactor(World, City, Key, CommerceP().SellFactor); }

FCityHandle GetGovernedCity(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return FCityHandle(); }
	if (World.GetRulerOf(P->Civilization) == Person) { return World.GetCities().GetCapitalOf(P->Civilization); }
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(P->Civilization, Cities);
	for (FCityHandle H : Cities) { if (XWGovernor::GetGovernor(World, H) == Person) { return H; } }
	return FCityHandle();
}

bool CanJoin(const FXWWorld& World, FPersonHandle Person, EAuctionPurse Purse, FCityHandle* OutCity)
{
	if (!AuctionJoiner(World, Person)) { return false; }
	const FCityHandle City = GetGovernedCity(World, Person);   // 只有王与城主
	if (!City.IsSet()) { return false; }
	if (OutCity) { *OutCity = Purse == EAuctionPurse::City ? City : FCityHandle(); }
	return Purse == EAuctionPurse::Own || Purse == EAuctionPurse::City;
}

float GetLotValue(const FXWWorld& World, const FAuctionLot& Lot)
{
	FDealItem D;
	switch (Lot.Kind)
	{
	case EAuctionLotKind::Item:     D.Kind = (uint8)EDealItemKind::Item; D.Item = Lot.Item; break;
	case EAuctionLotKind::Luxury:   D.Kind = (uint8)EDealItemKind::Resource; D.Id = Lot.Thing; D.Amount = (float)Lot.Units; break;
	case EAuctionLotKind::Original: D.Kind = (uint8)EDealItemKind::Blueprint; D.Id = Lot.Thing; break;
	default: return 0.0f;
	}
	return XWDiplomacy::ValueDealItem(World, Lot.Civ, FCivilizationHandle(), D, /*bReceives*/ false);
}

float GetReserve(const FXWWorld& World, const FAuctionLot& Lot)
{
	return FMath::Max(1.0f, FMath::CeilToFloat(GetLotValue(World, Lot) * CommerceP().AuctionReserve));
}

const FAuctionLot* FindLot(const FXWWorld& World, int32 LotId)
{
	return World.Commerce.Lots.FindByPredicate([LotId](const FAuctionLot& L) { return L.Id == LotId; });
}

bool IsOnAuction(const FXWWorld& World, FItemHandle Item)
{
	return Item.IsSet() && World.Commerce.Lots.ContainsByPredicate([Item](const FAuctionLot& L) { return L.Kind == EAuctionLotKind::Item && L.Item == Item; });
}

int32 GetAuctionTurn(const FXWWorld& World) { return World.Commerce.AuctionTurn; }

const FString& GetVenue(const FXWWorld& World) { return World.Commerce.Venue; }

FString DescribeLot(const FXWWorld& World, const FAuctionLot& Lot)
{
	switch (Lot.Kind)
	{
	case EAuctionLotKind::Item:   return XWItems::Describe(World, Lot.Item);
	case EAuctionLotKind::Luxury:
	{
		const FResourceDefinition* Res = XWResources::Find(Lot.Thing);
		return XWText::Fmt(TEXT("Auction.Lot.Luxury"), TEXT("Name"), FText::FromString(Res ? Res->DisplayName : Lot.Thing.ToString()), TEXT("Units"), XWText::Int(Lot.Units));
	}
	case EAuctionLotKind::Original:
	{
		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Lot.Thing);
		return XWText::Fmt(TEXT("Auction.Lot.Original"), TEXT("Name"), FText::FromString(Def ? Def->Name : Lot.Thing.ToString()));
	}
	default: return FString();
	}
}

FCommandResult CheckSubmit(const FXWWorld& World, FPersonHandle Seller, EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units)
{
	const FPerson* P = AuctionJoiner(World, Seller);
	FCityHandle City;
	if (!P || !CanJoin(World, Seller, Purse, &City)) { return CommerceResult(false, TEXT("NotJoiner"), TEXT("Command.AuctionNotJoiner")); }
	const int32 Mine = World.Commerce.Lots.FilterByPredicate([Seller](const FAuctionLot& L) { return L.Seller == Seller; }).Num();
	if (Mine >= CommerceP().AuctionLotsPerSeller) { return CommerceResult(false, TEXT("TooManyLots"), TEXT("Command.AuctionTooManyLots")); }
	FAuctionLot Lot;
	Lot.Seller = Seller;
	Lot.Purse = Purse;
	Lot.City = City;
	Lot.Civ = P->Civilization;
	if (Item.IsSet())
	{
		const FItemInstance* It = World.Items.Find(Item);
		if (!It || GetGoodsKey(World, Item).IsNone()) { return CommerceResult(false, TEXT("BadLot"), TEXT("Command.AuctionBadLot")); }   // 安抚物、装备、抄本、宝图才能拍
		if (IsOnAuction(World, Item)) { return CommerceResult(false, TEXT("AlreadyListed"), TEXT("Command.AuctionAlreadyListed")); }
		Lot.Kind = EAuctionLotKind::Item;
		Lot.Item = Item;
	}
	else
	{
		const FCity* C = World.GetCities().Find(City);
		if (Purse != EAuctionPurse::City || !C || !C->bIsCapital) { return CommerceResult(false, TEXT("KingOnly"), TEXT("Command.AuctionKingOnly")); }   // 奇珍、原件只有王从国库拿
		const FResourceDefinition* Res = XWResources::Find(Thing);
		if (Res && Res->Class == EResourceClass::Luxury)
		{
			Lot.Kind = EAuctionLotKind::Luxury;
			Lot.Thing = Thing;
			Lot.Units = Units;
		}
		else if (XWNeutralSkills::Find(Thing))
		{
			if (!XWSkillResearch::IsUniqueGrade(World, Thing)) { return CommerceResult(false, TEXT("CopyInstead"), TEXT("Command.AuctionCopyInstead")); }   // 不唯一的抄了卖抄本
			if (World.Commerce.Lots.ContainsByPredicate([Thing](const FAuctionLot& L) { return L.Kind == EAuctionLotKind::Original && L.Thing == Thing; })) { return CommerceResult(false, TEXT("AlreadyListed"), TEXT("Command.AuctionAlreadyListed")); }
			Lot.Kind = EAuctionLotKind::Original;
			Lot.Thing = Thing;
		}
		else { return CommerceResult(false, TEXT("BadLot"), TEXT("Command.AuctionBadLot")); }
	}
	if (!LotStillThere(World, Lot)) { return CommerceResult(false, TEXT("NotYours"), TEXT("Command.AuctionNotYours")); }
	if (Lot.Kind == EAuctionLotKind::Luxury)   // 已经挂着的份数也算上
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(Lot.Civ);
		int32 Listed = Units;
		for (const FAuctionLot& L : World.Commerce.Lots) { if (L.Kind == EAuctionLotKind::Luxury && L.Civ == Lot.Civ && L.Thing == Thing) { Listed += L.Units; } }
		if (!Civ || Civ->GetStockpile(Thing) < Listed) { return CommerceResult(false, TEXT("NotYours"), TEXT("Command.AuctionNotYours")); }
	}
	return CommerceOk();
}

FCommandResult Submit(FXWWorld& World, FPersonHandle Seller, EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units)
{
	FCommandResult R = CheckSubmit(World, Seller, Purse, Item, Thing, Units);
	if (!R.bOk) { return R; }
	const FPerson* P = World.GetEntities().FindPerson(Seller);
	FAuctionLot& Lot = World.Commerce.Lots.AddDefaulted_GetRef();
	Lot.Id = World.Commerce.NextLot++;
	Lot.Seller = Seller;
	Lot.Purse = Purse;
	CanJoin(World, Seller, Purse, &Lot.City);
	Lot.Civ = P->Civilization;
	Lot.Turn = World.GetCurrentTurn();
	if (Item.IsSet()) { Lot.Kind = EAuctionLotKind::Item; Lot.Item = Item; }
	else
	{
		const FResourceDefinition* Res = XWResources::Find(Thing);
		Lot.Kind = Res && Res->Class == EResourceClass::Luxury ? EAuctionLotKind::Luxury : EAuctionLotKind::Original;
		Lot.Thing = Thing;
		Lot.Units = Lot.Kind == EAuctionLotKind::Luxury ? Units : 0;
	}
	return R;
}

FCommandResult CheckBid(const FXWWorld& World, FPersonHandle Bidder, int32 LotId, EAuctionPurse Purse, float Amount, FPersonHandle Recipient)
{
	const FPerson* P = AuctionJoiner(World, Bidder);
	FCityHandle City;
	if (!P || !CanJoin(World, Bidder, Purse, &City)) { return CommerceResult(false, TEXT("NotJoiner"), TEXT("Command.AuctionNotJoiner")); }
	const FAuctionLot* Lot = FindLot(World, LotId);
	if (!Lot) { return CommerceResult(false, TEXT("NoLot"), TEXT("Command.AuctionNoLot")); }
	if (Amount <= 0.0f) { return CommerceOk(); }   // 撤回
	if (Lot->Civ == P->Civilization) { return CommerceResult(false, TEXT("OwnCountry"), TEXT("Command.AuctionOwnCountry")); }
	if (Amount < GetReserve(World, *Lot)) { return CommerceResult(false, TEXT("BelowReserve"), TEXT("Command.AuctionBelowReserve")); }
	if (XWHoldings::Get(World, PurseHolder(Bidder, Purse, City), EYieldType::Gold) < Amount) { return CommerceResult(false, TEXT("NotEnoughGold"), TEXT("Command.MarketNoGold")); }
	if (Lot->Kind != EAuctionLotKind::Item && Purse == EAuctionPurse::Own) { return CommerceResult(false, TEXT("NeedCityPurse"), TEXT("Command.AuctionNeedCityPurse")); }   // 奇珍、原件归国，不能自己掏钱买
	if (Recipient.IsSet() && (Purse != EAuctionPurse::Own || !World.GetEntities().FindPerson(Recipient))) { return CommerceResult(false, TEXT("BadRecipient"), TEXT("Command.AuctionBadRecipient")); }
	return CommerceOk();
}

FCommandResult Bid(FXWWorld& World, FPersonHandle Bidder, int32 LotId, EAuctionPurse Purse, float Amount, FPersonHandle Recipient)
{
	FCommandResult R = CheckBid(World, Bidder, LotId, Purse, Amount, Recipient);
	if (!R.bOk) { return R; }
	World.Commerce.Bids.RemoveAll([Bidder, LotId](const FAuctionBid& B) { return B.Bidder == Bidder && B.Lot == LotId; });   // 改价 = 撤了重交（排到最后）
	if (Amount <= 0.0f) { return R; }
	FAuctionBid& B = World.Commerce.Bids.AddDefaulted_GetRef();
	B.Lot = LotId;
	B.Bidder = Bidder;
	B.Purse = Purse;
	CanJoin(World, Bidder, Purse, &B.City);
	B.Amount = FMath::FloorToFloat(Amount);
	B.Recipient = Recipient;
	return R;
}

void TickTurn(FXWWorld& World)
{
	{
		TArray<FItemHandle> Gone;   // 东西离开卖方身上的寄卖作废（L9c 交易第二轮）；先找出来再删，别边找边删
		for (const FConsignment& C : World.Commerce.Consignments) { if (!XWMarket::IsConsigned(World, C.Item)) { Gone.Add(C.Item); } }
		World.Commerce.Consignments.RemoveAll([&Gone](const FConsignment& C) { return Gone.Contains(C.Item); });
	}
	if (XWAging::IsNewYear(World)) { ReturnFactors(World); HeldLuxuryJoy(World); }
	FWorldCommerce& C = World.Commerce;
	const int32 Turn = World.GetCurrentTurn();
	const int32 Every = FMath::Max(1, CommerceP().AuctionYears) * FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
	if (C.AuctionTurn <= 0) { C.AuctionTurn = (Turn / Every + 1) * Every; }   // 第一场：下一个「年数是 3 的倍数」的年头
	if (Turn < C.AuctionTurn) { return; }
	RunAuction(World);
	C.AuctionTurn = Turn + Every;
}

} // namespace XWCommerce
