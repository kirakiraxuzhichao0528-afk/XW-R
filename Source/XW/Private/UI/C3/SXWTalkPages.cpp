// Copyright Epic Games, Inc. All Rights Reserved.

// C3 第 5 步：议事会页、召见与密室小议的三步页（规格-05 第三节）。群聊窗本身在 SXWTalkWindow.cpp。

#include "UI/C3/SXWTalkWindow.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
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

namespace XWC3TalkPagesImpl
{
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> S; return S; }
	int32& Step() { static int32 V = 1; return V; }
	TArray<FPersonHandle>& Picked() { static TArray<FPersonHandle> V; return V; }
	int32& Topic() { static int32 V = INDEX_NONE; return V; }     // 议题线号；INDEX_NONE = 不设议题
	bool& More() { static bool V = false; return V; }
	FName& PageKind() { static FName V; return V; }
	bool& Carried() { static bool V = false; return V; }   // 入口页拖进来的：进页时不清选择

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
		UE_LOG(LogTemp, Log, TEXT("[XW.UI] Talk Open Council %d: %s %s"), Thread, *R.Code, *R.Text);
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
			if (OpenOf(TEXT("Council"))) { Mid = XWC3Talk::MakeWindow(760.f, FSimpleDelegate::CreateLambda(End)); }
			else
			{
				TArray<const FDocCase*> Book;
				XWC3Court::Book(Book);
				Mid = SNew(SBox).WidthOverride(1180.f).HeightOverride(760.f)
					[
						SNew(SPanelC3).Kind(EPanel::Big).bDash(true)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
							[Label(XWText::Get(Book.Num() > 0 ? TEXT("UI.Talk.DropHere") : TEXT("UI.Talk.AllDone")), Kai(ESize::H3, true), Dim)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
							[SNew(SButtonC3).Kind(EButton::Second).Width(200.f).Text(XWText::Get(TEXT("UI.Talk.EndCouncil"))).OnClicked(FSimpleDelegate::CreateLambda(End))]
						]
					];
			}
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("talk/council")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 50.f, 90.f, 0.f))
				[SNew(SPetitionDrop).OnDropped(FOnThreadDropped::CreateStatic(&OpenCouncil))[Mid]]);
		}
	};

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

	TSharedRef<SWidget> PersonCard(FPersonHandle P, const FText& Tag)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FOfficeDef* O = W ? XWOffices::GetOffice(*W, P) : nullptr;
		FText Why;
		const bool bOk = CanPick(P, Why);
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
					SNew(SBox).WidthOverride(170.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)[SNew(SOverlay) + SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))] + SOverlay::Slot().Padding(10.f)[SNew(SImage).Image(Image(TEXT("icon/ic-person"))).ColorAndOpacity(FSlateColor(Cream))]]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(W ? XWFamily::GetDisplayName(*W, P) : FString()), Kai(ESize::L, true), Cream)]
							+ SVerticalBox::Slot().AutoHeight()[Label(O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))) : FText::GetEmpty(), Sans(ESize::XS), Dim)]
							+ SVerticalBox::Slot().AutoHeight()[Label(Tag, Sans(ESize::XS), Gold)]
						]
					]
				]
			];
		if (bOk) { return Card; }
		return WithTip(Card, [Why](int32) { FTipContent T; T.Title = Why; return T; });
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
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 90.f, 40.f))[XWC3Talk::MakeWindow(640.f, FSimpleDelegate::CreateLambda(Back))]);
				return;
			}
			if (!W) { return; }
			const FEdictParams& EP = XWParams::Get<FEdictParams>();
			const int32 SummonsLeft = FMath::Max(0, EP.SummonsPerCourt - W->Court.SummonsUsed);
			const FTalkKindDef* K = XWDialogue::FindKind(PageKind());
			const int32 MaxSeats = K ? K->Seats : 3;
			FSlateFontInfo TF = Kai(ESize::H3, true);
			TF.LetterSpacing = 190;
			// 步骤条
			TSharedRef<SHorizontalBox> Steps = SNew(SHorizontalBox);
			const TCHAR* StepKeys[] = { TEXT("UI.Talk.Step1"), TEXT("UI.Talk.Step2"), TEXT("UI.Talk.Step3") };
			for (int32 I = 0; I < 3; ++I) { Steps->AddSlot().AutoWidth().Padding(0.f, 0.f, 26.f, 0.f)[Label(XWText::Get(StepKeys[I]), Sans(ESize::L, Step() == I + 1), Step() == I + 1 ? Cream : Dim)]; }
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[Steps];
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			if (Step() == 1)   // ① 选择人选
			{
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
					if (XWOffices::GetOffice(*W, H)) { Officers.Add(H); } else if (Others.Num() < 24) { Others.Add(H); }   // 5-7 甲：其余进「更多」（能不能召以 Check 为准）
				});
				auto Group = [&V](const FText& Title, const TArray<FPersonHandle>& People, const TMap<FPersonHandle, FText>* Tags)
				{
					if (People.Num() == 0) { return; }
					V->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 6.f)[Label(Title, Kai(ESize::L, true), Gold)];
					TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 10.0));
					for (FPersonHandle P : People) { Wrap->AddSlot()[PersonCard(P, Tags && Tags->Contains(P) ? (*Tags)[P] : FText::GetEmpty())]; }
					V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Wrap];
				};
				Group(XWText::Get(TEXT("UI.Talk.GroupAuthors")), Authors, &AuthorTag);
				Group(XWText::Get(TEXT("UI.Talk.GroupOfficers")), Officers, nullptr);
				if (More()) { Group(XWTheme::Fmt(TEXT("UI.Talk.More"), TEXT("N"), XWText::Int(Others.Num())), Others, nullptr); }
				else if (Others.Num() > 0)
				{
					V->AddSlot().AutoHeight().HAlign(HAlign_Left)
					[SNew(SButtonC3).Kind(EButton::Paper).Width(180.f).Text(XWTheme::Fmt(TEXT("UI.Talk.More"), TEXT("N"), XWText::Int(Others.Num()))).OnClicked(FSimpleDelegate::CreateLambda([]() { More() = true; }))];
				}
				V->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
				FString Names;
				for (FPersonHandle P : Picked()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT("  ")) + XWFamily::GetDisplayName(*W, P); }
				V->AddSlot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(FText::FromString(Names), Kai(ESize::L, true), Cream)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
					[Label(FText::FromString(XWTheme::Fmt(TEXT("UI.Talk.Picked"), TEXT("N"), XWText::Int(Picked().Num()), TEXT("Max"), XWText::Int(MaxSeats)).ToString() + TEXT(" · ") + (bSummons ? XWTheme::Fmt(TEXT("UI.Talk.UsesSummon"), TEXT("N"), XWText::Int(SummonsLeft)) : XWText::Get(TEXT("UI.Talk.NoLimit"))).ToString()), Sans(ESize::M), Dim)]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(240.f).Text(XWText::Get(TEXT("UI.Talk.NextStep"))).bEnabled(Picked().Num() > 0).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 2; }))]
				];
			}
			else   // ② 选择议题（可不选）
			{
				FString Names;
				for (FPersonHandle P : Picked()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT("  ")) + XWFamily::GetDisplayName(*W, P); }
				V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Label(FText::FromString(XWText::Get(TEXT("UI.Talk.Lineup")).ToString() + TEXT("\uff1a") + Names), Sans(ESize::L), Cream)];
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
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(bTheirs ? XWTheme::Fmt(TEXT("UI.Talk.ByWho"), TEXT("Who"), FText::FromString(XWFamily::GetDisplayName(*W, By))) : FText::GetEmpty(), Sans(ESize::XS, true), Gold)]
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
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Talk.NoTopicSub")), Sans(ESize::XS), Dim, true, 82.f)]
							]
						]
					]
				];
				V->AddSlot().AutoHeight()[Row];
				if (const FDocCase* Sel = Topic() != INDEX_NONE ? XWDocs::FindCase(*W, Topic()) : nullptr)   // 选中那份的三行（同第 3 步悬停卡）
				{
					const FTipContent T = XWC3Memorials::CaseTip(*Sel);
					TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
					for (const TSharedRef<SWidget>& R : T.Rows) { Rows->AddSlot().AutoHeight().Padding(0.f, 2.f)[R]; }
					V->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Rows];
				}
				V->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
				V->AddSlot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Talk.Back"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 1; }))]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
					[Label(bSummons ? XWTheme::Fmt(TEXT("UI.Talk.UsesOnEnter"), TEXT("N"), XWText::Int(SummonsLeft)) : XWText::Get(TEXT("UI.Talk.NoLimit")), Sans(ESize::M), Dim)]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButtonC3).Kind(EButton::Main).Width(200.f).Text(XWText::Get(TEXT("UI.Talk.Enter"))).bEnabled(Picked().Num() > 0 && (!bSummons || SummonsLeft > 0))
						.OnClicked(FSimpleDelegate::CreateLambda([bSummons]()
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
							UE_LOG(LogTemp, Log, TEXT("[XW.UI] enter %s: %s %s"), bSummons ? TEXT("Summons") : TEXT("SmallCouncil"), *R.Code, *R.Text);
						}))
					]
				];
			}
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("bg/hall")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 60.f, 90.f, 0.f))
				[
					SNew(SBox).WidthOverride(1100.f).HeightOverride(700.f)
					[SNew(SPanelC3).Title(XWText::Get(*(TEXT("UI.Talk.Kind.") + PageKind().ToString()))).bDash(true).Padding(FMargin(30.f, 50.f, 30.f, 20.f))[V]]
				]);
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
		return SNew(SSummonsPage);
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
