// Copyright Epic Games, Inc. All Rights Reserved.

// 议事会页、召见与密室小议的三步页（规格-05 第三节）。群聊窗本身在 SXWTalkWindow.cpp。

#include "UI/C3/SXWTalkWindow.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWCourtHub.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Dialogue.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3TalkPagesImpl
{
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> S; return S; }
	int32& Step() { static int32 V = 1; return V; }
	TArray<FPersonHandle>& Picked() { static TArray<FPersonHandle> V; return V; }
	int32& Topic() { static int32 V = INDEX_NONE; return V; }     // 议题线号；INDEX_NONE = 不设议题
	bool& More() { static bool bValue = false; return bValue; }
	FName& PageKind() { static FName V; return V; }
	bool& Carried() { static bool bValue = false; return bValue; }   // 入口页拖进来的：进页时不清选择
	TWeakPtr<SWidget>& PickLive() { static TWeakPtr<SWidget> V; return V; }   // 屏上那张选人 / 选议题页（外壳换页后失效）

	/** ② 的「上殿」：召见走敕令「召见」，密室小议开一场 */
	void EnterTalk(bool bSummons)
	{
		FXWCommand C;
		if (bSummons)   // 召见：敕令「召见」（Target 第一位、People 其余、Slot 议题），规则 OnSummon 开场
		{
			C.Verb = ECommandVerb::IssueEdict;
			C.Id = TEXT("Summon");
			C.Target = Picked()[0];
			for (int32 I = 1; I < Picked().Num(); ++I) { C.People.Add(Picked()[I]); }
		}
		else
		{
			C.Verb = ECommandVerb::Talk;
			C.Id = TEXT("Open");
			C.Ids = { FName(TEXT("SmallCouncil")) };
			C.People = Picked();
		}
		C.Slot = Topic();
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] enter %s: %s %s"), bSummons ? TEXT("Summons") : TEXT("SmallCouncil"), *R.Code, *R.Text);
	}

	const FDialogue* OpenOf(FName Kind)
	{
		const FXWWorld* W = XWC3Court::World();
		const FDialogue* D = W ? XWDialogue::FindOpenOf(*W, W->GetProtagonist()) : nullptr;
		if (!D) { return nullptr; }
		if (Kind == FName(TEXT("Summons"))) { return D->Kind == FName(TEXT("Summons")) || D->Kind == FName(TEXT("Space")) ? D : nullptr; }
		return D->Kind == Kind ? D : nullptr;
	}

	/** 拖进来的祈愿：放下 = 开议 / 换议题 */
	class SPetitionDrop : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPetitionDrop) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_EVENT(FOnThreadDropped, OnDropped)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { OnDropped = A._OnDropped; ChildSlot[A._Content.Widget]; }
		virtual FReply OnDrop(const FGeometry& Geo, const FDragDropEvent& E) override
		{
			const TSharedPtr<XWC3::FPetitionDragOp> Op = E.GetOperationAs<XWC3::FPetitionDragOp>();
			if (!Op.IsValid()) { return FReply::Unhandled(); }
			OnDropped.ExecuteIfBound(Op->Thread);
			return FReply::Handled();
		}
	private:
		FOnThreadDropped OnDropped;
	};

	void OpenCouncil(int32 Thread)
	{
		if (XWC3Talk::OpenDialogue() != INDEX_NONE) { XWC3Talk::Act(TEXT("Next"), [](FXWCommand&) {}); }   // 换议题：这一场先关
		FXWCommand C;
		C.Verb = ECommandVerb::Talk;
		C.Id = TEXT("Open");
		C.Ids = { FName(TEXT("Council")) };
		C.Slot = Thread;
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] Talk Open Council %d: %s %s"), Thread, *R.Code, *R.Text);
	}

	/** 议事会页：开着就是群聊窗，没开是一句「从右侧祈愿栏拖一份进来开议」；整页接得住拖来的祈愿 */
	class SCouncilPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCouncilPage) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Body, SBox)]; Rebuild(); }
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (XWC3Talk::OpenDialogue() != Shown) { Rebuild(); }
		}
	private:
		TSharedPtr<SBox> Body;
		int32 Shown = -2;
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			Shown = XWC3Talk::OpenDialogue();
			auto End = []() { if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->Continue(); } };   // 散会：外壳走到下一段
			TSharedRef<SWidget> Mid = SNullWidget::NullWidget;
			if (OpenOf(TEXT("Council"))) { Mid = XWC3Talk::MakeWindow(640.f, FSimpleDelegate::CreateLambda(End)); }   // 底边到 785，不压外壳左下的「看地图」「敕令」与键位行
			else
			{
				TArray<const FDocCase*> Book;
				XWC3Court::Book(Book);
				// 能议的祈愿直接列在中间（点一份开议），不只靠拖右栏的章：右栏折起或认不出时也看得见；一份都没有写「本次没有要议的祈愿」
				TSharedRef<SVerticalBox> Hint = SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(Book.Num() > 0 ? TEXT("UI.Talk.DropHere") : TEXT("UI.Talk.AllDone")), Kai(ESize::Heading3, true), Dim)];
				constexpr int32 MaxListed = 6;
				for (int32 I = 0; I < Book.Num() && I < MaxListed; ++I)
				{
					const int32 Thread = Book[I]->Thread;
					const FText Subject = XWC3Court::SubjectName(*Book[I]);   // 钮上写「类别 · 当事人」，同开议后的议题行，同类几份分得清
					const FText Name = Subject.IsEmpty() ? XWC3Court::ShortName(*Book[I]) : FText::FromString(XWC3Court::ShortName(*Book[I]).ToString() + TEXT(" · ") + Subject.ToString());
					Hint->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, I == 0 ? 20.f : 8.f, 0.f, 0.f)
					[SNew(SButtonC3).Kind(EButton::Second).Width(480.f).Text(Name).OnClicked(FSimpleDelegate::CreateLambda([Thread]() { OpenCouncil(Thread); }))];
				}
				if (Book.Num() > MaxListed) { Hint->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Talk.MoreInRack"), TEXT("N"), XWText::Int(Book.Num() - MaxListed)), Sans(ESize::S), Dim)]; }
				Mid = SNew(SBox).WidthOverride(1180.f).HeightOverride(640.f)
					[
						SNew(SPanelC3).Kind(EPanel::Big).bDash(true)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
							[Hint]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
							[SNew(SButtonC3).Kind(EButton::Second).Width(200.f).Text(XWText::Get(TEXT("UI.Talk.EndCouncil"))).OnClicked(FSimpleDelegate::CreateLambda(End))]
						]
					];
			}
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("talk/council")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 30.f, 90.f, 0.f))
				[SNew(SPetitionDrop).OnDropped(FOnThreadDropped::CreateStatic(&OpenCouncil))[Mid]]);
		}
	};

	/** 托盘上一个空位：虚线圆（样张 06 .slot：62、2px #4b3f55 虚线） */
	class SDashRing : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDashRing) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(62.0, 62.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const FVector2f C = S * 0.5f;
			const float R = FMath::Min(S.X, S.Y) * 0.5f - 1.5f;
			for (int32 I = 0; I < 32; I += 2)
			{
				TArray<FVector2f> Pts;
				for (int32 K = 0; K <= 3; ++K) { const float A = (I + K / 3.f) * UE_TWO_PI / 32.f; Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(FColor(0x4b, 0x3f, 0x55)), true, 2.f);
			}
			return Layer;
		}
	};

	/** 步骤条的带圈序号（样张 06 .flow3 .s i：22 圆、1.5 描边 #5b4a3a；现在这一步红底） */
	class SFlowDot : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFlowDot) {}
			SLATE_ARGUMENT(bool, bOn)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { bOn = A._bOn; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(22.0, 22.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f C = FVector2f(Geo.GetLocalSize()) * 0.5f;
			TArray<FVector2f> Ring;
			for (int32 I = 0; I <= 24; ++I) { const float A = I * UE_TWO_PI / 24.f; Ring.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 10.f); }
			if (bOn) { XWC3::PaintPolygon(Out, Layer, Geo, TConstArrayView<FVector2f>(Ring.GetData(), 24), XWTheme::Red); }
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Ring, ESlateDrawEffect::None, bOn ? XWTheme::Red : FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a)), true, 1.5f);
			return Layer;
		}
	private:
		bool bOn = false;
	};

	/** 表里步骤名前写着序号（「1 选择人选」），序号画进圆里，名字去掉它 */
	FText StripNo(const FText& In)
	{
		const FString S = In.ToString();
		int32 I = 0;
		while (I < S.Len() && FChar::IsDigit(S[I])) { ++I; }
		return I > 0 && I < S.Len() && S[I] == TEXT(' ') ? FText::FromString(S.Mid(I + 1)) : In;
	}

	/** 组标题：金字 + 后面一道渐隐的线（样张 06 .grp） */
	TSharedRef<SWidget> GroupHead(const FText& Title)
	{
		using namespace XWTheme;
		FSlateFontInfo F = Kai(ESize::L, true);
		F.LetterSpacing = 125;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[XWC3::Label(Title, F, Gold)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a)).CopyWithNewOpacity(0.7f)))]];
	}

	/** 一位候选：能不能召（召见拼一道敕令问 Check；密室小议都能） */
	bool CanPick(FPersonHandle P, FText& Why)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || PageKind() != FName(TEXT("Summons"))) { return true; }
		FXWCommand C;
		C.Verb = ECommandVerb::IssueEdict;
		C.Id = TEXT("Summon");
		C.Target = P;
		C.Issuer = W->GetProtagonist();
		const FCommandResult R = XWCommand::Check(*W, C);
		if (!R.bOk) { Why = FText::FromString(R.Text); }
		return R.bOk;
	}

	/** 卡上第二行：官职；bAge 时再补年龄（同名的人靠它分辨） */
	FText SubLine(FPersonHandle P, const FOfficeDef* O, bool bAge)
	{
		const FXWWorld* W = XWC3Court::World();
		const FPerson* X = W ? W->GetEntities().FindPerson(P) : nullptr;
		const FText Office = O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))) : FText::GetEmpty();
		if (!bAge || !X) { return Office; }
		const FText Age = XWTheme::Fmt(TEXT("UI.Person.AgeN"), TEXT("N"), XWText::Int(X->Age));
		return Office.IsEmpty() ? Age : FText::FromString(Office.ToString() + TEXT(" · ") + Age.ToString());
	}

	/** 一位候选的卡：名字放不下就折行；bAge 时（同屏有同名的人）在官职那行补年龄 */
	TSharedRef<SWidget> PersonCard(FPersonHandle P, const FText& Tag, bool bAge)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FOfficeDef* O = W ? XWOffices::GetOffice(*W, P) : nullptr;
		FText Why;
		const bool bOk = CanPick(P, Why);
		// 重名的人显示名带括号（家族 / 谁之子 / 哪里）：名字一行大字，括号那段另起一行小字，不在括号中间折行
		const FPerson* X = W ? W->GetEntities().FindPerson(P) : nullptr;
		const FString Full = W ? XWFamily::GetDisplayName(*W, P) : FString();
		const bool bSplit = X && !X->Name.IsEmpty() && Full.Len() > X->Name.Len() && Full.StartsWith(X->Name);
		const FString Main = bSplit ? X->Name : Full;
		const FString Qual = bSplit ? Full.RightChop(X->Name.Len()) : FString();
		TSharedRef<SWidget> Card = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bOk)
			.OnClicked_Lambda([P]()
			{
				const FTalkKindDef* K = XWDialogue::FindKind(PageKind());
				if (Picked().Contains(P)) { Picked().Remove(P); }
				else if (Picked().Num() < (K ? K->Seats : 3)) { Picked().Add(P); }
				return FReply::Handled();
			})
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(12.f, 8.f)).RenderOpacity(bOk ? 1.f : 0.45f)
				.BorderBackgroundColor_Lambda([P]() { return FSlateColor(Picked().Contains(P) ? XWTheme::RedDark : XWTheme::Panel2); })
				[
					SNew(SBox).WidthOverride(240.f)   // 170 → 240：「阿达帕（奥扬泰家）」整个放得下，一行四张
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[SNew(SBox).WidthOverride(52.f).HeightOverride(52.f)[SNew(SOverlay) + SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))] + SOverlay::Slot()[XWC3Portrait::InRing(P, 52.f, 13.f)]]]   /* 40 → 52：头像看得清是谁 */
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(Main), Kai(ESize::L, true), Cream, true, 186.f)]
							+ SVerticalBox::Slot().AutoHeight()[Qual.IsEmpty() ? SNullWidget::NullWidget : Label(FText::FromString(Qual), Sans(ESize::S), Dim, true, 186.f)]
							+ SVerticalBox::Slot().AutoHeight()[Label(SubLine(P, O, bAge), Sans(ESize::ExtraSmall), Dim)]
							+ SVerticalBox::Slot().AutoHeight()[Label(Tag, Sans(ESize::ExtraSmall), Gold)]
						]
					]
				]
			];
		if (bOk) { return Card; }
		return WithTip(Card, [Why](int32) { FTipContent T; T.Title = Why; return T; });
	}

	/** ② 选择议题（可不选）：在场的人递的祈愿、不设议题，选中那份的三行，底下返回与「上殿」 */
	void BuildSummonsPickTopic(const FXWWorld* W, const TArray<const FDocCase*>& Book, const TSharedRef<SVerticalBox>& V, bool bSummons, int32 SummonsLeft)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FString Names;
		for (FPersonHandle P : Picked()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT("  ")) + XWFamily::GetDisplayName(*W, P); }
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Label(XWTheme::Fmt(TEXT("Common.LabelValue"), TEXT("Label"), XWText::Get(TEXT("UI.Talk.Lineup")), TEXT("Value"), FText::FromString(Names)), Sans(ESize::L), Cream)];
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(14.0, 10.0));
		for (const FDocCase* C : Book)
		{
			bool bTheirs = false;
			FPersonHandle By;
			for (int32 Id : C->Memorials) { if (const FMemorial* M = XWMemorials::Find(*W, Id)) { if (!By.IsSet()) { By = M->Author; } if (Picked().Contains(M->Author)) { bTheirs = true; } } }
			const int32 Thread = C->Thread;
			Row->AddSlot()
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([Thread]() { Topic() = Thread; return FReply::Handled(); })
				[
					SNew(SVerticalBox).RenderOpacity(bTheirs || Topic() == Thread ? 1.f : 0.55f)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(bTheirs ? XWTheme::Fmt(TEXT("UI.Talk.ByWho"), TEXT("Who"), FText::FromString(XWFamily::GetDisplayName(*W, By))) : FText::GetEmpty(), Sans(ESize::ExtraSmall, true), Gold)]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SPetitionCard).Icon(XWC3Court::KindIcon(*C)).Title(XWC3Court::ShortName(*C)).bUrgent(C->bSudden).Scale(0.7f).bHot(Topic() == Thread)]
				]
			];
		}
		Row->AddSlot()   // 不设议题
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { Topic() = INDEX_NONE; return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Topic() == INDEX_NONE ? RedDark : Ink2).Padding(FMargin(14.f, 30.f))
				[
					SNew(SBox).WidthOverride(82.f).HeightOverride(90.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Talk.NoTopic")), Kai(ESize::L, true), Cream)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Talk.NoTopicSub")), Sans(ESize::ExtraSmall), Dim, true, 82.f)]
					]
				]
			]
		];
		// 议题区（祈愿卡 + 选中那份的三行）放进滚动框、占满托盘以上的高度：祈愿多时不溢出面板，底下返回与「上殿」不动
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		List->AddSlot().AutoHeight()[Row];
		if (const FDocCase* Sel = Topic() != INDEX_NONE ? XWDocs::FindCase(*W, Topic()) : nullptr)   // 选中那份的三行（同呈册的悬停卡）
		{
			const FTipContent T = XWC3Memorials::CaseTip(*Sel);
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			for (const TSharedRef<SWidget>& R : T.Rows) { Rows->AddSlot().AutoHeight().Padding(0.f, 2.f)[R]; }
			List->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Rows];
		}
		V->AddSlot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 10.f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)[List]];
		V->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Talk.Back"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 1; }))]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
			[Label(bSummons ? XWTheme::Fmt(TEXT("UI.Talk.UsesOnEnter"), TEXT("N"), XWText::Int(SummonsLeft)) : XWText::Get(TEXT("UI.Talk.NoLimit")), Sans(ESize::M), Dim)]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButtonC3).Kind(EButton::Main).Width(200.f).Text(XWText::Get(TEXT("UI.Talk.Enter"))).bEnabled(Picked().Num() > 0 && (!bSummons || SummonsLeft > 0))
				.OnClicked(FSimpleDelegate::CreateLambda([bSummons]() { EnterTalk(bSummons); }))
			]
		];
	}

	/** ① 选择人选：上奏的人、官员、更多，底下托盘（座位、次数、「下一步」） */
	void BuildSummonsPickPeople(const FXWWorld* W, const TArray<const FDocCase*>& Book, const TSharedRef<SVerticalBox>& V, int32 MaxSeats, bool bSummons, int32 SummonsLeft)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TArray<FPersonHandle> Authors;
		TMap<FPersonHandle, FText> AuthorTag;
		for (const FDocCase* C : Book)
		{
			for (int32 Id : C->Memorials)
			{
				const FMemorial* M = XWMemorials::Find(*W, Id);
				if (M && !Authors.Contains(M->Author)) { Authors.Add(M->Author); AuthorTag.Add(M->Author, XWC3Court::ShortName(*C)); }
			}
		}
		TArray<FPersonHandle> Officers, Others;
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		W->GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization != Civ || H == W->GetProtagonist() || Authors.Contains(H) || P.IsMonster()) { return; }
			if (XWOffices::GetOffice(*W, H)) { Officers.Add(H); } else if (Others.Num() < 24) { Others.Add(H); }   // 其余进「更多」（能不能召以 Check 为准）
		});
		// 同名的人：名字在这一页出现两次以上的，卡上与托盘里补年龄
		TMap<FString, int32> NameCount;
		for (const TArray<FPersonHandle>* L : { &Authors, &Officers, &Others }) { for (FPersonHandle P : *L) { ++NameCount.FindOrAdd(XWFamily::GetDisplayName(*W, P)); } }
		auto IsDup = [W, &NameCount](FPersonHandle P) { const int32* N = NameCount.Find(XWFamily::GetDisplayName(*W, P)); return N && *N > 1; };
		// 人名区放进滚动框、占满托盘以上的高度；托盘固定在面板底（「更多」展开 24 人也不溢出面板）
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		auto Group = [&List, &IsDup](const FText& Title, const TArray<FPersonHandle>& People, const TMap<FPersonHandle, FText>* Tags, bool bFold)
		{
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[GroupHead(Title)];   // 组为空也写标题（不写的话面板九成空）
			if (bFold)   // 「更多」展开后标题右端「收起」，回到只有呈报人与重臣
			{
				Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
				[SNew(SButtonC3).Kind(EButton::Paper).Width(120.f).Text(XWText::Get(TEXT("UI.Talk.Fold"))).OnClicked(FSimpleDelegate::CreateLambda([]() { More() = false; }))];
			}
			List->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 8.f)[Head];
			if (People.Num() == 0) { List->AddSlot().AutoHeight().Padding(4.f, 0.f, 0.f, 10.f)[Label(XWText::Get(TEXT("UI.Talk.GroupEmpty")), Sans(ESize::M), Dim)]; return; }
			TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 10.0));
			for (FPersonHandle P : People) { Wrap->AddSlot()[PersonCard(P, Tags && Tags->Contains(P) ? (*Tags)[P] : FText::GetEmpty(), IsDup(P))]; }
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Wrap];
		};
		Group(XWText::Get(TEXT("UI.Talk.GroupAuthors")), Authors, &AuthorTag, false);
		Group(XWText::Get(TEXT("UI.Talk.GroupOfficers")), Officers, nullptr, false);
		if (More()) { Group(XWTheme::Fmt(TEXT("UI.Talk.More"), TEXT("N"), XWText::Int(Others.Num())), Others, nullptr, true); }
		else if (Others.Num() > 0)
		{
			List->AddSlot().AutoHeight().HAlign(HAlign_Left)
			[SNew(SButtonC3).Kind(EButton::Paper).Width(180.f).Text(XWTheme::Fmt(TEXT("UI.Talk.More"), TEXT("N"), XWText::Int(Others.Num()))).OnClicked(FSimpleDelegate::CreateLambda([]() { More() = true; }))];
		}
		V->AddSlot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 10.f)[SNew(SScrollBox) + SScrollBox::Slot().Padding(0.f, 0.f, 12.f, 0.f)[List]];
		// 托盘（照样张 06 .tray：暗底条，「已选」+ 座位，已选的人头像 + 名字、空座虚线圆，右边次数与「下一步」）
		TSharedRef<SHorizontalBox> Seats = SNew(SHorizontalBox);
		for (int32 I = 0; I < MaxSeats; ++I)
		{
			if (Picked().IsValidIndex(I))
			{
				const FPersonHandle P = Picked()[I];
				Seats->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[SNew(SBox).WidthOverride(62.f).HeightOverride(62.f)[SNew(SOverlay) + SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))] + SOverlay::Slot()[XWC3Portrait::InRing(P, 62.f, 16.f)]]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(XWFamily::GetDisplayName(*W, P) + (IsDup(P) ? TEXT(" · ") + SubLine(P, nullptr, true).ToString() : FString())), Kai(ESize::L, true), Cream)]
				];
			}
			else { Seats->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[SNew(SDashRing)]; }
		}
		V->AddSlot().AutoHeight()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(18.f, 0.f))
				[
					SNew(SBox).HeightOverride(86.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(XWText::Get(TEXT("UI.Talk.TrayLabel")), Sans(ESize::B), Dim)]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Seats]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
						[Label(FText::FromString(XWTheme::Fmt(TEXT("UI.Talk.Picked"), TEXT("N"), XWText::Int(Picked().Num()), TEXT("Max"), XWText::Int(MaxSeats)).ToString() + TEXT(" · ") + (bSummons ? XWTheme::Fmt(TEXT("UI.Talk.UsesSummon"), TEXT("N"), XWText::Int(SummonsLeft)) : XWText::Get(TEXT("UI.Talk.NoLimit"))).ToString()), Sans(ESize::M), XWTheme::Text)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Main).Width(290.f).Text(XWText::Get(TEXT("UI.Talk.NextStep"))).bEnabled(Picked().Num() > 0).Why(XWText::Get(TEXT("UI.Talk.NoPick"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 2; }))]   // 宽 240 → 270：「下一步：选择议题」不再被切掉
					]
				]
			]
		];
	}

	/** 召见 / 密室小议页顶的三步条 */
	TSharedRef<SHorizontalBox> MakeTalkStepBar()
	{
		using namespace XWTheme;
		using namespace XWC3;
		// 步骤条：带圈序号、中间短线、居中（照样张 06 .flow3）
		TSharedRef<SHorizontalBox> Steps = SNew(SHorizontalBox);
		const TCHAR* StepKeys[] = { TEXT("UI.Talk.Step1"), TEXT("UI.Talk.Step2"), TEXT("UI.Talk.Step3") };
		for (int32 I = 0; I < 3; ++I)
		{
			const bool bOn = Step() == I + 1;
			if (I > 0) { Steps->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[SNew(SBox).WidthOverride(40.f).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a))))]]; }
			Steps->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SFlowDot).bOn(bOn)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(XWText::Int(I + 1), Sans(ESize::S), bOn ? Cream : Dim)]
			];
			Steps->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(StripNo(XWText::Get(StepKeys[I])), Sans(ESize::B), bOn ? Cream : Dim)];
		}
		return Steps;
	}

	/** 召见 / 密室小议：第一步选人、第二步选议题、第三步上殿（开着一场就是群聊窗） */
	class SSummonsPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSummonsPage) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Body, SBox)]; Rebuild(); }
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
			FString K = FString::Printf(TEXT("%d|%d|%d|%d|%d"), XWC3Talk::OpenDialogue(), Step(), Topic(), More() ? 1 : 0, Picked().Num());
			for (FPersonHandle P : Picked()) { K += FString::FromInt(P.Index); }
			return K;
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			Shown = Key();
			const FXWWorld* W = XWC3Court::World();
			const bool bSummons = PageKind() == FName(TEXT("Summons"));
			auto Back = []() { Step() = 1; Picked().Reset(); Topic() = INDEX_NONE; if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->ShowHub(); } };
			if (OpenOf(PageKind()))   // ③ 上殿：群聊窗压到 640 高
			{
				Body->SetContent(
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("talk/audience")))]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 30.f, 90.f, 0.f))[XWC3Talk::MakeWindow(640.f, FSimpleDelegate::CreateLambda(Back))]);   // 同议事会：上 145、底边到 785，不压外壳左下的「看地图」「敕令」、右下「结束临世」与键位行（原来贴底 40，P-45）
				return;
			}
			if (!W) { return; }
			const FEdictParams& EP = XWParams::Get<FEdictParams>();
			const int32 SummonsLeft = FMath::Max(0, EP.SummonsPerCourt - W->Court.SummonsUsed);
			const FTalkKindDef* K = XWDialogue::FindKind(PageKind());
			const int32 MaxSeats = K ? K->Seats : 3;
			FSlateFontInfo TF = Kai(ESize::Heading3, true);
			TF.LetterSpacing = 190;
			TSharedRef<SHorizontalBox> Steps = MakeTalkStepBar();
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)[Steps];
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			if (Step() == 1)   // ① 选择人选
			{
				BuildSummonsPickPeople(W, Book, V, MaxSeats, bSummons, SummonsLeft);
			}
			else   // ② 选择议题（可不选）
			{
				BuildSummonsPickTopic(W, Book, V, bSummons, SummonsLeft);
			}
			// 面板照样张 06 .pick：left 150、top 150、1220 × 640，收在切换条下、底栏上（再往下会压「敕令」钮、被「结束临世」盖住右下角）
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[XWC3CourtHub::MakeHallBackdrop()]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(150.f, 150.f, 0.f, 0.f))
				[
					SNew(SBox).WidthOverride(1220.f).HeightOverride(640.f)
					[SNew(SPanelC3).Title(XWText::Get(*(TEXT("UI.Talk.Kind.") + PageKind().ToString()))).bDash(true).Padding(FMargin(36.f, 50.f, 36.f, 24.f))[V]]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(24.f, 72.f, 0.f, 0.f))   // 左上切换条：返回 + 四处
				[XWC3CourtHub::MakeSwitchStrip(ShellRef(), FName(*(FString(TEXT("Seg.")) + PageKind().ToString())))]);
		}
	};
}

