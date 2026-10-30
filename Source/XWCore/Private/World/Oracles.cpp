// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Oracles.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Progress/StarDraw.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Aging.h"
#include "World/Captives.h"
#include "World/Romance.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/AppeasementTypes.h"
#include "World/Authority.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Crafting.h"
#include "World/Diplomacy.h"
#include "World/DivinityFlow.h"
#include "World/Errands.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Monsters.h"
#include "World/ReasonPool.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetOracleLineId(EOracleLine Line)
{
	switch (Line)
	{
	case EOracleLine::Main: return TEXT("Main");
	case EOracleLine::Side: return TEXT("Side");
	default: return TEXT("?");
	}
}

const TCHAR* GetOracleKindId(EOracleKind Kind)
{
	switch (Kind)
	{
	case EOracleKind::Expand:        return TEXT("Expand");
	case EOracleKind::Preach:        return TEXT("Preach");
	case EOracleKind::Cultivate:     return TEXT("Cultivate");
	case EOracleKind::Offer:         return TEXT("Offer");
	case EOracleKind::Guard:         return TEXT("Guard");
	case EOracleKind::Strike:        return TEXT("Strike");
	case EOracleKind::Diplomacy:     return TEXT("Diplomacy");
	case EOracleKind::Explore:       return TEXT("Explore");
	case EOracleKind::Seek:          return TEXT("Seek");
	case EOracleKind::Slaughter:     return TEXT("Slaughter");
	case EOracleKind::Transgression: return TEXT("Transgression");
	case EOracleKind::Worship:       return TEXT("Worship");
	case EOracleKind::Dread:         return TEXT("Dread");
	case EOracleKind::Destruction:   return TEXT("Destruction");
	case EOracleKind::Pain:          return TEXT("Pain");
	case EOracleKind::Still:         return TEXT("Still");
	case EOracleKind::Spare:         return TEXT("Spare");
	case EOracleKind::Lust:          return TEXT("Lust");
	case EOracleKind::Abandon:       return TEXT("Abandon");
	case EOracleKind::Despair:       return TEXT("Despair");
	case EOracleKind::Support:       return TEXT("Support");
	case EOracleKind::Decipher:      return TEXT("Decipher");
	case EOracleKind::Rage:          return TEXT("Rage");
	case EOracleKind::Madness:       return TEXT("Madness");
	case EOracleKind::Obsession:     return TEXT("Obsession");
	case EOracleKind::Reconcile:     return TEXT("Reconcile");
	default: return TEXT("?");
	}
}

const TCHAR* GetOracleSourceId(EOracleSource Source)
{
	switch (Source)
	{
	case EOracleSource::God:  return TEXT("God");
	case EOracleSource::Fake: return TEXT("Fake");
	case EOracleSource::Adam: return TEXT("Adam");
	default: return TEXT("?");
	}
}

namespace
{
	using namespace XWOracles;

	const FName FaithKind(TEXT("Faith"));
	const FName GazeKind(TEXT("Gaze"));
	const FName ChosenKind(TEXT("Chosen"));
	const FName DesireKind(TEXT("Desire"));
	const FName RespectKind(TEXT("Respect"));
	const FName FearKind(TEXT("Fear"));
	const FName ResentmentKind(TEXT("Resentment"));
	const FName HatredKind(TEXT("Hatred"));
	const FName DispleasureKind(TEXT("Displeasure"));
	const FName DispleasureCivKind(TEXT("DispleasureCiv"));
	const FName OracleErrandKind(TEXT("Oracle"));
	const FName OracleRewardTag(TEXT("Oracle"));
	const FName BlightSource(TEXT("Oracle"));

	const FOracleParams& Params() { return XWParams::Get<FOracleParams>(); }

	// --- 表 ---------------------------------------------------------------------

	TArray<FOracleTemplate>& Templates() { static TArray<FOracleTemplate> T; return T; }
	bool& TemplatesLoaded() { static bool b = false; return b; }
	TMap<FName, TArray<float>>& GodWeights() { static TMap<FName, TArray<float>> T; return T; }
	TArray<FOracleArcanaDef>& Arcana() { static TArray<FOracleArcanaDef> T; return T; }
	bool& ArcanaLoaded() { static bool b = false; return b; }

	/** 大阿卡纳（L8c5t）：Id、号、认的花色（| 隔开，可以空：倒吊人什么都别做） */
	void LoadArcana(TArray<FString>& OutErrors)
	{
		TArray<FOracleArcanaDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("OracleArcana.csv"), { TEXT("Id"), TEXT("Number"), TEXT("Suits") }, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FOracleArcanaDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Out.ContainsByPredicate([&D](const FOracleArcanaDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Number")), D.Number, OutErrors);
			TArray<FName> Suits;
			XWData::ParseIdList(T, Row, TEXT("Suits"), Suits);
			for (FName S : Suits)
			{
				ETarotSuit Suit = ETarotSuit::Num;
				if (!XWData::FindEnumByName(S.ToString(), &GetTarotSuitId, Suit)) { OutErrors.Add(T.Where(Row, TEXT("Suits")) + TEXT(" unknown suit: ") + S.ToString()); continue; }
				D.Suits.Add(Suit);
			}
			D.Name = XWData::Text(TEXT("OracleArcana"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Words = XWData::Text(TEXT("OracleArcana"), D.Id.ToString(), TEXT("Words"), &OutErrors);
			Out.Add(MoveTemp(D));
		}
		Arcana() = MoveTemp(Out);
		ArcanaLoaded() = true;
	}

	const TArray<FOracleArcanaDef>& GetArcana()
	{
		if (!ArcanaLoaded()) { TArray<FString> Errors; LoadArcana(Errors); XWData::LogErrors(TEXT("OracleArcana"), Errors); }
		return Arcana();
	}
	bool& GodWeightsLoaded() { static bool b = false; return b; }

	void LoadTemplates(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Line"), TEXT("Kind"), TEXT("Desire"), TEXT("Gods"), TEXT("Source"),
			TEXT("TierMin"), TEXT("TierMax"), TEXT("Weight"), TEXT("Scale"), TEXT("Foreign"), TEXT("People"), TEXT("Arcana") };
		TArray<FOracleTemplate> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Oracles.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FOracleTemplate D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			XWData::ParseEnumCell(T, Row, TEXT("Line"), &GetOracleLineId, D.Line, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetOracleKindId, D.Kind, OutErrors);
			D.Desire = XWData::ParseIdCell(T, Row, TEXT("Desire"));
			XWData::ParseIdList(T, Row, TEXT("Gods"), D.Gods);
			XWData::ParseEnumCell(T, Row, TEXT("Source"), &GetOracleSourceId, D.Source, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("TierMin")), D.TierMin, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("TierMax")), D.TierMax, OutErrors);
			XWData::ParseFloat(T, Row, C(TEXT("Weight")), D.Weight, OutErrors);
			if (!T.Get(Row, C(TEXT("Scale"))).TrimStartAndEnd().IsEmpty()) { XWData::ParseFloat(T, Row, C(TEXT("Scale")), D.Scale, OutErrors); }
			D.bForeign = T.Get(Row, C(TEXT("Foreign"))).TrimStartAndEnd() == TEXT("Yes");
			D.bPeople = T.Get(Row, C(TEXT("People"))).TrimStartAndEnd() == TEXT("Yes");
			D.Arcana = XWData::ParseIdCell(T, Row, TEXT("Arcana"));   // 大阿卡纳（L8c5t）
			if (!GetArcana().ContainsByPredicate([&D](const FOracleArcanaDef& X) { return X.Id == D.Arcana; })) { OutErrors.Add(T.Where(Row, TEXT("Arcana")) + TEXT(" not in OracleArcana.csv: ") + D.Arcana.ToString()); }
			D.Name = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Words = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Words"), &OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone()) { OutErrors.Add(T.Where(Row) + TEXT(" missing Id")); continue; }
			if (D.TierMin < 1 || D.TierMax > 4 || D.TierMin > D.TierMax) { OutErrors.Add(T.Where(Row, TEXT("TierMin")) + TEXT(" tiers must be 1..4 and Min <= Max")); continue; }
			if (D.Line == EOracleLine::Side && D.Source == EOracleSource::God && D.Gods.Num() == 0 && D.Desire.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Desire")) + TEXT(" common side oracles need a desire")); continue; }
			if (!D.Desire.IsNone() && XWInterests::Find(D.Desire) == INDEX_NONE) { OutErrors.Add(T.Where(Row, TEXT("Desire")) + TEXT(" not in Interests.csv: ") + D.Desire.ToString()); continue; }
			Out.Add(MoveTemp(D));
		}
		Templates() = MoveTemp(Out);
		TemplatesLoaded() = true;
	}

