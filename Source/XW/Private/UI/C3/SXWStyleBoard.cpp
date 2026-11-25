// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWStyleBoard.h"
#include "Widgets/Layout/SScaleBox.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

namespace XWC3Board
{
	FText T(const TCHAR* Key) { return XWText::Get(*(FString(TEXT("UI.Board.")) + Key)); }

	/** 小节名（金色文楷，样式板自己用） */
	TSharedRef<SWidget> Section(const TCHAR* Key)
	{
		using namespace XWTheme; using namespace XWC3;

		FSlateFontInfo F = Kai(ESize::ExtraLarge, true);
		F.LetterSpacing = 110;
		return SNew(SBox).Padding(FMargin(0.f, 0.f, 0.f, 8.f))[Label(T(Key), F, Gold)];
	}

	TSharedRef<SWidget> Row(std::initializer_list<TSharedRef<SWidget>> Items, float Gap = 6.f)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (const TSharedRef<SWidget>& W : Items) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[W]; }
		return H;
	}

	/** 名词「神性」的两层悬停（第 2 层里的名词不出提示） */
	XWC3::FTipContent DivinityTip(int32 Level)
	{
		using namespace XWTheme; using namespace XWC3;

		FTipContent C;
		C.Title = T(TEXT("Tip.DivTitle"));
		C.bTitleGod = true;
		C.PinnedLabel = T(TEXT("Tip.Pinned"));
		C.Rows.Add(SNew(SWrapBox).UseAllottedSize(true)   // 一句里夹一个名词：放不下就把名词换到下一行，不伸出提示框
			+ SWrapBox::Slot()[Label(T(TEXT("Tip.DivBodyA")), Sans(ESize::M), XWTheme::Text)]
			+ SWrapBox::Slot().Padding(2.f, 0.f, 0.f, 0.f)[SNew(STerm).Text(T(TEXT("Term.Listen"))).Level(2).Tip([](int32 L)
			{
				FTipContent D;
				D.Title = T(TEXT("Term.Listen"));
				D.bTitleGod = true;
				D.PinnedLabel = T(TEXT("Tip.Pinned"));
				D.Rows.Add(Label(T(TEXT("Tip.ListenBody")), Sans(ESize::M), XWTheme::Text, true));
				D.Flavor = T(TEXT("Tip.Second"));
				return D;
			})]);
		C.Rows.Add(Label(T(TEXT("Tip.DivBodyB")), Sans(ESize::M), XWTheme::Text, true));
		C.Rows.Add(Label(T(TEXT("Tip.DivRow")), Sans(ESize::M), Dim, true));
		C.Flavor = T(TEXT("Tip.DivFlavor"));
		return C;
	}

	/** 强弱（U4，样张 00 第三屏 .lvl）：五颗菱形，亮的朱底墨边、灭的凹底暗金边 */
	class SLevelDiamonds : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLevelDiamonds) : _Lit(0), _Count(5) {}
			SLATE_ARGUMENT(int32, Lit)
			SLATE_ARGUMENT(int32, Count)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Lit = A._Lit; Count = FMath::Max(1, A._Count); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Count * 17.0 + (Count - 1) * 3.0, 17.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FLinearColor Edge = FLinearColor::FromSRGBColor(FColor(0x6b, 0x5a, 0x3a));
			for (int32 I = 0; I < Count; ++I)
			{
				const FVector2f C(I * 20.f + 8.5f, 8.5f);
				const bool bOn = I < Lit;
				auto Diamond = [&C](float R) { return TArray<FVector2f>{ C + FVector2f(0.f, -R), C + FVector2f(R, 0.f), C + FVector2f(0.f, R), C + FVector2f(-R, 0.f) }; };
				XWC3::PaintPolygon(Out, Layer, Geo, Diamond(8.5f), bOn ? XWTheme::Ink : Edge);
				XWC3::PaintPolygon(Out, Layer + 1, Geo, Diamond(6.4f), bOn ? XWTheme::Red : XWTheme::Ink2);
			}
			return Layer + 1;
		}
	private:
		int32 Lit = 0;
		int32 Count = 5;
	};

	/** 读数格（样张 00 第三屏 .rd）：凹底细框，圆托图标 + 名 + 数 */
	TSharedRef<SWidget> ReadCell(const TCHAR* Icon, const TCHAR* NameKey, int32 Value)
	{
		using namespace XWTheme; using namespace XWC3;

		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(10.f, 0.f, 12.f, 0.f))
				[
					SNew(SBox).HeightOverride(37.f).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)
							[
								SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))]
								+ SOverlay::Slot().Padding(5.f)[SNew(SImage).Image(Image(Icon))]
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(T(NameKey), Sans(ESize::M), Dim)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::AsNumber(Value), Sans(ESize::L, true), Cream)]
					]
				]
			];
	}
}

