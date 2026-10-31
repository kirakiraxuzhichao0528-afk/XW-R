// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Authority.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "World/Bonds.h"
#include "World/Church.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetEnergyKindId(EEnergyKind Kind)
{
	switch (Kind)
	{
	case EEnergyKind::Admin:     return TEXT("Admin");
	case EEnergyKind::Diplomacy: return TEXT("Diplomacy");
	case EEnergyKind::Military:  return TEXT("Military");
	case EEnergyKind::Divine:    return TEXT("Divine");
	default:                     return TEXT("?");
	}
}

const TCHAR* GetEnergyKindName(EEnergyKind Kind)
{
	return XWText::Ptr(*FString::Printf(TEXT("Enum.EEnergyKind.%s"), GetEnergyKindId(Kind)));
}

namespace XWAuthority
{
namespace
{
	const FAuthorityParams& Params() { return XWParams::Get<FAuthorityParams>(); }

	// --- 表 -------------------------------------------------------------------

	/** 一类精力看什么（`EnergyKinds.csv`）：一项四维或持有的神性；主导功能是哪几个 */
	struct FEnergyKindDef
	{
		bool bDivinity = false;
		EAttribute Attribute = EAttribute::Intelligence;
		TArray<ECognitiveFunction> Functions;
	};

	/** 一条指令花哪一类、几点（`EnergyCosts.csv`） */
	struct FEnergyCostDef
	{
		EEnergyKind Kind = EEnergyKind::Admin;
		int32 Amount = 0;
	};

	TArray<FEnergyKindDef>& KindStorage() { static TArray<FEnergyKindDef> List; return List; }
	TMap<ECommandVerb, FEnergyCostDef>& CostStorage() { static TMap<ECommandVerb, FEnergyCostDef> Map; return Map; }
	/** 下敕令（`IssueEdict`）按敕令 Id 记（`EnergyCosts.csv` 的 Edict 列，第一版落地 L3b） */
	TMap<FName, FEnergyCostDef>& EdictCostStorage() { static TMap<FName, FEnergyCostDef> Map; return Map; }
	bool& KindsLoaded() { static bool b = false; return b; }
	bool& CostsLoaded() { static bool b = false; return b; }

