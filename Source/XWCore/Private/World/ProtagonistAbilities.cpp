// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProtagonistAbilities.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/SequenceTable.h"
#include "Movement/MovementRules.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/AIRules.h"
#include "World/BattleZones.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Observation.h"
#include "World/ProtagonistTruth.h"
#include "World/Decrees.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetAbilityDomainName(EAbilityDomain Domain)
{
	switch (Domain)
	{
	case EAbilityDomain::Know: return XWText::Ptr(TEXT("Enum.EAbilityDomain.Know"));
	case EAbilityDomain::Time: return XWText::Ptr(TEXT("Enum.EAbilityDomain.Time"));
	case EAbilityDomain::Gate: return XWText::Ptr(TEXT("Enum.EAbilityDomain.Gate"));
	default:                   return XWText::Ptr(TEXT("Enum.EAbilityDomain.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAbilityDomainName */
const TCHAR* GetAbilityDomainId(EAbilityDomain Value)
{
	switch (Value)
	{
	case EAbilityDomain::Know: return TEXT("Know");
	case EAbilityDomain::Time: return TEXT("Time");
	case EAbilityDomain::Gate: return TEXT("Gate");
	default: return TEXT("?");
	}
}

const TCHAR* GetAbilityKindName(EAbilityKind Kind)
{
	switch (Kind)
	{
	case EAbilityKind::Active:  return XWText::Ptr(TEXT("Enum.EAbilityKind.Active"));
	case EAbilityKind::Passive: return XWText::Ptr(TEXT("Enum.EAbilityKind.Passive"));
	case EAbilityKind::OnDeath: return XWText::Ptr(TEXT("Enum.EAbilityKind.OnDeath"));
	default:                    return XWText::Ptr(TEXT("Enum.EAbilityKind.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAbilityKindName */
const TCHAR* GetAbilityKindId(EAbilityKind Value)
{
	switch (Value)
	{
	case EAbilityKind::Active: return TEXT("Active");
	case EAbilityKind::Passive: return TEXT("Passive");
	case EAbilityKind::OnDeath: return TEXT("OnDeath");
	default: return TEXT("?");
	}
}

FString FProtagonistAbilityDef::GetFullName() const
{
	return FString::Printf(TEXT("%s·%s"), GetAbilityDomainName(Domain), *Name);
}

namespace XWProtagonist
{

namespace
{
	const TCHAR* File = TEXT("ProtagonistAbilities.csv");

	TArray<FProtagonistAbilityDef>& Storage() { static TArray<FProtagonistAbilityDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Domain"), TEXT("Name"), TEXT("Kind"), TEXT("Cooldown"), TEXT("Divinity"), TEXT("Clamor"), TEXT("Radius"), TEXT("Turns"), TEXT("Step"), TEXT("Text") };
		TArray<FProtagonistAbilityDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FProtagonistAbilityDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			XWData::ParseEnumCell(T, Row, TEXT("Domain"), &GetAbilityDomainId, D.Domain, OutErrors);
			D.Name = T.Get(Row, T.FindColumn(TEXT("Name")));
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetAbilityKindId, D.Kind, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Cooldown")), D.Cooldown, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Divinity")), D.Divinity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Clamor")), D.Clamor, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Radius")), D.Radius, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Turns")), D.Turns, OutErrors);
			D.Step = T.Get(Row, T.FindColumn(TEXT("Step")));
			D.Text = T.Get(Row, T.FindColumn(TEXT("Text")));
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" missing Id or Name")); continue; }
			if (Out.ContainsByPredicate([&D](const FProtagonistAbilityDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate")); continue; }
			if (D.Cooldown < 0 || D.Divinity < 0.0f || D.Clamor < 0.0f) { OutErrors.Add(T.Where(Row) + TEXT(" Cooldown / Divinity / Clamor must not be negative")); continue; }
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("ProtagonistAbilities"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

const TArray<FProtagonistAbilityDef>& GetAbilities()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("ProtagonistAbilities"), Errors);
	}
	return Storage();
}

const FProtagonistAbilityDef* FindAbility(FName Id)
{
	return GetAbilities().FindByPredicate([Id](const FProtagonistAbilityDef& D) { return D.Id == Id; });
}

FPersonHandle FindProtagonist(const FXWWorld& World)
{
	FPersonHandle Found;
	World.GetEntities().ForEachPerson([&Found](FPersonHandle H, const FPerson& P)
	{
		if (P.bProtagonist && !Found.IsSet()) { Found = H; }
	});
	return Found;
}

int32 GetCooldownLeft(const FXWWorld& World, FName AbilityId)
{
	const int32* Ready = World.ProtagonistCooldowns.Find(AbilityId);
	return Ready ? FMath::Max(0, *Ready - World.GetCurrentTurn()) : 0;
}

void StartCooldown(FXWWorld& World, FName AbilityId)
{
	const FProtagonistAbilityDef* Def = FindAbility(AbilityId);
	if (!Def || Def->Cooldown <= 0) { World.ProtagonistCooldowns.Remove(AbilityId); return; }
	int32 Cooldown = Def->Cooldown;
	if (const FPerson* P = World.GetEntities().FindPerson(FindProtagonist(World)))   // 神令 · 门扉余荫（E-3a）：向零取整，最少 1
	{
		Cooldown = FMath::Max(1, Cooldown + (int32)XWDecrees::GetEffect(World, P->Civilization, TEXT("AbilityCooldownDelta")));
	}
	World.ProtagonistCooldowns.Add(AbilityId, World.GetCurrentTurn() + Cooldown);
}

namespace
{
	FCommandResult MakeResult(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	const FName MindSightId(TEXT("Ability.MindSight"));
	const FName SkyEyeId(TEXT("Ability.SkyEye"));
	const FName TruthId(TEXT("Ability.Truth"));
	const FName GateId(TEXT("Ability.Gate"));
	const FName SealId(TEXT("Ability.Seal"));

	FCivilizationHandle HeroCiv(const FXWWorld& World)
	{
		const FPerson* Hero = World.GetEntities().FindPerson(FindProtagonist(World));
		return Hero ? Hero->Civilization : FCivilizationHandle();
	}

	/** 本国的市中心（传进城用） */
	FCityHandle OwnCityAt(const FXWWorld& World, FCivilizationHandle Me, int32 Tile)
	{
		const FCityHandle H = World.GetCities().GetTileOwner(Tile);
		const FCity* C = World.GetCities().Find(H);
		return C && C->Civilization == Me && C->CenterTile == Tile ? H : FCityHandle();
	}

	bool CanLandOn(const FXWWorld& World, FPersonHandle Who, int32 Tile)
	{
		return World.GetGrid().IsValidIndex(Tile) && XWMovement::IsStandable(World.GetMap(), Tile, World.GetMovementParamsFor(Who)) && World.CanStandAt(Who, Tile);
	}

	/** 把一个人从地图或城里拿下来（悬空）：撤专家岗、摘市民名单、清占格 */
	void Lift(FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		if (P->IsOnMap()) { World.TakePersonOffMap(Who); return; }
		if (const FCityHandle City = World.GetCities().GetCityOf(Who); City.IsSet())
		{
			const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Who);
			if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, Who, World.GetEntities()); }
			World.GetCities().RemoveCitizen(City, Who);
		}
	}

	FName QuestionOf(const FXWCommand& C) { return C.Ids.Num() > 0 ? C.Ids[0] : FName(); }

	/** 点了别国的城：认识的别国、而且是那座城的市中心 */
	bool IsKnownForeignCity(const FXWWorld& World, FCivilizationHandle Me, FCityHandle City);

	/** 本文明此刻看得见他：在地图上，而且那一格现在可见 */
	bool CanSeePerson(const FXWWorld& World, FCivilizationHandle Viewer, const FPerson& P)
	{
		if (P.Civilization == Viewer) { return true; }
		const FCivilizationKnowledge* K = World.GetKnowledge(Viewer);
		return P.IsOnMap() && K && K->IsVisible(P.TileIndex);
	}

	bool KnowsCiv(const FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Other)
	{
		TArray<FCivilizationHandle> Known;
		XWObserve::GetKnownCivilizations(World, Me, Known);
		return Known.Contains(Other);
	}

	bool IsKnownForeignCity(const FXWWorld& World, FCivilizationHandle Me, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		return C && C->Civilization != Me && KnowsCiv(World, Me, C->Civilization);
	}

	FString DescribeMemories(const FXWWorld& World, FPersonHandle H, int32 Max)
	{
		const TArray<FModelMemory>* Mem = World.ModelMemory.Find(H);
		if (!Mem || Mem->Num() == 0) { return TEXT("  他只按规矩行事，没有心声\n"); }
		FString S;
		for (int32 I = Mem->Num() - 1, N = 0; I >= 0 && N < Max; --I, ++N)
		{
			const FModelMemory& M = (*Mem)[I];
			S += FString::Printf(TEXT("  第 %d 回合：%s"), M.Turn, *M.Did);
			if (!M.Reason.IsEmpty()) { S += TEXT("。理由：") + M.Reason; }
			if (!M.Monologue.IsEmpty()) { S += TEXT("。心里想：「") + M.Monologue + TEXT("」"); }
			S += TEXT("\n");
		}
		return S;
	}

	FString DescribePerson(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return FString(); }
		const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		FString S = FString::Printf(TEXT("「%s」· %s · %s · 神性 %.0f / %.0f\n\n心声：\n"), *P->Name, Civ ? *Civ->Name : TEXT("无文明"),
			GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->GetDivinityCeiling());
		S += DescribeMemories(World, H, 3);
		S += TEXT("\n最近的决定：\n");
		int32 N = 0;
		for (int32 I = World.CommandLog.Num() - 1; I >= 0 && N < 5; --I)
		{
			const FCommandLogEntry& E = World.CommandLog[I];
			if (E.Issuer != H) { continue; }
			FXWCommand Parsed;
			FString Error;
			const FString Reason = XWCommand::FromJson(World, E.Command, Parsed, Error) ? Parsed.Reason : FString();
			S += FString::Printf(TEXT("  第 %d 回合 %s：%s%s\n"), E.Turn, GetCommandVerbName(E.Verb), E.Result.bOk ? TEXT("成了") : *(TEXT("没成，") + E.Result.Text),
				Reason.IsEmpty() ? TEXT("") : *(TEXT("（") + Reason + TEXT("）")));
			++N;
		}
		if (N == 0) { S += TEXT("  最近没有下过指令\n"); }
		return S;
	}

	FString DescribeCiv(const FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Target, int32 UntilTurn)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(Target);
		if (!Civ) { return FString(); }
		const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
		const FPersonHandle King = XWDiplomacy::GetKing(World, Target);
		const FPerson* K = World.GetEntities().FindPerson(King);
		FString S = FString::Printf(TEXT("「%s」· 信 %s · 王「%s」\n\n方针："), *Civ->Name, God ? *God->Name : TEXT("?"), K ? *K->Name : TEXT("空缺"));
		TArray<FString> Dirs;
		for (FName D : Civ->Directions) { const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(D); Dirs.Add(Def ? Def->Name : D.ToString()); }
		S += Dirs.Num() > 0 ? FString::Join(Dirs, TEXT("、")) : FString(TEXT("没定方针"));
		S += TEXT("\n\n对各国：\n");
		TArray<FCivilizationHandle> All;
		World.GetEntities().GetAllCivilizations(All);
		for (FCivilizationHandle O : All)
		{
			const FCivilization* Other = World.GetEntities().FindCivilization(O);
			if (!Other || O == Target) { continue; }
			const float Opinion = XWDiplomacy::GetOpinion(World, Target, O);
			S += FString::Printf(TEXT("  「%s」%s · 关系值 %+.0f（%s）%s\n"), *Other->Name, GetDiplomaticStateName(XWDiplomacy::GetState(World, Target, O)),
				Opinion, XWDiplomacy::GetOpinionLevelName(World, Opinion), O == Me ? TEXT("← 我们") : TEXT(""));
		}
		S += TEXT("\n王的心声：\n");
		S += King.IsSet() ? DescribeMemories(World, King, 3) : FString(TEXT("  王空缺\n"));
		S += FString::Printf(TEXT("\n对它的情报第 4 层（心智）到第 %d 回合"), UntilTurn);
		return S;
	}
}

FString GetNotReadyReason(const FXWWorld& World, FName AbilityId)
{
	const FProtagonistAbilityDef* Def = FindAbility(AbilityId);
	if (!Def) { return TEXT("没有这个能力"); }
	if (Def->Kind != EAbilityKind::Active) { return TEXT("这是被动，不用下令"); }
	if (!Def->Step.IsEmpty()) { return FString::Printf(TEXT("在 %s 做"), *Def->Step); }
	const FPerson* P = World.GetEntities().FindPerson(FindProtagonist(World));
	if (!P) { return TEXT("世界上还没有主角"); }
	if (P->IsIncapacitated()) { return TEXT("主角倒下了"); }
	if (const int32 Left = GetCooldownLeft(World, AbilityId)) { return FString::Printf(TEXT("还要冷却 %d 回合"), Left); }
	const float Cost = AbilityId == TEXT("Ability.Rewind") ? GetRewindCost(World) : Def->Divinity;   // 回溯递增（C-1h）
	if (P->GetHeldDivinity() < Cost) { return FString::Printf(TEXT("神性不够（要 %.0f）"), Cost); }
	return FString();
}

FCommandResult CheckUse(const FXWWorld& World, const FXWCommand& C)
{
	const FProtagonistAbilityDef* Def = FindAbility(C.Id);
	if (!Def) { return MakeResult(false, TEXT("UnknownAbility"), TEXT("没有这个能力")); }
	const FPerson* P = World.GetEntities().FindPerson(C.Issuer);
	if (!P || !P->bProtagonist) { return MakeResult(false, TEXT("NotProtagonist"), TEXT("只有门之钥能用")); }
	if (const FString Why = GetNotReadyReason(World, C.Id); !Why.IsEmpty()) { return MakeResult(false, TEXT("NotReady"), Why); }
	if (C.Id == MindSightId)
	{
		if (C.Target.IsSet())
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			if (!T) { return MakeResult(false, TEXT("NoTarget"), TEXT("没有这个人")); }
			return CanSeePerson(World, P->Civilization, *T) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("NotVisible"), TEXT("现在看不见他"));
		}
		if (C.TargetCiv.IsSet())
		{
			if (C.TargetCiv == P->Civilization || !World.GetEntities().FindCivilization(C.TargetCiv)) { return MakeResult(false, TEXT("BadCiv"), TEXT("要选别的文明")); }
			return KnowsCiv(World, P->Civilization, C.TargetCiv) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("Unknown"), TEXT("还不认识这个文明"));
		}
		return MakeResult(false, TEXT("NoTarget"), TEXT("选一个人，或一座别国的城"));
	}
	if (C.Id == SkyEyeId)
	{
		return World.GetGrid().IsValidIndex(C.Tile) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("BadTile"), TEXT("选地图上的一格"));
	}
	if (C.Id == GateId)   // 咫尺天涯（C-1g）
	{
		if (!CanGateTarget(World, C.Target)) { return MakeResult(false, TEXT("NoTarget"), TEXT("选一个看得见的人，或本国城里的人")); }
		TArray<int32> Dest;
		GetGateDestinations(World, C.Target, Dest);
		return Dest.Contains(C.Tile) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("BadTile"), TEXT("落点要是主角去过或看得见、他能站的格"));
	}
	if (C.Id == SealId)   // 逐出此界（C-1g）
	{
		const FPerson* T = World.GetEntities().FindPerson(C.Target);
		if (!T || !T->IsOnMap() || !CanSeePerson(World, P->Civilization, *T)) { return MakeResult(false, TEXT("NoTarget"), TEXT("选一个看得见、站在地图上的人")); }
		if (T->bProtagonist) { return MakeResult(false, TEXT("Self"), TEXT("不能关自己")); }
		return MakeResult(true, TEXT("Ok"), TEXT("可以"));
	}
	if (C.Id == TruthId)   // 有问必答（C-1e）
	{
		const FTruthQuestionDef* Q = XWTruth::FindQuestion(QuestionOf(C));
		if (!Q) { return MakeResult(false, TEXT("NoQuestion"), TEXT("问哪一问？")); }
		switch (Q->Target)
		{
		case ETruthTarget::Tile:
			return World.GetGrid().IsValidIndex(C.Tile) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("BadTile"), TEXT("选地图上的一格"));
		case ETruthTarget::Person:
			if (const FPerson* T = World.GetEntities().FindPerson(C.Target))
			{
				return CanSeePerson(World, P->Civilization, *T) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("NotVisible"), TEXT("现在看不见他"));
			}
			if (IsKnownForeignCity(World, P->Civilization, C.TargetCity))
			{
				const FCity* City = World.GetCities().Find(C.TargetCity);
				return World.GetEntities().FindPerson(City->Governor) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("NoGovernor"), TEXT("那座城没有城主"));
			}
			return MakeResult(false, TEXT("NoTarget"), TEXT("选一个人，或一座别国的城（问它的城主）"));
		case ETruthTarget::Civilization:
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			const FCivilizationHandle Civ = C.TargetCiv.IsSet() ? C.TargetCiv : (City ? City->Civilization : FCivilizationHandle());
			if (!Civ.IsSet() || Civ == P->Civilization) { return MakeResult(false, TEXT("NoTarget"), TEXT("选一座别国的城")); }
			return KnowsCiv(World, P->Civilization, Civ) ? MakeResult(true, TEXT("Ok"), TEXT("可以")) : MakeResult(false, TEXT("Unknown"), TEXT("还不认识这个文明"));
		}
		default:
			return MakeResult(true, TEXT("Ok"), TEXT("可以"));
		}
	}
	if (C.Id == TEXT("Ability.Rewind")) { return MakeResult(false, TEXT("Host"), TEXT("回溯要换掉整个世界，由游戏层做（人物面板按钮或 XW.Protagonist 回溯）")); }
	return MakeResult(false, TEXT("NotYet"), TEXT("这个能力还没接上"));
}

