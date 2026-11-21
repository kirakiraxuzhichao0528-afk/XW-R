// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Errands.h"
#include "Core/XWArchive.h"
#include "World/ErrandPlans.h"
#include "World/Holdings.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Modifiers.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetErrandStatusId(EErrandStatus Status)
{
	switch (Status)
	{
	case EErrandStatus::Active:    return TEXT("Active");
	case EErrandStatus::Succeeded: return TEXT("Succeeded");
	case EErrandStatus::Failed:    return TEXT("Failed");
	case EErrandStatus::Abandoned: return TEXT("Abandoned");
	default:                       return TEXT("?");
	}
}

const TCHAR* GetErrandGradeId(EErrandGrade Grade)
{
	switch (Grade)
	{
	case EErrandGrade::Common:  return TEXT("Common");
	case EErrandGrade::Medium:  return TEXT("Medium");
	case EErrandGrade::High:    return TEXT("High");
	case EErrandGrade::Perfect: return TEXT("Perfect");
	default:                    return TEXT("?");
	}
}

namespace
{
	const FName ErrandOrgKind(TEXT("Errand"));
	const FName MemberKind(TEXT("ErrandMember"));
	const FName LeaderKind(TEXT("ErrandLeader"));

	TArray<FErrandKindDef>& ErrandKindStorage() { static TArray<FErrandKindDef> T; return T; }
	TArray<FRewardPoolRow>& ErrandPoolStorage() { static TArray<FRewardPoolRow> T; return T; }
	bool& ErrandKindsLoaded() { static bool b = false; return b; }
	bool& ErrandPoolsLoaded() { static bool b = false; return b; }

