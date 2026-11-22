// Copyright Epic Games, Inc. All Rights Reserved.

// 规则兜底的王（第一版落地 L8c5，2026-10-26 用户定；方案 Plans/方案草稿/L8c-规则兜底-完整版.md 第十七节）：
// 别国的王用的就是主角那一套（奏章、听令、敕令；精力 D1-4 删了）。这里是王拿主意的那几处：外交态度、朱批、答讨价还价、下敕令（挑敕令组合）。
// 候选按王看得见的人、城、国列（一回合建一次「朝廷」），做法、底权、考量在 AI/Options.csv、AI/Considerations.csv。

#include "World/CourtDay.h"
#include "World/AIDecisions.h"

#include "Algo/StableSort.h"
#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/AIRules.h"
#include "World/AIUtility.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Bonds.h"
#include "World/Captives.h"
#include "World/Cases.h"
#include "World/Documents.h"
#include "World/CityPlans.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Disasters.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Authority.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/Pacts.h"
#include "World/Regime.h"
#include "World/RegimeTypes.h"
#include "World/Policies.h"
#include "World/Relations.h"
#include "World/Adam.h"
#include "World/Exploration.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Rules.h"
#include "World/Institutions.h"
#include "World/Serenity.h"
#include "World/Tastes.h"
#include "World/XWWorld.h"
#include "World/Pantheon.h"

namespace XWAICourtImpl   // 有名字（不用匿名）：合并编译时和别的 .cpp 的同名小工具（Threshold……）不撞
{
	const FName EdictDecision(TEXT("King.Edict"));
	const FName BundleDecision(TEXT("King.EdictBundle"));
	const FName RescriptDecision(TEXT("King.Rescript"));
	const FName BargainDecision(TEXT("King.Bargain"));
	const FName ApproachDecision(TEXT("King.Approach"));
	const FName SchemeDecision(TEXT("King.Scheme"));
	const FName NothingOption(TEXT("Nothing"));

	float Threshold(const TCHAR* Key) { return XWAIRules::GetThreshold(Key); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }
	FNetNode N(FCivilizationHandle C) { return FNetNode::Of(C); }
	float Tend(const FXWWorld& World, FPersonHandle P, ETendency T) { return XWAIUtility::GetTendency(World, P, T); }

	// --- 外交态度（关系网络：国 → 国，五种身份同一时间只有一种） --------------------------

	/** 态度在关系网络里是一个数（2.0 落地 B8-1：原来五个标签并成一个）：值 = 态度序号 + 1，0 = 还没定 */
	const FName ApproachKind(TEXT("Approach"));
	const TCHAR* const ApproachOptions[] = { TEXT("Neutral"), TEXT("Friendly"), TEXT("Guarded"), TEXT("Hostile"), TEXT("Afraid") };

	// --- 朝廷：这一回合王看得见的（规则兜底一回合建一次，候选从这里读） --------------------

	struct FCourtPerson
	{
		FPersonHandle H;
		/** 王对他：喜爱（好感、爱慕取大）、怨（记仇）、不信（50 − 信任，× 2） */
		float Fond = 0.0f, Grudge = 0.0f, Distrust = 0.0f;
		/** 他对王：恩、恨（`XWAuthority::GetRegard`） */
		float Grace = 0.0f, Hate = 0.0f;
		/** 王对他的爱慕、情欲取大（拆散、驳婚看它） */
		float Desire = 0.0f;
		int32 Tier = 0;
		bool bDefied = false, bFavorite = false, bBusy = false, bKin = false, bOnMap = false;
		/** 侍奉没满不离岗（`XWRules::IsHeldByService`）：建朝廷时一人判一次，挑差事领头都跳过（第 133、136 问甲；性能：原来每挑一次判一遍 CanPromote） */
		bool bHeldByService = false;
	};

	struct FCourt
	{
		FCivilizationHandle Civ;
		FPersonHandle King;
		const FCivilization* Data = nullptr;
		TArray<FCourtPerson> People;
		TArray<FCivilizationHandle> Known;
		TArray<FCityHandle> Cities;
		/** 别国的王与二级以上职位（密谕、联姻的对象） */
		TArray<FPersonHandle> Foreign;
		/** 本国关着的别国人、被别国关着的本国人、营地里的族人 */
		TArray<FPersonHandle> Held, OursHeld;
		float Gold = 0.0f, Divinity = 0.0f, Legitimacy = 50.0f, Unrest = 0.0f;
		bool bThreatened = false;
		bool bMilitary = false;
		float Power = 1.0f;
		/** 以玩家的身份跑（主角托管长跑，L8c5b）：令以主角的名义、来源玩家下 */
		bool bAsPlayer = false;
	};

	FCourt*& Court() { static FCourt* P = nullptr; return P; }

	// --- 敕令组合（L9c 回合时间，2026-10-31 用户定；AI/EdictBundles.csv）：规则兜底的王一回合挑一组、一次下完（第 116 问起大模型不挑决策） ----------

	struct FEdictBundleDef
	{
		FName Id;
		TArray<FName> Edicts;
		int32 Max = 3;
	};

	TMap<FName, FEdictBundleDef>& BundleMap() { static TMap<FName, FEdictBundleDef> M; return M; }
	bool& BundlesLoaded() { static bool b = false; return b; }
	void GenerateBundle(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out);

	void LoadEdictBundles(TArray<FString>& OutErrors)
	{
		TMap<FName, FEdictBundleDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("AI/EdictBundles.csv"), { TEXT("Bundle"), TEXT("Edicts"), TEXT("Max") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FEdictBundleDef B;
				B.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Bundle"))));
				B.Max = FMath::Max(1, FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Max")))));
				TArray<FString> Parts;
				T.Get(Row, T.FindColumn(TEXT("Edicts"))).ParseIntoArray(Parts, TEXT("|"));
				for (FString& Part : Parts)
				{
					Part.TrimStartAndEndInline();
					if (!XWEdicts::Find(FName(*Part))) { OutErrors.Add(T.Where(Row, TEXT("Edicts")) + TEXT(" unknown edict: ") + Part); continue; }
					B.Edicts.AddUnique(FName(*Part));
				}
				if (B.Id.IsNone() || B.Id == NothingOption) { OutErrors.Add(T.Where(Row, TEXT("Bundle")) + TEXT(" bad bundle id")); continue; }
				FXWAIOptionRegistrar(*BundleDecision.ToString(), *B.Id.ToString(), &GenerateBundle);   // 做法（底权、考量）在 AI/Options.csv 的 King.EdictBundle 行
				Out.Add(B.Id, MoveTemp(B));
			}
		}
		BundleMap() = MoveTemp(Out);
		BundlesLoaded() = true;
	}

	FXWDataTableRegistrar GEdictBundles(TEXT("AIEdictBundles"), [](TArray<FString>& OutErrors) { LoadEdictBundles(OutErrors); });

	/** 组合表读进来：各组合的做法在读表时才登记，挑组合之前一定要先读（b50n 后第一次取样 p300w 漏了，整局只挑「不下」） */
	void EnsureBundles()
	{
		if (!BundlesLoaded()) { TArray<FString> Errors; LoadEdictBundles(Errors); XWData::LogErrors(TEXT("AIEdictBundles"), Errors); }
	}

	const FEdictBundleDef* FindBundle(FName Id)
	{
		EnsureBundles();
		return BundleMap().Find(Id);
	}

	/** 这一回合出好、打好分的敕令候选（RunEdicts / 预览时开着；挑组合的候选从这里取） */
	const TArray<FAIScored>*& EdictPool() { static const TArray<FAIScored>* P = nullptr; return P; }

	/** 组合里下哪几条：候选已按档、权从高到低排好，组里每道敕令取最好的一条（权 > 0），取前 Max 道 */
	void SelectBundle(const TArray<FAIScored>& Pool, const FEdictBundleDef& B, TArray<const FAIScored*>& Out)
	{
		TSet<FName> Seen;
		for (const FAIScored& S : Pool)
		{
			if (Out.Num() >= B.Max) { break; }
			const FName Opt = S.Candidate.Option;
			if (S.Weight <= 0.0f || S.Candidate.Commands.Num() == 0 || Seen.Contains(Opt) || !B.Edicts.Contains(Opt)) { continue; }
			Seen.Add(Opt);
			Out.Add(&S);
		}
	}

	const FCourtPerson* FindPerson(const FCourt& C, FPersonHandle H) { return C.People.FindByPredicate([H](const FCourtPerson& X) { return X.H == H; }); }

	float RatioTo(const FXWWorld& World, const FCourt& C, FCivilizationHandle Other)
	{
		return C.Power / FMath::Max(1.0f, XWPacts::GetPower(World, Other));
	}

