// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Offices.h"

#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/CityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/EntityRegistry.h"
#include "World/Authority.h"
#include "Progress/CivilizationProgress.h"
#include "World/Church.h"
#include "World/CombatStats.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "World/Territory.h"
#include "World/Era.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Core/XWText.h"
#include "World/Network.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

const TCHAR* GetAppointOfficeResultName(EAppointOfficeResult Result)
{
	switch (Result)
	{
	case EAppointOfficeResult::Ok:           return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Ok"));
	case EAppointOfficeResult::NoOffice:     return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.NoOffice"));
	case EAppointOfficeResult::Locked:       return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Locked"));
	case EAppointOfficeResult::Full:         return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Full"));
	case EAppointOfficeResult::BadPerson:    return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.BadPerson"));
	case EAppointOfficeResult::NotInCapital: return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.NotInCapital"));
	default:                                 return TEXT("?");
	}
}

const TCHAR* GetReplaceOfficerResultName(EReplaceOfficerResult Result)
{
	switch (Result)
	{
	case EReplaceOfficerResult::Ok:        return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.Ok"));
	case EReplaceOfficerResult::NoOffice:  return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.NoOffice"));
	case EReplaceOfficerResult::BadPerson: return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.BadPerson"));
	case EReplaceOfficerResult::NotInCity: return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.NotInCity"));
	default:                               return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.Default"));
	}
}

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
	void Emit(const FXWWorld& World, const FRegimeOfficeDef& Office, const FPerson& Holder, EModifierScope Scope, FName PolityId, const FModifierQuery& Query, TArray<FModifierHit>& Out, TOptional<float>& OfficePct)
	{
		for (const FModifierEntry& E : Office.Effects)
		{
			if (!Query.Wants(E.Effect)) { continue; }
			const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
			if (!Effect || Effect->Scope != Scope) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = TEXT("RegimeOffice");
			Hit.SourceId = PolityId;
			if (Query.bNames) { Hit.SourceName = Office.DisplayName; }
			Hit.Entry = E;
			Hit.Entry.Value *= XWCombatStats::GetAttributeScale(Holder.Attributes, E.ScaleBy, World.CombatParams);
			if (Office.Tier > 1)   // 长老会堂、王者大帐：本国二、三级职位给的加成 +（5h）
			{
				// 本国的「职位效果加成」一次收集里只查一次（性能：原来每条职位加成都查一遍，套着查加成，b50l 起每回合四万次；结果不变）
				if (!OfficePct.IsSet()) { OfficePct = XWModifiers::Get(World, FModifierTarget::OfCiv(Holder.Civilization), TEXT("OfficeEffectPct")).Percent; }
				Hit.Entry.Value *= FMath::Max(0.0f, 1.0f + OfficePct.GetValue() / 100.0f);
			}
		}
	}

	/** 职位的加成（5f，取代 5d-1 体制表的君主、城主两列）：城 = 当城主那人的职位 + 他的三级下属；人 = 自己的职位。换政体冷却里不给 */
	void ProvideOfficeEffects(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Offices");   // 性能取样（L9c 加成提速）
		if (Target.Scope == EModifierScope::City)
		{
			const FCity* City = World.GetCities().Find(Target.City);
			const FRegimeDef* Polity = City ? XWRegime::GetActive(World, City->Civilization, ERegimeKind::Polity) : nullptr;
			if (!Polity || !XWGovernor::IsGovernorPresent(Target.City, World)) { return; }
			const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
			const FPerson* G = World.GetEntities().FindPerson(Governor);
			const FRegimeOfficeDef* Office = G ? GovernorOffice(World, *City, Governor) : nullptr;
			if (!Office) { return; }
			TOptional<float> OfficePct;   // 同一国（城主和他的下属都是本国的人）
			Emit(World, *Office, *G, EModifierScope::City, Polity->Id, Query, Out, OfficePct);
			TArray<FPersonHandle> Subs;
			GetSubordinates(World, Governor, Subs);
			for (FPersonHandle S : Subs)
			{
				const FPerson* SP = World.GetEntities().FindPerson(S);
				const FRegimeOfficeDef* SO = GetOffice(World, S);
				if (SP && SO && SP->Civilization == G->Civilization) { Emit(World, *SO, *SP, EModifierScope::City, Polity->Id, Query, Out, OfficePct); }
				else if (SP && SO) { TOptional<float> Other; Emit(World, *SO, *SP, EModifierScope::City, Polity->Id, Query, Out, Other); }
			}
		}
		else if (Target.Scope == EModifierScope::Person)
		{
			const FPerson* P = World.GetEntities().FindPerson(Target.Person);
			const FRegimeDef* Polity = P && !P->IsMonster() ? XWRegime::GetActive(World, P->Civilization, ERegimeKind::Polity) : nullptr;
			const FRegimeOfficeDef* Office = Polity ? GetOffice(World, Target.Person) : nullptr;
			TOptional<float> OfficePct;
			if (Office) { Emit(World, *Office, *P, EModifierScope::Person, Polity->Id, Query, Out, OfficePct); }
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
	FModifierQuery Query;
	Query.Effect = Effect;
	Query.bNames = false;
	ProvideOfficeEffects(World, Target, Query, Hits);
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

// ---------------------------------------------------------------------------
// 产生方式（5g）
// ---------------------------------------------------------------------------

namespace
{
	/** 规则兜底的王每年补王点名的职位（近臣、监察，L3d-3）：首都里没有职位的成年人，王最看重的（同分看智力 + 力量） */
	void TickKingPicks(FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Polity);

	/** 身份：储君（人 → 文明，职守，一国一位；禅让制） */
	const FName HeirKind(TEXT("Heir"));
	/** 计数：储君当了几年（储君 → 文明） */
	const FName HeirYearsCounter(TEXT("HeirYears"));

	bool IsAdultMortal(const FPerson* P) { return P && !P->IsMonster() && P->Age >= XWLifeStage::GetAdultAge(); }

	/** 读关系网络里的情感值（直接读，不经人际的社会规则修正：职位不反过来依赖人际） */
	float Feel(const FXWWorld& World, FPersonHandle From, const TCHAR* Kind, FPersonHandle To) { return XWNetwork::Get(World, FNetNode::Of(From), FName(Kind), FNetNode::Of(To)); }

	/** 看法：尊敬 + 信任 + 好感 − 轻视 − 厌恶（选举用） */
	float Opinion(const FXWWorld& World, FPersonHandle From, FPersonHandle To)
	{
		return Feel(World, From, TEXT("Respect"), To) + Feel(World, From, TEXT("Trust"), To) + Feel(World, From, TEXT("Affection"), To)
			- Feel(World, From, TEXT("Contempt"), To) - Feel(World, From, TEXT("Dislike"), To);
	}

	/** 看重：尊敬 + 信任（君王挑人用） */
	float Regard(const FXWWorld& World, FPersonHandle From, FPersonHandle To) { return From.IsSet() ? Feel(World, From, TEXT("Respect"), To) + Feel(World, From, TEXT("Trust"), To) : 0.0f; }

	float Eff(const FPerson& P, EAttribute A) { return P.GetEffectiveAttribute(A); }
	float IntStr(const FPerson& P) { return Eff(P, EAttribute::Intelligence) + Eff(P, EAttribute::Strength); }

	EAttribute ToAttr(EScalingAttribute S)
	{
		switch (S)
		{
		case EScalingAttribute::Strength:     return EAttribute::Strength;
		case EScalingAttribute::Endurance:    return EAttribute::Endurance;
		case EScalingAttribute::Agility:      return EAttribute::Agility;
		default:                              return EAttribute::Intelligence;
		}
	}

	/** 职位主要看哪一项四维：它第一条带 `~四维` 的加成（武将 力量、谋臣 智力……）；都没有算智力 */
	EAttribute MainAttr(const FRegimeOfficeDef& O)
	{
		for (const FModifierEntry& E : O.Effects) { if (E.ScaleBy != EScalingAttribute::None) { return ToAttr(E.ScaleBy); } }
		return EAttribute::Intelligence;
	}

	/** 按分挑一个：分高的赢，同分看 Tie 高的，再同就取名单里靠前的 */
	template <typename FScore, typename FTie>
	FPersonHandle PickBest(const FXWWorld& World, const TArray<FPersonHandle>& Cands, FScore Score, FTie Tie)
	{
		FPersonHandle Best;
		float BestS = 0.0f, BestT = 0.0f;
		for (FPersonHandle C : Cands)
		{
			const FPerson* P = World.GetEntities().FindPerson(C);
			if (!P) { continue; }
			const float S = Score(C, *P), T = Tie(*P);
			if (!Best.IsSet() || S > BestS || (S == BestS && T > BestT)) { Best = C; BestS = S; BestT = T; }
		}
		return Best;
	}

	/** 这个人管着本国哪座城（没有返回空） */
	FCityHandle GovernedCity(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
	{
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		for (FCityHandle C : Cs) { const FCity* City = World.GetCities().Find(C); if (City && XWGovernor::GetGovernor(World, *City) == Person) { return C; } }
		return FCityHandle();
	}

	/** 有一、二级职位或管着城的人：不再拿来当别的职位 */
	bool HasRank(const FXWWorld& World, FPersonHandle H, FCivilizationHandle Civ)
	{
		const FRegimeOfficeDef* O = GetOffice(World, H);
		return (O && O->Tier < 3) || GovernedCity(World, H, Civ).IsSet();
	}

	/** 城里的成年人（名单序），去掉 Exclude 判出来的 */
	template <typename FExclude>
	void AdultsIn(const FXWWorld& World, FCityHandle City, FExclude Exclude, TArray<FPersonHandle>& Out)
	{
		const FCity* C = World.GetCities().Find(City);
		for (FPersonHandle H : C ? C->Citizens : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (IsAdultMortal(P) && P->Civilization == C->Civilization && !Exclude(H)) { Out.Add(H); }
		}
	}

	void GoverningOffices(FName Regime, TArray<const FRegimeOfficeDef*>& Out)
	{
		TArray<const FRegimeOfficeDef*> All;
		XWRegime::GetOffices(Regime, All);
		for (const FRegimeOfficeDef* O : All) { if (O->Governs == EOfficeGoverns::City) { Out.Add(O); } }
	}

	/** 长老选举（用户定）：选举人 = 本国各城城主（长老、首席长老）；每人投看法最高的候选人，不投自己；得票最多的当选，平票看智力 + 力量 */
	FPersonHandle Elect(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FPersonHandle>& Cands)
	{
		TArray<FPersonHandle> Electors;
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		for (FCityHandle C : Cs)
		{
			const FCity* City = World.GetCities().Find(C);
			const FPersonHandle G = City ? XWGovernor::GetGovernor(World, *City) : FPersonHandle();
			if (IsAdultMortal(World.GetEntities().FindPerson(G))) { Electors.AddUnique(G); }
		}
		TMap<FPersonHandle, int32> Votes;
		for (FPersonHandle E : Electors)
		{
			TArray<FPersonHandle> Others = Cands;
			Others.Remove(E);
			const FPersonHandle Pick = PickBest(World, Others, [&World, E](FPersonHandle C, const FPerson&) { return Opinion(World, E, C); }, [](const FPerson& P) { return IntStr(P); });
			if (Pick.IsSet()) { ++Votes.FindOrAdd(Pick); }
		}
		return PickBest(World, Cands, [&Votes](FPersonHandle C, const FPerson&) { const int32* V = Votes.Find(C); return V ? (float)*V : 0.0f; }, [](const FPerson& P) { return IntStr(P); });
	}

	/** 组织种类：诸侯国（封建，5i）；人 → 诸侯国「诸侯王」（组织关系，一国一位） */
	const FName FiefKind(TEXT("Fief"));
	const FName FiefLordKind(TEXT("FiefLord"));
	/** 计数：执政官这一任当了几年（执政官 → 文明） */
	const FName ConsulYearsCounter(TEXT("ConsulYears"));

	/** 某人当诸侯王的诸侯国（组织 Id）；没有返回 INDEX_NONE */
	int32 FiefOf(const FXWWorld& World, FPersonHandle Lord)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Lord));
		for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>()) { if (Tie.Target.Kind == ENetNodeKind::Organization && Tie.Labels.Contains(FiefLordKind)) { return Tie.Target.Index; } }
		return INDEX_NONE;
	}

	/** 诸侯国现在的诸侯王（活着的）；没有返回空 */
	FPersonHandle LordOf(const FXWWorld& World, int32 Fief)
	{
		TArray<FNetNode> Nodes;
		XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Fief), FiefLordKind, Nodes);
		for (const FNetNode& N : Nodes) { if (World.GetEntities().FindPerson(N.AsPerson())) { return N.AsPerson(); } }
		return FPersonHandle();
	}

	/** 这座城归哪个诸侯国（没有返回 INDEX_NONE） */
	int32 FiefOfCity(const FXWWorld& World, FCityHandle City)
	{
		TArray<int32> Orgs;
		XWTerritory::GetControllers(World, City, Orgs);
		for (int32 Org : Orgs)
		{
			const FNetOrganization* O = XWNetwork::FindOrganization(World, FNetNode::OfOrganization(Org));
			if (O && O->Kind == FiefKind && !O->bEnded) { return Org; }
		}
		return INDEX_NONE;
	}

	/** 最年长的成年、活着、同一文明的子女（世袭；同岁取名单靠前的）；没有返回空 */
	FPersonHandle EldestChild(const FXWWorld& World, FPersonHandle Parent, FCivilizationHandle Civ)
	{
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, Parent, Kids);
		FPersonHandle Best;
		int32 BestAge = -1;
		for (FPersonHandle K : Kids)
		{
			const FPerson* P = World.GetEntities().FindPerson(K);
			if (IsAdultMortal(P) && P->Civilization == Civ && P->Age > BestAge) { Best = K; BestAge = P->Age; }
		}
		return Best;
	}

	/** 某人的家族（组织 Id）；没有返回 INDEX_NONE */
	int32 FamilyOf(const FXWWorld& World, FPersonHandle Person)
	{
		const FNetNode N = XWFamily::GetFamily(World, Person);
		return N.Kind == ENetNodeKind::Organization ? N.Index : INDEX_NONE;
	}

	/** 家主世袭（世袭贵族，5i 用户定）：最年长的成年子女；没有就家族里最年长的成年人（不在管别的城）；都没有返回空 */
	FPersonHandle LineageHeir(const FXWWorld& World, FPersonHandle Old, FCivilizationHandle Civ)
	{
		if (!Old.IsSet()) { return FPersonHandle(); }
		if (const FPersonHandle Kid = EldestChild(World, Old, Civ); Kid.IsSet()) { return Kid; }
		const int32 Family = FamilyOf(World, Old);
		if (Family == INDEX_NONE) { return FPersonHandle(); }
		TArray<FPersonHandle> Members;
		XWFamily::GetFamilyMembers(World, FNetNode::OfOrganization(Family), Members);
		FPersonHandle Best;
		int32 BestAge = -1;
		for (FPersonHandle M : Members)
		{
			const FPerson* P = World.GetEntities().FindPerson(M);
			if (M != Old && IsAdultMortal(P) && P->Civilization == Civ && P->Age > BestAge && !GovernedCity(World, M, Civ).IsSet()) { Best = M; BestAge = P->Age; }
		}
		return Best;
	}

	/** 家主坐上一座城：他的家族控制这座城（领地 = 家族的城），别的家族的控制撤掉 */
	void SeatNoble(FXWWorld& World, FPersonHandle Person, FCityHandle City)
	{
		const int32 Family = FamilyOf(World, Person);
		TArray<int32> Orgs;
		XWTerritory::GetControllers(World, City, Orgs);
		for (int32 Org : Orgs)
		{
			const FNetOrganization* O = XWNetwork::FindOrganization(World, FNetNode::OfOrganization(Org));
			if (O && O->Kind != FiefKind && Org != Family) { XWTerritory::SetControl(World, Org, City, false, TEXT("NewHouse")); }
		}
		if (Family != INDEX_NONE) { XWTerritory::SetControl(World, Family, City, true, TEXT("Seated")); }
	}

	/** 某人搬进一座城接一个城主之位：原来管的城空出来、原职撤掉、迁进去 */
	void MoveInto(FXWWorld& World, FPersonHandle Person, FCityHandle City, FCivilizationHandle Civ, FName Reason)
	{
		if (const FCityHandle Old = GovernedCity(World, Person, Civ); Old.IsSet() && Old != City) { XWGovernor::SetGovernor(World, Old, FPersonHandle(), Reason); }
		if (World.GetCities().GetCityOf(Person) != City) { World.GetCities().AddCitizen(City, Person, World.GetEntities()); }
	}

	/** 新君主（或新诸侯王）接过旧的三级下属 */
	void InheritSubordinates(FXWWorld& World, FPersonHandle Old, FPersonHandle New)
	{
		if (!Old.IsSet() || Old == New) { return; }
		TArray<FNetNode> Nodes;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Old), ServesKind, Nodes);
		for (const FNetNode& N : Nodes)
		{
			if (N.AsPerson() == New) { continue; }
			XWNetwork::SetLabel(World, N, ServesKind, FNetNode::Of(Old), false, TEXT("Succession"));
			XWNetwork::SetLabel(World, N, ServesKind, FNetNode::Of(New), true, TEXT("Succession"));
		}
	}

	/**
	 * 上级派一个人去管这座城（5g 禅让制的君王派武将谋臣，5i 推广）：Offices 是能派的那几种管城职位；
	 * 三级优先用他现成的、没在管城的下属，否则从他所在的城挑他最看重的、没有职位的成年人（平票看智力 + 力量），他那城没人再从目标城挑；
	 * 几种职位里挑这人那一项四维最高的（武将看力量、谋臣看智力）；迁进那座城
	 */
	FPersonHandle AppointGoverning(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Boss, const TArray<const FRegimeOfficeDef*>& Offices)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || Offices.Num() == 0) { return FPersonHandle(); }
		const FCivilizationHandle Civ = City->Civilization;
		const bool bTier3 = Offices[0]->Tier == 3;
		FPersonHandle Pick;
		if (bTier3)   // 现成的下属
		{
			TArray<FPersonHandle> Subs, Free;
			GetSubordinates(World, Boss, Subs);
			for (FPersonHandle S : Subs)
			{
				const FRegimeOfficeDef* SO = GetOffice(World, S);
				if (SO && Offices.Contains(SO) && !GovernedCity(World, S, Civ).IsSet()) { Free.Add(S); }
			}
			Pick = PickBest(World, Free, [&World, Boss](FPersonHandle C, const FPerson&) { return Regard(World, Boss, C); }, [](const FPerson& P) { return IntStr(P); });
		}
		if (!Pick.IsSet())
		{
			auto Exclude = [&World, Civ, Boss](FPersonHandle H) { return H == Boss || HasRank(World, H, Civ) || GetOffice(World, H) != nullptr; };
			TArray<FPersonHandle> Cands;
			const FCityHandle Home = World.GetCities().GetCityOf(Boss);
			AdultsIn(World, Home.IsSet() ? Home : World.GetCities().GetCapitalOf(Civ), Exclude, Cands);
			if (Cands.Num() == 0) { AdultsIn(World, CityHandle, Exclude, Cands); }
			Pick = PickBest(World, Cands, [&World, Boss](FPersonHandle C, const FPerson&) { return Regard(World, Boss, C); }, [](const FPerson& P) { return IntStr(P); });
			const FPerson* P = World.GetEntities().FindPerson(Pick);
			if (!P) { return FPersonHandle(); }
			const FRegimeOfficeDef* Office = Offices[0];
			for (const FRegimeOfficeDef* O : Offices) { if (Eff(*P, MainAttr(*O)) > Eff(*P, MainAttr(*Office))) { Office = O; } }
			if (!Appoint(World, Pick, Office->Office, bTier3 ? Boss : FPersonHandle(), TEXT("Appointed"))) { return FPersonHandle(); }
		}
		MoveInto(World, Pick, CityHandle, Civ, TEXT("Appointed"));
		return Pick;
	}

	/** 这个政体里、上级是 Boss 那种职位时能派去管城的职位（二级：上级是君主；三级：Under 里有上级的职位） */
	void GoverningUnder(const FXWWorld& World, FName Regime, FPersonHandle Boss, int32 Tier, TArray<const FRegimeOfficeDef*>& Out)
	{
		const FRegimeOfficeDef* BossOffice = GetOffice(World, Boss);
		TArray<const FRegimeOfficeDef*> Gov;
		GoverningOffices(Regime, Gov);
		for (const FRegimeOfficeDef* O : Gov)
		{
			if (O->Tier != Tier || O->Pick == EOfficePick::Enfeoff || O->Pick == EOfficePick::Election) { continue; }
			if (Tier == 3 && (!BossOffice || !O->Under.Contains(BossOffice->Office))) { continue; }
			Out.Add(O);
		}
	}

	/** 封给他：当诸侯王、建诸侯国、记控制，迁进那座城 */
	bool SeatFief(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord, const FRegimeOfficeDef& Vassal)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !Lord.IsSet() || !Appoint(World, Lord, Vassal.Office, FPersonHandle(), TEXT("Enfeoffed"))) { return false; }
		const FNetNode Org = XWNetwork::CreateOrganization(World, FiefKind, XWText::Fmt(TEXT("Regime.FiefName"), TEXT("City"), FText::FromString(City->Name)), Lord);
		XWNetwork::SetLabel(World, FNetNode::Of(Lord), FiefLordKind, Org, true, TEXT("Enfeoffed"));
		XWTerritory::SetControl(World, Org.Index, CityHandle, true, TEXT("Enfeoffed"));
		MoveInto(World, Lord, CityHandle, City->Civilization, TEXT("Enfeoffed"));
		return true;
	}

	/** 封建：君王把这座城分封给一位诸侯王（从他的武将、谋臣里挑最看重的，没有就从首都挑）；建诸侯国、记控制，诸侯王迁进去当城主 */
	FPersonHandle Enfeoff(FXWWorld& World, FCityHandle CityHandle, const FRegimeOfficeDef& Vassal)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return FPersonHandle(); }
		const FCivilizationHandle Civ = City->Civilization;
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		TArray<FPersonHandle> Cands;
		GetSubordinates(World, King, Cands);
		Cands.RemoveAll([&World, Civ](FPersonHandle H) { return GovernedCity(World, H, Civ).IsSet(); });
		if (Cands.Num() == 0) { AdultsIn(World, World.GetCities().GetCapitalOf(Civ), [&World, Civ, King](FPersonHandle H) { return H == King || HasRank(World, H, Civ) || GetOffice(World, H) != nullptr; }, Cands); }
		const FPersonHandle Lord = PickBest(World, Cands, [&World, King](FPersonHandle C, const FPerson&) { return Regard(World, King, C); }, [](const FPerson& P) { return IntStr(P); });
		return SeatFief(World, CityHandle, Lord, Vassal) ? Lord : FPersonHandle();
	}

	/**
	 * 推恩（国策，第一版落地 L3d-2）：诸侯王死时，长子之外的成年子女各分到诸侯国里的一座城，各自另立一个诸侯国（城不够分的不分）；
	 * 分到的人与长子都对王感恩（推恩令「利益均沾」）
	 */
	void PartitionFief(FXWWorld& World, int32 Fief, FPersonHandle Dead, FPersonHandle Heir, const FRegimeOfficeDef& Vassal, FCityHandle HeirSeat)
	{
		const FCity* Seat = World.GetCities().Find(HeirSeat);
		if (!Seat) { return; }
		const FCivilizationHandle Civ = Seat->Civilization;
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, Dead, Kids);
		Kids.RemoveAll([&World, Civ, Heir](FPersonHandle K) { const FPerson* P = World.GetEntities().FindPerson(K); return K == Heir || !IsAdultMortal(P) || P->Civilization != Civ || GetOffice(World, K) != nullptr; });
		Kids.StableSort([&World](FPersonHandle A, FPersonHandle B) { return World.GetEntities().FindPerson(A)->Age > World.GetEntities().FindPerson(B)->Age; });
		TArray<FCityHandle> Cities;
		XWTerritory::GetCities(World, Fief, Cities);
		Cities.Remove(HeirSeat);
		Cities.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
		const float Gratitude = World.RegimeParams.PartitionGratitude;
		if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Heir), TEXT("Gratitude"), FNetNode::Of(King), Gratitude, TEXT("FiefPartition")); }
		for (int32 I = 0; I < FMath::Min(Kids.Num(), Cities.Num()); ++I)
		{
			const FCity* City = World.GetCities().Find(Cities[I]);
			if (!City || !Appoint(World, Kids[I], Vassal.Office, FPersonHandle(), TEXT("FiefPartition"))) { continue; }
			const FNetNode Org = XWNetwork::CreateOrganization(World, FiefKind, XWText::Fmt(TEXT("Regime.FiefName"), TEXT("City"), FText::FromString(City->Name)), Kids[I]);
			XWNetwork::SetLabel(World, FNetNode::Of(Kids[I]), FiefLordKind, Org, true, TEXT("FiefPartition"));
			XWTerritory::SetControl(World, Fief, Cities[I], false, TEXT("FiefPartition"));
			XWTerritory::SetControl(World, Org.Index, Cities[I], true, TEXT("FiefPartition"));
			MoveInto(World, Kids[I], Cities[I], Civ, TEXT("FiefPartition"));
			XWGovernor::SetGovernor(World, Cities[I], Kids[I], TEXT("FiefPartition"));
			if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Kids[I]), TEXT("Gratitude"), FNetNode::Of(King), Gratitude, TEXT("FiefPartition")); }
		}
	}

	/** 诸侯国撤销：城都收回君王手里 */
	void DissolveFief(FXWWorld& World, int32 Fief)
	{
		TArray<FCityHandle> Cities;
		XWTerritory::GetCities(World, Fief, Cities);
		for (FCityHandle C : Cities) { XWTerritory::SetControl(World, Fief, C, false, TEXT("FiefEnded")); }
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(Fief))) { O->bEnded = true; }
	}

	/** 首都以外的城由谁来管（政体 5g / 5i）：诸侯国的城由诸侯王（或他的武将谋臣）管，攻下的城分封；其余由君主派人 */
	FPersonHandle FillCity(FXWWorld& World, FCityHandle CityHandle, const FRegimeDef& Polity, bool bVacant)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCivilizationHandle Civ = City->Civilization;
		TArray<const FRegimeOfficeDef*> Gov;
		GoverningOffices(Polity.Id, Gov);
		const FRegimeOfficeDef* const* VassalHit = Gov.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Enfeoff; });
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		TArray<const FRegimeOfficeDef*> Offices;
		if (VassalHit)   // 封建
		{
			if (const int32 Fief = FiefOfCity(World, CityHandle); Fief != INDEX_NONE)
			{
				FPersonHandle Lord = LordOf(World, Fief);
				if (!Lord.IsSet() || World.GetEntities().FindPerson(Lord)->Civilization != Civ)   // 诸侯王死了：子女世袭；没有子女诸侯国撤销
				{
					TArray<FNetNode> Old;
					XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Fief), FiefLordKind, Old);
					const FPersonHandle Dead = Old.Num() > 0 ? Old.Last().AsPerson() : FPersonHandle();
					const FPersonHandle Heir = Dead.IsSet() ? EldestChild(World, Dead, Civ) : FPersonHandle();
					if (Heir.IsSet() && Appoint(World, Heir, (*VassalHit)->Office, FPersonHandle(), TEXT("Inherited")))
					{
						XWNetwork::SetLabel(World, FNetNode::Of(Heir), FiefLordKind, FNetNode::OfOrganization(Fief), true, TEXT("Inherited"));
						InheritSubordinates(World, Dead, Heir);
						Lord = Heir;
						if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("FiefPartition"), 0.0f) > 0.0f) { PartitionFief(World, Fief, Dead, Heir, **VassalHit, CityHandle); }   // 推恩（L3d-2）
						if (bVacant) { MoveInto(World, Heir, CityHandle, Civ, TEXT("Inherited")); return Heir; }
					}
					else
					{
						DissolveFief(World, Fief);
						GoverningUnder(World, Polity.Id, King, 3, Offices);
						return AppointGoverning(World, CityHandle, King, Offices);
					}
				}
				GoverningUnder(World, Polity.Id, Lord, 3, Offices);
				return AppointGoverning(World, CityHandle, Lord, Offices);
			}
			if (City->CapturedTurn != INDEX_NONE && !World.IsPlayerControlled(Civ)) { return Enfeoff(World, CityHandle, **VassalHit); }   // 攻下的城：分封（AI 默认每座都分，用户定；玩家 L3d-2 起下敕令「分封」自己封）
			GoverningUnder(World, Polity.Id, King, 3, Offices);
			return AppointGoverning(World, CityHandle, King, Offices);
		}
		GoverningUnder(World, Polity.Id, King, 2, Offices);
		return AppointGoverning(World, CityHandle, King, Offices);
	}

	/** 选举：候选人是那座城里没在管别的城的成年人（长老、元老） */
	FPersonHandle ElectInCity(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle Civ)
	{
		TArray<FPersonHandle> Cands;
		AdultsIn(World, CityHandle, [&World, Civ](FPersonHandle H) { return GovernedCity(World, H, Civ).IsSet(); }, Cands);
		return Elect(World, Civ, Cands);
	}

	/** 执政官：元老院（各城元老）推举，候选人是元老们（和现任） */
	FPersonHandle ElectConsul(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FPersonHandle> Cands;
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		for (FCityHandle C : Cs)
		{
			const FCity* City = World.GetCities().Find(C);
			const FPersonHandle G = City ? XWGovernor::GetGovernor(World, *City) : FPersonHandle();
			if (IsAdultMortal(World.GetEntities().FindPerson(G))) { Cands.AddUnique(G); }
		}
		return Elect(World, Civ, Cands);
	}

	XWOffices::FForeignHeirPicker& ForeignHeirPicker() { static XWOffices::FForeignHeirPicker P = nullptr; return P; }

	/** 首都城主（一级）怎么接：按一级职位的产生方式 */
	FPersonHandle FillCapital(FXWWorld& World, FCityHandle CityHandle, const FRegimeOfficeDef& One)
	{
		const FCivilizationHandle Civ = World.GetCities().Find(CityHandle)->Civilization;
		const FPersonHandle Old = XWGovernor::GetMonarch(World, Civ);   // 职守在人死后还留着：上一任
		FPersonHandle New;
		// 有储君先由储君接位（第一版落地 L3d-5，用户定 N4 甲：派系联名上书可以要求立储；禅让制定的储君也走这一条）
		if (const FPersonHandle Heir = XWNetwork::FindHolder(World, HeirKind, FNetNode::Of(Civ)).AsPerson(); Heir.IsSet() && Heir != Old)
		{
			const FPerson* H = World.GetEntities().FindPerson(Heir);
			if (IsAdultMortal(H) && H->Civilization == Civ) { New = Heir; }
			XWNetwork::SetLabel(World, FNetNode::Of(Heir), HeirKind, FNetNode::Of(Civ), false, TEXT("Succession"));
		}
		if (!New.IsSet() && Old.IsSet() && ForeignHeirPicker()) { New = ForeignHeirPicker()(World, Civ, Old); }   // 没有储君、本国没有成年子女与兄弟姐妹：别国的联姻血脉（L7a，盟约登记）
		switch (New.IsSet() ? EOfficePick::Num : One.Pick)
		{
		case EOfficePick::Capital:
		case EOfficePick::Election:
			return ElectInCity(World, CityHandle, Civ);
		case EOfficePick::Abdication:   // 君王死了没有储君：照旧规则挑
			break;
		case EOfficePick::Church:       // 神授：国教在本国的各派一级投票，候选人是先王的成年子女和二级（武将、谋臣）；没有国教照世袭（5j）
		{
			TArray<FPersonHandle> Cands;
			TArray<FPersonHandle> Kids;
			if (Old.IsSet()) { XWKin::GetChildren(World, Old, Kids); }
			for (FPersonHandle K : Kids) { const FPerson* P = World.GetEntities().FindPerson(K); if (IsAdultMortal(P) && P->Civilization == Civ) { Cands.AddUnique(K); } }
			TArray<const FRegimeOfficeDef*> Offices;
			XWRegime::GetOffices(One.Regime, Offices);
			for (const FRegimeOfficeDef* Def : Offices)
			{
				if (Def->Tier != 2) { continue; }
				TArray<FPersonHandle> Holders;
				GetHolders(World, Civ, Def->Office, Holders);
				for (FPersonHandle H : Holders) { if (IsAdultMortal(World.GetEntities().FindPerson(H))) { Cands.AddUnique(H); } }
			}
			New = XWChurch::ElectKing(World, Civ, Old, Cands);
			if (!New.IsSet() && Old.IsSet()) { New = EldestChild(World, Old, Civ); }
			break;
		}
		case EOfficePick::Hereditary:   // 世袭：最年长的成年子女
			New = Old.IsSet() ? EldestChild(World, Old, Civ) : FPersonHandle();
			break;
		case EOfficePick::ConsulElection:
			New = ElectConsul(World, Civ);
			break;
		case EOfficePick::Lineage:      // 首席贵族：家主世袭
			New = LineageHeir(World, Old, Civ);
			break;
		default:
			break;
		}
		if (!New.IsSet()) { New = XWGovernor::PickSuccessor(CityHandle, World); if (One.Pick == EOfficePick::Lineage && New.IsSet()) { SeatNoble(World, New, CityHandle); } return New; }
		Dismiss(World, New, TEXT("Succession"));
		MoveInto(World, New, CityHandle, Civ, TEXT("Succession"));
		InheritSubordinates(World, Old, New);
		if (One.Pick == EOfficePick::Lineage) { SeatNoble(World, New, CityHandle); }
		return New;
	}

	/** 挑城主（登记给王与城主的继承）：首都按一级、其他城按管城的职位 */
	FPersonHandle PickGovernor(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
		if (!Polity) { return XWGovernor::PickSuccessor(CityHandle, World); }
		if (City->bIsCapital)
		{
			const FRegimeOfficeDef* One = TierOne(Polity->Id);
			return One ? FillCapital(World, CityHandle, *One) : XWGovernor::PickSuccessor(CityHandle, World);
		}
		TArray<const FRegimeOfficeDef*> Gov;
		GoverningOffices(Polity->Id, Gov);
		const FRegimeOfficeDef* const* Elected = Gov.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Election; });
		if (Elected)   // 长老、元老：城里选
		{
			const FPersonHandle Who = ElectInCity(World, CityHandle, City->Civilization);
			if (Who.IsSet()) { Appoint(World, Who, (*Elected)->Office, FPersonHandle(), TEXT("Elected")); }
			return Who;
		}
		if (const FRegimeOfficeDef* const* Noble = Gov.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Lineage; }))   // 贵族家主：世袭
		{
			const FPersonHandle Old = XWGovernor::GetGovernor(World, *City);   // 职守在人死后还留着：上一任
			FPersonHandle New = LineageHeir(World, Old, City->Civilization);
			if (!New.IsSet()) { New = XWGovernor::PickSuccessor(CityHandle, World); }
			if (!New.IsSet()) { return New; }
			Appoint(World, New, (*Noble)->Office, FPersonHandle(), TEXT("Inherited"));
			MoveInto(World, New, CityHandle, City->Civilization, TEXT("Inherited"));
			InheritSubordinates(World, Old, New);
			SeatNoble(World, New, CityHandle);
			return New;
		}
		if (Gov.Num() == 0 || Gov[0]->Pick == EOfficePick::Legacy) { return XWGovernor::PickSuccessor(CityHandle, World); }
		return FillCity(World, CityHandle, *Polity, /*bVacant*/ true);
	}

	struct FPickerRegistrar { FPickerRegistrar() { XWGovernor::SetGovernorPicker(&PickGovernor); } } GPicker;
}

