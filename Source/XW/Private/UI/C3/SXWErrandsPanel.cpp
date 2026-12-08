// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWErrandsPanel.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWPetitionPaper.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3ReadPanel.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Hex/HexGrid.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Holdings.h"
#include "World/Institutions.h"
#include "World/Network.h"
#include "World/TileTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"
#include "Game/XWGameLog.h"

namespace XWC3ErrandsImpl
{
	using namespace XWTheme;
	using namespace XWC3;
	using namespace XWC3Read;

	int32& Sel() { static int32 V = INDEX_NONE; return V; }
	void Refresh();

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText Int(int32 N) { return XWText::Int(N); }

	enum class EGroup : uint8 { Decree, Duty, Done, None };

	/** 差事种类 → 机构年度职责里的那件事（按种类与下令的人推断） */
	FName DutyOfKind(FName Kind)
	{
		static const TMap<FName, FName> M = {
			{ TEXT("Preach"), TEXT("Duty.Preach") }, { TEXT("Explore"), TEXT("Duty.Explore") }, { TEXT("Garrison"), TEXT("Duty.Garrison") },
			{ TEXT("Inspect"), TEXT("Duty.Inspect") }, { TEXT("InspectCase"), TEXT("Duty.Trials") }, { TEXT("Watch"), TEXT("Duty.Watch") } };
		const FName* D = M.Find(Kind);
		return D ? *D : NAME_None;
	}

	/** 那件事现在由哪个立着的机构办（没有返回空） */
	FName InstitutionOfDuty(const FXWWorld& W, FCivilizationHandle Civ, FName Duty)
	{
		for (const FInstitutionDef& D : XWInstitutions::GetAll())
		{
			if (!XWInstitutions::IsFounded(W, Civ, D.Id)) { continue; }
			TArray<FName> Ds;
			XWInstitutions::GetDuties(D.Id, Ds);
			if (Ds.Contains(Duty)) { return D.Id; }
		}
		return NAME_None;
	}

	bool IsMine(const FXWWorld& W, FCivilizationHandle Civ, const FErrand& E)
	{
		const FErrandKindDef* K = XWErrands::FindKind(E.Kind);
		if (!K || K->bOngoing) { return false; }
		if (E.Issuer == FNetNode::Of(W.GetRulerOf(Civ))) { return true; }
		const FPerson* L = W.GetEntities().FindPerson(E.Leader);
		return L && L->Civilization == Civ;
	}

	EGroup GroupOf(const FXWWorld& W, FCivilizationHandle Civ, const FErrand& E)
	{
		if (!IsMine(W, Civ, E)) { return EGroup::None; }
		if (E.Status != EErrandStatus::Active)
		{
			const int32 Now = YearOf(W, W.GetCurrentTurn());
			return YearOf(W, E.EndTurn) > Now - 5 ? EGroup::Done : EGroup::None;
		}
		if (E.Issuer == FNetNode::Of(W.GetRulerOf(Civ))) { return EGroup::Decree; }
		if (!DutyOfKind(E.Kind).IsNone()) { return EGroup::Duty; }
		return EGroup::None;   // 推断不了的不列
	}

	FText KindName(FName Kind)
	{
		const FErrandKindDef* K = XWErrands::FindKind(Kind);
		return K && !K->DisplayName.IsEmpty() ? FText::FromString(K->DisplayName) : FText::FromName(Kind);
	}

	FText TargetName(const FXWWorld& W, const FErrand& E)
	{
		if (E.Target.Kind != ENetNodeKind::None) { return FText::FromString(XWNetwork::GetNodeName(W, E.Target)); }
		if (E.TargetTile == INDEX_NONE) { return FText::GetEmpty(); }
		// 目标是一格：写「首都 方位 N 格的地形」（同地块小卡的八方），没有首都才退成「一处地块」
		const FCity* Cap = W.GetCities().Find(W.GetCities().GetCapitalOf(XWC3Court::YogCiv()));
		if (!Cap || !W.GetGrid().IsValidIndex(Cap->CenterTile) || !W.GetGrid().IsValidIndex(E.TargetTile)) { return T(TEXT("UI.Errands.TargetTileName")); }
		const FHexOffset A = W.GetGrid().ToOffset(Cap->CenterTile), B = W.GetGrid().ToOffset(E.TargetTile);
		const int32 Dx = B.Col - A.Col, Dy = B.Row - A.Row;
		const TCHAR* DirKey = TEXT("UI.Tile.Dir.Here");
		if (Dx != 0 || Dy != 0)
		{
			const float Ang = FMath::RadiansToDegrees(FMath::Atan2(-static_cast<float>(Dy), static_cast<float>(Dx)));   // 行往下增：北是 −Row
			const int32 Oct = ((FMath::RoundToInt(Ang / 45.f) % 8) + 8) % 8;
			static const TCHAR* Keys[] = { TEXT("UI.Tile.Dir.E"), TEXT("UI.Tile.Dir.NE"), TEXT("UI.Tile.Dir.N"), TEXT("UI.Tile.Dir.NW"), TEXT("UI.Tile.Dir.W"), TEXT("UI.Tile.Dir.SW"), TEXT("UI.Tile.Dir.S"), TEXT("UI.Tile.Dir.SE") };
			DirKey = Keys[Oct];
		}
		return XWTheme::Fmt(TEXT("UI.Errands.TargetTilePlace"), TEXT("City"), FText::FromString(Cap->Name), TEXT("Dir"), T(DirKey),
			TEXT("N"), XWText::Int(W.GetGrid().GetDistance(Cap->CenterTile, E.TargetTile)), TEXT("Terrain"), FText::FromString(GetTerrainName(W.GetMap().GetTile(E.TargetTile).Terrain)));
	}

