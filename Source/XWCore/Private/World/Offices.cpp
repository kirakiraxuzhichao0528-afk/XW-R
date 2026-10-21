// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Offices.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/CombatStats.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Regime.h"
#include "World/XWWorld.h"

namespace XWOffices
{

namespace
{
	/** 身份：三级的下属 → 上级（关系网络身份模块，一人只有一个上级） */
	const FName ServesKind(TEXT("Serves"));

	/** 本国现在政体的组织节点；没有政体或组织返回空 */
	FNetNode PolityOrg(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef*& OutPolity)
	{
		OutPolity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		return OutPolity ? FNetNode::OfOrganization(XWRegime::GetOrganization(World, Civ, OutPolity->Organization)) : FNetNode();
	}

	const FRegimeOfficeDef* TierOne(FName Regime)
	{
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Regime, Offices);
		const FRegimeOfficeDef* const* Hit = Offices.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Tier == 1; });
		return Hit ? *Hit : nullptr;
	}

	/** 城主是谁的职位：他自己的；还没有职位的城主（5g 补上之前、古典政体 5i 之前）按首都 → 一级、其他城 → 第一个管城的二级 */
	const FRegimeOfficeDef* GovernorOffice(const FXWWorld& World, const FCity& City, FPersonHandle Governor)
	{
		if (const FRegimeOfficeDef* O = GetOffice(World, Governor)) { return O; }
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, City.Civilization, ERegimeKind::Polity);
		if (!Polity) { return nullptr; }
		if (City.bIsCapital) { return TierOne(Polity->Id); }
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Polity->Id, Offices);
		const FRegimeOfficeDef* const* Hit = Offices.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Governs == EOfficeGoverns::City; });
		return Hit ? *Hit : nullptr;
	}

	/** 某人当某职位交出的条目：只交这一种作用对象的，按他那一项四维乘好 */
	void Emit(const FXWWorld& World, const FRegimeOfficeDef& Office, const FPerson& Holder, EModifierScope Scope, FName PolityId, TArray<FModifierHit>& Out)
	{
		for (const FModifierEntry& E : Office.Effects)
		{
			const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
			if (!Effect || Effect->Scope != Scope) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = TEXT("RegimeOffice");
			Hit.SourceId = PolityId;
			Hit.SourceName = Office.DisplayName;
			Hit.Entry = E;
			Hit.Entry.Value *= XWCombatStats::GetAttributeScale(Holder.Attributes, E.ScaleBy, World.CombatParams);
		}
	}

	/** 职位的加成（5f，取代 5d-1 体制表的君主、城主两列）：城 = 当城主那人的职位 + 他的三级下属；人 = 自己的职位。换政体冷却里不给 */
	void ProvideOfficeEffects(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		if (Target.Scope == EModifierScope::City)
		{
			const FCity* City = World.GetCities().Find(Target.City);
			const FRegimeDef* Polity = City ? XWRegime::GetActive(World, City->Civilization, ERegimeKind::Polity) : nullptr;
			if (!Polity || !XWGovernor::IsGovernorPresent(Target.City, World)) { return; }
			const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
			const FPerson* G = World.GetEntities().FindPerson(Governor);
			const FRegimeOfficeDef* Office = G ? GovernorOffice(World, *City, Governor) : nullptr;
			if (!Office) { return; }
			Emit(World, *Office, *G, EModifierScope::City, Polity->Id, Out);
			TArray<FPersonHandle> Subs;
			GetSubordinates(World, Governor, Subs);
			for (FPersonHandle S : Subs)
			{
				const FPerson* SP = World.GetEntities().FindPerson(S);
				const FRegimeOfficeDef* SO = GetOffice(World, S);
				if (SP && SO) { Emit(World, *SO, *SP, EModifierScope::City, Polity->Id, Out); }
			}
		}
		else if (Target.Scope == EModifierScope::Person)
		{
			const FPerson* P = World.GetEntities().FindPerson(Target.Person);
			const FRegimeDef* Polity = P && !P->IsMonster() ? XWRegime::GetActive(World, P->Civilization, ERegimeKind::Polity) : nullptr;
			const FRegimeOfficeDef* Office = Polity ? GetOffice(World, Target.Person) : nullptr;
			if (Office) { Emit(World, *Office, *P, EModifierScope::Person, Polity->Id, Out); }
		}
	}

	FXWModifierProviderRegistrar GOfficeProvider(&ProvideOfficeEffects);
}

const FRegimeOfficeDef* GetOffice(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return nullptr; }
	const FRegimeDef* Polity = nullptr;
	const FNetNode Org = PolityOrg(World, P->Civilization, Polity);
	if (!Polity) { return nullptr; }
	if (XWGovernor::GetMonarch(World, P->Civilization) == Person) { return TierOne(Polity->Id); }
	if (!Org.IsSet()) { return nullptr; }
	TArray<const FRegimeOfficeDef*> Offices;
	XWRegime::GetOffices(Polity->Id, Offices);
	for (const FRegimeOfficeDef* O : Offices)
	{
		if (O->Tier > 1 && XWNetwork::HasLabel(World, FNetNode::Of(Person), O->Office, Org)) { return O; }
	}
	return nullptr;
}

