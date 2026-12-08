// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWTalkWindow.h"

#include "UI/C3/SXWEdictSheet.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/XWDemoPlayerController.h"
#include "LLM/XWLLMClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Cases.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Dialogue.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3TalkImpl
{
	// 输入区与放话的状态（界面自己的，不进世界）
	int32& QuoteLine() { static int32 V = INDEX_NONE; return V; }
	FPersonHandle& Target() { static FPersonHandle V; return V; }
	FName& Intent() { static FName V; return V; }
	FString& Note() { static FString V; return V; }
	bool& Paused() { static bool bValue = false; return bValue; }
	int32& Revealed() { static int32 V = 0; return V; }       // 放出了几句（规则一次排出至多 3 句，界面一句一句放）
	int32& RevealDialogue() { static int32 V = INDEX_NONE; return V; }
	double& NextReveal() { static double V = 0.0; return V; }

	const FName IntentIds[] = { TEXT("Persuade"), TEXT("Promise"), TEXT("Threaten"), TEXT("Probe"), TEXT("Soothe"), TEXT("ExploitCrush") };
	const FName FaceIds[] = { TEXT("Praise"), TEXT("Nod"), TEXT("Frown"), TEXT("Grim"), TEXT("Sneer") };

	const FDialogue* Open()
	{
		const FXWWorld* W = XWC3Court::World();
		return W ? XWDialogue::FindOpenOf(*W, W->GetProtagonist()) : nullptr;
	}

	FText PersonName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		return W && P.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W, P)) : FText::GetEmpty();
	}

	/** 群聊里的称呼：主持的（化身本人）一律写「吾神」，和他自己气泡上方的标签同一个叫法；别人写名字（P-47） */
	FText SpeakerName(const FDialogue& D, FPersonHandle P) { return P.IsSet() && P == D.Host ? XWText::Get(TEXT("UI.Talk.Yog")) : PersonName(P); }

	FText OfficeName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		const FOfficeDef* O = W && P.IsSet() ? XWOffices::GetOffice(*W, P) : nullptr;
		return O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))) : FText::GetEmpty();
	}

	FString LineText(const FDialogueLine& L)
	{
		const FXWWorld* W = XWC3Court::World();
		const FDocument* Doc = W && L.Document != INDEX_NONE ? XWDocs::Find(*W, L.Document) : nullptr;
		return Doc ? XWDocs::RenderSaid(*W, *Doc) : FString();
	}

	FLinearColor StanceColor(ETalkStance S) { return S == ETalkStance::Support ? XWTheme::Gold : S == ETalkStance::Oppose ? XWTheme::Red : XWTheme::Dim; }
	FText StanceName(ETalkStance S) { return XWText::Get(*(FString(TEXT("UI.Talk.Stance.")) + GetTalkStanceId(S))); }

	void Issue(FXWCommand C, const TCHAR* Tag)
	{
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] %s: %s %s"), Tag, *R.Code, *R.Text);
	}

	void SelectPerson(FPersonHandle P)
	{
		UWorld* W = GWorld;
		if (AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr) { PC->SelectPerson(P); }
	}

	void CloseMenu() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->CloseMenu(); } }

	/** 人的右键菜单（规格 T13）；bLine = 是一句话（多脸色、引用、存进文件），Line 是第几句 */
	TSharedRef<SWidget> PersonMenu(FPersonHandle P, int32 LineIndex, bool bLine)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDialogue* D = Open();
		TArray<FMenuItem> Items;
		auto Add = [&Items](const TCHAR* Icon, const FText& InText, const FText& NoteText, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M;
			M.Icon = Icon; M.Text = InText; M.Note = NoteText; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
			Items.Add(M);
		};
		const bool bKingLine = bLine && D && D->Lines.IsValidIndex(LineIndex) && D->Lines[LineIndex].Speaker == D->Host;
		TSharedRef<SVerticalBox> Header = SNew(SVerticalBox);
		if (!bKingLine)
		{
			Header->AddSlot().AutoHeight()[Label(FText::FromString(PersonName(P).ToString() + TEXT(" · ") + OfficeName(P).ToString()), Sans(ESize::S), Cream)];
		}
		if (bLine && !bKingLine && D)   // 一排五个脸色（不露喜怒时灰）
		{
			const bool bPoker = D->bPokerFace;
			TSharedRef<SHorizontalBox> Faces = SNew(SHorizontalBox);
			for (const FName F : FaceIds)
			{
				Faces->AddSlot().AutoWidth().Padding(0.f, 6.f, 8.f, 2.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(6.f, 3.f)).IsEnabled(!bPoker)
					.OnClicked_Lambda([F, LineIndex]() { XWC3Talk::Act(TEXT("Face"), [F, LineIndex](FXWCommand& C) { C.Quote = LineIndex; C.Ids = { F }; }); CloseMenu(); return FReply::Handled(); })
					[Label(XWText::Get(*(TEXT("UI.Talk.Face.") + F.ToString())), Sans(ESize::S), bPoker ? OffText : GoldLight)]
				];
			}
			Header->AddSlot().AutoHeight()[Faces];
			if (bPoker) { Header->AddSlot().AutoHeight()[Label(XWText::Get(TEXT("UI.Talk.Menu.Poker")), Sans(ESize::ExtraSmall), Dim)]; }
		}
		if (bLine)
		{
			Add(TEXT("locate"), XWText::Get(TEXT("UI.Talk.Menu.Quote")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([LineIndex]() { QuoteLine() = LineIndex; }));
			if (!bKingLine) { Add(TEXT("locate"), XWText::Get(TEXT("UI.Talk.Menu.Save")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([LineIndex]() { XWC3Talk::Act(TEXT("Save"), [LineIndex](FXWCommand& C) { C.Quote = LineIndex; }); })); }
		}
		if (!bKingLine && W && D)
		{
			const FTalkSeat* Seat = D->FindSeat(P);
			const bool bMuted = Seat && Seat->bMuted;
			const float Cost = XWYogAbilities::GetCost(*W, EYogAbility::LookPerson);
			Add(TEXT("person"), XWText::Get(TEXT("UI.Talk.Menu.View")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }));
			FXWCommand Look; Look.Verb = ECommandVerb::YogLook; Look.Target = P; Look.Issuer = W->GetProtagonist(); Look.Source = ECommandSource::Player;
			const FCommandResult CanLook = XWYogAbilities::Check(*W, Look);   // 本年听过、神性不够：灰着写原因
			Add(TEXT("listen"), XWText::Get(TEXT("UI.Talk.Menu.Listen")), !CanLook.bOk ? FText::FromString(CanLook.Text) : Cost <= 0.f ? XWText::Get(TEXT("UI.Talk.Menu.Free")) : XWTheme::Fmt(TEXT("UI.Talk.Menu.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost))), true, CanLook.bOk, false,
				FSimpleDelegate::CreateLambda([P]() { FXWCommand C; C.Verb = ECommandVerb::YogLook; C.Target = P; Issue(C, TEXT("YogLook")); }));
			Add(TEXT("summon"), XWTheme::Fmt(TEXT("UI.Talk.Menu.SpeakTo"), TEXT("Who"), PersonName(P)), bMuted ? XWText::Get(TEXT("UI.Talk.Menu.Muted")) : FText::GetEmpty(), false, !bMuted, false, FSimpleDelegate::CreateLambda([P]() { Target() = P; }));
			Add(TEXT("presence"), XWText::Get(TEXT("UI.Talk.Menu.Mute")), FText::GetEmpty(), false, Seat && !bMuted, true, FSimpleDelegate::CreateLambda([P]() { XWC3Talk::Act(TEXT("Mute"), [P](FXWCommand& C) { C.Target = P; }); }));
			Add(TEXT("presence"), XWText::Get(TEXT("UI.Talk.Menu.Dismiss")), FText::GetEmpty(), false, Seat != nullptr, false, FSimpleDelegate::CreateLambda([P]() { XWC3Talk::Act(TEXT("Dismiss"), [P](FXWCommand& C) { C.Target = P; }); }));
			if ((D->Kind == FName(TEXT("Summons")) || D->Kind == FName(TEXT("Space"))) && XWErrands::FindActiveOf(*W, P) != nullptr)   // 召见多一项：收回他的差事（他在办差事才列）
			{
				Add(TEXT("locate"), XWText::Get(TEXT("UI.Talk.Menu.Amend")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([P]() { XWC3Talk::Act(TEXT("Amend"), [P](FXWCommand& C) { C.Target = P; }); }));
			}
		}
		return ContextMenu(Header, Items, 270.f);
	}

	/** 一句话：左键头像 = 对他发言；右键 = 菜单；接得住拖来的文件（出示） */
	class SLineRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLineRow) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(FPersonHandle, Speaker)
			SLATE_ARGUMENT(bool, bPerson)   // 是人（不是一句话）
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Index = A._Index; Speaker = A._Speaker; bPerson = A._bPerson; ChildSlot[A._Content.Widget]; }
		virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
		{
			const FDialogue* D = Open();
			if (!D) { return FReply::Unhandled(); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton)
			{
				if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(PersonMenu(Speaker, Index, !bPerson), E.GetScreenSpacePosition()); }
				return FReply::Handled();
			}
			if (E.GetEffectingButton() == EKeys::LeftMouseButton && Speaker.IsSet() && Speaker != D->Host && D->IsHere(Speaker)) { Target() = Speaker; return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnDrop(const FGeometry& Geo, const FDragDropEvent& E) override
		{
			const TSharedPtr<XWC3Talk::FTalkFileDragOp> Op = E.GetOperationAs<XWC3Talk::FTalkFileDragOp>();
			if (!Op.IsValid() || bPerson || Index == INDEX_NONE) { return FReply::Unhandled(); }
			const int32 Doc = Op->Document, Q = Index;
			XWC3Talk::Act(TEXT("Show"), [Doc, Q](FXWCommand& C) { C.Quote = Q; C.Doc = Doc; });   // 出示：规则判
			return FReply::Handled();
		}
	private:
		int32 Index = INDEX_NONE;
		FPersonHandle Speaker;
		bool bPerson = false;
	};

	/** 文件小签：能拖（出示） */
	class SFileChip : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFileChip) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(int32, Document)
			SLATE_ARGUMENT(FText, Label)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Document = A._Document; Lbl = A._Label; ChildSlot[A._Content.Widget]; }
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			return E.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton) : FReply::Unhandled();
		}
		virtual FReply OnDragDetected(const FGeometry& Geo, const FPointerEvent& E) override { return FReply::Handled().BeginDragDrop(XWC3Talk::FTalkFileDragOp::New(Document, Lbl)); }
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::GrabHand); }
	private:
		int32 Document = INDEX_NONE;
		FText Lbl;
	};

	/** 发言的一句（规格 T3 ~ T5） */
	TSharedRef<SWidget> MakeLine(const FDialogue& D, int32 I)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDialogueLine& L = D.Lines[I];
		const FString Said = LineText(L);
		const bool bHost = L.Speaker == D.Host;
		const bool bSystem = L.Act == FName(TEXT("Hush")) || (bHost && L.Act != FName(TEXT("King"))) || !L.Speaker.IsSet();
		if (bSystem)   // 系统消息：居中一行小字
		{
			return SNew(SLineRow).Index(I).Speaker(L.Speaker)
				[SNew(SBox).HAlign(HAlign_Center).Padding(FMargin(0.f, 6.f))[Label(FText::FromString(Said), Sans(ESize::S), Dim, true, 560.f)]];
		}
		TSharedRef<SVerticalBox> Bubble = SNew(SVerticalBox);
		if (L.Quote != INDEX_NONE && D.Lines.IsValidIndex(L.Quote))   // 引文条
		{
			const FDialogueLine& Q = D.Lines[L.Quote];
			FString QT = LineText(Q);
			if (QT.Len() > 24) { QT = QT.Left(24) + TEXT("…"); }
			Bubble->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.25f)).Padding(FMargin(8.f, 4.f))
				[Label(XWTheme::Fmt(TEXT("Common.LabelValue"), TEXT("Label"), SpeakerName(D, Q.Speaker), TEXT("Value"), FText::FromString(QT)), Sans(ESize::S), Dim)]
			];
		}
		Bubble->AddSlot().AutoHeight()[Label(FText::FromString(Said), Sans(ESize::ExtraLarge), bHost ? GodText : Cream, true, 520.f)];
		if (!L.Proposal.IsNone())
		{
			Bubble->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Talk.ProposalTag"), TEXT("Act"), XWText::Get(*(TEXT("CaseActions.") + L.Proposal.ToString() + TEXT(".Name")))), Sans(ESize::S, true), Gold)];
		}
		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
		if (bHost)
		{
			Col->AddSlot().AutoHeight().HAlign(HAlign_Right)[Label(XWText::Get(TEXT("UI.Talk.Yog")), Sans(ESize::S), GodLight)];
		}
		else
		{
			Col->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Label(PersonName(L.Speaker), Kai(ESize::L, true), Gold)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(OfficeName(L.Speaker), Sans(ESize::ExtraSmall), Dim)]
			];
		}
		Col->AddSlot().AutoHeight().HAlign(bHost ? HAlign_Right : HAlign_Left).Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(14.f, 10.f))
			.BorderBackgroundColor(bHost ? FLinearColor::FromSRGBColor(FColor(0x2e, 0x22, 0x4a)) : FLinearColor::FromSRGBColor(FColor(0x25, 0x1e, 0x29)))
			[Bubble]
		];
		if (!L.Face.IsNone())   // 吾神摆的脸色，全场看得见
		{
			Col->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(XWText::Get(*(TEXT("UI.Talk.Face.") + L.Face.ToString())), Sans(ESize::S, true), GoldLight)];
		}
		if (!bHost && W && XWYogAbilities::IsRevealed(*W, L.Speaker))   // 看过他的心声
		{
			const FDocument* Doc = L.Document != INDEX_NONE ? XWDocs::Find(*W, L.Document) : nullptr;
			const FString Inner = Doc ? XWDocs::RenderInner(*W, *Doc) : FString();
			if (!Inner.IsEmpty()) { Col->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Talk.Inner"), TEXT("Text"), FText::FromString(Inner)), XWTheme::VoiceFont(XWTheme::ESize::M), Voice, true, 520.f)]; }
		}
		TSharedRef<SWidget> Avatar = SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))]
				+ SOverlay::Slot()[XWC3Portrait::InRing(L.Speaker, 46.f, 12.f)]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -4.f, -4.f, 0.f))
				[SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(StanceColor(L.Stance)))]]
			];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bHost) { Row->AddSlot().FillWidth(1.f)[SNullWidget::NullWidget]; Row->AddSlot().AutoWidth()[Col]; }
		else { Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 12.f, 0.f)[Avatar]; Row->AddSlot().AutoWidth()[Col]; }
		return SNew(SLineRow).Index(I).Speaker(L.Speaker)[SNew(SBox).Padding(FMargin(0.f, 6.f))[Row]];
	}

	/** 裁决菜单（规格 T12）：这份能用的处理方式，一种一行，不能用的灰着写原因 */
	void ShowDecideMenu(const FVector2D& At)
	{
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDialogue* D = Open();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (!W || !D || !Host.IsValid()) { return; }
		TArray<FMenuItem> Items;
		for (const FCaseActionDef& Def : XWCases::GetActions())
		{
			if (Def.Id == FName(TEXT("Act.ApproveAll"))) { continue; }
			FMenuItem M;
			M.Icon = TEXT("locate");
			M.Text = XWText::Get(*(TEXT("CaseActions.") + Def.Id.ToString() + TEXT(".Name")));
			FString Why;
			const bool bEdict = Def.Via == FName(TEXT("Edict"));
			const FName Act = Def.Id;
			const int32 Thread = D->Case;
			if (bEdict)   // 修改后批准、调查核实：开谕令单简版
			{
				FText EWhy;
				const bool bAmend = Act == FName(TEXT("Act.Amend"));
				M.bEnabled = Thread != INDEX_NONE && (bAmend ? XWC3Edict::CanAmend(Thread, &EWhy) : true);
				if (Thread == INDEX_NONE) { EWhy = XWText::Get(TEXT("UI.Talk.NeedTopic")); }
				M.Note = EWhy;
				M.OnClicked = FSimpleDelegate::CreateLambda([Act, Thread, bAmend]()
				{
					if (bAmend) { XWC3Edict::OpenAmend(Thread, XWC3Edict::EReason::Council); return; }
					FXWCommand Brief; Brief.Slot = Thread; Brief.Case = Thread;
					XWC3Edict::OpenBrief(TEXT("InspectCase"), Brief, XWC3Edict::EReason::Council, Thread);
				});
				Items.Add(M);
				continue;
			}
			M.bEnabled = XWCases::CanHandle(*W, XWC3Court::YogCiv(), D->Case, Def.Id, &Why);
			M.Note = FText::FromString(Why);
			M.OnClicked = FSimpleDelegate::CreateLambda([Act]() { XWC3Talk::Act(TEXT("Decide"), [Act](FXWCommand& C) { C.Ids = { Act }; }); });
			Items.Add(M);
		}
		Host->ShowMenu(ContextMenu(Label(XWText::Get(TEXT("UI.Talk.Decide")), XWTheme::Sans(XWTheme::ESize::S), XWTheme::Cream), Items, 280.f), At);
	}

	/** 传人上殿：本国有圣职、不在场的人 */
	/** 能传进来的人：本国有圣职、不是主持、还不在场；OutWhy 是一个都没有时的原因（神官都在场 / 尚无神官） */
	void InviteCandidates(const FXWWorld& W, const FDialogue& D, TArray<FPersonHandle>& Out, FText& OutWhy)
	{
		Out.Reset();
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		bool bAnyOfficial = false;
		W.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization != Civ || H == D.Host || !XWOffices::GetOffice(W, H)) { return; }
			bAnyOfficial = true;
			if (!D.IsHere(H)) { Out.Add(H); }
		});
		OutWhy = Out.Num() > 0 ? FText::GetEmpty() : XWText::Get(bAnyOfficial ? TEXT("UI.Talk.InviteAllHere") : TEXT("UI.Talk.InviteNoOfficials"));
	}

	void ShowInviteMenu(const FVector2D& At)
	{
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FDialogue* D = Open();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (!W || !D || !Host.IsValid()) { return; }
		TArray<FPersonHandle> Cands;
		FText NoneWhy;
		InviteCandidates(*W, *D, Cands, NoneWhy);
		TArray<FMenuItem> Items;
		if (Cands.Num() == 0)   // 一个都没有：写原因，不弹只有标题的空框
		{
			FMenuItem M;
			M.Icon = TEXT("person");
			M.Text = NoneWhy;
			M.bEnabled = false;
			Items.Add(M);
		}
		for (int32 I = 0; I < Cands.Num() && I < 12; ++I)
		{
			const FPersonHandle H = Cands[I];
			FMenuItem M;
			M.Icon = TEXT("person");
			M.Text = FText::FromString(XWFamily::GetDisplayName(*W, H));
			M.Note = OfficeName(H);
			M.OnClicked = FSimpleDelegate::CreateLambda([H]() { XWC3Talk::Act(TEXT("Invite"), [H](FXWCommand& C) { C.Target = H; }); });
			Items.Add(M);
		}
		Host->ShowMenu(ContextMenu(Label(XWText::Get(TEXT("UI.Talk.Invite")), XWTheme::Sans(XWTheme::ESize::S), XWTheme::Cream), Items, 260.f), At);
	}

	/** 群聊窗：场、句数、放出几句、在场、文件、公告、不露喜怒、输入区的选择变了重画 */
	class STalkWindow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STalkWindow) : _Height(760.f) {}
			SLATE_ARGUMENT(float, Height)
			SLATE_EVENT(FSimpleDelegate, OnEnded)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			Height = A._Height;
			OnEnded = A._OnEnded;
			ChildSlot[SAssignNew(Body, SBox).WidthOverride(1180.f).HeightOverride(Height)];
			Rebuild();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			const FDialogue* D = Open();
			if (D && RevealDialogue() != D->Id) { RevealDialogue() = D->Id; Revealed() = D->Lines.Num(); QuoteLine() = INDEX_NONE; Target() = FPersonHandle(); }
			if (D && !Paused() && Revealed() < D->Lines.Num() && Now >= NextReveal()) { ++Revealed(); NextReveal() = Now + 0.9; }   // 一句一句放（T6）
			// 议题那卷在别处结了（「修改后批准」走谕令单下达，不经裁决）：这一场收掉，回到选祈愿 / 下一议题，不停在已办完的议题上
			if (D && D->Case != INDEX_NONE && XWC3Court::World())
			{
				const FDocCase* Cs = XWDocs::FindCase(*XWC3Court::World(), D->Case);
				if (Cs && !Cs->IsOpen()) { XWC3Talk::Act(TEXT("Next"), [](FXWCommand&) {}); }
			}
			if (Key() != Shown) { Rebuild(); }
			if (ScrollFrames > 0 && LinesBox.IsValid()) { LinesBox->ScrollToEnd(); --ScrollFrames; }
		}
	private:
		TSharedPtr<SBox> Body;
		TSharedPtr<SScrollBox> LinesBox;
		int32 ScrollFrames = 0;
		float Height = 760.f;
		FSimpleDelegate OnEnded;
		FString Shown;

		static FString Key()
		{
			const FDialogue* D = Open();
			if (!D) { return TEXT("-"); }
			FString K = FString::Printf(TEXT("%d|%d|%d|%d|%d|%d|%s|%d|%d|%s|%d|%d"), D->Id, D->Lines.Num(), Revealed(), D->Seats.Num(), D->Files.Num(), D->bPokerFace ? 1 : 0, *D->Notice,
				QuoteLine(), Target().IsSet() ? Target().Index : -1, *Intent().ToString(), Paused() ? 1 : 0, D->Case);
			K += FString::Printf(TEXT("|w%d"), D->Waiting.IsSet() ? D->Waiting.Index : -1);   // 等大模型的那个人变了：重画「正在输入」
			for (const FTalkSeat& S : D->Seats) { K += FString::Printf(TEXT("|%d%d"), static_cast<int32>(S.Stance), S.bMuted ? 1 : 0); }
			for (const FDialogueLine& L : D->Lines) { K += L.Face.ToString(); }
			for (const FTalkFile& F : D->Files) { K += FString::FromInt(static_cast<int32>(F.Trust)); }
			return K;
		}

		// 群头（T2）：场名、第几议题、案名、暂停与不露喜怒
		static TSharedRef<SHorizontalBox> TalkHead(const FXWWorld* W, const FDialogue* D, bool bCouncil, bool bSummons, const FDocCase* Case)
		{
			using namespace XWTheme;
			using namespace XWC3;
			int32 Topic = 0;
			for (const FDialogue& X : W->Dialogues.List) { if (X.Kind == D->Kind && X.Turn == D->Turn && X.Id <= D->Id) { ++Topic; } }
			FSlateFontInfo HF = Kai(ESize::Heading3, true);
			HF.LetterSpacing = 190;
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(*(TEXT("UI.Talk.Kind.") + D->Kind.ToString())), HF, Cream)]
					+ SVerticalBox::Slot().AutoHeight()[Label(bCouncil ? XWTheme::Fmt(TEXT("UI.Talk.SubTopic"), TEXT("N"), XWText::Int(D->Seats.Num()), TEXT("T"), XWText::Int(Topic)) : XWTheme::Fmt(TEXT("UI.Talk.Sub"), TEXT("N"), XWText::Int(D->Seats.Num())), Sans(ESize::S), Dim)]
				];
			if (Case)
			{
				Head->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(RedDark).Padding(FMargin(12.f, 4.f))
					[Label(XWC3Court::TopicName(*Case), Kai(ESize::L, true), GoldLight)]
				];
			}
			Head->AddSlot().FillWidth(1.f)[SNullWidget::NullWidget];
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[SNew(SButtonC3).Kind(EButton::Paper).Width(90.f).Text(XWText::Get(Paused() ? TEXT("UI.Talk.Resume") : TEXT("UI.Talk.Pause"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Paused() = !Paused(); }))];
			if (!bSummons)
			{
				const bool bPoker = D->bPokerFace;
				Head->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SButtonC3).Kind(bPoker ? EButton::PaperLine : EButton::Paper).Width(120.f).Text(XWText::Get(TEXT("UI.Talk.Poker"))).OnClicked(FSimpleDelegate::CreateLambda([bPoker]() { XWC3Talk::Act(TEXT("PokerFace"), [bPoker](FXWCommand& C) { C.bFlag = !bPoker; }); }))];
			}
			return Head;
		}

		// 输入区（T7）：引用与对象、五种说法、附言、发言
		static TSharedRef<SWidget> TalkInput(const FDialogue* D)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TSharedRef<SHorizontalBox> Chips = SNew(SHorizontalBox);
			if (D->Lines.IsValidIndex(QuoteLine()))
			{
				FString QT = LineText(D->Lines[QuoteLine()]);
				if (QT.Len() > 18) { QT = QT.Left(18) + TEXT("…"); }
				Chips->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { QuoteLine() = INDEX_NONE; return FReply::Handled(); })
					[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel2).Padding(FMargin(10.f, 4.f))[Label(FText::FromString(XWTheme::Fmt(TEXT("UI.Talk.QuoteLine"), TEXT("Who"), SpeakerName(*D, D->Lines[QuoteLine()].Speaker), TEXT("Text"), FText::FromString(QT)).ToString() + TEXT("  ") + TEXT("\u00D7")), Sans(ESize::S), Cream)]]
				];
			}
			if (Target().IsSet())
			{
				Chips->AddSlot().AutoWidth()
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { Target() = FPersonHandle(); return FReply::Handled(); })
					[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel2).Padding(FMargin(10.f, 4.f))[Label(FText::FromString(XWTheme::Fmt(TEXT("UI.Talk.Target"), TEXT("Who"), PersonName(Target())).ToString() + TEXT("  ×")), Sans(ESize::S), GoldLight)]]
				];
			}
			TSharedRef<SHorizontalBox> Intents = SNew(SHorizontalBox);
			for (const FName It : IntentIds)
			{
				if (It == FName(TEXT("ExploitCrush")) && (!Target().IsSet() || !XWC3Court::World() || !XWDialogue::FindCrushOf(*XWC3Court::World(), Target()).IsSet())) { continue; }   // 利用痴情：只对正在暗恋某人的人
				const bool bOn = Intent() == It;
				const FText ItName = XWText::Get(*(TEXT("UI.Talk.Intent.") + It.ToString()));
				const float Extra = 22.f * FMath::Max(0, ItName.ToString().Len() - 2);   // 两字的钮 76 / 100 宽，多一个字加 22（「利用痴情」原来被截成「利用痴」）
				Intents->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[SNew(SButtonC3).Kind(bOn ? EButton::God : EButton::Paper).Width((bOn ? 100.f : 76.f) + Extra).Text(ItName).OnClicked(FSimpleDelegate::CreateLambda([It]() { Intent() = It; }))];
			}
			FText SendWhy;
			if (!Target().IsSet()) { SendWhy = XWText::Get(TEXT("UI.Talk.NeedTarget")); }
			else if (Intent().IsNone()) { SendWhy = XWText::Get(TEXT("UI.Talk.NeedIntent")); }
			const int32 DialogueId = D->Id;
			TSharedRef<SWidget> Input = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Chips]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Intents]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SEditableTextBox).Font(Sans(ESize::L)).HintText(XWText::Get(TEXT("UI.Talk.NoteHint"))).Text(FText::FromString(Note()))
						.OnTextChanged_Lambda([](const FText& T) { Note() = T.ToString(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.Talk.Send"))).bEnabled(SendWhy.IsEmpty()).Why(SendWhy)
						.OnClicked(FSimpleDelegate::CreateLambda([DialogueId]()
						{
							FXWCommand C;
							C.Verb = ECommandVerb::Speak;
							C.Slot = DialogueId;
							C.Target = Target();
							C.Id = Intent();
							C.Reason = Note();
							C.Quote = QuoteLine();
							C.bFlag = XWLLM::IsEnabled() && XWLLM::IsAvailable();   // 开着大模型且有密钥时等它演（规则给档、模型在上下一档内写 said / inner）；关着、没密钥、超时都照规则那一档的模板句
							Issue(C, TEXT("Speak"));
							Note().Reset(); QuoteLine() = INDEX_NONE;
						}))
					]
				];
			return Input;
		}

		// 侧栏（T8 ~ T11）：在场、传人上殿、公告、文件、征询与裁决、结束
		TSharedRef<SVerticalBox> TalkSide(const FXWWorld* W, const FDialogue* D, bool bCouncil, bool bSummons) const
		{
			using namespace XWTheme;
			using namespace XWC3;
			TSharedRef<SVerticalBox> Side = SNew(SVerticalBox);
			TSharedRef<SVerticalBox> Top = SNew(SVerticalBox);   // 在场、传人、公告、文件：在场多时这一截滚动，下面的钮固定在框内
			Top->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Label(XWText::Get(TEXT("UI.Talk.Seats")), Kai(ESize::L, true), Gold)];
			for (const FTalkSeat& S : D->Seats)
			{
				const FPersonHandle P = S.Person;
				Top->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SLineRow).Index(INDEX_NONE).Speaker(P).bPerson(true)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
						[SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(StanceColor(S.Stance)))]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(PersonName(P), Sans(ESize::M, true), S.bMuted ? OffText : (Target() == P ? GoldLight : Cream), true, 190.f)]   // 名字长时折行，立场词不被截
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(S.bMuted ? XWText::Get(TEXT("UI.Talk.Menu.Muted")) : StanceName(S.Stance), Sans(ESize::ExtraSmall), Dim)]
					]
				];
			}
			const FTalkKindDef* KindDef = XWDialogue::FindKind(D->Kind);
			const int32 Left = KindDef ? FMath::Max(0, KindDef->Seats - D->Seats.Num()) : 0;
			TArray<FPersonHandle> Cands;
			FText NoneWhy;
			InviteCandidates(*W, *D, Cands, NoneWhy);
			const bool bCanInvite = Left > 0 && Cands.Num() > 0;   // 座满了或没人可传：灰着，下面写原因
			Top->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, bCanInvite || Left <= 0 ? 12.f : 0.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(0.f, 2.f)).IsEnabled(bCanInvite)
				.OnClicked_Lambda([]() { ShowInviteMenu(FSlateApplication::Get().GetCursorPos()); return FReply::Handled(); })
				[Label(bSummons ? XWTheme::Fmt(TEXT("UI.Talk.InviteLeft"), TEXT("N"), XWText::Int(Left)) : FText::FromString(TEXT("+ ") + XWText::Get(TEXT("UI.Talk.Invite")).ToString()), Sans(ESize::M), bCanInvite ? XWTheme::Text : OffText)]
			];
			if (Left > 0 && Cands.Num() == 0) { Top->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Label(NoneWhy, Sans(ESize::ExtraSmall), Dim)]; }
			if (bCouncil)   // 公告（T9）：回车定下
			{
				Top->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Label(XWText::Get(TEXT("UI.Talk.Notice")), Kai(ESize::L, true), Gold)];
				Top->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
				[
					SNew(SEditableTextBox).Font(Sans(ESize::S)).Text(FText::FromString(D->Notice)).HintText(XWText::Get(TEXT("UI.Talk.NoticeEmpty")))
					.OnTextCommitted_Lambda([](const FText& T, ETextCommit::Type How) { if (How == ETextCommit::OnEnter && !T.IsEmpty()) { const FString S = T.ToString(); XWC3Talk::Act(TEXT("Notice"), [S](FXWCommand& C) { C.Reason = S; }); } })
				];
			}
			Top->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Label(XWTheme::Fmt(TEXT("UI.Talk.Files"), TEXT("N"), XWText::Int(D->Files.Num())), Kai(ESize::L, true), Gold)];
			for (const FTalkFile& F : D->Files)
			{
				const FDocument* Doc = XWDocs::Find(*W, F.Document);
				const FString KindKey = TEXT("UI.Talk.DocKind.") + (Doc ? Doc->Kind.ToString() : FString(TEXT("Other")));
				const FText KindText = XWText::Has(*KindKey) ? XWText::Get(*KindKey) : XWText::Get(TEXT("UI.Talk.DocKind.Other"));
				const FText ChipText = FText::FromString(KindText.ToString() + TEXT(" · ") + XWText::Get(*(FString(TEXT("UI.Talk.Trust.")) + GetTalkTrustId(F.Trust))).ToString());
				Top->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SFileChip).Document(F.Document).Label(ChipText)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0xe6, 0xd2, 0xa4))).Padding(FMargin(10.f, 5.f))
						[Label(ChipText, Sans(ESize::S), F.Trust == ETalkTrust::False ? RedDeep : WoodDark)]
					]
				];
			}
			Top->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Talk.FilesHint")), Sans(ESize::ExtraSmall), Dim)];
			Side->AddSlot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Top]];
			FName DecideWhy;
			const bool bCanDecide = XWDialogue::CanDecide(*W, *D, &DecideWhy);
			const FTalkKindDef* DecideKind = XWDialogue::FindKind(D->Kind);
			const bool bNeedInst = DecideWhy == FName(TEXT("Command.TalkNeedsInstitution")) && DecideKind;   // 写出要立哪个机构
			const FText DecideNote = bCanDecide ? FText::GetEmpty() : D->Case == INDEX_NONE ? XWText::Get(TEXT("UI.Talk.NeedTopic"))
				: bNeedInst ? XWTheme::Fmt(TEXT("UI.Edict.NeedInst"), TEXT("Inst"), XWText::Get(*(TEXT("Institutions.") + DecideKind->Decide.ToString() + TEXT(".Name"))))
				: XWText::Get(*DecideWhy.ToString());
			Side->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, D->Case != INDEX_NONE ? 8.f : 26.f)
			[SNew(SButtonC3).Kind(EButton::Second).Width(250.f).Text(XWText::Get(TEXT("UI.Talk.AskAll"))).bEnabled(D->Case != INDEX_NONE).Why(XWText::Get(TEXT("UI.Talk.NeedTopic"))).OnClicked(FSimpleDelegate::CreateLambda([]() { XWC3Talk::Act(TEXT("AskAll"), [](FXWCommand&) {}); }))];
			Side->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, bCanDecide ? 8.f : 26.f)   // 灰着时钮下那行原因叠在钮下方、不占行高：多留 18，不压下一颗钮
			[SNew(SButtonC3).Kind(EButton::Main).Width(250.f).Text(XWText::Get(TEXT("UI.Talk.Decide"))).bEnabled(bCanDecide).Why(DecideNote).OnClicked(FSimpleDelegate::CreateLambda([]() { ShowDecideMenu(FSlateApplication::Get().GetCursorPos()); }))];
			const FSimpleDelegate Ended = OnEnded;
			auto EndTalk = [Ended]() { XWC3Talk::Act(TEXT("Next"), [](FXWCommand&) {}); Ended.ExecuteIfBound(); };   // 没裁决的那份算搁置
			if (bCouncil)
			{
				Side->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[SNew(SButtonC3).Kind(EButton::Second).Width(250.f).Text(XWText::Get(TEXT("UI.Talk.NextTopic"))).OnClicked(FSimpleDelegate::CreateLambda([]() { XWC3Talk::Act(TEXT("Next"), [](FXWCommand&) {}); }))];
			}
			Side->AddSlot().AutoHeight()
			[
				WithTip(SNew(SButtonC3).Kind(EButton::Second).Width(250.f).Text(XWText::Get(bCouncil ? TEXT("UI.Talk.EndCouncil") : bSummons ? TEXT("UI.Talk.EndSummons") : TEXT("UI.Talk.EndSmall"))).OnClicked(FSimpleDelegate::CreateLambda(EndTalk)),
					[](int32) { FTipContent T; T.Title = XWText::Get(TEXT("UI.Talk.ShelvedHint")); return T; })
			];
			return Side;
		}

		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			Shown = Key();
			const FXWWorld* W = XWC3Court::World();
			const FDialogue* D = Open();
			if (!W || !D) { Body->SetContent(SNullWidget::NullWidget); return; }
			const bool bCouncil = D->Kind == FName(TEXT("Council"));
			const bool bSummons = D->Kind == FName(TEXT("Summons")) || D->Kind == FName(TEXT("Space"));
			const FDocCase* Case = D->Case != INDEX_NONE ? XWDocs::FindCase(*W, D->Case) : nullptr;

			// 群头（T2）
			TSharedRef<SHorizontalBox> Head = TalkHead(W, D, bCouncil, bSummons, Case);

			// 发言（T3 ~ T6）
			TSharedRef<SScrollBox> Lines = SNew(SScrollBox);
			const int32 N = FMath::Min(Revealed(), D->Lines.Num());
			for (int32 I = 0; I < N; ++I) { Lines->AddSlot()[MakeLine(*D, I)]; }
			if (N < D->Lines.Num())
			{
				Lines->AddSlot().HAlign(HAlign_Left).Padding(FMargin(58.f, 6.f))[Label(XWTheme::Fmt(TEXT("UI.Talk.Coming"), TEXT("Who"), PersonName(D->Lines[N].Speaker)), Sans(ESize::S), Dim)];
			}
			else if (D->Waiting.IsSet())   // 大模型在答：那个人后面「正在输入……」（全局逻辑「等大模型」）
			{
				Lines->AddSlot().HAlign(HAlign_Left).Padding(FMargin(58.f, 6.f))[Label(XWTheme::Fmt(TEXT("UI.Talk.Typing"), TEXT("Who"), PersonName(D->Waiting)), Sans(ESize::S), Dim)];
			}
			Lines->ScrollToEnd();
			LinesBox = Lines;
			ScrollFrames = 3;   // 新的一句折行后才量得出高：重建后几帧都再滚到底，最新一句不被输入区挡住

			// 输入区（T7）
			TSharedRef<SWidget> Input = TalkInput(D);

			// 侧栏（T8 ~ T11）
			TSharedRef<SVerticalBox> Side = TalkSide(W, D, bCouncil, bSummons);

			Body->SetContent(
				SNew(SPanelC3).Kind(EPanel::Big).bDash(true).Padding(FMargin(26.f, 24.f, 22.f, 18.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 22.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Head]
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]]
						+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 8.f)[Lines]
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Input]
					]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(270.f)[Side]]
				]);
		}
	};
}