	FText Title(const FXWWorld& W, const FErrand& E)
	{
		const FText Tg = TargetName(W, E);
		return Tg.IsEmpty() ? KindName(E.Kind) : XWTheme::Fmt(TEXT("UI.Errands.KindTarget"), TEXT("Kind"), KindName(E.Kind), TEXT("Target"), Tg);
	}

	FText MethodName(const FErrand& E)
	{
		if (E.PlanMethod.IsNone()) { return FText::GetEmpty(); }
		const FString Key = TEXT("ErrandPlans.") + E.Kind.ToString() + TEXT(".") + E.PlanMethod.ToString() + TEXT(".Name");
		return XWText::Has(*Key) ? XWText::Get(*Key) : FText::GetEmpty();
	}

	FText StatusName(EErrandStatus S)
	{
		return T(S == EErrandStatus::Succeeded ? TEXT("UI.Errands.Status.Succeeded") : S == EErrandStatus::Failed ? TEXT("UI.Errands.Status.Failed") : TEXT("UI.Errands.Status.Abandoned"));
	}

	FText GradeName(EErrandGrade G) { return XWText::Get(*(FString(TEXT("Enum.EErrandGrade.")) + GetErrandGradeId(G))); }

	bool IsSecret(const FErrand& E) { const FErrandKindDef* K = XWErrands::FindKind(E.Kind); return K && K->bSecret; }

	TSharedRef<SWidget> Small(const FText& Txt, const FLinearColor& Col = Dim) { return Label(Txt, Sans(ESize::S), Col, true, 760.f); }

