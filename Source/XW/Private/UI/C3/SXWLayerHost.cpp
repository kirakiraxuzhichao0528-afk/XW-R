// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWLayerHost.h"
#include "Widgets/SWindow.h"

#include "UI/C3/XWTheme.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Styling/CoreStyle.h"

namespace XWC3Host
{
	TSharedPtr<SXWLayerHost>& Instance() { static TSharedPtr<SXWLayerHost> H; return H; }
	constexpr int32 ZOrder = 1000;          // 旧界面最高的 HUD 在几十；新层压在它们上面
	constexpr float DesignHeight = 900.f;   // 设计分辨率 1600 x 900：整块缩放进窗口（DesignScale）
	constexpr float DesignWidth = 1600.f;
	constexpr double TipGrace = 0.15;       // 鼠标离开来源与提示多久收起
	constexpr double PinAfter = 1.5;        // 停在提示上多久钉住（第六节 P12）

	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	const FSlateBrush* None() { return FCoreStyle::Get().GetBrush("NoBrush"); }
}

void SXWLayerHost::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::SelfHitTestInvisible);
	// 各层都放进居中的 1600 x 900 设计框（窗口不是 16:9 时上下或左右留边，各层不各自贴窗口边）；压暗铺整个窗口
	auto Framed = [](const TSharedRef<SWidget>& Content)
	{
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::SelfHitTestInvisible)
			[SNew(SBox).WidthOverride(XWC3Host::DesignWidth).HeightOverride(XWC3Host::DesignHeight).Visibility(EVisibility::SelfHitTestInvisible)[Content]];
	};
	auto DimBorder = []() { return SNew(SBorder).BorderImage(XWC3Host::White()).BorderBackgroundColor(XWTheme::Dark).Visibility(EVisibility::Collapsed); };
	TSharedRef<SOverlay> Root = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible);
	Root->AddSlot()[SAssignNew(MapDim, SBorder).BorderImage(XWC3Host::White()).BorderBackgroundColor(XWTheme::Dark).Visibility(EVisibility::Collapsed)];   // 面板层：只压地图，在常驻层下面
	for (int32 I = 0; I < static_cast<int32>(ELayer::Modal); ++I)
	{
		if (I > 0 && I != static_cast<int32>(ELayer::Panel)) { Root->AddSlot()[SAssignNew(Dims[I], SBorder).BorderImage(XWC3Host::White()).BorderBackgroundColor(XWTheme::Dark).Visibility(EVisibility::Collapsed)]; }
		Root->AddSlot()[Framed(SAssignNew(Layers[I], SOverlay).Visibility(EVisibility::SelfHitTestInvisible))];
	}
	Root->AddSlot()
	[
		SAssignNew(ModalRoot, SOverlay).Visibility(EVisibility::Collapsed)
		+ SOverlay::Slot()[SNew(SBorder).BorderImage(XWC3Host::White()).BorderBackgroundColor(XWTheme::Dark)]   // 压暗，吃掉点击
		+ SOverlay::Slot()[Framed(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SAssignNew(Layers[static_cast<int32>(ELayer::Modal)], SOverlay)])]
	];
	Root->AddSlot()[SAssignNew(TipCanvas, SCanvas).Visibility(EVisibility::SelfHitTestInvisible)];
	Root->AddSlot()[SAssignNew(MenuRoot, SOverlay).Visibility(EVisibility::Collapsed)];

	ChildSlot
	[
		SAssignNew(Scaler, SDPIScaler)
		.DPIScale_Lambda([this]() { return DPIScale; })
		[
			Root
		]
	];
}

bool SXWLayerHost::IsCovered() const
{
	for (int32 I = 1; I <= 3; ++I)   // 整页、面板、弹卡；贴着地图的（不压暗的）不算
	{
		if (Stacks[I].Num() == 0) { continue; }
		const SWidget* Top = &Stacks[I].Last().Get();
		if (!NoDim.ContainsByPredicate([Top](const TWeakPtr<SWidget>& W) { return W.Pin().Get() == Top; })) { return true; }
	}
	return false;
}

