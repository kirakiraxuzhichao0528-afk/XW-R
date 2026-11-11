// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Edicts.h"
#include "World/Institutions.h"
#include "World/YogStart.h"
#include "World/EdictsShared.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Authority.h"
#include "World/Errands.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetTarotSuitId(ETarotSuit Suit)
{
	switch (Suit)
	{
	case ETarotSuit::Wands:     return TEXT("Wands");
	case ETarotSuit::Cups:      return TEXT("Cups");
	case ETarotSuit::Swords:    return TEXT("Swords");
	case ETarotSuit::Pentacles: return TEXT("Pentacles");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetTarotRankId(ETarotRank Rank)
{
	static const TCHAR* const Ids[] = { TEXT("Ace"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine"), TEXT("Ten"), TEXT("Page"), TEXT("Knight"), TEXT("Queen"), TEXT("King") };
	return Rank < ETarotRank::Num ? Ids[(int32)Rank] : TEXT("?");
}

const TCHAR* GetEdictClassId(EEdictClass Class)
{
	switch (Class)
	{
	case EEdictClass::Policy:   return TEXT("Policy");
	case EEdictClass::Appoint:  return TEXT("Appoint");
	case EEdictClass::Dispatch: return TEXT("Dispatch");
	case EEdictClass::Rescript: return TEXT("Rescript");
	case EEdictClass::Reward:   return TEXT("Reward");
	case EEdictClass::Rite:     return TEXT("Rite");
	case EEdictClass::Foreign:  return TEXT("Foreign");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetEdictSettleId(EEdictSettle Settle)
{
	switch (Settle)
	{
	case EEdictSettle::Instant: return TEXT("Instant");
	case EEdictSettle::Errand:  return TEXT("Errand");
	case EEdictSettle::Play:    return TEXT("Play");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetEdictTargetId(EEdictTarget Target)
{
	switch (Target)
	{
	case EEdictTarget::None:        return TEXT("None");
	case EEdictTarget::Person:      return TEXT("Person");
	case EEdictTarget::City:        return TEXT("City");
	case EEdictTarget::Civ:         return TEXT("Civ");
	case EEdictTarget::PersonOrCiv: return TEXT("PersonOrCiv");
	default:                        return TEXT("?");
	}
}

const TCHAR* GetEdictReviewId(EEdictReview Review)
{
	switch (Review)
	{
	case EEdictReview::No:         return TEXT("No");
	case EEdictReview::Yes:        return TEXT("Yes");
	case EEdictReview::HighOffice: return TEXT("HighOffice");
	default:                       return TEXT("?");
	}
}

const TCHAR* GetRegimeReviewId(ERegimeReview Review)
{
	switch (Review)
	{
	case ERegimeReview::None:       return TEXT("None");
	case ERegimeReview::Council:    return TEXT("Council");
	case ERegimeReview::Vote:       return TEXT("Vote");
	case ERegimeReview::ChurchVeto: return TEXT("ChurchVeto");
	default:                        return TEXT("?");
	}
}

namespace XWEdicts
{
using namespace Shared;

namespace
{
	TArray<FEdictDef>& Storage() { static TArray<FEdictDef> List; return List; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Class"), TEXT("Form"), TEXT("Settle"), TEXT("Verb"), TEXT("Target"), TEXT("Review"),
			TEXT("Stake"), TEXT("Danger"), TEXT("Gold"), TEXT("CooldownYears"), TEXT("ErrandKind"), TEXT("GateAll"), TEXT("Status"), TEXT("Harms"), TEXT("Rank"), TEXT("Kind"), TEXT("Route") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Edicts.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FEdictDef> Out;
		TSet<FName> Ids;
		TSet<ECommandVerb> Verbs;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FEdictDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("Edicts"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Class"), &GetEdictClassId, D.Class, OutErrors);
			D.Form = XWData::ParseIdCell(T, Row, TEXT("Form"));
			if (D.Form != TEXT("Code") && D.Form != TEXT("Intent") && D.Form != TEXT("Quick")) { OutErrors.Add(T.Where(Row, TEXT("Form")) + TEXT(" must be Code, Intent or Quick")); }
			XWData::ParseEnumCell(T, Row, TEXT("Settle"), &GetEdictSettleId, D.Settle, OutErrors);
			if (!T.Get(Row, C(TEXT("Verb"))).TrimStartAndEnd().IsEmpty())
			{
				XWData::ParseEnumCell(T, Row, TEXT("Verb"), &GetCommandVerbId, D.Verb, OutErrors);
				if (Verbs.Contains(D.Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" wrapped by two edicts")); }
				Verbs.Add(D.Verb);
			}
			XWData::ParseEnumCell(T, Row, TEXT("Target"), &GetEdictTargetId, D.Target, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Review"), &GetEdictReviewId, D.Review, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Stake")), D.Stake, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Danger")), D.Danger, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Gold")), D.Gold, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("CooldownYears")), D.CooldownYears, OutErrors);
			D.ErrandKind = XWData::ParseIdCell(T, Row, TEXT("ErrandKind"));
			XWData::ParseBoolCell(T, Row, C(TEXT("GateAll")), D.bGateAll, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Secret")), D.bSecret, OutErrors);   // 暗中（L9c 派遣树）
			D.Status = XWData::ParseIdCell(T, Row, TEXT("Status"));
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Harms")), D.bHarms, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Rank"), &GetTarotRankId, D.Rank, OutErrors);   // 小阿卡纳（L8c5t）
			D.Group = XWData::ParseIdCell(T, Row, TEXT("Group"));   // 派遣树小类（L9c 第 11 行界面）
			D.PlanKind = XWData::ParseIdCell(T, Row, TEXT("PlanKind"));
			if (D.PlanKind.IsNone()) { D.PlanKind = D.ErrandKind; }
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Solo")), D.bSolo, OutErrors);   // 一个人去做的事（L9c 神授）
			D.Kind = XWData::ParseIdCell(T, Row, TEXT("Kind"));   // 敕令的种与路（2.0 落地 C1-6）
			D.Route = XWData::ParseIdCell(T, Row, TEXT("Route"));
			static const TSet<FName> Routes = { TEXT("Edict"), TEXT("Free"), TEXT("Rescript"), TEXT("Delegated"), TEXT("Entry"), TEXT("Delete") };
			if (!Routes.Contains(D.Route)) { OutErrors.Add(T.Where(Row, TEXT("Route")) + TEXT(" must be Edict, Free, Rescript, Delegated, Entry or Delete")); }
			if (D.Route == FName(TEXT("Edict")) && !FindKind(D.Kind)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" not in EdictKinds.csv: ") + D.Kind.ToString()); }
			if (D.Settle == EEdictSettle::Errand && D.Status.IsNone() && D.ErrandKind.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("ErrandKind")) + TEXT(" needed when Settle is Errand")); }
			if (!D.ErrandKind.IsNone() && !XWErrands::FindKind(D.ErrandKind)) { OutErrors.Add(T.Where(Row, TEXT("ErrandKind")) + TEXT(" not in ErrandKinds.csv: ") + D.ErrandKind.ToString()); }
			if (D.bGateAll && D.Verb == ECommandVerb::Num) { OutErrors.Add(T.Where(Row, TEXT("GateAll")) + TEXT(" only for edicts that wrap a verb")); }
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Edicts"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	TArray<FEdictKindDef>& KindStorage() { static TArray<FEdictKindDef> A; return A; }
	bool& KindsLoaded() { static bool b = false; return b; }
	void LoadKinds(TArray<FString>& OutErrors)
	{
		TArray<FEdictKindDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("EdictKinds.csv"), { TEXT("Id"), TEXT("Gate"), TEXT("Unlock") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FEdictKindDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				D.Gate = XWData::ParseIdCell(T, Row, TEXT("Gate"));
				D.Unlock = XWData::ParseIdCell(T, Row, TEXT("Unlock"));
				D.DisplayName = XWData::Text(TEXT("EdictKinds"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (!D.Unlock.IsNone() && !XWInstitutions::Find(D.Unlock)) { OutErrors.Add(T.Where(Row, TEXT("Unlock")) + TEXT(" unknown institution")); }
			}
		}
		KindStorage() = MoveTemp(Out);
		KindsLoaded() = true;
	}
	FXWDataTableRegistrar GKindTable(TEXT("EdictKinds"), [](TArray<FString>& OutErrors) { LoadKinds(OutErrors); });
	FXWTextRefreshRegistrar GKindText([]() { for (FEdictKindDef& D : KindStorage()) { D.DisplayName = XWData::Text(TEXT("EdictKinds"), D.Id.ToString(), TEXT("Name")); } });
	FXWTextRefreshRegistrar GText([]() { for (FEdictDef& D : Storage()) { D.DisplayName = XWData::Text(TEXT("Edicts"), D.Id.ToString(), TEXT("Name")); } });

	bool EdictExists(FName Id) { return Find(Id) != nullptr; }
	FXWUnlockTargetRegistrar GUnlockTarget(EUnlockType::Edict, &EdictExists);   // 星位图校验：星上写的敕令都在表里


	/** 这一票的人对象吃亏还是得利（被撤、被罚的人 +，被赏、被任命的人 −） */
	float SelfStake(const FEdictDef& Def, const FXWCommand& C, FPersonHandle Voter)
	{
		const float S = Params().SelfStake;
		if (Def.Verb == ECommandVerb::ReplaceOfficer)
		{
			if (C.People.Num() > 0 && C.People[0] == Voter) { return S; }   // 被撤的人
			if (C.Target == Voter) { return -S; }   // 换上的人
			return 0.0f;
		}
		if (C.Target != Voter) { return 0.0f; }
		switch (Def.Class)
		{
		case EEdictClass::Reward: return Def.Id == TEXT("Reward") || Def.Id == TEXT("GiftLuxury") || Def.Id == TEXT("GrantAppeasement") || Def.Id == TEXT("Favor") || Def.Id == TEXT("GrantSecretMemorial") || Def.Id == TEXT("Enfeoff") ? -S : S;
		default: return 0.0f;
		}
	}

	/** 审的人：政体审议是议事、投票的是本国有「审议」职能的职位的人（L3d-3）；教会否决的是国教各派一级 */
	void GetReviewers(const FXWWorld& World, FCivilizationHandle Civ, ERegimeReview Kind, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (Kind == ERegimeReview::ChurchVeto) { return; }   // 教会 2026-11-08 删（D2-6）：没有审的人
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())   // 2.0 落地 B7：审的人是三品以上的官（过审投票 C1 删）
		{
			if (H != King && XWOffices::IsHighOfficial(World, H)) { Out.AddUnique(H); }
		}
		Out.Sort();
	}

	ERegimeReview ReviewKindOf(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FRegimeDef* Regime = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		if (!Regime || Regime->Review.IsNone()) { return ERegimeReview::None; }
		ERegimeReview Kind = ERegimeReview::None;
		XWData::FindEnumByName(Regime->Review.ToString(), &GetRegimeReviewId, Kind);
		return Kind;
	}
}