void SetForeignHeirPicker(FForeignHeirPicker Picker) { ForeignHeirPicker() = Picker; }

namespace
{

	/** 神授君主制（一级由教会选）：登记给教会，国教首领是君王、听令两头按满算（5j） */
	bool IsTheocracy(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		const FRegimeOfficeDef* One = Polity ? TierOne(Polity->Id) : nullptr;
		return One && One->Pick == EOfficePick::Church;
	}
	struct FTheocracyRegistrar { FTheocracyRegistrar() { XWChurch::SetTheocracyCheck(&IsTheocracy); } } GTheocracy;

	/** 禅让制：定储君（君王最看重的武将、谋臣、侍卫，没有就从首都挑），储君当满几年、君王到岁数就让位 */
	void TickHeir(FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Polity)
	{
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		const FPerson* K = World.GetEntities().FindPerson(King);
		if (!K) { return; }
		const FNetNode CivNode = FNetNode::Of(Civ);
		FPersonHandle Heir = XWNetwork::FindHolder(World, HeirKind, CivNode).AsPerson();
		const FPerson* H = World.GetEntities().FindPerson(Heir);
		if (!IsAdultMortal(H) || H->Civilization != Civ || Heir == King)
		{
			TArray<FPersonHandle> Cands;
			TArray<const FRegimeOfficeDef*> All;
			XWRegime::GetOffices(Polity.Id, All);
			for (const FRegimeOfficeDef* O : All) { if (O->Tier > 1) { GetHolders(World, Civ, O->Office, Cands); } }
			if (Cands.Num() == 0) { AdultsIn(World, World.GetCities().GetCapitalOf(Civ), [King](FPersonHandle X) { return X == King; }, Cands); }
			Cands.Remove(King);
			Heir = PickBest(World, Cands, [&World, King](FPersonHandle C, const FPerson&) { return Regard(World, King, C); }, [](const FPerson& P) { return IntStr(P); });
			if (!Heir.IsSet()) { return; }
			XWNetwork::SetLabel(World, FNetNode::Of(Heir), HeirKind, CivNode, true, TEXT("HeirNamed"));   // 职守：一国一位，前任自动撤掉
			XWNetwork::AddCount(World, FNetNode::Of(Heir), CivNode, HeirYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Heir), CivNode, HeirYearsCounter));
			return;
		}
		XWNetwork::AddCount(World, FNetNode::Of(Heir), CivNode, HeirYearsCounter, 1);
		if (King == World.GetProtagonist()) { return; }   // 主角终身在位：储君照样立，只是不让位（第一版落地 L3d-1，用户定问题 2 甲）
		const FRegimeParams& P = World.RegimeParams;
		if (K->Age < P.AbdicateAge || XWNetwork::GetCount(World, FNetNode::Of(Heir), CivNode, HeirYearsCounter) < P.AbdicateHeirYears) { return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		Dismiss(World, Heir, TEXT("Abdication"));
		XWNetwork::SetLabel(World, FNetNode::Of(Heir), HeirKind, CivNode, false, TEXT("Abdication"));
		MoveInto(World, Heir, Capital, Civ, TEXT("Abdication"));
		XWGovernor::SetGovernor(World, Capital, Heir, TEXT("Abdication"));   // 君主跟着首都城主同步
		InheritSubordinates(World, King, Heir);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s abdicates to %s"), *K->Name, *World.GetEntities().FindPerson(Heir)->Name);
	}

	/** 选举议会制：执政官每 ConsulTermYears 年改选一次（可以连任）；换了人，新执政官迁进首都，旧执政官的官员撤职 */
	void TickConsul(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle Consul = XWGovernor::GetMonarch(World, Civ);
		if (!World.GetEntities().FindPerson(Consul)) { return; }
		const FNetNode CivNode = FNetNode::Of(Civ);
		XWNetwork::AddCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter, 1);
		if (XWNetwork::GetCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter) < World.RegimeParams.ConsulTermYears) { return; }
		const FPersonHandle Winner = ElectConsul(World, Civ);
		if (Consul == World.GetProtagonist())   // 主角终身在位：改选改成信任投票，没过掉名分、不换人（L3d-1，用户定问题 2 甲）
		{
			XWNetwork::AddCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter));
			if (Winner.IsSet() && Winner != Consul) { XWAuthority::AddLegitimacy(World, Civ, -World.RegimeParams.ConfidenceLegitimacy, TEXT("NoConfidence")); }
			return;
		}
		if (!Winner.IsSet() || Winner == Consul)
		{
			XWNetwork::AddCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Consul), CivNode, ConsulYearsCounter));
			return;
		}
		TArray<FPersonHandle> Officials;
		GetSubordinates(World, Consul, Officials);
		for (FPersonHandle O : Officials) { Dismiss(World, O, TEXT("NewConsul")); }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		Dismiss(World, Winner, TEXT("Elected"));
		MoveInto(World, Winner, Capital, Civ, TEXT("Elected"));
		XWGovernor::SetGovernor(World, Capital, Winner, TEXT("Elected"));
		XWNetwork::AddCount(World, FNetNode::Of(Winner), CivNode, ConsulYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Winner), CivNode, ConsulYearsCounter));
	}

	/** 三级按上级补满：每位一级、二级在自己城里挑；侍卫这类看力量的挑力量 + 敏捷最高的，其余挑上级看法最高的 */
	void TickRetinue(FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Polity)
	{
		TArray<const FRegimeOfficeDef*> All;
		XWRegime::GetOffices(Polity.Id, All);
		TArray<FPersonHandle> Bosses;
		Bosses.Add(XWGovernor::GetMonarch(World, Civ));
		for (const FRegimeOfficeDef* O : All) { if (O->Tier == 2) { GetHolders(World, Civ, O->Office, Bosses); } }
		for (FPersonHandle Boss : Bosses)
		{
			const FRegimeOfficeDef* BossOffice = GetOffice(World, Boss);
			const FCityHandle Home = World.GetCities().GetCityOf(Boss);
			if (!BossOffice || !Home.IsSet()) { continue; }
			for (const FRegimeOfficeDef* T : All)
			{
				if (T->Tier != 3 || !T->Under.Contains(BossOffice->Office)) { continue; }
				TArray<FPersonHandle> Subs;
				GetSubordinates(World, Boss, Subs);
				int32 Have = 0;
				for (FPersonHandle S : Subs) { const FRegimeOfficeDef* SO = GetOffice(World, S); Have += SO && SO->Office == T->Office; }
				const bool bByStrength = MainAttr(*T) == EAttribute::Strength;
				while (T->PerSuperior <= 0 || Have < T->PerSuperior)
				{
					TArray<FPersonHandle> Cands;
					const int32 House = BossOffice->Pick == EOfficePick::Lineage ? FamilyOf(World, Boss) : INDEX_NONE;   // 家臣：本家族的人（5i）
					AdultsIn(World, Home, [&World, Civ, Boss, House](FPersonHandle H) { return H == Boss || HasRank(World, H, Civ) || GetOffice(World, H) != nullptr || (House != INDEX_NONE && FamilyOf(World, H) != House); }, Cands);
					const FPersonHandle Pick = bByStrength
						? PickBest(World, Cands, [](FPersonHandle, const FPerson& P) { return Eff(P, EAttribute::Strength) + Eff(P, EAttribute::Agility); }, [](const FPerson& P) { return IntStr(P); })
						: PickBest(World, Cands, [&World, Boss](FPersonHandle C, const FPerson&) { return Opinion(World, Boss, C); }, [](const FPerson& P) { return IntStr(P); });
					if (!Pick.IsSet() || !Appoint(World, Pick, T->Office, Boss, TEXT("Retinue"))) { break; }
					++Have;
				}
			}
		}
	}
}

