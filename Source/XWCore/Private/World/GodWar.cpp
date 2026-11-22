// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/GodWar.h"
#include "World/GodKingdom.h"

#include "Core/XWParams.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Chronicle.h"
#include "World/Exploration.h"
#include "World/Holdings.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWLog.h"

const TCHAR* GetGodWarResultId(EGodWarResult Result)
{
	switch (Result)
	{
	case EGodWarResult::Ok:        return TEXT("Ok");
	case EGodWarResult::NoGod:     return TEXT("NoGod");
	case EGodWarResult::Busy:      return TEXT("Busy");
	case EGodWarResult::NoTeam:    return TEXT("NoTeam");
	case EGodWarResult::TooMany:   return TEXT("TooMany");
	case EGodWarResult::BadMember: return TEXT("BadMember");
	case EGodWarResult::CannotFly: return TEXT("CannotFly");
	case EGodWarResult::Sealed:    return TEXT("Sealed");
	case EGodWarResult::NoArena:   return TEXT("NoArena");
	case EGodWarResult::NoAdam:    return TEXT("NoAdam");
	case EGodWarResult::NoHero:    return TEXT("NoHero");
	case EGodWarResult::NoDivinity: return TEXT("NoDivinity");
	default:                       return TEXT("Unknown");
	}
}

namespace XWGodWar
{

namespace
{
	const FStarBattleParams& P() { return XWParams::Get<FStarBattleParams>(); }

	void Note(FXWWorld& World, EChronicleKind Kind, const FGodWar& W)
	{
		const FGod* G = World.GetGods().Find(W.God);
		const FCivilization* C = World.GetEntities().FindCivilization(W.Civ);
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.God = W.God;
		Entry.Civ = W.Civ;
		Entry.SubjectName = G ? G->Name : FString();
		Entry.OtherName = C ? C->Name : FString();
		Entry.Count = W.Team.Num();
		Entry.Tile = G ? G->EarthTile : INDEX_NONE;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	/** 打完：带子里的人（倒下的也算）放回神落地那一格附近 */
	void ReturnTeam(FXWWorld& World, const FGodWar& W)
	{
		const FGod* G = World.GetGods().Find(W.God);
		const int32 Anchor = G ? G->EarthTile : INDEX_NONE;
		if (Anchor == INDEX_NONE) { return; }
		for (FPersonHandle H : W.Team)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (!X || !X->IsOnMap() || !World.GetMap().IsArenaTile(X->TileIndex)) { continue; }
			XWExploration::ReturnFromArena(World, H, Anchor, P().ReturnRadius);
		}
	}

	/** 打死的外神坠落成一座新的天然神迹（汇总第 37 条甲）：落在它那一格，神迹表 `NW.Remains.<名>`（「坠落」那几行，建图不放）；
	 *  那一格已有神迹或是城心就不落；补一处探索点，能探、能发术式 */
	void FallAsWonder(FXWWorld& World, FGodHandle God)
	{
		const FGod* G = World.GetGods().Find(God);
		if (!G || !G->IsBeyondOuter() || G->EarthTile == INDEX_NONE || XWParams::Get<FOuterArrivalParams>().CorpseBecomesWonder <= 0) { return; }
		FString Short = G->OuterId.ToString();
		Short.RemoveFromStart(TEXT("Outer."));
		const FName DefId(*(FString(TEXT("NW.Remains.")) + Short));
		const FLandmarkId Lid = XWLandmarks::FindId(DefId);
		const int32 T = G->EarthTile;
		if (!Lid.IsValid() || World.GetMap().GetTile(T).Landmark.IsValid()) { return; }
		bool bCity = false;
		World.GetCities().ForEachCity([&bCity, T](FCityHandle, const FCity& C) { bCity |= C.CenterTile == T; });
		if (bCity) { return; }
		World.GetMapMutable().SetLandmark(T, Lid);
		FLandmarkInstance Inst;
		Inst.DefId = DefId;
		Inst.Tiles.Add(T);
		World.GetGenResultMutable().Landmarks.Add(MoveTemp(Inst));
		XWExploration::AddWonderSite(World, DefId, T);
		UE_LOG(LogXWCore, Log, TEXT("[XW.GodWar] %s's remains fell on tile %d as %s"), *G->Name, T, *DefId.ToString());
	}

