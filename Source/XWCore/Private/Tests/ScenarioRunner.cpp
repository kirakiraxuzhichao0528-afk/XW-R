// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试的建局（Build：小图铺平、摆人、建城、文明设置）与各类步骤共用的小函数（格子、几项数、结果名、观察检查、打印读数）。

#include "Tests/ScenarioRunner.h"
#include "Movement/MovementRules.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "World/Stances.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "MapGen/MapGenerator.h"
#include "World/CityDefense.h"
#include "Entity/BuildingTypes.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Commands.h"
#include "World/Observation.h"
#include "World/CivilizationBirth.h"
#include "Entity/DistrictRegistry.h"
#include "World/BuildingTiles.h"
#include "World/Combat.h"
#include "World/Improving.h"
#include "World/CityBorders.h"
#include "World/Loyalty.h"
#include "World/Serenity.h"
#include "Entity/GodTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/CityGrowth.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "World/YieldTypes.h"
#include "Entity/CivilizationTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/SimStats.h"
#include "Core/XWLog.h"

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

	/** 这座城成长所需食物（含教义 · 新生，与世界结算同一条路：GetFoodRequiredForNextPop + 效果骨架 GrowthFoodPct） */
	float FoodToGrow(FRun& Run, FCityHandle CityHandle)
	{
		const FCity* City = Run.World.GetCities().Find(CityHandle);
		if (!City) { return 0.0f; }
		return XWCityGrowth::GetFoodRequiredForNextPop(City->Citizens.Num(), Run.World.GrowthParams,
			XWModifiers::Get(Run.World, FModifierTarget::OfCity(CityHandle), TEXT("GrowthFoodPct")).Percent);
	}

	/** 城的几项数：与世界结算走同一个函数 */
	const TArray<const TCHAR*>& CityStatNames()
	{
		static const TArray<const TCHAR*> Names = { TEXT("Serenity"), TEXT("Identity"), TEXT("Housing"), TEXT("BorderCulture"), TEXT("EngagedRecovery"), TEXT("Repair"), TEXT("WallReduction") };
		return Names;
	}

	/** 人的几项数（Mark 时都记下）：Preach 布道 / Resist 对外神的抵御 / Divinity / MissionTurns 传教回合 / LoyaltyTarget 对本国君主的忠诚目标 */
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
		return static_cast<float>(XWMissionary::GetMissionTurns(Run.World, H));
	}

	float CityStat(FRun& Run, FCityHandle City, const FString& Stat)
	{
		if (Stat == TEXT("Serenity")) { return XWSerenity::ComputeCitySerenity(City, Run.World).GetTotal(); }
		if (Stat == TEXT("Identity")) { return XWLoyalty::GetCityCare(City, Run.World).GetTotal(); }   // 本国照料：本城的人对本国认同每年 +几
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
		static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EAttackResult::Num), "EAttackResult name table must change together with the enum");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = static_cast<EAttackResult>(I); return true; } }
		return false;
	}

	bool FindFallenResult(const FString& Text, EFallenActionResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoActor"), TEXT("NotOnMap"), TEXT("ActorDown"), TEXT("NoAttacksLeft"), TEXT("NoFallen"),
			TEXT("NotDowned"), TEXT("NotSameTile"), TEXT("NotHostile"), TEXT("NotFriendly"), TEXT("NoCity"), TEXT("NotYourTurn") };
		static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EFallenActionResult::Num), "EFallenActionResult name table must change together with the enum");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = static_cast<EFallenActionResult>(I); return true; } }
		return false;
	}

	/** [列, 行] → 格号 */
	int32 TileAt(FRun& Run, const FJsonObject& S, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* T = nullptr;
		if (!S.TryGetArrayField(Field, T) || T->Num() != 2) { return INDEX_NONE; }
		return Run.World.GetGrid().ToIndex(FHexOffset(static_cast<int32>((*T)[0]->AsNumber()), static_cast<int32>((*T)[1]->AsNumber())));
	}

	/** 城里第一格能放楼的空地（本城领土按格号、不是城心、没有楼和神迹、是陆地不是山、没排着在建的）；没有返回 INDEX_NONE */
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

	/** 几个文明、每个文明最多要几个人（场景里的人数加上要建的城数）；文明序号越界返回 false */
	static bool CountWorldSize(FRun& Run, const FJsonObject& Json, const TArray<TSharedPtr<FJsonValue>>& PeopleJson, int32& CivCount, int32& MaxPerCiv)
	{
		Json.TryGetNumberField(TEXT("Civs"), CivCount);
		TArray<int32> PerCiv;
		PerCiv.SetNumZeroed(FMath::Max(CivCount, 1));
		for (const TSharedPtr<FJsonValue>& V : PeopleJson)
		{
			if (V->AsObject()->HasField(TEXT("Monster"))) { continue; }   // 怪物不占文明的人
			const int32 C = static_cast<int32>(V->AsObject()->GetNumberField(TEXT("Civ")));
			if (!PerCiv.IsValidIndex(C)) { Run.Errors.Add(FString::Printf(TEXT("%s: Civ %d is out of Civs range"), *Run.Name, C)); return false; }
			++PerCiv[C];
		}
		MaxPerCiv = 1;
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
					const int32 C = static_cast<int32>(V->AsObject()->GetNumberField(TEXT("Civ")));
					if (CityCount.IsValidIndex(C)) { ++CityCount[C]; }
				}
			}
			for (int32 C = 0; C < PerCiv.Num(); ++C) { MaxPerCiv = FMath::Max(MaxPerCiv, PerCiv[C] + CityCount[C]); }
			MaxPerCiv = FMath::Max(MaxPerCiv, 1);
		}
		return true;
	}

	/** 真生成一张小图再铺平：整张图草原平地、第 1 层、没有坡、地貌、神迹、资源 */
	static void GenerateFlatWorld(FRun& Run, int32 CivCount, int32 MaxPerCiv)
	{
		FMapGenParams Params;
		Params.Seed = 20260929;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = FMath::Max(CivCount, 2);
		// 场景生成完会把整张图铺平、清掉神迹，地形与神迹只影响开局放人：小图上少放神迹、不撒孤山台地，免得出生点被挤没（正式地图神迹全放、间距 4）
		Params.LandmarkLandPerWonder = 1000;
		Params.MountainLoneShare = 0.0f;
		Params.MesaPerLand = 0.0f;
		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		Run.World.InitializeFromGeneration(Context, MaxPerCiv);
		Run.World.StartGame();
		Run.World.NextNestTurn = MAX_int32;   // 场景里巢穴不自动刷（要巢穴用 Nest / SeedNests）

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
	}

	/** 场景的世界开关：规则兜底、老死、角色词条、碎片剧情、认知清零、开局交战 */
	static void ApplyWorldSwitches(FRun& Run, const FJsonObject& Json, const TArray<FCivilizationHandle>& Civs)
	{
		// 规则兜底：场景默认关，写 "RuleAI": true 才开——老场景都按「没人自动下令」写的
		{
			bool bRuleAI = false;
			Json.TryGetBoolField(TEXT("RuleAI"), bRuleAI);
			Run.World.AIParams.bRuleAI = bRuleAI;
			// 老死（一回合一年，几十回合的场景里人会老死）：场景默认不老死，写 "OldAge": true 才照常
			bool bOldAge = false;
			Json.TryGetBoolField(TEXT("OldAge"), bOldAge);
			Run.World.bDebugNoOldAge = !bOldAge;
			// 角色词条：场景默认不抽，写 "PersonaTags": true 才抽——词条带四维、忠诚等效果
			bool bPersonaTags = false;
			Json.TryGetBoolField(TEXT("PersonaTags"), bPersonaTags);
			Run.World.bDebugNoPersonaTags = !bPersonaTags;
			// 碎片剧情：场景默认关，写 "Stories": true 才开——剧情表是游戏内容，会改场景里的人
			bool bStories = false;
			Json.TryGetBoolField(TEXT("Stories"), bStories);
			Run.World.bStoryEngine = bStories;
		}
		// 认知从零开始：场景世界是真生成的，生成时各文明的人在地图上刷过认知、留着「上次看到谁」；
		// 写 "FreshKnowledge": true 清掉，「认不认识别国」才只看场景里摆的。之后摆人时照常刷新
		{
			bool bFresh = false;
			if (Json.TryGetBoolField(TEXT("FreshKnowledge"), bFresh) && bFresh)
			{
				for (FCivilizationHandle H : Civs) { Run.World.GetKnowledgeSystemMutable().InitializeCivilization(H, Run.World.GetGrid().GetWidth(), Run.World.GetGrid().GetHeight()); }
			}
		}
		// 外交：场景默认所有文明两两交战（场景都按「不同文明就会打」写）；写 "Peace": true 表示开局和平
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
	}

	/** 文明信哪位神（两边一起换，保持一对一）；写错返回 false */
	static bool ApplyCivGods(FRun& Run, const FJsonObject& Json, const TArray<FCivilizationHandle>& Civs)
	{
		// 文明信哪位神：{"CivGods":{"0":"Path.Slumber"}}；被换掉的那位神给原来信它的文明（两边一起换，保持一对一）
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
		return true;
	}

	/** 场景里的一只怪物：{"Id":"狼","Monster":"腐鬃狼","Tile":[列,行]}，可选 Divinity 改当前血；生不出来返回 false */
	static bool SpawnScenarioMonster(FRun& Run, const FJsonObject& O, const FString& Id, const FString& Species, TSet<FPersonHandle>& Taken)
	{
		const TArray<TSharedPtr<FJsonValue>>* MTile = nullptr;
		if (!O.TryGetArrayField(TEXT("Tile"), MTile) || MTile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" Tile must be [col, row]")); return false; }
		const int32 MIndex = Run.World.GetGrid().ToIndex(FHexOffset(static_cast<int32>((*MTile)[0]->AsNumber()), static_cast<int32>((*MTile)[1]->AsNumber())));
		const FMonsterDef* Def = XWMonsters::Find(FName(*Species));
		const FPersonHandle MH = Def ? XWMonsters::Spawn(Run.World, Def->Id, MIndex) : FPersonHandle();
		if (!MH.IsSet()) { Run.Errors.Add(Run.Name + TEXT(": monster ") + Id + TEXT(" (") + Species + TEXT(") could not spawn")); return false; }
		Run.People.Add(Id, MH);
		Taken.Add(MH);
		FPerson& M = *Run.World.GetEntities().FindPerson(MH);
		double MDiv = 0.0;
		if (O.TryGetNumberField(TEXT("Divinity"), MDiv)) { M.BoundReason = static_cast<float>(MDiv); }
		return true;
	}

	/** 把场景写的数填到这个人身上：四维、年龄、神性、序列、信仰、成长、理性容量、神性上限、装备加值、术式槽、行动与移动力；写错返回 false */
	static bool ApplyPersonFields(FRun& Run, const FJsonObject& O, const FString& Id, FPersonHandle H, const TArray<FCivilizationHandle>& Civs)
	{
		FPerson& P = *Run.World.GetEntities().FindPerson(H);
		P.Name = Id;
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { P.EquipBonus[A] = 0.0f; }
		const TSharedPtr<FJsonObject>* Attr = nullptr;
		if (O.TryGetObjectField(TEXT("Attr"), Attr))
		{
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
			{
				double Value = 0.0;
				if ((*Attr)->TryGetNumberField(GetAttributeId(static_cast<EAttribute>(A)), Value)) { P.Attributes.Values[A] = static_cast<float>(Value); }
			}
		}
		double Age = 0.0;   // 年龄（家族场景排长幼、未成年）；不写 = 不动
		if (O.TryGetNumberField(TEXT("Age"), Age)) { P.Age = static_cast<int32>(Age); }
		double Divinity = 50.0;
		O.TryGetNumberField(TEXT("Divinity"), Divinity);
		P.BoundReason = static_cast<float>(Divinity);
		P.WoundedTroops = 0.0f;
		P.bIncapacitated = false;
		P.DownedTurn = INDEX_NONE;
		P.LastEngagedTurn = INDEX_NONE;
		FString RankName;   // 序列中文名（凡人 / 初阶非凡者 …）
		if (O.TryGetStringField(TEXT("Rank"), RankName) && !XWData::FindEnumByName(RankName, &GetSequenceRankId, P.Rank))
		{
			Run.Errors.Add(Run.Name + TEXT(": unknown rank ") + RankName); return false;
		}
		int32 FaithCiv = -2;   // 信仰：文明序号 = 信那个文明的神；-1 = 没信仰；不写 = 不动
		if (O.TryGetNumberField(TEXT("Faith"), FaithCiv))
		{
			// 走立场入口：信仰度与主信一起写，守信、主流信仰读的是信仰度
			if (FaithCiv < 0) { XWStances::SetBelief(Run.World, H, FGodHandle(), TEXT("Scenario")); }
			else if (const FCivilization* FC = Civs.IsValidIndex(FaithCiv) ? Run.World.GetEntities().FindCivilization(Civs[FaithCiv]) : nullptr) { XWStances::SetBelief(Run.World, H, FC->PrimaryGod, TEXT("Scenario")); }
			else { Run.Errors.Add(Run.Name + TEXT(": bad civ index in Faith")); return false; }
		}
		const TSharedPtr<FJsonObject>* Growth = nullptr;   // 成长直接写（{"智力":1.2}）
		if (O.TryGetObjectField(TEXT("Growth"), Growth))
		{
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
			{
				double Value = 0.0;
				if ((*Growth)->TryGetNumberField(GetAttributeId(static_cast<EAttribute>(A)), Value)) { P.Attributes.Growth[A] = static_cast<float>(Value); }
			}
		}
		double Capacity = 0.0;   // 理性容量（差额从犹格池里取 / 还回去，守恒）
		if (O.TryGetNumberField(TEXT("Capacity"), Capacity))
		{
			const float Delta = static_cast<float>(Capacity) - P.ReasonCapacity;
			if (Delta > 0.0f) { P.ReasonCapacity += Run.World.GetReasonPool().Withdraw(Delta); }
			else if (Delta < 0.0f) { Run.World.GetReasonPool().Deposit(-Delta); P.ReasonCapacity += Delta; }
		}
		// 神性上限：写了 Cap 照写的（不低于当前神性）；不写 = 照旧的算法（下一阶门槛与理性取小，准神以上按准神门槛），
		// 当前神性高于它的照旧在第一次读血量时压回上限——这样没写 Cap 的场景（血线、神性比例）照常成立
		{
			double Cap = 0.0;
			if (O.TryGetNumberField(TEXT("Cap"), Cap)) { P.DivinityCap = static_cast<float>(FMath::Max(Cap, Divinity)); }
			else
			{
				const ESequenceRank Next = P.Rank >= ESequenceRank::QuasiGod ? ESequenceRank::QuasiGod : static_cast<ESequenceRank>(static_cast<int32>(P.Rank) + 1);
				P.DivinityCap = FMath::Min(GetDivinityThreshold(Next), P.ReasonCapacity);
			}
		}
		const TSharedPtr<FJsonObject>* Gear = nullptr;   // 装备加值缓存直接写（{"智力":5}）
		if (O.TryGetObjectField(TEXT("EquipBonus"), Gear))
		{
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
			{
				double Value = 0.0;
				if ((*Gear)->TryGetNumberField(GetAttributeId(static_cast<EAttribute>(A)), Value)) { P.EquipBonus[A] = static_cast<float>(Value); }
			}
		}
		for (int32 I = 0; I < FPerson::SkillSlotCount; ++I) { P.SkillSlots[I] = NAME_None; }
		const TArray<TSharedPtr<FJsonValue>>* Skills = nullptr;
		if (O.TryGetArrayField(TEXT("Skills"), Skills))
		{
			// 直接写槽（不走 Equip 的门槛检查）；写术式 Id
			for (int32 I = 0; I < Skills->Num() && I < FPerson::SkillSlotCount; ++I)
			{
				const FString Text = (*Skills)[I]->AsString();
				const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*Text));   // 构筑池或神赐术式
				if (!Skill) { Run.Errors.Add(Run.Name + TEXT(": skill not found ") + Text); return false; }
				P.SkillSlots[I] = Skill->Id;
			}
		}
		P.AttacksLeft = Run.World.CombatParams.AttacksPerTurn;
		P.MaxMovement = XWMovement::ComputeMaxMovement(Run.World, P);   // 四维、序列都按场景写的定下来了，移动力上限跟着重算
		P.MovementLeft = P.MaxMovement;
		return true;
	}

	/** 摆一个场景里的人：怪物当场生；别的从这个文明生成的人里按顺序领一个、填数，站上格子或等建完城进城；写错返回 false */
	static bool BuildScenarioPerson(FRun& Run, const FJsonObject& O, const TArray<FCivilizationHandle>& Civs, const TMap<FCivilizationHandle, TArray<FPersonHandle>>& ByCiv,
		TArray<int32>& Used, TMap<FPersonHandle, FString>& PendingCitizens, TSet<FPersonHandle>& Taken)
	{
		const FString Id = O.GetStringField(TEXT("Id"));
		FString Species;
		if (O.TryGetStringField(TEXT("Monster"), Species)) { return SpawnScenarioMonster(Run, O, Id, Species, Taken); }
		const int32 C = static_cast<int32>(O.GetNumberField(TEXT("Civ")));
		const TArray<FPersonHandle>* Pool = Civs.IsValidIndex(C) ? ByCiv.Find(Civs[C]) : nullptr;
		if (!Pool || !Pool->IsValidIndex(Used[C])) { Run.Errors.Add(FString::Printf(TEXT("%s: civ %d generated too few people (wanted #%d)"), *Run.Name, C, Used[C] + 1)); return false; }
		const FPersonHandle H = (*Pool)[Used[C]++];
		Taken.Add(H);
		Run.People.Add(Id, H);

		if (!ApplyPersonFields(Run, O, Id, H, Civs)) { return false; }

		FString InCity;
		if (O.TryGetStringField(TEXT("InCity"), InCity))
		{
			PendingCitizens.Add(H, InCity);   // 一开始就在城里（市民）：建完城再收
			return true;
		}
		const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
		if (!O.TryGetArrayField(TEXT("Tile"), Tile) || Tile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" Tile must be [col, row]")); return false; }
		const int32 Index = Run.World.GetGrid().ToIndex(FHexOffset(static_cast<int32>((*Tile)[0]->AsNumber()), static_cast<int32>((*Tile)[1]->AsNumber())));
		if (!XWMovement::PlacePersonAt(Run.World, H, Index)) { Run.Errors.Add(Run.Name + TEXT(": ") + Id + TEXT(" could not be placed")); return false; }
		return true;
	}

	/** 文明设置：点亮星（连前置）、写国库；写错返回 false */
	static bool ApplyCivSetup(FRun& Run, const FJsonObject& Json, const TArray<FCivilizationHandle>& Civs)
	{
		// 文明设置：{"CivSetup":[{"Civ":0,"Unlock":["Star.StoneWall"],"Era":1}]}（点亮连前置；时代直接写）
		const TArray<TSharedPtr<FJsonValue>>* Setups = nullptr;
		if (Json.TryGetArrayField(TEXT("CivSetup"), Setups))
		{
			for (const TSharedPtr<FJsonValue>& V : *Setups)
			{
				const FJsonObject& O = *V->AsObject();
				const int32 C = static_cast<int32>(O.GetNumberField(TEXT("Civ")));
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
				const TSharedPtr<FJsonObject>* Treasury = nullptr;   // {"信仰":20}
				if (O.TryGetObjectField(TEXT("Treasury"), Treasury))
				{
					for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
					{
						double Amount = 0.0;
						if ((*Treasury)->TryGetNumberField(GetYieldId(static_cast<EYieldType>(Y)), Amount)) { XWHoldings::Set(Run.World, FHolder::Treasury(Civs[C]), static_cast<EYieldType>(Y), static_cast<float>(Amount), TEXT("Scenario")); }
					}
				}
			}
		}
		return true;
	}

	/** 建场景里的城：用这个文明没派用场的生成人当开国者，建完移除他；再摆城里的楼；建不成返回 false */
	static bool BuildScenarioCities(FRun& Run, const FJsonObject& Json, const TArray<FCivilizationHandle>& Civs, const TMap<FCivilizationHandle, TArray<FPersonHandle>>& ByCiv, TSet<FPersonHandle>& Taken)
	{
		// 城：{"Name","Civ","Tile":[列,行]}。用这个文明没派用场的生成人当开国者站上去建，建完移除他（免得混进守军候选）
		const TArray<TSharedPtr<FJsonValue>>* CitiesJson = nullptr;
		if (Json.TryGetArrayField(TEXT("Cities"), CitiesJson))
		{
			for (const TSharedPtr<FJsonValue>& V : *CitiesJson)
			{
				const FJsonObject& O = *V->AsObject();
				const int32 C = static_cast<int32>(O.GetNumberField(TEXT("Civ")));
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
				if (XWGovernor::GetGovernor(Run.World, City) == Founder) { XWGovernor::SetGovernor(Run.World, City, FPersonHandle(), TEXT("Scenario")); }   // 占位的开国者建完就死：建城的人当场是城主，这里撤掉，城主由场景的 Governor 步骤指定
				Run.World.KillPerson(Founder);
				Run.Cities.Add(CityName, City);
				// 城里的楼（一格一栋）：{"Buildings":["AncientWalls",{"Building":"Shrine","Tile":[列,行]}]}——测试摆环境，直接放（跳过放置规则）；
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
		return true;
	}

	/** 场景的调试开关：定死的掷骰、探索点与落叶、术式必发、术式槽不卸 */
	static void ApplyDebugSwitches(FRun& Run, const FJsonObject& Json)
	{
		double Roll = -1.0;
		if (Json.TryGetNumberField(TEXT("FixedRoll"), Roll)) { Run.World.DebugFixedDamageRoll = static_cast<float>(Roll); }   // 伤害那一掷固定
		if (Json.TryGetNumberField(TEXT("ExploreRoll"), Roll)) { Run.World.DebugExploreRoll = static_cast<float>(Roll); }   // 探索的骰子、落叶之地的判定与品级固定（原挖宝那两掷）
		bool bExploreSeed = false;   // 开局放探索点：场景默认不放（地图上只有场景自己放的），写 "ExploreSeed": true 才照常放
		Json.TryGetBoolField(TEXT("ExploreSeed"), bExploreSeed);
		Run.World.Exploration.bSeeded = !bExploreSeed;
		// 理性之树每年落叶：场景默认不落（地图上只有场景自己放的），写 "LeafYears": true 才照常每年落；步骤 "LeafDrop" 当场落一批
		bool bLeafYears = false;
		Json.TryGetBoolField(TEXT("LeafYears"), bLeafYears);
		if (!bLeafYears) { Run.World.Exploration.LastLeafYear = MAX_int32; }
		if (Json.TryGetNumberField(TEXT("OpRoll"), Roll)) { Run.World.DebugOpRoll = static_cast<float>(Roll); }   // 指令几率与每跳几率那一掷固定

		bool bAlways = false;
		Json.TryGetBoolField(TEXT("AlwaysFire"), bAlways);
		Run.World.bDebugSkillsAlwaysFire = bAlways;   // 术式几率一律当 100%
		Run.World.bDebugKeepSkillSlots = true;        // 场景里的术式槽是写死的，不按解开卸
	}

	/** 造世界：生成一张小图、按场景的文明数与人数生成人，然后整张图铺成同一层的草原平地，再把人摆好 */
	bool Build(FRun& Run, const FJsonObject& Json)
	{
		ScenarioModifiers().Reset();
		const TArray<TSharedPtr<FJsonValue>>* PeopleJson = nullptr;
		if (!Json.TryGetArrayField(TEXT("People"), PeopleJson)) { Run.Errors.Add(Run.Name + TEXT(": no People")); return false; }

		int32 CivCount = 2;
		int32 MaxPerCiv = 1;
		if (!CountWorldSize(Run, Json, *PeopleJson, CivCount, MaxPerCiv)) { return false; }

		GenerateFlatWorld(Run, CivCount, MaxPerCiv);

		// 生成的人按文明分组，全部先撤下地图
		TArray<FCivilizationHandle> Civs;
		Run.World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
		Run.CivList = Civs;
		ApplyWorldSwitches(Run, Json, Civs);
		if (!ApplyCivGods(Run, Json, Civs)) { return false; }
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
			if (!BuildScenarioPerson(Run, *V->AsObject(), Civs, ByCiv, Used, PendingCitizens, Taken)) { return false; }
		}
		if (!ApplyCivSetup(Run, Json, Civs)) { return false; }
		if (!BuildScenarioCities(Run, Json, Civs, ByCiv, Taken)) { return false; }
		for (const TPair<FPersonHandle, FString>& Pending : PendingCitizens)
		{
			const FCityHandle* City = Run.Cities.Find(Pending.Value);
			if (!City) { Run.Errors.Add(Run.Name + TEXT(": InCity has no such city ") + Pending.Value); return false; }
			Run.World.GetCities().AddCitizen(*City, Pending.Key, Run.World.GetEntities());
		}

		for (FPersonHandle H : All) { if (!Taken.Contains(H)) { Run.World.KillPerson(H); } }
		ApplyDebugSwitches(Run, Json);
		return true;
	}

	int32 TileOf(FRun& Run, const FString& Id) { const FPerson* P = Run.Person(Id); return P ? P->TileIndex : INDEX_NONE; }

	/**
	 * 能做的事 / 做不了的事：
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
	 * 最近发生的事（三种局面共用）：Event = 种类中文名（大事写编年史的种类名）；EventOther = 对方的名字；EventWho = 主角是场景里的哪个人；Has（默认 true）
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
			const FString Name = E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindId(static_cast<EChronicleKind>(E.ChronicleKind))) : FString(GetWorldEventKindId(E.Kind));
			return Name == Kind && (!bOther || E.OtherName == OtherName) && (!bWho || E.Person == WhoHandle);
		});
		bool bWant = true;
		S.TryGetBoolField(TEXT("Has"), bWant);
		if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s recent events: expected %s '%s'"), *Who, bWant ? TEXT("to have") : TEXT("not to have"), *Kind)); }
	}

	/** 沙盘的「打印读数」（数值统一调）：标出哪个沙盘、第几步、第几年，再打一份与长跑同格式的 [XW.Econ] */
	void Report(FRun& Run, int32 Index)
	{
		UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' step %d turn %d"), *Run.Name, Index + 1, Run.World.GetCurrentTurn());
		XWSimStats::PrintEconNow(Run.World);
	}
}
