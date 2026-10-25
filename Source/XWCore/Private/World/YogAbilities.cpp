// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/YogAbilities.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Bonds.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "World/Missionary.h"
#include "World/Obedience.h"
#include "World/Oracles.h"
#include "World/Spatial.h"
#include "World/Stances.h"
#include "World/XWWorld.h"

const TCHAR* GetYogAbilityId(EYogAbility Ability)
{
	switch (Ability)
	{
	case EYogAbility::InnerVoice: return TEXT("InnerVoice");
	case EYogAbility::Rewind:     return TEXT("Rewind");
	case EYogAbility::Panel:      return TEXT("Panel");
	case EYogAbility::Omen:       return TEXT("Omen");
	case EYogAbility::Retrospect: return TEXT("Retrospect");
	case EYogAbility::Presence:   return TEXT("Presence");
	case EYogAbility::Fate:       return TEXT("Fate");
	case EYogAbility::Door:       return TEXT("Door");
	default:                      return TEXT("?");
	}
}

const TCHAR* GetYogAbilityName(EYogAbility Ability)
{
	return XWText::Ptr(*FString::Printf(TEXT("Enum.EYogAbility.%s"), GetYogAbilityId(Ability)));
}

namespace XWYogAbilities
{
namespace
{
	const FYogAbilityParams& Params() { return XWParams::Get<FYogAbilityParams>(); }

	// --- 表 -------------------------------------------------------------------