void Demote(FXWWorld& World, FPersonHandle Person, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return; }
	const FCivilizationHandle Civ = P->Civilization;
	Dismiss(World, Person, Reason);
	// 长老、元老、家主（城主之位跟着职位走的几种）：不撤城主的话 TickTurn 下一回合又给在任城主补上职位，贬了等于没贬（L9c 朝政节奏）
	const FCityHandle Seat = GovernedCity(World, Person, Civ);
	const FCity* City = Seat.IsSet() ? World.GetCities().Find(Seat) : nullptr;
	const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
	if (!City || City->bIsCapital || !Polity) { return; }
	TArray<const FRegimeOfficeDef*> Gov;
	GoverningOffices(Polity->Id, Gov);
	if (Gov.ContainsByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Election || O->Pick == EOfficePick::Legacy || O->Pick == EOfficePick::Lineage; }))
	{
		XWGovernor::SetGovernor(World, Seat, FPersonHandle(), Reason);   // 空出来：继任按政体挑（城里选、家主世袭）
	}
}

void TickTurn(FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
		if (!Polity || City->bIsCapital) { continue; }
		const FPersonHandle Gov = XWGovernor::GetGovernor(World, *City);
		const FRegimeOfficeDef* Has = Gov.IsSet() ? GetOffice(World, Gov) : nullptr;
		if (!Gov.IsSet() || (Has && Has->Governs == EOfficeGoverns::City)) { continue; }
		TArray<const FRegimeOfficeDef*> Gov2;
		GoverningOffices(Polity->Id, Gov2);
		if (Gov2.Num() == 0) { continue; }
		const FRegimeOfficeDef* const* Seated = Gov2.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Election || O->Pick == EOfficePick::Legacy || O->Pick == EOfficePick::Lineage; });
		if (Seated)   // 长老、元老、贵族家主、旧规则：在任的城主补上管城的职位（开国者就是第一位长老；开新城的子女就是新贵族）
		{
			Appoint(World, Gov, (*Seated)->Office, FPersonHandle(), TEXT("Seated"));
			if ((*Seated)->Pick == EOfficePick::Lineage) { SeatNoble(World, Gov, CityHandle); }
			continue;
		}
		const FCivilizationHandle Civ = City->Civilization;   // 禅让、封建、神授：上级派人来替（原城主留在城里当普通人）
		if (const FPersonHandle New = FillCity(World, CityHandle, *Polity, /*bVacant*/ false); New.IsSet())
		{
			XWGovernor::SetGovernor(World, CityHandle, New, TEXT("Appointed"));
			FWorldEvent E;
			E.Kind = EWorldEventKind::GovernorAppointed;
			E.Person = New;
			E.City = CityHandle;
			E.Civ = Civ;
			XWEvents::Note(World, MoveTemp(E));
		}
	}
	// 不再管城的二级武将、谋臣撤职：人数跟着城数走（用户定甲；封建的武将谋臣是三级，可以只当随从）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		if (!Polity) { continue; }
		TArray<const FRegimeOfficeDef*> Gov2;
		GoverningOffices(Polity->Id, Gov2);
		for (const FRegimeOfficeDef* O : Gov2)
		{
			if (O->Pick != EOfficePick::Monarch || O->Tier != 2) { continue; }
			TArray<FPersonHandle> Holders;
			GetHolders(World, Civ, O->Office, Holders);
			for (FPersonHandle H : Holders) { if (!GovernedCity(World, H, Civ).IsSet()) { Dismiss(World, H, TEXT("NoCity")); } }
		}
	}
}