	void ErrandLoadKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Secret"), TEXT("DefaultTurns"), TEXT("Attributes"), TEXT("Secrecy"), TEXT("RewardTags"), TEXT("Walks"), TEXT("Occupies") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ErrandKinds.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FErrandKindDef> Out;
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FErrandKindDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("ErrandKinds"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Secret")), D.bSecret, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("DefaultTurns")), D.DefaultTurns, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Attributes"), &GetAttributeId, D.Attributes, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Secrecy")), D.Secrecy, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("RewardTags"), D.RewardTags);
			XWData::ParseBoolCell(T, Row, C(TEXT("Walks")), D.bWalks, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Occupies")), D.bOccupies, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Ongoing")), D.bOngoing, OutErrors);   // 一直做的（L9c 派遣树）
			if (D.DefaultTurns <= 0) { OutErrors.Add(T.Where(Row, TEXT("DefaultTurns")) + TEXT(" must be positive")); }
			if (D.Attributes.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Attributes")) + TEXT(" needs at least one attribute")); }
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}
		ErrandKindStorage() = MoveTemp(Out);
		ErrandKindsLoaded() = true;
	}

	void ErrandLoadPools(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Tags"), TEXT("Yield"), TEXT("Amount"), TEXT("Item"),
			TEXT("WeightCommon"), TEXT("WeightMedium"), TEXT("WeightHigh"), TEXT("WeightPerfect"), TEXT("Grade") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("RewardPools.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FRewardPoolRow> Out;
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FRewardPoolRow D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			XWData::ParseIdList(T, Row, TEXT("Tags"), D.Tags);
			D.Item = XWData::ParseIdCell(T, Row, TEXT("Item"));   // 道具类（L5b）：Appeasement / Equipment / Research，Yield 不用填
			if (D.Item.IsNone()) { XWData::ParseEnumCell(T, Row, TEXT("Yield"), &GetYieldId, D.Yield, OutErrors); }
			else if (D.Item != TEXT("Appeasement") && D.Item != TEXT("Equipment") && D.Item != TEXT("Research")
				&& D.Item != TEXT("Blueprint") && D.Item != TEXT("LeafMap") && D.Item != TEXT("Clue"))   // 构筑图纸、宝图、线索：探索发（L5d）
			{
				OutErrors.Add(T.Where(Row, TEXT("Item")) + TEXT(" must be Appeasement, Equipment, Research, Blueprint, LeafMap or Clue"));
			}
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Amount")), D.Amount, OutErrors);
			const TCHAR* WeightColumns[(int32)EErrandGrade::Num] = { TEXT("WeightCommon"), TEXT("WeightMedium"), TEXT("WeightHigh"), TEXT("WeightPerfect") };
			for (int32 G = 0; G < (int32)EErrandGrade::Num; ++G) { XWData::ParseFloatOrZero(T, Row, C(WeightColumns[G]), D.Weights[G], OutErrors); }
			if (D.Tags.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Tags")) + TEXT(" needs at least one tag")); }
			D.Grade = XWData::ParseIdCell(T, Row, TEXT("Grade"));
			static const TSet<FName> Grades = { TEXT("D"), TEXT("C"), TEXT("B"), TEXT("A"), TEXT("S") };
			if ((D.Item == TEXT("Blueprint")) != !D.Grade.IsNone() || (!D.Grade.IsNone() && !Grades.Contains(D.Grade)))
			{
				OutErrors.Add(T.Where(Row, TEXT("Grade")) + TEXT(" must be D, C, B, A or S on Blueprint rows and empty on the others"));
			}
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}
		ErrandPoolStorage() = MoveTemp(Out);
		ErrandPoolsLoaded() = true;
	}

	FXWDataTableRegistrar GErrandKindTable(TEXT("ErrandKinds"), [](TArray<FString>& OutErrors) { ErrandLoadKinds(OutErrors); });
	FXWDataTableRegistrar GRewardPoolTable(TEXT("RewardPools"), [](TArray<FString>& OutErrors) { ErrandLoadPools(OutErrors); });
	FXWTextRefreshRegistrar GErrandKindText([]() { for (FErrandKindDef& D : ErrandKindStorage()) { D.DisplayName = XWData::Text(TEXT("ErrandKinds"), D.Id.ToString(), TEXT("Name")); } });

	const FErrandParams& ErrandParams() { return XWParams::Get<FErrandParams>(); }
	XWErrands::FSkimRate& SkimRate() { static XWErrands::FSkimRate Rate = nullptr; return Rate; }

	/** 第一次用时读表（同别的内容表） */
	const TArray<FErrandKindDef>& ErrandKinds()
	{
		if (!ErrandKindsLoaded()) { TArray<FString> Errors; ErrandLoadKinds(Errors); XWData::LogErrors(TEXT("ErrandKinds"), Errors); }
		return ErrandKindStorage();
	}

	const TArray<FRewardPoolRow>& ErrandPools()
	{
		if (!ErrandPoolsLoaded()) { TArray<FString> Errors; ErrandLoadPools(Errors); XWData::LogErrors(TEXT("RewardPools"), Errors); }
		return ErrandPoolStorage();
	}

	FErrand* ErrandFindMutable(FXWWorld& World, int32 Id)
	{
		return World.Errands.List.FindByPredicate([Id](const FErrand& E) { return E.Id == Id; });
	}

	/**
	 * 城里的岗位（一直做、不走路的：耕地、楼里工作）：不算在忙，派别的事时自动放下（L9c 派遣树）。
	 * 一人一事（2.0 落地 B5-5，主会话定乙）：别的差事都算忙——在外面一直做的（驻守、侦察、跑商）也算，开新的就拒
	 */
	bool ErrandIsPost(const FErrand& E)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
		return Kind && Kind->bOngoing && (!Kind->bWalks || E.Kind == FName(TEXT("Travel")));   // 「在路上」（Travel，B5-5）也换得掉：到了地方开正式那一桩时收尾
	}

	/** 一直做的差事（耕地、楼里工作、驻守、侦察、跑商）：没有期限、没有进度；FindOngoingOf 找它，FindActiveOf 不找 */
	bool ErrandIsOngoing(const FErrand& E)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
		return Kind && Kind->bOngoing;
	}

	bool ErrandIsBusy(const FXWWorld& World, FPersonHandle Person)
	{
		return World.Errands.List.ContainsByPredicate([Person](const FErrand& E)
			{ return E.Status == EErrandStatus::Active && (E.Leader == Person || E.Members.Contains(Person)) && !ErrandIsPost(E); });
	}

	float ErrandPersonPower(const FPerson& P, const TArray<EAttribute>& Attributes)
	{
		float Sum = 0.0f;
		for (EAttribute A : Attributes) { Sum += P.GetEffectiveAttribute(A); }
		return Attributes.Num() > 0 ? Sum / Attributes.Num() : 0.0f;
	}

	float ErrandPersonPower(const FPerson& P, const FErrandKindDef& Kind) { return ErrandPersonPower(P, Kind.Attributes); }

	/** 这桩差事这个子目标挑的做法（L8b-3；没挑返回空） */
	const FErrandMethodDef* ErrandMethod(const FErrand& E) { return E.PlanMethod.IsNone() ? nullptr : XWErrandPlans::FindMethod(E.Kind, E.PlanNode, E.PlanMethod); }

	/** 小队里还活着的人（队长在前） */
	void ErrandGetAlive(const FXWWorld& World, const FErrand& E, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		if (World.GetEntities().FindPerson(E.Leader)) { Out.Add(E.Leader); }
		for (FPersonHandle M : E.Members) { if (World.GetEntities().FindPerson(M)) { Out.Add(M); } }
	}

	void ErrandNote(FXWWorld& World, EWorldEventKind Kind, const FErrand& E, float Amount = 0.0f)
	{
		FWorldEvent Ev;
		Ev.Kind = Kind;
		Ev.Person = E.Leader;
		Ev.Civ = E.Beneficiary.AsCivilization();
		Ev.Id = E.Kind;
		Ev.Count = E.Id;
		Ev.Amount = Amount;
		Ev.Tile = E.TargetTile;
		XWEvents::Note(World, MoveTemp(Ev));
	}

	/** 结束：撤下小队的标签、组织断绝、剩下的授权退回、发「差事结束」 */
	void ErrandFinish(FXWWorld& World, FErrand& E, EErrandStatus Status)
	{
		E.Status = Status;
		E.EndTurn = World.GetCurrentTurn();
		World.Errands.Nudged.Remove(E.Id);   // 拨过还没判就结束了：作废（L5f）
		const FName Reason(TEXT("ErrandEnded"));
		if (E.Leader.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(E.Leader), LeaderKind, E.Organization, false, Reason); }
		for (FPersonHandle P : E.Members) { XWNetwork::SetLabel(World, FNetNode::Of(P), MemberKind, E.Organization, false, Reason); }
		XWNetwork::SetLabel(World, FNetNode::Of(E.Leader), MemberKind, E.Organization, false, Reason);
		if (FNetOrganization* Org = XWNetwork::FindOrganizationMutable(World, E.Organization)) { Org->bEnded = true; }

		// 授权的金币：队长还拿得出就退回原处，按他的贪率扣下一份（私吞，L4-4）
		if (E.GrantGold > 0.0f && World.GetEntities().FindPerson(E.Leader))
		{
			const FHolder Leader = FHolder::OfPerson(E.Leader);
			const float Skim = SkimRate() ? FMath::Clamp(SkimRate()(World, E.Leader), 0.0f, 1.0f) : 0.0f;
			const float Back = FMath::Min(E.GrantGold, XWHoldings::Get(World, Leader, EYieldType::Gold)) * (1.0f - Skim);
			const FHolder From = E.Beneficiary.IsSet() ? E.Beneficiary : FHolder::Treasury(World.GetEntities().FindPerson(E.Leader)->Civilization);
			if (Back > 0.0f) { XWHoldings::Transfer(World, Leader, From, EYieldType::Gold, Back, TEXT("ErrandRefund"), E.Leader); }
		}
		ErrandNote(World, EWorldEventKind::ErrandEnded, E, Status == EErrandStatus::Succeeded ? (float)E.Grade : -1.0f);
	}

	/** 办成：定评价、按标签抽奖、奖励进受益人的持有 */
	void ErrandSucceed(FXWWorld& World, FErrand& E)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
		const FErrandParams& P = ErrandParams();
		bool bHurt = false;
		auto Check = [&World, &bHurt](FPersonHandle H)
		{
			const FPerson* Who = World.GetEntities().FindPerson(H);
			if (!Who || Who->IsIncapacitated()) { bHurt = true; }
		};
		Check(E.Leader);
		for (FPersonHandle M : E.Members) { Check(M); }
		const int32 Total = FMath::Max(1, E.Deadline - E.StartTurn);
		const float LeftShare = (float)(E.Deadline - World.GetCurrentTurn()) / Total;
		const int32 Score = (E.Exposures == 0 ? 1 : 0) + (bHurt ? 0 : 1) + (LeftShare >= P.EvalTurnsLeftShare ? 1 : 0);
		E.Grade = (EErrandGrade)FMath::Clamp(Score, 0, (int32)EErrandGrade::Num - 1);

		// 奖池：带种类任一标签的行，按这一档的权重抽一行（`C0-12`，按标签要）
		if (Kind && Kind->RewardTags.Num() > 0)
		{
			TArray<const FRewardPoolRow*> Rows;
			float Sum = 0.0f;
			for (const FRewardPoolRow& R : ErrandPools())
			{
				const float W = R.Weights[(int32)E.Grade];
				if (W <= 0.0f || !R.Item.IsNone() || !R.Tags.ContainsByPredicate([Kind](FName T) { return Kind->RewardTags.Contains(T); })) { continue; }   // 道具类由使用方发
				Rows.Add(&R);
				Sum += W;
			}
			if (Sum > 0.0f)
			{
				float Pick = World.GetRandom(EXWRandom::Errands).FRandRange(0.0f, Sum);
				for (const FRewardPoolRow* R : Rows)
				{
					Pick -= R->Weights[(int32)E.Grade];
					if (Pick > 0.0f && R != Rows.Last()) { continue; }
					E.Rewards.Add(R->Id);
					if (E.Beneficiary.IsSet()) { XWHoldings::Earn(World, E.Beneficiary, R->Yield, R->Amount, TEXT("ErrandReward")); }
					break;
				}
			}
		}
		ErrandFinish(World, E, EErrandStatus::Succeeded);
	}

	void ErrandCheckDone(FXWWorld& World, FErrand& E)
	{
		if (E.Status != EErrandStatus::Active) { return; }
		const int32 NewStage = FMath::Clamp(FMath::FloorToInt(E.Progress / XWParams::Get<FErrandParams>().StageProgress), 0, 3);
		if (NewStage > E.Stage && E.Progress < 100.0f)
		{
			E.Stage = NewStage;
			if (const FErrandPlanDef* Plan = XWErrandPlans::Find(E.Kind); Plan && !E.PlanNode.IsNone())   // 规划网（L8b-3）：进下一个子目标，等承办人挑做法
			{
				const FName Next = XWErrandPlans::GetNext(*Plan, E.PlanNode, E.PlanMethod);
				if (!Next.IsNone()) { E.PlanNode = Next; E.PlanMethod = NAME_None; E.PlanTried.Reset(); }
			}
			ErrandNote(World, EWorldEventKind::ErrandAdvanced, E, E.Progress);
		}
		if (E.Progress >= 100.0f) { E.Progress = 100.0f; ErrandSucceed(World, E); }
	}
}

