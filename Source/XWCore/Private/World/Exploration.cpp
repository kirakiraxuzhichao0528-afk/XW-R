// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Exploration.h"
#include "World/ExplorationContent.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "Hex/HexGrid.h"
#include "Movement/MovementRules.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Disasters.h"
#include "World/Errands.h"
#include "World/Gaze.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"
#include "World/Modifiers.h"
#include "World/MoveOrders.h"
#include "World/Morale.h"
#include "World/NeutralSkillPool.h"
#include "World/ReasonPool.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/WorldMap.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"

const TCHAR* GetExploreSiteKindId(EExploreSiteKind Kind)
{
	switch (Kind)
	{
	case EExploreSiteKind::Wonder: return TEXT("Wonder");
	case EExploreSiteKind::Abyss:  return TEXT("Abyss");
	case EExploreSiteKind::Vision: return TEXT("Vision");
	case EExploreSiteKind::Intel:  return TEXT("Intel");
	case EExploreSiteKind::Search: return TEXT("Search");
	default:                       return TEXT("?");
	}
}

const TCHAR* GetExploreSiteKindName(EExploreSiteKind Kind)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreSiteKind.")) + GetExploreSiteKindId(Kind)));
}

const TCHAR* GetExploreResultId(EExploreResult Result)
{
	switch (Result)
	{
	case EExploreResult::Ok:               return TEXT("Ok");
	case EExploreResult::NoPerson:         return TEXT("NoPerson");
	case EExploreResult::NotAMap:          return TEXT("NotAMap");
	case EExploreResult::NotYourMap:       return TEXT("NotYourMap");
	case EExploreResult::NotOnSite:        return TEXT("NotOnSite");
	case EExploreResult::AlreadyExploring: return TEXT("AlreadyExploring");
	default:                               return TEXT("?");
	}
}

const TCHAR* GetExploreResultName(EExploreResult Result)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreResult.")) + GetExploreResultId(Result)));
}

const TCHAR* GetExploreSiteResultId(EExploreSiteResult Result)
{
	switch (Result)
	{
	case EExploreSiteResult::Ok:                  return TEXT("Ok");
	case EExploreSiteResult::NoSite:              return TEXT("NoSite");
	case EExploreSiteResult::Unknown:             return TEXT("Unknown");
	case EExploreSiteResult::Done:                return TEXT("Done");
	case EExploreSiteResult::Busy:                return TEXT("Busy");
	case EExploreSiteResult::NoPeople:            return TEXT("NoPeople");
	case EExploreSiteResult::InvalidPerson:       return TEXT("InvalidPerson");
	case EExploreSiteResult::NotSameCivilization: return TEXT("NotSameCivilization");
	case EExploreSiteResult::Unreachable:         return TEXT("Unreachable");
	default:                                      return TEXT("?");
	}
}

const TCHAR* GetExploreSiteResultName(EExploreSiteResult Result)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreSiteResult.")) + GetExploreSiteResultId(Result)));
}

namespace
{
	const FName ExploreErrandKind(TEXT("Explore"));
	const FName WithdrawChoice(TEXT("Withdraw"));

	const FFallenLeafParams& LeafParams() { return XWParams::Get<FFallenLeafParams>(); }

	// --- 落叶之地的种类表 -------------------------------------------------------

	/** `FallenLeafKinds.csv` 一行再加上投放条件（地形 / 地貌 / 起伏：写了才限） */
	struct FLeafKindRow
	{
		FFallenLeafKindDef Def;
		TArray<ETerrainType> Terrains;
		TArray<EFeatureType> Features;
		TArray<EElevationType> Elevations;
	};

	TArray<FLeafKindRow>& LeafRows() { static TArray<FLeafKindRow> T; return T; }
	bool& LeafLoaded() { static bool b = false; return b; }

