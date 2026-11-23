// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：朝廷、御前日、犹格的能力、剧情。

#include "Tests/ScenarioRunner.h"
#include "World/Adam.h"
#include "World/Nyarlathotep.h"
#include "World/Network.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/SignatureSkills.h"
#include "Vision/CivilizationKnowledge.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/Regime.h"
#include "World/Edicts.h"
#include "World/Factions.h"
#include "World/Memorials.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Institutions.h"
#include "World/Policies.h"
#include "World/Oracles.h"
#include "Core/XWLog.h"

namespace XWScenario
{
	/** 朝廷的场景动作：入籍、不满、使节、奈亚、官位、临世、机构与派系的每年、批奏章；认领了返回 true */
	static bool RunCourtActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto CivAt = [&Run, &S]() { int32 C = 0; S.TryGetNumberField(TEXT("Civ"), C); return Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle(); };
		if (Do == TEXT("JoinCiv"))
		{
			// 把一个人挪进另一个文明的城（犹格文明开局后补人）：{"Do":"JoinCiv","Who":"甲臣","Civ":2,"City":"门扉"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City || !Run.World.GetEntities().ReassignPerson(Run.Get(Who), CivAt()) || !Run.World.GetCities().AddCitizen(*City, Run.Get(Who), Run.World.GetEntities())) { Run.Fail(Index, TEXT("JoinCiv failed for ") + Who); }
			return true;
		}
		if (Do == TEXT("Discontent"))
		{
			// 他所在派系的不满直接写成这个数：{"Do":"Discontent","Who":"头领","Value":99}
			const int32 Org = XWFactions::FindFactionOf(Run.World, Run.Get(Who));
			const FFactionState* St = XWFactions::Find(Run.World, Org);
			if (!St) { Run.Fail(Index, Who + TEXT(" is in no faction")); return true; }
			XWNetwork::SetValue(Run.World, FNetNode::OfOrganization(Org), TEXT("Discontent"), FNetNode::Of(St->Civ), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("EnvoyChance"))
		{
			// 定开战时扣下、杀掉使节的几率（百分数，Params 的 Diplomacy.EnvoySeizeChance / EnvoyKillChance）：{"Do":"EnvoyChance","Seize":100,"Kill":0}
			Run.World.DiplomacyParams.EnvoySeizeChance = static_cast<float>(S.GetNumberField(TEXT("Seize")));
			Run.World.DiplomacyParams.EnvoyKillChance = static_cast<float>(S.GetNumberField(TEXT("Kill")));
			return true;
		}
		if (Do == TEXT("NyarYear"))
		{
			// 把奈亚下一次附身的年份拨到 Next（不给 = 不动），再跑一次奈亚的每年：{"Do":"NyarYear","Next":0}
			int32 Next = INDEX_NONE;
			if (S.TryGetNumberField(TEXT("Next"), Next)) { Run.World.Nyarlathotep.NextYear = Next; }
			XWNyarlathotep::TickYear(Run.World);
			return true;
		}
		if (Do == TEXT("OfficialShare"))
		{
			// 改这一局的官位上限（本国成年人的几成，Params 的 Regime.OfficialShare）：{"Do":"OfficialShare","Value":0}（测别的系统时不让人被拉去当官）
			Run.World.RegimeParams.OfficialShare = static_cast<float>(S.GetNumberField(TEXT("Value")));
			return true;
		}
		if (Do == TEXT("Court"))
		{
			// 不看日历开一次临世（敕令次数清零、呈册）：{"Do":"Court"}（犹格之国的敕令只在临世里下、一次三道）
			XWCourtDay::Open(Run.World);
			return true;
		}
		if (Do == TEXT("InstitutionTurn"))
		{
			// 只跑机构的每回合（星亮了立机构、新旧交替）与官职的每年（告老、补缺）：{"Do":"InstitutionTurn","Year":true}
			XWInstitutions::TickTurn(Run.World);
			if (S.HasField(TEXT("Year")) && S.GetBoolField(TEXT("Year"))) { XWOffices::TickYear(Run.World); }
			XWOffices::TickTurn(Run.World);
			return true;
		}
		if (Do == TEXT("FactionYear"))
		{
			// 只跑派系的年头结算（谁入、头领、散）：{"Do":"FactionYear"}
			XWFactions::TickYear(Run.World);
			return true;
		}
		if (Do == TEXT("RescriptFirst"))
		{
			// 批这一国第一本待批的某种奏章：{"Do":"RescriptFirst","Civ":2,"Cause":"FactionPetition","Verdict":"Approve","Expect":"Ok"}
			const FCivilizationHandle Civ = CivAt();
			TArray<const FMemorial*> Pending;
			XWMemorials::GetPending(Run.World, Civ, Pending);
			const FName Cause(*S.GetStringField(TEXT("Cause")));
			const FMemorial* const* M = Pending.FindByPredicate([Cause](const FMemorial* X) { return X->Cause == Cause; });
			if (!M) { Run.Fail(Index, TEXT("no pending memorial of ") + Cause.ToString()); return true; }
			FXWCommand C;
			C.Verb = ECommandVerb::Rescript;
			C.Issuer = Run.World.GetRulerOf(Civ);
			C.Source = ECommandSource::Scenario;
			C.Slot = (*M)->Id;
			C.Id = FName(*S.GetStringField(TEXT("Verdict")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			if (R.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("rescript expected %s, got %s (%s)"), *Want, *R.Code, *R.Text)); }
			return true;
		}
		return false;
	}

