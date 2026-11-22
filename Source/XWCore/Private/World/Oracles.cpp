// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Oracles.h"
#include "World/Ultimates.h"
#include "World/SkillResearch.h"
#include "World/PersonaTags.h"
#include "World/Network.h"
#include "World/Loyalty.h"
#include "World/Crafting.h"
#include "World/AppeasementRoll.h"
#include "World/AppeasementKinds.h"
#include "World/Adam.h"
#include "World/YogAbilities.h"
#include "Core/XWData.h"
#include "World/Era.h"
#include "World/Holdings.h"
#include "World/DivinityFlow.h"
#include "World/YogStart.h"
#include "World/Edicts.h"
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
#include "World/Governor.h"
#include "World/Pantheon.h"
#include "Core/XWLog.h"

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

	/** 犹格之国各城里主信犹格的人对犹格信仰度 +、恐惧 +（第 119 问，用户 125、126 问甲：神谕牌办成、反噬落下）；城序、市民序：确定 */
	void YogBelieversTowardYog(FXWWorld& World, FCivilizationHandle Civ, float Faith, float Dread, FName Reason)
	{
		const FGodHandle Yog = World.GetGods().FindPlayerGod();
		if (!Yog.IsSet() || !Civ.IsSet() || (Faith == 0.0f && Dread == 0.0f)) { return; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			const TArray<FPersonHandle> Citizens = City->Citizens;
			for (FPersonHandle H : Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster() || P->MainGod != Yog) { continue; }
				if (Dread != 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Dread"), FNetNode::Of(Yog), Dread, Reason); }
				if (Faith != 0.0f) { XWStances::AddFaith(World, H, Yog, Faith, Reason); }
			}
		}
	}

	FGodHandle OfferGod(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ)
	{
		if (C.Id.IsNone()) { return XWPantheon::FindGodOf(World, Civ); }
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

	/** 手上有没有一张开着、算数的项里有「献祭」的神谕牌（C1-8；献给哪位神、献什么先不限） */
	bool HeldOfferWants(const FXWWorld& World, FGodHandle God, FCivilizationHandle Civ)
	{
		(void)God;
		if (Civ != XWYogStart::FindYogCivilization(World)) { return false; }
		TArray<const FOracleCard*> Cards;
		XWOracles::GetActiveCards(World, Cards);
		for (const FOracleCard* Card : Cards)
		{
			TArray<const FOracleItemDef*> Items;
			XWOracles::GetCardItems(World, *Card, Items);
			for (const FOracleItemDef* I : Items) { for (const FString& D : I->Done) { if (D.StartsWith(TEXT("Edict:Sacrifice"))) { return true; } } }
		}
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
		YogBelieversTowardYog(World, CivH, 0.0f, World.FaithParams.BacklashDread, TEXT("OracleBacklash"));   // 第 119 问：反噬让信犹格的人恐惧（惩罚不加，用户 125 问甲）
		const FString What = XWText::Fmt(TEXT("Oracle.Blight"), TEXT("Percent"), XWText::Num(P.BlightPercentPerLevel));
		UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] %s backlash on %s: %s"), *GodName(World, God), *XWNetwork::GetNodeName(World, FNetNode::Of(CivH)), *What);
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
	if (WillBacklash(World))   // 长期背离：满了反噬一次、清零（Q-058）；神谕页的年末预告读同一个判断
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
	const bool bKing = XWGovernor::GetMonarch(World, Civ) == C.Issuer;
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
	if (const FCityHandle Jail = XWCaptives::GetPrison(World, C.Target); Jail.IsSet())   // 囚（L7b）：关在本国有祈祷殿（带「侍奉」的楼）的城里
	{
		const FCity* J = World.GetCities().Find(Jail);
		if (!J || J->Civilization != Civ || !World.GetDistricts().CityHasBuildingTag(Jail, TEXT("Serve"))) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	if (V->Civilization == Civ && !V->IsMonster())   // 本国的人：在有祈祷殿（带「侍奉」的楼）的本国城里
	{
		const FCityHandle In = World.GetCities().GetCityOf(C.Target);
		const FCity* City = World.GetCities().Find(In);
		if (!City || City->Civilization != Civ || !World.GetDistricts().CityHasBuildingTag(In, TEXT("Serve"))) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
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
		if (!G->bIsPlayerGod) { World.GetReasonPool().MoveIntoField(G->Reason, It->StoredReason); It->StoredReason = 0.0f; }   // 走唯一入口（C1-06）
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
		World.KillPerson(C.Target, King, bWilling ? FName(TEXT("SacrificeWilling")) : FName(TEXT("Sacrifice")));
		XWNetwork::AddCount(World, FNetNode::Of(King), FNetNode::Of(God), TEXT("Offered"), FMath::Max(1, FMath::RoundToInt(G->Reason - ReasonBefore)));   // 献上的理性（神注视读）
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] %s offers to %s"), *XWNetwork::GetNodeName(World, FNetNode::Of(Civ)), *G->Name);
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
	Ar << State.Cards;   // 神谕牌（2.0 落地 C1-8，存档 195）
}

// --- 神谕牌（2.0 落地 C1-8） ---------------------------------------------------------

namespace
{
	TArray<FName>& ArcanaRows() { static TArray<FName> A; return A; }
	TMap<FName, int32>& ArcanaNumbers() { static TMap<FName, int32> M; return M; }
	TArray<FOracleItemDef>& ItemRows() { static TArray<FOracleItemDef> A; return A; }
	bool& CardsLoaded() { static bool b = false; return b; }

	void LoadCards(TArray<FString>& OutErrors)
	{
		TArray<FName> Arcana;
		TMap<FName, int32> Numbers;
		FXWCsvTable A;
		if (XWData::LoadCsv(TEXT("OracleArcana.csv"), { TEXT("Id"), TEXT("Number") }, A, OutErrors))
		{
			for (int32 Row = 0; Row < A.Rows.Num(); ++Row)
			{
				const FName Id = XWData::ParseIdCell(A, Row, TEXT("Id"));
				Arcana.Add(Id);
				Numbers.Add(Id, FCString::Atoi(*A.Get(Row, A.FindColumn(TEXT("Number")))));
				XWData::Text(TEXT("OracleArcana"), Id.ToString(), TEXT("Name"), &OutErrors);
				XWData::Text(TEXT("OracleArcana"), Id.ToString(), TEXT("Voice"), &OutErrors);   // 神谕页花色悬停的味道句（C3 第 2 步）
			}
		}
		TArray<FOracleItemDef> Items;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("OracleItems.csv"), { TEXT("Id"), TEXT("Card"), TEXT("Suit"), TEXT("Done") }, T, OutErrors))
		{
			static const TSet<FName> Suits = { TEXT("Wands"), TEXT("Cups"), TEXT("Swords"), TEXT("Pentacles") };
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FOracleItemDef& D = Items.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				D.Card = XWData::ParseIdCell(T, Row, TEXT("Card"));
				D.Suit = XWData::ParseIdCell(T, Row, TEXT("Suit"));
				XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Done"))), D.Done);
				D.DisplayName = XWData::Text(TEXT("OracleItems"), D.Id.ToString(), TEXT("Name"));   // 神谕措辞先只写中文（用户 10-24），缺了不报
				if (!Arcana.Contains(D.Card)) { OutErrors.Add(T.Where(Row, TEXT("Card")) + TEXT(" not in OracleArcana.csv")); }
				if (!Suits.Contains(D.Suit)) { OutErrors.Add(T.Where(Row, TEXT("Suit")) + TEXT(" must be Wands, Cups, Swords or Pentacles")); }
				if (D.Done.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Done")) + TEXT(" must not be empty")); }
				XWData::Text(TEXT("OracleItems"), D.Id.ToString(), TEXT("How"), &OutErrors);   // 神谕页花色悬停的做法一句（C3 第 2 步）
			}
		}
		ArcanaRows() = MoveTemp(Arcana);
		ArcanaNumbers() = MoveTemp(Numbers);
		ItemRows() = MoveTemp(Items);
		CardsLoaded() = true;
	}
	FXWDataTableRegistrar GOracleCards(TEXT("OracleItems"), [](TArray<FString>& OutErrors) { LoadCards(OutErrors); });
	FXWTextRefreshRegistrar GOracleCardText([]() { for (FOracleItemDef& D : ItemRows()) { D.DisplayName = XWData::Text(TEXT("OracleItems"), D.Id.ToString(), TEXT("Name")); } });

	const TArray<FName>& Arcanas() { XWOracles::GetItems(); return ArcanaRows(); }

	/** 一张牌：抽大阿卡纳、按权重定带几个花色、只留带了办得到的项的花色；一项都办不到就重抽（最多试 22 次）；Except 那张不抽（换牌） */
	bool DrawCard(FXWWorld& World, FCivilizationHandle Civ, FName Except, FOracleCard& Out)
	{
		const FOracleParams& P = Params();
		const TArray<FName>& All = Arcanas();
		FRandomStream& Rng = World.GetRandom(EXWRandom::Oracle);
		static const FName SuitIds[] = { TEXT("Wands"), TEXT("Cups"), TEXT("Swords"), TEXT("Pentacles") };
		for (int32 Try = 0; Try < 22 && All.Num() > 0; ++Try)
		{
			const FName Arcana = All[Rng.RandRange(0, All.Num() - 1)];
			if (Arcana == Except) { continue; }
			const float W[4] = { P.SuitWeight1, P.SuitWeight2, P.SuitWeight3, P.SuitWeight4 };
			float Pick = Rng.FRandRange(0.0f, W[0] + W[1] + W[2] + W[3]);
			int32 Count = 1;
			for (int32 I = 0; I < 4; ++I) { if (Pick < W[I]) { Count = I + 1; break; } Pick -= W[I]; }
			TArray<FName> Doable;
			for (const FName Suit : SuitIds)
			{
				const FOracleItemDef* Item = ItemRows().FindByPredicate([&](const FOracleItemDef& D) { return D.Card == Arcana && D.Suit == Suit; });
				if (Item && XWOracles::IsDoable(World, Civ, *Item)) { Doable.Add(Suit); }
			}
			if (Doable.Num() == 0) { continue; }
			while (Doable.Num() > Count) { Doable.RemoveAt(Rng.RandRange(0, Doable.Num() - 1)); }
			Out.Arcana = Arcana;
			Out.Suits = MoveTemp(Doable);
			return true;
		}
		return false;
	}

	// --- 内容审核第 3 批（2026-11-12，用户 11-12 定；方案 Plans/方案草稿/内容审核/批3-神谕.md）------------------

	XWOracles::FSegmentChecker& SegmentChecker() { static XWOracles::FSegmentChecker F = nullptr; return F; }

	/** 指派专人的四件事（第 1 批；「托管给机构」办不办得到看有没有人担着） */
	const FName AssignedDuties[] = { FName(TEXT("Duty.CapitalLabor")), FName(TEXT("Duty.CapitalBuild")), FName(TEXT("Duty.Preach")), FName(TEXT("Duty.Explore")) };

	const FName StableLeafId(TEXT("Oracle.StableLeaf"));
	const FName RerollId(TEXT("Oracle.Reroll"));
	const FName GrowthId(TEXT("Oracle.Growth"));

	/** 三种新道具（道具第 6 类）：洗词条、稳定的理性之叶、四维成长；都进首都库，赏赐（GrantAppeasement）给人 */
	void AppendOracleItems(TArray<FItemDef>& Out)
	{
		auto Add = [&Out](FName Id, const TCHAR* Key, FName Category)
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Id;
			Def.DisplayName = XWText::Str(Key);
			Def.Category = Category;
			Def.Tags.Add(FName(TEXT("Giftable")));
			Def.bStorable = true;
			Def.bDroppable = true;
			Def.SlotCost = 1;
		};
		Add(RerollId, TEXT("Item.OracleReroll"), FName(TEXT("OracleGift")));
		Add(StableLeafId, TEXT("Item.OracleStableLeaf"), FName(TEXT("StableLeaf")));   // 稳定的：凝固的理性留在物上（守恒），晋升时不吃掉
		Add(GrowthId, TEXT("Item.OracleGrowth"), FName(TEXT("OracleGift")));
	}

	bool DescribeOracleItem(const FXWWorld& World, const FItemInstance& Item, const FItemDef& Def, FString& Out)
	{
		(void)World;
		if (Def.Id != GrowthId) { return false; }
		EAttribute A = EAttribute::Strength;
		XWData::FindEnumByName(Item.Subject.ToString(), &GetAttributeId, A);
		Out = XWText::Fmt(TEXT("Item.OracleGrowth.Of"), TEXT("Attr"), FText::FromString(GetAttributeName(A)));
		return true;
	}
	FXWItemKindRegistrar GOracleItems(6, &AppendOracleItems, &DescribeOracleItem);

	/** 赏赐给人时当场生效（用户 11-12 定甲）：洗词条重抽、四维成长加成长，道具用掉；稳定的理性之叶就是带着用 */
	void OnGiftItem(FXWWorld& World, const FXWCommand& C)
	{
		const FItemInstance* It = World.Items.Find(C.Item);
		if (!It || !(It->Where == FItemLocation::HeldBy(C.Target))) { return; }
		if (It->DefId == RerollId) { XWPersonaTags::Reroll(World, C.Target); XWItems::Destroy(World, C.Item); }
		else if (It->DefId == GrowthId)
		{
			EAttribute A = EAttribute::Strength;
			XWData::FindEnumByName(It->Subject.ToString(), &GetAttributeId, A);
			if (FPerson* P = World.GetEntities().FindPerson(C.Target)) { P->Attributes.Growth[(int32)A] += Params().GrowthGift; }
			XWItems::Destroy(World, C.Item);
		}
	}
	struct FGiftHook { FGiftHook() { XWEdicts::SetAfterExecute(TEXT("GrantAppeasement"), &OnGiftItem); } } GOracleGiftHook;

	/** 奖池（`OracleRewards.csv`）：一行一种，按时代四列权重 */
	struct FOracleRewardDef { FName Id; float Weight[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; };
	TArray<FOracleRewardDef>& RewardRows() { static TArray<FOracleRewardDef> A; return A; }
	bool& RewardsLoaded() { static bool b = false; return b; }
	void LoadRewards(TArray<FString>& OutErrors)
	{
		TArray<FOracleRewardDef> Out;
		FXWCsvTable T;
		static const TSet<FName> Known = { TEXT("Leaf"), TEXT("Gear"), TEXT("SkillCopy"), TEXT("Reroll"), TEXT("StableLeaf"), TEXT("Growth") };
		if (XWData::LoadCsv(TEXT("OracleRewards.csv"), { TEXT("Id"), TEXT("Ancient"), TEXT("Classical"), TEXT("Steam"), TEXT("Gods") }, T, OutErrors))
		{
			const TCHAR* Cols[] = { TEXT("Ancient"), TEXT("Classical"), TEXT("Steam"), TEXT("Gods") };
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FOracleRewardDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				if (!Known.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" must be Leaf, Gear, SkillCopy, Reroll, StableLeaf or Growth")); }
				for (int32 E = 0; E < 4; ++E) { D.Weight[E] = FMath::Max(0.0f, FCString::Atof(*T.Get(Row, T.FindColumn(Cols[E])))); }
			}
		}
		RewardRows() = MoveTemp(Out);
		RewardsLoaded() = true;
	}
	FXWDataTableRegistrar GOracleRewards(TEXT("OracleRewards"), [](TArray<FString>& OutErrors) { LoadRewards(OutErrors); });

	/** 一件理性之叶（或稳定的）：凝固的理性从犹格池划走（守恒），进首都库；池子不够就不给 */
	FName GiveLeaf(FXWWorld& World, FCityHandle Capital, FName DefId, EAppeasementTier Tier, FItemHandle& OutItem)
	{
		FItemInstance Item = XWAppeasement::MakeAtTier(DefId, Tier);
		if (World.GetReasonPool().GetAvailable() < Item.StoredReason) { return NAME_None; }
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		OutItem = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		return OutItem.IsSet() ? DefId : NAME_None;
	}

	/** 消卡时从奖池抽一件进首都库（用户 11-12 定甲：神性照给，另抽一件）；给不出（池子不够、没有可抄的）就不给。返回给了什么 */
	FName GiveReward(FXWWorld& World, FCivilizationHandle Civ, FItemHandle& OutItem)
	{
		if (!RewardsLoaded()) { TArray<FString> E; LoadRewards(E); XWData::LogErrors(TEXT("OracleRewards"), E); }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (!Capital.IsSet() || RewardRows().Num() == 0) { return NAME_None; }
		const int32 Era = FMath::Clamp((int32)XWEra::GetEra(World), 0, 3);
		FRandomStream& Stream = World.GetRandom(EXWRandom::Oracle);
		float Total = 0.0f;
		for (const FOracleRewardDef& R : RewardRows()) { Total += R.Weight[Era]; }
		if (Total <= 0.0f) { return NAME_None; }
		float Roll = Stream.FRand() * Total;
		const FOracleRewardDef* Pick = &RewardRows().Last();
		for (const FOracleRewardDef& R : RewardRows()) { Roll -= R.Weight[Era]; if (Roll <= 0.0f && R.Weight[Era] > 0.0f) { Pick = &R; break; } }
		const EAppeasementTier Tier = XWAppeasement::PickTier(Era + 1, Stream.FRand());   // 品级跟时代走：远古 1 ~ 众神 4 那一行（D7-5 第四节）
		if (Pick->Id == TEXT("Leaf"))
		{
			const TArray<FAppeasementKindDef>& Kinds = XWAppeasementKinds::GetAll();
			return Kinds.Num() > 0 ? GiveLeaf(World, Capital, Kinds[Stream.RandRange(0, Kinds.Num() - 1)].Id, Tier, OutItem) : NAME_None;
		}
		if (Pick->Id == TEXT("StableLeaf")) { return GiveLeaf(World, Capital, StableLeafId, Tier, OutItem); }
		if (Pick->Id == TEXT("Gear")) { OutItem = XWCrafting::MakeGift(World, Civ, Tier, Stream); return OutItem.IsSet() ? Pick->Id : NAME_None; }
		if (Pick->Id == TEXT("SkillCopy"))
		{
			TArray<FName> Skills;
			XWSkillResearch::GetCandidates(World, Civ, XWSkillResearch::GetResearchGrade(World, Civ), Skills);
			if (Skills.Num() > 0) { OutItem = XWSkillResearch::MakeCopy(World, Capital, Skills[Stream.RandRange(0, Skills.Num() - 1)]); }
			return OutItem.IsSet() ? Pick->Id : NAME_None;
		}
		FItemInstance Item;
		Item.DefId = Pick->Id == TEXT("Reroll") ? RerollId : GrowthId;
		if (Pick->Id == TEXT("Growth")) { Item.Subject = FName(GetAttributeId((EAttribute)Stream.RandRange(0, (int32)EAttribute::Num - 1))); }   // 哪一维抽到时定
		OutItem = XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
		return OutItem.IsSet() ? Pick->Id : NAME_None;
	}

	/** 恩赐（完成时当场发，用户 11-12 定甲）：尊敬 +、犹格送一份神性进国库（受一年的额度限制）、另从奖池抽一件进首都库 */
	void Grant(FXWWorld& World, FOracleCard& Card, FCivilizationHandle Civ)
	{
		const FOracleParams& P = Params();
		XWAuthority::AddLegitimacy(World, Civ, P.RespectDone, TEXT("OracleDone"));
		const FGodHandle Yog = World.GetGods().FindPlayerGod();
		if (FGod* God = World.GetGods().Find(Yog))
		{
			const float Tier = (float)FMath::Clamp((int32)XWEra::GetEra(World) + 1, 1, 4);
			const float Given = FMath::Min3(P.DivinityPerTier * Tier, XWDivinityFlow::GetGiftBudget(World, Yog), FMath::Max(0.0f, God->Divinity - 1.0f));
			if (Given > 0.0f)
			{
				God->Divinity -= Given;
				XWHoldings::Earn(World, FHolder::Treasury(Civ), EYieldType::Divinity, Given, TEXT("OracleDone"));
				XWDivinityFlow::NoteGiven(World, Yog, Given);
				Card.GivenDivinity = Given;   // 只记下（揭晓卡、结算屏读，7-3 甲）
			}
		}
		Card.Gift = GiveReward(World, Civ, Card.GiftItem);   // 另从奖池抽一件（内容审核第 3 批）
		UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] grace for %s: %s"), *Card.Arcana.ToString(), Card.Gift.IsNone() ? TEXT("-") : *Card.Gift.ToString());
	}

	/** 编年史记一笔（第 144 问）：办成、到期；关系事件「办成神谕，本国人尊敬王」读它 */
	void NoteCard(FXWWorld& World, const FOracleCard& Card, FCivilizationHandle Civ, EChronicleKind Kind)
	{
		if (!Civ.IsSet()) { return; }
		const FGodHandle Yog = World.GetGods().FindPlayerGod();
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Civ = Civ;
		Entry.God = Yog;
		Entry.SubjectName = GodName(World, Yog);
		Entry.OtherName = XWText::Str(*(TEXT("OracleArcana.") + Card.Arcana.ToString() + TEXT(".Name")));
		Entry.Id = Card.Arcana;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	/** 惩罚（下一次临世结算时还没完成）：尊敬 −、犹格不满 +（满了照旧在年头反噬） */
	void Punish(FXWWorld& World, FOracleCard& Card, FCivilizationHandle Civ)
	{
		const FOracleParams& P = Params();
		Card.Status = EOracleCardStatus::Failed;
		XWAuthority::AddLegitimacy(World, Civ, -P.RespectExpired, TEXT("OracleExpired"));
		const FPersonHandle Hero = World.GetProtagonist();
		const FGodHandle Yog = World.GetGods().FindPlayerGod();
		if (Yog.IsSet() && Hero.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Yog), DispleasureKind, FNetNode::Of(Hero), P.DispleasureExpired, TEXT("OracleExpired")); }
		UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] card %s not done"), *Card.Arcana.ToString());
		NoteCard(World, Card, Civ, EChronicleKind::OracleExpired);
	}

	/** 完成：记下做的是哪一项，当场发恩赐（用户 11-12 定甲）；下一次临世结算时这张只展示得了什么 */
	void MarkDone(FXWWorld& World, FOracleCard& Card, FName Item)
	{
		Card.Status = EOracleCardStatus::Done;
		Card.DoneItem = Item;
		Card.DoneTurn = World.GetCurrentTurn();
		UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] card %s done by %s"), *Card.Arcana.ToString(), *Item.ToString());
		const FCivilizationHandle YogCiv = XWYogStart::FindYogCivilization(World);
		Grant(World, Card, YogCiv);
		NoteCard(World, Card, YogCiv, EChronicleKind::OracleFulfilled);
		YogBelieversTowardYog(World, YogCiv, World.FaithParams.OracleDoneFaith, World.FaithParams.OracleDoneDread, TEXT("OracleDone"));   // 第 119 问：办成让信犹格的人更信、更畏（用户 126 问甲）
	}

	/** 还没做的牌里，算数的项对得上 Key（如 Edict:Reward、Case:Any@Act.Approve）的记完成（同时只开一张） */
	void TryFulfil(FXWWorld& World, TFunctionRef<bool(const FString& Done)> Match)
	{
		for (FOracleCard& Card : World.Oracles.Cards)
		{
			if (Card.Status != EOracleCardStatus::Active) { continue; }
			TArray<const FOracleItemDef*> Items;
			XWOracles::GetCardItems(World, Card, Items);
			for (const FOracleItemDef* I : Items)
			{
				for (const FString& D : I->Done) { if (Match(D)) { MarkDone(World, Card, I->Id); return; } }
			}
		}
	}

	/** 「Edict:<手法>[@细目]」对不对得上这道敕令（记完成与谕令单预判共用） */
	bool EdictMatches(const FString& D, FName EdictId, FName Detail)
	{
		const FString Edict = TEXT("Edict:") + EdictId.ToString();
		if (D == Edict) { return true; }
		if (!D.StartsWith(Edict + TEXT("@"))) { return false; }
		const FString Want = D.RightChop(Edict.Len() + 1);   // 「@限定」照事件的细目比（内容审核第 3 批，用户 11-12 定甲）
		const FString Det = Detail.ToString();
		if (Want == TEXT("Extort")) { return Det == TEXT("Gold") || Det == TEXT("Person") || Det == TEXT("Vassal"); }   // 以战相胁：钱、交人、称臣
		return !Detail.IsNone() && Want == Det;
	}

	void OnOracleEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Civ != XWYogStart::FindYogCivilization(World)) { return; }
		FString Key;
		switch (Event.Kind)
		{
		case EWorldEventKind::EdictIssued:
		{
			const FName Id = Event.Id, Detail = Event.Detail;
			TryFulfil(World, [Id, Detail](const FString& D) { return EdictMatches(D, Id, Detail); });
			return;
		}
		case EWorldEventKind::AdamFreed:     Key = TEXT("World:AdamFreed"); break;
		case EWorldEventKind::CityPacified:  Key = TEXT("Order:PacifyCity@") + Event.Id.ToString(); break;
		case EWorldEventKind::DutyTakenOver: Key = TEXT("Event:DutyTakenOver"); break;
		default: return;
		}
		TryFulfil(World, [&Key](const FString& D) { return D == Key; });
	}
	FXWEventListenerRegistrar GOracleListen(&OnOracleEvent, nullptr);
	struct FOraclePowerRegistrar { FOraclePowerRegistrar() { XWYogAbilities::SetPowerListener(&XWOracles::OnPowerUsed); } } GOraclePower;   // 用了权能（C2）
	/** 主角放大招就是「万门归一」（内容审核第 3 批） */
	void OnUltimateCast(FXWWorld& World, FPersonHandle Caster) { if (Caster == World.GetProtagonist()) { XWOracles::OnPowerUsed(World, TEXT("GateOfAll")); } }
	struct FOracleCastRegistrar { FOracleCastRegistrar() { XWUltimates::SetCastListener(&OnUltimateCast); } } GOracleCast;

}

