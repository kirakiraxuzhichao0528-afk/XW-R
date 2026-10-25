// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Romance.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "World/Bonds.h"
#include "World/Chronicle.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FRomanceParams& RP() { return XWParams::Get<FRomanceParams>(); }

	/** 从句柄与盐推一个 [0, 1) 的数（同 `XWAging`）：不动随机流，读档前后一样 */
	float RomHash(FPersonHandle Handle, int32 Salt)
	{
		const uint32 H = HashCombine(GetTypeHash(Handle), ::GetTypeHash(Salt * 2654435761u + 0x27D4EB2Fu));
		return (H % 1000000u) / 1000000.0f;
	}

	int32 RomTurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 活着、不是怪物 */
	const FPerson* RomAlive(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() ? P : nullptr;
	}

	float RomGet(const FXWWorld& World, FPersonHandle A, const TCHAR* Kind, FPersonHandle B) { return XWNetwork::Get(World, FNetNode::Of(A), FName(Kind), FNetNode::Of(B)); }
	bool RomHas(const FXWWorld& World, FPersonHandle A, const TCHAR* Kind, FPersonHandle B) { return XWNetwork::HasLabel(World, FNetNode::Of(A), FName(Kind), FNetNode::Of(B)); }

	/** 计数最近一次加的回合；没有 = INDEX_NONE */
	int32 RomCounterTurn(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName Counter)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(A), FNetNode::Of(B));
		const FRelationCounter* C = Tie ? Tie->Counters.FindByPredicate([Counter](const FRelationCounter& X) { return X.Id == Counter; }) : nullptr;
		return C && C->Count > 0 ? C->LastTurn : INDEX_NONE;
	}

	/** 计数清零 */
	void RomClearCount(FXWWorld& World, FPersonHandle A, FPersonHandle B, FName Counter)
	{
		const int32 N = XWNetwork::GetCount(World, FNetNode::Of(A), FNetNode::Of(B), Counter);
		if (N != 0) { XWNetwork::AddCount(World, FNetNode::Of(A), FNetNode::Of(B), Counter, -N); }
	}

	/** 他关系簿里对人的条（活着的对象），按句柄排好 */
	void RomPeopleTies(const FXWWorld& World, FPersonHandle H, TArray<const FRelationTie*>& Out)
	{
		Out.Reset();
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::Person && RomAlive(World, Tie.Target.AsPerson())) { Out.Add(&Tie); } }
		}
		Out.Sort([](const FRelationTie& A, const FRelationTie& B) { return A.Target < B.Target; });
	}

	void RomNote(FXWWorld& World, EWorldEventKind Kind, FPersonHandle A, FPersonHandle B, FCityHandle City = FCityHandle())
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = A;
		E.Other = B;
		E.City = City;
		if (const FPerson* P = World.GetEntities().FindPerson(A)) { E.Civ = P->Civilization; }
		XWEvents::Note(World, MoveTemp(E));
	}

	// ------------------------------------------------------------------
	// 婚俗表（MarriageCustoms.csv）
	// ------------------------------------------------------------------

	struct FMarriageCustom
	{
		/** Default / Regime / God */
		FName Subject;
		FName Id;
		bool bAllowSameSex = true;
	};

	TArray<FMarriageCustom>& Customs() { static TArray<FMarriageCustom> T; return T; }
	bool& CustomsLoaded() { static bool b = false; return b; }

	void LoadCustoms(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Subject"), TEXT("Id"), TEXT("SameSex") };
		FXWCsvTable T;
		TArray<FMarriageCustom> Out;
		if (XWData::LoadCsv(TEXT("MarriageCustoms.csv"), Required, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FMarriageCustom C;
				C.Subject = XWData::ParseIdCell(T, Row, TEXT("Subject"));
				C.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				const FString SameSex = T.Get(Row, T.FindColumn(TEXT("SameSex")));
				if (C.Subject != TEXT("Default") && C.Subject != TEXT("Regime") && C.Subject != TEXT("God")) { OutErrors.Add(T.Where(Row, TEXT("Subject")) + TEXT(" must be Default, Regime or God")); continue; }
				if (C.Subject != TEXT("Default") && C.Id.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" needs an Id")); continue; }
				if (C.Subject == TEXT("Regime") && !XWRegime::Find(C.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown regime ") + C.Id.ToString()); continue; }
				if (SameSex != TEXT("Allow") && SameSex != TEXT("Forbid")) { OutErrors.Add(T.Where(Row, TEXT("SameSex")) + TEXT(" must be Allow or Forbid")); continue; }
				C.bAllowSameSex = SameSex == TEXT("Allow");
				Out.Add(C);
			}
			if (!Out.ContainsByPredicate([](const FMarriageCustom& C) { return C.Subject == TEXT("Default"); })) { OutErrors.Add(TEXT("MarriageCustoms.csv needs a Default row")); }
		}
		Customs() = MoveTemp(Out);
		CustomsLoaded() = true;
	}

	FXWDataTableRegistrar GCustomTable(TEXT("MarriageCustoms"), [](TArray<FString>& OutErrors) { LoadCustoms(OutErrors); });

	const FMarriageCustom* FindCustom(FName Subject, FName Id)
	{
		if (!CustomsLoaded()) { TArray<FString> Errors; LoadCustoms(Errors); XWData::LogErrors(TEXT("MarriageCustoms"), Errors); }
		return Customs().FindByPredicate([Subject, Id](const FMarriageCustom& C) { return C.Subject == Subject && (Subject == TEXT("Default") || C.Id == Id); });
	}

	/** 这位神禁止同性婚姻吗（表里没写 = 不禁止） */
	bool GodForbids(const FXWWorld& World, FGodHandle God)
	{
		const FGod* G = World.GetGods().Find(God);
		const FMarriageCustom* C = G ? FindCustom(TEXT("God"), G->Pathway) : nullptr;
		return C && !C->bAllowSameSex;
	}

	/** 人际定性向时问的婚俗：1 允许、0 禁止 */
	int32 SameSexLookup(const FXWWorld& World, FCivilizationHandle Civ) { return XWRomance::AllowsSameSex(World, Civ) ? 1 : 0; }

	struct FCustomHook { FCustomHook() { XWBonds::SetSameSexCustomLookup(&SameSexLookup); } } GCustomHook;

	/** 禁忌之恋：同性恋人、他的国不允许同性婚姻 */
	bool IsForbiddenPair(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		const FPerson* PA = RomAlive(World, A);
		const FPerson* PB = RomAlive(World, B);
		return PA && PB && PA->Gender == PB->Gender && RomHas(World, A, TEXT("Lover"), B) && !XWRomance::AllowsSameSex(World, PA->Civilization);
	}

	/** 禁忌之恋败露：信禁止那位神的同国人对两人轻蔑 +（每对只败露一次） */
	void MarkForbiddenFound(FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		if (XWNetwork::GetCount(World, FNetNode::Of(A), FNetNode::Of(B), TEXT("ForbiddenFound")) > 0) { return; }
		XWNetwork::AddCount(World, FNetNode::Of(A), FNetNode::Of(B), TEXT("ForbiddenFound"));
		XWNetwork::AddCount(World, FNetNode::Of(B), FNetNode::Of(A), TEXT("ForbiddenFound"));
		const FPerson* PA = RomAlive(World, A);
		const FCivilization* Civ = PA ? World.GetEntities().FindCivilization(PA->Civilization) : nullptr;
		if (Civ)
		{
			FRelationWriteOptions Options;
			Options.Reason = TEXT("ForbiddenLove");
			for (FPersonHandle H : Civ->People)
			{
				const FPerson* P = RomAlive(World, H);
				if (!P || H == A || H == B || !P->MainGod.IsSet() || !GodForbids(World, P->MainGod)) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(A), RP().ForbiddenContempt, Options);
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(B), RP().ForbiddenContempt, Options);
			}
		}
		RomNote(World, EWorldEventKind::ForbiddenLoveFound, A, B, World.GetCities().GetCityOf(A));
		UE_LOG(LogTemp, Log, TEXT("[XW] Forbidden love found: %s and %s"), PA ? *PA->Name : TEXT("?"), RomAlive(World, B) ? *RomAlive(World, B)->Name : TEXT("?"));
	}

	// ------------------------------------------------------------------
	// 每年的几段
	// ------------------------------------------------------------------

	/** 恋人、同伴的年数（挚爱、结义读） */
	void TickYears(FXWWorld& World)
	{
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		TArray<const FRelationTie*> Ties;
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle H = S.AsPerson();
			if (!RomAlive(World, H)) { continue; }
			RomPeopleTies(World, H, Ties);
			TArray<TPair<FPersonHandle, FName>> Adds;
			for (const FRelationTie* T : Ties)
			{
				if (T->HasLabel(TEXT("Lover"))) { Adds.Emplace(T->Target.AsPerson(), TEXT("LoverYears")); }
				if (T->HasLabel(TEXT("Comrade"))) { Adds.Emplace(T->Target.AsPerson(), TEXT("ComradeYears")); }
			}
			for (const TPair<FPersonHandle, FName>& A : Adds) { XWNetwork::AddCount(World, S, FNetNode::Of(A.Key), A.Value); }
		}
	}

	/** 仰慕高位者：对本国的王、自己城的城主尊敬到线且被吸引，爱慕每年 +（不要求对方好感；主角只能被这样爱慕） */
	void TickAdmiration(FXWWorld& World)
	{
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Admiration");
		Options.MergeTurns = 1 << 20;
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* P = RomAlive(World, H);
			if (!P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !P->Civilization.IsSet()) { continue; }
			TArray<FPersonHandle, TInlineAllocator<2>> Highs;
			Highs.Add(World.GetRulerOf(P->Civilization));
			if (const FCityHandle City = World.GetCities().GetCityOf(H); City.IsSet()) { Highs.AddUnique(XWGovernor::GetGovernor(World, City)); }
			for (FPersonHandle T : Highs)
			{
				if (!T.IsSet() || T == H || !RomAlive(World, T)) { continue; }
				if (XWBonds::GetEffective(World, H, TEXT("Respect"), T) < RP().AdmireRespect || !XWBonds::IsAttracted(World, H, T)) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Love"), FNetNode::Of(T), RP().AdmireLovePerYear, Options);
			}
		}
	}

	/** 色欲的神（所爱里有 Desire.Lust）对他注视度 + */
	void LustGaze(FXWWorld& World, FPersonHandle H, float Amount)
	{
		const int32 Lust = XWInterests::Find(TEXT("Desire.Lust"));
		if (Lust == INDEX_NONE || Amount <= 0.0f) { return; }
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		Gods.Sort([](const FGodHandle& A, const FGodHandle& B) { return A.Index < B.Index; });
		for (FGodHandle G : Gods)
		{
			if (XWNetwork::Get(World, FNetNode::Of(G), TEXT("Desire"), FNetNode::OfInterest(Lust)) > 0.0f) { XWNetwork::Add(World, FNetNode::Of(G), TEXT("Gaze"), FNetNode::Of(H), Amount, TEXT("Fling")); }
		}
	}

	/** 露水情缘：情欲清零、好感 +、计数；配偶同城就是丑闻（配偶发现）；色欲的神注视 */
	void Fling(FXWWorld& World, FPersonHandle A, FPersonHandle B, FCityHandle City)
	{
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Fling");
		for (const TPair<FPersonHandle, FPersonHandle>& Pair : { TPair<FPersonHandle, FPersonHandle>(A, B), TPair<FPersonHandle, FPersonHandle>(B, A) })
		{
			Options.By = FNetNode::Of(Pair.Value);
			XWNetwork::SetValue(World, FNetNode::Of(Pair.Key), TEXT("Lust"), FNetNode::Of(Pair.Value), 0.0f, TEXT("Fling"));
			XWNetwork::Add(World, FNetNode::Of(Pair.Key), TEXT("Affection"), FNetNode::Of(Pair.Value), RP().FlingAffection, Options);
			XWNetwork::AddCount(World, FNetNode::Of(Pair.Key), FNetNode::Of(Pair.Value), TEXT("Fling"));
			LustGaze(World, Pair.Key, RP().FlingGaze);
		}
		RomNote(World, EWorldEventKind::Fling, A, B, City);
		for (const TPair<FPersonHandle, FPersonHandle>& Pair : { TPair<FPersonHandle, FPersonHandle>(A, B), TPair<FPersonHandle, FPersonHandle>(B, A) })
		{
			const FPersonHandle Spouse = XWKin::GetSpouse(World, Pair.Key);
			if (!Spouse.IsSet() || Spouse == Pair.Value || World.GetCities().GetCityOf(Spouse) != City) { continue; }
			FWorldEvent Cheated;   // 配偶发现他和别人有过一夜（反应照「婚外情败露」，家族卡）
			Cheated.Kind = EWorldEventKind::Cheated;
			Cheated.Person = Spouse;
			Cheated.Other = Pair.Key;
			Cheated.Count = 1;
			XWEvents::Note(World, MoveTemp(Cheated));
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] Fling: %s and %s"), RomAlive(World, A) ? *RomAlive(World, A)->Name : TEXT("?"), RomAlive(World, B) ? *RomAlive(World, B)->Name : TEXT("?"));
	}

	/** 情欲：同城、被吸引、合拍度够的人之间每年涨（× 贪）；到线、对方也被他吸引、两人不是恋人 → 一次露水情缘（每人每年最多一次） */
	void TickLust(FXWWorld& World)
	{
		const FRomanceParams& Pa = RP();
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Desire");
		Options.MergeTurns = 1 << 20;
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { continue; }
			TArray<FPersonHandle> People = City->Citizens;
			People.Sort([](const FPersonHandle& X, const FPersonHandle& Y) { return X.Index < Y.Index; });
			for (FPersonHandle A : People)
			{
				const FPerson* PA = RomAlive(World, A);
				if (!PA || PA->bProtagonist || !XWLifeStage::IsAdult(*PA)) { continue; }
				for (FPersonHandle B : People)
				{
					const FPerson* PB = RomAlive(World, B);
					if (A == B || !PB || !XWLifeStage::IsAdult(*PB) || !XWBonds::IsAttracted(World, A, B)) { continue; }
					if (XWBonds::GetTypeAffinity(PA->Personality.Type, PB->Personality.Type) < Pa.LustNeedAffinity) { continue; }
					XWNetwork::Add(World, FNetNode::Of(A), TEXT("Lust"), FNetNode::Of(B), Pa.LustPerYear * XWPersonality::GetTrait(PA->Personality, EPersonalityTrait::Greed), Options);
				}
			}
			struct FPair { FPersonHandle A, B; float Lust; };
			TArray<FPair> Pairs;
			for (FPersonHandle A : People)
			{
				for (FPersonHandle B : People)
				{
					if (A == B || !RomAlive(World, A) || !RomAlive(World, B)) { continue; }
					const float Lust = RomGet(World, A, TEXT("Lust"), B);
					if (Lust < Pa.FlingLine || !XWBonds::IsAttracted(World, B, A) || RomHas(World, A, TEXT("Lover"), B)) { continue; }
					Pairs.Add({ A, B, Lust });
				}
			}
			Pairs.StableSort([](const FPair& X, const FPair& Y) { return X.Lust > Y.Lust; });
			TSet<FPersonHandle> Done;
			for (const FPair& P : Pairs)
			{
				if (Done.Contains(P.A) || Done.Contains(P.B)) { continue; }
				Done.Add(P.A);
				Done.Add(P.B);
				Fling(World, P.A, P.B, CH);
			}
		}
	}

	/** 结义：同伴满几年、彼此信任到线、同性别或互不吸引，年头自结（用户定 2 丙：只有自结） */
	void TickSworn(FXWWorld& World)
	{
		const FRomanceParams& Pa = RP();
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		TArray<const FRelationTie*> Ties;
		TArray<TPair<FPersonHandle, FPersonHandle>> Oaths;
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle A = S.AsPerson();
			const FPerson* PA = RomAlive(World, A);
			if (!PA) { continue; }
			RomPeopleTies(World, A, Ties);
			for (const FRelationTie* T : Ties)
			{
				const FPersonHandle B = T->Target.AsPerson();
				const FPerson* PB = RomAlive(World, B);
				if (!PB || !(S < T->Target) || !T->HasLabel(TEXT("Comrade")) || T->HasLabel(TEXT("SwornSibling"))) { continue; }
				if (T->GetCount(TEXT("ComradeYears")) < Pa.SwornComradeYears || XWNetwork::GetCount(World, T->Target, S, TEXT("ComradeYears")) < Pa.SwornComradeYears) { continue; }
				if (T->Get(TEXT("Trust")) < Pa.SwornTrust || RomGet(World, B, TEXT("Trust"), A) < Pa.SwornTrust) { continue; }
				const bool bSameGender = PA->Gender == PB->Gender;
				if (!bSameGender && (XWBonds::IsAttracted(World, A, B) || XWBonds::IsAttracted(World, B, A))) { continue; }
				Oaths.Emplace(A, B);
			}
		}
		for (const TPair<FPersonHandle, FPersonHandle>& O : Oaths)
		{
			XWNetwork::SetLabel(World, FNetNode::Of(O.Key), TEXT("SwornSibling"), FNetNode::Of(O.Value), true, TEXT("SwornOath"));
			RomNote(World, EWorldEventKind::SwornOath, O.Key, O.Value);
		}
	}

	/** 仰慕者：嫉妒王的宠臣、近臣；被冷落几年爱慕降、怨恨王 */
	void TickAdmirers(FXWWorld& World)
	{
		const FRomanceParams& Pa = RP();
		const int32 Turn = World.GetCurrentTurn();
		FRelationWriteOptions Envy;
		Envy.Reason = TEXT("AdmirerEnvy");
		Envy.MergeTurns = 1 << 20;
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle W : People)
		{
			const FPerson* P = RomAlive(World, W);
			const FPersonHandle King = P ? World.GetRulerOf(P->Civilization) : FPersonHandle();
			if (!King.IsSet() || King == W || !XWRomance::IsAdmirer(World, W, King)) { continue; }
			const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
			for (FPersonHandle Other : Civ ? Civ->People : TArray<FPersonHandle>())
			{
				if (Other == W || Other == King || !RomAlive(World, Other)) { continue; }
				if (RomHas(World, King, TEXT("Favorite"), Other) || XWOffices::HasFunction(World, Other, TEXT("Intimate"))) { XWNetwork::Add(World, FNetNode::Of(W), TEXT("Rivalry"), FNetNode::Of(Other), Pa.AdmirerEnvyPerYear, Envy); }
			}
			const int32 Attended = RomCounterTurn(World, W, King, TEXT("Attended"));
			if (Attended != INDEX_NONE && Turn - Attended <= RomTurnsPerYear(World)) { RomClearCount(World, W, King, TEXT("Neglected")); continue; }
			XWNetwork::AddCount(World, FNetNode::Of(W), FNetNode::Of(King), TEXT("Neglected"));
			if (XWNetwork::GetCount(World, FNetNode::Of(W), FNetNode::Of(King), TEXT("Neglected")) < Pa.NeglectYears) { continue; }
			XWNetwork::Add(World, FNetNode::Of(W), TEXT("Love"), FNetNode::Of(King), -Pa.NeglectLove, TEXT("Neglected"));   // 爱而不得转成恨
			XWNetwork::Add(World, FNetNode::Of(W), TEXT("Resentment"), FNetNode::Of(King), Pa.NeglectResentment, TEXT("Neglected"));
			RomClearCount(World, W, King, TEXT("Neglected"));
		}
	}

	/** 情敌：爱慕同一个人的人之间嫉妒（竞争）每年 + */
	void TickJealousy(FXWWorld& World)
	{
		const FRomanceParams& Pa = RP();
		TMap<FPersonHandle, TArray<FPersonHandle>> Suitors;   // 被爱的人 → 爱他的人
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		TArray<const FRelationTie*> Ties;
		for (const FNetNode& S : Subjects)
		{
			if (!RomAlive(World, S.AsPerson())) { continue; }
			RomPeopleTies(World, S.AsPerson(), Ties);
			for (const FRelationTie* T : Ties) { if (T->Get(TEXT("Love")) >= Pa.JealousyLoveLine) { Suitors.FindOrAdd(T->Target.AsPerson()).Add(S.AsPerson()); } }
		}
		TArray<FPersonHandle> Beloved;
		Suitors.GetKeys(Beloved);
		Beloved.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Jealousy");
		Options.MergeTurns = 1 << 20;
		for (FPersonHandle X : Beloved)
		{
			const TArray<FPersonHandle>& List = Suitors[X];
			for (FPersonHandle A : List)
			{
				for (FPersonHandle B : List)
				{
					if (A != B) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Rivalry"), FNetNode::Of(B), Pa.JealousyPerYear, Options); }
				}
			}
		}
	}

	/** 殉情：挚爱、结义的人去年死了，今年头有几率跟着去（× 念旧情） */
	void TickGrief(FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		TArray<FPersonHandle> Dying;
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle H = S.AsPerson();
			const FPerson* P = RomAlive(World, H);
			const FRelationBook* Book = P ? XWNetwork::FindBook(World, S) : nullptr;
			if (!Book || P->bProtagonist) { continue; }
			for (const FRelationTie& Tie : Book->Ties)
			{
				const FRelationCounter* C = Tie.Counters.FindByPredicate([](const FRelationCounter& X) { return X.Id == TEXT("Bereaved"); });
				if (!C || C->Count <= 0 || Turn - C->LastTurn > RomTurnsPerYear(World)) { continue; }
				const float Chance = RP().GriefDeathChance * XWPersonality::GetTrait(P->Personality, EPersonalityTrait::Warmth);
				if (RomHash(H, Turn * 7 + Tie.Target.Index) < Chance) { Dying.Add(H); break; }
			}
		}
		for (FPersonHandle H : Dying)
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] %s died of grief"), RomAlive(World, H) ? *RomAlive(World, H)->Name : TEXT("?"));
			World.KillPerson(H, FPersonHandle(), TEXT("Grief"));
		}
	}

	/** 禁忌之恋：同城住着就败露（同发现婚外情：住在一起藏不住） */
	void TickForbidden(FXWWorld& World)
	{
		TArray<TPair<FPersonHandle, FPersonHandle>> Found;
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		TArray<const FRelationTie*> Ties;
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle A = S.AsPerson();
			if (!RomAlive(World, A)) { continue; }
			RomPeopleTies(World, A, Ties);
			for (const FRelationTie* T : Ties)
			{
				const FPersonHandle B = T->Target.AsPerson();
				if (!(S < T->Target) || !IsForbiddenPair(World, A, B) || T->GetCount(TEXT("ForbiddenFound")) > 0) { continue; }
				const FCityHandle City = World.GetCities().GetCityOf(A);
				if (City.IsSet() && World.GetCities().GetCityOf(B) == City) { Found.Emplace(A, B); }
			}
		}
		for (const TPair<FPersonHandle, FPersonHandle>& F : Found) { MarkForbiddenFound(World, F.Key, F.Value); }
	}

	/** 收养：同性夫妻、不能生的夫妻每年有几率收养本城一个没有父母在世的孩子（亲属记养父母） */
	void TickAdoption(FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		const int32 MotherMax = XWParams::Get<FFamilyParams>().FertileMotherMax;
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle A : People)
		{
			const FPerson* PA = RomAlive(World, A);
			const FPersonHandle B = PA ? XWKin::GetSpouse(World, A) : FPersonHandle();
			const FPerson* PB = RomAlive(World, B);
			if (!PB || !(A.Index < B.Index)) { continue; }
			const FCityHandle CH = World.GetCities().GetCityOf(A);
			const FCity* City = World.GetCities().Find(CH);
			if (!City || World.GetCities().GetCityOf(B) != CH) { continue; }
			TArray<FPersonHandle> Kids;
			XWKin::GetChildren(World, A, Kids);
			const FPerson* Woman = PA->Gender == EGender::Female ? PA : PB;
			const bool bSameSex = PA->Gender == PB->Gender;
			const bool bBarren = !bSameSex && Woman->Age > MotherMax && Kids.Num() == 0;
			if (!bSameSex && !bBarren) { continue; }
			if (RomHash(A, Turn * 13 + B.Index) >= RP().AdoptChance) { continue; }
			FPersonHandle Orphan;
			TArray<FPersonHandle> Citizens = City->Citizens;
			Citizens.Sort([](const FPersonHandle& X, const FPersonHandle& Y) { return X.Index < Y.Index; });
			for (FPersonHandle K : Citizens)
			{
				const FPerson* PK = RomAlive(World, K);
				if (!PK || PK->bProtagonist || XWLifeStage::IsAdult(*PK) || K == A || K == B) { continue; }
				TArray<FPersonHandle> Parents = { XWKin::GetFather(World, K), XWKin::GetMother(World, K) };
				XWKin::GetAdoptiveParents(World, K, Parents);
				if (Parents.ContainsByPredicate([&World](FPersonHandle H) { return RomAlive(World, H) != nullptr; })) { continue; }
				Orphan = K;
				break;
			}
			if (!Orphan.IsSet()) { continue; }
			XWKin::Adopt(World, Orphan, A, TEXT("Adopted"));
			XWKin::Adopt(World, Orphan, B, TEXT("Adopted"));
			for (FPersonHandle Parent : { A, B }) { XWNetwork::Add(World, FNetNode::Of(Parent), TEXT("Affection"), FNetNode::Of(Orphan), RP().AdoptAffection, TEXT("Adopted")); }
			RomNote(World, EWorldEventKind::Adopted, Orphan, A, CH);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s and %s adopted %s"), *PA->Name, *PB->Name, *RomAlive(World, Orphan)->Name);
		}
	}

	// ------------------------------------------------------------------
	// 听事件
	// ------------------------------------------------------------------

	/** 死亡：挚爱、结义记「丧失」（殉情读）；凶手是别国的人，至亲记「血仇未报」；子女争产 */
	void OnRomanceDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName /*Cause*/)
	{
		const FPerson* DeadP = World.GetEntities().FindPerson(Dead);
		if (!DeadP || DeadP->IsMonster()) { return; }
		for (const TCHAR* Kind : { TEXT("Soulmate"), TEXT("SwornSibling") })
		{
			TArray<FNetNode> Who;
			XWNetwork::FindSubjectsToward(World, FNetNode::Of(Dead), Kind, Who);
			for (const FNetNode& N : Who)
			{
				if (N.AsPerson() == Dead || !RomAlive(World, N.AsPerson())) { continue; }
				XWNetwork::AddCount(World, N, FNetNode::Of(Dead), TEXT("Bereaved"));
				if (FCString::Strcmp(Kind, TEXT("Soulmate")) == 0) { RomNote(World, EWorldEventKind::SoulmateLost, N.AsPerson(), Dead); }
			}
		}
		const FPerson* Killer = RomAlive(World, Slayer);
		if (Killer && Slayer != Dead)
		{
			TArray<FPersonHandle> Close;
			for (const TCHAR* Kind : { TEXT("Soulmate"), TEXT("SwornSibling"), TEXT("Lover"), TEXT("Spouse") })
			{
				TArray<FNetNode> Who;
				XWNetwork::FindSubjectsToward(World, FNetNode::Of(Dead), Kind, Who);
				for (const FNetNode& N : Who) { Close.AddUnique(N.AsPerson()); }
			}
			TArray<FPersonHandle> Kin;
			XWKin::GetChildren(World, Dead, Kin);
			for (FPersonHandle K : Kin) { Close.AddUnique(K); }
			XWKin::GetSiblings(World, Dead, Kin);
			for (FPersonHandle K : Kin) { Close.AddUnique(K); }
			for (FPersonHandle K : { XWKin::GetFather(World, Dead), XWKin::GetMother(World, Dead) }) { if (K.IsSet()) { Close.AddUnique(K); } }
			Close.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
			for (FPersonHandle C : Close)
			{
				const FPerson* P = RomAlive(World, C);
				if (!P || C == Dead || C == Slayer || P->Civilization == Killer->Civilization) { continue; }
				XWNetwork::AddCount(World, FNetNode::Of(C), FNetNode::Of(Slayer), TEXT("Vengeance"));
			}
		}
		TArray<FPersonHandle> Heirs;   // 争产：成年子女之间好感低的互相怨恨
		XWKin::GetChildren(World, Dead, Heirs);
		Heirs = Heirs.FilterByPredicate([&World, Dead](FPersonHandle H) { const FPerson* P = RomAlive(World, H); return H != Dead && P && XWLifeStage::IsAdult(*P); });
		for (FPersonHandle A : Heirs)
		{
			for (FPersonHandle B : Heirs)
			{
				if (A != B && RomGet(World, A, TEXT("Affection"), B) < RP().QuarrelAffectionBelow) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Resentment"), FNetNode::Of(B), RP().QuarrelResentment, TEXT("Inheritance")); }
			}
		}
	}

	/** 倒下：在场的恋人、挚爱记「眼看着倒下」（这一回合狂怒）；王更替：规则兜底的新王清算前朝宠臣 */
	void OnRomanceEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::Downed)
		{
			const FPerson* Fallen = RomAlive(World, Event.Person);
			if (!Fallen || !Fallen->IsOnMap()) { return; }
			const int32 Radius = XWParams::Get<FBondsParams>().ComradeRadius;
			TArray<FNetNode> Who;
			for (const TCHAR* Kind : { TEXT("Lover"), TEXT("Soulmate") })
			{
				TArray<FNetNode> Found;
				XWNetwork::FindSubjectsToward(World, FNetNode::Of(Event.Person), Kind, Found);
				for (const FNetNode& N : Found) { Who.AddUnique(N); }
			}
			Who.Sort();
			for (const FNetNode& N : Who)
			{
				const FPerson* P = RomAlive(World, N.AsPerson());
				if (!P || !P->IsOnMap() || P->IsIncapacitated() || World.GetGrid().GetDistance(P->TileIndex, Fallen->TileIndex) > Radius) { continue; }
				XWNetwork::AddCount(World, N, FNetNode::Of(Event.Person), TEXT("SawFall"));
			}
			return;
		}
		if (Event.Kind == EWorldEventKind::Chronicle && (EChronicleKind)Event.ChronicleKind == EChronicleKind::KingChanged && Event.Civ.IsSet() && !World.IsPlayerControlled(Event.Civ))
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(Event.Civ);
			if (!Civ) { return; }
			for (FPersonHandle F : Civ->People)
			{
				if (!RomAlive(World, F) || F == Event.Person) { continue; }
				TArray<FNetNode> Patrons;
				XWNetwork::FindSubjectsToward(World, FNetNode::Of(F), TEXT("Favorite"), Patrons);
				const bool bOld = Patrons.ContainsByPredicate([&Event](const FNetNode& N) { return N.AsPerson() != Event.Person; });
				if (!bOld || !XWOffices::GetOffice(World, F)) { continue; }
				if (RomHash(F, World.GetCurrentTurn() * 3 + 1) < RP().PurgeFavoriteChance)
				{
					XWOffices::Dismiss(World, F, TEXT("Purged"));   // 靠山一倒就被清算（董贤）
					UE_LOG(LogTemp, Log, TEXT("[XW] Former favorite %s was purged"), *RomAlive(World, F)->Name);
				}
			}
		}
	}

	FXWEventListenerRegistrar GRomanceListener(&OnRomanceEvent, nullptr, &OnRomanceDeath);

	/** 听令：血仇未报（凶手是别国的人、几年内还活着）、美人计弄假成真（爱上了别国的对象）一律不听 */
	FName RomanceVeto(const FXWWorld& World, FPersonHandle Actor)
	{
		const FPerson* Me = RomAlive(World, Actor);
		const FRelationBook* Book = Me ? XWNetwork::FindBook(World, FNetNode::Of(Actor)) : nullptr;
		if (!Book) { return NAME_None; }
		const int32 Turn = World.GetCurrentTurn();
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPerson* T = RomAlive(World, Tie.Target.AsPerson());
			if (!T || T->Civilization == Me->Civilization) { continue; }
			const FRelationCounter* V = Tie.Counters.FindByPredicate([](const FRelationCounter& X) { return X.Id == TEXT("Vengeance"); });
			if (V && V->Count > 0 && Turn - V->LastTurn <= RP().VengeanceYears * RomTurnsPerYear(World)) { return TEXT("Vengeance"); }
			if (Tie.GetCount(TEXT("Seduced")) > 0 && Tie.Get(TEXT("Love")) >= RP().SeducedDefectLine) { return TEXT("Seduced"); }
		}
		return NAME_None;
	}

	FXWObedienceVetoRegistrar GRomanceVeto(&RomanceVeto);
}

