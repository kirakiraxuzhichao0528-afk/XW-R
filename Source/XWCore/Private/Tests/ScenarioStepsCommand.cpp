// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：指令与观察（Cmd、Obs*、LogHas、CmdLog）、外交（关系、交易、观感、情报、协议）。

#include "Tests/ScenarioRunner.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Era.h"
#include "World/Kin.h"
#include "World/Stances.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Commands.h"
#include "World/Observation.h"
#include "World/MoveOrders.h"
#include "World/Loyalty.h"
#include "Entity/DistrictTypes.h"
#include "World/TradeRoutes.h"
#include "World/Items.h"
#include "Vision/CivilizationKnowledge.h"
#include "Entity/CivilizationTypes.h"
#include "World/Territory.h"
#include "World/Regime.h"
#include "World/SkillResearch.h"

namespace XWScenario
{
	/** 下一条指令并核对结果；认领了返回 true */
	static bool RunIssueCommandStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Cmd"))
		{
			// 走统一入口下一条指令：{"Do":"Cmd","Who":"下令的人","Verb":"移动","Actor":"人","Tile":[列,行],"Tiles":[[列,行]…],"Target":"人","People":["人"…],"Item":"物品名","Items":[…],"ExpectFail":true（只要求失败）,
			//   "City":"城","TargetCity":"城","TargetCiv":文明序号,"Id":"…","Slot":0,"Amount":1,"Flag":true,"DryRun":true（只检查）,"Expect":"Ok"}
			// 每条都先转成 JSON 再读回来用（顺带验证 JSON 来回不丢东西）
			FXWCommand C;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Verb")), &GetCommandVerbId, C.Verb)) { Run.Fail(Index, TEXT("unknown Cmd Verb")); return true; }
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			FString Text;
			if (S.TryGetStringField(TEXT("Actor"), Text)) { C.Actor = Run.Get(Text); }
			if (S.TryGetStringField(TEXT("Target"), Text)) { C.Target = Run.Get(Text); }
			if (S.HasField(TEXT("Tile"))) { C.Tile = TileAt(Run, S, TEXT("Tile")); }
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Tiles"), List))
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
					C.Tiles.Add(Run.World.GetGrid().ToIndex(FHexOffset(static_cast<int32>(A[0]->AsNumber()), static_cast<int32>(A[1]->AsNumber()))));
				}
			}
			if (S.TryGetArrayField(TEXT("People"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.People.Add(Run.Get(V->AsString())); } }
			if (S.TryGetStringField(TEXT("City"), Text)) { if (const FCityHandle* H = Run.Cities.Find(Text)) { C.City = *H; } }
			if (S.TryGetStringField(TEXT("TargetCity"), Text)) { if (const FCityHandle* H = Run.Cities.Find(Text)) { C.TargetCity = *H; } }
			int32 Number = 0;
			if (S.TryGetNumberField(TEXT("TargetCiv"), Number) && Run.CivList.IsValidIndex(Number)) { C.TargetCiv = Run.CivList[Number]; }
			if (S.TryGetStringField(TEXT("Id"), Text)) { C.Id = FName(*Text); }
			if (S.TryGetArrayField(TEXT("Ids"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.Ids.Add(FName(*V->AsString())); } }
			if (S.TryGetNumberField(TEXT("Slot"), Number)) { C.Slot = Number; }
			double Amount = 0.0;
			if (S.TryGetNumberField(TEXT("Amount"), Amount)) { C.Amount = static_cast<float>(Amount); }
			S.TryGetBoolField(TEXT("Flag"), C.bFlag);
			if (S.TryGetNumberField(TEXT("Review"), Number)) { C.Review = static_cast<uint8>(FMath::Clamp(Number, 0, 2)); }   // 1 施压、2 强行签发（封还以后）
			auto FindItem = [&Run](const FString& Name) { const FItemHandle* H = Run.Items.Find(Name); if (!H) { H = Run.Maps.Find(Name); } return H ? *H : FItemHandle(); };
			if (S.TryGetStringField(TEXT("Item"), Text)) { C.Item = FindItem(Text); }
			for (int32 Side = 0; Side < 2; ++Side)   // 交易清单（只支持不用句柄的项：金币、每回合金币、资源、图纸、承诺、开放边界）
			{
				if (!S.TryGetArrayField(Side == 0 ? TEXT("Gives") : TEXT("Wants"), List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const FJsonObject& O = *V->AsObject();
					FDealItem D;
					EDealItemKind Kind = EDealItemKind::Num;
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindId, Kind)) { Run.Fail(Index, TEXT("bad Kind in Cmd deal item")); return true; }
					D.Kind = static_cast<uint8>(Kind);
					double DealAmount = 0.0;
					O.TryGetNumberField(TEXT("Amount"), DealAmount);
					D.Amount = static_cast<float>(DealAmount);
					FString IdText;
					if (O.TryGetStringField(TEXT("Id"), IdText)) { D.Id = FName(*IdText); }
					(Side == 0 ? C.Gives : C.Wants).Add(MoveTemp(D));
				}
			}
			if (S.TryGetArrayField(TEXT("Items"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.Items.Add(FindItem(V->AsString())); } }

			const FString Json = XWCommand::ToJson(Run.World, C);
			FXWCommand Parsed;
			FString Error;
			if (!XWCommand::FromJson(Run.World, Json, Parsed, Error)) { Run.Fail(Index, TEXT("command JSON does not parse back: ") + Error + TEXT(" | ") + Json); return true; }
			if (XWCommand::ToJson(Run.World, Parsed) != Json) { Run.Fail(Index, TEXT("command JSON round-trip mismatch: ") + Json); return true; }

			bool bDryRun = false;
			S.TryGetBoolField(TEXT("DryRun"), bDryRun);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult Got = bDryRun ? XWCommand::Check(Run.World, Parsed) : XWCommand::Issue(Run.World, Parsed);
			bool bExpectFail = false;
			if (S.TryGetBoolField(TEXT("ExpectFail"), bExpectFail) && bExpectFail)   // 只要求失败，不限定原因（原因受随机四维等影响时用）
			{
				if (Got.bOk) { Run.Fail(Index, FString::Printf(TEXT("command '%s': expected failure, got success"), GetCommandVerbName(C.Verb))); }
				return true;
			}
			if (Got.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("command '%s': expected %s, got %s (%s)"), GetCommandVerbName(C.Verb), *Want, *Got.Code, *Got.Text)); }
		}
		else { return false; }
		return true;
	}

	/** 人与城的观察；认领了返回 true */
	static bool RunObservePersonCityChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Obs"))
		{
			// 普通人的局面：Who = 观察的人；
			//   Person + Seen（看不看得见这个人）/ Rank（序列给没给）/ Divinity（神性给没给）；
			//   Tile + Known（"正看着" / "记忆中" / "没有"）+ Remembered（记忆中的人数）
			const FPersonObservation Obs = XWObserve::ObservePerson(Run.World, Run.Get(Who));
			FString Text;
			if (S.TryGetStringField(TEXT("Person"), Text))
			{
				const FPersonHandle Target = Run.Get(Text);
				const FObservedPerson* Seen = Obs.People.FindByPredicate([Target](const FObservedPerson& P) { return P.Handle == Target; });
				bool bWant = true;
				if (S.TryGetBoolField(TEXT("Seen"), bWant) && (Seen != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %sto see %s"), *Who, bWant ? TEXT("") : TEXT("not "), *Text)); return true; }
				if (S.TryGetBoolField(TEXT("Rank"), bWant) && (!Seen || Seen->bRankKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s rank expected %sto be given"), *Text, bWant ? TEXT("") : TEXT("not "))); }
				if (S.TryGetBoolField(TEXT("Divinity"), bWant) && (!Seen || Seen->bDivinityKnown != bWant)) { Run.Fail(Index, FString::Printf(TEXT("%s divinity expected %sto be given"), *Text, bWant ? TEXT("") : TEXT("not "))); }
			}
			if (S.HasField(TEXT("Tile")))
			{
				const int32 T = TileAt(Run, S, TEXT("Tile"));
				const FObservedTile* Tile = Obs.Tiles.FindByPredicate([T](const FObservedTile& X) { return X.Tile == T; });
				const FString Got = !Tile ? FString(TEXT("None")) : Tile->bVisible ? FString(TEXT("Visible")) : FString(TEXT("Remembered"));
				if (S.TryGetStringField(TEXT("Known"), Text) && Text != Got) { Run.Fail(Index, FString::Printf(TEXT("tile expected '%s', got '%s'"), *Text, *Got)); }
				int32 Count = 0;
				if (S.TryGetNumberField(TEXT("Remembered"), Count) && (!Tile || Tile->RememberedCount != Count)) { Run.Fail(Index, FString::Printf(TEXT("remembered people expected %d, got %d"), Count, Tile ? Tile->RememberedCount : -1)); }
			}
			CheckObservedActions(Run, Index, S, Who, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, Who, Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("observation does not convert to JSON")); }
		}
		else if (Check == TEXT("ObsCity"))
		{
			// 城主的局面：City = 哪座城；Issuer = 想要的下令人（城主，空缺时王）；Person + Seen = 6 格内看不看得见这个人（威胁）；
			//   DistrictSite = 区域中文名或 Id + Has = 部件里有没有这种区域；Craft = 打造部件给没给；Action / Unavailable 同 Obs
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			if (!City) { Run.Fail(Index, TEXT("no such city: ") + CityName); return true; }
			const FCityObservation Obs = XWObserve::ObserveCity(Run.World, *City);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, FString::Printf(TEXT("'%s' issuer expected %s"), *CityName, *Text)); }
			if (S.TryGetStringField(TEXT("Person"), Text))
			{
				const FPersonHandle Target = Run.Get(Text);
				const bool bGot = Obs.People.ContainsByPredicate([Target](const FObservedPerson& P) { return P.Handle == Target; });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Seen"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' expected %sto see %s"), *CityName, bWant ? TEXT("") : TEXT("not "), *Text)); }
			}
			if (S.TryGetStringField(TEXT("DistrictSite"), Text))   // 新楼的部件（写那条线第一级的楼 Id）
			{
				const bool bGot = Obs.DistrictSites.ContainsByPredicate([&Text](const FPlacementParts& P)
				{
					return P.Building == FName(*Text);
				});
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' district widget: expected %s '%s'"), *CityName, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
			}
			bool bSpecialistsWork = false;   // 当专家的人里有没有人还在耕地
			if (S.TryGetBoolField(TEXT("SpecialistsWork"), bSpecialistsWork))
			{
				const bool bGot = Obs.Citizens.ContainsByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet() && C.WorkTile != INDEX_NONE; });
				if (bGot != bSpecialistsWork) { Run.Fail(Index, FString::Printf(TEXT("'%s' specialists: expected %s people on farmland"), *CityName, bSpecialistsWork ? TEXT("to have") : TEXT("not to have"))); }
			}
			int32 SpecialistCount = 0;   // 本城专家几个
			if (S.TryGetNumberField(TEXT("Specialists"), SpecialistCount))
			{
				const int32 Got = Obs.Citizens.FilterByPredicate([](const FObservedCitizen& C) { return C.SpecialistAt.IsSet(); }).Num();
				if (Got != SpecialistCount) { Run.Fail(Index, FString::Printf(TEXT("'%s' specialists expected %d, got %d"), *CityName, SpecialistCount, Got)); }
			}
			bool bCraft = false;
			if (S.TryGetBoolField(TEXT("Craft"), bCraft) && Obs.Craft.bListed != bCraft) { Run.Fail(Index, FString::Printf(TEXT("'%s' craft widget expected %sto be given"), *CityName, bCraft ? TEXT("") : TEXT("not "))); }
			CheckObservedActions(Run, Index, S, CityName, Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, CityName, Obs.Events);
			if (S.TryGetStringField(TEXT("KingOrder"), Text))
			{
				// 王这回合下了什么：KingOrder = 动词中文名；Has（默认 true）
				const bool bGot = Obs.KingOrders.ContainsByPredicate([&Text](const FCommandLogEntry& E) { return Text == GetCommandVerbId(E.Verb); });
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("'%s' king commands: expected %s '%s'"), *CityName, bWant ? TEXT("to have") : TEXT("not to have"), *Text)); }
			}
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("city observation does not convert to JSON")); }
		}
		else { return false; }
		return true;
	}

	/** 文明的观察、日志与指令记录；认领了返回 true */
	static bool RunObserveCivAndLogChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("ObsCiv"))
		{
			// 王的局面：Civ = 文明下标；Issuer = 想要的下令人（王）；Knows = 别国下标 + Has = 认不认识；
			//   Intel（"L1 地理"…）+ Of = 别国下标；Blocked = 外交动词中文名 + Of + Code = 那个国家块里记的下不了；DealWith = 有没有和它的交易部件；Action / Unavailable 同 Obs（ActionTarget 不用）
			const FCivilizationHandle Civ = Run.CivList.IsValidIndex(static_cast<int32>(S.GetNumberField(TEXT("Civ")))) ? Run.CivList[static_cast<int32>(S.GetNumberField(TEXT("Civ")))] : FCivilizationHandle();
			const FCivObservation Obs = XWObserve::ObserveCivilization(Run.World, Civ);
			FString Text;
			if (S.TryGetStringField(TEXT("Issuer"), Text) && Obs.Issuer != Run.Get(Text)) { Run.Fail(Index, TEXT("king observation issuer expected ") + Text); }
			auto Other = [&Run, &S](const TCHAR* Field) { int32 I = INDEX_NONE; S.TryGetNumberField(Field, I); return Run.CivList.IsValidIndex(I) ? Run.CivList[I] : FCivilizationHandle(); };
			const FObservedCiv* Of = nullptr;
			if (S.HasField(TEXT("Of")))
			{
				const FCivilizationHandle H = Other(TEXT("Of"));
				Of = Obs.Others.FindByPredicate([H](const FObservedCiv& C) { return C.Handle == H; });
				if (!Of) { Run.Fail(Index, TEXT("king observation has no civ named by Of")); return true; }
			}
			if (S.HasField(TEXT("Knows")))
			{
				const FCivilizationHandle H = Other(TEXT("Knows"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.Others.ContainsByPredicate([H](const FObservedCiv& C) { return C.Handle == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("king expected %sto know that civ"), bWant ? TEXT("") : TEXT("not "))); }
			}
			if (Of && S.TryGetStringField(TEXT("Intel"), Text) && Text != GetIntelLayerId(Of->Intel)) { Run.Fail(Index, FString::Printf(TEXT("intel level expected %s, got %s"), *Text, GetIntelLayerName(Of->Intel))); }
			if (Of && S.TryGetStringField(TEXT("Blocked"), Text))
			{
				const FObservedUnavailable* U = Of->Blocked.FindByPredicate([&Text](const FObservedUnavailable& X) { return Text == GetCommandVerbId(X.Verb); });
				FString Code;
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if ((U != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("that civ's block expected %sto list '%s' as unavailable"), bWant ? TEXT("") : TEXT("not "), *Text)); }
				else if (U && S.TryGetStringField(TEXT("Code"), Code) && U->Code != Code) { Run.Fail(Index, FString::Printf(TEXT("'%s' unavailable reason: expected %s, got %s (%s)"), *Text, *Code, *U->Code, *U->Text)); }
			}
			if (S.HasField(TEXT("DealWith")))
			{
				const FCivilizationHandle H = Other(TEXT("DealWith"));
				bool bWant = true;
				S.TryGetBoolField(TEXT("Has"), bWant);
				if (Obs.DealParts.ContainsByPredicate([H](const FDealParts& P) { return P.Partner == H; }) != bWant) { Run.Fail(Index, FString::Printf(TEXT("deal widget: expected %s that civ"), bWant ? TEXT("to have") : TEXT("not to have"))); }
			}
			CheckObservedActions(Run, Index, S, TEXT("King"), Obs.Actions, Obs.Unavailable);
			CheckObservedEvents(Run, Index, S, TEXT("King"), Obs.Events);
			const FString Json = XWObserve::ToJson(Run.World, Obs);   // 顺带确认能转出来
			if (Json.IsEmpty()) { Run.Fail(Index, TEXT("civ observation does not convert to JSON")); }
		}
		else if (Check == TEXT("LogHas"))
		{
			// 指令日志里有没有这样一条：Verb、Who（下令的人）、Source、Id（指令里的 Id）、Ok（成没成）；Has（默认 true）
			FString Verb, Source, IdText;
			S.TryGetStringField(TEXT("Verb"), Verb);
			S.TryGetStringField(TEXT("Source"), Source);
			const bool bId = S.TryGetStringField(TEXT("Id"), IdText);
			bool bOkWant = true;
			const bool bOk = S.TryGetBoolField(TEXT("Ok"), bOkWant);
			const FPersonHandle WhoHandle = Who.IsEmpty() ? FPersonHandle() : Run.Get(Who);
			const bool bGot = Run.World.CommandLog.ContainsByPredicate([&](const FCommandLogEntry& E)
			{
				return (Verb.IsEmpty() || Verb == GetCommandVerbId(E.Verb)) && (Source.IsEmpty() || Source == GetCommandSourceId(E.Source))
					&& (!WhoHandle.IsSet() || E.Issuer == WhoHandle) && (!bOk || E.Result.bOk == bOkWant)
					&& (!bId || E.Command.Contains(FString::Printf(TEXT("\"Id\":\"%s\""), *IdText)));
			});
			bool bWant = true;
			S.TryGetBoolField(TEXT("Has"), bWant);
			if (bGot != bWant)
			{
				FString Seen;   // 对不上时列出日志里有哪些（动词:成没成:原因，去重），好查是哪一步拦下的
				TSet<FString> Uniq;
				for (const FCommandLogEntry& E : Run.World.CommandLog)
				{
					const FString K = FString::Printf(TEXT("%s:%s:%s"), GetCommandVerbId(E.Verb), E.Result.bOk ? TEXT("ok") : TEXT("no"), *E.Result.Code);
					if (!Uniq.Contains(K)) { Uniq.Add(K); Seen += K + TEXT(" "); }
				}
				Run.Fail(Index, FString::Printf(TEXT("command log: expected %s '%s' %s | log has: %s"), bWant ? TEXT("to have") : TEXT("not to have"), *Verb, *IdText, *Seen));
			}
		}
		else if (Check == TEXT("CmdLog"))
		{
			// 指令日志：Count（总条数）；或看最后一条：Verb、Code、Who（下令的人）、Source、Role
			const TArray<FCommandLogEntry>& Log = Run.World.CommandLog;
			int32 Count = 0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Log.Num() != Count) { Run.Fail(Index, FString::Printf(TEXT("command log expected %d entries, got %d"), Count, Log.Num())); return true; }
			if (!S.HasField(TEXT("Verb")) && !S.HasField(TEXT("Code")) && !S.HasField(TEXT("Source")) && !S.HasField(TEXT("Role")) && Who.IsEmpty()) { return true; }
			if (Log.Num() == 0) { Run.Fail(Index, TEXT("command log is empty")); return true; }
			const FCommandLogEntry& Last = Log.Last();
			FString Text;
			if (S.TryGetStringField(TEXT("Verb"), Text) && Text != GetCommandVerbId(Last.Verb)) { Run.Fail(Index, FString::Printf(TEXT("last entry expected '%s', got '%s'"), *Text, GetCommandVerbName(Last.Verb))); }
			if (S.TryGetStringField(TEXT("Code"), Text) && Text != Last.Result.Code) { Run.Fail(Index, FString::Printf(TEXT("last entry result expected %s, got %s"), *Text, *Last.Result.Code)); }
			if (S.TryGetStringField(TEXT("Source"), Text) && Text != GetCommandSourceId(Last.Source)) { Run.Fail(Index, FString::Printf(TEXT("last entry source expected '%s', got '%s'"), *Text, GetCommandSourceName(Last.Source))); }
			if (S.TryGetStringField(TEXT("Role"), Text) && Text != GetCommandRoleId(Last.Role)) { Run.Fail(Index, FString::Printf(TEXT("last entry role expected '%s', got '%s'"), *Text, GetCommandRoleName(Last.Role))); }
			if (!Who.IsEmpty() && Run.Get(Who) != Last.Issuer) { Run.Fail(Index, FString::Printf(TEXT("last entry expected to be issued by %s"), *Who)); }
		}
		else { return false; }
		return true;
	}

	/** 指令层的场景动作与检查：和外交一样单独一个函数，不往 RunStep 的 else if 链上挂。处理了返回 true */
	bool RunCommandStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunIssueCommandStep(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunObservePersonCityChecks(Run, Index, S, Do, Check, Who)) { return true; }
		return RunObserveCivAndLogChecks(Run, Index, S, Do, Check, Who);
	}

	/** 外交的场景动作与检查：单独一个函数——放进一条 else if 链太长，MSVC 报「块嵌套太深」。处理了返回 true */
	bool RunDiploStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("FaithDegree"))
		{
			// 对一位神的信仰度：Who、Civ（那个文明的主神）、AtLeast / AtMost
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const float Got = FC ? XWStances::GetFaith(Run.World, Run.Get(Who), FC->PrimaryGod) : 0.0f;
			double Bound = 0.0;
			if (S.TryGetNumberField(TEXT("AtLeast"), Bound) && Got < static_cast<float>(Bound) - 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s faith %.2f, expected at least %.2f"), *Who, Got, Bound)); }
			if (S.TryGetNumberField(TEXT("AtMost"), Bound) && Got > static_cast<float>(Bound) + 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s faith %.2f, expected at most %.2f"), *Who, Got, Bound)); }
			return true;
		}
		if (Check == TEXT("Regime"))
		{
			// 体制：{"Check":"Regime","Civ":0,"Kind":"Polity","Is":"Polity.Elders"（"" = 没有）,"Cooldown":10,"Active":true（加成生效）,
			//   "Org":"Senate","OrgCount":1（这国这种组织几个）,"Monarch":"甲王"（关系网络的职守「君主」）}
			const int32 CivIndex = S.HasField(TEXT("Civ")) ? static_cast<int32>(S.GetNumberField(TEXT("Civ"))) : 0;
			const FCivilizationHandle Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.CivList[CivIndex] : FCivilizationHandle();
			ERegimeKind Kind = ERegimeKind::Polity;
			if (S.HasField(TEXT("Kind")) && !XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetRegimeKindId, Kind)) { Run.Fail(Index, TEXT("unknown regime Kind")); return true; }
			const FRegimeDef* Now = XWRegime::GetCurrent(Run.World, Civ, Kind);
			FString Text;
			if (S.TryGetStringField(TEXT("Is"), Text) && (Now ? Now->Id.ToString() : FString()) != Text) { Run.Fail(Index, FString::Printf(TEXT("regime expected '%s', got '%s'"), *Text, Now ? *Now->Id.ToString() : TEXT(""))); }
			if (S.TryGetStringField(TEXT("Org"), Text))
			{
				int32 Count = 0;
				for (const FNetOrganization& Org : Run.World.Network.Organizations)
				{
					if (Org.Kind == FName(*Text) && XWNetwork::HasLabel(Run.World, FNetNode::OfOrganization(Org.Id), TEXT("OrganOf"), FNetNode::Of(Civ))) { ++Count; }
				}
				int32 Want = 1;
				S.TryGetNumberField(TEXT("OrgCount"), Want);
				if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("organization %s: expected %d, got %d"), *Text, Want, Count)); }
			}
			if (S.TryGetStringField(TEXT("Monarch"), Text) && XWGovernor::GetMonarch(Run.World, Civ) != Run.Get(Text)) { Run.Fail(Index, TEXT("monarch is not ") + Text); }
			return true;
		}
		if (RunDiploActionStep(Run, Index, S, Do, Check, Who)) { return true; }
		return RunDiploCheckStep(Run, Index, S, Do, Check, Who);
	}

	/** 设关系、外交指令、被注视、领土、城与人的修正、摩擦、关系网络；认领了返回 true */
	static bool RunDiploStateActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Diplo"))
		{
			// 直接设两个文明的关系：{"Do":"Diplo","A":0,"B":1,"State":"和平" | "戒备" | "交战","TurnsAgo":8}；TurnsAgo（可选）= 这个关系从几回合前起算（相遇与打仗：开战满 8 回合才能议和）
			const int32 A = static_cast<int32>(S.GetNumberField(TEXT("A"))), B = static_cast<int32>(S.GetNumberField(TEXT("B")));
			EDiplomaticState State = EDiplomaticState::Num;
			if (!Run.CivList.IsValidIndex(A) || !Run.CivList.IsValidIndex(B) || !XWData::FindEnumByName(S.GetStringField(TEXT("State")), &GetDiplomaticStateId, State))
			{
				Run.Fail(Index, TEXT("bad civ index or relation in Diplo")); return true;
			}
			int32 TurnsAgo = 0;
			S.TryGetNumberField(TEXT("TurnsAgo"), TurnsAgo);
			XWDiplomacy::SetState(Run.World, Run.CivList[A], Run.CivList[B], State, Run.World.GetCurrentTurn() - TurnsAgo);
		}
		else if (Do == TEXT("DiploOrder"))
		{
			// 王下外交指令：{"Do":"DiploOrder","By":0,"Target":1,"Order":"宣布戒备" | "解除戒备" | "正式宣战" | "突袭宣战" | "提议议和" | "同意议和" | "拒绝议和","Expect":"Ok"}
			const int32 By = static_cast<int32>(S.GetNumberField(TEXT("By"))), Target = static_cast<int32>(S.GetNumberField(TEXT("Target")));
			EDiploOrder Order = EDiploOrder::Num;
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Order")), &GetDiploOrderId, Order))
			{
				Run.Fail(Index, TEXT("bad civ index or order in DiploOrder")); return true;
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDiploOrderResult Got = XWDiplomacy::Issue(Run.World, Run.CivList[By], Run.CivList[Target], Order);
			if (Want != GetDiploOrderResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("%s: expected %s, got %s"), GetDiploOrderName(Order), *Want, GetDiploOrderResultName(Got))); }
		}
		else if (Do == TEXT("Gazed"))
		{
			// 打上「被注视」（神 → 人 晋升主教用）：{"Do":"Gazed","Who":"甲","Civ":0}（那个文明的主神）
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!FC || !XWNetwork::SetLabel(Run.World, FNetNode::Of(FC->PrimaryGod), TEXT("Gazed"), FNetNode::Of(Run.Get(Who)), true, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Gazed: cannot set on ") + Who); }
		}
		else if (Do == TEXT("Territory"))
		{
			// 组织控制一座城（骨架-领地 5-0）：{"Do":"Territory","Org":"名","City":"城","On":true}；没有这个名字的组织就建一个（种类 Scenario）
			const FString OrgName = S.GetStringField(TEXT("Org"));
			int32 Org = Run.World.Network.Organizations.IndexOfByPredicate([&OrgName](const FNetOrganization& O) { return O.Name == OrgName; });
			if (Org == INDEX_NONE) { Org = XWNetwork::CreateOrganization(Run.World, TEXT("Scenario"), OrgName, FPersonHandle()).AsOrganization(); }
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bOn = true;
			S.TryGetBoolField(TEXT("On"), bOn);
			if (!City || !XWTerritory::SetControl(Run.World, Org, *City, bOn, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Territory: cannot set control")); }
		}
		else if (Do == TEXT("CityModifier"))
		{
			// 直接给城挂几条加成（骨架-领地 5-0）：{"Do":"CityModifier","City":"城","Effects":"Yield.Food +2 | >Territory"}（写法同各表的 Effects 列）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			TArray<FModifierEntry> Entries;
			FString Why;
			if (!City || !XWModifiers::ParseEntries(S.GetStringField(TEXT("Effects")), Entries, Why)) { Run.Fail(Index, TEXT("CityModifier: ") + Why); return true; }
			ScenarioModifiers().Emplace(*City, MoveTemp(Entries));
		}
		else if (Check == TEXT("Modifier"))
		{
			// 一座城某项加成合起来的点数（骨架-领地 5-0）：{"Check":"Modifier","City":"城","Effect":"Yield.Food","Flat":2}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("Modifier: no such city")); return true; }
			const float Got = XWModifiers::Get(Run.World, FModifierTarget::OfCity(*City), FName(*S.GetStringField(TEXT("Effect")))).Flat;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Flat")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s flat expected %.2f, got %.2f"), *S.GetStringField(TEXT("City")), *S.GetStringField(TEXT("Effect")), Want, Got)); }
		}
		else if (Do == TEXT("Friction"))
		{
			// 直接设信仰摩擦：{"Do":"Friction","From":0,"Toward":1,"Value":19.9}
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), Toward = static_cast<int32>(S.GetNumberField(TEXT("Toward")));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Friction")); return true; }
			Run.World.DebugFriction.Add({ Run.CivList[From], Run.CivList[Toward] }, static_cast<float>(S.GetNumberField(TEXT("Value"))));   // 摩擦是现算的，场景直接定的走这里
		}
		else if (Do == TEXT("Net"))
		{
			// 写一条人对人的关系（场景用）：{"Do":"Net","Who":"甲A","Kind":"Hatred","Target":"乙仇","Value":80}；
			// 数值种类设成 Value（0~100），身份种类 Value > 0 设上、否则撤掉；事由 Scenario；"By":"某人" 记谁造成的（神性与理性：神看他造成的变化）
			const FPersonHandle From = Run.Get(Who), To = Run.Get(S.GetStringField(TEXT("Target")));
			const FNetNode ByNode = S.HasField(TEXT("By")) ? FNetNode::Of(Run.Get(S.GetStringField(TEXT("By")))) : FNetNode();
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const float Value = static_cast<float>(S.GetNumberField(TEXT("Value")));
			const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
			FString Why;
			const bool bOk = !Def ? false : Def->bLabel
				? XWNetwork::SetLabel(Run.World, FNetNode::Of(From), Kind, FNetNode::Of(To), Value > 0.0f, TEXT("Scenario"), ByNode, &Why)
				: XWNetwork::SetValue(Run.World, FNetNode::Of(From), Kind, FNetNode::Of(To), Value, TEXT("Scenario"), ByNode, &Why);
			if (!bOk) { Run.Fail(Index, FString::Printf(TEXT("Net %s: %s"), *Kind.ToString(), Def ? *Why : TEXT("unknown kind"))); }
		}
		else { return false; }
		return true;
	}

	/** 时代、父母、剧情好感、情报授予；认领了返回 true */
	static bool RunDiploEventActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Era"))
		{
			// 世界进入时代（时代全世界共用）：{"Do":"Era","Era":"Classical"}（英文 Id）
			EEra Era = EEra::Ancient;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Era")), &GetEraId, Era)) { Run.Fail(Index, TEXT("unknown era")); return true; }
			XWEra::Enter(Run.World, Era, FPersonHandle());
		}
		else if (Do == TEXT("Parent"))
		{
			// 记父母：{"Do":"Parent","Who":"孩子","Target":"父或母","Mother":false}；事由 Scenario
			bool bMother = false;
			S.TryGetBoolField(TEXT("Mother"), bMother);
			if (!XWKin::SetParent(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Target"))), !bMother, TEXT("Scenario"))) { Run.Fail(Index, TEXT("Parent: cannot set ") + Who); }
		}
		else if (Do == TEXT("StoryOpinion"))
		{
			// 剧情的后果「改关系值」（信仰摩擦封顶 100 后，用它把关系压到敌视）：{"Do":"StoryOpinion","From":1,"Toward":0,"Value":-30}
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), Toward = static_cast<int32>(S.GetNumberField(TEXT("Toward")));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in StoryOpinion")); return true; }
			XWDiplomacy::AddStoryOpinion(Run.World, Run.CivList[From], Run.CivList[Toward], static_cast<float>(S.GetNumberField(TEXT("Value"))));
		}
		else if (Do == TEXT("IntelGrant"))
		{
			// 直接给情报层的额外授予：{"Do":"IntelGrant","Viewer":0,"Target":1,"Layer":"L4 心智"}
			const int32 Viewer = static_cast<int32>(S.GetNumberField(TEXT("Viewer"))), Target = static_cast<int32>(S.GetNumberField(TEXT("Target")));
			EIntelLayer Layer = EIntelLayer::Num;
			FCivilizationKnowledge* Knowledge = Run.CivList.IsValidIndex(Viewer) ? Run.World.GetKnowledgeSystemMutable().Find(Run.CivList[Viewer]) : nullptr;
			if (!Knowledge || !Run.CivList.IsValidIndex(Target) || !XWData::FindEnumByName(S.GetStringField(TEXT("Layer")), &GetIntelLayerId, Layer))
			{
				Run.Fail(Index, TEXT("bad civ index or level in IntelGrant")); return true;
			}
			Knowledge->SetIntelGrant(Run.CivList[Target], Layer);
		}
		else { return false; }
		return true;
	}

	/** 提交易、答复交易；认领了返回 true */
	static bool RunDiploDealActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Deal"))
		{
			// 提交易 / 索要：{"Do":"Deal","By":0,"Target":1,"Demand":false,"Gives":[…],"Wants":[…],"Expect":"Ok"}
			//   一项：{"Kind":"金币" | "每回合金币","Amount":20} · {"Kind":"资源","Id":"Iron","Amount":2} · {"Kind":"物品","Item":"场景物品名或图名"}
			//         · {"Kind":"图纸","Id":"Skill.200097"} · {"Kind":"城市","City":"甲二城","Stay":["人"]} · {"Kind":"承诺不传教"}
			const int32 By = static_cast<int32>(S.GetNumberField(TEXT("By"))), Target = static_cast<int32>(S.GetNumberField(TEXT("Target")));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("bad civ index in Deal")); return true; }
			TArray<FDealItem> Sides[2];
			const TCHAR* Fields[2] = { TEXT("Gives"), TEXT("Wants") };
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (!S.TryGetArrayField(Fields[Side], List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const FJsonObject& O = *V->AsObject();
					FDealItem D;
					EDealItemKind Kind = EDealItemKind::Num;
					if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindId, Kind)) { Run.Fail(Index, TEXT("bad Kind in Deal")); return true; }
					D.Kind = static_cast<uint8>(Kind);
					double Amount = 0.0;
					O.TryGetNumberField(TEXT("Amount"), Amount);
					D.Amount = static_cast<float>(Amount);
					FString Text;
					if (O.TryGetStringField(TEXT("Id"), Text)) { D.Id = FName(*Text); }
					if (O.TryGetStringField(TEXT("Item"), Text))
					{
						const FItemHandle* H = Run.Items.Find(Text);
						if (!H) { H = Run.Maps.Find(Text); }
						if (!H) { Run.Fail(Index, TEXT("bad item name in Deal: ") + Text); return true; }
						D.Item = *H;
					}
					if (O.TryGetStringField(TEXT("City"), Text))
					{
						const FCityHandle* C = Run.Cities.Find(Text);
						if (!C) { Run.Fail(Index, TEXT("bad city name in Deal: ") + Text); return true; }
						D.City = *C;
					}
					const TArray<TSharedPtr<FJsonValue>>* Stay = nullptr;
					if (O.TryGetArrayField(TEXT("Stay"), Stay)) { for (const TSharedPtr<FJsonValue>& P : *Stay) { D.Stay.Add(Run.Get(P->AsString())); } }
					Sides[Side].Add(MoveTemp(D));
				}
			}
			bool bDemand = false;
			S.TryGetBoolField(TEXT("Demand"), bDemand);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDealResult Got = XWDiplomacy::ProposeDeal(Run.World, Run.CivList[By], Run.CivList[Target], Sides[0], Sides[1], bDemand);
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("propose deal: expected %s, got %s"), *Want, GetDealResultName(Got))); }
		}
		else if (Do == TEXT("DealAnswer"))
		{
			// 答复交易：{"Do":"DealAnswer","By":1,"Proposer":0,"Accept":true,"Expect":"Ok"}
			const int32 By = static_cast<int32>(S.GetNumberField(TEXT("By"))), Proposer = static_cast<int32>(S.GetNumberField(TEXT("Proposer")));
			if (!Run.CivList.IsValidIndex(By) || !Run.CivList.IsValidIndex(Proposer)) { Run.Fail(Index, TEXT("bad civ index in DealAnswer")); return true; }
			bool bAccept = true;
			S.TryGetBoolField(TEXT("Accept"), bAccept);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const EDealResult Got = XWDiplomacy::AnswerDeal(Run.World, Run.CivList[By], Run.CivList[Proposer], bAccept);
			if (Want != GetDealResultName(Got)) { Run.Fail(Index, FString::Printf(TEXT("answer deal: expected %s, got %s"), *Want, GetDealResultName(Got))); }
		}
		else { return false; }
		return true;
	}

	/** 给物品、给术式、设资源存量、加商路；认领了返回 true */
	static bool RunDiploGiftActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("GiveItem"))
		{
			// 往首都库放一件装备 / 特质：{"Do":"GiveItem","Civ":0,"Category":"装备" | "特质","Def":"Bow"（不写取这一类第一个）,"Id":"甲剑"}，可选 "Bonus":{"敏捷":2}；"Holder":"甲民" = 放在他身上（交易第二轮）
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FString Category = S.GetStringField(TEXT("Category"));
			const FName CategoryId = Category == TEXT("Equipment") ? XWItems::GetEquipmentCategory() : Category == TEXT("Trait") ? XWItems::GetTraitCategory() : NAME_None;
			FString DefText;
			FName Def = S.TryGetStringField(TEXT("Def"), DefText) ? FName(*DefText) : NAME_None;
			if (Def.IsNone() && !CategoryId.IsNone())
			{
				TArray<FName> Defs;
				XWItems::GetDefsByCategory(CategoryId, Defs);
				if (Defs.Num() > 0) { Def = Defs[0]; }
			}
			FString HolderText;
			const FItemLocation Where = S.TryGetStringField(TEXT("Holder"), HolderText) ? FItemLocation::HeldBy(Run.Get(HolderText)) : FItemLocation::InCity(Capital);
			const FItemHandle H = Capital.IsSet() && !Def.IsNone() ? XWItems::Create(Run.World, Def, Where) : FItemHandle();
			if (!H.IsSet()) { Run.Fail(Index, TEXT("bad civ or kind in GiveItem")); return true; }
			const TSharedPtr<FJsonObject>* Bonus = nullptr;   // 装备加值直接写：{"Bonus":{"敏捷":2}}
			if (S.TryGetObjectField(TEXT("Bonus"), Bonus))
			{
				FItemInstance* It = Run.World.Items.Find(H);
				for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
				{
					double Value = 0.0;
					if (It && (*Bonus)->TryGetNumberField(GetAttributeId(static_cast<EAttribute>(A)), Value)) { It->EquipmentBonus[A] = static_cast<float>(Value); }
				}
			}
			Run.Items.Add(S.GetStringField(TEXT("Id")), H);
		}
		else if (Do == TEXT("GiveBlueprint"))
		{
			// 给文明一条术式：{"Do":"GiveBlueprint","Civ":0,"Skill":"Skill.200097","Copy":true（再在首都库放一份抄本）}；拿到就会
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("bad civ in GiveBlueprint")); return true; }
			FSkillBlueprint B;
			B.Skill = FName(*S.GetStringField(TEXT("Skill")));
			Civ->SkillBlueprints.Add(B);
			bool bCopy = false;
			if (S.TryGetBoolField(TEXT("Copy"), bCopy) && bCopy) { XWSkillResearch::MakeCopy(Run.World, Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]), B.Skill); }
		}
		else if (Do == TEXT("SetStock"))
		{
			// 直接设资源存量：{"Do":"SetStock","Civ":0,"Resource":"Iron","Value":3}
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("bad civ in SetStock")); return true; }
			Civ->ResourceStockpile.Add(FName(*S.GetStringField(TEXT("Resource"))), static_cast<float>(S.GetNumberField(TEXT("Value"))));
		}
		else if (Do == TEXT("Route"))
		{
			// 直接加一条商路：{"Do":"Route","Who":"商人","From":"乙城","To":"甲城"}
			const FCityHandle* From = Run.Cities.Find(S.GetStringField(TEXT("From")));
			const FCityHandle* To = Run.Cities.Find(S.GetStringField(TEXT("To")));
			if (!From || !To) { Run.Fail(Index, TEXT("bad city in Route")); return true; }
			FTradeRoute Route;
			Route.Merchant = Run.Get(Who);
			Route.HomeCity = *From;
			Route.TargetCity = *To;
			Run.World.TradeRoutes.Add(Route);
		}
		else { return false; }
		return true;
	}

	/** 外交的场景动作（RunDiploStep 的一步）：设关系、下令、交易、给东西、商路；认领了返回 true */
	bool RunDiploActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunDiploStateActions(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunDiploEventActions(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunDiploDealActions(Run, Index, S, Do, Check, Who)) { return true; }
		return RunDiploGiftActions(Run, Index, S, Do, Check, Who);
	}

	/** 两国关系、控制区、编年史、厌战、照料、文明的楼；认领了返回 true */
	static bool RunRelationChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Diplo"))
		{
			// 两个文明的关系：A、B、State
			const int32 A = static_cast<int32>(S.GetNumberField(TEXT("A"))), B = static_cast<int32>(S.GetNumberField(TEXT("B")));
			const FString Want = S.GetStringField(TEXT("State"));
			const FString Got = (Run.CivList.IsValidIndex(A) && Run.CivList.IsValidIndex(B)) ? GetDiplomaticStateId(XWRelations::GetState(Run.World, Run.CivList[A], Run.CivList[B])) : TEXT("?");
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("relation expected '%s', got '%s'"), *Want, *Got)); }
		}
		else if (Check == TEXT("ZOC"))
		{
			// 这一格在不在 Who 的敌方控制区里：Who、Tile、Is
			const FPerson* P = Run.Person(Who);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = P && XWMoveOrders::IsInHostileZoneOfControl(Run.World, TileAt(Run, S, TEXT("Tile")), *P);   // 含哨堡
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("zone of control expected %s, got %s"), bWant ? TEXT("blocks") : TEXT("does not block"), bGot ? TEXT("blocks") : TEXT("does not block"))); }
		}
		else if (Check == TEXT("Chronicle"))
		{
			// 编年史某一类有几条：Kind（名字，如「宣战」）、Count
			EChronicleKind Kind = EChronicleKind::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetChronicleKindId, Kind)) { Run.Fail(Index, TEXT("bad category in Chronicle")); return true; }
			const int32 Got = Run.World.GetChronicle().CountOf(Kind);
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("chronicle '%s' expected %d entries, got %d"), GetChronicleKindName(Kind), Want, Got)); }
		}
		else if (Check == TEXT("Weariness"))
		{
			// 文明的厌战（= 本国的人悲痛 + 绝望的平均）：Civ、Above / Below
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			if (!Civ) { Run.Fail(Index, TEXT("Weariness civ does not exist")); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float Weariness = XWDiplomacy::GetWarWeariness(Run.World, Run.CivList[C]);
			if (!(Weariness < Below && Weariness > Above)) { Run.Fail(Index, FString::Printf(TEXT("war weariness %.2f not in (%s, %s)"), Weariness, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("CityCare"))
		{
			// 本国对一座城的照料某一项（每年的认同）：City、Source（Buildings / Governance）、Above / Below
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("bad city in CityCare")); return true; }
			const FCityCare Care = XWLoyalty::GetCityCare(*City, Run.World);
			const FString Source = S.GetStringField(TEXT("Source"));
			const float* Got = Source == TEXT("Buildings") ? &Care.Buildings : Source == TEXT("Governance") ? &Care.Governance : nullptr;
			if (!Got) { Run.Fail(Index, FString::Printf(TEXT("bad source %s in CityCare"), *Source)); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(*Got < Below && *Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("care %s %.2f not in (%s, %s)"), *Source, *Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else if (Check == TEXT("CivBuilding"))
		{
			// 一个文明所有城里某种楼有几栋（建城送楼；按「同一种」算，神的特色替换的也算被替换的那种）：{"Check":"CivBuilding","Civ":0,"Building":"Monument","Count":1}
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FName Building(*S.GetStringField(TEXT("Building")));
			int32 Count = 0;
			TArray<FCityHandle> Cs;
			if (Run.CivList.IsValidIndex(CivIndex)) { Run.World.GetCities().GetCitiesOf(Run.CivList[CivIndex], Cs); }
			for (FCityHandle C : Cs)
			{
				TArray<FDistrictHandle> Ds;
				Run.World.GetDistricts().GetDistrictsOf(C, Ds);
				for (FDistrictHandle DH : Ds) { if (const FDistrict* D = Run.World.GetDistricts().Find(DH); D && D->HasBuilding(Building)) { ++Count; } }
			}
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("civ %d has %d %s, expected %d"), CivIndex, Count, *Building.ToString(), Want)); }
		}
		else { return false; }
		return true;
	}

	/** 关系网络里一条值；认领了返回 true */
	static bool RunNetValueChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Net"))
		{
			// 关系网络里一条值（教义）：{"Check":"Net","From":"甲","Kind":"Hatred","To":"乙","AtLeast":20,"AtMost":20}；
			// 节点写人 Id、"Self"（心境）、"Civ:0"（第几个文明）或 "God:0"（那个文明的主神）；写了 "RatioOf":{"From":..,"To":..} 就比这一条是那一条的几倍（Ratio）
			auto Node = [&Run](const FString& Text)
			{
				if (Text == TEXT("Self")) { return FNetNode::MakeSelf(); }
				if (Text.StartsWith(TEXT("Civ:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					return Run.CivList.IsValidIndex(C) ? FNetNode::Of(Run.CivList[C]) : FNetNode();
				}
				if (Text.StartsWith(TEXT("God:")))
				{
					const int32 C = FCString::Atoi(*Text.RightChop(4));
					const FCivilization* FC = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
					return FC ? FNetNode::Of(FC->PrimaryGod) : FNetNode();
				}
				if (Text.StartsWith(TEXT("City:")))   // 城（欠饷、减免的计数）
				{
					const FCityHandle* H = Run.Cities.Find(Text.RightChop(5));
					return H ? FNetNode::Of(*H) : FNetNode();
				}
				return FNetNode::Of(Run.Get(Text));
			};
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			const float Got = XWNetwork::Get(Run.World, Node(S.GetStringField(TEXT("From"))), Kind, Node(S.GetStringField(TEXT("To"))));
			const TSharedPtr<FJsonObject>* Other = nullptr;
			if (S.TryGetObjectField(TEXT("RatioOf"), Other))
			{
				const float Base = XWNetwork::Get(Run.World, Node((*Other)->GetStringField(TEXT("From"))), Kind, Node((*Other)->GetStringField(TEXT("To"))));
				const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
				if (Base <= 0.0f || !FMath::IsNearlyEqual(Got / Base, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("net %s %.3f / %.3f expected x%.3f"), *Kind.ToString(), Got, Base, Want)); }
				return true;
			}
			double AtLeast = -TNumericLimits<double>::Max(), AtMost = TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			S.TryGetNumberField(TEXT("AtMost"), AtMost);
			if (Got < AtLeast - 0.001 || Got > AtMost + 0.001) { Run.Fail(Index, FString::Printf(TEXT("net %s %.3f not in [%s, %s]"), *Kind.ToString(), Got, *FString::SanitizeFloat(AtLeast), *FString::SanitizeFloat(AtMost))); }
		}
		else { return false; }
		return true;
	}

	/** 关系值、情报层、边界、领土；认领了返回 true */
	static bool RunOpinionChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Opinion"))
		{
			// 关系值：From、Toward；Source（来源名，如「对我宣战」；不写 = 总数）；Above / Below；可写 Level（友好 / 中立 / 敌视）
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), Toward = static_cast<int32>(S.GetNumberField(TEXT("Toward")));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Opinion")); return true; }
			const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(Run.World, Run.CivList[From], Run.CivList[Toward]);
			FString SourceName;
			float Got = B.Total;
			if (S.TryGetStringField(TEXT("Source"), SourceName) && (SourceName == TEXT("Goodwill") || SourceName == TEXT("Grievance")))
			{
				Got = SourceName == TEXT("Goodwill") ? B.Goodwill : -B.Grievance;   // 恩、怨（怨按扣分算负数）
			}
			else if (!SourceName.IsEmpty())
			{
				EOpinionSource Source = EOpinionSource::Num;
				if (!XWData::FindEnumByName(SourceName, &GetOpinionSourceId, Source)) { Run.Fail(Index, TEXT("bad source name in Opinion")); return true; }
				Got = B.Contributions[static_cast<int32>(Source)];
			}
			else { SourceName = TEXT("Total"); }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("opinion '%s' %.4f not in (%s, %s)"), *SourceName, Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
			FString Level;
			if (S.TryGetStringField(TEXT("Level"), Level) && Level != XWDiplomacy::GetOpinionLevelId(Run.World, B.Total))
			{
				Run.Fail(Index, FString::Printf(TEXT("opinion level expected '%s', got '%s'"), *Level, XWDiplomacy::GetOpinionLevelName(Run.World, B.Total)));
			}
		}
		else if (Check == TEXT("Intel"))
		{
			// 实际情报层：Viewer、Target、Layer（层名，如「L3 内政」）
			const int32 Viewer = static_cast<int32>(S.GetNumberField(TEXT("Viewer"))), Target = static_cast<int32>(S.GetNumberField(TEXT("Target")));
			if (!Run.CivList.IsValidIndex(Viewer) || !Run.CivList.IsValidIndex(Target)) { Run.Fail(Index, TEXT("bad civ index in Intel")); return true; }
			const FString Want = S.GetStringField(TEXT("Layer"));
			const FString Got = GetIntelLayerId(XWDiplomacy::GetIntelLevel(Run.World, Run.CivList[Viewer], Run.CivList[Target]));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("intel level expected '%s', got '%s'"), *Want, *Got)); }
		}
		else if (Check == TEXT("MayEnter"))
		{
			// 边界让不让进：Who、Tile、Is
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = XWDiplomacy::MayEnterTerritory(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s entering that tile: expected %s, got %s"), *Who, bWant ? TEXT("enterable") : TEXT("not enterable"), bGot ? TEXT("enterable") : TEXT("not enterable"))); }
		}
		else if (Check == TEXT("Territory"))
		{
			// 这个人脚下是哪个文明的领土：Who；Civ（-1 = 不归任何文明）或 NotCiv
			const FPerson* P = Run.Person(Who);
			if (!P || !P->IsOnMap()) { Run.Fail(Index, Who + TEXT(" is not on the map")); return true; }
			const FCity* City = Run.World.GetCities().Find(Run.World.GetCities().GetTileOwner(P->TileIndex));
			const int32 Got = City && City->Civilization.IsSet() ? Run.CivList.IndexOfByKey(City->Civilization) : -1;
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Civ"), Want) && Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s should stand on civ %d territory, got %d"), *Who, Want, Got)); }
			if (S.TryGetNumberField(TEXT("NotCiv"), Want) && Got == Want) { Run.Fail(Index, FString::Printf(TEXT("%s should not stand on civ %d territory"), *Who, Want)); }
		}
		else { return false; }
		return true;
	}

	/** 协议、交易提议、物品在哪国、代表团、信仰摩擦；认领了返回 true */
	static bool RunAgreementChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Agreements"))
		{
			// 30 回合协议条数：Giver、Receiver、Count；可写 Kind（每回合金币 / 承诺不传教）
			const int32 Giver = static_cast<int32>(S.GetNumberField(TEXT("Giver"))), Receiver = static_cast<int32>(S.GetNumberField(TEXT("Receiver")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(Giver) ? Run.World.GetEntities().FindCivilization(Run.CivList[Giver]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(Receiver)) { Run.Fail(Index, TEXT("bad civ index in Agreements")); return true; }
			EDealItemKind Kind = EDealItemKind::Num;
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText) && XWData::FindEnumByName(KindText, &GetDealItemKindId, Kind);
			int32 Got = 0;
			TArray<FDealAgreement> Agreements;
			XWDiplomacy::GetAgreements(Run.World, Run.CivList[Giver], Agreements);
			for (const FDealAgreement& Ag : Agreements) { if (Ag.Receiver == Run.CivList[Receiver] && (!bKind || Ag.Kind == static_cast<uint8>(Kind))) { ++Got; } }
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("agreements expected %d, got %d"), Want, Got)); }
		}
		else if (Check == TEXT("Offer"))
		{
			// 挂着的交易提议：From、To、Is
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), To = static_cast<int32>(S.GetNumberField(TEXT("To")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("bad civ index in Offer")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			FDealOffer Offer;
			if (XWDiplomacy::FindDealOffer(Run.World, Run.CivList[From], Run.CivList[To], Offer) != bWant) { Run.Fail(Index, FString::Printf(TEXT("offer expected %s"), bWant ? TEXT("pending") : TEXT("none"))); }
		}
		else if (Check == TEXT("ItemCiv"))
		{
			// 物品在哪个文明的城库里：Item（场景物品名或图名）、Civ（-1 = 不在任何城库）
			FString Name = S.GetStringField(TEXT("Item"));
			const FItemHandle* H = Run.Items.Find(Name);
			if (!H) { H = Run.Maps.Find(Name); }
			const FItemInstance* Item = H ? Run.World.Items.Find(*H) : nullptr;
			const FCity* City = Item && Item->Where.Place == EItemPlace::City ? Run.World.GetCities().Find(Item->Where.City) : nullptr;
			const int32 Got = City ? Run.CivList.IndexOfByKey(City->Civilization) : -1;
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s expected in civ %d's stock, got %d"), *Name, Want, Got)); }
		}
		else if (Check == TEXT("Delegation"))
		{
			// From 有没有向 To 派代表团：From、To、Is
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), To = static_cast<int32>(S.GetNumberField(TEXT("To")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(From) ? Run.World.GetEntities().FindCivilization(Run.CivList[From]) : nullptr;
			if (!Civ || !Run.CivList.IsValidIndex(To)) { Run.Fail(Index, TEXT("bad civ index in Delegation")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (XWDiplomacy::HasDelegation(Run.World, Run.CivList[From], Run.CivList[To]) != bWant) { Run.Fail(Index, FString::Printf(TEXT("delegation expected %s"), bWant ? TEXT("present") : TEXT("absent"))); }
		}
		else if (Check == TEXT("Friction"))
		{
			// 信仰摩擦：From、Toward、Above / Below
			const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From"))), Toward = static_cast<int32>(S.GetNumberField(TEXT("Toward")));
			if (!Run.CivList.IsValidIndex(From) || !Run.CivList.IsValidIndex(Toward)) { Run.Fail(Index, TEXT("bad civ index in Friction")); return true; }
			const float Got = XWDiplomacy::GetFaithFriction(Run.World, Run.CivList[From], Run.CivList[Toward]);
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			if (!(Got < Below && Got > Above)) { Run.Fail(Index, FString::Printf(TEXT("faith friction %.4f not in (%s, %s)"), Got, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else { return false; }
		return true;
	}

	/** 外交的场景检查（RunDiploStep 的一步）：关系、拦截、编年史、观感、情报、协议；认领了返回 true */
	bool RunDiploCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunRelationChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunNetValueChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunOpinionChecks(Run, Index, S, Do, Check, Who)) { return true; }
		return RunAgreementChecks(Run, Index, S, Do, Check, Who);
	}
}
