// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Pacts.h"
#include "World/Modifiers.h"

#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Authority.h"
#include "World/Exploration.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Relations.h"
#include "World/Romance.h"
#include "World/TradeRoutes.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

const TCHAR* GetWarGoalKindId(EWarGoalKind Kind)
{
	static const TCHAR* Ids[static_cast<int32>(EWarGoalKind::Num)] = { TEXT("City"), TEXT("Gold"), TEXT("Person"), TEXT("Site"), TEXT("Vassal") };
	return static_cast<int32>(Kind) < static_cast<int32>(EWarGoalKind::Num) ? Ids[static_cast<int32>(Kind)] : TEXT("None");
}

namespace
{
	const FPactParams& PP() { return XWParams::Get<FPactParams>(); }

	const FName AllyKind(TEXT("Ally"));
	const FName VassalKind(TEXT("VassalOf"));
	const FName EmbargoKind(TEXT("Embargo"));
	const FName MarriedFromKind(TEXT("MarriedFrom"));

	/** 援助别国的金币：附庸册封制下给得更多 */
	float AidGold(const FXWWorld& World, FCivilizationHandle Civ, float Amount)
	{
		return Amount * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(Civ), TEXT("AidGoldPct")).Percent / 100.0f);
	}

	// --- 战争目标表（`WarGoals.csv`）---
	TArray<FWarGoalDef>& GoalDefs() { static TArray<FWarGoalDef> A; return A; }
	bool& GoalsLoaded() { static bool b = false; return b; }

	void LoadGoals(TArray<FString>& OutErrors)
	{
		TArray<FWarGoalDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("WarGoals.csv"), { TEXT("Id"), TEXT("Amount"), TEXT("Score"), TEXT("AIValue") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FWarGoalDef D;
				const FString Id = T.Get(Row, T.FindColumn(TEXT("Id")));
				if (!XWData::FindEnumByName(Id, &GetWarGoalKindId, D.Kind)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown war goal")); continue; }
				D.Amount = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Amount"))));
				D.Score = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Score"))));
				D.AIValue = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("AIValue"))));
				XWData::Text(TEXT("WarGoals"), Id, TEXT("Name"), &OutErrors);
				Out.Add(D);
			}
		}
		GoalDefs() = MoveTemp(Out);
		GoalsLoaded() = true;
	}

	FXWDataTableRegistrar GGoals(TEXT("WarGoals"), [](TArray<FString>& OutErrors) { LoadGoals(OutErrors); });

	FNetNode N(FCivilizationHandle C) { return FNetNode::Of(C); }

	bool CivAlive(const FXWWorld& World, FCivilizationHandle C) { return C.IsSet() && World.GetEntities().FindCivilization(C) != nullptr; }

	FCommandResult PactOk()
	{
		FCommandResult R;
		R.bOk = true;
		return R;
	}

	FCommandResult PactFail(const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = false;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	FCommandResult Refused(const FXWWorld& World, FCivilizationHandle Target)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Target);
		return PactFail(TEXT("ForeignRefused"), XWText::Fmt(TEXT("Command.PactRefused"), TEXT("Civ"), FText::FromString(C ? C->Name : FString())));
	}

	void Note(FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Other, FName Id, int32 Count = 0)
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::PactChanged;
		E.Civ = Civ;
		E.OtherCiv = Other;
		E.Id = Id;
		E.Count = Count;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 共同的敌人：两国都在和它交战 */
	int32 CommonEnemies(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		int32 Count = 0;
		for (FCivilizationHandle E : Civs)
		{
			if (E != A && E != B && XWRelations::IsAtWar(World.GetEntities(), A, E) && XWRelations::IsAtWar(World.GetEntities(), B, E)) { ++Count; }
		}
		return Count;
	}

	/** 两国有没有一方在和另一方的盟友交战（不能结盟） */
	bool AtWarWithAlliesOf(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle X : Civs)
		{
			if (X == A || X == B) { continue; }
			if ((XWPacts::AreAllies(World, B, X) && XWRelations::IsAtWar(World.GetEntities(), A, X)) || (XWPacts::AreAllies(World, A, X) && XWRelations::IsAtWar(World.GetEntities(), B, X))) { return true; }
		}
		return false;
	}

	/** 结盟估价（对方的王怎么看） */
	float AllianceScore(const FXWWorld& World, FCivilizationHandle Asker, FCivilizationHandle Answerer)
	{
		const FPactParams& P = PP();
		const float Theirs = FMath::Max(1.0f, XWPacts::GetPower(World, Answerer));
		return XWDiplomacy::GetOpinion(World, Answerer, Asker) - P.AllianceOpinion + P.AllianceCommonEnemy * CommonEnemies(World, Asker, Answerer)
			+ P.AlliancePowerWeight * (XWPacts::GetPower(World, Asker) / Theirs - 1.0f);
	}

	/** 一国加入一场仗（被召集、宗藩互保、施压的站队）：不算它宣的仗，不加厌战 */
	FWarRecord* FindWarMutable(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		return World.Pacts.Wars.FindByPredicate([By, Target](const FWarRecord& W) { return W.By == By && W.Target == Target; });
	}

	int32 CountAdults(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		int32 N = 0;
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { const FPerson* P = World.GetEntities().FindPerson(H); N += P && !P->IsMonster() && XWLifeStage::IsAdult(*P); }
		return N;
	}

	/** 开战：记一场（目标空着；宣战的指令随后填，盟友参战、独立战争没有目标） */
	void OpenWar(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		if (FindWarMutable(World, By, Target)) { return; }
		FWarRecord& W = World.Pacts.Wars.AddDefaulted_GetRef();
		W.By = By;
		W.Target = Target;
		W.StartTurn = World.GetCurrentTurn();
		W.TargetAdults = CountAdults(World, Target);
	}

	/** 这一场的战果：占城 + 杀伤 + 目标到手，封顶 */
	float ScoreOf(const FXWWorld& World, const FWarRecord& W)
	{
		const FWarScoreParams& P = XWParams::Get<FWarScoreParams>();
		float S = (W.CitiesTaken + W.CapitalsTaken) * P.ScorePerCity;   // 首都算两座
		if (W.TargetAdults > 0) { S += 100.0f * static_cast<float>(W.TargetDeaths) / static_cast<float>(W.TargetAdults) * P.ScorePerDeathPct; }
		if (XWPacts::IsGoalTaken(World, W)) { S += P.ScoreGoalTaken; }
		return FMath::Clamp(S, 0.0f, P.ScoreMax);
	}

	void JoinWar(FXWWorld& World, FCivilizationHandle Joiner, FCivilizationHandle Enemy, FName Why)
	{
		if (!CivAlive(World, Joiner) || !CivAlive(World, Enemy) || Joiner == Enemy || XWRelations::IsAtWar(World.GetEntities(), Joiner, Enemy)) { return; }
		XWDiplomacy::SetState(World, Joiner, Enemy, EDiplomaticState::War, World.GetCurrentTurn());
		OpenWar(World, Joiner, Enemy);
		Note(World, Joiner, Enemy, Why);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Pacts] %s joins the war against %s (%s)"), *World.GetEntities().FindCivilization(Joiner)->Name, *World.GetEntities().FindCivilization(Enemy)->Name, *Why.ToString());
	}

	/** 背盟：同盟解除、盟友记一笔 */
	void Betray(FXWWorld& World, FCivilizationHandle Traitor, FCivilizationHandle Ally)
	{
		XWNetwork::SetLabel(World, N(Traitor), AllyKind, N(Ally), false, TEXT("Betrayed"));
		XWRelations::AddOpinion(World, Ally, Traitor, EOpinionSource::BetrayedAlliance, PP().BetrayalOpinion);
		Note(World, Traitor, Ally, TEXT("Betrayed"));
	}

	/** 让出一处：落叶之地把宝图交到对方首都；神迹那一格连同周围一圈划给对方离它最近的城（城中心、有楼的格不划） */
	void GiveSite(FXWWorld& World, int32 Tile, FCivilizationHandle Giver, FCivilizationHandle Receiver)
	{
		if (const FLeafSite* Leaf = World.Exploration.Leaves.FindByPredicate([Tile](const FLeafSite& L) { return L.Tile == Tile; }))
		{
			const FCityHandle Capital = World.GetCities().GetCapitalOf(Receiver);
			if (Leaf->Map.IsSet() && Capital.IsSet()) { XWItems::MoveTo(World, Leaf->Map, FItemLocation::InCity(Capital)); }
			return;
		}
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(Receiver, Mine);
		FCityHandle To;
		int32 Best = MAX_int32;
		for (FCityHandle H : Mine)   // 注册表序：同距离取前面的
		{
			const FCity* C = World.GetCities().Find(H);
			const int32 D = C ? World.GetGrid().GetDistance(C->CenterTile, Tile) : MAX_int32;
			if (D < Best) { Best = D; To = H; }
		}
		if (!To.IsSet()) { return; }
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Tile, 1, Disk);
		for (int32 T : Disk)
		{
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
			if (!Owner || Owner->Civilization != Giver || Owner->CenterTile == T || World.GetDistricts().HasDistrictAt(T)) { continue; }
			World.GetCities().TransferTile(To, T);
		}
	}

	/** 联姻：对方的王挑谁（未婚成年王族，王自己除外，婚俗允许；年长的先） */
	/** 别国 From 来求和亲、还没过期的话，它提的那个人 */
	FPersonHandle FindMarriageOffer(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To)
	{
		const int32 Turn = World.GetCurrentTurn();
		if (XWNetwork::GetCount(World, FNetNode::Of(From), FNetNode::Of(To), TEXT("PactMarriageOffer")) <= Turn) { return FPersonHandle(); }
		const FCivilization* C = World.GetEntities().FindCivilization(From);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsStanding() && XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(To), TEXT("MarriageOffered")) > Turn) { return H; }
		}
		return FPersonHandle();
	}

	FPersonHandle PickRoyalMatch(const FXWWorld& World, FPersonHandle Ours, FCivilizationHandle Their)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Their);
		if (!C) { return FPersonHandle(); }
		FPersonHandle Best;
		int32 BestAge = -1;
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || H == World.GetRulerOf(Their) || !XWRomance::IsRoyal(World, H) || !XWFamily::CanMarry(World, Ours, H)) { continue; }
			if (P->Age > BestAge || (P->Age == BestAge && H.Index < Best.Index)) { Best = H; BestAge = P->Age; }
		}
		return Best;
	}

	/** 上一年国库进的金币（朝贡的底数）：持有的账里进 Civ 国库的金币，不算自己转自己、不算朝贡 */
	float LastYearTreasuryIncome(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const int32 TPY = FMath::Max(1, World.AgingParams.TurnsPerYear);
		const int32 LastYear = World.GetCurrentTurn() / TPY - 1;
		const FHolder Me = FHolder::Treasury(Civ);
		float Sum = 0.0f;
		XWHoldings::ForEachEntry(World, [&](const FLedgerEntry& E)
		{
			if (E.Year == LastYear && E.Yield == EYieldType::Gold && E.To == Me && !(E.From == Me) && E.Reason != FName(TEXT("Tribute")) && E.Amount > 0.0f) { Sum += E.Amount; }
		});
		return Sum;
	}

	/** 商路的两个钩子（商路不回头调盟约）：互市的每条金币 +，禁运的两国之间开不了、在跑的断 */
	float PactRouteGold(const FXWWorld& World, FCityHandle Home, FCityHandle Target)
	{
		const FCity* H = World.GetCities().Find(Home);
		const FCity* T = World.GetCities().Find(Target);
		if (!H || !T || H->Civilization == T->Civilization) { return 0.0f; }
		const int32 Until = XWNetwork::GetCount(World, N(H->Civilization), N(T->Civilization), TEXT("PactMarket"));
		return Until > World.GetCurrentTurn() ? PP().MarketRouteGold : 0.0f;
	}

	bool PactRouteBlocked(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		return A != B && XWPacts::IsEmbargoed(World, A, B);
	}

	FXWRoutePairRegistrar GRouteHooks(&PactRouteGold, &PactRouteBlocked);

	// 联姻不带血脉入籍接位：没人接时照选举兜底

	// ------------------------------------------------------------------
	// 听事件
	// ------------------------------------------------------------------

	/** 宣战：被打的一方的宗主、藩属自动参战；盟友被召集（规则兜底按关系值答，玩家记一次召集）；对宗主宣战就是求独立 */
	void OnWarDeclared(FXWWorld& World, FCivilizationHandle Declarer, FCivilizationHandle Target)
	{
		OpenWar(World, Declarer, Target);   // 记一场（目标由宣战的指令填）
		if (XWNetwork::HasLabel(World, N(Declarer), VassalKind, N(Target)))   // 求独立
		{
			XWNetwork::SetLabel(World, N(Declarer), VassalKind, N(Target), false, TEXT("Independence"));
			Note(World, Declarer, Target, TEXT("Independence"));
		}
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle X : Civs)
		{
			if (X == Declarer || X == Target || !CivAlive(World, X)) { continue; }
			if (PP().VassalFollowWar && XWNetwork::HasLabel(World, N(X), VassalKind, N(Declarer)) && !XWRelations::IsAtWar(World.GetEntities(), X, Target))   // 宗主宣战，附庸跟
			{
				JoinWar(World, X, Target, TEXT("FollowSuzerain"));
				continue;
			}
			const bool bSuzerain = XWNetwork::HasLabel(World, N(Target), VassalKind, N(X));
			const bool bVassal = XWNetwork::HasLabel(World, N(X), VassalKind, N(Target));
			if (bSuzerain || bVassal) { JoinWar(World, X, Declarer, bSuzerain ? FName(TEXT("ProtectVassal")) : FName(TEXT("DefendSuzerain"))); continue; }
			if (!XWPacts::AreAllies(World, X, Target) || XWRelations::IsAtWar(World.GetEntities(), X, Declarer)) { continue; }
			if (XWPacts::AreAllies(World, X, Declarer)) { continue; }   // 两边都是盟友：不管
			if (World.IsPlayerControlled(X))
			{
				FAllyCall& Call = World.Pacts.Calls.AddDefaulted_GetRef();
				Call.Called = X;
				Call.Ally = Target;
				Call.Enemy = Declarer;
				Call.Turn = World.GetCurrentTurn();
				Note(World, X, Target, TEXT("AllyCall"));
			}
			else if (XWDiplomacy::GetOpinion(World, X, Target) >= PP().AllyCallOpinion) { JoinWar(World, X, Declarer, TEXT("AllyCall")); }
			else { Betray(World, X, Target); }
		}
	}

	/**
	 * 议和成了（按战果）：两国之间的每一场了结——宣战方的战果到了目标要的线就照目标给，
	 * 没到线按「战果 ÷ 线」折价（城、人、那一处、称臣折成估价的金币；金币按比例），战果 0 是白和
	 */
	void OnPeaceMade(FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Accepter)
	{
		TArray<FWarRecord> Done;
		for (int32 I = 0; I < World.Pacts.Wars.Num(); ++I)
		{
			const FWarRecord& W = World.Pacts.Wars[I];
			if ((W.By == Proposer && W.Target == Accepter) || (W.By == Accepter && W.Target == Proposer)) { Done.Add(W); World.Pacts.Wars.RemoveAt(I--); }
		}
		for (const FWarRecord& W : Done)
		{
			const FWarGoalDef* D = W.Kind < static_cast<uint8>(EWarGoalKind::Num) ? XWPacts::FindGoalDef(static_cast<EWarGoalKind>(W.Kind)) : nullptr;
			const float Score = ScoreOf(World, W);
			const float Share = D ? FMath::Clamp(Score / FMath::Max(1.0f, D->Score), 0.0f, 1.0f) : 0.0f;
			if (Share > 0.0f) { XWPacts::GiveGoal(World, W, Share); }
			Note(World, W.By, W.Target, Share >= 1.0f ? FName(TEXT("WarResult.Taken")) : Share > 0.0f ? FName(TEXT("WarResult.Partial")) : FName(TEXT("WarResult.White")), FMath::RoundToInt(Share * 100.0f));
		}
	}

	/** 占城记进战果：新主对原主宣的那一场 + 1（首都再 + 1） */
	void OnCityCaptured(FXWWorld& World, FCityHandle City, FCivilizationHandle NewOwner, FCivilizationHandle OldOwner)
	{
		FWarRecord* W = FindWarMutable(World, NewOwner, OldOwner);
		if (!W) { return; }
		++W->CitiesTaken;
		const FCity* C = World.GetCities().Find(City);
		if (C && C->bIsCapital) { ++W->CapitalsTaken; }   // 记事那一刻还挂着首都的算首都
	}

	void OnPactEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Chronicle) { return; }
		const EChronicleKind K = static_cast<EChronicleKind>(Event.ChronicleKind);
		if (K == EChronicleKind::WarDeclared) { OnWarDeclared(World, Event.Civ, Event.OtherCiv); }
		else if (K == EChronicleKind::PeaceMade) { OnPeaceMade(World, Event.Civ, Event.OtherCiv); }
		else if (K == EChronicleKind::CityCaptured) { OnCityCaptured(World, Event.City, Event.Civ, Event.OtherCiv); }
	}

	/** 出生：盟约这一侧不记东西（联姻不留血脉、宣称） */
	void OnPactSignal(FXWWorld&, const FString&, FPersonHandle) {}

	/** 死人：打仗时对方成年人死了记进战果；联姻的一方死了两国的恩减一笔 */
	void OnPactDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle, FName)
	{
		const FPerson* P = World.GetEntities().FindPerson(Dead);
		if (!P || P->IsMonster()) { return; }
		if (P->Civilization.IsSet() && XWLifeStage::IsAdult(*P))
		{
			for (FWarRecord& W : World.Pacts.Wars) { if (W.Target == P->Civilization) { ++W.TargetDeaths; } }
		}
		auto Halve = [&World](FCivilizationHandle A, FCivilizationHandle B)   // 联姻的一方死了：两国彼此的恩减一笔定额（恩、怨里没有单独的联姻账可减半）
		{
			const float Loss = FMath::Max(0.0f, XWParams::Get<FPactParams>().MarriageDeathGoodwillLoss);
			for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : { TPair<FCivilizationHandle, FCivilizationHandle>(A, B), TPair<FCivilizationHandle, FCivilizationHandle>(B, A) })
			{
				const float Now = XWNetwork::Get(World, N(Pair.Key), TEXT("Goodwill"), N(Pair.Value));
				if (Now > 0.0f && Loss > 0.0f) { XWNetwork::Add(World, N(Pair.Key), TEXT("Goodwill"), N(Pair.Value), -FMath::Min(Now, Loss), TEXT("SpouseDied")); }
			}
		};
		for (FPersonHandle Who : { Dead, XWKin::GetSpouse(World, Dead) })
		{
			const FRelationBook* Book = Who.IsSet() ? XWNetwork::FindBook(World, FNetNode::Of(Who)) : nullptr;
			if (!Book) { continue; }
			for (const FRelationTie& T : Book->Ties)
			{
				if (T.HasLabel(MarriedFromKind) && T.Target.AsCivilization() != P->Civilization) { Halve(T.Target.AsCivilization(), P->Civilization); }
			}
		}
	}

	FXWEventListenerRegistrar GPactListener(&OnPactEvent, &OnPactSignal, &OnPactDeath);

	void TickCalls(FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		for (int32 I = World.Pacts.Calls.Num() - 1; I >= 0; --I)
		{
			const FAllyCall Call = World.Pacts.Calls[I];
			const bool bGone = !CivAlive(World, Call.Ally) || !CivAlive(World, Call.Enemy) || !XWRelations::IsAtWar(World.GetEntities(), Call.Ally, Call.Enemy) || !XWPacts::AreAllies(World, Call.Called, Call.Ally);
			if (bGone || XWRelations::IsAtWar(World.GetEntities(), Call.Called, Call.Enemy)) { World.Pacts.Calls.RemoveAt(I); continue; }
			if (Turn - Call.Turn < PP().AllyCallTurns) { continue; }
			Betray(World, Call.Called, Call.Ally);   // 几回合内没出兵：背盟
			World.Pacts.Calls.RemoveAt(I);
		}
	}

	// ------------------------------------------------------------------
	// 敕令
	// ------------------------------------------------------------------

	const TSet<FName>& PactEdicts()
	{
		static const TSet<FName> S = { TEXT("Alliance"), TEXT("BreakAlliance"), TEXT("AidAlly"), TEXT("RefuseAlly"), TEXT("Vassalize"), TEXT("ReleaseVassal"), TEXT("MarriageAlliance"), TEXT("AcceptMarriage"),
			TEXT("MarketTrade"), TEXT("Embargo"), TEXT("Loan"), TEXT("Aid"), TEXT("Teach") };
		return S;
	}

	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key) { return PactFail(Code, XWText::Str(Key)); }

}