	void LoadGodWeights(TArray<FString>& OutErrors)
	{
		TArray<FString> Required = { TEXT("God") };
		for (int32 K = 0; K <= (int32)EOracleKind::Seek; ++K) { Required.Add(GetOracleKindId((EOracleKind)K)); }   // 只有主线的「按类」按神的目的加权
		TMap<FName, TArray<float>> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("OracleGods.csv"), Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName God = XWData::ParseIdCell(T, Row, TEXT("God"));
			if (God.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("God")) + TEXT(" missing pathway Id")); continue; }
			TArray<float> Values;
			Values.Init(1.0f, (int32)EOracleKind::Num);
			bool bOk = true;
			for (int32 K = 0; K <= (int32)EOracleKind::Seek; ++K) { bOk &= XWData::ParseFloat(T, Row, T.FindColumn(GetOracleKindId((EOracleKind)K)), Values[K], OutErrors); }
			if (bOk) { Out.Add(God, Values); }
		}
		GodWeights() = MoveTemp(Out);
		GodWeightsLoaded() = true;
	}

	FXWDataTableRegistrar GTemplates(TEXT("Oracles"), [](TArray<FString>& OutErrors) { LoadTemplates(OutErrors); });
	FXWDataTableRegistrar GGods(TEXT("OracleGods"), [](TArray<FString>& OutErrors) { LoadGodWeights(OutErrors); });
	FXWDataTableRegistrar GArcana(TEXT("OracleArcana"), [](TArray<FString>& OutErrors) { LoadArcana(OutErrors); });
	FXWTextRefreshRegistrar GText([]()
	{
		for (FOracleTemplate& D : Templates()) { D.Name = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Name")); D.Words = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Words")); }
		for (FOracleArcanaDef& D : Arcana()) { D.Name = XWData::Text(TEXT("OracleArcana"), D.Id.ToString(), TEXT("Name")); D.Words = XWData::Text(TEXT("OracleArcana"), D.Id.ToString(), TEXT("Words")); }
	});

	// --- 小工具 -----------------------------------------------------------------

	FRandomStream& Rand(FXWWorld& World) { return World.GetRandom(EXWRandom::Oracle); }

	const FGod* GodOf(const FXWWorld& World, FGodHandle H) { return World.GetGods().Find(H); }
	FName PathwayOf(const FXWWorld& World, FGodHandle H) { const FGod* G = GodOf(World, H); return G ? G->Pathway : NAME_None; }
	FString GodName(const FXWWorld& World, FGodHandle H) { const FGod* G = GodOf(World, H); return G ? G->Name : XWText::Str(TEXT("Oracle.God")); }

	/** 座的文明：文明座就是它；神选座是他的国 */
	FCivilizationHandle CivOfSeat(const FXWWorld& World, const FOracleSeat& Seat)
	{
		if (!Seat.IsPerson()) { return Seat.Receiver.AsCivilization(); }
		const FPerson* P = World.GetEntities().FindPerson(Seat.Receiver.AsPerson());
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 座的「头」：文明座是王，神选座是他自己（档位按他的序列，被膜拜、恐惧的目标也是他） */
	FPersonHandle HeadOfSeat(const FXWWorld& World, const FOracleSeat& Seat)
	{
		return Seat.IsPerson() ? Seat.Receiver.AsPerson() : World.GetKingOf(Seat.Receiver.AsCivilization());
	}

	/** 这个人算不算「这一座的人」：文明座是本国的人，神选座只有他自己 */
	bool IsSeatPerson(const FXWWorld& World, const FOracleSeat& Seat, FPersonHandle H)
	{
		if (!H.IsSet()) { return false; }
		if (Seat.IsPerson()) { return H == Seat.Receiver.AsPerson(); }
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->Civilization == Seat.Receiver.AsCivilization();
	}

	FOracleSeat* FindSeatMutable(FXWWorld& World, FNetNode Receiver, FGodHandle God)
	{
		return World.Oracles.Seats.FindByPredicate([&](const FOracleSeat& S) { return !S.bClosed && S.Receiver == Receiver && S.God == God; });
	}

	FOracleSeat& EnsureSeat(FXWWorld& World, FNetNode Receiver, FGodHandle God)
	{
		if (FOracleSeat* S = FindSeatMutable(World, Receiver, God)) { return *S; }
		FOracleSeat& S = World.Oracles.Seats.AddDefaulted_GetRef();
		S.Receiver = Receiver;
		S.God = God;
		const FOracleParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		S.NextMain = Receiver.Kind == ENetNodeKind::Person ? MAX_int32 : FMath::Max(P.FirstTurn, Turn);   // 神选只有支线
		S.NextSide = FMath::Max(P.FirstTurn, Turn) + Rand(World).RandRange(P.SideGapMin, P.SideGapMax);
		return S;
	}

	int32 TurnsForTier(int32 Tier)
	{
		const FOracleParams& P = Params();
		switch (FMath::Clamp(Tier, 1, 4))
		{
		case 1: return P.TierTurns1;
		case 2: return P.TierTurns2;
		case 3: return P.TierTurns3;
		default: return P.TierTurns4;
		}
	}

	/** 两位神是不是死敌（神谱表 Near = 0） */
	bool AreEnemies(const FXWWorld& World, FGodHandle A, FGodHandle B)
	{
		const FString PA = PathwayOf(World, A).ToString(), PB = PathwayOf(World, B).ToString();
		for (const FPantheonRelation& R : XWPantheonContent::GetRelations())
		{
			if (!R.bNear && ((R.A == PA && R.B == PB) || (R.A == PB && R.B == PA))) { return true; }
		}
		return false;
	}

	bool AreFriends(const FXWWorld& World, FGodHandle A, FGodHandle B)
	{
		const FString PA = PathwayOf(World, A).ToString(), PB = PathwayOf(World, B).ToString();
		for (const FPantheonRelation& R : XWPantheonContent::GetRelations())
		{
			if (R.bNear && ((R.A == PA && R.B == PB) || (R.A == PB && R.B == PA))) { return true; }
		}
		return false;
	}

	int32 CountBelievers(const FXWWorld& World, FGodHandle God)
	{
		int32 N = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P) { if (!P.IsMonster() && P.MainGod == God) { ++N; } });
		return N;
	}

	/** 对头：神谱上的死敌；没有就挑信徒最多、又不是它亲近的那位（犹格、陨落的神除外） */
	FGodHandle RivalOf(const FXWWorld& World, FGodHandle God)
	{
		FGodHandle Best;
		int32 BestN = 0;
		bool bBestEnemy = false;
		World.GetGods().ForEachGod([&](FGodHandle H, const FGod& G)
		{
			if (H == God || !G.IsAlive() || G.bIsPlayerGod) { return; }
			const bool bEnemy = AreEnemies(World, God, H);
			if (!bEnemy && AreFriends(World, God, H)) { return; }
			const int32 N = CountBelievers(World, H);
			if (N <= 0) { return; }
			if ((bEnemy && !bBestEnemy) || (bEnemy == bBestEnemy && N > BestN)) { Best = H; BestN = N; bBestEnemy = bEnemy; }
		});
		return Best;
	}

	/** 这位神所爱的欲望（关系网络 神 → 兴趣「所爱」） */
	void DesiresOf(const FXWWorld& World, FGodHandle God, TArray<FName>& Out)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God));
		if (!Book) { return; }
		for (const FRelationTie& T : Book->Ties)
		{
			if (T.Target.Kind != ENetNodeKind::Interest || T.Get(DesireKind) <= 0.0f) { continue; }
			if (const FInterestDef* I = XWInterests::Get(T.Target.AsInterest())) { Out.AddUnique(I->Id); }
		}
	}

	int32 RankIndex(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? (int32)P->Rank : 0;
	}

	/** 本国（或神选自己）在地图上站着的人 */
	void SeatWalkers(const FXWWorld& World, const FOracleSeat& Seat, TArray<FPersonHandle>& Out)
	{
		if (Seat.IsPerson())
		{
			const FPerson* P = World.GetEntities().FindPerson(Seat.Receiver.AsPerson());
			if (P && P->IsOnMap()) { Out.Add(Seat.Receiver.AsPerson()); }
			return;
		}
		const FCivilization* Civ = World.GetEntities().FindCivilization(Seat.Receiver.AsCivilization());
		if (!Civ) { return; }
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsOnMap() && !P->IsIncapacitated()) { Out.Add(H); }
		}
	}

	int32 CountTowardAtLeast(const FXWWorld& World, FPersonHandle Target, FName Kind, float Line)
	{
		TArray<FNetNode> Subjects;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Target), Kind, Subjects);
		int32 N = 0;
		for (const FNetNode& S : Subjects) { if (XWNetwork::Get(World, S, Kind, FNetNode::Of(Target)) >= Line) { ++N; } }
		return N;
	}

	// --- 模板 → 一条神谕：挑目标、定参数 ---------------------------------------

	/** 按局面填参数；填不出来（没有能当目标的）返回 false */
	bool Prepare(FXWWorld& World, const FOracleSeat& Seat, FGodHandle God, const FOracleTemplate& Def, int32 Tier, FOracleGoal& G)
	{
		const FCivilizationHandle CivH = CivOfSeat(World, Seat);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ) { return false; }
		G.Template = Def.Id;
		G.God = God;
		const float S = FMath::Max(0.1f, Def.Scale);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivH, Cities);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
		const FCity* Cap = World.GetCities().Find(Capital);
		FRandomStream& R = Rand(World);
		switch (Def.Kind)
		{
		case EOracleKind::Expand:
			G.Base = Cities.Num();
			G.Goal = G.Base + FMath::Max(1, FMath::RoundToInt(Tier / 2.0f * S));
			return Cities.Num() > 0;
		case EOracleKind::Preach:
		{
			FCityHandle Pick;
			float BestShare = 2.0f;
			for (FCityHandle H : Cities)   // 本国城里这位神的信徒占比最低、人口至少 3 的
			{
				const FCity* City = World.GetCities().Find(H);
				if (!City || City->GetPopulation() < 3) { continue; }
				int32 N = 0;
				for (FPersonHandle P : City->Citizens) { const FPerson* Q = World.GetEntities().FindPerson(P); if (Q && Q->MainGod == God) { ++N; } }
				const float Share = (float)N / City->GetPopulation();
				if (Share < BestShare && N + 1 < City->GetPopulation()) { BestShare = Share; Pick = H; G.Base = N; }
			}
			const FCity* City = World.GetCities().Find(Pick);
			if (!City) { return false; }
			G.Target = FNetNode::Of(Pick);
			G.TargetTile = City->CenterTile;
			G.Goal = FMath::Min((float)City->GetPopulation(), G.Base + FMath::Max(1, FMath::RoundToInt(2 * Tier * S)));
			return G.Goal > G.Base;
		}
		case EOracleKind::Cultivate:
		{
			FCivilizationHandle From = CivH;
			if (Def.bForeign)   // 远播：关系最好的别国
			{
				TArray<FCivilizationHandle> Known;
				XWDiplomacy::GetKnownCivilizations(World, CivH, Known);
				float Best = -1.0f;
				From = FCivilizationHandle();
				for (FCivilizationHandle O : Known)
				{
					const float Op = XWDiplomacy::GetOpinion(World, O, CivH);
					if (O != CivH && Op > Best) { Best = Op; From = O; }
				}
			}
			const FCivilization* Source = World.GetEntities().FindCivilization(From);
			if (!Source) { return false; }
			FPersonHandle Pick;
			float BestReason = -1.0f;
			for (FPersonHandle H : Source->People)   // 离下一阶最近（理性最多）、还没到天使的
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster() || P->Rank >= ESequenceRank::Angel) { continue; }
				if (P->ReasonCapacity > BestReason) { BestReason = P->ReasonCapacity; Pick = H; }
			}
			if (!Pick.IsSet()) { return false; }
			G.Target = FNetNode::Of(Pick);
			G.Base = RankIndex(World, Pick);
			G.Goal = G.Base + 1;
			return true;
		}
		case EOracleKind::Offer:   // 档 1~2 物或怪物即可，档 3 起要人；大笔供奉（Scale > 1）要档位以上的物（`OfferMatches`）
			G.Goal = 1;
			return true;
		case EOracleKind::Guard:
		{
			if (Def.bPeople)   // 护巢 / 护一个孩子：本国主信这位神的（亚当：亚当之子）几个人
			{
				for (FPersonHandle H : Civ->People)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || P->IsMonster()) { continue; }
					const bool bOk = Def.Source == EOracleSource::Adam ? P->bAdamChild : P->MainGod == God;
					if (bOk) { G.People.Add(H); }
					if (G.People.Num() >= (Def.Source == EOracleSource::Adam ? 1 : FMath::Clamp(Tier + 1, 2, 4))) { break; }
				}
				return G.People.Num() > 0;
			}
			FCityHandle Pick = Capital;
			int32 Smallest = MAX_int32;
			for (FCityHandle H : Cities)   // 最小的那座分城（只有首都就守首都）
			{
				const FCity* City = World.GetCities().Find(H);
				if (City && !City->bIsCapital && City->GetPopulation() < Smallest) { Smallest = City->GetPopulation(); Pick = H; }
			}
			const FCity* City = World.GetCities().Find(Pick);
			if (!City) { return false; }
			G.Target = FNetNode::Of(Pick);
			G.TargetTile = City->CenterTile;
			return true;
		}
		case EOracleKind::Strike:
		{
			const FGodHandle Rival = Def.Source == EOracleSource::Fake ? FGodHandle() : RivalOf(World, God);
			FGodHandle Target = Rival;
			if (Def.Source == EOracleSource::Fake)   // 假神谕：叫它去打这位神亲近的神（挑神与神相斗）；没有亲近的就随便一位别的
			{
				TArray<FGodHandle> Pool;
				World.GetGods().ForEachGod([&](FGodHandle H, const FGod& Gd) { if (H != God && Gd.IsAlive() && !Gd.bIsPlayerGod && CountBelievers(World, H) > 0) { Pool.Add(H); } });
				for (FGodHandle H : Pool) { if (AreFriends(World, God, H)) { Target = H; break; } }
				if (!Target.IsSet() && Pool.Num() > 0) { Target = Pool[R.RandRange(0, Pool.Num() - 1)]; }
			}
			if (!Target.IsSet()) { return false; }
			G.Target = FNetNode::Of(Target);
			G.Goal = FMath::Max(1, FMath::RoundToInt(Tier * S));
			return true;
		}
		case EOracleKind::Diplomacy:
		{
			TArray<FCivilizationHandle> Known;
			XWDiplomacy::GetKnownCivilizations(World, CivH, Known);
			FCivilizationHandle Pick;
			float Best = -1000.0f;
			const float Step = 10.0f * Tier * S;
			for (FCivilizationHandle O : Known)
			{
				if (O == CivH || !World.GetEntities().FindCivilization(O)) { continue; }
				const float Op = XWDiplomacy::GetOpinion(World, O, CivH);
				if (Op + Step <= 100.0f && Op > Best) { Best = Op; Pick = O; }
			}
			if (!Pick.IsSet()) { return false; }
			G.Target = FNetNode::Of(Pick);
			G.Base = Best;
			G.Goal = Best + Step;
			return true;
		}
		case EOracleKind::Explore:
		{
			const FCivilizationKnowledge* Know = World.GetKnowledge(CivH);
			if (!Cap || !Know) { return false; }
			const FHexGrid& Grid = World.GetGrid();
			const int32 Lo = FMath::RoundToInt((5 + 4 * Tier) * S), Hi = FMath::RoundToInt((9 + 4 * Tier) * S);
			TArray<int32> Pool;
			for (int32 Tile = 0; Tile < Grid.GetTileCount(); ++Tile)
			{
				if (Know->IsExplored(Tile) || World.GetMap().GetTile(Tile).IsWater()) { continue; }
				const int32 D = Grid.GetDistance(Cap->CenterTile, Tile);
				if (D >= Lo && D <= Hi) { Pool.Add(Tile); }
			}
			if (Pool.Num() == 0) { return false; }
			G.TargetTile = Pool[R.RandRange(0, Pool.Num() - 1)];
			return true;
		}
		case EOracleKind::Seek:
		{
			if (!Cap) { return false; }
			FPersonHandle Pick;
			int32 Best = 20;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)   // 离首都最近的无归属的人（在地图上、20 格内）
			{
				if (P.IsMonster() || P.Civilization.IsSet() || !P.IsOnMap()) { return; }
				const int32 D = World.GetGrid().GetDistance(Cap->CenterTile, P.TileIndex);
				if (D < Best) { Best = D; Pick = H; }
			});
			if (!Pick.IsSet()) { return false; }
			G.Target = FNetNode::Of(Pick);
			return true;
		}
		case EOracleKind::Slaughter:
			G.Goal = FMath::Max(1, FMath::RoundToInt(2 * Tier * S));
			return true;
		case EOracleKind::Lust:
		case EOracleKind::Rage:   // 狂怒（L7b）：发狂几次
			G.Goal = FMath::Max(1, FMath::RoundToInt(Tier / 2.0f * S));
			return true;
		case EOracleKind::Decipher:   // 解密（L8a）：攒几条线索
			G.Goal = FMath::Max(1, FMath::RoundToInt(Tier * S));
			return true;
		case EOracleKind::Abandon:
			G.Goal = 1;
			return true;
		case EOracleKind::Destruction:
			G.Goal = FMath::Max(1, FMath::RoundToInt(Tier * S));
			return true;
		case EOracleKind::Transgression:
		{
			TArray<FCivilizationHandle> Known;
			XWDiplomacy::GetKnownCivilizations(World, CivH, Known);
			Known.Remove(CivH);
			G.Goal = FMath::Min(Known.Num(), FMath::Max(1, FMath::RoundToInt(Tier * S)));
			return G.Goal >= 1;
		}
		case EOracleKind::Worship:
		case EOracleKind::Dread:
		{
			const FPersonHandle Head = HeadOfSeat(World, Seat);
			if (!World.GetEntities().FindPerson(Head)) { return false; }
			G.Target = FNetNode::Of(Head);
			G.Base = CountTowardAtLeast(World, Head, Def.Kind == EOracleKind::Worship ? RespectKind : FearKind, Def.Kind == EOracleKind::Worship ? XWParams::Get<FOracleParams>().WorshipLine : XWParams::Get<FOracleParams>().DreadLine);
			G.Goal = G.Base + FMath::Max(1, FMath::RoundToInt(2 * Tier * S));
			return true;
		}
		case EOracleKind::Pain:
		case EOracleKind::Despair:
		case EOracleKind::Madness:     // 疯狂、执念（L7b）：目标同痛苦、绝望
		case EOracleKind::Obsession:
		{
			const FPersonHandle Head = HeadOfSeat(World, Seat);
			FPersonHandle Pick;
			float Best = 0.0f;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Head)))   // 他最恨的人
			{
				for (const FRelationTie& T : Book->Ties)
				{
					const FPersonHandle O = T.Target.AsPerson();
					if (!World.GetEntities().FindPerson(O)) { continue; }
					const float V = T.Get(ResentmentKind) + T.Get(HatredKind);
					if (V > Best) { Best = V; Pick = O; }
				}
			}
			if (!Pick.IsSet())   // 没恨的人：关系最差那国的王
			{
				TArray<FCivilizationHandle> Known;
				XWDiplomacy::GetKnownCivilizations(World, CivH, Known);
				float Worst = 1000.0f;
				for (FCivilizationHandle O : Known)
				{
					const FPersonHandle K = World.GetKingOf(O);
					const float Op = XWDiplomacy::GetOpinion(World, CivH, O);
					if (O != CivH && K.IsSet() && Op < Worst) { Worst = Op; Pick = K; }
				}
			}
			if (!Pick.IsSet()) { return false; }
			G.Target = FNetNode::Of(Pick);
			return true;
		}
		case EOracleKind::Still:
			return true;
		case EOracleKind::Support:   // 扶持某神：清醒度最高、还不是古神、信它的国对本国关系最好的那位（犹格要盟友，L5c）
		{
			FGodHandle Pick;
			float Best = -1.0f;
			World.GetGods().ForEachGod([&](FGodHandle H, const FGod& Gd)
			{
				if (H == God || Gd.bIsPlayerGod || !Gd.IsAlive() || Gd.State == EGodState::Elder) { return; }
				const float Opinion = Gd.PrimaryBeliever.IsSet() ? XWDiplomacy::GetOpinion(World, Gd.PrimaryBeliever, CivH) : 0.0f;
				const float Score = Gd.GetLucidity() * 100.0f + Opinion;
				if (Score > Best) { Best = Score; Pick = H; }
			});
			const FGod* Target = World.GetGods().Find(Pick);
			if (!Target) { return false; }
			G.Target = FNetNode::Of(Pick);
			G.Base = Target->Reason;
			G.Goal = Target->Reason + 50.0f * Tier * S;
			return true;
		}
		case EOracleKind::Reconcile:   // 调和（节制，L8c5t）：本国互相仇恨或怨恨最深的一对（两边取小的那个最大），都到 ReconcileFeud
		{
			const FOracleParams& P = Params();
			FPersonHandle A, B;
			float Best = P.ReconcileFeud - 1.0f;
			for (FPersonHandle H : Civ->People)
			{
				const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
				if (!Book) { continue; }
				for (const FRelationTie& T : Book->Ties)
				{
					const FPersonHandle O = T.Target.AsPerson();
					const FPerson* OP = World.GetEntities().FindPerson(O);
					if (!OP || OP->IsMonster() || OP->Civilization != CivH || !(H < O)) { continue; }
					const float Mine = FMath::Max(T.Get(HatredKind), T.Get(ResentmentKind));
					const float Theirs = FMath::Max(XWNetwork::Get(World, FNetNode::Of(O), HatredKind, FNetNode::Of(H)), XWNetwork::Get(World, FNetNode::Of(O), ResentmentKind, FNetNode::Of(H)));
					if (FMath::Min(Mine, Theirs) > Best) { Best = FMath::Min(Mine, Theirs); A = H; B = O; }
				}
			}
			if (!A.IsSet()) { return false; }
			G.Target = FNetNode::Of(A);
			G.People.Add(B);
			G.Goal = 1;
			return true;
		}
		case EOracleKind::Spare:
		{
			FPersonHandle Pick;
			float Best = -1.0f;
			const FPersonHandle King = World.GetKingOf(CivH);
			for (FPersonHandle H : Civ->People)   // 本国理性最多的那个（最像会被献上的人），王除外
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && !P->IsMonster() && H != King && !P->bProtagonist && P->ReasonCapacity > Best) { Best = P->ReasonCapacity; Pick = H; }
			}
			if (!Pick.IsSet()) { return false; }
			G.Target = FNetNode::Of(Pick);
			return true;
		}
		default:
			return false;
		}
	}

	/** 这一条现在的读数（扩张的城数、传教的人数……）；事件计数类读 Count */
	float Measure(const FXWWorld& World, const FOracleSeat& Seat, const FOracleGoal& G)
	{
		const FOracleTemplate* Def = XWOracles::Find(G.Template);
		if (!Def) { return 0.0f; }
		const FCivilizationHandle CivH = CivOfSeat(World, Seat);
		switch (Def->Kind)
		{
		case EOracleKind::Expand:
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(CivH, Cities);
			return Cities.Num();
		}
		case EOracleKind::Preach:
		{
			const FCity* City = World.GetCities().Find(G.Target.AsCity());
			if (!City) { return 0.0f; }
			int32 N = 0;
			for (FPersonHandle P : City->Citizens) { const FPerson* Q = World.GetEntities().FindPerson(P); if (Q && Q->MainGod == G.God) { ++N; } }
			return N;
		}
		case EOracleKind::Cultivate: return RankIndex(World, G.Target.AsPerson());
		case EOracleKind::Diplomacy: return XWDiplomacy::GetOpinion(World, G.Target.AsCivilization(), CivH);
		case EOracleKind::Explore:
		{
			const FCivilizationKnowledge* Know = World.GetKnowledge(CivH);
			return Know && Know->IsExplored(G.TargetTile) ? 1.0f : 0.0f;
		}
		case EOracleKind::Worship: return CountTowardAtLeast(World, G.Target.AsPerson(), RespectKind, XWParams::Get<FOracleParams>().WorshipLine);
		case EOracleKind::Dread: return CountTowardAtLeast(World, G.Target.AsPerson(), FearKind, XWParams::Get<FOracleParams>().DreadLine);
		case EOracleKind::Transgression: return G.Seen.Num();
		case EOracleKind::Support: { const FGod* Gd = World.GetGods().Find(G.Target.AsGod()); return Gd ? Gd->Reason : 0.0f; }
		case EOracleKind::Reconcile:   // 两边对对方的仇恨、怨恨都降到 ReconcileLine 以下
		{
			if (G.People.Num() == 0) { return 0.0f; }
			const FNetNode A = G.Target, B = FNetNode::Of(G.People[0]);
			const float Line = Params().ReconcileLine;
			const float Worst = FMath::Max(FMath::Max(XWNetwork::Get(World, A, HatredKind, B), XWNetwork::Get(World, A, ResentmentKind, B)), FMath::Max(XWNetwork::Get(World, B, HatredKind, A), XWNetwork::Get(World, B, ResentmentKind, A)));
			return Worst < Line ? 1.0f : 0.0f;
		}
		case EOracleKind::Obsession:   // 执念（L7b）：他暗恋着谁、嫉妒到线，或对谁的情欲到 60（L6-8）
		{
			const float ObsessionLust = XWParams::Get<FOracleParams>().ObsessionLustLine;
			const FPersonHandle T = G.Target.AsPerson();
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(T));
			if (!Book) { return 0.0f; }
			for (const FRelationTie& Tie : Book->Ties)
			{
				const FPersonHandle O = Tie.Target.AsPerson();
				if (O.IsSet() && (XWRomance::HasCrush(World, T, O) || XWRomance::IsJealousEnough(World, T, O) || Tie.Get(TEXT("Lust")) >= ObsessionLust)) { return 1.0f; }   // 情欲到 60 也算（L6-8）
			}
			return 0.0f;
		}
		default: return G.Count;
		}
	}

	/** 到期算办成的那几种（守住了、静住了、没献他） */
	bool HoldsUntilDeadline(EOracleKind Kind) { return Kind == EOracleKind::Guard || Kind == EOracleKind::Still || Kind == EOracleKind::Spare; }

	EOracleKind KindOf(const FOracleGoal& G) { const FOracleTemplate* D = XWOracles::Find(G.Template); return D ? D->Kind : EOracleKind::Num; }

	/** 一半办成了没有（守护类：还没破、到期了） */
	bool GoalDone(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task, const FOracleGoal& G)
	{
		const EOracleKind Kind = KindOf(G);
		if (HoldsUntilDeadline(Kind)) { return !G.bBroken && World.GetCurrentTurn() >= Task.Deadline; }
		if (Kind == EOracleKind::Seek) { return G.Count > 0; }
		return Measure(World, Seat, G) >= G.Goal - KINDA_SMALL_NUMBER;
	}

	/** 已经办不成了（目标没了、守的城丢了……） */
	bool GoalLost(const FXWWorld& World, const FOracleSeat& Seat, const FOracleGoal& G)
	{
		const EOracleKind Kind = KindOf(G);
		if (G.bBroken) { return true; }
		switch (Kind)
		{
		case EOracleKind::Cultivate: return !World.GetEntities().FindPerson(G.Target.AsPerson());
		case EOracleKind::Seek: return G.Count == 0 && (G.Finder.IsSet() ? !World.GetEntities().FindPerson(G.Finder) : !World.GetEntities().FindPerson(G.Target.AsPerson()));
		case EOracleKind::Preach:
		{
			const FCity* City = World.GetCities().Find(G.Target.AsCity());
			return !City || City->Civilization != CivOfSeat(World, Seat);
		}
		case EOracleKind::Diplomacy: return !World.GetEntities().FindCivilization(G.Target.AsCivilization());
		case EOracleKind::Reconcile: return !World.GetEntities().FindPerson(G.Target.AsPerson()) || G.People.Num() == 0 || !World.GetEntities().FindPerson(G.People[0]);
		default: return false;
		}
	}

	float GoalProgress(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task, const FOracleGoal& G)
	{
		const EOracleKind Kind = KindOf(G);
		if (HoldsUntilDeadline(Kind))
		{
			const int32 Total = FMath::Max(1, Task.Deadline - Task.DealtTurn);
			return G.bBroken ? 0.0f : FMath::Clamp((float)(World.GetCurrentTurn() - Task.DealtTurn) / Total, 0.0f, 1.0f);
		}
		if (Kind == EOracleKind::Seek) { return G.Count > 0 ? 1.0f : G.Finder.IsSet() ? 0.5f : 0.0f; }
		const float Span = FMath::Max(KINDA_SMALL_NUMBER, G.Goal - G.Base);
		return FMath::Clamp((Measure(World, Seat, G) - G.Base) / Span, 0.0f, 1.0f);
	}

	// --- 抽三条 -------------------------------------------------------------------

	int32 TierFor(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTemplate& Def)
	{
		const int32 ByRank = 1 + FMath::Min(3, RankIndex(World, HeadOfSeat(World, Seat)));   // 凡人 1 · 信徒 2 · 司祭 3 · 主教起 4
		return FMath::Clamp(ByRank, Def.TierMin, Def.TierMax);
	}

	/** 这位神能下哪些模板（这条线；附加池只给它自己） */
	void Candidates(const FXWWorld& World, const FOracleSeat& Seat, FGodHandle God, EOracleLine Line, EOracleSource Source, TArray<const FOracleTemplate*>& Out, TArray<float>& Weights)
	{
		const FName Pathway = PathwayOf(World, God);
		TArray<FName> Desires;
		DesiresOf(World, God, Desires);
		for (const FOracleTemplate& D : GetAll())
		{
			if (D.Line != Line || D.Source != Source) { continue; }
			if (D.Gods.Num() > 0 && !D.Gods.Contains(Pathway) && Source == EOracleSource::God) { continue; }
			if (Line == EOracleLine::Side && Source == EOracleSource::God && D.Gods.Num() == 0 && !Desires.Contains(D.Desire)) { continue; }   // 支线：只出它所爱的
			if (Seat.IsPerson() && (D.Kind == EOracleKind::Expand || D.Kind == EOracleKind::Diplomacy || D.Kind == EOracleKind::Still)) { continue; }   // 神选个人办不了国家的事
			float W = D.Weight;
			if (Line == EOracleLine::Main && (int32)D.Kind <= (int32)EOracleKind::Seek) { W *= GetGodWeight(Pathway, D.Kind); }
			if (W <= 0.0f) { continue; }
			Out.Add(&D);
			Weights.Add(W);
		}
	}

	const FOracleTemplate* PickWeighted(FXWWorld& World, TArray<const FOracleTemplate*>& Pool, TArray<float>& Weights)
	{
		float Sum = 0.0f;
		for (float W : Weights) { Sum += W; }
		if (Pool.Num() == 0 || Sum <= 0.0f) { return nullptr; }
		float Roll = Rand(World).FRand() * Sum;
		int32 Pick = Pool.Num() - 1;
		for (int32 I = 0; I < Pool.Num(); ++I) { Roll -= Weights[I]; if (Roll < 0.0f) { Pick = I; break; } }
		const FOracleTemplate* Def = Pool[Pick];
		Pool.RemoveAt(Pick);
		Weights.RemoveAt(Pick);
		return Def;
	}

	bool MakeTask(FXWWorld& World, const FOracleSeat& Seat, FGodHandle God, const FOracleTemplate& Def, EOracleLine Line, FOracleTask& Out)
	{
		Out = FOracleTask();
		Out.Line = Line;
		Out.Source = Def.Source;
		Out.Tier = TierFor(World, Seat, Def);
		if (!Prepare(World, Seat, God, Def, Out.Tier, Out.First)) { return false; }
		return true;
	}

	/** 被两位非死敌的神都注视到神选线的那位神（双神神谕的第二位；没有返回空） */
	FGodHandle SecondGodFor(const FXWWorld& World, const FOracleSeat& Seat)
	{
		if (!Seat.IsPerson()) { return FGodHandle(); }
		const FNetNode Me = Seat.Receiver;
		FGodHandle Best;
		float BestGaze = Params().ChosenGazeMin;
		World.GetGods().ForEachGod([&](FGodHandle H, const FGod& G)
		{
			if (H == Seat.God || !G.IsAlive() || AreEnemies(World, H, Seat.God)) { return; }
			const float V = XWNetwork::Get(World, FNetNode::Of(H), GazeKind, Me);
			if (V >= BestGaze) { BestGaze = V; Best = H; }
		});
		return Best;
	}

	void Deal3(FXWWorld& World, FOracleSeat& Seat, EOracleLine Line)
	{
		const FOracleParams& P = Params();
		TArray<const FOracleTemplate*> Pool;
		TArray<float> Weights;
		Candidates(World, Seat, Seat.God, Line, EOracleSource::God, Pool, Weights);
		Seat.Choices.Reset();
		Seat.ChoiceLine = Line;
		Seat.ChoicesTurn = World.GetCurrentTurn();
		int32 Tries = 0;
		while (Seat.Choices.Num() < 3 && Pool.Num() > 0 && Tries++ < 20)
		{
			const FOracleTemplate* Def = PickWeighted(World, Pool, Weights);
			FOracleTask Task;
			if (Def && MakeTask(World, Seat, Seat.God, *Def, Line, Task)) { Seat.Choices.Add(MoveTemp(Task)); }
		}
		if (Line != EOracleLine::Side || Seat.Choices.Num() == 0) { return; }
		FRandomStream& R = Rand(World);
		const int32 Slot = R.RandRange(0, Seat.Choices.Num() - 1);
		// 双神神谕：第二位神按它所爱的再出一条，两条合起来
		if (const FGodHandle Second = SecondGodFor(World, Seat); Second.IsSet() && R.FRand() * 100.0f < P.DualChance)
		{
			TArray<const FOracleTemplate*> Pool2;
			TArray<float> Weights2;
			Candidates(World, Seat, Second, Line, EOracleSource::God, Pool2, Weights2);
			const FOracleTemplate* Def2 = PickWeighted(World, Pool2, Weights2);
			FOracleGoal G2;
			if (Def2 && Def2->Kind != KindOf(Seat.Choices[Slot].First) && Prepare(World, Seat, Second, *Def2, Seat.Choices[Slot].Tier, G2)) { Seat.Choices[Slot].Second = MoveTemp(G2); }
			return;
		}
		// 奈亚的假神谕（冒充这位神）、亚当的请求（只给主角）：顶掉一条
		const bool bProtagonistSeat = !Seat.IsPerson() && World.IsPlayerControlled(Seat.Receiver.AsCivilization());
		const float Roll = R.FRand() * 100.0f;
		const EOracleSource Source = Roll < P.FakeChance ? EOracleSource::Fake : bProtagonistSeat && Roll < P.FakeChance + P.AdamChance ? EOracleSource::Adam : EOracleSource::God;
		if (Source == EOracleSource::God) { return; }
		TArray<const FOracleTemplate*> Pool3;
		TArray<float> Weights3;
		Candidates(World, Seat, Seat.God, EOracleLine::Side, Source, Pool3, Weights3);
		const FOracleTemplate* Def3 = PickWeighted(World, Pool3, Weights3);
		FOracleTask Task;
		if (Def3 && MakeTask(World, Seat, Seat.God, *Def3, EOracleLine::Side, Task)) { Seat.Choices[Slot] = MoveTemp(Task); }
	}

	// --- 记一笔 -----------------------------------------------------------------

	/** 编年史：只记文明座（神选的神谕只有他和神知道）；Count 主线 = 档位（名分按它加减），支线 0 */
	void Note(FXWWorld& World, EChronicleKind Kind, const FOracleSeat& Seat, const FOracleTask& Task, const FString& Other)
	{
		if (Seat.IsPerson()) { return; }
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Civ = Seat.Receiver.AsCivilization();
		Entry.God = Seat.God;
		Entry.SubjectName = Task.Source == EOracleSource::Adam ? XWText::Str(TEXT("Oracle.Adam")) : GodName(World, Seat.God);
		Entry.OtherName = Other;
		Entry.Id = Task.First.Template;
		Entry.Count = Task.Line == EOracleLine::Main ? Task.Tier : 0;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	FString TemplateName(const FOracleGoal& G)
	{
		if (G.Template == TEXT("Displeasure")) { return XWText::Str(TEXT("Oracle.Displeasure")); }   // 神的不满满了的反噬（不是哪一条神谕）
		const FOracleTemplate* D = XWOracles::Find(G.Template);
		return D ? D->Name : G.Template.ToString();
	}

	/** 一座城的人对一位神：信仰度、敬畏、恐惧各加多少（神迹与神谕的分量，第一版落地 L5c） */
	void CityTowardGod(FXWWorld& World, FCityHandle CityHandle, FGodHandle God, float Faith, float Awe, float Dread, FName Reason)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !God.IsSet()) { return; }
		const TArray<FPersonHandle> Citizens = City->Citizens;   // 市民序：确定
		for (FPersonHandle H : Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			if (Awe != 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Awe"), FNetNode::Of(God), Awe, Reason); }
			if (Dread != 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Dread"), FNetNode::Of(God), Dread, Reason); }
			if (Faith != 0.0f) { XWStances::AddFaith(World, H, God, Faith, Reason); }   // 最后加：可能改信
		}
	}

	/** 这一座属于哪国（长跑的覆盖表按国分，L8c1-4） */
	int32 DiagCivOf(const FXWWorld& World, const FOracleSeat& Seat)
	{
		if (!Seat.IsPerson()) { return Seat.Receiver.AsCivilization().IsSet() ? Seat.Receiver.AsCivilization().Index : INDEX_NONE; }
		const FPerson* P = World.GetEntities().FindPerson(Seat.Receiver.AsPerson());
		return P && P->Civilization.IsSet() ? P->Civilization.Index : INDEX_NONE;
	}

	/** 这一座落在哪座城：文明座是首都，神选座是他所在的城 */
	FCityHandle CityOfSeat(const FXWWorld& World, const FOracleSeat& Seat)
	{
		return Seat.IsPerson() ? World.GetCities().GetCityOf(Seat.Receiver.AsPerson()) : World.GetCities().GetCapitalOf(Seat.Receiver.AsCivilization());
	}

	// --- 奖励 -------------------------------------------------------------------

	/** 这位神今年还能从自己身上给出去多少神性（和神的恩赐共用一份年度额度，2026-10-26） */
	float GiftBudget(FXWWorld& World, FGodHandle God) { return XWDivinityFlow::GetGiftBudget(World, God); }

	EAppeasementTier ItemTier(int32 Tier, EErrandGrade Grade)
	{
		static const int32 Offset[(int32)EErrandGrade::Num] = { -1, 0, 1, 2 };
		return (EAppeasementTier)FMath::Clamp(Tier + Offset[(int32)Grade], 0, (int32)EAppeasementTier::Mythic);
	}

	/** 按评价抽奖，进接的人的持有（文明座：首都国库；神选：他自己）；返回写成一句的奖励 */
	FString GiveRewards(FXWWorld& World, const FOracleSeat& Seat, FOracleTask& Task, FGodHandle God, EErrandGrade Grade)
	{
		const FOracleParams& P = Params();
		const FCivilizationHandle CivH = CivOfSeat(World, Seat);
		FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ || Task.Source == EOracleSource::Fake) { return XWText::Str(TEXT("Oracle.NoReward")); }   // 假神谕：什么都没有
		const FPersonHandle Me = Seat.IsPerson() ? Seat.Receiver.AsPerson() : FPersonHandle();
		const FHolder Holder = Me.IsSet() ? FHolder::OfPerson(Me) : FHolder::Treasury(CivH);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
		const FItemLocation Where = Me.IsSet() ? FItemLocation::HeldBy(Me) : FItemLocation::InCity(Capital);
		int32 Rolls = Grade == EErrandGrade::Perfect ? P.RollsPerfect : Grade == EErrandGrade::High ? P.RollsHigh : Grade == EErrandGrade::Medium ? P.RollsMedium : P.RollsCommon;
		// 加成：每 +100% 多抽一次，零头按几率（教义「回归」、长老之礼……挂这个）
		const float Extra = XWModifiers::Get(World, FModifierTarget::OfCiv(CivH), TEXT("OracleRewardPct")).Percent / 100.0f;
		Rolls += FMath::FloorToInt(Extra);
		if (Rand(World).FRand() < FMath::Frac(Extra)) { ++Rolls; }

		TArray<FString> Parts;
		for (int32 Roll = 0; Roll < Rolls; ++Roll)
		{
			const bool bCanDivinity = GiftBudget(World, God) >= P.DivinityPerTier * Task.Tier;
			const FRewardPoolRow* Row = XWErrands::DrawReward(World, { OracleRewardTag }, Grade, [bCanDivinity, &Task](const FRewardPoolRow& R)
			{
				if (R.Item.IsNone() && R.Yield == EYieldType::Divinity) { return bCanDivinity; }
				return Task.Source != EOracleSource::Adam || R.Yield != EYieldType::Divinity;   // 亚当不是神，给不了神性
			});
			if (!Row) { continue; }
			if (Row->Item == TEXT("Appeasement"))
			{
				const TArray<FAppeasementKindDef>& Kinds = XWAppeasementKinds::GetAll();
				if (Kinds.Num() == 0 || (!Me.IsSet() && !Capital.IsSet())) { continue; }
				const EAppeasementTier Tier = ItemTier(Task.Tier, Grade);
				FItemInstance Item = XWAppeasement::MakeAtTier(Kinds[Rand(World).RandRange(0, Kinds.Num() - 1)].Id, Tier);
				Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);   // 凝固的理性从犹格池划（守恒）
				Task.RewardItems.Add(XWItems::PlaceInstance(World, MoveTemp(Item), Where));
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardAppeasement"), TEXT("Tier"), FText::FromString(GetAppeasementTierName(Tier))));
			}
			else if (Row->Item == TEXT("Equipment"))
			{
				const EAppeasementTier Tier = ItemTier(Task.Tier, Grade);
				const FItemHandle Made = XWCrafting::MakeGift(World, CivH, Tier, Where);
				if (!Made.IsSet()) { continue; }
				Task.RewardItems.Add(Made);
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardEquipment"), TEXT("Name"), FText::FromString(XWItems::Describe(World, Made))));
			}
			else if (Row->Item == TEXT("Research"))
			{
				const FProgressTreeSet& Trees = World.GetTrees();
				const float Push = P.ResearchPerTier * Task.Tier;
				for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
				{
					const FName Node = Civ->Progress.GetCurrentResearch((EProgressTree)Tree);
					const FProgressNode* Def = Node.IsNone() ? nullptr : Trees.FindNode(Node);
					if (!Def) { continue; }
					const float Cost = XWStarDraw::GetCost(World, CivH, *Def);
					float& Invested = Civ->Progress.Invested.FindOrAdd(Node);
					Invested = FMath::Min(Cost, Invested + Cost * Push);   // 推满了等下一次投燃料时研完
				}
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardResearch"), TEXT("Percent"), XWText::Num(Push * 100.0f)));
			}
			else if (Row->Yield == EYieldType::Divinity)   // 神性从这位神身上扣（L5a）
			{
				FGod* G = World.GetGods().Find(God);
				const float Amount = P.DivinityPerTier * Task.Tier;
				if (!G) { continue; }
				if (!G->bIsPlayerGod) { G->Divinity -= Amount; XWDivinityFlow::NoteGiven(World, God, Amount); }
				XWHoldings::Earn(World, Holder, EYieldType::Divinity, Amount, TEXT("Oracle"));
				Task.RewardDivinity += Amount;
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardDivinity"), TEXT("Amount"), XWText::Num(Amount)));
			}
			else
			{
				XWHoldings::Earn(World, Holder, Row->Yield, Row->Amount * Task.Tier, TEXT("Oracle"));
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardYield"), TEXT("Amount"), XWText::Num(Row->Amount * Task.Tier), TEXT("Yield"), FText::FromString(GetYieldName(Row->Yield))));
			}
		}
		return Parts.Num() > 0 ? FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("Oracle.NoReward"));
	}

	/** 小队（差事的人）；没派差事、神选座：头一个人 */
	void SquadOf(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task, TArray<FPersonHandle>& Out)
	{
		if (const FErrand* E = XWErrands::Find(World, Task.Errand))
		{
			Out.Add(E->Leader);
			Out.Append(E->Members);
		}
		else if (Seat.IsPerson()) { Out.Add(Seat.Receiver.AsPerson()); }
	}

	/** 评价：派了差事照差事骨架（剩余期限、没人倒下、没败露）；没派的只看剩余期限（神选自己办的再看他没倒下） */
	const FOracleArcanaDef* ArcanaOf(const FOracleGoal& G) { const FOracleTemplate* D = XWOracles::Find(G.Template); return D ? XWOracles::FindArcana(D->Arcana) : nullptr; }

	/** 认的花色的点数够了（档位 × SuitPipsPerTier；不认花色的牌不算） */
	bool SuitPipsFull(const FOracleTask& Task)
	{
		const FOracleArcanaDef* A = ArcanaOf(Task.First);
		return A && A->Suits.Num() > 0 && Task.SuitPips >= Task.Tier * Params().SuitPipsPerTier;
	}

	EErrandGrade GradeOf(FXWWorld& World, const FOracleSeat& Seat, FOracleTask& Task)
	{
		if (Task.Errand != INDEX_NONE)
		{
			if (FErrand* E = World.Errands.List.FindByPredicate([&Task](const FErrand& X) { return X.Id == Task.Errand; }); E && E->Status == EErrandStatus::Active)
			{
				E->Deadline = FMath::Max(E->Deadline, Task.Deadline);
				XWErrands::Finish(World, Task.Errand, true);
			}
			if (const FErrand* E = XWErrands::Find(World, Task.Errand); E && E->Status == EErrandStatus::Succeeded)   // 差事的评价；用对了花色再 +1 档（L8c5t）
			{
				return (EErrandGrade)FMath::Clamp((int32)E->Grade + (SuitPipsFull(Task) ? 1 : 0), 0, (int32)EErrandGrade::Num - 1);
			}
		}
		const int32 Total = FMath::Max(1, Task.Deadline - Task.DealtTurn);
		const float Left = (float)(Task.Deadline - World.GetCurrentTurn()) / Total;
		int32 Score = Left >= XWParams::Get<FErrandParams>().EvalTurnsLeftShare ? 1 : 0;
		if (Seat.IsPerson())
		{
			const FPerson* Me = World.GetEntities().FindPerson(Seat.Receiver.AsPerson());
			if (Me && !Me->IsIncapacitated()) { ++Score; }
		}
		if (SuitPipsFull(Task)) { ++Score; }   // 用对了花色（L8c5t）
		return (EErrandGrade)FMath::Clamp(Score, 0, (int32)EErrandGrade::Num - 1);
	}

	void AddDispleasure(FXWWorld& World, const FOracleSeat& Seat, FGodHandle God, float Amount, FName Reason)
	{
		if (Amount == 0.0f) { return; }
		const FName Kind = Seat.IsPerson() ? DispleasureKind : DispleasureCivKind;
		XWNetwork::Add(World, FNetNode::Of(God), Kind, Seat.Receiver, Amount, Reason);
	}

	// --- 反噬 -------------------------------------------------------------------

	/** 落一次反噬（等级 0 只警告）。罚什么看那条神谕的种类：献上 → 死人；打击 → 巢穴袭击；传教 → 信徒改信对头；其余 → 小队掉神性 + 首都减产一年 */
	void Backlash(FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task, int32 Level)
	{
		const FOracleParams& P = Params();
		const FCivilizationHandle CivH = CivOfSeat(World, Seat);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ) { return; }
		FString What;
		const EOracleKind Kind = KindOf(Task.First);
		if (Level <= 0)
		{
			What = XWText::Str(TEXT("Oracle.WarningOnly"));
		}
		else if (Seat.IsPerson())   // 神选：罚在他自己身上
		{
			if (FPerson* Me = World.GetEntities().FindPerson(Seat.Receiver.AsPerson()))
			{
				const float Lost = FMath::Min(Me->BoundReason, Me->GetDivinityCeiling() * P.FailDivinityPerTier * Level);
				Me->BoundReason -= Lost;
				Me->WoundedTroops += Lost;
				What = XWText::Fmt(TEXT("Oracle.BacklashSelf"), TEXT("Amount"), XWText::Num(Lost));
			}
		}
		else
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(CivH, Cities);
			const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
			if (Kind == EOracleKind::Offer)   // 人口最多的城死人（王、主角不算）
			{
				FCityHandle Pick;
				int32 Most = 0;
				for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H); City && City->GetPopulation() > Most) { Most = City->GetPopulation(); Pick = H; } }
				const FCity* City = World.GetCities().Find(Pick);
				int32 Dead = 0;
				if (City)
				{
					const FString CityName = City->Name;
					const FPersonHandle King = World.GetKingOf(CivH);
					TArray<FPersonHandle> Pool;
					for (FPersonHandle H : City->Citizens) { const FPerson* Q = World.GetEntities().FindPerson(H); if (Q && H != King && !Q->bProtagonist) { Pool.Add(H); } }
					for (int32 I = 0; I < P.DeathsPerLevel * Level && Pool.Num() > 0; ++I)
					{
						const int32 K = Rand(World).RandRange(0, Pool.Num() - 1);
						if (World.KillPerson(Pool[K], FPersonHandle(), TEXT("Backlash"))) { ++Dead; }
						Pool.RemoveAt(K);
					}
					What = XWText::Fmt(TEXT("Oracle.Deaths"), TEXT("City"), FText::FromString(CityName), TEXT("Count"), XWText::Int(Dead));
				}
				else { What = XWText::Str(TEXT("Oracle.NoCityToPunish")); }
			}
			else if (Kind == EOracleKind::Strike)   // 附近的巢穴多刷怪来袭
			{
				int32 Nests = 0, Spawned = 0;
				for (int32 N = 0; N < World.MonsterNests.Num(); ++N)
				{
					FCityHandle Target;
					int32 Best = MAX_int32;
					for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H)) { const int32 D = World.GetGrid().GetDistance(City->CenterTile, World.MonsterNests[N].Tile); if (D < Best) { Best = D; Target = H; } } }
					if (Best > P.NestRange || !Target.IsSet()) { continue; }
					Spawned += XWMonsters::ForceRaid(World, N, Target, P.RaidersPerLevel * Level);
					++Nests;
				}
				What = Nests > 0 ? XWText::Fmt(TEXT("Oracle.Raid"), TEXT("Nests"), XWText::Int(Nests), TEXT("Count"), XWText::Int(Spawned)) : XWText::Str(TEXT("Oracle.NoNest"));
			}
			else if (Kind == EOracleKind::Preach)   // 信徒改信对头
			{
				const FGodHandle Rival = RivalOf(World, Seat.God);
				int32 Converted = 0;
				for (FPersonHandle H : Civ->People)
				{
					if (!Rival.IsSet() || Converted >= P.ConvertsPerLevel * Level) { break; }
					const FPerson* Q = World.GetEntities().FindPerson(H);
					if (!Q || Q->MainGod != Seat.God || H == World.GetKingOf(CivH)) { continue; }
					XWStances::SetBelief(World, H, Rival, TEXT("Backlash"));
					++Converted;
				}
				What = Rival.IsSet() ? XWText::Fmt(TEXT("Oracle.Converted"), TEXT("Count"), XWText::Int(Converted), TEXT("God"), FText::FromString(GodName(World, Rival))) : XWText::Str(TEXT("Oracle.NoHeretic"));
			}
			else   // 小队掉神性 + 首都减产一年
			{
				TArray<FPersonHandle> Squad;
				SquadOf(World, Seat, Task, Squad);
				for (FPersonHandle H : Squad)
				{
					if (FPerson* Q = World.GetEntities().FindPerson(H))
					{
						const float Lost = FMath::Min(Q->BoundReason, Q->GetDivinityCeiling() * P.FailDivinityPerTier * Level);
						Q->BoundReason -= Lost;
						Q->WoundedTroops += Lost;
					}
				}
				if (Capital.IsSet())
				{
					FOracleBlight& B = World.Oracles.Blights.FindOrAdd(Capital);
					B.Until = World.GetCurrentTurn() + XWParams::Get<FAgingParams>().TurnsPerYear;
					B.Percent = P.BlightPercentPerLevel * Level;
				}
				What = XWText::Fmt(TEXT("Oracle.Blight"), TEXT("Percent"), XWText::Num(P.BlightPercentPerLevel * Level));
			}
			XWAuthority::AddLegitimacy(World, CivH, -XWParams::Get<FAuthorityParams>().LegitimacyOmen, TEXT("Omen"));   // 凶兆（神罚）
		}
		if (Level > 0) { CityTowardGod(World, CityOfSeat(World, Seat), Seat.God, 0.0f, 0.0f, World.FaithParams.BacklashDread, TEXT("Backlash")); }   // 对神的恐惧（L5c）
		const FString Other = XWText::Fmt(TEXT("Oracle.BacklashNote"), TEXT("Card"), FText::FromString(TemplateName(Task.First)), TEXT("What"), FText::FromString(What));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s backlash level %d on %s: %s"), *GodName(World, Seat.God), Level, *XWNetwork::GetNodeName(World, Seat.Receiver), *What);
		if (!Seat.IsPerson())   // 编年史的 Count = 等级（名分按办成、到期的 Count 算，反噬不加减）
		{
			FChronicleEntry Entry;
			Entry.Kind = EChronicleKind::OracleBacklash;
			Entry.Civ = CivH;
			Entry.God = Seat.God;
			Entry.SubjectName = GodName(World, Seat.God);
			Entry.OtherName = Other;
			Entry.Id = Task.First.Template;
			Entry.Count = FMath::Max(0, Level);
			XWChronicle::Note(World, MoveTemp(Entry));
		}
	}

	int32 LevelFor(const FOracleSeat& Seat) { return FMath::Min(Params().MaxLevel, Seat.Defiance - 1); }


	// --- 结算 -------------------------------------------------------------------

	void ClearLine(FXWWorld& World, FOracleSeat& Seat, EOracleLine Line)
	{
		const FOracleParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		if (Line == EOracleLine::Main) { Seat.Main = FOracleTask(); Seat.NextMain = Turn + P.MainGap; }
		else { Seat.Side = FOracleTask(); Seat.NextSide = Turn + Rand(World).RandRange(P.SideGapMin, P.SideGapMax); }
	}

	FOracleTask& TaskOf(FOracleSeat& Seat, EOracleLine Line) { return Line == EOracleLine::Main ? Seat.Main : Seat.Side; }

	/** 办成：评价、抽奖（双神两边各抽）、小队的注视、名分（编年史）、主线背离 −1 */
	void Succeed(FXWWorld& World, FOracleSeat& Seat, EOracleLine Line, EErrandGrade* ForceGrade = nullptr)
	{
		FOracleTask& Task = TaskOf(Seat, Line);
		if (!Task.IsSet()) { return; }
		const EErrandGrade Grade = ForceGrade ? *ForceGrade : GradeOf(World, Seat, Task);
		FString Rewards = GiveRewards(World, Seat, Task, Task.First.God, Grade);
		if (Task.IsDual()) { Rewards += XWText::Str(TEXT("Common.ListSep")) + GiveRewards(World, Seat, Task, Task.Second.God, Grade); }
		TArray<FPersonHandle> Squad;
		SquadOf(World, Seat, Task, Squad);
		if (Task.Source == EOracleSource::God)
		{
			for (FPersonHandle H : Squad) { if (World.GetEntities().FindPerson(H)) { XWNetwork::Add(World, FNetNode::Of(Task.First.God), GazeKind, FNetNode::Of(H), Params().SquadGazePerTier * Task.Tier, TEXT("OracleDone")); } }
		}
		if (Task.Source == EOracleSource::God)   // 神迹与神谕（L5c）：那座城的人对这位神信仰度 +、敬畏 +
		{
			CityTowardGod(World, CityOfSeat(World, Seat), Task.First.God, World.FaithParams.OracleDoneFaith, World.FaithParams.OracleDoneAwe, 0.0f, TEXT("OracleDone"));
		}
		if (Task.Source == EOracleSource::Fake)   // 假神谕办成了：被冒充的神反倒不满（打的是它亲近的神）
		{
			AddDispleasure(World, Seat, Task.First.God, Params().DispleasureSideFail, TEXT("FakeOracle"));
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] %s fulfilled %s (%s): %s"), *XWNetwork::GetNodeName(World, Seat.Receiver), *TemplateName(Task.First), GetErrandGradeId(Grade), *Rewards);
		XWDiag::Count(TEXT("OracleFulfilled"), Task.First.Template, DiagCivOf(World, Seat));   // 长跑的覆盖表（L8c1-4）
		Note(World, EChronicleKind::OracleFulfilled, Seat, Task, XWText::Fmt(TEXT("Oracle.Fulfilled"), TEXT("Card"), FText::FromString(TemplateName(Task.First)),
			TEXT("Grade"), XWText::Get(*(FString(TEXT("Enum.EErrandGrade.")) + GetErrandGradeId(Grade))), TEXT("Rewards"), FText::FromString(Rewards)));
		if (Line == EOracleLine::Main) { Seat.Defiance = FMath::Max(0, Seat.Defiance - 1); }
		ClearLine(World, Seat, Line);
	}

	/** 没办成（失败或到期）：主线反噬、小队掉神性、不满；支线只加不满 */
	void Fail(FXWWorld& World, FOracleSeat& Seat, EOracleLine Line)
	{
		const FOracleParams& P = Params();
		FOracleTask Task = TaskOf(Seat, Line);
		if (!Task.IsSet()) { return; }
		if (Task.Errand != INDEX_NONE) { XWErrands::Finish(World, Task.Errand, false); }
		UE_LOG(LogTemp, Log, TEXT("[XW] %s failed %s"), *XWNetwork::GetNodeName(World, Seat.Receiver), *TemplateName(Task.First));
		Note(World, EChronicleKind::OracleExpired, Seat, Task, XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(TemplateName(Task.First))));
		ClearLine(World, Seat, Line);
		if (Task.Source != EOracleSource::God) { return; }   // 假神谕、亚当的请求：没办成不罚
		if (Line == EOracleLine::Side)
		{
			AddDispleasure(World, Seat, Task.First.God, P.DispleasureSideFail, TEXT("OracleSideFailed"));
			return;
		}
		AddDispleasure(World, Seat, Task.First.God, P.DispleasureMainFail, TEXT("OracleFailed"));
		TArray<FPersonHandle> Squad;   // 去办事的人受伤（掉的进伤兵池）
		SquadOf(World, Seat, Task, Squad);
		for (FPersonHandle H : Squad)
		{
			if (FPerson* Q = World.GetEntities().FindPerson(H))
			{
				const float Lost = FMath::Min(Q->BoundReason, Q->GetDivinityCeiling() * P.FailDivinityPerTier * Task.Tier);
				Q->BoundReason -= Lost;
				Q->WoundedTroops += Lost;
			}
		}
		++Seat.Defiance;
		const int32 Level = LevelFor(Seat);
		FOracleSeat Copy = Seat;   // 反噬里会死人、改表：用拷贝传
		Backlash(World, Copy, Task, Level);
	}

	/** 判一条：办成 / 办不成 / 到期 */
	void Judge(FXWWorld& World, FOracleSeat& Seat, EOracleLine Line)
	{
		FOracleTask& Task = TaskOf(Seat, Line);
		if (!Task.IsSet()) { return; }
		const int32 Turn = World.GetCurrentTurn();
		const bool bDone = GoalDone(World, Seat, Task, Task.First) && (!Task.IsDual() || GoalDone(World, Seat, Task, Task.Second));
		if (bDone) { Succeed(World, Seat, Line); return; }
		const bool bLost = GoalLost(World, Seat, Task.First) || (Task.IsDual() && GoalLost(World, Seat, Task.Second));
		if (bLost || Turn > Task.Deadline) { Fail(World, Seat, Line); }
	}

	/** 寻人：找到（本国的人走到他旁边）记下是谁找到的；找到的人进首都就算带回来了 */
	void TrackSeek(FXWWorld& World, const FOracleSeat& Seat, FOracleGoal& G)
	{
		if (KindOf(G) != EOracleKind::Seek || G.Count > 0) { return; }
		if (XWCaptives::GetCaptor(World, G.Target.AsPerson()) == CivOfSeat(World, Seat)) { G.Count = 1; return; }   // 俘获回来也算带回来了（L7b）
		if (!G.Finder.IsSet())
		{
			const FPerson* Target = World.GetEntities().FindPerson(G.Target.AsPerson());
			if (!Target || !Target->IsOnMap()) { return; }
			TArray<FPersonHandle> Walkers;
			SeatWalkers(World, Seat, Walkers);
			for (FPersonHandle H : Walkers)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && World.GetGrid().GetDistance(P->TileIndex, Target->TileIndex) <= 1) { G.Finder = H; break; }
			}
			return;
		}
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivOfSeat(World, Seat));
		if (Capital.IsSet() && World.GetCities().GetCityOf(G.Finder) == Capital) { G.Count = 1; }
	}

	/** 越界：本国（或神选）的人现在站在哪几国的国境里 */
	void TrackBorders(const FXWWorld& World, const FOracleSeat& Seat, FOracleGoal& G)
	{
		if (KindOf(G) != EOracleKind::Transgression) { return; }
		const FCivilizationHandle Own = CivOfSeat(World, Seat);
		TArray<FPersonHandle> Walkers;
		SeatWalkers(World, Seat, Walkers);
		for (FPersonHandle H : Walkers)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCity* Owner = P ? World.GetCities().Find(World.GetCities().GetTileOwner(P->TileIndex)) : nullptr;
			if (Owner && Owner->Civilization.IsSet() && Owner->Civilization != Own) { G.Seen.AddUnique(Owner->Civilization); }
		}
	}

	// --- 神选 -------------------------------------------------------------------

	/** 每位神：注视它最高、到线的人当神选（一个人只当一位神的神选；死敌两边都看中他时两边都算，「被撕扯」） */
	void RefreshChosenNow(FXWWorld& World)
	{
		const float Line = Params().ChosenGazeMin;
		TMap<FPersonHandle, FGodHandle> Taken;
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle God : Gods)
		{
			const FGod* G = GodOf(World, God);
			if (!G || !G->IsAlive()) { continue; }
			FPersonHandle Best;
			float BestGaze = Line;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God)))
			{
				for (const FRelationTie& T : Book->Ties)
				{
					const FPersonHandle H = T.Target.AsPerson();
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || P->IsMonster() || P->bProtagonist) { continue; }
					if (const FGodHandle* Other = Taken.Find(H); Other && !AreEnemies(World, *Other, God)) { continue; }
					const float V = T.Get(GazeKind);
					if (V >= BestGaze) { BestGaze = V; Best = H; }
				}
			}
			// 原来的神选换人了：旧的座关掉
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God)))
			{
				TArray<FPersonHandle> Old;
				for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(ChosenKind) && T.Target.AsPerson() != Best) { Old.Add(T.Target.AsPerson()); } }
				for (FPersonHandle H : Old)
				{
					XWNetwork::SetLabel(World, FNetNode::Of(God), ChosenKind, FNetNode::Of(H), false, TEXT("ChosenChanged"));
					if (FOracleSeat* S = FindSeatMutable(World, FNetNode::Of(H), God)) { S->bClosed = true; }
				}
			}
			if (!Best.IsSet()) { continue; }
			Taken.Add(Best, God);
			if (!XWNetwork::HasLabel(World, FNetNode::Of(God), ChosenKind, FNetNode::Of(Best)))
			{
				XWNetwork::SetLabel(World, FNetNode::Of(God), ChosenKind, FNetNode::Of(Best), true, TEXT("Chosen"));
				UE_LOG(LogTemp, Log, TEXT("[XW] %s chooses %s"), *G->Name, *XWNetwork::GetNodeName(World, FNetNode::Of(Best)));
				FChronicleEntry Entry;   // 编年史「神选」（L8a；他的神谕照旧不进编年史）
				Entry.Kind = EChronicleKind::Chosen;
				Entry.Person = Best;
				Entry.God = God;
				Entry.Civ = World.GetEntities().FindPerson(Best) ? World.GetEntities().FindPerson(Best)->Civilization : FCivilizationHandle();
				Entry.SubjectName = XWNetwork::GetNodeName(World, FNetNode::Of(Best));
				Entry.OtherName = G->Name;
				XWChronicle::Note(World, MoveTemp(Entry));
			}
			EnsureSeat(World, FNetNode::Of(Best), God);
		}
		// 死了的神选：座关掉
		for (FOracleSeat& S : World.Oracles.Seats) { if (!S.bClosed && S.IsPerson() && !World.GetEntities().FindPerson(S.Receiver.AsPerson())) { S.bClosed = true; } }
	}

	/** 交战中的神选：神每回合从自己身上给他补神性（不超过缺口与 `ChosenBattleAid`） */
	void AidChosen(FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		for (const FOracleSeat& S : World.Oracles.Seats)
		{
			if (S.bClosed || !S.IsPerson()) { continue; }
			FPerson* P = World.GetEntities().FindPerson(S.Receiver.AsPerson());
			FGod* G = World.GetGods().Find(S.God);
			if (!P || !G || !G->IsAlive() || P->LastEngagedTurn != Turn || P->IsIncapacitated()) { continue; }
			const float Gap = P->GetDivinityCeiling() - P->BoundReason;
			const float Aid = G->bIsPlayerGod ? 0.0f : FMath::Min3(Gap, Params().ChosenBattleAid, G->Divinity - 1.0f);
			if (Aid <= 0.0f) { continue; }
			P->BoundReason += Aid;
			G->Divinity -= Aid;
		}
	}

	// --- 规则兜底替接的人挑 ---------------------------------------------------------

	/** 三条里挑：文明座挑「现在离完成最近」的；神选挑档位最高的（同档按进度） */
	XWOracles::FRulePicker& Picker() { static XWOracles::FRulePicker P = nullptr; return P; }

	int32 RulePick(const FXWWorld& World, const FOracleSeat& Seat)
	{
		if (Picker()) { const int32 I = Picker()(World, Seat); if (Seat.Choices.IsValidIndex(I)) { return I; } }   // 规则兜底的王按 King.Oracle 挑（L8c5）
		int32 Best = INDEX_NONE;
		float BestScore = -1.0f;
		for (int32 I = 0; I < Seat.Choices.Num(); ++I)
		{
			const FOracleTask& T = Seat.Choices[I];
			const float Score = (Seat.IsPerson() ? T.Tier * 10.0f : 0.0f) + GetProgress(World, Seat, T);
			if (Score > BestScore) { BestScore = Score; Best = I; }
		}
		return Best;
	}

	void Accept(FXWWorld& World, FOracleSeat& Seat, int32 Slot)
	{
		if (!Seat.Choices.IsValidIndex(Slot)) { return; }
		FOracleTask Task = Seat.Choices[Slot];
		const EOracleLine Line = Seat.ChoiceLine;
		Seat.Choices.Reset();
		Task.DealtTurn = World.GetCurrentTurn();
		Task.Deadline = Task.DealtTurn + TurnsForTier(Task.Tier) - 1;
		const FString Words = DescribeTask(World, Seat, Task);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s accepts %s from %s"), *XWNetwork::GetNodeName(World, Seat.Receiver), *TemplateName(Task.First), *GodName(World, Seat.God));
		XWDiag::Count(TEXT("OracleAccepted"), Task.First.Template, DiagCivOf(World, Seat));   // 长跑的覆盖表（L8c1-4）
		Note(World, EChronicleKind::OracleDealt, Seat, Task, Words);
		TaskOf(Seat, Line) = MoveTemp(Task);
	}

	// --- 事件：计数类的进度 -----------------------------------------------------------

	template <typename TFunc>
	void ForEachActiveGoal(FXWWorld& World, TFunc&& Func)
	{
		for (FOracleSeat& S : World.Oracles.Seats)
		{
			if (S.bClosed) { continue; }
			for (FOracleTask* T : { &S.Main, &S.Side })
			{
				if (!T->IsSet()) { continue; }
				Func(S, *T, T->First);
				if (T->IsDual()) { Func(S, *T, T->Second); }
			}
		}
	}

	void OnDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		const FPerson* D = World.GetEntities().FindPerson(Dead);
		if (!D) { return; }
		const FGodHandle DeadGod = D->MainGod;
		ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G)
		{
			switch (KindOf(G))
			{
			case EOracleKind::Slaughter: if (IsSeatPerson(World, S, Slayer)) { ++G.Count; } break;
			case EOracleKind::Strike: if (IsSeatPerson(World, S, Slayer) && DeadGod.IsSet() && FNetNode::Of(DeadGod) == G.Target) { ++G.Count; } break;
			case EOracleKind::Pain: if (G.Target.AsPerson() == Dead || XWKin::IsCloseKin(World, Dead, G.Target.AsPerson())) { ++G.Count; } break;   // 他死了，或他的近亲死了
			case EOracleKind::Guard: if (G.People.Contains(Dead)) { G.bBroken = true; } break;
			case EOracleKind::Despair: if (Dead != G.Target.AsPerson() && World.GetEntities().FindPerson(G.Target.AsPerson()) && XWNetwork::Cares(World, G.Target.AsPerson(), Dead, XWParams::Get<FOracleParams>().CareLine)) { ++G.Count; } break;   // 他在乎的人死了
			default: break;
			}
		});
	}

	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		switch (Event.Kind)
		{
		case EWorldEventKind::MoraleBroke:   // 狂怒：本国的人发狂；疯狂：目标崩溃（L7b）
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G)
			{
				const EOracleKind K = KindOf(G);
				if (K == EOracleKind::Rage && Event.Id == TEXT("Berserk") && IsSeatPerson(World, S, Event.Person)) { ++G.Count; }
				if (K == EOracleKind::Madness && G.Target.AsPerson() == Event.Person) { ++G.Count; }
			});
			break;
		case EWorldEventKind::Downed:   // 痛苦：目标倒下
			ForEachActiveGoal(World, [&](FOracleSeat&, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Pain && G.Target.AsPerson() == Event.Person) { ++G.Count; } });
			break;
		case EWorldEventKind::Married:   // 色欲：结婚、露水情缘、成了恋人（L6-8）
		case EWorldEventKind::Fling:
		case EWorldEventKind::BecameLovers:
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Lust && (IsSeatPerson(World, S, Event.Person) || IsSeatPerson(World, S, Event.Other))) { ++G.Count; } });
			break;
		case EWorldEventKind::Divorced:   // 抛弃：离婚、反目、背誓
		case EWorldEventKind::FellOut:
		case EWorldEventKind::OathBroken:
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Abandon && IsSeatPerson(World, S, Event.Person)) { ++G.Count; } });
			break;
		case EWorldEventKind::TrialDone:   // 解密（L8a）：本国的探索一章出了线索或突破
			if (Event.Count >= 1) { ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Decipher && IsSeatPerson(World, S, Event.Person)) { ++G.Count; } }); }
			break;
		case EWorldEventKind::ImprovementPillaged:   // 毁灭
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Destruction && IsSeatPerson(World, S, Event.Other)) { ++G.Count; } });
			break;
		case EWorldEventKind::CityChangedHands:   // 守护：守的城丢了
			ForEachActiveGoal(World, [&](FOracleSeat&, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Guard && G.Target.AsCity() == Event.City) { G.bBroken = true; } });
			break;
		case EWorldEventKind::Built:   // 静守：本国建成了东西
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G)
			{
				const FCity* City = World.GetCities().Find(Event.City);
				if (KindOf(G) == EOracleKind::Still && City && City->Civilization == CivOfSeat(World, S)) { G.bBroken = true; }
			});
			break;
		case EWorldEventKind::Attacked:   // 静守：本国的人出手打人
			ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Still && IsSeatPerson(World, S, Event.Other)) { G.bBroken = true; } });
			break;
		case EWorldEventKind::EdictIssued:   // 小阿卡纳（L8c5t）：这一国下了认的花色的敕令，手上的神谕记点（神选的座第一版不记）
		{
			if (!Event.Civ.IsSet() || Event.Count < 0 || Event.Count >= (int32)ETarotSuit::Num) { break; }
			const ETarotSuit Suit = (ETarotSuit)Event.Count;   // 敕令那边把花色、点数写在事件里（神谕不回头调敕令）
			const float Pips = Event.Amount;
			for (FOracleSeat& S : World.Oracles.Seats)
			{
				if (S.bClosed || S.IsPerson() || S.Receiver.AsCivilization() != Event.Civ) { continue; }
				for (FOracleTask* T : { &S.Main, &S.Side })
				{
					const FOracleArcanaDef* A = T->IsSet() ? ArcanaOf(T->First) : nullptr;
					if (A && A->Suits.Contains(Suit)) { T->SuitPips += Pips; }
				}
			}
			break;
		}
		case EWorldEventKind::ErrandStarted:   // 敕令「办神谕」派的差事：挂到主角手上的主线
			if (Event.Id == OracleErrandKind)
			{
				const FCivilizationHandle Civ = Event.Civ;
				for (FOracleSeat& S : World.Oracles.Seats)
				{
					if (S.bClosed || S.IsPerson() || S.Receiver.AsCivilization() != Civ || !S.Main.IsSet() || S.Main.Errand != INDEX_NONE) { continue; }
					S.Main.Errand = Event.Count;
					if (FErrand* E = World.Errands.List.FindByPredicate([&Event](const FErrand& X) { return X.Id == Event.Count; })) { E->Deadline = S.Main.Deadline; }
					break;
				}
			}
			break;
		default:
			break;
		}
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr, &OnDeath);

	// --- 欺瞒的败露 ---------------------------------------------------------------

	float DeceiveChance(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FOracleParams& P = Params();
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FGodHandle Yog = World.FindGodOf(Civ);
		int32 Gazed = 0;
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { if (XWNetwork::Get(World, FNetNode::Of(Yog), GazeKind, FNetNode::Of(H)) >= P.DeceiveGazeLine) { ++Gazed; } }
		return P.DeceiveExposeBase * (1.0f + Gazed * P.DeceiveExposePerGazed);
	}

	/** 败露了：反噬升两级、奖励收回、不满、名分 */
	void DeceitExposed(FXWWorld& World, FOracleSeat& Seat, FOracleTask& Task)
	{
		const FOracleParams& P = Params();
		const FCivilizationHandle Civ = CivOfSeat(World, Seat);
		for (FItemHandle H : Task.RewardItems)
		{
			if (World.Items.Find(H)) { XWItems::Destroy(World, H); }   // 销毁时理性回犹格池
		}
		if (Task.RewardDivinity > 0.0f)
		{
			const FHolder Treasury = FHolder::Treasury(Civ);
			XWHoldings::Spend(World, Treasury, EYieldType::Divinity, FMath::Min(Task.RewardDivinity, FMath::Max(0.0f, XWHoldings::Get(World, Treasury, EYieldType::Divinity))), TEXT("OracleRevoked"));
		}
		AddDispleasure(World, Seat, Seat.God, P.DispleasureDeceit, TEXT("OracleDeceit"));
		XWAuthority::AddLegitimacy(World, Civ, -XWParams::Get<FAuthorityParams>().LegitimacyDeceitExposed, TEXT("OracleDeceit"));
		Seat.Defiance += 2;   // 反噬加倍：升两级
		UE_LOG(LogTemp, Log, TEXT("[XW] %s deceit on %s exposed"), *XWNetwork::GetNodeName(World, Seat.Receiver), *TemplateName(Task.First));
		FOracleSeat Copy = Seat;
		Backlash(World, Copy, Task, LevelFor(Seat));
	}

	void TickDeceit(FXWWorld& World, FOracleSeat& Seat)
	{
		const int32 Turn = World.GetCurrentTurn();
		const FCivilizationHandle Civ = CivOfSeat(World, Seat);
		// 拖着：延长的那段里判
		if (Seat.Main.IsSet() && Seat.Main.Deceit == 1 && Turn >= Seat.Main.DeceitFrom && Turn <= Seat.Main.DeceitUntil)
		{
			if (Rand(World).FRand() * 100.0f < DeceiveChance(World, Civ))
			{
				FOracleTask Task = Seat.Main;
				Seat.Main.Deceit = 0;
				Seat.Main.Deadline = FMath::Min(Seat.Main.Deadline, Turn);   // 拖不下去了：当回合到期
				DeceitExposed(World, Seat, Task);
			}
		}
		// 谎报完成：之后几回合里判
		if (Seat.Lie.IsSet())
		{
			if (Turn > Seat.Lie.DeceitUntil) { ++World.Oracles.Deceptions; Seat.Lie = FOracleTask(); return; }   // 瞒过去了
			if (Rand(World).FRand() * 100.0f < DeceiveChance(World, Civ))
			{
				FOracleTask Task = Seat.Lie;
				Seat.Lie = FOracleTask();
				DeceitExposed(World, Seat, Task);
			}
		}
	}

	// --- 献上 -------------------------------------------------------------------

	FGodHandle OfferGod(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ)
	{
		if (C.Id.IsNone()) { return World.FindGodOf(Civ); }
		FGodHandle Found;
		World.GetGods().ForEachGod([&](FGodHandle H, const FGod& G) { if (G.Pathway == C.Id && G.IsAlive()) { Found = H; } });
		return Found;
	}

	FCommandResult Make(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}

	/** 倒下的敌人或怪物旁边（同格或相邻）有本国站着的人 */
	bool OwnPersonBeside(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsOnMap() && !P->IsIncapacitated() && World.GetGrid().GetDistance(P->TileIndex, Tile) <= 1) { return true; }
		}
		return false;
	}

	/** 献上算不算这条神谕要的（档 1~2 物或怪物即可；档 3 起要人；大笔供奉要物品档 ≥ 档位） */
	bool OfferMatches(const FOracleGoal& G, int32 Tier, bool bPerson, bool bMonster, int32 ItemTier)
	{
		const FOracleTemplate* Def = XWOracles::Find(G.Template);
		if (!Def || Def->Kind != EOracleKind::Offer) { return false; }
		if (Def->Scale > 1.0f) { return ItemTier >= Tier; }
		if (Tier >= 3) { return bPerson; }
		return bPerson || bMonster || ItemTier >= 0;
	}

	void NoteOffered(FXWWorld& World, FGodHandle God, FCivilizationHandle Civ, FPersonHandle Victim, bool bPerson, bool bMonster, int32 ItemTier)
	{
		ForEachActiveGoal(World, [&](FOracleSeat& S, FOracleTask& T, FOracleGoal& G)
		{
			if (G.God == God && CivOfSeat(World, S) == Civ && OfferMatches(G, T.Tier, bPerson, bMonster, ItemTier)) { ++G.Count; }
		});
		// 别献他：不管献给谁都算破
		if (Victim.IsSet())
		{
			ForEachActiveGoal(World, [&](FOracleSeat&, FOracleTask&, FOracleGoal& G) { if (KindOf(G) == EOracleKind::Spare && G.Target.AsPerson() == Victim) { G.bBroken = true; } });
		}
	}
}