namespace
{
	/** 世袭贵族的领地国策（5i 方略按城记，L3d-2 起读国策表）：首都以外各家主每年给自己的领地补 `Territory = Yes` 的（每组取 AIWeight 最高的，同分按表序；没组的各算一组）；不是世袭贵族了就清掉 */
	void TickTerritoryPolicies(FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef* Polity)
	{
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(Civ, Mine);
		for (FCityHandle H : Mine)
		{
			FCity* City = World.GetCities().Find(H);
			if (!City) { continue; }
			if (!Polity || !Polity->bCityMethods) { City->Methods.Reset(); continue; }
			if (City->bIsCapital || !XWGovernor::GetGovernor(World, *City).IsSet()) { continue; }
			TArray<const FPolicyDef*> Best;
			for (const FPolicyDef& D : XWPolicies::GetAll())
			{
				if (!D.bTerritory || D.AIWeight <= 0.0f || !XWPolicies::IsUnlocked(World, Civ, D) || City->Methods.Contains(D.Id)) { continue; }
				if (!D.Group.IsNone() && City->Methods.ContainsByPredicate([&D](FName X) { const FPolicyDef* Old = XWPolicies::Find(X); return Old && Old->Group == D.Group; })) { continue; }
				const int32 Slot = D.Group.IsNone() ? INDEX_NONE : Best.IndexOfByPredicate([&D](const FPolicyDef* X) { return X->Group == D.Group; });
				if (Slot == INDEX_NONE) { Best.Add(&D); } else if (D.AIWeight > Best[Slot]->AIWeight) { Best[Slot] = &D; }
			}
			for (const FPolicyDef* D : Best) { City->Methods.Add(D->Id); }
		}
	}
}

