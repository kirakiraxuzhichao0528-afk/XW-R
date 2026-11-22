// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令的检查、执行与结算（第一版落地 L3b；表、过审在 Edicts.cpp）

#include "World/Edicts.h"
#include "World/YogStart.h"
#include "World/EdictsShared.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Diplomacy.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Market.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Oracles.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Captives.h"
#include "World/Bonds.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWDiag.h"

namespace XWEdicts
{
using namespace Shared;

namespace
{
	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key) { return Make(false, Code, XWText::Str(Key)); }
	FCommandResult FailText(const TCHAR* Code, const FString& Text) { return Make(false, Code, Text); }

	/** 一年几回合（冷却、谋划期限、年号按年算） */
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 本国活着的人（不是怪物） */
	const FPerson* OwnPerson(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && P->Civilization == Civ ? P : nullptr;
	}

	/** 一国的王手下宠臣有几个 */
	int32 CountFavorites(const FXWWorld& World, FPersonHandle King)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King));
		if (!Book) { return 0; }
		int32 N = 0;
		for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Favorite")) && World.GetEntities().FindPerson(T.Target.AsPerson())) { ++N; } }
		return N;
	}

	/** 同僚：本国二级职位的人（注册表序） */
	void Officials(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except, TArray<FPersonHandle>& Out)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		for (FPersonHandle H : C->People)
		{
			const FOfficeDef* Office = H != Except && World.GetEntities().FindPerson(H) ? XWOffices::GetOffice(World, H) : nullptr;
			if (Office && XWOffices::IsKingLevel(*Office)) { Out.Add(H); }
		}
	}

	/** 一群人对某人某种情感加减 */
	void AddFrom(FXWWorld& World, const TArray<FPersonHandle>& From, FName Kind, FPersonHandle To, float Delta, FName Reason)
	{
		for (FPersonHandle H : From) { if (H != To) { XWNetwork::Add(World, FNetNode::Of(H), Kind, FNetNode::Of(To), Delta, Reason); } }
	}

	/** 发一条敕令的世界事件 */
	void Note(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FName Id, FPersonHandle Person, FPersonHandle Other = FPersonHandle(),
		FCivilizationHandle OtherCiv = FCivilizationHandle(), FCityHandle City = FCityHandle(), int32 Count = 0, float Amount = 0.0f, FName Detail = NAME_None)
	{
		FWorldEvent E;
		E.Detail = Detail;
		E.Kind = Kind;
		E.Civ = Civ;
		E.Id = Id;
		E.Person = Person;
		E.Other = Other;
		E.OtherCiv = OtherCiv;
		E.City = City;
		E.Count = Count;
		E.Amount = Amount;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 敕令的细目（内容审核第 3 批，用户 11-12 定甲）：任官是被换下的人那个官职（总督先认）；宣战是战争目标（`Ids[0]`，`WarGoals.csv`）；别的空着 */
	FName DetailOf(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		if (Def.Verb == ECommandVerb::ReplaceOfficer && C.People.Num() > 0)
		{
			TArray<const FOfficeDef*> Offices;
			XWOffices::GetOffices(World, C.People[0], Offices);
			for (const FOfficeDef* O : Offices) { if (O && O->Line == EOfficeLine::Governor) { return O->Id; } }
			return Offices.Num() > 0 && Offices[0] ? Offices[0]->Id : NAME_None;
		}
		if (Def.Id == TEXT("DeclareWar") && C.Ids.Num() > 0) { return C.Ids[0]; }
		return NAME_None;
	}

	/** 对两个人下的敕令（成全与拆散，第一版落地 L6）：Target 是一个，People[0] 是另一个 */
	bool IsPairEdict(FName Id) { return Id == TEXT("PermitMarriage") || Id == TEXT("ForbidMarriage") || Id == TEXT("Separate") || Id == TEXT("Mediate"); }   // 调解（L8c5t）也是两个人

	/** 拆散的流放地（2026-10-26 用户定：拆散改成流放或贬斥其中一方）：本国离另一方最远的城（不是他现在住的、也不是另一方住的） */
	FCityHandle ExileCity(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who, FPersonHandle Partner)
	{
		const FPerson* P = World.GetEntities().FindPerson(Partner);
		const FCity* Near = World.GetCities().Find(World.GetCities().GetCityOf(Partner));
		const int32 From = Near ? Near->CenterTile : (P && P->IsOnMap() ? P->TileIndex : INDEX_NONE);
		const FCityHandle Mine = World.GetCities().GetCityOf(Who), Theirs = World.GetCities().GetCityOf(Partner);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		FCityHandle Best;
		int32 BestD = -1;
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C || H == Mine || H == Theirs) { continue; }
			const int32 D = From == INDEX_NONE ? 0 : World.GetGrid().GetDistance(C->CenterTile, From);
			if (D > BestD || (D == BestD && H < Best)) { BestD = D; Best = H; }
		}
		return Best;
	}

	/** 这道敕令的对象落在世界事件的哪几栏 */
	void Subjects(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FPersonHandle& OutPerson, FPersonHandle& OutOther, FCivilizationHandle& OutCiv, FCityHandle& OutCity)
	{
		OutPerson = C.Target;
		OutOther = FPersonHandle();
		OutCiv = C.TargetCiv;
		OutCity = C.City.IsSet() ? C.City : C.TargetCity;
		if (Def.Verb == ECommandVerb::ReplaceOfficer)   // 任免：Person = 被撤的人，Other = 换上的人
		{
			OutPerson = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
			OutOther = C.Target;
		}
		if (IsPairEdict(Def.Id)) { OutOther = C.People.Num() > 0 ? C.People[0] : FPersonHandle(); }   // 成全与拆散（L6）：两个人
		if (const FPerson* T = World.GetEntities().FindPerson(OutPerson); T && !OutCiv.IsSet() && T->Civilization != CivOfIssuer(World, C)) { OutCiv = T->Civilization; }
		if (const FCity* City = World.GetCities().Find(OutCity); City && !OutCiv.IsSet()) { OutCiv = City->Civilization; }
	}

	void BreakSpares(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Subject);

	/** 下令的是犹格之国的王（主角）（召见的次数只管这一国，C1-7） */
	bool IsYogKing(const FXWWorld& World, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		return Civ.IsSet() && Civ == XWYogStart::FindYogCivilization(World);
	}

	int32 YearOf(const FXWWorld& World) { return (World.GetCurrentTurn() - 1) / FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 他和这一国开着的某卷突发案有关：负责人、递奏章的人、主题里的人（直接读文书骨架的案与奏章记录） */
	bool InSuddenCase(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who)
	{
		if (!Who.IsSet()) { return false; }
		for (const FDocCase& Case : World.Documents.Cases)
		{
			if (!Case.IsOpen() || !Case.bSudden || Case.bWithheld || Case.Civ != Civ) { continue; }
			if (Case.Owner == Who || Case.Subject == FNetNode::Of(Who)) { return true; }
			for (int32 Id : Case.Memorials)
			{
				const FMemorial* M = World.Memorials.List.FindByPredicate([Id](const FMemorial& X) { return X.Id == Id; });
				if (M && (M->Author == Who || M->Subject == Who)) { return true; }
			}
		}
		return false;
	}

	/** 下令那一刻：记冷却、扣金币、过审的后果（施压、强行、许诺）、发「下了敕令」 */
	void PayIssued(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FEdictParams& P = Params();
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		World.Edicts.Civs.FindOrAdd(Civ).LastIssued.Add(Def.Id, World.GetCurrentTurn());
		if (UsesCourt(World, Def, C)) { ++World.Court.EdictsUsed; }   // 占这次临世一次（C1-6）
		if (Def.Id == TEXT("Summon") && IsYogKing(World, C))   // 召见的次数（C1-7）
		{
			if (World.Court.Segment != INDEX_NONE) { ++World.Court.SummonsUsed; }
			else
			{
				const int32 Year = YearOf(World);
				if (World.Court.SummonYear != Year) { World.Court.SummonYear = Year; World.Court.SummonsThisYear = 0; }
				World.Court.SummonsThisYear += 1 + C.People.Num();   // 按人数算，一起召见的同在一个小空间（用户 11-12）
			}
		}
		if (Def.Gold > 0.0f) { XWHoldings::Spend(World, FHolder::Treasury(Civ), EYieldType::Gold, Def.Gold, Def.Id); }

		if (NeedsReview(World, Def, C))
		{
			const FEdictReviewResult R = Review(World, Civ, Def, C);
			for (const FEdictVote& V : R.Votes)
			{
				const FNetNode Who = FNetNode::Of(V.Person);
				if (C.Review == (uint8)EEdictReviewMode::Pressure)   // 施压：所有审的人对王的恩都降
				{
					XWNetwork::Add(World, Who, TEXT("Respect"), FNetNode::Of(King), -P.PressureRespect, TEXT("EdictPressure"));
					XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.PressureResentment, TEXT("EdictPressure"));
				}
				if (!R.bPassed && !V.bYes) { XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.ForceResentment, TEXT("EdictForced")); }
				if (C.Promises.Contains(V.Person))   // 许诺换票：记承诺、写一份文书
				{
					XWNetwork::AddCount(World, Who, FNetNode::Of(King), TEXT("PromiseRest"));
					FDocument Doc;
					Doc.Kind = TEXT("EdictPromise");
					Doc.Speaker = FNetNode::Of(King);
					Doc.Audience.Add(Who);
					FDocFact Fact;
					Fact.Key = TEXT("PromiseGold");
					Fact.About = Who;
					Fact.TrueValue = P.PromiseGold;
					Fact.StatedValue = P.PromiseGold;
					Doc.Facts.Add(Fact);
					Doc.Said.Source = EWordingSource::Template;
					Doc.Said.Key = TEXT("Edicts.PromiseSaid");
					Doc.bPinned = true;
					FEdictPromise& Promise = World.Edicts.Promises.AddDefaulted_GetRef();
					Promise.Civ = Civ;
					Promise.Person = V.Person;
					Promise.Amount = P.PromiseGold;
					Promise.Deadline = World.GetCurrentTurn() + P.PromiseTurns;
					Promise.Document = XWDocs::Write(World, MoveTemp(Doc));
				}
			}
			if (!R.bPassed)   // 强行颁布被驳的敕令：伤名分
			{
				XWAuthority::AddLegitimacy(World, Civ, -R.ForcePenalty, TEXT("ForcedEdict"));
				Note(World, EWorldEventKind::EdictForced, Civ, Def.Id, King, FPersonHandle(), FCivilizationHandle(), FCityHandle(), 0, R.ForcePenalty);
			}
		}
		if (Def.bHarms && C.Target.IsSet()) { BreakSpares(World, Civ, C.Target); }   // 答应过保他的（L3d-4）
		FPersonHandle Person, Other;
		FCivilizationHandle OtherCiv;
		FCityHandle City;
		Subjects(World, Def, C, Person, Other, OtherCiv, City);
		Note(World, EWorldEventKind::EdictIssued, Civ, Def.Id, C.Actor.IsSet() ? C.Actor : Person, Other, OtherCiv, City, (int32)GetSuit(World, Def), GetPips(Def), DetailOf(World, Def, C));   // 是哪张小阿卡纳（神谕记点读它，L8c5t）；细目（内容审核第 3 批）
	}

	/** 办成：发「敕令办成」（人际按 `EdictDone.<敕令>` 写情感） */
	void NoteDone(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, int32 Count)
	{
		FPersonHandle Person, Other;
		FCivilizationHandle OtherCiv;
		FCityHandle City;
		Subjects(World, Def, C, Person, Other, OtherCiv, City);
		Note(World, EWorldEventKind::EdictDone, CivOfIssuer(World, C), Def.Id, Person, Other, OtherCiv, City, Count);
	}

	/** 解锁、冷却、金币、过审（下原指令的敕令和新敕令都走这一段） */
	FCommandResult CheckCommon(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		if (!Def.Status.IsNone()) { return FailText(TEXT("EdictPending"), XWText::Fmt(TEXT("Command.EdictPending"), TEXT("Step"), FText::FromName(Def.Status))); }
		if (Def.Id == TEXT("Summon") && IsYogKing(World, C))   // 召见（2.0 落地 C1-7）：临世里 SummonsPerCourt 次；临世之间每年 SummonsPerYear 位，只召见突发案有关的人
		{
			if (World.Court.Segment != INDEX_NONE)
			{
				if (World.Court.SummonsUsed >= Params().SummonsPerCourt) { return Fail(TEXT("SummonsOut"), TEXT("Command.SummonsOut")); }
			}
			else
			{
				if (!InSuddenCase(World, CivOfIssuer(World, C), C.Target)) { return Fail(TEXT("SummonNotNow"), TEXT("Command.SummonNotNow")); }
				for (FPersonHandle P : C.People) { if (!InSuddenCase(World, CivOfIssuer(World, C), P)) { return Fail(TEXT("SummonNotNow"), TEXT("Command.SummonNotNow")); } }   // 一起召见的每一位都要和突发案有关
				const int32 Year = YearOf(World);
				const int32 Used = World.Court.SummonYear == Year ? World.Court.SummonsThisYear : 0;
				if (Used + 1 + C.People.Num() > Params().SummonsPerYear) { return Fail(TEXT("SummonsOut"), TEXT("Command.SummonsOut")); }   // 每年至多三位（用户 11-12，原来两位）
			}
		}
		if (UsesCourt(World, Def, C))   // 犹格之国：只在临世里下、一次临世 CourtUses 道（2.0 落地 C1-6；用户 11-08：临世之间不能下敕令）
		{
			if (World.Court.Segment == INDEX_NONE) { return Fail(TEXT("EdictNotInCourt"), TEXT("Command.EdictNotInCourt")); }   // 直接读世界的临世一段（敕令 L3 不往上调临世 L5）
			if (World.Court.EdictsUsed >= Params().CourtUses) { return Fail(TEXT("EdictUsesOut"), TEXT("Command.EdictUsesOut")); }
		}
		if (!IsUnlocked(World, Civ, Def)) { return Fail(TEXT("EdictLocked"), TEXT("Command.EdictLocked")); }
		if (const int32 Left = GetCooldownLeft(World, Civ, Def); Left > 0) { return FailText(TEXT("EdictCooldown"), XWText::Fmt(TEXT("Command.EdictCooldown"), TEXT("Turns"), XWText::Int(Left))); }
		if (Def.Gold > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < Def.Gold) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		if (NeedsReview(World, Def, C))
		{
			const FEdictReviewResult R = Review(World, Civ, Def, C);
			if (!R.bPassed && C.Review != (uint8)EEdictReviewMode::Force)
			{
				FString Against;
				for (const FEdictVote& V : R.Votes)
				{
					if (V.bYes) { continue; }
					const FPerson* P = World.GetEntities().FindPerson(V.Person);
					if (P) { Against += (Against.IsEmpty() ? TEXT("") : TEXT(" ")) + FString::Printf(TEXT("%s(%.0f)"), *P->Name, V.Will); }
				}
				return FailText(TEXT("EdictRejected"), XWText::Fmt(TEXT("Command.EdictRejected"), TEXT("Yes"), XWText::Int(R.Yes), TEXT("No"), XWText::Int(R.No), TEXT("Against"), FText::FromString(Against)));
			}
		}
		return Ok();
	}

	// --- 指令层的关卡：下原指令的敕令 + 基础敕令对所有文明卡动词（用户定 N1 乙） ---------------

	bool GateCheck(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		const FEdictDef* Def = FindByVerb(C.Verb);
		if (!Def) { return true; }
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		if (Def->bGateAll && !IsUnlocked(World, Civ, *Def)) { OutFail = Fail(TEXT("EdictLocked"), TEXT("Command.EdictLocked")); return false; }
		if (!IsKingEdict(World, C)) { return true; }
		const FCommandResult R = CheckCommon(World, *Def, C);
		if (!R.bOk) { OutFail = R; return false; }
		return true;
	}

	void GatePaid(FXWWorld& World, const FXWCommand& C)
	{
		const FEdictDef* Def = FindByVerb(C.Verb);
		if (!Def || !IsKingEdict(World, C)) { return; }
		PayIssued(World, *Def, C);
		NoteDone(World, *Def, C, 1);   // 原指令已经执行完
	}

	FXWCommandGateRegistrar GGate(&GateCheck, &GatePaid);

	// --- 许诺（L3b-5）-----------------------------------------------------------

	/** 违约：信任降、怨恨升、名分降（过审许诺过期没赏、保他的人被下了坏事敕令） */
	void BreakPromise(FXWWorld& World, const FEdictPromise& Promise, FName Reason)
	{
		const FEdictParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Promise.Civ);
		if (World.GetEntities().FindPerson(Promise.Person) && King.IsSet())
		{
			const FNetNode Who = FNetNode::Of(Promise.Person);
			XWNetwork::AddCount(World, Who, FNetNode::Of(King), TEXT("PromiseRest"), -XWNetwork::GetCount(World, Who, FNetNode::Of(King), TEXT("PromiseRest")));
			XWNetwork::Add(World, Who, TEXT("Trust"), FNetNode::Of(King), -P.BrokenTrust, Reason);
			XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.BrokenResentment, Reason);
			XWAuthority::AddLegitimacy(World, Promise.Civ, -P.BrokenLegitimacy, Reason);
		}
		if (Promise.Document != INDEX_NONE) { XWDocs::SetPinned(World, Promise.Document, false); }
	}

	/** 对 Subject 下了坏事敕令：保他的承诺全违约（L3d-4） */
	void BreakSpares(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Subject)
	{
		for (int32 I = World.Edicts.Promises.Num() - 1; I >= 0; --I)
		{
			const FEdictPromise Promise = World.Edicts.Promises[I];
			if (Promise.Civ != Civ || !Promise.Spared.IsSet() || Promise.Spared != Subject) { continue; }
			BreakPromise(World, Promise, TEXT("SpareBroken"));
			World.Edicts.Promises.RemoveAt(I);
		}
	}

	/** 赏了他：期限内的许诺兑现 */
	void KeepPromise(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FEdictParams& P = Params();
		const int32 I = World.Edicts.Promises.IndexOfByPredicate([&](const FEdictPromise& X) { return X.Civ == Civ && X.Person == Person && !X.Spared.IsSet(); });
		if (I == INDEX_NONE) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(King), TEXT("PromiseRest"), -1);
		XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Gratitude"), FNetNode::Of(King), P.KeptGratitude, TEXT("PromiseKept"));
		if (World.Edicts.Promises[I].Document != INDEX_NONE) { XWDocs::SetPinned(World, World.Edicts.Promises[I].Document, false); }
		World.Edicts.Promises.RemoveAt(I);
	}

	/** 敕令「营建」要插的那一项 */
	FCityPlanItem PlanItemOf(const FXWCommand& C)
	{
		FCityPlanItem I;
		I.Kind = C.Slot >= 0 && C.Slot < (int32)ECityPlanKind::Num ? (ECityPlanKind)C.Slot : ECityPlanKind::Num;
		I.Id = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
		I.Tile = I.Kind == ECityPlanKind::Building ? INDEX_NONE : C.Tile;
		return I;
	}

	/** 赏赐、收买的钱从哪出：bFlag = 王的内帑（他的个人持有，第一版落地 L4-3），否则国库 */
	FHolder PayerOf(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C)
	{
		return C.bFlag ? FHolder::OfPerson(World.GetRulerOf(Civ)) : FHolder::Treasury(Civ);
	}

	// --- 内容审核第 1 批（2026-11-12；方案 DevDocs/5-Flow/Plans/方案草稿/内容审核/批1-敕令.md）-----------------

	/** 指派专人的四件事：关系网络「职守」（人 → 本国，一种一位） */
	const FName DutyKinds[] = { FName(TEXT("Duty.CapitalLabor")), FName(TEXT("Duty.CapitalBuild")), FName(TEXT("Duty.Preach")), FName(TEXT("Duty.Explore")),
		FName(TEXT("Duty.FoundCity")), FName(TEXT("Duty.Trial")), FName(TEXT("Duty.Rescue")) };   // 建城、闯神迹、救人（两个入口梳理 T2，第 172、184 ~ 186 问）
	const FName PromoteFirstKind(TEXT("PromoteFirst"));

	bool IsDutyKind(FName Id) { for (FName D : DutyKinds) { if (D == Id) { return true; } } return false; }
	/** 首都派工、首都营建要人在首都 */
	bool IsCapitalDuty(FName Id) { return Id == DutyKinds[0] || Id == DutyKinds[1]; }

	/** 能兼的（方案第四节，用户 11-12）：首都派工 + 首都营建；在外的几件（传教、探索、建城、闯神迹、救人）之间 */
	bool DutiesCompatible(FName A, FName B) { return A != B && IsCapitalDuty(A) == IsCapitalDuty(B); }

	FCommandResult CheckAssignDuty(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C)
	{
		const FName Duty = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
		if (!IsDutyKind(Duty)) { return Fail(TEXT("BadDuty"), TEXT("Command.EdictBadDuty")); }
		if (XWInstitutions::IsDutyTakenOver(World, Civ, Duty)) { return Fail(TEXT("DutyTakenOver"), TEXT("Command.EdictDutyTakenOver")); }
		const FPerson* P = OwnPerson(World, Civ, C.Target);
		if (!P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || C.Target == World.GetRulerOf(Civ)) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(World, C.Target, Offices);
		for (const FOfficeDef* O : Offices)
		{
			if (O->Line == EOfficeLine::Military || O->Line == EOfficeLine::Envoy) { return Fail(TEXT("DutyAway"), TEXT("Command.EdictDutyAway")); }   // 武官、使节常年在外
			if (O->Line == EOfficeLine::Governor && IsCapitalDuty(Duty)) { return Fail(TEXT("DutyAway"), TEXT("Command.EdictDutyAway")); }   // 别的城的总督管不了首都
		}
		if (IsCapitalDuty(Duty) && World.GetCities().GetCityOf(C.Target) != World.GetCities().GetCapitalOf(Civ)) { return Fail(TEXT("DutyNotInCapital"), TEXT("Command.EdictDutyNotInCapital")); }
		for (FName Held : DutyKinds)
		{
			if (!XWNetwork::HasLabel(World, FNetNode::Of(C.Target), Held, FNetNode::Of(Civ))) { continue; }
			if (Held == Duty) { return Fail(TEXT("AlreadyDuty"), TEXT("Command.EdictAlreadyDuty")); }
			if (!DutiesCompatible(Held, Duty)) { return Fail(TEXT("DutyClash"), TEXT("Command.EdictDutyClash")); }
		}
		return Ok();
	}

	/** 差事的目标是哪道敕令：密谋丑闻、采买、巡察一事的目标带后缀（Scandal.Expose、Purchase.<货>、InspectCase.<案号>） */
	FName EdictOfGoal(FName Goal)
	{
		const FString G = Goal.ToString();
		if (G.StartsWith(TEXT("Scandal."))) { return TEXT("Scandal"); }
		if (G.StartsWith(TEXT("Purchase."))) { return TEXT("Purchase"); }
		if (G.StartsWith(TEXT("InspectCase."))) { return TEXT("InspectCase"); }
		return Goal;
	}

	/** 本国的故人（故人档案里有、人已经不在了） */
	const FDeceasedRecord* OwnDeceased(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FDeceasedRecord* R = World.Deceased.Find(H);
		return R && R->Civ == Civ && !World.GetEntities().FindPerson(H) ? R : nullptr;
	}

	/** 关在本国（黯影地牢）的本国人 */
	bool IsOwnPrisoner(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPerson* P = OwnPerson(World, Civ, H);
		return P && XWCaptives::IsCaptive(World, H) && XWCaptives::GetCaptor(World, H) == Civ;
	}

	/** 考绩出档（用户 11-12 定甲：教区署按记录出档，王照准或逐个改）：查出过贪污的罢官；最近几年办的差事办成按评价 1 ~ 4 分、办砸扣分，分够升一品、小于 0 罢官，其余留任 */
	FName ProposeEvaluation(const FXWWorld& World, FPersonHandle Person)
	{
		const FEdictParams& P = Params();
		if (XWRevenue::GetExposed(World, Person) > 0.0f) { return TEXT("Dismiss"); }
		const int32 Since = World.GetCurrentTurn() - FMath::CeilToInt(P.EvaluateYears * TurnsPerYear(World));
		float Score = 0.0f;
		for (const FErrand& E : World.Errands.List)
		{
			if (E.Leader != Person || E.EndTurn < Since || E.Status == EErrandStatus::Active) { continue; }
			Score += E.Status == EErrandStatus::Succeeded ? (float)((int32)E.Grade + 1) : -P.EvaluateFailPenalty;
		}
		return Score >= P.EvaluateUpScore ? FName(TEXT("Up")) : Score < 0.0f ? FName(TEXT("Dismiss")) : FName(TEXT("Keep"));
	}

	/** 升一品：同一个机构里品高一级、还有空位的官（没有就留在原位） */
	bool PromoteOneGrade(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FOfficeDef* Now = XWOffices::GetOffice(World, Person);
		if (!Now) { return false; }
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (O.Institution != Now->Institution || O.Line != Now->Line || O.Grade != Now->Grade - 1) { continue; }
			if (XWOffices::CanAppointOffice(World, Civ, Person, O.Id) != EAppointOfficeResult::Ok) { continue; }
			XWOffices::DismissFrom(World, Person, Now->Id, TEXT("Evaluated"));
			XWOffices::AppointOffice(World, Civ, Person, O.Id);
			return true;
		}
		return false;
	}

	/** 降一品：同一个机构、同一线里品低一级、还有空位的官（没有就留在原位；内容审核第 4 批） */
	bool DemoteOneGrade(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
	{
		const FOfficeDef* Now = XWOffices::GetOffice(World, Person);
		if (!Now) { return false; }
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (O.Institution != Now->Institution || O.Line != Now->Line || O.Grade != Now->Grade + 1) { continue; }
			if (XWOffices::CanAppointOffice(World, Civ, Person, O.Id) != EAppointOfficeResult::Ok) { continue; }
			XWOffices::DismissFrom(World, Person, Now->Id, TEXT("Evaluated"));
			XWOffices::AppointOffice(World, Civ, Person, O.Id);
			return true;
		}
		return false;
	}

	/** 教区署每年考绩（内容审核第 4 批）：三品以下的官照第 1 批的评分出档，升一品、留、降一品，当场生效；主事对本党宽一档；被降的人记恨主事 */
	void EvaluateDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)Count;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		const int32 DoerFaction = XWFactions::FindFactionOf(World, Doer);
		const TArray<FPersonHandle> People = C->People;
		for (FPersonHandle H : People)
		{
			const FOfficeDef* Now = H != Doer ? XWOffices::GetOffice(World, H) : nullptr;
			if (!Now || Now->Grade <= 3) { continue; }   // 三品以上不碰（一品最高）
			FName Verdict = ProposeEvaluation(World, H);
			if (Verdict == TEXT("Dismiss") && DoerFaction != INDEX_NONE && XWFactions::FindFactionOf(World, H) == DoerFaction) { Verdict = TEXT("Keep"); }   // 本党宽一档
			if (Verdict == TEXT("Up")) { PromoteOneGrade(World, Civ, H); XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalGood")); }
			else if (Verdict == TEXT("Dismiss"))
			{
				DemoteOneGrade(World, Civ, H);
				XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalPoor"));
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Doer), Params().EvaluateDemoteHatred, TEXT("Evaluated"));
			}
			else { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalFair")); }
		}
	}

	/** 戒律署审案（内容审核第 4 批）：黯影地牢里三品以下的本国人自己判——主事恨他的续关一年，其余放出，查出过贪的罚俸；三品以上留给王 */
	void TrialsDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)Count;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		TArray<FPersonHandle> Held;
		for (FPersonHandle H : C->People) { if (IsOwnPrisoner(World, Civ, H)) { Held.Add(H); } }
		for (FPersonHandle H : Held)
		{
			const FOfficeDef* O = XWOffices::GetOffice(World, H);
			if (O && O->Grade <= 3) { continue; }   // 死刑和三品以上拟罪进案卷等临世（用户 11-08）：案的事由随第 2 批
			if (XWNetwork::Get(World, FNetNode::Of(Doer), TEXT("Hatred"), FNetNode::Of(H)) >= Params().TrialGrudgeLine) { continue; }   // 主事恨他：判重一档，续关
			XWCaptives::Free(World, H, TEXT("Tried"), XWCaptives::GetPrison(World, H));
			if (XWRevenue::GetExposed(World, H) > 0.0f && !XWRevenue::IsDocked(World, H)) { XWRevenue::DockPay(World, H); }
		}
	}

	/** 黯影圣典每年监视（内容审核第 4 批）：对王恨最高的几个本国人（朋党头领先），照敕令「监视」派人。
	 *  走职守的同一条路（两个入口梳理 T8）：王授权、主事经手（Delegate），不占临世次数；照常过检查与听令，不施压、不强行，被拒了今年就少办一件 */
	void WatchDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!C || !King.IsSet()) { return; }
		TArray<TPair<FPersonHandle, float>> Suspects;
		for (FPersonHandle H : C->People)
		{
			if (H == King || H == Doer || !World.GetEntities().FindPerson(H)) { continue; }
			const float Hate = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King));
			const int32 Faction = XWFactions::FindFactionOf(World, H);
			const bool bHead = Faction != INDEX_NONE && XWFactions::GetHead(World, Faction) == H;
			if (Hate > 0.0f || bHead) { Suspects.Emplace(H, Hate + (bHead ? 100.0f : 0.0f)); }
		}
		Algo::StableSortBy(Suspects, [](const TPair<FPersonHandle, float>& X) { return -X.Value; });
		int32 Sent = 0;
		for (const TPair<FPersonHandle, float>& S : Suspects)
		{
			if (Sent >= FMath::Max(1, Count)) { break; }
			FXWCommand W;
			W.Verb = ECommandVerb::IssueEdict;
			W.Id = TEXT("Watch");
			W.Issuer = King;
			W.Actor = Doer;
			W.Delegate = Doer;   // 经手人：不占临世的次数（XWEdicts::UsesCourt）
			W.Target = S.Key;
			W.Source = World.IsPlayerControlled(Civ) ? ECommandSource::Player : ECommandSource::Rule;
			if (!XWEdicts::Check(World, W).bOk) { continue; }   // 过不了检查、听令没过：这一个今年不监视
			if (XWEdicts::Execute(World, W).bOk) { ++Sent; }
		}
	}

	struct FDutyRegistrarK4Edicts
	{
		FDutyRegistrarK4Edicts()
		{
			XWInstitutions::RegisterDuty(TEXT("Duty.Evaluate"), &EvaluateDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.Trials"), &TrialsDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.Watch"), &WatchDuty);
		}
	} GDutyRegistrarK4Edicts;

	/**
	 * 国策的两条（内容审核第 5 批）：一族连罪制——下狱、处死、罢官的人，家里的成年人对王怕 +、恨 +，一起罚俸一年；
	 * 勤务考核制——差事过了期限没办成，承办的人罚俸一年
	 */
	void OnPolicyEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::EdictIssued && (Event.Id == TEXT("Imprison") || Event.Id == TEXT("Execute") || Event.Id == TEXT("Dismiss")) && Event.Person.IsSet()
			&& XWModifiers::Apply(World, FModifierTarget::OfCiv(Event.Civ), TEXT("GuiltByAssociation"), 0.0f) > 0.0f)
		{
			const FPersonHandle King = World.GetRulerOf(Event.Civ);
			TArray<FPersonHandle> Kin;
			XWFamily::GetFamilyMembers(World, XWFamily::GetFamily(World, Event.Person), Kin);
			for (FPersonHandle H : Kin)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Event.Person || H == King || P->Civilization != Event.Civ || !XWLifeStage::IsAdult(*P)) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Fear"), FNetNode::Of(King), Params().GuiltFear, TEXT("GuiltByAssociation"));
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King), Params().GuiltHatred, TEXT("GuiltByAssociation"));
				if (!XWRevenue::IsDocked(World, H)) { XWRevenue::DockPay(World, H); }
			}
		}
		else if (Event.Kind == EWorldEventKind::ErrandEnded && Event.Amount < 0.0f)
		{
			const FErrand* E = World.Errands.List.FindByPredicate([&Event](const FErrand& X) { return X.Id == Event.Count; });
			const FPerson* Leader = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
			if (!E || !Leader || E->Status != EErrandStatus::Failed || World.GetCurrentTurn() < E->Deadline) { return; }   // 只认到期没办成的
			if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Leader->Civilization), TEXT("OverduePenalty"), 0.0f) > 0.0f && !XWRevenue::IsDocked(World, E->Leader)) { XWRevenue::DockPay(World, E->Leader); }
		}
	}
	FXWEventListenerRegistrar GPolicyEvents(&OnPolicyEvent, nullptr);

	// --- 新敕令：对象检查 --------------------------------------------------------

	FCommandResult CheckTarget(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FEdictParams& P = Params();
		const FPerson* Target = World.GetEntities().FindPerson(C.Target);
		const FPerson* Own = OwnPerson(World, Civ, C.Target);
		const FName Id = Def.Id;
		if (Def.Target == EEdictTarget::Person && !Target) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (Def.Target == EEdictTarget::City && !World.GetCities().Find(C.TargetCity)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (Def.Target == EEdictTarget::PersonOrCiv && !Target && !World.GetEntities().FindCivilization(C.TargetCiv)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }

		// 赏罚：对象是本国的人，不是主角
		if (Def.Class == EEdictClass::Reward)
		{
			if (!Own || Own->bProtagonist) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
			if (Id == TEXT("Reward"))
			{
				const float Gold = C.Slot == 1 ? P.RewardLarge : P.RewardSmall;
				if (XWHoldings::Get(World, PayerOf(World, Civ, C), EYieldType::Gold) < Gold) { return Fail(TEXT("NotEnoughGold"), C.bFlag ? TEXT("Command.EdictNoPrivyGold") : TEXT("Command.EdictNoGold")); }
			}
			if (Id == TEXT("GrantAppeasement"))   // 赐物：首都库里的安抚物或装备（L4-3）
			{
				const FItemInstance* It = World.Items.Find(C.Item);
				const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
				const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
				const bool bGiftable = ItemDef && (ItemDef->Category == XWItems::GetAppeasementCategory() || ItemDef->Category == XWItems::GetEquipmentCategory() || ItemDef->Tags.Contains(FName(TEXT("Giftable"))));   // 神谕的新道具（内容审核第 3 批）带 Giftable
				if (!bGiftable || !(It->Where == FItemLocation::InCity(Capital))) { return Fail(TEXT("NoItem"), TEXT("Command.EdictNoAppeasement")); }
			}
			if (Id == TEXT("DockPay") && XWRevenue::GetSalary(World, C.Target) <= 0.0f) { return Fail(TEXT("NoSalary"), TEXT("Command.EdictNoSalary")); }   // 罚俸（L4-5）：他领着俸
			if (Id == TEXT("Recover") && XWRevenue::GetExposed(World, C.Target) <= 0.0f) { return Fail(TEXT("NothingExposed"), TEXT("Command.EdictNothingExposed")); }   // 追缴（L4-4）：巡查查出过他贪
			if (Id == TEXT("Favor"))
			{
				if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyFavorite"), TEXT("Command.EdictAlreadyFavorite")); }
				if (C.Target == King) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
				if (CountFavorites(World, King) >= P.FavoriteMax) { return Fail(TEXT("FavoriteFull"), TEXT("Command.EdictFavoriteFull")); }
			}
			if (Id == TEXT("Unfavor") && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target))) { return Fail(TEXT("NotFavorite"), TEXT("Command.EdictNotFavorite")); }
			if (Id == TEXT("Demote") || Id == TEXT("Dismiss"))   // 罢官（2.0 落地 C1-6）同降职：他得有官
			{
				const FOfficeDef* Office = XWOffices::GetOffice(World, C.Target);
				if (!Office) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); }
			}
			if (Id == TEXT("Execute") && C.Target == King) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
			if ((Id == TEXT("PromotePeer") || Id == TEXT("DemotePeer")) && !XWOffices::CanChangePeerage(World, Civ, C.Target, Id == TEXT("PromotePeer") ? 1 : -1)) { return Fail(TEXT("NoPeerage"), TEXT("Command.EdictNoPeerage")); }   // 晋爵、削爵（2.0 落地 B7-5）
			if (Id == TEXT("Enfeoff") && !XWOffices::CanEnfeoffTo(World, C.TargetCity, C.Target)) { return Fail(TEXT("CannotEnfeoff"), TEXT("Command.EdictCannotEnfeoff")); }   // 分封（L3d-2）
			if (Id == TEXT("GrantHereditary"))   // 准世袭（内容审核第 2 批，用户 11-12 定甲）：他有爵、还不世袭
			{
				if (XWOffices::GetTitleRank(World, C.Target) <= 0) { return Fail(TEXT("NotPeer"), TEXT("Command.EdictNotPeer")); }
				if (XWOffices::IsHereditary(World, C.Target)) { return Fail(TEXT("AlreadyHereditary"), TEXT("Command.EdictAlreadyHereditary")); }
			}
			if ((Id == TEXT("ConfirmFiefHeir") || Id == TEXT("ReassignFief")) && !XWOffices::CanInheritFief(World, C.TargetCity, C.Target)) { return Fail(TEXT("CannotInherit"), TEXT("Command.EdictCannotInherit")); }   // 袭爵（袭爵与封地上限，用户 11-11）
			if (Id == TEXT("GrantSecretMemorial"))   // 特许密折（L3c-3）：同时最多几个耳目
			{
				if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyEyes"), TEXT("Command.EdictAlreadyEyes")); }
				int32 Eyes = 0;
				if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Eyes")) && World.GetEntities().FindPerson(T.Target.AsPerson())) { ++Eyes; } } }
				if (Eyes >= XWParams::Get<FMemorialParams>().EyesMax) { return Fail(TEXT("EyesFull"), TEXT("Command.EdictEyesFull")); }
			}
		}
		if (IsPairEdict(Id))   // 成全与拆散（L6）：另一个也是本国的人
		{
			const FPersonHandle B = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
			const FPerson* Other = OwnPerson(World, Civ, B);
			if (!Other || Other->bProtagonist || B == C.Target) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
			const bool bLovers = XWNetwork::HasLabel(World, FNetNode::Of(C.Target), TEXT("Lover"), FNetNode::Of(B));
			if (Id == TEXT("PermitMarriage"))   // 准婚：婚俗挡着的恋人，别的都能结
			{
				FName Why;
				if (!bLovers) { return Fail(TEXT("NotLovers"), TEXT("Command.EdictNotLovers")); }
				if (XWRomance::CustomAllows(World, C.Target, B)) { return Fail(TEXT("NotForbidden"), TEXT("Command.EdictNotForbidden")); }
				if (!XWFamily::CanMarry(World, C.Target, B, &Why, /*bIgnoreCustom*/ true)) { return FailText(TEXT("CannotMarry"), XWText::Str(*(FString(TEXT("Command.Marry")) + Why.ToString()))); }
			}
			if (Id == TEXT("ForbidMarriage") && XWNetwork::HasLabel(World, FNetNode::Of(C.Target), TEXT("MarriageBanned"), FNetNode::Of(B))) { return Fail(TEXT("AlreadyBanned"), TEXT("Command.EdictAlreadyBanned")); }
			if (Id == TEXT("Mediate"))   // 调解（L8c5t）：两人之间有一边的仇恨或怨恨到线
			{
				auto Feud = [&World](FPersonHandle X, FPersonHandle Y) { return XWBonds::GetHate(World, X, Y); };   // 恨他多少（L9c 关系网络 D 组）
				if (FMath::Max(Feud(C.Target, B), Feud(B, C.Target)) < P.MediateFeud) { return Fail(TEXT("NoFeud"), TEXT("Command.EdictNoFeud")); }
			}
			if (Id == TEXT("Separate"))   // 拆散：Slot 0 流放、1 贬斥对象（另一方不动）
			{
				if (!bLovers) { return Fail(TEXT("NotLovers"), TEXT("Command.EdictNotLovers")); }
				if (C.Slot == 1 && !XWOffices::GetOffice(World, C.Target)) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); }
				if (C.Slot != 1 && !ExileCity(World, Civ, C.Target, B).IsSet()) { return Fail(TEXT("NoExile"), TEXT("Command.EdictNoExileCity")); }
			}
		}
		if (Id == TEXT("ReleaseHostage") && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Hostage"), FNetNode::Of(C.Target))) { return Fail(TEXT("NotHostage"), TEXT("Command.EdictNotHostage")); }   // 放了人质（L6）
		if (XWPacts::Handles(Id)) { return XWPacts::Check(World, Id, C, Civ); }   // 外交的盟约（第一版落地 L7a）：对方的王当场按估价答
		if (XWCaptives::Handles(Id)) { return XWCaptives::Check(World, Id, C, Civ); }   // 囚的处置、下狱、劫掠、屠城（第一版落地 L7b）
		if (Id == TEXT("AdoptPlan") && !XWCityPlans::FindProposed(World, C.TargetCity)) { return Fail(TEXT("NoProposal"), TEXT("Command.EdictNoPlanProposal")); }   // 采纳营建献策（L4-8）
		if (Id == TEXT("Construct"))   // 营建：本国分城的规划插一项到最前（Slot 种类 0 区域 · 1 建筑 · 2 神迹，Ids[0] 是什么，Tile 哪一格）
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ || City->bIsCapital) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (!XWCityPlans::IsKnown(PlanItemOf(C))) { return Fail(TEXT("BadPlanItem"), TEXT("Command.EdictBadPlanItem")); }
		}
		if (Id == TEXT("Remission") && !XWRevenue::CanGrantRemission(World, Civ, C.TargetCity)) { return Fail(TEXT("CannotRemit"), TEXT("Command.EdictCannotRemit")); }   // 减免（L4-2）
		// --- 内容审核第 1 批 ---
		if (Id == TEXT("AssignDuty")) { return CheckAssignDuty(World, Civ, C); }   // 指派专人：不占次数（汇总第 42 条）
		if (Id == TEXT("MoveFief") && !XWOffices::CanMoveFief(World, Civ, C.Target, C.TargetCity)) { return Fail(TEXT("CannotMoveFief"), TEXT("Command.EdictCannotMoveFief")); }   // 改封
		if (Id == TEXT("PosthumousPeer"))   // 追授爵位：本国的故人，Slot = 几等，比追授过的高
		{
			const FDeceasedRecord* R = OwnDeceased(World, Civ, C.Target);
			if (!R) { return Fail(TEXT("NotDeceased"), TEXT("Command.EdictNotDeceased")); }
			if (C.Slot < 1 || C.Slot > 5 || C.Slot <= (int32)R->PosthumousRank) { return Fail(TEXT("BadRank"), TEXT("Command.EdictBadRank")); }
		}
		if (Id == TEXT("Funeral"))   // 赐葬礼：这一次临世期间（上次临世以后）死的本国人，没赐过（用户 11-12 定甲）
		{
			const FDeceasedRecord* R = OwnDeceased(World, Civ, C.Target);
			if (!R) { return Fail(TEXT("NotDeceased"), TEXT("Command.EdictNotDeceased")); }
			if (R->bFuneral) { return Fail(TEXT("AlreadyBuried"), TEXT("Command.EdictAlreadyBuried")); }
			if (R->DiedTurn <= World.GetCurrentTurn() - FMath::Max(1, World.AgingParams.TurnsPerCourt)) { return Fail(TEXT("DiedLongAgo"), TEXT("Command.EdictDiedLongAgo")); }
		}
		if (Id == TEXT("PromoteFirst"))   // 优先晋升：本国人、还没到天使；同时点名的没满
		{
			const FPerson* T = OwnPerson(World, Civ, C.Target);
			if (!T || (int32)T->Rank >= (int32)ESequenceRank::Angel) { return Fail(TEXT("CannotRise"), TEXT("Command.EdictCannotRise")); }
			if (XWNetwork::HasLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyFirst"), TEXT("Command.EdictAlreadyFirst")); }
			int32 Named = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T2 : Book->Ties) { if (T2.HasLabel(PromoteFirstKind) && World.GetEntities().FindPerson(T2.Target.AsPerson())) { ++Named; } } }
			if (Named >= P.PromoteFirstMax) { return Fail(TEXT("FirstFull"), TEXT("Command.EdictFirstFull")); }
		}
		if (Id == TEXT("Evaluate"))   // 考绩：点的人（People）都是本国有官职的；Ids 与 People 一一对上时是王改的档（Up / Keep / Dismiss）
		{
			if (C.People.Num() == 0) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			for (FPersonHandle H : C.People) { if (!OwnPerson(World, Civ, H) || !XWOffices::GetOffice(World, H)) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); } }
		}
		if (Id == TEXT("Release") && !IsOwnPrisoner(World, Civ, C.Target)) { return Fail(TEXT("NotPrisoner"), TEXT("Command.EdictNotPrisoner")); }   // 释放：黯影地牢里的本国人
		if (Id == TEXT("Pardon") && !IsOwnPrisoner(World, Civ, C.Target) && !XWRevenue::IsDocked(World, C.Target) && XWRevenue::GetExposed(World, C.Target) <= 0.0f) { return Fail(TEXT("NothingToPardon"), TEXT("Command.EdictNothingToPardon")); }   // 特赦：在押、在罚俸或有追缴
		if (Id == TEXT("RestorePeer") && XWOffices::GetPeerLost(World, Civ, C.Target) <= 0) { return Fail(TEXT("NeverStripped"), TEXT("Command.EdictNeverStripped")); }   // 恢复爵位：被削过
		if (Id == TEXT("Amnesty") && C.TargetCity.IsSet())   // 大赦一座城：本国的城
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		// 欺瞒神谕（L5b）：bFlag true = 谎报完成，false = 拖着
		if (Id == TEXT("Subsidize") || Id == TEXT("PrivyGrant"))   // 拨款（国库 → 本国一座分城）、拨内帑（国库 → 王的个人持有）（L4）
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (Id == TEXT("Subsidize") && (!City || City->Civilization != Civ || City->bIsCapital)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.Amount <= 0.0f) { return Fail(TEXT("NeedAmount"), TEXT("Command.EdictNeedAmount")); }
			if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		}
		return Ok();
	}

	/** 差事的承办人与小队：本国、成年、不是主角、没在办别的差事；仇人、情敌不肯同队 */
	FCommandResult CheckTeam(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPerson* Leader = OwnPerson(World, Civ, C.Actor);
		if (!Leader || Leader->bProtagonist || !XWLifeStage::IsAdult(*Leader)) { return Fail(TEXT("NoLeader"), TEXT("Command.EdictNoLeader")); }
		if (XWErrands::IsBusy(World, C.Actor)) { return Fail(TEXT("LeaderBusy"), TEXT("Command.EdictLeaderBusy")); }
		const FErrandKindDef* Kind = XWErrands::FindKind(Def.ErrandKind);
		if (Kind && Kind->bWalks && Def.ErrandKind != TEXT("Oracle") && Def.ErrandKind != TEXT("Explore") && (!Leader->IsOnMap() || !Leader->IsStanding())) { return Fail(TEXT("NotOnMap"), TEXT("Command.EdictLeaderNotOnMap")); }   // 要走路的（传教）：先站到地图上；神谕的小队在城里也能派
		for (FPersonHandle M : C.People)
		{
			const FPerson* Member = OwnPerson(World, Civ, M);
			if (!Member || Member->bProtagonist || M == C.Actor || XWErrands::IsBusy(World, M)) { return Fail(TEXT("BadMember"), TEXT("Command.EdictBadMember")); }
			if (XWNetwork::Get(World, FNetNode::Of(M), TEXT("Hatred"), FNetNode::Of(C.Actor)) >= XWParams::Get<FEdictParams>().TeamRefuseLine)
			{
				return Fail(TEXT("WontJoin"), TEXT("Command.EdictWontJoin"));
			}
		}
		if (Def.Id == TEXT("Bribe") && C.Amount < Params().BribeMinGold) { return FailText(TEXT("NeedGold"), XWText::Fmt(TEXT("Command.EdictBribeGold"), TEXT("Gold"), XWText::Int(FMath::CeilToInt(Params().BribeMinGold)))); }
		if (C.Amount > 0.0f && Def.Id == TEXT("Bribe") && XWHoldings::Get(World, PayerOf(World, Civ, C), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), C.bFlag ? TEXT("Command.EdictNoPrivyGold") : TEXT("Command.EdictNoGold")); }
		if (Def.Id == TEXT("Training") && C.Amount > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Divinity) < C.Amount) { return Fail(TEXT("NotEnoughDivinity"), TEXT("Command.EdictNoDivinity")); }
		if (Def.Id == TEXT("Preach") && !World.GetCities().Find(C.TargetCity)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }   // 本国、别国的城都能去（L9c 派遣树：和原来的差遣·传教合成一道）
		if (Def.Id == TEXT("SowDiscord"))
		{
			const FPerson* Minister = World.GetEntities().FindPerson(C.Target);
			if (!Minister || Minister->Civilization == Civ || World.GetRulerOf(Minister->Civilization) == C.Target || !World.GetRulerOf(Minister->Civilization).IsSet()) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Inspect"))   // 巡查本国一座城（L3d-6）
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Watch"))   // 监视本国一个人（不是王、不是承办人自己）
		{
			const FPerson* T = OwnPerson(World, Civ, C.Target);
			if (!T || C.Target == World.GetRulerOf(Civ) || C.Target == C.Actor) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Proxy"))   // 扶植别国一个人（不是那国的王，还没在派系里）
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			if (!T || T->IsMonster() || !T->Civilization.IsSet() || T->Civilization == Civ || World.GetRulerOf(T->Civilization) == C.Target || XWFactions::FindFactionOf(World, C.Target) != INDEX_NONE) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Assassinate"))   // 刺杀（L7b）：别国的一个人；承办人 + 至多 1 个队员
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			if (!T || T->IsMonster() || T->Civilization == Civ || XWCaptives::IsCaptive(World, C.Target)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.People.Num() > 1) { return Fail(TEXT("TooMany"), TEXT("Command.AssassinTooMany")); }
		}
		if (Def.Id == TEXT("Honeytrap"))   // 美人计（L6）：别国的王或二级职位的人，要被承办人吸引
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			const FOfficeDef* Office = T ? XWOffices::GetOffice(World, C.Target) : nullptr;
			if (!T || T->IsMonster() || !T->Civilization.IsSet() || T->Civilization == Civ || !(World.GetRulerOf(T->Civilization) == C.Target || (Office && XWOffices::IsKingLevel(*Office)))) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (!XWBonds::IsAttracted(World, C.Target, C.Actor)) { return Fail(TEXT("NotAttracted"), TEXT("Command.EdictNotAttracted")); }
		}
		if (Def.Id == TEXT("Hostage"))   // 以情为质（L6）：他最在乎的人在本国城里
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			const FPersonHandle Held = T ? XWRomance::GetMostCherished(World, C.Target) : FPersonHandle();
			const FCity* Where = World.GetCities().Find(World.GetCities().GetCityOf(Held));
			if (!T || T->IsMonster() || C.Target == World.GetRulerOf(Civ) || C.Target == C.Actor) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (!Held.IsSet() || !Where || Where->Civilization != Civ) { return Fail(TEXT("NoHostage"), TEXT("Command.EdictNoHostage")); }
			if (XWNetwork::HasLabel(World, FNetNode::Of(World.GetRulerOf(Civ)), TEXT("Hostage"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyHostage"), TEXT("Command.EdictAlreadyHostage")); }
		}
		if (Def.Id == TEXT("Relief") || Def.Id == TEXT("Purchase"))   // 赈灾、采买（内容审核第 1 批）：本国（采买可以别国）的一座城，带国库的钱
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || (Def.Id == TEXT("Relief") && City->Civilization != Civ)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.Amount <= 0.0f) { return Fail(TEXT("NeedAmount"), TEXT("Command.EdictNeedAmount")); }
			if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
			if (Def.Id == TEXT("Purchase") && (C.Ids.Num() == 0 || C.Ids[0].IsNone())) { return Fail(TEXT("NoGoods"), TEXT("Command.EdictNoGoods")); }   // 买什么：道具种类（Appeasement / Equipment）或奇珍、战略资源的 Id
		}
		if (Def.Id == TEXT("InspectCase"))   // 巡察一事：本国一卷开着的、还没查过的案（Slot = 案号）
		{
			const FDocCase* Case = World.Documents.Cases.FindByPredicate([&C](const FDocCase& X) { return X.Thread == C.Slot; });
			if (!Case || Case->Civ != Civ || !Case->IsOpen()) { return Fail(TEXT("NoCase"), TEXT("Command.EdictNoCase")); }
			if (Case->InspectedTurn != INDEX_NONE) { return Fail(TEXT("CaseInspected"), TEXT("Command.EdictCaseInspected")); }
		}
		if (Def.Id == TEXT("Incite"))
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization == Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		return Ok();
	}

	// --- 立刻结算的敕令 -----------------------------------------------------------

	void ExecuteInstant(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FEdictParams& P = Params();
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FName Id = Def.Id;
		int32 Count = 1;
		if (XWPacts::Handles(Id)) { Count = XWPacts::Execute(World, Id, C, Civ); }   // 外交的盟约（L7a）
		else if (XWCaptives::Handles(Id)) { Count = XWCaptives::Execute(World, Id, C, Civ); }   // 囚的处置、下狱、劫掠、屠城（L7b）
		else if (Id == TEXT("Reward"))   // 赏赐金币：国库 → 他的个人持有；重赏发第二档
		{
			const bool bLarge = C.Slot == 1;
			XWHoldings::Transfer(World, PayerOf(World, Civ, C), FHolder::OfPerson(C.Target), EYieldType::Gold, bLarge ? P.RewardLarge : P.RewardSmall, TEXT("Reward"), King);
			Count = bLarge ? 2 : 1;
			KeepPromise(World, Civ, C.Target);
			if (bLarge) { TArray<FPersonHandle> Peers; Officials(World, Civ, C.Target, Peers); AddFrom(World, Peers, TEXT("Hatred"), C.Target, P.RewardEnvy, TEXT("RewardEnvy")); }   // 同僚嫉妒
		}
		else if (Id == TEXT("GrantAppeasement"))   // 赐安抚物：首都国库 → 带在他身上
		{
			if (!XWItems::MoveTo(World, C.Item, FItemLocation::HeldBy(C.Target))) { XWItems::MoveTo(World, C.Item, FItemLocation::InCity(World.GetCities().GetCapitalOf(Civ))); }
		}
		else if (Id == TEXT("Favor"))
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target), true, TEXT("Favor"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Hatred"), C.Target, P.FavorEnvy, TEXT("FavorEnvy"));   // 同僚嫉妒宠臣
		}
		else if (Id == TEXT("Mediate"))   // 调解（L8c5t）：双方对对方仇恨、怨恨各 −MediateRelief，对王感恩 +MediateGratitude
		{
			const FPersonHandle B = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
			for (const TPair<FPersonHandle, FPersonHandle>& Pair : { TPair<FPersonHandle, FPersonHandle>(C.Target, B), TPair<FPersonHandle, FPersonHandle>(B, C.Target) })
			{
				const FNetNode From = FNetNode::Of(Pair.Key), To = FNetNode::Of(Pair.Value);
				for (const TCHAR* Kind : { TEXT("Hatred") })   // 怨恨并进恨（2.0 落地 B4-4）
				{
					const float Now = XWNetwork::Get(World, From, Kind, To);
					if (Now > 0.0f) { XWNetwork::Add(World, From, Kind, To, -FMath::Min(Now, P.MediateRelief), TEXT("Mediated")); }
				}
				XWNetwork::Add(World, From, TEXT("Gratitude"), FNetNode::Of(King), P.MediateGratitude, TEXT("Mediated"));
			}
		}
		else if (Id == TEXT("PromotePeer") || Id == TEXT("DemotePeer"))   // 晋爵、削爵（2.0 落地 B7-5，用户 11-11 定甲）
		{
			XWOffices::ChangePeerage(World, Civ, C.Target, Id == TEXT("PromotePeer") ? 1 : -1);
			if (Id == TEXT("PromotePeer") && C.bFlag) { XWOffices::SetHereditary(World, C.Target, true); }   // 晋爵时勾了世袭（袭爵与封地上限，用户 11-11）
		}
		else if (Id == TEXT("GrantHereditary"))   // 准世袭（内容审核第 2 批）：只改世袭，不升爵
		{
			XWOffices::SetHereditary(World, C.Target, true);
		}
		else if (Id == TEXT("Enfeoff"))   // 分封：他当诸侯王、建诸侯国，迁进去当城主（L3d-2）；已经有封地的并进去（袭爵与封地上限，用户 11-11）
		{
			XWOffices::EnfeoffTo(World, C.TargetCity, C.Target);
			if (C.bFlag || C.Source == ECommandSource::Rule) { XWOffices::SetHereditary(World, C.Target, true); }   // 封爵时勾了世袭；规则兜底的王封的都世袭（照原来）
		}
		else if (Id == TEXT("ConfirmFiefHeir") || Id == TEXT("ReassignFief"))   // 准袭爵（只在案里准，不占次数）、改立袭爵（占一道）（袭爵与封地上限，用户 11-11）
		{
			XWOffices::InheritFief(World, C.TargetCity, C.Target);
		}
		else if (Id == TEXT("DockPay"))   // 罚俸：几年不领俸，他怨恨王（L4-5）
		{
			XWRevenue::DockPay(World, C.Target);
		}
		else if (Id == TEXT("Recover"))   // 追缴：查出的数里能追回多少追多少，他怨恨王（L4-4）
		{
			Count = FMath::RoundToInt(XWRevenue::Recover(World, C.Target));
		}
		else if (Id == TEXT("Subsidize"))   // 拨款：国库 → 那座城的库
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfCity(C.TargetCity), EYieldType::Gold, C.Amount, TEXT("Subsidy"), King);
			XWRevenue::NoteSubsidy(World, C.TargetCity);
		}
		else if (Id == TEXT("AdoptPlan"))   // 采纳营建献策：献策那一份换成这座城的规划
		{
			XWCityPlans::AdoptProposed(World, C.TargetCity);
		}
		else if (Id == TEXT("Construct"))   // 营建：插到规划最前
		{
			XWCityPlans::Insert(World, C.TargetCity, PlanItemOf(C), 0);
		}
		else if (Id == TEXT("Remission"))   // 减免：这座城上交降一档几年（准了请示少交）
		{
			XWRevenue::GrantRemission(World, Civ, C.TargetCity);
		}
		else if (Id == TEXT("PrivyGrant"))   // 拨内帑：国库 → 王的个人持有
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfPerson(King), EYieldType::Gold, C.Amount, TEXT("PrivyGrant"), King);
		}
		else if (Id == TEXT("PermitMarriage"))   // 准婚（L6）：婚俗挡着的恋人特许结婚；信禁止那位神的本国人看轻王
		{
			const FPersonHandle B = C.People[0];
			XWFamily::Wed(World, C.Target, B, true, TEXT("Permitted"));
			if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
			{
				for (FPersonHandle H : CivData->People)
				{
					const FPerson* Q = World.GetEntities().FindPerson(H);
					if (!Q || Q->IsMonster() || H == King || H == C.Target || H == B || !XWRomance::GodForbidsSameSex(World, Q->MainGod)) { continue; }
					XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(King), XWParams::Get<FRomanceParams>().PermitContempt, TEXT("PermitMarriage"));
				}
			}
		}
		else if (Id == TEXT("ForbidMarriage"))   // 禁婚（L6）：两人不能结婚
		{
			XWNetwork::SetLabel(World, FNetNode::Of(C.Target), TEXT("MarriageBanned"), FNetNode::Of(C.People[0]), true, TEXT("ForbidMarriage"));
		}
		else if (Id == TEXT("Separate"))   // 拆散（2026-10-26 用户定）：不拆身份，流放（Slot 0：迁到离另一方最远的本国城）或贬斥（Slot 1：撤职位）对象；两人照常怨恨王（挚爱更恨，走关系事件表）
		{
			const FPersonHandle B = C.People[0];
			if (C.Slot == 1) { XWOffices::Dismiss(World, C.Target, TEXT("Separated")); Count = 2; }
			else if (const FCityHandle Exile = ExileCity(World, Civ, C.Target, B); Exile.IsSet())
			{
				if (const FPerson* Exiled = World.GetEntities().FindPerson(C.Target); Exiled && Exiled->IsOnMap()) { XWMovement::TakePersonOffMap(World, C.Target); }
				World.GetCities().AddCitizen(Exile, C.Target, World.GetEntities());
				World.Errands.Walks.Remove(C.Target);
			}
		}
		else if (Id == TEXT("ReleaseHostage"))   // 放了人质（L6）：意愿那一项没了，畏惧退回去
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Hostage"), FNetNode::Of(C.Target), false, TEXT("ReleaseHostage"));
			XWNetwork::Add(World, FNetNode::Of(C.Target), TEXT("Fear"), FNetNode::Of(King), -XWParams::Get<FRomanceParams>().HostageFear, TEXT("ReleaseHostage"));
		}
		else if (Id == TEXT("GrantSecretMemorial"))   // 特许密折：他成了王的耳目，奏章直达
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(C.Target), true, TEXT("GrantSecretMemorial"));
		}
		else if (Id == TEXT("Unfavor"))
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target), false, TEXT("Unfavor"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));   // 失宠：同僚看轻他（L3d-7）
		}
		else if (Id == TEXT("Demote"))
		{
			XWOffices::Demote(World, C.Target, TEXT("Demoted"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Fear"), King, P.DemoteFear, TEXT("Demoted"));   // 同僚怕王
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));   // 失宠：同僚看轻他（L3d-7）
		}
		else if (Id == TEXT("Execute"))
		{
			TArray<FPersonHandle> Witness;   // 同僚与他城里的人怕王；吊唁的人恨王走死亡通知（凶手 = 王）
			Officials(World, Civ, C.Target, Witness);
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			for (FCityHandle CH : Cities)
			{
				const FCity* City = World.GetCities().Find(CH);
				if (City && City->Citizens.Contains(C.Target)) { for (FPersonHandle H : City->Citizens) { if (H != C.Target) { Witness.AddUnique(H); } } }
			}
			AddFrom(World, Witness, TEXT("Fear"), King, P.ExecuteFear, TEXT("Executed"));
			if (const FPeerageDef* Peer = XWOffices::FindPeerage(XWOffices::GetPeerRank(World, C.Target)); Peer && Peer->ExecuteRespect > 0.0f)   // 处死公、侯：本国人对王的尊敬额外 −（2.0 落地 B7-5，D7-2b「伤名分」→ 尊敬，B7-9）
			{
				if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
				{
					const TArray<FPersonHandle> All = CivData->People;
					for (FPersonHandle H : All) { if (H != C.Target && H != King) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), -Peer->ExecuteRespect, TEXT("ExecutedPeer")); } }
				}
			}
			NoteDone(World, Def, C, 1);   // 先发（他还在注册表里）
			World.KillPerson(C.Target, King, TEXT("Executed"));
			return;
		}
		else if (Id == TEXT("Dismiss"))   // 罢官（2.0 落地 C1-6，归判罪）：撤掉他所有的官，位子空出来；同僚怕王、看轻他
		{
			XWOffices::Dismiss(World, C.Target, TEXT("Dismissed"));
			TArray<FPersonHandle> Peers;
			Officials(World, Civ, C.Target, Peers);
			AddFrom(World, Peers, TEXT("Fear"), King, P.DemoteFear, TEXT("Dismissed"));
			AddFrom(World, Peers, TEXT("Contempt"), C.Target, P.DisgraceContempt, TEXT("Disgraced"));
		}
		else if (Id == TEXT("Celebrate"))   // 庆功（2.0 落地 C1-6）：国库出钱办一场，本国人对王尊敬 +
		{
			XWAuthority::AddLegitimacy(World, Civ, P.CelebrateRespect, TEXT("Celebrate"));
		}
		else if (Id == TEXT("ChangeEra"))   // 改元：另起年号、名分 +
		{
			FCivEdictState& S = World.Edicts.Civs.FindOrAdd(Civ);
			S.ReignCount += 1;
			S.ReignStartTurn = World.GetCurrentTurn();
			S.ReignKing = King;
			XWAuthority::AddLegitimacy(World, Civ, P.ChangeEraLegitimacy, TEXT("ChangeEra"));
		}
		// --- 内容审核第 1 批 ---
		else if (Id == TEXT("AssignDuty"))   // 指派专人：写职守（一种一位，前任自动撤）
		{
			XWNetwork::SetLabel(World, FNetNode::Of(C.Target), C.Ids[0], FNetNode::Of(Civ), true, TEXT("AssignDuty"));
		}
		else if (Id == TEXT("MoveFief"))   // 改封：按两城产出差感恩或记恨
		{
			float Diff = 0.0f;
			XWOffices::MoveFief(World, Civ, C.Target, C.TargetCity, Diff);
			const float Amount = FMath::Min(FMath::Abs(Diff) * P.MoveFiefScale, P.MoveFiefCap);
			if (Amount > 0.0f) { XWNetwork::Add(World, FNetNode::Of(C.Target), Diff >= 0.0f ? TEXT("Gratitude") : TEXT("Hatred"), FNetNode::Of(King), Amount, TEXT("MoveFief")); }
			Count = Diff >= 0.0f ? 1 : 2;
		}
		else if (Id == TEXT("PosthumousPeer"))   // 追授爵位：写故人档案；勾了世袭，长子女袭这一爵（没有封地，用户 11-12 定乙；同封爵、晋爵的勾世袭）
		{
			if (FDeceasedRecord* R = World.Deceased.Find(C.Target)) { R->PosthumousRank = (uint8)C.Slot; }
			if (C.bFlag)
			{
				if (const FPersonHandle Heir = XWOffices::GetEldestChild(World, C.Target, Civ); Heir.IsSet()) { XWOffices::GrantTitle(World, Civ, Heir, C.Slot); }
			}
		}
		else if (Id == TEXT("PromoteFirst"))   // 优先晋升：点名，首都库的叶子先给他（规则兜底的晋升挑人读）
		{
			XWNetwork::SetLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(C.Target), true, TEXT("PromoteFirst"));
		}
		else if (Id == TEXT("Evaluate"))   // 考绩：每人出档（王改了的照王的），升一品、留任或罢官；记考评；每人各发一条「办成」（Count 1 上 · 0 中 · 2 下）
		{
			for (int32 I = 0; I < C.People.Num(); ++I)
			{
				const FPersonHandle H = C.People[I];
				const FName Verdict = C.Ids.IsValidIndex(I) && !C.Ids[I].IsNone() ? C.Ids[I] : ProposeEvaluation(World, H);
				int32 Mark = 0;
				if (Verdict == TEXT("Up")) { PromoteOneGrade(World, Civ, H); Mark = 1; XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalGood")); }
				else if (Verdict == TEXT("Dismiss")) { XWOffices::Dismiss(World, H, TEXT("Evaluated")); Mark = 2; XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalPoor")); }
				else { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Civ), TEXT("EvalFair")); }
				Note(World, EWorldEventKind::EdictDone, Civ, Id, H, FPersonHandle(), FCivilizationHandle(), FCityHandle(), Mark);
			}
			return;
		}
		else if (Id == TEXT("Funeral"))   // 赐葬礼：写故人档案（金币照表扣）；家族与生前好友的感念走事件表
		{
			if (FDeceasedRecord* R = World.Deceased.Find(C.Target)) { R->bFuneral = true; }
		}
		else if (Id == TEXT("Release"))   // 释放：照「释放囚徒」本国人那一支（他仍记着下狱那回）
		{
			Count = XWCaptives::Execute(World, TEXT("ReleaseCaptive"), C, Civ);
		}
		else if (Id == TEXT("Pardon"))   // 特赦：放出、罚俸停、追缴的数清掉；感恩与「蒙赦」走事件表
		{
			if (IsOwnPrisoner(World, Civ, C.Target)) { XWCaptives::Free(World, C.Target, TEXT("Pardoned"), XWCaptives::GetPrison(World, C.Target)); }
			XWRevenue::Pardon(World, C.Target, true);
		}
		else if (Id == TEXT("RestorePeer"))   // 恢复爵位：还一等；封地另走封赏（用户 11-12 定甲）
		{
			XWOffices::RestorePeerage(World, Civ, C.Target);
		}
		else if (Id == TEXT("Amnesty"))   // 大赦（补结算）：一座城（TargetCity）或全国，黯影地牢里的本国人放出、罚俸停；关系照旧走事件表
		{
			TArray<FCityHandle> Cities;
			if (C.TargetCity.IsSet()) { Cities.Add(C.TargetCity); } else { World.GetCities().GetCitiesOf(Civ, Cities); }
			for (FCityHandle City : Cities)
			{
				TArray<FPersonHandle> Held;
				XWCaptives::GetCaptivesIn(World, City, Held);
				for (FPersonHandle H : Held) { if (IsOwnPrisoner(World, Civ, H)) { XWCaptives::Free(World, H, TEXT("Amnesty"), City); ++Count; } }
				XWRevenue::NoteAmnesty(World, City, World.GetCurrentTurn() + FMath::CeilToInt(Params().AmnestyYears * TurnsPerYear(World)));   // 民心回暖（用户 11-12 加）
			}
			if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ))
			{
				const TArray<FPersonHandle> All = CivData->People;
				for (FPersonHandle H : All)
				{
					if (!XWRevenue::IsDocked(World, H)) { continue; }
					if (C.TargetCity.IsSet() && World.GetCities().GetCityOf(H) != C.TargetCity) { continue; }
					XWRevenue::Pardon(World, H, false);
				}
			}
		}
		NoteDone(World, Def, C, Count);
	}

	// --- 差事结算的敕令（L3b-6）------------------------------------------------

	int32 StartErrand(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		FErrandOrder Order;
		Order.Kind = Def.ErrandKind;
		Order.Issuer = FNetNode::Of(World.GetRulerOf(Civ));
		Order.Beneficiary = FHolder::Treasury(Civ);
		Order.Leader = C.Actor;
		Order.Members = C.People;
		Order.Goal = Def.Id;
		Order.Delegate = C.Delegate;   // 经手人（第 188 问甲）
		if (Def.Id == TEXT("Scandal")) { Order.Goal = C.bFlag ? FName(TEXT("Scandal.Expose")) : FName(TEXT("Scandal.Suppress")); }
		if (C.TargetCity.IsSet())
		{
			Order.Target = FNetNode::Of(C.TargetCity);
			if (const FCity* City = World.GetCities().Find(C.TargetCity)) { Order.TargetTile = City->CenterTile; }
		}
		else if (C.Target.IsSet()) { Order.Target = FNetNode::Of(C.Target); }
		else if (C.TargetCiv.IsSet()) { Order.Target = FNetNode::Of(C.TargetCiv); }
		if (Def.bHarms && C.Target.IsSet())   // 背誓（L6）：结义的人当了对另一方下坏事敕令的承办人
		{
			XWRomance::BreakOath(World, C.Actor, C.Target);
			for (FPersonHandle M : C.People) { XWRomance::BreakOath(World, M, C.Target); }
		}
		Order.GrantFrom = Def.Id == TEXT("Bribe") ? PayerOf(World, Civ, C) : FHolder::Treasury(Civ);   // 收买可以从内帑出（L4-3）
		if (Def.Id == TEXT("Bribe")) { Order.GrantGold = C.Amount; }
		if (Def.Id == TEXT("Explore")) { Order.TargetTile = C.Tile; }   // 探索点：探索那边接到这桩差事、按剩下的章数改期限、带队走过去（L5d）
		if (Def.Id == TEXT("Training")) { Order.GrantDivinity = C.Amount; }
		if (Def.Id == TEXT("Relief") || Def.Id == TEXT("Purchase")) { Order.GrantGold = C.Amount; }   // 内容审核第 1 批：押运、采买的钱交给承办人，办完剩下的照差事退回（他贪的那一份照队长贪率扣下）
		if (Def.Id == TEXT("Purchase")) { Order.Goal = FName(*(FString(TEXT("Purchase.")) + C.Ids[0].ToString())); }   // 买什么记在目标里
		if (Def.Id == TEXT("InspectCase"))   // 巡察一事：案号记在目标里；下了就算查过（一卷案只查一次）
		{
			Order.Goal = FName(*FString::Printf(TEXT("InspectCase.%d"), C.Slot));
			if (FDocCase* Case = World.Documents.Cases.FindByPredicate([&C](const FDocCase& X) { return X.Thread == C.Slot; })) { Case->InspectedTurn = World.GetCurrentTurn(); }
		}
		Order.Case = C.Case != INDEX_NONE ? C.Case : Def.Id == TEXT("InspectCase") ? C.Slot : INDEX_NONE;   // 出自哪卷案（内容审核第 2 批）：禀报归回那一卷
		if (C.Deadline > 0) { Order.Turns = C.Deadline * TurnsPerYear(World); }   // 旨意单的期限（年）
		return XWErrands::Start(World, Order);
	}

	/** 差事结束：按敕令结算（Goal = 敕令 Id） */
	void OnErrandEnded(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandEnded) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E) { return; }
		const FString GoalText = E->Goal.ToString();
		FName EdictId = E->Goal;
		bool bExpose = false;
		if (GoalText.StartsWith(TEXT("Scandal."))) { EdictId = TEXT("Scandal"); bExpose = GoalText == TEXT("Scandal.Expose"); }
		FName Goods;
		int32 CaseThread = INDEX_NONE;
		if (GoalText.StartsWith(TEXT("Purchase."))) { EdictId = TEXT("Purchase"); Goods = FName(*GoalText.RightChop(9)); }   // 内容审核第 1 批
		if (GoalText.StartsWith(TEXT("InspectCase."))) { EdictId = TEXT("InspectCase"); CaseThread = FCString::Atoi(*GoalText.RightChop(12)); }
		const FEdictDef* Def = Find(EdictId);
		if (!Def || Def->Settle != EEdictSettle::Errand) { return; }
		const FEdictParams& P = Params();
		const FPersonHandle KingH = E->Issuer.AsPerson();
		const FPerson* KingP = World.GetEntities().FindPerson(KingH);
		const FCivilizationHandle Civ = KingP ? KingP->Civilization : FCivilizationHandle();
		const FPersonHandle Target = E->Target.AsPerson();
		const FCityHandle TargetCity = E->Target.AsCity();
		const FPerson* TargetP = World.GetEntities().FindPerson(Target);
		FCivilizationHandle TargetCiv = E->Target.AsCivilization();
		if (TargetP) { TargetCiv = TargetP->Civilization; }
		if (const FCity* City = World.GetCities().Find(TargetCity)) { TargetCiv = City->Civilization; }

		if (Event.Amount < 0.0f)   // 没办成；暗中的败露满了就是密谕泄露
		{
			const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
			if (Kind && Kind->bSecret && E->Exposures > 0)
			{
				if (TargetP) { XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Hatred"), FNetNode::Of(KingH), P.ExposedHatred, TEXT("EdictExposed")); }
				if (TargetCiv.IsSet() && TargetCiv != Civ) { XWRelations::AddOpinion(World, TargetCiv, Civ, EOpinionSource::PlotExposed, -P.ExposedRelation); }   // 坏账传负数（L7b 修：原来传正数被夹成 0）
				TArray<FPersonHandle> Peers;   // 本国二级职位的人对王尊敬降（王的精力与威望卡「恩掉：密谕泄露」）
				Officials(World, Civ, KingH, Peers);
				AddFrom(World, Peers, TEXT("Respect"), KingH, -P.ExposedRespect, TEXT("EdictExposed"));
				Note(World, EWorldEventKind::EdictExposed, Civ, Def->Id, Target, E->Leader, TargetCiv, TargetCity);
			}
			return;
		}
		const int32 Grade = (int32)Event.Amount;   // 0 普通 … 3 完美
		int32 Count = Grade + 1;
		const FName Id = Def->Id;
		if (Id == TEXT("Training"))   // 历练：最高的两项四维按评价 +1 / +2 / +3
		{
			if (FPerson* L = World.GetEntities().FindPerson(E->Leader))
			{
				TArray<EAttribute> Order = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
				Order.StableSort([L](EAttribute A, EAttribute B) { return L->Attributes.Get(A) > L->Attributes.Get(B); });
				const float Raw = (float)FMath::Clamp(Grade, 1, 3);
				L->Attributes.AddBonus(Order[0], Raw);
				L->Attributes.AddBonus(Order[1], Raw);
			}
		}
		else if (Id == TEXT("Bribe") && TargetP)   // 收买：钱到他手里、王握他把柄
		{
			XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfPerson(Target), EYieldType::Gold, E->GrantGold, TEXT("Bribe"), E->Leader, true);
		}
		else if (Id == TEXT("Watch") && TargetP)   // 监视（L3d-6）：他的私情、派系成员身份成了王的把柄（他瞒过的奏章由巡查查）
		{
			const bool bAffair = XWRomance::HasSecretRomance(World, Target);   // 私情：婚外情、露水情缘、禁忌之恋（L6）
			const bool bFaction = XWFactions::FindFactionOf(World, Target) != INDEX_NONE;
			if (bAffair || bFaction) { XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Leverage"), FNetNode::Of(Target), true, TEXT("Watch")); }
			Count = (bAffair || bFaction) ? 2 : 1;
		}
		else if (Id == TEXT("Proxy") && TargetP)   // 扶植代理人（L3d-6）：他感恩王；在他国里以他为头领起一个拥立派系，亲友里对他们王不满的入
		{
			XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Gratitude"), FNetNode::Of(KingH), XWParams::Get<FFactionParams>().ProxyGratitude, TEXT("Proxy"));
			if (const int32 Org = XWFactions::Found(World, TargetP->Civilization, Target, Target, TEXT("Proxy")); Org != INDEX_NONE) { XWFactions::RecruitAround(World, Org, Target); }
		}
		else if (Id == TEXT("Rumor") && !TargetP && TargetCiv.IsSet())   // 散布谣言抹黑一国：认识它的国家对它关系值降
		{
			TArray<FCivilizationHandle> Civs;
			World.GetEntities().GetAllCivilizations(Civs);
			for (FCivilizationHandle Other : Civs)
			{
				if (Other == TargetCiv || !XWNetwork::HasLabel(World, FNetNode::Of(Other), TEXT("Met"), FNetNode::Of(TargetCiv))) { continue; }
				XWRelations::AddOpinion(World, Other, TargetCiv, EOpinionSource::Slandered, -P.ExposedRelation * 0.5f);
			}
		}
		else if (Id == TEXT("Scandal"))   // 有私情才有结果（婚外情、露水情缘、禁忌之恋，L6）：揭发 = 配偶发现、禁忌之恋败露；压下 = 王握把柄
		{
			if (!TargetP || !XWRomance::HasSecretRomance(World, Target)) { return; }
			Count = bExpose ? 1 : 2;
			if (bExpose) { XWRomance::ExposeSecretRomance(World, Target); }
		}
		else if (Id == TEXT("Honeytrap") && TargetP)   // 美人计（L6）：对象爱上承办人、王握他把柄、那国的情报层 +1
		{
			const FRomanceParams& RP = XWParams::Get<FRomanceParams>();
			XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Love"), FNetNode::Of(E->Leader), RP.HoneytrapLove, TEXT("Honeytrap"), FNetNode::Of(E->Leader));
			XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Leverage"), FNetNode::Of(Target), true, TEXT("Honeytrap"));
			if (FCivilizationKnowledge* Knowledge = World.GetKnowledgeSystemMutable().Find(Civ); Knowledge && TargetCiv.IsSet())
			{
				const int32 Now = FMath::Max((int32)Knowledge->GetIntelGrant(TargetCiv), (int32)XWDiplomacy::GetIntelLevel(World, Civ, TargetCiv));
				Knowledge->SetIntelGrant(TargetCiv, (EIntelLayer)FMath::Min(Now + 1, (int32)EIntelLayer::Num - 1));
			}
		}
		else if (Id == TEXT("Relief"))   // 赈灾（内容审核第 1 批）：退回国库的那一份交给那座城，那座城几年里安宁加一些；队长扣下的记进那座城今年的年账（巡察照年账查）
		{
			const float Rate = FMath::Clamp(XWRevenue::GetGraftRate(World, E->Leader), 0.0f, 1.0f);
			const float Graft = E->GrantGold * Rate;
			const float Arrived = FMath::Min(E->GrantGold - Graft, XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold));
			if (Arrived > 0.0f) { XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::OfCity(TargetCity), EYieldType::Gold, Arrived, TEXT("Relief"), E->Leader); }
			XWRevenue::NoteGraft(World, TargetCity, E->Leader, Graft);
			XWRevenue::NoteRelief(World, TargetCity, World.GetCurrentTurn() + FMath::CeilToInt(P.ReliefYears * TurnsPerYear(World)));
		}
		else if (Id == TEXT("Purchase"))   // 采买（内容审核第 1 批）：王用国库在那座城的集市买，花到预算为止（预算 = 退回国库的那一份）；那座城开拍卖会的话代出价；队长扣下的同赈灾
		{
			const float Rate = FMath::Clamp(XWRevenue::GetGraftRate(World, E->Leader), 0.0f, 1.0f);
			const float Graft = E->GrantGold * Rate;
			XWRevenue::NoteGraft(World, TargetCity, E->Leader, Graft);
			Count = XWMarket::BuyFor(World, KingH, TargetCity, Goods, E->GrantGold - Graft);
		}
		else if (Id == TEXT("InspectCase"))   // 巡察一事（内容审核第 1 批）：文书骨架对事实走案卷那边（Amount = 案号）
		{
			Note(World, EWorldEventKind::EdictDone, Civ, Id, E->Leader, FPersonHandle(), FCivilizationHandle(), FCityHandle(), Count, (float)CaseThread);
			return;
		}
		else if (Id == TEXT("Hostage") && TargetP)   // 以情为质（L6）：扣住他最在乎的人（还在本国城里才扣得住）
		{
			const FPersonHandle Held = XWRomance::GetMostCherished(World, Target);
			const FCity* Where = World.GetCities().Find(World.GetCities().GetCityOf(Held));
			if (!Held.IsSet() || !Where || Where->Civilization != Civ) { return; }
			XWNetwork::SetLabel(World, FNetNode::Of(KingH), TEXT("Hostage"), FNetNode::Of(Target), true, TEXT("Hostage"));
			Note(World, EWorldEventKind::EdictDone, Civ, Id, Target, Held, TargetCiv, TargetCity, Count);
			return;
		}
		Note(World, EWorldEventKind::EdictDone, Civ, Id, Target.IsSet() ? Target : E->Leader, Target.IsSet() ? Target : FPersonHandle(), TargetCiv, TargetCity, Count);
	}

	FXWEventListenerRegistrar GErrandListen(&OnErrandEnded, nullptr);

	/** 优先晋升（内容审核第 1 批）：他晋升了就撤掉点名 */
	void OnPromotedClearFirst(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Event.Person);
		const FPersonHandle King = P ? World.GetRulerOf(P->Civilization) : FPersonHandle();
		if (King.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(Event.Person))) { XWNetwork::SetLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(Event.Person), false, TEXT("Promoted")); }
	}
	FXWEventListenerRegistrar GPromotedListen(&OnPromotedClearFirst, nullptr);

	/** 承办人卖不卖力（走样）、宠臣、使馆：差事进度的加成（效果 `ErrandProgress`，`C0-14`） */
	void ProvideProgress(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Policies(Edicts)");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::Person || !Target.Person.IsSet() || !Query.Wants(TEXT("ErrandProgress"))) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Target.Person);
		if (!P || !P->Civilization.IsSet()) { return; }
		const FEdictParams& Pa = Params();
		const FPersonHandle King = World.GetRulerOf(P->Civilization);
		if (!King.IsSet() || King == Target.Person) { return; }
		const FErrand* E = World.Errands.List.FindByPredicate([&](const FErrand& X) { return X.Status == EErrandStatus::Active && X.Leader == Target.Person && Find(EdictOfGoal(X.Goal)) != nullptr; });
		if (!E) { return; }
		auto Add = [&Out](FName Kind, FName Id, float Value)
		{
			FModifierHit& H = Out.AddDefaulted_GetRef();
			H.SourceKind = Kind;
			H.SourceId = Id;
			H.Entry.Effect = TEXT("ErrandProgress");
			H.Entry.Value = Value;
		};
		const FKingRegard R = XWAuthority::GetRegard(World, Target.Person, King);
		const float Eager = FMath::Clamp(1.0f + (R.Grace - R.Hate) / FMath::Max(1.0f, Pa.EagerDivisor), Pa.EagerMin, Pa.EagerMax);
		if (!FMath::IsNearlyEqual(Eager, 1.0f)) { Add(TEXT("Eagerness"), TEXT("Eagerness"), (Eager - 1.0f) * 100.0f); }   // 走样：恩少恨多就不卖力
		if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(Target.Person))) { Add(TEXT("Favorite"), TEXT("Favorite"), Pa.FavoriteProgressPct); }   // 宠臣
		if ((E->Goal == TEXT("Inspect") || E->Goal == TEXT("Watch")) && XWOffices::ServesIn(World, Target.Person, TEXT("Inst.Audit"))) { Add(TEXT("Office"), TEXT("Censor"), Pa.CensorProgressPct); }   // 审计院的官办巡察、监视（原监察，2.0 落地 B7）
		if (E->GrantDivinity > 0.0f && Pa.TrainingDivinityStep > 0.0f) { Add(TEXT("Grant"), TEXT("Divinity"), 10.0f * E->GrantDivinity / Pa.TrainingDivinityStep); }   // 历练：授权的神性加快
		const FEdictDef* Def = Find(EdictOfGoal(E->Goal));
		if (Def && (Def->Class == EEdictClass::Foreign || Def->bSecret))   // 使馆：只在首都，本国所有人对外、密谕推得更远（2.0 落地 B5：原从有使馆的城出发的人）
		{
			const FCityHandle Home = World.GetCities().GetCapitalOf(P->Civilization);
			const float Embassy = XWModifiers::Apply(World, FModifierTarget::OfCity(Home), TEXT("EnvoyErrandPct"), 0.0f);
			if (Embassy > 0.0f) { Add(TEXT("Building"), TEXT("Embassy"), Embassy); }
		}
	}

	FXWModifierProviderRegistrar GProgress(&ProvideProgress);

	/** 赈灾（内容审核第 1 批）：钱到了的城，几年里安宁加一些；大赦（用户 11-12 加）：赦免过的城几年里民心回暖 */
	void ProvideRelief(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::City || !Target.City.IsSet() || !Query.Wants(TEXT("Serenity"))) { return; }
		const FCityRevenue* R = XWRevenue::Find(World, Target.City);
		if (!R) { return; }
		const int32 Now = World.GetCurrentTurn();
		auto Add = [&Out](FName Source, float Value)
		{
			FModifierHit& H = Out.AddDefaulted_GetRef();
			H.SourceKind = TEXT("Edict");
			H.SourceId = Source;
			H.Entry.Effect = TEXT("Serenity");
			H.Entry.Value = Value;
		};
		if (R->ReliefUntil != INDEX_NONE && Now < R->ReliefUntil) { Add(TEXT("Relief"), Params().ReliefSerenity); }
		if (R->AmnestyUntil != INDEX_NONE && Now < R->AmnestyUntil) { Add(TEXT("Amnesty"), Params().AmnestySerenity); }
	}
	FXWModifierProviderRegistrar GRelief(&ProvideRelief);

	/** 差事刚开始：卖力系数低于 1 发一次「敕令走样」 */
	void OnErrandStarted(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandStarted) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E || !Find(EdictOfGoal(E->Goal))) { return; }
		const FPersonHandle King = E->Issuer.AsPerson();
		const FKingRegard R = XWAuthority::GetRegard(World, E->Leader, King);
		const FEdictParams& Pa = Params();
		const float Eager = FMath::Clamp(1.0f + (R.Grace - R.Hate) / FMath::Max(1.0f, Pa.EagerDivisor), Pa.EagerMin, Pa.EagerMax);
		const FPerson* KingP = World.GetEntities().FindPerson(King);
		if (Eager < 1.0f && KingP) { Note(World, EWorldEventKind::EdictDistorted, KingP->Civilization, E->Goal, E->Leader, FPersonHandle(), FCivilizationHandle(), FCityHandle(), 0, Eager); }
	}

	FXWEventListenerRegistrar GStartListen(&OnErrandStarted, nullptr);

	/**
	 * 讨价还价许诺「事后回城休养」（2026-10-26 用户定）：差事办完，许诺过的人开始休养 `BargainRestTurns` 回合；
	 * 休养期间王又派他办差事算违约（信任 −、怨恨 +，不扣名分），休满在回合结算里算兑现
	 */
	void OnRestPromise(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandStarted && Event.Kind != EWorldEventKind::ErrandEnded) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		const FPerson* Leader = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		const FPersonHandle King = Leader ? World.GetRulerOf(Leader->Civilization) : FPersonHandle();
		if (!King.IsSet()) { return; }
		const FEdictParams& P = Params();
		TArray<FPersonHandle> Team = E->Members;
		Team.Add(E->Leader);
		for (FPersonHandle H : Team)
		{
			const FNetNode Who = FNetNode::Of(H), To = FNetNode::Of(King);
			if (Event.Kind == EWorldEventKind::ErrandEnded)
			{
				if (XWNetwork::GetCount(World, Who, To, TEXT("RestPromised")) <= 0 || XWNetwork::GetCount(World, Who, To, TEXT("RestLeft")) > 0) { continue; }
				XWNetwork::AddCount(World, Who, To, TEXT("RestPromised"), -1);
				XWNetwork::AddCount(World, Who, To, TEXT("RestLeft"), FMath::Max(1, P.BargainRestTurns));
			}
			else if (const int32 Left = XWNetwork::GetCount(World, Who, To, TEXT("RestLeft")); Left > 0)   // 休养期里又被派出去：违约
			{
				XWNetwork::AddCount(World, Who, To, TEXT("RestLeft"), -Left);
				XWNetwork::Add(World, Who, TEXT("Trust"), To, -P.BrokenTrust, TEXT("RestBroken"));
				XWNetwork::Add(World, Who, TEXT("Hatred"), To, P.BrokenResentment, TEXT("RestBroken"));
			}
		}
	}

	FXWEventListenerRegistrar GRestListen(&OnRestPromise, nullptr);

	/** 听令（L3d-4）：抗旨记下（几回合内王没罚他就威掉）；保他记一份承诺；贬斥、处死、撤恩宠了他就算罚了 */
	void OnObedienceEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::Defied && Event.Civ.IsSet())
		{
			FEdictDefiance& D = World.Edicts.Defiances.AddDefaulted_GetRef();
			D.Civ = Event.Civ;
			D.Person = Event.Person;
			D.Turn = World.GetCurrentTurn();
		}
		else if (Event.Kind == EWorldEventKind::SpareVowed && Event.Civ.IsSet())
		{
			FEdictPromise& Promise = World.Edicts.Promises.AddDefaulted_GetRef();
			Promise.Civ = Event.Civ;
			Promise.Person = Event.Person;
			Promise.Spared = Event.Other;
			Promise.Deadline = World.GetCurrentTurn() + FMath::CeilToInt(Event.Amount * TurnsPerYear(World));
		}
		else if (Event.Kind == EWorldEventKind::EdictDone && (Event.Id == TEXT("Demote") || Event.Id == TEXT("Execute") || Event.Id == TEXT("Unfavor")))
		{
			World.Edicts.Defiances.RemoveAll([&Event](const FEdictDefiance& D) { return D.Civ == Event.Civ && D.Person == Event.Person; });
		}
	}

	FXWEventListenerRegistrar GObedienceListen(&OnObedienceEvent, nullptr);

	/** 国策分阶段推的那一票（L3d-2）：照「立国策」那一行（利害）过审，审议按政体 */
	bool ReviewPolicyPush(const FXWWorld& World, FCivilizationHandle Civ, bool& bOutAnyReviewer)
	{
		const FEdictDef* Edict = Find(TEXT("EnactPolicy"));
		FEdictDef Def = Edict ? *Edict : FEdictDef();
		Def.Review = EEdictReview::Yes;
		FXWCommand C;
		C.Issuer = World.GetRulerOf(Civ);
		C.Verb = ECommandVerb::EnactPolicy;
		const FEdictReviewResult R = Review(World, Civ, Def, C);
		bOutAnyReviewer = R.Votes.Num() > 0;
		return R.bPassed;
	}

	FXWPolicyReviewRegistrar GPolicyReview(&ReviewPolicyPush);

	// --- 年号表（L3b-4）---------------------------------------------------------

	TArray<FName>& ReignStorage() { static TArray<FName> List; return List; }
	bool& ReignsLoaded() { static bool bValue = false; return bValue; }

	void LoadReigns(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ReignNames.csv"), Required, T, OutErrors);
		TArray<FName> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (Id.IsNone() || Out.Contains(Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			XWData::Text(TEXT("ReignNames"), Id.ToString(), TEXT("Name"), &OutErrors);
			Out.Add(Id);
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("ReignNames.csv: needs at least one reign name")); }
		ReignStorage() = MoveTemp(Out);
		ReignsLoaded() = true;
	}

	FXWDataTableRegistrar GReignTable(TEXT("ReignNames"), [](TArray<FString>& OutErrors) { LoadReigns(OutErrors); });

	const TArray<FName>& ReignNames()
	{
		if (!ReignsLoaded()) { TArray<FString> Errors; LoadReigns(Errors); XWData::LogErrors(TEXT("ReignNames"), Errors); }
		return ReignStorage();
	}

	// --- 谋划（L3b-7）-----------------------------------------------------------

	struct FSchemeGoalDef
	{
		FName Id;
		/** Civ 或 Person */
		FName Target;
		float Years = 5.0f;
		float Legitimacy = 2.0f;
		FString DisplayName;
	};

	TArray<FSchemeGoalDef>& GoalStorage() { static TArray<FSchemeGoalDef> List; return List; }
	bool& GoalsLoaded() { static bool bValue = false; return bValue; }

	void LoadGoals(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Target"), TEXT("Years"), TEXT("Legitimacy") };
		static const TSet<FName> Known = { TEXT("Protect"), TEXT("Weaken"), TEXT("Befriend"), TEXT("Convert"), TEXT("Install"), TEXT("Cultivate") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("SchemeGoals.csv"), Required, T, OutErrors);
		TArray<FSchemeGoalDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FSchemeGoalDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (!Known.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" must be one of Protect, Weaken, Befriend, Convert, Install, Cultivate (the judge is in code)")); }
			D.Target = XWData::ParseIdCell(T, Row, TEXT("Target"));
			if (D.Target != TEXT("Civ") && D.Target != TEXT("Person")) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" must be Civ or Person")); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Years")), D.Years, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Legitimacy")), D.Legitimacy, OutErrors);
			D.DisplayName = XWData::Text(TEXT("SchemeGoals"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			if (OutErrors.Num() == Before) { Out.Add(MoveTemp(D)); }
		}
		GoalStorage() = MoveTemp(Out);
		GoalsLoaded() = true;
	}

	FXWDataTableRegistrar GGoalTable(TEXT("SchemeGoals"), [](TArray<FString>& OutErrors) { LoadGoals(OutErrors); });

	const FSchemeGoalDef* FindGoal(FName Id)
	{
		if (!GoalsLoaded()) { TArray<FString> Errors; LoadGoals(Errors); XWData::LogErrors(TEXT("SchemeGoals"), Errors); }
		return GoalStorage().FindByPredicate([Id](const FSchemeGoalDef& D) { return D.Id == Id; });
	}

	int32 CountCities(const FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		return Cities.Num();
	}

	/** 谋划现在怎样：1 成了、0 还没、−1 没意义了（作废） */
	int32 JudgeScheme(const FXWWorld& World, const FScheme& S, bool bDeadline)
	{
		const FName G = S.Goal;
		const FCivilizationHandle TargetCiv = S.Target.AsCivilization();
		const FPersonHandle TargetP = S.Target.AsPerson();
		if (G == TEXT("Protect"))   // 保住：期满时还在、首都没丢
		{
			if (!World.GetEntities().FindCivilization(TargetCiv) || CountCities(World, TargetCiv) == 0) { return -1; }
			return bDeadline ? 1 : 0;
		}
		if (G == TEXT("Weaken"))
		{
			if (!World.GetEntities().FindCivilization(TargetCiv)) { return 1; }
			return CountCities(World, TargetCiv) < S.StartValue || World.GetRulerOf(TargetCiv) != S.StartKing ? 1 : 0;
		}
		if (G == TEXT("Befriend"))
		{
			if (!World.GetEntities().FindCivilization(TargetCiv)) { return -1; }
			return XWDiplomacy::GetOpinion(World, TargetCiv, S.Civ) >= XWParams::Get<FEdictParams>().BefriendOpinionLine ? 1 : 0;
		}
		if (G == TEXT("Convert"))
		{
			const FCivilization* Target = World.GetEntities().FindCivilization(TargetCiv);
			const FCivilization* Ours = World.GetEntities().FindCivilization(S.Civ);
			if (!Target || !Ours || !Ours->PrimaryGod.IsSet()) { return -1; }
			int32 All = 0, Ours2 = 0;
			for (FPersonHandle H : Target->People)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster()) { continue; }
				++All;
				if (P->MainGod == Ours->PrimaryGod) { ++Ours2; }
			}
			return All > 0 && Ours2 * 2 >= All ? 1 : 0;
		}
		if (G == TEXT("Install"))
		{
			const FPerson* P = World.GetEntities().FindPerson(TargetP);
			if (!P) { return -1; }
			if (World.GetRulerOf(P->Civilization) == TargetP) { return 1; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(P->Civilization, Cities);
			for (FCityHandle C : Cities) { if (XWGovernor::GetGovernor(World, C) == TargetP) { return 1; } }
			return 0;
		}
		if (G == TEXT("Cultivate"))
		{
			const FPerson* P = World.GetEntities().FindPerson(TargetP);
			if (!P) { return -1; }
			return (int32)P->Rank > S.StartValue ? 1 : 0;
		}
		return -1;
	}

	void EndScheme(FXWWorld& World, FScheme& S, ESchemeStatus Status)
	{
		S.Status = Status;
		S.EndTurn = World.GetCurrentTurn();
		const FSchemeGoalDef* Goal = FindGoal(S.Goal);
		if (Status == ESchemeStatus::Succeeded && Goal) { XWAuthority::AddLegitimacy(World, S.Civ, Goal->Legitimacy, TEXT("SchemeDone")); }   // 谋划成了大事
		FWorldEvent E;
		E.Kind = EWorldEventKind::SchemeEnded;
		E.Civ = S.Civ;
		E.Id = S.Goal;
		E.Count = S.Id;
		E.Amount = Status == ESchemeStatus::Succeeded ? 1.0f : Status == ESchemeStatus::Failed ? 0.0f : -1.0f;
		E.OtherCiv = S.Target.AsCivilization();
		E.Person = S.Target.AsPerson();
		XWEvents::Note(World, MoveTemp(E));
	}
}