	void LoadLeafKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("Attributes"),
			TEXT("TierShift"), TEXT("FailDivinity"), TEXT("LostChance"), TEXT("HurtChance"), TEXT("Water") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("FallenLeafKinds.csv"), Required, T, OutErrors);
		TArray<FLeafKindRow> Out;
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FLeafKindRow R;
			R.Def.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (R.Def.Id.IsNone() || Ids.Contains(R.Def.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *R.Def.Id.ToString())); }
			R.Def.DisplayName = XWData::Text(TEXT("FallenLeafKinds"), R.Def.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Terrains"), &GetTerrainId, R.Terrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Features"), &GetFeatureId, R.Features, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Elevations"), &GetElevationId, R.Elevations, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Attributes"), &GetAttributeId, R.Def.Attributes, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("TierShift")), R.Def.TierShift, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("FailDivinity")), R.Def.FailDivinity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("LostChance")), R.Def.LostChance, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("HurtChance")), R.Def.HurtChance, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Water")), R.Def.bWater, OutErrors);
			if (R.Def.Attributes.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Attributes")) + TEXT(" needs at least one attribute")); }
			if (OutErrors.Num() == Before) { Ids.Add(R.Def.Id); Out.Add(MoveTemp(R)); }
		}
		LeafRows() = MoveTemp(Out);
		LeafLoaded() = true;
	}

	/** 敕令「差遣·探索」的关卡：Tile 上是本国发现了的探索点、没人在探、没探完，队伍合规（敕令那边不回头调探索） */
	bool GateExploreEdict(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		if (C.Verb != ECommandVerb::IssueEdict || C.Id != TEXT("Explore")) { return true; }
		const FExploreSite* Site = XWExploration::FindSiteAt(World, C.Tile);
		const EExploreSiteResult R = XWExploration::CanStart(World, Site ? Site->Id : INDEX_NONE, C.Actor, C.People);
		if (R == EExploreSiteResult::Ok) { return true; }
		OutFail.bOk = false;
		OutFail.Code = GetExploreSiteResultId(R);
		OutFail.Text = GetExploreSiteResultName(R);
		return false;
	}
	FXWCommandGateRegistrar GExploreEdictGate(&GateExploreEdict, nullptr);

	bool GuardianStays(const FXWWorld& World, FPersonHandle Monster) { return XWExploration::IsGuardian(World, Monster); }
	FXWMonsterStationaryRegistrar GGuardianStays(&GuardianStays);   // 守卫不走动、只打射程内（怪物不回头调探索）

	FXWDataTableRegistrar GLeafKindTable(TEXT("FallenLeafKinds"), [](TArray<FString>& OutErrors) { LoadLeafKinds(OutErrors); });
	FXWTextRefreshRegistrar GLeafKindText([]()
	{
		for (FLeafKindRow& R : LeafRows()) { R.Def.DisplayName = XWData::Text(TEXT("FallenLeafKinds"), R.Def.Id.ToString(), TEXT("Name")); }
	});

	const TArray<FLeafKindRow>& Leaves()
	{
		if (!LeafLoaded()) { TArray<FString> Errors; LoadLeafKinds(Errors); XWData::LogErrors(TEXT("FallenLeafKinds"), Errors); }
		return LeafRows();
	}

	// --- 小工具 -----------------------------------------------------------------

	FExploreSite* FindSiteMutable(FXWWorld& World, int32 Id)
	{
		return World.Exploration.Sites.FindByPredicate([Id](const FExploreSite& S) { return S.Id == Id; });
	}

	/** 掷骰：场景固定了就用 `DebugExploreRoll`（0 ~ 1 映射到骰面） */
	int32 RollDie(FXWWorld& World)
	{
		const int32 Sides = FMath::Max(2, XWExploration::GetParams().DieSides);
		if (World.DebugExploreRoll >= 0.0f) { return FMath::Clamp(1 + FMath::FloorToInt(World.DebugExploreRoll * Sides), 1, Sides); }
		return World.GetRandom(EXWRandom::Exploration).RandRange(1, Sides);
	}

	float RollFraction(FXWWorld& World)
	{
		return World.DebugExploreRoll >= 0.0f ? World.DebugExploreRoll : World.GetRandom(EXWRandom::Exploration).FRand();
	}

	/** 这个人的几项四维的平均 */
	float AttributeAverage(const FPerson& P, const TArray<EAttribute>& Attributes)
	{
		if (Attributes.Num() == 0) { return 0.0f; }
		float Sum = 0.0f;
		for (EAttribute A : Attributes) { Sum += P.GetEffectiveAttribute(A); }
		return Sum / Attributes.Num();
	}

	/** 首都库放不放得下一件 */
	bool HasRoom(const FXWWorld& World, FCityHandle City)
	{
		if (!City.IsSet()) { return false; }
		const FItemLocation Where = FItemLocation::InCity(City);
		const int32 Capacity = XWItems::GetCapacity(World, Where);
		return Capacity < 0 || XWItems::GetUsedSlots(World, Where) < Capacity;
	}

	/** 首都库里最少的那种安抚物（同样少按表序），跳过 Exclude 里的；种类表空时返回 NAME_None（L9c 信徒过半） */
	FName PickScarceKind(const FXWWorld& World, FCityHandle Capital, const TArray<FName>& Exclude)
	{
		TMap<FName, int32> Have;
		if (Capital.IsSet())
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, Capital, Stock);
			for (FItemHandle H : Stock) { if (const FItemInstance* It = World.Items.Find(H)) { ++Have.FindOrAdd(It->DefId); } }
		}
		FName Best;
		int32 BestCount = MAX_int32;
		for (const FAppeasementKindDef& D : XWAppeasementKinds::GetAll())
		{
			if (Exclude.Contains(D.Id)) { continue; }
			const int32 N = Have.FindRef(D.Id);
			if (N < BestCount) { Best = D.Id; BestCount = N; }
		}
		return Best;
	}

	/** 一件安抚物：凝固的理性从犹格池划走（守恒），进首都库，放不下就留在那一格；Kind 空 = 看那一格的地形 */
	FItemHandle GiveAppeasement(FXWWorld& World, FCivilizationHandle Civ, int32 Tile, EAppeasementTier Tier, FName Kind = NAME_None)
	{
		if (Kind.IsNone()) { Kind = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Tile)); }
		if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
		FItemInstance Item = XWAppeasement::MakeAtTier(Kind, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		const bool bRoom = HasRoom(World, Capital);
		return XWItems::PlaceInstance(World, MoveTemp(Item), bRoom ? FItemLocation::InCity(Capital) : FItemLocation::OnTile(Tile));
	}

	/** 起始点与现有的城（开局放探索点时还没有城，看起始点） */
	void GetSettledTiles(const FXWWorld& World, TArray<int32>& Out)
	{
		Out = World.GetGenResult().StartPositions;
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities) { if (const FCity* C = World.GetCities().Find(H)) { Out.Add(C->CenterTile); } }
	}

	int32 NearestDistance(const FXWWorld& World, int32 Tile, const TArray<int32>& Others)
	{
		int32 Best = MAX_int32;
		for (int32 O : Others) { if (O != INDEX_NONE) { Best = FMath::Min(Best, World.GetGrid().GetDistance(Tile, O)); } }
		return Best;
	}

	/** 落叶之地的难度：离最近的城（或起始点）每 `DifficultyPerTiles` 格 +1，1 ~ 4 */
	int32 LeafDifficultyAt(const FXWWorld& World, int32 Tile)
	{
		TArray<int32> Settled;
		GetSettledTiles(World, Settled);
		const int32 D = NearestDistance(World, Tile, Settled);
		return FMath::Clamp(1 + (D == MAX_int32 ? 0 : D / FMath::Max(1, LeafParams().DifficultyPerTiles)), 1, 4);
	}

	bool LeafTaken(const FXWWorld& World, int32 Tile)
	{
		return World.Exploration.Leaves.ContainsByPredicate([Tile](const FLeafSite& S) { return S.Tile == Tile; })
			|| World.Exploration.Sites.ContainsByPredicate([Tile](const FExploreSite& S) { return S.Tile == Tile; });
	}

	/** 放一处落叶之地（不出图）；返回下标 */
	int32 PlaceLeaf(FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty)
	{
		FLeafSite Site;
		Site.Tile = Tile;
		Site.Kind = Kind.IsNone() ? XWExploration::GetLeafKindAt(World, Tile) : Kind;
		Site.Difficulty = Difficulty > 0 ? FMath::Clamp(Difficulty, 1, 4) : LeafDifficultyAt(World, Tile);
		if (Site.Kind.IsNone()) { return INDEX_NONE; }
		return World.Exploration.Leaves.Add(Site);
	}

	// --- 事件 -------------------------------------------------------------------

	void NoteLeaf(FXWWorld& World, FPersonHandle Explorer, int32 Tile, int32 Got, const FString& What)
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::ExploreDone;
		E.Person = Explorer;
		E.Tile = Tile;
		E.Count = Got;
		E.OtherName = What;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 一章的结果：Count 0 没进展 · 1 线索或突破 · 2 这一处办成（剧情「TrialCleared」听 2） */
	void NoteChapter(FXWWorld& World, const FExploreSite& Site, FPersonHandle Leader, int32 Count, const FString& What)
	{
		const FPerson* P = World.GetEntities().FindPerson(Leader);
		FWorldEvent E;
		E.Kind = EWorldEventKind::TrialDone;
		E.Person = Leader;
		E.Civ = P ? P->Civilization : FCivilizationHandle();
		E.Id = Site.Landmark.IsNone() ? Site.Template : Site.Landmark;
		E.Tile = Site.Tile;
		E.Count = Count;
		E.Amount = (float)Site.Id;
		E.OtherName = What;
		XWEvents::Note(World, MoveTemp(E));
	}

	// --- 小队 -------------------------------------------------------------------

	/** 这一处的差事里还活着的人（队长在前） */
	void GetTeam(const FXWWorld& World, const FExploreSite& Site, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		if (!E) { return; }
		if (World.GetEntities().FindPerson(E->Leader)) { Out.Add(E->Leader); }
		for (FPersonHandle M : E->Members) { if (World.GetEntities().FindPerson(M)) { Out.Add(M); } }
	}

	/** 站在这一处上或挨着、还站着的队员 */
	void GetPresent(const FXWWorld& World, const FExploreSite& Site, TArray<FPersonHandle>& Out)
	{
		TArray<FPersonHandle> Team;
		GetTeam(World, Site, Team);
		Out.Reset();
		for (FPersonHandle H : Team)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsOnMap() && P->IsStanding() && XWExploration::IsAt(World, Site, P->TileIndex)) { Out.Add(H); }
		}
	}

	FPersonHandle LeaderOf(const FXWWorld& World, const FExploreSite& Site)
	{
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		return E ? E->Leader : FPersonHandle();
	}

	FCivilizationHandle CivOfRun(const FXWWorld& World, const FExploreSite& Site)
	{
		const FPerson* P = World.GetEntities().FindPerson(LeaderOf(World, Site));
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 去哪一格：能站的话就站在那一处上，不能（神迹不可通行、有人站着）就挑旁边离他最近的一格 */
	int32 ApproachTile(const FXWWorld& World, const FExploreSite& Site, FPersonHandle Who)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return INDEX_NONE; }
		if (World.CanStandAt(Who, Site.Tile)) { return Site.Tile; }
		TArray<int32> Ring;
		World.GetGrid().GetRing(Site.Tile, 1, Ring);
		int32 Best = INDEX_NONE;
		int32 BestD = MAX_int32;
		for (int32 T : Ring)   // 环序：确定
		{
			if (T == INDEX_NONE || !World.CanStandAt(Who, T)) { continue; }
			const int32 D = P->IsOnMap() ? World.GetGrid().GetDistance(P->TileIndex, T) : 0;
			if (D < BestD) { BestD = D; Best = T; }
		}
		return Best;
	}

	/** 这一章选择出现的条件，队里有人满足就算（FTL 的蓝色选项） */
	bool MeetsCondition(const FXWWorld& World, const FExploreSite& Site, const FExploreChoiceDef& C, const TArray<FPersonHandle>& Team)
	{
		if (C.Condition == EExploreCondition::None) { return true; }
		for (FPersonHandle H : Team)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			switch (C.Condition)
			{
			case EExploreCondition::Pathway:
				if (P->Rank > ESequenceRank::Mortal && World.GetPathwayOf(H) == C.ConditionValue) { return true; }
				break;
			case EExploreCondition::Faith:
			{
				const FGodHandle Main = XWStances::GetMainGod(World, H);
				const FGod* G = World.GetGods().Find(Main);
				if (C.ConditionValue == TEXT("Site") ? (Site.God.IsSet() && Main == Site.God) : (G && G->Pathway == C.ConditionValue)) { return true; }
				break;
			}
			case EExploreCondition::Gazed:
			{
				if (C.ConditionValue == TEXT("Site")) { if (Site.God.IsSet() && XWGaze::IsGazedBy(World, Site.God, H)) { return true; } break; }
				TArray<FGodHandle> Gods;
				World.GetGods().GetAllGods(Gods);
				for (FGodHandle G : Gods)
				{
					const FGod* Def = World.GetGods().Find(G);
					if ((C.ConditionValue.IsNone() || (Def && Def->Pathway == C.ConditionValue)) && XWGaze::IsGazedBy(World, G, H)) { return true; }
				}
				break;
			}
			case EExploreCondition::Rank:
			{
				ESequenceRank Want = ESequenceRank::Believer;
				XWData::FindEnumByName(C.ConditionValue.ToString(), &GetSequenceRankId, Want);
				if (P->Rank >= Want) { return true; }
				break;
			}
			case EExploreCondition::Axis:
			{
				float V = 0.0f;
				for (int32 A = 0; A < (int32)EPersonalityAxis::Num; ++A)
				{
					static const TCHAR* Axes[] = { TEXT("ExtraversionIntroversion"), TEXT("SensingIntuition"), TEXT("ThinkingFeeling"), TEXT("JudgingPerceiving") };
					if (C.ConditionValue == Axes[A]) { V = P->Personality.Get((EPersonalityAxis)A); }
				}
				for (int32 Tr = 0; Tr < (int32)EPersonalityTrait::Num; ++Tr)
				{
					if (C.ConditionValue == GetPersonalityTraitId((EPersonalityTrait)Tr)) { V = XWPersonality::GetTrait(P->Personality, (EPersonalityTrait)Tr); }
				}
				if (C.Threshold >= 0.0f ? V >= C.Threshold : V <= -C.Threshold) { return true; }
				break;
			}
			default: break;
			}
		}
		return false;
	}

	/** 性格倾向那一项的值：轴（−1 ~ 1）或性格特质 */
	float LeanValue(const FPerson& P, FName Key)
	{
		static const TCHAR* Axes[] = { TEXT("ExtraversionIntroversion"), TEXT("SensingIntuition"), TEXT("ThinkingFeeling"), TEXT("JudgingPerceiving") };
		for (int32 A = 0; A < (int32)EPersonalityAxis::Num; ++A) { if (Key == Axes[A]) { return P.Personality.Get((EPersonalityAxis)A); } }
		for (int32 Tr = 0; Tr < (int32)EPersonalityTrait::Num; ++Tr) { if (Key == GetPersonalityTraitId((EPersonalityTrait)Tr)) { return XWPersonality::GetTrait(P.Personality, (EPersonalityTrait)Tr); } }
		return 0.0f;
	}

	/** 判定的期望（骰子取平均）：骰子 + 队里那几项四维的平均 ÷ 除数 + 线索 + 选择的加减 − 难度 × 步长 */
	float CheckBase(const FXWWorld& World, const FExploreSite& Site, const FExploreChoiceDef& C, const TArray<FPersonHandle>& Present, int32 Clues)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		float Sum = 0.0f;
		int32 N = 0;
		for (FPersonHandle H : Present) { if (const FPerson* X = World.GetEntities().FindPerson(H)) { Sum += AttributeAverage(*X, C.Attributes); ++N; } }
		const float Avg = N > 0 ? Sum / N : 0.0f;
		return Avg / FMath::Max(1.0f, P.AttributeDivisor) + Clues + C.Modifier - Site.Difficulty * P.DifficultyStep;
	}

	// --- 一处的流程 -------------------------------------------------------------

	void EndRun(FXWWorld& World, FExploreSite& Site);

	/** 结羁绊（办成、撤回、到期都结）：全程同队活着回来的两两好感、信任 +；一起打过仗的再 +；有人死了在乎他的队员怨队长 */
	void SettleBonds(FXWWorld& World, const FExploreSite& Site, FPersonHandle Leader)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		TArray<FPersonHandle> Alive, Dead;
		for (FPersonHandle H : Site.Team) { (World.GetEntities().FindPerson(H) ? Alive : Dead).Add(H); }
		const FName Reason(TEXT("Explored"));
		for (int32 I = 0; I < Alive.Num(); ++I)
		{
			for (int32 J = 0; J < Alive.Num(); ++J)
			{
				if (I == J) { continue; }
				const FNetNode A = FNetNode::Of(Alive[I]), B = FNetNode::Of(Alive[J]);
				const bool bFought = Site.Fought.Contains(Alive[I]) && Site.Fought.Contains(Alive[J]);
				XWNetwork::Add(World, A, TEXT("Affection"), B, P.BondAffection + (bFought ? P.BondFought : 0.0f), Reason);
				XWNetwork::Add(World, A, TEXT("Trust"), B, P.BondTrust, Reason);
			}
		}
		if (!Leader.IsSet()) { return; }
		for (FPersonHandle Gone : Dead)
		{
			for (FPersonHandle H : Alive)
			{
				if (H == Leader || XWNetwork::Get(World, FNetNode::Of(H), TEXT("Affection"), FNetNode::Of(Gone)) < P.CareAffection) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Resentment"), FNetNode::Of(Leader), P.DeathResentment, TEXT("ExploreDeath"));
			}
		}
	}

	/** 这一处的种类给的固定收获（神迹的术式、异象之地的神性与注视、海渊与情报的线索） */
	void GiveSiteRewards(FXWWorld& World, FExploreSite& Site, const FErrand& E, FCivilizationHandle Civ, TArray<FString>& OutText)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		FCivilization* C = World.GetEntities().FindCivilization(Civ);
		switch (Site.Kind)
		{
		case EExploreSiteKind::Wonder:   // 建图时分给这座神迹的 A 级构筑术式：图纸给本国，要研究才解开（用户 2026-10-26 定；S 级第一版不开）
			for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
			{
				if (Inst.DefId != Site.Landmark || !C) { continue; }
				for (FName Skill : Inst.RewardSkills)
				{
					const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
					if (!Def) { continue; }
					XWSkillResearch::AddBlueprint(*C, Skill);
					XWErrands::AddReward(World, E.Id, Skill);
					OutText.Add(XWText::Fmt(TEXT("Explore.Reward.Skill"), TEXT("Skill"), FText::FromString(Def->Name)));
				}
				break;
			}
			{
				FChronicleEntry Entry;   // 编年史：神迹探完（原「神迹通关」）
				Entry.Kind = EChronicleKind::LandmarkCleared;
				Entry.Civ = Civ;
				Entry.Id = Site.Landmark;
				Entry.Tile = Site.Tile;
				if (const FLandmarkDef* L = XWLandmarks::Find(Site.Landmark)) { Entry.OtherName = L->DisplayName; }
				XWChronicle::Note(World, MoveTemp(Entry));
			}
			break;
		case EExploreSiteKind::Vision:   // 神性进国库；队员被在这里低语的神注视
		{
			const float Divinity = P.VisionDivinityPerDifficulty * Site.Difficulty;
			XWHoldings::Earn(World, FHolder::Treasury(Civ), EYieldType::Divinity, Divinity, TEXT("Explored"));
			OutText.Add(XWText::Fmt(TEXT("Explore.Reward.Divinity"), TEXT("Amount"), XWText::Int(FMath::RoundToInt(Divinity))));
			if (Site.God.IsSet())
			{
				for (FPersonHandle H : Site.Team)
				{
					if (World.GetEntities().FindPerson(H)) { XWNetwork::Add(World, FNetNode::Of(Site.God), TEXT("Gaze"), FNetNode::Of(H), P.VisionGazePerDifficulty * Site.Difficulty, TEXT("Explored")); }
				}
			}
			break;
		}
		case EExploreSiteKind::Abyss:    // 第一版只到「海底的回声」：一条线索 + 亚当的第一句话（L8a 接）
			XWErrands::AddClue(World, E.Id, TEXT("Clue.AbyssEcho"));
			OutText.Add(XWText::Str(TEXT("Explore.Reward.AbyssEcho")));
			break;
		case EExploreSiteKind::Intel:
		case EExploreSiteKind::Search:
			XWErrands::AddClue(World, E.Id, FName(*FString::Printf(TEXT("Clue.%s.%s"), GetExploreSiteKindId(Site.Kind), *Site.Template.ToString())));
			break;
		default: break;
		}
	}

	/** 按评价从奖池（`RewardPools.csv`，标签 `Explore.<种类>`）抽：普通、中等抽 1 次，上等 2 次，完美 3 次（同神谕）；道具类的由这里发 */
	void DrawRewards(FXWWorld& World, FExploreSite& Site, const FErrand& E, FCivilizationHandle Civ, TArray<FItemHandle>& OutItems, TArray<FString>& OutText)
	{
		const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
		if (!Tpl || Tpl->RewardTag.IsNone()) { return; }
		const TArray<FName> Tags = { Tpl->RewardTag };
		const int32 Grade = (int32)E.Grade;
		int32 Draws = Grade >= (int32)EErrandGrade::Perfect ? 3 : Grade >= (int32)EErrandGrade::High ? 2 : 1;
		static const int32 GradeShift[(int32)EErrandGrade::Num] = { -1, 0, 1, 2 };
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		if (const float Pct = XWModifiers::Get(World, FModifierTarget::OfCiv(Civ), TEXT("TrialRewardPct")).Percent; Pct > 0.0f)   // 国策 · 讨魔护境：探索多抽，零头按几率（原神迹闯关的奖励加成）
		{
			const float Want = Draws * (1.0f + Pct / 100.0f);
			Draws = FMath::FloorToInt(Want) + (Stream.FRand() < Want - FMath::FloorToFloat(Want) ? 1 : 0);
		}
		FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (int32 D = 0; D < Draws; ++D)
		{
			const FRewardPoolRow* Got = XWErrands::DrawReward(World, Tags, E.Grade, [](const FRewardPoolRow&) { return true; });
			if (!Got) { return; }
			XWErrands::AddReward(World, E.Id, Got->Id);
			if (Got->Item.IsNone())   // 金币、神性、信仰：Amount × 难度进国库
			{
				const float Amount = Got->Amount * Site.Difficulty;
				XWHoldings::Earn(World, FHolder::Treasury(Civ), Got->Yield, Amount, TEXT("Explored"));
				OutText.Add(XWText::Fmt(TEXT("Explore.Reward.Yield"), TEXT("Amount"), XWText::Int(FMath::RoundToInt(Amount)), TEXT("Yield"), FText::FromString(GetYieldName(Got->Yield))));
			}
			else if (Got->Item == TEXT("Appeasement"))   // 品级行 = 难度 + 评价修正，种类看那一格
			{
				const int32 Row = FMath::Clamp(Site.Difficulty + GradeShift[Grade], 1, 4);
				const FItemHandle Item = GiveAppeasement(World, Civ, Site.Tile, XWAppeasement::RollTier(Row, Stream));
				OutItems.Add(Item);
				OutText.Add(XWItems::Describe(World, Item));
			}
			else if (Got->Item == TEXT("Blueprint") && C)   // 构筑图纸：难度 1 ~ 2 给 D 级，3 起给 C 级（本国还没有的）
			{
				TArray<const FNeutralSkillDef*> Skills;
				XWNeutralSkills::GetConverted(Site.Difficulty <= 2 ? ESkillGrade::D : ESkillGrade::C, Skills);
				Skills.RemoveAll([C](const FNeutralSkillDef* S) { return XWSkillResearch::Knows(*C, S->Id) || XWSkillResearch::HasBlueprint(*C, S->Id); });
				if (Skills.Num() == 0) { continue; }
				const FNeutralSkillDef* S = Skills[Stream.RandRange(0, Skills.Num() - 1)];
				XWSkillResearch::AddBlueprint(*C, S->Id);
				OutText.Add(XWText::Fmt(TEXT("Explore.Reward.Blueprint"), TEXT("Name"), FText::FromString(S->Name)));
			}
			else if (Got->Item == TEXT("LeafMap"))   // 一卷秘藏神启：首都附近的落叶之地
			{
				const FItemHandle Map = XWExploration::CreateMap(World, World.GetCities().GetCapitalOf(Civ));
				if (Map.IsSet()) { OutItems.Add(Map); OutText.Add(XWItems::Describe(World, Map)); }
			}
			else if (Got->Item == TEXT("Clue"))   // 一条线索（差事记下，L8a 读）
			{
				XWErrands::AddClue(World, E.Id, Got->Id);
			}
		}
	}

	/** 最后一章突破：差事办成（评价照骨架）、按评价抽奖、私吞、结羁绊 */
	void Complete(FXWWorld& World, FExploreSite& Site)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		const int32 ErrandId = Site.Errand;
		const FPersonHandle Leader = LeaderOf(World, Site);
		const FCivilizationHandle Civ = CivOfRun(World, Site);
		XWErrands::Finish(World, ErrandId, true);
		const FErrand* E = XWErrands::Find(World, ErrandId);
		Site.bDone = true;
		Site.DoneBy = Civ;
		TArray<FString> Text;
		TArray<FItemHandle> Items;
		if (E && Civ.IsSet())
		{
			GiveSiteRewards(World, Site, *E, Civ, Text);
			DrawRewards(World, Site, *E, Civ, Items, Text);
		}
		// 私吞（L4 截留与贪）：队长按贪率把抽到的一件道具留给自己（个人持有），禀报里不写
		const FPerson* L = World.GetEntities().FindPerson(Leader);
		if (L && Items.Num() > 0 && !L->bProtagonist)
		{
			const float Rate = FMath::Clamp(XWErrands::GetSkimRate(World, Leader) * P.EmbezzleScale, 0.0f, 1.0f);
			if (Rate > 0.0f && World.GetRandom(EXWRandom::Exploration).FRand() < Rate)
			{
				const FItemHandle Kept = Items[0];
				if (XWItems::MoveTo(World, Kept, FItemLocation::HeldBy(Leader)))
				{
					UE_LOG(LogTemp, Log, TEXT("[XW] %s kept %s from the exploration for himself (graft rate %.2f)"), *L->Name, *XWItems::Describe(World, Kept), Rate);
				}
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] Exploration site %d (%s) done by %s, grade %s: %s"),
			Site.Id, *Site.Template.ToString(), L ? *L->Name : TEXT("?"), E ? GetErrandGradeId(E->Grade) : TEXT("?"), *FString::Join(Text, TEXT(" ")));
		NoteChapter(World, Site, Leader, 2, FString::Join(Text, TEXT(" ")));
		SettleBonds(World, Site, Leader);
		EndRun(World, Site);
	}

	/** 突破这一章：进度 +1、线索清零；最后一章就办成 */
	void Breakthrough(FXWWorld& World, FExploreSite& Site)
	{
		const FCivilizationHandle Civ = CivOfRun(World, Site);
		FExploreProgress& Prog = Site.Progress.FindOrAdd(Civ);
		++Prog.Chapter;
		Prog.Clues = 0;
		Site.bChapterRead = false;
		Site.ChapterTurns = 0;
		Site.FightSince = INDEX_NONE;
		if (Prog.Chapter >= XWExploration::GetChapterCount(Site)) { Complete(World, Site); return; }
		XWErrands::AddProgress(World, Site.Errand, 99.0f / FMath::Max(1, XWExploration::GetChapterCount(Site)));   // 差事的进度跟着章走（到不了 100：最后一章由办成结算），奏章的「差事禀报」照阶段报
		NoteChapter(World, Site, LeaderOf(World, Site), 1, FString());
	}

	/** 刷守卫：在这一处旁边，档 = 难度，只数 ⌈难度 ÷ 2⌉ */
	void SpawnGuardians(FXWWorld& World, FExploreSite& Site)
	{
		Site.Guardians.RemoveAll([&World](FPersonHandle H) { const FPerson* G = World.GetEntities().FindPerson(H); return !G || !G->IsStanding(); });
		if (Site.Guardians.Num() > 0) { return; }   // 上次打输了：守卫还在，接着打
		const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
		TArray<FName> Pool;
		if (Tpl)
		{
			for (FName G : Tpl->Guardians) { if (const FMonsterDef* D = XWMonsters::Find(G); D && D->Tier == Site.Difficulty) { Pool.Add(G); } }
			if (Pool.Num() == 0) { Pool = Tpl->Guardians; }
		}
		if (Pool.Num() == 0)
		{
			for (const FMonsterDef& D : XWMonsters::GetAll()) { if (D.Habitat == EMonsterHabitat::Guardian && D.Tier == Site.Difficulty) { Pool.Add(D.Id); } }
		}
		if (Pool.Num() == 0) { return; }
		const int32 Count = FMath::Max(1, (Site.Difficulty + 1) / 2);
		TArray<int32> Ring;
		World.GetGrid().GetRing(Site.Tile, 1, Ring);
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		for (int32 T : Ring)
		{
			if (Site.Guardians.Num() >= Count) { break; }
			if (T == INDEX_NONE || World.GetMap().GetTile(T).IsWater() != World.GetMap().GetTile(Site.Tile).IsWater()) { continue; }
			const FPersonHandle G = XWMonsters::Spawn(World, Pool[Stream.RandRange(0, Pool.Num() - 1)], T);
			if (G.IsSet()) { Site.Guardians.Add(G); }
		}
	}

	/** 按这一项结算这一章 */
	void Resolve(FXWWorld& World, FExploreSite& Site, FName ChoiceId)
	{
		Site.bAwaitPlayer = false;
		Site.Memorial = INDEX_NONE;
		Site.WaitSince = INDEX_NONE;
		const FExploreChoiceDef* C = XWExploreContent::FindChoice(ChoiceId);
		if (!C) { return; }
		const FExplorationParams& P = XWExploration::GetParams();
		TArray<FPersonHandle> Present;
		GetPresent(World, Site, Present);
		const FPersonHandle Leader = LeaderOf(World, Site);
		const FCivilizationHandle Civ = CivOfRun(World, Site);

		if (C->bCombat)   // 打：刷守卫，打赢算突破（每回合看）
		{
			SpawnGuardians(World, Site);
			if (Site.Guardians.Num() == 0) { Breakthrough(World, Site); return; }   // 刷不出守卫（四周站不下）：当作没人拦
			Site.FightSince = World.GetCurrentTurn();
			for (FPersonHandle H : Present) { Site.Fought.AddUnique(H); }
			UE_LOG(LogTemp, Log, TEXT("[XW] Exploration site %d: %d guardians appeared (choice %s)"), Site.Id, Site.Guardians.Num(), *ChoiceId.ToString());
			return;
		}

		FExploreProgress& Prog = Site.Progress.FindOrAdd(Civ);
		int32 Die = RollDie(World);
		if (XWErrands::ConsumeNudge(World, Site.Errand)) { Die += XWParams::Get<FErrandParams>().NudgeDie; }   // 拨动命运：这一掷往好的一边推一档（L5f）
		const float Value = Die + CheckBase(World, Site, *C, Present, Prog.Clues);
		UE_LOG(LogTemp, Log, TEXT("[XW] Exploration site %d chapter %d choice %s: die %d, total %.1f (clues %d, difficulty %d)"),
			Site.Id, Prog.Chapter + 1, *ChoiceId.ToString(), Die, Value, Prog.Clues, Site.Difficulty);
		if (Value >= P.BreakLine) { Breakthrough(World, Site); return; }
		if (Value >= P.ClueLine)
		{
			++Prog.Clues;
			Site.ChapterTurns = 0;
			NoteChapter(World, Site, Leader, 1, FString());
			return;
		}
		// 没进展：掷得低出坏事——每人掉神性进伤兵池（最少留 1，不倒下）；异象之地更容易出事
		Site.ChapterTurns = 0;
		const int32 BadMax = P.BadDieMax + (Site.Kind == EExploreSiteKind::Vision ? 2 : 0);
		if (Die <= BadMax)
		{
			for (FPersonHandle H : Present)
			{
				FPerson* X = World.GetEntities().FindPerson(H);
				if (!X) { continue; }
				const float Lost = FMath::Min(P.BadDivinityPerDifficulty * Site.Difficulty, FMath::Max(0.0f, X->GetHeldDivinity() - 1.0f));
				X->BoundReason -= Lost;
				X->WoundedTroops += Lost;
			}
			UE_LOG(LogTemp, Log, TEXT("[XW] Exploration site %d: bad luck, the team got hurt"), Site.Id);
		}
		NoteChapter(World, Site, Leader, 0, FString());
	}

	/** 读到这一章：可怕的章给全队加恐惧（心气跟着降）；心气到底的判一次，逃离的自己回首都（L7b） */
	void ReadChapter(FXWWorld& World, FExploreSite& Site)
	{
		Site.bChapterRead = true;
		Site.ChapterTurns = 0;
		const FExploreProgress Prog = XWExploration::GetProgress(Site, CivOfRun(World, Site));
		const FExploreChapterDef* Ch = XWExploreContent::FindChapter(Site.Template, Prog.Chapter + 1);
		if (!Ch || Ch->Dread <= 0) { return; }
		TArray<FPersonHandle> Present;
		GetPresent(World, Site, Present);
		for (FPersonHandle H : Present)
		{
			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), Ch->Dread * XWExploration::GetParams().DreadTerror, TEXT("ExploreDread"));
			if (XWMorale::CheckBottom(World, H, /*bInBattle*/ false) != EMoraleBreak::Flee) { continue; }   // 心气到底（L7b）：逃离的人这一章不算他，自己回首都
			const FCity* Home = World.GetCities().Find(World.GetCities().GetCapitalOf(CivOfRun(World, Site)));
			if (Home) { XWMoveOrders::GoTo(World, H, Home->CenterTile); }
		}
	}

	/** 到了挑选择的时候：主角在队里等玩家选；关键处递请示；否则队长挑 */
	void Decide(FXWWorld& World, FExploreSite& Site)
	{
		const FName Pick = XWExploration::PickByLeader(World, Site);
		if (Pick.IsNone()) { return; }
		Site.Suggested = Pick;
		const FCivilizationHandle Civ = CivOfRun(World, Site);
		const bool bPlayer = World.IsPlayerControlled(Civ);
		TArray<FPersonHandle> Team;
		GetTeam(World, Site, Team);
		const FPersonHandle Hero = World.GetProtagonist();
		if (bPlayer && Hero.IsSet() && (Team.Contains(Hero) || XWYogAbilities::IsPresentAt(World, Site.Tile)))   // 主角在队里，或亲临那一片（L5f）：玩家亲自选
		{
			Site.bAwaitPlayer = true;
			Site.WaitSince = World.GetCurrentTurn();
			return;
		}
		const FExploreProgress Prog = XWExploration::GetProgress(Site, Civ);
		const FExploreChapterDef* Ch = XWExploreContent::FindChapter(Site.Template, Prog.Chapter + 1);
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		if (bPlayer && Ch && Ch->bKey && E && E->Issuer == FNetNode::Of(World.GetRulerOf(Civ)))   // 关键处：队长递请示（奏章听这个事件）
		{
			TArray<FExploreChoiceView> Views;
			XWExploration::GetChoices(World, Site, Views);
			FName Other;
			for (const FExploreChoiceView& V : Views) { if (V.Id != Pick) { Other = V.Id; break; } }
			Site.WaitSince = World.GetCurrentTurn();
			Site.Memorial = 0;
			FWorldEvent Ev;
			Ev.Kind = EWorldEventKind::ExploreAsk;
			Ev.Person = E->Leader;
			Ev.Civ = Civ;
			Ev.Id = Pick;
			Ev.Count = Site.Id;
			Ev.Tile = Site.Tile;
			Ev.SubjectName = XWExploration::Describe(World, Site);
			Ev.OtherName = Other.ToString();
			XWEvents::Note(World, MoveTemp(Ev));
			return;
		}
		Resolve(World, Site, Pick);
	}

	/** 打的章：守卫都倒了 = 突破；队里没人站着在场、或打满回合 = 输（这一章没进展，守卫留着） */
	void TickFight(FXWWorld& World, FExploreSite& Site)
	{
		Site.Guardians.RemoveAll([&World](FPersonHandle H) { const FPerson* G = World.GetEntities().FindPerson(H); return !G || !G->IsStanding(); });
		if (Site.Guardians.Num() == 0) { Breakthrough(World, Site); return; }
		TArray<FPersonHandle> Present;
		GetPresent(World, Site, Present);
		for (FPersonHandle H : Present) { Site.Fought.AddUnique(H); }
		if (Present.Num() == 0 || World.GetCurrentTurn() - Site.FightSince >= XWExploration::GetParams().FightTurnsMax)
		{
			Site.FightSince = INDEX_NONE;
			Site.ChapterTurns = 0;
			UE_LOG(LogTemp, Log, TEXT("[XW] Exploration site %d: the team lost the fight"), Site.Id);
			NoteChapter(World, Site, LeaderOf(World, Site), 0, FString());
		}
	}

	void EndRun(FXWWorld& World, FExploreSite& Site)
	{
		Site.Errand = INDEX_NONE;
		Site.ChapterTurns = 0;
		Site.bChapterRead = false;
		Site.Memorial = INDEX_NONE;
		Site.bAwaitPlayer = false;
		Site.WaitSince = INDEX_NONE;
		Site.Suggested = NAME_None;
		Site.FightSince = INDEX_NONE;
		Site.Fought.Reset();
		Site.Team.Reset();
	}

	/** 一队这一回合：差事结束了就收尾；人没到就接着走；到了按章推进 */
	void TickRun(FXWWorld& World, FExploreSite& Site)
	{
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		if (!E || E->Status != EErrandStatus::Active)   // 到期、放弃、全队没了：进度留着，羁绊照结
		{
			SettleBonds(World, Site, E ? E->Leader : FPersonHandle());
			EndRun(World, Site);
			return;
		}
		TArray<FPersonHandle> Team;
		GetTeam(World, Site, Team);
		const FPerson* Leader = World.GetEntities().FindPerson(E->Leader);
		if (!Leader) { return; }
		if (!Leader->IsOnMap() || !XWExploration::IsAt(World, Site, Leader->TileIndex))   // 还在路上：没有目的地的人重新朝那里走
		{
			for (FPersonHandle H : Team)
			{
				if (World.GetCities().GetCityOf(H).IsSet() && World.LeaveCity(H) != ECityPassResult::Ok) { continue; }   // 还在城里：出城
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !P->IsStanding() || P->MoveGoal != INDEX_NONE || XWExploration::IsAt(World, Site, P->TileIndex)) { continue; }
				const int32 Goal = ApproachTile(World, Site, H);
				if (Goal != INDEX_NONE) { XWMoveOrders::GoTo(World, H, Goal); }
			}
			return;
		}
		if (Site.FightSince != INDEX_NONE) { TickFight(World, Site); return; }
		if (Site.bAwaitPlayer || Site.Memorial != INDEX_NONE)   // 等玩家、等朱批：过了期限照队长的
		{
			if (World.GetCurrentTurn() - Site.WaitSince >= XWExploration::GetParams().KeyWaitTurns) { Resolve(World, Site, Site.Suggested); }
			return;
		}
		if (!Site.bChapterRead) { ReadChapter(World, Site); }
		if (++Site.ChapterTurns < FMath::Max(1, XWExploration::GetParams().ChapterTurns)) { return; }
		Decide(World, Site);
	}

	// --- 开局放探索点、发现 -----------------------------------------------------

	void Seed(FXWWorld& World)
	{
		FWorldExploration& X = World.Exploration;
		X.bSeeded = true;
		const FExplorationParams& P = XWExploration::GetParams();
		const FWorldMap& Map = World.GetMap();
		const FHexGrid& Grid = World.GetGrid();
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		const float Scale = XWWorldMap::GetMapScale(World);
		TArray<int32> Settled;
		GetSettledTiles(World, Settled);

		// 神迹：建图时放的每一座
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
			if (!Def || Inst.Tiles.Num() == 0) { continue; }
			const FExploreTemplateDef* Tpl = XWExploreContent::PickTemplate(EExploreSiteKind::Wonder, Inst.DefId, FName(GetLandmarkClassId(Def->Class)), 0);
			if (!Tpl) { continue; }
			const int32 Id = XWExploration::AddSite(World, EExploreSiteKind::Wonder, Inst.Tiles[0], Tpl->Id);
			if (FExploreSite* S = FindSiteMutable(World, Id)) { S->Landmark = Inst.DefId; }
		}

		// 海渊：离各起始点最远的大洋格
		{
			int32 Best = INDEX_NONE, BestD = -1;
			for (int32 T = 0; T < Map.GetTileCount(); ++T)
			{
				if (Map.GetTile(T).Terrain != ETerrainType::Ocean) { continue; }
				const int32 D = NearestDistance(World, T, Settled);
				if (D != MAX_int32 && D > BestD) { BestD = D; Best = T; }
			}
			if (Best != INDEX_NONE) { XWExploration::AddSite(World, EExploreSiteKind::Abyss, Best); }
		}

		// 异象之地：离起始点、城都远的陆地；每处配一位在这里低语的神
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		TArray<int32> Land;
		for (int32 T = 0; T < Map.GetTileCount(); ++T)
		{
			const FTile& Tile = Map.GetTile(T);
			if (Tile.IsWater() || Tile.Elevation == EElevationType::Mountains || Tile.Landmark.IsValid()) { continue; }
			if (NearestDistance(World, T, Settled) < P.VisionMinDistance) { continue; }
			Land.Add(T);
		}
		const int32 VisionCount = FMath::Max(1, FMath::RoundToInt(P.VisionPerScale * Scale));
		TArray<int32> Placed;
		for (int32 N = 0; N < VisionCount && Land.Num() > 0; ++N)
		{
			for (int32 Try = 0; Try < 20 && Land.Num() > 0; ++Try)
			{
				const int32 T = Land[Stream.RandRange(0, Land.Num() - 1)];
				Land.Remove(T);
				if (NearestDistance(World, T, Placed) < P.VisionMinDistance) { continue; }
				const FExploreTemplateDef* Tpl = XWExploreContent::PickTemplate(EExploreSiteKind::Vision, NAME_None, NAME_None, N);
				const int32 Id = XWExploration::AddSite(World, EExploreSiteKind::Vision, T, Tpl ? Tpl->Id : FName());
				if (FExploreSite* S = FindSiteMutable(World, Id); S && Gods.Num() > 0) { S->God = Gods[Stream.RandRange(0, Gods.Num() - 1)]; }
				Placed.Add(T);
				break;
			}
		}

		// 落叶之地：对得上一种的格，离起始点 3 格外，彼此隔开
		TArray<int32> LeafTiles;
		for (int32 T = 0; T < Map.GetTileCount(); ++T)
		{
			if (XWExploration::GetLeafKindAt(World, T).IsNone() || Map.GetTile(T).Landmark.IsValid()) { continue; }
			if (NearestDistance(World, T, Settled) < 3) { continue; }
			LeafTiles.Add(T);
		}
		const int32 LeafCount = FMath::Max(1, FMath::RoundToInt(P.LeafPerScale * Scale));
		TArray<int32> Leaves;
		for (int32 N = 0; N < LeafCount && LeafTiles.Num() > 0; ++N)
		{
			for (int32 Try = 0; Try < 20 && LeafTiles.Num() > 0; ++Try)
			{
				const int32 T = LeafTiles[Stream.RandRange(0, LeafTiles.Num() - 1)];
				LeafTiles.Remove(T);
				if (NearestDistance(World, T, Leaves) < P.LeafMinSpacing || LeafTaken(World, T)) { continue; }
				PlaceLeaf(World, T, NAME_None, 0);
				Leaves.Add(T);
				break;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] Exploration seeded: %d sites, %d fallen leaf places (map scale %.2f)"), X.Sites.Num(), X.Leaves.Num(), Scale);
		(void)Grid;
	}

	/** 本国的人走到 2 格内自己看见（神迹、海渊、异象之地）；星「藏宝之梦」揭开离首都最近的两处 */
	void TickDiscovery(FXWWorld& World)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle CivH : Civs)   // 注册表序：确定
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
			if (!Civ) { continue; }
			for (FPersonHandle H : Civ->People)
			{
				const FPerson* Who = World.GetEntities().FindPerson(H);
				if (!Who || !Who->IsOnMap()) { continue; }
				for (const FExploreSite& S : World.Exploration.Sites)
				{
					if (S.Kind == EExploreSiteKind::Intel || S.Kind == EExploreSiteKind::Search || XWExploration::IsKnownBy(S, CivH)) { continue; }
					if (World.GetGrid().GetDistance(Who->TileIndex, S.Tile) <= P.SeeRadius) { XWExploration::Reveal(World, S.Id, CivH); }
				}
			}
			if (Civ->Progress.HasResearched(TEXT("Star.TreasureDream")) && !World.Exploration.Dreamed.Contains(CivH))
			{
				World.Exploration.Dreamed.Add(CivH);
				const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
				const FCity* City = World.GetCities().Find(Capital);
				if (!City) { continue; }
				TArray<TPair<int32, int32>> Near;   // 距离, 探索点 Id
				for (const FExploreSite& S : World.Exploration.Sites)
				{
					if (S.bDone || XWExploration::IsKnownBy(S, CivH) || S.Kind == EExploreSiteKind::Intel || S.Kind == EExploreSiteKind::Search) { continue; }
					Near.Add({ World.GetGrid().GetDistance(City->CenterTile, S.Tile), S.Id });
				}
				Near.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
				for (int32 I = 0; I < FMath::Min(P.DreamReveal, Near.Num()); ++I) { XWExploration::Reveal(World, Near[I].Value, CivH); }
			}
		}
	}

	// --- 落叶之地：探查（原挖宝） -----------------------------------------------

	/** 探查满了：判定、开安抚物、图用掉，这一处没了，几年后在附近再落一处 */
	void ResolveLeaf(FXWWorld& World, int32 Index)
	{
		const FLeafSite Site = World.Exploration.Leaves[Index];
		FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
		const FFallenLeafKindDef* Kind = XWExploration::FindLeafKind(Site.Kind);
		if (!Person || !Kind) { return; }
		const FFallenLeafParams& LP = LeafParams();
		const float Attr = AttributeAverage(*Person, Kind->Attributes);
		const float Chance = XWExploration::GetCheckChance(Attr - LP.ThresholdPerDifficulty * (Site.Difficulty - 1));
		const bool bGot = RollFraction(World) < Chance;
		FString Detail = XWText::Fmt(TEXT("Explore.Leaf.Check"), TEXT("Kind"), FText::FromString(Kind->DisplayName), TEXT("Value"), XWText::Num(Attr, 1),
			TEXT("Percent"), XWText::Num(Chance * 100.0f), TEXT("Result"), XWText::Get(bGot ? TEXT("Explore.Leaf.Passed") : TEXT("Explore.Leaf.Failed")));

		auto Finish = [&World, &Site, Index]()
		{
			XWItems::Destroy(World, Site.Map);
			World.Exploration.Leaves.RemoveAt(Index);
			FLeafRegrow R;
			R.Tile = Site.Tile;
			R.Difficulty = Site.Difficulty;
			R.Turn = World.GetCurrentTurn() + XWExploration::GetParams().LeafRegrowYears * FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
			World.Exploration.Regrow.Add(R);
		};

		if (!bGot)
		{
			// 没过：什么都没拿到；有的类型还要掉神性（冰隙、崖巢；沼泽按几率掉 难度 × 坏事那份）
			if (Kind->FailDivinity > 0.0f)
			{
				const float Lost = FMath::Min(Kind->FailDivinity, FMath::Max(0.0f, Person->GetHeldDivinity()));
				Person->BoundReason = FMath::Max(0.0f, Person->BoundReason - Lost);
				Person->WoundedTroops += Lost;
				if (Person->GetHeldDivinity() <= 0.0f) { Person->bIncapacitated = true; }
				Detail += XWText::Fmt(TEXT("Explore.Leaf.Lost"), TEXT("Amount"), XWText::Num(Lost));
			}
			if (Kind->HurtChance > 0.0f && World.GetRandom(EXWRandom::Exploration).FRandRange(0.0f, 100.0f) < Kind->HurtChance)   // 沼泽：原来染瘟疫，2026-11-08 改成探索的坏事（D4-4）
			{
				const float Lost = FMath::Min(XWExploration::GetParams().BadDivinityPerDifficulty * Site.Difficulty, FMath::Max(0.0f, Person->GetHeldDivinity() - 1.0f));
				Person->BoundReason -= Lost;
				Person->WoundedTroops += Lost;
				Detail += XWText::Fmt(TEXT("Explore.Leaf.Lost"), TEXT("Amount"), XWText::Num(Lost));
			}
			UE_LOG(LogTemp, Log, TEXT("[XW] %s searched a fallen leaf place (%s): found nothing. %s"), *Person->Name, *Site.Kind.ToString(), *Detail);
			NoteLeaf(World, Site.Explorer, Site.Tile, 0, FString());
			Finish();
			return;
		}

		// 开几件（L9c 信徒过半）：第一件看那一格的地形，第二件起换一种（首都库里最少的那种），各掷各的品级；星「观星者」多开几件（FallenLeafPieces，L9c 增强挂星）
		const int32 Pieces = FMath::Max(1, LP.AppeasementsPerSite + FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCiv(Person->Civilization), TEXT("FallenLeafPieces")).Flat));
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Person->Civilization);
		TArray<FName> Kinds;
		TArray<FString> Found;
		for (int32 I = 0; I < Pieces; ++I)
		{
			FName Piece;
			if (I > 0) { Piece = PickScarceKind(World, Capital, Kinds); }
			if (Piece.IsNone()) { Piece = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Site.Tile)); }
			if (Piece.IsNone()) { Piece = FName(TEXT("Appeasement.Generic")); }
			Kinds.Add(Piece);
			const EAppeasementTier Tier = XWExploration::PickLeafTier(World, Site.Tile, Site.Kind, Site.Difficulty, RollFraction(World));
			Found.Add(XWItems::Describe(World, GiveAppeasement(World, Person->Civilization, Site.Tile, Tier, Piece)));
		}
		const FString What = FString::Join(Found, TEXT(", "));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s searched a fallen leaf place (%s): found %s. %s"), *Person->Name, *Site.Kind.ToString(), *What, *Detail);
		NoteLeaf(World, Site.Explorer, Site.Tile, Found.Num(), What);
		Finish();
	}

	void TickLeaves(FXWWorld& World)
	{
		// ⚠️ 按生成顺序 —— 确定性。结算会删掉当前这一处，所以删了就不前进
		for (int32 Index = 0; Index < World.Exploration.Leaves.Num(); )
		{
			FLeafSite& Site = World.Exploration.Leaves[Index];
			if (Site.Map.IsSet() && !World.Items.Find(Site.Map)) { Site.Map = FItemHandle(); Site.Explorer = FPersonHandle(); Site.ExploreTurns = 0; }   // 图没了（城被毁、道具被销毁）：等下一卷图
			if (!Site.Explorer.IsSet()) { ++Index; continue; }
			const FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
			if (!Person || Person->IsIncapacitated() || !Person->IsOnMap() || Person->TileIndex != Site.Tile)
			{
				Site.Explorer = FPersonHandle();   // 人走开或倒下：这次探查作废
				Site.ExploreTurns = 0;
				++Index;
				continue;
			}
			if (++Site.ExploreTurns < LeafParams().ExploreTurnsNeeded + Site.ExtraTurns) { ++Index; continue; }
			ResolveLeaf(World, Index);
		}

		// 理性之树一直在落叶：探完的过几年在附近再落一处
		for (int32 I = 0; I < World.Exploration.Regrow.Num(); )
		{
			const FLeafRegrow R = World.Exploration.Regrow[I];
			if (World.GetCurrentTurn() < R.Turn) { ++I; continue; }
			World.Exploration.Regrow.RemoveAt(I);
			TArray<int32> Disk;
			World.GetGrid().GetSpiral(R.Tile, FMath::Max(0, XWExploration::GetParams().LeafRegrowRadius), Disk);
			TArray<int32> Candidates;
			for (int32 T : Disk) { if (T != INDEX_NONE && !LeafTaken(World, T) && !XWExploration::GetLeafKindAt(World, T).IsNone() && !World.GetMap().GetTile(T).Landmark.IsValid()) { Candidates.Add(T); } }
			if (Candidates.Num() == 0) { continue; }
			PlaceLeaf(World, Candidates[World.GetRandom(EXWRandom::Exploration).RandRange(0, Candidates.Num() - 1)], NAME_None, R.Difficulty);
		}
	}

	/** 城 `SearchRadius` 格内、从市中心走得到的格（广度优先，顺序确定），对得上一种落叶；能涉水就带上水格 */
	void CollectCandidates(const FXWWorld& World, FCityHandle CityHandle, bool bTaken, TArray<int32>& Out)
	{
		const FHexGrid& Grid = World.GetGrid();
		const FWorldMap& Map = World.GetMap();
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const int32 Center = City->CenterTile;
		FMovementCostParams Move = World.MovementParams;
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization))
		{
			Move.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ->Progress, World.GetTrees());
			Move.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, World.GetTrees());
		}
		TMap<int32, int32> Depth;
		TArray<int32> Queue;
		Depth.Add(Center, 0);
		Queue.Add(Center);
		TArray<int32> Neighbors;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Tile = Queue[Head];
			const int32 D = Depth[Tile];
			const FName Kind = XWExploration::GetLeafKindAt(World, Tile);
			const FFallenLeafKindDef* KindDef = XWExploration::FindLeafKind(Kind);
			if (Tile != Center && KindDef && (!KindDef->bWater || Move.bCoastalWading) && (bTaken || !LeafTaken(World, Tile))) { Out.Add(Tile); }
			if (D >= LeafParams().SearchRadius) { continue; }
			Neighbors.Reset();
			Grid.GetNeighbors(Tile, Neighbors);
			for (int32 Next : Neighbors)
			{
				if (Next == INDEX_NONE || Depth.Contains(Next)) { continue; }
				const FTile& T = Map.GetTile(Next);
				const bool bWade = T.IsWater() && XWMovement::IsWadeable(Map, Next, Move);
				if ((T.IsWater() && !bWade) || !XWMovement::IsStandable(Map, Next, Move)
					|| (!bWade && !XWMovement::CanCrossTerrace(Map, Tile, Next, Move))) { continue; }
				Depth.Add(Next, D + 1);
				Queue.Add(Next);
			}
		}
	}
}

