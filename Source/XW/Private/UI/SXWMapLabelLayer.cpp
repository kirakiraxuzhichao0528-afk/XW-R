// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWMapLabelLayer.h"
#include "Render/XWLambLook.h"

#include "Render/XWMapRenderer.h"
#include "UI/XWStyle.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWTheme.h"
#include "World/Alerts.h"
#include "World/OuterGods.h"
#include "World/Relations.h"
#include "World/YogAbilities.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/CityYields.h"
#include "World/Disasters.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/Family.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/XWWorld.h"
#include "World/ProductionQueue.h"
#include "World/YieldTypes.h"

#include "Brushes/SlateRoundedBoxBrush.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Core/XWText.h"

namespace
{
	/** 横幅浮在市中心顶面之上多高（世界单位） */
	constexpr float BannerWorldZ = 220.0f;
	/** 倒计时、飘字浮在格子顶面之上多高 */
	constexpr float LabelWorldZ = 120.0f;
	/** 一格在屏幕上窄于这个宽度就不画横幅（拉太远） */
	constexpr float MinHexScreenWidth = 22.0f;

	struct FLabelProjector
	{
		FMatrix ViewProjection;
		FIntRect ViewRect;
		FVector2D PixelToLocal;
		FVector2D LocalSize;

		bool Project(const FVector& World, FVector2f& Out) const
		{
			FVector2D Px;
			if (!FSceneView::ProjectWorldToScreen(World, ViewRect, ViewProjection, Px)) { return false; }
			Px = XWFisheye::RenderToDisplay(Px - FVector2D(ViewRect.Min), FVector2D(ViewRect.Size())) + FVector2D(ViewRect.Min);   // 鱼眼
			Out = FVector2f(Px.X * PixelToLocal.X, Px.Y * PixelToLocal.Y);
			return Out.X > -200.0f && Out.Y > -200.0f && Out.X < LocalSize.X + 200.0f && Out.Y < LocalSize.Y + 200.0f;
		}
	};