FCommandResult Use(FXWWorld& World, const FXWCommand& C)
{
	const FCommandResult Check = CheckUse(World, C);
	if (!Check.bOk) { return Check; }
	const FProtagonistAbilityDef* Def = FindAbility(C.Id);
	FPerson* P = World.GetEntities().FindPerson(C.Issuer);
	const FCivilizationHandle Me = P->Civilization;
	const int32 Turn = World.GetCurrentTurn();
	const int32 Until = Turn + FMath::Max(1, Def->Turns) - 1;
	if (Def->Divinity > 0.0f) { P->BoundReason = FMath::Max(0.0f, P->BoundReason - Def->Divinity); }
	const FPerson* Target = World.GetEntities().FindPerson(C.Target);
	if (C.Id != GateId || (Target && Target->Civilization != Me)) { World.PendingProtagonistClamor += Def->Clamor; }   // 咫尺天涯只在传的不是本国的人时加（C-1g）
	StartCooldown(World, C.Id);

	FString Text;
	if (C.Id == MindSightId && C.Target.IsSet())
	{
		Text = DescribePerson(World, C.Target);
	}
	else if (C.Id == MindSightId)
	{
		if (FCivilizationKnowledge* K = World.GetKnowledgeSystemMutable().Find(Me))
		{
			if (K->GetIntelGrant(C.TargetCiv) < EIntelLayer::Mind) { K->SetIntelGrant(C.TargetCiv, EIntelLayer::Mind); }
		}
		int32& Stored = World.ProtagonistIntelUntil.FindOrAdd(C.TargetCiv);
		Stored = FMath::Max(Stored, Until);
		Text = DescribeCiv(World, Me, C.TargetCiv, Stored);
	}
	else if (C.Id == TruthId)   // 有问必答（C-1e）
	{
		Text = XWTruth::Answer(World, Me, QuestionOf(C), C.Tile, C.Target, C.TargetCity, C.TargetCiv);
	}
	else if (C.Id == GateId)   // 咫尺天涯（C-1g）
	{
		FPerson* T = World.GetEntities().FindPerson(C.Target);
		const FString From = T->IsOnMap() ? FString::Printf(TEXT("[%d, %d]"), World.GetGrid().ToOffset(T->TileIndex).Col, World.GetGrid().ToOffset(T->TileIndex).Row)
			: (World.GetCities().Find(World.GetCities().GetCityOf(C.Target)) ? FString::Printf(TEXT("「%s」城里"), *World.GetCities().Find(World.GetCities().GetCityOf(C.Target))->Name) : FString(TEXT("?")));
		const FString Name = T->Name;
		const FCivilizationHandle TargetCiv = T->Civilization;
		const FCityHandle Into = TargetCiv == Me ? OwnCityAt(World, Me, C.Tile) : FCityHandle();
		Lift(World, C.Target);
		T = World.GetEntities().FindPerson(C.Target);
		T->MoveGoal = INDEX_NONE;
		T->bStandby = false;
		T->PreachCity = FCityHandle();
		T->PreachTurns = 0;
		World.PersonJobs.Remove(C.Target);
		if (Into.IsSet())   // 传回本国的城：进城；倒下的算救回（同「救助」）
		{
			World.GetCities().AddCitizen(Into, C.Target, World.GetEntities());
			T = World.GetEntities().FindPerson(C.Target);
			if (T->bIncapacitated) { T->bIncapacitated = false; T->DownedTurn = INDEX_NONE; T->BoundReason = FMath::Max(T->BoundReason, 1.0f); }
			Text = FString::Printf(TEXT("「%s」从%s穿过门，回到了「%s」城里%s"), *Name, *From, *World.GetCities().Find(Into)->Name, T->IsStanding() ? TEXT("") : TEXT(""));
		}
		else
		{
			World.PlacePersonAt(C.Target, C.Tile);
			const FHexOffset To = World.GetGrid().ToOffset(C.Tile);
			Text = FString::Printf(TEXT("「%s」从%s穿过门，到了 [%d, %d]"), *Name, *From, To.Col, To.Row);
		}
		World.RefreshKnowledge(TargetCiv);
		World.RefreshKnowledge(Me);
		XWBattle::AdvanceAll(World);
	}
	else if (C.Id == SealId)   // 逐出此界（C-1g）
	{
		FPerson* T = World.GetEntities().FindPerson(C.Target);
		const FString Name = T->Name;
		const int32 From = T->TileIndex;
		const FCivilizationHandle TargetCiv = T->Civilization;
		World.TakePersonOffMap(C.Target);   // 悬空：在地图状态但没有格子
		T = World.GetEntities().FindPerson(C.Target);
		T->MoveGoal = INDEX_NONE;
		T->bStandby = false;
		T->PreachCity = FCityHandle();
		T->PreachTurns = 0;
		World.PersonJobs.Remove(C.Target);
		World.SealedPeople.Add(C.Target, FIntPoint(From, Until));
		World.RefreshKnowledge(TargetCiv);
		XWBattle::AdvanceAll(World);
		Text = FString::Printf(TEXT("「%s」被关进门与门之间，到第 %d 回合之后放出来"), *Name, Until);
	}
	else if (C.Id == SkyEyeId)
	{
		if (FCivilizationKnowledge* K = World.GetKnowledgeSystemMutable().Find(Me)) { K->AddExtraSight(C.Tile, Def->Radius, Until); }
		World.RefreshKnowledge(Me);
		const FHexOffset At = World.GetGrid().ToOffset(C.Tile);
		Text = FString::Printf(TEXT("以 [%d, %d] 为中心、半径 %d 格的地方，到第 %d 回合都看得见（不看视线和高低差）"), At.Col, At.Row, Def->Radius, Until);
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] The Key of the Gate used %s"), *Def->GetFullName());
	return MakeResult(true, TEXT("Ok"), Text);
}