// --- 差遣外派（L8c6-1）--------------------------------------------------------------

namespace
{
	TMap<FName, FEdictDispatch>& Dispatches() { static TMap<FName, FEdictDispatch> M; return M; }

	/** 派出去的人：本国在城里站着的成年人，不是主角、手上没有差事 */
	FCommandResult CheckSend(const FXWWorld& World, const FEdictDispatch& D, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		TArray<FPersonHandle> Team = { C.Actor };
		Team.Append(C.People);
		for (FPersonHandle H : Team)
		{
			const FPerson* P = OwnPerson(World, Civ, H);
			if (!P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !P->IsStanding()) { return Fail(TEXT("NoLeader"), TEXT("Command.EdictNoLeader")); }
			if (XWErrands::IsBusy(World, H)) { return Fail(TEXT("LeaderBusy"), TEXT("Command.EdictLeaderBusy")); }
		}
		if (C.Tiles.Num() == 0) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		FCommandResult Out;
		if (D.Check && !D.Check(World, C, Out)) { Out.bOk = false; return Out; }
		return Ok();
	}
}

void SetDispatch(FName EdictId, const FEdictDispatch& Dispatch) { Dispatches().Add(EdictId, Dispatch); }

namespace { TMap<FName, void (*)(FXWWorld&, const FXWCommand&)>& AfterExecute() { static TMap<FName, void (*)(FXWWorld&, const FXWCommand&)> M; return M; } }

