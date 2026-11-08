// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Oracles.h"
#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Captives.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Items.h"
#include "World/Modifiers.h"
#include "World/ReasonPool.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

// 2026-11-07（2.0 落地 D1-6、D1-7）：模板神谕、别国的座、神选整个删了，原来的实现靠 Git 兜底（a4c74e1f 之前的 Oracles.cpp，3344 行）

namespace
{
	const FName FaithKind(TEXT("Faith"));
	const FName RespectKind(TEXT("Respect"));
	const FName FearKind(TEXT("Fear"));
	const FName ResentmentKind(TEXT("Hatred"));   // 怨恨并进恨（2.0 落地 B4-4）
	const FName DispleasureKind(TEXT("Displeasure"));
	const FName BlightSource(TEXT("Oracle"));

	const FOracleParams& Params() { return XWParams::Get<FOracleParams>(); }

	const FGod* GodOf(const FXWWorld& World, FGodHandle H) { return World.GetGods().Find(H); }
	FString GodName(const FXWWorld& World, FGodHandle H) { const FGod* G = GodOf(World, H); return G ? G->Name : XWText::Str(TEXT("Oracle.God")); }

	/** 一座城的人对一位神信仰度 +、恐惧 +（目睹献上） */
	void CityTowardGod(FXWWorld& World, FCityHandle CityHandle, FGodHandle God, float Faith, float Dread, FName Reason)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !God.IsSet()) { return; }
		const TArray<FPersonHandle> Citizens = City->Citizens;   // 市民序：确定
		for (FPersonHandle H : Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			if (Dread != 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Dread"), FNetNode::Of(God), Dread, Reason); }
			if (Faith != 0.0f) { XWStances::AddFaith(World, H, God, Faith, Reason); }   // 最后加：可能改信
		}
	}

	FGodHandle OfferGod(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ)
	{
		if (C.Id.IsNone()) { return World.FindGodOf(Civ); }
		FGodHandle Found;
		World.GetGods().ForEachGod([&](FGodHandle H, const FGod& G) { if (G.Pathway == C.Id && G.IsAlive()) { Found = H; } });
		return Found;
	}

	FCommandResult Make(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}

	/** 倒下的敌人或怪物旁边（同格或相邻）有本国站着的人 */
	bool OwnPersonBeside(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsOnMap() && !P->IsIncapacitated() && World.GetGrid().GetDistance(P->TileIndex, Tile) <= 1) { return true; }
		}
		return false;
	}

	/** 手上有没有一张要献上、而且这一件 / 这个人对得上的神谕牌。保留：C1 神谕牌（88 项里的「献上」）接上；现在没有牌，一律没有 */
	bool HeldOfferWants(const FXWWorld& World, FGodHandle God, FCivilizationHandle Civ)
	{
		(void)World; (void)God; (void)Civ;
		return false;
	}

	/** 反噬（D7-5「到期：背离、警告、反噬」，C1 的牌到期也走这里）：首都减产一年、凶兆（名分 −），记编年史 */
	void Backlash(FXWWorld& World, FCivilizationHandle CivH, FGodHandle God)
	{
		const FOracleParams& P = Params();
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
		if (!World.GetEntities().FindCivilization(CivH) || !Capital.IsSet()) { return; }
		FOracleBlight& B = World.Oracles.Blights.FindOrAdd(Capital);
		B.Until = World.GetCurrentTurn() + XWParams::Get<FAgingParams>().TurnsPerYear;
		B.Percent = P.BlightPercentPerLevel;
		XWAuthority::AddLegitimacy(World, CivH, -XWParams::Get<FAuthorityParams>().LegitimacyOmen, TEXT("Omen"));   // 凶兆（神罚）
		const FString What = XWText::Fmt(TEXT("Oracle.Blight"), TEXT("Percent"), XWText::Num(P.BlightPercentPerLevel));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s backlash on %s: %s"), *GodName(World, God), *XWNetwork::GetNodeName(World, FNetNode::Of(CivH)), *What);
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::OracleBacklash;
		Entry.Civ = CivH;
		Entry.God = God;
		Entry.SubjectName = GodName(World, God);
		Entry.OtherName = What;
		Entry.Id = TEXT("Displeasure");
		Entry.Count = 1;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
}

