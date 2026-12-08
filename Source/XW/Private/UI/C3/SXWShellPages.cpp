// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWShellPages.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Shell.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Game/XWGameUserSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "GeneralProjectSettings.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace XWC3ShellPagesImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	TSharedPtr<SXWLayerHost> Host() { return SXWLayerHost::Get(true); }
	void Focus(const TSharedRef<SWidget>& W) { if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetKeyboardFocus(W, EFocusCause::SetDirectly); } }

	TWeakPtr<SWidget>& MainLive() { static TWeakPtr<SWidget> V; return V; }
	TWeakPtr<SWidget>& PauseLive() { static TWeakPtr<SWidget> V; return V; }
	TWeakPtr<SWidget>& SavesLive() { static TWeakPtr<SWidget> V; return V; }

	// --- 确认框（模态） -------------------------------------------------------

	void Confirm(const FText& Title, const FText& Body, TFunction<void()> OnYes)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(520.f)
				[
					SNew(SPanelC3).Title(Title)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)[Label(Body, Sans(ESize::L), XWTheme::Text, true, 440.f)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(180.f).Text(T(TEXT("UI.Shell.Confirm"))).OnClicked(FSimpleDelegate::CreateLambda([Close, OnYes]() { Close(); if (OnYes) { OnYes(); } }))]
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Shell.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
						]
					]
				]
			]);
	}

	// --- 菜单的一项（主菜单缎带 / 暂停菜单条） -----------------------------------

	/** 切角条的外形（样张 13 .mi / .pi 的 clip-path）：左右各往里切 L、R 像素到中线；Inset 往里收（画内底用） */
	TArray<FVector2f> NotchedShape(const FVector2f& S, float L, float R, float Inset)
	{
		return { FVector2f(Inset, Inset), FVector2f(S.X - Inset, Inset), FVector2f(S.X - R - Inset, S.Y * 0.5f), FVector2f(S.X - Inset, S.Y - Inset),
			FVector2f(Inset, S.Y - Inset), FVector2f(L + Inset, S.Y * 0.5f) };
	}

	/** 填一个多边形，颜色按位置线性渐变（bVertical：上 A 下 B；否则左 A 右 B）。外形对中心是星形就行（同 XWC3::PaintPolygon 的扇形填法） */
	void PaintGradientPolygon(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const TArray<FVector2f>& Pts, const FVector2f& S, const FLinearColor& A, const FLinearColor& B, bool bVertical)
	{
		const int32 N = Pts.Num();
		if (N < 3 || !FSlateApplication::IsInitialized()) { return; }
		const FSlateResourceHandle Res = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White());
		const FSlateRenderTransform& Xf = Geo.GetAccumulatedRenderTransform();
		auto ColorAt = [&](const FVector2f& P)
		{
			const float U = FMath::Clamp(bVertical ? P.Y / FMath::Max(1.f, S.Y) : P.X / FMath::Max(1.f, S.X), 0.f, 1.f);
			return FMath::Lerp(A, B, U).ToFColor(true);
		};
		FVector2f Centre(0.f, 0.f);
		for (const FVector2f& P : Pts) { Centre += P; }
		Centre /= static_cast<float>(N);
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indices;
		Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, Centre, FVector2f(0.5f, 0.5f), ColorAt(Centre)));
		for (const FVector2f& P : Pts) { Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, P, FVector2f(0.5f, 0.5f), ColorAt(P))); }
		for (int32 I = 0; I < N; ++I) { Indices.Add(0); Indices.Add((SlateIndex)(1 + I)); Indices.Add((SlateIndex)(1 + (I + 1) % N)); }
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Res, Verts, Indices, nullptr, 0, 0);
	}

	class SMenuItemC3 : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMenuItemC3) : _bRibbon(true), _bEnabled(true) {}
			SLATE_ARGUMENT(FText, Text)
			SLATE_ARGUMENT(FText, Note)
			SLATE_ARGUMENT(bool, bRibbon)
			SLATE_ARGUMENT(bool, bEnabled)
			SLATE_ATTRIBUTE(bool, bSelected)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
			SLATE_EVENT(FSimpleDelegate, OnHovered)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			bRibbon = A._bRibbon; bEnabled = A._bEnabled; bSelected = A._bSelected; OnClicked = A._OnClicked; OnHovered = A._OnHovered;
			const float W = bRibbon ? 380.f : 360.f, H = (bRibbon ? 62.f : 54.f) + (A._Note.IsEmpty() ? 0.f : 16.f);   // 有说明的项加高一行，红字不压底边
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			if (bRibbon)
			{
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(22.f, 0.f, 10.f, 0.f)   // 「>」只跟着能选的那一项（灰着的项上不出箭头，免得看着像两个高亮）
					[SNew(SBox).WidthOverride(14.f)[SNew(STextBlock).Text(FText::FromString(TEXT(">"))).Font(Sans(ESize::L, true)).ColorAndOpacity_Lambda([this]() { return FSlateColor(bSelected.Get() && bEnabled ? Cream : FLinearColor::Transparent); })]];
			}
			FSlateFontInfo ItemFont = Sans(ESize::Heading3, false);
			ItemFont.LetterSpacing = 250;   // 样张 13 .mi / .pi：字距 6px
			// 说明（灰着的原因）放在名字下方，名字不被挤断；灰项与能选的项同一种对齐
			const EHorizontalAlignment Align = bRibbon ? HAlign_Left : HAlign_Center;
			TSharedRef<SVerticalBox> NameCol = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(Align)
				[SNew(STextBlock).Text(A._Text).Font(ItemFont).ColorAndOpacity_Lambda([this]() { return FSlateColor(!bEnabled ? OffText : bSelected.Get() ? Cream : XWTheme::Text); })];
			if (!A._Note.IsEmpty())
			{
				NameCol->AddSlot().AutoHeight().HAlign(Align).Padding(0.f, 1.f, 0.f, 0.f)[SNew(STextBlock).Text(A._Note).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity_Lambda([this]() { return FSlateColor(!bEnabled ? Bad : bSelected.Get() ? GoldLight : Dim); })];
			}
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, bRibbon ? 26.f : 0.f, 0.f)[NameCol];
			ChildSlot[SNew(SBox).WidthOverride(W).HeightOverride(H)[Row]];
		}
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			// 样张 13：主菜单缎带只切右端（96%），选中左红右暗红横渐变；暂停菜单条两头燕尾（4% / 96%），底 Ink2，选中上亮下深竖渐变
			const FVector2f Size = Geo.GetLocalSize();
			const bool bOn = bSelected.Get() && bEnabled;
			const float L = bRibbon ? 0.f : Size.X * 0.04f, R = Size.X * 0.04f;
			PaintPolygon(Out, Layer, Geo, NotchedShape(Size, L, R, 0.f), bOn ? Ink : Line);   // 1.5px 外框
			const TArray<FVector2f> Inner = NotchedShape(Size, L, R, 1.5f);
			if (bOn && bRibbon) { PaintGradientPolygon(Out, Layer + 1, Geo, Inner, Size, FLinearColor::FromSRGBColor(FColor(0xc4, 0x1b, 0x2a)), FLinearColor::FromSRGBColor(FColor(0x6a, 0x0f, 0x18)), false); }
			else if (bOn) { PaintGradientPolygon(Out, Layer + 1, Geo, Inner, Size, RedLight, FLinearColor::FromSRGBColor(FColor(0xd5, 0x20, 0x2f)), true); }
			else { PaintPolygon(Out, Layer + 1, Geo, Inner, bRibbon ? FLinearColor::FromSRGBColor(FColor(10, 8, 11, 230)) : Ink2); }
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton && bEnabled) { OnClicked.ExecuteIfBound(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override { SCompoundWidget::OnMouseEnter(Geo, E); OnHovered.ExecuteIfBound(); }
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(bEnabled ? EMouseCursor::Hand : EMouseCursor::Default); }
	private:
		bool bRibbon = true, bEnabled = true;
		TAttribute<bool> bSelected;
		FSimpleDelegate OnClicked, OnHovered;
	};

	struct FEntry { FText Name; FText Note; bool bEnabled = true; bool bSepBefore = false; TFunction<void()> Do; };

	/** 主菜单与暂停菜单共用：一列项，↑ ↓ 选、Enter 确认 */
	class SShellMenu : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SShellMenu) : _bPause(false) {}
			SLATE_ARGUMENT(bool, bPause)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			bPause = A._bPause;
			Revision = XWText::GetRevision();
			Build();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Up || E.GetKey() == EKeys::Down)
			{
				const int32 N = Entries.Num();
				for (int32 Step = 0; Step < N; ++Step)
				{
					Sel = (Sel + (E.GetKey() == EKeys::Up ? N - 1 : 1)) % N;
					if (Entries[Sel].bEnabled) { break; }
				}
				return FReply::Handled();
			}
			if (E.GetKey() == EKeys::Enter && Entries.IsValidIndex(Sel) && Entries[Sel].bEnabled && Entries[Sel].Do) { Entries[Sel].Do(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape && bPause) { if (XWC3Shell::GetHost().Resume) { XWC3Shell::GetHost().Resume(); } return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Revision != XWText::GetRevision()) { Revision = XWText::GetRevision(); Build(); }   // 切了语言：重拼
		}
	private:
		bool bPause = false;
		int32 Sel = 0;
		int32 Revision = 0;
		TArray<FEntry> Entries;

		void Build()
		{
			const FXWC3ShellHost& H = XWC3Shell::GetHost();
			Entries.Reset();
			if (bPause)
			{
				const FString Blocked = H.SaveBlocked ? H.SaveBlocked() : FString();
				Entries.Add({ T(TEXT("UI.Shell.Resume")), FText::GetEmpty(), true, false, []() { if (XWC3Shell::GetHost().Resume) { XWC3Shell::GetHost().Resume(); } } });
				Entries.Add({ T(TEXT("UI.Shell.Save")), Blocked.IsEmpty() ? FText::GetEmpty() : FText::FromString(Blocked), static_cast<bool>(H.Save) && Blocked.IsEmpty(), false, []() { XWC3ShellPages::OpenSaves(true); } });
				Entries.Add({ T(TEXT("UI.Shell.Load")), FText::GetEmpty(), static_cast<bool>(H.Load), false, []() { XWC3ShellPages::OpenSaves(false); } });
				Entries.Add({ T(TEXT("UI.Shell.Settings")), FText::GetEmpty(), true, false, []() { XWC3ShellPages::OpenSettings(0); } });
				Entries.Add({ T(TEXT("UI.Shell.ToFront")), FText::GetEmpty(), static_cast<bool>(H.ToFront), true, []()
				{
					Confirm(T(TEXT("UI.Shell.ToFront")), T(TEXT("UI.Shell.ToFrontBody")), []() { if (XWC3Shell::GetHost().ToFront) { XWC3Shell::GetHost().ToFront(); } });
				} });
			}
			else
			{
				FXWSaveSummary Latest;
				if (H.Load && XWSaveFile::FindLatestLoadable(Latest))   // 没有能读的存档时不出「继续」
				{
					const FString Path = Latest.Path;
					Entries.Add({ T(TEXT("UI.Shell.Continue")), XWC3Shell::WhenText(Latest), true, false, [Path]() { if (XWC3Shell::GetHost().Load) { XWC3Shell::GetHost().Load(Path); } } });
				}
				Entries.Add({ T(TEXT("UI.Shell.NewGame")), FText::GetEmpty(), static_cast<bool>(H.NewGame), false, []() { if (XWC3Shell::GetHost().NewGame) { XWC3Shell::GetHost().NewGame(); } } });
				Entries.Add({ T(TEXT("UI.Shell.Load")), FText::GetEmpty(), static_cast<bool>(H.Load), false, []() { XWC3ShellPages::OpenSaves(false); } });
				Entries.Add({ T(TEXT("UI.Shell.Settings")), FText::GetEmpty(), true, false, []() { XWC3ShellPages::OpenSettings(0); } });
				Entries.Add({ T(TEXT("UI.Shell.Workshop")), FText::GetEmpty(), static_cast<bool>(H.Workshop), false, []() { if (XWC3Shell::GetHost().Workshop) { XWC3Shell::GetHost().Workshop(); } } });
			}
			Entries.Add({ T(TEXT("UI.Shell.Quit")), FText::GetEmpty(), static_cast<bool>(H.Quit), false, []()
			{
				Confirm(T(TEXT("UI.Shell.Quit")), T(TEXT("UI.Shell.QuitBody")), []() { if (XWC3Shell::GetHost().Quit) { XWC3Shell::GetHost().Quit(); } });
			} });
			for (FEntry& E : Entries) { if (!E.bEnabled && E.Note.IsEmpty()) { E.Note = T(H.bInGame ? TEXT("UI.Shell.TitleOnly") : TEXT("UI.Shell.NoHost")); } }   // 灰着的项右边写原因（规格 S9）；局内（开发命令预览主菜单）灰的是只在标题画面能用的
			Sel = Entries.IndexOfByPredicate([](const FEntry& E) { return E.bEnabled; });   // 起手停在第一个能选的项上
			if (Sel == INDEX_NONE) { Sel = 0; }

			TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			for (int32 I = 0; I < Entries.Num(); ++I)
			{
				if (Entries[I].bSepBefore) { List->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line))]]; }
				TFunction<void()> Do = Entries[I].Do;
				List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, bPause ? 8.f : 10.f)
				[
					SNew(SMenuItemC3).bRibbon(!bPause).Text(Entries[I].Name).Note(Entries[I].Note).bEnabled(Entries[I].bEnabled)
					.bSelected_Lambda([this, I]() { return Sel == I; })
					.OnHovered(FSimpleDelegate::CreateLambda([this, I]() { if (Entries.IsValidIndex(I) && Entries[I].bEnabled) { Sel = I; } }))
					.OnClicked(FSimpleDelegate::CreateLambda([Do]() { if (Do) { Do(); } }))
				];
			}
			if (bPause)
			{
				ChildSlot
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Dark))]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(440.f)[SNew(SPanelC3).Title(T(TEXT("UI.Shell.Pause"))).Padding(FMargin(40.f, 64.f, 40.f, 30.f))[List]]]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f)[Keys({ { FText::FromString(TEXT("Esc")), T(TEXT("UI.Shell.Resume")) } })]
					]
				];
				return;
			}
			const UGeneralProjectSettings* Project = GetDefault<UGeneralProjectSettings>();
			FText Version = FText::FromString(Project ? Project->ProjectVersion : FString());
