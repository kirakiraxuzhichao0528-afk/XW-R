// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Creeds.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetCreedDirectionName(ECreedDirection Direction)
{
	switch (Direction)
	{
	case ECreedDirection::Output: return TEXT("产出");
	case ECreedDirection::City:   return TEXT("城市");
	case ECreedDirection::Faith:  return TEXT("信仰");
	default:                      return TEXT("未知");
	}
}

const TCHAR* GetCreedResultName(ECreedResult Result)
{
	switch (Result)
	{
	case ECreedResult::Ok:             return TEXT("选定");
	case ECreedResult::NoCivilization: return TEXT("没有这个文明");
	case ECreedResult::NoGod:          return TEXT("文明没有主神");
	case ECreedResult::UnknownCreed:   return TEXT("没有这条信条");
	case ECreedResult::WrongGod:       return TEXT("不是本文明那位神的树");
	case ECreedResult::NoCovenant:     return TEXT("还没点亮契约神谕");
	case ECreedResult::NotEnoughFaith: return TEXT("国库信仰不到 20");
	case ECreedResult::RankNotReached: return TEXT("本文明还没有人到这一层要的序列");
	case ECreedResult::AlreadyChosen:  return TEXT("这一层已经选过（选定不能换）");
	default:                           return TEXT("未知原因");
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
			TEXT("CitySerenity"), TEXT("CapitalSerenity"), TEXT("CityLoyalty"), TEXT("WaterCityHousing"), TEXT("CityHousing"),
			TEXT("BorderCulturePercent"), TEXT("EngagedRecoveryBonus"), TEXT("RepairCostPercent"), TEXT("WallReductionBonus"),
			TEXT("PreachPercent"), TEXT("KeepPercent"), TEXT("PreachKeepPercent"), TEXT("OwnPassiveWeight"), TEXT("WaterCityPassiveWeight"),
			TEXT("PassiveRadiusBonus"), TEXT("OwnGodPassiveChancePercent"), TEXT("MissionTurnsDelta"), TEXT("PreachKeepProgress") };
		return Names;
	}

	TArray<FCreedDef>& Storage() { static TArray<FCreedDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = {
			TEXT("Id"), TEXT("Pathway"), TEXT("Layer"), TEXT("Direction"), TEXT("Name"), TEXT("Description"), TEXT("Effect"), TEXT("Value") };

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
			XWData::ParseEnumCell(T, Row, TEXT("Direction"), &GetCreedDirectionName, D.Direction, OutErrors);
			D.Name = T.Get(Row, T.FindColumn(TEXT("Name")));
			D.Description = T.Get(Row, T.FindColumn(TEXT("Description")));
			D.Effect = XWData::ParseIdCell(T, Row, TEXT("Effect"));
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Value")), D.Value, OutErrors);
			if (OutErrors.Num() != Before) { continue; }

			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 没填或重复")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" 没填或重复")); continue; }
			if (D.Layer < 1 || D.Layer > LayerCount) { OutErrors.Add(T.Where(Row, TEXT("Layer")) + TEXT(" 要在 1~7")); continue; }
			if (!XWPantheonContent::FindPathway(D.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" 不是途径表里的途径")); continue; }
			if (!D.Effect.IsNone() && !KnownEffects().Contains(D.Effect)) { OutErrors.Add(T.Where(Row, TEXT("Effect")) + TEXT(" 不认识这个效果名")); continue; }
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
					OutErrors.Add(FString::Printf(TEXT("%s「%s」层 %d 的「%s」方向要正好一条，现在 %d 条"), File,
						*P.Key.Key.ToString(), P.Key.Value, GetCreedDirectionName((ECreedDirection)Dir), Count));
				}
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("PantheonCreeds"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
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

	// 层 2~7：本文明现在有人到了初阶 … 准神（「曾经到过就一直算」等晋升线再记）
	const ESequenceRank Need = (ESequenceRank)FMath::Clamp(Layer - 1, 1, (int32)ESequenceRank::QuasiGod);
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
	UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」选定信条「%s」（层 %d · %s）"), *Civ->Name, *Def->Name, Def->Layer, GetCreedDirectionName(Def->Direction));
	return Result;
}

float GetEffect(const FXWWorld& World, FCivilizationHandle CivHandle, FName Effect)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return 0.0f; }
	float Sum = 0.0f;
	for (const FName& Id : Civ->Creeds)
	{
		if (Id.IsNone()) { continue; }
		const FCreedDef* Def = Find(Id);
		if (Def && Def->Effect == Effect) { Sum += Def->Value; }
	}
	return Sum;
}

} // namespace XWCreeds
