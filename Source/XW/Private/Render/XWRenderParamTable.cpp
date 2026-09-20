// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWRenderParamTable.h"

#define LOCTEXT_NAMESPACE "XWRenderParams"

// ============================================================================
// FXWRenderSettings
// ============================================================================

void FXWRenderSettings::ApplyTo(AXWMapRenderer& R) const
{
	R.bKayKitContinuousHeight = bContinuousHeight;
	R.KayKitMaxTiers = MaxTiers;
	R.KayKitHeightExponent = HeightExponent;
	R.KayKitHillTiers = HillTiers;
	R.KayKitMountainTiers = MountainTiers;
	R.bKayKitUseSlopes = bUseSlopes;
	R.KayKitSlopeChance = SlopeChance;

	R.KayKitSeaBedDepth = SeaBedDepth;
	R.bKayKitSeaBed = bSeaBed;
	R.WaterDepth = WaterSurfaceHeight;
	R.KayKitRiverMode = RiverMode;
	R.KayKitRiverWidth = RiverWidth;
	R.KayKitRiverFeather = RiverFeather;
	R.bKayKitRiverThroughStack = bRiverThroughStack;
	R.KayKitRiverDepth = RiverDepth;
	R.KayKitRiverSurfaceDrop = RiverSurfaceDrop;

	R.bKayKitDecorations = bDecorations;
	R.KayKitFoliageMin = FoliageMin;
	R.KayKitFoliageMax = FoliageMax;
	R.KayKitCloudSparsity = CloudSparsity;

	R.KayKitTileScale = TileScale;
	R.bDrawWrapCopies = bDrawWrapCopies;

	// ⚠️ 换风格 / 换河流变体都要重新套预设：材质栏一旦填过，BuildFromWorld 不会再自己套
	R.XWWaterPreset = WaterPreset;
	R.bXWWaterUseRiverVariant = bWaterUseRiverVariant;
	R.ReapplyWaterPreset();
}

FXWRenderSettings FXWRenderSettings::FromRenderer(const AXWMapRenderer& R)
{
	FXWRenderSettings S;
	S.bContinuousHeight = R.bKayKitContinuousHeight;
	S.MaxTiers = R.KayKitMaxTiers;
	S.HeightExponent = R.KayKitHeightExponent;
	S.HillTiers = R.KayKitHillTiers;
	S.MountainTiers = R.KayKitMountainTiers;
	S.bUseSlopes = R.bKayKitUseSlopes;
	S.SlopeChance = R.KayKitSlopeChance;

	S.WaterPreset = R.XWWaterPreset;
	S.SeaBedDepth = R.KayKitSeaBedDepth;
	S.bSeaBed = R.bKayKitSeaBed;
	S.WaterSurfaceHeight = R.WaterDepth;
	S.RiverMode = R.KayKitRiverMode;
	S.RiverWidth = R.KayKitRiverWidth;
	S.RiverFeather = R.KayKitRiverFeather;
	S.bRiverThroughStack = R.bKayKitRiverThroughStack;
	S.RiverDepth = R.KayKitRiverDepth;
	S.RiverSurfaceDrop = R.KayKitRiverSurfaceDrop;
	S.bWaterUseRiverVariant = R.bXWWaterUseRiverVariant;

	S.bDecorations = R.bKayKitDecorations;
	S.FoliageMin = R.KayKitFoliageMin;
	S.FoliageMax = R.KayKitFoliageMax;
	S.CloudSparsity = R.KayKitCloudSparsity;

	S.TileScale = R.KayKitTileScale;
	S.bDrawWrapCopies = R.bDrawWrapCopies;
	return S;
}