namespace XWC3Talk
{
	TSharedRef<SWidget> MakeWindow(float Height, FSimpleDelegate OnEnded)
	{
		return SNew(XWC3TalkImpl::STalkWindow).Height(Height).OnEnded(OnEnded);
	}

	int32 OpenDialogue()
	{
		const FDialogue* D = XWC3TalkImpl::Open();
		return D ? D->Id : INDEX_NONE;
	}

	int32 CurrentThread()
	{
		const FDialogue* D = XWC3TalkImpl::Open();
		return D ? D->Case : INDEX_NONE;
	}

	FReply OnKey(const FKeyEvent& E)
	{
		if (E.GetKey() == EKeys::SpaceBar && XWC3TalkImpl::Open()) { XWC3TalkImpl::Paused() = !XWC3TalkImpl::Paused(); return FReply::Handled(); }
		return FReply::Unhandled();
	}

	bool Act(FName Action, TFunctionRef<void(FXWCommand&)> Fill)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::Talk;
		C.Id = Action;
		C.Slot = OpenDialogue();
		Fill(C);
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] Talk %s: %s %s"), *Action.ToString(), *R.Code, *R.Text);
		return R.bOk;
	}

	TSharedRef<FTalkFileDragOp> FTalkFileDragOp::New(int32 InDocument, const FText& InLabel)
	{
		TSharedRef<FTalkFileDragOp> Op = MakeShared<FTalkFileDragOp>();
		Op->Document = InDocument;
		Op->Label = InLabel;
		Op->Construct();
		return Op;
	}

	TSharedPtr<SWidget> FTalkFileDragOp::GetDefaultDecorator() const
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0xe6, 0xd2, 0xa4))).Padding(FMargin(10.f, 5.f))
			[XWC3::Label(Label, XWTheme::Sans(XWTheme::ESize::S), XWTheme::WoodDark)];
	}

	void DevMenuOnLine(int32 Line)
	{
		const FDialogue* D = XWC3TalkImpl::Open();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (!D || !H.IsValid() || !D->Lines.IsValidIndex(Line)) { return; }
		XWC3TalkImpl::Revealed() = D->Lines.Num();
		H->ShowMenuAtDesign(XWC3TalkImpl::PersonMenu(D->Lines[Line].Speaker, Line, true), FVector2D(820.0, 380.0));
	}
}
