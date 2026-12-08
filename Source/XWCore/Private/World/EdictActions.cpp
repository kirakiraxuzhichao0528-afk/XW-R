// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令的检查、执行与结算（表、过审在 Edicts.cpp）

#include "World/Edicts.h"
#include "World/Aging.h"
#include "World/YogStart.h"
#include "World/EdictsShared.h"
#include "World/EdictActionsShared.h"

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

static FCommandResult CheckAmend(const FXWWorld& World, const FXWCommand& C);   // 改（下原指令的敕令在指令层的关卡里也要过）
static FAmendDone& AmendDone();

namespace Shared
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
	void Note(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FName Id, FPersonHandle Person, FPersonHandle Other,
		FCivilizationHandle OtherCiv, FCityHandle City, int32 Count, float Amount, FName Detail)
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

	/** 敕令的细目：任官是被换下的人那个官职（总督先认）；宣战是战争目标（`Ids[0]`，`WarGoals.csv`）；别的空着 */
	static FName DetailOf(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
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

	/** 对两个人下的敕令（成全与拆散）：Target 是一个，People[0] 是另一个 */
	bool IsPairEdict(FName Id) { return Id == TEXT("PermitMarriage") || Id == TEXT("ForbidMarriage") || Id == TEXT("Separate") || Id == TEXT("Mediate"); }   // 调解也是两个人

	/** 拆散的流放地（拆散是流放或贬斥其中一方）：本国离另一方最远的城（不是他现在住的、也不是另一方住的） */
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
	static void Subjects(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, FPersonHandle& OutPerson, FPersonHandle& OutOther, FCivilizationHandle& OutCiv, FCityHandle& OutCity)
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
		if (IsPairEdict(Def.Id)) { OutOther = C.People.Num() > 0 ? C.People[0] : FPersonHandle(); }   // 成全与拆散：两个人
		if (const FPerson* T = World.GetEntities().FindPerson(OutPerson); T && !OutCiv.IsSet() && T->Civilization != CivOfIssuer(World, C)) { OutCiv = T->Civilization; }
		if (const FCity* City = World.GetCities().Find(OutCity); City && !OutCiv.IsSet()) { OutCiv = City->Civilization; }
	}

	/** 下令的是犹格之国的王（主角）（召见的次数只管这一国） */
	static bool IsYogKing(const FXWWorld& World, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		return Civ.IsSet() && Civ == XWYogStart::FindYogCivilization(World);
	}

	static int32 YearOf(const FXWWorld& World) { return (World.GetCurrentTurn() - 1) / FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 他和这一国开着的某卷突发案有关：负责人、递奏章的人、主题里的人（直接读文书骨架的案与奏章记录） */
	static bool InSuddenCase(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who)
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
	static void PayIssued(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FEdictParams& P = Params();
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		World.Edicts.Civs.FindOrAdd(Civ).LastIssued.Add(Def.Id, World.GetCurrentTurn());
		if (UsesCourt(World, Def, C)) { ++World.Court.EdictsUsed; }   // 占这次临世一次
		if (Def.Id == TEXT("Summon") && IsYogKing(World, C))   // 召见的次数
		{
			if (World.Court.Segment != INDEX_NONE) { ++World.Court.SummonsUsed; }
			else
			{
				const int32 Year = YearOf(World);
				if (World.Court.SummonYear != Year) { World.Court.SummonYear = Year; World.Court.SummonsThisYear = 0; }
				World.Court.SummonsThisYear += 1 + C.People.Num();   // 按人数算，一起召见的同在一个小空间
			}
		}
		if (Def.Gold > 0.0f) { XWHoldings::Spend(World, FHolder::Treasury(Civ), EYieldType::Gold, Def.Gold, Def.Id); }

		if (NeedsReview(World, Def, C))
		{
			const FEdictReviewResult R = Review(World, Civ, Def, C);
			for (const FEdictVote& V : R.Votes)
			{
				const FNetNode Who = FNetNode::Of(V.Person);
				if (C.Review == static_cast<uint8>(EEdictReviewMode::Pressure))   // 施压：所有审的人对王的恩都降
				{
					XWNetwork::Add(World, Who, TEXT("Respect"), FNetNode::Of(King), -P.PressureRespect, TEXT("EdictPressure"));
					XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.PressureHatred, TEXT("EdictPressure"));
				}
				if (!R.bPassed && !V.bYes) { XWNetwork::Add(World, Who, TEXT("Hatred"), FNetNode::Of(King), P.ForceHatred, TEXT("EdictForced")); }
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
		if (Def.bHarms && C.Target.IsSet()) { BreakSpares(World, Civ, C.Target); }   // 答应过保他的
		FPersonHandle Person, Other;
		FCivilizationHandle OtherCiv;
		FCityHandle City;
		Subjects(World, Def, C, Person, Other, OtherCiv, City);
		Note(World, EWorldEventKind::EdictIssued, Civ, Def.Id, C.Actor.IsSet() ? C.Actor : Person, Other, OtherCiv, City, 0, 0.0f, DetailOf(World, Def, C));   // 细目（神谕按敕令 Id 与细目认）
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

	FCommandResult CheckGlobal(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		if (UsesCourt(World, Def, C))   // 犹格之国：只在临世里下、一次临世 CourtUses 道（临世之间不能下敕令）
		{
			if (World.Court.Segment == INDEX_NONE) { return Fail(TEXT("EdictNotInCourt"), TEXT("Command.EdictNotInCourt")); }   // 直接读世界的临世一段（敕令 L3 不往上调临世 L5）
			if (World.Court.EdictsUsed >= Params().CourtUses) { return Fail(TEXT("EdictUsesOut"), TEXT("Command.EdictUsesOut")); }
		}
		if (!IsUnlocked(World, Civ, Def)) { return Fail(TEXT("EdictLocked"), TEXT("Command.EdictLocked")); }
		if (const int32 Left = GetCooldownLeft(World, Civ, Def); Left > 0) { return FailText(TEXT("EdictCooldown"), XWText::Fmt(TEXT("Command.EdictCooldown"), TEXT("Turns"), XWText::Int(Left))); }
		if (Def.Gold > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < Def.Gold) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		return Ok();
	}

	/** 解锁、冷却、金币、过审（下原指令的敕令和新敕令都走这一段） */
	static FCommandResult CheckCommon(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		if (Def.Id == TEXT("Summon") && IsYogKing(World, C))   // 召见：临世里 SummonsPerCourt 次；临世之间每年 SummonsPerYear 位，只召见突发案有关的人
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
				if (Used + 1 + C.People.Num() > Params().SummonsPerYear) { return Fail(TEXT("SummonsOut"), TEXT("Command.SummonsOut")); }   // 每年至多 SummonsPerYear 位
			}
		}
		if (const FCommandResult G = CheckGlobal(World, Def, C); !G.bOk) { return G; }
		if (NeedsReview(World, Def, C))
		{
			const FEdictReviewResult R = Review(World, Civ, Def, C);
			if (!R.bPassed && C.Review != static_cast<uint8>(EEdictReviewMode::Force))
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

	// --- 指令层的关卡：下原指令的敕令 + 基础敕令对所有文明卡动词 ---------------

	static bool GateCheck(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		const FEdictDef* Def = FindByVerb(C.Verb);
		if (!Def) { return true; }
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		if (Def->bGateAll && !IsUnlocked(World, Civ, *Def)) { OutFail = Fail(TEXT("EdictLocked"), TEXT("Command.EdictLocked")); return false; }
		if (C.Amends != INDEX_NONE)   // 修改后批准下的是包原指令的敕令（任命官职等）：同样要过「改」那一关
		{
			const FCommandResult A = CheckAmend(World, C);
			if (!A.bOk) { OutFail = A; return false; }
		}
		if (!IsKingEdict(World, C)) { return true; }
		const FCommandResult R = CheckCommon(World, *Def, C);
		if (!R.bOk) { OutFail = R; return false; }
		return true;
	}

	static void GatePaid(FXWWorld& World, const FXWCommand& C)
	{
		const FEdictDef* Def = FindByVerb(C.Verb);
		if (!Def) { return; }
		if (C.Amends != INDEX_NONE && AmendDone()) { AmendDone()(World, C.Amends, C.Issuer); }   // 下成了那一本记「改了」
		if (!IsKingEdict(World, C)) { return; }
		PayIssued(World, *Def, C);
		NoteDone(World, *Def, C, 1);   // 原指令已经执行完
	}

	static FXWCommandGateRegistrar GGate(&GateCheck, &GatePaid);
}

namespace
{
	FXWEventListenerRegistrar GPolicyEvents(&OnPolicyEvent, nullptr);
	FXWEventListenerRegistrar GErrandListen(&OnErrandEnded, nullptr);

	/** 优先晋升：他晋升了就撤掉点名 */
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
		XW_DIAG_SCOPE("Mod: Policies(Edicts)");   // 性能取样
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
		if ((E->Goal == TEXT("Inspect") || E->Goal == TEXT("Watch")) && XWOffices::ServesIn(World, Target.Person, TEXT("Inst.Audit"))) { Add(TEXT("Office"), TEXT("Censor"), Pa.CensorProgressPct); }   // 审计院的官办巡察、监视
		if (E->GrantDivinity > 0.0f && Pa.TrainingDivinityStep > 0.0f) { Add(TEXT("Grant"), TEXT("Divinity"), 10.0f * E->GrantDivinity / Pa.TrainingDivinityStep); }   // 历练：授权的神性加快
		const FEdictDef* Def = Find(EdictOfGoal(E->Goal));
		if (Def && (Def->Class == EEdictClass::Foreign || Def->bSecret))   // 使馆：只在首都，本国所有人对外、密谕推得更远
		{
			const FCityHandle Home = World.GetCities().GetCapitalOf(P->Civilization);
			const float Embassy = XWModifiers::Apply(World, FModifierTarget::OfCity(Home), TEXT("EnvoyErrandPct"), 0.0f);
			if (Embassy > 0.0f) { Add(TEXT("Building"), TEXT("Embassy"), Embassy); }
		}
	}

	FXWModifierProviderRegistrar GProgress(&ProvideProgress);

	/** 赈灾：钱到了的城，几年里安宁加一些；大赦：赦免过的城几年里民心回暖 */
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
	 * 讨价还价许诺「事后回城休养」：差事办完，许诺过的人开始休养 `BargainRestTurns` 回合；
	 * 休养期间王又派他办差事算违约（信任 −、恨 +，不扣名分），休满在回合结算里算兑现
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
				XWNetwork::Add(World, Who, TEXT("Hatred"), To, P.BrokenHatred, TEXT("RestBroken"));
			}
		}
	}

	FXWEventListenerRegistrar GRestListen(&OnRestPromise, nullptr);

	/** 听令：抗旨记下（几回合内王没罚他就威掉）；保他记一份承诺；贬斥、处死、撤恩宠了他就算罚了 */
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

	/** 国策分阶段推的那一票：照「立国策」那一行（利害）过审，审议按政体 */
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
}

