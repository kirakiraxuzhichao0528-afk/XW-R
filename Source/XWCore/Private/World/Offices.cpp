// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Offices.h"

#include "Entity/CityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/EntityRegistry.h"
#include "World/CombatStats.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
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
			if (Office.Tier > 1)   // 长老会堂、王者大帐：本国二、三级职位给的加成 +（5h）
			{
				Hit.Entry.Value *= FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(Holder.Civilization), TEXT("OfficeEffectPct")).Percent / 100.0f);
			}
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

// ---------------------------------------------------------------------------
// 产生方式（5g）
// ---------------------------------------------------------------------------

namespace
{
	/** 身份：储君（人 → 文明，职守，一国一位；禅让制） */
	const FName HeirKind(TEXT("Heir"));
	/** 计数：储君当了几年（储君 → 文明） */
	const FName HeirYearsCounter(TEXT("HeirYears"));

	bool IsAdultMortal(const FPerson* P) { return P && !P->IsMonster() && !P->bRogue && P->Age >= XWLifeStage::GetAdultAge(); }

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

	/** 君王从首都挑一人当武将或谋臣（看他看重谁，平票看那一项四维），派去这座城当城主；首都没人就从那座城里挑 */
	FPersonHandle AppointByMonarch(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
		if (!Polity) { return FPersonHandle(); }
		const FCivilizationHandle Civ = City->Civilization;
		TArray<const FRegimeOfficeDef*> Gov;
		GoverningOffices(Polity->Id, Gov);
		if (Gov.Num() == 0) { return FPersonHandle(); }
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		auto Exclude = [&World, Civ, King](FPersonHandle H) { return H == King || HasRank(World, H, Civ); };
		TArray<FPersonHandle> Cands;
		AdultsIn(World, World.GetCities().GetCapitalOf(Civ), Exclude, Cands);
		if (Cands.Num() == 0) { AdultsIn(World, CityHandle, Exclude, Cands); }
		const FPersonHandle Pick = PickBest(World, Cands, [&World, King](FPersonHandle C, const FPerson&) { return Regard(World, King, C); }, [](const FPerson& P) { return IntStr(P); });
		const FPerson* P = World.GetEntities().FindPerson(Pick);
		if (!P) { return FPersonHandle(); }
		const FRegimeOfficeDef* Office = Gov[0];   // 他哪一项高就当哪种（武将看力量、谋臣看智力）
		for (const FRegimeOfficeDef* O : Gov) { if (Eff(*P, MainAttr(*O)) > Eff(*P, MainAttr(*Office))) { Office = O; } }
		if (!Appoint(World, Pick, Office->Office, FPersonHandle(), TEXT("Appointed"))) { return FPersonHandle(); }
		if (World.GetCities().GetCityOf(Pick) != CityHandle) { World.GetCities().AddCitizen(CityHandle, Pick, World.GetEntities()); }   // 派去那座城
		return Pick;
	}

