// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/TilePalette.h"

namespace XWTilePalette
{

FColor GetTerrainColor(ETerrainType Terrain)
{
	switch (Terrain)
	{
	case ETerrainType::Ocean:     return FColor(18,  38,  92);
	case ETerrainType::Coast:     return FColor(58, 118, 178);
	case ETerrainType::Lake:      return FColor(80, 160, 200);
	case ETerrainType::Grassland: return FColor(96, 156,  62);
	case ETerrainType::Plains:    return FColor(166, 168,  84);
	case ETerrainType::Desert:    return FColor(216, 198, 130);
	case ETerrainType::Tundra:    return FColor(150, 148, 124);
	case ETerrainType::Snow:      return FColor(232, 234, 238);
	default:                      return FColor(255,   0, 255);   // 不该出现，刺眼好排查
	}
}

FColor GetTileColor(const FTile& Tile)
{
	FColor Color = GetTerrainColor(Tile.Terrain);

	// 地貌覆盖基础地形
	switch (Tile.Feature)
	{
	case EFeatureType::Forest:      Color = FColor(46,  92,  44); break;
	case EFeatureType::Rainforest:  Color = FColor(24,  70,  34); break;
	case EFeatureType::Marsh:       Color = FColor(84, 100,  56); break;
	case EFeatureType::Oasis:       Color = FColor(70, 200, 160); break;
	case EFeatureType::Ice:         Color = FColor(214, 228, 240); break;
	case EFeatureType::Reef:        Color = FColor(70, 158, 160); break;
	case EFeatureType::Floodplains: Color = FColor(126, 170,  76); break;
	default: break;
	}

	// 起伏叠加。山脉直接盖成灰白 —— 它不可通行，
	// 视觉上要能一眼与"只是高一点的地"区分开。
	if (Tile.Elevation == EElevationType::Mountains)
	{
		Color = FColor(178, 174, 170);
	}
	else if (Tile.Elevation == EElevationType::Hills)
	{
		Color = FColor(
			static_cast<uint8>(Color.R * 0.78f),
			static_cast<uint8>(Color.G * 0.78f),
			static_cast<uint8>(Color.B * 0.78f));
	}

	Color.A = 255;
	return Color;
}

FColor ApplyFog(FColor Color, bool bExplored, bool bVisible)
{
	if (!bExplored)
	{
		return FColor(10, 10, 14, 255);   // 从未看见：近黑
	}

	if (bVisible)
	{
		return Color;
	}

	// 已探索但此刻看不见：压暗并去饱和，表达"这是记忆，不是当下"
	const uint8 Gray = static_cast<uint8>(
		(Color.R * 0.30f + Color.G * 0.59f + Color.B * 0.11f));

	auto Blend = [Gray](uint8 Channel)
	{
		return static_cast<uint8>((Channel * 0.45f + Gray * 0.25f));
	};

	return FColor(Blend(Color.R), Blend(Color.G), Blend(Color.B), 255);
}

} // namespace XWTilePalette