void TickYear(FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		TickTerritoryPolicies(World, Civ, Polity);
		if (!Polity) { continue; }
		const FRegimeOfficeDef* One = TierOne(Polity->Id);
		if (One && One->Pick == EOfficePick::Abdication) { TickHeir(World, Civ, *Polity); }
		if (One && One->Pick == EOfficePick::ConsulElection) { TickConsul(World, Civ); }
		if (One && One->Pick == EOfficePick::Lineage)   // 首席贵族坐首都（开国、换政体过来时）
		{
			const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
			if (const FPersonHandle Head = XWGovernor::GetMonarch(World, Civ); Head.IsSet() && Capital.IsSet()) { SeatNoble(World, Head, Capital); }
		}
		if (!World.IsPlayerControlled(Civ)) { TickKingPicks(World, Civ, *Polity); }
		TickRetinue(World, Civ, *Polity);
	}
}

namespace
{
	void TickKingPicks(FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Polity)
	{
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (!King.IsSet() || !Capital.IsSet()) { return; }
		TArray<const FRegimeOfficeDef*> All;
		XWRegime::GetOffices(Polity.Id, All);
		for (const FRegimeOfficeDef* O : All)
		{
			if (O->Pick != EOfficePick::King || !IsOfficeOpen(World, Civ, *O)) { continue; }
			for (int32 Guard = 0; Guard < 8; ++Guard)
			{
				TArray<FPersonHandle> Holders;
				GetHolders(World, Civ, O->Office, Holders);
				if (O->Max > 0 && Holders.Num() >= O->Max) { break; }
				TArray<FPersonHandle> Cands;
				AdultsIn(World, Capital, [&World, King](FPersonHandle H) { return H == King || GetOffice(World, H) != nullptr; }, Cands);
				const FPersonHandle Pick = PickBest(World, Cands, [&World, King](FPersonHandle C, const FPerson&) { return Regard(World, King, C); }, [](const FPerson& P) { return IntStr(P); });
				if (!Pick.IsSet() || !Appoint(World, Pick, O->Office, FPersonHandle(), TEXT("KingPick"))) { break; }
			}
		}
	}
}

