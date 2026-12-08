// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWOracleReveal.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Containers/Ticker.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/AppeasementKinds.h"
#include "World/Items.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3RevealImpl
{
	const TCHAR* Section = TEXT("XW.C3.OracleReveal");

	/** 揭过没有（本机）：按存档局种子 + 第几次临世 + 完成回合认 */
	FString KeyOf(const FXWWorld& W, const FOracleCard& C) { return FString::Printf(TEXT("%d_%d_%d"), W.GetWorldSeed(), C.Court, C.DoneTurn); }
	bool Revealed(const FXWWorld& W, const FOracleCard& C) { bool b = false; GConfig->GetBool(Section, *KeyOf(W, C), b, GGameUserSettingsIni); return b; }
	void MarkRevealed(const FXWWorld& W, const FOracleCard& C) { GConfig->SetBool(Section, *KeyOf(W, C), true, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }

	bool bFlipped[3] = { false, false, false };
	bool& Open() { static bool V = false; return V; }
	TWeakPtr<SWidget>& Live() { static TWeakPtr<SWidget> V; return V; }   // 屏上那张：关时只移除它（栈顶可能是别人的卡）

	const FOracleCard* DoneCard(const FXWWorld& W)
	{
		const FOracleCard* C = XWOracles::GetCurrentCard(W);
		return C && C->Status == EOracleCardStatus::Done ? C : nullptr;
	}

	FText SuitName(FName Suit) { return XWText::Get(*(FString(TEXT("UI.Oracle.Suit.")) + Suit.ToString())); }

	void Close()
	{
		if (!Open()) { return; }
		Open() = false;
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Remove(SXWLayerHost::ELayer::Card, Live().Pin()); }
		Live().Reset();
	}

	/** 一张小牌（90 × 144）：扣着画牌背（门与钥匙纹的占位：眼纹贴图）；翻开写这一样 */
	class SGraceCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGraceCard) {}
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(FText, Body)
			SLATE_ARGUMENT(bool, bEmpty)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			using namespace XWTheme;
			using namespace XWC3;
			Index = A._Index;
			auto Fill = [](const FLinearColor& Col) { return SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col)); };
			ChildSlot
			[
				SNew(SBox).WidthOverride(100.f).HeightOverride(156.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([this]() { bFlipped[Index] = true; return FReply::Handled(); })
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[Fill(Gold)]
						+ SOverlay::Slot().Padding(2.f)[Fill(Ink2)]
						+ SOverlay::Slot().Padding(6.f)   // 牌背
						[
							SNew(SOverlay).Visibility_Lambda([this]() { return bFlipped[Index] ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
							+ SOverlay::Slot()[Fill(Panel2)]
							+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56.f).HeightOverride(56.f)[SNew(SImage).Image(Image(TEXT("oracle/eye"))).ColorAndOpacity(FSlateColor(GodLight))]]
						]
						+ SOverlay::Slot().Padding(FMargin(8.f, 12.f))   // 牌面
						[
							SNew(SVerticalBox).Visibility_Lambda([this]() { return bFlipped[Index] ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(A._Title, Kai(ESize::L, true), A._bEmpty ? Dim : Gold)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)[Label(A._Body, Sans(ESize::ExtraSmall), A._bEmpty ? Dim : Cream, true, 84.f)]
						]
					]
				]
			];
		}
	private:
		int32 Index = 0;
	};

	/** 整张竖卡（420 × 600，卡片层） */
	class SRevealCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRevealCard) {}
		SLATE_END_ARGS()
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter) { Next(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		/** Enter：依次翻；三张都翻了再按就关 */
		static void Next()
		{
			for (bool& B : bFlipped) { if (!B) { B = true; return; } }
			Close();
		}
		/** 「关闭」钮：还有扣着的就一次全翻开，都翻了再点就关（原来一张一张翻，要点四下才关） */
		static void FlipAllOrClose()
		{
			bool bAny = false;
			for (bool& B : bFlipped) { if (!B) { B = true; bAny = true; } }
			if (!bAny) { Close(); }
		}
		void Construct(const FArguments&)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			const FOracleCard* Card = W ? DoneCard(*W) : nullptr;
			FOracleSettlement G;
			if (!W || !Card || !XWOracles::GetGrace(*W, *Card, G)) { ChildSlot[SNullWidget::NullWidget]; return; }
			const FOracleItemDef* Did = XWOracles::FindItem(Card->DoneItem);

			TSharedRef<SHorizontalBox> Suits = SNew(SHorizontalBox);
			TArray<FOracleCardFace> Faces;
			XWOracles::GetCardFaces(*Card, Faces);
			for (const FOracleCardFace& F : Faces)
			{
				const bool bDid = Did && F.Suit == Did->Suit;
				Suits->AddSlot().AutoWidth().Padding(5.f, 0.f)[SuitToken(F.Suit, F.bLit, bDid, 34.f)];
			}

			// 三张：尊敬 · 神性 · 那一件
			FText GiftTitle = XWText::Get(TEXT("UI.OracleReveal.None"));
			FText GiftBody = FText::GetEmpty();
			const bool bGift = !G.Gift.IsNone();
			if (bGift)
			{
				// 奖池那一行的名字：理性之叶给出来的是叶子种类的 Id，稳定的叶子是物品 Id，都折回奖池行
				FString Row = G.Gift.ToString();
				if (Row == TEXT("Oracle.StableLeaf")) { Row = TEXT("StableLeaf"); }
				else if (XWAppeasementKinds::Find(G.Gift)) { Row = TEXT("Leaf"); }
				GiftTitle = XWText::Get(*(TEXT("OracleRewards.") + Row + TEXT(".Name")));
				const FCityHandle Capital = W->GetCities().GetCapitalOf(XWC3Court::YogCiv());
				const FCity* Cap = Capital.IsSet() ? W->GetCities().Find(Capital) : nullptr;
				FString Body = G.GiftItem.IsSet() ? XWItems::Describe(*W, G.GiftItem) : FString();
				if (Cap) { Body += (Body.IsEmpty() ? TEXT("") : TEXT("\n")) + XWTheme::Fmt(TEXT("UI.OracleReveal.Stored"), TEXT("City"), FText::FromString(Cap->Name)).ToString(); }
				GiftBody = FText::FromString(Body);
			}
			for (bool& B : bFlipped) { B = false; }

			const FText VoiceLine = XWText::Get(*(TEXT("OracleArcana.") + Card->Arcana.ToString() + TEXT(".Voice")));
			const FText DoneLine = Did ? XWTheme::Fmt(TEXT("UI.OracleReveal.DoneLine"), TEXT("Suit"), SuitName(Did->Suit), TEXT("Item"), FText::FromString(Did->DisplayName)) : FText::GetEmpty();
			FSlateFontInfo VoiceFont = Kai(ESize::M);
			VoiceFont.TypefaceFontName = FName(TEXT("Italic"));

			TSharedRef<SWidget> Body = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SOracleCard).Arcana(Card->Arcana).Scale(0.5f).Seal(EOracleSeal::Done)]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)[Suits]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[RibbonTitle(XWText::Get(TEXT("UI.OracleReveal.Title")), false)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)[Label(VoiceLine, VoiceFont, God, true, 360.f)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(DoneLine, Sans(ESize::S, true), Cream)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SGraceCard).Index(0).Title(XWText::Get(TEXT("UI.OracleReveal.RespectTitle"))).Body(XWTheme::Fmt(TEXT("UI.OracleReveal.Respect"), TEXT("N"), XWText::Int(FMath::RoundToInt(G.Respect))))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SGraceCard).Index(1).Title(XWText::Get(TEXT("UI.OracleReveal.DivinityTitle"))).Body(XWTheme::Fmt(TEXT("UI.OracleReveal.Divinity"), TEXT("N"), XWText::Int(FMath::RoundToInt(G.Divinity)))).bEmpty(G.Divinity <= 0.f)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SGraceCard).Index(2).Title(GiftTitle).Body(GiftBody).bEmpty(!bGift)]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)
				[
					SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.OracleReveal.Close"))).OnClicked(FSimpleDelegate::CreateStatic(&SRevealCard::FlipAllOrClose))   // 库藏页拆了（只读面板主脉络），没有「查看库藏」
				];

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([]() { return FReply::Handled(); })[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(XWTheme::Dark))]]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).WidthOverride(420.f).HeightOverride(680.f)   // 底下的缎带钮不压框
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SPanelC3).bCorners(true).bDash(true).Padding(FMargin(20.f, 18.f, 20.f, 14.f))[Body]]
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -10.f, -10.f, 0.f))   // 右上「完成」火漆
							[SNew(SBox).WidthOverride(64.f).HeightOverride(64.f)[SNew(SImage).Image(Image(TEXT("oracle/seal_done")))]]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)   // 键位行在卡外
					[
						SNew(SOverlay)   // 还有扣着的：左键翻开 · Enter 依次翻开；都翻了：Enter 关闭
						+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { return bFlipped[0] && bFlipped[1] && bFlipped[2] ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
							[Keys({ { XWText::Get(TEXT("UI.OracleReveal.KeyClick")), XWText::Get(TEXT("UI.OracleReveal.KeyClickDo")) }, { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.OracleReveal.KeyEnterDo")) } })]]
						+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { return bFlipped[0] && bFlipped[1] && bFlipped[2] ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
							[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.OracleReveal.Close")) } })]]
					]
				]
			];
		}
	};

	void Show()
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (Open()) { Host->Remove(SXWLayerHost::ELayer::Card, Live().Pin()); }
		Open() = true;
		TSharedRef<SWidget> Card = SNew(SRevealCard);
		Live() = Card;
		Host->Push(SXWLayerHost::ELayer::Card, Card);
	}
}

namespace XWC3OracleReveal
{
	using namespace XWC3RevealImpl;

	bool Pending()
	{
		const FXWWorld* W = XWC3Court::World();
		const FOracleCard* C = W ? DoneCard(*W) : nullptr;
		return C && !Revealed(*W, *C);
	}

	void MaybeShow()
	{
		// 等这一帧发指令的那一页先收好（谕令单下达后自己关卡片层），下一帧再比
		static bool bQueued = false;
		if (bQueued) { return; }
		bQueued = true;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			bQueued = false;
			const FXWWorld* W = XWC3Court::World();
			const FOracleCard* C = W ? DoneCard(*W) : nullptr;
			if (!C || Revealed(*W, *C) || Open()) { return false; }
			MarkRevealed(*W, *C);
			Show();
			return false;
		}));
	}

	void DevFlip()
	{
		for (bool& B : bFlipped) { if (!B) { B = true; return; } }
	}

	void ShowForDev()
	{
		const FXWWorld* W = XWC3Court::World();
		const FOracleCard* C = W ? DoneCard(*W) : nullptr;
		if (!C) { UE_LOG(LogXW, Display, TEXT("[XW.UI] no completed oracle card (XW.Court card <arcana> <suit>, then XW.Court power <power> or a matching edict)")); return; }
		MarkRevealed(*W, *C);
		Show();
	}
}
