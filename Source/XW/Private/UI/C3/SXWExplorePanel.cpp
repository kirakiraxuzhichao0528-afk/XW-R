// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWExplorePanel.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWTileCard.h"
#include "UI/C3/XWC3Court.h"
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
		UWorld* W = GWorld;
		if (AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr) { PC->SelectPerson(P); }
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
			return T(K && K->IsVisible(S.Tile) ? TEXT("UI.Explore.OthersFightingSeen") : TEXT("UI.Explore.SomeoneFighting"));   // 31-1 甲：不在视野只写「有人讨伐」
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
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10.f, 0.f)[Label(Summary, Sans(ESize::M), bAlarm ? Bad : Dim, true, 640.f)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Body]
			];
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
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(112.f, 134.f, 0.f, 0.f))
				[
					SNew(SBox).WidthOverride(1366.f).HeightOverride(740.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SPanelC3).Title(T(TEXT("UI.Explore.Title"))).bDash(true).Padding(FMargin(26.f, 40.f, 26.f, 14.f))[SAssignNew(Body, SBox)]]
						+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -14.f, -14.f, 0.f))[CloseButton(FSimpleDelegate::CreateStatic(&SExplore::Close))]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(110.f, 0.f, 0.f, 4.f))
				[Keys({ { T(TEXT("UI.Explore.KeyLeft")), T(TEXT("UI.Explore.KeyView")) }, { T(TEXT("UI.Explore.KeyRight")), T(TEXT("UI.Explore.KeyMenu")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Explore.Close")) } })]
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
		TSharedRef<SWidget> Row(const FText& Name, const FText& InTag, const FText& Summary, const FText& State, bool bDim, bool bOn, ESel S, int32 Id, bool bMenu);
		TSharedRef<SWidget> SiteDetail(const FXWWorld& W, const FExploreSite& S);
		TSharedRef<SWidget> LeafDetail(const FXWWorld& W, const FLeafSite& L);
		TSharedRef<SWidget> RootDetail(const FXWWorld& W, const FExploreSite* S);
	};

	TSharedRef<SWidget> SExplore::Row(const FText& Name, const FText& InTag, const FText& Summary, const FText& State, bool bDim, bool bOn, ESel S, int32 Id, bool bMenu)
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
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[Label(Name, Kai(ESize::B, true), Cream)]
							+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Label(InTag, Sans(ESize::S), GodText)]]
						+ SVerticalBox::Slot().AutoHeight()[Label(Summary, Sans(ESize::S), Dim, true, 380.f)]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(State, Sans(ESize::S, true), Gold)]
				]
			];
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(D ? D->DisplayName : XWExploration::Describe(W, S)), Kai(ESize::H3, true), Cream)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[SNew(STerm).Text(ClassName).Tip([ClassName, ClassId](int32) { FTipContent C; C.Title = ClassName; C.Rows.Add(Label(XWText::Get(*(TEXT("UI.Explore.ClassTip.") + ClassId)), Sans(ESize::M), XWTheme::Text, true, 280.f)); return C; })]
		];
		V->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[Label(WhereLine(W, S.Tile), Sans(ESize::M), Dim)];
		// X4 战况（本国在打，或在本国视野里有人在打）
		const FCivilizationKnowledge* K = W.GetKnowledge(Civ);
		const bool bSeen = IsOursFighting(W, S, Civ) || (K && K->IsVisible(S.Tile));
		if (S.Errand != INDEX_NONE && bSeen)
		{
			const FErrand* E = XWErrands::Find(W, S.Errand);
			const float Odds = XWExploration::EstimateChance(W, S.Id, S.Team);
			const int32 Years = FMath::Max(1, FMath::CeilToInt((float)XWExploration::GetParams().FightTurnsMax / TurnsPerYear()));
			const int32 Year = S.FightSince != INDEX_NONE ? (W.GetCurrentTurn() - S.FightSince) / TurnsPerYear() + 1 : 1;
			TSharedRef<SHorizontalBox> Team = SNew(SHorizontalBox);
			for (FPersonHandle P : S.Team)
			{
				const bool bLead = E && E->Leader == P;
				const FPerson* X = W.GetEntities().FindPerson(P);
				Team->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Portrait(bLead ? TEXT("pframebig") : TEXT("pframe"), Dim, 52.f)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[PersonLink(W, P)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(X && X->IsIncapacitated() ? T(TEXT("UI.Explore.Down")) : FText::GetEmpty(), Sans(ESize::XS), Bad)]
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
					+ SVerticalBox::Slot().AutoHeight()[Label(GName, Kai(ESize::H3, true), Cream)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Diamonds(Tier, 5, Red)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(Word, Sans(ESize::M, true), Bad)]]
					+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.Danger")), Kai(ESize::M), Dim, true, 520.f)]
				];
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.BlockGuard")), FText::Format(FText::FromString(TEXT("{0} · {1} · {2}")), GName, Word, T(bHurt ? TEXT("UI.Explore.Hurt") : TEXT("UI.Explore.Fresh"))), Gb)];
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
		// X7 对周边（20-12 甲：每座一句的键还没写，先用按类的一句占位）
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(Kd ? Kd->DisplayName : L.Kind.ToString()), Kai(ESize::H3, true), Cream)]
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
			const bool bLost = W.Exploration.Lost.Contains(L.Explorer);   // 20-10 甲：迷路写出来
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
		V->AddSlot().AutoHeight()[Label(T(TEXT("UI.Explore.Root.Name")), Kai(ESize::H3, true), Cream)];
		V->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[Label(T(TEXT("UI.Explore.Root.Where")), Sans(ESize::M), Dim, true, 700.f)];
		if (!bCaged)   // 20-9 甲：救出以后只留一句结果与守卫
		{
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Block(T(TEXT("UI.Explore.Root.Choice")), T(TEXT("UI.Explore.Root.Freed")), SNullWidget::NullWidget)];
		}
		else
		{
			auto Col = [](const TCHAR* Prefix) -> TSharedRef<SWidget>
			{
				TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
				for (const TCHAR* Part : { TEXT("Title"), TEXT("Gain"), TEXT("Lose"), TEXT("How") })
				{
					const FString Key = FString::Printf(TEXT("UI.Explore.Root.%s%s"), Prefix, Part);
					const bool bTitle = FCString::Strcmp(Part, TEXT("Title")) == 0;
					C->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(XWText::Get(*Key), bTitle ? Kai(ESize::L, true) : Sans(ESize::M), bTitle ? Cream : XWTheme::Text, true, 300.f)];
				}
				return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Slot)).Padding(FMargin(12.f, 8.f))[C];
			};
			TSharedRef<SVerticalBox> Cb = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)[Col(TEXT("Free"))] + SHorizontalBox::Slot().FillWidth(1.f)[Col(TEXT("Keep"))]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)[Label(T(TEXT("UI.Explore.Root.Warn")), Sans(ESize::M, true), Bad, true, 700.f)]
				+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.Explore.Root.Flavor")), Kai(ESize::M), Dim, true, 700.f)];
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
		Add(TEXT("presence"), T(TEXT("UI.Explore.Menu.Watch")), S && S->Errand != INDEX_NONE ? XWTheme::Fmt(TEXT("UI.Explore.LaterStep"), TEXT("N"), I(19)) : T(TEXT("UI.Explore.Menu.WatchWhy")), false, true, FSimpleDelegate());
		const int32 Tile = S ? S->Tile : INDEX_NONE;
		Add(TEXT("locate"), T(TEXT("UI.Explore.Menu.Locate")), FText::GetEmpty(), Tile != INDEX_NONE, true, FSimpleDelegate::CreateLambda([Tile]() { SExplore::Close(); XWC3Court::FocusTile(Tile); }));
		Add(TEXT("person"), T(TEXT("UI.Explore.Menu.Chronicle")), XWTheme::Fmt(TEXT("UI.Explore.LaterStep"), TEXT("N"), I(16)), false, false, FSimpleDelegate());
		const FLandmarkDef* D = S ? LandmarkOf(*S) : nullptr;
		const FText Head = D ? FText::FromString(D->DisplayName) : FText::GetEmpty();
		return ContextMenu(Label(Head, Kai(ESize::B, true), Cream), Items);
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
			if (XWExploration::IsAdamPrison(S)) { Root = &S; continue; }   // 20-8 甲：树根一直列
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

		TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
		auto GroupHead = [&Left](const FText& Title, const FText& Sum)
		{
			Left->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(Title, Kai(ESize::B, true), Gold)] + SHorizontalBox::Slot().AutoWidth().Padding(10.f, 0.f)[Label(Sum, Sans(ESize::S), Dim)]];
			Left->AddSlot().AutoHeight()[HLine()];
		};
		GroupHead(T(TEXT("UI.Explore.GroupWonders")), XWTheme::Fmt(TEXT("UI.Explore.WondersSummary"), TEXT("N"), I(Wonders.Num()), TEXT("F"), I(Fighting), TEXT("C"), I(Closed)));
		for (const FExploreSite* S : Wonders)
		{
			bool bDim = false;
			const FText Sum = SiteSummary(*W, *S, Civ, bDim);
			const FLandmarkDef* D = LandmarkOf(*S);
			const FText State = S->bDone ? T(TEXT("UI.Explore.Closed")) : S->Errand != INDEX_NONE ? T(TEXT("UI.Explore.Fighting")) : FText::GetEmpty();
			Left->AddSlot().AutoHeight()[Row(FText::FromString(D ? D->DisplayName : XWExploration::Describe(*W, *S)), D ? FText::FromString(GetLandmarkClassName(D->Class)) : FText::GetEmpty(), Sum, State, bDim, Sel == ESel::Site && SelId == S->Id, ESel::Site, S->Id, true)];
		}
		if (Wonders.Num() == 0) { Left->AddSlot().AutoHeight().Padding(8.f, 4.f)[Label(T(TEXT("UI.Explore.NoneFound")), Sans(ESize::M), Dim)]; }
		GroupHead(T(TEXT("UI.Explore.GroupLeaves")), XWTheme::Fmt(TEXT("UI.Explore.LeavesSummary"), TEXT("N"), I(Leaves.Num()), TEXT("P"), I(Probing)));
		for (const FLeafSite* L : Leaves)
		{
			const FFallenLeafKindDef* Kd = XWExploration::FindLeafKind(L->Kind);
			const FText Diff = XWText::Get(*FString::Printf(TEXT("UI.Explore.Difficulty.%d"), FMath::Clamp(L->Difficulty, 1, 4)));
			const FText Who = L->Explorer.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W, L->Explorer)) : T(TEXT("UI.Explore.NotSent"));
			Left->AddSlot().AutoHeight()[Row(FText::FromString(Kd ? Kd->DisplayName : L->Kind.ToString()), Diff, Who, L->Explorer.IsSet() ? T(TEXT("UI.Explore.Probing")) : FText::GetEmpty(), false, Sel == ESel::Leaf && SelId == L->Tile, ESel::Leaf, L->Tile, false)];
		}
		Left->AddSlot().AutoHeight().Padding(8.f, 2.f)[Label(T(TEXT("UI.Explore.LeavesFooter")), Sans(ESize::S), Dim)];
		GroupHead(T(TEXT("UI.Explore.GroupRoot")), XWTheme::Fmt(XWAdam::IsCaged(*W) ? TEXT("UI.Explore.RootSummaryCaged") : TEXT("UI.Explore.RootSummaryFreed"), TEXT("N"), I(Fallen.Num())));
		Left->AddSlot().AutoHeight()[Row(T(TEXT("UI.Explore.Root.Name")), T(TEXT("UI.Explore.Root.Tag")), Root && Root->Errand != INDEX_NONE ? T(TEXT("UI.Explore.SomeoneFighting")) : T(TEXT("UI.Explore.NobodyFighting")), FText::GetEmpty(), !XWAdam::IsCaged(*W), Sel == ESel::Root, ESel::Root, INDEX_NONE, false)];
		for (const FExploreSite* S : Fallen)
		{
			bool bDim = false;
			const FLandmarkDef* D = LandmarkOf(*S);
			Left->AddSlot().AutoHeight()[Row(FText::FromString(D ? D->DisplayName : FString()), T(TEXT("UI.Explore.FallenTag")), SiteSummary(*W, *S, Civ, bDim), FText::GetEmpty(), bDim, Sel == ESel::Site && SelId == S->Id, ESel::Site, S->Id, true)];
		}
		if (Fallen.Num() == 0) { Left->AddSlot().AutoHeight().Padding(8.f, 2.f)[Label(T(TEXT("UI.Explore.NoFallen")), Sans(ESize::S), Dim)]; }

		TSharedRef<SWidget> Right = SNullWidget::NullWidget;
		if (Sel == ESel::Site) { if (const FExploreSite* S = XWExploration::FindSite(*W, SelId)) { Right = SiteDetail(*W, *S); } }
		else if (Sel == ESel::Leaf) { for (const FLeafSite* L : Leaves) { if (L->Tile == SelId) { Right = LeafDetail(*W, *L); break; } } }
		else { Right = RootDetail(*W, Root); }

		auto Readout = [](const FText& Name, const FText& Value) -> TSharedRef<SWidget>
		{
			return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(12.f, 5.f))
				[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Name, Sans(ESize::S), Dim)] + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Value, Sans(ESize::L), Cream)]];
		};
		Body->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(T(TEXT("UI.Explore.Flavor")), Kai(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Readout(T(TEXT("UI.Explore.Found")), I(Wonders.Num() + Fallen.Num()))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Readout(T(TEXT("UI.Explore.Fighting")), I(Fighting))]
				+ SHorizontalBox::Slot().AutoWidth()[Readout(T(TEXT("UI.Explore.Maps")), I(Leaves.Num()))]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(500.f)[SNew(SScrollBox) + SScrollBox::Slot()[Left]]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(18.f)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]]
			]);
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
