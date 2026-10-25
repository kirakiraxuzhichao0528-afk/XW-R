// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Pacts.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "Progress/ProgressTree.h"
#include "World/Authority.h"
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

const TCHAR* GetPressureDemandId(EPressureDemand Demand)
{
	static const TCHAR* Ids[(int32)EPressureDemand::Num] = { TEXT("City"), TEXT("Gold"), TEXT("Policy"), TEXT("Vassal"), TEXT("OpenBorders"), TEXT("NoPreach"), TEXT("Throne") };
	return (int32)Demand < (int32)EPressureDemand::Num ? Ids[(int32)Demand] : TEXT("None");
}

namespace
{
	const FPactParams& PP() { return XWParams::Get<FPactParams>(); }

	const FName AllyKind(TEXT("Ally"));
	const FName VassalKind(TEXT("VassalOf"));
	const FName EmbargoKind(TEXT("Embargo"));
	const FName ClaimKind(TEXT("Claim"));
	const FName MarriedFromKind(TEXT("MarriedFrom"));
	const FName BloodOfKind(TEXT("BloodOf"));

	FNetNode N(FCivilizationHandle C) { return FNetNode::Of(C); }

	bool CivAlive(const FXWWorld& World, FCivilizationHandle C) { return C.IsSet() && World.GetEntities().FindCivilization(C) != nullptr; }

	/** 散列出 [0, 1) 的数（不动随机流） */
	float PactHash(int32 A, int32 B)
	{
		const uint32 H = HashCombine(::GetTypeHash(A * 2654435761u), ::GetTypeHash(B + 0x632BE5ABu));
		return (H % 1000000u) / 1000000.0f;
	}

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
	void JoinWar(FXWWorld& World, FCivilizationHandle Joiner, FCivilizationHandle Enemy, FName Why)
	{
		if (!CivAlive(World, Joiner) || !CivAlive(World, Enemy) || Joiner == Enemy || XWRelations::IsAtWar(World.GetEntities(), Joiner, Enemy)) { return; }
		XWDiplomacy::SetState(World, Joiner, Enemy, EDiplomaticState::War, World.GetCurrentTurn());
		Note(World, Joiner, Enemy, Why);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s joins the war against %s (%s)"), *World.GetEntities().FindCivilization(Joiner)->Name, *World.GetEntities().FindCivilization(Enemy)->Name, *Why.ToString());
	}

	/** 背盟：同盟解除、盟友记一笔 */
	void Betray(FXWWorld& World, FCivilizationHandle Traitor, FCivilizationHandle Ally)
	{
		XWNetwork::SetLabel(World, N(Traitor), AllyKind, N(Ally), false, TEXT("Betrayed"));
		XWRelations::AddOpinion(World, Ally, Traitor, EOpinionSource::BetrayedAlliance, PP().BetrayalOpinion);
		Note(World, Traitor, Ally, TEXT("Betrayed"));
	}