namespace XWC3Talk
{
	TSharedRef<SWidget> MakeCouncilPage(const TWeakPtr<SXWCourtShell>& Shell)
	{
		XWC3TalkPagesImpl::ShellRef() = Shell;
		return SNew(XWC3TalkPagesImpl::SCouncilPage);
	}

	bool CouncilOwnsMain()
	{
		const FXWWorld* W = XWC3Court::World();
		const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
		return S && S->Id == FName(TEXT("Seg.Council"));
	}

	TSharedRef<SWidget> MakeSummonsPage(const TWeakPtr<SXWCourtShell>& Shell, FName Kind)
	{
		using namespace XWC3TalkPagesImpl;
		ShellRef() = Shell;
		if (PageKind() != Kind && !Carried()) { Step() = 1; Picked().Reset(); Topic() = INDEX_NONE; More() = false; }
		Carried() = false;
		PageKind() = Kind;
		TSharedRef<SWidget> Page = SNew(SSummonsPage);
		PickLive() = Page;
		return Page;
	}

	FReply OnPickKey(const FKeyEvent& E)
	{
		using namespace XWC3TalkPagesImpl;
		// 选人 / 选议题页的 Enter：① 选了人就进 ②；② 照「上殿」钮的条件开场。页上没开场、键位行写着「Enter 下一步」
		if (E.GetKey() != EKeys::Enter || !PickLive().IsValid() || OpenOf(PageKind())) { return FReply::Unhandled(); }
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return FReply::Unhandled(); }
		const bool bSummons = PageKind() == FName(TEXT("Summons"));
		if (Step() == 1) { if (Picked().Num() > 0) { Step() = 2; } return FReply::Handled(); }
		const int32 SummonsLeft = FMath::Max(0, XWParams::Get<FEdictParams>().SummonsPerCourt - W->Court.SummonsUsed);
		if (Picked().Num() > 0 && (!bSummons || SummonsLeft > 0)) { EnterTalk(bSummons); }
		return FReply::Handled();
	}

	void CarryInto(int32 Thread)
	{
		using namespace XWC3TalkPagesImpl;
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* C = W ? XWDocs::FindCase(*W, Thread) : nullptr;
		Step() = 1; Picked().Reset(); Topic() = Thread; More() = false; Carried() = true;
		if (!C) { return; }
		for (int32 Id : C->Memorials) { if (const FMemorial* M = XWMemorials::Find(*W, Id)) { Picked().AddUnique(M->Author); break; } }   // 递那份的人先选上
	}

	void DevPick(int32 N)
	{
		using namespace XWC3TalkPagesImpl;
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return; }
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		Picked().Reset();
		for (const FDocCase* C : Book) { for (int32 Id : C->Memorials) { if (const FMemorial* M = XWMemorials::Find(*W, Id)) { if (Picked().Num() < N) { Picked().AddUnique(M->Author); } } } }
		if (Book.Num() > 0) { Topic() = Book[0]->Thread; }
	}
	void DevStep(int32 InStep) { XWC3TalkPagesImpl::Step() = InStep; }
	void DevOpenCouncil()
	{
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		if (Book.Num() > 0) { XWC3TalkPagesImpl::OpenCouncil(Book[0]->Thread); }
	}
}