namespace XWRomance
{

bool AllowsSameSex(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Regime = Civ.IsSet() ? XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity) : nullptr;
	const FMarriageCustom* C = Regime ? FindCustom(TEXT("Regime"), Regime->Id) : nullptr;
	if (!C) { C = FindCustom(TEXT("Default"), NAME_None); }
	return !C || C->bAllowSameSex;
}

bool GodForbidsSameSex(const FXWWorld& World, FGodHandle God) { return God.IsSet() && GodForbids(World, God); }

bool CustomAllows(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy)
{
	auto Fail = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = FName(Why); } return false; };
	if (RomHas(World, A, TEXT("MarriageBanned"), B)) { return Fail(TEXT("Banned")); }
	const FPerson* PA = RomAlive(World, A);
	const FPerson* PB = RomAlive(World, B);
	if (!PA || !PB || PA->Gender != PB->Gender) { return true; }
	if (!AllowsSameSex(World, PA->Civilization) || !AllowsSameSex(World, PB->Civilization)) { return Fail(TEXT("Forbidden")); }
	for (const FPerson* P : { PA, PB })
	{
		const FPersonHandle H = P == PA ? A : B;
		if (P->MainGod.IsSet() && GodForbids(World, P->MainGod) && XWNetwork::Get(World, FNetNode::Of(H), TEXT("Faith"), FNetNode::Of(P->MainGod)) >= RP().ForbiddenFaithLine) { return Fail(TEXT("Faith")); }
	}
	return true;
}

