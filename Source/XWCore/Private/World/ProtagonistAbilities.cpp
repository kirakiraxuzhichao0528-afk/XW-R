// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProtagonistAbilities.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/BattleZones.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

const TCHAR* GetAbilityDomainName(EAbilityDomain Domain)
{
	switch (Domain)
	{
	case EAbilityDomain::Know: return TEXT("知");
	case EAbilityDomain::Time: return TEXT("时");
	case EAbilityDomain::Gate: return TEXT("门");
	default:                   return TEXT("未知");
	}
}

const TCHAR* GetAbilityKindName(EAbilityKind Kind)
{
	switch (Kind)
	{
	case EAbilityKind::Active:  return TEXT("主动");
	case EAbilityKind::Passive: return TEXT("被动");
	case EAbilityKind::OnDeath: return TEXT("死亡时");
	default:                    return TEXT("未知");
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Domain"), TEXT("Name"), TEXT("Kind"), TEXT("Cooldown"), TEXT("Divinity"), TEXT("Clamor"), TEXT("Step"), TEXT("Text") };
		TArray<FProtagonistAbilityDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FProtagonistAbilityDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			XWData::ParseEnumCell(T, Row, TEXT("Domain"), &GetAbilityDomainName, D.Domain, OutErrors);
			D.Name = T.Get(Row, T.FindColumn(TEXT("Name")));
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetAbilityKindName, D.Kind, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Cooldown")), D.Cooldown, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Divinity")), D.Divinity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Clamor")), D.Clamor, OutErrors);
			D.Step = T.Get(Row, T.FindColumn(TEXT("Step")));
			D.Text = T.Get(Row, T.FindColumn(TEXT("Text")));
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" 缺 Id 或 Name")); continue; }
			if (Out.ContainsByPredicate([&D](const FProtagonistAbilityDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 重复")); continue; }
			if (D.Cooldown < 0 || D.Divinity < 0.0f || D.Clamor < 0.0f) { OutErrors.Add(T.Where(Row) + TEXT(" 冷却 / 神性 / 响动不能是负数")); continue; }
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
	World.ProtagonistCooldowns.Add(AbilityId, World.GetCurrentTurn() + Def->Cooldown);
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
	UE_LOG(LogTemp, Log, TEXT("[XW] 门之钥「%s」从门后归来，回到「%s」（第 %d 次，响动 +%.0f）"), *P->Name, Home ? *Home->Name : TEXT("?"), World.ProtagonistReturns, Clamor);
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
