// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试（ER-6-11d d2，用户 2026-09-29 定甲）：`Content/XW/Data/Scenarios/*.json`，一个文件一个场景。
// 一小块铺平的地图 + 写死的人 + 一串动作与检查，对不上就报是哪个场景的第几步。加场景不用重新编译。
// 格式见规格 12「场景测试」。

#include "Misc/AutomationTest.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"

#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "MapGen/MapGenerator.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/XWWorld.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace XWScenario
{
	struct FRun
	{
		FXWWorld World;
		TMap<FString, FPersonHandle> People;   // 场景里的 Id → 人
		TArray<FString> Errors;
		FString Name;
		FRunReport LastCast;   // 上一次 Cast 的执行报告

		void Fail(int32 Step, const FString& Why) { Errors.Add(FString::Printf(TEXT("「%s」第 %d 步：%s"), *Name, Step + 1, *Why)); }

		FPersonHandle Get(const FString& Id) const { const FPersonHandle* H = People.Find(Id); return H ? *H : FPersonHandle(); }
		FPerson* Person(const FString& Id) { return World.GetEntities().FindPerson(Get(Id)); }
		FString NameOf(FPersonHandle H) const
		{
			for (const TPair<FString, FPersonHandle>& P : People) { if (P.Value == H) { return P.Key; } }
			return TEXT("?");
		}
	};

	bool FindAttackResult(const FString& Text, EAttackResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoAttacker"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NoAttacksLeft"),
			TEXT("NoTarget"), TEXT("NotHostile"), TEXT("OutOfRange"), TEXT("CliffBlocked"), TEXT("NotYourTurn") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EAttackResult::Num, "EAttackResult 名字表要跟枚举一起改");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = (EAttackResult)I; return true; } }
		return false;
	}

	bool FindFallenResult(const FString& Text, EFallenActionResult& Out)
	{
		static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoActor"), TEXT("NotOnMap"), TEXT("ActorDown"), TEXT("NoAttacksLeft"), TEXT("NoFallen"),
			TEXT("NotDowned"), TEXT("NotSameTile"), TEXT("NotHostile"), TEXT("NotFriendly"), TEXT("NoCity"), TEXT("NotEnoughAppeasement"), TEXT("NotYourTurn") };
		static_assert(UE_ARRAY_COUNT(Names) == (int32)EFallenActionResult::Num, "EFallenActionResult 名字表要跟枚举一起改");
		for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I) { if (Text == Names[I]) { Out = (EFallenActionResult)I; return true; } }
		return false;
	}

	/** 造世界：生成一张小图、按场景的文明数与人数生成人，然后整张图铺成同一层的草原平地，再把人摆好 */
	bool Build(FRun& Run, const FJsonObject& Json)
	{
		const TArray<TSharedPtr<FJsonValue>>* PeopleJson = nullptr;
		if (!Json.TryGetArrayField(TEXT("People"), PeopleJson)) { Run.Errors.Add(Run.Name + TEXT("：没有 People")); return false; }

		int32 CivCount = 2;
		Json.TryGetNumberField(TEXT("Civs"), CivCount);
		TArray<int32> PerCiv;
		PerCiv.SetNumZeroed(FMath::Max(CivCount, 1));
		for (const TSharedPtr<FJsonValue>& V : *PeopleJson)
		{
			const int32 C = (int32)V->AsObject()->GetNumberField(TEXT("Civ"));
			if (!PerCiv.IsValidIndex(C)) { Run.Errors.Add(FString::Printf(TEXT("%s：Civ %d 超出 Civs"), *Run.Name, C)); return false; }
			++PerCiv[C];
		}
		int32 MaxPerCiv = 1;
		for (int32 N : PerCiv) { MaxPerCiv = FMath::Max(MaxPerCiv, N); }

		FMapGenParams Params;
		Params.Seed = 20260929;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = FMath::Max(CivCount, 2);
		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		Run.World.InitializeFromGeneration(Context, MaxPerCiv);
		Run.World.StartGame();

		// 铺平：整张图草原平地、第 1 层、没有坡与地貌
		FWorldMap& Map = Run.World.GetMapMutable();
		FTileTerrace Flat;
		Flat.Tier = 1;
		for (int32 T = 0; T < Map.GetTileCount(); ++T)
		{
			Map.SetTerrain(T, ETerrainType::Grassland);
			Map.SetElevation(T, EElevationType::Flat);
			Map.SetFeature(T, EFeatureType::None);
			Map.SetTerrace(T, Flat);
		}

		// 生成的人按文明分组，全部先撤下地图
		TArray<FCivilizationHandle> Civs;
		Run.World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
		TMap<FCivilizationHandle, TArray<FPersonHandle>> ByCiv;
		TArray<FPersonHandle> All;
		Run.World.GetEntities().ForEachPerson([&ByCiv, &All](FPersonHandle H, const FPerson& P)
		{
			if (P.Civilization.IsSet()) { ByCiv.FindOrAdd(P.Civilization).Add(H); All.Add(H); }
		});
		for (FPersonHandle H : All) { Run.World.TakePersonOffMap(H); }

		TArray<int32> Used;
		Used.SetNumZeroed(Civs.Num());
		TSet<FPersonHandle> Taken;
		for (const TSharedPtr<FJsonValue>& V : *PeopleJson)
		{
			const FJsonObject& O = *V->AsObject();
			const FString Id = O.GetStringField(TEXT("Id"));
			const int32 C = (int32)O.GetNumberField(TEXT("Civ"));
			const TArray<FPersonHandle>* Pool = Civs.IsValidIndex(C) ? ByCiv.Find(Civs[C]) : nullptr;
			if (!Pool || !Pool->IsValidIndex(Used[C])) { Run.Errors.Add(FString::Printf(TEXT("%s：文明 %d 生成的人不够（要第 %d 个）"), *Run.Name, C, Used[C] + 1)); return false; }
			const FPersonHandle H = (*Pool)[Used[C]++];
			Taken.Add(H);
			Run.People.Add(Id, H);

			FPerson& P = *Run.World.GetEntities().FindPerson(H);
			P.Name = Id;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { P.EquipBonus[A] = 0.0f; }
			const TSharedPtr<FJsonObject>* Attr = nullptr;
			if (O.TryGetObjectField(TEXT("Attr"), Attr))
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if ((*Attr)->TryGetNumberField(GetAttributeName((EAttribute)A), Value)) { P.Attributes.Values[A] = (float)Value; }
				}
			}
			double Divinity = 50.0;
			O.TryGetNumberField(TEXT("Divinity"), Divinity);
			P.BoundReason = (float)Divinity;
			P.WoundedTroops = 0.0f;
			P.bIncapacitated = false;
			P.DownedTurn = INDEX_NONE;
			P.LastEngagedTurn = INDEX_NONE;
			bool bRogue = false;
			O.TryGetBoolField(TEXT("Rogue"), bRogue);
			P.bRogue = bRogue;
			P.AttacksLeft = Run.World.CombatParams.AttacksPerTurn;
			P.MovementLeft = P.MaxMovement;

			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			if (!O.TryGetArrayField(TEXT("Tile"), Tile) || Tile->Num() != 2) { Run.Errors.Add(Run.Name + TEXT("：") + Id + TEXT(" 的 Tile 要写 [列, 行]")); return false; }
			const int32 Index = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			if (!Run.World.PlacePersonAt(H, Index)) { Run.Errors.Add(Run.Name + TEXT("：") + Id + TEXT(" 放不上去")); return false; }
		}
		for (FPersonHandle H : All) { if (!Taken.Contains(H)) { Run.World.KillPerson(H); } }
		return true;
	}

	int32 TileOf(FRun& Run, const FString& Id) { const FPerson* P = Run.Person(Id); return P ? P->TileIndex : INDEX_NONE; }

	void RunStep(FRun& Run, int32 Index, const FJsonObject& S)
	{
		FString Do, Check;
		S.TryGetStringField(TEXT("Do"), Do);
		S.TryGetStringField(TEXT("Check"), Check);
		const FString Who = S.HasField(TEXT("Who")) ? S.GetStringField(TEXT("Who")) : FString();
		if (!Who.IsEmpty() && !Run.Get(Who).IsSet()) { Run.Fail(Index, FString::Printf(TEXT("没有「%s」这个人"), *Who)); return; }

		if (Do == TEXT("Attack"))
		{
			const FString Target = S.GetStringField(TEXT("Target"));
			const EAttackResult Got = XWCombat::Attack(Run.World, Run.Get(Who), TileOf(Run, Target));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect 写的不是攻击结果：") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s 打 %s：想要「%s」，实际「%s」"), *Who, *Target, XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
		}
		else if (Do == TEXT("Execute") || Do == TEXT("Rescue"))
		{
			const FString Target = S.GetStringField(TEXT("Target"));
			const EFallenActionResult Got = Do == TEXT("Execute")
				? XWCombat::ExecuteFallen(Run.World, Run.Get(Who), Run.Get(Target))
				: XWCombat::RescueFallen(Run.World, Run.Get(Who), Run.Get(Target));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EFallenActionResult WantResult;
			if (!FindFallenResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect 写的不是处决 / 救助结果：") + Want); return; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s %s %s：想要「%s」，实际「%s」"), *Who, *Do, *Target, XWCombat::GetFallenActionResultName(WantResult), XWCombat::GetFallenActionResultName(Got))); }
		}
		else if (Do == TEXT("Pass"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWBattle::Pass(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 空过：想要%s"), *Who, bWant ? TEXT("成功") : TEXT("被拒"))); }
		}
		else if (Do == TEXT("Move"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			S.TryGetArrayField(TEXT("Tile"), Tile);
			const int32 To = Run.World.GetGrid().ToIndex(FHexOffset((int32)(*Tile)[0]->AsNumber(), (int32)(*Tile)[1]->AsNumber()));
			Run.World.MovePersonTo(Run.Get(Who), To);
		}
		else if (Do == TEXT("Hurt"))
		{
			XWCombat::ApplyDamage(*Run.Person(Who), (float)S.GetNumberField(TEXT("Amount")), Run.World.CombatParams);
		}
		else if (Do == TEXT("Cast"))
		{
			// 直接跑一条术式的指令（不掷几率、不看距离——那是发动层 d2-d 的事）
			const FString SkillText = S.GetStringField(TEXT("Skill"));
			const FNeutralSkillDef* Skill = XWNeutralSkills::Find(FName(*SkillText));
			if (!Skill) { for (const FNeutralSkillDef& D : XWNeutralSkills::GetAll()) { if (D.Name == SkillText) { Skill = &D; break; } } }
			const FSkillEffectDef* Def = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("找不到术式或它的效果：") + SkillText); return; }
			FEffectContext Ctx;
			Ctx.World = &Run.World;
			Ctx.Effects = &Run.World.Effects;
			Ctx.Params = &Run.World.CombatParams;
			Ctx.Caster = Run.Get(Who);
			const TArray<TSharedPtr<FJsonValue>>* Targets = nullptr;
			if (S.TryGetArrayField(TEXT("Targets"), Targets))
			{
				for (const TSharedPtr<FJsonValue>& V : *Targets) { Ctx.ChosenTargets.Add(Run.Get(V->AsString())); }
			}
			FString AttackTarget;
			if (S.TryGetStringField(TEXT("AttackTarget"), AttackTarget)) { Ctx.AttackTarget = Run.Get(AttackTarget); }
			Run.LastCast = XWEffectExec::Run(Def->Ops, Ctx);
		}
		else if (Do == TEXT("SaveLoad"))
		{
			// 存档读回：写进内存、清掉术式状态、再读回来
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			if (!Run.World.SerializeState(Writer)) { Run.Fail(Index, TEXT("存档失败")); return; }
			Run.World.Effects.Reset();
			FMemoryReader Reader(Bytes);
			if (!Run.World.SerializeState(Reader) || Reader.IsError()) { Run.Fail(Index, TEXT("读档失败")); }
		}
		else if (Do == TEXT("EndTurn"))
		{
			int32 Times = 1;
			S.TryGetNumberField(TEXT("Times"), Times);
			for (int32 I = 0; I < Times; ++I) { Run.World.AdvanceTurn(); }
		}
		else if (Check == TEXT("Queue"))
		{
			// 这个人所在区域的出手队列与正轮到的人
			const int32 Z = XWBattle::FindZoneOf(Run.World, Run.Get(S.GetStringField(TEXT("Of"))));
			if (Z == INDEX_NONE) { Run.Fail(Index, S.GetStringField(TEXT("Of")) + TEXT(" 不在任何战斗区域里")); return; }
			const FBattleZone& Zone = Run.World.BattleZones[Z];
			FString Actual;
			for (FPersonHandle H : Zone.Order) { Actual += (Actual.IsEmpty() ? TEXT("") : TEXT(" ")) + Run.NameOf(H); }
			const TArray<TSharedPtr<FJsonValue>>* Order = nullptr;
			if (S.TryGetArrayField(TEXT("Order"), Order))
			{
				FString Want;
				for (const TSharedPtr<FJsonValue>& V : *Order) { Want += (Want.IsEmpty() ? TEXT("") : TEXT(" ")) + V->AsString(); }
				if (Want != Actual) { Run.Fail(Index, FString::Printf(TEXT("队列想要「%s」，实际「%s」"), *Want, *Actual)); }
			}
			FString Current;
			if (S.TryGetStringField(TEXT("Current"), Current))
			{
				const FPersonHandle Now = XWBattle::GetCurrentActor(Run.World, Z);
				const FString Got = Now.IsSet() ? Run.NameOf(Now) : TEXT("（走完了）");
				if (Got != Current) { Run.Fail(Index, FString::Printf(TEXT("正轮到想要「%s」，实际「%s」（队列 %s）"), *Current, *Got, *Actual)); }
			}
		}
		else if (Check == TEXT("Zones"))
		{
			const int32 Want = (int32)S.GetNumberField(TEXT("Count"));
			if (Run.World.BattleZones.Num() != Want) { Run.Fail(Index, FString::Printf(TEXT("战斗区域想要 %d 个，实际 %d 个"), Want, Run.World.BattleZones.Num())); }
		}
		else if (Check == TEXT("Downed") || Check == TEXT("Dead") || Check == TEXT("Rogue") || Check == TEXT("OnMap"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			const FPerson* P = Run.Person(Who);
			const bool bGot = Check == TEXT("Dead") ? P == nullptr
				: !P ? false
				: Check == TEXT("Downed") ? P->IsIncapacitated()
				: Check == TEXT("Rogue") ? P->bRogue
				: P->IsOnMap();
			if (bGot != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s %s 想要 %s，实际 %s"), *Who, *Check, bWant ? TEXT("是") : TEXT("否"), bGot ? TEXT("是") : TEXT("否"))); }
		}
		else if (Check == TEXT("Status"))
		{
			// 身上有没有带这个标签（状态名，或修改属性时的属性名）的效果；Turns = 剩余回合
			const FName Tag(*S.GetStringField(TEXT("Tag")));
			const FEffectInstance* Found = nullptr;
			for (const FEffectInstance& E : Run.World.Effects.GetAll())
			{
				if (E.Owner == Run.Get(Who) && E.Tags.Contains(Tag)) { Found = &E; break; }
			}
			bool bWant = true;
			S.TryGetBoolField(TEXT("Is"), bWant);
			if ((Found != nullptr) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」想要%s，实际%s"), *Who, *Tag.ToString(), bWant ? TEXT("有") : TEXT("没有"), Found ? TEXT("有") : TEXT("没有"))); return; }
			int32 Turns = 0;
			if (Found && S.TryGetNumberField(TEXT("Turns"), Turns) && Found->RemainingRounds != Turns)
			{
				Run.Fail(Index, FString::Printf(TEXT("%s 身上「%s」剩余回合想要 %d，实际 %d"), *Who, *Tag.ToString(), Turns, Found->RemainingRounds));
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
					Run.Fail(Index, FString::Printf(TEXT("执行报告 %s 想要 %d，实际 %d（%s）"), *Want.Key, Value, Want.Value, *Run.LastCast.ToString()));
				}
			}
		}
		else if (Check == TEXT("Divinity"))
		{
			const FPerson* P = Run.Person(Who);
			if (!P) { Run.Fail(Index, Who + TEXT(" 已经不在了")); return; }
			double Below = TNumericLimits<double>::Max(), Above = -TNumericLimits<double>::Max();
			S.TryGetNumberField(TEXT("Below"), Below);
			S.TryGetNumberField(TEXT("Above"), Above);
			const float D = P->GetHeldDivinity();
			if (!(D < Below && D > Above)) { Run.Fail(Index, FString::Printf(TEXT("%s 神性 %.2f 不在 (%s, %s) 里"), *Who, D, *FString::SanitizeFloat(Above), *FString::SanitizeFloat(Below))); }
		}
		else
		{
			Run.Fail(Index, TEXT("不认识的步骤（Do / Check 写错了？）"));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreScenariosTest,
	"XW.Core.Scenarios",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreScenariosTest::RunTest(const FString& Parameters)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(XWData::GetDataDir() / TEXT("Scenarios") / TEXT("*.json")), true, false);
	Files.Sort();
	TestTrue(TEXT("★★ 至少要有一个场景文件（Content/XW/Data/Scenarios/*.json）"), Files.Num() > 0);

	int32 Steps = 0;
	for (const FString& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		TArray<FString> LoadErrors;
		if (!XWData::LoadJson(TEXT("Scenarios") / File, Json, LoadErrors))
		{
			for (const FString& E : LoadErrors) { AddError(E); }
			continue;
		}

		XWScenario::FRun Run;
		Run.Name = Json->HasField(TEXT("Name")) ? Json->GetStringField(TEXT("Name")) : File;
		if (XWScenario::Build(Run, *Json))
		{
			const TArray<TSharedPtr<FJsonValue>>* StepsJson = nullptr;
			if (Json->TryGetArrayField(TEXT("Steps"), StepsJson))
			{
				for (int32 I = 0; I < StepsJson->Num(); ++I)
				{
					XWScenario::RunStep(Run, I, *(*StepsJson)[I]->AsObject());
					++Steps;
				}
			}
		}
		for (const FString& E : Run.Errors) { AddError(E); }
		AddInfo(FString::Printf(TEXT("〔场景〕%s：%s"), *Run.Name, Run.Errors.Num() == 0 ? TEXT("通过") : TEXT("有错")));
	}
	AddInfo(FString::Printf(TEXT("〔场景〕共 %d 个文件、%d 步"), Files.Num(), Steps));
	return true;
}