bool HasCrush(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	return RomGet(World, A, TEXT("Love"), B) >= RP().CrushLine && RomGet(World, B, TEXT("Love"), A) < RP().CrushLine;
}

bool IsJealousEnough(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	if (RomGet(World, A, TEXT("Rivalry"), B) < RP().JealousyImpeachLine) { return false; }
	TArray<const FRelationTie*> Ties;
	RomPeopleTies(World, A, Ties);
	for (const FRelationTie* T : Ties)
	{
		const FPersonHandle X = T->Target.AsPerson();
		if (X != B && T->Get(TEXT("Love")) >= RP().JealousyLoveLine && RomGet(World, B, TEXT("Love"), X) >= RP().JealousyLoveLine) { return true; }
	}
	return false;
}

bool IsAdmirer(const FXWWorld& World, FPersonHandle Who, FPersonHandle King)
{
	return Who.IsSet() && King.IsSet() && Who != King && RomGet(World, Who, TEXT("Love"), King) >= RP().AdmirerLine;
}

bool IsRoyal(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = RomAlive(World, Person);
	const FPersonHandle King = P ? World.GetRulerOf(P->Civilization) : FPersonHandle();
	if (!King.IsSet()) { return false; }
	if (King == Person) { return true; }
	TArray<FPersonHandle> Kin;
	XWKin::GetChildren(World, King, Kin);
	if (Kin.Contains(Person)) { return true; }
	XWKin::GetSiblings(World, King, Kin);
	return Kin.Contains(Person);
}

