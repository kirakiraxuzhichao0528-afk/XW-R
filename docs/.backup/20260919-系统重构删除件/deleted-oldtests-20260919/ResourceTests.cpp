// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/AppeasementRoll.h"
#include "Progress/ProgressTree.h"
#include "World/Gathering.h"
#include "World/ResourceTypes.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 资源内容表 / 安抚物的实例化 / 采集（M5.1）
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**采集出来的理性必须从犹格池里划走**。
 *
 *   安抚物是"理性的固态结晶"，凭空造一件出来就等于凭空造理性 ——
 *   而理性守恒是整个游戏的立身之本。
 *   ⚠️ 这类错不会崩，只会让守恒误差**跳**一下，而没人盯着就发现不了。
 *
 * ⭐ 第二条：**安抚物与奖励/战略资源是两套机制**。
 *   前者是"我搬回来一件东西"，后者是"这块地被开发了"。
 *   混成一套的话，垄断、运输线、抢夺全都无从谈起。
 * ============================================================================
 */

namespace XWResTest
{
	static void BuildWorld(FXWWorld& World, int32 Seed = 20260901)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 2;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World.StartGame();
	}

	/** 找一块有安抚物资源的地 */
	static int32 FindLuxuryTile(const FXWWorld& World)
	{
		const int32 Count = World.GetMap().GetTileCount();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FTile& Tile = World.GetMap().GetTile(Index);
			if (!Tile.Resource.IsValid()) { continue; }

			const FResourceDefinition* Def = XWResources::Find(Tile.Resource);
			if (Def && Def->Class == EResourceClass::Luxury)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	static int32 FindTileOfClass(const FXWWorld& World, EResourceClass Class)
	{
		const int32 Count = World.GetMap().GetTileCount();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FTile& Tile = World.GetMap().GetTile(Index);
			if (!Tile.Resource.IsValid()) { continue; }

			const FResourceDefinition* Def = XWResources::Find(Tile.Resource);
			if (Def && Def->Class == Class)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 资源内容表：文明6 真数据
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWResourceTableTest,
	"XW.Resource.Table",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWResourceTableTest::RunTest(const FString& Parameters)
{
	const TArray<FResourceDefinition>& All = XWResources::GetAll();

	int32 Bonus = 0, Luxury = 0, Strategic = 0;
	for (const FResourceDefinition& Def : All)
	{
		switch (Def.Class)
		{
		case EResourceClass::Bonus:     ++Bonus; break;
		case EResourceClass::Luxury:    ++Luxury; break;
		case EResourceClass::Strategic: ++Strategic; break;
		default: break;
		}
	}

	TestEqual(TEXT("★ 奖励资源应当有 11 种（文明6 全抄）"), Bonus, 11);
	TestEqual(TEXT("★ 战略资源应当有 7 种（文明6 全抄）"), Strategic, 7);
	TestTrue(TEXT("★ 安抚物采集点应当有若干种"), Luxury > 0);

	AddInfo(FString::Printf(TEXT("    资源表：奖励 %d / 战略 %d / 安抚物采集点 %d"),
		Bonus, Strategic, Luxury));

	// ⭐ 一张图上到底有几块采集点 —— 决定了一局能采多少次
	{
		FXWWorld World;
		XWResTest::BuildWorld(World);

		int32 LuxuryTiles = 0, BonusTiles = 0, StrategicTiles = 0;
		const int32 TileCount = World.GetMap().GetTileCount();
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			const FTile& Tile = World.GetMap().GetTile(Index);
			if (!Tile.Resource.IsValid()) { continue; }
			const FResourceDefinition* Def = XWResources::Find(Tile.Resource);
			if (!Def) { continue; }
			if (Def->Class == EResourceClass::Luxury) { ++LuxuryTiles; }
			else if (Def->Class == EResourceClass::Bonus) { ++BonusTiles; }
			else { ++StrategicTiles; }
		}

		AddInfo(FString::Printf(
			TEXT("    一张 40x26 的图上：奖励 %d 块 / 战略 %d 块 / ⭐采集点 %d 块"),
			BonusTiles, StrategicTiles, LuxuryTiles));
	}

	// --- ⭐⭐ 那两条我记错过的，钉死在测试里 ---
	{
		const FResourceDefinition* Iron = XWResources::Find(TEXT("Iron"));
		const FResourceDefinition* Aluminum = XWResources::Find(TEXT("Aluminum"));
		if (!Iron || !Aluminum)
		{
			AddError(TEXT("找不到铁或铝"));
			return false;
		}

		// ⚠️⚠️ 我凭印象写成了「生产力 +1」，上网核对才发现是**科技**。
		//    很少有资源能给科技（wiki 原话），所以凭直觉必然写错 ——
		//    钉在这里，免得哪天又"顺手改回来"。
		TestEqual(
			TEXT("★★ 铁给的是**科技 +1**，不是生产力 —— 反直觉，核对过的"),
			Iron->Yields.Get(EYieldType::Science), 1.0f);
		TestEqual(TEXT("★★ 铁**不给**生产力"),
			Iron->Yields.Get(EYieldType::Production), 0.0f);

		TestEqual(TEXT("★★ 铝同样给**科技 +1**"),
			Aluminum->Yields.Get(EYieldType::Science), 1.0f);

		// ⭐ 玉米是唯一"用农场改良却产金币"的资源
		const FResourceDefinition* Maize = XWResources::Find(TEXT("Maize"));
		TestEqual(TEXT("★★ 玉米给的是**金币 +2**，不是食物"),
			Maize ? Maize->Yields.Get(EYieldType::Gold) : -1.0f, 2.0f);
	}

	// --- ⚠️ 安抚物那一类的地块**不产出任何东西** ---
	{
		for (const FResourceDefinition& Def : All)
		{
			if (Def.Class != EResourceClass::Luxury) { continue; }

			bool bAnyYield = false;
			for (float Value : Def.Yields.Values)
			{
				if (!FMath::IsNearlyZero(Value)) { bAnyYield = true; }
			}

			TestFalse(
				FString::Printf(
					TEXT("★★ 安抚物采集点「%s」的地块**不该有产出** ——"
						 "它产出的是一件要人背回来的实物，不是地块产出"),
					*Def.DisplayName),
				bAnyYield);
		}
	}

	// --- ⭐ 只有战略资源有存量 ---
	{
		for (const FResourceDefinition& Def : All)
		{
			const bool bStrategic = (Def.Class == EResourceClass::Strategic);
			TestEqual(
				FString::Printf(TEXT("★ 「%s」的存量设置应当与它的类别一致"),
					*Def.DisplayName),
				Def.StockpilePerTurn > 0.0f, bStrategic);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 掷安抚物：每一件都不一样
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppeasementRollTest,
	"XW.Resource.AppeasementRoll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppeasementRollTest::RunTest(const FString& Parameters)
{
	const FAppeasementRollParams Params;

	// --- ⭐⭐ 可复现：同种子必得同一件 ---
	{
		FRandomStream A(12345);
		FRandomStream B(12345);

		const FItemInstance First = XWAppeasement::Roll(TEXT("Balm.Ashsalt"), A, Params);
		const FItemInstance Second = XWAppeasement::Roll(TEXT("Balm.Ashsalt"), B, Params);

		TestEqual(
			TEXT("★★ 同种子必须掷出同一件 ——"
				 "掷点不可复现的话，重放存档会得到不一样的世界"),
			First.Describe(), Second.Describe());
		TestEqual(TEXT("★ 凝固的理性也要一样"),
			First.StoredReason, Second.StoredReason);
	}

	// --- ⭐ 掷一大批，看分布与"每件都不一样" ---
	{
		FRandomStream Stream(20260901);

		int32 TierCount[(int32)EAppeasementTier::Num] = {};
		TSet<FString> Distinct;
		int32 NoEffect = 0;

		constexpr int32 Rolls = 2000;
		for (int32 Index = 0; Index < Rolls; ++Index)
		{
			const FItemInstance Item =
				XWAppeasement::Roll(TEXT("Balm.Ashsalt"), Stream, Params);

			++TierCount[(int32)Item.Tier];
			Distinct.Add(Item.Describe());

			if (!Item.HasAnyEffect()) { ++NoEffect; }
		}

		FString Line;
		for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
		{
			Line += FString::Printf(TEXT("%s %d  "),
				GetAppeasementTierName((EAppeasementTier)Index), TierCount[Index]);
		}
		AddInfo(FString::Printf(TEXT("    掷 %d 次的品级分布：%s"), Rolls, *Line));
		AddInfo(FString::Printf(TEXT("    掷出了 %d 种不同的东西"), Distinct.Num()));

		// ⚠️ 一件没效果的安抚物采到手会像个 bug
		TestEqual(TEXT("★★ 不该掷出没有任何效果的安抚物"), NoEffect, 0);

		TestTrue(
			TEXT("★★ 掷出来的东西必须**各不相同** ——"
				 "全一样的话「每一件都可以被占有」就没有意义了"),
			Distinct.Num() > 20);

		// ⭐ 用户定：一局里神话级大概只有两三件 —— 尾部必须压得很低
		TestTrue(TEXT("★ 普通级应当是最多的"),
			TierCount[(int32)EAppeasementTier::Common]
				> TierCount[(int32)EAppeasementTier::Fine]);
			// ⭐ 用户定：一局两三件。一局的采集次数量级是**一百多次**，
		//    所以神话率要落在 1~3% —— ⚠️ 不是"百分比越小越稀有"，
		//       而是"这个百分比在一局的掷点次数下会出几件"。
		const float MythicRate =
			(float)TierCount[(int32)EAppeasementTier::Mythic] / (float)Rolls;
		AddInfo(FString::Printf(TEXT("    神话率 %.2f%%（一局约 120 次采集 → %.1f 件）"),
			MythicRate * 100.0f, MythicRate * 120.0f));

		TestTrue(
			TEXT("★★ 神话率要落在 1~4% —— 低于 1% 的话一局一件都出不来，"
				 "高于 4% 就不叫神话了"),
			MythicRate >= 0.01f && MythicRate <= 0.04f);
	}

	// --- ⭐⭐ 富矿真的更好 —— 挖宝玩法的地基 ---
	{
		auto MeasureHighTierRate = [&Params](FName SourceId, int32 Seed)
		{
			FRandomStream Stream(Seed);
			int32 High = 0;
			constexpr int32 Rolls = 4000;
			for (int32 Index = 0; Index < Rolls; ++Index)
			{
				const FItemInstance Item =
					XWAppeasement::Roll(SourceId, Stream, Params);
				if ((int32)Item.Tier >= (int32)EAppeasementTier::Perfect)
				{
					++High;
				}
			}
			return (float)High / (float)Rolls;
		};

		// 灰盐是基准（1.0），静默矿是最好的富矿（4.0）
		const float Plain = MeasureHighTierRate(TEXT("Balm.Ashsalt"), 4242);
		const float Rich = MeasureHighTierRate(TEXT("Balm.Quietore"), 4242);

		// ⭐ 神话那一档才是挖宝真正图的东西 —— 单独量一次
		auto MeasureMythicRate = [&Params](FName SourceId, int32 Seed)
		{
			FRandomStream Stream(Seed);
			int32 Mythic = 0;
			constexpr int32 Rolls = 8000;
			for (int32 Index = 0; Index < Rolls; ++Index)
			{
				if (XWAppeasement::Roll(SourceId, Stream, Params).Tier
					== (uint8)EAppeasementTier::Mythic)
				{
					++Mythic;
				}
			}
			return (float)Mythic / (float)Rolls;
		};

		AddInfo(FString::Printf(TEXT("    神话概率：灰盐 %.2f%% → 静默矿 %.2f%%"),
			MeasureMythicRate(TEXT("Balm.Ashsalt"), 99) * 100.0f,
			MeasureMythicRate(TEXT("Balm.Quietore"), 99) * 100.0f));

		AddInfo(FString::Printf(
			TEXT("    完美以上的概率：灰盐 %.1f%% → 静默矿 %.1f%%（富矿倍率 4.0）"),
			Plain * 100.0f, Rich * 100.0f));

		TestTrue(
			TEXT("★★ 富矿掷出完美以上的概率必须**明显**更高 ——"
				 "「跑三十格去山里那块静默矿」得真的有回报，否则挖宝就是假的"),
			Rich > Plain * 1.8f);

		// ⚠️ 但富矿**不能变成必出好货** —— 那样普通点位就没人要了
		TestTrue(
			TEXT("★★ 富矿也不该必出好货 —— 挖宝是概率，不是保底"),
			Rich < 0.75f);
	}

	// --- ⭐ 品级越高，凝固的理性越多（⚠️ 高品级本身就是代价）---
	{
		FRandomStream Stream(777);

		float SumByTier[(int32)EAppeasementTier::Num] = {};
		int32 CountByTier[(int32)EAppeasementTier::Num] = {};

		for (int32 Index = 0; Index < 5000; ++Index)
		{
			const FItemInstance Item =
				XWAppeasement::Roll(TEXT("Balm.Ashsalt"), Stream, Params);
			SumByTier[(int32)Item.Tier] += Item.StoredReason;
			++CountByTier[(int32)Item.Tier];
		}

		// 只比有样本的相邻两档
		float LastAverage = -1.0f;
		for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
		{
			if (CountByTier[Index] == 0) { continue; }

			const float Average = SumByTier[Index] / CountByTier[Index];
			if (LastAverage >= 0.0f)
			{
				TestTrue(
					FString::Printf(
						TEXT("★★ 「%s」凝固的理性要比上一档多 ——"
							 "高品级安抚物本身就是一大块被冻住的理性"),
						GetAppeasementTierName((EAppeasementTier)Index)),
					Average > LastAverage);
			}
			LastAverage = Average;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 采集：技能、冷却、背回城市、守恒
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGatheringTest,
	"XW.Resource.Gathering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGatheringTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWResTest::BuildWorld(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilizationHandle Civ = Civs[0];

	const int32 LuxuryTile = XWResTest::FindLuxuryTile(World);
	if (LuxuryTile == INDEX_NONE)
	{
		AddError(TEXT("地图上一块安抚物采集点都没有 —— 投放密度或表出了问题"));
		return false;
	}

	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	const FPersonHandle Walker = CivData->People[0];

	// 把人挪到采集点上
	if (!World.PlacePersonAt(Walker, LuxuryTile))
	{
		AddError(TEXT("放不到采集点上"));
		return false;
	}

	// --- ⚠️⚠️ 文明没研出「采集」就采不了 ---
	//
	// ⚠️ 2026-09-01 用户修订：通用技能是**文明级解锁**，不是"这个人会不会"。
	//    所以这里验的是**树**，不是人身上的字段。
	{
		const EGatherResult Result = XWGather::CanGather(Walker, World);
		TestEqual(
			TEXT("★★ 文明还没研出「采集」时采不了 ——"
				 "整棵树对采集毫无约束力的话，解锁就等于没接上"),
			Result, EGatherResult::NotUnlocked);

		AddInfo(FString::Printf(TEXT("    没解锁时的说法：%s"),
			GetGatherResultName(Result)));

		// ⭐ 而且它必须**真的挂在某个节点上** ——
		//    ⚠️ 忘了配解锁不会让它锁死，而是 IsUnlocked 直接放行（开局白送）。
		const FName Unlocker = World.GetTrees().FindUnlockingNode(
			EUnlockType::Other, World.GatheringParams.GatherUnlock);
		TestFalse(
			TEXT("★★ 「采集」必须有节点解锁它 ——"
				 "漏配不会锁死，而是第一回合就白送"),
			Unlocker.IsNone());

		const FProgressNode* Node = World.GetTrees().FindNode(Unlocker);
		if (Node)
		{
			AddInfo(FString::Printf(TEXT("    采集由「%s」（%s）解锁"),
				*Node->DisplayName, GetProgressTreeName(Node->Tree)));
			TestEqual(
				TEXT("★ 采集应当挂在**市政树**上（用户定：它是社会知识）"),
				Node->Tree, EProgressTree::Civic);
		}
	}

	// --- ⭐ 研出来之后就能采，且**理性从犹格池里划走** ---
	FItemInstance Gathered;
	{
		// 让这个文明研出「采集」
		{
			const FName Unlocker = World.GetTrees().FindUnlockingNode(
				EUnlockType::Other, World.GatheringParams.GatherUnlock);
			FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);
			Mutable->Progress.Researched.Add(Unlocker);
		}

		const float PoolBefore = World.GetReasonPool().GetAvailable();
		const float AuditBefore = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestEqual(TEXT("★ 研出来之后就采得了"),
			XWGather::Gather(Walker, World), EGatherResult::Ok);

		const FPerson* Carrier = World.GetEntities().FindPerson(Walker);
		if (XWItems::CountCarriedBy(World, Walker) == 0)
		{
			AddError(TEXT("采成功了却什么都没背上"));
			return false;
		}
		{
			TArray<FItemHandle> Bag;
			XWItems::GetCarriedBy(World, Walker, Bag);
			Gathered = *World.Items.Find(Bag[0]);
		}

		// ⭐ M7.6：效果从**列表**里读 —— ⚠️ 具名字段已经没有了
		auto Eff = [&Gathered](EItemEffect Type)
		{
			float Sum = 0.0f;
			for (const FItemEffect& Each : Gathered.Effects)
			{
				if (Each.Type == Type) { Sum += Each.Magnitude; }
			}
			return Sum;
		};

		AddInfo(FString::Printf(
			TEXT("    采到：%s｜凝固理性 %.2f｜吸收 %.2f 恢复 %.2f 上限 %.2f 载量 %.2f"),
			*Gathered.Describe(), Gathered.StoredReason,
			Eff(EItemEffect::DivinityAbsorption), Eff(EItemEffect::ReasonRecovery),
			Eff(EItemEffect::ReasonCapacity), Eff(EItemEffect::DivinityCapacity)));

		// ⚠️⚠️ 池子必须**正好**少了那么多 —— 方向性断言（"少了一点"）
		//    挡不住"扣了两遍"或者"扣错了数"。
		// ⚠️ 容差要**跟着量级走**（2026-09-08）：⭐ 池子是四千多的量级，
		//    float 在那儿的分辨率本身就大于写死的 1e-4 ——
		//    ⭐⭐ 那不是扣错了，是容差没跟着量级走。
		{
			const float Want = PoolBefore - Gathered.StoredReason;
			TestTrue(FString::Printf(
				TEXT("★★ 犹格池必须正好少掉这件东西凝固的理性（%.4f vs %.4f）——"
					 "凭空造一件安抚物就等于凭空造理性"),
				World.GetReasonPool().GetAvailable(), Want),
				FMath::IsNearlyEqual(World.GetReasonPool().GetAvailable(), Want,
					FMath::Max(1e-4f, FMath::Abs(Want) * 1e-6f)));
		}

		// ⭐ 而守恒总账**不能变** —— 理性只是换了个地方待着
		const float AuditAfter = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		TestTrue(
			FString::Printf(
				TEXT("★★ 采集不该改变守恒总账（%.6f → %.6f）——"
					 "理性只是从池子里挪进了物品里"),
				AuditBefore, AuditAfter),
			FMath::Abs(AuditAfter) <= World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⚠️ 采完进冷却，当场再采一次要被挡住 ---
	{
		TestTrue(TEXT("★ 采完的地块应当在冷却中"),
			World.GetGatherCooldown(LuxuryTile) > 0);

		TestEqual(TEXT("★★ 冷却期内采不了"),
			XWGather::CanGather(Walker, World), EGatherResult::OnCooldown);
	}

	// --- ⭐ 冷却会走完 ---
	{
		const int32 Cooldown = World.GetGatherCooldown(LuxuryTile);
		for (int32 Turn = 0; Turn < Cooldown + 1; ++Turn)
		{
			World.TickGatherCooldowns();
		}

		TestEqual(TEXT("★ 冷却结束后应当从表里删掉，而不是留个 0"),
			World.GetGatherCooldown(LuxuryTile), 0);
		TestFalse(
			TEXT("★★ 冷却表里不该留下已归零的项 —— 留着这张表只会越长越大"),
			World.GetGatherCooldowns().Contains(LuxuryTile));
	}

	// --- ⭐⭐ 背回城市 ---
	{
		// 建一座城
		const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
		const FPersonHandle Founder = Data->People[1];
		const FPerson* FounderPerson = World.GetEntities().FindPerson(Founder);
		const int32 Site = FounderPerson->TileIndex;

		for (int32 Index = 2; Index < 4 && Index < Data->People.Num(); ++Index)
		{
			World.PlacePersonAt(Data->People[Index], Site);
		}
		const FCityHandle City = World.FoundCityAt(Site, Civ, TEXT("采集测试城"));
		if (!City.IsSet())
		{
			AddError(TEXT("建不了城"));
			return false;
		}

		// ⚠️ 人还站在采集点上 —— 那多半不在城市领土里，应当卸不下
		const int32 FailedDeposit = XWGather::DepositTo(Walker, City, World);
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData->OwnedTiles.Contains(LuxuryTile))
		{
			TestEqual(
				TEXT("★★ 人不在城市领土里就卸不下 ——"
					 "「背回城市」得真的走回去，不能遥控交货"),
				FailedDeposit, 0);
		}

		// 走回城里
		World.PlacePersonAt(Walker, CityData->OwnedTiles[0]);

		const int32 StoredBefore = XWItems::CountStoredIn(World, City);
		const float AuditBefore = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		const int32 Deposited = XWGather::DepositTo(Walker, City, World);
		TestEqual(TEXT("★★ 应当卸下 1 件"), Deposited, 1);

		TestEqual(TEXT("★ 城市库存应当多了一件"),
			XWItems::CountStoredIn(World, City), StoredBefore + 1);
		TestEqual(TEXT("★ 而人身上应当空了"),
			XWItems::CountCarriedBy(World, Walker), 0);

		// ⚠️⚠️ 交货只是换持有者，**不能再动一次理性账**
		const float AuditAfter = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		TestTrue(
			FString::Printf(
				TEXT("★★ 交货不该改变守恒总账（%.6f → %.6f）——"
					 "那份理性在采集时就划走了，这里再动一次就是重复记账"),
				AuditBefore, AuditAfter),
			FMath::Abs(AuditAfter) <= World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⚠️ 奖励与战略资源**不能**用采集 ---
	{
		const int32 BonusTile = XWResTest::FindTileOfClass(World, EResourceClass::Bonus);
		if (BonusTile != INDEX_NONE && World.PlacePersonAt(Walker, BonusTile))
		{
			TestEqual(
				TEXT("★★ 奖励资源不能采集 —— 它走的是改良设施那条路（M5.2）。"
					 "两套机制混成一套，垄断/运输线/抢夺就全没了"),
				XWGather::CanGather(Walker, World), EGatherResult::NotGatherable);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