namespace XWOracles
{

const TArray<FOracleTemplate>& GetAll()
{
	if (!TemplatesLoaded()) { TArray<FString> Errors; LoadTemplates(Errors); XWData::LogErrors(TEXT("Oracles"), Errors); }
	return Templates();
}

void SetRulePicker(FRulePicker P) { Picker() = P; }

const FOracleArcanaDef* FindArcana(FName Id)
{
	return GetArcana().FindByPredicate([Id](const FOracleArcanaDef& D) { return D.Id == Id; });
}

void GetSuitWants(const FXWWorld& World, FCivilizationHandle Civ, TArray<FOracleSuitWant>& Out)
{
	const FOracleSeat* S = FindCivSeat(World, Civ);
	if (!S) { return; }
	for (const FOracleTask* T : { &S->Main, &S->Side })
	{
		const FOracleArcanaDef* A = T->IsSet() ? ArcanaOf(T->First) : nullptr;
		const float Left = T->Tier * Params().SuitPipsPerTier - T->SuitPips;
		if (!A || A->Suits.Num() == 0 || Left <= 0.0f) { continue; }
		FOracleSuitWant& W = Out.AddDefaulted_GetRef();
		W.Suits = A->Suits;
		W.Target = T->First.Target;
		W.PipsLeft = Left;
	}
}

const FOracleTemplate* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FOracleTemplate& D) { return D.Id == Id; });
}

