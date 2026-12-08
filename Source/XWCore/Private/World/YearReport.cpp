// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/YearReport.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "World/Cases.h"
#include "World/Diplomacy.h"
#include "World/Chronicle.h"
#include "World/Disasters.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

const TCHAR* GetYearReportColumnId(EYearReportColumn Column)
{
	switch (Column)
	{
	case EYearReportColumn::Urgent: return TEXT("Urgent");
	case EYearReportColumn::News: return TEXT("News");
	case EYearReportColumn::Orders: return TEXT("Orders");
	case EYearReportColumn::Inform: return TEXT("Inform");
	case EYearReportColumn::Header: return TEXT("Header");
	default: return TEXT("Unknown");
	}
}

namespace XWYearReport
{

namespace
{
	FYearReportLine& Add(TArray<FYearReportLine>& Out, EYearReportColumn Column, const FString& Text, int32 Case = INDEX_NONE, FCityHandle City = FCityHandle())
	{
		FYearReportLine& L = Out.AddDefaulted_GetRef();
		L.Column = Column;
		L.Text = Text;
		L.Title = Text;
		L.Case = Case;
		L.City = City;
		return L;
	}

	/** 这本奏章的诉求是不是只有「知悉」（不进案卷册的那种） */
	bool OnlyInform(const FMemorialCauseDef& Cause)
	{
		if (Cause.Asks.IsEmpty()) { return Cause.bReadOnly; }
		for (FName A : Cause.Asks) { const FCaseAskDef* D = XWCases::FindAsk(A); if (!D || !D->bToReport) { return false; } }
		return true;
	}

	// 急报：开着的突发案
	void AddSuddenCases(const FXWWorld& World, FCivilizationHandle Civ, TArray<FYearReportLine>& Out)
	{
		for (const FDocCase& C : World.Documents.Cases)
		{
			if (!C.IsOpen() || !C.bSudden || C.bWithheld || C.Civ != Civ) { continue; }
			const FCaseKindDef* Kind = XWCases::FindKind(C.Kind);
			const FString KindName = Kind ? Kind->DisplayName : C.Kind.ToString();
			const FString Subject = C.Subject.IsSet() ? XWNetwork::GetNodeName(World, C.Subject) : FString();
			FYearReportLine& L = Add(Out, EYearReportColumn::Urgent, XWText::Fmt(TEXT("Report.Sudden"), TEXT("Kind"), FText::FromString(KindName), TEXT("Subject"), FText::FromString(Subject)), C.Thread);
			L.Title = Subject.IsEmpty() ? KindName : KindName + TEXT(" \u00b7 ") + Subject;
			L.Icon = TEXT("Sudden");
			L.bUrgent = true;
		}
	}

