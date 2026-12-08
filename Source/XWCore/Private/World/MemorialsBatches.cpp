// Copyright Epic Games, Inc. All Rights Reserved.

// 呈报：第一批、第二批新事由（听事件的与年头的）

#include "World/Memorials.h"
#include "World/MemorialsShared.h"
#include "World/Modifiers.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Commands.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"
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
	// --- 第一批新事由（只做读现有状态就能判的 10 条；只有犹格之国递） ---------------

	/** 机构办事的人；机构没立或没人就是首辅（宫务大臣） */
	static FPersonHandle HeadOr(const FXWWorld& World, FCivilizationHandle Civ, const TCHAR* Institution)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FPersonHandle H = XWOffices::GetHead(World, Civ, Institution);
		return H.IsSet() && H != King ? H : Minister(World, Civ);
	}

	/**
	 * 量刑：瞒的比例低罚俸、中降职、高下狱；拟的人（戒律署，没立就圣职监察院，再没有就首辅）
	 * 在乎他就轻一档、恨他过线就重一档，轻到底就不带；没官可降的降职改罚俸。查不到原件的（城的年账直接查出的贪）按中间那档
	 */
	static FMemorialProposal SentenceFor(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Accused, int32 MemorialId)
	{
		const FMemorialParams& P = Params();
		float Ratio = 0.5f * (P.SentenceDockRatio + P.SentenceDemoteRatio);
		if (const FMemorial* M = Find(World, MemorialId))
		{
			if (const FDocument* Doc = XWDocs::Find(World, M->Original); Doc && Doc->Facts.Num() > 0)
			{
				const FDocFact& F = Doc->Facts[0];
				Ratio = FMath::Abs(F.TrueValue - F.StatedValue) / FMath::Max(1.0f, FMath::Abs(F.TrueValue));
			}
		}
		int32 Step = Ratio < P.SentenceDockRatio ? 1 : Ratio < P.SentenceDemoteRatio ? 2 : 3;
		FPersonHandle Judge = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice"));
		if (!Judge.IsSet()) { Judge = HeadOr(World, Civ, TEXT("Inst.Audit")); }
		if (Judge.IsSet() && Judge != Accused)
		{
			if (XWNetwork::Cares(World, Judge, Accused, P.DraftCareLine)) { --Step; }
			else if (XWNetwork::Get(World, FNetNode::Of(Judge), TEXT("Hatred"), FNetNode::Of(Accused)) >= P.DraftHateLine) { ++Step; }
		}
		Step = FMath::Min(Step, 3);
		if (Step == 2 && !XWOffices::GetOffice(World, Accused)) { Step = 1; }
		if (Step <= 0) { return FMemorialProposal(); }
		return EdictProposal(Step == 1 ? FName(TEXT("DockPay")) : Step == 2 ? FName(TEXT("Demote")) : FName(TEXT("Imprison")), Accused);
	}

	/**
	 * 俘虏处置的默认提议（释放、赎回、招降、处死四选一）：他肯降就招降；原国出得起赎金、肯赎就赎回；
	 * 递折子的人恨他过线就处死；都不是就释放。驳回 = 接着关着；「修改后批准」能在这四样里换
	 */
	static FMemorialProposal CaptiveProposal(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Author, FPersonHandle Captive)
	{
		FXWCommand Probe;
		Probe.Target = Captive;
		for (const TCHAR* Id : { TEXT("RecruitCaptive"), TEXT("RansomCaptive") })
		{
			if (XWCaptives::Check(World, Id, Probe, Civ).bOk) { return EdictProposal(Id, Captive); }
		}
		const bool bHates = Author.IsSet() && XWNetwork::Get(World, FNetNode::Of(Author), TEXT("Hatred"), FNetNode::Of(Captive)) >= Params().DraftHateLine;
		return EdictProposal(bHates ? FName(TEXT("ExecuteCaptive")) : FName(TEXT("ReleaseCaptive")), Captive);
	}

	void FirstBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		auto PersonOfCiv = [&](FPersonHandle H) { const FPerson* P = Alive(World, H); return P && P->Civilization == Civ && H != King; };
		switch (Event.Kind)
		{
		case EWorldEventKind::CityChangedHands:   // 城破请示（突发）：本国攻下一座城，城主（没有就首辅）请示怎么处置
		{
			if (Event.Civ != Civ || Event.Count != 1) { break; }
			FDraft D;
			D.Cause = TEXT("CitySacked");
			D.Author = GovernorOf(World, Event.City);
			if (!PersonOfCiv(D.Author)) { D.Author = HeadOr(World, Civ, TEXT("Inst.War")); }
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::Captured:   // 俘虏处置（突发）：本国关押了别国的人，俘获他的人（没有就首辅）请示
		{
			if (Event.Civ != Civ || Event.OtherCiv == Civ) { break; }
			FDraft D;
			D.Cause = TEXT("CaptiveDisposal");
			D.Author = PersonOfCiv(Event.Other) ? Event.Other : HeadOr(World, Civ, TEXT("Inst.War"));
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Proposal = CaptiveProposal(World, Civ, D.Author, Event.Person);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::OfficialRetired:   // 告老：告老的官上表求恩
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("Retire");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.bNoLie = true;
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::InspectFound:   // 贪腐线索：巡查查明故意瞒报，审计院（没有就首辅）告他
		{
			if (Event.Civ != Civ || Event.Amount < 1.0f || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			const FMemorial* Lie = Find(World, Event.Count);   // 瞒灾追责：瞒的是报灾、请赈济、灾异的异象，同一套量刑
			const bool bDisaster = Lie && (Lie->Cause == TEXT("Disaster") || Lie->Cause == TEXT("ReliefRequest") || Lie->Cause == TEXT("DisasterOmen"));
			D.Cause = bDisaster ? FName(TEXT("DisasterCoverup")) : FName(TEXT("GraftLead"));
			D.Author = HeadOr(World, Civ, TEXT("Inst.Audit"));
			if (D.Author == Event.Person) { break; }
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Proposal = SentenceFor(World, Civ, Event.Person, Event.Count);   // 带量刑：王准不占，改刑占
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::PeaceRejected:   // 议和被拒：本国提的议和对方不肯，首辅禀报（只阅）
		{
			if (Event.Civ != Civ || !Event.OtherCiv.IsSet()) { break; }
			FDraft D;
			D.Cause = TEXT("PeaceRejected");
			D.Author = Minister(World, Civ);
			if (!PersonOfCiv(D.Author)) { UE_LOG(LogXWCore, Log, TEXT("[XW.Memorials] peace rejected report: no minister to submit")); break; }
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Proposal.TargetCiv = Event.OtherCiv;   // 案的主题：那一国（不带提议）
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Event.OtherCiv)));
			const int32 Id = TrySubmitId(World, MoveTemp(D));
			const FMemorial* M = Id != INDEX_NONE ? Find(World, Id) : nullptr;
			UE_LOG(LogXWCore, Log, TEXT("[XW.Memorials] peace rejected report: memorial %d status %s"), Id, M ? GetMemorialStatusId(M->Status) : TEXT("not submitted"));
			break;
		}
		case EWorldEventKind::FiefVacant:   // 袭爵（袭爵与封地上限）：世袭的封君死了，最年长的成年子女递一卷，准了他袭爵
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Other)) { break; }
			FDraft D;
			D.Cause = TEXT("PeerSuccession");
			D.Author = Event.Other;
			D.Subject = Event.Other;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("ConfirmFiefHeir"), Event.Other);
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::ExploreFound:   // 神迹可闯：本国发现了一处探索点，管探索的（没有就首辅）请示派不派人
		{
			if (Event.Civ != Civ) { break; }
			FDraft D;
			D.Cause = TEXT("WonderOpen");
			D.Author = HeadOr(World, Civ, TEXT("Inst.ForeignFaith"));
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("SendTrial"), FPersonHandle());   // 准了就照派人树当场挑一队去闯这一处（格记在 Slot；奏章提议存不下各人的格，下令时由派遣登记方填）
			D.Proposal.Slot = Event.Tile;
			D.Args.Add(RawArg(TEXT("Site"), Event.OtherName));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		default: break;
		}
	}

	// 请拨款：城库亏空的分城，城主请国库拨钱
	static void SubmitFundRequests(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, FCityHandle Capital)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const FPersonHandle Gov = GovernorOf(World, CH);
			if (CH == Capital || !Gov.IsSet() || Gov == King || XWHoldings::Get(World, FHolder::OfCity(CH), EYieldType::Gold) >= 0.0f || HasOpen(World, TEXT("FundRequest"), Gov, Gov)) { continue; }
			FDraft D;
			D.Cause = TEXT("FundRequest");
			D.Author = Gov;
			D.Subject = Gov;
			D.bNoLie = true;
			D.Proposal.TargetCity = CH;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
			TrySubmit(World, MoveTemp(D));
		}
	}

	// 欠俸：欠着俸的官自己上书
	static void SubmitUnpaidSalary(FXWWorld& World, FPersonHandle King, const FCivilization* CivData)
	{
		for (FPersonHandle H : CivData->People)
		{
			if (H == King || !Alive(World, H) || !XWOffices::GetOffice(World, H) || HasOpen(World, TEXT("UnpaidSalary"), H, H)) { continue; }
			bool bOwed = false;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
			{
				for (const FRelationTie& T : Book->Ties) { if (T.Target.Kind == ENetNodeKind::City && XWNetwork::GetCount(World, FNetNode::Of(H), T.Target, TEXT("Arrears")) > 0) { bOwed = true; break; } }   // 欠饷记在人对城上
			}
			if (!bOwed) { continue; }
			FDraft D;
			D.Cause = TEXT("UnpaidSalary");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			TrySubmit(World, MoveTemp(D));
		}
	}

	/** 年头：请拨款、欠俸、荐人、机构主事 */
	void FirstBatchYear(FXWWorld& World, FCivilizationHandle Civ)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);

		// 请拨款：城库亏空的分城，城主请国库拨钱
		SubmitFundRequests(World, Civ, King, Capital);

		// 欠俸：欠着俸的官自己上书
		SubmitUnpaidSalary(World, King, CivData);

		// 厌战告急：本国厌战到线，首辅给每场在打的仗递一本，带议和提议（准了就派人去议和；用户 12-08 定）
		if (XWDiplomacy::GetWarWeariness(World, Civ) >= Params().WarWearyLine)
		{
			for (const FWarRecord& W : World.Pacts.Wars)
			{
				const FCivilizationHandle Other = W.By == Civ ? W.Target : W.Target == Civ ? W.By : FCivilizationHandle();
				const FDiplomaticTie* Tie = Other.IsSet() ? XWRelations::FindTie(World.GetEntities(), Civ, Other) : nullptr;
				if (!Tie || Tie->State != static_cast<uint8>(EDiplomaticState::War)) { continue; }
				if (World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Civ == Civ && M.Cause == FName(TEXT("WarWeary")) && M.Proposal.TargetCiv == Other && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); })) { continue; }
				const FPersonHandle Author = Minister(World, Civ);
				if (!Author.IsSet() || !Alive(World, Author)) { continue; }
				FDraft D;
				D.Cause = TEXT("WarWeary");
				D.Author = Author;
				D.Subject = Author;
				D.bNoLie = true;
				D.Proposal.Verb = ECommandVerb::ProposePeace;   // 敕令「议和」包的就是它
				D.Proposal.TargetCiv = Other;
				D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
				D.Args.Add(NumArg(TEXT("N"), FMath::RoundToFloat(XWDiplomacy::GetWarWeariness(World, Civ))));
				TrySubmit(World, MoveTemp(D));
			}
		}

		// 机构主事：立了的机构主事空着，首辅请王定人；荐人：王任免的官有空缺，内政部（没有就首辅）荐一位（一年荐一位）。
		// 「王任免」照年头补缺那一条（`XWOffices::TickYear`）：王一级的官，或者内政部没有主事时所有官（内殿执事长是四品，内政部空着时也归王定）
		const bool bNoInterior = !XWOffices::GetHead(World, Civ, TEXT("Inst.Interior")).IsSet();
		bool bRecommended = false;
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (!(XWOffices::IsKingLevel(O) || bNoInterior) || !XWOffices::IsOfficeOpen(World, Civ, O) || O.Line == EOfficeLine::Governor || O.Line == EOfficeLine::Envoy) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Civ, O.Id, Holders);
			if (Holders.Num() >= XWOffices::GetSeatLimit(World, Civ, O)) { continue; }
			if (O.bHead && !O.Institution.IsNone())
			{
				if (World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Civ == Civ && M.Cause == FName(TEXT("InstitutionHead")) && M.Proposal.Id == O.Id && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); })) { continue; }   // 这个主事已请示过、还没批（按官去重，不按递的人：一人可以同时请几个空缺）
				FPersonHandle Author = Minister(World, Civ);
				if (!Author.IsSet() || XWOffices::GetHead(World, Civ, O.Institution) == Author) { continue; }
				TSet<FPersonHandle> Nominated;   // 已被荐去别的缺、还没批的人不再挑（不然两个缺挑到同一人，第二本被「同一人已有在批的」挡掉）
				for (const FMemorial& M : World.Memorials.List)
				{
					if (M.Civ == Civ && (M.Cause == FName(TEXT("InstitutionHead")) || M.Cause == FName(TEXT("Recommend"))) && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Proposal.Target.IsSet()) { Nominated.Add(M.Proposal.Target); }
				}
				const FPersonHandle Pick = XWOffices::PickForOffice(World, Civ, O, Author, &Nominated);   // 首辅照荐人那一套挑一位；挑不出来不递
				if (!Pick.IsSet()) { UE_LOG(LogXWCore, Log, TEXT("[XW.Memorials] vacancy %s: no candidate in the capital, no petition"), *O.Id.ToString()); continue; }
				if (Pick == Author)   // 挑到的是首辅自己（内殿执事长空着时首辅就是品最高的官）：换一位重臣来递，没有就他自荐
				{
					for (FPersonHandle H : CivData->People)
					{
						if (H != Pick && H != King && Alive(World, H) && XWOffices::IsHighOfficial(World, H)) { Author = H; break; }
					}
				}
				FDraft D;
				D.Cause = TEXT("InstitutionHead");
				D.Author = Author;
				D.Subject = Pick;
				D.bNoLie = true;
				D.Proposal.Verb = ECommandVerb::AppointOffice;   // 准了任他（修改后批准可换人）；案的主题是这个官
				D.Proposal.Target = Pick;
				D.Proposal.Id = O.Id;
				D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Pick)));
				D.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
				if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); UE_LOG(LogXWCore, Log, TEXT("[XW.Memorials] vacancy %s: petition submitted"), *O.Id.ToString()); }
				continue;
			}
			if (bRecommended || !XWOffices::HasOfficialRoom(World, Civ)) { continue; }
			if (World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Civ == Civ && M.Cause == FName(TEXT("Recommend")) && M.Proposal.Id == O.Id && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); })) { continue; }   // 这个缺已经荐过一位还没批：不再荐第二位（一卷两本抢一席）
			const FPersonHandle Author = HeadOr(World, Civ, TEXT("Inst.Interior"));
			const FPersonHandle Pick = Author.IsSet() ? XWOffices::PickForOffice(World, Civ, O, Author) : FPersonHandle();
			if (!Pick.IsSet() || Pick == Author || HasOpen(World, TEXT("Recommend"), Author, Pick)) { continue; }
			FDraft D;
			D.Cause = TEXT("Recommend");
			D.Author = Author;
			D.Subject = Pick;
			D.bNoLie = true;
			D.Proposal.Verb = ECommandVerb::AppointOffice;   // 准了就任他；案的主题是这个官（人选之争并进同一卷）
			D.Proposal.Target = Pick;
			D.Proposal.Id = O.Id;
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Pick)));
			D.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
			TrySubmit(World, MoveTemp(D));
			bRecommended = true;
			// 人选之争：别的朋党的头领照自己的挑法挑出的是他那一党的人，也递一本，进同一卷；王准哪本就任哪个
			const int32 PickOrg = XWFactions::FindFactionOf(World, Pick);
			TSet<int32> SeenOrgs;
			for (FPersonHandle H : CivData->People)
			{
				const int32 Org = XWFactions::FindFactionOf(World, H);
				if (Org == INDEX_NONE || Org == PickOrg || SeenOrgs.Contains(Org)) { continue; }
				SeenOrgs.Add(Org);
				const FPersonHandle Head = XWFactions::GetHead(World, Org);
				const FPerson* HP = Alive(World, Head);
				if (!HP || HP->Civilization != Civ || Head == King) { continue; }
				const FPersonHandle Own = XWOffices::PickForOffice(World, Civ, O, Head);
				if (!Own.IsSet() || Own == Pick || XWFactions::FindFactionOf(World, Own) != Org) { continue; }
				FDraft F;
				F.Cause = TEXT("AppointDispute");
				F.Author = Head;
				F.Subject = Own;
				F.bNoLie = true;
				F.Proposal.Verb = ECommandVerb::AppointOffice;
				F.Proposal.Target = Own;
				F.Proposal.Id = O.Id;
				F.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Own)));
				F.Args.Add(NodeArg(TEXT("Rival"), FNetNode::Of(Pick)));
				F.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
				TrySubmit(World, MoveTemp(F));
			}
		}
	}

	// --- 第二批新事由（方案 DevDocs/5-Flow/Plans/方案草稿/内容审核/批2-案与事由.md 第五、七节；只有犹格之国递） ---------

	// 晋升之争：同一阶对他较劲最深、过线的那位求优先晋升
	static void SubmitPromotionDispute(FXWWorld& World, const FMemorialParams& P, const FCivilization* CivData, const FWorldEvent& Event, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		if (!Ours(Event.Person) || Event.Count <= 0) { return; }
		const ESequenceRank Was = static_cast<ESequenceRank>(Event.Count - 1);
		FPersonHandle Best;
		float BestRival = P.PromoteRivalLine;
		for (FPersonHandle H : CivData->People)
		{
			const FPerson* X = Ours(H);
			if (!X || H == Event.Person || X->Rank != Was || !XWLifeStage::IsAdult(*X)) { continue; }
			const float R = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Rivalry"), FNetNode::Of(Event.Person));
			if (R >= BestRival) { BestRival = R; Best = H; }
		}
		if (!Best.IsSet() || HasOpen(World, TEXT("PromotionDispute"), Best, Best)) { return; }
		FDraft D;
		D.Cause = TEXT("PromotionDispute");
		D.Author = Best;
		D.Subject = Best;
		D.bNoLie = true;
		D.Proposal = EdictProposal(TEXT("PromoteFirst"), Best);
		D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
		TrySubmit(World, MoveTemp(D));
	}

	// 情敌：有官或有爵的人发现配偶有了第三者，告第三者（拆散）
	static void SubmitRivalPlea(FXWWorld& World, const FWorldEvent& Event, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		const FPerson* Me = Ours(Event.Person);
		const FPerson* Third = Ours(Event.Other);
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Event.Person);
		if (!Me || !Third || !Spouse.IsSet() || !XWLifeStage::IsRomanceAge(*Me) || !XWLifeStage::IsRomanceAge(*Third)) { return; }
		if (!XWOffices::GetOffice(World, Event.Person) && XWOffices::GetTitleRank(World, Event.Person) <= 0) { return; }
		if (!XWNetwork::HasLabel(World, FNetNode::Of(Event.Other), TEXT("Lover"), FNetNode::Of(Spouse))) { return; }   // 拆散要两人是恋人（婚外生了孩子、已经断了的不递：准了也下不成）
		FDraft D;
		D.Cause = TEXT("RivalPlea");
		D.Author = Event.Person;
		D.Subject = Event.Other;
		D.bNoLie = true;
		D.Proposal = EdictProposal(TEXT("Separate"), Event.Other);
		D.Proposal.People.Add(Spouse);
		D.Proposal.Slot = 0;   // 流放第三者
		D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Other)));
		if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
	}

	// 暗害案：本国人私下暗害本国人败露，戒律署（没有就受害人那座城的城主，再没有就首辅）告主谋
	static void SubmitPlotCase(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E || E->Goal != FName(TEXT("PrivatePlot")) || E->Exposures <= 0 || !Ours(E->Leader)) { return; }
		const FPersonHandle Victim = E->Target.AsPerson();
		if (!Ours(Victim) && !(Victim.IsSet() && World.Deceased.Find(Victim))) { return; }
		FDraft D;
		D.Cause = TEXT("PlotCase");
		D.Author = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice"));
		if (!Ours(D.Author)) { D.Author = GovernorOf(World, World.GetCities().GetCityOf(Victim)); }
		if (!Ours(D.Author)) { D.Author = Minister(World, Civ); }
		if (!D.Author.IsSet() || D.Author == E->Leader) { return; }
		D.Subject = E->Leader;
		D.bNoLie = true;
		D.Proposal = EdictProposal(TEXT("Imprison"), E->Leader);
		D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(E->Leader)));
		D.Args.Add(NodeArg(TEXT("Victim"), E->Target));
		if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
	}

	void SecondBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		auto Ours = [&](FPersonHandle H) { const FPerson* X = Alive(World, H); return X && X->Civilization == Civ && H != King ? X : nullptr; };
		switch (Event.Kind)
		{
		case EWorldEventKind::Promoted:   // 晋升之争：同一阶对他较劲最深、过线的那位求优先晋升
		{
			SubmitPromotionDispute(World, P, CivData, Event, Ours);
			break;
		}
		case EWorldEventKind::RivalFound:   // 情敌：有官或有爵的人发现配偶有了第三者，告第三者（拆散）
		{
			SubmitRivalPlea(World, Event, Ours);
			break;
		}
		case EWorldEventKind::ErrandEnded:   // 暗害案：本国人私下暗害本国人败露，戒律署（没有就受害人那座城的城主，再没有就首辅）告主谋
		{
			SubmitPlotCase(World, Civ, Event, Ours);
			break;
		}
		case EWorldEventKind::Captured:   // 喊冤：本国人进了本国的黯影地牢，对他好感过线的配偶、父母、子女递一次（求特赦）
		{
			if (Event.Civ != Civ || Event.OtherCiv != Civ || !Ours(Event.Person)) { break; }
			TArray<FPersonHandle> Kin;
			if (const FPersonHandle S = XWKin::GetSpouse(World, Event.Person); S.IsSet()) { Kin.Add(S); }
			TArray<FNetNode> Nodes;
			XWNetwork::FindSubjectsToward(World, FNetNode::Of(Event.Person), TEXT("Father"), Nodes);
			XWNetwork::FindSubjectsToward(World, FNetNode::Of(Event.Person), TEXT("Mother"), Nodes);
			for (const FNetNode& N : Nodes) { Kin.AddUnique(N.AsPerson()); }
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Event.Person)))
			{
				for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Father")) || T.HasLabel(TEXT("Mother"))) { Kin.AddUnique(T.Target.AsPerson()); } }
			}
			for (FPersonHandle K : Kin)
			{
				if (!Ours(K) || XWNetwork::Get(World, FNetNode::Of(K), TEXT("Affection"), FNetNode::Of(Event.Person)) < P.InnocenceLine) { continue; }
				FDraft D;
				D.Cause = TEXT("InnocencePlea");
				D.Author = K;
				D.Subject = Event.Person;
				D.bNoLie = true;
				D.Proposal = EdictProposal(TEXT("Pardon"), Event.Person);
				D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
				TrySubmit(World, MoveTemp(D));
				break;
			}
			break;
		}
		case EWorldEventKind::CityChangedHands:   // 请封：本国的人攻下一座城（新建的见下），那座城是王领、不是首都，他还封得
		case EWorldEventKind::CityFounded:
		{
			if (Event.Civ != Civ || (Event.Kind == EWorldEventKind::CityChangedHands && Event.Count != 1) || !Ours(Event.Person)) { break; }
			const FCity* City = World.GetCities().Find(Event.City);
			if (!City || City->bIsCapital || XWOffices::GetFiefLord(World, Event.City).IsSet() || !XWOffices::CanEnfeoffTo(World, Event.City, Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("FiefPlea");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Enfeoff"), Event.Person);
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::Chronicle:   // 丧仪：本国重要的人死了（编年史「重要人物死去」），最年长的成年子女（没有就配偶）求赐葬
		{
			if (static_cast<EChronicleKind>(Event.ChronicleKind) != EChronicleKind::NotableDied || Event.Civ != Civ || Event.Person == King) { break; }
			FPersonHandle Author = XWOffices::GetEldestChild(World, Event.Person, Civ);
			if (!Ours(Author)) { Author = XWKin::GetSpouse(World, Event.Person); }
			if (!Ours(Author)) { break; }
			FDraft D;
			D.Cause = TEXT("FuneralPlea");
			D.Author = Author;
			D.Subject = Author;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Funeral"), Event.Person);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		default: break;
		}
	}

	// 请战：本国对它记的怨到线、没在打；本国武官里对它的王恨最深、过线的那位请宣战
	static void SubmitWarPleas(FXWWorld& World, FCivilizationHandle Civ, const FMemorialParams& P, const FCivilization* CivData, const TArray<FCivilizationHandle>& Civs, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		for (FCivilizationHandle K : Civs)
		{
			if (K == Civ || XWRelations::IsAtWar(World.GetEntities(), Civ, K) || XWRelations::GetGrievance(World, Civ, K) < P.WarPleaGrievance) { continue; }
			const FPersonHandle Their = World.GetRulerOf(K);
			FPersonHandle Best;
			float BestHate = P.WarPleaHate;
			for (FPersonHandle H : CivData->People)
			{
				if (!Ours(H)) { continue; }
				TArray<const FOfficeDef*> Offices;
				XWOffices::GetOffices(World, H, Offices);
				if (!Offices.ContainsByPredicate([](const FOfficeDef* O) { return O->Line == EOfficeLine::Military; })) { continue; }
				const float Hate = Their.IsSet() ? XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Their)) : 0.0f;
				if (Hate >= BestHate) { BestHate = Hate; Best = H; }
			}
			if (!Best.IsSet() || HasOpen(World, TEXT("WarPlea"), Best, Best)) { continue; }
			FDraft D;
			D.Cause = TEXT("WarPlea");
			D.Author = Best;
			D.Subject = Best;
			D.bNoLie = true;
			FWarRecord Goal;
			if (!XWPacts::PickGoal(World, Civ, K, { EWarGoalKind::City, EWarGoalKind::Gold, EWarGoalKind::Person, EWarGoalKind::Vassal }, Goal)) { continue; }
			D.Proposal = EdictProposal(TEXT("DeclareWar"), Goal.Person);
			D.Proposal.TargetCiv = K;
			D.Proposal.TargetCity = Goal.City;
			D.Proposal.Amount = Goal.Amount;
			D.Proposal.Ids.Add(FName(GetWarGoalKindId(static_cast<EWarGoalKind>(Goal.Kind))));
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(K)));
			TrySubmit(World, MoveTemp(D));
		}
	}

	// 拟罪：立了戒律署，黯影地牢里关着的本国人；拟的人在乎他拟释放、恨他过线拟处死
	static void SubmitSentenceDrafts(FXWWorld& World, FCivilizationHandle Civ, const FMemorialParams& P, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		if (const FPersonHandle Judge = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice")); XWInstitutions::IsFounded(World, Civ, TEXT("Inst.Justice")) && Ours(Judge))
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			for (FCityHandle CH : Cities)
			{
				TArray<FPersonHandle> Held;
				XWCaptives::GetCaptivesIn(World, CH, Held);
				for (FPersonHandle H : Held)
				{
					if (!Ours(H) || H == Judge || HasOpen(World, TEXT("SentenceDraft"), Judge, H)) { continue; }
					FName Sentence;
					if (XWNetwork::Cares(World, Judge, H, P.DraftCareLine)) { Sentence = TEXT("Release"); }
					else if (XWNetwork::Get(World, FNetNode::Of(Judge), TEXT("Hatred"), FNetNode::Of(H)) >= P.DraftHateLine) { Sentence = TEXT("Execute"); }
					if (Sentence.IsNone()) { continue; }
					FDraft D;
					D.Cause = TEXT("SentenceDraft");
					D.Author = Judge;
					D.Subject = H;
					D.bNoLie = true;
					D.Proposal = EdictProposal(Sentence, H);
					D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(H)));
					TrySubmit(World, MoveTemp(D));
				}
			}
		}
	}

	// 来使求见：别国派驻在本国的驻使，那国对本国的态度比去年变了过线
	static void SubmitEnvoyAudiences(FXWWorld& World, FCivilizationHandle Civ, const FMemorialParams& P)
	{
		TArray<FNetNode> Envoys;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), TEXT("Envoy"), Envoys);
		for (const FNetNode& N : Envoys)
		{
			const FPerson* E = Alive(World, N.AsPerson());
			if (!E || !E->Civilization.IsSet() || E->Civilization == Civ) { continue; }
			const FCivilizationHandle K = E->Civilization;
			const float Opinion = XWDiplomacy::GetOpinion(World, K, Civ);
			const float* Last = World.Memorials.EnvoyOpinion.Find(K);
			if (Last && FMath::Abs(Opinion - *Last) >= P.EnvoyShift && !HasOpen(World, TEXT("EnvoyAudience"), N.AsPerson(), N.AsPerson()))
			{
				FDraft D;
				D.Cause = TEXT("EnvoyAudience");
				D.Author = N.AsPerson();
				D.Subject = N.AsPerson();
				D.bNoLie = true;
				D.bDirect = true;
				D.Proposal.TargetCiv = K;   // 案的主题：那一国（不带提议）
				D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(K)));
				TrySubmit(World, MoveTemp(D));
			}
			World.Memorials.EnvoyOpinion.Add(K, Opinion);
		}
	}

	// 外神教门滋事、动乱：按城判，比去年
	/** 赈灾押运的人：本国承办人候选的第一位（城主是王本人时用） */
	static FPersonHandle FirstReliefCarrier(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FEdictDef* Relief = XWEdicts::Find(TEXT("Relief"));
		if (!Relief) { return FPersonHandle(); }
		TArray<XWEdicts::FEdictCandidate> Cands;
		XWEdicts::GetCandidates(World, Civ, *Relief, Cands);
		return Cands.Num() > 0 ? Cands[0].Person : FPersonHandle();
	}

	static void SubmitCityUnrest(FXWWorld& World, FCivilizationHandle Civ, const FMemorialParams& P, const FCivilization* CivData, TFunctionRef<const FPerson*(FPersonHandle)> Ours)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { continue; }
			FPersonHandle Gov = GovernorOf(World, CH);
			if (!Ours(Gov)) { Gov = FPersonHandle(); }
			int32 Believers = 0, Other = 0;
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* X = Alive(World, H);
				if (!X || !X->MainGod.IsSet()) { continue; }
				++Believers;
				if (X->MainGod != CivData->PrimaryGod) { ++Other; }
			}
			const uint8 Share = City->GetPopulation() > 0 ? static_cast<uint8>(FMath::RoundToInt(100.0f * Other / City->GetPopulation())) : 0;
			FCityYearSnapshot& Snap = World.Memorials.LastYear.FindOrAdd(CH);
			FPersonHandle CultAuthor = Gov.IsSet() ? Gov : HeadOr(World, Civ, TEXT("Inst.ForeignFaith"));
			if (!CultAuthor.IsSet() && World.IsPlayerControlled(Civ)) { CultAuthor = World.GetRulerOf(Civ); }   // 没有城主（王兼城主）也没人主事：直接到王这里
			if (Share >= FMath::RoundToInt(100.0f * P.CultShare) && Snap.CultPct < FMath::RoundToInt(100.0f * P.CultShare) && CultAuthor.IsSet())
			{
				FDraft D;
				D.Cause = TEXT("CultUnrest");
				D.Author = CultAuthor;
				D.Subject = CultAuthor;
				D.bDirect = CultAuthor == World.GetRulerOf(Civ);   // 直接到王这里的不经人递
				D.bNoLie = true;
				D.Proposal.TargetCity = CH;   // 案的主题：这座城（不带提议）
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(NumArg(TEXT("Share"), static_cast<float>(Share)));
				TrySubmit(World, MoveTemp(D));
			}
			Snap.CultPct = Share;

			// 动乱（突发）：民心档掉到骚动或疯乱、去年还不是；城主请赈灾（他押运，数额照人口）
			const uint8 Level = static_cast<uint8>(XWSerenity::ComputeCityMorale(CH, World).Level);
			FPersonHandle UnrestAuthor = Gov.IsSet() ? Gov : Minister(World, Civ);
			if (!UnrestAuthor.IsSet() && World.IsPlayerControlled(Civ)) { UnrestAuthor = World.GetRulerOf(Civ); }   // 没有城主（王兼城主）也没有首辅：直接到王这里
			if (Level >= static_cast<uint8>(ESerenityLevel::Turmoil) && Snap.Morale < static_cast<uint8>(ESerenityLevel::Turmoil) && UnrestAuthor.IsSet())
			{
				FDraft D;
				D.Cause = TEXT("Unrest");
				D.Author = UnrestAuthor;
				D.Subject = UnrestAuthor;
				D.bNoLie = true;
				D.bDirect = UnrestAuthor == World.GetRulerOf(Civ);   // 直接到王这里的不经人递，押运的人另挑
				D.Proposal = EdictProposal(TEXT("Relief"), FPersonHandle());
				D.Proposal.TargetCity = CH;
				D.Proposal.Actor = D.bDirect ? FirstReliefCarrier(World, Civ) : UnrestAuthor;
				D.Proposal.Amount = FMath::RoundToFloat(City->GetPopulation() * P.UnrestReliefPerPop);
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(RawArg(TEXT("Morale"), GetSerenityLevelName(static_cast<ESerenityLevel>(Level))));
				TrySubmit(World, MoveTemp(D));
			}
		}
	}

	/** 年头：请战、国库告急、拟罪、来使求见、替子孙求路、外神教门滋事、机构揽权、动乱、爱慕者陈情 */
	void SecondBatchYear(FXWWorld& World, FCivilizationHandle Civ)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		auto Ours = [&](FPersonHandle H) { const FPerson* X = Alive(World, H); return X && X->Civilization == Civ && H != King ? X : nullptr; };
		const int32 Now = World.GetCurrentTurn();
		const int32 TurnsPerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		// 请战：本国对它记的怨到线、没在打；本国武官里对它的王恨最深、过线的那位请宣战
		SubmitWarPleas(World, Civ, P, CivData, Civs, Ours);

		// 国库告急：国库的金币不够下一年的官俸
		{
			float Payroll = 0.0f;
			for (FPersonHandle H : CivData->People) { if (Ours(H)) { Payroll += XWRevenue::GetSalary(World, H); } }
			Payroll *= TurnsPerYear * P.TreasuryLowYears;
			const FPersonHandle Author = HeadOr(World, Civ, TEXT("Inst.Treasury"));
			if (Payroll > 0.0f && Author.IsSet() && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < Payroll && !HasOpen(World, TEXT("TreasuryLow"), Author, Author))
			{
				FDraft D;
				D.Cause = TEXT("TreasuryLow");
				D.Author = Author;
				D.Subject = Author;
				D.bNoLie = true;
				D.Args.Add(NumArg(TEXT("Gold"), FMath::RoundToFloat(Payroll)));
				TrySubmit(World, MoveTemp(D));
			}
		}

		// 拟罪：立了戒律署，黯影地牢里关着的本国人（年头判）；拟的人在乎他拟释放、恨他过线拟处死，都不是不递
		SubmitSentenceDrafts(World, Civ, P, Ours);

		// 来使求见：别国派驻在本国的驻使，那国对本国的态度比去年变了过线
		SubmitEnvoyAudiences(World, Civ, P);

		// 替子孙求路：年纪到线的封君，爵还不世袭、有成年子女，求准世袭
		for (FPersonHandle H : CivData->People)
		{
			const FPerson* X = Ours(H);
			if (!X || X->Age < P.HeirPleaAge || XWOffices::GetTitleRank(World, H) <= 0 || XWOffices::IsHereditary(World, H) || !XWOffices::GetEldestChild(World, H, Civ).IsSet() || HasOpen(World, TEXT("HeirPlea"), H, H)) { continue; }
			FDraft D;
			D.Cause = TEXT("HeirPlea");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("GrantHereditary"), H);
			TrySubmit(World, MoveTemp(D));
		}

		// 外神教门滋事（并进了信仰动荡）、动乱：按城判，比去年（年终奏报存的去年）
		SubmitCityUnrest(World, Civ, P, CivData, Ours);

		// 机构揽权：立了的机构有主事的每年权势 +1（交办那一笔在处理案时加）；过线递一次、清零重攒
		for (const FInstitutionDef& I : XWInstitutions::GetAll())
		{
			if (!XWInstitutions::IsFounded(World, Civ, I.Id)) { continue; }
			const int32 Org = XWInstitutions::GetOrganization(World, Civ, I.Id);
			if (Org == INDEX_NONE) { continue; }
			const FNetNode OrgNode = FNetNode::OfOrganization(Org);
			if (XWOffices::GetHead(World, Civ, I.Id).IsSet()) { XWNetwork::AddCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"), 1); }
			const int32 Sway = XWNetwork::GetCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"));
			if (Sway < P.SwayLine) { continue; }
			FPersonHandle Author = I.Id == FName(TEXT("Inst.Audit")) ? Minister(World, Civ) : HeadOr(World, Civ, TEXT("Inst.Audit"));
			auto InThis = [&](FPersonHandle H) { const FOfficeDef* O = XWOffices::GetOffice(World, H); return O && O->Institution == I.Id; };   // 机构自己的人不进言自己的机构
			if (Author.IsSet() && InThis(Author))
			{
				Author = FPersonHandle();
				for (FPersonHandle H : CivData->People) { if (H != King && Alive(World, H) && XWOffices::IsHighOfficial(World, H) && !InThis(H)) { Author = H; break; } }
			}
			if (!Ours(Author)) { continue; }
			FDraft D;
			D.Cause = TEXT("InstitutionSway");
			D.Author = Author;
			D.Subject = Author;
			D.bNoLie = true;
			D.Proposal.Id = I.Id;   // 案的主题：这个机构（不带提议）
			D.Args.Add(RawArg(TEXT("Institution"), I.DisplayName));
			if (TrySubmitId(World, MoveTemp(D)) != INDEX_NONE) { XWNetwork::AddCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"), -Sway); }
		}

		// 爱慕者陈情：满 18 岁的本国人对主角的爱慕过线，每人隔几年至多一次（记在他对主角的计数「上次陈情」）
		const FPersonHandle Hero = World.GetProtagonist();
		for (FPersonHandle H : CivData->People)
		{
			const FPerson* X = Alive(World, H);
			if (!X || H == Hero || X->Civilization != Civ || !XWLifeStage::IsRomanceAge(*X) || !Hero.IsSet()) { continue; }
			if (XWNetwork::Get(World, FNetNode::Of(H), TEXT("Love"), FNetNode::Of(Hero)) < P.AdmirerLine) { continue; }
			const int32 Last = XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(Hero), TEXT("AdmirerPlea"));
			if (Last > 0 && Now - Last < P.AdmirerYears * TurnsPerYear) { continue; }
			FDraft D;
			D.Cause = TEXT("AdmirerPlea");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			if (TrySubmitId(World, MoveTemp(D)) != INDEX_NONE) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Hero), TEXT("AdmirerPlea"), Now - Last); }
		}
	}
}
} // namespace XWMemorials
