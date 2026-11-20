// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"

/**
 * 只读面板的折叠块（C3 第 12 步起，人物面板、星位图用）：P8 的样子，块头左边金三角与标题，紧跟一句结论（U6，会出事的红），
 * 再跟一行摘要，右边可放一个跳转链接；左键块头展开 / 收起。展开与否放在调用方给的 bool 里（界面自己记，不进存档；
 * 那个 bool 要放在地址不会变的地方，如 TSharedRef<bool>）。
 */
namespace XWC3
{
	class SConclusionFold : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SConclusionFold) : _bDanger(false), _OpenFlag(nullptr) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(FText, Conclusion)
			SLATE_ARGUMENT(bool, bDanger)
			SLATE_ARGUMENT(FText, Summary)
			SLATE_ARGUMENT(TSharedPtr<SWidget>, Jump)
			SLATE_ARGUMENT(bool*, OpenFlag)
			SLATE_ARGUMENT(FString, Icon)   // 块标题前 26 的图标（Content/XW/UI/C3 下的名字）；空 = 不画（巡检 F4，样张 20 .fd .hd .ic）
		SLATE_END_ARGS()

		void Construct(const FArguments& A)
		{
			using namespace XWTheme;
			OpenFlag = A._OpenFlag;
			FSlateFontInfo F = Kai(ESize::L, true);
			F.LetterSpacing = 125;
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
			if (!A._Icon.IsEmpty())
			{
				H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)[SNew(SImage).Image(Image(A._Icon)).ColorAndOpacity(FSlateColor(Gold))]];
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(A._Title, F, Gold)];
			if (!A._Conclusion.IsEmpty()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[Label(A._Conclusion, Sans(ESize::M, true), A._bDanger ? Bad : Cream)]; }
			H->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[Label(A._Summary, Sans(ESize::S), Dim)];
			if (A._Jump.IsValid()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[A._Jump.ToSharedRef()]; }
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(FMargin(36.f, 0.f, 14.f, 0.f))
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
					{
						if (E.GetEffectingButton() != EKeys::LeftMouseButton || !OpenFlag) { return FReply::Unhandled(); }
						*OpenFlag = !*OpenFlag;
						return FReply::Handled();
					})
					[SNew(SBox).HeightOverride(40.f).VAlign(VAlign_Center)[H]]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).Padding(FMargin(16.f, 10.f, 16.f, 12.f)).Visibility_Lambda([this]() { return OpenFlag && *OpenFlag ? EVisibility::Visible : EVisibility::Collapsed; })
					[A._Content.Widget]
				]
			];
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			using namespace XWTheme;
			const FVector2f Sz = FVector2f(Geo.GetLocalSize());
			const bool bOpen = OpenFlag && *OpenFlag;
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, Sz, Ink2);
			PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(Sz.X - 3.f, 40.f), bOpen ? RedTab : XWTheme::Panel2);
			PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, Sz, bOpen ? FLinearColor(Gold.R, Gold.G, Gold.B, 0.6f) : Line2, 1.5f, FLinearColor::Transparent, 0.f);
			const FVector2f C(22.f, 21.5f);
			TArray<FVector2f> Tri = bOpen
				? TArray<FVector2f>{ C + FVector2f(-6.f, -4.5f), C + FVector2f(6.f, -4.5f), C + FVector2f(0.f, 4.5f) }
				: TArray<FVector2f>{ C + FVector2f(-4.5f, -6.f), C + FVector2f(4.5f, 0.f), C + FVector2f(-4.5f, 6.f) };
			XWC3::PaintPolygon(Out, Layer + 1, Geo, Tri, Gold);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}

	private:
		bool* OpenFlag = nullptr;
	};
}