	TArray<FYogAbilityDef>& Storage() { static TArray<FYogAbilityDef> List; return List; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Rank"), TEXT("Kind"), TEXT("Energy"), TEXT("Cooldown"), TEXT("Terror"), TEXT("Strain"), TEXT("Lifespan"), TEXT("Later") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("YogAbilities.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FYogAbilityDef> Out;
		TSet<EYogAbility> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FYogAbilityDef D;
			XWData::ParseEnumCell(T, Row, TEXT("Id"), &GetYogAbilityId, D.Ability, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Rank"), &GetSequenceRankId, D.Rank, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetEnergyKindId, D.Kind, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Energy")), D.Energy, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Cooldown")), D.Cooldown, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Terror")), D.Terror, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Strain")), D.Strain, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Lifespan")), D.Lifespan, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Later")), D.bLater, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (Seen.Contains(D.Ability)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate")); continue; }
			if (D.Energy < 0 || D.Cooldown < 0) { OutErrors.Add(T.Where(Row, TEXT("Energy")) + TEXT(" Energy and Cooldown must not be negative")); continue; }
			D.DisplayName = GetYogAbilityName(D.Ability);
			Seen.Add(D.Ability);
			Out.Add(MoveTemp(D));
		}
		for (int32 A = 0; A < (int32)EYogAbility::Num; ++A)
		{
			if (!Seen.Contains((EYogAbility)A)) { OutErrors.Add(FString::Printf(TEXT("YogAbilities.csv: missing ability %s"), GetYogAbilityId((EYogAbility)A))); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("YogAbilities"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FYogAbilityDef& D : Storage()) { D.DisplayName = GetYogAbilityName(D.Ability); } });

	const TArray<FYogAbilityDef>& Defs()
	{
		if (!Loaded()) { TArray<FString> Errors; Load(Errors); XWData::LogErrors(TEXT("YogAbilities"), Errors); }
		return Storage();
	}

	// --- 小工具 ---------------------------------------------------------------

	const FPerson* Hero(const FXWWorld& World) { return World.GetEntities().FindPerson(World.GetProtagonist()); }
	FCivilizationHandle HeroCiv(const FXWWorld& World) { const FPerson* P = Hero(World); return P ? P->Civilization : FCivilizationHandle(); }

	FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}
	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key) { return Make(false, Code, XWText::Str(Key)); }
	FCommandResult Ok() { return Make(true, TEXT("Ok"), XWText::Str(TEXT("Command.Ok"))); }

	/** 指令 → 能力 */
	EYogAbility AbilityOf(ECommandVerb Verb)
	{
		switch (Verb)
		{
		case ECommandVerb::SetInnerVoice: return EYogAbility::InnerVoice;
		case ECommandVerb::YogPanel:      return EYogAbility::Panel;
		case ECommandVerb::YogOmen:       return EYogAbility::Omen;
		case ECommandVerb::YogRetrospect: return EYogAbility::Retrospect;
		case ECommandVerb::YogPresence:   return EYogAbility::Presence;
		case ECommandVerb::YogFate:       return EYogAbility::Fate;
		default:                          return EYogAbility::Num;
		}
	}

	/** 这一格离亲临的那一格多远（没有亲临 = 很远） */
	bool WithinPresence(const FXWWorld& World, int32 Tile)
	{
		const int32 Center = World.YogAbilities.PresenceTile;
		if (Center == INDEX_NONE || Tile == INDEX_NONE) { return false; }
		return World.GetGrid().GetDistance(Center, Tile) <= FMath::Max(0, Params().PresenceRadius);
	}

	/** 一个人此刻在哪一格：地图上的格，或他所在那座城的市中心 */
	int32 TileOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return INDEX_NONE; }
		if (P->IsOnMap()) { return P->TileIndex; }
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(H));
		return City ? City->CenterTile : INDEX_NONE;
	}

	/** 主角受损：心境恐惧、劳累、折寿（心气现算，跟着恐惧降；`C0-01` 不碰理性） */
	void Harm(FXWWorld& World, const FYogAbilityDef& D)
	{
		FPerson* P = World.GetEntities().FindPerson(World.GetProtagonist());
		if (!P) { return; }
		if (D.Terror > 0.0f) { XWNetwork::Add(World, FNetNode::Of(World.GetProtagonist()), TEXT("Terror"), FNetNode::MakeSelf(), D.Terror, TEXT("YogAbility")); }
		if (D.Strain > 0.0f) { P->Strain = FMath::Clamp(P->Strain + D.Strain, 0.0f, 100.0f); }
		if (D.Lifespan > 0.0f) { P->LifespanLost += D.Lifespan; }
	}

	void StartCooldown(FXWWorld& World, const FYogAbilityDef& D)
	{
		if (D.Cooldown <= 0) { return; }
		TArray<int32>& Ready = World.YogAbilities.ReadyTurn;
		if (Ready.Num() < (int32)EYogAbility::Num) { Ready.SetNumZeroed((int32)EYogAbility::Num); }
		Ready[(int32)D.Ability] = World.GetCurrentTurn() + D.Cooldown;
	}

	/** 亲临：那一片主流信仰的神（城按城里多数信的、地图上的人按各自主信的，一人一票；本国的神不算） */
	FGodHandle PresenceGod(const FXWWorld& World, int32 Center)
	{
		const int32 Radius = FMath::Max(0, Params().PresenceRadius);
		TMap<FGodHandle, int32> Votes;
		TArray<FSpatialCityHit> Cities;
		XWSpatial::GetCitiesWithin(World, Center, Radius, ESpatialDistance::Hex, Cities);
		for (const FSpatialCityHit& H : Cities)
		{
			const FGodHandle G = XWMissionary::GetMajorityGod(World, H.City);
			if (G.IsSet()) { Votes.FindOrAdd(G) += 1; }
		}
		TArray<FSpatialPersonHit> People;
		XWSpatial::GetPeopleWithin(World, Center, Radius, ESpatialDistance::Hex, People);
		for (const FSpatialPersonHit& H : People)
		{
			const FGodHandle G = XWStances::GetMainGod(World, H.Person);
			if (G.IsSet()) { Votes.FindOrAdd(G) += 1; }
		}
		const FGodHandle Own = World.FindGodOf(HeroCiv(World));
		FGodHandle Best;
		int32 Top = 0;
		for (const TPair<FGodHandle, int32>& V : Votes)
		{
			const FGod* God = World.GetGods().Find(V.Key);
			if (!God || God->bIsPlayerGod || V.Key == Own) { continue; }
			if (V.Value > Top || (V.Value == Top && V.Key < Best)) { Best = V.Key; Top = V.Value; }   // 平票取句柄小的 —— 确定性
		}
		return Best;
	}

	/** 拨动命运能拨这一桩吗：主角的文明的人在办、还有能判的（自己涨进度的、暗中的、探索） */
	bool CanFate(const FXWWorld& World, int32 ErrandId, FString& OutWhyKey)
	{
		const FErrand* E = XWErrands::Find(World, ErrandId);
		const FPerson* Leader = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		if (!E || E->Status != EErrandStatus::Active || !Leader || Leader->Civilization != HeroCiv(World)) { OutWhyKey = TEXT("Yog.NoErrand"); return false; }
		if (!XWErrands::CanNudge(World, ErrandId)) { OutWhyKey = TEXT("Yog.NothingToNudge"); return false; }
		if (XWErrands::IsNudged(World, ErrandId)) { OutWhyKey = TEXT("Yog.AlreadyNudged"); return false; }
		return true;
	}

	/** n 回合里败露次数少于 Limit 的几率（每回合 q） */
	float ChanceBelow(int32 Turns, float Q, int32 Limit)
	{
		if (Q <= 0.0f) { return 1.0f; }
		if (Q >= 1.0f) { return Turns < Limit ? 1.0f : 0.0f; }
		float Sum = 0.0f;
		double Binom = 1.0;   // C(n, k)
		for (int32 K = 0; K < Limit && K <= Turns; ++K)
		{
			if (K > 0) { Binom = Binom * (Turns - K + 1) / K; }
			Sum += (float)(Binom * FMath::Pow(Q, (float)K) * FMath::Pow(1.0f - Q, (float)(Turns - K)));
		}
		return FMath::Clamp(Sum, 0.0f, 1.0f);
	}

	TArray<FFirstRewindHook>& RewindHooks() { static TArray<FFirstRewindHook> List; return List; }
	FString RewindFile() { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("Rewinds.txt")); }

	/** 回溯次数文件：每行「局 Id<Tab>次数」 */
	void ReadRewinds(TMap<FString, int32>& Out)
	{
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *RewindFile())) { return; }
		for (const FString& Line : Lines)
		{
			FString Key, Count;
			if (Line.Split(TEXT("\t"), &Key, &Count)) { Out.Add(Key, FCString::Atoi(*Count)); }
		}
	}
}