int32 GetArcanaNumber(FName Arcana)
{
	GetItems();
	const int32* N = ArcanaNumbers().Find(Arcana);
	return N ? *N : INDEX_NONE;
}

const TArray<FOracleItemDef>& GetItems()
{
	if (!CardsLoaded()) { TArray<FString> E; LoadCards(E); XWData::LogErrors(TEXT("OracleItems"), E); }
	return ItemRows();
}

const FOracleItemDef* FindItem(FName Id)
{
	return GetItems().FindByPredicate([Id](const FOracleItemDef& D) { return D.Id == Id; });
}

bool IsDoable(const FXWWorld& World, FCivilizationHandle Civ, const FOracleItemDef& Item)
{
	for (const FString& D : Item.Done)   // 内容审核第 3 批：按「做了」的种现判，`L` 标记删了
	{
		if (D.StartsWith(TEXT("Edict:")))
		{
			FString Id = D.RightChop(6);
			Id.Split(TEXT("@"), &Id, nullptr);
			const FEdictDef* Def = XWEdicts::Find(FName(*Id));
			const bool bKing = Def && (Def->Route == FName(TEXT("Edict")) || Def->Route == FName(TEXT("Entry")) || Def->Route == FName(TEXT("Free")));   // 王自己下的都算：召见、召回、指派专人、考绩
			if (bKing && Def->Status.IsNone() && XWEdicts::IsUnlocked(World, Civ, *Def)) { return true; }
		}
		else if (D.StartsWith(TEXT("Case:")))
		{
			FString Act;
			D.Split(TEXT("@"), nullptr, &Act);
			if (Act.StartsWith(TEXT("Act."))) { return true; }   // 处理案的方式（CaseActions.csv）
		}
		else if (D == TEXT("Power:LookPerson") || D == TEXT("Power:Appear")) { return true; }   // 看这个人、现身（C2）：开局就有
		else if (D == TEXT("Power:GateOfAll"))   // 万门归一：主角解封了
		{
			const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
			if (Hero && !Hero->bSkillsSealed) { return true; }
		}
		else if (D.StartsWith(TEXT("Segment:")))   // 这一国有这一段（临世登记）
		{
			if (SegmentChecker() && SegmentChecker()(World, Civ, FName(*D.RightChop(8)))) { return true; }
		}
		else if (D == TEXT("World:AdamFreed"))   // 亚当还关着、到了蒸汽（11-07 定蒸汽可救）
		{
			if (World.GetEntities().FindPerson(World.Adam) && !XWAdam::IsFreed(World) && XWEra::GetEra(World) >= EEra::Steam) { return true; }
		}
		else if (D.StartsWith(TEXT("Order:PacifyCity")))   // 本国有攻下没多久、还没下令的城
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			for (FCityHandle City : Cities) { if (XWLoyalty::GetPacifyTurnsLeft(World, City) > 0) { return true; } }
		}
		else if (D == TEXT("Event:DutyTakenOver"))   // 有指派着的事（接手的机构没立时才派得了）
		{
			for (FName Duty : AssignedDuties)
			{
				TArray<FNetNode> Holders;
				XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), Duty, Holders);
				if (Holders.Num() > 0) { return true; }
			}
		}
	}
	return false;
}

