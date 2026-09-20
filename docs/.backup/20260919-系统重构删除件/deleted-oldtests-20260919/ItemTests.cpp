// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Items.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐⭐ 全局道具系统 —— 地基（M7.6）
 * ============================================================================
 *
 * 【⚠️ 这里测的是**地基的四条**，不是内容】
 *
 *   ① 定义 / 实例分离
 *   ② 稳定句柄
 *   ③ 位置统一 + 单一遍历
 *   ④ 效果用数据表达
 *
 * ⭐⭐ 最要紧的一条：**销毁与掉落都不能弄丢凝固的理性** ——
 *    ⚠️ M7.6 之前那个实测 50 点的洞就是从这儿漏的。
 * ============================================================================
 */

namespace XWItemTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260907)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 4;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 5);
		World.StartGame();
	}

	/** ⭐ 随便找一个安抚物 def 与一个特质 def */
	static FName AnyAppeasementDef()
	{
		TArray<FName> Ids;
		XWItems::GetDefsByCategory(XWItems::GetAppeasementCategory(), Ids);
		return Ids.Num() > 0 ? Ids[0] : FName();
	}

	static FName AnyTraitDef()
	{
		TArray<FName> Ids;
		XWItems::GetDefsByCategory(XWItems::GetTraitCategory(), Ids);
		return Ids.Num() > 0 ? Ids[0] : FName();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 内容表：定义与实例是分开的
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemDefTest,
	"XW.Items.Defs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemDefTest::RunTest(const FString& Parameters)
{
	TArray<FName> Appeasements;
	TArray<FName> Traits;
	XWItems::GetDefsByCategory(XWItems::GetAppeasementCategory(), Appeasements);
	XWItems::GetDefsByCategory(XWItems::GetTraitCategory(), Traits);

	TestTrue(TEXT("★ 安抚物的 def 是从**资源表**长出来的"), Appeasements.Num() > 0);
	TestTrue(TEXT("★ 特质的 def 是从**途径表**长出来的"), Traits.Num() > 0);

	AddInfo(FString::Printf(TEXT("⭐ 内容表：安抚物 %d 行，特质 %d 行，共 %d 行"),
		Appeasements.Num(), Traits.Num(), XWItems::GetAllDefs().Num()));

	// --- ⭐⭐ 能力位真的不一样 ---
	{
		const FItemDef* Soothe = XWItems::FindDef(Appeasements[0]);
		const FItemDef* Trait = XWItems::FindDef(Traits[0]);

		if (!TestTrue(TEXT("两个 def 都查得到"), Soothe && Trait)) { return false; }

		TestFalse(TEXT("★★⭐ 安抚物**不能被容纳** —— ⚠️ 它是药，不是天赋"),
			Soothe->bContainable);
		TestTrue(TEXT("★★⭐ 特质**能被容纳** —— ⭐ 全内容表只有它"),
			Trait->bContainable);

		TestEqual(TEXT("★ 安抚物占一个宫殿格子"), Soothe->SlotCost, 1);
		TestEqual(TEXT("★⭐ 特质**不占**宫殿格子"), Trait->SlotCost, 0);

		TestTrue(TEXT("★ 特质是唯一物"), Trait->bUnique);
	}

	// --- ⭐ 标签查询 —— ⚠️ 不靠 if (Kind == ...) ---
	{
		TArray<FName> Lootable;
		XWItems::GetDefsByTag(FName(TEXT("Lootable")), Lootable);

		TestEqual(TEXT("★★⭐ 按**标签**查得到 —— ⚠️ 加一类道具不用碰任何 enum"),
			Lootable.Num(), Appeasements.Num() + Traits.Num());
	}

	// --- ⚠️ 查不到的 def 返回 nullptr，⭐ 而不是造一个默认的出来 ---
	TestNull(TEXT("★ 内容表里没有的东西查不到"),
		XWItems::FindDef(FName(TEXT("Item.DoesNotExist"))));

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 位置：一件东西只有一个位置，⚠️ 而「携带」与「容纳」是两回事
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemLocationTest,
	"XW.Items.Location",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemLocationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWItemTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	if (!TestTrue(TEXT("文明里有人"), Civ->People.Num() > 0)) { return false; }

	const FPersonHandle Who = Civ->People[0];

	const FName SootheDef = XWItemTest::AnyAppeasementDef();
	const FName TraitDef = XWItemTest::AnyTraitDef();

	// --- ⭐ 造在他手上 ---
	const FItemHandle Soothe =
		XWItems::Create(World, SootheDef, FItemLocation::OnPerson(Who));

	if (!TestTrue(TEXT("★ 造出来了"), Soothe.IsSet())) { return false; }

	{
		TArray<FItemHandle> Carried;
		XWItems::GetCarriedBy(World, Who, Carried);
		TestEqual(TEXT("★ 他手上有一件"), Carried.Num(), 1);
	}

	// --- ⭐⭐ 安抚物**容纳不了** ---
	TestFalse(TEXT("★★★⭐ 安抚物**进不了「已容纳」** —— "
		"⚠️ `bContainable` 挡住了它，⭐ 「拿到 ≠ 容纳」写在数据结构里"),
		XWItems::MoveTo(World, Soothe, FItemLocation::ContainedBy(Who)));

	// --- ⭐ 特质可以 ---
	{
		const FItemHandle Trait =
			XWItems::Create(World, TraitDef, FItemLocation::OnPerson(Who));

		TestTrue(TEXT("★★⭐ 特质**能被容纳**"),
			XWItems::MoveTo(World, Trait, FItemLocation::ContainedBy(Who)));

		TArray<FItemHandle> Carried;
		TArray<FItemHandle> Contained;
		XWItems::GetCarriedBy(World, Who, Carried);
		XWItems::GetContainedBy(World, Who, Contained);

		TestEqual(TEXT("★★ 容纳之后**不在道具栏里了** —— ⚠️ 只有一个位置"),
			Carried.Num(), 1);
		TestEqual(TEXT("★★ 它在「已容纳」那一格"), Contained.Num(), 1);
	}

	// --- ⭐ 掉在地上 ---
	{
		const int32 Tile = 100;
		TestTrue(TEXT("★★⭐ 东西能**掉在地上** —— ⚠️ 安抚物在 M7.6 之前做不到"),
			XWItems::MoveTo(World, Soothe, FItemLocation::OnTile(Tile)));

		TArray<FItemHandle> OnGround;
		XWItems::GetOnTile(World, Tile, OnGround);
		TestEqual(TEXT("★ 地上有一件"), OnGround.Num(), 1);

		TArray<FItemHandle> Carried;
		XWItems::GetCarriedBy(World, Who, Carried);
		TestEqual(TEXT("★ 他手上没有了"), Carried.Num(), 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐⭐ **销毁不能弄丢凝固的理性**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemReasonTest,
	"XW.Items.StoredReason",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemReasonTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWItemTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	const FPersonHandle Who = Civ->People[0];

	const FItemHandle Item = XWItems::Create(World,
		XWItemTest::AnyAppeasementDef(), FItemLocation::OnPerson(Who));

	// ⚠️ 走 Withdraw —— ⭐ 直接赋值就是凭空造理性
	{
		FItemInstance* Instance = World.Items.Find(Item);
		Instance->StoredReason = World.GetReasonPool().Withdraw(50.0f);
	}

	const float Available = World.GetReasonPool().GetAvailable();

	// --- ⭐⭐ 审计**一次遍历**就把它算进去了 ---
	{
		float Held = 0.0f;
		XWItems::ForEach(World,
			[&Held](FItemHandle, const FItemInstance& It) { Held += It.StoredReason; });

		TestEqual(TEXT("★★★⭐ **一个入口就能遍历世界上所有道具** —— "
			"⚠️ 审计不再手工枚举容器（⭐ 这一行就是整个 M7.6 的目的）"),
			Held, 50.0f);
	}

	TestTrue(TEXT("★ 销毁成功"), XWItems::Destroy(World, Item));

	TestEqual(TEXT("★★★⭐ 销毁**把凝固的理性还给了犹格** —— "
		"⚠️⚠️ 直接从注册表抹掉就是凭空毁理性"),
		World.GetReasonPool().GetAvailable(), Available + 50.0f);

	TestNull(TEXT("★ 东西没了"), World.Items.Find(Item));

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 效果是**数据** —— ⚠️ 加一种效果只要加一个枚举值
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemEffectTest,
	"XW.Items.Effects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemEffectTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWItemTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	const FPersonHandle Who = Civ->People[0];

	const FName Def = XWItemTest::AnyAppeasementDef();

	auto Make = [&](float Absorb, float Recovery)
	{
		const FItemHandle H = XWItems::Create(World, Def, FItemLocation::OnPerson(Who));
		FItemInstance* It = World.Items.Find(H);
		It->Effects.Add({ EItemEffect::DivinityAbsorption, Absorb, NAME_None });
		It->Effects.Add({ EItemEffect::ReasonRecovery, Recovery, NAME_None });
		return H;
	};

	const FItemHandle A = Make(2.0f, 0.5f);
	Make(3.0f, 0.25f);

	TestEqual(TEXT("★ 单件的效果读得出来"),
		XWItems::GetEffect(World, A, EItemEffect::DivinityAbsorption), 2.0f);

	TestEqual(TEXT("★★⭐ 身上所有道具**自动求和** —— "
		"⚠️ 调用方从此不关心效果存在哪个字段里"),
		XWItems::SumEffectOn(World, Who, EItemEffect::DivinityAbsorption), 5.0f);

	TestEqual(TEXT("★ 另一项互不干扰"),
		XWItems::SumEffectOn(World, Who, EItemEffect::ReasonRecovery), 0.75f);

	TestEqual(TEXT("★ 没有的效果是 0，⚠️ 不是报错"),
		XWItems::SumEffectOn(World, Who, EItemEffect::DivinityCapacity), 0.0f);

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐ 容量：⚠️ 人的携带上限与城的宫殿格子**是同一个问题**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemCapacityTest,
	"XW.Items.Capacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemCapacityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWItemTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	const FPersonHandle Who = Civ->People[0];

	const FName Def = XWItemTest::AnyAppeasementDef();
	const int32 Limit = World.GatheringParams.CarryLimit;

	TestEqual(TEXT("★ 道具栏上限沿用采集那边的数 —— ⚠️ 没有第二个数"),
		XWItems::GetCapacity(World, FItemLocation::OnPerson(Who)), Limit);

	for (int32 Index = 0; Index < Limit; ++Index)
	{
		XWItems::Create(World, Def, FItemLocation::OnPerson(Who));
	}

	{
		const FItemHandle Spare =
			XWItems::Create(World, Def, FItemLocation::OnTile(100));

		TestFalse(TEXT("★★⭐ 道具栏**满了就放不下** —— "
			"⚠️ MoveTo 会查容量，⭐ 而不是让调用方自己记得查"),
			XWItems::MoveTo(World, Spare, FItemLocation::OnPerson(Who)));
	}

	TestEqual(TEXT("★ 地上**不限** —— ⚠️ -1 表示没有上限"),
		XWItems::GetCapacity(World, FItemLocation::OnTile(100)), -1);

	// --- ⭐⭐ 特质不占格子 ---
	{
		const int32 Used = XWItems::GetUsedSlots(World, FItemLocation::OnPerson(Who));

		const FItemHandle Trait = XWItems::Create(World,
			XWItemTest::AnyTraitDef(), FItemLocation::OnPerson(Who));

		TestTrue(TEXT("★★⭐ 道具栏满了，**特质照样揣得下** —— "
			"⚠️ 它 SlotCost = 0，⭐ 而那正是「特质不该和安抚物抢格子」"),
			Trait.IsSet() && XWItems::MoveTo(World, Trait,
				FItemLocation::OnPerson(Who)));

		TestEqual(TEXT("★ 占用的格子数没变"),
			XWItems::GetUsedSlots(World, FItemLocation::OnPerson(Who)), Used);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⭐⭐⭐ 死亡掉落 —— ⚠️ 那个实测 50 点的洞
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemDeathDropTest,
	"XW.Items.DeathDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemDeathDropTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWItemTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);

	// ⭐ 找一个**站在地图上**的人
	FPersonHandle OnMap;
	for (FPersonHandle Each : Civ->People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Each);
		if (Person && Person->IsOnMap()) { OnMap = Each; break; }
	}
	if (!TestTrue(TEXT("得有一个站在地图上的人"), OnMap.IsSet())) { return false; }

	const int32 DeathTile = World.GetEntities().FindPerson(OnMap)->TileIndex;

	{
		const FItemHandle Item = XWItems::Create(World,
			XWItemTest::AnyAppeasementDef(), FItemLocation::OnPerson(OnMap));
		World.Items.Find(Item)->StoredReason = World.GetReasonPool().Withdraw(50.0f);
	}

	XWItems::DropAllOnDeath(World, OnMap, FPersonHandle());

	// --- ⭐⭐ 东西掉在他死的那一格 ---
	{
		TArray<FItemHandle> OnGround;
		XWItems::GetOnTile(World, DeathTile, OnGround);

		if (TestEqual(TEXT("★★★⭐ 东西**掉在他死的那一格**"
			"（2026-09-07 用户定：③甲）—— ⭐⭐ 战场上从此有战利品"),
			OnGround.Num(), 1))
		{
			TestEqual(TEXT("★★ 那 50 点理性**还挂在账上**"),
				World.Items.Find(OnGround[0])->StoredReason, 50.0f);
		}
	}

	// --- ⭐⭐ 不在地图上的人 → 销毁，⚠️ 但理性要还回去 ---
	{
		FPersonHandle InCity;
		for (FPersonHandle Each : Civ->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Each);
			if (Person && !Person->IsOnMap()) { InCity = Each; break; }
		}

		if (InCity.IsSet())
		{
			const FItemHandle Item = XWItems::Create(World,
				XWItemTest::AnyAppeasementDef(), FItemLocation::OnPerson(InCity));
			World.Items.Find(Item)->StoredReason =
				World.GetReasonPool().Withdraw(30.0f);

			const float Pool = World.GetReasonPool().GetAvailable();

			XWItems::DropAllOnDeath(World, InCity, FPersonHandle());

			TestEqual(TEXT("★★★⭐ 不在地图上 → **销毁并归还理性** —— "
				"⚠️⚠️ 这一支就是那个 50 点漏洞的正解"),
				World.GetReasonPool().GetAvailable(), Pool + 30.0f);
		}
	}

	// --- ⭐⭐ 特质：转给杀死者，⚠️ 而且是**携带**不是容纳 ---
	{
		FPersonHandle Victim;
		FPersonHandle Slayer;
		for (FPersonHandle Each : Civ->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Each);
			if (!Person) { continue; }
			if (!Victim.IsSet()) { Victim = Each; }
			else if (!Slayer.IsSet()) { Slayer = Each; break; }
		}

		if (Victim.IsSet() && Slayer.IsSet())
		{
			const FItemHandle Trait = XWItems::Create(World,
				XWItemTest::AnyTraitDef(), FItemLocation::ContainedBy(Victim));

			XWItems::DropAllOnDeath(World, Victim, Slayer);

			const FItemInstance* It = World.Items.Find(Trait);
			if (TestNotNull(TEXT("特质还在"), It))
			{
				TestEqual(TEXT("★★★⭐ 特质**转给了杀死者**"),
					(int32)It->Where.Place, (int32)EItemPlace::Person);

				TestEqual(TEXT("★★ 转到了他手上"), It->Where.Person, Slayer);

				TestNotEqual(TEXT("★★⭐ ⚠️ 而且是**携带**，不是容纳 —— "
					"⭐ 「拿到 ≠ 容纳」"),
					(int32)It->Where.Place, (int32)EItemPlace::Contained);
			}
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