namespace XWC3TalkPagesImpl
{
	/** 这个人有关的那一卷突发案（召见的议题）；没有返回 INDEX_NONE */
	int32 SuddenThreadOf(const FXWWorld& W, FPersonHandle P)
	{
		for (const FDocCase& Case : W.Documents.Cases)
		{
			if (!Case.IsOpen() || !Case.bSudden || Case.bWithheld || Case.Civ != XWC3Court::YogCiv()) { continue; }
			if (Case.Owner == P || Case.Subject == FNetNode::Of(P)) { return Case.Thread; }
			for (int32 Id : Case.Memorials)
			{
				const FMemorial* M = XWMemorials::Find(W, Id);
				if (M && (M->Author == P || M->Subject == P)) { return Case.Thread; }
			}
		}
		return INDEX_NONE;
	}

	FXWCommand YearSummon(const FXWWorld& W, FPersonHandle P)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::IssueEdict;
		C.Id = TEXT("Summon");
		C.Target = P;
		C.Issuer = W.GetProtagonist();
		C.Source = ECommandSource::Player;
		C.Slot = SuddenThreadOf(W, P);
		return C;
	}

	/** 年里召见的那一扇窗：弹卡层，键交给群聊窗；Esc 收场关窗 */
	class SYearTalk : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYearTalk) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(1100.f)
				[XWC3Talk::MakeWindow(720.f, FSimpleDelegate::CreateSP(this, &SYearTalk::Close))]
			];
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { if (XWC3Talk::OpenDialogue() != INDEX_NONE) { XWC3Talk::Act(TEXT("Next"), [](FXWCommand&) {}); } Close(); return FReply::Handled(); }
			return XWC3Talk::OnKey(E);
		}
		void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Remove(SXWLayerHost::ELayer::Card, AsShared()); }
		}
	};
}

namespace XWC3Talk
{
	bool CanSummonInYear(FPersonHandle Person, FText& OutWhy)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return false; }
		const FCommandResult R = XWCommand::Check(*W, XWC3TalkPagesImpl::YearSummon(*W, Person));
		if (!R.bOk) { OutWhy = FText::FromString(R.Text); }
		return R.bOk;
	}

	bool AnySuddenCase()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return false; }
		for (const FDocCase& Case : W->Documents.Cases) { if (Case.IsOpen() && Case.bSudden && !Case.bWithheld && Case.Civ == XWC3Court::YogCiv()) { return true; } }
		return false;
	}

	void SummonInYear(FPersonHandle Person)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!W || !H.IsValid()) { return; }
		const FCommandResult R = XWC3Court::Issue(XWC3TalkPagesImpl::YearSummon(*W, Person));
		UE_LOG(LogXW, Log, TEXT("[XW.UI] year summons: %s %s"), *R.Code, *R.Text);
		if (R.bOk) { H->Push(SXWLayerHost::ELayer::Card, SNew(XWC3TalkPagesImpl::SYearTalk)); }
	}
}