void OnSegmentDone(FXWWorld& World, FName Segment)
{
	const FString Key = TEXT("Segment:") + Segment.ToString();
	TryFulfil(World, [&Key](const FString& D) { return D == Key; });
}

void SetSegmentChecker(FSegmentChecker Checker) { SegmentChecker() = Checker; }

void GetActiveCards(const FXWWorld& World, TArray<const FOracleCard*>& Out)
{
	for (const FOracleCard& C : World.Oracles.Cards) { if (C.Status == EOracleCardStatus::Active) { Out.Add(&C); } }
}

const FOracleCard* GetCurrentCard(const FXWWorld& World)
{
	const FOracleCard* Card = World.Oracles.Cards.Num() > 0 ? &World.Oracles.Cards.Last() : nullptr;
	return Card && !Card->bSettled ? Card : nullptr;
}

void GetCardItems(const FXWWorld& World, const FOracleCard& Card, TArray<const FOracleItemDef*>& Out)
{
	(void)World;   // 抽的时候判过办得到；这里再判的话，「解救亚当」「城破后怀柔」「托管给机构」做完那一下就判成办不到，永远完成不了
	for (const FOracleItemDef& D : GetItems())
	{
		if (D.Card == Card.Arcana && Card.Suits.Contains(D.Suit)) { Out.Add(&D); }
	}
}

