// Copyright Epic Games, Inc. All Rights Reserved.

#include "Engine/World.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/CityYields.h"
#include "Entity/EntityRegistry.h"
#include "Game/XWDemoGameMode.h"
#include "Game/XWDemoPlayerController.h"
#include "Game/XWSaveFile.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/PolicySystem.h"
#include "Progress/ProgressTree.h"
#include "World/Commands.h"
#include "Story/StoryTable.h"
#include "Story/StoryEngine.h"
#include "World/YogStart.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/ProtagonistAbilities.h"
#include "World/Rituals.h"
#include "World/Oracles.h"
#include "World/Chronicle.h"
#include "World/Sequence.h"
#include "Entity/SequenceTable.h"
#include "World/PlayerEvents.h"
#include "UI/XWMapHighlights.h"
#include "Render/XWMapRenderer.h"
#include "World/CivilizationBirth.h"
#include "World/Experience.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "World/Serenity.h"
#include "World/Governor.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/AppeasementKinds.h"
#include "World/Creeds.h"
#include "World/Missionary.h"
#include "World/Sequence.h"
#include "World/SkillEffects.h"
#include "World/SignatureSkills.h"
#include "World/Monsters.h"
#include "World/Projects.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "World/AppeasementRoll.h"
#include "World/Crafting.h"
#include "World/Equipping.h"
#include "World/EquipmentTypes.h"
#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/TradeRoutes.h"
#include "World/Treasure.h"
#include "World/UnitActions.h"
#include "World/Wonders.h"
#include "World/Decrees.h"
#include "World/Diplomacy.h"
#include "World/Rules.h"
#include "World/LandmarkTrials.h"
#include "World/LandmarkTypes.h"
#include "World/XWWorld.h"

/**
 * 时代推进（ER）已落地功能的测试命令（2026-09-26，ER-6-7 5-e）。
 *
 * 没有 AI 之前，项目、皈依、古林、征兵、挖宝这些新规则在长跑里走不到，只能在游戏关卡里手动触发。
 * 只在游戏关卡里有效（要有 `AXWDemoGameMode`）。输出一律走 `[XW.Dev]`。
 *
 * | 参数 | 写法 |
 * | --- | --- |
 * | 文明 | `XW.Civ.Show` 列出来的序号，省略 = 0 |
 * | 城 | `XW.Civ.Show <文明>` 列出来的城序号（全局） |
 * | 人 | 名字，或 `XW.Person.List` 列出来的 `#序号`（全局） |
 * | 区域 / 产出 | 英文名（HolySite、Faith）或中文名 |
 */

namespace
{
	const TCHAR* GDevPrefix = TEXT("[XW.Dev]");

	#define XW_DEV_LOG(Format, ...) UE_LOG(LogTemp, Display, TEXT("%s ") Format, GDevPrefix, ##__VA_ARGS__)

	AXWDemoGameMode* GetMode()
	{
		UWorld* World = GWorld;
		AXWDemoGameMode* Mode = World ? World->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		if (!Mode || !Mode->GetSimWorldForDev())
		{
			XW_DEV_LOG(TEXT("⚠️ 当前关卡没有正在跑的一局 —— 这条命令只在游戏关卡里有用"));
			return nullptr;
		}
		return Mode;
	}

	// --- 参数解析 ---------------------------------------------------------------

	FCivilizationHandle ParseCiv(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const int32 Index = Args.IsValidIndex(At) ? FCString::Atoi(*Args[At]) : 0;
		if (!Civs.IsValidIndex(Index))
		{
			XW_DEV_LOG(TEXT("⚠️ 没有第 %d 个文明（共 %d 个）"), Index, Civs.Num());
			return FCivilizationHandle();
		}
		return Civs[Index];
	}

	FCityHandle ParseCity(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		if (!Args.IsValidIndex(At) || !Args[At].IsNumeric() || !Cities.IsValidIndex(FCString::Atoi(*Args[At])))
		{
			XW_DEV_LOG(TEXT("⚠️ 城序号不对（共 %d 座，用 XW.Civ.Show <文明> 看序号）"), Cities.Num());
			return FCityHandle();
		}
		return Cities[FCString::Atoi(*Args[At])];
	}