FPersonHandle GetSuperior(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>())
	{
		if (Tie.Target.Kind == ENetNodeKind::Person && Tie.Labels.Contains(ServesKind))
		{
			const FPersonHandle Superior = Tie.Target.AsPerson();
			return World.GetEntities().FindPerson(Superior) ? Superior : FPersonHandle();
		}
	}
	return FPersonHandle();
}

void GetSubordinates(const FXWWorld& World, FPersonHandle Superior, TArray<FPersonHandle>& Out)
{
	const FPerson* Boss = World.GetEntities().FindPerson(Superior);
	if (!Boss) { return; }
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(Superior), ServesKind, Nodes);
	for (const FNetNode& N : Nodes)
	{
		const FPersonHandle H = N.AsPerson();
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FRegimeOfficeDef* O = P && P->Civilization == Boss->Civilization ? GetOffice(World, H) : nullptr;
		if (O && O->Tier == 3) { Out.Add(H); }
	}
}

void GetHolders(const FXWWorld& World, FCivilizationHandle Civ, FName Office, TArray<FPersonHandle>& Out)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())   // 名单序：确定
	{
		const FRegimeOfficeDef* O = GetOffice(World, H);
		if (O && O->Office == Office && O->Tier > 1) { Out.Add(H); }
	}
}

bool Appoint(FXWWorld& World, FPersonHandle Person, FName Office, FPersonHandle Superior, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return false; }
	const FRegimeDef* Polity = nullptr;
	const FNetNode Org = PolityOrg(World, P->Civilization, Polity);
	const FRegimeOfficeDef* Def = Polity ? XWRegime::FindOffice(Polity->Id, Office) : nullptr;
	if (!Def || Def->Tier < 2 || !Org.IsSet()) { return false; }
	if (Def->Tier == 3)
	{
		const FPerson* Boss = World.GetEntities().FindPerson(Superior);
		const FRegimeOfficeDef* BossOffice = Boss && Boss->Civilization == P->Civilization ? GetOffice(World, Superior) : nullptr;
		if (!BossOffice || !Def->Under.Contains(BossOffice->Office) || Superior == Person) { return false; }
		if (Def->PerSuperior > 0)
		{
			TArray<FPersonHandle> Subs;
			GetSubordinates(World, Superior, Subs);
			int32 Same = 0;
			for (FPersonHandle S : Subs) { const FRegimeOfficeDef* SO = GetOffice(World, S); Same += S != Person && SO && SO->Office == Office; }
			if (Same >= Def->PerSuperior) { return false; }
		}
	}
	Dismiss(World, Person, Reason);
	XWNetwork::SetLabel(World, FNetNode::Of(Person), Office, Org, true, Reason);
	if (Def->Tier == 3) { XWNetwork::SetLabel(World, FNetNode::Of(Person), ServesKind, FNetNode::Of(Superior), true, Reason); }
	return true;
}

void Dismiss(FXWWorld& World, FPersonHandle Person, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return; }
	const FRegimeDef* Polity = nullptr;
	const FNetNode Org = PolityOrg(World, P->Civilization, Polity);
	if (Polity && Org.IsSet())
	{
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Polity->Id, Offices);
		for (const FRegimeOfficeDef* O : Offices)
		{
			if (O->Tier > 1 && XWNetwork::HasLabel(World, FNetNode::Of(Person), O->Office, Org)) { XWNetwork::SetLabel(World, FNetNode::Of(Person), O->Office, Org, false, Reason); }
		}
	}
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	TArray<FNetNode> Masters;
	for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>()) { if (Tie.Labels.Contains(ServesKind)) { Masters.Add(Tie.Target); } }
	for (const FNetNode& M : Masters) { XWNetwork::SetLabel(World, FNetNode::Of(Person), ServesKind, M, false, Reason); }
}

float GetSeatEffect(FCityHandle CityHandle, FName Effect, const FXWWorld& World)
{
	TArray<FModifierHit> Hits;
	const FModifierTarget Target = FModifierTarget::OfCity(CityHandle);
	ProvideOfficeEffects(World, Target, Hits);
	float Total = 0.0f;
	for (const FModifierHit& H : Hits)
	{
		if (H.Entry.Effect != Effect) { continue; }
		bool bAll = true;
		for (const FModifierCondition& C : H.Entry.Conditions) { bAll &= XWModifiers::CheckCondition(World, Target, C); }
		if (bAll) { Total += H.Entry.Value; }
	}
	return Total;
}

} // namespace XWOffices