void GetCardFaces(const FOracleCard& Card, TArray<FOracleCardFace>& Out)
{
	static const FName SuitIds[] = { TEXT("Wands"), TEXT("Cups"), TEXT("Swords"), TEXT("Pentacles") };
	for (const FName Suit : SuitIds)
	{
		FOracleCardFace& F = Out.AddDefaulted_GetRef();
		F.Suit = Suit;
		F.Item = GetItems().FindByPredicate([&](const FOracleItemDef& D) { return D.Card == Card.Arcana && D.Suit == Suit; });
		F.bLit = Card.Suits.Contains(Suit);
	}
}

void OnCourtOpened(FXWWorld& World)
{
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
	if (!Civ.IsSet()) { return; }
	const int32 CourtNo = World.Court.CourtNo;
	for (FOracleCard& Card : World.Oracles.Cards)   // 先结算上一张：没完成的给惩罚；完成的当场已发恩赐，这里只收起（用户 11-12）
	{
		if (Card.bSettled || Card.Court >= CourtNo) { continue; }
		Card.bSettled = true;
		if (Card.Status == EOracleCardStatus::Active) { Punish(World, Card, Civ); }
	}
	FOracleCard Card;   // 再抽一张；一张办得到的都没有，这次就没有神谕
	if (!DrawCard(World, Civ, NAME_None, Card)) { return; }
	Card.Court = CourtNo;
	UE_LOG(LogXWCore, Log, TEXT("[XW.Oracle] court %d draws %s (%d suits)"), CourtNo, *Card.Arcana.ToString(), Card.Suits.Num());
	World.Oracles.Cards.Add(MoveTemp(Card));
}

