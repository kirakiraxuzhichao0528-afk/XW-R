// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Authority.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "World/Bonds.h"
#include "World/Church.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWAuthority
{
namespace
{
	const FAuthorityParams& Params() { return XWParams::Get<FAuthorityParams>(); }


	// --- 名分 -----------------------------------------------------------------

	bool HasLegitimacy(const FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(King), FNetNode::Of(Civ));
		return Tie && Tie->Values.ContainsByPredicate([](const FRelationValue& V) { return V.Kind == TEXT("Legitimacy"); });
	}

	/** 即位的名分：之前没人坐过 = 开国；上一位王是近亲 = 血亲继位；不然是别人继位 */
	float SuccessionLegitimacy(const FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		const FAuthorityParams& Pa = Params();
		TArray<FNetNode> Before;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), TEXT("Legitimacy"), Before);
		FPersonHandle Last;
		int32 LastTurn = -1;
		for (const FNetNode& N : Before)
		{
			const FPersonHandle H = N.AsPerson();
			if (!H.IsSet() || H == King) { continue; }
			const FRelationTie* Tie = XWNetwork::FindTie(World, N, FNetNode::Of(Civ));
			if (Tie && (Tie->LastTurn > LastTurn || (Tie->LastTurn == LastTurn && H < Last))) { Last = H; LastTurn = Tie->LastTurn; }
		}
		if (!Last.IsSet()) { return Pa.LegitimacyFounding; }
		return XWKin::IsCloseKin(World, Last, King) ? Pa.LegitimacyKin : Pa.LegitimacyOther;
	}

	void EnsureLegitimacy(FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		if (!King.IsSet() || !Civ.IsSet() || HasLegitimacy(World, King, Civ)) { return; }
		XWNetwork::SetValue(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ), SuccessionLegitimacy(World, King, Civ), TEXT("Succession"));
	}

	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Chronicle) { return; }
		const FAuthorityParams& Pa = Params();
		switch ((EChronicleKind)Event.ChronicleKind)
		{
		case EChronicleKind::KingChanged: EnsureLegitimacy(World, Event.Person, Event.Civ); break;   // 即位（律令时开国者当王，名分接着他当领头人时的）
		case EChronicleKind::OracleFulfilled: if (Event.Count > 0) { AddLegitimacy(World, Event.Civ, Pa.LegitimacyOraclePerTier * Event.Count, TEXT("OracleFulfilled")); } break;   // Count = 档位（主线；支线 0）
		case EChronicleKind::OracleExpired: if (Event.Count > 0) { AddLegitimacy(World, Event.Civ, -Pa.LegitimacyOraclePerTier * Event.Count, TEXT("OracleExpired")); } break;   // 违背神谕
		default: break;
		}
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr);

	/** 本国活着的人（王除外，注册表序） */
	void CivPeople(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except, TArray<FPersonHandle>& Out)
	{
		TArray<FPersonHandle> All;
		World.GetEntities().GetAllPeople(All);
		for (FPersonHandle H : All)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && P->Civilization == Civ && H != Except) { Out.Add(H); }
		}
	}

	// --- 传颂 -----------------------------------------------------------------

	/** AI 的王：名分不够就传颂自己（同攻下的城 AI 自己挑怀柔镇压，直接按规则办；AI 的王不花精力） */
	void AIAcclaim(FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			if (World.IsPlayerControlled(Civ)) { continue; }
			const FPersonHandle King = World.GetRulerOf(Civ);
			if (!King.IsSet() || GetLegitimacy(World, Civ) >= Params().AcclaimAILegitimacyBelow || !CanAcclaim(World, Civ, King)) { continue; }
			Acclaim(World, Civ, King);
		}
	}
}


