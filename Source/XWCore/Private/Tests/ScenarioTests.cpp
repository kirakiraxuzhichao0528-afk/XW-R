// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试（ER-6-11d d2，用户 2026-09-29 定甲）：`Content/XW/Data/Scenarios/*.json`，一个文件一个场景。
// 一小块铺平的地图 + 写死的人 + 一串动作与检查，对不上就报是哪个场景的第几步。加场景不用重新编译。
// 格式见规格 12「场景测试」。

#include "Movement/MovementRules.h"
#include "Core/XWText.h"
#include "Misc/AutomationTest.h"
#include "World/Adam.h"
#include "World/Nyarlathotep.h"
#include "World/Governor.h"
#include "World/CityYields.h"
#include "World/Interests.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Family.h"
#include "World/Era.h"
#include "World/Kin.h"
#include "World/Stances.h"
#include "World/BattleState.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"

#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "MapGen/MapGenerator.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "Entity/BuildingTypes.h"
#include "World/ProductionQueue.h"
#include "World/LandmarkTypes.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Cases.h"
#include "World/Observation.h"
#include "World/CivilizationBirth.h"
#include "Entity/DistrictRegistry.h"
#include "World/BuildingTiles.h"
#include "World/MoveOrders.h"
#include "World/Projects.h"
#include "Progress/CivilizationProgress.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Improving.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Crafting.h"
#include "World/AppeasementTypes.h"
#include "World/Exploration.h"
#include "World/ExplorationContent.h"
#include "World/CityBorders.h"
#include "World/Loyalty.h"
#include "World/Serenity.h"
#include "Entity/GodTypes.h"
#include "Entity/GodRegistry.h"
#include "Entity/DistrictTypes.h"
#include "World/TradeRoutes.h"
#include "World/CityGrowth.h"
#include "World/Items.h"
#include "World/EquipmentTypes.h"
#include "World/Wonders.h"
#include "World/Equipping.h"
#include "World/SkillSlots.h"
#include "World/SignatureSkills.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/YieldTypes.h"
#include "World/ImprovementTypes.h"
#include "Entity/CivilizationTypes.h"
#include "World/DivinityFlow.h"
#include "World/ResourceTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Pantheon.h"
#include "World/YogStart.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/Experience.h"
#include "World/PlayerEvents.h"
#include "World/Diplomacy.h"
#include "World/Modifiers.h"
#include "World/Territory.h"
#include "World/Regime.h"
#include "World/Authority.h"
#include "World/Edicts.h"
#include "World/Factions.h"
#include "World/Memorials.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Institutions.h"
#include "World/Policies.h"
#include "World/Revenue.h"
#include "World/CityPlans.h"
#include "World/Gaze.h"
#include "World/Oracles.h"
#include "World/DivineState.h"
#include "World/Missionary.h"
#include "World/OuterGods.h"
#include "World/Disasters.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Assassination.h"
#include "World/Bonds.h"
#include "World/SkillResearch.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Core/XWParams.h"
#include "World/SimStats.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Core/XWLog.h"
#include "World/Sequence.h"

namespace XWScenario
{
	/** 点亮一颗星连同它没点亮的前置（开局 CivSetup 的 Unlock 与步骤 Light 共用） */
	void ScenarioLightStar(FXWWorld& World, FCivilization& Civ, FName Id)
	{
		const FProgressNode* Node = World.GetTrees().FindNode(Id);
		if (!Node || Civ.Progress.HasResearched(Id)) { return; }
		for (FName Pre : Node->Prerequisites) { ScenarioLightStar(World, Civ, Pre); }
		Civ.Progress.Researched.Add(Id);
	}

	struct FRun
	{
		FXWWorld World;
		TMap<FString, FPersonHandle> People;   // 场景里的 Id → 人
		TMap<FString, FCityHandle> Cities;     // 场景里的城名 → 城
		TArray<FCivilizationHandle> CivList;   // 文明序号 → 文明
		TMap<FString, FItemHandle> Maps;       // 场景里的图名 → 秘藏神启（ER-6-11g pre-2；L5d 起指向落叶之地）
		TMap<FString, int32> Sites;            // 场景里的名字 → 探索点 Id（第一版落地 L5d）
		TMap<FString, FItemHandle> Items;      // 场景里的东西名 → 道具（ER-6-11g pre-3）
		TArray<FString> Errors;
		FString Name;
		FRunReport LastCast;   // 上一次 Cast 的执行报告
		XWCombat::FActReport LastAct;   // 上一次 Attack（出手）的报告
		TMap<FString, float> Marks;     // Mark 记下的神性

		void Fail(int32 Step, const FString& Why) { Errors.Add(FString::Printf(TEXT("'%s' step %d: %s"), *Name, Step + 1, *Why)); }

		FPersonHandle Get(const FString& Id) const { const FPersonHandle* H = People.Find(Id); return H ? *H : FPersonHandle(); }
		FPerson* Person(const FString& Id) { return World.GetEntities().FindPerson(Get(Id)); }
		FString NameOf(FPersonHandle H) const
		{
			for (const TPair<FString, FPersonHandle>& P : People) { if (P.Value == H) { return P.Key; } }
			return TEXT("?");
		}
	};

	/** 这座城成长所需食物（含教义 · 新生，与世界结算同一条路：GetFoodRequiredForNextPop + 效果骨架 GrowthFoodPct） */
	float FoodToGrow(FRun& Run, FCityHandle CityHandle)
	{
		const FCity* City = Run.World.GetCities().Find(CityHandle);
		if (!City) { return 0.0f; }
		return XWCityGrowth::GetFoodRequiredForNextPop(City->Citizens.Num(), Run.World.GrowthParams,
			XWModifiers::Get(Run.World, FModifierTarget::OfCity(CityHandle), TEXT("GrowthFoodPct")).Percent);
	}

	/** 城的几项数（ER-6-11f b2）：与世界结算走同一个函数 */
	const TArray<const TCHAR*>& CityStatNames()
	{
		static const TArray<const TCHAR*> Names = { TEXT("Serenity"), TEXT("Identity"), TEXT("Housing"), TEXT("BorderCulture"), TEXT("EngagedRecovery"), TEXT("Repair"), TEXT("WallReduction") };
		return Names;
	}

	/** 人的几项数（ER-6-11f b3，Mark 时都记下）：Preach 布道 / Resist 对外神的抵御 / Divinity / MissionTurns 传教回合 / LoyaltyTarget 对本国君主的忠诚目标（5c） */
	const TArray<const TCHAR*>& PersonStatNames()
	{
		static const TArray<const TCHAR*> Names = { TEXT("Preach"), TEXT("Resist"), TEXT("MissionTurns"), TEXT("Divinity"), TEXT("LoyaltyTarget") };
		return Names;
	}

	float PersonStat(FRun& Run, FPersonHandle H, const FString& Stat)
	{
		const FPerson* P = Run.World.GetEntities().FindPerson(H);
		if (!P) { return 0.0f; }
		if (Stat == TEXT("Preach")) { return XWMissionary::GetPreach(Run.World, H); }
		if (Stat == TEXT("Resist")) { return XWMissionary::GetFaithResist(Run.World, H, FGodHandle()); }
		if (Stat == TEXT("Divinity")) { return P->GetHeldDivinity(); }
		if (Stat == TEXT("LoyaltyTarget")) { return P->Civilization.IsSet() ? XWStances::GetLoyaltyTarget(Run.World, H, Run.World.GetRulerOf(P->Civilization)) : 0.0f; }
		return (float)XWMissionary::GetMissionTurns(Run.World, H);
	}

	float CityStat(FRun& Run, FCityHandle City, const FString& Stat)
	{
		if (Stat == TEXT("Serenity")) { return XWSerenity::ComputeCitySerenity(City, Run.World).GetTotal(); }
		if (Stat == TEXT("Identity")) { return XWLoyalty::GetCityCare(City, Run.World).GetTotal(); }   // 本国照料：本城的人对本国认同每年 +几（1e-2b）
		if (Stat == TEXT("Housing")) { return XWCityGrowth::ComputeCityHousing(Run.World, City); }
		if (Stat == TEXT("BorderCulture")) { return XWBorders::GetCultureCost(Run.World, City); }
		if (Stat == TEXT("EngagedRecovery")) { return XWCombat::GetCityEngagedRecoveryPct(Run.World, City); }
		if (Stat == TEXT("Repair")) { return XWImprove::GetRepairCost(Run.World, City); }
		if (Stat == TEXT("WallReduction")) { return XWCityDefense::GetWallReduction(Run.World, City) * 100.0f; }
		return 0.0f;
	}