namespace XWOracles
{

void TickYear(FXWWorld& World)
{
	const FOracleParams& P = Params();
	const FPersonHandle Hero = World.GetProtagonist();
	const FPerson* HeroP = World.GetEntities().FindPerson(Hero);
	const FGodHandle Yog = World.GetGods().FindPlayerGod();
	if (!HeroP || !Yog.IsSet()) { return; }
	const float Now = XWNetwork::Get(World, FNetNode::Of(Yog), DispleasureKind, FNetNode::Of(Hero));
	if (Now >= P.DispleasureFull)   // 长期背离：满了反噬一次、清零（Q-058）
	{
		XWNetwork::SetValue(World, FNetNode::Of(Yog), DispleasureKind, FNetNode::Of(Hero), 0.0f, TEXT("DispleasureFull"));
		Backlash(World, HeroP->Civilization, Yog);
		return;
	}
	if (Now > 0.0f) { XWNetwork::Add(World, FNetNode::Of(Yog), DispleasureKind, FNetNode::Of(Hero), -FMath::Min(Now, P.DispleasureDecayPerYear), TEXT("DispleasureFade")); }
}

FCommandResult CheckOffer(const FXWWorld& World, const FXWCommand& C)
{
	const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
	if (!Issuer) { return Make(false, TEXT("NoIssuer"), TEXT("Command.NoIssuer")); }
	const FCivilizationHandle Civ = Issuer->Civilization;
	const bool bKing = World.GetKingOf(Civ) == C.Issuer;
	const FGodHandle God = OfferGod(World, C, Civ);
	const FGod* G = GodOf(World, God);
	if (!G || !G->IsAlive()) { return Make(false, TEXT("NoGod"), TEXT("Command.OfferNoGod")); }
	if (!bKing) { return Make(false, TEXT("NotKing"), TEXT("Command.NotKing")); }   // 神选 2026-11-07 删了，只有王献
	// 献祭只在完成神谕时（用户 10-23 定「献祭就是完成神谕的过程」）
	if (!HeldOfferWants(World, God, Civ)) { return Make(false, TEXT("NoOfferOracle"), TEXT("Command.OfferNoOracle")); }
	if (C.Actor.IsSet() && C.Actor != C.Issuer)   // 主持者：王指定本国一个主信这位神的司祭
	{
		const FPerson* Host = World.GetEntities().FindPerson(C.Actor);
		if (!Host || Host->IsMonster() || !Host->IsStanding() || Host->Civilization != Civ || Host->MainGod != God || Host->Rank < ESequenceRank::Priest) { return Make(false, TEXT("BadHost"), TEXT("Command.OfferBadHost")); }
	}
	if (C.Item.IsSet())   // 首都库里的安抚物、装备
	{
		const FItemInstance* It = World.Items.Find(C.Item);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (!It || !Def || It->Where.Place != EItemPlace::City || It->Where.City != Capital) { return Make(false, TEXT("NotInCapital"), TEXT("Command.OfferNotInCapital")); }
		if (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory()) { return Make(false, TEXT("NotOfferable"), TEXT("Command.OfferNotOfferable")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	const FPerson* V = World.GetEntities().FindPerson(C.Target);
	if (!V) { return Make(false, TEXT("NoTarget"), TEXT("Command.NoTarget")); }
	if (V->bProtagonist || C.Target == C.Issuer) { return Make(false, TEXT("NotThisOne"), TEXT("Command.OfferNotThisOne")); }
	if (const FCityHandle Jail = XWCaptives::GetPrison(World, C.Target); Jail.IsSet())   // 囚（L7b）：关在本国有圣堂区的城里
	{
		const FCity* J = World.GetCities().Find(Jail);
		if (!J || J->Civilization != Civ || !World.GetDistricts().HasDistrictTypeInCity(Jail, EDistrictType::HolySite)) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	if (V->Civilization == Civ && !V->IsMonster())   // 本国的人：在有圣堂区的本国城里
	{
		const FCityHandle In = World.GetCities().GetCityOf(C.Target);
		const FCity* City = World.GetCities().Find(In);
		if (!City || City->Civilization != Civ || !World.GetDistricts().HasDistrictTypeInCity(In, EDistrictType::HolySite)) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	if (!V->IsOnMap() || !V->IsIncapacitated()) { return Make(false, TEXT("NotDowned"), TEXT("Command.OfferNotDowned")); }   // 别国的人、怪物：倒下的，本国的人在旁边
	if (!OwnPersonBeside(World, Civ, V->TileIndex)) { return Make(false, TEXT("NobodyBeside"), TEXT("Command.OfferNobodyBeside")); }
	return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
}

FCommandResult Offer(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckOffer(World, C);
	if (!R.bOk) { return R; }
	const FOracleParams& P = Params();
	const FCivilizationHandle Civ = World.GetEntities().FindPerson(C.Issuer)->Civilization;
	const FGodHandle God = OfferGod(World, C, Civ);
	FGod* G = World.GetGods().Find(God);
	const FPersonHandle King = C.Actor.IsSet() ? C.Actor : C.Issuer;   // 主持者：旁人的畏惧、尊敬、怨恨都冲着他
	if (C.Item.IsSet())   // 物：凝固的理性进那位神（犹格：回池），销毁
	{
		FItemInstance* It = World.Items.Find(C.Item);
		XWNetwork::AddCount(World, FNetNode::Of(King), FNetNode::Of(God), TEXT("Offered"), FMath::Max(1, FMath::RoundToInt(It->StoredReason)));   // 献上的理性（神注视读）
		if (!G->bIsPlayerGod) { World.GetReasonPool().MoveIntoField(G->Reason, It->StoredReason); if (World.IsPlayerControlled(Civ)) { G->ReasonFromYog += It->StoredReason; } It->StoredReason = 0.0f; }   // 走唯一入口（C1-06）
		XWItems::Destroy(World, C.Item);
	}
	else
	{
		FPerson* V = World.GetEntities().FindPerson(C.Target);
		const bool bMonster = V->IsMonster();
		const bool bOwn = V->Civilization == Civ && !bMonster;
		const bool bWilling = bOwn && XWNetwork::Get(World, FNetNode::Of(C.Target), FaithKind, FNetNode::Of(God)) >= P.WillingFaith;
		// 不心甘情愿的本国人：玩家下的先求情（递奏章，准了就不献；驳了带着 bFlag 再下一次）
		if (bOwn && !bWilling && !C.bFlag && (C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario) && World.IsPlayerControlled(Civ))
		{
			FWorldEvent E;
			E.Kind = EWorldEventKind::SacrificePlea;
			E.Civ = Civ;
			E.Person = C.Target;
			E.Other = King;
			E.God = God;
			E.Id = C.Id;
			XWEvents::Note(World, MoveTemp(E));
			R.Code = TEXT("Plea");
			R.Text = XWText::Str(TEXT("Command.OfferPlea"));
			return R;
		}
		// 逃（L7b）：求情没准（或没机会求情）的不心甘情愿的本国人，一定几率当场逃走
		if (bOwn && !bWilling && !XWCaptives::IsCaptive(World, C.Target) && XWCaptives::TryFlee(World, C.Target, Civ))
		{
			R.Code = TEXT("Fled");
			R.Text = XWText::Str(TEXT("Command.OfferFled"));
			return R;
		}
		const FCityHandle In = World.GetCities().GetCityOf(C.Target);
		if (bOwn && In.IsSet()) { CityTowardGod(World, In, God, 0.0f, World.FaithParams.OfferDread, TEXT("Sacrifice")); }   // 目睹献上的同城的人对受献的神恐惧
		if (bOwn)
		{
			const FCivilization* CivP = World.GetEntities().FindCivilization(Civ);
			for (FPersonHandle H : CivP ? CivP->People : TArray<FPersonHandle>())
			{
				const FPerson* Q = World.GetEntities().FindPerson(H);
				if (!Q || H == C.Target || H == King) { continue; }
				if (In.IsSet() && World.GetCities().GetCityOf(H) == In) { XWNetwork::Add(World, FNetNode::Of(H), FearKind, FNetNode::Of(King), P.OfferCityFear, TEXT("Sacrifice")); }
				if (Q->MainGod == God) { XWNetwork::Add(World, FNetNode::Of(H), RespectKind, FNetNode::Of(King), P.OfferBelieverRespect, TEXT("Sacrifice")); }
				else if (Q->MainGod.IsSet()) { XWNetwork::Add(World, FNetNode::Of(H), ResentmentKind, FNetNode::Of(King), P.OfferOtherResentment, TEXT("Sacrifice")); }
				if (bWilling && XWNetwork::Cares(World, H, C.Target, P.CareLine)) { XWNetwork::Add(World, FNetNode::Of(H), ResentmentKind, FNetNode::Of(King), P.OfferWillingResentment, TEXT("Sacrifice")); }
			}
		}
		// 理性全额进那位神（犹格：回池），神性消散；再按死因走死亡
		const float ReasonBefore = G->Reason;
		XWReason::ReturnAllReason(*V, World.GetReasonPool(), G->bIsPlayerGod ? nullptr : &G->Reason);
		if (!G->bIsPlayerGod && World.IsPlayerControlled(Civ)) { G->ReasonFromYog += G->Reason - ReasonBefore; }   // 扶持别的神的读数（L5c）
		World.KillPerson(C.Target, King, bWilling ? FName(TEXT("SacrificeWilling")) : FName(TEXT("Sacrifice")));
		XWNetwork::AddCount(World, FNetNode::Of(King), FNetNode::Of(God), TEXT("Offered"), FMath::Max(1, FMath::RoundToInt(G->Reason - ReasonBefore)));   // 献上的理性（神注视读）
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s offers to %s"), *XWNetwork::GetNodeName(World, FNetNode::Of(Civ)), *G->Name);
	return R;
}

float GetBlightPercent(const FXWWorld& World, FCityHandle City)
{
	const FOracleBlight* B = World.Oracles.Blights.Find(City);
	return B && B->Until > World.GetCurrentTurn() ? B->Percent : 0.0f;
}

void Serialize(FArchive& Ar, FXWOracleState& State)
{
	XWArchive::SerializeSorted(Ar, State.Blights);
}

} // namespace XWOracles

// 反噬的首都减产：效果骨架的提供方（`YieldPct.Food` / `YieldPct.Production`）
namespace
{
	void ProvideBlight(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Blight");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::City) { return; }
		const float Pct = XWOracles::GetBlightPercent(World, Target.City);
		if (Pct <= 0.0f) { return; }
		for (const TCHAR* Effect : { TEXT("YieldPct.Food"), TEXT("YieldPct.Production") })
		{
			if (!Query.Wants(FName(Effect))) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = BlightSource;
			Hit.SourceId = TEXT("Backlash");
			if (Query.bNames) { Hit.SourceName = XWText::Str(TEXT("Oracle.BlightSource")); }
			Hit.Entry.Effect = Effect;
			Hit.Entry.Value = -Pct;
		}
	}
	FXWModifierProviderRegistrar GBlightProvider(&ProvideBlight);
}
