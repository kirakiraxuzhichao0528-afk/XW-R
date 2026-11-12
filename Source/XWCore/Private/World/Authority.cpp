// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Authority.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "World/Bonds.h"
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


	// --- 名分（2.0 落地 B7-9：正统性不另存，是本国人对王尊敬的平均，每国每回合算一次、只放内存） ----

	struct FLegitCache { const FXWWorld* World = nullptr; int32 Turn = INDEX_NONE; TMap<FCivilizationHandle, float> Values; };
	FLegitCache& LegitCache() { static FLegitCache C; return C; }

	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Chronicle) { return; }
		const FAuthorityParams& Pa = Params();
		switch ((EChronicleKind)Event.ChronicleKind)
		{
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

}


void TickTurn(FXWWorld& World)
{
	// 名分不再有即位初值（2.0 落地 B7-9）：现算，见 GetLegitimacy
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
	W.Grace += XWModifiers::Apply(World, FModifierTarget::OfPerson(Who), TEXT("PeerObedience"), 0.0f);   // 世袭荫庇制：有爵的人更听令（条件 Peer，内容审核第 5 批）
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
	// 本国人对王尊敬的平均（0 ~ 100；2.0 落地 B7-9，世界构造第十一节第 6 条）。每国每回合算一次，缓存只放内存
	FLegitCache& Cache = LegitCache();
	if (Cache.World != &World || Cache.Turn != World.GetCurrentTurn()) { Cache.World = &World; Cache.Turn = World.GetCurrentTurn(); Cache.Values.Reset(); }
	if (const float* Hit = Cache.Values.Find(Civ)) { return *Hit; }
	const FPersonHandle King = World.GetRulerOf(Civ);
	float Value = 0.0f;
	if (King.IsSet())
	{
		TArray<FPersonHandle> People;
		CivPeople(World, Civ, King, People);
		float Sum = 0.0f;
		for (FPersonHandle H : People) { Sum += XWBonds::GetEffective(World, H, TEXT("Respect"), King); }
		Value = People.Num() > 0 ? Sum / People.Num() : 50.0f;   // 一国只有王一个人：算中间
	}
	Cache.Values.Add(Civ, Value);
	return Value;
}

void AddLegitimacy(FXWWorld& World, FCivilizationHandle Civ, float Amount, FName Reason)
{
	// 加减名分 = 加减本国每个人对王的尊敬（2.0 落地 B7-9：没有能直接加减的名分了）
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet() || Amount == 0.0f) { return; }
	TArray<FPersonHandle> People;
	CivPeople(World, Civ, King, People);
	for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), Amount, Reason); }
	LegitCache().Turn = INDEX_NONE;
}

void TickYear(FXWWorld& World)
{
	// 歌者舞台、大剧院（效果 KingRespectPerYear，B5 楼表）：每年让本城的人对王尊敬 + 这么多（2.0 落地 B7-9，取代传颂点数）
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定
	for (FCityHandle C : Cities)
	{
		const FCity* City = World.GetCities().Find(C);
		const float Amount = City ? XWModifiers::Apply(World, FModifierTarget::OfCity(C), TEXT("KingRespectPerYear"), 0.0f) : 0.0f;
		const FPersonHandle King = City ? World.GetRulerOf(City->Civilization) : FPersonHandle();
		if (Amount <= 0.0f || !King.IsSet()) { continue; }
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && H != King && P->Civilization == City->Civilization) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), Amount, TEXT("BardStage")); }
		}
	}
	LegitCache().Turn = INDEX_NONE;
}


} // namespace XWAuthority
