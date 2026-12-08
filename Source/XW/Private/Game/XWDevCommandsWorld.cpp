// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 地块动作、商路、地块、构筑神迹、剧情、经历与档案、关系网络、存读档、犹格开局
#include "Game/XWDevCommands.h"

#include "Entity/LifeStage.h"
#include "World/Offices.h"

namespace
{
	// --- XW.Unit.Actions / Act（地块动作）------------------------------------------
	bool ParseUnitAction(const FString& Arg, EUnitAction& Out)
	{
		for (int32 Index = 0; Index < static_cast<int32>(EUnitAction::Num); ++Index)
		{
			const EUnitAction A = static_cast<EUnitAction>(Index);
			if (Arg == XWUnitAction::GetUnlockId(A).ToString() || Arg == GetUnitActionName(A)) { Out = A; return true; }
		}
		XW_DEV_LOG(TEXT("No action %s (ClearWoods / ClearRainforest / DrainMarsh / HarvestCopper / HarvestStone / HarvestFarmBonus)"), *Arg);
		return false;
	}

	void UnitActions(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Actions <person> (lists whether each action can be done and why)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		for (int32 Index = 0; Index < static_cast<int32>(EUnitAction::Num); ++Index)
		{
			const EUnitAction A = static_cast<EUnitAction>(Index);
			XW_DEV_LOG(TEXT("  %s (%s): %s"), GetUnitActionName(A), *XWUnitAction::GetUnlockId(A).ToString(),
				GetUnitActionResultName(XWUnitAction::CanDo(Who, A, World)));
		}
	}