	/** 远征莎布收尾（B9-9）：赢了 = 结局「终结莎布」（B9-10），去的人放回首都旁；输了去的人都死 */
	void SettleExpedition(FXWWorld& World, const FGodWar& W, bool bWon)
	{
		const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
		FChronicleEntry Entry;
		Entry.Kind = bWon ? EChronicleKind::ShubSlain : EChronicleKind::ShubExpeditionLost;
		Entry.Civ = W.Civ;
		Entry.SubjectName = Hero ? Hero->Name : FString();
		Entry.Count = W.Team.Num();
		XWChronicle::Note(World, MoveTemp(Entry));
		if (!bWon)
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.GodWar] Turn %d: the expedition to Shub-Niggurath was lost; nobody came back"), World.GetCurrentTurn());
			for (FPersonHandle H : W.Team) { if (World.GetEntities().FindPerson(H)) { World.KillPerson(H, FPersonHandle(), TEXT("ShubExpedition")); } }
			return;
		}
		int32 Anchor = INDEX_NONE;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(W.Civ, Cities);
		for (FCityHandle C : Cities) { const FCity* City = World.GetCities().Find(C); if (City && (City->bIsCapital || Anchor == INDEX_NONE)) { Anchor = City->CenterTile; } }
		for (FPersonHandle H : W.Team)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (X && X->IsOnMap() && World.GetMap().IsArenaTile(X->TileIndex) && Anchor != INDEX_NONE) { XWExploration::ReturnFromArena(World, H, Anchor, P().ReturnRadius); }
		}
		if (!World.bGameOver)   // 结局「终结莎布」（B9-10）：不再有新的外神
		{
			World.bGameOver = true;
			World.EndingCause = TEXT("ShubSlain");
			World.EndingWho = Hero ? Hero->Name : FString();
			World.EndingSlayer.Reset();
			UE_LOG(LogXWCore, Display, TEXT("[XW.GodWar] Shub-Niggurath slain; game over (ShubSlain)"));
		}
	}

	float BloodOf(const FXWWorld& World, FGodHandle God)
	{
		const FMonsterDef* D = XWMonsters::Find(GetUnitOf(World, God));
		const FGod* G = World.GetGods().Find(God);
		if (!D || !G) { return 0.0f; }
		const float Scale = G->OuterRound > 1 ? FMath::Pow(FMath::Max(1.0f, XWParams::Get<FOuterArrivalParams>().RoundStrengthPct) / 100.0f, (float)(G->OuterRound - 1)) : 1.0f;
		return D->Blood * Scale;
	}

	/** 别国照规则兜底组队（汇总第 36 条）：神落在离本国城 `AIJoinRadius` 以内；本国会飞、站着的人按血从多到少凑，凑到神的血 × `AIPowerRatio` 才上 */
	void RunAI(FXWWorld& World)
	{
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FGodHandle GH : Gods)
		{
			const FGod* G = World.GetGods().Find(GH);
			if (!G || !G->IsAlive() || G->bIsPlayerGod || G->Presence != EGodPresence::Earth || G->EarthTile == INDEX_NONE) { continue; }
			if (World.GodWars.Active.ContainsByPredicate([GH](const FGodWar& W) { return W.God == GH; })) { continue; }
			const float Need = BloodOf(World, GH) * P().AIPowerRatio;
			for (FCivilizationHandle CH : Civs)
			{
				if (World.IsPlayerControlled(CH) || World.GodWars.Active.ContainsByPredicate([CH](const FGodWar& W) { return W.Civ == CH; })) { continue; }
				bool bNear = false;
				TArray<FCityHandle> Cities;
				World.GetCities().GetCitiesOf(CH, Cities);
				for (FCityHandle C : Cities) { const FCity* City = World.GetCities().Find(C); if (City && City->CenterTile != INDEX_NONE && World.GetGrid().GetDistance(City->CenterTile, G->EarthTile) <= P().AIJoinRadius) { bNear = true; break; } }
				if (!bNear) { continue; }
				const FCivilization* Civ = World.GetEntities().FindCivilization(CH);
				if (!Civ) { continue; }
				TArray<FPersonHandle> Flyers;
				for (FPersonHandle H : Civ->People)
				{
					const FPerson* X = World.GetEntities().FindPerson(H);
					if (X && !X->IsMonster() && X->IsStanding() && !(X->bProtagonist && X->bSkillsSealed) && XWMovement::GetMovementParamsFor(World, H).bFlying) { Flyers.Add(H); }
				}
				Flyers.StableSort([&World](const FPersonHandle& A, const FPersonHandle& B) { return World.GetEntities().FindPerson(A)->BoundReason > World.GetEntities().FindPerson(B)->BoundReason; });
				TArray<FPersonHandle> Team;
				float Sum = 0.0f;
				for (FPersonHandle H : Flyers)
				{
					if (Team.Num() >= P().MaxTeam || Sum >= Need) { break; }
					Team.Add(H);
					Sum += World.GetEntities().FindPerson(H)->BoundReason;
				}
				if (Team.Num() == 0 || Sum < Need) { continue; }
				if (Start(World, CH, GH, Team) == EGodWarResult::Ok) { break; }
			}
		}
	}
}

