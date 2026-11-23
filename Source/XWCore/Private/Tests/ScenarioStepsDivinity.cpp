// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：神性、税收、灾害、情爱、战事、盟约。

#include "Tests/ScenarioRunner.h"
#include "Movement/MovementRules.h"
#include "World/Network.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "World/LandmarkTypes.h"
#include "World/Commands.h"
#include "World/Combat.h"
#include "World/Serenity.h"
#include "Entity/GodTypes.h"
#include "World/YieldTypes.h"
#include "Entity/CivilizationTypes.h"
#include "World/DivinityFlow.h"
#include "World/WorldMovement.h"
#include "World/Revenue.h"
#include "World/CityPlans.h"
#include "World/Gaze.h"
#include "World/OuterGods.h"
#include "World/Disasters.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Assassination.h"
#include "World/Bonds.h"
#include "World/Sequence.h"

namespace XWScenario
{
	/** 神的每回合各步、设神性与上限、查神；认领了返回 true */
	static bool RunGodTickSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto GodHandleOf = [&Run, &S]() -> FGodHandle
		{
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			return FC ? FC->PrimaryGod : FGodHandle();
		};
		auto GodOf = [&Run, &GodHandleOf]() -> FGod* { return Run.World.GetGods().Find(GodHandleOf()); };
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - static_cast<float>(V)) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < static_cast<float>(V) - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtMost"), V) && Got > static_cast<float>(V) + 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f above %.3f"), Name, Got, V)); }
		};
		if (Do == TEXT("Condense")) { XWSequence::TickCondense(Run.World); return true; }   // 凝聚一回合
		if (Do == TEXT("GodTick")) { XWDivinityFlow::TickGods(Run.World); return true; }   // 神恢复一回合（神性 0 的标陨落）
		if (Do == TEXT("Gifts")) { XWGaze::TickGifts(Run.World); return true; }            // 神的恩赐（每年那一次）
		if (Do == TEXT("Recover")) { XWCombat::TickRecovery(Run.World); return true; }     // 征兵一回合（城里按比例、野外）
		if (Do == TEXT("ReleaseFall")) { XWDivinityFlow::ReleaseOnFall(GodHandleOf(), Run.World); return true; }   // 神陨落收尾：理性回树、神性消散
		if (Do == TEXT("SetGod"))
		{
			// {"Do":"SetGod","Civ":1,"Divinity":1000}
			FGod* G = GodOf();
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Divinity"), V)) { G->Divinity = static_cast<float>(V); }
			return true;
		}
		if (Do == TEXT("SetCap") || Do == TEXT("SetDivinity"))
		{
			// {"Do":"SetCap","Who":"甲","Value":119.9}；{"Do":"SetDivinity","Who":"甲","Value":60}（当前神性，伤兵池清空）
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			const float V = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (Do == TEXT("SetCap")) { P->DivinityCap = V; } else { P->BoundReason = V; P->WoundedTroops = 0.0f; }
			return true;
		}
		if (Check == TEXT("Cap"))
		{
			// {"Check":"Cap","Who":"甲","Is":52.5}（神性上限）
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			Compare(TEXT("Is"), P->DivinityCap);
			return true;
		}
		if (Check == TEXT("God"))
		{
			// {"Check":"God","Civ":1,"DivinityAtLeast":1000,"Reason":0,"ReasonAtLeast":300,"Fallen":true}
			const FGod* G = GodOf();
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			Compare(TEXT("Divinity"), G->Divinity);
			Compare(TEXT("Reason"), G->Reason);
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Fallen"), bWant) && (G->State == EGodState::Fallen) != bWant) { Run.Fail(Index, FString::Printf(TEXT("fallen expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 外层外的外神：落地、旧日与古神、神落处、神战；认领了返回 true */
	static bool RunOuterGodSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto OuterHandle = [&Run, &S]() -> FGodHandle   // 外层外的外神按表里的 Id 找（第一位）
		{
			FString OuterText;
			S.TryGetStringField(TEXT("Outer"), OuterText);
			const FName Id(*OuterText);
			FGodHandle Found;
			Run.World.GetGods().ForEachGod([&Found, Id](FGodHandle H, const FGod& G) { if (!Found.IsSet() && G.OuterId == Id) { Found = H; } });
			return Found;
		};
		if (Do == TEXT("OuterLand"))   // {"Do":"OuterLand","Outer":"Outer.Ghroth"}：外层外的这位外神现在就落地
		{
			if (XWOuterGods::Land(Run.World, OuterHandle()) == INDEX_NONE) { Run.Fail(Index, TEXT("outer god did not land")); }
			return true;
		}
		if (Check == TEXT("Outer"))   // {"Check":"Outer","Outer":"Outer.Ghroth","Earth":true,"Fallen":false}
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			if (!G) { Run.Fail(Index, TEXT("no such outer god")); return true; }
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Earth"), bWant) && (G->Presence == EGodPresence::Earth) != bWant) { Run.Fail(Index, FString::Printf(TEXT("on earth expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("Fallen"), bWant) && (G->State == EGodState::Fallen) != bWant) { Run.Fail(Index, FString::Printf(TEXT("fallen expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		if (Check == TEXT("OldOnes"))   // {"Check":"OldOnes","Bound":2,"Descended":2}：几位古神缠住了旧日、几位旧日降临在地上
		{
			int32 Bound = 0, Down = 0;
			Run.World.GetGods().ForEachGod([&](FGodHandle, const FGod& G)
			{
				if (G.Binding.IsSet()) { ++Bound; }
				if (G.IsAlive() && !G.bIsPlayerGod && !G.IsBeyondOuter() && G.Presence == EGodPresence::Earth) { ++Down; }
			});
			int32 N = 0;
			if (S.TryGetNumberField(TEXT("Bound"), N) && Bound != N) { Run.Fail(Index, FString::Printf(TEXT("bound expected %d, got %d"), N, Bound)); }
			if (S.TryGetNumberField(TEXT("Descended"), N) && Down != N) { Run.Fail(Index, FString::Printf(TEXT("descended expected %d, got %d"), N, Down)); }
			return true;
		}
		if (Check == TEXT("WonderAtGod"))   // {"Check":"WonderAtGod","Outer":"Outer.Ghroth","Is":"NW.Remains.Ghroth"}：神落的那一格上现在的天然神迹
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			const FLandmarkDef* L = G && G->EarthTile != INDEX_NONE ? XWLandmarks::FindAt(Run.World.GetMap(), G->EarthTile) : nullptr;
			const FString Want = S.GetStringField(TEXT("Is"));
			if (!L || L->Id.ToString() != Want) { Run.Fail(Index, FString::Printf(TEXT("wonder at god tile expected %s, got %s"), *Want, L ? *L->Id.ToString() : TEXT("none"))); }
			return true;
		}
		if (Do == TEXT("GodWarUnit"))   // {"Do":"GodWarUnit","Outer":"Outer.Ghroth","Blood":1000}：把正在打的那位神的星空单位的血改掉（测结算用）
		{
			const FGodHandle G = OuterHandle();
			bool bShub = false;
			S.TryGetBoolField(TEXT("Shub"), bShub);   // {"Do":"GodWarUnit","Shub":true,"Blood":1000}：远征莎布那一场
			const FGodWar* W = Run.World.GodWars.Active.FindByPredicate([G, bShub](const FGodWar& X) { return bShub ? X.bShub : X.God == G; });
			FPerson* U = W ? Run.World.GetEntities().FindPerson(W->Unit) : nullptr;
			if (!U) { Run.Fail(Index, TEXT("no god war unit")); return true; }
			U->DivinityCap = U->BoundReason = static_cast<float>(S.GetNumberField(TEXT("Blood")));
			return true;
		}
		if (Do == TEXT("GodWar"))   // {"Do":"GodWar","Who":"甲王","Outer":"Outer.Ghroth","People":["甲天使"],"Expect":"Ok"}：下神战指令，Tile 指向那位神落的格
		{
			const FGod* G = Run.World.GetGods().Find(OuterHandle());
			FXWCommand C;
			C.Verb = ECommandVerb::GodWar;
			C.Issuer = Run.Get(Who);
			C.Source = ECommandSource::Scenario;
			C.Tile = G ? G->EarthTile : INDEX_NONE;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("People"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { C.People.Add(Run.Get(V->AsString())); } }
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FCommandResult Got = XWCommand::Issue(Run.World, C);
			if (Got.Code != Want) { Run.Fail(Index, FString::Printf(TEXT("god war: expected %s, got %s"), *Want, *Got.Code)); }
			return true;
		}
		return false;
	}

	/** 世界尽头、屏障、外神落地的数目；认领了返回 true */
	static bool RunBarrierSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Endings")) { XWOuterGods::TickEndings(Run.World); return true; }   // 世界尽头判一次
		if (Do == TEXT("LiftBarrierByTime")) { XWOuterGods::LiftBarriers(Run.World, EBarrierLiftReason::Time, false); return true; }   // 不等到第 1000 年，直接按「到时间」撤内层
		if (Do == TEXT("GodsOnEarth"))   // 前 Count 位（注册表序）活着、不是犹格、不是古神的外神落到地上：{"Do":"GodsOnEarth","Count":4}
		{
			int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			TArray<FGodHandle> All;
			Run.World.GetGods().GetAllGods(All);
			for (FGodHandle H : All)
			{
				FGod* G = Run.World.GetGods().Find(H);
				if (Want <= 0 || !G || G->bIsPlayerGod || G->State != EGodState::Outer || G->Presence == EGodPresence::Earth) { continue; }
				G->Presence = EGodPresence::Earth;
				--Want;
			}
			if (Want > 0) { Run.Fail(Index, TEXT("not enough outer gods to put on earth")); }
			return true;
		}
		if (Check == TEXT("Barrier"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Up"), bWant);
			if (XWOuterGods::IsBarrierUp(Run.World) != bWant) { Run.Fail(Index, FString::Printf(TEXT("barrier up expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("OuterOpen"), bWant) && Run.World.YogBarrier.bOuterOpen != bWant) { Run.Fail(Index, FString::Printf(TEXT("outer barrier open expected %d"), bWant ? 1 : 0)); }
			if (S.TryGetBoolField(TEXT("OuterLifted"), bWant) && Run.World.YogBarrier.bOuterLifted != bWant) { Run.Fail(Index, FString::Printf(TEXT("outer barrier lifted expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	bool RunDivinityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunGodTickSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunOuterGodSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunBarrierSteps(Run, Index, S, Do, Check, Who);
	}

	/** 三级持有（城库、上交、俸禄、截留与贪、建城规划）的几步 */
	bool RunRevenueStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		// 持有者："City:城名"、"Civ:0"（国库）、"Account:人"（个人账）、人 Id
		auto HolderOf = [&Run](const FString& Text)
		{
			if (Text.StartsWith(TEXT("City:"))) { const FCityHandle* H = Run.Cities.Find(Text.RightChop(5)); return H ? FHolder::OfCity(*H) : FHolder(); }
			if (Text.StartsWith(TEXT("Civ:"))) { const int32 C = FCString::Atoi(*Text.RightChop(4)); return Run.CivList.IsValidIndex(C) ? FHolder::Treasury(Run.CivList[C]) : FHolder(); }
			if (Text.StartsWith(TEXT("Account:"))) { return FHolder::AccountOf(Run.Get(Text.RightChop(8))); }   // 人的个人账
			return FHolder::OfPerson(Run.Get(Text));
		};
		auto YieldOf = [&S]()
		{
			EYieldType Y = EYieldType::Gold;
			FString Name;
			if (S.TryGetStringField(TEXT("Yield"), Name)) { XWData::FindEnumByName(Name, &GetYieldId, Y); }
			return Y;
		};
		// 数的比较：{"Name": x}（差 0.01 以内）、{"NameAtLeast": x}、{"NameAtMost": x}
		auto Compare = [&Run, &S, Index](const TCHAR* Name, float Got)
		{
			double V = 0.0;
			if (S.TryGetNumberField(Name, V) && FMath::Abs(Got - static_cast<float>(V)) > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), Name, V, Got)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtLeast"), V) && Got < static_cast<float>(V) - 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f below %.3f"), Name, Got, V)); }
			if (S.TryGetNumberField(FString(Name) + TEXT("AtMost"), V) && Got > static_cast<float>(V) + 0.0001f) { Run.Fail(Index, FString::Printf(TEXT("%s %.3f above %.3f"), Name, Got, V)); }
		};
		auto CityAt = [&Run, &S]() { const FCityHandle* H = Run.Cities.Find(S.GetStringField(TEXT("City"))); return H ? *H : FCityHandle(); };
		if (Do == TEXT("Hold") || Check == TEXT("Hold"))
		{
			// {"Do":"Hold","Holder":"City:甲二城","Yield":"Gold","Value":40}；{"Check":"Hold","Holder":"Civ:2","Is":140}
			const FHolder H = HolderOf(S.GetStringField(TEXT("Holder")));
			if (!H.IsSet()) { Run.Fail(Index, TEXT("bad Holder")); return true; }
			if (!Do.IsEmpty()) { XWHoldings::Set(Run.World, H, YieldOf(), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario")); return true; }
			Compare(TEXT("Is"), XWHoldings::Get(Run.World, H, YieldOf()));
			return true;
		}
		if (Do == TEXT("Settle"))
		{
			// 这座城结一次账（发俸、上交、截留、贪），Gold / Divinity = 这回合的产出：{"Do":"Settle","City":"甲二城","Gold":10}
			FYields Earned;
			for (EYieldType Y : { EYieldType::Gold, EYieldType::Divinity }) { double V = 0.0; if (S.TryGetNumberField(GetYieldId(Y), V)) { Earned.Set(Y, static_cast<float>(V)); } }
			XWRevenue::SettleCity(Run.World, CityAt(), Earned);
			return true;
		}
		if (Do == TEXT("RevenueTurn")) { XWRevenue::TickTurn(Run.World); return true; }   // 减免倒数、规则兜底的王拨款
		if (Do == TEXT("RevenueYear")) { XWRevenue::TickYear(Run.World); return true; }   // 年账翻页、发「年账」
		if (Do == TEXT("PlanTick")) { XWCityPlans::TickTurn(Run.World); return true; }   // 规划：拿掉建好的、排空发事件
		if (Check == TEXT("Revenue"))
		{
			// 这座城今年的账与比例：{"Check":"Revenue","City":"甲二城","Rate":0.2,"CutOff":false,"Due":2,"PaidAtMost":1.9,"GraftAtLeast":0.01}
			const FCityHandle City = CityAt();
			Compare(TEXT("Rate"), XWRevenue::GetTaxRate(Run.World, City));
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("CutOff"), bWant) && XWRevenue::IsCutOff(Run.World, City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("cut off expected %d"), bWant ? 1 : 0)); }
			const FCityRevenue* R = XWRevenue::Find(Run.World, City);
			const FCityRevenue Empty;
			const FCityRevenue& X = R ? *R : Empty;
			Compare(TEXT("Due"), X.Due.Get(EYieldType::Gold));
			Compare(TEXT("Paid"), X.Paid.Get(EYieldType::Gold));
			Compare(TEXT("Withheld"), X.Withheld.Get(EYieldType::Gold));
			Compare(TEXT("Graft"), X.Graft.Get(EYieldType::Gold));
			Compare(TEXT("NegativeTurns"), static_cast<float>(X.NegativeTurns));
			return true;
		}
		if (Check == TEXT("Rates"))
		{
			// 他的截留率、贪率、俸禄：{"Check":"Rates","Who":"乙臣","WithholdAtLeast":0.01,"Graft":0,"Salary":0.25}
			const FPersonHandle H = Run.Get(Who);
			Compare(TEXT("Withhold"), XWRevenue::GetWithholdRate(Run.World, H));
			Compare(TEXT("Graft"), XWRevenue::GetGraftRate(Run.World, H));
			Compare(TEXT("Salary"), XWRevenue::GetSalary(Run.World, H));
			Compare(TEXT("Exposed"), XWRevenue::GetExposed(Run.World, H));
			return true;
		}
		if (Check == TEXT("Plan"))
		{
			// 建城规划：{"Check":"Plan","City":"乙二城","CountAtLeast":1,"First":"Monument","Proposed":true}
			const FCityHandle City = CityAt();
			const FCityPlan* P = XWCityPlans::Find(Run.World, City);
			Compare(TEXT("Count"), P ? static_cast<float>(P->Items.Num()) : 0.0f);
			FString First;
			if (S.TryGetStringField(TEXT("First"), First) && (!P || P->Items.Num() == 0 || P->Items[0].Id != FName(*First))) { Run.Fail(Index, TEXT("plan's first item expected ") + First); }
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Proposed"), bWant) && (XWCityPlans::FindProposed(Run.World, City) != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("proposed plan expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 灾害（洪水、旱灾、瘟疫、闭城）的几步 */
	bool RunDisasterStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto CityAt = [&Run, &S]() { FString Name; S.TryGetStringField(TEXT("City"), Name); const FCityHandle* H = Run.Cities.Find(Name); return H ? *H : FCityHandle(); };
		auto KindAt = [&S](EDisasterKind& Out) { return XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetDisasterKindId, Out); };
		if (Do == TEXT("Disaster"))
		{
			// 这座城遭一次：{"Do":"Disaster","City":"甲城","Kind":"Flood","Expect":true,"Major":false}（Expect = 成不成，默认成；Major = 固定了掷值时是不是大的，默认小）
			EDisasterKind Kind = EDisasterKind::Num;
			if (!KindAt(Kind)) { Run.Fail(Index, TEXT("unknown disaster kind")); return true; }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			bool bMajor = false;
			S.TryGetBoolField(TEXT("Major"), bMajor);
			Run.World.DebugDisasterMajor = bMajor ? 1 : 0;
			if (XWDisasters::Strike(Run.World, CityAt(), Kind) != bWant) { Run.Fail(Index, FString::Printf(TEXT("disaster %s expected %s"), GetDisasterKindId(Kind), bWant ? TEXT("to strike") : TEXT("not to strike"))); }
			return true;
		}
		if (Do == TEXT("DisasterRoll"))
		{
			// 灾害的每一掷固定成这个值（< 0 恢复随机）：{"Do":"DisasterRoll","Value":0}
			Run.World.DebugDisasterRoll = static_cast<float>(S.GetNumberField(TEXT("Value")));
			return true;
		}
		if (Do == TEXT("River"))
		{
			// 一格六条边的河全设上 / 全拿掉（场景的地图是生成的，铺平时河还在）：{"Do":"River","Tile":[列,行],"Has":false}
			bool bHas = false;
			S.TryGetBoolField(TEXT("Has"), bHas);
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			for (int32 D = 0; D < static_cast<int32>(EHexDirection::Num); ++D) { Run.World.GetMapMutable().SetRiverOnEdge(T, static_cast<EHexDirection>(D), bHas); }
			return true;
		}
		if (Do == TEXT("Road"))
		{
			// 一格铺上 / 拿掉路：{"Do":"Road","Tile":[列,行],"Has":true}
			bool bHas = true;
			S.TryGetBoolField(TEXT("Has"), bHas);
			Run.World.GetMapMutable().SetRoad(TileAt(Run, S, TEXT("Tile")), bHas);
			return true;
		}
		if (Check == TEXT("StepCost"))
		{
			// 这个人从一格走到相邻一格的消耗（路随时代升级、桥）：{"Check":"StepCost","Who":"甲兵","From":[列,行],"To":[列,行],"Is":3}
			const FString WhoName = S.GetStringField(TEXT("Who"));
			const int32 From = TileAt(Run, S, TEXT("From")), To = TileAt(Run, S, TEXT("To"));
			int32 Dir = INDEX_NONE;
			for (int32 D = 0; D < static_cast<int32>(EHexDirection::Num); ++D) { if (Run.World.GetGrid().GetNeighbor(From, static_cast<EHexDirection>(D)) == To) { Dir = D; break; } }
			if (Dir == INDEX_NONE || !Run.Person(WhoName)) { Run.Fail(Index, TEXT("StepCost: tiles not adjacent or unknown person")); return true; }
			const float Got = XWMovement::GetMapStepCost(Run.World.GetMap(), From, To, static_cast<EHexDirection>(Dir), XWMovement::GetMovementParamsFor(Run.World, Run.Get(WhoName)));
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Is")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("step cost expected %.2f, got %.2f"), Want, Got)); }
			return true;
		}
		if (Do == TEXT("DisasterTurn")) { XWDisasters::TickTurn(Run.World); return true; }   // 只跑灾害这一步（到期、判新的）
		if (Check == TEXT("Disaster"))
		{
			// {"Check":"Disaster","City":"甲城","Drought":true,"Fertile":3,"Food":10,"Eligible":["Flood"],"NotEligible":["Drought"]}
			const FCityHandle City = CityAt();
			int32 Want = 0;
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Drought"), bWant) && XWDisasters::IsDrought(Run.World, City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("drought expected %d"), bWant ? 1 : 0)); }
			const FCityDisaster* D = XWDisasters::Find(Run.World, City);
			const int32 Fertile = D && D->FertileUntil > Run.World.GetCurrentTurn() ? D->FertileTiles.Num() : 0;
			if (S.TryGetNumberField(TEXT("Fertile"), Want) && Fertile != Want) { Run.Fail(Index, FString::Printf(TEXT("fertile tiles expected %d, got %d"), Want, Fertile)); }
			double Food = 0.0;
			const FCity* C = Run.World.GetCities().Find(City);
			if (S.TryGetNumberField(TEXT("Food"), Food) && (!C || FMath::Abs(C->FoodStockpile - static_cast<float>(Food)) > 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("food stockpile expected %.2f, got %.2f"), Food, C ? C->FoodStockpile : -1.0f)); }
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (!S.TryGetArrayField(Side == 0 ? TEXT("Eligible") : TEXT("NotEligible"), List)) { continue; }
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					EDisasterKind Kind = EDisasterKind::Num;
					if (!XWData::FindEnumByName(V->AsString(), &GetDisasterKindId, Kind)) { Run.Fail(Index, TEXT("unknown disaster kind")); continue; }
					if (XWDisasters::IsEligible(Run.World, City, Kind) != (Side == 0)) { Run.Fail(Index, FString::Printf(TEXT("%s eligible expected %d"), GetDisasterKindId(Kind), Side == 0 ? 1 : 0)); }
				}
			}
			return true;
		}
		return false;
	}

	/** 朝堂（王的精力、敕令、奏章、国策、听令、派系、职位）的几步 */
	/** 情爱与羁绊的几步 */
	bool RunRomanceStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Other = [&Run, &S]() { FString T; S.TryGetStringField(TEXT("Target"), T); return Run.Get(T); };
		if (Do == TEXT("Gender"))   // {"Do":"Gender","Who":"甲","Gender":"Female"}
		{
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			if (P) { P->Gender = S.GetStringField(TEXT("Gender")) == TEXT("Female") ? EGender::Female : EGender::Male; }
			return true;
		}
		if (Do == TEXT("Orientation") || Check == TEXT("Orientation"))   // {"Do":"Orientation","Who":"甲","Is":"Homo"}；Check 比现在的（Undecided 的现算）
		{
			ESexualOrientation O = ESexualOrientation::Num;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Is")), &GetOrientationId, O)) { Run.Fail(Index, TEXT("bad orientation")); return true; }
			if (Do == TEXT("Orientation")) { XWBonds::SetOrientation(Run.World, Run.Get(Who), O, TEXT("Scenario")); }
			else if (XWBonds::GetOrientation(Run.World, Run.Get(Who)) != O) { Run.Fail(Index, FString::Printf(TEXT("%s orientation expected %s, got %s"), *Who, *S.GetStringField(TEXT("Is")), GetOrientationId(XWBonds::GetOrientation(Run.World, Run.Get(Who))))); }
			return true;
		}
		if (Do == TEXT("BondsYear"))   // 年头的人际与情爱（不走淡忘、立场）：相处、爱慕 → 情爱 → 身份线
		{
			XWBonds::TickYearTogether(Run.World);
			XWRomance::TickYear(Run.World);
			XWBonds::TickYearBonds(Run.World);
			return true;
		}
		if (Do == TEXT("FamilyYear")) { XWFamily::TickYear(Run.World); return true; }   // 配对、婚外情、离婚
		if (Do == TEXT("TrimAcquaintances")) { XWNetwork::TrimAcquaintances(Run.World); return true; }   // 熟人圈清多出来的（B6 加的场景）
		if (Do == TEXT("RomanceTurn")) { XWRomance::TickTurn(Run.World); return true; }   // 美人计弄假成真
		if (Do == TEXT("KillBy"))   // {"Do":"KillBy","Who":"死者","Target":"凶手","Cause":"..."}
		{
			FString Cause;
			S.TryGetStringField(TEXT("Cause"), Cause);
			if (!Run.World.KillPerson(Run.Get(Who), Other(), Cause.IsEmpty() ? FName() : FName(*Cause))) { Run.Fail(Index, Who + TEXT(" cannot be killed")); }
			return true;
		}
		if (Do == TEXT("Wed"))   // {"Do":"Wed","Who":"甲","Target":"乙","Arranged":true,"Expect":true}
		{
			bool bArranged = false, bExpect = true;
			S.TryGetBoolField(TEXT("Arranged"), bArranged);
			S.TryGetBoolField(TEXT("Expect"), bExpect);
			if (XWFamily::Wed(Run.World, Run.Get(Who), Other(), bArranged, TEXT("Scenario")) != bExpect) { Run.Fail(Index, TEXT("Wed result unexpected")); }
			return true;
		}
		if (Check == TEXT("CanMarry"))   // {"Check":"CanMarry","Who":"甲","Target":"乙","Is":false,"Why":"Forbidden"}
		{
			FName Why;
			const bool bGot = XWFamily::CanMarry(Run.World, Run.Get(Who), Other(), &Why);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			FString WantWhy;
			if (bGot != bWant || (S.TryGetStringField(TEXT("Why"), WantWhy) && FName(*WantWhy) != Why)) { Run.Fail(Index, FString::Printf(TEXT("can marry expected %d (%s), got %d (%s)"), bWant ? 1 : 0, *WantWhy, bGot ? 1 : 0, *Why.ToString())); }
			return true;
		}
		if (Check == TEXT("Romance"))   // {"Check":"Romance","Who":"甲","Target":"乙","Attracted":true,"Crush":false,"Admirer":false,"Secret":false,"Jealous":false}
		{
			const FPersonHandle A = Run.Get(Who), B = Other();
			auto Flag = [&](const TCHAR* Name, bool bGot)
			{
				bool bWant = false;
				if (S.TryGetBoolField(Name, bWant) && bWant != bGot) { Run.Fail(Index, FString::Printf(TEXT("%s expected %d"), Name, bWant ? 1 : 0)); }
			};
			Flag(TEXT("Attracted"), XWBonds::IsAttracted(Run.World, A, B));
			Flag(TEXT("Crush"), XWRomance::HasCrush(Run.World, A, B));
			Flag(TEXT("Admirer"), XWRomance::IsAdmirer(Run.World, A, B));
			Flag(TEXT("Secret"), XWRomance::HasSecretRomance(Run.World, A));
			Flag(TEXT("Jealous"), B.IsSet() && XWRomance::IsJealousEnough(Run.World, A, B));
			Flag(TEXT("Royal"), XWRomance::IsRoyal(Run.World, A));
			FString Cherished;
			if (S.TryGetStringField(TEXT("Cherished"), Cherished) && XWRomance::GetMostCherished(Run.World, A) != Run.Get(Cherished)) { Run.Fail(Index, Who + TEXT(" most cherished is not ") + Cherished); }
			return true;
		}
		if (Check == TEXT("Adoptive"))   // {"Check":"Adoptive","Who":"孩子","Target":"养父母","Is":true}
		{
			TArray<FPersonHandle> Parents;
			XWKin::GetAdoptiveParents(Run.World, Run.Get(Who), Parents);
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Parents.Contains(Other()) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s adoptive parent expected %d"), *Who, bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 心境、性格、心气、打倒、小队、俘获、刺杀的场景动作；认领了返回 true */
	static bool RunWarfareActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Person = [&Run, &S](const TCHAR* Field) { FString Name; S.TryGetStringField(Field, Name); return Run.Get(Name); };
		auto WantBool = [&S](const TCHAR* Field) { bool b = true; S.TryGetBoolField(Field, b); return b; };
		if (Do == TEXT("Mood"))   // 心境直接写成这个数：{"Do":"Mood","Who":"甲","Kind":"Terror","Value":100}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), FName(*S.GetStringField(TEXT("Kind"))), FNetNode::MakeSelf(), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("Personality"))   // 定十六型：{"Do":"Personality","Who":"甲","Type":"ISTJ"}（崩溃挑哪种看劣势功能）
		{
			if (FPerson* P = Run.Person(Who)) { P->Personality.Type = FName(*S.GetStringField(TEXT("Type"))); }
			return true;
		}
		if (Do == TEXT("MoraleCheck"))   // 心气到底判一次：{"Do":"MoraleCheck","Who":"甲","Battle":true,"Expect":"Flee | Berserk | Freeze | Surrender | Inspired | None"}
		{
			bool bInspired = false;
			const EMoraleBreak Got = XWMorale::CheckBottom(Run.World, Run.Get(Who), WantBool(TEXT("Battle")), &bInspired);
			const FString GotText = bInspired ? FString(TEXT("Inspired")) : FString(GetMoraleBreakId(Got));
			FString Want = TEXT("None");
			S.TryGetStringField(TEXT("Expect"), Want);
			if (GotText != Want) { Run.Fail(Index, FString::Printf(TEXT("%s morale check expected %s, got %s (morale %.1f)"), *Who, *Want, *GotText, XWSerenity::GetPersonMorale(Run.World, Run.Get(Who)))); }
			return true;
		}
		if (Do == TEXT("Down"))   // 打倒（照战斗发「倒下」）：{"Do":"Down","Who":"甲","By":"乙"}
		{
			FPerson* P = Run.Person(Who);
			if (!P) { return true; }
			XWCombat::ApplyDamage(*P, 1.0e6f, Run.World.CombatParams);
			P->DownedTurn = Run.World.GetCurrentTurn();
			FWorldEvent E;
			E.Kind = EWorldEventKind::Downed;
			E.Person = Run.Get(Who);
			E.Other = Person(TEXT("By"));
			XWEvents::Note(Run.World, MoveTemp(E));
			return true;
		}
		if (Do == TEXT("Squad"))   // 开一桩差事当小队：{"Do":"Squad","Leader":"甲","Members":["乙"],"Kind":"Training"}
		{
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Person(TEXT("Leader"));
			const FPerson* L = Run.World.GetEntities().FindPerson(O.Leader);
			O.Issuer = FNetNode::Of(L ? Run.World.GetRulerOf(L->Civilization) : FPersonHandle());
			O.Beneficiary = FHolder::Treasury(L ? L->Civilization : FCivilizationHandle());
			const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Members)) { for (const TSharedPtr<FJsonValue>& V : *Members) { O.Members.Add(Run.Get(V->AsString())); } }
			FString Why;
			if (XWErrands::Start(Run.World, O, &Why) == INDEX_NONE) { Run.Fail(Index, TEXT("Squad failed: ") + Why); }
			return true;
		}
		if (Do == TEXT("MoraleTurn")) { XWMorale::TickTurn(Run.World); return true; }
		if (Do == TEXT("FollowLeaders")) { XWMorale::FollowLeaders(Run.World); return true; }
		if (Do == TEXT("CaptivesTurn")) { XWCaptives::TickTurn(Run.World); return true; }
		if (Do == TEXT("CaptivesYear")) { XWCaptives::TickYear(Run.World); return true; }
		if (Do == TEXT("AssassinTurn")) { XWAssassins::TickTurn(Run.World); return true; }
		if (Do == TEXT("Flee"))   // 被献的人逃：{"Do":"Flee","Who":"甲","Civ":2,"Expect":true}
		{
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const bool bGot = Run.CivList.IsValidIndex(C) && XWCaptives::TryFlee(Run.World, Run.Get(Who), Run.CivList[C]);
			if (bGot != WantBool(TEXT("Expect"))) { Run.Fail(Index, FString::Printf(TEXT("%s flee expected %s"), *Who, bGot ? TEXT("no") : TEXT("yes"))); }
			return true;
		}
		if (Do == TEXT("FactionPlot"))   // 拥立派系的头领去刺杀主角：{"Do":"FactionPlot","Who":"头领","Civ":2,"Strength":2,"Expect":true}
		{
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const bool bGot = Run.CivList.IsValidIndex(C) && XWAssassins::TryFactionPlot(Run.World, Run.Get(Who), Run.CivList[C], static_cast<float>(S.GetNumberField(TEXT("Strength"))));
			if (bGot != WantBool(TEXT("Expect"))) { Run.Fail(Index, FString::Printf(TEXT("faction plot expected %s"), bGot ? TEXT("no") : TEXT("yes"))); }
			return true;
		}
		return false;
	}

	/** 崩溃、伤害倍数、队长、差事、囚、逃犯、相距的检查；认领了返回 true */
	static bool RunWarfareChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		auto Person = [&Run, &S](const TCHAR* Field) { FString Name; S.TryGetStringField(Field, Name); return Run.Get(Name); };
		auto WantBool = [&S](const TCHAR* Field) { bool b = true; S.TryGetBoolField(Field, b); return b; };
		if (Check == TEXT("Break"))   // {"Check":"Break","Who":"甲","Is":"Flee"}
		{
			FString Want = TEXT("None");
			S.TryGetStringField(TEXT("Is"), Want);
			const FString Got = GetMoraleBreakId(XWMorale::GetBreak(Run.World, Run.Get(Who)));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s break expected %s, got %s"), *Who, *Want, *Got)); }
			return true;
		}
		if (Check == TEXT("DamageFactor"))   // 振奋的伤害倍数：{"Check":"DamageFactor","Who":"甲","Value":1.1}
		{
			const float Got = XWMorale::GetDamageFactor(Run.World, Run.Get(Who));
			if (!FMath::IsNearlyEqual(Got, static_cast<float>(S.GetNumberField(TEXT("Value"))), 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s damage factor %.3f"), *Who, Got)); }
			return true;
		}
		if (Check == TEXT("Leader"))   // 他那桩差事的队长：{"Check":"Leader","Who":"队员","Is":"队长"}
		{
			const FErrand* E = XWErrands::FindActiveOf(Run.World, Run.Get(Who));
			if (!E || E->Leader != Person(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(": unexpected squad leader")); }
			return true;
		}
		if (Check == TEXT("SquadErrand"))   // 他在办的差事：{"Check":"SquadErrand","Who":"甲","Kind":"Assassinate","Target":"主角"}
		{
			const FErrand* E = XWErrands::FindActiveOf(Run.World, Run.Get(Who));
			FString Target;
			const bool bTarget = S.TryGetStringField(TEXT("Target"), Target);
			if (!E || E->Kind != FName(*S.GetStringField(TEXT("Kind"))) || (bTarget && E->Target != FNetNode::Of(Run.Get(Target)))) { Run.Fail(Index, Who + TEXT(": unexpected errand")); }
			return true;
		}
		if (Check == TEXT("Captive"))   // 囚：{"Check":"Captive","Who":"甲","In":"门扉"}；{"Check":"Captive","Who":"甲","Is":false}
		{
			FString In;
			const FCityHandle Got = XWCaptives::GetPrison(Run.World, Run.Get(Who));
			if (S.TryGetStringField(TEXT("In"), In)) { const FCityHandle* C = Run.Cities.Find(In); if (!C || Got != *C) { Run.Fail(Index, Who + TEXT(" not held in ") + In); } }
			else if (Got.IsSet() != WantBool(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(" captive: unexpected")); }
			return true;
		}
		if (Check == TEXT("Fugitive"))
		{
			if (XWCaptives::IsFugitive(Run.World, Run.Get(Who)) != WantBool(TEXT("Is"))) { Run.Fail(Index, Who + TEXT(" fugitive: unexpected")); }
			return true;
		}
		if (Check == TEXT("SquadNear"))   // 两人相距不超过：{"Check":"SquadNear","Who":"甲","Of":"乙","Within":1}
		{
			const FPerson* A = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FPerson* B = Run.World.GetEntities().FindPerson(Person(TEXT("Of")));
			const int32 D = A && B && A->IsOnMap() && B->IsOnMap() ? Run.World.GetGrid().GetDistance(A->TileIndex, B->TileIndex) : MAX_int32;
			if (D > static_cast<int32>(S.GetNumberField(TEXT("Within")))) { Run.Fail(Index, FString::Printf(TEXT("%s is %d tiles away"), *Who, D)); }
			return true;
		}
		return false;
	}

	/** 战斗补充（心气、小队、谁指挥、俘获与囚、城破处置、刺杀）的几步 */
	bool RunWarfareStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunWarfareActions(Run, Index, S, Do, Check, Who)) { return true; }
		return RunWarfareChecks(Run, Index, S, Do, Check, Who);
	}

	/** 外交的盟约的几步 */
	bool RunPactStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("PactTurn")) { XWPacts::TickTurn(Run.World); return true; }   // 施压三段、召集到期
		if (Do == TEXT("PactYear")) { XWPacts::TickYear(Run.World); return true; }   // 朝贡、独立、借贷还款、被威胁找盟友
		if (Check != TEXT("Pact")) { return false; }
		// {"Check":"Pact","From":4,"To":3,"Ally":true,"Vassal":true（From 是 To 的藩属）,"Embargo":true,"Market":true,"LoanOwed":140,"Calls":1（From 待答复的召集）,
		//  "WarGoal":"City"（From 对 To 宣的那一场的目标；"None" = 那一场没目标）,"WarScoreAtLeast":25,"WarScoreBelow":30}
		const int32 From = static_cast<int32>(S.GetNumberField(TEXT("From")));
		int32 To = -1;
		S.TryGetNumberField(TEXT("To"), To);
		if (!Run.CivList.IsValidIndex(From) || (To >= 0 && !Run.CivList.IsValidIndex(To))) { Run.Fail(Index, TEXT("bad civ index in Pact")); return true; }
		const FCivilizationHandle A = Run.CivList[From];
		const FCivilizationHandle B = To >= 0 ? Run.CivList[To] : FCivilizationHandle();
		auto Flag = [&](const TCHAR* Name, bool bGot)
		{
			bool bWant = false;
			if (S.TryGetBoolField(Name, bWant) && bWant != bGot) { Run.Fail(Index, FString::Printf(TEXT("pact %s expected %d"), Name, bWant ? 1 : 0)); }
		};
		Flag(TEXT("Ally"), XWPacts::AreAllies(Run.World, A, B));
		Flag(TEXT("Vassal"), B.IsSet() && XWPacts::GetSuzerain(Run.World, A) == B);
		Flag(TEXT("Embargo"), XWNetwork::HasLabel(Run.World, FNetNode::Of(A), TEXT("Embargo"), FNetNode::Of(B)));
		Flag(TEXT("Market"), XWNetwork::GetCount(Run.World, FNetNode::Of(A), FNetNode::Of(B), TEXT("PactMarket")) > Run.World.GetCurrentTurn());
		int32 Want = 0;
		if (S.TryGetNumberField(TEXT("LoanOwed"), Want))
		{
			const int32 Got = XWNetwork::GetCount(Run.World, FNetNode::Of(A), FNetNode::Of(B), TEXT("LoanOwed"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("loan owed expected %d, got %d"), Want, Got)); }
		}
		if (S.TryGetNumberField(TEXT("Calls"), Want))
		{
			int32 Got = 0;
			for (const FAllyCall& C : Run.World.Pacts.Calls) { if (C.Called == A) { ++Got; } }
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("ally calls expected %d, got %d"), Want, Got)); }
		}
		FString Text;
		const FWarRecord* War = XWPacts::FindWar(Run.World, A, B);
		if (S.TryGetStringField(TEXT("WarGoal"), Text))
		{
			const FString Got = War ? GetWarGoalKindId(static_cast<EWarGoalKind>(War->Kind)) : TEXT("NoWar");
			if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("war goal expected %s, got %s"), *Text, *Got)); }
		}
		double Score = 0.0;
		const float GotScore = XWPacts::GetWarScore(Run.World, A, B);
		if (S.TryGetNumberField(TEXT("WarScoreAtLeast"), Score) && GotScore < static_cast<float>(Score) - 0.01f) { Run.Fail(Index, FString::Printf(TEXT("war score %.2f below %.2f"), GotScore, Score)); }
		if (S.TryGetNumberField(TEXT("WarScoreBelow"), Score) && GotScore >= static_cast<float>(Score)) { Run.Fail(Index, FString::Printf(TEXT("war score %.2f not below %.2f"), GotScore, Score)); }
		return true;
	}
}
