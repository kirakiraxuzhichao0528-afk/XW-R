// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 城、国库、星位、时代、修改器、建造与项目、术式、装备与安抚物、物资
#include "Game/XWDevCommands.h"

#include "World/Institutions.h"

namespace
{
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

	bool ParseYield(const FString& Arg, EYieldType& Out)
	{
		static const TCHAR* Ids[] = { TEXT("Food"), TEXT("Production"), TEXT("Gold"), TEXT("Science"),
			TEXT("Culture"), TEXT("Divinity") };
		static_assert(UE_ARRAY_COUNT(Ids) == static_cast<int32>(EYieldType::Num), "sync this when EYieldType changes");
		for (int32 Index = 0; Index < static_cast<int32>(EYieldType::Num); ++Index)
		{
			if (Arg == Ids[Index] || Arg == GetYieldName(static_cast<EYieldType>(Index))) { Out = static_cast<EYieldType>(Index); return true; }
		}
		XW_DEV_LOG(TEXT("No yield: %s"), *Arg);
		return false;
	}

	FString DescribeTreasury(const FYields& Yields)
	{
		FString Out;
		for (int32 Index = 0; Index < static_cast<int32>(EYieldType::Num); ++Index)
		{
			Out += FString::Printf(TEXT("%s %.0f  "), GetYieldName(static_cast<EYieldType>(Index)), Yields.Values[Index]);
		}
		return Out;
	}

	// --- XW.Civ.Show -------------------------------------------------------------
	/** XW.Civ.Show 一国：点数库、物资库存、已知术式图纸（按得到的先后） */
	void LogCivPointsAndSkills(const FCivilization& Civ)
	{
		FString Points;
		TArray<FName> PointIds;
		Civ.Points.GetKeys(PointIds);
		PointIds.Sort(FNameLexicalLess());
		for (FName Id : PointIds) { Points += FString::Printf(TEXT("%s %.1f  "), *Id.ToString(), Civ.Points[Id]); }
		XW_DEV_LOG(TEXT("  points: %s"), Points.IsEmpty() ? TEXT("empty") : *Points);
		FString Stock;
		for (const FResourceDefinition& R : XWResources::GetAll())
		{
			const float N = Civ.GetStockpile(R.Name);
			if (N > 0.0f) { Stock += FString::Printf(TEXT("%s %.0f  "), *R.DisplayName, N); }
		}
		XW_DEV_LOG(TEXT("  stockpile (strategic, luxury): %s"), Stock.IsEmpty() ? TEXT("empty") : *Stock);
		XW_DEV_LOG(TEXT("  %d known skills (in order gained):"), Civ.SkillBlueprints.Num());
		for (int32 Index = 0; Index < Civ.SkillBlueprints.Num(); ++Index)
		{
			const FSkillBlueprint& B = Civ.SkillBlueprints[Index];
			const FNeutralSkillDef* Def = XWNeutralSkills::Find(B.Skill);
			XW_DEV_LOG(TEXT("    %d. %s %s (%s)%s"), Index + 1, Def ? GetSkillGradeName(Def->Grade) : TEXT("?"),
				Def ? *Def->Name : TEXT("no longer in the table"), *B.Skill.ToString(), B.bFromCopy ? TEXT(" | from copy") : TEXT(""));
		}
	}