	// 急报：火山的「先知道」——有瞭望塔（VolcanoWarningTurns）的城附近、或无所不知那一片里有活跃的火山
	void AddVolcanoWarnings(const FXWWorld& World, FCivilizationHandle Civ, TArray<FYearReportLine>& Out)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		TArray<int32> Volcanoes;
		World.Disasters.ActiveVolcanoes.GetKeys(Volcanoes);
		Volcanoes.Sort();   // 按格号挑第一座（CS-10-01）
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City || XWModifiers::Get(World, FModifierTarget::OfCity(CH), TEXT("VolcanoWarningTurns")).Best <= 0.0f) { continue; }
			for (const int32 Volcano : Volcanoes)
			{
				if (World.GetGrid().GetDistance(City->CenterTile, Volcano) <= 3)
				{
					FYearReportLine& L = Add(Out, EYearReportColumn::Urgent, XWText::Fmt(TEXT("Report.Volcano"), TEXT("City"), FText::FromString(City->Name)), INDEX_NONE, CH);
					L.Icon = TEXT("Volcano");
					L.Tile = Volcano;
					L.bUrgent = true;
					break;
				}
			}
		}
		// 无所不知那一片里活跃的火山（瞭望塔已经报过的那座不重复报）
		TSet<int32> Seen;
		XWYogAbilities::AddPresenceSight(World, Civ, Seen);
		for (const int32 Volcano : Volcanoes)
		{
			if (!Seen.Contains(Volcano) || Out.ContainsByPredicate([Volcano](const FYearReportLine& X) { return X.Tile == Volcano && X.Icon == TEXT("Volcano"); })) { continue; }
			FYearReportLine& L = Add(Out, EYearReportColumn::Urgent, XWText::Str(TEXT("Report.VolcanoSeen")));
			L.Icon = TEXT("Volcano");
			L.Tile = Volcano;
			L.bUrgent = true;
		}
	}

	// 天下见闻：编年史里本国看得到、要布告的
	void AddNews(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out)
	{
		for (const FChronicleEntry& E : World.GetChronicle().GetEntries())
		{
			if (E.Turn != Turn || !XWChronicle::IsVisibleTo(E, Civ) || !XWChronicle::ShouldNotice(E)) { continue; }
			FYearReportLine& L = Add(Out, EYearReportColumn::News, XWChronicle::Describe(E), INDEX_NONE, E.City);
			L.Icon = TEXT("News");
			L.Tile = E.Tile;
		}
	}

	// 谕令进展：差事禀报；知悉：只有知悉一种诉求的奏章
	void AddMemorials(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out)
	{
		int32 Memos = 0;   // 只阅的表（问候、谢恩、贺表）：不一份一行，合成一行「收到 N 份」（呈册时自动阅掉）
		for (const FMemorial& M : World.Memorials.List)
		{
			if (M.Civ != Civ || M.Turn != Turn || M.Status == EMemorialStatus::Suppressed) { continue; }
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M.Cause);
			if (!Cause) { continue; }
			if (Cause->bReadOnly && M.Form == EMemorialForm::Memo) { ++Memos; continue; }
			const bool bErrand = M.Cause.ToString().StartsWith(TEXT("Errand")) || M.Cause == FName(TEXT("SchemeEnded"));
			const bool bInform = !bErrand && OnlyInform(*Cause);
			if (!bErrand && !bInform) { continue; }
			const FString Said = XWMemorials::RenderSaid(World, M);
			FYearReportLine& L = Add(Out, bErrand ? EYearReportColumn::Orders : EYearReportColumn::Inform, Said, bErrand ? M.Case : INDEX_NONE);
			L.Title = XWText::Has(*(TEXT("MemorialCauses.") + M.Cause.ToString() + TEXT(".Short"))) ? XWText::Str(*(TEXT("MemorialCauses.") + M.Cause.ToString() + TEXT(".Short"))) : Said;   // 标题用事由短名，下一行是奏章的话（没有短名时标题就是那句话）
			L.Sub = L.Title == Said ? FString() : Said;
			L.Memorial = M.Id;
			L.Icon = bErrand ? FName(TEXT("Errand")) : M.Cause == FName(TEXT("YearReport")) ? FName(TEXT("Account")) : FName(TEXT("Inform"));   // 城的年账（界面并成一行）
		}
		if (Memos > 0)
		{
			const FString Title = XWText::Fmt(TEXT("Report.Memos"), TEXT("N"), XWText::Int(Memos));
			FYearReportLine& L = Add(Out, EYearReportColumn::Inform, Title);
			L.Title = Title;
			L.Icon = TEXT("Inform");
		}
	}

	// 机构办了什么：这一年结束、有经手人的差事，按经手人一人一行：办成几件、没办成几件，下一行按种类数。
	// 「在路上」那一段与一直做的（耕地、驻守……）不算，作罢的不算
	void AddDelegated(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out)
	{
		struct FByAgent { FPersonHandle Who; int32 Done = 0; int32 Failed = 0; TArray<TPair<FName, int32>> Kinds; };
		TArray<FByAgent> Agents;
		for (const FErrand& E : World.Errands.List)   // 差事账序：确定
		{
			if (!E.Delegate.IsSet() || E.EndTurn != Turn || (E.Status != EErrandStatus::Succeeded && E.Status != EErrandStatus::Failed) || E.Kind == FName(TEXT("Travel"))) { continue; }
			const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
			const FPerson* D = World.GetEntities().FindPerson(E.Delegate);
			if (!Kind || Kind->bOngoing || !D || D->Civilization != Civ) { continue; }
			FByAgent* A = Agents.FindByPredicate([&E](const FByAgent& X) { return X.Who == E.Delegate; });
			if (!A) { A = &Agents.AddDefaulted_GetRef(); A->Who = E.Delegate; }
			(E.Status == EErrandStatus::Succeeded ? A->Done : A->Failed) += 1;
			TPair<FName, int32>* K = A->Kinds.FindByPredicate([&E](const TPair<FName, int32>& X) { return X.Key == E.Kind; });
			if (K) { ++K->Value; } else { A->Kinds.Add({ E.Kind, 1 }); }
		}
		for (const FByAgent& A : Agents)
		{
			const FPerson* D = World.GetEntities().FindPerson(A.Who);
			TArray<FString> Parts;
			for (const TPair<FName, int32>& K : A.Kinds)
			{
				const FErrandKindDef* Kind = XWErrands::FindKind(K.Key);
				Parts.Add(XWText::Fmt(TEXT("Report.DelegatedKind"), TEXT("Kind"), FText::FromString(Kind ? Kind->DisplayName : K.Key.ToString()), TEXT("N"), XWText::Int(K.Value)));
			}
			const FString Title = XWText::Fmt(TEXT("Report.Delegated"), TEXT("Who"), FText::FromString(D ? D->Name : FString()), TEXT("Done"), XWText::Int(A.Done), TEXT("Failed"), XWText::Int(A.Failed));
			const FString Sub = FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep")));
			FYearReportLine& L = Add(Out, EYearReportColumn::Orders, Title + TEXT(" ") + Sub);
			L.Title = Title;
			L.Sub = Sub;
			L.Icon = TEXT("Errand");
		}
	}

	// 页头：开着的神谕牌
	void AddOracleHeader(const FXWWorld& World, TArray<FYearReportLine>& Out)
	{
		TArray<const FOracleCard*> Cards;
		XWOracles::GetActiveCards(World, Cards);
		for (const FOracleCard* Card : Cards)
		{
			Add(Out, EYearReportColumn::Header, XWText::Fmt(TEXT("Report.Card"), TEXT("Card"), FText::FromString(XWData::Text(TEXT("OracleArcana"), Card->Arcana.ToString(), TEXT("Name"))),
				TEXT("Court"), XWText::Int(Card->Court + 1)));   // 下一次临世结算
		}
	}
}