void SetAfterExecute(FName EdictId, void (*Fn)(FXWWorld& World, const FXWCommand& Command)) { AfterExecute().Add(EdictId, Fn); }

// --- 新敕令（IssueEdict）---------------------------------------------------------

namespace
{
	/** 一道敕令几个目标：拆成一份一份（Target、Actor 换成第 I 个；队员只给一个目标的用） */
	FXWCommand Split(const FXWCommand& C, int32 I)
	{
		FXWCommand One = C;
		One.Targets.Reset();
		One.Actors.Reset();
		One.Target = C.Targets[I];
		if (C.Actors.IsValidIndex(I)) { One.Actor = C.Actors[I]; }
		return One;
	}
}

FCommandResult CheckOne(const FXWWorld& World, const FXWCommand& C);

static FAmendLookup& AmendLookup() { static FAmendLookup F = nullptr; return F; }
static FAmendDone& AmendDone() { static FAmendDone F = nullptr; return F; }

void SetAmendHooks(FAmendLookup Lookup, FAmendDone Done)
{
	AmendLookup() = Lookup;
	AmendDone() = Done;
}

/** 量刑的三样（罚俸、降职、下狱）：贪腐线索、瞒灾追责的量刑改刑时能互换（不同种；用户 11-12 定甲） */
static bool IsSentenceEdict(FName Id) { return Id == FName(TEXT("DockPay")) || Id == FName(TEXT("Demote")) || Id == FName(TEXT("Imprison")); }

