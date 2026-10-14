// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/LandmarkTypes.h"

#include "Core/XWData.h"
#include "Hex/HexGrid.h"
#include "World/WorldMap.h"
#include "Core/XWText.h"

const TCHAR* GetLandmarkClassName(ELandmarkClass Class)
{
	switch (Class)
	{
	case ELandmarkClass::Bounty:     return XWText::Ptr(TEXT("Enum.ELandmarkClass.Bounty"));
	case ELandmarkClass::Afterglow:  return XWText::Ptr(TEXT("Enum.ELandmarkClass.Afterglow"));
	case ELandmarkClass::Revelation: return XWText::Ptr(TEXT("Enum.ELandmarkClass.Revelation"));
	case ELandmarkClass::Sanctuary:  return XWText::Ptr(TEXT("Enum.ELandmarkClass.Sanctuary"));
	case ELandmarkClass::Calamity:   return XWText::Ptr(TEXT("Enum.ELandmarkClass.Calamity"));
	default:                         return XWText::Ptr(TEXT("Enum.ELandmarkClass.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetLandmarkClassName */
const TCHAR* GetLandmarkClassId(ELandmarkClass Value)
{
	switch (Value)
	{
	case ELandmarkClass::Bounty: return TEXT("Bounty");
	case ELandmarkClass::Afterglow: return TEXT("Afterglow");
	case ELandmarkClass::Revelation: return TEXT("Revelation");
	case ELandmarkClass::Sanctuary: return TEXT("Sanctuary");
	case ELandmarkClass::Calamity: return TEXT("Calamity");
	default: return TEXT("?");
	}
}

const TCHAR* GetLandmarkSiteName(ELandmarkSite Site)
{
	switch (Site)
	{
	case ELandmarkSite::Coast:              return XWText::Ptr(TEXT("Enum.ELandmarkSite.Coast"));
	case ELandmarkSite::Ocean:              return XWText::Ptr(TEXT("Enum.ELandmarkSite.Ocean"));
	case ELandmarkSite::Lake:               return XWText::Ptr(TEXT("Enum.ELandmarkSite.Lake"));
	case ELandmarkSite::FlatGrassland:      return XWText::Ptr(TEXT("Enum.ELandmarkSite.FlatGrassland"));
	case ELandmarkSite::FlatDesert:         return XWText::Ptr(TEXT("Enum.ELandmarkSite.FlatDesert"));
	case ELandmarkSite::Desert:             return XWText::Ptr(TEXT("Enum.ELandmarkSite.Desert"));
	case ELandmarkSite::Hills:              return XWText::Ptr(TEXT("Enum.ELandmarkSite.Hills"));
	case ELandmarkSite::Flat:               return XWText::Ptr(TEXT("Enum.ELandmarkSite.Flat"));
	case ELandmarkSite::AnyLand:            return XWText::Ptr(TEXT("Enum.ELandmarkSite.AnyLand"));
	case ELandmarkSite::CoastalLand:        return XWText::Ptr(TEXT("Enum.ELandmarkSite.CoastalLand"));
	case ELandmarkSite::WaterfrontLand:     return XWText::Ptr(TEXT("Enum.ELandmarkSite.WaterfrontLand"));
	case ELandmarkSite::NearForest:         return XWText::Ptr(TEXT("Enum.ELandmarkSite.NearForest"));
	case ELandmarkSite::NearMountain:       return XWText::Ptr(TEXT("Enum.ELandmarkSite.NearMountain"));
	case ELandmarkSite::Mountains:          return XWText::Ptr(TEXT("Enum.ELandmarkSite.Mountains"));
	case ELandmarkSite::FlatDesertOrPlains: return XWText::Ptr(TEXT("Enum.ELandmarkSite.FlatDesertOrPlains"));
	case ELandmarkSite::PlainsOrGrassland:  return XWText::Ptr(TEXT("Enum.ELandmarkSite.PlainsOrGrassland"));
	case ELandmarkSite::Rainforest:         return XWText::Ptr(TEXT("Enum.ELandmarkSite.Rainforest"));
	case ELandmarkSite::Volcano:            return XWText::Ptr(TEXT("Enum.ELandmarkSite.Volcano"));
	default:                                return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetLandmarkSiteName */
const TCHAR* GetLandmarkSiteId(ELandmarkSite Value)
{
	switch (Value)
	{
	case ELandmarkSite::Coast: return TEXT("Coast");
	case ELandmarkSite::Ocean: return TEXT("Ocean");
	case ELandmarkSite::Lake: return TEXT("Lake");
	case ELandmarkSite::FlatGrassland: return TEXT("FlatGrassland");
	case ELandmarkSite::FlatDesert: return TEXT("FlatDesert");
	case ELandmarkSite::Desert: return TEXT("Desert");
	case ELandmarkSite::Hills: return TEXT("Hills");
	case ELandmarkSite::Flat: return TEXT("Flat");
	case ELandmarkSite::AnyLand: return TEXT("AnyLand");
	case ELandmarkSite::CoastalLand: return TEXT("CoastalLand");
	case ELandmarkSite::WaterfrontLand: return TEXT("WaterfrontLand");
	case ELandmarkSite::NearForest: return TEXT("NearForest");
	case ELandmarkSite::NearMountain: return TEXT("NearMountain");
	case ELandmarkSite::Mountains: return TEXT("Mountains");
	case ELandmarkSite::FlatDesertOrPlains: return TEXT("FlatDesertOrPlains");
	case ELandmarkSite::PlainsOrGrassland: return TEXT("PlainsOrGrassland");
	case ELandmarkSite::Rainforest: return TEXT("Rainforest");
	case ELandmarkSite::Volcano: return TEXT("Volcano");
	default: return TEXT("?");
	}
}

const TCHAR* GetLandmarkRewardName(ELandmarkReward Reward)
{
	switch (Reward)
	{
	case ELandmarkReward::DoubleS:   return XWText::Ptr(TEXT("Enum.ELandmarkReward.DoubleS"));
	case ELandmarkReward::SPlusTwoA: return XWText::Ptr(TEXT("Enum.ELandmarkReward.SPlusTwoA"));
	default:                         return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetLandmarkRewardName */
const TCHAR* GetLandmarkRewardId(ELandmarkReward Value)
{
	switch (Value)
	{
	case ELandmarkReward::DoubleS: return TEXT("DoubleS");
	case ELandmarkReward::SPlusTwoA: return TEXT("SPlusTwoA");
	default: return TEXT("?");
	}
}

const TCHAR* GetLandmarkEffectName(ELandmarkEffect Effect)
{
	switch (Effect)
	{
	case ELandmarkEffect::FreshWater:                 return XWText::Ptr(TEXT("Enum.ELandmarkEffect.FreshWater"));
	case ELandmarkEffect::NoFreshWater:               return XWText::Ptr(TEXT("Enum.ELandmarkEffect.NoFreshWater"));
	case ELandmarkEffect::MovePlusOne:                return XWText::Ptr(TEXT("Enum.ELandmarkEffect.MovePlusOne"));
	case ELandmarkEffect::DefensePlus3:               return XWText::Ptr(TEXT("Enum.ELandmarkEffect.DefensePlus3"));
	case ELandmarkEffect::DefenseMinus2:              return XWText::Ptr(TEXT("Enum.ELandmarkEffect.DefenseMinus2"));
	case ELandmarkEffect::DefensePlus15:              return XWText::Ptr(TEXT("Enum.ELandmarkEffect.DefensePlus15"));
	case ELandmarkEffect::FullHealAdjacent:           return XWText::Ptr(TEXT("Enum.ELandmarkEffect.FullHealAdjacent"));
	case ELandmarkEffect::HealAnywhereOnVisit:        return XWText::Ptr(TEXT("Enum.ELandmarkEffect.HealAnywhereOnVisit"));
	case ELandmarkEffect::AdjacentDistrictProduction: return XWText::Ptr(TEXT("Enum.ELandmarkEffect.AdjacentDistrictProduction"));
	case ELandmarkEffect::Serenity:                   return XWText::Ptr(TEXT("Enum.ELandmarkEffect.Serenity"));
	case ELandmarkEffect::CampusAdjacency:            return XWText::Ptr(TEXT("Enum.ELandmarkEffect.CampusAdjacency"));
	case ELandmarkEffect::TheaterAdjacency:           return XWText::Ptr(TEXT("Enum.ELandmarkEffect.TheaterAdjacency"));
	case ELandmarkEffect::CommercialAdjacency:        return XWText::Ptr(TEXT("Enum.ELandmarkEffect.CommercialAdjacency"));
	case ELandmarkEffect::TradeRouteGold:             return XWText::Ptr(TEXT("Enum.ELandmarkEffect.TradeRouteGold"));
	case ELandmarkEffect::DoubleAdjacentTerrain:      return XWText::Ptr(TEXT("Enum.ELandmarkEffect.DoubleAdjacentTerrain"));
	case ELandmarkEffect::AtomicEraBonus:             return XWText::Ptr(TEXT("Enum.ELandmarkEffect.AtomicEraBonus"));
	case ELandmarkEffect::NoImprovements:             return XWText::Ptr(TEXT("Enum.ELandmarkEffect.NoImprovements"));
	case ELandmarkEffect::Eruption:                   return XWText::Ptr(TEXT("Enum.ELandmarkEffect.Eruption"));
	case ELandmarkEffect::SweepAway:                  return XWText::Ptr(TEXT("Enum.ELandmarkEffect.SweepAway"));
	default:                                          return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetLandmarkEffectName */
const TCHAR* GetLandmarkEffectId(ELandmarkEffect Value)
{
	switch (Value)
	{
	case ELandmarkEffect::FreshWater: return TEXT("FreshWater");
	case ELandmarkEffect::NoFreshWater: return TEXT("NoFreshWater");
	case ELandmarkEffect::MovePlusOne: return TEXT("MovePlusOne");
	case ELandmarkEffect::DefensePlus3: return TEXT("DefensePlus3");
	case ELandmarkEffect::DefenseMinus2: return TEXT("DefenseMinus2");
	case ELandmarkEffect::DefensePlus15: return TEXT("DefensePlus15");
	case ELandmarkEffect::FullHealAdjacent: return TEXT("FullHealAdjacent");
	case ELandmarkEffect::HealAnywhereOnVisit: return TEXT("HealAnywhereOnVisit");
	case ELandmarkEffect::AdjacentDistrictProduction: return TEXT("AdjacentDistrictProduction");
	case ELandmarkEffect::Serenity: return TEXT("Serenity");
	case ELandmarkEffect::CampusAdjacency: return TEXT("CampusAdjacency");
	case ELandmarkEffect::TheaterAdjacency: return TEXT("TheaterAdjacency");
	case ELandmarkEffect::CommercialAdjacency: return TEXT("CommercialAdjacency");
	case ELandmarkEffect::TradeRouteGold: return TEXT("TradeRouteGold");
	case ELandmarkEffect::DoubleAdjacentTerrain: return TEXT("DoubleAdjacentTerrain");
	case ELandmarkEffect::AtomicEraBonus: return TEXT("AtomicEraBonus");
	case ELandmarkEffect::NoImprovements: return TEXT("NoImprovements");
	case ELandmarkEffect::Eruption: return TEXT("Eruption");
	case ELandmarkEffect::SweepAway: return TEXT("SweepAway");
	default: return TEXT("?");
	}
}

namespace XWLandmarks
{

namespace
{
	const TCHAR* LandmarkFile = TEXT("NaturalWonders.csv");

	TArray<FLandmarkDef>& LandmarkStorage() { static TArray<FLandmarkDef> T; return T; }
	bool& LandmarkLoaded() { static bool b = false; return b; }

	/**
	 * 读 `NaturalWonders.csv`（2026-09-27 起数据驱动，ER-6-10D D-5；原来写死在这个文件里，靠 Git 兜底）。
	 * 内容照 `docs/基地/1-规格/附表/神迹表.md`（2026-09-25 用户定稿）。
	 * ⚠️ 行的顺序即下标，FTile::Landmark 存的就是它 —— 只能往后加，不能插在中间。
	 * ⭐ 本作所有神迹格都不能放改良 / 区域（civilopedia 通用规则），多佛白崖那条「不能放改良」是全体共性。
	 */
	void LoadLandmarks(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Prototype"), TEXT("Class"), TEXT("TileCount"),
			TEXT("Site"), TEXT("Workable"), TEXT("TileYields"), TEXT("AdjacentYields"), TEXT("AdjacentAppeal"), TEXT("Reward"),
			TEXT("ExtraReward"), TEXT("Effects") };

		TArray<FLandmarkDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(LandmarkFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FLandmarkDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("NaturalWonders"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Prototype = T.Get(Row, C(TEXT("Prototype")));
			XWData::ParseEnumCell(T, Row, TEXT("Class"), &GetLandmarkClassId, D.Class, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("TileCount")), D.TileCount, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Site"), &GetLandmarkSiteId, D.Site, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Workable")), D.bWorkable, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("TileYields")), D.TileYields, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("AdjacentYields")), D.AdjacentYields, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("AdjacentAppeal")), D.AdjacentAppeal, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Reward"), &GetLandmarkRewardId, D.Reward, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("ExtraReward")), D.bExtraReward, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Effects"), &GetLandmarkEffectId, D.Effects, OutErrors);
			D.EffectText = XWData::Text(TEXT("NaturalWonders"), D.Id.ToString(), TEXT("EffectText"));
			if (D.TileCount < 1) { OutErrors.Add(T.Where(Row, TEXT("TileCount")) + TEXT(" at least 1 tile")); }

			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		LandmarkStorage() = MoveTemp(Out);
		LandmarkLoaded() = true;
	}

	FXWDataTableRegistrar GLandmarkTable(TEXT("NaturalWonders"), [](TArray<FString>& OutErrors) { LoadLandmarks(OutErrors); });
	FXWTextRefreshRegistrar GLandmarkText([]() { for (FLandmarkDef& D : LandmarkStorage()) { D.DisplayName = XWData::Text(TEXT("NaturalWonders"), D.Id.ToString(), TEXT("Name")); D.EffectText = XWData::Text(TEXT("NaturalWonders"), D.Id.ToString(), TEXT("EffectText")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FLandmarkDef>& GetAll()
{
	if (!LandmarkLoaded())
	{
		TArray<FString> Errors;
		LoadLandmarks(Errors);
		XWData::LogErrors(TEXT("NaturalWonders"), Errors);
	}
	return LandmarkStorage();
}

const FLandmarkDef* Find(FLandmarkId Id)
{
	const TArray<FLandmarkDef>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

const FLandmarkDef* Find(FName Id)
{
	const FLandmarkId Found = FindId(Id);
	return Found.IsValid() ? Find(Found) : nullptr;
}

FLandmarkId FindId(FName Id)
{
	const TArray<FLandmarkDef>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Id == Id)
		{
			return FLandmarkId(static_cast<int16>(i));
		}
	}
	return FLandmarkId();
}


const FLandmarkDef* FindAt(const FWorldMap& Map, int32 Tile)
{
	if (Tile < 0 || Tile >= Map.GetTileCount()) { return nullptr; }
	const FLandmarkId Id = Map.GetTile(Tile).Landmark;
	return Id.IsValid() ? Find(Id) : nullptr;
}

bool IsNextTo(const FWorldMap& Map, const FHexGrid& Grid, int32 Tile, ELandmarkEffect Effect, bool bIncludeSelf)
{
	if (!Grid.IsValidIndex(Tile)) { return false; }
	if (bIncludeSelf)
	{
		if (const FLandmarkDef* Def = FindAt(Map, Tile); Def && Def->HasEffect(Effect)) { return true; }
	}
	TArray<int32> Neighbors;
	Grid.GetNeighbors(Tile, Neighbors);
	for (int32 N : Neighbors)
	{
		if (const FLandmarkDef* Def = FindAt(Map, N); Def && Def->HasEffect(Effect)) { return true; }
	}
	return false;
}

bool AnyTileHas(const FWorldMap& Map, const TArray<int32>& Tiles, ELandmarkEffect Effect)
{
	for (int32 T : Tiles)
	{
		if (const FLandmarkDef* Def = FindAt(Map, T); Def && Def->HasEffect(Effect)) { return true; }
	}
	return false;
}

float GetDefensePoints(const FLandmarkDef& Def)
{
	float Points = 0.0f;
	if (Def.HasEffect(ELandmarkEffect::DefensePlus3)) { Points += 3.0f; }
	if (Def.HasEffect(ELandmarkEffect::DefenseMinus2)) { Points -= 2.0f; }
	if (Def.HasEffect(ELandmarkEffect::DefensePlus15)) { Points += 15.0f; }
	return Points;
}

}
