// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：装备与词条、账本类（俘获、晋升、时代、点星、差事、文书、关系网络写读）、营地、神谕、探索。

#include "Tests/ScenarioRunner.h"
#include "Core/XWText.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Era.h"
#include "World/Stances.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "World/CityDefense.h"
#include "World/Commands.h"
#include "World/Documents.h"
#include "World/Projects.h"
#include "World/Exploration.h"
#include "Entity/GodTypes.h"
#include "World/Items.h"
#include "World/EquipmentTypes.h"
#include "World/Wonders.h"
#include "World/Missionary.h"
#include "Entity/CivilizationTypes.h"
#include "World/Pantheon.h"
#include "World/Oracles.h"
#include "World/DivineState.h"
#include "World/SkillResearch.h"

namespace XWScenario
{
	/** 构筑神迹当场建成、人身上的词条、人的效果、首都库的装备的步骤；认领了返回 true */
	bool RunGearStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Wonder"))
		{
			// 当场建成一座构筑神迹：{"Do":"Wonder","City":"甲城","Id":"Pyramids","Tile":[列,行],"Expect":"Ok"}；照常查位置、途径、时代
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("no such city in Wonder")); return true; }
			const EWonderResult Got = XWWonder::BuildNow(Run.World, *City, FName(*S.GetStringField(TEXT("Id"))), TileAt(Run, S, TEXT("Tile")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			if (Want == TEXT("Ok") ? Got != EWonderResult::Ok : Got == EWonderResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("wonder expected %s, got %d"), *Want, static_cast<int32>(Got))); }
		}
		else if (Check == TEXT("Affixes"))
		{
			// 人身上的词条（装备、异化）：{"Check":"Affixes","Who":"甲","From":"Mutation"|"Gear","Is":["Affix.X",…]}，顺序要一样，空数组 = 没有
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, TEXT("person is gone")); return true; }
			const TArray<FName>& Got = S.GetStringField(TEXT("From")) == TEXT("Gear") ? P->GearAffixes : P->MutationAffixes;
			TArray<FName> Want;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (S.TryGetArrayField(TEXT("Is"), List)) { for (const TSharedPtr<FJsonValue>& V : *List) { Want.Add(FName(*V->AsString())); } }
			if (Got != Want)
			{
				TArray<FString> G;
				for (FName N : Got) { G.Add(N.ToString()); }
				Run.Fail(Index, FString::Printf(TEXT("%s affixes are [%s]"), *Who, *FString::Join(G, TEXT(", "))));
			}
		}
		else if (Check == TEXT("PersonModifier"))
		{
			// 一个人某项人的效果合起来的点数（异化的四维）：{"Check":"PersonModifier","Who":"甲","Effect":"Attr.Intelligence","Flat":9.9}，±0.001
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, TEXT("person is gone")); return true; }
			const float Got = XWModifiers::Get(Run.World, FModifierTarget::OfPerson(Run.Get(Who)), FName(*S.GetStringField(TEXT("Effect")))).Flat;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Flat")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s flat expected %.2f, got %.2f"), *Who, *S.GetStringField(TEXT("Effect")), Want, Got)); }
		}
		else if (Check == TEXT("VaultEquipment"))
		{
			// 首都库里的装备：{"Check":"VaultEquipment","Civ":0,"Def":"Dagger","Tier":"Mythic","Affixes":2,"Bonus":{"Agility":9.9}}，找一件对得上的
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			EGearTier Tier = EGearTier::Common;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Tier")), &GetGearTierId, Tier)) { Run.Fail(Index, TEXT("unknown gear tier")); return true; }
			const FName Def(*S.GetStringField(TEXT("Def")));
			int32 WantAffixes = -1;
			S.TryGetNumberField(TEXT("Affixes"), WantAffixes);
			const TSharedPtr<FJsonObject>* Bonus = nullptr;
			S.TryGetObjectField(TEXT("Bonus"), Bonus);
			TArray<FItemHandle> Stock;
			if (Capital.IsSet()) { XWItems::GetStoredIn(Run.World, Capital, Stock); }
			FString Seen;
			const bool bFound = Stock.ContainsByPredicate([&](FItemHandle H)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				if (!It || It->DefId != Def) { return false; }
				Seen += FString::Printf(TEXT(" [tier %d, affixes %d]"), static_cast<int32>(It->Tier), It->Affixes.Num());
				if (It->Tier != static_cast<uint8>(Tier) || (WantAffixes >= 0 && It->Affixes.Num() != WantAffixes)) { return false; }
				for (int32 A = 0; Bonus && A < static_cast<int32>(EAttribute::Num); ++A)
				{
					double V = 0.0;
					if ((*Bonus)->TryGetNumberField(GetAttributeId(static_cast<EAttribute>(A)), V) && !FMath::IsNearlyEqual(It->EquipmentBonus[A], static_cast<float>(V), 0.01f)) { return false; }
				}
				return true;
			});
			if (!bFound) { Run.Fail(Index, FString::Printf(TEXT("no matching %s in the capital vault;%s"), *Def.ToString(), *Seen)); }
		}
		else { return false; }
		return true;
	}

	/** 攻城、晋升、时代、终局、项目回合、金币维护；认领了返回 true */
	static bool RunCityFateSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Capture"))
		{
			// 攻下一座城：{"Do":"Capture","City":"门扉","Civ":0,"By":"甲兵"}——走 `XWCityDefense::Capture`（算攻下）；By = 第一个进城的人（战利品分他一份，可省）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			FString By;
			S.TryGetStringField(TEXT("By"), By);
			if (!City || !Run.CivList.IsValidIndex(C) || !XWCityDefense::Capture(Run.World, *City, Run.CivList[C], /*bConquest*/ true, /*bLiberation*/ false, By.IsEmpty() ? FPersonHandle() : Run.Get(By))) { Run.Fail(Index, TEXT("Capture failed")); }
			return true;
		}
		if (Do == TEXT("Promoted"))
		{
			// 记一次晋升（不走吃安抚物，只改阶、发世界事件「晋升」，测时代用）：{"Do":"Promoted","Who":"甲","Rank":"Bishop"}
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			ESequenceRank Rank = ESequenceRank::Num;
			if (!P || !XWData::FindEnumByName(S.GetStringField(TEXT("Rank")), &GetSequenceRankId, Rank)) { Run.Fail(Index, TEXT("Promoted: bad person or rank")); return true; }
			P->Rank = Rank;
			FWorldEvent E;
			E.Kind = EWorldEventKind::Promoted;
			E.Person = Run.Get(Who);
			E.Count = static_cast<int32>(Rank);
			XWEvents::Note(Run.World, MoveTemp(E));
			return true;
		}
		if (Check == TEXT("Era"))
		{
			// 世界现在的时代：{"Check":"Era","Is":"Classical"}
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Want != GetEraId(XWEra::GetEra(Run.World))) { Run.Fail(Index, FString::Printf(TEXT("era expected %s, got %s"), *Want, GetEraId(XWEra::GetEra(Run.World)))); }
			return true;
		}
		if (Check == TEXT("GameOver"))
		{
			// 灭亡结局：{"Check":"GameOver","Is":true,"Cause":"Other"}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Run.World.bGameOver != bWant) { Run.Fail(Index, FString::Printf(TEXT("game over expected %d, got %d"), bWant ? 1 : 0, Run.World.bGameOver ? 1 : 0)); return true; }
			FString Cause;
			if (S.TryGetStringField(TEXT("Cause"), Cause) && Run.World.EndingCause != FName(*Cause)) { Run.Fail(Index, FString::Printf(TEXT("ending cause expected %s, got %s"), *Cause, *Run.World.EndingCause.ToString())); }
			return true;
		}
		if (Check == TEXT("ProjectTurns"))
		{
			// 有结果型项目在这座城要挂几回合（熟手缩短）：{"Check":"ProjectTurns","City":"甲城","Project":"HiddenOracle","Is":4}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FProjectDef* Def = XWProject::Find(FName(*S.GetStringField(TEXT("Project"))));
			if (!City || !Def) { Run.Fail(Index, TEXT("bad City or Project in ProjectTurns")); return true; }
			const int32 Have = XWProject::GetTurns(Run.World, *City, *Def);
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
			if (Have != Want) { Run.Fail(Index, FString::Printf(TEXT("project turns expected %d, got %d"), Want, Have)); }
			return true;
		}
		if (Check == TEXT("GoldMaintenance"))
		{
			// 这座城区域与建筑每回合的金币维护费：{"Check":"GoldMaintenance","City":"甲城","Is":3}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("bad City in GoldMaintenance")); return true; }
			const float Have = Run.World.GetDistricts().GetCityGoldMaintenance(*City);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Is")));
			if (!FMath::IsNearlyEqual(Have, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("gold maintenance expected %.2f, got %.2f"), Want, Have)); }
			return true;
		}
		return false;
	}

	/** 点亮星、差事的开始、推进、放弃与检查；认领了返回 true */
	static bool RunErrandSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Light"))
		{
			// 中途点亮星（连前置）：{"Do":"Light","Civ":0,"Stars":["Star.TempleFire"]}
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Stars = nullptr;
			if (!Civ || !S.TryGetArrayField(TEXT("Stars"), Stars)) { Run.Fail(Index, TEXT("Light: bad civ or no Stars")); return true; }
			for (const TSharedPtr<FJsonValue>& V : *Stars)
			{
				const FName Id(*V->AsString());
				if (!Run.World.GetTrees().FindNode(Id)) { Run.Fail(Index, TEXT("Light: no such star ") + V->AsString()); return true; }
				ScenarioLightStar(Run.World, *Civ, Id);
			}
			return true;
		}
		else if (Do == TEXT("StartErrand"))
		{
			// 派差事：{"Do":"StartErrand","Name":"巡查","Kind":"Inspect","Leader":"甲臣","Members":["甲兵"],"Turns":6,"GrantGold":30,"Expect":"LeaderBusy"}
			FErrandOrder O;
			O.Kind = FName(*S.GetStringField(TEXT("Kind")));
			O.Leader = Run.Get(S.GetStringField(TEXT("Leader")));
			const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Members)) { for (const TSharedPtr<FJsonValue>& M : *Members) { O.Members.Add(Run.Get(M->AsString())); } }
			S.TryGetNumberField(TEXT("Turns"), O.Turns);
			double Gold = 0.0;
			if (S.TryGetNumberField(TEXT("GrantGold"), Gold)) { O.GrantGold = static_cast<float>(Gold); }
			FString Why;
			const int32 Id = XWErrands::Start(Run.World, O, &Why);
			FString Expect;
			if (S.TryGetStringField(TEXT("Expect"), Expect))
			{
				if (Id != INDEX_NONE || Why != Expect) { Run.Fail(Index, FString::Printf(TEXT("StartErrand expected %s, got %s"), *Expect, Id != INDEX_NONE ? TEXT("started") : *Why)); }
				return true;
			}
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("StartErrand failed: ") + Why); return true; }
			Run.Marks.Add(TEXT("#Errand") + S.GetStringField(TEXT("Name")), static_cast<float>(Id));
			return true;
		}
		else if (Do == TEXT("ErrandProgress") || Do == TEXT("AbandonErrand"))
		{
			// {"Do":"ErrandProgress","Name":"巡查","Delta":100} / {"Do":"AbandonErrand","Name":"巡查"}
			const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Name")));
			if (!Id) { Run.Fail(Index, TEXT("no such errand")); return true; }
			if (Do == TEXT("AbandonErrand")) { XWErrands::Abandon(Run.World, static_cast<int32>(*Id)); }
			else { XWErrands::AddProgress(Run.World, static_cast<int32>(*Id), static_cast<float>(S.GetNumberField(TEXT("Delta")))); }
			return true;
		}
		else if (Check == TEXT("Errand"))
		{
			// 差事：{"Check":"Errand","Name":"巡查","Status":"Succeeded","Grade":"Perfect","MinProgress":1,"Rewards":1,"Ended":true}
			// 指令开的差事（地块经营）用 "Leader":"人"（可加 "Kind":"TileWork"）：取这个人当队长的最近一桩
			const float* Id = Run.Marks.Find(TEXT("#Errand") + S.GetStringField(TEXT("Name")));
			const FErrand* E = Id ? XWErrands::Find(Run.World, static_cast<int32>(*Id)) : nullptr;
			FString LeaderName, KindName;
			if (!E && S.TryGetStringField(TEXT("Leader"), LeaderName))
			{
				S.TryGetStringField(TEXT("Kind"), KindName);
				const FPersonHandle Leader = Run.Get(LeaderName);
				for (int32 I = Run.World.Errands.List.Num() - 1; I >= 0 && !E; --I)
				{
					const FErrand& Each = Run.World.Errands.List[I];
					if (Each.Leader == Leader && (KindName.IsEmpty() || Each.Kind == FName(*KindName))) { E = &Each; }
				}
			}
			if (!E) { Run.Fail(Index, TEXT("no such errand")); return true; }
			FString Text;
			if (S.TryGetStringField(TEXT("Status"), Text) && Text != GetErrandStatusId(E->Status)) { Run.Fail(Index, FString::Printf(TEXT("status expected %s, got %s"), *Text, GetErrandStatusId(E->Status))); }
			if (S.TryGetStringField(TEXT("Grade"), Text) && Text != GetErrandGradeId(E->Grade)) { Run.Fail(Index, FString::Printf(TEXT("grade expected %s, got %s"), *Text, GetErrandGradeId(E->Grade))); }
			double Min = 0.0;
			if (S.TryGetNumberField(TEXT("MinProgress"), Min) && E->Progress < Min) { Run.Fail(Index, FString::Printf(TEXT("progress expected at least %.1f, got %.1f"), Min, E->Progress)); }
			int32 Rewards = 0;
			if (S.TryGetNumberField(TEXT("Rewards"), Rewards) && E->Rewards.Num() != Rewards) { Run.Fail(Index, FString::Printf(TEXT("rewards expected %d, got %d"), Rewards, E->Rewards.Num())); }
			bool bEnded = false;
			if (S.TryGetBoolField(TEXT("Ended"), bEnded) && bEnded != (E->Status != EErrandStatus::Active)) { Run.Fail(Index, FString::Printf(TEXT("ended expected %d, status %s"), bEnded ? 1 : 0, GetErrandStatusId(E->Status))); }
			return true;
		}
		return false;
	}

	/** 文书的写、改、语言与检查；认领了返回 true */
	static bool RunDocumentSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("WriteDoc"))
		{
			// 写文书：{"Do":"WriteDoc","Name":"禀报","Speaker":"甲臣","True":100,"Stated":80,"Status":"Concealed","Said":"Doc.Demo.Report.Said","Inner":"Doc.Demo.Report.Inner"}
			FDocument D;
			D.Kind = TEXT("Scenario");
			D.Speaker = FNetNode::Of(Run.Get(S.GetStringField(TEXT("Speaker"))));
			FDocFact& F = D.Facts.AddDefaulted_GetRef();
			F.Key = TEXT("Tribute");
			F.TrueValue = static_cast<float>(S.GetNumberField(TEXT("True")));
			F.StatedValue = static_cast<float>(S.GetNumberField(TEXT("Stated")));
			FString Status;
			if (S.TryGetStringField(TEXT("Status"), Status)) { for (int32 I = 0; I < static_cast<int32>(EFactStatus::Num); ++I) { if (Status == GetFactStatusId(static_cast<EFactStatus>(I))) { F.Status = static_cast<EFactStatus>(I); } } }
			D.Said.Source = EWordingSource::Template;
			D.Said.Key = FName(*S.GetStringField(TEXT("Said")));
			D.Inner.Source = EWordingSource::Template;
			D.Inner.Key = XWDocs::PickTemplateKey(D, *S.GetStringField(TEXT("Inner")));
			Run.Marks.Add(TEXT("#Doc") + S.GetStringField(TEXT("Name")), static_cast<float>(XWDocs::Write(Run.World, MoveTemp(D))));
			return true;
		}
		else if (Do == TEXT("AlterDoc"))
		{
			// 改写：{"Do":"AlterDoc","Name":"改过","From":"禀报","Editor":"甲吏","Stated":60,"EditorInner":"Doc.Demo.Report.EditorInner"}
			const float* From = Run.Marks.Find(TEXT("#Doc") + S.GetStringField(TEXT("From")));
			if (!From) { Run.Fail(Index, TEXT("no such document")); return true; }
			FDocFact Change;
			Change.Key = TEXT("Tribute");
			Change.StatedValue = static_cast<float>(S.GetNumberField(TEXT("Stated")));
			FDocText EditorInner;
			EditorInner.Source = EWordingSource::Template;
			EditorInner.Key = FName(*S.GetStringField(TEXT("EditorInner")));
			const int32 Id = XWDocs::Alter(Run.World, static_cast<int32>(*From), Run.Get(S.GetStringField(TEXT("Editor"))), { Change }, FDocText(), EditorInner);
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("AlterDoc failed")); return true; }
			Run.Marks.Add(TEXT("#Doc") + S.GetStringField(TEXT("Name")), static_cast<float>(Id));
			return true;
		}
		else if (Do == TEXT("Language"))
		{
			// 切语言（测文书按当前语言重新渲染）：{"Do":"Language","Culture":"ja"}；场景结束前切回来
			XWText::SetLanguage(S.GetStringField(TEXT("Culture")));
			return true;
		}
		else if (Check == TEXT("Doc"))
		{
			// 文书：{"Check":"Doc","Name":"禀报","Truthful":false,"SaidHas":"80","InnerHas":"100","Parent":"禀报"}
			const float* Id = Run.Marks.Find(TEXT("#Doc") + S.GetStringField(TEXT("Name")));
			const FDocument* D = Id ? XWDocs::Find(Run.World, static_cast<int32>(*Id)) : nullptr;
			if (!D) { Run.Fail(Index, TEXT("no such document")); return true; }
			const FString Said = XWDocs::RenderSaid(Run.World, *D), Inner = XWDocs::RenderInner(Run.World, *D);
			bool bTruthful = true;
			if (S.TryGetBoolField(TEXT("Truthful"), bTruthful) && bTruthful != XWDocs::IsTruthful(*D)) { Run.Fail(Index, FString::Printf(TEXT("truthful expected %d"), bTruthful ? 1 : 0)); }
			FString Want;
			if (S.TryGetStringField(TEXT("SaidHas"), Want) && !Said.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("said '%s' lacks '%s'"), *Said, *Want)); }
			if (S.TryGetStringField(TEXT("InnerHas"), Want) && !Inner.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("inner '%s' lacks '%s'"), *Inner, *Want)); }
			if (S.TryGetStringField(TEXT("InnerLacks"), Want) && Inner.Contains(Want)) { Run.Fail(Index, FString::Printf(TEXT("inner '%s' should not have '%s'"), *Inner, *Want)); }
			if (S.TryGetStringField(TEXT("Parent"), Want))
			{
				const float* P = Run.Marks.Find(TEXT("#Doc") + Want);
				if (!P || D->Parent != static_cast<int32>(*P)) { Run.Fail(Index, FString::Printf(TEXT("parent expected %s"), *Want)); }
			}
			return true;
		}
		return false;
	}

	/** 关系网络任意两点的写与查、持有的账对账；认领了返回 true */
	static bool RunNetAndLedgerSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("NetWrite") || Check == TEXT("NetLabel") || Do == TEXT("Count") || Check == TEXT("Count"))
		{
			// 关系网络任意两点：点写人 Id、"Civ:0"（第几个文明）、"God:0"（那个文明的主神）
			// {"Do":"NetWrite","From":"Civ:0","Kind":"Ally","To":"Civ:1","Value":1,"Expect":false}；{"Check":"NetLabel","From":"Civ:1","Kind":"Ally","To":"Civ:0","Has":true}
			// {"Do":"Count","From":"甲","To":"乙","Counter":"Rescues","Delta":1,"Expect":false}；{"Check":"Count","From":"甲","To":"乙","Counter":"Rescues","Is":1}
			auto Node = [&Run](const FString& Text)
			{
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
			const FNetNode From = Node(S.GetStringField(TEXT("From"))), To = Node(S.GetStringField(TEXT("To")));
			bool bExpect = true;
			S.TryGetBoolField(TEXT("Expect"), bExpect);
			if (Do == TEXT("NetWrite"))
			{
				const FName Kind(*S.GetStringField(TEXT("Kind")));
				const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
				const float Value = static_cast<float>(S.GetNumberField(TEXT("Value")));
				FString Why;
				const bool bOk = Def && (Def->bLabel ? XWNetwork::SetLabel(Run.World, From, Kind, To, Value > 0.0f, TEXT("Scenario"), FNetNode(), &Why)
					: XWNetwork::SetValue(Run.World, From, Kind, To, Value, TEXT("Scenario"), FNetNode(), &Why));
				if (bOk != bExpect) { Run.Fail(Index, FString::Printf(TEXT("NetWrite %s expected %s: %s"), *Kind.ToString(), bExpect ? TEXT("ok") : TEXT("refused"), Def ? *Why : TEXT("unknown kind"))); }
			}
			else if (Check == TEXT("NetLabel"))
			{
				bool bHas = true;
				S.TryGetBoolField(TEXT("Has"), bHas);
				if (XWNetwork::HasLabel(Run.World, From, FName(*S.GetStringField(TEXT("Kind"))), To) != bHas) { Run.Fail(Index, FString::Printf(TEXT("label %s expected %d"), *S.GetStringField(TEXT("Kind")), bHas ? 1 : 0)); }
			}
			else if (Do == TEXT("Count"))
			{
				int32 Delta = 1;
				S.TryGetNumberField(TEXT("Delta"), Delta);
				const bool bOk = XWNetwork::AddCount(Run.World, From, To, FName(*S.GetStringField(TEXT("Counter"))), Delta);
				if (bOk != bExpect) { Run.Fail(Index, FString::Printf(TEXT("Count %s expected %s"), *S.GetStringField(TEXT("Counter")), bExpect ? TEXT("ok") : TEXT("refused"))); }
			}
			else
			{
				const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
				const int32 Got = XWNetwork::GetCount(Run.World, From, To, FName(*S.GetStringField(TEXT("Counter"))));
				if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("count %s expected %d, got %d"), *S.GetStringField(TEXT("Counter")), Want, Got)); }
			}
			return true;
		}
		else if (Check == TEXT("LedgerAudit"))
		{
			// 持有的账对得上：所有余额之和 = 和外面进出之差
			FString Detail;
			const float Gap = XWHoldings::Audit(Run.World, &Detail);
			if (Gap > 0.01f) { Run.Fail(Index, FString::Printf(TEXT("ledger gap %.4f: %s"), Gap, *Detail)); }
			return true;
		}
		return false;
	}

	/** 差事、持有的账对账的步骤：单独一个函数——放进一条 else if 链太长，MSVC 报「块嵌套太深」。认领了返回 true */
	bool RunLedgerStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunCityFateSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunErrandSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunDocumentSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunNetAndLedgerSteps(Run, Index, S, Do, Check, Who);
	}

	/** 理性之树与神性（凝聚、神的神性、征兵按比例、人死理性去主信的神）的几步 */
	/** 族群、营地、人传人、古神 */
	bool RunCampStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		static const TSet<FString> Dos = { TEXT("LoyalAll"), TEXT("Protagonist"), TEXT("KinFaith"), TEXT("Identity"), TEXT("GodReason"), TEXT("GodStates"), TEXT("SameFront"), TEXT("Faith") };
		static const TSet<FString> Checks = { TEXT("GodElder") };
		if (!Dos.Contains(Do) && !Checks.Contains(Check)) { return false; }
		const int32 C = S.HasField(TEXT("Civ")) ? static_cast<int32>(S.GetNumberField(TEXT("Civ"))) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		if (Do == TEXT("KinFaith")) { XWMissionary::TickKinFaith(Run.World); return true; }
		if (Do == TEXT("Identity"))   // {"Do":"Identity","Who":"族丙","Civ":0,"Value":25}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), TEXT("Identification"), FNetNode::Of(Civ), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("Protagonist"))   // 这个人当主角（派遣树只控主角：战斗里只等主角）：{"Do":"Protagonist","Who":"甲兵"}
		{
			if (FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who))) { P->bProtagonist = true; }
			return true;
		}
		if (Do == TEXT("LoyalAll"))   // 这个文明的人（含城里自动长出来的）全都尊敬王、对王忠诚，两样都设成 Value（默认 100；不动信仰，免得牵出晋升 派遣树：首都的人也要过听令）：{"Do":"LoyalAll","Civ":0}
		{
			double Value = 100.0;
			S.TryGetNumberField(TEXT("Value"), Value);
			const FPersonHandle King = Run.World.GetRulerOf(Civ);
			const FCivilization* Subjects = Run.World.GetEntities().FindCivilization(Civ);
			TArray<FPersonHandle> All = Subjects && King.IsSet() ? Subjects->People : TArray<FPersonHandle>();
			TArray<FCityHandle> Mine;
			Run.World.GetCities().GetCitiesOf(Civ, Mine);
			for (FCityHandle CH : King.IsSet() ? Mine : TArray<FCityHandle>())   // 城里自动长出来的市民不一定在 People 里
			{
				if (const FCity* City = Run.World.GetCities().Find(CH)) { for (FPersonHandle H : City->Citizens) { All.AddUnique(H); } }
			}
			for (FPersonHandle H : All)
			{
				if (H == King) { continue; }
				XWNetwork::SetValue(Run.World, FNetNode::Of(H), TEXT("Respect"), FNetNode::Of(King), static_cast<float>(Value), TEXT("Scenario"));
				XWNetwork::SetValue(Run.World, FNetNode::Of(H), TEXT("Loyalty"), FNetNode::Of(King), static_cast<float>(Value), TEXT("Scenario"));
			}
			return true;
		}
		if (Do == TEXT("Faith"))   // 对这个文明的神的信仰度直接设成 Value，主信照立场重算：{"Do":"Faith","Who":"族乙","Civ":1,"Value":0}
		{
			const FGodHandle God = XWPantheon::FindGodOf(Run.World, Civ);
			XWNetwork::SetValue(Run.World, FNetNode::Of(Run.Get(Who)), TEXT("Faith"), FNetNode::Of(God), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
			XWStances::AddFaith(Run.World, Run.Get(Who), God, 0.0f, TEXT("Scenario"));
			return true;
		}
		if (Do == TEXT("GodReason"))   // 这个文明的神的理性、神性：{"Do":"GodReason","Civ":1,"Reason":100,"Divinity":10}
		{
			FGod* G = Run.World.GetGods().Find(XWPantheon::FindGodOf(Run.World, Civ));
			if (!G) { Run.Fail(Index, TEXT("no god")); return true; }
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Reason"), V)) { G->Reason = static_cast<float>(V); }
			if (S.TryGetNumberField(TEXT("Divinity"), V)) { G->Divinity = static_cast<float>(V); }
			return true;
		}
		if (Do == TEXT("GodStates")) { XWDivineState::TickGodStates(Run.World); return true; }
		if (Do == TEXT("SameFront")) { XWDivineState::TickYearSameFront(Run.World); return true; }
		if (Check == TEXT("GodElder"))   // {"Check":"GodElder","Civ":1,"Is":true}
		{
			const FGod* G = Run.World.GetGods().Find(XWPantheon::FindGodOf(Run.World, Civ));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!G || (G->State == EGodState::Elder) != bWant) { Run.Fail(Index, FString::Printf(TEXT("elder expected %d"), bWant ? 1 : 0)); }
			return true;
		}
		return false;
	}

	/** 神谕：Civ = 第几个文明（座 = 它的神 → 它；写了 Who 就是那个人的神选座）；Line Main / Side */
	bool RunOracleStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (!Do.StartsWith(TEXT("Oracle")) && !Check.StartsWith(TEXT("Oracle"))) { return false; }
		const int32 C = S.HasField(TEXT("Civ")) ? static_cast<int32>(S.GetNumberField(TEXT("Civ"))) : 0;
		const FCivilizationHandle Civ = Run.CivList.IsValidIndex(C) ? Run.CivList[C] : FCivilizationHandle();
		const FGodHandle God = XWPantheon::FindGodOf(Run.World, Civ);
		if (Do == TEXT("OracleYear")) { XWOracles::TickYear(Run.World); return true; }
		if (Do == TEXT("OracleGaze"))   // 这个文明的神对 Who 的注视度设成 Value：{"Do":"OracleGaze","Civ":1,"Who":"甲修","Value":30}
		{
			XWNetwork::SetValue(Run.World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(Run.Get(Who)), static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
			return true;
		}
		if (Check == TEXT("OracleBlight"))   // {"Check":"OracleBlight","City":"乙城","Is":15}
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const float Got = City ? XWOracles::GetBlightPercent(Run.World, *City) : -1.0f;
			if (!FMath::IsNearlyEqual(Got, static_cast<float>(S.GetNumberField(TEXT("Is"))), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("blight expected %.1f, got %.1f"), S.GetNumberField(TEXT("Is")), Got)); }
			return true;
		}
		return false;
	}

	/** 放落叶之地、出图、放探索点、开始探索；认领了返回 true */
	static bool RunExploreSetupSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("LeafSite"))
		{
			// 放一处落叶之地并出图：{"Do":"LeafSite","City":"甲城","Tile":[列,行],"Kind":"Leaf.Wood","Difficulty":1,"Map":"图1"}（Kind 不写 = 看地形；Difficulty 不写 = 按离城远近）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString KindText;
			S.TryGetStringField(TEXT("Kind"), KindText);
			if (!KindText.IsEmpty() && !XWExploration::FindLeafKind(FName(*KindText))) { Run.Fail(Index, TEXT("unknown fallen leaf kind: ") + KindText); return true; }
			double Difficulty = 0.0;
			S.TryGetNumberField(TEXT("Difficulty"), Difficulty);
			const FItemHandle Map = City ? XWExploration::CreateMapAt(Run.World, *City, TileAt(Run, S, TEXT("Tile")), KindText.IsEmpty() ? FName() : FName(*KindText), static_cast<int32>(Difficulty)) : FItemHandle();
			if (!Map.IsSet()) { Run.Fail(Index, TEXT("fallen leaf place cannot be placed")); return true; }
			Run.Maps.Add(S.GetStringField(TEXT("Map")), Map);
			return true;
		}
		if (Do == TEXT("Explore"))
		{
			// 开始探查落叶之地：{"Do":"Explore","Who":"甲","Map":"图1"}；可写 "Expect"：Ok / NoPerson / NotAMap / NotYourMap / NotOnSite / AlreadyExploring
			const FItemHandle* Map = Run.Maps.Find(S.GetStringField(TEXT("Map")));
			const EExploreResult Got = Map ? XWExploration::StartLeaf(Run.World, Run.Get(Who), *Map) : EExploreResult::Num;
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString GotId = Got == EExploreResult::Num ? FString(TEXT("no such map")) : FString(GetExploreResultId(Got));
			if (GotId != Want) { Run.Fail(Index, FString::Printf(TEXT("%s explore expected %s, got %s"), *Who, *Want, *GotId)); }
			return true;
		}
		if (Do == TEXT("ExploreSite"))
		{
			// 放一处探索点：{"Do":"ExploreSite","Id":"点1","Kind":"Wonder","Tile":[列,行],"Template":"Wonder.Fallen","Difficulty":1,"Landmark":"NW.StillSea","Reveal":0}
			EExploreSiteKind Kind = EExploreSiteKind::Wonder;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Kind")), &GetExploreSiteKindId, Kind)) { Run.Fail(Index, TEXT("unknown exploration site kind")); return true; }
			FString Template, Landmark;
			S.TryGetStringField(TEXT("Template"), Template);
			S.TryGetStringField(TEXT("Landmark"), Landmark);
			double Difficulty = 0.0, Reveal = -1.0;
			S.TryGetNumberField(TEXT("Difficulty"), Difficulty);
			S.TryGetNumberField(TEXT("Reveal"), Reveal);
			const int32 Id = XWExploration::AddSite(Run.World, Kind, TileAt(Run, S, TEXT("Tile")), Template.IsEmpty() ? FName() : FName(*Template), static_cast<int32>(Difficulty),
				Run.CivList.IsValidIndex(static_cast<int32>(Reveal)) ? Run.CivList[static_cast<int32>(Reveal)] : FCivilizationHandle());
			if (Id == INDEX_NONE) { Run.Fail(Index, TEXT("exploration site cannot be placed")); return true; }
			if (!Landmark.IsEmpty()) { Run.World.Exploration.Sites.Last().Landmark = FName(*Landmark); }
			Run.Sites.Add(S.GetStringField(TEXT("Id")), Id);
			return true;
		}
		if (Do == TEXT("ExploreStart"))
		{
			// 派一队去探（走个人指令「探索」，听令照常）：{"Do":"ExploreStart","Site":"点1","Who":"甲","Members":["乙"],"Expect":"Ok"}；Edict: true = 走敕令「差遣·探索」（王下）
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			FXWCommand C;
			bool bEdict = false;
			S.TryGetBoolField(TEXT("Edict"), bEdict);
			C.Source = ECommandSource::Scenario;
			if (bEdict) { C.Verb = ECommandVerb::IssueEdict; C.Id = TEXT("Explore"); C.Issuer = Run.World.GetRulerOf(Run.World.GetEntities().FindPerson(Run.Get(Who))->Civilization); C.Actor = Run.Get(Who); }
			else { C.Verb = ECommandVerb::ExploreSite; C.Issuer = Run.Get(Who); }
			C.Tile = Def ? Def->Tile : INDEX_NONE;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Members"), Names)) { for (const TSharedPtr<FJsonValue>& V : *Names) { C.People.Add(Run.Get(V->AsString())); } }
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("explore start expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		return false;
	}

	/** 探索的抉择、守卫、掷骰，落叶之地的候选、种类、处数；认领了返回 true */
	static bool RunExploreProgressSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("ExploreChoose"))
		{
			// 撤回（玩家的指令，只有 Withdraw）：{"Do":"ExploreChoose","Site":"点1","Choice":"Withdraw","Expect":"Ok"}
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			const FErrand* E = Def ? XWErrands::Find(Run.World, Def->Errand) : nullptr;
			const FPerson* L = E ? Run.World.GetEntities().FindPerson(E->Leader) : nullptr;
			FXWCommand C;
			C.Verb = ECommandVerb::ExploreChoose;
			C.Source = ECommandSource::Scenario;
			C.Issuer = L ? Run.World.GetRulerOf(L->Civilization) : FPersonHandle();
			C.Amount = Site ? static_cast<float>(*Site) : -1.0f;
			C.Id = FName(*S.GetStringField(TEXT("Choice")));
			const FCommandResult R = XWCommand::Issue(Run.World, C);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			const FString Got = R.bOk ? FString(TEXT("Ok")) : R.Code;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("explore choose expected %s, got %s (%s)"), *Want, *Got, *R.Text)); }
			return true;
		}
		if (Do == TEXT("ExploreGuardian"))
		{
			// 给探索点的守卫起个场景里的名字：{"Do":"ExploreGuardian","Site":"点1","Index":0,"Id":"守"}
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			double I = 0.0;
			S.TryGetNumberField(TEXT("Index"), I);
			if (!Def || !Def->Guardians.IsValidIndex(static_cast<int32>(I))) { Run.Fail(Index, TEXT("this exploration site has no such guardian")); return true; }
			Run.People.Add(S.GetStringField(TEXT("Id")), Def->Guardians[static_cast<int32>(I)]);
			return true;
		}
		if (Do == TEXT("ExploreRoll"))
		{
			Run.World.DebugExploreRoll = static_cast<float>(S.GetNumberField(TEXT("Value")));   // 探索的骰子（骰面 = 1 + ⌊值 × 面数⌋）、落叶之地的判定与品级
			return true;
		}
		if (Check == TEXT("LeafCandidate"))
		{
			// 这一格能不能落叶之地：City、Tile、Is
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			TArray<int32> Tiles;
			if (City) { XWExploration::GetCandidateTiles(Run.World, *City, Tiles); }
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (Tiles.Contains(TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile expected %s a fallen leaf candidate"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			return true;
		}
		if (Check == TEXT("LeafKind"))
		{
			// 落叶之地的类型：Map 或 Tile、Is（FallenLeafKinds.csv 的 Id；"" = 这一格落不了）
			const FItemHandle* Map = S.HasField(TEXT("Map")) ? Run.Maps.Find(S.GetStringField(TEXT("Map"))) : nullptr;
			const FLeafSite* Site = Map ? XWExploration::FindLeafOfMap(Run.World, *Map) : nullptr;
			const FName Got = Site ? Site->Kind : (S.HasField(TEXT("Tile")) ? XWExploration::GetLeafKindAt(Run.World, TileAt(Run, S, TEXT("Tile"))) : FName());
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Want != (Got.IsNone() ? FString() : Got.ToString())) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf kind expected '%s', got '%s'"), *Want, *Got.ToString())); }
			return true;
		}
		if (Check == TEXT("LeafPlaces"))
		{
			// 落叶之地：Count 地上几处；Rings: true = 每一处的难度都等于它离理性之树几格那一圈的难度（`LeafRings.csv`）
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Count"), V) && Run.World.Exploration.Leaves.Num() != static_cast<int32>(V)) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf places expected %d, got %d"), static_cast<int32>(V), Run.World.Exploration.Leaves.Num())); }
			bool bRings = false;
			if (S.TryGetBoolField(TEXT("Rings"), bRings) && bRings)
			{
				for (const FLeafSite& L : Run.World.Exploration.Leaves)
				{
					const int32 Want = XWExploration::GetLeafDifficultyAt(Run.World, L.Tile);
					if (L.Difficulty != Want) { Run.Fail(Index, FString::Printf(TEXT("fallen leaf place at tile %d has difficulty %d, its ring says %d"), L.Tile, L.Difficulty, Want)); }
				}
			}
			return true;
		}
		return false;
	}

	/** 探索点与会的术式的检查；认领了返回 true */
	static bool RunExploreChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Explore"))
		{
			// 一处探索点：Site；可写 Civ + Known，Done（打赢了没）、Running（有队在打）、Fighting（守卫现身、开打了）、Guardians（活着的守卫数）
			const int32* Site = Run.Sites.Find(S.GetStringField(TEXT("Site")));
			const FExploreSite* Def = Site ? XWExploration::FindSite(Run.World, *Site) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("no such exploration site")); return true; }
			double C = -1.0, V = 0.0;
			S.TryGetNumberField(TEXT("Civ"), C);
			const FCivilizationHandle CivH = Run.CivList.IsValidIndex(static_cast<int32>(C)) ? Run.CivList[static_cast<int32>(C)] : FCivilizationHandle();
			bool B = false;
			if (S.TryGetBoolField(TEXT("Known"), B) && XWExploration::IsKnownBy(*Def, CivH) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("known") : TEXT("unknown"))); }
			if (S.TryGetBoolField(TEXT("Done"), B) && Def->bDone != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("done") : TEXT("not done"))); }
			if (S.TryGetBoolField(TEXT("Running"), B) && (Def->Errand != INDEX_NONE) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("a team on it") : TEXT("no team"))); }
			if (S.TryGetBoolField(TEXT("Fighting"), B) && (Def->FightSince != INDEX_NONE) != B) { Run.Fail(Index, FString::Printf(TEXT("explore site expected %s"), B ? TEXT("fighting the guardian") : TEXT("no fight"))); }
			if (S.TryGetNumberField(TEXT("Guardians"), V))
			{
				int32 Alive = 0;
				for (FPersonHandle H : Def->Guardians) { if (const FPerson* G = Run.World.GetEntities().FindPerson(H); G && G->IsStanding()) { ++Alive; } }
				if (Alive != static_cast<int32>(V)) { Run.Fail(Index, FString::Printf(TEXT("explore guardians expected %d, got %d"), static_cast<int32>(V), Alive)); }
			}
			return true;
		}
		if (Check == TEXT("SkillKnown"))
		{
			// 本文明解开了这条术式没有（探完神迹给的 A 级构筑术式只给图纸、要研究）：Civ、Skill、Is
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!Civ || XWSkillResearch::Knows(*Civ, FName(*S.GetStringField(TEXT("Skill")))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("skill %s expected %s"), *S.GetStringField(TEXT("Skill")), bWant ? TEXT("known") : TEXT("unknown"))); }
			return true;
		}
		return false;
	}

	/** 探索的场景步骤：落叶之地、探索点、章节、守卫；放在独立函数里，RunStep 的 else-if 链太长 MSVC 会报嵌套过深 */
	bool RunExploreStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunExploreSetupSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunExploreProgressSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunExploreChecks(Run, Index, S, Do, Check, Who);
	}
}