	void LabelBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, Color);
	}

	void LabelText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Pos, const FString& S, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font);
		FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(Pos)), S, Font, ESlateDrawEffect::None, Color);
	}

	FVector2f LabelMeasure(const FString& S, const FSlateFontInfo& Font)
	{
		return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font));
	}

	/** 受灾、交战的小圆标（照样张）：直径 20 的色圆，中间一个字；要描边的外面再套一圈亮色 */
	constexpr float MarkSize = 20.0f;
	const FLinearColor MarkFlood    = FLinearColor::FromSRGBColor(FColor(0x2F, 0x6F, 0xA8));
	const FLinearColor MarkDrought  = FLinearColor::FromSRGBColor(FColor(0xB0, 0x82, 0x2F));
	const FLinearColor MarkPlagueRing = FLinearColor::FromSRGBColor(FColor(0xA0, 0xD0, 0x60));
	/** 亲临、右键菜单的淡紫（样张 #c9b8ff） */
	const FLinearColor MenuViolet   = FLinearColor::FromSRGBColor(FColor(0xC9, 0xB8, 0xFF));

	void LabelMark(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& TopLeft, const FLinearColor& Color, const TCHAR* GlyphKey, bool bRing)
	{
		static const FSlateRoundedBoxBrush Circle(FLinearColor::White, MarkSize * 0.5f);
		static const FSlateRoundedBoxBrush Ring(FLinearColor::White, MarkSize * 0.5f + 2.0f);
		if (bRing) { FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(MarkSize + 4.0f, MarkSize + 4.0f), FSlateLayoutTransform(TopLeft - FVector2f(2.0f, 2.0f))), &Ring, ESlateDrawEffect::None, MarkPlagueRing); }
		FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2f(MarkSize, MarkSize), FSlateLayoutTransform(TopLeft)), &Circle, ESlateDrawEffect::None, Color);
		const FSlateFontInfo Font = FXWStyle::Font(EXWFontSize::Caption, true);
		const FString Glyph = XWText::Str(GlyphKey);
		const FVector2f Size = LabelMeasure(Glyph, Font);
		LabelText(Out, Layer + 2, G, TopLeft + FVector2f((MarkSize - Size.X) * 0.5f, (MarkSize - Size.Y) * 0.5f), Glyph, Font, XWColors::Paper);
	}

	/** 虚线框（工地） */
	void LabelDashedRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color)
	{
		const FVector2f Corners[5] = { Pos, Pos + FVector2f(Size.X, 0.0f), Pos + Size, Pos + FVector2f(0.0f, Size.Y), Pos };
		for (int32 E = 0; E < 4; ++E)
		{
			const FVector2f A = Corners[E], B = Corners[E + 1];
			const float Len = FVector2f::Distance(A, B);
			const FVector2f Dir = (B - A) / FMath::Max(1.0f, Len);
			for (float T = 0.0f; T < Len; T += 8.0f)
			{
				TArray<FVector2f> Seg = { A + Dir * T, A + Dir * FMath::Min(Len, T + 5.0f) };
				FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), MoveTemp(Seg), ESlateDrawEffect::None, Color, true, 2.0f);
			}
		}
	}

	/** 菱形（探索点）：转 45 度的方块，外面一圈描边色、里面一层底色 */
	void LabelDiamond(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Center, float Side, const FLinearColor& Edge, const FLinearColor& Fill)
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		const FSlateRenderTransform Rotate(FQuat2f(FMath::DegreesToRadians(45.0f)));
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Side, Side), FSlateLayoutTransform(Center - FVector2f(Side, Side) * 0.5f), Rotate, FVector2f(0.5f, 0.5f)), White, ESlateDrawEffect::None, Edge);
		const float Inner = Side - 4.0f;
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Inner, Inner), FSlateLayoutTransform(Center - FVector2f(Inner, Inner) * 0.5f), Rotate, FVector2f(0.5f, 0.5f)), White, ESlateDrawEffect::None, Fill);
		const float Dot = 6.0f;
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Dot, Dot), FSlateLayoutTransform(Center - FVector2f(Dot, Dot) * 0.5f), Rotate, FVector2f(0.5f, 0.5f)), White, ESlateDrawEffect::None, Edge);
	}
}
/** 城市横幅：本国与见过市中心的别国城；横幅右边的受灾、交战小圆标与警报红点。CachedProduction / CachedAt 是控件上每 0.5 秒重算的本国城生产力 */
static void PaintBanners(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FLabelProjector& P, const AXWMapRenderer* Renderer, const FXWWorld* World,
	const FXWMapLabels& L, const FCivilizationKnowledge* Knowledge, const FSlateFontInfo& NameFont, const FSlateFontInfo& SmallFont, int32 BoxLayer, int32 TextLayer,
	TMap<FCityHandle, float>& CachedProduction, double& CachedAt)
{
	const double Now = FPlatformTime::Seconds();
	if (CachedAt < 0.0 || Now - CachedAt > 0.5)   // 本国城的生产力：每 0.5 秒重算
	{
		CachedProduction.Reset();
		const FCivilization* Civ = World->GetEntities().FindCivilization(L.Viewer);
		TArray<FCityHandle> Own;
		World->GetCities().GetCitiesOf(L.Viewer, Own);
		for (FCityHandle H : Own)
		{
			const FYields Y = XWCityYields::ComputeCityYields(H, World->GetCities(), World->GetMap(), FYieldTable::GetPlaceholder(), World->GrowthParams, Civ ? &Civ->Progress : nullptr);
			CachedProduction.Add(H, Y.Get(EYieldType::Production));
		}
		CachedAt = Now;
	}
	TSet<FCityHandle> AlertCities;   // 本国城的警报（与常驻层警报同一读口 XWAlerts）
	{
		TArray<FAlertLine> Alerts;
		XWAlerts::Collect(*World, L.Viewer, Alerts);
		for (const FAlertLine& A : Alerts) { for (const FAlertItem& I : A.Items) { if (I.City.IsSet()) { AlertCities.Add(I.City); } } }
	}
	TArray<FCityHandle> Cities;
	World->GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World->GetCities().Find(H);
		if (!City || City->CenterTile == INDEX_NONE) { continue; }
		const bool bOwn = City->Civilization == L.Viewer;
		if (!bOwn && (!Knowledge || !Knowledge->IsExplored(City->CenterTile))) { continue; }   // 别国城：见过市中心才画
		FVector2f Anchor;
		if (!P.Project(Renderer->GetTileIconAnchor(City->CenterTile) + FVector(0.0f, 0.0f, BannerWorldZ), Anchor)) { continue; }

		// 记忆中的别国城（探索过、现在看不见）只写城名：人口是现在的真相，玩家不该知道
		const bool bRemembered = !bOwn && Knowledge && !Knowledge->IsVisible(City->CenterTile);
		const FString Title = bRemembered ? City->Name : FString::Printf(TEXT("%d  %s"), City->Citizens.Num(), *City->Name);
		FString Sub;
		float Progress = -1.0f;
		if (bOwn)
		{
			if (City->ProductionQueue.Num() > 0)
			{
				const FProductionItem& Item = City->ProductionQueue[0];
				const float Per = FMath::Max(0.1f, CachedProduction.FindRef(H));
				const int32 Turns = FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, Item.ProductionCost - Item.AccumulatedProduction) / Per));
				Sub = XWText::Fmt(TEXT("MapLabel.Building"), TEXT("Item"), FText::FromString(XWProduction::DescribeProduction(H, Item)), TEXT("Turns"), XWText::Int(Turns));
				Progress = Item.ProductionCost > 0.0f ? FMath::Clamp(Item.AccumulatedProduction / Item.ProductionCost, 0.0f, 1.0f) : 0.0f;
			}
			else { Sub = XWText::Str(TEXT("MapLabel.NothingBuilding")); }
		}
		const FVector2f TitleSize = LabelMeasure(Title, NameFont);
		const FVector2f SubSize = Sub.IsEmpty() ? FVector2f::ZeroVector : LabelMeasure(Sub, SmallFont);
		const float Width = FMath::Max(TitleSize.X, SubSize.X) + 24.0f;
		const float Height = TitleSize.Y + (Sub.IsEmpty() ? 0.0f : SubSize.Y + 2.0f) + (Progress >= 0.0f ? 5.0f : 0.0f) + 8.0f;
		const FVector2f Pos(Anchor.X - Width * 0.5f, Anchor.Y - Height);
		const bool bSelected = L.SelectedCity == H;
		if (bSelected) { LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, Pos - FVector2f(2.0f, 2.0f), FVector2f(Width + 4.0f, Height + 4.0f), XWColors::GoldHi); }
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, Pos, FVector2f(Width, Height), XWColors::InkPanel);
		const FColor CivColor = AXWMapRenderer::GetCivBorderColor(City->Civilization.Index);
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, Pos, FVector2f(5.0f, Height), bOwn ? XWColors::Gold : FLinearColor::FromSRGBColor(CivColor));
		LabelText(OutDrawElements, TextLayer, AllottedGeometry, Pos + FVector2f(14.0f, 4.0f), Title, NameFont, bOwn ? XWColors::GoldHi : XWColors::Paper);
		if (!Sub.IsEmpty()) { LabelText(OutDrawElements, TextLayer, AllottedGeometry, Pos + FVector2f(14.0f, 4.0f + TitleSize.Y + 2.0f), Sub, SmallFont, XWColors::Paper); }
		if (Progress >= 0.0f)
		{
			const FVector2f BarPos = Pos + FVector2f(14.0f, Height - 7.0f);
			const float BarW = Width - 24.0f;
			LabelBox(OutDrawElements, TextLayer, AllottedGeometry, BarPos, FVector2f(BarW, 3.0f), XWColors::GoldFaint);
			LabelBox(OutDrawElements, TextLayer + 1, AllottedGeometry, BarPos, FVector2f(BarW * Progress, 3.0f), XWColors::Gold);
		}
		L.BannerRects.Emplace(H, FSlateRect(Pos.X, Pos.Y, Pos.X + Width, Pos.Y + Height));

		// 受灾小圆标：横幅右边一排；记忆中的别国城不挂（现在闹不闹灾玩家不该知道）
		if (bRemembered) { continue; }
		float MarkX = Pos.X + Width + 4.0f;
		const float MarkY = Pos.Y + (Height - MarkSize) * 0.5f;
		auto Mark = [&](const FLinearColor& Color, const TCHAR* Key, bool bRing)
		{
			LabelMark(OutDrawElements, BoxLayer + 1, AllottedGeometry, FVector2f(MarkX, MarkY), Color, Key, bRing);
			MarkX += MarkSize + 4.0f;
		};
		const FCityDisaster* D = XWDisasters::Find(*World, H);
		if (!bOwn && XWRelations::IsAtWar(World->GetEntities(), L.Viewer, City->Civilization)) { Mark(XWTheme::Red, TEXT("UI.Overlay.Mark.War"), false); }   // 交战中最急，排最左（O2）
		if (D && D->LastFlood != INDEX_NONE && World->GetCurrentTurn() - D->LastFlood <= 1) { Mark(MarkFlood, TEXT("MapLabel.Mark.Flood"), World->GetCurrentTurn() - D->LastFlood == 0); }   // 洪水当回合结算：这一回合与上一回合泡过的都挂；今年新出的描边
		if (XWDisasters::IsDrought(*World, H)) { Mark(MarkDrought, TEXT("MapLabel.Mark.Drought"), false); }
		if (bOwn && AlertCities.Contains(H))   // 警报红点（与常驻层警报行同源，O1）
		{
			static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 5.0f);
			FSlateDrawElement::MakeBox(OutDrawElements, BoxLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(10.0f, 10.0f), FSlateLayoutTransform(Pos + FVector2f(Width - 6.0f, -4.0f))), &Dot, ESlateDrawEffect::None, XWTheme::Red);
		}
	}
}

