// Copyright Epic Games, Inc. All Rights Reserved.

// 派系（第一版落地 L3d-5；规则见 Factions.h）

#include "World/Factions.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/Personality.h"
#include "World/Authority.h"
#include "World/Entry.h"
#include "World/Kin.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWFactions
{
namespace
{
	const FName FactionKind(TEXT("Faction"));
	const FName MemberKind(TEXT("FactionMember"));
	const FName HeadKind(TEXT("FactionHead"));
	const FName OrganOfKind(TEXT("OrganOf"));
	const FName DiscontentKind(TEXT("Discontent"));

	const FFactionParams& Params() { return XWParams::Get<FFactionParams>(); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	FFactionState* FindMutable(FXWWorld& World, int32 Org) { return World.Factions.List.FindByPredicate([Org](const FFactionState& S) { return S.Org == Org; }); }

	/** 他管的城的人口（不管城 = 0） */
	int32 GovernedPopulation(const FXWWorld& World, FPersonHandle H)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		int32 N = 0;
		for (FCityHandle C : Cities)
		{
			const FCity* City = World.GetCities().Find(C);
			if (City && XWGovernor::GetGovernor(World, *City) == H) { N += City->GetPopulation(); }
		}
		return N;
	}

	/** 不满的人：恨王或不肯听；怕王怕到胆量以上的不入 */
	bool IsDiscontented(const FXWWorld& World, FPersonHandle H, FCivilizationHandle Civ, FPersonHandle King, float HateLine)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return false; }
		const FFactionParams& Pa = Params();
		const FKingRegard R = XWAuthority::GetRegard(World, H, King);
		const float Courage = Pa.CourageBase * (2.0f - XWPersonality::GetTrait(P->Personality, ETendency::Deference));
		if (R.Dread >= Courage) { return false; }
		return R.Hate >= HateLine || XWAuthority::GetWill(World, H, Civ) < Pa.WillLine;
	}

	void Note(FXWWorld& World, EWorldEventKind Kind, const FFactionState& S, FPersonHandle Person, FName Id = NAME_None, FPersonHandle Other = FPersonHandle(), float Amount = 0.0f)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Civ = S.Civ;
		E.Count = S.Org;
		E.Person = Person;
		E.Id = Id;
		E.Other = Other;
		E.Amount = Amount;
		XWEvents::Note(World, MoveTemp(E));
	}

	void End(FXWWorld& World, int32 Org, bool bGranted)
	{
		const int32 I = World.Factions.List.IndexOfByPredicate([Org](const FFactionState& S) { return S.Org == Org; });
		if (I == INDEX_NONE) { return; }
		const FFactionState S = World.Factions.List[I];
		World.Factions.List.RemoveAt(I);
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(Org))) { O->bEnded = true; }
		TArray<FPersonHandle> Members;
		TArray<FNetNode> Nodes;
		XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Org), MemberKind, Nodes);
		for (const FNetNode& N : Nodes)
		{
			XWNetwork::SetLabel(World, N, MemberKind, FNetNode::OfOrganization(Org), false, TEXT("FactionEnded"));
			XWNetwork::SetLabel(World, N, HeadKind, FNetNode::OfOrganization(Org), false, TEXT("FactionEnded"));
		}
		Note(World, EWorldEventKind::FactionEnded, S, FPersonHandle(), NAME_None, FPersonHandle(), bGranted ? 1.0f : 0.0f);
	}

	/** 求宽要撤哪条：立满年限的国策里最后立的（方针不算）；没有返回 NAME_None（改成拥立） */
	FName PickRevoke(const FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<const FPolicyDef*> Enacted;
		XWPolicies::GetEnacted(World, Civ, Enacted);
		for (int32 I = Enacted.Num() - 1; I >= 0; --I)
		{
			if (XWPolicies::CanRevoke(World, Civ, Enacted[I]->Id) == EPolicyResult::Ok) { return Enacted[I]->Id; }
		}
		return NAME_None;
	}

	/** 罢官要罢谁（2.0 落地 B7-8，汇总第 32 条）：头领最恨的、本国有官或管城、不在本党的人；没有返回空 */
	FPersonHandle PickDismiss(const FXWWorld& World, const FFactionState& S, FPersonHandle Head)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(S.Civ);
		const FPersonHandle King = World.GetRulerOf(S.Civ);
		FPersonHandle Best;
		float BestHate = 0.0f;
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			if (H == Head || H == King || FindFactionOf(World, H) == S.Org || !World.GetEntities().FindPerson(H) || !(XWOffices::GetOffice(World, H) || GovernedPopulation(World, H) > 0)) { continue; }
			const float Hate = XWNetwork::Get(World, FNetNode::Of(Head), TEXT("Hatred"), FNetNode::Of(H)) + XWNetwork::Get(World, FNetNode::Of(Head), TEXT("Dislike"), FNetNode::Of(H));
			if (Hate > BestHate) { Best = H; BestHate = Hate; }
		}
		return Best;
	}

	/** 和核心有没有朋党的纽带：师门（谁拜谁都算）、同乡、姻亲（配偶，或配偶的亲人）、同期 */
	bool Bonded(const FXWWorld& World, FPersonHandle H, FPersonHandle Core)
	{
		if (XWEntry::GetMentor(World, H) == Core || XWEntry::GetMentor(World, Core) == H) { return true; }
		if (XWEntry::AreTownsfolk(World, H, Core) || XWEntry::AreCohort(World, H, Core)) { return true; }
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Core);
		return Spouse == H || (Spouse.IsSet() && XWKin::IsCloseKin(World, Spouse, H));
	}

	/** 听令的否决：反扑里的成员对王的敕令一律抗旨 */
	FName BacklashVeto(const FXWWorld& World, FPersonHandle Actor) { return IsInBacklash(World, Actor) ? FName(TEXT("Backlash")) : NAME_None; }
	FXWObedienceVetoRegistrar GBacklashVeto(&BacklashVeto);

	/** 递联名上书：主角的国走奏章（奏章听 `FactionPetition`），别国的王按实力准 */
	void Petition(FXWWorld& World, FFactionState& S)
	{
		// 要求（2.0 落地 B7-8，汇总第 32 条）：本国的朋党撤一条国策，没有可撤的就罢头领最恨的那位官（总督连城一起）；扶植的傀儡照旧要立他为储君
		const FPersonHandle Head = GetHead(World, S.Org);
		const FName Revoke = S.Claimant.IsSet() ? NAME_None : PickRevoke(World, S.Civ);
		const FPersonHandle Dismiss = S.Claimant.IsSet() || !Revoke.IsNone() ? FPersonHandle() : PickDismiss(World, S, Head);
		const FPersonHandle Claimant = S.Claimant;
		if (Revoke.IsNone() && !Dismiss.IsSet() && !Claimant.IsSet())   // 什么都要不了：不满清零重攒
		{
			XWNetwork::Add(World, FNetNode::OfOrganization(S.Org), DiscontentKind, FNetNode::Of(S.Civ), -GetDiscontent(World, S.Org), TEXT("NoDemand"));
			return;
		}
		S.Petition = World.GetCurrentTurn();
		if (World.IsPlayerControlled(S.Civ))
		{
			Note(World, EWorldEventKind::FactionPetition, S, Head, !Revoke.IsNone() ? Revoke : Dismiss.IsSet() ? FName(TEXT("Dismiss")) : NAME_None, Dismiss.IsSet() ? Dismiss : Claimant);
			return;
		}
		const int32 Org = S.Org;
		if (GetPower(World, Org) < Params().AIGrantPower) { OnPetitionAnswered(World, Org, false); return; }
		if (!Revoke.IsNone()) { XWPolicies::Revoke(World, S.Civ, Revoke); }
		else if (Dismiss.IsSet()) { XWOffices::Demote(World, Dismiss, TEXT("CliquePetition")); }
		else { XWOffices::NameHeir(World, S.Civ, Claimant); }
		OnPetitionAnswered(World, Org, true);
	}
}

