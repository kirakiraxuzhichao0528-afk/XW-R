// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWVoiceBubbles.h"
#include "Render/XWLambLook.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Core/XWText.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Render/XWMapRenderer.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
#include "UI/XWStyle.h"
#include "UnrealClient.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace
{
	/** 头顶多高（世界单位，格子顶面之上） */
	constexpr float VoiceHeadZ = 190.0f;
	constexpr float VoiceMaxTextWidth = 250.0f;
	constexpr float VoicePadX = 14.0f, VoicePadY = 8.0f, VoiceGap = 8.0f;
	/** 顶栏占掉的高度（层内坐标），气泡不压上去 */
	constexpr float VoiceTopReserve = 84.0f;
	constexpr float VoiceStagger = 0.18f, VoiceRise = 26.0f;

	const FLinearColor VoiceFill(0.043f, 0.027f, 0.035f, 0.9f);

	FVector2D VoiceMeasure(const FString& S, const FSlateFontInfo& Font)
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font);
	}

	/** 按宽度折行（中日文一字一断，够宽就换行） */
	void VoiceWrap(const FString& Text, const FSlateFontInfo& Font, float MaxWidth, TArray<FString>& Out)
	{
		FString Line;
		for (TCHAR Ch : Text)
		{
			const FString Try = Line + Ch;
			if (!Line.IsEmpty() && VoiceMeasure(Try, Font).X > MaxWidth) { Out.Add(Line); Line = FString(1, &Ch); }
			else { Line = Try; }
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
	}
}

void SXWVoiceBubbles::Construct(const FArguments& InArgs)
{
	RendererGetter = InArgs._RendererGetter;
	WorldGetter = InArgs._WorldGetter;
	CivGetter = InArgs._CivGetter;
	OnPick = InArgs._OnPick;
	// 爱慕粉、怨恨玫瑰、嫉妒紫、对王金、神青（界面风格的点缀色）
	const FLinearColor Tones[static_cast<int32>(ETone::Num)] = { XWColors::Pink, XWColors::Rose, XWColors::Violet, XWColors::Gold, XWColors::Teal };
	// 圆角框：底色取画框时传的颜色（笔刷自己的底色不管用），细边取笔刷的边色
	for (const FLinearColor& C : Tones) { ToneBrushes.Add(FSlateRoundedBoxBrush(FLinearColor::White, 14.0f, C, 1.0f)); }
	SetVisibility(EVisibility::HitTestInvisible);
}

void SXWVoiceBubbles::Clear()
{
	Bubbles.Reset();
	bPendingBurst = false;
	SetVisibility(EVisibility::HitTestInvisible);
}

void SXWVoiceBubbles::Pick(const FXWWorld& World, const TFunctionRef<bool(int32 Tile, FVector2D& OutLocal)>& Project) const
{
	Bubbles.Reset();
	const FCivilizationHandle Civ = CivGetter ? CivGetter() : FCivilizationHandle();
	const FCivilizationKnowledge* Knowledge = Civ.IsSet() ? World.GetKnowledge(Civ) : nullptr;
	struct FCand { FBubble B; float Heat = 0.0f; };
	TArray<FCand> Cands;
	auto Name = [&World](FPersonHandle H) { return FText::FromString(H.IsSet() ? XWFamily::GetDisplayName(World, H) : FString()); };
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
	{
		// 只算出城的人：站在地图上、看得见、没在办差事或外派工作
		if (!P.IsOnMap() || (Knowledge && !Knowledge->IsVisible(P.TileIndex))) { return; }
		if (XWErrands::IsBusy(World, H) || World.Errands.Walks.Contains(H)) { return; }
		FVector2D At;
		if (!Project(P.TileIndex, At)) { return; }
		FInnerView IV;
		if (!XWYogAbilities::GetInnerView(World, H, IV)) { return; }
		// 他心里最强的一项定语气与那句话（暂代：规则模板句；按 V 时现问大模型还没接）
		FCand C;
		C.Heat = -1.0f;
		FString Key = TEXT("Voice.Plain");
		FFormatNamedArguments Args;
		auto Consider = [&](float Heat, ETone Tone, const TCHAR* InKey, const TCHAR* ArgName, const FText& Arg)
		{
			if (Heat <= C.Heat) { return; }
			C.Heat = Heat; C.B.Tone = Tone; Key = InKey;
			Args.Reset();
			if (ArgName) { Args.Add(ArgName, Arg); }
		};
		if (IV.Love.IsSet()) { Consider(IV.LoveValue, ETone::Love, TEXT("Voice.Love"), TEXT("Name"), Name(IV.Love)); }
		if (IV.Grudge.IsSet()) { Consider(IV.GrudgeValue, ETone::Grudge, TEXT("Voice.Grudge"), TEXT("Name"), Name(IV.Grudge)); }
		if (IV.Envy.IsSet()) { Consider(IV.EnvyValue, ETone::Envy, TEXT("Voice.Envy"), TEXT("Name"), Name(IV.Envy)); }
		Consider(FMath::Abs(IV.KingAffection) * 0.8f, ETone::King, IV.KingAffection >= 0.0f ? TEXT("Voice.KingWarm") : TEXT("Voice.KingCold"), nullptr, FText::GetEmpty());
		if (IV.Belief.IsSet())
		{
			const FGod* God = World.GetGods().Find(IV.Belief);
			Consider(IV.Faith * 0.5f, ETone::God, TEXT("Voice.Faith"), TEXT("God"), FText::FromString(God ? God->Name : FString()));
		}
		C.B.Person = H;
		C.B.Tile = P.TileIndex;
		C.B.Who = XWFamily::GetDisplayName(World, H);
		C.B.Text = FText::Format(XWText::Get(*Key), Args).ToString();
		Cands.Add(MoveTemp(C));
	});
	Cands.Sort([](const FCand& A, const FCand& B) { return A.Heat > B.Heat; });
	const double Now = FPlatformTime::Seconds();
	TMap<int32, int32> PerTile;
	for (int32 I = 0; I < Cands.Num() && I < MaxBubbles; ++I)
	{
		FBubble B = MoveTemp(Cands[I].B);
		B.Slot = PerTile.FindOrAdd(B.Tile)++;
		B.Start = Now + I * VoiceStagger;
		Bubbles.Add(MoveTemp(B));
	}
}