/** 倒下的人头顶倒计时（犹格文明正看得见的格上） */
static void PaintDownedCountdowns(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FLabelProjector& P, const AXWMapRenderer* Renderer, const FXWWorld* World,
	const FCivilizationKnowledge* Knowledge, const FSlateFontInfo& SmallFont, int32 BoxLayer, int32 TextLayer)
{
	const int32 Limit = World->CombatParams.DownedDeathTurns;
	World->GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& Person)
	{
		if (Person.DownedTurn == INDEX_NONE || !Person.IsOnMap() || !Knowledge->IsVisible(Person.TileIndex)) { return; }
		FVector2f At;
		if (!P.Project(Renderer->GetTileIconAnchor(Person.TileIndex) + FVector(0.0f, 0.0f, LabelWorldZ), At)) { return; }
		const int32 Left = FMath::Max(0, Limit - (World->GetCurrentTurn() - Person.DownedTurn));
		const FString S = XWText::Fmt(TEXT("MapLabel.Downed"), TEXT("Turns"), XWText::Int(Left));
		const FVector2f Size = LabelMeasure(S, SmallFont);
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, At - FVector2f(Size.X * 0.5f + 6.0f, Size.Y + 4.0f), FVector2f(Size.X + 12.0f, Size.Y + 4.0f), XWColors::InkPanel);
		LabelText(OutDrawElements, TextLayer, AllottedGeometry, At - FVector2f(Size.X * 0.5f, Size.Y + 2.0f), S, SmallFont, XWColors::CinnabarHi);
	});
}