	/** 挑城主（登记给王与城主的继承）：按这座城那一级职位的产生方式 */
	FPersonHandle PickGovernor(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRegimeDef* Polity = City ? XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity) : nullptr;
		if (!Polity) { return XWGovernor::PickSuccessor(CityHandle, World); }
		const FCivilizationHandle Civ = City->Civilization;
		const FRegimeOfficeDef* Office = nullptr;
		if (City->bIsCapital) { Office = TierOne(Polity->Id); }
		else { TArray<const FRegimeOfficeDef*> Gov; GoverningOffices(Polity->Id, Gov); Office = Gov.Num() > 0 ? Gov[0] : nullptr; }
		const EOfficePick Pick = Office ? Office->Pick : EOfficePick::Legacy;
		switch (Pick)
		{
		case EOfficePick::Capital:
		case EOfficePick::Election:
		{
			TArray<FPersonHandle> Cands;
			AdultsIn(World, CityHandle, [&World, Civ](FPersonHandle H) { return GovernedCity(World, H, Civ).IsSet(); }, Cands);
			const FPersonHandle Elected = Elect(World, Civ, Cands);
			if (Elected.IsSet() && !City->bIsCapital) { Appoint(World, Elected, Office->Office, FPersonHandle(), TEXT("Elected")); }
			return Elected;
		}
		case EOfficePick::Abdication:   // 君王死了：储君接位；没有储君照旧规则
		{
			const FPersonHandle Heir = XWNetwork::FindHolder(World, HeirKind, FNetNode::Of(Civ)).AsPerson();
			const FPerson* H = World.GetEntities().FindPerson(Heir);
			if (!IsAdultMortal(H) || H->Civilization != Civ) { return XWGovernor::PickSuccessor(CityHandle, World); }
			if (const FCityHandle Old = GovernedCity(World, Heir, Civ); Old.IsSet()) { XWGovernor::SetGovernor(World, Old, FPersonHandle(), TEXT("Abdication")); }
			Dismiss(World, Heir, TEXT("Abdication"));
			XWNetwork::SetLabel(World, FNetNode::Of(Heir), HeirKind, FNetNode::Of(Civ), false, TEXT("Abdication"));
			if (World.GetCities().GetCityOf(Heir) != CityHandle) { World.GetCities().AddCitizen(CityHandle, Heir, World.GetEntities()); }
			return Heir;
		}
		case EOfficePick::Monarch:
			return AppointByMonarch(World, CityHandle);
		default:
			return XWGovernor::PickSuccessor(CityHandle, World);
		}
	}

	struct FPickerRegistrar { FPickerRegistrar() { XWGovernor::SetGovernorPicker(&PickGovernor); } } GPicker;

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
		const FRegimeParams& P = World.RegimeParams;
		if (K->Age < P.AbdicateAge || XWNetwork::GetCount(World, FNetNode::Of(Heir), CivNode, HeirYearsCounter) < P.AbdicateHeirYears) { return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (const FCityHandle Old = GovernedCity(World, Heir, Civ); Old.IsSet()) { XWGovernor::SetGovernor(World, Old, FPersonHandle(), TEXT("Abdication")); }
		Dismiss(World, Heir, TEXT("Abdication"));
		XWNetwork::SetLabel(World, FNetNode::Of(Heir), HeirKind, CivNode, false, TEXT("Abdication"));
		if (World.GetCities().GetCityOf(Heir) != Capital) { World.GetCities().AddCitizen(Capital, Heir, World.GetEntities()); }
		XWGovernor::SetGovernor(World, Capital, Heir, TEXT("Abdication"));   // 君主跟着首都城主同步
		UE_LOG(LogTemp, Log, TEXT("[XW] %s abdicates to %s"), *K->Name, *World.GetEntities().FindPerson(Heir)->Name);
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
					AdultsIn(World, Home, [&World, Civ, Boss](FPersonHandle H) { return H == Boss || HasRank(World, H, Civ) || GetOffice(World, H) != nullptr; }, Cands);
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
		if (Gov2[0]->Pick != EOfficePick::Monarch)   // 长老议事制、旧规则：在任的城主补上管城的职位（开国者就是第一位长老）
		{
			Appoint(World, Gov, Gov2[0]->Office, FPersonHandle(), TEXT("Seated"));
			continue;
		}
		const FCivilizationHandle Civ = City->Civilization;   // 禅让制：君王派人来替（原城主留在城里当普通人）
		if (const FPersonHandle New = AppointByMonarch(World, CityHandle); New.IsSet())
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
	// 不再管城的管城二级（武将、谋臣）撤职：人数跟着城数走（用户定甲）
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
			if (O->Pick != EOfficePick::Monarch) { continue; }
			TArray<FPersonHandle> Holders;
			GetHolders(World, Civ, O->Office, Holders);
			for (FPersonHandle H : Holders) { if (!GovernedCity(World, H, Civ).IsSet()) { Dismiss(World, H, TEXT("NoCity")); } }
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
		if (!Polity) { continue; }
		const FRegimeOfficeDef* One = TierOne(Polity->Id);
		if (One && One->Pick == EOfficePick::Abdication) { TickHeir(World, Civ, *Polity); }
		TickRetinue(World, Civ, *Polity);
	}
}

void OnCityLost(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	const FCivilizationHandle Civ = City->Civilization;
	const FPersonHandle Gov = XWGovernor::GetGovernor(World, *City);
	const FRegimeOfficeDef* O = Gov.IsSet() ? GetOffice(World, Gov) : nullptr;
	if (!O || O->Pick != EOfficePick::Monarch || O->Governs != EOfficeGoverns::City) { return; }
	TArray<FCityHandle> Mine;
	World.GetCities().GetCitiesOf(Civ, Mine);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	if (!Capital.IsSet() || Capital == CityHandle) { return; }
	XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("CityLost"));
	Dismiss(World, Gov, TEXT("CityLost"));
	if (World.GetCities().GetCityOf(Gov) == CityHandle) { World.GetCities().AddCitizen(Capital, Gov, World.GetEntities()); }   // 回首都，不跟着城走
}

} // namespace XWOffices