namespace XWExploration
{
const FExplorationParams& GetParams() { return XWParams::Get<FExplorationParams>(); }

// --- 探索点 ---------------------------------------------------------------------

const FExploreSite* FindSite(const FXWWorld& World, int32 Id)
{
	return World.Exploration.Sites.FindByPredicate([Id](const FExploreSite& S) { return S.Id == Id; });
}

const FExploreSite* FindSiteAt(const FXWWorld& World, int32 Tile)
{
	for (const FExploreSite& S : World.Exploration.Sites) { if (S.Tile == Tile) { return &S; } }
	for (const FExploreSite& S : World.Exploration.Sites)   // 神迹的其余格
	{
		if (S.Kind != EExploreSiteKind::Wonder) { continue; }
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks) { if (Inst.DefId == S.Landmark && Inst.Tiles.Contains(Tile)) { return &S; } }
	}
	return nullptr;
}

const FExploreSite* FindWonderSite(const FXWWorld& World, FName Landmark)
{
	return World.Exploration.Sites.FindByPredicate([Landmark](const FExploreSite& S) { return S.Kind == EExploreSiteKind::Wonder && S.Landmark == Landmark; });
}

int32 GetChapterCount(const FExploreSite& Site) { return FMath::Max(1, XWExploreContent::GetChapterCount(Site.Template)); }

