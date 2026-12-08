// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWMemorialsPage.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWPetitionPaper.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Game/XWDemoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3MemorialsImpl
{
	int32& HoverThread() { static int32 V = INDEX_NONE; return V; }
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> S; return S; }

	const FName MemorialsSeg(TEXT("Seg.Memorials"));

	FText PersonName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		return W && P.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W, P)) : FText::GetEmpty();
	}

	FText OfficeName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		const FOfficeDef* O = W && P.IsSet() ? XWOffices::GetOffice(*W, P) : nullptr;
		return O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))) : FText::GetEmpty();
	}

	/** 第一本带提议的奏章的提议：敕令名；没有返回空 */
	FText ProposalName(const FDocCase& Case)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return FText::GetEmpty(); }
		for (int32 Id : Case.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(*W, Id);
			if (!M || M->Proposal.Verb == ECommandVerb::Num) { continue; }
			const FEdictDef* E = M->Proposal.Id.IsNone() ? nullptr : XWEdicts::Find(M->Proposal.Id);
			if (!E) { E = XWEdicts::FindByVerb(M->Proposal.Verb); }
			if (E) { return XWText::Get(*(TEXT("Edicts.") + E->Id.ToString() + TEXT(".Name"))); }
		}
		return FText::GetEmpty();
	}

	/** 呈报人：圣职 + 名字；一卷几个人递时「某某等 N 人」 */
	FText Reporter(const FDocCase& Case)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return FText::GetEmpty(); }
		TArray<FPersonHandle> Authors;
		for (int32 Id : Case.Memorials) { if (const FMemorial* M = XWMemorials::Find(*W, Id)) { Authors.AddUnique(M->Author); } }
		if (Authors.Num() == 0) { return XWText::Get(TEXT("UI.Court.Nobody")); }
		const FText Office = OfficeName(Authors[0]);
		const FText Name = Office.IsEmpty() ? PersonName(Authors[0]) : FText::FromString(Office.ToString() + TEXT(" ") + PersonName(Authors[0]).ToString());
		return Authors.Num() > 1 ? XWTheme::Fmt(TEXT("UI.Memorials.Many"), TEXT("Name"), Name, TEXT("N"), XWText::Int(Authors.Num())) : Name;
	}

	FText Brief(const FDocCase& Case)
	{
		const FXWWorld* W = XWC3Court::World();
		const FMemorial* M = W && Case.Memorials.Num() > 0 ? XWMemorials::Find(*W, Case.Memorials[0]) : nullptr;
		const FString Key = M ? TEXT("Memo.") + M->Cause.ToString() + TEXT(".Brief") : FString();
		return M && XWText::Has(*Key) ? XWText::Get(*Key) : FText::GetEmpty();
	}

	/** 扇面一张牌：悬停记下是哪一份、左键出全文；画在扇面上的那张透明（悬停时上面另画一张抬起的） */
	class SFanCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFanCard) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(int32, Thread)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Thread = A._Thread; ChildSlot[A._Content.Widget]; }
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override { SCompoundWidget::OnMouseEnter(Geo, E); HoverThread() = Thread; }
		virtual void OnMouseLeave(const FPointerEvent& E) override { SCompoundWidget::OnMouseLeave(E); if (HoverThread() == Thread) { HoverThread() = INDEX_NONE; } }
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
			XWC3Petition::Show(Thread);
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	private:
		int32 Thread = INDEX_NONE;
	};

	/** 执事长的头像：右键出人的菜单（U13） */
	class SPort : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPort) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(FPersonHandle, Person)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Person = A._Person; ChildSlot[A._Content.Widget]; }
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
	private:
		FPersonHandle Person;
	};

	void SelectPerson(FPersonHandle P)
	{
		XWC3Person::Open(P);   // 开人物面板（叠在这一页上面，看得见）
	}

	/** 在地图上指出他：控制器选中、镜头移过去 */
	void LocatePerson(FPersonHandle P)
	{
		UWorld* W = GWorld;
		if (AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr) { PC->SelectPerson(P); }
	}

	FReply SPort::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (E.GetEffectingButton() != EKeys::RightMouseButton || !Person.IsSet() || !W || !Host.IsValid()) { return FReply::Unhandled(); }
		const FPersonHandle P = Person;
		const float Cost = XWYogAbilities::GetCost(*W, EYogAbility::LookPerson);
		TArray<FMenuItem> Items;
		auto Add = [&Items](const TCHAR* Icon, const FText& InText, const FText& Note, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M;
			M.Icon = Icon; M.Text = InText; M.Note = Note; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
			Items.Add(M);
		};
		Add(TEXT("person"), XWText::Get(TEXT("UI.Memorials.Menu.View")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }));
		FXWCommand Look; Look.Verb = ECommandVerb::YogLook; Look.Target = P; Look.Issuer = W->GetProtagonist(); Look.Source = ECommandSource::Player;
		const FCommandResult CanLook = XWYogAbilities::Check(*W, Look);   // 本年听过、神性不够：灰着写原因
		Add(TEXT("listen"), XWText::Get(TEXT("UI.Memorials.Menu.Listen")),
			!CanLook.bOk ? FText::FromString(CanLook.Text) : Cost <= 0.f ? XWText::Get(TEXT("UI.Memorials.Menu.Free")) : XWTheme::Fmt(TEXT("UI.Memorials.Menu.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost))), true, CanLook.bOk, true,
			FSimpleDelegate::CreateLambda([P]() { FXWCommand C; C.Verb = ECommandVerb::YogLook; C.Target = P; const FCommandResult R = XWC3Court::Issue(C); UE_LOG(LogXW, Log, TEXT("[XW.UI] YogLook: %s"), *R.Code); }));
		Add(TEXT("summon"), XWText::Get(TEXT("UI.Memorials.Menu.Summon")), XWText::Get(TEXT("UI.Memorials.Menu.SummonWhy")), true, false, false, FSimpleDelegate());
		Add(TEXT("locate"), XWText::Get(TEXT("UI.Memorials.Menu.Locate")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([P]() { LocatePerson(P); }));
		const TSharedRef<SWidget> Header = Label(PersonName(P), Sans(ESize::S), Cream);
		Host->ShowMenu(ContextMenu(Header, Items), E.GetScreenSpacePosition());
		return FReply::Handled();
	}

	/** 扇面里第 I 张（共 N 张）：相对中线的横偏移、上下偏移、转角（照样张 03：间距 152、每张 8 度、两头往下沉） */
	void FanPose(int32 I, int32 N, float& OutX, float& OutY, float& OutDeg)
	{
		const float T = I - (N - 1) * 0.5f;
		const float Step = N > 7 ? 1064.f / (N - 1) : 152.f;   // 多了收拢，不出案台
		OutX = T * Step;
		OutY = 4.5f * T * T - 10.f;
		OutDeg = T * 8.f;
	}

	/** 居中的槽位：横偏移 Dx（Slate 的居中槽位左右边距整个算偏移） */
	FMargin CenterOffset(float Dx, float Top)
	{
		return Dx >= 0.f ? FMargin(Dx, Top, 0.f, 0.f) : FMargin(0.f, Top, -Dx, 0.f);
	}

	/** 呈册页：案台、执事长、扇面；悬停那一份抬起重画、下面出摘要卡（份数或悬停变了重画上层） */
	class SMemorialsPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMemorialsPage) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SAssignNew(Body, SBox)]
				+ SOverlay::Slot()[SAssignNew(Hot, SBox).Visibility(EVisibility::SelfHitTestInvisible)]
			];
			Rebuild();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			if (Book.Num() != ShownCount) { Rebuild(); }
			if (HoverThread() != ShownHover) { RebuildHot(); }
		}
	private:
		TSharedPtr<SBox> Body, Hot;
		int32 ShownCount = -1;
		int32 ShownHover = -2;

		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			ShownCount = Book.Num();
			TSharedRef<SOverlay> O = SNew(SOverlay) + SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/bg")))];
			if (!W) { Body->SetContent(O); return; }

			// 执事长（规格 M2；主事空着时犹格代读）
			const FPersonHandle Head = XWOffices::GetHead(*W, XWC3Court::YogCiv(), FName(TEXT("Inst.Chamberlain")));
			int32 Urgent = 0;
			for (const FDocCase* C : Book) { if (C->bSudden) { ++Urgent; } }
			FText Say1 = XWTheme::Fmt(TEXT("UI.Memorials.SpeechCount"), TEXT("Count"), XWText::Int(Book.Num()));
			FText Say2 = Urgent > 0 && Book.Num() > 0 ? XWTheme::Fmt(TEXT("UI.Memorials.SpeechTop"), TEXT("Top"), XWC3Court::ShortName(*Book[0])) : XWText::Get(TEXT("UI.Memorials.SpeechCalm"));
			if (!Head.IsSet()) { Say1 = XWText::Get(TEXT("UI.Memorials.NoHead")); }
			const FText Plate = Head.IsSet()
				? FText::FromString(XWC3Court::ChamberlainTitle(Head).ToString() + TEXT(" · ") + PersonName(Head).ToString())   // 执事长空缺、书记代行：写他自己的官名
				: XWText::Get(TEXT("UI.Memorials.Chamberlain"));
			FSlateFontInfo PF = Kai(ESize::B, true);
			PF.LetterSpacing = 110;
			FSlateFontInfo SF = Sans(ESize::ExtraLarge);
			O->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(148.f, 92.f, 0.f, 0.f))   // 撕边羊皮纸 + 名牌 + 一句话
			[
				SNew(SBox).WidthOverride(540.f).HeightOverride(118.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/paper")))]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(46.f, 30.f, 30.f, 0.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(Say1, SF, Cream)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(Say2, SF, Cream)]
					]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(34.f, -15.f, 0.f, 0.f))
					[
						SNew(SBox).HeightOverride(30.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/nameplate")))]
							+ SOverlay::Slot().VAlign(VAlign_Center).Padding(FMargin(20.f, 0.f, 30.f, 0.f))[Label(Plate, PF, Gold)]
						]
					]
				]
			];
			O->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(40.f, 70.f, 0.f, 0.f))   // 头像框（犹格代读时框里换成犹格）
			[
				SNew(SPort).Person(Head)
				[
					SNew(SBox).WidthOverride(122.f).HeightOverride(122.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/port")))]
						+ SOverlay::Slot().Padding(FMargin(24.f))
						[SNew(SImage).Image(Image(TEXT("deco/yog"))).Visibility(Head.IsSet() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)]
					]
				]
			];

			// 扇面：一份一张（次序同案卷册：突发在前），样张中心在 x 800、牌顶 252
			for (int32 I = 0; I < Book.Num(); ++I)
			{
				float X, Y, Deg;
				FanPose(I, Book.Num(), X, Y, Deg);
				const FDocCase& C = *Book[I];
				const int32 Thread = C.Thread;
				O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(CenterOffset(X, 252.f + Y))
				[
					SNew(SFanCard).Thread(Thread)
					[
						SNew(SBox).RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Deg)))).RenderTransformPivot(FVector2D(0.5, 1.4))
						.Visibility_Lambda([Thread]() { return HoverThread() == Thread ? EVisibility::Hidden : EVisibility::HitTestInvisible; })   // 悬停时上层另画抬起的那张；外面一层照样接悬停
						[SNew(SPetitionCard).Icon(XWC3Court::KindIcon(C)).Title(XWC3Court::ShortName(C)).bUrgent(C.bSudden)]
					]
				];
			}
			Body->SetContent(O);
			RebuildHot();
		}

		/** 上层：悬停的那一份抬起 26、放大 1.1、缎带变红，下面出摘要卡 */
		void RebuildHot()
		{
			using namespace XWTheme;
			using namespace XWC3;
			ShownHover = HoverThread();
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			const int32 I = Book.IndexOfByPredicate([](const FDocCase* C) { return C->Thread == HoverThread(); });
			if (I == INDEX_NONE) { Hot->SetContent(SNullWidget::NullWidget); return; }
			float X, Y, Deg;
			FanPose(I, Book.Num(), X, Y, Deg);
			const FDocCase& C = *Book[I];
			const float TipX = FMath::Clamp(X, -450.f, 450.f);
			Hot->SetContent(
				SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(CenterOffset(X, 252.f + Y - 26.f))
				[
					SNew(SBox).RenderTransform(FSlateRenderTransform(FScale2D(1.1f)).Concatenate(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Deg))))).RenderTransformPivot(FVector2D(0.5, 1.4))
					[SNew(SPetitionCard).Icon(XWC3Court::KindIcon(C)).Title(XWC3Court::ShortName(C)).bUrgent(C.bSudden).bHot(true)]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(CenterOffset(TipX, 492.f))
				[TipBox(XWC3Memorials::CaseTip(C), false)]);
		}
	};
}