namespace
{
	// 战事：每场在打的仗一行（对手、这一年攻下 / 丢了几城、开战以来对方或本国阵亡几人、厌战）；用户 12-08 定
	void AddWars(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out)
	{
		const float Weary = XWDiplomacy::GetWarWeariness(World, Civ);
		const float Line = XWParams::Get<FMemorialParams>().WarWearyLine;
		const FText Word = XWText::Get(Weary >= Line ? TEXT("UI.Diplo.Weary3") : Weary >= Line * 0.5f ? TEXT("UI.Diplo.Weary2") : TEXT("UI.Diplo.Weary1"));
		for (const FWarRecord& W : World.Pacts.Wars)   // 一场仗议和就删记录：还在的就是在打的
		{
			const bool bOurs = W.By == Civ;
			const FCivilizationHandle Other = bOurs ? W.Target : W.Target == Civ ? W.By : FCivilizationHandle();
			const FCivilization* O = Other.IsSet() ? World.GetEntities().FindCivilization(Other) : nullptr;
			if (!O) { continue; }
			int32 Taken = 0, Lost = 0;
			for (const FChronicleEntry& E : World.GetChronicle().GetEntries())
			{
				if (E.Turn != Turn || static_cast<EChronicleKind>(E.Kind) != EChronicleKind::CityCaptured) { continue; }
				if (E.Civ == Civ && E.OtherCiv == Other) { ++Taken; }
				else if (E.Civ == Other && E.OtherCiv == Civ) { ++Lost; }
			}
			const FString Title = XWText::Fmt(TEXT("Report.War"), TEXT("Civ"), FText::FromString(O->Name), TEXT("Taken"), XWText::Int(Taken), TEXT("Lost"), XWText::Int(Lost));
			const FString Sub = XWText::Fmt(bOurs ? TEXT("Report.WarDeathsTheirs") : TEXT("Report.WarDeathsOurs"), TEXT("N"), XWText::Int(W.TargetDeaths))   // 战果记的是被宣战一方的阵亡
				+ XWText::Str(TEXT("Common.ListSep")) + XWText::Fmt(TEXT("Report.WarWeary"), TEXT("N"), XWText::Int(FMath::RoundToInt(Weary)), TEXT("Word"), Word);
			FYearReportLine& L = Add(Out, EYearReportColumn::Inform, Title + TEXT(" ") + Sub);
			L.Title = Title;
			L.Sub = Sub;
			L.Icon = TEXT("War");   // 年报页画战事图标，点了开外交战事页
			L.Civ = Other;
		}
	}
}

void Build(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out)
{
	Out.Reset();
	if (!Civ.IsSet() || Civ != XWYogStart::FindYogCivilization(World)) { return; }

	// 依次拼：急报（突发案、火山）、天下见闻、谕令进展与知悉、机构办的事、页头
	AddSuddenCases(World, Civ, Out);
	AddVolcanoWarnings(World, Civ, Out);
	AddNews(World, Civ, Turn, Out);
	AddWars(World, Civ, Turn, Out);
	AddMemorials(World, Civ, Turn, Out);
	AddDelegated(World, Civ, Turn, Out);
	AddOracleHeader(World, Out);

	Out.StableSort([](const FYearReportLine& A, const FYearReportLine& B) { return static_cast<uint8>(A.Column) < static_cast<uint8>(B.Column); });
}

} // namespace XWYearReport