	void LoadKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Reads"), TEXT("Functions") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("EnergyKinds.csv"), Required, T, OutErrors);
		TArray<FEnergyKindDef> Out;
		Out.SetNum((int32)EEnergyKind::Num);
		TArray<bool> Seen;
		Seen.Init(false, (int32)EEnergyKind::Num);
		TSet<ECognitiveFunction> Used;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			EEnergyKind Kind = EEnergyKind::Num;
			if (!XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetEnergyKindId, Kind, OutErrors)) { continue; }
			if (Seen[(int32)Kind]) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" duplicate")); continue; }
			Seen[(int32)Kind] = true;
			FEnergyKindDef& D = Out[(int32)Kind];
			const FString Reads = T.Get(Row, T.FindColumn(TEXT("Reads"))).TrimStartAndEnd();
			D.bDivinity = Reads == TEXT("Divinity");
			if (!D.bDivinity) { XWData::ParseEnumCell(T, Row, TEXT("Reads"), &GetAttributeId, D.Attribute, OutErrors); }
			XWData::ParseEnumList(T, Row, TEXT("Functions"), &GetCognitiveFunctionId, D.Functions, OutErrors);
			for (ECognitiveFunction F : D.Functions)
			{
				if (Used.Contains(F)) { OutErrors.Add(T.Where(Row, TEXT("Functions")) + TEXT(" function already used by another kind: ") + GetCognitiveFunctionId(F)); }
				Used.Add(F);
			}
		}
		for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K)
		{
			if (!Seen[K]) { OutErrors.Add(FString::Printf(TEXT("EnergyKinds.csv: missing kind %s"), GetEnergyKindId((EEnergyKind)K))); }
		}
		KindStorage() = MoveTemp(Out);
		KindsLoaded() = true;
	}

	void LoadCosts(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Verb"), TEXT("Edict"), TEXT("Kind"), TEXT("Amount") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("EnergyCosts.csv"), Required, T, OutErrors);
		TMap<ECommandVerb, FEnergyCostDef> Out;
		TMap<FName, FEnergyCostDef> OutEdicts;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			ECommandVerb Verb = ECommandVerb::Num;
			FEnergyCostDef D;
			XWData::ParseEnumCell(T, Row, TEXT("Verb"), &GetCommandVerbId, Verb, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetEnergyKindId, D.Kind, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Amount")), D.Amount, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (D.Amount <= 0) { OutErrors.Add(T.Where(Row, TEXT("Amount")) + TEXT(" must be positive")); continue; }
			const FName Edict = XWData::ParseIdCell(T, Row, TEXT("Edict"));
			if (Verb == ECommandVerb::IssueEdict)   // 下敕令：按敕令一行（敕令 Id 的校验在敕令那边，精力不回头调敕令）
			{
				if (Edict.IsNone() || OutEdicts.Contains(Edict)) { OutErrors.Add(T.Where(Row, TEXT("Edict")) + TEXT(" empty or duplicate for IssueEdict")); continue; }
				OutEdicts.Add(Edict, D);
				continue;
			}
			if (!Edict.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Edict")) + TEXT(" only for IssueEdict")); continue; }
			if (Out.Contains(Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" duplicate")); continue; }
			Out.Add(Verb, D);
		}
		CostStorage() = MoveTemp(Out);
		EdictCostStorage() = MoveTemp(OutEdicts);
		CostsLoaded() = true;
	}

	FXWDataTableRegistrar GKindTable(TEXT("EnergyKinds"), [](TArray<FString>& OutErrors) { LoadKinds(OutErrors); });
	FXWDataTableRegistrar GCostTable(TEXT("EnergyCosts"), [](TArray<FString>& OutErrors) { LoadCosts(OutErrors); });

	const TArray<FEnergyKindDef>& Kinds()
	{
		if (!KindsLoaded()) { TArray<FString> Errors; LoadKinds(Errors); XWData::LogErrors(TEXT("EnergyKinds"), Errors); }
		return KindStorage();
	}

	const TMap<ECommandVerb, FEnergyCostDef>& Costs()
	{
		if (!CostsLoaded()) { TArray<FString> Errors; LoadCosts(Errors); XWData::LogErrors(TEXT("EnergyCosts"), Errors); }
		return CostStorage();
	}

	// --- 精力 -----------------------------------------------------------------

	/** 四维（神事看神性）给的加成 */
	int32 AbilityBonus(const FPerson& P, const FEnergyKindDef& D)
	{
		const FAuthorityParams& Pa = Params();
		if (D.bDivinity)
		{
			const float Ceiling = P.GetDivinityCeiling();
			if (Ceiling <= 0.0f) { return 0; }
			const float Ratio = P.GetHeldDivinity() / Ceiling;
			return Ratio >= 1.0f ? FMath::Min(2, Pa.AttributeBonusMax) : (Ratio >= Pa.DivinityHalf ? FMath::Min(1, Pa.AttributeBonusMax) : 0);
		}
		if (Pa.AttributeStep <= 0.0f) { return 0; }
		return FMath::Clamp(FMath::FloorToInt(P.GetEffectiveAttribute(D.Attribute) / Pa.AttributeStep), 0, Pa.AttributeBonusMax);
	}

	/** 透支一笔：劳累、折寿 */
	void Overdraw(FXWWorld& World, int32 Points)
	{
		if (Points <= 0) { return; }
		FPerson* P = World.GetEntities().FindPerson(World.GetProtagonist());
		if (!P) { return; }
		const FAuthorityParams& Pa = Params();
		P->Strain = FMath::Clamp(P->Strain + Points * Pa.StrainPerOverdraft, 0.0f, 100.0f);
		P->LifespanLost += Points * Pa.LifePerOverdraft;
		World.Authority.bOverdrewThisTurn = true;
	}

	/** 从句柄和回合推一个 [0, 1) 的数：不动世界的随机流（同 `XWAging`） */
	float HashUnit(FPersonHandle Handle, int32 Salt)
	{
		const uint32 H = HashCombine(GetTypeHash(Handle), ::GetTypeHash(Salt * 2654435761u + 0x7F4A7C15u));
		return (H % 1000000u) / 1000000.0f;
	}

	// --- 指令的关卡 -----------------------------------------------------------

	bool GateCheck(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		EEnergyKind Kind;
		int32 Amount = 0;
		const FPersonHandle Payer = GetPayer(World, C);
		if (!Payer.IsSet() || !GetCost(World, C, Kind, Amount)) { return true; }
		const int32 Left = GetLeftOf(World, Payer, Kind);
		if (Left - Amount >= 0) { return true; }
		const FText KindName = FText::FromString(GetEnergyKindName(Kind));
		if (Payer != World.GetProtagonist())   // 别国的王不透支（L8c5）
		{
			OutFail.Code = TEXT("NoEnergy");
			OutFail.Text = XWText::Fmt(TEXT("Command.NoEnergy"), TEXT("Kind"), KindName, TEXT("Left"), XWText::Int(Left), TEXT("Need"), XWText::Int(Amount));
			return false;
		}
		if (Left - Amount < -Params().OverdraftMax)
		{
			OutFail.Code = TEXT("OverdraftLimit");
			OutFail.Text = XWText::Fmt(TEXT("Command.OverdraftLimit"), TEXT("Kind"), KindName, TEXT("Max"), XWText::Int(Params().OverdraftMax));
			return false;
		}
		if (!World.Authority.bAllowOverdraft)
		{
			OutFail.Code = TEXT("NoEnergy");
			OutFail.Text = XWText::Fmt(TEXT("Command.NoEnergy"), TEXT("Kind"), KindName, TEXT("Left"), XWText::Int(Left), TEXT("Need"), XWText::Int(Amount));
			return false;
		}
		return true;
	}

	void GatePaid(FXWWorld& World, const FXWCommand& C)
	{
		EEnergyKind Kind;
		int32 Amount = 0;
		const FPersonHandle Payer = GetPayer(World, C);
		if (!Payer.IsSet() || !GetCost(World, C, Kind, Amount)) { return; }
		if (Payer != World.GetProtagonist())
		{
			TArray<int32>& Row = World.Authority.KingSpent.FindOrAdd(Payer);
			Row.SetNum((int32)EEnergyKind::Num);
			Row[(int32)Kind] += Amount;
			return;
		}
		const int32 Before = GetLeft(World, Kind);
		World.Authority.Spent[(int32)Kind] += Amount;
		Overdraw(World, Amount - FMath::Max(0, Before));
	}

	FXWCommandGateRegistrar GGate(&GateCheck, &GatePaid);

	// --- 名分 -----------------------------------------------------------------

	bool HasLegitimacy(const FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(King), FNetNode::Of(Civ));
		return Tie && Tie->Values.ContainsByPredicate([](const FRelationValue& V) { return V.Kind == TEXT("Legitimacy"); });
	}

	/** 即位的名分：之前没人坐过 = 开国；上一位王是近亲 = 血亲继位；不然是别人继位 */
	float SuccessionLegitimacy(const FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		const FAuthorityParams& Pa = Params();
		TArray<FNetNode> Before;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), TEXT("Legitimacy"), Before);
		FPersonHandle Last;
		int32 LastTurn = -1;
		for (const FNetNode& N : Before)
		{
			const FPersonHandle H = N.AsPerson();
			if (!H.IsSet() || H == King) { continue; }
			const FRelationTie* Tie = XWNetwork::FindTie(World, N, FNetNode::Of(Civ));
			if (Tie && (Tie->LastTurn > LastTurn || (Tie->LastTurn == LastTurn && H < Last))) { Last = H; LastTurn = Tie->LastTurn; }
		}
		if (!Last.IsSet()) { return Pa.LegitimacyFounding; }
		return XWKin::IsCloseKin(World, Last, King) ? Pa.LegitimacyKin : Pa.LegitimacyOther;
	}

	void EnsureLegitimacy(FXWWorld& World, FPersonHandle King, FCivilizationHandle Civ)
	{
		if (!King.IsSet() || !Civ.IsSet() || HasLegitimacy(World, King, Civ)) { return; }
		XWNetwork::SetValue(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ), SuccessionLegitimacy(World, King, Civ), TEXT("Succession"));
	}

	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Chronicle) { return; }
		const FAuthorityParams& Pa = Params();
		switch ((EChronicleKind)Event.ChronicleKind)
		{
		case EChronicleKind::KingChanged: EnsureLegitimacy(World, Event.Person, Event.Civ); break;   // 即位（律令时开国者当王，名分接着他当领头人时的）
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

	// --- 传颂 -----------------------------------------------------------------

	/** AI 的王：名分不够就传颂自己（同攻下的城 AI 自己挑怀柔镇压，直接按规则办；AI 的王不花精力） */
	void AIAcclaim(FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			if (World.IsPlayerControlled(Civ)) { continue; }
			const FPersonHandle King = World.GetRulerOf(Civ);
			if (!King.IsSet() || GetLegitimacy(World, Civ) >= Params().AcclaimAILegitimacyBelow || !CanAcclaim(World, Civ, King)) { continue; }
			Acclaim(World, Civ, King);
		}
	}
}