	bool FindAttackResult(const FString& Text, EAttackResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoAttacker"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NoAttacksLeft"),
			TEXT("NoTarget"), TEXT("NotHostile"), TEXT("OutOfRange"), TEXT("CliffBlocked"), TEXT("NotYourTurn"), TEXT("NothingToDo"), TEXT("CityDefenseEmpty"), TEXT("CityCannotShoot") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EAttackResult::Num, "EAttackResult name table must change together with the enum");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = (EAttackResult)I; return true; } }
		return false;
	}

	bool FindFallenResult(const FString& Text, EFallenActionResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoActor"), TEXT("NotOnMap"), TEXT("ActorDown"), TEXT("NoAttacksLeft"), TEXT("NoFallen"),
			TEXT("NotDowned"), TEXT("NotSameTile"), TEXT("NotHostile"), TEXT("NotFriendly"), TEXT("NoCity"), TEXT("NotYourTurn") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EFallenActionResult::Num, "EFallenActionResult name table must change together with the enum");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = (EFallenActionResult)I; return true; } }
		return false;
	}

	/** [列, 行] → 格号 */
	int32 TileAt(FRun& Run, const FJsonObject& S, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* T = nullptr;
		if (!S.TryGetArrayField(Field, T) || T->Num() != 2) { return INDEX_NONE; }
		return Run.World.GetGrid().ToIndex(FHexOffset((int32)(*T)[0]->AsNumber(), (int32)(*T)[1]->AsNumber()));
	}

	/** 城里第一格能放楼的空地（本城领土按格号、不是城心、没有楼和神迹、是陆地不是山、没排着在建的）；没有返回 INDEX_NONE（2.0 落地 B5） */
	int32 FreeBuildingTile(FRun& Run, FCityHandle CityHandle)
	{
		const FCity* City = Run.World.GetCities().Find(CityHandle);
		if (!City) { return INDEX_NONE; }
		TArray<int32> Owned = City->OwnedTiles;
		Owned.Sort();
		for (int32 T : Owned)
		{
			const FTile& Tile = Run.World.GetMap().GetTile(T);
			if (T == City->CenterTile || Run.World.GetDistricts().HasDistrictAt(T) || Run.World.GetMap().HasConstructedWonder(T) || Run.World.GetCities().IsTileReserved(T)) { continue; }
			if (Tile.IsWater() || Tile.Elevation == EElevationType::Mountains || Tile.Landmark.IsValid()) { continue; }
			return T;
		}
		return INDEX_NONE;
	}

	/** 场景摆楼（不查放置规则）：这条线已有就原地换成这一级；没有就放在 At（INDEX_NONE = 自己挑一格空地）。王座不占格（首都就有） */
	bool PutBuilding(FRun& Run, FCityHandle City, FName Id, int32 At)
	{
		const FBuildingDef* Def = XWBuilding::Find(Id);
		if (!Def) { return false; }
		if (Id == XWBuildingTiles::GetPalaceId()) { return true; }   // 王座就是首都
		FDistrictRegistry& Districts = Run.World.GetDistricts();
		const FDistrictHandle Line = Districts.FindLine(City, Def->Line);
		if (FDistrict* D = Districts.Find(Line)) { D->Building = Id; return true; }
		FDistrict New;
		New.TileIndex = At != INDEX_NONE ? At : FreeBuildingTile(Run, City);
		New.City = City;
		New.Building = Id;
		if (New.TileIndex != INDEX_NONE) { Run.World.GetCities().ClaimTile(City, New.TileIndex); }
		return Districts.AddPrebuiltDistrict(MoveTemp(New)).IsSet();
	}

	/** 场景直接给城挂的加成条目（骨架-领地 5-0 起，`CityModifier` 步骤）：一个场景一份，开场清空 */
	TArray<TPair<FCityHandle, TArray<FModifierEntry>>>& ScenarioModifiers() { static TArray<TPair<FCityHandle, TArray<FModifierEntry>>> M; return M; }

	void ProvideScenarioModifiers(const FXWWorld&, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::City) { return; }
		for (const TPair<FCityHandle, TArray<FModifierEntry>>& M : ScenarioModifiers())
		{
			if (M.Key != Target.City) { continue; }
			for (const FModifierEntry& E : M.Value)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				FModifierHit H;
				H.SourceKind = TEXT("Scenario");
				H.SourceId = TEXT("Scenario");
				H.Entry = E;
				Out.Add(MoveTemp(H));
			}
		}
	}
	FXWModifierProviderRegistrar GScenarioModifierProvider(&ProvideScenarioModifiers);

	/** 造世界：生成一张小图、按场景的文明数与人数生成人，然后整张图铺成同一层的草原平地，再把人摆好 */
	bool Build(FRun& Run, const FJsonObject& Json)
	{
		ScenarioModifiers().Reset();
		const TArray<TSharedPtr<FJsonValue>>* PeopleJson = nullptr;
		if (!Json.TryGetArrayField(TEXT("People"), PeopleJson)) { Run.Errors.Add(Run.Name + TEXT(": no People")); return false; }

		int32 CivCount = 2;
		Json.TryGetNumberField(TEXT("Civs"), CivCount);
		TArray<int32> PerCiv;
		PerCiv.SetNumZeroed(FMath::Max(CivCount, 1));
		for (const TSharedPtr<FJsonValue>& V : *PeopleJson)
		{
			if (V->AsObject()->HasField(TEXT("Monster"))) { continue; }   // 怪物不占文明的人（d4-a）
			const int32 C = (int32)V->AsObject()->GetNumberField(TEXT("Civ"));
			if (!PerCiv.IsValidIndex(C)) { Run.Errors.Add(FString::Printf(TEXT("%s: Civ %d is out of Civs range"), *Run.Name, C)); return false; }
			++PerCiv[C];
		}
		int32 MaxPerCiv = 1;
		for (int32 N : PerCiv) { MaxPerCiv = FMath::Max(MaxPerCiv, N); }
		// 每个文明按要建几座城多生成几个，建城时当开国者
		{
			TArray<int32> CityCount;
			CityCount.SetNumZeroed(PerCiv.Num());
			const TArray<TSharedPtr<FJsonValue>>* CitiesPre = nullptr;
			if (Json.TryGetArrayField(TEXT("Cities"), CitiesPre))
			{
				for (const TSharedPtr<FJsonValue>& V : *CitiesPre)
				{
					const int32 C = (int32)V->AsObject()->GetNumberField(TEXT("Civ"));
					if (CityCount.IsValidIndex(C)) { ++CityCount[C]; }
				}
			}
			for (int32 C = 0; C < PerCiv.Num(); ++C) { MaxPerCiv = FMath::Max(MaxPerCiv, PerCiv[C] + CityCount[C]); }
			MaxPerCiv = FMath::Max(MaxPerCiv, 1);
		}

		FMapGenParams Params;
		Params.Seed = 20260929;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = FMath::Max(CivCount, 2);
		// 场景生成完会把整张图铺平、清掉神迹，地形与神迹只影响开局放人：小图上少放神迹、不撒孤山台地，免得出生点被挤没（L9c 地图 M2 起神迹全放、间距 4）
		Params.LandmarkLandPerWonder = 1000;
		Params.MountainLoneShare = 0.0f;
		Params.MesaPerLand = 0.0f;
		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		Run.World.InitializeFromGeneration(Context, MaxPerCiv);
		Run.World.StartGame();
		Run.World.NextNestTurn = MAX_int32;   // 场景里巢穴不自动刷（要巢穴用 Nest / SeedNests；d4-d）

		// 铺平：整张图草原平地、第 1 层、没有坡、地貌、神迹、资源
		FWorldMap& Map = Run.World.GetMapMutable();
		FTileTerrace Flat;
		Flat.Tier = 1;
		for (int32 T = 0; T < Map.GetTileCount(); ++T)
		{
			Map.SetTerrain(T, ETerrainType::Grassland);
			Map.SetElevation(T, EElevationType::Flat);
			Map.SetFeature(T, EFeatureType::None);
			Map.SetLandmark(T, FLandmarkId());   // 神迹格上不能建城
			Map.SetResource(T, FResourceId());
			Map.SetTerrace(T, Flat);
		}

		// 生成的人按文明分组，全部先撤下地图
		TArray<FCivilizationHandle> Civs;
		Run.World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
		Run.CivList = Civs;
		// 规则兜底（AI 第 c 步）：场景默认关，写 "RuleAI": true 才开——老场景都按「没人自动下令」写的
		{
			bool bRuleAI = false;
			Json.TryGetBoolField(TEXT("RuleAI"), bRuleAI);
			Run.World.AIParams.bRuleAI = bRuleAI;
			// 老死（2.0 落地 B0：一回合一年，几十回合的场景里人会老死）：场景默认不老死，写 "OldAge": true 才照常
			bool bOldAge = false;
			Json.TryGetBoolField(TEXT("OldAge"), bOldAge);
			Run.World.bDebugNoOldAge = !bOldAge;
			// 角色词条（2.0 落地 B3-9）：场景默认不抽，写 "PersonaTags": true 才抽——词条带四维、忠诚等效果
			bool bPersonaTags = false;
			Json.TryGetBoolField(TEXT("PersonaTags"), bPersonaTags);
			Run.World.bDebugNoPersonaTags = !bPersonaTags;
			// 碎片剧情（玩家介入 A-3g2）：场景默认关，写 "Stories": true 才开——剧情表是游戏内容，会改场景里的人
			bool bStories = false;
			Json.TryGetBoolField(TEXT("Stories"), bStories);
			Run.World.bStoryEngine = bStories;
		}
		// 认知从零开始（AI b4）：场景世界是真生成的，生成时各文明的人在地图上刷过认知、留着「上次看到谁」；
		// 写 "FreshKnowledge": true 清掉，「认不认识别国」才只看场景里摆的。之后摆人时照常刷新
		{
			bool bFresh = false;
			if (Json.TryGetBoolField(TEXT("FreshKnowledge"), bFresh) && bFresh)
			{
				for (FCivilizationHandle H : Civs) { Run.World.GetKnowledgeSystemMutable().InitializeCivilization(H, Run.World.GetGrid().GetWidth(), Run.World.GetGrid().GetHeight()); }
			}
		}
		// 外交 w1：场景默认所有文明两两交战（旧场景都按「不同文明就会打」写的）；写 "Peace": true 表示开局和平
		{
			bool bPeace = false;
			Json.TryGetBoolField(TEXT("Peace"), bPeace);
			if (!bPeace)
			{
				for (int32 I = 0; I < Civs.Num(); ++I)
				{
					for (int32 J = I + 1; J < Civs.Num(); ++J) { XWDiplomacy::SetState(Run.World.GetEntities(), Civs[I], Civs[J], EDiplomaticState::War); }
				}
			}
		}
		// 文明信哪位神（ER-6-11f b1）：{"CivGods":{"0":"Path.Slumber"}}；被换掉的那位神给原来信它的文明（两边一起换，保持一对一）
		const TSharedPtr<FJsonObject>* CivGods = nullptr;
		if (Json.TryGetObjectField(TEXT("CivGods"), CivGods))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*CivGods)->Values)
			{
				const int32 CI = FCString::Atoi(*Pair.Key);
				FCivilization* Civ = Civs.IsValidIndex(CI) ? Run.World.GetEntities().FindCivilization(Civs[CI]) : nullptr;
				const FName Pathway(*Pair.Value->AsString());
				FGodHandle Want;
				Run.World.GetGods().ForEachGod([&Want, Pathway](FGodHandle H, const FGod& G) { if (G.Pathway == Pathway) { Want = H; } });
				if (!Civ || !Want.IsSet()) { Run.Errors.Add(Run.Name + TEXT(": bad CivGods ") + Pair.Key); return false; }
				const FGodHandle Old = Civ->PrimaryGod;
				if (Old == Want) { continue; }
				FGod* NewGod = Run.World.GetGods().Find(Want);
				FGod* OldGod = Run.World.GetGods().Find(Old);
				const FCivilizationHandle Other = NewGod->PrimaryBeliever;
				auto Swap = [](FCivilization& C, FGodHandle From, FGodHandle To) { C.PrimaryGod = To; for (FGodHandle& G : C.Gods) { if (G == From) { G = To; } } };
				Swap(*Civ, Old, Want);
				Civ->Pathway = Pathway;
				NewGod->PrimaryBeliever = Civs[CI];
				if (FCivilization* OtherCiv = Run.World.GetEntities().FindCivilization(Other))
				{
					Swap(*OtherCiv, Want, Old);
					if (OldGod) { OtherCiv->Pathway = OldGod->Pathway; OldGod->PrimaryBeliever = Other; }
				}
				else if (OldGod) { OldGod->PrimaryBeliever = FCivilizationHandle(); }
			}
		}
		TMap<FCivilizationHandle, TArray<FPersonHandle>> ByCiv;
		TArray<FPersonHandle> All;
		Run.World.GetEntities().ForEachPerson([&ByCiv, &All](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization.IsSet()) { ByCiv.FindOrAdd(P.Civilization).Add(H); All.Add(H); }
		});
		for (FPersonHandle H : All) { XWMovement::TakePersonOffMap(Run.World, H); }

		TArray<int32> Used;
		Used.SetNumZeroed(Civs.Num());
		TMap<FPersonHandle, FString> PendingCitizens;
		TSet<FPersonHandle> Taken;
		for (const TSharedPtr<FJsonValue>& V : *PeopleJson)
		{
			const FJsonObject& O = *V->AsObject();
			const FString Id = O.GetStringField(TEXT("Id"));
			FString Species;
			if (O.TryGetStringField(TEXT("Monster"), Species))
			{
				// 怪物：{"Id":"狼","Monster":"腐鬃狼","Tile":[列,行]}，可选 Divinity 改当前血
				const TArray<TSharedPtr<FJsonValue>>* MTile = nullptr;
				if (!O.TryGetArrayField(TEXT("Tile"), MTile) || MTile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" Tile must be [col, row]")); return false; }
				const int32 MIndex = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*MTile)[0]->AsNumber(), (int32)(*MTile)[1]->AsNumber()));
				const FMonsterDef* Def = XWMonsters::Find(FName(*Species));
				const FPersonHandle MH = Def ? XWMonsters::Spawn(Run.World, Def->Id, MIndex) : FPersonHandle();
				if (!MH.IsSet()) { Run.Errors.Add(Run.Name + TEXT(": monster ") + Id + TEXT(" (") + Species + TEXT(") could not spawn")); return false; }
				Run.People.Add(Id, MH);
				Taken.Add(MH);
				FPerson& M = *Run.World.GetEntities().FindPerson(MH);
				double MDiv = 0.0;
				if (O.TryGetNumberField(TEXT("Divinity"), MDiv)) { M.BoundReason = (float)MDiv; }
				continue;
			}
			const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
			const TArray<FPersonHandle>* Pool = Civs.IsValidIndex(C) ? ByCiv.Find(Civs[C]) : nullptr;
			if (!Pool || !Pool->IsValidIndex(Used[C])) { Run.Errors.Add(FString::Printf(TEXT("%s: civ %d generated too few people (wanted #%d)"), *Run.Name, C, Used[C] + 1)); return false; }
			const FPersonHandle H = (*Pool)[Used[C]++];
			Taken.Add(H);
			Run.People.Add(Id, H);

			FPerson& P = *Run.World.GetEntities().FindPerson(H);
			P.Name = Id;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { P.EquipBonus[A] = 0.0f; }
			const TSharedPtr<FJsonObject>* Attr = nullptr;
			if (O.TryGetObjectField(TEXT("Attr"), Attr))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Attr)->TryGetNumberField(GetAttributeId((EAttribute)A), Value)) { P.Attributes.Values[A] = (float)Value; }
				}
			}
			double Age = 0.0;   // 年龄（重做落地第 2 步收尾：家族场景排长幼、未成年）；不写 = 不动
			if (O.TryGetNumberField(TEXT("Age"), Age)) { P.Age = (int32)Age; }
			double Divinity = 50.0;
			O.TryGetNumberField(TEXT("Divinity"), Divinity);
			P.BoundReason = (float)Divinity;
			P.WoundedTroops = 0.0f;
			P.bIncapacitated = false;
			P.DownedTurn = INDEX_NONE;
			P.LastEngagedTurn = INDEX_NONE;
			FString RankName;   // 序列中文名（凡人 / 初阶非凡者 …；ER-6-11e a）
			if (O.TryGetStringField(TEXT("Rank"), RankName) && !XWData::FindEnumByName(RankName, &GetSequenceRankId, P.Rank))
			{
				Run.Errors.Add(Run.Name + TEXT(": unknown rank ") + RankName); return false;
			}
			int32 FaithCiv = -2;   // 信仰：文明序号 = 信那个文明的神；-1 = 没信仰；不写 = 不动（ER-6-11e b）
			if (O.TryGetNumberField(TEXT("Faith"), FaithCiv))
			{
				// 走立场入口（重做落地 1h）：信仰度与主信一起写，守信、主流信仰读的是信仰度
				if (FaithCiv < 0) { XWStances::SetBelief(Run.World, H, FGodHandle(), TEXT("Scenario")); }
				else if (const FCivilization* FC = Civs.IsValidIndex(FaithCiv) ? Run.World.GetEntities().FindCivilization(Civs[FaithCiv]) : nullptr) { XWStances::SetBelief(Run.World, H, FC->PrimaryGod, TEXT("Scenario")); }
				else { Run.Errors.Add(Run.Name + TEXT(": bad civ index in Faith")); return false; }
			}
			const TSharedPtr<FJsonObject>* Growth = nullptr;   // 成长直接写（{"智力":1.2}；ER-6-11g a）
			if (O.TryGetObjectField(TEXT("Growth"), Growth))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Growth)->TryGetNumberField(GetAttributeId((EAttribute)A), Value)) { P.Attributes.Growth[A] = (float)Value; }
				}
			}
			double Capacity = 0.0;   // 理性容量（差额从犹格池里取 / 还回去，守恒；ER-6-11g a）
			if (O.TryGetNumberField(TEXT("Capacity"), Capacity))
			{
				const float Delta = (float)Capacity - P.ReasonCapacity;
				if (Delta > 0.0f) { P.ReasonCapacity += Run.World.GetReasonPool().Withdraw(Delta); }
				else if (Delta < 0.0f) { Run.World.GetReasonPool().Deposit(-Delta); P.ReasonCapacity += Delta; }
			}
			// 神性上限（第一版落地 L5a-3）：写了 Cap 照写的（不低于当前神性）；不写 = 照旧的算法（下一阶门槛与理性取小，准神以上按准神门槛），
			// 当前神性高于它的照旧在第一次读血量时压回上限——这样 L5a 以前写的场景（血线、神性比例）不用逐个改
			{
				double Cap = 0.0;
				if (O.TryGetNumberField(TEXT("Cap"), Cap)) { P.DivinityCap = (float)FMath::Max(Cap, Divinity); }
				else
				{
					const ESequenceRank Next = P.Rank >= ESequenceRank::QuasiGod ? ESequenceRank::QuasiGod : (ESequenceRank)((int32)P.Rank + 1);
					P.DivinityCap = FMath::Min(GetDivinityThreshold(Next), P.ReasonCapacity);
				}
			}
			const TSharedPtr<FJsonObject>* Gear = nullptr;   // 装备加值缓存直接写（{"智力":5}）
			if (O.TryGetObjectField(TEXT("EquipBonus"), Gear))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Gear)->TryGetNumberField(GetAttributeId((EAttribute)A), Value)) { P.EquipBonus[A] = (float)Value; }
				}
			}
			for (int32 I = 0; I < FPerson::SkillSlotCount; ++I) { P.SkillSlots[I] = NAME_None; }
			const TArray<TSharedPtr<FJsonValue>>* Skills = nullptr;
			if (O.TryGetArrayField(TEXT("Skills"), Skills))
			{
				// 直接写槽（不走 Equip 的门槛检查）；写术式 Id（日语版 T-1e）
				for (int32 I = 0; I < Skills->Num() && I < FPerson::SkillSlotCount; ++I)
				{
					const FString Text = (*Skills)[I]->AsString();
					const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*Text));   // 构筑池或神赐术式（ER-6-11g c1）
					if (!Skill) { Run.Errors.Add(Run.Name + TEXT(": skill not found ") + Text); return false; }
					P.SkillSlots[I] = Skill->Id;
				}
			}
			P.AttacksLeft = Run.World.CombatParams.AttacksPerTurn;
			P.MaxMovement = XWMovement::ComputeMaxMovement(Run.World, P);   // 四维、序列都按场景写的定下来了，移动力上限跟着重算（2026-10-03）
			P.MovementLeft = P.MaxMovement;

			FString InCity;
			if (O.TryGetStringField(TEXT("InCity"), InCity))
			{
				PendingCitizens.Add(H, InCity);   // 一开始就在城里（市民）：建完城再收
				continue;
			}
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			if (!O.TryGetArrayField(TEXT("Tile"), Tile) || Tile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" Tile must be [col, row]")); return false; }
			const int32 Index = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			if (!XWMovement::PlacePersonAt(Run.World, H, Index)) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" could not be placed")); return false; }
		}
		// 文明设置：{"CivSetup":[{"Civ":0,"Unlock":["Star.StoneWall"],"Era":1}]}（点亮连前置；时代直接写）
		const TArray<TSharedPtr<FJsonValue>>* Setups = nullptr;
		if (Json.TryGetArrayField(TEXT("CivSetup"), Setups))
		{
			for (const TSharedPtr<FJsonValue>& V : *Setups)
			{
				const FJsonObject& O = *V->AsObject();
				const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
				FCivilization* Civ = Civs.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Civs[C]) : nullptr;
				if (!Civ) { Run.Errors.Add(Run.Name + TEXT(": CivSetup civ does not exist")); return false; }
				const TArray<TSharedPtr<FJsonValue>>* Unlocks = nullptr;
				if (O.TryGetArrayField(TEXT("Unlock"), Unlocks))
				{
					for (const TSharedPtr<FJsonValue>& U : *Unlocks)
					{
						if (!Run.World.GetTrees().FindNode(FName(*U->AsString()))) { Run.Errors.Add(Run.Name + TEXT(": no such node ") + U->AsString()); return false; }
						ScenarioLightStar(Run.World, *Civ, FName(*U->AsString()));
					}
				}
				const TSharedPtr<FJsonObject>* Treasury = nullptr;   // {"信仰":20}（ER-6-11f b1）
				if (O.TryGetObjectField(TEXT("Treasury"), Treasury))
				{
					for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
					{
						double Amount = 0.0;
						if ((*Treasury)->TryGetNumberField(GetYieldId((EYieldType)Y), Amount)) { XWHoldings::Set(Run.World, FHolder::Treasury(Civs[C]), (EYieldType)Y, (float)Amount, TEXT("Scenario")); }
					}
				}
			}
		}
		// 城：{"Name","Civ","Tile":[列,行]}。用这个文明没派用场的生成人当开国者站上去建，建完移除他（免得混进守军候选）
		const TArray<TSharedPtr<FJsonValue>>* CitiesJson = nullptr;
		if (Json.TryGetArrayField(TEXT("Cities"), CitiesJson))
		{
			for (const TSharedPtr<FJsonValue>& V : *CitiesJson)
			{
				const FJsonObject& O = *V->AsObject();
				const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
				const FString CityName = O.GetStringField(TEXT("Name"));
				const int32 Tile = TileAt(Run, O, TEXT("Tile"));
				FPersonHandle Founder;
				if (const TArray<FPersonHandle>* Pool = Civs.IsValidIndex(C) ? ByCiv.Find(Civs[C]) : nullptr)
				{
					for (FPersonHandle H : *Pool) { if (!Taken.Contains(H)) { Founder = H; break; } }
				}
				if (!Founder.IsSet() || !XWMovement::PlacePersonAt(Run.World, Founder, Tile)) { Run.Errors.Add(Run.Name + TEXT(": founding city ") + CityName + TEXT(" has no founder or the founder cannot stand there")); return false; }
				Taken.Add(Founder);
				const FCityHandle City = XWCivBirth::FoundCityAt(Run.World, Tile, Civs[C], CityName, Founder);
				if (!City.IsSet()) { Run.Errors.Add(Run.Name + TEXT(": cannot found city ") + CityName); return false; }
				if (XWGovernor::GetGovernor(Run.World, City) == Founder) { XWGovernor::SetGovernor(Run.World, City, FPersonHandle(), TEXT("Scenario")); }   // 占位的开国者建完就死：2.0 落地 D2-7 起建城的人当场是城主，这里撤掉，城主由场景的 Governor 步骤指定
				Run.World.KillPerson(Founder);
				Run.Cities.Add(CityName, City);
				// 城里的楼（2.0 落地 B5：一格一栋）：{"Buildings":["AncientWalls",{"Building":"Shrine","Tile":[列,行]}]}——测试摆环境，直接放（跳过放置规则）；
				// 只写 Id 的自己挑一格（本城领土里第一格空地），这条线已经有了就原地换成这一级
				const TArray<TSharedPtr<FJsonValue>>* Buildings = nullptr;
				if (O.TryGetArrayField(TEXT("Buildings"), Buildings))
				{
					for (const TSharedPtr<FJsonValue>& BV : *Buildings)
					{
						FString Id = BV->Type == EJson::String ? BV->AsString() : FString();
						int32 At = INDEX_NONE;
						if (BV->Type == EJson::Object)
						{
							const FJsonObject& BO = *BV->AsObject();
							Id = BO.GetStringField(TEXT("Building"));
							if (BO.HasField(TEXT("Tile"))) { At = TileAt(Run, BO, TEXT("Tile")); }
						}
						if (!PutBuilding(Run, City, FName(*Id), At)) { Run.Errors.Add(Run.Name + TEXT(": cannot build ") + Id); return false; }
					}
				}
			}
		}
		for (const TPair<FPersonHandle, FString>& Pending : PendingCitizens)
		{
			const FCityHandle* City = Run.Cities.Find(Pending.Value);
			if (!City) { Run.Errors.Add(Run.Name + TEXT(": InCity has no such city ") + Pending.Value); return false; }
			Run.World.GetCities().AddCitizen(*City, Pending.Key, Run.World.GetEntities());
		}

		for (FPersonHandle H : All) { if (!Taken.Contains(H)) { Run.World.KillPerson(H); } }
		double Roll = -1.0;
		if (Json.TryGetNumberField(TEXT("FixedRoll"), Roll)) { Run.World.DebugFixedDamageRoll = (float)Roll; }   // 伤害那一掷固定
		if (Json.TryGetNumberField(TEXT("ExploreRoll"), Roll)) { Run.World.DebugExploreRoll = (float)Roll; }   // 探索的骰子、落叶之地的判定与品级固定（L5d，原挖宝那两掷）
		bool bExploreSeed = false;   // 开局放探索点：场景默认不放（地图上只有场景自己放的），写 "ExploreSeed": true 才照常放（L5d）
		Json.TryGetBoolField(TEXT("ExploreSeed"), bExploreSeed);
		Run.World.Exploration.bSeeded = !bExploreSeed;
		// 理性之树每年落叶（2.0 落地 B2-5）：场景默认不落（地图上只有场景自己放的），写 "LeafYears": true 才照常每年落；步骤 "LeafDrop" 当场落一批
		bool bLeafYears = false;
		Json.TryGetBoolField(TEXT("LeafYears"), bLeafYears);
		if (!bLeafYears) { Run.World.Exploration.LastLeafYear = MAX_int32; }
		if (Json.TryGetNumberField(TEXT("OpRoll"), Roll)) { Run.World.DebugOpRoll = (float)Roll; }   // 指令几率与每跳几率那一掷固定（ER-6-11g c2）

		bool bAlways = false;
		Json.TryGetBoolField(TEXT("AlwaysFire"), bAlways);
		Run.World.bDebugSkillsAlwaysFire = bAlways;   // 术式几率一律当 100%
		Run.World.bDebugKeepSkillSlots = true;        // 场景里的术式槽是写死的，不按解开卸
		return true;
	}

	int32 TileOf(FRun& Run, const FString& Id) { const FPerson* P = Run.Person(Id); return P ? P->TileIndex : INDEX_NONE; }


	/**
	 * 能做的事 / 做不了的事（观察层 b2、b3 共用）：
	 *   Action = 动词中文名，可带 ActionTile / ActionTarget / ActionId；Has（默认 true）= 想要在 / 不在候选里
	 *   Unavailable = 动词中文名；Has（默认 true）；Code = 想要的原因代码
	 */
	void CheckObservedActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Who, const TArray<FXWCommand>& Actions, const TArray<FObservedUnavailable>& Unavailable)
	{
		FString Text;
		if (S.TryGetStringField(TEXT("Action"), Text))
		{
			const bool bTile = S.HasField(TEXT("ActionTile"));
			const int32 Tile = bTile ? TileAt(Run, S, TEXT("ActionTile")) : INDEX_NONE;
			FString TargetName, IdText;
			const bool bTarget = S.TryGetStringField(TEXT("ActionTarget"), TargetName);
			const FPersonHandle Target = bTarget ? Run.Get(TargetName) : FPersonHandle();
			const bool bId = S.TryGetStringField(TEXT("ActionId"), IdText);
			const bool bGot = Actions.ContainsByPredicate([&](const FXWCommand& C)
			{
				return Text == GetCommandVerbId(C.Verb) && (!bTile || C.Tile == Tile) && (!bTarget || C.Target == Target) && (!bId || C.Id == FName(*IdText));
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s available actions: expected %s '%s'"), *Who, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
		}
		if (S.TryGetStringField(TEXT("Unavailable"), Text))
		{
			const FObservedUnavailable* U = Unavailable.FindByPredicate([&Text](const FObservedUnavailable& X)
			{
				return X.Verb != ECommandVerb::Num && Text == GetCommandVerbId(X.Verb);
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			FString Code;
			if ((U != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s unavailable actions: expected %s '%s'"), *Who, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
			else if (U && S.TryGetStringField(TEXT("Code"), Code) && U->Code != Code) { Run.Fail(Index, FString::Printf(TEXT("'%s' unavailable reason: expected %s, got %s (%s)"), *Text, *Code, *U->Code, *U->Text)); }
		}
	}

	/**
	 * 最近发生的事（观察层 b5，三种局面共用）：Event = 种类中文名（大事写编年史的种类名）；EventOther = 对方的名字；EventWho = 主角是场景里的哪个人；Has（默认 true）
	 */
	void CheckObservedEvents(FRun& Run, int32 Index, const FJsonObject& S, const FString& Who, const TArray<FWorldEvent>& Events)
	{
		FString Kind;
		if (!S.TryGetStringField(TEXT("Event"), Kind)) { return; }
		FString OtherName, WhoName;
		const bool bOther = S.TryGetStringField(TEXT("EventOther"), OtherName);
		const bool bWho = S.TryGetStringField(TEXT("EventWho"), WhoName);
		const FPersonHandle WhoHandle = bWho ? Run.Get(WhoName) : FPersonHandle();
		const bool bGot = Events.ContainsByPredicate([&](const FWorldEvent& E)
		{
			const FString Name = E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindId((EChronicleKind)E.ChronicleKind)) : FString(GetWorldEventKindId(E.Kind));
			return Name == Kind && (!bOther || E.OtherName == OtherName) && (!bWho || E.Person == WhoHandle);
		});
		bool bWant = true;
		S.TryGetBoolField(TEXT("Has"), bWant);
		if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s recent events: expected %s '%s'"), *Who, bWant ? TEXT("to have") : TEXT("not to have"), *Kind)); }
	}

	/** 指令层的场景动作与检查（AI 第 a 步）：和外交一样单独一个函数，不往 RunStep 的 else if 链上挂。处理了返回 true */
	bool RunCommandStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Cmd"))
		{
			// 走统一入口下一条指令：{"Do":"Cmd","Who":"下令的人","Verb":"移动","Actor":"人","Tile":[列,行],"Tiles":[[列,行]…],"Target":"人","People":["人"…],"Item":"物品名","Items":[…],"ExpectFail":true（只要求失败）,
			//   "City":"城","TargetCity":"城","TargetCiv":文明序号,"Id":"…","Slot":0,"Amount":1,"Flag":true,"DryRun":true（只检查）,"Expect":"Ok"}
			// 每条都先转成 JSON 再读回来用（顺带验证 JSON 来回不丢东西）
			FXWCommand C;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Verb")), &GetCommandVerbId, C.Verb)) { Run.Fail(Index, TEXT("unknown Cmd Verb")); return true; }
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			FString Text;
			if (S.TryGetStringField(TEXT("Actor"), Text)) { C.Actor = Run.Get(Text); }
			if (S.TryGetStringField(TEXT("Target"), Text)) { C.Target = Run.Get(Text); }
			if (S.HasField(TEXT("Tile"))) { C.Tile = TileAt(Run, S, TEXT("Tile")); }
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Tiles"), List))
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
					C.Tiles.Add(Run.World.GetGrid().ToIndex(FHexOffset((int32)A[0]->AsNumber(), (int32)A[1]->AsNumber())));
				}
			}
			if (S.TryGetArrayField(TEXT("People"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.People.Add(Run.Get(V->AsString())); } }
			if (S.TryGetStringField(TEXT("City"), Text)) { if (const FCityHandle* H = Run.Cities.Find(Text)) { C.City = *H; } }
			if (S.TryGetStringField(TEXT("TargetCity"), Text)) { if (const FCityHandle* H = Run.Cities.Find(Text)) { C.TargetCity = *H; } }
			int32 Number = 0;
			if (S.TryGetNumberField(TEXT("TargetCiv"), Number) && Run.CivList.IsValidIndex(Number)) { C.TargetCiv = Run.CivList[Number]; }
			if (S.TryGetStringField(TEXT("Id"), Text)) { C.Id = FName(*Text); }
			if (S.TryGetArrayField(TEXT("Ids"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.Ids.Add(FName(*V->AsString())); } }
			if (S.TryGetNumberField(TEXT("Slot"), Number)) { C.Slot = Number; }
			double Amount = 0.0;
			if (S.TryGetNumberField(TEXT("Amount"), Amount)) { C.Amount = (float)Amount; }
			S.TryGetBoolField(TEXT("Flag"), C.bFlag);
			if (S.TryGetNumberField(TEXT("Review"), Number)) { C.Review = (uint8)FMath::Clamp(Number, 0, 2); }   // 1 施压、2 强行签发（封还以后，C1-6b）
			auto FindItem = [&Run](const FString& Name) { const FItemHandle* H = Run.Items.Find(Name); if (!H) { H = Run.Maps.Find(Name); } return H ? *H : FItemHandle(); };
			if (S.TryGetStringField(TEXT("Item"), Text)) { C.Item = FindItem(Text); }
			for (int32 Side = 0; Side < 2; ++Side)   // 交易清单（只支持不用句柄的项：金币、每回合金币、资源、图纸、承诺、开放边界）
			{
				if (!S.TryGetArrayField(Side == 0 ? TEXT("Gives") : TEXT("Wants"), List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const FJsonObject& O = *V->AsObject();
					FDealItem D;
					EDealItemKind Kind = EDealItemKind::Num;
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindId, Kind)) { Run.Fail(Index, TEXT("bad Kind in Cmd deal item")); return true; }
					D.Kind = (uint8)Kind;
					double DealAmount = 0.0;
					O.TryGetNumberField(TEXT("Amount"), DealAmount);
					D.Amount = (float)DealAmount;
					FString IdText;
					if (O.TryGetStringField(TEXT("Id"), IdText)) { D.Id = FName(*IdText); }
					(Side == 0 ? C.Gives : C.Wants).Add(MoveTemp(D));
				}
			}
			if (S.TryGetArrayField(TEXT("Items"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.Items.Add(FindItem(V->AsString())); } }

			const FString Json = XWCommand::ToJson(Run.World, C);
			FXWCommand Parsed;
			FString Error;
			if (!XWCommand::FromJson(Run.World, Json, Parsed, Error)) { Run.Fail(Index, TEXT("command JSON does not parse back: ") + Error + TEXT(" | ") + Json); return true; }
			if (XWCommand::ToJson(Run.World, Parsed) != Json) { Run.Fail(Index, TEXT("command JSON round-trip mismatch: ") + Json); return true; }

			bool bDryRun = false;
			S.TryGetBoolField(TEXT("DryRun"), bDryRun);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult Got = bDryRun ? XWCommand::Check(Run.World, Parsed) : XWCommand::Issue(Run.World, Parsed);
			bool bExpectFail = false;
			if (S.TryGetBoolField(TEXT("ExpectFail"), bExpectFail) && bExpectFail)   // 只要求失败，不限定原因（原因受随机四维等影响时用）
			{
				if (Got.bOk) { Run.Fail(Index, FString::Printf(TEXT("command '%s': expected failure, got success"), GetCommandVerbName(C.Verb))); }
				return true;
			}
			if (Got.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("command '%s': expected %s, got %s (%s)"), GetCommandVerbName(C.Verb), *Want, *Got.Code, *Got.Text)); }
		}
		else if (Check == TEXT("Obs"))
		{
			// 普通人的局面（AI 第 b1 步）：Who = 观察的人；
			//   Person + Seen（看不看得见这个人）/ Rank（序列给没给）/ Divinity（神性给没给）；
			//   Tile + Known（"正看着" / "记忆中" / "没有"）+ Remembered（记忆中的人数）
			const FPersonObservation Obs = XWObserve::ObservePerson(Run.World, Run.Get(Who));
			FString Text;
			if (S.TryGetStringField(TEXT("Person"), Text))
			{
				const FPersonHandle Target = Run.Get(Text);
				const FObservedPerson* Seen = Obs.People.FindByPredicate([Target](const FObservedPerson& P) { return P.Handle == Target; });
				bool bWant = true;
				if (S.TryGetBoolField(TEXT("Seen"), bWant) && (Seen != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %sto see %s"), *Who, bWant ? TEXT("") : TEXT("not "), *Text)); return true; }
				if (S.TryGetBoolField(TEXT("Rank"), bWant) && (!Seen || Seen->bRankKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s rank expected %sto be given"), *Text, bWant ? TEXT("") : TEXT("not "))); }
				if (S.TryGetBoolField(TEXT("Divinity"), bWant) && (!Seen || Seen->bDivinityKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s divinity expected %sto be given"), *Text, bWant ? TEXT("") : TEXT("not "))); }
			}
			if (S.HasField(TEXT("Tile")))
			{
				const int32 T = TileAt(Run, S, TEXT("Tile"));
				const FObservedTile* Tile = Obs.Tiles.FindByPredicate([T](const FObservedTile& X) { return X.Tile == T; });
				const FString Got = !Tile ? FString(TEXT("None")) : Tile->bVisible ? FString(TEXT("Visible")) : FString(TEXT("Remembered"));
				if (S.TryGetStringField(TEXT("Known"), Text) && Text != Got) { Run.Fail(Index, FString::Printf(TEXT("tile expected '%s', got '%s'"), *Text, *Got)); }
				int32 Count = 0;
				if (S.TryGetNumberField(TEXT("Remembered"), Count) && (!Tile || Tile->RememberedCount != Count)) { Run.Fail(Index, FString::Printf(TEXT("remembered people expected %d, got %d"), Count, Tile ? Tile->RememberedCount : -1)); }
			}
			CheckObservedActions(Run, Index, S, Who, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, Who, Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("observation does not convert to JSON")); }
		}
		else if (Check == TEXT("ObsCity"))
		{
			// 城主的局面（AI 第 b3 步）：City = 哪座城；Issuer = 想要的下令人（城主，空缺时王）；Person + Seen = 6 格内看不看得见这个人（威胁）；
			//   DistrictSite = 区域中文名或 Id + Has = 部件里有没有这种区域；Craft = 打造部件给没给；Action / Unavailable 同 Obs
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			if (!City) { Run.Fail(Index, TEXT("no such city: ") + CityName); return true; }
			const FCityObservation Obs = XWObserve::ObserveCity(Run.World, *City);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, FString::Printf(TEXT("'%s' issuer expected %s"), *CityName, *Text)); }
			if (S.TryGetStringField(TEXT("Person"), Text))
			{
				const FPersonHandle Target = Run.Get(Text);
				const bool bGot = Obs.People.ContainsByPredicate([Target](const FObservedPerson& P) { return P.Handle == Target; });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Seen"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' expected %sto see %s"), *CityName, bWant ? TEXT("") : TEXT("not "), *Text)); }
			}
			if (S.TryGetStringField(TEXT("DistrictSite"), Text))   // 新楼的部件（2.0 落地 B5：写那条线第一级的楼 Id）
			{
				const bool bGot = Obs.DistrictSites.ContainsByPredicate([&Text](const FPlacementParts& P)
				{
					return P.Building == FName(*Text);
				});
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' district widget: expected %s '%s'"), *CityName, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
			}
			bool bSpecialistsWork = false;   // 当专家的人里有没有人还在耕地（AI d4）
			if (S.TryGetBoolField(TEXT("SpecialistsWork"), bSpecialistsWork))
			{
				const bool bGot = Obs.Citizens.ContainsByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet() && C.WorkTile != INDEX_NONE; });
				if (bGot != bSpecialistsWork) { Run.Fail(Index, FString::Printf(TEXT("'%s' specialists: expected %s people on farmland"), *CityName, bSpecialistsWork ? TEXT("to have") : TEXT("not to have"))); }
			}
			int32 SpecialistCount = 0;   // 本城专家几个（AI d4）
			if (S.TryGetNumberField(TEXT("Specialists"), SpecialistCount))
			{
				const int32 Got = Obs.Citizens.FilterByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet(); }).Num();
				if (Got != SpecialistCount) { Run.Fail(Index, FString::Printf(TEXT("'%s' specialists expected %d, got %d"), *CityName, SpecialistCount, Got)); }
			}
			bool bCraft = false;
			if (S.TryGetBoolField(TEXT("Craft"), bCraft) && Obs.Craft.bListed != bCraft) { Run.Fail(Index, FString::Printf(TEXT("'%s' craft widget expected %sto be given"), *CityName, bCraft ? TEXT("") : TEXT("not "))); }
			CheckObservedActions(Run, Index, S, CityName, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, CityName, Obs.Events);
			if (S.TryGetStringField(TEXT("KingOrder"), Text))
			{
				// 王这回合下了什么（b5）：KingOrder = 动词中文名；Has（默认 true）
				const bool bGot = Obs.KingOrders.ContainsByPredicate([&Text](const FCommandLogEntry& E) { return Text == GetCommandVerbId(E.Verb); });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' king commands: expected %s '%s'"), *CityName, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
			}
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("city observation does not convert to JSON")); }
		}
		else if (Check == TEXT("ObsCiv"))
		{
			// 王的局面（AI 第 b4 步）：Civ = 文明下标；Issuer = 想要的下令人（王）；Knows = 别国下标 + Has = 认不认识；
			//   Intel（"L1 地理"…）+ Of = 别国下标；Blocked = 外交动词中文名 + Of + Code = 那个国家块里记的下不了；DealWith = 有没有和它的交易部件；Action / Unavailable 同 Obs（ActionTarget 不用）
			const FCivilizationHandle Civ = Run.CivList.IsValidIndex((int32)S.GetNumberField(TEXT("Civ"))) ? Run.CivList[(int32)S.GetNumberField(TEXT("Civ"))] : FCivilizationHandle();
			const FCivObservation Obs = XWObserve::ObserveCivilization(Run.World, Civ);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, TEXT("king observation issuer expected ") + Text); }
			auto Other = [&Run, &S](const TCHAR* Field) { int32 I = INDEX_NONE; S.TryGetNumberField(Field, I); return Run.CivList.IsValidIndex(I) ? Run.CivList[I] : FCivilizationHandle(); };
			const FObservedCiv* Of = nullptr;
			if (S.HasField(TEXT("Of")))
			{
				const FCivilizationHandle H = Other(TEXT("Of"));
				Of = Obs.Others.FindByPredicate([H](const FObservedCiv& C) { return C.Handle == H; });
				if (!Of) { Run.Fail(Index, TEXT("king observation has no civ named by Of")); return true; }
			}
			if (S.HasField(TEXT("Knows")))
			{
				const FCivilizationHandle H = Other(TEXT("Knows"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.Others.ContainsByPredicate([H](const FObservedCiv& C) { return C.Handle == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("king expected %sto know that civ"), bWant ? TEXT("") : TEXT("not "))); }
			}
			if (Of && S.TryGetStringField(TEXT("Intel"), Text) && Text != GetIntelLayerId(Of->Intel)) { Run.Fail(Index, FString::Printf(TEXT("intel level expected %s, got %s"), *Text, GetIntelLayerName(Of->Intel))); }
			if (Of && S.TryGetStringField(TEXT("Blocked"), Text))
			{
				const FObservedUnavailable* U = Of->Blocked.FindByPredicate([&Text](const FObservedUnavailable& X) { return Text == GetCommandVerbId(X.Verb); });
				FString Code;
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if ((U != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("that civ's block expected %sto list '%s' as unavailable"), bWant ? TEXT("") : TEXT("not "), *Text)); }
				else if (U && S.TryGetStringField(TEXT("Code"), Code) && U->Code != Code) { Run.Fail(Index, FString::Printf(TEXT("'%s' unavailable reason: expected %s, got %s (%s)"), *Text, *Code, *U->Code, *U->Text)); }
			}
			if (S.HasField(TEXT("DealWith")))
			{
				const FCivilizationHandle H = Other(TEXT("DealWith"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.DealParts.ContainsByPredicate([H](const FDealParts& P) { return P.Partner == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("deal widget: expected %s that civ"), bWant ? TEXT("to have") : TEXT("not to have"))); }
			}
			CheckObservedActions(Run, Index, S, TEXT("King"), Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, TEXT("King"), Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("civ observation does not convert to JSON")); }
		}
		else if (Check == TEXT("LogHas"))
		{
			// 指令日志里有没有这样一条（规则兜底 c2 起）：Verb、Who（下令的人）、Source、Id（指令里的 Id）、Ok（成没成）；Has（默认 true）
			FString Verb, Source, IdText;
			S.TryGetStringField(TEXT("Verb"), Verb);
			S.TryGetStringField(TEXT("Source"), Source);
			const bool bId = S.TryGetStringField(TEXT("Id"), IdText);
			bool bOkWant = true;
			const bool bOk = S.TryGetBoolField(TEXT("Ok"), bOkWant);
			const FPersonHandle WhoHandle = Who.IsEmpty() ? FPersonHandle() : Run.Get(Who);
			const bool bGot = Run.World.CommandLog.ContainsByPredicate([&](const FCommandLogEntry& E)
			{
				return (Verb.IsEmpty() || Verb == GetCommandVerbId(E.Verb)) && (Source.IsEmpty() || Source == GetCommandSourceId(E.Source))
					&& (!WhoHandle.IsSet() || E.Issuer == WhoHandle) && (!bOk || E.Result.bOk == bOkWant)
					&& (!bId || E.Command.Contains(FString::Printf(TEXT("\"Id\":\"%s\""), *IdText)));
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bGot != bWant)
			{
				FString Seen;   // 对不上时列出日志里有哪些（动词:成没成:原因，去重），好查是哪一步拦下的
				TSet<FString> Uniq;
				for (const FCommandLogEntry& E : Run.World.CommandLog)
				{
					const FString K = FString::Printf(TEXT("%s:%s:%s"), GetCommandVerbId(E.Verb), E.Result.bOk ? TEXT("ok") : TEXT("no"), *E.Result.Code);
					if (!Uniq.Contains(K)) { Uniq.Add(K); Seen += K + TEXT(" "); }
				}
				Run.Fail(Index, FString::Printf(TEXT("command log: expected %s '%s' %s | log has: %s"), bWant ? TEXT("to have") : TEXT("not to have"), *Verb, *IdText, *Seen));
			}
		}
		else if (Check == TEXT("CmdLog"))
		{
			// 指令日志（AI 第 a 步）：Count（总条数）；或看最后一条：Verb、Code、Who（下令的人）、Source、Role
			const TArray<FCommandLogEntry>& Log = Run.World.CommandLog;
			int32 Count = 0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Log.Num() != Count) { Run.Fail(Index, FString::Printf(TEXT("command log expected %d entries, got %d"), Count, Log.Num())); return true; }
			if (!S.HasField(TEXT("Verb")) && !S.HasField(TEXT("Code")) && !S.HasField(TEXT("Source")) && !S.HasField(TEXT("Role")) && Who.IsEmpty()) { return true; }
			if (Log.Num() == 0) { Run.Fail(Index, TEXT("command log is empty")); return true; }
			const FCommandLogEntry& Last = Log.Last();
			FString Text;
			if (S.TryGetStringField(TEXT("Verb"), Text) && Text != GetCommandVerbId(Last.Verb)) { Run.Fail(Index, FString::Printf(TEXT("last entry expected '%s', got '%s'"), *Text, GetCommandVerbName(Last.Verb))); }
			if (S.TryGetStringField(TEXT("Code"), Text) && Text != Last.Result.Code) { Run.Fail(Index, FString::Printf(TEXT("last entry result expected %s, got %s"), *Text, *Last.Result.Code)); }
			if (S.TryGetStringField(TEXT("Source"), Text) && Text != GetCommandSourceId(Last.Source)) { Run.Fail(Index, FString::Printf(TEXT("last entry source expected '%s', got '%s'"), *Text, GetCommandSourceName(Last.Source))); }
			if (S.TryGetStringField(TEXT("Role"), Text) && Text != GetCommandRoleId(Last.Role)) { Run.Fail(Index, FString::Printf(TEXT("last entry role expected '%s', got '%s'"), *Text, GetCommandRoleName(Last.Role))); }
			if (!Who.IsEmpty() && Run.Get(Who) != Last.Issuer) { Run.Fail(Index, FString::Printf(TEXT("last entry expected to be issued by %s"), *Who)); }
		}
		else { return false; }
		return true;
	}

	/** 外交的场景动作与检查（外交 w1~w3）：从 RunStep 拆出来——那条 else if 链太长，MSVC 报「块嵌套太深」。处理了返回 true */
	bool RunDiploStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("FaithDegree"))
		{
			// 对一位神的信仰度（5c）：Who、Civ（那个文明的主神）、AtLeast / AtMost
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const float Got = FC ? XWStances::GetFaith(Run.World, Run.Get(Who), FC->PrimaryGod) : 0.0f;
			double Bound = 0.0;
			if (S.TryGetNumberField(TEXT("AtLeast"), Bound) && Got < (float)Bound - 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s faith %.2f, expected at least %.2f"), *Who, Got, Bound)); }
			if (S.TryGetNumberField(TEXT("AtMost"), Bound) && Got > (float)Bound + 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s faith %.2f, expected at most %.2f"), *Who, Got, Bound)); }
			return true;
		}
		if (Check == TEXT("Regime"))
		{
			// 体制（第 5 步 5b）：{"Check":"Regime","Civ":0,"Kind":"Polity","Is":"Polity.Elders"（"" = 没有）,"Cooldown":10,"Active":true（加成生效）,
			//   "Org":"Senate","OrgCount":1（这国这种组织几个）,"Monarch":"甲王"（关系网络的职守「君主」）}
			const int32 CivIndex = S.HasField(TEXT("Civ")) ? (int32)S.GetNumberField(TEXT("Civ")) : 0;
			const FCivilizationHandle Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.CivList[CivIndex] : FCivilizationHandle();
			ERegimeKind Kind = ERegimeKind::Polity;
			if (S.HasField(TEXT("Kind")) && !XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetRegimeKindId, Kind)) { Run.Fail(Index, TEXT("unknown regime Kind")); return true; }
			const FRegimeDef* Now = XWRegime::GetCurrent(Run.World, Civ, Kind);
			FString Text;
			if (S.TryGetStringField(TEXT("Is"), Text) && (Now ? Now->Id.ToString() : FString()) != Text) { Run.Fail(Index, FString::Printf(TEXT("regime expected '%s', got '%s'"), *Text, Now ? *Now->Id.ToString() : TEXT(""))); }
			if (S.TryGetStringField(TEXT("Org"), Text))
			{
				int32 Count = 0;
				for (const FNetOrganization& Org : Run.World.Network.Organizations)
				{
					if (Org.Kind == FName(*Text) && XWNetwork::HasLabel(Run.World, FNetNode::OfOrganization(Org.Id), TEXT("OrganOf"), FNetNode::Of(Civ))) { ++Count; }
				}
				int32 Want = 1;
				S.TryGetNumberField(TEXT("OrgCount"), Want);
				if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("organization %s: expected %d, got %d"), *Text, Want, Count)); }
			}
			if (S.TryGetStringField(TEXT("Monarch"), Text) && XWGovernor::GetMonarch(Run.World, Civ) != Run.Get(Text)) { Run.Fail(Index, TEXT("monarch is not ") + Text); }
			return true;
		}
		if (Do == TEXT("Diplo"))
		{
			// 直接设两个文明的关系（外交 w1）：{"Do":"Diplo","A":0,"B":1,"State":"和平" | "戒备" | "交战","TurnsAgo":8}；TurnsAgo（可选）= 这个关系从几回合前起算（L9c 相遇与打仗：开战满 8 回合才能议和）
			const int32 A = (int32)S.GetNumberField(TEXT("A")), B = (int32)S.GetNumberField(TEXT("B"));
			EDiplomaticState State = EDiplomaticState::Num;
			if (!Run.CivList.IsValidIndex(A) || !Run.CivList.IsValidIndex(B) || !XWData::FindEnumByName(S.GetStringField(TEXT("State")), &GetDiplomaticStateId, State))
			{
				Run.Fail(Index, TEXT("bad civ index or relation in Diplo")); return true;
			}
			int32 TurnsAgo = 0;
			S.TryGetNumberField(TEXT("TurnsAgo"), TurnsAgo);
			XWDiplomacy::SetState(Run.World, Run.CivList[A], Run.CivList[B], State, Run.World.GetCurrentTurn() - TurnsAgo);
		}
		else if (Do == TEXT("DiploOrder"))
		{
			// 王下外交指令（外交 w2）：{"Do":"DiploOrder","By":0,"Target":1,"Order":"宣布戒备" | "解除戒备" | "正式宣战" | "突袭宣战" | "提议议和" | "同意议和" | "拒绝议和","Expect":"Ok"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Target = (int32)S.GetNumberField(TEXT("Target"));
			EDiploOrder Order = EDiploOrder::Num;
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Order")), &GetDiploOrderId, Order))
			{
				Run.Fail(Index, TEXT("bad civ index or order in DiploOrder")); return true;
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDiploOrderResult Got = XWDiplomacy::Issue(Run.World, Run.CivList[By], Run.CivList[Target], Order);
			if (Want != GetDiploOrderResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("%s: expected %s, got %s"), GetDiploOrderName(Order), *Want, GetDiploOrderResultName(Got))); }
		}
		else if (Do == TEXT("Gazed"))
		{
			// 打上「被注视」（神 → 人；第 4 步 4e-3 晋升主教用）：{"Do":"Gazed","Who":"甲","Civ":0}（那个文明的主神）
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!FC || !XWNetwork::SetLabel(Run.World, FNetNode::Of(FC->PrimaryGod), TEXT("Gazed"), FNetNode::Of(Run.Get(Who)), true, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Gazed: cannot set on ") + Who); }
		}
		else if (Do == TEXT("Territory"))
		{
			// 组织控制一座城（骨架-领地 5-0）：{"Do":"Territory","Org":"名","City":"城","On":true}；没有这个名字的组织就建一个（种类 Scenario）
			const FString OrgName = S.GetStringField(TEXT("Org"));
			int32 Org = Run.World.Network.Organizations.IndexOfByPredicate([&OrgName](const FNetOrganization& O) { return O.Name == OrgName; });
			if (Org == INDEX_NONE) { Org = XWNetwork::CreateOrganization(Run.World, TEXT("Scenario"), OrgName, FPersonHandle()).AsOrganization(); }
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bOn = true;
			S.TryGetBoolField(TEXT("On"), bOn);
			if (!City || !XWTerritory::SetControl(Run.World, Org, *City, bOn, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Territory: cannot set control")); }
		}
		else if (Do == TEXT("CityModifier"))
		{
			// 直接给城挂几条加成（骨架-领地 5-0）：{"Do":"CityModifier","City":"城","Effects":"Yield.Food +2 | >Territory"}（写法同各表的 Effects 列）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			TArray<FModifierEntry> Entries;
			FString Why;
			if (!City || !XWModifiers::ParseEntries(S.GetStringField(TEXT("Effects")), Entries, Why)) { Run.Fail(Index, TEXT("CityModifier: ") + Why); return true; }
			ScenarioModifiers().Emplace(*City, MoveTemp(Entries));
		}
		else if (Check == TEXT("Modifier"))
		{
			// 一座城某项加成合起来的点数（骨架-领地 5-0）：{"Check":"Modifier","City":"城","Effect":"Yield.Food","Flat":2}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("Modifier: no such city")); return true; }
			const float Got = XWModifiers::Get(Run.World, FModifierTarget::OfCity(*City), FName(*S.GetStringField(TEXT("Effect")))).Flat;
			const float Want = (float)S.GetNumberField(TEXT("Flat"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s flat expected %.2f, got %.2f"), *S.GetStringField(TEXT("City")), *S.GetStringField(TEXT("Effect")), Want, Got)); }
		}
		else if (Do == TEXT("Friction"))
		{
			// 直接设信仰摩擦（外交 w2b）：{"Do":"Friction","From":0,"Toward":1,"Value":19.9}
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Friction")); return true; }
			Run.World.DebugFriction.Add({ Run.CivList[From], Run.CivList[Toward] }, (float)S.GetNumberField(TEXT("Value")));   // 2.0 落地 B8-2 起摩擦现算，场景直接定的走这里
		}
		else if (Do == TEXT("Net"))
		{
			// 写一条人对人的关系（重做落地 1e-4 场景用）：{"Do":"Net","Who":"甲A","Kind":"Hatred","Target":"乙仇","Value":80}；
			// 数值种类设成 Value（0~100），身份种类 Value > 0 设上、否则撤掉；事由 Scenario；"By":"某人" 记谁造成的（L9c 神性与理性：神看他造成的变化）
			const FPersonHandle From = Run.Get(Who), To = Run.Get(S.GetStringField(TEXT("Target")));
			const FNetNode ByNode = S.HasField(TEXT("By")) ? FNetNode::Of(Run.Get(S.GetStringField(TEXT("By")))) : FNetNode();
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const float Value = (float)S.GetNumberField(TEXT("Value"));
			const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
			FString Why;
			const bool bOk = !Def ? false : Def->bLabel
				? XWNetwork::SetLabel(Run.World, FNetNode::Of(From), Kind, FNetNode::Of(To), Value > 0.0f, TEXT("Scenario"), ByNode, &Why)
				: XWNetwork::SetValue(Run.World, FNetNode::Of(From), Kind, FNetNode::Of(To), Value, TEXT("Scenario"), ByNode, &Why);
			if (!bOk) { Run.Fail(Index, FString::Printf(TEXT("Net %s: %s"), *Kind.ToString(), Def ? *Why : TEXT("unknown kind"))); }
		}
		else if (Do == TEXT("Era"))
		{
			// 世界进入时代（重做落地 3a：时代全世界共用）：{"Do":"Era","Era":"Classical"}（英文 Id）
			EEra Era = EEra::Ancient;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Era")), &GetEraId, Era)) { Run.Fail(Index, TEXT("unknown era")); return true; }
			XWEra::Enter(Run.World, Era, FPersonHandle());
		}
		else if (Do == TEXT("Parent"))
		{
			// 记父母（重做落地第 2 步收尾）：{"Do":"Parent","Who":"孩子","Target":"父或母","Mother":false}；事由 Scenario
			bool bMother = false;
			S.TryGetBoolField(TEXT("Mother"), bMother);
			if (!XWKin::SetParent(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Target"))), !bMother, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Parent: cannot set ") + Who); }
		}
		else if (Do == TEXT("StoryOpinion"))
		{
			// 剧情的后果「改关系值」（重做落地 1g：信仰摩擦封顶 100 后，用它把关系压到敌视）：{"Do":"StoryOpinion","From":1,"Toward":0,"Value":-30}
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in StoryOpinion")); return true; }
			XWDiplomacy::AddStoryOpinion(Run.World, Run.CivList[From], Run.CivList[Toward], (float)S.GetNumberField(TEXT("Value")));
		}
		else if (Do == TEXT("IntelGrant"))
		{
			// 直接给情报层的额外授予（外交 w3）：{"Do":"IntelGrant","Viewer":0,"Target":1,"Layer":"L4 心智"}
			const int32 Viewer = (int32)S.GetNumberField(TEXT("Viewer")), Target = (int32)S.GetNumberField(TEXT("Target"));
			EIntelLayer Layer = EIntelLayer::Num;
			FCivilizationKnowledge* Knowledge = Run.CivList.IsValidIndex(Viewer) ? Run.World.GetKnowledgeSystemMutable().Find(Run.CivList[Viewer]) : nullptr;
			if (!Knowledge || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Layer")), &GetIntelLayerId, Layer))
			{
				Run.Fail(Index, TEXT("bad civ index or level in IntelGrant")); return true;
			}
			Knowledge->SetIntelGrant(Run.CivList[Target], Layer);
		}
		else if (Do == TEXT("Deal"))
		{
			// 提交易 / 索要（外交 w4）：{"Do":"Deal","By":0,"Target":1,"Demand":false,"Gives":[…],"Wants":[…],"Expect":"Ok"}
			//   一项：{"Kind":"金币" | "每回合金币","Amount":20} · {"Kind":"资源","Id":"Iron","Amount":2} · {"Kind":"物品","Item":"场景物品名或图名"}
			//         · {"Kind":"图纸","Id":"Skill.200097"} · {"Kind":"城市","City":"甲二城","Stay":["人"]} · {"Kind":"承诺不传教"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Target = (int32)S.GetNumberField(TEXT("Target"));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("bad civ index in Deal")); return true; }
			TArray<FDealItem> Sides[2];
			const TCHAR* Fields[2] = { TEXT("Gives"), TEXT("Wants") };
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (!S.TryGetArrayField(Fields[Side], List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const FJsonObject& O = *V->AsObject();
					FDealItem D;
					EDealItemKind Kind = EDealItemKind::Num;
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindId, Kind)) { Run.Fail(Index, TEXT("bad Kind in Deal")); return true; }
					D.Kind = (uint8)Kind;
					double Amount = 0.0;
					O.TryGetNumberField(TEXT("Amount"), Amount);
					D.Amount = (float)Amount;
					FString Text;
					if (O.TryGetStringField(TEXT("Id"), Text)) { D.Id = FName(*Text); }
					if (O.TryGetStringField(TEXT("Item"), Text))
					{
						const FItemHandle* H = Run.Items.Find(Text);
						if (!H) { H = Run.Maps.Find(Text); }
						if (!H) { Run.Fail(Index, TEXT("bad item name in Deal: ") + Text); return true; }
						D.Item = *H;
					}
					if (O.TryGetStringField(TEXT("City"), Text))
					{
						const FCityHandle* C = Run.Cities.Find(Text);
						if (!C) { Run.Fail(Index, TEXT("bad city name in Deal: ") + Text); return true; }
						D.City = *C;
					}
					const TArray<TSharedPtr<FJsonValue>>* Stay = nullptr;
					if (O.TryGetArrayField(TEXT("Stay"), Stay)) { for (const TSharedPtr<FJsonValue>& P : *Stay) { D.Stay.Add(Run.Get(P->AsString())); } }
					Sides[Side].Add(MoveTemp(D));
				}
			}
			bool bDemand = false;
			S.TryGetBoolField(TEXT("Demand"), bDemand);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDealResult Got = XWDiplomacy::ProposeDeal(Run.World, Run.CivList[By], Run.CivList[Target], Sides[0], Sides[1], bDemand);
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("propose deal: expected %s, got %s"), *Want, GetDealResultName(Got))); }
		}
		else if (Do == TEXT("DealAnswer"))
		{
			// 答复交易（外交 w4）：{"Do":"DealAnswer","By":1,"Proposer":0,"Accept":true,"Expect":"Ok"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Proposer = (int32)S.GetNumberField(TEXT("Proposer"));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Proposer)) { Run.Fail(Index, TEXT("bad civ index in DealAnswer")); return true; }
			bool bAccept = true;
			S.TryGetBoolField(TEXT("Accept"), bAccept);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDealResult Got = XWDiplomacy::AnswerDeal(Run.World, Run.CivList[By], Run.CivList[Proposer], bAccept);
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("answer deal: expected %s, got %s"), *Want, GetDealResultName(Got))); }
		}
		else if (Do == TEXT("GiveItem"))
		{
			// 往首都库放一件装备 / 特质（外交 w4）：{"Do":"GiveItem","Civ":0,"Category":"装备" | "特质","Def":"Bow"（不写取这一类第一个）,"Id":"甲剑"}，可选 "Bonus":{"敏捷":2}；"Holder":"甲民" = 放在他身上（L9c 交易第二轮）
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FString Category = S.GetStringField(TEXT("Category"));
			const FName CategoryId = Category == TEXT("Equipment") ? XWItems::GetEquipmentCategory() : Category == TEXT("Trait") ? XWItems::GetTraitCategory() : NAME_None;
			FString DefText;
			FName Def = S.TryGetStringField(TEXT("Def"), DefText) ? FName(*DefText) : NAME_None;
			if (Def.IsNone() && !CategoryId.IsNone())
			{
				TArray<FName> Defs;
				XWItems::GetDefsByCategory(CategoryId, Defs);
				if (Defs.Num() > 0) { Def = Defs[0]; }
			}
			FString HolderText;
			const FItemLocation Where = S.TryGetStringField(TEXT("Holder"), HolderText) ? FItemLocation::HeldBy(Run.Get(HolderText)) : FItemLocation::InCity(Capital);
			const FItemHandle H = Capital.IsSet() && !Def.IsNone() ? XWItems::Create(Run.World, Def, Where) : FItemHandle();
			if (!H.IsSet()) { Run.Fail(Index, TEXT("bad civ or kind in GiveItem")); return true; }
			const TSharedPtr<FJsonObject>* Bonus = nullptr;   // 装备加值直接写（AI e5）：{"Bonus":{"敏捷":2}}
			if (S.TryGetObjectField(TEXT("Bonus"), Bonus))
			{
				FItemInstance* It = Run.World.Items.Find(H);
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if (It && (*Bonus)->TryGetNumberField(GetAttributeId((EAttribute)A), Value)) { It->EquipmentBonus[A] = (float)Value; }
				}
			}
			Run.Items.Add(S.GetStringField(TEXT("Id")), H);
		}
		else if (Do == TEXT("GiveBlueprint"))
		{
			// 给文明一条术式（外交 w4）：{"Do":"GiveBlueprint","Civ":0,"Skill":"Skill.200097","Copy":true（再在首都库放一份抄本，L9c T1）}；B6-19 起拿到就会
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("bad civ in GiveBlueprint")); return true; }
			FSkillBlueprint B;
			B.Skill = FName(*S.GetStringField(TEXT("Skill")));
			Civ->SkillBlueprints.Add(B);
			bool bCopy = false;
			if (S.TryGetBoolField(TEXT("Copy"), bCopy) && bCopy) { XWSkillResearch::MakeCopy(Run.World, Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]), B.Skill); }
		}
		else if (Do == TEXT("SetStock"))
		{
			// 直接设资源存量（外交 w4）：{"Do":"SetStock","Civ":0,"Resource":"Iron","Value":3}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("bad civ in SetStock")); return true; }
			Civ->ResourceStockpile.Add(FName(*S.GetStringField(TEXT("Resource"))), (float)S.GetNumberField(TEXT("Value")));
		}
		else if (Do == TEXT("Route"))
		{
			// 直接加一条商路（外交 w3）：{"Do":"Route","Who":"商人","From":"乙城","To":"甲城"}
			const FCityHandle* From = Run.Cities.Find(S.GetStringField(TEXT("From")));
			const FCityHandle* To = Run.Cities.Find(S.GetStringField(TEXT("To")));
			if (!From || !To) { Run.Fail(Index, TEXT("bad city in Route")); return true; }
			FTradeRoute Route;
			Route.Merchant = Run.Get(Who);
			Route.HomeCity = *From;
			Route.TargetCity = *To;
			Run.World.TradeRoutes.Add(Route);
		}
		else if (Check == TEXT("Diplo"))
		{
			// 两个文明的关系（外交 w1）：A、B、State
			const int32 A = (int32)S.GetNumberField(TEXT("A")), B = (int32)S.GetNumberField(TEXT("B"));
			const FString Want = S.GetStringField(TEXT("State"));
			const FString Got = (Run.CivList.IsValidIndex(A) && Run.CivList.IsValidIndex(B)) ? GetDiplomaticStateId(XWRelations::GetState(Run.World, Run.CivList[A], Run.CivList[B])) : TEXT("?");
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("relation expected '%s', got '%s'"), *Want, *Got)); }
		}
		else if (Check == TEXT("ZOC"))
		{
			// 这一格在不在 Who 的敌方控制区里（外交 w1）：Who、Tile、Is
			const FPerson* P = Run.Person(Who);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = P && XWMoveOrders::IsInHostileZoneOfControl(Run.World, TileAt(Run, S, TEXT("Tile")), *P);   // 含哨堡（L2a-5b）
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("zone of control expected %s, got %s"), bWant ? TEXT("blocks") : TEXT("does not block"), bGot ? TEXT("blocks") : TEXT("does not block"))); }
		}
		else if (Check == TEXT("Chronicle"))
		{
			// 编年史某一类有几条（外交 w2）：Kind（名字，如「宣战」）、Count
			EChronicleKind Kind = EChronicleKind::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetChronicleKindId, Kind)) { Run.Fail(Index, TEXT("bad category in Chronicle")); return true; }
			const int32 Got = Run.World.GetChronicle().CountOf(Kind);
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("chronicle '%s' expected %d entries, got %d"), GetChronicleKindName(Kind), Want, Got)); }
		}
		else if (Check == TEXT("Weariness"))
		{
			// 文明的厌战（外交 w2；1g-2 起 = 本国的人悲痛 + 绝望的平均）：Civ、Above / Below
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("Weariness civ does not exist")); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float Weariness = XWDiplomacy::GetWarWeariness(Run.World, Run.CivList[C]);
			if (!(Weariness < Below && Weariness > Above)) { Run.Fail(Index, FString::Printf(TEXT("war weariness %.2f not in (%s, %s)"), Weariness, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("CityCare"))
		{
			// 本国对一座城的照料某一项（每年的认同，1e-2b 起取代忠诚度压力）：City、Source（Buildings / Governance；信仰动荡 2.0 落地 B6-1 删；厌战 1g-2 起不再扣认同）、Above / Below
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("bad city in CityCare")); return true; }
			const FCityCare Care = XWLoyalty::GetCityCare(*City, Run.World);
			const FString Source = S.GetStringField(TEXT("Source"));
			const float* Got = Source == TEXT("Buildings") ? &Care.Buildings : Source == TEXT("Governance") ? &Care.Governance : nullptr;
			if (!Got) { Run.Fail(Index, FString::Printf(TEXT("bad source %s in CityCare"), *Source)); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(*Got < Below && *Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("care %s %.2f not in (%s, %s)"), *Source, *Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("CivBuilding"))
		{
			// 一个文明所有城里某种楼有几栋（5d-1 建城送楼；按「同一种」算，神的特色替换的也算被替换的那种）：{"Check":"CivBuilding","Civ":0,"Building":"Monument","Count":1}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FName Building(*S.GetStringField(TEXT("Building")));
			int32 Count = 0;
			TArray<FCityHandle> Cs;
			if (Run.CivList.IsValidIndex(CivIndex)) { Run.World.GetCities().GetCitiesOf(Run.CivList[CivIndex], Cs); }
			for (FCityHandle C : Cs)
			{
				TArray<FDistrictHandle> Ds;
				Run.World.GetDistricts().GetDistrictsOf(C, Ds);
				for (FDistrictHandle DH : Ds) { if (const FDistrict* D = Run.World.GetDistricts().Find(DH); D && D->HasBuilding(Building)) { ++Count; } }
			}
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("civ %d has %d %s, expected %d"), CivIndex, Count, *Building.ToString(), Want)); }
		}
		else if (Check == TEXT("Net"))
		{
			// 关系网络里一条值（5c 教义）：{"Check":"Net","From":"甲","Kind":"Hatred","To":"乙","AtLeast":20,"AtMost":20}；
			// 节点写人 Id、"Self"（心境）、"Civ:0"（第几个文明，L1d）或 "God:0"（那个文明的主神）；写了 "RatioOf":{"From":..,"To":..} 就比这一条是那一条的几倍（Ratio）
			auto Node = [&Run](const FString& Text)
			{
				if (Text == TEXT("Self")) { return FNetNode::MakeSelf(); }
				if (Text.StartsWith(TEXT("Civ:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					return Run.CivList.IsValidIndex(C) ? FNetNode::Of(Run.CivList[C]) : FNetNode();
				}
				if (Text.StartsWith(TEXT("God:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					const FCivilization* FC = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
					return FC ? FNetNode::Of(FC->PrimaryGod) : FNetNode();
				}
				if (Text.StartsWith(TEXT("City:")))   // 城（L4：欠饷、减免的计数）
				{
					const FCityHandle* H = Run.Cities.Find(Text.RightChop(5));
					return H ? FNetNode::Of(*H) : FNetNode();
				}
				return FNetNode::Of(Run.Get(Text));
			};
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const float Got = XWNetwork::Get(Run.World, Node(S.GetStringField(TEXT("From"))), Kind, Node(S.GetStringField(TEXT("To"))));
			const TSharedPtr<FJsonObject>* Other = nullptr;
			if (S.TryGetObjectField(TEXT("RatioOf"), Other))
			{
				const float Base = XWNetwork::Get(Run.World, Node((*Other)->GetStringField(TEXT("From"))), Kind, Node((*Other)->GetStringField(TEXT("To"))));
				const float Want = (float)S.GetNumberField(TEXT("Ratio"));
				if (Base <= 0.0f || !FMath::IsNearlyEqual(Got / Base, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("net %s %.3f / %.3f expected x%.3f"), *Kind.ToString(), Got, Base, Want)); }
				return true;
			}
			double AtLeast = -TNumericLimits<double>::Max(), AtMost = TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			S.TryGetNumberField(TEXT("AtMost"), AtMost);
			if (Got < AtLeast - 0.001 || Got > AtMost + 0.001) { Run.Fail(Index, FString::Printf(TEXT("net %s %.3f not in [%s, %s]"), *Kind.ToString(), Got, *FString::SanitizeFloat(AtLeast), *FString::SanitizeFloat(AtMost))); }
		}
		else if (Check == TEXT("Opinion"))
		{
			// 关系值（外交 w3）：From、Toward；Source（来源名，如「对我宣战」；不写 = 总数）；Above / Below；可写 Level（友好 / 中立 / 敌视）
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Opinion")); return true; }
			const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(Run.World, Run.CivList[From], Run.CivList[Toward]);
			FString SourceName;
			float Got = B.Total;
			if (S.TryGetStringField(TEXT("Source"), SourceName) && (SourceName == TEXT("Goodwill") || SourceName == TEXT("Grievance")))
			{
				Got = SourceName == TEXT("Goodwill") ? B.Goodwill : -B.Grievance;   // 恩、怨（2.0 落地 B8-1；怨按扣分算负数）
			}
			else if (!SourceName.IsEmpty())
			{
				EOpinionSource Source = EOpinionSource::Num;
				if (!XWData::FindEnumByName(SourceName, &GetOpinionSourceId, Source)) { Run.Fail(Index, TEXT("bad source name in Opinion")); return true; }
				Got = B.Contributions[(int32)Source];
			}
			else { SourceName = TEXT("Total"); }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("opinion '%s' %.4f not in (%s, %s)"), *SourceName, Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
			FString Level;
			if (S.TryGetStringField(TEXT("Level"), Level) && Level != XWDiplomacy::GetOpinionLevelId(Run.World, B.Total))
			{
				Run.Fail(Index, FString::Printf(TEXT("opinion level expected '%s', got '%s'"), *Level, XWDiplomacy::GetOpinionLevelName(Run.World, B.Total)));
			}
		}
		else if (Check == TEXT("Intel"))
		{
			// 实际情报层（外交 w3）：Viewer、Target、Layer（层名，如「L3 内政」）
			const int32 Viewer = (int32)S.GetNumberField(TEXT("Viewer")), Target = (int32)S.GetNumberField(TEXT("Target"));
			if (!Run.CivList.IsValidIndex(Viewer) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("bad civ index in Intel")); return true; }
			const FString Want = S.GetStringField(TEXT("Layer"));
			const FString Got = GetIntelLayerId(XWDiplomacy::GetIntelLevel(Run.World, Run.CivList[Viewer], Run.CivList[Target]));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("intel level expected '%s', got '%s'"), *Want, *Got)); }
		}
		else if (Check == TEXT("MayEnter"))
		{
			// 边界让不让进（外交 w5）：Who、Tile、Is
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = XWDiplomacy::MayEnterTerritory(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s entering that tile: expected %s, got %s"), *Who, bWant ? TEXT("enterable") : TEXT("not enterable"), bGot ? TEXT("enterable") : TEXT("not enterable"))); }
		}
		else if (Check == TEXT("Territory"))
		{
			// 这个人脚下是哪个文明的领土（外交 w5）：Who；Civ（-1 = 不归任何文明）或 NotCiv
			const FPerson* P = Run.Person(Who);
			if (!P || !P->IsOnMap()) { Run.Fail(Index, Who + TEXT(" is not on the map")); return true; }
			const FCity* City = Run.World.GetCities().Find(Run.World.GetCities().GetTileOwner(P->TileIndex));
			const int32 Got = City && City->Civilization.IsSet() ? Run.CivList.IndexOfByKey(City->Civilization) : -1;
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Civ"), Want) && Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s should stand on civ %d territory, got %d"), *Who, Want, Got)); }
			if (S.TryGetNumberField(TEXT("NotCiv"), Want) && Got == Want) { Run.Fail(Index, FString::Printf(TEXT("%s should not stand on civ %d territory"), *Who, Want)); }
		}
		else if (Check == TEXT("Agreements"))
		{
			// 30 回合协议条数（外交 w4）：Giver、Receiver、Count；可写 Kind（每回合金币 / 承诺不传教）
			const int32 Giver = (int32)S.GetNumberField(TEXT("Giver")), Receiver = (int32)S.GetNumberField(TEXT("Receiver"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(Giver) ? Run.World.GetEntities().FindCivilization(Run.CivList[Giver]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(Receiver)) { Run.Fail(Index, TEXT("bad civ index in Agreements")); return true; }
			EDealItemKind Kind = EDealItemKind::Num;
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText) && XWData::FindEnumByName(KindText, &GetDealItemKindId, Kind);
			int32 Got = 0;
			TArray<FDealAgreement> Agreements;
			XWDiplomacy::GetAgreements(Run.World, Run.CivList[Giver], Agreements);
			for (const FDealAgreement& Ag : Agreements) { if (Ag.Receiver == Run.CivList[Receiver] && (!bKind || Ag.Kind == (uint8)Kind)) { ++Got; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("agreements expected %d, got %d"), Want, Got)); }
		}
		else if (Check == TEXT("Offer"))
		{
			// 挂着的交易提议（外交 w4）：From、To、Is
			const int32 From = (int32)S.GetNumberField(TEXT("From")), To = (int32)S.GetNumberField(TEXT("To"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("bad civ index in Offer")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			FDealOffer Offer;
			if (XWDiplomacy::FindDealOffer(Run.World, Run.CivList[From], Run.CivList[To], Offer) != bWant) { Run.Fail(Index, FString::Printf(TEXT("offer expected %s"), bWant ? TEXT("pending") : TEXT("none"))); }
		}
		else if (Check == TEXT("ItemCiv"))
		{
			// 物品在哪个文明的城库里（外交 w4）：Item（场景物品名或图名）、Civ（-1 = 不在任何城库）
			FString Name = S.GetStringField(TEXT("Item"));
			const FItemHandle* H = Run.Items.Find(Name);
			if (!H) { H = Run.Maps.Find(Name); }
			const FItemInstance* Item = H ? Run.World.Items.Find(*H) : nullptr;
			const FCity* City = Item && Item->Where.Place == EItemPlace::City ? Run.World.GetCities().Find(Item->Where.City) : nullptr;
			const int32 Got = City ? Run.CivList.IndexOfByKey(City->Civilization) : -1;
			const int32 Want = (int32)S.GetNumberField(TEXT("Civ"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s expected in civ %d's stock, got %d"), *Name, Want, Got)); }
		}
		else if (Check == TEXT("Delegation"))
		{
			// From 有没有向 To 派代表团（外交 w3）：From、To、Is
			const int32 From = (int32)S.GetNumberField(TEXT("From")), To = (int32)S.GetNumberField(TEXT("To"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("bad civ index in Delegation")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWDiplomacy::HasDelegation(Run.World, Run.CivList[From], Run.CivList[To]) != bWant) { Run.Fail(Index, FString::Printf(TEXT("delegation expected %s"), bWant ? TEXT("present") : TEXT("absent"))); }
		}
		else if (Check == TEXT("Friction"))
		{
			// 信仰摩擦（外交 w2b）：From、Toward、Above / Below
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Friction")); return true; }
			const float Got = XWDiplomacy::GetFaithFriction(Run.World, Run.CivList[From], Run.CivList[Toward]);
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("faith friction %.4f not in (%s, %s)"), Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else { return false; }
		return true;
	}


	/** 第 6 步 6d / 6g 加的步骤（构筑神迹当场建成、人身上的词条、人的效果、首都库的装备）；认领了返回 true */
	bool RunGearStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Wonder"))
		{
			// 当场建成一座构筑神迹（第 6 步 6d）：{"Do":"Wonder","City":"甲城","Id":"Pyramids","Tile":[列,行],"Expect":"Ok"}；照常查位置、途径、时代
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("no such city in Wonder")); return true; }
			const EWonderResult Got = XWWonder::BuildNow(Run.World, *City, FName(*S.GetStringField(TEXT("Id"))), TileAt(Run, S, TEXT("Tile")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			if (Want == TEXT("Ok") ? Got != EWonderResult::Ok : Got == EWonderResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("wonder expected %s, got %d"), *Want, (int32)Got)); }
		}
		else if (Check == TEXT("Affixes"))
		{
			// 人身上的词条（装备 6g-2、异化 6d）：{"Check":"Affixes","Who":"甲","From":"Mutation"|"Gear","Is":["Affix.X",…]}，顺序要一样，空数组 = 没有
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, TEXT("person is gone")); return true; }
			const TArray<FName>& Got = S.GetStringField(TEXT("From")) == TEXT("Gear") ? P->GearAffixes : P->MutationAffixes;
			TArray<FName> Want;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Is"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Want.Add(FName(*V->AsString())); } }
			if (Got != Want)
			{
				TArray<FString> G;
				for (FName N : Got) { G.Add(N.ToString()); }
				Run.Fail(Index, FString::Printf(TEXT("%s affixes are [%s]"), *Who, *FString::Join(G, TEXT(", "))));
			}
		}
		else if (Check == TEXT("PersonModifier"))
		{
			// 一个人某项人的效果合起来的点数（异化的四维，6d）：{"Check":"PersonModifier","Who":"甲","Effect":"Attr.Intelligence","Flat":9.9}，±0.001
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, TEXT("person is gone")); return true; }
			const float Got = XWModifiers::Get(Run.World, FModifierTarget::OfPerson(Run.Get(Who)), FName(*S.GetStringField(TEXT("Effect")))).Flat;
			const float Want = (float)S.GetNumberField(TEXT("Flat"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s flat expected %.2f, got %.2f"), *Who, *S.GetStringField(TEXT("Effect")), Want, Got)); }
		}
		else if (Check == TEXT("VaultEquipment"))
		{
			// 首都库里的装备（6g）：{"Check":"VaultEquipment","Civ":0,"Def":"Dagger","Tier":"Mythic","Affixes":2,"Bonus":{"Agility":9.9}}，找一件对得上的
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			EGearTier Tier = EGearTier::Common;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Tier")), &GetGearTierId, Tier)) { Run.Fail(Index, TEXT("unknown gear tier")); return true; }
			const FName Def(*S.GetStringField(TEXT("Def")));
			int32 WantAffixes = -1;
			S.TryGetNumberField(TEXT("Affixes"), WantAffixes);
			const TSharedPtr<FJsonObject>* Bonus = nullptr;
			S.TryGetObjectField(TEXT("Bonus"), Bonus);
			TArray<FItemHandle> Stock;
			if (Capital.IsSet()) { XWItems::GetStoredIn(Run.World, Capital, Stock); }
			FString Seen;
			const bool bFound = Stock.ContainsByPredicate([&](FItemHandle H)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				if (!It || It->DefId != Def) { return false; }
				Seen += FString::Printf(TEXT(" [tier %d, affixes %d]"), (int32)It->Tier, It->Affixes.Num());
				if (It->Tier != (uint8)Tier || (WantAffixes >= 0 && It->Affixes.Num() != WantAffixes)) { return false; }
				for (int32 A = 0; Bonus && A < (int32)EAttribute::Num; ++A)
				{
					double V = 0.0;
					if ((*Bonus)->TryGetNumberField(GetAttributeId((EAttribute)A), V) && !FMath::IsNearlyEqual(It->EquipmentBonus[A], (float)V, 0.01f)) { return false; }
				}
				return true;
			});
			if (!bFound) { Run.Fail(Index, FString::Printf(TEXT("no matching %s in the capital vault;%s"), *Def.ToString(), *Seen)); }
		}
		else { return false; }
		return true;
	}

	/** 第一版落地 L1a / L1b 加的步骤（差事、持有的账对账）：从 RunStep 拆出来——那条 else if 链太长，MSVC 报「块嵌套太深」。认领了返回 true */
	bool RunLedgerStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Capture"))
		{
			// 攻下一座城（第一版落地 L2d）：{"Do":"Capture","City":"门扉","Civ":0,"By":"甲兵"}——走 `XWCityDefense::Capture`（算攻下）；By = 第一个进城的人（战利品分他一份，L4-6，可省）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			FString By;
			S.TryGetStringField(TEXT("By"), By);
			if (!City || !Run.CivList.IsValidIndex(C) || !XWCityDefense::Capture(Run.World, *City, Run.CivList[C], /*bConquest*/ true, /*bLiberation*/ false, By.IsEmpty() ? FPersonHandle() : Run.Get(By))) { Run.Fail(Index, TEXT("Capture failed")); }
			return true;
		}
		if (Do == TEXT("Promoted"))
		{
			// 记一次晋升（不走吃安抚物，只改阶、发世界事件「晋升」，测时代用；L2d）：{"Do":"Promoted","Who":"甲","Rank":"Bishop"}
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			ESequenceRank Rank = ESequenceRank::Num;
			if (!P || !XWData::FindEnumByName(S.GetStringField(TEXT("Rank")), &GetSequenceRankId, Rank)) { Run.Fail(Index, TEXT("Promoted: bad person or rank")); return true; }
			P->Rank = Rank;
			FWorldEvent E;
			E.Kind = EWorldEventKind::Promoted;
			E.Person = Run.Get(Who);
			E.Count = (int32)Rank;
			XWEvents::Note(Run.World, MoveTemp(E));
			return true;
		}
		if (Check == TEXT("Era"))
		{
			// 世界现在的时代（L2d）：{"Check":"Era","Is":"Classical"}
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Want != GetEraId(XWEra::GetEra(Run.World))) { Run.Fail(Index, FString::Printf(TEXT("era expected %s, got %s"), *Want, GetEraId(XWEra::GetEra(Run.World)))); }
			return true;
		}
		if (Check == TEXT("GameOver"))
		{
			// 灭亡结局（L2d）：{"Check":"GameOver","Is":true,"Cause":"Other"}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Run.World.bGameOver != bWant) { Run.Fail(Index, FString::Printf(TEXT("game over expected %d, got %d"), bWant ? 1 : 0, Run.World.bGameOver ? 1 : 0)); return true; }
			FString Cause;
			if (S.TryGetStringField(TEXT("Cause"), Cause) && Run.World.EndingCause != FName(*Cause)) { Run.Fail(Index, FString::Printf(TEXT("ending cause expected %s, got %s"), *Cause, *Run.World.EndingCause.ToString())); }
			return true;
		}
		if (Check == TEXT("ProjectTurns"))
		{
			// 有结果型项目在这座城要挂几回合（熟手缩短，L2a-5c）：{"Check":"ProjectTurns","City":"甲城","Project":"HiddenOracle","Is":4}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FProjectDef* Def = XWProject::Find(FName(*S.GetStringField(TEXT("Project"))));
			if (!City || !Def) { Run.Fail(Index, TEXT("bad City or Project in ProjectTurns")); return true; }
			const int32 Have = XWProject::GetTurns(Run.World, *City, *Def);
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Have != Want) { Run.Fail(Index, FString::Printf(TEXT("project turns expected %d, got %d"), Want, Have)); }
			return true;
		}
		if (Check == TEXT("GoldMaintenance"))
		{
			// 这座城区域与建筑每回合的金币维护费（L2a-5a）：{"Check":"GoldMaintenance","City":"甲城","Is":3}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("bad City in GoldMaintenance")); return true; }
			const float Have = Run.World.GetDistricts().GetCityGoldMaintenance(*City);
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Have, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("gold maintenance expected %.2f, got %.2f"), Want, Have)); }
			return true;
		}
		if (Do == TEXT("Light"))
		{
			// 中途点亮星（连前置，第一版落地 L2a）：{"Do":"Light","Civ":0,"Stars":["Star.TempleFire"]}
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Stars = nullptr;
			if (!Civ || !S.TryGetArrayField(TEXT("Stars"), Stars)) { Run.Fail(Index, TEXT("Light: bad civ or no Stars")); return true; }
			for (const TSharedPtr<FJsonValue>& V : *Stars)
			{
				const FName Id(*V->AsString());
				if (!Run.World.GetTrees().FindNode(Id)) { Run.Fail(Index, TEXT("Light: no such star ") + V->AsString()); return true; }
				ScenarioLightStar(Run.World, *Civ, Id);
			}
			return true;
		}
		else if (Do == TEXT("StartErrand"))
		{
			// 派差事（第一版落地 L1b）：{"Do":"StartErrand","Name":"巡查","Kind":"Inspect","Leader":"甲臣","Members":["甲兵"],"Turns":6,"GrantGold":30,"Expect":"LeaderBusy"}
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Run.Get(S.GetStringField(TEXT("Leader")));
			const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Members)) { for (const TSharedPtr<FJsonValue>& M : *Members) { O.Members.Add(Run.Get(M->AsString())); } }
			S.TryGetNumberField(TEXT("Turns"), O.Turns);
			double Gold = 0.0;
			if (S.TryGetNumberField(TEXT("GrantGold"), Gold)) { O.GrantGold = (float)Gold; }
			FString Why;
			const int32 Id = XWErrands::Start(Run.World, O, &Why);
			FString Expect;
			if (S.TryGetStringField(TEXT("Expect"), Expect))
			{
				if (Id != INDEX_NONE || Why != Expect) { Run.Fail(Index, FString::Printf(TEXT("StartErrand expected %s, got %s"), *Expect, Id != INDEX_NONE ? TEXT("started") : *Why)); }
				return true;
			}
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("StartErrand failed: ") + Why); return true; }
			Run.Marks.Add(TEXT("#Errand") + S.GetStringField(TEXT("Name")), (float)Id);
			return true;
		}
		else if (Do == TEXT("ErrandProgress") || Do == TEXT("AbandonErrand"))
		{
			// {"Do":"ErrandProgress","Name":"巡查","Delta":100} / {"Do":"AbandonErrand","Name":"巡查"}
			const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Name")));
			if (!Id) { Run.Fail(Index, TEXT("no such errand")); return true; }
			if (Do == TEXT("AbandonErrand")) { XWErrands::Abandon(Run.World, (int32)*Id); }
			else { XWErrands::AddProgress(Run.World, (int32)*Id, (float)S.GetNumberField(TEXT("Delta"))); }
			return true;
		}
		else if (Check == TEXT("Errand"))
		{
			// 差事（第一版落地 L1b）：{"Check":"Errand","Name":"巡查","Status":"Succeeded","Grade":"Perfect","MinProgress":1,"Rewards":1,"Ended":true}
			// 指令开的差事（地块经营，L2a-5b）用 "Leader":"人"（可加 "Kind":"TileWork"）：取这个人当队长的最近一桩
			const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Name")));
			const FErrand* E = Id ? XWErrands::Find(Run.World, (int32)*Id) : nullptr;
			FString LeaderName, KindName;
			if (!E && S.TryGetStringField(TEXT("Leader"), LeaderName))
			{
				S.TryGetStringField(TEXT("Kind"), KindName);
				const FPersonHandle Leader = Run.Get(LeaderName);
				for (int32 I = Run.World.Errands.List.Num() - 1; I >= 0 && !E; --I)
				{
					const FErrand& Each = Run.World.Errands.List[I];
					if (Each.Leader == Leader && (KindName.IsEmpty() || Each.Kind == FName(*KindName))) { E = &Each; }
				}
			}
			if (!E) { Run.Fail(Index, TEXT("no such errand")); return true; }
			FString Text;
			if (S.TryGetStringField(TEXT("Status"), Text) && Text != GetErrandStatusId(E->Status)) { Run.Fail(Index, FString::Printf(TEXT("status expected %s, got %s"), *Text, GetErrandStatusId(E->Status))); }
			if (S.TryGetStringField(TEXT("Grade"), Text) && Text != GetErrandGradeId(E->Grade)) { Run.Fail(Index, FString::Printf(TEXT("grade expected %s, got %s"), *Text, GetErrandGradeId(E->Grade))); }
			double Min = 0.0;
			if (S.TryGetNumberField(TEXT("MinProgress"), Min) && E->Progress < Min) { Run.Fail(Index, FString::Printf(TEXT("progress expected at least %.1f, got %.1f"), Min, E->Progress)); }
			int32 Rewards = 0;
			if (S.TryGetNumberField(TEXT("Rewards"), Rewards) && E->Rewards.Num() != Rewards) { Run.Fail(Index, FString::Printf(TEXT("rewards expected %d, got %d"), Rewards, E->Rewards.Num())); }
			bool bEnded = false;
			if (S.TryGetBoolField(TEXT("Ended"), bEnded) && bEnded != (E->Status != EErrandStatus::Active)) { Run.Fail(Index, FString::Printf(TEXT("ended expected %d, status %s"), bEnded ? 1 : 0, GetErrandStatusId(E->Status))); }
			return true;
		}
		else if (Do == TEXT("WriteDoc"))
		{
			// 写文书（第一版落地 L1c）：{"Do":"WriteDoc","Name":"禀报","Speaker":"甲臣","True":100,"Stated":80,"Status":"Concealed","Said":"Doc.Demo.Report.Said","Inner":"Doc.Demo.Report.Inner"}
			FDocument D;
			D.Kind = TEXT("Scenario");
			D.Speaker = FNetNode::Of(Run.Get(S.GetStringField(TEXT("Speaker"))));
			FDocFact& F = D.Facts.AddDefaulted_GetRef();
			F.Key = TEXT("Tribute");
			F.TrueValue = (float)S.GetNumberField(TEXT("True"));
			F.StatedValue = (float)S.GetNumberField(TEXT("Stated"));
			FString Status;
			if (S.TryGetStringField(TEXT("Status"), Status)) { for (int32 I = 0; I < (int32)EFactStatus::Num; ++I) { if (Status == GetFactStatusId((EFactStatus)I)) { F.Status = (EFactStatus)I; } } }
			D.Said.Source = EWordingSource::Template;
			D.Said.Key = FName(*S.GetStringField(TEXT("Said")));
			D.Inner.Source = EWordingSource::Template;
			D.Inner.Key = XWDocs::PickTemplateKey(D, *S.GetStringField(TEXT("Inner")));
			Run.Marks.Add(TEXT("#Doc") + S.GetStringField(TEXT("Name")), (float)XWDocs::Write(Run.World, MoveTemp(D)));
			return true;
		}
		else if (Do == TEXT("AlterDoc"))
		{
			// 改写（L1c）：{"Do":"AlterDoc","Name":"改过","From":"禀报","Editor":"甲吏","Stated":60,"EditorInner":"Doc.Demo.Report.EditorInner"}
			const float* From = Run.Marks.Find(TEXT("#Doc") + S.GetStringField(TEXT("From")));
			if (!From) { Run.Fail(Index, TEXT("no such document")); return true; }
			FDocFact Change;
			Change.Key = TEXT("Tribute");
			Change.StatedValue = (float)S.GetNumberField(TEXT("Stated"));
			FDocText EditorInner;
			EditorInner.Source = EWordingSource::Template;
			EditorInner.Key = FName(*S.GetStringField(TEXT("EditorInner")));
			const int32 Id = XWDocs::Alter(Run.World, (int32)*From, Run.Get(S.GetStringField(TEXT("Editor"))), { Change }, FDocText(), EditorInner);
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("AlterDoc failed")); return true; }
			Run.Marks.Add(TEXT("#Doc") + S.GetStringField(TEXT("Name")), (float)Id);
			return true;
		}
		else if (Do == TEXT("Language"))
		{
			// 切语言（L1c 测文书按当前语言重新渲染）：{"Do":"Language","Culture":"ja"}；场景结束前切回来
			XWText::SetLanguage(S.GetStringField(TEXT("Culture")));
			return true;
		}
		else if (Check == TEXT("Doc"))
		{
			// 文书（L1c）：{"Check":"Doc","Name":"禀报","Truthful":false,"SaidHas":"80","InnerHas":"100","Parent":"禀报"}
			const float* Id = Run.Marks.Find(TEXT("#Doc") + S.GetStringField(TEXT("Name")));
			const FDocument* D = Id ? XWDocs::Find(Run.World, (int32)*Id) : nullptr;
			if (!D) { Run.Fail(Index, TEXT("no such document")); return true; }
			const FString Said = XWDocs::RenderSaid(Run.World, *D), Inner = XWDocs::RenderInner(Run.World, *D);
			bool bTruthful = true;
			if (S.TryGetBoolField(TEXT("Truthful"), bTruthful) && bTruthful != XWDocs::IsTruthful(*D)) { Run.Fail(Index, FString::Printf(TEXT("truthful expected %d"), bTruthful ? 1 : 0)); }
			FString Want;
			if (S.TryGetStringField(TEXT("SaidHas"), Want) && !Said.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("said '%s' lacks '%s'"), *Said, *Want)); }
			if (S.TryGetStringField(TEXT("InnerHas"), Want) && !Inner.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("inner '%s' lacks '%s'"), *Inner, *Want)); }
			if (S.TryGetStringField(TEXT("InnerLacks"), Want) && Inner.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("inner '%s' should not have '%s'"), *Inner, *Want)); }
			if (S.TryGetStringField(TEXT("Parent"), Want))
			{
				const float* P = Run.Marks.Find(TEXT("#Doc") + Want);
				if (!P || D->Parent != (int32)*P) { Run.Fail(Index, FString::Printf(TEXT("parent expected %s"), *Want)); }
			}
			return true;
		}
		else if (Do == TEXT("NetWrite") || Check == TEXT("NetLabel") || Do == TEXT("Count") || Check == TEXT("Count"))
		{
			// 关系网络任意两点（第一版落地 L1d）：点写人 Id、"Civ:0"（第几个文明）、"God:0"（那个文明的主神）
			// {"Do":"NetWrite","From":"Civ:0","Kind":"Ally","To":"Civ:1","Value":1,"Expect":false}；{"Check":"NetLabel","From":"Civ:1","Kind":"Ally","To":"Civ:0","Has":true}
			// {"Do":"Count","From":"甲","To":"乙","Counter":"Rescues","Delta":1,"Expect":false}；{"Check":"Count","From":"甲","To":"乙","Counter":"Rescues","Is":1}
			auto Node = [&Run](const FString& Text)
			{
				if (Text.StartsWith(TEXT("Civ:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					return Run.CivList.IsValidIndex(C) ? FNetNode::Of(Run.CivList[C]) : FNetNode();
				}
				if (Text.StartsWith(TEXT("God:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					const FCivilization* FC = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
					return FC ? FNetNode::Of(FC->PrimaryGod) : FNetNode();
				}
				if (Text.StartsWith(TEXT("City:")))   // 城（L4：欠饷、减免的计数）
				{
					const FCityHandle* H = Run.Cities.Find(Text.RightChop(5));
					return H ? FNetNode::Of(*H) : FNetNode();
				}
				return FNetNode::Of(Run.Get(Text));
			};
			const FNetNode From = Node(S.GetStringField(TEXT("From"))), To = Node(S.GetStringField(TEXT("To")));
			bool bExpect = true;
			S.TryGetBoolField(TEXT("Expect"), bExpect);
			if (Do == TEXT("NetWrite"))
			{
				const FName Kind(*S.GetStringField(TEXT("Kind")));
				const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
				const float Value = (float)S.GetNumberField(TEXT("Value"));
				FString Why;
				const bool bOk = Def && (Def->bLabel ? XWNetwork::SetLabel(Run.World, From, Kind, To, Value > 0.0f, TEXT("Scenario"), FNetNode(), &Why)
					: XWNetwork::SetValue(Run.World, From, Kind, To, Value, TEXT("Scenario"), FNetNode(), &Why));
				if (bOk != bExpect) { Run.Fail(Index, FString::Printf(TEXT("NetWrite %s expected %s: %s"), *Kind.ToString(), bExpect ? TEXT("ok") : TEXT("refused"), Def ? *Why : TEXT("unknown kind"))); }
			}
			else if (Check == TEXT("NetLabel"))
			{
				bool bHas = true;
				S.TryGetBoolField(TEXT("Has"), bHas);
				if (XWNetwork::HasLabel(Run.World, From, FName(*S.GetStringField(TEXT("Kind"))), To) != bHas) { Run.Fail(Index, FString::Printf(TEXT("label %s expected %d"), *S.GetStringField(TEXT("Kind")), bHas ? 1 : 0)); }
			}
			else if (Do == TEXT("Count"))
			{
				int32 Delta = 1;
				S.TryGetNumberField(TEXT("Delta"), Delta);
				const bool bOk = XWNetwork::AddCount(Run.World, From, To, FName(*S.GetStringField(TEXT("Counter"))), Delta);
				if (bOk != bExpect) { Run.Fail(Index, FString::Printf(TEXT("Count %s expected %s"), *S.GetStringField(TEXT("Counter")), bExpect ? TEXT("ok") : TEXT("refused"))); }
			}
			else
			{
				const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
				const int32 Got = XWNetwork::GetCount(Run.World, From, To, FName(*S.GetStringField(TEXT("Counter"))));
				if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("count %s expected %d, got %d"), *S.GetStringField(TEXT("Counter")), Want, Got)); }
			}
			return true;
		}
		else if (Check == TEXT("LedgerAudit"))
		{
			// 持有的账对得上（第一版落地 L1a）：所有余额之和 = 和外面进出之差
			FString Detail;
			const float Gap = XWHoldings::Audit(Run.World, &Detail);
			if (Gap > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("ledger gap %.4f: %s"), Gap, *Detail)); }
			return true;
		}
		return false;
	}

	/** 理性之树与神性（第一版落地 L5a：凝聚、神的神性、征兵按比例、人死理性去主信的神）的几步 */
	/** 族群、营地、人传人、古神（第一版落地 L5c） */
	bool RunCampStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		static const TSet<FString> Dos = { TEXT("LoyalAll"), TEXT("Protagonist"), TEXT("KinFaith"), TEXT("Identity"), TEXT("GodReason"), TEXT("GodStates"), TEXT("SameFront"), TEXT("Faith") };   // 族群、营地、先知、收留、入城队列 2.0 落地 B1-11 删了
		static const TSet<FString> Checks = { TEXT("GodElder") };
		if (!Dos.Contains(Do) && !Checks.Contains(Check)) { return false; }
		const int32 C = S.HasField(TEXT("Civ")) ? (int32)S.GetNumberField(TEXT("Civ")) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		if (Do == TEXT("KinFaith")) { XWMissionary::TickKinFaith(Run.World); return true; }
		if (Do == TEXT("Identity"))   // {"Do":"Identity","Who":"族丙","Civ":0,"Value":25}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), TEXT("Identification"), FNetNode::Of(Civ), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("Protagonist"))   // 这个人当主角（L9c 派遣树只控主角：战斗里只等主角）：{"Do":"Protagonist","Who":"甲兵"}
		{
			if (FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who))) { P->bProtagonist = true; }
			return true;
		}
		if (Do == TEXT("LoyalAll"))   // 这个文明的人（含城里自动长出来的）全都尊敬王、对王忠诚，两样都设成 Value（默认 100；不动信仰，免得牵出晋升；L9c 派遣树：首都的人也要过听令）：{"Do":"LoyalAll","Civ":0}
		{
			double Value = 100.0;
			S.TryGetNumberField(TEXT("Value"), Value);
			const FPersonHandle King = Run.World.GetRulerOf(Civ);
			const FCivilization* Subjects = Run.World.GetEntities().FindCivilization(Civ);
			TArray<FPersonHandle> All = Subjects && King.IsSet() ? Subjects->People : TArray<FPersonHandle>();
			TArray<FCityHandle> Mine;
			Run.World.GetCities().GetCitiesOf(Civ, Mine);
			for (FCityHandle CH : King.IsSet() ? Mine : TArray<FCityHandle>())   // 城里自动长出来的市民不一定在 People 里
			{
				if (const FCity* City = Run.World.GetCities().Find(CH)) { for (FPersonHandle H : City->Citizens) { All.AddUnique(H); } }
			}
			for (FPersonHandle H : All)
			{
				if (H == King) { continue; }
				XWNetwork::SetValue(Run.World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), (float)Value, TEXT("Scenario"));
				XWNetwork::SetValue(Run.World, FNetNode::Of(H), TEXT("Loyalty"), FNetNode::Of(King), (float)Value, TEXT("Scenario"));
			}
			return true;
		}
		if (Do == TEXT("Faith"))   // 对这个文明的神的信仰度直接设成 Value，主信照立场重算：{"Do":"Faith","Who":"族乙","Civ":1,"Value":0}
		{
			const FGodHandle God = XWPantheon::FindGodOf(Run.World, Civ);
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), TEXT("Faith"), FNetNode::Of(God), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
			XWStances::AddFaith(Run.World, Run.Get(Who), God, 0.0f, TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("GodReason"))   // 这个文明的神的理性、神性：{"Do":"GodReason","Civ":1,"Reason":100,"Divinity":10}
		{
			FGod* G = Run.World.GetGods().Find(XWPantheon::FindGodOf(Run.World, Civ));
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Reason"), V)) { G->Reason = (float)V; }
			if (S.TryGetNumberField(TEXT("Divinity"), V)) { G->Divinity = (float)V; }
			return true;
		}
		if (Do == TEXT("GodStates")) { XWDivineState::TickGodStates(Run.World); return true; }
		if (Do == TEXT("SameFront")) { XWDivineState::TickYearSameFront(Run.World); return true; }
		if (Check == TEXT("GodElder"))   // {"Check":"GodElder","Civ":1,"Is":true}
		{
			const FGod* G = Run.World.GetGods().Find(XWPantheon::FindGodOf(Run.World, Civ));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!G || (G->State == EGodState::Elder) != bWant) { Run.Fail(Index, FString::Printf(TEXT("elder expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 神谕（第一版落地 L5b）：Civ = 第几个文明（座 = 它的神 → 它；写了 Who 就是那个人的神选座）；Line Main / Side */
	bool RunOracleStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (!Do.StartsWith(TEXT("Oracle")) && !Check.StartsWith(TEXT("Oracle"))) { return false; }
		const int32 C = S.HasField(TEXT("Civ")) ? (int32)S.GetNumberField(TEXT("Civ")) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		const FGodHandle God = XWPantheon::FindGodOf(Run.World, Civ);
		if (Do == TEXT("OracleYear")) { XWOracles::TickYear(Run.World); return true; }
		if (Do == TEXT("OracleGaze"))   // 这个文明的神对 Who 的注视度设成 Value：{"Do":"OracleGaze","Civ":1,"Who":"甲修","Value":30}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(Run.Get(Who)), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
			return true;
		}
		if (Check == TEXT("OracleBlight"))   // {"Check":"OracleBlight","City":"乙城","Is":15}
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const float Got = City ? XWOracles::GetBlightPercent(Run.World, *City) : -1.0f;
			if (!FMath::IsNearlyEqual(Got, (float)S.GetNumberField(TEXT("Is")), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("blight expected %.1f, got %.1f"), S.GetNumberField(TEXT("Is")), Got)); }
			return true;
		}
		return false;
	}

	/** 探索的场景步骤（第一版落地 L5d）：落叶之地、探索点、章节、守卫；放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深 */
	bool RunExploreStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("LeafSite"))
		{
			// 放一处落叶之地并出图（L5d，原藏宝点）：{"Do":"LeafSite","City":"甲城","Tile":[列,行],"Kind":"Leaf.Wood","Difficulty":1,"Map":"图1"}（Kind 不写 = 看地形；Difficulty 不写 = 按离城远近）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString KindText;
			S.TryGetStringField(TEXT("Kind"), KindText);
			if (!KindText.IsEmpty() && !XWExploration::FindLeafKind(FName(*KindText))) { Run.Fail(Index, TEXT("unknown fallen leaf kind: ") + KindText); return true; }
			double Difficulty = 0.0;
			S.TryGetNumberField(TEXT("Difficulty"), Difficulty);
			const FItemHandle Map = City ? XWExploration::CreateMapAt(Run.World, *City, TileAt(Run, S, TEXT("Tile")), KindText.IsEmpty() ? FName() : FName(*KindText), (int32)Difficulty) : FItemHandle();
			if (!Map.IsSet()) { Run.Fail(Index, TEXT("fallen leaf place cannot be placed")); return true; }
			Run.Maps.Add(S.GetStringField(TEXT("Map")), Map);
			return true;
		}
		if (Do == TEXT("Explore"))
		{
			// 开始探查落叶之地：{"Do":"Explore","Who":"甲","Map":"图1"}；可写 "Expect"：Ok / NoPerson / NotAMap / NotYourMap / NotOnSite / AlreadyExploring
			const FItemHandle* Map = Run.Maps.Find(S.GetStringField(TEXT("Map")));
			const EExploreResult Got = Map ? XWExploration::StartLeaf(Run.World, Run.Get(Who), *Map) : EExploreResult::Num;
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString GotId = Got == EExploreResult::Num ? FString(TEXT("no such map")) : FString(GetExploreResultId(Got));
			if (GotId != Want) { Run.Fail(Index, FString::Printf(TEXT("%s explore expected %s, got %s"), *Who, *Want, *GotId)); }
			return true;
		}
		if (Do == TEXT("ExploreSite"))
		{
			// 放一处探索点（L5d）：{"Do":"ExploreSite","Id":"点1","Kind":"Wonder","Tile":[列,行],"Template":"Wonder.Fallen","Difficulty":1,"Landmark":"NW.StillSea","Reveal":0}
			EExploreSiteKind Kind = EExploreSiteKind::Wonder;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetExploreSiteKindId, Kind)) { Run.Fail(Index, TEXT("unknown exploration site kind")); return true; }
			FString Template, Landmark;
			S.TryGetStringField(TEXT("Template"), Template);
			S.TryGetStringField(TEXT("Landmark"), Landmark);
			double Difficulty = 0.0, Reveal = -1.0;
			S.TryGetNumberField(TEXT("Difficulty"), Difficulty);
			S.TryGetNumberField(TEXT("Reveal"), Reveal);
			const int32 Id = XWExploration::AddSite(Run.World, Kind, TileAt(Run, S, TEXT("Tile")), Template.IsEmpty() ? FName() : FName(*Template), (int32)Difficulty,
				Run.CivList.IsValidIndex((int32)Reveal) ? Run.CivList[(int32)Reveal] : FCivilizationHandle());
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("exploration site cannot be placed")); return true; }
			if (!Landmark.IsEmpty()) { Run.World.Exploration.Sites.Last().Landmark = FName(*Landmark); }
			Run.Sites.Add(S.GetStringField(TEXT("Id")), Id);
			return true;
		}
		if (Do == TEXT("ExploreStart"))
		{
			// 派一队去探（走个人指令「探索」，听令照常）：{"Do":"ExploreStart","Site":"点1","Who":"甲","Members":["乙"],"Expect":"Ok"}；Edict: true = 走敕令「差遣·探索」（王下）
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			FXWCommand C;
			bool bEdict = false;
			S.TryGetBoolField(TEXT("Edict"), bEdict);
			C.Source = ECommandSource::Scenario;
			if (bEdict) { C.Verb = ECommandVerb::IssueEdict; C.Id = TEXT("Explore"); C.Issuer = Run.World.GetRulerOf(Run.World.GetEntities().FindPerson(Run.Get(Who))->Civilization); C.Actor = Run.Get(Who); }
			else { C.Verb = ECommandVerb::ExploreSite; C.Issuer = Run.Get(Who); }
			C.Tile = Def ? Def->Tile : INDEX_NONE;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Names)) { for (const TSharedPtr<FJsonValue>& V : *Names) { C.People.Add(Run.Get(V->AsString())); } }
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("explore start expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		if (Do == TEXT("ExploreChoose"))
		{
			// 撤回（玩家的指令；2.0 落地 B2-6 起不分章，只剩 Withdraw）：{"Do":"ExploreChoose","Site":"点1","Choice":"Withdraw","Expect":"Ok"}
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			const FErrand* E = Def ? XWErrands::Find(Run.World, Def->Errand) : nullptr;
			const FPerson* L = E ? Run.World.GetEntities().FindPerson(E->Leader) : nullptr;
			FXWCommand C;
			C.Verb = ECommandVerb::ExploreChoose;
			C.Source = ECommandSource::Scenario;
			C.Issuer = L ? Run.World.GetRulerOf(L->Civilization) : FPersonHandle();
			C.Amount = Site ? (float)*Site : -1.0f;
			C.Id = FName(*S.GetStringField(TEXT("Choice")));
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("explore choose expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		if (Do == TEXT("ExploreGuardian"))
		{
			// 给探索点的守卫起个场景里的名字：{"Do":"ExploreGuardian","Site":"点1","Index":0,"Id":"守"}
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			double I = 0.0;
			S.TryGetNumberField(TEXT("Index"), I);
			if (!Def || !Def->Guardians.IsValidIndex((int32)I)) { Run.Fail(Index, TEXT("this exploration site has no such guardian")); return true; }
			Run.People.Add(S.GetStringField(TEXT("Id")), Def->Guardians[(int32)I]);
			return true;
		}
		if (Do == TEXT("ExploreRoll"))
		{
			Run.World.DebugExploreRoll = (float)S.GetNumberField(TEXT("Value"));   // 探索的骰子（骰面 = 1 + ⌊值 × 面数⌋）、落叶之地的判定与品级（L5d）
			return true;
		}
		if (Check == TEXT("LeafCandidate"))
		{
			// 这一格能不能落叶之地（L5d，原藏宝点）：City、Tile、Is
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			TArray<int32> Tiles;
			if (City) { XWExploration::GetCandidateTiles(Run.World, *City, Tiles); }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Tiles.Contains(TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile expected %s a fallen leaf candidate"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			return true;
		}
		if (Check == TEXT("LeafKind"))
		{
			// 落叶之地的类型：Map 或 Tile、Is（FallenLeafKinds.csv 的 Id；"" = 这一格落不了）
			const FItemHandle* Map = S.HasField(TEXT("Map")) ? Run.Maps.Find(S.GetStringField(TEXT("Map"))) : nullptr;
			const FLeafSite* Site = Map ? XWExploration::FindLeafOfMap(Run.World, *Map) : nullptr;
			const FName Got = Site ? Site->Kind : (S.HasField(TEXT("Tile")) ? XWExploration::GetLeafKindAt(Run.World, TileAt(Run, S, TEXT("Tile"))) : FName());
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Want != (Got.IsNone() ? FString() : Got.ToString())) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf kind expected '%s', got '%s'"), *Want, *Got.ToString())); }
			return true;
		}
		if (Check == TEXT("LeafPlaces"))
		{
			// 落叶之地：Count 地上几处；Rings: true = 每一处的难度都等于它离理性之树几格那一圈的难度（`LeafRings.csv`，2.0 落地 B2-5）
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Count"), V) && Run.World.Exploration.Leaves.Num() != (int32)V) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf places expected %d, got %d"), (int32)V, Run.World.Exploration.Leaves.Num())); }
			bool bRings = false;
			if (S.TryGetBoolField(TEXT("Rings"), bRings) && bRings)
			{
				for (const FLeafSite& L : Run.World.Exploration.Leaves)
				{
					const int32 Want = XWExploration::GetLeafDifficultyAt(Run.World, L.Tile);
					if (L.Difficulty != Want) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf place at tile %d has difficulty %d, its ring says %d"), L.Tile, L.Difficulty, Want)); }
				}
			}
			return true;
		}
		if (Check == TEXT("Explore"))
		{
			// 一处探索点（L5d；2.0 落地 B2-6 起不分章）：Site；可写 Civ + Known，Done（打赢了没）、Running（有队在打）、Fighting（守卫现身、开打了）、Guardians（活着的守卫数）
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("no such exploration site")); return true; }
			double C = -1.0, V = 0.0;
			S.TryGetNumberField(TEXT("Civ"), C);
			const FCivilizationHandle CivH = Run.CivList.IsValidIndex((int32)C) ? Run.CivList[(int32)C] : FCivilizationHandle();
			bool B = false;
			if (S.TryGetBoolField(TEXT("Known"), B) && XWExploration::IsKnownBy(*Def, CivH) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("known") : TEXT("unknown"))); }
			if (S.TryGetBoolField(TEXT("Done"), B) && Def->bDone != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("done") : TEXT("not done"))); }
			if (S.TryGetBoolField(TEXT("Running"), B) && (Def->Errand != INDEX_NONE) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("a team on it") : TEXT("no team"))); }
			if (S.TryGetBoolField(TEXT("Fighting"), B) && (Def->FightSince != INDEX_NONE) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("fighting the guardian") : TEXT("no fight"))); }
			if (S.TryGetNumberField(TEXT("Guardians"), V))
			{
				int32 Alive = 0;
				for (FPersonHandle H : Def->Guardians) { if (const FPerson* G = Run.World.GetEntities().FindPerson(H); G && G->IsStanding()) { ++Alive; } }
				if (Alive != (int32)V) { Run.Fail(Index, FString::Printf(TEXT("explore guardians expected %d, got %d"), (int32)V, Alive)); }
			}
			return true;
		}
		if (Check == TEXT("SkillKnown"))
		{
			// 本文明解开了这条术式没有（探完神迹给的 A 级构筑术式只给图纸、要研究，用户 2026-10-26 定）：Civ、Skill、Is
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!Civ || XWSkillResearch::Knows(*Civ, FName(*S.GetStringField(TEXT("Skill")))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("skill %s expected %s"), *S.GetStringField(TEXT("Skill")), bWant ? TEXT("known") : TEXT("unknown"))); }
			return true;
		}
		return false;
	}

	bool RunDivinityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto GodHandleOf = [&Run, &S]() -> FGodHandle
		{
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			return FC ? FC->PrimaryGod : FGodHandle();
		};
		auto GodOf = [&Run, &GodHandleOf]() -> FGod* { return Run.World.GetGods().Find(GodHandleOf()); };
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - (float)V) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < (float)V - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtMost"), V) && Got > (float)V + 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f above %.3f"), Name, Got, V)); }
		};
		if (Do == TEXT("Condense")) { XWSequence::TickCondense(Run.World); return true; }   // 凝聚一回合
		if (Do == TEXT("GodTick")) { XWDivinityFlow::TickGods(Run.World); return true; }   // 神恢复一回合（神性 0 的标陨落）
		if (Do == TEXT("Gifts")) { XWGaze::TickGifts(Run.World); return true; }            // 神的恩赐（每年那一次）
		if (Do == TEXT("Recover")) { XWCombat::TickRecovery(Run.World); return true; }     // 征兵一回合（城里按比例、野外）
		if (Do == TEXT("ReleaseFall")) { XWDivinityFlow::ReleaseOnFall(GodHandleOf(), Run.World); return true; }   // 神陨落收尾：理性回树、神性消散
		if (Do == TEXT("SetGod"))
		{
			// {"Do":"SetGod","Civ":1,"Divinity":1000}
			FGod* G = GodOf();
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Divinity"), V)) { G->Divinity = (float)V; }
			return true;
		}
		if (Do == TEXT("SetCap") || Do == TEXT("SetDivinity"))
		{
			// {"Do":"SetCap","Who":"甲","Value":119.9}；{"Do":"SetDivinity","Who":"甲","Value":60}（当前神性，伤兵池清空）
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			const float V = (float)S.GetNumberField(TEXT("Value"));
			if (Do == TEXT("SetCap")) { P->DivinityCap = V; } else { P->BoundReason = V; P->WoundedTroops = 0.0f; }
			return true;
		}
		if (Check == TEXT("Cap"))
		{
			// {"Check":"Cap","Who":"甲","Is":52.5}（神性上限）
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			Compare(TEXT("Is"), P->DivinityCap);
			return true;
		}
		if (Check == TEXT("God"))
		{
			// {"Check":"God","Civ":1,"DivinityAtLeast":1000,"Reason":0,"ReasonAtLeast":300,"Fallen":true}
			const FGod* G = GodOf();
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			Compare(TEXT("Divinity"), G->Divinity);
			Compare(TEXT("Reason"), G->Reason);
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Fallen"), bWant) && (G->State == EGodState::Fallen) != bWant) { Run.Fail(Index, FString::Printf(TEXT("fallen expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		auto OuterHandle = [&Run, &S]() -> FGodHandle   // 外层外的外神按表里的 Id 找（第一位，B9）
		{
			FString OuterText;
			S.TryGetStringField(TEXT("Outer"), OuterText);
			const FName Id(*OuterText);
			FGodHandle Found;
			Run.World.GetGods().ForEachGod([&Found, Id](FGodHandle H, const FGod& G) { if (!Found.IsSet() && G.OuterId == Id) { Found = H; } });
			return Found;
		};
		if (Do == TEXT("OuterLand"))   // {"Do":"OuterLand","Outer":"Outer.Ghroth"}：外层外的这位外神现在就落地（2.0 落地 B9-4）
		{
			if (XWOuterGods::Land(Run.World, OuterHandle()) == INDEX_NONE) { Run.Fail(Index, TEXT("outer god did not land")); }
			return true;
		}
		if (Check == TEXT("Outer"))   // {"Check":"Outer","Outer":"Outer.Ghroth","Earth":true,"Fallen":false}
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			if (!G) { Run.Fail(Index, TEXT("no such outer god")); return true; }
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Earth"), bWant) && (G->Presence == EGodPresence::Earth) != bWant) { Run.Fail(Index, FString::Printf(TEXT("on earth expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("Fallen"), bWant) && (G->State == EGodState::Fallen) != bWant) { Run.Fail(Index, FString::Printf(TEXT("fallen expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("OldOnes"))   // {"Check":"OldOnes","Bound":2,"Descended":2}：几位古神缠住了旧日、几位旧日降临在地上（2.0 落地 B9-2）
		{
			int32 Bound = 0, Down = 0;
			Run.World.GetGods().ForEachGod([&](FGodHandle, const FGod& G)
			{
				if (G.Binding.IsSet()) { ++Bound; }
				if (G.IsAlive() && !G.bIsPlayerGod && !G.IsBeyondOuter() && G.Presence == EGodPresence::Earth) { ++Down; }
			});
			int32 N = 0;
			if (S.TryGetNumberField(TEXT("Bound"), N) && Bound != N) { Run.Fail(Index, FString::Printf(TEXT("bound expected %d, got %d"), N, Bound)); }
			if (S.TryGetNumberField(TEXT("Descended"), N) && Down != N) { Run.Fail(Index, FString::Printf(TEXT("descended expected %d, got %d"), N, Down)); }
			return true;
		}
		if (Check == TEXT("WonderAtGod"))   // {"Check":"WonderAtGod","Outer":"Outer.Ghroth","Is":"NW.Remains.Ghroth"}：神落的那一格上现在的天然神迹（B9-5b）
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			const FLandmarkDef* L = G && G->EarthTile != INDEX_NONE ? XWLandmarks::FindAt(Run.World.GetMap(), G->EarthTile) : nullptr;
			const FString Want = S.GetStringField(TEXT("Is"));
			if (!L || L->Id.ToString() != Want) { Run.Fail(Index, FString::Printf(TEXT("wonder at god tile expected %s, got %s"), *Want, L ? *L->Id.ToString() : TEXT("none"))); }
			return true;
		}
		if (Do == TEXT("GodWarUnit"))   // {"Do":"GodWarUnit","Outer":"Outer.Ghroth","Blood":1000}：把正在打的那位神的星空单位的血改掉（测结算用，B9-5）
		{
			const FGodHandle G = OuterHandle();
			bool bShub = false;
			S.TryGetBoolField(TEXT("Shub"), bShub);   // {"Do":"GodWarUnit","Shub":true,"Blood":1000}：远征莎布那一场（B9-9）
			const FGodWar* W = Run.World.GodWars.Active.FindByPredicate([G, bShub](const FGodWar& X) { return bShub ? X.bShub : X.God == G; });
			FPerson* U = W ? Run.World.GetEntities().FindPerson(W->Unit) : nullptr;
			if (!U) { Run.Fail(Index, TEXT("no god war unit")); return true; }
			U->DivinityCap = U->BoundReason = (float)S.GetNumberField(TEXT("Blood"));
			return true;
		}
		if (Do == TEXT("GodWar"))   // {"Do":"GodWar","Who":"甲王","Outer":"Outer.Ghroth","People":["甲天使"],"Expect":"Ok"}：下神战指令，Tile 指向那位神落的格（2.0 落地 B9-5）
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			FXWCommand C;
			C.Verb = ECommandVerb::GodWar;
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			C.Tile = G ? G->EarthTile : INDEX_NONE;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("People"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.People.Add(Run.Get(V->AsString())); } }
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult Got = XWCommand::Issue(Run.World, C);
			if (Got.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("god war: expected %s, got %s"), *Want, *Got.Code)); }
			return true;
		}
		if (Do == TEXT("Endings")) { XWOuterGods::TickEndings(Run.World); return true; }   // 世界尽头判一次（2.0 落地 B0-5、B0-7）
		if (Do == TEXT("LiftBarrierByTime")) { XWOuterGods::LiftBarriers(Run.World, EBarrierLiftReason::Time, false); return true; }   // 不等到第 1000 年，直接按「到时间」撤内层
		if (Do == TEXT("GodsOnEarth"))   // 前 Count 位（注册表序）活着、不是犹格、不是古神的外神落到地上：{"Do":"GodsOnEarth","Count":4}
		{
			int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			TArray<FGodHandle> All;
			Run.World.GetGods().GetAllGods(All);
			for (FGodHandle H : All)
			{
				FGod* G = Run.World.GetGods().Find(H);
				if (Want <= 0 || !G || G->bIsPlayerGod || G->State != EGodState::Outer || G->Presence == EGodPresence::Earth) { continue; }
				G->Presence = EGodPresence::Earth;
				--Want;
			}
			if (Want > 0) { Run.Fail(Index, TEXT("not enough outer gods to put on earth")); }
			return true;
		}
		if (Check == TEXT("Barrier"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Up"), bWant);
			if (XWOuterGods::IsBarrierUp(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("barrier up expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("OuterOpen"), bWant) && Run.World.YogBarrier.bOuterOpen != bWant) { Run.Fail(Index, FString::Printf(TEXT("outer barrier open expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("OuterLifted"), bWant) && Run.World.YogBarrier.bOuterLifted != bWant) { Run.Fail(Index, FString::Printf(TEXT("outer barrier lifted expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 三级持有（第一版落地 L4：城库、上交、俸禄、截留与贪、建城规划）的几步 */
	bool RunRevenueStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		// 持有者："City:城名"、"Civ:0"（国库）、"Account:人"（个人账）、人 Id
		auto HolderOf = [&Run](const FString& Text)
		{
			if (Text.StartsWith(TEXT("City:"))) { const FCityHandle* H = Run.Cities.Find(Text.RightChop(5)); return H ? FHolder::OfCity(*H) : FHolder(); }
			if (Text.StartsWith(TEXT("Civ:"))) { const int32 C = FCString::Atoi(*Text.RightChop(4)); return Run.CivList.IsValidIndex(C) ? FHolder::Treasury(Run.CivList[C]) : FHolder(); }
			if (Text.StartsWith(TEXT("Account:"))) { return FHolder::AccountOf(Run.Get(Text.RightChop(8))); }   // 人的个人账（B0-8）
			return FHolder::OfPerson(Run.Get(Text));
		};
		auto YieldOf = [&S]()
		{
			EYieldType Y = EYieldType::Gold;
			FString Name;
			if (S.TryGetStringField(TEXT("Yield"), Name)) { XWData::FindEnumByName(Name, &GetYieldId, Y); }
			return Y;
		};
		// 数的比较：{"Name": x}（差 0.01 以内）、{"NameAtLeast": x}、{"NameAtMost": x}
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - (float)V) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < (float)V - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtMost"), V) && Got > (float)V + 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f above %.3f"), Name, Got, V)); }
		};
		auto CityAt = [&Run, &S]() { const FCityHandle* H = Run.Cities.Find(S.GetStringField(TEXT("City"))); return H ? *H : FCityHandle(); };
		if (Do == TEXT("Hold") || Check == TEXT("Hold"))
		{
			// {"Do":"Hold","Holder":"City:甲二城","Yield":"Gold","Value":40}；{"Check":"Hold","Holder":"Civ:2","Is":140}
			const FHolder H = HolderOf(S.GetStringField(TEXT("Holder")));
			if (!H.IsSet()) { Run.Fail(Index, TEXT("bad Holder")); return true; }
			if (!Do.IsEmpty()) { XWHoldings::Set(Run.World, H, YieldOf(), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario")); return true; }
			Compare(TEXT("Is"), XWHoldings::Get(Run.World, H, YieldOf()));
			return true;
		}
		if (Do == TEXT("Settle"))
		{
			// 这座城结一次账（发俸、上交、截留、贪），Gold / Divinity = 这回合的产出：{"Do":"Settle","City":"甲二城","Gold":10}
			FYields Earned;
			for (EYieldType Y : { EYieldType::Gold, EYieldType::Divinity }) { double V = 0.0; if (S.TryGetNumberField(GetYieldId(Y), V)) { Earned.Set(Y, (float)V); } }
			XWRevenue::SettleCity(Run.World, CityAt(), Earned);
			return true;
		}
		if (Do == TEXT("RevenueTurn")) { XWRevenue::TickTurn(Run.World); return true; }   // 减免倒数、规则兜底的王拨款
		if (Do == TEXT("RevenueYear")) { XWRevenue::TickYear(Run.World); return true; }   // 年账翻页、发「年账」
		if (Do == TEXT("PlanTick")) { XWCityPlans::TickTurn(Run.World); return true; }   // 规划：拿掉建好的、排空发事件
		if (Check == TEXT("Revenue"))
		{
			// 这座城今年的账与比例：{"Check":"Revenue","City":"甲二城","Rate":0.2,"CutOff":false,"Due":2,"PaidAtMost":1.9,"GraftAtLeast":0.01}
			const FCityHandle City = CityAt();
			Compare(TEXT("Rate"), XWRevenue::GetTaxRate(Run.World, City));
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("CutOff"), bWant) && XWRevenue::IsCutOff(Run.World, City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("cut off expected %d"), bWant ? 1 : 0)); }
			const FCityRevenue* R = XWRevenue::Find(Run.World, City);
			const FCityRevenue Empty;
			const FCityRevenue& X = R ? *R : Empty;
			Compare(TEXT("Due"), X.Due.Get(EYieldType::Gold));
			Compare(TEXT("Paid"), X.Paid.Get(EYieldType::Gold));
			Compare(TEXT("Withheld"), X.Withheld.Get(EYieldType::Gold));
			Compare(TEXT("Graft"), X.Graft.Get(EYieldType::Gold));
			Compare(TEXT("NegativeTurns"), (float)X.NegativeTurns);
			return true;
		}
		if (Check == TEXT("Rates"))
		{
			// 他的截留率、贪率、俸禄：{"Check":"Rates","Who":"乙臣","WithholdAtLeast":0.01,"Graft":0,"Salary":0.25}
			const FPersonHandle H = Run.Get(Who);
			Compare(TEXT("Withhold"), XWRevenue::GetWithholdRate(Run.World, H));
			Compare(TEXT("Graft"), XWRevenue::GetGraftRate(Run.World, H));
			Compare(TEXT("Salary"), XWRevenue::GetSalary(Run.World, H));
			Compare(TEXT("Exposed"), XWRevenue::GetExposed(Run.World, H));
			return true;
		}
		if (Check == TEXT("Plan"))
		{
			// 建城规划：{"Check":"Plan","City":"乙二城","CountAtLeast":1,"First":"Monument","Proposed":true}
			const FCityHandle City = CityAt();
			const FCityPlan* P = XWCityPlans::Find(Run.World, City);
			Compare(TEXT("Count"), P ? (float)P->Items.Num() : 0.0f);
			FString First;
			if (S.TryGetStringField(TEXT("First"), First) && (!P || P->Items.Num() == 0 || P->Items[0].Id != FName(*First))) { Run.Fail(Index, TEXT("plan's first item expected ") + First); }
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Proposed"), bWant) && (XWCityPlans::FindProposed(Run.World, City) != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("proposed plan expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 灾害（第一版落地 L7c：洪水、旱灾、瘟疫、闭城）的几步 */
	bool RunDisasterStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto CityAt = [&Run, &S]() { FString Name; S.TryGetStringField(TEXT("City"), Name); const FCityHandle* H = Run.Cities.Find(Name); return H ? *H : FCityHandle(); };
		auto KindAt = [&S](EDisasterKind& Out) { return XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetDisasterKindId, Out); };
		if (Do == TEXT("Disaster"))
		{
			// 这座城遭一次：{"Do":"Disaster","City":"甲城","Kind":"Flood","Expect":true,"Major":false}（Expect = 成不成，默认成；Major = 固定了掷值时是不是大的，默认小，2.0 落地 B8b）
			EDisasterKind Kind = EDisasterKind::Num;
			if (!KindAt(Kind)) { Run.Fail(Index, TEXT("unknown disaster kind")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			bool bMajor = false;
			S.TryGetBoolField(TEXT("Major"), bMajor);
			Run.World.DebugDisasterMajor = bMajor ? 1 : 0;
			if (XWDisasters::Strike(Run.World, CityAt(), Kind) != bWant) { Run.Fail(Index, FString::Printf(TEXT("disaster %s expected %s"), GetDisasterKindId(Kind), bWant ? TEXT("to strike") : TEXT("not to strike"))); }
			return true;
		}
		if (Do == TEXT("DisasterRoll"))
		{
			// 灾害的每一掷固定成这个值（< 0 恢复随机）：{"Do":"DisasterRoll","Value":0}
			Run.World.DebugDisasterRoll = (float)S.GetNumberField(TEXT("Value"));
			return true;
		}
		if (Do == TEXT("River"))
		{
			// 一格六条边的河全设上 / 全拿掉（场景的地图是生成的，铺平时河还在）：{"Do":"River","Tile":[列,行],"Has":false}
			bool bHas = false;
			S.TryGetBoolField(TEXT("Has"), bHas);
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			for (int32 D = 0; D < (int32)EHexDirection::Num; ++D) { Run.World.GetMapMutable().SetRiverOnEdge(T, (EHexDirection)D, bHas); }
			return true;
		}
		if (Do == TEXT("Road"))
		{
			// 一格铺上 / 拿掉路（内容审核第 9 批）：{"Do":"Road","Tile":[列,行],"Has":true}
			bool bHas = true;
			S.TryGetBoolField(TEXT("Has"), bHas);
			Run.World.GetMapMutable().SetRoad(TileAt(Run, S, TEXT("Tile")), bHas);
			return true;
		}
		if (Check == TEXT("StepCost"))
		{
			// 这个人从一格走到相邻一格的消耗（路随时代升级、桥，内容审核第 9 批）：{"Check":"StepCost","Who":"甲兵","From":[列,行],"To":[列,行],"Is":3}
			const FString Who = S.GetStringField(TEXT("Who"));
			const int32 From = TileAt(Run, S, TEXT("From")), To = TileAt(Run, S, TEXT("To"));
			int32 Dir = INDEX_NONE;
			for (int32 D = 0; D < (int32)EHexDirection::Num; ++D) { if (Run.World.GetGrid().GetNeighbor(From, (EHexDirection)D) == To) { Dir = D; break; } }
			if (Dir == INDEX_NONE || !Run.Person(Who)) { Run.Fail(Index, TEXT("StepCost: tiles not adjacent or unknown person")); return true; }
			const float Got = XWMovement::GetMapStepCost(Run.World.GetMap(), From, To, (EHexDirection)Dir, XWMovement::GetMovementParamsFor(Run.World, Run.Get(Who)));
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("step cost expected %.2f, got %.2f"), Want, Got)); }
			return true;
		}
		if (Do == TEXT("DisasterTurn")) { XWDisasters::TickTurn(Run.World); return true; }   // 只跑灾害这一步（到期、判新的）
		if (Check == TEXT("Disaster"))
		{
			// {"Check":"Disaster","City":"甲城","Drought":true,"Fertile":3,"Food":10,"Eligible":["Flood"],"NotEligible":["Drought"]}
			const FCityHandle City = CityAt();
			int32 Want = 0;
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Drought"), bWant) && XWDisasters::IsDrought(Run.World, City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("drought expected %d"), bWant ? 1 : 0)); }
			const FCityDisaster* D = XWDisasters::Find(Run.World, City);
			const int32 Fertile = D && D->FertileUntil > Run.World.GetCurrentTurn() ? D->FertileTiles.Num() : 0;
			if (S.TryGetNumberField(TEXT("Fertile"), Want) && Fertile != Want) { Run.Fail(Index, FString::Printf(TEXT("fertile tiles expected %d, got %d"), Want, Fertile)); }
			double Food = 0.0;
			const FCity* C = Run.World.GetCities().Find(City);
			if (S.TryGetNumberField(TEXT("Food"), Food) && (!C || FMath::Abs(C->FoodStockpile - (float)Food) > 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("food stockpile expected %.2f, got %.2f"), Food, C ? C->FoodStockpile : -1.0f)); }
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (!S.TryGetArrayField(Side == 0 ? TEXT("Eligible") : TEXT("NotEligible"), List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					EDisasterKind Kind = EDisasterKind::Num;
					if (!XWData::FindEnumByName(V->AsString(), &GetDisasterKindId, Kind)) { Run.Fail(Index, TEXT("unknown disaster kind")); continue; }
					if (XWDisasters::IsEligible(Run.World, City, Kind) != (Side == 0)) { Run.Fail(Index, FString::Printf(TEXT("%s eligible expected %d"), GetDisasterKindId(Kind), Side == 0 ? 1 : 0)); }
				}
			}
			return true;
		}
		return false;
	}

	/** 朝堂（第一版落地 L3：王的精力、敕令、奏章、国策、听令、派系、职位）的几步 */
	/** 情爱与羁绊（第一版落地 L6）的几步 */
	bool RunRomanceStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Other = [&Run, &S]() { FString T; S.TryGetStringField(TEXT("Target"), T); return Run.Get(T); };
		if (Do == TEXT("Gender"))   // {"Do":"Gender","Who":"甲","Gender":"Female"}
		{
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			if (P) { P->Gender = S.GetStringField(TEXT("Gender")) == TEXT("Female") ? EGender::Female : EGender::Male; }
			return true;
		}
		if (Do == TEXT("Orientation") || Check == TEXT("Orientation"))   // {"Do":"Orientation","Who":"甲","Is":"Homo"}；Check 比现在的（Undecided 的现算）
		{
			ESexualOrientation O = ESexualOrientation::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Is")), &GetOrientationId, O)) { Run.Fail(Index, TEXT("bad orientation")); return true; }
			if (Do == TEXT("Orientation")) { XWBonds::SetOrientation(Run.World, Run.Get(Who), O, TEXT("Scenario")); }
			else if (XWBonds::GetOrientation(Run.World, Run.Get(Who)) != O) { Run.Fail(Index, FString::Printf(TEXT("%s orientation expected %s, got %s"), *Who, *S.GetStringField(TEXT("Is")), GetOrientationId(XWBonds::GetOrientation(Run.World, Run.Get(Who))))); }
			return true;
		}
		if (Do == TEXT("BondsYear"))   // 年头的人际与情爱（不走淡忘、立场）：相处、爱慕 → 情爱 → 身份线
		{
			XWBonds::TickYearTogether(Run.World);
			XWRomance::TickYear(Run.World);
			XWBonds::TickYearBonds(Run.World);
			return true;
		}
		if (Do == TEXT("FamilyYear")) { XWFamily::TickYear(Run.World); return true; }   // 配对、婚外情、离婚
		if (Do == TEXT("TrimAcquaintances")) { XWNetwork::TrimAcquaintances(Run.World); return true; }   // 熟人圈清多出来的（2.0 落地 B4-1；B6 加的场景）
		if (Do == TEXT("RomanceTurn")) { XWRomance::TickTurn(Run.World); return true; }   // 美人计弄假成真
		if (Do == TEXT("KillBy"))   // {"Do":"KillBy","Who":"死者","Target":"凶手","Cause":"..."}
		{
			FString Cause;
			S.TryGetStringField(TEXT("Cause"), Cause);
			if (!Run.World.KillPerson(Run.Get(Who), Other(), Cause.IsEmpty() ? FName() : FName(*Cause))) { Run.Fail(Index, Who + TEXT(" cannot be killed")); }
			return true;
		}
		if (Do == TEXT("Wed"))   // {"Do":"Wed","Who":"甲","Target":"乙","Arranged":true,"Expect":true}
		{
			bool bArranged = false, bExpect = true;
			S.TryGetBoolField(TEXT("Arranged"), bArranged);
			S.TryGetBoolField(TEXT("Expect"), bExpect);
			if (XWFamily::Wed(Run.World, Run.Get(Who), Other(), bArranged, TEXT("Scenario")) != bExpect) { Run.Fail(Index, TEXT("Wed result unexpected")); }
			return true;
		}
		if (Check == TEXT("CanMarry"))   // {"Check":"CanMarry","Who":"甲","Target":"乙","Is":false,"Why":"Forbidden"}
		{
			FName Why;
			const bool bGot = XWFamily::CanMarry(Run.World, Run.Get(Who), Other(), &Why);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			FString WantWhy;
			if (bGot != bWant || (S.TryGetStringField(TEXT("Why"), WantWhy) && FName(*WantWhy) != Why)) { Run.Fail(Index, FString::Printf(TEXT("can marry expected %d (%s), got %d (%s)"), bWant ? 1 : 0, *WantWhy, bGot ? 1 : 0, *Why.ToString())); }
			return true;
		}
		if (Check == TEXT("Romance"))   // {"Check":"Romance","Who":"甲","Target":"乙","Attracted":true,"Crush":false,"Admirer":false,"Secret":false,"Jealous":false}
		{
			const FPersonHandle A = Run.Get(Who), B = Other();
			auto Flag = [&](const TCHAR* Name, bool bGot)
			{
				bool bWant = false;
				if (S.TryGetBoolField(Name, bWant) && bWant != bGot) { Run.Fail(Index, FString::Printf(TEXT("%s expected %d"), Name, bWant ? 1 : 0)); }
			};
			Flag(TEXT("Attracted"), XWBonds::IsAttracted(Run.World, A, B));
			Flag(TEXT("Crush"), XWRomance::HasCrush(Run.World, A, B));
			Flag(TEXT("Admirer"), XWRomance::IsAdmirer(Run.World, A, B));
			Flag(TEXT("Secret"), XWRomance::HasSecretRomance(Run.World, A));
			Flag(TEXT("Jealous"), B.IsSet() && XWRomance::IsJealousEnough(Run.World, A, B));
			Flag(TEXT("Royal"), XWRomance::IsRoyal(Run.World, A));
			FString Cherished;
			if (S.TryGetStringField(TEXT("Cherished"), Cherished) && XWRomance::GetMostCherished(Run.World, A) != Run.Get(Cherished)) { Run.Fail(Index, Who + TEXT(" most cherished is not ") + Cherished); }
			return true;
		}
		if (Check == TEXT("Adoptive"))   // {"Check":"Adoptive","Who":"孩子","Target":"养父母","Is":true}
		{
			TArray<FPersonHandle> Parents;
			XWKin::GetAdoptiveParents(Run.World, Run.Get(Who), Parents);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Parents.Contains(Other()) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s adoptive parent expected %d"), *Who, bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 战斗补充（第一版落地 L7b：心气、小队、谁指挥、俘获与囚、城破处置、刺杀）的几步 */
	bool RunWarfareStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Person = [&Run, &S](const TCHAR* Field) { FString Name; S.TryGetStringField(Field, Name); return Run.Get(Name); };
		auto WantBool = [&S](const TCHAR* Field) { bool b = true; S.TryGetBoolField(Field, b); return b; };
		if (Do == TEXT("Mood"))   // 心境直接写成这个数：{"Do":"Mood","Who":"甲","Kind":"Terror","Value":100}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), FName(*S.GetStringField(TEXT("Kind"))), FNetNode::MakeSelf(), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("Personality"))   // 定十六型：{"Do":"Personality","Who":"甲","Type":"ISTJ"}（崩溃挑哪种看劣势功能）
		{
			if (FPerson* P = Run.Person(Who)) { P->Personality.Type = FName(*S.GetStringField(TEXT("Type"))); }
			return true;
		}
		if (Do == TEXT("MoraleCheck"))   // 心气到底判一次：{"Do":"MoraleCheck","Who":"甲","Battle":true,"Expect":"Flee | Berserk | Freeze | Surrender | Inspired | None"}
		{
			bool bInspired = false;
			const EMoraleBreak Got = XWMorale::CheckBottom(Run.World, Run.Get(Who), WantBool(TEXT("Battle")), &bInspired);
			const FString GotText = bInspired ? FString(TEXT("Inspired")) : FString(GetMoraleBreakId(Got));
			FString Want = TEXT("None");
			S.TryGetStringField(TEXT("Expect"), Want);
			if (GotText != Want) { Run.Fail(Index, FString::Printf(TEXT("%s morale check expected %s, got %s (morale %.1f)"), *Who, *Want, *GotText, XWSerenity::GetPersonMorale(Run.World, Run.Get(Who)))); }
			return true;
		}
		if (Do == TEXT("Down"))   // 打倒（照战斗发「倒下」）：{"Do":"Down","Who":"甲","By":"乙"}
		{
			FPerson* P = Run.Person(Who);
			if (!P) { return true; }
			XWCombat::ApplyDamage(*P, 1.0e6f, Run.World.CombatParams);
			P->DownedTurn = Run.World.GetCurrentTurn();
			FWorldEvent E;
			E.Kind = EWorldEventKind::Downed;
			E.Person = Run.Get(Who);
			E.Other = Person(TEXT("By"));
			XWEvents::Note(Run.World, MoveTemp(E));
			return true;
		}
		if (Do == TEXT("Squad"))   // 开一桩差事当小队：{"Do":"Squad","Leader":"甲","Members":["乙"],"Kind":"Training"}
		{
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Person(TEXT("Leader"));
			const FPerson* L = Run.World.GetEntities().FindPerson(O.Leader);
			O.Issuer = FNetNode::Of(L ? Run.World.GetRulerOf(L->Civilization) : FPersonHandle());
			O.Beneficiary = FHolder::Treasury(L ? L->Civilization : FCivilizationHandle());
			const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Members)) { for (const TSharedPtr<FJsonValue>& V : *Members) { O.Members.Add(Run.Get(V->AsString())); } }
			FString Why;
			if (XWErrands::Start(Run.World, O, &Why) == INDEX_NONE) { Run.Fail(Index, TEXT("Squad failed: ") + Why); }
			return true;
		}
		if (Do == TEXT("MoraleTurn")) { XWMorale::TickTurn(Run.World); return true; }
		if (Do == TEXT("FollowLeaders")) { XWMorale::FollowLeaders(Run.World); return true; }
		if (Do == TEXT("CaptivesTurn")) { XWCaptives::TickTurn(Run.World); return true; }
		if (Do == TEXT("CaptivesYear")) { XWCaptives::TickYear(Run.World); return true; }
		if (Do == TEXT("AssassinTurn")) { XWAssassins::TickTurn(Run.World); return true; }
		if (Do == TEXT("Flee"))   // 被献的人逃：{"Do":"Flee","Who":"甲","Civ":2,"Expect":true}
		{
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const bool bGot = Run.CivList.IsValidIndex(C) && XWCaptives::TryFlee(Run.World, Run.Get(Who), Run.CivList[C]);
			if (bGot != WantBool(TEXT("Expect"))) { Run.Fail(Index, FString::Printf(TEXT("%s flee expected %s"), *Who, bGot ? TEXT("no") : TEXT("yes"))); }
			return true;
		}
		if (Do == TEXT("FactionPlot"))   // 拥立派系的头领去刺杀主角：{"Do":"FactionPlot","Who":"头领","Civ":2,"Strength":2,"Expect":true}
		{
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const bool bGot = Run.CivList.IsValidIndex(C) && XWAssassins::TryFactionPlot(Run.World, Run.Get(Who), Run.CivList[C], (float)S.GetNumberField(TEXT("Strength")));
			if (bGot != WantBool(TEXT("Expect"))) { Run.Fail(Index, FString::Printf(TEXT("faction plot expected %s"), bGot ? TEXT("no") : TEXT("yes"))); }
			return true;
		}
		if (Check == TEXT("Break"))   // {"Check":"Break","Who":"甲","Is":"Flee"}
		{
			FString Want = TEXT("None");
			S.TryGetStringField(TEXT("Is"), Want);
			const FString Got = GetMoraleBreakId(XWMorale::GetBreak(Run.World, Run.Get(Who)));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s break expected %s, got %s"), *Who, *Want, *Got)); }
			return true;
		}
		if (Check == TEXT("DamageFactor"))   // 振奋的伤害倍数：{"Check":"DamageFactor","Who":"甲","Value":1.1}
		{
			const float Got = XWMorale::GetDamageFactor(Run.World, Run.Get(Who));
			if (!FMath::IsNearlyEqual(Got, (float)S.GetNumberField(TEXT("Value")), 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s damage factor %.3f"), *Who, Got)); }
			return true;
		}
		if (Check == TEXT("Leader"))   // 他那桩差事的队长：{"Check":"Leader","Who":"队员","Is":"队长"}
		{
			const FErrand* E = XWErrands::FindActiveOf(Run.World, Run.Get(Who));
			if (!E || E->Leader != Person(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(": unexpected squad leader")); }
			return true;
		}
		if (Check == TEXT("SquadErrand"))   // 他在办的差事：{"Check":"SquadErrand","Who":"甲","Kind":"Assassinate","Target":"主角"}
		{
			const FErrand* E = XWErrands::FindActiveOf(Run.World, Run.Get(Who));
			FString Target;
			const bool bTarget = S.TryGetStringField(TEXT("Target"), Target);
			if (!E || E->Kind != FName(*S.GetStringField(TEXT("Kind"))) || (bTarget && E->Target != FNetNode::Of(Run.Get(Target)))) { Run.Fail(Index, Who + TEXT(": unexpected errand")); }
			return true;
		}
		if (Check == TEXT("Captive"))   // 囚：{"Check":"Captive","Who":"甲","In":"门扉"}；{"Check":"Captive","Who":"甲","Is":false}
		{
			FString In;
			const FCityHandle Got = XWCaptives::GetPrison(Run.World, Run.Get(Who));
			if (S.TryGetStringField(TEXT("In"), In)) { const FCityHandle* C = Run.Cities.Find(In); if (!C || Got != *C) { Run.Fail(Index, Who + TEXT(" not held in ") + In); } }
			else if (Got.IsSet() != WantBool(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(" captive: unexpected")); }
			return true;
		}
		if (Check == TEXT("Fugitive"))
		{
			if (XWCaptives::IsFugitive(Run.World, Run.Get(Who)) != WantBool(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(" fugitive: unexpected")); }
			return true;
		}
		if (Check == TEXT("SquadNear"))   // 两人相距不超过：{"Check":"SquadNear","Who":"甲","Of":"乙","Within":1}
		{
			const FPerson* A = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FPerson* B = Run.World.GetEntities().FindPerson(Person(TEXT("Of")));
			const int32 D = A && B && A->IsOnMap() && B->IsOnMap() ? Run.World.GetGrid().GetDistance(A->TileIndex, B->TileIndex) : MAX_int32;
			if (D > (int32)S.GetNumberField(TEXT("Within"))) { Run.Fail(Index, FString::Printf(TEXT("%s is %d tiles away"), *Who, D)); }
			return true;
		}
		return false;
	}

	/** 外交的盟约（第一版落地 L7a）的几步 */
	bool RunPactStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("PactTurn")) { XWPacts::TickTurn(Run.World); return true; }   // 施压三段、召集到期
		if (Do == TEXT("PactYear")) { XWPacts::TickYear(Run.World); return true; }   // 朝贡、独立、借贷还款、被威胁找盟友
		if (Check != TEXT("Pact")) { return false; }
		// {"Check":"Pact","From":4,"To":3,"Ally":true,"Vassal":true（From 是 To 的藩属）,"Embargo":true,"Market":true,"LoanOwed":140,"Calls":1（From 待答复的召集）,
		//  "WarGoal":"City"（From 对 To 宣的那一场的目标；"None" = 那一场没目标）,"WarScoreAtLeast":25,"WarScoreBelow":30（2.0 落地 B8-7、B8-8）}
		const int32 From = (int32)S.GetNumberField(TEXT("From"));
		int32 To = -1;
		S.TryGetNumberField(TEXT("To"), To);
		if (!Run.CivList.IsValidIndex(From) || (To >= 0 && !Run.CivList.IsValidIndex(To))) { Run.Fail(Index, TEXT("bad civ index in Pact")); return true; }
		const FCivilizationHandle A = Run.CivList[From];
		const FCivilizationHandle B = To >= 0 ? Run.CivList[To] : FCivilizationHandle();
		auto Flag = [&](const TCHAR* Name, bool bGot)
		{
			bool bWant = false;
			if (S.TryGetBoolField(Name, bWant) && bWant != bGot) { Run.Fail(Index, FString::Printf(TEXT("pact %s expected %d"), Name, bWant ? 1 : 0)); }
		};
		Flag(TEXT("Ally"), XWPacts::AreAllies(Run.World, A, B));
		Flag(TEXT("Vassal"), B.IsSet() && XWPacts::GetSuzerain(Run.World, A) == B);
		Flag(TEXT("Embargo"), XWNetwork::HasLabel(Run.World, FNetNode::Of(A), TEXT("Embargo"), FNetNode::Of(B)));
		Flag(TEXT("Market"), XWNetwork::GetCount(Run.World, FNetNode::Of(A), FNetNode::Of(B), TEXT("PactMarket")) > Run.World.GetCurrentTurn());
		int32 Want = 0;
		if (S.TryGetNumberField(TEXT("LoanOwed"), Want))
		{
			const int32 Got = XWNetwork::GetCount(Run.World, FNetNode::Of(A), FNetNode::Of(B), TEXT("LoanOwed"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("loan owed expected %d, got %d"), Want, Got)); }
		}
		if (S.TryGetNumberField(TEXT("Calls"), Want))
		{
			int32 Got = 0;
			for (const FAllyCall& C : Run.World.Pacts.Calls) { if (C.Called == A) { ++Got; } }
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("ally calls expected %d, got %d"), Want, Got)); }
		}
		FString Text;
		const FWarRecord* War = XWPacts::FindWar(Run.World, A, B);
		if (S.TryGetStringField(TEXT("WarGoal"), Text))
		{
			const FString Got = War ? GetWarGoalKindId((EWarGoalKind)War->Kind) : TEXT("NoWar");
			if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("war goal expected %s, got %s"), *Text, *Got)); }
		}
		double Score = 0.0;
		const float GotScore = XWPacts::GetWarScore(Run.World, A, B);
		if (S.TryGetNumberField(TEXT("WarScoreAtLeast"), Score) && GotScore < (float)Score - 0.01f) { Run.Fail(Index, FString::Printf(TEXT("war score %.2f below %.2f"), GotScore, Score)); }
		if (S.TryGetNumberField(TEXT("WarScoreBelow"), Score) && GotScore >= (float)Score) { Run.Fail(Index, FString::Printf(TEXT("war score %.2f not below %.2f"), GotScore, Score)); }
		return true;
	}

	bool RunCourtStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto CivAt = [&Run, &S]() { int32 C = 0; S.TryGetNumberField(TEXT("Civ"), C); return Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle(); };
		if (Do == TEXT("JoinCiv"))
		{
			// 把一个人挪进另一个文明的城（犹格文明开局后补人）：{"Do":"JoinCiv","Who":"甲臣","Civ":2,"City":"门扉"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City || !Run.World.GetEntities().ReassignPerson(Run.Get(Who), CivAt()) || !Run.World.GetCities().AddCitizen(*City, Run.Get(Who), Run.World.GetEntities())) { Run.Fail(Index, TEXT("JoinCiv failed for ") + Who); }
			return true;
		}
		if (Do == TEXT("Discontent"))
		{
			// 他所在派系的不满直接写成这个数：{"Do":"Discontent","Who":"头领","Value":99}
			const int32 Org = XWFactions::FindFactionOf(Run.World, Run.Get(Who));
			const FFactionState* St = XWFactions::Find(Run.World, Org);
			if (!St) { Run.Fail(Index, Who + TEXT(" is in no faction")); return true; }
			XWNetwork::SetValue(Run.World, FNetNode::OfOrganization(Org), TEXT("Discontent"), FNetNode::Of(St->Civ), (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("EnvoyChance"))
		{
			// 定开战时扣下、杀掉使节的几率（百分数，Params 的 Diplomacy.EnvoySeizeChance / EnvoyKillChance；2.0 落地 B8-5）：{"Do":"EnvoyChance","Seize":100,"Kill":0}
			Run.World.DiplomacyParams.EnvoySeizeChance = (float)S.GetNumberField(TEXT("Seize"));
			Run.World.DiplomacyParams.EnvoyKillChance = (float)S.GetNumberField(TEXT("Kill"));
			return true;
		}
		if (Do == TEXT("NyarYear"))
		{
			// 把奈亚下一次附身的年份拨到 Next（不给 = 不动），再跑一次奈亚的每年（2.0 落地 B8-12）：{"Do":"NyarYear","Next":0}
			int32 Next = INDEX_NONE;
			if (S.TryGetNumberField(TEXT("Next"), Next)) { Run.World.Nyarlathotep.NextYear = Next; }
			XWNyarlathotep::TickYear(Run.World);
			return true;
		}
		if (Do == TEXT("OfficialShare"))
		{
			// 改这一局的官位上限（本国成年人的几成，Params 的 Regime.OfficialShare）：{"Do":"OfficialShare","Value":0}（2.0 落地 B7；测别的系统时不让人被拉去当官）
			Run.World.RegimeParams.OfficialShare = (float)S.GetNumberField(TEXT("Value"));
			return true;
		}
		if (Do == TEXT("Court"))
		{
			// 不看日历开一次临世（敕令次数清零、呈册）：{"Do":"Court"}（2.0 落地 C1-6：犹格之国的敕令只在临世里下、一次三道）
			XWCourtDay::Open(Run.World);
			return true;
		}
		if (Do == TEXT("InstitutionTurn"))
		{
			// 只跑机构的每回合（星亮了立机构、新旧交替）与官职的每年（告老、补缺）：{"Do":"InstitutionTurn","Year":true}（2.0 落地 B7）
			XWInstitutions::TickTurn(Run.World);
			if (S.HasField(TEXT("Year")) && S.GetBoolField(TEXT("Year"))) { XWOffices::TickYear(Run.World); }
			XWOffices::TickTurn(Run.World);
			return true;
		}
		if (Do == TEXT("FactionYear"))
		{
			// 只跑派系的年头结算（谁入、头领、散）：{"Do":"FactionYear"}
			XWFactions::TickYear(Run.World);
			return true;
		}
		if (Do == TEXT("RescriptFirst"))
		{
			// 批这一国第一本待批的某种奏章：{"Do":"RescriptFirst","Civ":2,"Cause":"FactionPetition","Verdict":"Approve","Expect":"Ok"}
			const FCivilizationHandle Civ = CivAt();
			TArray<const FMemorial*> Pending;
			XWMemorials::GetPending(Run.World, Civ, Pending);
			const FName Cause(*S.GetStringField(TEXT("Cause")));
			const FMemorial* const* M = Pending.FindByPredicate([Cause](const FMemorial* X) { return X->Cause == Cause; });
			if (!M) { Run.Fail(Index, TEXT("no pending memorial of ") + Cause.ToString()); return true; }
			FXWCommand C;
			C.Verb = ECommandVerb::Rescript;
			C.Issuer = Run.World.GetRulerOf(Civ);
			C.Source = ECommandSource::Scenario;
			C.Slot = (*M)->Id;
			C.Id = FName(*S.GetStringField(TEXT("Verdict")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			if (R.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("rescript expected %s, got %s (%s)"), *Want, *R.Code, *R.Text)); }
			return true;
		}
		if (Check == TEXT("Policy"))
		{
			// 国策：{"Check":"Policy","Civ":0,"Id":"…","Enacted":true,"Slots":2,"Used":1,"Pushing":"…","Stage":1}
			const FCivilizationHandle Civ = CivAt();
			TArray<const FPolicyDef*> Enacted;
			XWPolicies::GetEnacted(Run.World, Civ, Enacted);
			FString Id;
			bool bWant = false;
			if (S.TryGetStringField(TEXT("Id"), Id) && S.TryGetBoolField(TEXT("Enacted"), bWant) && Enacted.ContainsByPredicate([&Id](const FPolicyDef* D) { return D->Id == FName(*Id); }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("policy %s enacted expected %d"), *Id, bWant ? 1 : 0)); }
			int32 N = 0;
			if (S.TryGetNumberField(TEXT("Slots"), N) && XWRegime::GetPolicySlots(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("policy slots expected %d, got %d"), N, XWRegime::GetPolicySlots(Run.World, Civ))); }
			if (S.TryGetNumberField(TEXT("Used"), N) && XWPolicies::CountUsed(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("policy slots used expected %d, got %d"), N, XWPolicies::CountUsed(Run.World, Civ))); }
			int32 Stage = 0, Blocked = 0;
			const FName Pushing = XWPolicies::GetPushing(Run.World, Civ, &Stage, &Blocked);
			FString WantPush;
			if (S.TryGetStringField(TEXT("Pushing"), WantPush) && Pushing != FName(*WantPush)) { Run.Fail(Index, FString::Printf(TEXT("pushing expected '%s', got '%s'"), *WantPush, *Pushing.ToString())); }
			if (S.TryGetNumberField(TEXT("Stage"), N) && Stage != N) { Run.Fail(Index, FString::Printf(TEXT("push stage expected %d, got %d"), N, Stage)); }
			if (S.TryGetNumberField(TEXT("Schemes"), N) && XWEdicts::GetSchemeLimit(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("scheme limit expected %d, got %d"), N, XWEdicts::GetSchemeLimit(Run.World, Civ))); }
			return true;
		}
		if (Check == TEXT("Obey"))
		{
			// 听令（只读）：{"Check":"Obey","Who":"甲臣","Verb":"IssueEdict","Id":"Watch","Target":"乙臣","Answer":"Delay","Reason":"Cherished"}
			ECommandVerb Verb = ECommandVerb::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Verb")), &GetCommandVerbId, Verb)) { Run.Fail(Index, TEXT("bad Verb")); return true; }
			FString Id, Target;
			S.TryGetStringField(TEXT("Id"), Id);
			S.TryGetStringField(TEXT("Target"), Target);
			const FEdictDef* Def = Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(FName(*Id)) : nullptr;
			const FObedienceVerdict V = XWObedience::Judge(Run.World, Run.Get(Who), Verb, Def ? XWEdicts::GetDanger(Def->Id) : -1.0f, Def && Def->bHarms ? Run.Get(Target) : FPersonHandle());
			static const TCHAR* Answers[] = { TEXT("Obey"), TEXT("Bargain"), TEXT("Delay"), TEXT("Refuse") };
			FString Want;
			if (S.TryGetStringField(TEXT("Answer"), Want) && Want != Answers[(int32)V.Answer]) { Run.Fail(Index, FString::Printf(TEXT("obey expected %s, got %s (score %.1f, reason %s)"), *Want, Answers[(int32)V.Answer], V.Score, *V.Reason.ToString())); }
			if (S.TryGetStringField(TEXT("Reason"), Want) && FName(*Want) != V.Reason) { Run.Fail(Index, FString::Printf(TEXT("obey reason expected %s, got %s"), *Want, *V.Reason.ToString())); }
			return true;
		}
		if (Check == TEXT("Faction"))
		{
			// 派系：{"Check":"Faction","Who":"甲臣","In":true,"Head":"甲臣","Backlash":false}；{"Check":"Faction","Civ":0,"Count":1}
			if (!Who.IsEmpty())
			{
				const int32 Org = XWFactions::FindFactionOf(Run.World, Run.Get(Who));
				bool bWant = false;
				if (S.TryGetBoolField(TEXT("In"), bWant) && (Org != INDEX_NONE) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s in a faction expected %d"), *Who, bWant ? 1 : 0)); }
				FString Head;
				if (S.TryGetStringField(TEXT("Head"), Head) && XWFactions::GetHead(Run.World, Org) != Run.Get(Head)) { Run.Fail(Index, TEXT("faction head expected ") + Head); }
				if (S.TryGetBoolField(TEXT("Backlash"), bWant) && XWFactions::IsInBacklash(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("backlash expected %d"), bWant ? 1 : 0)); }
				double AtLeast = 0.0;
				if (S.TryGetNumberField(TEXT("PowerAtLeast"), AtLeast) && XWFactions::GetPower(Run.World, Org) < AtLeast) { Run.Fail(Index, FString::Printf(TEXT("faction power %.2f below %.2f"), XWFactions::GetPower(Run.World, Org), AtLeast)); }
				return true;
			}
			const FCivilizationHandle Civ = CivAt();
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			const int32 Got = Run.World.Factions.List.FilterByPredicate([Civ](const FFactionState& X) { return X.Civ == Civ; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("factions expected %d, got %d"), Want, Got)); }
			return true;
		}
		if (Check == TEXT("Office"))
		{
			// 他现在的职位：{"Check":"Office","Who":"甲兵","Is":"Censor"}（空 = 没有）
			const FOfficeDef* O = XWOffices::GetOffice(Run.World, Run.Get(Who));
			const FName Want(*S.GetStringField(TEXT("Is")));
			const FName Got = O ? O->Id : NAME_None;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s office expected '%s', got '%s'"), *Who, *Want.ToString(), *Got.ToString())); }
			return true;
		}
		if (Check == TEXT("Memorials"))
		{
			// 这一国王手里待批的某种奏章有几本：{"Check":"Memorials","Civ":2,"Cause":"Thanks","Count":1}
			TArray<const FMemorial*> Pending;
			XWMemorials::GetPending(Run.World, CivAt(), Pending);
			const FName Cause(*S.GetStringField(TEXT("Cause")));
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			const int32 Got = Pending.FilterByPredicate([Cause](const FMemorial* X) { return X->Cause == Cause; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("pending %s memorials expected %d, got %d"), *Cause.ToString(), Want, Got)); }
			return true;
		}
		return false;
	}

	/** 临世、案、神谕牌的场景步骤（2.0 落地 C1，用户 11-11 批的四个场景用） */
	bool RunCourtDayStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - (float)V) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < (float)V - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
		};
		auto CivAt = [&Run, &S]() { int32 C = 0; S.TryGetNumberField(TEXT("Civ"), C); return Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle(); };
		if (Do == TEXT("CourtNext"))   // 走到下一段：{"Do":"CourtNext"}
		{
			XWCourtDay::Next(Run.World);
			return true;
		}
		if (Do == TEXT("CourtGoTo"))   // 去一样可选的段：{"Do":"CourtGoTo","Segment":"Seg.Docs","Expect":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWCourtDay::GoTo(Run.World, FName(*S.GetStringField(TEXT("Segment")))) != bWant) { Run.Fail(Index, TEXT("CourtGoTo result differs")); }
			return true;
		}
		if (Check == TEXT("Court"))   // {"Check":"Court","InCourt":true,"Segment":"Seg.Oracle","Tutorial":true,"Edicts":0,"Unhandled":1}
		{
			bool B = false;
			if (S.TryGetBoolField(TEXT("InCourt"), B) && XWCourtDay::IsInCourt(Run.World) != B) { Run.Fail(Index, TEXT("InCourt differs")); }
			if (S.TryGetBoolField(TEXT("Tutorial"), B) && XWCourtDay::IsTutorial(Run.World) != B) { Run.Fail(Index, TEXT("Tutorial differs")); }
			FString Seg;
			if (S.TryGetStringField(TEXT("Segment"), Seg))
			{
				const FCourtSegmentDef* D = XWCourtDay::GetCurrentSegment(Run.World);
				if (!D || D->Id != FName(*Seg)) { Run.Fail(Index, FString::Printf(TEXT("segment expected %s, got %s"), *Seg, D ? *D->Id.ToString() : TEXT("-"))); }
			}
			Compare(TEXT("Edicts"), (float)Run.World.Court.EdictsUsed);
			Compare(TEXT("Unhandled"), (float)XWCourtDay::CountUnhandled(Run.World));
			return true;
		}
		if (Do == TEXT("OracleCard"))   // 把这次抽的牌换成指定的（抽牌是随机的）：{"Do":"OracleCard","Arcana":"Justice","Suits":["Cups"]}
		{
			if (!XWOracles::GetCurrentCard(Run.World)) { Run.Fail(Index, TEXT("no oracle card")); return true; }
			FOracleCard& Card = Run.World.Oracles.Cards.Last();
			Card.Arcana = FName(*S.GetStringField(TEXT("Arcana")));
			Card.Suits.Reset();
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Suits"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Card.Suits.Add(FName(*V->AsString())); } }
			return true;
		}
		if (Check == TEXT("OracleCards"))   // 牌各几张：{"Check":"OracleCards","Active":1,"Done":0,"Failed":0}
		{
			int32 N[(int32)EOracleCardStatus::Num] = {};
			for (const FOracleCard& C : Run.World.Oracles.Cards) { ++N[(int32)C.Status]; }
			Compare(TEXT("Active"), (float)N[(int32)EOracleCardStatus::Active]);
			Compare(TEXT("Done"), (float)N[(int32)EOracleCardStatus::Done]);
			Compare(TEXT("Failed"), (float)N[(int32)EOracleCardStatus::Failed]);
			return true;
		}
		if (Do == TEXT("HandleCaseFirst"))   // 主角处理这一国这一类第一卷开着的案（场景里不知道线号）：{"Do":"HandleCaseFirst","Civ":2,"Kind":"Case.Military","Act":"Act.Approve","Expect":"Ok"}
		{
			const FCivilizationHandle Civ = CivAt();
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const FDocCase* Case = Run.World.Documents.Cases.FindByPredicate([&](const FDocCase& C) { return C.IsOpen() && C.Civ == Civ && C.Kind == Kind; });
			if (!Case) { Run.Fail(Index, TEXT("no open case of kind ") + Kind.ToString()); return true; }
			FXWCommand C;
			C.Verb = ECommandVerb::HandleCase;
			C.Issuer = Run.World.GetProtagonist();
			C.Source = ECommandSource::Scenario;
			C.Slot = Case->Thread;
			C.Id = FName(*S.GetStringField(TEXT("Act")));
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("HandleCase expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		if (Do == TEXT("MemorialYear"))   // 只跑奏章的年头（年终奏报、请拨款、欠俸、荐人……）：{"Do":"MemorialYear"}
		{
			XWMemorials::TickYear(Run.World);
			return true;
		}
		if (Check == TEXT("Cases"))   // 这一国的案：{"Check":"Cases","Civ":2,"Open":1,"Sudden":0,"Blocking":0,"Kind":"Case.Finance","Memorials":2,"Defaulted":1}
		{
			const FCivilizationHandle Civ = CivAt();
			int32 Open = 0, Sudden = 0, Defaulted = 0, Memorials = 0;
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText);
			for (const FDocCase& C : Run.World.Documents.Cases)
			{
				if (C.Civ != Civ || (bKind && C.Kind != FName(*KindText))) { continue; }
				if (C.IsOpen()) { ++Open; if (C.bSudden) { ++Sudden; } Memorials = FMath::Max(Memorials, C.Memorials.Num()); }
				if (C.Status == ECaseStatus::Defaulted) { ++Defaulted; }
			}
			Compare(TEXT("Open"), (float)Open);
			Compare(TEXT("Sudden"), (float)Sudden);
			Compare(TEXT("Defaulted"), (float)Defaulted);
			Compare(TEXT("Memorials"), (float)Memorials);
			Compare(TEXT("Blocking"), (float)XWMemorials::CountBlocking(Run.World, Civ));
			return true;
		}
		return false;
	}

	/** 犹格·索托斯的能力的场景步骤（第一版落地 L5f）：放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深。指令本身走 "Cmd" */
	bool RunAbilityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const bool bAdamStep = Do == TEXT("SpawnAdam") || Do == TEXT("FreeAdam") || Check == TEXT("Adam") || Check == TEXT("Sealed") || Check == TEXT("NyarHidden") || Check == TEXT("NyarPossessed") || Do == TEXT("NyarYear");   // 亚当、禁制、奈亚（2.0 落地 B1、B8-12）
		if (!Do.StartsWith(TEXT("Ability")) && !Check.StartsWith(TEXT("Ability")) && !bAdamStep) { return false; }
		auto ErrandId = [&Run, &S]() { const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Errand"))); return Id ? (int32)*Id : INDEX_NONE; };
		if (Do == TEXT("AbilitySecretErrand"))   // 暗中差事对着一个人：{"Do":"AbilitySecretErrand","Name":"监视","Kind":"Watch","Leader":"甲臣","Target":"乙王"}
		{
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Run.Get(S.GetStringField(TEXT("Leader")));
			O.Target = FNetNode::Of(Run.Get(S.GetStringField(TEXT("Target"))));
			FString Why;
			const int32 Id = XWErrands::Start(Run.World, O, &Why);
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("secret errand failed: ") + Why); return true; }
			Run.Marks.Add(TEXT("#Errand") + S.GetStringField(TEXT("Name")), (float)Id);
			return true;
		}
		if (Do == TEXT("SpawnAdam"))   // 造亚当（囚在树根，两位看护者；2.0 落地 B1-8）：{"Do":"SpawnAdam","As":"亚当"}
		{
			XWAdam::SpawnAdam(Run.World);
			if (!Run.World.GetEntities().FindPerson(Run.World.Adam)) { Run.Fail(Index, TEXT("Adam was not spawned")); return true; }
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, Run.World.Adam); }
			for (int32 I = 0; I < Run.World.AdamState.Guardians.Num(); ++I) { Run.People.Add(FString::Printf(TEXT("%s#%d"), *(As.IsEmpty() ? FString(TEXT("Adam")) : As), I + 1), Run.World.AdamState.Guardians[I]); }
			return true;
		}
		if (Do == TEXT("FreeAdam"))   // 救出亚当、入籍这一国（B2 的那一仗回调的入口）：{"Do":"FreeAdam","Civ":2,"Expect":true}
		{
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			const bool bGot = XWAdam::Free(Run.World, Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle());
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("FreeAdam expected %d, got %d"), bWant ? 1 : 0, bGot ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Adam"))   // {"Check":"Adam","Caged":true,"Freed":false,"Guardians":2,"Tile":"TreeRoot"}
		{
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Caged"), bWant) && XWAdam::IsCaged(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("Adam caged expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("Freed"), bWant) && XWAdam::IsFreed(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("Adam freed expected %d"), bWant ? 1 : 0)); }
			double N = 0.0;
			if (S.TryGetNumberField(TEXT("Guardians"), N) && Run.World.AdamState.Guardians.Num() != (int32)N) { Run.Fail(Index, FString::Printf(TEXT("guardians expected %d, got %d"), (int32)N, Run.World.AdamState.Guardians.Num())); }
			FString Where;
			const FPerson* A = Run.World.GetEntities().FindPerson(Run.World.Adam);
			if (S.TryGetStringField(TEXT("Tile"), Where) && Where == TEXT("TreeRoot") && (!A || !A->IsOnMap() || A->TileIndex != XWAdam::FindTreeRootTile(Run.World))) { Run.Fail(Index, TEXT("Adam is not at the tree root")); }
			bool bImmobile = false;
			if (S.TryGetBoolField(TEXT("Immobile"), bImmobile) && (A ? (A->MaxMovement <= 0.0f) : false) != bImmobile) { Run.Fail(Index, FString::Printf(TEXT("Adam immobile expected %d"), bImmobile ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Sealed"))   // {"Check":"Sealed","Who":"主角","Is":true,"GodSkill":true}：术式被封；解封后神赐槽里有没有一条
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			bool bWant = true;
			if (S.TryGetBoolField(TEXT("Is"), bWant) && P->bSkillsSealed != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s sealed expected %d"), *Who, bWant ? 1 : 0)); }
			bool bGod = false;
			if (S.TryGetBoolField(TEXT("GodSkill"), bGod))
			{
				bool bHas = false;
				for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot) { if (!XWSignatureSkills::GetGodSkillPathway(P->SkillSlots[Slot]).IsNone()) { bHas = true; } }
				if (bHas != bGod) { Run.Fail(Index, FString::Printf(TEXT("%s god skill expected %d"), *Who, bGod ? 1 : 0)); }
			}
			return true;
		}
		if (Check == TEXT("NyarPossessed"))   // {"Check":"NyarPossessed","Who":"乙王","Is":true}：这个人现在被奈亚附身没有（2.0 落地 B8-12）
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FString Name = S.GetStringField(TEXT("Who"));
			if (XWNyarlathotep::IsPossessed(Run.World, Run.Get(Name)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s possessed expected %d"), *Name, bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("NyarHidden"))   // {"Check":"NyarHidden","Kind":"AdamLink","Is":true}：奈亚藏了这件事没有
		{
			const FString Kind = S.GetStringField(TEXT("Kind"));
			int32 K = INDEX_NONE;
			for (int32 I = 0; I < (int32)ENyarHidden::Num; ++I) { if (Kind == GetNyarHiddenId((ENyarHidden)I)) { K = I; } }
			if (K == INDEX_NONE) { Run.Fail(Index, TEXT("unknown hidden kind ") + Kind); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWNyarlathotep::IsHidden(Run.World, (ENyarHidden)K) != bWant) { Run.Fail(Index, FString::Printf(TEXT("hidden %s expected %d"), *Kind, bWant ? 1 : 0)); }
			return true;
		}
		if (Do == TEXT("AbilityFate"))   // 拨那一桩：{"Do":"AbilityFate","Who":"主角","Errand":"巡查","Expect":"Ok"}
		{
			FXWCommand C;
			C.Verb = ECommandVerb::YogFate;
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			C.Slot = ErrandId();
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			if (R.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("%s expected %s, got %s (%s)"), *Do, *Want, *R.Code, *R.Text)); }
			return true;
		}
		if (Do == TEXT("AbilityFateRatio"))   // 差事推两回合：拨过的那一回合的进度是下一回合的几倍：{"Do":"AbilityFateRatio","Errand":"巡查","Ratio":1.5}
		{
			const FErrand* E = XWErrands::Find(Run.World, ErrandId());
			if (!E) { Run.Fail(Index, TEXT("no such errand")); return true; }
			const int32 Id = E->Id;
			const float P0 = E->Progress;
			XWErrands::TickTurn(Run.World);
			const float P1 = XWErrands::Find(Run.World, Id)->Progress;
			XWErrands::TickTurn(Run.World);
			const float P2 = XWErrands::Find(Run.World, Id)->Progress;
			const float Got = P2 - P1 > 0.0f ? (P1 - P0) / (P2 - P1) : 0.0f;
			if (!FMath::IsNearlyEqual(Got, (float)S.GetNumberField(TEXT("Ratio")), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("nudged progress ratio expected %.2f, got %.2f (%.1f, %.1f, %.1f)"), S.GetNumberField(TEXT("Ratio")), Got, P0, P1, P2)); }
			return true;
		}
		if (Check == TEXT("AbilityRevealed"))   // {"Check":"AbilityRevealed","Who":"乙民","Is":true}：这一回合他的一切都看得到（开了面板或在亲临那一片）
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWYogAbilities::IsRevealed(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s revealed expected %d"), *Who, bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("AbilitySees"))   // {"Check":"AbilitySees","Civ":2,"Tile":[40,25],"Is":true}：那一格这个文明此刻看得见
		{
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilizationKnowledge* K = Run.CivList.IsValidIndex(C) ? Run.World.GetKnowledge(Run.CivList[C]) : nullptr;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!K || K->IsVisible(TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile visible expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("AbilityInner"))   // {"Check":"AbilityInner","Who":"甲臣","Has":true,"Love":"甲恋","Grudge":"乙王"}：心声里的「他心里」
		{
			FInnerView View;
			const bool bHas = XWYogAbilities::GetInnerView(Run.World, Run.Get(Who), View);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bHas != bWant) { Run.Fail(Index, FString::Printf(TEXT("inner view expected %d"), bWant ? 1 : 0)); return true; }
			FString Text;
			if (S.TryGetStringField(TEXT("Love"), Text) && View.Love != Run.Get(Text)) { Run.Fail(Index, TEXT("hidden love expected ") + Text); }
			if (S.TryGetStringField(TEXT("Grudge"), Text) && View.Grudge != Run.Get(Text)) { Run.Fail(Index, TEXT("grudge expected ") + Text); }
			return true;
		}
		return false;
	}

	/** 剧情（第一版落地 L8a）：讲故事者、选角读关系网络、标签、结局与本朝史、经历；放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深 */
	bool RunStoryStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const bool bMine = (Do.StartsWith(TEXT("Story")) && Do != TEXT("StoryOpinion")) || Check.StartsWith(TEXT("Story")) || Check == TEXT("Experience") || Check == TEXT("ReignHistory");
		if (!bMine) { return false; }
		const int32 C = S.HasField(TEXT("Civ")) ? (int32)S.GetNumberField(TEXT("Civ")) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		auto IsFragment = [](const FStoryRecord& R) { const FStoryDef* D = XWStory::FindStory(R.Id); return D && D->Layer == EStoryLayer::Fragment; };
		if (Do == TEXT("StoryResolve"))   // {"Do":"StoryResolve","TurnStart":false}
		{
			bool bStart = false;
			S.TryGetBoolField(TEXT("TurnStart"), bStart);
			XWStoryEngine::Resolve(Run.World, bStart);
			return true;
		}
		if (Do == TEXT("StoryPick"))
		{
			// 报几个触发再结算，看讲故事者挑了什么：{"Do":"StoryPick","Civ":1,"Triggers":[{"Trigger":"Event.Married","Who":"甲","Other":"乙"}],"Count":1,"Has":["Frag.X"],"Not":["Frag.Y"]}
			// 挑中的碎片的张力要和讲故事者这时要的方向一致（要加压时不能是负的，要放松时不能是正的）
			const int32 Want = XWStoryEngine::GetWantedDirection(Run.World, Civ);
			const int32 Before = Run.World.StoryState.Records.Num();
			const TArray<TSharedPtr<FJsonValue>>* Triggers = nullptr;
			if (S.TryGetArrayField(TEXT("Triggers"), Triggers))
			{
				for (const TSharedPtr<FJsonValue>& V : *Triggers)
				{
					const TSharedPtr<FJsonObject>& T = V->AsObject();
					FString W, O;
					T->TryGetStringField(TEXT("Who"), W);
					T->TryGetStringField(TEXT("Other"), O);
					XWStoryEngine::Note(Run.World, T->GetStringField(TEXT("Trigger")), Run.Get(W), Run.Get(O));
				}
			}
			XWStoryEngine::Resolve(Run.World, false);
			int32 New = 0;
			for (int32 I = Before; I < Run.World.StoryState.Records.Num(); ++I)
			{
				const FStoryRecord& R = Run.World.StoryState.Records[I];
				if (!IsFragment(R) || R.Civ != Civ) { continue; }
				++New;
				if ((Want > 0 && R.Tension < 0) || (Want < 0 && R.Tension > 0)) { Run.Fail(Index, FString::Printf(TEXT("storyteller wanted %d but %s has tension %d"), Want, *R.Id, R.Tension)); }
			}
			int32 Count = 0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && New != Count) { Run.Fail(Index, FString::Printf(TEXT("fragments expected %d, got %d"), Count, New)); }
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Has"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { if (!XWStoryEngine::FindRecord(Run.World, V->AsString())) { Run.Fail(Index, V->AsString() + TEXT(" expected to happen")); } } }
			if (S.TryGetArrayField(TEXT("Not"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { if (XWStoryEngine::FindRecord(Run.World, V->AsString())) { Run.Fail(Index, V->AsString() + TEXT(" expected not to happen")); } } }
			return true;
		}
		if (Check == TEXT("StoryWant"))   // {"Check":"StoryWant","Civ":1,"Is":1}：讲故事者这时要加压（1）、放松（-1）还是不偏（0）
		{
			const int32 Got = XWStoryEngine::GetWantedDirection(Run.World, Civ);
			if (Got != (int32)S.GetNumberField(TEXT("Is"))) { Run.Fail(Index, FString::Printf(TEXT("storyteller direction expected %d, got %d (tension %.1f, target %.1f)"), (int32)S.GetNumberField(TEXT("Is")), Got, XWStoryEngine::GetTension(Run.World, Civ), XWStoryEngine::GetTargetTension(Run.World, Civ))); }
			return true;
		}
		if (Check == TEXT("StoryHappened"))   // {"Check":"StoryHappened","Id":"Ending.Assassinated","Is":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FString Id = S.GetStringField(TEXT("Id"));
			if ((XWStoryEngine::FindRecord(Run.World, Id) != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %s"), *Id, bWant ? TEXT("to have happened") : TEXT("not to have happened"))); }
			return true;
		}
		if (Check == TEXT("StoryPerTurn"))   // {"Check":"StoryPerTurn","Civ":1,"Max":1}：这个文明每回合的碎片不超过几段
		{
			TMap<int32, int32> PerTurn;
			for (const FStoryRecord& R : Run.World.StoryState.Records) { if (IsFragment(R) && R.Civ == Civ) { ++PerTurn.FindOrAdd(R.Turn); } }
			for (const TPair<int32, int32>& P : PerTurn) { if (P.Value > (int32)S.GetNumberField(TEXT("Max"))) { Run.Fail(Index, FString::Printf(TEXT("turn %d had %d fragments"), P.Key, P.Value)); } }
			return true;
		}
		if (Check == TEXT("StoryRole"))
		{
			// 这几个人演这几个角色时，这个角色位的条件成不成立：{"Check":"StoryRole","Id":"Frag.GuanBao","Role":"Friend","Roles":{"Hero":"甲","Friend":"乙"},"Is":true}
			const FStoryDef* Story = XWStory::FindStory(S.GetStringField(TEXT("Id")));
			const FStoryRole* Role = Story ? Story->FindRole(S.GetStringField(TEXT("Role"))) : nullptr;
			if (!Role) { Run.Fail(Index, TEXT("no such story or role")); return true; }
			FStoryBinding Binding;
			Binding.MainRole = Story->Roles[0].Name;
			const TSharedPtr<FJsonObject>* Roles = nullptr;
			if (S.TryGetObjectField(TEXT("Roles"), Roles)) { for (const TPair<FString, TSharedPtr<FJsonValue>>& R : (*Roles)->Values) { Binding.Roles.Add(R.Key, Run.Get(R.Value->AsString())); } }
			TArray<FString> Trace;
			const bool bGot = XWStory::Evaluate(Run.World, Role->Condition, Binding, &Trace) == EStoryTruth::True;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("role %s expected %d: %s"), *Role->Name, bWant ? 1 : 0, *FString::Join(Trace, TEXT(" | ")))); }
			return true;
		}
		if (Do == TEXT("StoryChoose"))   // 玩家走完一段等他选的剧情：{"Do":"StoryChoose","Civ":1,"Id":"Prologue.FirstHeart","Path":[1,1]}
		{
			TArray<int32> Path;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Path"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Path.Add((int32)V->AsNumber()); } }
			const EStoryChoiceResult Got = XWStoryEngine::Choose(Run.World, Civ, S.GetStringField(TEXT("Id")), Path);
			if (Got != EStoryChoiceResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("story choice refused: %s"), GetStoryChoiceResultName(Got))); }
			return true;
		}
		if (Check == TEXT("StoryTag"))   // {"Check":"StoryTag","Who":"主角","Tag":"Lean.Curious","Has":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (XWStoryEngine::HasTag(Run.World, Run.Get(Who), FName(*S.GetStringField(TEXT("Tag")))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s tag %s expected %d"), *Who, *S.GetStringField(TEXT("Tag")), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Experience"))   // 经历（N18 并进人际事件表后读数不变）：{"Check":"Experience","Who":"主角","Id":"FoundedCity","Count":1}
		{
			const FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FExperienceTotal* T = P ? P->Experiences.FindTotal(FName(*S.GetStringField(TEXT("Id")))) : nullptr;
			const int32 Got = T ? T->Count : 0;
			if (Got != (int32)S.GetNumberField(TEXT("Count"))) { Run.Fail(Index, FString::Printf(TEXT("%s experience %s expected %d, got %d"), *Who, *S.GetStringField(TEXT("Id")), (int32)S.GetNumberField(TEXT("Count")), Got)); }
			return true;
		}
		if (Check == TEXT("ReignHistory"))   // 主角死后拼好的本朝史：{"Check":"ReignHistory","Cause":"Assassinated","AtLeast":4}
		{
			FString Cause;
			if (S.TryGetStringField(TEXT("Cause"), Cause) && Run.World.StoryState.EndingCause != FName(*Cause)) { Run.Fail(Index, FString::Printf(TEXT("ending cause expected %s, got %s"), *Cause, *Run.World.StoryState.EndingCause.ToString())); }
			int32 AtLeast = 1;
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			if (Run.World.StoryState.ReignHistory.Num() < AtLeast) { Run.Fail(Index, FString::Printf(TEXT("reign history expected at least %d paragraphs, got %d"), AtLeast, Run.World.StoryState.ReignHistory.Num())); }
			for (const FString& P : Run.World.StoryState.ReignHistory) { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] reign history: %s"), *P); }
			return true;
		}
		return false;
	}

	/** 沙盘的「打印读数」（数值统一调 T2）：标出哪个沙盘、第几步、第几年，再打一份与长跑同格式的 [XW.Econ] */
	void Report(FRun& Run, int32 Index)
	{
		UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' step %d turn %d"), *Run.Name, Index + 1, Run.World.GetCurrentTurn());
		XWSimStats::PrintEconNow(Run.World);
	}

	void RunStep(FRun& Run, int32 Index, const FJsonObject& S)
	{
		FString Do, Check;
		S.TryGetStringField(TEXT("Do"), Do);
		S.TryGetStringField(TEXT("Check"), Check);
		const FString Who = S.HasField(TEXT("Who")) ? S.GetStringField(TEXT("Who")) : FString();
		if (!Who.IsEmpty() && !Run.Get(Who).IsSet()) { Run.Fail(Index, FString::Printf(TEXT("no person named '%s'"), *Who)); return; }
		if (RunDiploStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCommandStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunGearStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunLedgerStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCourtStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunRevenueStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunDivinityStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunOracleStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCampStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunExploreStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunDisasterStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunRomanceStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunPactStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunWarfareStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunAbilityStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCourtDayStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunStoryStep(Run, Index, S, Do, Check, Who)) { return; }

		if (Do == TEXT("Attack"))
		{
			// 一次出手：Target = 普攻打谁（不写 = 只放主动）；SkillTargets = 术式目标预填
			FString Target;
			S.TryGetStringField(TEXT("Target"), Target);
			XWCombat::FActOrder Order;
			if (!Target.IsEmpty()) { Order.AttackTile = TileOf(Run, Target); }
			if (S.HasField(TEXT("TargetTile"))) { Order.AttackTile = TileAt(Run, S, TEXT("TargetTile")); }   // 打格子（市中心 = 打城）
			const TArray<TSharedPtr<FJsonValue>>* SkillTargets = nullptr;
			if (S.TryGetArrayField(TEXT("SkillTargets"), SkillTargets))
			{
				for (const TSharedPtr<FJsonValue>& V : *SkillTargets) { Order.SkillTiles.Add(TileOf(Run, V->AsString())); }
			}
			const EAttackResult Got = XWCombat::Act(Run.World, Run.Get(Who), Order, &Run.LastAct);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an attack result: ") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s attacks %s: expected '%s', got '%s'"), *Who, *Target, XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
		}
		else if (Do == TEXT("Execute") || Do == TEXT("Rescue"))
		{
			const FString Target = S.GetStringField(TEXT("Target"));
			const EFallenActionResult Got = Do == TEXT("Execute")
				? XWCombat::ExecuteFallen(Run.World, Run.Get(Who), Run.Get(Target))
				: XWCombat::RescueFallen(Run.World, Run.Get(Who), Run.Get(Target));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EFallenActionResult WantResult;
			if (!FindFallenResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an execute / rescue result: ") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s %s %s: expected '%s', got '%s'"), *Who, *Do, *Target, XWCombat::GetFallenActionResultName(WantResult), XWCombat::GetFallenActionResultName(Got))); }
		}
		else if (Do == TEXT("CityAttack"))
		{
			// 城出手：City、Target / TargetTile、SkillTargets、Expect
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("CityAttack city does not exist")); return; }
			XWCombat::FActOrder Order;
			Order.AsCity = *City;
			FString Target;
			if (S.TryGetStringField(TEXT("Target"), Target)) { Order.AttackTile = TileOf(Run, Target); }
			if (S.HasField(TEXT("TargetTile"))) { Order.AttackTile = TileAt(Run, S, TEXT("TargetTile")); }
			const EAttackResult Got = XWCombat::Act(Run.World, XWCityDefense::GetShooter(Run.World, *City), Order, &Run.LastAct);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an attack result: ") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("city strike: expected '%s', got '%s'"), XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
		}
		else if (Do == TEXT("PassCity"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City || !XWBattle::PassCity(Run.World, *City)) { Run.Fail(Index, TEXT("city pass failed (not its turn?)")); }
		}
		else if (Do == TEXT("Pass"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWBattle::Pass(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s pass: expected %s"), *Who, bWant ? TEXT("success") : TEXT("refused"))); }
		}
		else if (Do == TEXT("Move"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			S.TryGetArrayField(TEXT("Tile"), Tile);
			const int32 To = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			XWMovement::MovePersonTo(Run.World, Run.Get(Who), To);
		}
		else if (Do == TEXT("Hurt"))
		{
			if (XWCombat::ApplyDamage(*Run.Person(Who), (float)S.GetNumberField(TEXT("Amount")), Run.World.CombatParams)) { XWAdam::TryRescueHero(Run.World, Run.Get(Who)); }   // 同交战里打倒的那一处：主角要倒下时亚当救一次（B1-8）
			XWMonsters::ResolveDeaths(Run.World);   // 怪物扣空当场死（没有击杀者，不掉；d4-b）
		}
		else if (Do == TEXT("Cast"))
		{
			// 直接跑一条术式的指令（不掷几率、不看距离——那是发动层 d2-d 的事）
			const FString SkillText = S.GetStringField(TEXT("Skill"));
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*SkillText));   // 写术式 Id（日语版 T-1e）
			const FSkillEffectDef* Def = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("skill or its effect not found: ") + SkillText); return; }
			FEffectContext Ctx;
			Ctx.World = &Run.World;
			Ctx.Effects = &Run.World.Effects;
			Ctx.Params = &Run.World.CombatParams;
			Ctx.Caster = Run.Get(Who);
			const TArray<TSharedPtr<FJsonValue>>* Targets = nullptr;
			if (S.TryGetArrayField(TEXT("Targets"), Targets))
			{
				for (const TSharedPtr<FJsonValue>& V : *Targets) { Ctx.ChosenTargets.Add(Run.Get(V->AsString())); }
			}
			FString AttackTarget;
			if (S.TryGetStringField(TEXT("AttackTarget"), AttackTarget)) { Ctx.AttackTarget = Run.Get(AttackTarget); }
			Ctx.SkillId = Skill->Id;
			if (Skill->Range != INDEX_NONE) { Ctx.SkillRange = Skill->Range; }   // 随机挑人等按术式距离（c6）
			bool bAsPursuit = false;   // 当成追击打出（援护拦追击；c5c）
			if (S.TryGetBoolField(TEXT("AsPursuit"), bAsPursuit) && bAsPursuit) { Ctx.HitSource = EDamageFilter::PursuitSkill; }
			Run.LastCast = XWEffectExec::Run(Def->Ops, Ctx);
			XWCombat::FlushHits(Run.World);
		}
		else if (Do == TEXT("Leave") || Do == TEXT("Enter"))
		{
			const ECityPassResult Got = Do == TEXT("Leave") ? XWMovement::LeaveCity(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) : XWMovement::EnterCity(Run.World, Run.Get(Who));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("Incapacitated"), TEXT("NotInCity"), TEXT("NotOnMap"), TEXT("NotAtOwnCity"), TEXT("CenterFull"), TEXT("BadTile") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ECityPassResult::Num, "ECityPassResult name table must change together with the enum");
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("%s %s: expected %s, got %s (%s)"), *Who, *Do, *Want, Names[(int32)Got], GetCityPassResultName(Got))); }
		}
		else if (Do == TEXT("Proficiency"))
		{
			// 技艺熟练度加多少（第 4 步 4d-2）：{"Do":"Proficiency","Who":"甲民","Craft":"Craft.Smithing","Add":10}
			int32 Add = 1;
			S.TryGetNumberField(TEXT("Add"), Add);
			if (!XWInterests::AddProficiency(Run.World, Run.Get(Who), FName(*S.GetStringField(TEXT("Craft"))), Add)) { Run.Fail(Index, Who + TEXT(" proficiency not added")); }
		}
		else if (Do == TEXT("Place"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWMovement::PlacePersonAt(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s teleport: expected %s"), *Who, bWant ? TEXT("success") : TEXT("refused"))); }
		}
		else if (Do == TEXT("Raze"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("Capital"), TEXT("NotJustCaptured") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)XWCityDefense::ERazeResult::Num, "ERazeResult name table must change together with the enum");
			const XWCityDefense::ERazeResult Got = City ? XWCityDefense::Raze(Run.World, *City) : XWCityDefense::ERazeResult::NoCity;
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("destroy: expected %s, got %s"), *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("Improve"))
		{
			// 摆一个建好的改良（d4-c）：{"Do":"Improve","Tile":[列,行],"Improvement":"Farm"}
			const FImprovementId Id = XWImprovements::FindId(FName(*S.GetStringField(TEXT("Improvement"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("no such improvement")); return; }
			Run.World.GetMapMutable().SetImprovement(TileAt(Run, S, TEXT("Tile")), Id);
		}
		else if (Do == TEXT("GiveAppeasement"))
		{
			// 往首都库塞一件安抚物（ER-6-11g pre-3）：{"Do":"GiveAppeasement","Civ":0,"Kind":"风絮","Tier":"普通","Id":"甲件"}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(FName(*S.GetStringField(TEXT("Kind"))));
			EAppeasementTier Tier = EAppeasementTier::Common;
			FString TierText;
			if (S.TryGetStringField(TEXT("Tier"), TierText) && !XWData::FindEnumByName(TierText, &GetAppeasementTierId, Tier)) { Run.Fail(Index, TEXT("bad grade")); return; }
			if (!Capital.IsSet() || !Kind) { Run.Fail(Index, TEXT("bad civ or kind in GiveAppeasement")); return; }
			FItemInstance Item = XWAppeasement::MakeAtTier(Kind->Id, Tier);
			Item.StoredReason = Run.World.GetReasonPool().Withdraw(Item.StoredReason);
			Run.Items.Add(S.GetStringField(TEXT("Id")), XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::InCity(Capital)));
		}
		else if (Do == TEXT("Building"))
		{
			// 直接在城里摆一栋楼（2.0 落地 B5：一格一栋；不查放置规则，查规则用指令 EnqueueBuilding 的 DryRun）：{"Do":"Building","City":"甲城","Building":"Barracks"}
			// 写了 "Tile":[列,行] 的放在那格（划给这座城）；没写的自己挑一格空地；这条线已经有了就原地换成这一级
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FName Id(*S.GetStringField(TEXT("Building")));
			const int32 BT = S.HasField(TEXT("Tile")) ? TileAt(Run, S, TEXT("Tile")) : INDEX_NONE;
			if (!City || !PutBuilding(Run, *City, Id, BT)) { Run.Fail(Index, TEXT("building cannot be built")); }
		}
		else if (Do == TEXT("Enqueue"))
		{
			// 把一栋楼排进城的生产队列（走 `XWProduction::Enqueue`）：{"Do":"Enqueue","City":"甲城","Building":"Shrine"}
			// 格：写了 "Tile" 用它（划给这座城）；没写、这条线已有就是那格（升级）；都没有就自己挑一格空地（2.0 落地 B5）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FBuildingDef* Def = XWBuilding::Find(FName(*S.GetStringField(TEXT("Building"))));
			EProductionResult Got = EProductionResult::InvalidCity;
			if (City && Def)
			{
				int32 ET = INDEX_NONE;
				if (S.HasField(TEXT("Tile"))) { ET = TileAt(Run, S, TEXT("Tile")); Run.World.GetCities().ClaimTile(*City, ET); }
				else if (const FDistrict* D = Run.World.GetDistricts().Find(Run.World.GetDistricts().FindLine(*City, Def->Line))) { ET = D->TileIndex; }
				else { ET = FreeBuildingTile(Run, *City); }
				Got = XWProduction::Enqueue(*City, XWProduction::MakeBuildingItem(Def->Id, ET), Run.World.GetCities(), Run.World.GetDistricts(),
					Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams, Run.World.GetEntities(), Run.World.GetTrees());
				if (Got == EProductionResult::Ok) { XWCityYields::ReassignCitizensNow(Run.World, *City); }   // 同指令层：在建占格，耕着这一格的人当场收回、改派
			}
			if (Got != EProductionResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("cannot enqueue (result %d)"), (int32)Got)); }
		}
		else if (Do == TEXT("Landmark"))
		{
			// 在一格放神迹（远古收尾盘点 R3）：{"Do":"Landmark","Tile":[列,行],"Id":"NW.StillSea"}
			// 可选 "Skills":["Skill.200003",…]：这个神迹建图分到的 S / A（通关时发，玩家介入 B-g）
			const FLandmarkId Id = XWLandmarks::FindId(FName(*S.GetStringField(TEXT("Id"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("no such wonder: ") + S.GetStringField(TEXT("Id"))); return; }
			const int32 LandmarkTile = TileAt(Run, S, TEXT("Tile"));
			Run.World.GetMapMutable().SetLandmark(LandmarkTile, Id);
			const TArray<TSharedPtr<FJsonValue>>* SkillList = nullptr;
			if (S.TryGetArrayField(TEXT("Skills"), SkillList))
			{
				const FName DefId(*S.GetStringField(TEXT("Id")));
				TArray<FLandmarkInstance>& Instances = Run.World.GetGenResultMutable().Landmarks;
				FLandmarkInstance* Inst = Instances.FindByPredicate([DefId](const FLandmarkInstance& I) { return I.DefId == DefId; });
				if (!Inst) { Inst = &Instances.AddDefaulted_GetRef(); Inst->DefId = DefId; Inst->Tiles.Add(LandmarkTile); }
				Inst->RewardSkills.Reset();
				for (const TSharedPtr<FJsonValue>& V : *SkillList) { Inst->RewardSkills.Add(FName(*V->AsString())); }
			}
		}
		else if (Do == TEXT("Tier"))
		{
			// 改一格的高度层（相邻加成的断崖判定）：{"Do":"Tier","Tile":[列,行],"Tier":3}；改完全部区域的相邻加成重算
			const int32 TT = TileAt(Run, S, TEXT("Tile"));
			FTileTerrace Terrace = Run.World.GetMap().GetTerrace(TT);
			Terrace.Tier = (int8)S.GetNumberField(TEXT("Tier"));
			Run.World.GetMapMutable().SetTerrace(TT, Terrace);
		}
		else if (Do == TEXT("Kill"))
		{
			// 直接让一个人死（ER-6-11g d）：{"Do":"Kill","Who":"甲"}
			if (!Run.World.KillPerson(Run.Get(Who))) { Run.Fail(Index, Who + TEXT(" cannot be killed")); }
		}
		else if (Do == TEXT("CraftCheck"))
		{
			// 打造单检查（ER-6-11g pre-3）：{"Do":"CraftCheck","City":"甲城","Line":"Smithing","Equipment":"Dagger","Appeasements":["甲件"],"Luxury":"Lux.Furs","Expect":"Ok"}
			// 可选 "Chance": 0.875 —— 同时查这张单子的成功率（第 4 步 4d-2：熟手铁匠），±0.001
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString LineText = TEXT("Smithing");   // 打造在锻造线（2.0 落地 B5：原工匠区）
			S.TryGetStringField(TEXT("Line"), LineText);
			const FDistrictHandle District = City ? Run.World.GetDistricts().FindLine(*City, FName(*LineText)) : FDistrictHandle();
			FCraftOrder Order;
			Order.Equipment = FName(*S.GetStringField(TEXT("Equipment")));
			const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
			if (S.TryGetArrayField(TEXT("Appeasements"), Pieces))
			{
				for (const TSharedPtr<FJsonValue>& V : *Pieces) { if (const FItemHandle* H = Run.Items.Find(V->AsString())) { Order.Appeasements.Add(*H); } }
			}
			FString Lux;
			if (S.TryGetStringField(TEXT("Luxury"), Lux)) { Order.Luxury = FName(*Lux); }
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("UnknownEquipment"), TEXT("NotUnlocked"), TEXT("NoCraftBuilding"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"),
				TEXT("MixedTiers"), TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic"), TEXT("NoSmith") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ECraftCheck::Num, "ECraftCheck name table must change together with the enum");
			const ECraftCheck Got = City ? XWCrafting::Check(Run.World, *City, District, Order) : ECraftCheck::Num;
			if (Got == ECraftCheck::Num || Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("craft check: expected %s, got %s"), *Want, Got == ECraftCheck::Num ? TEXT("(no city)") : Names[(int32)Got])); }
			double WantSmith = 0.0;   // 铁匠加成（装备重核 6g-1：主属性 +几点）
			if (S.TryGetNumberField(TEXT("SmithBonus"), WantSmith))
			{
				const float GotSmith = XWCrafting::GetSmithBonus(Run.World, District);
				if (!FMath::IsNearlyEqual(GotSmith, (float)WantSmith, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("smith bonus expected %.1f, got %.1f"), WantSmith, GotSmith)); }
			}
		}
		else if (Do == TEXT("Promote"))
		{
			// 吃安抚物晋升（ER-6-11g a）：{"Do":"Promote","Who":"甲","City":"甲城","GodSkill":"威压断念","Appeasements":["件1","件2"],"Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString GodText;
			S.TryGetStringField(TEXT("GodSkill"), GodText);
			const FNeutralSkillDef* GodSkill = GodText.IsEmpty() ? nullptr : XWSignatureSkills::FindGodSkill(FName(*GodText));
			if (!GodText.IsEmpty() && !GodSkill) { Run.Fail(Index, TEXT("unknown god skill: ") + GodText); return; }
			TArray<FItemHandle> Pieces;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Appeasements"), Names))
			{
				for (const TSharedPtr<FJsonValue>& V : *Names)
				{
					const FItemHandle* H = Run.Items.Find(V->AsString());
					if (!H) { Run.Fail(Index, TEXT("no such item: ") + V->AsString()); return; }
					Pieces.Add(*H);
				}
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* ResultNames[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NoPathway"), TEXT("AtMaxRank"), TEXT("NotEnoughDivinity"),
				TEXT("NotEnoughReason"), TEXT("QuotaFull"), TEXT("NotOpenYet"),
				TEXT("NoFaith"), TEXT("NotAtShrine"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("WrongAppeasementTier"), TEXT("WrongAppeasementKind"),
				TEXT("PromotionFailed"), TEXT("WrongGodSkill"), TEXT("NotServed"), TEXT("NotGazed"), TEXT("GazerNotBelieved"), TEXT("GodSkillTaken"), TEXT("NoWonder"), TEXT("RiteNotOpen"), TEXT("NotChosen") };
			static_assert(UE_ARRAY_COUNT(ResultNames) == (int32)EBreakthroughResult::Num, "EBreakthroughResult name table must change together with the enum");
			// L9c 交易第二轮起国库的安抚物不再人人能用：照规则兜底升人那一步，列着的件在他首都库里的先赐到他身上，晋升不成就退回国库
			TArray<FItemHandle> Granted;
			const FPerson* Promoted = Run.Person(Who);
			const FCityHandle Vault = Promoted ? Run.World.GetCities().GetCapitalOf(Promoted->Civilization) : FCityHandle();
			for (FItemHandle H : Pieces)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				if (It && Vault.IsSet() && It->Where == FItemLocation::InCity(Vault) && XWItems::MoveTo(Run.World, H, FItemLocation::HeldBy(Run.Get(Who)))) { Granted.Add(H); }
			}
			const EBreakthroughResult Got = XWSequence::Promote(Run.World, Run.Get(Who), City ? *City : FCityHandle(), GodSkill ? GodSkill->Id : FName(), Pieces);
			if (Got != EBreakthroughResult::Ok) { for (FItemHandle H : Granted) { if (Run.World.Items.Find(H)) { XWItems::MoveTo(Run.World, H, FItemLocation::InCity(Vault)); } } }
			if (Want != ResultNames[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("%s promote: expected %s, got %s"), *Who, *Want, ResultNames[(int32)Got])); }
		}
		else if (Do == TEXT("Wear"))
		{
			// 造一件普通品级的装备给他并穿上（ER-6-11g c1；L9c 交易第二轮起放在他身上再穿——国库的不再人人能穿）：{"Do":"Wear","Who":"甲","Equipment":"Bow"}
			const FPerson* P = Run.Person(Who);
			const FCityHandle Capital = P ? Run.World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();
			const FEquipmentDef* Def = XWEquipment::Find(FName(*S.GetStringField(TEXT("Equipment"))));
			if (!Capital.IsSet() || !Def) { Run.Fail(Index, TEXT("bad person or equipment in Wear")); return; }
			FItemInstance Item;
			Item.DefId = Def->Id;
			Item.Tier = 0;
			const FItemHandle H = XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::HeldBy(Run.Get(Who)));
			const EEquipResult Got = XWEquip::Equip(Run.World, Run.Get(Who), H);
			if (Got != EEquipResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("%s cannot wear: %s"), *Who, XWEquip::GetResultName(Got))); }
		}
		else if (Do == TEXT("ValidateSlots"))
		{
			XWSkillSlots::ValidatePerson(Run.World, Run.Get(Who));   // 跑一次槽的合规检查（ER-6-11g c1；场景平时不卸）
		}
		else if (Do == TEXT("AddModifier"))
		{
			// 直接挂一条伤害修正（ER-6-11g c3a）：{"Do":"AddModifier","Who":"甲","Dir":"Dealt","Filter":"普攻","Value":-0.5,"Turns":2}
			EDamageFilter Filter = EDamageFilter::All;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Filter")), &GetDamageFilterId, Filter)) { Run.Fail(Index, TEXT("unknown Filter in AddModifier")); return; }
			FEffectInstance E;
			E.Source = E.Owner = Run.Get(Who);
			E.Category = EEffectCategory::DamageModifier;
			E.Magnitude = (float)S.GetNumberField(TEXT("Value"));
			E.Filter = Filter;
			E.Tags.Add(S.GetStringField(TEXT("Dir")) == TEXT("Taken") ? FName(TEXT("Taken")) : FName(TEXT("Dealt")));
			int32 Turns = 2;
			S.TryGetNumberField(TEXT("Turns"), Turns);
			E.RemainingRounds = Turns;
			E.ExpireAnchor = EExpireAnchor::RoundEnd;
			Run.World.Effects.Apply(MoveTemp(E));
		}
		else if (Do == TEXT("CityState"))
		{
			// 把城直接改成无主之城 / 无信仰之城（R8）：{"Do":"CityState","City":"乙城","State":"无主" | "无信仰"}；都会摘掉文明
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("CityState city does not exist")); return; }
			const FString State = S.GetStringField(TEXT("State"));
			City->Civilization = FCivilizationHandle();
			City->bUnclaimed = State == TEXT("Unclaimed");
			City->bFaithless = State == TEXT("Faithless");
		}
		else if (Do == TEXT("Occupation"))
		{
			XWCivBirth::TickOccupation(Run.World);   // 只跑一次占城判定（R8；无归属的人回合里会游荡走开）
		}
		else if (Do == TEXT("Unaffiliate"))
		{
			// 让一个人变成无归属的人（R8）：{"Do":"Unaffiliate","Who":"甲"}；可选 "FounderSite":[列,行] = 他是选定了城址的开国者（玩家介入 B-g）
			Run.World.GetEntities().ReassignPerson(Run.Get(Who), FCivilizationHandle());
			if (S.HasField(TEXT("FounderSite")))
			{
				if (FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who))) { P->FounderSite = TileAt(Run, S, TEXT("FounderSite")); }
			}
		}
		else if (Do == TEXT("Evade"))
		{
			// 直接挂规避：{"Do":"Evade","Who":"敌","Uses":1}
			FEffectInstance E;
			E.Source = E.Owner = Run.Get(Who);
			E.Category = EEffectCategory::Marker;
			E.Tags.Add(TEXT("Dodge"));
			int32 Uses = 1;
			S.TryGetNumberField(TEXT("Uses"), Uses);
			E.RemainingEffects = Uses;
			E.RemainingRounds = 3;
			E.ExpireAnchor = EExpireAnchor::RoundEnd;
			Run.World.Effects.Apply(MoveTemp(E));
		}
		else if (Do == TEXT("OpRoll"))
		{
			Run.World.DebugOpRoll = (float)S.GetNumberField(TEXT("Value"));   // 指令几率与每跳几率那一掷（ER-6-11g c2）
		}
		else if (Do == TEXT("PromotionRoll"))
		{
			Run.World.DebugPromotionRoll = (float)S.GetNumberField(TEXT("Value"));   // 完美晋升那一掷（ER-6-11g b）
		}
		else if (Do == TEXT("Terrain"))
		{
			// 改一格（ER-6-11f b1 / g pre-2）：{"Do":"Terrain","Tile":[列,行],"Terrain":"湖泊","Feature":"冰","Elevation":"丘陵"}（各项可选）
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			FString Text;
			if (S.TryGetStringField(TEXT("Terrain"), Text))
			{
				ETerrainType Terrain = ETerrainType::Num;
				if (!XWData::FindEnumByName(Text, &GetTerrainId, Terrain)) { Run.Fail(Index, TEXT("unknown terrain")); return; }
				Run.World.GetMapMutable().SetTerrain(T, Terrain);
			}
			if (S.TryGetStringField(TEXT("Feature"), Text))
			{
				EFeatureType Feature = EFeatureType::Num;
				if (!XWData::FindEnumByName(Text, &GetFeatureId, Feature)) { Run.Fail(Index, TEXT("unknown feature")); return; }
				Run.World.GetMapMutable().SetFeature(T, Feature);
			}
			if (S.TryGetStringField(TEXT("Elevation"), Text))
			{
				EElevationType Elevation = EElevationType::Num;
				if (!XWData::FindEnumByName(Text, &GetElevationId, Elevation)) { Run.Fail(Index, TEXT("unknown relief")); return; }
				Run.World.GetMapMutable().SetElevation(T, Elevation);
			}
			int32 Plate = -1;   // 离板块边界多近 0 ~ 255（地震，2.0 落地 B8b）
			if (S.TryGetNumberField(TEXT("Plate"), Plate)) { Run.World.GetMapMutable().SetPlateProximity(T, (uint8)FMath::Clamp(Plate, 0, 255)); }
		}
		else if (Check == TEXT("Tile"))
		{
			// 一格现在的地貌、楼（2.0 落地 B8b）：{"Check":"Tile","Tile":[列,行],"Feature":"VolcanicSoil","Building":"Shrine"}；Building 写 None = 没有楼
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			FString Text;
			if (S.TryGetStringField(TEXT("Terrain"), Text))   // 地形（大招改地形，2.0 落地 B9-7）："Terrain":"Ocean"
			{
				const FString Got = GetTerrainId(Run.World.GetMap().GetTile(T).Terrain);
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("terrain expected %s, got %s"), *Text, *Got)); }
			}
			if (S.TryGetStringField(TEXT("Feature"), Text))
			{
				const FString Got = GetFeatureId(Run.World.GetMap().GetTile(T).Feature);
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("feature expected %s, got %s"), *Text, *Got)); }
			}
			if (S.TryGetStringField(TEXT("Building"), Text))
			{
				const FDistrict* D = Run.World.GetDistricts().Find(Run.World.GetDistricts().GetDistrictAt(T));
				const FString Got = D ? D->Building.ToString() : FString(TEXT("None"));
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("building expected %s, got %s"), *Text, *Got)); }
			}
		}
		else if (Do == TEXT("Work"))
		{
			// 派市民在一格干活（ER-6-11f b1）：{"Do":"Work","Who":"民","Tile":[列,行]}
			const FCityHandle CityH = Run.World.GetCities().GetCityOf(Run.Get(Who));
			FCity* City = Run.World.GetCities().Find(CityH);
			if (!City) { Run.Fail(Index, Who + TEXT(" is not in a city")); return; }
			City->WorkAssignments.Add(Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
		}
		else if (Do == TEXT("Treasury"))
		{
			// 直接写国库（ER-6-11f a）：{"Do":"Treasury","Civ":0,"Yield":"信仰","Value":20}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldId((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Civ or Yield in Treasury")); return; }
			XWHoldings::Set(Run.World, FHolder::Treasury(Run.CivList[CivIndex]), Yield, (float)S.GetNumberField(TEXT("Value")), TEXT("Scenario"));
		}
		else if (Do == TEXT("SetFaith"))
		{
			// 直接改信（ER-6-11e d）：{"Do":"SetFaith","Who":"甲","Civ":1}（-1 = 没信仰）；
			// 写了 "Degree" 就只把对那个文明主神的信仰度加减到这个数（5c，走 AddFaith：到 50 而且最高照样改信）
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return; }
			double Degree = 0.0;
			if (FC && S.TryGetNumberField(TEXT("Degree"), Degree))
			{
				XWStances::AddFaith(Run.World, Run.Get(Who), FC->PrimaryGod, (float)Degree - XWStances::GetFaith(Run.World, Run.Get(Who), FC->PrimaryGod), TEXT("Scenario"));
				return;
			}
			XWStances::SetBelief(Run.World, Run.Get(Who), FC ? FC->PrimaryGod : FGodHandle(), TEXT("Scenario"));   // 走立场入口（重做落地 1h）
		}
		else if (Do == TEXT("Preach"))
		{
			// 开始传教（ER-6-11e b）：{"Do":"Preach","Who":"甲","City":"乙城","Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NotEligible"), TEXT("NotUnlocked"), TEXT("NoCity"), TEXT("NotAdjacent"), TEXT("AlreadyActed") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)EPreachResult::Num, "EPreachResult name table must change together with the enum");
			const EPreachResult Got = XWMissionary::Start(Run.World, Run.Get(Who), City ? *City : FCityHandle());
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("preach: expected %s, got %s"), *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("Food"))
		{
			// 直接写存粮（玩家介入 B-d：饥饿改成死人后，缺粮的老场景先给够粮）：{"Do":"Food","City":"甲城","Value":999}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return; }
			C->FoodStockpile = (float)S.GetNumberField(TEXT("Value"));
		}
		else if (Do == TEXT("BaseHousing"))
		{
			// 直接写城心自带的住房（2.0 落地 B5-7 搬家：让一座城住满）：{"Do":"BaseHousing","City":"甲城","Value":4}；住房下一回合重算
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return; }
			C->BaseHousing = (float)S.GetNumberField(TEXT("Value"));
			C->Housing = XWCityGrowth::ComputeCityHousing(Run.World, *City);
		}
		else if (Do == TEXT("Governor"))
		{
			// 指定城主（ER-6-11e a）：{"Do":"Governor","City":"甲城","Who":"乙"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return; }
			XWGovernor::SetGovernor(Run.World, *City, Run.Get(Who), TEXT("Scenario"));
		}
		else if (Do == TEXT("YogStart"))
		{
			// 开局选首都（玩家介入 A-4a）：{"Do":"YogStart","Tile":[列,行] 或 "推荐"（推荐城址的第一个）,"Name":"城名","As":"主角的 Id","Expect":"可以"}；
			// 成了的话犹格文明接在文明序号最后、城按城名记
			const FString Name = S.GetStringField(TEXT("Name"));
			int32 Tile = TileAt(Run, S, TEXT("Tile"));
			FString TileText;
			if (S.TryGetStringField(TEXT("Tile"), TileText) && TileText == TEXT("Recommended"))
			{
				TArray<int32> Sites;
				XWYogStart::RecommendSites(Run.World, 1, Sites);
				Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
			}
			FCivilizationHandle Civ;
			const EYogStartResult Got = XWYogStart::Found(Run.World, Tile, Name, &Civ);
			FString Expect = GetYogStartResultId(EYogStartResult::Ok);
			S.TryGetStringField(TEXT("Expect"), Expect);
			if (Expect != GetYogStartResultId(Got)) { Run.Fail(Index, FString::Printf(TEXT("found capital expected '%s', got '%s'"), *Expect, GetYogStartResultName(Got))); return; }
			if (Got != EYogStartResult::Ok) { return; }
			Run.CivList.Add(Civ);
			Run.Cities.Add(Name, Run.World.GetCities().GetCapitalOf(Civ));
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, XWGovernor::GetMonarch(Run.World, Civ)); }
		}
		else if (Do == TEXT("YogChild"))
		{
			// 亚当在建首都时生下的第一人（2026-11-07 起自动生，D1-5）：{"Do":"YogChild","As":"Id"}
			const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(Run.World);
			FPersonHandle Child;
			Run.World.GetEntities().ForEachPerson([&Child, Yog, &Run](FPersonHandle H, const FPerson& P) { if (!Child.IsSet() && P.Civilization == Yog && XWKin::IsAdamChild(Run.World, H)) { Child = H; } });
			if (!Child.IsSet() && !Run.World.Adam.IsSet())   // 不是真开局就没有亚当这个人，认不出父母：取犹格之国开局时除主角外唯一的那个人（S3-50 删了 bAdamChild）
			{
				Run.World.GetEntities().ForEachPerson([&Child, Yog](FPersonHandle H, const FPerson& P) { if (!Child.IsSet() && P.Civilization == Yog && !P.bProtagonist) { Child = H; } });
			}
			if (!Child.IsSet()) { Run.Fail(Index, TEXT("Adam bore nobody when the capital was founded")); return; }
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, Child); }
		}
		else if (Do == TEXT("Nest"))
		{
			// 在一格直接建巢穴（d4-d）：{"Do":"Nest","Tile":[列,行],"Mother":"母","Scout":"探"}（后两项给巢母、斥候起场景名）
			const int32 N = XWMonsters::CreateNest(Run.World, TileAt(Run, S, TEXT("Tile")));
			if (N == INDEX_NONE) { Run.Fail(Index, TEXT("nest cannot be built")); return; }
			FString Name;
			if (S.TryGetStringField(TEXT("Mother"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Mother); }
			if (S.TryGetStringField(TEXT("Scout"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Scout); }
		}
		else if (Do == TEXT("SeedNests"))
		{
			// 按规则刷巢穴（看不见的格、离城、离别的巢）：Count；Expect = 应刷出几个（不写 = Count）
			const int32 Count = (int32)S.GetNumberField(TEXT("Count"));
			int32 Want = Count;
			S.TryGetNumberField(TEXT("Expect"), Want);
			const int32 Got = XWMonsters::SpawnNests(Run.World, Count);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("spawn nests: expected %d, got %d"), Want, Got)); }
		}
		else if (Do == TEXT("Pillage"))
		{
			// 直接把一格的改良标成已破坏（d4-c2）
			if (!XWImprove::Pillage(Run.World, TileAt(Run, S, TEXT("Tile")))) { Run.Fail(Index, TEXT("this tile has no intact improvement to pillage")); }
		}
		else if (Do == TEXT("Mark"))
		{
			// 记下所有人此刻的神性，之后 Divinity 检查可以写 BelowMark / AboveMark
			for (const TPair<FString, FPersonHandle>& P : Run.People)
			{
				if (const FPerson* Person = Run.World.GetEntities().FindPerson(P.Value)) { Run.Marks.Add(P.Key, Person->GetHeldDivinity()); }
			}
			// 顺带记下各城产出、成长所需食物、两两之间的商路金币（ER-6-11f b1）
			for (const TPair<FString, FCityHandle>& C : Run.Cities)
			{
				const FYields Y = XWCityYields::ComputeCityYields(Run.World, C.Value);
				for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { Run.Marks.Add(FString::Printf(TEXT("#CityYield%s%s"), *C.Key, GetYieldId((EYieldType)I)), Y.Values[I]); }
				Run.Marks.Add(TEXT("#Growth") + C.Key, FoodToGrow(Run, C.Value));
				for (const TCHAR* Stat : CityStatNames()) { Run.Marks.Add(FString::Printf(TEXT("#City%s%s"), Stat, *C.Key), CityStat(Run, C.Value, Stat)); }
				for (const TPair<FString, FCityHandle>& D : Run.Cities)
				{
					if (D.Value != C.Value) { Run.Marks.Add(FString::Printf(TEXT("#Route%s>%s"), *C.Key, *D.Key), XWTrade::GetRouteGold(Run.World, C.Value, D.Value)); }
				}
			}
			for (const TPair<FString, FPersonHandle>& Pp : Run.People)   // 人的几项数（ER-6-11f b3）
			{
				if (!Run.World.GetEntities().FindPerson(Pp.Value)) { continue; }
				for (const TCHAR* Stat : PersonStatNames()) { Run.Marks.Add(FString(TEXT("#Person")) + Stat + Pp.Key, PersonStat(Run, Pp.Value, Stat)); }
			}
			// 顺带记下各文明国库（d4-d：Treasury 检查用）
			for (int32 C = 0; C < Run.CivList.Num(); ++C)
			{
				const FCivilization* Civ = Run.World.GetEntities().FindCivilization(Run.CivList[C]);
				if (!Civ) { continue; }
				for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { Run.Marks.Add(FString::Printf(TEXT("#Treasury%d%s"), C, GetYieldId((EYieldType)Y)), XWHoldings::Get(Run.World, FHolder::Treasury(Run.CivList[C]), (EYieldType)Y)); }
			}
		}
		else if (Do == TEXT("SaveLoad"))
		{
			// 存档读回：写进内存、清掉术式状态、再读回来
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			if (!Run.World.SerializeState(Writer)) { Run.Fail(Index, TEXT("save failed")); return; }
			Run.World.Effects.Reset();
			FMemoryReader Reader(Bytes);
			if (!Run.World.SerializeState(Reader) || Reader.IsError()) { Run.Fail(Index, TEXT("load failed")); }
		}
		else if (Do == TEXT("LeafDrop"))
		{
			XWExploration::DropLeaves(Run.World);   // 理性之树当场落一批（2.0 落地 B2-5）
		}
		else if (Do == TEXT("Report"))
		{
			Report(Run, Index);
		}
		else if (Do == TEXT("EndTurn"))
		{
			int32 Times = 1, Every = 0;
			S.TryGetNumberField(TEXT("Times"), Times);
			S.TryGetNumberField(TEXT("ReportEvery"), Every);   // 沙盘：每过几年打一次读数（数值统一调 T2）
			for (int32 I = 0; I < Times; ++I)
			{
				Run.World.AdvanceTurn();
				if (Every > 0 && (I + 1) % Every == 0) { Report(Run, Index); }
			}
		}
		else if (Check == TEXT("Queue"))
		{
			// 这个人所在区域的出手队列与正轮到的人
			const FString Of = S.GetStringField(TEXT("Of"));
			int32 Z = XWBattleState::FindZoneOf(Run.World, Run.Get(Of));
			if (const FCityHandle* OfCity = Run.Cities.Find(Of))
			{
				for (int32 I = 0; I < Run.World.BattleZones.Num() && Z == INDEX_NONE; ++I) { if (Run.World.BattleZones[I].Cities.Contains(*OfCity)) { Z = I; } }
			}
			if (Z == INDEX_NONE) { Run.Fail(Index, S.GetStringField(TEXT("Of")) + TEXT(" is not in any battle area")); return; }
			const FBattleZone& Zone = Run.World.BattleZones[Z];
			// 城那一格写城名
			auto EntryName = [&Run, &Zone](int32 I)
			{
				for (const TPair<FString, FCityHandle>& C : Run.Cities) { if (C.Value == Zone.CityAt(I)) { return C.Key; } }
				return Run.NameOf(Zone.Order[I]);
			};
			FString Actual;
			for (int32 I = 0; I < Zone.Order.Num(); ++I) { Actual += (Actual.IsEmpty() ? TEXT("") : TEXT(" ")) + EntryName(I); }
			const TArray<TSharedPtr<FJsonValue>>* Order = nullptr;
			if (S.TryGetArrayField(TEXT("Order"), Order))
			{
				FString Want;
				for (const TSharedPtr<FJsonValue>& V : *Order) { Want += (Want.IsEmpty() ? TEXT("") : TEXT(" ")) + V->AsString(); }
				if (Want != Actual) { Run.Fail(Index, FString::Printf(TEXT("queue expected '%s', got '%s'"), *Want, *Actual)); }
			}
			FString Current;
			if (S.TryGetStringField(TEXT("Current"), Current))
			{
				const FPersonHandle Now = XWBattle::GetCurrentActor(Run.World, Z);
				const FString Got = Now.IsSet() ? EntryName(Zone.Cursor) : TEXT("(done)");
				if (Got != Current) { Run.Fail(Index, FString::Printf(TEXT("current turn expected '%s', got '%s' (queue %s)"), *Current, *Got, *Actual)); }
			}
		}
		else if (Check == TEXT("Zones"))
		{
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Run.World.BattleZones.Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("battle areas expected %d, got %d"), Want, Run.World.BattleZones.Num())); }
		}
		else if (Check == TEXT("PersonaTag"))
		{
			// 角色词条（2.0 落地 B3-9，B6 加的场景）：{"Check":"PersonaTag","Who":"人","Tag":"Origin.Royal","Has":true}
			bool bHas = true;
			S.TryGetBoolField(TEXT("Has"), bHas);
			const FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			if (!P || P->PersonaTags.Contains(Tag) != bHas) { Run.Fail(Index, FString::Printf(TEXT("%s persona tag %s expected %d"), *Who, *Tag.ToString(), bHas ? 1 : 0)); }
		}
		else if (Check == TEXT("Acquaintances"))
		{
			// 熟人圈（2.0 落地 B4-1，B6 加的场景）：他对活人、没有身份的条目几条——{"Check":"Acquaintances","Who":"人","AtMost":50,"AtLeast":50}
			int32 Got = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(Run.World, FNetNode::Of(Run.Get(Who))))
			{
				for (const FRelationTie& Tie : Book->Ties)
				{
					if (Tie.Target.Kind == ENetNodeKind::Person && Tie.Labels.Num() == 0 && Run.World.GetEntities().FindPerson(Tie.Target.AsPerson())) { ++Got; }
				}
			}
			int32 Bound = 0;
			if (S.TryGetNumberField(TEXT("AtMost"), Bound) && Got > Bound) { Run.Fail(Index, FString::Printf(TEXT("%s acquaintances %d, expected at most %d"), *Who, Got, Bound)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), Bound) && Got < Bound) { Run.Fail(Index, FString::Printf(TEXT("%s acquaintances %d, expected at least %d"), *Who, Got, Bound)); }
		}
		else if (Check == TEXT("Family"))
		{
			// 家族（重做落地第 2 步收尾）：{"Check":"Family","Who":"人","Founder":"始祖","Head":"族长"}；{"Check":"Family","Who":"人","None":true} = 不在家族里
			const FNetNode Family = XWFamily::GetFamily(Run.World, Run.Get(Who));
			const FNetOrganization* Org = XWNetwork::FindOrganization(Run.World, Family);
			bool bNone = false;
			if (S.TryGetBoolField(TEXT("None"), bNone) && bNone)
			{
				if (Org) { Run.Fail(Index, FString::Printf(TEXT("%s expected no family, got %s"), *Who, *Org->Name)); }
				return;
			}
			if (!Org) { Run.Fail(Index, Who + TEXT(" has no family")); return; }
			FString Want;
			if (S.TryGetStringField(TEXT("Founder"), Want) && Org->Founder != Run.Get(Want))
			{
				Run.Fail(Index, FString::Printf(TEXT("%s family founder expected %s, got %s"), *Who, *Want, *XWNetwork::GetNodeName(Run.World, FNetNode::Of(Org->Founder))));
			}
			if (S.TryGetStringField(TEXT("Head"), Want))
			{
				const FPersonHandle Head = XWFamily::GetFamilyHead(Run.World, Family);
				if (Head != Run.Get(Want)) { Run.Fail(Index, FString::Printf(TEXT("%s family head expected %s, got %s"), *Who, *Want, Head.IsSet() ? *XWNetwork::GetNodeName(Run.World, FNetNode::Of(Head)) : TEXT("none"))); }
			}
		}
		else if (Check == TEXT("Downed") || Check == TEXT("Dead") || Check == TEXT("OnMap"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FPerson* P = Run.Person(Who);
			const bool bGot = Check == TEXT("Dead") ? P == nullptr
				: !P ? false
				: Check == TEXT("Downed") ? P->IsIncapacitated()
				: P->IsOnMap();
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected %s, got %s"), *Who, *Check, bWant ? TEXT("yes") : TEXT("no"), bGot ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("Status"))
		{
			// 身上有没有带这个标签（状态名，或修改属性时的属性名）的效果；Turns = 剩余回合
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			FString From;   // 可选：只认这个人挂的（ER-6-11g c2）
			S.TryGetStringField(TEXT("From"), From);
			FString FilterText;   // 可选：伤害类型（ER-6-11g c3c）
			S.TryGetStringField(TEXT("Filter"), FilterText);
			const FEffectInstance* Found = nullptr;
			for (const FEffectInstance& E : Run.World.Effects.GetAll())
			{
				if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag) && (From.IsEmpty() || E.Source == Run.Get(From))
					&& (FilterText.IsEmpty() || FilterText == GetDamageFilterId(E.Filter))) { Found = &E; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s status '%s' expected %s, got %s"), *Who, *Tag.ToString(), bWant ? TEXT("present") : TEXT("absent"), Found ? TEXT("present") : TEXT("absent"))); return; }
			int32 Turns = 0;
			if (Found && S.TryGetNumberField(TEXT("Turns"), Turns) && Found->RemainingRounds != Turns)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' turns left expected %d, got %d"), *Who, *Tag.ToString(), Turns, Found->RemainingRounds));
			}
			int32 Stacks = 0;   // 层数（ER-6-11g c3c）
			if (Found && S.TryGetNumberField(TEXT("Stacks"), Stacks) && FMath::Max(1, Found->StackCount) != Stacks)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' stacks expected %d, got %d"), *Who, *Tag.ToString(), Stacks, Found->StackCount));
			}
			double Magnitude = 0.0;   // 效果数值 ±0.001（ER-6-11g c1：看投射）
			if (Found && S.TryGetNumberField(TEXT("Magnitude"), Magnitude) && !FMath::IsNearlyEqual(Found->Magnitude, (float)Magnitude, 0.001f))
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' value expected %.4f, got %.4f"), *Who, *Tag.ToString(), (float)Magnitude, Found->Magnitude));
			}
		}
		else if (Check == TEXT("Report"))
		{
			// 上一次 Cast 的执行报告：Executed / NotWired / NoTarget
			for (const TPair<FString, int32> Want : { TPair<FString, int32>(TEXT("Executed"), Run.LastCast.Executed),
				TPair<FString, int32>(TEXT("NotWired"), Run.LastCast.NotWired), TPair<FString, int32>(TEXT("NoTarget"), Run.LastCast.NoTarget) })
			{
				int32 Value = 0;
				if (S.TryGetNumberField(Want.Key, Value) && Value != Want.Value)
				{
					Run.Fail(Index, FString::Printf(TEXT("execution report %s expected %d, got %d (%s)"), *Want.Key, Value, Want.Value, *Run.LastCast.ToString()));
				}
			}
		}
		else if (Check == TEXT("LastAct"))
		{
			// 上一次出手：Fired / Prepared（术式名，不看顺序）、Target（普攻实际打到谁）、CoveredBy、Countered
			auto Names = [](const TArray<FName>& Ids)
			{
				TArray<FString> Out;
				for (FName Id : Ids) { Out.Add(Id.ToString()); }   // 场景写术式 Id（日语版 T-1e）
				Out.Sort();
				return FString::Join(Out, TEXT(" "));
			};
			const TArray<FName>* Lists[2] = { &Run.LastAct.Fired, &Run.LastAct.Prepared };
			const TCHAR* Keys[2] = { TEXT("Fired"), TEXT("Prepared") };
			for (int32 K = 0; K < 2; ++K)
			{
				const TArray<TSharedPtr<FJsonValue>>* Want = nullptr;
				if (!S.TryGetArrayField(Keys[K], Want)) { continue; }
				TArray<FString> W;
				for (const TSharedPtr<FJsonValue>& V : *Want) { W.Add(V->AsString()); }
				W.Sort();
				const FString WantText = FString::Join(W, TEXT(" ")), Got = Names(*Lists[K]);
				if (WantText != Got) { Run.Fail(Index, FString::Printf(TEXT("action %s expected '%s', got '%s'"), Keys[K], *WantText, *Got)); }
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text) && Run.NameOf(Run.LastAct.Attack.Target) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("basic attack expected to hit '%s', got '%s'"), *Text, *Run.NameOf(Run.LastAct.Attack.Target)));
			}
			if (S.TryGetStringField(TEXT("CoveredBy"), Text) && Run.NameOf(Run.LastAct.CoveredBy) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("cover expected '%s', got '%s'"), *Text, *Run.NameOf(Run.LastAct.CoveredBy)));
			}
			double AttackDamage = 0.0;   // 普攻实际落下的伤害（被规避 = 0）
			if (S.TryGetNumberField(TEXT("Damage"), AttackDamage) && !FMath::IsNearlyEqual(Run.LastAct.Attack.Damage, (float)AttackDamage, 0.01f))
			{
				Run.Fail(Index, FString::Printf(TEXT("basic attack damage expected %.2f, got %.2f"), AttackDamage, Run.LastAct.Attack.Damage));
			}
			bool bCountered = false;
			if (S.TryGetBoolField(TEXT("Countered"), bCountered) && (Run.LastAct.CounterDamage > 0.0f) != bCountered)
			{
				Run.Fail(Index, FString::Printf(TEXT("counter expected %s, got %s (%.2f)"), bCountered ? TEXT("present") : TEXT("absent"), Run.LastAct.CounterDamage > 0.0f ? TEXT("present") : TEXT("absent"), Run.LastAct.CounterDamage));
			}
		}
		else if (Check == TEXT("Less"))
		{
			// Who 的神性比 Than 少
			const FString Than = S.GetStringField(TEXT("Than"));
			const FPerson* P = Run.Person(Who);
			const FPerson* Q = Run.Person(Than);
			if (!P || !Q) { Run.Fail(Index, TEXT("the person in Less is gone")); return; }
			if (!(P->GetHeldDivinity() < Q->GetHeldDivinity()))
			{
				Run.Fail(Index, FString::Printf(TEXT("expected %s divinity (%.2f) less than %s (%.2f)"), *Who, P->GetHeldDivinity(), *Than, Q->GetHeldDivinity()));
			}
		}
		else if (Check == TEXT("City"))
		{
			// 城：Exists（还在不在）、Civ（归哪个文明序号）、Capital（是不是首都）
			const FCityHandle* Handle = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = Handle ? Run.World.GetCities().Find(*Handle) : nullptr;
			bool bWant = true;
			if (S.TryGetBoolField(TEXT("Exists"), bWant) && (City != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s"), bWant ? TEXT("to exist") : TEXT("to be gone"))); return; }
			if (!City) { return; }
			int32 Civ = -1;
			if (S.TryGetNumberField(TEXT("Civ"), Civ) && (!Run.CivList.IsValidIndex(Civ) || City->Civilization != Run.CivList[Civ])) { Run.Fail(Index, FString::Printf(TEXT("city expected to belong to civ %d"), Civ)); }
			if (S.TryGetBoolField(TEXT("Capital"), bWant) && City->bIsCapital != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s the capital"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			if (S.TryGetBoolField(TEXT("Unclaimed"), bWant) && City->bUnclaimed != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s ownerless"), bWant ? TEXT("to be") : TEXT("not to be"))); }   // R8
			if (S.TryGetBoolField(TEXT("Faithless"), bWant) && City->bFaithless != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s faithless"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			if (S.HasField(TEXT("Center")))   // 城心在哪一格（万门归一，2.0 落地 B9-6b）："Center":[列,行]
			{
				const int32 Want = TileAt(Run, S, TEXT("Center"));
				if (City->CenterTile != Want) { Run.Fail(Index, FString::Printf(TEXT("city center expected %d, got %d"), Want, City->CenterTile)); }
				if (Run.World.GetCities().GetTileOwner(City->CenterTile) != *Handle) { Run.Fail(Index, TEXT("city center tile is not owned by the city")); }
			}
			int32 Pop = 0;   // 人口（2.0 落地 B5-7、B5-8）
			if (S.TryGetNumberField(TEXT("Population"), Pop) && City->GetPopulation() != Pop) { Run.Fail(Index, FString::Printf(TEXT("city population expected %d, got %d"), Pop, City->GetPopulation())); }
		}
		else if (Check == TEXT("Civ"))
		{
			// 人属于哪个文明序号（-1 = 没文明）；文明本身还在不在：CivExists + Civ 序号
			int32 Want = -1;
			S.TryGetNumberField(TEXT("Civ"), Want);
			if (S.HasField(TEXT("CivExists")))
			{
				const bool bExists = Run.CivList.IsValidIndex(Want) && Run.World.GetEntities().FindCivilization(Run.CivList[Want]) != nullptr;
				if (bExists != S.GetBoolField(TEXT("CivExists"))) { Run.Fail(Index, FString::Printf(TEXT("civ %d expected %s"), Want, S.GetBoolField(TEXT("CivExists")) ? TEXT("to exist") : TEXT("to be gone"))); }
				return;
			}
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return; }
			const bool bOk = Want < 0 ? !P->Civilization.IsSet() : (Run.CivList.IsValidIndex(Want) && P->Civilization == Run.CivList[Want]);
			if (!bOk) { Run.Fail(Index, FString::Printf(TEXT("%s expected to belong to civ %d"), *Who, Want)); }
		}
		else if (Check == TEXT("Stock"))
		{
			// 文明库存（d4-b）：Resource 写资源 Id，或 Class 写「奇珍」/「战略」（合计）；Is / AtLeast / AtMost
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, FString::Printf(TEXT("no civ %d"), CivIndex)); return; }
			float Have = 0.0f;
			FString Resource, Class;
			if (S.TryGetStringField(TEXT("Resource"), Resource)) { Have = Civ->GetStockpile(FName(*Resource)); }
			else if (S.TryGetStringField(TEXT("Class"), Class))
			{
				const EResourceClass Want = Class == TEXT("Luxury") ? EResourceClass::Luxury : EResourceClass::Strategic;
				for (const TPair<FName, float>& P : Civ->ResourceStockpile)
				{
					const FResourceDefinition* R = XWResources::Find(P.Key);
					if (R && R->Class == Want) { Have += P.Value; }
				}
			}
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Is"), V) && !FMath::IsNearlyEqual(Have, (float)V, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected %.2f, got %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), V) && Have < V - 0.01) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected at least %.2f, got %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtMost"), V) && Have > V + 0.01) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected at most %.2f, got %.2f"), *Resource, *Class, V, Have)); }
		}
		else if (Check == TEXT("Nest"))
		{
			// 巢穴（d4-d）：Count（总数）；或 Index + Raiding / Members（斥候 + 袭击者）/ Target（城名）/ Habitat（林沼 / 原野 / 丘陵 / 各处）
			double Count = 0.0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Run.World.MonsterNests.Num() != (int32)Count) { Run.Fail(Index, FString::Printf(TEXT("nests expected %d, got %d"), (int32)Count, Run.World.MonsterNests.Num())); return; }
			int32 N = INDEX_NONE;
			if (!S.TryGetNumberField(TEXT("Index"), N)) { return; }
			if (!Run.World.MonsterNests.IsValidIndex(N)) { Run.Fail(Index, FString::Printf(TEXT("no nest #%d"), N)); return; }
			const FMonsterNest& Nest = Run.World.MonsterNests[N];
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Raiding"), bWant) && Nest.bRaiding != bWant) { Run.Fail(Index, FString::Printf(TEXT("nest expected %s raiding"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			int32 Members = 0;
			if (S.TryGetNumberField(TEXT("Members"), Members) && Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0) != Members)
			{
				Run.Fail(Index, FString::Printf(TEXT("nest members expected %d, got %d"), Members, Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0)));
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text))
			{
				const FCityHandle* City = Run.Cities.Find(Text);
				if (!City || Nest.Target != *City) { Run.Fail(Index, TEXT("nest target city is not ") + Text); }
			}
			if (S.TryGetStringField(TEXT("Habitat"), Text) && Text != GetMonsterHabitatId(Nest.Habitat)) { Run.Fail(Index, FString::Printf(TEXT("nest terrain expected %s, got %s"), *Text, GetMonsterHabitatName(Nest.Habitat))); }
		}
		else if (Check == TEXT("Monster"))
		{
			// 一格上站着的怪物（d4-e）：Tile；Is（有没有）、NamePrefix（名字开头）、Blood（血上限 ±0.01）
			const int32 Tile = TileAt(Run, S, TEXT("Tile"));
			const FPerson* Found = nullptr;
			for (FPersonHandle H : Run.World.GetOccupancy().GetPeopleAt(Tile))
			{
				const FPerson* P = Run.World.GetEntities().FindPerson(H);
				if (P && P->IsMonster()) { Found = P; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile expected %s monster"), bWant ? TEXT("a") : TEXT("no"))); return; }
			if (!Found) { return; }
			FString Prefix;
			if (S.TryGetStringField(TEXT("NamePrefix"), Prefix) && !Found->Name.StartsWith(Prefix)) { Run.Fail(Index, FString::Printf(TEXT("monster name expected to start with %s, got %s"), *Prefix, *Found->Name)); }
			double Blood = 0.0;
			if (S.TryGetNumberField(TEXT("Blood"), Blood) && !FMath::IsNearlyEqual(Found->MonsterMaxBlood, (float)Blood, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("monster max HP expected %.2f, got %.2f"), Blood, Found->MonsterMaxBlood)); }
		}
		else if (Check == TEXT("Faith"))
		{
			// 信谁（ER-6-11e b）：Who、Civ（信那个文明的神；-1 = 没信仰）
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = Want >= 0 && Run.CivList.IsValidIndex(Want) ? Run.World.GetEntities().FindCivilization(Run.CivList[Want]) : nullptr;
			const FGodHandle WantGod = FC ? FC->PrimaryGod : FGodHandle();
			if (!P || P->MainGod != WantGod) { Run.Fail(Index, FString::Printf(TEXT("%s expected to follow civ %d's god"), *Who, Want)); }
		}
		else if (Check == TEXT("CityYieldGain"))
		{
			// 城市产出比 Mark 时多了多少（ER-6-11f b1）：City、Yield、Gain
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldId((EYieldType)I)) { Yield = (EYieldType)I; } }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#CityYield%s%s"), *CityName, *Name));
			if (!City || Yield == EYieldType::Num || !Marked) { Run.Fail(Index, TEXT("bad CityYieldGain or no Mark")); return; }
			const float Gain = XWCityYields::ComputeCityYields(Run.World, *City).Get(Yield) - *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected +%.2f, got +%.2f"), *CityName, *Name, Want, Gain)); }
		}
		else if (Check == TEXT("VaultAppeasements"))
		{
			// 文明首都库里有几件安抚物（ER-6-11g pre-1）：Civ、Is；可选 Kind（只数这一种）
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText);
			const FAppeasementKindDef* Kind = bKind ? XWAppeasementKinds::Find(FName(*KindText)) : nullptr;
			if (bKind && !Kind) { Run.Fail(Index, TEXT("no such appeasement: ") + KindText); return; }
			FString TierText;   // 可选 Tier（普通 / 优秀 …）
			EAppeasementTier Tier = EAppeasementTier::Common;
			const bool bTier = S.TryGetStringField(TEXT("Tier"), TierText) && XWData::FindEnumByName(TierText, &GetAppeasementTierId, Tier);
			TArray<FItemHandle> Stock;
			if (Capital.IsSet()) { XWItems::GetStoredIn(Run.World, Capital, Stock); }
			int32 Count = 0;
			for (FItemHandle H : Stock)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Def && Def->Category == XWItems::GetAppeasementCategory() && (!Kind || It->DefId == Kind->Id) && (!bTier || It->Tier == (uint8)Tier)) { ++Count; }
			}
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("capital stock appeasements expected %d, got %d"), Want, Count)); }
		}
		else if (Check == TEXT("AppeasementKinds"))
		{
			// 种类表（ER-6-11g pre-1）：Count；Names（这几种都在，且都有物品定义）
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (XWAppeasementKinds::GetAll().Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("appeasement kinds expected %d, got %d"), Want, XWAppeasementKinds::GetAll().Num())); }
			for (const FAppeasementKindDef& K : XWAppeasementKinds::GetAll())
			{
				const FItemDef* Def = XWItems::FindDef(K.Id);
				if (!Def || Def->Category != XWItems::GetAppeasementCategory() || Def->DisplayName != K.Name) { Run.Fail(Index, TEXT("appeasement has no item definition: ") + K.Name); }
			}
		}
		else if (Check == TEXT("CityStatGain") || Check == TEXT("CityStatRatio"))
		{
			// 城的一项数比 Mark 时（ER-6-11f b2）：City、Stat（安宁 / 忠诚 / 住房 / 城界文化 / 交战恢复 / 修复 / 城墙减伤）、Gain 或 Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#City%s%s"), *Stat, *CityName));
			if (!City || !Marked) { Run.Fail(Index, TEXT("bad CityStat or no Mark: ") + Stat); return; }
			const float Now = CityStat(Run, *City, *Stat);
			if (Check == TEXT("CityStatGain"))
			{
				const float Want = (float)S.GetNumberField(TEXT("Gain"));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected +%.3f, got +%.3f"), *CityName, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = (float)S.GetNumberField(TEXT("Ratio"));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected x%.3f, got x%.3f"), *CityName, *Stat, Want, Ratio)); }
			}
		}
		else if (Check == TEXT("PersonStatGain") || Check == TEXT("PersonStatRatio"))
		{
			// 人的一项数比 Mark 时（ER-6-11f b3）：Who、Stat（见 PersonStatNames）、Gain 或 Ratio
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const float* Marked = Run.Marks.Find(TEXT("#Person") + Stat + Who);
			const FPersonHandle H = Run.Get(Who);
			if (!Marked || !H.IsSet()) { Run.Fail(Index, TEXT("bad PersonStat or no Mark: ") + Stat); return; }
			const float Now = PersonStat(Run, H, Stat);
			if (Check == TEXT("PersonStatGain"))
			{
				const float Want = (float)S.GetNumberField(TEXT("Gain"));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected +%.3f, got +%.3f"), *Who, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = (float)S.GetNumberField(TEXT("Ratio"));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected x%.3f, got x%.3f"), *Who, *Stat, Want, Ratio)); }
			}
		}
		else if (Check == TEXT("FoodToGrowRatio"))
		{
			// 成长所需食物是 Mark 时的几倍（ER-6-11f b1）：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(TEXT("#Growth") + CityName);
			if (!City || !Marked || *Marked <= 0.0f) { Run.Fail(Index, TEXT("bad FoodToGrowRatio or no Mark")); return; }
			const float Ratio = FoodToGrow(Run, *City) / *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' food to grow expected x%.3f, got x%.3f"), *CityName, Want, Ratio)); }
		}
		else if (Check == TEXT("RouteGoldGain"))
		{
			// 商路金币比 Mark 时多了多少（ER-6-11f b1）：From、To、Gain
			const FString From = S.GetStringField(TEXT("From")), To = S.GetStringField(TEXT("To"));
			const FCityHandle* A = Run.Cities.Find(From);
			const FCityHandle* Bc = Run.Cities.Find(To);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#Route%s>%s"), *From, *To));
			if (!A || !Bc || !Marked) { Run.Fail(Index, TEXT("bad RouteGoldGain or no Mark")); return; }
			const float Gain = XWTrade::GetRouteGold(Run.World, *A, *Bc) - *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("trade route %s->%s gold expected +%.2f, got +%.2f"), *From, *To, Want, Gain)); }
		}
		else if (Check == TEXT("Events"))
		{
			// 玩家事件（A-5）：{"Check":"Events","Civ":0,"Kind":"Idle","Count":1}——这个文明现在这一种事件有几件
			int32 CivIndex = 0, Want = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			S.TryGetNumberField(TEXT("Count"), Want);
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			TArray<FPlayerEvent> Events;
			if (Run.CivList.IsValidIndex(CivIndex)) { XWPlayerEvents::Collect(Run.World, Run.CivList[CivIndex], Events); }
			const int32 Got = Events.FilterByPredicate([Kind](const FPlayerEvent& E) { return E.Kind == Kind; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("event '%s' expected %d, got %d"), *Kind.ToString(), Want, Got)); }
		}
		else if (Check == TEXT("Yog"))
		{
			// 犹格开局（A-4a）：{"Check":"Yog","City":"城名","Hero":"主角 Id","Child":"亚当之子 Id（可省）"}——由玩家操控、只有这一座城且是首都、
			// 文明名 = 城名、主角在城里且是城主和王（律令之前也是）；亚当之子在城外、离市中心 1 ~ 2 格、属于犹格文明、理性容量在模板范围里
			const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(Run.World);
			const FCivilization* CivData = Run.World.GetEntities().FindCivilization(Civ);
			if (!CivData) { Run.Fail(Index, TEXT("no Yog civ")); return; }
			const FString CityName = S.GetStringField(TEXT("City"));
			TArray<FCityHandle> Owned;
			Run.World.GetCities().GetCitiesOf(Civ, Owned);
			const FCity* City = Owned.Num() == 1 ? Run.World.GetCities().Find(Owned[0]) : nullptr;
			if (!City) { Run.Fail(Index, FString::Printf(TEXT("Yog civ expected exactly one city, got %d"), Owned.Num())); return; }
			if (!Run.World.IsPlayerControlled(Civ)) { Run.Fail(Index, TEXT("Yog civ expected to be player-controlled")); }
			if (!City->bIsCapital) { Run.Fail(Index, TEXT("that city expected to be the capital")); }
			if (City->Name != CityName || CivData->Name != CityName) { Run.Fail(Index, FString::Printf(TEXT("city name '%s' and civ name '%s' expected both '%s'"), *City->Name, *CivData->Name, *CityName)); }
			const FPersonHandle Hero = Run.Get(S.GetStringField(TEXT("Hero")));
			const FPerson* HeroP = Run.World.GetEntities().FindPerson(Hero);
			if (!HeroP || HeroP->Name != XWYogStart::GetProtagonist().Name) { Run.Fail(Index, TEXT("protagonist expected to be the one in Protagonist.json")); }
			if (Run.World.GetCities().GetCityOf(Hero) != Owned[0]) { Run.Fail(Index, TEXT("protagonist expected in the capital")); }
			if (XWGovernor::GetGovernor(Run.World, *City) != Hero || XWGovernor::GetMonarch(Run.World, Civ) != Hero) { Run.Fail(Index, TEXT("protagonist expected to be capital governor and king")); }
			FString ChildId;
			if (S.TryGetStringField(TEXT("Child"), ChildId))
			{
				const FPerson* ChildP = Run.Person(ChildId);
				if (!ChildP) { Run.Fail(Index, ChildId + TEXT(" is gone")); return; }
				const int32 Dist = ChildP->IsOnMap() ? Run.World.GetGrid().GetDistance(ChildP->TileIndex, City->CenterTile) : -1;
				if (Dist < 1 || Dist > 2) { Run.Fail(Index, FString::Printf(TEXT("Child of Adam expected outside the city 1 ~ 2 tiles from center, got %d"), Dist)); }
				if (ChildP->Civilization != Civ) { Run.Fail(Index, TEXT("Child of Adam expected to belong to Yog civ")); }
				if (ChildP->ReasonCapacity < 2000.0f || ChildP->ReasonCapacity > 2800.0f) { Run.Fail(Index, FString::Printf(TEXT("Child of Adam reason capacity expected 2000 ~ 2800, got %.0f"), ChildP->ReasonCapacity)); }
			}
		}
		else if (Check == TEXT("InCity"))
		{
			// Who 是不是某座城的市民（ER-6-11e d）：City；Is
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = CityH && Run.World.GetCities().GetCityOf(Run.Get(Who)) == *CityH;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %sto be in that city"), *Who, bWant ? TEXT("") : TEXT("not "))); }
		}
		else if (Check == TEXT("CityFaith"))
		{
			// 城里信某文明的神的人数（ER-6-11e c）：City、Civ、Count；或 Majority（主流是不是那位神；Civ = -1 表示没有主流）
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("no such city")); return; }
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FGodHandle God = FC ? FC->PrimaryGod : FGodHandle();
			int32 Count = 0;
			for (FPersonHandle H : City->Citizens) { const FPerson* P = Run.World.GetEntities().FindPerson(H); if (P && God.IsSet() && P->MainGod == God) { ++Count; } }
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Count"), Want) && Count != Want) { Run.Fail(Index, FString::Printf(TEXT("followers of civ %d's god in city expected %d, got %d"), CivIndex, Want, Count)); }
			bool bMajority = false;
			if (S.TryGetBoolField(TEXT("Majority"), bMajority) && (XWMissionary::GetMajorityGod(Run.World, *CityH) == God) != bMajority) { Run.Fail(Index, FString::Printf(TEXT("majority faith expected %s civ %d's god"), bMajority ? TEXT("to be") : TEXT("not to be"), CivIndex)); }
		}
		else if (Check == TEXT("Preaching"))
		{
			// 传教进度（ER-6-11e b）：Who、Turns（-1 = 没在传）
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Turns"));
			const int32 Got = P && P->PreachCity.IsSet() ? P->PreachTurns : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s preach progress expected %d, got %d"), *Who, Want, Got)); }
		}
		else if (Check == TEXT("Resist") || Check == TEXT("Preach"))
		{
			// 对外神的抵御（5c，取代守信）/ 布道（ER-6-11e a）：Who、Is
			const float Got = Check == TEXT("Resist") ? XWMissionary::GetFaithResist(Run.World, Run.Get(Who), FGodHandle()) : XWMissionary::GetPreach(Run.World, Run.Get(Who));
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected %.2f, got %.2f"), *Who, *Check, Want, Got)); }
		}
		else if (Check == TEXT("NestsHidden"))
		{
			// 每个巢穴都在所有文明看不见的格、离任何城 ≥ NestMinCityDistance
			TArray<FCivilizationHandle> Civs;
			Run.World.GetEntities().GetAllCivilizations(Civs);
			TArray<FCityHandle> Cities;
			Run.World.GetCities().GetAllCities(Cities);
			for (const FMonsterNest& Nest : Run.World.MonsterNests)
			{
				for (FCivilizationHandle Civ : Civs)
				{
					const FCivilizationKnowledge* K = Run.World.GetKnowledge(Civ);
					if (K && K->IsVisible(Nest.Tile)) { Run.Fail(Index, FString::Printf(TEXT("nest at tile %d is visible to some civ"), Nest.Tile)); }
				}
				for (FCityHandle H : Cities)
				{
					const FCity* City = Run.World.GetCities().Find(H);
					if (City && Run.World.GetGrid().GetDistance(City->CenterTile, Nest.Tile) < Run.World.MonsterParams.NestMinCityDistance) { Run.Fail(Index, FString::Printf(TEXT("nest at tile %d is too close to a city"), Nest.Tile)); }
				}
			}
		}
		else if (Check == TEXT("Treasury"))
		{
			// 文明国库（d4-d）：Civ、Yield（金币…）、Gain（比 Mark 时多了多少）
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldId((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Civ or Yield in Treasury")); return; }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#Treasury%d%s"), CivIndex, *Name));
			const float Gain = XWHoldings::Get(Run.World, FHolder::Treasury(Run.CivList[CivIndex]), Yield) - (Marked ? *Marked : 0.0f);
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s since mark expected +%.2f, got +%.2f"), *Name, Want, Gain)); }
		}
		else if (Check == TEXT("Pillaged"))
		{
			// 一格的改良是不是「已破坏」（d4-c）
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = Run.World.GetMap().GetTile(TileAt(Run, S, TEXT("Tile"))).bImprovementPillaged != 0;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("improvement pillaged expected %s, got %s"), bWant ? TEXT("yes") : TEXT("no"), bGot ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("TileYield"))
		{
			// 一格的产出（按地图真实数据）：Tile、Yield（食物 / 生产力 / 金币 …）、Is
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldId((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Yield: ") + Name); return; }
			const float Have = FYieldTable::GetPlaceholder().ComputeTileYields(Run.World.GetMap(), TileAt(Run, S, TEXT("Tile"))).Get(Yield);
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Have, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.2f, got %.2f"), *Name, Want, Have)); }
		}
		else if (Check == TEXT("Gain"))
		{
			// 比 Mark 时多了多少神性：AtLeast / AtMost
			const FPerson* P = Run.Person(Who);
			if (!P || !Run.Marks.Contains(Who)) { Run.Fail(Index, TEXT("Mark before Gain")); return; }
			const float Got = P->GetHeldDivinity() - Run.Marks[Who];
			double AtLeast = -TNumericLimits<double>::Max(), AtMost = TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			S.TryGetNumberField(TEXT("AtMost"), AtMost);
			if (Got < AtLeast - 0.001 || Got > AtMost + 0.001) { Run.Fail(Index, FString::Printf(TEXT("%s regained %.2f, not in [%s, %s]"), *Who, Got, *FString::SanitizeFloat(AtLeast), *FString::SanitizeFloat(AtMost))); }
		}
		else if (Check == TEXT("Surrounded"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!City || XWCityDefense::IsSurrounded(Run.World, *City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("surrounded expected %s"), bWant ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("Wall") || Check == TEXT("Siege"))
		{
			// 城墙减伤（City）/ 攻方的攻城忽视（Who），0~1，±0.001
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			float Got = 0.0f;
			if (Check == TEXT("Wall"))
			{
				const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
				if (!City) { Run.Fail(Index, TEXT("Wall city does not exist")); return; }
				Got = XWCityDefense::GetWallReduction(Run.World, *City);
			}
			else
			{
				Got = XWCityDefense::GetSiegeIgnore(Run.World, Run.Get(Who));
			}
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), *Check, Want, Got)); }
		}
		else if (Check == TEXT("Effect"))
		{
			// 效果骨架在这座城上合起来的值（3d-6）：{"Check":"Effect","City":"甲城","Effect":"DivinityRecovery","Value":60}，±0.001；百分比叠法的效果比百分数（3d-7）
			// 写 "Who" 不写 "City" 就读这个人（第 4 步 4d-2）
			FString WhoText;
			FModifierTarget Target;
			if (S.TryGetStringField(TEXT("Who"), WhoText)) { Target = FModifierTarget::OfPerson(Run.Get(WhoText)); }
			else
			{
				const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
				if (!City) { Run.Fail(Index, TEXT("Effect city does not exist")); return; }
				Target = FModifierTarget::OfCity(*City);
			}
			const FString Effect = S.GetStringField(TEXT("Effect"));
			const FModifierEffectDef* EffectDef = XWModifiers::FindEffect(FName(*Effect));
			const float Got = EffectDef && EffectDef->Stack == EModifierStack::Percent
				? XWModifiers::Get(Run.World, Target, FName(*Effect)).Percent
				: XWModifiers::Apply(Run.World, Target, FName(*Effect), 0.0f);
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("Effect %s expected %.3f, got %.3f"), *Effect, Want, Got)); }
		}
		else if (Check == TEXT("WorkTile"))
		{
			// 这座城能不能派人耕这一格（3d-6：船坞让水格能耕）：{"Check":"WorkTile","City":"甲城","Tile":[列,行],"Ok":true}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("WorkTile city does not exist")); return; }
			const FString Why = XWCityYields::CheckWorkTile(*City, TileAt(Run, S, TEXT("Tile")), Run.World.GetCities(), Run.World.GetMap(), Run.World.GetGrid(),
				Run.World.CityParams, Run.World.GetDistricts());
			bool bWant = true;
			S.TryGetBoolField(TEXT("Ok"), bWant);
			if (Why.IsEmpty() != bWant) { Run.Fail(Index, FString::Printf(TEXT("WorkTile expected %s, got \"%s\""), bWant ? TEXT("workable") : TEXT("not workable"), *Why)); }
		}
		else if (Check == TEXT("Defender"))
		{
			// 这座城现在的承受守军是谁（「（空）」= 城防打空）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("Defender city does not exist")); return; }
			const FPersonHandle D = XWCityDefense::GetDefender(Run.World, *City);
			const FString Got = D.IsSet() ? Run.NameOf(D) : TEXT("(none)");
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("defender expected '%s', got '%s'"), *Want, *Got)); }
		}
		else if (Check == TEXT("Near"))
		{
			// Who 离 Of 格正好 Distance 格
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Distance"));
			const int32 Got = P && P->IsOnMap() ? Run.World.GetGrid().GetDistance(P->TileIndex, TileAt(Run, S, TEXT("Of"))) : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s distance to that tile expected %d, got %d"), *Who, Want, Got)); }
		}
		else if (Check == TEXT("Path"))
		{
			// Who 到 To 有路（不看移动力），而且不经过 Avoids
			const FPathResult Path = XWMovement::PlanPath(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("To")), /*bRespectMovementBudget*/ false);
			if (!Path.bSuccess) { Run.Fail(Index, Who + TEXT(" cannot reach that tile")); return; }
			const int32 Avoid = TileAt(Run, S, TEXT("Avoids"));
			if (Avoid != INDEX_NONE && Path.Tiles.Contains(Avoid)) { Run.Fail(Index, Who + TEXT(" path crosses a tile it should avoid")); }
		}
		else if (Check == TEXT("Attr"))
		{
			// 有效四维（底值 + 装备 + 被动术式）±0.01
			const FPerson* P = Run.Person(Who);
			EAttribute A = EAttribute::Num;
			const FString Name = S.GetStringField(TEXT("Attr"));
			for (int32 I = 0; I < (int32)EAttribute::Num; ++I) { if (Name == GetAttributeId((EAttribute)I)) { A = (EAttribute)I; } }
			if (!P || A == EAttribute::Num) { Run.Fail(Index, TEXT("bad Attr or person is gone")); return; }
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!FMath::IsNearlyEqual(P->GetEffectiveAttribute(A), Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s effective %s expected %.2f, got %.2f"), *Who, *Name, Want, P->GetEffectiveAttribute(A))); }
		}
		else if (Check == TEXT("HitRatio"))
		{
			// 换算后伤害之比（ER-6-11g c3a）：Who 打 Target，来源 Source 比来源 Over（同为攻击，掷点取中值）= Ratio
			EDamageFilter Src = EDamageFilter::All, Over = EDamageFilter::All;
			XWData::FindEnumByName(S.GetStringField(TEXT("Source")), &GetDamageFilterId, Src);
			XWData::FindEnumByName(S.GetStringField(TEXT("Over")), &GetDamageFilterId, Over);
			const FPersonHandle T = Run.Get(S.GetStringField(TEXT("Target")));
			// 可选 "FromSkill"：分子那一下算作这条术式打的（只认同源的修正；第 4 步 4e-2b1）
			FString FromSkill;
			S.TryGetStringField(TEXT("FromSkill"), FromSkill);
			const FCombatParams& CP = Run.World.CombatParams;
			const float A = FromSkill.IsEmpty() ? XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Src)
				: XWCombat::ComputeHit(Run.World, Run.Get(Who), T, 1.0f, false, (CP.BaseDamageRollMin + CP.BaseDamageRollMax) * 0.5f, Src, false, FName(*FromSkill));
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Over);
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s attacking %s / %s expected x%.3f, got x%.3f"), *Who, *S.GetStringField(TEXT("Source")), *S.GetStringField(TEXT("Over")), Want, B > 0.0f ? A / B : 0.0f)); }
		}
		else if (Check == TEXT("TriggerFired"))
		{
			// 触发器已经触发过几次（第 4 步 4e-2b2）：Who（挂在谁身上）、Listen（监听哪个事件）、From（可选：谁挂的）、Is
			EBattleEvent Event = EBattleEvent::Num;
			XWData::FindEnumByName(S.GetStringField(TEXT("Listen")), &GetBattleEventId, Event);
			FString From;
			S.TryGetStringField(TEXT("From"), From);
			int32 Got = -1;
			for (const FEffectInstance& E : Run.World.Effects.GetAll())
			{
				if (E.Owner == Run.Get(Who) && E.Trigger == Event && (From.IsEmpty() || E.Source == Run.Get(From))) { Got = E.FireCount; break; }
			}
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s trigger on %s fired %d times, expected %d (-1 = no such trigger)"), *Who, *S.GetStringField(TEXT("Listen")), Got, Want)); }
		}
		else if (Check == TEXT("StatusCount"))
		{
			// 身上带这个标签的效果有几份（ER-6-11g c3b 叠加规则）：Who、Tag、Is
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag)) { ++Count; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s status '%s' expected %d instances, got %d"), *Who, *Tag.ToString(), Want, Count)); }
		}
		else if (Check == TEXT("TriggerCount"))
		{
			// 身上挂着几个触发器（ER-6-11g c3a）：Who、Is
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Category == EEffectCategory::Trigger) { ++Count; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s triggers expected %d, got %d"), *Who, Want, Count)); }
		}
		else if (Check == TEXT("SlotSkill"))
		{
			// 槽里装的是哪条（ER-6-11g c1）：Who、Slot（1 起）、Skill（术式 Id；空 = 空槽）
			const FPerson* P = Run.Person(Who);
			const int32 Slot = (int32)S.GetNumberField(TEXT("Slot")) - 1;
			if (!P || Slot < 0 || Slot >= FPerson::SkillSlotCount) { Run.Fail(Index, TEXT("bad SlotSkill")); return; }
			const FString Got = P->SkillSlots[Slot].IsNone() ? FString() : P->SkillSlots[Slot].ToString();
			const FString Want = S.GetStringField(TEXT("Skill"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s slot %d expected '%s', got '%s'"), *Who, Slot + 1, *Want, *Got)); }
		}
		else if (Check == TEXT("SkillChance"))
		{
			// 发动几率 = 表里的几率（范围取上限）× 投射比例（ER-6-11g c1）：Who、Skill、Value
			const FNeutralSkillDef* D = XWNeutralSkills::FindAny(FName(*S.GetStringField(TEXT("Skill"))));
			if (!D) { Run.Fail(Index, TEXT("bad skill in SkillChance")); return; }
			const float Got = XWCombat::GetFireChance(Run.World, Run.Get(Who), *D, /*bConsume*/ false);   // 含发动率加成（c5b）
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.0001f)) { Run.Fail(Index, FString::Printf(TEXT("%s '%s' trigger chance expected %.4f, got %.4f"), *Who, *D->Name, Want, Got)); }
		}
		else if (Check == TEXT("Rank"))
		{
			// 序列（ER-6-11g a）：Who、Rank（中文名）
			const FPerson* P = Run.Person(Who);
			const FString Want = S.GetStringField(TEXT("Rank"));
			if (!P || Want != GetSequenceRankId(P->Rank)) { Run.Fail(Index, FString::Printf(TEXT("%s expected to be %s, got %s"), *Who, *Want, P ? GetSequenceRankName(P->Rank) : TEXT("(gone)"))); }
		}
		else if (Check == TEXT("LossVsPreview"))
		{
			// Target 比 Mark 时少掉的神性 = Who 打 Target 这几下的预览之和（九征不休）：Hits [[伤害率, 是否策略], …]
			const FPersonHandle T2 = Run.Get(S.GetStringField(TEXT("Target")));
			const FPerson* TP = Run.World.GetEntities().FindPerson(T2);
			const float* Marked = Run.Marks.Find(S.GetStringField(TEXT("Target")));
			float Want = 0.0f;
			const TArray<TSharedPtr<FJsonValue>>* Hits = nullptr;
			if (S.TryGetArrayField(TEXT("Hits"), Hits))
			{
				for (const TSharedPtr<FJsonValue>& H : *Hits)
				{
					const TArray<TSharedPtr<FJsonValue>>& Pair = H->AsArray();
					const bool bStrat = Pair.Num() > 1 && Pair[1]->AsBool();
					Want += XWCombat::PreviewHit(Run.World, Run.Get(Who), T2, (float)Pair[0]->AsNumber(), bStrat, bStrat ? EDamageFilter::Strategy : EDamageFilter::Physical);
				}
			}
			const float Lost = (TP && Marked) ? *Marked - TP->GetHeldDivinity() : -1.0f;
			if (Want <= 0.0f || !FMath::IsNearlyEqual(Lost, Want, 0.05f)) { Run.Fail(Index, FString::Printf(TEXT("divinity dropped expected %.2f (preview), got %.2f"), Want, Lost)); }
		}
		else if (Check == TEXT("Blueprints"))
		{
			// 本文明的术式图纸数（R2）：Civ、Count
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const int32 Got = Civ ? Civ->SkillBlueprints.Num() : -1;
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("blueprints expected %d, got %d"), Want, Got)); }
		}
		else if (Check == TEXT("HitVs"))
		{
			// 同一个人打两个目标的伤害之比（R3 在此防御）：Who 打 Target ÷ Who 打 Other = Ratio（掷点取中值）
			const float A = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Target"))), 1.0f, false, EDamageFilter::Physical);
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Other"))), 1.0f, false, EDamageFilter::Physical);
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s two-target ratio expected x%.3f, got %.3f / %.3f"), *Who, Want, A, B)); }
		}
		else if (Check == TEXT("FreshWater"))
		{
			// 这一格有没有淡水（R3）：Tile、Is
			const bool Got = FCityRegistry::HasFreshWaterAt(TileAt(Run, S, TEXT("Tile")), Run.World.GetMap(), Run.World.GetGrid());
			bool Want = true;
			S.TryGetBoolField(TEXT("Is"), Want);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("fresh water expected %s, got %s"), Want ? TEXT("yes") : TEXT("no"), Got ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("QueueProgressRatio"))
		{
			// 队首这一项已投入的生产力 ÷ Mark 时这座城的生产力（R3 相邻建区域加速）：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* CityH = Run.Cities.Find(CityName);
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#CityYield%s%s"), *CityName, GetYieldId(EYieldType::Production)));
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			const float Got = (C && C->ProductionQueue.Num() > 0 && Marked && *Marked > 0.0f) ? C->ProductionQueue[0].AccumulatedProduction / *Marked : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' queue head input / production expected x%.3f, got x%.3f"), *CityName, Want, Got)); }
		}
		else if (Check == TEXT("QueueCost"))
		{
			// 城生产队列最后一项的生产力成本 ±0.01（ER-6-11g d）：City、Value
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			const float Got = (C && C->ProductionQueue.Num() > 0) ? C->ProductionQueue.Last().ProductionCost : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("queue tail cost expected %.2f, got %.2f"), Want, Got)); }
		}
		else if (Check == TEXT("Movement"))
		{
			// 剩余移动力 ±0.01（ER-6-11g d）：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!P || !FMath::IsNearlyEqual(P->MovementLeft, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s movement expected %.2f, got %.2f"), *Who, Want, P ? P->MovementLeft : -1.0f)); }
		}
		else if (Check == TEXT("Capacity"))
		{
			// 理性容量 ±0.01（ER-6-11g a）：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!P || !FMath::IsNearlyEqual(P->ReasonCapacity, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s reason capacity expected %.2f, got %.2f"), *Who, Want, P ? P->ReasonCapacity : -1.0f)); }
		}
		else if (Check == TEXT("Conservation"))
		{
			// 理性守恒误差 < 0.01（ER-6-11g a）
			const float Error = Run.World.GetReasonPool().AuditConservation(Run.World.GetEntities(), &Run.World.GetGods(), &Run.World.Items);
			if (Error >= 0.01f) { Run.Fail(Index, FString::Printf(TEXT("reason conservation error %.4f"), Error)); }
		}
		else if (Check == TEXT("Divinity"))
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is already gone")); return; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float D = P->GetHeldDivinity();
			bool bFlag = false;
			if (S.TryGetBoolField(TEXT("BelowMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AboveMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Above = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AtMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who] + 0.01; Above = Run.Marks[Who] - 0.01; }   // 和记下的一样（d4-a）
			if (!(D < Below && D > Above)) { Run.Fail(Index, FString::Printf(TEXT("%s divinity %.2f not in (%s, %s)"), *Who, D, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else
		{
			Run.Fail(Index, TEXT("unknown step (bad Do / Check?)"));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreScenariosTest,
	"XW.Core.Scenarios",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreScenariosTest::RunTest(const FString& Parameters)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(XWData::GetDataDir() / TEXT("Scenarios") / TEXT("*.json")), true, false);
	Files.Sort();
	TestTrue(TEXT("at least one scenario file (Content/XW/Data/Scenarios/*.json)"), Files.Num() > 0);

	int32 Steps = 0;
	for (const FString& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		TArray<FString> LoadErrors;
		if (!XWData::LoadJson(TEXT("Scenarios") / File, Json, LoadErrors))
		{
			for (const FString& E : LoadErrors) { AddError(E); }
			continue;
		}

		XWScenario::FRun Run;
		Run.Name = Json->HasField(TEXT("Name")) ? Json->GetStringField(TEXT("Name")) : File;
		if (XWScenario::Build(Run, *Json))
		{
			const TArray<TSharedPtr<FJsonValue>>* StepsJson = nullptr;
			if (Json->TryGetArrayField(TEXT("Steps"), StepsJson))
			{
				for (int32 I = 0; I < StepsJson->Num(); ++I)
				{
					XWScenario::RunStep(Run, I, *(*StepsJson)[I]->AsObject());
					++Steps;
				}
			}
		}
		for (const FString& E : Run.Errors) { AddError(E); }
		AddInfo(FString::Printf(TEXT("[XW.Scenario] %s: %s"), *Run.Name, Run.Errors.Num() == 0 ? TEXT("passed") : TEXT("failed")));
	}
	AddInfo(FString::Printf(TEXT("[XW.Scenario] %d files, %d steps"), Files.Num(), Steps));
	return true;
}

namespace
{
	/**
	 * XW.Sandbox.Run <沙盘名>（数值统一调 T2，2026-11-12 用户定）：单独跑 `Content/XW/Data/Sandbox/<名>.json` 一份。
	 * 格式同场景测试，多一项 "Params"：{"System.Field": 值}，只在这一份里盖掉 Params.csv 的数，跑完恢复，不改表。
	 * 不进 XW.Core.Scenarios、不算测试；检查对不上照样报（[XW.Sandbox] 警告）。不带参数列出全部沙盘。
	 */
	void RunSandbox(const TArray<FString>& Args)
	{
		const FString Dir = XWData::GetDataDir() / TEXT("Sandbox");
		if (Args.Num() == 0)
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
			Files.Sort();
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] Usage: XW.Sandbox.Run <name>; %d sandboxes in %s"), Files.Num(), *Dir);
			for (const FString& F : Files) { UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox]   %s"), *FPaths::GetBaseFilename(F)); }
			return;
		}
		FString File = Args[0];
		if (!File.EndsWith(TEXT(".json"))) { File += TEXT(".json"); }
		TSharedPtr<FJsonObject> Json;
		TArray<FString> LoadErrors;
		if (!XWData::LoadJson(TEXT("Sandbox") / File, Json, LoadErrors))
		{
			for (const FString& E : LoadErrors) { UE_LOG(LogXWCore, Error, TEXT("[XW.Sandbox] %s"), *E); }
			return;
		}

		// 盖数：世界构造时从表里拷参数，所以要在建 FRun 之前
		TMap<FString, FString> Overrides;
		const TSharedPtr<FJsonObject>* ParamsJson = nullptr;
		if (Json->TryGetObjectField(TEXT("Params"), ParamsJson))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*ParamsJson)->Values)
			{
				FString Value;
				if (P.Value->Type == EJson::Number)
				{
					const double N = P.Value->AsNumber();
					Value = N == FMath::RoundToDouble(N) ? FString::Printf(TEXT("%lld"), (int64)N) : FString::SanitizeFloat(N);
				}
				else { Value = P.Value->AsString(); }
				Overrides.Add(P.Key, Value);
			}
		}
		if (Overrides.Num() > 0)
		{
			TArray<FString> ParamErrors;
			XWParams::ReloadWithOverrides(Overrides, ParamErrors);
			for (const FString& E : ParamErrors) { UE_LOG(LogXWCore, Error, TEXT("[XW.Sandbox] %s"), *E); }
			if (ParamErrors.Num() > 0)
			{
				TArray<FString> Ignore;
				XWParams::ReloadWithOverrides(TMap<FString, FString>(), Ignore);
				return;
			}
			for (const TPair<FString, FString>& O : Overrides) { UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] param %s = %s"), *O.Key, *O.Value); }
		}

		{
			const double Start = FPlatformTime::Seconds();
			XWScenario::FRun Run;
			Run.Name = FPaths::GetBaseFilename(File);
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' start"), *Run.Name);
			int32 Steps = 0;
			if (XWScenario::Build(Run, *Json))
			{
				const TArray<TSharedPtr<FJsonValue>>* StepsJson = nullptr;
				if (Json->TryGetArrayField(TEXT("Steps"), StepsJson))
				{
					for (int32 I = 0; I < StepsJson->Num(); ++I) { XWScenario::RunStep(Run, I, *(*StepsJson)[I]->AsObject()); ++Steps; }
				}
			}
			for (const FString& E : Run.Errors) { UE_LOG(LogXWCore, Warning, TEXT("[XW.Sandbox] %s"), *E); }
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' done: %d steps, turn %d, %d failed checks, %.1f s"),
				*Run.Name, Steps, Run.World.GetCurrentTurn(), Run.Errors.Num(), FPlatformTime::Seconds() - Start);
		}

		if (Overrides.Num() > 0)
		{
			TArray<FString> Ignore;
			XWParams::ReloadWithOverrides(TMap<FString, FString>(), Ignore);   // 回到表里的数
		}
	}

	FAutoConsoleCommand GXWSandboxRun(
		TEXT("XW.Sandbox.Run"),
		TEXT("Runs one sandbox Content/XW/Data/Sandbox/<name>.json (scenario format plus \"Params\": {\"System.Field\": value} overrides; Report step and EndTurn ReportEvery print [XW.Econ]). Not a test. Usage: XW.Sandbox.Run [name]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunSandbox));
}