/** 工地：看得见的格上正在修改良的，虚线框 + 「改良名 · 在建 n / 3」 */
static void PaintWorkSites(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FLabelProjector& P, const AXWMapRenderer* Renderer, const FXWWorld* World,
	const FCivilizationKnowledge* Knowledge, const FSlateFontInfo& SmallFont, int32 BoxLayer, int32 TextLayer)
{
	const FName Quick = XWImprove::GetQuickWorkKind();
	for (const FErrand& E : World->Errands.List)
	{
		if (E.Status != EErrandStatus::Active || E.Kind == Quick || !XWImprove::IsTileWorkKind(E.Kind) || !Knowledge->IsVisible(E.TargetTile)) { continue; }
		FVector2f At;
		if (!P.Project(Renderer->GetTileIconAnchor(E.TargetTile), At)) { continue; }
		const FImprovementDef* Def = XWImprovements::Find(E.Goal);
		const int32 Stage = FMath::Clamp(FMath::FloorToInt(E.Progress / 100.0f * 3.0f) + 1, 1, 3);
		const FString S = XWText::Fmt(TEXT("MapLabel.Work"), TEXT("Item"), FText::FromString(Def ? Def->DisplayName : E.Goal.ToString()), TEXT("Stage"), XWText::Int(Stage));
		const FVector2f Box(44.0f, 30.0f);
		LabelDashedRect(OutDrawElements, BoxLayer, AllottedGeometry, At - Box * 0.5f, Box, XWColors::Gold);
		const FVector2f Size = LabelMeasure(S, SmallFont);
		const FVector2f TextPos = At + FVector2f(-Size.X * 0.5f, Box.Y * 0.5f + 3.0f);
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, TextPos - FVector2f(6.0f, 1.0f), Size + FVector2f(12.0f, 2.0f), XWColors::InkPanel);
		LabelText(OutDrawElements, TextLayer, AllottedGeometry, TextPos, S, SmallFont, XWColors::GoldHi);
	}
}