namespace XWErrands
{
void SetSkimRate(FSkimRate Rate) { SkimRate() = Rate; }

const FErrandKindDef* FindKind(FName Id)
{
	return ErrandKinds().FindByPredicate([Id](const FErrandKindDef& D) { return D.Id == Id; });
}

const FErrand* Find(const FXWWorld& World, int32 Id)
{
	return World.Errands.List.FindByPredicate([Id](const FErrand& E) { return E.Id == Id; });
}

bool IsBusy(const FXWWorld& World, FPersonHandle Person)
{
	return ErrandIsBusy(World, Person);
}

int32 Start(FXWWorld& World, const FErrandOrder& Order, FString* OutWhy)
{
	auto Fail = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = Why; } return INDEX_NONE; };
	const FErrandKindDef* Kind = FindKind(Order.Kind);
	if (!Kind) { return Fail(TEXT("UnknownKind")); }
	const FPerson* Leader = World.GetEntities().FindPerson(Order.Leader);
	if (!Leader || Leader->IsMonster()) { return Fail(TEXT("NoLeader")); }
	if (ErrandIsBusy(World, Order.Leader)) { return Fail(TEXT("LeaderBusy")); }
	TArray<FPersonHandle> Members;
	for (FPersonHandle M : Order.Members)
	{
		if (M == Order.Leader || Members.Contains(M)) { continue; }
		const FPerson* P = World.GetEntities().FindPerson(M);
		if (!P || P->IsMonster()) { return Fail(TEXT("NoMember")); }
		if (ErrandIsBusy(World, M)) { return Fail(TEXT("MemberBusy")); }
		Members.Add(M);
	}
	const FHolder GrantFrom = Order.GrantFrom.IsSet() ? Order.GrantFrom : FHolder::Treasury(Leader->Civilization);
	if (Order.GrantGold > 0.0f && XWHoldings::Get(World, GrantFrom, EYieldType::Gold) < Order.GrantGold) { return Fail(TEXT("NotEnoughGold")); }
	if (Order.GrantDivinity > 0.0f && XWHoldings::Get(World, GrantFrom, EYieldType::Divinity) < Order.GrantDivinity) { return Fail(TEXT("NotEnoughDivinity")); }

	// 一人一事（B5-5）：手上城里的岗位（耕地、楼里工作）放下，换成这一桩
	{
		TArray<FPersonHandle> Team = Members;
		Team.Add(Order.Leader);
		for (FErrand& Old : World.Errands.List)
		{
			if (Old.Status == EErrandStatus::Active && ErrandIsPost(Old) && (Team.Contains(Old.Leader) || Old.Members.ContainsByPredicate([&Team](FPersonHandle M) { return Team.Contains(M); }))) { ErrandFinish(World, Old, EErrandStatus::Succeeded); }
		}
	}

	FErrand E;
	E.Id = World.Errands.NextId++;
	E.Kind = Order.Kind;
	E.Issuer = Order.Issuer.IsSet() ? Order.Issuer : FNetNode::Of(Leader->Civilization);
	E.Beneficiary = Order.Beneficiary.IsSet() ? Order.Beneficiary : FHolder::Treasury(Leader->Civilization);
	E.Leader = Order.Leader;
	E.Members = MoveTemp(Members);
	E.Target = Order.Target;
	E.TargetTile = Order.TargetTile;
	E.Goal = Order.Goal;
	E.Case = Order.Case;
	E.FromCity = Order.FromCity;
	E.Delegate = Order.Delegate;
	if (!E.Delegate.IsSet()) { if (const FPersonJob* Walk = World.Errands.Walks.Find(Order.Leader)) { E.Delegate = Walk->Delegate; } }   // 一趟外派先后挂的差事都记这一趟的经手人（第 188 问甲）
	E.GrantGold = FMath::Max(0.0f, Order.GrantGold);
	E.GrantDivinity = FMath::Max(0.0f, Order.GrantDivinity);
	E.StartTurn = World.GetCurrentTurn();
	E.Deadline = Kind->bOngoing ? MAX_int32 : E.StartTurn + (Order.Turns > 0 ? Order.Turns : Kind->DefaultTurns);   // 一直做的没有期限
	if (const FErrandPlanDef* Plan = XWErrandPlans::Find(E.Kind); Plan && Plan->Nodes.Num() > 0) { E.PlanNode = Plan->Nodes[0].Id; }   // 规划网的第一个子目标（L8b-3）

	// 关系网络：差事是一个组织，小队对它有「差事队长」「差事成员」（`C0-13`）
	const FString OrgName = XWText::Fmt(TEXT("Errand.OrgName"), TEXT("Kind"), FText::FromString(Kind->DisplayName), TEXT("Leader"), FText::FromString(Leader->Name));
	E.Organization = XWNetwork::CreateOrganization(World, ErrandOrgKind, OrgName, E.Leader);
	const FName Reason(TEXT("ErrandStarted"));
	XWNetwork::SetLabel(World, FNetNode::Of(E.Leader), LeaderKind, E.Organization, true, Reason);
	XWNetwork::SetLabel(World, FNetNode::Of(E.Leader), MemberKind, E.Organization, true, Reason);
	for (FPersonHandle M : E.Members) { XWNetwork::SetLabel(World, FNetNode::Of(M), MemberKind, E.Organization, true, Reason); }

	// 授权：金币进队长的个人持有，神性补进他身上（L1a 持有的账，经手人是队长）
	if (E.GrantGold > 0.0f) { XWHoldings::Transfer(World, GrantFrom, FHolder::OfPerson(E.Leader), EYieldType::Gold, E.GrantGold, TEXT("ErrandGrant"), E.Leader); }
	if (E.GrantDivinity > 0.0f) { XWHoldings::Transfer(World, GrantFrom, FHolder::OfPerson(E.Leader), EYieldType::Divinity, E.GrantDivinity, TEXT("ErrandGrant"), E.Leader); }

	const int32 Id = E.Id;
	if (Kind->bOccupies)   // 占人手（历练）：从专家位、地块上撤下来，办完回来照常派
	{
		TArray<FPersonHandle> Team = E.Members;
		Team.Add(E.Leader);
		for (FPersonHandle P : Team)
		{
			if (const FDistrictHandle D = World.GetDistricts().GetSpecialistDistrict(P); D.IsSet()) { World.GetDistricts().RemoveSpecialist(D, P, World.GetEntities()); }
			if (FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(P))) { City->WorkAssignments.Remove(P); }
		}
	}
	World.Errands.List.Add(MoveTemp(E));
	ErrandNote(World, EWorldEventKind::ErrandStarted, World.Errands.List.Last());
	return Id;
}

