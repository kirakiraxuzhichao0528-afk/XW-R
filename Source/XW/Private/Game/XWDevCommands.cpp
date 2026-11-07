// Copyright Epic Games, Inc. All Rights Reserved.

#include "Engine/World.h"
#include "World/BuildingPosts.h"
#include "World/Dossier.h"
#include "World/Disasters.h"
#include "Misc/FileHelper.h"
#include "World/Era.h"
#include "World/Gaze.h"
#include "World/Modifiers.h"
#include "World/Spatial.h"
#include "World/Interests.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "World/Obedience.h"
#include "World/BattleState.h"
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
#include "Progress/ProgressTree.h"
#include "World/Commands.h"
#include "Story/StoryTable.h"
#include "Story/StoryEngine.h"
#include "World/YogStart.h"
#include "World/Edicts.h"
#include "World/Memorials.h"
#include "World/Policies.h"
#include "World/Factions.h"
#include "World/CityPlans.h"
#include "World/Authority.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Oracles.h"
#include "World/Chronicle.h"
#include "World/Sequence.h"
#include "Entity/SequenceTable.h"
#include "World/PlayerEvents.h"
#include "UI/SXWBargainCard.h"
#include "UI/XWMapHighlights.h"
#include "Render/XWMapRenderer.h"
#include "World/CivilizationBirth.h"
#include "World/Experience.h"
#include "World/Network.h"
#include "World/Bonds.h"
#include "World/Romance.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Loyalty.h"
#include "World/Combat.h"
#include "World/Serenity.h"
#include "World/Governor.h"
#include "World/Regime.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/AppeasementKinds.h"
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
#include "World/Exploration.h"
#include "World/ExplorationContent.h"
#include "Core/XWParams.h"
#include "World/UnitActions.h"
#include "World/Wonders.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Rules.h"
#include "World/LandmarkTypes.h"
#include "World/Church.h"
#include "World/DoctrineSites.h"
#include "World/XWWorld.h"
#include "World/WorldMap.h"
#include "Hex/HexGrid.h"
#include "Algo/Find.h"
#include "World/AIUtility.h"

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
			XW_DEV_LOG(TEXT("No game running in this level; this command only works in the game level"));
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
			XW_DEV_LOG(TEXT("No civilization #%d (%d in total)"), Index, Civs.Num());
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
			XW_DEV_LOG(TEXT("Bad city index (%d cities; see XW.Civ.Show <civ>)"), Cities.Num());
			return FCityHandle();
		}
		return Cities[FCString::Atoi(*Args[At])];
	}

	FPersonHandle ParsePerson(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At))
		{
			XW_DEV_LOG(TEXT("Missing person (name or #index)"));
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
		XW_DEV_LOG(TEXT("Person not found: %s"), *Arg);
		return FPersonHandle();
	}

	/** 交战中还没轮到他：提示现在轮到谁（ER-6-11d d2-a） */
	bool RequireTurn(const FXWWorld& World, FPersonHandle Who)
	{
		if (XWBattle::IsTurnOf(World, Who)) { return true; }
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, XWBattleState::FindZoneOf(World, Who)));
		if (Now)
		{
			XW_DEV_LOG(TEXT("%s is engaged and it is not their turn (now %s; see XW.Battle.Zones)"), Me ? *Me->Name : TEXT("?"), *Now->Name);
		}
		else
		{
			XW_DEV_LOG(TEXT("%s is engaged and their zone has finished this round; act next turn"), Me ? *Me->Name : TEXT("?"));
		}
		return false;
	}

	/** 中立构筑池的术式：Id（Skill.200097）或中文名（迫近）都认 */
	const FNeutralSkillDef* ParseNeutralSkill(const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At)) { XW_DEV_LOG(TEXT("Missing skill (Id or name)")); return nullptr; }
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
		{
			if (Def.Id.ToString() == Args[At] || Def.Name == Args[At]) { return &Def; }
		}
		XW_DEV_LOG(TEXT("Not in the neutral skill pool: %s"), *Args[At]);
		return nullptr;
	}

	/** 资源：Id（Iron）或中文名（铁）都认 */
	const FResourceDefinition* ParseResource(const FString& Arg)
	{
		for (const FResourceDefinition& R : XWResources::GetAll())
		{
			if (R.Name.ToString() == Arg || R.DisplayName == Arg) { return &R; }
		}
		XW_DEV_LOG(TEXT("No resource: %s"), *Arg);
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
		XW_DEV_LOG(TEXT("No district: %s"), *Arg);
		return false;
	}

	bool ParseYield(const FString& Arg, EYieldType& Out)
	{
		static const TCHAR* Ids[] = { TEXT("Food"), TEXT("Production"), TEXT("Gold"), TEXT("Science"),
			TEXT("Culture"), TEXT("Faith"), TEXT("Divinity") };
		static_assert(UE_ARRAY_COUNT(Ids) == (int32)EYieldType::Num, "sync this when EYieldType changes");
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			if (Arg == Ids[Index] || Arg == GetYieldName((EYieldType)Index)) { Out = (EYieldType)Index; return true; }
		}
		XW_DEV_LOG(TEXT("No yield: %s"), *Arg);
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
			XW_DEV_LOG(TEXT("Turn %d, %d civilizations:"), World.GetCurrentTurn(), Civs.Num());
			for (int32 Index = 0; Index < Civs.Num(); ++Index)
			{
				const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[Index]);
				const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civs[Index], ERegimeKind::Polity);
				XW_DEV_LOG(TEXT("  #%d %s | %d people | polity %s | %s"), Index, *Civ->Name, Civ->People.Num(),
					Polity ? *Polity->Id.ToString() : TEXT("none"), *DescribeTreasury(XWHoldings::GetAll(World, FHolder::Treasury(Civs[Index]))));
			}
			return;
		}

		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		XW_DEV_LOG(TEXT("%s | %d people | treasury %s"), *Civ->Name, Civ->People.Num(), *DescribeTreasury(XWHoldings::GetAll(World, FHolder::Treasury(CivHandle))));
		for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)   // 政体、宗教体制（5b）
		{
			const FRegimeDef* Def = XWRegime::GetCurrent(World, CivHandle, (ERegimeKind)K);
			XW_DEV_LOG(TEXT("  %s %s | cooldown %d"), GetRegimeKindId((ERegimeKind)K), Def ? *Def->Id.ToString() : TEXT("none"), XWRegime::GetCooldownLeft(World, CivHandle, (ERegimeKind)K));
		}
		for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
		{
			const FName Current = Civ->Progress.GetCurrentResearch((EProgressTree)Tree);
			XW_DEV_LOG(TEXT("  %s: researching %s"), GetProgressTreeName((EProgressTree)Tree),
				Current.IsNone() ? TEXT("—") : *Current.ToString());
		}

		// 点数库与术式图纸（ER-6-11a）
		{
			FString Points;
			TArray<FName> PointIds;
			Civ->Points.GetKeys(PointIds);
			PointIds.Sort(FNameLexicalLess());
			for (FName Id : PointIds) { Points += FString::Printf(TEXT("%s %.1f  "), *Id.ToString(), Civ->Points[Id]); }
			XW_DEV_LOG(TEXT("  points: %s"), Points.IsEmpty() ? TEXT("empty") : *Points);
			FString Stock;
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				const float N = Civ->GetStockpile(R.Name);
				if (N > 0.0f) { Stock += FString::Printf(TEXT("%s %.0f  "), *R.DisplayName, N); }
			}
			XW_DEV_LOG(TEXT("  stockpile (strategic, luxury): %s"), Stock.IsEmpty() ? TEXT("empty") : *Stock);
			XW_DEV_LOG(TEXT("  %d skill blueprints (in unlock order):"), Civ->SkillBlueprints.Num());
			for (int32 Index = 0; Index < Civ->SkillBlueprints.Num(); ++Index)
			{
				const FSkillBlueprint& B = Civ->SkillBlueprints[Index];
				const FNeutralSkillDef* Def = XWNeutralSkills::Find(B.Skill);
				XW_DEV_LOG(TEXT("    %d. %s %s (%s)%s"), Index + 1, Def ? GetSkillGradeName(Def->Grade) : TEXT("?"),
					Def ? *Def->Name : TEXT("no longer in the table"), *B.Skill.ToString(), B.bUnlocked ? TEXT(" | unlocked") : TEXT(" | locked"));
			}
		}

		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (int32 Index = 0; Index < Cities.Num(); ++Index)
		{
			const FCity* City = World.GetCities().Find(Cities[Index]);
			if (!City || City->Civilization != CivHandle) { continue; }

			const FPerson* Governor = World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City));
			XW_DEV_LOG(TEXT("  city #%d %s%s | population %d | center tile %d | governor %s"), Index, *City->Name,
				City->bIsCapital ? TEXT(" (capital)") : TEXT(""), City->GetPopulation(), City->CenterTile,
				Governor ? *Governor->Name : TEXT("vacant"));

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
				XW_DEV_LOG(TEXT("    %s (tile %d) specialists %d: %s"), GetDistrictTypeName(District->Type),
					District->TileIndex, District->Specialists.Num(), *Buildings);
			}
			for (const FActiveProject& Project : City->Projects)
			{
				const FProjectDef* Def = XWProject::Find(Project.ProjectId);
				XW_DEV_LOG(TEXT("    project: %s (%d / %d turns)"), Def ? *Def->DisplayName : *Project.ProjectId.ToString(),
					Project.TurnsDone, Def ? XWProject::GetTurns(World, Cities[Index], *Def) : 0);
			}
			for (const TPair<int32, FName>& Wonder : World.GetMap().GetConstructedWonders())
			{
				if (World.GetCities().GetTileOwner(Wonder.Key) != Cities[Index]) { continue; }
				const FWonderDef* Def = XWWonder::Find(Wonder.Value);
				XW_DEV_LOG(TEXT("    wonder: %s (tile %d)"), Def ? *Def->DisplayName : *Wonder.Value.ToString(), Wonder.Key);
			}
			for (const FProductionItem& Item : City->ProductionQueue)
			{
				XW_DEV_LOG(TEXT("    production queue: %s %.0f / %.0f"), *Item.Describe(), Item.AccumulatedProduction, Item.ProductionCost);
			}
		}
	}

	// --- XW.Doc（文书，第一版落地 L1c）------------------------------------------------
	/** 文书里一份怎么显示（说出口的话、心声、事实的状态） */
	void LogDoc(const FXWWorld& World, const FDocument& D)
	{
		FString Facts;
		for (const FDocFact& F : D.Facts) { Facts += FString::Printf(TEXT(" %s=%.0f/%.0f(%s)"), *F.Key.ToString(), F.TrueValue, F.StatedValue, GetFactStatusId(F.Status)); }
		XW_DEV_LOG(TEXT("  #%d %s turn %d%s | facts%s | truthful %d"), D.Id, *D.Kind.ToString(), D.Turn,
			D.Parent != INDEX_NONE ? *FString::Printf(TEXT(" (altered from #%d)"), D.Parent) : TEXT(""), *Facts, XWDocs::IsTruthful(D) ? 1 : 0);
		XW_DEV_LOG(TEXT("    said (%s):  %s"), GetWordingSourceId(D.Said.Source), *XWDocs::RenderSaid(World, D));
		XW_DEV_LOG(TEXT("    inner (%s): %s"), GetWordingSourceId(D.Inner.Source), *XWDocs::RenderInner(World, D));
	}

	/** 不带参数 = 最近 10 份；demo <人> <真实> <说出口> [True|Concealed|Deceived] = 写一份示范禀报；alter <Id> <改的人> <新的数> = 改写 */
	void Doc(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		const FString Op = Args.Num() >= 1 ? Args[0] : FString();
		if (Op == TEXT("demo") && Args.Num() >= 4)
		{
			FDocument D;
			D.Kind = TEXT("Demo");
			D.Speaker = FNetNode::Of(ParsePerson(*World, Args, 1));
			FDocFact& F = D.Facts.AddDefaulted_GetRef();
			F.Key = TEXT("Tribute");
			F.TrueValue = FCString::Atof(*Args[2]);
			F.StatedValue = FCString::Atof(*Args[3]);
			if (Args.Num() >= 5) { for (int32 I = 0; I < (int32)EFactStatus::Num; ++I) { if (Args[4] == GetFactStatusId((EFactStatus)I)) { F.Status = (EFactStatus)I; } } }
			D.Said.Source = EWordingSource::Template;
			D.Said.Key = TEXT("Doc.Demo.Report.Said");
			D.Inner.Source = EWordingSource::Template;
			D.Inner.Key = XWDocs::PickTemplateKey(D, TEXT("Doc.Demo.Report.Inner"));
			const int32 Id = XWDocs::Write(*World, MoveTemp(D));
			LogDoc(*World, *XWDocs::Find(*World, Id));
			return;
		}
		if (Op == TEXT("alter") && Args.Num() >= 4)
		{
			FDocFact Change;
			Change.Key = TEXT("Tribute");
			Change.StatedValue = FCString::Atof(*Args[3]);
			FDocText EditorInner;
			EditorInner.Source = EWordingSource::Template;
			EditorInner.Key = TEXT("Doc.Demo.Report.EditorInner");
			const int32 Id = XWDocs::Alter(*World, FCString::Atoi(*Args[1]), ParsePerson(*World, Args, 2), { Change }, FDocText(), EditorInner);
			if (const FDocument* D = XWDocs::Find(*World, Id)) { LogDoc(*World, *D); } else { XW_DEV_LOG(TEXT("No such document")); }
			return;
		}
		for (int32 I = FMath::Max(0, World->Documents.List.Num() - 10); I < World->Documents.List.Num(); ++I) { LogDoc(*World, World->Documents.List[I]); }
	}

	// --- XW.Errand（差事，第一版落地 L1b）---------------------------------------------
	/** 不带参数 = 列出全部差事；start <种类> <队长> [队员…] = 派一桩；progress <Id> <进度> = 推进度；abandon <Id> = 放弃 */
	void Errand(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		const FString Op = Args.Num() >= 1 ? Args[0] : FString();
		if (Op == TEXT("start") && Args.Num() >= 3)
		{
			FErrandOrder O;
			O.Kind = FName(*Args[1]);
			O.Leader = ParsePerson(*World, Args, 2);
			for (int32 I = 3; I < Args.Num(); ++I) { O.Members.Add(ParsePerson(*World, Args, I)); }
			FString Why;
			const int32 Id = XWErrands::Start(*World, O, &Why);
			XW_DEV_LOG(TEXT("%s"), Id == INDEX_NONE ? *(TEXT("Errand not started: ") + Why) : *FString::Printf(TEXT("Errand %d started"), Id));
			return;
		}
		if ((Op == TEXT("progress") && Args.Num() >= 3) || (Op == TEXT("abandon") && Args.Num() >= 2))
		{
			const int32 Id = FCString::Atoi(*Args[1]);
			if (Op == TEXT("abandon")) { XWErrands::Abandon(*World, Id); }
			else { XWErrands::AddProgress(*World, Id, FCString::Atof(*Args[2])); }
		}
		for (const FErrand& E : World->Errands.List)
		{
			const FPerson* Leader = World->GetEntities().FindPerson(E.Leader);
			XW_DEV_LOG(TEXT("  #%d %s | leader %s +%d | %s %s | progress %.1f (+%.1f/turn) | exposed %d (%.1f%%/turn) | turns %d-%d | rewards %d"),
				E.Id, *E.Kind.ToString(), Leader ? *Leader->Name : TEXT("?"), E.Members.Num(), GetErrandStatusId(E.Status), GetErrandGradeId(E.Grade),
				E.Progress, XWErrands::GetProgressPerTurn(*World, E), E.Exposures, XWErrands::GetExposureChance(*World, E), E.StartTurn, E.Deadline, E.Rewards.Num());
		}
	}

	// --- XW.Ledger（持有的账，第一版落地 L1a）---------------------------------------
	/** 不带参数 = 对账（人、城、国库的余额之和对不对得上和外面的进出）；[civ] = 再打那国国库的余额与最近 20 笔流水 */
	void Ledger(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		FString Detail;
		const float Worst = XWHoldings::Audit(*World, &Detail);
		XW_DEV_LOG(TEXT("Ledger audit: worst gap %.4f | %s"), Worst, *Detail);
		if (Args.Num() == 0) { return; }
		if (Args[0] == TEXT("cities"))   // 第一版落地 L4：每座城一年的金币进出（按事由），定上交比例与俸禄用
		{
			TArray<FString> Lines;
			XWHoldings::DescribeCities(*World, Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : INDEX_NONE, Lines);
			for (const FString& L : Lines) { XW_DEV_LOG(TEXT("%s"), *L); }
			return;
		}

		const FHolder Treasury = FHolder::Treasury(ParseCiv(*World, Args, 0));
		XW_DEV_LOG(TEXT("Treasury: %s"), *DescribeTreasury(XWHoldings::GetAll(*World, Treasury)));
		TArray<const FLedgerEntry*> Mine;
		XWHoldings::ForEachEntry(*World, [&Mine, Treasury](const FLedgerEntry& E) { if (E.From == Treasury || E.To == Treasury) { Mine.Add(&E); } });
		for (int32 I = FMath::Max(0, Mine.Num() - 20); I < Mine.Num(); ++I)
		{
			const FLedgerEntry& E = *Mine[I];
			XW_DEV_LOG(TEXT("  year %d (turns %d-%d) %s %s %.1f x%d | %s"), E.Year, E.FirstTurn, E.LastTurn,
				E.To == Treasury ? TEXT("in ") : TEXT("out"), GetYieldId(E.Yield), E.Amount, E.Count, *E.Reason.ToString());
		}
	}

	// --- XW.Yield.Add ------------------------------------------------------------

	void YieldAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Yield.Add <yield> <amount> [civ]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		EYieldType Yield;
		if (!ParseYield(Args[0], Yield)) { return; }
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 2);
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		XWHoldings::Earn(World, FHolder::Treasury(CivHandle), Yield, FCString::Atof(*Args[1]), TEXT("Dev"));
		XW_DEV_LOG(TEXT("%s treasury: %s"), *Civ->Name, *DescribeTreasury(XWHoldings::GetAll(World, FHolder::Treasury(CivHandle))));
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
			XW_DEV_LOG(TEXT("%s (%s): direction %s"), GetProgressTreeName((EProgressTree)Tree), *Civ->Name, Civ->Progress.Direction[Tree].IsNone() ? TEXT("-") : *Civ->Progress.Direction[Tree].ToString());
			for (FName Id : Ids)
			{
				const FProgressNode* Node = Trees.FindNode(Id);
				const bool bDone = Civ->Progress.HasResearched(Id);
				const bool bCan = !bDone && XWProgress::CanResearch(Id, Civ->Progress, Trees) == EResearchResult::Ok;
				const bool bOffered = Civ->Progress.Offer[Tree].Contains(Id);   // 这一手（L2a-4）
				XW_DEV_LOG(TEXT("  %s %s (%s)"), bDone ? TEXT("[done]") : bOffered ? TEXT("[offered]") : (bCan ? TEXT("[not drawn]") : TEXT("[locked]")),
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
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Progress.Grant <node Id | all> [civ] (prerequisites included)")); return; }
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
			if (!Trees.FindNode(FName(*Args[0]))) { XW_DEV_LOG(TEXT("No node: %s"), *Args[0]); return; }
			GrantWithPrereqs(Civ->Progress, Trees, FName(*Args[0]), Count);
		}

		World.RefreshKnowledge(CivHandle);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s unlocked %d nodes (the AI switches government next turn)"), *Civ->Name, Count);
	}

	// --- XW.Era（重做落地 3a）------------------------------------------------------

	void EraCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() >= 1)
		{
			EEra Era = EEra::Ancient;
			if (!XWData::FindEnumByName(Args[0], &GetEraId, Era)) { XW_DEV_LOG(TEXT("Usage: XW.Era [Ancient | Classical | Steam | Gods]")); return; }
			XW_DEV_LOG(TEXT("Enter %s: %s"), GetEraId(Era), XWEra::Enter(World, Era, FPersonHandle()) ? TEXT("ok") : TEXT("not later than now"));
		}
		for (int32 E = 0; E < (int32)EEra::Num; ++E)
		{
			XW_DEV_LOG(TEXT("%s %s | entered turn %d by %s"), World.Era.Current == (EEra)E ? TEXT("*") : TEXT(" "), GetEraId((EEra)E), World.Era.EnteredTurn[E],
				World.Era.EnteredByName[E].IsEmpty() ? TEXT("-") : *World.Era.EnteredByName[E]);
		}
	}

	// --- XW.Posts（建筑岗位，3d-4）--------------------------------------------------------
	// 各城每个岗位上的人、熟练、熟手、师父；末尾一行全世界合计（长跑后核对岗位规则有没有起作用）

	void PostsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		TArray<FString> Lines;
		XWBuildingPosts::Describe(*World, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("[XW.Posts] %s"), *Line); }
	}

	// --- XW.City.Pacify（第 5 步 5k）------------------------------------------------

	void CityPacify(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.City.Pacify <city> <Conciliate|Suppress|Edify>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Pacify: %s"), GetPacifyResultName(XWLoyalty::Pacify(World, CityHandle, FName(*Args[1]))));
		Mode->RefreshViewForDev();
	}

	// --- XW.Church.Affinity（第 5 步 5m）------------------------------------------------

	void ChurchAffinityCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		TArray<FString> Lines;
		XWChurch::DescribeAffinity(*World, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("[XW.Church.Affinity] %s"), *Line); }
	}

	// --- XW.Church.PlaceStats（第 5 步 5j 教义场所）---------------------------------------

	void ChurchPlaceStatsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		TArray<FString> Lines;
		XWDoctrineSites::DescribePlaceStats(*World, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("[XW.Church.PlaceStats] %s"), *Line); }
	}

	// --- XW.Gaze（重做落地 3c-2a）------------------------------------------------------

	void GazeCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Gaze <person> [pathway] (each god's gaze on him, whether gazed, his boons and primal-desire readings; with a pathway Id, that god gazes on him now)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		if (Args.Num() >= 2)   // 强制注视（3c-2b）
		{
			FGodHandle Target;
			World.GetGods().ForEachGod([&Target, &Args](FGodHandle H, const FGod& G) { if (G.Pathway.ToString() == Args[1]) { Target = H; } });
			if (!Target.IsSet()) { XW_DEV_LOG(TEXT("No god with pathway %s (e.g. Path.Deep)"), *Args[1]); return; }
			XW_DEV_LOG(TEXT("Force gaze: %s"), XWGaze::ForceGaze(World, Target, Who) ? TEXT("ok") : TEXT("already gazed"));
		}
		World.GetGods().ForEachGod([&World, Who](FGodHandle H, const FGod& G)
		{
			const float V = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Gaze"), FNetNode::Of(Who));
			XW_DEV_LOG(TEXT("%s (%s): gaze %.1f%s"), *G.Name, *G.Pathway.ToString(), V, XWGaze::IsGazedBy(World, H, Who) ? TEXT(" | GAZED") : TEXT(""));
		});
		if (const FPerson* P = World.GetEntities().FindPerson(Who))
		{
			TArray<FString> Boons;
			for (FName B : P->Boons) { Boons.Add(B.ToString()); }
			XW_DEV_LOG(TEXT("Boons: %s | Str %.1f End %.1f Int %.1f Agi %.1f"), Boons.Num() ? *FString::Join(Boons, TEXT(", ")) : TEXT("-"),
				P->GetEffectiveAttribute(EAttribute::Strength), P->GetEffectiveAttribute(EAttribute::Endurance), P->GetEffectiveAttribute(EAttribute::Intelligence), P->GetEffectiveAttribute(EAttribute::Agility));
		}
		for (const FInterestDef& D : XWInterests::GetAll())
		{
			if (D.Category != EInterestCategory::PrimalDesire) { continue; }
			XW_DEV_LOG(TEXT("  %s: %.1f"), *D.Id.ToString(), XWGaze::GetReading(World, Who, D.Reading));
		}
	}

	// --- XW.Mod（骨架-效果，2026-10-19）------------------------------------------------------
	// 调试用提供方：XW.Mod.Add 挂上的条目（不进存档），用来核对条目写法、条件、叠加

	struct FDevModifier
	{
		FModifierTarget Target;
		FModifierHit Hit;
	};
	TArray<FDevModifier>& DevModifiers() { static TArray<FDevModifier> A; return A; }

	bool SameModifierTarget(const FModifierTarget& A, const FModifierTarget& B)
	{
		return A.Scope == B.Scope && A.Tile == B.Tile && A.City == B.City && A.Civ == B.Civ && A.Person == B.Person;
	}

	void DevModifierProvider(const FXWWorld&, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		for (const FDevModifier& M : DevModifiers()) { if (SameModifierTarget(M.Target, Target) && Query.Wants(M.Hit.Entry.Effect)) { Out.Add(M.Hit); } }
	}

	FXWModifierProviderRegistrar GDevModifierProvider(&DevModifierProvider);

	/** <tile|city|civ|person|world> [对象] → 读谁；Next = 用掉了几个参数 */
	bool ParseModifierTarget(const FXWWorld& World, const TArray<FString>& Args, FModifierTarget& Out, int32& Next)
	{
		if (Args.Num() < 1) { return false; }
		const FString Kind = Args[0].ToLower();
		if (Kind == TEXT("world")) { Out = FModifierTarget::OfWorld(); Next = 1; return true; }
		if (Args.Num() < 2) { return false; }
		Next = 2;
		if (Kind == TEXT("tile")) { Out = FModifierTarget::OfTile(FCString::Atoi(*Args[1])); return true; }
		if (Kind == TEXT("city")) { const FCityHandle H = ParseCity(World, Args, 1); Out = FModifierTarget::OfCity(H); return H.IsSet(); }
		if (Kind == TEXT("civ")) { const FCivilizationHandle H = ParseCiv(World, Args, 1); Out = FModifierTarget::OfCiv(H); return H.IsSet(); }
		if (Kind == TEXT("person")) { const FPersonHandle H = ParsePerson(World, Args, 1); Out = FModifierTarget::OfPerson(H); return H.IsSet(); }
		return false;
	}

	void ModCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FModifierTarget Target;
		int32 Next = 0;
		if (!ParseModifierTarget(World, Args, Target, Next) || !Args.IsValidIndex(Next))
		{
			XW_DEV_LOG(TEXT("Usage: XW.Mod <tile|city|civ|person|world> [target] <effect> (final value of a modifier effect and every source; effects in ModifierEffects.csv)"));
			return;
		}
		TArray<FString> Lines;
		XWModifiers::Explain(World, Target, FName(*Args[Next]), Lines);
		for (const FString& L : Lines) { XW_DEV_LOG(TEXT("%s"), *L); }
	}

	void ModAddCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FModifierTarget Target;
		int32 Next = 0;
		if (!ParseModifierTarget(World, Args, Target, Next) || !Args.IsValidIndex(Next))
		{
			XW_DEV_LOG(TEXT("Usage: XW.Mod.Add <tile|city|civ|person|world> [target] <entries> (e.g. XW.Mod.Add city X Yield.Food +2 | HasDistrict:HolySite ; Serenity 1 | Capital); debug only, not saved"));
			return;
		}
		FString Text;
		for (int32 I = Next; I < Args.Num(); ++I) { Text += Args[I] + TEXT(" "); }
		TArray<FModifierEntry> Entries;
		FString Why;
		if (!XWModifiers::ParseEntries(Text, Entries, Why)) { XW_DEV_LOG(TEXT("Parse error: %s"), *Why); return; }
		for (const FModifierEntry& E : Entries)
		{
			FDevModifier M;
			M.Target = Target;
			M.Hit.SourceKind = TEXT("Dev");
			M.Hit.SourceId = TEXT("Dev");
			M.Hit.SourceName = TEXT("XW.Mod.Add");
			M.Hit.Entry = E;
			DevModifiers().Add(M);
		}
		XW_DEV_LOG(TEXT("Added %d entries (%d in total)"), Entries.Num(), DevModifiers().Num());
	}

	void ModClearCmd(const TArray<FString>&)
	{
		XW_DEV_LOG(TEXT("Cleared %d debug modifier entries"), DevModifiers().Num());
		DevModifiers().Reset();
	}

	// --- XW.Range（骨架-空间，2026-10-19）------------------------------------------------------

	void RangeCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() < 2)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Range <range Id | Hex:N | Cliff:N | Walk:N | Adjacent:1> <tile index | city:N> (tiles, people and cities within, with distances; ranges in Ranges.csv)"));
			return;
		}
		FRangeDef R;
		FString Kind, Num;
		if (Args[0].Split(TEXT(":"), &Kind, &Num))
		{
			if (!XWData::FindEnumByName(Kind, &GetSpatialDistanceId, R.Distance) || !Num.IsNumeric()) { XW_DEV_LOG(TEXT("Bad range %s"), *Args[0]); return; }
			R.Id = FName(*Args[0]);
			R.Radius = FCString::Atoi(*Num);
		}
		else if (const FRangeDef* Def = XWSpatial::FindRange(FName(*Args[0]))) { R = *Def; }
		else { XW_DEV_LOG(TEXT("No range %s in Ranges.csv"), *Args[0]); return; }
		int32 Center = FCString::Atoi(*Args[1]);
		if (Args[1].StartsWith(TEXT("city:")))   // 中心写 city:<城序号> = 那座城的市中心
		{
			const FCityHandle CH = ParseCity(World, TArray<FString>{ Args[1].Mid(5) }, 0);
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { return; }
			Center = City->CenterTile;
		}
		else if (Args[1].StartsWith(TEXT("cliff:")))   // cliff:<城序号> = 离那座城最近、挨着断崖（相邻高度层差 >= 2）的陆地格
		{
			const FCityHandle CH = ParseCity(World, TArray<FString>{ Args[1].Mid(6) }, 0);
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { return; }
			TArray<int32> Spiral;
			World.GetGrid().GetSpiral(City->CenterTile, 30, Spiral);
			Center = INDEX_NONE;
			for (int32 T : Spiral)
			{
				const int32 Tier = World.GetMap().GetTerrace(T).Tier;
				if (Tier < 0) { continue; }
				TArray<int32> Ns;
				World.GetGrid().GetNeighbors(T, Ns);
				if (Ns.ContainsByPredicate([&World, Tier](int32 N) { return FMath::Abs(World.GetMap().GetTerrace(N).Tier - Tier) >= 2; })) { Center = T; break; }
			}
			if (Center == INDEX_NONE) { XW_DEV_LOG(TEXT("No cliff within 30 tiles")); return; }
		}
		TArray<FSpatialTileHit> Tiles;
		XWSpatial::GetTilesWithin(World, Center, R.Radius, R.Distance, Tiles);
		const int32 W = World.GetGrid().GetWidth();
		TMap<int32, int32> PerRing;
		for (const FSpatialTileHit& H : Tiles) { PerRing.FindOrAdd(H.Distance)++; }
		FString Rings;
		for (int32 D = 0; D <= R.Radius + 8; ++D) { if (const int32* N = PerRing.Find(D)) { Rings += FString::Printf(TEXT(" d%d=%d"), D, *N); } }
		XW_DEV_LOG(TEXT("%s (%s, radius %d, falloff %s) around %d (%d, %d), tier %d: %d tiles |%s"), *R.Id.ToString(), GetSpatialDistanceId(R.Distance), R.Radius,
			GetSpatialFalloffId(R.Falloff), Center, Center % W, Center / W, (int32)World.GetMap().GetTerrace(Center).Tier, Tiles.Num(), *Rings);
		FString List;
		for (const FSpatialTileHit& H : Tiles)
		{
			List += FString::Printf(TEXT(" %d(%d,%d)t%d:d%d"), H.Tile, H.Tile % W, H.Tile / W, (int32)World.GetMap().GetTerrace(H.Tile).Tier, H.Distance);
			if (List.Len() > 900) { List += TEXT(" ..."); break; }
		}
		XW_DEV_LOG(TEXT("tiles:%s"), *List);
		TArray<FSpatialPersonHit> People;
		XWSpatial::GetPeopleWithin(World, Center, R.Radius, R.Distance, People);
		FString PL;
		for (const FSpatialPersonHit& P : People) { const FPerson* Who = World.GetEntities().FindPerson(P.Person); PL += FString::Printf(TEXT(" %s:d%d"), Who ? *Who->Name : TEXT("?"), P.Distance); }
		TArray<FSpatialCityHit> Cities;
		XWSpatial::GetCitiesWithin(World, Center, R.Radius, R.Distance, Cities);
		FString CL;
		for (const FSpatialCityHit& C : Cities) { const FCity* City = World.GetCities().Find(C.City); CL += FString::Printf(TEXT(" %s:d%d"), City ? *City->Name : TEXT("?"), C.Distance); }
		XW_DEV_LOG(TEXT("people:%s | cities:%s"), PL.IsEmpty() ? TEXT(" -") : *PL, CL.IsEmpty() ? TEXT(" -") : *CL);
	}

	// --- XW.District / XW.Build --------------------------------------------------

	void PlaceDistrict(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.District <city> <district> [tile] (without a tile, the first valid tile in the territory)")); return; }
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
			if (Tile == INDEX_NONE) { XW_DEV_LOG(TEXT("%s has no tile in its territory for %s"), *City->Name, GetDistrictTypeName(Type)); return; }
		}

		const EDistrictPlacementResult Result = World.CanPlaceDistrict(CityHandle, Tile, Type);
		if (Result != EDistrictPlacementResult::Ok)
		{
			XW_DEV_LOG(TEXT("Tile %d cannot take %s: %s"), Tile, GetDistrictTypeName(Type), GetPlacementResultName(Result));
			return;
		}
		World.PlaceDistrict(CityHandle, Tile, Type);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s built at tile %d: %s"), *City->Name, Tile, GetDistrictTypeName(Type));
	}

	void Build(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Build <city> <building Id> (built at once, free)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		const FBuildingDef* Def = XWBuilding::Find(FName(*Args[1]));
		if (!City) { return; }
		if (!Def) { XW_DEV_LOG(TEXT("No building: %s"), *Args[1]); return; }

		const FDistrictHandle District = FindDistrictOf(World, CityHandle, Def->RequiredDistrict);
		if (!District.IsSet())
		{
			XW_DEV_LOG(TEXT("%s has no %s; use XW.District first"), *City->Name, GetDistrictTypeName(Def->RequiredDistrict));
			return;
		}
		const EBuildingPlacementResult Result = World.GetDistricts().CanAddBuilding(District, Def->Id);
		if (Result != EBuildingPlacementResult::Ok)
		{
			XW_DEV_LOG(TEXT("Cannot build %s: %s"), *Def->DisplayName, GetBuildingResultName(Result));
			return;
		}
		World.GetDistricts().AddBuilding(District, Def->Id);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s built %s"), *City->Name, *Def->DisplayName);
	}

	// --- XW.Project.Start / Stop -------------------------------------------------

	void ProjectStart(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Project.Start <city> <project Id> (Sacrifice / HiddenOracle / SkillResearch; crafting uses XW.Craft)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		const EProjectResult Result = XWProject::Start(World, City, FName(*Args[1]));
		XW_DEV_LOG(TEXT("Start project %s: %s"), *Args[1], XWProject::GetResultName(Result));
	}

	void ProjectStop(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Project.Stop <city> <project Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		XW_DEV_LOG(TEXT("Stop project %s: %s"), *Args[1],
			XWProject::Stop(World, City, FName(*Args[1])) ? TEXT("stopped") : TEXT("not running"));
	}

	// --- XW.Skill.Give / First / Equip / Unequip（ER-6-11a）-------------------------

	void SkillGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Give <skill> [civ] [unlock] (gives a blueprint; \"unlock\" also unlocks it)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 0);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 1));
		if (!Def || !Civ) { return; }

		const bool bAdded = XWSkillResearch::AddBlueprint(*Civ, Def->Id);
		const bool bUnlock = Args.Num() > 2 && Args[2] == TEXT("unlock");
		if (bUnlock)
		{
			for (FSkillBlueprint& B : Civ->SkillBlueprints) { if (B.Skill == Def->Id) { B.bUnlocked = true; } }
		}
		XW_DEV_LOG(TEXT("%s %s blueprint %s%s"), *Civ->Name, bAdded ? TEXT("got") : TEXT("already had"), *Def->Name,
			bUnlock ? TEXT(", unlocked") : TEXT(""));
	}

	void SkillFirst(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Skill.First <skill> [civ] (move to the front of the locked ones so it unlocks first)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 0);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 1));
		if (!Def || !Civ) { return; }
		XW_DEV_LOG(TEXT("%s %s: %s"), *Civ->Name, *Def->Name,
			XWSkillResearch::MoveToFront(*Civ, Def->Id) ? TEXT("moved to the front") : TEXT("not moved: no such blueprint, or already unlocked"));
	}

	void SkillEquip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Equip <person> <skill> [slot=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 1);
		if (!Person.IsSet() || !Def) { return; }
		const int32 Slot = (Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1) - 1;
		const ESkillSlotResult Result = XWSkillSlots::Equip(World, Person, Slot, Def->Id);
		XW_DEV_LOG(TEXT("%s slot %d equip %s: %s"), *Args[0], Slot + 1, *Def->Name, XWSkillSlots::GetResultName(Result));
	}

	void SkillUnequip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Unequip <person> [slot=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		const int32 Slot = (Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1) - 1;
		XW_DEV_LOG(TEXT("%s slot %d: %s"), *Args[0], Slot + 1,
			XWSkillSlots::Unequip(World, Person, Slot) ? TEXT("removed") : TEXT("already empty (or bad slot)"));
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
		XW_DEV_LOG(TEXT("%s capital vault, %d items:"), *World.GetEntities().FindCivilization(CivH)->Name, Items.Num());
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			const FItemInstance* It = World.Items.Find(Items[Index]);
			XW_DEV_LOG(TEXT("  #%d %s%s"), Index, *XWItems::Describe(World, Items[Index]),
				It && It->StoredReason > 0.0f ? *FString::Printf(TEXT(" | reason %.0f"), It->StoredReason) : TEXT(""));
		}
	}

	void Craft(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 4)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Craft <city> <equipment Id> <luxury> <#appeasement...> [strategic...] (appeasements by #index from XW.Vault)"));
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
				if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("Capital vault has no %s (see XW.Vault for indexes)"), *Args[i]); return; }
				Order.Appeasements.Add(Vault[N]);
			}
			else if (const FResourceDefinition* S = ParseResource(Args[i])) { Order.Strategics.Add(S->Name); }
			else { return; }
		}
		const EProjectResult Result = XWProject::Start(World, City, TEXT("Craft"), &Order);
		if (Result == EProjectResult::Ok)
		{
			XW_DEV_LOG(TEXT("Craft %s: ok, tier %s, %.0f gold charged on completion"), *Args[1],
				GetGearTierId(XWCrafting::GetGearTier(World, Order)), XWCrafting::GetGoldCost(Order.Equipment));
			return;
		}
		// 单子不对时说清是哪一条
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(City, Districts);
		FDistrictHandle Camp;
		for (FDistrictHandle H : Districts) { if (XWCrafting::CanCraftAt(World, H)) { Camp = H; } }
		XW_DEV_LOG(TEXT("Craft %s: %s%s"), *Args[1], XWProject::GetResultName(Result),
			Result == EProjectResult::BadCraftOrder ? *FString::Printf(TEXT("——%s"), XWCrafting::GetCheckName(XWCrafting::Check(World, City, Camp, Order))) : TEXT(""));
	}

	void EquipCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Equip <person> <#equipment> (index from XW.Vault)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		TArray<FItemHandle> Vault;
		VaultOf(World, P->Civilization, Vault);
		const int32 N = Args[1].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[1].Mid(1)) : INDEX_NONE;
		if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("Capital vault has no %s (see XW.Vault for indexes)"), *Args[1]); return; }
		const FString Name = XWItems::Describe(World, Vault[N]);
		XW_DEV_LOG(TEXT("%s equips %s: %s"), *P->Name, *Name, XWEquip::GetResultName(XWEquip::Equip(World, Who, Vault[N])));
	}

	void UnequipCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Unequip <person> <Weapon | Armor>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		EEquipSlot Slot;
		if (!Who.IsSet()) { return; }
		if (!XWData::FindEnumByName(Args[1], &GetEquipSlotId, Slot)) { XW_DEV_LOG(TEXT("Slot must be Weapon / Armor")); return; }
		XW_DEV_LOG(TEXT("%s unequips %s: %s"), *Args[0], *Args[1], XWEquip::GetResultName(XWEquip::Unequip(World, Who, Slot)));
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
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("This civilization has no capital")); return; }
		// 种类：第 3 个参数（名字或 Id），不写取种类表第一种（ER-6-11g pre-1）
		const FAppeasementKindDef* Kind = Args.IsValidIndex(2) ? XWAppeasementKinds::Find(FName(*Args[2])) : nullptr;
		if (!Kind && XWAppeasementKinds::GetAll().Num() > 0) { Kind = &XWAppeasementKinds::GetAll()[0]; }
		if (!Kind) { XW_DEV_LOG(TEXT("The kind table is empty")); return; }
		const FName Source = Kind->Id;
		FItemInstance Item = XWAppeasement::MakeAtTier(Source, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("Capital vault got one %s"), *XWItems::Describe(World, H));
	}

	/** 往首都库塞一件凡品装备（四维按普通安抚物算、不凝固理性，走查库页用，玩家介入 E-7c） */
	void EquipmentGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Equipment.Give <equipment Id> [civ] (Common tier, into the capital vault)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FEquipmentDef* Def = XWEquipment::Find(FName(*Args[0]));
		if (!Def) { XW_DEV_LOG(TEXT("No such equipment: %s (Ids in Equipment.csv)"), *Args[0]); return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(ParseCiv(World, Args, 1));
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("This civilization has no capital")); return; }
		FItemInstance Item;
		Item.DefId = Def->Id;
		Item.Tier = 0;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Item.EquipmentBonus[A] = Def->Bonus[A] * World.EquipmentParams.TierMultiplier[0]; }
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("Capital vault got one %s"), *XWItems::Describe(World, H));
	}

	void StockAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Stock.Add <resource> <units> [civ] (strategic or luxury)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FResourceDefinition* R = ParseResource(Args[0]);
		FCivilization* Civ = World.GetEntities().FindCivilization(ParseCiv(World, Args, 2));
		if (!R || !Civ) { return; }
		Civ->ResourceStockpile.FindOrAdd(R->Name) += FCString::Atof(*Args[1]);
		XW_DEV_LOG(TEXT("%s %s stock %.0f"), *Civ->Name, *R->DisplayName, Civ->GetStockpile(R->Name));
	}

	// --- XW.Attack / Attack.Targets / Execute / Rescue（ER-6-11d d1-f）--------------

	void AttackCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Attack <person> <attack tile | -> [skill target tiles...] (- = active skill only)")); return; }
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
			for (FName Id : Ids) { const FNeutralSkillDef* D = XWNeutralSkills::Find(Id); Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + (D ? D->Name : Id.ToString()); }
			return Out;
		};
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		FString Detail;
		if (Report.Fired.Num() > 0) { Detail += TEXT(" | fired ") + SkillNames(Report.Fired); }
		if (Report.Prepared.Num() > 0) { Detail += TEXT(" | prepared ") + SkillNames(Report.Prepared); }
		if (Target) { Detail += FString::Printf(TEXT(" | basic attack %s %.1f, divinity left %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT(", downed") : TEXT("")); }
		if (Report.CoveredBy.IsSet()) { Detail += TEXT(" (blocked by cover)"); }
		if (Report.CounterDamage > 0.0f) { Detail += FString::Printf(TEXT(" | countered %.1f"), Report.CounterDamage); }
		for (const FString& Note : World.MonsterDeathNotes) { Detail += TEXT(" | ") + Note; }   // 打死怪物与掉落（d4-b）
		if (const FCity* Taken = World.GetCities().Find(Report.Captured)) { Detail += FString::Printf(TEXT(" | defenses emptied, captured %s (can XW.City.Raze this turn)"), *Taken->Name); }
		XW_DEV_LOG(TEXT("%s attacks: %s%s"), *Args[0], XWCombat::GetAttackResultName(Result), *Detail);
		Mode->RefreshViewForDev();
	}

	void AttackTargets(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Attack.Targets <person> (lists enemies in and out of range)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		if (!Me) { return; }
		if (!Me->IsOnMap()) { XW_DEV_LOG(TEXT("%s is not on the map (people in a city do not attack)"), *Me->Name); return; }
		const int32 Range = XWEquip::GetWeaponRange(World, Who);
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Disk;
		Grid.GetSpiral(Me->TileIndex, Range + 3, Disk);
		XW_DEV_LOG(TEXT("%s at tile %d, range %d, %d attacks this turn:"), *Me->Name, Me->TileIndex, Range, Me->AttacksLeft);
		int32 Shown = 0;
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Who || !XWCombat::AreHostile(World, *Me, *P)) { continue; }
				const int32 D = Grid.GetDistance(Me->TileIndex, T);
				const TCHAR* Why = !P->IsStanding() ? TEXT("downed (execute from the same tile)")
					: D > Range ? TEXT("out of range")
					: (Range <= 1 && FMath::Abs(World.GetMap().GetTerrace(T).Tier - World.GetMap().GetTerrace(Me->TileIndex).Tier) >= 2) ? TEXT("cliff, melee cannot reach")
					: TEXT("can attack");
				XW_DEV_LOG(TEXT("  tile %d %s distance %d: %s"), T, *P->Name, D, Why);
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
			XW_DEV_LOG(TEXT("  tile %d city %s distance %d: %s | wall reduction %.0f%%, you ignore %.0f%%"), City->CenterTile, *City->Name, D,
				!Def ? TEXT("defenses empty") : D > XWCombat::GetAttackRange(World, Who) ? *FString::Printf(TEXT("out of range (defender %s)"), *Def->Name) : *FString::Printf(TEXT("can attack (defender %s divinity %.1f)"), *Def->Name, Def->GetHeldDivinity()),
				XWCityDefense::GetWallReduction(World, C) * 100.0f, XWCityDefense::GetSiegeIgnore(World, Who) * 100.0f);
			++Shown;
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  no enemies nearby")); }
	}

	void ExecuteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Execute <person> <downed person> (same tile)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !RequireTurn(World, Who)) { return; }
		XW_DEV_LOG(TEXT("%s executes %s: %s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(XWCombat::ExecuteFallen(World, Who, Fallen)));
		Mode->RefreshViewForDev();
	}

	void RescueCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Rescue <person> <downed person> (same tile)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !RequireTurn(World, Who)) { return; }
		FCityHandle To;
		const EFallenActionResult Result = XWCombat::RescueFallen(World, Who, Fallen, &To);
		const FCity* City = World.GetCities().Find(To);
		XW_DEV_LOG(TEXT("%s rescues %s: %s%s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(Result),
			City ? *FString::Printf(TEXT(", sent back to %s"), *City->Name) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Raze（ER-6-11d d3-d）------------------------------------------------

	void CityRaze(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Raze <city> (only on the capture turn, not a capital)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Raze: %s"), XWCityDefense::GetRazeResultName(XWCityDefense::Raze(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Attack（ER-6-11d d3-b）----------------------------------------------

	void CityAttack(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.City.Attack <city> <tile> [skill target tiles...] (the city defender attacks from the center; needs walls, once per turn)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FPersonHandle Shooter = XWCityDefense::GetShooter(World, CityHandle);
		if (!Shooter.IsSet()) { XW_DEV_LOG(TEXT("City %s has no defender (defenses empty)"), *City->Name); return; }
		if (!RequireTurn(World, Shooter)) { return; }
		XWCombat::FActOrder Order;
		Order.AsCity = CityHandle;
		Order.AttackTile = FCString::Atoi(*Args[1]);
		for (int32 I = 2; I < Args.Num(); ++I) { Order.SkillTiles.Add(FCString::Atoi(*Args[I])); }
		XWCombat::FActReport Report;
		const EAttackResult Result = XWCombat::Act(World, Shooter, Order, &Report);
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		XW_DEV_LOG(TEXT("City %s (defender %s) attacks: %s%s"), *City->Name, *World.GetEntities().FindPerson(Shooter)->Name, XWCombat::GetAttackResultName(Result),
			Target ? *FString::Printf(TEXT(" | hit %s %.1f, divinity left %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT(", downed") : TEXT("")) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.Battle.Zones / Pass（ER-6-11d d2-a）--------------------------------------

	void BattleZones(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		if (World.BattleZones.Num() == 0) { XW_DEV_LOG(TEXT("No battle zones (nobody engaged)")); return; }

		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
		{
			const FBattleZone& Zone = World.BattleZones[Z];
			const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
			XW_DEV_LOG(TEXT("zone %d | %d people | %s"), Z, Zone.Order.Num(),
				Now ? *FString::Printf(TEXT("now %s"), *Now->Name) : TEXT("round finished"));
			for (int32 I = 0; I < Zone.Order.Num(); ++I)
			{
				const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
				if (!P) { XW_DEV_LOG(TEXT("  %d. (gone)"), I + 1); continue; }
				float Total = 0.0f;
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Total += P->GetEffectiveAttribute((EAttribute)A); }
				const TCHAR* State = I < Zone.Cursor ? TEXT("acted") : I == Zone.Cursor ? TEXT("> acting") : TEXT("waiting");
				if (const FCity* City = World.GetCities().Find(Zone.CityAt(I)))
				{
					XW_DEV_LOG(TEXT("  %d. city %s (defender %s) | center tile %d | agility %.1f | %s"), I + 1, *City->Name, *P->Name, City->CenterTile,
						P->GetEffectiveAttribute(EAttribute::Agility), State);
					continue;
				}
				XW_DEV_LOG(TEXT("  %d. #%d %s | tile %d | agility %.1f | %s | attribute sum %.1f | divinity %.1f%s | %s"), I + 1, People.IndexOfByKey(Zone.Order[I]),
					*P->Name, P->TileIndex, P->GetEffectiveAttribute(EAttribute::Agility),
					GetSequenceRankName(P->Rank), Total, P->GetHeldDivinity(), P->IsIncapacitated() ? TEXT(" (downed)") : TEXT(""), State);
			}
		}
	}

	void BattlePass(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Battle.Pass <person | city name> (the person or city whose turn it is passes)")); return; }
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
					XW_DEV_LOG(TEXT("City %s passes: %s"), *City->Name, XWBattle::PassCity(World, C) ? TEXT("ok") : TEXT("not its turn"));
					Mode->RefreshViewForDev();
					return;
				}
			}
		}
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		if (XWBattleState::FindZoneOf(World, Who) == INDEX_NONE) { XW_DEV_LOG(TEXT("%s is not engaged; no need to pass"), *Args[0]); return; }
		if (!RequireTurn(World, Who)) { return; }
		XWBattle::Pass(World, Who);
		const int32 Z = XWBattleState::FindZoneOf(World, Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
		XW_DEV_LOG(TEXT("%s passes | %s"), *Args[0], Now ? *FString::Printf(TEXT("now %s"), *Now->Name) : TEXT("this zone finished the round"));
		Mode->RefreshViewForDev();
	}

	// --- XW.Method.List / Choose（5c：方略与教义，取代信条）--------------------------------------------

	void MethodList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const FName Pathway = XWRegime::GetGodPathwayOf(World, CivHandle);
		XW_DEV_LOG(TEXT("%s policies and precepts (%s)"), *Civ->Name, Pathway.IsNone() ? TEXT("no primary god") : *Pathway.ToString());
		for (const FRegimeMethodDef& D : XWRegime::GetMethods())
		{
			if (!D.Pathway.IsNone() && D.Pathway != Pathway) { continue; }
			const ERegimeMethodResult Why = XWRegime::CanChooseMethod(World, CivHandle, D.Id);
			XW_DEV_LOG(TEXT("  %s %s %s | %s (%s): %s | %s"), GetMethodKindId(D.Kind), *D.Group.ToString(), GetEraId(D.Era), *D.DisplayName, *D.Id.ToString(), *D.Description,
				Civ->Regimes.Methods.Contains(D.Id) ? TEXT("chosen") : GetRegimeMethodResultId(Why));
		}
	}

	void MethodChoose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Method.Choose <civ> <method Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = ParseCiv(World, Args, 0);
		if (!CivHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Choose method: %s"), GetRegimeMethodResultId(XWRegime::ChooseMethod(World, CivHandle, FName(*Args[1]))));
		Mode->RefreshViewForDev();
	}

	/** XW.Policies（第一版落地 L3d-2，用户定问题 8 乙：国策不写界面；`XW.Policy` 已是体制面板）：不带参数列主角国家的国策（立着的、在推的、能立的和为什么不能）；enact <Id> / revoke <Id> 以玩家下 */
	void Policy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() >= 2 && (Args[0] == TEXT("enact") || Args[0] == TEXT("revoke")))
		{
			FXWCommand C;
			C.Issuer = World.GetProtagonist();
			C.Source = ECommandSource::Player;
			C.Verb = Args[0] == TEXT("enact") ? ECommandVerb::EnactPolicy : ECommandVerb::RevokePolicy;
			C.Id = FName(*Args[1]);
			const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
			XW_DEV_LOG(TEXT("Policy: %s | %s"), *Result.Code, *Result.Text);
			Mode->RefreshViewForDev();
			return;
		}
		int32 Stage = 0, Blocked = 0;
		const FName Pushing = XWPolicies::GetPushing(World, Civ, &Stage, &Blocked);
		XW_DEV_LOG(TEXT("Slots %d used %d | pushing %s (stage %d, blocked %d)"), XWRegime::GetPolicySlots(World, Civ), XWPolicies::CountUsed(World, Civ), Pushing.IsNone() ? TEXT("-") : *Pushing.ToString(), Stage, Blocked);
		TArray<const FPolicyDef*> Enacted;
		XWPolicies::GetEnacted(World, Civ, Enacted);
		for (const FPolicyDef& Def : XWPolicies::GetAll())
		{
			const TCHAR* State = Enacted.Contains(&Def) ? TEXT("enacted") : GetPolicyResultId(XWPolicies::CanEnact(World, Civ, Def.Id));
			XW_DEV_LOG(TEXT("  %s %s [%s] %s: %s"), *Def.Id.ToString(), *Def.Group.ToString(), State, *Def.DisplayName, *Def.Description);
		}
	}

	/** XW.Faction（第一版落地 L3d-5）：列各国的派系（头领、成员、实力、不满、拥立谁、反扑）；fill <组织 Id> 把不满拉满（下回合递联名上书） */
	void Faction(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() >= 2 && Args[0] == TEXT("fill"))
		{
			const int32 Org = FCString::Atoi(*Args[1]);
			const FFactionState* S = XWFactions::Find(World, Org);
			if (!S) { XW_DEV_LOG(TEXT("No faction %d"), Org); return; }
			XWNetwork::Add(World, FNetNode::OfOrganization(Org), TEXT("Discontent"), FNetNode::Of(S->Civ), 100.0f, TEXT("Dev"));
			XW_DEV_LOG(TEXT("Faction %d discontent %.0f"), Org, XWFactions::GetDiscontent(World, Org));
			return;
		}
		for (const FFactionState& S : World.Factions.List)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(S.Civ);
			const FPerson* Head = World.GetEntities().FindPerson(XWFactions::GetHead(World, S.Org));
			const FPerson* Claimant = World.GetEntities().FindPerson(S.Claimant);
			TArray<FPersonHandle> Members;
			XWFactions::GetMembers(World, S.Org, Members);
			TArray<FString> Names;
			for (FPersonHandle H : Members) { if (const FPerson* P = World.GetEntities().FindPerson(H)) { Names.Add(P->Name); } }
			XW_DEV_LOG(TEXT("#%d %s head %s | power %.2f discontent %.0f | claimant %s | backlash until %d | petition %d | %s"), S.Org, C ? *C->Name : TEXT("?"), Head ? *Head->Name : TEXT("-"),
				XWFactions::GetPower(World, S.Org), XWFactions::GetDiscontent(World, S.Org), Claimant ? *Claimant->Name : TEXT("-"), S.BacklashUntil, S.Petition, *FString::Join(Names, TEXT(", ")));
		}
	}

	/** XW.Plan（第一版落地 L4-8）：<城> = 看这座城的建城规划与献策那一份；<城> suggest = 城主现在会怎么排（不改）；<城> add <District|Building|Wonder> <Id> [格] = 插到最前；<城> adopt = 采纳献策；<城> clear */
	void Plan(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Plan <city> [suggest | add <District|Building|Wonder> <Id> [tile] | adopt | clear]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		auto Print = [](const TCHAR* Label, const TArray<FCityPlanItem>& Items)
		{
			TArray<FString> Lines;
			for (const FCityPlanItem& I : Items) { Lines.Add(XWCityPlans::Describe(I)); }
			XW_DEV_LOG(TEXT("%s (%d): %s"), Label, Items.Num(), *FString::Join(Lines, TEXT(" > ")));
		};
		const FString Op = Args.Num() >= 2 ? Args[1] : FString();
		if (Op == TEXT("suggest")) { TArray<FCityPlanItem> Items; XWCityPlans::Suggest(World, City, Items); Print(TEXT("Suggested"), Items); return; }
		if (Op == TEXT("clear")) { XWCityPlans::Clear(World, City); XW_DEV_LOG(TEXT("Plan cleared")); return; }
		if (Op == TEXT("adopt")) { XW_DEV_LOG(TEXT("%s"), XWCityPlans::AdoptProposed(World, City) ? TEXT("Adopted") : TEXT("No proposal")); }
		if (Op == TEXT("add") && Args.Num() >= 4)
		{
			FCityPlanItem I;
			ECityPlanKind Kind = ECityPlanKind::Num;
			if (!XWData::FindEnumByName(Args[2], &GetCityPlanKindId, Kind)) { XW_DEV_LOG(TEXT("Kind must be District / Building / Wonder")); return; }
			I.Kind = Kind;
			I.Id = FName(*Args[3]);
			I.Tile = Args.Num() >= 5 ? FCString::Atoi(*Args[4]) : INDEX_NONE;
			if (!XWCityPlans::IsKnown(I)) { XW_DEV_LOG(TEXT("Unknown item (districts and wonders need a tile)")); return; }
			XWCityPlans::Insert(World, City, I, 0);
		}
		const FCityPlan* P = XWCityPlans::Find(World, City);
		Print(TEXT("Plan"), P ? P->Items : TArray<FCityPlanItem>());
		const FCityPlan* Q = XWCityPlans::FindProposed(World, City);
		if (Q) { Print(TEXT("Proposed"), Q->Items); }
	}

	// --- XW.Preach（ER-6-11e b）------------------------------------------------------

	void PreachCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Preach <person> <city> (stand next to another civ's city; takes Faith.MissionYears converted to turns; moving, attacking or entering battle interrupts)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FCityHandle CityHandle = ParseCity(World, Args, 1);
		if (!CityHandle.IsSet()) { return; }
		const EPreachResult Result = XWMissionary::Start(World, Who, CityHandle);
		XW_DEV_LOG(TEXT("Preach: %s | preach %.1f, %d turns"), GetPreachResultName(Result), XWMissionary::GetPreach(World, Who), XWMissionary::GetMissionTurns(World, Who));
		Mode->RefreshViewForDev();
	}

	// --- XW.Promote（ER-6-11g a）------------------------------------------------------

	void PromoteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 3)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Promote <person> <city> <#appeasement...> [skill:<god skill Id>] (redo 3c-2c: a citizen of that city of this civ; Believer needs a main god, Priest 10 turns serving at a Holy Site, Bishop gazed by his main god and a god skill of the pathway; appeasements by #index from XW.Vault, first attribute = a primary attribute of the pathway, all kinds different)"));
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
		TArray<FItemHandle> Pieces;
		FName GodSkill;
		for (int32 i = 2; i < Args.Num(); ++i)
		{
			if (Args[i].StartsWith(TEXT("skill:"))) { GodSkill = FName(*Args[i].Mid(6)); continue; }   // 主教的神赐术式（3c-2c）
			const int32 N = Args[i].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[i].Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("Capital vault has no %s (see XW.Vault for indexes)"), *Args[i]); return; }
			Pieces.Add(Vault[N]);
		}
		float Raw[(int32)EAttribute::Num];
		XWSequence::GetPromotionBonus(World, Who, Pieces, Raw);
		const float Chance = XWSequence::GetPromotionChance(World, Who, Pieces);
		const EBreakthroughResult Result = XWSequence::Promote(World, Who, CityHandle, GodSkill, Pieces);
		if (Result != EBreakthroughResult::Ok)
		{
			XW_DEV_LOG(TEXT("Promote: %s%s"), GetBreakthroughResultName(Result),
				Result == EBreakthroughResult::PromotionFailed ? *FString::Printf(TEXT(" (success %.1f%%, divinity left %.0f)"), Chance * 100.0f, World.GetEntities().FindPerson(Who)->GetHeldDivinity()) : TEXT(""));
			if (Result == EBreakthroughResult::PromotionFailed) { Mode->RefreshViewForDev(); }
			return;
		}
		Person = World.GetEntities().FindPerson(Who);
		FString Gains;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (Raw[A] > 0.0f) { Gains += FString::Printf(TEXT(" %s+%.1f"), GetAttributeName((EAttribute)A), Raw[A] * Person->Attributes.GetGrowth((EAttribute)A)); }
		}
		XW_DEV_LOG(TEXT("Promote: %s became %s (success %.1f%%) | %s | divinity %.0f, reason capacity %.0f"), *Person->Name, GetSequenceRankName(Person->Rank),
			Chance * 100.0f, *Gains, Person->GetHeldDivinity(), Person->ReasonCapacity);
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

	/** 探索点：写探索点的编号，或神迹 Id / 中文名 */
	int32 ParseSite(const FXWWorld& World, const FString& Arg)
	{
		if (Arg.IsNumeric()) { return XWExploration::FindSite(World, FCString::Atoi(*Arg)) ? FCString::Atoi(*Arg) : INDEX_NONE; }
		const FExploreSite* S = XWExploration::FindWonderSite(World, ParseLandmark(Arg));
		return S ? S->Id : INDEX_NONE;
	}

	void ExploreStartCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Start <site (number, wonder Id or name)> <leader> [members...] (same civ; the civ must have found the site; they walk there)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Site = ParseSite(World, Args[0]);
		if (Site == INDEX_NONE) { XW_DEV_LOG(TEXT("Unknown site %s (see XW.Explore.List)"), *Args[0]); return; }
		const FPersonHandle Leader = ParsePerson(World, Args, 1);
		if (!Leader.IsSet()) { return; }
		TArray<FPersonHandle> Members;
		for (int32 i = 2; i < Args.Num(); ++i)
		{
			const FPersonHandle Who = ParsePerson(World, Args, i);
			if (!Who.IsSet()) { return; }
			Members.Add(Who);
		}
		const EExploreSiteResult Check = XWExploration::CanStart(World, Site, Leader, Members);
		if (Check != EExploreSiteResult::Ok) { XW_DEV_LOG(TEXT("Explore: %s"), GetExploreSiteResultId(Check)); return; }
		const int32 Errand = XWExploration::Start(World, Site, Leader, Members, FNetNode::Of(Leader));
		XW_DEV_LOG(TEXT("Explore: errand %d started (a chapter takes %d turns on site; use XW.Turn.Step)"), Errand, XWExploration::GetParams().ChapterTurns);
		Mode->RefreshViewForDev();
	}

	void ExploreChooseCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Choose <site> <choice Id | Withdraw> (the chapter waiting for the player)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FString Why;
		const bool bOk = XWExploration::Choose(World, ParseSite(World, Args[0]), FName(*Args[1]), &Why);
		XW_DEV_LOG(TEXT("Explore choose: %s %s"), bOk ? TEXT("ok") : TEXT("failed"), *Why);
		Mode->RefreshViewForDev();
	}

	void ExploreRevealCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Reveal <civ index> [site] (no site = all of them)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const int32 CivIndex = FCString::Atoi(*Args[0]);
		if (!Civs.IsValidIndex(CivIndex)) { XW_DEV_LOG(TEXT("No civ #%d"), CivIndex); return; }
		int32 Count = 0;
		for (const FExploreSite& S : TArray<FExploreSite>(World.Exploration.Sites))
		{
			if (Args.Num() > 1 && S.Id != ParseSite(World, Args[1])) { continue; }
			if (XWExploration::Reveal(World, S.Id, Civs[CivIndex])) { ++Count; }
		}
		XW_DEV_LOG(TEXT("Revealed %d sites"), Count);
	}

	void ExploreListCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d exploration sites (dev view):"), World.Exploration.Sites.Num());
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			const FHexOffset At = World.GetGrid().ToOffset(S.Tile);
			FString Known;
			for (FCivilizationHandle H : S.KnownBy)
			{
				const FCivilization* C = World.GetEntities().FindCivilization(H);
				Known += FString::Printf(TEXT(" %s %d/%d"), C ? *C->Name : TEXT("?"), XWExploration::GetProgress(S, H).Chapter, XWExploration::GetChapterCount(S));
			}
			TArray<FExploreChoiceView> Choices;
			XWExploration::GetChoices(World, S, Choices);
			FString Waiting;
			if (S.bAwaitPlayer || S.Memorial != INDEX_NONE) { for (const FExploreChoiceView& V : Choices) { Waiting += TEXT(" ") + V.Id.ToString(); } }
			XW_DEV_LOG(TEXT("  #%d %s %s, difficulty %d, tile (%d, %d)%s%s%s%s"), S.Id, GetExploreSiteKindId(S.Kind), *S.Template.ToString(), S.Difficulty, At.Col, At.Row,
				S.bDone ? TEXT(", done") : TEXT(""), S.Errand != INDEX_NONE ? *FString::Printf(TEXT(", errand %d"), S.Errand) : TEXT(""),
				Waiting.IsEmpty() ? TEXT("") : *(TEXT(", waiting for:") + Waiting), *Known);
		}
	}

	void LandmarkListCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d landmarks on this map (exploration difficulty / chapters; progress per civ):"), World.GetGenResult().Landmarks.Num());
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
			const FExploreSite* Site = XWExploration::FindWonderSite(World, Inst.DefId);
			const int32 Tier = Site ? Site->Difficulty : 0;
			const int32 Chapters = Site ? XWExploration::GetChapterCount(*Site) : 0;
			FString Progress;
			World.GetEntities().ForEachCivilization([&](FCivilizationHandle H, const FCivilization& Civ)
			{
				const int32 N = Site ? XWExploration::GetProgress(*Site, H).Chapter : 0;
				if (N > 0) { Progress += FString::Printf(TEXT(" %s %d/%d"), *Civ.Name, N, Chapters); }
			});
			if (Site && Site->bDone)   // 先探完的拿走术式，之后关闭
			{
				const FCivilization* Winner = World.GetEntities().FindCivilization(Site->DoneBy);
				Progress += FString::Printf(TEXT(", taken by %s and closed"), Winner ? *Winner->Name : TEXT("a fallen civilization"));
			}
			const FHexOffset At = Inst.Tiles.Num() > 0 ? World.GetGrid().ToOffset(Inst.Tiles[0]) : FHexOffset();
			XW_DEV_LOG(TEXT("  %s %s %s, difficulty %d, %d chapters, tile (%d, %d)%s"), *Inst.DefId.ToString(), Def ? *Def->DisplayName : TEXT("?"),
				Def ? GetLandmarkClassName(Def->Class) : TEXT("?"), Tier, Chapters, At.Col, At.Row, *Progress);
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
		XW_DEV_LOG(TEXT("Relations between civilizations (unlisted pairs are at peace):"));
		int32 Shown = 0;
		for (int32 i = 0; i < Civs.Num(); ++i)
		{
			for (int32 j = i + 1; j < Civs.Num(); ++j)
			{
				const EDiplomaticState State = XWRelations::GetState(World, Civs[i].Key, Civs[j].Key);
				if (State == EDiplomaticState::Peace) { continue; }
				const FDiplomaticTie* A = XWRelations::FindTie(World.GetEntities(), Civs[i].Key, Civs[j].Key);
				const FDiplomaticTie* B = XWRelations::FindTie(World.GetEntities(), Civs[j].Key, Civs[i].Key);
				FString Extra = FString::Printf(TEXT(" (since turn %d)"), A->SinceTurn);
				if (A->TruceUntil != INDEX_NONE) { Extra += FString::Printf(TEXT(", truce until turn %d"), A->TruceUntil); }
				if (State == EDiplomaticState::War) { Extra += FString::Printf(TEXT(", war declared by %s%s"), A->bSurprise ? TEXT("surprise, ") : A->bHolyWar ? TEXT("holy war, ") : TEXT(""), A->bDeclaredByUs ? *Civs[i].Value : *Civs[j].Value); }
				if (A->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT(", %s proposed peace on turn %d"), *Civs[i].Value, A->PeaceOfferTurn); }
				if (B->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT(", %s proposed peace on turn %d"), *Civs[j].Value, B->PeaceOfferTurn); }
				XW_DEV_LOG(TEXT("  %s - %s: %s%s"), *Civs[i].Value, *Civs[j].Value, GetDiplomaticStateName(State), *Extra);
				++Shown;
			}
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  (all at peace)")); }
		for (const TPair<FCivilizationHandle, FString>& C : Civs)
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(C.Key);
			const float Weariness = Civ ? XWDiplomacy::GetWarWeariness(World, C.Key) : 0.0f;
			if (Weariness > 0.0f) { XW_DEV_LOG(TEXT("  %s war weariness %.1f (grief + despair, average per person)"), *C.Value, Weariness); }
			for (const TPair<FCivilizationHandle, FString>& O : Civs)
			{
				const float F = XWDiplomacy::GetFaithFriction(World, C.Key, O.Key);
				if (F >= 0.01f) { XW_DEV_LOG(TEXT("  %s faith friction toward %s %.2f (%.0f guard, %.0f holy war)"), *C.Value, *O.Value, F, World.DiplomacyParams.FrictionGuardLine, World.DiplomacyParams.FrictionHolyWarLine); }
			}
		}
		XW_DEV_LOG(TEXT("Opinions (how A sees B; only non-zero parts):"));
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
				const bool bDelegation = XWDiplomacy::HasDelegation(World, C.Key, O.Key);
				XW_DEV_LOG(TEXT("  %s -> %s %+.1f (%s)%s%s | intel %s"), *C.Value, *O.Value, B.Total, XWDiplomacy::GetOpinionLevelName(World, B.Total), *Items,
					bDelegation ? TEXT(" | delegation sent") : TEXT(""), GetIntelLayerName(XWDiplomacy::GetIntelLevel(World, C.Key, O.Key)));
				FDealOffer Offer;
				if (XWDiplomacy::FindDealOffer(World, C.Key, O.Key, Offer))
				{
					XW_DEV_LOG(TEXT("    pending %s: gives %d, wants %d (proposed turn %d)"), Offer.bDemand ? TEXT("demand") : TEXT("deal"), Offer.Gives.Num(), Offer.Wants.Num(), Offer.Turn);
				}
				TArray<FDealAgreement> Agreements;
				XWDiplomacy::GetAgreements(World, C.Key, Agreements);
				for (const FDealAgreement& Ag : Agreements)
				{
					if (Ag.Receiver == O.Key) { XW_DEV_LOG(TEXT("    agreement: %s %.0f until turn %d"), GetDealItemKindName((EDealItemKind)Ag.Kind), Ag.Amount, Ag.UntilTurn); }
				}
			}
		}
	}

	/** 交易清单一项：金币=20 · 每回合金币=3 · 资源=Iron:2 · 物品=#n（给出方首都库序号） · 图纸=Skill.Id · 城=<城序号>[:留的人,…] · 承诺不传教 */
	bool ParseDealItem(const FXWWorld& World, FCivilizationHandle Giver, const FString& Text, FDealItem& Out)
	{
		FString Key = Text, Value;
		Text.Split(TEXT("="), &Key, &Value);
		if (Key == TEXT("NoPreachPromise")) { Out.Kind = (uint8)EDealItemKind::NoPreachPromise; return true; }
		if (Key == TEXT("OpenBorders")) { Out.Kind = (uint8)EDealItemKind::OpenBorders; return true; }
		if (Key == TEXT("Gold") || Key == TEXT("GoldPerTurn"))
		{
			Out.Kind = (uint8)(Key == TEXT("Gold") ? EDealItemKind::Gold : EDealItemKind::GoldPerTurn);
			Out.Amount = FCString::Atof(*Value);
			return true;
		}
		if (Key == TEXT("Resource"))
		{
			FString Id, Amount;
			if (!Value.Split(TEXT(":"), &Id, &Amount)) { return false; }
			Out.Kind = (uint8)EDealItemKind::Resource;
			Out.Id = FName(*Id);
			Out.Amount = FCString::Atof(*Amount);
			return true;
		}
		if (Key == TEXT("Blueprint")) { Out.Kind = (uint8)EDealItemKind::Blueprint; Out.Id = FName(*Value); return true; }
		if (Key == TEXT("Item"))
		{
			TArray<FItemHandle> Vault;
			VaultOf(World, Giver, Vault);
			const int32 N = Value.StartsWith(TEXT("#")) ? FCString::Atoi(*Value.Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { return false; }
			Out.Kind = (uint8)EDealItemKind::Item;
			Out.Item = Vault[N];
			return true;
		}
		if (Key == TEXT("City"))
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
			XW_DEV_LOG(TEXT("Usage: XW.Diplo.Deal <civ> <other civ> [demand] give <items...> want <items...>"));
			XW_DEV_LOG(TEXT("  items: Gold=20 · GoldPerTurn=3 · Resource=Iron:2 · Item=#n (giver capital vault index, see XW.Vault) · Blueprint=Skill.200097 · City=<city index>[:people who stay,...] · NoPreachPromise · OpenBorders"));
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
			if (Args[I] == TEXT("demand")) { bDemand = true; Side = &Wants; continue; }
			if (Args[I] == TEXT("give")) { Side = &Gives; continue; }
			if (Args[I] == TEXT("want")) { Side = &Wants; continue; }
			FDealItem Item;
			if (!ParseDealItem(World, Side == &Gives ? By : Target, Args[I], Item)) { XW_DEV_LOG(TEXT("Cannot parse: %s"), *Args[I]); return; }
			Side->Add(MoveTemp(Item));
		}
		if (bFairerOnly)
		{
			const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Target, By, Gives, Wants, bDemand);
			XW_DEV_LOG(TEXT("Their valuation: %s\n  %s"), *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
			TArray<FDealItem> G2, W2;
			FString Why;
			const bool bOk = XWDiplomacy::MakeFairer(World, Target, By, Gives, Wants, bDemand, G2, W2, Why);
			TArray<FString> GN, WN;
			for (const FDealItem& D : G2) { GN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			for (const FDealItem& D : W2) { WN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			XW_DEV_LOG(TEXT("Make this deal fairer: %s | %s\n  give: %s\n  want: %s"), bOk ? TEXT("counter-offer") : TEXT("cannot meet"), *Why, *FString::Join(GN, TEXT(", ")), *FString::Join(WN, TEXT(", ")));
			return;
		}
		const EDealResult Proposed = XWDiplomacy::ProposeDeal(World, By, Target, Gives, Wants, bDemand);
		XW_DEV_LOG(TEXT("%s: %s"), bDemand ? TEXT("demand") : TEXT("propose"), GetDealResultName(Proposed));
		if (Proposed == EDealResult::Ok && World.IsPlayerControlled(By) && !World.IsPlayerControlled(Target))   // 玩家提的当场答（E-4a）
		{
			FDealValuation V;
			const FCommandResult R = XWRules::AnswerDealNow(World, Target, By, V);
			XW_DEV_LOG(TEXT("Immediate answer: %s (%s)\n  %s"), *R.Text, *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
		}
	}

	void DealAnswerCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 3 || (Args[2] != TEXT("accept") && Args[2] != TEXT("reject"))) { XW_DEV_LOG(TEXT("Usage: XW.Diplo.DealAnswer <civ> <proposer civ> <accept | reject>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = ParseCiv(World, Args, 0);
		const FCivilizationHandle Proposer = ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Proposer.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Answer deal: %s"), GetDealResultName(XWDiplomacy::AnswerDeal(World, By, Proposer, Args[2] == TEXT("accept"))));
	}

	// --- XW.Cmd / XW.Cmd.Log（AI 第 a 步：指令层）------------------------------

	void CmdCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Cmd {\"Verb\":\"Move\",\"Issuer\":\"name or index.generation\",\"Tile\":[col,row]} (fields in spec 14)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FString Json = FString::Join(Args, TEXT(" "));
		FXWCommand Command;
		FString Error;
		if (!XWCommand::FromJson(World, Json, Command, Error)) { XW_DEV_LOG(TEXT("⚠️ %s"), *Error); return; }
		Command.Source = ECommandSource::Dev;
		const FCommandResult Result = XWCommand::Issue(World, Command);
		XW_DEV_LOG(TEXT("%s: %s (%s)"), GetCommandVerbName(Command.Verb), *Result.Code, *Result.Text);
	}

	void ObsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs <person> (prints their observation JSON for this turn)")); return; }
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
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs.City <city> (prints this city's observation JSON, as the governor sees it)")); return; }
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
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs.Civ <civ> (prints this civilization's observation JSON, as the king sees it)")); return; }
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
		if (!bAny) { XW_DEV_LOG(TEXT("No tree named %s"), *Args[0]); }
	}

	void CmdLogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 N = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 10;
		const TArray<FCommandLogEntry>& Log = World.CommandLog;
		XW_DEV_LOG(TEXT("Command log has %d entries, latest %d:"), Log.Num(), FMath::Min(N, Log.Num()));
		for (int32 I = FMath::Max(0, Log.Num() - N); I < Log.Num(); ++I)
		{
			const FCommandLogEntry& E = Log[I];
			XW_DEV_LOG(TEXT("  turn %d #%d %s (%s, %s) %s: %s %s"), E.Turn, E.Seq, *E.IssuerName, GetCommandRoleName(E.Role), GetCommandSourceName(E.Source),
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
		XW_DEV_LOG(TEXT("%s: %s, now %s"), GetDiploOrderName(Order), GetDiploOrderResultName(Result), GetDiplomaticStateName(XWRelations::GetState(World, By, Target)));
	}

	void GodSkillsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.GodSkills <person> (lists the 9 god skills and domains of their pathway by playstyle: kind, chance, wired or not)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FName Pathway = World.GetPathwayOf(Who);
		TArray<const FNeutralSkillDef*> Skills;
		XWSignatureSkills::GetGodSkills(Pathway, Skills);
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("%s (%s) has %d god skills:"), *Person->Name, *Pathway.ToString(), Skills.Num());
		for (const FNeutralSkillDef* S : Skills)
		{
			const FSkillEffectDef* FX = XWSkillEffects::Find(S->Id);
			const FString Wired = !FX ? FString(TEXT("no effects")) : FX->Pending.IsEmpty() ? FString(TEXT("wired")) : FString::Printf(TEXT("effects wired in %s"), *FX->Pending);
			XW_DEV_LOG(TEXT("  %s%s | %s | %s %s | chance %s | %s | %s"), Algo::Find(Person->SkillSlots, S->Id) ? TEXT("★") : TEXT(""), *S->Name,
				*XWSignatureSkills::GetGodSkillPlaystyle(S->Id).ToString(), GetSkillGradeName(S->Grade), GetSkillKindName(S->Kind),
				*S->Chance, *Wired, *S->Effect);
		}
	}

	// --- XW.City.Purge / Migrate（ER-6-11e d）------------------------------------------

	void CityPurge(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Purge <city> (during faith unrest: kill the believers of the new god; the city keeps its owner)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Purge: %s"), GetUnrestOrderResultName(XWMissionary::Purge(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	void CityMigrate(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Migrate <city> (during faith unrest: the extraordinary leave, the city changes hands)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Migrate: %s"), GetUnrestOrderResultName(XWMissionary::Migrate(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Repair（ER-6-11d d4-c2）----------------------------------------------

	void CityRepair(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.City.Repair <city> <tile> (queues repair of a pillaged improvement)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		const ERepairResult Result = XWImprove::EnqueueRepair(World, CityHandle, FCString::Atoi(*Args[1]));
		XW_DEV_LOG(TEXT("Repair tile %s: %s (needs %.0f production)"), *Args[1], GetRepairResultName(Result), World.DistrictParams.ImprovementRepairCost);
		Mode->RefreshViewForDev();
	}

	// --- XW.Monster.Spawn / List（ER-6-11d d4-a）--------------------------------------

	void MonsterSpawn(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Monster.Spawn <species (name or Id)> <tile> [downed]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FMonsterDef* Def = XWMonsters::Find(FName(*Args[0]));
		if (!Def) { for (const FMonsterDef& M : XWMonsters::GetAll()) { if (M.Name == Args[0]) { Def = &M; break; } } }   // 开发命令也认名字（T-2 再定）
		if (!Def)
		{
			FString Names;
			for (const FMonsterDef& D : XWMonsters::GetAll()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + D.Name; }
			XW_DEV_LOG(TEXT("No monster species %s (available: %s)"), *Args[0], *Names);
			return;
		}
		FPersonHandle Who;
		if (Args[1].StartsWith(TEXT("near:")))   // 生在这个人旁边的空格（D-6c 验收用）
		{
			const FString Name = Args[1].RightChop(3);
			FPersonHandle Near;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& Q) { if (!Near.IsSet() && Q.Name == Name && Q.IsOnMap()) { Near = H; } });
			const FPerson* NearP = World.GetEntities().FindPerson(Near);
			if (!NearP) { XW_DEV_LOG(TEXT("%s is not on the map"), *Name); return; }
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(NearP->TileIndex, Around);
			for (int32 T : Around) { if (!Who.IsSet()) { Who = XWMonsters::Spawn(World, Def->Id, T); } }
		}
		else { Who = XWMonsters::Spawn(World, Def->Id, FCString::Atoi(*Args[1])); }
		FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { XW_DEV_LOG(TEXT("nothing spawned (tile blocked, occupied, or a city center)")); return; }
		if (Args.Num() >= 3 && Args[2] == TEXT("downed")) { XWCombat::ApplyDamage(*P, 99999.0f, World.CombatParams); }   // 生出来就倒下（D-6c 验收用）
		const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Def->Skill);
		XW_DEV_LOG(TEXT("%s appeared at tile %d | tier %d range %d | blood %.0f | skill %s"), *P->Name, P->TileIndex, Def->Tier,
			Def->Range, P->GetHeldDivinity(), Skill ? *Skill->Name : TEXT("none"));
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
			XW_DEV_LOG(TEXT("  %s tile %d | blood %.1f / %.0f | %d attacks | %s%s"), *P->Name, P->TileIndex, P->GetHeldDivinity(), P->MonsterMaxBlood,
				P->AttacksLeft, bEngaged ? TEXT("engaged") : TEXT("disengaged"), P->IsIncapacitated() ? TEXT(" | downed") : TEXT(""));
		}
		XW_DEV_LOG(TEXT("%d monsters"), Count);
	}

	// --- XW.Specialist -----------------------------------------------------------

	void Specialist(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Specialist <city> <district> [person] (without a person, picks a citizen who is not yet a specialist)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		EDistrictType Type;
		if (!City || !ParseDistrictType(Args[1], Type)) { return; }

		const FDistrictHandle District = FindDistrictOf(World, CityHandle, Type);
		if (!District.IsSet()) { XW_DEV_LOG(TEXT("%s has no %s"), *City->Name, GetDistrictTypeName(Type)); return; }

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
		if (!Who.IsSet()) { XW_DEV_LOG(TEXT("No citizen available")); return; }
		if (World.GetCities().GetCityOf(Who) != CityHandle) { XW_DEV_LOG(TEXT("This person is not a citizen of %s"), *City->Name); return; }

		const bool bOk = World.GetDistricts().AssignSpecialist(District, Who, World.GetEntities());
		if (bOk) { XWCityYields::UnassignCitizen(CityHandle, Who, World.GetCities()); }   // 当专家就不耕地（AI d4）
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("%s becomes a specialist at %s: %s (%d free slots left)"), Person ? *Person->Name : TEXT("?"),
			GetDistrictTypeName(Type), bOk ? TEXT("done") : TEXT("failed (slots full?)"),
			World.GetDistricts().GetFreeSpecialistSlots(District));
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
					P->EquipSlots[S].IsSet() ? *XWItems::Describe(World, P->EquipSlots[S]) : TEXT("empty"));
			}
			const int32 Turn = World.GetCurrentTurn();
			FString Fight = FString::Printf(TEXT("%d attacks | resist %.2f preach %.1f"), P->AttacksLeft,
				XWMissionary::GetFaithResist(World, People[Index], FGodHandle()), XWMissionary::GetPreach(World, People[Index]));   // 传教（ER-6-11e a；5c 守信换成对外神的抵御）
			if (const FCity* Preaching = World.GetCities().Find(P->PreachCity))
			{
				Fight += FString::Printf(TEXT(" | preaching to %s %d/%d turns"), *Preaching->Name, P->PreachTurns, XWMissionary::GetMissionTurns(World, People[Index]));
			}
			if (P->IsIncapacitated() && P->DownedTurn != INDEX_NONE)
			{
				const int32 Left = World.CombatParams.DownedDeathTurns - (Turn - P->DownedTurn);
				Fight += Left > 0 ? FString::Printf(TEXT(" | downed turn %d, %d turns left"), Turn - P->DownedTurn, Left)
					: FString::Printf(TEXT(" | downed turn %d, dies at the end of this turn"), Turn - P->DownedTurn);
			}
			else if (P->IsOnMap() && P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < World.CombatParams.DisengageTurns)
			{
				Fight += FString::Printf(TEXT(" | engaged (last fight turn %d)"), P->LastEngagedTurn);
			}
			// 身上的术式状态（d2-d）：标签（剩余回合）
			FString States;
			for (const FEffectInstance& E : World.Effects.GetAll())
			{
				if (E.Owner != People[Index] || E.Tags.Num() == 0) { continue; }
				const FString Tag = E.Tags[0].ToString();
				States += (States.IsEmpty() ? TEXT("") : TEXT(", ")) + (E.Category == EEffectCategory::AttributeModifier ? FString::Printf(TEXT("%s%+.1f"), *Tag, E.Magnitude) : Tag)
					+ (E.RemainingRounds > 0 ? FString::Printf(TEXT("(%d)"), E.RemainingRounds) : TEXT(""));
			}
			if (!States.IsEmpty()) { Fight += TEXT(" | statuses ") + States; }
			XW_DEV_LOG(TEXT("  #%d %s | %s | divinity %.0f wounded %.0f%s | %s | range %d | %s | %s | slot 1 %s"), Index, *P->Name,
				P->IsOnMap() ? *FString::Printf(TEXT("map tile %d"), P->TileIndex)
					: *FString::Printf(TEXT("in city (%s)"), Home ? *Home->Name : TEXT("?")),
				P->GetHeldDivinity(), P->WoundedTroops, P->IsIncapacitated() ? TEXT(" (badly hurt)") : TEXT(""),
				*Attrs, XWEquip::GetWeaponRange(World, People[Index]), *Gear, *Fight,
				Slot1 ? *Slot1->Name : (P->SkillSlots[0].IsNone() ? TEXT("empty") : *P->SkillSlots[0].ToString()));
		}
	}

	/** 直接让一个人死（走 KillPerson：编年史、死亡通知、特质归杀死者都照常；重做落地 1b 核对人际用） */
	void PersonKill(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Person.Kill <person> [slayer person | -] [cause, e.g. Sacrifice]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FPersonHandle Slayer = Args.Num() >= 2 && Args[1] != TEXT("-") ? ParsePerson(World, Args, 1) : FPersonHandle();
		const FName Cause = Args.Num() >= 3 ? FName(*Args[2]) : NAME_None;
		XW_DEV_LOG(TEXT("Kill: %s"), World.KillPerson(Who, Slayer, Cause) ? TEXT("dead") : TEXT("not killed (protagonist returned, or already gone)"));
	}

	/** 听令（重做落地 1e-3）：这个人对这种指令听不听（只读诊断，不下令） */
	void ObeyCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Check <person> <command verb Id, e.g. Attack>")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		ECommandVerb Verb;
		if (!Who.IsSet() || !XWData::FindEnumByName(Args[1], &GetCommandVerbId, Verb)) { XW_DEV_LOG(TEXT("Unknown person or verb")); return; }
		const FObedienceVerdict V = XWObedience::Judge(World, Who, Verb);
		static const TCHAR* Answers[] = { TEXT("Obey"), TEXT("Bargain"), TEXT("Delay"), TEXT("Refuse") };
		XW_DEV_LOG(TEXT("Obey %s %s: %s | score %.1f (danger %.0f) | reason %s | %s"), *World.GetEntities().FindPerson(Who)->Name, *Args[1],
			Answers[(int32)V.Answer], V.Score, V.Danger, *V.Reason.ToString(), *V.Text);
	}

	/** 听令（1e-3b）：以玩家身份给他下「前往」（会走听令的判定）；讨价还价的话打出条件 */
	void ObeyOrder(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Order <person> <tile | near> (GoTo as the player)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::GoTo;
		C.Issuer = Who;
		C.Tile = FCString::Atoi(*Args[1]);
		if (Args[1] == TEXT("near") && P->IsOnMap())   // 身边能站的一格
		{
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(P->TileIndex, Around);
			for (int32 T : Around) { if (World.CanStandAt(Who, T)) { C.Tile = T; break; } }
		}
		const FCommandResult R = Mode->IssuePlayerCommand(C, P->Civilization);
		XW_DEV_LOG(TEXT("Obey order %s GoTo %d: %s | %s"), *P->Name, C.Tile, *R.Code, *R.Text);
	}

	/** 听令（1e-3b）：以玩家身份答复他开的条件 */
	void ObeyAnswer(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Answer <person> <yes|no>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::AnswerBargain;
		C.Target = Who;
		C.bFlag = Args[1] == TEXT("yes");
		const FCommandResult R = Mode->IssuePlayerCommand(C, P->Civilization);
		XW_DEV_LOG(TEXT("Obey answer %s %s: %s | %s"), *P->Name, *Args[1], *R.Code, *R.Text);
	}

	/** 亲属（第 2 步 2a）：父母、配偶、前配偶、亡配偶、子女、兄弟姐妹、祖父母、孙辈 */
	void KinShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Show <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		auto Name = [&World](FPersonHandle H) { return H.IsSet() ? XWNetwork::GetNodeName(World, FNetNode::Of(H)) : FString(TEXT("-")); };
		auto Names = [&Name](const TArray<FPersonHandle>& List) { TArray<FString> Out; for (FPersonHandle H : List) { Out.Add(Name(H)); } return Out.Num() > 0 ? FString::Join(Out, TEXT(", ")) : FString(TEXT("-")); };
		TArray<FPersonHandle> Kids, Sibs, FullSibs, Grand, GrandKids, Ex, Late;
		XWKin::GetChildren(World, Who, Kids);
		XWKin::GetSiblings(World, Who, Sibs);
		XWKin::GetSiblings(World, Who, FullSibs, true);
		XWKin::GetGrandparents(World, Who, Grand);
		XWKin::GetGrandchildren(World, Who, GrandKids);
		XWKin::GetExSpouses(World, Who, Ex);
		XWKin::GetLateSpouses(World, Who, Late);
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Who);
		XW_DEV_LOG(TEXT("Kin of %s: father %s | mother %s | spouse %s%s | ex %s | late %s | children %s | siblings %s (full %s) | grandparents %s | grandchildren %s"),
			*P->Name, *Name(XWKin::GetFather(World, Who)), *Name(XWKin::GetMother(World, Who)), *Name(Spouse), Spouse.IsSet() && XWKin::IsPoliticalMarriage(World, Who, Spouse) ? TEXT(" (political)") : TEXT(""),
			*Names(Ex), *Names(Late), *Names(Kids), *Names(Sibs), *Names(FullSibs), *Names(Grand), *Names(GrandKids));
	}

	/** 亲属（2a）：直接让两人结婚 / 离婚（2b 婚配落地前核对用） */
	void KinMarry(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Marry <person> <person | divorce> [political]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = ParsePerson(World, Args, 0);
		if (Args[1] == TEXT("divorce")) { XW_DEV_LOG(TEXT("Divorce: %s"), XWKin::Divorce(World, A, TEXT("Dev")) ? TEXT("ok") : TEXT("no spouse")); return; }
		const FPersonHandle B = ParsePerson(World, Args, 1);
		const bool bPolitical = Args.Num() >= 3 && Args[2] == TEXT("political");
		XW_DEV_LOG(TEXT("Marry: %s | close kin %s"), XWKin::Marry(World, A, B, bPolitical, TEXT("Dev")) ? TEXT("ok") : TEXT("refused (someone is married, same person or gone)"), XWKin::IsCloseKin(World, A, B) ? TEXT("yes") : TEXT("no"));
	}

	/** 家族组织（2d）：他在哪个家族、始祖、族长、成员 */
	void FamilyShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Family.Show <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const FNetNode Family = XWFamily::GetFamily(World, Who);
		const FNetOrganization* Org = XWNetwork::FindOrganization(World, Family);
		if (!Org) { XW_DEV_LOG(TEXT("%s has no family (line parent %s)"), *XWNetwork::GetNodeName(World, FNetNode::Of(Who)), *XWNetwork::GetNodeName(World, FNetNode::Of(XWFamily::GetLineParent(World, Who)))); return; }
		TArray<FPersonHandle> Members;
		XWFamily::GetFamilyMembers(World, Family, Members);
		TArray<FString> Names;
		for (FPersonHandle H : Members) { Names.Add(XWNetwork::GetNodeName(World, FNetNode::Of(H)) + (World.GetEntities().FindPerson(H) ? TEXT("") : TEXT("(dead)"))); }
		const FPersonHandle Head = XWFamily::GetFamilyHead(World, Family);
		XW_DEV_LOG(TEXT("Family %s (id %d)%s | founder %s | head %s | members %s"), *Org->Name, Org->Id, Org->bEnded ? TEXT(" ended") : TEXT(""),
			*XWNetwork::GetNodeName(World, FNetNode::Of(Org->Founder)), Head.IsSet() ? *XWNetwork::GetNodeName(World, FNetNode::Of(Head)) : TEXT("-"), *FString::Join(Names, TEXT(", ")));
	}

	/** 家族组织（2d）：马上跑一次入族、开家族、补族长（不等年头） */
	void FamilyTick(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		XWFamily::TickFamilies(World);
		XW_DEV_LOG(TEXT("Families: %d organizations"), World.Network.Organizations.Num());
	}

	/** 家族（2b）：以玩家身份赐婚（走听令，按被赐婚的第一个人判；算政治联姻） */
	void KinArrange(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Arrange <person> <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = ParsePerson(World, Args, 0), B = ParsePerson(World, Args, 1);
		const FPerson* PA = World.GetEntities().FindPerson(A);
		if (!PA) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::ArrangeMarriage;
		C.Target = A;
		C.Actor = A;
		C.People.Add(B);
		const FCommandResult R = Mode->IssuePlayerCommand(C, PA->Civilization);
		XW_DEV_LOG(TEXT("Arrange marriage: %s | %s"), *R.Code, *R.Text);
	}

	/** 亲属（2a）：记父或母（看父母的性别：男记父亲、女记母亲；2c 生孩子落地前核对用） */
	void KinParent(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Parent <child> <parent>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Child = ParsePerson(World, Args, 0), Parent = ParsePerson(World, Args, 1);
		const FPerson* PP = World.GetEntities().FindPerson(Parent);
		if (!PP) { return; }
		const bool bFather = PP->Gender == EGender::Male;
		XW_DEV_LOG(TEXT("Parent (%s): %s"), bFather ? TEXT("father") : TEXT("mother"), XWKin::SetParent(World, Child, Parent, bFather, TEXT("Dev")) ? TEXT("ok") : TEXT("refused"));
	}

	/** 讨价还价卡（1f-3）：打出这个人这回合的卡（标题、那句话、条件、答不答得了） */
	void ObeyCard(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Card <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FXWBargainCardData D;
		XWBargainCard::Build(World, ParsePerson(World, Args, 0), D);
		if (!D.bValid) { XW_DEV_LOG(TEXT("No bargain this turn")); return; }
		XW_DEV_LOG(TEXT("Bargain card: %s | %s | terms: %s | accept %s"), *D.Title, *D.Text, *FString::Join(D.Terms, TEXT(" / ")), D.bCanAccept ? TEXT("on") : *(TEXT("off: ") + D.AcceptReason));
	}

	void PersonHurt(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Hurt <person> <damage> (split by the wounded / killed ratio)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FPerson* Person = World.GetEntities().FindPerson(ParsePerson(World, Args, 0));
		if (!Person) { return; }

		const bool bDown = XWCombat::ApplyDamage(*Person, FCString::Atof(*Args[1]), World.CombatParams);
		XW_DEV_LOG(TEXT("%s divinity %.1f, wounded pool %.1f%s"), *Person->Name, Person->GetHeldDivinity(),
			Person->WoundedTroops, bDown ? TEXT(", downed") : TEXT(""));
	}

	/** 城外的人才能在地图上动；城里的人先 XW.City.Leave */
	bool RequireOnMap(const FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person && Person->IsOnMap()) { return true; }
		XW_DEV_LOG(TEXT("%s is in a city; XW.City.Leave first"), Person ? *Person->Name : TEXT("?"));
		return false;
	}

	void PersonPlace(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Place <person> <tile> (teleport; people outside cities only)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !RequireTurn(World, Who)) { return; }

		const int32 Tile = FCString::Atoi(*Args[1]);
		const bool bOk = World.PlacePersonAt(Who, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Place at tile %d: %s"), Tile, bOk ? TEXT("done") : TEXT("cannot stand there"));
	}

	void PersonMove(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Move <person> <tile> (walks by movement; people outside cities only)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !RequireTurn(World, Who)) { return; }

		const bool bMoved = World.MovePersonTo(Who, FCString::Atoi(*Args[1]));
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s %s, now at tile %d, movement left %.1f"), *Person->Name,
			bMoved ? TEXT("moved") : TEXT("did not move (no path or not enough movement)"), Person->TileIndex, Person->MovementLeft);
	}

	// --- XW.City.Leave / Enter ----------------------------------------------------

	void CityLeave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Leave <person> [tile] (leave to a tile next to the city; without a tile, the first free one)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = World.LeaveCity(Who, Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : INDEX_NONE);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Leave city: %s%s"), GetCityPassResultName(Result), Result == ECityPassResult::Ok ? *FString::Printf(TEXT(", at tile %d"), World.GetEntities().FindPerson(Who)->TileIndex) : TEXT(""));
	}

	void CityEnter(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Enter <person> (must stand next to a city of their own civ)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = World.EnterCity(Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Enter city: %s"), GetCityPassResultName(Result));
	}

	// --- XW.Leaf.Give / Show / Explore（第一版落地 L5d：挖宝并进落叶之地）---------------

	void LeafGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Leaf.Give <city> (issues a hidden oracle without the project)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		const FItemHandle Map = XWExploration::CreateMap(World, City);
		XW_DEV_LOG(TEXT("%s"), Map.IsSet() ? TEXT("Issued a hidden oracle (see XW.Leaf.Show for the place)") : TEXT("Not issued; see the warning above"));
	}

	void LeafShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d fallen leaf places (dev view), %d waiting to regrow:"), World.Exploration.Leaves.Num(), World.Exploration.Regrow.Num());
		for (int32 Index = 0; Index < World.Exploration.Leaves.Num(); ++Index)
		{
			const FLeafSite& Site = World.Exploration.Leaves[Index];
			const FItemInstance* Map = World.Items.Find(Site.Map);
			const FCity* Holder = Map && Map->Where.Place == EItemPlace::City ? World.GetCities().Find(Map->Where.City) : nullptr;
			const FPerson* Explorer = World.GetEntities().FindPerson(Site.Explorer);
			XW_DEV_LOG(TEXT("  #%d tile %d %s difficulty %d | map %s | explorer %s %d / %d"), Index, Site.Tile, *Site.Kind.ToString(), Site.Difficulty,
				!Site.Map.IsSet() ? TEXT("none yet") : Holder ? *Holder->Name : TEXT("outside"),
				Explorer ? *Explorer->Name : TEXT("nobody"), Site.ExploreTurns, XWParams::Get<FFallenLeafParams>().ExploreTurnsNeeded + Site.ExtraTurns);
		}
	}

	void LeafExplore(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Leaf.Explore <person> [place index=0] (puts a person outside cities on that tile and starts searching; needs a map)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		if (!Who.IsSet()) { return; }
		if (!World.Exploration.Leaves.IsValidIndex(Index)) { XW_DEV_LOG(TEXT("No fallen leaf place #%d"), Index); return; }
		if (!RequireOnMap(World, Who)) { return; }
		const FLeafSite Site = World.Exploration.Leaves[Index];
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person->TileIndex != Site.Tile && !World.PlacePersonAt(Who, Site.Tile))
		{
			XW_DEV_LOG(TEXT("Cannot stand on tile %d"), Site.Tile);
			return;
		}
		const EExploreResult Result = XWExploration::StartLeaf(World, Who, Site.Map);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Start searching: %s (resolves after %d turns; use XW.Turn.Step)"), GetExploreResultId(Result), XWParams::Get<FFallenLeafParams>().ExploreTurnsNeeded);
	}

	// --- XW.Unit.Actions / Act（ER-6-8 6-c）------------------------------------------

	bool ParseUnitAction(const FString& Arg, EUnitAction& Out)
	{
		for (int32 Index = 0; Index < (int32)EUnitAction::Num; ++Index)
		{
			const EUnitAction A = (EUnitAction)Index;
			if (Arg == XWUnitAction::GetUnlockId(A).ToString() || Arg == GetUnitActionName(A)) { Out = A; return true; }
		}
		XW_DEV_LOG(TEXT("No action %s (ClearWoods / ClearRainforest / DrainMarsh / HarvestCopper / HarvestStone / HarvestFarmBonus)"), *Arg);
		return false;
	}

	void UnitActions(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Actions <person> (lists whether each action can be done and why)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		for (int32 Index = 0; Index < (int32)EUnitAction::Num; ++Index)
		{
			const EUnitAction A = (EUnitAction)Index;
			XW_DEV_LOG(TEXT("  %s (%s): %s"), GetUnitActionName(A), *XWUnitAction::GetUnlockId(A).ToString(),
				GetUnitActionResultName(XWUnitAction::CanDo(Who, A, World)));
		}
	}

	void UnitAct(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Act <person> <action> (done once on the tile underfoot)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = ParsePerson(World, Args, 0);
		EUnitAction Action;
		if (!Who.IsSet() || !ParseUnitAction(Args[1], Action)) { return; }

		const FUnitActionOutcome Out = XWUnitAction::Perform(Who, Action, World);
		const FCity* City = World.GetCities().Find(Out.ReceivingCity);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s: %s | to %s | started as a tile work errand; yields arrive when it is done"), GetUnitActionName(Action),
			GetUnitActionResultName(Out.Result), City ? *City->Name : TEXT("-"));
	}

	// --- XW.Trade.Open（ER-6-8 6-f）--------------------------------------------------

	void TradeOpen(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Trade.Open <from city> <to city>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle From = ParseCity(World, Args, 0);
		const FCityHandle To = ParseCity(World, Args, 1);
		if (!From.IsSet() || !To.IsSet()) { return; }

		const ETradeResult Result = XWTrade::Establish(From, To, /*bPenetrate*/ false, World);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Open trade route: %s (%d now)"), GetTradeResultName(Result), World.TradeRoutes.Num());
	}

	// --- XW.Tile.Show（ER-6-8 6-a）---------------------------------------------------

	void TileShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Tile.Show <tile> (terrain, tier, ramp, distance to land, passability to neighbors)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!World.GetGrid().IsValidIndex(Tile)) { XW_DEV_LOG(TEXT("No tile %d"), Tile); return; }

		static const TCHAR* DirNames[] = { TEXT("E"), TEXT("NE"), TEXT("NW"), TEXT("W"), TEXT("SW"), TEXT("SE") };
		const FTile& T = World.GetMap().GetTile(Tile);
		const FTileTerrace& R = World.GetMap().GetTerrace(Tile);
		const FResourceDefinition* Res = XWResources::Find(T.Resource);
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
		XW_DEV_LOG(TEXT("tile %d | terrain %d elevation %d feature %d | resource %s | owner %s"), Tile, (int32)T.Terrain,
			(int32)T.Elevation, (int32)T.Feature, Res ? *Res->DisplayName : TEXT("—"), Owner ? *Owner->Name : TEXT("none"));
		XW_DEV_LOG(TEXT("  tier %d | ramp %s | isolated %s | %d tiles to land"), R.Tier,
			R.HasSlope() ? DirNames[R.SlopeDir % 6] : TEXT("none"), R.bStranded ? TEXT("yes") : TEXT("no"), R.LandDistance);

		FMovementCostParams Params = World.MovementParams;
		Params.bCoastalWading = true;   // 按「会近海涉水」看
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = World.GetGrid().GetNeighbor(Tile, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE) { continue; }
			const float Cost = XWMovement::GetMapStepCost(World.GetMap(), Tile, Nb, static_cast<EHexDirection>(D), Params);
			XW_DEV_LOG(TEXT("  -> %s tile %d (tier %d): %s"), DirNames[D], Nb, World.GetMap().GetTerrace(Nb).Tier,
				Cost > 0.0f ? *FString::Printf(TEXT("passable, cost %.0f"), Cost) : TEXT("blocked"));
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
			XW_DEV_LOG(TEXT("  %s (%s) | %.0f production | placement: %s | %s%s"), *Def.DisplayName, *Def.Id.ToString(),
				Def.ProductionCost, *Def.PlacementText,
				Tile != INDEX_NONE ? *FString::Printf(TEXT("built: %s tile %d"), Owner ? *Owner->Name : TEXT("unowned"), Tile) : TEXT("not built"),
				Building.IsEmpty() ? TEXT("") : *(TEXT(" | building: ") + Building));
		}
	}

	/** 解析 <城> <Id> [格]；不给格就在本城领土里找第一个能放的 */
	bool ParseWonderArgs(const FXWWorld& World, const TArray<FString>& Args, FCityHandle& OutCity, FName& OutId, int32& OutTile)
	{
		OutCity = ParseCity(World, Args, 0);
		if (!OutCity.IsSet()) { return false; }
		OutId = FName(*Args[1]);
		if (!XWWonder::Find(OutId)) { XW_DEV_LOG(TEXT("No wonder %s (see XW.Wonder.List for Ids)"), *Args[1]); return false; }
		OutTile = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : XWWonder::FindPlaceableTile(World, OutCity, OutId);
		if (OutTile == INDEX_NONE) { XW_DEV_LOG(TEXT("No valid tile in this city's territory (unlocked? terrain fits?)")); return false; }
		return true;
	}

	void WonderQueue(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Wonder.Queue <city> <wonder Id> [tile] (queues it)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		XW_DEV_LOG(TEXT("Queued (tile %d): %s"), Tile, XWWonder::GetResultName(XWWonder::Enqueue(World, City, Id, Tile)));
	}

	void WonderBuild(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Wonder.Build <city> <wonder Id> [tile] (built at once)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		const EWonderResult Result = XWWonder::BuildNow(World, City, Id, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Built at once (tile %d): %s"), Tile, XWWonder::GetResultName(Result));
	}

	// --- XW.Story.List / Why / Check（玩家介入 A-3a：写剧情的人用）-------------------------

	void StoryList(const TArray<FString>& Args)
	{
		const TArray<FStoryDef>& Stories = XWStory::GetStories();
		XW_DEV_LOG(TEXT("Story table %s: %d stories, %d speakers"), *XWStory::GetStoryDir(), Stories.Num(), XWStory::GetSpeakers().Num());
		for (const FStoryDef& S : Stories)
		{
			TArray<FString> Roles;
			for (const FStoryRole& R : S.Roles) { Roles.Add(FString::Printf(TEXT("%s (%s)"), *R.Name, GetStoryRoleSourceName(R.Source))); }
			XW_DEV_LOG(TEXT("  %s | %s | trigger %s | roles %s | %s%s%s | %d pages | %s"), *S.Id, GetStoryKindName(S.Kind), *S.Trigger,
				Roles.Num() > 0 ? *FString::Join(Roles, TEXT(", ")) : TEXT("none"),
				S.Kind == EStoryKind::Notice ? GetStoryOnceName(S.Once) : TEXT("unique"),
				S.After.Num() > 0 ? *FString::Printf(TEXT(", after %s"), *FString::Join(S.After, TEXT(" "))) : TEXT(""), S.bTutorial ? TEXT(", tutorial") : TEXT(""), S.Pages.Num(), *S.File);
		}
		if (Args.Num() > 0 && Args[0] == TEXT("all"))
		{
			XW_DEV_LOG(TEXT("Triggers:"));
			for (const FStoryTriggerDef& T : XWStory::GetTriggers())
			{
				XW_DEV_LOG(TEXT("  %s (%s%s%s): %s"), *T.Name, T.bWorld ? TEXT("world") : TEXT("presentation"), T.bSubject ? TEXT(", has subject") : TEXT(""), T.bOther ? TEXT(", has other") : TEXT(""), *T.Note);
			}
			TArray<FString> Fields;
			XWStory::DescribeFields(Fields);
			XW_DEV_LOG(TEXT("Condition fields:"));
			for (const FString& F : Fields) { XW_DEV_LOG(TEXT("  %s"), *F); }
		}
		else
		{
			XW_DEV_LOG(TEXT("(XW.Story.List all: also lists triggers and condition fields)"));
		}
	}

	void StoryWhy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Why <story Id> [person] (person plays the main role)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("No story %s"), *Args[0]); return; }
		FPersonHandle Main;
		if (Args.Num() >= 2) { Main = ParsePerson(World, Args, 1); if (!Main.IsSet()) { return; } }
		TArray<FString> Lines;
		XWStory::Explain(World, *Story, Main, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryPlay(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Play <story Id> [people...] (plays without trigger or conditions; people bound to roles in order)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("No story %s"), *Args[0]); return; }
		AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController());
		if (!PC) { XW_DEV_LOG(TEXT("No player controller")); return; }
		FStoryBinding Binding;
		Binding.MainRole = Story->Roles.Num() > 0 ? Story->Roles[0].Name : FString();
		for (int32 R = 0; R < Story->Roles.Num() && R + 1 < Args.Num(); ++R)
		{
			const FPersonHandle Person = ParsePerson(World, Args, R + 1);
			if (!Person.IsSet()) { return; }
			Binding.Roles.Add(Story->Roles[R].Name, Person);
		}
		PC->PlayStory(Story->Id, Binding, /*bPreview*/ true);
		XW_DEV_LOG(TEXT("Playing %s (%s, %d pages, %d / %d roles bound)"), *Story->Id, GetStoryKindName(Story->Kind), Story->Pages.Num(), Binding.Roles.Num(), Story->Roles.Num());
	}

	void PersonExp(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Person.Exp <person> (shows their experience log)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWExperience::Describe(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 角色档案（第一版落地 L8b-6）：一个人的全部条目；export 写整局的 JSON 到 Saved/XW/Dossiers/ */
	void DossierShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dossier <person> | XW.Dossier export")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args[0] == TEXT("export"))
		{
			const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("Dossiers"), FString::Printf(TEXT("dossiers_%s_t%d.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), World.GetCurrentTurn()));
			const bool bOk = FFileHelper::SaveStringToFile(XWDossier::ExportJson(World), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			XW_DEV_LOG(TEXT("%s %s"), bOk ? TEXT("Exported") : TEXT("Failed to write"), *Path);
			return;
		}
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		const TArray<FDossierEntry>* List = World.Dossiers.ByPerson.Find(Person);
		XW_DEV_LOG(TEXT("%d entries"), List ? List->Num() : 0);
		for (const FDossierEntry& E : List ? *List : TArray<FDossierEntry>())
		{
			XW_DEV_LOG(TEXT("  [%s %.2f] %s"), *E.Kind.ToString(), E.Importance, *E.Text);
		}
	}

	/** 关系网络（重做落地 1a）：对象写法 —— self（心境）· civ:<序号> · god:<序号> · 人（名字或 #序号） */
	FNetNode ParseNetTarget(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At)) { XW_DEV_LOG(TEXT("Missing target (self | civ:<index> | god:<index> | person)")); return FNetNode(); }
		const FString& Arg = Args[At];
		if (Arg == TEXT("self")) { return FNetNode::MakeSelf(); }
		if (Arg.StartsWith(TEXT("civ:")))
		{
			const TArray<FString> One = { Arg.Mid(4) };
			const FCivilizationHandle Civ = ParseCiv(World, One, 0);
			return FNetNode::Of(Civ);
		}
		if (Arg.StartsWith(TEXT("god:")))
		{
			TArray<FGodHandle> Gods;
			World.GetGods().GetAllGods(Gods);
			const int32 Index = FCString::Atoi(*Arg.Mid(4));
			if (!Gods.IsValidIndex(Index)) { XW_DEV_LOG(TEXT("No god #%d (%d in total)"), Index, Gods.Num()); return FNetNode(); }
			return FNetNode::Of(Gods[Index]);
		}
		return FNetNode::Of(ParsePerson(World, Args, At));
	}

	void NetShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Net.Show <person> (relations, recent sources, archived count)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWNetwork::Describe(World, FNetNode::Of(Person), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void NetRules(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Net.Rules <person> <person> (type relation, affinity, personality factors, social rules in effect)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = ParsePerson(World, Args, 0);
		const FPersonHandle B = ParsePerson(World, Args, 1);
		if (!A.IsSet() || !B.IsSet()) { return; }
		TArray<FString> Lines;
		XWBonds::DescribePair(World, A, B, Lines);
		XWRomance::DescribePair(World, A, B, Lines);   // 性向、吸引、暗恋、情欲、仰慕、婚俗（L6）
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void NetAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 4) { XW_DEV_LOG(TEXT("Usage: XW.Net.Add <person> <kind Id> <target: self | civ:<index> | god:<index> | person> <amount> (labels: > 0 sets, <= 0 clears)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		const FNetNode Target = ParseNetTarget(World, Args, 2);
		if (!Person.IsSet() || !Target.IsSet()) { return; }
		const FName Kind(*Args[1]);
		const float Amount = FCString::Atof(*Args[3]);
		const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
		FString Why;
		const bool bOk = Def && Def->bLabel
			? XWNetwork::SetLabel(World, FNetNode::Of(Person), Kind, Target, Amount > 0.0f, TEXT("Dev"), FNetNode(), &Why)
			: XWNetwork::Add(World, FNetNode::Of(Person), Kind, Target, Amount, TEXT("Dev"), FNetNode(), &Why);
		if (!bOk) { XW_DEV_LOG(TEXT("Not written: %s"), Why.IsEmpty() ? *FString::Printf(TEXT("unknown relation kind %s"), *Args[1]) : *Why); return; }
		TArray<FString> Lines;
		XWNetwork::Describe(World, FNetNode::Of(Person), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryTutorial(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1) { Mode->SetTutorialOn(FCString::Atoi(*Args[0]) != 0); }
		XW_DEV_LOG(TEXT("Tutorial: %s"), Mode->IsTutorialOn() ? TEXT("on") : TEXT("off"));
	}

	/** 存到 / 读自指定的槽（验证存读档用，不碰快速存档槽） */
	void DevSave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Save <slot name>")); return; }
		XW_DEV_LOG(TEXT("Saved to %s: %s"), *Args[0], Mode->SaveGameTo(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("done") : TEXT("failed"));
	}

	void DevLoad(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Load <slot name>")); return; }
		XW_DEV_LOG(TEXT("Load %s: %s"), *Args[0], Mode->LoadGameFrom(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("done") : TEXT("failed"));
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
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Fire <trigger> [subject] [other] (fires a world trigger and resolves it at once)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryTriggerDef* Trigger = XWStory::FindTrigger(Args[0]);
		if (!Trigger || !Trigger->bWorld) { XW_DEV_LOG(TEXT("%s is not a world trigger (see XW.Story.List all)"), *Args[0]); return; }
		FPersonHandle Subject, Other;
		if (Args.Num() >= 2) { Subject = ParsePerson(World, Args, 1); if (!Subject.IsSet()) { return; } }
		if (Args.Num() >= 3) { Other = ParsePerson(World, Args, 2); if (!Other.IsSet()) { return; } }
		const int32 Before = World.StoryState.Records.Num();
		XWStoryEngine::Note(World, Args[0], Subject, Other);
		XWStoryEngine::Resolve(World, /*bTurnStart*/ Args[0] == TEXT("TurnStart"));
		XW_DEV_LOG(TEXT("Fired %s: %d stories happened"), *Args[0], World.StoryState.Records.Num() - Before);
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController())) { PC->ShowAwaitingStories(); }   // 玩家的弹出来（A-3f2）
		TArray<FString> Lines;
		XWStoryEngine::DescribeRecords(World, World.StoryState.Records.Num() - Before, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 讲故事者现在的张力、目标、要加压还是放松（第一版落地 L8a） */
	void StoryTeller(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FString> Lines;
		XWStoryEngine::DescribeTeller(World, XWYogStart::FindYogCivilization(World), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 本朝史（L8a）：主角死了打印拼好的；还活着时按「现在死了」拼一份看 */
	void StoryHistory(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FString> Paragraphs = World.StoryState.ReignHistory;
		if (Paragraphs.Num() == 0)
		{
			XWStoryEngine::BuildReignHistory(World, World.GetProtagonist(), Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("Other")), Paragraphs);
			XW_DEV_LOG(TEXT("(the protagonist is alive: as if dying now)"));
		}
		else { XW_DEV_LOG(TEXT("Ending: %s"), *World.StoryState.EndingCause.ToString()); }
		for (const FString& P : Paragraphs) { XW_DEV_LOG(TEXT("%s"), *P); }
	}

	// --- 开局（玩家介入 A-4a）：选首都、亚当孕育第一人的界面做好之前先用这几条 ---

	void YogSites(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		XWYogStart::RecommendSites(World, World.YogStartParams.RecommendedSites, Tiles);
		XW_DEV_LOG(TEXT("%d recommended sites (by site score, high to low):"), Tiles.Num());
		for (int32 Tile : Tiles)
		{
			XW_DEV_LOG(TEXT("  tile %d (%d, %d): site score %.1f"), Tile, Tile % World.GetGrid().GetWidth(), Tile / World.GetGrid().GetWidth(), XWCivBirth::ScoreCitySite(Tile, World));
		}
	}

	void YogFound(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Yog.Found <tile | recommended> [city name] (choose the capital: the Yog civilization is born; recommended = the first recommended site)")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("recommended"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*Mode->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		const FString Name = Args.Num() >= 2 ? Args[1] : XWText::Str(TEXT("Demo.DefaultCapitalName"));
		const EYogStartResult Result = Mode->FoundYogCapital(Tile, Name);
		XW_DEV_LOG(TEXT("Found capital at tile %d, %s: %s"), Tile, *Name, GetYogStartResultName(Result));
	}

	void YogChildren(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		TArray<FPerson> Candidates;
		XWYogStart::RollChildren(*Mode->GetSimWorldForDev(), Candidates);
		XW_DEV_LOG(TEXT("%d Adam child candidates:"), Candidates.Num());
		for (int32 I = 0; I < Candidates.Num(); ++I)
		{
			const FPerson& P = Candidates[I];
			TArray<FString> Growth;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Growth.Add(FString::Printf(TEXT("%s %.2f"), GetAttributeName((EAttribute)A), P.Attributes.Growth[A])); }
			XW_DEV_LOG(TEXT("  %d: %s, %s, age %d, reason capacity %.0f, growth %s"), I, *P.Name, GetGenderName(P.Gender), P.Age, P.ReasonCapacity, *FString::Join(Growth, TEXT(", ")));
		}
	}

	void YogChild(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Yog.Child <index from 0> [name] (Adam bears the first person, who stands next to the capital)")); return; }
		const int32 Index = FCString::Atoi(*Args[0]);
		const EYogStartResult Result = Mode->BirthAdamChild(Index, Args.Num() >= 2 ? Args[1] : FString());
		XW_DEV_LOG(TEXT("Bore candidate %d: %s"), Index, GetYogStartResultName(Result));
	}

	// --- 鼠标选格与地图高亮（玩家介入 A-4b） ---

	AXWDemoPlayerController* GetPC(AXWDemoGameMode* Mode) { return Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr; }

	void TileHover(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		PC->bLogHoverTile = Args.Num() >= 1 ? FCString::Atoi(*Args[0]) != 0 : !PC->bLogHoverTile;
		XW_DEV_LOG(TEXT("Log on hover change: %s; now hovering %d, selected %d"), PC->bLogHoverTile ? TEXT("on") : TEXT("off"), PC->GetMapHighlights().Hover, PC->GetMapHighlights().Selected);
	}

	void ProtagonistShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Hero = World.GetProtagonist();
		const FPerson* P = World.GetEntities().FindPerson(Hero);
		if (!P) { XW_DEV_LOG(TEXT("No protagonist in the world yet (appears after choosing the capital)")); return; }
		const FName Pathway = World.GetPathwayOf(Hero);
		XW_DEV_LOG(TEXT("Protagonist %s, Key of the Gate | %s | divinity %.0f | reason capacity %.0f | pathway %s quasi-god slots: %d / %d used"), *P->Name, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->ReasonCapacity,
			*Pathway.ToString(), XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::QuasiGod), GetSequenceQuota(ESequenceRank::QuasiGod));
	}

	void Lens(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? GetPC(Mode) : nullptr;
		if (!PC) { return; }
		if (Args.Num() >= 1)
		{
			for (int32 I = 0; I < (int32)EXWLens::Num; ++I) { if (Args[0] == GetLensId((EXWLens)I)) { PC->SetLens((EXWLens)I); } }
		}
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeLensForDev());
	}

	/** 格子上的产出、资源图标（2026-11-07 用户定玩家不再能开，只留这条开发命令） */
	void TileIcons(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = Mode ? GetPC(Mode) : nullptr;
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("Tile yield and resource icons: %s"), PC->ToggleTileIcons() ? TEXT("shown") : TEXT("hidden"));
	}

	/** 战争迷雾（玩家介入 E-5）：开 / 关；不给参数打出犹格文明三档各几格 */
	void FogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1 && (Args[0] == TEXT("on") || Args[0] == TEXT("off"))) { Mode->SetFogOfWar(Args[0] == TEXT("on")); }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(World);
		const FCivilizationKnowledge* K = Yog.IsSet() ? World.GetKnowledge(Yog) : nullptr;
		int32 Counts[3] = {};
		const int32 Tiles = World.GetGrid().GetTileCount();
		for (int32 I = 0; K && I < Tiles; ++I) { ++Counts[!K->IsExplored(I) ? 0 : (K->IsVisible(I) ? 2 : 1)]; }
		XW_DEV_LOG(TEXT("Fog of war: %s | Yog civilization %s | unexplored %d, explored not visible %d, visible %d (of %d)"), Mode->IsFogOfWarOn() ? TEXT("on") : TEXT("off"),
			Yog.IsSet() ? TEXT("present") : TEXT("not yet (the whole map is visible before choosing the capital)"), Counts[0], Counts[1], Counts[2], Tiles);
	}

	/** 谈判桌（玩家介入 E-4d）：照桌子操作 */
	void DealTableCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC) { return; }
		static const TMap<FString, int32> Codes = { { TEXT("give"), 0 }, { TEXT("want"), 1 }, { TEXT("takegive"), 2 }, { TEXT("takewant"), 3 }, { TEXT("submit"), 10 }, { TEXT("fair"), 11 },
			{ TEXT("clear"), 12 }, { TEXT("accept"), 20 }, { TEXT("reject"), 21 }, { TEXT("edit"), 22 } };
		if (Args.Num() >= 2 && Args[0] == TEXT("open")) { PC->OpenDealTable(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1), Args.Num() >= 3 && Args[2] == TEXT("demand")); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("view")) { PC->OpenIncomingDeal(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1)); }
		else if (Args.Num() >= 1 && Codes.Contains(Args[0])) { PC->DealActionForDev(Codes[Args[0]], Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 0); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeDealTableForDev());
	}

	/** 外交面板（玩家介入 E-4c）：照面板操作 */
	void DiploPanelCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC) { return; }
		if (Args.Num() >= 2 && Args[0] == TEXT("open")) { PC->OpenDiploPanel(ParseCiv(*Mode->GetSimWorldForDev(), Args, 1)); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("click")) { PC->ClickDiploForDev(FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("confirm")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("clicked confirm") : TEXT("no confirm dialog")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeDiploPanelForDev());
	}

	/** 政令面板（玩家介入 E-3b）：照面板操作 */
	void PolicyPanel(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("open")) { PC->OpenPolicyPanel(0); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("page")) { PC->SetPolicyPageForDev(Args[1] == TEXT("methods") ? 1 : Args[1] == TEXT("church") ? 2 : Args[1] == TEXT("memorials") ? 3 : 0); }
		else if (Args.Num() >= 2 && (Args[0] == TEXT("adopt") || Args[0] == TEXT("pick")))
		{
			if (Args[0] == TEXT("adopt")) { const FRegimeDef* Def = XWRegime::Find(FName(*Args[1])); PC->SetPolicyPageForDev(0); }
			if (Args[0] == TEXT("pick")) { PC->SetPolicyPageForDev(1); }
			if (!PC->ClickPolicyChoiceForDev(Args[1])) { XW_DEV_LOG(TEXT("Not on the panel: %s"), *Args[1]); }
		}
		else if (Args.Num() >= 1 && Args[0] == TEXT("confirm")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("clicked confirm") : TEXT("no confirm dialog")); }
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
			if (Args[0] == TEXT("open"))   // 打开献祭与神谕面板（D-6b）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->OpenOraclePanel(); }
			}
			else if (Args[0] == TEXT("click") && Args.Num() >= 3)   // 点面板上第几行祭品的第几个按钮（从 0 数，D-6c 验收用）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->ClickOracleForDev(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])); }
			}
			else if (Args[0] == TEXT("host") && Args.Num() >= 3)   // 第几行祭品选第几个主持者
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->PickOracleHostForDev(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])); }
			}
			else if (Args[0] == TEXT("confirm"))   // 确认框开着时当作点了确认（献本国的人）
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("clicked confirm") : TEXT("no confirm dialog")); }
			}
			else if (Args[0] == TEXT("luxury") && Args.Num() >= 2)   // 勾 / 取消一种奇珍
			{
				if (AXWDemoPlayerController* PC = GetPC(Mode)) { PC->ToggleOracleLuxuryForDev(FName(*Args[1])); }
			}
			else if (Args[0] == TEXT("deal") && Args.Num() >= 2)   // 直接接下一条模板（第一版落地 L5b）：deal <模板 Id> [档位]
			{
				const bool bOk = XWOracles::Deal(World, FNetNode::Of(Player), World.FindGodOf(Player), FName(*Args[1]), Args.Num() >= 3 ? FCString::Atoi(*Args[2]) : 0);
				XW_DEV_LOG(TEXT("Deal oracle: %s"), bOk ? TEXT("done") : TEXT("no such template or no target"));
			}
			else if (Args[0] == TEXT("fulfill") || Args[0] == TEXT("expire"))   // fulfill / expire [side]
			{
				const EOracleLine Line = Args.Num() >= 2 && Args[1] == TEXT("side") ? EOracleLine::Side : EOracleLine::Main;
				if (Args[0] == TEXT("fulfill")) { XWOracles::Fulfill(World, FNetNode::Of(Player), World.FindGodOf(Player), Line); }
				else { XWOracles::Expire(World, FNetNode::Of(Player), World.FindGodOf(Player), Line); }
			}
		}
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			if (C) { XW_DEV_LOG(TEXT("  %s: %s"), *C->Name, *XWOracles::DescribeHand(World, Civ)); }
		}
		if (AXWDemoPlayerController* PC = GetPC(Mode)) { XW_DEV_LOG(TEXT("Panel:\n%s"), *PC->DescribeOraclePanelForDev()); }   // D-6c
		for (const FOracleSeat& S : World.Oracles.Seats)   // 神选的个人神谕（只有他和神知道；开发命令看完整）
		{
			if (S.bClosed || !S.IsPerson()) { continue; }
			XW_DEV_LOG(TEXT("  chosen %s: main %s / side %s"), *XWNetwork::GetNodeName(World, S.Receiver), S.Main.IsSet() ? *XWOracles::DescribeTask(World, S, S.Main) : TEXT("-"), S.Side.IsSet() ? *XWOracles::DescribeTask(World, S, S.Side) : TEXT("-"));
		}
		XW_DEV_LOG(TEXT("templates: %d"), XWOracles::GetAll().Num());
		for (const FOracleTemplate& D : XWOracles::GetAll()) { XW_DEV_LOG(TEXT("  %s (%s) %s %s tier %d-%d"), *D.Name, *D.Id.ToString(), GetOracleLineId(D.Line), GetOracleKindId(D.Kind), D.TierMin, D.TierMax); }
	}

	void StarChart(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("open")) { PC->OpenStarChartForDev(); }
		else if (Args.Num() >= 1) { PC->PickStarForDev(FName(*Args[0])); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeStarChart());
	}

	void CityTab(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Tab <0 yields | 4 districts | 1 purchase | 2 people | 5 vault | 3 defense | 6 morale>")); return; }
		PC->OpenCityTabForDev(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("City panel switched to page %s"), *Args[0]);
	}

	/** 选中一座城（和点地图上的城一样；网页层在时打开网页城市页，L9a-7 验收用） */
	void CitySelect(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!Mode || !PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Select <city index | ->")); return; }
		if (Args[0] == TEXT("-")) { PC->SelectCity(FCityHandle()); return; }
		const FCityHandle City = ParseCity(*Mode->GetSimWorldForDev(), Args, 0);
		if (City.IsSet()) { PC->SelectCity(City); XW_DEV_LOG(TEXT("Selected city %s"), *Args[0]); }
	}

	void CityPlaceAt(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.PlaceAt <tile> [confirm]")); return; }
		XW_DEV_LOG(TEXT("%s"), *PC->PlaceAtForDev(FCString::Atoi(*Args[0]), Args.Num() >= 2 && Args[1] == TEXT("confirm")));
	}

	void CityPanel(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1) { PC->PressCityPanelEntry(FCString::Atoi(*Args[0])); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeCityPanel());
	}

	/** 人物面板的装备 / 术式槽（E-6a）：bGear = 装备（槽号 0 武器 / 1 防具），否则术式（槽号 1~4）；选 n = 列表第 n 项（从 0 数） */
	void UnitSlotCmd(const TArray<FString>& Args, bool bGear)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 2)
		{
			const int32 N = FCString::Atoi(*Args[1]);
			const int32 Slot = bGear ? N : N - 1;
			if (Args[0] == TEXT("swap")) { PC->OnPersonPanelSlot(bGear ? 1 : 3, Slot); }
			else if (Args[0] == TEXT("unequip") || Args[0] == TEXT("unslot")) { PC->OnPersonPanelSlot(bGear ? 0 : 2, Slot); }
			else if (Args[0] == TEXT("pick")) { PC->OnPersonPanelSlot(4, N); }
		}
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePersonPanel());
	}
	void UnitGear(const TArray<FString>& Args) { UnitSlotCmd(Args, true); }
	/** 晋升弹窗（E-6b）：开 = 对选中的人打开；换 n = 展开 / 收起第 n 件（从 0 数）；选 n = 换上列表第 n 项；术式 n；确认 = 点「晋升」；确认框 = 点确认框 */
	void UnitPromote(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("open")) { PC->OpenPromote(PC->GetSelectedPerson()); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("swap")) { PC->OnPromoteAction(0, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("pick")) { PC->OnPromoteAction(1, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 2 && Args[0] == TEXT("skill")) { PC->OnPromoteAction(2, FCString::Atoi(*Args[1])); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("confirm")) { PC->OnPromoteAction(10, 0); }
		else if (Args.Num() >= 1 && Args[0] == TEXT("dialog")) { XW_DEV_LOG(TEXT("%s"), PC->ConfirmPendingForDev() ? TEXT("clicked confirm") : TEXT("no confirm dialog")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePromoteForDev());
	}
	void UnitSkill(const TArray<FString>& Args) { UnitSlotCmd(Args, false); }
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
		if (Args.Num() >= 1 && Args[0] == TEXT("close")) { PC->CloseGameOver(); }
		else if (Args.Num() >= 1) { PC->OpenGameOver(Args[0] == TEXT("awakening")); }
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeGameOverForDev());
	}
	/** 快捷键（E-8b）：当作按了这个键（T / P / R / K / C / N），走同一个处理函数 */
	void DevKey(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Key <T | P | R | K | C | N>")); return; }
		bool bOk = false;
		const FString Note = PC->HandleHotkey(FName(*Args[0].ToUpper()), bOk);
		XW_DEV_LOG(TEXT("Key %s: %s%s"), *Args[0].ToUpper(), bOk ? TEXT("") : TEXT("failed: "), *Note);
	}
	/** 设置（E-8a）：大模型 开 / 关（存进设置文件、当场生效）· 指引 开 / 关（这一局）；不带参数打状态。密钥只说有没有 */
	void SettingsCmd(const TArray<FString>& Args)
	{
		UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
		AXWDemoGameMode* Mode = GetMode();
		if (Args.Num() >= 2 && Settings && Args[0] == TEXT("llm"))
		{
			Settings->SetLLMEnabled(Args[1] == TEXT("on"));
			Settings->SaveSettings();
			XWLLM::SetEnabled(Settings->IsLLMEnabled());
		}
		else if (Args.Num() >= 2 && Mode && Args[0] == TEXT("tutorial")) { Mode->SetTutorialOn(Args[1] == TEXT("on")); }
		FString Where;
		const bool bKey = !XWLLM::FindApiKey(Where).IsEmpty();
		XW_DEV_LOG(TEXT("Settings: model %s (settings file %s), autosave every %d turns, tutorial (this game) %s, API key %s"),
			XWLLM::IsEnabled() ? TEXT("on") : TEXT("off"), Settings && Settings->IsLLMEnabled() ? TEXT("on") : TEXT("off"),
			Settings ? Settings->GetAutosaveIntervalTurns() : -1, Mode ? (Mode->IsTutorialOn() ? TEXT("on") : TEXT("off")) : TEXT("—"),
			bKey ? *FString::Printf(TEXT("configured (from %s)"), *Where) : TEXT("not configured"));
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
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Tile.PickAt <x> <y> [pick] (viewport pixels; as if the mouse were there; \"pick\" also clicks)")); return; }
		const bool bClick = Args.Num() >= 3 && Args[2] == TEXT("pick");
		const int32 Tile = PC->SimulatePointer(FVector2D(FCString::Atof(*Args[0]), FCString::Atof(*Args[1])), bClick);
		FVector2D Back = FVector2D::ZeroVector;   // 那一格的格心顶面投回屏幕在哪（应该就在点的地方附近）
		const AXWMapRenderer* Renderer = GetMode() ? GetMode()->GetMapRenderer() : nullptr;
		if (Renderer && Tile != INDEX_NONE) { PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Back); }
		XW_DEV_LOG(TEXT("(%s, %s) points at tile %d%s; its center is at screen (%.0f, %.0f)"), *Args[0], *Args[1], Tile, bClick ? TEXT(", selected") : TEXT(""), Back.X, Back.Y);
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
				XW_DEV_LOG(TEXT("  tile %d projects to (%.0f, %.0f), picked %d (maybe hidden behind a higher tile)"), Tile, Px.X, Px.Y, Got);
			}
		}
		XW_DEV_LOG(TEXT("Pick self-check: %d tiles on screen, %d picked back to the same tile"), Tried, Same);
	}

	void HighlightRange(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Highlight.Range <tile> <radius> [move | attack | place | unavailable | gradient] (test-draws a range; gradient = per-tile color by distance)")); return; }
		const int32 Center = FCString::Atoi(*Args[0]);
		const int32 Radius = FMath::Max(0, FCString::Atoi(*Args[1]));
		const FString Kind = Args.Num() >= 3 ? Args[2] : FString(TEXT("move"));
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(Center, Radius, Tiles);
		Tiles.RemoveAll([&World](int32 T) { return !World.GetGrid().IsValidIndex(T); });
		FXWMapHighlights& H = PC->GetMapHighlights();
		if (Kind == TEXT("gradient"))
		{
			for (int32 T : Tiles)
			{
				const float K = Radius > 0 ? 1.0f - (float)World.GetGrid().GetDistance(Center, T) / (Radius + 1) : 1.0f;
				H.TileFills.Add(T, FLinearColor(0.2f + 0.6f * (1.0f - K), 0.3f + 0.6f * K, 0.25f, 0.45f));
			}
			XW_DEV_LOG(TEXT("Colored %d tiles"), Tiles.Num());
			return;
		}
		const FLinearColor Color = Kind == TEXT("attack") ? XWHighlightColors::Attack : Kind == TEXT("place") ? XWHighlightColors::Place
			: Kind == TEXT("unavailable") ? XWHighlightColors::Unusable : XWHighlightColors::Move;
		H.SetRange(FName(*Kind), Tiles, Color);
		XW_DEV_LOG(TEXT("Range %s: centered on tile %d, radius %d, %d tiles"), *Kind, Center, Radius, Tiles.Num());
	}

	// --- 选首都（玩家介入 A-4c）：截图验证用 ---

	void CapitalClick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Capital.Click <tile | recommended> (as if this tile were clicked while choosing the capital)")); return; }
		if (!PC->IsPickingCapital()) { XW_DEV_LOG(TEXT("Not choosing a capital now")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("recommended"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*GetMode()->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		PC->ClickCapitalTile(Tile);
		XW_DEV_LOG(TEXT("Choose capital: clicked tile %d (%s)"), Tile, *XWYogStart::WhyNotSite(*GetMode()->GetSimWorldForDev(), Tile));
	}

	void CapitalConfirm(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		PC->ConfirmCapitalForDev(Args.Num() >= 1 ? Args[0] : FString());
		XW_DEV_LOG(TEXT("Choose capital: clicked Found"));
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
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Child.Pick <n> (picks candidate n from 0 while the picker is open)")); return; }
		XW_DEV_LOG(TEXT("%s"), PC->PickChildForDev(FCString::Atoi(*Args[0])) ? TEXT("picked") : TEXT("the picker is not open"));
	}

	void ChildConfirm(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("%s"), PC->ConfirmChildForDev(Args.Num() >= 1 ? Args[0] : FString()) ? TEXT("clicked Confirm") : TEXT("the picker is not open"));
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
		XW_DEV_LOG(TEXT("%d events (%d blocking):"), Events.Num(), Blocking);
		for (const FPlayerEvent& E : Events)
		{
			XW_DEV_LOG(TEXT("  %s | %s | %s%s"), *E.Kind.ToString(), E.bBlocking ? TEXT("block") : TEXT("remind"), *E.Text, E.bReady ? TEXT("") : TEXT(" (no UI yet)"));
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
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Select <person> (selects a Yog person on the map; - = clear)")); return; }
		if (Args[0] == TEXT("-")) { PC->SelectPerson(FPersonHandle()); return; }
		const FPersonHandle Who = ParsePerson(*Mode->GetSimWorldForDev(), Args, 0);
		if (!Who.IsSet()) { return; }
		PC->SelectPerson(Who);
		XW_DEV_LOG(TEXT("Selected: %s"), PC->GetSelectedPerson().IsSet() ? TEXT("yes") : TEXT("not selected (not a Yog person on the map or in an own city)"));
	}

	void UnitPreview(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
		if (!PC || !Renderer || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Preview <tile> (as if hovering this tile; draws the path preview for the selected person)")); return; }
		FVector2D Px;
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Px)) { XW_DEV_LOG(TEXT("this tile is not on screen")); return; }
		XW_DEV_LOG(TEXT("hovering tile %d (screen %.0f, %.0f) -> picked %d"), Tile, Px.X, Px.Y, PC->SimulatePointer(Px, false));
	}

	void UnitGoTo(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.GoTo <tile> (the selected person walks there, like a right click)")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("Go to tile %s: %s (%s)"), *Args[0], R.bOk ? TEXT("ordered") : TEXT("failed"), *R.Text);
	}

	void UnitAttack(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Attack <tile> (the selected person attacks the enemy or city there, like right-clicking an enemy)")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("Attack tile %s: %s (%s)"), *Args[0], R.bOk ? TEXT("done") : TEXT("failed"), *R.Text);
	}

	void UnitPass(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		const FCommandResult R = PC->PassSelected();
		XW_DEV_LOG(TEXT("Pass: %s (%s)"), R.bOk ? TEXT("done") : TEXT("failed"), *R.Text);
	}

	void HighlightClear(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(GetMode());
		if (!PC) { return; }
		FXWMapHighlights& H = PC->GetMapHighlights();
		H.ClearRanges();
		H.TileFills.Reset();
		H.Selected = INDEX_NONE;
		XW_DEV_LOG(TEXT("Highlights cleared (ranges, gradient, selection)"));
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

	/**
	 * 截图用（低模地图美术 M-3f）：找一格某种地貌 / 地形，把镜头对过去（转给 XW.Look.Goto）。
	 * 参数里的英文 Id 都是过滤条件（地貌、地形、起伏任意组合），#n 取第 n 个，大于 100 的数是镜头距离；
	 * 同类邻格多的排前面，截出来是成片的
	 */
	void LookFind(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Look.Find <feature / terrain / elevation Id...> [#n] [distance]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FWorldMap& Map = World.GetMap();
		// 城与区域（低模地图美术 M-8）：City 对到第一座首都，D.<区域 Id> 对到第 #n 格这种区域（D 列出各种区域的个数）
		if (Args[0] == TEXT("City") || Args[0] == TEXT("D") || Args[0].StartsWith(TEXT("D.")))
		{
			const int32 W = Map.GetGrid().GetWidth();
			int32 Nth = 0;
			FString Distance;
			for (int32 I = 1; I < Args.Num(); ++I)
			{
				if (Args[I].StartsWith(TEXT("#"))) { Nth = FCString::Atoi(*Args[I].RightChop(1)); }
				else if (Args[I].IsNumeric()) { Distance = Args[I]; }
			}
			int32 Target = INDEX_NONE;
			if (Args[0] == TEXT("City"))
			{
				TArray<FCityHandle> Cities;
				World.GetCities().GetAllCities(Cities);
				for (FCityHandle H : Cities)
				{
					const FCity* C = World.GetCities().Find(H);
					if (C && C->bIsCapital && Nth-- == 0) { Target = C->CenterTile; break; }
				}
			}
			else
			{
				TArray<FDistrictHandle> All;
				World.GetDistricts().GetAllDistricts(All);
				TMap<FString, int32> Counts;
				const FString Want = Args[0].RightChop(2);
				for (FDistrictHandle H : All)
				{
					const FDistrict* Dist = World.GetDistricts().Find(H);
					if (!Dist) { continue; }
					const FString Id = GetDistrictTypeId(Dist->Type);
					Counts.FindOrAdd(Id)++;
					if (Target == INDEX_NONE && Id == Want && Nth-- == 0) { Target = Dist->TileIndex; }
				}
				if (Args[0] == TEXT("D"))
				{
					FString List;
					for (const TPair<FString, int32>& P : Counts) { List += FString::Printf(TEXT(" %s=%d"), *P.Key, P.Value); }
					XW_DEV_LOG(TEXT("XW.Look.Find: districts on this map:%s"), *List);
					return;
				}
			}
			if (Target == INDEX_NONE) { XW_DEV_LOG(TEXT("XW.Look.Find: no %s"), *Args[0]); return; }
			XW_DEV_LOG(TEXT("XW.Look.Find: %s -> (%d, %d)"), *Args[0], Target % W, Target / W);
			if (GEngine && GEngine->GameViewport)
			{
				GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), Target % W, Target / W, *Distance));
			}
			return;
		}
		// 神迹：NW 列出这张图上有哪些，NW.<Id> 对到它的锚点格（M-5a）
		if (Args[0] == TEXT("NW") || Args[0].StartsWith(TEXT("NW.")))
		{
			const int32 W = Map.GetGrid().GetWidth();
			FString List;
			for (const FLandmarkInstance& L : World.GetGenResult().Landmarks)
			{
				if (L.Tiles.Num() == 0) { continue; }
				List += FString::Printf(TEXT(" %s=%d,%d"), *L.DefId.ToString(), L.Tiles[0] % W, L.Tiles[0] / W);
				if (L.DefId == FName(*Args[0]) && GEngine && GEngine->GameViewport)
				{
					XW_DEV_LOG(TEXT("XW.Look.Find: %s -> (%d, %d)"), *Args[0], L.Tiles[0] % W, L.Tiles[0] / W);
					GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), L.Tiles[0] % W, L.Tiles[0] / W, Args.Num() > 1 ? *Args[1] : TEXT("")));
					return;
				}
			}
			XW_DEV_LOG(TEXT("XW.Look.Find: wonders on this map:%s"), *List);
			return;
		}
		int32 Feature = -1, Terrain = -1, Elevation = -1, Nth = 0;
		FString Distance;
		for (const FString& A : Args)
		{
			if (A.StartsWith(TEXT("#"))) { Nth = FCString::Atoi(*A.RightChop(1)); continue; }
			if (A.IsNumeric()) { Distance = A; continue; }
			bool bKnown = false;
			for (int32 K = 0; K < (int32)EFeatureType::Num && !bKnown; ++K) { if (A == GetFeatureId((EFeatureType)K)) { Feature = K; bKnown = true; } }
			for (int32 K = 0; K < (int32)ETerrainType::Num && !bKnown; ++K) { if (A == GetTerrainId((ETerrainType)K)) { Terrain = K; bKnown = true; } }
			for (int32 K = 0; K < (int32)EElevationType::Num && !bKnown; ++K) { if (A == GetElevationId((EElevationType)K)) { Elevation = K; bKnown = true; } }
			if (!bKnown) { XW_DEV_LOG(TEXT("XW.Look.Find: unknown Id %s"), *A); return; }
		}
		auto Matches = [&](int32 Index)
		{
			const FTile& T = Map.GetTile(Index);
			return (Feature < 0 || (int32)T.Feature == Feature) && (Terrain < 0 || (int32)T.Terrain == Terrain) && (Elevation < 0 || (int32)T.Elevation == Elevation);
		};
		TArray<TPair<int32, int32>> Found;   // 同类邻格数, 格
		TArray<int32> Near;
		for (int32 Index = 0; Index < Map.GetTileCount(); ++Index)
		{
			if (!Matches(Index)) { continue; }
			Map.GetGrid().GetNeighbors(Index, Near);
			int32 Score = 0;
			for (int32 N : Near) { Score += Matches(N) ? 1 : 0; }
			Found.Add({ Score, Index });
		}
		if (Found.Num() == 0) { XW_DEV_LOG(TEXT("XW.Look.Find: no tile matches")); return; }
		Found.Sort([](const TPair<int32, int32>& L, const TPair<int32, int32>& R) { return L.Key != R.Key ? L.Key > R.Key : L.Value < R.Value; });
		const int32 Index = Found[FMath::Clamp(Nth, 0, Found.Num() - 1)].Value;
		const int32 W = Map.GetGrid().GetWidth();
		XW_DEV_LOG(TEXT("XW.Look.Find: %d matches, #%d -> tile %d (%d, %d), %d alike neighbours"), Found.Num(), Nth, Index, Index % W, Index / W, Found[FMath::Clamp(Nth, 0, Found.Num() - 1)].Key);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), Index % W, Index / W, *Distance));
		}
	}

	/** 地图右键菜单（L9a-14）：在这一格开菜单；带 pick 就当作点了第一项（亲临） */
	void MapMenuCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!Mode || !PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Map.Menu <col> <row> [pick | lit | <item>] | XW.Map.Menu #<tile> [pick | lit | <item>]")); return; }
		const bool bIndex = Args[0].StartsWith(TEXT("#"));
		if (!bIndex && Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Map.Menu <col> <row> [pick | lit] | XW.Map.Menu #<tile> [pick | lit]")); return; }
		const int32 Tile = bIndex ? FCString::Atoi(*Args[0].Mid(1)) : Mode->GetSimWorldForDev()->GetGrid().ToIndex(FHexOffset(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1])));
		if (Args.Last() == TEXT("lit"))   // 只改状态、不走规则（主角没到司祭时看那一片亮起）
		{
			Mode->GetSimWorldForDev()->YogAbilities.PresenceTile = Tile;
			XW_DEV_LOG(TEXT("Presence tile set to %d (state only)"), Tile);
			return;
		}
		const int32 Plain = bIndex ? 1 : 2;   // 后面还有一个不是 pick 的词：点名点那一项（L9a-14 补：Look、Send、Send.<敕令>）
		const FName Item = Args.Num() > Plain && Args.Last() != TEXT("pick") ? FName(*Args.Last()) : NAME_None;
		const bool bOk = PC->OpenMapMenuForDev(Tile, Args.Last() == TEXT("pick"), Item);
		XW_DEV_LOG(TEXT("Map menu at tile %d: %s"), Tile, bOk ? TEXT("opened") : TEXT("not opened (no protagonist or bad tile)"));
		for (const FXWMapMenuItem& It : PC->GetMapMenuItemsForDev()) { XW_DEV_LOG(TEXT("  %s  %s  %s%s"), *It.Id.ToString(), *It.Label, *It.Note, It.bEnabled ? TEXT("") : *(TEXT("  (") + It.Why + TEXT(")"))); }
	}

	/** 建改良（看工地用，L9a-14）：照玩家指令「建改良」下（`XW.Cmd` 的 JSON 带逗号，-ExecCmds 里写不进去） */
	void MapImproveCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Map.Improve <person> <improvement Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FXWCommand C;
		C.Verb = ECommandVerb::Improve;
		C.Source = ECommandSource::Dev;
		C.Issuer = ParsePerson(World, Args, 0);
		C.Id = FName(*Args[1]);
		if (!C.Issuer.IsSet()) { return; }
		const FCommandResult Result = XWCommand::Issue(World, C);
		XW_DEV_LOG(TEXT("Improve %s: %s (%s)"), *Args[1], *Result.Code, *Result.Text);
	}

	/**
	 * 只改灾害状态、不走规则（看地图小标用，L9a-14）：XW.Disaster <city index> <flood | drought | plague | plague2 | close | clear>；
	 * XW.Disaster infect <person>
	 */
	void DisasterCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Disaster <city index> <flood | drought | plague | plague2 | close | clear> | XW.Disaster infect <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Turn = World.GetCurrentTurn();
		if (Args[0] == TEXT("infect"))
		{
			const FPersonHandle Who = ParsePerson(World, Args, 1);
			if (!Who.IsSet()) { return; }
			World.Disasters.Infected.Add(Who, Turn + 6);
			XW_DEV_LOG(TEXT("Infected %s"), *XWFamily::GetDisplayName(World, Who));
			return;
		}
		const FCityHandle City = ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		FCityDisaster& D = World.Disasters.Cities.FindOrAdd(City);
		const FString& What = Args[1];
		if (What == TEXT("flood")) { D.LastFlood = Turn; }
		else if (What == TEXT("drought")) { D.DroughtUntil = Turn + 6; }
		else if (What == TEXT("plague") || What == TEXT("plague2")) { D.PlagueLevel = What == TEXT("plague2") ? 2 : 1; D.PlagueUntil = Turn + 6; }
		else if (What == TEXT("close")) { D.bQuarantined = true; }
		else if (What == TEXT("clear")) { D = FCityDisaster(); }
		else { XW_DEV_LOG(TEXT("Unknown: %s"), *What); return; }
		XW_DEV_LOG(TEXT("City %s: plague %d, drought %s, flood %s, closed %s"), *Args[0], XWDisasters::GetPlagueLevel(World, City),
			XWDisasters::IsDrought(World, City) ? TEXT("yes") : TEXT("no"), D.LastFlood == Turn ? TEXT("yes") : TEXT("no"), XWDisasters::IsQuarantined(World, City) ? TEXT("yes") : TEXT("no"));
	}

	/** 过几秒再执行一条控制台命令（看界面、截图用：-ExecCmds 里的命令是同一帧一起跑的） */
	void DevLater(const TArray<FString>& Args)
	{
		if (Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Later <seconds> <command...>")); return; }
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
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Check <person> (lists which story roles they can play now)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWStory::ListRoles(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 敕令（第一版落地 L3b，用户定问题 7 乙：开发命令）：键=值 的参数填进指令 */
	bool FillEdictArgs(const FXWWorld& World, const TArray<FString>& Args, int32 From, FXWCommand& C)
	{
		for (int32 I = From; I < Args.Num(); ++I)
		{
			FString Key, Value;
			if (!Args[I].Split(TEXT("="), &Key, &Value)) { XW_DEV_LOG(TEXT("Bad argument (want key=value): %s"), *Args[I]); return false; }
			Key = Key.ToLower();
			const TArray<FString> One = { Value };
			if (Key == TEXT("target")) { C.Target = ParsePerson(World, One, 0); }
			else if (Key == TEXT("actor")) { C.Actor = ParsePerson(World, One, 0); }
			else if (Key == TEXT("member")) { C.People.Add(ParsePerson(World, One, 0)); }
			else if (Key == TEXT("promise")) { C.Promises.Add(ParsePerson(World, One, 0)); }
			else if (Key == TEXT("city")) { C.TargetCity = ParseCity(World, One, 0); C.City = C.TargetCity; }
			else if (Key == TEXT("civ")) { C.TargetCiv = ParseCiv(World, One, 0); }
			else if (Key == TEXT("amount")) { C.Amount = FCString::Atof(*Value); }
			else if (Key == TEXT("slot")) { C.Slot = FCString::Atoi(*Value); }
			else if (Key == TEXT("flag")) { C.bFlag = Value == TEXT("1") || Value.ToLower() == TEXT("true"); }
			else if (Key == TEXT("scheme")) { C.Scheme = FCString::Atoi(*Value); }
			else if (Key == TEXT("review")) { C.Review = Value.ToLower() == TEXT("force") ? (uint8)EEdictReviewMode::Force : Value.ToLower() == TEXT("pressure") ? (uint8)EEdictReviewMode::Pressure : 0; }
			else if (Key == TEXT("item"))
			{
				FString A, B;
				if (!Value.Split(TEXT("."), &A, &B)) { XW_DEV_LOG(TEXT("item=<index.generation>")); return false; }
				C.Item = FItemHandle(FCString::Atoi(*A), FCString::Atoi(*B));
			}
			else { XW_DEV_LOG(TEXT("Unknown key: %s"), *Key); return false; }
		}
		return true;
	}

	/** XW.Edict：不带参数列敕令；<Id> [键=值…] 以玩家身份下；review <Id> [键=值…] 只看过审怎么投 */
	void Edict(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() == 0)
		{
			for (const FEdictDef& D : XWEdicts::GetAll())
			{
				const FString State = !D.Status.IsNone() ? TEXT(" pending ") + D.Status.ToString() : (XWEdicts::IsUnlocked(World, Civ, D) ? FString(TEXT(" unlocked")) : FString(TEXT(" locked")));
				const FString Wraps = D.Verb != ECommandVerb::Num ? TEXT(" wraps ") + FString(GetCommandVerbId(D.Verb)) : FString();
				XW_DEV_LOG(TEXT("%s (%s) %s %s%s%s"), *D.Id.ToString(), *D.DisplayName, GetEdictClassId(D.Class), GetEdictSettleId(D.Settle), *State, *Wraps);
			}
			XW_DEV_LOG(TEXT("Reign: %s | Legitimacy %.0f"), *XWEdicts::GetReignText(World, Civ), XWAuthority::GetLegitimacy(World, Civ));
			return;
		}
		const bool bReviewOnly = Args[0] == TEXT("review");
		const int32 IdAt = bReviewOnly ? 1 : 0;
		const FEdictDef* Def = Args.IsValidIndex(IdAt) ? XWEdicts::Find(FName(*Args[IdAt])) : nullptr;
		if (!Def) { XW_DEV_LOG(TEXT("Usage: XW.Edict [review] <Id> [target=<person>] [actor=<person>] [member=<person>...] [city=<i>] [civ=<i>] [amount=<n>] [slot=<n>] [flag=1] [review=pressure|force] [promise=<person>...] [scheme=<id>] [item=<i.g>]")); return; }
		FXWCommand C;
		C.Verb = Def->Verb != ECommandVerb::Num ? Def->Verb : ECommandVerb::IssueEdict;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		C.Id = Def->Verb != ECommandVerb::Num ? FName() : Def->Id;
		if (!FillEdictArgs(World, Args, IdAt + 1, C)) { return; }
		if (bReviewOnly || XWEdicts::NeedsReview(World, *Def, C))
		{
			const FEdictReviewResult R = XWEdicts::Review(World, Civ, *Def, C);
			XW_DEV_LOG(TEXT("Review %s: %s, %d yes / %d no, passed %d (force costs %.0f legitimacy)"), *Def->Id.ToString(), GetRegimeReviewId(R.Kind), R.Yes, R.No, R.bPassed ? 1 : 0, R.ForcePenalty);
			for (const FEdictVote& V : R.Votes)
			{
				const FPerson* P = World.GetEntities().FindPerson(V.Person);
				XW_DEV_LOG(TEXT("  %s will %.1f %s"), P ? *P->Name : TEXT("?"), V.Will, V.bYes ? TEXT("yes") : TEXT("no"));
			}
			if (bReviewOnly) { return; }
		}
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Edict %s: %s | %s"), *Def->Id.ToString(), *Result.Code, *Result.Text);
	}

	/** XW.Scheme：不带参数列谋划；open <目标种类> [target=<person>] [civ=<i>]；close <id> */
	void Scheme(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("Schemes %d / %d"), XWEdicts::CountActiveSchemes(World, Civ), XWEdicts::GetSchemeLimit(World, Civ));
			for (const FScheme& S : World.Edicts.Schemes)
			{
				XW_DEV_LOG(TEXT("  #%d %s target %s status %d turns %d-%d edicts %d"), S.Id, *S.Goal.ToString(), *XWNetwork::GetNodeName(World, S.Target), (int32)S.Status, S.StartTurn, S.Deadline, S.EdictCount);
			}
			return;
		}
		FXWCommand C;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		if (Args[0] == TEXT("open") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::OpenScheme;
			C.Id = FName(*Args[1]);
			if (!FillEdictArgs(World, Args, 2, C)) { return; }
		}
		else if (Args[0] == TEXT("close") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::CloseScheme;
			C.Slot = FCString::Atoi(*Args[1]);
		}
		else { XW_DEV_LOG(TEXT("Usage: XW.Scheme [open <Protect|Weaken|Befriend|Convert|Install|Cultivate> civ=<i>|target=<person>] [close <id>]")); return; }
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Scheme: %s | %s"), *Result.Code, *Result.Text);
	}

	/** XW.Memo（第一版落地 L3c）：不带参数列王手里的奏章（加 inner 带心声，all 连批过的、被压下的）；<Id> approve|reject|amend|hold|read [target=] [amount=]；inner <Id>；delegate <组> [person] */
	void Memo(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		const bool bInner = Args.Contains(TEXT("inner")) && Args.Num() == 1;
		const bool bAll = Args.Contains(TEXT("all"));
		if (Args.Num() == 0 || bInner || bAll)
		{
			for (const FMemorial& M : World.Memorials.List)
			{
				if (M.Civ != Civ || (!bAll && M.Status != EMemorialStatus::Pending && M.Status != EMemorialStatus::Held)) { continue; }
				const FPerson* A = World.GetEntities().FindPerson(M.Author);
				const FPerson* H = World.GetEntities().FindPerson(M.Holder);
				XW_DEV_LOG(TEXT("#%d %s %s by %s at %s %s%s%s | %s"), M.Id, *M.Cause.ToString(), GetMemorialFormId(M.Form), A ? *A->Name : TEXT("?"), H ? *H->Name : TEXT("?"), GetMemorialStatusId(M.Status),
					M.bUrgent ? TEXT(" urgent") : TEXT(""), XWMemorials::IsTruthful(World, M) ? TEXT("") : TEXT(" untrue"), *XWMemorials::RenderSaid(World, M));
				if (bInner || bAll) { XW_DEV_LOG(TEXT("    inner: %s"), *XWMemorials::RenderInner(World, M)); }
			}
			for (const TPair<FName, FPersonHandle>& D : World.Memorials.Delegates)
			{
				const FPerson* P = World.GetEntities().FindPerson(D.Value);
				XW_DEV_LOG(TEXT("Delegate %s -> %s"), *D.Key.ToString(), P ? *P->Name : TEXT("?"));
			}
			return;
		}
		FXWCommand C;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		if (Args[0] == TEXT("inner") && Args.Num() >= 2) { C.Verb = ECommandVerb::ReadInner; C.Slot = FCString::Atoi(*Args[1]); }
		else if (Args[0] == TEXT("delegate") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::DelegateRescript;
			C.Id = FName(*Args[1]);
			if (Args.Num() >= 3) { C.Target = ParsePerson(World, Args, 2); }
		}
		else if (Args.Num() >= 2 && Args[0].IsNumeric())
		{
			static const TMap<FString, FName> Verdicts = { { TEXT("approve"), TEXT("Approve") }, { TEXT("reject"), TEXT("Reject") }, { TEXT("amend"), TEXT("Amend") }, { TEXT("hold"), TEXT("Hold") }, { TEXT("read"), TEXT("Read") } };
			const FName* V = Verdicts.Find(Args[1].ToLower());
			if (!V) { XW_DEV_LOG(TEXT("Verdict: approve | reject | amend | hold | read")); return; }
			C.Verb = ECommandVerb::Rescript;
			C.Slot = FCString::Atoi(*Args[0]);
			C.Id = *V;
			if (!FillEdictArgs(World, Args, 2, C)) { return; }
		}
		else { XW_DEV_LOG(TEXT("Usage: XW.Memo [inner|all] | <Id> approve|reject|amend|hold|read [target=] [amount=] | inner <Id> | delegate <Group> [person]")); return; }
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Memo: %s | %s"), *Result.Code, *Result.Text);
	}

	/** 规则兜底的决策框架（L8c3）：这个人最近的决策记录 */
	void AIWhy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.AI.Why <person> [decision]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle P = ParsePerson(World, Args, 0);
		TArray<FString> Lines;
		XWAIUtility::Describe(World, P, Args.Num() > 1 ? FName(*Args[1]) : NAME_None, Lines);
		if (Lines.Num() == 0) { XW_DEV_LOG(TEXT("AI.Why: no decision records")); }
		for (const FString& L : Lines) { XW_DEV_LOG(TEXT("AI.Why %s"), *L); }
	}

	/** 决策框架（L8c3）：这个人的 11 项倾向，并对一个决策点试挑一次（不改世界，不记录；默认样例决策点 Sample） */
	void AITry(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.AI.Try <person> [decision]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle P = ParsePerson(World, Args, 0);
		FString Line;
		for (int32 K = 0; K < (int32)ETendency::Num; ++K)
		{
			Line += FString::Printf(TEXT("%s%s %.0f"), Line.IsEmpty() ? TEXT("") : TEXT(", "), GetTendencyId((ETendency)K), XWAIUtility::GetTendency(World, P, (ETendency)K));
		}
		XW_DEV_LOG(TEXT("AI.Try tendencies%s: %s"), XWAIUtility::IsInGrip(World, P) ? TEXT(" (in the grip of the inferior function)") : TEXT(""), *Line);
		const FName Decision = Args.Num() > 1 ? FName(*Args[1]) : FName(TEXT("Sample"));
		FAIScored Picked;
		TArray<FAIScored> All;
		const bool bOk = XWAIUtility::PickDry(World, P, Decision, Picked, All);
		for (const FAIScored& S : All)
		{
			FString Parts;
			for (const TPair<FName, float>& Part : S.Parts) { Parts += FString::Printf(TEXT(" %s %.2f"), *Part.Key.ToString(), Part.Value); }
			XW_DEV_LOG(TEXT("AI.Try   %s rank %d weight %.3f |%s"), *S.Candidate.Option.ToString(), S.Rank, S.Weight, *Parts);
		}
		XW_DEV_LOG(TEXT("AI.Try %s -> %s"), *Decision.ToString(), bOk ? *Picked.Candidate.Option.ToString() : TEXT("nothing to pick"));
	}

	#undef XW_DEV_LOG

	#define XW_DEV_COMMAND(Var, Name, Help, Fn) \
		static FAutoConsoleCommand Var(TEXT(Name), TEXT(Help), FConsoleCommandWithArgsDelegate::CreateStatic(&Fn));

	XW_DEV_COMMAND(GXWDevAIWhy, "XW.AI.Why", "Rule AI decision framework (L8c3): the last decision records of a person (top 3 options, weights, consideration scores; * = picked). Usage: XW.AI.Why <person> [decision]", AIWhy)
	XW_DEV_COMMAND(GXWDevAITry, "XW.AI.Try", "Rule AI decision framework (L8c3): a person's 11 tendencies, then a dry pick at a decision point (default Sample; no world change). Usage: XW.AI.Try <person> [decision]", AITry)
	XW_DEV_COMMAND(GXWDevMemo, "XW.Memo", "Memorials (L3c): no args = the king's pending memorials (inner = with inner voice, all = every memorial); <Id> approve|reject|amend|hold|read [target=] [amount=]; inner <Id>; delegate <Group> [person]", Memo)
	XW_DEV_COMMAND(GXWDevEdict, "XW.Edict", "Edicts (L3b): no args = list; <Id> [key=value...] issues it as the player; review <Id> [key=value...] shows the votes. Keys: target actor member city civ amount slot flag review(pressure|force) promise scheme item", Edict)
	XW_DEV_COMMAND(GXWDevScheme, "XW.Scheme", "Schemes (L3b-7): no args = list; open <goal> civ=<i>|target=<person>; close <id>", Scheme)
	XW_DEV_COMMAND(GXWDevCivShow, "XW.Civ.Show", "Lists civilizations; with an index, shows its treasury, government, research, point pools, skill blueprints, cities, districts and projects. Usage: XW.Civ.Show [civ]", CivShow)
	XW_DEV_COMMAND(GXWDevDoc, "XW.Doc", "Documents (L1c): no args = last 10; demo <person> <true> <stated> [True|Concealed|Deceived]; alter <id> <editor> <value>", Doc)
	XW_DEV_COMMAND(GXWDevErrand, "XW.Errand", "Errands (L1b): no args = list; start <kind> <leader> [members...]; progress <id> <delta>; abandon <id>", Errand)
	XW_DEV_COMMAND(GXWDevLedger, "XW.Ledger", "Holdings ledger (L1a): no args = audit; [civ] = that treasury and its last 20 entries; cities [year] = every city's gold in / out by reason for a year (L4)", Ledger)
	XW_DEV_COMMAND(GXWDevYieldAdd, "XW.Yield.Add", "Adds yield to the treasury. Usage: XW.Yield.Add <yield> <amount> [civ]", YieldAdd)
	XW_DEV_COMMAND(GXWDevProgressShow, "XW.Progress.Show", "Shows researched / available / locked nodes of the three star chart trees. Usage: XW.Progress.Show [civ]", ProgressShow)
	XW_DEV_COMMAND(GXWDevProgressGrant, "XW.Progress.Grant", "Grants nodes at once (with prerequisites). Usage: XW.Progress.Grant <node Id | all> [civ]", ProgressGrant)
	XW_DEV_COMMAND(GXWDevDistrict, "XW.District", "Builds a district at once. Usage: XW.District <city> <district> [tile]", PlaceDistrict)
	XW_DEV_COMMAND(GXWDevBuild, "XW.Build", "Builds a building at once. Usage: XW.Build <city> <building Id>", Build)
	XW_DEV_COMMAND(GXWDevProjectStart, "XW.Project.Start", "Starts a district project. Usage: XW.Project.Start <city> <project Id>", ProjectStart)
	XW_DEV_COMMAND(GXWDevProjectStop, "XW.Project.Stop", "Stops a district project. Usage: XW.Project.Stop <city> <project Id>", ProjectStop)
	XW_DEV_COMMAND(GXWDevSkillGive, "XW.Skill.Give", "Gives a skill blueprint. Usage: XW.Skill.Give <skill> [civ] [unlock]", SkillGive)
	XW_DEV_COMMAND(GXWDevSkillFirst, "XW.Skill.First", "Chooses which blueprint unlocks first. Usage: XW.Skill.First <skill> [civ]", SkillFirst)
	XW_DEV_COMMAND(GXWDevSkillEquip, "XW.Skill.Equip", "Equips a skill on a person. Usage: XW.Skill.Equip <person> <skill> [slot=1]", SkillEquip)
	XW_DEV_COMMAND(GXWDevSkillUnequip, "XW.Skill.Unequip", "Unequips a skill. Usage: XW.Skill.Unequip <person> [slot=1]", SkillUnequip)
	XW_DEV_COMMAND(GXWDevAttack, "XW.Attack", "Attacks the standing enemy on a tile. Usage: XW.Attack <person> <tile>", AttackCmd)
	XW_DEV_COMMAND(GXWDevAttackTargets, "XW.Attack.Targets", "Lists enemies near this person and whether they can be attacked. Usage: XW.Attack.Targets <person>", AttackTargets)
	XW_DEV_COMMAND(GXWDevExecute, "XW.Execute", "Executes a downed enemy on the same tile. Usage: XW.Execute <person> <downed person>", ExecuteCmd)
	XW_DEV_COMMAND(GXWDevRescue, "XW.Rescue", "Rescues a downed ally on the same tile to the nearest city. Usage: XW.Rescue <person> <downed person>", RescueCmd)
	XW_DEV_COMMAND(GXWDevCityRaze, "XW.City.Raze", "Razes a just-captured city (capture turn only, not a capital). Usage: XW.City.Raze <city>", CityRaze)
	XW_DEV_COMMAND(GXWDevCityAttack, "XW.City.Attack", "City strike (defender attacks from the center; needs walls; once per turn). Usage: XW.City.Attack <city> <tile> [skill target tiles...]", CityAttack)
	XW_DEV_COMMAND(GXWDevBattleZones, "XW.Battle.Zones", "Lists battle areas and action queues: who has acted, whose turn it is. Usage: XW.Battle.Zones", BattleZones)
	XW_DEV_COMMAND(GXWDevBattlePass, "XW.Battle.Pass", "The person whose battle turn it is passes. Usage: XW.Battle.Pass <person>", BattlePass)
	XW_DEV_COMMAND(GXWDevPlan, "XW.Plan", "City build plan (L4-8): <city> = plan and the governor's proposal; <city> suggest = how the governor would rank it now; <city> add <District|Building|Wonder> <Id> [tile] = insert first; <city> adopt; <city> clear", Plan)
	XW_DEV_COMMAND(GXWDevFaction, "XW.Faction", "Factions (L3d-5): no args = every civ's factions (head, members, power, discontent, claimant, backlash); fill <org Id> sets discontent to 100", Faction)
	XW_DEV_COMMAND(GXWDevPolicies, "XW.Policies", "Policies (L3d-2; XW.Policy is the regime panel): no args = the player's policies (enacted, pushing, or why not); enact <Id> / revoke <Id> issues it as the player (staged review when someone reviews)", Policy)
	XW_DEV_COMMAND(GXWDevMethodList, "XW.Method.List", "Lists the precepts a civ can see (own god's): chosen or why not; policies are XW.Policy since L3d-2. Usage: XW.Method.List <civ>", MethodList)
	XW_DEV_COMMAND(GXWDevMethodChoose, "XW.Method.Choose", "Chooses a precept (one per group per era; changeable from the next era). Usage: XW.Method.Choose <civ> <precept Id>", MethodChoose)
	XW_DEV_COMMAND(GXWDevPreach, "XW.Preach", "Preaches to another civ's city. Usage: XW.Preach <person> <city>", PreachCmd)
	XW_DEV_COMMAND(GXWDevCityPurge, "XW.City.Purge", "During faith unrest, kills the believers of the new god (the city keeps its owner). Usage: XW.City.Purge <city>", CityPurge)
	XW_DEV_COMMAND(GXWDevCityMigrate, "XW.City.Migrate", "During faith unrest, the extraordinary leave and the city changes hands. Usage: XW.City.Migrate <city>", CityMigrate)
	XW_DEV_COMMAND(GXWDevCityRepair, "XW.City.Repair", "Queues repair of a pillaged improvement in the city's production. Usage: XW.City.Repair <city> <tile>", CityRepair)
	XW_DEV_COMMAND(GXWDevMonsterSpawn, "XW.Monster.Spawn", "Spawns a monster on a tile. Usage: XW.Monster.Spawn <species (name or Id)> <tile | near:person> [downed]", MonsterSpawn)
	XW_DEV_COMMAND(GXWDevMonsterList, "XW.Monster.List", "Lists monsters on the map (blood, battle state)", MonsterList)
	XW_DEV_COMMAND(GXWDevVault, "XW.Vault", "Lists the capital vault (with #index). Usage: XW.Vault [civ]", VaultShow)
	XW_DEV_COMMAND(GXWDevPromote, "XW.Promote", "Promotes by consuming appeasements (mortal to initiate for now; one tier higher gives a perfect promotion) and chooses a god skill. Usage: XW.Promote <person> <city> <god skill> <#appeasement...>", PromoteCmd)
	XW_DEV_COMMAND(GXWDevExploreStart, "XW.Explore.Start", "Sends a team to explore a site (L5d). Usage: XW.Explore.Start <site> <leader> [members...]", ExploreStartCmd)
	XW_DEV_COMMAND(GXWDevExploreChoose, "XW.Explore.Choose", "Picks the choice of the chapter waiting for the player. Usage: XW.Explore.Choose <site> <choice | Withdraw>", ExploreChooseCmd)
	XW_DEV_COMMAND(GXWDevExploreReveal, "XW.Explore.Reveal", "Lets a civ find exploration sites. Usage: XW.Explore.Reveal <civ index> [site]", ExploreRevealCmd)
	XW_DEV_COMMAND(GXWDevExploreList, "XW.Explore.List", "Lists exploration sites. Usage: XW.Explore.List", ExploreListCmd)
	XW_DEV_COMMAND(GXWDevLandmarkList, "XW.Landmark.List", "Lists landmarks on this map (tier, stages, trial progress per civ)", LandmarkListCmd)
	XW_DEV_COMMAND(GXWDevDiploShow, "XW.Diplo.Show", "Lists diplomacy between each pair of civs (peace / guard / war), truce, peace offers, war weariness, faith friction, opinion breakdown and delegations, intel level, pending deals and agreements", DiploShowCmd)
	XW_DEV_COMMAND(GXWDevCmd, "XW.Cmd", "Issues a command through the unified entry (source recorded as DevCommand). Usage: XW.Cmd <JSON>", CmdCmd)
	XW_DEV_COMMAND(GXWDevObs, "XW.Obs", "Prints a person's observation this turn (AI observation layer). Usage: XW.Obs <person>", ObsCmd)
	XW_DEV_COMMAND(GXWDevObsCity, "XW.Obs.City", "Prints a city's observation this turn (as the governor sees it). Usage: XW.Obs.City <city>", ObsCityCmd)
	XW_DEV_COMMAND(GXWDevObsCiv, "XW.Obs.Civ", "Prints a civ's observation this turn (as the king sees it). Usage: XW.Obs.Civ <civ>", ObsCivCmd)
	XW_DEV_COMMAND(GXWDevAITree, "XW.AI.Tree", "Prints the fallback rule behavior tree (trees in Content/XW/Data/AI/). Usage: XW.AI.Tree [role]", AITreeCmd)
	XW_DEV_COMMAND(GXWDevRulesStats, "XW.Rules.Stats", "Prints fallback rule stats (commands per civ, observation time)", RulesStatsCmd)
	XW_DEV_COMMAND(GXWDevCmdLog, "XW.Cmd.Log", "Shows the recent command log. Usage: XW.Cmd.Log [count, default 10]", CmdLogCmd)
	XW_DEV_COMMAND(GXWDevDiploDeal, "XW.Diplo.Deal", "Proposes a deal / demand. Usage: XW.Diplo.Deal <civ> <other civ> [demand] give <items...> want <items...> (no args shows item syntax)", DealCmd)
	XW_DEV_COMMAND(GXWDevDiploFairer, "XW.Diplo.Fairer", "Deal valuation and counter (E-4a): does not propose; shows how the other side values it and how \"make this deal fairer\" would counter. Usage as XW.Diplo.Deal", FairerCmd)
	XW_DEV_COMMAND(GXWDevDiploDealAnswer, "XW.Diplo.DealAnswer", "Answers a deal. Usage: XW.Diplo.DealAnswer <civ> <proposer civ> <accept | reject>", DealAnswerCmd)
	XW_DEV_COMMAND(GXWDevDiploOrder, "XW.Diplo.Order", "The king issues a diplomatic order. Usage: XW.Diplo.Order <civ> <other civ> <Guard | LiftGuard | FormalWar | SurpriseWar | HolyWar | ProposePeace | AcceptPeace | RejectPeace | SendDelegation>", DiploOrderCmd)
	XW_DEV_COMMAND(GXWDevGodSkills, "XW.GodSkills", "Lists the god skills of a person's pathway. Usage: XW.GodSkills <person>", GodSkillsCmd)
	XW_DEV_COMMAND(GXWDevCraft, "XW.Craft", "Queues crafting. Usage: XW.Craft <city> <equipment Id> <luxury> <#appeasement...> [strategic...]", Craft)
	XW_DEV_COMMAND(GXWDevEquip, "XW.Equip", "Equips gear on a person. Usage: XW.Equip <person> <#equipment>", EquipCmd)
	XW_DEV_COMMAND(GXWDevUnequip, "XW.Unequip", "Unequips gear. Usage: XW.Unequip <person> <Weapon | Armor>", UnequipCmd)
	XW_DEV_COMMAND(GXWDevEquipmentGive, "XW.Equipment.Give", "Puts a Common equipment into the capital vault (for walkthroughs). Usage: XW.Equipment.Give <equipment Id> [civ]", EquipmentGive)
	XW_DEV_COMMAND(GXWDevAppeasementGive, "XW.Appeasement.Give", "Puts an appeasement into the capital vault. Usage: XW.Appeasement.Give <tier> [civ] [kind]", AppeasementGive)
	XW_DEV_COMMAND(GXWDevStockAdd, "XW.Stock.Add", "Adds resource stock. Usage: XW.Stock.Add <resource> <units> [civ]", StockAdd)
	XW_DEV_COMMAND(GXWDevSpecialist, "XW.Specialist", "Assigns a citizen as a specialist. Usage: XW.Specialist <city> <district> [person]", Specialist)
	XW_DEV_COMMAND(GXWDevPersonList, "XW.Person.List", "Lists a civ's people (index, position, divinity, attributes). Usage: XW.Person.List [civ]", PersonList)
	XW_DEV_COMMAND(GXWDevPersonKill, "XW.Person.Kill", "Kills a person through KillPerson (chronicle, death notice, traits to the slayer as usual). Usage: XW.Person.Kill <person> [slayer person | -] [cause, e.g. Sacrifice]", PersonKill)
	XW_DEV_COMMAND(GXWDevObeyOrder, "XW.Obey.Order", "Orders a person to GoTo a tile as the player (goes through obedience, 1e-3b). Usage: XW.Obey.Order <person> <tile>", ObeyOrder)
	XW_DEV_COMMAND(GXWDevObeyCard, "XW.Obey.Card", "Prints the bargain card of a person this turn (1f-3). Usage: XW.Obey.Card <person>", ObeyCard)
	XW_DEV_COMMAND(GXWDevKinShow, "XW.Kin.Show", "Kin (redo step 2a): parents, spouse, ex and late spouses, children, siblings, grandparents, grandchildren. Usage: XW.Kin.Show <person>", KinShow)
	XW_DEV_COMMAND(GXWDevKinMarry, "XW.Kin.Marry", "Kin (2a): marries two people directly, or divorces one. Usage: XW.Kin.Marry <person> <person | divorce> [political]", KinMarry)
	XW_DEV_COMMAND(GXWDevKinParent, "XW.Kin.Parent", "Kin (2a): records a parent (father if the parent is male, else mother). Usage: XW.Kin.Parent <child> <parent>", KinParent)
	XW_DEV_COMMAND(GXWDevKinArrange, "XW.Kin.Arrange", "Family (2b): arranges a marriage as the player (obedience applies to the first person; counts as political). Usage: XW.Kin.Arrange <person> <person>", KinArrange)
	XW_DEV_COMMAND(GXWDevFamilyShow, "XW.Family.Show", "Family (redo 2d): the person's family, founder, head and members. Usage: XW.Family.Show <person>", FamilyShow)
	XW_DEV_COMMAND(GXWDevFamilyTick, "XW.Family.Tick", "Family (2d): runs joining, founding (needs three generations) and head filling now. Usage: XW.Family.Tick", FamilyTick)
	XW_DEV_COMMAND(GXWDevObeyAnswer, "XW.Obey.Answer", "Answers the terms a person asked for, as the player (1e-3b). Usage: XW.Obey.Answer <person> <yes|no>", ObeyAnswer)
	XW_DEV_COMMAND(GXWDevObeyCheck, "XW.Obey.Check", "Shows whether a person would obey a command from the player (1e-3; read-only). Usage: XW.Obey.Check <person> <verb Id>", ObeyCheck)
	XW_DEV_COMMAND(GXWDevPersonHurt, "XW.Person.Hurt", "Reduces a person's divinity. Usage: XW.Person.Hurt <person> <damage>", PersonHurt)
	XW_DEV_COMMAND(GXWDevPersonPlace, "XW.Person.Place", "Teleports a person outside cities to a tile. Usage: XW.Person.Place <person> <tile>", PersonPlace)
	XW_DEV_COMMAND(GXWDevPersonMove, "XW.Person.Move", "Moves a person outside cities by movement. Usage: XW.Person.Move <person> <tile>", PersonMove)
	XW_DEV_COMMAND(GXWDevCityLeave, "XW.City.Leave", "Leaves the city to a tile next to it. Usage: XW.City.Leave <person> [tile]", CityLeave)
	XW_DEV_COMMAND(GXWDevCityEnter, "XW.City.Enter", "Enters a city (standing next to one of the person's own civ). Usage: XW.City.Enter <person>", CityEnter)
	XW_DEV_COMMAND(GXWDevLeafGive, "XW.Leaf.Give", "Issues a hidden oracle at once. Usage: XW.Leaf.Give <city>", LeafGive)
	XW_DEV_COMMAND(GXWDevLeafShow, "XW.Leaf.Show", "Lists fallen leaf places. Usage: XW.Leaf.Show", LeafShow)
	XW_DEV_COMMAND(GXWDevLeafExplore, "XW.Leaf.Explore", "Puts a person on a fallen leaf place and starts searching. Usage: XW.Leaf.Explore <person> [place index]", LeafExplore)
	XW_DEV_COMMAND(GXWDevUnitActions, "XW.Unit.Actions", "Lists whether each tile action can be done by this person. Usage: XW.Unit.Actions <person>", UnitActions)
	XW_DEV_COMMAND(GXWDevUnitAct, "XW.Unit.Act", "Does a tile action once on the tile underfoot. Usage: XW.Unit.Act <person> <action>", UnitAct)
	XW_DEV_COMMAND(GXWDevTradeOpen, "XW.Trade.Open", "Opens a trade route. Usage: XW.Trade.Open <from city> <to city>", TradeOpen)
	XW_DEV_COMMAND(GXWDevWonderList, "XW.Wonder.List", "Lists the 7 built wonders: cost, placement, who built it, who is building. Usage: XW.Wonder.List", WonderList)
	XW_DEV_COMMAND(GXWDevWonderQueue, "XW.Wonder.Queue", "Queues a built wonder. Usage: XW.Wonder.Queue <city> <wonder Id> [tile]", WonderQueue)
	XW_DEV_COMMAND(GXWDevWonderBuild, "XW.Wonder.Build", "Builds a wonder at once. Usage: XW.Wonder.Build <city> <wonder Id> [tile]", WonderBuild)
	XW_DEV_COMMAND(GXWDevTileShow, "XW.Tile.Show", "Shows a tile: elevation tier, ramp, distance to land, passability to neighbors. Usage: XW.Tile.Show <tile>", TileShow)
	XW_DEV_COMMAND(GXWDevStoryList, "XW.Story.List", "Lists the story table: kind, trigger, roles, once per story. Usage: XW.Story.List [all] (all = also triggers and condition fields)", StoryList)
	XW_DEV_COMMAND(GXWDevStoryWhy, "XW.Story.Why", "Explains why a story is met / not met now (condition by condition). Usage: XW.Story.Why <story Id> [person]", StoryWhy)
	XW_DEV_COMMAND(GXWDevStoryPlay, "XW.Story.Play", "Plays a story ignoring trigger and conditions (for UI checks). Usage: XW.Story.Play <story Id> [people...] (bound to roles in order)", StoryPlay)
	XW_DEV_COMMAND(GXWDevNetShow, "XW.Net.Show", "Relation network (redo 1a): a person's relation book, one line per tie with recent sources and the archived count. Usage: XW.Net.Show <person>", NetShow)
	XW_DEV_COMMAND(GXWDevNetRules, "XW.Net.Rules", "Relation network (redo 1b): between two people, the type relation and affinity, the first person's personality factors, and the social rules in effect. Usage: XW.Net.Rules <person> <person>", NetRules)
	XW_DEV_COMMAND(GXWDevNetAdd, "XW.Net.Add", "Relation network (redo 1a): writes one relation (reason Dev). Numbers add the amount (clamped 0~100); labels set when amount > 0, clear otherwise. Usage: XW.Net.Add <person> <kind Id> <self | civ:<index> | god:<index> | person> <amount>", NetAdd)
	XW_DEV_COMMAND(GXWDevDossier, "XW.Dossier", "Character dossier (fed to the language model): lists a person's entries, or writes the whole game's dossiers as JSON. Usage: XW.Dossier <person> | XW.Dossier export", DossierShow)
	XW_DEV_COMMAND(GXWDevPersonExp, "XW.Person.Exp", "Shows a person's experience log: count and spans per kind, with turn, other party and city. Usage: XW.Person.Exp <person>", PersonExp)
	XW_DEV_COMMAND(GXWDevStoryTutorial, "XW.Story.Tutorial", "Shows / sets this game's tutorial switch (tutorial stories play only when on). Usage: XW.Story.Tutorial [0 | 1]", StoryTutorial)
	XW_DEV_COMMAND(GXWDevStoryLog, "XW.Story.Log", "Lists recent story fragments: turn, Id, civ, roles, choice, summary. Usage: XW.Story.Log [count=20]", StoryLog)
	XW_DEV_COMMAND(GXWDevStoryFire, "XW.Story.Fire", "Fires a world trigger and resolves it at once (for story writing). Usage: XW.Story.Fire <trigger> [subject] [other]", StoryFire)
	XW_DEV_COMMAND(GXWDevStoryTeller, "XW.Story.Teller", "Shows the storyteller of Yog's civilization: tension now, target, pressure or relief (L8a). Usage: XW.Story.Teller", StoryTeller)
	XW_DEV_COMMAND(GXWDevStoryHistory, "XW.Story.History", "Prints the reign history (as if the protagonist died now when alive; L8a). Usage: XW.Story.History [cause]", StoryHistory)
	XW_DEV_COMMAND(GXWDevLogOpen, "XW.Log.Toggle", "Opens / closes the log panel (same as L), optionally on a page. Usage: XW.Log.Toggle [0 notices | 1 chronicle | 2 stories]", LogOpen)
	XW_DEV_COMMAND(GXWDevStoryChoose, "XW.Story.Choose", "Clicks option n of the playing story (from 0; -1 = continue). Usage: XW.Story.Choose <n> [Advisor]", StoryChoose)
	XW_DEV_COMMAND(GXWDevNoticeClose, "XW.Notice.Close", "Closes all queued notices. Usage: XW.Notice.Close", NoticeClose)
	XW_DEV_COMMAND(GXWDevSave, "XW.Dev.Save", "Saves to a named slot (not the quick save slot). Usage: XW.Dev.Save <slot name>", DevSave)
	XW_DEV_COMMAND(GXWDevLoad, "XW.Dev.Load", "Loads a named slot. Usage: XW.Dev.Load <slot name>", DevLoad)
	XW_DEV_COMMAND(GXWDevLookFind, "XW.Look.Find", "Moves the map camera to a tile of a feature / terrain / elevation, clusters first (for screenshots). Usage: XW.Look.Find <Id...> [#n] [distance] | NW (list wonders) | NW.<Id> [distance] | City [#n] [distance] | D (list districts) | D.<district Id> [#n] [distance]", LookFind)
	XW_DEV_COMMAND(GXWDevMapMenu, "XW.Map.Menu", "Opens the map right-click menu on a tile (L9a-14); pick = as if the first item (Presence) was clicked; lit = only sets the presence tile (state only). Any other last word clicks that item: Look, Send, Send.<edict> (prints the listed items). Usage: XW.Map.Menu <col> <row> [pick | lit] | XW.Map.Menu #<tile> [pick | lit]", MapMenuCmd)
	XW_DEV_COMMAND(GXWDevMapImprove, "XW.Map.Improve", "Builds an improvement under a person's feet through the player command (to look at the work site mark, L9a-14). Usage: XW.Map.Improve <person> <improvement Id>", MapImproveCmd)
	XW_DEV_COMMAND(GXWDevDisaster, "XW.Disaster", "Sets disaster state only, no rules (to look at map marks, L9a-14). Usage: XW.Disaster <city index> <flood | drought | plague | plague2 | close | clear> | XW.Disaster infect <person>", DisasterCmd)
	XW_DEV_COMMAND(GXWDevLater, "XW.Dev.Later", "Runs a console command after some seconds (for screenshots). Usage: XW.Dev.Later <seconds> <command...>", DevLater)
	XW_DEV_COMMAND(GXWDevTileHover, "XW.Tile.Hover", "Turns logging on hover tile change on / off, and prints the tiles under the mouse and selected. Usage: XW.Tile.Hover [0 | 1]", TileHover)
	XW_DEV_COMMAND(GXWDevProtagonist, "XW.Protagonist", "Protagonist (Key of the Gate): who, rank, divinity, quasi-god slots used. Usage: XW.Protagonist", ProtagonistShow)
	XW_DEV_COMMAND(GXWDevLens, "XW.Lens", "Lens (E-1): without args prints what the current lens draws; None / Improve / Faith switches to it. Usage: XW.Lens [None | Improve | Faith]", Lens)
	XW_DEV_COMMAND(GXWDevTileIcons, "XW.TileIcons", "Toggles the yield and resource icons on map tiles (players cannot; they read a tile through the right-click menu). Usage: XW.TileIcons", TileIcons)
	XW_DEV_COMMAND(GXWDevFog, "XW.Fog", "Fog of war (E-5): on / off (off shows the whole map); without args prints Yog unexplored / explored-not-visible / visible tile counts. Usage: XW.Fog [on | off]", FogCmd)
	XW_DEV_COMMAND(GXWDevDealTable, "XW.Diplo.Table", "Deal table (E-4d): without args prints the table; open <civ> [demand] / view <civ> (an incoming offer) / give, want n (add row n of what can be placed) / takegive, takewant n / submit / fair / clear / accept / reject / edit. Usage: XW.Diplo.Table [open civ [demand] | view civ | give n | want n | takegive n | takewant n | submit | fair | clear | accept | reject | edit]", DealTableCmd)
	XW_DEV_COMMAND(GXWDevDiploPanel, "XW.Diplo.Panel", "Diplomacy panel (E-4c): without args prints the leader bar, portraits and panel; open <civ index> = open that civ's panel; click n = click button n (0.. orders, 100.. peace answers, 200.. deal answers); confirm = click the open confirm dialog. Usage: XW.Diplo.Panel [open civ | click n | confirm]", DiploPanelCmd)
	XW_DEV_COMMAND(GXWDevPolicyPanel, "XW.Policy", "Regime panel (E-3b; regimes since step 5b): without args prints the panel; open = open it; page polity / methods / church (5l) / memorials (L3c); adopt <regime Id or name>; pick <method Id or name> (5c); confirm = click the open confirm dialog. Usage: XW.Policy [open | page polity/methods/church/memorials | adopt X | pick X | confirm]", PolicyPanel)
	XW_DEV_COMMAND(GXWDevOracle, "XW.Oracle", "Oracles (L5b): without args lists each civ's oracles, chosen ones and all templates; deal <template Id> [tier] / fulfill [side] / expire [side] act on the Yog civ at once. Usage: XW.Oracle [open | click <row> <button> | confirm | deal <Id> [tier] | fulfill [side] | expire [side]] (open = open the oracle panel; click picks one of the three or offers; rows and buttons from 0)", Oracle)
	XW_DEV_COMMAND(GXWDevStarChart, "XW.Star", "Star chart: without args prints every node state; open = open the star chart; a node Id = click it (research if possible, otherwise queue a route). Usage: XW.Star [open | node Id]", StarChart)
	XW_DEV_COMMAND(GXWDevCitySelect, "XW.City.Select", "Selects a city like clicking it on the map (opens the web city page when the web layer is on). Usage: XW.City.Select <city index | ->", CitySelect)
	XW_DEV_COMMAND(GXWDevCityTab, "XW.City.Tab", "Switches the city panel tab (for screenshots). Usage: XW.City.Tab <0 yields | 4 districts | 1 purchase | 2 people | 5 vault | 3 defense | 6 morale>", CityTab)
	XW_DEV_COMMAND(GXWDevEra, "XW.Era", "Shows the world era (redo 3a); with an era Id, enters it (only forward). Usage: XW.Era [Ancient | Classical | Steam | Gods]", EraCmd)
	XW_DEV_COMMAND(GXWDevCityPacify, "XW.City.Pacify", "Orders a captured city (step 5k): Conciliate / Suppress / Edify, once, within the window after capture. Usage: XW.City.Pacify <city> <kind>", CityPacify)
	XW_DEV_COMMAND(GXWDevChurchAffinity, "XW.Church.Affinity", "Church doctrine leanings (step 5m): per church, each doctrine's average score, how many are over the line and how many have it as their top; last line averages each reading. Usage: XW.Church.Affinity", ChurchAffinityCmd)
	XW_DEV_COMMAND(GXWDevChurchPlaceStats, "XW.Church.PlaceStats", "Doctrine sites (step 5j): per city, how many owned tiles fit each doctrine improvement (terrain and placement) and how many fit when kept apart; last line averages. Usage: XW.Church.PlaceStats", ChurchPlaceStatsCmd)
	XW_DEV_COMMAND(GXWDevPosts, "XW.Posts", "Lists building posts (3d-4): who holds each post, proficiency, adepts, mentors; last line totals. Usage: XW.Posts", PostsCmd)
	XW_DEV_COMMAND(GXWDevGaze, "XW.Gaze", "Shows each god's gaze on a person and his primal-desire readings (redo 3c-2a). Usage: XW.Gaze <person>", GazeCmd)
	XW_DEV_COMMAND(GXWDevMod, "XW.Mod", "Final value of a modifier effect on a tile / city / civ / person / the world, with every source and condition (skeleton effects). Usage: XW.Mod <tile|city|civ|person|world> [target] <effect>", ModCmd)
	XW_DEV_COMMAND(GXWDevModAdd, "XW.Mod.Add", "Debug: attach modifier entries to a target (not saved). Usage: XW.Mod.Add <tile|city|civ|person|world> [target] <effect> <value> [| condition ...] [; ...]", ModAddCmd)
	XW_DEV_COMMAND(GXWDevModClear, "XW.Mod.Clear", "Debug: remove all entries added by XW.Mod.Add", ModClearCmd)
	XW_DEV_COMMAND(GXWDevRange, "XW.Range", "Tiles, people and cities within a range around a tile, with distances (skeleton spatial: Hex / Cliff / Walk / Adjacent). Usage: XW.Range <range Id | Hex:N | Cliff:N | Walk:N | Adjacent:1> <tile index | city:N>", RangeCmd)
	XW_DEV_COMMAND(GXWDevCityPlaceAt, "XW.City.PlaceAt", "While placing a district / wonder, clicks a tile; with confirm, also clicks the queue button in the dialog. Usage: XW.City.PlaceAt <tile> [confirm]", CityPlaceAt)
	XW_DEV_COMMAND(GXWDevCityPanel, "XW.City.Panel", "Prints the city panel (each item enabled or not and why; select a city first); with a number, clicks item n first (from 0). Usage: XW.City.Panel [n]", CityPanel)
	XW_DEV_COMMAND(GXWDevUnitPanel, "XW.Unit.Panel", "Prints the person panel (each button enabled or not and why); with a number, clicks button n first (from 0). Usage: XW.Unit.Panel [n]", UnitPanel)
	XW_DEV_COMMAND(GXWDevTileWhyNoPick, "XW.Tile.WhyNoPick", "Why the mouse picks no tile: blocking switches, widgets at that point from outer to inner, whether it counts as on the map. Usage: XW.Tile.WhyNoPick [x y] (viewport pixels; default = current mouse)", TileWhyNoPick)
	XW_DEV_COMMAND(GXWDevTilePickAt, "XW.Tile.PickAt", "As if the mouse were at a viewport pixel, shows the tile under it; with pick, also clicks. Usage: XW.Tile.PickAt <x> <y> [pick]", TilePickAt)
	XW_DEV_COMMAND(GXWDevTilePickCheck, "XW.Tile.PickCheck", "Pick self-check: for visible tiles, picks at the projected tile center and checks it returns the same tile. Usage: XW.Tile.PickCheck", TilePickCheck)
	XW_DEV_COMMAND(GXWDevHighlightRange, "XW.Highlight.Range", "Test-draws a range highlight. Usage: XW.Highlight.Range <tile> <radius> [move | attack | place | unavailable | gradient]", HighlightRange)
	XW_DEV_COMMAND(GXWDevHighlightClear, "XW.Highlight.Clear", "Clears range, per-tile colors and selection. Usage: XW.Highlight.Clear", HighlightClear)
	XW_DEV_COMMAND(GXWDevCapitalClick, "XW.Capital.Click", "While choosing the capital, clicks a tile (opens the confirm card if valid, else shows why). Usage: XW.Capital.Click <tile | recommended>", CapitalClick)
	XW_DEV_COMMAND(GXWDevCapitalConfirm, "XW.Capital.Confirm", "While the capital confirm card is open, clicks Found. Usage: XW.Capital.Confirm [city name=suggested]", CapitalConfirm)
	XW_DEV_COMMAND(GXWDevCapitalNext, "XW.Capital.Next", "While choosing the capital, moves the camera to the next recommended site. Usage: XW.Capital.Next", CapitalNext)
	XW_DEV_COMMAND(GXWDevUnitSelect, "XW.Unit.Select", "Selects a Yog person, on the map or in a Yog city (E-6a); - = clear. Usage: XW.Unit.Select <person | ->", UnitSelect)
	XW_DEV_COMMAND(GXWDevTextStatus, "XW.Text.Status", "Text tables (T-0): entries per language, and which keys the current language is missing. Usage: XW.Text.Status", TextStatus)
	XW_DEV_COMMAND(GXWDevTextLang, "XW.Text.Lang", "Text tables (T-0): switch the text-table language for this session (does not save the setting). Usage: XW.Text.Lang <zh-Hans | ja>", TextLang)
	XW_DEV_COMMAND(GXWDevGameOver, "XW.Dev.GameOver", "Game over screen (E-9): fall / awakening = show the screen only, the world is unchanged; close = click \"stay and view the map\"; without args prints the screen. Usage: XW.Dev.GameOver [fall | awakening | close]", DevGameOver)
	XW_DEV_COMMAND(GXWDevKey, "XW.Dev.Key", "Hotkey (E-8b): presses the key through the same handler as the keyboard. Usage: XW.Dev.Key <T star chart | P policy | R creeds | K diplomacy | C capital | N next idle person>", DevKey)
	XW_DEV_COMMAND(GXWDevSettings, "XW.Settings", "Settings (E-8a): llm on / off (saved to the settings file, applies at once); tutorial on / off (this game's tutorial); without args prints current settings (the key only as present or not and its source). Usage: XW.Settings [llm on | llm off | tutorial on | tutorial off]", SettingsCmd)
	XW_DEV_COMMAND(GXWDevCityCraft, "XW.City.Craft", "Craft dialog (E-7f): open = click \"queue: craft\" on the yields page of the selected city (or the capital); gear n = choose equipment n (from 0); swap n = expand / collapse appeasement n; pick n = take list item n; luxury n = choose luxury n; confirm = click queue, prints the result and the city panel; without args prints the dialog. Usage: XW.City.Craft [open | gear n | swap n | pick n | luxury n | confirm]", CityCraft)
	XW_DEV_COMMAND(GXWDevUnitTrial, "XW.Unit.Trial", "Trial dialog (E-6c2): open n = press trial button n on the selected person panel (from 0) to open the dialog; person n = toggle candidate n (0 is the leader, cannot be cleared); confirm = click attempt, prints the result and the person panel; without args prints the dialog. Usage: XW.Unit.Trial [open n | person n | confirm]", UnitTrial)
	XW_DEV_COMMAND(GXWDevUnitPreach, "XW.Unit.Preach", "Preaching (E-6c1): city n = press preach button n on the selected person panel (from 0), prints the confirm card; confirm = click start preaching on the card; stop = press stop preaching; without args prints the person panel. Usage: XW.Unit.Preach [city n | confirm | stop]", UnitPreach)
	XW_DEV_COMMAND(GXWDevUnitPromote, "XW.Unit.Promote", "Promote dialog (E-6b): open = open for the selected person; swap n = expand / collapse the list of item n (from 0); pick n = take list item n; skill n = choose god skill n; confirm = click promote (a confirm dialog appears when the chance is below 100 percent); dialog = click promote in that dialog. Usage: XW.Unit.Promote [open | swap n | pick n | skill n | confirm | dialog]", UnitPromote)
	XW_DEV_COMMAND(GXWDevUnitGear, "XW.Unit.Gear", "Person panel gear slots (E-6a): swap n = expand / collapse slot n list (0 main hand / 1 off hand / 2 armor); pick n = click list item n; unequip n. Usage: XW.Unit.Gear [swap n | pick n | unequip n]", UnitGear)
	XW_DEV_COMMAND(GXWDevUnitSkill, "XW.Unit.Skill", "Person panel skill slots (E-6a): swap n = expand / collapse slot n list (1~4); pick n = click list item n (from 0); unslot n. Usage: XW.Unit.Skill [swap n | pick n | unslot n]", UnitSkill)
	XW_DEV_COMMAND(GXWDevUnitPreview, "XW.Unit.Preview", "As if hovering a tile (draws the path preview for the selected person). Usage: XW.Unit.Preview <tile>", UnitPreview)
	XW_DEV_COMMAND(GXWDevUnitGoTo, "XW.Unit.GoTo", "The selected person walks to a tile (like a right click: Move if reachable this turn, otherwise GoTo). Usage: XW.Unit.GoTo <tile>", UnitGoTo)
	XW_DEV_COMMAND(GXWDevUnitAttack, "XW.Unit.Attack", "The selected person attacks the enemy or enemy city on a tile (like right-clicking an enemy). Usage: XW.Unit.Attack <tile>", UnitAttack)
	XW_DEV_COMMAND(GXWDevUnitPass, "XW.Unit.Pass", "The selected person passes (like Space). Usage: XW.Unit.Pass", UnitPass)
	XW_DEV_COMMAND(GXWDevEvents, "XW.Events", "Lists current Yog events: kind, blocking or not, summary, UI ready or not. Usage: XW.Events", EventsList)
	XW_DEV_COMMAND(GXWDevTurnPress, "XW.Turn.Press", "Presses the turn bar button (jumps to a blocking event if any, otherwise ends the turn; XW.Turn.Step forces the end). Usage: XW.Turn.Press", TurnPress)
	XW_DEV_COMMAND(GXWDevChildPick, "XW.Child.Pick", "While the Child of Adam picker is open, picks candidate n (from 0). Usage: XW.Child.Pick <n>", ChildPick)
	XW_DEV_COMMAND(GXWDevChildConfirm, "XW.Child.Confirm", "While the Child of Adam picker is open, clicks Confirm. Usage: XW.Child.Confirm [name]", ChildConfirm)
	XW_DEV_COMMAND(GXWDevYogSites, "XW.Yog.Sites", "Lists recommended capital sites (highest site scores). Usage: XW.Yog.Sites", YogSites)
	XW_DEV_COMMAND(GXWDevYogFound, "XW.Yog.Found", "Chooses the capital at start: the Yog civ is born and the protagonist founds and enters it (only in a new game before choosing). Usage: XW.Yog.Found <tile | recommended> [city name]", YogFound)
	XW_DEV_COMMAND(GXWDevYogChildren, "XW.Yog.Children", "Lists Child of Adam candidates. Usage: XW.Yog.Children", YogChildren)
	XW_DEV_COMMAND(GXWDevYogChild, "XW.Yog.Child", "Adam bears the first person: candidate n (from 0), optionally renamed. Usage: XW.Yog.Child <n> [name]", YogChild)
	XW_DEV_COMMAND(GXWDevStoryCheck, "XW.Story.Check", "Lists which story roles a person can play now. Usage: XW.Story.Check <person>", StoryCheck)

	#undef XW_DEV_COMMAND
}