/** 探索点：本国发现了的探索点与落叶之地，菱形 + 种类、难度、谁在探 */
static void PaintExploreSites(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FLabelProjector& P, const AXWMapRenderer* Renderer, const FXWWorld* World,
	const FXWMapLabels& L, const FSlateFontInfo& SmallFont, int32 BoxLayer, int32 TextLayer)
{
	const FString Sep(TEXT(" · "));
	auto DrawSite = [&](int32 Tile, const FString& Text, bool bDone)
	{
		FVector2f At;
		if (!P.Project(Renderer->GetTileIconAnchor(Tile) + FVector(0.0f, 0.0f, LabelWorldZ * 0.5f), At)) { return; }
		const FLinearColor Edge = bDone ? XWColors::PaperDim : XWColors::Teal;
		const FVector2f Size = LabelMeasure(Text, SmallFont);
		FVector2f TextPos = At + FVector2f(-Size.X * 0.5f, 22.0f);
		for (const TPair<FCityHandle, FSlateRect>& R : L.BannerRects)   // 和城名牌重叠：标签与菱形挪到名牌下面（不然会盖住首都名牌）
		{
			const FSlateRect Me(TextPos.X - 8.0f, At.Y - 14.0f, TextPos.X + Size.X + 8.0f, TextPos.Y + Size.Y + 2.0f);
			if (FSlateRect::DoRectanglesIntersect(Me, R.Value)) { const float Down = static_cast<float>(R.Value.Bottom) + 18.0f - At.Y; At.Y += Down; TextPos.Y += Down; }
		}
		LabelDiamond(OutDrawElements, BoxLayer, AllottedGeometry, At, 24.0f, Edge, bDone ? XWColors::InkPanel : FLinearColor(0.004f, 0.012f, 0.011f, 0.8f));
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, TextPos - FVector2f(8.0f, 1.0f), Size + FVector2f(16.0f, 2.0f), XWColors::InkPanel);
		LabelText(OutDrawElements, TextLayer, AllottedGeometry, TextPos, Text, SmallFont, bDone ? XWColors::PaperDim : XWColors::Paper);
	};
	auto TeamOf = [&](FPersonHandle Leader) -> FString
	{
		const FPerson* Who = World->GetEntities().FindPerson(Leader);
		if (!Who) { return XWText::Str(TEXT("MapLabel.Site.Idle")); }
		if (Who->Civilization != L.Viewer) { return XWText::Str(TEXT("MapLabel.Site.OtherTeam")); }
		return XWText::Fmt(TEXT("MapLabel.Site.Team"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(*World, Leader)));
	};
	for (const FExploreSite& Site : World->Exploration.Sites)
	{
		if (!XWExploration::IsKnownBy(Site, L.Viewer)) { continue; }
		FString S = GetExploreSiteKindName(Site.Kind);
		if (Site.bDone) { DrawSite(Site.Tile, S + Sep + XWText::Str(TEXT("MapLabel.Site.Done")), true); continue; }
		S += Sep + XWText::Fmt(TEXT("MapLabel.Site.Difficulty"), TEXT("Level"), XWText::Int(Site.Difficulty));
		const FErrand* Team = Site.Errand != INDEX_NONE ? XWErrands::Find(*World, Site.Errand) : nullptr;
		S += Sep + (Team && Team->Status == EErrandStatus::Active ? TeamOf(Team->Leader) : XWText::Str(TEXT("MapLabel.Site.Idle")));
		DrawSite(Site.Tile, S, false);
	}
	for (const FLeafSite& Leaf : World->Exploration.Leaves)
	{
		const FItemInstance* MapItem = Leaf.Map.IsSet() ? World->Items.Find(Leaf.Map) : nullptr;
		const FCity* Holder = MapItem && MapItem->Where.Place == EItemPlace::City ? World->GetCities().Find(MapItem->Where.City) : nullptr;
		if (!Holder || Holder->Civilization != L.Viewer) { continue; }   // 落叶之地只在本国城里有宝图时标
		const FFallenLeafKindDef* Kind = XWExploration::FindLeafKind(Leaf.Kind);
		FString S = XWText::Str(TEXT("MapLabel.Site.Leaf"));
		if (Kind) { S += Sep + Kind->DisplayName; }
		S += Sep + XWText::Fmt(TEXT("MapLabel.Site.Difficulty"), TEXT("Level"), XWText::Int(Leaf.Difficulty));
		S += Sep + (Leaf.Explorer.IsSet() ? TeamOf(Leaf.Explorer) : XWText::Str(TEXT("MapLabel.Site.Idle")));
		DrawSite(Leaf.Tile, S, false);
	}
}