void AddProgress(FXWWorld& World, int32 Id, float Delta)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (!E || E->Status != EErrandStatus::Active) { return; }
	E->Progress = FMath::Max(0.0f, E->Progress + Delta);
	ErrandCheckDone(World, *E);
}

void AddReward(FXWWorld& World, int32 Id, FName Reward)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (E && !Reward.IsNone()) { E->Rewards.Add(Reward); }
}

void SetDeadline(FXWWorld& World, int32 Id, int32 Deadline)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (E && E->Status == EErrandStatus::Active) { E->Deadline = FMath::Max(World.GetCurrentTurn() + 1, Deadline); }
}

void Abandon(FXWWorld& World, int32 Id)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (E && E->Status == EErrandStatus::Active) { ErrandFinish(World, *E, EErrandStatus::Abandoned); }
}

void Finish(FXWWorld& World, int32 Id, bool bSucceeded)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (!E || E->Status != EErrandStatus::Active) { return; }
	if (bSucceeded) { E->Progress = FMath::Max(E->Progress, 100.0f); ErrandSucceed(World, *E); }
	else { ErrandFinish(World, *E, EErrandStatus::Failed); }
}

void SetLeader(FXWWorld& World, int32 Id, FPersonHandle NewLeader)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (!E || E->Status != EErrandStatus::Active || E->Leader == NewLeader || !E->Members.Contains(NewLeader)) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(E->Leader), LeaderKind, E->Organization, false, TEXT("ErrandLeaderChanged"));
	E->Members.Remove(NewLeader);
	E->Members.Add(E->Leader);   // 原来的队长留在队里（倒下了也是队员）
	E->Leader = NewLeader;
	XWNetwork::SetLabel(World, FNetNode::Of(NewLeader), LeaderKind, E->Organization, true, TEXT("ErrandLeaderChanged"));
}

