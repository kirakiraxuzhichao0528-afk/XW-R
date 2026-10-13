// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/TileTypes.h"
#include "Core/XWText.h"

const TCHAR* GetTerrainName(ETerrainType Terrain)
{
	switch (Terrain)
	{
	case ETerrainType::Grassland: return XWText::Ptr(TEXT("Enum.ETerrainType.Grassland"));
	case ETerrainType::Plains:    return XWText::Ptr(TEXT("Enum.ETerrainType.Plains"));
	case ETerrainType::Desert:    return XWText::Ptr(TEXT("Enum.ETerrainType.Desert"));
	case ETerrainType::Tundra:    return XWText::Ptr(TEXT("Enum.ETerrainType.Tundra"));
	case ETerrainType::Snow:      return XWText::Ptr(TEXT("Enum.ETerrainType.Snow"));
	case ETerrainType::Coast:     return XWText::Ptr(TEXT("Enum.ETerrainType.Coast"));
	case ETerrainType::Ocean:     return XWText::Ptr(TEXT("Enum.ETerrainType.Ocean"));
	case ETerrainType::Lake:      return XWText::Ptr(TEXT("Enum.ETerrainType.Lake"));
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
	case EElevationType::Flat:      return XWText::Ptr(TEXT("Enum.EElevationType.Flat"));
	case EElevationType::Hills:     return XWText::Ptr(TEXT("Enum.EElevationType.Hills"));
	case EElevationType::Mountains: return XWText::Ptr(TEXT("Enum.EElevationType.Mountains"));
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
	case EFeatureType::None:              return XWText::Ptr(TEXT("Enum.EFeatureType.None"));
	case EFeatureType::Forest:            return XWText::Ptr(TEXT("Enum.EFeatureType.Forest"));
	case EFeatureType::Rainforest:        return XWText::Ptr(TEXT("Enum.EFeatureType.Rainforest"));
	case EFeatureType::Marsh:             return XWText::Ptr(TEXT("Enum.EFeatureType.Marsh"));
	case EFeatureType::Oasis:             return XWText::Ptr(TEXT("Enum.EFeatureType.Oasis"));
	case EFeatureType::Ice:               return XWText::Ptr(TEXT("Enum.EFeatureType.Ice"));
	case EFeatureType::Floodplains:       return XWText::Ptr(TEXT("Enum.EFeatureType.Floodplains"));
	case EFeatureType::Reef:              return XWText::Ptr(TEXT("Enum.EFeatureType.Reef"));
	case EFeatureType::Volcano:           return XWText::Ptr(TEXT("Enum.EFeatureType.Volcano"));
	case EFeatureType::VolcanicSoil:      return XWText::Ptr(TEXT("Enum.EFeatureType.VolcanicSoil"));
	case EFeatureType::GeothermalFissure: return XWText::Ptr(TEXT("Enum.EFeatureType.GeothermalFissure"));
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