void GetTargetTiles(const FXWWorld& World, FName AbilityId, FName Question, TArray<int32>& OutTiles, bool& bOutAnyTile)
{
	OutTiles.Reset();
	bOutAnyTile = AbilityId == SkyEyeId;
	bool bPeople = AbilityId == MindSightId || AbilityId == GateId || AbilityId == SealId;   // 咫尺天涯第一步点人、逐出此界点人（C-1g）
	bool bCities = AbilityId == MindSightId;
	if (AbilityId == TruthId)   // 有问必答：按问题的目标（C-1e）
	{
		const FTruthQuestionDef* Q = XWTruth::FindQuestion(Question);
		const ETruthTarget Target = Q ? Q->Target : ETruthTarget::None;
		bOutAnyTile = Target == ETruthTarget::Tile;
		bPeople = Target == ETruthTarget::Person;
		bCities = Target == ETruthTarget::Person || Target == ETruthTarget::Civilization;
	}
	if (!bPeople && !bCities) { return; }
	const FPerson* Hero = World.GetEntities().FindPerson(FindProtagonist(World));
	if (!Hero) { return; }
	const FCivilizationHandle Me = Hero->Civilization;
	if (bPeople)
	{
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.IsOnMap() && CanSeePerson(World, Me, P)) { OutTiles.AddUnique(P.TileIndex); }
		});
	}
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (City && City->Civilization != Me && KnowsCiv(World, Me, City->Civilization)) { OutTiles.AddUnique(City->CenterTile); }
	}
	OutTiles.Sort();
}

