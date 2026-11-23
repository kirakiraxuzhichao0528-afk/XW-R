// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWTileCard.h"

#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWExplorePanel.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Game/XWDemoGameMode.h"
#include "Game/XWDemoPlayerController.h"
#include "Hex/HexGrid.h"
#include "Render/XWMapRenderer.h"
#include "Styling/CoreStyle.h"
#include "Vision/CivilizationKnowledge.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "World/Abyss.h"
#include "World/BuildingTiles.h"
#include "World/CourtDay.h"
#include "World/Disasters.h"
#include "World/Era.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/Family.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/LandmarkTypes.h"
#include "World/OuterGods.h"
#include "World/ResourceTypes.h"
#include "World/TileTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "World/YogAbilities.h"

namespace XWC3TileImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText I(int32 N) { return XWText::Int(N); }
	int32 YearOf(const FXWWorld& W, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(W, Turn).Year; }

	/** 从 From 看 To 在哪个方向（八方，按偏移坐标） */
	FText Direction(const FXWWorld& W, int32 From, int32 To)
	{
		const FHexOffset A = W.GetGrid().ToOffset(From), B = W.GetGrid().ToOffset(To);
		const int32 Dx = B.Col - A.Col, Dy = B.Row - A.Row;
		const TCHAR* Key = TEXT("UI.Tile.Dir.Here");
		if (Dx != 0 || Dy != 0)
		{
			const float Ang = FMath::RadiansToDegrees(FMath::Atan2(-static_cast<float>(Dy), static_cast<float>(Dx)));   // 行往下增：北是 −Row
			const int32 Oct = ((FMath::RoundToInt(Ang / 45.f) % 8) + 8) % 8;
			static const TCHAR* Keys[] = { TEXT("UI.Tile.Dir.E"), TEXT("UI.Tile.Dir.NE"), TEXT("UI.Tile.Dir.N"), TEXT("UI.Tile.Dir.NW"), TEXT("UI.Tile.Dir.W"), TEXT("UI.Tile.Dir.SW"), TEXT("UI.Tile.Dir.S"), TEXT("UI.Tile.Dir.SE") };
			Key = Keys[Oct];
		}
		return XWText::Get(Key);
	}

	/** 离这一格最近的城（本国知道的都算；没有返回空） */
	FCityHandle NearestCity(const FXWWorld& W, int32 Tile)
	{
		TArray<FCityHandle> All;
		W.GetCities().GetAllCities(All);
		FCityHandle Best;
		int32 BestD = MAX_int32;
		for (FCityHandle H : All)
		{
			const FCity* C = W.GetCities().Find(H);
			if (!C || !W.GetGrid().IsValidIndex(C->CenterTile)) { continue; }
			const int32 D = W.GetGrid().GetDistance(C->CenterTile, Tile);
			if (D < BestD) { BestD = D; Best = H; }
		}
		return Best;
	}

	/** 「某城 方向 N 格 · 归属」（神迹卡、探索点详情也用） */
	FText Where(const FXWWorld& W, int32 Tile, FCivilizationHandle Viewer)
	{
		const FCityHandle Owner = W.GetCities().GetTileOwner(Tile);
		const FCity* O = W.GetCities().Find(Owner);
		const FText Own = !O ? T(TEXT("UI.Tile.NoOwner")) : O->Civilization == Viewer ? T(TEXT("UI.Tile.OurLand"))
			: XWTheme::Fmt(TEXT("UI.Tile.TheirLand"), TEXT("Civ"), [&]() { const FCivilization* C = W.GetEntities().FindCivilization(O->Civilization); return C ? FText::FromString(C->Name) : FText::GetEmpty(); }());
		const FCity* Near = W.GetCities().Find(NearestCity(W, Tile));
		if (!Near) { return Own; }
		const int32 D = W.GetGrid().GetDistance(Near->CenterTile, Tile);
		if (D == 0) { return FText::Format(FText::FromString(TEXT("{0} · {1}")), FText::FromString(Near->Name), Own); }
		return XWTheme::Fmt(TEXT("UI.Tile.Where"), TEXT("City"), FText::FromString(Near->Name), TEXT("Dir"), Direction(W, Near->CenterTile, Tile), TEXT("N"), I(D), TEXT("Own"), Own);
	}

	class STileCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STileCard) {}
		SLATE_END_ARGS()
		static TWeakPtr<STileCard>& Live() { static TWeakPtr<STileCard> V; return V; }
		int32 Tile = INDEX_NONE;
		bool bOmni = false;

		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SCanvas)
				+ SCanvas::Slot().Position_Lambda([this]() { return Pos; }).Size_Lambda([this]() { return FVector2D(340.f, Body.IsValid() ? FMath::Max(10.f, static_cast<float>(Body->GetDesiredSize().Y)) : 10.f); }).HAlign(HAlign_Left).VAlign(VAlign_Top)   // 槽高跟着卡（写死高度的话底板会塌成一条线）
				[
					SNew(SBox).WidthOverride(340.f).Visibility_Lambda([this]() { return bOnScreen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[SAssignNew(Body, SBox)]
				]
			];
		}

		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			// 那一格的屏幕位置 → 设计分辨率（宿主把短边缩放到 900）
			bOnScreen = false;
			UWorld* UW = GWorld;
			AXWDemoGameMode* Mode = UW ? UW->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
			APlayerController* PC = UW ? UW->GetFirstPlayerController() : nullptr;
			const AXWMapRenderer* R = Mode ? Mode->GetMapRenderer() : nullptr;
			FVector2D Vp(1600.0, 900.0);
			if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->GetViewportSize(Vp); }
			FVector2D Px;
			if (!R || !PC || Tile == INDEX_NONE || !PC->ProjectWorldLocationToScreen(R->GetTileIconAnchor(Tile), Px)) { return; }
			const double Scale = 1.0 / FMath::Max(0.01, static_cast<double>(SXWLayerHost::DesignScale(Vp)));   // 与层宿主同一个缩放
			const FVector2D Design(1600.0, 900.0);   // 弹卡层在居中的 1600 x 900 设计框里：减去信封边
			const FVector2D D = Px * Scale - (FVector2D(Vp.X, Vp.Y) * Scale - Design) * 0.5;
			if (D.X < 0.0 || D.Y < 0.0 || D.X > Design.X || D.Y > Design.Y) { return; }
			bOnScreen = true;
			const double H = Body.IsValid() ? Body->GetDesiredSize().Y : 300.0;
			double X = D.X + 36.0;
			if (X + 340.0 > Design.X - 8.0) { X = D.X - 36.0 - 340.0; }
			const double Y = FMath::Clamp(D.Y - H * 0.5, 72.0, FMath::Max(72.0, Design.Y - H - 8.0));
			Pos = FVector2D(X, Y);
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }

		void Rebuild();

	private:
		TSharedPtr<SBox> Body;
		FVector2D Pos = FVector2D(-9999.0, -9999.0);
		bool bOnScreen = false;
	};

	/** 一行：名（Dim）+ 值；值可以是任意控件 */
	TSharedRef<SWidget> Row(const FText& Name, const TSharedRef<SWidget>& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(76.f)[Label(Name, Sans(ESize::S), Dim)]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)[Value];
	}
	TSharedRef<SWidget> Val(const FText& InText, const FLinearColor& Col = XWTheme::Text, bool bBold = false) { return Label(InText, Sans(ESize::M, bBold), Col, true, 240.f); }

	TSharedRef<SWidget> Group(const FText& Title, const TSharedRef<SVerticalBox>& Rows)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)[Label(Title, Kai(ESize::B, true), Gold)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Rows];
	}

	/** 「地面」一组：危险、地形、产出、资源与水、改良与路、地形特色、归属（T2 ~ T8） */
	static TSharedRef<SVerticalBox> GroundRows(const FXWWorld* W, int32 Tile, FCivilizationHandle Civ, const FCivilizationKnowledge* K, const FTile& Tl, const FLandmarkDef* Lm,
		const FCivilizationProgress* Progress, bool bVisible)
	{
		TSharedRef<SVerticalBox> Ground = SNew(SVerticalBox);
		auto AddG = [&Ground](const FText& N, const TSharedRef<SWidget>& V) { Ground->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row(N, V)]; };
		// T2 危险（有才出，整行红字）
		TArray<FText> Danger;
		if (XWDisasters::IsVolcanoActive(*W, Tile)) { Danger.Add(T(TEXT("UI.Tile.DangerVolcano"))); }
		if (XWAbyss::IsAbyssTile(Tl)) { Danger.Add(T(TEXT("UI.Tile.DangerAbyss"))); }
		if (W->OuterArrivals.NextTile == Tile && W->OuterArrivals.NextTurn != INDEX_NONE)
		{
			Danger.Add(XWTheme::Fmt(TEXT("UI.Tile.DangerOuter"), TEXT("N"), I(FMath::Max(0, YearOf(*W, W->OuterArrivals.NextTurn) - YearOf(*W, W->GetCurrentTurn())))));
		}
		for (const FText& D : Danger) { Ground->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(D, Sans(ESize::M, true), Bad, true, 300.f)]; }
		// T3 地形
		{
			TArray<FString> Parts = { GetTerrainName(Tl.Terrain), GetElevationName(Tl.Elevation) };
			if (Tl.Feature != EFeatureType::None) { Parts.Add(GetFeatureName(Tl.Feature)); }
			if (Tl.IsAdjacentToRiver()) { Parts.Add(XWText::Str(TEXT("UI.Tile.River"))); }
			AddG(T(TEXT("UI.Tile.Terrain")), Val(FText::FromString(FString::Join(Parts, TEXT(" · ")))));
		}
		// T4 产出
		if (Lm && !Lm->bWorkable) { AddG(T(TEXT("UI.Tile.Yields")), Val(T(Lm->AdjacentYields.IsZero() ? TEXT("UI.Tile.LandmarkClosed") : TEXT("UI.Tile.LandmarkNearby")))); }
		else
		{
			const FYields Y = FYieldTable::GetPlaceholder().ComputeTileYields(bVisible || !K ? W->GetMap() : K->GetBelievedMap(), Tile, Progress);
			TSharedRef<SHorizontalBox> Hb = SNew(SHorizontalBox);
			static const TCHAR* Icons[] = { TEXT("city/y-food"), TEXT("city/y-prod"), TEXT("city/y-gold"), TEXT("city/y-sci"), TEXT("city/y-cul"), TEXT("city/y-div") };
			for (int32 K2 = 0; K2 < static_cast<int32>(EYieldType::Num); ++K2)
			{
				if (Y.Values[K2] == 0.f) { continue; }
				const FSlateBrush* B = Image(Icons[K2]);
				Hb->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)[SNew(SBox).WidthOverride(18.f).HeightOverride(18.f)[B ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(B).ColorAndOpacity(FSlateColor(Gold))) : SNullWidget::NullWidget]];
				Hb->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(XWText::Num(Y.Values[K2]), Sans(ESize::M, true), Cream)];
			}
			if (!Y.IsZero()) { AddG(T(TEXT("UI.Tile.Yields")), Hb); }
		}
		// T5 资源 · 水
		if (Tl.Resource.IsValid())
		{
			const FResourceDefinition* Def = XWResources::Find(Tl.Resource);
			if (Def && XWResources::IsVisibleTo(*Def, Progress)) { AddG(T(TEXT("UI.Tile.Resource")), Val(FText::FromString(Def->DisplayName))); }
		}
		if (FCityRegistry::HasFreshWaterAt(Tile, W->GetMap(), W->GetGrid())) { AddG(T(TEXT("UI.Tile.Water")), Val(T(TEXT("UI.Tile.FreshWater")))); }
		// T6 改良 · 路
		if (const FImprovementDef* Imp = Tl.Improvement.IsValid() ? XWImprovements::Find(Tl.Improvement) : nullptr)
		{
			AddG(T(TEXT("UI.Tile.Improvement")), Val(Tl.bImprovementPillaged ? XWTheme::Fmt(TEXT("UI.Tile.Pillaged"), TEXT("Name"), FText::FromString(Imp->DisplayName)) : FText::FromString(Imp->DisplayName), Tl.bImprovementPillaged ? Bad : XWTheme::Text));
		}
		if (Tl.bHasRoad)
		{
			const EEra Era = XWEra::GetEra(*W);
			const FText Road = XWText::Get(*(FString(TEXT("UI.Tile.Road.")) + GetEraId(Era)));
			AddG(T(TEXT("UI.Tile.RoadName")), Val(Era >= EEra::Classical ? XWTheme::Fmt(TEXT("UI.Tile.WithBridge"), TEXT("Road"), Road) : Road));
		}
		// T7 地形特色（只本国的神能建别人建不了的才出）
		if (const FHomeBuildSite* Home = XWBuildingTiles::FindHomeSite(*W, Civ, Tile))
		{
			AddG(T(TEXT("UI.Tile.Home")), Val(T(Home->bAllBuildings ? TEXT("UI.Tile.HomeAll") : TEXT("UI.Tile.HomeSome")), GodText));
		}
		// T8 归属
		{
			const FCityHandle OwnerH = W->GetCities().GetTileOwner(Tile);
			if (const FCity* O = W->GetCities().Find(OwnerH))
			{
				const FCivilization* OC = W->GetEntities().FindCivilization(O->Civilization);
				AddG(T(TEXT("UI.Tile.Owner")), SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SLink).Text(FText::FromString(O->Name)).OnClicked(FSimpleDelegate::CreateLambda([OwnerH]() { XWC3City::Open(OwnerH); }))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Label(OC && OC->Name != O->Name ? FText::FromString(OC->Name) : FText::GetEmpty(), Sans(ESize::M), O->Civilization == Civ ? Gold : XWTheme::Text)]);   // 国名与城名相同（首都）时只写一次
			}
		}
		return Ground;
	}

	/** 「人与事」一组：所在人物、探索点、工地（T9 ~ T11） */
	static TSharedRef<SVerticalBox> PeopleRows(const FXWWorld* W, int32 Tile, FCivilizationHandle Civ, bool bVisible, bool bFull)
	{
		TSharedRef<SVerticalBox> People = SNew(SVerticalBox);
		auto AddP = [&People](const FText& N, const TSharedRef<SWidget>& V) { People->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row(N, V)]; };
		// T9 所在人物
		if (!bVisible && !bFull) { AddP(T(TEXT("UI.Tile.People")), Val(T(TEXT("UI.Tile.NotVisible")), Dim)); }
		else
		{
			TSharedRef<SVerticalBox> Names = SNew(SVerticalBox);
			int32 N = 0;
			for (FPersonHandle H : W->GetOccupancy().GetPeopleAt(Tile))
			{
				const FPerson* P = W->GetEntities().FindPerson(H);
				if (!P) { continue; }
				++N;
				const FPersonHandle Hp = H;
				Names->AddSlot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SLink).Text(FText::FromString(XWFamily::GetDisplayName(*W, H)))
						.OnClicked(FSimpleDelegate::CreateLambda([Hp]() { UWorld* UW = GWorld; if (AXWDemoPlayerController* PC = UW ? Cast<AXWDemoPlayerController>(UW->GetFirstPlayerController()) : nullptr) { PC->SelectPerson(Hp); } }))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[Label(P->IsIncapacitated() ? T(TEXT("UI.Tile.Dying")) : FText::GetEmpty(), Sans(ESize::S), Bad)]
				];
			}
			if (N > 0) { AddP(T(TEXT("UI.Tile.People")), Names); }
		}
		// T10 探索点
		if (const FExploreSite* Site = XWExploration::FindSiteAt(*W, Tile); Site && XWExploration::IsKnownBy(*Site, Civ))
		{
			const int32 Id = Site->Id;
			const FText SName = FText::FromString(XWExploration::Describe(*W, *Site));
			const float Hp = XWExploration::GetGuardianHealth(*W, *Site);
			const FText State = Site->bDone ? T(TEXT("UI.Explore.Closed")) : Site->Errand != INDEX_NONE ? T(TEXT("UI.Explore.Fighting")) : T(Hp < 0.999f ? TEXT("UI.Explore.GuardHurtNobody") : TEXT("UI.Explore.GuardFresh"));
			AddP(T(TEXT("UI.Tile.Site")), SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SLink).Text(SName).OnClicked(FSimpleDelegate::CreateLambda([Id]() { XWC3Explore::Open(Id); }))]
				+ SVerticalBox::Slot().AutoHeight()[Label(State, Sans(ESize::S), Dim)]);
		}
		for (const FLeafSite& L : W->Exploration.Leaves)
		{
			if (L.Tile != Tile) { continue; }
			TArray<const FLeafSite*> Mine;
			XWExploration::GetLeavesOf(*W, Civ, Mine);
			if (!Mine.Contains(&L)) { break; }
			const FFallenLeafKindDef* Kd = XWExploration::FindLeafKind(L.Kind);
			const int32 Tl2 = L.Tile;
			AddP(T(TEXT("UI.Tile.Site")), SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SLink).Text(FText::FromString(Kd ? Kd->DisplayName : L.Kind.ToString())).OnClicked(FSimpleDelegate::CreateLambda([Tl2]() { XWC3Explore::OpenLeaf(Tl2); }))]
				+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(*FString::Printf(TEXT("UI.Explore.Difficulty.%d"), FMath::Clamp(L.Difficulty, 1, 4))), Sans(ESize::S), Dim)]);
			break;
		}
		// T11 工地
		{
			FText Work = T(TEXT("UI.Tile.NoWork"));
			bool bWork = false;
			for (const FErrand& E : W->Errands.List)
			{
				if (E.Status != EErrandStatus::Active || !XWImprove::IsTileWorkKind(E.Kind) || E.TargetTile != Tile) { continue; }
				const FImprovementDef* Def = XWImprovements::Find(E.Goal);
				const int32 Left = FMath::Max(1, FMath::CeilToInt(static_cast<float>(FMath::Max(0, E.Deadline - W->GetCurrentTurn())) / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear)));
				Work = XWTheme::Fmt(TEXT("UI.Tile.WorkLine"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : E.Goal.ToString()), TEXT("N"), I(Left));
				bWork = true;
				break;
			}
			if (bWork) { AddP(T(TEXT("UI.Tile.Work")), Val(Work)); }
		}
		return People;
	}

	void STileCard::Rebuild()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !W->GetGrid().IsValidIndex(Tile)) { Body->SetContent(SNullWidget::NullWidget); return; }
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		const FCivilizationKnowledge* K = Civ.IsSet() ? W->GetKnowledge(Civ) : nullptr;
		const bool bExplored = !K || K->IsExplored(Tile);
		const bool bVisible = !K || K->IsVisible(Tile);
		const bool bFull = bOmni || XWYogAbilities::IsPresentAt(*W, Tile);
		auto Close = []() { XWC3Tile::Close(); };

		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
		auto Frame = [this, bFull, Close](const TSharedRef<SWidget>& Inner)
		{
			Body->SetContent(
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bFull ? GodLight : Ink)).Padding(bFull ? 2.f : 1.5f)
					[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(XWTheme::Panel)).Padding(FMargin(16.f, 12.f, 16.f, 12.f))[Inner]]]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -12.f, -12.f, 0.f))[SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)[CloseButton(FSimpleDelegate::CreateLambda(Close))]]);
		};
		if (!bExplored)
		{
			Frame(Label(T(TEXT("UI.Tile.Unexplored")), Kai(ESize::L, true), Dim));
			return;
		}
		// 不在视野：地面读本国的认知地图
		const FTile& Tl = bVisible || !K ? W->GetMap().GetTile(Tile) : K->GetBelievedMap().GetTile(Tile);
		const FLandmarkDef* Lm = XWLandmarks::FindAt(bVisible || !K ? W->GetMap() : K->GetBelievedMap(), Tile);
		const FCivilization* MyCiv = W->GetEntities().FindCivilization(Civ);
		const FCivilizationProgress* Progress = MyCiv ? &MyCiv->Progress : nullptr;

		// T1 卡头
		FText Name = Lm ? FText::FromString(Lm->DisplayName)
			: Tl.Feature != EFeatureType::None ? FText::Format(FText::FromString(TEXT("{0} · {1}")), FText::FromString(GetTerrainName(Tl.Terrain)), FText::FromString(GetFeatureName(Tl.Feature)))
			: FText::FromString(GetTerrainName(Tl.Terrain));
		FText Sub = Lm ? XWTheme::Fmt(TEXT("UI.Tile.LandmarkSub"), TEXT("Class"), FText::FromString(GetLandmarkClassName(Lm->Class)), TEXT("N"), I(Lm->TileCount), TEXT("Where"), Where(*W, Tile, Civ)) : Where(*W, Tile, Civ);
		Card->AddSlot().AutoHeight()[Label(Name, Kai(ESize::ExtraLarge, true), Cream)];
		Card->AddSlot().AutoHeight()[Label(Sub, Sans(ESize::S), Dim, true, 300.f)];

		// 地面
		TSharedRef<SVerticalBox> Ground = GroundRows(W, Tile, Civ, K, Tl, Lm, Progress, bVisible);

		// 人与事
		TSharedRef<SVerticalBox> People = PeopleRows(W, Tile, Civ, bVisible, bFull);

		Card->AddSlot().AutoHeight()[Group(T(TEXT("UI.Tile.GroupGround")), Ground)];
		if (People->NumSlots() > 0) { Card->AddSlot().AutoHeight()[Group(T(TEXT("UI.Tile.GroupPeople")), People)]; }
		// T12 卡底
		FText Foot;
		if (bFull) { Foot = T(TEXT("UI.Tile.FootFull")); }
		else if (!bVisible && K)
		{
			const int32 Seen = K->GetLastKnownOccupant(Tile).LastSeenTurn;
			if (Seen >= 0) { Foot = XWTheme::Fmt(TEXT("UI.Tile.FootSeen"), TEXT("N"), I(YearOf(*W, Seen))); }
		}
		if (!Foot.IsEmpty())
		{
			TSharedRef<SWidget> F = Label(Foot, Kai(ESize::S), bFull ? GodText : Dim, true, 300.f);
			Card->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[bFull ? WithTip(F, [](int32) { FTipContent C; C.Title = XWText::Get(TEXT("UI.Tile.OmniTitle")); C.bTitleGod = true; C.Rows.Add(Label(XWText::Get(TEXT("UI.Tile.OmniTip")), Sans(ESize::M), XWTheme::Text, true, 280.f)); return C; }) : F];
		}
		Frame(Card);
	}
}

namespace XWC3Tile
{
	using namespace XWC3TileImpl;

	void Open(int32 Tile, bool bOmniPreview)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		Close();
		TSharedRef<STileCard> S = SNew(STileCard);
		S->Tile = Tile;
		S->bOmni = bOmniPreview;
		S->Rebuild();
		STileCard::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Card, S, /*bDim*/ false);
	}

	void Close()
	{
		if (STileCard::Live().IsValid())
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
			STileCard::Live().Reset();
		}
	}
}
