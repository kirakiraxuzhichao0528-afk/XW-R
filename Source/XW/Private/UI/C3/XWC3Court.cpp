// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Stars.h"
#include "UI/C3/SXWOracleReveal.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Game/XWDemoGameMode.h"
#include "Game/XWDemoPlayerController.h"
#include "Progress/CivilizationProgress.h"
#include "World/Cases.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Memorials.h"
#include "World/Network.h"
#include "World/YieldTypes.h"
#include "World/Offices.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"

namespace XWC3Court
{
	namespace
	{
		AXWDemoGameMode* Mode()
		{
			UWorld* W = GWorld;
			return W ? W->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		}
	}

	const FXWWorld* World()
	{
		AXWDemoGameMode* M = Mode();
		return M ? M->GetSimWorld() : nullptr;
	}

	FXWWorld* WorldMutable()
	{
		AXWDemoGameMode* M = Mode();
		return M ? M->GetSimWorldForDev() : nullptr;
	}

	FCivilizationHandle YogCiv()
	{
		const FXWWorld* W = World();
		return W ? XWYogStart::FindYogCivilization(*W) : FCivilizationHandle();
	}

	FCommandResult Issue(FXWCommand Command)
	{
		AXWDemoGameMode* M = Mode();
		const FXWWorld* W = World();
		if (!M || !W) { FCommandResult R; R.Code = TEXT("NoWorld"); return R; }
		Command.Issuer = W->GetProtagonist();
		const FCommandResult R = M->IssuePlayerCommand(Command, YogCiv());
		XWC3OracleReveal::MaybeShow();   // 这一下完成了手上的神谕牌：下一帧弹恩赐揭晓
		return R;
	}

	bool EnsureCourt()
	{
		FXWWorld* W = WorldMutable();
		if (!W) { return false; }
		if (!XWCourtDay::IsInCourt(*W) && XWCourtDay::IsCourtDue(*W)) { FXWCommand C; C.Verb = ECommandVerb::CourtBegin; Issue(C); }   // 到了该开的回合：发 CourtBegin 进指令日志
		if (!XWCourtDay::IsInCourt(*W)) { XWCourtDay::Open(*W); }   // 不是该开的时候（开发命令）：同 XW.Court open
		return XWCourtDay::IsInCourt(*W);
	}

	FText BetweenYears()
	{
		const FXWWorld* W = World();
		const int32 Before = W ? XWCourtDay::GetYearBeforeCourt(*W) : 0;
		if (Before <= 0) { return XWText::Get(TEXT("UI.Court.BeforeYear1")); }
		return XWTheme::Fmt(TEXT("UI.Court.Between"), TEXT("A"), XWText::Int(Before), TEXT("B"), XWText::Int(Before + 1));
	}

	namespace
	{
		FText AuthorName(const FDocCase& Case)
		{
			const FXWWorld* W = World();
			for (int32 Id : Case.Memorials)
			{
				const FMemorial* M = W ? XWMemorials::Find(*W, Id) : nullptr;
				const FPerson* P = M ? W->GetEntities().FindPerson(M->Author) : nullptr;
				if (P) { return FText::FromString(P->Name); }
			}
			return XWText::Get(TEXT("UI.Court.Nobody"));
		}
	}

	FText WhoAsks(const FDocCase& Case)
	{
		const XWCases::FIgnoreOutcome O = XWCases::GetIgnoreOutcome(Case);
		const FCaseAskDef* Ask = XWCases::FindAsk(O.Ask);
		return XWTheme::Fmt(TEXT("UI.Court.WhoAsks"), TEXT("Who"), AuthorName(Case), TEXT("Ask"), FText::FromString(Ask ? Ask->DisplayName : FString()));
	}

	FText KindName(const FDocCase& Case)
	{
		const FCaseKindDef* K = XWCases::FindKind(Case.Kind);
		return FText::FromString(K ? K->DisplayName : Case.Kind.ToString());
	}

	FText ShortName(const FDocCase& Case)
	{
		const FXWWorld* W = World();
		const FMemorial* M = W && Case.Memorials.Num() > 0 ? XWMemorials::Find(*W, Case.Memorials[0]) : nullptr;
		if (M && !M->Cause.IsNone())
		{
			const FString Key = TEXT("MemorialCauses.") + M->Cause.ToString() + TEXT(".Short");
			if (XWText::Has(*Key)) { return XWText::Get(*Key); }
		}
		return KindName(Case);
	}