int32 SXWVoiceBubbles::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bPendingBurst && Bubbles.Num() == 0) { return LayerId; }
	const AXWMapRenderer* Renderer = RendererGetter ? RendererGetter() : nullptr;
	const FXWWorld* World = WorldGetter ? WorldGetter() : nullptr;
	if (!Renderer || !World || Renderer->GetLastMapWidth() <= 0) { return LayerId; }
	UWorld* LevelWorld = Renderer->GetWorld();
	ULocalPlayer* LocalPlayer = LevelWorld ? LevelWorld->GetFirstLocalPlayerFromController() : nullptr;
	if (!LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport) { return LayerId; }
	FSceneViewProjectionData Projection;
	if (!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection)) { return LayerId; }
	const FIntPoint ViewportPx = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportPx.X <= 0 || ViewportPx.Y <= 0 || LocalSize.X <= 0.0) { return LayerId; }
	const FMatrix ViewProjection = Projection.ComputeViewProjectionMatrix();
	const FIntRect ViewRect = Projection.GetConstrainedViewRect();
	const FVector2D PixelToLocal(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);
	auto ProjectTile = [&](int32 Tile, FVector2D& Out) -> bool
	{
		FVector2D Px;
		if (!FSceneView::ProjectWorldToScreen(Renderer->GetTileIconAnchor(Tile) + FVector(0.0, 0.0, VoiceHeadZ), ViewRect, ViewProjection, Px)) { return false; }
		Px = XWFisheye::RenderToDisplay(Px - FVector2D(ViewRect.Min), FVector2D(ViewRect.Size())) + FVector2D(ViewRect.Min);   // 鱼眼
		Out = Px * PixelToLocal;
		return Out.X > 40.0 && Out.X < LocalSize.X - 40.0 && Out.Y > VoiceTopReserve + 30.0 && Out.Y < LocalSize.Y - 40.0;
	};

	if (bPendingBurst)
	{
		bPendingBurst = false;
		Pick(*World, ProjectTile);
	}

	const FSlateFontInfo WhoFont = FXWStyle::Font(EXWFontSize::Caption);
	const FSlateFontInfo TextFont = FXWStyle::Font(EXWFontSize::Body);
	const float LineH = VoiceMeasure(TEXT("Ag"), TextFont).Y;
	const float WhoH = VoiceMeasure(TEXT("Ag"), WhoFont).Y;
	const double Now = FPlatformTime::Seconds();
	const FVector2D Cursor = AllottedGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
	const FLinearColor ToneColors[static_cast<int32>(ETone::Num)] = { XWColors::Pink, XWColors::Rose, XWColors::Violet, XWColors::Gold, XWColors::Teal };

	// 从下往上摆：撞到已摆好的就往上挪；顶上不压顶栏
	TArray<int32> Order;
	TArray<FVector2D> Anchor;
	Anchor.SetNum(Bubbles.Num());
	for (int32 I = 0; I < Bubbles.Num(); ++I)
	{
		FBubble& B = Bubbles[I];
		if (B.Lines.Num() == 0) { VoiceWrap(B.Text, TextFont, VoiceMaxTextWidth, B.Lines); }
		if (!ProjectTile(B.Tile, Anchor[I])) { Anchor[I] = FVector2D(-9999.0, -9999.0); continue; }
		Anchor[I].X += B.Slot * 24.0;
		Order.Add(I);
	}
	Order.Sort([&Anchor](int32 A, int32 B) { return Anchor[A].Y > Anchor[B].Y; });
	TArray<FSlateRect> Placed;
	for (int32 I : Order)
	{
		FBubble& B = Bubbles[I];
		// 一直挂着（设置「心声气泡：一直」）：飘到三成处停住、不淡去，下一阵来了才换
		const float T = bPersistent ? FMath::Min(static_cast<float>(Now - B.Start), LifeSeconds * 0.3f) : static_cast<float>(Now - B.Start);
		if (T < 0.0f || T > LifeSeconds) { B.Rect = FSlateRect(); continue; }
		float W = VoiceMeasure(B.Who, WhoFont).X;
		for (const FString& L : B.Lines) { W = FMath::Max(W, static_cast<float>(VoiceMeasure(L, TextFont).X)); }
		const FVector2D Size(W + VoicePadX * 2.0f, WhoH + LineH * B.Lines.Num() + VoicePadY * 2.0f + 2.0f);
		const float Rise = VoiceRise * T / LifeSeconds;
		FVector2D Pos(Anchor[I].X - Size.X * 0.5, FMath::Max(Anchor[I].Y - Size.Y - Rise, static_cast<double>(VoiceTopReserve)));
		for (int32 Pass = 0; Pass < 6; ++Pass)
		{
			const FSlateRect Me(Pos, Pos + Size);
			const FSlateRect* Hit = Placed.FindByPredicate([&Me](const FSlateRect& R) { return FSlateRect::DoRectanglesIntersect(R.ExtendBy(VoiceGap * 0.5f), Me); });
			if (!Hit) { break; }
			Pos.Y = Hit->Top - Size.Y - VoiceGap;
			if (Pos.Y < VoiceTopReserve) { Pos.Y = Hit->Top; Pos.X = Hit->Right + VoiceGap; }
		}
		B.Rect = FSlateRect(Pos, Pos + Size);
		Placed.Add(B.Rect);

		float Alpha = FMath::Min(1.0f, T / 0.4f) * (bPersistent ? 1.0f : FMath::Clamp((LifeSeconds - T) / 1.0f, 0.0f, 1.0f));
		if (B.Rect.ContainsPoint(Cursor)) { Alpha *= 0.25f; }   // 移上去变淡，看得到下面
		const FLinearColor Tone = ToneColors[static_cast<int32>(B.Tone)];
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Pos))),
			&ToneBrushes[static_cast<int32>(B.Tone)], ESlateDrawEffect::None, VoiceFill.CopyWithNewOpacity(VoiceFill.A * Alpha));
		FVector2f Cur(static_cast<float>(Pos.X) + VoicePadX, static_cast<float>(Pos.Y) + VoicePadY);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(W, WhoH), FSlateLayoutTransform(Cur)),
			B.Who, WhoFont, ESlateDrawEffect::None, Tone.CopyWithNewOpacity(Alpha));
		Cur.Y += WhoH + 2.0f;
		for (const FString& L : B.Lines)
		{
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(W, LineH), FSlateLayoutTransform(Cur)),
				L, TextFont, ESlateDrawEffect::None, XWColors::Paper.CopyWithNewOpacity(Alpha));
			Cur.Y += LineH;
		}
	}
	return LayerId + 2;
}

void SXWVoiceBubbles::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const double Now = FPlatformTime::Seconds();
	if (!bPersistent) { Bubbles.RemoveAll([Now](const FBubble& B) { return Now - B.Start > LifeSeconds; }); }
	// 在气泡上才接鼠标（点了选人）；别处整层不接，地图照常点
	bool bOver = false;
	if (Bubbles.Num() > 0 && FSlateApplication::IsInitialized())
	{
		const FVector2D Cursor = AllottedGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
		for (const FBubble& B : Bubbles) { if (B.Rect.ContainsPoint(Cursor)) { bOver = true; break; } }
	}
	SetVisibility(bOver ? EVisibility::Visible : EVisibility::HitTestInvisible);
}

FReply SXWVoiceBubbles::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	for (const FBubble& B : Bubbles)
	{
		if (B.Rect.ContainsPoint(Local))
		{
			if (OnPick) { OnPick(B.Person); }
			return FReply::Handled();
		}
	}
	return FReply::Unhandled();
}