namespace XWPacts
{

float GetPower(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return 0.0f; }
	float Sum = 0.0f;
	for (FPersonHandle H : C->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && !P->IsMonster()) { Sum += P->GetDivinityCeiling(); }
	}
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	return Sum + Cities.Num() * PP().PowerPerCity;
}

bool AreAllies(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return A.IsSet() && B.IsSet() && A != B && XWNetwork::HasLabel(World, N(A), AllyKind, N(B));
}

FCivilizationHandle GetSuzerain(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, N(Civ));
	if (!Book) { return FCivilizationHandle(); }
	for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(VassalKind) && CivAlive(World, T.Target.AsCivilization())) { return T.Target.AsCivilization(); } }
	return FCivilizationHandle();
}

bool IsEmbargoed(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return XWNetwork::HasLabel(World, N(A), EmbargoKind, N(B)) || XWNetwork::HasLabel(World, N(B), EmbargoKind, N(A));
}

const FWarGoalDef* FindGoalDef(EWarGoalKind Kind)
{
	if (!GoalsLoaded()) { TArray<FString> E; LoadGoals(E); XWData::LogErrors(TEXT("WarGoals"), E); }
	return GoalDefs().FindByPredicate([Kind](const FWarGoalDef& D) { return D.Kind == Kind; });
}

