// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWOraclePage.h"

#include "UI/C3/SXWEdictSheet.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/AppeasementKinds.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"

namespace XWC3OracleImpl
{
	int32& SeenCourt() { static int32 V = -1; return V; }      // 这一次临世的结算看过了（界面自己的状态）
	int32& HoverSuit() { static int32 V = -1; return V; }      // 第二屏悬停着第几个花色（-1 = 没有）
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> S; return S; }

	const FName OracleSeg(TEXT("Seg.Oracle"));

	bool InOracleSegment(const FXWWorld& W)
	{
		const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(W);
		return Seg && Seg->Id == OracleSeg;
	}

	/** 上一张这次临世刚结算、还没看过 */
	bool PendingSettlement(const FXWWorld& W, FOracleSettlement* Out = nullptr)
	{
		FOracleSettlement S;
		if (!XWOracles::GetLastSettlement(W, S) || S.Card->Court != W.Court.CourtNo - 1 || SeenCourt() == W.Court.CourtNo) { return false; }
		if (Out) { *Out = S; }
		return true;
	}

	FText SuitName(FName Suit) { return XWText::Get(*(FString(TEXT("UI.Oracle.Suit.")) + Suit.ToString())); }

	/** 恩赐的那一件叫什么、用什么图标 */
	FText GiftName(FName Gift, FString& OutIcon)
	{
		OutIcon = TEXT("oracle/g-leaf");
		const FString G = Gift.ToString();
		if (G == TEXT("Gear")) { OutIcon = TEXT("alert/war"); return XWText::Get(TEXT("UI.Oracle.Gift.Gear")); }
		if (G == TEXT("SkillCopy")) { OutIcon = TEXT("icon/g-docs"); return XWText::Get(TEXT("UI.Oracle.Gift.SkillCopy")); }
		if (G == TEXT("Reroll")) { return XWText::Get(TEXT("Item.OracleReroll")); }
		if (G == TEXT("Growth")) { return XWText::Get(TEXT("Item.OracleGrowth")); }
		if (G == TEXT("Oracle.StableLeaf")) { return XWText::Get(TEXT("Item.OracleStableLeaf")); }
		const FAppeasementKindDef* K = XWAppeasementKinds::Find(Gift);
		return FText::FromString(K ? K->Name : G);
	}

	/** 恩赐 / 惩罚的一行：圆托图标、名字、右边数 */
	TSharedRef<SWidget> GraceRow(const FString& Icon, const FText& Name, const FText& Value, bool bGood, bool bFirst)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FSlateFontInfo NF = Sans(ESize::XL);
		NF.Size = 20.f;
		FSlateFontInfo VF = Sans(ESize::XL, true);
		VF.Size = 22.f;
		const FLinearColor Sep = bFirst ? FLinearColor::Transparent : Line2;
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Sep))]]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(6.f, 10.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
				[
					SNew(SBox).WidthOverride(44.f).HeightOverride(44.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))]
						+ SOverlay::Slot().Padding(Icon.StartsWith(TEXT("oracle/")) ? FMargin(0.f) : FMargin(12.f))[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(Icon.StartsWith(TEXT("oracle/")) ? FLinearColor::White : Cream))]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Name, NF, Cream)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(24.f, 0.f, 0.f, 0.f)[Label(Value, VF, bGood ? Gold : Bad)]
			];
	}

	FText Signed(float V, bool bPlus)
	{
		const FString N = FString::FromInt(FMath::RoundToInt(FMath::Abs(V)));
		return FText::FromString((bPlus ? FString(TEXT("+")) : FString(TEXT("−"))) + N);
	}

	/** 结算面板（恩赐 / 惩罚） */
	TSharedRef<SWidget> SettlePanel(const FOracleSettlement& S)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		auto Add = [&Rows](const FString& Icon, const FText& Name, const FText& Value, bool bGood)
		{
			Rows->AddSlot().AutoHeight()[GraceRow(Icon, Name, Value, bGood, Rows->NumSlots() == 0)];
		};
		if (S.bDone)
		{
			if (S.Divinity > 0.f) { Add(TEXT("oracle/g-div"), XWText::Get(TEXT("UI.Oracle.Divinity")), Signed(S.Divinity, true), true); }
			Add(TEXT("oracle/g-person"), XWText::Get(TEXT("UI.Oracle.Respect")), Signed(S.Respect, true), true);
			if (!S.Gift.IsNone())
			{
				FString Icon;
				const FText Name = GiftName(S.Gift, Icon);
				Add(Icon, Name, FText::FromString(TEXT("×1")), true);
			}
		}
		else
		{
			Add(TEXT("oracle/g-person"), XWText::Get(TEXT("UI.Oracle.Respect")), Signed(S.Respect, false), false);
			Add(TEXT("oracle/g-eye"), XWText::Get(TEXT("UI.Oracle.DispleasureUp")), Signed(S.DispleasureAdded, true), false);
			if (S.bBacklash) { Add(TEXT("alert/volcano"), XWText::Get(TEXT("UI.Oracle.Backlash")), FText::GetEmpty(), false); }
		}
		return SNew(SBox).MinDesiredWidth(380.f)
			[
				SNew(SPanelC3).Title(XWText::Get(S.bDone ? TEXT("UI.Oracle.Grace") : TEXT("UI.Oracle.Punish"))).bDash(true).bCorners(false).Padding(FMargin(22.f, 40.f, 22.f, 18.f))[Rows]
			];
	}

	/** 花色悬停的提示（规格第四节：标题、做法、完成、味道句；暗的只写一句） */
	TSharedRef<SWidget> SuitTip(const FOracleCard& Card, const FOracleCardFace& Face)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FSlateFontInfo TF = Kai(ESize::XL, true);
		TF.Size = 19.f;
		TF.LetterSpacing = 110;
		const FText Title = Face.bLit && Face.Item
			? XWTheme::Fmt(TEXT("UI.Oracle.TipTitle"), TEXT("Suit"), SuitName(Face.Suit), TEXT("Item"), FText::FromString(Face.Item->DisplayName))
			: SuitName(Face.Suit);
		auto Curl = [](const TCHAR* Name) { return SNew(SBox).WidthOverride(30.f).HeightOverride(12.f)[SNew(SImage).Image(Image(Name)).ColorAndOpacity(FSlateColor(Dim))]; };
		auto Sep = []() { return SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]; };
		auto Row = [&Sep](const FText& Key, const FText& Body)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Sep()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[SNew(SBox).WidthOverride(44.f)[Label(Key, Sans(ESize::S), Dim)]]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Body, Sans(ESize::S), XWTheme::Text, true, 230.f)]
				];
		};
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Curl(TEXT("oracle/curl_l"))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Title, TF, Cream)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[Curl(TEXT("oracle/curl_r"))]
			];
		if (Face.bLit && Face.Item)
		{
			V->AddSlot().AutoHeight()[Row(XWText::Get(TEXT("UI.Oracle.How")), XWText::Get(*(TEXT("OracleItems.") + Face.Item->Id.ToString() + TEXT(".How"))))];
			V->AddSlot().AutoHeight()[Row(XWText::Get(TEXT("UI.Oracle.DoneLabel")), XWText::Get(TEXT("UI.Oracle.DoneRule")))];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(*(TEXT("OracleArcana.") + Card.Arcana.ToString() + TEXT(".Voice"))), Kai(ESize::S), God, true, 284.f)];
		}
		else
		{
			V->AddSlot().AutoHeight()[Sep()];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.SuitOff")), Sans(ESize::S), Dim)];
		}
		return TipFrame(V, 320.f, FMargin(18.f, 26.f, 18.f, 12.f));
	}

	/** 花色圆托外面一层：悬停时记下是第几个 */
	class SSuitHover : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSuitHover) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(int32, Index)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Index = A._Index; ChildSlot[A._Content.Widget]; }
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override { SCompoundWidget::OnMouseEnter(Geo, E); HoverSuit() = Index; }
		virtual void OnMouseLeave(const FPointerEvent& E) override { SCompoundWidget::OnMouseLeave(E); if (HoverSuit() == Index) { HoverSuit() = -1; } }
	private:
		int32 Index = 0;
	};

	void Swap()
	{
		FXWCommand C;
		C.Verb = ECommandVerb::SwapOracle;
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogTemp, Log, TEXT("[XW.UI] SwapOracle: %s"), *R.Code);
	}

	void Confirm()
	{
		if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->Continue(); }   // 同「继续」：动词 CourtNext
	}

	void CloseSettlement()
	{
		if (const FXWWorld* W = XWC3Court::World()) { SeenCourt() = W->Court.CourtNo; }
	}

	/** 神谕页：照现在是哪一屏、哪张牌、换没换过画；这几样变了重画（悬停只切提示的显隐，不重画） */
	class SOraclePage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOraclePage) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			ChildSlot[SAssignNew(Body, SBox)];
			Rebuild();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Key() != Shown) { Rebuild(); }
		}
	private:
		TSharedPtr<SBox> Body;
		FString Shown;

		static FString Key()
		{
			const FXWWorld* W = XWC3Court::World();
			const FOracleCard* C = W ? XWOracles::GetCurrentCard(*W) : nullptr;
			return FString::Printf(TEXT("%d|%s|%d|%d"), XWC3Oracle::Screen(), C ? *C->Arcana.ToString() : TEXT("-"), C && C->bSwapped ? 1 : 0, C ? C->Suits.Num() : 0);
		}

		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			Shown = Key();
			const FXWWorld* W = XWC3Court::World();
			const int32 Screen = XWC3Oracle::Screen();
			TSharedRef<SOverlay> O = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("oracle/bg")))]
				+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(150.f)[SNew(SImage).Image(Image(TEXT("oracle/drape")))]]
				+ SOverlay::Slot().HAlign(HAlign_Right)
				[
					SNew(SBox).WidthOverride(150.f).RenderTransform(FSlateRenderTransform(FScale2D(-1.f, 1.f))).RenderTransformPivot(FVector2D(0.5, 0.5))
					[SNew(SImage).Image(Image(TEXT("oracle/drape")))]
				];
			if (!W || Screen == 0)   // 这次没有牌：照「无事」页写一句，外壳的「继续」照常
			{
				FSlateFontInfo Big = Kai(ESize::H1, true);
				Big.Size = 52.f;
				Big.LetterSpacing = 300;
				O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Oracle.NoCard")), Big, Cream)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.NoCardFlavor")), Kai(ESize::XL), Dim)]
				];
				Body->SetContent(O);
				return;
			}

			// 犹格之眼、不满条（结算屏：红的那截是这次涨的）
			FOracleSettlement S;
			const bool bSettle = Screen == 1 && PendingSettlement(*W, &S);
			const float Now = XWOracles::GetDispleasure(*W);
			const float Before = bSettle && !S.bDone ? FMath::Max(0.f, Now - S.DispleasureAdded) : Now;
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 62.f, 0.f, 0.f))[SNew(SBox).WidthOverride(420.f).HeightOverride(104.f)[SNew(SImage).Image(Image(TEXT("oracle/eye")))]];
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 172.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.Displeasure")), Sans(ESize::B), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[DispleasureBar(Before, Now, XWOracles::GetDispleasureFull())]
			];

			if (bSettle)   // 第一屏：结算上一张
			{
				O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 214.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 80.f, 0.f)
					[SNew(SOracleCard).Arcana(S.Card->Arcana).Seal(S.bDone ? EOracleSeal::Done : EOracleSeal::Failed)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SettlePanel(S)]
				];
				O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 36.f, 24.f))
				[SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Oracle.Continue"))).OnClicked(FSimpleDelegate::CreateStatic(&CloseSettlement))];
				Body->SetContent(O);
				return;
			}

			// 第二屏：出新牌
			const FOracleCard* Card = XWOracles::GetCurrentCard(*W);
			TArray<FOracleCardFace> Faces;
			XWOracles::GetCardFaces(*Card, Faces);
			TSharedRef<SHorizontalBox> Suits = SNew(SHorizontalBox);
			for (int32 I = 0; I < Faces.Num(); ++I)
			{
				Suits->AddSlot().AutoWidth().Padding(I > 0 ? 12.f : 0.f, 0.f, 0.f, 0.f)
				[SNew(SSuitHover).Index(I)[SuitToken(Faces[I].Suit, Faces[I].bLit, TAttribute<bool>::CreateLambda([I]() { return HoverSuit() == I; }))]];
			}
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 206.f, 0.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SOracleCard).Arcana(Card->Arcana)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f, 0.f, 0.f)[Suits]
			];
			// 换一张（余 1 次 / 本次已换过）、确认
			FString Why;
			const bool bCanSwap = XWOracles::CanSwap(*W, &Why);
			FSlateFontInfo SF = Kai(ESize::XL, true);
			SF.LetterSpacing = 110;
			O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 352.f, 42.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SButtonC3).Kind(EButton::Second).Width(230.f).bEnabled(bCanSwap).Text(FText::GetEmpty()).OnClicked(FSimpleDelegate::CreateStatic(&Swap))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 12.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)[SNew(SImage).Image(Image(TEXT("oracle/swap"))).ColorAndOpacity(FSlateColor(Dim))]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(TEXT("UI.Oracle.Swap")), SF, bCanSwap ? XWTheme::Text : OffText)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 2.f, 0.f, 0.f)
					[Label(bCanSwap ? XWTheme::Fmt(TEXT("UI.Oracle.SwapLeft"), TEXT("N"), XWText::Int(1)) : XWText::Get(TEXT("UI.Oracle.Swapped")), Sans(ESize::S), Dim)]
				]
			];
			O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 36.f, 24.f))
			[SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Oracle.Confirm"))).OnClicked(FSimpleDelegate::CreateStatic(&Confirm))];
			for (int32 I = 0; I < Faces.Num(); ++I)   // 花色的提示，画在最上面：左边 x 960（居中的槽位左边距整个算偏移：960 - (1600 - 320) / 2 = 320），底边对齐花色那一排，避开下面的钮（主会话 11-17）
			{
				O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(320.f, 0.f, 0.f, 200.f))   // 底边对齐花色那一排（y 700），不压下面的钮
				[
					SNew(SBox).Visibility_Lambda([I]() { return HoverSuit() == I ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[SuitTip(*Card, Faces[I])]
				];
			}
			Body->SetContent(O);
		}
	};

	/** 浮层的一个花色：圆托、名字、做法一句；做过的那一项右边写「完成」 */
	TSharedRef<SWidget> OverlayRow(const FOracleCard& Card, const FOracleCardFace& F)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const bool bDid = F.Item && Card.Status == EOracleCardStatus::Done && Card.DoneItem == F.Item->Id;
		TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
		if (F.bLit && F.Item)
		{
			Lines->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Oracle.TipTitle"), TEXT("Suit"), SuitName(F.Suit), TEXT("Item"), FText::FromString(F.Item->DisplayName)), Kai(ESize::L, true), Cream)];
			Lines->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWText::Get(*(TEXT("OracleItems.") + F.Item->Id.ToString() + TEXT(".How"))), Sans(ESize::S), XWTheme::Text, true, 300.f)];
		}
		else
		{
			Lines->AddSlot().AutoHeight()[Label(SuitName(F.Suit), Kai(ESize::L, true), Dim)];
			Lines->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.SuitOff")), Sans(ESize::S), Dim)];
		}
		const FName GoEdict = F.bLit && F.Item && Card.Status == EOracleCardStatus::Active ? XWC3Edict::EdictOfOracleItem(F.Item->Done) : FName();   // 去办（C3 第 6 步，规格-02 第八节）
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[SuitToken(F.Suit, F.bLit, false, 40.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Lines]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
			[SNew(SBox).Visibility(bDid ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Label(XWText::Get(TEXT("UI.Oracle.Done")), Kai(ESize::L, true), Gold)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).Visibility(GoEdict.IsNone() ? EVisibility::Collapsed : EVisibility::Visible)
				[
					SNew(SButtonC3).Kind(EButton::Second).Width(110.f).Text(XWText::Get(TEXT("UI.Edict.GoDo"))).OnClicked(FSimpleDelegate::CreateLambda([GoEdict]()
					{
						if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
						XWC3Edict::OpenBrief(GoEdict, FXWCommand(), XWC3Edict::EReason::Oracle);
					}))
				]
			];
	}
}