FName GetUnitOf(const FXWWorld& World, FGodHandle God)
{
	const FGod* G = World.GetGods().Find(God);
	if (!G) { return NAME_None; }
	if (G->IsBeyondOuter()) { const FOuterGodDef* D = XWOuterGods::FindBeyondDef(G->OuterId); return D ? D->Unit : NAME_None; }
	return TEXT("Monster.OldOne");
}

FGodHandle FindGodAt(const FXWWorld& World, int32 Tile)
{
	FGodHandle Found;
	World.GetGods().ForEachGod([&Found, Tile](FGodHandle H, const FGod& G) { if (!Found.IsSet() && G.IsAlive() && G.Presence == EGodPresence::Earth && G.EarthTile == Tile) { Found = H; } });
	return Found;
}

EGodWarResult Check(const FXWWorld& World, FCivilizationHandle Civ, FGodHandle God, const TArray<FPersonHandle>& Team)
{
	const FGod* G = World.GetGods().Find(God);
	if (!G || !G->IsAlive() || G->bIsPlayerGod || G->Presence != EGodPresence::Earth || GetUnitOf(World, God).IsNone()) { return EGodWarResult::NoGod; }
	if (World.GodWars.Active.ContainsByPredicate([God](const FGodWar& W) { return W.God == God; })) { return EGodWarResult::Busy; }
	if (Team.Num() == 0) { return EGodWarResult::NoTeam; }
	if (Team.Num() > P().MaxTeam) { return EGodWarResult::TooMany; }
	TSet<FPersonHandle> Seen;
	for (FPersonHandle H : Team)
	{
		const FPerson* X = World.GetEntities().FindPerson(H);
		if (!X || X->IsMonster() || X->Civilization != Civ || !X->IsStanding() || Seen.Contains(H)) { return EGodWarResult::BadMember; }
		Seen.Add(H);
		if (X->bProtagonist && X->bSkillsSealed) { return EGodWarResult::Sealed; }   // 主角禁制解开后才能上（世界构造第十三节第 4 条）
		if (!XWMovement::GetMovementParamsFor(World, H).bFlying) { return EGodWarResult::CannotFly; }
	}
	if (XWExploration::PickFreeArena(World) == INDEX_NONE) { return EGodWarResult::NoArena; }
	return EGodWarResult::Ok;
}

float GetBlood(const FXWWorld& World, FGodHandle God)
{
	if (!God.IsSet())
	{
		const FMonsterDef* D = XWMonsters::Find(TEXT("Monster.Outer.Shub"));
		return D ? D->Blood : 0.0f;
	}
	return BloodOf(World, God);
}

EGodWarResult CheckMember(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, bool bShub)
{
	const FPerson* X = World.GetEntities().FindPerson(Person);
	const bool bAdam = bShub && Person == World.Adam;   // 远征：亚当可能入了别的国，照样能去
	if (!X || X->IsMonster() || (!bAdam && X->Civilization != Civ) || !X->IsStanding()) { return EGodWarResult::BadMember; }
	if (X->bProtagonist && X->bSkillsSealed) { return EGodWarResult::Sealed; }
	if (!XWMovement::GetMovementParamsFor(World, Person).bFlying) { return EGodWarResult::CannotFly; }
	return EGodWarResult::Ok;
}