int32 FindFactionOf(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>())
	{
		if (Tie.Target.Kind == ENetNodeKind::Organization && Tie.HasLabel(MemberKind) && Find(World, Tie.Target.Index)) { return Tie.Target.Index; }
	}
	return INDEX_NONE;
}

void GetMembers(const FXWWorld& World, int32 Org, TArray<FPersonHandle>& Out)
{
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Org), MemberKind, Nodes);
	for (const FNetNode& N : Nodes) { if (World.GetEntities().FindPerson(N.AsPerson())) { Out.Add(N.AsPerson()); } }
}

FPersonHandle GetHead(const FXWWorld& World, int32 Org)
{
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Org), HeadKind, Nodes);
	for (const FNetNode& N : Nodes) { if (World.GetEntities().FindPerson(N.AsPerson())) { return N.AsPerson(); } }
	return FPersonHandle();
}

const FFactionState* Find(const FXWWorld& World, int32 Org)
{
	return World.Factions.List.FindByPredicate([Org](const FFactionState& S) { return S.Org == Org; });
}

float GetPower(const FXWWorld& World, int32 Org)
{
	const FFactionState* S = Find(World, Org);
	if (!S) { return 0.0f; }
	TArray<FPersonHandle> Members;
	GetMembers(World, Org, Members);
	float Ours = 0.0f;
	for (FPersonHandle M : Members) { Ours += 1.0f + GovernedPopulation(World, M); }
	// 王那边：首都人口 + 不在任何派系里的二级职位管的城
	float Theirs = 0.0f;
	if (const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(S->Civ))) { Theirs += Capital->GetPopulation(); }
	const FCivilization* C = World.GetEntities().FindCivilization(S->Civ);
	const FPersonHandle King = World.GetRulerOf(S->Civ);
	for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
	{
		const FOfficeDef* O = H != King ? XWOffices::GetOffice(World, H) : nullptr;
		if (O && XWOffices::IsKingLevel(*O) && FindFactionOf(World, H) == INDEX_NONE) { Theirs += GovernedPopulation(World, H); }
	}
	return Ours / FMath::Max(1.0f, Theirs);
}