/** 改（内容审核第 2 批，用户定甲）：临世里、案里一本带敕令提议的奏章（不是拟回来的一组），只在同一种里改 */
static FCommandResult CheckAmend(const FXWWorld& World, const FXWCommand& C)
{
	const FAmendTarget T = AmendLookup() ? AmendLookup()(World, C.Amends, CivOfIssuer(World, C)) : FAmendTarget();
	const FEdictDef* Def = Find(C.Id);
	if (!Def || T.Case == INDEX_NONE) { return Fail(TEXT("NoMemorial"), TEXT("Command.NoMemorial")); }
	if (World.Court.Segment == INDEX_NONE) { return Fail(TEXT("NotInCourt"), TEXT("Command.EdictNotInCourt")); }
	const FEdictDef* Was = T.ProposalEdict.IsNone() ? nullptr : Find(T.ProposalEdict);
	if (!Was) { return Fail(TEXT("CannotAmend"), TEXT("Command.EdictCannotAmend")); }
	const bool bSentence = (T.Cause == FName(TEXT("GraftLead")) || T.Cause == FName(TEXT("DisasterCoverup"))) && IsSentenceEdict(Was->Id) && IsSentenceEdict(Def->Id);
	if (Was->Kind != Def->Kind && !bSentence) { return Fail(TEXT("AmendOtherKind"), TEXT("Command.EdictAmendOtherKind")); }
	return Ok();
}