bool FXWRenderSettings::operator==(const FXWRenderSettings& O) const
{
	return bContinuousHeight == O.bContinuousHeight && MaxTiers == O.MaxTiers
		&& FMath::IsNearlyEqual(HeightExponent, O.HeightExponent)
		&& HillTiers == O.HillTiers && MountainTiers == O.MountainTiers
		&& bUseSlopes == O.bUseSlopes && FMath::IsNearlyEqual(SlopeChance, O.SlopeChance)
		&& WaterPreset == O.WaterPreset && FMath::IsNearlyEqual(SeaBedDepth, O.SeaBedDepth)
		&& bSeaBed == O.bSeaBed && FMath::IsNearlyEqual(WaterSurfaceHeight, O.WaterSurfaceHeight)
		&& RiverMode == O.RiverMode && FMath::IsNearlyEqual(RiverWidth, O.RiverWidth)
		&& FMath::IsNearlyEqual(RiverFeather, O.RiverFeather) && bRiverThroughStack == O.bRiverThroughStack
		&& FMath::IsNearlyEqual(RiverDepth, O.RiverDepth) && FMath::IsNearlyEqual(RiverSurfaceDrop, O.RiverSurfaceDrop)
		&& bWaterUseRiverVariant == O.bWaterUseRiverVariant
		&& bDecorations == O.bDecorations && FoliageMin == O.FoliageMin && FoliageMax == O.FoliageMax
		&& CloudSparsity == O.CloudSparsity
		&& FMath::IsNearlyEqual(TileScale, O.TileScale) && bDrawWrapCopies == O.bDrawWrapCopies;
}

// ============================================================================
// 参数表
// ============================================================================