float GetTeamBlood(const FXWWorld& World, const TArray<FPersonHandle>& Team)
{
	float Sum = 0.0f;
	for (FPersonHandle H : Team) { if (const FPerson* X = World.GetEntities().FindPerson(H)) { Sum += X->GetHeldDivinity(); } }
	return Sum;
}

int32 GetLandedTurn(const FXWWorld& World, FGodHandle God)
{
	const FGod* G = World.GetGods().Find(God);
	if (!G) { return INDEX_NONE; }
	const TArray<FChronicleEntry>& All = World.GetChronicle().GetEntries();
	for (int32 I = All.Num() - 1; I >= 0; --I)
	{
		const FChronicleEntry& E = All[I];
		if ((E.Kind == EChronicleKind::OuterLanded || E.Kind == EChronicleKind::OldOneDescended) && E.SubjectName == G->Name) { return E.Turn; }
	}
	return INDEX_NONE;
}

EGodWarResult CheckExpedition(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FPersonHandle>& Team)
{
	const FExpeditionParams& E = XWParams::Get<FExpeditionParams>();
	const FPersonHandle Hero = World.GetProtagonist();
	const FPerson* H = World.GetEntities().FindPerson(Hero);
	if (World.GodWars.Active.ContainsByPredicate([](const FGodWar& W) { return W.bShub; })) { return EGodWarResult::Busy; }
	if (Team.Num() == 0) { return EGodWarResult::NoTeam; }
	if (Team.Num() > E.MaxTeam) { return EGodWarResult::TooMany; }
	if (!H || H->bSkillsSealed) { return EGodWarResult::Sealed; }
	if (E.RequireAdamAndYog > 0)
	{
		if (!World.AdamState.bFreed || !World.GetEntities().FindPerson(World.Adam) || !Team.Contains(World.Adam)) { return EGodWarResult::NoAdam; }
		if (!Team.Contains(Hero)) { return EGodWarResult::NoHero; }
	}
	TSet<FPersonHandle> Seen;
	for (FPersonHandle P : Team)
	{
		const FPerson* X = World.GetEntities().FindPerson(P);
		const bool bAdam = P == World.Adam;   // 亚当可能入了别的国，照样能去（血脉牵引）
		if (!X || X->IsMonster() || (!bAdam && X->Civilization != Civ) || !X->IsStanding() || Seen.Contains(P)) { return EGodWarResult::BadMember; }
		Seen.Add(P);
		if (!XWMovement::GetMovementParamsFor(World, P).bFlying) { return EGodWarResult::CannotFly; }
	}
	const FPerson* HeroP = World.GetEntities().FindPerson(Hero);
	if (!HeroP || XWHoldings::Get(World, FHolder::Treasury(HeroP->Civilization), EYieldType::Divinity) < E.ShubCost) { return EGodWarResult::NoDivinity; }   // 花本国国库（用户 11-11）
	if (XWExploration::PickFreeArena(World) == INDEX_NONE) { return EGodWarResult::NoArena; }
	return EGodWarResult::Ok;
}

EGodWarResult StartExpedition(FXWWorld& World, FCivilizationHandle Civ, const TArray<FPersonHandle>& Team)
{
	const EGodWarResult R = CheckExpedition(World, Civ, Team);
	if (R != EGodWarResult::Ok) { return R; }
	FGodWar W;
	W.Civ = Civ;
	W.bShub = true;
	W.Arena = XWExploration::PickFreeArena(World);
	W.Since = World.GetCurrentTurn();
	W.Unit = XWMonsters::Spawn(World, TEXT("Monster.Outer.Shub"), W.Arena);
	if (!W.Unit.IsSet()) { return EGodWarResult::NoArena; }
	XWGodKingdom::SyncOne(World, World.GetProtagonist());   // 神国：远征花的就是主角的神性
	XWHoldings::Spend(World, FHolder::Treasury(World.GetEntities().FindPerson(World.GetProtagonist())->Civilization), EYieldType::Divinity, XWParams::Get<FExpeditionParams>().ShubCost, TEXT("ShubExpedition"));
	for (FPersonHandle H : Team)
	{
		if (World.GetCities().GetCityOf(H).IsSet() && XWMovement::LeaveCity(World, H) != ECityPassResult::Ok) { continue; }
		if (XWExploration::PlaceInArena(World, H, W.Arena, 1)) { W.Team.Add(H); }
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.GodWar] Turn %d: expedition to Shub-Niggurath, %d went through the door"), W.Since, W.Team.Num());
	World.GodWars.Active.Add(MoveTemp(W));
	return EGodWarResult::Ok;
}