bool IsKnownBy(const FExploreSite& Site, FCivilizationHandle Civ) { return Civ.IsSet() && Site.KnownBy.Contains(Civ); }

FExploreProgress GetProgress(const FExploreSite& Site, FCivilizationHandle Civ)
{
	const FExploreProgress* P = Site.Progress.Find(Civ);
	return P ? *P : FExploreProgress();
}

bool IsAt(const FXWWorld& World, const FExploreSite& Site, int32 Tile)
{
	if (Tile == INDEX_NONE) { return false; }
	if (World.GetGrid().GetDistance(Tile, Site.Tile) <= 1) { return true; }
	if (Site.Kind != EExploreSiteKind::Wonder) { return false; }
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
	{
		if (Inst.DefId != Site.Landmark) { continue; }
		for (int32 T : Inst.Tiles) { if (World.GetGrid().GetDistance(Tile, T) <= 1) { return true; } }
	}
	return false;
}

FString Describe(const FXWWorld& World, const FExploreSite& Site)
{
	const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
	if (const FLandmarkDef* L = XWLandmarks::Find(Site.Landmark)) { return L->DisplayName; }
	return XWText::Fmt(TEXT("Explore.SiteName"), TEXT("Kind"), FText::FromString(GetExploreSiteKindName(Site.Kind)), TEXT("Template"), FText::FromString(Tpl ? Tpl->DisplayName : Site.Template.ToString()));
}