float GetDiscontent(const FXWWorld& World, int32 Org)
{
	const FFactionState* S = Find(World, Org);
	return S ? XWNetwork::Get(World, FNetNode::OfOrganization(Org), DiscontentKind, FNetNode::Of(S->Civ)) : 0.0f;
}

bool IsInBacklash(const FXWWorld& World, FPersonHandle Person)
{
	const FFactionState* S = Find(World, FindFactionOf(World, Person));
	return S && S->BacklashUntil != INDEX_NONE && World.GetCurrentTurn() < S->BacklashUntil;
}

int32 Found(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Head, FPersonHandle Claimant, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Head);
	if (!P || FindFactionOf(World, Head) != INDEX_NONE) { return INDEX_NONE; }
	const FNetNode Org = XWNetwork::CreateOrganization(World, FactionKind, XWText::Fmt(TEXT("Faction.Name"), TEXT("Head"), FText::FromString(P->Name)), Head);
	XWNetwork::SetLabel(World, Org, OrganOfKind, FNetNode::Of(Civ), true, Reason);
	FFactionState& S = World.Factions.List.AddDefaulted_GetRef();
	S.Org = Org.Index;
	S.Civ = Civ;
	S.Claimant = Claimant;
	Join(World, Org.Index, Head, Reason);
	XWNetwork::SetLabel(World, FNetNode::Of(Head), HeadKind, Org, true, Reason);
	Note(World, EWorldEventKind::FactionFormed, S, Head, Claimant.IsSet() ? FName(TEXT("Install")) : FName(TEXT("Leniency")), Claimant);
	return Org.Index;
}

