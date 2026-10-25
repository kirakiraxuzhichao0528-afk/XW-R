// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Relations.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Network.h"
#include "World/XWWorld.h"
#include "World/Modifiers.h"

namespace XWRelations
{

namespace
{
	/** 不看文明关系的那部分敌我（怪物、失控者、无文明的人）；返回 true 表示已经有结论 */
	bool ResolveWithoutRelations(const FPerson& A, const FPerson& B, bool& bOutHostile)
	{
		if (A.IsMonster() || B.IsMonster()) { bOutHostile = !(A.IsMonster() && B.IsMonster()); return true; }
		if (A.Civilization.IsSet() && B.Civilization.IsSet())
		{
			if (A.Civilization == B.Civilization) { bOutHostile = false; return true; }
			return false;   // 不同文明：看关系
		}
		if (A.Civilization.IsSet() || B.Civilization.IsSet()) { bOutHostile = true; return true; }   // 有文明对无文明：照旧敌对
		bOutHostile = !(A.MainGod.IsSet() && A.MainGod == B.MainGod);
		return true;
	}
}

EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return EDiplomaticState::Peace; }
	const FDiplomaticTie* Tie = FindTie(Entities, A, B);
	return Tie && Tie->State < (uint8)EDiplomaticState::Num ? (EDiplomaticState)Tie->State : EDiplomaticState::Peace;
}

const FDiplomaticTie* FindTie(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return nullptr; }
	const FCivilization* Civ = Entities.FindCivilization(A);
	return Civ ? Civ->Relations.Find(B) : nullptr;
}

EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(World.GetEntities(), A, B);
}

bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(Entities, A, B) == EDiplomaticState::War;
}

bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(A, B, bHostile)) { return bHostile; }
	return IsAtWar(Entities, A.Civilization, B.Civilization);
}

bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B)
{
	return AreHostile(World.GetEntities(), A, B);
}

bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(Viewer, Other, bHostile)) { return bHostile; }
	return GetState(Entities, Viewer.Civilization, Other.Civilization) != EDiplomaticState::Peace;   // 交战与戒备都挡
}

namespace
{
	/** 记账类在关系网络里是哪一种（种类表 RelationKinds.csv 的 Nation 行；剧情按正负分两种） */
	FName OpinionKindOf(EOpinionSource Kind, bool bNegative)
	{
		switch (Kind)
		{
		case EOpinionSource::WarOnUs:          return TEXT("WarOnUs");
		case EOpinionSource::WarOnOthers:      return TEXT("WarOnOthers");
		case EOpinionSource::TookOurCities:    return TEXT("TookOurCities");
		case EOpinionSource::MadePeace:        return TEXT("MadePeace");
		case EOpinionSource::TradedWithUs:     return TEXT("TradedWithUs");
		case EOpinionSource::BrokeDeal:        return TEXT("BrokeDeal");
		case EOpinionSource::DemandedFromUs:   return TEXT("DemandedFromUs");
		case EOpinionSource::RejectedDemand:   return TEXT("RejectedDemand");
		case EOpinionSource::LiberatedOurCity: return TEXT("LiberatedOurCity");
		case EOpinionSource::Story:            return bNegative ? TEXT("StoryBad") : TEXT("StoryGood");
		case EOpinionSource::GiftedUs:         return TEXT("GiftedUs");
		case EOpinionSource::Slandered:        return TEXT("Slandered");
		case EOpinionSource::PlotExposed:      return TEXT("PlotExposed");
		case EOpinionSource::BetrayedAlliance: return TEXT("BetrayedAlliance");
		case EOpinionSource::MarriageTie: return TEXT("MarriageTie");
		case EOpinionSource::Aided: return TEXT("Aided");
		case EOpinionSource::Taught: return TEXT("Taught");
		case EOpinionSource::Embargoed: return TEXT("Embargoed");
		case EOpinionSource::LoanUnpaid: return TEXT("LoanUnpaid");
		case EOpinionSource::Bloodline: return TEXT("Bloodline");
		case EOpinionSource::HeldCaptives: return TEXT("HeldCaptives");
		case EOpinionSource::Pillaged: return TEXT("Pillaged");
		case EOpinionSource::Massacred: return TEXT("Massacred");
		default:                               return NAME_None;
		}
	}

	/** 这一种算加还是算减（种类表的 Group：Grievance 算减） */
	float OpinionSign(FName Kind)
	{
		const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
		return Def && Def->Group == FName(TEXT("Grievance")) ? -1.0f : 1.0f;
	}
}

void AddOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind, float Value)
{
	if (!World.GetEntities().FindCivilization(From) || !Toward.IsSet() || From == Toward || Kind >= EOpinionSource::AtWar || Value == 0.0f) { return; }
	const FName NetKind = OpinionKindOf(Kind, Value < 0.0f);
	const FNetNode Me = FNetNode::Of(From), Other = FNetNode::Of(Toward);
	const float Now = XWNetwork::Get(World, Me, NetKind, Other);
	const float Next = FMath::Clamp(Now + Value * OpinionSign(NetKind), 0.0f, World.DiplomacyParams.OpinionLimit);
	if (Next != Now) { XWNetwork::Add(World, Me, NetKind, Other, Next - Now, NetKind); }   // 事由就是这一类
}

float GetOpinionRecord(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind)
{
	if (Kind >= EOpinionSource::AtWar) { return 0.0f; }
	const FNetNode Me = FNetNode::Of(From), Other = FNetNode::Of(Toward);
	if (Kind == EOpinionSource::Story)
	{
		return XWNetwork::Get(World, Me, TEXT("StoryGood"), Other) - XWNetwork::Get(World, Me, TEXT("StoryBad"), Other);
	}
	const FName NetKind = OpinionKindOf(Kind, false);
	return XWNetwork::Get(World, Me, NetKind, Other) * OpinionSign(NetKind);
}

} // namespace XWRelations

namespace
{
	/** 加成条件「在交战」（骨架-效果，2026-10-19）：这个文明正和任何一国交战；由文明关系登记 */
	bool RelationsCondAtWar(const FXWWorld& World, const FModifierTarget& Subject, FName)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Other : Civs)
		{
			if (Other != Subject.Civ && XWRelations::IsAtWar(World.GetEntities(), Subject.Civ, Other)) { return true; }
		}
		return false;
	}

	FXWModifierConditionRegistrar GRelationsAtWarCond(TEXT("AtWar"), &RelationsCondAtWar, ModifierRangeBit(EModifierScope::Civ), false);
}
