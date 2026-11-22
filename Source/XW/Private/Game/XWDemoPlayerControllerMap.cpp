// Copyright Epic Games, Inc. All Rights Reserved.

// 局内控制器：地图上的事——选格、选首都、事件队列、选人与移动、失败画面、交战、横幅与飘字、透镜、地图文字（代码规范 B1 从 XWDemoPlayerController.cpp 拆出）

#include "Game/XWDemoPlayerController.h"
#include "UI/C3/SXWHud.h"
#include "UI/C3/SXWNoticeCard.h"
#include "UI/C3/SXWStoryPage.h"
#include "Render/XWLambLook.h"
#include "World/BattleState.h"
#include "World/SignatureSkills.h"
#include "World/Spatial.h"

#include "World/Chronicle.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "Story/StoryEngine.h"
#include "Progress/UnlockTexts.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

#include "Game/XWDemoGameMode.h"
#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "Core/XWText.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "Render/XWMapCameraPawn.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "Progress/ProgressTree.h"
#include "UI/SXWTileYieldLayer.h"
#include "UI/SXWTileResourceLayer.h"
#include "UI/SXWTileHighlightLayer.h"
#include "World/PlayerEvents.h"
#include "World/MoveOrders.h"
#include "World/Commands.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "UI/SXWMapLabelLayer.h"
#include "Entity/DistrictRegistry.h"
#include "World/WorldEvents.h"
#include "Vision/CivilizationKnowledge.h"
#include "Entity/PersonTemplate.h"
#include "Entity/PersonTypes.h"
#include "Entity/EntityRegistry.h"
#include "Engine/UserInterfaceSettings.h"
#include "Entity/CityRegistry.h"
#include "World/CivilizationBirth.h"
#include "World/ResourceTypes.h"
#include "World/YieldTypes.h"
#include "World/YogStart.h"
#include "Progress/CivilizationProgress.h"
#include "Core/XWData.h"
#include "UI/XWMapHighlights.h"
#include "Render/XWMapRenderer.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "UI/XWStyle.h"
#include "World/Captives.h"
#include "UI/SXWVoiceBubbles.h"
#include "World/YogAbilities.h"
#include "World/Family.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/XWC3Shell.h"
#include "UI/C3/SXWNewGamePage.h"
#include "UI/C3/SXWEnding.h"
#include "UI/C3/XWC3Wizard.h"
#include "UI/C3/XWC3Stars.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "World/Observation.h"
#include "Game/XWGameLog.h"

// ---------------------------------------------------------------------------
// 鼠标选格（玩家介入 A-4b）
// ---------------------------------------------------------------------------

int32 AXWDemoPlayerController::PickTileAtScreen(const FVector2D& ScreenPx) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
	FVector Origin, Direction;
	// 鱼眼（画风重做）：屏幕上看到的点是渲染图里另一点，先换回去再反投影
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	const FVector2D Px = XWFisheye::DisplayToRender(ScreenPx, FVector2D(SizeX, SizeY));
	if (!Renderer || !DeprojectScreenPositionToWorld(Px.X, Px.Y, Origin, Direction)) { return INDEX_NONE; }
	return Renderer->PickTile(Origin, Direction);
}

bool AXWDemoPlayerController::IsCursorOverMap() const
{
	return FSlateApplication::IsInitialized() && IsScreenPointOverMap(FSlateApplication::Get().GetCursorPos());
}

bool AXWDemoPlayerController::IsScreenPointOverMap(const FVector2D& AbsolutePos) const
{
	if (!FSlateApplication::IsInitialized()) { return false; }
	FSlateApplication& App = FSlateApplication::Get();
	const FWidgetPath Path = App.LocateWindowUnderMouse(AbsolutePos, App.GetInteractiveTopLevelWindows(), /*bIgnoreEnabledStatus*/ true);
	if (!Path.IsValid() || !GEngine || !GEngine->GameViewport) { return false; }
	// 最里面一层接鼠标的控件就是游戏视口本身 = 鼠标在地图上；视口里任何接鼠标的界面（面板、按钮，或忘了设穿透的整屏层）盖着 = 不在
	const TSharedPtr<SViewport> Viewport = GEngine->GameViewport->GetGameViewportWidget();
	return Viewport.IsValid() && Path.GetLastWidget() == Viewport.ToSharedRef();
}

int32 AXWDemoPlayerController::SimulatePointer(const FVector2D& ScreenPx, bool bClick)
{
	if (!MapHighlights.IsValid()) { return INDEX_NONE; }
	const int32 Tile = PickTileAtScreen(ScreenPx);
	MapHighlights->Hover = Tile;
	float MouseX = 0.0f, MouseY = 0.0f;
	GetMousePosition(MouseX, MouseY);
	bSimulatedPointer = true;
	SimulatedFromMouse = FVector2D(MouseX, MouseY);
	if (bClick)
	{
		MapHighlights->Selected = Tile;
		if (Tile != INDEX_NONE) { OnTileClicked.Broadcast(Tile); }
	}
	return Tile;
}

FString AXWDemoPlayerController::DescribePointerAt(const FVector2D* ViewportPx) const
{
	FString Out = FString::Printf(TEXT("Pick-blocking switches: notice %d / story %d / menu %d / right button held %d / mouse shown %d | choosing capital %d"),
		bNoticeOpen, bStoryOpen, bPauseMenuOpen, IsInputKeyDown(EKeys::RightMouseButton), (bool)bShowMouseCursor, bCapitalPicking);
	if (!FSlateApplication::IsInitialized()) { return Out; }
	FSlateApplication& App = FSlateApplication::Get();
	FVector2D Abs = App.GetCursorPos();
	if (ViewportPx && GEngine && GEngine->GameViewport)
	{
		if (const TSharedPtr<SViewport> Viewport = GEngine->GameViewport->GetGameViewportWidget())
		{
			Abs = FVector2D(Viewport->GetTickSpaceGeometry().LocalToAbsolute(FVector2f(*ViewportPx)));
		}
	}
	const FWidgetPath Path = App.LocateWindowUnderMouse(Abs, App.GetInteractiveTopLevelWindows(), /*bIgnoreEnabledStatus*/ true);
	TArray<FString> Types;
	for (int32 I = 0; I < Path.Widgets.Num(); ++I) { Types.Add(Path.Widgets[I].Widget->GetType().ToString()); }
	Out += FString::Printf(TEXT("\n  point (%.0f, %.0f): %s\n  counts as on the map: %s"), Abs.X, Abs.Y,
		Types.Num() > 0 ? *FString::Join(Types, TEXT(" > ")) : TEXT("(no widget)"), IsScreenPointOverMap(Abs) ? TEXT("yes") : TEXT("no"));
	return Out;
}