void TickTurn(FXWWorld& World)
{

	// 名分：领头人、王还没记过的补初值（律令前的领头人按开国算）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs) { EnsureLegitimacy(World, World.GetRulerOf(Civ), Civ); }

	// 传颂点数入账（L3a-3）
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const float Amount = City ? GetCityAcclaim(World, CityHandle) : 0.0f;
		if (Amount > 0.0f) { World.Authority.Acclaim.FindOrAdd(City->Civilization) += Amount; }
	}
	AIAcclaim(World);
}

// --- 威望与名分 ---------------------------------------------------------------

FKingRegard GetRegard(const FXWWorld& World, FPersonHandle Who, FPersonHandle King)
{
	FKingRegard R;
	if (!Who.IsSet() || !King.IsSet() || Who == King) { return R; }
	const FAuthorityParams& Pa = Params();
	auto Feel = [&](const TCHAR* Kind) { return XWBonds::GetEffective(World, Who, Kind, King); };
	R.Grace = FMath::Clamp(FMath::Max(Pa.GraceRespect * Feel(TEXT("Respect")) + Pa.GraceAffection * Feel(TEXT("Affection")) + Pa.GraceGratitude * Feel(TEXT("Gratitude")), Feel(TEXT("Love"))), 0.0f, 100.0f);
	R.Dread = FMath::Clamp(Feel(TEXT("Fear")) - Pa.DreadContempt * Feel(TEXT("Contempt")), 0.0f, 100.0f);
	R.Hate = FMath::Clamp(XWBonds::GetHate(World, Who, King), 0.0f, 100.0f);
	return R;
}

FWillParts GetWillParts(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ)
{
	FWillParts W;
	const FAuthorityParams& Pa = XWParams::Get<FAuthorityParams>();
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet() || King == Who) { return W; }
	const FNetNode Me = FNetNode::Of(Who);
	const FKingRegard R = GetRegard(World, Who, King);
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	W.Grace = R.Grace;
	W.Dread = Pa.WillDread * R.Dread;
	W.Hate = R.Hate;
	W.Legitimacy = Pa.WillLegitimacy * (GetLegitimacy(World, Civ) - 50.0f);
	W.Loyalty = Pa.WillLoyalty * (XWNetwork::Get(World, Me, TEXT("Loyalty"), FNetNode::Of(King)) - Pa.WillLoyaltyBase);
	W.Faith = Pa.WillFaith * ((C && C->PrimaryGod.IsSet() ? XWNetwork::Get(World, Me, TEXT("Faith"), FNetNode::Of(C->PrimaryGod)) : 0.0f) - Pa.WillFaithBase);
	if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Leverage"), Me)) { W.Leverage = Pa.WillLeverage; }   // 王握着他的把柄
	if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Hostage"), Me)) { W.Hostage = Pa.WillHostage; }   // 王扣着他最在乎的人（以情为质，L6）
	W.Favor = Pa.WillFavorOwed * XWNetwork::GetCount(World, Me, FNetNode::Of(King), TEXT("FavorOwed"));   // 王欠他的人情（讨价还价写的）
	{
		TArray<FCityHandle> Mine;   // 欠饷（L4-5）：本国各城欠他几回合
		World.GetCities().GetCitiesOf(Civ, Mine);
		int32 Owed = 0;
		for (FCityHandle H : Mine) { Owed += XWNetwork::GetCount(World, Me, FNetNode::Of(H), TEXT("Arrears")); }
		W.Arrears = FMath::Min(Pa.WillArrearsMax, Pa.WillArrears * Owed);
	}
	if (const FPersonHandle Head = XWChurch::GetSectHead(World, XWChurch::GetSect(World, Who)); Head.IsSet() && Head != Who && Head != King)   // 教会（L8c6-9）
	{
		const FKingRegard HR = GetRegard(World, Head, King);
		const bool bTrustsHead = XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(Head)) > XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(King));
		W.Church = Pa.WillChurch * (HR.Grace - HR.Hate) * (bTrustsHead ? 2.0f : 1.0f);
	}
	return W;
}

float GetWill(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ)
{
	return GetWillParts(World, Who, Civ).Sum();
}