FCommandResult Check(const FXWWorld& World, const FXWCommand& C)
{
	if (C.Amends != INDEX_NONE)
	{
		const FCommandResult A = CheckAmend(World, C);
		if (!A.bOk) { return A; }
		FXWCommand Plain = C;
		Plain.Amends = INDEX_NONE;
		return Check(World, Plain);
	}
	if (C.Targets.Num() == 0) { return CheckOne(World, C); }
	const FEdictDef* Def = Find(C.Id);
	if (!Def) { return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict")); }
	if (C.Targets.Num() > 1 && C.People.Num() > 0) { return Fail(TEXT("TooMany"), TEXT("Command.EdictMembersOneTarget")); }   // 队员只能跟一个目标
	if (Def->Settle == EEdictSettle::Errand)
	{
		if (C.Actors.Num() < C.Targets.Num()) { return Fail(TEXT("NotEnoughHands"), TEXT("Command.EdictNotEnoughHands")); }   // 一桩一个承办人，人手不够下不了
		TSet<FPersonHandle> Seen;
		for (FPersonHandle A : C.Actors) { if (Seen.Contains(A)) { return Fail(TEXT("LeaderBusy"), TEXT("Command.EdictLeaderBusy")); } Seen.Add(A); }
	}
	if (Def->Gold > 0.0f && XWHoldings::Get(World, FHolder::Treasury(CivOfIssuer(World, C)), EYieldType::Gold) < Def->Gold * C.Targets.Num()) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }   // 钱按目标数乘
	for (int32 I = 0; I < C.Targets.Num(); ++I)
	{
		const FCommandResult R = CheckOne(World, Split(C, I));
		if (!R.bOk) { return R; }
	}
	return Ok();
}