// --- 表与开放 -----------------------------------------------------------------

const TArray<FYogAbilityDef>& GetAll() { return Defs(); }

const FYogAbilityDef* Find(EYogAbility Ability)
{
	return Defs().FindByPredicate([Ability](const FYogAbilityDef& D) { return D.Ability == Ability; });
}

bool IsUnlocked(const FXWWorld& World, EYogAbility Ability)
{
	const FYogAbilityDef* D = Find(Ability);
	const FPerson* P = Hero(World);
	return D && P && !D->bLater && P->Rank >= D->Rank;
}

int32 GetCooldownLeft(const FXWWorld& World, EYogAbility Ability)
{
	const TArray<int32>& Ready = World.YogAbilities.ReadyTurn;
	return Ready.IsValidIndex((int32)Ability) ? FMath::Max(0, Ready[(int32)Ability] - World.GetCurrentTurn()) : 0;
}

bool GetCost(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount)
{
	const EYogAbility A = AbilityOf(Command.Verb);
	const FYogAbilityDef* D = A != EYogAbility::Num ? Find(A) : nullptr;
	if (!D || D->Energy <= 0) { return false; }
	if (A == EYogAbility::Omen)   // 同一回合同一道再看不花（看的那一条指令照扣：执行在扣精力之前，序号那时还没往后走）
	{
		const int32 I = World.YogAbilities.Omens.Find(Command.Id);
		if (I != INDEX_NONE && World.YogAbilities.OmenSeqs.IsValidIndex(I) && World.YogAbilities.OmenSeqs[I] != World.NextCommandSeq) { return false; }
	}
	OutKind = D->Kind;
	OutAmount = D->Energy;
	return true;
}

// 王的精力：能力指令按能力表花（精力不回头调这里）
static FXWEnergyCostRegistrar GCost(&GetCost);