// --- 表 -----------------------------------------------------------------------

const TArray<FEdictDef>& GetAll()
{
	if (!Loaded()) { TArray<FString> Errors; Load(Errors); XWData::LogErrors(TEXT("Edicts"), Errors); }
	return Storage();
}

const TArray<FEdictKindDef>& GetKinds()
{
	if (!KindsLoaded()) { TArray<FString> E; LoadKinds(E); XWData::LogErrors(TEXT("EdictKinds"), E); }
	return KindStorage();
}

const FEdictKindDef* FindKind(FName Id)
{
	return GetKinds().FindByPredicate([Id](const FEdictKindDef& D) { return D.Id == Id; });
}

bool UsesCourt(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command)
{
	if (Def.Route != FName(TEXT("Edict")) || Command.bRescripted) { return false; }
	const FPerson* P = World.GetEntities().FindPerson(Command.Issuer);
	return P && P->Civilization.IsSet() && P->Civilization == XWYogStart::FindYogCivilization(World);
}

const FEdictDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FEdictDef& D) { return D.Id == Id; });
}

const FEdictDef* FindByVerb(ECommandVerb Verb)
{
	if (Verb >= ECommandVerb::Num) { return nullptr; }
	return GetAll().FindByPredicate([Verb](const FEdictDef& D) { return D.Verb == Verb; });
}