namespace
{
	void BuildGroups(TArray<FXWRenderParamGroup>& Groups)
	{
		auto AddGroup = [&Groups](const FText& Title) -> FXWRenderParamGroup&
		{
			FXWRenderParamGroup& G = Groups.AddDefaulted_GetRef();
			G.Title = Title;
			return G;
		};

		auto Add = [](FXWRenderParamGroup& G, const TCHAR* Key, const FText& Label, EXWRenderParamKind Kind,
			TFunction<float(const FXWRenderSettings&)> Get, TFunction<void(FXWRenderSettings&, float)> Set,
			float Min, float Max, TArray<FText> Options = {})
		{
			FXWRenderParamEntry& E = G.Entries.AddDefaulted_GetRef();
			E.Key = FName(Key);
			E.Label = Label;
			E.Kind = Kind;
			E.Get = MoveTemp(Get);
			E.Set = MoveTemp(Set);
			E.Min = Min;
			E.Max = Max;
			E.Options = MoveTemp(Options);
		};

#define XW_R_FLOAT(G, KEY, LABEL, FIELD, MIN, MAX) \
		Add(G, TEXT(KEY), LOCTEXT(KEY, LABEL), EXWRenderParamKind::Float, \
			[](const FXWRenderSettings& S) { return S.FIELD; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = V; }, MIN, MAX)

#define XW_R_INT(G, KEY, LABEL, FIELD, MIN, MAX) \
		Add(G, TEXT(KEY), LOCTEXT(KEY, LABEL), EXWRenderParamKind::Int, \
			[](const FXWRenderSettings& S) { return (float)S.FIELD; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = FMath::RoundToInt(V); }, MIN, MAX)

#define XW_R_BOOL(G, KEY, LABEL, FIELD) \
		Add(G, TEXT(KEY), LOCTEXT(KEY, LABEL), EXWRenderParamKind::Bool, \
			[](const FXWRenderSettings& S) { return S.FIELD ? 1.0f : 0.0f; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = V > 0.5f; }, 0.0f, 1.0f)

		// 显示名沿用 AXWMapRenderer 面板上的 DisplayName（美术定稿里的叫法）
		{
			FXWRenderParamGroup& G = AddGroup(LOCTEXT("GroupRelief", "起伏"));
			XW_R_BOOL(G, "Continuous", "连续高度分层", bContinuousHeight);
			XW_R_INT(G, "MaxTiers", "最高层数", MaxTiers, 1.0f, 20.0f);
			XW_R_FLOAT(G, "HeightExp", "高度曲线（<1 更饱满）", HeightExponent, 0.2f, 3.0f);
			XW_R_INT(G, "HillTiers", "丘陵层数（仅三档模式）", HillTiers, 0.0f, 10.0f);
			XW_R_INT(G, "MountainTiers", "山地层数（仅三档模式）", MountainTiers, 0.0f, 10.0f);
			XW_R_BOOL(G, "Slopes", "层边缘放坡块", bUseSlopes);
			XW_R_FLOAT(G, "SlopeChance", "放坡比例（0~1）", SlopeChance, 0.0f, 1.0f);
		}
		{
			FXWRenderParamGroup& G = AddGroup(LOCTEXT("GroupWater", "水域"));
			Add(G, TEXT("WaterPreset"), LOCTEXT("WaterPreset", "水体风格"), EXWRenderParamKind::Enum,
				[](const FXWRenderSettings& S) { return (float)(int32)S.WaterPreset; },
				[](FXWRenderSettings& S, float V) { S.WaterPreset = (EXWWaterPreset)FMath::Clamp(FMath::RoundToInt(V), 0, 4); },
				0.0f, 4.0f,
				{ LOCTEXT("PresetLight", "轻量"), LOCTEXT("PresetClassic", "经典"), LOCTEXT("PresetFantasy", "奇幻"),
				  LOCTEXT("PresetPirate", "海盗"), LOCTEXT("PresetRetro", "复古") });
			XW_R_FLOAT(G, "SeaBedDepth", "水深（厘米）", SeaBedDepth, 5.0f, 1000.0f);
			XW_R_BOOL(G, "SeaBed", "铺海底（水体效果所需）", bSeaBed);
			XW_R_FLOAT(G, "WaterSurface", "水面高度（负值下凹）", WaterSurfaceHeight, -100.0f, 0.0f);
			Add(G, TEXT("RiverMode"), LOCTEXT("RiverMode", "河流画法"), EXWRenderParamKind::Enum,
				[](const FXWRenderSettings& S) { return (float)(int32)S.RiverMode; },
				[](FXWRenderSettings& S, float V) { S.RiverMode = (EKayKitRiverMode)FMath::Clamp(FMath::RoundToInt(V), 0, 1); },
				0.0f, 1.0f,
				{ LOCTEXT("RiverOff", "不画"), LOCTEXT("RiverEdge", "沿边水带") });
			XW_R_FLOAT(G, "RiverWidth", "河带半宽（厘米）", RiverWidth, 2.0f, 90.0f);
			XW_R_FLOAT(G, "RiverFeather", "河岸羽化（厘米）", RiverFeather, 0.0f, 40.0f);
			XW_R_BOOL(G, "RiverThrough", "河水贯穿堆叠（到底）", bRiverThroughStack);
			XW_R_FLOAT(G, "RiverDepth", "河水深度（厘米）", RiverDepth, 2.0f, 120.0f);
			XW_R_FLOAT(G, "RiverDrop", "河面抬升（厘米）", RiverSurfaceDrop, 0.1f, 30.0f);
			XW_R_BOOL(G, "RiverVariant", "河流用 _River 变体（条纹方向会乱）", bWaterUseRiverVariant);
		}
		{
			FXWRenderParamGroup& G = AddGroup(LOCTEXT("GroupDecor", "装饰"));
			XW_R_BOOL(G, "Decorations", "启用装饰层", bDecorations);
			XW_R_INT(G, "FoliageMin", "每格植被下限", FoliageMin, 0.0f, 8.0f);
			XW_R_INT(G, "FoliageMax", "每格植被上限", FoliageMax, 0.0f, 8.0f);
			XW_R_INT(G, "Clouds", "云稀疏度（每 N 格一朵，0=不放）", CloudSparsity, 0.0f, 200.0f);
		}
		{
			FXWRenderParamGroup& G = AddGroup(LOCTEXT("GroupTiles", "地块"));
			XW_R_FLOAT(G, "TileScale", "地块缩放（越小缝越大）", TileScale, 0.7f, 1.05f);
			XW_R_BOOL(G, "WrapCopies", "左右复制地图（横向环绕）", bDrawWrapCopies);
		}

#undef XW_R_FLOAT
#undef XW_R_INT
#undef XW_R_BOOL
	}
}

const TArray<FXWRenderParamGroup>& XWRenderParams::GetGroups()
{
	static TArray<FXWRenderParamGroup> Groups;
	if (Groups.Num() == 0)
	{
		BuildGroups(Groups);
	}
	return Groups;
}

int32 XWRenderParams::CountEntries()
{
	int32 Count = 0;
	for (const FXWRenderParamGroup& G : GetGroups())
	{
		Count += G.Entries.Num();
	}
	return Count;
}

#undef LOCTEXT_NAMESPACE