void SXWStyleBoard::Construct(const FArguments& InArgs)
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	if (InArgs._bCourtPage)
	{
		ChildSlot
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0d, 0x0a, 0x0f))).Padding(0.f)
			[
				MakeCourtPage()
			]
		];
		return;
	}

	TSharedRef<SVerticalBox> Page = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeTopRow()]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
		[
			AlertRow(T(TEXT("Alerts")), {
				{ TEXT("war"), true, 0, T(TEXT("Alert.War")) },
				{ TEXT("exposed"), true, 1, T(TEXT("Alert.Exposed")) },
				{ TEXT("volcano"), true, 0, T(TEXT("Alert.Volcano")) },
				{ TEXT("unpaid"), false, 1, T(TEXT("Alert.Unpaid")) },
				{ TEXT("faction"), false, 1, T(TEXT("Alert.Faction")) },
				{ TEXT("graft"), false, 1, T(TEXT("Alert.Graft")) },
				{ TEXT("captive"), false, 1, T(TEXT("Alert.Captive")) },
				{ TEXT("vacancy"), false, 1, T(TEXT("Alert.Vacancy")) },
				{ TEXT("outbid"), false, 1, T(TEXT("Alert.Outbid")) },
			})
		];
	if (!AreFontsLoaded())
	{
		Page->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)[Label(T(TEXT("FontWarn")), Sans(ESize::S), Bad)];
	}
	Page->AddSlot().FillHeight(1.f).Padding(22.f, 14.f, 22.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 22.f, 0.f)[MakeColumnA()]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 22.f, 0.f)[MakeColumnB()]
		+ SHorizontalBox::Slot().FillWidth(1.f)[MakeColumnC()]
	];
	Page->AddSlot().AutoHeight().Padding(10.f, 4.f, 10.f, 8.f)
	[
		Keys({
			{ XWText::Get(TEXT("UI.Key.Hover")), T(TEXT("Key.Hover")) },
			{ XWText::Get(TEXT("UI.Key.Middle")), T(TEXT("Key.Pin")) },
			{ XWText::Get(TEXT("UI.Key.Right")), T(TEXT("Key.Right")) },
			{ FText::FromString(TEXT("Esc")), T(TEXT("Key.Esc")) },
		})
	];

	ChildSlot
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0d, 0x0a, 0x0f))).Padding(0.f)
		[
			// 内容比设计框宽、高时整页等比缩小（只缩不放），右栏与底行不出框
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Center).VAlign(VAlign_Top)
			[SNew(SBox).WidthOverride(1600.f)[Page]]
		]
	];
}

TSharedRef<SWidget> SXWStyleBoard::MakeTopRow()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0e, 0x0a, 0x11))).Padding(FMargin(18.f, 10.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[Cell(FText::GetEmpty(), T(TEXT("Year")), T(TEXT("Era")), true)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[Cell(T(TEXT("NextCourt")), T(TEXT("NextCourtValue")), FText::GetEmpty())]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(T(TEXT("Title")), Kai(ESize::ExtraLarge, true), Dim)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)[Cell(T(TEXT("Gold")), T(TEXT("GoldValue")), T(TEXT("GoldSub")))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)[Cell(T(TEXT("Divinity")), T(TEXT("DivinityValue")), T(TEXT("DivinitySub")), false, true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
		[CloseButton(FSimpleDelegate::CreateLambda([]() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ClearAll(); } }))]
	];
}