/** 地上的标、权能的标：活火山、外神征兆与落点、在地上的外神、无所不知的那一片、化身现身处 */
static void PaintGroundMarks(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FLabelProjector& P, const AXWMapRenderer* Renderer, const FXWWorld* World,
	const FCivilizationKnowledge* Knowledge, const FXWMapLabels& L, int32 BoxLayer, int32 TextLayer)
{
	const FSlateFontInfo MarkFont = XWTheme::Sans(XWTheme::ESize::ExtraSmall, true);
	auto GroundMark = [&](int32 Tile, const FString& Text, const FLinearColor& Edge, bool bDashed)
	{
		FVector2f At;
		if (Tile == INDEX_NONE || !P.Project(Renderer->GetTileIconAnchor(Tile) + FVector(0.0f, 0.0f, LabelWorldZ * 0.6f), At)) { return; }
		const FVector2f Box(36.0f, 26.0f);
		const FVector2f Size = LabelMeasure(Text, MarkFont);
		FVector2f TextPos = At + FVector2f(-Size.X * 0.5f, Box.Y * 0.5f + 3.0f);
		for (const TPair<FCityHandle, FSlateRect>& R : L.BannerRects)   // 和城名牌重叠（活火山就在城边）：标与字挪到名牌下面，不挡城名（同探索点）
		{
			const FSlateRect Me(FMath::Min(TextPos.X - 6.0f, At.X - Box.X * 0.5f), At.Y - Box.Y * 0.5f, FMath::Max(TextPos.X + Size.X + 6.0f, At.X + Box.X * 0.5f), TextPos.Y + Size.Y + 2.0f);
			if (FSlateRect::DoRectanglesIntersect(Me, R.Value)) { const float Down = static_cast<float>(R.Value.Bottom) + Box.Y * 0.5f + 4.0f - At.Y; At.Y += Down; TextPos.Y += Down; }
		}
		if (bDashed) { LabelDashedRect(OutDrawElements, BoxLayer, AllottedGeometry, At - Box * 0.5f, Box, Edge); }
		else { LabelDiamond(OutDrawElements, BoxLayer, AllottedGeometry, At, 22.0f, Edge, FLinearColor(0.02f, 0.01f, 0.03f, 0.85f)); }
		LabelBox(OutDrawElements, BoxLayer, AllottedGeometry, TextPos - FVector2f(6.0f, 1.0f), Size + FVector2f(12.0f, 2.0f), XWTheme::Panel);
		LabelText(OutDrawElements, TextLayer, AllottedGeometry, TextPos, Text, MarkFont, Edge);
	};
	for (const TPair<int32, int32>& V : World->Disasters.ActiveVolcanoes)   // O3 活火山（本国见过的格）
	{
		if (Knowledge && Knowledge->IsExplored(V.Key)) { GroundMark(V.Key, XWText::Str(TEXT("UI.Overlay.Volcano")), XWTheme::Red, false); }
	}
	const int32 Omen = XWOuterGods::GetOmenTile(*World);   // O4 外神的征兆与落点（虚线框）
	if (Omen != INDEX_NONE) { GroundMark(Omen, XWText::Str(TEXT("UI.Overlay.Omen")), XWTheme::GodLight, true); }
	TArray<FGodHandle> Awake;   // O5 在地上的外神
	XWOuterGods::GetAwakeOnEarth(*World, Awake);
	for (FGodHandle G : Awake)
	{
		const FGod* God = World->GetGods().Find(G);
		if (God && God->EarthTile != INDEX_NONE) { GroundMark(God->EarthTile, God->Name, XWTheme::God, false); }
	}
	if (World->YogAbilities.PresenceTile != INDEX_NONE) { GroundMark(World->YogAbilities.PresenceTile, XWText::Str(TEXT("UI.Overlay.Presence")), XWTheme::GodLight, true); }   // O10 无所不知的那一片
	if (const FPerson* Hero = World->GetEntities().FindPerson(World->GetProtagonist()); Hero && Hero->IsOnMap())   // O11 现身处：化身真身站在地图上
	{
		GroundMark(Hero->TileIndex, XWText::Str(TEXT("UI.Overlay.Avatar")), XWTheme::GodText, false);
	}
}