bool CanSwap(const FXWWorld& World, FString* OutWhy)
{
	const FOracleCard* Card = GetCurrentCard(World);
	const bool bOk = World.Court.Segment != INDEX_NONE && Card && Card->Status == EOracleCardStatus::Active && Card->Court == World.Court.CourtNo && !Card->bSwapped;
	if (!bOk && OutWhy) { *OutWhy = XWText::Str(TEXT("Command.OracleNoSwap")); }
	return bOk;
}

void Swap(FXWWorld& World)
{
	if (!CanSwap(World)) { return; }
	FOracleCard& Card = World.Oracles.Cards.Last();
	FOracleCard New;
	if (!DrawCard(World, XWYogStart::FindYogCivilization(World), Card.Arcana, New)) { return; }
	Card.Arcana = New.Arcana;
	Card.Suits = MoveTemp(New.Suits);
	Card.bSwapped = true;
}

void OnPowerUsed(FXWWorld& World, FName Power)
{
	const FString Key = TEXT("Power:") + Power.ToString();
	TryFulfil(World, [&Key](const FString& D) { return D == Key; });
}

bool WantsEdict(const FXWWorld& World, FName EdictId)
{
	const FString Key = TEXT("Edict:") + EdictId.ToString();
	TArray<const FOracleCard*> Cards;
	GetActiveCards(World, Cards);
	for (const FOracleCard* Card : Cards)
	{
		TArray<const FOracleItemDef*> Items;
		GetCardItems(World, *Card, Items);
		for (const FOracleItemDef* I : Items) { for (const FString& D : I->Done) { if (D == Key || D.StartsWith(Key + TEXT("@"))) { return true; } } }
	}
	return false;
}