	void UnitAct(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Unit.Act <person> <action> (done once on the tile underfoot)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		EUnitAction Action;
		if (!Who.IsSet() || !ParseUnitAction(Args[1], Action)) { return; }

		const FUnitActionOutcome Out = XWUnitAction::Perform(Who, Action, World);
		const FCity* City = World.GetCities().Find(Out.ReceivingCity);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s: %s | to %s | started as a tile work errand; yields arrive when it is done"), GetUnitActionName(Action),
			GetUnitActionResultName(Out.Result), City ? *City->Name : TEXT("-"));
	}

	// --- XW.Trade.Open --------------------------------------------------
	void TradeOpen(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Trade.Open <from city> <to city>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle From = XWDev::ParseCity(World, Args, 0);
		const FCityHandle To = XWDev::ParseCity(World, Args, 1);
		if (!From.IsSet() || !To.IsSet()) { return; }

		const ETradeResult Result = XWTrade::Establish(From, To, World);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Open trade route: %s (%d now)"), GetTradeResultName(Result), World.TradeRoutes.Num());
	}

	// --- XW.Tile.Show ---------------------------------------------------
	void TileShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Tile.Show <tile> (terrain, tier, ramp, distance to land, passability to neighbors)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Tile = FCString::Atoi(*Args[0]);
		if (!World.GetGrid().IsValidIndex(Tile)) { XW_DEV_LOG(TEXT("No tile %d"), Tile); return; }

		static const TCHAR* DirNames[] = { TEXT("E"), TEXT("NE"), TEXT("NW"), TEXT("W"), TEXT("SW"), TEXT("SE") };
		const FTile& T = World.GetMap().GetTile(Tile);
		const FTileTerrace& R = World.GetMap().GetTerrace(Tile);
		const FResourceDefinition* Res = XWResources::Find(T.Resource);
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
		XW_DEV_LOG(TEXT("tile %d | terrain %d elevation %d feature %d | resource %s | owner %s"), Tile, static_cast<int32>(T.Terrain),
			static_cast<int32>(T.Elevation), static_cast<int32>(T.Feature), Res ? *Res->DisplayName : TEXT("—"), Owner ? *Owner->Name : TEXT("none"));
		XW_DEV_LOG(TEXT("  tier %d | ramp %s | isolated %s | %d tiles to land"), R.Tier,
			R.HasSlope() ? DirNames[R.SlopeDir % 6] : TEXT("none"), R.bStranded ? TEXT("yes") : TEXT("no"), R.LandDistance);

		FMovementCostParams Params = World.MovementParams;
		Params.bCoastalWading = true;   // 按「会航海」看
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = World.GetGrid().GetNeighbor(Tile, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE) { continue; }
			const float Cost = XWMovement::GetMapStepCost(World.GetMap(), Tile, Nb, static_cast<EHexDirection>(D), Params);
			XW_DEV_LOG(TEXT("  -> %s tile %d (tier %d): %s"), DirNames[D], Nb, World.GetMap().GetTerrace(Nb).Tier,
				Cost > 0.0f ? *FString::Printf(TEXT("passable, cost %.0f"), Cost) : TEXT("blocked"));
		}
	}

	// --- XW.Wonder.List / Queue / Build ---------------------------------------
	void WonderList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();

		for (const FWonderDef& Def : XWWonder::GetAll())
		{
			const int32 Tile = World.GetMap().FindConstructedWonder(Def.Id);
			const FCity* Owner = World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id));

			FString Building;
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			for (int32 Index = 0; Index < Cities.Num(); ++Index)
			{
				const FCity* City = World.GetCities().Find(Cities[Index]);
				for (const FProductionItem& Item : City->ProductionQueue)
				{
					if (Item.Type == EProductionItemType::Wonder && Item.BuildingId == Def.Id)
					{
						Building += FString::Printf(TEXT("#%d %s %.0f/%.0f  "), Index, *City->Name,
							Item.AccumulatedProduction, Item.ProductionCost);
					}
				}
			}
			XW_DEV_LOG(TEXT("  %s (%s) | %.0f production | placement: %s | %s%s"), *Def.DisplayName, *Def.Id.ToString(),
				Def.ProductionCost, *Def.PlacementText,
				Tile != INDEX_NONE ? *FString::Printf(TEXT("built: %s tile %d"), Owner ? *Owner->Name : TEXT("unowned"), Tile) : TEXT("not built"),
				Building.IsEmpty() ? TEXT("") : *(TEXT(" | building: ") + Building));
		}
	}

	/** 解析 <城> <Id> [格]；不给格就在本城领土里找第一个能放的 */
	bool ParseWonderArgs(const FXWWorld& World, const TArray<FString>& Args, FCityHandle& OutCity, FName& OutId, int32& OutTile)
	{
		OutCity = XWDev::ParseCity(World, Args, 0);
		if (!OutCity.IsSet()) { return false; }
		OutId = FName(*Args[1]);
		if (!XWWonder::Find(OutId)) { XW_DEV_LOG(TEXT("No wonder %s (see XW.Wonder.List for Ids)"), *Args[1]); return false; }
		OutTile = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : XWWonder::FindPlaceableTile(World, OutCity, OutId);
		if (OutTile == INDEX_NONE) { XW_DEV_LOG(TEXT("No valid tile in this city's territory (unlocked? terrain fits?)")); return false; }
		return true;
	}

	void WonderQueue(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Wonder.Queue <city> <wonder Id> [tile] (queues it)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		XW_DEV_LOG(TEXT("Queued (tile %d): %s"), Tile, XWWonder::GetResultName(XWWonder::Enqueue(World, City, Id, Tile)));
	}

	void WonderBuild(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Wonder.Build <city> <wonder Id> [tile] (built at once)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FCityHandle City; FName Id; int32 Tile = INDEX_NONE;
		if (!ParseWonderArgs(World, Args, City, Id, Tile)) { return; }
		const EWonderResult Result = XWWonder::BuildNow(World, City, Id, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Built at once (tile %d): %s"), Tile, XWWonder::GetResultName(Result));
	}

	// --- XW.Story.List / Why / Play（写剧情的人用）-------------------------
	void StoryList(const TArray<FString>& Args)
	{
		const TArray<FStoryDef>& Stories = XWStory::GetStories();
		XW_DEV_LOG(TEXT("Story table %s: %d stories, %d speakers"), *XWStory::GetStoryDir(), Stories.Num(), XWStory::GetSpeakers().Num());
		for (const FStoryDef& S : Stories)
		{
			TArray<FString> Roles;
			for (const FStoryRole& R : S.Roles) { Roles.Add(FString::Printf(TEXT("%s (%s)"), *R.Name, GetStoryRoleSourceName(R.Source))); }
			XW_DEV_LOG(TEXT("  %s | %s | trigger %s | roles %s | %s%s%s | %d pages | %s"), *S.Id, GetStoryKindName(S.Kind), *S.Trigger,
				Roles.Num() > 0 ? *FString::Join(Roles, TEXT(", ")) : TEXT("none"),
				S.Kind == EStoryKind::Notice ? GetStoryOnceName(S.Once) : TEXT("unique"),
				S.After.Num() > 0 ? *FString::Printf(TEXT(", after %s"), *FString::Join(S.After, TEXT(" "))) : TEXT(""), S.bTutorial ? TEXT(", tutorial") : TEXT(""), S.Pages.Num(), *S.File);
		}
		if (Args.Num() > 0 && Args[0] == TEXT("all"))
		{
			XW_DEV_LOG(TEXT("Triggers:"));
			for (const FStoryTriggerDef& T : XWStory::GetTriggers())
			{
				XW_DEV_LOG(TEXT("  %s (%s%s%s): %s"), *T.Name, T.bWorld ? TEXT("world") : TEXT("presentation"), T.bSubject ? TEXT(", has subject") : TEXT(""), T.bOther ? TEXT(", has other") : TEXT(""), *T.Note);
			}
			TArray<FString> Fields;
			XWStory::DescribeFields(Fields);
			XW_DEV_LOG(TEXT("Condition fields:"));
			for (const FString& F : Fields) { XW_DEV_LOG(TEXT("  %s"), *F); }
		}
		else
		{
			XW_DEV_LOG(TEXT("(XW.Story.List all: also lists triggers and condition fields)"));
		}
	}

	void StoryWhy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Why <story Id> [person] (person plays the main role)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("No story %s"), *Args[0]); return; }
		FPersonHandle Main;
		if (Args.Num() >= 2) { Main = XWDev::ParsePerson(World, Args, 1); if (!Main.IsSet()) { return; } }
		TArray<FString> Lines;
		XWStory::Explain(World, *Story, Main, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryPlay(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Play <story Id> [people...] (plays without trigger or conditions; people bound to roles in order)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryDef* Story = XWStory::FindStory(Args[0]);
		if (!Story) { XW_DEV_LOG(TEXT("No story %s"), *Args[0]); return; }
		AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController());
		if (!PC) { XW_DEV_LOG(TEXT("No player controller")); return; }
		FStoryBinding Binding;
		Binding.MainRole = Story->Roles.Num() > 0 ? Story->Roles[0].Name : FString();
		for (int32 R = 0; R < Story->Roles.Num() && R + 1 < Args.Num(); ++R)
		{
			const FPersonHandle Person = XWDev::ParsePerson(World, Args, R + 1);
			if (!Person.IsSet()) { return; }
			Binding.Roles.Add(Story->Roles[R].Name, Person);
		}
		PC->PlayStory(Story->Id, Binding, /*bPreview*/ true);
		XW_DEV_LOG(TEXT("Playing %s (%s, %d pages, %d / %d roles bound)"), *Story->Id, GetStoryKindName(Story->Kind), Story->Pages.Num(), Binding.Roles.Num(), Story->Roles.Num());
	}

	void PersonExp(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Person.Exp <person> (shows their experience log)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWExperience::Describe(World, Person, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 角色档案：一个人的全部条目；export 写整局的 JSON 到 Saved/XW/Dossiers/ */
	void DossierShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dossier <person> | XW.Dossier export")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args[0] == TEXT("export"))
		{
			const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("Dossiers"), FString::Printf(TEXT("dossiers_%s_t%d.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), World.GetCurrentTurn()));
			const bool bOk = FFileHelper::SaveStringToFile(XWDossier::ExportJson(World), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			XW_DEV_LOG(TEXT("%s %s"), bOk ? TEXT("Exported") : TEXT("Failed to write"), *Path);
			return;
		}
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		const FPerson* PersonData = World.GetEntities().FindPerson(Person);
		const TArray<FDossierEntry>* List = PersonData ? &PersonData->Experiences.Notes : nullptr;   // 一生记录
		XW_DEV_LOG(TEXT("%d entries"), List ? List->Num() : 0);
		for (const FDossierEntry& E : List ? *List : TArray<FDossierEntry>())
		{
			XW_DEV_LOG(TEXT("  [%s %.2f] %s"), *E.Kind.ToString(), E.Importance, *XWDossier::Describe(E, XWDossier::EUse::Prompt));
		}
	}

	/** 关系网络：对象写法 —— self（心境）· civ:<序号> · god:<序号> · 人（名字或 #序号） */
	FNetNode ParseNetTarget(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At)) { XW_DEV_LOG(TEXT("Missing target (self | civ:<index> | god:<index> | person)")); return FNetNode(); }
		const FString& Arg = Args[At];
		if (Arg == TEXT("self")) { return FNetNode::MakeSelf(); }
		if (Arg.StartsWith(TEXT("civ:")))
		{
			const TArray<FString> One = { Arg.Mid(4) };
			const FCivilizationHandle Civ = XWDev::ParseCiv(World, One, 0);
			return FNetNode::Of(Civ);
		}
		if (Arg.StartsWith(TEXT("god:")))
		{
			TArray<FGodHandle> Gods;
			World.GetGods().GetAllGods(Gods);
			const int32 Index = FCString::Atoi(*Arg.Mid(4));
			if (!Gods.IsValidIndex(Index)) { XW_DEV_LOG(TEXT("No god #%d (%d in total)"), Index, Gods.Num()); return FNetNode(); }
			return FNetNode::Of(Gods[Index]);
		}
		return FNetNode::Of(XWDev::ParsePerson(World, Args, At));
	}

	void NetShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Net.Show <person> (relations, recent sources, archived count)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		if (!Person.IsSet()) { return; }
		TArray<FString> Lines;
		XWNetwork::Describe(World, FNetNode::Of(Person), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void NetRules(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Net.Rules <person> <person> (type relation, affinity, personality factors, social rules in effect)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = XWDev::ParsePerson(World, Args, 0);
		const FPersonHandle B = XWDev::ParsePerson(World, Args, 1);
		if (!A.IsSet() || !B.IsSet()) { return; }
		TArray<FString> Lines;
		XWBonds::DescribePair(World, A, B, Lines);
		XWRomance::DescribePair(World, A, B, Lines);   // 性向、吸引、暗恋、情欲、仰慕、婚俗
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void NetAdd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 4) { XW_DEV_LOG(TEXT("Usage: XW.Net.Add <person> <kind Id> <target: self | civ:<index> | god:<index> | person> <amount> (labels: > 0 sets, <= 0 clears)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Person = XWDev::ParsePerson(World, Args, 0);
		const FNetNode Target = ParseNetTarget(World, Args, 2);
		if (!Person.IsSet() || !Target.IsSet()) { return; }
		const FName Kind(*Args[1]);
		const float Amount = FCString::Atof(*Args[3]);
		const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
		FString Why;
		const bool bOk = Def && Def->bLabel
			? XWNetwork::SetLabel(World, FNetNode::Of(Person), Kind, Target, Amount > 0.0f, TEXT("Dev"), FNetNode(), &Why)
			: XWNetwork::Add(World, FNetNode::Of(Person), Kind, Target, Amount, TEXT("Dev"), FNetNode(), &Why);
		if (!bOk) { XW_DEV_LOG(TEXT("Not written: %s"), Why.IsEmpty() ? *FString::Printf(TEXT("unknown relation kind %s"), *Args[1]) : *Why); return; }
		TArray<FString> Lines;
		XWNetwork::Describe(World, FNetNode::Of(Person), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryTutorial(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() >= 1) { Mode->SetTutorialOn(FCString::Atoi(*Args[0]) != 0); }
		XW_DEV_LOG(TEXT("Tutorial: %s"), Mode->IsTutorialOn() ? TEXT("on") : TEXT("off"));
	}

	/** 存到 / 读自指定的槽（验证存读档用，不碰快速存档槽） */
	void DevSave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Save <slot name>")); return; }
		XW_DEV_LOG(TEXT("Saved to %s: %s"), *Args[0], Mode->SaveGameTo(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("done") : TEXT("failed"));
	}

	void DevLoad(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Dev.Load <slot name>")); return; }
		XW_DEV_LOG(TEXT("Load %s: %s"), *Args[0], Mode->LoadGameFrom(XWSaveFile::GetSlotPath(Args[0])) ? TEXT("done") : TEXT("failed"));
	}

	void StoryLog(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		TArray<FString> Lines;
		XWStoryEngine::DescribeRecords(*Mode->GetSimWorldForDev(), Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 20, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void StoryFire(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Story.Fire <trigger> [subject] [other] (fires a world trigger and resolves it at once)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FStoryTriggerDef* Trigger = XWStory::FindTrigger(Args[0]);
		if (!Trigger || !Trigger->bWorld) { XW_DEV_LOG(TEXT("%s is not a world trigger (see XW.Story.List all)"), *Args[0]); return; }
		FPersonHandle Subject, Other;
		if (Args.Num() >= 2) { Subject = XWDev::ParsePerson(World, Args, 1); if (!Subject.IsSet()) { return; } }
		if (Args.Num() >= 3) { Other = XWDev::ParsePerson(World, Args, 2); if (!Other.IsSet()) { return; } }
		const int32 Before = World.StoryState.Records.Num();
		XWStoryEngine::Note(World, Args[0], Subject, Other);
		XWStoryEngine::Resolve(World, /*bTurnStart*/ Args[0] == TEXT("TurnStart"));
		XW_DEV_LOG(TEXT("Fired %s: %d stories happened"), *Args[0], World.StoryState.Records.Num() - Before);
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(Mode->GetWorld()->GetFirstPlayerController())) { PC->ShowAwaitingStories(); }   // 玩家的弹出来
		TArray<FString> Lines;
		XWStoryEngine::DescribeRecords(World, World.StoryState.Records.Num() - Before, Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 讲故事者现在的张力、目标、要加压还是放松 */
	void StoryTeller(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FString> Lines;
		XWStoryEngine::DescribeTeller(World, XWYogStart::FindYogCivilization(World), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 本朝史：主角死了打印拼好的；还活着时按「现在死了」拼一份看 */
	void StoryHistory(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FString> Paragraphs = World.StoryState.ReignHistory;
		if (Paragraphs.Num() == 0)
		{
			XWStoryEngine::BuildReignHistory(World, World.GetProtagonist(), Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("Other")), Paragraphs);
			XW_DEV_LOG(TEXT("(the protagonist is alive: as if dying now)"));
		}
		else { XW_DEV_LOG(TEXT("Ending: %s"), *World.StoryState.EndingCause.ToString()); }
		for (const FString& P : Paragraphs) { XW_DEV_LOG(TEXT("%s"), *P); }
	}

	// --- 开局：列推荐的首都选址、不走选址界面直接选首都 ---
	void YogSites(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<int32> Tiles;
		XWYogStart::RecommendSites(World, World.YogStartParams.RecommendedSites, Tiles);
		XW_DEV_LOG(TEXT("%d recommended sites (by site score, high to low):"), Tiles.Num());
		for (int32 Tile : Tiles)
		{
			XW_DEV_LOG(TEXT("  tile %d (%d, %d): site score %.1f"), Tile, Tile % World.GetGrid().GetWidth(), Tile / World.GetGrid().GetWidth(), XWCivBirth::ScoreCitySite(Tile, World));
		}
	}

	void YogFound(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Yog.Found <tile | recommended> [city name] (choose the capital: the Yog civilization is born; recommended = the first recommended site)")); return; }
		int32 Tile = FCString::Atoi(*Args[0]);
		if (Args[0] == TEXT("recommended"))
		{
			TArray<int32> Sites;
			XWYogStart::RecommendSites(*Mode->GetSimWorldForDev(), 1, Sites);
			Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
		}
		const FString Name = Args.Num() >= 2 ? Args[1] : XWText::Str(TEXT("Demo.DefaultCapitalName"));
		const EYogStartResult Result = Mode->FoundYogCapital(Tile, Name);
		XW_DEV_LOG(TEXT("Found capital at tile %d, %s: %s"), Tile, *Name, GetYogStartResultName(Result));
	}

	/**
	 * 入口验收（入口与规则对齐 E9）：犹格之国现在每道能下的敕令下不下得成、为什么；开拓类有几条候选或被哪一道拦；
	 * 外加神官几位、本次临世待处理几份、开着的突发几份。新开局每次临世跑一次，对照「玩家只用界面能不能往下走」
	 */
	void EdictProbe(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { XW_DEV_LOG(TEXT("No Yog civilization")); return; }
		if (Args.Num() >= 2 && Args[0] == TEXT("issue"))   // 照谕令单预填的那一组下令（模拟玩家点「下达」）
		{
			const FEdictDef* D = XWEdicts::Find(FName(*Args[1]));
			FXWCommand Draft;
			FString Why;
			if (!D || !XWEdicts::FindLegalDraft(World, Civ, *D, &Draft, &Why)) { XW_DEV_LOG(TEXT("issue %s: no legal draft (%s)"), *Args[1], *Why); return; }
			const bool bExplore = D->Id == FName(TEXT("Explore"));
			if (bExplore || D->Id == FName(TEXT("SendExplore")) || D->Id == FName(TEXT("SendFoundCity")) || D->Id == FName(TEXT("SendExpedition")) || D->Id == FName(TEXT("SendTrial")))   // 开拓类：照谕令单挑候选第一条
			{
				TArray<XWRules::FExpandCandidate> All;
				XWRules::ListExpandCandidates(World, Civ, bExplore ? FName(TEXT("SendExplore")) : D->Id, All, true);
				const XWRules::FExpandCandidate* X = All.FindByPredicate([D](const XWRules::FExpandCandidate& Y) { return Y.Edict == D->Id && Y.Team.Num() > 0; });
				if (!X) { XW_DEV_LOG(TEXT("issue %s: no candidate (%s)"), *Args[1], *XWRules::GetExpandBlockReason(World, Civ, D->Id)); return; }
				Draft.Actor = X->Team[0];
				for (int32 K = 1; K < X->Team.Num(); ++K) { Draft.People.Add(X->Team[K]); }
				if (bExplore) { Draft.Tile = X->Tiles.Num() > 0 ? X->Tiles[0] : INDEX_NONE; } else { Draft.Tiles = X->Tiles; }
				Draft.City = X->Home;
				Draft.TargetCity = X->TargetCity;
				if (!X->Id.IsNone()) { Draft.Ids.Add(X->Id); }
				Draft.Reason = X->Why;
			}
			const FCommandResult R = Mode->IssuePlayerCommand(XWEdicts::MakeCommand(World, *D, Draft), Civ);
			XW_DEV_LOG(TEXT("issue %s: %s %s"), *Args[1], *R.Code, *R.Text);
			return;
		}
		if (Args.Num() >= 2 && Args[0] == TEXT("why"))   // 逐个对象列出下不成的原因（谕令单整张灰着时看是哪一关）
		{
			const FEdictDef* D = XWEdicts::Find(FName(*Args[1]));
			if (!D) { XW_DEV_LOG(TEXT("why %s: no such edict"), *Args[1]); return; }
			TArray<FEdictChoice> Targets;
			XWEdicts::ListTargets(World, Civ, *D, Targets);
			XWEdicts::MarkBlockedTargets(World, Civ, *D, Targets);
			XW_DEV_LOG(TEXT("why %s: %d targets"), *Args[1], Targets.Num());
			for (const FEdictChoice& T : Targets) { XW_DEV_LOG(TEXT("  %s: %s"), *T.Name.ToString(), T.Blocked.IsEmpty() ? TEXT("ok") : *T.Blocked.ToString()); }
			return;
		}
		int32 Officials = 0, Adults = 0;
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->bProtagonist) { continue; }
			if (XWLifeStage::IsAdult(*P)) { ++Adults; }
			if (XWOffices::GetOffice(World, H)) { ++Officials; }
		}
		XW_DEV_LOG(TEXT("probe turn %d court %d: people %d adults %d officials %d, unhandled %d, open sudden %d"), World.GetCurrentTurn(), World.Court.CourtNo,
			C->People.Num(), Adults, Officials, XWCourtDay::CountUnhandled(World), XWCases::CountOpenSudden(World, Civ));
		int32 Ok = 0, Locked = 0, Blocked = 0;
		for (const FEdictDef& D : XWEdicts::GetAll())
		{
			if (D.Route != FName(TEXT("Edict")) && D.Route != FName(TEXT("Free"))) { continue; }
			if (!XWEdicts::IsUnlocked(World, Civ, D)) { ++Locked; XW_DEV_LOG(TEXT("  [locked]  %s"), *D.Id.ToString()); continue; }
			const bool bExpand = D.Id == FName(TEXT("SendExplore")) || D.Id == FName(TEXT("Explore")) || D.Id == FName(TEXT("SendFoundCity")) || D.Id == FName(TEXT("SendExpedition")) || D.Id == FName(TEXT("SendTrial"));
			FString Why;
			bool bOk = false;
			if (bExpand)
			{
				TArray<XWRules::FExpandCandidate> All;
				XWRules::ListExpandCandidates(World, Civ, D.Id == FName(TEXT("Explore")) ? FName(TEXT("SendExplore")) : D.Id, All, true);
				int32 N = 0;
				for (const XWRules::FExpandCandidate& X : All) { if (X.Edict == D.Id && X.Team.Num() > 0) { ++N; } }
				bOk = N > 0;
				Why = bOk ? FString::Printf(TEXT("%d candidates"), N) : XWRules::GetExpandBlockReason(World, Civ, D.Id);
			}
			else { bOk = XWEdicts::FindLegalDraft(World, Civ, D, nullptr, &Why); }
			if (bOk) { ++Ok; } else { ++Blocked; }
			XW_DEV_LOG(TEXT("  %s %s %s"), bOk ? TEXT("[ok]     ") : TEXT("[blocked]"), *D.Id.ToString(), *Why);
		}
		XW_DEV_LOG(TEXT("probe: %d ok, %d blocked, %d locked"), Ok, Blocked, Locked);
	}

	XW_DEV_COMMAND(GXWDevUnitActions, "XW.Unit.Actions", "Lists whether each tile action can be done by this person. Usage: XW.Unit.Actions <person>", UnitActions)
	XW_DEV_COMMAND(GXWDevUnitAct, "XW.Unit.Act", "Does a tile action once on the tile underfoot. Usage: XW.Unit.Act <person> <action>", UnitAct)
	XW_DEV_COMMAND(GXWDevTradeOpen, "XW.Trade.Open", "Opens a trade route. Usage: XW.Trade.Open <from city> <to city>", TradeOpen)
	XW_DEV_COMMAND(GXWDevWonderList, "XW.Wonder.List", "Lists the 7 built wonders: cost, placement, who built it, who is building. Usage: XW.Wonder.List", WonderList)
	XW_DEV_COMMAND(GXWDevWonderQueue, "XW.Wonder.Queue", "Queues a built wonder. Usage: XW.Wonder.Queue <city> <wonder Id> [tile]", WonderQueue)
	XW_DEV_COMMAND(GXWDevWonderBuild, "XW.Wonder.Build", "Builds a wonder at once. Usage: XW.Wonder.Build <city> <wonder Id> [tile]", WonderBuild)
	XW_DEV_COMMAND(GXWDevTileShow, "XW.Tile.Show", "Shows a tile: elevation tier, ramp, distance to land, passability to neighbors. Usage: XW.Tile.Show <tile>", TileShow)
	XW_DEV_COMMAND(GXWDevStoryList, "XW.Story.List", "Lists the story table: kind, trigger, roles, once per story. Usage: XW.Story.List [all] (all = also triggers and condition fields)", StoryList)
	XW_DEV_COMMAND(GXWDevStoryWhy, "XW.Story.Why", "Explains why a story is met / not met now (condition by condition). Usage: XW.Story.Why <story Id> [person]", StoryWhy)
	XW_DEV_COMMAND(GXWDevEdictProbe, "XW.Edict.Probe", "Entry check (rules vs UI): for Yog's civ, every edict the player can issue now and why not; expand edicts list candidate counts or the blocking rule; plus officials, unhandled and sudden counts; issue <edict> issues the draft the edict sheet pre-fills. why <edict> lists each target and why it is blocked. Usage: XW.Edict.Probe [issue <edict Id> | why <edict Id>]", EdictProbe)
	XW_DEV_COMMAND(GXWDevStoryPlay, "XW.Story.Play", "Plays a story ignoring trigger and conditions (for UI checks). Usage: XW.Story.Play <story Id> [people...] (bound to roles in order)", StoryPlay)
	XW_DEV_COMMAND(GXWDevNetShow, "XW.Net.Show", "Relation network (redo 1a): a person's relation book, one line per tie with recent sources and the archived count. Usage: XW.Net.Show <person>", NetShow)
	XW_DEV_COMMAND(GXWDevNetRules, "XW.Net.Rules", "Relation network (redo 1b): between two people, the type relation and affinity, the first person's personality factors, and the social rules in effect. Usage: XW.Net.Rules <person> <person>", NetRules)
	XW_DEV_COMMAND(GXWDevNetAdd, "XW.Net.Add", "Relation network (redo 1a): writes one relation (reason Dev). Numbers add the amount (clamped 0~100); labels set when amount > 0, clear otherwise. Usage: XW.Net.Add <person> <kind Id> <self | civ:<index> | god:<index> | person> <amount>", NetAdd)
	XW_DEV_COMMAND(GXWDevDossier, "XW.Dossier", "Character dossier (fed to the language model): lists a person's entries, or writes the whole game's dossiers as JSON. Usage: XW.Dossier <person> | XW.Dossier export", DossierShow)
	XW_DEV_COMMAND(GXWDevPersonExp, "XW.Person.Exp", "Shows a person's experience log: count and spans per kind, with turn, other party and city. Usage: XW.Person.Exp <person>", PersonExp)
	XW_DEV_COMMAND(GXWDevStoryTutorial, "XW.Story.Tutorial", "Shows / sets this game's tutorial switch (tutorial stories play only when on). Usage: XW.Story.Tutorial [0 | 1]", StoryTutorial)
	XW_DEV_COMMAND(GXWDevStoryLog, "XW.Story.Log", "Lists recent story fragments: turn, Id, civ, roles, choice, summary. Usage: XW.Story.Log [count=20]", StoryLog)
	XW_DEV_COMMAND(GXWDevStoryFire, "XW.Story.Fire", "Fires a world trigger and resolves it at once (for story writing). Usage: XW.Story.Fire <trigger> [subject] [other]", StoryFire)
	XW_DEV_COMMAND(GXWDevStoryTeller, "XW.Story.Teller", "Shows the storyteller of Yog's civilization: tension now, target, pressure or relief (L8a). Usage: XW.Story.Teller", StoryTeller)
	XW_DEV_COMMAND(GXWDevStoryHistory, "XW.Story.History", "Prints the reign history (as if the protagonist died now when alive; L8a). Usage: XW.Story.History [cause]", StoryHistory)
	XW_DEV_COMMAND(GXWDevSave, "XW.Dev.Save", "Saves to a named slot (not the quick save slot). Usage: XW.Dev.Save <slot name>", DevSave)
	XW_DEV_COMMAND(GXWDevLoad, "XW.Dev.Load", "Loads a named slot. Usage: XW.Dev.Load <slot name>", DevLoad)
	XW_DEV_COMMAND(GXWDevYogSites, "XW.Yog.Sites", "Lists recommended capital sites (highest site scores). Usage: XW.Yog.Sites", YogSites)
	XW_DEV_COMMAND(GXWDevYogFound, "XW.Yog.Found", "Chooses the capital at start: the Yog civ is born and the protagonist founds and enters it (only in a new game before choosing). Usage: XW.Yog.Found <tile | recommended> [city name]", YogFound)
}