void Join(FXWWorld& World, int32 Org, FPersonHandle Person, FName Reason)
{
	if (!Find(World, Org) || FindFactionOf(World, Person) != INDEX_NONE) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Person), MemberKind, FNetNode::OfOrganization(Org), true, Reason);
}

void RecruitAround(FXWWorld& World, int32 Org, FPersonHandle Center)
{
	const FFactionState* S = Find(World, Org);
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Center));
	if (!S || !Book) { return; }
	const FCivilizationHandle Civ = S->Civ;
	const FPersonHandle King = World.GetRulerOf(Civ);
	TArray<FPersonHandle> Near;
	for (const FRelationTie& T : Book->Ties)   // 关系簿序：确定
	{
		const FPersonHandle H = T.Target.AsPerson();
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->Civilization != Civ || H == King) { continue; }
		const float Line = XWParams::Get<FObedienceParams>().CherishedAffection;
		if (XWNetwork::Cares(World, Center, H, Line) || XWNetwork::Cares(World, H, Center, Line)) { Near.Add(H); }
	}
	for (FPersonHandle H : Near) { if (IsDiscontented(World, H, Civ, King, Params().GlueHate)) { Join(World, Org, H, TEXT("Proxy")); } }
}

void OnPetitionAnswered(FXWWorld& World, int32 Org, bool bGranted)
{
	FFactionState* S = FindMutable(World, Org);
	if (!S) { return; }
	const FFactionParams& P = Params();
	S->Petition = INDEX_NONE;
	const FPersonHandle King = World.GetRulerOf(S->Civ);
	if (!bGranted)   // 反扑：成员 2 年内对王的敕令一律抗旨；不满清零重攒
	{
		S->BacklashUntil = World.GetCurrentTurn() + FMath::CeilToInt(P.BacklashYears * TurnsPerYear(World));
		XWNetwork::Add(World, FNetNode::OfOrganization(Org), DiscontentKind, FNetNode::Of(S->Civ), -GetDiscontent(World, Org), TEXT("FactionRebuffed"));
		Note(World, EWorldEventKind::FactionBacklash, *S, GetHead(World, Org), S->Claimant.IsSet() ? FName(TEXT("Throne")) : NAME_None, S->Claimant, GetPower(World, Org));   // 拥立派系反扑：头领可能去刺杀主角（L7b）
		return;
	}
	TArray<FPersonHandle> Members;
	GetMembers(World, Org, Members);
	for (FPersonHandle M : Members) { if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(M), TEXT("Gratitude"), FNetNode::Of(King), P.GrantGratitude, TEXT("FactionGranted")); } }
	if (const FCivilization* C = World.GetEntities().FindCivilization(S->Civ); C && King.IsSet())   // 王向派系让步：本国人对王畏惧降（威掉）
	{
		const TArray<FPersonHandle> People = C->People;
		for (FPersonHandle H : People) { if (H != King && World.GetEntities().FindPerson(H)) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Fear"), FNetNode::Of(King), -P.ConcessionFear, TEXT("FactionGranted")); } }
	}
	End(World, Org, true);
}

void TickTurn(FXWWorld& World)
{
	const FFactionParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	TArray<int32> Orgs;
	for (const FFactionState& S : World.Factions.List) { Orgs.Add(S.Org); }
	for (int32 Org : Orgs)
	{
		FFactionState* S = FindMutable(World, Org);
		if (!S) { continue; }
		if (S->BacklashUntil != INDEX_NONE && Turn >= S->BacklashUntil) { S->BacklashUntil = INDEX_NONE; }
		if (S->Petition != INDEX_NONE && Turn - S->Petition > P.PetitionWaitTurns) { OnPetitionAnswered(World, Org, false); continue; }   // 压下了、没人批：当驳了
		if (S->Petition != INDEX_NONE || S->BacklashUntil != INDEX_NONE) { continue; }   // 上书没批、反扑里都不攒
		const float Power = GetPower(World, Org);
		const FPersonHandle King = World.GetRulerOf(S->Civ);
		const bool bAngry = S->Claimant.IsSet() || IsDiscontented(World, GetHead(World, Org), S->Civ, King, P.HateLine);   // 朋党常在，头领对王不满才攒（2.0 落地 B7-8）
		const float Step = bAngry && Power > P.PowerLine ? P.DiscontentStep * (P.CentralizationBase - XWRegime::GetCentralization(World, S->Civ)) : -P.DiscontentStep;
		XWNetwork::Add(World, FNetNode::OfOrganization(Org), DiscontentKind, FNetNode::Of(S->Civ), Step, TEXT("FactionPower"));
		if (GetDiscontent(World, Org) >= 100.0f) { Petition(World, *S); }
	}
}