// --- 指令 ---------------------------------------------------------------------

FCommandResult Check(const FXWWorld& World, const FXWCommand& C)
{
	const EYogAbility A = AbilityOf(C.Verb);
	if (A == EYogAbility::Num) { return Fail(TEXT("BadVerb"), TEXT("Command.BadVerb")); }
	if (!C.Issuer.IsSet() || C.Issuer != World.GetProtagonist()) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }
	if (!IsUnlocked(World, A))
	{
		const FYogAbilityDef* D = Find(A);
		return Make(false, TEXT("YogLocked"), XWText::Fmt(TEXT("Yog.Locked"), TEXT("Rank"), FText::FromString(D ? GetSequenceRankName(D->Rank) : TEXT("?"))));
	}
	if (const int32 Left = GetCooldownLeft(World, A); Left > 0) { return Make(false, TEXT("YogCooldown"), XWText::Fmt(TEXT("Yog.Cooldown"), TEXT("Turns"), XWText::Int(Left))); }
	const FWorldYogAbilities& S = World.YogAbilities;
	switch (A)
	{
	case EYogAbility::InnerVoice: return Ok();
	case EYogAbility::Panel:
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Target);
		if (!P) { return Fail(TEXT("NoPerson"), TEXT("Yog.NoPerson")); }
		return S.Panels.Contains(C.Target) ? Fail(TEXT("AlreadyOpen"), TEXT("Yog.PanelAlreadyOpen")) : Ok();
	}
	case EYogAbility::Omen:
	{
		const FEdictDef* Def = XWEdicts::Find(C.Id);
		return Def && Def->Verb == ECommandVerb::Num ? Ok() : Fail(TEXT("NoEdict"), TEXT("Yog.NoEdict"));
	}
	case EYogAbility::Retrospect:
		if (!World.GetChronicle().GetEntries().IsValidIndex(C.Slot)) { return Fail(TEXT("NoEntry"), TEXT("Yog.NoEntry")); }
		return S.LookedBack.Contains(C.Slot) ? Fail(TEXT("AlreadyLooked"), TEXT("Yog.AlreadyLooked")) : Ok();
	case EYogAbility::Presence:
		if (C.Tile < 0 || C.Tile >= World.GetMap().GetTileCount()) { return Fail(TEXT("BadTile"), TEXT("Yog.BadTile")); }
		return S.PresenceTile != INDEX_NONE ? Fail(TEXT("AlreadyPresent"), TEXT("Yog.AlreadyPresent")) : Ok();
	case EYogAbility::Fate:
	{
		FString WhyKey;
		return CanFate(World, C.Slot, WhyKey) ? Ok() : Fail(TEXT("CannotNudge"), *WhyKey);
	}
	default: return Fail(TEXT("YogLocked"), TEXT("Yog.Later"));
	}
}

FCommandResult Execute(FXWWorld& World, const FXWCommand& C)
{
	const EYogAbility A = AbilityOf(C.Verb);
	const FYogAbilityDef* D = Find(A);
	if (!D) { return Fail(TEXT("BadVerb"), TEXT("Command.BadVerb")); }
	FWorldYogAbilities& S = World.YogAbilities;
	FCommandResult R = Ok();
	switch (A)
	{
	case EYogAbility::InnerVoice:
		S.bInnerVoice = C.bFlag;
		break;
	case EYogAbility::Panel:
		S.Panels.AddUnique(C.Target);
		break;
	case EYogAbility::Omen:
	{
		FString Why;
		const float Chance = GetOmenChance(World, C, &Why);
		if (!S.Omens.Contains(C.Id)) { S.Omens.Add(C.Id); S.OmenSeqs.Add(World.NextCommandSeq); }
		R.Text = XWText::Fmt(TEXT("Yog.OmenResult"), TEXT("Tenths"), XWText::Int(FMath::RoundToInt(Chance * 10.0f)), TEXT("Why"), FText::FromString(Why));
		break;
	}
	case EYogAbility::Retrospect:
		S.LookedBack.AddUnique(C.Slot);
		break;
	case EYogAbility::Presence:
	{
		S.PresenceTile = C.Tile;
		const FGodHandle God = PresenceGod(World, C.Tile);   // 被别的神注视（到线由神注视每回合判）
		if (God.IsSet() && Params().PresenceGaze > 0.0f)
		{
			XWNetwork::Add(World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(World.GetProtagonist()), Params().PresenceGaze, TEXT("YogPresence"));
		}
		World.RefreshKnowledge(HeroCiv(World));   // 这一片当场全开
		break;
	}
	case EYogAbility::Fate:
		XWErrands::Nudge(World, C.Slot);
		break;
	default:
		return Fail(TEXT("YogLocked"), TEXT("Yog.Later"));
	}
	StartCooldown(World, *D);
	Harm(World, *D);
	UE_LOG(LogTemp, Log, TEXT("[XW] Yog ability %s used (turn %d)"), GetYogAbilityId(A), World.GetCurrentTurn());
	return R;
}