TSharedRef<SWidget> SXWStyleBoard::MakeColumnA()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	// 颜色：名字 + 色块
	struct FSwatch { const TCHAR* Key; FLinearColor C; };
	const FSwatch Swatches[] = {
		{ TEXT("Color.Ink"), Ink }, { TEXT("Color.Ink2"), Ink2 }, { TEXT("Color.Panel"), XWTheme::Panel }, { TEXT("Color.Panel2"), XWTheme::Panel2 },
		{ TEXT("Color.Slot"), XWTheme::Slot }, { TEXT("Color.Line"), Line }, { TEXT("Color.Line2"), Line2 }, { TEXT("Color.Line3"), Line3 },
		{ TEXT("Color.RedTab"), RedTab }, { TEXT("Color.Cream"), Cream }, { TEXT("Color.Text"), XWTheme::Text }, { TEXT("Color.Dim"), Dim },
		{ TEXT("Color.Red"), Red }, { TEXT("Color.Gold"), Gold }, { TEXT("Color.God"), God }, { TEXT("Color.Voice"), Voice },
		{ TEXT("Color.Good"), Good }, { TEXT("Color.Bad"), Bad }, { TEXT("Color.Wood"), WoodLine },
	};
	TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0, 6.0));
	for (const FSwatch& S : Swatches)
	{
		Wrap->AddSlot()
		[
			SNew(SBox).WidthOverride(62.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line).Padding(1.f)[SNew(SBox).WidthOverride(30.f).HeightOverride(22.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(S.C))]]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(T(S.Key), Sans(ESize::ExtraSmall), Dim, true, 62.f)]   // 名字长（日文）折行，不截
			]
		];
	}

	const FSlateFontInfo Body = Sans(ESize::B);
	TSharedRef<SWidget> Person = SNew(SPanelC3).Title(T(TEXT("PanelPerson"))).Padding(FMargin(30.f, 40.f, 30.f, 36.f))   // 下边多留：味道句不压左下角花
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("PersonBody")), Body, XWTheme::Text, true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			Row({
				SNew(SLink).Text(T(TEXT("Valusia"))),
				Label(T(TEXT("To")), Body, XWTheme::Text),
				SNew(SLink).Text(T(TEXT("Hem"))),
				Label(T(TEXT("War")), Body, XWTheme::Text),
			}, 4.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			Row({
				Label(T(TEXT("TermLead")), Body, XWTheme::Text),
				SNew(STerm).Text(T(TEXT("Term.Divinity"))).Level(1).Tip(&DivinityTip),
				Label(T(TEXT("TermTail")), Body, XWTheme::Text),
			}, 2.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			Row({
				Label(T(TEXT("RightClick")), Body, XWTheme::Text),
				SNew(SLink).Text(T(TEXT("Karis"))).Menu([]() { return MakeMenu(); }),
			}, 4.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			Row({
				Portrait(TEXT("pframe"), Cream, 64.f),   // 半身像骨白（样张 #fbecc9）；暗框的人用次要字色
				Portrait(TEXT("pframered"), Cream, 64.f),
				Portrait(TEXT("pframedim"), Dim, 64.f),
				Picture(TEXT("frame/faceframe"), 52.f),
				Picture(TEXT("frame/facevac"), 52.f),
			}, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Label(T(TEXT("PersonFlavor")), Kai(ESize::B), Dim)]
	];

	FSlateFontInfo KaiLine = Kai(ESize::ExtraLarge);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.Color"))]
		+ SVerticalBox::Slot().AutoHeight()[Wrap]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Section(TEXT("Sec.Font"))]
		+ SVerticalBox::Slot().AutoHeight()[Row({ Label(T(TEXT("Kai")), Sans(ESize::ExtraSmall), Dim), Label(T(TEXT("KaiSample")), KaiLine, Cream) }, 12.f)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Row({ Label(T(TEXT("Sans")), Sans(ESize::ExtraSmall), Dim), Label(T(TEXT("SansSample")), Sans(ESize::B), XWTheme::Text) }, 12.f)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			Row({ Label(FText::FromString(TEXT("H2 28")), Kai(ESize::Heading2, true), Cream), Label(FText::FromString(TEXT("H3 22")), Kai(ESize::Heading3, true), Cream),
				Label(FText::FromString(TEXT("XL 18")), Kai(ESize::ExtraLarge, true), Gold), Label(FText::FromString(TEXT("L 16")), Sans(ESize::L), XWTheme::Text),
				Label(FText::FromString(TEXT("B 15")), Sans(ESize::B), XWTheme::Text), Label(FText::FromString(TEXT("M 14")), Sans(ESize::M), XWTheme::Text),
				Label(FText::FromString(TEXT("S 13")), Sans(ESize::S), Dim), Label(FText::FromString(TEXT("XS 12")), Sans(ESize::ExtraSmall), Dim) }, 10.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 32.f, 0.f, 0.f)[Person];
}

TSharedRef<SWidget> SXWStyleBoard::MakeColumnB()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	TSharedRef<SWidget> GodPanel = SNew(SPanelC3).Kind(EPanel::God).Title(T(TEXT("PanelGod")))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(T(TEXT("GodNeed")), Sans(ESize::B), Bad)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Top)
			[SNew(SButtonC3).Kind(EButton::Main).Width(210.f).Text(T(TEXT("EndYear"))).OnClicked(FSimpleDelegate::CreateSP(this, &SXWStyleBoard::OpenConfirm))]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Top)
			[SNew(SButtonC3).Kind(EButton::Main).Width(210.f).Text(T(TEXT("EndYear"))).bEnabled(false).Why(T(TEXT("EndYearWhy")))]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center)[SNew(SButtonC3).Kind(EButton::God).Width(210.f).Text(T(TEXT("Cast")))]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Second).Text(T(TEXT("BackCourt")))]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f).HAlign(HAlign_Center)
		[
			Row({ SNew(SButtonC3).Kind(EButton::Paper).Text(T(TEXT("Seal"))), SNew(SButtonC3).Kind(EButton::PaperLine).Text(T(TEXT("Shelve"))) }, 14.f)
		]
	];

	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const TCHAR* TabKeys[] = { TEXT("Tab.Overview"), TEXT("Tab.Relations"), TEXT("Tab.Life"), TEXT("Tab.Mood") };
	for (int32 I = 0; I < 4; ++I)
	{
		Tabs->AddSlot().FillWidth(I == 3 ? 1.7f : 1.f).Padding(0.f, 0.f, I < 3 ? 6.f : 0.f, 0.f)
		[
			SNew(STab).Text(T(TabKeys[I])).bDot(I == 1)
			.bOn_Lambda([this, I]() { return Tab == I; })
			.OnClicked(FSimpleDelegate::CreateLambda([this, I]() { Tab = I; }))
		];
	}

	struct FPart { const TCHAR* Key; FLinearColor C; };
	auto Sum = [](std::initializer_list<FPart> Parts)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (const FPart& P : Parts) { H->AddSlot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)[Label(T(P.Key), Sans(ESize::S), P.C)]; }
		return H;
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.Panel"))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)[GodPanel]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)[Section(TEXT("Sec.Tab"))]
		+ SVerticalBox::Slot().AutoHeight()[Tabs]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[Section(TEXT("Sec.Fold"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SFold).Title(T(TEXT("Fold.Battle"))).bOpen(true)
			.Summary(Sum({ { TEXT("Fold.BattleSum"), Bad }, { TEXT("Fold.BattleSum2"), XWTheme::Text }, { TEXT("Fold.BattleSum3"), Gold } }))
			[Label(T(TEXT("Fold.BattleBody")), Sans(ESize::B), XWTheme::Text, true)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
		[
			SNew(SFold).Title(T(TEXT("Fold.Loot"))).Summary(Sum({ { TEXT("Fold.LootSum"), XWTheme::Text } }))
			[Label(T(TEXT("Fold.LootBody")), Sans(ESize::B), XWTheme::Text, true)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
		[
			SNew(SFold).Title(T(TEXT("Fold.Around"))).Summary(Sum({ { TEXT("Fold.AroundSum"), Good } }))
			[Label(T(TEXT("Fold.AroundBody")), Sans(ESize::B), XWTheme::Text, true)]
		];
}

TSharedRef<SWidget> SXWStyleBoard::MakeColumnC()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	auto BarRow = [](const TCHAR* Key, float F, const FLinearColor& C)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(52.f)[Label(T(Key), Sans(ESize::S), Dim)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(F, C, 200.f)];
	};
	// 静态的悬停（钉住的第一层 + 第二层），截图里看得到；真的悬停在左栏「神性」上
	FTipContent Second;
	Second.Title = T(TEXT("Term.Listen"));
	Second.bTitleGod = true;
	Second.Rows.Add(Label(T(TEXT("Tip.ListenBody")), Sans(ESize::M), XWTheme::Text, true));
	Second.Flavor = T(TEXT("Tip.Second"));

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.Bar"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[BarRow(TEXT("Bar.Divinity"), 0.57f, God)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[BarRow(TEXT("Bar.Blood"), 0.8f, Red)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[BarRow(TEXT("Bar.Progress"), 0.5f, Gold)]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18.f, 0.f, 0.f, 0.f)
			[CompareBar(T(TEXT("Cmp.Ours")), T(TEXT("Cmp.Theirs")), 0.66f, T(TEXT("Cmp.Word")), T(TEXT("Cmp.Tip")), 200.f)]
		]
		// 强弱（U4）与读数格 · 关闭（样张 00 第三屏）
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 30.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.Level"))]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Row({ SNew(SLevelDiamonds).Lit(5), Label(T(TEXT("Level.Deadly")), Sans(ESize::M), Bad),
						SNew(SBox).WidthOverride(18.f), SNew(SLevelDiamonds).Lit(2), Label(T(TEXT("Level.Easy")), Sans(ESize::M), XWTheme::Text) }, 8.f)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.ReadClose"))]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Row({ ReadCell(TEXT("deco/w-site"), TEXT("Read.Found"), 4), ReadCell(TEXT("deco/w-fight"), TEXT("Read.Fighting"), 1),
						CloseButton(FSimpleDelegate()) }, 10.f)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Section(TEXT("Sec.Quote"))]
		+ SVerticalBox::Slot().AutoHeight()[Quote(T(TEXT("Quote.God")), false, 460.f)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Quote(T(TEXT("Quote.Voice")), true, 460.f)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Section(TEXT("Sec.Tip"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[TipBox(DivinityTip(1), true, 270.f)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(10.f, 70.f, 0.f, 0.f)[TipBox(Second, false, 210.f)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)[Section(TEXT("Sec.Seal"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ Picture(TEXT("seal/wax"), 40.f), Picture(TEXT("seal/waxdoor"), 40.f), Picture(TEXT("seal/medal"), 48.f), Picture(TEXT("seal/medring"), 44.f),
				Picture(TEXT("seal/medred"), 44.f), Picture(TEXT("seal/medgod"), 44.f), Picture(TEXT("seal/medlock"), 44.f), Picture(TEXT("seal/mednext"), 44.f),
				Picture(TEXT("deco/orn"), 40.f), Picture(TEXT("deco/scroll"), 40.f) }, 8.f)
		];
}

// 样式板第二页的中栏：祈愿栏、角上的小钮与折尾缎带钮、结束临世钮
static TSharedRef<SWidget> MakeCourtPageRight(const TSharedRef<XWC3::SRack>& Rack)
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	return SNew(SVerticalBox)
		// 祈愿栏
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.CourtRack"))]
		+ SVerticalBox::Slot().AutoHeight()[Row({ SNew(SBox).WidthOverride(78.f)[Rack] }, 0.f)]
		// 角上的小钮与折尾缎带钮
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Section(TEXT("Sec.CourtButtons"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ SmallButton(TEXT("menu/locate"), XWText::Get(TEXT("UI.Court.Map")), FText::GetEmpty(), true, FSimpleDelegate()),
				SmallButton(TEXT("icon/g-docs"), XWText::Get(TEXT("UI.Court.Edict")), XWTheme::Fmt(TEXT("UI.Court.EdictLeft"), TEXT("N"), XWText::Int(3)), false, FSimpleDelegate()) }, 12.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			Row({ SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Court.Continue"))),
				SNew(SButtonC3).Kind(EButton::FoldDark).Text(XWText::Get(TEXT("UI.Court.MapFirst"))) }, 16.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
		[
			// 「还有 N 份祈愿未处理」放到钮下方居中：不贴燕尾缺口，竖屏也不被裁
			SNew(SBox).WidthOverride(466.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SButtonC3).Kind(EButton::Main).Width(466.f).Text(XWText::Get(TEXT("UI.Court.End")))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
				[SNew(SBox).Visibility(EVisibility::HitTestInvisible)[Label(XWTheme::Fmt(TEXT("UI.Court.UnhandledLeft"), TEXT("N"), XWText::Int(3)), Sans(ESize::S), Cream)]]
			]
		];
}

TSharedRef<SWidget> SXWStyleBoard::MakeCourtPage()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	auto NoTip = [](int32) { return FTipContent(); };
	auto Caption = [](const TCHAR* Key) { return Label(T(Key), Sans(ESize::S), Dim); };
	auto Item = [&Caption](const TCHAR* Key, const TSharedRef<SWidget>& W)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[W]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Caption(Key)];
	};

	// 祈愿栏：三份，第一份急的压红火漆
	TSharedRef<SRack> Rack = SNew(SRack);
	TArray<FRackToken> Tokens;
	for (const TCHAR* Icon : { TEXT("ic-shield"), TEXT("ic-person"), TEXT("ic-crown"), TEXT("ic-grave"), TEXT("ic-chain") })
	{
		FRackToken R;
		R.Icon = Icon;
		R.bUrgent = Tokens.Num() == 0;
		Tokens.Add(R);
	}
	Rack->SetTokens(Tokens);
	auto Hub = [](const TCHAR* Seg, const TCHAR* Field) { return XWText::Get(*FString::Printf(TEXT("UI.Court.Hub.%s.%s"), Seg, Field)); };

	TSharedRef<SWidget> Left = SNew(SVerticalBox)
		// 段进度与次数菱形
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.CourtBar"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ Item(TEXT("Court.BarsNow"), SegmentBars(3, 1, XWText::Get(TEXT("UI.Court.Seg.Seg.Memorials")), NoTip)),
				Item(TEXT("Court.BarsDone"), SegmentBars(3, 3, XWTheme::Fmt(TEXT("UI.Court.FixedDone"), TEXT("Last"), XWText::Get(TEXT("UI.Court.Seg.Seg.Council"))), NoTip)) }, 40.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
		[
			Row({ Item(TEXT("Court.PipsSome"), Pips(XWText::Get(TEXT("UI.Court.Edicts")), 3, 1, NoTip)),
				Item(TEXT("Court.PipsNone"), Pips(XWText::Get(TEXT("UI.Court.Summons")), 2, 2, NoTip)) }, 40.f)
		]
		// 入口行：选中、平常、做不了
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Section(TEXT("Sec.CourtHub"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).WidthOverride(462.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(SHubRow).Icon(TEXT("g-docs")).Name(Hub(TEXT("Seg.Docs"), TEXT("Name"))).Desc(Hub(TEXT("Seg.Docs"), TEXT("Desc")))
					.Count(FText::AsNumber(5)).Unit(XWText::Get(TEXT("UI.Court.Copies"))).bSelected(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(SHubRow).Icon(TEXT("g-summon")).Name(Hub(TEXT("Seg.Summons"), TEXT("Name"))).Desc(Hub(TEXT("Seg.Summons"), TEXT("Desc")))
					.Prefix(XWText::Get(TEXT("UI.Court.Left"))).Count(FText::AsNumber(2)).Unit(XWText::Get(TEXT("UI.Court.Times"))).bSelected(false)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHubRow).Icon(TEXT("g-secret")).Name(Hub(TEXT("Seg.SecretOrder"), TEXT("Name"))).Desc(Hub(TEXT("Seg.SecretOrder"), TEXT("Desc")))
					.bEnabled(false).Why(T(TEXT("Court.HubWhy"))).bSelected(false)
				]
			]
		]
		// 祈愿牌：平常、悬停（缎带红、急的压火漆）
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Section(TEXT("Sec.Petition"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ Item(TEXT("Petition.Normal"), SNew(SPetitionCard).Icon(TEXT("ic-shield")).Title(XWText::Get(TEXT("MemorialCauses.CityHeld.Short"))).Scale(0.7f)),
				Item(TEXT("Petition.Hot"), SNew(SPetitionCard).Icon(TEXT("ic-crown")).Title(XWText::Get(TEXT("MemorialCauses.WarPlea.Short"))).Scale(0.7f).bUrgent(true).bHot(true)) }, 30.f)
		];

	TSharedRef<SWidget> Right = MakeCourtPageRight(Rack);

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(22.f, 14.f, 22.f, 0.f)
		[
			Row({ Label(T(TEXT("Title")), Kai(ESize::ExtraLarge, true), Dim), Label(T(TEXT("CourtPage")), Kai(ESize::ExtraLarge, true), Gold) }, 14.f)
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(22.f, 18.f, 22.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 40.f, 0.f)[Left]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 40.f, 0.f)[Right]
			+ SHorizontalBox::Slot().AutoWidth()[MakeOracleColumn()]
		];
}

