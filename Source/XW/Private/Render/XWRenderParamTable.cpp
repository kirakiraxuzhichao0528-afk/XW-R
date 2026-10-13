// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWRenderParamTable.h"
#include "Core/XWText.h"


// ============================================================================
// FXWRenderSettings
// ============================================================================

void FXWRenderSettings::ApplyTo(AXWMapRenderer& R) const
{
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
	return WaterPreset == O.WaterPreset && FMath::IsNearlyEqual(SeaBedDepth, O.SeaBedDepth)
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

#define XW_R_FLOAT(G, KEY, FIELD, MIN, MAX) \
		Add(G, TEXT(KEY), XWText::Get(TEXT("RenderParams." KEY)), EXWRenderParamKind::Float, \
			[](const FXWRenderSettings& S) { return S.FIELD; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = V; }, MIN, MAX)

#define XW_R_INT(G, KEY, FIELD, MIN, MAX) \
		Add(G, TEXT(KEY), XWText::Get(TEXT("RenderParams." KEY)), EXWRenderParamKind::Int, \
			[](const FXWRenderSettings& S) { return (float)S.FIELD; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = FMath::RoundToInt(V); }, MIN, MAX)

#define XW_R_BOOL(G, KEY, FIELD) \
		Add(G, TEXT(KEY), XWText::Get(TEXT("RenderParams." KEY)), EXWRenderParamKind::Bool, \
			[](const FXWRenderSettings& S) { return S.FIELD ? 1.0f : 0.0f; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = V > 0.5f; }, 0.0f, 1.0f)

		// 显示名沿用 AXWMapRenderer 面板上的 DisplayName（美术定稿里的叫法）
		// ⚠️ 2026-09-26：「起伏」一组七项移走（高度层与坡进模拟层，三项改成地图生成参数）
		{
			FXWRenderParamGroup& G = AddGroup(XWText::Get(TEXT("RenderParams.GroupWater")));
			Add(G, TEXT("WaterPreset"), XWText::Get(TEXT("RenderParams.WaterPreset")), EXWRenderParamKind::Enum,
				[](const FXWRenderSettings& S) { return (float)(int32)S.WaterPreset; },
				[](FXWRenderSettings& S, float V) { S.WaterPreset = (EXWWaterPreset)FMath::Clamp(FMath::RoundToInt(V), 0, 4); },
				0.0f, 4.0f,
				{ XWText::Get(TEXT("RenderParams.PresetLight")), XWText::Get(TEXT("RenderParams.PresetClassic")), XWText::Get(TEXT("RenderParams.PresetFantasy")),
				  XWText::Get(TEXT("RenderParams.PresetPirate")), XWText::Get(TEXT("RenderParams.PresetRetro")) });
			XW_R_FLOAT(G, "SeaBedDepth", SeaBedDepth, 5.0f, 1000.0f);
			XW_R_BOOL(G, "SeaBed", bSeaBed);
			XW_R_FLOAT(G, "WaterSurface", WaterSurfaceHeight, -100.0f, 0.0f);
			Add(G, TEXT("RiverMode"), XWText::Get(TEXT("RenderParams.RiverMode")), EXWRenderParamKind::Enum,
				[](const FXWRenderSettings& S) { return (float)(int32)S.RiverMode; },
				[](FXWRenderSettings& S, float V) { S.RiverMode = (EKayKitRiverMode)FMath::Clamp(FMath::RoundToInt(V), 0, 1); },
				0.0f, 1.0f,
				{ XWText::Get(TEXT("RenderParams.RiverOff")), XWText::Get(TEXT("RenderParams.RiverEdge")) });
			XW_R_FLOAT(G, "RiverWidth", RiverWidth, 2.0f, 90.0f);
			XW_R_FLOAT(G, "RiverFeather", RiverFeather, 0.0f, 40.0f);
			XW_R_BOOL(G, "RiverThrough", bRiverThroughStack);
			XW_R_FLOAT(G, "RiverDepth", RiverDepth, 2.0f, 120.0f);
			XW_R_FLOAT(G, "RiverDrop", RiverSurfaceDrop, 0.1f, 30.0f);
			XW_R_BOOL(G, "RiverVariant", bWaterUseRiverVariant);
		}
		{
			FXWRenderParamGroup& G = AddGroup(XWText::Get(TEXT("RenderParams.GroupDecor")));
			XW_R_BOOL(G, "Decorations", bDecorations);
			XW_R_INT(G, "FoliageMin", FoliageMin, 0.0f, 8.0f);
			XW_R_INT(G, "FoliageMax", FoliageMax, 0.0f, 8.0f);
			XW_R_INT(G, "Clouds", CloudSparsity, 0.0f, 200.0f);
		}
		{
			FXWRenderParamGroup& G = AddGroup(XWText::Get(TEXT("RenderParams.GroupTiles")));
			XW_R_FLOAT(G, "TileScale", TileScale, 0.7f, 1.05f);
			XW_R_BOOL(G, "WrapCopies", bDrawWrapCopies);
		}

#undef XW_R_FLOAT
#undef XW_R_INT
#undef XW_R_BOOL
	}
}

const TArray<FXWRenderParamGroup>& XWRenderParams::GetGroups()
{
	static TArray<FXWRenderParamGroup> Groups;
	static uint32 BuiltRevision = 0;
	// 标签是文字表里的字：重读表或切语言后重建（日语版 T-3）
	if (Groups.Num() == 0 || BuiltRevision != XWText::GetRevision())
	{
		Groups.Reset();
		BuildGroups(Groups);
		BuiltRevision = XWText::GetRevision();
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