void GetGateDestinations(const FXWWorld& World, FPersonHandle Who, TArray<int32>& OutTiles)
{
	OutTiles.Reset();
	const FPerson* T = World.GetEntities().FindPerson(Who);
	const FCivilizationHandle Me = HeroCiv(World);
	const FCivilizationKnowledge* K = World.GetKnowledge(Me);
	if (!T || !K) { return; }
	TSet<int32> Candidates = World.ProtagonistVisited;
	const int32 Count = World.GetGrid().GetTileCount();
	for (int32 Tile = 0; Tile < Count; ++Tile) { if (K->IsVisible(Tile)) { Candidates.Add(Tile); } }
	for (int32 Tile : Candidates)
	{
		if (Tile == T->TileIndex) { continue; }
		if (T->Civilization == Me && OwnCityAt(World, Me, Tile).IsSet()) { OutTiles.Add(Tile); continue; }   // 进城
		if (CanLandOn(World, Who, Tile)) { OutTiles.Add(Tile); }
	}
	OutTiles.Sort();
}

float GetRewindCost(const FXWWorld& World)
{
	const FProtagonistAbilityDef* Def = FindAbility(TEXT("Ability.Rewind"));
	if (!Def) { return 0.0f; }
	const int32 Turn = World.GetCurrentTurn();
	int32 Recent = 0;
	for (int32 T : World.ProtagonistRewindTurns) { if (Turn - T < FMath::Max(1, Def->Turns)) { ++Recent; } }
	return Def->Divinity * (float)(1 + Recent);
}