namespace XWC3Oracle
{
	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell)
	{
		XWC3OracleImpl::ShellRef() = Shell;
		XWC3OracleImpl::HoverSuit() = -1;
		return SNew(XWC3OracleImpl::SOraclePage);
	}

	int32 Screen()
	{
		using namespace XWC3OracleImpl;
		const FXWWorld* W = XWC3Court::World();
		if (!W || !InOracleSegment(*W)) { return 0; }
		if (PendingSettlement(*W)) { return 1; }
		return XWOracles::GetCurrentCard(*W) ? 2 : 0;
	}

	bool OwnsMain()
	{
		return Screen() != 0;
	}

	FReply OnKey(const FKeyEvent& E)
	{
		using namespace XWC3OracleImpl;
		const int32 S = Screen();
		if (S == 1 && E.GetKey() == EKeys::Enter) { CloseSettlement(); return FReply::Handled(); }
		if (S == 2 && E.GetKey() == EKeys::Enter) { Confirm(); return FReply::Handled(); }
		if (S == 2 && E.GetKey() == EKeys::R) { Swap(); return FReply::Handled(); }
		return FReply::Unhandled();
	}

	void ShowOverlay()
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3OracleImpl;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* W = XWC3Court::World();
		if (!Host.IsValid() || !W) { return; }
		const FOracleCard* Card = XWOracles::GetCurrentCard(*W);
		TSharedRef<SWidget> Content = Label(XWText::Get(TEXT("UI.Court.OracleNone")), Sans(ESize::M), Dim);
		if (Card)
		{
			TArray<FOracleCardFace> Faces;
			XWOracles::GetCardFaces(*Card, Faces);
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			for (const FOracleCardFace& F : Faces) { Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)[OverlayRow(*Card, F)]; }
			Content = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 26.f, 0.f)
					[SNew(SOracleCard).Arcana(Card->Arcana).Scale(0.45f).Seal(Card->Status == EOracleCardStatus::Done ? EOracleSeal::Done : EOracleSeal::None)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(380.f)[Rows]]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.Oracle.Deadline"), TEXT("N"), XWText::Int(Card->Court + 1)), Sans(ESize::M), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.Displeasure")), Sans(ESize::S), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[DispleasureBar(XWOracles::GetDispleasure(*W), XWOracles::GetDispleasure(*W), XWOracles::GetDispleasureFull(), 150.f, 12.f)]
				];
		}
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } return FReply::Handled(); };
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda(Close)]   // 点别处关
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 76.f, 110.f, 0.f))
			[
				SNew(SPanelC3).Title(XWText::Get(TEXT("UI.Court.Seg.Seg.Oracle"))).bDash(true).Padding(FMargin(22.f, 40.f, 22.f, 16.f))[Content]
			]);
	}

	void ResetSeen()
	{
		XWC3OracleImpl::SeenCourt() = -1;
	}

	void DevHoverFirstLit()
	{
		using namespace XWC3OracleImpl;
		const FXWWorld* W = XWC3Court::World();
		const FOracleCard* Card = W ? XWOracles::GetCurrentCard(*W) : nullptr;
		if (!Card) { return; }
		SeenCourt() = W->Court.CourtNo;
		TArray<FOracleCardFace> Faces;
		XWOracles::GetCardFaces(*Card, Faces);
		for (int32 I = 0; I < Faces.Num(); ++I) { if (Faces[I].bLit) { HoverSuit() = I; return; } }
	}
}