/** 地图右键菜单；返回画到的最上一层 */
static int32 PaintMenu(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FXWMapLabels& L, const FSlateFontInfo& SmallFont, int32 TextLayer, const FVector2D& LocalSize)
{
	L.MenuItemRects.Reset();
	if (L.MenuItems.Num() > 0)
	{
		const int32 MenuLayer = TextLayer + 3;
		const FSlateFontInfo ItemFont = FXWStyle::Font(EXWFontSize::Body);
		const FString Title = XWText::Str(TEXT("MapMenu.Title"));
		const FVector2f TitleSize = LabelMeasure(Title, SmallFont);
		const FVector2f HintSize = L.MenuHint.IsEmpty() ? FVector2f::ZeroVector : LabelMeasure(L.MenuHint, SmallFont);
		const float RowH = 34.0f, WhyH = 18.0f, PadX = 14.0f;
		float Width = FMath::Max(250.0f, HintSize.X + PadX * 2.0f);
		float Height = 6.0f + TitleSize.Y + 6.0f;
		for (const FXWMapMenuItem& It : L.MenuItems)
		{
			Width = FMath::Max(Width, LabelMeasure(It.Label, ItemFont).X + LabelMeasure(It.Note, SmallFont).X + PadX * 2.0f + 24.0f);
			Height += RowH + (!It.bEnabled && !It.Why.IsEmpty() ? WhyH : 0.0f);
		}
		Height += L.MenuHint.IsEmpty() ? 6.0f : HintSize.Y + 12.0f;
		FVector2f Pos = L.MenuAt + FVector2f(6.0f, 6.0f);   // 贴着鼠标右下，出了屏就翻到左上
		if (Pos.X + Width > LocalSize.X) { Pos.X = L.MenuAt.X - 6.0f - Width; }
		if (Pos.Y + Height > LocalSize.Y) { Pos.Y = L.MenuAt.Y - 6.0f - Height; }
		LabelBox(OutDrawElements, MenuLayer, AllottedGeometry, Pos, FVector2f(Width, Height), XWColors::InkDeep * FLinearColor(1.0f, 1.0f, 1.0f, 0.92f));
		LabelBox(OutDrawElements, MenuLayer, AllottedGeometry, Pos, FVector2f(Width, 2.0f), MenuViolet);
		LabelText(OutDrawElements, MenuLayer + 1, AllottedGeometry, Pos + FVector2f(PadX, 6.0f), Title, SmallFont, XWColors::PaperDim);
		const FVector2f Mouse = FVector2f(AllottedGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()));
		float Y = Pos.Y + 6.0f + TitleSize.Y + 6.0f;
		for (const FXWMapMenuItem& It : L.MenuItems)
		{
			const FSlateRect Row(Pos.X, Y, Pos.X + Width, Y + RowH);
			L.MenuItemRects.Add(Row);
			if (It.bEnabled && Row.ContainsPoint(FVector2D(Mouse))) { LabelBox(OutDrawElements, MenuLayer + 1, AllottedGeometry, FVector2f(Row.Left, Row.Top), FVector2f(Width, RowH), FLinearColor(MenuViolet.R, MenuViolet.G, MenuViolet.B, 0.15f)); }
			const FVector2f LabelSize = LabelMeasure(It.Label, ItemFont);
			LabelBox(OutDrawElements, MenuLayer + 1, AllottedGeometry, FVector2f(Pos.X + PadX, Y + RowH * 0.5f - 3.0f), FVector2f(6.0f, 6.0f), It.bEnabled ? MenuViolet : XWColors::PaperFaint);
			LabelText(OutDrawElements, MenuLayer + 2, AllottedGeometry, FVector2f(Pos.X + PadX + 16.0f, Y + (RowH - LabelSize.Y) * 0.5f), It.Label, ItemFont, It.bEnabled ? XWColors::Paper : XWColors::PaperDim);
			if (!It.Note.IsEmpty())
			{
				const FVector2f NoteSize = LabelMeasure(It.Note, SmallFont);
				LabelText(OutDrawElements, MenuLayer + 2, AllottedGeometry, FVector2f(Pos.X + Width - PadX - NoteSize.X, Y + (RowH - NoteSize.Y) * 0.5f), It.Note, SmallFont, XWColors::PaperDim);
			}
			Y += RowH;
			if (!It.bEnabled && !It.Why.IsEmpty())
			{
				LabelText(OutDrawElements, MenuLayer + 2, AllottedGeometry, FVector2f(Pos.X + PadX + 16.0f, Y - 4.0f), It.Why, SmallFont, XWColors::CinnabarHi);
				Y += WhyH;
			}
		}
		if (!L.MenuHint.IsEmpty())
		{
			LabelBox(OutDrawElements, MenuLayer + 1, AllottedGeometry, FVector2f(Pos.X + PadX, Y + 3.0f), FVector2f(Width - PadX * 2.0f, 1.0f), XWColors::PaperFaint);
			LabelText(OutDrawElements, MenuLayer + 2, AllottedGeometry, FVector2f(Pos.X + PadX, Y + 7.0f), L.MenuHint, SmallFont, XWColors::PaperDim);
		}
		return MenuLayer + 3;
	}
	return TextLayer + 3;
}


