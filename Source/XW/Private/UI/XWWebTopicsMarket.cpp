// Copyright Epic Games, Inc. All Rights Reserved.

// 集市页的话题 `market`（L9c 界面统一更新 U6），说明见头文件

#include "UI/XWWebTopicsMarket.h"

#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Commerce.h"
#include "World/Family.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Market.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

namespace XWWebMarketTopicImpl
{
	template <typename THandle>
	FString WebHandle(THandle H) { return FString::Printf(TEXT("%d.%d"), H.Index, H.Generation); }

	float GoldOf(const FXWWorld& World, FPersonHandle H) { return XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold); }

	/** 玩家能直接下令的人：王、主角、神授的人（王在前） */
	void GetBuyers(const FXWWorld& World, FCivilizationHandle Civ, TArray<FPersonHandle>& Out)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (King.IsSet()) { Out.Add(King); }
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && (P->bProtagonist || P->bGranted) && !P->IsMonster()) { Out.AddUnique(H); }
		}
	}

	/** 最近一场拍卖会（开拍那回合与下一回合给，网页弹结果卡） */
	TSharedPtr<FJsonObject> LastAuction(const FXWWorld& World)
	{
		const TArray<FChronicleEntry>& All = World.GetChronicle().GetEntries();
		for (int32 I = All.Num() - 1; I >= 0; --I)
		{
			const FChronicleEntry& E = All[I];
			if (E.Turn < World.GetCurrentTurn() - 1) { break; }
			if (E.Kind != EChronicleKind::Auction) { continue; }
			const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
			R->SetNumberField(TEXT("turn"), E.Turn);
			R->SetStringField(TEXT("venue"), E.SubjectName);
			R->SetNumberField(TEXT("sold"), E.Count);
			R->SetNumberField(TEXT("total"), E.Amount);
			R->SetStringField(TEXT("top"), E.OtherName);
			return R;
		}
		return nullptr;
	}
}