// --- 精力 ---------------------------------------------------------------------

namespace { TArray<FEnergyKindLookup>& EnergyKindLookups() { static TArray<FEnergyKindLookup> List; return List; } }

void AddEnergyKindLookup(FEnergyKindLookup Lookup) { EnergyKindLookups().Add(Lookup); }

namespace { TArray<FEnergyCostLookup>& EnergyCostLookups() { static TArray<FEnergyCostLookup> List; return List; } }

void AddEnergyCostLookup(FEnergyCostLookup Lookup) { EnergyCostLookups().Add(Lookup); }

FPersonHandle GetPayer(const FXWWorld& World, const FXWCommand& C)
{
	if (C.bRescripted || !C.Issuer.IsSet()) { return FPersonHandle(); }   // 准了奏章的提议：精力算在批那一本上（L3c）
	if (C.Issuer == World.GetProtagonist()) { return C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario ? C.Issuer : FPersonHandle(); }
	if (C.Source != ECommandSource::Rule && C.Source != ECommandSource::Model) { return FPersonHandle(); }   // 开发命令不花
	const FPerson* P = World.GetEntities().FindPerson(C.Issuer);
	return P && P->Civilization.IsSet() && World.GetRulerOf(P->Civilization) == C.Issuer ? C.Issuer : FPersonHandle();   // 别国的王（L8c5）
}