	/** 把联姻血脉 Heir 扶上 Of 的王位（施压索要王位、没有人接位时继位） */
	void InstallKing(FXWWorld& World, FPersonHandle Heir, FCivilizationHandle Of)
	{
		const FPerson* P = World.GetEntities().FindPerson(Heir);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Of);
		if (!P || !Capital.IsSet()) { return; }
		const FCivilizationHandle Home = P->Civilization;
		if (Home.IsSet() && Home != Of) { XWRelations::AddOpinion(World, Of, Home, EOpinionSource::Bloodline, PP().BloodlineOpinion); }
		World.GetEntities().ReassignPerson(Heir, Of);
		World.GetCities().AddCitizen(Capital, Heir, World.GetEntities());
		XWGovernor::SetGovernor(World, Capital, Heir, TEXT("Bloodline"));
	}

	/** 照一条要求交割：Giver 给 Receiver */
	void ApplyDemand(FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, uint8 Demand, FCityHandle City, float Amount, FName Policy)
	{
		switch ((EPressureDemand)Demand)
		{
		case EPressureDemand::City:
		{
			const FCity* C = World.GetCities().Find(City);
			if (C && C->Civilization == Giver && !C->bIsCapital) { XWDiplomacy::CedeCity(World, City, Giver, Receiver); }
			break;
		}
		case EPressureDemand::Gold:
			XWHoldings::Transfer(World, FHolder::Treasury(Giver), FHolder::Treasury(Receiver), EYieldType::Gold, Amount, TEXT("Pressure"));
			break;
		case EPressureDemand::Policy:
			XWPolicies::Revoke(World, Giver, Policy);
			break;
		case EPressureDemand::Vassal:
			XWNetwork::SetLabel(World, N(Giver), VassalKind, N(Receiver), true, TEXT("Pressure"));
			break;
		case EPressureDemand::OpenBorders:
			XWDiplomacy::GrantAgreement(World, Giver, Receiver, EDealItemKind::OpenBorders, 0.0f);
			break;
		case EPressureDemand::NoPreach:
			XWDiplomacy::GrantAgreement(World, Giver, Receiver, EDealItemKind::NoPreachPromise, 0.0f);
			break;
		case EPressureDemand::Throne:
			InstallKing(World, XWPacts::FindBloodHeir(World, Giver, Receiver), Giver);
			break;
		default:
			break;
		}
	}

	/** 一条要求对 Giver 值多少（议和条款的估价、规则兜底退不退让） */
	float DemandCost(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, uint8 Demand, FCityHandle City, float Amount)
	{
		const FDiplomacyParams& D = World.DiplomacyParams;
		switch ((EPressureDemand)Demand)
		{
		case EPressureDemand::City:
		{
			FDealItem Item;
			Item.Kind = (uint8)EDealItemKind::City;
			Item.City = City;
			return XWDiplomacy::ValueDealItem(World, Giver, Receiver, Item, /*bReceives*/ false);
		}
		case EPressureDemand::Gold:        return Amount;
		case EPressureDemand::Policy:      return D.DealCityPerPop;
		case EPressureDemand::Vassal:      return D.DealCityBase;
		case EPressureDemand::OpenBorders: return D.DealOpenBordersCost;
		case EPressureDemand::NoPreach:    return D.DealNoPreachCost;
		case EPressureDemand::Throne:      return D.DealCityBase * 2.0f;
		default:                           return 0.0f;
		}
	}

	/** 施压的一边（发起方或对象加站过去的第三国）实力合计 */
	float SidePower(const FXWWorld& World, FCivilizationHandle Leader, const TArray<FCivilizationHandle>& Side)
	{
		float Sum = XWPacts::GetPower(World, Leader);
		for (FCivilizationHandle C : Side) { Sum += XWPacts::GetPower(World, C); }
		return Sum;
	}

	FPressurePlay* FindPlayMutable(FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		return World.Pacts.Plays.FindByPredicate([A, B](const FPressurePlay& P)
		{
			return P.Stage < (uint8)EPressureStage::Done && ((P.Initiator == A && P.Target == B) || (P.Initiator == B && P.Target == A) || (P.Initiator == A && !B.IsSet()) || (P.Target == A && !B.IsSet()));
		});
	}

	void EndPlay(FXWWorld& World, FPressurePlay& P, FName Outcome)
	{
		P.Stage = (uint8)EPressureStage::Done;
		P.StageTurn = World.GetCurrentTurn();
		P.Outcome = Outcome;
		Note(World, P.Initiator, P.Target, FName(*(TEXT("Pressure.") + Outcome.ToString())), P.Id);
	}

	/** 第三国 Third 被 Recruiter 拉：对它的关系值比对另一边高出线就站过去 */
	bool WillSide(const FXWWorld& World, FCivilizationHandle Third, FCivilizationHandle Recruiter, FCivilizationHandle Other)
	{
		if (XWPacts::AreAllies(World, Third, Recruiter)) { return true; }
		if (XWPacts::AreAllies(World, Third, Other)) { return false; }
		return XWDiplomacy::GetOpinion(World, Third, Recruiter) - XWDiplomacy::GetOpinion(World, Third, Other) >= PP().PressureSideMargin;
	}

	/** 规则兜底的对象：它那一边打不过就照办（欠债、被握把柄更肯） */
	bool AIYields(const FXWWorld& World, const FPressurePlay& P)
	{
		const float Mine = SidePower(World, P.Target, P.TargetSide);
		const float Theirs = SidePower(World, P.Initiator, P.InitiatorSide);
		float Ratio = PP().PressureYieldRatio;
		if (XWNetwork::GetCount(World, N(P.Initiator), N(P.Target), TEXT("LoanArrears")) > 0) { Ratio += 0.2f; }   // 欠着我的债（国与国的把柄）
		return Mine < Theirs * Ratio;
	}

	/** 联姻：对方的王挑谁（未婚成年王族，王自己除外，婚俗允许；年长的先） */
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

	/** 没有人接位时（王死了，没有储君、没有成年子女与兄弟姐妹在本国）：别国的联姻血脉继位（用户定 3 甲 / 丙） */
	FPersonHandle PickForeignHeir(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle OldKing)
	{
		TArray<FPersonHandle> Kin;
		XWKin::GetChildren(World, OldKing, Kin);
		TArray<FPersonHandle> Siblings;
		XWKin::GetSiblings(World, OldKing, Siblings);
		Kin.Append(Siblings);
		for (FPersonHandle K : Kin)
		{
			const FPerson* P = World.GetEntities().FindPerson(K);
			if (K != OldKing && P && !P->IsMonster() && XWLifeStage::IsAdult(*P) && P->Civilization == Civ) { return FPersonHandle(); }   // 本国有人能接
		}
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle In : Civs)
		{
			if (In == Civ) { continue; }
			const FPersonHandle Heir = XWPacts::FindBloodHeir(World, Civ, In);
			if (!Heir.IsSet()) { continue; }
			XWRelations::AddOpinion(World, Civ, In, EOpinionSource::Bloodline, PP().BloodlineOpinion);
			World.GetEntities().ReassignPerson(Heir, Civ);
			UE_LOG(LogTemp, Log, TEXT("[XW] Bloodline: %s inherits the throne of %s"), *World.GetEntities().FindPerson(Heir)->Name, *World.GetEntities().FindCivilization(Civ)->Name);
			return Heir;
		}
		return FPersonHandle();
	}

	struct FHeirHook { FHeirHook() { XWOffices::SetForeignHeirPicker(&PickForeignHeir); } } GHeirHook;

	// ------------------------------------------------------------------
	// 听事件
	// ------------------------------------------------------------------

	/** 宣战：被打的一方的宗主、藩属自动参战；盟友被召集（规则兜底按关系值答，玩家记一次召集）；对宗主宣战就是求独立 */
	void OnWarDeclared(FXWWorld& World, FCivilizationHandle Declarer, FCivilizationHandle Target)
	{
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

	/** 议和成了：Proposer 的条款由 Accepter 交割；施压打起来的那一场了结（对象求和 = 照要求） */
	void OnPeaceMade(FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Accepter)
	{
		if (TMap<FCivilizationHandle, TArray<FPeaceTerm>>* Row = World.Pacts.PeaceTerms.Find(Proposer))
		{
			if (TArray<FPeaceTerm>* Terms = Row->Find(Accepter))
			{
				const TArray<FPeaceTerm> Copy = *Terms;
				Row->Remove(Accepter);
				for (const FPeaceTerm& T : Copy) { ApplyDemand(World, Accepter, Proposer, T.Demand, T.City, T.Amount, T.PolicyId); }
			}
		}
		for (FPressurePlay& P : World.Pacts.Plays)
		{
			if (P.Stage != (uint8)EPressureStage::War) { continue; }
			const bool bPair = (P.Initiator == Proposer && P.Target == Accepter) || (P.Initiator == Accepter && P.Target == Proposer);
			if (!bPair) { continue; }
			if (Proposer == P.Target) { ApplyDemand(World, P.Target, P.Initiator, P.Demand, P.City, P.Amount, P.PolicyId); }
			else if (P.CounterDemand < (uint8)EPressureDemand::Num) { ApplyDemand(World, P.Initiator, P.Target, P.CounterDemand, P.CounterCity, P.CounterAmount, P.CounterPolicy); }   // 发起方求和：照付反要求
			EndPlay(World, P, TEXT("Peace"));
		}
	}

	void OnPactEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Chronicle) { return; }
		const EChronicleKind K = (EChronicleKind)Event.ChronicleKind;
		if (K == EChronicleKind::WarDeclared) { OnWarDeclared(World, Event.Civ, Event.OtherCiv); }
		else if (K == EChronicleKind::PeaceMade) { OnPeaceMade(World, Event.Civ, Event.OtherCiv); }
	}

	/** 出生：父母有一方是嫁过来的（联姻），孩子记那一国的血脉，孩子所在的国对那一国有了宣称 */
	void OnPactSignal(FXWWorld& World, const FString& Signal, FPersonHandle Child)
	{
		if (Signal != TEXT("Born")) { return; }
		const FPerson* Kid = World.GetEntities().FindPerson(Child);
		if (!Kid) { return; }
		for (FPersonHandle Parent : { XWKin::GetFather(World, Child), XWKin::GetMother(World, Child) })
		{
			const FRelationBook* Book = Parent.IsSet() ? XWNetwork::FindBook(World, FNetNode::Of(Parent)) : nullptr;
			if (!Book) { continue; }
			for (const FRelationTie& T : Book->Ties)
			{
				const FCivilizationHandle From = T.Target.AsCivilization();
				if (!From.IsSet() || !T.HasLabel(MarriedFromKind) || From == Kid->Civilization) { continue; }
				XWNetwork::SetLabel(World, FNetNode::Of(Child), BloodOfKind, N(From), true, TEXT("Born"));
				if (Kid->Civilization.IsSet()) { XWNetwork::SetLabel(World, N(Kid->Civilization), ClaimKind, N(From), true, TEXT("Bloodline")); }
			}
		}
	}

	/** 联姻的一方死了：两国的「联姻」记账减半 */
	void OnPactDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle, FName)
	{
		const FPerson* P = World.GetEntities().FindPerson(Dead);
		if (!P || P->IsMonster()) { return; }
		auto Halve = [&World](FCivilizationHandle A, FCivilizationHandle B)
		{
			for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : { TPair<FCivilizationHandle, FCivilizationHandle>(A, B), TPair<FCivilizationHandle, FCivilizationHandle>(B, A) })
			{
				const float Now = XWNetwork::Get(World, N(Pair.Key), TEXT("MarriageTie"), N(Pair.Value));
				if (Now > 0.0f) { XWNetwork::Add(World, N(Pair.Key), TEXT("MarriageTie"), N(Pair.Value), -Now * 0.5f, TEXT("SpouseDied")); }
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

	// ------------------------------------------------------------------
	// 施压的回合
	// ------------------------------------------------------------------

	void TickPlays(FXWWorld& World)
	{
		const FPactParams& P = PP();
		const int32 Turn = World.GetCurrentTurn();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FPressurePlay& Play : World.Pacts.Plays)
		{
			if (Play.Stage >= (uint8)EPressureStage::War) { continue; }
			if (!CivAlive(World, Play.Initiator) || !CivAlive(World, Play.Target) || XWRelations::IsAtWar(World.GetEntities(), Play.Initiator, Play.Target)) { EndPlay(World, Play, TEXT("Void")); continue; }
			const bool bAITarget = !World.IsPlayerControlled(Play.Target);
			if (Play.Stage < (uint8)EPressureStage::Countdown && bAITarget && AIYields(World, Play))   // 规则兜底的对象：打不过就照办
			{
				ApplyDemand(World, Play.Target, Play.Initiator, Play.Demand, Play.City, Play.Amount, Play.PolicyId);
				EndPlay(World, Play, TEXT("Complied"));
				continue;
			}
			if (Play.Stage == (uint8)EPressureStage::Proposed && bAITarget && Play.CounterDemand >= (uint8)EPressureDemand::Num)   // 规则兜底的对象不照办就提反要求：要发起方的钱
			{
				Play.CounterDemand = (uint8)EPressureDemand::Gold;
				Play.CounterAmount = FMath::Max(P.PressureCounterMinGold, FMath::RoundToFloat(XWHoldings::Get(World, FHolder::Treasury(Play.Initiator), EYieldType::Gold) * P.PressureCounterGoldShare));
				Note(World, Play.Initiator, Play.Target, TEXT("Pressure.Counter"), (int32)Play.CounterAmount);
			}
			if (Play.Stage == (uint8)EPressureStage::Gathering && bAITarget)   // 规则兜底的对象每回合拉一国
			{
				FCivilizationHandle Best;
				float BestGap = -BIG_NUMBER;
				for (FCivilizationHandle X : Civs)
				{
					if (X == Play.Initiator || X == Play.Target || Play.InitiatorSide.Contains(X) || Play.TargetSide.Contains(X) || World.IsPlayerControlled(X)) { continue; }
					const float Gap = XWDiplomacy::GetOpinion(World, X, Play.Target) - XWDiplomacy::GetOpinion(World, X, Play.Initiator);
					if (Gap > BestGap) { Best = X; BestGap = Gap; }
				}
				if (Best.IsSet() && WillSide(World, Best, Play.Target, Play.Initiator)) { Play.TargetSide.Add(Best); }
			}
			const int32 Len = Play.Stage == (uint8)EPressureStage::Proposed ? P.PressureProposeTurns : Play.Stage == (uint8)EPressureStage::Gathering ? P.PressureGatherTurns : P.PressureCountdownTurns;
			if (Turn - Play.StageTurn < Len) { continue; }
			if (Play.Stage < (uint8)EPressureStage::Countdown) { ++Play.Stage; Play.StageTurn = Turn; Note(World, Play.Initiator, Play.Target, TEXT("Pressure.Stage"), Play.Stage); continue; }
			// 倒计时满了：开战，要求就是战争目标；站过去的第三国跟着参战
			Play.Stage = (uint8)EPressureStage::War;
			Play.StageTurn = Turn;
			XWDiplomacy::ForceWar(World, Play.Initiator, Play.Target);
			for (FCivilizationHandle X : Play.InitiatorSide) { JoinWar(World, X, Play.Target, TEXT("PressureSide")); }
			for (FCivilizationHandle X : Play.TargetSide) { JoinWar(World, X, Play.Initiator, TEXT("PressureSide")); }
			Note(World, Play.Initiator, Play.Target, TEXT("Pressure.War"), Play.Id);
		}
	}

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
		static const TSet<FName> S = { TEXT("Alliance"), TEXT("BreakAlliance"), TEXT("AidAlly"), TEXT("RefuseAlly"), TEXT("Vassalize"), TEXT("ReleaseVassal"), TEXT("MarriageAlliance"),
			TEXT("MarketTrade"), TEXT("Embargo"), TEXT("Loan"), TEXT("Aid"), TEXT("Teach"), TEXT("Pressure"), TEXT("PressureRecruit"), TEXT("PressureYield"), TEXT("PressureCounter") };
		return S;
	}

	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key) { return PactFail(Code, XWText::Str(Key)); }

	/** 施压的要求读成数 */
	bool ReadDemand(const FXWCommand& C, uint8& OutDemand, FName& OutPolicy)
	{
		if (C.Ids.Num() == 0) { return false; }
		EPressureDemand D = EPressureDemand::Num;
		if (!XWData::FindEnumByName(C.Ids[0].ToString(), &GetPressureDemandId, D)) { return false; }
		OutDemand = (uint8)D;
		OutPolicy = C.Ids.Num() > 1 ? C.Ids[1] : NAME_None;
		return true;
	}

	/** 一条要求现在提得出来吗 */
	bool DemandValid(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Target, uint8 Demand, FCityHandle City, float Amount, FName Policy)
	{
		switch ((EPressureDemand)Demand)
		{
		case EPressureDemand::City:        { const FCity* C = World.GetCities().Find(City); return C && C->Civilization == Target && !C->bIsCapital; }
		case EPressureDemand::Gold:        return Amount > 0.0f;
		case EPressureDemand::Policy:
		{
			TArray<const FPolicyDef*> Enacted;
			XWPolicies::GetEnacted(World, Target, Enacted);
			return Enacted.ContainsByPredicate([Policy](const FPolicyDef* D) { return D && D->Id == Policy; });
		}
		case EPressureDemand::Vassal:      return !XWPacts::GetSuzerain(World, Target).IsSet() && !XWPacts::GetSuzerain(World, Civ).IsSet();
		case EPressureDemand::OpenBorders: return !XWDiplomacy::HasAgreement(World, Target, Civ, EDealItemKind::OpenBorders);
		case EPressureDemand::NoPreach:    return !XWDiplomacy::HasAgreement(World, Target, Civ, EDealItemKind::NoPreachPromise);
		case EPressureDemand::Throne:      return XWNetwork::HasLabel(World, N(Civ), ClaimKind, N(Target)) && XWPacts::FindBloodHeir(World, Target, Civ).IsSet();
		default:                           return false;
		}
	}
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