// --- 心声 ---------------------------------------------------------------------

bool IsInnerVoiceOn(const FXWWorld& World) { return World.YogAbilities.bInnerVoice; }

bool GetInnerView(const FXWWorld& World, FPersonHandle Person, FInnerView& Out)
{
	Out = FInnerView();
	if (!IsInnerVoiceOn(World) || !World.GetEntities().FindPerson(Person)) { return false; }
	const FPersonHandle King = World.GetProtagonist();
	if (King.IsSet() && King != Person)
	{
		Out.KingAffection = XWBonds::GetEffective(World, Person, TEXT("Affection"), King);
		Out.Regard = XWAuthority::GetRegard(World, Person, King);
	}
	float FaithSecond = 0.0f;
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties)   // 按第一次交集的先后 —— 同值取先来的，确定
		{
			if (const FPersonHandle Other = Tie.Target.AsPerson(); Other.IsSet())
			{
				const float Grudge = XWBonds::GetGrudge(World, Person, Other);
				if (Grudge > Out.GrudgeValue) { Out.Grudge = Other; Out.GrudgeValue = Grudge; }
				if (Tie.Get(TEXT("Love")) > Out.LoveValue) { Out.Love = Other; Out.LoveValue = Tie.Get(TEXT("Love")); }
				if (Tie.Get(TEXT("Rivalry")) > Out.EnvyValue) { Out.Envy = Other; Out.EnvyValue = Tie.Get(TEXT("Rivalry")); }
			}
			else if (Tie.Target.AsGod().IsSet())
			{
				const float F = Tie.Get(TEXT("Faith"));
				if (F > Out.Faith) { FaithSecond = Out.Faith; Out.Faith = F; }
				else if (F > FaithSecond) { FaithSecond = F; }
			}
		}
	}
	Out.Belief = XWStances::GetMainGod(World, Person);
	if (Out.Belief.IsSet()) { Out.Faith = XWStances::GetFaith(World, Person, Out.Belief); }
	Out.FaithLead = FMath::Max(0.0f, Out.Faith - FaithSecond);
	Out.Chosen = XWOracles::GetChosenGod(World, Person);
	return true;
}

FString GetOracleInner(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task)
{
	if (!IsInnerVoiceOn(World) || !Task.IsSet()) { return FString(); }
	const FGod* God = World.GetGods().Find(Task.First.God.IsSet() ? Task.First.God : Seat.God);
	const FText Name = FText::FromString(God ? God->Name : XWText::Str(TEXT("Oracle.God")));
	switch (Task.Source)
	{
	case EOracleSource::Fake: return XWText::Fmt(TEXT("Yog.OracleInner.Fake"), TEXT("God"), Name);   // 奈亚冒充的：看得出不是那位神
	case EOracleSource::Adam: return XWText::Str(TEXT("Yog.OracleInner.Adam"));
	default:                  return XWText::Fmt(TEXT("Yog.OracleInner.God"), TEXT("God"), Name);
	}
}

// --- 看面板、亲临 ---------------------------------------------------------------

bool IsPanelOpen(const FXWWorld& World, FPersonHandle Person) { return World.YogAbilities.Panels.Contains(Person); }