int32 AddSite(FXWWorld& World, EExploreSiteKind Kind, int32 Tile, FName Template, int32 Difficulty, FNetNode Target, FCivilizationHandle DiscoveredBy)
{
	const FExploreTemplateDef* Tpl = Template.IsNone() ? XWExploreContent::PickTemplate(Kind, NAME_None, NAME_None, World.Exploration.NextId) : XWExploreContent::FindTemplate(Template);
	if (!Tpl || !World.GetGrid().IsValidIndex(Tile)) { return INDEX_NONE; }
	FExploreSite S;
	S.Id = World.Exploration.NextId++;
	S.Kind = Kind;
	S.Template = Tpl->Id;
	S.Tile = Tile;
	S.Difficulty = Difficulty > 0 ? FMath::Clamp(Difficulty, 1, 4) : Tpl->Difficulty;
	S.Target = Target;
	const int32 Id = S.Id;
	World.Exploration.Sites.Add(MoveTemp(S));
	if (DiscoveredBy.IsSet()) { Reveal(World, Id, DiscoveredBy); }
	return Id;
}

bool Reveal(FXWWorld& World, int32 SiteId, FCivilizationHandle Civ)
{
	FExploreSite* S = FindSiteMutable(World, SiteId);
	if (!S || !Civ.IsSet() || S->KnownBy.Contains(Civ)) { return false; }
	S->KnownBy.Add(Civ);
	FWorldEvent E;
	E.Kind = EWorldEventKind::ExploreFound;
	E.Civ = Civ;
	E.Count = S->Id;
	E.Tile = S->Tile;
	E.Id = S->Landmark.IsNone() ? S->Template : S->Landmark;
	E.OtherName = Describe(World, *S);
	XWEvents::Note(World, MoveTemp(E));
	return true;
}