FCommandResult CheckOne(const FXWWorld& World, const FXWCommand& C)
{
	const FEdictDef* Def = Find(C.Id);
	if (!Def || Def->Verb != ECommandVerb::Num) { return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict")); }   // 包旧指令的那几道直接下原指令
	if (C.Issuer != World.GetProtagonist() && C.Issuer != World.GetRulerOf(CivOfIssuer(World, C))) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }   // 主角或别国的王（L8c5）
	FCommandResult R = CheckCommon(World, *Def, C);
	if (!R.bOk) { return R; }
	R = CheckTarget(World, *Def, C);
	if (!R.bOk) { return R; }
	if (const FEdictDispatch* D = Dispatches().Find(Def->Id))   // 差遣外派（L8c6-1）
	{
		R = CheckSend(World, *D, C);
		if (!R.bOk) { return R; }
	}
	if (Def->Settle == EEdictSettle::Errand)
	{
		R = CheckTeam(World, *Def, C);
		if (!R.bOk) { return R; }
	}
	if (C.Scheme != INDEX_NONE)
	{
		const FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Id == C.Scheme; });
		if (!S || S->Status != ESchemeStatus::Active || S->Civ != CivOfIssuer(World, C)) { return Fail(TEXT("NoScheme"), TEXT("Command.NoScheme")); }
	}
	return Ok();
}