// --- 差遣外派 --------------------------------------------------------------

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
		if (C.Tiles.Num() == 0) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTile")); }   // 营建没选到地块：写缺的是地块，不写含糊的「有效的目标」
		FCommandResult Out;
		if (D.Check && !D.Check(World, C, Out)) { Out.bOk = false; return Out; }
		return Ok();
	}
}

void SetDispatch(FName EdictId, const FEdictDispatch& Dispatch) { Dispatches().Add(EdictId, Dispatch); }

namespace
{
	/** 差遣外派没带格、登记方会填的：填一份（批准神迹祈愿时当场挑一队）；不用填返回 false，填不出 OutFail */
	bool FillDispatch(const FXWWorld& World, const FXWCommand& C, FXWCommand& Out, FCommandResult& OutFail)
	{
		const FEdictDispatch* D = C.Verb == ECommandVerb::IssueEdict ? Dispatches().Find(C.Id) : nullptr;
		if (!D || !D->Fill || C.Tiles.Num() > 0 || C.Targets.Num() > 0) { return false; }
		Out = C;
		if (!D->Fill(World, Out)) { OutFail = Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTeam")); return true; }
		OutFail = Ok();
		return true;
	}
}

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

/** 量刑的三样（罚俸、降职、下狱）：贪腐线索、瞒灾追责的量刑改刑时能互换（不同种） */
static bool IsSentenceEdict(FName Id) { return Id == FName(TEXT("DockPay")) || Id == FName(TEXT("Demote")) || Id == FName(TEXT("Imprison")); }

/** 改：临世里、案里一本带敕令提议的奏章（不是拟回来的一组），只在同一种里改 */
static FCommandResult CheckAmend(const FXWWorld& World, const FXWCommand& C)
{
	const FAmendTarget T = AmendLookup() ? AmendLookup()(World, C.Amends, CivOfIssuer(World, C)) : FAmendTarget();
	const FEdictDef* Def = C.Verb == ECommandVerb::IssueEdict || C.Verb == ECommandVerb::Num ? Find(C.Id) : FindByVerb(C.Verb);   // 包原指令的：Id 是栏里挑的，敕令看动词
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
	{
		FXWCommand Filled;
		FCommandResult FillR;
		if (FillDispatch(World, C, Filled, FillR)) { return FillR.bOk ? Check(World, Filled) : FillR; }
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
	if (C.Issuer != World.GetProtagonist() && C.Issuer != World.GetRulerOf(CivOfIssuer(World, C))) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }   // 主角或别国的王
	FCommandResult R = CheckCommon(World, *Def, C);
	if (!R.bOk) { return R; }
	R = CheckTarget(World, *Def, C);
	if (!R.bOk) { return R; }
	if (const FEdictDispatch* D = Dispatches().Find(Def->Id))   // 差遣外派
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
	if (C.Amends != INDEX_NONE)   // 改：照常下（带上案号），下成了那一本记「改了」
	{
		FXWCommand Plain = C;
		Plain.Amends = INDEX_NONE;
		if (AmendLookup()) { Plain.Case = AmendLookup()(World, C.Amends, CivOfIssuer(World, C)).Case; }
		const FCommandResult R = Execute(World, Plain);
		if (R.bOk && AmendDone()) { AmendDone()(World, C.Amends, C.Issuer); }
		return R;
	}
	{
		FXWCommand Filled;
		FCommandResult FillR;
		if (FillDispatch(World, C, Filled, FillR)) { return FillR.bOk ? Execute(World, Filled) : FillR; }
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
	if (const FEdictDispatch* D = Dispatches().Find(Def->Id); D && (!D->Run || !D->Run(World, C))) { return Fail(TEXT("DispatchFailed"), TEXT("Command.EdictDispatchFailed")); }   // 差遣外派：人先派出去，派不出去不记账
	if (bPay) { PayIssued(World, *Def, C); }
	if (C.Scheme != INDEX_NONE)
	{
		if (FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Id == C.Scheme; })) { ++S->EdictCount; }
	}
	else if (C.Source == ECommandSource::Rule)   // 规则兜底的王下的令对象正好是在谋的对象：记到那一桩下（只归类）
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
	if (auto* const* After = AfterExecute().Find(Def->Id)) { (*After)(World, C); }   // 召见开对话
	return Ok();
}