	/** 朝廷的场景检查：国策、听令、派系、官职、奏章；认领了返回 true */
	static bool RunCourtChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto CivAt = [&Run, &S]() { int32 C = 0; S.TryGetNumberField(TEXT("Civ"), C); return Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle(); };
		if (Check == TEXT("Policy"))
		{
			// 国策：{"Check":"Policy","Civ":0,"Id":"…","Enacted":true,"Slots":2,"Used":1,"Pushing":"…","Stage":1}
			const FCivilizationHandle Civ = CivAt();
			TArray<const FPolicyDef*> Enacted;
			XWPolicies::GetEnacted(Run.World, Civ, Enacted);
			FString Id;
			bool bWant = false;
			if (S.TryGetStringField(TEXT("Id"), Id) && S.TryGetBoolField(TEXT("Enacted"), bWant) && Enacted.ContainsByPredicate([&Id](const FPolicyDef* D) { return D->Id == FName(*Id); }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("policy %s enacted expected %d"), *Id, bWant ? 1 : 0)); }
			int32 N = 0;
			if (S.TryGetNumberField(TEXT("Slots"), N) && XWRegime::GetPolicySlots(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("policy slots expected %d, got %d"), N, XWRegime::GetPolicySlots(Run.World, Civ))); }
			if (S.TryGetNumberField(TEXT("Used"), N) && XWPolicies::CountUsed(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("policy slots used expected %d, got %d"), N, XWPolicies::CountUsed(Run.World, Civ))); }
			int32 Stage = 0, Blocked = 0;
			const FName Pushing = XWPolicies::GetPushing(Run.World, Civ, &Stage, &Blocked);
			FString WantPush;
			if (S.TryGetStringField(TEXT("Pushing"), WantPush) && Pushing != FName(*WantPush)) { Run.Fail(Index, FString::Printf(TEXT("pushing expected '%s', got '%s'"), *WantPush, *Pushing.ToString())); }
			if (S.TryGetNumberField(TEXT("Stage"), N) && Stage != N) { Run.Fail(Index, FString::Printf(TEXT("push stage expected %d, got %d"), N, Stage)); }
			if (S.TryGetNumberField(TEXT("Schemes"), N) && XWEdicts::GetSchemeLimit(Run.World, Civ) != N) { Run.Fail(Index, FString::Printf(TEXT("scheme limit expected %d, got %d"), N, XWEdicts::GetSchemeLimit(Run.World, Civ))); }
			return true;
		}
		if (Check == TEXT("Obey"))
		{
			// 听令（只读）：{"Check":"Obey","Who":"甲臣","Verb":"IssueEdict","Id":"Watch","Target":"乙臣","Answer":"Delay","Reason":"Cherished"}
			ECommandVerb Verb = ECommandVerb::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Verb")), &GetCommandVerbId, Verb)) { Run.Fail(Index, TEXT("bad Verb")); return true; }
			FString Id, Target;
			S.TryGetStringField(TEXT("Id"), Id);
			S.TryGetStringField(TEXT("Target"), Target);
			const FEdictDef* Def = Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(FName(*Id)) : nullptr;
			const FObedienceVerdict V = XWObedience::Judge(Run.World, Run.Get(Who), Verb, Def ? XWEdicts::GetDanger(Def->Id) : -1.0f, Def && Def->bHarms ? Run.Get(Target) : FPersonHandle());
			static const TCHAR* Answers[] = { TEXT("Obey"), TEXT("Bargain"), TEXT("Delay"), TEXT("Refuse") };
			FString Want;
			if (S.TryGetStringField(TEXT("Answer"), Want) && Want != Answers[static_cast<int32>(V.Answer)]) { Run.Fail(Index, FString::Printf(TEXT("obey expected %s, got %s (score %.1f, reason %s)"), *Want, Answers[static_cast<int32>(V.Answer)], V.Score, *V.Reason.ToString())); }
			if (S.TryGetStringField(TEXT("Reason"), Want) && FName(*Want) != V.Reason) { Run.Fail(Index, FString::Printf(TEXT("obey reason expected %s, got %s"), *Want, *V.Reason.ToString())); }
			return true;
		}
		if (Check == TEXT("Faction"))
		{
			// 派系：{"Check":"Faction","Who":"甲臣","In":true,"Head":"甲臣","Backlash":false}；{"Check":"Faction","Civ":0,"Count":1}
			if (!Who.IsEmpty())
			{
				const int32 Org = XWFactions::FindFactionOf(Run.World, Run.Get(Who));
				bool bWant = false;
				if (S.TryGetBoolField(TEXT("In"), bWant) && (Org != INDEX_NONE) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s in a faction expected %d"), *Who, bWant ? 1 : 0)); }
				FString Head;
				if (S.TryGetStringField(TEXT("Head"), Head) && XWFactions::GetHead(Run.World, Org) != Run.Get(Head)) { Run.Fail(Index, TEXT("faction head expected ") + Head); }
				if (S.TryGetBoolField(TEXT("Backlash"), bWant) && XWFactions::IsInBacklash(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("backlash expected %d"), bWant ? 1 : 0)); }
				double AtLeast = 0.0;
				if (S.TryGetNumberField(TEXT("PowerAtLeast"), AtLeast) && XWFactions::GetPower(Run.World, Org) < AtLeast) { Run.Fail(Index, FString::Printf(TEXT("faction power %.2f below %.2f"), XWFactions::GetPower(Run.World, Org), AtLeast)); }
				return true;
			}
			const FCivilizationHandle Civ = CivAt();
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			const int32 Got = Run.World.Factions.List.FilterByPredicate([Civ](const FFactionState& X) { return X.Civ == Civ; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("factions expected %d, got %d"), Want, Got)); }
			return true;
		}
		if (Check == TEXT("Office"))
		{
			// 他现在的职位：{"Check":"Office","Who":"甲兵","Is":"Censor"}（空 = 没有）
			const FOfficeDef* O = XWOffices::GetOffice(Run.World, Run.Get(Who));
			const FName Want(*S.GetStringField(TEXT("Is")));
			const FName Got = O ? O->Id : NAME_None;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s office expected '%s', got '%s'"), *Who, *Want.ToString(), *Got.ToString())); }
			return true;
		}
		if (Check == TEXT("Memorials"))
		{
			// 这一国王手里待批的某种奏章有几本：{"Check":"Memorials","Civ":2,"Cause":"Thanks","Count":1}
			TArray<const FMemorial*> Pending;
			XWMemorials::GetPending(Run.World, CivAt(), Pending);
			const FName Cause(*S.GetStringField(TEXT("Cause")));
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			const int32 Got = Pending.FilterByPredicate([Cause](const FMemorial* X) { return X->Cause == Cause; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("pending %s memorials expected %d, got %d"), *Cause.ToString(), Want, Got)); }
			return true;
		}
		return false;
	}

	bool RunCourtStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunCourtActions(Run, Index, S, Do, Check, Who)) { return true; }
		return RunCourtChecks(Run, Index, S, Do, Check, Who);
	}

	/** 临世、案、神谕牌的场景步骤 */
	bool RunCourtDayStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - static_cast<float>(V)) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < static_cast<float>(V) - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
		};
		auto CivAt = [&Run, &S]() { int32 C = 0; S.TryGetNumberField(TEXT("Civ"), C); return Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle(); };
		if (Do == TEXT("CourtNext"))   // 走到下一段：{"Do":"CourtNext"}
		{
			XWCourtDay::Next(Run.World);
			return true;
		}
		if (Do == TEXT("CourtGoTo"))   // 去一样可选的段：{"Do":"CourtGoTo","Segment":"Seg.Docs","Expect":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWCourtDay::GoTo(Run.World, FName(*S.GetStringField(TEXT("Segment")))) != bWant) { Run.Fail(Index, TEXT("CourtGoTo result differs")); }
			return true;
		}
		if (Check == TEXT("Court"))   // {"Check":"Court","InCourt":true,"Segment":"Seg.Oracle","Tutorial":true,"Edicts":0,"Unhandled":1}
		{
			bool B = false;
			if (S.TryGetBoolField(TEXT("InCourt"), B) && XWCourtDay::IsInCourt(Run.World) != B) { Run.Fail(Index, TEXT("InCourt differs")); }
			if (S.TryGetBoolField(TEXT("Tutorial"), B) && XWCourtDay::IsTutorial(Run.World) != B) { Run.Fail(Index, TEXT("Tutorial differs")); }
			FString Seg;
			if (S.TryGetStringField(TEXT("Segment"), Seg))
			{
				const FCourtSegmentDef* D = XWCourtDay::GetCurrentSegment(Run.World);
				if (!D || D->Id != FName(*Seg)) { Run.Fail(Index, FString::Printf(TEXT("segment expected %s, got %s"), *Seg, D ? *D->Id.ToString() : TEXT("-"))); }
			}
			Compare(TEXT("Edicts"), static_cast<float>(Run.World.Court.EdictsUsed));
			Compare(TEXT("Unhandled"), static_cast<float>(XWCourtDay::CountUnhandled(Run.World)));
			return true;
		}
		if (Do == TEXT("OracleCard"))   // 把这次抽的牌换成指定的（抽牌是随机的）：{"Do":"OracleCard","Arcana":"Justice","Suits":["Cups"]}
		{
			if (!XWOracles::GetCurrentCard(Run.World)) { Run.Fail(Index, TEXT("no oracle card")); return true; }
			FOracleCard& Card = Run.World.Oracles.Cards.Last();
			Card.Arcana = FName(*S.GetStringField(TEXT("Arcana")));
			Card.Suits.Reset();
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Suits"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Card.Suits.Add(FName(*V->AsString())); } }
			return true;
		}
		if (Check == TEXT("OracleCards"))   // 牌各几张：{"Check":"OracleCards","Active":1,"Done":0,"Failed":0}
		{
			int32 N[static_cast<int32>(EOracleCardStatus::Num)] = {};
			for (const FOracleCard& C : Run.World.Oracles.Cards) { ++N[static_cast<int32>(C.Status)]; }
			Compare(TEXT("Active"), static_cast<float>(N[static_cast<int32>(EOracleCardStatus::Active)]));
			Compare(TEXT("Done"), static_cast<float>(N[static_cast<int32>(EOracleCardStatus::Done)]));
			Compare(TEXT("Failed"), static_cast<float>(N[static_cast<int32>(EOracleCardStatus::Failed)]));
			return true;
		}
		if (Do == TEXT("HandleCaseFirst"))   // 主角处理这一国这一类第一卷开着的案（场景里不知道线号）：{"Do":"HandleCaseFirst","Civ":2,"Kind":"Case.Military","Act":"Act.Approve","Expect":"Ok"}
		{
			const FCivilizationHandle Civ = CivAt();
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const FDocCase* Case = Run.World.Documents.Cases.FindByPredicate([&](const FDocCase& C) { return C.IsOpen() && C.Civ == Civ && C.Kind == Kind; });
			if (!Case) { Run.Fail(Index, TEXT("no open case of kind ") + Kind.ToString()); return true; }
			FXWCommand C;
			C.Verb = ECommandVerb::HandleCase;
			C.Issuer = Run.World.GetProtagonist();
			C.Source = ECommandSource::Scenario;
			C.Slot = Case->Thread;
			C.Id = FName(*S.GetStringField(TEXT("Act")));
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("HandleCase expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		if (Do == TEXT("MemorialYear"))   // 只跑奏章的年头（年终奏报、请拨款、欠俸、荐人……）：{"Do":"MemorialYear"}
		{
			XWMemorials::TickYear(Run.World);
			return true;
		}
		if (Check == TEXT("Cases"))   // 这一国的案：{"Check":"Cases","Civ":2,"Open":1,"Sudden":0,"Blocking":0,"Kind":"Case.Finance","Memorials":2,"Defaulted":1}
		{
			const FCivilizationHandle Civ = CivAt();
			int32 Open = 0, Sudden = 0, Defaulted = 0, Memorials = 0;
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText);
			for (const FDocCase& C : Run.World.Documents.Cases)
			{
				if (C.Civ != Civ || (bKind && C.Kind != FName(*KindText))) { continue; }
				if (C.IsOpen()) { ++Open; if (C.bSudden) { ++Sudden; } Memorials = FMath::Max(Memorials, C.Memorials.Num()); }
				if (C.Status == ECaseStatus::Defaulted) { ++Defaulted; }
			}
			Compare(TEXT("Open"), static_cast<float>(Open));
			Compare(TEXT("Sudden"), static_cast<float>(Sudden));
			Compare(TEXT("Defaulted"), static_cast<float>(Defaulted));
			Compare(TEXT("Memorials"), static_cast<float>(Memorials));
			Compare(TEXT("Blocking"), static_cast<float>(XWMemorials::CountBlocking(Run.World, Civ)));
			return true;
		}
		return false;
	}

	/** 暗中差事、亚当、封印、奈亚附身与藏起的事；认领了返回 true */
	static bool RunAbilityAdamSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("AbilitySecretErrand"))   // 暗中差事对着一个人：{"Do":"AbilitySecretErrand","Name":"监视","Kind":"Watch","Leader":"甲臣","Target":"乙王"}
		{
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Run.Get(S.GetStringField(TEXT("Leader")));
			O.Target = FNetNode::Of(Run.Get(S.GetStringField(TEXT("Target"))));
			FString Why;
			const int32 Id = XWErrands::Start(Run.World, O, &Why);
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("secret errand failed: ") + Why); return true; }
			Run.Marks.Add(TEXT("#Errand") + S.GetStringField(TEXT("Name")), static_cast<float>(Id));
			return true;
		}
		if (Do == TEXT("SpawnAdam"))   // 造亚当（囚在树根，两位看护者）：{"Do":"SpawnAdam","As":"亚当"}
		{
			XWAdam::SpawnAdam(Run.World);
			if (!Run.World.GetEntities().FindPerson(Run.World.Adam)) { Run.Fail(Index, TEXT("Adam was not spawned")); return true; }
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, Run.World.Adam); }
			for (int32 I = 0; I < Run.World.AdamState.Guardians.Num(); ++I) { Run.People.Add(FString::Printf(TEXT("%s#%d"), *(As.IsEmpty() ? FString(TEXT("Adam")) : As), I + 1), Run.World.AdamState.Guardians[I]); }
			return true;
		}
		if (Do == TEXT("FreeAdam"))   // 救出亚当、入籍这一国（B2 的那一仗回调的入口）：{"Do":"FreeAdam","Civ":2,"Expect":true}
		{
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			const bool bGot = XWAdam::Free(Run.World, Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle());
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("FreeAdam expected %d, got %d"), bWant ? 1 : 0, bGot ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Adam"))   // {"Check":"Adam","Caged":true,"Freed":false,"Guardians":2,"Tile":"TreeRoot"}
		{
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Caged"), bWant) && XWAdam::IsCaged(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("Adam caged expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("Freed"), bWant) && XWAdam::IsFreed(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("Adam freed expected %d"), bWant ? 1 : 0)); }
			double N = 0.0;
			if (S.TryGetNumberField(TEXT("Guardians"), N) && Run.World.AdamState.Guardians.Num() != static_cast<int32>(N)) { Run.Fail(Index, FString::Printf(TEXT("guardians expected %d, got %d"), static_cast<int32>(N), Run.World.AdamState.Guardians.Num())); }
			FString Where;
			const FPerson* A = Run.World.GetEntities().FindPerson(Run.World.Adam);
			if (S.TryGetStringField(TEXT("Tile"), Where) && Where == TEXT("TreeRoot") && (!A || !A->IsOnMap() || A->TileIndex != XWAdam::FindTreeRootTile(Run.World))) { Run.Fail(Index, TEXT("Adam is not at the tree root")); }
			bool bImmobile = false;
			if (S.TryGetBoolField(TEXT("Immobile"), bImmobile) && (A ? (A->MaxMovement <= 0.0f) : false) != bImmobile) { Run.Fail(Index, FString::Printf(TEXT("Adam immobile expected %d"), bImmobile ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Sealed"))   // {"Check":"Sealed","Who":"主角","Is":true,"GodSkill":true}：术式被封；解封后神赐槽里有没有一条
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			bool bWant = true;
			if (S.TryGetBoolField(TEXT("Is"), bWant) && P->bSkillsSealed != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s sealed expected %d"), *Who, bWant ? 1 : 0)); }
			bool bGod = false;
			if (S.TryGetBoolField(TEXT("GodSkill"), bGod))
			{
				bool bHas = false;
				for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot) { if (!XWSignatureSkills::GetGodSkillPathway(P->SkillSlots[Slot]).IsNone()) { bHas = true; } }
				if (bHas != bGod) { Run.Fail(Index, FString::Printf(TEXT("%s god skill expected %d"), *Who, bGod ? 1 : 0)); }
			}
			return true;
		}
		if (Check == TEXT("NyarPossessed"))   // {"Check":"NyarPossessed","Who":"乙王","Is":true}：这个人现在被奈亚附身没有
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FString Name = S.GetStringField(TEXT("Who"));
			if (XWNyarlathotep::IsPossessed(Run.World, Run.Get(Name)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s possessed expected %d"), *Name, bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("NyarHidden"))   // {"Check":"NyarHidden","Kind":"AdamLink","Is":true}：奈亚藏了这件事没有
		{
			const FString Kind = S.GetStringField(TEXT("Kind"));
			int32 K = INDEX_NONE;
			for (int32 I = 0; I < static_cast<int32>(ENyarHidden::Num); ++I) { if (Kind == GetNyarHiddenId(static_cast<ENyarHidden>(I))) { K = I; } }
			if (K == INDEX_NONE) { Run.Fail(Index, TEXT("unknown hidden kind ") + Kind); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWNyarlathotep::IsHidden(Run.World, static_cast<ENyarHidden>(K)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("hidden %s expected %d"), *Kind, bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 拨命运、看透一个人、看见一格、心声；认领了返回 true */
	static bool RunAbilityFateSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto ErrandId = [&Run, &S]() { const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Errand"))); return Id ? static_cast<int32>(*Id) : INDEX_NONE; };
		if (Do == TEXT("AbilityFate"))   // 拨那一桩：{"Do":"AbilityFate","Who":"主角","Errand":"巡查","Expect":"Ok"}
		{
			FXWCommand C;
			C.Verb = ECommandVerb::YogFate;
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			C.Slot = ErrandId();
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			if (R.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("%s expected %s, got %s (%s)"), *Do, *Want, *R.Code, *R.Text)); }
			return true;
		}
		if (Do == TEXT("AbilityFateRatio"))   // 差事推两回合：拨过的那一回合的进度是下一回合的几倍：{"Do":"AbilityFateRatio","Errand":"巡查","Ratio":1.5}
		{
			const FErrand* E = XWErrands::Find(Run.World, ErrandId());
			if (!E) { Run.Fail(Index, TEXT("no such errand")); return true; }
			const int32 Id = E->Id;
			const float P0 = E->Progress;
			XWErrands::TickTurn(Run.World);
			const float P1 = XWErrands::Find(Run.World, Id)->Progress;
			XWErrands::TickTurn(Run.World);
			const float P2 = XWErrands::Find(Run.World, Id)->Progress;
			const float Got = P2 - P1 > 0.0f ? (P1 - P0) / (P2 - P1) : 0.0f;
			if (!FMath::IsNearlyEqual(Got, static_cast<float>(S.GetNumberField(TEXT("Ratio"))), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("nudged progress ratio expected %.2f, got %.2f (%.1f, %.1f, %.1f)"), S.GetNumberField(TEXT("Ratio")), Got, P0, P1, P2)); }
			return true;
		}
		if (Check == TEXT("AbilityRevealed"))   // {"Check":"AbilityRevealed","Who":"乙民","Is":true}：这一回合他的一切都看得到（开了面板或在亲临那一片）
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWYogAbilities::IsRevealed(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s revealed expected %d"), *Who, bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("AbilitySees"))   // {"Check":"AbilitySees","Civ":2,"Tile":[40,25],"Is":true}：那一格这个文明此刻看得见
		{
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilizationKnowledge* K = Run.CivList.IsValidIndex(C) ? Run.World.GetKnowledge(Run.CivList[C]) : nullptr;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!K || K->IsVisible(TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile visible expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("AbilityInner"))   // {"Check":"AbilityInner","Who":"甲臣","Has":true,"Love":"甲恋","Grudge":"乙王"}：心声里的「他心里」
		{
			FInnerView View;
			const bool bHas = XWYogAbilities::GetInnerView(Run.World, Run.Get(Who), View);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bHas != bWant) { Run.Fail(Index, FString::Printf(TEXT("inner view expected %d"), bWant ? 1 : 0)); return true; }
			FString Text;
			if (S.TryGetStringField(TEXT("Love"), Text) && View.Love != Run.Get(Text)) { Run.Fail(Index, TEXT("hidden love expected ") + Text); }
			if (S.TryGetStringField(TEXT("Grudge"), Text) && View.Grudge != Run.Get(Text)) { Run.Fail(Index, TEXT("grudge expected ") + Text); }
			return true;
		}
		return false;
	}

	/** 犹格·索托斯的能力的场景步骤：放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深。指令本身走 "Cmd" */
	bool RunAbilityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const bool bAdamStep = Do == TEXT("SpawnAdam") || Do == TEXT("FreeAdam") || Check == TEXT("Adam") || Check == TEXT("Sealed") || Check == TEXT("NyarHidden") || Check == TEXT("NyarPossessed") || Do == TEXT("NyarYear");   // 亚当、禁制、奈亚
		if (!Do.StartsWith(TEXT("Ability")) && !Check.StartsWith(TEXT("Ability")) && !bAdamStep) { return false; }
		if (RunAbilityAdamSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunAbilityFateSteps(Run, Index, S, Do, Check, Who);
	}

	/** 剧情的结算、挑碎片与检查（讲故事者的倾向、发生过没有、每回合几段、角色）；认领了返回 true */
	static bool RunStoryPlaySteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const int32 C = S.HasField(TEXT("Civ")) ? static_cast<int32>(S.GetNumberField(TEXT("Civ"))) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		auto IsFragment = [](const FStoryRecord& R) { const FStoryDef* D = XWStory::FindStory(R.Id); return D && D->Layer == EStoryLayer::Fragment; };
		if (Do == TEXT("StoryResolve"))   // {"Do":"StoryResolve","TurnStart":false}
		{
			bool bStart = false;
			S.TryGetBoolField(TEXT("TurnStart"), bStart);
			XWStoryEngine::Resolve(Run.World, bStart);
			return true;
		}
		if (Do == TEXT("StoryPick"))
		{
			// 报几个触发再结算，看讲故事者挑了什么：{"Do":"StoryPick","Civ":1,"Triggers":[{"Trigger":"Event.Married","Who":"甲","Other":"乙"}],"Count":1,"Has":["Frag.X"],"Not":["Frag.Y"]}
			// 挑中的碎片的张力要和讲故事者这时要的方向一致（要加压时不能是负的，要放松时不能是正的）
			const int32 Want = XWStoryEngine::GetWantedDirection(Run.World, Civ);
			const int32 Before = Run.World.StoryState.Records.Num();
			const TArray<TSharedPtr<FJsonValue>>* Triggers = nullptr;
			if (S.TryGetArrayField(TEXT("Triggers"), Triggers))
			{
				for (const TSharedPtr<FJsonValue>& V : *Triggers)
				{
					const TSharedPtr<FJsonObject>& T = V->AsObject();
					FString W, O;
					T->TryGetStringField(TEXT("Who"), W);
					T->TryGetStringField(TEXT("Other"), O);
					XWStoryEngine::Note(Run.World, T->GetStringField(TEXT("Trigger")), Run.Get(W), Run.Get(O));
				}
			}
			XWStoryEngine::Resolve(Run.World, false);
			int32 New = 0;
			for (int32 I = Before; I < Run.World.StoryState.Records.Num(); ++I)
			{
				const FStoryRecord& R = Run.World.StoryState.Records[I];
				if (!IsFragment(R) || R.Civ != Civ) { continue; }
				++New;
				if ((Want > 0 && R.Tension < 0) || (Want < 0 && R.Tension > 0)) { Run.Fail(Index, FString::Printf(TEXT("storyteller wanted %d but %s has tension %d"), Want, *R.Id, R.Tension)); }
			}
			int32 Count = 0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && New != Count) { Run.Fail(Index, FString::Printf(TEXT("fragments expected %d, got %d"), Count, New)); }
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Has"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { if (!XWStoryEngine::FindRecord(Run.World, V->AsString())) { Run.Fail(Index, V->AsString() + TEXT(" expected to happen")); } } }
			if (S.TryGetArrayField(TEXT("Not"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { if (XWStoryEngine::FindRecord(Run.World, V->AsString())) { Run.Fail(Index, V->AsString() + TEXT(" expected not to happen")); } } }
			return true;
		}
		if (Check == TEXT("StoryWant"))   // {"Check":"StoryWant","Civ":1,"Is":1}：讲故事者这时要加压（1）、放松（-1）还是不偏（0）
		{
			const int32 Got = XWStoryEngine::GetWantedDirection(Run.World, Civ);
			if (Got != static_cast<int32>(S.GetNumberField(TEXT("Is")))) { Run.Fail(Index, FString::Printf(TEXT("storyteller direction expected %d, got %d (tension %.1f, target %.1f)"), static_cast<int32>(S.GetNumberField(TEXT("Is"))), Got, XWStoryEngine::GetTension(Run.World, Civ), XWStoryEngine::GetTargetTension(Run.World, Civ))); }
			return true;
		}
		if (Check == TEXT("StoryHappened"))   // {"Check":"StoryHappened","Id":"Ending.Assassinated","Is":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FString Id = S.GetStringField(TEXT("Id"));
			if ((XWStoryEngine::FindRecord(Run.World, Id) != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %s"), *Id, bWant ? TEXT("to have happened") : TEXT("not to have happened"))); }
			return true;
		}
		if (Check == TEXT("StoryPerTurn"))   // {"Check":"StoryPerTurn","Civ":1,"Max":1}：这个文明每回合的碎片不超过几段
		{
			TMap<int32, int32> PerTurn;
			for (const FStoryRecord& R : Run.World.StoryState.Records) { if (IsFragment(R) && R.Civ == Civ) { ++PerTurn.FindOrAdd(R.Turn); } }
			for (const TPair<int32, int32>& P : PerTurn) { if (P.Value > static_cast<int32>(S.GetNumberField(TEXT("Max")))) { Run.Fail(Index, FString::Printf(TEXT("turn %d had %d fragments"), P.Key, P.Value)); } }
			return true;
		}
		if (Check == TEXT("StoryRole"))
		{
			// 这几个人演这几个角色时，这个角色位的条件成不成立：{"Check":"StoryRole","Id":"Frag.GuanBao","Role":"Friend","Roles":{"Hero":"甲","Friend":"乙"},"Is":true}
			const FStoryDef* Story = XWStory::FindStory(S.GetStringField(TEXT("Id")));
			const FStoryRole* Role = Story ? Story->FindRole(S.GetStringField(TEXT("Role"))) : nullptr;
			if (!Role) { Run.Fail(Index, TEXT("no such story or role")); return true; }
			FStoryBinding Binding;
			Binding.MainRole = Story->Roles[0].Name;
			const TSharedPtr<FJsonObject>* Roles = nullptr;
			if (S.TryGetObjectField(TEXT("Roles"), Roles)) { for (const TPair<FString, TSharedPtr<FJsonValue>>& R : (*Roles)->Values) { Binding.Roles.Add(R.Key, Run.Get(R.Value->AsString())); } }
			TArray<FString> Trace;
			const bool bGot = XWStory::Evaluate(Run.World, Role->Condition, Binding, &Trace) == EStoryTruth::True;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("role %s expected %d: %s"), *Role->Name, bWant ? 1 : 0, *FString::Join(Trace, TEXT(" | ")))); }
			return true;
		}
		return false;
	}

	/** 玩家选剧情、剧情标签、经历、本朝史；认领了返回 true */
	static bool RunStoryRecordSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const int32 C = S.HasField(TEXT("Civ")) ? static_cast<int32>(S.GetNumberField(TEXT("Civ"))) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		if (Do == TEXT("StoryChoose"))   // 玩家走完一段等他选的剧情：{"Do":"StoryChoose","Civ":1,"Id":"Prologue.FirstHeart","Path":[1,1]}
		{
			TArray<int32> Path;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Path"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Path.Add(static_cast<int32>(V->AsNumber())); } }
			const EStoryChoiceResult Got = XWStoryEngine::Choose(Run.World, Civ, S.GetStringField(TEXT("Id")), Path);
			if (Got != EStoryChoiceResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("story choice refused: %s"), GetStoryChoiceResultName(Got))); }
			return true;
		}
		if (Check == TEXT("StoryTag"))   // {"Check":"StoryTag","Who":"主角","Tag":"Lean.Curious","Has":true}
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (XWStoryEngine::HasTag(Run.World, Run.Get(Who), FName(*S.GetStringField(TEXT("Tag")))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s tag %s expected %d"), *Who, *S.GetStringField(TEXT("Tag")), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("Experience"))   // 经历（N18 并进人际事件表后读数不变）：{"Check":"Experience","Who":"主角","Id":"FoundedCity","Count":1}
		{
			const FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FExperienceTotal* T = P ? P->Experiences.FindTotal(FName(*S.GetStringField(TEXT("Id")))) : nullptr;
			const int32 Got = T ? T->Count : 0;
			if (Got != static_cast<int32>(S.GetNumberField(TEXT("Count")))) { Run.Fail(Index, FString::Printf(TEXT("%s experience %s expected %d, got %d"), *Who, *S.GetStringField(TEXT("Id")), static_cast<int32>(S.GetNumberField(TEXT("Count"))), Got)); }
			return true;
		}
		if (Check == TEXT("ReignHistory"))   // 主角死后拼好的本朝史：{"Check":"ReignHistory","Cause":"Assassinated","AtLeast":4}
		{
			FString Cause;
			if (S.TryGetStringField(TEXT("Cause"), Cause) && Run.World.StoryState.EndingCause != FName(*Cause)) { Run.Fail(Index, FString::Printf(TEXT("ending cause expected %s, got %s"), *Cause, *Run.World.StoryState.EndingCause.ToString())); }
			int32 AtLeast = 1;
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			if (Run.World.StoryState.ReignHistory.Num() < AtLeast) { Run.Fail(Index, FString::Printf(TEXT("reign history expected at least %d paragraphs, got %d"), AtLeast, Run.World.StoryState.ReignHistory.Num())); }
			for (const FString& P : Run.World.StoryState.ReignHistory) { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] reign history: %s"), *P); }
			return true;
		}
		return false;
	}

	/** 剧情：讲故事者、选角读关系网络、标签、结局与本朝史、经历；放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深 */
	bool RunStoryStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		const bool bMine = (Do.StartsWith(TEXT("Story")) && Do != TEXT("StoryOpinion")) || Check.StartsWith(TEXT("Story")) || Check == TEXT("Experience") || Check == TEXT("ReignHistory");
		if (!bMine) { return false; }
		if (RunStoryPlaySteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunStoryRecordSteps(Run, Index, S, Do, Check, Who);
	}
}