float GetGodWeight(FName Pathway, EOracleKind Kind)
{
	if (!GodWeightsLoaded()) { TArray<FString> Errors; LoadGodWeights(Errors); XWData::LogErrors(TEXT("OracleGods"), Errors); }
	const TArray<float>* V = GodWeights().Find(Pathway);
	return V && V->IsValidIndex((int32)Kind) ? (*V)[(int32)Kind] : 1.0f;
}

const FOracleSeat* FindSeat(const FXWWorld& World, FNetNode Receiver, FGodHandle God)
{
	return World.Oracles.Seats.FindByPredicate([&](const FOracleSeat& S) { return !S.bClosed && S.Receiver == Receiver && S.God == God; });
}

const FOracleSeat* FindCivSeat(const FXWWorld& World, FCivilizationHandle Civ)
{
	return FindSeat(World, FNetNode::Of(Civ), World.FindGodOf(Civ));
}

FGodHandle GetChosenGod(const FXWWorld& World, FPersonHandle Person)
{
	const FOracleSeat* S = World.Oracles.Seats.FindByPredicate([&](const FOracleSeat& X) { return !X.bClosed && X.IsPerson() && X.Receiver.AsPerson() == Person; });
	return S ? S->God : FGodHandle();
}

float GetProgress(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task)
{
	if (!Task.IsSet()) { return 0.0f; }
	const float A = GoalProgress(World, Seat, Task, Task.First);
	return Task.IsDual() ? 0.5f * (A + GoalProgress(World, Seat, Task, Task.Second)) : A;
}