void OnCaseHandled(FXWWorld& World, FName Cause, FName Action)
{
	const FString A = Action.ToString(), C = Cause.ToString();
	TryFulfil(World, [&](const FString& D)
	{
		if (!D.StartsWith(TEXT("Case:"))) { return false; }
		FString Left, Right;
		if (!D.RightChop(5).Split(TEXT("@"), &Left, &Right)) { return false; }
		return Right == A && (Left == TEXT("Any") || Left == C);
	});
}

const FOracleItemDef* WouldCompleteEdict(const FXWWorld& World, FName EdictId, FName Detail)
{
	TArray<const FOracleCard*> Cards;
	GetActiveCards(World, Cards);
	for (const FOracleCard* Card : Cards)
	{
		TArray<const FOracleItemDef*> Items;
		GetCardItems(World, *Card, Items);
		for (const FOracleItemDef* I : Items) { for (const FString& D : I->Done) { if (EdictMatches(D, EdictId, Detail)) { return I; } } }
	}
	return nullptr;
}

bool WouldCompleteCase(const FXWWorld& World, FName Cause, FName Action)
{
	const FString A = Action.ToString(), C = Cause.ToString();
	TArray<const FOracleCard*> Cards;
	GetActiveCards(World, Cards);
	for (const FOracleCard* Card : Cards)
	{
		TArray<const FOracleItemDef*> Items;
		GetCardItems(World, *Card, Items);
		for (const FOracleItemDef* I : Items)
		{
			for (const FString& D : I->Done)
			{
				FString Left, Right;
				if (D.StartsWith(TEXT("Case:")) && D.RightChop(5).Split(TEXT("@"), &Left, &Right) && Right == A && (Left == TEXT("Any") || Left == C)) { return true; }
			}
		}
	}
	return false;
}