EExploreSiteResult CanStart(const FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members)
{
	const FExploreSite* S = FindSite(World, SiteId);
	if (!S) { return EExploreSiteResult::NoSite; }
	if (S->bDone) { return EExploreSiteResult::Done; }
	if (S->Errand != INDEX_NONE) { return EExploreSiteResult::Busy; }
	if (S->Kind == EExploreSiteKind::Abyss) { return EExploreSiteResult::Unreachable; }   // 海底：第一版靠神谕的小队与剧情（L8a），派人走不到
	if (Members.Num() + 1 > FMath::Max(1, GetParams().MaxTeam)) { return EExploreSiteResult::NoPeople; }
	const FPerson* L = World.GetEntities().FindPerson(Leader);
	auto Placed = [&World](FPersonHandle H, const FPerson& P) { return P.IsOnMap() || World.GetCities().GetCityOf(H).IsSet(); };   // 地图上或城里（L8c6-4：从城里派，探索带着出城）
	if (!L || L->IsMonster() || !Placed(Leader, *L) || !L->IsStanding() || XWErrands::IsBusy(World, Leader)) { return EExploreSiteResult::InvalidPerson; }
	if (!L->Civilization.IsSet()) { return EExploreSiteResult::NotSameCivilization; }
	if (!IsKnownBy(*S, L->Civilization)) { return EExploreSiteResult::Unknown; }
	for (FPersonHandle M : Members)
	{
		const FPerson* P = World.GetEntities().FindPerson(M);
		if (!P || P->IsMonster() || !Placed(M, *P) || !P->IsStanding() || M == Leader || XWErrands::IsBusy(World, M)) { return EExploreSiteResult::InvalidPerson; }
		if (P->Civilization != L->Civilization) { return EExploreSiteResult::NotSameCivilization; }
	}
	return EExploreSiteResult::Ok;
}

