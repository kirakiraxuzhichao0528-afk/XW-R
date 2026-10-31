// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SimStats.h"
#include "World/Gaze.h"

#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Entity/SequenceTable.h"
#include "World/Chronicle.h"
#include "World/Church.h"
#include "World/Commands.h"
#include "World/Commerce.h"
#include "World/Rules.h"
#include "World/Aptitude.h"
#include "World/EquipmentTypes.h"
#include "World/SkillResearch.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Projects.h"
#include "World/ResourceTypes.h"
#include "World/ImprovementTypes.h"
#include "World/AIDecisions.h"
#include "World/Bonds.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/Pacts.h"
#include "Core/XWParams.h"
#include "World/ItemTypes.h"
#include "World/Authority.h"
#include "World/Sequence.h"
#include "World/Stances.h"
#include "Entity/GodRegistry.h"
#include "Entity/DistrictTypes.h"
#include "World/RegimeTypes.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/Modifiers.h"
#include "Progress/ProgressTree.h"
#include "World/YieldTypes.h"

namespace
{
	const int32 Interval = 50;   // 每 50 回合打一截计时与经济快照

	int32 CivIndexOf(const FXWWorld& World, const FWorldEvent& E)
	{
		if (E.Civ.IsSet()) { return E.Civ.Index; }
		if (const FCity* C = World.GetCities().Find(E.City)) { return C->Civilization.Index; }
		if (const FPerson* P = World.GetEntities().FindPerson(E.Person); P && P->Civilization.IsSet()) { return P->Civilization.Index; }
		return INDEX_NONE;
	}

	/** 世界事件：按种类数；带 Id 的（敕令、国策、差事、项目、谋划……）再按「种类 → Id」数；晋升按到了哪一阶数 */
	void OnSimEvent(FXWWorld& World, const FWorldEvent& E)
	{
		if (!XWDiag::IsOn()) { return; }
		const int32 Civ = CivIndexOf(World, E);
		const FName Kind(GetWorldEventKindId(E.Kind));
		XWDiag::Count(TEXT("WorldEvent"), Kind, Civ);
		if (E.Kind == EWorldEventKind::Promoted) { XWDiag::Count(TEXT("PromotedTo"), FName(GetSequenceRankId((ESequenceRank)E.Count)), Civ); }
		else if (E.Kind != EWorldEventKind::Chronicle && !E.Id.IsNone()) { XWDiag::Count(Kind, E.Id, Civ); }
	}

	FXWEventListenerRegistrar GSimListen(&OnSimEvent, nullptr);