FCommandResult ExecuteOne(FXWWorld& World, const FXWCommand& C, bool bPay);

FCommandResult Execute(FXWWorld& World, const FXWCommand& C)
{
	if (C.Amends != INDEX_NONE)   // 改（内容审核第 2 批）：照常下（带上案号），下成了那一本记「改了」
	{
		FXWCommand Plain = C;
		Plain.Amends = INDEX_NONE;
		if (AmendLookup()) { Plain.Case = AmendLookup()(World, C.Amends, CivOfIssuer(World, C)).Case; }
		const FCommandResult R = Execute(World, Plain);
		if (R.bOk && AmendDone()) { AmendDone()(World, C.Amends, C.Issuer); }
		return R;
	}
	if (C.Targets.Num() == 0) { return ExecuteOne(World, C, true); }
	const FEdictDef* Def = Find(C.Id);   // 一道几个目标：整道只记一次（占次数、冷却、过审）；金币按目标数扣
	if (!Def) { return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict")); }
	if (Def->Gold > 0.0f && C.Targets.Num() > 1) { XWHoldings::Spend(World, FHolder::Treasury(CivOfIssuer(World, C)), EYieldType::Gold, Def->Gold * (C.Targets.Num() - 1), Def->Id); }
	FCommandResult Last = Ok();
	for (int32 I = 0; I < C.Targets.Num(); ++I)
	{
		const FCommandResult R = ExecuteOne(World, Split(C, I), I == 0);
		if (!R.bOk) { Last = R; }
	}
	return Last;
}

FCommandResult ExecuteOne(FXWWorld& World, const FXWCommand& C, bool bPay)
{
	const FEdictDef* Def = Find(C.Id);
	if (!Def) { return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict")); }
	if (const FEdictDispatch* D = Dispatches().Find(Def->Id); D && (!D->Run || !D->Run(World, C))) { return Fail(TEXT("DispatchFailed"), TEXT("Command.EdictDispatchFailed")); }   // 差遣外派（L8c6-1）：人先派出去，派不出去不记账
	if (bPay) { PayIssued(World, *Def, C); }
	if (C.Scheme != INDEX_NONE)
	{
		if (FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Id == C.Scheme; })) { ++S->EdictCount; }
	}
	else if (C.Source == ECommandSource::Rule)   // 规则兜底的王下的令对象正好是在谋的对象：记到那一桩下（只归类，L9c 朝政节奏）
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FNetNode Person = FNetNode::Of(C.Target), Other = FNetNode::Of(C.TargetCiv);
		if (FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Civ == Civ && X.Status == ESchemeStatus::Active && ((C.Target.IsSet() && X.Target == Person) || (C.TargetCiv.IsSet() && X.Target == Other)); })) { ++S->EdictCount; }
	}
	if (Def->Settle == EEdictSettle::Errand)
	{
		if (StartErrand(World, *Def, C) == INDEX_NONE) { return Fail(TEXT("ErrandFailed"), TEXT("Command.EdictErrandFailed")); }
		return Ok();
	}
	ExecuteInstant(World, *Def, C);
	if (auto* const* After = AfterExecute().Find(Def->Id)) { (*After)(World, C); }   // 召见开对话（L8b-5）
	return Ok();
}