float GetDowryOf(const FXWWorld& World, FPersonHandle Person)
{
	if (IsRoyal(World, Person)) { return XWParams::Get<FFamilyParams>().DowryRoyal; }
	const FRegimeOfficeDef* Office = XWOffices::GetOffice(World, Person);
	return Office && Office->Tier <= 2 ? XWParams::Get<FFamilyParams>().DowryOfficial : 0.0f;
}

bool HasSecretRomance(const FXWWorld& World, FPersonHandle Person)
{
	const FPersonHandle Spouse = XWKin::GetSpouse(World, Person);
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return false; }
	for (const FRelationTie& Tie : Book->Ties)
	{
		if (Tie.Target.Kind != ENetNodeKind::Person) { continue; }
		if (Spouse.IsSet() && Tie.Target.AsPerson() != Spouse && Tie.HasLabel(TEXT("Lover"))) { return true; }   // 婚外情
		if (Tie.GetCount(TEXT("Fling")) > 0) { return true; }   // 露水情缘
		if (IsForbiddenPair(World, Person, Tie.Target.AsPerson()) && Tie.GetCount(TEXT("ForbiddenFound")) == 0) { return true; }   // 还没败露的禁忌之恋
	}
	return false;
}

bool ExposeSecretRomance(FXWWorld& World, FPersonHandle Person)
{
	const FPersonHandle Spouse = XWKin::GetSpouse(World, Person);
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return false; }
	bool bCheated = false;
	TArray<FPersonHandle> Forbidden;
	for (const FRelationTie& Tie : Book->Ties)
	{
		const FPersonHandle T = Tie.Target.AsPerson();
		if (!T.IsSet()) { continue; }
		if (Spouse.IsSet() && T != Spouse && (Tie.HasLabel(TEXT("Lover")) || Tie.GetCount(TEXT("Fling")) > 0)) { bCheated = true; }
		if (IsForbiddenPair(World, Person, T) && Tie.GetCount(TEXT("ForbiddenFound")) == 0) { Forbidden.Add(T); }
	}
	if (bCheated)
	{
		FWorldEvent Cheated;   // 配偶发现他有了别人（家族卡的反应照旧）
		Cheated.Kind = EWorldEventKind::Cheated;
		Cheated.Person = Spouse;
		Cheated.Other = Person;
		Cheated.Count = 1;
		XWEvents::Note(World, MoveTemp(Cheated));
	}
	for (FPersonHandle T : Forbidden) { MarkForbiddenFound(World, Person, T); }
	return bCheated || Forbidden.Num() > 0;
}