void Expose(FXWWorld& World, int32 Id)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (E && E->Status == EErrandStatus::Active) { E->Exposures = FMath::Max(E->Exposures, 1); }
}

bool AddMember(FXWWorld& World, int32 Id, FPersonHandle Person)
{
	FErrand* E = ErrandFindMutable(World, Id);
	if (!E || E->Status != EErrandStatus::Active || !Person.IsSet() || FindActiveOf(World, Person)) { return false; }
	E->Members.Add(Person);
	XWNetwork::SetLabel(World, FNetNode::Of(Person), MemberKind, E->Organization, true, TEXT("ErrandJoined"));
	return true;
}

bool IsOccupied(const FXWWorld& World, FPersonHandle Person)
{
	const FErrand* E = FindActiveOf(World, Person);
	const FErrandKindDef* Kind = E ? FindKind(E->Kind) : nullptr;
	return Kind && Kind->bOccupies;
}

void GetOccupied(const FXWWorld& World, TSet<FPersonHandle>& Out)
{
	for (const FErrand& E : World.Errands.List)
	{
		const FErrandKindDef* Kind = E.Status == EErrandStatus::Active ? FindKind(E.Kind) : nullptr;
		if (!Kind || !Kind->bOccupies) { continue; }
		Out.Add(E.Leader);
		Out.Append(E.Members);
	}
}