#if !UE_BUILD_SHIPPING
			Version = FText::Format(FText::FromString(TEXT("{0} · {1}")), Version, T(TEXT("UI.Shell.DevBuild")));
#endif
			// 标题照样张 13 .logo：楷体 96、字距 22、下投墨影；英文 18、字距 10
			FSlateFontInfo TitleFont = Kai(ESize::Heading1, true);
			TitleFont.Size = 96;
			TitleFont.LetterSpacing = 230;
			FSlateFontInfo TitleEnFont = Sans(ESize::ExtraLarge);
			TitleEnFont.LetterSpacing = 555;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.015f, 0.025f, 0.55f)))]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(150.f, 150.f, 0.f, 0.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(T(TEXT("UI.Shell.Title"))).Font(TitleFont).ColorAndOpacity(FSlateColor(Cream)).ShadowOffset(FVector2D(0.0, 6.0)).ShadowColorAndOpacity(Ink)]
					+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 4.f, 0.f, 0.f)[Label(T(TEXT("UI.Shell.TitleEn")), TitleEnFont, Dim)]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(150.f, 380.f, 0.f, 0.f))[List]   // 上 400 → 380、项间 12 → 10：六项里有两项带原因行（各高 16）时末项不压左下键位行
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 24.f, 14.f))[Label(Version, Sans(ESize::S), Dim)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 14.f))
				[Keys({ { FText::FromString(TEXT("↑ ↓")), T(TEXT("UI.Shell.KeyPick")) }, { FText::FromString(TEXT("Enter")), T(TEXT("UI.Shell.Confirm")) } })]
			];
		}
	};

	// --- 设置 ------------------------------------------------------------------

	/** 分段选择：一格一个选项（样张 13 .seg b）：平常凹底 Line2 框，选中暗红底红框 */
	TSharedRef<SWidget> Segmented(const TArray<FXWC3Option>& Options, TFunction<FString()> Get, TFunction<void(const FString&)> Set)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		for (const FXWC3Option& O : Options)
		{
			const FString V = O.Value;
			Row->AddSlot()
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([Set, V]() { Set(V); return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(White()).Padding(1.5f)
					.BorderBackgroundColor_Lambda([Get, V]() { return FSlateColor(Get() == V ? Red : Line2); })
					[
						SNew(SBorder).BorderImage(White()).Padding(FMargin(12.f, 4.f))
						.BorderBackgroundColor_Lambda([Get, V]() { return FSlateColor(Get() == V ? RedDark : Ink2); })
						[SNew(STextBlock).Text(O.Label).Font(Sans(ESize::M)).ColorAndOpacity_Lambda([Get, V]() { return FSlateColor(Get() == V ? Cream : XWTheme::Text); })]
					]
				]
			];
		}
		return Row;
	}

	/** 选项很多（分辨率）：◀ 现值 ▶ */
	TSharedRef<SWidget> Cycler(TFunction<TArray<FXWC3Option>()> Options, TFunction<FString()> Get, TFunction<void(const FString&)> Set)
	{
		auto Step = [Options, Get, Set](int32 D)
		{
			const TArray<FXWC3Option> L = Options();
			if (L.Num() == 0) { return; }
			int32 I = L.IndexOfByPredicate([&Get](const FXWC3Option& O) { return O.Value == Get(); });
			I = I == INDEX_NONE ? 0 : (I + D + L.Num()) % L.Num();
			Set(L[I].Value);
		};
		auto Btn = [Step](const TCHAR* Glyph, int32 D)
		{
			return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(10.f, 4.f))
				.OnClicked_Lambda([Step, D]() { Step(D); return FReply::Handled(); })[SNew(STextBlock).Text(FText::FromString(Glyph)).Font(Sans(ESize::L, true)).ColorAndOpacity(FSlateColor(Gold))];
		};
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Btn(TEXT("<"), -1)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(220.f).HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Sans(ESize::M)).ColorAndOpacity(FSlateColor(Cream)).Text_Lambda([Options, Get]()
				{
					for (const FXWC3Option& O : Options()) { if (O.Value == Get()) { return O.Label; } }
					return FText::FromString(Get());
				})]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Btn(TEXT(">"), 1)];
	}

	/** 设置的一项（样张 13 .opt）：名 · 控件，下面一句说明，项与项之间 1px 分隔线 */
	TSharedRef<SWidget> SettingRow(const FText& Name, const TSharedRef<SWidget>& Control, const FText& Note = FText::GetEmpty())
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f, 4.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(170.f).Padding(0.f, 0.f, 12.f, 0.f)[Label(Name, Sans(ESize::M), Dim)]]   // 名与控件之间留 12（日文「ウィンドウモード」不贴控件）
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Control]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(174.f, 4.f, 0.f, 0.f)[SNew(SBox).Visibility(Note.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Note, Sans(ESize::S), Dim, true, 640.f)]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line2))]];
	}

	TSharedRef<SWidget> TextBox(const FString& Initial, bool bPassword, TFunction<void(const FString&)> OnChanged)
	{
		return SNew(SBox).WidthOverride(460.f)
			[
				SNew(SEditableTextBox).Text(FText::FromString(Initial)).IsPassword(bPassword).Font(Sans(ESize::M))
				.OnTextChanged_Lambda([OnChanged](const FText& V) { OnChanged(V.ToString()); })
			];
	}

	class SSettings : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSettings) : _Tab(0) {}
			SLATE_ARGUMENT(int32, Tab)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			Tab = FMath::Clamp(A._Tab, 0, 4);
			Saved = XWC3Shell::Current();
			Edit = Saved;
			Lang = XWText::GetLanguage();
			ChildSlot[SAssignNew(Root, SBox)];
			Build();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Lang == XWText::GetLanguage()) { return; }   // 页开着时语言在别处换了（开发命令）：语言一栏跟着选中现在的
			Lang = XWText::GetLanguage();
			Saved.Language = XWC3Shell::Current().Language;
			Edit.Language = Saved.Language;
			Build();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left) { Tab = (Tab + 4) % 5; Build(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Right) { Tab = (Tab + 1) % 5; Build(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape) { Back(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Back()
		{
			if (XWC3Shell::IsConfirmingVideo()) { XWC3Shell::RevertVideo(); }   // 倒数没点「保留」就离开：还原
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
		}
	private:
		int32 Tab = 0;
		FXWC3Settings Saved, Edit;
		FString Lang;   // 上次看到的界面语言
		FString Key;
		FText KeyResult;
		TSharedPtr<SBox> Root;

		TFunction<FString()> GetS(TFunction<FString(const FXWC3Settings&)> F) { return [this, F]() { return F(Edit); }; }

		void ShowVideoConfirm()
		{
			TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
			if (!H.IsValid()) { return; }
			auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
			H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(520.f)
					[
						SNew(SPanelC3).Title(T(TEXT("UI.Settings.KeepTitle")))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)
							[
								SNew(STextBlock).Font(Sans(ESize::L)).ColorAndOpacity(FSlateColor(XWTheme::Text)).Text_Lambda([Close]()
								{
									if (!XWC3Shell::IsConfirmingVideo()) { Close(); }   // 倒数到了已还原
									return FText::FormatNamed(T(TEXT("UI.Settings.KeepCountdown")), TEXT("N"), FText::AsNumber(XWC3Shell::VideoSecondsLeft()));
								})
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(160.f).Text(T(TEXT("UI.Settings.Keep"))).OnClicked(FSimpleDelegate::CreateLambda([Close]() { XWC3Shell::KeepVideo(); Close(); }))]
								+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Settings.Revert"))).OnClicked(FSimpleDelegate::CreateLambda([Close]() { XWC3Shell::RevertVideo(); Close(); }))]
							]
						]
					]
				]);
		}

		// 底行三钮同高、按竖直中线对齐，钮间 12（样张 13 .wbtns gap 12）
		TSharedRef<SWidget> MakeBottomButtons()
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
				[
					SNew(SOverlay)   // 「应用」有改动才亮：两个钮按改没改换着露（改选项不重拼，免得输入框丢焦点）
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { return Edit == Saved ? EVisibility::Collapsed : EVisibility::Visible; })
						[SNew(SButtonC3).Kind(EButton::Main).Width(170.f).Text(T(TEXT("UI.Settings.Apply")))
						.OnClicked(FSimpleDelegate::CreateLambda([this]() { const bool bConfirm = XWC3Shell::Apply(Edit); Saved = XWC3Shell::Current(); Edit = Saved; Build(); if (bConfirm) { ShowVideoConfirm(); } }))]]
					+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { return Edit == Saved ? EVisibility::Visible : EVisibility::Collapsed; })
						[SNew(SButtonC3).Kind(EButton::Main).Width(170.f).Text(T(TEXT("UI.Settings.Apply"))).bEnabled(false).Why(T(TEXT("UI.Settings.NoChange")))]]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(180.f).Text(T(TEXT("UI.Settings.Defaults"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Edit = XWC3Shell::Defaults(); Build(); }))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(T(TEXT("UI.Shell.Back"))).OnClicked(FSimpleDelegate::CreateStatic(&SSettings::Back))];
		}

		void Build()
		{
			const TCHAR* TabKeys[] = { TEXT("UI.Settings.TabDisplay"), TEXT("UI.Settings.TabInterface"), TEXT("UI.Settings.TabGame"), TEXT("UI.Settings.TabModel"), TEXT("UI.Settings.TabKeys") };
			TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
			for (int32 I = 0; I < 5; ++I)
			{
				Tabs->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, I < 4 ? 6.f : 0.f, 0.f)[SNew(STab).Text(T(TabKeys[I])).bOn(I == Tab).OnClicked(FSimpleDelegate::CreateLambda([this, I]() { Tab = I; Build(); }))];   // 五个页签等分一行（样张 13 .tab flex:1）
			}
			TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
			TArray<FXWC3Option> Opt;
			auto Bool = [](bool bOn) { return bOn ? FString(TEXT("1")) : FString(TEXT("0")); };
			TArray<FXWC3Option> OnOff = { { TEXT("1"), T(TEXT("UI.Settings.On")) }, { TEXT("0"), T(TEXT("UI.Settings.Off")) } };
			if (Tab == 0)
			{
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Resolution")),
					Cycler([this]() { TArray<FXWC3Option> L; XWC3Shell::Resolutions(Edit.WindowMode, Saved.Resolution, L); return L; },
						[this]() { return FString::Printf(TEXT("%dx%d"), Edit.Resolution.X, Edit.Resolution.Y); },
						[this](const FString& V) { FString X, Y; if (V.Split(TEXT("x"), &X, &Y)) { Edit.Resolution = FIntPoint(FCString::Atoi(*X), FCString::Atoi(*Y)); } }),
					GIsEditor ? T(TEXT("UI.Settings.EditorNote")) : FText::GetEmpty())];
				XWC3Shell::WindowModes(Opt);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.WindowMode")), Segmented(Opt, [this]() { return FString::FromInt(Edit.WindowMode); }, [this](const FString& V) { Edit.WindowMode = FCString::Atoi(*V); }))];
				XWC3Shell::Qualities(Opt);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Quality")), Segmented(Opt, [this]() { return FString::FromInt(Edit.Quality); }, [this](const FString& V) { Edit.Quality = FCString::Atoi(*V); }))];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.VSync")), Segmented(OnOff, [this, Bool]() { return Bool(Edit.bVSync); }, [this](const FString& V) { Edit.bVSync = V == TEXT("1"); }))];
			}
			else if (Tab == 1)
			{
				XWC3Shell::Languages(Opt, false);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Language")), Segmented(Opt, [this]() { return Edit.Language; }, [this](const FString& V) { Edit.Language = V; }), T(TEXT("UI.Settings.LanguageNote")))];   // 专名跟开局语言走，切语言不改已开的局（用户 12-08 定）
				XWC3Shell::UIScales(Opt);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.UIScale")), Segmented(Opt, [this]() { return FString::SanitizeFloat(Edit.UIScale); }, [this](const FString& V) { Edit.UIScale = FCString::Atof(*V); }))];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.QuickAnim")), Segmented(OnOff, [this, Bool]() { return Bool(Edit.bQuickAnimations); }, [this](const FString& V) { Edit.bQuickAnimations = V == TEXT("1"); }))];
				XWC3Shell::VoiceBubbleModes(Opt);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Bubbles")), Segmented(Opt, [this]() { return FString::FromInt(Edit.VoiceBubbles); }, [this](const FString& V) { Edit.VoiceBubbles = FCString::Atoi(*V); }))];
			}
			else if (Tab == 2)
			{
				XWC3Shell::Autosaves(Opt);
				const UXWGameUserSettings* S = UXWGameUserSettings::Get();
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Autosave")), Segmented(Opt, [this]() { return FString::FromInt(Edit.Autosave); }, [this](const FString& V) { Edit.Autosave = FCString::Atoi(*V); }),
					FText::FormatNamed(T(TEXT("UI.Settings.AutosaveKeep")), TEXT("N"), FText::AsNumber(S ? S->GetAutosaveKeepCount() : 0)))];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.Tutorial")), Segmented(OnOff, [this, Bool]() { return Bool(Edit.bTutorial); }, [this](const FString& V) { Edit.bTutorial = V == TEXT("1"); }), T(TEXT("UI.Settings.TutorialNote")))];
			}
			else if (Tab == 3)
			{
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.LLM")), Segmented(OnOff, [this, Bool]() { return Bool(Edit.bLLM); }, [this](const FString& V) { Edit.bLLM = V == TEXT("1"); }))];
				XWC3Shell::Languages(Opt, true);
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.LLMLanguage")), Segmented(Opt, [this]() { return Edit.LLMLanguage; }, [this](const FString& V) { Edit.LLMLanguage = V; }))];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.LLMEndpoint")), TextBox(Edit.LLMEndpoint, false, [this](const FString& V) { Edit.LLMEndpoint = V; }), XWC3Shell::LLMEndpointLine())];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.LLMKey")),
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[TextBox(FString(), true, [this](const FString& V) { Key = V; })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Settings.SaveKey"))).OnClicked(FSimpleDelegate::CreateLambda([this]()
					{
						if (Key.IsEmpty()) { return; }
						KeyResult = XWC3Shell::SaveKey(Key);
						Key.Reset();
						Build();
					}))],
					XWC3Shell::LLMKeyStatus())];
				Body->AddSlot().AutoHeight()[SettingRow(T(TEXT("UI.Settings.LLMState")), Label(XWC3Shell::LLMStatus(), Sans(ESize::M), XWTheme::Text))];
			}
			else
			{
				TArray<TPair<FText, FText>> Rows;
				XWC3Shell::KeyRows(Rows);
				for (const TPair<FText, FText>& R : Rows) { Body->AddSlot().AutoHeight()[SettingRow(R.Key, Label(R.Value, Sans(ESize::M), XWTheme::Text))]; }
			}
			// 制作人员（设置页最底下一行链接）：固定在底行上方，不跟着最后一项浮
			TSharedRef<SWidget> CreditsLink = SNew(SLink).Text(T(TEXT("UI.Settings.Credits"))).OnClicked(FSimpleDelegate::CreateLambda([]() { XWC3ShellPages::OpenCredits(); }));

			// 底行三钮：应用 · 恢复默认 · 返回
			TSharedRef<SWidget> Buttons = MakeBottomButtons();

			Root->SetContent(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(960.f).HeightOverride(720.f)
					[
						SNew(SPanelC3).Title(T(TEXT("UI.Shell.Settings")))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Tabs]
							+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Body]]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 10.f, 4.f, 0.f)[CreditsLink]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 22.f)[Buttons]   // 下面留出灰钮的原因行
						]
					]
				]);
		}
	};

	// --- 存档 / 读档 -----------------------------------------------------------

	class SSaves : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSaves) : _bSave(false) {}
			SLATE_ARGUMENT(bool, bSave)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			bSave = A._bSave;
			Name = XWC3Shell::DefaultSaveName().ToString();
			ChildSlot[SAssignNew(Root, SBox)];
			Refresh();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { Back(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Back() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } }
	private:
		bool bSave = false;
		TArray<FXWSaveSummary> Saves;
		FString Picked;   // 选中的存档路径；空 = 新建（存档页）
		FString Name;
		FText Error;
		TSharedPtr<SBox> Root;

		const FXWSaveSummary* Find(const FString& Path) const { return Saves.FindByPredicate([&Path](const FXWSaveSummary& S) { return S.Path == Path; }); }

		void Refresh()
		{
			XWSaveFile::ListSaves(Saves, bSave ? FString(XWSaveFile::ManualPrefix) : FString());   // 存档页只列手动存档；读档列全部，新的在上
			if (!Picked.IsEmpty() && !Find(Picked)) { Picked.Reset(); }
			Build();
		}

		void DoLoad(const FString& Path)
		{
			const FXWSaveSummary* S = Find(Path);
			if (!S || !S->IsLoadable() || !XWC3Shell::GetHost().Load) { return; }
			const FString P = Path;
			if (XWC3Shell::GetHost().bInGame)   // 局内读档先确认
			{
				Confirm(T(TEXT("UI.Shell.Load")), T(TEXT("UI.Saves.LoadBody")), [P]() { XWC3Shell::GetHost().Load(P); });
				return;
			}
			XWC3Shell::GetHost().Load(P);
		}

		void DoSave()
		{
			const FXWC3ShellHost& H = XWC3Shell::GetHost();
			if (!H.Save) { return; }
			const FString Use = Name.TrimStartAndEnd().IsEmpty() ? XWC3Shell::DefaultSaveName().ToString() : Name.TrimStartAndEnd().Left(XWSaveFile::MaxNameLength);
			auto Go = [this, Use]()
			{
				const FString Why = XWC3Shell::GetHost().Save(Picked, Use);
				Error = FText::FromString(Why);
				Refresh();
			};
			if (!Picked.IsEmpty()) { Confirm(T(TEXT("UI.Saves.Overwrite")), T(TEXT("UI.Saves.OverwriteBody")), Go); return; }   // 覆盖先确认
			Go();
		}

		void DoDelete()
		{
			if (Picked.IsEmpty()) { return; }
			const FString P = Picked;
			Confirm(T(TEXT("UI.Saves.Delete")), T(TEXT("UI.Saves.DeleteBody")), [this, P]() { XWSaveFile::DeleteSave(P); Picked.Reset(); Refresh(); });
		}

		TSharedRef<SWidget> Row(const FXWSaveSummary* S)
		{
			const bool bNew = S == nullptr;
			const FString Path = S ? S->Path : FString();
			const bool bOk = !S || S->IsLoadable();
			const FText Title = bNew ? T(TEXT("UI.Saves.New")) : XWSaveFile::GetDisplayName(*S);
			FText Sub, Right;
			if (S)
			{
				Sub = FText::FormatNamed(T(TEXT("UI.Saves.RowInfo")), TEXT("When"), XWC3Shell::WhenText(*S),
					TEXT("Width"), FText::AsNumber(S->Config.MapGen.HexWidth), TEXT("Height"), FText::AsNumber(S->Config.MapGen.HexHeight),
					TEXT("Seed"), FText::AsNumber(S->Config.MapGen.Seed, &FNumberFormattingOptions::DefaultNoGrouping()));
				Right = bOk ? FText::FromString(S->SavedAt.ToString(TEXT("%Y-%m-%d %H:%M")) + TEXT("  ") + S->GameVersion) : XWSaveFile::GetCompatText(S->Compat);
			}
			return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([this, Path, bNew, S]()
				{
					const bool bDouble = !bNew && Picked == Path && FPlatformTime::Seconds() - LastClick < 0.4;
					LastClick = FPlatformTime::Seconds();
					Picked = Path;
					if (bSave) { Name = bNew ? XWC3Shell::DefaultSaveName().ToString() : XWSaveFile::GetDisplayName(*Find(Path)).ToString(); }
					if (bDouble && !bSave) { DoLoad(Path); return FReply::Handled(); }   // 双击一行 = 读档
					Build();
					return FReply::Handled();
				})
				[
					SNew(SBorder).BorderImage(White()).Padding(1.5f)   // 选中的一行金框（规格 S17「选中金框」）
					.BorderBackgroundColor(Picked == Path && (!bNew || bSave) ? Gold : FLinearColor::Transparent)
					[
					SNew(SBorder).BorderImage(White()).Padding(FMargin(12.f, 8.f))
					.BorderBackgroundColor(Picked == Path && (!bNew || bSave) ? RedTab : Panel2)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)[SNew(SImage).Image(Image(TEXT("icon/g-docs"))).ColorAndOpacity(FSlateColor(bOk ? Gold : OffText))]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(Title, Kai(ESize::L, true), bOk ? Cream : OffText)]
							+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(Sub.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Sub, Sans(ESize::S), Dim)]]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Right, Sans(ESize::ExtraSmall), bOk ? Dim : Bad)]
					]
					]
				];
		}

		void Build()
		{
			TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			if (bSave) { List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Row(nullptr)]; }
			for (const FXWSaveSummary& S : Saves) { List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Row(&S)]; }
			if (!bSave && Saves.Num() == 0) { List->AddSlot().AutoHeight().Padding(0.f, 30.f)[Label(T(TEXT("UI.Saves.Empty")), Sans(ESize::M), Dim)]; }
			const FXWSaveSummary* Sel = Find(Picked);
			TSharedRef<SHorizontalBox> Bottom = SNew(SHorizontalBox);
			// 底行：名字 + 输入框 + 三钮不超过面板内宽（960 − 两边 22 = 916），钮间 12，全部按竖直中线对齐
			if (bSave)
			{
				const FString Blocked = XWC3Shell::GetHost().SaveBlocked ? XWC3Shell::GetHost().SaveBlocked() : FString();
				Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(T(TEXT("UI.Saves.Name")), Sans(ESize::M), Dim)];
				Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(280.f)[TextBox(Name, false, [this](const FString& V) { Name = V.Left(XWSaveFile::MaxNameLength); })]];
				Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(T(Picked.IsEmpty() ? TEXT("UI.Shell.Save") : TEXT("UI.Saves.Overwrite")))
					.bEnabled(Blocked.IsEmpty()).Why(FText::FromString(Blocked)).OnClicked(FSimpleDelegate::CreateLambda([this]() { DoSave(); }))];
			}
			else
			{
				Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(T(TEXT("UI.Shell.Load"))).bEnabled(Sel && Sel->IsLoadable()).Why(Sel ? XWSaveFile::GetCompatText(Sel->Compat) : T(TEXT("UI.Saves.PickFirst")))   // 选中的读不了：写它读不了的原因
					.OnClicked(FSimpleDelegate::CreateLambda([this]() { DoLoad(Picked); }))];
			}
			Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(130.f).Text(T(TEXT("UI.Saves.Delete"))).bEnabled(Sel != nullptr).Why(bSave ? T(TEXT("UI.Saves.PickFirst")) : FText::GetEmpty())   // 读档页「读取」下已写同一句原因，这里不重复
				.OnClicked(FSimpleDelegate::CreateLambda([this]() { DoDelete(); }))];
			Bottom->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(130.f).Text(T(TEXT("UI.Shell.Back"))).OnClicked(FSimpleDelegate::CreateStatic(&SSaves::Back))];

			Root->SetContent(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(960.f).HeightOverride(720.f)
					[
						SNew(SPanelC3).Title(T(bSave ? TEXT("UI.Shell.Save") : TEXT("UI.Shell.Load")))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[SNew(SBox).Visibility(Error.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Error, Sans(ESize::M), Bad)]]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 24.f)[Bottom]   // 下面留出灰钮的原因行，不贴角花
						]
					]
				]);
		}
		double LastClick = 0.0;
	};

	// --- 制作人员 ---------------------------------------------------------------

	TSharedRef<SWidget> Credits()
	{
		struct FLine { const TCHAR* Group; const TCHAR* Text; };
		const FLine Lines[] = {
			{ TEXT("UI.Credits.GroupMade"), TEXT("UI.Credits.Made") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontWenKai") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontNotoSC") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontNotoJP") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontKlee") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontYujiMai") },
			{ TEXT("UI.Credits.GroupFonts"), TEXT("UI.Credits.FontMaShanZheng") },
			{ TEXT("UI.Credits.GroupIcons"), TEXT("UI.Credits.GameIcons") },
			{ TEXT("UI.Credits.GroupArt"), TEXT("UI.Credits.ArtCards") },
			{ TEXT("UI.Credits.GroupEngine"), TEXT("UI.Credits.Unreal") },
		};
		// 规格 S21：一组一个 P8 折叠块（全部展开）；一条一行，前面一个点，折行悬挂缩进（第二行对齐正文，不像新的一条）
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		const TCHAR* Last = nullptr;
		TSharedPtr<SVerticalBox> Group;
		for (const FLine& L : Lines)
		{
			if (T(L.Text).IsEmpty()) { continue; }   // 文字表里留空的一条不出（制作名单定下来之前「制作」整组不显示，用户 12-08 定）
			if (!Last || FCString::Strcmp(Last, L.Group) != 0)
			{
				Last = L.Group;
				Group = SNew(SVerticalBox);
				Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SFold).Title(T(L.Group)).bOpen(true)[Group.ToSharedRef()]];
			}
			Group->AddSlot().AutoHeight().Padding(4.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(16.f)[Label(FText::FromString(TEXT("·")), Sans(ESize::M, true), Gold)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(T(L.Text), Sans(ESize::M), XWTheme::Text, true, 600.f)]
			];
		}
		Box->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Label(T(TEXT("UI.Credits.LicenseNote")), Sans(ESize::S), Dim, true, 620.f)];
		auto Back = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } };
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Dark))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(760.f).HeightOverride(680.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.Credits.Title")))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Box]]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(T(TEXT("UI.Shell.Back"))).OnClicked(FSimpleDelegate::CreateLambda(Back))]
					]
				]
			];
	}
}