void AXWDemoPlayerController::UpdateMapPointer()
{
	if (!MapHighlights.IsValid()) { return; }
	const int32 Before = MapHighlights->Hover;
	// 弹窗、剧情、菜单开着，转镜头（右键）时，或鼠标在界面面板上：不拾取
	float MouseX = 0.0f, MouseY = 0.0f;
	if (bSimulatedPointer)   // 开发命令设的悬停：真鼠标没动就留着
	{
		float NowX = 0.0f, NowY = 0.0f;
		GetMousePosition(NowX, NowY);
		if (FVector2D(NowX, NowY).Equals(SimulatedFromMouse, 1.0)) { return; }
		bSimulatedPointer = false;
	}
	const bool bBlocked = bNoticeOpen || bStoryOpen || bPauseMenuOpen || IsInputKeyDown(EKeys::RightMouseButton) || !bShowMouseCursor;
	if (bBlocked || !GetMousePosition(MouseX, MouseY) || !IsCursorOverMap())
	{
		MapHighlights->Hover = INDEX_NONE;
		// 左键穿过界面落到了视口上，却没算在地图上（点在面板空白处也会这样）：整屏控件忘了设穿透时靠这行查
		if (!bBlocked && WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			UE_LOG(LogXW, Log, TEXT("[XW.Tile] Left click landed on the viewport but not on the map: %s"), *DescribePointerAt(nullptr));
		}
	}
	else
	{
		MapHighlights->Hover = PickTileAtScreen(FVector2D(MouseX, MouseY));
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton))   // 左键：选中这一格并广播；点到地图外清掉选中
		{
			MapHighlights->Selected = MapHighlights->Hover;
			if (MapHighlights->Hover != INDEX_NONE) { OnTileClicked.Broadcast(MapHighlights->Hover); }
		}
	}
	if (bLogHoverTile && MapHighlights->Hover != Before)
	{
		UE_LOG(LogXW, Display, TEXT("[XW.Tile] Under cursor: %d"), MapHighlights->Hover);
	}
}

// ---------------------------------------------------------------------------
// 选首都（玩家介入 A-4c）
// ---------------------------------------------------------------------------

namespace
{
	/** 开拓者透镜分 5 档：暗红 → 橙 → 黄 → 浅绿 → 绿（用户 2026-10-09 定甲），半透明 */
	const FLinearColor CapitalBands[5] =
	{
		FLinearColor::FromSRGBColor(FColor(0x8B, 0x2A, 0x1E, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0xD0, 0x7A, 0x2A, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0xE0, 0xC0, 0x40, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0x9B, 0xCF, 0x5A, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0x3F, 0xA3, 0x4D, 0x78)),
	};
}

