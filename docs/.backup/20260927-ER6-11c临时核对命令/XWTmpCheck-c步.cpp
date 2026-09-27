// 临时核对（ER-6-11c c 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Crafting.h"
#include "World/Projects.h"
#include "World/Items.h"
#include "World/AppeasementRoll.h"
#include "World/ResourceTypes.h"
#include "World/EquipmentTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"

static void Grant(FCivilizationProgress& Progress, const FProgressTreeSet& Trees, FName Id)
{
	const FProgressNode* Node = Trees.FindNode(Id);
	if (!Node || Progress.HasResearched(Id)) { return; }
	for (FName Pre : Node->Prerequisites) { Grant(Progress, Trees, Pre); }
	Progress.Researched.Add(Id);
}

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();

	FCivilizationHandle CivH; TArray<FCityHandle> CivCities;
	for (int32 Turn = 0; Turn < 300 && CivCities.Num() == 0; ++Turn)
	{
		World.AdvanceTurn();
		TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs) { CivCities.Reset(); World.GetCities().GetCitiesOf(H, CivCities); if (CivCities.Num() > 0) { CivH = H; break; } }
	}
	if (!CivH.IsSet()) { UE_LOG(LogTemp, Error, TEXT("[TMP] 没城")); return; }
	const FCityHandle CityH = CivCities[0];
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
	auto Civ = [&]() { return World.GetEntities().FindCivilization(CivH); };
	auto Audit = [&]() { return World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items); };

	Grant(Civ()->Progress, World.GetTrees(), TEXT("Tech.BronzeWorking"));
	FDistrictHandle Camp;
	for (int32 Tile : World.GetCities().Find(CityH)->OwnedTiles)
	{
		if (World.CanPlaceDistrict(CityH, Tile, EDistrictType::Encampment) == EDistrictPlacementResult::Ok) { Camp = World.PlaceDistrict(CityH, Tile, EDistrictType::Encampment); break; }
	}
	if (!Camp.IsSet())
	{
		// 领土里放不下（英灵场不能挨市中心，早期领土小）：跳过放置规则直接塞一个建好的（只测打造）
		const FCity* C = World.GetCities().Find(CityH);
		for (int32 Tile : C->OwnedTiles)
		{
			if (Tile == C->CenterTile || World.GetDistricts().HasDistrictAt(Tile)) { continue; }
			FDistrict D; D.Type = EDistrictType::Encampment; D.TileIndex = Tile; D.City = CityH;
			D.Buildings.Add(FDistrictBuilding(TEXT("Barracks")));
			Camp = World.GetDistricts().AddPrebuiltDistrict(MoveTemp(D));
			break;
		}
	}
	else { World.GetDistricts().AddBuilding(Camp, TEXT("Barracks")); }
	UE_LOG(LogTemp, Display, TEXT("[TMP] 英灵场 %d；保底档 %d（应 0 = 普通）；首都==此城 %d"),
		Camp.IsSet(), XWCrafting::GetBaseTier(World, Camp), Capital == CityH);

	FName AppSource;
	for (const FResourceDefinition& R : XWResources::GetAll()) { if (R.Class == EResourceClass::Appeasement) { AppSource = R.Name; break; } }
	auto Give = [&](EAppeasementTier Tier)
	{
		FItemInstance Item = XWAppeasement::MakeAtTier(AppSource, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		return XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
	};
	auto Stock = [&](const TCHAR* Id) { return Civ()->GetStockpile(Id); };
	auto Gold = [&]() { return Civ()->Treasury.Get(EYieldType::Gold); };
	Civ()->ResourceStockpile.FindOrAdd(TEXT("Lux.Citrus")) = 5000;
	Civ()->ResourceStockpile.FindOrAdd(TEXT("Horses")) = 4000;
	Civ()->ResourceStockpile.FindOrAdd(TEXT("Iron")) = 4002;
	Civ()->Treasury.Values[(int32)EYieldType::Gold] = 5000;
	UE_LOG(LogTemp, Display, TEXT("[TMP] 起始守恒误差 %.4f"), Audit());

	auto CheckOf = [&](FCraftOrder& O) { return XWCrafting::GetCheckName(XWCrafting::Check(World, CityH, Camp, O)); };

	// --- 拒绝原因 ---
	{
		FCraftOrder O; O.Equipment = TEXT("Handaxe"); O.Luxury = TEXT("Lux.Citrus");
		O.Appeasements = { Give(EAppeasementTier::Flawless) };
		UE_LOG(LogTemp, Display, TEXT("[TMP] 用无暇（越两档）→ %s"), CheckOf(O));
		O.Appeasements = { Give(EAppeasementTier::Common), Give(EAppeasementTier::Common) };
		UE_LOG(LogTemp, Display, TEXT("[TMP] 单手给 2 件 → %s"), CheckOf(O));
		O.Appeasements = { O.Appeasements[0] }; O.Equipment = TEXT("Greatsword");
		UE_LOG(LogTemp, Display, TEXT("[TMP] 大剑（中世纪图纸）→ %s"), CheckOf(O));
		O.Equipment = TEXT("Handaxe"); O.Luxury = TEXT("Horses");
		UE_LOG(LogTemp, Display, TEXT("[TMP] 奇珍填马 → %s"), CheckOf(O));
		O.Luxury = TEXT("Lux.Pearls");
		UE_LOG(LogTemp, Display, TEXT("[TMP] 珍珠没存量 → %s"), CheckOf(O));
		O.Luxury = TEXT("Lux.Citrus"); O.Strategics = { TEXT("Lux.Citrus") };
		UE_LOG(LogTemp, Display, TEXT("[TMP] 战略资源填柑橘 → %s"), CheckOf(O));
	}

	// --- 正常流程：项目挂 5 回合，手斧 + 普通安抚物 ---
	{
		FCraftOrder O; O.Equipment = TEXT("Handaxe"); O.Luxury = TEXT("Lux.Citrus"); O.Appeasements = { Give(EAppeasementTier::Common) };
		const float G0 = Gold(), L0 = Stock(TEXT("Lux.Citrus")), H0 = Stock(TEXT("Horses")), I0 = Stock(TEXT("Iron"));
		UE_LOG(LogTemp, Display, TEXT("[TMP] 挂打造：%s；不带单子挂：%s；成功率 %.3f"),
			XWProject::GetResultName(XWProject::Start(World, CityH, TEXT("Craft"), &O)),
			XWProject::GetResultName(XWProject::Start(World, CityH, TEXT("Craft"))), XWCrafting::GetSuccessChance(World, Camp, O));
		for (int32 i = 0; i < 5; ++i) { XWProject::TickProjects(World); }
		TArray<FItemHandle> Stored; XWItems::GetStoredIn(World, Capital, Stored);
		for (FItemHandle H : Stored)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (It && It->DefId == TEXT("Handaxe"))
			{
				UE_LOG(LogTemp, Display, TEXT("[TMP] 出了手斧：品级 %d 套 %s 越级 %d 理性 %.1f｜力 %.1f 耐 %.1f 智 %.1f 敏 %.1f（基础 力 1.5 耐 1.3，织造不偏这两维，±15%%）"),
					It->Tier, *It->EquipmentSet.ToString(), It->OvertierPieces, It->StoredReason,
					It->EquipmentBonus[0], It->EquipmentBonus[1], It->EquipmentBonus[2], It->EquipmentBonus[3]);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[TMP] 扣了：金 %.0f（应 20）柑橘 %.0f（应 1）铁 %.0f 马 %.0f（应先扣存量多的铁 3）｜守恒误差 %.4f"),
			G0 - Gold(), L0 - Stock(TEXT("Lux.Citrus")), I0 - Stock(TEXT("Iron")), H0 - Stock(TEXT("Horses")), Audit());
	}

	// --- 材料被拿走：挂满也等着、不扣钱 ---
	{
		FCraftOrder O; O.Equipment = TEXT("Handaxe"); O.Luxury = TEXT("Lux.Citrus"); O.Appeasements = { Give(EAppeasementTier::Common) };
		XWProject::Start(World, CityH, TEXT("Craft"), &O);
		XWItems::Destroy(World, O.Appeasements[0]);
		const float G0 = Gold();
		for (int32 i = 0; i < 6; ++i) { XWProject::TickProjects(World); }
		UE_LOG(LogTemp, Display, TEXT("[TMP] 安抚物被拿走后走 6 回合：还挂着 %d，金币少了 %.0f（应 0）"),
			World.GetCities().Find(CityH)->Projects.Num(), G0 - Gold());
		XWProject::Stop(World, CityH, TEXT("Craft"));
	}

	// --- 越级：矛（双手）用 2 件优秀，直接结算 200 次看成功率与加值 ---
	{
		int32 Ok = 0, Fail = 0; float MinS = 1e9f, MaxS = -1e9f, MinA = 1e9f, MaxA = -1e9f;
		const float R0 = Audit();
		for (int32 i = 0; i < 200; ++i)
		{
			FActiveProject P; P.District = Camp; P.Target = TEXT("Spear"); P.Luxury = TEXT("Lux.Citrus");
			P.Items = { Give(EAppeasementTier::Fine), Give(EAppeasementTier::Fine) };
			if (i == 0)
			{
				FCraftOrder O; O.Equipment = P.Target; O.Luxury = P.Luxury; O.Appeasements = P.Items;
				UE_LOG(LogTemp, Display, TEXT("[TMP] 矛 + 2 件优秀：%s，成功率 %.3f（应 0.75）"), CheckOf(O), XWCrafting::GetSuccessChance(World, Camp, O));
			}
			FItemHandle Made;
			XWCrafting::Settle(World, CityH, P, Made);
			if (const FItemInstance* It = World.Items.Find(Made))
			{
				++Ok;
				MinS = FMath::Min(MinS, It->EquipmentBonus[0]); MaxS = FMath::Max(MaxS, It->EquipmentBonus[0]);
				MinA = FMath::Min(MinA, It->EquipmentBonus[3]); MaxA = FMath::Max(MaxA, It->EquipmentBonus[3]);
				if (i < 3) { UE_LOG(LogTemp, Display, TEXT("[TMP]   第 %d 件：品级 %d 越级 %d 理性 %.1f"), i, It->Tier, It->OvertierPieces, It->StoredReason); }
				XWItems::Destroy(World, Made);   // 腾库位，理性还给犹格
			}
			else { ++Fail; }
		}
		UE_LOG(LogTemp, Display, TEXT("[TMP] 越级 200 次：成功 %d 失败 %d｜力 %.1f~%.1f（应 3.6×1.25×±15%% = 3.8~5.2）敏 %.1f~%.1f（应 2×1.25×±15%% = 2.1~2.9）｜守恒误差 %.4f → %.4f"),
			Ok, Fail, MinS, MaxS, MinA, MaxA, R0, Audit());
	}

	// --- 负加值：重盾（敏 -1.6），普通，看是否同样滚 ---
	{
		float MinA = 1e9f, MaxA = -1e9f;
		Grant(Civ()->Progress, World.GetTrees(), TEXT("Tech.Masonry"));
		for (int32 i = 0; i < 200; ++i)
		{
			FActiveProject P; P.District = Camp; P.Target = TEXT("HeavyShield"); P.Luxury = TEXT("Lux.Citrus"); P.Items = { Give(EAppeasementTier::Common) };
			if (i == 0) { FCraftOrder O; O.Equipment = P.Target; O.Luxury = P.Luxury; O.Appeasements = P.Items; UE_LOG(LogTemp, Display, TEXT("[TMP] 重盾：%s"), CheckOf(O)); }
			FItemHandle Made; XWCrafting::Settle(World, CityH, P, Made);
			if (const FItemInstance* It = World.Items.Find(Made)) { MinA = FMath::Min(MinA, It->EquipmentBonus[3]); MaxA = FMath::Max(MaxA, It->EquipmentBonus[3]); XWItems::Destroy(World, Made); }
		}
		UE_LOG(LogTemp, Display, TEXT("[TMP] 重盾敏捷 %.1f~%.1f（应 -1.6×±15%% = -1.8~-1.4）"), MinA, MaxA);
	}

	// --- 存档往返：挂着的单子 + 装备道具 ---
	{
		FCraftOrder O; O.Equipment = TEXT("Handaxe"); O.Luxury = TEXT("Lux.Citrus"); O.Appeasements = { Give(EAppeasementTier::Fine) };
		XWProject::Start(World, CityH, TEXT("Craft"), &O);
		TArray<uint8> Bytes; { FMemoryWriter W(Bytes); World.SerializeState(W); }
		FXWWorld World2; FMemoryReader R(Bytes);
		const bool bOk = World2.SerializeState(R);
		const FCity* C2 = World2.GetCities().Find(CityH);
		const FActiveProject* P2 = C2 && C2->Projects.Num() ? &C2->Projects.Last() : nullptr;
		UE_LOG(LogTemp, Display, TEXT("[TMP] 读档 %d：单子 %s 安抚物 %d 件 奇珍 %s"), bOk, P2 ? *P2->Target.ToString() : TEXT("-"),
			P2 ? P2->Items.Num() : -1, P2 ? *P2->Luxury.ToString() : TEXT("-"));
	}
	UE_LOG(LogTemp, Display, TEXT("[TMP] 最终守恒误差 %.4f"), Audit());
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