FPersonHandle GetMostCherished(const FXWWorld& World, FPersonHandle Person)
{
	TArray<FPersonHandle> Candidates;
	TArray<const FRelationTie*> Ties;
	RomPeopleTies(World, Person, Ties);
	for (const FRelationTie* T : Ties) { Candidates.AddUnique(T->Target.AsPerson()); }
	TArray<FPersonHandle> Kids;
	XWKin::GetChildren(World, Person, Kids);
	for (FPersonHandle K : Kids) { if (RomAlive(World, K)) { Candidates.AddUnique(K); } }
	Candidates.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	FPersonHandle Best;
	float BestCare = 0.0f;
	for (FPersonHandle C : Candidates)
	{
		if (C == Person) { continue; }
		const float Care = XWBonds::GetCare(World, Person, C);
		if (Care > BestCare) { Best = C; BestCare = Care; }
	}
	return Best;
}

void BreakOath(FXWWorld& World, FPersonHandle Breaker, FPersonHandle Other)
{
	if (!RomHas(World, Breaker, TEXT("SwornSibling"), Other)) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Breaker), TEXT("SwornSibling"), FNetNode::Of(Other), false, TEXT("OathBroken"));
	XWNetwork::Add(World, FNetNode::Of(Other), TEXT("Resentment"), FNetNode::Of(Breaker), RP().OathBrokenResentment, TEXT("OathBroken"), FNetNode::Of(Breaker));
	RomNote(World, EWorldEventKind::OathBroken, Breaker, Other);
}