const FWarRecord* FindWar(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
{
	return World.Pacts.Wars.FindByPredicate([By, Target](const FWarRecord& W) { return W.By == By && W.Target == Target; });
}

void ClearMarriageOffer(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To)
{
	XWNetwork::AddCount(World, FNetNode::Of(From), FNetNode::Of(To), TEXT("PactMarriageOffer"), -XWNetwork::GetCount(World, FNetNode::Of(From), FNetNode::Of(To), TEXT("PactMarriageOffer")));
	const FCivilization* C = World.GetEntities().FindCivilization(From);
	for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
	{
		if (const int32 V = XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(To), TEXT("MarriageOffered")); V != 0) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(To), TEXT("MarriageOffered"), -V); }
	}
}

bool ReadGoal(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle By, FWarRecord& Out)
{
	EWarGoalKind K = EWarGoalKind::Num;
	if (C.Ids.Num() == 0 || !XWData::FindEnumByName(C.Ids[0].ToString(), &GetWarGoalKindId, K)) { return false; }
	Out = FWarRecord();
	Out.By = By;
	Out.Target = C.TargetCiv;
	Out.Kind = static_cast<uint8>(K);
	Out.City = C.TargetCity;
	Out.Person = C.Target;
	Out.Tile = C.Tile;
	const FWarGoalDef* D = FindGoalDef(K);
	Out.Amount = K != EWarGoalKind::Gold ? 0.0f : C.Amount > 0.0f ? C.Amount : FMath::RoundToFloat(XWHoldings::Get(World, FHolder::Treasury(C.TargetCiv), EYieldType::Gold) * (D ? D->Amount : 0.0f));
	return true;
}

