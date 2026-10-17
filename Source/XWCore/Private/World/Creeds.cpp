// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Creeds.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"
#include "World/MoveOrders.h"
#include "Core/XWText.h"

const TCHAR* GetCreedDirectionName(ECreedDirection Direction)
{
	switch (Direction)
	{
	case ECreedDirection::Output: return XWText::Ptr(TEXT("Enum.ECreedDirection.Output"));
	case ECreedDirection::City:   return XWText::Ptr(TEXT("Enum.ECreedDirection.City"));
	case ECreedDirection::Faith:  return XWText::Ptr(TEXT("Enum.ECreedDirection.Faith"));
	default:                      return XWText::Ptr(TEXT("Enum.ECreedDirection.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetCreedDirectionName */
const TCHAR* GetCreedDirectionId(ECreedDirection Value)
{
	switch (Value)
	{
	case ECreedDirection::Output: return TEXT("Output");
	case ECreedDirection::City: return TEXT("City");
	case ECreedDirection::Faith: return TEXT("Faith");
	default: return TEXT("?");
	}
}

const TCHAR* GetCreedResultName(ECreedResult Result)
{
	switch (Result)
	{
	case ECreedResult::Ok:             return XWText::Ptr(TEXT("Enum.ECreedResult.Ok"));
	case ECreedResult::NoCivilization: return XWText::Ptr(TEXT("Enum.ECreedResult.NoCivilization"));
	case ECreedResult::NoGod:          return XWText::Ptr(TEXT("Enum.ECreedResult.NoGod"));
	case ECreedResult::UnknownCreed:   return XWText::Ptr(TEXT("Enum.ECreedResult.UnknownCreed"));
	case ECreedResult::WrongGod:       return XWText::Ptr(TEXT("Enum.ECreedResult.WrongGod"));
	case ECreedResult::NoCovenant:     return XWText::Ptr(TEXT("Enum.ECreedResult.NoCovenant"));
	case ECreedResult::NotEnoughFaith: return XWText::Ptr(TEXT("Enum.ECreedResult.NotEnoughFaith"));
	case ECreedResult::RankNotReached: return XWText::Ptr(TEXT("Enum.ECreedResult.RankNotReached"));
	case ECreedResult::AlreadyChosen:  return XWText::Ptr(TEXT("Enum.ECreedResult.AlreadyChosen"));
	default:                           return XWText::Ptr(TEXT("Enum.ECreedResult.Default"));
	}
}

namespace XWCreeds
{

namespace
{
	const TCHAR* File = TEXT("PantheonCreeds.csv");

	/** 认得的效果名（规则在用到它的系统里；加一种效果要同时在这里登记） */
	const TArray<FName>& KnownEffects()
	{
		static const TArray<FName> Names = {
			TEXT("HolySiteFaith"), TEXT("CapitalCulture"), TEXT("WaterTileFood"), TEXT("TradeRouteGold"), TEXT("MineQuarryProduction"),
			TEXT("CityFood"), TEXT("GrowthFoodPercent"), TEXT("CampusScience"), TEXT("CapitalAllYields"),
			TEXT("CitySerenity"), TEXT("CapitalSerenity"), TEXT("CityIdentity"), TEXT("WaterCityHousing"), TEXT("CityHousing"),
			TEXT("BorderCulturePercent"), TEXT("EngagedRecoveryBonus"), TEXT("RepairCostPercent"), TEXT("WallReductionBonus"),
			TEXT("PreachPercent"), TEXT("KeepPercent"), TEXT("PreachKeepPercent"), TEXT("OwnPassiveWeight"), TEXT("WaterCityPassiveWeight"),
			TEXT("PassiveRadiusBonus"), TEXT("OwnGodPassiveChancePercent"), TEXT("MissionTurnsDelta"), TEXT("PreachKeepProgress"),
			// 层 2（ER-6-11g d）
			TEXT("CityCulture"), TEXT("CityProduction"), TEXT("WaterCityFood"), TEXT("PlainsGrasslandProduction"), TEXT("PersonMovement"),
			TEXT("HolySiteSerenity"), TEXT("WaterCitySerenity"), TEXT("BuildingCostPercent"), TEXT("WaterCityPassiveRadius") };
		return Names;
	}

	TArray<FCreedDef>& Storage() { static TArray<FCreedDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = {
			TEXT("Id"), TEXT("Pathway"), TEXT("Layer"), TEXT("Direction"), TEXT("Effect"), TEXT("Value") };

		TArray<FCreedDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FCreedDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Layer")), D.Layer, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Direction"), &GetCreedDirectionId, D.Direction, OutErrors);
			D.Name = XWData::Text(TEXT("PantheonCreeds"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Description = XWData::Text(TEXT("PantheonCreeds"), D.Id.ToString(), TEXT("Description"), &OutErrors);
			// 效果 / 数值：`|` 分隔可写多个（不醒之夜；ER-6-11g d）
			TArray<FString> EffectCells, ValueCells;
			T.Get(Row, T.FindColumn(TEXT("Effect"))).ParseIntoArray(EffectCells, TEXT("|"), true);
			T.Get(Row, T.FindColumn(TEXT("Value"))).ParseIntoArray(ValueCells, TEXT("|"), true);
			if (EffectCells.Num() != ValueCells.Num() && !(EffectCells.Num() == 0 && ValueCells.Num() <= 1))
			{
				OutErrors.Add(T.Where(Row, TEXT("Value")) + TEXT(" count must match Effect (separated by |)"));
				continue;
			}
			for (int32 i = 0; i < EffectCells.Num(); ++i)
			{
				const FString E = EffectCells[i].TrimStartAndEnd();
				const FString V = ValueCells[i].TrimStartAndEnd();
				if (!V.IsNumeric()) { OutErrors.Add(T.Where(Row, TEXT("Value")) + FString::Printf(TEXT(" \"%s\" is not a number"), *V)); break; }
				D.Effects.Add(FName(*E));
				D.Values.Add(FCString::Atof(*V));
			}
			if (OutErrors.Num() != Before) { continue; }

			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" empty or duplicate")); continue; }
			if (D.Layer < 1 || D.Layer > LayerCount) { OutErrors.Add(T.Where(Row, TEXT("Layer")) + TEXT(" must be 1~7")); continue; }
			if (!XWPantheonContent::FindPathway(D.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" is not a pathway in the pathway table")); continue; }
			bool bBadEffect = false;
			for (const FName& E : D.Effects)
			{
				if (!KnownEffects().Contains(E)) { OutErrors.Add(T.Where(Row, TEXT("Effect")) + FString::Printf(TEXT(" unknown effect \"%s\""), *E.ToString())); bBadEffect = true; }
			}
			if (bBadEffect) { continue; }
			Ids.Add(D.Id);
			Names.Add(D.Name);
			Out.Add(D);
		}

		// 每位神的每一层：要么一条都没有（还没写），要么 A、B、C 正好各一条
		TMap<TPair<FName, int32>, TArray<ECreedDirection>> ByLayer;
		for (const FCreedDef& D : Out) { ByLayer.FindOrAdd(TPair<FName, int32>(D.Pathway, D.Layer)).Add(D.Direction); }
		for (const TPair<TPair<FName, int32>, TArray<ECreedDirection>>& P : ByLayer)
		{
			for (int32 Dir = 0; Dir < (int32)ECreedDirection::Num; ++Dir)
			{
				int32 Count = 0;
				for (ECreedDirection X : P.Value) { if ((int32)X == Dir) { ++Count; } }
				if (Count != 1)
				{
					OutErrors.Add(FString::Printf(TEXT("%s %s layer %d direction %s needs exactly one creed, has %d"), File,
						*P.Key.Key.ToString(), P.Key.Value, GetCreedDirectionName((ECreedDirection)Dir), Count));
				}
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("PantheonCreeds"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FCreedDef& D : Storage()) { D.Name = XWData::Text(TEXT("PantheonCreeds"), D.Id.ToString(), TEXT("Name")); D.Description = XWData::Text(TEXT("PantheonCreeds"), D.Id.ToString(), TEXT("Description")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FCreedDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("PantheonCreeds"), Errors);
	}
	return Storage();
}

const FCreedDef* Find(FName IdOrName)
{
	const FString Text = IdOrName.ToString();
	for (const FCreedDef& D : GetAll())
	{
		if (D.Id == IdOrName || D.Name == Text) { return &D; }
	}
	return nullptr;
}

FName GetPathwayOf(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FGod* God = Civ ? World.GetGods().Find(Civ->PrimaryGod) : nullptr;
	return God ? God->Pathway : NAME_None;
}

bool IsLayerUnlocked(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Layer, ECreedResult* OutWhy)
{
	auto Fail = [OutWhy](ECreedResult Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return Fail(ECreedResult::NoCivilization); }
	if (Layer == 1)
	{
		if (!Civ->Progress.HasResearched(TEXT("Extra.Covenant"))) { return Fail(ECreedResult::NoCovenant); }
		if (Civ->GetTreasury(EYieldType::Faith) < FirstLayerFaith) { return Fail(ECreedResult::NotEnoughFaith); }   // 看余额，不扣
		return true;
	}

	// 层 2~7：本文明曾经有人到了初阶 … 准神（`PeakRank` 不掉；现在有人到了也算，兜开局就带序列的人）
	const ESequenceRank Need = (ESequenceRank)FMath::Clamp(Layer - 1, 1, (int32)ESequenceRank::QuasiGod);
	if (Civ->PeakRank >= Need) { return true; }
	for (FPersonHandle H : Civ->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->Rank >= Need) { return true; }
	}
	return Fail(ECreedResult::RankNotReached);
}

const FCreedDef* GetChosen(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Layer)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || Layer < 1 || Layer > LayerCount || Civ->Creeds[Layer - 1].IsNone()) { return nullptr; }
	return Find(Civ->Creeds[Layer - 1]);
}