	void BuildCourt(const FXWWorld& World, FCivilizationHandle Civ, FCourt& Out)
	{
		const bool bAsPlayer = Out.bAsPlayer;
		Out = FCourt();
		Out.bAsPlayer = bAsPlayer;
		Out.Civ = Civ;
		Out.King = bAsPlayer ? World.GetProtagonist() : World.GetRulerOf(Civ);
		Out.Data = World.GetEntities().FindCivilization(Civ);
		if (!Out.Data || !Out.King.IsSet()) { return; }
		Out.Gold = XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold);
		Out.Divinity = XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Divinity);
		Out.Legitimacy = XWAuthority::GetLegitimacy(World, Civ);
		Out.Power = FMath::Max(1.0f, XWPacts::GetPower(World, Civ));
		World.GetCities().GetCitiesOf(Civ, Out.Cities);
		int32 Uneasy = 0;
		for (FCityHandle H : Out.Cities) { if (XWSerenity::ComputeCityMorale(H, World).Level >= ESerenityLevel::Uneasy) { ++Uneasy; } }
		Out.Unrest = Out.Cities.Num() > 0 ? (float)Uneasy / Out.Cities.Num() : 0.0f;
		// 主战：立着的国策让规则兜底多派征讨队（倾向调高 MaxExpeditions，原方针「军事」2026-11-08 删，D2-2）
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		Out.bMilitary = CivData && XWAIRules::GetThreshold(TEXT("MaxExpeditions"), CivData) > XWAIRules::GetThreshold(TEXT("MaxExpeditions"));

		const FNetNode King = FNetNode::Of(Out.King);
		for (FPersonHandle H : Out.Data->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || H == Out.King || !XWLifeStage::IsAdult(*P)) { continue; }
			const FOfficeDef* Office = XWOffices::GetOffice(World, H);
			const bool bTie = XWNetwork::FindTie(World, King, FNetNode::Of(H)) != nullptr;
			const bool bKin = XWKin::IsCloseKin(World, Out.King, H);
			if (!Office && !bTie && !bKin) { continue; }   // 王看得见的：有职位的、和王有往来的、王的近亲
			FCourtPerson X;
			X.H = H;
			X.Fond = FMath::Max(XWBonds::GetEffective(World, Out.King, TEXT("Affection"), H), XWBonds::GetEffective(World, Out.King, TEXT("Love"), H));
			X.Desire = FMath::Max(XWBonds::GetEffective(World, Out.King, TEXT("Love"), H), XWBonds::GetEffective(World, Out.King, TEXT("Lust"), H));
			X.Grudge = XWBonds::GetGrudge(World, Out.King, H);
			X.Distrust = FMath::Clamp(50.0f - XWBonds::GetEffective(World, Out.King, TEXT("Trust"), H), 0.0f, 50.0f) * 2.0f;
			const FKingRegard R = XWAuthority::GetRegard(World, H, Out.King);
			X.Grace = R.Grace;
			X.Hate = R.Hate;
			X.Tier = Office ? (XWOffices::IsKingLevel(*Office) ? 2 : 3) : 0;   // 2.0 落地 B7：王任免的官（三品以上、总督）算原来的二级
			X.bDefied = World.Edicts.Defiances.ContainsByPredicate([&](const FEdictDefiance& D) { return D.Civ == Civ && D.Person == H; });
			X.bFavorite = XWNetwork::HasLabel(World, King, TEXT("Favorite"), FNetNode::Of(H));
			X.bBusy = XWErrands::IsBusy(World, H);
			X.bHeldByService = XWRules::IsHeldByService(World, H);
			X.bKin = bKin;
			X.bOnMap = P->IsOnMap() && P->IsStanding();
			Out.People.Add(X);
		}

		XWDiplomacy::GetKnownCivilizations(World, Civ, Out.Known);
		Out.Known.RemoveAll([&World](FCivilizationHandle K) { return !World.GetEntities().FindCivilization(K) || !World.GetRulerOf(K).IsSet(); });
		for (FCivilizationHandle K : Out.Known)
		{
			if (XWRelations::IsAtWar(World.GetEntities(), Civ, K) && XWPacts::GetPower(World, K) * Threshold(TEXT("ThreatPowerRatio")) > Out.Power) { Out.bThreatened = true; }
			const FCivilization* KC = World.GetEntities().FindCivilization(K);
			const FPersonHandle KK = World.GetRulerOf(K);
			Out.Foreign.Add(KK);
			for (FPersonHandle H : KC->People)
			{
				const FOfficeDef* O = H != KK ? XWOffices::GetOffice(World, H) : nullptr;
				if (O && XWOffices::IsKingLevel(*O)) { Out.Foreign.Add(H); }
			}
		}
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.IsMonster()) { return; }
			if (XWCaptives::IsCaptive(World, H))
			{
				const FCivilizationHandle Captor = XWCaptives::GetCaptor(World, H);
				if (Captor == Civ && P.Civilization != Civ) { Out.Held.Add(H); }
				else if (P.Civilization == Civ && Captor.IsSet() && Captor != Civ) { Out.OursHeld.Add(H); }
			}
		});
		Out.Held.Sort();
		Out.OursHeld.Sort();
	}

	// --- 外交态度 --------------------------------------------------------------------

	struct FApproachCtx { FCivilizationHandle Other; };
	FApproachCtx*& ApproachCtx() { static FApproachCtx* P = nullptr; return P; }


	// --- 进攻倾向（第一版落地 L8c8-3，用户加）：政体 + 国教的教义（AI/AttackLeans.csv）+ 王的性格 ----------


	float Aggression(const FXWWorld& World, FCivilizationHandle Civ)
	{
		float V = 1.0f;
		// 政体、国教教义的那两项 2026-11-08 删（D2-5、D2-7：政体固定一套、教义没了；`AI/AttackLeans.csv` 删）
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (King.IsSet())   // 胆量、记仇、野心往上，理智、慈悲往下；都是 50 时为 0
		{
			auto D = [&](ETendency K) { return Tend(World, King, K) - 50.0f; };
			V += Threshold(TEXT("AggressionTendencyScale")) * (D(ETendency::Boldness) + D(ETendency::Vengeance) + D(ETendency::Ambition) - D(ETendency::Rationality) - D(ETendency::Compassion)) / 250.0f;
		}
		return FMath::Clamp(V, Threshold(TEXT("AggressionMin")), Threshold(TEXT("AggressionMax")));
	}

	void GenerateApproach(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FCourt* C = Court();
		const FApproachCtx* X = ApproachCtx();
		if (!C || !X || C->King != Actor) { return; }
		int32 Index = INDEX_NONE;
		for (int32 I = 0; I < (int32)EAIApproach::Num; ++I) { if (Option == ApproachOptions[I]) { Index = I; } }
		if (Index == INDEX_NONE) { return; }
		const EAIApproach Approach = (EAIApproach)Index;
		FAICandidate Cand;
		Cand.Target = N(X->Other);
		Cand.bCurrent = XWAIDecisions::GetApproach(World, C->Civ, X->Other) == Approach;
		const bool bWar = XWRelations::IsAtWar(World.GetEntities(), C->Civ, X->Other);
		const bool bAlly = XWPacts::AreAllies(World, C->Civ, X->Other);
		const FPersonHandle TheirKing = World.GetRulerOf(X->Other);
		Cand.Inputs.Add(TEXT("Opinion"), XWDiplomacy::GetOpinion(World, C->Civ, X->Other));
		Cand.Inputs.Add(TEXT("Power"), RatioTo(World, *C, X->Other));
		Cand.Inputs.Add(TEXT("KingGrudge"), TheirKing.IsSet() ? XWBonds::GetGrudge(World, C->King, TheirKing) : 0.0f);
		{
			// 敌意（L8c8-1，用户定 1 甲）：边境摩擦 + 半份两个王之间的仇 − 关系值（L9c 相遇与打仗：只算 EnmityOpinionShare 成）；考量 A.Dislike 读它
			const FOpinionBreakdown Opinion = XWDiplomacy::ComputeOpinion(World, C->Civ, X->Other);
			const float Border = -Opinion.Contributions[(int32)EOpinionSource::BorderTension];
			const float Enmity = Border + Threshold(TEXT("EnmityKingGrudge")) * Cand.Inputs.FindRef(TEXT("KingGrudge")) - Threshold(TEXT("EnmityOpinionShare")) * Opinion.Total;
			Cand.Inputs.Add(TEXT("Enmity"), FMath::Clamp(Enmity, 0.0f, 100.0f));
		}
		const float Agg = Aggression(World, C->Civ);   // 进攻倾向（L8c8-3）：好战的国更容易敌对、不容易只戒备
		if (Approach == EAIApproach::Hostile) { Cand.Weight *= Agg; }
		if (Approach == EAIApproach::Guarded) { Cand.Weight *= FMath::Max(0.0f, 2.0f - Agg); }
		if (bWar && (Approach == EAIApproach::Hostile || Approach == EAIApproach::Afraid)) { Cand.Weight *= Threshold(TEXT("ApproachWarBoost")); }   // 在打仗：敌对或畏惧
		if (bAlly && Approach == EAIApproach::Friendly) { Cand.Weight *= Threshold(TEXT("ApproachAllyBoost")); }
		Out.Add(MoveTemp(Cand));
	}

	void UpdateApproaches(FXWWorld& World, FCourt& C)
	{
		const bool bYear = XWAging::IsNewYear(World);
		for (FCivilizationHandle Other : C.Known)
		{
			const bool bHas = XWNetwork::Get(World, N(C.Civ), ApproachKind, N(Other)) > 0.0f;   // 每年年头重定；刚认识的当场定
			if (bHas && !bYear) { continue; }
			FApproachCtx X{ Other };
			ApproachCtx() = &X;
			FAIScored Picked;
			const bool bOk = XWAIUtility::PickAmong(World, C.King, ApproachDecision, [](const FAICandidate&) { return true; }, (uint32)Other.Index, Picked, true, true);   // 取最高（同方针）
			ApproachCtx() = nullptr;
			if (!bOk) { continue; }
			for (int32 I = 0; I < (int32)EAIApproach::Num; ++I)
			{
				if (Picked.Candidate.Option != ApproachOptions[I]) { continue; }
				const float Now = XWNetwork::Get(World, N(C.Civ), ApproachKind, N(Other));
				if (Now != (float)(I + 1)) { XWNetwork::Add(World, N(C.Civ), ApproachKind, N(Other), (float)(I + 1) - Now, TEXT("Approach")); }
			}
		}
	}

	// --- 讨价还价（听令开出条件，规则兜底的王当场答） --------------------------------------

	struct FBargainCtx { FPersonHandle Actor; const TArray<FBargainTerm>* Terms = nullptr; };
	FBargainCtx*& BargainCtx() { static FBargainCtx* P = nullptr; return P; }

	void GenerateBargain(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FBargainCtx* X = BargainCtx();
		if (!X || !X->Terms) { return; }
		const FPerson* P = World.GetEntities().FindPerson(X->Actor);
		const float Divinity = P ? XWHoldings::Get(World, FHolder::Treasury(P->Civilization), EYieldType::Divinity) : 0.0f;
		float Cost = 0.0f;   // 这些条件王心里值多少（0 ~ 1 左右）
		for (const FBargainTerm& T : *X->Terms)
		{
			switch (T.Kind)
			{
			case EBargainTerm::Reward:    Cost += Divinity > 0.0f ? T.Divinity / Divinity : 1.0f; break;
			case EBargainTerm::Spare:     Cost += XWBonds::GetGrudge(World, Actor, T.Spared) / 100.0f; break;
			case EBargainTerm::Gift:      Cost += Threshold(TEXT("BargainGiftCost")); break;
			case EBargainTerm::Favor:
			case EBargainTerm::Promise:   Cost += Threshold(TEXT("BargainPromiseCost")); break;
			default:                      Cost += Threshold(TEXT("BargainOtherCost")); break;
			}
		}
		FAICandidate Cand;
		Cand.Target = FNetNode::Of(X->Actor);
		Cand.Inputs.Add(TEXT("Cost"), Cost);
		Out.Add(MoveTemp(Cand));
	}

	bool AnswerBargain(const FXWWorld& World, FPersonHandle King, FPersonHandle Actor, const FXWCommand& Command, const TArray<FBargainTerm>& Terms)
	{
		FBargainCtx X{ Actor, &Terms };
		BargainCtx() = &X;
		FAIScored Picked;
		const bool bOk = XWAIUtility::PickAmong(World, King, BargainDecision, [](const FAICandidate&) { return true; }, (uint32)Actor.Index, Picked);
		BargainCtx() = nullptr;
		return bOk && Picked.Candidate.Option == TEXT("Accept");
	}

	struct FBargainHook { FBargainHook() { XWObedience::SetBargainAnswerer(&AnswerBargain); } } GBargainHook;

	// --- 朱批 ------------------------------------------------------------------------

	struct FRescriptCtx { const FMemorial* M = nullptr; bool bWorks = false; };
	FRescriptCtx*& RescriptCtx() { static FRescriptCtx* P = nullptr; return P; }

	/** 这本奏章合不合王的心思（0 ~ 1；按事由看王的倾向与关系，写在卡上） */
	float CauseFit(const FXWWorld& World, const FCourt& C, const FMemorial& M)
	{
		const FName Cause = M.Cause;
		auto T = [&](ETendency K) { return Tend(World, C.King, K) / 100.0f; };
		if (Cause == TEXT("Impeach"))
		{
			const FCourtPerson* S = FindPerson(C, M.Subject);
			return FMath::Clamp((S ? FMath::Max3(S->Grudge, S->Distrust * Threshold(TEXT("RescriptDistrustWeight")), S->Hate) : 0.0f) / 100.0f, 0.0f, 1.0f);   // 王本来就记他的仇、不信他、他恨王才准
		}
		if (Cause == TEXT("Marriage"))
		{
			const FCourtPerson* A = FindPerson(C, M.Author);
			const FCourtPerson* B = FindPerson(C, M.Subject);
			if ((A && A->Desire >= Threshold(TEXT("RescriptJealousLine"))) || (B && B->Desire >= Threshold(TEXT("RescriptJealousLine")))) { return 0.0f; }   // 王自己爱着其中一个：不准
			return Threshold(TEXT("RescriptMarriageBase")) + Threshold(TEXT("RescriptMarriageWarmth")) * T(ETendency::Warmth);
		}
		if (Cause == TEXT("Petition") || Cause == TEXT("SacrificePlea")) { return T(ETendency::Compassion); }
		if (Cause == TEXT("FactionPetition")) { return 1.0f - T(ETendency::Boldness); }
		if (Cause == TEXT("RemissionRequest") || Cause == TEXT("ReliefRequest")) { return T(ETendency::Compassion) * (C.Gold >= Threshold(TEXT("EdictRichGold")) * Threshold(TEXT("ReliefRichShare")) ? 1.0f : Threshold(TEXT("ReliefPoorWill"))); }
		if (Cause == TEXT("BuildPlan")) { return Threshold(TEXT("RescriptPlanBase")) + Threshold(TEXT("RescriptPlanRationality")) * T(ETendency::Rationality); }
		if (Cause == TEXT("ForeignDeal"))   // 外交来书（只有犹格文明收，L8c5b）：照估价答
		{
			FDealOffer Offer;
			return XWDiplomacy::FindDealOffer(World, M.Proposal.TargetCiv, C.Civ, Offer) && XWDiplomacy::EvaluateDeal(World, C.Civ, M.Proposal.TargetCiv, Offer.Gives, Offer.Wants, Offer.bDemand).bAccept ? 1.0f : 0.0f;
		}
		if (Cause == TEXT("ForeignPeace")) { return XWDiplomacy::GetWarWeariness(World, C.Civ) >= Threshold(TEXT("PeaceWarWeariness")) ? 1.0f : Threshold(TEXT("RescriptForeignNoWill")); }
		if (Cause == TEXT("ForeignAlliance")) { return XWAIDecisions::GetApproach(World, C.Civ, M.Proposal.TargetCiv) == EAIApproach::Friendly ? 1.0f : Threshold(TEXT("RescriptForeignNoWill")); }   // 别国来请结盟（托管长跑，L8c7-2）：友好就准
		return Threshold(TEXT("RescriptDefaultWill"));   // 探索的请示等：照他的
	}

	void GenerateRescript(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FCourt* C = Court();
		const FRescriptCtx* X = RescriptCtx();
		if (!C || !X || !X->M || C->King != Actor) { return; }
		const FMemorial& M = *X->M;
		EMemorialVerdict V = EMemorialVerdict::Num;
		if (!XWData::FindEnumByName(Option.ToString(), &GetMemorialVerdictId, V) || !XWMemorials::CanRescript(World, C->Civ, M.Id, V)) { return; }
		if ((V == EMemorialVerdict::Approve) && M.Proposal.IsSet() && !X->bWorks) { return; }   // 准了也办不成
		const FMemorialCauseDef* Cause = XWMemorials::FindCause(M.Cause);
		if ((Cause && Cause->bReadOnly) != (V == EMemorialVerdict::Read) && V != EMemorialVerdict::Hold) { return; }   // 只阅的只有「阅」（犹格文明的禀报、表，L8c5b）
		FAICandidate Cand;
		Cand.Target = FNetNode::Of(M.Author);
		Cand.Id = M.Cause;
		Cand.Inputs.Add(TEXT("Fit"), CauseFit(World, *C, M));
		const FCourtPerson* A = FindPerson(*C, M.Author);
		Cand.Inputs.Add(TEXT("Distrust"), A ? A->Distrust : 50.0f);
		FXWCommand Cmd;
		Cmd.Verb = ECommandVerb::Rescript;
		Cmd.Issuer = C->King;
		Cmd.Source = C->bAsPlayer ? ECommandSource::Player : ECommandSource::Rule;
		Cmd.Id = Option;
		Cmd.Slot = M.Id;
		Cmd.Reason = XWText::Fmt(TEXT("Rule.Why.Rescript"), TEXT("Cause"), FText::FromName(M.Cause), TEXT("Verdict"), FText::FromName(Option));
		Cand.Commands.Add(MoveTemp(Cmd));
		Out.Add(MoveTemp(Cand));
	}

	void RunRescripts(FXWWorld& World, FCourt& C)
	{
		TArray<int32> Ids;
		for (const FMemorial& M : World.Memorials.List)
		{
			if (M.Civ == C.Civ && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held)) { Ids.Add(M.Id); }
		}
		for (int32 Id : Ids)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
			if (C.bAsPlayer && XWMemorials::GetDelegateFor(World, *M).IsSet()) { continue; }   // 玩家交了代批的那一组：回合结束由代批的人批
			if (C.bAsPlayer && !M->bInnerRead)   // 不信上奏的人：先读心声（犹格的能力，免费）
			{
				const FCourtPerson* A = FindPerson(C, M->Author);
				if (A && A->Distrust >= Threshold(TEXT("AutoReadInnerDistrust")))
				{
					FXWCommand Read;
					Read.Verb = ECommandVerb::ReadInner;
					Read.Issuer = C.King;
					Read.Source = ECommandSource::Player;
					Read.Slot = Id;
					XWCommand::Issue(World, Read);
				}
			}
			FXWCommand Proposal;
			const bool bWorks = !XWMemorials::GetProposal(World, Id, EMemorialVerdict::Approve, Proposal) || XWCommand::Check(World, Proposal).bOk;
			// 王自己批（精力 2026-11-07 删，D1-4：不再因精力不够交近臣代批）
			{
				FRescriptCtx X{ M, bWorks };
				RescriptCtx() = &X;
				FAIScored Picked;
				const bool bOk = XWAIUtility::PickAmong(World, C.King, RescriptDecision, [](const FAICandidate&) { return true; }, (uint32)Id, Picked);
				RescriptCtx() = nullptr;
				if (bOk && Picked.Candidate.Commands.Num() > 0)
				{
					XWCommand::Issue(World, Picked.Candidate.Commands[0]);
				}
				if (bOk) { XWDiag::Count(TEXT("AIRescript"), FName(*(M->Cause.ToString() + TEXT(".") + Picked.Candidate.Option.ToString())), C.Civ.Index); }   // 长跑诊断：事由.朱批
				continue;
			}
		}
	}

	// --- 敕令 ------------------------------------------------------------------------

	FXWCommand EdictCommand(const FCourt& C, const FEdictDef& Def)
	{
		FXWCommand Cmd;
		Cmd.Verb = Def.Verb != ECommandVerb::Num ? Def.Verb : ECommandVerb::IssueEdict;
		if (Def.Verb == ECommandVerb::Num) { Cmd.Id = Def.Id; }
		Cmd.Issuer = C.King;
		Cmd.Source = C.bAsPlayer ? ECommandSource::Player : ECommandSource::Rule;
		return Cmd;
	}

	/** 一个候选：Cmd 已填好对象；Rank < 0 = 用做法表的档 */
	void Add(TArray<FAICandidate>& Out, FNetNode Target, const FXWCommand& Cmd, float Weight, TMap<FName, float>&& Inputs, int32 Rank = INDEX_NONE)
	{
		FAICandidate Cand;
		Cand.Target = Target;
		Cand.Weight = Weight;
		Cand.Rank = Rank;
		Cand.Inputs = MoveTemp(Inputs);
		Cand.Commands.Add(Cmd);
		Out.Add(MoveTemp(Cand));
	}

	TMap<FName, float> PersonInputs(const FCourtPerson& P)
	{
		TMap<FName, float> I;
		I.Add(TEXT("Fond"), P.Fond);
		I.Add(TEXT("Grudge"), P.Grudge);
		I.Add(TEXT("Distrust"), P.Distrust);
		I.Add(TEXT("Grace"), P.Grace);
		I.Add(TEXT("Hate"), P.Hate);
		I.Add(TEXT("Bad"), FMath::Max3(P.Hate, P.Grudge, P.bDefied ? Threshold(TEXT("DefiedBadness")) : 0.0f));
		I.Add(TEXT("Defied"), P.bDefied ? 1.0f : 0.0f);
		return I;
	}

	/** 承办人：没在办差事、王看得见、肯接这道敕令的人（听令照做或讨价还价，按敕令的危险度判）里按那一项四维 + 意愿挑（要走路的只挑站在地图上的） */
	FPersonHandle PickLeader(const FXWWorld& World, const FCourt& C, EAttribute Attr, FPersonHandle Except, bool bOnMap, FName Edict)
	{
		FPersonHandle Best;
		float BestScore = -BIG_NUMBER;
		for (const FCourtPerson& P : C.People)
		{
			if (P.bBusy || P.H == Except || (bOnMap && !P.bOnMap) || P.bDefied) { continue; }
			if (P.bHeldByService) { continue; }   // 侍奉没满不离岗：所有差事都不拉走在圣堂侍奉没满年限、晋升只差侍奉的人（第 133 问甲历练，第 136 问甲推到巡察、监视、对外国人与对外国的差遣）
			const FObedienceVerdict V = XWObedience::Judge(World, P.H, ECommandVerb::IssueEdict, FMath::Max(0.0f, XWEdicts::GetDanger(Edict)));
			if (V.Answer != EObedience::Obey && V.Answer != EObedience::Bargain) { continue; }
			const float Will = V.Score;
			const FPerson* Who = World.GetEntities().FindPerson(P.H);
			const float Score = Who->GetEffectiveAttribute(Attr) + Will + (V.Answer == EObedience::Obey ? 100.0f : 0.0f);   // 照做的先挑（讨价还价常开不出条件，按拖延算）
			if (Score > BestScore) { Best = P.H; BestScore = Score; }
		}
		return Best;
	}

	/**
	 * 同 PickLeader，一次挑出最好的两个（不排除谁）：要排除的那个正好是第一个时用第二个，和逐个 PickLeader(Except) 挑出来的一样（同分取先列的）。
	 * 性能（L9c）：PickLeader 每个朝中人都要判一次听令，原来每个对象各挑一遍，敌对、戒备的国多了以后密谕几道每回合一百多毫秒
	 */
	struct FLeaderPair
	{
		FPersonHandle First;
		FPersonHandle Second;
		FPersonHandle Except(FPersonHandle X) const { return First == X ? Second : First; }
	};
	FLeaderPair PickTwoLeaders(const FXWWorld& World, const FCourt& C, EAttribute Attr, bool bOnMap, FName Edict)
	{
		FLeaderPair Out;
		float BestScore = -BIG_NUMBER, SecondScore = -BIG_NUMBER;
		for (const FCourtPerson& P : C.People)
		{
			if (P.bBusy || (bOnMap && !P.bOnMap) || P.bDefied) { continue; }
			if (P.bHeldByService) { continue; }   // 侍奉没满不离岗（第 136 问甲，同 PickLeader）
			const FObedienceVerdict V = XWObedience::Judge(World, P.H, ECommandVerb::IssueEdict, FMath::Max(0.0f, XWEdicts::GetDanger(Edict)));
			if (V.Answer != EObedience::Obey && V.Answer != EObedience::Bargain) { continue; }
			const FPerson* Who = World.GetEntities().FindPerson(P.H);
			const float Score = Who->GetEffectiveAttribute(Attr) + V.Score + (V.Answer == EObedience::Obey ? 100.0f : 0.0f);
			if (Score > BestScore) { Out.Second = Out.First; SecondScore = BestScore; Out.First = P.H; BestScore = Score; }
			else if (Score > SecondScore) { Out.Second = P.H; SecondScore = Score; }
		}
		return Out;
	}

	EAIApproach ApproachTo(const FXWWorld& World, const FCourt& C, FCivilizationHandle Other) { return XWAIDecisions::GetApproach(World, C.Civ, Other); }

	TMap<FName, float> CivInputs(const FXWWorld& World, const FCourt& C, FCivilizationHandle Other)
	{
		TMap<FName, float> I;
		const EAIApproach A = ApproachTo(World, C, Other);
		I.Add(TEXT("Friendly"), A == EAIApproach::Friendly ? 1.0f : 0.0f);
		I.Add(TEXT("Hostile"), A == EAIApproach::Hostile ? 1.0f : 0.0f);
		I.Add(TEXT("Wary"), A == EAIApproach::Hostile || A == EAIApproach::Guarded ? 1.0f : 0.0f);
		I.Add(TEXT("Afraid"), A == EAIApproach::Afraid ? 1.0f : 0.0f);
		I.Add(TEXT("Calm"), A == EAIApproach::Friendly || A == EAIApproach::Neutral ? 1.0f : 0.0f);
		I.Add(TEXT("Power"), RatioTo(World, C, Other));
		I.Add(TEXT("Rich"), C.Gold);
		return I;
	}

	using FEdictFill = void (*)(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out);

	// 赏罚、任免：对象是王看得见的本国人

	void FillReward(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (const FCourtPerson& P : C.People)
		{
			const bool bPromised = World.Edicts.Promises.ContainsByPredicate([&](const FEdictPromise& X) { return X.Civ == C.Civ && X.Person == P.H && !X.Spared.IsSet(); });
			if (!bPromised && P.Tier == 0 && P.Fond < Threshold(TEXT("RewardFondLine"))) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = P.H;
			Cmd.Slot = C.Gold >= Threshold(TEXT("EdictRichGold")) && P.Fond >= Threshold(TEXT("RewardLargeFondLine")) ? 1 : 0;
			TMap<FName, float> I = PersonInputs(P);
			I.Add(TEXT("Worthy"), FMath::Max3(P.Fond, P.Tier > 0 ? Threshold(TEXT("WorthyOfficialValue")) : 0.0f, P.Tier > 0 && P.Grace < Threshold(TEXT("WorthyColdGraceLine")) ? Threshold(TEXT("WorthyColdValue")) : 0.0f));   // 喜欢的、当官的、心里不向着王的官（拉拢）
			I.Add(TEXT("Rich"), C.Gold);
			Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, MoveTemp(I), bPromised ? 2 : INDEX_NONE);   // 许诺过的先兑现
		}
	}

	void FillGrantAppeasement(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(C.Civ), Stored);
		Stored.RemoveAll([&World](FItemHandle It)
		{
			const FItemInstance* I = World.Items.Find(It);
			const FItemDef* D = I ? XWItems::FindDef(I->DefId) : nullptr;
			return !D || (D->Category != XWItems::GetAppeasementCategory() && D->Category != XWItems::GetEquipmentCategory());
		});
		if (Stored.Num() == 0) { return; }
		for (const FCourtPerson& P : C.People)
		{
			if (P.Tier == 0 && !P.bFavorite) { continue; }
			TOptional<TArray<FItemHandle>> Picks;   // 赐了能凑齐的那几件：每人只判一次（性能，L9c b50m 第 400 回合这道 1.3 秒）
			for (FItemHandle It : Stored)
			{
				const FItemInstance* I = World.Items.Find(It);
				const bool bAppeasement = I && XWItems::FindDef(I->DefId) && XWItems::FindDef(I->DefId)->Category == XWItems::GetAppeasementCategory();
				if (bAppeasement && !Picks.IsSet()) { XWRules::GetPromotionPicks(World, P.H, Picks.Emplace()); }
				if (bAppeasement ? !Picks->Contains(It) : !XWTastes::FillsNeed(World, P.H, It)) { continue; }   // 安抚物只赐拿着就能升的（L9c 第三轮 3-1）；装备照旧
				FXWCommand Cmd = EdictCommand(C, Def);
				Cmd.Target = P.H;
				Cmd.Item = It;
				Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, PersonInputs(P));
				break;
			}
		}
	}

	void FillByPerson(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out, TFunctionRef<bool(const FCourtPerson&)> Want, int32 Rank = INDEX_NONE)
	{
		for (const FCourtPerson& P : C.People)
		{
			if (!Want(P)) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = P.H;
			Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, PersonInputs(P), Rank);
		}
	}

	void FillFavor(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return !P.bFavorite && P.Fond >= Threshold(TEXT("FavorFondLine")); }); }
	void FillUnfavor(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return P.bFavorite && (P.Grudge >= Threshold(TEXT("UnfavorGrudgeLine")) || P.Distrust >= Threshold(TEXT("UnfavorDistrustLine"))); }); }
	void FillSummon(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return P.Fond >= Threshold(TEXT("SummonFondLine")) || P.Desire >= Threshold(TEXT("SummonDesireLine")); }); }
	void FillDemote(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return P.Tier >= 2 && (P.Hate >= Threshold(TEXT("DemoteHateLine")) || P.Grudge >= Threshold(TEXT("DemoteGrudgeLine")) || P.bDefied); }); }
	void FillExecute(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return P.Grudge >= Threshold(TEXT("ExecuteGrudgeLine")) || (P.bDefied && P.Grudge >= Threshold(TEXT("ExecuteDefiedGrudgeLine"))); }); }
	void FillImprison(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [](const FCourtPerson& P) { return P.bDefied || P.Grudge >= Threshold(TEXT("ImprisonGrudgeLine")); }); }
	void FillDockPay(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [&World](const FCourtPerson& P) { return (P.bDefied || P.Hate >= Threshold(TEXT("DockPayHateLine"))) && XWRevenue::GetSalary(World, P.H) > 0.0f; }); }
	void FillRecover(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out) { FillByPerson(World, C, Def, Out, [&World](const FCourtPerson& P) { return XWRevenue::GetExposed(World, P.H) > 0.0f; }, 1); }
	void FillSecretMemorial(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		FillByPerson(World, C, Def, Out, [&World, &C](const FCourtPerson& P) { return P.Grace >= Threshold(TEXT("SecretMemorialGraceLine")) && !XWNetwork::HasLabel(World, FNetNode::Of(C.King), TEXT("Eyes"), FNetNode::Of(P.H)); });
	}

	/** 成全与拆散：本国的恋人（Target 一个、People[0] 另一个） */
	void FillPairs(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const FName Id = Def.Id;
		for (const FCourtPerson& A : C.People)
		{
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(A.H));
			if (!Book) { continue; }
			for (const FRelationTie& T : Book->Ties)
			{
				const FPersonHandle B = T.Target.AsPerson();
				const FPerson* BP = World.GetEntities().FindPerson(B);
				if (!T.HasLabel(TEXT("Lover")) || !BP || BP->Civilization != C.Civ || B == C.King || !(A.H < B)) { continue; }
				const FCourtPerson* BC = FindPerson(C, B);
				const float Jealous = FMath::Max(A.Desire, BC ? BC->Desire : 0.0f);   // 王自己爱着其中一个
				const float Grudge = FMath::Max(A.Grudge, BC ? BC->Grudge : 0.0f);
				const bool bWant = Id == TEXT("PermitMarriage") ? !XWRomance::CustomAllows(World, A.H, B) && Jealous < Threshold(TEXT("PermitJealousLine")) && XWFamily::CanMarry(World, A.H, B, nullptr, /*bIgnoreCustom*/ true)
					: Id == TEXT("ForbidMarriage") ? Grudge >= Threshold(TEXT("ForbidGrudgeLine")) || Jealous >= Threshold(TEXT("ForbidJealousLine"))
					: Jealous >= Threshold(TEXT("SeparateJealousLine"));   // 拆散
				if (!bWant) { continue; }
				FXWCommand Cmd = EdictCommand(C, Def);
				Cmd.Target = BC && BC->Desire > A.Desire ? A.H : B;   // 拆散：流放情敌那一个
				Cmd.People.Add(Cmd.Target == A.H ? B : A.H);
				Cmd.Slot = 0;
				TMap<FName, float> I;
				I.Add(TEXT("Jealous"), Jealous);
				I.Add(TEXT("Grudge"), Grudge);
				Add(Out, FNetNode::Of(Cmd.Target), Cmd, 1.0f, MoveTemp(I));
			}
		}
	}

	/** 调解（L8c5t）：本国两个互相有仇怨的人（一边到 MediateFeud） */
	void FillMediate(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const float Line = XWParams::Get<FEdictParams>().MediateFeud;
		for (const FCourtPerson& A : C.People)
		{
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(A.H));
			if (!Book) { continue; }
			for (const FRelationTie& T : Book->Ties)
			{
				const FPersonHandle B = T.Target.AsPerson();
				const FPerson* BP = World.GetEntities().FindPerson(B);
				if (!BP || BP->Civilization != C.Civ || B == C.King || T.Get(TEXT("Hatred")) <= 0.0f || XWBonds::GetHate(World, A.H, B) < Line) { continue; }   // 先看存下的有没有，再读恨他多少（性能）
				FXWCommand Cmd = EdictCommand(C, Def);
				Cmd.Target = A.H;
				Cmd.People.Add(B);
				Add(Out, FNetNode::Of(A.H), Cmd, 1.0f, PersonInputs(A));
			}
		}
	}

	/** 赐婚：没成婚的官员配他喜欢、能结的人 */
	void FillArrangeMarriage(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (const FCourtPerson& A : C.People)
		{
			if (A.Tier == 0 && !A.bKin) { continue; }
			if (XWKin::GetSpouse(World, A.H).IsSet()) { continue; }
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(A.H));
			if (!Book) { continue; }
			for (const FRelationTie& T : Book->Ties)
			{
				const FPersonHandle B = T.Target.AsPerson();
				const FPerson* BP = World.GetEntities().FindPerson(B);
				if (!BP || BP->Civilization != C.Civ || B == C.King || T.Get(TEXT("Affection")) < Threshold(TEXT("ArrangeAffectionLine")) || XWKin::GetSpouse(World, B).IsSet() || !XWFamily::CanMarry(World, A.H, B)) { continue; }
				FXWCommand Cmd = EdictCommand(C, Def);
				Cmd.Target = A.H;
				Cmd.Actor = A.H;
				Cmd.People.Add(B);
				TMap<FName, float> I = PersonInputs(A);
				I.Add(TEXT("Jealous"), FMath::Max(A.Desire, FindPerson(C, B) ? FindPerson(C, B)->Desire : 0.0f));
				const bool bWooing = XWNetwork::HasLabel(World, FNetNode::Of(A.H), TEXT("AimLove"), FNetNode::Of(B)) || XWNetwork::HasLabel(World, FNetNode::Of(B), TEXT("AimLove"), FNetNode::Of(A.H));   // 求爱对着他爱的人（L8c6-7）
				Add(Out, FNetNode::Of(A.H), Cmd, bWooing ? Threshold(TEXT("GoalCourtBoost")) : 1.0f, MoveTemp(I));
				break;
			}
		}
	}

	/** 任命（换人）：把心里不向着王的官换成最向着王、没职位的人 */
	void FillAppoint(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		FPersonHandle Loyal;
		float BestGrace = -BIG_NUMBER;
		for (const FCourtPerson& P : C.People) { if (P.Tier == 0 && !P.bDefied && P.Grace - P.Hate > BestGrace) { Loyal = P.H; BestGrace = P.Grace - P.Hate; } }
		if (!Loyal.IsSet()) { return; }
		for (const FCourtPerson& P : C.People)
		{
			if (P.Tier < 2 || !(P.Hate >= Threshold(TEXT("ReplaceHateLine")) || P.Grudge >= Threshold(TEXT("ReplaceGrudgeLine")) || P.bDefied) || XWOffices::CanReplace(World, P.H, Loyal) != EReplaceOfficerResult::Ok) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.People.Add(P.H);
			Cmd.Target = Loyal;
			Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, PersonInputs(P));
		}
	}

	/** 任命王一级空着的官（只给玩家这边：别国的王每年由官职系统补，2.0 落地 B7）：没官职的人里最向着王的；一次最多看两个空缺 */
	void FillAppointOffice(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		if (!C.bAsPlayer) { return; }
		TArray<FName> Vacant;
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (Vacant.Num() >= 2 || !XWOffices::IsKingLevel(O) || O.Line == EOfficeLine::Governor || !XWOffices::IsOfficeOpen(World, C.Civ, O)) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, C.Civ, O.Id, Holders);
			if (Holders.Num() < XWOffices::GetSeatLimit(World, C.Civ, O)) { Vacant.Add(O.Id); }
		}
		for (FName Office : Vacant)
		{
			const FCourtPerson* Best = nullptr;
			for (const FCourtPerson& P : C.People)
			{
				if (P.Tier != 0 || P.bDefied || XWOffices::CanAppointOffice(World, C.Civ, P.H, Office) != EAppointOfficeResult::Ok) { continue; }
				auto Score = [&World](const FCourtPerson& X) { return X.Grace - X.Hate + (XWNetwork::HasLabelAny(World, FNetNode::Of(X.H), TEXT("AimRise")) ? Threshold(TEXT("GoalRiseAppoint")) : 0.0f); };   // 往上爬的加分（L8c6-7）
				if (!Best || Score(P) > Score(*Best)) { Best = &P; }
			}
			if (!Best) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = Best->H;
			Cmd.Id = Office;
			Add(Out, FNetNode::Of(Best->H), Cmd, 1.0f, PersonInputs(*Best));
		}
	}

	/** 分封：王的近亲（喜欢的）封到本国一座分城 */
	/** 晋爵：王喜爱到「分封」那条线的封君；削爵：恨到「降职」那条线的封君（2.0 落地 B7-5） */
	void FillPromotePeer(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		FillByPerson(World, C, Def, Out, [&World, &C](const FCourtPerson& P) { return P.Fond >= Threshold(TEXT("EnfeoffFondLine")) && XWOffices::CanChangePeerage(World, C.Civ, P.H, 1); });
	}
	void FillDemotePeer(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		FillByPerson(World, C, Def, Out, [&World, &C](const FCourtPerson& P) { return P.Hate >= Threshold(TEXT("DemoteHateLine")) && XWOffices::CanChangePeerage(World, C.Civ, P.H, -1); });
	}

	void FillEnfeoff(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (const FCourtPerson& P : C.People)
		{
			if (!P.bKin || P.Fond < Threshold(TEXT("EnfeoffFondLine"))) { continue; }
			for (FCityHandle City : C.Cities)
			{
				if (!XWOffices::CanEnfeoffTo(World, City, P.H)) { continue; }
				FXWCommand Cmd = EdictCommand(C, Def);
				Cmd.Target = P.H;
				Cmd.TargetCity = City;
				Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, PersonInputs(P));
				break;
			}
		}
	}

	// 礼仪、国策

	void FillNone(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		TMap<FName, float> I;
		I.Add(TEXT("Unrest"), C.Unrest);
		I.Add(TEXT("Legitimacy"), C.Legitimacy);
		I.Add(TEXT("Rich"), C.Gold);
		FXWCommand Cmd = EdictCommand(C, Def);
		if (Def.Id == TEXT("PrivyGrant")) { Cmd.Amount = FMath::RoundToFloat(C.Gold * Threshold(TEXT("PrivyGrantShare"))); if (Cmd.Amount < 1.0f) { return; } }
		Add(Out, FNetNode::Of(C.Civ), Cmd, 1.0f, MoveTemp(I));
	}

	/** 立国策（B2）：分 = AIWeight ×（1 + Σ 权重 ×（王的倾向 − 50）÷ 50），风味在 AI/PolicyFlavors.csv */
	float PolicyFlavor(const FXWWorld& World, FPersonHandle King, FName Policy);

	void FillEnactPolicy(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (const FPolicyDef& P : XWPolicies::GetAll())
		{
			if (P.AIWeight <= 0.0f || XWPolicies::CanEnact(World, C.Civ, P.Id) != EPolicyResult::Ok) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Id = P.Id;
			FAICandidate Cand;
			Cand.Id = P.Id;
			Cand.Weight = FMath::Max(0.05f, P.AIWeight * PolicyFlavor(World, C.King, P.Id));
			Cand.Commands.Add(Cmd);
			Out.Add(MoveTemp(Cand));
		}
	}

	/** 城：拨款、减免、采纳营建献策、闭城、开城 */
	void FillCity(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		TOptional<FLeaderPair> InspectLeaders;
		const FName Id = Def.Id;
		for (FCityHandle H : C.Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City) { continue; }
			const float CityGold = XWHoldings::Get(World, FHolder::OfCity(H), EYieldType::Gold);
			int32 Rank = INDEX_NONE;
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCity = H;
			if (Id == TEXT("Subsidize")) { if (City->bIsCapital || CityGold >= 0.0f) { continue; } Cmd.Amount = FMath::RoundToFloat(FMath::Min(C.Gold - Threshold(TEXT("SubsidyReserve")), -CityGold)); if (Cmd.Amount < 1.0f) { continue; } }   // 补平，国库留够底
			else if (Id == TEXT("Remission")) { if (!XWRevenue::CanGrantRemission(World, C.Civ, H) || CityGold >= 0.0f) { continue; } }
			else if (Id == TEXT("AdoptPlan")) { if (!XWCityPlans::FindProposed(World, H)) { continue; } }
			else if (Id == TEXT("Inspect"))
			{
				const FCourtPerson* Gov = FindPerson(C, XWGovernor::GetGovernor(World, *City));
				if (!Gov || (Gov->Distrust < Threshold(TEXT("InspectDistrustLine")) && Gov->Hate < Threshold(TEXT("InspectHateLine")))) { continue; }
				if (!InspectLeaders.IsSet()) { InspectLeaders = PickTwoLeaders(World, C, EAttribute::Intelligence, false, Def.Id); }   // 一次挑两个（性能）
				Cmd.Actor = InspectLeaders->Except(Gov->H);
				if (!Cmd.Actor.IsSet()) { continue; }
			}
			else { continue; }
			TMap<FName, float> I;
			I.Add(TEXT("Poor"), FMath::Clamp(-CityGold / 50.0f, 0.0f, 1.0f));
			I.Add(TEXT("Rich"), C.Gold);
			I.Add(TEXT("Unrest"), XWSerenity::ComputeCityMorale(H, World).Level >= ESerenityLevel::Uneasy ? 1.0f : 0.0f);
			Add(Out, FNetNode::Of(H), Cmd, 1.0f, MoveTemp(I), Rank);
		}
	}

	// 差遣、密谕

	void FillTraining(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const float Amount = FMath::RoundToFloat(FMath::Min(C.Divinity * Threshold(TEXT("TrainingDivinityShare")), Threshold(TEXT("TrainingDivinityMax"))));
		const FPersonHandle Leader = PickLeader(World, C, EAttribute::Strength, FPersonHandle(), false, Def.Id);
		if (!Leader.IsSet()) { return; }
		FXWCommand Cmd = EdictCommand(C, Def);
		Cmd.Actor = Leader;
		Cmd.Amount = Amount;
		TMap<FName, float> I;
		I.Add(TEXT("Divinity"), C.Divinity);
		Add(Out, FNetNode::Of(Leader), Cmd, 1.0f, MoveTemp(I));
	}

	void FillWatch(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		TOptional<FLeaderPair> Leaders;   // 用到才挑，一次挑两个（性能）
		for (const FCourtPerson& P : C.People)
		{
			if (P.Tier < 2 || P.Distrust < Threshold(TEXT("WatchDistrustLine"))) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = P.H;
			if (!Leaders.IsSet()) { Leaders = PickTwoLeaders(World, C, EAttribute::Agility, false, Def.Id); }
			Cmd.Actor = Leaders->Except(P.H);
			if (!Cmd.Actor.IsSet()) { return; }
			Add(Out, FNetNode::Of(P.H), Cmd, 1.0f, PersonInputs(P));
		}
	}

	/** 对别国的人下的密谕：收买、离间、扶植、美人计、刺杀、丑闻、以情为质 */
	void FillForeignPerson(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const FName Id = Def.Id;
		TOptional<FPersonHandle> Leader;   // 谁去不看对象：用到才挑、只挑一次（性能）
		TMap<FCivilizationHandle, TMap<FName, float>> InputsByCiv;   // 对象那一国的局面：每国只算一次（性能）
		for (FPersonHandle H : C.Foreign)
		{
			const FPerson* T = World.GetEntities().FindPerson(H);
			if (!T || !T->Civilization.IsSet()) { continue; }
			const EAIApproach A = ApproachTo(World, C, T->Civilization);
			if (A != EAIApproach::Hostile && A != EAIApproach::Guarded) { continue; }
			const bool bKing = World.GetRulerOf(T->Civilization) == H;
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = H;
			if (Id == TEXT("SowDiscord") || Id == TEXT("Proxy") || Id == TEXT("Bribe")) { if (bKing) { continue; } }
			if (Id == TEXT("Assassinate") && !(bKing && XWRelations::IsAtWar(World.GetEntities(), C.Civ, T->Civilization))) { continue; }
			if (Id == TEXT("Scandal")) { if (!XWRomance::HasSecretRomance(World, H)) { continue; } Cmd.bFlag = true; }
			if (Id == TEXT("Bribe")) { Cmd.Amount = FMath::RoundToFloat(FMath::Max(Threshold(TEXT("EdictBribeGold")), 0.0f)); if (C.Gold < Cmd.Amount * Threshold(TEXT("BribeGoldMargin"))) { continue; } }
			if (Id == TEXT("Hostage"))
			{
				const FPersonHandle Held = XWRomance::GetMostCherished(World, H);
				const FCity* Where = World.GetCities().Find(World.GetCities().GetCityOf(Held));
				if (!Held.IsSet() || !Where || Where->Civilization != C.Civ) { continue; }
			}
			if (!Leader.IsSet()) { Leader = PickLeader(World, C, EAttribute::Agility, FPersonHandle(), false, Def.Id); }
			Cmd.Actor = Leader.GetValue();
			if (Id == TEXT("Honeytrap"))   // 美人计：挑他会被吸引的本国人
			{
				Cmd.Actor = FPersonHandle();
				for (const FCourtPerson& P : C.People) { if (!P.bBusy && XWBonds::IsAttracted(World, H, P.H)) { Cmd.Actor = P.H; break; } }
			}
			if (!Cmd.Actor.IsSet()) { continue; }
			if (!InputsByCiv.Contains(T->Civilization)) { InputsByCiv.Add(T->Civilization, CivInputs(World, C, T->Civilization)); }
			TMap<FName, float> I = InputsByCiv.FindChecked(T->Civilization);
			Add(Out, FNetNode::Of(H), Cmd, 1.0f, MoveTemp(I));
		}
	}

	/** 以别国为对象：散布谣言（抹黑一国）、煽动（别国的城） */
	void FillForeignCiv(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (FCivilizationHandle K : C.Known)
		{
			if (ApproachTo(World, C, K) != EAIApproach::Hostile) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Actor = PickLeader(World, C, EAttribute::Agility, FPersonHandle(), false, Def.Id);
			if (!Cmd.Actor.IsSet()) { return; }
			if (Def.Id == TEXT("Incite"))
			{
				TArray<FCityHandle> Theirs;
				World.GetCities().GetCitiesOf(K, Theirs);
				Theirs.RemoveAll([&World](FCityHandle H) { const FCity* X = World.GetCities().Find(H); return !X || X->bIsCapital; });
				if (Theirs.Num() == 0) { continue; }
				Cmd.TargetCity = Theirs[0];
			}
			else { Cmd.TargetCiv = K; }
			Add(Out, N(K), Cmd, 1.0f, CivInputs(World, C, K));
		}
	}

	void FillReleaseHostage(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(C.King));
		if (!Book) { return; }
		for (const FRelationTie& T : Book->Ties)
		{
			const FPerson* P = T.HasLabel(TEXT("Hostage")) ? World.GetEntities().FindPerson(T.Target.AsPerson()) : nullptr;
			if (!P) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = T.Target.AsPerson();
			TMap<FName, float> I = P->Civilization.IsSet() && P->Civilization != C.Civ ? CivInputs(World, C, P->Civilization) : TMap<FName, float>();
			Add(Out, T.Target, Cmd, 1.0f, MoveTemp(I));
		}
	}

	// 神谕

	bool EdictOpen(const FXWWorld& World, const FCourt& C, const FEdictDef& Def);
	const TMap<FName, FEdictFill>& Fills();


	// 对外：对象是认识的国，先看态度

	/** 开战理由（`WarReasons.csv`，2.0 落地 B8-6、B8-7）：线、能定哪几种战争目标；代码按 Id 认怎么算 */
	struct FWarReason
	{
		FName Id;
		float Line = 0.0f;
		TArray<EWarGoalKind> Goals;
	};

	TArray<FWarReason>& WarReasons() { static TArray<FWarReason> A; return A; }
	bool& WarReasonsLoaded() { static bool b = false; return b; }

	void LoadWarReasons(TArray<FString>& OutErrors)
	{
		TArray<FWarReason> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("WarReasons.csv"), { TEXT("Id"), TEXT("Line"), TEXT("Goals") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FWarReason R;
				R.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				if (R.Id != TEXT("Hatred") && R.Id != TEXT("KingAim") && R.Id != TEXT("Prize")) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown war reason")); continue; }
				R.Line = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Line"))));
				TArray<FString> Parts;
				T.Get(Row, T.FindColumn(TEXT("Goals"))).ParseIntoArray(Parts, TEXT("|"));
				for (FString& Part : Parts)
				{
					EWarGoalKind K = EWarGoalKind::Num;
					if (XWData::FindEnumByName(Part.TrimStartAndEnd(), &GetWarGoalKindId, K)) { R.Goals.AddUnique(K); }
					else { OutErrors.Add(T.Where(Row, TEXT("Goals")) + TEXT(" unknown war goal ") + Part); }
				}
				Out.Add(MoveTemp(R));
			}
		}
		WarReasons() = MoveTemp(Out);
		WarReasonsLoaded() = true;
	}

	FXWDataTableRegistrar GWarReasons(TEXT("WarReasons"), [](TArray<FString>& OutErrors) { LoadWarReasons(OutErrors); });

	const FWarReason* FindWarReason(const TCHAR* Id)
	{
		if (!WarReasonsLoaded()) { TArray<FString> E; LoadWarReasons(E); XWData::LogErrors(TEXT("WarReasons"), E); }
		return WarReasons().FindByPredicate([Id](const FWarReason& R) { return R.Id == Id; });
	}

	/**
	 * 争东西（2.0 落地 B8-6，世界构造第十二节 3）：对方领土里离理性之树 Range 格内有落叶之地或神迹
	 */
	bool HasPrizeIn(const FXWWorld& World, FCivilizationHandle K, int32 Range)
	{
		const int32 Tree = XWAdam::FindTreeRootTile(World);
		if (Tree == INDEX_NONE) { return false; }
		auto Owned = [&World, K](int32 Tile)
		{
			const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
			return City && City->Civilization == K;
		};
		for (const FLeafSite& L : World.Exploration.Leaves) { if (World.GetGrid().GetDistance(L.Tile, Tree) <= Range && Owned(L.Tile)) { return true; } }
		for (const FExploreSite& S : World.Exploration.Sites) { if (!S.bDone && World.GetGrid().GetDistance(S.Tile, Tree) <= Range && Owned(S.Tile)) { return true; } }
		return false;
	}

	/** 王的目标指向这一国（B8-6）：王对它的王记仇到线、王的个人目标「复仇」指向它的人，或王的胆量到线且它比我弱 */
	bool KingAimsAt(const FXWWorld& World, const FCourt& C, FCivilizationHandle K, float BoldLine)
	{
		const FPersonHandle TheirKing = World.GetRulerOf(K);
		if (TheirKing.IsSet() && XWBonds::GetGrudge(World, C.King, TheirKing) >= Threshold(TEXT("WarKingGrudge"))) { return true; }
		FNetNode Aim;
		if (XWNetwork::HasLabelAny(World, FNetNode::Of(C.King), TEXT("AimRevenge"), &Aim))
		{
			const FPerson* P = World.GetEntities().FindPerson(Aim.AsPerson());
			if (P && P->Civilization == K) { return true; }
		}
		const FPerson* King = World.GetEntities().FindPerson(C.King);
		return King && XWPersonality::GetTendencyScore(King->Personality, ETendency::Boldness, ECognitiveFunction::Num, 0.0f, false) >= BoldLine && RatioTo(World, C, K) >= 1.0f;
	}

	void FillWar(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const FWarReason* Hatred = FindWarReason(TEXT("Hatred"));
		const FWarReason* KingAim = FindWarReason(TEXT("KingAim"));
		const FWarReason* Prize = FindWarReason(TEXT("Prize"));
		const FName Id = Def.Id;
		for (FCivilizationHandle K : C.Known)
		{
			if (ApproachTo(World, C, K) != EAIApproach::Hostile || XWRelations::GetState(World, C.Civ, K) == EDiplomaticState::War || XWPacts::AreAllies(World, C.Civ, K)) { continue; }
			const float Agg = Aggression(World, C.Civ);   // 进攻倾向（L8c8-3）：好战的国实力比低一些也敢打
			if (RatioTo(World, C, K) < Threshold(TEXT("WarPowerRatio")) / Agg) { continue; }   // 打得过才打（用户定 3 甲）
			// 开战理由（2.0 落地 B8-6，世界构造第十二节 3；`WarReasons.csv`）：恨（我对它的怨到线）· 王的目标 · 争东西（它领土里离树近的落叶之地、神迹）；
			//   奈亚附身写进怨、走「恨」那条（B8-12）。理由限定能要哪几种战争目标，宣战带一个目标（B8-7）
			TArray<EWarGoalKind> Allowed;
			auto Allow = [&Allowed](const FWarReason* R) { for (EWarGoalKind G : R->Goals) { Allowed.AddUnique(G); } };
			if (Hatred && XWRelations::GetGrievance(World, C.Civ, K) >= Hatred->Line) { Allow(Hatred); }
			if (KingAim && KingAimsAt(World, C, K, KingAim->Line)) { Allow(KingAim); }
			if (Prize && HasPrizeIn(World, K, (int32)Prize->Line)) { Allow(Prize); }
			if (Allowed.Num() == 0) { continue; }
			if (Id == TEXT("HolyWar") && XWPantheon::FindGodOf(World, K) == XWPantheon::FindGodOf(World, C.Civ)) { continue; }
			FWarRecord Goal;
			if (!XWPacts::PickGoal(World, C.Civ, K, Allowed, Goal)) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCiv = K;
			Cmd.Ids.Add(FName(GetWarGoalKindId((EWarGoalKind)Goal.Kind)));
			Cmd.TargetCity = Goal.City;
			Cmd.Target = Goal.Person;
			Cmd.Tile = Goal.Tile;
			Cmd.Amount = Goal.Amount;
			Add(Out, N(K), Cmd, Agg, CivInputs(World, C, K), INDEX_NONE);
		}
	}

	void FillPeace(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (FCivilizationHandle K : C.Known)
		{
			if (ApproachTo(World, C, K) != EAIApproach::Afraid || !XWRelations::IsAtWar(World.GetEntities(), C.Civ, K)) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCiv = K;
			Add(Out, N(K), Cmd, 1.0f, CivInputs(World, C, K), 2);   // 打不过：求和
		}
	}

	/** 别的对外敕令：按态度与局面列 */
	void FillForeign(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const FName Id = Def.Id;
		const FPactParams& Pacts = XWParams::Get<FPactParams>();
		for (FCivilizationHandle K : C.Known)
		{
			const EAIApproach A = ApproachTo(World, C, K);
			const EDiplomaticState State = XWRelations::GetState(World, C.Civ, K);
			const bool bAlly = XWPacts::AreAllies(World, C.Civ, K);
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCiv = K;
			int32 Rank = INDEX_NONE;
			if (Id == TEXT("Guard")) { if (State != EDiplomaticState::Peace || (A != EAIApproach::Hostile && A != EAIApproach::Guarded)) { continue; } }
			else if (Id == TEXT("LiftGuard")) { if (State != EDiplomaticState::Guarded || (A != EAIApproach::Friendly && A != EAIApproach::Neutral)) { continue; } }
			else if (Id == TEXT("Alliance"))   // 被威胁：找关系最好的结盟；对方关系值不够、有一方是藩属的不提
			{
				if (bAlly || A != EAIApproach::Friendly || XWPacts::GetSuzerain(World, C.Civ).IsSet() || XWPacts::GetSuzerain(World, K).IsSet() || XWDiplomacy::GetOpinion(World, K, C.Civ) < Pacts.AllianceOpinion) { continue; }
				if (C.bThreatened) { Rank = 2; }
			}
			else if (Id == TEXT("BreakAlliance")) { if (!bAlly || A != EAIApproach::Hostile) { continue; } }
			else if (Id == TEXT("MarketTrade") || Id == TEXT("Teach") || Id == TEXT("Aid") || Id == TEXT("Loan"))
			{
				if (State != EDiplomaticState::Peace || (A != EAIApproach::Friendly && !(Id == TEXT("MarketTrade") && A == EAIApproach::Neutral))) { continue; }
				if (Id == TEXT("MarketTrade") && (XWNetwork::GetCount(World, N(C.Civ), N(K), TEXT("PactMarket")) > World.GetCurrentTurn() || XWPacts::IsEmbargoed(World, C.Civ, K) || XWDiplomacy::GetOpinion(World, K, C.Civ) < Pacts.MarketOpinionLine)) { continue; }   // 已经在通商、对方不肯
				if (Id == TEXT("Loan") && (XWNetwork::GetCount(World, N(C.Civ), N(K), TEXT("LoanOwed")) > 0 || XWDiplomacy::GetOpinion(World, K, C.Civ) < Pacts.LoanOpinionLine)) { continue; }
				if (Id == TEXT("Loan") || Id == TEXT("Aid")) { Cmd.Amount = FMath::RoundToFloat(C.Gold * (Id == TEXT("Loan") ? Threshold(TEXT("LoanGoldShare")) : Threshold(TEXT("AidGoldShare")))); if (Cmd.Amount < Threshold(TEXT("ForeignGoldMin"))) { continue; } }
				if (Id == TEXT("Teach"))
				{
					const FCivilization* Theirs = World.GetEntities().FindCivilization(K);
					for (const FProgressNode& Node : World.GetTrees().GetAllNodes())
					{
						if (!C.Data->Progress.HasResearched(Node.Id) || Theirs->Progress.HasResearched(Node.Id)) { continue; }
						bool bReady = true;
						for (FName Pre : Node.Prerequisites) { bReady &= Theirs->Progress.HasResearched(Pre); }
						if (bReady) { Cmd.Ids.Add(Node.Id); break; }
					}
					if (Cmd.Ids.Num() == 0) { continue; }
				}
			}
			else if (Id == TEXT("Embargo"))
			{
				const bool bOn = XWPacts::IsEmbargoed(World, C.Civ, K);
				if (bOn ? (A == EAIApproach::Hostile || A == EAIApproach::Guarded) : A != EAIApproach::Hostile) { continue; }
				Cmd.bFlag = bOn;   // 解除
			}
			else if (Id == TEXT("Vassalize"))   // 对方关系值够、两边都不是藩属才提
			{
				if (State == EDiplomaticState::War || XWPacts::GetSuzerain(World, C.Civ).IsSet() || XWPacts::GetSuzerain(World, K).IsSet() || RatioTo(World, C, K) < 1.0f / FMath::Max(0.01f, Threshold(TEXT("VassalAskRatio")))) { continue; }
				if (XWDiplomacy::GetOpinion(World, K, C.Civ) < Pacts.VassalOpinion) { continue; }
			}
			else if (Id == TEXT("ReleaseVassal")) { if (XWPacts::GetSuzerain(World, K) != C.Civ || A != EAIApproach::Friendly) { continue; } }
			else if (Id == TEXT("MarriageAlliance"))
			{
				if (State == EDiplomaticState::War || A != EAIApproach::Friendly) { continue; }
				if (XWDiplomacy::GetOpinion(World, K, C.Civ) < Pacts.MarriageOpinionLine) { continue; }
				for (const FCourtPerson& P : C.People)   // 先过敕令自己的检查：对方有没有可配的王族（L8c8-4：原来挑中了次次「对方没人可配」）
				{
					if (!P.bKin || XWKin::GetSpouse(World, P.H).IsSet() || P.Desire >= Threshold(TEXT("MarriageAllianceDesireLine"))) { continue; }
					Cmd.Target = P.H;
					if (XWPacts::Check(World, Id, Cmd, C.Civ).bOk) { break; }
					Cmd.Target = FPersonHandle();
				}
				if (!Cmd.Target.IsSet()) { continue; }
			}
			else { continue; }
			Add(Out, N(K), Cmd, 1.0f, CivInputs(World, C, K), Rank);
		}
	}

	/** 囚：放、杀本国关着的别国人；赎回别国关着的本国人 */
	void FillCaptive(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		const bool bRansom = Def.Id == TEXT("RansomCaptive");
		for (FPersonHandle H : bRansom ? C.OursHeld : C.Held)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (Def.Id == TEXT("RecruitCaptive"))   // 招降（L8c8-4）：他肯降才出候选
			{
				FXWCommand Probe = EdictCommand(C, Def);
				Probe.Target = H;
				if (!XWCommand::Check(World, Probe).bOk) { continue; }
			}
			const FCivilizationHandle Other = bRansom ? XWCaptives::GetCaptor(World, H) : (P ? P->Civilization : FCivilizationHandle());
			if (bRansom && C.Gold < XWCaptives::GetRansom(World, H) * Threshold(TEXT("RansomGoldMargin"))) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.Target = H;
			TMap<FName, float> I = Other.IsSet() ? CivInputs(World, C, Other) : TMap<FName, float>();
			const FCourtPerson* Ours = bRansom ? FindPerson(C, H) : nullptr;
			I.Add(TEXT("Fond"), Ours ? Ours->Fond : 0.0f);
			Add(Out, FNetNode::Of(H), Cmd, 1.0f, MoveTemp(I));
		}
	}

	/** 撤国策（L8c8-4）：槽满了、立着的里王打分最低的那条不到没立的最好那条的 1 ÷ RevokePolicyRatio，撤它（下一道立国策补上） */
	void FillRevokePolicy(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		if (XWPolicies::CountUsed(World, C.Civ) < XWRegime::GetPolicySlots(World, C.Civ)) { return; }   // 有空槽就不用撤
		TArray<const FPolicyDef*> Enacted;
		XWPolicies::GetEnacted(World, C.Civ, Enacted);
		const FPolicyDef* Worst = nullptr;
		float WorstScore = BIG_NUMBER;
		for (const FPolicyDef* P : Enacted)
		{
			if (!P || XWPolicies::CanRevoke(World, C.Civ, P->Id) != EPolicyResult::Ok) { continue; }
			const float S = P->AIWeight * PolicyFlavor(World, C.King, P->Id);
			if (S < WorstScore) { Worst = P; WorstScore = S; }
		}
		if (!Worst) { return; }
		float Best = 0.0f;
		for (const FPolicyDef& P : XWPolicies::GetAll())
		{
			if (P.AIWeight <= 0.0f || !XWPolicies::IsUnlocked(World, C.Civ, P) || Enacted.Contains(&P)) { continue; }
			Best = FMath::Max(Best, P.AIWeight * PolicyFlavor(World, C.King, P.Id));
		}
		if (Best <= WorstScore * Threshold(TEXT("RevokePolicyRatio"))) { return; }
		FXWCommand Cmd = EdictCommand(C, Def);
		Cmd.Id = Worst->Id;
		FAICandidate Cand;
		Cand.Id = Worst->Id;
		Cand.Weight = 1.0f;
		Cand.Commands.Add(Cmd);
		Out.Add(MoveTemp(Cand));
	}

	/** 外交（L8c8-4 的交易；L9c 货物流通收拢 G1 起货走集市，这里只提互开边界）：和平、我对它关系值 ≥ 0、两国之间有商路、还没互相开放：提「我对你开放、你对我开放」；两边估价都肯才提 */
	void FillTrade(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (FCivilizationHandle K : C.Known)
		{
			if (XWRelations::GetState(World, C.Civ, K) != EDiplomaticState::Peace || XWDiplomacy::GetOpinion(World, C.Civ, K) < 0.0f) { continue; }
			const bool bRoute = World.TradeRoutes.ContainsByPredicate([&World, &C, K](const FTradeRoute& R)
			{
				const FCity* A = World.GetCities().Find(R.HomeCity);
				const FCity* B = World.GetCities().Find(R.TargetCity);
				return A && B && ((A->Civilization == C.Civ && B->Civilization == K) || (A->Civilization == K && B->Civilization == C.Civ));
			});
			if (!bRoute || (XWDiplomacy::HasAgreement(World, C.Civ, K, EDealItemKind::OpenBorders) && XWDiplomacy::HasAgreement(World, K, C.Civ, EDealItemKind::OpenBorders))) { continue; }
			FDealItem Give, Want;
			Give.Kind = Want.Kind = (uint8)EDealItemKind::OpenBorders;
			const TArray<FDealItem> Gives = { Give }, Wants = { Want };
			if (XWDiplomacy::CanProposeDeal(World, C.Civ, K, Gives, Wants, false) != EDealResult::Ok) { continue; }
			if (!XWDiplomacy::EvaluateDeal(World, K, C.Civ, Gives, Wants, false).bAccept || !XWDiplomacy::EvaluateDeal(World, C.Civ, K, Wants, Gives, false).bAccept) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCiv = K;
			Cmd.Gives = Gives;
			Cmd.Wants = Wants;
			Add(Out, N(K), Cmd, 1.0f, CivInputs(World, C, K));
		}
	}

	/** 盟友召集（L8c8-4）：盟友被宣战召集我们，援助或拒绝都进紧急档（原来别国不答，到期一律算背盟） */
	void FillAllyCall(const FXWWorld& World, const FCourt& C, const FEdictDef& Def, TArray<FAICandidate>& Out)
	{
		for (const FAllyCall& Call : World.Pacts.Calls)
		{
			if (Call.Called != C.Civ) { continue; }
			FXWCommand Cmd = EdictCommand(C, Def);
			Cmd.TargetCiv = Call.Enemy;
			if (!XWPacts::Check(World, Def.Id, Cmd, C.Civ).bOk) { continue; }
			TMap<FName, float> I = CivInputs(World, C, Call.Enemy);
			I.Add(TEXT("Friendly"), XWDiplomacy::GetOpinion(World, C.Civ, Call.Ally) >= 0.0f ? 1.0f : 0.0f);   // 援助看我对盟友的关系值
			Add(Out, N(Call.Enemy), Cmd, 1.0f, MoveTemp(I), 2);
		}
	}

	const TMap<FName, FEdictFill>& Fills()
	{
		static const TMap<FName, FEdictFill> Map = {
			{ TEXT("Reward"), &FillReward }, { TEXT("GrantAppeasement"), &FillGrantAppeasement }, { TEXT("Favor"), &FillFavor }, { TEXT("Unfavor"), &FillUnfavor },
			{ TEXT("Summon"), &FillSummon }, { TEXT("PermitMarriage"), &FillPairs }, { TEXT("Mediate"), &FillMediate }, { TEXT("ForbidMarriage"), &FillPairs }, { TEXT("Separate"), &FillPairs },
			{ TEXT("Demote"), &FillDemote }, { TEXT("Execute"), &FillExecute }, { TEXT("Imprison"), &FillImprison }, { TEXT("DockPay"), &FillDockPay },
			{ TEXT("Recover"), &FillRecover }, { TEXT("GrantSecretMemorial"), &FillSecretMemorial }, { TEXT("ArrangeMarriage"), &FillArrangeMarriage },
			{ TEXT("Appoint"), &FillAppoint }, { TEXT("AppointOffice"), &FillAppointOffice }, { TEXT("Enfeoff"), &FillEnfeoff }, { TEXT("PromotePeer"), &FillPromotePeer }, { TEXT("DemotePeer"), &FillDemotePeer },
			{ TEXT("Amnesty"), &FillNone }, { TEXT("ChangeEra"), &FillNone }, { TEXT("PrivyGrant"), &FillNone }, { TEXT("EnactPolicy"), &FillEnactPolicy },
			{ TEXT("Subsidize"), &FillCity }, { TEXT("Remission"), &FillCity }, { TEXT("AdoptPlan"), &FillCity }, { TEXT("Inspect"), &FillCity },
			{ TEXT("Training"), &FillTraining }, { TEXT("Watch"), &FillWatch },
			{ TEXT("Bribe"), &FillForeignPerson }, { TEXT("SowDiscord"), &FillForeignPerson }, { TEXT("Proxy"), &FillForeignPerson }, { TEXT("Honeytrap"), &FillForeignPerson },
			{ TEXT("Assassinate"), &FillForeignPerson }, { TEXT("Scandal"), &FillForeignPerson }, { TEXT("Hostage"), &FillForeignPerson },
			{ TEXT("Rumor"), &FillForeignCiv }, { TEXT("Incite"), &FillForeignCiv }, { TEXT("ReleaseHostage"), &FillReleaseHostage },
			{ TEXT("DeclareWar"), &FillWar }, { TEXT("SurpriseWar"), &FillWar }, { TEXT("HolyWar"), &FillWar }, { TEXT("MakePeace"), &FillPeace },
			{ TEXT("Guard"), &FillForeign }, { TEXT("LiftGuard"), &FillForeign }, { TEXT("Alliance"), &FillForeign }, { TEXT("BreakAlliance"), &FillForeign },
			{ TEXT("MarketTrade"), &FillForeign }, { TEXT("Teach"), &FillForeign }, { TEXT("Aid"), &FillForeign }, { TEXT("Loan"), &FillForeign },
			{ TEXT("Embargo"), &FillForeign }, { TEXT("Vassalize"), &FillForeign }, { TEXT("ReleaseVassal"), &FillForeign },
			{ TEXT("MarriageAlliance"), &FillForeign },
			{ TEXT("ReleaseCaptive"), &FillCaptive }, { TEXT("ExecuteCaptive"), &FillCaptive }, { TEXT("RansomCaptive"), &FillCaptive }, { TEXT("RecruitCaptive"), &FillCaptive },
			{ TEXT("RevokePolicy"), &FillRevokePolicy }, { TEXT("Trade"), &FillTrade },   // L8c8-4
			{ TEXT("AidAlly"), &FillAllyCall }, { TEXT("RefuseAlly"), &FillAllyCall },
		};
		return Map;
	}

	/** 这道敕令此刻能不能下：不是挂着的状态、解锁了、不在冷却、钱够（下敕令与神谕的「办得到」共用） */
	bool EdictOpen(const FXWWorld& World, const FCourt& C, const FEdictDef& Def)
	{
		return Def.Status.IsNone() && XWEdicts::IsUnlocked(World, C.Civ, Def) && XWEdicts::GetCooldownLeft(World, C.Civ, Def) <= 0 && !(Def.Gold > 0.0f && C.Gold < Def.Gold);
	}


	void GenerateEdict(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FCourt* C = Court();
		if (!C || C->King != Actor) { return; }
		if (Option == NothingOption) { Out.AddDefaulted(); return; }   // 不下了
		const FEdictDef* Def = XWEdicts::Find(Option);
		const FEdictFill* Fill = Fills().Find(Option);
		if (!Def || !Fill || !EdictOpen(World, *C, *Def)) { return; }
		// 同一道刚下过：权按隔了几回合打折（一回合里不连着下同一道）
		float Fresh = 1.0f;
		if (const FCivEdictState* S = World.Edicts.Civs.Find(C->Civ))
		{
			if (const int32* Last = S->LastIssued.Find(Def->Id)) { Fresh = FMath::Clamp((float)(World.GetCurrentTurn() - *Last) / FMath::Max(1.0f, Threshold(TEXT("EdictRepeatTurns"))), 0.0f, 1.0f); }
		}
		if (Fresh <= 0.0f) { return; }
		const int32 Before = Out.Num();
		{
			static TMap<FName, FString> ScopeNames;   // 每道敕令的候选生成单独计时（性能取样，L9c：RunEdicts 每回合一秒多）；键是字串的地址，FString 搬家不换缓冲区
			FString& ScopeName = ScopeNames.FindOrAdd(Option);
			if (ScopeName.IsEmpty()) { ScopeName = TEXT("Edict fill: ") + Option.ToString(); }
			XWDiag::FScope Scope(*ScopeName);
			(*Fill)(World, *C, *Def, Out);
		}
		XW_DIAG_SCOPE("Edict: after fill");   // 性能取样（L9c）
		const ETarotSuit Suit = XWEdicts::GetSuit(World, *Def);
		const FString Reason = Out.Num() > Before ? XWText::Fmt(TEXT("Rule.Why.Edict"), TEXT("Edict"), FText::FromString(Def->DisplayName)) : FString();   // 同一道的理由都一样：只拼一次（性能）
		const float Boost = C->bAsPlayer && XWOracles::WantsEdict(World, Def->Id) ? XWParams::Get<FOracleParams>().AutopilotEdictBoost : 1.0f;   // 托管临世照神谕牌挑（C1-10）
		for (int32 I = Before; I < Out.Num(); ++I)
		{
			FAICandidate& Cand = Out[I];
			Cand.Weight *= Fresh * Boost;
			if (Cand.Id.IsNone()) { Cand.Id = Def->Id; }
			for (FXWCommand& Cmd : Cand.Commands)
			{
				Cmd.Reason = Reason;
			}
		}
	}


	/** 这一回合的敕令候选：每道开着的敕令出一遍、打好分，去掉「不下了」（一回合只出一遍，L9c 敕令组合） */
	void BuildEdictPool(const FXWWorld& World, const FCourt& C, TArray<FAIScored>& Out)
	{
		XW_DIAG_SCOPE("Court: edict candidates");   // 性能取样
		EnsureBundles();
		const XWModifiers::FGetCacheScope ModifierCache;   // 出候选只读世界
		const XWTastes::FNeedCacheScope NeedCache;
		XWAIUtility::Score(World, C.King, EdictDecision, Out);
		Out.RemoveAll([&](const FAIScored& S) { return S.Candidate.Option == NothingOption || S.Candidate.Commands.Num() == 0; });
	}

	/** 一个组合一条候选：档 = 组里最好那条的档，权 = 组里各道最好那条的权相加；命令按先后列上（给记录用，真正下的照 SelectBundle 再挑一遍） */
	void GenerateBundle(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FCourt* C = Court();
		if (!C || C->King != Actor || !EdictPool()) { return; }
		if (Option == NothingOption)   // 这回合不下：底权 ÷ 这回合各组手上几道的平均（用户 11-19 第 127 问甲：和组的「平均」同一把尺子，王下令的频率维持现状）
		{
			int32 Bundles = 0, Total = 0;
			for (const TPair<FName, FEdictBundleDef>& Pair : BundleMap())
			{
				TArray<const FAIScored*> Each;
				SelectBundle(*EdictPool(), Pair.Value, Each);
				if (Each.Num() > 0) { ++Bundles; Total += Each.Num(); }
			}
			FAICandidate& Nothing = Out.AddDefaulted_GetRef();
			Nothing.Weight = Bundles > 0 ? (float)Bundles / (float)Total : 1.0f;
			return;
		}
		const FEdictBundleDef* B = FindBundle(Option);
		if (!B) { return; }
		TArray<const FAIScored*> Picks;
		SelectBundle(*EdictPool(), *B, Picks);
		if (Picks.Num() == 0) { return; }
		FAICandidate Cand;
		Cand.Id = Option;
		Cand.Rank = Picks[0]->Rank;
		Cand.Weight = 0.0f;
		for (const FAIScored* P : Picks)
		{
			Cand.Weight += P->Weight / (float)Picks.Num();   // 第 116 问第二步第 1 条：前 Max 道的平均（原来相加，组越大越容易中）
			Cand.Commands.Add(P->Candidate.Commands[0]);
			const FEdictDef* Def = XWEdicts::Find(P->Candidate.Option);
			const FString Name = Def ? Def->DisplayName : P->Candidate.Option.ToString();
			const FString Who = P->Candidate.Target.IsSet() ? XWNetwork::GetNodeName(World, P->Candidate.Target) : FString();
			Cand.Label += (Cand.Label.IsEmpty() ? FString() : FString(TEXT(" / "))) + (Who.IsEmpty() ? Name : Name + TEXT(" ") + Who);
		}
		Cand.Inputs.Add(TEXT("K"), (float)Picks.Num());
		{
			// 王的个人目标对口的组（考量 B.Goal）：复仇 → 整肃、密谋；敛财 → 整肃（追缴）；求晋身原来对开拓组，开拓组 11-21 拿掉了（两个入口梳理 T4），改成单独一格多下一道
			const FName Goal = XWAIDecisions::GetGoal(World, Actor);
			const bool bFit = (Goal == TEXT("AimRevenge") && (Option == TEXT("Purge") || Option == TEXT("Intrigue")))
				|| (Goal == TEXT("AimWealth") && Option == TEXT("Purge"));
			Cand.Inputs.Add(TEXT("GoalFit"), bFit ? 100.0f : 0.0f);
		}
		Out.Add(MoveTemp(Cand));
	}

	/**
	 * 下敕令（L9c 敕令组合，2026-10-31 用户定）：候选只出一遍，按 AI/EdictBundles.csv 归成十五组，双效用挑一组，
	 * 组里不同敕令各取最好的一条、最多 Max 道一次下完；每道照常过敕令检查，过不了的跳过（「办神谕」D1-7 删了）。
	 * 原来每挑一道就把六七十道敕令的候选全部重出一遍（b50n 第 400 回合朝廷 2.45 秒）
	 */
	void RunEdicts(FXWWorld& World, FCourt& C)
	{
		const int32 MaxEdicts = FMath::Max(1, FMath::RoundToInt(Threshold(TEXT("EdictsPerTurnMax"))));
		TArray<FAIScored> Pool;
		BuildEdictPool(World, C, Pool);
		TArray<const FAIScored*> ToIssue;
		{
			XW_DIAG_SCOPE("Court: PickEdictBundle");   // 性能取样
			EdictPool() = &Pool;
			FAIScored Picked;
			const bool bOk = XWAIUtility::PickAmong(World, C.King, BundleDecision, [](const FAICandidate&) { return true; }, 0, Picked);
			EdictPool() = nullptr;
			if (bOk && Picked.Candidate.Option != NothingOption)
			{
				XWDiag::Count(TEXT("AIBundleK"), FName(*FString::Printf(TEXT("%s.%d"), *Picked.Candidate.Option.ToString(), FMath::RoundToInt(Picked.Candidate.Inputs.FindRef(TEXT("K"))))), C.Civ.Index);   // 长跑诊断：挑中的组手上几道（和 model_edicts.py 对表，用户 127 问甲）
				if (const FEdictBundleDef* B = FindBundle(Picked.Candidate.Option)) { SelectBundle(Pool, *B, ToIssue); }
			}
		}
		int32 Issued = 0;
		for (const FAIScored* S : ToIssue)
		{
			if (Issued >= MaxEdicts) { break; }
			const FCommandResult R = XWAIDecisions::IssueAsKing(World, S->Candidate.Commands[0]);
			if (C.bAsPlayer && R.Code == TEXT("Bargain")) { XWAIDecisions::AnswerBargainsAsPlayer(World); }   // 玩家这边讨价还价进「待答复」：当场答
			if (!R.bOk) { XWDiag::Count(TEXT("AIEdictFailed"), FName(*(S->Candidate.Option.ToString() + TEXT(".") + R.Code)), C.Civ.Index); continue; }   // 长跑诊断：挑中了没下成（前一道改了局面，后一道多半在这里跳过）
			++Issued;
		}
		if (Issued > 0) { BuildCourt(World, C.Civ, C); }   // 局面变了（国库、宠臣、职位……），后面的谋划读新的
	}

	// --- 谋划的献策（2026-11-01 用户定）：玩家开着的谋划，年头一位臣子递一本献策，从对口的敕令组合（AI/SchemeAdvice.csv）里挑对象对得上的那一组 ----------

	struct FAdviceDef
	{
		TArray<FName> Bundles;
		EAttribute Attr = EAttribute::Intelligence;
	};

	TMap<FName, FAdviceDef>& AdviceMap() { static TMap<FName, FAdviceDef> M; return M; }
	bool& AdviceLoaded() { static bool b = false; return b; }

	void LoadSchemeAdvice(TArray<FString>& OutErrors)
	{
		EnsureBundles();
		TMap<FName, FAdviceDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("AI/SchemeAdvice.csv"), { TEXT("Goal"), TEXT("Bundles"), TEXT("Attr") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FAdviceDef D;
				TArray<FString> Parts;
				T.Get(Row, T.FindColumn(TEXT("Bundles"))).ParseIntoArray(Parts, TEXT("|"));
				for (FString& Part : Parts)
				{
					Part.TrimStartAndEndInline();
					if (!BundleMap().Contains(FName(*Part))) { OutErrors.Add(T.Where(Row, TEXT("Bundles")) + TEXT(" unknown bundle: ") + Part); continue; }
					D.Bundles.Add(FName(*Part));
				}
				if (!XWData::FindEnumByName(T.Get(Row, T.FindColumn(TEXT("Attr"))).TrimStartAndEnd(), &GetAttributeId, D.Attr)) { OutErrors.Add(T.Where(Row, TEXT("Attr")) + TEXT(" unknown attribute")); }
				Out.Add(FName(*T.Get(Row, T.FindColumn(TEXT("Goal")))), MoveTemp(D));
			}
		}
		AdviceMap() = MoveTemp(Out);
		AdviceLoaded() = true;
	}

	FXWDataTableRegistrar GSchemeAdvice(TEXT("AISchemeAdvice"), [](TArray<FString>& OutErrors) { LoadSchemeAdvice(OutErrors); });

	/** 这条候选的对象是不是这桩谋划的对象：国 = 对这一国、它的城、它的人；人 = 对他、或派他去办 */
	bool OnSchemeTarget(const FXWWorld& World, const FScheme& S, const FAICandidate& Cand)
	{
		if (Cand.Commands.Num() == 0) { return false; }
		if (Cand.Target.IsSet() && Cand.Target == S.Target) { return true; }
		const FXWCommand& Cmd = Cand.Commands[0];
		if (const FPersonHandle P = S.Target.AsPerson(); P.IsSet()) { return Cmd.Target == P || Cmd.Actor == P; }
		const FCivilizationHandle Civ = S.Target.AsCivilization();
		if (!Civ.IsSet()) { return false; }
		if (Cmd.TargetCiv == Civ) { return true; }
		if (const FCity* City = World.GetCities().Find(Cmd.TargetCity); City && City->Civilization == Civ) { return true; }
		const FPerson* T = World.GetEntities().FindPerson(Cmd.Target);
		return T && T->Civilization == Civ;
	}

	/** 谁递：有职位的人里（对王的恩 + 这项四维 ÷ 2）最高的；没人有职位（律令前、新城）就从本国成年人里挑；谋划的对象本人不递 */
	FPersonHandle PickAdviser(const FXWWorld& World, const FCourt& C, EAttribute Attr, FNetNode Target)
	{
		for (const bool bOfficeOnly : { true, false })
		{
			FPersonHandle Best;
			float BestScore = -1.0f;
			for (FPersonHandle H : C.Data->People)   // 本国所有人（朝廷名单只收近臣、宠臣）
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == C.King || FNetNode::Of(H) == Target || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || (bOfficeOnly && !XWOffices::GetOffice(World, H))) { continue; }
				const float Score = XWAuthority::GetRegard(World, H, C.King).Grace + P->GetEffectiveAttribute(Attr) * 0.5f;
				if (Score > BestScore) { Best = H; BestScore = Score; }
			}
			if (Best.IsSet()) { return Best; }
		}
		return FPersonHandle();
	}

	void RunSchemeAdvice(FXWWorld& World, FCourt& C)
	{
		if (!AdviceLoaded()) { TArray<FString> Errors; LoadSchemeAdvice(Errors); XWData::LogErrors(TEXT("AISchemeAdvice"), Errors); }
		TArray<FScheme> Schemes;
		for (const FScheme& S : World.Edicts.Schemes) { if (S.Civ == C.Civ && S.Status == ESchemeStatus::Active && !XWMemorials::HasOpenAdvice(World, S.Id)) { Schemes.Add(S); } }
		if (Schemes.Num() == 0) { return; }
		TArray<FAIScored> Pool;
		BuildEdictPool(World, C, Pool);
		for (const FScheme& S : Schemes)
		{
			const FAdviceDef* A = AdviceMap().Find(S.Goal);
			if (!A) { continue; }
			TArray<FAIScored> Mine;
			for (const FAIScored& X : Pool) { if (OnSchemeTarget(World, S, X.Candidate)) { Mine.Add(X); } }
			TArray<const FAIScored*> Best;
			float BestWeight = 0.0f;
			for (FName B : A->Bundles)   // 对口的几组里，组里各道最好那条的权加起来最大的一组
			{
				const FEdictBundleDef* Def = FindBundle(B);
				if (!Def) { continue; }
				TArray<const FAIScored*> Picks;
				SelectBundle(Mine, *Def, Picks);
				float Weight = 0.0f;
				for (const FAIScored* P : Picks) { Weight += P->Weight; }
				if (Weight > BestWeight) { Best = Picks; BestWeight = Weight; }
			}
			if (Best.Num() == 0) { continue; }
			TArray<FXWCommand> Edicts;
			for (const FAIScored* P : Best) { Edicts.Add(P->Candidate.Commands[0]); }
			const int32 Id = XWMemorials::SubmitSchemeAdvice(World, S.Id, PickAdviser(World, C, A->Attr, S.Target), Edicts);
			XWDiag::Count(TEXT("SchemeAdvice"), Id != INDEX_NONE ? FName(*S.Goal.ToString()) : FName(TEXT("NotSubmitted")), C.Civ.Index);
		}
	}

	// --- 谋划（L9c 朝政节奏，2026-10-30 用户定 4 甲）：年头开，目标从关系网络挑，名额照政体；不主动放弃，到期自然结束 ----------

	/** 这一国已经在谋这个目标、这个对象了 */
	bool HasScheme(const FXWWorld& World, FCivilizationHandle Civ, FName Goal, FNetNode Target)
	{
		return World.Edicts.Schemes.ContainsByPredicate([&](const FScheme& S) { return S.Civ == Civ && S.Status == ESchemeStatus::Active && S.Goal == Goal && S.Target == Target; });
	}

	/** K 在跟谁打仗 */
	bool AtWarWithAnyone(const FXWWorld& World, FCivilizationHandle K)
	{
		bool bWar = false;
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle O, const FCivilization&) { bWar |= O != K && XWRelations::IsAtWar(World.GetEntities(), K, O); });
		return bWar;
	}

	/** K 国里主信 God 的人占几成 */
	float FaithShare(const FXWWorld& World, FCivilizationHandle K, FGodHandle God)
	{
		const FCivilization* KC = World.GetEntities().FindCivilization(K);
		int32 All = 0, Ours = 0;
		for (FPersonHandle H : KC ? KC->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			++All;
			Ours += P->MainGod == God;
		}
		return All > 0 ? (float)Ours / All : 0.0f;
	}

	void GenerateScheme(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out)
	{
		const FCourt* C = Court();
		if (!C || C->King != Actor) { return; }
		if (Option == NothingOption) { Out.AddDefaulted(); return; }   // 不开了
		auto Factor = [&](ETendency T) { return XWAIUtility::GetTendencyFactor(World, Actor, T); };
		auto AddCand = [&](FNetNode Target, float Weight, FName Input, float Value)
		{
			if (HasScheme(World, C->Civ, Option, Target)) { return; }
			FAICandidate Cand;
			Cand.Target = Target;
			Cand.Weight = FMath::Max(0.01f, Weight);
			Cand.Inputs.Add(Input, Value);
			FXWCommand Cmd;
			Cmd.Verb = ECommandVerb::OpenScheme;
			Cmd.Issuer = C->King;
			Cmd.Source = C->bAsPlayer ? ECommandSource::Player : ECommandSource::Rule;
			Cmd.Id = Option;
			if (Target.Kind == ENetNodeKind::Civilization) { Cmd.TargetCiv = Target.AsCivilization(); } else { Cmd.Target = Target.AsPerson(); }
			Cand.Commands.Add(Cmd);
			Out.Add(MoveTemp(Cand));
		};
		if (Option == TEXT("Cultivate") || Option == TEXT("Install"))   // 王的宠臣、近亲
		{
			for (const FCourtPerson& X : C->People)
			{
				const FPerson* P = World.GetEntities().FindPerson(X.H);
				if (!P || P->bProtagonist || !(X.bFavorite || X.bKin)) { continue; }
				if (Option == TEXT("Cultivate"))   // 栽培：离下一阶的神性越近越想（天使以上不急）
				{
					if (P->Rank >= ESequenceRank::Angel) { continue; }
					const float Need = GetDivinityThreshold((ESequenceRank)((uint8)P->Rank + 1));
					const float Near = Need > 0.0f ? FMath::Clamp(P->GetHeldDivinity() / Need, 0.1f, 1.0f) : 0.1f;
					AddCand(FNetNode::Of(X.H), Near * Factor(ETendency::Warmth), TEXT("Near"), Near);
				}
				else if (X.Tier < 2 && !XWOffices::GetOffice(World, X.H))   // 扶植：还没有职位的，想让他当上城主
				{
					AddCand(FNetNode::Of(X.H), Factor(ETendency::Ambition), TEXT("Fond"), X.Fond);
				}
			}
			return;
		}
		for (FCivilizationHandle K : C->Known)
		{
			const bool bWar = XWRelations::IsAtWar(World.GetEntities(), C->Civ, K);
			const EAIApproach A = XWAIDecisions::GetApproach(World, C->Civ, K);
			if (Option == TEXT("Befriend") && A == EAIApproach::Friendly && !bWar)   // 拉拢：友好、它对我们还没到线
			{
				const float Opinion = XWDiplomacy::GetOpinion(World, K, C->Civ);
				if (Opinion < XWParams::Get<FEdictParams>().BefriendOpinionLine) { AddCand(N(K), Factor(ETendency::Extraversion), TEXT("Opinion"), Opinion); }
			}
			else if (Option == TEXT("Weaken") && (bWar || A == EAIApproach::Hostile))   // 削弱：在打或敌对
			{
				AddCand(N(K), Factor(ETendency::Boldness) * Aggression(World, C->Civ), TEXT("War"), bWar ? 1.0f : 0.0f);
			}
			else if (Option == TEXT("Protect") && XWPacts::AreAllies(World, C->Civ, K) && AtWarWithAnyone(World, K))   // 保住：盟国在挨打
			{
				AddCand(N(K), Factor(ETendency::Honor), TEXT("Ally"), 1.0f);
			}
			else if (Option == TEXT("Convert") && C->Data->PrimaryGod.IsSet())   // 改宗：本国主神的信徒在那国占到一成、还没过半
			{
				const float Share = FaithShare(World, K, C->Data->PrimaryGod);
				if (Share >= Threshold(TEXT("SchemeConvertShare")) && Share < 0.5f) { AddCand(N(K), Share * 2.0f * Factor(ETendency::Ambition), TEXT("Share"), Share); }
			}
		}
	}

	FXWAIOptionRegistrar GSchemeProtect(TEXT("King.Scheme"), TEXT("Protect"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeWeaken(TEXT("King.Scheme"), TEXT("Weaken"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeBefriend(TEXT("King.Scheme"), TEXT("Befriend"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeConvert(TEXT("King.Scheme"), TEXT("Convert"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeInstall(TEXT("King.Scheme"), TEXT("Install"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeCultivate(TEXT("King.Scheme"), TEXT("Cultivate"), &GenerateScheme);
	FXWAIOptionRegistrar GSchemeNothing(TEXT("King.Scheme"), TEXT("Nothing"), &GenerateScheme);

	/** 年头：名额没满就挑一桩开（挑中「不开」就停） */
	void RunSchemes(FXWWorld& World, FCourt& C)
	{
		if (!XWAging::IsNewYear(World)) { return; }
		XW_DIAG_SCOPE("Court: Schemes");   // 性能取样（L9c 朝政节奏）
		for (int32 Try = 0; Try < 4 && XWEdicts::CountActiveSchemes(World, C.Civ) < XWEdicts::GetSchemeLimit(World, C.Civ); ++Try)
		{
			FAIScored Picked;
			if (!XWAIUtility::PickAmong(World, C.King, SchemeDecision, [](const FAICandidate&) { return true; }, (uint32)Try, Picked) || Picked.Candidate.Commands.Num() == 0) { break; }
			const FCommandResult R = XWCommand::Issue(World, Picked.Candidate.Commands[0]);
			if (!R.bOk) { XWDiag::Count(TEXT("AIEdictFailed"), FName(*(TEXT("Scheme.") + Picked.Candidate.Option.ToString() + TEXT(".") + R.Code)), C.Civ.Index); break; }
		}
	}

	// --- 国策的风味（B2） ---------------------------------------------------------------

	TMap<FName, TArray<TPair<ETendency, float>>>& PolicyFlavors() { static TMap<FName, TArray<TPair<ETendency, float>>> M; return M; }
	bool& PolicyFlavorsLoaded() { static bool b = false; return b; }

	void LoadPolicyFlavors(TArray<FString>& OutErrors)
	{
		TMap<FName, TArray<TPair<ETendency, float>>> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("AI/PolicyFlavors.csv"), { TEXT("Policy"), TEXT("Tendencies") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FName Policy(*T.Get(Row, T.FindColumn(TEXT("Policy"))));
				if (!XWPolicies::Find(Policy)) { OutErrors.Add(T.Where(Row, TEXT("Policy")) + TEXT(" unknown policy: ") + Policy.ToString()); continue; }
				TArray<FString> Items;
				T.Get(Row, T.FindColumn(TEXT("Tendencies"))).ParseIntoArray(Items, TEXT("|"));
				TArray<TPair<ETendency, float>>& List = Out.FindOrAdd(Policy);
				for (const FString& Item : Items)
				{
					FString Name, Value;
					ETendency K = ETendency::Num;
					if (!Item.TrimStartAndEnd().Split(TEXT(" "), &Name, &Value) || !XWData::FindEnumByName(Name.TrimStartAndEnd(), &GetTendencyId, K)) { OutErrors.Add(T.Where(Row, TEXT("Tendencies")) + TEXT(" must be \"<Tendency> <weight> | ...\": ") + Item); continue; }
					List.Emplace(K, FCString::Atof(*Value.TrimStartAndEnd()));
				}
			}
		}
		PolicyFlavors() = MoveTemp(Out);
		PolicyFlavorsLoaded() = true;
	}

	FXWDataTableRegistrar GPolicyFlavors(TEXT("AICourt"), [](TArray<FString>& OutErrors) { LoadPolicyFlavors(OutErrors); });

	float PolicyFlavor(const FXWWorld& World, FPersonHandle King, FName Policy)
	{
		if (!PolicyFlavorsLoaded()) { TArray<FString> Errors; LoadPolicyFlavors(Errors); XWData::LogErrors(TEXT("AICourt"), Errors); }
		const TArray<TPair<ETendency, float>>* List = PolicyFlavors().Find(Policy);
		float V = 1.0f;
		if (List) { for (const TPair<ETendency, float>& P : *List) { V += P.Value * (Tend(World, King, P.Key) - 50.0f) / 50.0f; } }
		return FMath::Max(0.0f, V);
	}

	// --- 登记 --------------------------------------------------------------------------

	struct FRegisterAll
	{
		FRegisterAll()
		{
			for (const TCHAR* O : ApproachOptions) { FXWAIOptionRegistrar(*ApproachDecision.ToString(), O, &GenerateApproach); }
			for (const TCHAR* O : { TEXT("Accept"), TEXT("Refuse") }) { FXWAIOptionRegistrar(*BargainDecision.ToString(), O, &GenerateBargain); }
			for (const TCHAR* O : { TEXT("Approve"), TEXT("Reject"), TEXT("Hold"), TEXT("Read") }) { FXWAIOptionRegistrar(*RescriptDecision.ToString(), O, &GenerateRescript); }
			FXWAIOptionRegistrar(*EdictDecision.ToString(), TEXT("Nothing"), &GenerateEdict);
			FXWAIOptionRegistrar(*BundleDecision.ToString(), TEXT("Nothing"), &GenerateBundle);   // 各组合的在读 AI/EdictBundles.csv 时登记
			for (const TPair<FName, FEdictFill>& P : Fills()) { FXWAIOptionRegistrar(*EdictDecision.ToString(), *P.Key.ToString(), &GenerateEdict); }
		}
	} GRegisterAll;

	/** 别国的王把空着的在外职守指派掉（两个入口梳理 T4，第 175 问甲）：每件挑对王的恩 − 恨最高、还没有在外职守的人，下「指派专人」（不占次数）；
	 *  机构接手了的不派。首都两件（派工、营建）别国的王自己管着，不派 */
	void AssignFieldDuties(FXWWorld& World, FCourt& C)
	{
		static const TCHAR* Duties[] = { TEXT("Duty.Explore"), TEXT("Duty.Preach"), TEXT("Duty.FoundCity"), TEXT("Duty.Trial"), TEXT("Duty.Rescue") };
		auto HasFieldDuty = [&World, &C](FPersonHandle H) { for (const TCHAR* D : Duties) { if (XWNetwork::HasLabel(World, FNetNode::Of(H), D, FNetNode::Of(C.Civ))) { return true; } } return false; };
		for (const TCHAR* Duty : Duties)
		{
			if (XWInstitutions::IsDutyTakenOver(World, C.Civ, Duty) || XWInstitutions::GetAssignee(World, C.Civ, Duty).IsSet()) { continue; }
			TArray<const FCourtPerson*> Picks;
			for (const FCourtPerson& P : C.People) { if (P.H != C.King && !P.bDefied) { Picks.Add(&P); } }
			Algo::StableSortBy(Picks, [&HasFieldDuty](const FCourtPerson* P) { return (HasFieldDuty(P->H) ? 1000.0f : 0.0f) - (P->Grace - P->Hate); });   // 还没有在外职守的先，再比恩 − 恨
			for (int32 I = 0; I < FMath::Min(3, Picks.Num()); ++I)   // 过不了检查（武官、使节、未成年）换下一位，最多试三位
			{
				FXWCommand Cmd;
				Cmd.Verb = ECommandVerb::IssueEdict;
				Cmd.Id = TEXT("AssignDuty");
				Cmd.Issuer = C.King;
				Cmd.Source = ECommandSource::Rule;
				Cmd.Target = Picks[I]->H;
				Cmd.Ids.Add(Duty);
				if (XWAIDecisions::IssueAsKing(World, Cmd).bOk) { XWDiag::Count(TEXT("AssignDuty"), Duty, C.Civ.Index); break; }
			}
		}
	}

	/** 单独一格（两个入口梳理 T4，第 175 问甲；原第 163 问方案甲）：出征和还没指派时的建城，别国的王自己下：
	 *  下几队 = 候选处数 ×（0.75 + 0.5 × 野心）四舍五入，至少 1、不超过候选处数；求晋身的王多一队 */
	void RunExpandSlot(FXWWorld& World, FCourt& C)
	{
		const float Ambition = Tend(World, C.King, ETendency::Ambition) / 100.0f;
		const int32 Rise = XWAIDecisions::GetGoal(World, C.King) == TEXT("AimRise") ? 1 : 0;
		for (const TCHAR* Edict : { TEXT("SendExpedition"), TEXT("SendFoundCity") })
		{
			if (FName(Edict) == TEXT("SendFoundCity") && XWInstitutions::HasDutyDoer(World, C.Civ, TEXT("Duty.FoundCity"))) { continue; }
			TArray<XWRules::FExpandCandidate> List;
			XWRules::ListExpandCandidates(World, C.Civ, Edict, List);
			if (List.Num() == 0) { continue; }
			const int32 Want = FMath::Clamp(FMath::RoundToInt((float)List.Num() * (0.75f + 0.5f * Ambition)) + Rise, 1, List.Num());
			const int32 Sent = XWRules::RunExpandSlot(World, C.Civ, Edict, Want);
			XWDiag::Count(TEXT("ExpandSlot"), FName(*FString::Printf(TEXT("%s.%d.%d"), Edict, List.Num(), Sent)), C.Civ.Index);
		}
	}
} // namespace XWAICourtImpl

namespace XWAIDecisions
{

float GetAggression(const FXWWorld& World, FCivilizationHandle Civ) { return XWAICourtImpl::Aggression(World, Civ); }

EAIApproach GetApproach(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To)
{
	const int32 I = FMath::RoundToInt(XWNetwork::Get(World, XWAICourtImpl::N(From), XWAICourtImpl::ApproachKind, XWAICourtImpl::N(To))) - 1;
	return I > 0 && I < (int32)EAIApproach::Num ? (EAIApproach)I : EAIApproach::Neutral;
}

FCommandResult IssueAsKing(FXWWorld& World, const FXWCommand& Command)
{
	FCommandResult R = XWCommand::Issue(World, Command);
	if (R.bOk || R.Code != TEXT("EdictRejected")) { return R; }
	FXWCommand Again = Command;   // 被驳：施压再审；还不过、王又大胆就强行颁布
	Again.Review = (uint8)EEdictReviewMode::Pressure;
	R = XWCommand::Issue(World, Again);
	if (R.bOk || R.Code != TEXT("EdictRejected") || XWAICourtImpl::Tend(World, Command.Issuer, ETendency::Boldness) < XWAICourtImpl::Threshold(TEXT("EdictForceBoldness"))) { return R; }
	Again.Review = (uint8)EEdictReviewMode::Force;
	return XWCommand::Issue(World, Again);
}

void RunCourt(FXWWorld& World, FCivilizationHandle Civ, bool bAsPlayer)
{
	if (World.IsPlayerControlled(Civ) != bAsPlayer) { return; }
	XWAICourtImpl::FCourt C;
	C.bAsPlayer = bAsPlayer;
	XWAICourtImpl::BuildCourt(World, Civ, C);
	if (!C.King.IsSet() || !C.Data) { return; }
	XWAICourtImpl::Court() = &C;
	XW_TICK(XWAICourtImpl::UpdateApproaches(World, C));   // 分段计时（L9c 朝政节奏：p300q 里 RunCourt 涨到 1.3 秒/回合）
	XW_TICK(XWAICourtImpl::RunRescripts(World, C));
	XWAICourtImpl::BuildCourt(World, Civ, C);
	XW_TICK(XWAICourtImpl::RunEdicts(World, C));
	XWAICourtImpl::RunSchemes(World, C);   // 谋划（L9c 朝政节奏）
	if (!bAsPlayer || (World.bPlayerStandIn && XWCourtDay::IsInCourt(World)))   // 别国：指派职守、出征与没指派时的建城（两个入口梳理 T4）；犹格之国在临世里指派，托管时替身在临世里照同一套指派
	{
		XW_TICK(XWAICourtImpl::AssignFieldDuties(World, C));
		XW_TICK(XWAICourtImpl::RunExpandSlot(World, C));
	}
	XWAICourtImpl::Court() = nullptr;
}

void RunSchemeAdvice(FXWWorld& World, FCivilizationHandle Civ)
{
	if (!World.IsPlayerControlled(Civ) || !XWAging::IsNewYear(World)) { return; }
	if (!World.Edicts.Schemes.ContainsByPredicate([Civ](const FScheme& S) { return S.Civ == Civ && S.Status == ESchemeStatus::Active; })) { return; }
	XWAICourtImpl::FCourt C;
	C.bAsPlayer = true;
	XWAICourtImpl::BuildCourt(World, Civ, C);
	if (!C.King.IsSet() || !C.Data) { return; }
	XWAICourtImpl::FCourt* Before = XWAICourtImpl::Court();
	XWAICourtImpl::Court() = &C;
	XWAICourtImpl::RunSchemeAdvice(World, C);
	XWAICourtImpl::Court() = Before;
}

namespace
{
	/** 这条候选对不对得上案的主题：人 = 对他或派他；城 = 对这座城、城里的人；国 = 对这一国、它的城、它的人；别的主题不筛 */
	bool OnCaseSubject(const FXWWorld& World, FNetNode Subject, const FXWCommand& Cmd)
	{
		if (const FPersonHandle P = Subject.AsPerson(); P.IsSet()) { return Cmd.Target == P || Cmd.Actor == P || Cmd.Targets.Contains(P) || Cmd.People.Contains(P); }
		if (const FCityHandle City = Subject.AsCity(); City.IsSet()) { return Cmd.TargetCity == City || (Cmd.Target.IsSet() && World.GetCities().GetCityOf(Cmd.Target) == City); }
		if (const FCivilizationHandle K = Subject.AsCivilization(); K.IsSet())
		{
			if (Cmd.TargetCiv == K) { return true; }
			if (const FCity* City = World.GetCities().Find(Cmd.TargetCity); City && City->Civilization == K) { return true; }
			const FPerson* T = World.GetEntities().FindPerson(Cmd.Target);
			return T && T->Civilization == K;
		}
		return true;
	}

	/**
	 * 令拟案（内容审核第 2 批，用户 11-12 定甲）：用规则兜底的王那套候选与打分，只留这卷案那一门、对得上主题的；
	 * 再乘拟的人的偏向（对象是他在乎的：赏的 × DraftFriendScale、罚的 × DraftFoeScale；他恨的反过来），不同敕令至多 DraftMax 道
	 */
	int32 DraftCase(FXWWorld& World, int32 Thread, FPersonHandle Who)
	{
		const FDocCase* Case = XWDocs::FindCase(World, Thread);
		if (!Case) { return INDEX_NONE; }
		const FCivilizationHandle Civ = Case->Civ;
		const FNetNode Subject = Case->Subject;
		const FCaseKindDef* Kind = XWCases::FindKind(Case->Kind);
		const FName Gate = Kind ? Kind->Gate : NAME_None;
		XWAICourtImpl::FCourt C;
		C.bAsPlayer = true;
		XWAICourtImpl::BuildCourt(World, Civ, C);
		if (!C.King.IsSet() || !C.Data) { return INDEX_NONE; }
		XWAICourtImpl::FCourt* Before = XWAICourtImpl::Court();
		XWAICourtImpl::Court() = &C;
		TArray<FAIScored> Pool;
		XWAICourtImpl::BuildEdictPool(World, C, Pool);
		XWAICourtImpl::Court() = Before;
		const FMemorialParams& P = XWParams::Get<FMemorialParams>();
		TArray<TPair<float, const FXWCommand*>> Picks;
		for (const FAIScored& X : Pool)
		{
			const FXWCommand& Cmd = X.Candidate.Commands[0];
			const FEdictDef* Def = Cmd.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(Cmd.Id) : XWEdicts::FindByVerb(Cmd.Verb);
			const FEdictKindDef* EK = Def ? XWEdicts::FindKind(Def->Kind) : nullptr;
			if (!EK || EK->Gate != Gate || !OnCaseSubject(World, Subject, Cmd)) { continue; }
			float W = X.Weight;
			const FPersonHandle T = Cmd.Target.IsSet() ? Cmd.Target : Cmd.Targets.Num() > 0 ? Cmd.Targets[0] : FPersonHandle();
			if (T.IsSet() && T != Who)
			{
				const bool bCares = XWNetwork::Cares(World, Who, T, P.DraftCareLine);
				const bool bHates = !bCares && XWNetwork::Get(World, FNetNode::Of(Who), TEXT("Hatred"), FNetNode::Of(T)) >= P.DraftHateLine;
				if (bCares) { W *= Def->bHarms ? P.DraftFoeScale : P.DraftFriendScale; }
				else if (bHates) { W *= Def->bHarms ? P.DraftFriendScale : P.DraftFoeScale; }
			}
			Picks.Emplace(W, &Cmd);
		}
		Picks.StableSort([](const TPair<float, const FXWCommand*>& A, const TPair<float, const FXWCommand*>& B) { return A.Key > B.Key; });
		TArray<FXWCommand> Edicts;
		TSet<FName> Seen;
		for (const TPair<float, const FXWCommand*>& X : Picks)
		{
			if (Edicts.Num() >= FMath::Max(1, P.DraftMax)) { break; }
			const FName Id = X.Value->Verb == ECommandVerb::IssueEdict ? X.Value->Id : FName(GetCommandVerbId(X.Value->Verb));
			if (Seen.Contains(Id)) { continue; }
			Seen.Add(Id);
			Edicts.Add(*X.Value);
		}
		return XWMemorials::SubmitCaseDraft(World, Thread, Who, Edicts);
	}

	struct FCaseDrafterRegistrar { FCaseDrafterRegistrar() { XWCases::SetDrafter(&DraftCase); } } GCaseDrafter;
}


void AnswerBargainsAsPlayer(FXWWorld& World)
{
	const FPersonHandle Hero = World.GetProtagonist();
	TArray<FPersonHandle> Actors;
	for (const TPair<FPersonHandle, FPendingBargain>& B : World.PendingBargains) { if (B.Value.Turn == World.GetCurrentTurn()) { Actors.Add(B.Key); } }
	Actors.Sort();
	for (FPersonHandle Actor : Actors)
	{
		const FPendingBargain* B = World.PendingBargains.Find(Actor);
		if (!B) { continue; }
		FXWCommand Original;
		FString Error;
		XWCommand::FromJson(World, B->Command, Original, Error);
		FXWCommand A;
		A.Verb = ECommandVerb::AnswerBargain;
		A.Issuer = Hero;
		A.Source = ECommandSource::Player;
		A.Target = Actor;
		A.bFlag = XWObedience::CanPay(World, Actor, B->Terms) && XWObedience::CanStillGive(World, Actor, B->Terms) && XWAICourtImpl::AnswerBargain(World, Hero, Actor, Original, B->Terms);
		const FCommandResult R = XWCommand::Issue(World, A);
		XWDiag::Count(TEXT("Autopilot"), FName(*(FString(TEXT("Bargain.")) + (A.bFlag ? TEXT("Accept") : TEXT("Refuse")) + (R.bOk ? TEXT("") : TEXT(".Failed")))), INDEX_NONE);
	}
}

} // namespace XWAIDecisions

namespace
{
	/** 城破处置读进攻倾向（L8c8-3）：城破处置在 L3，倾向在这里算，登记给它（C1-07） */
	struct FSackAggression { FSackAggression() { XWCaptives::SetAggressionReader(&XWAIDecisions::GetAggression); } } GSackAggression;
}
