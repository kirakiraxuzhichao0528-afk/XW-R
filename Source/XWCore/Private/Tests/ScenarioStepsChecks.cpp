// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：RunStep 原有的基础检查——交战区、人与城的状态、产出与几项数、战斗与术式（从 RunStep 的 else if 链按段拆出，顺序不变）。

#include "Tests/ScenarioRunner.h"
#include "Movement/MovementRules.h"
#include "World/Governor.h"
#include "World/CityYields.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Family.h"
#include "World/BattleState.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementTypes.h"
#include "World/TradeRoutes.h"
#include "World/Items.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/YieldTypes.h"
#include "Entity/CivilizationTypes.h"
#include "World/ResourceTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/WorldMovement.h"
#include "World/YogStart.h"
#include "World/PlayerEvents.h"

namespace XWScenario
{
	/** 排产队列、区域、词条、熟人；认领了返回 true */
	static bool RunQueueAndTagChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Queue"))
		{
			// 这个人所在区域的出手队列与正轮到的人
			const FString Of = S.GetStringField(TEXT("Of"));
			int32 Z = XWBattleState::FindZoneOf(Run.World, Run.Get(Of));
			if (const FCityHandle* OfCity = Run.Cities.Find(Of))
			{
				for (int32 I = 0; I < Run.World.BattleZones.Num() && Z == INDEX_NONE; ++I) { if (Run.World.BattleZones[I].Cities.Contains(*OfCity)) { Z = I; } }
			}
			if (Z == INDEX_NONE) { Run.Fail(Index, S.GetStringField(TEXT("Of")) + TEXT(" is not in any battle area")); return true; }
			const FBattleZone& Zone = Run.World.BattleZones[Z];
			// 城那一格写城名
			auto EntryName = [&Run, &Zone](int32 I)
			{
				for (const TPair<FString, FCityHandle>& C : Run.Cities) { if (C.Value == Zone.CityAt(I)) { return C.Key; } }
				return Run.NameOf(Zone.Order[I]);
			};
			FString Actual;
			for (int32 I = 0; I < Zone.Order.Num(); ++I) { Actual += (Actual.IsEmpty() ? TEXT("") : TEXT(" ")) + EntryName(I); }
			const TArray<TSharedPtr<FJsonValue>>* Order = nullptr;
			if (S.TryGetArrayField(TEXT("Order"), Order))
			{
				FString Want;
				for (const TSharedPtr<FJsonValue>& V : *Order) { Want += (Want.IsEmpty() ? TEXT("") : TEXT(" ")) + V->AsString(); }
				if (Want != Actual) { Run.Fail(Index, FString::Printf(TEXT("queue expected '%s', got '%s'"), *Want, *Actual)); }
			}
			FString Current;
			if (S.TryGetStringField(TEXT("Current"), Current))
			{
				const FPersonHandle Now = XWBattle::GetCurrentActor(Run.World, Z);
				const FString Got = Now.IsSet() ? EntryName(Zone.Cursor) : TEXT("(done)");
				if (Got != Current) { Run.Fail(Index, FString::Printf(TEXT("current turn expected '%s', got '%s' (queue %s)"), *Current, *Got, *Actual)); }
			}
		}
		else if (Check == TEXT("Zones"))
		{
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (Run.World.BattleZones.Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("battle areas expected %d, got %d"), Want, Run.World.BattleZones.Num())); }
		}
		else if (Check == TEXT("PersonaTag"))
		{
			// 角色词条（B6 加的场景）：{"Check":"PersonaTag","Who":"人","Tag":"Origin.Royal","Has":true}
			bool bHas = true;
			S.TryGetBoolField(TEXT("Has"), bHas);
			const FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			if (!P || P->PersonaTags.Contains(Tag) != bHas) { Run.Fail(Index, FString::Printf(TEXT("%s persona tag %s expected %d"), *Who, *Tag.ToString(), bHas ? 1 : 0)); }
		}
		else if (Check == TEXT("Acquaintances"))
		{
			// 熟人圈（B6 加的场景）：他对活人、没有身份的条目几条——{"Check":"Acquaintances","Who":"人","AtMost":50,"AtLeast":50}
			int32 Got = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(Run.World, FNetNode::Of(Run.Get(Who))))
			{
				for (const FRelationTie& Tie : Book->Ties)
				{
					if (Tie.Target.Kind == ENetNodeKind::Person && Tie.Labels.Num() == 0 && Run.World.GetEntities().FindPerson(Tie.Target.AsPerson())) { ++Got; }
				}
			}
			int32 Bound = 0;
			if (S.TryGetNumberField(TEXT("AtMost"), Bound) && Got > Bound) { Run.Fail(Index, FString::Printf(TEXT("%s acquaintances %d, expected at most %d"), *Who, Got, Bound)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), Bound) && Got < Bound) { Run.Fail(Index, FString::Printf(TEXT("%s acquaintances %d, expected at least %d"), *Who, Got, Bound)); }
		}
		else { return false; }
		return true;
	}

	/** 家族、倒下与死亡、状态、战报；认领了返回 true */
	static bool RunPersonStateChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Family"))
		{
			// 家族：{"Check":"Family","Who":"人","Founder":"始祖","Head":"族长"}；{"Check":"Family","Who":"人","None":true} = 不在家族里
			const FNetNode Family = XWFamily::GetFamily(Run.World, Run.Get(Who));
			const FNetOrganization* Org = XWNetwork::FindOrganization(Run.World, Family);
			bool bNone = false;
			if (S.TryGetBoolField(TEXT("None"), bNone) && bNone)
			{
				if (Org) { Run.Fail(Index, FString::Printf(TEXT("%s expected no family, got %s"), *Who, *Org->Name)); }
				return true;
			}
			if (!Org) { Run.Fail(Index, Who + TEXT(" has no family")); return true; }
			FString Want;
			if (S.TryGetStringField(TEXT("Founder"), Want) && Org->Founder != Run.Get(Want))
			{
				Run.Fail(Index, FString::Printf(TEXT("%s family founder expected %s, got %s"), *Who, *Want, *XWNetwork::GetNodeName(Run.World, FNetNode::Of(Org->Founder))));
			}
			if (S.TryGetStringField(TEXT("Head"), Want))
			{
				const FPersonHandle Head = XWFamily::GetFamilyHead(Run.World, Family);
				if (Head != Run.Get(Want)) { Run.Fail(Index, FString::Printf(TEXT("%s family head expected %s, got %s"), *Who, *Want, Head.IsSet() ? *XWNetwork::GetNodeName(Run.World, FNetNode::Of(Head)) : TEXT("none"))); }
			}
		}
		else if (Check == TEXT("Downed") || Check == TEXT("Dead") || Check == TEXT("OnMap"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FPerson* P = Run.Person(Who);
			const bool bGot = Check == TEXT("Dead") ? P == nullptr
				: !P ? false
				: Check == TEXT("Downed") ? P->IsIncapacitated()
				: P->IsOnMap();
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected %s, got %s"), *Who, *Check, bWant ? TEXT("yes") : TEXT("no"), bGot ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("Status"))
		{
			// 身上有没有带这个标签（状态名，或修改属性时的属性名）的效果；Turns = 剩余回合
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			FString From;   // 可选：只认这个人挂的
			S.TryGetStringField(TEXT("From"), From);
			FString FilterText;   // 可选：伤害类型
			S.TryGetStringField(TEXT("Filter"), FilterText);
			const FEffectInstance* Found = nullptr;
			for (const FEffectInstance& E : Run.World.Effects.GetAll())
			{
				if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag) && (From.IsEmpty() || E.Source == Run.Get(From))
					&& (FilterText.IsEmpty() || FilterText == GetDamageFilterId(E.Filter))) { Found = &E; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s status '%s' expected %s, got %s"), *Who, *Tag.ToString(), bWant ? TEXT("present") : TEXT("absent"), Found ? TEXT("present") : TEXT("absent"))); return true; }
			int32 Turns = 0;
			if (Found && S.TryGetNumberField(TEXT("Turns"), Turns) && Found->RemainingRounds != Turns)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' turns left expected %d, got %d"), *Who, *Tag.ToString(), Turns, Found->RemainingRounds));
			}
			int32 Stacks = 0;   // 层数
			if (Found && S.TryGetNumberField(TEXT("Stacks"), Stacks) && FMath::Max(1, Found->StackCount) != Stacks)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' stacks expected %d, got %d"), *Who, *Tag.ToString(), Stacks, Found->StackCount));
			}
			double Magnitude = 0.0;   // 效果数值 ±0.001（看投射）
			if (Found && S.TryGetNumberField(TEXT("Magnitude"), Magnitude) && !FMath::IsNearlyEqual(Found->Magnitude, static_cast<float>(Magnitude), 0.001f))
			{
				Run.Fail(Index, FString::Printf(TEXT("%s status '%s' value expected %.4f, got %.4f"), *Who, *Tag.ToString(), static_cast<float>(Magnitude), Found->Magnitude));
			}
		}
		else if (Check == TEXT("Report"))
		{
			// 上一次 Cast 的执行报告：Executed / NotWired / NoTarget
			for (const TPair<FString, int32> Want : { TPair<FString, int32>(TEXT("Executed"), Run.LastCast.Executed),
				TPair<FString, int32>(TEXT("NotWired"), Run.LastCast.NotWired), TPair<FString, int32>(TEXT("NoTarget"), Run.LastCast.NoTarget) })
			{
				int32 Value = 0;
				if (S.TryGetNumberField(Want.Key, Value) && Value != Want.Value)
				{
					Run.Fail(Index, FString::Printf(TEXT("execution report %s expected %d, got %d (%s)"), *Want.Key, Value, Want.Value, *Run.LastCast.ToString()));
				}
			}
		}
		else { return false; }
		return true;
	}

	/** 上一个动作、比大小、城、文明；认领了返回 true */
	static bool RunWorldStateChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("LastAct"))
		{
			// 上一次出手：Fired / Prepared（术式名，不看顺序）、Target（普攻实际打到谁）、CoveredBy、Countered
			auto Names = [](const TArray<FName>& Ids)
			{
				TArray<FString> Out;
				for (FName Id : Ids) { Out.Add(Id.ToString()); }   // 场景写术式 Id
				Out.Sort();
				return FString::Join(Out, TEXT(" "));
			};
			const TArray<FName>* Lists[2] = { &Run.LastAct.Fired, &Run.LastAct.Prepared };
			const TCHAR* Keys[2] = { TEXT("Fired"), TEXT("Prepared") };
			for (int32 K = 0; K < 2; ++K)
			{
				const TArray<TSharedPtr<FJsonValue>>* Want = nullptr;
				if (!S.TryGetArrayField(Keys[K], Want)) { continue; }
				TArray<FString> W;
				for (const TSharedPtr<FJsonValue>& V : *Want) { W.Add(V->AsString()); }
				W.Sort();
				const FString WantText = FString::Join(W, TEXT(" ")), Got = Names(*Lists[K]);
				if (WantText != Got) { Run.Fail(Index, FString::Printf(TEXT("action %s expected '%s', got '%s'"), Keys[K], *WantText, *Got)); }
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text) && Run.NameOf(Run.LastAct.Attack.Target) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("basic attack expected to hit '%s', got '%s'"), *Text, *Run.NameOf(Run.LastAct.Attack.Target)));
			}
			if (S.TryGetStringField(TEXT("CoveredBy"), Text) && Run.NameOf(Run.LastAct.CoveredBy) != Text)
			{
				Run.Fail(Index, FString::Printf(TEXT("cover expected '%s', got '%s'"), *Text, *Run.NameOf(Run.LastAct.CoveredBy)));
			}
			double AttackDamage = 0.0;   // 普攻实际落下的伤害（被规避 = 0）
			if (S.TryGetNumberField(TEXT("Damage"), AttackDamage) && !FMath::IsNearlyEqual(Run.LastAct.Attack.Damage, static_cast<float>(AttackDamage), 0.01f))
			{
				Run.Fail(Index, FString::Printf(TEXT("basic attack damage expected %.2f, got %.2f"), AttackDamage, Run.LastAct.Attack.Damage));
			}
			bool bCountered = false;
			if (S.TryGetBoolField(TEXT("Countered"), bCountered) && (Run.LastAct.CounterDamage > 0.0f) != bCountered)
			{
				Run.Fail(Index, FString::Printf(TEXT("counter expected %s, got %s (%.2f)"), bCountered ? TEXT("present") : TEXT("absent"), Run.LastAct.CounterDamage > 0.0f ? TEXT("present") : TEXT("absent"), Run.LastAct.CounterDamage));
			}
		}
		else if (Check == TEXT("Less"))
		{
			// Who 的神性比 Than 少
			const FString Than = S.GetStringField(TEXT("Than"));
			const FPerson* P = Run.Person(Who);
			const FPerson* Q = Run.Person(Than);
			if (!P || !Q) { Run.Fail(Index, TEXT("the person in Less is gone")); return true; }
			if (!(P->GetHeldDivinity() < Q->GetHeldDivinity()))
			{
				Run.Fail(Index, FString::Printf(TEXT("expected %s divinity (%.2f) less than %s (%.2f)"), *Who, P->GetHeldDivinity(), *Than, Q->GetHeldDivinity()));
			}
		}
		else if (Check == TEXT("City"))
		{
			// 城：Exists（还在不在）、Civ（归哪个文明序号）、Capital（是不是首都）
			const FCityHandle* Handle = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = Handle ? Run.World.GetCities().Find(*Handle) : nullptr;
			bool bWant = true;
			if (S.TryGetBoolField(TEXT("Exists"), bWant) && (City != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s"), bWant ? TEXT("to exist") : TEXT("to be gone"))); return true; }
			if (!City) { return true; }
			int32 Civ = -1;
			if (S.TryGetNumberField(TEXT("Civ"), Civ) && (!Run.CivList.IsValidIndex(Civ) || City->Civilization != Run.CivList[Civ])) { Run.Fail(Index, FString::Printf(TEXT("city expected to belong to civ %d"), Civ)); }
			if (S.TryGetBoolField(TEXT("Capital"), bWant) && City->bIsCapital != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s the capital"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			if (S.TryGetBoolField(TEXT("Unclaimed"), bWant) && City->bUnclaimed != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s ownerless"), bWant ? TEXT("to be") : TEXT("not to be"))); }   // R8
			if (S.TryGetBoolField(TEXT("Faithless"), bWant) && City->bFaithless != bWant) { Run.Fail(Index, FString::Printf(TEXT("city expected %s faithless"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			if (S.HasField(TEXT("Center")))   // 城心在哪一格（万门归一）："Center":[列,行]
			{
				const int32 Want = TileAt(Run, S, TEXT("Center"));
				if (City->CenterTile != Want) { Run.Fail(Index, FString::Printf(TEXT("city center expected %d, got %d"), Want, City->CenterTile)); }
				if (Run.World.GetCities().GetTileOwner(City->CenterTile) != *Handle) { Run.Fail(Index, TEXT("city center tile is not owned by the city")); }
			}
			int32 Pop = 0;   // 人口
			if (S.TryGetNumberField(TEXT("Population"), Pop) && City->GetPopulation() != Pop) { Run.Fail(Index, FString::Printf(TEXT("city population expected %d, got %d"), Pop, City->GetPopulation())); }
		}
		else if (Check == TEXT("Civ"))
		{
			// 人属于哪个文明序号（-1 = 没文明）；文明本身还在不在：CivExists + Civ 序号
			int32 Want = -1;
			S.TryGetNumberField(TEXT("Civ"), Want);
			if (S.HasField(TEXT("CivExists")))
			{
				const bool bExists = Run.CivList.IsValidIndex(Want) && Run.World.GetEntities().FindCivilization(Run.CivList[Want]) != nullptr;
				if (bExists != S.GetBoolField(TEXT("CivExists"))) { Run.Fail(Index, FString::Printf(TEXT("civ %d expected %s"), Want, S.GetBoolField(TEXT("CivExists")) ? TEXT("to exist") : TEXT("to be gone"))); }
				return true;
			}
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			const bool bOk = Want < 0 ? !P->Civilization.IsSet() : (Run.CivList.IsValidIndex(Want) && P->Civilization == Run.CivList[Want]);
			if (!bOk) { Run.Fail(Index, FString::Printf(TEXT("%s expected to belong to civ %d"), *Who, Want)); }
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：交战区与出手队列、人物标签、熟人与家人、倒地与状态、上一次出手、城与文明；认领了返回 true */
	bool RunStateCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunQueueAndTagChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunPersonStateChecks(Run, Index, S, Do, Check, Who)) { return true; }
		return RunWorldStateChecks(Run, Index, S, Do, Check, Who);
	}

	/** 资源存量、巢穴、怪物、信仰、城产出收益；认领了返回 true */
	static bool RunStockAndMonsterChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Stock"))
		{
			// 文明库存：Resource 写资源 Id，或 Class 写「奇珍」/「战略」（合计）；Is / AtLeast / AtMost
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!Civ) { Run.Fail(Index, FString::Printf(TEXT("no civ %d"), CivIndex)); return true; }
			float Have = 0.0f;
			FString Resource, Class;
			if (S.TryGetStringField(TEXT("Resource"), Resource)) { Have = Civ->GetStockpile(FName(*Resource)); }
			else if (S.TryGetStringField(TEXT("Class"), Class))
			{
				const EResourceClass Want = Class == TEXT("Luxury") ? EResourceClass::Luxury : EResourceClass::Strategic;
				for (const TPair<FName, float>& P : Civ->ResourceStockpile)
				{
					const FResourceDefinition* R = XWResources::Find(P.Key);
					if (R && R->Class == Want) { Have += P.Value; }
				}
			}
			double V = 0.0;
			if (S.TryGetNumberField(TEXT("Is"), V) && !FMath::IsNearlyEqual(Have, static_cast<float>(V), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected %.2f, got %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtLeast"), V) && Have < V - 0.01) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected at least %.2f, got %.2f"), *Resource, *Class, V, Have)); }
			if (S.TryGetNumberField(TEXT("AtMost"), V) && Have > V + 0.01) { Run.Fail(Index, FString::Printf(TEXT("stock %s%s expected at most %.2f, got %.2f"), *Resource, *Class, V, Have)); }
		}
		else if (Check == TEXT("Nest"))
		{
			// 巢穴：Count（总数）；或 Index + Raiding / Members（斥候 + 袭击者）/ Target（城名）/ Habitat（林沼 / 原野 / 丘陵 / 各处）
			double Count = 0.0;
			if (S.TryGetNumberField(TEXT("Count"), Count) && Run.World.MonsterNests.Num() != static_cast<int32>(Count)) { Run.Fail(Index, FString::Printf(TEXT("nests expected %d, got %d"), static_cast<int32>(Count), Run.World.MonsterNests.Num())); return true; }
			int32 N = INDEX_NONE;
			if (!S.TryGetNumberField(TEXT("Index"), N)) { return true; }
			if (!Run.World.MonsterNests.IsValidIndex(N)) { Run.Fail(Index, FString::Printf(TEXT("no nest #%d"), N)); return true; }
			const FMonsterNest& Nest = Run.World.MonsterNests[N];
			bool bWant = false;
			if (S.TryGetBoolField(TEXT("Raiding"), bWant) && Nest.bRaiding != bWant) { Run.Fail(Index, FString::Printf(TEXT("nest expected %s raiding"), bWant ? TEXT("to be") : TEXT("not to be"))); }
			int32 Members = 0;
			if (S.TryGetNumberField(TEXT("Members"), Members) && Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0) != Members)
			{
				Run.Fail(Index, FString::Printf(TEXT("nest members expected %d, got %d"), Members, Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0)));
			}
			FString Text;
			if (S.TryGetStringField(TEXT("Target"), Text))
			{
				const FCityHandle* City = Run.Cities.Find(Text);
				if (!City || Nest.Target != *City) { Run.Fail(Index, TEXT("nest target city is not ") + Text); }
			}
			if (S.TryGetStringField(TEXT("Habitat"), Text) && Text != GetMonsterHabitatId(Nest.Habitat)) { Run.Fail(Index, FString::Printf(TEXT("nest terrain expected %s, got %s"), *Text, GetMonsterHabitatName(Nest.Habitat))); }
		}
		else if (Check == TEXT("Monster"))
		{
			// 一格上站着的怪物：Tile；Is（有没有）、NamePrefix（名字开头）、Blood（血上限 ±0.01）
			const int32 Tile = TileAt(Run, S, TEXT("Tile"));
			const FPerson* Found = nullptr;
			for (FPersonHandle H : Run.World.GetOccupancy().GetPeopleAt(Tile))
			{
				const FPerson* P = Run.World.GetEntities().FindPerson(H);
				if (P && P->IsMonster()) { Found = P; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("tile expected %s monster"), bWant ? TEXT("a") : TEXT("no"))); return true; }
			if (!Found) { return true; }
			FString Prefix;
			if (S.TryGetStringField(TEXT("NamePrefix"), Prefix) && !Found->Name.StartsWith(Prefix)) { Run.Fail(Index, FString::Printf(TEXT("monster name expected to start with %s, got %s"), *Prefix, *Found->Name)); }
			double Blood = 0.0;
			if (S.TryGetNumberField(TEXT("Blood"), Blood) && !FMath::IsNearlyEqual(Found->MonsterMaxBlood, static_cast<float>(Blood), 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("monster max HP expected %.2f, got %.2f"), Blood, Found->MonsterMaxBlood)); }
		}
		else if (Check == TEXT("Faith"))
		{
			// 信谁：Who、Civ（信那个文明的神；-1 = 没信仰）
			const FPerson* P = Run.Person(Who);
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = Want >= 0 && Run.CivList.IsValidIndex(Want) ? Run.World.GetEntities().FindCivilization(Run.CivList[Want]) : nullptr;
			const FGodHandle WantGod = FC ? FC->PrimaryGod : FGodHandle();
			if (!P || P->MainGod != WantGod) { Run.Fail(Index, FString::Printf(TEXT("%s expected to follow civ %d's god"), *Who, Want)); }
		}
		else if (Check == TEXT("CityYieldGain"))
		{
			// 城市产出比 Mark 时多了多少：City、Yield、Gain
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I) { if (Name == GetYieldId(static_cast<EYieldType>(I))) { Yield = static_cast<EYieldType>(I); } }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#CityYield%s%s"), *CityName, *Name));
			if (!City || Yield == EYieldType::Num || !Marked) { Run.Fail(Index, TEXT("bad CityYieldGain or no Mark")); return true; }
			const float Gain = XWCityYields::ComputeCityYields(Run.World, *City).Get(Yield) - *Marked;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Gain")));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected +%.2f, got +%.2f"), *CityName, *Name, Want, Gain)); }
		}
		else { return false; }
		return true;
	}

	/** 首都库安抚物、安抚物种类、城与人的数值增量；认领了返回 true */
	static bool RunStatGainChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("VaultAppeasements"))
		{
			// 文明首都库里有几件安抚物：Civ、Is；可选 Kind（只数这一种）
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			FString KindText;
			const bool bKind = S.TryGetStringField(TEXT("Kind"), KindText);
			const FAppeasementKindDef* Kind = bKind ? XWAppeasementKinds::Find(FName(*KindText)) : nullptr;
			if (bKind && !Kind) { Run.Fail(Index, TEXT("no such appeasement: ") + KindText); return true; }
			FString TierText;   // 可选 Tier（普通 / 优秀 …）
			EAppeasementTier Tier = EAppeasementTier::Common;
			const bool bTier = S.TryGetStringField(TEXT("Tier"), TierText) && XWData::FindEnumByName(TierText, &GetAppeasementTierId, Tier);
			TArray<FItemHandle> Stock;
			if (Capital.IsSet()) { XWItems::GetStoredIn(Run.World, Capital, Stock); }
			int32 Count = 0;
			for (FItemHandle H : Stock)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Def && Def->Category == XWItems::GetAppeasementCategory() && (!Kind || It->DefId == Kind->Id) && (!bTier || It->Tier == static_cast<uint8>(Tier))) { ++Count; }
			}
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("capital stock appeasements expected %d, got %d"), Want, Count)); }
		}
		else if (Check == TEXT("AppeasementKinds"))
		{
			// 种类表：Count；Names（这几种都在，且都有物品定义）
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (XWAppeasementKinds::GetAll().Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("appeasement kinds expected %d, got %d"), Want, XWAppeasementKinds::GetAll().Num())); }
			for (const FAppeasementKindDef& K : XWAppeasementKinds::GetAll())
			{
				const FItemDef* Def = XWItems::FindDef(K.Id);
				if (!Def || Def->Category != XWItems::GetAppeasementCategory() || Def->DisplayName != K.Name) { Run.Fail(Index, TEXT("appeasement has no item definition: ") + K.Name); }
			}
		}
		else if (Check == TEXT("CityStatGain") || Check == TEXT("CityStatRatio"))
		{
			// 城的一项数比 Mark 时：City、Stat（安宁 / 忠诚 / 住房 / 城界文化 / 交战恢复 / 修复 / 城墙减伤）、Gain 或 Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#City%s%s"), *Stat, *CityName));
			if (!City || !Marked) { Run.Fail(Index, TEXT("bad CityStat or no Mark: ") + Stat); return true; }
			const float Now = CityStat(Run, *City, *Stat);
			if (Check == TEXT("CityStatGain"))
			{
				const float Want = static_cast<float>(S.GetNumberField(TEXT("Gain")));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected +%.3f, got +%.3f"), *CityName, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' %s expected x%.3f, got x%.3f"), *CityName, *Stat, Want, Ratio)); }
			}
		}
		else if (Check == TEXT("PersonStatGain") || Check == TEXT("PersonStatRatio"))
		{
			// 人的一项数比 Mark 时：Who、Stat（见 PersonStatNames）、Gain 或 Ratio
			const FString Stat = S.GetStringField(TEXT("Stat"));
			const float* Marked = Run.Marks.Find(TEXT("#Person") + Stat + Who);
			const FPersonHandle H = Run.Get(Who);
			if (!Marked || !H.IsSet()) { Run.Fail(Index, TEXT("bad PersonStat or no Mark: ") + Stat); return true; }
			const float Now = PersonStat(Run, H, Stat);
			if (Check == TEXT("PersonStatGain"))
			{
				const float Want = static_cast<float>(S.GetNumberField(TEXT("Gain")));
				if (!FMath::IsNearlyEqual(Now - *Marked, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected +%.3f, got +%.3f"), *Who, *Stat, Want, Now - *Marked)); }
			}
			else
			{
				const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
				const float Ratio = *Marked != 0.0f ? Now / *Marked : 0.0f;
				if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected x%.3f, got x%.3f"), *Who, *Stat, Want, Ratio)); }
			}
		}
		else { return false; }
		return true;
	}

	/** 粮食比、商路金币、玩家事件、犹格开局、市民、城的信仰；认领了返回 true */
	static bool RunGrowthAndYogChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("FoodToGrowRatio"))
		{
			// 成长所需食物是 Mark 时的几倍：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* City = Run.Cities.Find(CityName);
			const float* Marked = Run.Marks.Find(TEXT("#Growth") + CityName);
			if (!City || !Marked || *Marked <= 0.0f) { Run.Fail(Index, TEXT("bad FoodToGrowRatio or no Mark")); return true; }
			const float Ratio = FoodToGrow(Run, *City) / *Marked;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
			if (!FMath::IsNearlyEqual(Ratio, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' food to grow expected x%.3f, got x%.3f"), *CityName, Want, Ratio)); }
		}
		else if (Check == TEXT("RouteGoldGain"))
		{
			// 商路金币比 Mark 时多了多少：From、To、Gain
			const FString From = S.GetStringField(TEXT("From")), To = S.GetStringField(TEXT("To"));
			const FCityHandle* A = Run.Cities.Find(From);
			const FCityHandle* Bc = Run.Cities.Find(To);
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#Route%s>%s"), *From, *To));
			if (!A || !Bc || !Marked) { Run.Fail(Index, TEXT("bad RouteGoldGain or no Mark")); return true; }
			const float Gain = XWTrade::GetRouteGold(Run.World, *A, *Bc) - *Marked;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Gain")));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("trade route %s->%s gold expected +%.2f, got +%.2f"), *From, *To, Want, Gain)); }
		}
		else if (Check == TEXT("Events"))
		{
			// 玩家事件：{"Check":"Events","Civ":0,"Kind":"Idle","Count":1}——这个文明现在这一种事件有几件
			int32 CivIndex = 0, Want = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			S.TryGetNumberField(TEXT("Count"), Want);
			const FName Kind(*S.GetStringField(TEXT("Kind")));
			TArray<FPlayerEvent> Events;
			if (Run.CivList.IsValidIndex(CivIndex)) { XWPlayerEvents::Collect(Run.World, Run.CivList[CivIndex], Events); }
			const int32 Got = Events.FilterByPredicate([Kind](const FPlayerEvent& E) { return E.Kind == Kind; }).Num();
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("event '%s' expected %d, got %d"), *Kind.ToString(), Want, Got)); }
		}
		else if (Check == TEXT("Yog"))
		{
			// 犹格开局：{"Check":"Yog","City":"城名","Hero":"主角 Id","Child":"亚当之子 Id（可省）"}——由玩家操控、只有这一座城且是首都、
			// 文明名 = 城名、主角在城里且是城主和王（律令之前也是）；亚当之子在城外、离市中心 1 ~ 2 格、属于犹格文明、理性容量在模板范围里
			const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(Run.World);
			const FCivilization* CivData = Run.World.GetEntities().FindCivilization(Civ);
			if (!CivData) { Run.Fail(Index, TEXT("no Yog civ")); return true; }
			const FString CityName = S.GetStringField(TEXT("City"));
			TArray<FCityHandle> Owned;
			Run.World.GetCities().GetCitiesOf(Civ, Owned);
			const FCity* City = Owned.Num() == 1 ? Run.World.GetCities().Find(Owned[0]) : nullptr;
			if (!City) { Run.Fail(Index, FString::Printf(TEXT("Yog civ expected exactly one city, got %d"), Owned.Num())); return true; }
			if (!Run.World.IsPlayerControlled(Civ)) { Run.Fail(Index, TEXT("Yog civ expected to be player-controlled")); }
			if (!City->bIsCapital) { Run.Fail(Index, TEXT("that city expected to be the capital")); }
			if (City->Name != CityName || CivData->Name != CityName) { Run.Fail(Index, FString::Printf(TEXT("city name '%s' and civ name '%s' expected both '%s'"), *City->Name, *CivData->Name, *CityName)); }
			const FPersonHandle Hero = Run.Get(S.GetStringField(TEXT("Hero")));
			const FPerson* HeroP = Run.World.GetEntities().FindPerson(Hero);
			if (!HeroP || HeroP->Name != XWYogStart::GetProtagonist().Name) { Run.Fail(Index, TEXT("protagonist expected to be the one in Protagonist.json")); }
			if (Run.World.GetCities().GetCityOf(Hero) != Owned[0]) { Run.Fail(Index, TEXT("protagonist expected in the capital")); }
			if (XWGovernor::GetGovernor(Run.World, *City) != Hero || XWGovernor::GetMonarch(Run.World, Civ) != Hero) { Run.Fail(Index, TEXT("protagonist expected to be capital governor and king")); }
			FString ChildId;
			if (S.TryGetStringField(TEXT("Child"), ChildId))
			{
				const FPerson* ChildP = Run.Person(ChildId);
				if (!ChildP) { Run.Fail(Index, ChildId + TEXT(" is gone")); return true; }
				const int32 Dist = ChildP->IsOnMap() ? Run.World.GetGrid().GetDistance(ChildP->TileIndex, City->CenterTile) : -1;
				if (Dist < 1 || Dist > 2) { Run.Fail(Index, FString::Printf(TEXT("Child of Adam expected outside the city 1 ~ 2 tiles from center, got %d"), Dist)); }
				if (ChildP->Civilization != Civ) { Run.Fail(Index, TEXT("Child of Adam expected to belong to Yog civ")); }
				if (ChildP->ReasonCapacity < 2000.0f || ChildP->ReasonCapacity > 2800.0f) { Run.Fail(Index, FString::Printf(TEXT("Child of Adam reason capacity expected 2000 ~ 2800, got %.0f"), ChildP->ReasonCapacity)); }
			}
		}
		else if (Check == TEXT("InCity"))
		{
			// Who 是不是某座城的市民：City；Is
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = CityH && Run.World.GetCities().GetCityOf(Run.Get(Who)) == *CityH;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s expected %sto be in that city"), *Who, bWant ? TEXT("") : TEXT("not "))); }
		}
		else if (Check == TEXT("CityFaith"))
		{
			// 城里信某文明的神的人数：City、Civ、Count；或 Majority（主流是不是那位神；Civ = -1 表示没有主流）
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("no such city")); return true; }
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FGodHandle God = FC ? FC->PrimaryGod : FGodHandle();
			int32 Count = 0;
			for (FPersonHandle H : City->Citizens) { const FPerson* P = Run.World.GetEntities().FindPerson(H); if (P && God.IsSet() && P->MainGod == God) { ++Count; } }
			int32 Want = 0;
			if (S.TryGetNumberField(TEXT("Count"), Want) && Count != Want) { Run.Fail(Index, FString::Printf(TEXT("followers of civ %d's god in city expected %d, got %d"), CivIndex, Want, Count)); }
			bool bMajority = false;
			if (S.TryGetBoolField(TEXT("Majority"), bMajority) && (XWMissionary::GetMajorityGod(Run.World, *CityH) == God) != bMajority) { Run.Fail(Index, FString::Printf(TEXT("majority faith expected %s civ %d's god"), bMajority ? TEXT("to be") : TEXT("not to be"), CivIndex)); }
		}
		else { return false; }
		return true;
	}

	/** 传教、抵御与布道、巢穴隐藏、国库、劫掠；认领了返回 true */
	static bool RunFaithAndTreasuryChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Preaching"))
		{
			// 传教进度：Who、Turns（-1 = 没在传）
			const FPerson* P = Run.Person(Who);
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Turns")));
			const int32 Got = P && P->PreachCity.IsSet() ? P->PreachTurns : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s preach progress expected %d, got %d"), *Who, Want, Got)); }
		}
		else if (Check == TEXT("Resist") || Check == TEXT("Preach"))
		{
			// 对外神的抵御 / 布道：Who、Is
			const float Got = Check == TEXT("Resist") ? XWMissionary::GetFaithResist(Run.World, Run.Get(Who), FGodHandle()) : XWMissionary::GetPreach(Run.World, Run.Get(Who));
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Is")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s %s expected %.2f, got %.2f"), *Who, *Check, Want, Got)); }
		}
		else if (Check == TEXT("NestsHidden"))
		{
			// 每个巢穴都在所有文明看不见的格、离任何城 ≥ NestMinCityDistance
			TArray<FCivilizationHandle> Civs;
			Run.World.GetEntities().GetAllCivilizations(Civs);
			TArray<FCityHandle> Cities;
			Run.World.GetCities().GetAllCities(Cities);
			for (const FMonsterNest& Nest : Run.World.MonsterNests)
			{
				for (FCivilizationHandle Civ : Civs)
				{
					const FCivilizationKnowledge* K = Run.World.GetKnowledge(Civ);
					if (K && K->IsVisible(Nest.Tile)) { Run.Fail(Index, FString::Printf(TEXT("nest at tile %d is visible to some civ"), Nest.Tile)); }
				}
				for (FCityHandle H : Cities)
				{
					const FCity* City = Run.World.GetCities().Find(H);
					if (City && Run.World.GetGrid().GetDistance(City->CenterTile, Nest.Tile) < Run.World.MonsterParams.NestMinCityDistance) { Run.Fail(Index, FString::Printf(TEXT("nest at tile %d is too close to a city"), Nest.Tile)); }
				}
			}
		}
		else if (Check == TEXT("Treasury"))
		{
			// 文明国库：Civ、Yield（金币…）、Gain（比 Mark 时多了多少）
			int32 CivIndex = 0;
			S.TryGetNumberField(TEXT("Civ"), CivIndex);
			const FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I) { if (Name == GetYieldId(static_cast<EYieldType>(I))) { Yield = static_cast<EYieldType>(I); } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Civ or Yield in Treasury")); return true; }
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#Treasury%d%s"), CivIndex, *Name));
			const float Gain = XWHoldings::Get(Run.World, FHolder::Treasury(Run.CivList[CivIndex]), Yield) - (Marked ? *Marked : 0.0f);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Gain")));
			if (!FMath::IsNearlyEqual(Gain, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s since mark expected +%.2f, got +%.2f"), *Name, Want, Gain)); }
		}
		else if (Check == TEXT("Pillaged"))
		{
			// 一格的改良是不是「已破坏」
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const bool bGot = Run.World.GetMap().GetTile(TileAt(Run, S, TEXT("Tile"))).bImprovementPillaged != 0;
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("improvement pillaged expected %s, got %s"), bWant ? TEXT("yes") : TEXT("no"), bGot ? TEXT("yes") : TEXT("no"))); }
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：库存、巢穴与怪物、信仰、城与人的几项数、商路、事件、犹格、布道、国库、劫掠；认领了返回 true */
	bool RunCityCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunStockAndMonsterChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunStatGainChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunGrowthAndYogChecks(Run, Index, S, Do, Check, Who)) { return true; }
		return RunFaithAndTreasuryChecks(Run, Index, S, Do, Check, Who);
	}

	/** 地块产出、收益、包围、城墙、效果、耕作、守城；认领了返回 true */
	static bool RunTileAndSiegeChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("TileYield"))
		{
			// 一格的产出（按地图真实数据）：Tile、Yield（食物 / 生产力 / 金币 …）、Is
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I) { if (Name == GetYieldId(static_cast<EYieldType>(I))) { Yield = static_cast<EYieldType>(I); } }
			if (Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Yield: ") + Name); return true; }
			const float Have = FYieldTable::GetPlaceholder().ComputeTileYields(Run.World.GetMap(), TileAt(Run, S, TEXT("Tile"))).Get(Yield);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Is")));
			if (!FMath::IsNearlyEqual(Have, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.2f, got %.2f"), *Name, Want, Have)); }
		}
		else if (Check == TEXT("Gain"))
		{
			// 比 Mark 时多了多少神性：AtLeast / AtMost
			const FPerson* P = Run.Person(Who);
			if (!P || !Run.Marks.Contains(Who)) { Run.Fail(Index, TEXT("Mark before Gain")); return true; }
			const float Got = P->GetHeldDivinity() - Run.Marks[Who];
			double AtLeast = -TNumericLimits<double>::Max(), AtMost = TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("AtLeast"), AtLeast);
			S.TryGetNumberField(TEXT("AtMost"), AtMost);
			if (Got < AtLeast - 0.001 || Got > AtMost + 0.001) { Run.Fail(Index, FString::Printf(TEXT("%s regained %.2f, not in [%s, %s]"), *Who, Got, *FString::SanitizeFloat(AtLeast), *FString::SanitizeFloat(AtMost))); }
		}
		else if (Check == TEXT("Surrounded"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if (!City || XWCityDefense::IsSurrounded(Run.World, *City) != bWant) { Run.Fail(Index, FString::Printf(TEXT("surrounded expected %s"), bWant ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("Wall") || Check == TEXT("Siege"))
		{
			// 城墙减伤（City）/ 攻方的攻城忽视（Who），0~1，±0.001
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			float Got = 0.0f;
			if (Check == TEXT("Wall"))
			{
				const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
				if (!City) { Run.Fail(Index, TEXT("Wall city does not exist")); return true; }
				Got = XWCityDefense::GetWallReduction(Run.World, *City);
			}
			else
			{
				Got = XWCityDefense::GetSiegeIgnore(Run.World, Run.Get(Who));
			}
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s expected %.3f, got %.3f"), *Check, Want, Got)); }
		}
		else if (Check == TEXT("Effect"))
		{
			// 效果骨架在这座城上合起来的值：{"Check":"Effect","City":"甲城","Effect":"DivinityRecovery","Value":60}，±0.001；百分比叠法的效果比百分数
			// 写 "Who" 不写 "City" 就读这个人
			FString WhoText;
			FModifierTarget Target;
			if (S.TryGetStringField(TEXT("Who"), WhoText)) { Target = FModifierTarget::OfPerson(Run.Get(WhoText)); }
			else
			{
				const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
				if (!City) { Run.Fail(Index, TEXT("Effect city does not exist")); return true; }
				Target = FModifierTarget::OfCity(*City);
			}
			const FString Effect = S.GetStringField(TEXT("Effect"));
			const FModifierEffectDef* EffectDef = XWModifiers::FindEffect(FName(*Effect));
			const float Got = EffectDef && EffectDef->Stack == EModifierStack::Percent
				? XWModifiers::Get(Run.World, Target, FName(*Effect)).Percent
				: XWModifiers::Apply(Run.World, Target, FName(*Effect), 0.0f);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("Effect %s expected %.3f, got %.3f"), *Effect, Want, Got)); }
		}
		else if (Check == TEXT("WorkTile"))
		{
			// 这座城能不能派人耕这一格（船坞让水格能耕）：{"Check":"WorkTile","City":"甲城","Tile":[列,行],"Ok":true}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("WorkTile city does not exist")); return true; }
			const FString Why = XWCityYields::CheckWorkTile(*City, TileAt(Run, S, TEXT("Tile")), Run.World.GetCities(), Run.World.GetMap(), Run.World.GetGrid(),
				Run.World.CityParams, Run.World.GetDistricts());
			bool bWant = true;
			S.TryGetBoolField(TEXT("Ok"), bWant);
			if (Why.IsEmpty() != bWant) { Run.Fail(Index, FString::Printf(TEXT("WorkTile expected %s, got \"%s\""), bWant ? TEXT("workable") : TEXT("not workable"), *Why)); }
		}
		else if (Check == TEXT("Defender"))
		{
			// 这座城现在的承受守军是谁（「（空）」= 城防打空）
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("Defender city does not exist")); return true; }
			const FPersonHandle D = XWCityDefense::GetDefender(Run.World, *City);
			const FString Got = D.IsSet() ? Run.NameOf(D) : TEXT("(none)");
			const FString Want = S.GetStringField(TEXT("Is"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("defender expected '%s', got '%s'"), *Want, *Got)); }
		}
		else { return false; }
		return true;
	}

	/** 相邻、路径、属性、命中、触发器、状态层数、槽位术式；认领了返回 true */
	static bool RunSkillAndHitChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Near"))
		{
			// Who 离 Of 格正好 Distance 格
			const FPerson* P = Run.Person(Who);
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Distance")));
			const int32 Got = P && P->IsOnMap() ? Run.World.GetGrid().GetDistance(P->TileIndex, TileAt(Run, S, TEXT("Of"))) : -1;
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s distance to that tile expected %d, got %d"), *Who, Want, Got)); }
		}
		else if (Check == TEXT("Path"))
		{
			// Who 到 To 有路（不看移动力），而且不经过 Avoids
			const FPathResult Path = XWMovement::PlanPath(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("To")), /*bRespectMovementBudget*/ false);
			if (!Path.bSuccess) { Run.Fail(Index, Who + TEXT(" cannot reach that tile")); return true; }
			const int32 Avoid = TileAt(Run, S, TEXT("Avoids"));
			if (Avoid != INDEX_NONE && Path.Tiles.Contains(Avoid)) { Run.Fail(Index, Who + TEXT(" path crosses a tile it should avoid")); }
		}
		else if (Check == TEXT("Attr"))
		{
			// 有效四维（底值 + 装备 + 被动术式）±0.01
			const FPerson* P = Run.Person(Who);
			EAttribute A = EAttribute::Num;
			const FString Name = S.GetStringField(TEXT("Attr"));
			for (int32 I = 0; I < static_cast<int32>(EAttribute::Num); ++I) { if (Name == GetAttributeId(static_cast<EAttribute>(I))) { A = static_cast<EAttribute>(I); } }
			if (!P || A == EAttribute::Num) { Run.Fail(Index, TEXT("bad Attr or person is gone")); return true; }
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (!FMath::IsNearlyEqual(P->GetEffectiveAttribute(A), Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s effective %s expected %.2f, got %.2f"), *Who, *Name, Want, P->GetEffectiveAttribute(A))); }
		}
		else if (Check == TEXT("HitRatio"))
		{
			// 换算后伤害之比：Who 打 Target，来源 Source 比来源 Over（同为攻击，掷点取中值）= Ratio
			EDamageFilter Src = EDamageFilter::All, Over = EDamageFilter::All;
			XWData::FindEnumByName(S.GetStringField(TEXT("Source")), &GetDamageFilterId, Src);
			XWData::FindEnumByName(S.GetStringField(TEXT("Over")), &GetDamageFilterId, Over);
			const FPersonHandle T = Run.Get(S.GetStringField(TEXT("Target")));
			// 可选 "FromSkill"：分子那一下算作这条术式打的（只认同源的修正）
			FString FromSkill;
			S.TryGetStringField(TEXT("FromSkill"), FromSkill);
			const FCombatParams& CP = Run.World.CombatParams;
			const float A = FromSkill.IsEmpty() ? XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Src)
				: XWCombat::ComputeHit(Run.World, Run.Get(Who), T, 1.0f, false, (CP.BaseDamageRollMin + CP.BaseDamageRollMax) * 0.5f, Src, false, FName(*FromSkill));
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), T, 1.0f, false, Over);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s attacking %s / %s expected x%.3f, got x%.3f"), *Who, *S.GetStringField(TEXT("Source")), *S.GetStringField(TEXT("Over")), Want, B > 0.0f ? A / B : 0.0f)); }
		}
		else if (Check == TEXT("TriggerFired"))
		{
			// 触发器已经触发过几次：Who（挂在谁身上）、Listen（监听哪个事件）、From（可选：谁挂的）、Is
			EBattleEvent Event = EBattleEvent::Num;
			XWData::FindEnumByName(S.GetStringField(TEXT("Listen")), &GetBattleEventId, Event);
			FString From;
			S.TryGetStringField(TEXT("From"), From);
			int32 Got = -1;
			for (const FEffectInstance& E : Run.World.Effects.GetAll())
			{
				if (E.Owner == Run.Get(Who) && E.Trigger == Event && (From.IsEmpty() || E.Source == Run.Get(From))) { Got = E.FireCount; break; }
			}
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s trigger on %s fired %d times, expected %d (-1 = no such trigger)"), *Who, *S.GetStringField(TEXT("Listen")), Got, Want)); }
		}
		else if (Check == TEXT("StatusCount"))
		{
			// 身上带这个标签的效果有几份（叠加规则）：Who、Tag、Is
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag)) { ++Count; } }
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s status '%s' expected %d instances, got %d"), *Who, *Tag.ToString(), Want, Count)); }
		}
		else if (Check == TEXT("TriggerCount"))
		{
			// 身上挂着几个触发器：Who、Is
			int32 Count = 0;
			for (const FEffectInstance& E : Run.World.Effects.GetAll()) { if (E.Owner == Run.Get(Who) && E.Category == EEffectCategory::Trigger) { ++Count; } }
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Is")));
			if (Count != Want) { Run.Fail(Index, FString::Printf(TEXT("%s triggers expected %d, got %d"), *Who, Want, Count)); }
		}
		else if (Check == TEXT("SlotSkill"))
		{
			// 槽里装的是哪条：Who、Slot（1 起）、Skill（术式 Id；空 = 空槽）
			const FPerson* P = Run.Person(Who);
			const int32 Slot = static_cast<int32>(S.GetNumberField(TEXT("Slot"))) - 1;
			if (!P || Slot < 0 || Slot >= FPerson::SkillSlotCount) { Run.Fail(Index, TEXT("bad SlotSkill")); return true; }
			const FString Got = P->SkillSlots[Slot].IsNone() ? FString() : P->SkillSlots[Slot].ToString();
			const FString Want = S.GetStringField(TEXT("Skill"));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("%s slot %d expected '%s', got '%s'"), *Who, Slot + 1, *Want, *Got)); }
		}
		else { return false; }
		return true;
	}

	/** 发动率、序列、损失与预估、图纸、淡水、排产；认领了返回 true */
	static bool RunPreviewAndQueueChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("SkillChance"))
		{
			// 发动几率 = 表里的几率（范围取上限）× 投射比例：Who、Skill、Value
			const FNeutralSkillDef* D = XWNeutralSkills::FindAny(FName(*S.GetStringField(TEXT("Skill"))));
			if (!D) { Run.Fail(Index, TEXT("bad skill in SkillChance")); return true; }
			const float Got = XWCombat::GetFireChance(Run.World, Run.Get(Who), *D, /*bConsume*/ false);   // 含发动率加成
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (!FMath::IsNearlyEqual(Got, Want, 0.0001f)) { Run.Fail(Index, FString::Printf(TEXT("%s '%s' trigger chance expected %.4f, got %.4f"), *Who, *D->Name, Want, Got)); }
		}
		else if (Check == TEXT("Rank"))
		{
			// 序列：Who、Rank（中文名）
			const FPerson* P = Run.Person(Who);
			const FString Want = S.GetStringField(TEXT("Rank"));
			if (!P || Want != GetSequenceRankId(P->Rank)) { Run.Fail(Index, FString::Printf(TEXT("%s expected to be %s, got %s"), *Who, *Want, P ? GetSequenceRankName(P->Rank) : TEXT("(gone)"))); }
		}
		else if (Check == TEXT("LossVsPreview"))
		{
			// Target 比 Mark 时少掉的神性 = Who 打 Target 这几下的预览之和（九征不休）：Hits [[伤害率, 是否策略], …]
			const FPersonHandle T2 = Run.Get(S.GetStringField(TEXT("Target")));
			const FPerson* TP = Run.World.GetEntities().FindPerson(T2);
			const float* Marked = Run.Marks.Find(S.GetStringField(TEXT("Target")));
			float Want = 0.0f;
			const TArray<TSharedPtr<FJsonValue>>* Hits = nullptr;
			if (S.TryGetArrayField(TEXT("Hits"), Hits))
			{
				for (const TSharedPtr<FJsonValue>& H : *Hits)
				{
					const TArray<TSharedPtr<FJsonValue>>& Pair = H->AsArray();
					const bool bStrat = Pair.Num() > 1 && Pair[1]->AsBool();
					Want += XWCombat::PreviewHit(Run.World, Run.Get(Who), T2, static_cast<float>(Pair[0]->AsNumber()), bStrat, bStrat ? EDamageFilter::Strategy : EDamageFilter::Physical);
				}
			}
			const float Lost = (TP && Marked) ? *Marked - TP->GetHeldDivinity() : -1.0f;
			if (Want <= 0.0f || !FMath::IsNearlyEqual(Lost, Want, 0.05f)) { Run.Fail(Index, FString::Printf(TEXT("divinity dropped expected %.2f (preview), got %.2f"), Want, Lost)); }
		}
		else if (Check == TEXT("Blueprints"))
		{
			// 本文明的术式图纸数（R2）：Civ、Count
			const int32 C = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* Civ = Run.CivList.IsValidIndex(C) ? Run.World.GetEntities().FindCivilization(Run.CivList[C]) : nullptr;
			const int32 Got = Civ ? Civ->SkillBlueprints.Num() : -1;
			const int32 Want = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("blueprints expected %d, got %d"), Want, Got)); }
		}
		else if (Check == TEXT("HitVs"))
		{
			// 同一个人打两个目标的伤害之比（R3 在此防御）：Who 打 Target ÷ Who 打 Other = Ratio（掷点取中值）
			const float A = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Target"))), 1.0f, false, EDamageFilter::Physical);
			const float B = XWCombat::PreviewHit(Run.World, Run.Get(Who), Run.Get(S.GetStringField(TEXT("Other"))), 1.0f, false, EDamageFilter::Physical);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
			if (B <= 0.0f || !FMath::IsNearlyEqual(A / B, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("%s two-target ratio expected x%.3f, got %.3f / %.3f"), *Who, Want, A, B)); }
		}
		else if (Check == TEXT("FreshWater"))
		{
			// 这一格有没有淡水（R3）：Tile、Is
			const bool Got = FCityRegistry::HasFreshWaterAt(TileAt(Run, S, TEXT("Tile")), Run.World.GetMap(), Run.World.GetGrid());
			bool Want = true;
			S.TryGetBoolField(TEXT("Is"), Want);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("fresh water expected %s, got %s"), Want ? TEXT("yes") : TEXT("no"), Got ? TEXT("yes") : TEXT("no"))); }
		}
		else if (Check == TEXT("QueueProgressRatio"))
		{
			// 队首这一项已投入的生产力 ÷ Mark 时这座城的生产力（R3 相邻建区域加速）：City、Ratio
			const FString CityName = S.GetStringField(TEXT("City"));
			const FCityHandle* CityH = Run.Cities.Find(CityName);
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float* Marked = Run.Marks.Find(FString::Printf(TEXT("#CityYield%s%s"), *CityName, GetYieldId(EYieldType::Production)));
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Ratio")));
			const float Got = (C && C->ProductionQueue.Num() > 0 && Marked && *Marked > 0.0f) ? C->ProductionQueue[0].AccumulatedProduction / *Marked : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("'%s' queue head input / production expected x%.3f, got x%.3f"), *CityName, Want, Got)); }
		}
		else if (Check == TEXT("QueueCost"))
		{
			// 城生产队列最后一项的生产力成本 ±0.01：City、Value
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FCity* C = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			const float Got = (C && C->ProductionQueue.Num() > 0) ? C->ProductionQueue.Last().ProductionCost : -1.0f;
			if (!FMath::IsNearlyEqual(Got, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("queue tail cost expected %.2f, got %.2f"), Want, Got)); }
		}
		else { return false; }
		return true;
	}

	/** 移动力、理性容量与守恒、神性；认领了返回 true */
	static bool RunReasonChecks(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Check == TEXT("Movement"))
		{
			// 剩余移动力 ±0.01：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (!P || !FMath::IsNearlyEqual(P->MovementLeft, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s movement expected %.2f, got %.2f"), *Who, Want, P ? P->MovementLeft : -1.0f)); }
		}
		else if (Check == TEXT("Capacity"))
		{
			// 理性容量 ±0.01：Who、Value
			const FPerson* P = Run.Person(Who);
			const float Want = static_cast<float>(S.GetNumberField(TEXT("Value")));
			if (!P || !FMath::IsNearlyEqual(P->ReasonCapacity, Want, 0.01f)) { Run.Fail(Index, FString::Printf(TEXT("%s reason capacity expected %.2f, got %.2f"), *Who, Want, P ? P->ReasonCapacity : -1.0f)); }
		}
		else if (Check == TEXT("Conservation"))
		{
			// 理性守恒误差 < 0.01
			const float Error = Run.World.GetReasonPool().AuditConservation(Run.World.GetEntities(), &Run.World.GetGods(), &Run.World.Items);
			if (Error >= 0.01f) { Run.Fail(Index, FString::Printf(TEXT("reason conservation error %.4f"), Error)); }
		}
		else if (Check == TEXT("Divinity"))
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" is already gone")); return true; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float D = P->GetHeldDivinity();
			bool bFlag = false;
			if (S.TryGetBoolField(TEXT("BelowMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AboveMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Above = Run.Marks[Who]; }
			if (S.TryGetBoolField(TEXT("AtMark"), bFlag) && bFlag && Run.Marks.Contains(Who)) { Below = Run.Marks[Who] + 0.01; Above = Run.Marks[Who] - 0.01; }   // 和记下的一样
			if (!(D < Below && D > Above)) { Run.Fail(Index, FString::Printf(TEXT("%s divinity %.2f not in (%s, %s)"), *Who, D, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：格子产出、包围与城墙、效果、劳作格、守城的人、距离与路径、属性、命中、触发、术式槽、蓝图、淡水、生产队列、移动、守恒、神性；认领了返回 true */
	bool RunCombatCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunTileAndSiegeChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunSkillAndHitChecks(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunPreviewAndQueueChecks(Run, Index, S, Do, Check, Who)) { return true; }
		return RunReasonChecks(Run, Index, S, Do, Check, Who);
	}
}
