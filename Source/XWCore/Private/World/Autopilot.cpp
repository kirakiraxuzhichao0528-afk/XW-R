// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Autopilot.h"

#include "Core/XWDiag.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/AIDecisions.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Bonds.h"
#include "World/CityGrowth.h"
#include "World/Commands.h"
#include "World/Errands.h"
#include "World/Memorials.h"
#include "World/Observation.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/PlayerEvents.h"
#include "World/Rules.h"
#include "World/XWWorld.h"
#include "World/YogStart.h"
#include "Entity/SequenceTable.h"

namespace
{
	const FName AutoCategory(TEXT("Autopilot"));

	void Note(const FString& Key) { XWDiag::Count(AutoCategory, FName(*Key), INDEX_NONE); }

	/** 托管长跑的读数（不进存档；只在这一局里用） */
	struct FAutopilotStats
	{
		int32 Turns = 0;
		int32 Spent[(int32)EEnergyKind::Num] = {};
		int32 MaxStrainTier = 0;
		TSet<int32> PresenceErrands;
	};
	FAutopilotStats& Stats() { static FAutopilotStats S; return S; }

	/** 犹格的能力：先试一下，还没解锁（序列不够）的不下、只记一笔 */
	bool Unlocked(FXWWorld& World, FXWCommand C, const TCHAR* What)
	{
		C.Source = ECommandSource::Player;
		C.Issuer = World.GetProtagonist();
		const FCommandResult R = XWCommand::Check(World, C);
		if (R.Code == TEXT("YogLocked")) { Note(FString::Printf(TEXT("Ability.%s.Locked"), What)); return false; }
		return true;
	}

	FCommandResult Issue(FXWWorld& World, FXWCommand C, const TCHAR* What)
	{
		C.Source = ECommandSource::Player;
		if (!C.Issuer.IsSet()) { C.Issuer = World.GetProtagonist(); }
		const FCommandResult R = XWCommand::Issue(World, C);
		Note(FString::Printf(TEXT("Cmd.%s.%s"), What, R.bOk ? TEXT("Ok") : *R.Code));
		return R;
	}

	// --- 剧情：一律第一项（用户定 1 乙） --------------------------------------------

	void ChooseStories(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<const FStoryRecord*> Awaiting;
		XWStoryEngine::GetAwaiting(World, Civ, Awaiting);
		TArray<FString> Ids;
		for (const FStoryRecord* R : Awaiting) { Ids.Add(R->Id); }
		for (const FString& Id : Ids)
		{
			const FStoryRecord* R = World.StoryState.Records.FindByPredicate([&Id](const FStoryRecord& X) { return X.Id == Id && X.bAwaitingPlayer; });
			const FStoryDef* Story = R ? XWStory::FindStory(Id) : nullptr;
			if (!Story) { continue; }
			TArray<FStoryRoute> Routes;
			XWStoryEngine::ListRoutes(World, *Story, XWStoryEngine::MakeBinding(World, *R), 32, Routes);
			if (Routes.Num() == 0) { continue; }
			const FStoryRoute* First = &Routes[0];
			auto Less = [](const TArray<int32>& A, const TArray<int32>& B)
			{
				for (int32 I = 0; I < FMath::Min(A.Num(), B.Num()); ++I) { if (A[I] != B[I]) { return A[I] < B[I]; } }
				return A.Num() < B.Num();
			};
			for (const FStoryRoute& Route : Routes) { if (Less(Route.Path, First->Path)) { First = &Route; } }   // 每次抉择都选第一个
			FXWCommand C;
			C.Verb = ECommandVerb::ChooseStory;
			C.Id = FName(*Id);
			for (int32 Step : First->Path) { C.Ids.Add(FName(*FString::FromInt(Step))); }
			Issue(World, C, TEXT("ChooseStory"));
		}
	}

	// --- 神谕：三选一 ---------------------------------------------------------------

	void ChooseOracles(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FOracleSeat* S = XWOracles::FindCivSeat(World, Civ);
		if (!S || S->Choices.Num() == 0) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::ChooseOracle;
		C.Slot = XWAIDecisions::PickOracle(World, *S);
		Issue(World, C, TEXT("ChooseOracle"));
	}

	// --- 王树：以玩家的身份下 ---------------------------------------------------------

