// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWLensBox.h"

#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Game/XWDemoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace XWC3LensImpl
{
	bool& Legend() { static bool bValue = false; return bValue; }

	AXWDemoPlayerController* Controller()
	{
		UWorld* W = GWorld;
		return W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr;
	}

	struct FLensDef { EXWLens Lens; const TCHAR* Key; };
	const FLensDef Lenses[] = { { EXWLens::None, TEXT("UI.Overlay.Lens.Map") }, { EXWLens::Improve, TEXT("UI.Overlay.Lens.Improve") }, { EXWLens::Faith, TEXT("UI.Overlay.Lens.Faith") }, { EXWLens::Posts, TEXT("UI.Overlay.Lens.Work") } };

	/** 图例的三组（O14）：组名、几行（图标、标名键、悬停一句键、右边一句短说明键；样张 33 .legend .li） */
	struct FLegendRow { const TCHAR* Icon; const TCHAR* Name; const TCHAR* Tip; const TCHAR* Note; };
	const FLegendRow CityRows[] = { { TEXT("alert/war"), TEXT("UI.Overlay.Legend.War"), TEXT("UI.Overlay.Legend.WarTip"), nullptr }, { TEXT("city/i-flood"), TEXT("UI.Overlay.Legend.Flood"), TEXT("UI.Overlay.Legend.FloodTip"), TEXT("UI.Overlay.Legend.FloodNote") },
		{ TEXT("city/i-drought"), TEXT("UI.Overlay.Legend.Drought"), TEXT("UI.Overlay.Legend.DroughtTip"), nullptr }, { nullptr, TEXT("UI.Overlay.Legend.Alert"), TEXT("UI.Overlay.Legend.AlertTip"), TEXT("UI.Overlay.Legend.AlertNote") } };
	const FLegendRow GroundRows[] = { { TEXT("city/i-volcano"), TEXT("UI.Overlay.Volcano"), TEXT("UI.Overlay.Legend.VolcanoTip"), TEXT("UI.Overlay.Legend.VolcanoNote") }, { TEXT("alert/omen"), TEXT("UI.Overlay.Omen"), TEXT("UI.Overlay.Legend.OmenTip"), TEXT("UI.Overlay.Legend.OmenNote") },
		{ TEXT("alert/omen"), TEXT("UI.Overlay.Legend.Outer"), TEXT("UI.Overlay.Legend.OuterTip"), nullptr }, { TEXT("deco/w-site"), TEXT("UI.Overlay.Legend.Site"), TEXT("UI.Overlay.Legend.SiteTip"), nullptr },
		{ TEXT("deco/w-fight"), TEXT("UI.Overlay.Legend.Work"), TEXT("UI.Overlay.Legend.WorkTip"), nullptr }, { TEXT("seal/waxdoor"), TEXT("UI.Overlay.Legend.Ultimate"), TEXT("UI.Overlay.Legend.UltimateTip"), nullptr } };
	const FLegendRow PowerRows[] = { { TEXT("oracle/g-eye"), TEXT("UI.Overlay.Presence"), TEXT("UI.Overlay.Legend.PresenceTip"), TEXT("UI.Overlay.Legend.PresenceNote") }, { TEXT("menu/presence"), TEXT("UI.Overlay.Avatar"), TEXT("UI.Overlay.Legend.AvatarTip"), nullptr } };

	const FSlateBrush* WhiteB() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	/** 墨框 2px + 内 1px 线 + 底色（样张 33 .lens / .legend 的框） */
	TSharedRef<SWidget> InkBox(const FLinearColor& Fill, const FMargin& Pad, const TSharedRef<SWidget>& Content)
	{
		return SNew(SBorder).BorderImage(WhiteB()).BorderBackgroundColor(XWTheme::Ink).Padding(2.f)
			[SNew(SBorder).BorderImage(WhiteB()).BorderBackgroundColor(XWTheme::Line).Padding(1.f)
				[SNew(SBorder).BorderImage(WhiteB()).BorderBackgroundColor(Fill).Padding(Pad)[Content]]];
	}

	/** 透镜盒的一个钮（样张 33 .lens .lb span）：60 x 30，凹底细框；当前的暗红底、下沿 3px 朱线；「图例」钮窄、金字 */
	TSharedRef<SWidget> LensButton(const FText& Txt, bool bOn, bool bLegendKey, FSimpleDelegate OnClick)
	{
		using namespace XWTheme;
		using namespace XWC3;
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([OnClick]() { OnClick.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(WhiteB()).BorderBackgroundColor(Line2).Padding(1.5f)
				[
					SNew(SBox).MinDesiredWidth(bLegendKey ? 44.f : 60.f).HeightOverride(27.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(WhiteB()).ColorAndOpacity(FSlateColor(bOn ? RedTab : Ink2))]
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f))[Label(Txt, Sans(ESize::M), bLegendKey ? Gold : bOn ? Cream : Dim)]
						+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(3.f).Visibility(bOn ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[SNew(SImage).Image(WhiteB()).ColorAndOpacity(FSlateColor(Red))]]
					]
				]
			];
	}

	class SLensBox : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLensBox) {}
		SLATE_END_ARGS()
		static TWeakPtr<SLensBox>& Live() { static TWeakPtr<SLensBox> V; return V; }
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Body, SBox)]; Rebuild(); }
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			const AXWDemoPlayerController* PC = Controller();
			const EXWLens Now2 = PC ? PC->GetLens() : EXWLens::None;
			if (Now2 != Shown || Legend() != bShownLegend) { Rebuild(); }
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const AXWDemoPlayerController* PC = Controller();
			Shown = PC ? PC->GetLens() : EXWLens::None;
			bShownLegend = Legend();
			// 样张 33（巡检 F4 / F5）：透镜钮一排（当前的下沿朱线），「图例」金字、与透镜钮隔开；图例是透镜盒上方单独一块不透明的板
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (const FLensDef& D : Lenses)
			{
				const EXWLens L = D.Lens;
				Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[LensButton(XWText::Get(D.Key), Shown == L, false, FSimpleDelegate::CreateLambda([L]() { if (AXWDemoPlayerController* P = Controller()) { P->SetLens(L); } }))];
			}
			Row->AddSlot().AutoWidth().Padding(10.f, 0.f, 0.f, 0.f)
			[LensButton(XWText::Get(bShownLegend ? TEXT("UI.Overlay.LegendClose") : TEXT("UI.Overlay.Legend")), bShownLegend, true, FSimpleDelegate::CreateLambda([]() { Legend() = !Legend(); }))];
			TSharedRef<SVerticalBox> Outer = SNew(SVerticalBox);
			if (bShownLegend)
			{
				TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
				FSlateFontInfo HeadFont = Kai(ESize::S, true);
				HeadFont.LetterSpacing = 160;
				auto Group = [&V, &HeadFont](const TCHAR* Head, const FLegendRow* Rows, int32 N, bool bFirst)
				{
					V->AddSlot().AutoHeight().Padding(0.f, bFirst ? 0.f : 6.f, 0.f, 4.f)[Label(XWText::Get(Head), HeadFont, Gold)];
					for (int32 I = 0; I < N; ++I)
					{
						const FText Name = XWText::Get(Rows[I].Name);
						const FText Tip = XWText::Get(Rows[I].Tip);
						TSharedRef<SWidget> Ico = SNew(SBox).WidthOverride(20.f).HeightOverride(20.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
							[
								Rows[I].Icon ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Image(Rows[I].Icon)))
									: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)[SNew(SImage).Image(WhiteB()).ColorAndOpacity(FSlateColor(Red))])
							];
						V->AddSlot().AutoHeight()
						[
							SNew(SBox).MinDesiredHeight(24.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Ico]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)   // 标名是名词虚线，悬停一句（样张 U8）
								[SNew(STerm).Text(Name).Level(1).Tip([Name, Tip](int32) { FTipContent T; T.Title = Name; T.bTitleGod = true; T.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 280.f)); return T; })]
								+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
								[Label(Rows[I].Note ? XWText::Get(Rows[I].Note) : FText::GetEmpty(), Sans(ESize::ExtraSmall), Dim)]
							]
						];
					}
				};
				Group(TEXT("UI.Overlay.Group.City"), CityRows, UE_ARRAY_COUNT(CityRows), true);
				Group(TEXT("UI.Overlay.Group.Ground"), GroundRows, UE_ARRAY_COUNT(GroundRows), false);
				Group(TEXT("UI.Overlay.Group.Power"), PowerRows, UE_ARRAY_COUNT(PowerRows), false);
				Outer->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 8.f)[SNew(SBox).WidthOverride(320.f)[InkBox(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 255)), FMargin(12.f, 10.f), V)]];   // 不透明：底下地形不透出来
			}
			Outer->AddSlot().AutoHeight().HAlign(HAlign_Left)[InkBox(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 230)), FMargin(8.f), Row)];
			Body->SetContent(Outer);
		}
	private:
		TSharedPtr<SBox> Body;
		EXWLens Shown = EXWLens::Num;
		bool bShownLegend = false;
	};
}

namespace XWC3Lens
{
	using namespace XWC3LensImpl;

	TSharedRef<SWidget> MakeBox()
	{
		TSharedRef<SLensBox> S = SNew(SLensBox);
		SLensBox::Live() = S;
		return S;
	}

	void DevSet(const FString& Name)
	{
		AXWDemoPlayerController* PC = Controller();
		if (!PC) { return; }
		const EXWLens L = Name.Equals(TEXT("Improve"), ESearchCase::IgnoreCase) ? EXWLens::Improve : Name.Equals(TEXT("Faith"), ESearchCase::IgnoreCase) ? EXWLens::Faith : Name.Equals(TEXT("Work"), ESearchCase::IgnoreCase) ? EXWLens::Posts : EXWLens::None;
		PC->SetLens(L);
	}

	void DevLegend() { Legend() = !Legend(); }

	bool IsLegendOpen() { return Legend(); }   // 开发命令：展开 / 收起图例
}