AXWDemoPlayerController::FCapitalTileInfo AXWDemoPlayerController::DescribeTileForCapital(int32 Tile) const
{
	FCapitalTileInfo Info;
	Info.Tile = Tile;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return Info; }
	const FTile& T = World->GetMap().GetTile(Tile);
	TArray<FString> Terrain = { GetTerrainName(T.Terrain), GetElevationName(T.Elevation) };
	if (T.Feature != EFeatureType::None) { Terrain.Add(GetFeatureName(T.Feature)); }
	Info.Terrain = FString::Join(Terrain, TEXT(" · "));
	static const FCivilizationProgress NoProgress;   // 还没有文明：要研究才看得见的资源当作没有
	Info.Yields = XWData::FormatYields(FYieldTable::GetPlaceholder().ComputeTileYields(World->GetMap(), Tile, &NoProgress));
	if (T.Resource.IsValid())
	{
		const FResourceDefinition* Def = XWResources::Find(T.Resource);
		if (Def && XWResources::IsVisibleTo(*Def, &NoProgress)) { Info.Resource = Def->DisplayName; }
	}
	TArray<FString> Water;
	if (FCityRegistry::HasFreshWaterAt(Tile, World->GetMap(), World->GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.FreshWater"))); }
	if (FCityRegistry::IsCoastalAt(Tile, World->GetMap(), World->GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.Coastal"))); }
	Info.Water = FString::Join(Water, *XWText::Str(TEXT("Common.ListSep")));
	Info.WhyNot = XWYogStart::WhyNotSite(*World, Tile);
	if (Info.WhyNot.IsEmpty()) { Info.Score = XWCivBirth::ScoreCitySite(Tile, *World); }
	Info.Rank = CapitalSites.IndexOfByKey(Tile) + 1;
	return Info;
}

void AXWDemoPlayerController::FocusCameraOnTile(int32 Tile)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
	AXWMapCameraPawn* Camera = Cast<AXWMapCameraPawn>(GetPawn());
	if (!Renderer || !Camera || Tile == INDEX_NONE) { return; }
	Camera->SetFocusLocation(Renderer->GetTileWorldLocation(Tile, Renderer->GetLastMapWidth(), Renderer->GetLastMapHeight()));
}

void AXWDemoPlayerController::FocusNextCapitalSite()
{
	if (CapitalSites.Num() == 0) { return; }
	CapitalSiteCursor = CapitalSiteCursor % CapitalSites.Num();
	FocusCameraOnTile(CapitalSites[CapitalSiteCursor]);
	++CapitalSiteCursor;
}

void AXWDemoPlayerController::BeginCapitalPick()
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapHighlights.IsValid() || !GEngine || !GEngine->GameViewport) { return; }
	bCapitalPicking = true;

	// 透镜：只亮 5 处候选城址各半径 `CandidateSight` 的那几片（2.0 落地 B1-3，世界构造第六、七节），里面能建首都的格按城址分分 5 档，不能建的不上色
	XWYogStart::RecommendSites(*World, World->YogStartParams.RecommendedSites, CapitalSites);
	TSet<int32> Lit;
	XWYogStart::GetCandidateAreas(*World, CapitalSites, Lit);
	struct FScored { int32 Tile; float Score; };
	TArray<FScored> Scored;
	for (int32 Tile : Lit)
	{
		if (XWYogStart::WhyNotSite(*World, Tile).IsEmpty()) { Scored.Add({ Tile, XWCivBirth::ScoreCitySite(Tile, *World) }); }
	}
	Scored.Sort([](const FScored& A, const FScored& B) { return A.Score != B.Score ? A.Score < B.Score : A.Tile < B.Tile; });
	MapHighlights->TileFills.Reset();
	for (int32 I = 0; I < Scored.Num(); ++I) { MapHighlights->TileFills.Add(Scored[I].Tile, CapitalBands[FMath::Min(4, I * 5 / FMath::Max(1, Scored.Num()))]); }

	// 推荐城址：金色描边 + 名次
	MapHighlights->Markers.Reset();
	for (int32 I = 0; I < CapitalSites.Num(); ++I)
	{
		FXWHighlightMarker& M = MapHighlights->Markers.AddDefaulted_GetRef();
		M.Tile = CapitalSites[I];
		M.Label = FString::FromInt(I + 1);
		M.Color = XWHighlightColors::Selected;
	}
	CapitalSiteCursor = 0;
	FocusNextCapitalSite();   // 镜头先对到第 1 处

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	CapitalPickedTile = INDEX_NONE;
	CapitalClickHandle = OnTileClicked.AddUObject(this, &AXWDemoPlayerController::OnCapitalTileClicked);
	PlayStory(TEXT("Advisor.PickCapital"));   // 犹格说一句（新手指引关着就不说）
	{
		// C3 第 24 步（24-12 甲）：说明、候选卡、键位是 C3 的一层；地图上的亮片与标号在这里
		FXWC3CapitalHost C3;
		C3.GetSites = [WeakThis](TArray<FXWC3CapitalSite>& Out)
		{
			if (!WeakThis.IsValid()) { return; }
			for (int32 I = 0; I < WeakThis->CapitalSites.Num(); ++I)
			{
				const FCapitalTileInfo Info = WeakThis->DescribeTileForCapital(WeakThis->CapitalSites[I]);
				FXWC3CapitalSite S;
				S.Tile = WeakThis->CapitalSites[I]; S.Rank = I + 1; S.Score = Info.Score;
				S.Terrain = Info.Terrain; S.Yields = Info.Yields; S.Resource = Info.Resource; S.Water = Info.Water;
				Out.Add(S);
			}
		};
		C3.WhyNot = [WeakThis](int32 Tile, const FString& Name) -> FString
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return FString(TEXT("-")); }
			if (Name.IsEmpty()) { return XWText::Str(TEXT("UI.Capital.NeedName")); }
			const EYogStartResult R = XWYogStart::CheckFound(*W, Tile, Name);
			return R == EYogStartResult::Ok ? FString() : FString(GetYogStartResultName(R));
		};
		C3.SuggestName = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M && M->GetSimWorld() ? XWYogStart::SuggestCityName(*M->GetSimWorld()) : FString(); };
		C3.Found = [WeakThis](int32 Tile, const FString& Name)
		{
			AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const EYogStartResult R = M ? M->FoundYogCapital(Tile, Name) : EYogStartResult::NoCivilization;
			if (R != EYogStartResult::Ok && WeakThis.IsValid()) { WeakThis->ShowToast(FText::FromString(GetYogStartResultName(R)), true); }
		};
		C3.Focus = [WeakThis](int32 Tile) { if (WeakThis.IsValid()) { WeakThis->FocusCameraOnTile(Tile); if (WeakThis->MapHighlights.IsValid()) { WeakThis->MapHighlights->Selected = Tile; } } };
		C3.BackToSetup = [WeakThis]()   // 24-6 甲：照「新游戏」的路子重开开局设置，参数留着
		{
			if (!WeakThis.IsValid()) { return; }
			WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]()
			{
				if (!WeakThis.IsValid()) { return; }
				if (UXWSessionSubsystem* Session = WeakThis->GetGameInstance() ? WeakThis->GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr) { Session->RequestSetup(); }
				UGameplayStatics::OpenLevel(WeakThis.Get(), FName(XWMaps::Game));
			});
		};
		XWC3Capital::Begin(C3);
	}
	UE_LOG(LogXW, Display, TEXT("[XW.DemoPlayerController] Choose capital: %d buildable tiles, %d recommended"), Scored.Num(), CapitalSites.Num());
}

void AXWDemoPlayerController::EndCapitalPick()
{
	if (!bCapitalPicking) { return; }
	bCapitalPicking = false;
	XWC3Capital::End();   // C3 第 24 步
	CapitalPickedTile = INDEX_NONE;
	OnTileClicked.Remove(CapitalClickHandle);
	if (MapHighlights.IsValid())
	{
		MapHighlights->TileFills.Reset();
		MapHighlights->Markers.Reset();
		MapHighlights->Selected = INDEX_NONE;
	}
	CapitalSites.Reset();
	ApplyLens();   // 透镜（E-1）
}

void AXWDemoPlayerController::OnCapitalTileClicked(int32 Tile)
{
	if (!bCapitalPicking || !GEngine || !GEngine->GameViewport) { return; }
	// C3 第 24 步：只有候选出卡；别的格提示不能建的原因
	if (XWC3Capital::OnTileClicked(Tile)) { CapitalPickedTile = Tile; return; }
	const FCapitalTileInfo Info = DescribeTileForCapital(Tile);
	ShowToast(FText::FromString(Info.WhyNot.IsEmpty() ? XWText::Str(TEXT("Capital.OnlyCandidates")) : Info.WhyNot), true);
}

