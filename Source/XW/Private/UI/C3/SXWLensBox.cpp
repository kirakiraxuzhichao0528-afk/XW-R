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
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace XWC3LensImpl
{
	bool& Legend() { static bool V = false; return V; }

	AXWDemoPlayerController* Controller()
	{
		UWorld* W = GWorld;
		return W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr;
	}

	struct FLensDef { EXWLens Lens; const TCHAR* Key; };
	const FLensDef Lenses[] = { { EXWLens::None, TEXT("UI.Overlay.Lens.Map") }, { EXWLens::Improve, TEXT("UI.Overlay.Lens.Improve") }, { EXWLens::Faith, TEXT("UI.Overlay.Lens.Faith") }, { EXWLens::Posts, TEXT("UI.Overlay.Lens.Work") } };

	/** 图例的三组（O14）：组名、几行（标名键、悬停一句键） */
	struct FLegendRow { const TCHAR* Name; const TCHAR* Tip; };
	const FLegendRow CityRows[] = { { TEXT("UI.Overlay.Legend.War"), TEXT("UI.Overlay.Legend.WarTip") }, { TEXT("UI.Overlay.Legend.Flood"), TEXT("UI.Overlay.Legend.FloodTip") }, { TEXT("UI.Overlay.Legend.Drought"), TEXT("UI.Overlay.Legend.DroughtTip") }, { TEXT("UI.Overlay.Legend.Alert"), TEXT("UI.Overlay.Legend.AlertTip") } };
	const FLegendRow GroundRows[] = { { TEXT("UI.Overlay.Volcano"), TEXT("UI.Overlay.Legend.VolcanoTip") }, { TEXT("UI.Overlay.Omen"), TEXT("UI.Overlay.Legend.OmenTip") }, { TEXT("UI.Overlay.Legend.Outer"), TEXT("UI.Overlay.Legend.OuterTip") }, { TEXT("UI.Overlay.Legend.Site"), TEXT("UI.Overlay.Legend.SiteTip") }, { TEXT("UI.Overlay.Legend.Work"), TEXT("UI.Overlay.Legend.WorkTip") }, { TEXT("UI.Overlay.Legend.Ultimate"), TEXT("UI.Overlay.Legend.UltimateTip") } };
	const FLegendRow PowerRows[] = { { TEXT("UI.Overlay.Presence"), TEXT("UI.Overlay.Legend.PresenceTip") }, { TEXT("UI.Overlay.Avatar"), TEXT("UI.Overlay.Legend.AvatarTip") } };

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
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (const FLensDef& D : Lenses)
			{
				const EXWLens L = D.Lens;
				const bool bOn = Shown == L;
				Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([L]() { if (AXWDemoPlayerController* P = Controller()) { P->SetLens(L); } return FReply::Handled(); })
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bOn ? RedTab : Panel2).Padding(FMargin(12.f, 6.f))
						[Label(XWText::Get(D.Key), Sans(ESize::S, bOn), bOn ? GoldLight : Cream)]
					]
				];
			}
			Row->AddSlot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([]() { Legend() = !Legend(); return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bShownLegend ? RedTab : Panel2).Padding(FMargin(12.f, 6.f))
					[Label(XWText::Get(bShownLegend ? TEXT("UI.Overlay.LegendClose") : TEXT("UI.Overlay.Legend")), Sans(ESize::S), Cream)]
				]
			];
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			if (bShownLegend)
			{
				auto Group = [&V](const TCHAR* Head, const FLegendRow* Rows, int32 N)
				{
					V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)[Label(XWText::Get(Head), Kai(ESize::L, true), Gold)];
					for (int32 I = 0; I < N; ++I)
					{
						const FText Name = XWText::Get(Rows[I].Name);
						const FText Tip = XWText::Get(Rows[I].Tip);
						V->AddSlot().AutoHeight().Padding(10.f, 1.f)[WithTip(Label(Name, Sans(ESize::S), XWTheme::Text), [Name, Tip](int32) { FTipContent T; T.Title = Name; T.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 280.f)); return T; })];
					}
				};
				Group(TEXT("UI.Overlay.Group.City"), CityRows, UE_ARRAY_COUNT(CityRows));
				Group(TEXT("UI.Overlay.Group.Ground"), GroundRows, UE_ARRAY_COUNT(GroundRows));
				Group(TEXT("UI.Overlay.Group.Power"), PowerRows, UE_ARRAY_COUNT(PowerRows));
				V->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 6.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]];
			}
			V->AddSlot().AutoHeight()[Row];
			Body->SetContent(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 210))).Padding(FMargin(10.f, 8.f))[V]);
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

	void DevLegend() { Legend() = !Legend(); }   // 开发命令：展开 / 收起图例
}