int32 Start(FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members, FNetNode Issuer)
{
	if (CanStart(World, SiteId, Leader, Members) != EExploreSiteResult::Ok) { return INDEX_NONE; }
	FExploreSite* S = FindSiteMutable(World, SiteId);
	const FPerson* L = World.GetEntities().FindPerson(Leader);
	const FExploreProgress Prog = GetProgress(*S, L->Civilization);
	FErrandOrder Order;
	Order.Kind = ExploreErrandKind;
	Order.Issuer = Issuer.IsSet() ? Issuer : FNetNode::Of(Leader);
	Order.Leader = Leader;
	Order.Members = Members;
	Order.TargetTile = S->Tile;
	Order.Target = S->Target;
	Order.Goal = S->Template;
	Order.Turns = FMath::Max(1, GetChapterCount(*S) - Prog.Chapter) * FMath::Max(1, GetParams().DeadlinePerChapter);
	const int32 ErrandId = XWErrands::Start(World, Order);
	if (ErrandId == INDEX_NONE) { return INDEX_NONE; }
	S = FindSiteMutable(World, SiteId);
	S->Errand = ErrandId;
	S->Team = { Leader };
	S->Team.Append(Members);
	S->ChapterTurns = 0;
	S->bChapterRead = false;
	for (FPersonHandle H : S->Team)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && !IsAt(World, *S, P->TileIndex)) { const int32 Goal = ApproachTile(World, *S, H); if (Goal != INDEX_NONE) { XWMoveOrders::GoTo(World, H, Goal); } }
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s leads %d people to explore %s (site %d, difficulty %d, chapter %d / %d)"),
		*L->Name, Members.Num() + 1, *Describe(World, *S), SiteId, S->Difficulty, Prog.Chapter + 1, GetChapterCount(*S));
	return ErrandId;
}

void BindErrand(FXWWorld& World, int32 ErrandId)
{
	const FErrand* E = XWErrands::Find(World, ErrandId);
	if (!E || E->Kind != ExploreErrandKind || E->Status != EErrandStatus::Active) { return; }
	if (World.Exploration.Sites.ContainsByPredicate([ErrandId](const FExploreSite& S) { return S.Errand == ErrandId; })) { return; }
	const FExploreSite* Found = FindSiteAt(World, E->TargetTile);
	FExploreSite* S = Found ? FindSiteMutable(World, Found->Id) : nullptr;
	if (!S || S->bDone || S->Errand != INDEX_NONE) { XWErrands::Finish(World, ErrandId, false); return; }
	const FPerson* L = World.GetEntities().FindPerson(E->Leader);
	const FExploreProgress Prog = GetProgress(*S, L ? L->Civilization : FCivilizationHandle());
	XWErrands::SetDeadline(World, ErrandId, E->StartTurn + FMath::Max(1, GetChapterCount(*S) - Prog.Chapter) * FMath::Max(1, GetParams().DeadlinePerChapter));
	S->Errand = ErrandId;
	S->Team = { E->Leader };
	S->Team.Append(E->Members);
	S->ChapterTurns = 0;
	S->bChapterRead = false;
}

bool Withdraw(FXWWorld& World, int32 SiteId)
{
	FExploreSite* S = FindSiteMutable(World, SiteId);
	if (!S || S->Errand == INDEX_NONE) { return false; }
	const FPersonHandle Leader = LeaderOf(World, *S);
	XWErrands::Abandon(World, S->Errand);
	SettleBonds(World, *S, Leader);
	EndRun(World, *S);
	return true;
}

float EstimateChance(const FXWWorld& World, int32 SiteId, const TArray<FPersonHandle>& Team)
{
	const FExploreSite* S = FindSite(World, SiteId);
	if (!S || Team.Num() == 0) { return 0.0f; }
	const FExplorationParams& P = GetParams();
	const FPerson* First = World.GetEntities().FindPerson(Team[0]);
	FExploreChoiceDef Any;
	Any.Attributes = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
	const float Base = CheckBase(World, *S, Any, Team, GetProgress(*S, First ? First->Civilization : FCivilizationHandle()).Clues);
	const int32 Sides = FMath::Max(2, P.DieSides);
	const float Need = P.ClueLine - Base;   // 骰子要掷到几
	return FMath::Clamp((Sides + 1 - FMath::CeilToFloat(Need)) / (float)Sides, 0.0f, 1.0f);
}

void GetChoices(const FXWWorld& World, const FExploreSite& Site, TArray<FExploreChoiceView>& Out)
{
	Out.Reset();
	const FCivilizationHandle Civ = CivOfRun(World, Site);
	const FExploreProgress Prog = GetProgress(Site, Civ);
	TArray<const FExploreChoiceDef*> Defs;
	XWExploreContent::GetChoices(Site.Template, Prog.Chapter + 1, Defs);
	TArray<FPersonHandle> Team, Present;
	GetTeam(World, Site, Team);
	GetPresent(World, Site, Present);
	const float AvgDie = (1.0f + FMath::Max(2, GetParams().DieSides)) / 2.0f;
	for (const FExploreChoiceDef* D : Defs)
	{
		if (!MeetsCondition(World, Site, *D, Team)) { continue; }
		FExploreChoiceView V;
		V.Id = D->Id;
		V.Text = D->Text;
		V.bCombat = D->bCombat;
		V.bSpecial = D->Condition != EExploreCondition::None;
		V.Expected = D->bCombat ? 0.0f : AvgDie + CheckBase(World, Site, *D, Present.Num() > 0 ? Present : Team, Prog.Clues);
		Out.Add(MoveTemp(V));
	}
}

FName PickByLeader(const FXWWorld& World, const FExploreSite& Site)
{
	TArray<FExploreChoiceView> Views;
	GetChoices(World, Site, Views);
	const FPerson* L = World.GetEntities().FindPerson(LeaderOf(World, Site));
	FName Best;
	float BestScore = -MAX_flt;
	for (const FExploreChoiceView& V : Views)   // 表序：同分取先写的
	{
		const FExploreChoiceDef* D = XWExploreContent::FindChoice(V.Id);
		float Score = V.bSpecial ? 1.0f : 0.0f;   // 特殊选项通常更好走，队长认得出来
		if (L && D) { for (const FExploreLean& Lean : D->Leans) { Score += Lean.Weight * LeanValue(*L, Lean.Key); } }
		if (Score > BestScore) { BestScore = Score; Best = V.Id; }
	}
	return Best;
}