ECreedResult CanChoose(const FXWWorld& World, FCivilizationHandle CivHandle, FName CreedId)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return ECreedResult::NoCivilization; }
	const FName Pathway = GetPathwayOf(World, CivHandle);
	if (Pathway.IsNone()) { return ECreedResult::NoGod; }
	const FCreedDef* Def = Find(CreedId);
	if (!Def) { return ECreedResult::UnknownCreed; }
	if (Def->Pathway != Pathway) { return ECreedResult::WrongGod; }
	if (!Civ->Creeds[Def->Layer - 1].IsNone()) { return ECreedResult::AlreadyChosen; }
	ECreedResult Why = ECreedResult::Ok;
	if (!IsLayerUnlocked(World, CivHandle, Def->Layer, &Why)) { return Why; }
	return ECreedResult::Ok;
}

ECreedResult Choose(FXWWorld& World, FCivilizationHandle CivHandle, FName CreedId)
{
	const ECreedResult Result = CanChoose(World, CivHandle, CreedId);
	if (Result != ECreedResult::Ok) { return Result; }
	const FCreedDef* Def = Find(CreedId);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	Civ->Creeds[Def->Layer - 1] = Def->Id;
	UE_LOG(LogTemp, Log, TEXT("[XW] %s chose creed %s (layer %d, %s)"), *Civ->Name, *Def->Name, Def->Layer, GetCreedDirectionId(Def->Direction));
	return Result;
}