int32 GetMax(const FXWWorld& World, EEnergyKind Kind)
{
	return GetMaxOf(World, World.GetProtagonist(), Kind);
}

int32 GetMaxOf(const FXWWorld& World, FPersonHandle King, EEnergyKind Kind)
{
	const FPerson* P = World.GetEntities().FindPerson(King);
	if (!P || Kind >= EEnergyKind::Num) { return 0; }
	const FAuthorityParams& Pa = Params();
	const TArray<FEnergyKindDef>& Defs = Kinds();
	int32 Max = GetSequenceEnergy(P->Rank);
	if (Defs.IsValidIndex((int32)Kind))
	{
		const FEnergyKindDef& D = Defs[(int32)Kind];
		Max += AbilityBonus(*P, D);
		const FPersonalityTypeDef* Type = XWPersonality::FindType(P->Personality.Type);
		if (Type && D.Functions.Contains(Type->Stack[0])) { Max += Pa.DominantBonus; }   // 主导功能
	}
	if (GetStrainTier(*P) >= 1) { Max -= 1; }   // 疲惫
	return FMath::Max(0, Max);
}

int32 GetLeft(const FXWWorld& World, EEnergyKind Kind)
{
	if (Kind >= EEnergyKind::Num) { return 0; }
	return GetMax(World, Kind) - World.Authority.Spent[(int32)Kind];
}

int32 GetLeftOf(const FXWWorld& World, FPersonHandle King, EEnergyKind Kind)
{
	if (Kind >= EEnergyKind::Num) { return 0; }
	if (King == World.GetProtagonist()) { return GetLeft(World, Kind); }
	const TArray<int32>* Row = World.Authority.KingSpent.Find(King);
	return GetMaxOf(World, King, Kind) - (Row && Row->IsValidIndex((int32)Kind) ? (*Row)[(int32)Kind] : 0);
}