	FPersonHandle ParsePerson(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At))
		{
			XW_DEV_LOG(TEXT("⚠️ 少了人（名字或 #序号）"));
			return FPersonHandle();
		}
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);

		const FString& Arg = Args[At];
		if (Arg.StartsWith(TEXT("#")))
		{
			const int32 Index = FCString::Atoi(*Arg.Mid(1));
			if (People.IsValidIndex(Index)) { return People[Index]; }
		}
		for (FPersonHandle Handle : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->Name == Arg) { return Handle; }
		}
		XW_DEV_LOG(TEXT("⚠️ 找不到人「%s」"), *Arg);
		return FPersonHandle();
	}

	/** 交战中还没轮到他：提示现在轮到谁（ER-6-11d d2-a） */
	bool RequireTurn(const FXWWorld& World, FPersonHandle Who)
	{
		if (XWBattle::IsTurnOf(World, Who)) { return true; }
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, XWBattle::FindZoneOf(World, Who)));
		if (Now)
		{
			XW_DEV_LOG(TEXT("⚠️ 「%s」在交战中，还没轮到他（现在轮到「%s」；XW.Battle.Zones 看队列）"), Me ? *Me->Name : TEXT("?"), *Now->Name);
		}
		else
		{
			XW_DEV_LOG(TEXT("⚠️ 「%s」在交战中，他所在的区域这一轮已经走完，下一回合再动"), Me ? *Me->Name : TEXT("?"));
		}
		return false;
	}

	/** 中立构筑池的术式：Id（Skill.200097）或中文名（迫近）都认 */
	const FNeutralSkillDef* ParseNeutralSkill(const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At)) { XW_DEV_LOG(TEXT("⚠️ 少了术式（Id 或名字）")); return nullptr; }
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
		{
			if (Def.Id.ToString() == Args[At] || Def.Name == Args[At]) { return &Def; }
		}
		XW_DEV_LOG(TEXT("⚠️ 中立构筑池里没有「%s」"), *Args[At]);
		return nullptr;
	}

	/** 资源：Id（Iron）或中文名（铁）都认 */
	const FResourceDefinition* ParseResource(const FString& Arg)
	{
		for (const FResourceDefinition& R : XWResources::GetAll())
		{
			if (R.Name.ToString() == Arg || R.DisplayName == Arg) { return &R; }
		}
		XW_DEV_LOG(TEXT("⚠️ 没有资源「%s」"), *Arg);
		return nullptr;
	}

	/** 首都库里的东西，序号就是 `XW.Vault` 列出来的 #N */
	void VaultOf(const FXWWorld& World, FCivilizationHandle Civ, TArray<FItemHandle>& Out)
	{
		Out.Reset();
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Out); }
	}

	bool ParseDistrictType(const FString& Arg, EDistrictType& Out)
	{
		for (int32 Index = 0; Index < (int32)EDistrictType::Num; ++Index)
		{
			const EDistrictType Type = (EDistrictType)Index;
			if (Arg == GetDistrictTypeId(Type) || Arg == GetDistrictTypeName(Type)) { Out = Type; return true; }
		}
		XW_DEV_LOG(TEXT("⚠️ 没有区域「%s」"), *Arg);
		return false;
	}

	bool ParseYield(const FString& Arg, EYieldType& Out)
	{
		static const TCHAR* Ids[] = { TEXT("Food"), TEXT("Production"), TEXT("Gold"), TEXT("Science"),
			TEXT("Culture"), TEXT("Faith"), TEXT("Divinity") };
		static_assert(UE_ARRAY_COUNT(Ids) == (int32)EYieldType::Num, "EYieldType 改了要同步这里");
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			if (Arg == Ids[Index] || Arg == GetYieldName((EYieldType)Index)) { Out = (EYieldType)Index; return true; }
		}
		XW_DEV_LOG(TEXT("⚠️ 没有产出「%s」"), *Arg);
		return false;
	}

	/** 城里这种区域的那一个 */
	FDistrictHandle FindDistrictOf(const FXWWorld& World, FCityHandle City, EDistrictType Type)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (District && District->Type == Type) { return Handle; }
		}
		return FDistrictHandle();
	}

	FString DescribeTreasury(const FYields& Yields)
	{
		FString Out;
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			Out += FString::Printf(TEXT("%s %.0f  "), GetYieldName((EYieldType)Index), Yields.Values[Index]);
		}
		return Out;
	}

	// --- XW.Civ.Show -------------------------------------------------------------

	void CivShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("第 %d 回合，%d 个文明："), World.GetCurrentTurn(), Civs.Num());
			for (int32 Index = 0; Index < Civs.Num(); ++Index)
			{
				const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[Index]);
				const FGovernmentDef* Gov = XWGovernor::GetGovernmentOf(Civs[Index], World);
				XW_DEV_LOG(TEXT("  #%d %s｜%d 人｜政体 %s｜%s"), Index, *Civ->Name, Civ->People.Num(),
					Gov ? *Gov->DisplayName : TEXT("无"), *DescribeTreasury(Civ->Treasury));
			}
			return;
		}

		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		const FGovernmentDef* Gov = XWGovernor::GetGovernmentOf(CivHandle, World);
		XW_DEV_LOG(TEXT("%s｜%d 人｜国库 %s"), *Civ->Name, Civ->People.Num(), *DescribeTreasury(Civ->Treasury));
		XW_DEV_LOG(TEXT("  政体 %s%s｜免费换卡窗口 %s"), Gov ? *Gov->DisplayName : TEXT("无"), Gov && Gov->bTheocracy ? TEXT("（神权）") : TEXT(""),
			Civ->Policies.bFreeSwapWindow ? TEXT("开着") : TEXT("关着"));
		for (int32 Slot = 0; Slot < Civ->Policies.Slots.Num(); ++Slot)
		{
			const FPolicySlot& S = Civ->Policies.Slots[Slot];
			const FPolicyCardDef* Card = XWPolicy::FindCard(S.Card);
			const FDecreeDef* Decree = Card ? nullptr : XWDecrees::Find(S.Card);
			XW_DEV_LOG(TEXT("    槽 %d（%s）：%s"), Slot, GetPolicySlotTypeName(S.Type),
				Card ? *Card->DisplayName : Decree ? *FString::Printf(TEXT("%s（%s ×%.2f）"), *Decree->Name, *Decree->Text, XWDecrees::GetScale(World, CivHandle, Decree->ScaleBy)) : TEXT("空"));
		}
		for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
		{
			const FName Current = Civ->Progress.GetCurrentResearch((EProgressTree)Tree);
			XW_DEV_LOG(TEXT("  %s：在研 %s"), GetProgressTreeName((EProgressTree)Tree),
				Current.IsNone() ? TEXT("—") : *Current.ToString());
		}

		// 点数库与术式图纸（ER-6-11a）
		{
			FString Points;
			TArray<FName> PointIds;
			Civ->Points.GetKeys(PointIds);
			PointIds.Sort(FNameLexicalLess());
			for (FName Id : PointIds) { Points += FString::Printf(TEXT("%s %.1f  "), *Id.ToString(), Civ->Points[Id]); }
			XW_DEV_LOG(TEXT("  点数库：%s"), Points.IsEmpty() ? TEXT("空") : *Points);
			FString Stock;
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				const float N = Civ->GetStockpile(R.Name);
				if (N > 0.0f) { Stock += FString::Printf(TEXT("%s %.0f  "), *R.DisplayName, N); }
			}
			XW_DEV_LOG(TEXT("  资源存量（战略 · 奇珍）：%s"), Stock.IsEmpty() ? TEXT("空") : *Stock);
			XW_DEV_LOG(TEXT("  术式图纸 %d 张（按解开顺序）："), Civ->SkillBlueprints.Num());
			for (int32 Index = 0; Index < Civ->SkillBlueprints.Num(); ++Index)
			{
				const FSkillBlueprint& B = Civ->SkillBlueprints[Index];
				const FNeutralSkillDef* Def = XWNeutralSkills::Find(B.Skill);
				XW_DEV_LOG(TEXT("    %d. %s %s（%s）%s"), Index + 1, Def ? GetSkillGradeName(Def->Grade) : TEXT("?"),
					Def ? *Def->Name : TEXT("表里已没有"), *B.Skill.ToString(), B.bUnlocked ? TEXT("｜已解开") : TEXT("｜未解开"));
			}
		}

		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (int32 Index = 0; Index < Cities.Num(); ++Index)
		{
			const FCity* City = World.GetCities().Find(Cities[Index]);
			if (!City || City->Civilization != CivHandle) { continue; }

			const FPerson* Governor = World.GetEntities().FindPerson(City->Governor);
			XW_DEV_LOG(TEXT("  城 #%d %s%s｜人口 %d｜市中心第 %d 格｜城主 %s"), Index, *City->Name,
				City->bIsCapital ? TEXT("（首都）") : TEXT(""), City->GetPopulation(), City->CenterTile,
				Governor ? *Governor->Name : TEXT("空缺"));

			TArray<FDistrictHandle> Districts;
			World.GetDistricts().GetDistrictsOf(Cities[Index], Districts);
			for (FDistrictHandle Handle : Districts)
			{
				const FDistrict* District = World.GetDistricts().Find(Handle);
				if (!District) { continue; }
				FString Buildings;
				for (const FDistrictBuilding& B : District->Buildings)
				{
					const FBuildingDef* Def = XWBuilding::Find(B.Id);
					Buildings += Def ? Def->DisplayName + TEXT(" ") : B.Id.ToString() + TEXT(" ");
				}
				XW_DEV_LOG(TEXT("    %s（第 %d 格）专家 %d：%s"), GetDistrictTypeName(District->Type),
					District->TileIndex, District->Specialists.Num(), *Buildings);
			}
			for (const FActiveProject& Project : City->Projects)
			{
				const FProjectDef* Def = XWProject::Find(Project.ProjectId);
				XW_DEV_LOG(TEXT("    项目：%s（%d / %d 回合）"), Def ? *Def->DisplayName : *Project.ProjectId.ToString(),
					Project.TurnsDone, Def ? Def->Turns : 0);
			}
			for (const TPair<int32, FName>& Wonder : World.GetMap().GetConstructedWonders())
			{
				if (World.GetCities().GetTileOwner(Wonder.Key) != Cities[Index]) { continue; }
				const FWonderDef* Def = XWWonder::Find(Wonder.Value);
				XW_DEV_LOG(TEXT("    构筑神迹：%s（第 %d 格）"), Def ? *Def->DisplayName : *Wonder.Value.ToString(), Wonder.Key);
			}
			for (const FProductionItem& Item : City->ProductionQueue)
			{
				XW_DEV_LOG(TEXT("    生产队列：%s %.0f / %.0f"), *Item.Describe(), Item.AccumulatedProduction, Item.ProductionCost);
			}
		}
	}

	// --- XW.Yield.Add ------------------------------------------------------------

	void YieldAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Yield.Add <产出> <数量> [文明]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		EYieldType Yield;
		if (!ParseYield(Args[0], Yield)) { return; }
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 2));
		if (!Civ) { return; }

		Civ->Treasury.Values[(int32)Yield] += FCString::Atof(*Args[1]);
		XW_DEV_LOG(TEXT("%s 国库：%s"), *Civ->Name, *DescribeTreasury(Civ->Treasury));
	}

	// --- XW.Progress.Show / Grant ------------------------------------------------

	void ProgressShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 0));
		if (!Civ) { return; }

		const FProgressTreeSet& Trees = World.GetTrees();
		for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
		{
			TArray<FName> Ids;
			Trees.GetNodesOf((EProgressTree)Tree, Ids);
			XW_DEV_LOG(TEXT("%s（%s）："), GetProgressTreeName((EProgressTree)Tree), *Civ->Name);
			for (FName Id : Ids)
			{
				const FProgressNode* Node = Trees.FindNode(Id);
				const bool bDone = Civ->Progress.HasResearched(Id);
				const bool bCan = !bDone && XWProgress::CanResearch(Id, Civ->Progress, Trees) == EResearchResult::Ok;
				XW_DEV_LOG(TEXT("  %s %s（%s）"), bDone ? TEXT("[已研]") : (bCan ? TEXT("[可研]") : TEXT("[锁着]")),
					*Node->DisplayName, *Id.ToString());
			}
		}
	}

	void GrantWithPrereqs(FCivilizationProgress& Progress, const FProgressTreeSet& Trees, FName Id, int32& Count)
	{
		const FProgressNode* Node = Trees.FindNode(Id);
		if (!Node || Progress.HasResearched(Id)) { return; }
		for (FName Pre : Node->Prerequisites) { GrantWithPrereqs(Progress, Trees, Pre, Count); }
		Progress.Researched.Add(Id);
		Progress.Invested.Remove(Id);
		for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
		{
			if (Progress.CurrentResearch[Tree] == Id) { Progress.CurrentResearch[Tree] = NAME_None; }
		}
		++Count;
	}

	void ProgressGrant(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Progress.Grant <节点 Id | all> [文明]（连前置一起点亮）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 1);
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		const FProgressTreeSet& Trees = World.GetTrees();
		int32 Count = 0;
		if (Args[0] == TEXT("all"))
		{
			for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
			{
				TArray<FName> Ids;
				Trees.GetNodesOf((EProgressTree)Tree, Ids);
				for (FName Id : Ids) { GrantWithPrereqs(Civ->Progress, Trees, Id, Count); }
			}
		}
		else
		{
			if (!Trees.FindNode(FName(*Args[0]))) { XW_DEV_LOG(TEXT("⚠️ 没有节点「%s」"), *Args[0]); return; }
			GrantWithPrereqs(Civ->Progress, Trees, FName(*Args[0]), Count);
		}

		XWProgress::RecomputeEra(Civ->Progress, Trees, World.ProgressParams);
		World.RefreshKnowledge(CivHandle);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s 点亮了 %d 个节点（政体下回合由 AI 换上）"), *Civ->Name, Count);
	}

	// --- XW.District / XW.Build --------------------------------------------------

	void PlaceDistrict(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.District <城> <区域> [格]（不给格就在领土里找第一个能放的）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		EDistrictType Type;
		if (!City || !ParseDistrictType(Args[1], Type)) { return; }

		int32 Tile = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE;
		if (Tile == INDEX_NONE)
		{
			for (int32 Candidate : City->OwnedTiles)
			{
				if (World.CanPlaceDistrict(CityHandle, Candidate, Type) == EDistrictPlacementResult::Ok) { Tile = Candidate; break; }
			}
			if (Tile == INDEX_NONE) { XW_DEV_LOG(TEXT("⚠️ %s 领土里没有能放%s的格"), *City->Name, GetDistrictTypeName(Type)); return; }
		}

		const EDistrictPlacementResult Result = World.CanPlaceDistrict(CityHandle, Tile, Type);
		if (Result != EDistrictPlacementResult::Ok)
		{
			XW_DEV_LOG(TEXT("⚠️ 第 %d 格放不了%s：%s"), Tile, GetDistrictTypeName(Type), GetPlacementResultName(Result));
			return;
		}
		World.PlaceDistrict(CityHandle, Tile, Type);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s 在第 %d 格建好了%s"), *City->Name, Tile, GetDistrictTypeName(Type));
	}

	void Build(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Build <城> <建筑 Id>（直接建好，不花钱）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		const FBuildingDef* Def = XWBuilding::Find(FName(*Args[1]));
		if (!City) { return; }
		if (!Def) { XW_DEV_LOG(TEXT("⚠️ 没有建筑「%s」"), *Args[1]); return; }

		const FDistrictHandle District = FindDistrictOf(World, CityHandle, Def->RequiredDistrict);
		if (!District.IsSet())
		{
			XW_DEV_LOG(TEXT("⚠️ %s 没有%s，先 XW.District"), *City->Name, GetDistrictTypeName(Def->RequiredDistrict));
			return;
		}
		const EBuildingPlacementResult Result = World.GetDistricts().CanAddBuilding(District, Def->Id);
		if (Result != EBuildingPlacementResult::Ok)
		{
			XW_DEV_LOG(TEXT("⚠️ 建不了%s：%s"), *Def->DisplayName, GetBuildingResultName(Result));
			return;
		}
		World.GetDistricts().AddBuilding(District, Def->Id);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s 建好了%s"), *City->Name, *Def->DisplayName);
	}

	// --- XW.Project.Start / Stop -------------------------------------------------

	void ProjectStart(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Project.Start <城> <项目 Id>（Sacrifice / HiddenOracle / SkillResearch；打造用 XW.Craft）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		const EProjectResult Result = XWProject::Start(World, City, FName(*Args[1]));
		XW_DEV_LOG(TEXT("挂项目「%s」：%s"), *Args[1], XWProject::GetResultName(Result));
	}

	void ProjectStop(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Project.Stop <城> <项目 Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		XW_DEV_LOG(TEXT("撤项目「%s」：%s"), *Args[1],
			XWProject::Stop(World, City, FName(*Args[1])) ? TEXT("撤下了") : TEXT("没挂着"));
	}

	// --- XW.Skill.Give / First / Equip / Unequip（ER-6-11a）-------------------------

	void SkillGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Skill.Give <术式> [文明] [解开]（直接给一张图纸；写「解开」同时解开）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 0);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 1));
		if (!Def || !Civ) { return; }

		const bool bAdded = XWSkillResearch::AddBlueprint(*Civ, Def->Id);
		const bool bUnlock = Args.Num() > 2 && Args[2] == TEXT("解开");
		if (bUnlock)
		{
			for (FSkillBlueprint& B : Civ->SkillBlueprints) { if (B.Skill == Def->Id) { B.bUnlocked = true; } }
		}
		XW_DEV_LOG(TEXT("%s %s图纸「%s」%s"), *Civ->Name, bAdded ? TEXT("拿到") : TEXT("本来就有"), *Def->Name,
			bUnlock ? TEXT("，已解开") : TEXT(""));
	}

	void SkillFirst(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Skill.First <术式> [文明]（挪到没解开的最前，先解开它）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 0);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 1));
		if (!Def || !Civ) { return; }
		XW_DEV_LOG(TEXT("%s「%s」%s"), *Civ->Name, *Def->Name,
			XWSkillResearch::MoveToFront(*Civ, Def->Id) ? TEXT("挪到了最前") : TEXT("没挪：没有这张图纸，或已经解开"));
	}

	void SkillEquip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Skill.Equip <人> <术式> [槽=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 1);
		if (!Person.IsSet() || !Def) { return; }
		const int32 Slot = (Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1) - 1;
		const ESkillSlotResult Result = XWSkillSlots::Equip(World, Person, Slot, Def->Id);
		XW_DEV_LOG(TEXT("「%s」槽 %d 装「%s」：%s"), *Args[0], Slot + 1, *Def->Name, XWSkillSlots::GetResultName(Result));
	}

	void SkillUnequip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Skill.Unequip <人> [槽=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		const int32 Slot = (Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1) - 1;
		XW_DEV_LOG(TEXT("「%s」槽 %d：%s"), *Args[0], Slot + 1,
			XWSkillSlots::Unequip(World, Person, Slot) ? TEXT("卸下了") : TEXT("本来就空（或槽号不对）"));
	}

	// --- XW.Vault / Craft / Equip / Unequip / Appeasement.Give / Stock.Add（ER-6-11c）---

	void VaultShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivH = ParseCiv(World, Args, 0);
		if (!CivH.IsSet()) { return; }
		TArray<FItemHandle> Items;
		VaultOf(World, CivH, Items);
		XW_DEV_LOG(TEXT("%s 首都库 %d 件："), *World.GetEntities().FindCivilization(CivH)->Name, Items.Num());
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			const FItemInstance* It = World.Items.Find(Items[Index]);
			XW_DEV_LOG(TEXT("  #%d %s%s"), Index, *XWItems::Describe(World, Items[Index]),
				It && It->StoredReason > 0.0f ? *FString::Printf(TEXT("｜理性 %.0f"), It->StoredReason) : TEXT(""));
		}
	}

	void Craft(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 4)
		{
			XW_DEV_LOG(TEXT("用法：XW.Craft <城> <装备 Id> <奇珍> <#安抚物…> [战略资源…]（安抚物写 XW.Vault 里的 #序号）"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		const FCity* CityData = World.GetCities().Find(City);
		const FResourceDefinition* Lux = ParseResource(Args[2]);
		if (!CityData || !Lux) { return; }

		TArray<FItemHandle> Vault;
		VaultOf(World, CityData->Civilization, Vault);
		FCraftOrder Order;
		Order.Equipment = FName(*Args[1]);
		Order.Luxury = Lux->Name;
		for (int32 i = 3; i < Args.Num(); ++i)
		{
			if (Args[i].StartsWith(TEXT("#")))
			{
				const int32 N = FCString::Atoi(*Args[i].Mid(1));
				if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("⚠️ 首都库没有 %s（用 XW.Vault 看序号）"), *Args[i]); return; }
				Order.Appeasements.Add(Vault[N]);
			}
			else if (const FResourceDefinition* S = ParseResource(Args[i])) { Order.Strategics.Add(S->Name); }
			else { return; }
		}
		const EProjectResult Result = XWProject::Start(World, City, TEXT("Craft"), &Order);
		if (Result == EProjectResult::Ok)
		{
			XW_DEV_LOG(TEXT("挂打造「%s」：可以，成功率 %.1f%%，结算扣 %.0f 金"), *Args[1],
				XWCrafting::GetSuccessChance(World, CityData->Projects.Last().District, Order) * 100.0f, XWCrafting::GetGoldCost(Order.Equipment));
			return;
		}
		// 单子不对时说清是哪一条
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(City, Districts);
		FDistrictHandle Camp;
		for (FDistrictHandle H : Districts) { if (XWCrafting::GetBaseTier(World, H) != INDEX_NONE) { Camp = H; } }
		XW_DEV_LOG(TEXT("挂打造「%s」：%s%s"), *Args[1], XWProject::GetResultName(Result),
			Result == EProjectResult::BadCraftOrder ? *FString::Printf(TEXT("——%s"), XWCrafting::GetCheckName(XWCrafting::Check(World, City, Camp, Order))) : TEXT(""));
	}

	void EquipCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Equip <人> <#装备>（序号看 XW.Vault）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		TArray<FItemHandle> Vault;
		VaultOf(World, P->Civilization, Vault);
		const int32 N = Args[1].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[1].Mid(1)) : INDEX_NONE;
		if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("⚠️ 首都库没有 %s（用 XW.Vault 看序号）"), *Args[1]); return; }
		const FString Name = XWItems::Describe(World, Vault[N]);
		XW_DEV_LOG(TEXT("「%s」穿「%s」：%s"), *P->Name, *Name, XWEquip::GetResultName(XWEquip::Equip(World, Who, Vault[N])));
	}

	void UnequipCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Unequip <人> <主手 | 副手 | 防具>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		EEquipSlot Slot;
		if (!Who.IsSet()) { return; }
		if (!XWData::FindEnumByName(Args[1], &GetEquipSlotId, Slot)) { XW_DEV_LOG(TEXT("Slot must be MainHand / OffHand / Armor")); return; }
		XW_DEV_LOG(TEXT("「%s」脱%s：%s"), *Args[0], *Args[1], XWEquip::GetResultName(XWEquip::Unequip(World, Who, Slot)));
	}

	void AppeasementGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Appeasement.Give <Tier: Common | Fine | ...> [civ] [kind] (into the capital store; reason comes from the Yog pool)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		EAppeasementTier Tier;
		if (!XWData::FindEnumByName(Args[0], &GetAppeasementTierId, Tier)) { XW_DEV_LOG(TEXT("Tier must be Common / Fine / Flawless / Perfect / Legendary / Mythic")); return; }
		const FCivilizationHandle CivH = ParseCiv(World, Args, 1);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("⚠️ 这个文明没有首都")); return; }
		// 种类：第 3 个参数（名字或 Id），不写取种类表第一种（ER-6-11g pre-1）
		const FAppeasementKindDef* Kind = Args.IsValidIndex(2) ? XWAppeasementKinds::Find(FName(*Args[2])) : nullptr;
		if (!Kind && XWAppeasementKinds::GetAll().Num() > 0) { Kind = &XWAppeasementKinds::GetAll()[0]; }
		if (!Kind) { XW_DEV_LOG(TEXT("⚠️ 种类表是空的")); return; }
		const FName Source = Kind->Id;
		FItemInstance Item = XWAppeasement::MakeAtTier(Source, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("首都库多了一件「%s」"), *XWItems::Describe(World, H));
	}

	/** 往首都库塞一件普通品级的装备（不掷属性、不凝固理性，走查库页用，玩家介入 E-7c） */
	void EquipmentGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Equipment.Give <装备 Id> [文明]（普通品级，进首都库）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FEquipmentDef* Def = XWEquipment::Find(FName(*Args[0]));
		if (!Def) { XW_DEV_LOG(TEXT("⚠️ 没有这件装备：%s（Id 见 Equipment.csv）"), *Args[0]); return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(ParseCiv(World, Args, 1));
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("⚠️ 这个文明没有首都")); return; }
		FItemInstance Item;
		Item.DefId = Def->Id;
		Item.Tier = 0;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Item.EquipmentBonus[A] = Def->Bonus[A] * World.EquipmentParams.TierMultiplier[0]; }
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("首都库多了一件「%s」"), *XWItems::Describe(World, H));
	}

	void StockAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Stock.Add <资源> <份> [文明]（战略资源或奇珍）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FResourceDefinition* R = ParseResource(Args[0]);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 2));
		if (!R || !Civ) { return; }
		Civ->ResourceStockpile.FindOrAdd(R->Name) += FCString::Atof(*Args[1]);
		XW_DEV_LOG(TEXT("%s %s 存量 %.0f"), *Civ->Name, *R->DisplayName, Civ->GetStockpile(R->Name));
	}

	// --- XW.Attack / Attack.Targets / Execute / Rescue（ER-6-11d d1-f）--------------

	void AttackCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Attack <人> <普攻格 | -> [术式目标格…]（- = 只放主动术式）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireTurn(World, Who)) { return; }
		XWCombat::FActOrder Order;
		if (Args[1] != TEXT("-")) { Order.AttackTile = FCString::Atoi(*Args[1]); }
		for (int32 I = 2; I < Args.Num(); ++I) { Order.SkillTiles.Add(FCString::Atoi(*Args[I])); }
		XWCombat::FActReport Report;
		const EAttackResult Result = XWCombat::Act(World, Who, Order, &Report);
		auto SkillNames = [](const TArray<FName>& Ids)
		{
			FString Out;
			for (FName Id : Ids) { const FNeutralSkillDef* D = XWNeutralSkills::Find(Id); Out += (Out.IsEmpty() ? TEXT("") : TEXT("、")) + (D ? D->Name : Id.ToString()); }
			return Out;
		};
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		FString Detail;
		if (Report.Fired.Num() > 0) { Detail += TEXT("｜发动 ") + SkillNames(Report.Fired); }
		if (Report.Prepared.Num() > 0) { Detail += TEXT("｜准备 ") + SkillNames(Report.Prepared); }
		if (Target) { Detail += FString::Printf(TEXT("｜普攻「%s」%.1f，剩神性 %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT("，打倒了") : TEXT("")); }
		if (Report.CoveredBy.IsSet()) { Detail += TEXT("（援护挡下）"); }
		if (Report.CounterDamage > 0.0f) { Detail += FString::Printf(TEXT("｜挨反击 %.1f"), Report.CounterDamage); }
		for (const FString& Note : World.MonsterDeathNotes) { Detail += TEXT("｜") + Note; }   // 打死怪物与掉落（d4-b）
		if (const FCity* Taken = World.GetCities().Find(Report.Captured)) { Detail += FString::Printf(TEXT("｜城防打空，占领了「%s」（这回合可以 XW.City.Raze 摧毁）"), *Taken->Name); }
		XW_DEV_LOG(TEXT("「%s」出手：%s%s"), *Args[0], XWCombat::GetAttackResultName(Result), *Detail);
		Mode->RefreshViewForDev();
	}

	void AttackTargets(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Attack.Targets <人>（列射程内外的敌人）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		if (!Me) { return; }
		if (!Me->IsOnMap()) { XW_DEV_LOG(TEXT("「%s」不在地图上（城里的人不出手）"), *Me->Name); return; }
		const int32 Range = XWEquip::GetWeaponRange(World, Who);
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Disk;
		Grid.GetSpiral(Me->TileIndex, Range + 3, Disk);
		XW_DEV_LOG(TEXT("「%s」在第 %d 格，射程 %d，本回合攻击 %d 次："), *Me->Name, Me->TileIndex, Range, Me->AttacksLeft);
		int32 Shown = 0;
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Who || !XWCombat::AreHostile(World, *Me, *P)) { continue; }
				const int32 D = Grid.GetDistance(Me->TileIndex, T);
				const TCHAR* Why = !P->IsStanding() ? TEXT("倒下了（同一格才能处决）")
					: D > Range ? TEXT("超出射程")
					: (Range <= 1 && FMath::Abs(World.GetMap().GetTerrace(T).Tier - World.GetMap().GetTerrace(Me->TileIndex).Tier) >= 2) ? TEXT("断崖，近战打不到")
					: TEXT("能打");
				XW_DEV_LOG(TEXT("  第 %d 格「%s」距离 %d：%s"), T, *P->Name, D, Why);
				++Shown;
			}
		}
		// 敌城（d3-a）：打市中心格 = 打承受守军
		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);
		for (FCityHandle C : AllCities)
		{
			const FCity* City = World.GetCities().Find(C);
			if (!City || !XWCityDefense::IsHostileTo(World, Who, C)) { continue; }
			const int32 D = Grid.GetDistance(Me->TileIndex, City->CenterTile);
			if (D > Range + 3) { continue; }
			const FPerson* Def = World.GetEntities().FindPerson(XWCityDefense::GetDefender(World, C));
			XW_DEV_LOG(TEXT("  第 %d 格 城「%s」距离 %d：%s｜城墙减伤 %.0f%%，你能忽视 %.0f%%"), City->CenterTile, *City->Name, D,
				!Def ? TEXT("城防已空") : D > XWCombat::GetAttackRange(World, Who) ? *FString::Printf(TEXT("超出射程（守军「%s」）"), *Def->Name) : *FString::Printf(TEXT("能打（守军「%s」神性 %.1f）"), *Def->Name, Def->GetHeldDivinity()),
				XWCityDefense::GetWallReduction(World, C) * 100.0f, XWCityDefense::GetSiegeIgnore(World, Who) * 100.0f);
			++Shown;
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  附近没有敌人")); }
	}

	void ExecuteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Execute <人> <倒下的人>（要站在同一格）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !RequireTurn(World, Who)) { return; }
		XW_DEV_LOG(TEXT("「%s」处决「%s」：%s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(XWCombat::ExecuteFallen(World, Who, Fallen)));
		Mode->RefreshViewForDev();
	}

	void RescueCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Rescue <人> <倒下的人>（要站在同一格）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !RequireTurn(World, Who)) { return; }
		FCityHandle To;
		const EFallenActionResult Result = XWCombat::RescueFallen(World, Who, Fallen, &To);
		const FCity* City = World.GetCities().Find(To);
		XW_DEV_LOG(TEXT("「%s」救「%s」：%s%s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(Result),
			City ? *FString::Printf(TEXT("——送回「%s」"), *City->Name) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Raze（ER-6-11d d3-d）------------------------------------------------

	void CityRaze(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Raze <城>（只有占下的那一回合、首都不能）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("摧毁：%s"), XWCityDefense::GetRazeResultName(XWCityDefense::Raze(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Attack（ER-6-11d d3-b）----------------------------------------------

	void CityAttack(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.City.Attack <城> <格> [术式目标格…]（城的出手守军从市中心出手；要有城墙，每回合一次）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FPersonHandle Shooter = XWCityDefense::GetShooter(World, CityHandle);
		if (!Shooter.IsSet()) { XW_DEV_LOG(TEXT("城「%s」没有出手守军（城防已空）"), *City->Name); return; }
		if (!RequireTurn(World, Shooter)) { return; }
		XWCombat::FActOrder Order;
		Order.AsCity = CityHandle;
		Order.AttackTile = FCString::Atoi(*Args[1]);
		for (int32 I = 2; I < Args.Num(); ++I) { Order.SkillTiles.Add(FCString::Atoi(*Args[I])); }
		XWCombat::FActReport Report;
		const EAttackResult Result = XWCombat::Act(World, Shooter, Order, &Report);
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		XW_DEV_LOG(TEXT("城「%s」（出手守军「%s」）出手：%s%s"), *City->Name, *World.GetEntities().FindPerson(Shooter)->Name, XWCombat::GetAttackResultName(Result),
			Target ? *FString::Printf(TEXT("｜打「%s」%.1f，剩神性 %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT("，打倒了") : TEXT("")) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.Battle.Zones / Pass（ER-6-11d d2-a）--------------------------------------

	void BattleZones(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		if (World.BattleZones.Num() == 0) { XW_DEV_LOG(TEXT("没有战斗区域（没有交战中的人）")); return; }

		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
		{
			const FBattleZone& Zone = World.BattleZones[Z];
			const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
			XW_DEV_LOG(TEXT("区域 %d｜%d 人｜%s"), Z, Zone.Order.Num(),
				Now ? *FString::Printf(TEXT("现在轮到「%s」"), *Now->Name) : TEXT("这一轮走完了"));
			for (int32 I = 0; I < Zone.Order.Num(); ++I)
			{
				const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
				if (!P) { XW_DEV_LOG(TEXT("  %d. （已不在）"), I + 1); continue; }
				float Total = 0.0f;
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Total += P->GetEffectiveAttribute((EAttribute)A); }
				const TCHAR* State = I < Zone.Cursor ? TEXT("已行动") : I == Zone.Cursor ? TEXT("▶ 正轮到") : TEXT("等待");
				if (const FCity* City = World.GetCities().Find(Zone.CityAt(I)))
				{
					XW_DEV_LOG(TEXT("  %d. 城「%s」（出手守军「%s」）｜市中心第 %d 格｜敏捷 %.1f｜%s"), I + 1, *City->Name, *P->Name, City->CenterTile,
						P->GetEffectiveAttribute(EAttribute::Agility), State);
					continue;
				}
				XW_DEV_LOG(TEXT("  %d. #%d %s%s｜第 %d 格｜敏捷 %.1f｜%s｜四维和 %.1f｜神性 %.1f%s｜%s"), I + 1, People.IndexOfByKey(Zone.Order[I]),
					*P->Name, P->bRogue ? TEXT("（失控）") : TEXT(""), P->TileIndex, P->GetEffectiveAttribute(EAttribute::Agility),
					GetSequenceRankName(P->Rank), Total, P->GetHeldDivinity(), P->IsIncapacitated() ? TEXT("（倒下）") : TEXT(""), State);
			}
		}
	}

	void BattlePass(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Battle.Pass <人 | 城名>（正轮到的人或城空过）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		{
			// 城名（d3-b）
			TArray<FCityHandle> AllCities;
			World.GetCities().GetAllCities(AllCities);
			for (FCityHandle C : AllCities)
			{
				const FCity* City = World.GetCities().Find(C);
				if (City && City->Name == Args[0])
				{
					XW_DEV_LOG(TEXT("城「%s」空过：%s"), *City->Name, XWBattle::PassCity(World, C) ? TEXT("可以") : TEXT("没轮到它"));
					Mode->RefreshViewForDev();
					return;
				}
			}
		}
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		if (XWBattle::FindZoneOf(World, Who) == INDEX_NONE) { XW_DEV_LOG(TEXT("「%s」不在交战中，不用空过"), *Args[0]); return; }
		if (!RequireTurn(World, Who)) { return; }
		XWBattle::Pass(World, Who);
		const int32 Z = XWBattle::FindZoneOf(World, Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
		XW_DEV_LOG(TEXT("「%s」空过｜%s"), *Args[0], Now ? *FString::Printf(TEXT("现在轮到「%s」"), *Now->Name) : TEXT("这个区域这一轮走完了"));
		Mode->RefreshViewForDev();
	}

	// --- XW.Rogue.Spawn（ER-6-11d d1-g）---------------------------------------------

	void RogueSpawn(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Rogue.Spawn <城>（不看安宁度档位与几率，直接让这座城生一个失控者）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		const FPersonHandle Who = XWSerenity::SpawnRogue(World, CityHandle);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { XW_DEV_LOG(TEXT("没生出来（城里只剩一个人、没有能失控的人，或领地里没有空地）")); return; }
		EAppeasementTier Tier;
		const int32 Cost = XWCombat::GetRogueRescueCost(P->Rank, Tier);
		XW_DEV_LOG(TEXT("「%s」失控了，现在第 %d 格，神性 %.1f｜%s｜打倒后救回要 %d 件%s及以上的安抚物"), *P->Name, P->TileIndex,
			P->GetHeldDivinity(), GetSequenceRankName(P->Rank), Cost, GetAppeasementTierName(Tier));
		Mode->RefreshViewForDev();
	}

	// --- XW.Creed.List / Choose（ER-6-11f a）--------------------------------------------

	void CreedList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const FName Pathway = XWCreeds::GetPathwayOf(World, CivHandle);
		XW_DEV_LOG(TEXT("「%s」的信条树（%s）｜国库信仰 %.0f"), *Civ->Name, Pathway.IsNone() ? TEXT("没有主神") : *Pathway.ToString(), Civ->GetTreasury(EYieldType::Faith));
		for (int32 Layer = 1; Layer <= XWCreeds::LayerCount; ++Layer)
		{
			ECreedResult Why = ECreedResult::Ok;
			const bool bOpen = XWCreeds::IsLayerUnlocked(World, CivHandle, Layer, &Why);
			const FCreedDef* Chosen = XWCreeds::GetChosen(World, CivHandle, Layer);
			FString Options;
			for (const FCreedDef& D : XWCreeds::GetAll())
			{
				if (D.Pathway != Pathway || D.Layer != Layer) { continue; }
				Options += FString::Printf(TEXT("  [%s] %s（%s）—— %s"), GetCreedDirectionName(D.Direction), *D.Name, *D.Id.ToString(), *D.Description);
			}
			XW_DEV_LOG(TEXT("  层 %d｜%s｜%s%s"), Layer, bOpen ? TEXT("已解锁") : GetCreedResultName(Why),
				Chosen ? *FString::Printf(TEXT("已选「%s」"), *Chosen->Name) : TEXT("未选"), Options.IsEmpty() ? TEXT("｜（还没有内容）") : *Options);
		}
	}

	void CreedChoose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Creed.Choose <文明> <信条 Id 或名字>（选定不能换）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		if (!CivHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("选信条：%s"), GetCreedResultName(XWCreeds::Choose(World, CivHandle, FName(*Args[1]))));
		Mode->RefreshViewForDev();
	}

	// --- XW.Preach（ER-6-11e b）------------------------------------------------------

	void PreachCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Preach <人> <城>（站在别的文明的城周围一格；%d 回合，期间移动、出手、进入战斗都打断）"), 3); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FCityHandle CityHandle = ParseCity(World, Args, 1);
		if (!CityHandle.IsSet()) { return; }
		const EPreachResult Result = XWMissionary::Start(World, Who, CityHandle);
		XW_DEV_LOG(TEXT("传教：%s｜布道 %.1f，要 %d 回合"), GetPreachResultName(Result), XWMissionary::GetPreach(World, Who), World.FaithParams.MissionTurns);
		Mode->RefreshViewForDev();
	}

	// --- XW.Promote（ER-6-11g a）------------------------------------------------------

	void PromoteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 4)
		{
			XW_DEV_LOG(TEXT("用法：XW.Promote <人> <城> <神赐术式> <#安抚物…>（本文明有祭坛的城：市民或站在祭坛那一格；神赐术式写名字或 Id，XW.GodSkills 看可选的；安抚物写 XW.Vault 里的 #序号，种类看途径配方）"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FCityHandle CityHandle = ParseCity(World, Args, 1);
		if (!CityHandle.IsSet()) { return; }
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		TArray<FItemHandle> Vault;
		VaultOf(World, Person->Civilization, Vault);
		const FNeutralSkillDef* GodSkill = XWSignatureSkills::FindGodSkill(FName(*Args[2]));
		if (!GodSkill) { for (const FSignatureSkillDef& D : XWSignatureSkills::GetAll()) { if (D.Name == Args[2]) { GodSkill = XWSignatureSkills::FindGodSkill(D.Id); if (GodSkill) { break; } } } }   // 开发命令也认名字（T-2 再定）
		if (!GodSkill) { XW_DEV_LOG(TEXT("⚠️ 不认识神赐术式「%s」（XW.GodSkills <人> 看可选的）"), *Args[2]); return; }
		TArray<FItemHandle> Pieces;
		for (int32 i = 3; i < Args.Num(); ++i)
		{
			const int32 N = Args[i].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[i].Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("⚠️ 首都库没有 %s（用 XW.Vault 看序号）"), *Args[i]); return; }
			Pieces.Add(Vault[N]);
		}
		float Raw[(int32)EAttribute::Num];
		XWSequence::GetPromotionBonus(World, Who, Pieces, Raw);
		const float Chance = XWSequence::GetPromotionChance(World, Who, Pieces);
		const EBreakthroughResult Result = XWSequence::Promote(World, Who, CityHandle, GodSkill->Id, Pieces);
		if (Result != EBreakthroughResult::Ok)
		{
			XW_DEV_LOG(TEXT("晋升：%s%s"), GetBreakthroughResultName(Result),
				Result == EBreakthroughResult::PromotionFailed ? *FString::Printf(TEXT("（成功率 %.1f%%，神性剩 %.0f）"), Chance * 100.0f, World.GetEntities().FindPerson(Who)->GetHeldDivinity()) : TEXT(""));
			if (Result == EBreakthroughResult::PromotionFailed) { Mode->RefreshViewForDev(); }
			return;
		}
		Person = World.GetEntities().FindPerson(Who);
		FString Gains;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (Raw[A] > 0.0f) { Gains += FString::Printf(TEXT(" %s+%.1f"), GetAttributeName((EAttribute)A), Raw[A] * Person->Attributes.GetGrowth((EAttribute)A)); }
		}
		XW_DEV_LOG(TEXT("晋升：%s 成为%s（成功率 %.1f%%）｜%s｜神性 %.0f，理性容量 %.0f｜槽 1：%s（投射 %.0f%%）"), *Person->Name, GetSequenceRankName(Person->Rank),
			Chance * 100.0f, *Gains, Person->GetHeldDivinity(), Person->ReasonCapacity, *GodSkill->Name, XWSkillSlots::GetProjection(World, Who, GodSkill->Id) * 100.0f);
		Mode->RefreshViewForDev();
	}

	// --- XW.GodSkills（ER-6-11g c1）------------------------------------------------------

	// --- XW.Landmark.*（神迹闯关，远古收尾盘点 R2）-------------------------------------

	/** 神迹写 Id（NW.LoneEye）或中文名 */
	FName ParseLandmark(const FString& Arg)
	{
		if (XWLandmarks::Find(FName(*Arg))) { return FName(*Arg); }
		for (const FLandmarkDef& D : XWLandmarks::GetAll()) { if (D.DisplayName == Arg) { return D.Id; } }
		return NAME_None;
	}

	void LandmarkTrialCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Landmark.Trial <神迹（Id 或名字）> <人…>（同一文明 1~3 人，站在神迹格上或挨着；一次闯一关）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FName Landmark = ParseLandmark(Args[0]);
		if (Landmark.IsNone()) { XW_DEV_LOG(TEXT("⚠️ 不认识神迹「%s」（XW.Landmark.List 看）"), *Args[0]); return; }
		TArray<FPersonHandle> Team;
		for (int32 i = 1; i < Args.Num(); ++i)
		{
			const FPersonHandle Who = ParsePerson(World, Args, i);
			if (!Who.IsSet()) { return; }
			Team.Add(Who);
		}
		const FLandmarkTrialOutcome Out = XWLandmarkTrials::Attempt(World, Team, Landmark);
		if (Out.Result != ELandmarkTrialResult::Ok) { XW_DEV_LOG(TEXT("闯关：%s"), GetLandmarkTrialResultName(Out.Result)); return; }
		XW_DEV_LOG(TEXT("闯关：%d 档第 %d / %d 关，判%s，成功率 %.0f%% —— %s"), Out.Tier, Out.Stage + 1, Out.StageCount,
			GetAttributeName(Out.Attribute), Out.Chance * 100.0f, Out.bPassed ? (Out.bCleared ? TEXT("通关（奖励见日志）") : TEXT("过了")) : TEXT("没过，每人掉神性进伤兵池"));
		Mode->RefreshViewForDev();
	}

	void LandmarkListCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("这张图的神迹 %d 个（档 / 关数；各文明进度）："), World.GetGenResult().Landmarks.Num());
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
			const int32 Tier = XWLandmarkTrials::GetTier(Inst.DefId);
			FString Progress;
			World.GetEntities().ForEachCivilization([&](FCivilizationHandle H, const FCivilization& Civ)
			{
				const int32 N = XWLandmarkTrials::GetProgress(World, H, Inst.DefId);
				if (N > 0) { Progress += FString::Printf(TEXT(" %s %d/%d"), *Civ.Name, N, Tier + 1); }
			});
			if (const FCivilizationHandle* By = World.LandmarkClaims.Find(Inst.DefId))   // 先通关的拿走（B-c）
			{
				const FCivilization* Winner = World.GetEntities().FindCivilization(*By);
				Progress += FString::Printf(TEXT(" · 已被「%s」拿走、关闭"), Winner ? *Winner->Name : TEXT("已亡的文明"));
			}
			const FHexOffset At = Inst.Tiles.Num() > 0 ? World.GetGrid().ToOffset(Inst.Tiles[0]) : FHexOffset();
			XW_DEV_LOG(TEXT("  %s「%s」%s · %d 档 %d 关 · 格 (%d, %d)%s"), *Inst.DefId.ToString(), Def ? *Def->DisplayName : TEXT("?"),
				Def ? GetLandmarkClassName(Def->Class) : TEXT("?"), Tier, Tier + 1, At.Col, At.Row, *Progress);
		}
	}

	// --- XW.Diplo.Show（外交 w1）----------------------------------------------------

	void DiploShowCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<TPair<FCivilizationHandle, FString>> Civs;
		World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization& C) { Civs.Add({ H, C.Name }); });
		XW_DEV_LOG(TEXT("各文明之间的关系（没列的都是和平）："));
		int32 Shown = 0;
		for (int32 i = 0; i < Civs.Num(); ++i)
		{
			for (int32 j = i + 1; j < Civs.Num(); ++j)
			{
				const EDiplomaticState State = XWDiplomacy::GetState(World, Civs[i].Key, Civs[j].Key);
				if (State == EDiplomaticState::Peace) { continue; }
				const FDiplomaticTie* A = XWDiplomacy::FindTie(World.GetEntities(), Civs[i].Key, Civs[j].Key);
				const FDiplomaticTie* B = XWDiplomacy::FindTie(World.GetEntities(), Civs[j].Key, Civs[i].Key);
				FString Extra = FString::Printf(TEXT("（第 %d 回合起）"), A->SinceTurn);
				if (A->TruceUntil != INDEX_NONE) { Extra += FString::Printf(TEXT("，停战到第 %d 回合"), A->TruceUntil); }
				if (State == EDiplomaticState::War) { Extra += FString::Printf(TEXT("，%s%s宣的战"), A->bSurprise ? TEXT("突袭，") : A->bHolyWar ? TEXT("圣战，") : TEXT(""), A->bDeclaredByUs ? *Civs[i].Value : *Civs[j].Value); }
				if (A->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT("，「%s」第 %d 回合提议议和"), *Civs[i].Value, A->PeaceOfferTurn); }
				if (B->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT("，「%s」第 %d 回合提议议和"), *Civs[j].Value, B->PeaceOfferTurn); }
				XW_DEV_LOG(TEXT("  「%s」—「%s」：%s%s"), *Civs[i].Value, *Civs[j].Value, GetDiplomaticStateName(State), *Extra);
				++Shown;
			}
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  （全部和平）")); }
		for (const TPair<FCivilizationHandle, FString>& C : Civs)
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(C.Key);
			if (Civ && Civ->WarWeariness > 0.0f) { XW_DEV_LOG(TEXT("  「%s」厌战 %.2f（每城每回合忠诚度 %.2f）"), *C.Value, Civ->WarWeariness, XWDiplomacy::GetWearinessLoyalty(World, C.Key)); }
			for (const TPair<FCivilizationHandle, FString>& O : Civs)
			{
				const float F = XWDiplomacy::GetFaithFriction(World.GetEntities(), C.Key, O.Key);
				if (F >= 0.01f) { XW_DEV_LOG(TEXT("  「%s」对「%s」信仰摩擦 %.2f（%.0f 戒备 · %.0f 可圣战）"), *C.Value, *O.Value, F, World.DiplomacyParams.FrictionGuardLine, World.DiplomacyParams.FrictionHolyWarLine); }
			}
		}
		XW_DEV_LOG(TEXT("关系值（甲对乙的看法；只列不为 0 的项）："));
		for (const TPair<FCivilizationHandle, FString>& C : Civs)
		{
			for (const TPair<FCivilizationHandle, FString>& O : Civs)
			{
				if (C.Key == O.Key) { continue; }
				const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(World, C.Key, O.Key);
				FString Items;
				for (int32 I = 0; I < (int32)EOpinionSource::Num; ++I)
				{
					if (FMath::Abs(B.Contributions[I]) >= 0.01f) { Items += FString::Printf(TEXT(" %s %+.1f"), GetOpinionSourceName((EOpinionSource)I), B.Contributions[I]); }
				}
				const FCivilization* Civ = World.GetEntities().FindCivilization(C.Key);
				const bool bDelegation = Civ && Civ->DelegationsSent.Contains(O.Key);
				XW_DEV_LOG(TEXT("  「%s」→「%s」%+.1f（%s）%s%s｜情报 %s"), *C.Value, *O.Value, B.Total, XWDiplomacy::GetOpinionLevelName(World, B.Total), *Items,
					bDelegation ? TEXT("｜已派代表团") : TEXT(""), GetIntelLayerName(XWDiplomacy::GetIntelLevel(World, C.Key, O.Key)));
				if (const FDealOffer* Offer = Civ ? Civ->DealOffers.Find(O.Key) : nullptr)
				{
					XW_DEV_LOG(TEXT("    挂着%s：给 %d 项、要 %d 项（第 %d 回合提的）"), Offer->bDemand ? TEXT("索要") : TEXT("交易"), Offer->Gives.Num(), Offer->Wants.Num(), Offer->Turn);
				}
				for (const FDealAgreement& Ag : Civ ? Civ->Agreements : TArray<FDealAgreement>())
				{
					if (Ag.Receiver == O.Key) { XW_DEV_LOG(TEXT("    协议：%s %.0f，到第 %d 回合"), GetDealItemKindName((EDealItemKind)Ag.Kind), Ag.Amount, Ag.UntilTurn); }
				}
			}
		}
	}

	/** 交易清单一项：金币=20 · 每回合金币=3 · 资源=Iron:2 · 物品=#n（给出方首都库序号） · 图纸=Skill.Id · 城=<城序号>[:留的人,…] · 承诺不传教 */
	bool ParseDealItem(const FXWWorld& World, FCivilizationHandle Giver, const FString& Text, FDealItem& Out)
	{
		FString Key = Text, Value;
		Text.Split(TEXT("="), &Key, &Value);
		if (Key == TEXT("承诺不传教")) { Out.Kind = (uint8)EDealItemKind::NoPreachPromise; return true; }
		if (Key == TEXT("开放边界")) { Out.Kind = (uint8)EDealItemKind::OpenBorders; return true; }
		if (Key == TEXT("金币") || Key == TEXT("每回合金币"))
		{
			Out.Kind = (uint8)(Key == TEXT("金币") ? EDealItemKind::Gold : EDealItemKind::GoldPerTurn);
			Out.Amount = FCString::Atof(*Value);
			return true;
		}
		if (Key == TEXT("资源"))
		{
			FString Id, Amount;
			if (!Value.Split(TEXT(":"), &Id, &Amount)) { return false; }
			Out.Kind = (uint8)EDealItemKind::Resource;
			Out.Id = FName(*Id);
			Out.Amount = FCString::Atof(*Amount);
			return true;
		}
		if (Key == TEXT("图纸")) { Out.Kind = (uint8)EDealItemKind::Blueprint; Out.Id = FName(*Value); return true; }
		if (Key == TEXT("物品"))
		{
			TArray<FItemHandle> Vault;
			VaultOf(World, Giver, Vault);
			const int32 N = Value.StartsWith(TEXT("#")) ? FCString::Atoi(*Value.Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { return false; }
			Out.Kind = (uint8)EDealItemKind::Item;
			Out.Item = Vault[N];
			return true;
		}
		if (Key == TEXT("城"))
		{
			FString CityText = Value, StayText;
			Value.Split(TEXT(":"), &CityText, &StayText);
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			const int32 N = FCString::Atoi(*CityText);
			if (!CityText.IsNumeric() || !Cities.IsValidIndex(N)) { return false; }
			Out.Kind = (uint8)EDealItemKind::City;
			Out.City = Cities[N];
			TArray<FString> Names;
			StayText.ParseIntoArray(Names, TEXT(","));
			for (int32 I = 0; I < Names.Num(); ++I)
			{
				const FPersonHandle P = ParsePerson(World, Names, I);
				if (!P.IsSet()) { return false; }
				Out.Stay.Add(P);
			}
			return true;
		}
		return false;
	}

	void DealCmdImpl(const TArray<FString>& Args, bool bFairerOnly);
	void DealCmd(const TArray<FString>& Args) { DealCmdImpl(Args, false); }
	void FairerCmd(const TArray<FString>& Args) { DealCmdImpl(Args, true); }

	/** 提交易（玩家的犹格文明提给 AI 时当场按估价答，E-4a）；bFairerOnly = 不提，只看估价和「让这一交易更公平」的还价 */
	void DealCmdImpl(const TArray<FString>& Args, bool bFairerOnly)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 3)
		{
			XW_DEV_LOG(TEXT("用法：XW.Diplo.Deal <文明> <对方文明> [索要] 给 <项…> 要 <项…>"));
			XW_DEV_LOG(TEXT("  项：金币=20 · 每回合金币=3 · 资源=Iron:2 · 物品=#n（给出方首都库序号，XW.Vault 看）· 图纸=Skill.200097 · 城=<城序号>[:留的人,…] · 承诺不传教 · 开放边界"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = ParseCiv(World, Args, 0);
		const FCivilizationHandle Target = ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Target.IsSet()) { return; }
		TArray<FDealItem> Gives, Wants;
		TArray<FDealItem>* Side = &Gives;
		bool bDemand = false;
		for (int32 I = 2; I < Args.Num(); ++I)
		{
			if (Args[I] == TEXT("索要")) { bDemand = true; Side = &Wants; continue; }
			if (Args[I] == TEXT("给")) { Side = &Gives; continue; }
			if (Args[I] == TEXT("要")) { Side = &Wants; continue; }
			FDealItem Item;
			if (!ParseDealItem(World, Side == &Gives ? By : Target, Args[I], Item)) { XW_DEV_LOG(TEXT("⚠️ 看不懂「%s」"), *Args[I]); return; }
			Side->Add(MoveTemp(Item));
		}
		if (bFairerOnly)
		{
			const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Target, By, Gives, Wants, bDemand);
			XW_DEV_LOG(TEXT("对方估价：%s\n  %s"), *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
			TArray<FDealItem> G2, W2;
			FString Why;
			const bool bOk = XWDiplomacy::MakeFairer(World, Target, By, Gives, Wants, bDemand, G2, W2, Why);
			TArray<FString> GN, WN;
			for (const FDealItem& D : G2) { GN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			for (const FDealItem& D : W2) { WN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			XW_DEV_LOG(TEXT("让这一交易更公平：%s｜%s\n  给：%s\n  要：%s"), bOk ? TEXT("有还价") : TEXT("凑不出"), *Why, *FString::Join(GN, TEXT("、")), *FString::Join(WN, TEXT("、")));
			return;
		}
		const EDealResult Proposed = XWDiplomacy::ProposeDeal(World, By, Target, Gives, Wants, bDemand);
		XW_DEV_LOG(TEXT("%s：%s"), bDemand ? TEXT("索要") : TEXT("提交易"), GetDealResultName(Proposed));
		if (Proposed == EDealResult::Ok && World.IsPlayerControlled(By) && !World.IsPlayerControlled(Target))   // 玩家提的当场答（E-4a）
		{
			FDealValuation V;
			const FCommandResult R = XWRules::AnswerDealNow(World, Target, By, V);
			XW_DEV_LOG(TEXT("对方当场答：%s（%s）\n  %s"), *R.Text, *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
		}
	}

	void DealAnswerCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 3 || (Args[2] != TEXT("同意") && Args[2] != TEXT("拒绝"))) { XW_DEV_LOG(TEXT("用法：XW.Diplo.DealAnswer <文明> <提议方文明> <同意 | 拒绝>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = ParseCiv(World, Args, 0);
		const FCivilizationHandle Proposer = ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Proposer.IsSet()) { return; }
		XW_DEV_LOG(TEXT("答复交易：%s"), GetDealResultName(XWDiplomacy::AnswerDeal(World, By, Proposer, Args[2] == TEXT("同意"))));
	}

	// --- XW.Cmd / XW.Cmd.Log（AI 第 a 步：指令层）------------------------------

	void CmdCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("用法：XW.Cmd {\"Verb\":\"移动\",\"Issuer\":\"人名或 下标.代数\",\"Tile\":[列,行]}（字段见规格 14-AI与指令）"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FString Json = FString::Join(Args, TEXT(" "));
		FXWCommand Command;
		FString Error;
		if (!XWCommand::FromJson(World, Json, Command, Error)) { XW_DEV_LOG(TEXT("⚠️ %s"), *Error); return; }
		Command.Source = ECommandSource::Dev;
		const FCommandResult Result = XWCommand::Issue(World, Command);
		XW_DEV_LOG(TEXT("「%s」：%s（%s）"), GetCommandVerbName(Command.Verb), *Result.Code, *Result.Text);
	}

	void ObsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("用法：XW.Obs <人>（打印他这回合的局面 JSON；AI 观察层）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObservePerson(World, Who), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void ObsCityCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("用法：XW.Obs.City <城>（打印这座城这回合的局面 JSON；城主看的）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObserveCity(World, City), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void ObsCivCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("用法：XW.Obs.Civ <文明>（打印这个文明这回合的局面 JSON；王看的）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = ParseCiv(World, Args, 0);
		if (!Civ.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObserveCivilization(World, Civ), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void RulesStatsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		TArray<FString> Lines;
		XWRules::DescribeStats(*Mode->GetSimWorldForDev(), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 打印规则兜底的行为树（AI g3a）：不带参数打全部，带名字（普通人…）只打那一棵；不需要正在跑的一局 */
	void AITreeCmd(const TArray<FString>& Args)
	{
		bool bAny = false;
		for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K)
		{
			const EAITreeKind Kind = (EAITreeKind)K;
			if (Args.Num() > 0 && Args[0] != GetAITreeKindId(Kind)) { continue; }
			bAny = true;
			TArray<FString> Lines;
			XWAITree::Describe(Kind, Lines);
			for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
		}
		if (!bAny) { XW_DEV_LOG(TEXT("没有叫「%s」的树"), *Args[0]); }
	}

	void CmdLogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 N = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 10;
		const TArray<FCommandLogEntry>& Log = World.CommandLog;
		XW_DEV_LOG(TEXT("指令日志共 %d 条，最近 %d 条："), Log.Num(), FMath::Min(N, Log.Num()));
		for (int32 I = FMath::Max(0, Log.Num() - N); I < Log.Num(); ++I)
		{
			const FCommandLogEntry& E = Log[I];
			XW_DEV_LOG(TEXT("  第 %d 回合 #%d「%s」（%s · %s）%s：%s %s"), E.Turn, E.Seq, *E.IssuerName, GetCommandRoleName(E.Role), GetCommandSourceName(E.Source),
				GetCommandVerbName(E.Verb), *E.Result.Code, E.Result.bOk ? TEXT("") : *E.Result.Text);
		}
	}

	void DiploOrderCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		EDiploOrder Order = EDiploOrder::Num;
		if (Args.Num() < 3 || !XWData::FindEnumByName(Args[2], &GetDiploOrderId, Order))
		{
			XW_DEV_LOG(TEXT("Usage: XW.Diplo.Order <civ> <other civ> <Guard | LiftGuard | FormalWar | SurpriseWar | HolyWar | ProposePeace | AcceptPeace | RejectPeace | SendDelegation> (for Accept / Reject the other civ is the proposer)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = ParseCiv(World, Args, 0);
		const FCivilizationHandle Target = ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Target.IsSet()) { return; }
		const EDiploOrderResult Result = XWDiplomacy::Issue(World, By, Target, Order);
		XW_DEV_LOG(TEXT("%s：%s，现在是「%s」"), GetDiploOrderName(Order), GetDiploOrderResultName(Result), GetDiplomaticStateName(XWDiplomacy::GetState(World, By, Target)));
	}

	void GodSkillsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.GodSkills <人>（列出他途径的神赐术式：兵种、几率、接没接线）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FName Pathway = World.GetPathwayOf(Who);
		TArray<const FNeutralSkillDef*> Skills;
		XWSignatureSkills::GetGodSkills(Pathway, Skills);
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("「%s」（%s）的神赐术式 %d 条："), *Person->Name, *Pathway.ToString(), Skills.Num());
		for (const FNeutralSkillDef* S : Skills)
		{
			const FSkillEffectDef* FX = XWSkillEffects::Find(S->Id);
			const FString Wired = !FX ? FString(TEXT("没有效果")) : FX->Pending.IsEmpty() ? FString(TEXT("已接")) : FString::Printf(TEXT("效果在 %s 接"), *FX->Pending);
			XW_DEV_LOG(TEXT("  %s%s｜%s %s %s｜几率 %s｜%s｜%s"), Person->SkillSlots[0] == S->Id ? TEXT("★") : TEXT(""), *S->Name,
				GetSkillGradeName(S->Grade), GetSkillKindName(S->Kind), S->Weapons.Num() > 0 ? GetSkillWeaponName(S->Weapons[0]) : TEXT("?"),
				*S->Chance, *Wired, *S->Effect);
		}
	}

	// --- XW.City.Purge / Migrate（ER-6-11e d）------------------------------------------

	void CityPurge(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Purge <城>（信仰动荡中：杀光信新神的人，城不易主）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("杀光：%s"), GetUnrestOrderResultName(XWMissionary::Purge(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	void CityMigrate(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Migrate <城>（信仰动荡中：非凡者迁走，城易主）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("迁徙：%s"), GetUnrestOrderResultName(XWMissionary::Migrate(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Repair（ER-6-11d d4-c2）----------------------------------------------

	void CityRepair(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.City.Repair <城> <格>（把修复已破坏的改良排进这座城的生产队列）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		const ERepairResult Result = XWImprove::EnqueueRepair(World, CityHandle, FCString::Atoi(*Args[1]));
		XW_DEV_LOG(TEXT("修复第 %s 格：%s（要 %.0f 生产力）"), *Args[1], GetRepairResultName(Result), World.DistrictParams.ImprovementRepairCost);
		Mode->RefreshViewForDev();
	}

	// --- XW.Monster.Spawn / List（ER-6-11d d4-a）--------------------------------------

	void MonsterSpawn(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Monster.Spawn <种（名字或 Id）> <格>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FMonsterDef* Def = XWMonsters::Find(FName(*Args[0]));
		if (!Def) { for (const FMonsterDef& M : XWMonsters::GetAll()) { if (M.Name == Args[0]) { Def = &M; break; } } }   // 开发命令也认名字（T-2 再定）
		if (!Def)
		{
			FString Names;
			for (const FMonsterDef& D : XWMonsters::GetAll()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT("、")) + D.Name; }
			XW_DEV_LOG(TEXT("⚠️ 没有「%s」这种怪物（有：%s）"), *Args[0], *Names);
			return;
		}
		FPersonHandle Who;
		if (Args[1].StartsWith(TEXT("旁边:")))   // 生在这个人旁边的空格（D-6c 验收用）
		{
			const FString Name = Args[1].RightChop(3);
			FPersonHandle Near;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& Q) { if (!Near.IsSet() && Q.Name == Name && Q.IsOnMap()) { Near = H; } });
			const FPerson* NearP = World.GetEntities().FindPerson(Near);
			if (!NearP) { XW_DEV_LOG(TEXT("⚠️ 地图上没有「%s」"), *Name); return; }
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(NearP->TileIndex, Around);
			for (int32 T : Around) { if (!Who.IsSet()) { Who = XWMonsters::Spawn(World, Def->Id, T); } }
		}
		else { Who = XWMonsters::Spawn(World, Def->Id, FCString::Atoi(*Args[1])); }
		FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { XW_DEV_LOG(TEXT("没生出来（格不能站、被占，或是市中心）")); return; }
		if (Args.Num() >= 3 && Args[2] == TEXT("倒下")) { XWCombat::ApplyDamage(*P, 99999.0f, World.CombatParams); }   // 生出来就倒下（D-6c 验收用）
		const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Def->Skill);
		XW_DEV_LOG(TEXT("「%s」出现在第 %d 格｜%d 档 %s 距离 %d｜血 %.0f｜战法 %s"), *P->Name, P->TileIndex, Def->Tier,
			GetSkillWeaponName(Def->Weapon), Def->Range, P->GetHeldDivinity(), Skill ? *Skill->Name : TEXT("无"));
		Mode->RefreshViewForDev();
	}

	void MonsterList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		int32 Count = 0;
		const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsMonster()) { continue; }
			++Count;
			const bool bEngaged = P->LastEngagedTurn != INDEX_NONE && World.GetCurrentTurn() - P->LastEngagedTurn < Window;
			XW_DEV_LOG(TEXT("  「%s」第 %d 格｜血 %.1f / %.0f｜攻击 %d 次｜%s%s"), *P->Name, P->TileIndex, P->GetHeldDivinity(), P->MonsterMaxBlood,
				P->AttacksLeft, bEngaged ? TEXT("交战中") : TEXT("脱战"), P->IsIncapacitated() ? TEXT("｜倒下") : TEXT(""));
		}
		XW_DEV_LOG(TEXT("怪物 %d 只"), Count);
	}

	// --- XW.Specialist -----------------------------------------------------------

	void Specialist(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Specialist <城> <区域> [人]（不给人就挑一个还不是专家的市民）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		EDistrictType Type;
		if (!City || !ParseDistrictType(Args[1], Type)) { return; }

		const FDistrictHandle District = FindDistrictOf(World, CityHandle, Type);
		if (!District.IsSet()) { XW_DEV_LOG(TEXT("⚠️ %s 没有%s"), *City->Name, GetDistrictTypeName(Type)); return; }

		FPersonHandle Who;
		if (Args.Num() > 2)
		{
			Who = ParsePerson(World, Args, 2);
		}
		else
		{
			for (FPersonHandle Citizen : City->Citizens)
			{
				if (!World.GetDistricts().GetSpecialistDistrict(Citizen).IsSet()) { Who = Citizen; break; }
			}
		}
		if (!Who.IsSet()) { XW_DEV_LOG(TEXT("⚠️ 没有可派的市民")); return; }
		if (World.GetCities().GetCityOf(Who) != CityHandle) { XW_DEV_LOG(TEXT("⚠️ 这人不是 %s 的市民"), *City->Name); return; }

		const bool bOk = World.GetDistricts().AssignSpecialist(District, Who, World.GetEntities());
		if (bOk) { XWCityYields::UnassignCitizen(CityHandle, Who, World.GetCities()); }   // 当专家就不耕地（AI d4）
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("「%s」到%s当专家：%s（空槽还剩 %d）"), Person ? *Person->Name : TEXT("?"),
			GetDistrictTypeName(Type), bOk ? TEXT("成了") : TEXT("没成（槽满了？）"),
			World.GetDistricts().GetFreeSpecialistSlots(District));
	}

	// --- XW.Policy.Slot ----------------------------------------------------------

	void PolicySlot(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Policy.Slot <卡 Id> <槽序号> [文明]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 2));
		if (!Civ) { return; }

		// 走指令层（E-3a）：下令人是王；卡可以是政令，也可以是神令（Id 或名字）
		FXWCommand C;
		C.Verb = ECommandVerb::SlotPolicy;
		C.Issuer = XWDiplomacy::GetKing(World, ParseCiv(World, Args, 2));
		C.Source = ECommandSource::Dev;
		const FDecreeDef* Decree = XWDecrees::Find(FName(*Args[0]));
		C.Id = Decree ? Decree->Id : FName(*Args[0]);
		C.Slot = FCString::Atoi(*Args[1]);
		const FCommandResult R = XWCommand::Issue(World, C);
		XW_DEV_LOG(TEXT("%s 插卡「%s」到槽 %s：%s %s"), *Civ->Name, *Args[0], *Args[1], R.bOk ? TEXT("成了") : TEXT("没成"), *R.Text);
	}

	// --- XW.Person.List / Hurt / Place --------------------------------------------

	void PersonList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		if (!CivHandle.IsSet()) { return; }

		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (int32 Index = 0; Index < People.Num(); ++Index)
		{
			const FPerson* P = World.GetEntities().FindPerson(People[Index]);
			if (!P || P->Civilization != CivHandle) { continue; }
			const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(People[Index]));
			const FNeutralSkillDef* Slot1 = XWNeutralSkills::FindAny(P->SkillSlots[0]);
			FString Attrs;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
			{
				const float Base = P->Attributes.Get((EAttribute)A), Gear = P->EquipBonus[A];
				Attrs += Gear != 0.0f ? FString::Printf(TEXT("%s %.1f%+.1f "), GetAttributeName((EAttribute)A), Base, Gear)
					: FString::Printf(TEXT("%s %.1f "), GetAttributeName((EAttribute)A), Base);
			}
			FString Gear;
			for (int32 S = 0; S < FPerson::EquipSlotCount; ++S)
			{
				Gear += FString::Printf(TEXT("%s %s "), GetEquipSlotName((EEquipSlot)S),
					P->EquipSlots[S].IsSet() ? *XWItems::Describe(World, P->EquipSlots[S]) : TEXT("空"));
			}
			const int32 Turn = World.GetCurrentTurn();
			FString Fight = FString::Printf(TEXT("%s攻击 %d 次｜守信 %.0f 布道 %.1f"), P->bRogue ? TEXT("失控｜") : TEXT(""), P->AttacksLeft,
				XWMissionary::GetKeep(World, People[Index]), XWMissionary::GetPreach(World, People[Index]));   // 传教（ER-6-11e a）
			if (const FCity* Preaching = World.GetCities().Find(P->PreachCity))
			{
				Fight += FString::Printf(TEXT("｜对「%s」传教 %d/%d 回合%s"), *Preaching->Name, P->PreachTurns, XWMissionary::GetMissionTurns(World, People[Index]),
					P->bPreachPaused ? TEXT("（暂停，回城边重新下令接着算）") : TEXT(""));
			}
			if (P->IsIncapacitated() && P->DownedTurn != INDEX_NONE)
			{
				const int32 Left = World.CombatParams.DownedDeathTurns - (Turn - P->DownedTurn);
				Fight += Left > 0 ? FString::Printf(TEXT("｜倒下第 %d 回合，还能撑 %d 回合"), Turn - P->DownedTurn, Left)
					: FString::Printf(TEXT("｜倒下第 %d 回合，这回合结束就死"), Turn - P->DownedTurn);
			}
			else if (P->IsOnMap() && P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < World.CombatParams.DisengageTurns)
			{
				Fight += FString::Printf(TEXT("｜交战中（最后交手第 %d 回合）"), P->LastEngagedTurn);
			}
			// 身上的术式状态（d2-d）：标签（剩余回合）
			FString States;
			for (const FEffectInstance& E : World.Effects.GetAll())
			{
				if (E.Owner != People[Index] || E.Tags.Num() == 0) { continue; }
				const FString Tag = E.Tags[0].ToString();
				States += (States.IsEmpty() ? TEXT("") : TEXT("、")) + (E.Category == EEffectCategory::AttributeModifier ? FString::Printf(TEXT("%s%+.1f"), *Tag, E.Magnitude) : Tag)
					+ (E.RemainingRounds > 0 ? FString::Printf(TEXT("(%d)"), E.RemainingRounds) : TEXT(""));
			}
			if (!States.IsEmpty()) { Fight += TEXT("｜状态 ") + States; }
			XW_DEV_LOG(TEXT("  #%d %s｜%s｜神性 %.0f 伤兵 %.0f%s｜%s｜射程 %d｜%s｜%s｜槽 1 %s"), Index, *P->Name,
				P->IsOnMap() ? *FString::Printf(TEXT("地图第 %d 格"), P->TileIndex)
					: *FString::Printf(TEXT("城里（%s）"), Home ? *Home->Name : TEXT("?")),
				P->GetHeldDivinity(), P->WoundedTroops, P->IsIncapacitated() ? TEXT("（重伤）") : TEXT(""),
				*Attrs, XWEquip::GetWeaponRange(World, People[Index]), *Gear, *Fight,
				Slot1 ? *Slot1->Name : (P->SkillSlots[0].IsNone() ? TEXT("空") : *P->SkillSlots[0].ToString()));
		}
	}

	void PersonHurt(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Person.Hurt <人> <伤害>（按伤兵池 / 阵亡比例分）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FPerson* Person = World.GetEntities().FindPerson(ParsePerson(World, Args, 0));
		if (!Person) { return; }

		const bool bDown = XWCombat::ApplyDamage(*Person, FCString::Atof(*Args[1]), World.CombatParams);
		XW_DEV_LOG(TEXT("「%s」神性 %.1f，伤兵池 %.1f%s"), *Person->Name, Person->GetHeldDivinity(),
			Person->WoundedTroops, bDown ? TEXT("，倒下了") : TEXT(""));
	}

	/** 城外的人才能在地图上动；城里的人先 XW.City.Leave */
	bool RequireOnMap(const FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person && Person->IsOnMap()) { return true; }
		XW_DEV_LOG(TEXT("⚠️ 「%s」在城里，先 XW.City.Leave"), Person ? *Person->Name : TEXT("?"));
		return false;
	}

	void PersonPlace(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Person.Place <人> <格>（传送，只动城外的人）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !RequireTurn(World, Who)) { return; }

		const int32 Tile = FCString::Atoi(*Args[1]);
		const bool bOk = World.PlacePersonAt(Who, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("放到第 %d 格：%s"), Tile, bOk ? TEXT("成了") : TEXT("站不上去"));
	}

	void PersonMove(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Person.Move <人> <格>（按移动力走，只动城外的人）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !RequireTurn(World, Who)) { return; }

		const bool bMoved = World.MovePersonTo(Who, FCString::Atoi(*Args[1]));
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("「%s」%s，现在第 %d 格，移动力剩 %.1f"), *Person->Name,
			bMoved ? TEXT("走了") : TEXT("没走动（无路或移动力不够）"), Person->TileIndex, Person->MovementLeft);
	}

	// --- XW.City.Leave / Enter ----------------------------------------------------

	void CityLeave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Leave <人> [格]（出城，站到城周围一格；不给格就取第一格空地）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = World.LeaveCity(Who, Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : INDEX_NONE);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("出城：%s%s"), GetCityPassResultName(Result), Result == ECityPassResult::Ok ? *FString::Printf(TEXT("，站在第 %d 格"), World.GetEntities().FindPerson(Who)->TileIndex) : TEXT(""));
	}

	void CityEnter(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Enter <人>（站在自家文明的城周围一格才能进）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = World.EnterCity(Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("进城：%s"), GetCityPassResultName(Result));
	}

	// --- XW.Treasure.Give / Show / Explore ------------------------------------------

	void TreasureGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Treasure.Give <城>（跳过项目直接出一卷秘藏神谕）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		const FItemHandle Map = XWTreasure::CreateMap(World, City);
		XW_DEV_LOG(TEXT("%s"), Map.IsSet() ? TEXT("出了一卷秘藏神谕（XW.Treasure.Show 看位置）") : TEXT("⚠️ 没出来，看上面的警告"));
	}

	void TreasureShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();

		XW_DEV_LOG(TEXT("藏宝点 %d 处（开发视角，直接显示类型）："), World.TreasureSites.Num());
		for (int32 Index = 0; Index < World.TreasureSites.Num(); ++Index)
		{
			const FTreasureSite& Site = World.TreasureSites[Index];
			const FItemInstance* Map = World.Items.Find(Site.Map);
			const FCity* Holder = Map && Map->Where.Place == EItemPlace::City ? World.GetCities().Find(Map->Where.City) : nullptr;
			const FPerson* Explorer = World.GetEntities().FindPerson(Site.Explorer);
			XW_DEV_LOG(TEXT("  #%d 第 %d 格 %s｜图在 %s｜探查 %s %d / %d"), Index, Site.Tile,
				GetTreasureKindName(Site.Kind), Holder ? *Holder->Name : TEXT("城外"),
				Explorer ? *Explorer->Name : TEXT("无人"), Site.ExploreTurns, World.TreasureParams.ExploreTurnsNeeded);
		}
	}

	void TreasureExplore(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Treasure.Explore <人> [藏宝点序号=0]（把城外的人放到那一格并开始探查）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		if (!Who.IsSet()) { return; }
		if (!World.TreasureSites.IsValidIndex(Index)) { XW_DEV_LOG(TEXT("⚠️ 没有第 %d 处藏宝点"), Index); return; }

		if (!RequireOnMap(World, Who)) { return; }

		const FTreasureSite Site = World.TreasureSites[Index];
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person->TileIndex != Site.Tile && !World.PlacePersonAt(Who, Site.Tile))
		{
			XW_DEV_LOG(TEXT("⚠️ 站不上第 %d 格"), Site.Tile);
			return;
		}
		const EExploreResult Result = XWTreasure::StartExplore(World, Who, Site.Map);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("开始探查：%s（站满 %d 回合结算，XW.Turn.Step 推进）"),
			XWTreasure::GetExploreResultName(Result), World.TreasureParams.ExploreTurnsNeeded);
	}

	// --- XW.Unit.Actions / Act（ER-6-8 6-c）------------------------------------------

	bool ParseUnitAction(const FString& Arg, EUnitAction& Out)
	{
		for (int32 Index = 0; Index < (int32)EUnitAction::Num; ++Index)
		{
			const EUnitAction A = (EUnitAction)Index;
			if (Arg == XWUnitAction::GetUnlockId(A).ToString() || Arg == GetUnitActionName(A)) { Out = A; return true; }
		}
		XW_DEV_LOG(TEXT("⚠️ 没有动作「%s」（ClearWoods / ClearRainforest / DrainMarsh / HarvestCopper / HarvestStone / HarvestFarmBonus）"), *Arg);
		return false;
	}

	void UnitActions(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Unit.Actions <人>（列出每个动作能不能做、为什么）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		for (int32 Index = 0; Index < (int32)EUnitAction::Num; ++Index)
		{
			const EUnitAction A = (EUnitAction)Index;
			XW_DEV_LOG(TEXT("  %s（%s）：%s"), GetUnitActionName(A), *XWUnitAction::GetUnlockId(A).ToString(),
				GetUnitActionResultName(XWUnitAction::CanDo(Who, A, World)));
		}
	}

	void UnitAct(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Unit.Act <人> <动作>（在脚下这一格做一次）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		EUnitAction Action;
		if (!Who.IsSet() || !ParseUnitAction(Args[1], Action)) { return; }

		const FUnitActionOutcome Out = XWUnitAction::Perform(Who, Action, World);
		const FCity* City = World.GetCities().Find(Out.ReceivingCity);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s：%s｜交给 %s｜生产力 %.1f 食物 %.1f 金币 %.1f"), GetUnitActionName(Action),
			GetUnitActionResultName(Out.Result), City ? *City->Name : TEXT("—"),
			Out.ProductionGranted, Out.FoodGranted, Out.GoldGranted);
	}

	// --- XW.Trade.Open（ER-6-8 6-f）--------------------------------------------------

	void TradeOpen(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Trade.Open <起点城> <终点城>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle From = ParseCity(World, Args, 0);
		const FCityHandle To = ParseCity(World, Args, 1);
		if (!From.IsSet() || !To.IsSet()) { return; }

		const ETradeResult Result = XWTrade::Establish(From, To, /*bPenetrate*/ false, World);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("开商路：%s（现有 %d 条）"), GetTradeResultName(Result), World.TradeRoutes.Num());
	}

	// --- XW.Tile.Show（ER-6-8 6-a）---------------------------------------------------

	void TileShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Tile.Show <格>（地形、高度层、坡、离陆地格距、四邻能不能走过去）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!World.GetGrid().IsValidIndex(Tile)) { XW_DEV_LOG(TEXT("⚠️ 没有第 %d 格"), Tile); return; }

		static const TCHAR* DirNames[] = { TEXT("东"), TEXT("东北"), TEXT("西北"), TEXT("西"), TEXT("西南"), TEXT("东南") };
		const FTile& T = World.GetMap().GetTile(Tile);
		const FTileTerrace& R = World.GetMap().GetTerrace(Tile);
		const FResourceDefinition* Res = XWResources::Find(T.Resource);
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
		XW_DEV_LOG(TEXT("第 %d 格｜地形码 %d 起伏码 %d 地貌码 %d｜资源 %s｜归属 %s"), Tile, (int32)T.Terrain,
			(int32)T.Elevation, (int32)T.Feature, Res ? *Res->DisplayName : TEXT("—"), Owner ? *Owner->Name : TEXT("无"));
		XW_DEV_LOG(TEXT("  高度层 %d｜坡 %s｜孤台 %s｜离陆地 %d 格"), R.Tier,
			R.HasSlope() ? DirNames[R.SlopeDir % 6] : TEXT("无"), R.bStranded ? TEXT("是") : TEXT("否"), R.LandDistance);

		FMovementCostParams Params = World.MovementParams;
		Params.bCoastalWading = true;   // 按「会近海涉水」看
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = World.GetGrid().GetNeighbor(Tile, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE) { continue; }
			const float Cost = XWMovement::GetMapStepCost(World.GetMap(), Tile, Nb, static_cast<EHexDirection>(D), Params);
			XW_DEV_LOG(TEXT("  → %s 第 %d 格（层 %d）：%s"), DirNames[D], Nb, World.GetMap().GetTerrace(Nb).Tier,
				Cost > 0.0f ? *FString::Printf(TEXT("能走，消耗 %.0f"), Cost) : TEXT("过不去"));
		}
	}

	// --- XW.Wonder.List / Queue / Build（ER-6-9）---------------------------------------

	void WonderList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();

		for (const FWonderDef& Def : XWWonder::GetAll())
		{
			const int32 Tile = World.GetMap().FindConstructedWonder(Def.Id);
			const FCity* Owner = World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id));

			FString Building;
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			for (int32 Index = 0; Index < Cities.Num(); ++Index)
			{
				const FCity* City = World.GetCities().Find(Cities[Index]);
				for (const FProductionItem& Item : City->ProductionQueue)
				{
					if (Item.Type == EProductionItemType::Wonder && Item.BuildingId == Def.Id)
					{
						Building += FString::Printf(TEXT("#%d %s %.0f/%.0f  "), Index, *City->Name,
							Item.AccumulatedProduction, Item.ProductionCost);
					}
				}
			}
			XW_DEV_LOG(TEXT("  %s（%s）｜%.0f 生产力｜放置：%s｜%s%s"), *Def.DisplayName, *Def.Id.ToString(),
				Def.ProductionCost, *Def.PlacementText,
				Tile != INDEX_NONE ? *FString::Printf(TEXT("已建成：%s 第 %d 格"), Owner ? *Owner->Name : TEXT("无主"), Tile) : TEXT("未建"),
				Building.IsEmpty() ? TEXT("") : *(TEXT("｜在建：") + Building));
		}
	}

	/** 解析 <城> <Id> [格]；不给格就在本城领土里找第一个能放的 */
	bool ParseWonderArgs(const FXWWorld& World, const TArray<FString>& Args, FCityHandle& OutCity, FName& OutId, int32& OutTile)
	{
		OutCity = ParseCity(World, Args, 0);
		if (!OutCity.IsSet()) { return false; }
		OutId = FName(*Args[1]);
		if (!XWWonder::Find(OutId)) { XW_DEV_LOG(TEXT("⚠️ 没有构筑神迹「%s」（XW.Wonder.List 看 Id）"), *Args[1]); return false; }
		OutTile = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : XWWonder::FindPlaceableTile(World, OutCity, OutId);
		if (OutTile == INDEX_NONE) { XW_DEV_LOG(TEXT("⚠️ 本城领土里没有能放的格（解锁了吗？地形合吗？）")); return false; }
		return true;
	}

	void WonderQueue(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Wonder.Queue <城> <神迹 Id> [格]（排进生产队列）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		XW_DEV_LOG(TEXT("排进队列（第 %d 格）：%s"), Tile, XWWonder::GetResultName(XWWonder::Enqueue(World, City, Id, Tile)));
	}

	void WonderBuild(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Wonder.Build <城> <神迹 Id> [格]（直接建成）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		const EWonderResult Result = XWWonder::BuildNow(World, City, Id, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("直接建成（第 %d 格）：%s"), Tile, XWWonder::GetResultName(Result));
	}

	// --- XW.Story.List / Why / Check（玩家介入 A-3a：写剧情的人用）-------------------------

	void StoryList(const TArray<FString>& Args)
	{
		const TArray<FStoryDef>& Stories = XWStory::GetStories();
		XW_DEV_LOG(TEXT("剧情表 %s：%d 段、%d 个说话人"), *XWStory::GetStoryDir(), Stories.Num(), XWStory::GetSpeakers().Num());
		for (const FStoryDef& S : Stories)
		{
			TArray<FString> Roles;
			for (const FStoryRole& R : S.Roles) { Roles.Add(FString::Printf(TEXT("%s（%s）"), *R.Name, GetStoryRoleSourceName(R.Source))); }
			XW_DEV_LOG(TEXT("  %s｜%s｜触发「%s」｜角色 %s｜%s%s%s｜%d 页｜%s"), *S.Id, GetStoryKindName(S.Kind), *S.Trigger,
				Roles.Num() > 0 ? *FString::Join(Roles, TEXT("、")) : TEXT("无"),
				S.Kind == EStoryKind::Notice ? GetStoryOnceName(S.Once) : TEXT("唯一"),
				S.After.Num() > 0 ? *FString::Printf(TEXT("、前置 %s"), *FString::Join(S.After, TEXT(" "))) : TEXT(""), S.bTutorial ? TEXT("、新手指引") : TEXT(""), S.Pages.Num(), *S.File);
		}
		if (Args.Num() > 0 && Args[0] == TEXT("全"))
		{
			XW_DEV_LOG(TEXT("触发点："));
			for (const FStoryTriggerDef& T : XWStory::GetTriggers())
			{
				XW_DEV_LOG(TEXT("  %s（%s%s%s）：%s"), *T.Name, T.bWorld ? TEXT("世界") : TEXT("表现层"), T.bSubject ? TEXT("，有当事人") : TEXT(""), T.bOther ? TEXT("，有对方") : TEXT(""), *T.Note);
			}
			TArray<FString> Fields;
			XWStory::DescribeFields(Fields);
			XW_DEV_LOG(TEXT("条件字段："));
			for (const FString& F : Fields) { XW_DEV_LOG(TEXT("  %s"), *F); }
		}
		else
		{
			XW_DEV_LOG(TEXT("（XW.Story.List 全：连触发点和条件字段一起列）"));
		}
	}

	void StoryWhy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Story.Why <剧情 Id> [人]（人 = 让他演主角色）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("⚠️ 没有剧情「%s」"), *Args[0]); return; }
		FPersonHandle Main;
		if (Args.Num() >= 2) { Main = ParsePerson(World, Args, 1); if (!Main.IsSet()) { return; } }
		TArray<FString> Lines;
		XWStory::Explain(World, *Story, Main, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryPlay(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Story.Play <剧情 Id> [人…]（不看触发和条件直接播；人按角色位的先后绑上）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("⚠️ 没有剧情「%s」"), *Args[0]); return; }
		AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController());
		if (!PC) { XW_DEV_LOG(TEXT("⚠️ 没有玩家控制器")); return; }
		FStoryBinding Binding;
		Binding.MainRole = Story->Roles.Num() > 0 ? Story->Roles[0].Name : FString();
		for (int32 R = 0; R < Story->Roles.Num() && R + 1 < Args.Num(); ++R)
		{
			const FPersonHandle Person = ParsePerson(World, Args, R + 1);
			if (!Person.IsSet()) { return; }
			Binding.Roles.Add(Story->Roles[R].Name, Person);
		}
		PC->PlayStory(Story->Id, Binding, /*bPreview*/ true);
		XW_DEV_LOG(TEXT("播「%s」（%s，%d 页，绑了 %d / %d 个角色）"), *Story->Id, GetStoryKindName(Story->Kind), Story->Pages.Num(), Binding.Roles.Num(), Story->Roles.Num());
	}

	void PersonExp(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Person.Exp <人>（看他的经历账本）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWExperience::Describe(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryTutorial(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1) { Mode->SetTutorialOn(FCString::Atoi(*Args[0]) != 0); }
		XW_DEV_LOG(TEXT("新手指引：%s"), Mode->IsTutorialOn() ? TEXT("开") : TEXT("关"));
	}

	/** 存到 / 读自指定的槽（验证存读档用，不碰快速存档槽） */
	void DevSave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Dev.Save <槽名>")); return; }
		XW_DEV_LOG(TEXT("存到「%s」：%s"), *Args[0], Mode->SaveGameTo(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("成了") : TEXT("失败"));
	}

	void DevLoad(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Dev.Load <槽名>")); return; }
		XW_DEV_LOG(TEXT("读「%s」：%s"), *Args[0], Mode->LoadGameFrom(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("成了") : TEXT("失败"));
	}

	void StoryLog(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		TArray<FString> Lines;
		XWStoryEngine::DescribeRecords(*Mode->GetSimWorldForDev(), Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 20, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryFire(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Story.Fire <触发点> [当事人] [对方]（报一次世界触发并当场结算）")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryTriggerDef* Trigger = XWStory::FindTrigger(Args[0]);
		if (!Trigger || !Trigger->bWorld) { XW_DEV_LOG(TEXT("⚠️ 「%s」不是世界的触发点（XW.Story.List 全 看有哪些）"), *Args[0]); return; }
		FPersonHandle Subject, Other;
		if (Args.Num() >= 2) { Subject = ParsePerson(World, Args, 1); if (!Subject.IsSet()) { return; } }
		if (Args.Num() >= 3) { Other = ParsePerson(World, Args, 2); if (!Other.IsSet()) { return; } }
		const int32 Before = World.StoryState.Records.Num();
		XWStoryEngine::Note(World, Args[0], Subject, Other);
		XWStoryEngine::Resolve(World, /*bTurnStart*/ Args[0] == TEXT("TurnStart"));
		XW_DEV_LOG(TEXT("报了「%s」：发生了 %d 段"), *Args[0], World.StoryState.Records.Num() - Before);
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController())) { PC->ShowAwaitingStories(); }   // 玩家的弹出来（A-3f2）
		TArray<FString> Lines;
		XWStoryEngine::DescribeRecords(World, World.StoryState.Records.Num() - Before, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	// --- 开局（玩家介入 A-4a）：选首都、亚当孕育第一人的界面做好之前先用这几条 ---

	void YogSites(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		XWYogStart::RecommendSites(World, World.YogStartParams.RecommendedSites, Tiles);
		XW_DEV_LOG(TEXT("推荐城址 %d 个（城址分从高到低）："), Tiles.Num());
		for (int32 Tile : Tiles)
		{
			XW_DEV_LOG(TEXT("  格 %d（%d, %d）：城址分 %.1f"), Tile, Tile % World.GetGrid().GetWidth(), Tile / World.GetGrid().GetWidth(), XWCivBirth::ScoreCitySite(Tile, World));
		}
	}

	void YogFound(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Yog.Found <格 | 推荐> [城名=犹格之城]（开局选首都：犹格文明诞生，主角建城入城；「推荐」= 推荐城址的第一个）")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("推荐"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*Mode->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		const FString Name = Args.Num() >= 2 ? Args[1] : FString(TEXT("犹格之城"));
		const EYogStartResult Result = Mode->FoundYogCapital(Tile, Name);
		XW_DEV_LOG(TEXT("在格 %d 建首都「%s」：%s"), Tile, *Name, GetYogStartResultName(Result));
	}

	void YogChildren(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		TArray<FPerson> Candidates;
		XWYogStart::RollChildren(*Mode->GetSimWorldForDev(), Candidates);
		XW_DEV_LOG(TEXT("亚当之子的候选 %d 个："), Candidates.Num());
		for (int32 I = 0; I < Candidates.Num(); ++I)
		{
			const FPerson& P = Candidates[I];
			TArray<FString> Growth;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Growth.Add(FString::Printf(TEXT("%s %.2f"), GetAttributeName((EAttribute)A), P.Attributes.Growth[A])); }
			XW_DEV_LOG(TEXT("  %d：%s，%s，%d 岁，理性容量 %.0f，成长 %s"), I, *P.Name, GetGenderName(P.Gender), P.Age, P.ReasonCapacity, *FString::Join(Growth, TEXT("、")));
		}
	}

	void YogChild(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Yog.Child <第几个（从 0 数）> [名字]（亚当孕育第一人：他站到首都旁边）")); return; }
		const int32 Index = FCString::Atoi(*Args[0]);
		const EYogStartResult Result = Mode->BirthAdamChild(Index, Args.Num() >= 2 ? Args[1] : FString());
		XW_DEV_LOG(TEXT("生下第 %d 个候选：%s"), Index, GetYogStartResultName(Result));
	}

	// --- 鼠标选格与地图高亮（玩家介入 A-4b） ---

	AXWDemoPlayerController* GetPC(AXWDemoGameMode* Mode) { return Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr; }

	void TileHover(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		PC->bLogHoverTile = Args.Num() >= 1 ? FCString::Atoi(*Args[0]) != 0 : !PC->bLogHoverTile;
		XW_DEV_LOG(TEXT("鼠标下换格时打日志：%s；现在鼠标下 %d、选中 %d"), PC->bLogHoverTile ? TEXT("开") : TEXT("关"), PC->GetMapHighlights().Hover, PC->GetMapHighlights().Selected);
	}

	void ProtagonistShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Hero = XWProtagonist::FindProtagonist(World);
		if (!World.GetEntities().FindPerson(Hero)) { XW_DEV_LOG(TEXT("世界上还没有主角（选首都之后才有）")); return; }
		if (Args.Num() >= 2 && Args[0] == TEXT("用"))   // 用能力（C-1d）：XW.Protagonist 用 <能力 Id> [人名 | 城名 | 列 行]
		{
			FXWCommand C;
			C.Verb = ECommandVerb::UseAbility;
			C.Issuer = Hero;
			C.Source = ECommandSource::Dev;
			C.Id = FName(*Args[1]);
			TArray<FString> Rest(Args);
			if (Rest.Num() >= 3 && Rest[2].StartsWith(TEXT("Truth."))) { C.Ids.Add(FName(*Rest[2])); Rest.RemoveAt(2); }   // 有问必答：XW.Protagonist 用 Ability.Truth Truth.Land 10 12（C-1e）
			const TArray<FString>& Args2 = Rest;
			if (Args2.Num() >= 4 && Args2[2].IsNumeric()) { C.Tile = World.GetGrid().ToIndex(FHexOffset(FCString::Atoi(*Args2[2]), FCString::Atoi(*Args2[3]))); }
			else if (Args2.Num() >= 3)
			{
				World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& Q) { if (Q.Name == Args2[2] && !C.Target.IsSet()) { C.Target = H; } });
				if (!C.Target.IsSet())
				{
					TArray<FCityHandle> Cities;
					World.GetCities().GetAllCities(Cities);
					for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H); City && City->Name == Args2[2]) { C.TargetCiv = City->Civilization; C.TargetCity = H; } }
				}
				if (Args2.Num() >= 4 && Args2[3] == TEXT("城"))   // 咫尺天涯的落点：犹格的首都（C-1g）
				{
					if (const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(XWYogStart::FindYogCivilization(World)))) { C.Tile = Capital->CenterTile; }
				}
				else if (Args2.Num() >= 5 && Args2[3].IsNumeric()) { C.Tile = World.GetGrid().ToIndex(FHexOffset(FCString::Atoi(*Args2[3]), FCString::Atoi(*Args2[4]))); }
			}
			const FCommandResult R = XWCommand::Issue(World, C);
			XW_DEV_LOG(TEXT("用能力「%s」：%s\n%s"), *Args[1], R.bOk ? TEXT("成了") : TEXT("没成"), *R.Text);
		}
		if (Args.Num() >= 1 && Args[0] == TEXT("回溯"))   // 逆流之门·此刻重来（C-1h）
		{
			const float Cost = XWProtagonist::GetRewindCost(World);
			const FString Why = Mode->RewindTurn();
			XW_DEV_LOG(TEXT("回溯：%s"), Why.IsEmpty() ? *FString::Printf(TEXT("回到这一回合开头（神性 −%.0f）"), Cost) : *Why);
			return;
		}
		if (Args.Num() >= 1 && Args[0] == TEXT("死"))   // 当场让主角死一次（C-1c 门后归来）
		{
			const bool bGone = World.KillPerson(Hero);
			XW_DEV_LOG(TEXT("主角死了一次：%s"), bGone ? TEXT("真的没了（犹格文明没有首都）") : TEXT("从门后归来"));
		}
		const FPerson* P = World.GetEntities().FindPerson(Hero);
		if (!P) { return; }
		XW_DEV_LOG(TEXT("已归来 %d 次，下次响动 +%.0f｜这回合攒着的「主角」响动 %.0f"), World.ProtagonistReturns, XWProtagonist::GetNextReturnClamor(World), World.PendingProtagonistClamor);
		const FName Pathway = World.GetPathwayOf(Hero);
		XW_DEV_LOG(TEXT("主角「%s」· 门之钥｜%s｜神性 %.0f｜理性容量 %.0f｜途径 %s 的准神名额：占用 %d / %d"), *P->Name, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->ReasonCapacity,
			*Pathway.ToString(), XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::QuasiGod), GetSequenceQuota(ESequenceRank::QuasiGod));
		for (const FProtagonistAbilityDef& A : XWProtagonist::GetAbilities())
		{
			XW_DEV_LOG(TEXT("  %s（%s）· %s · 冷却 %d 神性 %.0f 响动 %.0f · %s"), *A.GetFullName(), *A.Id.ToString(), GetAbilityKindName(A.Kind), A.Cooldown, A.Divinity, A.Clamor,
				A.Step.IsEmpty() ? *FString::Printf(TEXT("还要冷却 %d 回合"), XWProtagonist::GetCooldownLeft(World, A.Id)) : *FString::Printf(TEXT("在 %s 做"), *A.Step));
		}
	}

	void Ritual(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() >= 3)   // 开始一场：XW.Ritual <主持者> <祭品> <仪式 Id>
		{
			FPersonHandle Host, Victim;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
			{
				if (P.Name == Args[0] && !Host.IsSet()) { Host = H; }
				if (P.Name == Args[1] && !Victim.IsSet()) { Victim = H; }
			});
			FXWCommand C;
			C.Verb = ECommandVerb::Sacrifice;
			C.Issuer = XWRituals::GetOrderer(World, Host);   // 献祭归出发城的城主或王下（D-2c）
			C.Actor = Host;
			C.City = XWRituals::GetDeciderCity(World, Host);
			C.Target = Victim;
			C.Id = FName(*Args[2]);
			C.Source = ECommandSource::Dev;
			if (!Victim.IsSet())   // 供奉（D-3a）：祭品写成主持者所在城库里一件东西的名字或 Id
			{
				TArray<FItemHandle> Stored;
				XWItems::GetStoredIn(World, World.GetCities().GetCityOf(Host), Stored);
				for (FItemHandle I : Stored)
				{
					const FItemInstance* It = World.Items.Find(I);
					const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
					if (It && (It->DefId.ToString() == Args[1] || (Def && Def->DisplayName == Args[1]))) { C.Item = I; C.Target = FPersonHandle(); break; }
				}
			}
			// 其余参数（D-2b / D-3a）：城名 = 祈愿给哪座城，数字 = 加成（0 产出 · 1 增长 · 2 安宁），奇珍 Id = 附带
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			for (int32 A = 3; A < Args.Num(); ++A)
			{
				bool bTaken = false;
				for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H); City && City->Name == Args[A]) { C.TargetCity = H; bTaken = true; } }
				if (bTaken) { continue; }
				if (Args[A].IsNumeric()) { C.Slot = FCString::Atoi(*Args[A]); continue; }
				C.Ids.Add(FName(*Args[A]));
			}
			const FCommandResult R = XWCommand::Issue(World, C);
			XW_DEV_LOG(TEXT("献祭：%s（%s）"), R.bOk ? TEXT("开始了") : TEXT("没成"), *R.Text);
		}
		XW_DEV_LOG(TEXT("进行中的献祭 %d 场"), World.Rituals.Num());
		for (const FRitualRun& R : World.Rituals)
		{
			const FPerson* H = World.GetEntities().FindPerson(R.Host);
			const FPerson* V = World.GetEntities().FindPerson(R.Victim);
			const FRitualDef* Def = XWRituals::Find(R.Ritual);
			XW_DEV_LOG(TEXT("  %s：「%s」献「%s」｜第 %d / %d 回合｜每回合国库神性 −%.0f｜祭品神性 %.0f"), Def ? *Def->Name : *R.Ritual.ToString(),
				H ? *H->Name : TEXT("?"), V ? *V->Name : TEXT("?"), R.TurnsDone, R.TurnsTotal, R.PerTurn, R.VictimDivinity);
		}
		XW_DEV_LOG(TEXT("地上的资源堆 %d 处"), World.GroundLoot.Num());
	}

	void Lens(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? GetPC(Mode) : nullptr;
		if (!PC) { return; }
		if (Args.Num() >= 1)
		{
			for (int32 I = 0; I < (int32)EXWLens::Num; ++I) { if (Args[0] == GetLensName((EXWLens)I)) { PC->SetLens((EXWLens)I); } }
		}
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeLensForDev());
	}

	/** 战争迷雾（玩家介入 E-5）：开 / 关；不给参数打出犹格文明三档各几格 */
	void FogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1 && (Args[0] == TEXT("开") || Args[0] == TEXT("关"))) { Mode->SetFogOfWar(Args[0] == TEXT("开")); }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(World);
		const FCivilizationKnowledge* K = Yog.IsSet() ? World.GetKnowledge(Yog) : nullptr;
		int32 Counts[3] = {};
		const int32 Tiles = World.GetGrid().GetTileCount();
		for (int32 I = 0; K && I < Tiles; ++I) { ++Counts[!K->IsExplored(I) ? 0 : (K->IsVisible(I) ? 2 : 1)]; }
		XW_DEV_LOG(TEXT("战争迷雾：%s｜犹格文明%s｜没探索过 %d 格 · 探索过看不见 %d 格 · 看得见 %d 格（共 %d）"), Mode->IsFogOfWarOn() ? TEXT("开") : TEXT("关"),
			Yog.IsSet() ? TEXT("在") : TEXT("还没有（选首都前全图可见）"), Counts[0], Counts[1], Counts[2], Tiles);
	}

	/** 谈判桌（玩家介入 E-4d）：照桌子操作 */
	void DealTableCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC) { return; }
		static const TMap<FString, int32> Codes = { { TEXT("给"), 0 }, { TEXT("要"), 1 }, { TEXT("拿给"), 2 }, { TEXT("拿要"), 3 }, { TEXT("提交"), 10 }, { TEXT("公平"), 11 },
			{ TEXT("清空"), 12 }, { TEXT("同意"), 20 }, { TEXT("拒绝"), 21 }, { TEXT("改"), 22 } };
		if (Args.Num() >= 2 && Args[0] == TEXT("开")) { PC->OpenDealTable(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1), Args.Num() >= 3 && Args[2] == TEXT("索要")); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("看")) { PC->OpenIncomingDeal(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1)); }
		else if (Args.Num() >= 1 && Codes.Contains(Args[0])) { PC->DealActionForDev(Codes[Args[0]], Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeDealTableForDev());
	}

	/** 外交面板（玩家介入 E-4c）：照面板操作 */
	void DiploPanelCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC) { return; }
		if (Args.Num() >= 2 && Args[0] == TEXT("开")) { PC->OpenDiploPanel(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1)); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("点")) { PC->ClickDiploForDev(FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("确认")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("点了确认") : TEXT("没有确认框")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeDiploPanelForDev());
	}

	/** 政令面板（玩家介入 E-3b）：照面板操作 */
	void PolicyPanel(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("开")) { PC->OpenPolicyPanel(0); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("页")) { PC->SetPolicyPageForDev(Args[1] == TEXT("政体") ? 1 : Args[1] == TEXT("信条") ? 2 : 0); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("槽")) { PC->ClickPolicySlotForDev(FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 2 && (Args[0] == TEXT("插") || Args[0] == TEXT("采用") || Args[0] == TEXT("选")))
		{
			if (Args[0] == TEXT("采用")) { PC->SetPolicyPageForDev(1); }
			if (Args[0] == TEXT("选")) { PC->SetPolicyPageForDev(2); }
			if (!PC->ClickPolicyChoiceForDev(Args[1])) { XW_DEV_LOG(TEXT("面板上没有「%s」"), *Args[1]); }
		}
		else if (Args.Num() >= 1 && Args[0] == TEXT("确认")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("点了确认") : TEXT("没有确认框")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePolicyPanelForDev());
	}

	void Oracle(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Player = XWChronicle::FindPlayerCiv(World);
		if (Args.Num() >= 1 && Player.IsSet())   // 发 <牌 Id> / 完成 / 到期：只对犹格文明
		{
			if (Args[0] == TEXT("开"))   // 打开献祭与神谕面板（D-6b）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->OpenOraclePanel(); }
			}
			else if (Args[0] == TEXT("点") && Args.Num() >= 3)   // 点面板上第几行祭品的第几个按钮（从 0 数，D-6c 验收用）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->ClickOracleForDev(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])); }
			}
			else if (Args[0] == TEXT("主持") && Args.Num() >= 3)   // 第几行祭品选第几个主持者
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->PickOracleHostForDev(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])); }
			}
			else if (Args[0] == TEXT("确认"))   // 确认框开着时当作点了确认（献本国的人）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("点了确认") : TEXT("没有确认框")); }
			}
			else if (Args[0] == TEXT("奇珍") && Args.Num() >= 2)   // 勾 / 取消一种奇珍
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->ToggleOracleLuxuryForDev(FName(*Args[1])); }
			}
			else if (Args[0] == TEXT("发") && Args.Num() >= 2) { XW_DEV_LOG(TEXT("发牌：%s"), XWOracles::Deal(World, Player, FName(*Args[1])) ? TEXT("成了") : TEXT("没有这张牌")); }
			else if (Args[0] == TEXT("完成")) { XWOracles::Fulfill(World, Player); }
			else if (Args[0] == TEXT("到期")) { XWOracles::Expire(World, Player); }
		}
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			if (C) { XW_DEV_LOG(TEXT("  %s：%s"), *C->Name, *XWOracles::DescribeHand(World, Civ)); }
		}
		if (AXWDemoPlayerController* PC = GetPC(Mode)) { XW_DEV_LOG(TEXT("面板：\n%s"), *PC->DescribeOraclePanelForDev()); }   // D-6c
		XW_DEV_LOG(TEXT("牌：%d 张"), XWOracles::GetAll().Num());
		for (const FOracleDef& D : XWOracles::GetAll()) { XW_DEV_LOG(TEXT("  %s（%s）%s"), *D.Name, *D.Id.ToString(), *XWOracles::DescribeRequirement(D, 0)); }
	}

	void StarChart(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("开")) { PC->OpenStarChartForDev(); }
		else if (Args.Num() >= 1) { PC->PickStarForDev(FName(*Args[0])); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeStarChart());
	}

	void CityTab(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.Tab <0 产出 | 4 区域 | 1 购买 | 2 人 | 5 库 | 3 城防>")); return; }
		PC->OpenCityTabForDev(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("城市面板换到第 %s 页"), *Args[0]);
	}

	void CityPlaceAt(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.City.PlaceAt <格> [确认]")); return; }
		XW_DEV_LOG(TEXT("%s"), *PC->PlaceAtForDev(FCString::Atoi(*Args[0]), Args.Num() >= 2 && Args[1] == TEXT("确认")));
	}

	void CityPanel(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1) { PC->PressCityPanelEntry(FCString::Atoi(*Args[0])); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeCityPanel());
	}

	/** 人物面板的装备 / 术式槽（E-6a）：bGear = 装备（槽号 0 主手 / 1 副手 / 2 防具），否则术式（槽号 1~4）；选 n = 列表第 n 项（从 0 数） */
	void UnitSlotCmd(const TArray<FString>& Args, bool bGear)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 2)
		{
			const int32 N = FCString::Atoi(*Args[1]);
			const int32 Slot = bGear ? N : N - 1;
			if (Args[0] == TEXT("换")) { PC->OnPersonPanelSlot(bGear ? 1 : 3, Slot); }
			else if (Args[0] == TEXT("脱") || Args[0] == TEXT("卸")) { PC->OnPersonPanelSlot(bGear ? 0 : 2, Slot); }
			else if (Args[0] == TEXT("选")) { PC->OnPersonPanelSlot(4, N); }
		}
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePersonPanel());
	}
	void UnitGear(const TArray<FString>& Args) { UnitSlotCmd(Args, true); }
	/** 晋升弹窗（E-6b）：开 = 对选中的人打开；换 n = 展开 / 收起第 n 件（从 0 数）；选 n = 换上列表第 n 项；术式 n；确认 = 点「晋升」；确认框 = 点确认框 */
	void UnitPromote(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("开")) { PC->OpenPromote(PC->GetSelectedPerson()); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("换")) { PC->OnPromoteAction(0, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("选")) { PC->OnPromoteAction(1, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("术式")) { PC->OnPromoteAction(2, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("确认")) { PC->OnPromoteAction(10, 0); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("确认框")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("点了确认") : TEXT("没有确认框")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePromoteForDev());
	}
	void UnitSkill(const TArray<FString>& Args) { UnitSlotCmd(Args, false); }
	/** 报纸（E-10）：不带参数打出最新一期（不开面板）；给期号打出那一期；开 [期号] = 打开面板；上 / 下 = 面板里翻；关 */
	void NewspaperCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!PC || !World) { return; }
		const FString Op = Args.Num() >= 1 ? Args[0] : FString();
		if (Op == TEXT("open")) { PC->OpenNewspaper(Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0); XW_DEV_LOG(TEXT("%s"), *PC->DescribeNewspaperForDev()); return; }
		if (Op == TEXT("prev") || Op == TEXT("next")) { PC->OnNewspaperAction(Op == TEXT("prev") ? 0 : 1); XW_DEV_LOG(TEXT("%s"), *PC->DescribeNewspaperForDev()); return; }
		if (Op == TEXT("close")) { PC->CloseNewspaper(); XW_DEV_LOG(TEXT("Newspaper panel closed")); return; }
		FXWNewspaperData Data;
		XWNewspaperPanel::Build(*World, Op.IsEmpty() ? 0 : FCString::Atoi(*Op), Data);
		XW_DEV_LOG(TEXT("%s"), *XWNewspaperPanel::Describe(Data));
	}
	/** 文字表（日语版 T-0）：各语言几条、当前语言缺哪些键 */
	void TextStatus(const TArray<FString>& Args)
	{
		TArray<FString> Missing;
		XWText::GetMissing(XWText::GetLanguage(), Missing);
		XW_DEV_LOG(TEXT("Text tables: current=%s, zh-Hans=%d, ja=%d, missing in current=%d"), *XWText::GetLanguage(),
			XWText::CountOf(TEXT("zh-Hans")), XWText::CountOf(TEXT("ja")), Missing.Num());
		for (int32 I = 0; I < Missing.Num() && I < 20; ++I) { XW_DEV_LOG(TEXT("  missing: %s"), *Missing[I]); }
	}
	/** 文字表（日语版 T-0）：这一局临时切语言（不存设置） */
	void TextLang(const TArray<FString>& Args)
	{
		if (Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Text.Lang <zh-Hans | ja>")); return; }
		XWText::SetLanguage(Args[0]);
		XW_DEV_LOG(TEXT("Text language: %s"), *XWText::GetLanguage());
	}
	/** 失败画面（E-9）：覆灭 / 苏醒 = 只弹画面看样子（不改世界）；关 = 当作点了「留下来看地图」；不带参数打出画面内容 */
	void DevGameOver(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("关")) { PC->CloseGameOver(); }
		else if (Args.Num() >= 1) { PC->OpenGameOver(Args[0] == TEXT("苏醒")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeGameOverForDev());
	}
	/** 快捷键（E-8b）：当作按了这个键（T / P / R / K / C / N），走同一个处理函数 */
	void DevKey(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Dev.Key <T | P | R | K | C | N>")); return; }
		bool bOk = false;
		const FString Note = PC->HandleHotkey(FName(*Args[0].ToUpper()), bOk);
		XW_DEV_LOG(TEXT("按 %s：%s%s"), *Args[0].ToUpper(), bOk ? TEXT("") : TEXT("没成："), *Note);
	}
	/** 设置（E-8a）：大模型 开 / 关（存进设置文件、当场生效）· 指引 开 / 关（这一局）；不带参数打状态。密钥只说有没有 */
	void SettingsCmd(const TArray<FString>& Args)
	{
		UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
		AXWDemoGameMode* Mode = GetMode();
		if (Args.Num() >= 2 && Settings && Args[0] == TEXT("大模型"))
		{
			Settings->SetLLMEnabled(Args[1] == TEXT("开"));
			Settings->SaveSettings();
			XWLLM::SetEnabled(Settings->IsLLMEnabled());
		}
		else if (Args.Num() >= 2 && Mode && Args[0] == TEXT("指引")) { Mode->SetTutorialOn(Args[1] == TEXT("开")); }
		FString Where;
		const bool bKey = !XWLLM::FindApiKey(Where).IsEmpty();
		XW_DEV_LOG(TEXT("设置：大模型 %s（设置文件 %s）· 自动存档 每 %d 回合 · 新手指引（这一局）%s · 密钥 %s"),
			XWLLM::IsEnabled() ? TEXT("开") : TEXT("关"), Settings && Settings->IsLLMEnabled() ? TEXT("开") : TEXT("关"),
			Settings ? Settings->GetAutosaveIntervalTurns() : -1, Mode ? (Mode->IsTutorialOn() ? TEXT("开") : TEXT("关")) : TEXT("—"),
			bKey ? *FString::Printf(TEXT("已配置（来自 %s）"), *Where) : TEXT("没配置"));
	}
	/** 打造弹窗（E-7f）：开 = 当作点了产出页「挂：打造…」；装备 n / 换 n / 选 n / 奇珍 n；确认 = 点「挂上」 */
	void CityCraft(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("%s"), *PC->CraftForDev(Args.Num() >= 1 ? Args[0] : FString(), Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0));
	}
	/** 闯关弹窗（E-6c2）：开 n = 按人物面板第 n 个「闯关：神迹名…」（从 0 数）；人 n = 勾 / 取消第 n 个候选；确认 = 闯这一关 */
	void UnitTrial(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("%s"), *PC->TrialForDev(Args.Num() >= 1 ? Args[0] : FString(), Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0));
	}
	/** 传教（E-6c1）：城 n = 按人物面板第 n 个「传教：城名…」（从 0 数，打出确认卡）；确认 = 点确认卡；中止 = 按「中止传教」 */
	void UnitPreach(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("%s"), *PC->PreachForDev(Args.Num() >= 1 ? Args[0] : FString(), Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0));
	}

	void UnitPanel(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1) { PC->PressPersonPanelAction(FCString::Atoi(*Args[0])); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePersonPanel());
	}

	void TileWhyNoPick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		const FVector2D At(Args.Num() >= 2 ? FCString::Atof(*Args[0]) : 0.0f, Args.Num() >= 2 ? FCString::Atof(*Args[1]) : 0.0f);
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePointerAt(Args.Num() >= 2 ? &At : nullptr));
	}

	void TilePickAt(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Tile.PickAt <x> <y> [选]（视口像素；当作鼠标在那里，写「选」再当作点了一下）")); return; }
		const bool bClick = Args.Num() >= 3 && Args[2] == TEXT("选");
		const int32 Tile = PC->SimulatePointer(FVector2D(FCString::Atof(*Args[0]), FCString::Atof(*Args[1])), bClick);
		FVector2D Back = FVector2D::ZeroVector;   // 那一格的格心顶面投回屏幕在哪（应该就在点的地方附近）
		const AXWMapRenderer* Renderer = GetMode() ? GetMode()->GetMapRenderer() : nullptr;
		if (Renderer && Tile != INDEX_NONE) { PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Back); }
		XW_DEV_LOG(TEXT("(%s, %s) 对着第 %d 格%s；那一格的格心在屏幕 (%.0f, %.0f)"), *Args[0], *Args[1], Tile, bClick ? TEXT("，已选中") : TEXT(""), Back.X, Back.Y);
	}

	void TilePickCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
		if (!PC || !Renderer) { return; }
		// 屏幕上看得见的格：把格心顶面投到屏幕，再从那个像素拾取，看是不是回到同一格
		int32 Tried = 0, Same = 0, Shown = 0;
		int32 SizeX = 0, SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		const int32 Count = Renderer->GetLastMapWidth() * Renderer->GetLastMapHeight();
		for (int32 Tile = 0; Tile < Count; ++Tile)
		{
			FVector2D Px;
			if (!PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Px)) { continue; }
			if (Px.X < 20 || Px.Y < 20 || Px.X > SizeX - 20 || Px.Y > SizeY - 20) { continue; }
			++Tried;
			const int32 Got = PC->PickTileAtScreen(Px);
			if (Got == Tile) { ++Same; continue; }
			if (Shown++ < 5)
			{
				XW_DEV_LOG(TEXT("  第 %d 格投到 (%.0f, %.0f)，拾取到 %d（可能被前面更高的格挡住）"), Tile, Px.X, Px.Y, Got);
			}
		}
		XW_DEV_LOG(TEXT("拾取自查：屏幕上 %d 格，拾取回到同一格 %d 格"), Tried, Same);
	}

	void HighlightRange(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Highlight.Range <格> <半径> [移动 | 攻击 | 放置 | 不可用 | 逐格]（试画一个范围；逐格 = 按离中心远近逐格上色）")); return; }
		const int32 Center = FCString::Atoi(*Args[0]);
		const int32 Radius = FMath::Max(0, FCString::Atoi(*Args[1]));
		const FString Kind = Args.Num() >= 3 ? Args[2] : FString(TEXT("移动"));
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(Center, Radius, Tiles);
		Tiles.RemoveAll([&World](int32 T) { return !World.GetGrid().IsValidIndex(T); });
		FXWMapHighlights& H = PC->GetMapHighlights();
		if (Kind == TEXT("逐格"))
		{
			for (int32 T : Tiles)
			{
				const float K = Radius > 0 ? 1.0f - (float)World.GetGrid().GetDistance(Center, T) / (Radius + 1) : 1.0f;
				H.TileFills.Add(T, FLinearColor(0.2f + 0.6f * (1.0f - K), 0.3f + 0.6f * K, 0.25f, 0.45f));
			}
			XW_DEV_LOG(TEXT("逐格上色 %d 格"), Tiles.Num());
			return;
		}
		const FLinearColor Color = Kind == TEXT("攻击") ? XWHighlightColors::Attack : Kind == TEXT("放置") ? XWHighlightColors::Place
			: Kind == TEXT("不可用") ? XWHighlightColors::Unusable : XWHighlightColors::Move;
		H.SetRange(FName(*Kind), Tiles, Color);
		XW_DEV_LOG(TEXT("范围「%s」：以第 %d 格为心、半径 %d，共 %d 格"), *Kind, Center, Radius, Tiles.Num());
	}

	// --- 选首都（玩家介入 A-4c）：截图验证用 ---

	void CapitalClick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Capital.Click <格 | 推荐>（选首都时当作点了这一格：能建弹确认卡，不能建提示原因）")); return; }
		if (!PC->IsPickingCapital()) { XW_DEV_LOG(TEXT("现在不在选首都")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("推荐"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*GetMode()->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		PC->ClickCapitalTile(Tile);
		XW_DEV_LOG(TEXT("选首都：点了第 %d 格（%s）"), Tile, *XWYogStart::WhyNotSite(*GetMode()->GetSimWorldForDev(), Tile));
	}

	void CapitalConfirm(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		PC->ConfirmCapitalForDev(Args.Num() >= 1 ? Args[0] : FString());
		XW_DEV_LOG(TEXT("选首都：点了「建城」"));
	}

	void CapitalNext(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (PC) { PC->FocusNextCapitalSite(); }
	}

	// --- 亚当孕育第一人（玩家介入 A-4d）：截图验证用 ---

	void ChildPick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Child.Pick <n>（选人卡开着时当作选了第 n 个，从 0 数）")); return; }
		XW_DEV_LOG(TEXT("%s"), PC->PickChildForDev(FCString::Atoi(*Args[0])) ? TEXT("选了") : TEXT("选人卡没开着"));
	}

	void ChildConfirm(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("%s"), PC->ConfirmChildForDev(Args.Num() >= 1 ? Args[0] : FString()) ? TEXT("点了「就是他了」") : TEXT("选人卡没开着"));
	}

	// --- 事件队列（玩家介入 A-5） ---

	void EventsList(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		TArray<FPlayerEvent> Events;
		PC->CollectPlayerEvents(Events);
		int32 Blocking = 0;
		for (const FPlayerEvent& E : Events) { Blocking += E.bBlocking ? 1 : 0; }
		XW_DEV_LOG(TEXT("事件 %d 件（挡回合 %d 件）："), Events.Num(), Blocking);
		for (const FPlayerEvent& E : Events)
		{
			XW_DEV_LOG(TEXT("  %s｜%s｜%s%s"), *E.Kind.ToString(), E.bBlocking ? TEXT("挡") : TEXT("提醒"), *E.Text, E.bReady ? TEXT("") : TEXT("（界面未做）"));
		}
	}

	void TurnPress(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (PC) { PC->PressTurnButton(); }
	}

	// --- 选人与移动（玩家介入 A-6a）：截图验证用 ---

	void UnitSelect(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Unit.Select <人>（选中犹格文明站在地图上的人；- = 取消）")); return; }
		if (Args[0] == TEXT("-")) { PC->SelectPerson(FPersonHandle()); return; }
		const FPersonHandle Who = ParsePerson(*Mode->GetSimWorldForDev(), Args, 0);
		if (!Who.IsSet()) { return; }
		PC->SelectPerson(Who);
		XW_DEV_LOG(TEXT("选中了：%s"), PC->GetSelectedPerson().IsSet() ? TEXT("是") : TEXT("没选上（不是犹格文明站在地图上或本国城里的人）"));
	}

	void UnitPreview(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
		if (!PC || !Renderer || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Unit.Preview <格>（当作鼠标停在这一格上：选中人时画路径预览）")); return; }
		FVector2D Px;
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Px)) { XW_DEV_LOG(TEXT("这一格不在屏幕上")); return; }
		XW_DEV_LOG(TEXT("鼠标停在第 %d 格（屏幕 %.0f, %.0f）→ 拾取到 %d"), Tile, Px.X, Px.Y, PC->SimulatePointer(Px, false));
	}

	void UnitGoTo(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Unit.GoTo <格>（选中的人走过去，同右键单击）")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("走到第 %s 格：%s（%s）"), *Args[0], R.bOk ? TEXT("下令成功") : TEXT("没成"), *R.Text);
	}

	void UnitAttack(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Unit.Attack <格>（选中的人打那一格的敌人或敌城，同右键敌人）")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("打第 %s 格：%s（%s）"), *Args[0], R.bOk ? TEXT("成了") : TEXT("没成"), *R.Text);
	}

	void UnitPass(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		const FCommandResult R = PC->PassSelected();
		XW_DEV_LOG(TEXT("空过：%s（%s）"), R.bOk ? TEXT("成了") : TEXT("没成"), *R.Text);
	}

	void HighlightClear(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		FXWMapHighlights& H = PC->GetMapHighlights();
		H.ClearRanges();
		H.TileFills.Reset();
		H.Selected = INDEX_NONE;
		XW_DEV_LOG(TEXT("高亮清掉了（范围、逐格上色、选中）"));
	}

	void LogOpen(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr;
		if (!PC) { return; }
		if (Args.Num() >= 1) { PC->SetNoticeLogTab(FMath::Clamp(FCString::Atoi(*Args[0]), 0, 2)); }
		PC->ToggleNoticeLog();
	}

	void StoryChoose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr;
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Choose <option index from 0; -1 = continue> [Advisor]")); return; }
		PC->ChooseStoryOption(FCString::Atoi(*Args[0]), Args.Num() >= 2 && Args[1] == TEXT("Advisor"));
	}

	void NoticeClose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr;
		if (PC) { PC->CloseAllNotices(); }
	}

	/** 过几秒再执行一条控制台命令（看界面、截图用：-ExecCmds 里的命令是同一帧一起跑的） */
	void DevLater(const TArray<FString>& Args)
	{
		if (Args.Num() < 2) { XW_DEV_LOG(TEXT("用法：XW.Dev.Later <秒> <命令…>")); return; }
		const float Seconds = FCString::Atof(*Args[0]);
		const FString Command = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float)
		{
			if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->ConsoleCommand(Command); }
			return false;
		}), Seconds);
	}

	void StoryCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("用法：XW.Story.Check <人>（列他现在能演哪些剧情的哪个角色）")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWStory::ListRoles(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	#undef XW_DEV_LOG

	#define XW_DEV_COMMAND(Var, Name, Help, Fn) \
		static FAutoConsoleCommand Var(TEXT(Name), TEXT(Help), FConsoleCommandWithArgsDelegate::CreateStatic(&Fn));

	XW_DEV_COMMAND(GXWDevCivShow, "XW.Civ.Show", "列文明；给序号看这个文明的国库、政体、在研、点数库、术式图纸、城、区域、项目。用法：XW.Civ.Show [文明]", CivShow)
	XW_DEV_COMMAND(GXWDevYieldAdd, "XW.Yield.Add", "往国库里加产出。用法：XW.Yield.Add <产出> <数量> [文明]", YieldAdd)
	XW_DEV_COMMAND(GXWDevProgressShow, "XW.Progress.Show", "看星位图三棵树的已研 / 可研 / 锁着。用法：XW.Progress.Show [文明]", ProgressShow)
	XW_DEV_COMMAND(GXWDevProgressGrant, "XW.Progress.Grant", "直接点亮节点（连前置）。用法：XW.Progress.Grant <节点 Id | all> [文明]", ProgressGrant)
	XW_DEV_COMMAND(GXWDevDistrict, "XW.District", "直接建区域。用法：XW.District <城> <区域> [格]", PlaceDistrict)
	XW_DEV_COMMAND(GXWDevBuild, "XW.Build", "直接建建筑。用法：XW.Build <城> <建筑 Id>", Build)
	XW_DEV_COMMAND(GXWDevProjectStart, "XW.Project.Start", "挂区域项目。用法：XW.Project.Start <城> <项目 Id>", ProjectStart)
	XW_DEV_COMMAND(GXWDevProjectStop, "XW.Project.Stop", "撤区域项目。用法：XW.Project.Stop <城> <项目 Id>", ProjectStop)
	XW_DEV_COMMAND(GXWDevSkillGive, "XW.Skill.Give", "直接给一张术式图纸。用法：XW.Skill.Give <术式> [文明] [解开]", SkillGive)
	XW_DEV_COMMAND(GXWDevSkillFirst, "XW.Skill.First", "指定先解开哪张图纸。用法：XW.Skill.First <术式> [文明]", SkillFirst)
	XW_DEV_COMMAND(GXWDevSkillEquip, "XW.Skill.Equip", "给人装术式。用法：XW.Skill.Equip <人> <术式> [槽=1]", SkillEquip)
	XW_DEV_COMMAND(GXWDevSkillUnequip, "XW.Skill.Unequip", "卸人的术式。用法：XW.Skill.Unequip <人> [槽=1]", SkillUnequip)
	XW_DEV_COMMAND(GXWDevAttack, "XW.Attack", "攻击一格上站着的敌人。用法：XW.Attack <人> <格>", AttackCmd)
	XW_DEV_COMMAND(GXWDevAttackTargets, "XW.Attack.Targets", "列这个人附近的敌人、能不能打。用法：XW.Attack.Targets <人>", AttackTargets)
	XW_DEV_COMMAND(GXWDevExecute, "XW.Execute", "处决同一格上倒下的敌人。用法：XW.Execute <人> <倒下的人>", ExecuteCmd)
	XW_DEV_COMMAND(GXWDevRescue, "XW.Rescue", "把同一格上倒下的自己人救回最近的城。用法：XW.Rescue <人> <倒下的人>", RescueCmd)
	XW_DEV_COMMAND(GXWDevCityRaze, "XW.City.Raze", "摧毁刚占下的城（只有占下的那一回合、首都不能）。用法：XW.City.Raze <城>", CityRaze)
	XW_DEV_COMMAND(GXWDevCityAttack, "XW.City.Attack", "城出手（出手守军从市中心，要有城墙，每回合一次）。用法：XW.City.Attack <城> <格> [术式目标格…]", CityAttack)
	XW_DEV_COMMAND(GXWDevBattleZones, "XW.Battle.Zones", "列战斗区域与出手队列：谁已行动、现在轮到谁。用法：XW.Battle.Zones", BattleZones)
	XW_DEV_COMMAND(GXWDevBattlePass, "XW.Battle.Pass", "交战中正轮到的人空过。用法：XW.Battle.Pass <人>", BattlePass)
	XW_DEV_COMMAND(GXWDevCreedList, "XW.Creed.List", "列出文明的万神殿信条树：各层是否解锁、可选、已选。用法：XW.Creed.List <文明>", CreedList)
	XW_DEV_COMMAND(GXWDevCreedChoose, "XW.Creed.Choose", "选一条信条（选定不能换）。用法：XW.Creed.Choose <文明> <信条 Id 或名字>", CreedChoose)
	XW_DEV_COMMAND(GXWDevPreach, "XW.Preach", "对别的文明的城传教。用法：XW.Preach <人> <城>", PreachCmd)
	XW_DEV_COMMAND(GXWDevCityPurge, "XW.City.Purge", "信仰动荡中杀光信新神的人（城不易主）。用法：XW.City.Purge <城>", CityPurge)
	XW_DEV_COMMAND(GXWDevCityMigrate, "XW.City.Migrate", "信仰动荡中让非凡者迁走、城易主。用法：XW.City.Migrate <城>", CityMigrate)
	XW_DEV_COMMAND(GXWDevCityRepair, "XW.City.Repair", "把修复已破坏的改良排进城的生产队列。用法：XW.City.Repair <城> <格>", CityRepair)
	XW_DEV_COMMAND(GXWDevMonsterSpawn, "XW.Monster.Spawn", "在一格生一只怪物。用法：XW.Monster.Spawn <种（名字或 Id）> <格 | 旁边:人名> [倒下]", MonsterSpawn)
	XW_DEV_COMMAND(GXWDevMonsterList, "XW.Monster.List", "列出地图上的怪物（血、交战状态）", MonsterList)
	XW_DEV_COMMAND(GXWDevRogueSpawn, "XW.Rogue.Spawn", "直接让一座城生一个失控者（不看安宁度档位与几率）。用法：XW.Rogue.Spawn <城>", RogueSpawn)
	XW_DEV_COMMAND(GXWDevVault, "XW.Vault", "列首都库里的东西（带 #序号）。用法：XW.Vault [文明]", VaultShow)
	XW_DEV_COMMAND(GXWDevPromote, "XW.Promote", "吃安抚物晋升（现在只有凡人 → 初阶；可用高一档的做完美晋升），同时选神赐术式。用法：XW.Promote <人> <城> <神赐术式> <#安抚物…>", PromoteCmd)
	XW_DEV_COMMAND(GXWDevLandmarkTrial, "XW.Landmark.Trial", "神迹闯一关（同一文明 1~3 人站在神迹格上或挨着）。用法：XW.Landmark.Trial <神迹> <人…>", LandmarkTrialCmd)
	XW_DEV_COMMAND(GXWDevLandmarkList, "XW.Landmark.List", "列出这张图的神迹（档、关数、各文明闯关进度）", LandmarkListCmd)
	XW_DEV_COMMAND(GXWDevDiploShow, "XW.Diplo.Show", "列出各文明两两之间的外交关系（和平 / 戒备 / 交战）、停战期、议和提议、厌战、信仰摩擦、关系值明细与代表团、情报层、挂着的交易与协议", DiploShowCmd)
	XW_DEV_COMMAND(GXWDevCmd, "XW.Cmd", "走统一入口下一条指令（来源记「开发命令」）。用法：XW.Cmd <JSON>", CmdCmd)
	XW_DEV_COMMAND(GXWDevObs, "XW.Obs", "打印某人这回合的局面（AI 观察层）。用法：XW.Obs <人>", ObsCmd)
	XW_DEV_COMMAND(GXWDevObsCity, "XW.Obs.City", "打印某座城这回合的局面（城主看的）。用法：XW.Obs.City <城>", ObsCityCmd)
	XW_DEV_COMMAND(GXWDevObsCiv, "XW.Obs.Civ", "打印某个文明这回合的局面（王看的）。用法：XW.Obs.Civ <文明>", ObsCivCmd)
	XW_DEV_COMMAND(GXWDevAITree, "XW.AI.Tree", "打印规则兜底的行为树（树在 Content/XW/Data/AI/）。用法：XW.AI.Tree [普通人]", AITreeCmd)
	XW_DEV_COMMAND(GXWDevRulesStats, "XW.Rules.Stats", "打印规则兜底的统计（每个文明下了几条令、观察层耗时）", RulesStatsCmd)
	XW_DEV_COMMAND(GXWDevCmdLog, "XW.Cmd.Log", "看最近的指令日志。用法：XW.Cmd.Log [条数，默认 10]", CmdLogCmd)
	XW_DEV_COMMAND(GXWDevDiploDeal, "XW.Diplo.Deal", "提交易 / 索要。用法：XW.Diplo.Deal <文明> <对方文明> [索要] 给 <项…> 要 <项…>（不带参数看项的写法）", DealCmd)
	XW_DEV_COMMAND(GXWDevDiploFairer, "XW.Diplo.Fairer", "交易估价与还价（玩家介入 E-4a）：不提交易，只看对方怎么估、「让这一交易更公平」会怎么还价。用法同 XW.Diplo.Deal", FairerCmd)
	XW_DEV_COMMAND(GXWDevDiploDealAnswer, "XW.Diplo.DealAnswer", "答复交易。用法：XW.Diplo.DealAnswer <文明> <提议方文明> <同意 | 拒绝>", DealAnswerCmd)
	XW_DEV_COMMAND(GXWDevDiploOrder, "XW.Diplo.Order", "王下外交指令。用法：XW.Diplo.Order <文明> <对方文明> <宣布戒备 | 解除戒备 | 正式宣战 | 突袭宣战 | 圣战 | 提议议和 | 同意议和 | 拒绝议和 | 派代表团>", DiploOrderCmd)
	XW_DEV_COMMAND(GXWDevGodSkills, "XW.GodSkills", "列出某人途径的神赐术式。用法：XW.GodSkills <人>", GodSkillsCmd)
	XW_DEV_COMMAND(GXWDevCraft, "XW.Craft", "挂打造。用法：XW.Craft <城> <装备 Id> <奇珍> <#安抚物…> [战略资源…]", Craft)
	XW_DEV_COMMAND(GXWDevEquip, "XW.Equip", "给人穿装备。用法：XW.Equip <人> <#装备>", EquipCmd)
	XW_DEV_COMMAND(GXWDevUnequip, "XW.Unequip", "脱装备。用法：XW.Unequip <人> <主手 | 副手 | 防具>", UnequipCmd)
	XW_DEV_COMMAND(GXWDevEquipmentGive, "XW.Equipment.Give", "往首都库塞一件普通品级的装备（走查用）。用法：XW.Equipment.Give <装备 Id> [文明]", EquipmentGive)
	XW_DEV_COMMAND(GXWDevAppeasementGive, "XW.Appeasement.Give", "往首都库塞一件安抚物。用法：XW.Appeasement.Give <品级> [文明] [种类]", AppeasementGive)
	XW_DEV_COMMAND(GXWDevStockAdd, "XW.Stock.Add", "加资源存量。用法：XW.Stock.Add <资源> <份> [文明]", StockAdd)
	XW_DEV_COMMAND(GXWDevSpecialist, "XW.Specialist", "派市民当专家。用法：XW.Specialist <城> <区域> [人]", Specialist)
	XW_DEV_COMMAND(GXWDevPolicySlot, "XW.Policy.Slot", "插政令卡或神令（走指令层，下令人是王；神令可写名字）。用法：XW.Policy.Slot <卡 Id> <槽序号> [文明]", PolicySlot)
	XW_DEV_COMMAND(GXWDevPersonList, "XW.Person.List", "列一个文明的人（序号、位置、神性、四维）。用法：XW.Person.List [文明]", PersonList)
	XW_DEV_COMMAND(GXWDevPersonHurt, "XW.Person.Hurt", "扣人的神性。用法：XW.Person.Hurt <人> <伤害>", PersonHurt)
	XW_DEV_COMMAND(GXWDevPersonPlace, "XW.Person.Place", "把城外的人传送到某格。用法：XW.Person.Place <人> <格>", PersonPlace)
	XW_DEV_COMMAND(GXWDevPersonMove, "XW.Person.Move", "让城外的人按移动力走。用法：XW.Person.Move <人> <格>", PersonMove)
	XW_DEV_COMMAND(GXWDevCityLeave, "XW.City.Leave", "出城，站到城周围一格。用法：XW.City.Leave <人> [格]", CityLeave)
	XW_DEV_COMMAND(GXWDevCityEnter, "XW.City.Enter", "进城（站在自家文明的城周围一格）。用法：XW.City.Enter <人>", CityEnter)
	XW_DEV_COMMAND(GXWDevTreasureGive, "XW.Treasure.Give", "直接出一卷秘藏神谕。用法：XW.Treasure.Give <城>", TreasureGive)
	XW_DEV_COMMAND(GXWDevTreasureShow, "XW.Treasure.Show", "列藏宝点。用法：XW.Treasure.Show", TreasureShow)
	XW_DEV_COMMAND(GXWDevTreasureExplore, "XW.Treasure.Explore", "把人放到藏宝点并开始探查。用法：XW.Treasure.Explore <人> [藏宝点序号]", TreasureExplore)
	XW_DEV_COMMAND(GXWDevUnitActions, "XW.Unit.Actions", "列出这个人每个地块动作能不能做。用法：XW.Unit.Actions <人>", UnitActions)
	XW_DEV_COMMAND(GXWDevUnitAct, "XW.Unit.Act", "在脚下这一格做一次地块动作。用法：XW.Unit.Act <人> <动作>", UnitAct)
	XW_DEV_COMMAND(GXWDevTradeOpen, "XW.Trade.Open", "开一条商路。用法：XW.Trade.Open <起点城> <终点城>", TradeOpen)
	XW_DEV_COMMAND(GXWDevWonderList, "XW.Wonder.List", "列 7 座构筑神迹：造价、放置、谁建成了、谁在建。用法：XW.Wonder.List", WonderList)
	XW_DEV_COMMAND(GXWDevWonderQueue, "XW.Wonder.Queue", "把构筑神迹排进生产队列。用法：XW.Wonder.Queue <城> <神迹 Id> [格]", WonderQueue)
	XW_DEV_COMMAND(GXWDevWonderBuild, "XW.Wonder.Build", "直接建成构筑神迹。用法：XW.Wonder.Build <城> <神迹 Id> [格]", WonderBuild)
	XW_DEV_COMMAND(GXWDevTileShow, "XW.Tile.Show", "看一格的高度层、坡、离陆地格距、四邻能不能走。用法：XW.Tile.Show <格>", TileShow)
	XW_DEV_COMMAND(GXWDevStoryList, "XW.Story.List", "列剧情表：每段的种类、触发点、角色、只出一次。用法：XW.Story.List [全]（全 = 连触发点和条件字段）", StoryList)
	XW_DEV_COMMAND(GXWDevStoryWhy, "XW.Story.Why", "说明一段剧情现在为什么满足 / 不满足（逐条条件）。用法：XW.Story.Why <剧情 Id> [人]", StoryWhy)
	XW_DEV_COMMAND(GXWDevStoryPlay, "XW.Story.Play", "不看触发和条件直接播一段剧情（看界面用）。用法：XW.Story.Play <剧情 Id> [人…]（人按角色位的先后绑上）", StoryPlay)
	XW_DEV_COMMAND(GXWDevPersonExp, "XW.Person.Exp", "看一个人的经历账本：每种经历几次、几段，每段的回合、对方、城。用法：XW.Person.Exp <人>", PersonExp)
	XW_DEV_COMMAND(GXWDevStoryTutorial, "XW.Story.Tutorial", "看 / 设这一局的新手指引开关（属于指引的剧情只在开着时播）。用法：XW.Story.Tutorial [0 | 1]", StoryTutorial)
	XW_DEV_COMMAND(GXWDevStoryLog, "XW.Story.Log", "列最近发生的碎片剧情：回合、Id、文明、角色、选了什么、摘要。用法：XW.Story.Log [条数=20]", StoryLog)
	XW_DEV_COMMAND(GXWDevStoryFire, "XW.Story.Fire", "报一次世界触发点并当场结算（写剧情时试用）。用法：XW.Story.Fire <触发点> [当事人] [对方]", StoryFire)
	XW_DEV_COMMAND(GXWDevLogOpen, "XW.Log.Toggle", "开 / 关日志面板（同 L 键），可指定打开在第几页。用法：XW.Log.Toggle [0 布告 | 1 编年史 | 2 剧情]", LogOpen)
	XW_DEV_COMMAND(GXWDevStoryChoose, "XW.Story.Choose", "当作点了正在播的剧情的第几个选项（从 0 数，-1 = 继续）。用法：XW.Story.Choose <n> [Advisor]", StoryChoose)
	XW_DEV_COMMAND(GXWDevNoticeClose, "XW.Notice.Close", "关掉排着的全部布告。用法：XW.Notice.Close", NoticeClose)
	XW_DEV_COMMAND(GXWDevSave, "XW.Dev.Save", "存到指定的槽（不碰快速存档槽）。用法：XW.Dev.Save <槽名>", DevSave)
	XW_DEV_COMMAND(GXWDevLoad, "XW.Dev.Load", "读指定的槽。用法：XW.Dev.Load <槽名>", DevLoad)
	XW_DEV_COMMAND(GXWDevLater, "XW.Dev.Later", "过几秒再执行一条控制台命令（截图用）。用法：XW.Dev.Later <秒> <命令…>", DevLater)
	XW_DEV_COMMAND(GXWDevTileHover, "XW.Tile.Hover", "开 / 关「鼠标下换格时打日志」，并打现在鼠标下和选中的格。用法：XW.Tile.Hover [0 | 1]", TileHover)
	XW_DEV_COMMAND(GXWDevProtagonist, "XW.Protagonist", "主角（门之钥）：是谁、序列、准神名额占用、归来次数、每个能力的代价与状态（玩家介入 C-1a）；「死」= 当场让主角死一次看他归来（C-1c）；「用」= 用能力（C-1d）。用法：XW.Protagonist [死 | 回溯 | 用 <能力 Id> [问题 Id] [人名 | 城名 | 列 行]]", ProtagonistShow)
	XW_DEV_COMMAND(GXWDevLens, "XW.Lens", "透镜（玩家介入 E-1）：不给参数打出现在的透镜画了什么；给「关 / 改良 / 信仰」= 切过去。用法：XW.Lens [关 | 改良 | 信仰]", Lens)
	XW_DEV_COMMAND(GXWDevFog, "XW.Fog", "战争迷雾（玩家介入 E-5）：开 / 关（调试时看全图）；不给参数打出犹格文明没探索过 / 探索过看不见 / 看得见各几格。用法：XW.Fog [开 | 关]", FogCmd)
	XW_DEV_COMMAND(GXWDevDealTable, "XW.Diplo.Table", "谈判桌（玩家介入 E-4d）：不给参数打出桌面；开 <文明> [索要] · 看 <文明>（别国提来的那份）· 给 / 要 n（从能放的第 n 行加）· 拿给 / 拿要 n · 提交 · 公平 · 清空 · 同意 · 拒绝 · 改。用法：XW.Diplo.Table [开 文明 [索要] | 看 文明 | 给 n | 要 n | 拿给 n | 拿要 n | 提交 | 公平 | 清空 | 同意 | 拒绝 | 改]", DealTableCmd)
	XW_DEV_COMMAND(GXWDevDiploPanel, "XW.Diplo.Panel", "外交面板（玩家介入 E-4c）：不给参数打出领袖条、头像和面板内容；开 <文明序号> = 打开那个文明的面板；点 n = 点第几个按钮（0.. 外交指令，100.. 议和答复，200.. 交易答复）；确认 = 点开着的确认框。用法：XW.Diplo.Panel [开 文明 | 点 n | 确认]", DiploPanelCmd)
	XW_DEV_COMMAND(GXWDevPolicyPanel, "XW.Policy", "政令面板（玩家介入 E-3b）：不给参数打出面板内容；开 = 打开；页 神令 / 政体 / 信条；槽 n = 点第几个神令槽（从 0 数）；插 <神令 Id 或名字> = 点那张神令；采用 <政体 Id 或名字>；选 <信条 Id 或名字>（E-3c）；确认 = 点开着的确认框。用法：XW.Policy [开 | 页 神令/政体/信条 | 槽 n | 插 X | 采用 X | 选 X | 确认]", PolicyPanel)
	XW_DEV_COMMAND(GXWDevOracle, "XW.Oracle", "神谕（玩家介入 D-3b）：不给参数列出各文明手上的神谕和全部牌；发 <牌 Id> / 完成 / 到期 = 对犹格文明当场操作。用法：XW.Oracle [开 | 点 <行> <按钮> | 确认 | 主持 <行> <第几个> | 奇珍 <Id> | 发 <Id> | 完成 | 到期]（开 = 打开献祭与神谕面板；点 / 主持 / 奇珍 = 照面板操作，行和按钮从 0 数）", Oracle)
	XW_DEV_COMMAND(GXWDevRitual, "XW.Ritual", "献祭（玩家介入 D-2a）：不给参数列出进行中的仪式与地上的资源堆；给三个 = 开始一场。用法：XW.Ritual [主持者 祭品或供品 仪式 Id [城名] [加成 0 产出 / 1 增长 / 2 安宁] [奇珍 Id…]]", Ritual)
	XW_DEV_COMMAND(GXWDevStarChart, "XW.Star", "星位图：不给参数打出每个节点的状态；「开」= 打开星位图；给节点 Id = 当作点了它（能研就研，锁着的排路线）。用法：XW.Star [开 | 节点 Id]", StarChart)
	XW_DEV_COMMAND(GXWDevCityTab, "XW.City.Tab", "城市面板换页（截图验收用）。用法：XW.City.Tab <0 产出 | 4 区域 | 1 购买 | 2 人 | 5 库 | 3 城防>", CityTab)
	XW_DEV_COMMAND(GXWDevCityPlaceAt, "XW.City.PlaceAt", "放置区域 / 构筑神迹时当作点了一格；弹确认框时写「确认」就当作点了排下。用法：XW.City.PlaceAt <格> [确认]", CityPlaceAt)
	XW_DEV_COMMAND(GXWDevCityPanel, "XW.City.Panel", "打出城市面板现在的内容（每一项亮不亮、原因；先选中城）；给数字 = 先当作点了第几项（从 0 数）。用法：XW.City.Panel [n]", CityPanel)
	XW_DEV_COMMAND(GXWDevUnitPanel, "XW.Unit.Panel", "打出人物面板现在的内容（每个按钮亮不亮、原因）；给数字 = 先当作点了第几个按钮（从 0 数）。用法：XW.Unit.Panel [n]", UnitPanel)
	XW_DEV_COMMAND(GXWDevTileWhyNoPick, "XW.Tile.WhyNoPick", "为什么鼠标拾取不到格：挡住拾取的开关、那一点从外到里的控件、算不算在地图上。用法：XW.Tile.WhyNoPick [x y]（视口像素；不给 = 现在的鼠标）", TileWhyNoPick)
	XW_DEV_COMMAND(GXWDevTilePickAt, "XW.Tile.PickAt", "当作鼠标在屏幕某处（视口像素），看对着哪一格；写「选」再当作点了一下。用法：XW.Tile.PickAt <x> <y> [选]", TilePickAt)
	XW_DEV_COMMAND(GXWDevTilePickCheck, "XW.Tile.PickCheck", "拾取自查：屏幕上看得见的格，从格心投到的像素拾取，看是不是回到同一格。用法：XW.Tile.PickCheck", TilePickCheck)
	XW_DEV_COMMAND(GXWDevHighlightRange, "XW.Highlight.Range", "试画一个范围高亮。用法：XW.Highlight.Range <格> <半径> [移动 | 攻击 | 放置 | 不可用 | 逐格]", HighlightRange)
	XW_DEV_COMMAND(GXWDevHighlightClear, "XW.Highlight.Clear", "清掉范围、逐格上色和选中。用法：XW.Highlight.Clear", HighlightClear)
	XW_DEV_COMMAND(GXWDevCapitalClick, "XW.Capital.Click", "选首都时当作点了一格（能建弹确认卡，不能建提示原因）。用法：XW.Capital.Click <格 | 推荐>", CapitalClick)
	XW_DEV_COMMAND(GXWDevCapitalConfirm, "XW.Capital.Confirm", "选首都的确认卡开着时当作点了「建城」。用法：XW.Capital.Confirm [城名=建议名]", CapitalConfirm)
	XW_DEV_COMMAND(GXWDevCapitalNext, "XW.Capital.Next", "选首都时镜头对到下一个推荐城址。用法：XW.Capital.Next", CapitalNext)
	XW_DEV_COMMAND(GXWDevUnitSelect, "XW.Unit.Select", "选中犹格文明的人：站在地图上的，或本国城里的（E-6a）；- = 取消。用法：XW.Unit.Select <人 | ->", UnitSelect)
	XW_DEV_COMMAND(GXWDevNewspaper, "XW.Newspaper", "Newspaper (E-10): no args = print the latest issue; <n> = print issue n; open [n] = open the panel; prev / next = page in the panel; close. Usage: XW.Newspaper [n | open [n] | prev | next | close]", NewspaperCmd)
	XW_DEV_COMMAND(GXWDevTextStatus, "XW.Text.Status", "Text tables (T-0): entries per language, and which keys the current language is missing. Usage: XW.Text.Status", TextStatus)
	XW_DEV_COMMAND(GXWDevTextLang, "XW.Text.Lang", "Text tables (T-0): switch the text-table language for this session (does not save the setting). Usage: XW.Text.Lang <zh-Hans | ja>", TextLang)
	XW_DEV_COMMAND(GXWDevGameOver, "XW.Dev.GameOver", "失败画面（E-9）：覆灭 / 苏醒 = 只弹画面看样子，不改世界；关 = 当作点了「留下来看地图」；不带参数打出画面内容。用法：XW.Dev.GameOver [覆灭 | 苏醒 | 关]", DevGameOver)
	XW_DEV_COMMAND(GXWDevKey, "XW.Dev.Key", "快捷键（E-8b）：当作按了这个键，走和键盘同一个处理函数。用法：XW.Dev.Key <T 星位图 | P 政令 | R 信条 | K 外交 | C 首都 | N 下一个没命令的人>", DevKey)
	XW_DEV_COMMAND(GXWDevSettings, "XW.Settings", "设置（E-8a）：大模型 开 / 关（存进设置文件、当场生效）；指引 开 / 关（这一局的新手指引）；不带参数打出现在的设置（密钥只说有没有、来自哪里）。用法：XW.Settings [大模型 开 | 大模型 关 | 指引 开 | 指引 关]", SettingsCmd)
	XW_DEV_COMMAND(GXWDevCityCraft, "XW.City.Craft", "打造弹窗（E-7f）：开 = 对选中的城（没选中选首都）当作点了产出页「挂：打造…」；装备 n = 选第 n 件装备（从 0 数）；换 n = 展开 / 收起第 n 件安抚物；选 n = 换上列表第 n 项；奇珍 n = 选第 n 种奇珍；确认 = 点「挂上」，打出结果和城市面板；不带参数 = 打出弹窗。用法：XW.City.Craft [开 | 装备 n | 换 n | 选 n | 奇珍 n | 确认]", CityCraft)
	XW_DEV_COMMAND(GXWDevUnitTrial, "XW.Unit.Trial", "闯关弹窗（E-6c2）：开 n = 按选中的人面板上第 n 个「闯关：神迹名…」（从 0 数），打开弹窗；人 n = 勾 / 取消第 n 个候选（0 是领队，不能取消）；确认 = 点「闯这一关」，打出结果和人物面板；不带参数 = 打出弹窗。用法：XW.Unit.Trial [开 n | 人 n | 确认]", UnitTrial)
	XW_DEV_COMMAND(GXWDevUnitPreach, "XW.Unit.Preach", "传教（E-6c1）：城 n = 按选中的人面板上第 n 个「传教：城名…」（从 0 数），打出确认卡；确认 = 点确认卡上的「开始传教」；中止 = 按「中止传教」；不带参数 = 打出人物面板。用法：XW.Unit.Preach [城 n | 确认 | 中止]", UnitPreach)
	XW_DEV_COMMAND(GXWDevUnitPromote, "XW.Unit.Promote", "晋升弹窗（E-6b）：开 = 对选中的人打开；换 n = 展开 / 收起第 n 件的列表（从 0 数）；选 n = 换上列表第 n 项；术式 n = 选第 n 条神赐术式；确认 = 点「晋升」（成功率不到 100% 时会弹确认框）；确认框 = 点确认框上的「晋升」。用法：XW.Unit.Promote [开 | 换 n | 选 n | 术式 n | 确认 | 确认框]", UnitPromote)
	XW_DEV_COMMAND(GXWDevUnitGear, "XW.Unit.Gear", "人物面板的装备槽（E-6a）：换 n = 展开 / 收起第 n 槽的列表（0 主手 / 1 副手 / 2 防具）· 选 n = 点列表第 n 项 · 脱 n。用法：XW.Unit.Gear [换 n | 选 n | 脱 n]", UnitGear)
	XW_DEV_COMMAND(GXWDevUnitSkill, "XW.Unit.Skill", "人物面板的术式槽（E-6a）：换 n = 展开 / 收起槽 n 的列表（1~4）· 选 n = 点列表第 n 项（从 0 数）· 卸 n。用法：XW.Unit.Skill [换 n | 选 n | 卸 n]", UnitSkill)
	XW_DEV_COMMAND(GXWDevUnitPreview, "XW.Unit.Preview", "当作鼠标停在一格上（选中人时画路径预览）。用法：XW.Unit.Preview <格>", UnitPreview)
	XW_DEV_COMMAND(GXWDevUnitGoTo, "XW.Unit.GoTo", "让选中的人走到一格（同右键单击：这回合走得到下移动，到不了下前往）。用法：XW.Unit.GoTo <格>", UnitGoTo)
	XW_DEV_COMMAND(GXWDevUnitAttack, "XW.Unit.Attack", "选中的人打一格的敌人或敌城（同右键敌人）。用法：XW.Unit.Attack <格>", UnitAttack)
	XW_DEV_COMMAND(GXWDevUnitPass, "XW.Unit.Pass", "选中的人空过（同空格）。用法：XW.Unit.Pass", UnitPass)
	XW_DEV_COMMAND(GXWDevEvents, "XW.Events", "列犹格文明现在的事件：种类、挡不挡、一句话、界面做好没有。用法：XW.Events", EventsList)
	XW_DEV_COMMAND(GXWDevTurnPress, "XW.Turn.Press", "当作按了回合条按钮（有挡的事件就跳过去，没有才结束回合；XW.Turn.Step 是强行结束）。用法：XW.Turn.Press", TurnPress)
	XW_DEV_COMMAND(GXWDevChildPick, "XW.Child.Pick", "亚当之子选人卡开着时当作选了第几个（从 0 数）。用法：XW.Child.Pick <n>", ChildPick)
	XW_DEV_COMMAND(GXWDevChildConfirm, "XW.Child.Confirm", "亚当之子选人卡开着时当作点了「就是他了」。用法：XW.Child.Confirm [名字]", ChildConfirm)
	XW_DEV_COMMAND(GXWDevYogSites, "XW.Yog.Sites", "列推荐的首都城址（城址分最高的几格）。用法：XW.Yog.Sites", YogSites)
	XW_DEV_COMMAND(GXWDevYogFound, "XW.Yog.Found", "开局选首都：犹格文明诞生，主角建城入城（只在新开一局还没选首都时有效）。用法：XW.Yog.Found <格 | 推荐> [城名]", YogFound)
	XW_DEV_COMMAND(GXWDevYogChildren, "XW.Yog.Children", "列亚当之子的候选。用法：XW.Yog.Children", YogChildren)
	XW_DEV_COMMAND(GXWDevYogChild, "XW.Yog.Child", "亚当孕育第一人：生下第几个候选（从 0 数），可改名。用法：XW.Yog.Child <n> [名字]", YogChild)
	XW_DEV_COMMAND(GXWDevStoryCheck, "XW.Story.Check", "列一个人现在能演哪些剧情的哪个角色位。用法：XW.Story.Check <人>", StoryCheck)

	#undef XW_DEV_COMMAND
}