// --- 年号 -----------------------------------------------------------------

FString GetReignText(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivEdictState* S = World.Edicts.Civs.Find(Civ);
	if (!S || S->Reign.IsNone()) { return FString(); }
	const int32 Year = (World.GetCurrentTurn() - S->ReignStartTurn) / TurnsPerYear(World) + 1;
	return XWText::Fmt(TEXT("Edicts.ReignYear"), TEXT("Reign"), FText::FromString(XWData::Text(TEXT("ReignNames"), S->Reign.ToString(), TEXT("Name"))), TEXT("Year"), XWText::Int(Year));
}

// --- 谋划 -----------------------------------------------------------------

int32 GetSchemeLimit(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FEdictParams& P = Params();
	int32 N = XWRegime::GetSchemeSlots(World, Civ);   // 政体表的谋划数 + 王庭楼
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
	if (C.Issuer != World.GetProtagonist() && C.Issuer != World.GetRulerOf(Civ)) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }   // 主角或别国的王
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
	else if (const FPerson* P = World.GetEntities().FindPerson(C.Target)) { S.StartValue = static_cast<int32>(P->Rank); }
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

	// 讨价还价许诺的「事后回城休养」：休养一回合少一回合，休满算兑现
	World.GetEntities().ForEachPerson([&World, &P](FPersonHandle H, const FPerson& Person)
	{
		const FPersonHandle King = Person.Civilization.IsSet() ? World.GetRulerOf(Person.Civilization) : FPersonHandle();
		if (!King.IsSet() || XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft")) <= 0) { return; }
		XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft"), -1);
		if (XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("RestLeft")) <= 0) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Gratitude"), FNetNode::Of(King), P.KeptGratitude, TEXT("RestKept")); }
	});

	// 抗旨的人几回合内没受罚：本国二级职位的人对王畏惧降（威掉）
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
		S.Reign = Names[(S.ReignCount - 1 + static_cast<int32>(Pair.Key.Index) * 7) % Names.Num()];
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
		if (XWAging::IsAtLifespan(World, H, P)) { return; }   // 到了寿命、年头可能老死的不派（派出去半路死了，差事白办、给的条件白付）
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
	const bool bSurprise = Def->Id == FName(TEXT("SurpriseWar")), bHoly = Def->Id == FName(TEXT("HolyWar"));
	if ((bSurprise || bHoly || Def->Id == FName(TEXT("DeclareWar"))) && Command.TargetCiv.IsSet())   // 宣战三种：写对方与别国的关系、本国厌战各变多少（同 Diplomacy.cpp DoDeclareWar 的数）
	{
		const FDiplomacyParams& DP = World.DiplomacyParams;
		const float Us = bSurprise ? DP.OpinionWarOnUsSurprise : bHoly ? DP.OpinionWarOnUsHoly : DP.OpinionWarOnUsFormal;
		const float Others = bSurprise ? DP.OpinionWarOnOthersSurprise : bHoly ? DP.OpinionWarOnOthersHoly : DP.OpinionWarOnOthersFormal;
		const float Despair = bSurprise ? DP.WearinessDespairSurpriseWar : bHoly ? DP.WearinessDespairFormalWar * DP.HolyWarWearinessScale : DP.WearinessDespairFormalWar;
		TArray<FCivilizationHandle> Known;
		XWDiplomacy::GetKnownCivilizations(World, Civ, Known);
		const int32 NOthers = FMath::Max(0, Known.Num() - (Known.Contains(Command.TargetCiv) ? 1 : 0));
		const FCivilization* T = World.GetEntities().FindCivilization(Command.TargetCiv);
		E.Effect = XWText::Fmt(TEXT("Edict.Estimate.War"), TEXT("Civ"), FText::FromString(T ? T->Name : FString()), TEXT("Us"), XWText::Int(FMath::RoundToInt(Us)), TEXT("N"), XWText::Int(NOthers), TEXT("Others"), XWText::Int(FMath::RoundToInt(Others)), TEXT("Despair"), XWText::Int(FMath::RoundToInt(Despair)));
	}
	if (Def->Id == FName(TEXT("Guard")) && Command.TargetCiv.IsSet())   // 戒备：几年后能正式宣战（Diplomacy.cpp 正式宣战要戒备满 GuardTurnsBeforeWar 回合）
	{
		const int32 Years = FMath::Max(1, FMath::CeilToInt(static_cast<float>(World.DiplomacyParams.GuardTurnsBeforeWar) / FMath::Max(1, World.AgingParams.TurnsPerYear)));
		const FCivilization* T = World.GetEntities().FindCivilization(Command.TargetCiv);
		const TCHAR* Key = XWDiplomacy::HasBorderControl(World, Civ) ? TEXT("Edict.Estimate.Guard") : TEXT("Edict.Estimate.GuardLocked");   // 没解锁边境控制：满期也宣不了，写明
		E.Effect = XWText::Fmt(Key, TEXT("Civ"), FText::FromString(T ? T->Name : FString()), TEXT("Years"), XWText::Int(Years));
	}
	if (Command.Target.IsSet())   // 对人的赏罚写出数（照文明：预计要有数，不只写「立即生效」）
	{
		const FRevenueParams& RP = XWParams::Get<FRevenueParams>();
		const int32 PerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
		if (Def->Id == FName(TEXT("DockPay")))
		{
			const float Lost = XWRevenue::GetSalary(World, Command.Target) * FMath::CeilToInt(RP.DockPayYears * PerYear);
			E.Effect = XWText::Fmt(TEXT("Edict.Estimate.DockPay"), TEXT("Years"), XWText::Int(FMath::RoundToInt(RP.DockPayYears)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Lost)), TEXT("Hate"), XWText::Int(FMath::RoundToInt(RP.DockPayHatred)));
		}
		else if (Def->Id == FName(TEXT("Recover")))
		{
			const float Take = FMath::Min(XWRevenue::GetExposed(World, Command.Target), FMath::Max(0.0f, XWHoldings::Get(World, FHolder::OfPerson(Command.Target), EYieldType::Gold)));
			E.Effect = XWText::Fmt(TEXT("Edict.Estimate.Recover"), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Take)), TEXT("Hate"), XWText::Int(FMath::RoundToInt(RP.RecoverHatred)));
		}
	}
	return E;
}

} // namespace XWEdicts