void AXWDemoPlayerController::ConfirmCapitalForDev(const FString& Name)
{
	// 开发命令：在上一次左键出卡的那处候选建都（同候选卡的「在此建都」）
	if (!bCapitalPicking || CapitalPickedTile == INDEX_NONE) { return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const int32 At = CapitalPickedTile;
	const FString Use = Name.IsEmpty() && Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : Name;
	const EYogStartResult Result = Mode ? Mode->FoundYogCapital(At, Use) : EYogStartResult::NoCivilization;
	if (Result != EYogStartResult::Ok) { ShowToast(FText::FromString(GetYogStartResultName(Result)), true); }
}

void AXWDemoPlayerController::TickCapitalPick()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const bool bNeed = Mode && Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Capital;
	if (!bCapitalPicking)
	{
		if (bNeed && !bStoryOpen && !bNoticeOpen && StoryQueue.Num() == 0) { BeginCapitalPick(); }   // 开场播完再进
		return;
	}
	if (!bNeed) { EndCapitalPick(); return; }   // 建好了（或开发命令建的）
	if (XWC3Capital::IsActive())   // C3 第 24 步：数字键 1 ~ 5 切换候选
	{
		const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		for (int32 I = 0; I < 5; ++I) { if (WasInputKeyJustPressed(Digits[I])) { XWC3Capital::ShowSite(I); } }
	}
}

// ---------------------------------------------------------------------------
// 事件队列（玩家介入 A-5）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::CollectPlayerEvents(TArray<FPlayerEvent>& Out) const
{
	Out.Reset();
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	// 开局两步在表现层
	if (Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Capital) { Out.Add(XWPlayerEvents::Make(TEXT("YogCapital"), FString())); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	if (Yog.IsSet())
	{
		TArray<FPlayerEvent> FromWorld;
		XWPlayerEvents::Collect(*World, Yog, FromWorld);
		Out.Append(FromWorld);
	}
	Out.StableSort([](const FPlayerEvent& A, const FPlayerEvent& B) { return A.bBlocking && !B.bBlocking; });
}

void AXWDemoPlayerController::GoToEvent(const FPlayerEvent& Event)
{
	if (Event.Tile != INDEX_NONE) { FocusCameraOnTile(Event.Tile); }
	if (Event.Kind == TEXT("Story")) { ShowAwaitingStories(); }                         // 剧情：再弹出来
	else if ((Event.Kind == TEXT("Idle") || Event.Kind == TEXT("Downed")) && Event.Person.IsSet()) { SelectPerson(Event.Person); }   // 轮到出手（A-6b）、有人没命令（A-7c）、自己人倒下（B-d）：选中他
	else if ((Event.Kind == TEXT("Starving") || Event.Kind == TEXT("Production")) && Event.City.IsSet()) { SelectCity(Event.City); }   // 饿肚子（B-d）、生产队列空了（A-8a）：选中那座城
	else if (Event.Kind == TEXT("Research")) { XWC3Stars::Open(); }   // 研究空了：打开星位图（C3 第 18 步）
	else if (Event.Kind == TEXT("YogCapital") && bCapitalPicking) { FocusNextCapitalSite(); }   // 选首都：镜头对到推荐城址
	ShowToast(FText::FromString(Event.Text));
}

void AXWDemoPlayerController::PressTurnButton()
{
	AXWDemoGameMode* Mode = GetDemoMode();
	if (!Mode) { return; }
	if (Mode->IsModelThinking())
	{
		ShowToast(XWText::Get(TEXT("Demo.OthersActingWait")));
		return;
	}
	TArray<FPlayerEvent> Events;
	CollectPlayerEvents(Events);
	CachedEventsAt = -1.0;
	if (Mode->IsYogStartPending() && Events.Num() > 0 && Events[0].bBlocking)   // 2.0 Z2：只有开局挡人，之后托管替玩家办
	{
		GoToEvent(Events[0]);
		return;
	}
	if (XWC3Hud::IsOpen()) { XWC3Hud::PressEndYear(); return; }   // C3 10b：结束这一年（有突发不走、该开临世出进入提醒）
	Mode->StepTurn();
}

// ---------------------------------------------------------------------------
// 选人与移动（玩家介入 A-6a）
// ---------------------------------------------------------------------------

namespace
{
	const FName MoveRangeId(TEXT("MoveRange"));
}

FPersonHandle AXWDemoPlayerController::FindOwnPersonAt(int32 Tile) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return FPersonHandle(); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* P = World->GetEntities().FindPerson(H);
		if (P && Yog.IsSet() && P->Civilization == Yog && P->IsOnMap() && P->IsStanding()) { return H; }
	}
	return FPersonHandle();
}

void AXWDemoPlayerController::SelectPerson(FPersonHandle Person)
{
	SelectedPerson = Person;
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();
}

uint32 AXWDemoPlayerController::GetPanelStamp() const
{
	// 世界只经指令层改（C0-08）：回合 + 指令条数就能看出世界变没变；大模型答回来补跑规则时看「在不在答」
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	uint32 H = World ? HashCombine(GetTypeHash(World->GetCurrentTurn()), GetTypeHash(World->CommandLog.Num())) : 0;
	H = HashCombine(H, GetTypeHash(Mode && Mode->IsModelThinking()));
	// 界面这一头：选中的人与城、开着的透镜
	H = HashCombine(H, GetTypeHash(SelectedPerson));
	H = HashCombine(H, GetTypeHash(MapLabels.IsValid() ? MapLabels->SelectedCity : FCityHandle()));
	H = HashCombine(H, GetTypeHash((uint8)Lens));
	return H;
}

// ---------------------------------------------------------------------------
// 失败画面（玩家介入 E-9）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenGameOver(bool bAwakening)
{
	// C3 第 25 步（25-9 甲）：新结局页；bAwakening 不再分画面
	(void)bAwakening;
	if (bGameOverOpen) { return; }
	bGameOverOpen = true;
	RegisterShellHost();   // 结局页的读档、返回主菜单走外壳宿主
	XWC3Ending::Open(NAME_None, false);
}