ETarotSuit GetSuit(const FXWWorld& World, const FEdictDef& Def)
{
	(void)World;
	if (Def.bSecret) { return ETarotSuit::Swords; }   // 暗中的（原密谕）
	switch (Def.Class)   // 按类（精力 2026-11-07 删，D1-4：原来先看花哪类精力）
	{
	case EEdictClass::Foreign: return ETarotSuit::Swords;
	case EEdictClass::Rite:   return ETarotSuit::Cups;
	default:                 return ETarotSuit::Pentacles;
	}
}

float GetPips(const FEdictDef& Def)
{
	const FEdictParams& P = Params();
	switch (Def.Rank)
	{
	case ETarotRank::Page:   return P.PagePips;
	case ETarotRank::Knight: return P.KnightPips;
	case ETarotRank::Queen:  return P.QueenPips;
	case ETarotRank::King:   return P.KingPips;
	case ETarotRank::Num:    return 0.0f;
	default:                return (float)((int32)Def.Rank + 1);
	}
}

float GetDanger(FName Id)
{
	const FEdictDef* D = Find(Id);
	return D ? FMath::Max(0.0f, D->Danger) : -1.0f;
}

bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C && XWProgress::IsUnlocked(EUnlockType::Edict, Def.Id, C->Progress, World.GetTrees());
}