	/** XW.Civ.Show 一国：名下每座城的城主、建筑、项目、奇观、生产队列（城序号是全局的） */
	void LogCivCities(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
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
				const FBuildingDef* Def = XWBuilding::Find(District->Building);
				XW_DEV_LOG(TEXT("    %s L%d (tile %d) workers %d"), Def ? *Def->DisplayName : *District->Building.ToString(),
					Def ? Def->Level : 0, District->TileIndex, District->Workers.Num());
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

	void CivShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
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

		const FCivilizationHandle CivHandle = XWDev::ParseCiv(World, Args, 0);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		XW_DEV_LOG(TEXT("%s | %d people | treasury %s"), *Civ->Name, Civ->People.Num(), *DescribeTreasury(XWHoldings::GetAll(World, FHolder::Treasury(CivHandle))));
		for (int32 K = 0; K < static_cast<int32>(ERegimeKind::Num); ++K)   // 每种体制（现在只有政体）
		{
			const FRegimeDef* Def = XWRegime::GetCurrent(World, CivHandle, static_cast<ERegimeKind>(K));
			XW_DEV_LOG(TEXT("  %s %s"), GetRegimeKindId(static_cast<ERegimeKind>(K)), Def ? *Def->Id.ToString() : TEXT("none"));
		}
		for (int32 Tree = 0; Tree < static_cast<int32>(EProgressTree::Num); ++Tree)
		{
			const FName Current = Civ->Progress.GetCurrentResearch(static_cast<EProgressTree>(Tree));
			XW_DEV_LOG(TEXT("  %s: researching %s"), GetProgressTreeName(static_cast<EProgressTree>(Tree)),
				Current.IsNone() ? TEXT("—") : *Current.ToString());
		}

		LogCivPointsAndSkills(*Civ);
		LogCivCities(World, CivHandle);
	}