void Tick(FXWWorld& World)
{
	const FOracleParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	if (XWAging::IsNewYear(World) || World.Oracles.Seats.Num() == 0) { RefreshChosenNow(World); }

	// 文明座：有神、有城的文明（注册表序）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FGodHandle God = World.FindGodOf(Civ);
		const FGod* G = GodOf(World, God);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		if (!G || !G->IsAlive() || Cities.Num() == 0) { continue; }
		EnsureSeat(World, FNetNode::Of(Civ), God);
	}
	for (FOracleSeat& S : World.Oracles.Seats)   // 国没了、神陨落了：座关掉
	{
		if (S.bClosed) { continue; }
		const FGod* G = GodOf(World, S.God);
		if (!G || !G->IsAlive() || (!S.IsPerson() && !World.GetEntities().FindCivilization(S.Receiver.AsCivilization()))) { S.bClosed = true; }
	}

	for (int32 I = 0; I < World.Oracles.Seats.Num(); ++I)   // 下标走：结算里会加座（不会删）
	{
		if (World.Oracles.Seats[I].bClosed) { continue; }
		for (EOracleLine Line : { EOracleLine::Main, EOracleLine::Side })
		{
			FOracleSeat& S = World.Oracles.Seats[I];
			FOracleTask& T = TaskOf(S, Line);
			if (!T.IsSet()) { continue; }
			TrackSeek(World, S, T.First);
			TrackBorders(World, S, T.First);
			if (T.IsDual()) { TrackSeek(World, S, T.Second); TrackBorders(World, S, T.Second); }
			Judge(World, World.Oracles.Seats[I], Line);
		}
		TickDeceit(World, World.Oracles.Seats[I]);

		FOracleSeat& S = World.Oracles.Seats[I];
		const bool bPlayer = !S.IsPerson() && World.IsPlayerControlled(S.Receiver.AsCivilization());
		// 摆着的三条：规则兜底当场挑；玩家的主线不挑就挡回合（玩家事件「神谕待挑」，用户 2026-10-26 定），支线到时候没挑就作罢
		if (S.Choices.Num() > 0)
		{
			if (!bPlayer) { Accept(World, S, RulePick(World, S)); }
			else if (S.ChoiceLine != EOracleLine::Main && Turn - S.ChoicesTurn >= P.ChooseTurns)
			{
				S.Choices.Reset();
				S.NextSide = Turn + Rand(World).RandRange(P.SideGapMin, P.SideGapMax);
			}
			continue;
		}
		if (!S.Main.IsSet() && !S.IsPerson() && Turn >= S.NextMain) { Deal3(World, S, EOracleLine::Main); }
		else if (!S.Side.IsSet() && Turn >= S.NextSide) { Deal3(World, S, EOracleLine::Side); }
		if (S.Choices.Num() == 0) { continue; }
		const FString Who = XWNetwork::GetNodeName(World, S.Receiver);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s offers %d %s oracles to %s"), *GodName(World, S.God), S.Choices.Num(), GetOracleLineId(S.ChoiceLine), *Who);
		if (!bPlayer) { Accept(World, S, RulePick(World, S)); }
	}
	AidChosen(World);
}