bool IsGoalValid(const FXWWorld& World, const FWarRecord& G)
{
	const FCivilizationHandle T = G.Target;
	switch (static_cast<EWarGoalKind>(G.Kind))
	{
	case EWarGoalKind::City:   { const FCity* C = World.GetCities().Find(G.City); return C && C->Civilization == T && !C->bIsCapital; }
	case EWarGoalKind::Gold:   return G.Amount > 0.0f;
	case EWarGoalKind::Person: { const FPerson* P = World.GetEntities().FindPerson(G.Person); return P && P->Civilization == T && !P->IsMonster() && !P->bProtagonist && !XWDiplomacy::GetPrisonOf(World, G.Person).IsSet(); }
	case EWarGoalKind::Site:
	{
		if (World.Exploration.Leaves.ContainsByPredicate([&G](const FLeafSite& L) { return L.Tile == G.Tile; })) { return true; }
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(G.Tile));
		return Owner && Owner->Civilization == T && World.Exploration.Sites.ContainsByPredicate([&G](const FExploreSite& S) { return S.Tile == G.Tile && S.Kind == EExploreSiteKind::Wonder && !S.bDone; });
	}
	case EWarGoalKind::Vassal: return !GetSuzerain(World, T).IsSet() && !GetSuzerain(World, G.By).IsSet();
	default:                   return false;
	}
}

bool PickGoal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<EWarGoalKind>& Allowed, FWarRecord& Out)
{
	const FCity* Home = World.GetCities().Find(World.GetCities().GetCapitalOf(By));
	// 夺城、夺圣地只挑本国见过、认得的（视野与认知卡「只读认知」）；没有认知时不过滤（同扩边）
	const FCivilizationKnowledge* Known = World.GetKnowledge(By);
	if (Known && !Known->IsValid()) { Known = nullptr; }
	float Best = -1.0f;
	bool bFound = false;
	for (int32 K = 0; K < static_cast<int32>(EWarGoalKind::Num); ++K)
	{
		const EWarGoalKind Kind = static_cast<EWarGoalKind>(K);
		const FWarGoalDef* D = FindGoalDef(Kind);
		if (!D || (Allowed.Num() > 0 && !Allowed.Contains(Kind))) { continue; }
		FWarRecord G;
		G.By = By;
		G.Target = Target;
		G.Kind = static_cast<uint8>(Kind);
		if (Kind == EWarGoalKind::City)   // 离我首都最近、本国见过城中心的非首都城
		{
			TArray<FCityHandle> Theirs;
			World.GetCities().GetCitiesOf(Target, Theirs);
			int32 Dist = MAX_int32;
			for (FCityHandle H : Theirs)
			{
				const FCity* C = World.GetCities().Find(H);
				if (C && !C->bIsCapital && Known && !Known->IsExplored(C->CenterTile))   // 长跑诊断：没见过被排除的候选
				{
					XWDiag::Count(TEXT("BelievedMap"), TEXT("PactSeizeCity"), By.Index);
					continue;
				}
				const int32 Dd = C && !C->bIsCapital && Home ? World.GetGrid().GetDistance(C->CenterTile, Home->CenterTile) : MAX_int32;
				if (Dd < Dist) { Dist = Dd; G.City = H; }
			}
		}
		else if (Kind == EWarGoalKind::Gold) { G.Amount = FMath::RoundToFloat(XWHoldings::Get(World, FHolder::Treasury(Target), EYieldType::Gold) * D->Amount); }
		else if (Kind == EWarGoalKind::Person)   // 王要报仇的那个人（个人目标「复仇」指向对方的人）
		{
			FNetNode Aim;
			const FPersonHandle King = World.GetRulerOf(By);
			if (King.IsSet() && XWNetwork::HasLabelAny(World, FNetNode::Of(King), TEXT("AimRevenge"), &Aim)) { G.Person = Aim.AsPerson(); }
		}
		else if (Kind == EWarGoalKind::Site)   // 它领土里没打下、本国认得的神迹，没有就落在它领土里、本国见过的落叶之地
		{
			// 有认知时扫完整张表，好数出被「没见过」排除的候选（长跑诊断）；挑中的仍是表里第一个合格的
			for (const FExploreSite& S : World.Exploration.Sites)
			{
				FWarRecord Probe = G;
				Probe.Tile = S.Tile;
				if (!IsGoalValid(World, Probe)) { continue; }
				if (Known && !XWExploration::IsKnownBy(S, By)) { XWDiag::Count(TEXT("BelievedMap"), TEXT("PactSeizeHolySite"), By.Index); continue; }
				if (G.Tile == INDEX_NONE) { G.Tile = S.Tile; }
				if (!Known) { break; }
			}
			if (G.Tile == INDEX_NONE)
			{
				for (const FLeafSite& L : World.Exploration.Leaves)
				{
					const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(L.Tile));
					if (!Owner || Owner->Civilization != Target) { continue; }
					if (Known && !Known->IsExplored(L.Tile)) { XWDiag::Count(TEXT("BelievedMap"), TEXT("PactSeizeHolySite"), By.Index); continue; }
					if (G.Tile == INDEX_NONE) { G.Tile = L.Tile; }
					if (!Known) { break; }
				}
			}
		}
		else if (Kind == EWarGoalKind::Vassal && GetPower(World, Target) >= GetPower(World, By) * PP().GoalYieldRatio) { continue; }   // 只对弱很多的国要它称臣
		if (!IsGoalValid(World, G)) { continue; }
		const float Value = Kind == EWarGoalKind::Gold ? G.Amount : D->AIValue;
		if (Value > Best) { Best = Value; Out = G; bFound = true; }
	}
	return bFound;
}

