// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/LandmarkTypes.h"

#include "Core/XWData.h"
#include "Hex/HexGrid.h"
#include "World/WorldMap.h"

const TCHAR* GetLandmarkClassName(ELandmarkClass Class)
{
	switch (Class)
	{
	case ELandmarkClass::Bounty:     return TEXT("丰饶");
	case ELandmarkClass::Afterglow:  return TEXT("余辉");
	case ELandmarkClass::Revelation: return TEXT("启示");
	case ELandmarkClass::Sanctuary:  return TEXT("庇护");
	case ELandmarkClass::Calamity:   return TEXT("灾厄");
	default:                         return TEXT("未知");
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
	case ELandmarkSite::Coast:              return TEXT("海岸");
	case ELandmarkSite::Ocean:              return TEXT("大洋");
	case ELandmarkSite::Lake:               return TEXT("湖泊");
	case ELandmarkSite::FlatGrassland:      return TEXT("平地草原");
	case ELandmarkSite::FlatDesert:         return TEXT("平地沙漠");
	case ELandmarkSite::Desert:             return TEXT("沙漠");
	case ELandmarkSite::Hills:              return TEXT("丘陵");
	case ELandmarkSite::Flat:               return TEXT("平地");
	case ELandmarkSite::AnyLand:            return TEXT("陆地");
	case ELandmarkSite::CoastalLand:        return TEXT("挨海的陆地");
	case ELandmarkSite::WaterfrontLand:     return TEXT("挨水的陆地");
	case ELandmarkSite::NearForest:         return TEXT("挨森林的陆地");
	case ELandmarkSite::NearMountain:       return TEXT("挨山脉的陆地");
	case ELandmarkSite::Mountains:          return TEXT("山脉");
	case ELandmarkSite::FlatDesertOrPlains: return TEXT("平地沙漠或平原");
	case ELandmarkSite::PlainsOrGrassland:  return TEXT("平原或草原");
	case ELandmarkSite::Rainforest:         return TEXT("雨林");
	case ELandmarkSite::Volcano:            return TEXT("火山");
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
	case ELandmarkReward::DoubleS:   return TEXT("两个S");
	case ELandmarkReward::SPlusTwoA: return TEXT("一个S两个A");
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
	case ELandmarkEffect::FreshWater:                 return TEXT("淡水");
	case ELandmarkEffect::NoFreshWater:               return TEXT("不给淡水");
	case ELandmarkEffect::MovePlusOne:                return TEXT("移动加一");
	case ELandmarkEffect::DefensePlus3:               return TEXT("防御加三");
	case ELandmarkEffect::DefenseMinus2:              return TEXT("防御减二");
	case ELandmarkEffect::DefensePlus15:              return TEXT("在此防御加十五");
	case ELandmarkEffect::FullHealAdjacent:           return TEXT("相邻休整满血");
	case ELandmarkEffect::HealAnywhereOnVisit:        return TEXT("到过就能回复");
	case ELandmarkEffect::AdjacentDistrictProduction: return TEXT("相邻建区域加速");
	case ELandmarkEffect::Serenity:                   return TEXT("安宁度");
	case ELandmarkEffect::CampusAdjacency:            return TEXT("学院相邻加成");
	case ELandmarkEffect::TheaterAdjacency:           return TEXT("剧院广场相邻加成");
	case ELandmarkEffect::CommercialAdjacency:        return TEXT("商业中心相邻加成");
	case ELandmarkEffect::TradeRouteGold:             return TEXT("商路金币");
	case ELandmarkEffect::DoubleAdjacentTerrain:      return TEXT("相邻地形翻倍");
	case ELandmarkEffect::AtomicEraBonus:             return TEXT("原子能时代加成");
	case ELandmarkEffect::NoImprovements:             return TEXT("不能放改良");
	case ELandmarkEffect::Eruption:                   return TEXT("喷发");
	case ELandmarkEffect::SweepAway:                  return TEXT("卷走");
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Prototype"), TEXT("Class"), TEXT("TileCount"),
			TEXT("Site"), TEXT("Workable"), TEXT("TileYields"), TEXT("AdjacentYields"), TEXT("AdjacentAppeal"), TEXT("Reward"),
			TEXT("ExtraReward"), TEXT("Effects"), TEXT("EffectText") };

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
			D.DisplayName = T.Get(Row, C(TEXT("Name")));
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
			D.EffectText = T.Get(Row, C(TEXT("EffectText")));
			if (D.TileCount < 1) { OutErrors.Add(T.Where(Row, TEXT("TileCount")) + TEXT(" at least 1 tile")); }

			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		LandmarkStorage() = MoveTemp(Out);
		LandmarkLoaded() = true;
	}

	FXWDataTableRegistrar GLandmarkTable(TEXT("NaturalWonders"), [](TArray<FString>& OutErrors) { LoadLandmarks(OutErrors); });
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