TSharedRef<SWidget> SXWStyleBoard::MakeOracleColumn()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	auto Caption = [](const TCHAR* Key) { return Label(T(Key), Sans(ESize::S), Dim); };
	auto Item = [&Caption](const TCHAR* Key, const TSharedRef<SWidget>& W)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[W]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 6.f, 0.f, 0.f)[Caption(Key)];
	};
	// 神谕：塔罗牌（盖完成 / 未完成火漆）、花色圆托（亮、悬停、暗）、犹格的不满条（红的是这次涨的）
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Section(TEXT("Sec.OracleCard"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ Item(TEXT("Oracle.CardDone"), SNew(SOracleCard).Arcana(TEXT("Emperor")).Scale(0.4f).Seal(EOracleSeal::Done)),
				Item(TEXT("Oracle.CardFailed"), SNew(SOracleCard).Arcana(TEXT("Tower")).Scale(0.4f).Seal(EOracleSeal::Failed)) }, 34.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Section(TEXT("Sec.OracleSuit"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ Item(TEXT("Oracle.SuitLit"), SuitToken(TEXT("Wands"), true, false, 48.f)),
				Item(TEXT("Oracle.SuitHot"), SuitToken(TEXT("Cups"), true, true, 48.f)),
				Item(TEXT("Oracle.SuitOff"), SuitToken(TEXT("Swords"), false, false, 48.f)),
				Item(TEXT("Oracle.SuitOff"), SuitToken(TEXT("Pentacles"), false, false, 48.f)) }, 16.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
		[
			Item(TEXT("Oracle.Bar"), Row({ Label(XWText::Get(TEXT("UI.Oracle.Displeasure")), Sans(ESize::B), Dim), DispleasureBar(25.f, 100.f, 100.f, 160.f) }, 10.f))
		]
		// 批阅文书的五枚印
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[Section(TEXT("Sec.DocSeal"))]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Row({ SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SImage).Image(Image(TEXT("docs/s-ok")))],
				SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SImage).Image(Image(TEXT("docs/s-no")))],
				SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SImage).Image(Image(TEXT("docs/s-shelve")))],
				SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SImage).Image(Image(TEXT("docs/s-deleg")))],
				SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SImage).Image(Image(TEXT("docs/s-insp")))] }, 8.f)
		];
}