bool YieldsToGoal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
{
	return GetPower(World, Target) < GetPower(World, By) * PP().GoalYieldRatio;   // 玩家的国也一样：给不给由规则兜底的王替玩家定
}

void GiveGoal(FXWWorld& World, const FWarRecord& G, float Share)
{
	const FCivilizationHandle Giver = G.Target, Receiver = G.By;
	const EWarGoalKind Kind = static_cast<EWarGoalKind>(G.Kind);
	const FWarGoalDef* D = FindGoalDef(Kind);
	if (Kind == EWarGoalKind::Gold || Share < 1.0f)   // 金币按比例；别的没到线折成估价的金币
	{
		const float Want = (Kind == EWarGoalKind::Gold ? G.Amount : D ? D->AIValue : 0.0f) * FMath::Clamp(Share, 0.0f, 1.0f);
		const float Pay = FMath::Min(Want, FMath::Max(0.0f, XWHoldings::Get(World, FHolder::Treasury(Giver), EYieldType::Gold)));
		if (Pay > 0.0f) { XWHoldings::Transfer(World, FHolder::Treasury(Giver), FHolder::Treasury(Receiver), EYieldType::Gold, Pay, TEXT("WarGoal")); }
	}
	else if (Kind == EWarGoalKind::City)
	{
		const FCity* C = World.GetCities().Find(G.City);
		if (C && C->Civilization == Giver && !C->bIsCapital) { XWDiplomacy::CedeCity(World, G.City, Giver, Receiver); }
	}
	else if (Kind == EWarGoalKind::Person)   // 交出来的人成囚
	{
		const FPerson* P = World.GetEntities().FindPerson(G.Person);
		const FCityHandle Prison = World.GetCities().GetCapitalOf(Receiver);
		if (P && P->Civilization == Giver && Prison.IsSet() && !XWDiplomacy::GetPrisonOf(World, G.Person).IsSet()) { XWDiplomacy::HoldPerson(World, G.Person, Prison, World.GetRulerOf(Receiver), TEXT("WarGoal")); }
	}
	else if (Kind == EWarGoalKind::Site) { GiveSite(World, G.Tile, Giver, Receiver); }
	else if (Kind == EWarGoalKind::Vassal && !GetSuzerain(World, Giver).IsSet()) { XWNetwork::SetLabel(World, N(Giver), VassalKind, N(Receiver), true, TEXT("WarGoal")); }
	Note(World, Receiver, Giver, FName(*(FString(TEXT("WarGoal.")) + GetWarGoalKindId(Kind))), FMath::RoundToInt(Share * 100.0f));
}

void YieldGoal(FXWWorld& World, const FWarRecord& G)
{
	// 照给留痕：名字在照给之前快照
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::GoalYielded;
	Entry.Civ = G.By;
	Entry.OtherCiv = G.Target;
	Entry.Count = G.Kind;   // 按目标种类分句：ChronicleText.GoalYielded.<种类序号>
	Entry.Id = FName(GetWarGoalKindId(static_cast<EWarGoalKind>(G.Kind)));
	Entry.City = G.City;
	Entry.Person = G.Person;
	Entry.Tile = G.Tile;
	Entry.Amount = G.Amount;
	if (static_cast<EWarGoalKind>(G.Kind) == EWarGoalKind::City) { if (const FCity* C = World.GetCities().Find(G.City)) { Entry.SubjectName = C->Name; } }
	else if (static_cast<EWarGoalKind>(G.Kind) == EWarGoalKind::Gold) { Entry.SubjectName = FString::FromInt(FMath::RoundToInt(G.Amount)); }
	else if (static_cast<EWarGoalKind>(G.Kind) == EWarGoalKind::Person) { if (const FPerson* P = World.GetEntities().FindPerson(G.Person)) { Entry.SubjectName = P->Name; } }
	GiveGoal(World, G);
	XWRelations::AddOpinion(World, G.Target, G.By, EOpinionSource::ForcedYield, World.DiplomacyParams.OpinionGoalYielded);
	XWChronicle::Note(World, MoveTemp(Entry));
}

void SetWarGoal(FXWWorld& World, const FWarRecord& Goal)
{
	OpenWar(World, Goal.By, Goal.Target);
	if (FWarRecord* W = FindWarMutable(World, Goal.By, Goal.Target))
	{
		W->Kind = Goal.Kind;
		W->City = Goal.City;
		W->Amount = Goal.Amount;
		W->Person = Goal.Person;
		W->Tile = Goal.Tile;
	}
}

bool IsGoalTaken(const FXWWorld& World, const FWarRecord& W)
{
	switch (static_cast<EWarGoalKind>(W.Kind))
	{
	case EWarGoalKind::City:   { const FCity* C = World.GetCities().Find(W.City); return C && C->Civilization == W.By; }
	case EWarGoalKind::Person: { const FCity* Prison = World.GetCities().Find(XWDiplomacy::GetPrisonOf(World, W.Person)); return Prison && Prison->Civilization == W.By; }
	case EWarGoalKind::Site:   { const FCity* C = World.GetCities().Find(World.GetCities().GetTileOwner(W.Tile)); return C && C->Civilization == W.By; }
	default:                   return false;   // 金币、称臣打不下来，只能议和时要
	}
}