void AXWDemoPlayerController::RefreshSelectionHighlights()
{
	if (!MapHighlights.IsValid()) { return; }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	const FCity* InCity = P && !P->IsOnMap() ? World->GetCities().Find(World->GetCities().GetCityOf(SelectedPerson)) : nullptr;
	if ((InCity && InCity->Civilization == XWYogStart::FindYogCivilization(*World)) || (P && !P->bProtagonist && !XWCommand::IsGranted(*World, SelectedPerson) && P->IsOnMap()))   // 本国城里的人（E-6a）、主角以外的人（L9c 只控主角：只看、能派遣）：保持选中，地图上的范围、路线都收掉
	{
		MapHighlights->Selected = INDEX_NONE;
		MapHighlights->ClearRange(MoveRangeId);
		MapHighlights->ClearRange(FName(TEXT("AttackRange")));
		MapHighlights->ClearRange(FName(TEXT("BattleZone")));
		MapHighlights->Path = FXWHighlightPath();
		return;
	}
	if (!P || !P->IsOnMap() || !P->IsStanding())   // 选中的人不在了、出了本国的城、倒下了：取消
	{
		if (SelectedPerson.IsSet()) { MapHighlights->Selected = INDEX_NONE; }
		SelectedPerson = FPersonHandle();
		MapHighlights->ClearRange(MoveRangeId);
		MapHighlights->ClearRange(FName(TEXT("AttackRange")));
		MapHighlights->ClearRange(FName(TEXT("BattleZone")));
		MapHighlights->Path = FXWHighlightPath();
		return;
	}
	MapHighlights->Selected = P->TileIndex;
	// 这回合走得到的格：和「移动」令同一套检查，一格格试（只试移动力够得着的那一圈）
	TArray<int32> Reach;
	if (P->MovementLeft > 0.0f)
	{
		TArray<int32> Disk;
		World->GetGrid().GetSpiral(P->TileIndex, FMath::CeilToInt(P->MovementLeft) + 1, Disk);
		FXWCommand Probe;
		Probe.Verb = ECommandVerb::Move;
		Probe.Issuer = SelectedPerson;
		for (int32 Tile : Disk)
		{
			if (Tile == P->TileIndex || !World->GetGrid().IsValidIndex(Tile)) { continue; }
			Probe.Tile = Tile;
			if (XWCommand::Check(*World, Probe).bOk) { Reach.Add(Tile); }
		}
	}
	if (Reach.Num() > 0) { MapHighlights->SetRange(MoveRangeId, Reach, XWHighlightColors::Move); }
	else { MapHighlights->ClearRange(MoveRangeId); }
	RefreshBattleHighlights(*World, *P);   // 攻击范围、交战区域（A-6b）
	SelectionRefreshedAt = FPlatformTime::Seconds();
}

void AXWDemoPlayerController::UpdatePathPreview()
{
	if (!MapHighlights.IsValid()) { return; }
	const int32 Hover = MapHighlights->Hover;
	if (!SelectedPerson.IsSet() || Hover == INDEX_NONE || bCapitalPicking)
	{
		MapHighlights->Path = FXWHighlightPath();
		PathPreviewTile = INDEX_NONE;
		return;
	}
	if (Hover == PathPreviewTile) { return; }
	PathPreviewTile = Hover;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	FXWHighlightPath Path;
	if (!P || Hover == P->TileIndex || IsEnemyTargetTile(Hover)) { MapHighlights->Path = Path; return; }   // 停在敌人上只出战斗预览（A-6 验收用户定甲）
	const FMovePlan Plan = XWMoveOrders::Plan(*World, SelectedPerson, Hover);
	if (!Plan.bOk)   // 走不到：目标格画红、写原因
	{
		Path.Tiles = { Hover };
		Path.Labels = { FString() };
		Path.Color = XWHighlightColors::Attack;
		Path.Note = Plan.WhyNot;
		MapHighlights->Path = Path;
		return;
	}
	Path.Tiles = Plan.Tiles;
	Path.Color = XWHighlightColors::Move;
	Path.Labels.Init(FString(), Plan.Tiles.Num());
	for (int32 I = 1; I < Plan.Tiles.Num(); ++I)   // 每回合走到的那一格标回合数
	{
		const bool bTurnEnd = I == Plan.Tiles.Num() - 1 || Plan.TurnOf[I + 1] != Plan.TurnOf[I];
		if (bTurnEnd) { Path.Labels[I] = FString::FromInt(Plan.TurnOf[I]); }
	}
	if (Plan.ZocStop != INDEX_NONE)
	{
		FString& L = Path.Labels[Plan.ZocStop];
		L = L.IsEmpty() ? XWText::Str(TEXT("Demo.StopHere")) : L + TEXT(" · ") + XWText::Str(TEXT("Demo.StopHere"));
	}
	MapHighlights->Path = Path;
}

bool AXWDemoPlayerController::IsEnemyTargetTile(int32 Tile) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* Me = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!Me || Tile == INDEX_NONE) { return false; }
	for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* O = World->GetEntities().FindPerson(H);
		if (O && O->IsStanding() && XWRelations::AreHostile(*World, *Me, *O)) { return true; }
	}
	const FCityHandle CityHandle = World->GetCities().GetTileOwner(Tile);
	const FCity* City = World->GetCities().Find(CityHandle);
	return City && City->CenterTile == Tile && XWCityDefense::IsHostileTo(*World, SelectedPerson, CityHandle);
}

FCommandResult AXWDemoPlayerController::OrderSelectedTo(int32 Tile)
{
	FCommandResult Result;
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!P) { Result.Text = XWText::Str(TEXT("Demo.NoSelection")); return Result; }
	if (!P->bProtagonist && !XWCommand::IsGranted(*World, SelectedPerson))   // 只控主角与神授的人（L9c 神授）：别人右键不给走路、攻击
	{
		Result.Code = TEXT("UseDispatch");
		Result.Text = XWText::Str(TEXT("Command.UseDispatch"));
		ShowToast(FText::FromString(Result.Text), true);
		return Result;
	}
	// 格上是敌人或敌城的市中心：「攻击」（A-6b）；射程外不自动凑过去，提示原因（用户 2026-10-09 定甲）
	const bool bEnemy = IsEnemyTargetTile(Tile);
	// 这回合走得到：「移动」；到不了：「前往」（跨回合，A-6a 用户定甲）
	FXWCommand C;
	C.Issuer = SelectedPerson;
	C.Tile = Tile;
	C.Verb = bEnemy ? ECommandVerb::Attack : ECommandVerb::Move;
	if (!bEnemy && !XWCommand::Check(*World, C).bOk) { C.Verb = ECommandVerb::GoTo; }
	Result = Mode->IssuePlayerCommand(C, P->Civilization);
	if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
	Mode->RefreshViewForDev();
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();
	return Result;
}

