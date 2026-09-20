// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Pantheon.h"
#include "World/PathwayTraining.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 途径技能 · 养成 · 沐浴神恩（M6.3-3）
 * ============================================================================
 *
 * > 用户 2026-09-04：
 * >   「途径技能其实**每个途径是固定的**，特色区域的作用是**加速**角色途径养成。
 * >    途径提升就获得新的途径技能，但是途径提升之前需要在**特色区域沐浴神恩**，
 * >    所以会决定角色的途径走向。」
 *
 * ⭐⭐ 两条最要紧的：
 *
 *   1. **技能来自「突破」，不是来自「熬回合」。**
 *      ⚠️ 我原本要做成"在专家岗上待够回合就学到技能" —— 那样技能会
 *         **自己长出来**，玩家没有任何决策。
 *
 *   2. ⭐ **日常养成到处都能进行，特色区域只是更快；
 *      但沐浴神恩必须在特色区域。**
 *      ⚠️ 这两件事**不一样**，混成一件的话，没建特色区域的文明会
 *         **完全无法培养** —— 而用户明确说了到处都能进行。
 * ============================================================================
 */

namespace XWSkillTest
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
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 3);
		World.StartGame();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 技能表：8 途径 × 6 阶段 × （1 被动 + 2 主动）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwaySkillTableTest,
	"XW.Pathway.SkillTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwaySkillTableTest::RunTest(const FString& Parameters)
{
	const TArray<FPathwayDef>& All = XWPantheonContent::GetPathways();

	// ⭐⭐ M6.6 起，途径表里有**两类**：配全的，和**故意只配了名字**的。
	//
	// ⚠️⚠️ 这个测试原本写死了「八条途径 × 144 个技能」——
	//    ⭐ 加进五位极简占位的外神那一刻它就红了，**而它红得对**：
	//       它拦住的正是"表长大了，可没人回来看这些断言还成不成立"。
	//
	// ⭐ 现在两头都断言：
	//    正式的**必须配全**；⚠️ 占位的**必须真的是空的** —— 配了一半也是错。
	int32 Authored = 0;
	int32 Stubs = 0;
	for (const FPathwayDef& Def : All)
	{
		(Def.bContentStub ? Stubs : Authored) += 1;
	}
	AddInfo(FString::Printf(TEXT("    途径 %d 条：配全 %d，⏳ 占位 %d"),
		All.Num(), Authored, Stubs));

	TSet<FName> AllIds;
	TSet<FString> AllNames;
	int32 Total = 0;

	for (const FPathwayDef& Def : All)
	{
		// --- ⏳ 占位的那几条：**必须整条都是空的** ---
		//
		// ⚠️ 这不是"跳过"。⭐ 一条占位途径要是被配了一半，
		//    那多半是有人开了个头就忘了 —— 而没有这个断言的话，
		//    ⚠️ 它会一直半配着，谁也不知道。
		if (Def.bContentStub)
		{
			for (int32 Level = 0; Level < 6; ++Level)
			{
				const FSequenceAbility& Ability =
					Def.Ranks[(int32)ESequenceRank::LowExtraordinary + Level];

				for (int32 Slot = 0; Slot < GetSkillsPerRank(); ++Slot)
				{
					TestFalse(
						FString::Printf(
							TEXT("★★ 「%s」是⏳占位途径，第 %d 阶第 %d 个技能"
								 "**不该**被配上 —— 配了一半比全空更糟"),
							*Def.DisplayName, Level + 1, Slot),
						Ability.Skills[Slot].IsValid());
				}
			}
			continue;
		}

		for (int32 Level = 0; Level < 6; ++Level)
		{
			const int32 RankIndex = (int32)ESequenceRank::LowExtraordinary + Level;
			const FSequenceAbility& Ability = Def.Ranks[RankIndex];

			int32 Passive = 0;
			int32 Active = 0;

			for (int32 Slot = 0; Slot < GetSkillsPerRank(); ++Slot)
			{
				const FPathwaySkill& Skill = Ability.Skills[Slot];

				if (!TestTrue(
					FString::Printf(TEXT("★ 「%s」的「%s」第 %d 个技能要配上"),
						*Def.DisplayName, *Ability.Title, Slot),
					Skill.IsValid()))
				{
					continue;
				}

				TestFalse(TEXT("★ 技能名不能为空"), Skill.Name.IsEmpty());

				// ⚠️ id 必须唯一 —— ⭐ 重了的话「已经学过这个技能」会误判，
				//    而那**不报错**，只是有人莫名其妙少学一个技能。
				TestFalse(
					FString::Printf(TEXT("★★ 技能 id「%s」重复了"), *Skill.Id.ToString()),
					AllIds.Contains(Skill.Id));
				AllIds.Add(Skill.Id);

				AllNames.Add(Skill.Name);
				++Total;

				(Skill.Kind == ESkillKind::Passive) ? ++Passive : ++Active;
			}

			// ⭐⭐ 用户定死的形状：**1 被动 2 主动**
			TestEqual(
				FString::Printf(TEXT("★★ 「%s·%s」应当是 1 被动"),
					*Def.DisplayName, *Ability.Title), Passive, 1);
			TestEqual(
				FString::Printf(TEXT("★★ 「%s·%s」应当是 2 主动"),
					*Def.DisplayName, *Ability.Title), Active, 2);
		}

		// ⚠️ 凡人与神那两级**不该有**技能 —— 途径技能从初阶非凡者才开始
		TestFalse(TEXT("★ 凡人没有途径技能"),
			Def.Ranks[(int32)ESequenceRank::Mortal].Skills[0].IsValid());
		TestFalse(TEXT("★ 「神」那一级没有途径技能"),
			Def.Ranks[(int32)ESequenceRank::God].Skills[0].IsValid());
	}

	// ⭐ 期望值**从表里算**，不再写死 —— ⚠️ 写死的话，
	//    每加一位配全的神都要有人记得回来改这个数字。
	const int32 Expected = Authored * 6 * GetSkillsPerRank();
	TestEqual(
		FString::Printf(TEXT("★★ 配全的 %d 条途径 × 6 × 3 = %d 个技能"),
			Authored, Expected),
		Total, Expected);

	// ⚠️⚠️ **名字也不该有重复**（id 唯一只是技术层面的）——
	//    ⭐ 两条途径出现同名技能，玩家在面板上根本分不出来是哪一个。
	AddInfo(FString::Printf(TEXT("    %d 个技能，%d 个不同的名字"),
		Total, AllNames.Num()));
	TestEqual(
		TEXT("★★ 技能名**互不重复** —— 重名的话玩家在面板上分不出来"),
		AllNames.Num(), Expected);

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 养成：到处都能涨，特色区域更快
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwayTrainingTest,
	"XW.Pathway.Training",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwayTrainingTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSkillTest::Build(World);

	// 找一位有信徒的神，看它的特色区域替换哪个标准区域
	FGodHandle GodHandle;
	World.GetGods().ForEachGod(
		[&GodHandle](FGodHandle Handle, const FGod& God)
		{
			if (!GodHandle.IsSet() && God.BelieverCivilization.IsSet() && !God.bIsPlayerGod)
			{
				GodHandle = Handle;
			}
		});
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilizationHandle Civ =
		World.GetGods().Find(GodHandle)->BelieverCivilization;
	const EDistrictType UniqueType = World.GetUniqueDistrictTypeOf(Civ);

	// 种城
	FCityHandle City;
	{
		const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
		const TArray<FPersonHandle> People = Data->People;
		for (FPersonHandle Candidate : People)
		{
			const FPerson* At = World.GetEntities().FindPerson(Candidate);
			if (!At || !At->IsOnMap()) { continue; }
			const int32 Site = At->TileIndex;
			for (FPersonHandle Other : People)
			{
				if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
			}
			City = World.FoundCityAt(Site, Civ, TEXT("养成测试城"));
			if (City.IsSet()) { break; }
		}
	}
	if (!TestTrue(TEXT("先得有一座城"), City.IsSet())) { return false; }

	// --- ⭐ 先在**普通**区域上岗：进度照样涨 ---
	//     ⚠️ 这一条守的是「日常养成到处都能进行」——
	//     ⭐ 写成"只有特色区域才涨"的话，没建特色区域的文明就彻底培养不了人。
	{
		// 挑一个**不是**它特色区域的类型
		const EDistrictType Plain = (UniqueType == EDistrictType::Campus)
			? EDistrictType::HolySite : EDistrictType::Campus;

		FDistrictHandle District;
		const FCity* Data = World.GetCities().Find(City);
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Data->CenterTile, Neighbors);
		for (int32 Tile : Neighbors)
		{
			District = World.GetDistricts().PlaceDistrict(City, Tile, Plain,
				EBuildTrack::Normal, World.GetCities(), World.GetMap(),
				World.GetGrid(), World.DistrictParams);
			if (District.IsSet()) { break; }
		}
		if (!TestTrue(TEXT("先得有一个普通区域"), District.IsSet())) { return false; }

		// 给它一栋楼（专家位来自建筑）
		TArray<FName> Ids;
		XWBuilding::GetBuildingsFor(Plain, EBuildTrack::Normal, Ids);
		for (FName Id : Ids)
		{
			if (World.GetDistricts().AddBuilding(District, Id)) { break; }
		}
		if (!TestTrue(TEXT("普通区域得有专家位"),
			World.GetDistricts().GetSpecialistSlots(District) > 0)) { return false; }

		const FPersonHandle Who = World.GetCities().Find(City)->Citizens[0];
		World.GetDistricts().AssignSpecialist(District, Who, World.GetEntities());

		const float Before = World.GetEntities().FindPerson(Who)->PathwayProgress;
		XWPathway::TickTraining(World);
		const float After = World.GetEntities().FindPerson(Who)->PathwayProgress;

		AddInfo(FString::Printf(TEXT("    普通区域一回合：进度 %.1f → %.1f"), Before, After));

		TestEqual(
			TEXT("★★ **普通区域也涨**（用户定：日常养成到处都能进行）"),
			After, Before + World.PathwayTrainingParams.ProgressPerTurn, 0.001f);

		// --- ⚠️⚠️ 但在普通区域**沐浴不了神恩** ---
		TestEqual(
			TEXT("★★ 攒再多，在普通区域也沐浴不了神恩 —— 必须在特色区域"),
			(int32)XWPathway::BatheInGrace(Who, World),
			(int32)EGraceResult::NotInUniqueDistrict);

		World.GetDistricts().RemoveSpecialist(District, Who, World.GetEntities());

		// ⚠️⚠️ **把它拆掉，把区域名额腾出来。**
		//    ⭐ 名额是 ceil(人口/3)，3 个人只够一个区域 ——
		//       不腾的话下面建特色区域会失败，
		//       ⚠️ 而那会表现为"这局地形不合适"，把人引向完全错误的方向。
		World.GetDistricts().RemoveDistrict(District);
	}

	// --- ⭐⭐ 特色区域：涨得更快 + 能沐浴神恩 ---
	{
		FDistrictHandle Unique;
		const FCity* Data = World.GetCities().Find(City);
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(Data->CenterTile, 2, Spiral);

		// ⚠️ 特色区域替换的可能是港口这类挑地形的 —— 多试几格
		for (int32 Tile : Spiral)
		{
			Unique = World.GetDistricts().PlaceDistrict(City, Tile, UniqueType,
				EBuildTrack::Normal, World.GetCities(), World.GetMap(),
				World.GetGrid(), World.DistrictParams);
			if (Unique.IsSet()) { break; }
		}

		// ⚠️ 地形不允许就跳过这一段，但**说出来** ——
		//    ⭐ 静默跳过的测试与通过的测试长得一模一样。
		if (!Unique.IsSet())
		{
			// ⚠️⚠️ **不再静默跳过**：跳过的测试与通过的测试长得一模一样。
			//    ⭐ 建不出来就是建不出来，让它红 —— 测试自己该把场面搭好。
			TestTrue(FString::Printf(
				TEXT("★★ 测试要自己把「%s」（替换 %s）建出来"),
				*World.GetDistrictNameFor(Civ, UniqueType),
				GetDistrictTypeName(UniqueType)), false);
			return false;
		}

		// ⭐ 盖上途径，它才算特色区域
		World.StampUniqueDistricts();
		if (!TestTrue(TEXT("★★ 它应当被认成特色区域"),
			World.GetDistricts().Find(Unique)->IsUniqueDistrict())) { return false; }

		TArray<FName> Ids;
		XWBuilding::GetBuildingsFor(UniqueType, EBuildTrack::Normal, Ids);
		for (FName Id : Ids)
		{
			if (World.GetDistricts().AddBuilding(Unique, Id)) { break; }
		}
		if (World.GetDistricts().GetSpecialistSlots(Unique) <= 0)
		{
			AddInfo(TEXT("    ⚠️ 这种区域没有可建的楼（没有专家位），后半段跳过"));
			return true;
		}

		const FPersonHandle Who = World.GetCities().Find(City)->Citizens[0];
		World.GetDistricts().AssignSpecialist(Unique, Who, World.GetEntities());

		const float Before = World.GetEntities().FindPerson(Who)->PathwayProgress;
		XWPathway::TickTraining(World);
		const float After = World.GetEntities().FindPerson(Who)->PathwayProgress;

		const float Expected = World.PathwayTrainingParams.ProgressPerTurn
			* World.PathwayTrainingParams.UniqueDistrictMultiplier;

		AddInfo(FString::Printf(TEXT("    特色区域一回合：进度 +%.1f（普通是 +%.1f）"),
			After - Before, World.PathwayTrainingParams.ProgressPerTurn));

		TestEqual(TEXT("★★ 特色区域**加速**养成（用户定）"),
			After - Before, Expected, 0.001f);

		// --- ⭐⭐ 攒够了就能沐浴神恩 ---
		World.GetEntities().FindPerson(Who)->PathwayProgress =
			World.PathwayTrainingParams.GraceThreshold;

		TestEqual(TEXT("★★ 在特色区域、攒够了 → 沐浴神恩"),
			(int32)XWPathway::BatheInGrace(Who, World), (int32)EGraceResult::Ok);
		TestTrue(TEXT("★ 门开了"),
			World.GetEntities().FindPerson(Who)->bBathedInGrace);

		// ⚠️ 不能重复沐浴
		TestEqual(TEXT("★ 沐浴过就不能再沐浴"),
			(int32)XWPathway::BatheInGrace(Who, World),
			(int32)EGraceResult::AlreadyBathed);

		// --- ⚠️ 沐浴过还不够 —— 还要神性与理性 ---
		{
			FPerson* Person = World.GetEntities().FindPerson(Who);
			Person->BoundReason = 0.0f;
			Person->CurrentReason = 0.0f;

			TestFalse(
				TEXT("★★ 沐浴过**不等于**能突破 —— 神性与理性还得够"),
				XWPathway::CanBreakThrough(Who, World));

			Person->BoundReason = World.PathwayTrainingParams.BreakthroughDivinity;
			Person->CurrentReason = World.PathwayTrainingParams.BreakthroughReason;

			TestTrue(TEXT("★★ 三样都齐了 → 可以突破（⏳ 突破本身在 M6.5）"),
				XWPathway::CanBreakThrough(Who, World));
		}

		// --- ⭐ 授予技能（⏳ 调用方是 M6.5 的突破）---
		{
			const int32 Granted = XWPathway::GrantSkillsForRank(
				Who, ESequenceRank::LowExtraordinary, World);

			TestEqual(TEXT("★★ 一级给 3 个技能（1 被动 2 主动）"), Granted, 3);

			// ⚠️ 再给一次不该重复
			TestEqual(TEXT("★ 已经有的不重复给"),
				XWPathway::GrantSkillsForRank(Who, ESequenceRank::LowExtraordinary, World), 0);

			TArray<FPathwaySkill> Known;
			XWPathway::GetKnownSkills(Who, World, Known);
			TestEqual(TEXT("★ 查得到这 3 个"), Known.Num(), 3);

			FString List;
			for (const FPathwaySkill& Skill : Known)
			{
				List += FString::Printf(TEXT("%s(%s) "),
					*Skill.Name, GetSkillKindName(Skill.Kind));
			}
			AddInfo(FString::Printf(TEXT("    学到：%s"), *List));
		}
	}

	return true;
}

