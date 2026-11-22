// Copyright Epic Games, Inc. All Rights Reserved.

// 呈报：审计院巡察、圣职监察院弹劾、巡查办成、天灾报灾（代码规范 B1 从 Memorials.cpp 拆出）

#include "World/Memorials.h"
#include "World/MemorialsShared.h"
#include "World/Modifiers.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Commands.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Factions.h"
#include "World/Policies.h"
#include "World/Holdings.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/CityPlans.h"
#include "Entity/SequenceTable.h"
#include "World/Disasters.h"
#include "World/Chronicle.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Cases.h"
#include "World/Captives.h"
#include "World/Diplomacy.h"
#include "World/Kin.h"
#include "World/Relations.h"
#include "Entity/LifeStage.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"

namespace XWMemorials
{
namespace Shared
{
	/** 审计院每年巡察（2.0 落地 B7-4）：首都以外的城，按去年贪得多的先查，同样多的按登记序；一年查 Count 座 */
	static void InspectDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		Cities.RemoveAll([&World](FCityHandle C) { const FCity* X = World.GetCities().Find(C); return !X || X->bIsCapital; });
		auto GraftOf = [&World](FCityHandle C) { const FCityRevenue* L = XWRevenue::Find(World, C); return L ? L->LastGraft.Get(EYieldType::Gold) : 0.0f; };
		Algo::StableSortBy(Cities, [&GraftOf](FCityHandle C) { return -GraftOf(C); });
		if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("InspectFiefFirst"), 0.0f) > 0.0f)   // 按田奉纳令：封地先查（内容审核第 5 批）
		{
			Algo::StableSortBy(Cities, [&World](FCityHandle C) { return XWOffices::GetFiefLord(World, C).IsSet() ? 0 : 1; });
		}
		for (int32 I = 0; I < FMath::Min(Count, Cities.Num()); ++I) { Inspect(World, Civ, Cities[I], Doer); }
	}

	namespace { struct FDutyRegistrar { FDutyRegistrar() { XWInstitutions::RegisterDuty(TEXT("Duty.Inspect"), &InspectDuty); } } GInspectDuty; }

	/** 圣职监察院的弹劾（内容审核第 4 批）：巡察查出过贪的本国人，由主事写弹劾进案卷；对头党的先写；同一对人开着的不再递 */
	static void ImpeachDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		const int32 DoerFaction = XWFactions::FindFactionOf(World, Doer);
		TArray<FPersonHandle> Targets;
		for (FPersonHandle H : C->People) { if (H != Doer && XWRevenue::GetExposed(World, H) > 0.0f && !HasOpen(World, TEXT("Impeach"), Doer, H)) { Targets.Add(H); } }
		Algo::StableSortBy(Targets, [&World, DoerFaction](FPersonHandle H) { const int32 F = XWFactions::FindFactionOf(World, H); return F != INDEX_NONE && F != DoerFaction ? 0 : 1; });   // 偏打对头的党
		int32 Filed = 0;
		for (FPersonHandle H : Targets)
		{
			if (Count > 0 && Filed >= Count) { break; }
			FDraft D;
			D.Cause = TEXT("Impeach");
			D.Author = Doer;
			D.Subject = H;
			D.Amount = XWRevenue::GetExposed(World, H);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(H)));
			D.Proposal = EdictProposal(TEXT("Demote"), H);
			TrySubmit(World, MoveTemp(D));
			++Filed;
		}
	}
	namespace { struct FImpeachRegistrar { FImpeachRegistrar() { XWInstitutions::RegisterDuty(TEXT("Duty.Impeach"), &ImpeachDuty); } } GImpeachDuty; }

	/** 这本奏章是不是这座城递上来的（上奏的人住在那座城，或说的是那座城的城主） */
	static bool FromCity(const FXWWorld& World, const FMemorial& M, FCityHandle City)
	{
		const FPerson* A = World.GetEntities().FindPerson(M.Author);
		const FCityHandle Home = World.GetCities().GetCityOf(M.Author).IsSet() ? World.GetCities().GetCityOf(M.Author) : (A ? A->FromCity : FCityHandle());
		return Home == City;
	}

	/**
	 * 巡察一事办成（内容审核第 1 批，用户 11-12 定甲）：这卷案里递上来的奏章逐份对事实，不实的王看到真数（心声算读过）；
	 * 有不实的就在案卷上记一笔（下一朝交定罪，不当场处置），写一份钉住的查明报告
	 */
	void InspectCase(FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FPersonHandle Inspector)
	{
		FDocCase* Case = World.Documents.Cases.FindByPredicate([Thread](const FDocCase& X) { return X.Thread == Thread; });
		if (!Case || Case->Civ != Civ) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		FDocument Report;
		Report.Kind = TEXT("InspectReport");
		Report.Speaker = FNetNode::Of(Inspector);
		Report.Audience.Add(FNetNode::Of(King));
		Report.Said.Source = EWordingSource::Template;
		Report.Said.Key = TEXT("Memo.InspectCaseReport.Said");
		Report.bPinned = true;
		for (FMemorial& M : World.Memorials.List)
		{
			if (!Case->Memorials.Contains(M.Id) || IsTruthful(World, M)) { continue; }
			M.bInnerRead = true;   // 王看到真数
			Case->bFoundFalse = true;
			FDocFact Fact;
			Fact.Key = TEXT("Amount");
			Fact.About = FNetNode::Of(M.Author);
			if (const FDocument* Doc = XWDocs::Find(World, M.Document); Doc && Doc->Facts.Num() > 0) { Fact.TrueValue = Doc->Facts[0].TrueValue; }
			Fact.StatedValue = Fact.TrueValue;
			Report.Facts.Add(Fact);
			FWorldEvent E;
			E.Kind = EWorldEventKind::InspectFound;
			E.Civ = Civ;
			E.Person = M.Author;
			E.Other = Inspector;
			E.Count = M.Id;
			const FDocument* Original = XWDocs::Find(World, M.Original);
			E.Amount = Original && !XWDocs::IsTruthful(*Original) ? 1.0f : 0.0f;
			XWEvents::Note(World, MoveTemp(E));
		}
		Report.Said.Args.Add(NumArg(TEXT("Count"), (float)Report.Facts.Num()));
		XWDocs::Write(World, MoveTemp(Report));
	}

	/**
	 * 巡查办成（第一版落地 L3d-6）：这座城一年内递上来的奏章逐份对事实，不实的王看到真数（心声算读过）、写一份钉住的查明报告；
	 * 上奏的人自己瞒的（原件就不实）发「巡查查明」并让本国人对他轻蔑（贪污被揭发那一类；L4 起截留贪污也在这里查）
	 */
	void Inspect(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City, FPersonHandle Inspector)
	{
		const int32 Since = World.GetCurrentTurn() - FMath::Max(1, World.AgingParams.TurnsPerYear);
		const FPersonHandle King = World.GetRulerOf(Civ);
		FDocument Report;
		Report.Kind = TEXT("InspectReport");
		Report.Speaker = FNetNode::Of(Inspector);
		Report.Audience.Add(FNetNode::Of(King));
		Report.Said.Source = EWordingSource::Template;
		Report.Said.Key = TEXT("Memo.InspectReport.Said");
		Report.Said.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(City)));
		Report.bPinned = true;
		TArray<FPersonHandle> Liars, Grafters;
		for (FMemorial& M : World.Memorials.List)
		{
			if (M.Civ != Civ || M.Turn < Since || !FromCity(World, M, City) || IsTruthful(World, M)) { continue; }
			M.bInnerRead = true;   // 王看到真数
			const FDocument* Original = XWDocs::Find(World, M.Original);
			const bool bLied = Original && !XWDocs::IsTruthful(*Original);
			if (bLied && M.Cause == TEXT("TaxReport"))   // 年账里瞒的贪污（L4-4）：记下能追缴的数
			{
				for (const FDocFact& F : Original->Facts) { if (F.Key == TEXT("Graft") && F.TrueValue > 0.0f) { XWRevenue::NoteExposed(World, M.Author, F.TrueValue); Grafters.AddUnique(M.Author); } }
			}
			FDocFact Fact;
			Fact.Key = TEXT("Amount");
			Fact.About = FNetNode::Of(M.Author);
			if (const FDocument* Doc = XWDocs::Find(World, M.Document); Doc && Doc->Facts.Num() > 0) { Fact.TrueValue = Doc->Facts[0].TrueValue; }
			Fact.StatedValue = Fact.TrueValue;
			Report.Facts.Add(Fact);
			FWorldEvent E;
			E.Kind = EWorldEventKind::InspectFound;
			E.Civ = Civ;
			E.City = City;
			E.Person = M.Author;
			E.Other = Inspector;
			E.Count = M.Id;
			E.Amount = bLied ? 1.0f : 0.0f;
			XWEvents::Note(World, MoveTemp(E));
			if (bLied) { Liars.AddUnique(M.Author); }
		}
		if (!World.IsPlayerControlled(Civ))   // 别国不收年账奏章（只阅的不递，L8c5）：巡查直接对这座城去年的年账，查出的贪污记进能追缴的数（L8c8-4）
		{
			const FCityRevenue* Ledger = XWRevenue::Find(World, City);
			const float Graft = Ledger ? Ledger->LastGraft.Get(EYieldType::Gold) : 0.0f;
			if (Ledger && Ledger->LastGrafter.IsSet() && Graft > 0.0f && XWRevenue::GetExposed(World, Ledger->LastGrafter) <= 0.0f)
			{
				XWRevenue::NoteExposed(World, Ledger->LastGrafter, Graft);
				Grafters.AddUnique(Ledger->LastGrafter);
				Liars.AddUnique(Ledger->LastGrafter);
				FWorldEvent E;
				E.Kind = EWorldEventKind::InspectFound;
				E.Civ = Civ;
				E.City = City;
				E.Person = Ledger->LastGrafter;
				E.Other = Inspector;
				E.Count = INDEX_NONE;
				E.Amount = 1.0f;
				XWEvents::Note(World, MoveTemp(E));
			}
		}
		if (World.IsPlayerControlled(Civ))   // 多抽（内容审核第 2 批）：去年年账里封君多拿的那一份，记进能追缴的数，圣职监察院（没有就首辅）告他
		{
			const FCityRevenue* L = XWRevenue::Find(World, City);
			const FPersonHandle Lord = L ? L->LastFiefSkimmer : FPersonHandle();
			if (Lord.IsSet() && L->LastFiefSkim > 0.0f && Alive(World, Lord) && XWRevenue::GetExposed(World, Lord) <= 0.0f)
			{
				XWRevenue::NoteExposed(World, Lord, L->LastFiefSkim);
				Grafters.AddUnique(Lord);
				Liars.AddUnique(Lord);
				FDraft D;
				D.Cause = TEXT("FiefSkim");
				D.Author = XWOffices::GetHead(World, Civ, TEXT("Inst.Audit"));
				if (!D.Author.IsSet() || D.Author == King) { D.Author = Minister(World, Civ); }
				D.Subject = Lord;
				D.bNoLie = true;
				D.Proposal = EdictProposal(TEXT("Recover"), Lord);
				D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Lord)));
				if (D.Author.IsSet() && D.Author != Lord) { TrySubmit(World, MoveTemp(D)); }
			}
		}
		Report.Said.Args.Add(NumArg(TEXT("Count"), (float)Report.Facts.Num()));
		XWDocs::Write(World, MoveTemp(Report));
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const float Contempt = XWParams::Get<FEdictParams>().ExposedLieContempt;
		for (FPersonHandle Liar : Liars)   // 故意瞒报：本国人看轻他；贪污被揭发看得更轻，王握他把柄（L4-4）
		{
			const bool bGraft = Grafters.Contains(Liar);
			const float Amount = bGraft ? XWParams::Get<FRevenueParams>().GraftContempt : Contempt;
			for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { if (H != Liar && Alive(World, H)) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(Liar), Amount, bGraft ? FName(TEXT("GraftExposed")) : FName(TEXT("LieExposed"))); } }
			if (bGraft && King.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Leverage"), FNetNode::Of(Liar), true, TEXT("GraftExposed")); }
		}
		for (FPersonHandle Grafter : Grafters) { XWRevenue::Recover(World, Grafter); }   // 查出多少拿多少（内容审核第 8 批，D7-4 第三节）：巡察查出的贪当场追回国库，不再从奖池凭空给钱
	}

	/** 天灾（第一版落地 L7c）：受灾的城主报灾、分城再请赈济或减免；本国最高的祭司（司祭以上）递异象，心里信不信是天意看他向不向着王 */
	void OnDisaster(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		const FCity* City = World.GetCities().Find(Event.City);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!City || City->Civilization != Civ) { return; }
		const EDisasterKind Kind = XWDisasters::KindOfChronicle(Event.Count);
		const FString KindId = GetDisasterKindId(Kind);
		const FString Name = XWText::Str(*(TEXT("Memo.Disaster.Kind.") + KindId));
		FPersonHandle Governor = GovernorOf(World, Event.City);
		if (!Alive(World, Governor) || Governor == King) { Governor = Minister(World, Civ); }
		if (Governor.IsSet())
		{
			FDraft D;
			D.Cause = TEXT("Disaster");
			D.Author = Governor;
			D.Subject = Governor;
			D.Amount = FMath::Max(1.0f, Event.Amount);
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			D.Args.Add(RawArg(TEXT("Loss"), XWText::Str(*(TEXT("Memo.Disaster.Loss.") + KindId))));
			TrySubmit(World, MoveTemp(D));
		}
		// 请示：请拨赈济金（估的数），估不出数的请减免上交；首都的库就是国库，不请
		if (!City->bIsCapital && Governor.IsSet() && GovernorOf(World, Event.City) == Governor)
		{
			FDraft D;
			D.Cause = TEXT("ReliefRequest");
			D.Author = Governor;
			D.Subject = Governor;
			D.bNoLie = true;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			const float Relief = FMath::RoundToFloat(Event.Amount);
			if (Relief > 0.0f)
			{
				D.Amount = Relief;
				D.Proposal = EdictProposal(TEXT("Subsidize"), FPersonHandle());
				D.Proposal.Amount = Relief;
				D.Args.Add(RawArg(TEXT("Ask"), XWText::Fmt(TEXT("Memo.ReliefRequest.Ask.Subsidize"), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Relief)))));
			}
			else if (XWRevenue::CanGrantRemission(World, Civ, Event.City))
			{
				D.Proposal = EdictProposal(TEXT("Remission"), FPersonHandle());
				D.Args.Add(RawArg(TEXT("Ask"), XWText::Str(TEXT("Memo.ReliefRequest.Ask.Remission"))));
			}
			D.Proposal.TargetCity = Event.City;
			if (D.Proposal.IsSet() && !HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
		}
		// 异象：本国序列最高的祭司（司祭以上，王除外）
		FPersonHandle Priest;
		ESequenceRank Best = ESequenceRank::Believer;
		if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
		{
			for (FPersonHandle H : C->People)   // 名单序：同序列取先入籍的
			{
				const FPerson* P = Alive(World, H);
				if (P && H != King && P->Rank > Best) { Best = P->Rank; Priest = H; }
			}
		}
		if (Priest.IsSet())
		{
			FDraft D;
			D.Cause = TEXT("DisasterOmen");
			D.Author = Priest;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			D.Args.Add(RawArg(TEXT("Belief"), XWText::Str(XWAuthority::GetWill(World, Priest, Civ) < 0.0f ? TEXT("Memo.DisasterOmen.Believe") : TEXT("Memo.DisasterOmen.Doubt"))));
			TrySubmit(World, MoveTemp(D));
		}
	}
}
} // namespace XWMemorials
