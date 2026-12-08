// Copyright Epic Games, Inc. All Rights Reserved.

// 呈报：听世界事件递的奏章、失望、外交来书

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
	/** 差事禀报：敕令派的（王下的令）才报 */
	static void ErrandReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E || E->Issuer != FNetNode::Of(King) || E->Kind.ToString().StartsWith(TEXT("TileWork")) || !PersonOfCiv(E->Leader)) { return; }
		// 「在路上」（Travel）只是走过去那一段的账：到了地方开正式那一桩、召回进了城就收尾，不算交差、不报进展；
		// 半路没走成才报，差事名写去做什么（建改良、探查、探索神迹、回城），不写「途中」
		const bool bTravel = E->Kind == FName(TEXT("Travel"));
		if (bTravel && (Event.Kind == EWorldEventKind::ErrandAdvanced || Event.Amount >= 0.0f)) { return; }
		FDraft D;
		D.Ref = Event.Count;
		D.Author = E->Leader;
		D.Subject = E->Leader;
		D.Args.Add(RawArg(TEXT("Errand"), bTravel && !E->Goal.IsNone()
			? XWText::Str(*(TEXT("Enum.EPersonJobKind.") + E->Goal.ToString()))
			: XWData::Text(TEXT("ErrandKinds"), E->Kind.ToString(), TEXT("Name"))));
		if (Event.Kind == EWorldEventKind::ErrandAdvanced) { D.Cause = TEXT("ErrandProgress"); D.Amount = E->Progress; }
		else if (Event.Amount >= 0.0f) { D.Cause = TEXT("ErrandDone"); D.Amount = Event.Amount + 1.0f; }
		else { D.Cause = E->Exposures > 0 ? FName(TEXT("ErrandExposed")) : FName(TEXT("ErrandFailed")); D.Amount = static_cast<float>(E->Exposures); }
		TrySubmit(World, MoveTemp(D));
	}

	/** 年账：城主报这座城今年该交、交了多少；贪了的一定瞒（报的「该交」就是交了的数），只截留的按瞒意 */
	static void TaxReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ || !PersonOfCiv(Event.Person) || Event.Person == King) { return; }
		const FCityRevenue* R = XWRevenue::Find(World, Event.City);
		if (!R) { return; }
		FDraft D;
		D.Cause = TEXT("TaxReport");
		D.Author = Event.Person;
		D.Subject = Event.Person;
		D.Amount = R->Due.Get(EYieldType::Gold);
		const float Graft = R->Graft.Get(EYieldType::Gold);
		if (Graft > 0.01f) { D.bForceLie = true; D.Stated = R->Paid.Get(EYieldType::Gold); D.Hidden = Graft; }
		else if (R->Withheld.Get(EYieldType::Gold) <= 0.01f) { D.bNoLie = true; }
		D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
		D.Args.Add(NumArg(TEXT("Paid"), R->Paid.Get(EYieldType::Gold)));
		TrySubmit(World, MoveTemp(D));
	}

	/** 营建献策：新城有了城主、规划排空时，城主按自己的估分排一份 */
	static void BuildPlanReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		const FCity* City = World.GetCities().Find(Event.City);
		if (!City || City->Civilization != Civ || City->bIsCapital) { return; }
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
		if (!PersonOfCiv(Governor) || Governor == King) { return; }
		FCityPlan Plan;
		XWCityPlans::Suggest(World, Event.City, Plan.Items);
		if (Plan.Items.Num() == 0) { return; }
		FString List;
		for (const FCityPlanItem& I : Plan.Items) { if (!List.IsEmpty()) { List += XWText::Str(TEXT("Memo.BuildPlan.Join")); } List += XWCityPlans::Describe(I); }
		FDraft D;
		D.Cause = TEXT("BuildPlan");
		D.Author = Governor;
		D.Subject = Governor;
		D.Amount = static_cast<float>(Plan.Items.Num());
		D.bNoLie = true;
		D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
		D.Args.Add(RawArg(TEXT("Plan"), List));
		D.Proposal = EdictProposal(TEXT("AdoptPlan"), FPersonHandle());
		D.Proposal.TargetCity = Event.City;
		if (HasOpen(World, D.Cause, D.Author, D.Subject)) { return; }
		XWCityPlans::SetProposed(World, Event.City, Plan);
		TrySubmit(World, MoveTemp(D));
	}

	/** 求情：要被献上的本国人自己递；准了不献，驳了照献（不再求情） */
	static void SacrificePleaReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { return; }
		FDraft D;
		D.Cause = TEXT("SacrificePlea");
		D.Author = Event.Person;
		D.Subject = Event.Person;
		D.bNoLie = true;
		D.Amount = 100.0f;
		D.Args.Add(RawArg(TEXT("God"), World.GetGods().Find(Event.God) ? World.GetGods().Find(Event.God)->Name : FString()));
		D.OnReject.Verb = ECommandVerb::Sacrifice;
		D.OnReject.Target = Event.Person;
		D.OnReject.Id = Event.Id;
		D.OnReject.bFlag = true;
		if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { Submit(World, D); }
	}

	/** 派系联名上书：头领递，提议就是要求（撤国策 / 立储 / 罢官），急；犹格之国两派互斗时被罢的头领反诉 */
	static void FactionPetitionReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { return; }
		FDraft D;
		D.Cause = TEXT("FactionPetition");
		D.Author = Event.Person;
		D.Subject = Event.Person;
		D.Amount = 100.0f;
		D.Proposal.Verb = Event.Id.IsNone() ? ECommandVerb::NameHeir : Event.Id == TEXT("Dismiss") ? ECommandVerb::IssueEdict : ECommandVerb::RevokePolicy;
		D.Proposal.Id = Event.Id == TEXT("Dismiss") ? FName(TEXT("Demote")) : Event.Id;   // 罢官走敕令「降职」
		D.Proposal.Target = Event.Other;
		D.Proposal.Slot = Event.Count;   // 派系组织 Id：批完告诉派系
		if (const FPolicyDef* Def = XWPolicies::Find(Event.Id)) { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Revoke"), TEXT("Policy"), FText::FromString(Def->DisplayName)))); }
		else if (Event.Id == TEXT("Dismiss")) { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Dismiss"), TEXT("Who"), FText::FromString(Alive(World, Event.Other) ? Alive(World, Event.Other)->Name : FString())))); }
		else { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Heir"), TEXT("Who"), FText::FromString(Alive(World, Event.Other) ? Alive(World, Event.Other)->Name : FString())))); }
		if (Submit(World, D) == INDEX_NONE) { XWFactions::OnPetitionAnswered(World, Event.Count, false); }   // 递不上去（被压下也算递了）：当作驳
		// 两派互斗（犹格之国）：要罢的是别的朋党的头领，他反诉罢对方头领，进同一卷（主题是上书的那一党）
		if (Event.Id == TEXT("Dismiss") && Civ == XWYogStart::FindYogCivilization(World) && PersonOfCiv(Event.Other) && Event.Other != King)
		{
			const int32 OtherOrg = XWFactions::FindFactionOf(World, Event.Other);
			if (OtherOrg != INDEX_NONE && OtherOrg != Event.Count && XWFactions::GetHead(World, OtherOrg) == Event.Other)
			{
				FDraft F;
				F.Cause = TEXT("FactionFeud");
				F.Author = Event.Other;
				F.Subject = Event.Person;
				F.bNoLie = true;
				F.Proposal = EdictProposal(TEXT("Demote"), Event.Person);
				F.Proposal.Slot = Event.Count;
				F.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
				TrySubmit(World, MoveTemp(F));
			}
		}
	}

	/** 谢恩：受了赏、恩宠、任命的人；见王赏好话的，本国的官员都看在眼里 */
	static void ThanksReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ) { return; }
		FPersonHandle Who = Event.Person;
		if (Event.Kind == EWorldEventKind::EdictDone)
		{
			static const TSet<FName> Grace = { TEXT("Reward"), TEXT("GrantAppeasement"), TEXT("Favor"), TEXT("GiftLuxury") };
			if (Event.Id == TEXT("Appoint")) { Who = Event.Other; }
			else if (!Grace.Contains(Event.Id)) { return; }
			// 见王赏好话：表递上来后几回合内赏了递表的人，本国的官员都看在眼里
			if (Event.Id == TEXT("Reward"))
			{
				const int32 Since = World.GetCurrentTurn() - Params().FlatteryTurns;
				const bool bFlattered = World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Form == EMemorialForm::Memo && M.Author == Event.Person && M.Turn >= Since; });
				if (bFlattered)
				{
					const int32 Year = FMath::Max(1, World.AgingParams.TurnsPerYear);
					for (FPersonHandle H : World.GetEntities().FindCivilization(Civ)->People)
					{
						const FOfficeDef* O = H != King && Alive(World, H) ? XWOffices::GetOffice(World, H) : nullptr;
						if (O && XWOffices::IsKingLevel(*O)) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("FlatteryPaid"), 1, Year); }
					}
				}
			}
		}
		if (!PersonOfCiv(Who) || Who == King) { return; }
		FDraft D;
		D.Cause = TEXT("Thanks");
		D.Author = Who;
		TrySubmit(World, MoveTemp(D));
	}

	/** 编年史里的大事：丢城、城倒戈、被宣战、守住城；天灾走 OnDisaster */
	static void ChronicleReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		const EChronicleKind K = static_cast<EChronicleKind>(Event.ChronicleKind);
		if (K == EChronicleKind::Disaster) { if (Event.Civ == Civ) { OnDisaster(World, Civ, Event); } return; }   // 天灾
		FDraft D;
		if (K == EChronicleKind::CityCaptured && Event.OtherCiv == Civ) { D.Cause = TEXT("CityLost"); }
		else if (K == EChronicleKind::CityDefected && Event.OtherCiv == Civ) { D.Cause = TEXT("CityDefected"); }
		else if (K == EChronicleKind::WarDeclared && Event.OtherCiv == Civ) { D.Cause = TEXT("WarDeclared"); }
		else if (K == EChronicleKind::CityHeld && Event.Civ == Civ) { D.Cause = TEXT("CityHeld"); D.Author = GovernorOf(World, Event.City); }
		else { return; }
		if (!D.Author.IsSet()) { D.Author = Minister(World, Civ); }
		D.Amount = 1.0f;
		if (Event.City.IsSet()) { D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City))); }
		if (Event.Civ.IsSet()) { D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Event.Kind == EWorldEventKind::Chronicle && D.Cause == TEXT("CityHeld") ? Event.OtherCiv : Event.Civ))); }
		TrySubmit(World, MoveTemp(D));
	}

	/** 谋划结束：首辅禀报 */
	static void SchemeEndedReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ) { return; }
		FDraft D;
		D.Cause = TEXT("SchemeEnded");
		D.Author = Minister(World, Civ);
		D.Amount = Event.Amount;
		D.Args.Add(RawArg(TEXT("Goal"), XWData::Text(TEXT("SchemeGoals"), Event.Id.ToString(), TEXT("Name"))));
		TrySubmit(World, MoveTemp(D));
	}

	/** 请示少交：城库连着几回合是负的，城主请降一档 */
	static void RemissionReport(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, const FWorldEvent& Event, const TFunctionRef<bool(FPersonHandle)>& PersonOfCiv)
	{
		if (Event.Civ != Civ || !PersonOfCiv(Event.Person) || Event.Person == King) { return; }
		FDraft D;
		D.Cause = TEXT("RemissionRequest");
		D.Author = Event.Person;
		D.Subject = Event.Person;
		D.Amount = -XWHoldings::Get(World, FHolder::OfCity(Event.City), EYieldType::Gold);
		D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
		D.Proposal = EdictProposal(TEXT("Remission"), FPersonHandle());
		D.Proposal.TargetCity = Event.City;
		if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
	}

	/** 外交来书的那几封：别国撤回或过期了，信也作废（还没批的奏章记过期） */
	static void ExpireStaleLetters(FXWWorld& World, const TSet<FString>& Live)
	{
	for (auto It = World.Memorials.Letters.CreateIterator(); It; ++It)
	{
		if (Live.Contains(*It)) { continue; }
		if (It->StartsWith(TEXT("Marriage:")))   // 求和亲过期：信作废
		{
			for (FMemorial& M : World.Memorials.List)
			{
				if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == FName(TEXT("MarriagePlea")) && *It == FString::Printf(TEXT("Marriage:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation))
				{
					M.Status = EMemorialStatus::Expired;
				}
			}
			It.RemoveCurrent();
			continue;
		}
		if (It->StartsWith(TEXT("AllyCall")) || It->StartsWith(TEXT("Alliance:")))
		{
			const bool bAlliance = It->StartsWith(TEXT("Alliance:"));
			for (FMemorial& M : World.Memorials.List)
			{
				if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == FName(bAlliance ? TEXT("ForeignAlliance") : TEXT("AllyCall"))
					&& *It == (bAlliance ? FString::Printf(TEXT("Alliance:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation) : FString::Printf(TEXT("AllyCall:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation)))
				{
					M.Status = EMemorialStatus::Expired;
				}
			}
			It.RemoveCurrent();
			continue;
		}
		const bool bDeal = It->StartsWith(TEXT("Deal"));
		for (FMemorial& M : World.Memorials.List)
		{
			if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == (bDeal ? FName(TEXT("ForeignDeal")) : FName(TEXT("ForeignPeace"))) && *It == FString::Printf(TEXT("%s:%d.%d"), bDeal ? TEXT("Deal") : TEXT("Peace"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation))
			{
				M.Status = EMemorialStatus::Expired;
			}
		}
		It.RemoveCurrent();
	}
	}

	// --- 听世界事件 -----------------------------------------------------------------

	void OnEventFor(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		auto PersonOfCiv = [&](FPersonHandle H) { const FPerson* P = Alive(World, H); return P && P->Civilization == Civ; };
		auto CityOfCiv = [&](FCityHandle C) { const FCity* City = World.GetCities().Find(C); return City && City->Civilization == Civ; };
		FirstBatchOnEvent(World, Civ, Event);
		SecondBatchOnEvent(World, Civ, Event);

		switch (Event.Kind)
		{
		case EWorldEventKind::ErrandAdvanced:
		case EWorldEventKind::ErrandEnded:   // 差事禀报：敕令派的（王下的令）才报
		{
			ErrandReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::SchemeEnded:
		{
			SchemeEndedReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::CityAttacked:   // 边警：本国的城挨打
		{
			if (!CityOfCiv(Event.City)) { break; }
			FDraft D;
			D.Cause = TEXT("CityAttacked");
			D.Author = GovernorOf(World, Event.City);
			D.Subject = D.Author;
			D.Amount = 1.0f;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::TaxYear:   // 年账：城主报这座城今年该交、交了多少；贪了的一定瞒（报的「该交」就是交了的数），只截留的按瞒意
		{
			TaxReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::CityPlanEmptied:   // 营建献策：新城有了城主、规划排空时，城主按自己的估分排一份
		{
			BuildPlanReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::RemissionRequested:   // 请示少交：城库连着几回合是负的，城主请降一档
		{
			RemissionReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::SacrificePlea:   // 求情：要被献上的本国人自己递；准了不献，驳了照献（不再求情）
		{
			SacrificePleaReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::FactionPetition:   // 派系联名上书：头领递，提议就是要求（撤国策 / 立储），急
		{
			FactionPetitionReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::GodGazed:   // 异象：本国的人被神注视
		{
			if (!PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			FDraft D;
			D.Cause = TEXT("Omen");
			D.Author = Event.Person;
			D.Args.Add(NodeArg(TEXT("God"), FNetNode::Of(Event.God)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::Promoted:
		{
			if (!PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			FDraft D;
			D.Cause = TEXT("Promoted");
			D.Author = Event.Person;
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::EdictDone:
			if (Event.Id == TEXT("Inspect") && Event.Civ == Civ) { Inspect(World, Event.Civ, Event.City, Event.Person); }   // 巡查办成
			if (Event.Id == TEXT("Inspect")) { break; }
			if (Event.Id == TEXT("InspectCase") && Event.Civ == Civ) { InspectCase(World, Event.Civ, FMath::RoundToInt(Event.Amount), Event.Person); }   // 巡察一事（Amount = 案号）
			if (Event.Id == TEXT("InspectCase")) { break; }
			[[fallthrough]];   // 往下：谢恩
		case EWorldEventKind::GovernorAppointed:   // 谢恩：受了赏、恩宠、任命的人
		{
			ThanksReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		case EWorldEventKind::Chronicle:
		{
			ChronicleReport(World, Civ, King, Event, PersonOfCiv);
			break;
		}
		default: break;
		}
	}

	/** 失望：留中太久、过期 */
	void Disappoint(FXWWorld& World, const FMemorial& M, float Affection, float Respect, FName Reason)
	{
		const FPersonHandle King = World.GetRulerOf(M.Civ);
		if (!Alive(World, M.Author) || !King.IsSet()) { return; }
		if (Affection != 0.0f) { XWNetwork::Add(World, FNetNode::Of(M.Author), TEXT("Affection"), FNetNode::Of(King), -Affection, Reason); }
		if (Respect != 0.0f) { XWNetwork::Add(World, FNetNode::Of(M.Author), TEXT("Respect"), FNetNode::Of(King), -Respect, Reason); }
	}

	/** 外交来书：别国提交易、提议和 → 首辅递请示（准 = 答应） */
	void CollectLetters(FXWWorld& World, FCivilizationHandle Civ)
	{
		TSet<FString> Live;
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Other : Civs)
		{
			const FCivilization* O = World.GetEntities().FindCivilization(Other);
			if (!O || Other == Civ) { continue; }
			for (int32 Kind = 0; Kind < 2; ++Kind)
			{
				const bool bDeal = Kind == 0;
				const FDiplomaticTie* Tie = bDeal ? nullptr : O->Relations.Find(Civ);
				FDealOffer Offer;   // 交易提议是文书
				if (bDeal ? !XWDiplomacy::FindDealOffer(World, Other, Civ, Offer) : !(Tie && Tie->PeaceOfferTurn != INDEX_NONE)) { continue; }
				const FString Key = FString::Printf(TEXT("%s:%d.%d"), bDeal ? TEXT("Deal") : TEXT("Peace"), Other.Index, Other.Generation);
				Live.Add(Key);
				if (World.Memorials.Letters.Contains(Key)) { continue; }
				FMemorialProposal Yes, No;
				Yes.TargetCiv = No.TargetCiv = Other;
				if (bDeal) { Yes.Verb = No.Verb = ECommandVerb::AnswerDeal; Yes.bFlag = true; No.bFlag = false; }
				else { Yes.Verb = ECommandVerb::AcceptPeace; No.Verb = ECommandVerb::RejectPeace; }
				FDraft D;
				D.Cause = bDeal ? FName(TEXT("ForeignDeal")) : FName(TEXT("ForeignPeace"));
				ForeignCourier(World, Civ, D);
				D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
				D.Proposal = Yes;
				D.OnReject = No;
				if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
			}
		}
		// 别国来请结盟：首辅递请示，准 = 下敕令「结盟」（对方先请的照答应），驳 = 不理
		for (FCivilizationHandle Other : Civs)
		{
			if (Other == Civ || XWNetwork::GetCount(World, FNetNode::Of(Other), FNetNode::Of(Civ), TEXT("PactAllianceOffer")) <= World.GetCurrentTurn() || XWPacts::AreAllies(World, Civ, Other)) { continue; }
			const FString Key = FString::Printf(TEXT("Alliance:%d.%d"), Other.Index, Other.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("ForeignAlliance");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
			D.Proposal = EdictProposal(TEXT("Alliance"), FPersonHandle());
			D.Proposal.TargetCiv = Other;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 别国来求和亲（突发）：首辅递请示，准 = 许和亲（照对方提的人），驳 = 回绝（那国对本国态度 −）
		for (FCivilizationHandle Other : Civs)
		{
			if (Other == Civ || XWNetwork::GetCount(World, FNetNode::Of(Other), FNetNode::Of(Civ), TEXT("PactMarriageOffer")) <= World.GetCurrentTurn()) { continue; }
			const FString Key = FString::Printf(TEXT("Marriage:%d.%d"), Other.Index, Other.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("MarriagePlea");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
			D.Proposal = EdictProposal(TEXT("AcceptMarriage"), FPersonHandle());
			D.Proposal.TargetCiv = Other;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 盟友被宣战、召集我们出兵：首辅递请示，准 = 出兵援盟，驳 = 不去（背盟）
		for (const FAllyCall& Call : World.Pacts.Calls)
		{
			if (Call.Called != Civ) { continue; }
			const FString Key = FString::Printf(TEXT("AllyCall:%d.%d"), Call.Enemy.Index, Call.Enemy.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("AllyCall");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Call.Ally)));
			D.Args.Add(NodeArg(TEXT("Enemy"), FNetNode::Of(Call.Enemy)));
			D.Proposal = EdictProposal(TEXT("AidAlly"), FPersonHandle());
			D.Proposal.TargetCiv = Call.Enemy;
			D.OnReject = EdictProposal(TEXT("RefuseAlly"), FPersonHandle());
			D.OnReject.TargetCiv = Call.Enemy;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 别国撤回或过期了：信也作废
		ExpireStaleLetters(World, Live);
	}
}
} // namespace XWMemorials