bool NeedsMethod(const FXWWorld& World, int32 Id)
{
	const FErrand* E = Find(World, Id);
	return E && E->Status == EErrandStatus::Active && !E->PlanNode.IsNone() && E->PlanMethod.IsNone() && XWErrandPlans::Find(E->Kind);
}

bool CanUseMethod(const FXWWorld& World, int32 Id, FName Method)
{
	const FErrand* E = Find(World, Id);
	const FErrandMethodDef* M = E ? XWErrandPlans::FindMethod(E->Kind, E->PlanNode, Method) : nullptr;
	if (!M || E->PlanTried.Contains(Method)) { return false; }
	return M->Gold <= 0.0f || XWHoldings::Get(World, FHolder::OfPerson(E->Leader), EYieldType::Gold) >= M->Gold;
}

bool SetMethod(FXWWorld& World, int32 Id, FName Method)
{
	if (!NeedsMethod(World, Id) || !CanUseMethod(World, Id, Method)) { return false; }
	FErrand* E = ErrandFindMutable(World, Id);
	const FErrandMethodDef* M = XWErrandPlans::FindMethod(E->Kind, E->PlanNode, Method);
	if (M->Gold > 0.0f)   // 这条路要花的钱：从队长身上出（授权就记在那里）
	{
		XWHoldings::Spend(World, FHolder::OfPerson(E->Leader), EYieldType::Gold, M->Gold, TEXT("ErrandMethod"));
		E->GrantGold = FMath::Max(0.0f, E->GrantGold - M->Gold);
	}
	E->PlanMethod = Method;
	return true;
}

const FErrand* FindOngoingOf(const FXWWorld& World, FPersonHandle Person)
{
	return World.Errands.List.FindByPredicate([Person](const FErrand& E) { return E.Status == EErrandStatus::Active && E.Leader == Person && ErrandIsOngoing(E); });
}

const FErrand* FindActiveOf(const FXWWorld& World, FPersonHandle Person)
{
	return World.Errands.List.FindByPredicate([Person](const FErrand& E) { return E.Status == EErrandStatus::Active && !ErrandIsOngoing(E) && (E.Leader == Person || E.Members.Contains(Person)); });
}