TSharedPtr<FJsonObject> XWWebMarketTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Buyer, bool bOpen)
{
	using namespace XWWebMarketTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	if (const TSharedPtr<FJsonObject> R = LastAuction(World)) { O->SetObjectField(TEXT("result"), R); }
	TArray<FPersonHandle> Buyers;
	GetBuyers(World, Civ, Buyers);
	if (!Buyers.Contains(Buyer)) { Buyer = Buyers.Num() > 0 ? Buyers[0] : FPersonHandle(); }
	O->SetBoolField(TEXT("valid"), bOpen && Buyer.IsSet());
	if (!bOpen || !Buyer.IsSet()) { return O; }

	// 谁来买卖
	TArray<TSharedPtr<FJsonValue>> BuyersJson;
	for (FPersonHandle H : Buyers)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("h"), WebHandle(H));
		E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
		E->SetNumberField(TEXT("gold"), FMath::FloorToFloat(GoldOf(World, H)));
		E->SetBoolField(TEXT("cur"), H == Buyer);
		BuyersJson.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("buyers"), BuyersJson);
	O->SetStringField(TEXT("buyer"), WebHandle(Buyer));
	O->SetNumberField(TEXT("gold"), FMath::FloorToFloat(GoldOf(World, Buyer)));
	FCityHandle Governed;
	const bool bCityPurse = XWCommerce::CanJoin(World, Buyer, EAuctionPurse::City, &Governed);
	const FCity* GovCity = World.GetCities().Find(Governed);
	O->SetStringField(TEXT("governs"), bCityPurse && GovCity ? GovCity->Name : FString());
	O->SetNumberField(TEXT("cityGold"), bCityPurse ? FMath::FloorToFloat(XWHoldings::Get(World, XWHoldings::OfCity(World, Governed), EYieldType::Gold)) : 0.0f);

	// 买：他够得着的集市，挂着的件（寄卖的写卖方）与奇珍
	TArray<FCityHandle> Markets;
	XWMarket::GetMarketsFor(World, Buyer, Markets);
	TArray<TSharedPtr<FJsonValue>> MarketsJson;
	for (FCityHandle M : Markets)
	{
		const FCity* City = World.GetCities().Find(M);
		if (!City) { continue; }
		const TSharedRef<FJsonObject> MJ = MakeShared<FJsonObject>();
		MJ->SetStringField(TEXT("h"), WebHandle(M));
		MJ->SetStringField(TEXT("name"), City->Name);
		MJ->SetBoolField(TEXT("own"), City->Civilization == Civ);
		TArray<FItemHandle> Listed;
		XWMarket::GetListed(World, M, Listed);
		TArray<TSharedPtr<FJsonValue>> Items;
		for (FItemHandle H : Listed)
		{
			const float Price = XWMarket::GetPrice(World, M, H, Buyer);
			if (Price < 0.0f) { continue; }
			const FConsignment* Con = World.Commerce.Consignments.FindByPredicate([H](const FConsignment& C) { return C.Item == H; });
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("item"), WebHandle(H));
			E->SetStringField(TEXT("name"), XWItems::Describe(World, H));
			E->SetNumberField(TEXT("price"), FMath::CeilToFloat(Price));
			E->SetStringField(TEXT("seller"), Con ? XWFamily::GetDisplayName(World, Con->Seller) : FString());
			E->SetBoolField(TEXT("mine"), Con && Con->Seller == Buyer);
			Items.Add(MakeShared<FJsonValueObject>(E));
		}
		MJ->SetArrayField(TEXT("items"), Items);
		TArray<TSharedPtr<FJsonValue>> Lux;
		for (const FResourceDefinition& R : XWResources::GetAll())
		{
			const bool bStrategic = R.Class == EResourceClass::Strategic;   // 战略资源（货物流通收拢 G3）：首都集市挂国库每种超过 StrategicKeep 份的部分，买到的进本国库存
			if (R.Class != EResourceClass::Luxury && !bStrategic) { continue; }
			const int32 Units = XWMarket::GetLuxuryOnSale(World, M, R.Name);
			if (Units <= 0) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), R.Name.ToString());
			E->SetStringField(TEXT("name"), R.DisplayName);
			E->SetNumberField(TEXT("units"), Units);
			E->SetBoolField(TEXT("strategic"), bStrategic);
			E->SetNumberField(TEXT("price"), FMath::CeilToFloat(bStrategic ? XWMarket::GetStrategicPrice(World, M, R.Name, Buyer) : XWMarket::GetLuxuryPrice(World, M, R.Name, Buyer)));
			Lux.Add(MakeShared<FJsonValueObject>(E));
		}
		MJ->SetArrayField(TEXT("lux"), Lux);
		MarketsJson.Add(MakeShared<FJsonValueObject>(MJ));
	}
	O->SetArrayField(TEXT("markets"), MarketsJson);

	// 卖 · 寄卖：他身上带的；卖给他所在的城（城库出钱），或寄卖到本国一座城（卖出拿九成），寄着的能撤回
	const FCityHandle Here = World.GetCities().GetCityOf(Buyer);
	TArray<FItemHandle> Held;
	XWItems::GetHeldBy(World, Buyer, Held);
	TArray<TSharedPtr<FJsonValue>> HeldJson;
	for (FItemHandle H : Held)
	{
		const bool bConsigned = XWMarket::IsConsigned(World, H);
		const FCityHandle At = bConsigned ? XWMarket::GetListingCity(World, H) : Here;
		const FCommandResult Sell = XWMarket::CheckSell(World, Buyer, H);
		const FCommandResult Con = XWMarket::CheckConsign(World, Buyer, H, At, bConsigned);
		const FCommandResult Sub = XWCommerce::CheckSubmit(World, Buyer, EAuctionPurse::Own, H, NAME_None, 0);
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("item"), WebHandle(H));
		E->SetStringField(TEXT("name"), XWItems::Describe(World, H));
		E->SetNumberField(TEXT("buyback"), Here.IsSet() ? FMath::FloorToFloat(XWMarket::GetBuyback(World, Here, H)) : 0.0f);
		E->SetStringField(TEXT("city"), WebHandle(At));
		E->SetBoolField(TEXT("consigned"), bConsigned);
		E->SetBoolField(TEXT("auction"), XWCommerce::IsOnAuction(World, H));
		E->SetBoolField(TEXT("okSell"), Sell.bOk);
		E->SetStringField(TEXT("whySell"), Sell.bOk ? FString() : Sell.Text);
		E->SetBoolField(TEXT("okConsign"), Con.bOk);
		E->SetStringField(TEXT("whyConsign"), Con.bOk ? FString() : Con.Text);
		E->SetBoolField(TEXT("okSubmit"), Sub.bOk);
		E->SetStringField(TEXT("whySubmit"), Sub.bOk ? FString() : Sub.Text);
		HeldJson.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("held"), HeldJson);

	// 拍卖会：名字、离开拍几回合、全部拍品（估价、起拍价、卖方、他的出价）；王与城主才能参加
	const TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
	A->SetStringField(TEXT("venue"), XWCommerce::GetVenue(World));
	A->SetNumberField(TEXT("turn"), XWCommerce::GetAuctionTurn(World));
	A->SetNumberField(TEXT("left"), FMath::Max(0, XWCommerce::GetAuctionTurn(World) - World.GetCurrentTurn()));
	A->SetBoolField(TEXT("canOwn"), XWCommerce::CanJoin(World, Buyer, EAuctionPurse::Own));
	A->SetBoolField(TEXT("canCity"), bCityPurse);
	TArray<TSharedPtr<FJsonValue>> Lots;
	for (const FAuctionLot& L : World.Commerce.Lots)
	{
		const FAuctionBid* Mine = World.Commerce.Bids.FindByPredicate([&L, Buyer](const FAuctionBid& B) { return B.Lot == L.Id && B.Bidder == Buyer; });
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetNumberField(TEXT("id"), L.Id);
		E->SetStringField(TEXT("desc"), XWCommerce::DescribeLot(World, L));
		E->SetNumberField(TEXT("value"), FMath::RoundToFloat(XWCommerce::GetLotValue(World, L)));
		E->SetNumberField(TEXT("reserve"), FMath::CeilToFloat(XWCommerce::GetReserve(World, L)));
		E->SetStringField(TEXT("seller"), XWFamily::GetDisplayName(World, L.Seller));
		E->SetBoolField(TEXT("mine"), L.Seller == Buyer);
		E->SetBoolField(TEXT("ownCiv"), L.Civ == Civ);
		E->SetNumberField(TEXT("myBid"), Mine ? Mine->Amount : 0.0f);
		E->SetNumberField(TEXT("myPurse"), Mine ? (int32)Mine->Purse : 0);
		Lots.Add(MakeShared<FJsonValueObject>(E));
	}
	A->SetArrayField(TEXT("lots"), Lots);
	O->SetObjectField(TEXT("auction"), A);
	return O;
}