float GetWarScore(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
{
	const FWarRecord* W = FindWar(World, By, Target);
	return W ? ScoreOf(World, *W) : 0.0f;
}

bool Handles(FName EdictId) { return PactEdicts().Contains(EdictId); }

FCommandResult Check(const FXWWorld& World, FName Id, const FXWCommand& C, FCivilizationHandle Civ)
{
	const FPactParams& P = PP();
	const FCivilizationHandle T = C.TargetCiv;
	const FCivilization* TC = World.GetEntities().FindCivilization(T);
	if (!TC || T == Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
	const EDiplomaticState State = XWRelations::GetState(World.GetEntities(), Civ, T);
	const bool bVassal = GetSuzerain(World, Civ).IsSet();
	if (Id == TEXT("Alliance"))
	{
		if (State != EDiplomaticState::Peace || AreAllies(World, Civ, T)) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (bVassal || GetSuzerain(World, T).IsSet()) { return Fail(TEXT("Vassal"), TEXT("Command.PactVassal")); }
		const bool bOffered = XWNetwork::GetCount(World, N(T), N(Civ), TEXT("PactAllianceOffer")) > World.GetCurrentTurn();   // 对方先来请的：照答应
		if (!bOffered && XWDiplomacy::GetOpinion(World, T, Civ) < P.AllianceOpinion) { return Fail(TEXT("LowOpinion"), TEXT("Command.PactLowOpinion")); }
		if (AtWarWithAlliesOf(World, Civ, T)) { return Fail(TEXT("AlliesAtWar"), TEXT("Command.PactAlliesAtWar")); }
		if (World.IsPlayerControlled(T) && !World.IsPlayerControlled(Civ))   // 别国向玩家提：递来书，玩家朱批
		{
			return XWNetwork::GetCount(World, N(Civ), N(T), TEXT("PactAllianceOffer")) > World.GetCurrentTurn() ? Fail(TEXT("Already"), TEXT("Command.PactAlready")) : PactOk();
		}
		return bOffered || AllianceScore(World, Civ, T) >= 0.0f ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("BreakAlliance")) { return AreAllies(World, Civ, T) ? PactOk() : Fail(TEXT("NotAlly"), TEXT("Command.PactNotAlly")); }
	if (Id == TEXT("AidAlly"))
	{
		bool bAllyAtWar = false;
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle A : Civs) { if (AreAllies(World, Civ, A) && XWRelations::IsAtWar(World.GetEntities(), A, T)) { bAllyAtWar = true; } }
		if (!bAllyAtWar || State == EDiplomaticState::War) { return Fail(TEXT("NoAllyWar"), TEXT("Command.PactNoAllyWar")); }
		return PactOk();
	}
	if (Id == TEXT("RefuseAlly"))
	{
		return World.Pacts.Calls.ContainsByPredicate([Civ, T](const FAllyCall& X) { return X.Called == Civ && X.Enemy == T; }) ? PactOk() : Fail(TEXT("NoCall"), TEXT("Command.PactNoCall"));
	}
	if (Id == TEXT("Vassalize"))
	{
		if (State == EDiplomaticState::War || GetSuzerain(World, T).IsSet() || bVassal) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		const float Ratio = GetPower(World, T) / FMath::Max(1.0f, GetPower(World, Civ));
		if (Ratio >= P.VassalPowerShare) { return Fail(TEXT("TooStrong"), TEXT("Command.PactTooStrong")); }
		const float Opinion = XWDiplomacy::GetOpinion(World, T, Civ);
		if (Opinion < P.VassalOpinion) { return Fail(TEXT("LowOpinion"), TEXT("Command.PactLowOpinion")); }
		return Opinion - P.VassalOpinion + (1.0f - 2.0f * Ratio) * P.VassalPowerWeight >= 0.0f ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("ReleaseVassal")) { return GetSuzerain(World, T) == Civ ? PactOk() : Fail(TEXT("NotVassal"), TEXT("Command.PactNotVassal")); }
	if (Id == TEXT("AcceptMarriage"))   // 许和亲：对方来求的还没过期，对方提的人还在、本国有能配的王族
	{
		const FPersonHandle Offered = FindMarriageOffer(World, T, Civ);
		if (!Offered.IsSet()) { return Fail(TEXT("NoOffer"), TEXT("Command.PactNoOffer")); }
		if (!PickRoyalMatch(World, Offered, Civ).IsSet()) { return Fail(TEXT("NoMatch"), TEXT("Command.PactNoMatch")); }
		return PactOk();
	}
	if (Id == TEXT("MarriageAlliance"))
	{
		const FPerson* Ours = World.GetEntities().FindPerson(C.Target);
		if (!Ours || Ours->Civilization != Civ || Ours->bProtagonist || !XWLifeStage::IsRomanceAge(*Ours) || XWKin::GetSpouse(World, C.Target).IsSet()) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		if (State == EDiplomaticState::War) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (!PickRoyalMatch(World, C.Target, T).IsSet()) { return Fail(TEXT("NoMatch"), TEXT("Command.PactNoMatch")); }
		if (World.IsPlayerControlled(T) && !World.IsPlayerControlled(Civ) && !C.bFlag)   // 别国向玩家提：递来书，玩家朱批（同结盟）
		{
			return XWNetwork::GetCount(World, N(Civ), N(T), TEXT("PactMarriageOffer")) > World.GetCurrentTurn() ? Fail(TEXT("Already"), TEXT("Command.PactAlready")) : PactOk();
		}
		return C.bFlag || XWDiplomacy::GetOpinion(World, T, Civ) >= P.MarriageOpinionLine ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("MarketTrade"))
	{
		if (State != EDiplomaticState::Peace || IsEmbargoed(World, Civ, T)) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (XWNetwork::GetCount(World, N(Civ), N(T), TEXT("PactMarket")) > World.GetCurrentTurn()) { return Fail(TEXT("Already"), TEXT("Command.PactAlready")); }
		return XWDiplomacy::GetOpinion(World, T, Civ) >= P.MarketOpinionLine ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("Embargo"))
	{
		const bool bOn = XWNetwork::HasLabel(World, N(Civ), EmbargoKind, N(T));
		return C.bFlag == bOn ? PactOk() : Fail(TEXT("Already"), TEXT("Command.PactAlready"));   // bFlag = 解除禁运
	}
	if (Id == TEXT("Loan"))
	{
		if (State == EDiplomaticState::War || C.Amount <= 0.0f) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (XWNetwork::GetCount(World, N(Civ), N(T), TEXT("LoanOwed")) > 0) { return Fail(TEXT("Already"), TEXT("Command.PactAlready")); }
		if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		return XWDiplomacy::GetOpinion(World, T, Civ) >= P.LoanOpinionLine ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("Aid"))
	{
		if (State == EDiplomaticState::War || (C.Amount <= 0.0f && !C.Item.IsSet())) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (C.Amount > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < AidGold(World, Civ, C.Amount)) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		if (C.Item.IsSet() && !XWDiplomacy::CanTradeItem(World, C.Item, Civ)) { return Fail(TEXT("NoItem"), TEXT("Command.EdictNoAppeasement")); }
		return PactOk();
	}
	if (Id == TEXT("Teach"))
	{
		const FName Star = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;   // Id 是敕令本身，星放在 Ids[0]
		const FProgressNode* Node = World.GetTrees().FindNode(Star);
		const FCivilization* Mine = World.GetEntities().FindCivilization(Civ);
		if (State == EDiplomaticState::War || !Node || !Mine || !Mine->Progress.HasResearched(Star) || TC->Progress.HasResearched(Star)) { return Fail(TEXT("CannotTeach"), TEXT("Command.PactCannotTeach")); }
		for (FName Pre : Node->Prerequisites) { if (!TC->Progress.HasResearched(Pre)) { return Fail(TEXT("CannotTeach"), TEXT("Command.PactCannotTeach")); } }
		return PactOk();
	}
	return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict"));
}

/** 我方的人嫁 / 娶对方的王族，迁到对方首都、入对方的籍 */
static void WedForAlliance(FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, FCivilizationHandle T)
{
	const FPactParams& P = PP();
	const FPersonHandle Theirs = PickRoyalMatch(World, C.Target, T);
	const FPersonHandle Ours = C.Target;
	const bool bLover = XWNetwork::FindBook(World, FNetNode::Of(Ours)) && XWNetwork::FindBook(World, FNetNode::Of(Ours))->Ties.ContainsByPredicate([](const FRelationTie& X) { return X.HasLabel(TEXT("Lover")); });
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (bLover && King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Ours), TEXT("Hatred"), FNetNode::Of(King), P.MarriageLoverResentment, TEXT("MarriageAlliance")); }   // 心里另有恋人
	XWFamily::Wed(World, Ours, Theirs, /*bArranged*/ true, TEXT("MarriageAlliance"));
	XWNetwork::SetLabel(World, FNetNode::Of(Ours), MarriedFromKind, N(Civ), true, TEXT("MarriageAlliance"));
	World.GetEntities().ReassignPerson(Ours, T);
	if (const FCityHandle Capital = World.GetCities().GetCapitalOf(T); Capital.IsSet()) { World.GetCities().AddCitizen(Capital, Ours, World.GetEntities()); }
	XWRelations::AddOpinion(World, Civ, T, EOpinionSource::MarriageTie, P.MarriageOpinion);
	XWRelations::AddOpinion(World, T, Civ, EOpinionSource::MarriageTie, P.MarriageOpinion);
	Note(World, Civ, T, TEXT("MarriageAlliance"));
}