float GetDamageDealtFactor(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(A));
	if (!Book) { return 1.0f; }
	const int32 Turn = World.GetCurrentTurn();
	const int32 Keep = FMath::Max(1, World.CombatParams.DisengageTurns);
	float Pct = 0.0f;
	for (const FRelationTie& Tie : Book->Ties)
	{
		const FPersonHandle L = Tie.Target.AsPerson();
		if (!L.IsSet()) { continue; }
		const FRelationCounter* Saw = Tie.Counters.FindByPredicate([](const FRelationCounter& X) { return X.Id == TEXT("SawFall"); });
		if (Saw && Saw->Count > 0 && Saw->LastTurn == Turn) { Pct = FMath::Max(Pct, RP().BattleFuryPct); }   // 爱的人在面前倒下：狂怒
		if (!Tie.HasLabel(TEXT("Lover")) && !Tie.HasLabel(TEXT("Soulmate"))) { continue; }
		const int32 Struck = RomCounterTurn(World, L, B, TEXT("Struck"));
		if (Struck != INDEX_NONE && Turn - Struck < Keep) { Pct = FMath::Max(Pct, Tie.HasLabel(TEXT("Soulmate")) ? RP().BattleSoulmatePct : RP().BattleLoverPct); }
	}
	return 1.0f + Pct / 100.0f;
}