	void RunKing(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
		TArray<FXWCommand> Orders;
		XWRules::DecideKing(World, Obs, Orders);
		for (FXWCommand& O : Orders)
		{
			O.Source = ECommandSource::Player;
			O.Issuer = World.GetProtagonist();
			const FCommandResult R = XWAIDecisions::IssueAsKing(World, O);
			Note(FString::Printf(TEXT("King.%s.%s"), GetCommandVerbId(O.Verb), R.bOk ? TEXT("Ok") : *R.Code));
		}
	}

	// --- 玩家替身：代批、犹格的能力 ---------------------------------------------------

	/** 每年：例行、表、差事三组交最信任的近臣代批（没交过、或交的人不在了） */
	void DelegateRescripts(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle Hero = World.GetProtagonist();
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		FPersonHandle Best;
		float BestTrust = -BIG_NUMBER;
		for (FPersonHandle H : CivData->People)
		{
			if (!XWOffices::HasFunction(World, H, TEXT("Intimate"))) { continue; }
			const float Trust = XWBonds::GetEffective(World, Hero, TEXT("Trust"), H);
			if (Trust > BestTrust) { BestTrust = Trust; Best = H; }
		}
		if (!Best.IsSet()) { return; }
		for (const TCHAR* Group : { TEXT("Routine"), TEXT("Memo"), TEXT("Errand") })
		{
			const FPersonHandle* Now = World.Memorials.Delegates.Find(Group);
			if (Now && *Now == Best) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::DelegateRescript;
			C.Id = Group;
			C.Target = Best;
			Issue(World, C, TEXT("DelegateRescript"));
		}
	}