/** 禁运或解禁：禁运时对方与对方的盟友记怨 */
static void ApplyEmbargo(FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, FCivilizationHandle T)
{
	const FPactParams& P = PP();
	if (C.bFlag) { XWNetwork::SetLabel(World, N(Civ), EmbargoKind, N(T), false, TEXT("LiftEmbargo")); Note(World, Civ, T, TEXT("LiftEmbargo")); return; }
	XWNetwork::SetLabel(World, N(Civ), EmbargoKind, N(T), true, TEXT("Embargo"));
	XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Embargoed, P.EmbargoOpinion);
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle X : Civs) { if (X != Civ && AreAllies(World, X, T)) { XWRelations::AddOpinion(World, X, Civ, EOpinionSource::Embargoed, P.EmbargoAllyOpinion); } }
	Note(World, Civ, T, TEXT("Embargo"));
}

/** 借贷：本金从国库转过去，记本金与连本带利的欠款 */
static void GrantLoan(FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, FCivilizationHandle T)
{
	const FPactParams& P = PP();
	XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::Treasury(T), EYieldType::Gold, C.Amount, TEXT("Loan"));
	const int32 Principal = FMath::RoundToInt(C.Amount);
	const float Years = 1.0f / FMath::Max(0.01f, P.LoanRepayShare);
	XWNetwork::AddCount(World, N(Civ), N(T), TEXT("LoanPrincipal"), Principal);
	XWNetwork::AddCount(World, N(Civ), N(T), TEXT("LoanOwed"), FMath::RoundToInt(Principal * (1.0f + P.LoanInterest * Years)));
	Note(World, Civ, T, TEXT("Loan"), Principal);
}

/** 援助：金币与道具，按价值记好感 */
static void GiveAid(FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, FCivilizationHandle T)
{
	const FPactParams& P = PP();
	float Value = 0.0f;
	if (C.Amount > 0.0f) { const float Gold = AidGold(World, Civ, C.Amount); XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::Treasury(T), EYieldType::Gold, Gold, TEXT("Aid")); Value += Gold; }   // 附庸册封制：给得更多
	if (C.Item.IsSet())
	{
		FDealItem Item;
		Item.Kind = static_cast<uint8>(EDealItemKind::Item);
		Item.Item = C.Item;
		Value += XWDiplomacy::ValueDealItem(World, T, Civ, Item, /*bReceives*/ true);
		if (const FCityHandle Vault = World.GetCities().GetCapitalOf(T); Vault.IsSet()) { XWItems::MoveTo(World, C.Item, FItemLocation::InCity(Vault)); }
	}
	XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Aided, FMath::Min(P.AidMax, Value / FMath::Max(1.0f, P.AidDivisor)));
	Note(World, Civ, T, TEXT("Aid"), FMath::RoundToInt(Value));
}