// --- 年号（L3b-4）-----------------------------------------------------------------

FString GetReignText(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivEdictState* S = World.Edicts.Civs.Find(Civ);
	if (!S || S->Reign.IsNone()) { return FString(); }
	const int32 Year = (World.GetCurrentTurn() - S->ReignStartTurn) / TurnsPerYear(World) + 1;
	return XWText::Fmt(TEXT("Edicts.ReignYear"), TEXT("Reign"), FText::FromString(XWData::Text(TEXT("ReignNames"), S->Reign.ToString(), TEXT("Name"))), TEXT("Year"), XWText::Int(Year));
}

// --- 谋划（L3b-7）-----------------------------------------------------------------

int32 GetSchemeLimit(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FEdictParams& P = Params();
	int32 N = XWRegime::GetSchemeSlots(World, Civ);   // 政体表的谋划数 + 王庭楼（L3d-1）
	if (const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist()); Hero && Hero->Civilization == Civ && Hero->Rank >= ESequenceRank::Bishop) { N += P.SchemesBishopBonus; }
	return N;
}

int32 CountActiveSchemes(const FXWWorld& World, FCivilizationHandle Civ)
{
	int32 N = 0;
	for (const FScheme& S : World.Edicts.Schemes) { if (S.Civ == Civ && S.Status == ESchemeStatus::Active) { ++N; } }
	return N;
}

FCommandResult CheckOpenScheme(const FXWWorld& World, const FXWCommand& C)
{
	const FSchemeGoalDef* Goal = FindGoal(C.Id);
	if (!Goal) { return Fail(TEXT("NoScheme"), TEXT("Command.NoScheme")); }
	const FCivilizationHandle Civ = CivOfIssuer(World, C);
	if (C.Issuer != World.GetProtagonist() && C.Issuer != World.GetRulerOf(Civ)) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }   // 主角或别国的王（L9c 朝政节奏）
	if (CountActiveSchemes(World, Civ) >= GetSchemeLimit(World, Civ)) { return Fail(TEXT("SchemesFull"), TEXT("Command.SchemesFull")); }
	if (Goal->Target == TEXT("Civ") && !World.GetEntities().FindCivilization(C.TargetCiv)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
	if (Goal->Target == TEXT("Person") && !World.GetEntities().FindPerson(C.Target)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
	return Ok();
}

int32 OpenScheme(FXWWorld& World, const FXWCommand& C)
{
	const FSchemeGoalDef* Goal = FindGoal(C.Id);
	if (!Goal) { return INDEX_NONE; }
	FScheme& S = World.Edicts.Schemes.AddDefaulted_GetRef();
	S.Id = World.Edicts.NextScheme++;
	S.Civ = CivOfIssuer(World, C);
	S.Goal = Goal->Id;
	S.Target = Goal->Target == TEXT("Civ") ? FNetNode::Of(C.TargetCiv) : FNetNode::Of(C.Target);
	S.StartTurn = World.GetCurrentTurn();
	S.Deadline = S.StartTurn + FMath::CeilToInt(Goal->Years * TurnsPerYear(World));
	if (Goal->Target == TEXT("Civ")) { S.StartValue = CountCities(World, C.TargetCiv); S.StartKing = World.GetRulerOf(C.TargetCiv); }
	else if (const FPerson* P = World.GetEntities().FindPerson(C.Target)) { S.StartValue = (int32)P->Rank; }
	return S.Id;
}

bool CloseScheme(FXWWorld& World, FCivilizationHandle Civ, int32 Id)
{
	FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Id == Id; });
	if (!S || S->Civ != Civ || S->Status != ESchemeStatus::Active) { return false; }
	EndScheme(World, *S, ESchemeStatus::Abandoned);
	return true;
}

// --- 回合结束 ---------------------------------------------------------------------

void TickTurn(FXWWorld& World)
{
	const FEdictParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();

	// 许诺到期：过审许诺没赏是违约（信任降、怨恨升、名分 −1）；保他到期没动那个人算兑现
	for (int32 I = World.Edicts.Promises.Num() - 1; I >= 0; --I)
	{
		const FEdictPromise Promise = World.Edicts.Promises[I];
		if (Promise.Deadline > Turn) { continue; }
		const FPersonHandle King = World.GetRulerOf(Promise.Civ);
		if (Promise.Spared.IsSet())
		{
			if (World.GetEntities().FindPerson(Promise.Person) && King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Promise.Person), TEXT("Gratitude"), FNetNode::Of(King), P.KeptGratitude, TEXT("SpareKept")); }
		}
		else { BreakPromise(World, Promise, TEXT("PromiseBroken")); }
		World.Edicts.Promises.RemoveAt(I);
	}

	// 讨价还价许诺的「事后回城休养」（2026-10-26）：休养一回合少一回合，休满算兑现
	World.GetEntities().ForEachPerson([&World, &P](FPersonHandle H, const FPerson& Person)
	{
		const FPersonHandle King = Person.Civilization.IsSet() ? World.GetRulerOf(Person.Civilization) : FPersonHandle();
		if (!King.IsSet() || XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft")) <= 0) { return; }
		XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft"), -1);
		if (XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft")) <= 0) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Gratitude"), FNetNode::Of(King), P.KeptGratitude, TEXT("RestKept")); }
	});

	// 抗旨的人几回合内没受罚：本国二级职位的人对王畏惧降（威掉，L3d-4）
	const FObedienceParams& OP = XWParams::Get<FObedienceParams>();
	for (int32 I = World.Edicts.Defiances.Num() - 1; I >= 0; --I)
	{
		const FEdictDefiance D = World.Edicts.Defiances[I];
		if (D.Turn + OP.DefianceTurns > Turn) { continue; }
		World.Edicts.Defiances.RemoveAt(I);
		const FPersonHandle King = World.GetRulerOf(D.Civ);
		if (!King.IsSet() || !World.GetEntities().FindPerson(D.Person)) { continue; }
		TArray<FPersonHandle> Peers;
		Officials(World, D.Civ, D.Person, Peers);
		AddFrom(World, Peers, TEXT("Fear"), King, -OP.DefianceFear, TEXT("DefianceUnpunished"));
	}

	// 谋划：成了、作废、过期
	for (FScheme& S : World.Edicts.Schemes)
	{
		if (S.Status != ESchemeStatus::Active) { continue; }
		const bool bDeadline = Turn >= S.Deadline;
		const int32 Verdict = JudgeScheme(World, S, bDeadline);
		if (Verdict > 0) { EndScheme(World, S, ESchemeStatus::Succeeded); }
		else if (Verdict < 0) { EndScheme(World, S, S.Goal == TEXT("Protect") ? ESchemeStatus::Failed : ESchemeStatus::Void); }
		else if (bDeadline) { EndScheme(World, S, ESchemeStatus::Failed); }   // 过期就是没成，不罚
	}

	// 年号：王换人自动改元（不加名分、不花钱）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!King.IsSet()) { continue; }
		FCivEdictState& S = World.Edicts.Civs.FindOrAdd(Civ);
		if (S.ReignKing == King && !S.Reign.IsNone()) { continue; }
		S.ReignCount += 1;
		S.ReignStartTurn = Turn;
		S.ReignKing = King;
	}
	// 年号的名字按用过几个从年号表里轮着取（各国错开起点）
	const TArray<FName>& Names = ReignNames();
	if (Names.Num() == 0) { return; }
	for (TPair<FCivilizationHandle, FCivEdictState>& Pair : World.Edicts.Civs)
	{
		FCivEdictState& S = Pair.Value;
		if (S.ReignCount <= 0) { continue; }
		S.Reign = Names[(S.ReignCount - 1 + (int32)Pair.Key.Index * 7) % Names.Num()];
	}
}

} // namespace XWEdicts

namespace XWEdicts
{

FName GetDetail(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command)
{
	return DetailOf(World, Def, Command);
}

void GetCandidates(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictCandidate>& Out)
{
	Out.Reset();
	const FPersonHandle King = World.GetRulerOf(Civ);
	const FErrandKindDef* Kind = XWErrands::FindKind(Def.PlanKind.IsNone() ? Def.ErrandKind : Def.PlanKind);
	const TArray<EAttribute> Attrs = Kind && Kind->Attributes.Num() > 0 ? Kind->Attributes : TArray<EAttribute>{ EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
	{
		if (P.Civilization != Civ || P.bProtagonist || P.bGranted || P.IsMonster() || !P.IsStanding() || !XWLifeStage::IsAdult(P) || H == King) { return; }
		FEdictCandidate C;
		C.Person = H;
		float Sum = 0.0f;
		for (EAttribute A : Attrs) { Sum += P.GetEffectiveAttribute(A); }
		C.Attr = Sum / Attrs.Num();
		C.Grace = XWAuthority::GetRegard(World, H, King).Grace;
		C.Score = C.Grace + C.Attr;
		C.Busy = XWErrands::CountActiveOf(World, H);
		Out.Add(C);
	});
	Out.StableSort([](const FEdictCandidate& A, const FEdictCandidate& B) { return (A.Busy > 0) != (B.Busy > 0) ? A.Busy == 0 : A.Score > B.Score; });
}

FEdictEstimate Estimate(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Command)
{
	FEdictEstimate E;
	const FEdictDef* Def = Command.Id.IsNone() ? FindByVerb(Command.Verb) : Find(Command.Id);
	if (!Def) { return E; }
	E.bInstant = Def->Settle == EEdictSettle::Instant;
	if (!E.bInstant)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(Def->PlanKind.IsNone() ? Def->ErrandKind : Def->PlanKind);
		E.Turns = Command.Deadline > 0 ? Command.Deadline : (Kind ? Kind->DefaultTurns : 0);
	}
	E.Amount = Command.Amount;
	const float Need = FMath::Max(0.0f, Command.Amount) + Def->Gold;
	if (Need > 0.0f)
	{
		E.GoldBefore = XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold);
		E.GoldAfter = E.GoldBefore - Need;
		E.Budget = E.GoldBefore >= Need * 1.5f ? FName(TEXT("Enough")) : E.GoldBefore >= Need ? FName(TEXT("Tight")) : FName(TEXT("Short"));
	}
	E.City = Command.TargetCity.IsSet() ? Command.TargetCity : Command.City;
	return E;
}

} // namespace XWEdicts