// ---------------------------------------------------------------------------
// 3. ⭐⭐ 半疯：跨途径容纳（M6.3-4）
// ---------------------------------------------------------------------------
/**
 * > 用户 2026-09-04：「半疯就是让 **LLM 人格变得疯狂偏执，但是还可以有限交流**，
 * >   这个可以让 LLM 发挥。」
 *
 * ⭐⭐ 所以半疯**不是数值状态**，是**人格描述** ——
 *    ⏳ 效果全在 M10，这里只做**标记 + 触发**。
 *
 * ⚠️⚠️ 于是有个风险要盯住：一个既没有机械后果、又看不见的状态，
 *    在 M10 之前就是**埋雷** —— 它可能早就判错了，而没有任何东西会告诉你。
 *    ⭐ 对策：面板上显示它，并且这里把**判定**测死。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwayMaddenTest,
	"XW.Pathway.Madden",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwayMaddenTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSkillTest::Build(World);

	FGodHandle GodHandle;
	World.GetGods().ForEachGod(
		[&GodHandle](FGodHandle Handle, const FGod& God)
		{
			if (!GodHandle.IsSet() && God.BelieverCivilization.IsSet() && !God.bIsPlayerGod)
			{
				GodHandle = Handle;
			}
		});
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FGod* God = World.GetGods().Find(GodHandle);
	const FCivilization* Civ =
		World.GetEntities().FindCivilization(God->BelieverCivilization);
	if (!TestTrue(TEXT("得有人"), Civ && Civ->People.Num() > 0)) { return false; }

	const FPersonHandle Who = Civ->People[0];
	const FName OwnPathway = World.GetPathwayOf(Who);

	// --- ⭐ 容纳**本途径**的东西：不会半疯 ---
	TestFalse(TEXT("★ 容纳本途径的东西不会半疯"),
		XWPathway::WouldMaddenBy(Who, OwnPathway, World));
	TestFalse(TEXT("★ 也不会落标记"),
		XWPathway::ContainFrom(Who, OwnPathway, World));

	// --- ⭐⭐ 犹格万能兼容：永远不半疯（L4-3）---
	//
	//   ⚠️ 这一条是**设定**，不是几何巧合 ——
	//   ⭐ `GetCoupling` 里对犹格显式返回 1，就是为了不让浮点误差把它变成 0.97。
	TestFalse(TEXT("★★ 容纳犹格的东西**永远不会半疯** —— 万能兼容（L4-3）"),
		XWPathway::WouldMaddenBy(Who, TEXT("Path.Yog"), World));

	// --- ⭐ 找一条**足够远**的途径，容纳它就会半疯 ---
	{
		FName FarPathway;
		float Worst = 1.0f;
		World.GetGods().ForEachGod(
			[&](FGodHandle Handle, const FGod& Other)
			{
				if (Handle == GodHandle || Other.bIsPlayerGod) { return; }

				const float Coupling =
					XWPantheon::GetCoupling(*World.GetGods().Find(GodHandle), Other,
						World.PantheonParams);
				if (Coupling < Worst)
				{
					Worst = Coupling;
					FarPathway = Other.Pathway;
				}
			});

		AddInfo(FString::Printf(TEXT("    离「%s」最远的是「%s」，耦合度 %.2f（阈值 %.2f）"),
			*OwnPathway.ToString(), *FarPathway.ToString(), Worst,
			World.PantheonParams.MaddenThreshold));

		if (!TestTrue(TEXT("得找得到一条更远的途径"), !FarPathway.IsNone()))
		{
			return false;
		}

		// ⚠️ 星图每局随机 —— ⭐ 所以这里不赌"最远的那条一定过阈值"，
		//    而是**把阈值调到它上面**，让判定本身被测到。
		//    ⭐ 「测试不该指望地图刚好给它想要的局面」，星图同理。
		World.PantheonParams.MaddenThreshold = Worst + 0.01f;

		TestTrue(TEXT("★★ 耦合度低于阈值 → 会半疯"),
			XWPathway::WouldMaddenBy(Who, FarPathway, World));

		TestTrue(TEXT("★★ 容纳之后**真的落了标记**"),
			XWPathway::ContainFrom(Who, FarPathway, World));

		const FPerson* Person = World.GetEntities().FindPerson(Who);
		TestTrue(TEXT("★ 半疯了"), Person->bMaddened);
		TestTrue(TEXT("★★ 记住了**是哪条途径**让他疯的 —— ⏳ M10 的人格提示要用"),
			Person->MaddenedBy == FarPathway);

		// ⚠️⚠️ 半疯**不是失控** —— 两者别合并
		TestFalse(
			TEXT("★★ 半疯的人**没有失控** —— 失控是不再当容器，"
				 "半疯是还能说话，只是说的话不对劲"),
			Person->bRogue);

		// ⚠️ 再容纳一次别的，来源**不被覆盖**
		{
			FName Another;
			World.GetGods().ForEachGod(
				[&](FGodHandle Handle, const FGod& Other)
				{
					if (Another.IsNone() && Handle != GodHandle && !Other.bIsPlayerGod
						&& Other.Pathway != FarPathway)
					{
						Another = Other.Pathway;
					}
				});

			World.PantheonParams.MaddenThreshold = 1.0f;   // 让什么都会半疯
			XWPathway::ContainFrom(Who, Another, World);

			TestTrue(
				TEXT("★★ 来源保留**第一次**的 —— 改成最后一次会让"
					 "「他是怎么疯的」变得模糊，而 M10 的人格提示要靠它"),
				World.GetEntities().FindPerson(Who)->MaddenedBy == FarPathway);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