float SXWLayerHost::DesignScale(const FVector2D& Size)
{
	// 设计稿 1600 x 900 整块放得下：横屏按高、窄高窗口按宽（只按高的话窄高窗口两边被裁、面板偏到左下）
	if (Size.X <= 1.0 || Size.Y <= 1.0) { return 1.f; }
	return static_cast<float>(FMath::Min(Size.Y / XWC3Host::DesignHeight, Size.X / XWC3Host::DesignWidth));
}

TSharedPtr<SXWLayerHost> SXWLayerHost::Get(bool bCreate)
{
	TSharedPtr<SXWLayerHost>& H = XWC3Host::Instance();
	if (H.IsValid() && !H->IsParentValid()) { H.Reset(); }   // 换地图时视口内容被清掉了
	if (!H.IsValid() && bCreate && GEngine && GEngine->GameViewport)
	{
		H = SNew(SXWLayerHost);
		GEngine->GameViewport->AddViewportWidgetContent(H.ToSharedRef(), XWC3Host::ZOrder);
		if (TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow())   // 窗口最小 1280 x 720（不做竖屏，字不会小到看不清）
		{
			Win->SetSizeLimits(FWindowSizeLimits().SetMinWidth(1280.f).SetMinHeight(720.f));
		}
	}
	return H;
}

void SXWLayerHost::Remove()
{
	TSharedPtr<SXWLayerHost>& H = XWC3Host::Instance();
	if (H.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(H.ToSharedRef()); }
	H.Reset();
}

void SXWLayerHost::Push(ELayer Layer, const TSharedRef<SWidget>& Widget, bool bDim, bool bOpaque)
{
	NoDim.RemoveAll([](const TWeakPtr<SWidget>& W) { return !W.IsValid(); });
	Opaque.RemoveAll([](const TWeakPtr<SWidget>& W) { return !W.IsValid(); });
	if (!bDim) { NoDim.Add(Widget); }
	if (bOpaque) { Opaque.Add(Widget); }
	if (Layer == ELayer::Modal) { Stacks[static_cast<int32>(Layer)].Reset(); }
	Stacks[static_cast<int32>(Layer)].Add(Widget);
	Rebuild(Layer);
	TakeFocus();
}

bool SXWLayerHost::Pop(ELayer Layer)
{
	TArray<TSharedRef<SWidget>>& S = Stacks[static_cast<int32>(Layer)];
	if (S.Num() == 0) { return false; }
	S.Pop();
	Rebuild(Layer);
	TakeFocus();
	return true;
}

bool SXWLayerHost::Remove(ELayer Layer, const TSharedPtr<SWidget>& Widget)
{
	if (!Widget.IsValid()) { return false; }
	TArray<TSharedRef<SWidget>>& S = Stacks[static_cast<int32>(Layer)];
	const int32 N = S.RemoveAll([&Widget](const TSharedRef<SWidget>& W) { return &W.Get() == Widget.Get(); });
	if (N == 0) { return false; }
	Rebuild(Layer);
	TakeFocus();
	return true;
}

bool SXWLayerHost::Contains(ELayer Layer, const TSharedPtr<SWidget>& Widget) const
{
	return Widget.IsValid() && Stacks[static_cast<int32>(Layer)].ContainsByPredicate([&Widget](const TSharedRef<SWidget>& W) { return &W.Get() == Widget.Get(); });
}

bool SXWLayerHost::CloseTop()
{
	if (MenuRoot->GetVisibility() != EVisibility::Collapsed) { CloseMenu(); return true; }
	if (Tips[0].Widget.IsValid()) { CloseTips(Tips[1].Widget.IsValid() ? 2 : 1); return true; }
	EscKeep.RemoveAll([](const TWeakPtr<SWidget>& W) { return !W.IsValid(); });
	for (ELayer L : { ELayer::Modal, ELayer::Card, ELayer::Panel, ELayer::Page })   // 常驻层（HUD）不关：主界面空着按 Esc 不能把 HUD 关没
	{
		const TArray<TSharedRef<SWidget>>& S = Stacks[static_cast<int32>(L)];
		if (S.Num() > 0 && EscKeep.ContainsByPredicate([&S](const TWeakPtr<SWidget>& W) { return W.Pin().Get() == &S.Last().Get(); })) { return false; }   // 临世外壳：Esc 不把它关掉（关了人还在临世里、屏上只剩地图）
		if (Pop(L)) { return true; }
	}
	return false;
}

