// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Edicts.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Authority.h"
#include "World/Church.h"
#include "World/Errands.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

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
	case EEdictClass::Secret:   return TEXT("Secret");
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
namespace
{
	const FEdictParams& Params() { return XWParams::Get<FEdictParams>(); }

	TArray<FEdictDef>& Storage() { static TArray<FEdictDef> List; return List; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Class"), TEXT("Form"), TEXT("Settle"), TEXT("Verb"), TEXT("Target"), TEXT("Review"),
			TEXT("Stake"), TEXT("Danger"), TEXT("Gold"), TEXT("CooldownYears"), TEXT("ErrandKind"), TEXT("GateAll"), TEXT("Status") };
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
			D.Status = XWData::ParseIdCell(T, Row, TEXT("Status"));
			if (D.Settle == EEdictSettle::Errand && D.Status.IsNone() && D.ErrandKind.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("ErrandKind")) + TEXT(" needed when Settle is Errand")); }
			if (!D.ErrandKind.IsNone() && !XWErrands::FindKind(D.ErrandKind)) { OutErrors.Add(T.Where(Row, TEXT("ErrandKind")) + TEXT(" not in ErrandKinds.csv: ") + D.ErrandKind.ToString()); }
			if (D.bGateAll && D.Verb == ECommandVerb::Num) { OutErrors.Add(T.Where(Row, TEXT("GateAll")) + TEXT(" only for edicts that wrap a verb")); }
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Edicts"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FEdictDef& D : Storage()) { D.DisplayName = XWData::Text(TEXT("Edicts"), D.Id.ToString(), TEXT("Name")); } });

	bool EdictExists(FName Id) { return Find(Id) != nullptr; }
	FXWUnlockTargetRegistrar GUnlockTarget(EUnlockType::Edict, &EdictExists);   // 星位图校验：星上写的敕令都在表里

	FCivilizationHandle CivOfIssuer(const FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Issuer);
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 只有主角下、来源是玩家或场景的才走敕令（别国 AI 照旧直接下原指令，L8c 再接） */
	bool IsPlayerEdict(const FXWWorld& World, const FXWCommand& C)
	{
		return (C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario) && C.Issuer.IsSet() && C.Issuer == World.GetProtagonist();
	}

	FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}
	FCommandResult Fail(const TCHAR* Code, const FString& Text) { return Make(false, Code, Text); }
	FCommandResult Ok() { return Make(true, TEXT("Ok"), XWText::Str(TEXT("Command.Ok"))); }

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
		case EEdictClass::Reward: return Def.Id == TEXT("Reward") || Def.Id == TEXT("GiftLuxury") || Def.Id == TEXT("GrantAppeasement") || Def.Id == TEXT("Favor") || Def.Id == TEXT("GrantSecretMemorial") ? -S : S;
		default: return 0.0f;
		}
	}

	/** 审的人：政体审议是议事、投票的是本国二级职位的人；教会否决的是国教各派一级 */
	void GetReviewers(const FXWWorld& World, FCivilizationHandle Civ, ERegimeReview Kind, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (Kind == ERegimeReview::ChurchVeto)
		{
			const int32 Church = XWChurch::GetStateChurch(World, Civ);
			if (Church == INDEX_NONE) { return; }
			TArray<FSectView> Sects;
			XWChurch::GetSects(World, Church, Sects);
			for (const FSectView& S : Sects)
			{
				const FPerson* P = World.GetEntities().FindPerson(S.Head);
				if (P && S.Head != King && P->Civilization == Civ) { Out.AddUnique(S.Head); }
			}
			return;
		}
		const FRegimeDef* Regime = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		if (!Regime) { return; }
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Regime->Id, Offices);
		for (const FRegimeOfficeDef* O : Offices)
		{
			if (!O || O->Tier != 2) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Civ, O->Office, Holders);
			for (FPersonHandle H : Holders) { if (H != King && World.GetEntities().FindPerson(H)) { Out.AddUnique(H); } }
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

	/** 主信这国主神的信仰度 */
	float FaithInCivGod(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C && C->PrimaryGod.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Who), TEXT("Faith"), FNetNode::Of(C->PrimaryGod)) : 0.0f;
	}
}

// --- 表 -----------------------------------------------------------------------

const TArray<FEdictDef>& GetAll()
{
	if (!Loaded()) { TArray<FString> Errors; Load(Errors); XWData::LogErrors(TEXT("Edicts"), Errors); }
	return Storage();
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
		const FRegimeOfficeDef* Office = XWOffices::GetOffice(World, Command.Target);
		return Office && Office->Tier <= 2;
	}
	return false;
}

FEdictReviewResult Review(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, const FXWCommand& Command)
{
	FEdictReviewResult R;
	R.Kind = ReviewKindOf(World, Civ);
	if (!NeedsReview(World, Def, Command) || R.Kind == ERegimeReview::None) { return R; }
	const FEdictParams& P = Params();
	const FPersonHandle King = World.GetRulerOf(Civ);
	TArray<FPersonHandle> Reviewers;
	GetReviewers(World, Civ, R.Kind, Reviewers);
	if (Reviewers.Num() == 0) { return R; }   // 没人审：照王独断
	const float Legitimacy = XWAuthority::GetLegitimacy(World, Civ);
	for (FPersonHandle H : Reviewers)
	{
		const FKingRegard Regard = XWAuthority::GetRegard(World, H, King);
		const FNetNode Me = FNetNode::Of(H);
		float Will = Regard.Grace + P.WillDread * Regard.Dread - Regard.Hate
			+ P.WillLegitimacy * (Legitimacy - 50.0f)
			+ P.WillLoyalty * (XWNetwork::Get(World, Me, TEXT("Loyalty"), FNetNode::Of(King)) - P.WillLoyaltyBase)
			+ P.WillFaith * (FaithInCivGod(World, H, Civ) - P.WillFaithBase)
			- Def.Stake - SelfStake(Def, Command, H);
		if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Leverage"), Me)) { Will += P.WillLeverage; }   // 王握着他的把柄
		Will -= P.WillFavorOwed * XWNetwork::GetCount(World, Me, FNetNode::Of(King), TEXT("FavorOwed"));   // 王欠他的人情（记在他的关系簿上，讨价还价写的）
		if (Command.Promises.Contains(H)) { Will += P.WillPromise; }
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
