// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWEdictSheet.h"

#include "UI/C3/SXWCourtHub.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "World/Authority.h"
#include "World/Cases.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"
#include "Widgets/Text/STextBlock.h"

namespace XWC3DocsImpl
{
	int32& Cur() { static int32 V = INDEX_NONE; return V; }
	int32& Carried() { static int32 V = INDEX_NONE; return V; }
	FName& Picked() { static FName V; return V; }          // 拿着的印
	FName& Hover() { static FName V; return V; }           // 停在哪枚印上
	bool& Others() { static bool bValue = false; return bValue; }     // 「其他处理」展开
	FPersonHandle& Chosen() { static FPersonHandle V; return V; }
	FString& LastWhy() { static FString V; return V; }
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> S; return S; }
	const FName DocsSeg(TEXT("Seg.Docs"));
	bool& Year() { static bool bValue = false; return bValue; }        // 年里的突发（两次临世之间，规格第三节末）

	/** 这一页列的份：临世里同案卷册；年里只列开着的突发 */
	void DocsBook(TArray<const FDocCase*>& Out)
	{
		if (!Year()) { XWC3Court::Book(Out); return; }
		Out.Reset();
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return; }
		TArray<const FDocCase*> Open;
		XWCases::GetOpen(*W, XWC3Court::YogCiv(), Open);
		for (const FDocCase* C : Open) { if (C->bSudden) { Out.Add(C); } }
	}

	struct FSeal { const TCHAR* Act; const TCHAR* Icon; };
	const FSeal Main[] = { { TEXT("Act.Approve"), TEXT("s-ok") }, { TEXT("Act.Reject"), TEXT("s-no") }, { TEXT("Act.Shelve"), TEXT("s-shelve") }, { TEXT("Act.Delegate"), TEXT("s-deleg") }, { TEXT("Act.Inspect"), TEXT("s-insp") } };
	const FSeal Other[] = { { TEXT("Act.Amend"), TEXT("s-ok") }, { TEXT("Act.Draft"), TEXT("s-insp") }, { TEXT("Act.Ignore"), TEXT("s-no") } };

	const FDocCase* CurrentCase();
	/** 人选之争（卷里两本以上荐同一个官）：准要先挑一位 */
	void Nominees(TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FXWWorld* W = XWC3Court::World();
		if (W && CurrentCase()) { XWCases::GetNominees(*W, *CurrentCase(), Out); }
	}
	bool IsPickApprove(FName A) { TArray<FPersonHandle> N; if (A == FName(TEXT("Act.Approve"))) { Nominees(N); } return N.Num() > 0; }
	bool NeedsPerson(FName A) { return A == FName(TEXT("Act.Delegate")) || A == FName(TEXT("Act.Inspect")) || IsPickApprove(A); }

	const FDocCase* CurrentCase()
	{
		const FXWWorld* W = XWC3Court::World();
		const int32 T = XWC3Docs::CurrentThread();
		return W && T != INDEX_NONE ? XWDocs::FindCase(*W, T) : nullptr;
	}

	FText ActName(FName A) { return XWText::Get(*(TEXT("CaseActions.") + A.ToString() + TEXT(".Name"))); }
	FText ActSmall(FName A) { return XWText::Get(*(TEXT("UI.Docs.Small.") + A.ToString())); }

	/** 这枚印现在能不能用；不能时写原因（规格 D4：灰着写「需要：……」，不藏） */
	bool CanUse(FName A, FText& Why)
	{
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* C = CurrentCase();
		if (!W || !C) { return false; }
		if (A == FName(TEXT("Act.Amend"))) { return !Year() && XWC3Edict::CanAmend(C->Thread, &Why); }   // 修改后批准 = 谕令单简版
		if (A == FName(TEXT("Act.Inspect")) && W->Court.EdictsUsed >= XWParams::Get<FEdictParams>().CourtUses) { Why = XWText::Get(TEXT("UI.Docs.EdictsOut")); return false; }
		TArray<FPersonHandle> Cands;
		XWCases::GetDelegates(*W, *C, Cands);
		FString S;
		const bool bOk = XWCases::CanHandle(*W, XWC3Court::YogCiv(), C->Thread, A, &S, A == FName(TEXT("Act.Delegate")) && Cands.Num() > 0 ? Cands[0] : FPersonHandle());
		if (!bOk) { Why = FText::FromString(S); }
		return bOk;
	}

	void Next(int32 Dir)
	{
		TArray<const FDocCase*> Book;
		DocsBook(Book);
		if (Book.Num() == 0) { return; }
		const int32 I = Book.IndexOfByPredicate([](const FDocCase* C) { return C->Thread == XWC3Docs::CurrentThread(); });
		Cur() = Book[((I == INDEX_NONE ? 0 : I) + Dir + Book.Num()) % Book.Num()]->Thread;
		Picked() = NAME_None; LastWhy().Reset();
	}

	/** 盖下去：照印发指令；不过就留着印、写原因 */
	void Stamp()
	{
		const FDocCase* C = CurrentCase();
		if (!C || Picked().IsNone()) { return; }
		FXWCommand Cmd;
		if (Picked() == FName(TEXT("Act.Inspect")))   // 调查核实 = 下敕令「巡察一事」，占 1 道（规格第四节）
		{
			Cmd.Verb = ECommandVerb::IssueEdict;
			Cmd.Id = TEXT("InspectCase");
			Cmd.Slot = C->Thread;
			Cmd.Actor = Chosen();
		}
		else
		{
			Cmd.Verb = ECommandVerb::HandleCase;
			Cmd.Slot = C->Thread;
			Cmd.Id = Picked();
			if (Picked() == FName(TEXT("Act.Delegate")) || IsPickApprove(Picked())) { Cmd.Target = Chosen(); }   // 委派给谁；人选之争准哪一位
		}
		const FCommandResult R = XWC3Court::Issue(Cmd);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] stamp %s on %d: %s"), *Picked().ToString(), C->Thread, *R.Code);
		if (R.Code == TEXT("Bargain") && Cmd.Actor.IsSet())   // 承办人开了条件：当场弹谕令单简版第四步答（只答记着的条件，不重判）
		{
			XWC3Edict::OpenBargainAnswer(Cmd.Id, Cmd, C->Thread);
			Picked() = NAME_None; Chosen() = FPersonHandle(); LastWhy().Reset();
			return;
		}
		if (!R.bOk) { LastWhy() = R.Text; return; }
		Picked() = NAME_None; Chosen() = FPersonHandle(); LastWhy().Reset();
		Next(1);
	}

	/** 盖印处的虚线圈 */
	class SDashCircle : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDashCircle) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(150.0, 150.0); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const FVector2f C = S * 0.5f;
			const float R = FMath::Min(S.X, S.Y) * 0.5f - 2.f;
			const FLinearColor Col = FLinearColor::FromSRGBColor(FColor(0x8a, 0x6a, 0x40, 0x99));
			for (int32 I = 0; I < 48; I += 2)
			{
				TArray<FVector2f> Pts;
				for (int32 K = 0; K <= 3; ++K) { const float A = (I + K / 3.f) * UE_TWO_PI / 48.f; Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, 2.f);
			}
			return Layer;
		}
	};

	/** 印架的一行：悬停记下（会怎样跟着换），左键拿起 */
	class SSealRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSealRow) {}
			SLATE_ARGUMENT(FName, Act)
			SLATE_ARGUMENT(FString, Icon)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			using namespace XWTheme;
			using namespace XWC3;
			Act = A._Act;
			FText Why;
			bEnabled = CanUse(Act, Why);
			FSlateFontInfo NF = Kai(ESize::ExtraLarge, true);
			NF.Size = 21.f;
			NF.LetterSpacing = 190;
			const FLinearColor Off = FLinearColor::FromSRGBColor(FColor(0x6b, 0x60, 0x68));
			ChildSlot
			[
				SNew(SBox).WidthOverride(362.f).HeightOverride(70.f).Padding(FMargin(10.f, 0.f, 12.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
					[SNew(SBox).WidthOverride(56.f).HeightOverride(56.f).RenderOpacity(bEnabled ? 1.f : 0.45f)[SNew(SImage).Image(Image(TEXT("docs/") + A._Icon))]]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(ActName(Act), NF, bEnabled ? Cream : Off)]
						+ SVerticalBox::Slot().AutoHeight()[bEnabled ? Label(ActSmall(Act), Sans(ESize::S), Dim)
							: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(Why).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(Bad)).OverflowPolicy(ETextOverflowPolicy::Ellipsis))]   // 用不了时原因顶替副标题，只占一行（折成三行会盖住下一颗印、点不到）；整句写在悬停的说明框
					]
				]
			];
		}
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override { SCompoundWidget::OnMouseEnter(Geo, E); Hover() = Act; }
		virtual void OnMouseLeave(const FPointerEvent& E) override { SCompoundWidget::OnMouseLeave(E); if (Hover() == Act) { Hover() = NAME_None; } }
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() != EKeys::LeftMouseButton || !bEnabled) { return FReply::Unhandled(); }
			if (Act == FName(TEXT("Act.Amend"))) { XWC3Edict::OpenAmend(XWC3Docs::CurrentThread(), XWC3Edict::EReason::Case); return FReply::Handled(); }   // 不拿印，开谕令单简版
			Picked() = Act; LastWhy().Reset();
			if (NeedsPerson(Act))   // 委派、调查核实：默认停在第一位候选（负责人在最前）
			{
				const FXWWorld* W = XWC3Court::World();
				TArray<FPersonHandle> Cands;
				if (IsPickApprove(Act)) { Nominees(Cands); }   // 人选之争：先停在第一本荐的人
				else if (W && CurrentCase()) { XWCases::GetDelegates(*W, *CurrentCase(), Cands); }
				Chosen() = Cands.Num() > 0 ? Cands[0] : FPersonHandle();
			}
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(bEnabled ? EMouseCursor::Hand : EMouseCursor::Default); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const bool bSel = Picked() == Act, bHov = Hover() == Act;
			if (bSel || bHov)   // 样张：悬停金、拿起红，左边一道竖线
			{
				const FLinearColor C = bSel ? XWTheme::Red : XWTheme::Gold;
				for (int32 I = 0; I < 8; ++I) { XWC3::PaintRect(Out, Layer, Geo, FVector2f(S.X * I / 8.f, 0.f), FVector2f(S.X / 8.f + 0.5f, S.Y), FLinearColor(C.R, C.G, C.B, (bSel ? 0.3f : 0.18f) * (1.f - I / 8.f))); }
				XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, FVector2f(3.f, S.Y), C);
			}
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
		}
	private:
		FName Act;
		bool bEnabled = false;
	};

	TSharedRef<SWidget> Abs(float X, float Y, const TSharedRef<SWidget>& W)
	{
		return SNew(SBox).Padding(FMargin(X, Y, 0.f, 0.f)).HAlign(HAlign_Left).VAlign(VAlign_Top)[W];
	}

	/** 奏章纸上的盖印处：拿着印时圈里画那枚印（悬着），左键盖下 */
	TSharedRef<SWidget> StampSpot()
	{
		using namespace XWTheme;
		using namespace XWC3;
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([]() { if (!NeedsPerson(Picked())) { Stamp(); } return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(150.f).HeightOverride(150.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SDashCircle)]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[SNew(STextBlock).Text(XWText::Get(TEXT("UI.Docs.Spot"))).Font(Kai(ESize::B)).ColorAndOpacity(FSlateColor(Dim)).Visibility_Lambda([]() { return Picked().IsNone() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })]
					+ SOverlay::Slot().Padding(FMargin(-10.f))
					[
						SNew(SBox).RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(-14.f)))).RenderTransformPivot(FVector2D(0.5, 0.5)).RenderOpacity(0.85f)
						.Visibility_Lambda([]() { return Picked().IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
						[
							SNew(SImage).Image_Lambda([]()
							{
								for (const FSeal& S : Main) { if (Picked() == FName(S.Act)) { return Image(FString(TEXT("docs/")) + S.Icon); } }
								for (const FSeal& S : Other) { if (Picked() == FName(S.Act)) { return Image(FString(TEXT("docs/")) + S.Icon); } }
								return Image(TEXT("docs/s-ok"));
							})
						]
					]
				]
			];
	}

	/** 正中那份奏章（奏章纸加盖印处） */
	TSharedRef<SWidget> Paper(const FDocCase& C)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		FSlateFontInfo TF = Kai(ESize::Heading2, true);
		TF.Size = 34.f;
		TF.LetterSpacing = 270;
		FSlateFontInfo BF = Sans(ESize::ExtraLarge);
		BF.Size = 19.f;
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		FPersonHandle First;
		FText Prop;
		struct FSaid { FPersonHandle Author; FString Text; int32 Count = 1; };
		TArray<FSaid> Saids;   // 同一人一字不差的几道（请安这类）并成一段，写「同样的 N 道」
		for (int32 Id : C.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(*W, Id);
			if (!M) { continue; }
			const FString Said = XWMemorials::RenderSaid(*W, *M);
			if (FSaid* Same = Saids.FindByPredicate([M, &Said](const FSaid& S) { return S.Author == M->Author && S.Text == Said; })) { ++Same->Count; }
			else { Saids.Add({ M->Author, Said, 1 }); }
		}
		// 「呈报人」段前行：卷头已写全部呈报人；一卷只有一人时段前不再写，几个人时只在换人的地方写
		TSet<FPersonHandle> Authors;
		for (const FSaid& S : Saids) { Authors.Add(S.Author); }
		FPersonHandle Prev;
		for (const FSaid& S : Saids)
		{
			const bool bNewAuthor = Authors.Num() > 1 && S.Author != Prev;
			Prev = S.Author;
			if (bNewAuthor) { Body->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.Memorials.ReporterLine"), TEXT("Who"), FText::FromString(XWFamily::GetDisplayName(*W, S.Author))), Sans(ESize::S), Dim)]; }
			Body->AddSlot().AutoHeight()[Label(FText::FromString(S.Text), BF, Cream, true, 520.f)];
			if (S.Count > 1) { Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Memorials.Repeat"), TEXT("N"), XWText::Int(S.Count)), Sans(ESize::S), Dim)]; }
		}
		for (int32 Id : C.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(*W, Id);
			if (!M) { continue; }
			if (!First.IsSet()) { First = M->Author; }
			if (Prop.IsEmpty() && M->Proposal.Verb != ECommandVerb::Num && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held))   // 只看还等着批的那一本
			{
				const FEdictDef* E = M->Proposal.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(M->Proposal.Id) : XWEdicts::FindByVerb(M->Proposal.Verb);   // 包原指令的（任命官职）Id 是官职
				if (E) { Prop = XWText::Get(*(TEXT("Edicts.") + E->Id.ToString() + TEXT(".Name"))); }
			}
		}
		const FOfficeDef* O = First.IsSet() ? XWOffices::GetOffice(*W, First) : nullptr;
		FString From = First.IsSet() ? XWFamily::GetDisplayName(*W, First) : FString();
		if (O) { From += TEXT(" · ") + XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))).ToString(); }
		const FText Subject = XWC3Court::SubjectName(C);
		if (!Subject.IsEmpty() && C.Subject != FNetNode::Of(First)) { From += TEXT(" · ") + Subject.ToString(); }   // 说的是他自己（谢恩、请安）：名字不写两遍
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
			[
				SNew(SBox).HeightOverride(48.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/ttl_hot")))]
					+ SOverlay::Slot().VAlign(VAlign_Center).Padding(FMargin(30.f, 0.f))[Label(XWC3Court::ShortName(C), TF, Cream)]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 18.f)[Label(XWTheme::Fmt(TEXT("UI.Memorials.ReporterLine"), TEXT("Who"), FText::FromString(From)), Sans(ESize::L), Dim, true, 420.f)]   // 折行宽让开右上圆托（84 宽），长的呈报人一行不被盖
			+ SVerticalBox::Slot().AutoHeight()[Body]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 12.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(WoodLine))]];
		if (!C.Suggest.IsNone())
		{
			V->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(3.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Red))]]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12.f, 8.f)[Label(XWC3Court::SuggestLine(ActName(C.Suggest))   /* 执事长空缺时犹格代读，署名跟着换（P-52） */, Sans(ESize::L), Dim)]
			];
		}
		if (!Prop.IsEmpty())
		{
			V->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x2a, 0x1a, 0x10))).Padding(FMargin(16.f, 12.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("Common.LabelValue"), TEXT("Label"), XWText::Get(TEXT("UI.Memorials.Proposal")), TEXT("Value"), FText::GetEmpty()), Sans(ESize::L), Dim)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(Prop, Kai(ESize::L, true), Cream)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(TEXT("UI.Docs.ProposalNote")), Sans(ESize::ExtraSmall), Gold)]
				]
			];
		}
		TSharedRef<SWidget> Spot = StampSpot();
		return SNew(SBox).WidthOverride(644.f).HeightOverride(784.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("docs/paper")))]
				+ SOverlay::Slot().Padding(FMargin(62.f, 52.f, 70.f, 0.f))[V]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 46.f, 64.f, 0.f))   // 右上圆托 + 诉求图标
				[
					SNew(SBox).WidthOverride(84.f).HeightOverride(84.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/medal")))]
						+ SOverlay::Slot().Padding(22.f)[SNew(SImage).Image(Image(TEXT("icon/") + XWC3Court::KindIcon(C))).ColorAndOpacity(FSlateColor(Cream))]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 68.f, 64.f))[Spot]
			];   // 盖印被拦的原因写在右边「预计结果」框顶上（HowPanel），不再压在文书卷底下一行（P-51：右对齐不折行，长句伸出卷外被「敕令」钮压住）
	}

	/** 印下方「会怎样」（规格 D5） */
	TSharedRef<SWidget> HowPanel()
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* C = CurrentCase();
		const FName A = Hover().IsNone() ? Picked() : Hover();
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (!LastWhy().IsEmpty())   // 刚才盖印被拦：原因整句折行写在框顶
		{
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Label(FText::FromString(LastWhy()), Sans(ESize::M), Bad, true, 380.f)];
		}
		if (!W || !C || A.IsNone())
		{
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f)[Label(XWText::Get(TEXT("UI.Docs.HowIdle")), Sans(ESize::M), Dim)];
			return TipFrame(V, 420.f);
		}
		const XWCases::FCasePreview P = XWCases::Preview(*W, C->Thread, A, Chosen());
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(XWTheme::Fmt(TEXT("UI.Docs.HowTitle"), TEXT("Act"), ActName(A)), Kai(ESize::ExtraLarge, true), Gold)];
		if (FText Why; !CanUse(A, Why) && !Why.IsEmpty()) { V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(Why, Sans(ESize::M), Bad, true, 380.f)]; }   // 印上只露一行，整句写这里
		auto Row = [&V](const TCHAR* Key, const FString& S, const FLinearColor& Col)
		{
			if (S.IsEmpty()) { return; }
			V->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[SNew(SBox).WidthOverride(40.f)[Label(XWText::Get(Key), Sans(ESize::M), Dim)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(FText::FromString(S), Sans(ESize::M), Col, true, 320.f)]
			];
		};
		Row(TEXT("UI.Docs.HowExec"), P.Exec, XWTheme::Text);
		Row(TEXT("UI.Docs.HowPeople"), P.People, XWTheme::Text);
		Row(TEXT("UI.Docs.HowLocal"), P.Local, XWTheme::Text);
		if (P.bOracle) { Row(TEXT("UI.Docs.HowOracle"), XWText::Get(TEXT("UI.Docs.HowOracleDone")).ToString(), GodLight); }
		return TipFrame(V, 420.f);
	}

	/** 屏二：委派神官 / 调查核实 选人（规格 D10 ~ D12） */
	TSharedRef<SWidget> PickPanel()
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* C = CurrentCase();
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (!W || !C) { return V; }
		const bool bNominee = IsPickApprove(Picked());   // 人选之争：列各本荐的人，准一位、其余驳回
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Label(XWTheme::Fmt(bNominee ? TEXT("UI.Docs.PickNominee") : TEXT("UI.Docs.PickPrompt"), TEXT("Name"), XWC3Court::ShortName(*C)), Sans(ESize::L), XWTheme::Text, true, 400.f)];
		TArray<FPersonHandle> Cands;
		if (bNominee) { Nominees(Cands); } else { XWCases::GetDelegates(*W, *C, Cands); }
		TArray<FPersonHandle> Authors;
		for (int32 Id : C->Memorials) { if (const FMemorial* M = XWMemorials::Find(*W, Id)) { Authors.AddUnique(M->Author); } }
		const FPersonHandle King = W->GetProtagonist();
		for (int32 I = 0; I < Cands.Num() && I < 5; ++I)
		{
			const FPersonHandle P = Cands[I];
			const FOfficeDef* O = XWOffices::GetOffice(*W, P);
			FString Tags = O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))).ToString() : FString();
			if (Authors.Contains(P)) { Tags += (Tags.IsEmpty() ? TEXT("") : TEXT(" · ")) + XWText::Get(TEXT("UI.Memorials.Reporter")).ToString(); }
			const int32 Busy = XWErrands::CountActiveOf(*W, P);
			Tags += (Tags.IsEmpty() ? TEXT("") : TEXT(" · ")) + (Busy > 0 ? XWTheme::Fmt(TEXT("UI.Docs.Busy"), TEXT("N"), XWText::Int(Busy)).ToString() : XWText::Get(TEXT("UI.Docs.NotBusy")).ToString());
			const FKingRegard R = XWAuthority::GetRegard(*W, P, King);
			const FText Regard = XWTheme::Fmt(TEXT("UI.Docs.Regard"), TEXT("Grace"), XWText::Int(FMath::RoundToInt(R.Grace)), TEXT("Dread"), XWText::Int(FMath::RoundToInt(R.Dread)), TEXT("Hate"), XWText::Int(FMath::RoundToInt(R.Hate)));
			const bool bOwner = C->Owner == P;
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([P]() { Chosen() = P; return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(14.f, 10.f)).RenderOpacity(Busy > 0 ? 0.7f : 1.f)
					.BorderBackgroundColor_Lambda([P]() { return FSlateColor(Chosen() == P ? FLinearColor::FromSRGBColor(FColor(0x5a, 0x1a, 0x24)) : XWTheme::Panel2); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)[SNew(SOverlay) + SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))] + SOverlay::Slot()[XWC3Portrait::InRing(P, 48.f, 13.f)]]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(XWFamily::GetDisplayName(*W, P)), Kai(ESize::ExtraLarge, true), Cream)]
							+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(Tags), Sans(ESize::ExtraSmall), Dim)]
							+ SVerticalBox::Slot().AutoHeight()[Label(Regard, Sans(ESize::ExtraSmall), Dim)]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
						[SNew(SBox).Visibility(bOwner ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Label(XWText::Get(TEXT("UI.Docs.Recommended")), Sans(ESize::ExtraSmall, true), Gold)]]
					]
				]
			];
		}
		// 选中的人一句会怎样（委派：逐本预演）
		V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(STextBlock).AutoWrapText(true).Font(Sans(ESize::M)).ColorAndOpacity(FSlateColor(Cream)).Text_Lambda([]()
			{
				const FXWWorld* W2 = XWC3Court::World();
				const FDocCase* C2 = CurrentCase();
				if (!W2 || !C2 || !Chosen().IsSet()) { return FText::GetEmpty(); }
				const XWCases::FCasePreview P = XWCases::Preview(*W2, C2->Thread, Picked(), Chosen());
				return FText::FromString(P.People.IsEmpty() ? P.Exec : P.Exec + TEXT("\n") + P.People);
			})
		];
		V->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 16.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 16.f, 0.f)
			[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Common.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Picked() = NAME_None; Chosen() = FPersonHandle(); LastWhy().Reset(); }))]
			+ SHorizontalBox::Slot().AutoWidth()
			[SNew(SButtonC3).Kind(EButton::Main).Width(230.f).Text(XWText::Get(TEXT("UI.Docs.StampNow"))).OnClicked(FSimpleDelegate::CreateStatic(&Stamp))]
		];
		return SNew(SBox).WidthOverride(455.f).HeightOverride(Year() ? 750.f : 690.f)   // 临世里右下有「结束临世」红绸（约从 800 起）：面板底边停在 790，「盖印」不被压
			[SNew(SPanelC3).Title(ActName(Picked())).bDash(true).Padding(FMargin(24.f, 48.f, 24.f, 20.f))[V]];
	}

	TSharedRef<SWidget> SealRack()
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		if (Others())
		{
			for (const FSeal& S : Other) { Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SSealRow).Act(S.Act).Icon(S.Icon)]; }
		}
		else
		{
			for (const FSeal& S : Main)
			{
				const FCaseActionDef* D = XWCases::FindAction(FName(S.Act));
				if (Year() && !(D && D->bBetweenCourts)) { continue; }
				Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SSealRow).Act(S.Act).Icon(S.Icon)];
			}
		}
		FSlateFontInfo HF = Kai(ESize::L);
		HF.LetterSpacing = 300;
		return SNew(SBox).WidthOverride(430.f).HeightOverride(500.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("docs/rack")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 18.f, 0.f, 0.f))[Label(XWText::Get(TEXT("UI.Docs.Rack")), HF, Gold)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(34.f, 54.f, 0.f, 0.f))[Rows]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 20.f))
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).Visibility(Year() ? EVisibility::Collapsed : EVisibility::Visible)
					.OnClicked_Lambda([]() { Others() = !Others(); Picked() = NAME_None; return FReply::Handled(); })
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(0.f, 8.f))
						[SNew(SBox).WidthOverride(362.f).HAlign(HAlign_Center)[Label(Others() ? XWText::Get(TEXT("UI.Docs.OthersBack")) : XWTheme::Fmt(TEXT("UI.Docs.Others"), TEXT("N"), XWText::Int(3)), Kai(ESize::L, true), Cream)]]
					]
				]
			];
	}

	/** 批阅文书页：正在批哪份、拿着哪枚印、停在哪枚、展没展开、选了谁、份数变了就重画 */
	class SDocsPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDocsPage) {}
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
			TArray<const FDocCase*> Book;
			DocsBook(Book);
			return FString::Printf(TEXT("%d|%d|%s|%s|%d|%d|%d"), XWC3Docs::CurrentThread(), Book.Num(), *Picked().ToString(), *Hover().ToString(), Others() ? 1 : 0, Chosen().IsSet() ? Chosen().Index : -1, LastWhy().Len());
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			Shown = Key();
			TArray<const FDocCase*> Book;
			DocsBook(Book);
			const FDocCase* C = CurrentCase();
			TSharedRef<SOverlay> Page = SNew(SOverlay);
			if (C)
			{
				Page->AddSlot()[Abs(288.f, Year() ? 84.f : 108.f, Paper(*C))];   // 临世里左上有切换条（到 147）：文书下移 24，标题牌不被压
				FSlateFontInfo NF = Kai(ESize::ExtraLarge, true);
				Page->AddSlot()[Abs(52.f, 552.f, SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([]() { Next(1); return FReply::Handled(); })
					[SNew(SBox).WidthOverride(216.f).HeightOverride(248.f)[SNew(SImage).Image(Image(TEXT("docs/pile")))]])];
				Page->AddSlot()[Abs(60.f, 776.f, SNew(SBox).WidthOverride(170.f).HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Label(XWText::Get(TEXT("UI.Docs.PileA")), Sans(ESize::L), XWTheme::Text)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(4.f, 0.f)[Label(XWText::Int(Book.Num()), NF, Gold)]   // 连桌上摊着的这份一起数：和祈愿栏角标、入口页同一个数（原来不算桌上这份，三处对不上）
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Label(XWText::Get(TEXT("UI.Court.Copies")), Sans(ESize::L), XWTheme::Text)]
					])];
				if (NeedsPerson(Picked())) { Page->AddSlot()[Abs(995.f, 100.f, PickPanel())]; }
				else
				{
					Page->AddSlot()[Abs(990.f, 96.f, SealRack())];
					Page->AddSlot()[Abs(995.f, 612.f, HowPanel())];
				}
			}
			if (Year())
			{
				FSlateFontInfo HF = Kai(ESize::ExtraLarge, true);
				HF.LetterSpacing = 190;
				Page->AddSlot()[Abs(24.f, 24.f, SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(XWText::Get(TEXT("UI.Docs.Back")))
					.OnClicked(FSimpleDelegate::CreateLambda([]() { Year() = false; if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); } })))];
				Page->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 30.f, 0.f, 0.f))[Label(XWText::Get(TEXT("UI.Docs.YearHead")), HF, Gold)];
				if (!C) { Page->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[XWC3CourtHub::MakeEmptyState(XWText::Get(TEXT("UI.Docs.YearNone")), XWText::Get(TEXT("UI.Court.NothingFlavor")))]; }   // 空状态与临世里的「无事」同一套
				// 键位条（样张 07：左键印 / 悬停印 / 左键那一叠 / Esc）
				TArray<FKeyHint> K;
				if (C) { K = { { XWText::Get(TEXT("UI.Docs.KeySeal")), XWText::Get(TEXT("UI.Docs.KeySealDo")) }, { XWText::Get(TEXT("UI.Docs.KeyHover")), XWText::Get(TEXT("UI.Docs.KeyHoverDo")) }, { XWText::Get(TEXT("UI.Docs.KeyPile")), XWText::Get(TEXT("UI.Docs.KeyPileDo")) } }; }
				K.Add({ FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Docs.Back")) });
				Page->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 18.f))[Keys(K)];
			}
			else { Page->AddSlot()[Abs(24.f, 72.f, XWC3CourtHub::MakeSwitchStrip(ShellRef(), DocsSeg))]; }
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("docs/desk")))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(1600.f).HeightOverride(900.f)[Page]]);
		}
	};
}