void SXWLayerHost::ClearAll()
{
	CloseMenu();
	CloseTips(1);
	for (int32 I = 1; I < 5; ++I) { Stacks[I].Reset(); Rebuild(static_cast<ELayer>(I)); }   // 常驻层（0）留着：新常驻层不随外壳打开清掉
}

void SXWLayerHost::Rebuild(ELayer Layer)
{
	const int32 I = static_cast<int32>(Layer);
	Layers[I]->ClearChildren();
	const TArray<TSharedRef<SWidget>>& S = Stacks[I];
	if (Layer == ELayer::Resident)
	{
		for (const TSharedRef<SWidget>& W : S) { Layers[I]->AddSlot()[W]; }
	}
	else if (S.Num() > 0)
	{
		Layers[I]->AddSlot()[S.Last()];   // 栈：只显示最上面一页
	}
	// 压暗（P19）：面板层只压地图（在常驻层下面）；整页、弹卡压整屏；主菜单、结局铺不透明底。只压暗、不吃点击
	if (Layer != ELayer::Resident && Layer != ELayer::Modal)
	{
		const SWidget* Top = S.Num() > 0 ? &S.Last().Get() : nullptr;
		auto In = [Top](const TArray<TWeakPtr<SWidget>>& A) { return Top && A.ContainsByPredicate([Top](const TWeakPtr<SWidget>& W) { return W.Pin().Get() == Top; }); };
		const bool bDim = Top && !In(NoDim);
		const bool bSolid = Top && In(Opaque);
		TSharedPtr<SBorder> D = Layer == ELayer::Panel ? MapDim : Dims[I];
		if (D.IsValid())
		{
			D->SetBorderBackgroundColor(bSolid ? XWTheme::Ink : XWTheme::Dark);
			D->SetVisibility(bDim ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
		}
	}
	if (Layer == ELayer::Modal) { ModalRoot->SetVisibility(S.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed); }
}

void SXWLayerHost::TakeFocus()
{
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::SetDirectly); }
}