bool IsRevealed(const FXWWorld& World, FPersonHandle Person)
{
	return IsPanelOpen(World, Person) || WithinPresence(World, TileOf(World, Person));
}

bool IsPresentAt(const FXWWorld& World, int32 Tile) { return WithinPresence(World, Tile); }

void AddPresenceSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles)
{
	const int32 Center = World.YogAbilities.PresenceTile;
	if (Center == INDEX_NONE || !Civ.IsSet() || Civ != HeroCiv(World)) { return; }
	TArray<FSpatialTileHit> Tiles;
	XWSpatial::GetTilesWithin(World, Center, FMath::Max(0, Params().PresenceRadius), ESpatialDistance::Hex, Tiles);
	for (const FSpatialTileHit& H : Tiles) { InOutTiles.Add(H.Tile); }
}

// --- 预兆 ---------------------------------------------------------------------

float GetOmenChance(const FXWWorld& World, const FXWCommand& EdictDraft, FString* OutWhy)
{
	auto Why = [OutWhy](const FString& Text) { if (OutWhy) { *OutWhy = Text; } };
	FXWCommand C = EdictDraft;
	C.Verb = ECommandVerb::IssueEdict;
	const FEdictDef* Def = XWEdicts::Find(C.Id);
	if (!Def) { Why(XWText::Str(TEXT("Yog.NoEdict"))); return 0.0f; }

	// ① 过审、解锁、冷却、金币（强行颁布照样算过）
	const FCommandResult Checked = XWEdicts::Check(World, C);
	if (!Checked.bOk) { Why(Checked.Text); return 0.0f; }

	// ② 承办人听不听（同指令层的听令：危险度读敕令表，坏事看他在不在乎对象）；讨价还价算肯办（答应条件就照办）
	const FPersonHandle Actor = C.Actor;
	if (Actor.IsSet() && Actor != World.GetProtagonist())
	{
		const FObedienceVerdict V = XWObedience::Judge(World, Actor, C.Verb, FMath::Max(0.0f, XWEdicts::GetDanger(C.Id)), Def->bHarms ? C.Target : FPersonHandle());
		if (V.Answer == EObedience::Delay || V.Answer == EObedience::Refuse) { Why(V.Text); return 0.0f; }
	}
	if (Def->Settle != EEdictSettle::Errand || Def->ErrandKind.IsNone()) { Why(FString()); return 1.0f; }

	// ③ 差事：期限内办不办得完、败露会不会满到失败
	const FErrandKindDef* Kind = XWErrands::FindKind(Def->ErrandKind);
	if (!Kind || !Actor.IsSet()) { Why(FString()); return 1.0f; }
	FErrand E;
	E.Kind = Def->ErrandKind;
	E.Leader = Actor;
	E.Members = C.People;
	int32 Turns = Kind->DefaultTurns;
	if (!Kind->bWalks)   // 要走路的（传教、出征、探索、办神谕）进度不自己涨，只算败露
	{
		float Per = XWErrands::GetProgressPerTurn(World, E);
		const FEdictParams& Pa = XWParams::Get<FEdictParams>();
		const FKingRegard R = XWAuthority::GetRegard(World, Actor, World.GetProtagonist());
		Per *= FMath::Clamp(1.0f + (R.Grace - R.Hate) / FMath::Max(1.0f, Pa.EagerDivisor), Pa.EagerMin, Pa.EagerMax);   // 走样：同敕令的卖力系数
		if (Per <= 0.0f) { Why(XWText::Str(TEXT("Yog.OmenTooSlow"))); return 0.0f; }
		Turns = FMath::CeilToInt(100.0f / Per);
		if (Turns > Kind->DefaultTurns) { Why(XWText::Str(TEXT("Yog.OmenTooSlow"))); return 0.0f; }
	}
	const float Q = XWErrands::GetExposureChance(World, E) / 100.0f;
	const float Chance = ChanceBelow(Turns, Q, FMath::Max(1, XWParams::Get<FErrandParams>().ExposureLimit));
	Why(Chance < 1.0f ? XWText::Str(TEXT("Yog.OmenExposure")) : FString());
	return Chance;
}