void RefreshChosen(FXWWorld& World) { RefreshChosenNow(World); }

void TickYear(FXWWorld& World)
{
	const FOracleParams& P = Params();
	for (int32 I = 0; I < World.Oracles.Seats.Num(); ++I)   // 神选在城里：同城的人对他的神信仰度 +、敬畏 +（L5c）
	{
		const FOracleSeat S = World.Oracles.Seats[I];
		if (!S.bClosed && S.IsPerson()) { CityTowardGod(World, CityOfSeat(World, S), S.God, World.FaithParams.ChosenCityFaith, World.FaithParams.ChosenCityAwe, 0.0f, TEXT("ChosenNearby")); }
	}
	for (int32 I = 0; I < World.Oracles.Seats.Num(); ++I)
	{
		FOracleSeat& S = World.Oracles.Seats[I];
		if (S.bClosed) { continue; }
		const FName Kind = S.IsPerson() ? DispleasureKind : DispleasureCivKind;
		const float Now = XWNetwork::Get(World, FNetNode::Of(S.God), Kind, S.Receiver);
		if (Now >= P.DispleasureFull)   // 长期背离：满了反噬升一级、清零（Q-058）
		{
			XWNetwork::SetValue(World, FNetNode::Of(S.God), Kind, S.Receiver, 0.0f, TEXT("DispleasureFull"));
			++S.Defiance;
			FOracleTask Shown;
			Shown.First.Template = TEXT("Displeasure");
			FOracleSeat Copy = S;
			Backlash(World, Copy, Shown, FMath::Max(1, LevelFor(S)));
			continue;
		}
		if (Now > 0.0f) { XWNetwork::Add(World, FNetNode::Of(S.God), Kind, S.Receiver, -FMath::Min(Now, P.DispleasureDecayPerYear), TEXT("DispleasureFade")); }
	}
}