FReply SXWLayerHost::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
	for (ELayer L : { ELayer::Modal, ELayer::Card, ELayer::Page })
	{
		const TArray<TSharedRef<SWidget>>& S = Stacks[static_cast<int32>(L)];
		if (S.Num() == 0) { continue; }
		const SWidget* Top = &S.Last().Get();
		const bool bOnMap = L != ELayer::Modal && NoDim.ContainsByPredicate([Top](const TWeakPtr<SWidget>& W) { return W.Pin().Get() == Top; });   // 贴着地图的（选首都、万门归一选片……）要点地图
		if (bOnMap) { return FReply::Unhandled(); }
		TakeFocus();
		return FReply::Handled();
	}
	// 面板层（人物面板这类侧边面板）：点在面板范围里的空白处也接住，不漏到视口、焦点不跟去；点在面板外照常点地图
	const TArray<TSharedRef<SWidget>>& P = Stacks[static_cast<int32>(ELayer::Panel)];
	if (P.Num() > 0 && P.Last()->GetTickSpaceGeometry().IsUnderLocation(E.GetScreenSpacePosition()))
	{
		TakeFocus();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SXWLayerHost::OnKeyDown(const FGeometry& Geo, const FKeyEvent& E)
{
	// 菜单、钉住的提示先关；没钉住的悬停提示顺手收起、Esc 照常往下交（鼠标还停在词上，只关提示它马上又弹回来，面板就永远关不掉）
	// 再让最上面那一页自己处理（外壳的 Enter、上下键，子页里 Esc 回入口），它不要再按层关
	if (E.GetKey() == EKeys::Escape)
	{
		const bool bPinnedTip = (Tips[0].Widget.IsValid() && Tips[0].bPinned) || (Tips[1].Widget.IsValid() && Tips[1].bPinned);
		if (MenuRoot->GetVisibility() != EVisibility::Collapsed || bPinnedTip) { CloseTop(); return FReply::Handled(); }
		if (Tips[0].Widget.IsValid()) { CloseTips(1); }
	}
	for (ELayer L : { ELayer::Modal, ELayer::Card, ELayer::Panel, ELayer::Page })
	{
		if (Stacks[static_cast<int32>(L)].Num() == 0) { continue; }
		const TSharedRef<SWidget> Top = Stacks[static_cast<int32>(L)].Last();
		KeyPass.RemoveAll([](const TWeakPtr<SWidget>& W) { return !W.IsValid(); });
		if (KeyPass.ContainsByPredicate([&Top](const TWeakPtr<SWidget>& W) { return W.Pin().Get() == &Top.Get(); })) { continue; }   // 小提示卡开着：键照样交给下面那一页
		const FReply R = Top->OnKeyDown(Top->GetTickSpaceGeometry(), E);
		if (R.IsEventHandled()) { return R; }
		break;
	}
	if (E.GetKey() == EKeys::Escape && CloseTop()) { return FReply::Handled(); }
	return FReply::Unhandled();
}

FVector2D SXWLayerHost::ToLocal(const FVector2D& Abs) const
{
	return FVector2D(TipCanvas->GetTickSpaceGeometry().AbsoluteToLocal(Abs));
}

// --- 提示层 ------------------------------------------------------------------

void SXWLayerHost::ShowTip(int32 Level, const TSharedRef<SWidget>& Tip, const FGeometry& Anchor, const TWeakPtr<SWidget>& Source)
{
	const int32 I = FMath::Clamp(Level, 1, 2) - 1;
	CloseTips(Level);
	if (I == 0) { CloseTips(1); }
	// 包一层：中键钉住 / 取消，右键关掉这一层
	TSharedRef<SWidget> Wrapped = SNew(SBorder)
		.BorderImage(XWC3Host::None())
		.Padding(0.f)
		.OnMouseButtonDown_Lambda([this, Level](const FGeometry&, const FPointerEvent& E)
		{
			if (E.GetEffectingButton() == EKeys::MiddleMouseButton) { SetPinned(Level, !IsPinned(Level)); return FReply::Handled(); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton) { CloseTips(Level); return FReply::Handled(); }
			return FReply::Handled();
		})
		[Tip];
	FTip& T = Tips[I];
	T.Widget = Wrapped;
	T.Source = Source;
	T.bPinned = false;
	T.Shown = FSlateApplication::Get().GetCurrentTime();
	T.LastInside = T.Shown;

	// 贴在来源下面正中；放不下就放上面，左右夹在屏里
	Wrapped->SlatePrepass(1.0f);
	const FVector2D Sz = Wrapped->GetDesiredSize();
	const FVector2D Bottom = ToLocal(Anchor.LocalToAbsolute(FVector2D(Anchor.GetLocalSize().X * 0.5, Anchor.GetLocalSize().Y)));
	const FVector2D Top = ToLocal(Anchor.LocalToAbsolute(FVector2D(Anchor.GetLocalSize().X * 0.5, 0.0)));
	const FVector2D Area = TipCanvas->GetTickSpaceGeometry().GetLocalSize();
	FVector2D Pos(Bottom.X - Sz.X * 0.5, Bottom.Y + 8.0);
	if (Pos.Y + Sz.Y > Area.Y - 8.0) { Pos.Y = Top.Y - Sz.Y - 8.0; }
	Pos.X = FMath::Clamp(Pos.X, 8.0, FMath::Max(8.0, Area.X - Sz.X - 8.0));
	TipCanvas->AddSlot().Position(Pos).Size(Sz)[Wrapped];
}

void SXWLayerHost::CloseTips(int32 FromLevel)
{
	for (int32 L = 2; L >= FMath::Max(1, FromLevel); --L)
	{
		FTip& T = Tips[L - 1];
		if (T.Widget.IsValid()) { TipCanvas->RemoveSlot(T.Widget.ToSharedRef()); }
		T = FTip();
	}
}

void SXWLayerHost::SetPinned(int32 Level, bool bPinned)
{
	if (Level >= 1 && Level <= 2 && Tips[Level - 1].Widget.IsValid()) { Tips[Level - 1].bPinned = bPinned; }
}

bool SXWLayerHost::IsPinned(int32 Level) const
{
	return Level >= 1 && Level <= 2 && Tips[Level - 1].bPinned;
}

TSharedPtr<SWidget> SXWLayerHost::GetTip(int32 Level) const
{
	return Level >= 1 && Level <= 2 ? Tips[Level - 1].Widget : nullptr;
}

void SXWLayerHost::ShowMenu(const TSharedRef<SWidget>& Menu, const FVector2D& ScreenPos)
{
	CloseTips(1);
	MenuRoot->ClearChildren();
	TSharedRef<SCanvas> Canvas = SNew(SCanvas);
	Menu->SlatePrepass(1.0f);
	const FVector2D Sz = Menu->GetDesiredSize();
	const FVector2D Area = TipCanvas->GetTickSpaceGeometry().GetLocalSize();
	const FVector2D At = ToLocal(ScreenPos);
	FVector2D Pos = At + FVector2D(-Sz.X * 0.5, 10.0);   // 小舌指着鼠标
	Pos.X = FMath::Clamp(Pos.X, 8.0, FMath::Max(8.0, Area.X - Sz.X - 8.0));
	if (Pos.Y + Sz.Y > Area.Y - 8.0) { Pos.Y = FMath::Max(8.0, At.Y - Sz.Y - 10.0); }   // 下面放不下就翻到上面
	Canvas->AddSlot().Position(Pos).Size(Sz)[Menu];
	MenuRoot->AddSlot()
	[
		SNew(SBorder)   // 点别处关
		.BorderImage(XWC3Host::None())
		.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent&) { CloseMenu(); return FReply::Handled(); })
	];
	MenuRoot->AddSlot()[Canvas];
	MenuRoot->SetVisibility(EVisibility::Visible);
	TakeFocus();
}