FKingRegard GetAverageRegard(const FXWWorld& World, FCivilizationHandle Civ)
{
	FKingRegard Sum;
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet()) { return Sum; }
	TArray<FPersonHandle> People;
	CivPeople(World, Civ, King, People);
	if (People.Num() == 0) { return Sum; }
	for (FPersonHandle H : People)
	{
		const FKingRegard R = GetRegard(World, H, King);
		Sum.Grace += R.Grace;
		Sum.Dread += R.Dread;
		Sum.Hate += R.Hate;
	}
	Sum.Grace /= People.Num();
	Sum.Dread /= People.Num();
	Sum.Hate /= People.Num();
	return Sum;
}

float GetLegitimacy(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet()) { return 0.0f; }
	return HasLegitimacy(World, King, Civ) ? XWNetwork::Get(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ)) : SuccessionLegitimacy(World, King, Civ);
}

void AddLegitimacy(FXWWorld& World, FCivilizationHandle Civ, float Amount, FName Reason)
{
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet() || Amount == 0.0f) { return; }
	EnsureLegitimacy(World, King, Civ);
	XWNetwork::Add(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ), Amount, Reason);
}

void TickYear(FXWWorld& World)
{
	const FAuthorityParams& Pa = Params();
	if (Pa.LegitimacyYearStep <= 0.0f) { return; }
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!King.IsSet()) { continue; }
		const float Off = GetLegitimacy(World, Civ) - 50.0f;
		if (FMath::IsNearlyZero(Off)) { continue; }
		const FName Kind = Off > 0.0f ? FName(TEXT("Respect")) : FName(TEXT("Contempt"));   // 名分高被敬重，低被看不起
		const float Amount = FMath::Abs(Off) / Pa.LegitimacyYearStep;
		TArray<FPersonHandle> People;
		CivPeople(World, Civ, King, People);
		for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), Kind, FNetNode::Of(King), Amount, TEXT("Legitimacy")); }
	}
}

// --- 传颂 ---------------------------------------------------------------------

float GetAcclaim(const FXWWorld& World, FCivilizationHandle Civ)
{
	const float* A = World.Authority.Acclaim.Find(Civ);
	return A ? *A : 0.0f;
}

float GetCityAcclaim(const FXWWorld& World, FCityHandle City)
{
	return FMath::Max(0.0f, XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("Acclaim"), 0.0f));
}

bool CanAcclaim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target, FString* OutWhy)
{
	const FPerson* P = World.GetEntities().FindPerson(Target);
	if (!P || P->IsMonster() || P->Civilization != Civ)
	{
		if (OutWhy) { *OutWhy = XWText::Str(TEXT("Command.AcclaimNotOurs")); }
		return false;
	}
	if (GetAcclaim(World, Civ) < Params().AcclaimCost)
	{
		if (OutWhy) { *OutWhy = XWText::Fmt(TEXT("Command.AcclaimNotEnough"), TEXT("Have"), XWText::Int(FMath::FloorToInt(GetAcclaim(World, Civ))), TEXT("Need"), XWText::Int(FMath::CeilToInt(Params().AcclaimCost))); }
		return false;
	}
	return true;
}

bool Acclaim(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target)
{
	if (!CanAcclaim(World, Civ, Target)) { return false; }
	const FAuthorityParams& Pa = Params();
	World.Authority.Acclaim.FindOrAdd(Civ) -= Pa.AcclaimCost;
	if (Target == World.GetRulerOf(Civ))
	{
		AddLegitimacy(World, Civ, Pa.AcclaimLegitimacy, TEXT("Acclaim"));   // 传颂王的事迹
		return true;
	}
	TArray<FPersonHandle> People;
	CivPeople(World, Civ, Target, People);
	for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(Target), Pa.AcclaimRespect, TEXT("Acclaim")); }   // 声望 = 大家对他的尊敬
	return true;
}

} // namespace XWAuthority