float GetDamageTakenFactor(const FXWWorld& World, FPersonHandle B)
{
	const FPerson* PB = RomAlive(World, B);
	const FRelationBook* Book = PB && PB->IsOnMap() ? XWNetwork::FindBook(World, FNetNode::Of(B)) : nullptr;
	if (!Book) { return 1.0f; }
	const int32 Turn = World.GetCurrentTurn();
	const int32 Keep = FMath::Max(1, World.CombatParams.DisengageTurns);
	float Pct = 0.0f;
	for (const FRelationTie& Tie : Book->Ties)
	{
		const bool bSworn = Tie.HasLabel(TEXT("SwornSibling"));
		if (!bSworn && !Tie.HasLabel(TEXT("Friend")) && !Tie.HasLabel(TEXT("BestFriend"))) { continue; }
		const FPerson* G = RomAlive(World, Tie.Target.AsPerson());
		if (!G || !G->IsOnMap() || G->IsIncapacitated() || G->Civilization != PB->Civilization || G->LastEngagedTurn == INDEX_NONE || Turn - G->LastEngagedTurn >= Keep) { continue; }
		if (World.GetGrid().GetDistance(G->TileIndex, PB->TileIndex) > 1) { continue; }
		Pct = FMath::Max(Pct, bSworn ? RP().BattleSwornGuardPct : RP().BattleFriendGuardPct);
	}
	return FMath::Max(0.0f, 1.0f - Pct / 100.0f);
}

