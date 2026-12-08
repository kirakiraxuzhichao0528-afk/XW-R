// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWExplorePanel.h"

#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWErrandsPanel.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWTileCard.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Fold.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Game/XWDemoPlayerController.h"
#include "Hex/HexGrid.h"
#include "Styling/CoreStyle.h"
#include "Vision/CivilizationKnowledge.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Adam.h"
#include "World/CourtDay.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/ExplorationContent.h"
#include "World/Family.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"
#include "World/TileTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"

namespace XWC3ExploreImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	enum class ESel : uint8 { Site, Leaf, Root };

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText I(int32 N) { return XWText::Int(N); }
	int32 TurnsPerYear() { return FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear); }
	int32 YearOf(const FXWWorld& W, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(W, Turn).Year; }
	TSharedRef<SWidget> Fill(const FLinearColor& C) { return SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(C)); }
	TSharedRef<SWidget> HLine() { return SNew(SBox).HeightOverride(1.f)[Fill(Line2)]; }
	FTipFactory TipOf(const FText& Title, const TArray<FText>& Lines)
	{
		return [Title, Lines](int32) { FTipContent C; C.Title = Title; for (const FText& L : Lines) { C.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 300.f)); } return C; };
	}
	void SelectPerson(FPersonHandle P)
	{
		XWC3Person::Open(P);   // 开人物面板（叠在这一页上面，看得见）
	}
	TSharedRef<SWidget> PersonLink(const FXWWorld& W, FPersonHandle P)
	{
		if (!W.GetEntities().FindPerson(P)) { return Label(T(TEXT("UI.Explore.Nobody")), Sans(ESize::M), Dim); }
		return SNew(SLink).Text(FText::FromString(XWFamily::GetDisplayName(W, P))).OnClicked(FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }));
	}
	FText CivName(const FXWWorld& W, FCivilizationHandle C) { const FCivilization* X = W.GetEntities().FindCivilization(C); return X ? FText::FromString(X->Name) : T(TEXT("UI.Explore.Nobody")); }

	/** 「地形 · 离最近的城的方向 N 格 · 归属」 */
	FText WhereLine(const FXWWorld& W, int32 Tile)
	{
		if (!W.GetGrid().IsValidIndex(Tile)) { return FText::GetEmpty(); }
		const FTile& Tl = W.GetMap().GetTile(Tile);
		FCityHandle Best;
		int32 BestD = MAX_int32;
		TArray<FCityHandle> All;
		W.GetCities().GetAllCities(All);
		for (FCityHandle H : All) { const FCity* C = W.GetCities().Find(H); if (C && W.GetGrid().IsValidIndex(C->CenterTile)) { const int32 D = W.GetGrid().GetDistance(C->CenterTile, Tile); if (D < BestD) { BestD = D; Best = H; } } }
		const FCity* Own = W.GetCities().Find(W.GetCities().GetTileOwner(Tile));
		const FText OwnText = !Own ? T(TEXT("UI.Explore.NoOwner")) : XWTheme::Fmt(TEXT("UI.Explore.LandOf"), TEXT("Civ"), CivName(W, Own->Civilization));
		const FCity* Near = W.GetCities().Find(Best);
		return Near ? XWTheme::Fmt(TEXT("UI.Explore.WhereLine"), TEXT("Terrain"), FText::FromString(GetTerrainName(Tl.Terrain)), TEXT("City"), FText::FromString(Near->Name), TEXT("N"), I(BestD), TEXT("Own"), OwnText)
			: FText::Format(FText::FromString(TEXT("{0} · {1}")), FText::FromString(GetTerrainName(Tl.Terrain)), OwnText);
	}

	/** 胜算一词（样张定的：约六成以上占优、四到六成势均力敌、四成以下劣势） */
	const TCHAR* OddsKey(float P) { return P >= 0.6f ? TEXT("UI.Explore.OddsGood") : P >= 0.4f ? TEXT("UI.Explore.OddsEven") : TEXT("UI.Explore.OddsBad"); }
	/** 把握一词（约七成以上把握大、四到七成一般、四成以下小） */
	const TCHAR* SureKey(float P) { return P >= 0.7f ? TEXT("UI.Explore.SureHigh") : P >= 0.4f ? TEXT("UI.Explore.SureMid") : TEXT("UI.Explore.SureLow"); }

	const FLandmarkDef* LandmarkOf(const FExploreSite& S) { return XWLandmarks::Find(S.Landmark); }
	bool IsFallen(const FExploreSite& S) { const FLandmarkDef* D = LandmarkOf(S); return D && D->Site == ELandmarkSite::Fallen; }

	/** 打这一处的差事是不是本国的 */
	bool IsOursFighting(const FXWWorld& W, const FExploreSite& S, FCivilizationHandle Civ)
	{
		const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(W, S.Errand) : nullptr;
		const FPerson* L = E ? W.GetEntities().FindPerson(E->Leader) : nullptr;
		return L && L->Civilization == Civ;
	}

	/** 一行摘要（X2） */
	FText SiteSummary(const FXWWorld& W, const FExploreSite& S, FCivilizationHandle Civ, bool& bDim)
	{
		bDim = S.bDone;
		const float Hp = XWExploration::GetGuardianHealth(W, S);
		if (S.bDone) { return S.DoneBy == Civ ? T(TEXT("UI.Explore.ClearedByUs")) : XWTheme::Fmt(TEXT("UI.Explore.TakenBy"), TEXT("Civ"), CivName(W, S.DoneBy)); }
		if (S.Errand != INDEX_NONE)
		{
			if (IsOursFighting(W, S, Civ))
			{
				const int32 Year = S.FightSince != INDEX_NONE ? (W.GetCurrentTurn() - S.FightSince) / TurnsPerYear() + 1 : 1;
				return XWTheme::Fmt(TEXT("UI.Explore.OursFighting"), TEXT("N"), I(Year), TEXT("Odds"), T(OddsKey(XWExploration::EstimateChance(W, S.Id, S.Team))));
			}
			const FCivilizationKnowledge* K = W.GetKnowledge(Civ);
			return T(K && K->IsVisible(S.Tile) ? TEXT("UI.Explore.OthersFightingSeen") : TEXT("UI.Explore.SomeoneFighting"));   // 不在视野只写「有人讨伐」
		}
		return T(Hp < 0.999f ? TEXT("UI.Explore.GuardHurtNobody") : TEXT("UI.Explore.GuardFresh"));
	}
	int32 SiteRank(const FXWWorld& W, const FExploreSite& S, FCivilizationHandle Civ)
	{
		if (S.bDone) { return 3; }
		if (IsOursFighting(W, S, Civ)) { return 0; }
		return S.Errand != INDEX_NONE || XWExploration::GetGuardianHealth(W, S) < 0.999f ? 1 : 2;
	}

	/** 菱形（强弱五档、难度四档用）：N 颗里亮 Lit 颗 */
	TSharedRef<SWidget> Diamonds(int32 Lit, int32 N, const FLinearColor& Col)
	{
		TSharedRef<SHorizontalBox> Hb = SNew(SHorizontalBox);
		for (int32 K = 0; K < N; ++K) { Hb->AddSlot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)[SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)[Fill(K < Lit ? Col : XWTheme::Slot)]]; }
		return Hb;
	}

	/** 右栏的一块：块名 + 结论，下面内容（不折叠） */
	TSharedRef<SWidget> Block(const FText& Title, const FText& Summary, const TSharedRef<SWidget>& Body, bool bAlarm = false)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(14.f, 8.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(110.f)[Label(Title, Kai(ESize::B, true), Gold)]]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10.f, 0.f)[Label(Summary, Sans(ESize::M), bAlarm ? Bad : Dim, true)]   // 折行按块的实际宽
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Body]
			];
	}

	/** 小标签（「树根」「外神的残骸」、神迹的类）：细框凹底 */
	TSharedRef<SWidget> TagPill(const FText& InTag)
	{
		if (InTag.IsEmpty()) { return SNullWidget::NullWidget; }
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Line2)).Padding(1.f)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(6.f, 0.f))[Label(InTag, Sans(ESize::ExtraSmall), GodText)]];
	}

	/** 红字提醒前的「!」小牌 */
	TSharedRef<SWidget> Bang()
	{
		return SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Red)).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f)
				[Label(FText::FromString(TEXT("!")), Sans(ESize::S, true), Cream)]];
	}

	TSharedRef<SWidget> SiteMenu(int32 SiteId);

	class SExplore : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SExplore) {}
		SLATE_END_ARGS()
		static TWeakPtr<SExplore>& Live() { static TWeakPtr<SExplore> V; return V; }
		ESel Sel = ESel::Site;
		int32 SelId = INDEX_NONE;   // 探索点 Id 或落叶的格

		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { Close(); return FReply::Handled(); })[Fill(Dark)]]
				+ SOverlay::Slot()[SAssignNew(Body, SBox)]   // 只读面板框统一用 ReadPane：缎带在框内左上、氛围句同一行、关闭收进页头行、键位在框外左下
			];
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
			Live().Reset();
		}
		void Select(ESel S, int32 Id) { Sel = S; SelId = Id; Rebuild(); }
		void Rebuild();
	private:
		TSharedPtr<SBox> Body;
		bool bGroupOpen[3] = { false, false, false };   // 左栏三组（神迹 · 落叶之地 · 树根与残骸）展开与否；选中项所在的组总展开（默认只展开当前组）
		bool bGuardOpen = false;                        // 守卫一行展开与否（样张：收着，展开看剪影、名字、菱形）
		TSharedRef<SWidget> Row(const FText& Name, const FText& InTag, const FText& Summary, const FText& State, bool bDim, bool bOn, ESel S, int32 Id, bool bMenu, const FString& Icon);
		TSharedRef<SWidget> SiteDetail(const FXWWorld& W, const FExploreSite& S);
		TSharedRef<SVerticalBox> WondersGroupBody(const FXWWorld& W, const TArray<const FExploreSite*>& Wonders, FCivilizationHandle Civ);
		TSharedRef<SVerticalBox> LeavesGroupBody(const FXWWorld& W, const TArray<const FLeafSite*>& Leaves);
		TSharedRef<SWidget> LeafDetail(const FXWWorld& W, const FLeafSite& L);
		TSharedRef<SWidget> RootDetail(const FXWWorld& W, const FExploreSite* S);
	};

	TSharedRef<SWidget> SExplore::Row(const FText& Name, const FText& InTag, const FText& Summary, const FText& State, bool bDim, bool bOn, ESel S, int32 Id, bool bMenu, const FString& Icon)
	{
		TWeakPtr<SExplore> Self = StaticCastSharedRef<SExplore>(AsShared());
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bOn ? RedTab : FLinearColor::Transparent)).Padding(FMargin(8.f, 5.f))
			.ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, bDim ? 0.55f : 1.f)).Cursor(EMouseCursor::Hand)
			.OnMouseButtonDown_Lambda([Self, S, Id, bMenu](const FGeometry&, const FPointerEvent& E)
			{
				if (E.GetEffectingButton() == EKeys::LeftMouseButton) { if (TSharedPtr<SExplore> X = Self.Pin()) { X->Select(S, Id); } return FReply::Handled(); }
				if (E.GetEffectingButton() == EKeys::RightMouseButton && bMenu) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(SiteMenu(Id), E.GetScreenSpacePosition()); } return FReply::Handled(); }
				return FReply::Unhandled();
			})
			[
				SNew(SBox).MinDesiredHeight(46.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[IconDisc(Icon, 36.f)]   // 条目圆图标（样张 31）
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Name, Kai(ESize::B, true), Cream)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[TagPill(InTag)]]
						+ SVerticalBox::Slot().AutoHeight()[Label(Summary, Sans(ESize::S), Dim, true)]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(State, Sans(ESize::S, true), Gold)]
				]
			];
	}

	/** X4 战况：本国在打，或在本国视野里有人在打时出一块（队伍、胜算、守卫伤势、第几年） */
	static void AddFightBlock(const FXWWorld& W, const FExploreSite& S, FCivilizationHandle Civ, TSharedRef<SVerticalBox> V)
	{
		const FCivilizationKnowledge* K = W.GetKnowledge(Civ);
		const bool bSeen = IsOursFighting(W, S, Civ) || (K && K->IsVisible(S.Tile));
		if (S.Errand != INDEX_NONE && bSeen)
		{
			const FErrand* E = XWErrands::Find(W, S.Errand);
			const float Odds = XWExploration::EstimateChance(W, S.Id, S.Team);
			const int32 Years = FMath::Max(1, FMath::CeilToInt(static_cast<float>(XWExploration::GetParams().FightTurnsMax) / TurnsPerYear()));
			const int32 Year = S.FightSince != INDEX_NONE ? (W.GetCurrentTurn() - S.FightSince) / TurnsPerYear() + 1 : 1;
			TSharedRef<SHorizontalBox> Team = SNew(SHorizontalBox);
			for (FPersonHandle P : S.Team)
			{
				const bool bLead = E && E->Leader == P;
				const FPerson* X = W.GetEntities().FindPerson(P);
				Team->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[XWC3Portrait::Make(P, bLead ? TEXT("pframebig") : TEXT("pframe"), Dim, 52.f)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[PersonLink(W, P)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(X && X->IsIncapacitated() ? T(TEXT("UI.Explore.Down")) : FText::GetEmpty(), Sans(ESize::ExtraSmall), Bad)]
				];
			}
			TSharedRef<SHorizontalBox> YearCells = SNew(SHorizontalBox);
			for (int32 Y = 1; Y <= Years; ++Y)
			{
				YearCells->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Y == Year ? RedTab : Y < Year ? RedDark : XWTheme::Slot)).Padding(FMargin(10.f, 3.f))
					[Label(XWTheme::Fmt(TEXT("UI.Explore.YearN"), TEXT("N"), I(Y)), Sans(ESize::S), Y == Year ? Gold : Dim)]];
			}
			const FText Sum = XWTheme::Fmt(TEXT("UI.Explore.FightSummary"), TEXT("N"), I(Year), TEXT("Last"), Year >= Years ? T(TEXT("UI.Explore.LastYear")) : FText::GetEmpty(), TEXT("Odds"), T(OddsKey(Odds)));
			TSharedRef<SVerticalBox> Fb = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Team]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)[CompareBar(XWTheme::Fmt(TEXT("UI.Explore.OurTeam"), TEXT("N"), I(S.Team.Num())), T(TEXT("UI.Explore.Guard")), Odds, T(OddsKey(Odds)),
					XWTheme::Fmt(TEXT("UI.Explore.OddsApprox"), TEXT("N"), I(FMath::RoundToInt(Odds * 10.f))), 420.f)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(90.f)[Label(T(TEXT("UI.Explore.GuardWound")), Sans(ESize::S), Dim)]] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(XWExploration::GetGuardianHealth(W, S), Red, 330.f)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[YearCells]
				+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.Deadline")), Sans(ESize::S), Dim, true, 640.f)];
			if (E)
			{
				const FErrandKindDef* Kd = XWErrands::FindKind(E->Kind);
				Fb->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Explore.Origin"), TEXT("Name"), FText::FromString(Kd ? Kd->DisplayName : E->Kind.ToString()), TEXT("N"), I(YearOf(W, E->StartTurn))), Sans(ESize::S), Dim)];
			}
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.BlockFight")), Sum, Fb, Year >= Years)];
		}
	}

	TSharedRef<SWidget> SExplore::SiteDetail(const FXWWorld& W, const FExploreSite& S)
	{
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		const FLandmarkDef* D = LandmarkOf(S);
		const FString ClassId = D ? GetLandmarkClassId(D->Class) : FString();
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		const FText ClassName = D ? FText::FromString(GetLandmarkClassName(D->Class)) : FText::GetEmpty();
		V->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(D ? D->DisplayName : XWExploration::Describe(W, S)), Kai(ESize::Heading3, true), Cream)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[SNew(STerm).Text(ClassName).Tip([ClassName, ClassId](int32) { FTipContent C; C.Title = ClassName; C.Rows.Add(Label(XWText::Get(*(TEXT("UI.Explore.ClassTip.") + ClassId)), Sans(ESize::M), XWTheme::Text, true, 280.f)); return C; })]
		];
		V->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[Label(WhereLine(W, S.Tile), Sans(ESize::M), Dim)];
		// X4 战况（本国在打，或在本国视野里有人在打）
		AddFightBlock(W, S, Civ, V);
		// X5 守卫
		{
			FText GName;
			if (S.Guardians.Num() > 0) { if (const FMonsterDef* M = XWMonsters::FindFor(W, S.Guardians[0])) { GName = FText::FromString(M->Name); } }
			if (GName.IsEmpty())
			{
				const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(S.Template);
				const FMonsterDef* M = Tpl && Tpl->Guardians.Num() > 0 ? XWMonsters::Find(Tpl->Guardians[0]) : nullptr;
				GName = M ? FText::FromString(M->Name) : T(TEXT("UI.Explore.Guard"));
			}
			const int32 Tier = FMath::Clamp(S.Difficulty, 1, 5);
			const FText Word = XWText::Get(*FString::Printf(TEXT("UI.Explore.Strength.%d"), Tier));
			const bool bHurt = XWExploration::GetGuardianHealth(W, S) < 0.999f;
			TSharedRef<SWidget> Gb = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[SNew(SBox).WidthOverride(96.f).HeightOverride(96.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Slot))[SNullWidget::NullWidget]]]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(GName, Kai(ESize::Heading3, true), Cream)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Diamonds(Tier, 5, Red)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(Word, Sans(ESize::M, true), Bad)]]
					+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.Danger")), Kai(ESize::M), Dim, true)]
				];
			// 守卫一行可折叠，强弱一词作结论（凶猛、致命用红）；展开看剪影、名字、五档菱形（样张 31）
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SConclusionFold).Title(T(TEXT("UI.Explore.BlockGuard"))).Icon(TEXT("deco/w-fight")).Conclusion(Word).bDanger(Tier >= 4)
				.Summary(FText::Format(FText::FromString(TEXT("{0} · {1}")), GName, T(bHurt ? TEXT("UI.Explore.Hurt") : TEXT("UI.Explore.Fresh")))).OpenFlag(&bGuardOpen)
				[Gb]
			];
		}
		// X6 宝藏（U1：没攻下不读奖励）
		{
			FText Sum;
			FText Rumor;
			if (S.bDone && S.DoneBy != Civ) { Sum = XWTheme::Fmt(TEXT("UI.Explore.TakenBy"), TEXT("Civ"), CivName(W, S.DoneBy)); }
			else if (S.bDone) { Sum = T(TEXT("UI.Explore.ClearedByUs")); }
			else { Sum = T(TEXT("UI.Explore.Unknown")); Rumor = XWText::Get(*(TEXT("UI.Explore.Rumor.") + ClassId)); }
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.BlockTreasure")), Sum, Rumor.IsEmpty() ? SNullWidget::NullWidget : Label(Rumor, Kai(ESize::M), Dim, true, 640.f))];
		}
		// X7 对周边（每座一句的键还没写，先用按类的一句占位）
		{
			const FString Key = D ? TEXT("NaturalWonders.") + D->Id.ToString() + TEXT(".Nearby") : FString();
			const FText Near = !Key.IsEmpty() && XWText::Has(*Key) ? XWText::Get(*Key) : XWText::Get(*(TEXT("UI.Explore.Nearby.") + ClassId));
			V->AddSlot().AutoHeight()[Block(T(TEXT("UI.Explore.BlockNearby")), Near, SNullWidget::NullWidget)];
		}
		return V;
	}

	TSharedRef<SWidget> SExplore::LeafDetail(const FXWWorld& W, const FLeafSite& L)
	{
		const FFallenLeafKindDef* Kd = XWExploration::FindLeafKind(L.Kind);
		const int32 Ring = FMath::Clamp(XWExploration::GetLeafRing(W, L.Tile), 0, 4);
		const FText RingWord = XWText::Get(*FString::Printf(TEXT("UI.Explore.Ring.%d"), Ring));
		const int32 Diff = FMath::Clamp(L.Difficulty, 1, 4);
		const FText DiffWord = XWText::Get(*FString::Printf(TEXT("UI.Explore.Difficulty.%d"), Diff));
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(Kd ? Kd->DisplayName : L.Kind.ToString()), Kai(ESize::Heading3, true), Cream)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[SNew(STerm).Text(RingWord).Tip([RingWord](int32) { FTipContent C; C.Title = RingWord; C.Rows.Add(Label(XWText::Get(TEXT("UI.Explore.RingTip")), Sans(ESize::M), XWTheme::Text, true, 280.f)); return C; })]
		];
		V->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[Label(WhereLine(W, L.Tile), Sans(ESize::M), Dim)];
		// 探查
		TSharedRef<SVerticalBox> Pb = SNew(SVerticalBox);
		Pb->AddSlot().AutoHeight()[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Diamonds(Diff, 4, Good)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(DiffWord, Sans(ESize::M, true), Cream)]];
		float Find = 0.f, Dig = 0.f;
		if (L.Explorer.IsSet()) { XWExploration::EstimateLeafChances(W, L.Explorer, L, Find, Dig); }
		auto Step = [&L](const TCHAR* NameKey, float P, const TCHAR* FailKey) -> TSharedRef<SWidget>
		{
			const FText Word = L.Explorer.IsSet() ? XWText::Get(SureKey(P)) : XWText::Get(TEXT("UI.Explore.NotSent"));
			TSharedRef<SWidget> Cell = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Slot)).Padding(FMargin(12.f, 6.f))
				[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(NameKey), Sans(ESize::S), Dim)] + SVerticalBox::Slot().AutoHeight()[Label(Word, Sans(ESize::L, true), Cream)]];
			if (!L.Explorer.IsSet() || !FailKey) { return Cell; }
			const FText Title = XWText::Get(NameKey);
			const FText Approx = XWTheme::Fmt(TEXT("UI.Explore.SureApprox"), TEXT("N"), XWText::Int(FMath::RoundToInt(P * 10.f)));
			const FText Fail = XWText::Get(FailKey);
			return WithTip(Cell, [Title, Approx, Fail](int32) { FTipContent C; C.Title = Title; C.Rows.Add(Label(Approx, Sans(ESize::M), XWTheme::Text)); C.Rows.Add(Label(Fail, Sans(ESize::M), Dim, true, 280.f)); return C; });
		};
		Pb->AddSlot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Step(TEXT("UI.Explore.StepFind"), Find, TEXT("UI.Explore.FailFind"))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Step(TEXT("UI.Explore.StepDig"), Dig, TEXT("UI.Explore.FailDig"))]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Slot)).Padding(FMargin(12.f, 6.f))
				[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.StepHarvest")), Sans(ESize::S), Dim)] + SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.RevealOnDig")), Sans(ESize::L, true), Dim)]]]
		];
		Pb->AddSlot().AutoHeight()[Label(T(TEXT("UI.Explore.LeafFlavor")), Kai(ESize::M), Dim, true, 640.f)];
		FText Sum;
		if (L.Explorer.IsSet())
		{
			const bool bLost = W.Exploration.Lost.Contains(L.Explorer);   // 迷路写出来
			Sum = XWTheme::Fmt(bLost ? TEXT("UI.Explore.ExplorerLost") : TEXT("UI.Explore.ExplorerHere"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(W, L.Explorer)), TEXT("Word"), DiffWord);
		}
		else { Sum = XWTheme::Fmt(TEXT("UI.Explore.NotSentSummary"), TEXT("Word"), DiffWord); }
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.BlockProbe")), Sum, Pb)];
		V->AddSlot().AutoHeight()[Block(T(TEXT("UI.Explore.BlockHarvest")), T(TEXT("UI.Explore.Unknown")), SNullWidget::NullWidget)];
		return V;
	}

	TSharedRef<SWidget> SExplore::RootDetail(const FXWWorld& W, const FExploreSite* S)
	{
		int32 Standing = 0;
		for (FPersonHandle G : W.AdamState.Guardians) { const FPerson* P = W.GetEntities().FindPerson(G); if (P && P->IsStanding()) { ++Standing; } }
		const bool bCaged = XWAdam::IsCaged(W);
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight()[Label(T(TEXT("UI.Explore.Root.Name")), Kai(ESize::Heading3, true), Cream)];
		V->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[Label(T(TEXT("UI.Explore.Root.Where")), Sans(ESize::M), Dim, true)];
		if (!bCaged)   // 救出以后只留一句结果与守卫
		{
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.Root.Choice")), T(TEXT("UI.Explore.Root.Freed")), SNullWidget::NullWidget)];
		}
		else
		{
			// 两张卡照样张：名 → 「得到 / 失去 / 保留」小标题 + 短条目 → 卡底「做法」；折行按卡的实际内宽（按 300 折会右边空一截、折出单字）
			// 文字表里一段写成「小标题：条目；条目」，分隔符也放在文字表里（UI.Explore.Root.HeadSep / ItemSep），代码不写中文
			auto Col = [](const TCHAR* Prefix) -> TSharedRef<SWidget>
			{
				const FString HeadSep = XWText::Str(TEXT("UI.Explore.Root.HeadSep"));
				const FString ItemSep = XWText::Str(TEXT("UI.Explore.Root.ItemSep"));
				TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
				C->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Label(XWText::Get(*FString::Printf(TEXT("UI.Explore.Root.%sTitle"), Prefix)), Kai(ESize::L, true), Cream, true)];
				for (const TCHAR* Part : { TEXT("Gain"), TEXT("Lose") })
				{
					const FString Whole = XWText::Str(*FString::Printf(TEXT("UI.Explore.Root.%s%s"), Prefix, Part));
					FString Head, Rest;
					if (HeadSep.IsEmpty() || !Whole.Split(HeadSep, &Head, &Rest)) { Head.Reset(); Rest = Whole; }
					if (!Head.IsEmpty()) { C->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 2.f)[Label(FText::FromString(Head), Sans(ESize::S, true), Gold)]; }
					TArray<FString> Items;
					if (ItemSep.IsEmpty()) { Items.Add(Rest); } else { Rest.ParseIntoArray(Items, *ItemSep, true); }
					for (const FString& It : Items)
					{
						C->AddSlot().AutoHeight().Padding(8.f, 1.f, 0.f, 1.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 6.f, 0.f)[Label(FText::FromString(TEXT("\u00B7")), Sans(ESize::M), Dim)]
							+ SHorizontalBox::Slot().FillWidth(1.f)[Label(FText::FromString(It.TrimStartAndEnd()), Sans(ESize::M), XWTheme::Text, true)]
						];
					}
				}
				C->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[SNew(SBox).HeightOverride(1.f)[Fill(Line2)]];
				C->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(*FString::Printf(TEXT("UI.Explore.Root.%sHow"), Prefix)), Sans(ESize::S), Dim, true)];
				return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Slot)).Padding(FMargin(12.f, 8.f))[C];
			};
			TSharedRef<SVerticalBox> Cb = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)[Col(TEXT("Free"))] + SHorizontalBox::Slot().FillWidth(1.f)[Col(TEXT("Keep"))]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 1.f, 8.f, 0.f)[Bang()]   // 红字前的 ! 小牌（样张 31）
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(T(TEXT("UI.Explore.Root.Warn")), Sans(ESize::M, true), Bad, true)]
				]
				+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.Root.Flavor")), Kai(ESize::M), Dim, true)];
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.Root.Choice")), T(TEXT("UI.Explore.Root.ChoiceSummary")), Cb)];
		}
		const FText Fighting = S && S->Errand != INDEX_NONE ? T(TEXT("UI.Explore.SomeoneFighting")) : T(TEXT("UI.Explore.NobodyFighting"));
		V->AddSlot().AutoHeight()[Block(T(TEXT("UI.Explore.BlockGuard")), XWTheme::Fmt(TEXT("UI.Explore.Root.Guards"), TEXT("N"), I(Standing), TEXT("State"), Fighting), SNullWidget::NullWidget)];
		return V;
	}

	TSharedRef<SWidget> SiteMenu(int32 SiteId)
	{
		const FXWWorld* W = XWC3Court::World();
		const FExploreSite* S = W ? XWExploration::FindSite(*W, SiteId) : nullptr;
		TArray<FMenuItem> Items;
		auto Add = [&Items](const TCHAR* Icon, const FText& InText, const FText& Note, bool bOn, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M; M.Icon = Icon; M.Text = InText; M.Note = Note; M.bEnabled = bOn; M.bSeparatorBefore = bSep; M.OnClicked = Click; Items.Add(M);
		};
		Add(TEXT("person"), T(TEXT("UI.Explore.Menu.View")), FText::GetEmpty(), true, false, FSimpleDelegate::CreateLambda([SiteId]() { XWC3Explore::Open(SiteId); }));
		const int32 Errand = S ? S->Errand : INDEX_NONE;   // 有人在探：开差事面板看这一件
		Add(TEXT("presence"), T(TEXT("UI.Explore.Menu.Watch")), Errand != INDEX_NONE ? FText::GetEmpty() : T(TEXT("UI.Explore.Menu.WatchWhy")), Errand != INDEX_NONE, true, FSimpleDelegate::CreateLambda([Errand]() { XWC3Errands::Open(Errand); }));
		const int32 Tile = S ? S->Tile : INDEX_NONE;
		Add(TEXT("locate"), T(TEXT("UI.Explore.Menu.Locate")), FText::GetEmpty(), Tile != INDEX_NONE, true, FSimpleDelegate::CreateLambda([Tile]() { SExplore::Close(); XWC3Court::FocusTile(Tile); }));
		Add(TEXT("person"), T(TEXT("UI.Explore.Menu.Chronicle")), FText::GetEmpty(), true, false, FSimpleDelegate::CreateLambda([]() { XWC3Chronicle::Open(XWC3Chronicle::EFilter::All); }));
		const FLandmarkDef* D = S ? LandmarkOf(*S) : nullptr;
		const FText Head = D ? FText::FromString(D->DisplayName) : FText::GetEmpty();
		return ContextMenu(Label(Head, Kai(ESize::B, true), Cream), Items);
	}

	/** 左栏「神迹」组的条目（选中那一条亮） */
	TSharedRef<SVerticalBox> SExplore::WondersGroupBody(const FXWWorld& W, const TArray<const FExploreSite*>& Wonders, FCivilizationHandle Civ)
	{
		TSharedRef<SVerticalBox> G0 = SNew(SVerticalBox);
		for (const FExploreSite* S : Wonders)
		{
			bool bDim = false;
			const FText Sum = SiteSummary(W, *S, Civ, bDim);
			const FLandmarkDef* D = LandmarkOf(*S);
			const bool bFight = !S->bDone && S->Errand != INDEX_NONE;
			const FText State = S->bDone ? T(TEXT("UI.Explore.Closed")) : bFight ? T(TEXT("UI.Explore.Fighting")) : FText::GetEmpty();
			G0->AddSlot().AutoHeight()[Row(FText::FromString(D ? D->DisplayName : XWExploration::Describe(W, *S)), D ? FText::FromString(GetLandmarkClassName(D->Class)) : FText::GetEmpty(), Sum, State, bDim, Sel == ESel::Site && SelId == S->Id, ESel::Site, S->Id, true,
				bFight ? TEXT("deco/w-fight") : TEXT("deco/w-site"))];
		}
		if (Wonders.Num() == 0) { G0->AddSlot().AutoHeight().Padding(8.f, 4.f)[Label(T(TEXT("UI.Explore.NoneFound")), Sans(ESize::M), Dim)]; }
		return G0;
	}

	/** 左栏「落叶之地」组的条目与页脚 */
	TSharedRef<SVerticalBox> SExplore::LeavesGroupBody(const FXWWorld& W, const TArray<const FLeafSite*>& Leaves)
	{
		TSharedRef<SVerticalBox> G1 = SNew(SVerticalBox);
		for (const FLeafSite* L : Leaves)
		{
			const FFallenLeafKindDef* Kd = XWExploration::FindLeafKind(L->Kind);
			const FText Diff = XWText::Get(*FString::Printf(TEXT("UI.Explore.Difficulty.%d"), FMath::Clamp(L->Difficulty, 1, 4)));
			const FText Who = L->Explorer.IsSet() ? FText::FromString(XWFamily::GetDisplayName(W, L->Explorer)) : T(TEXT("UI.Explore.NotSent"));
			G1->AddSlot().AutoHeight()[Row(FText::FromString(Kd ? Kd->DisplayName : L->Kind.ToString()), Diff, Who, L->Explorer.IsSet() ? T(TEXT("UI.Explore.Probing")) : FText::GetEmpty(), false, Sel == ESel::Leaf && SelId == L->Tile, ESel::Leaf, L->Tile, false, TEXT("city/line-Leaf"))];
		}
		G1->AddSlot().AutoHeight().Padding(8.f, 2.f)[Label(T(TEXT("UI.Explore.LeavesFooter")), Sans(ESize::S), Dim, true)];
		return G1;
	}

	void SExplore::Rebuild()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { Body->SetContent(SNullWidget::NullWidget); return; }
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		// 神迹与残骸、树根
		TArray<const FExploreSite*> Wonders, Fallen;
		const FExploreSite* Root = nullptr;
		for (const FExploreSite& S : W->Exploration.Sites)
		{
			if (XWExploration::IsAdamPrison(S)) { Root = &S; continue; }   // 树根一直列
			if (!XWExploration::IsKnownBy(S, Civ)) { continue; }
			(IsFallen(S) ? Fallen : Wonders).Add(&S);
		}
		Wonders.StableSort([W, Civ](const FExploreSite& A, const FExploreSite& B) { return SiteRank(*W, A, Civ) < SiteRank(*W, B, Civ); });
		TArray<const FLeafSite*> Leaves;
		XWExploration::GetLeavesOf(*W, Civ, Leaves);
		if (SelId == INDEX_NONE && Sel == ESel::Site) { if (Wonders.Num() > 0) { SelId = Wonders[0]->Id; } else { Sel = ESel::Root; } }

		int32 Fighting = 0, Closed = 0;
		for (const FExploreSite* S : Wonders) { if (S->bDone) { ++Closed; } else if (S->Errand != INDEX_NONE && IsOursFighting(*W, *S, Civ)) { ++Fighting; } }
		int32 Probing = 0;
		for (const FLeafSite* L : Leaves) { if (L->Explorer.IsSet()) { ++Probing; } }

		// 左栏三组照差事页与样张 31：成块的组头（金三角、图标、名、结论），选中项所在的组展开，其余收着
		int32 SelGroup = 2;
		if (Sel == ESel::Leaf) { SelGroup = 1; }
		else if (Sel == ESel::Site) { SelGroup = Wonders.ContainsByPredicate([this](const FExploreSite* S) { return S->Id == SelId; }) ? 0 : 2; }
		bGroupOpen[SelGroup] = true;
		TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
		auto Group = [this, &Left](int32 G, const FText& Title, const FText& Sum, const FString& Icon, const TSharedRef<SWidget>& Content)
		{
			Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SConclusionFold).Title(Title).Icon(Icon).Summary(Sum).OpenFlag(&bGroupOpen[G])[Content]
			];
		};
		{
			TSharedRef<SVerticalBox> G0 = WondersGroupBody(*W, Wonders, Civ);
			Group(0, T(TEXT("UI.Explore.GroupWonders")), XWTheme::Fmt(TEXT("UI.Explore.WondersSummary"), TEXT("N"), I(Wonders.Num()), TEXT("F"), I(Fighting), TEXT("C"), I(Closed)), TEXT("deco/w-site"), G0);
		}
		{
			TSharedRef<SVerticalBox> G1 = LeavesGroupBody(*W, Leaves);
			Group(1, T(TEXT("UI.Explore.GroupLeaves")), XWTheme::Fmt(TEXT("UI.Explore.LeavesSummary"), TEXT("N"), I(Leaves.Num()), TEXT("P"), I(Probing)), TEXT("city/line-Leaf"), G1);
		}
		{
			TSharedRef<SVerticalBox> G2 = SNew(SVerticalBox);
			G2->AddSlot().AutoHeight()[Row(T(TEXT("UI.Explore.Root.Name")), T(TEXT("UI.Explore.Root.Tag")), Root && Root->Errand != INDEX_NONE ? T(TEXT("UI.Explore.SomeoneFighting")) : T(TEXT("UI.Explore.NobodyFighting")), FText::GetEmpty(), !XWAdam::IsCaged(*W), Sel == ESel::Root, ESel::Root, INDEX_NONE, false, TEXT("icon/ic-chain"))];
			for (const FExploreSite* S : Fallen)
			{
				bool bDim = false;
				const FLandmarkDef* D = LandmarkOf(*S);
				G2->AddSlot().AutoHeight()[Row(FText::FromString(D ? D->DisplayName : FString()), T(TEXT("UI.Explore.FallenTag")), SiteSummary(*W, *S, Civ, bDim), FText::GetEmpty(), bDim, Sel == ESel::Site && SelId == S->Id, ESel::Site, S->Id, true, TEXT("icon/ic-grave"))];
			}
			if (Fallen.Num() == 0) { G2->AddSlot().AutoHeight().Padding(8.f, 2.f)[Label(T(TEXT("UI.Explore.NoFallen")), Sans(ESize::S), Dim)]; }
			Group(2, T(TEXT("UI.Explore.GroupRoot")), XWTheme::Fmt(XWAdam::IsCaged(*W) ? TEXT("UI.Explore.RootSummaryCaged") : TEXT("UI.Explore.RootSummaryFreed"), TEXT("N"), I(Fallen.Num())), TEXT("icon/ic-chain"), G2);
		}

		TSharedRef<SWidget> Right = SNullWidget::NullWidget;
		if (Sel == ESel::Site) { if (const FExploreSite* S = XWExploration::FindSite(*W, SelId)) { Right = SiteDetail(*W, *S); } }
		else if (Sel == ESel::Leaf) { for (const FLeafSite* L : Leaves) { if (L->Tile == SelId) { Right = LeafDetail(*W, *L); break; } } }
		else { Right = RootDetail(*W, Root); }

		// 只读面板框：缎带在框内左上、氛围句同一行；三格读数带圆章图标；键位在框外左下
		FReadPaneArgs Pane;
		Pane.Title = T(TEXT("UI.Explore.Title"));
		Pane.Sub = T(TEXT("UI.Explore.Flavor"));
		auto AddRead = [&Pane](const TCHAR* Icon, const TCHAR* Key, int32 N)
		{
			FIconCell C;
			C.Icon = Icon;
			C.Label = T(Key);
			C.Value = I(N);
			Pane.Reads.Add(IconCell(C));
		};
		AddRead(TEXT("deco/w-site"), TEXT("UI.Explore.Found"), Wonders.Num() + Fallen.Num());
		AddRead(TEXT("deco/w-fight"), TEXT("UI.Explore.Fighting"), Fighting);
		AddRead(TEXT("icon/g-docs"), TEXT("UI.Explore.Maps"), Leaves.Num());   // 没有宝图图标：借文书图标
		Pane.OnClose = FSimpleDelegate::CreateStatic(&SExplore::Close);
		Pane.KeyRow = { { T(TEXT("UI.Explore.KeyLeft")), T(TEXT("UI.Explore.KeyView")) }, { T(TEXT("UI.Explore.KeyRight")), T(TEXT("UI.Explore.KeyMenu")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Explore.Close")) } };
		Pane.Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(500.f)[SNew(SScrollBox) + SScrollBox::Slot()[Left]]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(18.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]];
		Body->SetContent(ReadPane(Pane));
	}

	void OpenWith(ESel Sel, int32 Id)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid() || !XWC3Court::World()) { return; }
		if (TSharedPtr<SExplore> Old = SExplore::Live().Pin()) { Old->Select(Sel, Id); return; }
		TSharedRef<SExplore> S = SNew(SExplore);
		S->Sel = Sel;
		S->SelId = Id;
		S->Rebuild();
		SExplore::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Panel, S);
	}
}

namespace XWC3Explore
{
	using namespace XWC3ExploreImpl;
	void Open(int32 SiteId) { OpenWith(ESel::Site, SiteId); }
	void OpenLeaf(int32 Tile) { OpenWith(ESel::Leaf, Tile); }
	void OpenRoot() { OpenWith(ESel::Root, INDEX_NONE); }
}