	FString CivName(const FXWWorld& World, int32 Index)
	{
		if (Index == INDEX_NONE) { return TEXT("-"); }
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs) { if (H.Index == Index) { if (const FCivilization* C = World.GetEntities().FindCivilization(H)) { return C->Name; } } }
		return FString::Printf(TEXT("civ%d"), Index);
	}

	// --- 经济快照 ---------------------------------------------------------------

	void PrintEcon(const FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			if (!C) { continue; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			int32 Pop = 0, Districts = 0;
			float Food = 0.0f, Stock = 0.0f;
			for (FCityHandle H : Cities)
			{
				const FCity* City = World.GetCities().Find(H);
				if (!City) { continue; }
				Pop += City->GetPopulation();
				Stock += City->FoodStockpile;
				Food += World.ComputeCityYields(H).Get(EYieldType::Food);
				TArray<FDistrictHandle> D;
				World.GetDistricts().GetDistrictsOf(H, D);
				Districts += D.Num();
			}
			const FYields Y = World.ComputeCivilizationYields(Civ);
			FString Yields;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I)
			{
				Yields += FString::Printf(TEXT("%s%s %.0f"), Yields.IsEmpty() ? TEXT("") : TEXT(" "), GetYieldId((EYieldType)I), Y.Values[I]);
			}
			const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
			const float Gold = Capital.IsSet() ? XWHoldings::Get(World, XWHoldings::OfCity(World, Capital), EYieldType::Gold) : 0.0f;
			int32 Ranks[(int32)ESequenceRank::Num] = {};
			int32 People = 0;
			World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
			{
				if (P.IsMonster() || P.Civilization != Civ) { return; }
				++People;
				++Ranks[(int32)P.Rank];
			});
			FString RankText;
			for (int32 R = 1; R < (int32)ESequenceRank::Num; ++R)
			{
				if (Ranks[R] > 0) { RankText += FString::Printf(TEXT("%s%s %d"), RankText.IsEmpty() ? TEXT("") : TEXT(" "), GetSequenceRankId((ESequenceRank)R), Ranks[R]); }
			}
			// 晋升卡在哪：本国市民升下一阶（到主教为止）不带安抚物问一遍 CanPromote，按结果数；另数神性、理性够不够门槛（L8c2 诊断）
			TMap<FString, int32> Blocks;
			int32 DivOk = 0, ReasonOk = 0, Asked = 0, CapOk = 0, Ready = 0;
			int32 Priests = 0, Seeking = 0, GazedOwn = 0;   // 司祭里求注视的、被主信的神注视过的（L9c 神性与理性）
			struct { int32 N = 0, Own25 = 0, HolySite = 0; float OwnSum = 0.0f; int32 Best[4] = {}; } NoFaith;   // Best：本国的神 · 别国的神 · 外神 · 谁都不信
			for (FCityHandle H : Cities)
			{
				const FCity* City = World.GetCities().Find(H);
				if (!City) { continue; }
				for (FPersonHandle P : City->Citizens)
				{
					const FPerson* Who = World.GetEntities().FindPerson(P);
					if (!Who || Who->Rank >= ESequenceRank::Bishop) { continue; }
					if (Who->Rank == ESequenceRank::Priest)
					{
						++Priests;
						Seeking += XWAIDecisions::GetGoal(World, P) == TEXT("AimGaze") ? 1 : 0;
						GazedOwn += Who->MainGod.IsSet() && XWGaze::IsGazedBy(World, Who->MainGod, P) ? 1 : 0;
					}
					const ESequenceRank Next = (ESequenceRank)((int32)Who->Rank + 1);
					++Asked;
					const float Thr = GetDivinityThreshold(Next);
					DivOk += Who->GetHeldDivinity() >= Thr ? 1 : 0;
					CapOk += Who->DivinityCap >= Thr ? 1 : 0;
					ReasonOk += Who->ReasonCapacity >= Thr ? 1 : 0;
					const EBreakthroughResult R = XWSequence::CanPromote(World, P, H, NAME_None, TArray<FItemHandle>());
					Ready += R == EBreakthroughResult::WrongAppeasementCount && Who->GetHeldDivinity() >= Thr && Who->ReasonCapacity >= Thr ? 1 : 0;   // 只差安抚物
					// 空手问时安抚物件数排在理性、神性之前：只差安抚物的才记安抚物，理性、神性不够的照实记（Q-130，L9c 第三轮；理性没算安抚物凝固的那一点）
					const EBreakthroughResult Shown = R != EBreakthroughResult::WrongAppeasementCount ? R
						: Who->ReasonCapacity < Thr ? EBreakthroughResult::NotEnoughReason
						: Who->GetHeldDivinity() < Thr ? EBreakthroughResult::NotEnoughDivinity : R;
					++Blocks.FindOrAdd(FString::Printf(TEXT("%s>%s %s"), GetSequenceRankId(Who->Rank), GetSequenceRankId(Next), GetBreakthroughResultName(Shown)));
					if (R == EBreakthroughResult::NoFaith)   // 卡在没有主信的神（L9c 第三轮 3-3）：对本国主神信多少、信得最多的是哪边的神、在不在圣地当专家
					{
						++NoFaith.N;
						const float Own = C->PrimaryGod.IsSet() ? XWStances::GetFaith(World, P, C->PrimaryGod) : 0.0f;
						NoFaith.OwnSum += Own;
						NoFaith.Own25 += Own >= 25.0f ? 1 : 0;
						FGodHandle Best;
						float BestFaith = 0.0f;
						TArray<FGodHandle> Gods;
						World.GetGods().GetAllGods(Gods);
						for (FGodHandle G : Gods)
						{
							const float F = XWStances::GetFaith(World, P, G);
							if (F > BestFaith) { Best = G; BestFaith = F; }
						}
						const FGod* BG = Best.IsSet() ? World.GetGods().Find(Best) : nullptr;
						++NoFaith.Best[!BG ? 3 : Best == C->PrimaryGod ? 0 : BG->PrimaryBeliever.IsSet() ? 1 : 2];
						TArray<FDistrictHandle> D;
						World.GetDistricts().GetDistrictsOf(H, D);
						NoFaith.HolySite += D.ContainsByPredicate([&World, P](FDistrictHandle DH) { const FDistrict* X = World.GetDistricts().Find(DH); return X && X->Type == EDistrictType::HolySite && X->Specialists.Contains(P); }) ? 1 : 0;
					}
				}
			}
			Blocks.KeySort([](const FString& A, const FString& B) { return A < B; });
			FString BlockText;
			for (const TPair<FString, int32>& B : Blocks) { BlockText += FString::Printf(TEXT("%s%s %d"), BlockText.IsEmpty() ? TEXT("") : TEXT(", "), *B.Key, B.Value); }
			// 首都库里对得上本国途径属性的安抚物，各档几件
			int32 Fit[8] = {};
			if (Capital.IsSet())
			{
				TArray<FItemHandle> CapitalItems;
				XWItems::GetAt(World, FItemLocation::InCity(Capital), CapitalItems);
				for (FItemHandle I : CapitalItems)
				{
					const FItemInstance* It = World.Items.Find(I);
					const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
					if (Def && Def->Category == XWItems::GetAppeasementCategory() && XWSequence::FitsPathway(C->Pathway, It->DefId)) { ++Fit[FMath::Clamp((int32)It->Tier, 0, 7)]; }
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s promotion: asked %d | divinity cap >= next %d, held >= next %d, reason >= next %d, ready except appeasements %d | capital appeasements fitting the pathway 0..2: %d %d %d | priests %d, seeking gaze %d, gazed by own god %d | %s"),
				Turn, *C->Name, Asked, CapOk, DivOk, ReasonOk, Ready, Fit[0], Fit[1], Fit[2], Priests, Seeking, GazedOwn, *BlockText);
			if (NoFaith.N > 0)
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s no main god: %d | faith in own god avg %.1f, >= 25 %d | highest faith: own god %d, other civ's god %d, outer god %d, none %d | holy site specialists %d"),
					Turn, *C->Name, NoFaith.N, NoFaith.OwnSum / NoFaith.N, NoFaith.Own25, NoFaith.Best[0], NoFaith.Best[1], NoFaith.Best[2], NoFaith.Best[3], NoFaith.HolySite);
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s: cities %d | people %d (citizens %d) | food yield %.0f, stockpile %.0f | districts %d | %s | treasury gold %.0f | ranks: %s"),
				Turn, *C->Name, Cities.Num(), People, Pop, Food, Stock, Districts, *Yields, Gold, RankText.IsEmpty() ? TEXT("none") : *RankText);
		}
		int32 Alive = 0, Stateless = 0, Monsters = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			if (P.IsMonster()) { ++Monsters; return; }
			++Alive;
			if (!P.Civilization.IsSet()) { ++Stateless; }
		});
		int32 Ties = 0;
		for (const TPair<FNetNode, FRelationBook>& B : World.Network.Books) { Ties += B.Value.Ties.Num(); }
		// 安抚物各档有几件（全世界；晋升要吃，L8c2 诊断）
		int32 Tiers[8] = {};
		XWItems::ForEach(World, [&Tiers](FItemHandle, const FItemInstance& It)
		{
			const FItemDef* Def = XWItems::FindDef(It.DefId);
			if (Def && Def->Category == XWItems::GetAppeasementCategory()) { ++Tiers[FMath::Clamp((int32)It.Tier, 0, 7)]; }
		});
		UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d appeasements by tier 0..5: %d %d %d %d %d %d"), Turn, Tiers[0], Tiers[1], Tiers[2], Tiers[3], Tiers[4], Tiers[5]);
		// 交易（第一版落地 L9c T6 诊断）：供需系数（条数、最低、最高、平均）、图纸抄本（库里 / 身上）、图纸（全部 / 抄本得来的 / 解开的）、挂着的拍品与出价、开过几场
		{
			float FMin = 1.0f, FMax = 1.0f, FSum = 0.0f;
			for (const FCommerceFactor& F : World.Commerce.Factors) { FMin = FMath::Min(FMin, F.Value); FMax = FMath::Max(FMax, F.Value); FSum += F.Value; }
			int32 CopiesStored = 0, CopiesHeld = 0;
			XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
			{
				if (It.DefId != XWSkillResearch::CopyResultId) { return; }
				if (It.Where.Place == EItemPlace::City) { ++CopiesStored; } else if (It.Where.Place == EItemPlace::Held) { ++CopiesHeld; }
			});
			int32 Prints = 0, FromCopy = 0, Unlocked = 0;
			TArray<FCivilizationHandle> AllCivs;
			World.GetEntities().GetAllCivilizations(AllCivs);
			for (FCivilizationHandle H : AllCivs)
			{
				if (const FCivilization* C = World.GetEntities().FindCivilization(H))
				{
					for (const FSkillBlueprint& B : C->SkillBlueprints) { ++Prints; FromCopy += B.bFromCopy ? 1 : 0; Unlocked += B.bUnlocked ? 1 : 0; }
				}
			}
			const int32 NF = World.Commerce.Factors.Num();
			// 个人的钱（L9c 交易第二轮）：活人的金币合计、中位数、≥ 100 的人数；在岗专家；寄卖；个人身上的奇珍份数
			TArray<float> Purses;
			World.GetEntities().ForEachPerson([&World, &Purses](FPersonHandle H, const FPerson& P)
			{
				if (!P.IsMonster()) { Purses.Add(XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold)); }
			});
			Purses.Sort();
			float PurseSum = 0.0f;
			int32 Rich = 0, Purse40 = 0, Purse80 = 0;   // ≥ 40、≥ 80：个人出钱打造的门槛（装备价、装备价 × 2；L9c 货不够）
			for (float G : Purses) { PurseSum += G; Rich += G >= 100.0f ? 1 : 0; Purse40 += G >= 40.0f ? 1 : 0; Purse80 += G >= 80.0f ? 1 : 0; }
			int32 Specialists = 0;
			{
				TArray<FCityHandle> AllCities;
				World.GetCities().GetAllCities(AllCities);
				for (FCityHandle C : AllCities)
				{
					TArray<FDistrictHandle> Ds;
					World.GetDistricts().GetDistrictsOf(C, Ds);
					for (FDistrictHandle D : Ds) { if (const FDistrict* Dist = World.GetDistricts().Find(D)) { Specialists += Dist->Specialists.Num(); } }
				}
			}
			int32 OwnLux = 0;
			for (const FPersonalLuxury& L : XWHoldings::GetAllOwnLuxuries(World)) { OwnLux += L.Units; }
			{   // 装备适性（L9c 装备适性 G7）：每人最合身那类武器的档、穿着装备的件数与合身（≥ A）的件数、定型了几人、寄卖着的装备
				int32 People = 0, Best[4] = {}, Worn = 0, Fit = 0, ConsignedGear = 0;
				World.GetEntities().ForEachPerson([&World, &People, &Best, &Worn, &Fit](FPersonHandle H, const FPerson& P)
				{
					if (P.IsMonster()) { return; }
					++People;
					const EGearClass C = XWAptitude::GetBestClass(World, H, EEquipSlot::Weapon);
					if (C < EGearClass::Num) { ++Best[FMath::Clamp((int32)XWAptitude::GetGrade(World, H, C), 0, 3)]; }
					for (FItemHandle I : P.EquipSlots)
					{
						const FItemInstance* It = World.Items.Find(I);
						const FEquipmentDef* D = It ? XWEquipment::Find(It->DefId) : nullptr;
						if (!D) { continue; }
						++Worn;
						if (XWAptitude::GetGrade(World, H, D->GearClass) <= EAptitudeGrade::A) { ++Fit; }
					}
				});
				for (const FConsignment& C : World.Commerce.Consignments) { const FItemInstance* It = World.Items.Find(C.Item); if (It && XWEquipment::Find(It->DefId)) { ++ConsignedGear; } }
				{   // 按人的晋升信心（L9c 晋升信心）：每人每一阶第一次判定有没有信心；有信心卡着的，结束的按原因、卡了几年，还卡着的几人、几年
					const XWRules::FConfidenceDiag D = XWRules::GetConfidenceDiag(World);
					const int32 Ended = D.Promoted + D.GaveUp + D.Died;
					UE_LOG(LogTemp, Display, TEXT("[XW.Confidence] turn %d judged confident %d unsure %d | ended %d promoted %d gave up %d died %d years %.1f | still holding %d years %.1f | by rank (mortal believer priest higher) confident %d %d %d %d unsure %d %d %d %d"),
						Turn, D.Confident, D.Unsure, Ended, D.Promoted, D.GaveUp, D.Died, D.EndedYears, D.Open, D.OpenYears,
						D.ConfidentByRank[0], D.ConfidentByRank[1], D.ConfidentByRank[2], D.ConfidentByRank[3], D.UnsureByRank[0], D.UnsureByRank[1], D.UnsureByRank[2], D.UnsureByRank[3]);
				}
				UE_LOG(LogTemp, Display, TEXT("[XW.Gear] turn %d people %d frozen %d | best weapon S %d A %d B %d C %d | worn %d fit %d | consigned gear %d"),
					Turn, People, World.Aptitudes.Frozen.Num(), Best[0], Best[1], Best[2], Best[3], Worn, Fit, ConsignedGear);
			}
			// 每年年头交回安抚物（L9c 晋升信心）：开局到现在，留在身上的（马上能升 / 有信心）、没信心挂出去的、用不上挂出去的，各几件
			const TMap<FName, XWDiag::FCount>* Returned = XWDiag::GetCounts().Find(TEXT("AppeasementReturn"));
			auto ReturnCount = [Returned](const TCHAR* Id) { const XWDiag::FCount* C = Returned ? Returned->Find(FName(Id)) : nullptr; return C ? C->Total : 0; };
			UE_LOG(LogTemp, Display, TEXT("[XW.Trade] turn %d factors n=%d min=%.2f max=%.2f avg=%.2f | copies stored %d held %d | blueprints %d from copy %d unlocked %d | lots %d bids %d | auctions %d | purses sum %.0f median %.1f rich %d of %d | specialists %d | consigned %d | own luxury %d | appeasement kept ready %d confident %d consigned unsure %d other %d | purses >= 40 %d >= 80 %d"),
				Turn, NF, FMin, FMax, NF > 0 ? FSum / NF : 1.0f, CopiesStored, CopiesHeld, Prints, FromCopy, Unlocked, World.Commerce.Lots.Num(), World.Commerce.Bids.Num(), World.Commerce.Held,
				PurseSum, Purses.Num() > 0 ? Purses[Purses.Num() / 2] : 0.0f, Rich, Purses.Num(), Specialists, World.Commerce.Consignments.Num(), OwnLux,
				ReturnCount(TEXT("KeptReady")), ReturnCount(TEXT("KeptConfident")), ReturnCount(TEXT("ConsignedUnsure")), ReturnCount(TEXT("Consigned")), Purse40, Purse80);
		}
		// 集市上挂着寄卖的（L9c 货不够，用户定补）：各国、挂在首都 / 别的城，安抚物按 普通 · 优秀 · 更高，另数装备。城库里的件见下面「安抚物在哪」
		{
			struct FListed { int32 N[2][3] = {}; int32 Gear = 0; };
			TMap<FCivilizationHandle, FListed> ByCiv;
			for (const FConsignment& C : World.Commerce.Consignments)
			{
				const FCity* City = World.GetCities().Find(C.City);
				const FItemInstance* It = World.Items.Find(C.Item);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (!City || !City->Civilization.IsSet() || !Def) { continue; }
				FListed& L = ByCiv.FindOrAdd(City->Civilization);
				if (Def->Category == XWItems::GetAppeasementCategory())
				{
					++L.N[World.GetCities().GetCapitalOf(City->Civilization) == C.City ? 0 : 1][FMath::Min((int32)It->Tier, 2)];
				}
				else if (XWEquipment::Find(It->DefId)) { ++L.Gear; }
			}
			for (FCivilizationHandle Civ : Civs)
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				if (!C) { continue; }
				const FListed L = ByCiv.FindRef(Civ);
				UE_LOG(LogTemp, Display, TEXT("[XW.Market] turn %d %s consigned appeasements (common fine higher): capital %d %d %d | other cities %d %d %d | gear %d"),
					Turn, *C->Name, L.N[0][0], L.N[0][1], L.N[0][2], L.N[1][0], L.N[1][1], L.N[1][2], L.Gear);
			}
		}
		// 安抚物在哪、信徒的侍奉（第一版落地 L9c-2a 诊断）：各国首都库 / 别的城库 / 本国的人身上（普通 · 优秀 · 更高）；无国籍的人、怪物身上与地上另数；
		// 信徒：侍奉 0 · 1 ~ 4 · 5 ~ 9 · 满 10 回合各几人，圣地的专家位上有几个信徒 / 别的人
		{
			struct FWhere { int32 N[3][3] = {}; };   // [首都 / 别的城 / 人身上][普通 / 优秀 / 更高]
			TMap<FCivilizationHandle, FWhere> ByCiv;
			int32 StatelessHeld = 0, MonsterHeld = 0, Ground = 0;
			XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
			{
				const FItemDef* Def = XWItems::FindDef(It.DefId);
				if (!Def || Def->Category != XWItems::GetAppeasementCategory()) { return; }
				const int32 T = FMath::Min((int32)It.Tier, 2);
				if (It.Where.Place == EItemPlace::City)
				{
					const FCity* City = World.GetCities().Find(It.Where.City);
					if (!City || !City->Civilization.IsSet()) { ++Ground; return; }
					const bool bCapital = World.GetCities().GetCapitalOf(City->Civilization) == It.Where.City;
					++ByCiv.FindOrAdd(City->Civilization).N[bCapital ? 0 : 1][T];
					return;
				}
				if (It.Where.Place == EItemPlace::Held || It.Where.Place == EItemPlace::Contained || It.Where.Place == EItemPlace::Equipped)
				{
					const FPerson* P = World.GetEntities().FindPerson(It.Where.Person);
					if (!P) { ++Ground; return; }
					if (P->IsMonster()) { ++MonsterHeld; return; }
					if (!P->Civilization.IsSet()) { ++StatelessHeld; return; }
					++ByCiv.FindOrAdd(P->Civilization).N[2][T];
					return;
				}
				++Ground;
			});
			for (FCivilizationHandle Civ : Civs)
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				if (!C) { continue; }
				const FWhere W = ByCiv.FindRef(Civ);
				int32 Served[4] = {}, Believers = 0;
				for (FPersonHandle H : C->People)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || P->IsMonster() || P->Rank != ESequenceRank::Believer) { continue; }
					++Believers;
					const int32 S = XWSequence::GetServedTurns(World, H);
					++Served[S <= 0 ? 0 : S < 5 ? 1 : S < 10 ? 2 : 3];
				}
				int32 SlotBelievers = 0, SlotOthers = 0;
				TArray<FCityHandle> CivCities;
				World.GetCities().GetCitiesOf(Civ, CivCities);
				for (FCityHandle CH : CivCities)
				{
					TArray<FDistrictHandle> Ds;
					World.GetDistricts().GetDistrictsOf(CH, Ds);
					for (FDistrictHandle DH : Ds)
					{
						const FDistrict* D = World.GetDistricts().Find(DH);
						if (!D || D->Type != EDistrictType::HolySite) { continue; }
						for (FPersonHandle S : D->Specialists)
						{
							const FPerson* P = World.GetEntities().FindPerson(S);
							++(P && P->Rank == ESequenceRank::Believer ? SlotBelievers : SlotOthers);
						}
					}
				}
				UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s appeasements where (common fine higher): capital %d %d %d | other cities %d %d %d | carried %d %d %d | believers %d served 0/1-4/5-9/10+: %d %d %d %d | holy-site specialists: believers %d, others %d"),
					Turn, *C->Name, W.N[0][0], W.N[0][1], W.N[0][2], W.N[1][0], W.N[1][1], W.N[1][2], W.N[2][0], W.N[2][1], W.N[2][2],
					Believers, Served[0], Served[1], Served[2], Served[3], SlotBelievers, SlotOthers);
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d appeasements elsewhere: stateless people %d, monsters %d, ground or unclaimed %d"), Turn, StatelessHeld, MonsterHeld, Ground);
		}
		// 装备（L9c 信徒过半）：各国穿着的、城库里的、带着的件数；信徒及以上几人、其中穿着至少一件的几人
		{
			struct FGear { int32 Worn = 0, Stored = 0, Carried = 0; };
			TMap<FCivilizationHandle, FGear> ByCiv;
			TSet<FPersonHandle> Wearing;
			XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
			{
				const FItemDef* Def = XWItems::FindDef(It.DefId);
				if (!Def || Def->Category != XWItems::GetEquipmentCategory()) { return; }
				if (It.Where.Place == EItemPlace::City)
				{
					const FCity* City = World.GetCities().Find(It.Where.City);
					if (City && City->Civilization.IsSet()) { ++ByCiv.FindOrAdd(City->Civilization).Stored; }
					return;
				}
				const FPerson* P = It.Where.Place == EItemPlace::Equipped || It.Where.Place == EItemPlace::Held ? World.GetEntities().FindPerson(It.Where.Person) : nullptr;
				if (!P || !P->Civilization.IsSet()) { return; }
				if (It.Where.Place == EItemPlace::Equipped) { ++ByCiv.FindOrAdd(P->Civilization).Worn; Wearing.Add(It.Where.Person); }
				else { ++ByCiv.FindOrAdd(P->Civilization).Carried; }
			});
			for (FCivilizationHandle Civ : Civs)
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				if (!C) { continue; }
				int32 Ranked = 0, RankedWearing = 0;
				for (FPersonHandle H : C->People)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || P->IsMonster() || P->Rank == ESequenceRank::Mortal) { continue; }
					++Ranked;
					if (Wearing.Contains(H)) { ++RankedWearing; }
				}
				const FGear G = ByCiv.FindRef(Civ);
				// 打造卡在哪（L9c 信徒过半）：各城挂「打造」的检查结果（不带单子，过了区域与楼就报单子不对 = 能挂）；奇珍够打一件（2 份）的种数
				int32 CraftOpen = 0, CraftLocked = 0, CraftNoPlace = 0, CraftBusy = 0, LuxKinds = 0;
				TArray<FCityHandle> CivCities;
				World.GetCities().GetCitiesOf(Civ, CivCities);
				for (FCityHandle CH : CivCities)
				{
					const EProjectResult R = XWProject::CanStart(World, CH, TEXT("Craft"));
					if (R == EProjectResult::Ok || R == EProjectResult::BadCraftOrder) { ++CraftOpen; }
					else if (R == EProjectResult::NotUnlocked) { ++CraftLocked; }
					else if (R == EProjectResult::DistrictBusy) { ++CraftBusy; }
					else { ++CraftNoPlace; }
				}
				float Strategic = 0.0f;   // 战略资源存量合计（L9c 货物流通收拢：打造卡在战略资源时看是没矿还是没开）
				for (const TPair<FName, float>& S : C->ResourceStockpile)
				{
					const FResourceDefinition* Def = XWResources::Find(S.Key);
					if (Def && Def->Class == EResourceClass::Luxury && S.Value >= 2.0f) { ++LuxKinds; }
					if (Def && Def->Class == EResourceClass::Strategic) { Strategic += S.Value; }
				}
				int32 StrategicTiles = 0, StrategicWorked = 0;   // 领土里的战略资源格、其中改良了并看得见的（进存量的）
				for (FCityHandle CH : CivCities)
				{
					const FCity* City = World.GetCities().Find(CH);
					if (!City) { continue; }
					for (int32 T : City->OwnedTiles)
					{
						const FTile& Tile = World.GetMap().GetTile(T);
						const FResourceDefinition* Res = Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
						if (!Res || Res->Class != EResourceClass::Strategic) { continue; }
						++StrategicTiles;
						const FImprovementDef* Imp = Tile.GetWorkingImprovement().IsValid() ? XWImprovements::Find(Tile.Improvement) : nullptr;
						if (Imp && Imp->Improves(Res->Name) && XWResources::IsVisibleTo(*Res, &C->Progress)) { ++StrategicWorked; }
					}
				}
				UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s equipment: worn %d, stored %d, carried %d | ranked %d, ranked wearing %d | craft cities open %d, busy %d, locked %d, no smithy %d | luxury kinds >= 2: %d | strategic stock %.0f, tiles %d, worked %d"),
					Turn, *C->Name, G.Worn, G.Stored, G.Carried, Ranked, RankedWearing, CraftOpen, CraftBusy, CraftLocked, CraftNoPlace, LuxKinds, Strategic, StrategicTiles, StrategicWorked);
				// 星位图（L9c 增强挂星）：三片星河各点亮几颗、挂在星上的增强拿到没有（只问效果，不认星名），模型 --boost 拿来校点亮的回合
				const FProgressTreeSet& Trees = World.GetTrees();
				const FModifierTarget CivT = FModifierTarget::OfCiv(Civ);
				UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s stars: technology %d, civic %d, extraordinary %d | boosts: condense turns %+.0f, condense pieces %+.0f, fallen leaf pieces %+.0f"),
					Turn, *C->Name, C->Progress.CountResearched(EProgressTree::Technology, Trees), C->Progress.CountResearched(EProgressTree::Civic, Trees), C->Progress.CountResearched(EProgressTree::Extraordinary, Trees),
					XWModifiers::Get(World, CivT, TEXT("CondenseTurns")).Flat, XWModifiers::Get(World, CivT, TEXT("CondensePieces")).Flat, XWModifiers::Get(World, CivT, TEXT("FallenLeafPieces")).Flat);
			}
		}
		// 持有的账按产出与原因的合计（第一版落地 L9c-E4，数值模型读）：从开局起的累计，进（落到持有者手里）、出（从持有者手里走）；
		// 同一笔转账在给的人记出、收的人记进，所以「进 − 出」是这一原因凭空生出（正）或消掉（负）的量
		{
			TMap<FString, TPair<double, double>> Sum;
			auto Key = [](EYieldType Y, FName Reason) { return FString::Printf(TEXT("%s/%s"), GetYieldId(Y), Reason.IsNone() ? TEXT("-") : *Reason.ToString()); };
			for (const FLedgerYearSum& S : World.Holdings.Sums)
			{
				TPair<double, double>& V = Sum.FindOrAdd(Key(S.Yield, S.Reason));
				V.Key += S.In;
				V.Value += S.Out;
			}
			XWHoldings::ForEachEntry(World, [&Sum, &Key](const FLedgerEntry& E)
			{
				TPair<double, double>& V = Sum.FindOrAdd(Key(E.Yield, E.Reason));
				if (E.To.IsSet() && E.To.Kind != EHolderKind::World) { V.Key += E.Amount; }
				if (E.From.IsSet() && E.From.Kind != EHolderKind::World) { V.Value += E.Amount; }
			});
			Sum.KeySort([](const FString& A, const FString& B) { return A < B; });
			FString Text;
			for (const TPair<FString, TPair<double, double>>& V : Sum)
			{
				Text += FString::Printf(TEXT("%s%s in=%.1f out=%.1f"), Text.IsEmpty() ? TEXT("") : TEXT(" | "), *V.Key, V.Value.Key, V.Value.Value);
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Ledger] turn %d %s"), Turn, *Text);
		}
		// 关系网络盘点（第一版落地 L9c-3a 诊断）：每种数值关系 条数 / 平均 / ≥ 40 / ≥ 60 / 和上一次快照比平均涨落；身份（标签）只数条数
		{
			struct FKindStat { int32 N = 0; double Sum = 0.0; int32 Over40 = 0; int32 Over60 = 0; };
			TMap<FName, FKindStat> Values;
			TMap<FName, int32> Labels;
			for (const TPair<FNetNode, FRelationBook>& Book : World.Network.Books)
			{
				for (const FRelationTie& Tie : Book.Value.Ties)
				{
					for (const FRelationValue& V : Tie.Values)
					{
						FKindStat& S = Values.FindOrAdd(V.Kind);
						++S.N;
						S.Sum += V.Value;
						S.Over40 += V.Value >= 40.0f ? 1 : 0;
						S.Over60 += V.Value >= 60.0f ? 1 : 0;
					}
					for (FName L : Tie.Labels) { ++Labels.FindOrAdd(L); }
				}
			}
			static TMap<FName, double> LastAvg;   // 上一次快照的平均（只给诊断看，不进存档）
			Values.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
			Labels.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
			FString ValueText, LabelText;
			for (const TPair<FName, FKindStat>& V : Values)
			{
				const double Avg = V.Value.N > 0 ? V.Value.Sum / V.Value.N : 0.0;
				const double* Prev = LastAvg.Find(V.Key);
				ValueText += FString::Printf(TEXT("%s%s n=%d avg=%.1f >=40:%d >=60:%d d=%+.1f"), ValueText.IsEmpty() ? TEXT("") : TEXT(" | "), *V.Key.ToString(), V.Value.N, Avg, V.Value.Over40, V.Value.Over60, Prev ? Avg - *Prev : 0.0);
				LastAvg.Add(V.Key, Avg);
			}
			for (const TPair<FName, int32>& L : Labels) { LabelText += FString::Printf(TEXT("%s%s %d"), LabelText.IsEmpty() ? TEXT("") : TEXT(", "), *L.Key.ToString(), L.Value); }
			UE_LOG(LogTemp, Display, TEXT("[XW.Net] turn %d values: %s"), Turn, *ValueText);
			UE_LOG(LogTemp, Display, TEXT("[XW.Net] turn %d labels: %s"), Turn, *LabelText);
		}
		// 个人目标的分布（L8c4）：有国籍的成年人各定了哪种
		TMap<FName, int32> Goals;
		World.GetEntities().ForEachPerson([&World, &Goals](FPersonHandle H, const FPerson& P)
		{
			if (P.IsMonster() || !P.Civilization.IsSet()) { return; }
			++Goals.FindOrAdd(XWAIDecisions::GetGoal(World, H));
		});
		Goals.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		FString GoalText;
		for (const TPair<FName, int32>& G : Goals) { GoalText += FString::Printf(TEXT("%s%s %d"), GoalText.IsEmpty() ? TEXT("") : TEXT(", "), G.Key.IsNone() ? TEXT("none") : *G.Key.ToString(), G.Value); }
		UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d personal goals: %s"), Turn, *GoalText);
		// 外交态度与关系值（L8c5）：别国的王对认识的国各定了哪种，关系值（我对他）最低、平均、最高
		{
			static const TCHAR* const Names[] = { TEXT("Neutral"), TEXT("Friendly"), TEXT("Guarded"), TEXT("Hostile"), TEXT("Afraid") };
			int32 Count[(int32)EAIApproach::Num] = {};
			float Lo = BIG_NUMBER, Hi = -BIG_NUMBER, Sum = 0.0f;
			int32 Pairs = 0, Wars = 0;
			TArray<FCivilizationHandle> AllCivs;
			World.GetEntities().GetAllCivilizations(AllCivs);
			for (FCivilizationHandle A : AllCivs)
			{
				if (World.IsPlayerControlled(A) || !World.GetRulerOf(A).IsSet()) { continue; }
				TArray<FCivilizationHandle> Known;
				XWDiplomacy::GetKnownCivilizations(World, A, Known);
				for (FCivilizationHandle B : Known)
				{
					++Count[(int32)XWAIDecisions::GetApproach(World, A, B)];
					const float O = XWDiplomacy::GetOpinion(World, A, B);
					Lo = FMath::Min(Lo, O); Hi = FMath::Max(Hi, O); Sum += O; ++Pairs;
					if (XWRelations::IsAtWar(World.GetEntities(), A, B)) { ++Wars; }
				}
			}
			FString Text;
			for (int32 I = 0; I < (int32)EAIApproach::Num; ++I) { Text += FString::Printf(TEXT("%s%s %d"), I ? TEXT(", ") : TEXT(""), Names[I], Count[I]); }
			UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d approaches: %s | opinion min %.0f avg %.0f max %.0f over %d pairs | at war %d"), Turn, *Text, Pairs ? Lo : 0.0f, Pairs ? Sum / Pairs : 0.0f, Pairs ? Hi : 0.0f, Pairs, Wars);
			// 逐对外交（L9c 相遇与打仗，model_war.py 校准用）：关系值的记账合计与现状各项、两个王之间的仇、实力比、态度、三档关系
			for (FCivilizationHandle A : AllCivs)
			{
				const FCivilization* CA = World.GetEntities().FindCivilization(A);
				if (!CA || World.IsPlayerControlled(A) || !World.GetRulerOf(A).IsSet()) { continue; }
				TArray<FCivilizationHandle> Known;
				XWDiplomacy::GetKnownCivilizations(World, A, Known);
				for (FCivilizationHandle B : Known)
				{
					const FCivilization* CB = World.GetEntities().FindCivilization(B);
					if (!CB) { continue; }
					const FOpinionBreakdown O = XWDiplomacy::ComputeOpinion(World, A, B);
					float Records = 0.0f;
					for (int32 I = 0; I < (int32)EOpinionSource::AtWar; ++I) { Records += O.Contributions[I]; }
					auto C = [&O](EOpinionSource S) { return O.Contributions[(int32)S]; };
					const FPersonHandle KA = World.GetRulerOf(A), KB = World.GetRulerOf(B);
					const float Grudge = KA.IsSet() && KB.IsSet() ? XWBonds::GetGrudge(World, KA, KB) : 0.0f;
					const float Ratio = XWPacts::GetPower(World, A) / FMath::Max(1.0f, XWPacts::GetPower(World, B));
					UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d pair %s > %s: opinion %.0f | records %.0f (traded %.0f) | border %.0f | god %.0f | routes %.0f | delegation %.0f | war %.0f | friction %.1f | grudge %.0f | power %.2f | %s | %s"),
						Turn, *CA->Name, *CB->Name, O.Total, Records, C(EOpinionSource::TradedWithUs), C(EOpinionSource::BorderTension), C(EOpinionSource::GodFeud), C(EOpinionSource::TradeRoutes),
						C(EOpinionSource::Delegation), C(EOpinionSource::AtWar), C(EOpinionSource::FaithFriction), Grudge, Ratio, Names[(int32)XWAIDecisions::GetApproach(World, A, B)],
						GetDiplomaticStateName(XWRelations::GetState(World.GetEntities(), A, B)));
				}
			}
			// 王的精力（L9c 派遣树 P5，精力模型 Scripts/econ/model_energy.py 读）：序列、四维、四类上限，这 50 回合每回合平均用了几点、几回合用满
			for (FCivilizationHandle A : AllCivs)
			{
				const FCivilization* CA = World.GetEntities().FindCivilization(A);
				const FPersonHandle King = World.IsPlayerControlled(A) ? World.GetProtagonist() : World.GetRulerOf(A);
				const FPerson* KP = World.GetEntities().FindPerson(King);
				const XWAuthority::FEnergyDiag D = XWAuthority::TakeEnergyDiag(A);
				if (!CA || !KP || D.Turns <= 0) { continue; }
				auto Cap = [&](EEnergyKind K) { return XWAuthority::GetMaxOf(World, King, K); };
				auto Avg = [&](EEnergyKind K) { return (float)D.Spent[(int32)K] / D.Turns; };
				auto Full = [&](EEnergyKind K) { return D.Full[(int32)K]; };
				UE_LOG(LogTemp, Display, TEXT("[XW.Energy] turn %d %s king rank %s | str %.0f end %.0f int %.0f agi %.0f | cap %d %d %d %d | used %.2f %.2f %.2f %.2f | full %d %d %d %d of %d"),
					Turn, *CA->Name, GetSequenceRankId(KP->Rank), KP->GetEffectiveAttribute(EAttribute::Strength), KP->GetEffectiveAttribute(EAttribute::Endurance), KP->GetEffectiveAttribute(EAttribute::Intelligence), KP->GetEffectiveAttribute(EAttribute::Agility),
					Cap(EEnergyKind::Admin), Cap(EEnergyKind::Diplomacy), Cap(EEnergyKind::Military), Cap(EEnergyKind::Divine),
					Avg(EEnergyKind::Admin), Avg(EEnergyKind::Diplomacy), Avg(EEnergyKind::Military), Avg(EEnergyKind::Divine),
					Full(EEnergyKind::Admin), Full(EEnergyKind::Diplomacy), Full(EEnergyKind::Military), Full(EEnergyKind::Divine), D.Turns);
			}
			// 厌战底数与对王的人数（L9c 相遇与打仗）：厌战 = 本国活着的人悲痛 + 绝望的平均；对王尊敬 / 恐惧 / 信任到线的有几个人（神谕「被膜拜」「恐惧」读的就是这个）
			const FOracleParams& OP = XWParams::Get<FOracleParams>();
			for (FCivilizationHandle A : AllCivs)
			{
				const FCivilization* CA = World.GetEntities().FindCivilization(A);
				if (!CA || CA->People.Num() == 0) { continue; }
				float Grief = 0.0f, Despair = 0.0f;
				int32 Living = 0, AtWar = 0;
				for (FPersonHandle H : CA->People)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || P->IsMonster()) { continue; }
					Grief += XWNetwork::Get(World, FNetNode::Of(H), TEXT("Grief"), FNetNode::MakeSelf());
					Despair += XWNetwork::Get(World, FNetNode::Of(H), TEXT("Despair"), FNetNode::MakeSelf());
					++Living;
				}
				for (FCivilizationHandle B : AllCivs) { if (B != A && XWRelations::IsAtWar(World.GetEntities(), A, B)) { ++AtWar; } }
				int32 Respect = 0, Fear = 0, Trust = 0;
				const FPersonHandle King = World.GetRulerOf(A);
				if (King.IsSet())
				{
					auto Toward = [&World, King](const TCHAR* Kind, float Line)
					{
						TArray<FNetNode> Subjects;
						XWNetwork::FindSubjectsToward(World, FNetNode::Of(King), Kind, Subjects);
						int32 N = 0;
						for (const FNetNode& S : Subjects) { if (XWNetwork::Get(World, S, Kind, FNetNode::Of(King)) >= Line) { ++N; } }
						return N;
					};
					Respect = Toward(TEXT("Respect"), OP.WorshipLine);
					Fear = Toward(TEXT("Fear"), OP.DreadLine);
					Trust = Toward(TEXT("Trust"), 40.0f);
				}
				UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d %s weariness %.1f (grief %.1f, despair %.1f) | at war %d | toward king: respect>=%.0f %d, fear>=%.0f %d, trust>=40 %d | people %d"),
					Turn, *CA->Name, Living ? (Grief + Despair) / Living : 0.0f, Living ? Grief / Living : 0.0f, Living ? Despair / Living : 0.0f, AtWar,
					OP.WorshipLine, Respect, OP.DreadLine, Fear, Trust, Living);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Econ] turn %d world: people %d (stateless %d) | monsters %d | nests %d | relation books %d, ties %d | era %s"),
			Turn, Alive, Stateless, Monsters, World.MonsterNests.Num(), World.Network.Books.Num(), Ties, GetEraId(World.Era.Current));
		// 理性的去处（Q-131）：池余额、活人的理性容量（平均、不到信徒门槛 100 的人数）、各神吸收的、道具凝固的
		{
			double PeopleReason = 0.0;
			int32 Low = 0, Counted = 0;
			World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
			{
				if (P.IsMonster()) { return; }
				PeopleReason += P.ReasonCapacity;
				++Counted;
				Low += P.ReasonCapacity < 100.0f ? 1 : 0;
			});
			double ItemReason = 0.0;
			XWItems::ForEach(World, [&ItemReason](FItemHandle, const FItemInstance& It) { ItemReason += It.StoredReason; });
			FString GodText;
			double GodReason = 0.0;
			World.GetGods().ForEachGod([&](FGodHandle, const FGod& G)
			{
				if (G.bIsPlayerGod) { return; }
				GodReason += G.Reason;
				if (G.Reason >= 1.0f) { GodText += FString::Printf(TEXT("%s%s %.0f%s"), GodText.IsEmpty() ? TEXT("") : TEXT(", "), *G.Name, G.Reason, G.State == EGodState::Elder ? TEXT(" elder") : TEXT("")); }
			});
			const FReasonPool& Pool = World.GetReasonPool();
			UE_LOG(LogTemp, Display, TEXT("[XW.Reason] turn %d pool %.0f of %.0f | people %.0f (n %d, avg %.0f, under 100: %d) | gods %.0f (%s) | items %.0f"),
				Turn, Pool.GetAvailable(), Pool.GetTotalReason(), PeopleReason, Counted, Counted ? PeopleReason / Counted : 0.0, Low, GodReason, GodText.IsEmpty() ? TEXT("none") : *GodText, ItemReason);
		}
	}

	// --- 覆盖表 -----------------------------------------------------------------

	/** 一类的清单：csv:<文件>（Id 栏）或 enum:WorldEvent / Command / Chronicle / Rank */
	void CatalogIds(const FString& Catalog, TArray<FName>& Out)
	{
		Out.Reset();
		if (Catalog.StartsWith(TEXT("csv:")))
		{
			FXWCsvTable T;
			TArray<FString> Errors;
			if (!XWData::LoadCsv(Catalog.Mid(4), { TEXT("Id") }, T, Errors)) { return; }
			const int32 Col = T.FindColumn(TEXT("Id"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row) { const FString& Id = T.Get(Row, Col); if (!Id.IsEmpty()) { Out.AddUnique(FName(*Id)); } }
		}
		else if (Catalog == TEXT("enum:WorldEvent")) { for (int32 I = 0; I < (int32)EWorldEventKind::Num; ++I) { Out.Add(FName(GetWorldEventKindId((EWorldEventKind)I))); } }
		else if (Catalog == TEXT("enum:Command")) { for (int32 I = 0; I < (int32)ECommandVerb::Num; ++I) { Out.Add(FName(GetCommandVerbId((ECommandVerb)I))); } }
		else if (Catalog == TEXT("enum:Chronicle")) { for (int32 I = 0; I < (int32)EChronicleKind::Num; ++I) { Out.Add(FName(GetChronicleKindId((EChronicleKind)I))); } }
		else if (Catalog.StartsWith(TEXT("list:")))   // 直接列（| 隔开；L9c 神谕过期的 OracleCiv）
		{
			TArray<FString> Parts;
			Catalog.Mid(5).ParseIntoArray(Parts, TEXT("|"));
			for (FString& P : Parts) { P.TrimStartAndEndInline(); if (!P.IsEmpty()) { Out.AddUnique(FName(*P)); } }
		}
		else if (Catalog == TEXT("enum:Rank")) { for (int32 I = 1; I < (int32)ESequenceRank::Num; ++I) { Out.Add(FName(GetSequenceRankId((ESequenceRank)I))); } }
	}

	/** 跑完才数的：指令日志里成功的指令、编年史的每一条 */
	void CountRecords(const FXWWorld& World)
	{
		for (const FCommandLogEntry& E : World.CommandLog)
		{
			if (!E.Result.bOk || E.Verb == ECommandVerb::Num) { continue; }
			const FPerson* P = World.GetEntities().FindPerson(E.Issuer);
			XWDiag::Count(TEXT("Command"), FName(GetCommandVerbId(E.Verb)), P && P->Civilization.IsSet() ? P->Civilization.Index : INDEX_NONE);
		}
		for (const FChronicleEntry& E : World.GetChronicle().GetEntries())
		{
			XWDiag::Count(TEXT("Chronicle"), FName(GetChronicleKindId(E.Kind)), E.Civ.IsSet() ? E.Civ.Index : INDEX_NONE);
		}
	}

	FString ByCivText(const FXWWorld& World, const XWDiag::FCount& C)
	{
		TArray<TPair<int32, int32>> List;
		for (const TPair<int32, int32>& P : C.ByCiv) { List.Emplace(P.Key, P.Value); }
		List.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key < B.Key; });
		FString Out;
		for (const TPair<int32, int32>& P : List) { Out += FString::Printf(TEXT("%s%s %d"), Out.IsEmpty() ? TEXT("") : TEXT(", "), *CivName(World, P.Key), P.Value); }
		return Out;
	}

	void PrintCoverage(const FXWWorld& World)
	{
		FXWCsvTable T;
		TArray<FString> Errors;
		if (!XWData::LoadCsv(TEXT("AI/Coverage.csv"), { TEXT("Category"), TEXT("Id"), TEXT("Catalog"), TEXT("Core"), TEXT("Min"), TEXT("MaxShare") }, T, Errors))
		{
			XWData::LogErrors(TEXT("Coverage"), Errors);
			return;
		}
		const TMap<FName, TMap<FName, XWDiag::FCount>>& Counts = XWDiag::GetCounts();
		const int32 CCat = T.FindColumn(TEXT("Category")), CId = T.FindColumn(TEXT("Id")), CCatalog = T.FindColumn(TEXT("Catalog")), CCore = T.FindColumn(TEXT("Core")),
			CMin = T.FindColumn(TEXT("Min")), CShare = T.FindColumn(TEXT("MaxShare")), CNote = T.FindColumn(TEXT("Note")), CScope = T.FindColumn(TEXT("Scope"));
		int32 Items = 0, Happened = 0, CoreBelow = 0, OverShare = 0;
		// Scope = Player（只给玩家）/ Model（只由大模型定）/ Later（不在第一版）/ Via:<同类的另一项>（别国走那一条，L8c8）的项不算「没发生」，也不进总数（用户定 L8c2 前 1 甲）
		TSet<FString> Excluded;
		TArray<FString> ExcludedList;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Scope = T.Get(Row, CScope);
			if (((Scope == TEXT("Player") && !World.bAutopilot) || Scope == TEXT("Later") || Scope == TEXT("Model") || Scope.StartsWith(TEXT("Via:"))) && T.Get(Row, CId) != TEXT("*"))   // 托管长跑（L8c5b）里 Player 项也算；Via:<Id> = 别国走另一条路（L8c8）
			{
				Excluded.Add(T.Get(Row, CCat) + TEXT(".") + T.Get(Row, CId));
				ExcludedList.Add(FString::Printf(TEXT("%s.%s (%s)"), *T.Get(Row, CCat), *T.Get(Row, CId), *Scope));
			}
		}
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName Category(*T.Get(Row, CCat));
			const FString Id = T.Get(Row, CId);
			const int32 Min = FCString::Atoi(*T.Get(Row, CMin));
			const float MaxShare = FCString::Atof(*T.Get(Row, CShare));
			const bool bCore = T.Get(Row, CCore) == TEXT("Yes");
			const TMap<FName, XWDiag::FCount>* Got = Counts.Find(Category);
			if (Excluded.Contains(Category.ToString() + TEXT(".") + Id)) { continue; }
			if (Id != TEXT("*"))   // 单独一项：核心玩法的下限
			{
				const XWDiag::FCount* C = Got ? Got->Find(FName(*Id)) : nullptr;
				const int32 N = C ? C->Total : 0;
				const bool bBelow = N < Min;
				CoreBelow += bBelow && bCore ? 1 : 0;
				UE_LOG(LogTemp, Display, TEXT("[XW.Coverage] %s %s.%s: %d (min %d)%s | %s"), bCore ? TEXT("core") : TEXT("item"), *Category.ToString(), *Id, N, Min,
					bBelow ? TEXT(" BELOW") : TEXT(""), C ? *ByCivText(World, *C) : TEXT("-"));
				continue;
			}
			TArray<FName> Ids;
			CatalogIds(T.Get(Row, CCatalog), Ids);
			Ids.RemoveAll([&Excluded, &Category](const FName& I) { return Excluded.Contains(Category.ToString() + TEXT(".") + I.ToString()); });
			int32 Total = 0, Seen = 0;
			for (const FName& I : Ids) { if (const XWDiag::FCount* C = Got ? Got->Find(I) : nullptr) { Total += C->Total; ++Seen; } }
			Items += Ids.Num();
			Happened += Seen;
			UE_LOG(LogTemp, Display, TEXT("[XW.Coverage] %s (%s): %d / %d happened, %d times"), *Category.ToString(), *T.Get(Row, CNote), Seen, Ids.Num(), Total);
			TArray<TPair<FName, int32>> Hit;
			TArray<FString> Never;
			for (const FName& I : Ids)
			{
				const XWDiag::FCount* C = Got ? Got->Find(I) : nullptr;
				if (C) { Hit.Emplace(I, C->Total); }
				else { Never.Add(I.ToString()); }
			}
			Hit.Sort([](const TPair<FName, int32>& A, const TPair<FName, int32>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key.LexicalLess(B.Key); });
			for (const TPair<FName, int32>& H : Hit)
			{
				const float Share = Total > 0 ? 100.0f * H.Value / Total : 0.0f;
				const bool bOver = MaxShare > 0.0f && Share > MaxShare;
				OverShare += bOver ? 1 : 0;
				UE_LOG(LogTemp, Display, TEXT("[XW.Coverage]   %s %d (%.0f%%)%s | %s"), *H.Key.ToString(), H.Value, Share, bOver ? TEXT(" OVER") : TEXT(""), *ByCivText(World, Got->FindChecked(H.Key)));
			}
			for (int32 I = 0; I < Never.Num(); I += 12)
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.Coverage]   never: %s"), *FString::Join(TArray<FString>(Never.GetData() + I, FMath::Min(12, Never.Num() - I)), TEXT(", ")));
			}
		}
		for (int32 I = 0; I < ExcludedList.Num(); I += 8)
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.Coverage] not counted: %s"), *FString::Join(TArray<FString>(ExcludedList.GetData() + I, FMath::Min(8, ExcludedList.Num() - I)), TEXT(", ")));
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Coverage] total: %d / %d items happened | core below min %d | over share %d | not counted (player only / model only / later) %d"), Happened, Items, CoreBelow, OverShare, ExcludedList.Num());
	}

	// --- 分叉量尺 ---------------------------------------------------------------

	void PrintBranches(const FXWWorld& World)
	{
		static const TCHAR* Categories[] = { TEXT("Command"), TEXT("EdictIssued"), TEXT("ErrandStarted"), TEXT("PolicyEnacted"), TEXT("WorldEvent"), TEXT("Chronicle") };
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		TArray<TMap<FString, float>> Vectors;
		TArray<FString> Names;
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			if (!C) { continue; }
			TMap<FString, float> V;
			for (const TCHAR* Cat : Categories)
			{
				if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Cat))
				{
					for (const TPair<FName, XWDiag::FCount>& P : *Got)
					{
						if (const int32* N = P.Value.ByCiv.Find(Civ.Index)) { V.Add(FString(Cat) + TEXT(".") + P.Key.ToString(), FMath::Loge(1.0f + (float)*N)); }   // 取对数：怪物攻击这种高频事件不主导相似度
					}
				}
			}
			FString Regimes;
			for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)
			{
				Regimes += FString::Printf(TEXT("%s%s %s"), Regimes.IsEmpty() ? TEXT("") : TEXT(", "), GetRegimeKindId((ERegimeKind)K), *C->Regimes.Current[K].ToString());
			}
			FString Policies;
			if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(TEXT("PolicyEnacted")))
			{
				for (const TPair<FName, XWDiag::FCount>& P : *Got) { if (P.Value.ByCiv.Contains(Civ.Index)) { Policies += (Policies.IsEmpty() ? FString() : FString(TEXT(" "))) + P.Key.ToString(); } }
			}
			int32 Total = 0;
			for (const TCHAR* Cat : Categories) { if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Cat)) { for (const TPair<FName, XWDiag::FCount>& P : *Got) { Total += P.Value.ByCiv.FindRef(Civ.Index); } } }
			UE_LOG(LogTemp, Display, TEXT("[XW.Branch] %s: %s | doctrine %s | policies %s | %d kinds of things done, %d times"),
				*C->Name, *Regimes, *XWChurch::GetStateDoctrine(World, Civ).ToString(), Policies.IsEmpty() ? TEXT("none") : *Policies, V.Num(), Total);
			Vectors.Add(MoveTemp(V));
			Names.Add(C->Name);
		}
		// 两两比做过的事的分布（各项次数取对数后的余弦相似度）；> 0.8 的标出来
		for (int32 A = 0; A < Vectors.Num(); ++A)
		{
			for (int32 B = A + 1; B < Vectors.Num(); ++B)
			{
				double Dot = 0.0, NA = 0.0, NB = 0.0;
				for (const TPair<FString, float>& P : Vectors[A]) { NA += P.Value * P.Value; if (const float* Q = Vectors[B].Find(P.Key)) { Dot += P.Value * *Q; } }
				for (const TPair<FString, float>& P : Vectors[B]) { NB += P.Value * P.Value; }
				const double Sim = NA > 0.0 && NB > 0.0 ? Dot / FMath::Sqrt(NA * NB) : 0.0;
				UE_LOG(LogTemp, Display, TEXT("[XW.Branch] %s ~ %s: %.2f%s"), *Names[A], *Names[B], Sim, Sim > 0.8 ? TEXT(" TOO ALIKE") : TEXT(""));
			}
		}
	}
}