	void UseAbilities(FXWWorld& World, FCivilizationHandle Civ, bool bYear)
	{
		const FPersonHandle Hero = World.GetProtagonist();
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		if (bYear)   // 看面板：王最不信的二级官
		{
			FPersonHandle Pick;
			float Lowest = BIG_NUMBER;
			for (FPersonHandle H : CivData->People)
			{
				const FRegimeOfficeDef* O = H != Hero ? XWOffices::GetOffice(World, H) : nullptr;
				if (!O || O->Tier != 2) { continue; }
				const float Trust = XWBonds::GetEffective(World, Hero, TEXT("Trust"), H);
				if (Trust < Lowest) { Lowest = Trust; Pick = H; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::YogPanel;
			C.Target = Pick;
			if (Pick.IsSet() && Unlocked(World, C, TEXT("YogPanel"))) { Issue(World, C, TEXT("YogPanel")); }
		}
		// 亲临：本国在探索的队伍（一个差事一次）；拨动命运：本国最险的差事（败露几率最高）
		const FErrand* Riskiest = nullptr;
		float Risk = -1.0f;
		for (const FErrand& E : World.Errands.List)
		{
			const FPerson* Leader = World.GetEntities().FindPerson(E.Leader);
			if (E.Status != EErrandStatus::Active || !Leader || Leader->Civilization != Civ) { continue; }
			if (E.Kind == TEXT("Explore") && Leader->IsOnMap() && !Stats().PresenceErrands.Contains(E.Id))
			{
				FXWCommand C;
				C.Verb = ECommandVerb::YogPresence;
				C.Tile = Leader->TileIndex;
				if (Unlocked(World, C, TEXT("YogPresence")) && Issue(World, C, TEXT("YogPresence")).bOk) { Stats().PresenceErrands.Add(E.Id); }
			}
			const float R = XWErrands::GetExposureChance(World, E);
			if (R > Risk) { Risk = R; Riskiest = &E; }
		}
		FXWCommand Fate;
		Fate.Verb = ECommandVerb::YogFate;
		Fate.Slot = Riskiest ? Riskiest->Id : INDEX_NONE;
		if (Riskiest && Unlocked(World, Fate, TEXT("YogFate"))) { Issue(World, Fate, TEXT("YogFate")); }
	}

	// --- 挡回合的玩家事件 -------------------------------------------------------------

	/** 饿肚子选谁：城里最老的（王、主角除外） */
	FPersonHandle PickStarve(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		FPersonHandle Pick;
		float Oldest = -1.0f;
		for (FPersonHandle H : City ? City->Citizens : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Age > Oldest && XWCityGrowth::CanStarve(World, CityHandle, H)) { Oldest = P->Age; Pick = H; }
		}
		return Pick;
	}

	/** 处理一件；处理了返回 true（处理没处理掉，下一圈再 Collect 看） */
	bool Handle(FXWWorld& World, FCivilizationHandle Civ, const FPlayerEvent& E)
	{
		const FName K = E.Kind;
		FXWCommand C;
		if (K == TEXT("Story")) { ChooseStories(World, Civ); return true; }
		if (K == TEXT("Oracle")) { ChooseOracles(World, Civ); return true; }
		if (K == TEXT("BattleTurn")) { C.Verb = ECommandVerb::Pass; C.Issuer = E.Person; return Issue(World, C, TEXT("Pass")).bOk; }
		if (K == TEXT("BattleTurnCity")) { C.Verb = ECommandVerb::CityPass; C.City = E.City; return Issue(World, C, TEXT("CityPass")).bOk; }
		if (K == TEXT("Idle")) { C.Verb = ECommandVerb::Standby; C.Issuer = E.Person; return Issue(World, C, TEXT("Standby")).bOk; }
		if (K == TEXT("Research"))
		{
			const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
			for (int32 T = 0; CivData && T < (int32)EProgressTree::Num; ++T)
			{
				if (!CivData->Progress.GetCurrentResearch((EProgressTree)T).IsNone()) { continue; }
				const FName Next = XWProgress::PickNextResearch((EProgressTree)T, CivData->Progress, World.GetTrees());
				if (Next.IsNone()) { continue; }
				FXWCommand R;
				R.Verb = ECommandVerb::SetResearch;
				R.Id = Next;
				Issue(World, R, TEXT("SetResearch"));
			}
			return true;
		}
		if (K == TEXT("Memorials"))   // 急奏：再批一遍（可透支）；还在就明确留中
		{
			XWAIDecisions::RunCourt(World, Civ, true);
			TArray<int32> Ids;
			for (const FMemorial& M : World.Memorials.List) { if (M.Civ == Civ && M.bUrgent && M.Status == EMemorialStatus::Pending && !XWMemorials::GetDelegateFor(World, M).IsSet()) { Ids.Add(M.Id); } }
			for (int32 Id : Ids)
			{
				FXWCommand H;
				H.Verb = ECommandVerb::Rescript;
				H.Id = TEXT("Hold");
				H.Slot = Id;
				Issue(World, H, TEXT("RescriptHold"));
			}
			return true;
		}
		if (K == TEXT("Starving"))
		{
			C.Verb = ECommandVerb::Starve;
			C.City = E.City;
			C.Target = PickStarve(World, E.City);
			return C.Target.IsSet() && Issue(World, C, TEXT("Starve")).bOk;
		}
		if (!E.PutOffKey.IsEmpty())   // 信仰动荡、倒下、被传教：先不管
		{
			C.Verb = ECommandVerb::PutOff;
			C.Id = FName(*E.PutOffKey);
			return Issue(World, C, TEXT("PutOff")).bOk;
		}
		if (K == TEXT("Production") && E.City.IsSet())   // 首都的队列空了：照城主树排一项（城主树在回合开始才跑）
		{
			FRandomStream Rand(World.GetWorldSeed() + World.GetCurrentTurn());
			TArray<FXWCommand> Orders;
			XWRules::DecideGovernor(World, XWObserve::ObserveCity(World, E.City), Rand, Orders);
			bool bOk = false;
			for (FXWCommand& O : Orders)
			{
				if (O.Verb != ECommandVerb::EnqueueBuilding && O.Verb != ECommandVerb::EnqueueDistrict && O.Verb != ECommandVerb::EnqueueWonder && O.Verb != ECommandVerb::EnqueueRepair) { continue; }
				O.Issuer = World.GetProtagonist();
				bOk |= Issue(World, O, TEXT("Enqueue")).bOk;
			}
			return bOk;
		}
		return false;   // 别的没有替身的做法
	}

	void ResolveEvents(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FPlayerEvent> Events;
		for (int32 Round = 0; Round < 3; ++Round)
		{
			XWPlayerEvents::Collect(World, Civ, Events);
			bool bAny = false;
			for (const FPlayerEvent& E : Events)
			{
				if (!E.bBlocking || E.bPutOff) { continue; }
				bAny = true;
				if (Round == 0) { Note(FString::Printf(TEXT("Event.%s.Seen"), *E.Kind.ToString())); }
				Handle(World, Civ, E);
			}
			if (!bAny) { return; }
		}
		XWPlayerEvents::Collect(World, Civ, Events);   // 转了三圈还挡着的：卡住（真游戏里结束回合按钮会挡住）
		for (const FPlayerEvent& E : Events)
		{
			if (!E.bBlocking || E.bPutOff) { continue; }
			Note(FString::Printf(TEXT("Event.%s.Stuck"), *E.Kind.ToString()));
			UE_LOG(LogTemp, Display, TEXT("[XW.Auto] turn %d stuck: %s %s"), World.GetCurrentTurn(), *E.Kind.ToString(), *E.Text);
		}
	}
}

namespace XWAutopilot
{

bool Begin(FXWWorld& World)
{
	Stats() = FAutopilotStats();
	TArray<int32> Sites;
	XWYogStart::RecommendSites(World, 1, Sites);
	if (Sites.Num() == 0) { UE_LOG(LogTemp, Error, TEXT("[XW.Auto] no recommended site for the Yog capital")); return false; }
	const EYogStartResult Found = XWYogStart::Found(World, Sites[0], XWYogStart::SuggestCityName(World));
	if (Found != EYogStartResult::Ok) { UE_LOG(LogTemp, Error, TEXT("[XW.Auto] cannot found the Yog capital: %s"), GetYogStartResultId(Found)); return false; }
	TArray<FPerson> Children;
	XWYogStart::RollChildren(World, Children);
	if (Children.Num() > 0)
	{
		const EYogStartResult Born = XWYogStart::BirthChild(World, 0, Children[0].Name);   // 开局一律第一项（用户定 1 乙）
		if (Born != EYogStartResult::Ok) { UE_LOG(LogTemp, Warning, TEXT("[XW.Auto] Adam child not born: %s"), GetYogStartResultId(Born)); }
	}
	World.bAutopilot = true;
	FXWCommand C;
	C.Verb = ECommandVerb::SetInnerVoice;
	C.bFlag = true;
	Issue(World, C, TEXT("SetInnerVoice"));
	UE_LOG(LogTemp, Display, TEXT("[XW.Auto] Yog capital founded at tile %d; autopilot on"), Sites[0]);
	return true;
}

void RunTurn(FXWWorld& World, bool bInGame)
{
	if (!World.bAutopilot || World.bGameOver) { return; }
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
	if (!Civ.IsSet() || !World.GetEntities().FindPerson(World.GetProtagonist())) { return; }
	const bool bYear = XWAging::IsNewYear(World);
	ChooseStories(World, Civ);
	ChooseOracles(World, Civ);
	if (bYear) { DelegateRescripts(World, Civ); }
	RunKing(World, Civ);
	XWAIDecisions::RunCourt(World, Civ, true);
	XWAIDecisions::AnswerBargainsAsPlayer(World);
	if (!bInGame) { UseAbilities(World, Civ, bYear); }
	XWAIDecisions::AnswerBargainsAsPlayer(World);
	ResolveEvents(World, Civ);
	// 读数：这回合花的精力、劳累
	FAutopilotStats& S = Stats();
	++S.Turns;
	for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K) { S.Spent[K] += World.Authority.Spent[K]; }
	if (const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist())) { S.MaxStrainTier = FMath::Max(S.MaxStrainTier, XWAuthority::GetStrainTier(*Hero)); }
}

void Report(const FXWWorld& World)
{
	if (!World.bAutopilot) { return; }
	const FAutopilotStats& S = Stats();
	const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
	FString Energy;
	for (int32 K = 0; K < (int32)EEnergyKind::Num; ++K) { Energy += FString::Printf(TEXT("%s%s %.2f"), K ? TEXT(", ") : TEXT(""), GetEnergyKindId((EEnergyKind)K), S.Turns ? (float)S.Spent[K] / S.Turns : 0.0f); }
	UE_LOG(LogTemp, Display, TEXT("[XW.Auto] turns %d | protagonist %s | energy spent per turn: %s | worst strain tier %d | game over %s"),
		S.Turns, Hero ? *FString::Printf(TEXT("alive, rank %s, strain %.0f"), GetSequenceRankId(Hero->Rank), Hero->Strain) : TEXT("dead"), *Energy, S.MaxStrainTier, World.bGameOver ? TEXT("yes") : TEXT("no"));
	if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(AutoCategory))
	{
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogTemp, Display, TEXT("[XW.Auto] %s %d"), *K.ToString(), Got->FindChecked(K).Total); }
	}
}

} // namespace XWAutopilot