const FPressurePlay* FindActivePlay(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Other)
{
	return World.Pacts.Plays.FindByPredicate([Civ, Other](const FPressurePlay& P)
	{
		return P.Stage < (uint8)EPressureStage::War && (P.Initiator == Civ || P.Target == Civ) && (!Other.IsSet() || P.Initiator == Other || P.Target == Other);
	});
}

FPersonHandle FindBloodHeir(const FXWWorld& World, FCivilizationHandle Of, FCivilizationHandle In)
{
	TArray<FNetNode> Who;
	XWNetwork::FindSubjectsToward(World, N(Of), BloodOfKind, Who);
	FPersonHandle Best;
	int32 BestAge = -1;
	for (const FNetNode& W : Who)
	{
		const FPerson* P = World.GetEntities().FindPerson(W.AsPerson());
		if (!P || P->IsMonster() || P->Civilization != In || !XWLifeStage::IsAdult(*P)) { continue; }
		if (P->Age > BestAge) { Best = W.AsPerson(); BestAge = P->Age; }
	}
	return Best;
}

float GetPeaceTermsCost(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Accepter)
{
	float Sum = 0.0f;
	if (const TMap<FCivilizationHandle, TArray<FPeaceTerm>>* Row = World.Pacts.PeaceTerms.Find(Proposer))
	{
		if (const TArray<FPeaceTerm>* Terms = Row->Find(Accepter))
		{
			for (const FPeaceTerm& T : *Terms) { Sum += DemandCost(World, Accepter, Proposer, T.Demand, T.City, T.Amount); }
		}
	}
	return Sum;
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
		if (XWDiplomacy::GetOpinion(World, T, Civ) < P.AllianceOpinion) { return Fail(TEXT("LowOpinion"), TEXT("Command.PactLowOpinion")); }
		if (AtWarWithAlliesOf(World, Civ, T)) { return Fail(TEXT("AlliesAtWar"), TEXT("Command.PactAlliesAtWar")); }
		return AllianceScore(World, Civ, T) >= 0.0f ? PactOk() : Refused(World, T);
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
	if (Id == TEXT("MarriageAlliance"))
	{
		const FPerson* Ours = World.GetEntities().FindPerson(C.Target);
		if (!Ours || Ours->Civilization != Civ || Ours->bProtagonist || !XWLifeStage::IsAdult(*Ours) || XWKin::GetSpouse(World, C.Target).IsSet()) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		if (State == EDiplomaticState::War) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (!PickRoyalMatch(World, C.Target, T).IsSet()) { return Fail(TEXT("NoMatch"), TEXT("Command.PactNoMatch")); }
		return XWDiplomacy::GetOpinion(World, T, Civ) >= P.MarriageOpinionLine ? PactOk() : Refused(World, T);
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
		if (C.Amount > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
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
	if (Id == TEXT("Pressure"))
	{
		uint8 Demand = 0;
		FName Policy;
		if (State == EDiplomaticState::War || FindActivePlay(World, Civ, T)) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		if (bVassal || AreAllies(World, Civ, T)) { return Fail(TEXT("Vassal"), TEXT("Command.PactVassal")); }
		if (!ReadDemand(C, Demand, Policy) || !DemandValid(World, Civ, T, Demand, C.TargetCity, C.Amount, Policy)) { return Fail(TEXT("BadDemand"), TEXT("Command.PactBadDemand")); }
		return PactOk();
	}
	if (Id == TEXT("PressureRecruit"))
	{
		const FPressurePlay* Play = FindActivePlay(World, Civ, FCivilizationHandle());
		if (!Play || Play->Stage != (uint8)EPressureStage::Gathering) { return Fail(TEXT("NoPlay"), TEXT("Command.PactNoPlay")); }
		if (T == Play->Initiator || T == Play->Target || Play->InitiatorSide.Contains(T) || Play->TargetSide.Contains(T)) { return Fail(TEXT("WrongState"), TEXT("Command.PactWrongState")); }
		const FCivilizationHandle Other = Play->Initiator == Civ ? Play->Target : Play->Initiator;
		return WillSide(World, T, Civ, Other) ? PactOk() : Refused(World, T);
	}
	if (Id == TEXT("PressureCounter"))   // 被施压的一方在提出那一段提反要求：TargetCiv = 发起方，Ids / TargetCity / Amount 同施压
	{
		const FPressurePlay* Play = FindActivePlay(World, Civ, T);
		uint8 Demand = 0;
		FName Policy;
		if (!Play || Play->Target != Civ || Play->Stage != (uint8)EPressureStage::Proposed || Play->CounterDemand < (uint8)EPressureDemand::Num) { return Fail(TEXT("NoPlay"), TEXT("Command.PactNoPlay")); }
		if (!ReadDemand(C, Demand, Policy) || Demand == (uint8)EPressureDemand::Throne || !DemandValid(World, Civ, T, Demand, C.TargetCity, C.Amount, Policy)) { return Fail(TEXT("BadDemand"), TEXT("Command.PactBadDemand")); }
		return PactOk();
	}
	if (Id == TEXT("PressureYield"))
	{
		const FPressurePlay* Play = FindActivePlay(World, Civ, T);
		return Play && Play->Stage < (uint8)EPressureStage::Countdown ? PactOk() : Fail(TEXT("NoPlay"), TEXT("Command.PactNoPlay"));
	}
	return Fail(TEXT("NoEdict"), TEXT("Command.NoEdict"));
}

int32 Execute(FXWWorld& World, FName Id, const FXWCommand& C, FCivilizationHandle Civ)
{
	const FPactParams& P = PP();
	const FCivilizationHandle T = C.TargetCiv;
	const int32 Turn = World.GetCurrentTurn();
	if (Id == TEXT("Alliance")) { XWNetwork::SetLabel(World, N(Civ), AllyKind, N(T), true, TEXT("Alliance")); Note(World, Civ, T, TEXT("Alliance")); }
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
	else if (Id == TEXT("MarriageAlliance"))   // 我方的人嫁 / 娶对方的王族，迁到对方首都、入对方的籍
	{
		const FPersonHandle Theirs = PickRoyalMatch(World, C.Target, T);
		const FPersonHandle Ours = C.Target;
		const bool bLover = XWNetwork::FindBook(World, FNetNode::Of(Ours)) && XWNetwork::FindBook(World, FNetNode::Of(Ours))->Ties.ContainsByPredicate([](const FRelationTie& X) { return X.HasLabel(TEXT("Lover")); });
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (bLover && King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Ours), TEXT("Resentment"), FNetNode::Of(King), P.MarriageLoverResentment, TEXT("MarriageAlliance")); }   // 心里另有恋人（L6 为情）
		XWFamily::Wed(World, Ours, Theirs, /*bArranged*/ true, TEXT("MarriageAlliance"));
		XWNetwork::SetLabel(World, FNetNode::Of(Ours), MarriedFromKind, N(Civ), true, TEXT("MarriageAlliance"));
		World.GetEntities().ReassignPerson(Ours, T);
		if (const FCityHandle Capital = World.GetCities().GetCapitalOf(T); Capital.IsSet()) { World.GetCities().AddCitizen(Capital, Ours, World.GetEntities()); }
		XWRelations::AddOpinion(World, Civ, T, EOpinionSource::MarriageTie, P.MarriageOpinion);
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::MarriageTie, P.MarriageOpinion);
		Note(World, Civ, T, TEXT("MarriageAlliance"));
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
		if (C.bFlag) { XWNetwork::SetLabel(World, N(Civ), EmbargoKind, N(T), false, TEXT("LiftEmbargo")); Note(World, Civ, T, TEXT("LiftEmbargo")); return 1; }
		XWNetwork::SetLabel(World, N(Civ), EmbargoKind, N(T), true, TEXT("Embargo"));
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Embargoed, P.EmbargoOpinion);
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle X : Civs) { if (X != Civ && AreAllies(World, X, T)) { XWRelations::AddOpinion(World, X, Civ, EOpinionSource::Embargoed, P.EmbargoAllyOpinion); } }
		Note(World, Civ, T, TEXT("Embargo"));
	}
	else if (Id == TEXT("Loan"))
	{
		XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::Treasury(T), EYieldType::Gold, C.Amount, TEXT("Loan"));
		const int32 Principal = FMath::RoundToInt(C.Amount);
		const float Years = 1.0f / FMath::Max(0.01f, P.LoanRepayShare);
		XWNetwork::AddCount(World, N(Civ), N(T), TEXT("LoanPrincipal"), Principal);
		XWNetwork::AddCount(World, N(Civ), N(T), TEXT("LoanOwed"), FMath::RoundToInt(Principal * (1.0f + P.LoanInterest * Years)));
		Note(World, Civ, T, TEXT("Loan"), Principal);
	}
	else if (Id == TEXT("Aid"))
	{
		float Value = 0.0f;
		if (C.Amount > 0.0f) { XWHoldings::Transfer(World, FHolder::Treasury(Civ), FHolder::Treasury(T), EYieldType::Gold, C.Amount, TEXT("Aid")); Value += C.Amount; }
		if (C.Item.IsSet())
		{
			FDealItem Item;
			Item.Kind = (uint8)EDealItemKind::Item;
			Item.Item = C.Item;
			Value += XWDiplomacy::ValueDealItem(World, T, Civ, Item, /*bReceives*/ true);
			if (const FCityHandle Vault = World.GetCities().GetCapitalOf(T); Vault.IsSet()) { XWItems::MoveTo(World, C.Item, FItemLocation::InCity(Vault)); }
		}
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Aided, FMath::Min(P.AidMax, Value / FMath::Max(1.0f, P.AidDivisor)));
		Note(World, Civ, T, TEXT("Aid"), FMath::RoundToInt(Value));
	}
	else if (Id == TEXT("Teach"))
	{
		if (FCivilization* TC = World.GetEntities().FindCivilization(T); TC && C.Ids.Num() > 0) { TC->Progress.Researched.Add(C.Ids[0]); }
		XWRelations::AddOpinion(World, T, Civ, EOpinionSource::Taught, P.TeachOpinion);
		Note(World, Civ, T, TEXT("Teach"));
	}
	else if (Id == TEXT("Pressure"))
	{
		FPressurePlay& Play = World.Pacts.Plays.AddDefaulted_GetRef();
		Play.Id = World.Pacts.NextPlay++;
		Play.Initiator = Civ;
		Play.Target = T;
		ReadDemand(C, Play.Demand, Play.PolicyId);
		Play.City = C.TargetCity;
		Play.Amount = C.Amount;
		Play.Stage = (uint8)EPressureStage::Proposed;
		Play.StageTurn = Turn;
		Note(World, Civ, T, TEXT("Pressure.Proposed"), Play.Id);
		return Play.Id + 1;
	}
	else if (Id == TEXT("PressureRecruit"))
	{
		if (FPressurePlay* Play = FindPlayMutable(World, Civ, FCivilizationHandle())) { (Play->Initiator == Civ ? Play->InitiatorSide : Play->TargetSide).Add(T); }
	}
	else if (Id == TEXT("PressureCounter"))
	{
		if (FPressurePlay* Play = FindPlayMutable(World, Civ, T))
		{
			ReadDemand(C, Play->CounterDemand, Play->CounterPolicy);
			Play->CounterCity = C.TargetCity;
			Play->CounterAmount = C.Amount;
			Note(World, Play->Initiator, Play->Target, TEXT("Pressure.Counter"), (int32)Play->CounterAmount);
		}
	}
	else if (Id == TEXT("PressureYield"))
	{
		FPressurePlay* Play = FindPlayMutable(World, Civ, T);
		if (!Play) { return 0; }
		if (Play->Initiator == Civ)   // 我方退让：撤回，名分 −；对方提过反要求就照付
		{
			XWAuthority::AddLegitimacy(World, Civ, -P.PressureBackDownLegitimacy, TEXT("PressureWithdrawn"));
			if (Play->CounterDemand < (uint8)EPressureDemand::Num) { ApplyDemand(World, Play->Initiator, Play->Target, Play->CounterDemand, Play->CounterCity, Play->CounterAmount, Play->CounterPolicy); }
			EndPlay(World, *Play, TEXT("Withdrew"));
		}
		else
		{
			ApplyDemand(World, Play->Target, Play->Initiator, Play->Demand, Play->City, Play->Amount, Play->PolicyId);
			EndPlay(World, *Play, TEXT("Complied"));
		}
	}
	return 1;
}