float GetEffect(const FEntityRegistry& Entities, FCivilizationHandle CivHandle, FName Effect)
{
	const FCivilization* Civ = Entities.FindCivilization(CivHandle);
	if (!Civ) { return 0.0f; }
	float Sum = 0.0f;
	for (const FName& Id : Civ->Creeds)
	{
		if (Id.IsNone()) { continue; }
		const FCreedDef* Def = Find(Id);
		if (!Def) { continue; }
		for (int32 i = 0; i < Def->Effects.Num(); ++i)
		{
			if (Def->Effects[i] == Effect) { Sum += Def->Values[i]; }
		}
	}
	return Sum;
}

namespace
{
	TArray<FEffectSource>& CreedEffectSources() { static TArray<FEffectSource> List; return List; }
}

void AddEffectSource(FEffectSource Source)
{
	if (Source) { CreedEffectSources().Add(Source); }
}

float GetEffect(const FXWWorld& World, FCivilizationHandle CivHandle, FName Effect)
{
	float Extra = 0.0f;   // 神令（E-3a）由神令登记（解耦 J8）
	for (FEffectSource Source : CreedEffectSources()) { Extra += Source(World, CivHandle, Effect); }
	return GetEffect(World.GetEntities(), CivHandle, Effect) + Extra;
}

bool IsKnownEffect(FName Effect)
{
	return KnownEffects().Contains(Effect);
}

} // namespace XWCreeds

// 登记给移动（解耦 J7）：规划路线时的整回合移动力，移动不回头调信条
namespace
{
	float CreedMovementBonus(const FXWWorld& World, FCivilizationHandle Civ)
	{
		return XWCreeds::GetEffect(World, Civ, TEXT("PersonMovement"));
	}

	FXWMovementBonusRegistrar GCreedMovementBonus(&CreedMovementBonus);
}
