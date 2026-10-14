// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PlayerEvents.h"
#include "World/BattleState.h"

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
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Monsters.h"
#include "World/OuterGods.h"
#include "World/ProtagonistAbilities.h"
#include "Entity/GodTypes.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWPlayerEvents
{
namespace
{
	const TCHAR* TableFile = TEXT("PlayerEvents.csv");

	TMap<FName, FPlayerEventDef>& Defs() { static TMap<FName, FPlayerEventDef> M; return M; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Blocks"), TEXT("Ready") };
		FXWCsvTable T;
		TMap<FName, FPlayerEventDef> Out;
		if (XWData::LoadCsv(TableFile, Required, T, OutErrors))
		{
			const int32 KindCol = T.FindColumn(TEXT("Kind")), BlockCol = T.FindColumn(TEXT("Blocks"));
			const int32 ReadyCol = T.FindColumn(TEXT("Ready"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FPlayerEventDef D;
				D.Kind = FName(*T.Get(Row, KindCol).TrimStartAndEnd());
				D.Name = XWData::Text(TEXT("PlayerEvents"), D.Kind.ToString(), TEXT("Name"), &OutErrors);
				const FString Blocks = T.Get(Row, BlockCol).TrimStartAndEnd();
				const FString Ready = T.Get(Row, ReadyCol).TrimStartAndEnd();
				D.Text = XWData::Text(TEXT("PlayerEvents"), D.Kind.ToString(), TEXT("Text"));
				if (Blocks != TEXT("Block") && Blocks != TEXT("Remind")) { OutErrors.Add(T.Where(Row, TEXT("Blocks")) + TEXT(" must be Block or Remind")); continue; }
				if (Ready != TEXT("Yes") && Ready != TEXT("No")) { OutErrors.Add(T.Where(Row, TEXT("Ready")) + TEXT(" must be Yes or No")); continue; }
				if (D.Kind.IsNone() || Out.Contains(D.Kind)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" empty or duplicate")); continue; }
				D.bBlocks = Blocks == TEXT("Block");
				D.bReady = Ready == TEXT("Yes");
				Out.Add(D.Kind, MoveTemp(D));
			}
		}
		Defs() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("PlayerEvents"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (TPair<FName, FPlayerEventDef>& E : Defs()) { E.Value.Name = XWData::Text(TEXT("PlayerEvents"), E.Key.ToString(), TEXT("Name")); E.Value.Text = XWData::Text(TEXT("PlayerEvents"), E.Key.ToString(), TEXT("Text")); } });   // 切语言时重填显示文字（日语版 T-7）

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
		FPlayerEvent E = Make(Kind, C ? C->Name : FString());
		E.Civ = Other;
		return E;
	}

	/** 这座城现在有能排进生产队列的东西：区域、建筑、构筑神迹、修复（和城市面板的可建列表同一份局面）。项目不进生产队列，不算 */
	bool HasSomethingToEnqueue(const FXWWorld& World, FCityHandle City)
	{
		const FCityObservation Obs = XWObserve::ObserveCity(World, City);
		if (Obs.DistrictSites.Num() > 0 || Obs.WonderSites.Num() > 0) { return true; }
		return Obs.Actions.ContainsByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::EnqueueBuilding || C.Verb == ECommandVerb::EnqueueRepair; });
	}

	/** 这回合给他下过、而且成了的移动 / 前往 / 攻击（A-7c）：玩家下的才算（场景测试、开发命令同玩家），规则替托管的人下的不算 */
	bool OrderedThisTurn(const FXWWorld& World, FPersonHandle H)
	{
		const int32 Turn = World.GetCurrentTurn();
		for (int32 I = World.CommandLog.Num() - 1; I >= 0; --I)   // 日志按时间追加：从尾往前看到更早的回合就停
		{
			const FCommandLogEntry& E = World.CommandLog[I];
			if (E.Turn > Turn) { continue; }   // 逆流之门回退过：后来那几回合的记录不算
			if (E.Turn < Turn) { break; }
			if (E.Issuer != H || !E.Result.bOk || E.Source == ECommandSource::Rule || E.Source == ECommandSource::Model) { continue; }
			if (E.Verb == ECommandVerb::Move || E.Verb == ECommandVerb::GoTo || E.Verb == ECommandVerb::Attack) { return true; }
		}
		return false;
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

	// 有人没命令（A-7c）：普通人站在地图上、还有移动力，没在前往、没待命、不在交战、这回合还没被下过移动 / 攻击；精英自己行动，商人走商路，都不算
	for (FPersonHandle H : CivData->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap() || !P->IsStanding() || P->bRogue || Elites.Contains(H)) { continue; }
		if (P->MovementLeft <= 0.0f || P->MoveGoal != INDEX_NONE || P->bStandby || World.PersonJobs.Contains(H)) { continue; }   // 托管中（A-7d）也不算
		if (XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
		if (World.TradeRoutes.ContainsByPredicate([H](const FTradeRoute& R) { return R.Merchant == H; })) { continue; }
		if (OrderedThisTurn(World, H)) { continue; }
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
		if (City->ProductionQueue.Num() == 0)
		{
			FPlayerEvent E = ForCity(World, TEXT("Production"), H);
			if (!HasSomethingToEnqueue(World, H)) { E.bBlocking = false; }   // 一样都排不了：只提醒，不挡回合
			Out.Add(MoveTemp(E));
		}
		if (City->UnrestTurn != INDEX_NONE)
		{
			FPlayerEvent E = ForCity(World, TEXT("FaithUnrest"), H);
			E.PutOffKey = FString::Printf(TEXT("FaithUnrest|%s|%d"), *H.ToString(), City->UnrestTurn);   // 先拖着（B-b / B-d）
			Out.Add(MoveTemp(E));
		}
		if (City->bStarving) { Out.Add(ForCity(World, TEXT("Starving"), H)); }   // 饿肚子选谁死（B-d），不能先不管
	}

	// 自己人倒下（B-d）：地图上倒下的本国人（精英也算），满「倒下几回合死」没人救就死；有人托管去救的降成提醒
	const int32 Turn = World.GetCurrentTurn();
	for (FPersonHandle H : CivData->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap() || !P->IsIncapacitated() || P->DownedTurn == INDEX_NONE) { continue; }
		const int32 Left = FMath::Max(1, World.CombatParams.DownedDeathTurns) - (Turn - P->DownedTurn);
		FPlayerEvent E = Make(TEXT("Downed"), P->Name, FMath::Max(0, Left));
		E.Person = H;
		E.Tile = P->TileIndex;
		E.PutOffKey = FString::Printf(TEXT("Downed|%s|%d"), *H.ToString(), P->DownedTurn);
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			if (J.Value.Kind == EPersonJobKind::Rescue && J.Value.TargetTile == P->TileIndex) { E.bPutOff = true; break; }
		}
		Out.Add(MoveTemp(E));
	}

	// 别国来传教（B-d）：别国的人正对本国的城传教（暂停的不算）
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
	{
		if (!P.PreachCity.IsSet() || P.bPreachPaused || P.Civilization == Civ) { return; }
		const FCity* Target = World.GetCities().Find(P.PreachCity);
		if (!Target || Target->Civilization != Civ) { return; }
		const FCivilization* From = World.GetEntities().FindCivilization(P.Civilization);
		FPlayerEvent E = Make(TEXT("Preached"), XWText::Fmt(TEXT("Event.Preached"), TEXT("Civ"), FText::FromString(From ? From->Name : FString(TEXT("?"))), TEXT("Name"), FText::FromString(P.Name), TEXT("City"), FText::FromString(Target->Name)), P.PreachTurns);
		E.Person = H;
		E.City = P.PreachCity;
		E.Tile = P.TileIndex;
		E.PutOffKey = FString::Printf(TEXT("Preached|%s|%s|%d"), *H.ToString(), *P.PreachCity.ToString(), Turn - P.PreachTurns);
		Out.Add(MoveTemp(E));
	});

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
	if (CivData->Policies.bFreeSwapWindow && CivData->Policies.Slots.Num() > 0) { Out.Add(Make(TEXT("PolicySwap"), FString())); }   // 免费换卡窗口（B-e）

	// 亚当还能孕育（C-4）：开局那一个生过之后的机会，只提醒、攒着不过期
	if (World.AdamChildrenBorn > 0 && World.AdamOffers > 0) { Out.Add(Make(TEXT("AdamOffer"), FString(), World.AdamOffers)); }

	// 预兆（时·时隙低语·未来之影，C-1f）：有主角就一直有，只提醒
	if (XWProtagonist::FindProtagonist(World).IsSet())
	{
		auto Omen = [&Out](const FString& Text, int32 Tile)
		{
			FPlayerEvent E = Make(TEXT("Omen"), Text);
			E.Tile = Tile;
			Out.Add(MoveTemp(E));
		};
		auto At = [&World](int32 Tile)
		{
			const FHexOffset O = World.GetGrid().ToOffset(Tile);
			return FString::Printf(TEXT("[%d, %d]"), O.Col, O.Row);
		};

		// ① 巢穴：转入袭击、2 回合内要放怪、离犹格的城或人 10 格以内
		TArray<int32> Mine;
		for (FCityHandle H : Cities) { if (const FCity* C = World.GetCities().Find(H)) { Mine.Add(C->CenterTile); } }
		for (FPersonHandle H : CivData->People) { if (const FPerson* P = World.GetEntities().FindPerson(H); P && P->IsOnMap()) { Mine.Add(P->TileIndex); } }
		for (const FMonsterNest& Nest : World.MonsterNests)
		{
			if (!Nest.bRaiding || Nest.LastSpawnTurn == INDEX_NONE) { continue; }
			const int32 Left = FMath::Max(1, World.MonsterParams.RaidSpawnInterval) - (Turn - Nest.LastSpawnTurn);
			if (Left > 2) { continue; }
			if (!Mine.ContainsByPredicate([&World, &Nest](int32 T) { return World.GetGrid().GetDistance(T, Nest.Tile) <= 10; })) { continue; }
			Omen(XWText::Fmt(TEXT("Event.NestSoon"), TEXT("At"), FText::FromString(At(Nest.Tile)), TEXT("Turns"), XWText::Int(FMath::Max(1, Left))), Nest.Tile);
		}

		// ② 交战：有犹格的人在的区域，每个敌人下一手多半打谁
		for (const FBattleZone& Zone : World.BattleZones)
		{
			if (!Zone.Order.ContainsByPredicate([&World, Civ](FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return P && P->Civilization == Civ; })) { continue; }
			for (FPersonHandle Enemy : Zone.Order)
			{
				const FPerson* E = World.GetEntities().FindPerson(Enemy);
				if (!E || E->Civilization == Civ) { continue; }
				const FPersonHandle Target = XWRules::PredictAttackTarget(World, Enemy);
				const FPerson* T = World.GetEntities().FindPerson(Target);
				if (!T || T->Civilization != Civ) { continue; }
				Omen(XWText::Fmt(TEXT("Event.NextTarget"), TEXT("Enemy"), FText::FromString(E->Name), TEXT("Target"), FText::FromString(T->Name)), T->TileIndex);
			}
		}

		// ③ 外神：2 回合内降临
		{
			const float Threshold = FMath::Max(World.ClamorParams.Threshold, KINDA_SMALL_NUMBER);
			const float Speed = World.OuterGodParams.BaseApproachPerTurn * (1.0f + World.OuterGodParams.ClamorApproachScale * FMath::Max(0.0f, World.Clamor.GetLevel() / Threshold));
			TArray<FGodHandle> Gods;
			World.GetGods().GetAllGods(Gods);
			for (FGodHandle G : Gods)
			{
				const FGod* God = World.GetGods().Find(G);
				if (!God || God->Presence != EGodPresence::Beyond || !God->IsAlive() || Speed <= 0.0f) { continue; }
				const int32 Left = FMath::Max(1, FMath::CeilToInt((God->GetPantheonDistance() - World.OuterGodParams.ArrivalDistance) / Speed));
				if (Left <= 2) { Omen(XWText::Fmt(TEXT("Event.OuterGod"), TEXT("God"), FText::FromString(God->Name), TEXT("Turns"), XWText::Int(Left)), INDEX_NONE); }
			}
		}

		// ④ 谁在打我们的主意：交战、戒备，或关系值 ≤ −30
		for (FCivilizationHandle Other : Civs)
		{
			if (Other == Civ || !World.GetEntities().FindCivilization(Other)) { continue; }
			const EDiplomaticState State = XWRelations::GetState(World, Other, Civ);
			const float Opinion = XWDiplomacy::GetOpinion(World, Other, Civ);
			if (State == EDiplomaticState::Peace && Opinion > -30.0f) { continue; }
			Omen(XWText::Fmt(TEXT("Event.Hostile"), TEXT("Civ"), FText::FromString(World.GetEntities().FindCivilization(Other)->Name),
				TEXT("State"), FText::FromString(State == EDiplomaticState::Peace ? FString(XWText::Ptr(TEXT("Enum.OpinionLevel.Hostile"))) : FString(GetDiplomaticStateName(State))), TEXT("Opinion"), XWText::Signed(Opinion)), INDEX_NONE);
		}
	}

	// 先不管的、已派人去救的：降成提醒（B-d）
	for (FPlayerEvent& E : Out)
	{
		if (!E.PutOffKey.IsEmpty() && CivData->PutOffEvents.Contains(E.PutOffKey)) { E.bPutOff = true; }
		if (E.bPutOff) { E.bBlocking = false; }
	}

	// 挡的在前（稳定排序：同类保持上面的先后）
	Out.StableSort([](const FPlayerEvent& A, const FPlayerEvent& B) { return A.bBlocking && !B.bBlocking; });
}

bool CanPutOff(const FXWWorld& World, FCivilizationHandle Civ, const FString& Key)
{
	if (Key.IsEmpty()) { return false; }
	TArray<FPlayerEvent> Events;
	Collect(World, Civ, Events);
	return Events.ContainsByPredicate([&Key](const FPlayerEvent& E) { return E.PutOffKey == Key && E.bBlocking; });
}

void PutOff(FXWWorld& World, FCivilizationHandle Civ, const FString& Key)
{
	TArray<FPlayerEvent> Events;
	Collect(World, Civ, Events);
	FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return; }
	CivData->PutOffEvents.RemoveAll([&Events](const FString& Old)   // 情况已经变了的（人救起来了、传教停了、动荡结束了）清掉
	{
		return !Events.ContainsByPredicate([&Old](const FPlayerEvent& E) { return E.PutOffKey == Old; });
	});
	CivData->PutOffEvents.AddUnique(Key);
}

} // namespace XWPlayerEvents
