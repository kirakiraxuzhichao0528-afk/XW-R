// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PlayerEvents.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTypes.h"
#include "Story/StoryEngine.h"
#include "World/BattleZones.h"
#include "World/Creeds.h"
#include "World/Observation.h"
#include "World/Rules.h"
#include "World/XWWorld.h"

namespace XWPlayerEvents
{
namespace
{
	const TCHAR* TableFile = TEXT("PlayerEvents.csv");

	TMap<FName, FPlayerEventDef>& Defs() { static TMap<FName, FPlayerEventDef> M; return M; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Name"), TEXT("Blocks"), TEXT("Ready"), TEXT("Text") };
		FXWCsvTable T;
		TMap<FName, FPlayerEventDef> Out;
		if (XWData::LoadCsv(TableFile, Required, T, OutErrors))
		{
			const int32 KindCol = T.FindColumn(TEXT("Kind")), NameCol = T.FindColumn(TEXT("Name")), BlockCol = T.FindColumn(TEXT("Blocks"));
			const int32 ReadyCol = T.FindColumn(TEXT("Ready")), TextCol = T.FindColumn(TEXT("Text"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FPlayerEventDef D;
				D.Kind = FName(*T.Get(Row, KindCol).TrimStartAndEnd());
				D.Name = T.Get(Row, NameCol).TrimStartAndEnd();
				const FString Blocks = T.Get(Row, BlockCol).TrimStartAndEnd();
				const FString Ready = T.Get(Row, ReadyCol).TrimStartAndEnd();
				D.Text = T.Get(Row, TextCol).TrimStartAndEnd();
				if (Blocks != TEXT("挡") && Blocks != TEXT("提醒")) { OutErrors.Add(T.Where(Row, TEXT("Blocks")) + TEXT(" 要写「挡」或「提醒」")); continue; }
				if (Ready != TEXT("有") && Ready != TEXT("没有")) { OutErrors.Add(T.Where(Row, TEXT("Ready")) + TEXT(" 要写「有」或「没有」")); continue; }
				if (D.Kind.IsNone() || Out.Contains(D.Kind)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" 是空的或重复")); continue; }
				D.bBlocks = Blocks == TEXT("挡");
				D.bReady = Ready == TEXT("有");
				Out.Add(D.Kind, MoveTemp(D));
			}
		}
		Defs() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("PlayerEvents"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	int32 TileOfPerson(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return INDEX_NONE; }
		if (P->IsOnMap()) { return P->TileIndex; }
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(H));
		return City ? City->CenterTile : INDEX_NONE;
	}

	FPlayerEvent ForCity(const FXWWorld& World, FName Kind, FCityHandle Handle)
	{
		const FCity* City = World.GetCities().Find(Handle);
		FPlayerEvent E = Make(Kind, City ? City->Name : FString());
		E.City = Handle;
		E.Tile = City ? City->CenterTile : INDEX_NONE;
		return E;
	}

	FPlayerEvent ForPerson(const FXWWorld& World, FName Kind, FPersonHandle Handle)
	{
		const FPerson* P = World.GetEntities().FindPerson(Handle);
		FPlayerEvent E = Make(Kind, P ? P->Name : FString());
		E.Person = Handle;
		E.Tile = TileOfPerson(World, Handle);
		return E;
	}

	FPlayerEvent ForCiv(const FXWWorld& World, FName Kind, FCivilizationHandle Other)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Other);
		return Make(Kind, C ? C->Name : FString());
	}
}

const FPlayerEventDef* FindDef(FName Kind)
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("PlayerEvents"), Errors);
	}
	return Defs().Find(Kind);
}

FPlayerEvent Make(FName Kind, const FString& Subject, int32 Count)
{
	FPlayerEvent E;
	E.Kind = Kind;
	const FPlayerEventDef* D = FindDef(Kind);
	E.bReady = D && D->bReady;
	E.bBlocking = D && D->bBlocks && D->bReady;
	E.Text = D ? D->Text : Kind.ToString();
	E.Text.ReplaceInline(TEXT("{Subject}"), *Subject);
	E.Text.ReplaceInline(TEXT("{Count}"), *FString::FromInt(Count));
	return E;
}