	TSharedRef<SWidget> Fold(const FText& Title, const FText& Sum, bool bRed, bool bOpen, const TSharedRef<SWidget>& Content)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SOverlay)
				// 摘要紧跟块名、放不下就折行（「近 5 年已完成」的数字串长），悬停出整句
				+ SOverlay::Slot()[SNew(SFold).Title(Title).bSummaryLeft(true).bOpen(bOpen)
					.Summary(WithTip(SNew(STextBlock).Text(Sum).Font(Sans(ESize::S, bRed)).ColorAndOpacity(FSlateColor(bRed ? Bad : Dim)).AutoWrapText(true),
						[Title, Sum](int32) { FTipContent C; C.Title = Title; C.Rows.Add(Label(Sum, Sans(ESize::M), XWTheme::Text, true, 260.f)); return C; }))
					[Content]]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(-4.f, -4.f, 0.f, 0.f))[Dot(bRed)]
			];
	}

	// --- 右键菜单 ------------------------------------------------------------

	/** 这件差事列不列血脉牵引：差事结了、权能没了（亚当不在囚）、这件牵引不动的不列 */
	bool ShowPull(const FXWWorld& W, const FErrand& E)
	{
		return E.Status == EErrandStatus::Active && XWYogAbilities::IsUnlocked(W, EYogAbility::BloodPull) && XWErrands::CanNudge(W, E.Id);
	}

	/** 血脉牵引能不能按、为什么不能（15 第四节）；列不列先看 ShowPull */
	bool CanPull(const FXWWorld& W, const FErrand& E, FText& OutWhy)
	{
		if (const int32 Left = XWYogAbilities::GetCooldownLeft(W, EYogAbility::BloodPull); Left > 0) { OutWhy = XWTheme::Fmt(TEXT("UI.Errands.PullCooldown"), TEXT("N"), Int(Left)); return false; }
		const float Cost = XWYogAbilities::GetCost(W, EYogAbility::BloodPull);
		if (XWHoldings::Get(W, XWYogAbilities::PurseOf(W, W.GetProtagonist()), EYieldType::Divinity) < Cost) { OutWhy = T(TEXT("UI.Errands.PullNoDivinity")); return false; }
		return true;
	}

	void ShowOrigin(int32 Id)
	{
		const FXWWorld* W = XWC3Court::World();
		const FErrand* E = W ? XWErrands::Find(*W, Id) : nullptr;
		if (E && E->Case != INDEX_NONE && XWDocs::FindCase(*W, E->Case)) { XWC3Petition::Show(E->Case); }
	}

	TSharedRef<SWidget> ErrandMenu(int32 Id)
	{
		const FXWWorld* W = XWC3Court::World();
		const FErrand* E = W ? XWErrands::Find(*W, Id) : nullptr;
		TArray<FMenuItem> Items;
		if (!W || !E) { return ContextMenu(SNullWidget::NullWidget, Items); }
		auto Add = [&Items](const TCHAR* Icon, const FText& InText, const FText& Note, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M; M.Icon = Icon; M.Text = InText; M.Note = Note; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
			Items.Add(M);
		};
		Add(TEXT("person"), T(TEXT("UI.Errands.Menu.View")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([Id]() { Sel() = Id; Refresh(); }));
		FText Why;
		const bool bPull = CanPull(*W, *E, Why);
		const float Cost = XWYogAbilities::GetCost(*W, EYogAbility::BloodPull);
		const FText Note = bPull ? XWTheme::Fmt(TEXT("UI.Errands.PullCost"), TEXT("N"), Int(FMath::RoundToInt(Cost))) : Why;
		if (ShowPull(*W, *E))
		{
			Add(TEXT("presence"), T(TEXT("UI.Errands.Menu.Pull")), Note, true, bPull, true, FSimpleDelegate::CreateLambda([Id]()
			{
				FXWCommand C; C.Verb = ECommandVerb::YogFate; C.Slot = Id;
				const FCommandResult R = XWC3Court::Issue(C);
				UE_LOG(LogXW, Log, TEXT("[XW.UI] YogFate %d: %s"), Id, *R.Code);
				Refresh();
			}));
		}
		const FPersonHandle Leader = E->Leader;
		if (Leader.IsSet()) { Add(TEXT("person"), T(TEXT("UI.Errands.Menu.Leader")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([Leader]() { SelectPerson(Leader); })); }
		const FNetNode Tg = E->Target;
		const int32 Tile = E->TargetTile;
		const bool bLinkable = Tg.AsPerson().IsSet() || Tg.AsCity().IsSet();
		Add(bLinkable ? TEXT("person") : TEXT("locate"), T(bLinkable ? TEXT("UI.Errands.Menu.Target") : TEXT("UI.Read.Menu.Locate")), FText::GetEmpty(), false, bLinkable || Tile != INDEX_NONE, false,
			FSimpleDelegate::CreateLambda([Tg, Tile]()
			{
				if (Tg.AsPerson().IsSet()) { SelectPerson(Tg.AsPerson()); return; }
				if (Tg.AsCity().IsSet()) { SelectCity(Tg.AsCity()); return; }
				XWC3Court::FocusTile(Tile);
			}));
		if (E->Case != INDEX_NONE) { Add(TEXT("person"), T(TEXT("UI.Errands.Menu.Origin")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([Id]() { ShowOrigin(Id); })); }   // 不出自祈愿的不列
		FText Head = Title(*W, *E);
		if (E->Status == EErrandStatus::Active) { Head = XWTheme::Fmt(TEXT("UI.Errands.MenuHead"), TEXT("Title"), Head, TEXT("Year"), Int(YearOf(*W, E->Deadline))); }
		return ContextMenu(Label(Head, Sans(ESize::S), Cream, true, 230.f), Items);
	}

	// --- 左栏 ----------------------------------------------------------------

	/** 圆章：进度条做外圈的简化版（暗中的紫、败露的红；进样式板第二页以后照样张出贴图） */
	TSharedRef<SWidget> Medal(const FErrand& E)
	{
		const FLinearColor Col = E.Exposures > 0 ? Red : IsSecret(E) ? God : Gold;
		const float Frac = E.Status == EErrandStatus::Active ? FMath::Clamp(E.Progress / 100.f, 0.f, 1.f) : 1.f;
		return SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring"))).ColorAndOpacity(FSlateColor(Col))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(FText::FromString(FString::Printf(TEXT("%d"), FMath::RoundToInt(Frac * 100.f))), Sans(ESize::ExtraSmall, true), Cream)]
			];
	}

	class SErrandRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SErrandRow) : _Id(INDEX_NONE) {}
			SLATE_ARGUMENT(int32, Id)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs)
		{
			Id = InArgs._Id;
			const FXWWorld* W = XWC3Court::World();
			const FErrand* E = W ? XWErrands::Find(*W, Id) : nullptr;
			if (!E) { ChildSlot[SNullWidget::NullWidget]; return; }
			const bool bActive = E->Status == EErrandStatus::Active;
			TSharedRef<SHorizontalBox> Tags = SNew(SHorizontalBox);
			auto AddTag = [&Tags](const FText& Txt, const FLinearColor& Col) { Tags->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Label(Txt, Sans(ESize::ExtraSmall, true), Col)]; };
			if (IsSecret(*E)) { AddTag(T(TEXT("UI.Errands.Secret")), GodLight); }
			if (bActive && XWErrands::IsNudged(*W, Id)) { AddTag(T(TEXT("UI.Errands.Nudged")), GodLight); }
			if (!bActive)
			{
				AddTag(StatusName(E->Status), E->Status == EErrandStatus::Succeeded ? Good : Bad);
				if (E->Status == EErrandStatus::Succeeded) { AddTag(GradeName(E->Grade), Gold); }
			}
			if (E->Exposures > 0) { AddTag(XWTheme::Fmt(TEXT("UI.Errands.Exposed"), TEXT("N"), Int(E->Exposures)), Bad); }
			FText Who;
			const FText Method = MethodName(*E);
			const FText Leader = PersonName(*W, E->Leader);
			if (E->Members.Num() > 0) { Who = XWTheme::Fmt(TEXT("UI.Errands.LeaderMember"), TEXT("Who"), Leader, TEXT("Member"), PersonName(*W, E->Members[0])); }
			else if (!Method.IsEmpty()) { Who = XWTheme::Fmt(TEXT("UI.Errands.LeaderMethod"), TEXT("Who"), Leader, TEXT("Method"), Method); }
			else { Who = XWTheme::Fmt(TEXT("UI.Errands.Leader"), TEXT("Who"), Leader); }
			const FText When = bActive ? XWTheme::Fmt(TEXT("UI.Errands.Deadline"), TEXT("N"), Int(YearOf(*W, E->Deadline))) : XWTheme::Fmt(TEXT("UI.Errands.EndedYear"), TEXT("N"), Int(YearOf(*W, E->EndTurn)));
			const bool bSel = Sel() == Id;
			ChildSlot
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bSel ? RedTab : FLinearColor(0.f, 0.f, 0.f, 0.f)).Padding(FMargin(8.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Medal(*E)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[Label(Title(*W, *E), Sans(ESize::M, true), bSel ? GoldLight : Cream)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Tags]
						]
						+ SVerticalBox::Slot().AutoHeight()[Label(Who, Sans(ESize::S), Dim)]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(When, Sans(ESize::S), Dim)]
				]
			];
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton) { Sel() = Id; Refresh(); return FReply::Handled(); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton)
			{
				if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(ErrandMenu(Id), E.GetScreenSpacePosition()); }
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	private:
		int32 Id = INDEX_NONE;
	};

	/** 次序（U7）：曾败露 > 今年到期 > 其余，同档期限近的在前 */
	void SortActive(const FXWWorld& W, TArray<const FErrand*>& List)
	{
		const int32 Year = YearOf(W, W.GetCurrentTurn());
		auto Rank = [&W, Year](const FErrand* E) { return E->Exposures > 0 ? 0 : YearOf(W, E->Deadline) <= Year ? 1 : 2; };
		List.StableSort([&Rank](const FErrand& A, const FErrand& B) { const int32 RA = Rank(&A), RB = Rank(&B); return RA != RB ? RA < RB : A.Deadline < B.Deadline; });
	}

	TSharedRef<SWidget> LeftColumn(const FXWWorld& W, FCivilizationHandle Civ)
	{
		TArray<const FErrand*> Decree, Duty, Done;
		for (const FErrand& E : W.Errands.List)
		{
			switch (GroupOf(W, Civ, E))
			{
			case EGroup::Decree: Decree.Add(&E); break;
			case EGroup::Duty: Duty.Add(&E); break;
			case EGroup::Done: Done.Add(&E); break;
			default: break;
			}
		}
		SortActive(W, Decree);
		SortActive(W, Duty);
		const int32 Year = YearOf(W, W.GetCurrentTurn());
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

		// E2 敕令差事
		{
			int32 Exposed = 0, Due = 0;
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (const FErrand* E : Decree) { Exposed += E->Exposures > 0; Due += YearOf(W, E->Deadline) <= Year; B->AddSlot().AutoHeight()[SNew(SErrandRow).Id(E->Id)]; }
			if (Decree.Num() == 0) { B->AddSlot().AutoHeight()[Small(T(TEXT("UI.Errands.NoneActive")))]; }
			TArray<FString> Parts;
			if (Exposed > 0) { Parts.Add(XWTheme::Fmt(TEXT("UI.Errands.SumExposed"), TEXT("N"), Int(Exposed)).ToString()); }
			if (Due > 0) { Parts.Add(XWTheme::Fmt(TEXT("UI.Errands.SumDue"), TEXT("N"), Int(Due)).ToString()); }
			Parts.Add(XWTheme::Fmt(TEXT("UI.Errands.SumTotal"), TEXT("N"), Int(Decree.Num())).ToString());
			Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.GroupDecree")), FText::FromString(FString::Join(Parts, TEXT(" · "))), Exposed > 0, true, B)];
		}
		// E3 机构年度职责（承办换成办事的机构名）
		{
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			TArray<FString> Insts;
			for (const FErrand* E : Duty)
			{
				const FName Inst = InstitutionOfDuty(W, Civ, DutyOfKind(E->Kind));
				const FInstitutionDef* D = XWInstitutions::Find(Inst);
				const FText IName = D && !D->DisplayName.IsEmpty() ? FText::FromString(D->DisplayName) : T(TEXT("UI.Errands.Assignee"));
				Insts.AddUnique(IName.ToString());
				TSharedRef<SWidget> Link = Inst.IsNone() ? Label(IName, Sans(ESize::S), Dim) : StaticCastSharedRef<SWidget>(SNew(SLink).Text(IName).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateLambda([Inst]() { XWC3Regime::Open(0, Inst); })));
				B->AddSlot().AutoHeight()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(SErrandRow).Id(E->Id)]
					+ SVerticalBox::Slot().AutoHeight().Padding(60.f, 0.f, 0.f, 4.f)[Link]
				];
			}
			if (Duty.Num() == 0) { B->AddSlot().AutoHeight()[Small(T(TEXT("UI.Errands.NoneDuty")))]; }
			// 后面没有机构名时不写分隔点（「0 桩 ·」）
			const FText Sum = Duty.Num() == 0 || Insts.Num() == 0 ? XWTheme::Fmt(TEXT("UI.Errands.SumTotal"), TEXT("N"), Int(Duty.Num()))
				: Duty.Num() == 1 ? XWTheme::Fmt(TEXT("UI.Errands.DutyOne"), TEXT("Title"), Title(W, *Duty[0]), TEXT("Inst"), FText::FromString(Insts[0]))
				: XWTheme::Fmt(TEXT("UI.Errands.DutySum"), TEXT("N"), Int(Duty.Num()), TEXT("Insts"), FText::FromString(FString::Join(Insts, *XWText::Str(TEXT("Common.ListSep")))));
			Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.GroupDuty")), Sum, false, false, B)];
		}
		// E4 近 5 年已完成（按年再分，最近一年默认展开）
		{
			TMap<int32, TArray<const FErrand*>> ByYear;
			int32 Ok = 0, NBad = 0, Off = 0, Exp = 0;
			for (const FErrand* E : Done)
			{
				ByYear.FindOrAdd(YearOf(W, E->EndTurn)).Add(E);
				Ok += E->Status == EErrandStatus::Succeeded; NBad += E->Status == EErrandStatus::Failed; Off += E->Status == EErrandStatus::Abandoned; Exp += E->Exposures > 0;
			}
			TArray<int32> Years;
			ByYear.GetKeys(Years);
			Years.Sort([](int32 A, int32 B) { return A > B; });
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (int32 I = 0; I < Years.Num(); ++I)
			{
				const TArray<const FErrand*>& L = ByYear[Years[I]];
				int32 YOk = 0;
				TSharedRef<SVerticalBox> YB = SNew(SVerticalBox);
				for (const FErrand* E : L) { YOk += E->Status == EErrandStatus::Succeeded; YB->AddSlot().AutoHeight()[SNew(SErrandRow).Id(E->Id)]; }
				const FText YSum = YOk == L.Num() ? XWTheme::Fmt(TEXT("UI.Errands.YearAllOk"), TEXT("N"), Int(L.Num())) : XWTheme::Fmt(TEXT("UI.Errands.YearMixed"), TEXT("N"), Int(L.Num()), TEXT("Ok"), Int(YOk));
				const bool bOpenYear = I == 0 || (Sel() != INDEX_NONE && L.ContainsByPredicate([](const FErrand* E) { return E->Id == Sel(); }));
				B->AddSlot().AutoHeight().Padding(8.f, 0.f, 0.f, 0.f)[Fold(XWTheme::Fmt(TEXT("UI.Errands.YearN"), TEXT("N"), Int(Years[I])), YSum, false, bOpenYear, YB)];
			}
			if (Done.Num() == 0) { B->AddSlot().AutoHeight()[Small(T(TEXT("UI.Errands.NoneDone")))]; }
			const FText Sum = XWTheme::Fmt(TEXT("UI.Errands.DoneSum"), TEXT("N"), Int(Done.Num()), TEXT("Ok"), Int(Ok), TEXT("Bad"), Int(NBad), TEXT("Off"), Int(Off), TEXT("Exp"), Int(Exp));
			const bool bSelDone = Sel() != INDEX_NONE && Done.ContainsByPredicate([](const FErrand* E) { return E->Id == Sel(); });
			Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.GroupDone")), Sum, false, bSelDone, B)];
		}
		return SNew(SScrollBox) + SScrollBox::Slot()[Box];
	}

	// --- 右栏 ----------------------------------------------------------------

	/** 分段条：启程 · 第一段 · 第二段 · 第三段 · 交付，现在这段亮 */
	TSharedRef<SWidget> Segments(int32 Current)
	{
		const TCHAR* Keys[] = { TEXT("UI.Errands.Seg0"), TEXT("UI.Errands.Seg1"), TEXT("UI.Errands.Seg2"), TEXT("UI.Errands.Seg3"), TEXT("UI.Errands.Seg4") };
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 I = 0; I < 5; ++I)
		{
			const FLinearColor Col = I < Current ? RedDark : I == Current ? Red : Line2;
			Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(110.f).HeightOverride(6.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)[Label(T(Keys[I]), Sans(ESize::ExtraSmall, I == Current), I == Current ? Cream : Dim)]
			];
		}
		return Row;
	}

	TSharedRef<SWidget> TermTip(const FText& Word, const TCHAR* TipKey)
	{
		const FText TipLine = T(TipKey);
		return SNew(STerm).Text(Word).Tip([Word, TipLine](int32) { FTipContent C; C.Title = Word; C.Rows.Add(Label(TipLine, Sans(ESize::M), XWTheme::Text, true, 280.f)); return C; });
	}

	TSharedRef<SWidget> StaffBlock(const FXWWorld& W, const FErrand& E, bool bOpen)
	{
		TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
		FText Going;
		if (const FPersonJob* J = W.Errands.Walks.Find(E.Leader))
		{
			if (J->TargetCity.IsSet()) { Going = XWTheme::Fmt(TEXT("UI.Errands.GoingCity"), TEXT("City"), CityName(W, J->TargetCity)); }
			else if (J->TargetTile != INDEX_NONE) { Going = T(TEXT("UI.Errands.GoingTile")); }
		}
		TSharedRef<SWidget> Leader = PersonLink(E.Leader, Sans(ESize::M));
		if (!Going.IsEmpty()) { Leader = WithTip(Leader, Tip(PersonName(W, E.Leader), { Going })); }
		B->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Errands.LeaderWord")), Dim), Leader }, { 100.f, 0.f })];
		if (E.Members.Num() > 0)
		{
			TSharedRef<SHorizontalBox> M = SNew(SHorizontalBox);
			for (FPersonHandle P : E.Members) { M->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[PersonLink(P, Sans(ESize::M))]; }
			B->AddSlot().AutoHeight()[TableRow({ TermTip(T(TEXT("UI.Errands.MemberWord")), TEXT("UI.Errands.MemberWhat")), M }, { 100.f, 0.f })];
		}
		const FText Method = MethodName(E);
		if (!Method.IsEmpty())
		{
			TArray<FText> Tried;
			for (FName M : E.PlanTried)
			{
				const FString Key = TEXT("ErrandPlans.") + E.Kind.ToString() + TEXT(".") + M.ToString() + TEXT(".Name");
				if (XWText::Has(*Key)) { Tried.Add(XWTheme::Fmt(TEXT("UI.Errands.TriedLine"), TEXT("Method"), XWText::Get(*Key))); }
			}
			TSharedRef<SWidget> MW = Tried.Num() > 0 ? WithTip(Plain(Method, XWTheme::Text), Tip(Method, Tried)) : Plain(Method, XWTheme::Text);
			B->AddSlot().AutoHeight()[TableRow({ TermTip(T(TEXT("UI.Errands.MethodWord")), TEXT("UI.Errands.MethodWhat")), MW }, { 100.f, 0.f })];
		}
		if (IsSecret(E)) { B->AddSlot().AutoHeight()[TableRow({ TermTip(T(TEXT("UI.Errands.Secret")), TEXT("UI.Errands.SecretWhat")), Plain(T(TEXT("UI.Errands.SecretLine")), GodLight) }, { 100.f, 0.f })]; }
		const FText Sum = E.Exposures > 0 ? XWTheme::Fmt(TEXT("UI.Errands.Exposed"), TEXT("N"), Int(E.Exposures)) : T(TEXT("UI.Errands.NotExposed"));
		return Fold(T(TEXT("UI.Errands.BlockStaff")), Sum, E.Exposures > 0 && E.Status == EErrandStatus::Active, bOpen, B);
	}

	TSharedRef<SWidget> OriginBlock(const FXWWorld& W, const FErrand& E, bool bOpen)
	{
		TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
		const XWCourtDay::FCalendar Cal = XWCourtDay::GetCalendarOfTurn(W, E.StartTurn);
		FText Sum;
		const FDocCase* Case = E.Case != INDEX_NONE ? XWDocs::FindCase(W, E.Case) : nullptr;
		if (Case)
		{
			Sum = XWC3Court::ShortName(*Case);
			B->AddSlot().AutoHeight()[Label(XWC3Court::WhoAsks(*Case), Sans(ESize::M), XWTheme::Text, true, 700.f)];
			B->AddSlot().AutoHeight()[Small(XWTheme::Fmt(TEXT("UI.Errands.ApprovedAt"), TEXT("N"), Int(Cal.CourtNo)))];
			const int32 Thread = E.Case;
			B->AddSlot().AutoHeight().HAlign(HAlign_Right)[SNew(SLink).Text(T(TEXT("UI.Errands.OpenCase"))).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateLambda([Thread]() { XWC3Petition::Show(Thread); }))];
		}
		else if (E.Issuer == FNetNode::Of(W.GetRulerOf(XWC3Court::YogCiv())))
		{
			Sum = XWTheme::Fmt(TEXT("UI.Errands.FromCourt"), TEXT("N"), Int(Cal.CourtNo), TEXT("Kind"), KindName(E.Kind));
			B->AddSlot().AutoHeight()[Small(XWTheme::Fmt(TEXT("UI.Errands.SinceYear"), TEXT("N"), Int(Cal.Year)), XWTheme::Text)];   // 摘要已写出处，展开写哪一年交办，不重复同一句
		}
		else
		{
			Sum = XWTheme::Fmt(TEXT("UI.Errands.FromWho"), TEXT("Who"), FText::FromString(XWNetwork::GetNodeName(W, E.Issuer)));
			B->AddSlot().AutoHeight()[Small(XWTheme::Fmt(TEXT("UI.Errands.SinceYear"), TEXT("N"), Int(Cal.Year)), XWTheme::Text)];   // 摘要已写出处，展开写哪一年交办，不重复同一句
		}
		return Fold(T(TEXT("UI.Errands.BlockOrigin")), Sum, false, bOpen, B);
	}

	/** E12 已结的差事的结果块（成败、评等、结束年、败露、拨款、赏赐） */
	void AddResultBlock(const FXWWorld& W, const FErrand* E, const TSharedRef<SVerticalBox>& Box)
	{
		TSharedRef<SVerticalBox> R = SNew(SVerticalBox);
		TArray<FString> Parts = { StatusName(E->Status).ToString() };
		R->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Errands.ResultWord")), Dim), Plain(StatusName(E->Status), E->Status == EErrandStatus::Succeeded ? Good : Bad, true) }, { 100.f, 0.f })];
		if (E->Status == EErrandStatus::Succeeded)
		{
			Parts.Add(GradeName(E->Grade).ToString());
			R->AddSlot().AutoHeight()[TableRow({ TermTip(T(TEXT("UI.Errands.GradeWord")), TEXT("UI.Errands.GradeWhat")), Plain(GradeName(E->Grade), Gold, true) }, { 100.f, 0.f })];
		}
		R->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Errands.EndWord")), Dim), Plain(XWTheme::Fmt(TEXT("UI.Errands.EndedYear"), TEXT("N"), Int(YearOf(W, E->EndTurn))), XWTheme::Text) }, { 100.f, 0.f })];
		R->AddSlot().AutoHeight()[TableRow({ TermTip(T(TEXT("UI.Errands.ExposedWord")), TEXT("UI.Errands.ExposedWhat")), Plain(E->Exposures > 0 ? XWTheme::Fmt(TEXT("UI.Errands.Exposed"), TEXT("N"), Int(E->Exposures)) : T(TEXT("UI.Errands.NotExposed")), E->Exposures > 0 ? Bad : XWTheme::Text) }, { 100.f, 0.f })];
		if (E->GrantGold > 0.f) { R->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Errands.GrantWord")), Dim), Plain(XWTheme::Fmt(TEXT("UI.Errands.Grant"), TEXT("Gold"), Int(FMath::RoundToInt(E->GrantGold)), TEXT("Div"), Int(FMath::RoundToInt(E->GrantDivinity))), XWTheme::Text) }, { 100.f, 0.f })]; }
		R->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Errands.RewardWord")), Dim), Plain(E->Rewards.Num() > 0 ? XWTheme::Fmt(TEXT("UI.Errands.RewardCount"), TEXT("N"), Int(E->Rewards.Num())) : T(TEXT("UI.Read.None")), XWTheme::Text) }, { 100.f, 0.f })];
		Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.BlockResult")), FText::FromString(FString::Join(Parts, TEXT(" · "))), false, true, R)];
	}

	TSharedRef<SWidget> RightColumn(const FXWWorld& W, FCivilizationHandle Civ)
	{
		const FErrand* E = XWErrands::Find(W, Sel());
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		if (!E)   // 左栏一桩都没列（在办、职责、近年办完都空）时不叫人「从左侧选」
		{
			const bool bAny = W.Errands.List.ContainsByPredicate([&W, Civ](const FErrand& X) { return GroupOf(W, Civ, X) != EGroup::None; });
			Box->AddSlot().AutoHeight().Padding(0.f, 40.f)[Small(T(bAny ? TEXT("UI.Errands.PickOne") : TEXT("UI.Errands.Empty")))];
			return Box;
		}
		const bool bActive = E->Status == EErrandStatus::Active;

		// E5 抬头
		FText Cat = T(TEXT("UI.Errands.TargetTile"));
		if (E->Target.AsPerson().IsSet()) { Cat = T(TEXT("UI.Errands.TargetPerson")); }
		else if (E->Target.AsCity().IsSet()) { Cat = T(TEXT("UI.Errands.TargetCity")); }
		else if (E->Target.AsCivilization().IsSet()) { Cat = T(TEXT("UI.Errands.TargetCiv")); }
		const FText Tg = TargetName(W, *E);
		const FText When = bActive
			? XWTheme::Fmt(TEXT("UI.Errands.HeadActive"), TEXT("Start"), Int(YearOf(W, E->StartTurn)), TEXT("End"), Int(YearOf(W, E->Deadline)))
			: XWTheme::Fmt(TEXT("UI.Errands.HeadDone"), TEXT("Start"), Int(YearOf(W, E->StartTurn)), TEXT("End"), Int(YearOf(W, E->EndTurn)));
		const int32 Id = E->Id;
		Box->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Medal(*E)]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(KindName(E->Kind), Kai(ESize::Heading3, true), Cream)]
				+ SVerticalBox::Slot().AutoHeight()[Small(Tg.IsEmpty() ? When : FText::Format(FText::FromString(TEXT("{0} {1} · {2}")), Cat, Tg, When))]
			]
		];
		Box->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(10.f)];

		if (bActive)
		{
			// E6 进度
			const FErrandKindDef* K = XWErrands::FindKind(E->Kind);
			const bool bWalks = K && K->bWalks;
			FText Sum;
			if (bWalks) { Sum = T(TEXT("UI.Errands.ProgressWalk")); }
			else
			{
				const float Per = XWErrands::GetProgressPerTurn(W, *E);
				const int32 Turns = Per > 0.f ? FMath::CeilToInt((100.f - E->Progress) / Per) : 0;
				Sum = Per > 0.f ? XWTheme::Fmt(TEXT("UI.Errands.ProgressEta"), TEXT("N"), Int(YearOf(W, W.GetCurrentTurn() + Turns)), TEXT("Pct"), Int(FMath::RoundToInt(E->Progress))) : T(TEXT("UI.Errands.ProgressStalled"));   // 写已完成几成，不写「第 0 段」（段号从 0 数，玩家看不懂）
			}
			TSharedRef<SVerticalBox> P = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Segments(FMath::Clamp(E->Stage, 0, 4))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[Bar(E->Progress / 100.f, Gold, 560.f)];
			Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.BlockProgress")), Sum, false, true, P)];
			// E7 承办与做法
			Box->AddSlot().AutoHeight()[StaffBlock(W, *E, false)];
			// E8 线索（有才出现）
			if (E->Clues.Num() > 0)
			{
				TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
				for (FName Clue : E->Clues)
				{
					const FString Key = TEXT("ErrandClues.") + Clue.ToString() + TEXT(".Name");
					if (XWText::Has(*Key)) { C->AddSlot().AutoHeight()[Plain(XWText::Get(*Key), XWTheme::Text)]; }
				}
				Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.BlockClues")), XWTheme::Fmt(TEXT("UI.Errands.ClueSum"), TEXT("N"), Int(E->Clues.Num())), false, false, C)];
			}
			// E9 金额
			{
				TSharedRef<SVerticalBox> M = SNew(SVerticalBox);
				const bool bGrant = E->GrantGold > 0.f || E->GrantDivinity > 0.f;
				if (bGrant) { M->AddSlot().AutoHeight()[Plain(XWTheme::Fmt(TEXT("UI.Errands.Grant"), TEXT("Gold"), Int(FMath::RoundToInt(E->GrantGold)), TEXT("Div"), Int(FMath::RoundToInt(E->GrantDivinity))), XWTheme::Text)]; }
				const FPersonHandle Ben = E->Beneficiary.AsPerson();
				M->AddSlot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Plain(T(TEXT("UI.Errands.RewardTo")), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Ben.IsSet() ? PersonLink(Ben, Sans(ESize::M)) : Plain(T(TEXT("UI.Errands.Treasury")), XWTheme::Text)]
				];
				Box->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Errands.BlockMoney")), T(bGrant ? TEXT("UI.Errands.MoneyRefund") : TEXT("UI.Errands.MoneyNone")), false, false, M)];
			}
			// E10 出处
			Box->AddSlot().AutoHeight()[OriginBlock(W, *E, true)];
			// E11 底行
			Box->AddSlot().AutoHeight().Padding(0.f, 8.f)[Small(T(TEXT("UI.Errands.RecallHow")))];
		}
		else
		{
			// E12 结果
			AddResultBlock(W, E, Box);
			// E13
			Box->AddSlot().AutoHeight()[StaffBlock(W, *E, false)];
			Box->AddSlot().AutoHeight()[OriginBlock(W, *E, false)];
		}
		TSharedRef<SWidget> Scroll = SNew(SScrollBox) + SScrollBox::Slot()[Box];
		// 右键抬头 = 差事的菜单
		return SNew(SBox)[Scroll];
	}

	class SErrands : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SErrands) {}
		SLATE_END_ARGS()
		static TWeakPtr<SErrands>& Live() { static TWeakPtr<SErrands> V; return V; }
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Root, SBox)]; Rebuild(); }
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { XWC3Errands::Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		void Rebuild()
		{
			const FXWWorld* W = XWC3Court::World();
			const FCivilizationHandle Civ = XWC3Court::YogCiv();
			if (!W) { Root->SetContent(SNullWidget::NullWidget); return; }
			int32 Exposed = 0;
			for (const FErrand& E : W->Errands.List) { if (GroupOf(*W, Civ, E) != EGroup::None && E.Exposures > 0) { ++Exposed; } }
			const TArray<FKeyHint> KeyRow = {
				{ T(TEXT("UI.Errands.KeyLeft")), T(TEXT("UI.Errands.KeyLeftDo")) },
				{ T(TEXT("UI.Errands.KeyRight")), T(TEXT("UI.Errands.KeyRightDo")) },
				{ T(TEXT("UI.Errands.KeyHover")), T(TEXT("UI.Errands.KeyHoverDo")) },
				{ FText::FromString(TEXT("Esc")), T(TEXT("UI.Errands.KeyClose")) } };
			FReadPaneArgs Pane;   // 只读面板框统一用 ReadPane
			Pane.Title = T(TEXT("UI.Errands.Title"));
			Pane.Sub = T(TEXT("UI.Errands.Flavor"));
			Pane.Reads.Add(Cell(T(TEXT("UI.Errands.ExposedCell")), Int(Exposed), FText::GetEmpty()));
			Pane.OnClose = FSimpleDelegate::CreateStatic(&XWC3Errands::Close);
			Pane.Body = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(500.f)[LeftColumn(*W, Civ)]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(16.f)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[RightColumn(*W, Civ)];
			Pane.KeyRow = KeyRow;   // 键位行在框外左下（与集市、探索同一处）
			Root->SetContent(ReadPane(Pane));
		}
	private:
		TSharedPtr<SBox> Root;
	};

	void Refresh()
	{
		if (TSharedPtr<SErrands> S = SErrands::Live().Pin()) { S->Rebuild(); }
	}
}

namespace XWC3Errands
{
	using namespace XWC3ErrandsImpl;

	void Open(int32 Errand)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W || !Host.IsValid()) { return; }
		Sel() = Errand;
		if (Sel() == INDEX_NONE || !XWErrands::Find(*W, Sel()))   // 默认：敕令差事组排第一的那一桩
		{
			TArray<const FErrand*> Decree;
			for (const FErrand& E : W->Errands.List) { if (GroupOf(*W, XWC3Court::YogCiv(), E) == EGroup::Decree) { Decree.Add(&E); } }
			SortActive(*W, Decree);
			Sel() = Decree.Num() > 0 ? Decree[0]->Id : INDEX_NONE;
		}
		if (SErrands::Live().IsValid()) { Close(); }
		TSharedRef<SErrands> S = SNew(SErrands);
		SErrands::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Panel, S);
	}

	void Close()
	{
		if (SErrands::Live().IsValid())
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
		}
		SErrands::Live().Reset();
	}
}