void SXWLayerHost::ShowMenuAtDesign(const TSharedRef<SWidget>& Menu, const FVector2D& DesignPos)
{
	ShowMenu(Menu, TipCanvas->GetTickSpaceGeometry().LocalToAbsolute(DesignPos));
}

void SXWLayerHost::CloseMenu()
{
	MenuRoot->ClearChildren();
	MenuRoot->SetVisibility(EVisibility::Collapsed);
}

void SXWLayerHost::KeepKeyFocus()
{
	if (!FSlateApplication::IsInitialized()) { return; }
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
	if (Focused.Get() == this) { return; }
	if (Focused.IsValid())
	{
		const FName Type = Focused->GetType();
		if (Type == FName(TEXT("SViewport")))   // 焦点跑到游戏视口：开着面板、卡片、弹框时收回（不然 Esc 走玩家控制器、在面板上叠开暂停菜单）
		{
			if (HasAny(ELayer::Panel) || HasAny(ELayer::Card) || HasAny(ELayer::Modal)) { TakeFocus(); }
			return;
		}
		if (Type != FName(TEXT("SButton")) && Type != FName(TEXT("SCheckBox"))) { return; }   // 打字框、自己接键的页（横幅、布告卡……）不动
		bool bMine = false;
		for (TSharedPtr<SWidget> P = Focused; P.IsValid(); P = P->GetParentWidget()) { if (P.Get() == this) { bMine = true; break; } }
		if (!bMine) { return; }
	}
	TakeFocus();
}

void SXWLayerHost::Tick(const FGeometry& Geo, const double Now, const float Dt)
{
	SCompoundWidget::Tick(Geo, Now, Dt);
	LastGeo = Geo;
	DPIScale = DesignScale(FVector2D(Geo.GetLocalSize()));
	KeepKeyFocus();

	// 悬停：没钉住的，鼠标离开来源、提示（以及它上面那一层）就收起；停在提示上 1.5 秒钉住
	for (int32 I = 1; I >= 0; --I)
	{
		FTip& T = Tips[I];
		if (!T.Widget.IsValid()) { continue; }
		const TSharedPtr<SWidget> Src = T.Source.Pin();
		const bool bOnTip = T.Widget->IsHovered();
		const bool bInside = bOnTip || (Src.IsValid() && Src->IsHovered()) || (I == 0 && Tips[1].Widget.IsValid());
		if (bInside) { T.LastInside = Now; }
		if (!bOnTip) { T.OnTipSince = -1.0; }
		else if (T.OnTipSince < 0.0) { T.OnTipSince = Now; }
		else if (!T.bPinned && Now - T.OnTipSince >= XWC3Host::PinAfter) { T.bPinned = true; }
		if (T.bPinned) { continue; }
		if (Now - T.LastInside > XWC3Host::TipGrace) { CloseTips(I + 1); }
	}
}