void TickYear(FXWWorld& World)
{
	TickYears(World);
	TickAdmiration(World);
	TickLust(World);
	TickSworn(World);
	TickAdmirers(World);
	TickJealousy(World);
	TickGrief(World);
	TickForbidden(World);
	TickAdoption(World);
}

void TickTurn(FXWWorld& World)
{
	const FRomanceParams& Pa = RP();
	const int32 Turn = World.GetCurrentTurn();
	for (const FErrand& E : World.Errands.List)   // 美人计：派去的人每回合有几率弄假成真
	{
		if (E.Status != EErrandStatus::Active || E.Goal != TEXT("Honeytrap")) { continue; }
		const FPersonHandle Target = E.Target.AsPerson();
		if (!RomAlive(World, E.Leader) || !RomAlive(World, Target) || RomHash(E.Leader, Turn * 31 + E.Id) >= Pa.SeducedChance) { continue; }
		XWNetwork::AddCount(World, FNetNode::Of(E.Leader), FNetNode::Of(Target), TEXT("Seduced"));
		XWNetwork::Add(World, FNetNode::Of(E.Leader), TEXT("Love"), FNetNode::Of(Target), Pa.SeducedLove, TEXT("Honeytrap"));
	}
}

void DescribePair(const FXWWorld& World, FPersonHandle A, FPersonHandle B, TArray<FString>& OutLines)
{
	OutLines.Add(FString::Printf(TEXT("  orientation %s -> %s, attracted %d / %d, crush %d / %d, lust %.0f / %.0f, admirer %d, custom allows %d"),
		GetOrientationId(XWBonds::GetOrientation(World, A)), GetOrientationId(XWBonds::GetOrientation(World, B)),
		XWBonds::IsAttracted(World, A, B) ? 1 : 0, XWBonds::IsAttracted(World, B, A) ? 1 : 0, HasCrush(World, A, B) ? 1 : 0, HasCrush(World, B, A) ? 1 : 0,
		RomGet(World, A, TEXT("Lust"), B), RomGet(World, B, TEXT("Lust"), A), IsAdmirer(World, A, B) ? 1 : 0, CustomAllows(World, A, B) ? 1 : 0));
}

} // namespace XWRomance