namespace XWSimStats
{

void Begin(const FXWWorld& World)
{
	XWDiag::SetOn(true);
}

void OnTurnEnd(const FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	if (Turn <= 0 || Turn % Interval != 0) { return; }
	XWDiag::DumpTimes(Turn, Interval);
	PrintEcon(World);
}

void PrintSummary(const FXWWorld& World)
{
	CountRecords(World);
	PrintCoverage(World);
	PrintBranches(World);
	// 决策框架（L8c3）：每个决策点、每种做法被挑了几次
	if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(TEXT("AIDecision")))
	{
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogTemp, Display, TEXT("[XW.AI] %s %d"), *K.ToString(), Got->FindChecked(K).Total); }
	}
	// 规则兜底的王（L8c5）：挑中了没下成的敕令（敕令.原因）、朱批（事由.朱批）
	for (const TCHAR* Category : { TEXT("OracleDone"), TEXT("OracleFailed"), TEXT("OracleWar"), TEXT("OracleGaze") })   // 神谕逐条（L9c 神谕过期 O1）：办成用了几回合、没办成做到几成与派没派人
	{
		const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Category);
		if (!Got) { continue; }
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogTemp, Display, TEXT("[XW.Oracle] %s %s %d"), Category, *K.ToString(), Got->FindChecked(K).Total); }
	}
	for (const TCHAR* Category : { TEXT("AIEdictFailed"), TEXT("AIRescript"), TEXT("SendEdict"), TEXT("ExploreInitiative") })   // L8c6：差遣外派、探索主动找
	{
		const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Category);
		if (!Got) { continue; }
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogTemp, Display, TEXT("[XW.AI] %s %s %d"), Category, *K.ToString(), Got->FindChecked(K).Total); }
	}
	XWDiag::SetOn(false);
}

} // namespace XWSimStats