void SetPeaceTerms(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FPeaceTerm>& Terms)
{
	TArray<FPeaceTerm> All = Terms;
	for (const FPressurePlay& Play : World.Pacts.Plays)   // 施压来的战争目标默认在里面（发起方提议和时）
	{
		if (Play.Stage != (uint8)EPressureStage::War || Play.Initiator != By || Play.Target != Target) { continue; }
		if (All.ContainsByPredicate([&Play](const FPeaceTerm& X) { return X.Demand == Play.Demand; })) { continue; }
		FPeaceTerm Goal;
		Goal.Demand = Play.Demand;
		Goal.City = Play.City;
		Goal.Amount = Play.Amount;
		Goal.PolicyId = Play.PolicyId;
		All.Add(Goal);
	}
	if (All.Num() == 0) { if (TMap<FCivilizationHandle, TArray<FPeaceTerm>>* Row = World.Pacts.PeaceTerms.Find(By)) { Row->Remove(Target); } return; }
	World.Pacts.PeaceTerms.FindOrAdd(By).Add(Target, MoveTemp(All));
}

void ReadPeaceTerms(const FXWCommand& C, TArray<FPeaceTerm>& Out)
{
	for (int32 I = 0; I < C.Ids.Num(); ++I)
	{
		EPressureDemand D = EPressureDemand::Num;
		if (!XWData::FindEnumByName(C.Ids[I].ToString(), &GetPressureDemandId, D) || D == EPressureDemand::Throne) { continue; }
		FPeaceTerm T;
		T.Demand = (uint8)D;
		T.City = D == EPressureDemand::City ? C.TargetCity : FCityHandle();
		T.Amount = D == EPressureDemand::Gold ? C.Amount : 0.0f;
		if (D == EPressureDemand::Policy && C.Ids.IsValidIndex(I + 1)) { T.PolicyId = C.Ids[++I]; }
		Out.Add(T);
	}
}

