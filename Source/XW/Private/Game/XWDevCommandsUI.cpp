// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 界面驱动（镜头、视图、面板、点选、高亮、首都选址、事件、按键）、找地物、灾害、延时、敕令、谋划、奏章、规则 AI 解释
#include "Game/XWDevCommands.h"

namespace
{
	// --- 鼠标选格与地图高亮 ---
	AXWDemoPlayerController* GetPC(AXWDemoGameMode* Mode) { return Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr; }

	void TileHover(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		PC->bLogHoverTile = Args.Num() >= 1 ? FCString::Atoi(*Args[0]) != 0 : !PC->bLogHoverTile;
		XW_DEV_LOG(TEXT("Log on hover change: %s; now hovering %d, selected %d"), PC->bLogHoverTile ? TEXT("on") : TEXT("off"), PC->GetMapHighlights().Hover, PC->GetMapHighlights().Selected);
	}

	void ProtagonistShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Hero = World.GetProtagonist();
		const FPerson* P = World.GetEntities().FindPerson(Hero);
		if (!P) { XW_DEV_LOG(TEXT("No protagonist in the world yet (appears after choosing the capital)")); return; }
		const FName Pathway = XWSequence::GetPathwayOf(World, Hero);
		XW_DEV_LOG(TEXT("Protagonist %s, Key of the Gate | %s | divinity %.0f | reason capacity %.0f | pathway %s quasi-god slots: %d / %d used"), *P->Name, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->ReasonCapacity,
			*Pathway.ToString(), XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::QuasiGod), GetSequenceQuota(ESequenceRank::QuasiGod));
	}

	void Lens(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = Mode ? GetPC(Mode) : nullptr;
		if (!PC) { return; }
		if (Args.Num() >= 1)
		{
			for (int32 I = 0; I < static_cast<int32>(EXWLens::Num); ++I) { if (Args[0] == GetLensId(static_cast<EXWLens>(I))) { PC->SetLens(static_cast<EXWLens>(I)); } }
		}
		XW_DEV_LOG(TEXT("%s"), *PC->DescribeLensForDev());
	}

	/** 格子上的产出、资源图标（玩家开不了，只有这条开发命令能开） */
	void TileIcons(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = Mode ? GetPC(Mode) : nullptr;
		if (!PC) { return; }
		XW_DEV_LOG(TEXT("Tile yield and resource icons: %s"), PC->ToggleTileIcons() ? TEXT("shown") : TEXT("hidden"));
	}

	/** 战争迷雾：开 / 关；不给参数打出犹格文明三档各几格 */
	void FogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1 && (Args[0] == TEXT("on") || Args[0] == TEXT("off"))) { Mode->SetFogOfWar(Args[0] == TEXT("on")); }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(World);
		const FCivilizationKnowledge* K = Yog.IsSet() ? World.GetKnowledge(Yog) : nullptr;
		int32 Counts[3] = {};
		const int32 Tiles = World.GetGrid().GetTileCount();
		for (int32 I = 0; K && I < Tiles; ++I) { ++Counts[!K->IsExplored(I) ? 0 : (K->IsVisible(I) ? 2 : 1)]; }
		XW_DEV_LOG(TEXT("Fog of war: %s | Yog civilization %s | unexplored %d, explored not visible %d, visible %d (of %d)"), Mode->IsFogOfWarOn() ? TEXT("on") : TEXT("off"),
			Yog.IsSet() ? TEXT("present") : TEXT("not yet (the whole map is visible before choosing the capital)"), Counts[0], Counts[1], Counts[2], Tiles);
	}

	/** 外交：开外交页，带文明序号就选中那一国；wars = 战争页签 */
	void DiploPanelCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		XWC3Diplomacy::ETab Tab = XWC3Diplomacy::ETab::Nations;
		FCivilizationHandle Civ;
		for (int32 I = 0; I < Args.Num(); ++I)
		{
			if (Args[I] == TEXT("wars")) { Tab = XWC3Diplomacy::ETab::Wars; }
			else if (Args[I].IsNumeric()) { Civ = XWDev::ParseCiv(*Mode->GetSimWorldForDev(), Args, I); }
		}
		XWC3Diplomacy::Open(Tab, Civ);
	}

	/** 敕令：开临世与谕令单完整版；regime = 开教廷面板 */
	void PolicyPanel(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode()) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("regime")) { XWC3Regime::Open(0); return; }
		SXWCourtShell::Open(false);
		XWC3Edict::OpenFull();
	}

	/** 神谕：开临世，停在神谕页（结算再看一遍） */
	void Oracle(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode()) { return; }
		if (Args.Num() < 1 || Args[0] != TEXT("open")) { XW_DEV_LOG(TEXT("Usage: XW.Oracle open")); return; }
		XWC3Oracle::ResetSeen();
		SXWCourtShell::Open(false);
	}

	/** 星位图：开星位图；带星 Id 就选中那颗 */
	void StarChart(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode()) { return; }
		XWC3Stars::Open(Args.Num() >= 1 && Args[0] != TEXT("open") ? FName(*Args[0]) : NAME_None);
	}

	/** 城市面板：开本国首都的城市面板，停在第几页 */
	void CityTab(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode() || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Tab <page 1 ~ 3>")); return; }
		XWC3City::OpenIndex(INDEX_NONE, FCString::Atoi(*Args[0]));
	}

	/** 选中一座城（和点地图上的城一样） */
	void CitySelect(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!Mode || !PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Select <city index | ->")); return; }
		if (Args[0] == TEXT("-")) { PC->SelectCity(FCityHandle()); return; }
		const FCityHandle City = XWDev::ParseCity(*Mode->GetSimWorldForDev(), Args, 0);
		if (City.IsSet()) { PC->SelectCity(City); XW_DEV_LOG(TEXT("Selected city %s"), *Args[0]); }
	}

	/** 文字表：各语言几条、当前语言缺哪些键 */
	void TextStatus(const TArray<FString>& Args)
	{
		TArray<FString> Missing;
		XWText::GetMissing(XWText::GetLanguage(), Missing);
		XW_DEV_LOG(TEXT("Text tables: current=%s, zh-Hans=%d, ja=%d, missing in current=%d"), *XWText::GetLanguage(),
			XWText::CountOf(TEXT("zh-Hans")), XWText::CountOf(TEXT("ja")), Missing.Num());
		for (int32 I = 0; I < Missing.Num() && I < 20; ++I) { XW_DEV_LOG(TEXT("  missing: %s"), *Missing[I]); }
	}

	/** 文字表：这一局临时切语言（不存设置） */
	void TextLang(const TArray<FString>& Args)
	{
		if (Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Text.Lang <zh-Hans | ja>")); return; }
		XWText::SetLanguage(Args[0]);
		XW_DEV_LOG(TEXT("Text language: %s"), *XWText::GetLanguage());
	}

	/** 结局：开结局页（没结束时只是预览，不改世界）；带死因 Id 就按它；close = 关掉 */
	void DevGameOver(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode()) { return; }
		if (Args.Num() >= 1 && Args[0] == TEXT("close")) { XWC3Ending::Close(); return; }
		const bool bCause = Args.Num() >= 1 && Args[0] != TEXT("fall") && Args[0] != TEXT("awakening");
		XWC3Ending::Open(bCause ? FName(*Args[0]) : NAME_None, false);
	}

	/** 快捷键：当作按了这个键（T / P / R / K / C / N），走同一个处理函数 */
	void DevKey(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Key <T | P | R | K | C | N>")); return; }
		bool bOk = false;
		const FString Note = PC->HandleHotkey(FName(*Args[0].ToUpper()), bOk);
		XW_DEV_LOG(TEXT("Key %s: %s%s"), *Args[0].ToUpper(), bOk ? TEXT("") : TEXT("failed: "), *Note);
	}

	/** 设置：大模型 开 / 关（存进设置文件、当场生效）· 指引 开 / 关（这一局）；不带参数打状态。密钥只说有没有 */
	void SettingsCmd(const TArray<FString>& Args)
	{
		UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (Args.Num() >= 2 && Settings && Args[0] == TEXT("llm"))
		{
			Settings->SetLLMEnabled(Args[1] == TEXT("on"));
			Settings->SaveSettings();
			XWLLM::SetEnabled(Settings->IsLLMEnabled());
		}
		else if (Args.Num() >= 2 && Mode && Args[0] == TEXT("tutorial")) { Mode->SetTutorialOn(Args[1] == TEXT("on")); }
		FString Where;
		const bool bKey = !XWLLM::FindApiKey(Where).IsEmpty();
		XW_DEV_LOG(TEXT("Settings: model %s (settings file %s), autosave every %d turns, tutorial (this game) %s, API key %s"),
			XWLLM::IsEnabled() ? TEXT("on") : TEXT("off"), Settings && Settings->IsLLMEnabled() ? TEXT("on") : TEXT("off"),
			Settings ? Settings->GetAutosaveIntervalTurns() : -1, Mode ? (Mode->IsTutorialOn() ? TEXT("on") : TEXT("off")) : TEXT("—"),
			bKey ? *FString::Printf(TEXT("configured (from %s)"), *Where) : TEXT("not configured"));
	}

	void TileWhyNoPick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		const FVector2D At(Args.Num() >= 2 ? FCString::Atof(*Args[0]) : 0.0f, Args.Num() >= 2 ? FCString::Atof(*Args[1]) : 0.0f);
		XW_DEV_LOG(TEXT("%s"), *PC->DescribePointerAt(Args.Num() >= 2 ? &At : nullptr));
	}

	void TilePickAt(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Tile.PickAt <x> <y> [pick] (viewport pixels; as if the mouse were there; \"pick\" also clicks)")); return; }
		const bool bClick = Args.Num() >= 3 && Args[2] == TEXT("pick");
		const int32 Tile = PC->SimulatePointer(FVector2D(FCString::Atof(*Args[0]), FCString::Atof(*Args[1])), bClick);
		FVector2D Back = FVector2D::ZeroVector;   // 那一格的格心顶面投回屏幕在哪（应该就在点的地方附近）
		const AXWMapRenderer* Renderer = XWDev::GetMode() ? XWDev::GetMode()->GetMapRenderer() : nullptr;
		if (Renderer && Tile != INDEX_NONE) { PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Back); }
		XW_DEV_LOG(TEXT("(%s, %s) points at tile %d%s; its center is at screen (%.0f, %.0f)"), *Args[0], *Args[1], Tile, bClick ? TEXT(", selected") : TEXT(""), Back.X, Back.Y);
	}

	void TilePickCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
		if (!PC || !Renderer) { return; }
		// 屏幕上看得见的格：把格心顶面投到屏幕，再从那个像素拾取，看是不是回到同一格
		int32 Tried = 0, Same = 0, Shown = 0;
		int32 SizeX = 0, SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		const int32 Count = Renderer->GetLastMapWidth() * Renderer->GetLastMapHeight();
		for (int32 Tile = 0; Tile < Count; ++Tile)
		{
			FVector2D Px;
			if (!PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Px)) { continue; }
			if (Px.X < 20 || Px.Y < 20 || Px.X > SizeX - 20 || Px.Y > SizeY - 20) { continue; }
			++Tried;
			const int32 Got = PC->PickTileAtScreen(Px);
			if (Got == Tile) { ++Same; continue; }
			if (Shown++ < 5)
			{
				XW_DEV_LOG(TEXT("  tile %d projects to (%.0f, %.0f), picked %d (maybe hidden behind a higher tile)"), Tile, Px.X, Px.Y, Got);
			}
		}
		XW_DEV_LOG(TEXT("Pick self-check: %d tiles on screen, %d picked back to the same tile"), Tried, Same);
	}

	void HighlightRange(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Highlight.Range <tile> <radius> [move | attack | place | unavailable | gradient] (test-draws a range; gradient = per-tile color by distance)")); return; }
		const int32 Center = FCString::Atoi(*Args[0]);
		const int32 Radius = FMath::Max(0, FCString::Atoi(*Args[1]));
		const FString Kind = Args.Num() >= 3 ? Args[2] : FString(TEXT("move"));
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(Center, Radius, Tiles);
		Tiles.RemoveAll([&World](int32 T) { return !World.GetGrid().IsValidIndex(T); });
		FXWMapHighlights& H = PC->GetMapHighlights();
		if (Kind == TEXT("gradient"))
		{
			for (int32 T : Tiles)
			{
				const float K = Radius > 0 ? 1.0f - static_cast<float>(World.GetGrid().GetDistance(Center, T)) / (Radius + 1) : 1.0f;
				H.TileFills.Add(T, FLinearColor(0.2f + 0.6f * (1.0f - K), 0.3f + 0.6f * K, 0.25f, 0.45f));
			}
			XW_DEV_LOG(TEXT("Colored %d tiles"), Tiles.Num());
			return;
		}
		const FLinearColor Color = Kind == TEXT("attack") ? XWHighlightColors::Attack : Kind == TEXT("place") ? XWHighlightColors::Place
			: Kind == TEXT("unavailable") ? XWHighlightColors::Unusable : XWHighlightColors::Move;
		H.SetRange(FName(*Kind), Tiles, Color);
		XW_DEV_LOG(TEXT("Range %s: centered on tile %d, radius %d, %d tiles"), *Kind, Center, Radius, Tiles.Num());
	}

	// --- 选首都：截图验证用 ---
	void CapitalClick(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Capital.Click <tile | recommended> (as if this tile were clicked while choosing the capital)")); return; }
		if (!PC->IsPickingCapital()) { XW_DEV_LOG(TEXT("Not choosing a capital now")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("recommended"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*XWDev::GetMode()->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		PC->ClickCapitalTile(Tile);
		XW_DEV_LOG(TEXT("Choose capital: clicked tile %d (%s)"), Tile, *XWYogStart::WhyNotSite(*XWDev::GetMode()->GetSimWorldForDev(), Tile));
	}

	void CapitalConfirm(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		PC->ConfirmCapitalForDev(Args.Num() >= 1 ? Args[0] : FString());
		XW_DEV_LOG(TEXT("Choose capital: clicked Found"));
	}

	void CapitalNext(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (PC) { PC->FocusNextCapitalSite(); }
	}

	// --- 事件队列 ---
	void EventsList(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		TArray<FPlayerEvent> Events;
		PC->CollectPlayerEvents(Events);
		int32 Blocking = 0;
		for (const FPlayerEvent& E : Events) { Blocking += E.bBlocking ? 1 : 0; }
		XW_DEV_LOG(TEXT("%d events (%d blocking):"), Events.Num(), Blocking);
		for (const FPlayerEvent& E : Events)
		{
			XW_DEV_LOG(TEXT("  %s | %s | %s%s"), *E.Kind.ToString(), E.bBlocking ? TEXT("block") : TEXT("remind"), *E.Text, E.bReady ? TEXT("") : TEXT(" (no UI yet)"));
		}
	}

	void TurnPress(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (PC) { PC->PressTurnButton(); }
	}

	// --- 选人与移动：截图验证用 ---
	void UnitSelect(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Select <person> (selects a Yog person on the map; - = clear)")); return; }
		if (Args[0] == TEXT("-")) { PC->SelectPerson(FPersonHandle()); return; }
		const FPersonHandle Who = XWDev::ParsePerson(*Mode->GetSimWorldForDev(), Args, 0);
		if (!Who.IsSet()) { return; }
		PC->SelectPerson(Who);
		XW_DEV_LOG(TEXT("Selected: %s"), PC->GetSelectedPerson().IsSet() ? TEXT("yes") : TEXT("not selected (not a Yog person on the map or in an own city)"));
	}

	void UnitPreview(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = GetPC(Mode);
		const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
		if (!PC || !Renderer || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Preview <tile> (as if hovering this tile; draws the path preview for the selected person)")); return; }
		FVector2D Px;
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!PC->ProjectWorldLocationToScreen(Renderer->GetTileIconAnchor(Tile), Px)) { XW_DEV_LOG(TEXT("this tile is not on screen")); return; }
		XW_DEV_LOG(TEXT("hovering tile %d (screen %.0f, %.0f) -> picked %d"), Tile, Px.X, Px.Y, PC->SimulatePointer(Px, false));
	}

	void UnitGoTo(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.GoTo <tile> (the selected person walks there, like a right click)")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("Go to tile %s: %s (%s)"), *Args[0], R.bOk ? TEXT("ordered") : TEXT("failed"), *R.Text);
	}

	void UnitAttack(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Attack <tile> (the selected person attacks the enemy or city there, like right-clicking an enemy)")); return; }
		const FCommandResult R = PC->OrderSelectedTo(FCString::Atoi(*Args[0]));
		XW_DEV_LOG(TEXT("Attack tile %s: %s (%s)"), *Args[0], R.bOk ? TEXT("done") : TEXT("failed"), *R.Text);
	}

	void UnitPass(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		const FCommandResult R = PC->PassSelected();
		XW_DEV_LOG(TEXT("Pass: %s (%s)"), R.bOk ? TEXT("done") : TEXT("failed"), *R.Text);
	}

	void HighlightClear(const TArray<FString>& Args)
	{
		AXWDemoPlayerController* PC = GetPC(XWDev::GetMode());
		if (!PC) { return; }
		FXWMapHighlights& H = PC->GetMapHighlights();
		H.ClearRanges();
		H.TileFills.Reset();
		H.Selected = INDEX_NONE;
		XW_DEV_LOG(TEXT("Highlights cleared (ranges, gradient, selection)"));
	}

	/** 布告记录：开编年史；2 = 只看剧情 */
	void LogOpen(const TArray<FString>& Args)
	{
		if (!XWDev::GetMode()) { return; }
		XWC3Chronicle::Open(Args.Num() < 1 ? XWC3Chronicle::EFilter::Keep : (FCString::Atoi(*Args[0]) == 2 ? XWC3Chronicle::EFilter::Story : XWC3Chronicle::EFilter::All));
	}

	void StoryChoose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr;
		if (!PC || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Choose <option index from 0; -1 = continue> [Advisor]")); return; }
		PC->ChooseStoryOption(FCString::Atoi(*Args[0]), Args.Num() >= 2 && Args[1] == TEXT("Advisor"));
	}

	void NoticeClose(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		AXWDemoPlayerController* PC = Mode ? Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController()) : nullptr;
		if (PC) { PC->CloseAllNotices(); }
	}

	/** XW.Look.Find City / D / D.<楼线 Id>：对到第 #n 座首都或这条楼线的第 #n 格；D 只列各条楼线的格数 */
	void LookFindCityOrDistrict(const FXWWorld& World, const FWorldMap& Map, const TArray<FString>& Args)
	{
		const int32 W = Map.GetGrid().GetWidth();
		int32 Nth = 0;
		FString Distance;
		for (int32 I = 1; I < Args.Num(); ++I)
		{
			if (Args[I].StartsWith(TEXT("#"))) { Nth = FCString::Atoi(*Args[I].RightChop(1)); }
			else if (Args[I].IsNumeric()) { Distance = Args[I]; }
		}
		int32 Target = INDEX_NONE;
		if (Args[0] == TEXT("City"))
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			for (FCityHandle H : Cities)
			{
				const FCity* C = World.GetCities().Find(H);
				if (C && C->bIsCapital && Nth-- == 0) { Target = C->CenterTile; break; }
			}
		}
		else
		{
			TArray<FDistrictHandle> All;
			World.GetDistricts().GetAllDistricts(All);
			TMap<FString, int32> Counts;
			const FString Want = Args[0].RightChop(2);
			for (FDistrictHandle H : All)
			{
				const FDistrict* Dist = World.GetDistricts().Find(H);
				if (!Dist) { continue; }
				const FString Id = Dist->GetLine().ToString();   // 楼线
				Counts.FindOrAdd(Id)++;
				if (Target == INDEX_NONE && Id == Want && Nth-- == 0) { Target = Dist->TileIndex; }
			}
			if (Args[0] == TEXT("D"))
			{
				FString List;
				for (const TPair<FString, int32>& P : Counts) { List += FString::Printf(TEXT(" %s=%d"), *P.Key, P.Value); }
				XW_DEV_LOG(TEXT("XW.Look.Find: districts on this map:%s"), *List);
				return;
			}
		}
		if (Target == INDEX_NONE) { XW_DEV_LOG(TEXT("XW.Look.Find: no %s"), *Args[0]); return; }
		XW_DEV_LOG(TEXT("XW.Look.Find: %s -> (%d, %d)"), *Args[0], Target % W, Target / W);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), Target % W, Target / W, *Distance));
		}
	}

	/** XW.Look.Find NW / NW.<Id>：NW 列出这张图上的神迹，NW.<Id> 对到它的锚点格 */
	void LookFindWonder(const FXWWorld& World, const FWorldMap& Map, const TArray<FString>& Args)
	{
		const int32 W = Map.GetGrid().GetWidth();
		FString List;
		for (const FLandmarkInstance& L : World.GetGenResult().Landmarks)
		{
			if (L.Tiles.Num() == 0) { continue; }
			List += FString::Printf(TEXT(" %s=%d,%d"), *L.DefId.ToString(), L.Tiles[0] % W, L.Tiles[0] / W);
			if (L.DefId == FName(*Args[0]) && GEngine && GEngine->GameViewport)
			{
				XW_DEV_LOG(TEXT("XW.Look.Find: %s -> (%d, %d)"), *Args[0], L.Tiles[0] % W, L.Tiles[0] / W);
				GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), L.Tiles[0] % W, L.Tiles[0] / W, Args.Num() > 1 ? *Args[1] : TEXT("")));
				return;
			}
		}
		XW_DEV_LOG(TEXT("XW.Look.Find: wonders on this map:%s"), *List);
	}

	/**
	 * 截图用：找一格某种地貌 / 地形，把镜头对过去（转给 XW.Look.Goto）。
	 * 参数里的英文 Id 都是过滤条件（地貌、地形、起伏任意组合），#n 取第 n 个，大于 100 的数是镜头距离；
	 * 同类邻格多的排前面，截出来是成片的
	 */
	void LookFind(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Look.Find <feature / terrain / elevation Id...> [#n] [distance]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FWorldMap& Map = World.GetMap();
		// 城与楼线：City [#n] 对到第 n 座首都，D.<楼线 Id> 对到这条楼线的第 #n 格（D 列出各条楼线的格数）
		if (Args[0] == TEXT("City") || Args[0] == TEXT("D") || Args[0].StartsWith(TEXT("D.")))
		{
			LookFindCityOrDistrict(World, Map, Args);
			return;
		}
		// 神迹：NW 列出这张图上有哪些，NW.<Id> 对到它的锚点格
		if (Args[0] == TEXT("NW") || Args[0].StartsWith(TEXT("NW.")))
		{
			LookFindWonder(World, Map, Args);
			return;
		}
		int32 Feature = -1, Terrain = -1, Elevation = -1, Nth = 0;
		FString Distance;
		for (const FString& A : Args)
		{
			if (A.StartsWith(TEXT("#"))) { Nth = FCString::Atoi(*A.RightChop(1)); continue; }
			if (A.IsNumeric()) { Distance = A; continue; }
			bool bKnown = false;
			for (int32 K = 0; K < static_cast<int32>(EFeatureType::Num) && !bKnown; ++K) { if (A == GetFeatureId(static_cast<EFeatureType>(K))) { Feature = K; bKnown = true; } }
			for (int32 K = 0; K < static_cast<int32>(ETerrainType::Num) && !bKnown; ++K) { if (A == GetTerrainId(static_cast<ETerrainType>(K))) { Terrain = K; bKnown = true; } }
			for (int32 K = 0; K < static_cast<int32>(EElevationType::Num) && !bKnown; ++K) { if (A == GetElevationId(static_cast<EElevationType>(K))) { Elevation = K; bKnown = true; } }
			if (!bKnown) { XW_DEV_LOG(TEXT("XW.Look.Find: unknown Id %s"), *A); return; }
		}
		auto Matches = [&](int32 Index)
		{
			const FTile& T = Map.GetTile(Index);
			return (Feature < 0 || static_cast<int32>(T.Feature) == Feature) && (Terrain < 0 || static_cast<int32>(T.Terrain) == Terrain) && (Elevation < 0 || static_cast<int32>(T.Elevation) == Elevation);
		};
		TArray<TPair<int32, int32>> Found;   // 同类邻格数, 格
		TArray<int32> Near;
		for (int32 Index = 0; Index < Map.GetTileCount(); ++Index)
		{
			if (!Matches(Index)) { continue; }
			Map.GetGrid().GetNeighbors(Index, Near);
			int32 Score = 0;
			for (int32 N : Near) { Score += Matches(N) ? 1 : 0; }
			Found.Add({ Score, Index });
		}
		if (Found.Num() == 0) { XW_DEV_LOG(TEXT("XW.Look.Find: no tile matches")); return; }
		Found.Sort([](const TPair<int32, int32>& L, const TPair<int32, int32>& R) { return L.Key != R.Key ? L.Key > R.Key : L.Value < R.Value; });
		const int32 Index = Found[FMath::Clamp(Nth, 0, Found.Num() - 1)].Value;
		const int32 W = Map.GetGrid().GetWidth();
		XW_DEV_LOG(TEXT("XW.Look.Find: %d matches, #%d -> tile %d (%d, %d), %d alike neighbours"), Found.Num(), Nth, Index, Index % W, Index / W, Found[FMath::Clamp(Nth, 0, Found.Num() - 1)].Key);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->ConsoleCommand(FString::Printf(TEXT("XW.Look.Goto %d %d %s"), Index % W, Index / W, *Distance));
		}
	}

	/** 地图右键菜单：在这一格开菜单；带 lit 只把亲临格设到这一格（只改状态、不走规则） */
	void MapMenuCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Map.Menu <col> <row> [lit] | XW.Map.Menu #<tile> [lit]")); return; }
		const bool bIndex = Args[0].StartsWith(TEXT("#"));
		if (!bIndex && Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Map.Menu <col> <row> [lit] | XW.Map.Menu #<tile> [lit]")); return; }
		const int32 Tile = bIndex ? FCString::Atoi(*Args[0].Mid(1)) : Mode->GetSimWorldForDev()->GetGrid().ToIndex(FHexOffset(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1])));
		if (Args.Last() == TEXT("lit"))   // 只改状态、不走规则（主角没到司祭时看那一片亮起）
		{
			Mode->GetSimWorldForDev()->YogAbilities.PresenceTile = Tile;
			XW_DEV_LOG(TEXT("Presence tile set to %d (state only)"), Tile);
			return;
		}
		XWC3Menus::ShowForTile(Tile, FVector2D(800.0, 450.0));   // 地块右键菜单，开在设计分辨率正中
		XW_DEV_LOG(TEXT("Map menu at tile %d"), Tile);
	}

	/** 建改良（看工地用）：照玩家指令「建改良」下（`XW.Cmd` 的 JSON 带逗号，-ExecCmds 里写不进去） */
	void MapImproveCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Map.Improve <person> <improvement Id>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FXWCommand C;
		C.Verb = ECommandVerb::Improve;
		C.Source = ECommandSource::Dev;
		C.Issuer = XWDev::ParsePerson(World, Args, 0);
		C.Id = FName(*Args[1]);
		if (!C.Issuer.IsSet()) { return; }
		const FCommandResult Result = XWCommand::Issue(World, C);
		XW_DEV_LOG(TEXT("Improve %s: %s (%s)"), *Args[1], *Result.Code, *Result.Text);
	}

	/**
	 * 只改灾害状态、不走规则（看地图小标用）：XW.Disaster <city index> <flood | drought | clear>
	 */
	void DisasterCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Disaster <city index> <flood | drought | clear>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Turn = World.GetCurrentTurn();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		FCityDisaster& D = World.Disasters.Cities.FindOrAdd(City);
		const FString& What = Args[1];
		if (What == TEXT("flood")) { D.LastFlood = Turn; }
		else if (What == TEXT("drought")) { D.DroughtUntil = Turn + 6; }
		else if (What == TEXT("clear")) { D = FCityDisaster(); }
		else { XW_DEV_LOG(TEXT("Unknown: %s"), *What); return; }
		XW_DEV_LOG(TEXT("City %s: drought %s, flood %s"), *Args[0], XWDisasters::IsDrought(World, City) ? TEXT("yes") : TEXT("no"), D.LastFlood == Turn ? TEXT("yes") : TEXT("no"));
	}

	/** 过几秒再执行一条控制台命令（看界面、截图用：-ExecCmds 里的命令是同一帧一起跑的） */
	void DevLater(const TArray<FString>& Args)
	{
		if (Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Later <seconds> <command...>")); return; }
		const float Seconds = FCString::Atof(*Args[0]);
		const FString Command = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float)
		{
			if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->ConsoleCommand(Command); }
			return false;
		}), Seconds);
	}

	void StoryCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Check <person> (lists which story roles they can play now)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWStory::ListRoles(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 敕令、谋划、奏章的开发命令共用：键=值 的参数填进指令 */
	bool FillEdictArgs(const FXWWorld& World, const TArray<FString>& Args, int32 From, FXWCommand& C)
	{
		for (int32 I = From; I < Args.Num(); ++I)
		{
			FString Key, Value;
			if (!Args[I].Split(TEXT("="), &Key, &Value)) { XW_DEV_LOG(TEXT("Bad argument (want key=value): %s"), *Args[I]); return false; }
			Key = Key.ToLower();
			const TArray<FString> One = { Value };
			if (Key == TEXT("target")) { C.Target = XWDev::ParsePerson(World, One, 0); }
			else if (Key == TEXT("actor")) { C.Actor = XWDev::ParsePerson(World, One, 0); }
			else if (Key == TEXT("member")) { C.People.Add(XWDev::ParsePerson(World, One, 0)); }
			else if (Key == TEXT("promise")) { C.Promises.Add(XWDev::ParsePerson(World, One, 0)); }
			else if (Key == TEXT("city")) { C.TargetCity = XWDev::ParseCity(World, One, 0); C.City = C.TargetCity; }
			else if (Key == TEXT("civ")) { C.TargetCiv = XWDev::ParseCiv(World, One, 0); }
			else if (Key == TEXT("amount")) { C.Amount = FCString::Atof(*Value); }
			else if (Key == TEXT("slot")) { C.Slot = FCString::Atoi(*Value); }
			else if (Key == TEXT("flag")) { C.bFlag = Value == TEXT("1") || Value.ToLower() == TEXT("true"); }
			else if (Key == TEXT("scheme")) { C.Scheme = FCString::Atoi(*Value); }
			else if (Key == TEXT("review")) { C.Review = Value.ToLower() == TEXT("force") ? static_cast<uint8>(EEdictReviewMode::Force) : Value.ToLower() == TEXT("pressure") ? static_cast<uint8>(EEdictReviewMode::Pressure) : 0; }
			else if (Key == TEXT("item"))
			{
				FString A, B;
				if (!Value.Split(TEXT("."), &A, &B)) { XW_DEV_LOG(TEXT("item=<index.generation>")); return false; }
				C.Item = FItemHandle(FCString::Atoi(*A), FCString::Atoi(*B));
			}
			else { XW_DEV_LOG(TEXT("Unknown key: %s"), *Key); return false; }
		}
		return true;
	}

	/** XW.Edict：不带参数列敕令；<Id> [键=值…] 以玩家身份下；review <Id> [键=值…] 只看过审怎么投 */
	void Edict(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() == 0)
		{
			for (const FEdictDef& D : XWEdicts::GetAll())
			{
				const FString State = XWEdicts::IsUnlocked(World, Civ, D) ? FString(TEXT(" unlocked")) : FString(TEXT(" locked"));
				const FString Wraps = D.Verb != ECommandVerb::Num ? TEXT(" wraps ") + FString(GetCommandVerbId(D.Verb)) : FString();
				XW_DEV_LOG(TEXT("%s (%s) %s %s%s%s"), *D.Id.ToString(), *D.DisplayName, GetEdictClassId(D.Class), GetEdictSettleId(D.Settle), *State, *Wraps);
			}
			XW_DEV_LOG(TEXT("Reign: %s | Legitimacy %.0f"), *XWEdicts::GetReignText(World, Civ), XWAuthority::GetLegitimacy(World, Civ));
			return;
		}
		const bool bReviewOnly = Args[0] == TEXT("review");
		const int32 IdAt = bReviewOnly ? 1 : 0;
		const FEdictDef* Def = Args.IsValidIndex(IdAt) ? XWEdicts::Find(FName(*Args[IdAt])) : nullptr;
		if (!Def) { XW_DEV_LOG(TEXT("Usage: XW.Edict [review] <Id> [target=<person>] [actor=<person>] [member=<person>...] [city=<i>] [civ=<i>] [amount=<n>] [slot=<n>] [flag=1] [review=pressure|force] [promise=<person>...] [scheme=<id>] [item=<i.g>]")); return; }
		FXWCommand C;
		C.Verb = Def->Verb != ECommandVerb::Num ? Def->Verb : ECommandVerb::IssueEdict;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		C.Id = Def->Verb != ECommandVerb::Num ? FName() : Def->Id;
		if (!FillEdictArgs(World, Args, IdAt + 1, C)) { return; }
		if (bReviewOnly || XWEdicts::NeedsReview(World, *Def, C))
		{
			const FEdictReviewResult R = XWEdicts::Review(World, Civ, *Def, C);
			XW_DEV_LOG(TEXT("Review %s: %s, %d yes / %d no, passed %d (force costs %.0f legitimacy)"), *Def->Id.ToString(), GetRegimeReviewId(R.Kind), R.Yes, R.No, R.bPassed ? 1 : 0, R.ForcePenalty);
			for (const FEdictVote& V : R.Votes)
			{
				const FPerson* P = World.GetEntities().FindPerson(V.Person);
				XW_DEV_LOG(TEXT("  %s will %.1f %s"), P ? *P->Name : TEXT("?"), V.Will, V.bYes ? TEXT("yes") : TEXT("no"));
			}
			if (bReviewOnly) { return; }
		}
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Edict %s: %s | %s"), *Def->Id.ToString(), *Result.Code, *Result.Text);
	}

	/** XW.Scheme：不带参数列谋划；open <目标种类> [target=<person>] [civ=<i>]；close <id> */
	void Scheme(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("Schemes %d / %d"), XWEdicts::CountActiveSchemes(World, Civ), XWEdicts::GetSchemeLimit(World, Civ));
			for (const FScheme& S : World.Edicts.Schemes)
			{
				XW_DEV_LOG(TEXT("  #%d %s target %s status %d turns %d-%d edicts %d"), S.Id, *S.Goal.ToString(), *XWNetwork::GetNodeName(World, S.Target), static_cast<int32>(S.Status), S.StartTurn, S.Deadline, S.EdictCount);
			}
			return;
		}
		FXWCommand C;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		if (Args[0] == TEXT("open") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::OpenScheme;
			C.Id = FName(*Args[1]);
			if (!FillEdictArgs(World, Args, 2, C)) { return; }
		}
		else if (Args[0] == TEXT("close") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::CloseScheme;
			C.Slot = FCString::Atoi(*Args[1]);
		}
		else { XW_DEV_LOG(TEXT("Usage: XW.Scheme [open <Protect|Weaken|Befriend|Convert|Install|Cultivate> civ=<i>|target=<person>] [close <id>]")); return; }
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Scheme: %s | %s"), *Result.Code, *Result.Text);
	}

	/** XW.Memo：不带参数列王手里的奏章（加 inner 带心声，all 连批过的、被压下的）；<Id> approve|reject|amend|hold|read [target=] [amount=]；inner <Id>；delegate <组> [person] */
	void Memo(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		const bool bInner = Args.Contains(TEXT("inner")) && Args.Num() == 1;
		const bool bAll = Args.Contains(TEXT("all"));
		if (Args.Num() == 0 || bInner || bAll)
		{
			for (const FMemorial& M : World.Memorials.List)
			{
				if (M.Civ != Civ || (!bAll && M.Status != EMemorialStatus::Pending && M.Status != EMemorialStatus::Held)) { continue; }
				const FPerson* A = World.GetEntities().FindPerson(M.Author);
				const FPerson* H = World.GetEntities().FindPerson(M.Holder);
				XW_DEV_LOG(TEXT("#%d %s %s by %s at %s %s%s%s | %s"), M.Id, *M.Cause.ToString(), GetMemorialFormId(M.Form), A ? *A->Name : TEXT("?"), H ? *H->Name : TEXT("?"), GetMemorialStatusId(M.Status),
					M.bUrgent ? TEXT(" urgent") : TEXT(""), XWMemorials::IsTruthful(World, M) ? TEXT("") : TEXT(" untrue"), *XWMemorials::RenderSaid(World, M));
				if (bInner || bAll) { XW_DEV_LOG(TEXT("    inner: %s"), *XWMemorials::RenderInner(World, M)); }
			}
			for (const TPair<FName, FPersonHandle>& D : World.Memorials.Delegates)
			{
				const FPerson* P = World.GetEntities().FindPerson(D.Value);
				XW_DEV_LOG(TEXT("Delegate %s -> %s"), *D.Key.ToString(), P ? *P->Name : TEXT("?"));
			}
			return;
		}
		FXWCommand C;
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Player;
		if (Args[0] == TEXT("inner") && Args.Num() >= 2) { C.Verb = ECommandVerb::ReadInner; C.Slot = FCString::Atoi(*Args[1]); }
		else if (Args[0] == TEXT("delegate") && Args.Num() >= 2)
		{
			C.Verb = ECommandVerb::DelegateRescript;
			C.Id = FName(*Args[1]);
			if (Args.Num() >= 3) { C.Target = XWDev::ParsePerson(World, Args, 2); }
		}
		else if (Args.Num() >= 2 && Args[0].IsNumeric())
		{
			static const TMap<FString, FName> Verdicts = { { TEXT("approve"), TEXT("Approve") }, { TEXT("reject"), TEXT("Reject") }, { TEXT("amend"), TEXT("Amend") }, { TEXT("hold"), TEXT("Hold") }, { TEXT("read"), TEXT("Read") } };
			const FName* V = Verdicts.Find(Args[1].ToLower());
			if (!V) { XW_DEV_LOG(TEXT("Verdict: approve | reject | amend | hold | read")); return; }
			C.Verb = ECommandVerb::Rescript;
			C.Slot = FCString::Atoi(*Args[0]);
			C.Id = *V;
			if (!FillEdictArgs(World, Args, 2, C)) { return; }
		}
		else { XW_DEV_LOG(TEXT("Usage: XW.Memo [inner|all] | <Id> approve|reject|amend|hold|read [target=] [amount=] | inner <Id> | delegate <Group> [person]")); return; }
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		XW_DEV_LOG(TEXT("Memo: %s | %s"), *Result.Code, *Result.Text);
	}

	/** 规则兜底的决策框架：这个人最近的决策记录 */
	void AIWhy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.AI.Why <person> [decision]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle P = XWDev::ParsePerson(World, Args, 0);
		TArray<FString> Lines;
		XWAIUtility::Describe(World, P, Args.Num() > 1 ? FName(*Args[1]) : NAME_None, Lines);
		if (Lines.Num() == 0) { XW_DEV_LOG(TEXT("AI.Why: no decision records")); }
		for (const FString& L : Lines) { XW_DEV_LOG(TEXT("AI.Why %s"), *L); }
	}

	/** 决策框架：这个人的 11 项倾向，并对一个决策点试挑一次（不改世界，不记录；默认决策点 King.EdictBundle） */
	void AITry(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.AI.Try <person> [decision]")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle P = XWDev::ParsePerson(World, Args, 0);
		FString Line;
		for (int32 K = 0; K < static_cast<int32>(ETendency::Num); ++K)
		{
			Line += FString::Printf(TEXT("%s%s %.0f"), Line.IsEmpty() ? TEXT("") : TEXT(", "), GetTendencyId(static_cast<ETendency>(K)), XWAIUtility::GetTendency(World, P, static_cast<ETendency>(K)));
		}
		XW_DEV_LOG(TEXT("AI.Try tendencies%s: %s"), XWAIUtility::IsInGrip(World, P) ? TEXT(" (in the grip of the inferior function)") : TEXT(""), *Line);
		const FName Decision = Args.Num() > 1 ? FName(*Args[1]) : FName(TEXT("King.EdictBundle"));
		FAIScored Picked;
		TArray<FAIScored> All;
		const bool bOk = XWAIUtility::PickDry(World, P, Decision, Picked, All);
		for (const FAIScored& S : All)
		{
			FString Parts;
			for (const TPair<FName, float>& Part : S.Parts) { Parts += FString::Printf(TEXT(" %s %.2f"), *Part.Key.ToString(), Part.Value); }
			XW_DEV_LOG(TEXT("AI.Try   %s rank %d weight %.3f |%s"), *S.Candidate.Option.ToString(), S.Rank, S.Weight, *Parts);
		}
		XW_DEV_LOG(TEXT("AI.Try %s -> %s"), *Decision.ToString(), bOk ? *Picked.Candidate.Option.ToString() : TEXT("nothing to pick"));
	}

	XW_DEV_COMMAND(GXWDevAIWhy, "XW.AI.Why", "Rule AI decision framework (L8c3): the last decision records of a person (top 3 options, weights, consideration scores; * = picked). Usage: XW.AI.Why <person> [decision]", AIWhy)
	XW_DEV_COMMAND(GXWDevAITry, "XW.AI.Try", "Rule AI decision framework (L8c3): a person's 11 tendencies, then a dry pick at a decision point (default King.EdictBundle; no world change). Usage: XW.AI.Try <person> [decision]", AITry)
	XW_DEV_COMMAND(GXWDevMemo, "XW.Memo", "Memorials (L3c): no args = the king's pending memorials (inner = with inner voice, all = every memorial); <Id> approve|reject|amend|hold|read [target=] [amount=]; inner <Id>; delegate <Group> [person]", Memo)
	XW_DEV_COMMAND(GXWDevEdict, "XW.Edict", "Edicts (L3b): no args = list; <Id> [key=value...] issues it as the player; review <Id> [key=value...] shows the votes. Keys: target actor member city civ amount slot flag review(pressure|force) promise scheme item", Edict)
	XW_DEV_COMMAND(GXWDevScheme, "XW.Scheme", "Schemes (L3b-7): no args = list; open <goal> civ=<i>|target=<person>; close <id>", Scheme)
	XW_DEV_COMMAND(GXWDevLogOpen, "XW.Log.Toggle", "Opens the C3 chronicle (step 16, replaces the notice log); 2 = stories only. Usage: XW.Log.Toggle [0 | 1 | 2]", LogOpen)
	XW_DEV_COMMAND(GXWDevStoryChoose, "XW.Story.Choose", "Clicks option n of the playing story (from 0; -1 = continue). Usage: XW.Story.Choose <n> [Advisor]", StoryChoose)
	XW_DEV_COMMAND(GXWDevNoticeClose, "XW.Notice.Close", "Closes all queued notices. Usage: XW.Notice.Close", NoticeClose)
	XW_DEV_COMMAND(GXWDevLookFind, "XW.Look.Find", "Moves the map camera to a tile of a feature / terrain / elevation, clusters first (for screenshots). Usage: XW.Look.Find <Id...> [#n] [distance] | NW (list wonders) | NW.<Id> [distance] | City [#n] [distance] | D (list districts) | D.<district Id> [#n] [distance]", LookFind)
	XW_DEV_COMMAND(GXWDevMapMenu, "XW.Map.Menu", "Opens the C3 map right-click menu on a tile (step 11); lit = only sets the presence tile (state only). Usage: XW.Map.Menu <col> <row> [lit] | XW.Map.Menu #<tile> [lit]", MapMenuCmd)
	XW_DEV_COMMAND(GXWDevMapImprove, "XW.Map.Improve", "Builds an improvement under a person's feet through the player command (to look at the work site mark, L9a-14). Usage: XW.Map.Improve <person> <improvement Id>", MapImproveCmd)
	XW_DEV_COMMAND(GXWDevDisaster, "XW.Disaster", "Sets disaster state only, no rules (to look at map marks, L9a-14). Usage: XW.Disaster <city index> <flood | drought | clear>", DisasterCmd)
	XW_DEV_COMMAND(GXWDevLater, "XW.Dev.Later", "Runs a console command after some seconds (for screenshots). Usage: XW.Dev.Later <seconds> <command...>", DevLater)
	XW_DEV_COMMAND(GXWDevTileHover, "XW.Tile.Hover", "Turns logging on hover tile change on / off, and prints the tiles under the mouse and selected. Usage: XW.Tile.Hover [0 | 1]", TileHover)
	XW_DEV_COMMAND(GXWDevProtagonist, "XW.Protagonist", "Protagonist (Key of the Gate): who, rank, divinity, quasi-god slots used. Usage: XW.Protagonist", ProtagonistShow)
	XW_DEV_COMMAND(GXWDevLens, "XW.Lens", "Lens (E-1): without args prints what the current lens draws; None / Improve / Faith switches to it. Usage: XW.Lens [None | Improve | Faith]", Lens)
	XW_DEV_COMMAND(GXWDevTileIcons, "XW.TileIcons", "Toggles the yield and resource icons on map tiles (players cannot; they read a tile through the right-click menu). Usage: XW.TileIcons", TileIcons)
	XW_DEV_COMMAND(GXWDevFog, "XW.Fog", "Fog of war (E-5): on / off (off shows the whole map); without args prints Yog unexplored / explored-not-visible / visible tile counts. Usage: XW.Fog [on | off]", FogCmd)
	XW_DEV_COMMAND(GXWDevDiploPanel, "XW.Diplo.Panel", "Opens the C3 diplomacy page (step 17); a civ index selects that civ; wars = the wars tab. Usage: XW.Diplo.Panel [open] [civ] [wars]", DiploPanelCmd)
	XW_DEV_COMMAND(GXWDevPolicyPanel, "XW.Policy", "Opens the court shell with the full edict sheet (C3 step 6); regime = the regime panel (C3 step 14). Usage: XW.Policy [open | regime]", PolicyPanel)
	XW_DEV_COMMAND(GXWDevOracle, "XW.Oracle", "Opens the court shell on the C3 oracle page (step 2). Usage: XW.Oracle open", Oracle)
	XW_DEV_COMMAND(GXWDevStarChart, "XW.Star", "Opens the C3 star chart (step 18); a star Id selects that star. Usage: XW.Star [open | star Id]", StarChart)
	XW_DEV_COMMAND(GXWDevCitySelect, "XW.City.Select", "Selects a city like clicking it on the map. Usage: XW.City.Select <city index | ->", CitySelect)
	XW_DEV_COMMAND(GXWDevCityTab, "XW.City.Tab", "Opens the C3 city panel of the capital (step 13) on a page. Usage: XW.City.Tab <page 1 ~ 3>", CityTab)
	XW_DEV_COMMAND(GXWDevTileWhyNoPick, "XW.Tile.WhyNoPick", "Why the mouse picks no tile: blocking switches, widgets at that point from outer to inner, whether it counts as on the map. Usage: XW.Tile.WhyNoPick [x y] (viewport pixels; default = current mouse)", TileWhyNoPick)
	XW_DEV_COMMAND(GXWDevTilePickAt, "XW.Tile.PickAt", "As if the mouse were at a viewport pixel, shows the tile under it; with pick, also clicks. Usage: XW.Tile.PickAt <x> <y> [pick]", TilePickAt)
	XW_DEV_COMMAND(GXWDevTilePickCheck, "XW.Tile.PickCheck", "Pick self-check: for visible tiles, picks at the projected tile center and checks it returns the same tile. Usage: XW.Tile.PickCheck", TilePickCheck)
	XW_DEV_COMMAND(GXWDevHighlightRange, "XW.Highlight.Range", "Test-draws a range highlight. Usage: XW.Highlight.Range <tile> <radius> [move | attack | place | unavailable | gradient]", HighlightRange)
	XW_DEV_COMMAND(GXWDevHighlightClear, "XW.Highlight.Clear", "Clears range, per-tile colors and selection. Usage: XW.Highlight.Clear", HighlightClear)
	XW_DEV_COMMAND(GXWDevCapitalClick, "XW.Capital.Click", "While choosing the capital, clicks a tile (opens the confirm card if valid, else shows why). Usage: XW.Capital.Click <tile | recommended>", CapitalClick)
	XW_DEV_COMMAND(GXWDevCapitalConfirm, "XW.Capital.Confirm", "While the capital confirm card is open, clicks Found. Usage: XW.Capital.Confirm [city name=suggested]", CapitalConfirm)
	XW_DEV_COMMAND(GXWDevCapitalNext, "XW.Capital.Next", "While choosing the capital, moves the camera to the next recommended site. Usage: XW.Capital.Next", CapitalNext)
	XW_DEV_COMMAND(GXWDevUnitSelect, "XW.Unit.Select", "Selects a Yog person, on the map or in a Yog city (E-6a); - = clear. Usage: XW.Unit.Select <person | ->", UnitSelect)
	XW_DEV_COMMAND(GXWDevTextStatus, "XW.Text.Status", "Text tables (T-0): entries per language, and which keys the current language is missing. Usage: XW.Text.Status", TextStatus)
	XW_DEV_COMMAND(GXWDevTextLang, "XW.Text.Lang", "Text tables (T-0): switch the text-table language for this session (does not save the setting). Usage: XW.Text.Lang <zh-Hans | ja>", TextLang)
	XW_DEV_COMMAND(GXWDevGameOver, "XW.Dev.GameOver", "Opens the C3 ending page (step 25; a preview while the game is not over, the world is unchanged); a cause Id previews that cause; close = close it. Usage: XW.Dev.GameOver [fall | awakening | <cause Id> | close]", DevGameOver)
	XW_DEV_COMMAND(GXWDevKey, "XW.Dev.Key", "Hotkey (E-8b): presses the key through the same handler as the keyboard. Usage: XW.Dev.Key <T star chart | P policy | R creeds | K diplomacy | C capital | N next idle person>", DevKey)
	XW_DEV_COMMAND(GXWDevSettings, "XW.Settings", "Settings (E-8a): llm on / off (saved to the settings file, applies at once); tutorial on / off (this game's tutorial); without args prints current settings (the key only as present or not and its source). Usage: XW.Settings [llm on | llm off | tutorial on | tutorial off]", SettingsCmd)
	XW_DEV_COMMAND(GXWDevUnitPreview, "XW.Unit.Preview", "As if hovering a tile (draws the path preview for the selected person). Usage: XW.Unit.Preview <tile>", UnitPreview)
	XW_DEV_COMMAND(GXWDevUnitGoTo, "XW.Unit.GoTo", "The selected person walks to a tile (like a right click: Move if reachable this turn, otherwise GoTo). Usage: XW.Unit.GoTo <tile>", UnitGoTo)
	XW_DEV_COMMAND(GXWDevUnitAttack, "XW.Unit.Attack", "The selected person attacks the enemy or enemy city on a tile (like right-clicking an enemy). Usage: XW.Unit.Attack <tile>", UnitAttack)
	XW_DEV_COMMAND(GXWDevUnitPass, "XW.Unit.Pass", "The selected person passes (like Space). Usage: XW.Unit.Pass", UnitPass)
	XW_DEV_COMMAND(GXWDevEvents, "XW.Events", "Lists current Yog events: kind, blocking or not, summary, UI ready or not. Usage: XW.Events", EventsList)
	XW_DEV_COMMAND(GXWDevTurnPress, "XW.Turn.Press", "Presses the turn bar button (jumps to a blocking event if any, otherwise ends the turn; XW.Turn.Step forces the end). Usage: XW.Turn.Press", TurnPress)
	XW_DEV_COMMAND(GXWDevStoryCheck, "XW.Story.Check", "Lists which story roles a person can play now. Usage: XW.Story.Check <person>", StoryCheck)
}