float GetDispleasure(const FXWWorld& World)
{
	const FGodHandle Yog = World.GetGods().FindPlayerGod();
	const FPersonHandle Hero = World.GetProtagonist();
	return Yog.IsSet() && Hero.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Yog), DispleasureKind, FNetNode::Of(Hero)) : 0.0f;
}

float GetDispleasureFull()
{
	return Params().DispleasureFull;
}

bool WillBacklash(const FXWWorld& World)
{
	return GetDispleasure(World) >= Params().DispleasureFull;
}

bool GetGrace(const FXWWorld& World, const FOracleCard& Card, FOracleSettlement& Out)
{
	(void)World;
	if (Card.Status != EOracleCardStatus::Done) { return false; }
	Out = FOracleSettlement();
	Out.Card = &Card;
	Out.bDone = true;
	Out.Respect = Params().RespectDone;
	Out.Divinity = Card.GivenDivinity;   // 牌上记的实数（7-3 甲；受一年额度限制，可能比参数少）
	Out.Gift = Card.Gift;
	Out.GiftItem = Card.GiftItem;
	return true;
}

bool GetLastSettlement(const FXWWorld& World, FOracleSettlement& Out)
{
	Out = FOracleSettlement();
	const FOracleCard* Last = nullptr;
	for (const FOracleCard& Card : World.Oracles.Cards) { if (Card.bSettled && Card.Court < World.Court.CourtNo) { Last = &Card; } }
	if (!Last) { return false; }
	const FOracleParams& P = Params();
	if (GetGrace(World, *Last, Out)) { return true; }
	Out.Card = Last;
	Out.bDone = false;
	{
		Out.Respect = -P.RespectExpired;
		Out.DispleasureAdded = P.DispleasureExpired;
		Out.bBacklash = WillBacklash(World);   // 年末 TickYear 落（结算时还没落），和 TickYear 同一个判断
	}
	return true;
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