TSharedRef<SWidget> SXWStyleBoard::MakeMenu()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	// 表头名字是金色点线链接（样张 00 右键菜单）
	TSharedRef<SWidget> Header = Row({ SNew(SLink).Text(T(TEXT("Karis"))).Font(Kai(ESize::B, true)), Label(T(TEXT("Menu.Who")), Sans(ESize::S), Dim) }, 4.f);
	TArray<FMenuItem> Items;
	auto Add = [&Items](const TCHAR* Icon, const TCHAR* Key, const TCHAR* Note, bool bPower, bool bEnabled, bool bSep)
	{
		FMenuItem M;
		M.Icon = Icon; M.Text = T(Key); M.Note = Note ? T(Note) : FText::GetEmpty();
		M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep;
		Items.Add(M);
	};
	Add(TEXT("person"), TEXT("Menu.View"), nullptr, false, true, false);
	Add(TEXT("listen"), TEXT("Menu.Listen"), TEXT("Menu.ListenCost"), true, true, true);
	Add(TEXT("summon"), TEXT("Menu.Summon"), TEXT("Menu.SummonCost"), true, true, false);
	Add(TEXT("presence"), TEXT("Menu.Presence"), TEXT("Menu.PresenceWhy"), true, false, false);
	Add(TEXT("locate"), TEXT("Menu.Locate"), nullptr, false, true, true);
	return ContextMenu(Header, Items, 300.f);   // 同人物的右键菜单宽，名字 · 途径 · 阶位一行放得下
}

void SXWStyleBoard::OpenConfirm()
{
	using namespace XWTheme; using namespace XWC3; using namespace XWC3Board;

	TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
	if (!Host.IsValid()) { return; }
	TWeakPtr<SXWLayerHost> Weak = Host;
	auto Close = FSimpleDelegate::CreateLambda([Weak]() { if (TSharedPtr<SXWLayerHost> H = Weak.Pin()) { H->Pop(SXWLayerHost::ELayer::Modal); } });
	Host->ShowModal(
		SNew(SBox).WidthOverride(460.f)
		[
			SNew(SPanelC3).Title(T(TEXT("ConfirmTitle")))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("ConfirmBody")), Sans(ESize::B), XWTheme::Text, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f).HAlign(HAlign_Center)
				[
					Row({ SNew(SButtonC3).Kind(EButton::Main).Text(XWText::Get(TEXT("UI.Common.Confirm"))).OnClicked(Close),
						SNew(SButtonC3).Kind(EButton::Second).Text(XWText::Get(TEXT("UI.Common.Cancel"))).OnClicked(Close) }, 14.f)
				]
			]
		]);
}