void AXWDemoPlayerController::OnMapTileClicked(int32 Tile)
{
	if (bCapitalPicking) { return; }   // 选首都时左键归选首都（A-4c）
	// 点到的格子动一下（地图美术重做 R-8：枝叶沙沙、窗亮起来、水起涟漪、神迹醒过来），神迹浮出低语
	if (AXWDemoGameMode* FxMode = GetDemoMode())
	{
		if (AXWMapRenderer* FxRenderer = FxMode->GetMapRenderer())
		{
			FVector At;
			const FString Whisper = FxRenderer->ReactTile(Tile, At);
			if (!Whisper.IsEmpty())
			{
				WhisperText = FText::FromString(Whisper);
				WhisperAt = At;
				WhisperStart = FPlatformTime::Seconds();
			}
		}
	}
	// 点横幅或市中心格：选城（A-6c）
	FCityHandle City = FindBannerAtMouse();
	if (!City.IsSet())
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		const FCity* C = World ? World->GetCities().Find(World->GetCities().GetTileOwner(Tile)) : nullptr;
		if (C && C->CenterTile == Tile) { City = World->GetCities().GetTileOwner(Tile); }
	}
	if (City.IsSet())
	{
		SelectCity(City);
		// 左键城名牌：本国的城开城市面板，别国的城开外交（第 97 问乙 b）；瞄权能、选片时左键归权能
		if (XWC3Hud::IsOpen() && !XWC3Hud::IsAiming() && FindBannerAtMouse() == City)
		{
			const AXWDemoGameMode* Mode = GetDemoMode();
			const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
			const FCity* C = World ? World->GetCities().Find(City) : nullptr;
			if (C && C->Civilization.IsSet())
			{
				if (C->Civilization == XWYogStart::FindYogCivilization(*World)) { XWC3City::Open(City); }
				else { XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Nations, C->Civilization); }
			}
		}
		return;
	}
	SelectCity(FCityHandle());
	SelectPerson(FindOwnPersonAt(Tile));   // 点到自己人就选他；点别处取消
}

void AXWDemoPlayerController::TickUnitControl(float DeltaTime)
{
	// 右键：按下到松开鼠标挪得很少 = 单击（下令）；挪多了是转镜头（A-6a 用户定甲）
	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		RightPressTile = PrevHoverTile;   // 按下前一帧鼠标下那格（按住右键时悬停会被清掉）
		RightDrag = 0.0f;
	}
	if (IsInputKeyDown(EKeys::RightMouseButton))
	{
		float DX = 0.0f, DY = 0.0f;
		GetInputMouseDelta(DX, DY);
		RightDrag += FMath::Abs(DX) + FMath::Abs(DY);
	}
	if (WasInputKeyJustReleased(EKeys::RightMouseButton))
	{
		if (RightDrag < 3.0f && XWC3Hud::IsOpen() && !bCapitalPicking) { XWC3Hud::OnMapRightClick(RightPressTile); }   // C3 第 11 步：常驻层开着时右键出地图菜单（XWC3Menus）、或取消选目标（11-8 甲）
		else if (RightDrag < 3.0f && RightPressTile != INDEX_NONE && SelectedPerson.IsSet() && !bCapitalPicking) { OrderSelectedTo(RightPressTile); }
		RightPressTile = INDEX_NONE;
	}
	if (SelectedPerson.IsSet() && FPlatformTime::Seconds() - SelectionRefreshedAt > 0.5)   // 人走了、回合过了：范围跟着变
	{
		RefreshSelectionHighlights();
		PathPreviewTile = INDEX_NONE;
	}
	UpdatePathPreview();
	if (WasInputKeyJustPressed(EKeys::SpaceBar) && SelectedPerson.IsSet() && !bNoticeOpen && !bStoryOpen && !bPauseMenuOpen) { PassSelected(); }   // 空格：交战里空过，平时待命（A-7c）
	if (!IsInputKeyDown(EKeys::RightMouseButton)) { PrevHoverTile = MapHighlights.IsValid() ? MapHighlights->Hover : INDEX_NONE; }
}

// ---------------------------------------------------------------------------
// 交战（玩家介入 A-6b）
// ---------------------------------------------------------------------------

namespace
{
	const FName AttackRangeId(TEXT("AttackRange"));
	const FName BattleZoneId(TEXT("BattleZone"));
}

void AXWDemoPlayerController::RefreshBattleHighlights(const FXWWorld& World, const FPerson& Me)
{
	// 攻击范围（朱砂）：还有攻击次数，而且不在交战里或正轮到他；射程按断崖距离（格距 + 层差 N ≥ 2 多算 N − 1，第 4 步 4b）
	const bool bInZone = XWBattleState::FindZoneOf(World, SelectedPerson) != INDEX_NONE;
	const bool bCanAct = Me.AttacksLeft > 0 && (!bInZone || XWBattle::IsTurnOf(World, SelectedPerson));
	TArray<int32> Range;
	if (bCanAct)
	{
		const int32 R = XWCombat::GetAttackRange(World, SelectedPerson);
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Me.TileIndex, R, Disk);
		for (int32 Tile : Disk)
		{
			if (Tile == Me.TileIndex || !World.GetGrid().IsValidIndex(Tile)) { continue; }
			if (XWSpatial::GetDistance(World, Me.TileIndex, Tile, ESpatialDistance::Cliff) > R) { continue; }
			Range.Add(Tile);
		}
		// 烙罪祭火坛（第 4 步 4e-2b2）：被点着、在领域范围内的敌人超出射程也打得到
		World.GetEntities().ForEachPerson([&World, &Range, this](FPersonHandle H, const FPerson& P)
		{
			if (P.IsOnMap() && XWCombat::IgniteReachable(World, SelectedPerson, H)) { Range.AddUnique(P.TileIndex); }
		});
	}
	if (Range.Num() > 0) { MapHighlights->SetRange(AttackRangeId, Range, XWHighlightColors::Attack, /*bFill*/ false, 1.6f); }
	else { MapHighlights->ClearRange(AttackRangeId); }

	// 交战区域（米白细轮廓）：交战里的城与人站的格（出手顺序看 C3 第 19 步观战）
	const int32 Z = XWBattleState::FindZoneOf(World, SelectedPerson);
	if (Z != INDEX_NONE)
	{
		const FBattleZone& Zone = World.BattleZones[Z];
		TArray<int32> ZoneTiles;
		for (int32 I = 0; I < Zone.Order.Num(); ++I)
		{
			if (const FCityHandle CityHandle = Zone.CityAt(I); CityHandle.IsSet())
			{
				if (const FCity* City = World.GetCities().Find(CityHandle)) { ZoneTiles.AddUnique(City->CenterTile); }
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
			if (P && P->IsOnMap()) { ZoneTiles.AddUnique(P->TileIndex); }
		}
		MapHighlights->SetRange(BattleZoneId, ZoneTiles, XWHighlightColors::Zone, /*bFill*/ false, 1.4f);
	}
	else { MapHighlights->ClearRange(BattleZoneId); }
}

