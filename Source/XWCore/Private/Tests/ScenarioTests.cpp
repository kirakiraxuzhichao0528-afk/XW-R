// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试（ER-6-11d d2，用户 2026-09-29 定甲）：`Content/XW/Data/Scenarios/*.json`，一个文件一个场景。
// 一小块铺平的地图 + 写死的人 + 一串动作与检查，对不上就报是哪个场景的第几步。加场景不用重新编译。
// 格式见规格 12「场景测试」。

#include "Misc/AutomationTest.h"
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
#include "World/LandmarkTrials.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Commands.h"
#include "World/Observation.h"
#include "World/CivilizationBirth.h"
#include "Entity/DistrictRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Improving.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Crafting.h"
#include "World/AppeasementTypes.h"
#include "World/Treasure.h"
#include "World/Creeds.h"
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
#include "World/YogStart.h"
#include "World/PlayerEvents.h"
#include "World/Diplomacy.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace XWScenario
{
	struct FRun
	{
		FXWWorld World;
		TMap<FString, FPersonHandle> People;   // 场景里的 Id → 人
		TMap<FString, FCityHandle> Cities;     // 场景里的城名 → 城
		TArray<FCivilizationHandle> CivList;   // 文明序号 → 文明
		TMap<FString, FItemHandle> Maps;       // 场景里的图名 → 秘藏神谕（ER-6-11g pre-2）
		TMap<FString, FItemHandle> Items;      // 场景里的东西名 → 道具（ER-6-11g pre-3）
		TArray<FString> Errors;
		FString Name;
		FRunReport LastCast;   // 上一次 Cast 的执行报告
		XWCombat::FActReport LastAct;   // 上一次 Attack（出手）的报告
		TMap<FString, float> Marks;     // Mark 记下的神性

		void Fail(int32 Step, const FString& Why) { Errors.Add(FString::Printf(TEXT("「%s」第 %d 步：%s"), *Name, Step + 1, *Why)); }

		FPersonHandle Get(const FString& Id) const { const FPersonHandle* H = People.Find(Id); return H ? *H : FPersonHandle(); }
		FPerson* Person(const FString& Id) { return World.GetEntities().FindPerson(Get(Id)); }
		FString NameOf(FPersonHandle H) const
		{
			for (const TPair<FString, FPersonHandle>& P : People) { if (P.Value == H) { return P.Key; } }
			return TEXT("?");
		}
	};

	/** 这座城成长所需食物（含信条 · 新生，与世界结算同一条路：GetFoodRequiredForNextPop + GetEffect）（ER-6-11f b1） */
	float FoodToGrow(FRun& Run, FCityHandle CityHandle)
	{
		const FCity* City = Run.World.GetCities().Find(CityHandle);
		if (!City) { return 0.0f; }
		return XWCityGrowth::GetFoodRequiredForNextPop(City->Citizens.Num(), Run.World.GrowthParams,
			XWCreeds::GetEffect(Run.World, City->Civilization, TEXT("GrowthFoodPercent")));
	}

	/** 城的几项数（ER-6-11f b2）：与世界结算走同一个函数 */
	const TArray<const TCHAR*>& CityStatNames()
	{
		static const TArray<const TCHAR*> Names = { TEXT("安宁"), TEXT("忠诚"), TEXT("住房"), TEXT("城界文化"), TEXT("交战恢复"), TEXT("修复"), TEXT("城墙减伤"),
			TEXT("被动权重"), TEXT("被动半径"), TEXT("本国神几率") };
		return Names;
	}

	float CityStat(FRun& Run, FCityHandle City, const FString& Stat)
	{
		if (Stat == TEXT("安宁")) { return XWSerenity::ComputeCitySerenity(City, Run.World).GetTotal(); }
		if (Stat == TEXT("忠诚")) { return XWLoyalty::Compute(City, Run.World).GetNet(); }
		if (Stat == TEXT("住房")) { return Run.World.ComputeCityHousing(City); }
		if (Stat == TEXT("城界文化")) { return XWBorders::GetCultureCost(Run.World, City); }
		if (Stat == TEXT("交战恢复")) { return XWCombat::GetCityEngagedRecovery(Run.World, City); }
		if (Stat == TEXT("修复")) { return XWImprove::GetRepairCost(Run.World, City); }
		if (Stat == TEXT("城墙减伤")) { return XWCityDefense::GetWallReduction(Run.World, City) * 100.0f; }
		if (Stat == TEXT("被动权重")) { return XWMissionary::GetPassiveWeight(Run.World, City, City); }   // 对任意城（这里取自己，商路 0）
		if (Stat == TEXT("被动半径")) { return (float)XWMissionary::GetPassiveRadius(Run.World, City); }
		if (Stat == TEXT("本国神几率"))
		{
			const FCity* C = Run.World.GetCities().Find(City);
			const FCivilization* Civ = C ? Run.World.GetEntities().FindCivilization(C->Civilization) : nullptr;
			return Civ ? XWMissionary::GetPassiveChance(Run.World, City, Civ->PrimaryGod, 1.0f) * 100.0f : 0.0f;
		}
		return 0.0f;
	}

	bool FindAttackResult(const FString& Text, EAttackResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoAttacker"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NoAttacksLeft"),
			TEXT("NoTarget"), TEXT("NotHostile"), TEXT("OutOfRange"), TEXT("CliffBlocked"), TEXT("NotYourTurn"), TEXT("NothingToDo"), TEXT("CityDefenseEmpty"), TEXT("CityCannotShoot") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EAttackResult::Num, "EAttackResult 名字表要跟枚举一起改");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = (EAttackResult)I; return true; } }
		return false;
	}

	bool FindFallenResult(const FString& Text, EFallenActionResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoActor"), TEXT("NotOnMap"), TEXT("ActorDown"), TEXT("NoAttacksLeft"), TEXT("NoFallen"),
			TEXT("NotDowned"), TEXT("NotSameTile"), TEXT("NotHostile"), TEXT("NotFriendly"), TEXT("NoCity"), TEXT("NotEnoughAppeasement"), TEXT("NotYourTurn") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EFallenActionResult::Num, "EFallenActionResult 名字表要跟枚举一起改");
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

	/** 造世界：生成一张小图、按场景的文明数与人数生成人，然后整张图铺成同一层的草原平地，再把人摆好 */
	bool Build(FRun& Run, const FJsonObject& Json)
	{
		const TArray<TSharedPtr<FJsonValue>>* PeopleJson = nullptr;
		if (!Json.TryGetArrayField(TEXT("People"), PeopleJson)) { Run.Errors.Add(Run.Name + TEXT("：没有 People")); return false; }

		int32 CivCount = 2;
		Json.TryGetNumberField(TEXT("Civs"), CivCount);
		TArray<int32> PerCiv;
		PerCiv.SetNumZeroed(FMath::Max(CivCount, 1));
		for (const TSharedPtr<FJsonValue>& V : *PeopleJson)
		{
			if (V->AsObject()->HasField(TEXT("Monster"))) { continue; }   // 怪物不占文明的人（d4-a）
			const int32 C = (int32)V->AsObject()->GetNumberField(TEXT("Civ"));
			if (!PerCiv.IsValidIndex(C)) { Run.Errors.Add(FString::Printf(TEXT("%s：Civ %d 超出 Civs"), *Run.Name, C)); return false; }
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
				if (!Civ || !Want.IsSet()) { Run.Errors.Add(Run.Name + TEXT("：CivGods 写错了 ") + Pair.Key); return false; }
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
		for (FPersonHandle H : All) { Run.World.TakePersonOffMap(H); }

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
				if (!O.TryGetArrayField(TEXT("Tile"), MTile) || MTile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT("：") + Id + TEXT(" 的 Tile 要写 [列, 行]")); return false; }
				const int32 MIndex = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*MTile)[0]->AsNumber(), (int32)(*MTile)[1]->AsNumber()));
				const FMonsterDef* Def = XWMonsters::Find(FName(*Species));
				const FPersonHandle MH = Def ? XWMonsters::Spawn(Run.World, Def->Id, MIndex) : FPersonHandle();
				if (!MH.IsSet()) { Run.Errors.Add(Run.Name + TEXT("：怪物 ") + Id + TEXT("（") + Species + TEXT("）生不出来")); return false; }
				Run.People.Add(Id, MH);
				Taken.Add(MH);
				FPerson& M = *Run.World.GetEntities().FindPerson(MH);
				double MDiv = 0.0;
				if (O.TryGetNumberField(TEXT("Divinity"), MDiv)) { M.BoundReason = (float)MDiv; }
				continue;
			}
			const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
			const TArray<FPersonHandle>* Pool = Civs.IsValidIndex(C) ? ByCiv.Find(Civs[C]) : nullptr;
			if (!Pool || !Pool->IsValidIndex(Used[C])) { Run.Errors.Add(FString::Printf(TEXT("%s：文明 %d 生成的人不够（要第 %d 个）"), *Run.Name, C, Used[C] + 1)); return false; }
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
					if ((*Attr)->TryGetNumberField(GetAttributeName((EAttribute)A), Value)) { P.Attributes.Values[A] = (float)Value; }
				}
			}
			double Divinity = 50.0;
			O.TryGetNumberField(TEXT("Divinity"), Divinity);
			P.BoundReason = (float)Divinity;
			P.WoundedTroops = 0.0f;
			P.bIncapacitated = false;
			P.DownedTurn = INDEX_NONE;
			P.LastEngagedTurn = INDEX_NONE;
			bool bRogue = false;
			O.TryGetBoolField(TEXT("Rogue"), bRogue);
			P.bRogue = bRogue;
			FString RankName;   // 序列中文名（凡人 / 初阶非凡者 …；ER-6-11e a）
			if (O.TryGetStringField(TEXT("Rank"), RankName) && !XWData::FindEnumByName(RankName, &GetSequenceRankName, P.Rank))
			{
				Run.Errors.Add(Run.Name + TEXT("：不认识序列 ") + RankName); return false;
			}
			int32 FaithCiv = -2;   // 信仰：文明序号 = 信那个文明的神；-1 = 没信仰；不写 = 不动（ER-6-11e b）
			if (O.TryGetNumberField(TEXT("Faith"), FaithCiv))
			{
				if (FaithCiv < 0) { P.BelievedGod = FGodHandle(); }
				else if (const FCivilization* FC = Civs.IsValidIndex(FaithCiv) ? Run.World.GetEntities().FindCivilization(Civs[FaithCiv]) : nullptr) { P.BelievedGod = FC->PrimaryGod; }
				else { Run.Errors.Add(Run.Name + TEXT("：Faith 的文明序号不对")); return false; }
			}
			const TSharedPtr<FJsonObject>* Growth = nullptr;   // 成长直接写（{"智力":1.2}；ER-6-11g a）
			if (O.TryGetObjectField(TEXT("Growth"), Growth))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Growth)->TryGetNumberField(GetAttributeName((EAttribute)A), Value)) { P.Attributes.Growth[A] = (float)Value; }
				}
			}
			double Capacity = 0.0;   // 理性容量（差额从犹格池里取 / 还回去，守恒；ER-6-11g a）
			if (O.TryGetNumberField(TEXT("Capacity"), Capacity))
			{
				const float Delta = (float)Capacity - P.ReasonCapacity;
				if (Delta > 0.0f) { P.ReasonCapacity += Run.World.GetReasonPool().Withdraw(Delta); }
				else if (Delta < 0.0f) { Run.World.GetReasonPool().Deposit(-Delta); P.ReasonCapacity += Delta; }
			}
			const TSharedPtr<FJsonObject>* Gear = nullptr;   // 装备加值缓存直接写（{"智力":5}）
			if (O.TryGetObjectField(TEXT("EquipBonus"), Gear))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Gear)->TryGetNumberField(GetAttributeName((EAttribute)A), Value)) { P.EquipBonus[A] = (float)Value; }
				}
			}
			for (int32 I = 0; I < FPerson::SkillSlotCount; ++I) { P.SkillSlots[I] = NAME_None; }
			const TArray<TSharedPtr<FJsonValue>>* Skills = nullptr;
			if (O.TryGetArrayField(TEXT("Skills"), Skills))
			{
				// 直接写槽（不走 Equip 的门槛检查）；名字或 Id 都认
				for (int32 I = 0; I < Skills->Num() && I < FPerson::SkillSlotCount; ++I)
				{
					const FString Text = (*Skills)[I]->AsString();
					const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*Text));   // 构筑池或神赐术式（ER-6-11g c1）
					if (!Skill) { for (const FNeutralSkillDef& D : XWNeutralSkills::GetAll()) { if (D.Name == Text) { Skill = &D; break; } } }
					if (!Skill) { Run.Errors.Add(Run.Name + TEXT("：找不到术式 ") + Text); return false; }
					P.SkillSlots[I] = Skill->Id;
				}
			}
			P.AttacksLeft = Run.World.CombatParams.AttacksPerTurn;
			P.MaxMovement = Run.World.ComputeMaxMovement(P);   // 四维、序列都按场景写的定下来了，移动力上限跟着重算（2026-10-03）
			P.MovementLeft = P.MaxMovement;

			FString InCity;
			if (O.TryGetStringField(TEXT("InCity"), InCity))
			{
				PendingCitizens.Add(H, InCity);   // 一开始就在城里（市民）：建完城再收
				continue;
			}
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			if (!O.TryGetArrayField(TEXT("Tile"), Tile) || Tile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT("：") + Id + TEXT(" 的 Tile 要写 [列, 行]")); return false; }
			const int32 Index = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			if (!Run.World.PlacePersonAt(H, Index)) { Run.Errors.Add(Run.Name + TEXT("：") + Id + TEXT(" 放不上去")); return false; }
		}
		// 文明设置：{"CivSetup":[{"Civ":0,"Unlock":["Tech.Masonry"],"Era":1}]}（点亮连前置；时代直接写）
		const TArray<TSharedPtr<FJsonValue>>* Setups = nullptr;
		if (Json.TryGetArrayField(TEXT("CivSetup"), Setups))
		{
			for (const TSharedPtr<FJsonValue>& V : *Setups)
			{
				const FJsonObject& O = *V->AsObject();
				const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
				FCivilization* Civ = Civs.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Civs[C]) : nullptr;
				if (!Civ) { Run.Errors.Add(Run.Name + TEXT("：CivSetup 的文明不存在")); return false; }
				const TArray<TSharedPtr<FJsonValue>>* Unlocks = nullptr;
				if (O.TryGetArrayField(TEXT("Unlock"), Unlocks))
				{
					TFunction<void(FName)> Grant = [&](FName Id)
					{
						const FProgressNode* Node = Run.World.GetTrees().FindNode(Id);
						if (!Node || Civ->Progress.HasResearched(Id)) { return; }
						for (FName Pre : Node->Prerequisites) { Grant(Pre); }
						Civ->Progress.Researched.Add(Id);
					};
					for (const TSharedPtr<FJsonValue>& U : *Unlocks)
					{
						if (!Run.World.GetTrees().FindNode(FName(*U->AsString()))) { Run.Errors.Add(Run.Name + TEXT("：没有节点 ") + U->AsString()); return false; }
						Grant(FName(*U->AsString()));
					}
				}
				int32 Era = -1;
				if (O.TryGetNumberField(TEXT("Era"), Era)) { Civ->Progress.Era = Era; }
				const TSharedPtr<FJsonObject>* Treasury = nullptr;   // {"信仰":20}（ER-6-11f b1）
				if (O.TryGetObjectField(TEXT("Treasury"), Treasury))
				{
					for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
					{
						double Amount = 0.0;
						if ((*Treasury)->TryGetNumberField(GetYieldName((EYieldType)Y), Amount)) { Civ->Treasury.Values[Y] = (float)Amount; }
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
				if (!Founder.IsSet() || !Run.World.PlacePersonAt(Founder, Tile)) { Run.Errors.Add(Run.Name + TEXT("：建城 ") + CityName + TEXT(" 找不到开国者或站不上去")); return false; }
				Taken.Add(Founder);
				const FCityHandle City = Run.World.FoundCityAt(Tile, Civs[C], CityName, Founder);
				if (!City.IsSet()) { Run.Errors.Add(Run.Name + TEXT("：建不了城 ") + CityName); return false; }
				Run.World.KillPerson(Founder);
				Run.Cities.Add(CityName, City);
				// 区域：{"Districts":[{"Type":"Encampment","Tile":[列,行]}]}——测试摆环境，直接塞（跳过放置规则）
				const TArray<TSharedPtr<FJsonValue>>* DistrictsJson = nullptr;
				if (O.TryGetArrayField(TEXT("Districts"), DistrictsJson))
				{
					for (const TSharedPtr<FJsonValue>& DV : *DistrictsJson)
					{
						const FJsonObject& DO = *DV->AsObject();
						EDistrictType Type = EDistrictType::Num;
						for (int32 K = 0; K < (int32)EDistrictType::Num; ++K) { if (DO.GetStringField(TEXT("Type")) == GetDistrictTypeId((EDistrictType)K)) { Type = (EDistrictType)K; } }
						if (Type == EDistrictType::Num) { Run.Errors.Add(Run.Name + TEXT("：区域类型写错了")); return false; }
						FDistrict NewDistrict;
						NewDistrict.Type = Type;
						NewDistrict.TileIndex = TileAt(Run, DO, TEXT("Tile"));
						NewDistrict.City = City;
						Run.World.GetDistricts().AddPrebuiltDistrict(MoveTemp(NewDistrict));
					}
				}
				// 城里的建筑：{"Buildings":["AncientWalls"]}，直接建在它要的区域上
				const TArray<TSharedPtr<FJsonValue>>* Buildings = nullptr;
				if (O.TryGetArrayField(TEXT("Buildings"), Buildings))
				{
					for (const TSharedPtr<FJsonValue>& BV : *Buildings)
					{
						const FBuildingDef* Def = XWBuilding::Find(FName(*BV->AsString()));
						TArray<FDistrictHandle> Ds;
						Run.World.GetDistricts().GetDistrictsOf(City, Ds);
						bool bBuilt = false;
						for (FDistrictHandle DH : Ds)
						{
							const FDistrict* D = Run.World.GetDistricts().Find(DH);
							if (Def && D && D->Type == Def->RequiredDistrict) { bBuilt = Run.World.GetDistricts().AddBuilding(DH, Def->Id); break; }
						}
						if (!bBuilt) { Run.Errors.Add(Run.Name + TEXT("：建不了 ") + BV->AsString()); return false; }
					}
				}
			}
		}
		for (const TPair<FPersonHandle, FString>& Pending : PendingCitizens)
		{
			const FCityHandle* City = Run.Cities.Find(Pending.Value);
			if (!City) { Run.Errors.Add(Run.Name + TEXT("：InCity 没有这座城 ") + Pending.Value); return false; }
			Run.World.GetCities().AddCitizen(*City, Pending.Key, Run.World.GetEntities());
		}

		for (FPersonHandle H : All) { if (!Taken.Contains(H)) { Run.World.KillPerson(H); } }
		double Roll = -1.0;
		if (Json.TryGetNumberField(TEXT("FixedRoll"), Roll)) { Run.World.DebugFixedDamageRoll = (float)Roll; }   // 伤害那一掷固定
		if (Json.TryGetNumberField(TEXT("PassiveRoll"), Roll)) { Run.World.DebugPassiveRoll = (float)Roll; }   // 被动传播那一掷固定（ER-6-11e c）
		if (Json.TryGetNumberField(TEXT("TreasureRoll"), Roll)) { Run.World.DebugTreasureRoll = (float)Roll; }   // 挖宝那两掷固定（ER-6-11g pre-2）
		if (Json.TryGetNumberField(TEXT("OpRoll"), Roll)) { Run.World.DebugOpRoll = (float)Roll; }   // 指令几率与每跳几率那一掷固定（ER-6-11g c2）

		bool bAlways = false;
		Json.TryGetBoolField(TEXT("AlwaysFire"), bAlways);
		Run.World.bDebugSkillsAlwaysFire = bAlways;   // 术式几率一律当 100%
		Run.World.bDebugKeepSkillSlots = true;        // 场景里的术式槽是写死的，不按解开 / 兵种卸
		bool bIgnoreWeapons = false;
		Json.TryGetBoolField(TEXT("IgnoreWeapons"), bIgnoreWeapons);
		Run.World.bDebugIgnoreSkillWeapon = bIgnoreWeapons;   // 神赐术式不看主手兵种（ER-6-11g c3a）
		for (const TPair<FString, FPersonHandle>& P : Run.People) { XWSkillSlots::RefreshWeaponFlags(Run.World, P.Value); }   // 兵种不符的槽（c5c）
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
				return Text == GetCommandVerbName(C.Verb) && (!bTile || C.Tile == Tile) && (!bTarget || C.Target == Target) && (!bId || C.Id == FName(*IdText));
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 能做的事里想要%s「%s」"), *Who, bWant ? TEXT("有") : TEXT("没有"), *Text)); }
		}
		if (S.TryGetStringField(TEXT("Unavailable"), Text))
		{
			const FObservedUnavailable* U = Unavailable.FindByPredicate([&Text](const FObservedUnavailable& X)
			{
				return X.Verb != ECommandVerb::Num && Text == GetCommandVerbName(X.Verb);
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			FString Code;
			if ((U != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 做不了的事里想要%s「%s」"), *Who, bWant ? TEXT("有") : TEXT("没有"), *Text)); }
			else if (U && S.TryGetStringField(TEXT("Code"), Code) && U->Code != Code) { Run.Fail(Index, FString::Printf(TEXT("「%s」做不了的原因想要 %s，实际 %s（%s）"), *Text, *Code, *U->Code, *U->Text)); }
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
			const FString Name = E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindName((EChronicleKind)E.ChronicleKind)) : FString(GetWorldEventKindName(E.Kind));
			return Name == Kind && (!bOther || E.OtherName == OtherName) && (!bWho || E.Person == WhoHandle);
		});
		bool bWant = true;
		S.TryGetBoolField(TEXT("Has"), bWant);
		if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 最近发生的事里想要%s「%s」"), *Who, bWant ? TEXT("有") : TEXT("没有"), *Kind)); }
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
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Verb")), &GetCommandVerbName, C.Verb)) { Run.Fail(Index, TEXT("Cmd 的 Verb 不认识")); return true; }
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
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindName, Kind)) { Run.Fail(Index, TEXT("Cmd 交易项的 Kind 写错了")); return true; }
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
			if (!XWCommand::FromJson(Run.World, Json, Parsed, Error)) { Run.Fail(Index, TEXT("指令 JSON 读不回来：") + Error + TEXT("｜") + Json); return true; }
			if (XWCommand::ToJson(Run.World, Parsed) != Json) { Run.Fail(Index, TEXT("指令 JSON 来回不一致：") + Json); return true; }

			bool bDryRun = false;
			S.TryGetBoolField(TEXT("DryRun"), bDryRun);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult Got = bDryRun ? XWCommand::Check(Run.World, Parsed) : XWCommand::Issue(Run.World, Parsed);
			bool bExpectFail = false;
			if (S.TryGetBoolField(TEXT("ExpectFail"), bExpectFail) && bExpectFail)   // 只要求失败，不限定原因（原因受随机四维等影响时用）
			{
				if (Got.bOk) { Run.Fail(Index, FString::Printf(TEXT("指令「%s」：想要失败，实际成功"), GetCommandVerbName(C.Verb))); }
				return true;
			}
			if (Got.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("指令「%s」：想要 %s，实际 %s（%s）"), GetCommandVerbName(C.Verb), *Want, *Got.Code, *Got.Text)); }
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
				if (S.TryGetBoolField(TEXT("Seen"), bWant) && (Seen != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 想要%s看见 %s"), *Who, bWant ? TEXT("") : TEXT("不"), *Text)); return true; }
				if (S.TryGetBoolField(TEXT("Rank"), bWant) && (!Seen || Seen->bRankKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s 的序列想要%s给"), *Text, bWant ? TEXT("") : TEXT("不"))); }
				if (S.TryGetBoolField(TEXT("Divinity"), bWant) && (!Seen || Seen->bDivinityKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s 的神性想要%s给"), *Text, bWant ? TEXT("") : TEXT("不"))); }
			}
			if (S.HasField(TEXT("Tile")))
			{
				const int32 T = TileAt(Run, S, TEXT("Tile"));
				const FObservedTile* Tile = Obs.Tiles.FindByPredicate([T](const FObservedTile& X) { return X.Tile == T; });
				const FString Got = !Tile ? FString(TEXT("没有")) : Tile->bVisible ? FString(TEXT("正看着")) : FString(TEXT("记忆中"));
				if (S.TryGetStringField(TEXT("Known"), Text) && Text != Got) { Run.Fail(Index, FString::Printf(TEXT("那一格想要「%s」，实际「%s」"), *Text, *Got)); }
				int32 Count = 0;
				if (S.TryGetNumberField(TEXT("Remembered"), Count) && (!Tile || Tile->RememberedCount != Count)) { Run.Fail(Index, FString::Printf(TEXT("记忆中的人数想要 %d，实际 %d"), Count, Tile ? Tile->RememberedCount : -1)); }
			}
			CheckObservedActions(Run, Index, S, Who, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, Who, Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("局面转不出 JSON")); }
		}
		else if (Check == TEXT("ObsCity"))
		{
			// 城主的局面（AI 第 b3 步）：City = 哪座城；Issuer = 想要的下令人（城主，空缺时王）；Person + Seen = 6 格内看不看得见这个人（威胁）；
			//   DistrictSite = 区域中文名或 Id + Has = 部件里有没有这种区域；Craft = 打造部件给没给；Action / Unavailable 同 Obs
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			if (!City) { Run.Fail(Index, TEXT("没有这座城：") + CityName); return true; }
			const FCityObservation Obs = XWObserve::ObserveCity(Run.World, *City);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, FString::Printf(TEXT("「%s」的下令人想要 %s"), *CityName, *Text)); }
			if (S.TryGetStringField(TEXT("Person"), Text))
			{
				const FPersonHandle Target = Run.Get(Text);
				const bool bGot = Obs.People.ContainsByPredicate([Target](const FObservedPerson& P) { return P.Handle == Target; });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Seen"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("「%s」想要%s看见 %s"), *CityName, bWant ? TEXT("") : TEXT("不"), *Text)); }
			}
			if (S.TryGetStringField(TEXT("DistrictSite"), Text))
			{
				const bool bGot = Obs.DistrictSites.ContainsByPredicate([&Text](const FPlacementParts& P)
				{
					return Text == GetDistrictTypeName(P.DistrictType) || Text == GetDistrictTypeId(P.DistrictType);
				});
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("「%s」排区域的部件里想要%s「%s」"), *CityName, bWant ? TEXT("有") : TEXT("没有"), *Text)); }
			}
			bool bSpecialistsWork = false;   // 当专家的人里有没有人还在耕地（AI d4）
			if (S.TryGetBoolField(TEXT("SpecialistsWork"), bSpecialistsWork))
			{
				const bool bGot = Obs.Citizens.ContainsByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet() && C.WorkTile != INDEX_NONE; });
				if (bGot != bSpecialistsWork) { Run.Fail(Index, FString::Printf(TEXT("「%s」的专家想要%s人在耕地"), *CityName, bSpecialistsWork ? TEXT("有") : TEXT("没"))); }
			}
			int32 SpecialistCount = 0;   // 本城专家几个（AI d4）
			if (S.TryGetNumberField(TEXT("Specialists"), SpecialistCount))
			{
				const int32 Got = Obs.Citizens.FilterByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet(); }).Num();
				if (Got != SpecialistCount) { Run.Fail(Index, FString::Printf(TEXT("「%s」的专家想要 %d 个，实际 %d 个"), *CityName, SpecialistCount, Got)); }
			}
			bool bCraft = false;
			if (S.TryGetBoolField(TEXT("Craft"), bCraft) && Obs.Craft.bListed != bCraft) { Run.Fail(Index, FString::Printf(TEXT("「%s」打造部件想要%s给"), *CityName, bCraft ? TEXT("") : TEXT("不"))); }
			CheckObservedActions(Run, Index, S, CityName, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, CityName, Obs.Events);
			if (S.TryGetStringField(TEXT("KingOrder"), Text))
			{
				// 王这回合下了什么（b5）：KingOrder = 动词中文名；Has（默认 true）
				const bool bGot = Obs.KingOrders.ContainsByPredicate([&Text](const FCommandLogEntry& E) { return Text == GetCommandVerbName(E.Verb); });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("「%s」的王的指令里想要%s「%s」"), *CityName, bWant ? TEXT("有") : TEXT("没有"), *Text)); }
			}
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("城的局面转不出 JSON")); }
		}
		else if (Check == TEXT("ObsCiv"))
		{
			// 王的局面（AI 第 b4 步）：Civ = 文明下标；Issuer = 想要的下令人（王）；Knows = 别国下标 + Has = 认不认识；
			//   Intel（"L1 地理"…）+ Of = 别国下标；Blocked = 外交动词中文名 + Of + Code = 那个国家块里记的下不了；DealWith = 有没有和它的交易部件；Action / Unavailable 同 Obs（ActionTarget 不用）
			const FCivilizationHandle Civ = Run.CivList.IsValidIndex((int32)S.GetNumberField(TEXT("Civ"))) ? Run.CivList[(int32)S.GetNumberField(TEXT("Civ"))] : FCivilizationHandle();
			const FCivObservation Obs = XWObserve::ObserveCivilization(Run.World, Civ);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, TEXT("王的局面下令人想要 ") + Text); }
			auto Other = [&Run, &S](const TCHAR* Field) { int32 I = INDEX_NONE; S.TryGetNumberField(Field, I); return Run.CivList.IsValidIndex(I) ? Run.CivList[I] : FCivilizationHandle(); };
			const FObservedCiv* Of = nullptr;
			if (S.HasField(TEXT("Of")))
			{
				const FCivilizationHandle H = Other(TEXT("Of"));
				Of = Obs.Others.FindByPredicate([H](const FObservedCiv& C) { return C.Handle == H; });
				if (!Of) { Run.Fail(Index, TEXT("王的局面里没有 Of 指的那个国家")); return true; }
			}
			if (S.HasField(TEXT("Knows")))
			{
				const FCivilizationHandle H = Other(TEXT("Knows"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.Others.ContainsByPredicate([H](const FObservedCiv& C) { return C.Handle == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("王想要%s认识那个国家"), bWant ? TEXT("") : TEXT("不"))); }
			}
			if (Of && S.TryGetStringField(TEXT("Intel"), Text) && Text != GetIntelLayerName(Of->Intel)) { Run.Fail(Index, FString::Printf(TEXT("情报层想要 %s，实际 %s"), *Text, GetIntelLayerName(Of->Intel))); }
			if (Of && S.TryGetStringField(TEXT("Blocked"), Text))
			{
				const FObservedUnavailable* U = Of->Blocked.FindByPredicate([&Text](const FObservedUnavailable& X) { return Text == GetCommandVerbName(X.Verb); });
				FString Code;
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if ((U != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("那个国家的块里想要%s记「%s」下不了"), bWant ? TEXT("") : TEXT("不"), *Text)); }
				else if (U && S.TryGetStringField(TEXT("Code"), Code) && U->Code != Code) { Run.Fail(Index, FString::Printf(TEXT("「%s」下不了的原因想要 %s，实际 %s（%s）"), *Text, *Code, *U->Code, *U->Text)); }
			}
			if (S.HasField(TEXT("DealWith")))
			{
				const FCivilizationHandle H = Other(TEXT("DealWith"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.DealParts.ContainsByPredicate([H](const FDealParts& P) { return P.Partner == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("交易部件里想要%s那个国家"), bWant ? TEXT("有") : TEXT("没有"))); }
			}
			CheckObservedActions(Run, Index, S, TEXT("王"), Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, TEXT("王"), Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("文明的局面转不出 JSON")); }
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
				return (Verb.IsEmpty() || Verb == GetCommandVerbName(E.Verb)) && (Source.IsEmpty() || Source == GetCommandSourceName(E.Source))
					&& (!WhoHandle.IsSet() || E.Issuer == WhoHandle) && (!bOk || E.Result.bOk == bOkWant)
					&& (!bId || E.Command.Contains(FString::Printf(TEXT("\"Id\":\"%s\""), *IdText)));
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("指令日志里想要%s「%s」%s"), bWant ? TEXT("有") : TEXT("没有"), *Verb, *IdText)); }
		}
		else if (Check == TEXT("CmdLog"))
		{
			// 指令日志（AI 第 a 步）：Count（总条数）；或看最后一条：Verb、Code、Who（下令的人）、Source、Role
			const TArray<FCommandLogEntry>& Log = Run.World.CommandLog;
			int32 Count = 0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Log.Num() != Count) { Run.Fail(Index, FString::Printf(TEXT("指令日志想要 %d 条，实际 %d"), Count, Log.Num())); return true; }
			if (!S.HasField(TEXT("Verb")) && !S.HasField(TEXT("Code")) && !S.HasField(TEXT("Source")) && !S.HasField(TEXT("Role")) && Who.IsEmpty()) { return true; }
			if (Log.Num() == 0) { Run.Fail(Index, TEXT("指令日志是空的")); return true; }
			const FCommandLogEntry& Last = Log.Last();
			FString Text;
			if (S.TryGetStringField(TEXT("Verb"), Text) && Text != GetCommandVerbName(Last.Verb)) { Run.Fail(Index, FString::Printf(TEXT("最后一条想要「%s」，实际「%s」"), *Text, GetCommandVerbName(Last.Verb))); }
			if (S.TryGetStringField(TEXT("Code"), Text) && Text != Last.Result.Code) { Run.Fail(Index, FString::Printf(TEXT("最后一条结果想要 %s，实际 %s"), *Text, *Last.Result.Code)); }
			if (S.TryGetStringField(TEXT("Source"), Text) && Text != GetCommandSourceName(Last.Source)) { Run.Fail(Index, FString::Printf(TEXT("最后一条来源想要「%s」，实际「%s」"), *Text, GetCommandSourceName(Last.Source))); }
			if (S.TryGetStringField(TEXT("Role"), Text) && Text != GetCommandRoleName(Last.Role)) { Run.Fail(Index, FString::Printf(TEXT("最后一条身份想要「%s」，实际「%s」"), *Text, GetCommandRoleName(Last.Role))); }
			if (!Who.IsEmpty() && Run.Get(Who) != Last.Issuer) { Run.Fail(Index, FString::Printf(TEXT("最后一条想要是 %s 下的"), *Who)); }
		}
		else { return false; }
		return true;
	}

	/** 外交的场景动作与检查（外交 w1~w3）：从 RunStep 拆出来——那条 else if 链太长，MSVC 报「块嵌套太深」。处理了返回 true */
	bool RunDiploStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Diplo"))
		{
			// 直接设两个文明的关系（外交 w1）：{"Do":"Diplo","A":0,"B":1,"State":"和平" | "戒备" | "交战"}
			const int32 A = (int32)S.GetNumberField(TEXT("A")), B = (int32)S.GetNumberField(TEXT("B"));
			EDiplomaticState State = EDiplomaticState::Num;
			if (!Run.CivList.IsValidIndex(A) || !Run.CivList.IsValidIndex(B) || !XWData::FindEnumByName(S.GetStringField(TEXT("State")), &GetDiplomaticStateName, State))
			{
				Run.Fail(Index, TEXT("Diplo 的文明序号或关系写错了")); return true;
			}
			XWDiplomacy::SetState(Run.World.GetEntities(), Run.CivList[A], Run.CivList[B], State, Run.World.GetCurrentTurn());
		}
		else if (Do == TEXT("DiploOrder"))
		{
			// 王下外交指令（外交 w2）：{"Do":"DiploOrder","By":0,"Target":1,"Order":"宣布戒备" | "解除戒备" | "正式宣战" | "突袭宣战" | "提议议和" | "同意议和" | "拒绝议和","Expect":"Ok"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Target = (int32)S.GetNumberField(TEXT("Target"));
			EDiploOrder Order = EDiploOrder::Num;
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Order")), &GetDiploOrderName, Order))
			{
				Run.Fail(Index, TEXT("DiploOrder 的文明序号或指令写错了")); return true;
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDiploOrderResult Got = XWDiplomacy::Issue(Run.World, Run.CivList[By], Run.CivList[Target], Order);
			if (Want != GetDiploOrderResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("%s：想要 %s，实际 %s"), GetDiploOrderName(Order), *Want, GetDiploOrderResultName(Got))); }
		}
		else if (Do == TEXT("Friction"))
		{
			// 直接设信仰摩擦（外交 w2b）：{"Do":"Friction","From":0,"Toward":1,"Value":19.9}
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("Friction 的文明序号写错了")); return true; }
			Civ->FaithFriction.Add(Run.CivList[Toward], (float)S.GetNumberField(TEXT("Value")));
		}
		else if (Do == TEXT("IntelGrant"))
		{
			// 直接给情报层的额外授予（外交 w3）：{"Do":"IntelGrant","Viewer":0,"Target":1,"Layer":"L4 心智"}
			const int32 Viewer = (int32)S.GetNumberField(TEXT("Viewer")), Target = (int32)S.GetNumberField(TEXT("Target"));
			EIntelLayer Layer = EIntelLayer::Num;
			FCivilizationKnowledge* Knowledge = Run.CivList.IsValidIndex(Viewer) ? Run.World.GetKnowledgeSystemMutable().Find(Run.CivList[Viewer]) : nullptr;
			if (!Knowledge || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Layer")), &GetIntelLayerName, Layer))
			{
				Run.Fail(Index, TEXT("IntelGrant 的文明序号或层名写错了")); return true;
			}
			Knowledge->SetIntelGrant(Run.CivList[Target], Layer);
		}
		else if (Do == TEXT("Deal"))
		{
			// 提交易 / 索要（外交 w4）：{"Do":"Deal","By":0,"Target":1,"Demand":false,"Gives":[…],"Wants":[…],"Expect":"Ok"}
			//   一项：{"Kind":"金币" | "每回合金币","Amount":20} · {"Kind":"资源","Id":"Iron","Amount":2} · {"Kind":"物品","Item":"场景物品名或图名"}
			//         · {"Kind":"图纸","Id":"Skill.200097"} · {"Kind":"城市","City":"甲二城","Stay":["人"]} · {"Kind":"承诺不传教"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Target = (int32)S.GetNumberField(TEXT("Target"));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("Deal 的文明序号写错了")); return true; }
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
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindName, Kind)) { Run.Fail(Index, TEXT("Deal 的 Kind 写错了")); return true; }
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
						if (!H) { Run.Fail(Index, TEXT("Deal 的物品名写错了：") + Text); return true; }
						D.Item = *H;
					}
					if (O.TryGetStringField(TEXT("City"), Text))
					{
						const FCityHandle* C = Run.Cities.Find(Text);
						if (!C) { Run.Fail(Index, TEXT("Deal 的城名写错了：") + Text); return true; }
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
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("提交易：想要 %s，实际 %s"), *Want, GetDealResultName(Got))); }
		}
		else if (Do == TEXT("DealAnswer"))
		{
			// 答复交易（外交 w4）：{"Do":"DealAnswer","By":1,"Proposer":0,"Accept":true,"Expect":"Ok"}
			const int32 By = (int32)S.GetNumberField(TEXT("By")), Proposer = (int32)S.GetNumberField(TEXT("Proposer"));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Proposer)) { Run.Fail(Index, TEXT("DealAnswer 的文明序号写错了")); return true; }
			bool bAccept = true;
			S.TryGetBoolField(TEXT("Accept"), bAccept);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDealResult Got = XWDiplomacy::AnswerDeal(Run.World, Run.CivList[By], Run.CivList[Proposer], bAccept);
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("答复交易：想要 %s，实际 %s"), *Want, GetDealResultName(Got))); }
		}
		else if (Do == TEXT("GiveItem"))
		{
			// 往首都库放一件装备 / 特质（外交 w4）：{"Do":"GiveItem","Civ":0,"Category":"装备" | "特质","Def":"Bow"（不写取这一类第一个）,"Id":"甲剑"}，可选 "Bonus":{"敏捷":2}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FString Category = S.GetStringField(TEXT("Category"));
			const FName CategoryId = Category == TEXT("装备") ? XWItems::GetEquipmentCategory() : Category == TEXT("特质") ? XWItems::GetTraitCategory() : NAME_None;
			FString DefText;
			FName Def = S.TryGetStringField(TEXT("Def"), DefText) ? FName(*DefText) : NAME_None;
			if (Def.IsNone() && !CategoryId.IsNone())
			{
				TArray<FName> Defs;
				XWItems::GetDefsByCategory(CategoryId, Defs);
				if (Defs.Num() > 0) { Def = Defs[0]; }
			}
			const FItemHandle H = Capital.IsSet() && !Def.IsNone() ? XWItems::Create(Run.World, Def, FItemLocation::InCity(Capital)) : FItemHandle();
			if (!H.IsSet()) { Run.Fail(Index, TEXT("GiveItem 的文明或种类写错了")); return true; }
			const TSharedPtr<FJsonObject>* Bonus = nullptr;   // 装备加值直接写（AI e5）：{"Bonus":{"敏捷":2}}
			if (S.TryGetObjectField(TEXT("Bonus"), Bonus))
			{
				FItemInstance* It = Run.World.Items.Find(H);
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if (It && (*Bonus)->TryGetNumberField(GetAttributeName((EAttribute)A), Value)) { It->EquipmentBonus[A] = (float)Value; }
				}
			}
			Run.Items.Add(S.GetStringField(TEXT("Id")), H);
		}
		else if (Do == TEXT("GiveBlueprint"))
		{
			// 给文明一张术式图纸（外交 w4）：{"Do":"GiveBlueprint","Civ":0,"Skill":"Skill.200097","Unlocked":false（不写 = 已解开）}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("GiveBlueprint 的文明写错了")); return true; }
			FSkillBlueprint B;
			B.Skill = FName(*S.GetStringField(TEXT("Skill")));
			B.bUnlocked = true;
			S.TryGetBoolField(TEXT("Unlocked"), B.bUnlocked);
			Civ->SkillBlueprints.Add(B);
		}
		else if (Do == TEXT("SetStock"))
		{
			// 直接设资源存量（外交 w4）：{"Do":"SetStock","Civ":0,"Resource":"Iron","Value":3}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("SetStock 的文明写错了")); return true; }
			Civ->ResourceStockpile.Add(FName(*S.GetStringField(TEXT("Resource"))), (float)S.GetNumberField(TEXT("Value")));
		}
		else if (Do == TEXT("Route"))
		{
			// 直接加一条商路（外交 w3）：{"Do":"Route","Who":"商人","From":"乙城","To":"甲城"}
			const FCityHandle* From = Run.Cities.Find(S.GetStringField(TEXT("From")));
			const FCityHandle* To = Run.Cities.Find(S.GetStringField(TEXT("To")));
			if (!From || !To) { Run.Fail(Index, TEXT("Route 的城写错了")); return true; }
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
			const FString Got = (Run.CivList.IsValidIndex(A) && Run.CivList.IsValidIndex(B)) ? GetDiplomaticStateName(XWDiplomacy::GetState(Run.World, Run.CivList[A], Run.CivList[B])) : TEXT("?");
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("关系想要「%s」，实际「%s」"), *Want, *Got)); }
		}
		else if (Check == TEXT("ZOC"))
		{
			// 这一格在不在 Who 的敌方控制区里（外交 w1）：Who、Tile、Is
			const FPerson* P = Run.Person(Who);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = P && Run.World.GetOccupancy().IsInHostileZoneOfControl(TileAt(Run, S, TEXT("Tile")), *P, Run.World.GetEntities(), Run.World.GetGrid());
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("控制区想要%s，实际%s"), bWant ? TEXT("挡") : TEXT("不挡"), bGot ? TEXT("挡") : TEXT("不挡"))); }
		}
		else if (Check == TEXT("Chronicle"))
		{
			// 编年史某一类有几条（外交 w2）：Kind（名字，如「宣战」）、Count
			EChronicleKind Kind = EChronicleKind::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetChronicleKindName, Kind)) { Run.Fail(Index, TEXT("Chronicle 的类别名写错了")); return true; }
			const int32 Got = Run.World.GetChronicle().CountOf(Kind);
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("编年史「%s」想要 %d 条，实际 %d"), GetChronicleKindName(Kind), Want, Got)); }
		}
		else if (Check == TEXT("Weariness"))
		{
			// 文明的厌战值（外交 w2）：Civ、Above / Below
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("Weariness 的文明不存在")); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Civ->WarWeariness < Below && Civ->WarWeariness > Above)) { Run.Fail(Index, FString::Printf(TEXT("厌战 %.2f 不在 (%s, %s) 里"), Civ->WarWeariness, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("LoyaltyPressure"))
		{
			// 一座城这回合某一项忠诚度压力（外交 w2）：City、Pressure（名字，如「厌战」）、Above / Below
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			ELoyaltyPressure Pressure = ELoyaltyPressure::Num;
			if (!City || !XWData::FindEnumByName(S.GetStringField(TEXT("Pressure")), &GetLoyaltyPressureName, Pressure)) { Run.Fail(Index, TEXT("LoyaltyPressure 的城或压力名写错了")); return true; }
			const float Got = XWLoyalty::Compute(*City, Run.World).Contributions[(int32)Pressure];
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("%s %.2f 不在 (%s, %s) 里"), GetLoyaltyPressureName(Pressure), Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("Opinion"))
		{
			// 关系值（外交 w3）：From、Toward；Source（来源名，如「对我宣战」；不写 = 总数）；Above / Below；可写 Level（友好 / 中立 / 敌视）
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("Opinion 的文明序号写错了")); return true; }
			const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(Run.World, Run.CivList[From], Run.CivList[Toward]);
			FString SourceName;
			float Got = B.Total;
			if (S.TryGetStringField(TEXT("Source"), SourceName))
			{
				EOpinionSource Source = EOpinionSource::Num;
				if (!XWData::FindEnumByName(SourceName, &GetOpinionSourceName, Source)) { Run.Fail(Index, TEXT("Opinion 的来源名写错了")); return true; }
				Got = B.Contributions[(int32)Source];
			}
			else { SourceName = TEXT("总数"); }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("关系值「%s」%.4f 不在 (%s, %s) 里"), *SourceName, Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
			FString Level;
			if (S.TryGetStringField(TEXT("Level"), Level) && Level != XWDiplomacy::GetOpinionLevelName(Run.World, B.Total))
			{
				Run.Fail(Index, FString::Printf(TEXT("关系档想要「%s」，实际「%s」"), *Level, XWDiplomacy::GetOpinionLevelName(Run.World, B.Total)));
			}
		}
		else if (Check == TEXT("Intel"))
		{
			// 实际情报层（外交 w3）：Viewer、Target、Layer（层名，如「L3 内政」）
			const int32 Viewer = (int32)S.GetNumberField(TEXT("Viewer")), Target = (int32)S.GetNumberField(TEXT("Target"));
			if (!Run.CivList.IsValidIndex(Viewer) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("Intel 的文明序号写错了")); return true; }
			const FString Want = S.GetStringField(TEXT("Layer"));
			const FString Got = GetIntelLayerName(XWDiplomacy::GetIntelLevel(Run.World, Run.CivList[Viewer], Run.CivList[Target]));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("情报层想要「%s」，实际「%s」"), *Want, *Got)); }
		}
		else if (Check == TEXT("MayEnter"))
		{
			// 边界让不让进（外交 w5）：Who、Tile、Is
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = XWDiplomacy::MayEnterTerritory(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 进那一格想要%s，实际%s"), *Who, bWant ? TEXT("能进") : TEXT("不能进"), bGot ? TEXT("能进") : TEXT("不能进"))); }
		}
		else if (Check == TEXT("Territory"))
		{
			// 这个人脚下是哪个文明的领土（外交 w5）：Who；Civ（-1 = 不归任何文明）或 NotCiv
			const FPerson* P = Run.Person(Who);
			if (!P || !P->IsOnMap()) { Run.Fail(Index, Who + TEXT(" 不在地图上")); return true; }
			const FCity* City = Run.World.GetCities().Find(Run.World.GetCities().GetTileOwner(P->TileIndex));
			const int32 Got = City && City->Civilization.IsSet() ? Run.CivList.IndexOfByKey(City->Civilization) : -1;
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Civ"), Want) && Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 脚下想要是文明 %d 的领土，实际 %d"), *Who, Want, Got)); }
			if (S.TryGetNumberField(TEXT("NotCiv"), Want) && Got == Want) { Run.Fail(Index, FString::Printf(TEXT("%s 脚下不该是文明 %d 的领土"), *Who, Want)); }
		}
		else if (Check == TEXT("Agreements"))
		{
			// 30 回合协议条数（外交 w4）：Giver、Receiver、Count；可写 Kind（每回合金币 / 承诺不传教）
			const int32 Giver = (int32)S.GetNumberField(TEXT("Giver")), Receiver = (int32)S.GetNumberField(TEXT("Receiver"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(Giver) ? Run.World.GetEntities().FindCivilization(Run.CivList[Giver]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(Receiver)) { Run.Fail(Index, TEXT("Agreements 的文明序号写错了")); return true; }
			EDealItemKind Kind = EDealItemKind::Num;
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText) && XWData::FindEnumByName(KindText, &GetDealItemKindName, Kind);
			int32 Got = 0;
			for (const FDealAgreement& Ag : Civ->Agreements) { if (Ag.Receiver == Run.CivList[Receiver] && (!bKind || Ag.Kind == (uint8)Kind)) { ++Got; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("协议想要 %d 条，实际 %d"), Want, Got)); }
		}
		else if (Check == TEXT("Offer"))
		{
			// 挂着的交易提议（外交 w4）：From、To、Is
			const int32 From = (int32)S.GetNumberField(TEXT("From")), To = (int32)S.GetNumberField(TEXT("To"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("Offer 的文明序号写错了")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Civ->DealOffers.Contains(Run.CivList[To]) != bWant) { Run.Fail(Index, FString::Printf(TEXT("提议想要%s"), bWant ? TEXT("挂着") : TEXT("没有"))); }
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
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 想要在文明 %d 的库里，实际 %d"), *Name, Want, Got)); }
		}
		else if (Check == TEXT("Delegation"))
		{
			// From 有没有向 To 派代表团（外交 w3）：From、To、Is
			const int32 From = (int32)S.GetNumberField(TEXT("From")), To = (int32)S.GetNumberField(TEXT("To"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("Delegation 的文明序号写错了")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Civ->DelegationsSent.Contains(Run.CivList[To]) != bWant) { Run.Fail(Index, FString::Printf(TEXT("代表团想要%s"), bWant ? TEXT("在") : TEXT("不在"))); }
		}
		else if (Check == TEXT("Friction"))
		{
			// 信仰摩擦（外交 w2b）：From、Toward、Above / Below
			const int32 From = (int32)S.GetNumberField(TEXT("From")), Toward = (int32)S.GetNumberField(TEXT("Toward"));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("Friction 的文明序号写错了")); return true; }
			const float Got = XWDiplomacy::GetFaithFriction(Run.World.GetEntities(), Run.CivList[From], Run.CivList[Toward]);
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("信仰摩擦 %.4f 不在 (%s, %s) 里"), Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else { return false; }
		return true;
	}


	void RunStep(FRun& Run, int32 Index, const FJsonObject& S)
	{
		FString Do, Check;
		S.TryGetStringField(TEXT("Do"), Do);
		S.TryGetStringField(TEXT("Check"), Check);
		const FString Who = S.HasField(TEXT("Who")) ? S.GetStringField(TEXT("Who")) : FString();
		if (!Who.IsEmpty() && !Run.Get(Who).IsSet()) { Run.Fail(Index, FString::Printf(TEXT("没有「%s」这个人"), *Who)); return; }
		if (RunDiploStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCommandStep(Run, Index, S, Do, Check, Who)) { return; }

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
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect 写的不是攻击结果：") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s 打 %s：想要「%s」，实际「%s」"), *Who, *Target, XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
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
			if (!FindFallenResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect 写的不是处决 / 救助结果：") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s %s %s：想要「%s」，实际「%s」"), *Who, *Do, *Target, XWCombat::GetFallenActionResultName(WantResult), XWCombat::GetFallenActionResultName(Got))); }
		}
		else if (Do == TEXT("CityAttack"))
		{
			// 城出手：City、Target / TargetTile、SkillTargets、Expect
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("CityAttack 的城不存在")); return; }
			XWCombat::FActOrder Order;
			Order.AsCity = *City;
			FString Target;
			if (S.TryGetStringField(TEXT("Target"), Target)) { Order.AttackTile = TileOf(Run, Target); }
			if (S.HasField(TEXT("TargetTile"))) { Order.AttackTile = TileAt(Run, S, TEXT("TargetTile")); }
			const EAttackResult Got = XWCombat::Act(Run.World, XWCityDefense::GetShooter(Run.World, *City), Order, &Run.LastAct);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect 写的不是攻击结果：") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("城出手：想要「%s」，实际「%s」"), XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
		}
		else if (Do == TEXT("PassCity"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City || !XWBattle::PassCity(Run.World, *City)) { Run.Fail(Index, TEXT("城空过失败（没轮到它？）")); }
		}
		else if (Do == TEXT("Pass"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWBattle::Pass(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 空过：想要%s"), *Who, bWant ? TEXT("成功") : TEXT("被拒"))); }
		}
		else if (Do == TEXT("Move"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			S.TryGetArrayField(TEXT("Tile"), Tile);
			const int32 To = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			Run.World.MovePersonTo(Run.Get(Who), To);
		}
		else if (Do == TEXT("Hurt"))
		{
			XWCombat::ApplyDamage(*Run.Person(Who), (float)S.GetNumberField(TEXT("Amount")), Run.World.CombatParams);
			XWMonsters::ResolveDeaths(Run.World);   // 怪物扣空当场死（没有击杀者，不掉；d4-b）
		}
		else if (Do == TEXT("Cast"))
		{
			// 直接跑一条术式的指令（不掷几率、不看距离——那是发动层 d2-d 的事）
			const FString SkillText = S.GetStringField(TEXT("Skill"));
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*SkillText));
			if (!Skill) { for (const FNeutralSkillDef& D : XWNeutralSkills::GetAll()) { if (D.Name == SkillText) { Skill = &D; break; } } }
			const FSkillEffectDef* Def = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("找不到术式或它的效果：") + SkillText); return; }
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
			const ECityPassResult Got = Do == TEXT("Leave") ? Run.World.LeaveCity(Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) : Run.World.EnterCity(Run.Get(Who));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("Incapacitated"), TEXT("NotInCity"), TEXT("NotOnMap"), TEXT("NotAtOwnCity"), TEXT("CenterFull"), TEXT("BadTile") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ECityPassResult::Num, "ECityPassResult 名字表要跟枚举一起改");
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("%s %s：想要 %s，实际 %s（%s）"), *Who, *Do, *Want, Names[(int32)Got], GetCityPassResultName(Got))); }
		}
		else if (Do == TEXT("Place"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (Run.World.PlacePersonAt(Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 传送：想要%s"), *Who, bWant ? TEXT("成功") : TEXT("被拒"))); }
		}
		else if (Do == TEXT("Raze"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("Capital"), TEXT("NotJustCaptured") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)XWCityDefense::ERazeResult::Num, "ERazeResult 名字表要跟枚举一起改");
			const XWCityDefense::ERazeResult Got = City ? XWCityDefense::Raze(Run.World, *City) : XWCityDefense::ERazeResult::NoCity;
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("摧毁：想要 %s，实际 %s"), *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("Improve"))
		{
			// 摆一个建好的改良（d4-c）：{"Do":"Improve","Tile":[列,行],"Improvement":"Farm"}
			const FImprovementId Id = XWImprovements::FindId(FName(*S.GetStringField(TEXT("Improvement"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("没有这种改良")); return; }
			Run.World.GetMapMutable().SetImprovement(TileAt(Run, S, TEXT("Tile")), Id);
		}
		else if (Do == TEXT("TreasureSite"))
		{
			// 放藏宝点（ER-6-11g pre-2）：{"Do":"TreasureSite","City":"甲城","Tile":[列,行],"Kind":"沉船","Map":"图1"}（Kind 不写 = 按格随机）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			ETreasureKind Kind = ETreasureKind::Num;
			FString KindText;
			if (S.TryGetStringField(TEXT("Kind"), KindText) && !XWData::FindEnumByName(KindText, &GetTreasureKindName, Kind)) { Run.Fail(Index, TEXT("不认识藏宝点种类：") + KindText); return; }
			const FItemHandle Map = City ? XWTreasure::CreateMapAt(Run.World, *City, TileAt(Run, S, TEXT("Tile")), Kind) : FItemHandle();
			if (!Map.IsSet()) { Run.Fail(Index, TEXT("藏宝点放不下")); return; }
			Run.Maps.Add(S.GetStringField(TEXT("Map")), Map);
		}
		else if (Do == TEXT("Explore"))
		{
			// 开始探查（ER-6-11g pre-2）：{"Do":"Explore","Who":"甲","Map":"图1"}
			const FItemHandle* Map = Run.Maps.Find(S.GetStringField(TEXT("Map")));
			const EExploreResult Got = Map ? XWTreasure::StartExplore(Run.World, Run.Get(Who), *Map) : EExploreResult::Num;
			// 可写 "Expect"（R4）：Ok / NoPerson / NotAMap / NotYourMap / NotOnSite / AlreadyExploring / GuardianAlive
			static const TCHAR* Ids[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotAMap"), TEXT("NotYourMap"), TEXT("NotOnSite"), TEXT("AlreadyExploring"), TEXT("GuardianAlive") };
			static_assert(UE_ARRAY_COUNT(Ids) == (int32)EExploreResult::Num, "EExploreResult 名字表要跟枚举一起改");
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString GotId = Got == EExploreResult::Num ? FString(TEXT("没有这张图")) : FString(Ids[(int32)Got]);
			if (GotId != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 探查想要 %s，实际 %s"), *Who, *Want, *GotId)); }
		}
		else if (Do == TEXT("Guardian"))
		{
			// 给古冢的守墓者起个场景里的名字（R4）：{"Do":"Guardian","Map":"图1","Id":"守"}
			const FItemHandle* Map = Run.Maps.Find(S.GetStringField(TEXT("Map")));
			const FTreasureSite* Site = Map ? XWTreasure::FindSiteOfMap(Run.World, *Map) : nullptr;
			if (!Site || !Site->Guardian.IsSet()) { Run.Fail(Index, TEXT("这处藏宝点没有守墓者")); return; }
			Run.People.Add(S.GetStringField(TEXT("Id")), Site->Guardian);
		}
		else if (Do == TEXT("GiveAppeasement"))
		{
			// 往首都库塞一件安抚物（ER-6-11g pre-3）：{"Do":"GiveAppeasement","Civ":0,"Kind":"风絮","Tier":"普通","Id":"甲件"}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(FName(*S.GetStringField(TEXT("Kind"))));
			EAppeasementTier Tier = EAppeasementTier::Common;
			FString TierText;
			if (S.TryGetStringField(TEXT("Tier"), TierText) && !XWData::FindEnumByName(TierText, &GetAppeasementTierName, Tier)) { Run.Fail(Index, TEXT("品级写错了")); return; }
			if (!Capital.IsSet() || !Kind) { Run.Fail(Index, TEXT("GiveAppeasement 的文明或种类写错了")); return; }
			FItemInstance Item = XWAppeasement::MakeAtTier(Kind->Id, Tier);
			Item.StoredReason = Run.World.GetReasonPool().Withdraw(Item.StoredReason);
			Run.Items.Add(S.GetStringField(TEXT("Id")), XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::InCity(Capital)));
		}
		else if (Do == TEXT("Building"))
		{
			// 直接在城里建一栋楼（建在它要的区域上；ER-6-11g pre-3）：{"Do":"Building","City":"甲城","Building":"Barracks"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FBuildingDef* Def = XWBuilding::Find(FName(*S.GetStringField(TEXT("Building"))));
			bool bBuilt = false;
			if (City && Def)
			{
				TArray<FDistrictHandle> Ds;
				Run.World.GetDistricts().GetDistrictsOf(*City, Ds);
				for (FDistrictHandle DH : Ds)
				{
					const FDistrict* D = Run.World.GetDistricts().Find(DH);
					if (D && D->Type == Def->RequiredDistrict) { bBuilt = Run.World.GetDistricts().AddBuilding(DH, Def->Id); break; }
				}
			}
			if (!bBuilt) { Run.Fail(Index, TEXT("楼建不起来")); }
		}
		else if (Do == TEXT("Enqueue"))
		{
			// 把一栋楼排进城的生产队列（走 `XWProduction::Enqueue`；ER-6-11g d 炉城）：{"Do":"Enqueue","City":"甲城","Building":"Shrine"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FBuildingDef* Def = XWBuilding::Find(FName(*S.GetStringField(TEXT("Building"))));
			EProductionResult Got = EProductionResult::InvalidCity;
			if (City && Def)
			{
				TArray<FDistrictHandle> Ds;
				Run.World.GetDistricts().GetDistrictsOf(*City, Ds);
				for (FDistrictHandle DH : Ds)
				{
					const FDistrict* D = Run.World.GetDistricts().Find(DH);
					if (D && D->Type == Def->RequiredDistrict)
					{
						Got = XWProduction::Enqueue(*City, XWProduction::MakeBuildingItem(Def->Id, DH), Run.World.GetCities(), Run.World.GetDistricts(),
							Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams, Run.World.GetEntities(), Run.World.GetTrees());
						break;
					}
				}
			}
			if (Got != EProductionResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("排不进队列（结果 %d）"), (int32)Got)); }
		}
		else if (Do == TEXT("Landmark"))
		{
			// 在一格放神迹（远古收尾盘点 R3）：{"Do":"Landmark","Tile":[列,行],"Id":"NW.StillSea"}
			// 可选 "Skills":["Skill.200003",…]：这个神迹建图分到的 S / A（通关时发，玩家介入 B-g）
			const FLandmarkId Id = XWLandmarks::FindId(FName(*S.GetStringField(TEXT("Id"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("没有这个神迹：") + S.GetStringField(TEXT("Id"))); return; }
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
		else if (Do == TEXT("EnqueueDistrict"))
		{
			// 把一个区域排进生产队列（走 `XWProduction::Enqueue`；R3 相邻建区域加速）：{"Do":"EnqueueDistrict","City":"甲城","Type":"HolySite","Tile":[列,行]}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			EDistrictType Type = EDistrictType::CityCenter;
			if (!City || !XWData::FindEnumByName(S.GetStringField(TEXT("Type")), &GetDistrictTypeId, Type)) { Run.Fail(Index, TEXT("EnqueueDistrict 的城或类型写错了")); return; }
			const int32 DT = TileAt(Run, S, TEXT("Tile"));
			Run.World.GetCities().ClaimTile(*City, DT);
			const EProductionResult Got = XWProduction::Enqueue(*City, XWProduction::MakeDistrictItem(Type, DT), Run.World.GetCities(), Run.World.GetDistricts(),
				Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams, Run.World.GetEntities(), Run.World.GetTrees());
			if (Got != EProductionResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("区域排不进队列（结果 %d）"), (int32)Got)); }
			else { Run.World.ReassignCitizensNow(*City); }   // 同指令层：在建占格，耕着这一格的人当场收回、改派（2026-10-07）
		}
		else if (Do == TEXT("Trial"))
		{
			// 神迹闯一关（R2）：{"Do":"Trial","Team":["甲","乙"],"Landmark":"NW.LoneEye","Expect":"Ok","Passed":true,"Cleared":false}；掷骰用 TreasureRoll 固定
			TArray<FPersonHandle> Team;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Team"), Names)) { for (const TSharedPtr<FJsonValue>& V : *Names) { Team.Add(Run.Get(V->AsString())); } }
			const FLandmarkTrialOutcome Got = XWLandmarkTrials::Attempt(Run.World, Team, FName(*S.GetStringField(TEXT("Landmark"))));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString GotName = Got.Result == ELandmarkTrialResult::Ok ? FString(TEXT("Ok")) : FString(GetLandmarkTrialResultName(Got.Result));
			static const TCHAR* Ids[] = { TEXT("Ok"), TEXT("NoLandmark"), TEXT("NoPeople"), TEXT("InvalidPerson"), TEXT("NotSameCivilization"), TEXT("NotNear"), TEXT("NoActionLeft"), TEXT("AlreadyCleared"), TEXT("ClaimedByOther") };
			static_assert(UE_ARRAY_COUNT(Ids) == (int32)ELandmarkTrialResult::Num, "ELandmarkTrialResult 名字表要跟枚举一起改");
			if (Want != Ids[(int32)Got.Result]) { Run.Fail(Index, FString::Printf(TEXT("闯关想要 %s，实际 %s（%s）"), *Want, Ids[(int32)Got.Result], *GotName)); return; }
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Passed"), bWant) && bWant != Got.bPassed) { Run.Fail(Index, FString::Printf(TEXT("这一关想要%s，实际%s（成功率 %.2f）"), bWant ? TEXT("过") : TEXT("不过"), Got.bPassed ? TEXT("过了") : TEXT("没过"), Got.Chance)); }
			if (S.TryGetBoolField(TEXT("Cleared"), bWant) && bWant != Got.bCleared) { Run.Fail(Index, FString::Printf(TEXT("通关想要 %s，实际 %s"), bWant ? TEXT("是") : TEXT("否"), Got.bCleared ? TEXT("是") : TEXT("否"))); }
			double Chance = 0.0;
			if (S.TryGetNumberField(TEXT("Chance"), Chance) && !FMath::IsNearlyEqual(Got.Chance, (float)Chance, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("成功率想要 %.3f，实际 %.3f"), Chance, Got.Chance)); }
		}
		else if (Do == TEXT("Tier"))
		{
			// 改一格的高度层（相邻加成的断崖判定）：{"Do":"Tier","Tile":[列,行],"Tier":3}；改完全部区域的相邻加成重算
			const int32 TT = TileAt(Run, S, TEXT("Tile"));
			FTileTerrace Terrace = Run.World.GetMap().GetTerrace(TT);
			Terrace.Tier = (int8)S.GetNumberField(TEXT("Tier"));
			Run.World.GetMapMutable().SetTerrace(TT, Terrace);
			Run.World.GetDistricts().InvalidateAllAdjacency();
		}
		else if (Do == TEXT("Kill"))
		{
			// 直接让一个人死（ER-6-11g d）：{"Do":"Kill","Who":"甲"}
			if (!Run.World.KillPerson(Run.Get(Who))) { Run.Fail(Index, Who + TEXT(" 杀不掉")); }
		}
		else if (Do == TEXT("CraftCheck"))
		{
			// 打造单检查（ER-6-11g pre-3）：{"Do":"CraftCheck","City":"甲城","District":"Encampment","Equipment":"Dagger","Appeasements":["甲件"],"Luxury":"Lux.Furs","Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			EDistrictType Type = EDistrictType::Encampment;
			FString TypeText;
			if (S.TryGetStringField(TEXT("District"), TypeText)) { XWData::FindEnumByName(TypeText, &GetDistrictTypeId, Type); }
			FDistrictHandle District;
			if (City)
			{
				TArray<FDistrictHandle> Ds;
				Run.World.GetDistricts().GetDistrictsOf(*City, Ds);
				for (FDistrictHandle DH : Ds) { const FDistrict* D = Run.World.GetDistricts().Find(DH); if (D && D->Type == Type) { District = DH; } }
			}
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
				TEXT("TierTooHigh"), TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ECraftCheck::Num, "ECraftCheck 名字表要跟枚举一起改");
			const ECraftCheck Got = City ? XWCrafting::Check(Run.World, *City, District, Order) : ECraftCheck::Num;
			if (Got == ECraftCheck::Num || Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("打造检查：想要 %s，实际 %s"), *Want, Got == ECraftCheck::Num ? TEXT("（没有城）") : Names[(int32)Got])); }
		}
		else if (Do == TEXT("Promote"))
		{
			// 吃安抚物晋升（ER-6-11g a）：{"Do":"Promote","Who":"甲","City":"甲城","GodSkill":"威压断念","Appeasements":["件1","件2"],"Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString GodText;
			S.TryGetStringField(TEXT("GodSkill"), GodText);
			const FNeutralSkillDef* GodSkill = GodText.IsEmpty() ? nullptr : XWSignatureSkills::FindGodSkill(FName(*GodText));
			if (!GodText.IsEmpty() && !GodSkill) { Run.Fail(Index, TEXT("不认识神赐术式：") + GodText); return; }
			TArray<FItemHandle> Pieces;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Appeasements"), Names))
			{
				for (const TSharedPtr<FJsonValue>& V : *Names)
				{
					const FItemHandle* H = Run.Items.Find(V->AsString());
					if (!H) { Run.Fail(Index, TEXT("没有这件东西：") + V->AsString()); return; }
					Pieces.Add(*H);
				}
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* ResultNames[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NoPathway"), TEXT("AtMaxRank"), TEXT("NotEnoughDivinity"),
				TEXT("NotEnoughReason"), TEXT("TrialNotPassed"), TEXT("QuotaFull"), TEXT("NeedsTrait"), TEXT("NoTraitAvailable"), TEXT("NotOpenYet"),
				TEXT("NoShrine"), TEXT("NotAtShrine"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("WrongAppeasementTier"), TEXT("WrongAppeasementKind"),
				TEXT("PromotionFailed"), TEXT("WrongGodSkill") };
			static_assert(UE_ARRAY_COUNT(ResultNames) == (int32)EBreakthroughResult::Num, "EBreakthroughResult 名字表要跟枚举一起改");
			const EBreakthroughResult Got = XWSequence::Promote(Run.World, Run.Get(Who), City ? *City : FCityHandle(), GodSkill ? GodSkill->Id : FName(), Pieces);
			if (Want != ResultNames[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("%s 晋升：想要 %s，实际 %s"), *Who, *Want, ResultNames[(int32)Got])); }
		}
		else if (Do == TEXT("Wear"))
		{
			// 造一件普通品级的装备放进本文明首都库并穿上（ER-6-11g c1）：{"Do":"Wear","Who":"甲","Equipment":"Bow"}；人要在本文明城里
			const FPerson* P = Run.Person(Who);
			const FCityHandle Capital = P ? Run.World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();
			const FEquipmentDef* Def = XWEquipment::Find(FName(*S.GetStringField(TEXT("Equipment"))));
			if (!Capital.IsSet() || !Def) { Run.Fail(Index, TEXT("Wear 的人或装备写错了")); return; }
			FItemInstance Item;
			Item.DefId = Def->Id;
			Item.Tier = 0;
			const FItemHandle H = XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::InCity(Capital));
			const EEquipResult Got = XWEquip::Equip(Run.World, Run.Get(Who), H);
			if (Got != EEquipResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("%s 穿不上：%s"), *Who, XWEquip::GetResultName(Got))); }
		}
		else if (Do == TEXT("ValidateSlots"))
		{
			XWSkillSlots::ValidatePerson(Run.World, Run.Get(Who));   // 跑一次槽的合规检查（ER-6-11g c1；场景平时不卸）
		}
		else if (Do == TEXT("AddModifier"))
		{
			// 直接挂一条伤害修正（ER-6-11g c3a）：{"Do":"AddModifier","Who":"甲","Dir":"Dealt","Filter":"普攻","Value":-0.5,"Turns":2}
			EDamageFilter Filter = EDamageFilter::All;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Filter")), &GetDamageFilterName, Filter)) { Run.Fail(Index, TEXT("AddModifier 的 Filter 认不出")); return; }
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
			if (!City) { Run.Fail(Index, TEXT("CityState 的城不存在")); return; }
			const FString State = S.GetStringField(TEXT("State"));
			City->Civilization = FCivilizationHandle();
			City->bUnclaimed = State == TEXT("无主");
			City->bFaithless = State == TEXT("无信仰");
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
			// 直接挂规避（H-151）：{"Do":"Evade","Who":"敌","Uses":1}
			FEffectInstance E;
			E.Source = E.Owner = Run.Get(Who);
			E.Category = EEffectCategory::Marker;
			E.Tags.Add(TEXT("规避"));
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
		else if (Do == TEXT("TreasureRoll"))
		{
			Run.World.DebugTreasureRoll = (float)S.GetNumberField(TEXT("Value"));
		}
		else if (Do == TEXT("District"))
		{
			// 直接放区域（ER-6-11f b1）：{"Do":"District","City":"甲城","Type":"HolySite","Tile":[列,行]}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			EDistrictType Type = EDistrictType::CityCenter;
			if (!City || !XWData::FindEnumByName(S.GetStringField(TEXT("Type")), &GetDistrictTypeId, Type)) { Run.Fail(Index, TEXT("District 的城或类型写错了")); return; }
			const int32 DT = TileAt(Run, S, TEXT("Tile"));
			Run.World.GetCities().ClaimTile(*City, DT);   // 场景直接把那一格划给这座城（ER-6-11g pre-3）
			const EDistrictPlacementResult Why = Run.World.GetDistricts().CanPlaceDistrict(*City, DT, Type, Run.World.GetCities(), Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams);
			const FDistrictHandle H = Run.World.GetDistricts().PlaceDistrict(*City, DT, Type, Run.World.GetCities(), Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams);
			if (!H.IsSet()) { Run.Fail(Index, FString(TEXT("区域放不下：")) + GetPlacementResultName(Why)); }
		}
		else if (Do == TEXT("Terrain"))
		{
			// 改一格（ER-6-11f b1 / g pre-2）：{"Do":"Terrain","Tile":[列,行],"Terrain":"湖泊","Feature":"冰","Elevation":"丘陵"}（各项可选）
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			FString Text;
			if (S.TryGetStringField(TEXT("Terrain"), Text))
			{
				ETerrainType Terrain = ETerrainType::Num;
				if (!XWData::FindEnumByName(Text, &GetTerrainName, Terrain)) { Run.Fail(Index, TEXT("不认识这个地形")); return; }
				Run.World.GetMapMutable().SetTerrain(T, Terrain);
			}
			if (S.TryGetStringField(TEXT("Feature"), Text))
			{
				EFeatureType Feature = EFeatureType::Num;
				if (!XWData::FindEnumByName(Text, &GetFeatureName, Feature)) { Run.Fail(Index, TEXT("不认识这个地貌")); return; }
				Run.World.GetMapMutable().SetFeature(T, Feature);
			}
			if (S.TryGetStringField(TEXT("Elevation"), Text))
			{
				EElevationType Elevation = EElevationType::Num;
				if (!XWData::FindEnumByName(Text, &GetElevationName, Elevation)) { Run.Fail(Index, TEXT("不认识这个起伏")); return; }
				Run.World.GetMapMutable().SetElevation(T, Elevation);
			}
		}
		else if (Do == TEXT("Work"))
		{
			// 派市民在一格干活（ER-6-11f b1）：{"Do":"Work","Who":"民","Tile":[列,行]}
			const FCityHandle CityH = Run.World.GetCities().GetCityOf(Run.Get(Who));
			FCity* City = Run.World.GetCities().Find(CityH);
			if (!City) { Run.Fail(Index, Who + TEXT(" 不在城里")); return; }
			City->WorkAssignments.Add(Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
		}
		else if (Do == TEXT("Treasury"))
		{
			// 直接写国库（ER-6-11f a）：{"Do":"Treasury","Civ":0,"Yield":"信仰","Value":20}
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldName((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("Treasury 的 Civ 或 Yield 写错了")); return; }
			Civ->Treasury.Values[(int32)Yield] = (float)S.GetNumberField(TEXT("Value"));
		}
		else if (Do == TEXT("Creed"))
		{
			// 选信条（ER-6-11f a）：{"Do":"Creed","Civ":0,"Layer":1,"Dir":"产出","Expect":"Ok"}（本神那棵树的那一条）
			// 或 {"Do":"Creed","Civ":0,"Id":"Creed.Slumber.1A"}；"OtherGod":true = 挑一条别的神的同层同方向信条
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilizationHandle CivH = Run.CivList.IsValidIndex(CivIndex) ? Run.CivList[CivIndex] : FCivilizationHandle();
			FString IdText;
			FName Id;
			if (S.TryGetStringField(TEXT("Id"), IdText)) { Id = FName(*IdText); }
			else
			{
				const FName Pathway = XWCreeds::GetPathwayOf(Run.World, CivH);
				const int32 Layer = (int32)S.GetNumberField(TEXT("Layer"));
				const FString Dir = S.GetStringField(TEXT("Dir"));
				bool bOther = false;
				S.TryGetBoolField(TEXT("OtherGod"), bOther);
				for (const FCreedDef& D : XWCreeds::GetAll())
				{
					if (D.Layer == Layer && Dir == GetCreedDirectionName(D.Direction) && ((D.Pathway == Pathway) != bOther)) { Id = D.Id; break; }
				}
				if (Id.IsNone()) { Run.Fail(Index, TEXT("找不到这样的信条")); return; }
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCivilization"), TEXT("NoGod"), TEXT("UnknownCreed"), TEXT("WrongGod"), TEXT("NoCovenant"), TEXT("NotEnoughFaith"), TEXT("RankNotReached"), TEXT("AlreadyChosen") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ECreedResult::Num, "ECreedResult 名字表要跟枚举一起改");
			const ECreedResult Got = XWCreeds::Choose(Run.World, CivH, Id);
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("选信条 %s：想要 %s，实际 %s"), *Id.ToString(), *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("SetFaith"))
		{
			// 直接改信（ER-6-11e d）：{"Do":"SetFaith","Who":"甲","Civ":1}（-1 = 没信仰）
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!P) { Run.Fail(Index, Who + TEXT(" 不在了")); return; }
			P->BelievedGod = FC ? FC->PrimaryGod : FGodHandle();
		}
		else if (Do == TEXT("Purge") || Do == TEXT("Migrate"))
		{
			// 信仰动荡下令（ER-6-11e d）：{"Do":"Purge","City":"乙城","Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("NotInUnrest") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)EUnrestOrderResult::Num, "EUnrestOrderResult 名字表要跟枚举一起改");
			const FCityHandle H = City ? *City : FCityHandle();
			const EUnrestOrderResult Got = Do == TEXT("Purge") ? XWMissionary::Purge(Run.World, H) : XWMissionary::Migrate(Run.World, H);
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("%s：想要 %s，实际 %s"), *Do, *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("Preach"))
		{
			// 开始传教（ER-6-11e b）：{"Do":"Preach","Who":"甲","City":"乙城","Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NotEligible"), TEXT("NotUnlocked"), TEXT("NoCity"), TEXT("OwnCity"), TEXT("NotAdjacent"), TEXT("AlreadyActed") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)EPreachResult::Num, "EPreachResult 名字表要跟枚举一起改");
			const EPreachResult Got = XWMissionary::Start(Run.World, Run.Get(Who), City ? *City : FCityHandle());
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("传教：想要 %s，实际 %s"), *Want, Names[(int32)Got])); }
		}
		else if (Do == TEXT("Food"))
		{
			// 直接写存粮（玩家介入 B-d：饥饿改成死人后，缺粮的老场景先给够粮）：{"Do":"Food","City":"甲城","Value":999}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("没有这座城")); return; }
			C->FoodStockpile = (float)S.GetNumberField(TEXT("Value"));
		}
		else if (Do == TEXT("Governor"))
		{
			// 指定城主（ER-6-11e a）：{"Do":"Governor","City":"甲城","Who":"乙"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("没有这座城")); return; }
			C->Governor = Run.Get(Who);
		}
		else if (Do == TEXT("YogStart"))
		{
			// 开局选首都（玩家介入 A-4a）：{"Do":"YogStart","Tile":[列,行] 或 "推荐"（推荐城址的第一个）,"Name":"城名","As":"主角的 Id","Expect":"可以"}；
			// 成了的话犹格文明接在文明序号最后、城按城名记
			const FString Name = S.GetStringField(TEXT("Name"));
			int32 Tile = TileAt(Run, S, TEXT("Tile"));
			FString TileText;
			if (S.TryGetStringField(TEXT("Tile"), TileText) && TileText == TEXT("推荐"))
			{
				TArray<int32> Sites;
				XWYogStart::RecommendSites(Run.World, 1, Sites);
				Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
			}
			FCivilizationHandle Civ;
			const EYogStartResult Got = XWYogStart::Found(Run.World, Tile, Name, &Civ);
			FString Expect = GetYogStartResultName(EYogStartResult::Ok);
			S.TryGetStringField(TEXT("Expect"), Expect);
			if (Expect != GetYogStartResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("建首都想要「%s」，实际「%s」"), *Expect, GetYogStartResultName(Got))); return; }
			if (Got != EYogStartResult::Ok) { return; }
			Run.CivList.Add(Civ);
			Run.Cities.Add(Name, Run.World.GetCities().GetCapitalOf(Civ));
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, XWDiplomacy::GetKing(Run.World, Civ)); }
		}
		else if (Do == TEXT("YogChild"))
		{
			// 亚当孕育第一人（A-4a）：{"Do":"YogChild","Index":0,"Name":"名字（可省）","As":"Id","Expect":"可以"}
			int32 Pick = 0;
			S.TryGetNumberField(TEXT("Index"), Pick);
			FString Name;
			S.TryGetStringField(TEXT("Name"), Name);
			FPersonHandle Child;
			const EYogStartResult Got = XWYogStart::BirthChild(Run.World, Pick, Name, &Child);
			FString Expect = GetYogStartResultName(EYogStartResult::Ok);
			S.TryGetStringField(TEXT("Expect"), Expect);
			if (Expect != GetYogStartResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("生亚当之子想要「%s」，实际「%s」"), *Expect, GetYogStartResultName(Got))); return; }
			FString As;
			if (Got == EYogStartResult::Ok && S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, Child); }
		}
		else if (Do == TEXT("Nest"))
		{
			// 在一格直接建巢穴（d4-d）：{"Do":"Nest","Tile":[列,行],"Mother":"母","Scout":"探"}（后两项给巢母、斥候起场景名）
			const int32 N = XWMonsters::CreateNest(Run.World, TileAt(Run, S, TEXT("Tile")));
			if (N == INDEX_NONE) { Run.Fail(Index, TEXT("巢穴建不起来")); return; }
			FString Name;
			if (S.TryGetStringField(TEXT("Mother"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Mother); }
			if (S.TryGetStringField(TEXT("Scout"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Scout); }
		}
		else if (Do == TEXT("Scatter"))
		{
			// 在一格撒散落神性（d4-e）：{"Do":"Scatter","Tile":[列,行],"Amount":60}
			XWDivinityFlow::Scatter(Run.World, TileAt(Run, S, TEXT("Tile")), (float)S.GetNumberField(TEXT("Amount")));
		}
		else if (Do == TEXT("SeedNests"))
		{
			// 按规则刷巢穴（看不见的格、离城、离别的巢）：Count；Expect = 应刷出几个（不写 = Count）
			const int32 Count = (int32)S.GetNumberField(TEXT("Count"));
			int32 Want = Count;
			S.TryGetNumberField(TEXT("Expect"), Want);
			const int32 Got = XWMonsters::SpawnNests(Run.World, Count);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("刷巢穴：想要 %d 个，实际 %d 个"), Want, Got)); }
		}
		else if (Do == TEXT("Pillage"))
		{
			// 直接把一格的改良标成已破坏（d4-c2）
			if (!XWMonsters::Pillage(Run.World, TileAt(Run, S, TEXT("Tile")))) { Run.Fail(Index, TEXT("这一格没有完好的改良可破坏")); }
		}
		else if (Do == TEXT("Repair"))
		{
			// 排修复（d4-c2）：{"Do":"Repair","City":"乙城","Tile":[列,行],"Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("NotOwnedByCity"), TEXT("NotPillaged"), TEXT("AlreadyQueued") };
			static_assert(UE_ARRAY_COUNT(Names) == (int32)ERepairResult::Num, "ERepairResult 名字表要跟枚举一起改");
			const ERepairResult Got = City ? XWImprove::EnqueueRepair(Run.World, *City, TileAt(Run, S, TEXT("Tile"))) : ERepairResult::NoCity;
			if (Want != Names[(int32)Got]) { Run.Fail(Index, FString::Printf(TEXT("修复：想要 %s，实际 %s"), *Want, Names[(int32)Got])); }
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
				const FYields Y = Run.World.ComputeCityYields(C.Value);
				for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { Run.Marks.Add(FString::Printf(TEXT("#城产出%s%s"), *C.Key, GetYieldName((EYieldType)I)), Y.Values[I]); }
				Run.Marks.Add(TEXT("#成长") + C.Key, FoodToGrow(Run, C.Value));
				for (const TCHAR* Stat : CityStatNames()) { Run.Marks.Add(FString::Printf(TEXT("#城%s%s"), Stat, *C.Key), CityStat(Run, C.Value, Stat)); }
				for (const TPair<FString, FCityHandle>& D : Run.Cities)
				{
					if (D.Value != C.Value) { Run.Marks.Add(FString::Printf(TEXT("#商路%s>%s"), *C.Key, *D.Key), XWTrade::GetRouteGold(Run.World, C.Value, D.Value)); }
				}
			}
			{   // 各区域的相邻加成（相邻加成系统，2026-10-02）
				TArray<FDistrictHandle> All;
				for (const TPair<FString, FCityHandle>& C : Run.Cities) { TArray<FDistrictHandle> Of; Run.World.GetDistricts().GetDistrictsOf(C.Value, Of); All.Append(Of); }
				for (FDistrictHandle DH : All)
				{
					const FDistrict* D = Run.World.GetDistricts().Find(DH);
					if (!D) { continue; }
					const FYields Adj = Run.World.GetDistricts().GetAdjacency(DH, Run.World.GetMap(), Run.World.GetGrid());
					for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { Run.Marks.Add(FString::Printf(TEXT("#相邻%d%s"), D->TileIndex, GetYieldName((EYieldType)I)), Adj.Values[I]); }
				}
			}
			for (const TPair<FString, FPersonHandle>& Pp : Run.People)   // 人的几项数（ER-6-11f b3）
			{
				Run.Marks.Add(TEXT("#人布道") + Pp.Key, XWMissionary::GetPreach(Run.World, Pp.Value));
				Run.Marks.Add(TEXT("#人守信") + Pp.Key, XWMissionary::GetKeep(Run.World, Pp.Value));
				Run.Marks.Add(TEXT("#人传教回合") + Pp.Key, (float)XWMissionary::GetMissionTurns(Run.World, Pp.Value));
				if (const FPerson* PP = Run.World.GetEntities().FindPerson(Pp.Value)) { Run.Marks.Add(TEXT("#人神性") + Pp.Key, PP->GetHeldDivinity()); }
			}
			// 顺带记下各文明国库（d4-d：Treasury 检查用）
			for (int32 C = 0; C < Run.CivList.Num(); ++C)
			{
				const FCivilization* Civ = Run.World.GetEntities().FindCivilization(Run.CivList[C]);
				if (!Civ) { continue; }
				for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { Run.Marks.Add(FString::Printf(TEXT("#国库%d%s"), C, GetYieldName((EYieldType)Y)), Civ->GetTreasury((EYieldType)Y)); }
			}
		}
		else if (Do == TEXT("SaveLoad"))
		{
			// 存档读回：写进内存、清掉术式状态、再读回来
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			if (!Run.World.SerializeState(Writer)) { Run.Fail(Index, TEXT("存档失败")); return; }
			Run.World.Effects.Reset();
			FMemoryReader Reader(Bytes);
			if (!Run.World.SerializeState(Reader) || Reader.IsError()) { Run.Fail(Index, TEXT("读档失败")); }
		}
		else if (Do == TEXT("EndTurn"))
		{
			int32 Times = 1;
			S.TryGetNumberField(TEXT("Times"), Times);
			for (int32 I = 0; I < Times; ++I) { Run.World.AdvanceTurn(); }
		}
		else if (Check == TEXT("Queue"))
		{
			// 这个人所在区域的出手队列与正轮到的人
			const FString Of = S.GetStringField(TEXT("Of"));
			int32 Z = XWBattle::FindZoneOf(Run.World, Run.Get(Of));
			if (const FCityHandle* OfCity = Run.Cities.Find(Of))
			{
				for (int32 I = 0; I < Run.World.BattleZones.Num() && Z == INDEX_NONE; ++I) { if (Run.World.BattleZones[I].Cities.Contains(*OfCity)) { Z = I; } }
			}
			if (Z == INDEX_NONE) { Run.Fail(Index, S.GetStringField(TEXT("Of")) + TEXT(" 不在任何战斗区域里")); return; }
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
				if (Want != Actual) { Run.Fail(Index, FString::Printf(TEXT("队列想要「%s」，实际「%s」"), *Want, *Actual)); }
			}
			FString Current;
			if (S.TryGetStringField(TEXT("Current"), Current))
			{
				const FPersonHandle Now = XWBattle::GetCurrentActor(Run.World, Z);
				const FString Got = Now.IsSet() ? EntryName(Zone.Cursor) : TEXT("（走完了）");
				if (Got != Current) { Run.Fail(Index, FString::Printf(TEXT("正轮到想要「%s」，实际「%s」（队列 %s）"), *Current, *Got, *Actual)); }
			}
		}
		else if (Check == TEXT("Zones"))
		{
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Run.World.BattleZones.Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("战斗区域想要 %d 个，实际 %d 个"), Want, Run.World.BattleZones.Num())); }
		}
		else if (Check == TEXT("Downed") || Check == TEXT("Dead") || Check == TEXT("Rogue") || Check == TEXT("OnMap"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FPerson* P = Run.Person(Who);
			const bool bGot = Check == TEXT("Dead") ? P == nullptr
				: !P ? false
				: Check == TEXT("Downed") ? P->IsIncapacitated()
				: Check == TEXT("Rogue") ? P->bRogue
				: P->IsOnMap();
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s %s 想要 %s，实际 %s"), *Who, *Check, bWant ? TEXT("是") : TEXT("否"), bGot ? TEXT("是") : TEXT("否"))); }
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
					&& (FilterText.IsEmpty() || FilterText == GetDamageFilterName(E.Filter))) { Found = &E; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」想要%s，实际%s"), *Who, *Tag.ToString(), bWant ? TEXT("有") : TEXT("没有"), Found ? TEXT("有") : TEXT("没有"))); return; }
			int32 Turns = 0;
			if (Found && S.TryGetNumberField(TEXT("Turns"), Turns) && Found->RemainingRounds != Turns)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」剩余回合想要 %d，实际 %d"), *Who, *Tag.ToString(), Turns, Found->RemainingRounds));
			}
			int32 Stacks = 0;   // 层数（ER-6-11g c3c）
			if (Found && S.TryGetNumberField(TEXT("Stacks"), Stacks) && FMath::Max(1, Found->StackCount) != Stacks)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」层数想要 %d，实际 %d"), *Who, *Tag.ToString(), Stacks, Found->StackCount));
			}
			double Magnitude = 0.0;   // 效果数值 ±0.001（ER-6-11g c1：看投射）
			if (Found && S.TryGetNumberField(TEXT("Magnitude"), Magnitude) && !FMath::IsNearlyEqual(Found->Magnitude, (float)Magnitude, 0.001f))
			{
				Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」数值想要 %.4f，实际 %.4f"), *Who, *Tag.ToString(), (float)Magnitude, Found->Magnitude));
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
					Run.Fail(Index, FString::Printf(TEXT("执行报告 %s 想要 %d，实际 %d（%s）"), *Want.Key, Value, Want.Value, *Run.LastCast.ToString()));
				}
			}
		}
		else if (Check == TEXT("LastAct"))
		{
			// 上一次出手：Fired / Prepared（术式名，不看顺序）、Target（普攻实际打到谁）、CoveredBy、Countered
			auto Names = [](const TArray<FName>& Ids)
			{
				TArray<FString> Out;
				for (FName Id : Ids) { const FNeutralSkillDef* D = XWNeutralSkills::FindAny(Id); Out.Add(D ? D->Name : Id.ToString()); }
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
				if (WantText != Got) { Run.Fail(Index, FString::Printf(TEXT("出手 %s 想要「%s」，实际「%s」"), Keys[K], *WantText, *Got)); }
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text) && Run.NameOf(Run.LastAct.Attack.Target) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("普攻想要打到「%s」，实际「%s」"), *Text, *Run.NameOf(Run.LastAct.Attack.Target)));
			}
			if (S.TryGetStringField(TEXT("CoveredBy"), Text) && Run.NameOf(Run.LastAct.CoveredBy) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("援护想要是「%s」，实际「%s」"), *Text, *Run.NameOf(Run.LastAct.CoveredBy)));
			}
			double AttackDamage = 0.0;   // 普攻实际落下的伤害（被规避 = 0；H-151）
			if (S.TryGetNumberField(TEXT("Damage"), AttackDamage) && !FMath::IsNearlyEqual(Run.LastAct.Attack.Damage, (float)AttackDamage, 0.01f))
			{
				Run.Fail(Index, FString::Printf(TEXT("普攻伤害想要 %.2f，实际 %.2f"), AttackDamage, Run.LastAct.Attack.Damage));
			}
			bool bCountered = false;
			if (S.TryGetBoolField(TEXT("Countered"), bCountered) && (Run.LastAct.CounterDamage > 0.0f) != bCountered)
			{
				Run.Fail(Index, FString::Printf(TEXT("反击想要%s，实际%s（%.2f）"), bCountered ? TEXT("有") : TEXT("没有"), Run.LastAct.CounterDamage > 0.0f ? TEXT("有") : TEXT("没有"), Run.LastAct.CounterDamage));
			}
		}
		else if (Check == TEXT("Less"))
		{
			// Who 的神性比 Than 少
			const FString Than = S.GetStringField(TEXT("Than"));
			const FPerson* P = Run.Person(Who);
			const FPerson* Q = Run.Person(Than);
			if (!P || !Q) { Run.Fail(Index, TEXT("Less 里的人不在了")); return; }
			if (!(P->GetHeldDivinity() < Q->GetHeldDivinity()))
			{
				Run.Fail(Index, FString::Printf(TEXT("想要 %s 神性（%.2f）比 %s（%.2f）少"), *Who, P->GetHeldDivinity(), *Than, Q->GetHeldDivinity()));
			}
		}
		else if (Check == TEXT("City"))
		{
			// 城：Exists（还在不在）、Civ（归哪个文明序号）、Capital（是不是首都）
			const FCityHandle* Handle = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = Handle ? Run.World.GetCities().Find(*Handle) : nullptr;
			bool bWant = true;
			if (S.TryGetBoolField(TEXT("Exists"), bWant) && (City != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("城想要%s"), bWant ? TEXT("还在") : TEXT("没了"))); return; }
			if (!City) { return; }
			int32 Civ = -1;
			if (S.TryGetNumberField(TEXT("Civ"), Civ) && (!Run.CivList.IsValidIndex(Civ) || City->Civilization != Run.CivList[Civ])) { Run.Fail(Index, FString::Printf(TEXT("城想要归文明 %d"), Civ)); }
			if (S.TryGetBoolField(TEXT("Capital"), bWant) && City->bIsCapital != bWant) { Run.Fail(Index, FString::Printf(TEXT("城想要%s首都"), bWant ? TEXT("是") : TEXT("不是"))); }
			if (S.TryGetBoolField(TEXT("Unclaimed"), bWant) && City->bUnclaimed != bWant) { Run.Fail(Index, FString::Printf(TEXT("城想要%s无主之城"), bWant ? TEXT("是") : TEXT("不是"))); }   // R8
			if (S.TryGetBoolField(TEXT("Faithless"), bWant) && City->bFaithless != bWant) { Run.Fail(Index, FString::Printf(TEXT("城想要%s无信仰之城"), bWant ? TEXT("是") : TEXT("不是"))); }
		}
		else if (Check == TEXT("Civ"))
		{
			// 人属于哪个文明序号（-1 = 没文明）；文明本身还在不在：CivExists + Civ 序号
			int32 Want = -1;
			S.TryGetNumberField(TEXT("Civ"), Want);
			if (S.HasField(TEXT("CivExists")))
			{
				const bool bExists = Run.CivList.IsValidIndex(Want) && Run.World.GetEntities().FindCivilization(Run.CivList[Want]) != nullptr;
				if (bExists != S.GetBoolField(TEXT("CivExists"))) { Run.Fail(Index, FString::Printf(TEXT("文明 %d 想要%s"), Want, S.GetBoolField(TEXT("CivExists")) ? TEXT("还在") : TEXT("没了"))); }
				return;
			}
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" 不在了")); return; }
			const bool bOk = Want < 0 ? !P->Civilization.IsSet() : (Run.CivList.IsValidIndex(Want) && P->Civilization == Run.CivList[Want]);
			if (!bOk) { Run.Fail(Index, FString::Printf(TEXT("%s 想要属于文明 %d"), *Who, Want)); }
		}
		else if (Check == TEXT("Stock"))
		{
			// 文明库存（d4-b）：Resource 写资源 Id，或 Class 写「奇珍」/「战略」（合计）；Is / AtLeast / AtMost
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, FString::Printf(TEXT("没有文明 %d"), CivIndex)); return; }
			float Have = 0.0f;
			FString Resource, Class;
			if (S.TryGetStringField(TEXT("Resource"), Resource)) { Have = Civ->GetStockpile(FName(*Resource)); }
			else if (S.TryGetStringField(TEXT("Class"), Class))
			{
				const EResourceClass Want = Class == TEXT("奇珍") ? EResourceClass::Luxury : EResourceClass::Strategic;
				for (const TPair<FName, float>& P : Civ->ResourceStockpile)
				{
					const FResourceDefinition* R = XWResources::Find(P.Key);
					if (R && R->Class == Want) { Have += P.Value; }
				}
			}
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Is"), V) && !FMath::IsNearlyEqual(Have, (float)V, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("库存 %s%s 想要 %.2f，实际 %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), V) && Have < V - 0.01) { Run.Fail(Index, FString::Printf(TEXT("库存 %s%s 想要至少 %.2f，实际 %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtMost"), V) && Have > V + 0.01) { Run.Fail(Index, FString::Printf(TEXT("库存 %s%s 想要至多 %.2f，实际 %.2f"), *Resource, *Class, V, Have)); }
		}
		else if (Check == TEXT("Nest"))
		{
			// 巢穴（d4-d）：Count（总数）；或 Index + Raiding / Members（斥候 + 袭击者）/ Target（城名）/ Habitat（林沼 / 原野 / 丘陵 / 各处）
			double Count = 0.0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Run.World.MonsterNests.Num() != (int32)Count) { Run.Fail(Index, FString::Printf(TEXT("巢穴想要 %d 个，实际 %d 个"), (int32)Count, Run.World.MonsterNests.Num())); return; }
			int32 N = INDEX_NONE;
			if (!S.TryGetNumberField(TEXT("Index"), N)) { return; }
			if (!Run.World.MonsterNests.IsValidIndex(N)) { Run.Fail(Index, FString::Printf(TEXT("没有第 %d 个巢穴"), N)); return; }
			const FMonsterNest& Nest = Run.World.MonsterNests[N];
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Raiding"), bWant) && Nest.bRaiding != bWant) { Run.Fail(Index, FString::Printf(TEXT("巢穴想要%s袭击"), bWant ? TEXT("在") : TEXT("不在"))); }
			int32 Members = 0;
			if (S.TryGetNumberField(TEXT("Members"), Members) && Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0) != Members)
			{
				Run.Fail(Index, FString::Printf(TEXT("巢穴成员想要 %d，实际 %d"), Members, Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0)));
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text))
			{
				const FCityHandle* City = Run.Cities.Find(Text);
				if (!City || Nest.Target != *City) { Run.Fail(Index, TEXT("巢穴的目标城不是 ") + Text); }
			}
			if (S.TryGetStringField(TEXT("Habitat"), Text) && Text != GetMonsterHabitatName(Nest.Habitat)) { Run.Fail(Index, FString::Printf(TEXT("巢穴地形想要 %s，实际 %s"), *Text, GetMonsterHabitatName(Nest.Habitat))); }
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
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("那一格想要%s怪物"), bWant ? TEXT("有") : TEXT("没有"))); return; }
			if (!Found) { return; }
			FString Prefix;
			if (S.TryGetStringField(TEXT("NamePrefix"), Prefix) && !Found->Name.StartsWith(Prefix)) { Run.Fail(Index, FString::Printf(TEXT("怪物名字想要以 %s 开头，实际 %s"), *Prefix, *Found->Name)); }
			double Blood = 0.0;
			if (S.TryGetNumberField(TEXT("Blood"), Blood) && !FMath::IsNearlyEqual(Found->MonsterMaxBlood, (float)Blood, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("怪物血上限想要 %.2f，实际 %.2f"), Blood, Found->MonsterMaxBlood)); }
		}
		else if (Check == TEXT("Faith"))
		{
			// 信谁（ER-6-11e b）：Who、Civ（信那个文明的神；-1 = 没信仰）
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = Want >= 0 && Run.CivList.IsValidIndex(Want) ? Run.World.GetEntities().FindCivilization(Run.CivList[Want]) : nullptr;
			const FGodHandle WantGod = FC ? FC->PrimaryGod : FGodHandle();
			if (!P || P->BelievedGod != WantGod) { Run.Fail(Index, FString::Printf(TEXT("%s 想要信文明 %d 的神"), *Who, Want)); }
		}
		else if (Check == TEXT("CityYieldGain"))
		{
			// 城市产出比 Mark 时多了多少（ER-6-11f b1）：City、Yield、Gain
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldName((EYieldType)I)) { Yield = (EYieldType)I; } }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#城产出%s%s"), *CityName, *Name));
			if (!City || Yield == EYieldType::Num || !Marked) { Run.Fail(Index, TEXT("CityYieldGain 写错了或没 Mark")); return; }
			const float Gain = Run.World.ComputeCityYields(*City).Get(Yield) - *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("「%s」%s 想要多 %.2f，实际多 %.2f"), *CityName, *Name, Want, Gain)); }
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
			if (bKind && !Kind) { Run.Fail(Index, TEXT("没有这种安抚物：") + KindText); return; }
			FString TierText;   // 可选 Tier（普通 / 优秀 …）
			EAppeasementTier Tier = EAppeasementTier::Common;
			const bool bTier = S.TryGetStringField(TEXT("Tier"), TierText) && XWData::FindEnumByName(TierText, &GetAppeasementTierName, Tier);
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
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("首都库安抚物想要 %d 件，实际 %d 件"), Want, Count)); }
		}
		else if (Check == TEXT("TreasureCandidate"))
		{
			// 这一格能不能放藏宝点（ER-6-11g pre-2）：City、Tile、Is
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			TArray<int32> Tiles;
			if (City) { XWTreasure::GetCandidateTiles(Run.World, *City, Tiles); }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Tiles.Contains(TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("那一格想要%s藏宝点候选"), bWant ? TEXT("是") : TEXT("不是"))); }
		}
		else if (Check == TEXT("TreasureKind"))
		{
			// 藏宝点种类（ER-6-11g pre-2）：Map、Is（土穴 / 弃村 / 浅窟 / 沉船）
			const FItemHandle* Map = Run.Maps.Find(S.GetStringField(TEXT("Map")));
			const FTreasureSite* Site = Map ? XWTreasure::FindSiteOfMap(Run.World, *Map) : nullptr;
			const FString Want = S.GetStringField(TEXT("Is"));
			if (!Site || Want != GetTreasureKindName(Site->Kind)) { Run.Fail(Index, FString::Printf(TEXT("藏宝点想要「%s」，实际「%s」"), *Want, Site ? GetTreasureKindName(Site->Kind) : TEXT("（没有）"))); }
		}
		else if (Check == TEXT("AppeasementKinds"))
		{
			// 种类表（ER-6-11g pre-1）：Count；Names（这几种都在，且都有物品定义）
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (XWAppeasementKinds::GetAll().Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("安抚物种类想要 %d 种，实际 %d 种"), Want, XWAppeasementKinds::GetAll().Num())); }
			for (const FAppeasementKindDef& K : XWAppeasementKinds::GetAll())
			{
				const FItemDef* Def = XWItems::FindDef(K.Id);
				if (!Def || Def->Category != XWItems::GetAppeasementCategory() || Def->DisplayName != K.Name) { Run.Fail(Index, TEXT("这种安抚物没有物品定义：") + K.Name); }
			}
		}
		else if (Check == TEXT("CityStatGain") || Check == TEXT("CityStatRatio"))
		{
			// 城的一项数比 Mark 时（ER-6-11f b2）：City、Stat（安宁 / 忠诚 / 住房 / 城界文化 / 交战恢复 / 修复 / 城墙减伤）、Gain 或 Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#城%s%s"), *Stat, *CityName));
			if (!City || !Marked) { Run.Fail(Index, TEXT("CityStat 写错了或没 Mark：") + Stat); return; }
			const float Now = CityStat(Run, *City, *Stat);
			if (Check == TEXT("CityStatGain"))
			{
				const float Want = (float)S.GetNumberField(TEXT("Gain"));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("「%s」%s 想要多 %.3f，实际多 %.3f"), *CityName, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = (float)S.GetNumberField(TEXT("Ratio"));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("「%s」%s 想要 ×%.3f，实际 ×%.3f"), *CityName, *Stat, Want, Ratio)); }
			}
		}
		else if (Check == TEXT("PersonStatGain") || Check == TEXT("PersonStatRatio"))
		{
			// 人的一项数比 Mark 时（ER-6-11f b3）：Who、Stat（布道 / 守信 / 传教回合）、Gain 或 Ratio
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const float* Marked = Run.Marks.Find(TEXT("#人") + Stat + Who);
			const FPersonHandle H = Run.Get(Who);
			if (!Marked || !H.IsSet()) { Run.Fail(Index, TEXT("PersonStat 写错了或没 Mark：") + Stat); return; }
			const float Now = Stat == TEXT("布道") ? XWMissionary::GetPreach(Run.World, H) : Stat == TEXT("守信") ? XWMissionary::GetKeep(Run.World, H)
				: Stat == TEXT("神性") ? Run.World.GetEntities().FindPerson(H)->GetHeldDivinity() : (float)XWMissionary::GetMissionTurns(Run.World, H);
			if (Check == TEXT("PersonStatGain"))
			{
				const float Want = (float)S.GetNumberField(TEXT("Gain"));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s 想要多 %.3f，实际多 %.3f"), *Who, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = (float)S.GetNumberField(TEXT("Ratio"));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s 想要 ×%.3f，实际 ×%.3f"), *Who, *Stat, Want, Ratio)); }
			}
		}
		else if (Check == TEXT("FoodToGrowRatio"))
		{
			// 成长所需食物是 Mark 时的几倍（ER-6-11f b1）：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(TEXT("#成长") + CityName);
			if (!City || !Marked || *Marked <= 0.0f) { Run.Fail(Index, TEXT("FoodToGrowRatio 写错了或没 Mark")); return; }
			const float Ratio = FoodToGrow(Run, *City) / *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("「%s」成长所需食物想要 ×%.3f，实际 ×%.3f"), *CityName, Want, Ratio)); }
		}
		else if (Check == TEXT("RouteGoldGain"))
		{
			// 商路金币比 Mark 时多了多少（ER-6-11f b1）：From、To、Gain
			const FString From = S.GetStringField(TEXT("From")), To = S.GetStringField(TEXT("To"));
			const FCityHandle* A = Run.Cities.Find(From);
			const FCityHandle* Bc = Run.Cities.Find(To);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#商路%s>%s"), *From, *To));
			if (!A || !Bc || !Marked) { Run.Fail(Index, TEXT("RouteGoldGain 写错了或没 Mark")); return; }
			const float Gain = XWTrade::GetRouteGold(Run.World, *A, *Bc) - *Marked;
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("商路 %s→%s 金币想要多 %.2f，实际多 %.2f"), *From, *To, Want, Gain)); }
		}
		else if (Check == TEXT("Creed"))
		{
			// 已选信条（ER-6-11f a）：Civ、Layer、Dir（选的是本神那一层的哪个方向；"" = 没选）
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilizationHandle CivH = Run.CivList.IsValidIndex(CivIndex) ? Run.CivList[CivIndex] : FCivilizationHandle();
			const FCreedDef* Chosen = XWCreeds::GetChosen(Run.World, CivH, (int32)S.GetNumberField(TEXT("Layer")));
			const FString Want = S.GetStringField(TEXT("Dir"));
			const FString Got = Chosen ? GetCreedDirectionName(Chosen->Direction) : TEXT("");
			if (Want != Got) { Run.Fail(Index, FString::Printf(TEXT("已选信条想要「%s」，实际「%s」"), *Want, *Got)); }
		}
		else if (Check == TEXT("Unrest"))
		{
			// 信仰动荡（ER-6-11e d）：City、Is；Civ = 动荡的是哪个文明的神
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("没有这座城")); return; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (City->UnrestGod.IsSet() != bWant) { Run.Fail(Index, FString::Printf(TEXT("城想要%s信仰动荡"), bWant ? TEXT("在") : TEXT("不在"))); return; }
			int32 CivIndex = -1;
			if (S.TryGetNumberField(TEXT("Civ"), CivIndex))
			{
				const FCivilization* FC = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
				if (!FC || City->UnrestGod != FC->PrimaryGod) { Run.Fail(Index, FString::Printf(TEXT("动荡的想要是文明 %d 的神"), CivIndex)); }
			}
		}
		else if (Check == TEXT("Events"))
		{
			// 玩家事件（A-5）：{"Check":"Events","Civ":0,"Kind":"BattleTurn","Count":1}——这个文明现在这一种事件有几件
			int32 CivIndex = 0, Want = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			S.TryGetNumberField(TEXT("Count"), Want);
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			TArray<FPlayerEvent> Events;
			if (Run.CivList.IsValidIndex(CivIndex)) { XWPlayerEvents::Collect(Run.World, Run.CivList[CivIndex], Events); }
			const int32 Got = Events.FilterByPredicate([Kind](const FPlayerEvent& E) { return E.Kind == Kind; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("事件「%s」想要 %d 件，实际 %d 件"), *Kind.ToString(), Want, Got)); }
		}
		else if (Check == TEXT("Yog"))
		{
			// 犹格开局（A-4a）：{"Check":"Yog","City":"城名","Hero":"主角 Id","Child":"亚当之子 Id（可省）"}——由玩家操控、只有这一座城且是首都、
			// 文明名 = 城名、主角在城里且是城主和王（律令之前也是）；亚当之子在城外、离市中心 1 ~ 2 格、属于犹格文明、理性容量在模板范围里
			const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(Run.World);
			const FCivilization* CivData = Run.World.GetEntities().FindCivilization(Civ);
			if (!CivData) { Run.Fail(Index, TEXT("没有犹格文明")); return; }
			const FString CityName = S.GetStringField(TEXT("City"));
			TArray<FCityHandle> Owned;
			Run.World.GetCities().GetCitiesOf(Civ, Owned);
			const FCity* City = Owned.Num() == 1 ? Run.World.GetCities().Find(Owned[0]) : nullptr;
			if (!City) { Run.Fail(Index, FString::Printf(TEXT("犹格文明想要正好一座城，实际 %d 座"), Owned.Num())); return; }
			if (!Run.World.IsPlayerControlled(Civ)) { Run.Fail(Index, TEXT("犹格文明想要由玩家操控")); }
			if (!City->bIsCapital) { Run.Fail(Index, TEXT("那座城想要是首都")); }
			if (City->Name != CityName || CivData->Name != CityName) { Run.Fail(Index, FString::Printf(TEXT("城名「%s」、文明名「%s」想要都是「%s」"), *City->Name, *CivData->Name, *CityName)); }
			const FPersonHandle Hero = Run.Get(S.GetStringField(TEXT("Hero")));
			const FPerson* HeroP = Run.World.GetEntities().FindPerson(Hero);
			if (!HeroP || HeroP->Name != XWYogStart::GetProtagonist().Name) { Run.Fail(Index, TEXT("主角想要是 Protagonist.json 里的那个人")); }
			if (Run.World.GetCities().GetCityOf(Hero) != Owned[0]) { Run.Fail(Index, TEXT("主角想要在首都里")); }
			if (City->Governor != Hero || XWDiplomacy::GetKing(Run.World, Civ) != Hero) { Run.Fail(Index, TEXT("主角想要是首都的城主和王")); }
			FString ChildId;
			if (S.TryGetStringField(TEXT("Child"), ChildId))
			{
				const FPerson* ChildP = Run.Person(ChildId);
				if (!ChildP) { Run.Fail(Index, ChildId + TEXT(" 不在")); return; }
				const int32 Dist = ChildP->IsOnMap() ? Run.World.GetGrid().GetDistance(ChildP->TileIndex, City->CenterTile) : -1;
				if (Dist < 1 || Dist > 2) { Run.Fail(Index, FString::Printf(TEXT("亚当之子想要在城外离市中心 1 ~ 2 格，实际 %d"), Dist)); }
				if (ChildP->Civilization != Civ) { Run.Fail(Index, TEXT("亚当之子想要属于犹格文明")); }
				if (ChildP->ReasonCapacity < 2000.0f || ChildP->ReasonCapacity > 2800.0f) { Run.Fail(Index, FString::Printf(TEXT("亚当之子的理性容量想要在 2000 ~ 2800，实际 %.0f"), ChildP->ReasonCapacity)); }
			}
		}
		else if (Check == TEXT("InCity"))
		{
			// Who 是不是某座城的市民（ER-6-11e d）：City；Is
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = CityH && Run.World.GetCities().GetCityOf(Run.Get(Who)) == *CityH;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 想要%s在那座城里"), *Who, bWant ? TEXT("") : TEXT("不"))); }
		}
		else if (Check == TEXT("CityFaith"))
		{
			// 城里信某文明的神的人数（ER-6-11e c）：City、Civ、Count；或 Majority（主流是不是那位神；Civ = -1 表示没有主流）
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("没有这座城")); return; }
			const int32 CivIndex = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FGodHandle God = FC ? FC->PrimaryGod : FGodHandle();
			int32 Count = 0;
			for (FPersonHandle H : City->Citizens) { const FPerson* P = Run.World.GetEntities().FindPerson(H); if (P && God.IsSet() && P->BelievedGod == God) { ++Count; } }
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Count"), Want) && Count != Want) { Run.Fail(Index, FString::Printf(TEXT("城里信文明 %d 的神的人想要 %d，实际 %d"), CivIndex, Want, Count)); }
			bool bMajority = false;
			if (S.TryGetBoolField(TEXT("Majority"), bMajority) && (XWMissionary::GetMajorityGod(Run.World, *CityH) == God) != bMajority) { Run.Fail(Index, FString::Printf(TEXT("主流信仰想要%s文明 %d 的神"), bMajority ? TEXT("是") : TEXT("不是"), CivIndex)); }
		}
		else if (Check == TEXT("Preaching"))
		{
			// 传教进度（ER-6-11e b）：Who、Turns（-1 = 没在传）
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Turns"));
			const int32 Got = P && P->PreachCity.IsSet() ? P->PreachTurns : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 传教进度想要 %d，实际 %d"), *Who, Want, Got)); }
			bool bPaused = false;   // 暂停（信条 · 注视，ER-6-11f b3）
			if (S.TryGetBoolField(TEXT("Paused"), bPaused) && (!P || P->bPreachPaused != bPaused)) { Run.Fail(Index, FString::Printf(TEXT("%s 传教想要%s暂停"), *Who, bPaused ? TEXT("") : TEXT("不"))); }
		}
		else if (Check == TEXT("Keep") || Check == TEXT("Preach"))
		{
			// 守信 / 布道（ER-6-11e a）：Who、Is
			const float Got = Check == TEXT("Keep") ? XWMissionary::GetKeep(Run.World, Run.Get(Who)) : XWMissionary::GetPreach(Run.World, Run.Get(Who));
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 的%s想要 %.2f，实际 %.2f"), *Who, Check == TEXT("Keep") ? TEXT("守信") : TEXT("布道"), Want, Got)); }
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
					if (K && K->IsVisible(Nest.Tile)) { Run.Fail(Index, FString::Printf(TEXT("第 %d 格的巢穴有文明看得见"), Nest.Tile)); }
				}
				for (FCityHandle H : Cities)
				{
					const FCity* City = Run.World.GetCities().Find(H);
					if (City && Run.World.GetGrid().GetDistance(City->CenterTile, Nest.Tile) < Run.World.MonsterParams.NestMinCityDistance) { Run.Fail(Index, FString::Printf(TEXT("第 %d 格的巢穴离城太近"), Nest.Tile)); }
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
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldName((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("Treasury 的 Civ 或 Yield 写错了")); return; }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#国库%d%s"), CivIndex, *Name));
			const float Gain = Civ->GetTreasury(Yield) - (Marked ? *Marked : 0.0f);
			const float Want = (float)S.GetNumberField(TEXT("Gain"));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 比记下时想要多 %.2f，实际多 %.2f"), *Name, Want, Gain)); }
		}
		else if (Check == TEXT("Pillaged"))
		{
			// 一格的改良是不是「已破坏」（d4-c）
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = Run.World.GetMap().GetTile(TileAt(Run, S, TEXT("Tile"))).bImprovementPillaged != 0;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("改良已破坏 想要 %s，实际 %s"), bWant ? TEXT("是") : TEXT("否"), bGot ? TEXT("是") : TEXT("否"))); }
		}
		else if (Check == TEXT("TileYield"))
		{
			// 一格的产出（按地图真实数据）：Tile、Yield（食物 / 生产力 / 金币 …）、Is
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Name == GetYieldName((EYieldType)I)) { Yield = (EYieldType)I; } }
			if (Yield == EYieldType::Num) { Run.Fail(Index, TEXT("Yield 写错了：") + Name); return; }
			const float Have = FYieldTable::GetPlaceholder().ComputeTileYields(Run.World.GetMap(), TileAt(Run, S, TEXT("Tile"))).Get(Yield);
			const float Want = (float)S.GetNumberField(TEXT("Is"));
			if (!FMath::IsNearlyEqual(Have, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 想要 %.2f，实际 %.2f"), *Name, Want, Have)); }
		}
		else if (Check == TEXT("Scattered"))
		{
			// 一格上散落的神性（d4-b / d4-e）：Tile + Is / AtLeast
			const float Have = XWDivinityFlow::GetScatteredAt(Run.World, TileAt(Run, S, TEXT("Tile")));
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Is"), V) && !FMath::IsNearlyEqual(Have, (float)V, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("散落神性想要 %.2f，实际 %.2f"), V, Have)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), V) && Have < V - 0.01) { Run.Fail(Index, FString::Printf(TEXT("散落神性想要至少 %.2f，实际 %.2f"), V, Have)); }
		}
		else if (Check == TEXT("Gain"))
		{
			// 比 Mark 时多了多少神性：AtLeast / AtMost
			const FPerson* P = Run.Person(Who);
			if (!P || !Run.Marks.Contains(Who)) { Run.Fail(Index, TEXT("Gain 前要先 Mark")); return; }
			const float Got = P->GetHeldDivinity() - Run.Marks[Who];
			double AtLeast = -TNumericLimits<double>::Max(), AtMost = TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			S.TryGetNumberField(TEXT("AtMost"), AtMost);
			if (Got < AtLeast - 0.001 || Got > AtMost + 0.001) { Run.Fail(Index, FString::Printf(TEXT("%s 回了 %.2f，不在 [%s, %s]"), *Who, Got, *FString::SanitizeFloat(AtLeast), *FString::SanitizeFloat(AtMost))); }
		}
		else if (Check == TEXT("Surrounded"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!City || XWCityDefense::IsSurrounded(Run.World, *City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("包围想要%s"), bWant ? TEXT("是") : TEXT("否"))); }
		}
		else if (Check == TEXT("Wall") || Check == TEXT("Siege"))
		{
			// 城墙减伤（City）/ 攻方的攻城忽视（Who），0~1，±0.001
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			float Got = 0.0f;
			if (Check == TEXT("Wall"))
			{
				const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
				if (!City) { Run.Fail(Index, TEXT("Wall 的城不存在")); return; }
				Got = XWCityDefense::GetWallReduction(Run.World, *City);
			}
			else
			{
				Got = XWCityDefense::GetSiegeIgnore(Run.World, Run.Get(Who));
			}
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s 想要 %.3f，实际 %.3f"), *Check, Want, Got)); }
		}
		else if (Check == TEXT("Defender"))
		{
			// 这座城现在的承受守军是谁（「（空）」= 城防打空）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("Defender 的城不存在")); return; }
			const FPersonHandle D = XWCityDefense::GetDefender(Run.World, *City);
			const FString Got = D.IsSet() ? Run.NameOf(D) : TEXT("（空）");
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("守军想要「%s」，实际「%s」"), *Want, *Got)); }
		}
		else if (Check == TEXT("Near"))
		{
			// Who 离 Of 格正好 Distance 格
			const FPerson* P = Run.Person(Who);
			const int32 Want = (int32)S.GetNumberField(TEXT("Distance"));
			const int32 Got = P && P->IsOnMap() ? Run.World.GetGrid().GetDistance(P->TileIndex, TileAt(Run, S, TEXT("Of"))) : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 离那格想要 %d 格，实际 %d"), *Who, Want, Got)); }
		}
		else if (Check == TEXT("Path"))
		{
			// Who 到 To 有路（不看移动力），而且不经过 Avoids
			const FPathResult Path = Run.World.PlanPath(Run.Get(Who), TileAt(Run, S, TEXT("To")), /*bRespectMovementBudget*/ false);
			if (!Path.bSuccess) { Run.Fail(Index, Who + TEXT(" 走不到那格")); return; }
			const int32 Avoid = TileAt(Run, S, TEXT("Avoids"));
			if (Avoid != INDEX_NONE && Path.Tiles.Contains(Avoid)) { Run.Fail(Index, Who + TEXT(" 的路线穿过了不该穿的格")); }
		}
		else if (Check == TEXT("Attr"))
		{
			// 有效四维（底值 + 装备 + 被动术式）±0.01
			const FPerson* P = Run.Person(Who);
			EAttribute A = EAttribute::Num;
			const FString Name = S.GetStringField(TEXT("Attr"));
			for (int32 I = 0; I < (int32)EAttribute::Num; ++I) { if (Name == GetAttributeName((EAttribute)I)) { A = (EAttribute)I; } }
			if (!P || A == EAttribute::Num) { Run.Fail(Index, TEXT("Attr 写错了或人不在了")); return; }
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!FMath::IsNearlyEqual(P->GetEffectiveAttribute(A), Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 有效%s 想要 %.2f，实际 %.2f"), *Who, *Name, Want, P->GetEffectiveAttribute(A))); }
		}
		else if (Check == TEXT("HitRatio"))
		{
			// 换算后伤害之比（ER-6-11g c3a）：Who 打 Target，来源 Source 比来源 Over（同为攻击，掷点取中值）= Ratio
			EDamageFilter Src = EDamageFilter::All, Over = EDamageFilter::All;
			XWData::FindEnumByName(S.GetStringField(TEXT("Source")), &GetDamageFilterName, Src);
			XWData::FindEnumByName(S.GetStringField(TEXT("Over")), &GetDamageFilterName, Over);
			const FPersonHandle T = Run.Get(S.GetStringField(TEXT("Target")));
			const float A = XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Src);
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Over);
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s 打的 %s / %s 想要 ×%.3f，实际 ×%.3f"), *Who, *S.GetStringField(TEXT("Source")), *S.GetStringField(TEXT("Over")), Want, B > 0.0f ? A / B : 0.0f)); }
		}
		else if (Check == TEXT("StatusCount"))
		{
			// 身上带这个标签的效果有几份（ER-6-11g c3b 叠加规则）：Who、Tag、Is
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag)) { ++Count; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」想要 %d 份，实际 %d 份"), *Who, *Tag.ToString(), Want, Count)); }
		}
		else if (Check == TEXT("TriggerCount"))
		{
			// 身上挂着几个触发器（ER-6-11g c3a）：Who、Is
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Category == EEffectCategory::Trigger) { ++Count; } }
			const int32 Want = (int32)S.GetNumberField(TEXT("Is"));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 身上触发器想要 %d 个，实际 %d 个"), *Who, Want, Count)); }
		}
		else if (Check == TEXT("SlotSkill"))
		{
			// 槽里装的是哪条（ER-6-11g c1）：Who、Slot（1 起）、Skill（名字；空 = 空槽）
			const FPerson* P = Run.Person(Who);
			const int32 Slot = (int32)S.GetNumberField(TEXT("Slot")) - 1;
			if (!P || Slot < 0 || Slot >= FPerson::SkillSlotCount) { Run.Fail(Index, TEXT("SlotSkill 写错了")); return; }
			const FNeutralSkillDef* D = XWNeutralSkills::FindAny(P->SkillSlots[Slot]);
			const FString Got = D ? D->Name : P->SkillSlots[Slot].IsNone() ? FString() : P->SkillSlots[Slot].ToString();
			const FString Want = S.GetStringField(TEXT("Skill"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s 槽 %d 想要「%s」，实际「%s」"), *Who, Slot + 1, *Want, *Got)); }
		}
		else if (Check == TEXT("SkillChance"))
		{
			// 发动几率 = 表里的几率（范围取上限）× 投射比例（ER-6-11g c1）：Who、Skill、Value
			const FNeutralSkillDef* D = XWNeutralSkills::FindAny(FName(*S.GetStringField(TEXT("Skill"))));
			if (!D) { Run.Fail(Index, TEXT("SkillChance 的术式写错了")); return; }
			const float Got = XWCombat::GetFireChance(Run.World, Run.Get(Who), *D, /*bConsume*/ false);   // 含发动率加成（c5b）
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!FMath::IsNearlyEqual(Got, Want, 0.0001f)) { Run.Fail(Index, FString::Printf(TEXT("%s「%s」发动几率想要 %.4f，实际 %.4f"), *Who, *D->Name, Want, Got)); }
		}
		else if (Check == TEXT("Rank"))
		{
			// 序列（ER-6-11g a）：Who、Rank（中文名）
			const FPerson* P = Run.Person(Who);
			const FString Want = S.GetStringField(TEXT("Rank"));
			if (!P || Want != GetSequenceRankName(P->Rank)) { Run.Fail(Index, FString::Printf(TEXT("%s 想要是%s，实际 %s"), *Who, *Want, P ? GetSequenceRankName(P->Rank) : TEXT("（不在了）"))); }
		}
		else if (Check == TEXT("LossVsPreview"))
		{
			// Target 比 Mark 时少掉的神性 = Who 打 Target 这几下的预览之和（H-151 九征不休）：Hits [[伤害率, 是否策略], …]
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
			if (Want <= 0.0f || !FMath::IsNearlyEqual(Lost, Want, 0.05f)) { Run.Fail(Index, FString::Printf(TEXT("掉的神性想要 %.2f（预览），实际 %.2f"), Want, Lost)); }
		}
		else if (Check == TEXT("TrialProgress"))
		{
			// 本文明在这个神迹过了几关（R2）：Civ、Landmark、Stages
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilizationHandle CivH = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
			const int32 Got = XWLandmarkTrials::GetProgress(Run.World, CivH, FName(*S.GetStringField(TEXT("Landmark"))));
			const int32 Want = (int32)S.GetNumberField(TEXT("Stages"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("闯关进度想要 %d 关，实际 %d"), Want, Got)); }
		}
		else if (Check == TEXT("LandmarkSkills"))
		{
			// 本文明的神迹术式数（玩家介入 B-c / B-g）：Civ、Count
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const int32 Got = Civ ? Civ->LandmarkSkills.Num() : -1;
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("神迹术式想要 %d 条，实际 %d"), Want, Got)); }
		}
		else if (Check == TEXT("Blueprints"))
		{
			// 本文明的术式图纸数（R2）：Civ、Count
			const int32 C = (int32)S.GetNumberField(TEXT("Civ"));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const int32 Got = Civ ? Civ->SkillBlueprints.Num() : -1;
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("图纸想要 %d 张，实际 %d"), Want, Got)); }
		}
		else if (Check == TEXT("Adjacency"))
		{
			// 一格上区域的相邻加成（2026-10-02）：Tile、Yield，加 Value（绝对值）或 Gain（比上次 Mark 多多少）
			const int32 AT = TileAt(Run, S, TEXT("Tile"));
			const FDistrictHandle DH = Run.World.GetDistricts().GetDistrictAt(AT);
			EYieldType Yield = EYieldType::Food;
			if (!DH.IsSet() || !XWData::FindEnumByName(S.GetStringField(TEXT("Yield")), &GetYieldName, Yield)) { Run.Fail(Index, TEXT("这一格没有区域，或产出名写错了")); return; }
			const float Got = Run.World.GetDistricts().GetAdjacency(DH, Run.World.GetMap(), Run.World.GetGrid()).Values[(int32)Yield];
			double Want = 0.0;
			if (S.TryGetNumberField(TEXT("Value"), Want))
			{
				if (!FMath::IsNearlyEqual(Got, (float)Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("相邻加成想要 %.2f，实际 %.2f"), Want, Got)); }
			}
			else
			{
				const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#相邻%d%s"), AT, GetYieldName(Yield)));
				Want = S.GetNumberField(TEXT("Gain"));
				const float Gain = Marked ? Got - *Marked : Got;
				if (!FMath::IsNearlyEqual(Gain, (float)Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("相邻加成想要 +%.2f，实际 +%.2f（现在 %.2f）"), Want, Gain, Got)); }
			}
		}
		else if (Check == TEXT("HitVs"))
		{
			// 同一个人打两个目标的伤害之比（R3 在此防御）：Who 打 Target ÷ Who 打 Other = Ratio（掷点取中值）
			const float A = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Target"))), 1.0f, false, EDamageFilter::Physical);
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Other"))), 1.0f, false, EDamageFilter::Physical);
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s 打两个目标之比想要 ×%.3f，实际 %.3f / %.3f"), *Who, Want, A, B)); }
		}
		else if (Check == TEXT("FreshWater"))
		{
			// 这一格有没有淡水（R3）：Tile、Is
			const bool Got = FCityRegistry::HasFreshWaterAt(TileAt(Run, S, TEXT("Tile")), Run.World.GetMap(), Run.World.GetGrid());
			bool Want = true;
			S.TryGetBoolField(TEXT("Is"), Want);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("淡水想要 %s，实际 %s"), Want ? TEXT("有") : TEXT("没有"), Got ? TEXT("有") : TEXT("没有"))); }
		}
		else if (Check == TEXT("QueueProgressRatio"))
		{
			// 队首这一项已投入的生产力 ÷ Mark 时这座城的生产力（R3 相邻建区域加速）：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* CityH = Run.Cities.Find(CityName);
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#城产出%s%s"), *CityName, GetYieldName(EYieldType::Production)));
			const float Want = (float)S.GetNumberField(TEXT("Ratio"));
			const float Got = (C && C->ProductionQueue.Num() > 0 && Marked && *Marked > 0.0f) ? C->ProductionQueue[0].AccumulatedProduction / *Marked : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("「%s」队首投入 / 生产力想要 ×%.3f，实际 ×%.3f"), *CityName, Want, Got)); }
		}
		else if (Check == TEXT("QueueCost"))
		{
			// 城生产队列最后一项的生产力成本 ±0.01（ER-6-11g d）：City、Value
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			const float Got = (C && C->ProductionQueue.Num() > 0) ? C->ProductionQueue.Last().ProductionCost : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("队尾成本想要 %.2f，实际 %.2f"), Want, Got)); }
		}
		else if (Check == TEXT("Movement"))
		{
			// 剩余移动力 ±0.01（ER-6-11g d）：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!P || !FMath::IsNearlyEqual(P->MovementLeft, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 移动力想要 %.2f，实际 %.2f"), *Who, Want, P ? P->MovementLeft : -1.0f)); }
		}
		else if (Check == TEXT("Capacity"))
		{
			// 理性容量 ±0.01（ER-6-11g a）：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = (float)S.GetNumberField(TEXT("Value"));
			if (!P || !FMath::IsNearlyEqual(P->ReasonCapacity, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s 理性容量想要 %.2f，实际 %.2f"), *Who, Want, P ? P->ReasonCapacity : -1.0f)); }
		}
		else if (Check == TEXT("Conservation"))
		{
			// 理性守恒误差 < 0.01（ER-6-11g a）
			const float Error = Run.World.GetReasonPool().AuditConservation(Run.World.GetEntities(), &Run.World.GetCities(), &Run.World.GetGods(), &Run.World.Items);
			if (Error >= 0.01f) { Run.Fail(Index, FString::Printf(TEXT("理性守恒误差 %.4f"), Error)); }
		}
		else if (Check == TEXT("Divinity"))
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" 已经不在了")); return; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float D = P->GetHeldDivinity();
			bool bFlag = false;
			if (S.TryGetBoolField(TEXT("BelowMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AboveMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Above = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AtMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who] + 0.01; Above = Run.Marks[Who] - 0.01; }   // 和记下的一样（d4-a）
			if (!(D < Below && D > Above)) { Run.Fail(Index, FString::Printf(TEXT("%s 神性 %.2f 不在 (%s, %s) 里"), *Who, D, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else
		{
			Run.Fail(Index, TEXT("不认识的步骤（Do / Check 写错了？）"));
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
	TestTrue(TEXT("★★ 至少要有一个场景文件（Content/XW/Data/Scenarios/*.json）"), Files.Num() > 0);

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
		AddInfo(FString::Printf(TEXT("〔场景〕%s：%s"), *Run.Name, Run.Errors.Num() == 0 ? TEXT("通过") : TEXT("有错")));
	}
	AddInfo(FString::Printf(TEXT("〔场景〕共 %d 个文件、%d 步"), Files.Num(), Steps));
	return true;
}
