// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/HomeTerrain.h"

#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Movement/MovementRules.h"
#include "World/Modifiers.h"
#include "World/XWWorld.h"

// 各神的地形特色（2.0 落地 B2-10 ~ B2-13）。规则总表在头文件。

namespace
{
	const FName SourceKind(TEXT("HomeTerrain"));
	const FPathwayHomeParams& Params() { return XWParams::Get<FPathwayHomeParams>(); }

	/** 这格属于哪个文明（领土）；无主返回无效句柄 */
	FCivilizationHandle OwnerCivOf(const FXWWorld& World, int32 Tile)
	{
		const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
		return City ? City->Civilization : FCivilizationHandle();
	}

	/** 移动参数里「本国领土」的判断（`FMovementCostParams::IsOwnTile`） */
	bool IsOwnTile(const void* WorldPtr, FCivilizationHandle Civ, int32 Tile)
	{
		const FXWWorld* World = static_cast<const FXWWorld*>(WorldPtr);
		return World && Civ.IsSet() && World->GetGrid().IsValidIndex(Tile) && OwnerCivOf(*World, Tile) == Civ;
	}

	template <typename TEnum>
	uint32 MaskOf(const TArray<TEnum>& List)
	{
		uint32 Mask = 0;
		for (TEnum E : List) { Mask |= 1u << (uint32)E; }
		return Mask;
	}

	/** 这一格对上的是偏爱的哪一项：地形、地貌、起伏（给效果骨架当条件写出来，`Explain` 看得到为什么）；没对上返回 false */
	bool HomeConditionOf(const FPathwayDef& Def, const FTile& Tile, FModifierCondition& Out)
	{
		Out.Range = EModifierScope::Tile;
		if (Def.HomeTerrains.Contains(Tile.Terrain)) { Out.Kind = TEXT("Terrain"); Out.Name = GetTerrainId(Tile.Terrain); return true; }
		if (Tile.Feature != EFeatureType::None && Def.HomeFeatures.Contains(Tile.Feature)) { Out.Kind = TEXT("Feature"); Out.Name = GetFeatureId(Tile.Feature); return true; }
		if (Def.HomeElevations.Contains(Tile.Elevation)) { Out.Kind = TEXT("Elevation"); Out.Name = GetElevationId(Tile.Elevation); return true; }
		return false;
	}

	FModifierHit& AddHit(const FPathwayDef& Def, const FModifierQuery& Query, TArray<FModifierHit>& Out, FName Effect, float Value)
	{
		FModifierHit& Hit = Out.AddDefaulted_GetRef();
		Hit.SourceKind = SourceKind;
		Hit.SourceId = Def.Id;
		if (Query.bNames) { Hit.SourceName = Def.GodName; }
		Hit.Entry.Effect = Effect;
		Hit.Entry.Value = Value;
		return Hit;
	}

	/**
	 * 提供方：
	 *   · 读格（有人工作的格，`TileYield.*`）：这格的主人主信的神偏爱这种地形 → 那种产出 + `HomeYieldBonus`（条件写对上的地形 / 地貌 / 起伏）
	 *   · 读城（`DisasterDamagePct.<灾害>`）：这城的国主信的神偏爱的地形上那种灾害减半 → + `HomeDisasterDamagePct`
	 */
	void ProvideHomeTerrain(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: HomeTerrain");
		if (Target.Scope == EModifierScope::Tile)
		{
			if (!World.GetGrid().IsValidIndex(Target.Tile)) { return; }
			const FPathwayDef* Def = XWHomeTerrain::GetPathwayOf(World, OwnerCivOf(World, Target.Tile));
			if (!Def || Def->HomeYield == EYieldType::Num) { return; }
			const FName Effect(*(FString(TEXT("TileYield.")) + GetYieldId(Def->HomeYield)));
			if (!Query.Wants(Effect)) { return; }
			FModifierCondition Condition;
			if (!HomeConditionOf(*Def, World.GetMap().GetTile(Target.Tile), Condition)) { return; }
			AddHit(*Def, Query, Out, Effect, Params().HomeYieldBonus).Entry.Conditions.Add(Condition);
		}
		else if (Target.Scope == EModifierScope::City)
		{
			const FCity* City = World.GetCities().Find(Target.City);
			const FPathwayDef* Def = City ? XWHomeTerrain::GetPathwayOf(World, City->Civilization) : nullptr;
			if (!Def || Def->HomeDisaster.IsNone()) { return; }
			const FName Effect(*(FString(TEXT("DisasterDamagePct.")) + Def->HomeDisaster.ToString()));
			if (!Query.Wants(Effect)) { return; }
			AddHit(*Def, Query, Out, Effect, Params().HomeDisasterDamagePct);
		}
	}

	FXWModifierProviderRegistrar GHomeTerrainProvider(&ProvideHomeTerrain);
}

namespace XWHomeTerrain
{

const FPathwayDef* GetPathwayOf(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = Civ.IsSet() ? World.GetEntities().FindCivilization(Civ) : nullptr;
	const FGod* God = C ? World.GetGods().Find(C->PrimaryGod) : nullptr;
	return God ? XWPantheonContent::FindPathway(God->Pathway) : nullptr;
}

void FillMovement(const FXWWorld& World, FCivilizationHandle Civ, FMovementCostParams& Out)
{
	const FPathwayDef* Def = GetPathwayOf(World, Civ);
	if (!Def) { return; }
	Out.HomeTerrainMask = MaskOf(Def->HomeTerrains);
	Out.HomeFeatureMask = MaskOf(Def->HomeFeatures);
	Out.HomeElevationMask = MaskOf(Def->HomeElevations);
	Out.WalkTerrainMask = MaskOf(Def->WalkTerrains);
	Out.WalkElevationMask = MaskOf(Def->WalkElevations);
	// 哈斯塔的山只限本国领土；克苏鲁的海在没点亮近海航行（或学会下水）时只限本国领土（用户 11-08 定）
	Out.bWalkOwnOnly = Def->WalkScope == EHomeWalkScope::OwnTerritory
		|| (Def->WalkScope == EHomeWalkScope::OwnUntilWading && !Out.bCoastalWading);
	if (Out.bWalkOwnOnly)
	{
		Out.IsOwnTile = &IsOwnTile;
		Out.OwnTileWorld = &World;
		Out.OwnCiv = Civ;
	}
}

} // namespace XWHomeTerrain