EGodWarResult Start(FXWWorld& World, FCivilizationHandle Civ, FGodHandle God, const TArray<FPersonHandle>& Team)
{
	const EGodWarResult R = Check(World, Civ, God, Team);
	if (R != EGodWarResult::Ok) { return R; }
	FGodWar W;
	W.God = God;
	W.Civ = Civ;
	W.Arena = XWExploration::PickFreeArena(World);
	W.Since = World.GetCurrentTurn();
	W.Unit = XWMonsters::Spawn(World, GetUnitOf(World, God), W.Arena);
	if (!W.Unit.IsSet()) { return EGodWarResult::NoArena; }
	const float Blood = BloodOf(World, God);
	if (FPerson* U = World.GetEntities().FindPerson(W.Unit); U && Blood > 0.0f) { U->DivinityCap = Blood; U->BoundReason = Blood; }   // 再来的一批强度上浮（汇总第 38 条）
	for (FPersonHandle H : Team)
	{
		if (World.GetCities().GetCityOf(H).IsSet() && XWMovement::LeaveCity(World, H) != ECityPassResult::Ok) { continue; }   // 在城里：先出城再飞上去
		if (XWExploration::PlaceInArena(World, H, W.Arena, 1)) { W.Team.Add(H); }   // 贴着神的单位站：带子里规则兜底不走动，站开了就够不着
	}
	const FGod* G = World.GetGods().Find(God);
	UE_LOG(LogXWCore, Log, TEXT("[XW.GodWar] Turn %d: god war against %s, %d flew up"), W.Since, G ? *G->Name : TEXT("?"), W.Team.Num());
	World.GodWars.Active.Add(MoveTemp(W));
	return EGodWarResult::Ok;
}

void TickYear(FXWWorld& World)
{
	const int32 Now = World.GetCurrentTurn();
	for (int32 I = World.GodWars.Active.Num() - 1; I >= 0; --I)
	{
		FGodWar W = World.GodWars.Active[I];
		const FPerson* U = World.GetEntities().FindPerson(W.Unit);
		const bool bWon = !U || !U->IsStanding();
		bool bTeamUp = false;
		for (FPersonHandle H : W.Team)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (X && X->IsOnMap() && X->IsStanding() && XWExploration::IsInArena(World, W.Arena, X->TileIndex)) { bTeamUp = true; }
		}
		if (!bWon && bTeamUp && Now - W.Since < FMath::Max(1, P().FightYearsMax)) { continue; }   // 还在打
		World.GodWars.Active.RemoveAt(I);
		if (U) { World.KillPerson(W.Unit, FPersonHandle(), TEXT("GodWar")); }   // 星空单位撤掉（打死了也一并收尾）
		if (W.bShub)
		{
			SettleExpedition(World, W, bWon);
			continue;
		}
		ReturnTeam(World, W);
		if (bWon)
		{
			if (FGod* G = World.GetGods().Find(W.God))
			{
				G->State = EGodState::Fallen;   // 消灭：不再算四位之一（世界构造第十三节第 3 条）
				UE_LOG(LogXWCore, Log, TEXT("[XW.GodWar] Turn %d: %s slain in the god war"), Now, *G->Name);
			}
			Note(World, EChronicleKind::OuterSlain, W);
			FallAsWonder(World, W.God);
		}
		else
		{
			Note(World, EChronicleKind::GodWarFailed, W);
		}
	}
	RunAI(World);
}

} // namespace XWGodWar