int32 Execute(FXWWorld& World, FName Id, const FXWCommand& C, FCivilizationHandle Civ)
{
	const FPactParams& P = PP();
	const FCivilizationHandle T = C.TargetCiv;
	const int32 Turn = World.GetCurrentTurn();
	if (Id == TEXT("Alliance") && World.IsPlayerControlled(T) && !World.IsPlayerControlled(Civ))   // 别国向玩家提结盟：记来书的期限，奏章递给主角
	{
		const int32 Now = XWNetwork::GetCount(World, N(Civ), N(T), TEXT("PactAllianceOffer"));
		XWNetwork::AddCount(World, N(Civ), N(T), TEXT("PactAllianceOffer"), Turn + P.AllianceOfferTurns - Now);
		Note(World, Civ, T, TEXT("AllianceOffered"));
	}
	else if (Id == TEXT("Alliance"))
	{
		XWNetwork::SetLabel(World, N(Civ), AllyKind, N(T), true, TEXT("Alliance"));
		XWNetwork::AddCount(World, N(T), N(Civ), TEXT("PactAllianceOffer"), -XWNetwork::GetCount(World, N(T), N(Civ), TEXT("PactAllianceOffer")));   // 来书了结
		Note(World, Civ, T, TEXT("Alliance"));
	}
	else if (Id == TEXT("BreakAlliance"))
	{
		XWNetwork::SetLabel(World, N(Civ), AllyKind, N(T), false, TEXT("BreakAlliance"));
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::BetrayedAlliance, P.BreakAllianceOpinion);
		Note(World, Civ, T, TEXT("BreakAlliance"));
	}
	else if (Id == TEXT("AidAlly"))
	{
		JoinWar(World, Civ, T, TEXT("AidAlly"));
		World.Pacts.Calls.RemoveAll([Civ, T](const FAllyCall& X) { return X.Called == Civ && X.Enemy == T; });
	}
	else if (Id == TEXT("RefuseAlly"))
	{
		const int32 I = World.Pacts.Calls.IndexOfByPredicate([Civ, T](const FAllyCall& X) { return X.Called == Civ && X.Enemy == T; });
		if (I != INDEX_NONE) { const FAllyCall Call = World.Pacts.Calls[I]; World.Pacts.Calls.RemoveAt(I); Betray(World, Civ, Call.Ally); }
	}
	else if (Id == TEXT("Vassalize")) { XWNetwork::SetLabel(World, N(T), VassalKind, N(Civ), true, TEXT("Vassalize")); Note(World, T, Civ, TEXT("Vassalize")); }
	else if (Id == TEXT("ReleaseVassal"))
	{
		XWNetwork::SetLabel(World, N(T), VassalKind, N(Civ), false, TEXT("Released"));
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Aided, P.ReleaseOpinion);
		Note(World, T, Civ, TEXT("Released"));
	}
	else if (Id == TEXT("MarriageAlliance") && World.IsPlayerControlled(T) && !World.IsPlayerControlled(Civ) && !C.bFlag)   // 别国向玩家求和亲：记来书的期限和提的人，奏章递给主角
	{
		const int32 Now = XWNetwork::GetCount(World, N(Civ), N(T), TEXT("PactMarriageOffer"));
		XWNetwork::AddCount(World, N(Civ), N(T), TEXT("PactMarriageOffer"), Turn + P.AllianceOfferTurns - Now);
		const int32 Mine = XWNetwork::GetCount(World, FNetNode::Of(C.Target), N(T), TEXT("MarriageOffered"));
		XWNetwork::AddCount(World, FNetNode::Of(C.Target), N(T), TEXT("MarriageOffered"), Turn + P.AllianceOfferTurns - Mine);
	}
	else if (Id == TEXT("AcceptMarriage"))   // 许和亲：照对方提的人办对方那道和亲（他配本国的王族、迁进本国），来书了结
	{
		const FPersonHandle Offered = FindMarriageOffer(World, T, Civ);
		ClearMarriageOffer(World, T, Civ);
		if (Offered.IsSet())
		{
			FXWCommand Theirs;
			Theirs.Target = Offered;
			Theirs.TargetCiv = Civ;
			Theirs.bFlag = true;   // 已经答应了，不再递来书
			Execute(World, TEXT("MarriageAlliance"), Theirs, T);
		}
	}
	else if (Id == TEXT("MarriageAlliance"))   // 我方的人嫁 / 娶对方的王族，迁到对方首都、入对方的籍
	{
		WedForAlliance(World, C, Civ, T);
	}
	else if (Id == TEXT("MarketTrade"))
	{
		for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : { TPair<FCivilizationHandle, FCivilizationHandle>(Civ, T), TPair<FCivilizationHandle, FCivilizationHandle>(T, Civ) })
		{
			const int32 Now = XWNetwork::GetCount(World, N(Pair.Key), N(Pair.Value), TEXT("PactMarket"));
			XWNetwork::AddCount(World, N(Pair.Key), N(Pair.Value), TEXT("PactMarket"), Turn + P.MarketTurns - Now);
		}
		Note(World, Civ, T, TEXT("MarketTrade"));
	}
	else if (Id == TEXT("Embargo"))
	{
		ApplyEmbargo(World, C, Civ, T);
	}
	else if (Id == TEXT("Loan"))
	{
		GrantLoan(World, C, Civ, T);
	}
	else if (Id == TEXT("Aid"))
	{
		GiveAid(World, C, Civ, T);
	}
	else if (Id == TEXT("Teach"))
	{
		if (FCivilization* TC = World.GetEntities().FindCivilization(T); TC && C.Ids.Num() > 0) { TC->Progress.Researched.Add(C.Ids[0]); }
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Taught, P.TeachOpinion);
		Note(World, Civ, T, TEXT("Teach"));
	}
	return 1;
}

void TickTurn(FXWWorld& World)
{
	TickCalls(World);
	// 一方没了、或不在打了（议和以外的路，如称臣）的那一场直接清掉
	World.Pacts.Wars.RemoveAll([&World](const FWarRecord& W) { return !CivAlive(World, W.By) || !CivAlive(World, W.Target) || !XWRelations::IsAtWar(World.GetEntities(), W.By, W.Target); });
}

void TickYear(FXWWorld& World)
{
	const FPactParams& P = PP();
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle V : Civs)
	{
		// 宗藩：朝贡、人心、规则兜底的藩属求独立
		const FCivilizationHandle S = GetSuzerain(World, V);
		if (S.IsSet())
		{
			const float Tribute = LastYearTreasuryIncome(World, V) * P.TributeShare;
			if (Tribute > 0.0f) { XWHoldings::Transfer(World, FHolder::Treasury(V), FHolder::Treasury(S), EYieldType::Gold, Tribute, TEXT("Tribute")); }
			if (const FCivilization* VC = World.GetEntities().FindCivilization(V))
			{
				for (FPersonHandle H : VC->People)
				{
					const FPerson* Person = World.GetEntities().FindPerson(H);
					if (!Person || Person->IsMonster()) { continue; }
					XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), N(S), P.VassalIdentification, TEXT("Vassalage"));
					XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), N(V), -P.VassalIdentification, TEXT("Vassalage"));
				}
			}
			const bool bStrong = GetPower(World, V) >= P.IndependencePowerShare * GetPower(World, S);
			if (!World.IsPlayerControlled(V) && (bStrong || XWDiplomacy::GetOpinion(World, V, S) < 0.0f))
			{
				XWNetwork::SetLabel(World, N(V), VassalKind, N(S), false, TEXT("Independence"));
				XWDiplomacy::ForceWar(World, V, S);
				Note(World, V, S, TEXT("Independence"));
			}
		}
		// 借贷：每年还一截，还不上记欠
		if (const FRelationBook* Book = XWNetwork::FindBook(World, N(V)))
		{
			TArray<FCivilizationHandle> Borrowers;
			for (const FRelationTie& Tie : Book->Ties) { if (Tie.GetCount(TEXT("LoanOwed")) > 0 && CivAlive(World, Tie.Target.AsCivilization())) { Borrowers.Add(Tie.Target.AsCivilization()); } }
			Borrowers.Sort();
			for (FCivilizationHandle B : Borrowers)
			{
				const int32 Owed = XWNetwork::GetCount(World, N(V), N(B), TEXT("LoanOwed"));
				const int32 Principal = XWNetwork::GetCount(World, N(V), N(B), TEXT("LoanPrincipal"));
				const int32 Due = FMath::Min(Owed, FMath::Max(1, FMath::RoundToInt(Principal * (P.LoanRepayShare + P.LoanInterest))));
				if (XWHoldings::Get(World, FHolder::Treasury(B), EYieldType::Gold) >= Due)
				{
					XWHoldings::Transfer(World, FHolder::Treasury(B), FHolder::Treasury(V), EYieldType::Gold, static_cast<float>(Due), TEXT("LoanRepay"));
					XWNetwork::AddCount(World, N(V), N(B), TEXT("LoanOwed"), -Due);
					if (Owed - Due <= 0)
					{
						for (const TCHAR* K : { TEXT("LoanPrincipal"), TEXT("LoanArrears") }) { const int32 X = XWNetwork::GetCount(World, N(V), N(B), K); if (X != 0) { XWNetwork::AddCount(World, N(V), N(B), K, -X); } }
					}
				}
				else
				{
					XWNetwork::AddCount(World, N(V), N(B), TEXT("LoanArrears"));
					XWRelations::AddOpinion(World, V, B, EOpinionSource::LoanUnpaid, P.LoanUnpaidOpinion);
				}
			}
		}
	}
	// 被威胁的王找关系最好的国结盟：走规则兜底的敕令「结盟」（King.Edict，被威胁时进紧急档）
}

} // namespace XWPacts