FCommandResult AXWDemoPlayerController::PassSelected()
{
	FCommandResult Result;
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!P) { Result.Text = XWText::Str(TEXT("Demo.NoSelection")); return Result; }
	FXWCommand C;
	C.Verb = XWBattleState::FindZoneOf(*World, SelectedPerson) != INDEX_NONE ? ECommandVerb::Pass : ECommandVerb::Standby;   // 不在交战就是待命（A-7c）
	C.Issuer = SelectedPerson;
	Result = Mode->IssuePlayerCommand(C, P->Civilization);
	if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
	Mode->RefreshViewForDev();
	RefreshSelectionHighlights();
	return Result;
}

// ---------------------------------------------------------------------------
// 横幅与飘字（玩家介入 A-6c）
// ---------------------------------------------------------------------------

namespace
{
	const FName CityTerritoryId(TEXT("CityTerritory"));
}

void AXWDemoPlayerController::SelectCity(FCityHandle City)
{
	if (!MapLabels.IsValid() || !MapHighlights.IsValid()) { return; }
	MapLabels->SelectedCity = City;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCity* C = World ? World->GetCities().Find(City) : nullptr;
	if (!C) { MapHighlights->ClearRange(CityTerritoryId); return; }
	SelectPerson(FPersonHandle());   // 选城就不选人
	MapHighlights->Selected = C->CenterTile;
	MapHighlights->SetRange(CityTerritoryId, C->OwnedTiles, XWHighlightColors::Selected, /*bFill*/ false, 1.4f);
}

// ---------------------------------------------------------------------------
// 透镜（玩家介入 E-1）
// ---------------------------------------------------------------------------

bool AXWDemoPlayerController::ToggleTileIcons()
{
	if (YieldLayer.IsValid()) { YieldLayer->ToggleShowing(); }
	if (ResourceLayer.IsValid()) { ResourceLayer->ToggleShowing(); }
	return YieldLayer.IsValid() && YieldLayer->IsShowing();
}

void AXWDemoPlayerController::SetLens(EXWLens InLens)
{
	Lens = InLens;
	if (Lens == EXWLens::None) { LensData = FXWLensData(); ClearLensDrawing(); return; }
	RefreshLens(true);
}

void AXWDemoPlayerController::RefreshLens(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	const uint32 Stamp = GetPanelStamp();
	if (!bForce && LensAt >= 0.0 && LensStamp == Stamp) { return; }
	LensAt = Now;
	LensStamp = Stamp;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { LensData = FXWLensData(); ClearLensDrawing(); return; }
	XWLens::Build(*World, Civ, Lens, LensData);
	ApplyLens();
}

void AXWDemoPlayerController::ClearLensDrawing()
{
	if (!MapHighlights.IsValid()) { return; }
	for (const FName& Id : LensRingIds) { MapHighlights->ClearRange(Id); }
	LensRingIds.Reset();
	if (!bCapitalPicking) { MapHighlights->TileFills.Reset(); MapHighlights->Markers.Reset(); }
}

void AXWDemoPlayerController::ApplyLens()
{
	if (!MapHighlights.IsValid() || bCapitalPicking) { return; }   // 选首都自己占着填色
	ClearLensDrawing();
	if (Lens == EXWLens::None) { return; }
	MapHighlights->TileFills = LensData.Fills;
	MapHighlights->Markers = LensData.Markers;
	for (const FXWLensRing& R : LensData.Rings)
	{
		MapHighlights->SetRange(R.Id, R.Tiles, R.Color, /*bFill*/ false, 1.6f);
		LensRingIds.Add(R.Id);
	}
}

FString AXWDemoPlayerController::DescribeLensForDev()
{
	if (Lens != EXWLens::None) { RefreshLens(true); }
	FString S = FString::Printf(TEXT("Lens: %s | filled %d tiles / %d labels / %d rings / %d hover tiles"), GetLensId(Lens), LensData.Fills.Num(), LensData.Markers.Num(), LensData.Rings.Num(), LensData.Hover.Num());
	int32 Shown = 0;
	for (const FXWHighlightMarker& M : LensData.Markers)
	{
		if (++Shown > 12) { break; }
		S += FString::Printf(TEXT("\n  tile %d: %s"), M.Tile, *M.Label);
		if (const TArray<FString>* L = LensData.Hover.Find(M.Tile)) { S += TEXT(" | ") + FString::Join(*L, TEXT("; ")); }
	}
	return S;
}

void AXWDemoPlayerController::TickResearchNotices()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	const bool bNewWorld = World != LastResearchWorld;   // 读档、重开：现有的当看过
	if (bNewWorld) { SeenResearchDone.Reset(); LastResearchWorld = World; }
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(*World);
	for (const FWorldEvent& E : World->RecentEvents)
	{
		if (E.Kind != EWorldEventKind::ResearchDone || !Civ.IsSet() || E.Civ != Civ) { continue; }
		const FString Key = FString::Printf(TEXT("%d|%s"), E.Turn, *E.Id.ToString());
		if (SeenResearchDone.Contains(Key)) { continue; }
		SeenResearchDone.Add(Key);
		if (bNewWorld) { continue; }
		const FProgressNode* Node = World->GetTrees().FindNode(E.Id);
		FXWNoticeArgs Args;
		Args.Subject = Node ? Node->DisplayName : E.Id.ToString();
		Args.Other = XWProgress::DescribeUnlocksLine(*World, E.Id);   // C3 第 18 步（18-1 甲）搬进 XWCore 的说明
		if (!XWC3Hud::IsOpen()) { ShowNotice(TEXT("Notice.ResearchDone"), Args); }   // 研究完成弹卡（用户定甲）；C3 第 21 步：新常驻层开着时不弹（21-2 甲）
	}
}