int32 GetCooldownLeft(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def)
{
	if (Def.CooldownYears <= 0.0f) { return 0; }
	const FCivEdictState* S = World.Edicts.Civs.Find(Civ);
	const int32* Last = S ? S->LastIssued.Find(Def.Id) : nullptr;
	if (!Last) { return 0; }
	const int32 Turns = FMath::CeilToInt(Def.CooldownYears * FMath::Max(1, World.AgingParams.TurnsPerYear));
	return FMath::Max(0, *Last + Turns - World.GetCurrentTurn());
}

bool NeedsReview(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command)
{
	if (Def.Review == EEdictReview::Yes) { return true; }
	if (Def.Review == EEdictReview::HighOffice)
	{
		const FOfficeDef* Office = XWOffices::GetOffice(World, Command.Target);
		return Office && XWOffices::IsKingLevel(*Office);
	}
	return false;
}

FEdictReviewResult Review(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, const FXWCommand& Command)
{
	FEdictReviewResult R;
	R.Kind = ReviewKindOf(World, Civ);
	if (!NeedsReview(World, Def, Command) || R.Kind == ERegimeReview::None) { return R; }
	const FEdictParams& P = Params();
	TArray<FPersonHandle> Reviewers;
	GetReviewers(World, Civ, R.Kind, Reviewers);
	if (Reviewers.Num() == 0) { return R; }   // 没人审：照王独断
	const FRegimeDef* Regime = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
	for (FPersonHandle H : Reviewers)
	{
		float Will = XWAuthority::GetWill(World, H, Civ) - Def.Stake - SelfStake(Def, Command, H);   // 意愿和听令同一套（L3d-4）
		if (Command.Promises.Contains(H)) { Will += Regime && Regime->PromiseWill >= 0.0f ? Regime->PromiseWill : P.WillPromise; }   // 选举议会「拉票」更管用（L3d-1）
		if (Command.Review == (uint8)EEdictReviewMode::Pressure) { Will += P.WillPressure; }
		FEdictVote& V = R.Votes.AddDefaulted_GetRef();
		V.Person = H;
		V.Will = Will;
		V.bYes = Will >= 0.0f;
		(V.bYes ? R.Yes : R.No) += 1;
	}
	R.bPassed = R.Kind == ERegimeReview::ChurchVeto ? R.No * 2 <= R.Votes.Num() : R.Yes * 2 > R.Votes.Num();
	R.ForcePenalty = R.Kind == ERegimeReview::Council ? P.ForceCouncil : R.Kind == ERegimeReview::Vote ? P.ForceVote : P.ForceVeto;
	return R;
}

} // namespace XWEdicts
