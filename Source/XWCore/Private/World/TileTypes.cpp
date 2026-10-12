// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/TileTypes.h"

const TCHAR* GetTerrainName(ETerrainType Terrain)
{
	switch (Terrain)
	{
	case ETerrainType::Grassland: return TEXT("草原");
	case ETerrainType::Plains:    return TEXT("平原");
	case ETerrainType::Desert:    return TEXT("沙漠");
	case ETerrainType::Tundra:    return TEXT("苔原");
	case ETerrainType::Snow:      return TEXT("雪原");
	case ETerrainType::Coast:     return TEXT("海岸");
	case ETerrainType::Ocean:     return TEXT("大洋");
	case ETerrainType::Lake:      return TEXT("湖泊");
	default:                      return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetTerrainName */
const TCHAR* GetTerrainId(ETerrainType Value)
{
	switch (Value)
	{
	case ETerrainType::Grassland: return TEXT("Grassland");
	case ETerrainType::Plains: return TEXT("Plains");
	case ETerrainType::Desert: return TEXT("Desert");
	case ETerrainType::Tundra: return TEXT("Tundra");
	case ETerrainType::Snow: return TEXT("Snow");
	case ETerrainType::Coast: return TEXT("Coast");
	case ETerrainType::Ocean: return TEXT("Ocean");
	case ETerrainType::Lake: return TEXT("Lake");
	default: return TEXT("?");
	}
}

const TCHAR* GetElevationName(EElevationType Elevation)
{
	switch (Elevation)
	{
	case EElevationType::Flat:      return TEXT("平地");
	case EElevationType::Hills:     return TEXT("丘陵");
	case EElevationType::Mountains: return TEXT("山脉");
	default:                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetElevationName */
const TCHAR* GetElevationId(EElevationType Value)
{
	switch (Value)
	{
	case EElevationType::Flat: return TEXT("Flat");
	case EElevationType::Hills: return TEXT("Hills");
	case EElevationType::Mountains: return TEXT("Mountains");
	default: return TEXT("?");
	}
}

const TCHAR* GetFeatureName(EFeatureType Feature)
{
	switch (Feature)
	{
	case EFeatureType::None:              return TEXT("无");
	case EFeatureType::Forest:            return TEXT("森林");
	case EFeatureType::Rainforest:        return TEXT("雨林");
	case EFeatureType::Marsh:             return TEXT("沼泽");
	case EFeatureType::Oasis:             return TEXT("绿洲");
	case EFeatureType::Ice:               return TEXT("冰");
	case EFeatureType::Floodplains:       return TEXT("泛滥平原");
	case EFeatureType::Reef:              return TEXT("礁石");
	case EFeatureType::Volcano:           return TEXT("火山");
	case EFeatureType::VolcanicSoil:      return TEXT("火山土");
	case EFeatureType::GeothermalFissure: return TEXT("地热裂缝");
	default:                              return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetFeatureName */
const TCHAR* GetFeatureId(EFeatureType Value)
{
	switch (Value)
	{
	case EFeatureType::None: return TEXT("None");
	case EFeatureType::Forest: return TEXT("Forest");
	case EFeatureType::Rainforest: return TEXT("Rainforest");
	case EFeatureType::Marsh: return TEXT("Marsh");
	case EFeatureType::Oasis: return TEXT("Oasis");
	case EFeatureType::Ice: return TEXT("Ice");
	case EFeatureType::Floodplains: return TEXT("Floodplains");
	case EFeatureType::Reef: return TEXT("Reef");
	case EFeatureType::Volcano: return TEXT("Volcano");
	case EFeatureType::VolcanicSoil: return TEXT("VolcanicSoil");
	case EFeatureType::GeothermalFissure: return TEXT("GeothermalFissure");
	default: return TEXT("?");
	}
}