namespace XWC3Memorials
{
	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell)
	{
		XWC3MemorialsImpl::ShellRef() = Shell;
		XWC3MemorialsImpl::HoverThread() = INDEX_NONE;
		return SNew(XWC3MemorialsImpl::SMemorialsPage);
	}

	bool OwnsMain()
	{
		const FXWWorld* W = XWC3Court::World();
		const FCourtSegmentDef* Seg = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
		if (!Seg || Seg->Id != XWC3MemorialsImpl::MemorialsSeg) { return false; }
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		return Book.Num() > 0;
	}

	void DevHoverFirst()
	{
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		XWC3MemorialsImpl::HoverThread() = Book.Num() > 0 ? Book[0]->Thread : INDEX_NONE;
	}

	XWC3::FTipContent CaseTip(const FDocCase& Case)
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3MemorialsImpl;
		FTipContent T;
		const FText Subject = XWC3Court::SubjectName(Case);
		T.Title = Subject.IsEmpty() ? XWC3Court::ShortName(Case) : FText::FromString(XWC3Court::ShortName(Case).ToString() + TEXT(" · ") + Subject.ToString());
		auto Row = [](const FString& Icon, const TCHAR* Key, const FText& Body, const FLinearColor& IconTint)
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[SNew(SBox).WidthOverride(16.f).HeightOverride(16.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(IconTint))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[SNew(SBox).WidthOverride(64.f)[Label(XWText::Get(Key), Sans(ESize::B), Dim)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Body, Sans(ESize::B), XWTheme::Text, true, 210.f)];
		};
		T.Rows.Add(Row(TEXT("icon/ic-person"), TEXT("UI.Memorials.Reporter"), Reporter(Case), Dim));
		const FText B = Brief(Case);
		T.Rows.Add(Row(TEXT("icon/g-docs"), TEXT("UI.Memorials.Content"), Subject.IsEmpty() ? B : FText::FromString(Subject.ToString() + TEXT("  ") + B.ToString()), Dim));
		const FText Prop = ProposalName(Case);
		if (!Prop.IsEmpty())   // 附带敕令：准奏章的提议同时下达、不占敕令
		{
			T.Rows.Add(Row(TEXT("seal/wax"), TEXT("UI.Memorials.Proposal"), FText::FromString(Prop.ToString() + TEXT("  ") + XWText::Get(TEXT("UI.Memorials.ProposalNote")).ToString()), FLinearColor::White));
		}
		return T;
	}
}