	// --- XW.Doc（文书）------------------------------------------------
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
		AXWDemoGameMode* Mode = XWDev::GetMode();
		FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		const FString Op = Args.Num() >= 1 ? Args[0] : FString();
		if (Op == TEXT("demo") && Args.Num() >= 4)
		{
			FDocument D;
			D.Kind = TEXT("Demo");
			D.Speaker = FNetNode::Of(XWDev::ParsePerson(*World, Args, 1));
			FDocFact& F = D.Facts.AddDefaulted_GetRef();
			F.Key = TEXT("Tribute");
			F.TrueValue = FCString::Atof(*Args[2]);
			F.StatedValue = FCString::Atof(*Args[3]);
			if (Args.Num() >= 5) { for (int32 I = 0; I < static_cast<int32>(EFactStatus::Num); ++I) { if (Args[4] == GetFactStatusId(static_cast<EFactStatus>(I))) { F.Status = static_cast<EFactStatus>(I); } } }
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
			const int32 Id = XWDocs::Alter(*World, FCString::Atoi(*Args[1]), XWDev::ParsePerson(*World, Args, 2), { Change }, FDocText(), EditorInner);
			if (const FDocument* D = XWDocs::Find(*World, Id)) { LogDoc(*World, *D); } else { XW_DEV_LOG(TEXT("No such document")); }
			return;
		}
		for (int32 I = FMath::Max(0, World->Documents.List.Num() - 10); I < World->Documents.List.Num(); ++I) { LogDoc(*World, World->Documents.List[I]); }
	}

	// --- XW.Errand（差事）---------------------------------------------
	/** 不带参数 = 列出全部差事；start <种类> <队长> [队员…] = 派一桩；progress <Id> <进度> = 推进度；abandon <Id> = 放弃 */
	void Errand(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		const FString Op = Args.Num() >= 1 ? Args[0] : FString();
		if (Op == TEXT("start") && Args.Num() >= 3)
		{
			FErrandOrder O;
			O.Kind = FName(*Args[1]);
			O.Leader = XWDev::ParsePerson(*World, Args, 2);
			for (int32 I = 3; I < Args.Num(); ++I) { O.Members.Add(XWDev::ParsePerson(*World, Args, I)); }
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

	// --- XW.PersonaTags -----------------------------------------------------------
	/** 每种写在人身上的人格标签各有多少人带着 */
	void PersonaTagsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		TArray<FString> Lines;
		XWPersonaTags::DescribeWorld(*World, Lines);
		for (const FString& L : Lines) { XW_DEV_LOG(TEXT("%s"), *L); }
	}

	// --- XW.Ledger（持有的账）---------------------------------------------------
	/** 不带参数 = 对账（人、城、国库的余额之和对不对得上和外面的进出）；cities [年] = 每座城一年的金币进出；[civ] = 再打那国国库的余额与最近 20 笔流水 */
	void Ledger(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		FString Detail;
		const float Worst = XWHoldings::Audit(*World, &Detail);
		XW_DEV_LOG(TEXT("Ledger audit: worst gap %.4f | %s"), Worst, *Detail);
		if (Args.Num() == 0) { return; }
		if (Args[0] == TEXT("cities"))   // 每座城一年的金币进出（按事由），定上交比例与俸禄用
		{
			TArray<FString> Lines;
			XWHoldings::DescribeCities(*World, Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : INDEX_NONE, Lines);
			for (const FString& L : Lines) { XW_DEV_LOG(TEXT("%s"), *L); }
			return;
		}

		const FHolder Treasury = FHolder::Treasury(XWDev::ParseCiv(*World, Args, 0));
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
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Yield.Add <yield> <amount> [civ]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		EYieldType Yield;
		if (!ParseYield(Args[0], Yield)) { return; }
		const FCivilizationHandle CivHandle = XWDev::ParseCiv(World, Args, 2);
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		XWHoldings::Earn(World, FHolder::Treasury(CivHandle), Yield, FCString::Atof(*Args[1]), TEXT("Dev"));
		XW_DEV_LOG(TEXT("%s treasury: %s"), *Civ->Name, *DescribeTreasury(XWHoldings::GetAll(World, FHolder::Treasury(CivHandle))));
	}

	// --- XW.Progress.Show / Grant ------------------------------------------------
	/** 立机构（截图、测流程用：议事会要元老院、密令要影の聖典）；不查解锁 */
	void InstFound(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Inst.Found <institution Id, e.g. Inst.Senate> [civ]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWDev::ParseCiv(World, Args, 1);
		const FName Id(*Args[0]);
		if (!XWInstitutions::Find(Id)) { XW_DEV_LOG(TEXT("Unknown institution %s"), *Args[0]); return; }
		const bool bOk = XWInstitutions::Found(World, Civ, Id, TEXT("Dev"));
		XW_DEV_LOG(TEXT("%s %s"), *Args[0], bOk ? TEXT("founded") : TEXT("already founded or superseded"));
	}

	void ProgressShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilization* Civ = World.GetEntities().FindCivilization(XWDev::ParseCiv(World, Args, 0));
		if (!Civ) { return; }

		const FProgressTreeSet& Trees = World.GetTrees();
		for (int32 Tree = 0; Tree < static_cast<int32>(EProgressTree::Num); ++Tree)
		{
			TArray<FName> Ids;
			Trees.GetNodesOf(static_cast<EProgressTree>(Tree), Ids);
			XW_DEV_LOG(TEXT("%s (%s)"), GetProgressTreeName(static_cast<EProgressTree>(Tree)), *Civ->Name);
			for (FName Id : Ids)
			{
				const FProgressNode* Node = Trees.FindNode(Id);
				const bool bDone = Civ->Progress.HasResearched(Id);
				const bool bCan = !bDone && XWProgress::CanResearch(Id, Civ->Progress, Trees) == EResearchResult::Ok;
				XW_DEV_LOG(TEXT("  %s %s (%s)"), bDone ? TEXT("[done]") : (bCan ? TEXT("[open]") : TEXT("[locked]")),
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
		for (int32 Tree = 0; Tree < static_cast<int32>(EProgressTree::Num); ++Tree)
		{
			if (Progress.CurrentResearch[Tree] == Id) { Progress.CurrentResearch[Tree] = NAME_None; }
		}
		++Count;
	}

	void ProgressGrant(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Progress.Grant <node Id | all> [civ] (prerequisites included)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = XWDev::ParseCiv(World, Args, 1);
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }

		const FProgressTreeSet& Trees = World.GetTrees();
		int32 Count = 0;
		if (Args[0] == TEXT("all"))
		{
			for (int32 Tree = 0; Tree < static_cast<int32>(EProgressTree::Num); ++Tree)
			{
				TArray<FName> Ids;
				Trees.GetNodesOf(static_cast<EProgressTree>(Tree), Ids);
				for (FName Id : Ids) { GrantWithPrereqs(Civ->Progress, Trees, Id, Count); }
			}
		}
		else
		{
			if (!Trees.FindNode(FName(*Args[0]))) { XW_DEV_LOG(TEXT("No node: %s"), *Args[0]); return; }
			GrantWithPrereqs(Civ->Progress, Trees, FName(*Args[0]), Count);
		}

		XWVision::RefreshKnowledge(World, CivHandle);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s unlocked %d nodes (the AI switches government next turn)"), *Civ->Name, Count);
	}

	// --- XW.Era（世界时代）------------------------------------------------------
	void EraCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() >= 1)
		{
			EEra Era = EEra::Ancient;
			if (!XWData::FindEnumByName(Args[0], &GetEraId, Era)) { XW_DEV_LOG(TEXT("Usage: XW.Era [Ancient | Classical | Steam | Gods]")); return; }
			XW_DEV_LOG(TEXT("Enter %s: %s"), GetEraId(Era), XWEra::Enter(World, Era, FPersonHandle()) ? TEXT("ok") : TEXT("not later than now"));
		}
		for (int32 E = 0; E < static_cast<int32>(EEra::Num); ++E)
		{
			XW_DEV_LOG(TEXT("%s %s | entered turn %d by %s"), World.Era.Current == static_cast<EEra>(E) ? TEXT("*") : TEXT(" "), GetEraId(static_cast<EEra>(E)), World.Era.EnteredTurn[E],
				World.Era.EnteredByName[E].IsEmpty() ? TEXT("-") : *World.Era.EnteredByName[E]);
		}
	}

	// --- XW.Posts（建筑岗位）--------------------------------------------------------
	// 各城每个岗位上的人、熟练、熟手、师父；末尾一行全世界合计（长跑后核对岗位规则有没有起作用）
	void PostsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
		if (!World) { return; }
		TArray<FString> Lines;
		XWBuildingPosts::Describe(*World, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("[XW.Posts] %s"), *Line); }
	}

	// --- XW.City.Pacify（安抚新占的城）------------------------------------------------
	void CityPacify(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.City.Pacify <city> <Conciliate|Suppress|Edify>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Pacify: %s"), GetPacifyResultName(XWLoyalty::Pacify(World, CityHandle, FName(*Args[1]))));
		Mode->RefreshViewForDev();
	}

	// --- XW.Gaze（神的注视）------------------------------------------------------
	void GazeCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Gaze <person> [pathway] (each god's gaze on him, whether gazed, his boons; with a pathway Id, that god gazes on him now)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		if (Args.Num() >= 2)   // 强制注视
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
	}

	// --- XW.Mod（骨架-效果）------------------------------------------------------
	// 调试用提供方：XW.Mod.Add 挂上的条目，用来核对条目写法、条件、叠加。存在世界的临时块里（`World/DevModifierScratch.h`），不进存档，换世界、读档就没了

	bool SameModifierTarget(const FModifierTarget& A, const FModifierTarget& B)
	{
		return A.Scope == B.Scope && A.Tile == B.Tile && A.City == B.City && A.Civ == B.Civ && A.Person == B.Person;
	}

	void DevModifierProvider(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		for (const FDevModifier& M : World.Scratch.DevModifiers.Entries) { if (SameModifierTarget(M.Target, Target) && Query.Wants(M.Hit.Entry.Effect)) { Out.Add(M.Hit); } }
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
		if (Kind == TEXT("city")) { const FCityHandle H = XWDev::ParseCity(World, Args, 1); Out = FModifierTarget::OfCity(H); return H.IsSet(); }
		if (Kind == TEXT("civ")) { const FCivilizationHandle H = XWDev::ParseCiv(World, Args, 1); Out = FModifierTarget::OfCiv(H); return H.IsSet(); }
		if (Kind == TEXT("person")) { const FPersonHandle H = XWDev::ParsePerson(World, Args, 1); Out = FModifierTarget::OfPerson(H); return H.IsSet(); }
		return false;
	}

	void ModCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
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
		AXWDemoGameMode* Mode = XWDev::GetMode();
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
			World.Scratch.DevModifiers.Entries.Add(M);
		}
		XW_DEV_LOG(TEXT("Added %d entries (%d in total)"), Entries.Num(), World.Scratch.DevModifiers.Entries.Num());
	}

	void ModClearCmd(const TArray<FString>&)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		TArray<FDevModifier>& Entries = Mode->GetSimWorldForDev()->Scratch.DevModifiers.Entries;
		XW_DEV_LOG(TEXT("Cleared %d debug modifier entries"), Entries.Num());
		Entries.Reset();
	}

	// --- XW.Range（骨架-空间）------------------------------------------------------
	void RangeCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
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
			const FCityHandle CH = XWDev::ParseCity(World, TArray<FString>{ Args[1].Mid(5) }, 0);
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { return; }
			Center = City->CenterTile;
		}
		else if (Args[1].StartsWith(TEXT("cliff:")))   // cliff:<城序号> = 离那座城最近、挨着断崖（相邻高度层差 >= 2）的陆地格
		{
			const FCityHandle CH = XWDev::ParseCity(World, TArray<FString>{ Args[1].Mid(6) }, 0);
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
		XW_DEV_LOG(TEXT("%s (%s, radius %d) around %d (%d, %d), tier %d: %d tiles |%s"), *R.Id.ToString(), GetSpatialDistanceId(R.Distance), R.Radius,
			Center, Center % W, Center / W, static_cast<int32>(World.GetMap().GetTerrace(Center).Tier), Tiles.Num(), *Rings);
		FString List;
		for (const FSpatialTileHit& H : Tiles)
		{
			List += FString::Printf(TEXT(" %d(%d,%d)t%d:d%d"), H.Tile, H.Tile % W, H.Tile / W, static_cast<int32>(World.GetMap().GetTerrace(H.Tile).Tier), H.Distance);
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

	// --- XW.Build --------------------------------------------------------------
	void Build(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Build <city> <building Id> [tile] (built at once, free; a new line takes the first valid tile, an upgrade stays on its tile)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		const FBuildingDef* Def = XWBuilding::Find(FName(*Args[1]));
		if (!City) { return; }
		if (!Def) { XW_DEV_LOG(TEXT("No building: %s"), *Args[1]); return; }

		int32 Tile = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE;
		if (Tile == INDEX_NONE)
		{
			if (const FDistrict* Line = World.GetDistricts().Find(World.GetDistricts().FindLine(CityHandle, Def->Line))) { Tile = Line->TileIndex; }
			else
			{
				for (int32 Candidate : City->OwnedTiles)
				{
					if (XWBuildingTiles::CanBuild(World, CityHandle, Candidate, Def->Id) == EDistrictPlacementResult::Ok) { Tile = Candidate; break; }
				}
			}
			if (Tile == INDEX_NONE) { XW_DEV_LOG(TEXT("%s has no tile in its territory for %s"), *City->Name, *Def->DisplayName); return; }
		}
		const EDistrictPlacementResult Result = XWBuildingTiles::CanBuild(World, CityHandle, Tile, Def->Id);
		if (Result != EDistrictPlacementResult::Ok)
		{
			XW_DEV_LOG(TEXT("Tile %d cannot take %s: %s"), Tile, *Def->DisplayName, GetPlacementResultName(Result));
			return;
		}
		XWBuildingTiles::Build(World, CityHandle, Tile, Def->Id);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s built %s at tile %d"), *City->Name, *Def->DisplayName, Tile);
	}

	// --- XW.Project.Start / Stop -------------------------------------------------
	void ProjectStart(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Project.Start <city> <project Id> (Sacrifice / HiddenOracle / CopyBlueprint; crafting uses XW.Craft)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		const EProjectResult Result = XWProject::Start(World, City, FName(*Args[1]));
		XW_DEV_LOG(TEXT("Start project %s: %s"), *Args[1], XWProject::GetResultName(Result));
	}

	void ProjectStop(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Project.Stop <city> <project Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }

		XW_DEV_LOG(TEXT("Stop project %s: %s"), *Args[1],
			XWProject::Stop(World, City, FName(*Args[1])) ? TEXT("stopped") : TEXT("not running"));
	}

	// --- XW.Skill.Give / Equip / Unequip -------------------------
	void SkillGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Give <skill> [civ] (the civ knows it right away)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 0);
		FCivilization* Civ = World.GetEntities().FindCivilization(XWDev::ParseCiv(World, Args, 1));
		if (!Def || !Civ) { return; }

		const bool bAdded = XWSkillResearch::AddBlueprint(*Civ, Def->Id);
		XW_DEV_LOG(TEXT("%s %s %s"), *Civ->Name, bAdded ? TEXT("now knows") : TEXT("already knew"), *Def->Name);
	}

	void SkillEquip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Equip <person> <skill> [slot=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		const FNeutralSkillDef* Def = ParseNeutralSkill(Args, 1);
		if (!Person.IsSet() || !Def) { return; }
		const int32 Slot = (Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1) - 1;
		const ESkillSlotResult Result = XWSkillSlots::Equip(World, Person, Slot, Def->Id);
		XW_DEV_LOG(TEXT("%s slot %d equip %s: %s"), *Args[0], Slot + 1, *Def->Name, XWSkillSlots::GetResultName(Result));
	}

	void SkillUnequip(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Skill.Unequip <person> [slot=1]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		const int32 Slot = (Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1) - 1;
		XW_DEV_LOG(TEXT("%s slot %d: %s"), *Args[0], Slot + 1,
			XWSkillSlots::Unequip(World, Person, Slot) ? TEXT("removed") : TEXT("already empty (or bad slot)"));
	}

	// --- XW.Vault / Craft / Equip / Unequip / Appeasement.Give / Equipment.Give / Stock.Add ---
	void VaultShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivH = XWDev::ParseCiv(World, Args, 0);
		if (!CivH.IsSet()) { return; }
		TArray<FItemHandle> Items;
		XWDev::VaultOf(World, CivH, Items);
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
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 4)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Craft <city> <equipment Id> <luxury> <#appeasement...> [strategic...] (appeasements by #index from XW.Vault)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		const FCity* CityData = World.GetCities().Find(City);
		const FResourceDefinition* Lux = ParseResource(Args[2]);
		if (!CityData || !Lux) { return; }

		TArray<FItemHandle> Vault;
		XWDev::VaultOf(World, CityData->Civilization, Vault);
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
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Equip <person> <#equipment> (index from XW.Vault)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		TArray<FItemHandle> Vault;
		XWDev::VaultOf(World, P->Civilization, Vault);
		const int32 N = Args[1].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[1].Mid(1)) : INDEX_NONE;
		if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("Capital vault has no %s (see XW.Vault for indexes)"), *Args[1]); return; }
		const FString Name = XWItems::Describe(World, Vault[N]);
		XW_DEV_LOG(TEXT("%s equips %s: %s"), *P->Name, *Name, XWEquip::GetResultName(XWEquip::Equip(World, Who, Vault[N])));
	}

	void UnequipCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Unequip <person> <Weapon | Armor>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		EEquipSlot Slot;
		if (!Who.IsSet()) { return; }
		if (!XWData::FindEnumByName(Args[1], &GetEquipSlotId, Slot)) { XW_DEV_LOG(TEXT("Slot must be Weapon / Armor")); return; }
		XW_DEV_LOG(TEXT("%s unequips %s: %s"), *Args[0], *Args[1], XWEquip::GetResultName(XWEquip::Unequip(World, Who, Slot)));
	}

	void AppeasementGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Appeasement.Give <Tier: Common | Fine | ...> [civ] [kind] (into the capital store; reason comes from the Yog pool)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		EAppeasementTier Tier;
		if (!XWData::FindEnumByName(Args[0], &GetAppeasementTierId, Tier)) { XW_DEV_LOG(TEXT("Tier must be Common / Fine / Flawless / Perfect / Legendary / Mythic")); return; }
		const FCivilizationHandle CivH = XWDev::ParseCiv(World, Args, 1);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("This civilization has no capital")); return; }
		// 种类：第 3 个参数（种类 Id），不写取种类表第一种
		const FAppeasementKindDef* Kind = Args.IsValidIndex(2) ? XWAppeasementKinds::Find(FName(*Args[2])) : nullptr;
		if (!Kind && XWAppeasementKinds::GetAll().Num() > 0) { Kind = &XWAppeasementKinds::GetAll()[0]; }
		if (!Kind) { XW_DEV_LOG(TEXT("The kind table is empty")); return; }
		const FName Source = Kind->Id;
		FItemInstance Item = XWAppeasement::MakeAtTier(Source, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("Capital vault got one %s"), *XWItems::Describe(World, H));
	}

	/** 往首都库塞一件凡品装备（四维取普通档倍率、不凝固理性，走查库页用） */
	void EquipmentGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Equipment.Give <equipment Id> [civ] (Common tier, into the capital vault)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FEquipmentDef* Def = XWEquipment::Find(FName(*Args[0]));
		if (!Def) { XW_DEV_LOG(TEXT("No such equipment: %s (Ids in Equipment.csv)"), *Args[0]); return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(XWDev::ParseCiv(World, Args, 1));
		if (!Capital.IsSet()) { XW_DEV_LOG(TEXT("This civilization has no capital")); return; }
		FItemInstance Item;
		Item.DefId = Def->Id;
		Item.Tier = 0;
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Item.EquipmentBonus[A] = Def->Bonus[A] * World.EquipmentParams.TierMultiplier[0]; }
		const FItemHandle H = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		XW_DEV_LOG(TEXT("Capital vault got one %s"), *XWItems::Describe(World, H));
	}

	void StockAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Stock.Add <resource> <units> [civ] (strategic or luxury)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FResourceDefinition* R = ParseResource(Args[0]);
		FCivilization* Civ = World.GetEntities().FindCivilization(XWDev::ParseCiv(World, Args, 2));
		if (!R || !Civ) { return; }
		Civ->ResourceStockpile.FindOrAdd(R->Name) += FCString::Atof(*Args[1]);
		XW_DEV_LOG(TEXT("%s %s stock %.0f"), *Civ->Name, *R->DisplayName, Civ->GetStockpile(R->Name));
	}

	XW_DEV_COMMAND(GXWDevCivShow, "XW.Civ.Show", "Lists civilizations; with an index, shows its treasury, government, research, point pools, skill blueprints, cities, districts and projects. Usage: XW.Civ.Show [civ]", CivShow)
	XW_DEV_COMMAND(GXWDevDoc, "XW.Doc", "Documents (L1c): no args = last 10; demo <person> <true> <stated> [True|Concealed|Deceived]; alter <id> <editor> <value>", Doc)
	XW_DEV_COMMAND(GXWDevErrand, "XW.Errand", "Errands (L1b): no args = list; start <kind> <leader> [members...]; progress <id> <delta>; abandon <id>", Errand)
	XW_DEV_COMMAND(GXWDevPersonaTags, "XW.PersonaTags", "Persona tags (2.0 B3-9): how many people carry each written tag. Usage: XW.PersonaTags", PersonaTagsCmd)
	XW_DEV_COMMAND(GXWDevLedger, "XW.Ledger", "Holdings ledger (L1a): no args = audit; [civ] = that treasury and its last 20 entries; cities [year] = every city's gold in / out by reason for a year (L4)", Ledger)
	XW_DEV_COMMAND(GXWDevYieldAdd, "XW.Yield.Add", "Adds yield to the treasury. Usage: XW.Yield.Add <yield> <amount> [civ]", YieldAdd)
	XW_DEV_COMMAND(GXWDevInstFound, "XW.Inst.Found", "Founds an institution at once, unlock not checked (screenshots: the council needs Inst.Senate, secret orders Inst.SecretGuard). Usage: XW.Inst.Found <institution Id> [civ]", InstFound)
	XW_DEV_COMMAND(GXWDevProgressShow, "XW.Progress.Show", "Shows researched / available / locked nodes of the three star chart trees. Usage: XW.Progress.Show [civ]", ProgressShow)
	XW_DEV_COMMAND(GXWDevProgressGrant, "XW.Progress.Grant", "Grants nodes at once (with prerequisites). Usage: XW.Progress.Grant <node Id | all> [civ]", ProgressGrant)
	XW_DEV_COMMAND(GXWDevBuild, "XW.Build", "Builds or upgrades a building at once. Usage: XW.Build <city> <building Id> [tile]", Build)
	XW_DEV_COMMAND(GXWDevProjectStart, "XW.Project.Start", "Starts a district project. Usage: XW.Project.Start <city> <project Id>", ProjectStart)
	XW_DEV_COMMAND(GXWDevProjectStop, "XW.Project.Stop", "Stops a district project. Usage: XW.Project.Stop <city> <project Id>", ProjectStop)
	XW_DEV_COMMAND(GXWDevSkillGive, "XW.Skill.Give", "Gives a skill blueprint. Usage: XW.Skill.Give <skill> [civ] [unlock]", SkillGive)
	XW_DEV_COMMAND(GXWDevSkillEquip, "XW.Skill.Equip", "Equips a skill on a person. Usage: XW.Skill.Equip <person> <skill> [slot=1]", SkillEquip)
	XW_DEV_COMMAND(GXWDevSkillUnequip, "XW.Skill.Unequip", "Unequips a skill. Usage: XW.Skill.Unequip <person> [slot=1]", SkillUnequip)
	XW_DEV_COMMAND(GXWDevVault, "XW.Vault", "Lists the capital vault (with #index). Usage: XW.Vault [civ]", VaultShow)
	XW_DEV_COMMAND(GXWDevCraft, "XW.Craft", "Queues crafting. Usage: XW.Craft <city> <equipment Id> <luxury> <#appeasement...> [strategic...]", Craft)
	XW_DEV_COMMAND(GXWDevEquip, "XW.Equip", "Equips gear on a person. Usage: XW.Equip <person> <#equipment>", EquipCmd)
	XW_DEV_COMMAND(GXWDevUnequip, "XW.Unequip", "Unequips gear. Usage: XW.Unequip <person> <Weapon | Armor>", UnequipCmd)
	XW_DEV_COMMAND(GXWDevEquipmentGive, "XW.Equipment.Give", "Puts a Common equipment into the capital vault (for walkthroughs). Usage: XW.Equipment.Give <equipment Id> [civ]", EquipmentGive)
	XW_DEV_COMMAND(GXWDevAppeasementGive, "XW.Appeasement.Give", "Puts an appeasement into the capital vault. Usage: XW.Appeasement.Give <tier> [civ] [kind]", AppeasementGive)
	XW_DEV_COMMAND(GXWDevStockAdd, "XW.Stock.Add", "Adds resource stock. Usage: XW.Stock.Add <resource> <units> [civ]", StockAdd)
	XW_DEV_COMMAND(GXWDevEra, "XW.Era", "Shows the world era (redo 3a); with an era Id, enters it (only forward). Usage: XW.Era [Ancient | Classical | Steam | Gods]", EraCmd)
	XW_DEV_COMMAND(GXWDevCityPacify, "XW.City.Pacify", "Orders a captured city (step 5k): Conciliate / Suppress / Edify, once, within the window after capture. Usage: XW.City.Pacify <city> <kind>", CityPacify)
	XW_DEV_COMMAND(GXWDevPosts, "XW.Posts", "Lists building posts (3d-4): who holds each post, proficiency, adepts, mentors; last line totals. Usage: XW.Posts", PostsCmd)
	XW_DEV_COMMAND(GXWDevGaze, "XW.Gaze", "Shows each god's gaze on a person and his primal-desire readings (redo 3c-2a). Usage: XW.Gaze <person>", GazeCmd)
	XW_DEV_COMMAND(GXWDevMod, "XW.Mod", "Final value of a modifier effect on a tile / city / civ / person / the world, with every source and condition (skeleton effects). Usage: XW.Mod <tile|city|civ|person|world> [target] <effect>", ModCmd)
	XW_DEV_COMMAND(GXWDevModAdd, "XW.Mod.Add", "Debug: attach modifier entries to a target (not saved). Usage: XW.Mod.Add <tile|city|civ|person|world> [target] <effect> <value> [| condition ...] [; ...]", ModAddCmd)
	XW_DEV_COMMAND(GXWDevModClear, "XW.Mod.Clear", "Debug: remove all entries added by XW.Mod.Add", ModClearCmd)
	XW_DEV_COMMAND(GXWDevRange, "XW.Range", "Tiles, people and cities within a range around a tile, with distances (skeleton spatial: Hex / Cliff / Walk / Adjacent). Usage: XW.Range <range Id | Hex:N | Cliff:N | Walk:N | Adjacent:1> <tile index | city:N>", RangeCmd)
}