bool HasFunction(const FXWWorld& World, FPersonHandle Person, FName Function)
{
	const FRegimeOfficeDef* O = Person.IsSet() ? GetOffice(World, Person) : nullptr;
	return O && O->Functions.Contains(Function);
}

bool IsOfficeOpen(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeOfficeDef& Office)
{
	if (Office.Unlock.IsNone()) { return true; }
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C && XWProgress::IsUnlocked(EUnlockType::Other, Office.Unlock, C->Progress, World.GetTrees());
}

EAppointOfficeResult CanAppointOffice(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office)
{
	const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
	const FRegimeOfficeDef* Def = Polity ? XWRegime::FindOffice(Polity->Id, Office) : nullptr;
	if (!Def || Def->Pick != EOfficePick::King) { return EAppointOfficeResult::NoOffice; }
	if (!IsOfficeOpen(World, Civ, *Def)) { return EAppointOfficeResult::Locked; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FRegimeOfficeDef* Now = P ? GetOffice(World, Person) : nullptr;
	if (!IsAdultMortal(P) || P->Civilization != Civ || Person == World.GetRulerOf(Civ) || (Now && Now->Office == Office)) { return EAppointOfficeResult::BadPerson; }
	if (Def->Functions.Contains(TEXT("Intimate")) && World.GetCities().GetCityOf(Person) != World.GetCities().GetCapitalOf(Civ)) { return EAppointOfficeResult::NotInCapital; }
	TArray<FPersonHandle> Holders;
	GetHolders(World, Civ, Office, Holders);
	if (Def->Max > 0 && Holders.Num() >= Def->Max) { return EAppointOfficeResult::Full; }
	return EAppointOfficeResult::Ok;
}

EAppointOfficeResult AppointOffice(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office)
{
	const EAppointOfficeResult R = CanAppointOffice(World, Civ, Person, Office);
	if (R != EAppointOfficeResult::Ok) { return R; }
	return Appoint(World, Person, Office, FPersonHandle(), TEXT("Appointed")) ? R : EAppointOfficeResult::NoOffice;
}

namespace
{
	const FRegimeOfficeDef* VassalOffice(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		if (!Polity) { return nullptr; }
		TArray<const FRegimeOfficeDef*> Gov;
		GoverningOffices(Polity->Id, Gov);
		const FRegimeOfficeDef* const* Hit = Gov.FindByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Enfeoff; });
		return Hit ? *Hit : nullptr;
	}
}