namespace XWC3ShellPages
{
	using namespace XWC3ShellPagesImpl;

	void OpenMainMenu()
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		H->ClearAll();
		TSharedRef<SShellMenu> M = SNew(SShellMenu).bPause(false);
		MainLive() = M;
		H->Push(SXWLayerHost::ELayer::Page, M, true, /*bOpaque*/ XWC3Shell::GetHost().bInGame);   // 局内打开主菜单：铺不透明底，局内界面不透出来（前台照旧露 3D 背景）
		H->KeepOnEsc(M);   // 主菜单 Esc 兜底不关（不然弹掉后只剩背景）
		Focus(M);
	}

	void CloseMainMenu()
	{
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ClearAll(); }
		MainLive().Reset();
	}

	void OpenPause()
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		if (PauseLive().IsValid()) { return; }
		TSharedRef<SShellMenu> M = SNew(SShellMenu).bPause(true);
		PauseLive() = M;
		H->Push(SXWLayerHost::ELayer::Panel, M);
		Focus(M);
	}

	void ClosePause()
	{
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (H.IsValid())
		{
			while (H->HasAny(SXWLayerHost::ELayer::Modal)) { H->Pop(SXWLayerHost::ELayer::Modal); }   // 暂停菜单自己的确认框；卡片层不是它开的，不动
			if (PauseLive().IsValid()) { H->Pop(SXWLayerHost::ELayer::Panel); }
		}
		PauseLive().Reset();
	}

	bool IsPauseOpen() { return PauseLive().IsValid(); }

	void OpenSettings(int32 Tab)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		TSharedRef<SSettings> S = SNew(SSettings).Tab(Tab);
		H->Push(SXWLayerHost::ELayer::Card, S);
		Focus(S);
	}

	void OpenSaves(bool bSave)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		TSharedRef<SSaves> S = SNew(SSaves).bSave(bSave);
		SavesLive() = S;
		H->Push(SXWLayerHost::ELayer::Card, S);
		Focus(S);
	}

	void CloseSaves()
	{
		TSharedPtr<SWidget> S = SavesLive().Pin();
		SavesLive().Reset();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (S.IsValid() && H.IsValid()) { H->Remove(SXWLayerHost::ELayer::Card, S); }
	}

	void OpenCredits()
	{
		if (TSharedPtr<SXWLayerHost> H = Host()) { H->Push(SXWLayerHost::ELayer::Card, Credits()); }
	}
}