void SXWMapLabelLayer::Construct(const FArguments& InArgs)
{
	Part = InArgs._Part;
	RendererGetter = InArgs._RendererGetter;
	WorldGetter = InArgs._WorldGetter;
	Labels = InArgs._Labels;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SXWMapLabelLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const AXWMapRenderer* Renderer = RendererGetter ? RendererGetter() : nullptr;
	const FXWWorld* World = WorldGetter ? WorldGetter() : nullptr;
	if (!Labels.IsValid()) { return LayerId; }
	if (Part == EXWMapLabelPart::Banners) { Labels->BannerRects.Reset(); }
	if (!Renderer || !World || !World->IsValid() || Renderer->GetLastMapWidth() <= 0) { return LayerId; }

	UWorld* LevelWorld = Renderer->GetWorld();
	ULocalPlayer* LocalPlayer = LevelWorld ? LevelWorld->GetFirstLocalPlayerFromController() : nullptr;
	if (!LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport) { return LayerId; }
	FSceneViewProjectionData Projection;
	if (!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection)) { return LayerId; }
	const FIntPoint ViewportPx = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportPx.X <= 0 || ViewportPx.Y <= 0 || LocalSize.X <= 0.0) { return LayerId; }
	FLabelProjector P;
	P.ViewProjection = Projection.ComputeViewProjectionMatrix();
	P.ViewRect = Projection.GetConstrainedViewRect();
	P.PixelToLocal = FVector2D(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);
	P.LocalSize = LocalSize;

	const FXWMapLabels& L = *Labels;
	const FCivilizationKnowledge* Knowledge = L.Viewer.IsSet() ? World->GetKnowledge(L.Viewer) : nullptr;
	// 城名牌随 C3 界面同一个缩放（设计稿 1600 x 900 放进窗口）；第二行不小于 12（不然 1280 下只有 7 ~ 9 px）
	const float LabelScale = FMath::Clamp(SXWLayerHost::DesignScale(FVector2D(LocalSize)), 0.75f, 2.f);
	FSlateFontInfo NameFont = FXWStyle::Font(EXWFontSize::Body, true);
	FSlateFontInfo SmallFont = FXWStyle::Font(EXWFontSize::Caption);
	NameFont.Size = FMath::RoundToFloat(NameFont.Size * LabelScale);
	SmallFont.Size = FMath::Max(12.f, FMath::RoundToFloat(SmallFont.Size * LabelScale));
	const int32 BoxLayer = LayerId, TextLayer = LayerId + 1;

	// 拉太远就不画横幅：量一格在屏幕上多宽
	bool bBanners = true;
	{
		FVector2f A, B;
		const FVector Probe = Renderer->GetTileIconAnchor(0);
		if (P.Project(Probe, A) && P.Project(Probe + FVector(FMath::Sqrt(3.0f) * Renderer->HexRadius, 0.0f, 0.0f), B)) { bBanners = FMath::Abs(B.X - A.X) >= MinHexScreenWidth; }
	}

	// --- 城市横幅 ---
	if (Part == EXWMapLabelPart::Banners && bBanners && L.Viewer.IsSet())
	{
		PaintBanners(OutDrawElements, AllottedGeometry, P, Renderer, World, L, Knowledge, NameFont, SmallFont, BoxLayer, TextLayer, CachedProduction, CachedAt);
	}

	if (Part == EXWMapLabelPart::Banners) { return TextLayer + 3; }

	// --- 倒下的人头顶倒计时（犹格文明正看得见的格上） ---
	if (Knowledge)
	{
		PaintDownedCountdowns(OutDrawElements, AllottedGeometry, P, Renderer, World, Knowledge, SmallFont, BoxLayer, TextLayer);
	}

	// --- 工地：看得见的格上正在修改良的（`TileWork` 一种），虚线框 + 「改良名 · 在建 n / 3」 ---
	if (bBanners && Knowledge && (L.Lens == EXWLens::None || L.Lens == EXWLens::Improve))   // 工地：地图与改良透镜（O8、O16）
	{
		PaintWorkSites(OutDrawElements, AllottedGeometry, P, Renderer, World, Knowledge, SmallFont, BoxLayer, TextLayer);
	}

	// --- 探索点：本国发现了的，青色菱形 + 种类、难度、第几章、谁在探；探完的变灰。落叶之地只在本国城里有宝图时标 ---
	if (bBanners && L.Viewer.IsSet() && L.Lens == EXWLens::None)   // 探索点：只在地图透镜（O9、O18）
	{
		PaintExploreSites(OutDrawElements, AllottedGeometry, P, Renderer, World, L, SmallFont, BoxLayer, TextLayer);
	}

	// --- 地上的标、权能的标（样张 33）：只在地图透镜（没开别的透镜）时画 ---
	if (bBanners && L.Viewer.IsSet() && L.Lens == EXWLens::None)
	{
		PaintGroundMarks(OutDrawElements, AllottedGeometry, P, Renderer, World, Knowledge, L, BoxLayer, TextLayer);
	}

	// --- 飘字：往上飘、淡出 ---
	const double Now = FPlatformTime::Seconds();
	const FSlateFontInfo FloatFont = FXWStyle::Font(EXWFontSize::Subtitle, true);
	for (const FXWFloatText& F : L.Floats)
	{
		const float Age = static_cast<float>(Now - F.Start);
		if (Age < 0.0f || Age > FloatSeconds) { continue; }
		FVector2f At;
		if (!P.Project(Renderer->GetTileIconAnchor(F.Tile) + FVector(0.0f, 0.0f, LabelWorldZ), At)) { continue; }
		FLinearColor C = F.Color;
		C.A = 1.0f - Age / static_cast<float>(FloatSeconds);
		const FVector2f Size = LabelMeasure(F.Text, FloatFont);
		LabelText(OutDrawElements, TextLayer + 2, AllottedGeometry, At - FVector2f(Size.X * 0.5f, Size.Y + 40.0f * Age / static_cast<float>(FloatSeconds)), F.Text, FloatFont, C);
	}

	// --- 右键菜单（照样张）：标题一行、每项一行（右边小字是花费，点不了的灰掉、下面一行原因）、底下一行说明 ---
	return PaintMenu(OutDrawElements, AllottedGeometry, L, SmallFont, TextLayer, LocalSize);
}