bool HasPendingMainChoice(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleSeat* S = FindCivSeat(World, Civ);
	return S && !S->bClosed && S->Choices.Num() > 0 && S->ChoiceLine == EOracleLine::Main;
}

FCommandResult CheckChoose(const FXWWorld& World, const FXWCommand& C)
{
	const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
	const FOracleSeat* S = Issuer ? FindCivSeat(World, Issuer->Civilization) : nullptr;
	if (!S || S->Choices.Num() == 0) { return Make(false, TEXT("NoChoices"), TEXT("Command.OracleNoChoices")); }
	if (C.Slot == INDEX_NONE && S->ChoiceLine == EOracleLine::Main) { return Make(false, TEXT("MustChoose"), TEXT("Command.OracleMustChoose")); }   // 主线必须挑一条
	if (C.Slot != INDEX_NONE && !S->Choices.IsValidIndex(C.Slot)) { return Make(false, TEXT("BadSlot"), TEXT("Command.OracleBadSlot")); }
	return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
}

FCommandResult Choose(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckChoose(World, C);
	if (!R.bOk) { return R; }
	const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
	FOracleSeat* S = FindSeatMutable(World, FNetNode::Of(Issuer->Civilization), World.FindGodOf(Issuer->Civilization));
	if (C.Slot == INDEX_NONE)   // 支线都不接
	{
		S->Choices.Reset();
		S->NextSide = World.GetCurrentTurn() + Rand(World).RandRange(Params().SideGapMin, Params().SideGapMax);
		return R;
	}
	Accept(World, *S, C.Slot);
	return R;
}

FCommandResult CheckDeceive(const FXWWorld& World, FCivilizationHandle Civ, bool bLie)
{
	const FOracleSeat* S = FindCivSeat(World, Civ);
	const FGod* G = S ? GodOf(World, S->God) : nullptr;
	if (!S || !G || !G->bIsPlayerGod || !S->Main.IsSet() || S->Main.Source != EOracleSource::God) { return Make(false, TEXT("NoOracle"), TEXT("Command.OracleNoMain")); }
	if (S->Main.Deceit != 0) { return Make(false, TEXT("AlreadyDeceiving"), TEXT("Command.OracleAlreadyDeceiving")); }
	if (S->Lie.IsSet()) { return Make(false, TEXT("StillWatched"), TEXT("Command.OracleStillWatched")); }
	return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
}

void Deceive(FXWWorld& World, FCivilizationHandle Civ, bool bLie)
{
	if (!CheckDeceive(World, Civ, bLie).bOk) { return; }
	FOracleSeat* S = FindSeatMutable(World, FNetNode::Of(Civ), World.FindGodOf(Civ));
	const FOracleParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	if (!bLie)   // 拖着：期限延长一半，延长的那段里判败露
	{
		const int32 Total = FMath::Max(1, S->Main.Deadline - S->Main.DealtTurn + 1);
		S->Main.Deceit = 1;
		S->Main.DeceitFrom = S->Main.Deadline + 1;
		S->Main.Deadline += FMath::Max(1, Total / 2);
		S->Main.DeceitUntil = S->Main.Deadline;
		return;
	}
	// 谎报完成：当场按「普通」结算，之后几回合里判败露
	S->Main.Deceit = 2;
	S->Main.DeceitFrom = Turn + 1;
	S->Main.DeceitUntil = Turn + P.DeceiveWatchTurns;
	EErrandGrade Grade = EErrandGrade::Common;
	FOracleTask Kept = S->Main;
	FOracleTask& Task = S->Main;
	const FString Rewards = GiveRewards(World, *S, Task, Task.First.God, Grade);
	Kept.RewardItems = Task.RewardItems;
	Kept.RewardDivinity = Task.RewardDivinity;
	Note(World, EChronicleKind::OracleFulfilled, *S, Task, XWText::Fmt(TEXT("Oracle.Fulfilled"), TEXT("Card"), FText::FromString(TemplateName(Task.First)),
		TEXT("Grade"), XWText::Get(TEXT("Enum.EErrandGrade.Common")), TEXT("Rewards"), FText::FromString(Rewards)));
	if (Task.Errand != INDEX_NONE) { XWErrands::Abandon(World, Task.Errand); }
	S->Defiance = FMath::Max(0, S->Defiance - 1);
	ClearLine(World, *S, EOracleLine::Main);
	S->Lie = MoveTemp(Kept);
}