void RecordRewind(FXWWorld& World, float HeldBefore, float Cost)
{
	const FProtagonistAbilityDef* Def = FindAbility(TEXT("Ability.Rewind"));
	const int32 Turn = World.GetCurrentTurn();
	const int32 Window = FMath::Max(1, Def ? Def->Turns : 1);
	World.ProtagonistRewindTurns.RemoveAll([Turn, Window](int32 T) { return Turn - T >= Window; });
	World.ProtagonistRewindTurns.Add(Turn);
	if (FPerson* Hero = World.GetEntities().FindPerson(FindProtagonist(World)))
	{
		Hero->BoundReason = FMath::Max(0.0f, HeldBefore - Cost);
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] The Key of the Gate used the backflow gate: the world returns to the start of turn %d, divinity -%.0f"), Turn, Cost);
}

bool CanGateTarget(const FXWWorld& World, FPersonHandle Who)
{
	const FPerson* T = World.GetEntities().FindPerson(Who);
	const FCivilizationHandle Me = HeroCiv(World);
	if (!T || World.SealedPeople.Contains(Who)) { return false; }
	if (T->IsOnMap()) { return CanSeePerson(World, Me, *T); }
	return T->Civilization == Me && World.GetCities().GetCityOf(Who).IsSet();   // 本国城里的人
}

