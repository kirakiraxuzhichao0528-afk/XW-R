// Copyright Epic Games, Inc. All Rights Reserved.

// 交易：需求表、拍卖会交拍品与出价、集市买晋升用的、个人买奇珍、王替人凑叶子。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/** 缺两件时：加上 Item 和 Other 两件就凑得齐，而且两件都用得上。Base 是首都国库排好序的库存（调用方整理一次，性能） */
	bool PromotesIfAddedPair(const FXWWorld& World, FPersonHandle Person, FItemHandle Item, FItemHandle Other, const TArray<FItemHandle>& Base)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		if (!P || Item == Other) { return false; }
		TArray<FItemHandle> Stock = Base;
		Stock.Add(Item);
		Stock.Add(Other);
		const TArray<FItemHandle> Picked = PickPromotionItems(World, Person, *P, Stock);
		return Picked.Contains(Item) && Picked.Contains(Other);
	}

	/** 这个文明有没有这种奇珍（领土里改良了的，或国库里至少一份；同安宁的读法） */
	bool HasLuxuryKind(const FXWWorld& World, FCivilizationHandle Civ, FName Lux)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (C && C->GetStockpile(Lux) >= 1.0f) { return true; }
		TSet<FName> Kinds;
		XWSerenity::GetCivilizationLuxuries(Civ, World, Kinds);
		return Kinds.Contains(Lux);
	}

	/** 打一件装备最多要几份奇珍（装备表 LuxuryUnits 的最大值） */
	int32 CraftLuxuryUnits()
	{
		int32 Most = 0;
		for (const FEquipmentDef& D : XWEquipment::GetAll()) { Most = FMath::Max(Most, D.LuxuryUnits); }
		return Most;
	}

	/** 需求表的一条：出价上限 = 估价 × Mult；拿什么付；买来送谁 */
	struct FTradeNeed
	{
		float Mult = 0.0f;
		EAuctionPurse Purse = EAuctionPurse::Own;
		FPersonHandle Recipient;
		FName Why;
	};

	void TakeNeed(FTradeNeed& Best, float Mult, EAuctionPurse Purse, FName Why, FPersonHandle Recipient = FPersonHandle())
	{
		if (Mult > Best.Mult) { Best.Mult = Mult; Best.Purse = Purse; Best.Why = Why; Best.Recipient = Recipient; }
	}

	/**
	 * 需求表：这个王或城主对这件拍品要到什么程度，取最高的一条——
	 * 自己晋升 2.0 · 在乎的人晋升 1 + 在乎度 ÷ 100（自己的钱，买了送他）· 王：本国有人能升 1.5（城的钱）· 自己换装 1 + 好多少（封顶）·
	 * 打造缺料 1.3（奇珍有一些、不够打一件）· 王：国里没有的奇珍种类 1 + 安宁 × 0.2 · 城主：城里有人喜欢、国里没有的奇珍 1 + 喜欢的人数 × 0.05 ·
	 * 国：没有的图纸 D 1.0 ~ A 2.0（城的钱）· 敛财：低于估价 × 0.8 的都要（自己的钱）
	 */
	FTradeNeed GetLotNeed(const FXWWorld& World, FPersonHandle H, const FAuctionLot& Lot, const TArray<FPersonHandle>& Cared)
	{
		FTradeNeed Best;
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return Best; }
		const FCivilizationHandle Civ = P->Civilization;
		const bool bKing = World.GetRulerOf(Civ) == H;
		const FCityHandle Mine = XWCommerce::GetGovernedCity(World, H);
		if (Lot.Kind == EAuctionLotKind::Item)
		{
			const FItemInstance* It = World.Items.Find(Lot.Item);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def) { return Best; }
			if (Def->Category == XWItems::GetAppeasementCategory())
			{
				if (PromotesIfAdded(World, H, Lot.Item)) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedSelfPromote")), EAuctionPurse::Own, TEXT("SelfPromote")); }
				for (FPersonHandle C : Cared)
				{
					if (PromotesIfAdded(World, C, Lot.Item)) { TakeNeed(Best, 1.0f + XWBonds::GetCare(World, H, C) * XWAIRules::GetThreshold(TEXT("TradeNeedCarePerPoint")), EAuctionPurse::Own, TEXT("CarePromote"), C); }
				}
				if (bKing && Best.Mult < XWAIRules::GetThreshold(TEXT("TradeNeedCivPromote")))
				{
					const FCivilization* C = World.GetEntities().FindCivilization(Civ);
					for (FPersonHandle X : C ? C->People : TArray<FPersonHandle>())
					{
						if (PromotesIfAdded(World, X, Lot.Item)) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedCivPromote")), EAuctionPurse::City, TEXT("CivPromote")); break; }
					}
				}
			}
			else if (const FEquipmentDef* Gear = XWEquipment::Find(It->DefId))
			{
				const FItemHandle Worn = P->EquipSlots[static_cast<int32>(Gear->Slot)];
				const float Old = Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f, New = EquipValueFor(World, H, Lot.Item);   // 按适性折算
				if (New > Old) { TakeNeed(Best, FMath::Min(XWAIRules::GetThreshold(TEXT("TradeNeedGearMax")), 1.0f + (New - Old) / FMath::Max(1.0f, Old)), EAuctionPurse::Own, TEXT("Gear")); }
			}
			else if (FName Skill; XWSkillResearch::IsCopy(World, Lot.Item, &Skill))
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				TArray<FItemHandle> Have;
				XWSkillResearch::GetStoredCopies(World, Civ, Have);
				const bool bHaveCopy = Have.ContainsByPredicate([&World, Skill](FItemHandle X) { FName S; return XWSkillResearch::IsCopy(World, X, &S) && S == Skill; });
				if (C && !XWSkillResearch::HasBlueprint(*C, Skill) && !bHaveCopy)
				{
					TakeNeed(Best, 1.0f + XWSkillResearch::GetGradeIndex(Skill) * XWAIRules::GetThreshold(TEXT("TradeNeedBlueprintPerGrade")), EAuctionPurse::City, TEXT("Blueprint"));
				}
			}
			if (Best.Mult <= 0.0f && XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth") && XWItems::CanMoveTo(World, Lot.Item, FItemLocation::HeldBy(H)))   // 敛财：便宜就收
			{
				TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedHoard")), EAuctionPurse::Own, TEXT("Hoard"));
			}
		}
		else if (Lot.Kind == EAuctionLotKind::Luxury)
		{
			if (!HasLuxuryKind(World, Civ, Lot.Thing))
			{
				if (bKing)
				{
					const FResourceDefinition* Res = XWResources::Find(Lot.Thing);
					TakeNeed(Best, 1.0f + (Res ? Res->Serenity : 0.0f) * XWAIRules::GetThreshold(TEXT("TradeNeedLuxuryPerSerenity")), EAuctionPurse::City, TEXT("LuxuryKind"));
				}
				const FCity* City = World.GetCities().Find(Mine);
				int32 Likers = 0;
				for (FPersonHandle X : City ? City->Citizens : TArray<FPersonHandle>()) { if (XWInterests::GetTaste(World, X, XWInterests::Find(Lot.Thing)) > 0.0f) { ++Likers; } }
				if (Likers > 0) { TakeNeed(Best, 1.0f + Likers * XWAIRules::GetThreshold(TEXT("TradeNeedLikerShare")), EAuctionPurse::City, TEXT("LuxuryLiked")); }
			}
			else
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				if (bKing && C && C->GetStockpile(Lot.Thing) < CraftLuxuryUnits()) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedCraftLack")), EAuctionPurse::City, TEXT("CraftLack")); }
			}
		}
		return Best;
	}

	/** 这个文明能参加拍卖会的人：王，再是各城城主（城登记序；主角不算，他自己下令） */
	void GetAuctionJoiners(const FXWWorld& World, FCivilizationHandle CivHandle, TArray<FPersonHandle>& Out)
	{
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		if (King.IsSet()) { Out.Add(King); }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle City : Cities)
		{
			const FPersonHandle G = XWGovernor::GetGovernor(World, City);
			if (G.IsSet()) { Out.AddUnique(G); }
		}
		Out.RemoveAll([&World](FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return !P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !XWCommerce::CanJoin(World, H, EAuctionPurse::Own); });   // 年幼的王、城主不交拍品、不出价（替 AI 挑人下个人指令的地方一律跳过未成年）
	}

	/**
	 * 交拍品（供给）：年头那一回合，每人照「用不上的」交，交满一场的件数为止——
	 * 城库里的图纸抄本（在本国库里的都是本国已有的）；王：国库里奇珍超过「留几份」的那几份（一种一件）；
	 * 城库里的安抚物、装备：不留给晋升（`ReservedForPromotion`）、本国没人用得上（`IsNeededInCiv`）；身上带着、比穿着的差的装备（自己的）
	 */
	void SubmitLots(FXWWorld& World, FCivilizationHandle CivHandle, const TArray<FPersonHandle>& Joiners, FRuleStats& Stats)
	{
		const int32 Cap = XWCommerce::GetParams().AuctionLotsPerSeller;
		const int32 Keep = FMath::Max(1, static_cast<int32>(XWAIRules::GetThreshold(TEXT("TradeLuxuryKeep"))));
		for (FPersonHandle H : Joiners)
		{
			auto Count = [&World, H]() { return World.Commerce.Lots.FilterByPredicate([H](const FAuctionLot& L) { return L.Seller == H; }).Num(); };
			auto Try = [&World, &Stats, H](EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units)
			{
				if (!XWCommerce::CheckSubmit(World, H, Purse, Item, Thing, Units).bOk) { return; }
				FXWCommand C;
				C.Verb = ECommandVerb::AuctionSubmit;
				C.Issuer = H;
				C.Slot = static_cast<int32>(Purse);
				C.Item = Item;
				C.Id = Thing;
				C.Amount = static_cast<float>(Units);
				FAuctionLot Probe;
				Probe.Kind = Item.IsSet() ? EAuctionLotKind::Item : EAuctionLotKind::Luxury;
				Probe.Item = Item;
				Probe.Thing = Thing;
				Probe.Units = Units;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.AuctionSubmit"), TEXT("Item"), FText::FromString(XWCommerce::DescribeLot(World, Probe)));
				IssueOne(World, Stats, C);
			};
			const FCityHandle City = XWCommerce::GetGovernedCity(World, H);
			const FCity* CityData = World.GetCities().Find(City);
			if (!CityData) { continue; }
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, City, Stock);
			Stock.Sort();
			for (FItemHandle Item : Stock) { if (Count() < Cap && XWSkillResearch::IsCopy(World, Item)) { Try(EAuctionPurse::City, Item, NAME_None, 0); } }
			if (CityData->bIsCapital)
			{
				const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
				TArray<TPair<FName, float>> Lux;
				for (const TPair<FName, float>& S : Civ ? Civ->ResourceStockpile : TMap<FName, float>())
				{
					const FResourceDefinition* Res = XWResources::Find(S.Key);
					if (Res && Res->Class == EResourceClass::Luxury && S.Value >= Keep + 1) { Lux.Add(S); }
				}
				Lux.Sort([](const TPair<FName, float>& A, const TPair<FName, float>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key.LexicalLess(B.Key); });
				for (const TPair<FName, float>& S : Lux)
				{
					const bool bListed = World.Commerce.Lots.ContainsByPredicate([&S, CivHandle](const FAuctionLot& L) { return L.Kind == EAuctionLotKind::Luxury && L.Civ == CivHandle && L.Thing == S.Key; });
					if (Count() < Cap && !bListed) { Try(EAuctionPurse::City, FItemHandle(), S.Key, FMath::FloorToInt(S.Value) - Keep); }
				}
			}
			const TSet<FItemHandle> Reserved = ReservedForPromotion(World, CivHandle, Stock);
			for (FItemHandle Item : Stock)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Count() >= Cap || !Def || Reserved.Contains(Item) || XWCommerce::IsOnAuction(World, Item)) { continue; }
				if (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory()) { continue; }
				if (XWTastes::IsNeededInCiv(World, CivHandle, Item)) { continue; }
				Try(EAuctionPurse::City, Item, NAME_None, 0);
			}
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, H, Held);
			Held.Sort();
			const FPerson* P = World.GetEntities().FindPerson(H);
			for (FItemHandle Item : Held)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Gear = It ? XWEquipment::Find(It->DefId) : nullptr;
				if (Count() >= Cap || !Gear || !P) { continue; }
				const FItemHandle Worn = P->EquipSlots[static_cast<int32>(Gear->Slot)];
				if (Worn.IsSet() && EquipValueFor(World, H, Item) <= EquipValueFor(World, H, Worn)) { Try(EAuctionPurse::Own, Item, NAME_None, 0); }
			}
		}
	}

	/**
	 * 出价：开拍那一回合，每件别国的拍品，本国能参加的人里需要最高的那一个出价（一国只出一个价，自家人不抬价）：
	 * 出价 = min(估价 × 需要倍数, 那种钱 × 「出价最多用几成」)，够起拍价才出
	 */
	void PlaceBids(FXWWorld& World, FCivilizationHandle CivHandle, const TArray<FPersonHandle>& Joiners, FRuleStats& Stats)
	{
		const float Share = XWAIRules::GetThreshold(TEXT("TradeBidGoldShare"));
		const float CareLine = XWAIRules::GetThreshold(TEXT("TradeCareLine"));
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		TMap<FPersonHandle, TArray<FPersonHandle>> CaredBy;   // 每人在乎的本国人（在乎度够线）
		for (FPersonHandle H : Joiners)
		{
			TArray<FPersonHandle>& List = CaredBy.Add(H);
			for (FPersonHandle X : Civ->People) { if (X != H && XWBonds::GetCare(World, H, X) >= CareLine) { List.Add(X); } }
		}
		const TArray<FAuctionLot> Lots = World.Commerce.Lots;
		for (const FAuctionLot& Lot : Lots)
		{
			if (Lot.Civ == CivHandle) { continue; }
			const float Value = XWCommerce::GetLotValue(World, Lot);
			FPersonHandle BestWho;
			FTradeNeed Best;
			for (FPersonHandle H : Joiners)
			{
				const FTradeNeed N = GetLotNeed(World, H, Lot, CaredBy.FindRef(H));
				if (N.Mult > Best.Mult) { Best = N; BestWho = H; }
			}
			if (!BestWho.IsSet()) { continue; }
			const FCityHandle City = XWCommerce::GetGovernedCity(World, BestWho);
			const float Gold = XWHoldings::Get(World, Best.Purse == EAuctionPurse::Own ? FHolder::OfPerson(BestWho) : FHolder::OfCity(City), EYieldType::Gold);
			const float Amount = FMath::FloorToFloat(FMath::Min(Value * Best.Mult, Gold * Share));
			if (Amount < XWCommerce::GetReserve(World, Lot)) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::AuctionBid;
			C.Issuer = BestWho;
			C.Slot = Lot.Id;
			C.Tile = static_cast<int32>(Best.Purse);
			C.Amount = Amount;
			C.Target = Best.Recipient;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.AuctionBid"), TEXT("Item"), FText::FromString(XWCommerce::DescribeLot(World, Lot)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Amount)),
				TEXT("Why"), FText::FromString(XWText::Str(*(TEXT("Rule.Why.TradeNeed.") + Best.Why.ToString()))), TEXT("Times"), XWText::Num(Best.Mult, 2));
			IssueOne(World, Stats, C);
		}
	}

	/**
	 * 集市接需求：自己晋升用得上的安抚物（加上就凑得齐），集市上的价 ≤ 估价 × 「自己晋升」倍数、自己的钱够就买；
	 * 换装那一条在「穿装备」那片叶子里
	 */
	/** 首都库存里对得上「这条途径 × 这一阶配方」的安抚物（句柄序）；按道具摆放的版本缓存（性能） */
	TArray<FItemHandle> CapitalBucket(const FXWWorld& World, FCivilizationHandle Civ, FName Pathway, const FSequencePromotionDef& Cost)
	{
		struct FBucketCache { const FXWWorld* World = nullptr; int32 Turn = INDEX_NONE; uint32 Version = 0; TMap<TTuple<FCivilizationHandle, FName, const FSequencePromotionDef*>, TArray<FItemHandle>> Buckets; };
		static FBucketCache Cache;
		if (Cache.World != &World || Cache.Turn != World.GetCurrentTurn() || Cache.Version != XWItems::GetPlacementVersion())   // 换了世界、回合或道具摆放就作废
		{
			Cache.World = &World; Cache.Turn = World.GetCurrentTurn(); Cache.Version = XWItems::GetPlacementVersion(); Cache.Buckets.Reset();
		}
		const TTuple<FCivilizationHandle, FName, const FSequencePromotionDef*> Key(Civ, Pathway, &Cost);
		if (const TArray<FItemHandle>* Hit = Cache.Buckets.Find(Key)) { return *Hit; }
		TArray<FItemHandle> Out;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Out);
		Out.Sort();
		Out.RemoveAll([&World, &Pathway, &Cost](FItemHandle I)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return !Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, Cost, *It);
		});
		Cache.Buckets.Add(Key, Out);
		return Out;
	}

	struct FPromotionOffer { FItemHandle Item; float Price; };

	/** 本国能远程买的集市（本国、同盟、开放边界）上的安抚物：价钱与估价，一国只整理一次 */
	void CollectPromotionOffers(const FXWWorld& World, FCivilizationHandle CivHandle, const FCivilization* Civ, float Times, TArray<FPromotionOffer>& Offers)
	{
		XW_DIAG_SCOPE("Trade: BuyForPromotion offers");   // 细分计时
		const FPersonHandle Probe = Civ->People[0];
		TArray<FCityHandle> Markets;
		XWMarket::GetMarketsFor(World, Probe, Markets);
		const int32 Reachable = Markets.Num();
		if (XWAging::IsNewYear(World))   // 别国集市上的完美、神话叶子每年年头看一次（任何一国都能买；耗时：一国一年一次）
		{
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);   // 注册表序：确定
			for (FCityHandle C : All) { if (!Markets.Contains(C)) { Markets.Add(C); } }
		}
		for (int32 MI = 0; MI < Markets.Num(); ++MI)
		{
			const FCityHandle Market = Markets[MI];
			const FCity* M = World.GetCities().Find(Market);
			if (!M) { continue; }
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, Market, Listed);
			for (FItemHandle Item : Listed)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (!Def || Def->Category != XWItems::GetAppeasementCategory()) { continue; }
				if (MI >= Reachable && !XWMarket::IsOpenGoods(World, Item)) { continue; }   // 够不着的集市只看对所有国开放的那两档
				const float Price = XWMarket::GetPrice(World, Market, Item, Probe);
				FDealItem D;
				D.Kind = static_cast<uint8>(EDealItemKind::Item);
				D.Item = Item;
				if (Price < 0.0f || Price > XWDiplomacy::ValueDealItem(World, M->Civilization, CivHandle, D, false) * Times) { continue; }
				Offers.Add({ Item, Price });
			}
		}
	}

	/** 年头配两件：最便宜的前 PromotePairLook 件里两两试，加上就凑得齐的先买第一件 */
	void BuyPromotionPair(FXWWorld& World, FPersonHandle H, const TArray<FPromotionOffer>& Offers, TMap<TPair<FName, int32>, TArray<int32>>& ByPriceOfGroup, const TPair<FName, int32>& GroupKey, const TArray<int32>& Group, const TArray<FItemHandle>& Base, float Gold, bool& bBought, TFunctionRef<bool(const FPromotionOffer&)> Cheap, TFunctionRef<void(const FPromotionOffer&, const TCHAR*)> BuyOne)
	{
		XW_DIAG_SCOPE("Trade: BuyForPromotion year pairs");   // 细分计时（年头配两件）
		// 年头配两件：只看最便宜的前 PromotePairLook 件（先按价排便宜的检查过的、再按价从低往高跑 CheckBuy 凑够就停；
		// 和先对每一件都跑 CheckBuy 再排挑出来的前几件一样——StableSort 保组里先后）
		TArray<int32>* ByPrice = ByPriceOfGroup.Find(GroupKey);   // 这一组按价排好（StableSort 保组里先后）：一组只排一次，各人照这个先后筛
		if (!ByPrice) { ByPrice = &ByPriceOfGroup.Add(GroupKey, Group); ByPrice->StableSort([&Offers](int32 A, int32 B) { return Offers[A].Price < Offers[B].Price; }); }
		const int32 Want = static_cast<int32>(XWAIRules::GetThreshold(TEXT("PromotePairLook")));
		TArray<const FPromotionOffer*> Fits;
		{ for (int32 I : *ByPrice) { if (Fits.Num() >= Want) { break; } const FPromotionOffer& O = Offers[I]; if (Cheap(O) && XWMarket::CheckBuy(World, H, O.Item).bOk) { Fits.Add(&O); } } }
		const int32 Look = FMath::Min(Fits.Num(), static_cast<int32>(XWAIRules::GetThreshold(TEXT("PromotePairLook"))));
		// 两件凑不凑得齐只看两件的种类与档与先后（同 CompletesWith：挑法按档排、同种只用一件、新加的排在同档最后）；都不在首都库里时按种类配对缓存（不必每对都重算一遍晋升挑法）
		TMap<FString, bool> PairFits;
		auto PairCompletes = [&](FItemHandle X, FItemHandle Y) -> bool
		{
			const FItemInstance* IX = World.Items.Find(X);
			const FItemInstance* IY = World.Items.Find(Y);
			if (!IX || !IY || X == Y) { return false; }
			const bool bInBase = Algo::BinarySearch(Base, X) != INDEX_NONE || Algo::BinarySearch(Base, Y) != INDEX_NONE;
			const FString Key = FString::Printf(TEXT("%s|%d|%s|%d"), *IX->DefId.ToString(), static_cast<int32>(IX->Tier), *IY->DefId.ToString(), static_cast<int32>(IY->Tier));
			if (const bool* Hit = bInBase ? nullptr : PairFits.Find(Key)) { return *Hit; }
			const bool bOk = PromotesIfAddedPair(World, H, X, Y, Base);
			if (!bInBase) { PairFits.Add(Key, bOk); }
			return bOk;
		};
		for (int32 A = 0; A < Look && !bBought; ++A)
		{
			for (int32 B = 0; B < Look; ++B)
			{
				if (A == B || Fits[A]->Price + Fits[B]->Price > Gold || !PairCompletes(Fits[A]->Item, Fits[B]->Item)) { continue; }
				BuyOne(*Fits[A], TEXT("Rule.Why.MarketBuyPromoteFirst"));
				bBought = true;
				break;
			}
		}
	}

	/** 一个人：自己晋升用得上的安抚物（加上就凑得齐）在集市上买一件；年头再试两件凑齐 */
	void BuyForPromotionFor(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats, const TArray<FPromotionOffer>& Offers, TMap<TPair<FName, int32>, TArray<int32>>& FitByGroup, TMap<TPair<FName, int32>, TArray<int32>>& ByPriceOfGroup, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FCityHandle Here = World.GetCities().GetCityOf(H);
		const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
		if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !Here.IsSet() || Gold <= 0.0f) { return; }   // 未成年不接个人指令（替 AI 挑人下个人指令的地方一律跳过未成年）
		const FName Pathway = XWSequence::GetPathwayOf(World, H);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
		if (Pathway.IsNone() || !Cost) { return; }
		const TPair<FName, int32> GroupKey(Pathway, static_cast<int32>(P->Rank));
		if (!FitByGroup.Contains(GroupKey))
		{
			TArray<int32>& Fill = FitByGroup.Add(GroupKey);
			for (int32 I = 0; I < Offers.Num(); ++I)
			{
				const FItemInstance* It = World.Items.Find(Offers[I].Item);
				if (It && XWSequence::FitsPromotion(Pathway, *Cost, *It)) { Fill.Add(I); }
			}
		}
		const TArray<int32>& Group = FitByGroup[GroupKey];
		bool bAny = false;   // 先用便宜的检查筛：买得起、对得上他这一阶的配方
		for (int32 I : Group)
		{
			if (World.Items.Find(Offers[I].Item) && Offers[I].Price <= Gold) { bAny = true; break; }
		}
		if (!bAny && P->Rank == ESequenceRank::Bishop && XWAging::IsNewYear(World) && XWDiag::IsOn() && XWSequence::CanPromote(World, H, Here, NAME_None, {}) == EBreakthroughResult::WrongAppeasementCount)
		{
			XWDiag::Count(TEXT("Leaf"), TEXT("NoOffer.Bishop"), CivHandle.Index);   // 条件链通查：主教只差叶子、集市上买不到合用的（一年记一次）
		}
		if (!bAny) { return; }
		{
			XW_DIAG_SCOPE("Trade: BuyForPromotion CanPromote");   // 细分计时
			if (XWSequence::CanPromote(World, H, Here, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { return; }
		}
		{   // 只给带上叶子就升得了（理性、神性、名额）的人买，不看信心：有信心但还升不了的也买的话，没用上就寄卖回去、别人再买，来回上万次
			const ESequenceRank Next = static_cast<ESequenceRank>(static_cast<int32>(P->Rank) + 1);
			const float Thr = GetDivinityThreshold(Next);
			const bool bReady = P->ReasonCapacity + Cost->Count * XWAppeasement::GetTierStoredReason(Cost->Tier) >= Thr && P->GetHeldDivinity() >= Thr && XWSequence::HasQuotaOnPathway(World, Pathway, Next);
			if (!bReady) { XWDiag::Count(TEXT("Leaf"), TEXT("SkipNotReady"), CivHandle.Index); return; }
		}
		XW_DIAG_SCOPE("Trade: BuyForPromotion fits and pick");   // 细分计时（到这个人的循环末尾）
		// 对得上他这一阶配方、他买得起的（不先对每一件都跑 CheckBuy；单件照组里的先后惰性判，年头配两件时才全建）
		auto Cheap = [&World, H, Gold](const FPromotionOffer& O) { const FItemInstance* It = World.Items.Find(O.Item); return It && O.Price <= Gold && !XWItems::IsAvailableTo(World, O.Item, H); };
		auto BuyOne = [&](const FPromotionOffer& O, const TCHAR* Key)
		{
			FXWCommand C;
			C.Verb = ECommandVerb::MarketBuy;
			C.Issuer = H;
			C.Item = O.Item;
			C.Reason = XWText::Fmt(Key, TEXT("Item"), FText::FromString(XWItems::Describe(World, O.Item)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(O.Price)));
			IssueOne(World, Stats, C);
		};
		bool bBought = false;
		// 首都国库每人只整理一次；「已经凑得齐」也只判一次（PromotesIfAdded 前面那几关调用方都查过了；性能：不缓存时第 400 回合这片 4.7 秒）
		// 只留对得上他这一阶配方的那一桶（途径 × 这一阶，性能）：晋升挑件本来就跳过别的，挑出来的不变
		TArray<FItemHandle> Base;
		Base = CapitalBucket(World, P->Civilization, Pathway, *Cost);
		TOptional<bool> AlreadyCache;   // 「已经凑得齐」只判一次，用到才判（Fits 空时本来也买不成）
		auto Already = [&]() { if (!AlreadyCache.IsSet()) { AlreadyCache = PickPromotionItems(World, H, *P, Base).Num() > 0; } return AlreadyCache.GetValue(); };
		// 加上一件凑不凑得齐只看它的种类与档（挑法按档排、同种只用一件、新加的排在同档最后），同种同档只算一次
		TMap<TPair<FName, int32>, bool> AddedFits;
		auto CompletesWith = [&](FItemHandle Item) -> bool
		{
			if (Already()) { return false; }
			const FItemInstance* It = World.Items.Find(Item);
			if (!It) { return false; }
			const bool bInBase = Algo::BinarySearch(Base, Item) != INDEX_NONE;   // 挂在首都、本来就在库里的那件位置不同，不进缓存
			const TPair<FName, int32> Key(It->DefId, static_cast<int32>(It->Tier));
			if (const bool* Hit = bInBase ? nullptr : AddedFits.Find(Key)) { return *Hit; }
			TArray<FItemHandle> Stock = Base;
			Stock.Add(Item);
			const bool bFits = PickPromotionItems(World, H, *P, Stock).Contains(Item);
			if (!bInBase) { AddedFits.Add(Key, bFits); }
			return bFits;
		};
		for (int32 I : Group)   // 加上这一件就凑齐：照组里的先后，便宜的检查 → 凑得齐（有缓存）→ CheckBuy，第一件都过的就买（结果同「先建 Fits 再挑第一件凑得齐的」）
		{
			const FPromotionOffer& O = Offers[I];
			if (!Cheap(O)) { continue; }
			if (!CompletesWith(O.Item)) { continue; }
			if (!XWMarket::CheckBuy(World, H, O.Item).bOk) { continue; }
			BuyOne(O, TEXT("Rule.Why.MarketBuyPromote"));
			bBought = true;
			break;   // 一人一回合买一件
		}
		if (bBought || !XWAging::IsNewYear(World)) { return; }
		BuyPromotionPair(World, H, Offers, ByPriceOfGroup, GroupKey, Group, Base, Gold, bBought, Cheap, BuyOne);
	}

	void BuyForPromotion(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		XW_DIAG_SCOPE("Trade: BuyForPromotion");   // 性能取样
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || Civ->People.Num() == 0) { return; }
		const float Times = XWAIRules::GetThreshold(TEXT("TradeNeedSelfPromote"));
		// 一国只整理一次（性能）：本国能远程买的集市（全国集市：本国、同盟、开放边界）上的安抚物、价钱、估价；外国加价对一国的人都一样
		TArray<FPromotionOffer> Offers;
		CollectPromotionOffers(World, CivHandle, Civ, Times, Offers);
		if (Offers.Num() == 0) { return; }
		// 对得上「途径 × 这一阶」配方的报价下标（升序，挑法不变）：一组只筛一次（性能：集市上几百件叶子，每人逐件筛占「晋升买叶子」大半）
		TMap<TPair<FName, int32>, TArray<int32>> FitByGroup;
		TMap<TPair<FName, int32>, TArray<int32>> ByPriceOfGroup;   // 年头配两件用，同一组按价排一次
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))
		{ BuyForPromotionFor(World, CivHandle, Stats, Offers, FitByGroup, ByPriceOfGroup, H); }
	}

	/**
	 * 个人买喜欢的奇珍：每年年头，本国成年的人（主角、个人目标敛财的除外）对某种奇珍是最爱或喜欢、
	 * 身上还没有这一种，就在他去得了的集市（本国、同盟、开放边界那几国的首都）里买 1 份，单价 ≤ 身上金币 ÷「项目留钱倍数」；
	 * 最爱的先，同档按资源表顺序；每人每年最多一份。买到以后年头照「个人身上的奇珍」给喜悦，钱进卖方首都
	 */
	void BuyLovedLuxury(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		XW_DIAG_SCOPE("Trade: BuyLovedLuxury");   // 性能取样
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const float Times = FMath::Max(1.0f, XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple")));
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
			if (Gold <= 0.0f) { continue; }
			TArray<FCityHandle> Markets;
			XWMarket::GetMarketsFor(World, H, Markets);
			if (Markets.Num() == 0) { continue; }
			bool bBought = false;
			for (ETasteTier Want : { ETasteTier::Love, ETasteTier::Like })
			{
				for (const FResourceDefinition& Res : XWResources::GetAll())   // 资源表顺序
				{
					if (bBought) { break; }
					if (Res.Class != EResourceClass::Luxury || XWHoldings::GetOwnLuxury(World, H, Res.Name) > 0) { continue; }
					const int32 Interest = XWInterests::Find(Res.Name);
					if (Interest == INDEX_NONE || XWInterests::GetTasteTier(XWInterests::GetTaste(World, H, Interest)) != Want) { continue; }
					for (FCityHandle Market : Markets)
					{
						if (XWMarket::GetLuxuryOnSale(World, Market, Res.Name) < 1) { continue; }
						const float Price = XWMarket::GetLuxuryPrice(World, Market, Res.Name, H);
						if (Price < 0.0f || Price * Times > Gold || !XWMarket::CheckBuyLuxury(World, H, Market, Res.Name, 1).bOk) { continue; }
						FXWCommand C;
						C.Verb = ECommandVerb::MarketBuy;
						C.Issuer = H;
						C.City = Market;
						C.Id = Res.Name;
						C.Amount = 1.0f;
						C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketBuyLovedLuxury"), TEXT("Luxury"), FText::FromString(Res.DisplayName), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Price)));
						bBought = IssueOne(World, Stats, C);
						if (bBought) { break; }
					}
				}
				if (bBought) { break; }
			}
		}
	}

	/**
	 * 王替一个人凑晋升 / 容纳的叶子（晋升、容纳同一套做法）：Cost 那一行的件数、品级、种类不同、首项属性对本途径；
	 * 他身上已有的种类先算上；首都库里合用的王先赐到他身上（Skip 里的不拿：给别人留着的容纳叶子）；还缺的在所有能买的集市
	 * （本国、同盟、开放边界，加上完美与神话叶子任何一国都能买）里从便宜的买起，国库出钱，买到当即赐到他身上；国库不够这一年先不买。
	 * 计数 `AngelWonder.<Tag>Granted / Bought / NoOffer / NoGold`
	 */
	void KingSuppliesLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FPersonHandle King, FCityHandle Capital, FPersonHandle Who, const FSequencePromotionDef& Cost,
		const TSet<FItemHandle>* Skip, const TCHAR* Tag, const TCHAR* WhyKey, FRuleStats& Stats)
	{
		const FName Pathway = XWSequence::GetPathwayOf(World, Who);
		if (Pathway.IsNone()) { return; }
		auto Diag = [CivHandle, Tag](const TCHAR* What) { XWDiag::Count(TEXT("AngelWonder"), FName(*(FString(Tag) + What)), CivHandle.Index); };
		auto Fits = [&World, &Pathway, &Cost](FItemHandle I, FName* OutKind)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, Cost, *It)) { return false; }
			if (OutKind) { *OutKind = It->DefId; }
			return true;
		};
		TSet<FName> Have;   // 他身上已经有的种类（容纳、晋升都只认身上带的或王赐的）
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, Who, Held);
		for (FItemHandle I : Held) { FName Kind; if (Fits(I, &Kind)) { Have.Add(Kind); } }
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, Capital, Stored);
		Stored.Sort();
		for (FItemHandle I : Stored)
		{
			if (Have.Num() >= Cost.Count) { break; }
			FName Kind;
			if ((Skip && Skip->Contains(I)) || !Fits(I, &Kind) || Have.Contains(Kind) || !XWItems::MoveTo(World, I, FItemLocation::HeldBy(Who))) { continue; }
			Have.Add(Kind);
			Diag(TEXT("Granted"));
		}
		int32 Need = Cost.Count - Have.Num();
		if (Need <= 0) { return; }
		struct FOffer { FItemHandle Item; float Price; FName Kind; };
		TArray<FOffer> Offers;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);   // 注册表序：确定
		for (FCityHandle Market : All)
		{
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, Market, Listed);
			for (FItemHandle I : Listed)
			{
				FName Kind;
				if (!Fits(I, &Kind) || Have.Contains(Kind)) { continue; }
				const float Price = XWMarket::GetPrice(World, Market, I, King);
				if (Price >= 0.0f) { Offers.Add({ I, Price, Kind }); }
			}
		}
		if (Offers.Num() == 0) { Diag(TEXT("NoOffer")); return; }
		Offers.StableSort([](const FOffer& X, const FOffer& Y) { return X.Price < Y.Price; });
		for (const FOffer& O : Offers)
		{
			if (Need <= 0) { break; }
			if (Have.Contains(O.Kind)) { continue; }
			const FCommandResult Check = XWMarket::CheckBuy(World, King, O.Item, true);
			if (!Check.bOk)
			{
				if (Check.Code == TEXT("NotEnoughGold")) { Diag(TEXT("NoGold")); break; }
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Who);
			if (!P) { break; }
			FXWCommand C;
			C.Verb = ECommandVerb::MarketBuy;
			C.Issuer = King;
			C.Item = O.Item;
			C.Slot = 1;   // 国库出钱，买到进首都库
			C.Reason = XWText::Fmt(WhyKey, TEXT("Item"), FText::FromString(XWItems::Describe(World, O.Item)), TEXT("Person"), FText::FromString(P->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(O.Price)));
			if (IssueOne(World, Stats, C))
			{
				Have.Add(O.Kind);
				--Need;
				XWItems::MoveTo(World, O.Item, FItemLocation::HeldBy(Who));   // 买到首都库，王赐到他身上
				Diag(TEXT("Bought"));
			}
		}
	}

	/** 替被挑中的天使买容纳叶子：每年年头一次、每国；本国被神挑中的天使容纳只卡在叶子时，王替他凑（`KingSuppliesLeaves`，晋升表天使那一行：神话 2 件）；没有王不买 */
	void BuyContainLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (!XWAging::IsNewYear(World) || World.IsPlayerControlled(CivHandle)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
		if (!King.IsSet() || !Capital.IsSet() || !Cost) { return; }
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);   // 登记序：确定
		for (FGodHandle G : Gods)
		{
			const FPersonHandle Angel = XWSequence::GetChosenOf(World, G);
			const FPerson* A = World.GetEntities().FindPerson(Angel);
			if (!A || A->Civilization != CivHandle || XWSequence::CanContain(World, Angel) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			KingSuppliesLeaves(World, CivHandle, King, Capital, Angel, *Cost, nullptr, TEXT("Contain"), TEXT("Rule.Why.BuyContainLeaf"), Stats);
		}
	}

	/**
	 * 替只差叶子的主教买升天使的完美叶子（同容纳叶子的做法）：每年年头一次、每国。本国主教里晋升检查卡在叶子
	 * （前面几关都过了：本国结了天使果实、本国有空神迹），而且带上叶子就升得了（理性容量 + 2 件完美凝固的理性、手上神性都到天使门槛，途径名额没满）的，
	 * 按名单序挑，最多挑本国本途径空神迹那么多位；王替每位凑（`KingSuppliesLeaves`，晋升表主教那一行：完美 2 件；给被挑中的天使留着的不拿）；没有王不买
	 */
	void BuyAngelLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (!XWAging::IsNewYear(World) || World.IsPlayerControlled(CivHandle)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Bishop);
		if (!King.IsSet() || !Capital.IsSet() || !Civ || !Cost || Civ->Pathway.IsNone()) { return; }
		int32 Slots = 0;   // 本国本途径的空神迹：一座只升得了一位
		for (const FWonderDef& Def : XWWonder::GetAll())
		{
			const FCity* Owner = Def.Pathway == Civ->Pathway ? World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id)) : nullptr;
			if (Owner && Owner->Civilization == CivHandle && !XWSequence::GetWonderAngel(World, Def.Id).IsSet()) { ++Slots; }
		}
		if (Slots <= 0) { return; }
		const float Threshold = GetDivinityThreshold(ESequenceRank::Angel);
		const float LeafReason = Cost->Count * XWAppeasement::GetTierStoredReason(Cost->Tier);
		const TSet<FItemHandle>& Kept = ReservedForContain(World, CivHandle);
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 名单序：确定
		{
			if (Slots <= 0) { break; }
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCityHandle Here = World.GetCities().GetCityOf(H);
			if (!P || P->Rank != ESequenceRank::Bishop || !Here.IsSet()) { continue; }
			if (XWSequence::CanPromote(World, H, Here, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			if (P->ReasonCapacity + LeafReason < Threshold || P->GetHeldDivinity() < Threshold || !XWSequence::HasQuotaOnPathway(World, XWSequence::GetPathwayOf(World, H), ESequenceRank::Angel)) { continue; }
			KingSuppliesLeaves(World, CivHandle, King, Capital, H, *Cost, &Kept, TEXT("Angel"), TEXT("Rule.Why.BuyAngelLeaf"), Stats);
			--Slots;
		}
	}
}

/** 派人树的叶子「交易」：集市买晋升用的；年头交拍品；开拍那回合出价 */
void TradeTurn(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const XWMarket::FListedCacheScope ListedCache;   // 集市清单每城只算一次
	const XWTastes::FNeedCacheScope NeedCache;   // 估价时「本国有没有人用得上」每件只算一次（性能）
	BuyForPromotion(World, CivHandle, Stats);
	BuyContainLeaves(World, CivHandle, Stats);   // 替被挑中的天使买容纳叶子（一年一次）
	BuyAngelLeaves(World, CivHandle, Stats);   // 替只差叶子的主教买完美叶子（一年一次）
	if (XWAging::IsNewYear(World)) { BuyLovedLuxury(World, CivHandle, Stats); }
	TArray<FPersonHandle> Joiners;
	GetAuctionJoiners(World, CivHandle, Joiners);
	if (Joiners.Num() == 0) { return; }
	if (XWAging::IsNewYear(World)) { SubmitLots(World, CivHandle, Joiners, Stats); }
	if (World.GetCurrentTurn() == XWCommerce::GetAuctionTurn(World)) { PlaceBids(World, CivHandle, Joiners, Stats); }
}

} // namespace XWRules