FPersonHandle GetDelegateOf(const FXWWorld& World, FPersonHandle Person)
{
	if (const FErrand* E = FindActiveOf(World, Person); E && E->Delegate.IsSet()) { return E->Delegate; }
	const FPersonJob* Walk = World.Errands.Walks.Find(Person);
	return Walk ? Walk->Delegate : FPersonHandle();
}

int32 CountActiveOf(const FXWWorld& World, FPersonHandle Person)
{
	int32 N = 0;
	for (const FErrand& E : World.Errands.List) { if (E.Status == EErrandStatus::Active && (E.Leader == Person || E.Members.Contains(Person))) { ++N; } }
	return N;
}

float GetProgressPerTurn(const FXWWorld& World, const FErrand& Errand)
{
	const FErrandKindDef* Kind = FindKind(Errand.Kind);
	if (!Kind || Kind->bWalks || Kind->bOngoing) { return 0.0f; }   // 要走路的：进度不自己涨，使用方 Finish（L3b-6）；一直做的没有进度
	const FErrandParams& P = ErrandParams();
	TArray<FPersonHandle> Alive;
	ErrandGetAlive(World, Errand, Alive);
	float Power = 0.0f;
	const FErrandMethodDef* Method = ErrandMethod(Errand);   // 规划网的做法（L8b-3）：改看哪几项四维、快慢
	const TArray<EAttribute>& Attributes = Method && Method->Attributes.Num() > 0 ? Method->Attributes : Kind->Attributes;
	for (int32 I = 0; I < Alive.Num(); ++I)
	{
		const FPerson* Who = World.GetEntities().FindPerson(Alive[I]);
		if (!Who || Who->IsIncapacitated()) { continue; }
		Power += ErrandPersonPower(*Who, Attributes) * (I == 0 && Alive[I] == Errand.Leader ? 1.0f : P.MemberShare);
	}
	const float Base = 100.0f / Kind->DefaultTurns * Power / FMath::Max(1.0f, P.ReferencePower) * FMath::Max(0.0f, 1.0f + (Method ? Method->ProgressPct : 0.0f) / 100.0f);
	return XWModifiers::Apply(World, FModifierTarget::OfPerson(Errand.Leader), TEXT("ErrandProgress"), Base);
}

float GetExposureChance(const FXWWorld& World, const FErrand& Errand)
{
	const FErrandKindDef* Kind = FindKind(Errand.Kind);
	if (!Kind || !Kind->bSecret) { return 0.0f; }
	const FErrandParams& P = ErrandParams();
	TArray<FPersonHandle> Alive;
	ErrandGetAlive(World, Errand, Alive);
	const float Knowing = 1.0f + P.ExposurePerMember * FMath::Max(0, Alive.Num() - 1);
	const FErrandMethodDef* Method = ErrandMethod(Errand);   // 规划网的做法改保密度（L8b-3）
	return FMath::Max(0.0f, P.ExposureBase * Knowing * (1.0f - FMath::Clamp(Kind->Secrecy + (Method ? Method->Secrecy : 0.0f), 0.0f, 100.0f) / 100.0f));
}

void TickTurn(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	for (int32 I = 0; I < World.Errands.List.Num(); ++I)   // 按派出的先后 —— 确定性
	{
		FErrand& E = World.Errands.List[I];
		if (E.Status != EErrandStatus::Active) { continue; }

		// 队长没了：队员里第一个还活着的接手；全没了就失败
		if (!World.GetEntities().FindPerson(E.Leader))
		{
			TArray<FPersonHandle> Alive;
			ErrandGetAlive(World, E, Alive);
			if (Alive.Num() == 0) { ErrandFinish(World, E, EErrandStatus::Failed); continue; }
			E.Leader = Alive[0];
			E.Members.Remove(Alive[0]);
			XWNetwork::SetLabel(World, FNetNode::Of(E.Leader), LeaderKind, E.Organization, true, TEXT("ErrandLeaderChanged"));
		}

		// 拨动命运（L5f）：自己涨进度的这一回合进度 × NudgeProgress，暗中的这一回合不判败露；有判定就用掉
		const FErrandKindDef* Def = FindKind(E.Kind);
		const bool bNudged = World.Errands.Nudged.Contains(E.Id) && Def && (!Def->bWalks || Def->bSecret);
		if (bNudged) { World.Errands.Nudged.Remove(E.Id); }
		E.Progress += GetProgressPerTurn(World, E) * (bNudged ? ErrandParams().NudgeProgress : 1.0f);

		const float Chance = bNudged ? 0.0f : GetExposureChance(World, E);
		if (Chance > 0.0f && World.GetRandom(EXWRandom::Errands).FRandRange(0.0f, 100.0f) < Chance)
		{
			++E.Exposures;
			if (!E.PlanMethod.IsNone()) { E.PlanTried.AddUnique(E.PlanMethod); E.PlanMethod = NAME_None; }   // 规划网（L8b-3）：这条路露了，换一条
			ErrandNote(World, EWorldEventKind::ErrandExposed, E, (float)E.Exposures);
			if (E.Exposures >= FMath::Max(1, ErrandParams().ExposureLimit)) { ErrandFinish(World, E, EErrandStatus::Failed); continue; }
		}

		ErrandCheckDone(World, E);
		if (E.Status == EErrandStatus::Active && Turn >= E.Deadline) { ErrandFinish(World, E, EErrandStatus::Failed); }
	}
}