void TickTurn(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	const FPerson* Hero = World.GetEntities().FindPerson(FindProtagonist(World));
	if (Hero && Hero->IsOnMap()) { World.ProtagonistVisited.Add(Hero->TileIndex); }   // 主角现在这一格（C-1g）

	// 关满的人放出来（逐出此界，C-1g）：原来那一格，被占了放最近的空格（5 圈内），都没有就再关一回合
	TArray<FPersonHandle> Sealed;
	World.SealedPeople.GetKeys(Sealed);
	Sealed.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	for (FPersonHandle H : Sealed)
	{
		const FIntPoint S = World.SealedPeople[H];
		if (!World.GetEntities().FindPerson(H)) { World.SealedPeople.Remove(H); continue; }
		if (Turn <= S.Y) { continue; }
		int32 Land = INDEX_NONE;
		for (int32 Ring = 0; Ring <= 5 && Land == INDEX_NONE; ++Ring)
		{
			TArray<int32> Tiles;
			if (Ring == 0) { Tiles.Add(S.X); } else { World.GetGrid().GetRing(S.X, Ring, Tiles); }
			Tiles.Sort();
			for (int32 T : Tiles) { if (CanLandOn(World, H, T)) { Land = T; break; } }
		}
		if (Land == INDEX_NONE) { World.SealedPeople[H].Y = Turn; continue; }
		World.SealedPeople.Remove(H);
		if (FPerson* Back = World.GetEntities().FindPerson(H); Back && Back->DownedTurn != INDEX_NONE)   // 关着的回合不算进倒下的倒计时
		{
			const FProtagonistAbilityDef* SealDef = FindAbility(SealId);
			const int32 SealedAt = S.Y - FMath::Max(1, SealDef ? SealDef->Turns : 1) + 1;
			Back->DownedTurn += FMath::Max(0, Turn - SealedAt);
		}
		World.PlacePersonAt(H, Land);
		if (const FPerson* P = World.GetEntities().FindPerson(H)) { UE_LOG(LogTemp, Log, TEXT("[XW] %s returned from between the gates (tile %d)"), *P->Name, Land); }
	}
	Hero = World.GetEntities().FindPerson(FindProtagonist(World));
	FCivilizationKnowledge* K = Hero ? World.GetKnowledgeSystemMutable().Find(Hero->Civilization) : nullptr;
	for (auto It = World.ProtagonistIntelUntil.CreateIterator(); It; ++It)
	{
		if (Turn <= It.Value()) { continue; }
		if (K) { K->SetIntelGrant(It.Key(), EIntelLayer::Geography); }   // 到期收回（额外授予只有这一个来源）
		It.RemoveCurrent();
	}
}