bool GetCost(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount)
{
	for (FEnergyCostLookup Lookup : EnergyCostLookups()) { if (Lookup && Lookup(World, Command, OutKind, OutAmount)) { return true; } }   // 犹格·索托斯的能力（L5f，能力表登记）
	const FEnergyCostDef* D = Command.Verb == ECommandVerb::IssueEdict ? (Costs(), EdictCostStorage().Find(Command.Id)) : Costs().Find(Command.Verb);
	if (!D) { return false; }
	if (Command.Verb == ECommandVerb::Gift && Command.Id.IsNone()) { return false; }   // 送礼只有王从国库拿（Id 填奇珍）才花；送自己身上带的不花
	if (Command.Verb == ECommandVerb::Rescript && Command.Id == TEXT("Hold")) { return false; }   // 留中不花（不批就是留中）
	OutKind = D->Kind;
	for (FEnergyKindLookup Lookup : EnergyKindLookups()) { EEnergyKind K; if (Lookup && Lookup(World, Command, K)) { OutKind = K; break; } }   // 读批一本：类看事由（L3c，奏章登记）
	OutAmount = D->Amount;
	return true;
}

int32 GetStrainTier(const FPerson& Person)
{
	const FAuthorityParams& Pa = Params();
	if (Person.Strain >= Pa.DeadlyStrain) { return 3; }
	if (Person.Strain >= Pa.SickStrain) { return 2; }
	if (Person.Strain >= Pa.TiredStrain) { return 1; }
	return 0;
}

void SetAllowOverdraft(FXWWorld& World, bool bAllow)
{
	World.Authority.bAllowOverdraft = bAllow;
}

namespace
{
	TMap<FCivilizationHandle, FEnergyDiag>& EnergyDiags() { static TMap<FCivilizationHandle, FEnergyDiag> M; return M; }

	/** 回合末清零之前记下各国的王这回合用了多少（诊断） */
	void NoteEnergyUse(const FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FPersonHandle King = World.IsPlayerControlled(Civ) ? World.GetProtagonist() : World.GetRulerOf(Civ);
			if (!King.IsSet()) { continue; }
			FEnergyDiag& D = EnergyDiags().FindOrAdd(Civ);
			++D.Turns;
			const TArray<int32>* Row = King == World.GetProtagonist() ? nullptr : World.Authority.KingSpent.Find(King);
			for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K)
			{
				const int32 Used = King == World.GetProtagonist() ? World.Authority.Spent[K] : (Row && Row->IsValidIndex(K) ? (*Row)[K] : 0);
				D.Spent[K] += Used;
				if (Used > 0 && Used >= GetMaxOf(World, King, (EEnergyKind)K)) { ++D.Full[K]; }
			}
		}
	}
}

FEnergyDiag TakeEnergyDiag(FCivilizationHandle Civ)
{
	FEnergyDiag D;
	if (FEnergyDiag* Found = EnergyDiags().Find(Civ)) { D = *Found; *Found = FEnergyDiag(); }
	return D;
}

void TickTurn(FXWWorld& World)
{
	const FAuthorityParams& Pa = Params();
	const FPersonHandle Hero = World.GetProtagonist();
	if (FPerson* P = World.GetEntities().FindPerson(Hero))
	{
		if (!World.Authority.bOverdrewThisTurn) { P->Strain = FMath::Max(0.0f, P->Strain - Pa.StrainRecover); }
		const int32 Tier = GetStrainTier(*P);
		if (Tier >= 2) { P->LifespanLost += Pa.SickLifePerTurn; }   // 病
		if (Tier >= 3 && HashUnit(Hero, World.GetCurrentTurn()) < Pa.OverworkDeathChance)
		{
			UE_LOG(LogTemp, Display, TEXT("[XW] %s died of overwork (strain %.0f)"), *P->Name, P->Strain);
			World.KillPerson(Hero, FPersonHandle(), TEXT("Overwork"));   // 累死：灭亡结局
		}
	}
	NoteEnergyUse(World);   // 诊断：清零之前记一笔
	for (int32& S : World.Authority.Spent) { S = 0; }
	World.Authority.KingSpent.Reset();
	World.Authority.bOverdrewThisTurn = false;

	// 名分：领头人、王还没记过的补初值（律令前的领头人按开国算）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs) { EnsureLegitimacy(World, World.GetRulerOf(Civ), Civ); }

	// 传颂点数入账（L3a-3）
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const float Amount = City ? GetCityAcclaim(World, CityHandle) : 0.0f;
		if (Amount > 0.0f) { World.Authority.Acclaim.FindOrAdd(City->Civilization) += Amount; }
	}
	AIAcclaim(World);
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
	if (const FPersonHandle Head = XWChurch::GetSectHead(World, XWChurch::GetSect(World, Who)); Head.IsSet() && Head != Who && Head != King)   // 教会（L8c6-9）
	{
		const FKingRegard HR = GetRegard(World, Head, King);
		const bool bTrustsHead = XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(Head)) > XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(King));
		W.Church = Pa.WillChurch * (HR.Grace - HR.Hate) * (bTrustsHead ? 2.0f : 1.0f);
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
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet()) { return 0.0f; }
	return HasLegitimacy(World, King, Civ) ? XWNetwork::Get(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ)) : SuccessionLegitimacy(World, King, Civ);
}