void Serialize(FArchive& Ar, FXWErrands& Errands)
{
	Ar << Errands.List << Errands.NextId << Errands.Nudged;
	XWArchive::SerializeSorted(Ar, Errands.Walks);   // 走路的记账（2.0 落地 B8c，原 FXWWorld::PersonJobs）
}

bool CanNudge(const FXWWorld& World, int32 Id)
{
	const FErrand* E = Find(World, Id);
	const FErrandKindDef* Kind = E ? FindKind(E->Kind) : nullptr;
	if (!E || !Kind || E->Status != EErrandStatus::Active) { return false; }
	return !Kind->bWalks || Kind->bSecret || E->Kind == TEXT("Explore");   // 传教、出征：办没办成看走到没有，没有能拨的判定
}

void Nudge(FXWWorld& World, int32 Id)
{
	if (CanNudge(World, Id)) { World.Errands.Nudged.AddUnique(Id); }
}

bool IsNudged(const FXWWorld& World, int32 Id)
{
	return World.Errands.Nudged.Contains(Id);
}

}

const TCHAR* GetPersonJobKindName(EPersonJobKind Kind)
{
	switch (Kind)
	{
	case EPersonJobKind::Improve:   return XWText::Ptr(TEXT("Enum.EPersonJobKind.Improve"));
	case EPersonJobKind::FoundCity: return XWText::Ptr(TEXT("Enum.EPersonJobKind.FoundCity"));
	case EPersonJobKind::Explore:   return XWText::Ptr(TEXT("Enum.EPersonJobKind.Explore"));
	case EPersonJobKind::Preach:    return XWText::Ptr(TEXT("Enum.EPersonJobKind.Preach"));
	case EPersonJobKind::Trial:     return XWText::Ptr(TEXT("Enum.EPersonJobKind.Trial"));
	case EPersonJobKind::Rescue:    return XWText::Ptr(TEXT("Enum.EPersonJobKind.Rescue"));
	case EPersonJobKind::Expedition: return XWText::Ptr(TEXT("Enum.EPersonJobKind.Expedition"));
	case EPersonJobKind::Scout:     return XWText::Ptr(TEXT("Enum.EPersonJobKind.Scout"));
	case EPersonJobKind::Garrison:  return XWText::Ptr(TEXT("Enum.EPersonJobKind.Garrison"));
	case EPersonJobKind::Return:    return XWText::Ptr(TEXT("Enum.EPersonJobKind.Return"));
	default:                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetPersonJobKindName */
const TCHAR* GetPersonJobKindId(EPersonJobKind Value)
{
	switch (Value)
	{
	case EPersonJobKind::Improve: return TEXT("Improve");
	case EPersonJobKind::FoundCity: return TEXT("FoundCity");
	case EPersonJobKind::Explore: return TEXT("Explore");
	case EPersonJobKind::Preach: return TEXT("Preach");
	case EPersonJobKind::Trial: return TEXT("Trial");
	case EPersonJobKind::Rescue: return TEXT("Rescue");
	case EPersonJobKind::Expedition: return TEXT("Expedition");
	case EPersonJobKind::Scout: return TEXT("Scout");
	case EPersonJobKind::Garrison: return TEXT("Garrison");
	case EPersonJobKind::Return: return TEXT("Return");
	default: return TEXT("?");
	}
}

// ---- C3 第 12 步人物面板的只读口（只读，不改规则） ----

namespace XWErrands
{
	void GetActiveOf(const FXWWorld& World, FPersonHandle Person, TArray<const FErrand*>& Out)
	{
		Out.Reset();
		if (!Person.IsSet()) { return; }
		for (const FErrand& E : World.Errands.List)
		{
			if (E.Status == EErrandStatus::Active && (E.Leader == Person || E.Members.Contains(Person))) { Out.Add(&E); }
		}
		Out.StableSort([](const FErrand& A, const FErrand& B) { return A.Deadline < B.Deadline; });   // 期限近的在前
	}
}