namespace XWC3Docs
{
	void OpenYear()
	{
		using namespace XWC3DocsImpl;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		Year() = true;
		Picked() = NAME_None; Hover() = NAME_None; Others() = false; Chosen() = FPersonHandle(); LastWhy().Reset();
		Host->ClearAll();
		Host->Push(SXWLayerHost::ELayer::Page, SNew(SDocsPage));
	}

	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell)
	{
		using namespace XWC3DocsImpl;
		ShellRef() = Shell;
		Year() = false;
		Picked() = NAME_None; Hover() = NAME_None; Others() = false; Chosen() = FPersonHandle(); LastWhy().Reset();
		if (Carried() != INDEX_NONE) { Cur() = Carried(); Carried() = INDEX_NONE; }
		return SNew(SDocsPage);
	}

	bool IsActive()
	{
		const FXWWorld* W = XWC3Court::World();
		const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
		if (!S || S->Id != XWC3DocsImpl::DocsSeg) { return false; }
		TArray<const FDocCase*> Book;
		XWC3DocsImpl::DocsBook(Book);
		return Book.Num() > 0;
	}

	int32 CurrentThread()
	{
		TArray<const FDocCase*> Book;
		XWC3DocsImpl::DocsBook(Book);
		const int32 C = XWC3DocsImpl::Cur();
		if (Book.ContainsByPredicate([C](const FDocCase* D) { return D->Thread == C; })) { return C; }
		return Book.Num() > 0 ? Book[0]->Thread : INDEX_NONE;
	}

	void SetThread(int32 Thread)
	{
		XWC3DocsImpl::Cur() = Thread;
		XWC3DocsImpl::Picked() = NAME_None;
		XWC3DocsImpl::LastWhy().Reset();
	}

	void Carry(int32 Thread)
	{
		XWC3DocsImpl::Carried() = Thread;
		XWC3DocsImpl::Cur() = Thread;
	}

	FReply OnKey(const FKeyEvent& E)
	{
		using namespace XWC3DocsImpl;
		if (E.GetKey() == EKeys::Escape && !Picked().IsNone()) { Picked() = NAME_None; Chosen() = FPersonHandle(); return FReply::Handled(); }   // 拿着印时 Esc 放回
		return FReply::Unhandled();
	}

	void DevHover(FName Action) { XWC3DocsImpl::Hover() = Action; }
	void DevPick(FName Action)
	{
		using namespace XWC3DocsImpl;
		Picked() = Action;
		if (NeedsPerson(Action))
		{
			const FXWWorld* W = XWC3Court::World();
			TArray<FPersonHandle> Cands;
			if (W && CurrentCase()) { XWCases::GetDelegates(*W, *CurrentCase(), Cands); }
			Chosen() = Cands.Num() > 0 ? Cands[0] : FPersonHandle();
		}
	}
	void DevOthers() { XWC3DocsImpl::Others() = true; }
	void DevStamp() { XWC3DocsImpl::Stamp(); }
}
