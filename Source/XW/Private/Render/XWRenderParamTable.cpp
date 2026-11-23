// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWRenderParamTable.h"
#include "Game/XWNewGameConfigIO.h"
#include "Game/XWSessionSubsystem.h"
#include "Dom/JsonObject.h"
#include "Core/XWText.h"


// ============================================================================
// FXWRenderSettings
// ============================================================================

void FXWRenderSettings::ApplyTo(AXWMapRenderer& R) const
{
	R.KayKitSeaBedDepth = SeaBedDepth;
	R.WaterDepth = WaterSurfaceHeight;

	R.bKayKitDecorations = bDecorations;
	R.KayKitFoliageMax = FoliageMax;
	R.KayKitCloudSparsity = CloudSparsity;

	R.bDrawWrapCopies = bDrawWrapCopies;
}

FXWRenderSettings FXWRenderSettings::FromRenderer(const AXWMapRenderer& R)
{
	FXWRenderSettings S;
	S.SeaBedDepth = R.KayKitSeaBedDepth;
	S.WaterSurfaceHeight = R.WaterDepth;

	S.bDecorations = R.bKayKitDecorations;
	S.FoliageMax = R.KayKitFoliageMax;
	S.CloudSparsity = R.KayKitCloudSparsity;

	S.bDrawWrapCopies = R.bDrawWrapCopies;
	return S;
}

bool FXWRenderSettings::operator==(const FXWRenderSettings& O) const
{
	return FMath::IsNearlyEqual(SeaBedDepth, O.SeaBedDepth)
		&& FMath::IsNearlyEqual(WaterSurfaceHeight, O.WaterSurfaceHeight)
		&& bDecorations == O.bDecorations && FoliageMax == O.FoliageMax
		&& CloudSparsity == O.CloudSparsity
		&& bDrawWrapCopies == O.bDrawWrapCopies;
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
			[](const FXWRenderSettings& S) { return static_cast<float>(S.FIELD); }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = FMath::RoundToInt(V); }, MIN, MAX)

#define XW_R_BOOL(G, KEY, FIELD) \
		Add(G, TEXT(KEY), XWText::Get(TEXT("RenderParams." KEY)), EXWRenderParamKind::Bool, \
			[](const FXWRenderSettings& S) { return S.FIELD ? 1.0f : 0.0f; }, \
			[](FXWRenderSettings& S, float V) { S.FIELD = V > 0.5f; }, 0.0f, 1.0f)

		// 显示名沿用 AXWMapRenderer 面板上的 DisplayName（美术定稿里的叫法）
		// 没有「起伏」组：高度层与坡在模拟层（地图生成参数）
		{
			// 没有水体风格、河流变体：卡通水 M_XWToonWater 整个替换这两项选的材质，用默认
			FXWRenderParamGroup& G = AddGroup(XWText::Get(TEXT("RenderParams.GroupWater")));
			XW_R_FLOAT(G, "SeaBedDepth", SeaBedDepth, 5.0f, 1000.0f);
			XW_R_FLOAT(G, "WaterSurface", WaterSurfaceHeight, -100.0f, 0.0f);
		}
		{
			FXWRenderParamGroup& G = AddGroup(XWText::Get(TEXT("RenderParams.GroupDecor")));
			XW_R_BOOL(G, "Decorations", bDecorations);
			// 没有植被上限：每格几棵由 MapDecor.csv 定，渲染器只看大于 0，1 ~ 8 一样；用默认
			XW_R_INT(G, "Clouds", CloudSparsity, 0.0f, 200.0f);
		}
		// 没有「地块」组（左右复制地图）：游戏走低模路径不画副本，打开反而让点格子错位

#undef XW_R_FLOAT
#undef XW_R_INT
#undef XW_R_BOOL
	}
}

const TArray<FXWRenderParamGroup>& XWRenderParams::GetGroups()
{
	static TArray<FXWRenderParamGroup> Groups;
	static uint32 BuiltRevision = 0;
	// 标签是文字表里的字：重读表或切语言后重建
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

// 开局设置里的美术参数（开局设置与存档不回头调美术参数表，由这里登记读写）
namespace
{
	void WriteRenderSection(const FXWNewGameConfig& Config, FJsonObject& Root)
	{
		TSharedRef<FJsonObject> Render = MakeShared<FJsonObject>();
		for (const FXWRenderParamGroup& Group : XWRenderParams::GetGroups())
		{
			for (const FXWRenderParamEntry& Entry : Group.Entries) { Render->SetNumberField(Entry.Key.ToString(), Entry.Get(Config.Render)); }
		}
		Root.SetObjectField(TEXT("Render"), Render);
	}

	void ReadRenderSection(const FJsonObject& Root, FXWNewGameConfig& InOutConfig)
	{
		const TSharedPtr<FJsonObject>* Render = nullptr;
		if (!Root.TryGetObjectField(TEXT("Render"), Render) || !Render) { return; }
		for (const FXWRenderParamGroup& Group : XWRenderParams::GetGroups())
		{
			for (const FXWRenderParamEntry& Entry : Group.Entries)
			{
				double Value = 0.0;
				if ((*Render)->TryGetNumberField(Entry.Key.ToString(), Value)) { Entry.Set(InOutConfig.Render, FMath::Clamp(static_cast<float>(Value), Entry.Min, Entry.Max)); }
			}
		}
	}

	FXWConfigSectionRegistrar GRenderSection(&WriteRenderSection, &ReadRenderSection);
}