bool HasOmen(const FXWWorld& World, FName EdictId) { return World.YogAbilities.Omens.Contains(EdictId); }

// --- 回望 ---------------------------------------------------------------------

bool HasLookedBack(const FXWWorld& World, int32 ChronicleEntry) { return World.YogAbilities.LookedBack.Contains(ChronicleEntry); }

bool GetRetrospect(const FXWWorld& World, int32 ChronicleEntry, FRetrospectView& Out)
{
	Out = FRetrospectView();
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	if (!HasLookedBack(World, ChronicleEntry) || !Entries.IsValidIndex(ChronicleEntry)) { return false; }
	const FChronicleEntry& X = Entries[ChronicleEntry];
	Out.Entry = ChronicleEntry;
	TArray<FNetNode> Subjects;
	if (X.Person.IsSet()) { Subjects.Add(FNetNode::Of(X.Person)); }
	if (X.City.IsSet()) { Subjects.Add(FNetNode::Of(X.City)); }
	if (X.Civ.IsSet()) { Subjects.Add(FNetNode::Of(X.Civ)); }
	if (X.OtherCiv.IsSet()) { Subjects.Add(FNetNode::Of(X.OtherCiv)); }
	const int32 Radius = FMath::Max(0, Params().RetrospectRadius);

	// 暗中办这件事的人：那一回合还在办（或那一回合结束）的暗中差事，对着事主或事发那一片
	for (const FErrand& E : World.Errands.List)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
		if (!Kind || !Kind->bSecret || E.StartTurn > X.Turn || (E.Status != EErrandStatus::Active && E.EndTurn < X.Turn)) { continue; }
		const bool bAim = Subjects.Contains(E.Target)
			|| (E.TargetTile != INDEX_NONE && X.Tile != INDEX_NONE && World.GetGrid().GetDistance(E.TargetTile, X.Tile) <= Radius);
		if (!bAim) { continue; }
		Out.Hands.AddUnique(E.Leader);
		for (FPersonHandle M : E.Members) { Out.Hands.AddUnique(M); }
		if (E.Issuer.IsSet()) { Out.Issuers.AddUnique(E.Issuer); }
	}

	// 那一回合说到事主（或出自动手的人）的文书
	for (const FDocument& D : World.Documents.List)
	{
		if (D.Turn != X.Turn) { continue; }
		bool bAbout = Subjects.Contains(D.Speaker) || Out.Hands.Contains(D.Speaker.AsPerson());
		for (const FDocFact& F : D.Facts) { bAbout = bAbout || Subjects.Contains(F.About); }
		if (bAbout) { Out.Documents.Add(D.Id); }
	}
	return true;
}

// --- 回溯 ---------------------------------------------------------------------

int32 NoteRewind(FXWWorld& World, const FString& GameKey)
{
	TMap<FString, int32> All;
	ReadRewinds(All);
	const int32 Count = ++All.FindOrAdd(GameKey);
	All.KeySort([](const FString& A, const FString& B) { return A < B; });
	TArray<FString> Lines;
	for (const TPair<FString, int32>& P : All) { Lines.Add(FString::Printf(TEXT("%s\t%d"), *P.Key, P.Value)); }
	FFileHelper::SaveStringArrayToFile(Lines, *RewindFile(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogTemp, Log, TEXT("[XW] Rewind %d for game %s"), Count, *GameKey);
	if (Count == 1) { for (FFirstRewindHook Hook : RewindHooks()) { if (Hook) { Hook(World); } } }
	return Count;
}

void AddFirstRewindHook(FFirstRewindHook Hook) { RewindHooks().Add(Hook); }

// --- 回合 ---------------------------------------------------------------------

void TickTurn(FXWWorld& World)
{
	FWorldYogAbilities& S = World.YogAbilities;
	S.Panels.Reset();
	S.Omens.Reset();
	S.OmenSeqs.Reset();
	S.PresenceTile = INDEX_NONE;   // 视野在这之后的那次刷新里收回
}
}