void TickTurn(FXWWorld& World)
{
	TickPlays(World);
	TickCalls(World);
	// 议和条款跟着议和提议：提议没了（过期、拒绝、打完）条款也清
	for (TPair<FCivilizationHandle, TMap<FCivilizationHandle, TArray<FPeaceTerm>>>& Row : World.Pacts.PeaceTerms)
	{
		for (auto It = Row.Value.CreateIterator(); It; ++It)
		{
			const FDiplomaticTie* Tie = XWRelations::FindTie(World.GetEntities(), Row.Key, It.Key());
			if (!Tie || Tie->State != (uint8)EDiplomaticState::War || Tie->PeaceOfferTurn == INDEX_NONE) { It.RemoveCurrent(); }
		}
	}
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
					XWHoldings::Transfer(World, FHolder::Treasury(B), FHolder::Treasury(V), EYieldType::Gold, (float)Due, TEXT("LoanRepay"));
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
	// 规则兜底：被威胁（在打仗、打不过）的王找关系最好的国结盟
	for (FCivilizationHandle C : Civs)
	{
		if (World.IsPlayerControlled(C) || GetSuzerain(World, C).IsSet() || !World.GetRulerOf(C).IsSet()) { continue; }
		float Enemy = 0.0f;
		for (FCivilizationHandle E : Civs) { if (XWRelations::IsAtWar(World.GetEntities(), C, E)) { Enemy = FMath::Max(Enemy, GetPower(World, E)); } }
		if (Enemy <= 0.0f || GetPower(World, C) >= P.ThreatPowerRatio * Enemy) { continue; }
		FCivilizationHandle Best;
		float BestOpinion = -BIG_NUMBER;
		for (FCivilizationHandle K : Civs)
		{
			if (K == C || World.IsPlayerControlled(K) || AreAllies(World, C, K) || GetSuzerain(World, K).IsSet() || XWRelations::GetState(World.GetEntities(), C, K) != EDiplomaticState::Peace) { continue; }
			const float O = XWDiplomacy::GetOpinion(World, K, C);
			if (O >= P.AllianceOpinion && O > BestOpinion && !AtWarWithAlliesOf(World, C, K) && AllianceScore(World, C, K) >= 0.0f) { Best = K; BestOpinion = O; }
		}
		if (Best.IsSet()) { XWNetwork::SetLabel(World, N(C), AllyKind, N(Best), true, TEXT("ThreatAlliance")); Note(World, C, Best, TEXT("Alliance")); }
	}
}

} // namespace XWPacts