	FText ChamberlainTitle(FPersonHandle Person)
	{
		const FXWWorld* W = World();
		const FOfficeDef* Best = nullptr;
		if (W && Person.IsSet())
		{
			TArray<const FOfficeDef*> Offices;
			XWOffices::GetOffices(*W, Person, Offices);
			for (const FOfficeDef* O : Offices) { if (O->Institution == FName(TEXT("Inst.Chamberlain")) && (!Best || O->bHead)) { Best = O; } }
		}
		return Best ? XWText::Get(*(TEXT("Offices.") + Best->Id.ToString() + TEXT(".Name"))) : XWText::Get(TEXT("UI.Memorials.Chamberlain"));
	}

	FText SuggestLine(const FText& Act)
	{
		const FXWWorld* W = World();
		const FPersonHandle Head = W ? XWOffices::GetHead(*W, YogCiv(), FName(TEXT("Inst.Chamberlain"))) : FPersonHandle();
		if (!Head.IsSet()) { return XWTheme::Fmt(TEXT("UI.Memorials.SuggestYog"), TEXT("Act"), Act); }
		return XWTheme::Fmt(TEXT("UI.Memorials.SuggestBy"), TEXT("Office"), ChamberlainTitle(Head), TEXT("Act"), Act);
	}

	FText SubjectName(const FDocCase& Case)
	{
		const FXWWorld* W = World();
		if (!W) { return FText::GetEmpty(); }
		if (Case.Subject.IsSet()) { return FText::FromString(XWNetwork::GetNodeName(*W, Case.Subject)); }
		if (!Case.SubjectKey.IsNone())   // 主题是机构或圣职（荐人的主题是 Office.X，名字在 Offices.Office.X.Name）
		{
			const FString Key = Case.SubjectKey.ToString();
			const FString Inst = TEXT("Institutions.") + Key + TEXT(".Name"), Office = TEXT("Offices.") + Key + TEXT(".Name");
			return XWText::Has(*Inst) ? XWText::Get(*Inst) : XWText::Has(*Office) ? XWText::Get(*Office) : FText::FromString(Key);
		}
		return FText::GetEmpty();
	}

	FText TopicName(const FDocCase& Case)
	{
		FText Who = SubjectName(Case);
		if (Who.IsEmpty())
		{
			const FXWWorld* W = World();
			for (int32 Id : Case.Memorials)
			{
				const FMemorial* M = W ? XWMemorials::Find(*W, Id) : nullptr;
				if (const FPerson* P = M ? W->GetEntities().FindPerson(M->Author) : nullptr) { Who = FText::FromString(P->Name); break; }
			}
		}
		return Who.IsEmpty() ? ShortName(Case) : FText::FromString(ShortName(Case).ToString() + TEXT(" · ") + Who.ToString());
	}

	FString KindIcon(const FDocCase& Case)
	{
		// 样张 05 的五个诉求图标：盾（军务）、人（人事、地方、民情）、冠（朝局、外交、财计、营造）、碑（礼仪与神务、家事、灾异）、链（刑名、监察）
		const FString K = Case.Kind.ToString();
		if (K == TEXT("Case.Military")) { return TEXT("ic-shield"); }
		if (K == TEXT("Case.Personnel") || K == TEXT("Case.Local") || K == TEXT("Case.People") || K == TEXT("Case.Learning")) { return TEXT("ic-person"); }
		if (K == TEXT("Case.Rites") || K == TEXT("Case.Household") || K == TEXT("Case.Disaster")) { return TEXT("ic-grave"); }
		if (K == TEXT("Case.Justice") || K == TEXT("Case.Audit")) { return TEXT("ic-chain"); }
		return TEXT("ic-crown");
	}

	FText IgnoreLine(const FDocCase& Case, bool& bBad)
	{
		const XWCases::FIgnoreOutcome O = XWCases::GetIgnoreOutcome(Case);
		bBad = O.bBad;
		const FString Key = FString(TEXT("UI.Court.Ignore.")) + (O.Ask.IsNone() ? FString(TEXT("Ask.Inform")) : O.Ask.ToString());
		return XWTheme::Fmt(*Key, TEXT("Who"), AuthorName(Case));
	}