FCommandResult CheckOffer(const FXWWorld& World, const FXWCommand& C)
{
	const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
	if (!Issuer) { return Make(false, TEXT("NoIssuer"), TEXT("Command.NoIssuer")); }
	const FCivilizationHandle Civ = Issuer->Civilization;
	if (World.GetKingOf(Civ) != C.Issuer) { return Make(false, TEXT("NotKing"), TEXT("Command.NotKing")); }
	const FGodHandle God = OfferGod(World, C, Civ);
	const FGod* G = GodOf(World, God);
	if (!G || !G->IsAlive()) { return Make(false, TEXT("NoGod"), TEXT("Command.OfferNoGod")); }
	if (C.Item.IsSet())   // 首都库里的安抚物、装备
	{
		const FItemInstance* It = World.Items.Find(C.Item);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (!It || !Def || It->Where.Place != EItemPlace::City || It->Where.City != Capital) { return Make(false, TEXT("NotInCapital"), TEXT("Command.OfferNotInCapital")); }
		if (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory()) { return Make(false, TEXT("NotOfferable"), TEXT("Command.OfferNotOfferable")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	const FPerson* V = World.GetEntities().FindPerson(C.Target);
	if (!V) { return Make(false, TEXT("NoTarget"), TEXT("Command.NoTarget")); }
	if (V->bProtagonist || C.Target == C.Issuer) { return Make(false, TEXT("NotThisOne"), TEXT("Command.OfferNotThisOne")); }
	if (const FCityHandle Jail = XWCaptives::GetPrison(World, C.Target); Jail.IsSet())   // 囚（L7b）：关在本国有圣堂区的城里
	{
		const FCity* J = World.GetCities().Find(Jail);
		if (!J || J->Civilization != Civ || !World.GetDistricts().HasDistrictTypeInCity(Jail, EDistrictType::HolySite)) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	if (V->Civilization == Civ && !V->IsMonster())   // 本国的人：在有圣堂区的本国城里
	{
		const FCityHandle In = World.GetCities().GetCityOf(C.Target);
		const FCity* City = World.GetCities().Find(In);
		if (!City || City->Civilization != Civ || !World.GetDistricts().HasDistrictTypeInCity(In, EDistrictType::HolySite)) { return Make(false, TEXT("NeedHolySite"), TEXT("Command.OfferNeedHolySite")); }
		return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
	}
	if (!V->IsOnMap() || !V->IsIncapacitated()) { return Make(false, TEXT("NotDowned"), TEXT("Command.OfferNotDowned")); }   // 别国的人、怪物：倒下的，本国的人在旁边
	if (!OwnPersonBeside(World, Civ, V->TileIndex)) { return Make(false, TEXT("NobodyBeside"), TEXT("Command.OfferNobodyBeside")); }
	return Make(true, TEXT("Ok"), TEXT("Command.Ok"));
}

FCommandResult Offer(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckOffer(World, C);
	if (!R.bOk) { return R; }
	const FOracleParams& P = Params();
	const FCivilizationHandle Civ = World.GetEntities().FindPerson(C.Issuer)->Civilization;
	const FGodHandle God = OfferGod(World, C, Civ);
	FGod* G = World.GetGods().Find(God);
	const FPersonHandle King = C.Issuer;
	if (C.Item.IsSet())   // 物：凝固的理性进那位神（犹格：回池），销毁
	{
		FItemInstance* It = World.Items.Find(C.Item);
		const int32 Tier = It->Tier;
		if (!G->bIsPlayerGod) { World.GetReasonPool().MoveIntoField(G->Reason, It->StoredReason); if (World.IsPlayerControlled(Civ)) { G->ReasonFromYog += It->StoredReason; } It->StoredReason = 0.0f; }   // 走唯一入口：float 直接 += 会丢末位（C1-06；Q-131 池子不空以后才碰得到）
		XWItems::Destroy(World, C.Item);
		NoteOffered(World, God, Civ, FPersonHandle(), false, false, Tier);
	}
	else
	{
		FPerson* V = World.GetEntities().FindPerson(C.Target);
		const bool bMonster = V->IsMonster();
		const bool bOwn = V->Civilization == Civ && !bMonster;
		const bool bWilling = bOwn && XWNetwork::Get(World, FNetNode::Of(C.Target), FaithKind, FNetNode::Of(God)) >= P.WillingFaith;
		// 不心甘情愿的本国人：玩家下的先求情（递奏章，准了就不献；驳了带着 bFlag 再下一次）
		if (bOwn && !bWilling && !C.bFlag && (C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario) && World.IsPlayerControlled(Civ))
		{
			FWorldEvent E;
			E.Kind = EWorldEventKind::SacrificePlea;
			E.Civ = Civ;
			E.Person = C.Target;
			E.Other = King;
			E.God = God;
			E.Id = C.Id;
			XWEvents::Note(World, MoveTemp(E));
			R.Code = TEXT("Plea");
			R.Text = XWText::Str(TEXT("Command.OfferPlea"));
			return R;
		}
		// 逃（L7b，L5b 用户定丙）：求情没准（或没机会求情）的不心甘情愿的本国人，一定几率当场逃走
		if (bOwn && !bWilling && !XWCaptives::IsCaptive(World, C.Target) && XWCaptives::TryFlee(World, C.Target, Civ))
		{
			R.Code = TEXT("Fled");
			R.Text = XWText::Str(TEXT("Command.OfferFled"));
			return R;
		}
		// 献人的反应（求情、心甘情愿以外的照死因「献祭」走关系事件表：在乎他的人怨恨、悲痛）
		const FCityHandle In = World.GetCities().GetCityOf(C.Target);
		if (bOwn && In.IsSet()) { CityTowardGod(World, In, God, 0.0f, 0.0f, World.FaithParams.OfferDread, TEXT("Sacrifice")); }   // 目睹献上的同城的人对受献的神恐惧（L5c）
		if (bOwn)
		{
			const FCivilization* CivP = World.GetEntities().FindCivilization(Civ);
			for (FPersonHandle H : CivP ? CivP->People : TArray<FPersonHandle>())
			{
				const FPerson* Q = World.GetEntities().FindPerson(H);
				if (!Q || H == C.Target || H == King) { continue; }
				if (In.IsSet() && World.GetCities().GetCityOf(H) == In) { XWNetwork::Add(World, FNetNode::Of(H), FearKind, FNetNode::Of(King), P.OfferCityFear, TEXT("Sacrifice")); }
				if (Q->MainGod == God) { XWNetwork::Add(World, FNetNode::Of(H), RespectKind, FNetNode::Of(King), P.OfferBelieverRespect, TEXT("Sacrifice")); }
				else if (Q->MainGod.IsSet()) { XWNetwork::Add(World, FNetNode::Of(H), ResentmentKind, FNetNode::Of(King), P.OfferOtherResentment, TEXT("Sacrifice")); }
				if (bWilling && XWNetwork::Cares(World, H, C.Target, XWParams::Get<FOracleParams>().CareLine)) { XWNetwork::Add(World, FNetNode::Of(H), ResentmentKind, FNetNode::Of(King), P.OfferWillingResentment, TEXT("Sacrifice")); }
			}
		}
		// 理性全额进那位神（犹格：回池），神性消散；再按死因走死亡
		const float ReasonBefore = G->Reason;
		XWReason::ReturnAllReason(*V, World.GetReasonPool(), G->bIsPlayerGod ? nullptr : &G->Reason);
		if (!G->bIsPlayerGod && World.IsPlayerControlled(Civ)) { G->ReasonFromYog += G->Reason - ReasonBefore; }   // 扶持别的神的读数（L5c）
		const FPersonHandle Victim = C.Target;
		NoteOffered(World, God, Civ, Victim, !bMonster, bMonster, -1);
		World.KillPerson(Victim, King, bWilling ? FName(TEXT("SacrificeWilling")) : FName(TEXT("Sacrifice")));
	}
	if (God == World.FindGodOf(Civ)) { XWAuthority::AddLegitimacy(World, Civ, XWParams::Get<FAuthorityParams>().LegitimacyRitual, TEXT("Ritual")); }   // 祭祀本国的神
	UE_LOG(LogTemp, Log, TEXT("[XW] %s offers to %s"), *XWNetwork::GetNodeName(World, FNetNode::Of(Civ)), *G->Name);
	return R;
}

void GatherOfferCandidates(const FXWWorld& World, FCivilizationHandle Civ, TArray<FXWCommand>& Out)
{
	const FPersonHandle King = World.GetKingOf(Civ);
	if (!King.IsSet()) { return; }
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)   // 倒下的敌人与怪物（本国的人在旁边）
	{
		if (!P.IsOnMap() || !P.IsIncapacitated() || P.Civilization == Civ) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::Sacrifice;
		C.Issuer = King;
		C.Target = H;
		if (CheckOffer(World, C).bOk) { Out.Add(C); }
	});
	TArray<FItemHandle> Items;
	XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Items);
	for (FItemHandle H : Items)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::Sacrifice;
		C.Issuer = King;
		C.Item = H;
		if (CheckOffer(World, C).bOk) { Out.Add(C); }
	}
}

bool WantsOffer(const FXWWorld& World, FCivilizationHandle Civ, bool* bOutPerson)
{
	const FOracleSeat* S = FindCivSeat(World, Civ);
	if (!S || !S->Main.IsSet() || KindOf(S->Main.First) != EOracleKind::Offer || S->Main.First.Count > 0) { return false; }
	if (bOutPerson) { *bOutPerson = S->Main.Tier >= 3; }
	return true;
}

float GetBlightPercent(const FXWWorld& World, FCityHandle City)
{
	const FOracleBlight* B = World.Oracles.Blights.Find(City);
	return B && B->Until > World.GetCurrentTurn() ? B->Percent : 0.0f;
}

bool Deal(FXWWorld& World, FNetNode Receiver, FGodHandle God, FName Template, int32 Tier)
{
	const FOracleTemplate* Def = Find(Template);
	if (!Def || !GodOf(World, God)) { return false; }
	FOracleSeat& S = EnsureSeat(World, Receiver, God);
	FOracleTask Task;
	if (!MakeTask(World, S, God, *Def, Def->Line, Task)) { return false; }
	if (Tier > 0)
	{
		Task.Tier = FMath::Clamp(Tier, 1, 4);
		Prepare(World, S, God, *Def, Task.Tier, Task.First);
	}
	S.Choices = { Task };
	S.ChoiceLine = Def->Line;
	Accept(World, S, 0);
	return true;
}

void Fulfill(FXWWorld& World, FNetNode Receiver, FGodHandle God, EOracleLine Line)
{
	if (FOracleSeat* S = FindSeatMutable(World, Receiver, God)) { Succeed(World, *S, Line); }
}

void Expire(FXWWorld& World, FNetNode Receiver, FGodHandle God, EOracleLine Line)
{
	if (FOracleSeat* S = FindSeatMutable(World, Receiver, God)) { Fail(World, *S, Line); }
}

FString DescribeTask(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task)
{
	auto One = [&World, &Seat, &Task](const FOracleGoal& G)
	{
		const FOracleTemplate* Def = Find(G.Template);
		if (!Def) { return G.Template.ToString(); }
		FString Target = G.Target.IsSet() ? XWNetwork::GetNodeName(World, G.Target) : FString();
		if (Target.IsEmpty() && G.People.Num() > 0) { Target = XWNetwork::GetNodeName(World, FNetNode::Of(G.People[0])); }
		const FString Words = FText::FormatNamed(FText::FromString(Def->Words), TEXT("Target"), FText::FromString(Target), TEXT("Goal"), XWText::Num(G.Goal), TEXT("Turns"), XWText::Int(TurnsForTier(Task.Tier))).ToString();
		const float Now = KindOf(G) == EOracleKind::Seek ? (G.Count > 0 ? 2.0f : G.Finder.IsSet() ? 1.0f : 0.0f) : Measure(World, Seat, G);
		return XWText::Fmt(TEXT("Oracle.TaskLine"), TEXT("Name"), FText::FromString(Def->Name), TEXT("Words"), FText::FromString(Words), TEXT("Now"), XWText::Num(Now), TEXT("Goal"), XWText::Num(G.Goal));
	};
	FString S = One(Task.First);
	if (Task.IsDual()) { S += XWText::Str(TEXT("Common.ListSep")) + One(Task.Second); }
	if (const FOracleArcanaDef* A = ArcanaOf(Task.First))   // 【牌】认的花色（L8c5t）
	{
		TArray<FText> Suits;
		for (ETarotSuit Suit : A->Suits) { Suits.Add(XWText::Get(*(FString(TEXT("Tarot.Suit.")) + GetTarotSuitId(Suit)))); }
		const FString Wants = Suits.Num() > 0 ? XWText::Fmt(TEXT("Oracle.ArcanaWants"), TEXT("Suits"), FText::Join(XWText::Get(TEXT("Common.ListSep")), Suits), TEXT("Pips"), XWText::Num(Task.SuitPips), TEXT("Need"), XWText::Num(Task.Tier * Params().SuitPipsPerTier)) : XWText::Str(TEXT("Oracle.ArcanaWantsNone"));
		S = XWText::Fmt(TEXT("Oracle.Arcana"), TEXT("Arcana"), FText::FromString(A->Name), TEXT("Wants"), FText::FromString(Wants)) + S;
	}
	const FString Opener = Task.Source == EOracleSource::Adam ? XWText::Str(TEXT("Oracle.Opener.Adam")) : XWText::Str(*(FString(TEXT("Oracle.Opener.")) + PathwayOf(World, Task.First.God).ToString()));
	return XWText::Fmt(TEXT("Oracle.Task"), TEXT("Opener"), FText::FromString(Opener), TEXT("Text"), FText::FromString(S), TEXT("Tier"), XWText::Int(Task.Tier),
		TEXT("Turn"), XWText::Int(Task.Deadline == INDEX_NONE ? TurnsForTier(Task.Tier) : Task.Deadline));
}

FString DescribeHand(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleSeat* S = FindCivSeat(World, Civ);
	if (!S) { return XWText::Str(TEXT("Oracle.NoSeat")); }
	TArray<FString> Parts;
	if (S->Main.IsSet()) { Parts.Add(XWText::Fmt(TEXT("Oracle.HandMain"), TEXT("Text"), FText::FromString(DescribeTask(World, *S, S->Main)))); }
	if (S->Side.IsSet()) { Parts.Add(XWText::Fmt(TEXT("Oracle.HandSide"), TEXT("Text"), FText::FromString(DescribeTask(World, *S, S->Side)))); }
	for (int32 I = 0; I < S->Choices.Num(); ++I) { Parts.Add(XWText::Fmt(TEXT("Oracle.HandChoice"), TEXT("Slot"), XWText::Int(I), TEXT("Text"), FText::FromString(DescribeTask(World, *S, S->Choices[I])))); }
	if (Parts.Num() == 0) { Parts.Add(XWText::Fmt(TEXT("Oracle.NoneYet"), TEXT("Turn"), XWText::Int(S->NextMain), TEXT("Defiance"), XWText::Int(S->Defiance))); }
	return FString::Join(Parts, TEXT(" / "));
}

void Serialize(FArchive& Ar, FXWOracleState& State)
{
	Ar << State.Seats;
	XWArchive::SerializeSorted(Ar, State.Blights);
	Ar << State.Deceptions;
}

} // namespace XWOracles

// 反噬的首都减产：效果骨架的提供方（`YieldPct.Food` / `YieldPct.Production`）
namespace
{
	void ProvideBlight(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::City) { return; }
		const float Pct = XWOracles::GetBlightPercent(World, Target.City);
		if (Pct <= 0.0f) { return; }
		for (const TCHAR* Effect : { TEXT("YieldPct.Food"), TEXT("YieldPct.Production") })
		{
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = BlightSource;
			Hit.SourceId = TEXT("Backlash");
			Hit.SourceName = XWText::Str(TEXT("Oracle.BlightSource"));
			Hit.Entry.Effect = Effect;
			Hit.Entry.Value = -Pct;
		}
	}
	FXWModifierProviderRegistrar GBlightProvider(&ProvideBlight);
}