bool Choose(FXWWorld& World, int32 SiteId, FName Choice, FString* OutWhy)
{
	FExploreSite* S = FindSiteMutable(World, SiteId);
	auto Fail = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	if (!S || S->Errand == INDEX_NONE) { return Fail(TEXT("NoRun")); }
	if (Choice == WithdrawChoice) { return Withdraw(World, SiteId); }
	if (!S->bAwaitPlayer && S->Memorial == INDEX_NONE) { return Fail(TEXT("NotWaiting")); }
	TArray<FExploreChoiceView> Views;
	GetChoices(World, *S, Views);
	if (!Views.ContainsByPredicate([Choice](const FExploreChoiceView& V) { return V.Id == Choice; })) { return Fail(TEXT("NoSuchChoice")); }
	Resolve(World, *S, Choice);
	return true;
}

bool IsGuardian(const FXWWorld& World, FPersonHandle Person)
{
	return World.Exploration.Sites.ContainsByPredicate([Person](const FExploreSite& S) { return S.Guardians.Contains(Person); });
}

float GetFeudDanger(const FXWWorld& World, FPersonHandle Leader, const TArray<FPersonHandle>& Members)
{
	const FExplorationParams& P = GetParams();
	TArray<FPersonHandle> Team = { Leader };
	Team.Append(Members);
	for (int32 I = 0; I < Team.Num(); ++I)
	{
		for (int32 J = I + 1; J < Team.Num(); ++J)
		{
			const FNetNode A = FNetNode::Of(Team[I]), B = FNetNode::Of(Team[J]);
			const bool bHate = XWNetwork::Get(World, A, TEXT("Hatred"), B) >= P.FeudLine && XWNetwork::Get(World, B, TEXT("Hatred"), A) >= P.FeudLine;
			const bool bRival = XWNetwork::Get(World, A, TEXT("Rivalry"), B) >= P.FeudLine || XWNetwork::Get(World, B, TEXT("Rivalry"), A) >= P.FeudLine;   // 情敌：为同一个人竞争到线（L6）
			if (bHate || bRival) { return P.FeudDanger; }
		}
	}
	return 0.0f;
}

// --- 落叶之地 -------------------------------------------------------------------

FName GetMapDefId() { return FName(TEXT("TreasureMap")); }

FName GetAppeasementResultId() { return FName(TEXT("Appeasement")); }

FItemHandle CondenseAppeasement(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
	if (!HasRoom(World, Capital)) { return FItemHandle(); }
	FName Kind = PickScarceKind(World, Capital, {});
	if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
	FItemInstance Item = XWAppeasement::MakeAtTier(Kind, XWAppeasement::RollTier(1, World.GetRandom(EXWRandom::Exploration)));
	Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);   // 守恒：从犹格池划
	return XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
}

float GetCheckChance(float Attribute) { const FExplorationParams& P = XWParams::Get<FExplorationParams>(); return FMath::Clamp((Attribute - P.CheckAttrBase) / P.CheckAttrSpan, P.CheckChanceMin, P.CheckChanceMax); }

const FFallenLeafKindDef* FindLeafKind(FName Id)
{
	for (const FLeafKindRow& R : Leaves()) { if (R.Def.Id == Id) { return &R.Def; } }
	return nullptr;
}

FName GetLeafKindAt(const FXWWorld& World, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return NAME_None; }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (T.Elevation == EElevationType::Mountains || T.Terrain == ETerrainType::Ocean || T.Terrain == ETerrainType::Lake) { return NAME_None; }
	if (XWAppeasementKinds::FindForTile(T).IsNone()) { return NAME_None; }   // 对不上安抚物种类的格不落
	for (const FLeafKindRow& R : Leaves())   // 表序：先写的先认
	{
		if (R.Terrains.Num() > 0 && !R.Terrains.Contains(T.Terrain)) { continue; }
		if (R.Features.Num() > 0 && !R.Features.Contains(T.Feature)) { continue; }
		if (R.Elevations.Num() > 0 && !R.Elevations.Contains(T.Elevation)) { continue; }
		if (R.Def.bWater != T.IsWater()) { continue; }
		return R.Def.Id;
	}
	return NAME_None;
}

void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out)
{
	Out.Reset();
	CollectCandidates(World, City, /*bTaken*/ false, Out);
}

FItemHandle CreateMapAt(FXWWorld& World, FCityHandle CityHandle, int32 Tile, FName Kind, int32 Difficulty)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
	if (!Capital.IsSet() || !World.GetGrid().IsValidIndex(Tile)) { return FItemHandle(); }
	int32 Index = World.Exploration.Leaves.IndexOfByPredicate([Tile](const FLeafSite& S) { return S.Tile == Tile; });
	if (Index == INDEX_NONE) { Index = PlaceLeaf(World, Tile, Kind, Difficulty); }
	if (Index == INDEX_NONE || World.Exploration.Leaves[Index].Map.IsSet()) { return FItemHandle(); }
	const FItemHandle Map = XWItems::Create(World, GetMapDefId(), FItemLocation::InCity(Capital));
	if (Map.IsSet()) { World.Exploration.Leaves[Index].Map = Map; }
	return Map;
}

FItemHandle CreateMap(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->CenterTile == INDEX_NONE) { return FItemHandle(); }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	if (!Capital.IsSet() || !HasRoom(World, Capital))
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW] %s hidden oracle cannot be issued: no capital or the vault is full; retry next turn"), *City->Name);
		return FItemHandle();
	}
	// 先找现成的：城 SearchRadius 格内走得到、还没人有图的落叶之地，离城最近的（同距按生成序）
	TArray<int32> Reach;
	CollectCandidates(World, CityHandle, /*bTaken*/ true, Reach);
	int32 Best = INDEX_NONE, BestD = MAX_int32;
	for (const FLeafSite& S : World.Exploration.Leaves)
	{
		if (S.Map.IsSet() || !Reach.Contains(S.Tile)) { continue; }
		const int32 D = World.GetGrid().GetDistance(City->CenterTile, S.Tile);
		if (D < BestD) { BestD = D; Best = S.Tile; }
	}
	if (Best == INDEX_NONE)   // 没有就照原来挖宝的规则，在城附近落一处新的
	{
		TArray<int32> Candidates;
		CollectCandidates(World, CityHandle, /*bTaken*/ false, Candidates);
		if (Candidates.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[XW] %s has no reachable fallen leaf place within %d tiles; hidden oracle cannot be issued"), *City->Name, LeafParams().SearchRadius);
			return FItemHandle();
		}
		Best = Candidates[World.GetRandom(EXWRandom::Exploration).RandRange(0, Candidates.Num() - 1)];
	}
	const FItemHandle Map = CreateMapAt(World, CityHandle, Best);
	if (Map.IsSet()) { UE_LOG(LogTemp, Log, TEXT("[XW] %s obtained a hidden oracle pointing to tile %d"), *City->Name, Best); }
	return Map;
}

const FLeafSite* FindLeafOfMap(const FXWWorld& World, FItemHandle Map)
{
	if (!Map.IsSet()) { return nullptr; }
	return World.Exploration.Leaves.FindByPredicate([Map](const FLeafSite& S) { return S.Map == Map; });
}

EExploreResult CanStartLeaf(const FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || Person->IsIncapacitated()) { return EExploreResult::NoPerson; }
	const FLeafSite* Site = FindLeafOfMap(World, Map);
	const FItemInstance* MapItem = World.Items.Find(Map);
	if (!Site || !MapItem) { return EExploreResult::NotAMap; }
	const FCity* Holder = MapItem->Where.Place == EItemPlace::City ? World.GetCities().Find(MapItem->Where.City) : nullptr;
	if (!Holder || Holder->Civilization != Person->Civilization) { return EExploreResult::NotYourMap; }
	if (!Person->IsOnMap() || Person->TileIndex != Site->Tile) { return EExploreResult::NotOnSite; }
	if (Site->Explorer.IsSet() && Site->Explorer != PersonHandle && World.GetEntities().FindPerson(Site->Explorer)) { return EExploreResult::AlreadyExploring; }
	return EExploreResult::Ok;
}

EExploreResult StartLeaf(FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	if (const EExploreResult Check = CanStartLeaf(World, PersonHandle, Map); Check != EExploreResult::Ok) { return Check; }
	FLeafSite& Site = *World.Exploration.Leaves.FindByPredicate([Map](const FLeafSite& S) { return S.Map == Map; });
	if (Site.Explorer != PersonHandle)
	{
		Site.Explorer = PersonHandle;
		Site.ExploreTurns = 0;
		const FFallenLeafKindDef* Kind = FindLeafKind(Site.Kind);   // 沙海：可能迷路，多站一回合
		Site.ExtraTurns = Kind && Kind->LostChance > 0.0f && World.GetRandom(EXWRandom::Exploration).FRandRange(0.0f, 100.0f) < Kind->LostChance ? 1 : 0;
	}
	return EExploreResult::Ok;
}

EAppeasementTier PickLeafTier(const FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty, float Fraction)
{
	const FFallenLeafKindDef* Def = FindLeafKind(Kind);
	const int32 Row = FMath::Clamp(Difficulty + (Def ? Def->TierShift : 0), 1, 4);
	// 富矿倍率：这一格及旁边资源里最高的那个（资源卡 6b：落叶落在稀有的奇珍旁更容易是高档的）
	float Boost = 1.0f;
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Tile, 1, Disk);
	for (int32 T : Disk)
	{
		if (T == INDEX_NONE) { continue; }
		if (const FResourceDefinition* R = XWResources::Find(World.GetMap().GetTile(T).Resource)) { Boost = FMath::Max(Boost, R->AppeasementRarityBoost); }
	}
	return XWAppeasement::PickTier(Row, Fraction, Boost);
}

// --- 每回合 ---------------------------------------------------------------------

void TickTurn(FXWWorld& World)
{
	if (!World.Exploration.bSeeded) { Seed(World); }
	TickDiscovery(World);
	TickLeaves(World);
	for (const FErrand& E : World.Errands.List)   // 敕令派的探索差事：接到它指的那一处
	{
		if (E.Status == EErrandStatus::Active && E.Kind == ExploreErrandKind) { BindErrand(World, E.Id); }
	}
	for (int32 I = 0; I < World.Exploration.Sites.Num(); ++I)   // 按生成序 —— 确定性
	{
		if (World.Exploration.Sites[I].Errand != INDEX_NONE) { TickRun(World, World.Exploration.Sites[I]); }
	}
}
}
