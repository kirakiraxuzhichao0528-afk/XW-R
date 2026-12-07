// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWEnding.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Shell.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Story/StoryEngine.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Chronicle.h"
#include "World/CourtDay.h"
#include "World/Era.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"

namespace XWC3EndingImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	int32 YearOf(const FXWWorld& W, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(W, Turn).Year; }

	FName& CauseRef() { static FName V; return V; }
	bool& History() { static bool bValue = false; return bValue; }
	void Refresh();

	bool IsWorldEnd(FName C) { return C == FName(TEXT("YogMadness")) || C == FName(TEXT("AzathothWakes")) || C == FName(TEXT("ShubSlain")); }

	/** 结局名与氛围句用的 Id：世界尽头三种照粗分，主角死照细分死因 */
	FString EndingId(const FXWWorld& W)
	{
		const FName Coarse = CauseRef();
		if (IsWorldEnd(Coarse)) { return Coarse.ToString(); }
		const FName Fine = W.bGameOver && !W.StoryState.EndingCause.IsNone() ? W.StoryState.EndingCause : Coarse;
		const FString Id = TEXT("Death.") + (Fine.IsNone() ? FString(TEXT("Other")) : Fine.ToString());
		return XWText::Has(*(TEXT("UI.Ending.Title.") + Id)) ? Id : FString(TEXT("Death.Other"));
	}

	void ConfirmToFront()
	{
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid()) { return; }
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(520.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.Ending.ToFront")))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)[Label(T(TEXT("UI.Ending.ToFrontBody")), Sans(ESize::L), XWTheme::Text, true, 440.f)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(180.f).Text(T(TEXT("UI.Shell.Confirm"))).OnClicked(FSimpleDelegate::CreateLambda([Close]() { Close(); if (XWC3Shell::GetHost().ToFront) { XWC3Shell::GetHost().ToFront(); } }))]
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Shell.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
						]
					]
				]
			]);
	}

	/** 读数胶囊（样张 15 .pill）：圆角暗底、细框，字加粗 */
	TSharedRef<SWidget> Capsule(const FText& Txt)
	{
		static const FSlateRoundedBoxBrush PillBrush(FLinearColor::FromSRGBColor(FColor(10, 8, 11, 217)), 18.f, Line, 1.f);
		return SNew(SBorder).BorderImage(&PillBrush).Padding(FMargin(16.f, 6.f))[Label(Txt, Sans(ESize::L, true), Cream)];
	}

	/** 底部一排钮（样张 15 .bar）：同尺寸、按竖直中线对齐、钮间 16；本朝史页的三钮收窄成一排 */
	TSharedRef<SWidget> Buttons(bool bBanner)
	{
		const float BW = bBanner ? 200.f : 148.f;   // 本朝史页右栏放得下三钮、离角花留出 30
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		auto Add = [&Row, bBanner](const TSharedRef<SWidget>& B) { const float LeftGap = Row->NumSlots() > 0 ? (bBanner ? 16.f : 10.f) : 0.f; Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(LeftGap, 0.f, 0.f, 0.f)[B]; };
		if (bBanner) { Add(SNew(SButtonC3).Kind(EButton::Main).Width(BW).Text(T(TEXT("UI.Ending.History"))).OnClicked(FSimpleDelegate::CreateLambda([]() { History() = true; Refresh(); }))); }
		Add(SNew(SButtonC3).Kind(EButton::Second).Width(BW).Text(T(TEXT("UI.Ending.StayOnMap"))).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Ending::Close)));
		constexpr bool bEndingStory = false;   // 结局剧情还没写（剧情循环做完后再写），没有就不出「重看结局」钮，不摆一颗永远灰的钮；接上后改成按本局有没有结局剧情
		if (bBanner && bEndingStory) { Add(SNew(SButtonC3).Kind(EButton::Second).Width(BW).Text(T(TEXT("UI.Ending.Replay"))).bEnabled(false).Why(T(TEXT("UI.Ending.ReplayWhy")))); }   // 样张 15 第三钮
		Add(SNew(SButtonC3).Kind(EButton::Second).Width(BW).Text(T(TEXT("UI.Shell.Load"))).bEnabled(static_cast<bool>(XWC3Shell::GetHost().Load)).Why(T(TEXT("UI.Ending.NoHost")))
			.OnClicked(FSimpleDelegate::CreateLambda([]() { XWC3ShellPages::OpenSaves(false); })));
		Add(SNew(SButtonC3).Kind(EButton::Second).Width(BW).Text(T(TEXT("UI.Ending.ToFront"))).bEnabled(static_cast<bool>(XWC3Shell::GetHost().ToFront)).Why(T(TEXT("UI.Ending.NoHost")))
			.OnClicked(FSimpleDelegate::CreateStatic(&ConfirmToFront)));
		return Row;
	}

	TSharedRef<SWidget> Banner(const FXWWorld& W)
	{
		const FString Id = EndingId(W);
		const XWCourtDay::FCalendar Cal = XWCourtDay::GetCalendarOfTurn(W, W.GetCurrentTurn());
		// 样张 15 第一屏：中央门与眼的徽记（借 deco/emblem_open），大字楷体 84、字距 26、墨影（样张的神紫光晕 Slate 文字画不出，没做）
		FSlateFontInfo KindFont = Sans(ESize::ExtraLarge);
		KindFont.LetterSpacing = 555;
		FSlateFontInfo BigFont = Kai(ESize::Heading1, true);
		BigFont.Size = 84;
		BigFont.LetterSpacing = 310;
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.015f, 0.025f, 0.78f)))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 96.f, 0.f, 0.f))
			[SNew(SBox).RenderOpacity(0.45f).Visibility(EVisibility::HitTestInvisible)[Picture(TEXT("deco/emblem_open"), 600.f)]]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 250.f, 0.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(T(TEXT("UI.Ending.Kind")), KindFont, Dim)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
				[SNew(STextBlock).Text(XWText::Get(*(TEXT("UI.Ending.Title.") + Id))).Font(BigFont).ColorAndOpacity(FSlateColor(Cream)).ShadowOffset(FVector2D(0.0, 6.0)).ShadowColorAndOpacity(Ink)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, W.EndingSlayer.IsEmpty() ? 22.f : 6.f)[Label(XWText::Get(*(TEXT("UI.Ending.Flavor.") + Id)), Kai(ESize::ExtraLarge), God)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 22.f)   // 被人杀的写凶手
				[SNew(SBox).Visibility(W.EndingSlayer.IsEmpty() || IsWorldEnd(CauseRef()) ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(XWTheme::Fmt(TEXT("UI.Ending.Slayer"), TEXT("Who"), FText::FromString(W.EndingSlayer)), Kai(ESize::L), Cream)]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Capsule(XWTheme::Fmt(TEXT("UI.Ending.Year"), TEXT("N"), XWText::Int(Cal.Year)))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Capsule(FText::FromString(GetEraName(XWEra::GetEra(W))))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Capsule(XWTheme::Fmt(TEXT("UI.Ending.CourtNo"), TEXT("N"), XWText::Int(Cal.CourtNo)))]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 70.f))[Buttons(true)]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 14.f))
			[Keys({ { FText::FromString(TEXT("Enter")), T(TEXT("UI.Ending.History")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Ending.ToFront")) } })];
	}

	TSharedRef<SWidget> HistoryPanel(const FXWWorld& W, FCivilizationHandle Civ)
	{
		TArray<XWStoryEngine::FReignRow> Rows;
		XWStoryEngine::GetReignRows(W, Civ, Rows);
		const TArray<FChronicleEntry>& Entries = W.GetChronicle().GetEntries();
		const int32 NowEra = static_cast<int32>(XWEra::GetEra(W));
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (int32 Era = 0; Era < static_cast<int32>(EEra::Num); ++Era)
		{
			const int32 Start = W.Era.EnteredTurn[Era];
			if (Start == INDEX_NONE && Era > 0) { continue; }
			int32 End = W.GetCurrentTurn();
			for (int32 Next = Era + 1; Next < static_cast<int32>(EEra::Num); ++Next) { if (W.Era.EnteredTurn[Next] != INDEX_NONE) { End = W.Era.EnteredTurn[Next]; break; } }
			TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
			int32 N = 0;
			for (const XWStoryEngine::FReignRow& R : Rows)
			{
				if (R.Era != Era || !Entries.IsValidIndex(R.Entry)) { continue; }
				const FChronicleEntry& E = Entries[R.Entry];
				++N;
				Table->AddSlot().AutoHeight()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(100.f)[Label(XWTheme::Fmt(TEXT("UI.Ending.Year"), TEXT("N"), XWText::Int(YearOf(W, E.Turn))), Sans(ESize::M), Gold)]]
						+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(110.f)[Label(FText::FromString(GetChronicleKindName(E.Kind)), Sans(ESize::S), Dim)]]
						+ SHorizontalBox::Slot().FillWidth(1.f)[Label(FText::FromString(XWChronicle::Describe(E)), Sans(ESize::M), R.bMajor ? Cream : XWTheme::Text, true, 600.f)]
					]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line2))]]
				];
			}
			if (N == 0) { Table->AddSlot().AutoHeight().Padding(0.f, 6.f)[Label(T(TEXT("UI.Ending.EraEmpty")), Sans(ESize::M), Dim)]; }   // 这个时代没有记事：展开不留一条空白
			const FText Range = XWTheme::Fmt(TEXT("UI.Ending.Range"), TEXT("A"), XWText::Int(YearOf(W, FMath::Max(0, Start))), TEXT("B"), XWText::Int(YearOf(W, End)));
			const FText Name = Era == 0 ? T(TEXT("UI.Ending.Founding")) : FText::FromString(GetEraName(static_cast<EEra>(Era)));
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				// 组标题只写时代名；年份范围小号金字、件数暗字放右边（样张 15 .yr；SFold 标题整串一种字距）
				SNew(SFold).Title(Name)
				.Summary(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[Label(Range, Sans(ESize::S), Gold)]
					+ SHorizontalBox::Slot().AutoWidth()[Label(XWTheme::Fmt(TEXT("UI.Ending.Events"), TEXT("N"), XWText::Int(N)), Sans(ESize::S), Dim)]).bOpen(Era == NowEra)[Table]
			];
		}
		// 终局一行（Reign.End / Reign.Death，同 BuildReignHistory 的键）
		const FName EndCause = IsWorldEnd(CauseRef()) || W.StoryState.EndingCause.IsNone() ? CauseRef() : W.StoryState.EndingCause;
		const FString Key = (IsWorldEnd(CauseRef()) ? TEXT("Reign.End.") : TEXT("Reign.Death.")) + EndCause.ToString();
		const FPerson* Hero = W.GetEntities().FindPerson(W.GetProtagonist());
		const FDeceasedRecord* HeroGone = W.Deceased.Find(W.GetProtagonist());   // 化身死了：名字在故人档案里
		const FText EndLine = XWText::Get(XWText::Has(*Key) ? *Key : TEXT("Reign.Death.Other"));
		FString EndText = EndLine.ToString();
		EndText.ReplaceInline(TEXT("{Hero}"), Hero ? *Hero->Name : HeroGone ? *HeroGone->Name : TEXT(""));
		if (!IsWorldEnd(CauseRef()) && !W.EndingSlayer.IsEmpty()) { EndText += XWText::Fmt(TEXT("UI.Ending.SlayerLine"), TEXT("Who"), FText::FromString(W.EndingSlayer)); }   // 写凶手
		EndText.ReplaceInline(TEXT("{Year}"), *FString::FromInt(YearOf(W, W.GetCurrentTurn())));
		EndText.ReplaceInline(TEXT("{Count}"), *FString::FromInt(XWOuterGods::CountAwakeOnEarth(W)));
		// 终局自成一组（与各时代组同一种块头与缩进，不做组外的孤儿行）
		Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SFold).Title(T(TEXT("UI.Ending.Final")))
			.Summary(Label(XWTheme::Fmt(TEXT("UI.Ending.Year"), TEXT("N"), XWText::Int(YearOf(W, W.GetCurrentTurn()))), Sans(ESize::S), Gold)).bOpen(true)
			[
				SNew(SBox).Padding(FMargin(0.f, 4.f))[Label(FText::FromString(EndText), Sans(ESize::M), Cream, true, 600.f)]
			]
		];
		return SNew(SBox).WidthOverride(900.f).HeightOverride(760.f)
			[SNew(SPanelC3).Title(T(TEXT("UI.Ending.History"))).bDash(true).Padding(FMargin(30.f, 40.f, 30.f, 20.f))[SNew(SScrollBox) + SScrollBox::Slot()[Box]]];
	}

	TSharedRef<SWidget> NumRow(const FText& Name, const FText& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Name, Sans(ESize::M), Dim)]
			+ SHorizontalBox::Slot().AutoWidth()[Label(Value, Sans(ESize::M, true), Cream)];
	}

	TSharedRef<SWidget> WorldPanel(const FXWWorld& W, FCivilizationHandle Civ)
	{
		XWStoryEngine::FWorldSummary S;
		XWStoryEngine::GetWorldSummary(W, Civ, S);
		auto Int = [](int32 N) { return XWText::Int(N); };
		auto Group = [](const FText& Title, const FText& Sum, bool bOpen, const TArray<TPair<FText, FText>>& Lines)
		{
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (const TPair<FText, FText>& L : Lines) { B->AddSlot().AutoHeight().Padding(0.f, 3.f)[NumRow(L.Key, L.Value)]; }
			return SNew(SBox).Padding(FMargin(0.f, 0.f, 0.f, 4.f))[SNew(SFold).Title(Title).Summary(Label(Sum, Sans(ESize::S), Dim)).bOpen(bOpen)[B]];
		};
		const XWCourtDay::FCalendar Cal = XWCourtDay::GetCalendarOfTurn(W, W.GetCurrentTurn());
		TArray<TPair<FText, FText>> Doom;
		if (S.InnerLiftedTurn != INDEX_NONE)
		{
			Doom.Add({ T(TEXT("UI.Ending.InnerLifted")), XWTheme::Fmt(TEXT("UI.Ending.Year"), TEXT("N"), Int(YearOf(W, S.InnerLiftedTurn))) });
			Doom.Add({ T(TEXT("UI.Ending.Outer")), S.OuterLiftedTurn != INDEX_NONE ? XWTheme::Fmt(TEXT("UI.Ending.OuterLiftedAt"), TEXT("N"), Int(YearOf(W, S.OuterLiftedTurn))) : T(S.bOuterOpen ? TEXT("UI.Ending.OuterOpen") : TEXT("UI.Ending.OuterClosed")) });
		}
		Doom.Add({ T(TEXT("UI.Ending.OuterLanded")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.OuterLanded)) });
		Doom.Add({ T(TEXT("UI.Ending.OuterSlain")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.OuterSlain)) });
		Doom.Add({ T(TEXT("UI.Ending.OldOneBound")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.OldOneBound)) });
		const FText DoomSum = S.InnerLiftedTurn != INDEX_NONE ? XWTheme::Fmt(TEXT("UI.Ending.BarrierAt"), TEXT("N"), Int(YearOf(W, S.InnerLiftedTurn))) : T(TEXT("UI.Ending.BarrierNot"));
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Group(T(TEXT("UI.Ending.GroupTime")), FText::Format(FText::FromString(TEXT("{0} · {1}")), XWTheme::Fmt(TEXT("UI.Ending.Year"), TEXT("N"), Int(Cal.Year)), FText::FromString(GetEraName(XWEra::GetEra(W)))), false, {})]
			+ SVerticalBox::Slot().AutoHeight()[Group(T(TEXT("UI.Ending.GroupDoom")), DoomSum, true, Doom)]
			+ SVerticalBox::Slot().AutoHeight()[Group(T(TEXT("UI.Ending.GroupGods")), XWTheme::Fmt(TEXT("UI.Ending.GodsSum"), TEXT("N"), Int(S.QuasiEver), TEXT("Ours"), Int(S.QuasiOurs)), false,
				{ { T(TEXT("UI.Ending.QuasiEver")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.QuasiEver)) }, { T(TEXT("UI.Ending.QuasiOurs")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.QuasiOurs)) }, { T(TEXT("UI.Ending.QuasiLive")), XWTheme::Fmt(TEXT("UI.Ending.NWei"), TEXT("N"), Int(S.QuasiLive)) } })]
			+ SVerticalBox::Slot().AutoHeight()[Group(T(TEXT("UI.Ending.GroupWar")), XWTheme::Fmt(TEXT("UI.Ending.WarSum"), TEXT("Wars"), Int(S.GodWars), TEXT("Fell"), Int(S.CivsFell)), false,
				{ { T(TEXT("UI.Ending.GodWars")), XWTheme::Fmt(TEXT("UI.Ending.NChang"), TEXT("N"), Int(S.GodWars)) }, { T(TEXT("UI.Ending.CivsFell")), XWTheme::Fmt(TEXT("UI.Ending.NCi"), TEXT("N"), Int(S.CivsFell)) } })]
			+ SVerticalBox::Slot().AutoHeight()[Group(T(TEXT("UI.Ending.GroupOurs")), XWTheme::Fmt(TEXT("UI.Ending.OursSum"), TEXT("Cities"), Int(S.OurCities), TEXT("People"), Int(S.OurPeople)), false,
				{ { T(TEXT("UI.Ending.Cities")), XWTheme::Fmt(TEXT("UI.Ending.NZuo"), TEXT("N"), Int(S.OurCities)) }, { T(TEXT("UI.Ending.PeopleNow")), Int(S.OurPeople) } })];
		// 三钮一排固定在右栏底部（样张 15 第二屏）；键位行在屏幕左下（见 SEnding::Rebuild）
		return SNew(SBox).WidthOverride(560.f).HeightOverride(760.f)
			[
				SNew(SPanelC3).Title(T(TEXT("UI.Ending.World"))).Padding(FMargin(24.f, 40.f, 24.f, 30.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Box]]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)[Buttons(false)]
				]
			];
	}

	class SEnding : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SEnding) {}
		SLATE_END_ARGS()
		static TWeakPtr<SEnding>& Live() { static TWeakPtr<SEnding> V; return V; }
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Root, SBox)]; Rebuild(); }
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter && !History()) { History() = true; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape)
			{
				if (History()) { History() = false; Rebuild(); }
				else { ConfirmToFront(); }
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
		void Rebuild()
		{
			const FXWWorld* W = XWC3Court::World();
			if (!W) { Root->SetContent(SNullWidget::NullWidget); return; }
			if (!History()) { Root->SetContent(Banner(*W)); return; }
			const FCivilizationHandle Civ = XWC3Court::YogCiv();
			Root->SetContent(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.015f, 0.025f, 0.85f)))]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(50.f, 70.f, 0.f, 0.f))[HistoryPanel(*W, Civ)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(990.f, 70.f, 0.f, 0.f))[WorldPanel(*W, Civ)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 14.f))
				[Keys({ { T(TEXT("UI.Ending.KeyLeft")), T(TEXT("UI.Ending.KeyFold")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Ending.KeyBack")) } })]);
		}
	private:
		TSharedPtr<SBox> Root;
	};

	void Refresh() { if (TSharedPtr<SEnding> S = SEnding::Live().Pin()) { S->Rebuild(); } }
}

namespace XWC3Ending
{
	using namespace XWC3EndingImpl;

	void Open(FName Cause, bool bHistory)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!W || !H.IsValid()) { return; }
		CauseRef() = W->bGameOver ? W->EndingCause : Cause.IsNone() ? FName(TEXT("YogMadness")) : Cause;   // 没结束：预览，不改世界
		if (!W->bGameOver && Cause.ToString().StartsWith(TEXT("HeroDeath.")))
		{
			CauseRef() = FName(*Cause.ToString().RightChop(10));   // HeroDeath.Assassinated → 细分死因
		}
		History() = bHistory;
		if (SEnding::Live().IsValid()) { Close(); }
		TSharedRef<SEnding> S = SNew(SEnding);
		SEnding::Live() = S;
		H->Push(SXWLayerHost::ELayer::Page, S, true, /*bOpaque*/ true);   // 结局：铺不透明底
		if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetKeyboardFocus(S, EFocusCause::SetDirectly); }
	}

	void Close()
	{
		if (SEnding::Live().IsValid()) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); } }
		SEnding::Live().Reset();
	}

	bool IsOpen() { return SEnding::Live().IsValid(); }
}