bool CanNameHeir(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return IsAdultMortal(P) && P->Civilization == Civ && Person != World.GetRulerOf(Civ);
}

bool NameHeir(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	if (!CanNameHeir(World, Civ, Person)) { return false; }
	const FNetNode CivNode = FNetNode::Of(Civ);
	XWNetwork::SetLabel(World, FNetNode::Of(Person), HeirKind, CivNode, true, TEXT("HeirNamed"));   // 职守：一国一位，前任自动撤掉
	XWNetwork::AddCount(World, FNetNode::Of(Person), CivNode, HeirYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Person), CivNode, HeirYearsCounter));
	return true;
}

bool CanEnfeoffTo(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FPerson* P = World.GetEntities().FindPerson(Lord);
	if (!City || City->bIsCapital || !IsAdultMortal(P) || P->Civilization != City->Civilization || Lord == World.GetRulerOf(City->Civilization)) { return false; }
	return VassalOffice(World, City->Civilization) && FiefOfCity(World, CityHandle) == INDEX_NONE && FiefOf(World, Lord) == INDEX_NONE;
}

bool EnfeoffTo(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
{
	if (!CanEnfeoffTo(World, CityHandle, Lord)) { return false; }
	const FCivilizationHandle Civ = World.GetCities().Find(CityHandle)->Civilization;
	if (!SeatFief(World, CityHandle, Lord, *VassalOffice(World, Civ))) { return false; }
	XWGovernor::SetGovernor(World, CityHandle, Lord, TEXT("Enfeoffed"));
	return true;
}

void OnCityLost(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	const FCivilizationHandle Civ = City->Civilization;
	if (const int32 Fief = FiefOfCity(World, CityHandle); Fief != INDEX_NONE) { XWTerritory::SetControl(World, Fief, CityHandle, false, TEXT("CityLost")); }   // 诸侯国少一座城
	const FPersonHandle Gov = XWGovernor::GetGovernor(World, *City);
	if (Gov.IsSet())   // 打了败仗（L3d-7）：本国二级职位的人看轻守城的城主；王亲自守的看轻王（少一些）
	{
		const bool bKing = Gov == XWGovernor::GetMonarch(World, Civ);
		const float Contempt = bKing ? World.RegimeParams.LostCityKingContempt : World.RegimeParams.LostCityContempt;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FRegimeOfficeDef* HO = H != Gov && World.GetEntities().FindPerson(H) ? GetOffice(World, H) : nullptr;
			if (HO && HO->Tier == 2) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(Gov), Contempt, TEXT("CityLost")); }
		}
	}
	const FRegimeOfficeDef* O = Gov.IsSet() ? GetOffice(World, Gov) : nullptr;
	if (!O || O->Governs != EOfficeGoverns::City || (O->Pick != EOfficePick::Monarch && O->Pick != EOfficePick::Enfeoff)) { return; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	if (!Capital.IsSet() || Capital == CityHandle) { return; }
	XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("CityLost"));
	if (O->Tier == 2) { Dismiss(World, Gov, TEXT("CityLost")); }   // 二级跟着城数走；三级（封建的武将谋臣）回去还是随从
	if (World.GetCities().GetCityOf(Gov) == CityHandle) { World.GetCities().AddCitizen(Capital, Gov, World.GetEntities()); }   // 回首都，不跟着城走
}