void Collect(const FXWWorld& World, FCivilizationHandle Civ, TArray<FPlayerEvent>& Out)
{
	Out.Reset();
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return; }

	// 剧情待选
	TArray<const FStoryRecord*> Stories;
	XWStoryEngine::GetAwaiting(World, Civ, Stories);
	for (const FStoryRecord* R : Stories)
	{
		FPlayerEvent E = Make(TEXT("Story"), R->Summary);
		E.StoryId = R->Id;
		if (R->Roles.Num() > 0) { E.Person = R->Roles[0].Person; E.Tile = TileOfPerson(World, E.Person); }
		Out.Add(MoveTemp(E));
	}

	// 交战里轮到本国的人（精英除外）或城
	TSet<FPersonHandle> Elites;
	XWRules::GetElitesOfCivilization(World, Civ, Elites);
	for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
	{
		const FBattleZone& Zone = World.BattleZones[Z];
		if (Zone.Cursor >= Zone.Order.Num()) { continue; }
		if (const FCityHandle CityHandle = Zone.CityAt(Zone.Cursor); CityHandle.IsSet())
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (City && City->Civilization == Civ) { Out.Add(ForCity(World, TEXT("BattleTurnCity"), CityHandle)); }   // 城出手的界面在 A-8
			continue;
		}
		const FPersonHandle Actor = XWBattle::GetCurrentActor(World, Z);
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (P && P->Civilization == Civ && !P->bRogue && P->IsOnMap() && P->IsStanding() && !Elites.Contains(Actor))
		{
			Out.Add(ForPerson(World, TEXT("BattleTurn"), Actor));
		}
	}

	// 有人没命令（A-7c）：普通人站在地图上、还有移动力，没在前往、没待命、不在交战；精英自己行动，商人走商路，都不算
	for (FPersonHandle H : CivData->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap() || !P->IsStanding() || P->bRogue || Elites.Contains(H)) { continue; }
		if (P->MovementLeft <= 0.0f || P->MoveGoal != INDEX_NONE || P->bStandby || World.PersonJobs.Contains(H)) { continue; }   // 托管中（A-7d）也不算
		if (XWBattle::FindZoneOf(World, H) != INDEX_NONE) { continue; }
		if (World.TradeRoutes.ContainsByPredicate([H](const FTradeRoute& R) { return R.Merchant == H; })) { continue; }
		Out.Add(ForPerson(World, TEXT("Idle"), H));
	}

	// 研究空了（这棵树有能研究的才算）
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		const EProgressTree Tree = (EProgressTree)T;
		if (CivData->Progress.GetCurrentResearch(Tree).IsNone() && CivData->Progress.ResearchQueue[T].Num() == 0   // 队列里排着、在等别的树的前置：不算空（A-9b）
			&& !XWProgress::PickNextResearch(Tree, CivData->Progress, World.GetTrees()).IsNone())
		{
			Out.Add(Make(TEXT("Research"), GetProgressTreeName(Tree)));
		}
	}

	// 生产队列空了、信仰动荡
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		if (City->ProductionQueue.Num() == 0) { Out.Add(ForCity(World, TEXT("Production"), H)); }
		if (City->UnrestTurn != INDEX_NONE) { Out.Add(ForCity(World, TEXT("FaithUnrest"), H)); }
	}

	// 别国的交易提议 / 议和提议
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Other : Civs)
	{
		const FCivilization* O = World.GetEntities().FindCivilization(Other);
		if (!O || Other == Civ) { continue; }
		if (O->DealOffers.Contains(Civ)) { Out.Add(ForCiv(World, TEXT("DealOffer"), Other)); }
		if (const FDiplomaticTie* Tie = O->Relations.Find(Civ); Tie && Tie->PeaceOfferTurn != INDEX_NONE) { Out.Add(ForCiv(World, TEXT("PeaceOffer"), Other)); }
	}

	// 提醒：能晋升、信条可选、能免费换政令卡
	for (FPersonHandle H : CivData->People)
	{
		const FPersonObservation Obs = XWObserve::ObservePerson(World, H);
		if (Obs.Actions.ContainsByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::Promote; })) { Out.Add(ForPerson(World, TEXT("Promote"), H)); }
	}
	for (const FCreedDef& Def : XWCreeds::GetAll())
	{
		if (XWCreeds::CanChoose(World, Civ, Def.Id) == ECreedResult::Ok) { Out.Add(Make(TEXT("Creed"), FString())); break; }
	}
	if (CivData->Policies.FreeSwaps > 0 && CivData->Policies.Slots.Num() > 0) { Out.Add(Make(TEXT("PolicySwap"), FString(), CivData->Policies.FreeSwaps)); }

	// 挡的在前（稳定排序：同类保持上面的先后）
	Out.StableSort([](const FPlayerEvent& A, const FPlayerEvent& B) { return A.bBlocking && !B.bBlocking; });
}

} // namespace XWPlayerEvents