void AddLegitimacy(FXWWorld& World, FCivilizationHandle Civ, float Amount, FName Reason)
{
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!King.IsSet() || Amount == 0.0f) { return; }
	EnsureLegitimacy(World, King, Civ);
	XWNetwork::Add(World, FNetNode::Of(King), TEXT("Legitimacy"), FNetNode::Of(Civ), Amount, Reason);
}

void TickYear(FXWWorld& World)
{
	const FAuthorityParams& Pa = Params();
	if (Pa.LegitimacyYearStep <= 0.0f) { return; }
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!King.IsSet()) { continue; }
		const float Off = GetLegitimacy(World, Civ) - 50.0f;
		if (FMath::IsNearlyZero(Off)) { continue; }
		const FName Kind = Off > 0.0f ? FName(TEXT("Respect")) : FName(TEXT("Contempt"));   // 名分高被敬重，低被看不起
		const float Amount = FMath::Abs(Off) / Pa.LegitimacyYearStep;
		TArray<FPersonHandle> People;
		CivPeople(World, Civ, King, People);
		for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), Kind, FNetNode::Of(King), Amount, TEXT("Legitimacy")); }
	}
}

// --- 传颂 ---------------------------------------------------------------------

float GetAcclaim(const FXWWorld& World, FCivilizationHandle Civ)
{
	const float* A = World.Authority.Acclaim.Find(Civ);
	return A ? *A : 0.0f;
}

float GetCityAcclaim(const FXWWorld& World, FCityHandle City)
{
	return FMath::Max(0.0f, XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("Acclaim"), 0.0f));
}

bool CanAcclaim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target, FString* OutWhy)
{
	const FPerson* P = World.GetEntities().FindPerson(Target);
	if (!P || P->IsMonster() || P->Civilization != Civ)
	{
		if (OutWhy) { *OutWhy = XWText::Str(TEXT("Command.AcclaimNotOurs")); }
		return false;
	}
	if (GetAcclaim(World, Civ) < Params().AcclaimCost)
	{
		if (OutWhy) { *OutWhy = XWText::Fmt(TEXT("Command.AcclaimNotEnough"), TEXT("Have"), XWText::Int(FMath::FloorToInt(GetAcclaim(World, Civ))), TEXT("Need"), XWText::Int(FMath::CeilToInt(Params().AcclaimCost))); }
		return false;
	}
	return true;
}

bool Acclaim(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target)
{
	if (!CanAcclaim(World, Civ, Target)) { return false; }
	const FAuthorityParams& Pa = Params();
	World.Authority.Acclaim.FindOrAdd(Civ) -= Pa.AcclaimCost;
	if (Target == World.GetRulerOf(Civ))
	{
		AddLegitimacy(World, Civ, Pa.AcclaimLegitimacy, TEXT("Acclaim"));   // 传颂王的事迹
		return true;
	}
	TArray<FPersonHandle> People;
	CivPeople(World, Civ, Target, People);
	for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(Target), Pa.AcclaimRespect, TEXT("Acclaim")); }   // 声望 = 大家对他的尊敬
	return true;
}

} // namespace XWAuthority