namespace XWC3Shell
{
	using namespace XWC3ShellPagesImpl;

	void ShowDataErrors(const TArray<FString>& Errors)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid() || Errors.Num() == 0) { return; }
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (const FString& E : Errors) { List->AddSlot().AutoHeight()[Label(FText::FromString(E), Sans(ESize::S), Bad, true, 640.f)]; }
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(720.f).HeightOverride(560.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.Shell.DataErrors")))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(T(TEXT("UI.Shell.DataErrorsBody")), Sans(ESize::M), XWTheme::Text, true, 640.f)]
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(T(TEXT("UI.Shell.Back"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
					]
				]
			]);
	}

	void ShowNotice(const FText& Title, const FText& Body)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(520.f)
				[
					SNew(SPanelC3).Title(Title)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)[Label(Body, Sans(ESize::L), XWTheme::Text, true, 440.f)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SButtonC3).Kind(EButton::Main).Width(180.f).Text(T(TEXT("UI.Shell.Confirm"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
					]
				]
			]);
	}

	void ShowLoading(const FText& Txt)
	{
		TSharedPtr<SXWLayerHost> H = Host();
		if (!H.IsValid()) { return; }
		H->ClearAll();
		H->Push(SXWLayerHost::ELayer::Page, SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.015f, 0.025f, 0.85f)))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(Txt.IsEmpty() ? T(TEXT("UI.Shell.Loading")) : Txt, Kai(ESize::Heading2, true), Cream)]);
	}
}