	void Book(TArray<const FDocCase*>& Out)
	{
		Out.Reset();
		if (const FXWWorld* W = World()) { XWCases::GetBook(*W, YogCiv(), Out); }
	}

	FText NextStars(bool& bAnyEmpty)
	{
		bAnyEmpty = false;
		const FXWWorld* W = World();
		const FCivilization* C = W ? W->GetEntities().FindCivilization(YogCiv()) : nullptr;
		if (!C) { return FText::GetEmpty(); }
		const FYields PerTurn = XWCityYields::ComputeCivilizationYields(*W, YogCiv());
		FString Lines;
		for (int32 T = 0; T < static_cast<int32>(EProgressTree::Num); ++T)
		{
			const EProgressTree Tree = static_cast<EProgressTree>(T);
			const FName Cur = C->Progress.GetCurrentResearch(Tree);
			const FProgressNode* N = Cur.IsNone() ? nullptr : W->GetTrees().FindNode(Cur);
			const FText TreeName = XWText::Get(Tree == EProgressTree::Technology ? TEXT("UI.Court.TreeTech") : TEXT("UI.Court.TreeCivic"));
			FText Line;
			if (!N)
			{
				bAnyEmpty = true;
				const FProgressNode* Pick = W->GetTrees().FindNode(XWProgress::PickNextResearch(Tree, C->Progress, W->GetTrees()));   // 空着由规则照星表次序接
				Line = Pick ? XWTheme::Fmt(TEXT("UI.Court.StarAuto"), TEXT("Tree"), TreeName, TEXT("Star"), FText::FromString(Pick->DisplayName)) : XWTheme::Fmt(TEXT("UI.Court.StarNone"), TEXT("Tree"), TreeName);
			}
			else
			{
				const float Fuel = PerTurn.Get(Tree == EProgressTree::Technology ? EYieldType::Science : EYieldType::Culture);
				const float Left = FMath::Max(0.0f, N->Cost - C->Progress.GetInvested(N->Id));
				Line = Fuel > 0.0f
					? XWTheme::Fmt(TEXT("UI.Court.StarYears"), TEXT("Tree"), TreeName, TEXT("Star"), FText::FromString(N->DisplayName), TEXT("Years"), XWText::Int(FMath::Max(1, FMath::CeilToInt(Left / Fuel))))
					: XWTheme::Fmt(TEXT("UI.Court.StarStuck"), TEXT("Tree"), TreeName, TEXT("Star"), FText::FromString(N->DisplayName));
			}
			Lines += (Lines.IsEmpty() ? TEXT("") : TEXT("\n")) + Line.ToString();
		}
		return FText::FromString(Lines);
	}

	void OpenStarChart()
	{
		XWC3Stars::Open();
	}

	int32& EndingFrom() { static int32 V = INDEX_NONE; return V; }

	void EndYear()
	{
		AXWDemoGameMode* M = Mode();
		const FXWWorld* W = World();
		if (!M || !W || IsEndingYear()) { return; }
		EndingFrom() = W->GetCurrentTurn();
		M->StepTurns(1);
	}

	bool IsEndingYear()
	{
		const FXWWorld* W = World();
		if (!W || EndingFrom() == INDEX_NONE) { return false; }
		if (W->GetCurrentTurn() != EndingFrom()) { EndingFrom() = INDEX_NONE; return false; }
		return true;
	}

	bool IsCourtDue(int32* OutCourtNo)
	{
		const FXWWorld* W = World();
		if (!W || XWCourtDay::IsInCourt(*W)) { return false; }
		const XWCourtDay::FCalendar C = XWCourtDay::GetCalendarOfTurn(*W, W->GetCurrentTurn());
		if (OutCourtNo) { *OutCourtNo = C.CourtNo; }
		return XWCourtDay::IsCourtDue(*W);
	}

	void FocusTile(int32 Tile)
	{
		UWorld* W = GWorld;
		if (Tile == INDEX_NONE) { return; }
		if (AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr) { PC->FocusTileForUI(Tile); }
	}
}