bool AllowsSlotBuilding(const FXWWorld& World, FCityHandle CityHandle, const FBuildingDef& Def)
{
	if (Def.Slot.IsNone()) { return true; }
	const FCity* City = World.GetCities().Find(CityHandle);
	if (City && Def.Slot == TEXT("Religion"))   // 宗教格（5j）：国教现在教义的那一种，一座城只有一栋（换教义靠改建 XWDoctrineSites）
	{
		if (XWChurch::GetStateDoctrine(World, City->Civilization) != Def.SlotFor) { return false; }
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
		for (FDistrictHandle H : Ds)
		{
			const FDistrict* Di = World.GetDistricts().Find(H);
			for (const FDistrictBuilding& B : Di ? Di->Buildings : TArray<FDistrictBuilding>())
			{
				const FBuildingDef* Other = XWBuilding::Find(B.Id);
				if (Other && Other->Slot == TEXT("Religion")) { return false; }
			}
		}
		return true;
	}
	const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
	if (!Polity || Polity->Id != Def.SlotFor) { return false; }
	if (Def.Slot == TEXT("Polity")) { return true; }
	if (Def.Slot == TEXT("Domain"))   // 领地格：城主是诸侯王或贵族家主（一、二级里会世袭或分封的那几种）
	{
		const FRegimeOfficeDef* O = GetOffice(World, XWGovernor::GetGovernor(World, *City));
		return O && (O->Pick == EOfficePick::Enfeoff || O->Pick == EOfficePick::Lineage);
	}
	return false;
}

FPersonHandle PickSettler(const FXWWorld& World, FCityHandle From)
{
	const FCity* City = World.GetCities().Find(From);
	const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
	if (!Polity) { return FPersonHandle(); }
	TArray<const FRegimeOfficeDef*> Gov;
	GoverningOffices(Polity->Id, Gov);
	if (!Gov.ContainsByPredicate([](const FRegimeOfficeDef* O) { return O->Pick == EOfficePick::Lineage; })) { return FPersonHandle(); }
	const FPersonHandle Head = XWGovernor::GetGovernor(World, *City);
	TArray<FPersonHandle> Kids;
	XWKin::GetChildren(World, Head, Kids);
	FPersonHandle Best;
	int32 BestAge = -1;
	for (FPersonHandle K : Kids)   // 在这座城里、成年、没有职位的子女，最年长的
	{
		const FPerson* P = World.GetEntities().FindPerson(K);
		if (IsAdultMortal(P) && P->Civilization == City->Civilization && City->Citizens.Contains(K) && !GetOffice(World, K) && P->Age > BestAge) { Best = K; BestAge = P->Age; }
	}
	return Best;
}

void OnCityCaptured(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Attacker)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
	if (!Polity) { return; }
	FPersonHandle Lord = Attacker;   // 诸侯王自己（或他的武将谋臣）攻下的城归他的诸侯国（用户定）
	const FRegimeOfficeDef* O = GetOffice(World, Attacker);
	if (O && O->Tier == 3) { Lord = GetSuperior(World, Attacker); O = GetOffice(World, Lord); }
	if (!O || O->Pick != EOfficePick::Enfeoff) { return; }
	if (const int32 Fief = FiefOf(World, Lord); Fief != INDEX_NONE) { XWTerritory::SetControl(World, Fief, CityHandle, true, TEXT("Conquered")); }
}

EReplaceOfficerResult CanReplace(const FXWWorld& World, FPersonHandle Old, FPersonHandle New)
{
	const FPerson* OldP = World.GetEntities().FindPerson(Old);
	const FRegimeOfficeDef* Office = OldP ? GetOffice(World, Old) : nullptr;
	if (!Office || Office->Tier < 2) { return EReplaceOfficerResult::NoOffice; }
	const FPerson* NewP = World.GetEntities().FindPerson(New);
	if (!IsAdultMortal(NewP) || NewP->Civilization != OldP->Civilization || New == Old || New == World.GetRulerOf(OldP->Civilization)) { return EReplaceOfficerResult::BadPerson; }
	if (Office->Tier == 3 && World.GetCities().GetCityOf(New) != World.GetCities().GetCityOf(GetSuperior(World, Old))) { return EReplaceOfficerResult::NotInCity; }
	return EReplaceOfficerResult::Ok;
}

EReplaceOfficerResult Replace(FXWWorld& World, FPersonHandle Old, FPersonHandle New)
{
	const EReplaceOfficerResult R = CanReplace(World, Old, New);
	if (R != EReplaceOfficerResult::Ok) { return R; }
	const FName Reason(TEXT("Appointed"));
	const FCivilizationHandle Civ = World.GetEntities().FindPerson(Old)->Civilization;
	const FName Office = GetOffice(World, Old)->Office;
	const FPersonHandle Superior = GetSuperior(World, Old);
	const FCityHandle City = GovernedCity(World, Old, Civ);
	const int32 Fief = FiefOf(World, Old);
	Dismiss(World, New, Reason);
	Dismiss(World, Old, Reason);
	Appoint(World, New, Office, Superior, Reason);
	InheritSubordinates(World, Old, New);
	if (Fief != INDEX_NONE)   // 诸侯国一起交出去
	{
		XWNetwork::SetLabel(World, FNetNode::Of(Old), FiefLordKind, FNetNode::OfOrganization(Fief), false, Reason);
		XWNetwork::SetLabel(World, FNetNode::Of(New), FiefLordKind, FNetNode::OfOrganization(Fief), true, Reason);
	}
	if (City.IsSet())
	{
		MoveInto(World, New, City, Civ, Reason);
		XWGovernor::SetGovernor(World, City, New, Reason);
	}
	return EReplaceOfficerResult::Ok;
}

} // namespace XWOffices
