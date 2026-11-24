// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SimStats.h"
#include "World/Gaze.h"

#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Entity/SequenceTable.h"
#include "World/Chronicle.h"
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
#include "World/Regime.h"
#include "World/Sequence.h"
#include "World/Stances.h"
#include "Entity/GodRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/BuildingTypes.h"
#include "World/RegimeTypes.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"
#include "World/Modifiers.h"
#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"
#include "World/Wonders.h"
#include "World/YieldTypes.h"
#include "Core/XWLog.h"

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
		if (E.Kind == EWorldEventKind::Promoted) { XWDiag::Count(TEXT("PromotedTo"), FName(GetSequenceRankId(static_cast<ESequenceRank>(E.Count))), Civ); }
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

	// 交易：供需系数（条数、最低、最高、平均）、图纸抄本（库里 / 身上）、图纸（全部 / 抄本得来的 / 解开的）、挂着的拍品与出价、开过几场
	void PrintEconTrade(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
	{
		float FMin = 1.0f, FMax = 1.0f, FSum = 0.0f;
		for (const FCommerceFactor& F : World.Commerce.Factors) { FMin = FMath::Min(FMin, F.Value); FMax = FMath::Max(FMax, F.Value); FSum += F.Value; }
		int32 CopiesStored = 0, CopiesHeld = 0;
		XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
		{
			if (It.DefId != XWSkillResearch::CopyResultId) { return; }
			if (It.Where.Place == EItemPlace::City) { ++CopiesStored; } else if (It.Where.Place == EItemPlace::Held) { ++CopiesHeld; }
		});
		int32 Prints = 0, FromCopy = 0;
		TArray<FCivilizationHandle> AllCivs;
		World.GetEntities().GetAllCivilizations(AllCivs);
		for (FCivilizationHandle H : AllCivs)
		{
			if (const FCivilization* C = World.GetEntities().FindCivilization(H))
			{
				for (const FSkillBlueprint& B : C->SkillBlueprints) { ++Prints; FromCopy += B.bFromCopy ? 1 : 0; }
			}
		}
		const int32 NF = World.Commerce.Factors.Num();
		// 个人的钱：活人的金币合计、中位数、≥ 100 的人数；在岗专家；寄卖；个人身上的奇珍份数
		TArray<float> Purses;
		World.GetEntities().ForEachPerson([&World, &Purses](FPersonHandle H, const FPerson& P)
		{
			if (!P.IsMonster()) { Purses.Add(XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold)); }
		});
		Purses.Sort();
		float PurseSum = 0.0f;
		int32 Rich = 0, Purse40 = 0, Purse80 = 0;   // ≥ 40、≥ 80：个人出钱打造的门槛（装备价、装备价 × 2）
		for (float G : Purses) { PurseSum += G; Rich += G >= 100.0f ? 1 : 0; Purse40 += G >= 40.0f ? 1 : 0; Purse80 += G >= 80.0f ? 1 : 0; }
		int32 Specialists = 0;
		{
			TArray<FCityHandle> AllCities;
			World.GetCities().GetAllCities(AllCities);
			for (FCityHandle C : AllCities)
			{
				TArray<FDistrictHandle> Ds;
				World.GetDistricts().GetDistrictsOf(C, Ds);
				for (FDistrictHandle D : Ds) { if (const FDistrict* Dist = World.GetDistricts().Find(D)) { Specialists += Dist->Workers.Num(); } }
			}
		}
		int32 OwnLux = 0;
		for (const FPersonalLuxury& L : XWHoldings::GetAllOwnLuxuries(World)) { OwnLux += L.Units; }
		{   // 武器擅长（武器分四类）：每人最擅长那类武器的档、穿着装备的件数与合身（≥ A）的件数、寄卖着的装备
			int32 People = 0, Best[4] = {}, Worn = 0, Fit = 0, ConsignedGear = 0;
			World.GetEntities().ForEachPerson([&World, &People, &Best, &Worn, &Fit](FPersonHandle H, const FPerson& P)
			{
				if (P.IsMonster()) { return; }
				++People;
				const EGearClass C = XWAptitude::GetBestWeaponClass(World, H);
				if (C < EGearClass::Num) { ++Best[FMath::Clamp(static_cast<int32>(XWAptitude::GetGrade(World, H, C)), 0, 3)]; }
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
			{   // 按人的晋升信心：每人每一阶第一次判定有没有信心；有信心卡着的，结束的按原因、卡了几年，还卡着的几人、几年
				const XWRules::FConfidenceDiag D = XWRules::GetConfidenceDiag(World);
				const int32 Ended = D.Promoted + D.GaveUp + D.Died;
				UE_LOG(LogXWCore, Display, TEXT("[XW.Confidence] turn %d judged confident %d unsure %d | ended %d promoted %d gave up %d died %d years %.1f | still holding %d years %.1f | by rank (mortal believer priest higher) confident %d %d %d %d unsure %d %d %d %d"),
					Turn, D.Confident, D.Unsure, Ended, D.Promoted, D.GaveUp, D.Died, D.EndedYears, D.Open, D.OpenYears,
					D.ConfidentByRank[0], D.ConfidentByRank[1], D.ConfidentByRank[2], D.ConfidentByRank[3], D.UnsureByRank[0], D.UnsureByRank[1], D.UnsureByRank[2], D.UnsureByRank[3]);
			}
			UE_LOG(LogXWCore, Display, TEXT("[XW.Gear] turn %d people %d | best weapon S %d A %d B %d C %d | worn %d fit %d | consigned gear %d"),
				Turn, People, Best[0], Best[1], Best[2], Best[3], Worn, Fit, ConsignedGear);
		}
		// 每年年头交回安抚物：开局到现在，留在身上的（马上能升 / 有信心）、没信心挂出去的、用不上挂出去的，各几件
		const TMap<FName, XWDiag::FCount>* Returned = XWDiag::GetCounts().Find(TEXT("AppeasementReturn"));
		auto ReturnCount = [Returned](const TCHAR* Id) { const XWDiag::FCount* C = Returned ? Returned->Find(FName(Id)) : nullptr; return C ? C->Total : 0; };
		UE_LOG(LogXWCore, Display, TEXT("[XW.Trade] turn %d factors n=%d min=%.2f max=%.2f avg=%.2f | copies stored %d held %d | blueprints %d from copy %d | lots %d bids %d | auctions %d | purses sum %.0f median %.1f rich %d of %d | specialists %d | consigned %d | own luxury %d | appeasement kept ready %d confident %d consigned unsure %d other %d | purses >= 40 %d >= 80 %d"),
			Turn, NF, FMin, FMax, NF > 0 ? FSum / NF : 1.0f, CopiesStored, CopiesHeld, Prints, FromCopy, World.Commerce.Lots.Num(), World.Commerce.Bids.Num(), World.Commerce.Held,
			PurseSum, Purses.Num() > 0 ? Purses[Purses.Num() / 2] : 0.0f, Rich, Purses.Num(), Specialists, World.Commerce.Consignments.Num(), OwnLux,
			ReturnCount(TEXT("KeptReady")), ReturnCount(TEXT("KeptConfident")), ReturnCount(TEXT("ConsignedUnsure")), ReturnCount(TEXT("Consigned")), Purse40, Purse80);
	}

	// 集市上挂着寄卖的：各国、挂在首都 / 别的城，安抚物按 普通 · 优秀 · 更高，另数装备。城库里的件见下面「安抚物在哪」
	void PrintEconConsigned(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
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
				++L.N[World.GetCities().GetCapitalOf(City->Civilization) == C.City ? 0 : 1][FMath::Min(static_cast<int32>(It->Tier), 2)];
			}
			else if (XWEquipment::Find(It->DefId)) { ++L.Gear; }
		}
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			if (!C) { continue; }
			const FListed L = ByCiv.FindRef(Civ);
			UE_LOG(LogXWCore, Display, TEXT("[XW.Market] turn %d %s consigned appeasements (common fine higher): capital %d %d %d | other cities %d %d %d | gear %d"),
				Turn, *C->Name, L.N[0][0], L.N[0][1], L.N[0][2], L.N[1][0], L.N[1][1], L.N[1][2], L.Gear);
		}
	}

	// 安抚物在哪、信徒的侍奉：各国首都库 / 别的城库 / 本国的人身上（普通 · 优秀 · 更高）；无国籍的人、怪物身上与地上另数；
	// 信徒：侍奉 0 · 1 ~ 4 · 5 ~ 9 · 满 10 回合各几人，圣地的专家位上有几个信徒 / 别的人
	void PrintEconAppeasements(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
	{
		struct FWhere { int32 N[3][3] = {}; };   // [首都 / 别的城 / 人身上][普通 / 优秀 / 更高]
		TMap<FCivilizationHandle, FWhere> ByCiv;
		int32 StatelessHeld = 0, MonsterHeld = 0, Ground = 0;
		XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
		{
			const FItemDef* Def = XWItems::FindDef(It.DefId);
			if (!Def || Def->Category != XWItems::GetAppeasementCategory()) { return; }
			const int32 T = FMath::Min(static_cast<int32>(It.Tier), 2);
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
					const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
					if (!Def || !Def->Tags.Contains(TEXT("Serve"))) { continue; }   // 祈祷殿、大圣堂
					for (FPersonHandle S : D->Workers)
					{
						const FPerson* P = World.GetEntities().FindPerson(S);
						++(P && P->Rank == ESequenceRank::Believer ? SlotBelievers : SlotOthers);
					}
				}
			}
			UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s appeasements where (common fine higher): capital %d %d %d | other cities %d %d %d | carried %d %d %d | believers %d served 0/1-4/5-9/10+: %d %d %d %d | holy-site specialists: believers %d, others %d"),
				Turn, *C->Name, W.N[0][0], W.N[0][1], W.N[0][2], W.N[1][0], W.N[1][1], W.N[1][2], W.N[2][0], W.N[2][1], W.N[2][2],
				Believers, Served[0], Served[1], Served[2], Served[3], SlotBelievers, SlotOthers);
		}
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d appeasements elsewhere: stateless people %d, monsters %d, ground or unclaimed %d"), Turn, StatelessHeld, MonsterHeld, Ground);
	}

	// 装备：各国穿着的、城库里的、带着的件数；信徒及以上几人、其中穿着至少一件的几人
	void PrintEconEquipment(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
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
			// 打造卡在哪：各城挂「打造」的检查结果（不带单子，过了区域与楼就报单子不对 = 能挂）；奇珍够打一件（2 份）的种数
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
			float Strategic = 0.0f;   // 战略资源存量合计（打造卡在战略资源时看是没矿还是没开）
			TArray<FName> StockKeys;   // 浮点累加：按名字排
			C->ResourceStockpile.GetKeys(StockKeys);
			StockKeys.Sort(FNameLexicalLess());
			for (const FName& Key : StockKeys)
			{
				const float Value = C->ResourceStockpile[Key];
				const FResourceDefinition* Def = XWResources::Find(Key);
				if (Def && Def->Class == EResourceClass::Luxury && Value >= 2.0f) { ++LuxKinds; }
				if (Def && Def->Class == EResourceClass::Strategic) { Strategic += Value; }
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
			UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s equipment: worn %d, stored %d, carried %d | ranked %d, ranked wearing %d | craft cities open %d, busy %d, locked %d, no smithy %d | luxury kinds >= 2: %d | strategic stock %.0f, tiles %d, worked %d"),
				Turn, *C->Name, G.Worn, G.Stored, G.Carried, Ranked, RankedWearing, CraftOpen, CraftBusy, CraftLocked, CraftNoPlace, LuxKinds, Strategic, StrategicTiles, StrategicWorked);
			// 星位图：两条树干各点亮几颗、挂在星上的增强拿到没有（只问效果，不认星名），模型 --boost 拿来校点亮的回合
			const FProgressTreeSet& Trees = World.GetTrees();
			UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s stars: technology %d, civic %d"),
				Turn, *C->Name, C->Progress.CountResearched(EProgressTree::Technology, Trees), C->Progress.CountResearched(EProgressTree::Civic, Trees));   // 招叶、落叶的增强挂在楼上
		}
	}

	// 持有的账按产出与原因的合计（数值模型读）：从开局起的累计，进（落到持有者手里）、出（从持有者手里走）；
	// 同一笔转账在给的人记出、收的人记进，所以「进 − 出」是这一原因凭空生出（正）或消掉（负）的量
	void PrintEconLedger(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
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
		UE_LOG(LogXWCore, Display, TEXT("[XW.Ledger] turn %d %s"), Turn, *Text);
	}

	// 关系网络盘点：每种数值关系 条数 / 平均 / ≥ 40 / ≥ 60 / 和上一次快照比平均涨落；身份（标签）只数条数
	void PrintEconNetwork(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
	{
		struct FKindStat { int32 N = 0; double Sum = 0.0; int32 Over40 = 0; int32 Over60 = 0; };
		TMap<FName, FKindStat> Values;
		TMap<FName, int32> Labels;
		TArray<FNetNode> BookKeys;   // 各种关系值浮点累加：按主体排
		World.Network.Books.GetKeys(BookKeys);
		BookKeys.Sort();
		for (const FNetNode& BookKey : BookKeys)
		{
			for (const FRelationTie& Tie : World.Network.Books[BookKey].Ties)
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
		struct FLastAvg { const FXWWorld* World = nullptr; int32 Turn = INDEX_NONE; TMap<FName, double> Avg; };
		static FLastAvg Last;   // 上一次快照的平均（只给诊断看，不进存档）；换了世界或回合倒退就清
		if (Last.World != &World || World.GetCurrentTurn() < Last.Turn) { Last.Avg.Reset(); }
		Last.World = &World;
		Last.Turn = World.GetCurrentTurn();
		TMap<FName, double>& LastAvg = Last.Avg;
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
		UE_LOG(LogXWCore, Display, TEXT("[XW.Net] turn %d values: %s"), Turn, *ValueText);
		UE_LOG(LogXWCore, Display, TEXT("[XW.Net] turn %d labels: %s"), Turn, *LabelText);
	}

	// 外交态度与关系值：别国的王对认识的国各定了哪种，关系值（我对他）最低、平均、最高
	void PrintEconDiplomacy(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
	{
		static const TCHAR* const Names[] = { TEXT("Neutral"), TEXT("Friendly"), TEXT("Guarded"), TEXT("Hostile"), TEXT("Afraid") };
		int32 Count[static_cast<int32>(EAIApproach::Num)] = {};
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
				++Count[static_cast<int32>(XWAIDecisions::GetApproach(World, A, B))];
				const float O = XWDiplomacy::GetOpinion(World, A, B);
				Lo = FMath::Min(Lo, O); Hi = FMath::Max(Hi, O); Sum += O; ++Pairs;
				if (XWRelations::IsAtWar(World.GetEntities(), A, B)) { ++Wars; }
			}
		}
		FString Text;
		for (int32 I = 0; I < static_cast<int32>(EAIApproach::Num); ++I) { Text += FString::Printf(TEXT("%s%s %d"), I ? TEXT(", ") : TEXT(""), Names[I], Count[I]); }
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d approaches: %s | opinion min %.0f avg %.0f max %.0f over %d pairs | at war %d"), Turn, *Text, Pairs ? Lo : 0.0f, Pairs ? Sum / Pairs : 0.0f, Pairs ? Hi : 0.0f, Pairs, Wars);
		// 逐对外交（model_war.py 校准用）：关系值的记账合计与现状各项、两个王之间的仇、实力比、态度、三档关系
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
				const float Records = O.Goodwill - O.Grievance;   // 恩 − 怨
				auto C = [&O](EOpinionSource S) { return O.Contributions[static_cast<int32>(S)]; };
				const FPersonHandle KA = World.GetRulerOf(A), KB = World.GetRulerOf(B);
				const float Grudge = KA.IsSet() && KB.IsSet() ? XWBonds::GetGrudge(World, KA, KB) : 0.0f;
				const float Ratio = XWPacts::GetPower(World, A) / FMath::Max(1.0f, XWPacts::GetPower(World, B));
				UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d pair %s > %s: opinion %.0f | records %.0f (goodwill %.0f) | border %.0f | god %.0f | routes %.0f | delegation %.0f | war %.0f | friction %.1f | grudge %.0f | power %.2f | %s | %s"),
					Turn, *CA->Name, *CB->Name, O.Total, Records, O.Goodwill, C(EOpinionSource::BorderTension), C(EOpinionSource::GodFeud), C(EOpinionSource::TradeRoutes),
					C(EOpinionSource::Delegation), C(EOpinionSource::AtWar), C(EOpinionSource::FaithFriction), Grudge, Ratio, Names[static_cast<int32>(XWAIDecisions::GetApproach(World, A, B))],
					GetDiplomaticStateName(XWRelations::GetState(World.GetEntities(), A, B)));
			}
		}
		// 厌战底数与对王的人数：厌战 = 本国活着的人悲痛 + 绝望的平均；对王尊敬 / 恐惧 / 信任到线的有几个人（神谕「被膜拜」「恐惧」读的就是这个）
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
				Respect = Toward(TEXT("Respect"), 60.0f);
				Fear = Toward(TEXT("Fear"), 40.0f);
				Trust = Toward(TEXT("Trust"), 40.0f);
			}
			UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s weariness %.1f (grief %.1f, despair %.1f) | at war %d | toward king: respect>=%.0f %d, fear>=%.0f %d, trust>=40 %d | people %d"),
				Turn, *CA->Name, Living ? (Grief + Despair) / Living : 0.0f, Living ? Grief / Living : 0.0f, Living ? Despair / Living : 0.0f, AtWar,
				60.0f, Respect, 40.0f, Fear, Trust, Living);
		}
	}

	// 理性的去处：池余额、活人的理性容量（平均、不到信徒门槛 100 的人数）、各神吸收的、道具凝固的
	void PrintEconReason(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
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
		UE_LOG(LogXWCore, Display, TEXT("[XW.Reason] turn %d pool %.0f of %.0f | people %.0f (n %d, avg %.0f, under 100: %d) | gods %.0f (%s) | items %.0f"),
			Turn, Pool.GetAvailable(), Pool.GetTotalReason(), PeopleReason, Counted, Counted ? PeopleReason / Counted : 0.0, Low, GodReason, GodText.IsEmpty() ? TEXT("none") : *GodText, ItemReason);
	}

	// 末日：古神、缠住、降临与落地、场外排队、正在打的神战、准神、屏障、结局
	void PrintEconEnding(const FXWWorld& World, int32 Turn, const TArray<FCivilizationHandle>& Civs)
	{
		int32 Elders = 0, Bound = 0, OldOnEarth = 0, OuterOnEarth = 0, OuterBeyond = 0, Fallen = 0;
		World.GetGods().ForEachGod([&](FGodHandle, const FGod& G)
		{
			if (G.bIsPlayerGod) { return; }
			if (G.State == EGodState::Fallen) { ++Fallen; return; }
			if (G.State == EGodState::Elder) { ++Elders; }
			if (G.Binding.IsSet()) { ++Bound; }
			if (G.Presence == EGodPresence::Earth) { ++(G.IsBeyondOuter() ? OuterOnEarth : OldOnEarth); }
			if (G.IsBeyondOuter() && G.Presence == EGodPresence::Beyond) { ++OuterBeyond; }
		});
		int32 Quasi = 0;
		World.GetEntities().ForEachPerson([&Quasi](FPersonHandle, const FPerson& P) { Quasi += P.Rank == ESequenceRank::QuasiGod ? 1 : 0; });
		UE_LOG(LogXWCore, Display, TEXT("[XW.End] turn %d barrier inner %s outer %s | quasi-gods %d | elders %d bound %d | on earth old %d outer %d | beyond %d (next turn %d, round %d) | fallen %d | god wars %d | ending %s"),
			Turn, World.YogBarrier.bActive ? TEXT("up") : TEXT("lifted"), World.YogBarrier.bOuterOpen ? TEXT("open") : TEXT("closed"), Quasi, Elders, Bound, OldOnEarth, OuterOnEarth,
			OuterBeyond, World.OuterArrivals.NextTurn, World.OuterArrivals.Round, Fallen, World.GodWars.Active.Num(), World.bGameOver ? *World.EndingCause.ToString() : TEXT("-"));
	}

	/** 一国晋升卡在哪、没主神的人信谁：打 [XW.Econ] promotion 与 no main god 两行 */
	void PrintEconPromotion(const FXWWorld& World, int32 Turn, FCivilizationHandle Civ, const FCivilization* C, const TArray<FCityHandle>& Cities, FCityHandle Capital)
	{
	// 晋升卡在哪：本国市民升下一阶（到天使为止；含主教 → 天使）不带安抚物问一遍 CanPromote，按结果数；另数神性、理性够不够门槛
	TMap<FString, int32> Blocks;
	int32 DivOk = 0, ReasonOk = 0, Asked = 0, CapOk = 0, Ready = 0;
	int32 Priests = 0, Seeking = 0, GazedOwn = 0;   // 司祭里求注视的、被主信的神注视过的
	struct { int32 N = 0, Own25 = 0, HolySite = 0; float OwnSum = 0.0f; int32 Best[4] = {}; } NoFaith;   // Best：本国的神 · 别国的神 · 外神 · 谁都不信
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		for (FPersonHandle P : City->Citizens)
		{
			const FPerson* Who = World.GetEntities().FindPerson(P);
			if (!Who || Who->Rank >= ESequenceRank::Angel) { continue; }
			if (Who->Rank == ESequenceRank::Priest)
			{
				++Priests;
				Seeking += XWAIDecisions::GetGoal(World, P) == TEXT("AimGaze") ? 1 : 0;
				GazedOwn += Who->MainGod.IsSet() && XWGaze::IsGazedBy(World, Who->MainGod, P) ? 1 : 0;
			}
			const ESequenceRank Next = static_cast<ESequenceRank>(static_cast<int32>(Who->Rank) + 1);
			++Asked;
			const float Thr = GetDivinityThreshold(Next);
			DivOk += Who->GetHeldDivinity() >= Thr ? 1 : 0;
			CapOk += Who->DivinityCap >= Thr ? 1 : 0;
			ReasonOk += Who->ReasonCapacity >= Thr ? 1 : 0;
			const EBreakthroughResult R = XWSequence::CanPromote(World, P, H, NAME_None, TArray<FItemHandle>());
			Ready += R == EBreakthroughResult::WrongAppeasementCount && Who->GetHeldDivinity() >= Thr && Who->ReasonCapacity >= Thr ? 1 : 0;   // 只差安抚物
			// 空手问时安抚物件数排在理性、神性之前：只差安抚物的才记安抚物，理性、神性不够的照实记（理性没算安抚物凝固的那一点）
			const EBreakthroughResult Shown = R != EBreakthroughResult::WrongAppeasementCount ? R
				: Who->ReasonCapacity < Thr ? EBreakthroughResult::NotEnoughReason
				: Who->GetHeldDivinity() < Thr ? EBreakthroughResult::NotEnoughDivinity : R;
			++Blocks.FindOrAdd(FString::Printf(TEXT("%s>%s %s"), GetSequenceRankId(Who->Rank), GetSequenceRankId(Next), GetBreakthroughResultName(Shown)));
			if (R == EBreakthroughResult::NoFaith)   // 卡在没有主信的神：对本国主神信多少、信得最多的是哪边的神、在不在圣地当专家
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
				NoFaith.HolySite += D.ContainsByPredicate([&World, P](FDistrictHandle DH) { const FDistrict* X = World.GetDistricts().Find(DH); const FBuildingDef* Def = X ? XWBuilding::Find(X->Building) : nullptr; return Def && Def->Tags.Contains(TEXT("Serve")) && X->Workers.Contains(P); }) ? 1 : 0;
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
			if (Def && Def->Category == XWItems::GetAppeasementCategory() && XWSequence::FitsPathway(C->Pathway, It->DefId)) { ++Fit[FMath::Clamp(static_cast<int32>(It->Tier), 0, 7)]; }
		}
	}
	UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s promotion: asked %d | divinity cap >= next %d, held >= next %d, reason >= next %d, ready except appeasements %d | capital appeasements fitting the pathway 0..2: %d %d %d | priests %d, seeking gaze %d, gazed by own god %d | %s"),
		Turn, *C->Name, Asked, CapOk, DivOk, ReasonOk, Ready, Fit[0], Fit[1], Fit[2], Priests, Seeking, GazedOwn, *BlockText);
	if (NoFaith.N > 0)
	{
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s no main god: %d | faith in own god avg %.1f, >= 25 %d | highest faith: own god %d, other civ's god %d, outer god %d, none %d | holy site specialists %d"),
			Turn, *C->Name, NoFaith.N, NoFaith.OwnSum / NoFaith.N, NoFaith.Own25, NoFaith.Best[0], NoFaith.Best[1], NoFaith.Best[2], NoFaith.Best[3], NoFaith.HolySite);
	}
	}

	/** 一国这一年的经济读数：城、人、产出、国库、序列、信仰，打一行 [XW.Econ] */
	void PrintEconCiv(const FXWWorld& World, int32 Turn, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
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
			Food += XWCityYields::ComputeCityYields(World, H).Get(EYieldType::Food);
			TArray<FDistrictHandle> D;
			World.GetDistricts().GetDistrictsOf(H, D);
			Districts += D.Num();
		}
		const FYields Y = XWCityYields::ComputeCivilizationYields(World, Civ);
		FString Yields;
		for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I)
		{
			Yields += FString::Printf(TEXT("%s%s %.0f"), Yields.IsEmpty() ? TEXT("") : TEXT(" "), GetYieldId(static_cast<EYieldType>(I)), Y.Values[I]);
		}
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		const float Gold = Capital.IsSet() ? XWHoldings::Get(World, XWHoldings::OfCity(World, Capital), EYieldType::Gold) : 0.0f;
		int32 Ranks[static_cast<int32>(ESequenceRank::Num)] = {};
		int32 People = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			if (P.IsMonster() || P.Civilization != Civ) { return; }
			++People;
			++Ranks[static_cast<int32>(P.Rank)];
		});
		FString RankText;
		for (int32 R = 1; R < static_cast<int32>(ESequenceRank::Num); ++R)
		{
			if (Ranks[R] > 0) { RankText += FString::Printf(TEXT("%s%s %d"), RankText.IsEmpty() ? TEXT("") : TEXT(" "), GetSequenceRankId(static_cast<ESequenceRank>(R)), Ranks[R]); }
		}
		PrintEconPromotion(World, Turn, Civ, C, Cities, Capital);
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d %s: cities %d | people %d (citizens %d) | food yield %.0f, stockpile %.0f | districts %d | %s | treasury gold %.0f | ranks: %s"),
			Turn, *C->Name, Cities.Num(), People, Pop, Food, Stock, Districts, *Yields, Gold, RankText.IsEmpty() ? TEXT("none") : *RankText);
	}

	void PrintEcon(const FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs) { PrintEconCiv(World, Turn, Civ); }
		int32 Alive = 0, Stateless = 0, Monsters = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			if (P.IsMonster()) { ++Monsters; return; }
			++Alive;
			if (!P.Civilization.IsSet()) { ++Stateless; }
		});
		int32 Ties = 0;
		for (const TPair<FNetNode, FRelationBook>& B : World.Network.Books) { Ties += B.Value.Ties.Num(); }
		// 安抚物各档有几件（全世界；晋升要吃）
		int32 Tiers[8] = {};
		XWItems::ForEach(World, [&Tiers](FItemHandle, const FItemInstance& It)
		{
			const FItemDef* Def = XWItems::FindDef(It.DefId);
			if (Def && Def->Category == XWItems::GetAppeasementCategory()) { ++Tiers[FMath::Clamp(static_cast<int32>(It.Tier), 0, 7)]; }
		});
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d appeasements by tier 0..5: %d %d %d %d %d %d"), Turn, Tiers[0], Tiers[1], Tiers[2], Tiers[3], Tiers[4], Tiers[5]);
		PrintEconTrade(World, Turn, Civs);
		PrintEconConsigned(World, Turn, Civs);
		PrintEconAppeasements(World, Turn, Civs);
		PrintEconEquipment(World, Turn, Civs);
		PrintEconLedger(World, Turn, Civs);
		PrintEconNetwork(World, Turn, Civs);
		// 个人目标的分布：有国籍的成年人各定了哪种
		TMap<FName, int32> Goals;
		World.GetEntities().ForEachPerson([&World, &Goals](FPersonHandle H, const FPerson& P)
		{
			if (P.IsMonster() || !P.Civilization.IsSet()) { return; }
			++Goals.FindOrAdd(XWAIDecisions::GetGoal(World, H));
		});
		Goals.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		FString GoalText;
		for (const TPair<FName, int32>& G : Goals) { GoalText += FString::Printf(TEXT("%s%s %d"), GoalText.IsEmpty() ? TEXT("") : TEXT(", "), G.Key.IsNone() ? TEXT("none") : *G.Key.ToString(), G.Value); }
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d personal goals: %s"), Turn, *GoalText);
		PrintEconDiplomacy(World, Turn, Civs);
		UE_LOG(LogXWCore, Display, TEXT("[XW.Econ] turn %d world: people %d (stateless %d) | monsters %d | nests %d | relation books %d, ties %d | era %s"),
			Turn, Alive, Stateless, Monsters, World.MonsterNests.Num(), World.Network.Books.Num(), Ties, GetEraId(World.Era.Current));
		PrintEconReason(World, Turn, Civs);
		PrintEconEnding(World, Turn, Civs);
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
		else if (Catalog == TEXT("enum:WorldEvent")) { for (int32 I = 0; I < static_cast<int32>(EWorldEventKind::Num); ++I) { Out.Add(FName(GetWorldEventKindId(static_cast<EWorldEventKind>(I)))); } }
		else if (Catalog == TEXT("enum:Command")) { for (int32 I = 0; I < static_cast<int32>(ECommandVerb::Num); ++I) { Out.Add(FName(GetCommandVerbId(static_cast<ECommandVerb>(I)))); } }
		else if (Catalog == TEXT("enum:Chronicle")) { for (int32 I = 0; I < static_cast<int32>(EChronicleKind::Num); ++I) { Out.Add(FName(GetChronicleKindId(static_cast<EChronicleKind>(I)))); } }
		else if (Catalog.StartsWith(TEXT("list:")))   // 直接列（| 隔开，如 OracleCiv）
		{
			TArray<FString> Parts;
			Catalog.Mid(5).ParseIntoArray(Parts, TEXT("|"));
			for (FString& P : Parts) { P.TrimStartAndEndInline(); if (!P.IsEmpty()) { Out.AddUnique(FName(*P)); } }
		}
		else if (Catalog == TEXT("enum:Rank")) { for (int32 I = 1; I < static_cast<int32>(ESequenceRank::Num); ++I) { Out.Add(FName(GetSequenceRankId(static_cast<ESequenceRank>(I)))); } }
		else if (Catalog == TEXT("aioptions"))   // 决策框架的全部「决策点.做法」（`AI/Options.csv` 一行一种做法；计数在 AIUtility 挑的那一刻记）
		{
			FXWCsvTable T;
			TArray<FString> Errors;
			if (!XWData::LoadCsv(TEXT("AI/Options.csv"), { TEXT("Decision"), TEXT("Option") }, T, Errors)) { return; }
			const int32 CD = T.FindColumn(TEXT("Decision")), CO = T.FindColumn(TEXT("Option"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row) { Out.AddUnique(FName(*(T.Get(Row, CD) + TEXT(".") + T.Get(Row, CO)))); }
		}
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

	// ---- 条件链通查：链上每一环的实测，只在长跑里打，不进存档 ----

	/** 一次性事件：各国每阶果实哪年结、各位神哪年成古神（每回合看一遍，记过的不再打） */
	void NoteChainEvents(const FXWWorld& World)
	{
		struct FSeen { const FXWWorld* World = nullptr; TSet<FString> Keys; };
		static FSeen Seen;
		if (Seen.World != &World) { Seen.World = &World; Seen.Keys.Reset(); }
		const int32 Year = World.GetCurrentTurn();
		World.GetEntities().ForEachCivilization([&World, Year](FCivilizationHandle H, const FCivilization& Civ)
		{
			for (int32 R = static_cast<int32>(ESequenceRank::Believer); R <= static_cast<int32>(ESequenceRank::QuasiGod); ++R)
			{
				const FName Id(GetSequenceRankId(static_cast<ESequenceRank>(R)));
				const FString Key = FString::Printf(TEXT("F%d.%d"), H.Index, R);
				if (Seen.Keys.Contains(Key) || !XWProgress::IsUnlocked(EUnlockType::SequenceRank, Id, Civ.Progress, World.GetTrees())) { continue; }
				Seen.Keys.Add(Key);
				UE_LOG(LogXWCore, Display, TEXT("[XW.Chain] year %d %s fruit %s"), Year, *Civ.Name, *Id.ToString());
			}
			for (const FProgressNode& N : World.GetTrees().GetAllNodes())   // 整条链通查：果实树枝的星点亮那一年（看哪颗晚）
			{
				if (N.Kind != EProgressNodeKind::Fruit || !Civ.Progress.HasResearched(N.Id)) { continue; }
				const FString Key = FString::Printf(TEXT("S%d.%s"), H.Index, *N.Id.ToString());
				if (Seen.Keys.Contains(Key)) { continue; }
				Seen.Keys.Add(Key);
				UE_LOG(LogXWCore, Display, TEXT("[XW.Chain] year %d %s star %s (fruit %s)"), Year, *Civ.Name, *N.Id.ToString(), *N.Fruit.ToString());
			}
		});
		World.GetGods().ForEachGod([Year](FGodHandle G, const FGod& God)
		{
			const FString Key = FString::Printf(TEXT("E%d"), G.Index);
			if (God.State != EGodState::Elder || Seen.Keys.Contains(Key)) { return; }
			Seen.Keys.Add(Key);
			UE_LOG(LogXWCore, Display, TEXT("[XW.Chain] year %d god %s elder (reason %.0f)"), Year, *God.Name, God.Reason);
		});
	}

	void PrintChainPaths(const FXWWorld& World, int32 Turn, FCivilizationHandle H, const FCivilization& Civ)
	{   // 整条链通查：主教与信徒以上按途径（途径 = 主信的神的途径；天使要本国有「他这条途径」的空神迹）
		TMap<FName, int32> BishopsByPath, FaithfulByPath;
		for (FPersonHandle P : Civ.People)
		{
			const FPerson* X = World.GetEntities().FindPerson(P);
			if (!X || X->Rank < ESequenceRank::Believer) { continue; }
			const FName Path = XWSequence::GetPathwayOf(World, P);
			++FaithfulByPath.FindOrAdd(Path);
			if (X->Rank == ESequenceRank::Bishop) { ++BishopsByPath.FindOrAdd(Path); }
		}
		auto Join = [](TMap<FName, int32> M) { M.KeySort(FNameLexicalLess()); FString Out; for (const TPair<FName, int32>& E : M) { Out += FString::Printf(TEXT("%s %d "), *E.Key.ToString(), E.Value); } return Out; };
		UE_LOG(LogXWCore, Display, TEXT("[XW.Chain] turn %d %s paths | civ %s | bishops by path %s| believers+ by path %s"), Turn, *Civ.Name, *Civ.Pathway.ToString(), *Join(BishopsByPath), *Join(FaithfulByPath));
	}

	/** 一国这 50 回合的条件链读数（PrintChain 逐国调） */
	void PrintChainCiv(const FXWWorld& World, int32 Turn, const TMap<FName, XWDiag::FCount>* Leaf, FCivilizationHandle H, const FCivilization& Civ)
	{
		if (Civ.People.Num() == 0 || Civ.Pathway.IsNone()) { return; }
		FString Fruits;
		for (int32 R = static_cast<int32>(ESequenceRank::Believer); R <= static_cast<int32>(ESequenceRank::QuasiGod); ++R)
		{
			const FName Id(GetSequenceRankId(static_cast<ESequenceRank>(R)));
			if (XWProgress::IsUnlocked(EUnlockType::SequenceRank, Id, Civ.Progress, World.GetTrees())) { Fruits += Id.ToString().Left(2) + TEXT(" "); }
		}
		int32 Ranks[static_cast<int32>(ESequenceRank::God) + 1] = {};
		for (FPersonHandle P : Civ.People) { if (const FPerson* X = World.GetEntities().FindPerson(P)) { ++Ranks[FMath::Clamp(static_cast<int32>(X->Rank), 0, static_cast<int32>(ESequenceRank::God))]; } }
		PrintChainPaths(World, Turn, H, Civ);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(H, Cities);
		FString Wonders;
		for (const FWonderDef& Def : XWWonder::GetAll())   // 表序
		{
			if (Def.Pathway != Civ.Pathway) { continue; }
			const FCity* Owner = World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id));
			const TCHAR* State = nullptr;
			if (Owner) { State = Owner->Civilization != H ? TEXT("taken") : (XWSequence::GetWonderAngel(World, Def.Id).IsSet() ? TEXT("bound") : TEXT("free")); }
			else if (!XWProgress::IsUnlocked(EUnlockType::Wonder, Def.Id, Civ.Progress, World.GetTrees())) { State = TEXT("locked"); }
			else
			{
				const bool bQueued = Cities.ContainsByPredicate([&World, &Def](FCityHandle C)
				{
					const FCity* X = World.GetCities().Find(C);
					return X && X->ProductionQueue.ContainsByPredicate([&Def](const FProductionItem& I) { return I.Type == EProductionItemType::Wonder && I.BuildingId == Def.Id; });
				});
				State = bQueued ? TEXT("queued") : (Cities.ContainsByPredicate([&World, &Def](FCityHandle C) { return XWWonder::FindPlaceableTile(World, C, Def.Id) != INDEX_NONE; }) ? TEXT("placeable") : TEXT("nosite"));
			}
			FString Why;
			if (State && FCString::Strcmp(State, TEXT("nosite")) == 0)   // 放不下：本国每座城的每块地按放不下的原因数一遍（地形不合 / 占着 / 太远…）
			{
				TMap<FString, int32> Reasons;
				for (FCityHandle C : Cities)
				{
					const FCity* X = World.GetCities().Find(C);
					if (!X) { continue; }
					for (int32 Tile : X->OwnedTiles) { ++Reasons.FindOrAdd(XWWonder::GetResultName(XWWonder::CanPlace(World, C, Def.Id, Tile))); }
				}
				Reasons.KeySort(TLess<FString>());
				for (const TPair<FString, int32>& R : Reasons) { Why += FString::Printf(TEXT("%s%s=%d"), Why.IsEmpty() ? TEXT("(") : TEXT(","), *R.Key, R.Value); }
				if (!Why.IsEmpty()) { Why += TEXT(")"); }
			}
			Wonders += FString::Printf(TEXT("%s:%s%s "), *Def.Id.ToString(), State, *Why);
		}
		FString Chosen = TEXT("none");
		World.GetGods().ForEachGod([&World, &Civ, H, &Chosen](FGodHandle G, const FGod& God)
		{
			if (God.Pathway != Civ.Pathway) { return; }
			const FPersonHandle A = XWSequence::GetChosenOf(World, G);
			const FPerson* P = World.GetEntities().FindPerson(A);
			if (!P || P->Civilization != H) { return; }
			Chosen = FString::Printf(TEXT("%s reason %.0f div %.0f gaze %.0f contain %s"), *P->Name, P->ReasonCapacity, P->GetHeldDivinity(),
				XWNetwork::Get(World, FNetNode::Of(G), TEXT("Gaze"), FNetNode::Of(A)), GetBreakthroughResultName(XWSequence::CanContain(World, A)));
		});
		int32 Fit[6] = {};
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(H), Stock);
		for (FItemHandle I : Stock)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (Def && Def->Category == XWItems::GetAppeasementCategory() && XWSequence::FitsPathway(Civ.Pathway, It->DefId)) { ++Fit[FMath::Clamp(static_cast<int32>(It->Tier), 0, 5)]; }
		}
		// 叶子的来去（累计）：Made 造出、Gone 没了（按在哪一段：Leaf: Promote / Contain / Craft / PromoteFailed，其余并作 other）、Bought 买到
		int32 Made[6] = {}, Promote[6] = {}, Contain[6] = {}, Craft[6] = {}, Other[6] = {}, BoughtOwn[6] = {}, BoughtForeign[6] = {};
		if (Leaf)
		{
			for (const TPair<FName, XWDiag::FCount>& Pair : *Leaf)
			{
				const int32* N = Pair.Value.ByCiv.Find(H.Index);
				if (!N) { continue; }
				const FString K = Pair.Key.ToString();
				const int32 T = FMath::Clamp(K.Contains(TEXT(".T")) ? FCString::Atoi(*K.Mid(K.Find(TEXT(".T")) + 2, 1)) : 0, 0, 5);
				if (K.StartsWith(TEXT("Made."))) { Made[T] += *N; }
				else if (K.StartsWith(TEXT("Bought."))) { (K.Contains(TEXT(".foreign.")) ? BoughtForeign[T] : BoughtOwn[T]) += *N; }
				else if (K.StartsWith(TEXT("Gone.")))
				{
					if (K.EndsWith(TEXT("Leaf: Promote"))) { Promote[T] += *N; }
					else if (K.EndsWith(TEXT("Leaf: Contain"))) { Contain[T] += *N; }
					else if (K.EndsWith(TEXT("Leaf: Craft"))) { Craft[T] += *N; }
					else { Other[T] += *N; }
				}
			}
		}
		auto Six = [](const int32* V) { return FString::Printf(TEXT("%d/%d/%d/%d/%d/%d"), V[0], V[1], V[2], V[3], V[4], V[5]); };
		UE_LOG(LogXWCore, Display, TEXT("[XW.Chain] turn %d %s | fruits %s| bishops %d angels %d quasi %d | wonders %s| chosen %s | capital fitting leaves by tier %s | leaves made %s, eaten promote %s contain %s craft %s other %s, bought own %s foreign %s"),
			Turn, *Civ.Name, *Fruits, Ranks[static_cast<int32>(ESequenceRank::Bishop)], Ranks[static_cast<int32>(ESequenceRank::Angel)], Ranks[static_cast<int32>(ESequenceRank::QuasiGod)], *Wonders, *Chosen,
			*Six(Fit), *Six(Made), *Six(Promote), *Six(Contain), *Six(Craft), *Six(Other), *Six(BoughtOwn), *Six(BoughtForeign));
	}

	/** 每 50 回合一行一国：果实、各阶人数、本途径神迹各在哪一步、被挑中的天使缺什么、首都合途径的叶子按品级、叶子的来去 */
	void PrintChain(const FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		const TMap<FName, XWDiag::FCount>* Leaf = XWDiag::GetCounts().Find(TEXT("Leaf"));
		World.GetEntities().ForEachCivilization([&World, Turn, Leaf](FCivilizationHandle H, const FCivilization& Civ) { PrintChainCiv(World, Turn, Leaf, H, Civ); });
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
		// Scope = Player（只给玩家）/ Model（只由大模型定）/ Later（不在第一版）/ Via:<同类的另一项>（别国走那一条）的项不算「没发生」，也不进总数
		TSet<FString> Excluded;
		TArray<FString> ExcludedList;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Scope = T.Get(Row, CScope);
			if (((Scope == TEXT("Player") && !World.bPlayerStandIn) || Scope == TEXT("Later") || Scope == TEXT("Model") || Scope.StartsWith(TEXT("Via:"))) && T.Get(Row, CId) != TEXT("*"))   // 托管长跑里 Player 项也算；Via:<Id> = 别国走另一条路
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
				UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage] %s %s.%s: %d (min %d)%s | %s"), bCore ? TEXT("core") : TEXT("item"), *Category.ToString(), *Id, N, Min,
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
			UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage] %s (%s): %d / %d happened, %d times"), *Category.ToString(), *T.Get(Row, CNote), Seen, Ids.Num(), Total);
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
				UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage]   %s %d (%.0f%%)%s | %s"), *H.Key.ToString(), H.Value, Share, bOver ? TEXT(" OVER") : TEXT(""), *ByCivText(World, Got->FindChecked(H.Key)));
			}
			for (int32 I = 0; I < Never.Num(); I += 12)
			{
				UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage]   never: %s"), *FString::Join(TArray<FString>(Never.GetData() + I, FMath::Min(12, Never.Num() - I)), TEXT(", ")));
			}
		}
		for (int32 I = 0; I < ExcludedList.Num(); I += 8)
		{
			UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage] not counted: %s"), *FString::Join(TArray<FString>(ExcludedList.GetData() + I, FMath::Min(8, ExcludedList.Num() - I)), TEXT(", ")));
		}
		UE_LOG(LogXWCore, Display, TEXT("[XW.Coverage] total: %d / %d items happened | core below min %d | over share %d | not counted (player only / model only / later) %d"), Happened, Items, CoreBelow, OverShare, ExcludedList.Num());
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
						if (const int32* N = P.Value.ByCiv.Find(Civ.Index)) { V.Add(FString(Cat) + TEXT(".") + P.Key.ToString(), FMath::Loge(1.0f + static_cast<float>(*N))); }   // 取对数：怪物攻击这种高频事件不主导相似度
					}
				}
			}
			FString Regimes;
			for (int32 K = 0; K < static_cast<int32>(ERegimeKind::Num); ++K)
			{
				Regimes += FString::Printf(TEXT("%s%s %s"), Regimes.IsEmpty() ? TEXT("") : TEXT(", "), GetRegimeKindId(static_cast<ERegimeKind>(K)), *(XWRegime::GetCurrent(World, Civ, static_cast<ERegimeKind>(K)) ? XWRegime::GetCurrent(World, Civ, static_cast<ERegimeKind>(K))->Id.ToString() : FString()));
			}
			FString Policies;
			if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(TEXT("PolicyEnacted")))
			{
				TArray<FName> PolicyKeys;   // 立过的国策拼成一行：按名字排
				Got->GetKeys(PolicyKeys);
				PolicyKeys.Sort(FNameLexicalLess());
				for (const FName& K : PolicyKeys) { if ((*Got)[K].ByCiv.Contains(Civ.Index)) { Policies += (Policies.IsEmpty() ? FString() : FString(TEXT(" "))) + K.ToString(); } }
			}
			int32 Total = 0;
			for (const TCHAR* Cat : Categories) { if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Cat)) { for (const TPair<FName, XWDiag::FCount>& P : *Got) { Total += P.Value.ByCiv.FindRef(Civ.Index); } } }
			UE_LOG(LogXWCore, Display, TEXT("[XW.Branch] %s: %s | policies %s | %d kinds of things done, %d times"),
				*C->Name, *Regimes, Policies.IsEmpty() ? TEXT("none") : *Policies, V.Num(), Total);
			Vectors.Add(MoveTemp(V));
			Names.Add(C->Name);
		}
		// 两两比做过的事的分布（各项次数取对数后的余弦相似度）；> 0.8 的标出来
		for (int32 A = 0; A < Vectors.Num(); ++A)
		{
			for (int32 B = A + 1; B < Vectors.Num(); ++B)
			{
				double Dot = 0.0, NA = 0.0, NB = 0.0;
				TArray<FString> KA, KB;   // 浮点累加：按键排
				Vectors[A].GetKeys(KA);
				Vectors[B].GetKeys(KB);
				KA.Sort();
				KB.Sort();
				for (const FString& K : KA) { const float V = Vectors[A][K]; NA += V * V; if (const float* Q = Vectors[B].Find(K)) { Dot += V * *Q; } }
				for (const FString& K : KB) { const float V = Vectors[B][K]; NB += V * V; }
				const double Sim = NA > 0.0 && NB > 0.0 ? Dot / FMath::Sqrt(NA * NB) : 0.0;
				UE_LOG(LogXWCore, Display, TEXT("[XW.Branch] %s ~ %s: %.2f%s"), *Names[A], *Names[B], Sim, Sim > 0.8 ? TEXT(" TOO ALIKE") : TEXT(""));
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

void PrintEconNow(const FXWWorld& World)
{
	PrintEcon(World);
}

void OnTurnEnd(const FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	if (XWDiag::IsOn()) { NoteChainEvents(World); }   // 条件链通查：果实、古神哪年
	if (Turn <= 0 || Turn % Interval != 0) { return; }
	XWDiag::DumpTimes(Turn, Interval);
	PrintEcon(World);
	PrintChain(World);
}

void PrintSummary(const FXWWorld& World)
{
	CountRecords(World);
	PrintCoverage(World);
	PrintBranches(World);
	// 决策框架：每个决策点、每种做法被挑了几次
	if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(TEXT("AIDecision")))
	{
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogXWCore, Display, TEXT("[XW.AI] %s %d"), *K.ToString(), Got->FindChecked(K).Total); }
	}
	// 规则兜底的王：挑中了没下成的敕令（敕令.原因）、朱批（事由.朱批）
	for (const TCHAR* Category : { TEXT("OracleDone"), TEXT("OracleFailed"), TEXT("OracleWar"), TEXT("OracleGaze") })   // 神谕逐条：办成用了几回合、没办成做到几成与派没派人
	{
		const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Category);
		if (!Got) { continue; }
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogXWCore, Display, TEXT("[XW.Oracle] %s %s %d"), Category, *K.ToString(), Got->FindChecked(K).Total); }
	}
	for (const TCHAR* Category : { TEXT("AIEdictFailed"), TEXT("AIRescript"), TEXT("SendEdict"), TEXT("ExploreInitiative"), TEXT("AIBundleK"), TEXT("SchemeAdvice"), TEXT("Duty"), TEXT("AssignDuty"), TEXT("ExpandSlot") })   // 差遣外派、探索主动找
	{
		const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Category);
		if (!Got) { continue; }
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogXWCore, Display, TEXT("[XW.AI] %s %s %d"), Category, *K.ToString(), Got->FindChecked(K).Total); }
	}
	XWDiag::SetOn(false);
}

} // namespace XWSimStats