void TickYear(FXWWorld& World)
{
	const FFactionParams& P = Params();
	// 空了的、头领死了的先整理
	TArray<int32> Orgs;
	for (const FFactionState& S : World.Factions.List) { Orgs.Add(S.Org); }
	for (int32 Org : Orgs)
	{
		const FFactionState* S = Find(World, Org);
		TArray<FPersonHandle> Members;
		GetMembers(World, Org, Members);
		Members.RemoveAll([&World, S](FPersonHandle H) { const FPerson* X = World.GetEntities().FindPerson(H); return !X || X->Civilization != S->Civ; });
		if (Members.Num() == 0) { End(World, Org, false); continue; }
		if (!GetHead(World, Org).IsSet())   // 头领：实力最大的成员（管的城人口最多，同样多取名单靠前的）
		{
			FPersonHandle Best;
			int32 BestPop = -1;
			for (FPersonHandle M : Members) { const int32 Pop = GovernedPopulation(World, M); if (Pop > BestPop) { Best = M; BestPop = Pop; } }
			XWNetwork::SetLabel(World, FNetNode::Of(Best), HeadKind, FNetNode::OfOrganization(Org), true, TEXT("FactionHead"));
		}
	}
	// 太小的本国朋党散（扶植的傀儡起的不算）
	for (int32 Org : Orgs)
	{
		const FFactionState* S = Find(World, Org);
		if (!S || S->Claimant.IsSet()) { continue; }
		TArray<FPersonHandle> Members;
		GetMembers(World, Org, Members);
		if (Members.Num() < P.MinMembers) { End(World, Org, false); }
	}
	// 谁入（2.0 落地 B7-8 朋党，世界构造第十一节第 5 条）：本国三品以上的官是核心；和核心有师门、同乡、姻亲、同期之一、对他好感 ≥ JoinAffection 的人入他的党，一人一党；凑够 MinMembers 才结党
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!C || !King.IsSet()) { continue; }
		const TArray<FPersonHandle> People = C->People;
		for (FPersonHandle Core : People)   // 名单序：确定
		{
			if (Core == King || !World.GetEntities().FindPerson(Core) || !XWOffices::IsHighOfficial(World, Core)) { continue; }
			const int32 Have = FindFactionOf(World, Core);
			if (Have != INDEX_NONE && GetHead(World, Have) != Core) { continue; }   // 已在别人的党里
			TArray<FPersonHandle> Recruits;
			for (FPersonHandle H : People)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (H == Core || H == King || !X || X->IsMonster() || !XWLifeStage::IsAdult(*X) || FindFactionOf(World, H) != INDEX_NONE) { continue; }
				if (Bonded(World, H, Core) && XWNetwork::Get(World, FNetNode::Of(H), TEXT("Affection"), FNetNode::Of(Core)) >= P.JoinAffection) { Recruits.Add(H); }
			}
			if (Have == INDEX_NONE && Recruits.Num() + 1 < P.MinMembers) { continue; }
			const int32 Org = Have != INDEX_NONE ? Have : Found(World, Civ, Core, FPersonHandle(), TEXT("Clique"));
			for (FPersonHandle H : Recruits) { Join(World, Org, H, TEXT("Clique")); }
		}
	}
}

} // namespace XWFactions