FCityHandle AXWDemoPlayerController::FindBannerAtMouse() const
{
	if (!MapLabels.IsValid()) { return FCityHandle(); }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || !GetMousePosition(MouseX, MouseY)) { return FCityHandle(); }
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
	const FVector2D Local(MouseX / Dpi, MouseY / Dpi);
	for (const TPair<FCityHandle, FSlateRect>& R : MapLabels->BannerRects)
	{
		if (R.Value.ContainsPoint(Local)) { return R.Key; }
	}
	return FCityHandle();
}

void AXWDemoPlayerController::TickPresenceHighlight()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapHighlights.IsValid()) { return; }
	const int32 Center = World->YogAbilities.PresenceTile;
	if (Center == PresenceLitTile) { return; }
	PresenceLitTile = Center;
	static const FName PresenceId(TEXT("Presence"));
	if (Center == INDEX_NONE) { MapHighlights->ClearRange(PresenceId); return; }
	TArray<int32> Disk, Lit;
	World->GetGrid().GetSpiral(Center, 8, Disk);   // 亲临半径在能力表（现在 3），这里多取一圈再按 `IsPresentAt` 筛
	for (int32 T : Disk) { if (World->GetGrid().IsValidIndex(T) && XWYogAbilities::IsPresentAt(*World, T)) { Lit.Add(T); } }
	MapHighlights->SetRange(PresenceId, Lit, XWHighlightColors::Presence, /*bFill*/ true, 2.4f);
}

void AXWDemoPlayerController::TickMapLabels()
{
	if (!MapLabels.IsValid()) { return; }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	MapLabels->Viewer = XWYogStart::FindYogCivilization(*World);
	MapLabels->Lens = Lens;   // 地上的标照透镜收起（C3 第 26 步 O18）
	const double Now = FPlatformTime::Seconds();
	MapLabels->Floats.RemoveAll([Now](const FXWFloatText& F) { return Now - F.Start > SXWMapLabelLayer::FloatSeconds; });
	// 亲临那一片跟着世界亮、灭（L9a-14）
	if (World != LastLabelWorld) { PresenceLitTile = INDEX_NONE - 1; }   // 读档后重设一次
	TickPresenceHighlight();

	// 世界换了（读档、重开）：现有的事件都当看过，不一下子飘一大片
	const bool bNewWorld = World != LastLabelWorld;
	if (bNewWorld) { SeenEventAmounts.Reset(); LastLabelWorld = World; }
	const FCivilizationKnowledge* Knowledge = MapLabels->Viewer.IsSet() ? World->GetKnowledge(MapLabels->Viewer) : nullptr;
	for (const FWorldEvent& E : World->RecentEvents)
	{
		const bool bHit = E.Kind == EWorldEventKind::Attacked || E.Kind == EWorldEventKind::CityAttacked;
		const bool bDomain = E.Kind == EWorldEventKind::DomainDeployed || E.Kind == EWorldEventKind::DomainRetracted;   // 第 4 步 4e-2a
		if (!bHit && !bDomain && E.Kind != EWorldEventKind::Downed && E.Kind != EWorldEventKind::Executed && E.Kind != EWorldEventKind::Rescued && E.Kind != EWorldEventKind::Evaded) { continue; }
		const FString Key = FString::Printf(TEXT("%d|%d|%s|%s|%s|%s"), E.Turn, (int32)E.Kind, *E.Person.ToString(), *E.Other.ToString(), *E.City.ToString(), *E.Id.ToString());
		const float* Seen = SeenEventAmounts.Find(Key);
		const float Amount = bHit ? E.Amount : 1.0f;
		if (Seen && *Seen >= Amount) { continue; }   // 看过了（挨打合并过的只飘多出来的那部分）
		const float Delta = Amount - (Seen ? *Seen : 0.0f);
		SeenEventAmounts.Add(Key, Amount);
		if (bNewWorld || !Knowledge) { continue; }
		// 在哪一格：人站的格；城防挨打是那座城的市中心
		int32 Tile = INDEX_NONE;
		if (E.Kind == EWorldEventKind::CityAttacked)
		{
			if (const FCity* City = World->GetCities().Find(E.City)) { Tile = City->CenterTile; }
		}
		else if (const FPerson* P = World->GetEntities().FindPerson(E.Person); P && P->IsOnMap()) { Tile = P->TileIndex; }
		if (Tile == INDEX_NONE || !Knowledge->IsVisible(Tile)) { continue; }   // 只飘犹格文明正看得见的（用户 2026-10-09 定甲）
		FXWFloatText& F = MapLabels->Floats.AddDefaulted_GetRef();
		F.Tile = Tile;
		F.Start = Now;
		switch (E.Kind)
		{
		case EWorldEventKind::Downed:   F.Text = XWText::Str(TEXT("Demo.FloatDowned")); F.Color = XWColors::CinnabarHi; break;
		case EWorldEventKind::Executed: F.Text = XWText::Str(TEXT("Demo.FloatExecuted")); F.Color = XWColors::CinnabarHi; break;
		case EWorldEventKind::Rescued:  F.Text = XWText::Str(TEXT("Demo.FloatRescued")); F.Color = XWColors::GoldHi; break;
		case EWorldEventKind::Evaded:   F.Text = XWText::Str(TEXT("Demo.FloatEvaded")); F.Color = XWColors::Paper; break;
		case EWorldEventKind::DomainDeployed:
		case EWorldEventKind::DomainRetracted:
		{
			const FSignatureSkillDef* Domain = XWSignatureSkills::Find(E.Id);
			F.Text = XWText::Fmt(E.Kind == EWorldEventKind::DomainDeployed ? TEXT("Demo.FloatDomainDeployed") : TEXT("Demo.FloatDomainRetracted"),
				TEXT("Name"), FText::FromString(Domain ? Domain->Name : E.Id.ToString()));
			F.Color = E.Kind == EWorldEventKind::DomainDeployed ? XWColors::GoldHi : XWColors::Paper;
			break;
		}
		default:                        F.Text = FString::Printf(TEXT("-%.0f"), Delta); F.Color = XWColors::CinnabarHi; break;
		}
	}
	if (MapLabels->Floats.Num() > 16) { MapLabels->Floats.RemoveAt(0, MapLabels->Floats.Num() - 16); }   // 一次最多飘十几条，多了只留最新的
}