float GetNextReturnClamor(const FXWWorld& World)
{
	const FProtagonistAbilityDef* Def = FindAbility(TEXT("Ability.Return"));
	return (Def ? Def->Clamor : 0.0f) * (float)(World.ProtagonistReturns + 1);
}

bool TryReturn(FXWWorld& World, FPersonHandle Handle)
{
	FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || !P->bProtagonist || !P->Civilization.IsSet()) { return false; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(P->Civilization);
	const FCity* CapitalCity = World.GetCities().Find(Capital);
	if (!CapitalCity || CapitalCity->Civilization != P->Civilization) { return false; }

	const float Clamor = GetNextReturnClamor(World);
	World.Effects.RemoveAllOn(Handle);
	if (P->IsOnMap()) { World.TakePersonOffMap(Handle); }
	const FCityHandle Now = World.GetCities().GetCityOf(Handle);
	if (Now != Capital)
	{
		if (Now.IsSet()) { World.GetCities().RemoveCitizen(Now, Handle); }
		World.GetCities().AddCitizen(Capital, Handle, World.GetEntities());
	}
	World.PersonJobs.Remove(Handle);

	P = World.GetEntities().FindPerson(Handle);
	P->bIncapacitated = false;
	P->DownedTurn = INDEX_NONE;
	P->LastEngagedTurn = INDEX_NONE;
	P->MoveGoal = INDEX_NONE;
	P->bStandby = false;
	P->PreachCity = FCityHandle();
	P->PreachTurns = 0;
	P->bPreachPaused = false;
	P->WoundedTroops = 0.0f;
	P->BoundReason = P->GetDivinityCeiling();   // 神性回满（用户 10-10 定乙）

	++World.ProtagonistReturns;
	World.PendingProtagonistClamor += Clamor;
	World.RefreshKnowledge(P->Civilization);

	const FCity* Home = World.GetCities().Find(Capital);
	UE_LOG(LogTemp, Log, TEXT("[XW] Key of the Gate %s returned from behind the gate to %s (time %d, clamor +%.0f)"), *P->Name, Home ? *Home->Name : TEXT("?"), World.ProtagonistReturns, Clamor);
	{
		FChronicleEntry Entry;   // 编年史：门后归来
		Entry.Kind = EChronicleKind::ProtagonistReturned;
		Entry.Person = Handle;
		Entry.Civ = P->Civilization;
		Entry.City = Capital;
		Entry.SubjectName = P->Name;
		Entry.Count = World.ProtagonistReturns;
		Entry.Amount = Clamor;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
	XWBattle::AdvanceAll(World);
	return true;
}

} // namespace XWProtagonist
