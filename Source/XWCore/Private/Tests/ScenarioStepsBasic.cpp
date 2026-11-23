// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景步骤：RunStep 原有的基础动作——出手与术式、摆城摆楼与装备、地形与过回合等（从 RunStep 的 else if 链按段拆出，顺序不变）。

#include "Tests/ScenarioRunner.h"
#include "Movement/MovementRules.h"
#include "World/Adam.h"
#include "World/Governor.h"
#include "World/CityYields.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/Stances.h"
#include "Dom/JsonObject.h"
#include "Core/XWData.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "Entity/BuildingTypes.h"
#include "World/ProductionQueue.h"
#include "World/LandmarkTypes.h"
#include "World/CivilizationBirth.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Improving.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Crafting.h"
#include "World/AppeasementTypes.h"
#include "World/Exploration.h"
#include "Entity/DistrictTypes.h"
#include "World/TradeRoutes.h"
#include "World/CityGrowth.h"
#include "World/Items.h"
#include "World/EquipmentTypes.h"
#include "World/Equipping.h"
#include "World/SkillSlots.h"
#include "World/SignatureSkills.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "World/YieldTypes.h"
#include "World/ImprovementTypes.h"
#include "Entity/CivilizationTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/WorldMovement.h"
#include "World/YogStart.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "World/Sequence.h"

namespace XWScenario
{
	/** 攻击、处决与救人、攻城、过城、让路；认领了返回 true */
	static bool RunAttackSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Attack"))
		{
			// 一次出手：Target = 普攻打谁（不写 = 只放主动）；SkillTargets = 术式目标预填
			FString Target;
			S.TryGetStringField(TEXT("Target"), Target);
			XWCombat::FActOrder Order;
			if (!Target.IsEmpty()) { Order.AttackTile = TileOf(Run, Target); }
			if (S.HasField(TEXT("TargetTile"))) { Order.AttackTile = TileAt(Run, S, TEXT("TargetTile")); }   // 打格子（市中心 = 打城）
			const TArray<TSharedPtr<FJsonValue>>* SkillTargets = nullptr;
			if (S.TryGetArrayField(TEXT("SkillTargets"), SkillTargets))
			{
				for (const TSharedPtr<FJsonValue>& V : *SkillTargets) { Order.SkillTiles.Add(TileOf(Run, V->AsString())); }
			}
			const EAttackResult Got = XWCombat::Act(Run.World, Run.Get(Who), Order, &Run.LastAct);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an attack result: ") + Want); return true; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s attacks %s: expected '%s', got '%s'"), *Who, *Target, XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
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
			if (!FindFallenResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an execute / rescue result: ") + Want); return true; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("%s %s %s: expected '%s', got '%s'"), *Who, *Do, *Target, XWCombat::GetFallenActionResultName(WantResult), XWCombat::GetFallenActionResultName(Got))); }
		}
		else if (Do == TEXT("CityAttack"))
		{
			// 城出手：City、Target / TargetTile、SkillTargets、Expect
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City) { Run.Fail(Index, TEXT("CityAttack city does not exist")); return true; }
			XWCombat::FActOrder Order;
			Order.AsCity = *City;
			FString Target;
			if (S.TryGetStringField(TEXT("Target"), Target)) { Order.AttackTile = TileOf(Run, Target); }
			if (S.HasField(TEXT("TargetTile"))) { Order.AttackTile = TileAt(Run, S, TEXT("TargetTile")); }
			const EAttackResult Got = XWCombat::Act(Run.World, XWCityDefense::GetShooter(Run.World, *City), Order, &Run.LastAct);
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			EAttackResult WantResult;
			if (!FindAttackResult(Want, WantResult)) { Run.Fail(Index, TEXT("Expect is not an attack result: ") + Want); return true; }
			if (Got != WantResult) { Run.Fail(Index, FString::Printf(TEXT("city strike: expected '%s', got '%s'"), XWCombat::GetAttackResultName(WantResult), XWCombat::GetAttackResultName(Got))); }
		}
		else if (Do == TEXT("PassCity"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			if (!City || !XWBattle::PassCity(Run.World, *City)) { Run.Fail(Index, TEXT("city pass failed (not its turn?)")); }
		}
		else if (Do == TEXT("Pass"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWBattle::Pass(Run.World, Run.Get(Who)) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s pass: expected %s"), *Who, bWant ? TEXT("success") : TEXT("refused"))); }
		}
		else { return false; }
		return true;
	}

	/** 移动、受伤、施术、进出城、熟手；认领了返回 true */
	static bool RunMoveAndCastSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Move"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Tile = nullptr;
			S.TryGetArrayField(TEXT("Tile"), Tile);
			const int32 To = Run.World.GetGrid().ToIndex(FHexOffset(static_cast<int32>((*Tile)[0]->AsNumber()), static_cast<int32>((*Tile)[1]->AsNumber())));
			XWMovement::MovePersonTo(Run.World, Run.Get(Who), To);
		}
		else if (Do == TEXT("Hurt"))
		{
			if (XWCombat::ApplyDamage(*Run.Person(Who), static_cast<float>(S.GetNumberField(TEXT("Amount"))), Run.World.CombatParams)) { XWAdam::TryRescueHero(Run.World, Run.Get(Who)); }   // 同交战里打倒的那一处：主角要倒下时亚当救一次
			XWMonsters::ResolveDeaths(Run.World);   // 怪物扣空当场死（没有击杀者，不掉）
		}
		else if (Do == TEXT("Cast"))
		{
			// 直接跑一条术式的指令（不掷几率、不看距离——那是发动层的事）
			const FString SkillText = S.GetStringField(TEXT("Skill"));
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(FName(*SkillText));   // 写术式 Id
			const FSkillEffectDef* Def = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
			if (!Def) { Run.Fail(Index, TEXT("skill or its effect not found: ") + SkillText); return true; }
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
			Ctx.SkillId = Skill->Id;
			if (Skill->Range != INDEX_NONE) { Ctx.SkillRange = Skill->Range; }   // 随机挑人等按术式距离
			bool bAsPursuit = false;   // 当成追击打出（援护拦追击）
			if (S.TryGetBoolField(TEXT("AsPursuit"), bAsPursuit) && bAsPursuit) { Ctx.HitSource = EDamageFilter::PursuitSkill; }
			Run.LastCast = XWEffectExec::Run(Def->Ops, Ctx);
			XWCombat::FlushHits(Run.World);
		}
		else if (Do == TEXT("Leave") || Do == TEXT("Enter"))
		{
			const ECityPassResult Got = Do == TEXT("Leave") ? XWMovement::LeaveCity(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) : XWMovement::EnterCity(Run.World, Run.Get(Who));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("Incapacitated"), TEXT("NotInCity"), TEXT("NotOnMap"), TEXT("NotAtOwnCity"), TEXT("CenterFull"), TEXT("BadTile") };
			static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(ECityPassResult::Num), "ECityPassResult name table must change together with the enum");
			if (Want != Names[static_cast<int32>(Got)]) { Run.Fail(Index, FString::Printf(TEXT("%s %s: expected %s, got %s (%s)"), *Who, *Do, *Want, Names[static_cast<int32>(Got)], GetCityPassResultName(Got))); }
		}
		else if (Do == TEXT("Proficiency"))
		{
			// 技艺熟练度加多少：{"Do":"Proficiency","Who":"甲民","Craft":"Craft.Smithing","Add":10}
			int32 Add = 1;
			S.TryGetNumberField(TEXT("Add"), Add);
			if (!XWInterests::AddProficiency(Run.World, Run.Get(Who), FName(*S.GetStringField(TEXT("Craft"))), Add)) { Run.Fail(Index, Who + TEXT(" proficiency not added")); }
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：出手、处决与救援、城出手、让过、走动、受伤、术式、进出区域、熟练度；认领了返回 true */
	bool RunCombatActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunAttackSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunMoveAndCastSteps(Run, Index, S, Do, Check, Who);
	}

	/** 放人、拆城、改良、给安抚物、建楼、排产；认领了返回 true */
	static bool RunPlaceAndBuildSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Place"))
		{
			bool bWant = true;
			S.TryGetBoolField(TEXT("Expect"), bWant);
			if (XWMovement::PlacePersonAt(Run.World, Run.Get(Who), TileAt(Run, S, TEXT("Tile"))) != bWant) { Run.Fail(Index, FString::Printf(TEXT("%s teleport: expected %s"), *Who, bWant ? TEXT("success") : TEXT("refused"))); }
		}
		else if (Do == TEXT("Raze"))
		{
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("Capital"), TEXT("NotJustCaptured") };
			static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(XWCityDefense::ERazeResult::Num), "ERazeResult name table must change together with the enum");
			const XWCityDefense::ERazeResult Got = City ? XWCityDefense::Raze(Run.World, *City) : XWCityDefense::ERazeResult::NoCity;
			if (Want != Names[static_cast<int32>(Got)]) { Run.Fail(Index, FString::Printf(TEXT("destroy: expected %s, got %s"), *Want, Names[static_cast<int32>(Got)])); }
		}
		else if (Do == TEXT("Improve"))
		{
			// 摆一个建好的改良：{"Do":"Improve","Tile":[列,行],"Improvement":"Farm"}
			const FImprovementId Id = XWImprovements::FindId(FName(*S.GetStringField(TEXT("Improvement"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("no such improvement")); return true; }
			Run.World.GetMapMutable().SetImprovement(TileAt(Run, S, TEXT("Tile")), Id);
		}
		else if (Do == TEXT("GiveAppeasement"))
		{
			// 往首都库塞一件安抚物：{"Do":"GiveAppeasement","Civ":0,"Kind":"风絮","Tier":"普通","Id":"甲件"}
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCityHandle Capital = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetCities().GetCapitalOf(Run.CivList[CivIndex]) : FCityHandle();
			const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(FName(*S.GetStringField(TEXT("Kind"))));
			EAppeasementTier Tier = EAppeasementTier::Common;
			FString TierText;
			if (S.TryGetStringField(TEXT("Tier"), TierText) && !XWData::FindEnumByName(TierText, &GetAppeasementTierId, Tier)) { Run.Fail(Index, TEXT("bad grade")); return true; }
			if (!Capital.IsSet() || !Kind) { Run.Fail(Index, TEXT("bad civ or kind in GiveAppeasement")); return true; }
			FItemInstance Item = XWAppeasement::MakeAtTier(Kind->Id, Tier);
			Item.StoredReason = Run.World.GetReasonPool().Withdraw(Item.StoredReason);
			Run.Items.Add(S.GetStringField(TEXT("Id")), XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::InCity(Capital)));
		}
		else if (Do == TEXT("Building"))
		{
			// 直接在城里摆一栋楼（一格一栋；不查放置规则，查规则用指令 EnqueueBuilding 的 DryRun）：{"Do":"Building","City":"甲城","Building":"Barracks"}
			// 写了 "Tile":[列,行] 的放在那格（划给这座城）；没写的自己挑一格空地；这条线已经有了就原地换成这一级
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FName Id(*S.GetStringField(TEXT("Building")));
			const int32 BT = S.HasField(TEXT("Tile")) ? TileAt(Run, S, TEXT("Tile")) : INDEX_NONE;
			if (!City || !PutBuilding(Run, *City, Id, BT)) { Run.Fail(Index, TEXT("building cannot be built")); }
		}
		else if (Do == TEXT("Enqueue"))
		{
			// 把一栋楼排进城的生产队列（走 `XWProduction::Enqueue`）：{"Do":"Enqueue","City":"甲城","Building":"Shrine"}
			// 格：写了 "Tile" 用它（划给这座城）；没写、这条线已有就是那格（升级）；都没有就自己挑一格空地
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			const FBuildingDef* Def = XWBuilding::Find(FName(*S.GetStringField(TEXT("Building"))));
			EProductionResult Got = EProductionResult::InvalidCity;
			if (City && Def)
			{
				int32 ET = INDEX_NONE;
				if (S.HasField(TEXT("Tile"))) { ET = TileAt(Run, S, TEXT("Tile")); Run.World.GetCities().ClaimTile(*City, ET); }
				else if (const FDistrict* D = Run.World.GetDistricts().Find(Run.World.GetDistricts().FindLine(*City, Def->Line))) { ET = D->TileIndex; }
				else { ET = FreeBuildingTile(Run, *City); }
				Got = XWProduction::Enqueue(*City, XWProduction::MakeBuildingItem(Def->Id, ET), Run.World.GetCities(), Run.World.GetDistricts(),
					Run.World.GetMap(), Run.World.GetGrid(), Run.World.DistrictParams, Run.World.GetEntities(), Run.World.GetTrees());
				if (Got == EProductionResult::Ok) { XWCityYields::ReassignCitizensNow(Run.World, *City); }   // 同指令层：在建占格，耕着这一格的人当场收回、改派
			}
			if (Got != EProductionResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("cannot enqueue (result %d)"), static_cast<int32>(Got))); }
		}
		else { return false; }
		return true;
	}

	/** 神迹、品级、杀人、打造检查；认领了返回 true */
	static bool RunLandmarkAndCraftSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Landmark"))
		{
			// 在一格放神迹（远古收尾盘点 R3）：{"Do":"Landmark","Tile":[列,行],"Id":"NW.StillSea"}
			// 可选 "Skills":["Skill.200003",…]：这个神迹建图分到的 S / A（通关时发，玩家介入 B-g）
			const FLandmarkId Id = XWLandmarks::FindId(FName(*S.GetStringField(TEXT("Id"))));
			if (!Id.IsValid()) { Run.Fail(Index, TEXT("no such wonder: ") + S.GetStringField(TEXT("Id"))); return true; }
			const int32 LandmarkTile = TileAt(Run, S, TEXT("Tile"));
			Run.World.GetMapMutable().SetLandmark(LandmarkTile, Id);
			const TArray<TSharedPtr<FJsonValue>>* SkillList = nullptr;
			if (S.TryGetArrayField(TEXT("Skills"), SkillList))
			{
				const FName DefId(*S.GetStringField(TEXT("Id")));
				TArray<FLandmarkInstance>& Instances = Run.World.GetGenResultMutable().Landmarks;
				FLandmarkInstance* Inst = Instances.FindByPredicate([DefId](const FLandmarkInstance& I) { return I.DefId == DefId; });
				if (!Inst) { Inst = &Instances.AddDefaulted_GetRef(); Inst->DefId = DefId; Inst->Tiles.Add(LandmarkTile); }
				Inst->RewardSkills.Reset();
				for (const TSharedPtr<FJsonValue>& V : *SkillList) { Inst->RewardSkills.Add(FName(*V->AsString())); }
			}
		}
		else if (Do == TEXT("Tier"))
		{
			// 改一格的高度层（相邻加成的断崖判定）：{"Do":"Tier","Tile":[列,行],"Tier":3}；改完全部区域的相邻加成重算
			const int32 TT = TileAt(Run, S, TEXT("Tile"));
			FTileTerrace Terrace = Run.World.GetMap().GetTerrace(TT);
			Terrace.Tier = static_cast<int8>(S.GetNumberField(TEXT("Tier")));
			Run.World.GetMapMutable().SetTerrace(TT, Terrace);
		}
		else if (Do == TEXT("Kill"))
		{
			// 直接让一个人死：{"Do":"Kill","Who":"甲"}
			if (!Run.World.KillPerson(Run.Get(Who))) { Run.Fail(Index, Who + TEXT(" cannot be killed")); }
		}
		else if (Do == TEXT("CraftCheck"))
		{
			// 打造单检查：{"Do":"CraftCheck","City":"甲城","Line":"Smithing","Equipment":"Dagger","Appeasements":["甲件"],"Luxury":"Lux.Furs","Expect":"Ok"}
			// 可选 "Chance": 0.875 —— 同时查这张单子的成功率（熟手铁匠），±0.001
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString LineText = TEXT("Smithing");   // 打造在锻造线
			S.TryGetStringField(TEXT("Line"), LineText);
			const FDistrictHandle District = City ? Run.World.GetDistricts().FindLine(*City, FName(*LineText)) : FDistrictHandle();
			FCraftOrder Order;
			Order.Equipment = FName(*S.GetStringField(TEXT("Equipment")));
			const TArray<TSharedPtr<FJsonValue>>* Pieces = nullptr;
			if (S.TryGetArrayField(TEXT("Appeasements"), Pieces))
			{
				for (const TSharedPtr<FJsonValue>& V : *Pieces) { if (const FItemHandle* H = Run.Items.Find(V->AsString())) { Order.Appeasements.Add(*H); } }
			}
			FString Lux;
			if (S.TryGetStringField(TEXT("Luxury"), Lux)) { Order.Luxury = FName(*Lux); }
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("UnknownEquipment"), TEXT("NotUnlocked"), TEXT("NoCraftBuilding"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"),
				TEXT("MixedTiers"), TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic"), TEXT("NoSmith") };
			static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(ECraftCheck::Num), "ECraftCheck name table must change together with the enum");
			const ECraftCheck Got = City ? XWCrafting::Check(Run.World, *City, District, Order) : ECraftCheck::Num;
			if (Got == ECraftCheck::Num || Want != Names[static_cast<int32>(Got)]) { Run.Fail(Index, FString::Printf(TEXT("craft check: expected %s, got %s"), *Want, Got == ECraftCheck::Num ? TEXT("(no city)") : Names[static_cast<int32>(Got)])); }
			double WantSmith = 0.0;   // 铁匠加成（装备重核 主属性 +几点）
			if (S.TryGetNumberField(TEXT("SmithBonus"), WantSmith))
			{
				const float GotSmith = XWCrafting::GetSmithBonus(Run.World, District);
				if (!FMath::IsNearlyEqual(GotSmith, static_cast<float>(WantSmith), 0.001f)) { Run.Fail(Index, FString::Printf(TEXT("smith bonus expected %.1f, got %.1f"), WantSmith, GotSmith)); }
			}
		}
		else { return false; }
		return true;
	}

	/** 晋升、穿装备、校验槽位；认领了返回 true */
	static bool RunPromoteAndGearSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Promote"))
		{
			// 吃安抚物晋升：{"Do":"Promote","Who":"甲","City":"甲城","GodSkill":"威压断念","Appeasements":["件1","件2"],"Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString GodText;
			S.TryGetStringField(TEXT("GodSkill"), GodText);
			const FNeutralSkillDef* GodSkill = GodText.IsEmpty() ? nullptr : XWSignatureSkills::FindGodSkill(FName(*GodText));
			if (!GodText.IsEmpty() && !GodSkill) { Run.Fail(Index, TEXT("unknown god skill: ") + GodText); return true; }
			TArray<FItemHandle> Pieces;
			const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
			if (S.TryGetArrayField(TEXT("Appeasements"), Names))
			{
				for (const TSharedPtr<FJsonValue>& V : *Names)
				{
					const FItemHandle* H = Run.Items.Find(V->AsString());
					if (!H) { Run.Fail(Index, TEXT("no such item: ") + V->AsString()); return true; }
					Pieces.Add(*H);
				}
			}
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* ResultNames[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NoPathway"), TEXT("AtMaxRank"), TEXT("NotEnoughDivinity"),
				TEXT("NotEnoughReason"), TEXT("QuotaFull"), TEXT("NotOpenYet"),
				TEXT("NoFaith"), TEXT("NotAtShrine"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("WrongAppeasementTier"), TEXT("WrongAppeasementKind"),
				TEXT("PromotionFailed"), TEXT("WrongGodSkill"), TEXT("NotServed"), TEXT("NotGazed"), TEXT("GazerNotBelieved"), TEXT("GodSkillTaken"), TEXT("NoWonder"), TEXT("RiteNotOpen"), TEXT("NotChosen") };
			static_assert(UE_ARRAY_COUNT(ResultNames) == static_cast<int32>(EBreakthroughResult::Num), "EBreakthroughResult name table must change together with the enum");
			// 国库的安抚物不是人人能用：照规则兜底升人那一步，列着的件在他首都库里的先赐到他身上，晋升不成就退回国库
			TArray<FItemHandle> Granted;
			const FPerson* Promoted = Run.Person(Who);
			const FCityHandle Vault = Promoted ? Run.World.GetCities().GetCapitalOf(Promoted->Civilization) : FCityHandle();
			for (FItemHandle H : Pieces)
			{
				const FItemInstance* It = Run.World.Items.Find(H);
				if (It && Vault.IsSet() && It->Where == FItemLocation::InCity(Vault) && XWItems::MoveTo(Run.World, H, FItemLocation::HeldBy(Run.Get(Who)))) { Granted.Add(H); }
			}
			const EBreakthroughResult Got = XWSequence::Promote(Run.World, Run.Get(Who), City ? *City : FCityHandle(), GodSkill ? GodSkill->Id : FName(), Pieces);
			if (Got != EBreakthroughResult::Ok) { for (FItemHandle H : Granted) { if (Run.World.Items.Find(H)) { XWItems::MoveTo(Run.World, H, FItemLocation::InCity(Vault)); } } }
			if (Want != ResultNames[static_cast<int32>(Got)]) { Run.Fail(Index, FString::Printf(TEXT("%s promote: expected %s, got %s"), *Who, *Want, ResultNames[static_cast<int32>(Got)])); }
		}
		else if (Do == TEXT("Wear"))
		{
			// 造一件普通品级的装备给他并穿上（放在他身上再穿——国库的不是人人能穿）：{"Do":"Wear","Who":"甲","Equipment":"Bow"}
			const FPerson* P = Run.Person(Who);
			const FCityHandle Capital = P ? Run.World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();
			const FEquipmentDef* Def = XWEquipment::Find(FName(*S.GetStringField(TEXT("Equipment"))));
			if (!Capital.IsSet() || !Def) { Run.Fail(Index, TEXT("bad person or equipment in Wear")); return true; }
			FItemInstance Item;
			Item.DefId = Def->Id;
			Item.Tier = 0;
			const FItemHandle H = XWItems::PlaceInstance(Run.World, MoveTemp(Item), FItemLocation::HeldBy(Run.Get(Who)));
			const EEquipResult Got = XWEquip::Equip(Run.World, Run.Get(Who), H);
			if (Got != EEquipResult::Ok) { Run.Fail(Index, FString::Printf(TEXT("%s cannot wear: %s"), *Who, XWEquip::GetResultName(Got))); }
		}
		else if (Do == TEXT("ValidateSlots"))
		{
			XWSkillSlots::ValidatePerson(Run.World, Run.Get(Who));   // 跑一次槽的合规检查（场景平时不卸）
		}
		else { return false; }
		return true;
	}

	/** 修正器、城的状态、占领、无归属、规避与各种掷骰；认领了返回 true */
	static bool RunPersonEditSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("AddModifier"))
		{
			// 直接挂一条伤害修正：{"Do":"AddModifier","Who":"甲","Dir":"Dealt","Filter":"普攻","Value":-0.5,"Turns":2}
			EDamageFilter Filter = EDamageFilter::All;
			if (!XWData::FindEnumByName(S.GetStringField(TEXT("Filter")), &GetDamageFilterId, Filter)) { Run.Fail(Index, TEXT("unknown Filter in AddModifier")); return true; }
			FEffectInstance E;
			E.Source = E.Owner = Run.Get(Who);
			E.Category = EEffectCategory::DamageModifier;
			E.Magnitude = static_cast<float>(S.GetNumberField(TEXT("Value")));
			E.Filter = Filter;
			E.Tags.Add(S.GetStringField(TEXT("Dir")) == TEXT("Taken") ? FName(TEXT("Taken")) : FName(TEXT("Dealt")));
			int32 Turns = 2;
			S.TryGetNumberField(TEXT("Turns"), Turns);
			E.RemainingRounds = Turns;
			E.ExpireAnchor = EExpireAnchor::RoundEnd;
			Run.World.Effects.Apply(MoveTemp(E));
		}
		else if (Do == TEXT("CityState"))
		{
			// 把城直接改成无主之城 / 无信仰之城（R8）：{"Do":"CityState","City":"乙城","State":"无主" | "无信仰"}；都会摘掉文明
			const FCityHandle* CityH = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* City = CityH ? Run.World.GetCities().Find(*CityH) : nullptr;
			if (!City) { Run.Fail(Index, TEXT("CityState city does not exist")); return true; }
			const FString State = S.GetStringField(TEXT("State"));
			City->Civilization = FCivilizationHandle();
			City->bUnclaimed = State == TEXT("Unclaimed");
			City->bFaithless = State == TEXT("Faithless");
		}
		else if (Do == TEXT("Occupation"))
		{
			XWCivBirth::TickOccupation(Run.World);   // 只跑一次占城判定（R8；无归属的人回合里会游荡走开）
		}
		else if (Do == TEXT("Unaffiliate"))
		{
			// 让一个人变成无归属的人（R8）：{"Do":"Unaffiliate","Who":"甲"}；可选 "FounderSite":[列,行] = 他是选定了城址的开国者（玩家介入 B-g）
			Run.World.GetEntities().ReassignPerson(Run.Get(Who), FCivilizationHandle());
			if (S.HasField(TEXT("FounderSite")))
			{
				if (FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who))) { P->FounderSite = TileAt(Run, S, TEXT("FounderSite")); }
			}
		}
		else if (Do == TEXT("Evade"))
		{
			// 直接挂规避：{"Do":"Evade","Who":"敌","Uses":1}
			FEffectInstance E;
			E.Source = E.Owner = Run.Get(Who);
			E.Category = EEffectCategory::Marker;
			E.Tags.Add(TEXT("Dodge"));
			int32 Uses = 1;
			S.TryGetNumberField(TEXT("Uses"), Uses);
			E.RemainingEffects = Uses;
			E.RemainingRounds = 3;
			E.ExpireAnchor = EExpireAnchor::RoundEnd;
			Run.World.Effects.Apply(MoveTemp(E));
		}
		else if (Do == TEXT("OpRoll"))
		{
			Run.World.DebugOpRoll = static_cast<float>(S.GetNumberField(TEXT("Value")));   // 指令几率与每跳几率那一掷
		}
		else if (Do == TEXT("PromotionRoll"))
		{
			Run.World.DebugPromotionRoll = static_cast<float>(S.GetNumberField(TEXT("Value")));   // 完美晋升那一掷
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：摆城与楼、改良、安抚物、生产队列、神迹、打造、晋升、装备、加成、城邦、占领、几率骰子；认领了返回 true */
	bool RunWorldEditStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunPlaceAndBuildSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunLandmarkAndCraftSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunPromoteAndGearSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunPersonEditSteps(Run, Index, S, Do, Check, Who);
	}

	/** 改一格、查一格、派人耕作；认领了返回 true */
	static bool RunTileEditSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Terrain"))
		{
			// 改一格：{"Do":"Terrain","Tile":[列,行],"Terrain":"湖泊","Feature":"冰","Elevation":"丘陵"}（各项可选）
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			FString Text;
			if (S.TryGetStringField(TEXT("Terrain"), Text))
			{
				ETerrainType Terrain = ETerrainType::Num;
				if (!XWData::FindEnumByName(Text, &GetTerrainId, Terrain)) { Run.Fail(Index, TEXT("unknown terrain")); return true; }
				Run.World.GetMapMutable().SetTerrain(T, Terrain);
			}
			if (S.TryGetStringField(TEXT("Feature"), Text))
			{
				EFeatureType Feature = EFeatureType::Num;
				if (!XWData::FindEnumByName(Text, &GetFeatureId, Feature)) { Run.Fail(Index, TEXT("unknown feature")); return true; }
				Run.World.GetMapMutable().SetFeature(T, Feature);
			}
			if (S.TryGetStringField(TEXT("Elevation"), Text))
			{
				EElevationType Elevation = EElevationType::Num;
				if (!XWData::FindEnumByName(Text, &GetElevationId, Elevation)) { Run.Fail(Index, TEXT("unknown relief")); return true; }
				Run.World.GetMapMutable().SetElevation(T, Elevation);
			}
			int32 Plate = -1;   // 离板块边界多近 0 ~ 255（地震）
			if (S.TryGetNumberField(TEXT("Plate"), Plate)) { Run.World.GetMapMutable().SetPlateProximity(T, static_cast<uint8>(FMath::Clamp(Plate, 0, 255))); }
		}
		else if (Check == TEXT("Tile"))
		{
			// 一格现在的地貌、楼：{"Check":"Tile","Tile":[列,行],"Feature":"VolcanicSoil","Building":"Shrine"}；Building 写 None = 没有楼
			const int32 T = TileAt(Run, S, TEXT("Tile"));
			FString Text;
			if (S.TryGetStringField(TEXT("Terrain"), Text))   // 地形（大招改地形）："Terrain":"Ocean"
			{
				const FString Got = GetTerrainId(Run.World.GetMap().GetTile(T).Terrain);
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("terrain expected %s, got %s"), *Text, *Got)); }
			}
			if (S.TryGetStringField(TEXT("Feature"), Text))
			{
				const FString Got = GetFeatureId(Run.World.GetMap().GetTile(T).Feature);
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("feature expected %s, got %s"), *Text, *Got)); }
			}
			if (S.TryGetStringField(TEXT("Building"), Text))
			{
				const FDistrict* D = Run.World.GetDistricts().Find(Run.World.GetDistricts().GetDistrictAt(T));
				const FString Got = D ? D->Building.ToString() : FString(TEXT("None"));
				if (Got != Text) { Run.Fail(Index, FString::Printf(TEXT("building expected %s, got %s"), *Text, *Got)); }
			}
		}
		else if (Do == TEXT("Work"))
		{
			// 派市民在一格干活：{"Do":"Work","Who":"民","Tile":[列,行]}
			const FCityHandle CityH = Run.World.GetCities().GetCityOf(Run.Get(Who));
			FCity* City = Run.World.GetCities().Find(CityH);
			if (!City) { Run.Fail(Index, Who + TEXT(" is not in a city")); return true; }
			City->WorkAssignments.Add(Run.Get(Who), TileAt(Run, S, TEXT("Tile")));
		}
		else { return false; }
		return true;
	}

	/** 国库、改信、传教、存粮、住房、城主；认领了返回 true */
	static bool RunCivEditSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Treasury"))
		{
			// 直接写国库：{"Do":"Treasury","Civ":0,"Yield":"信仰","Value":20}
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			FCivilization* Civ = Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			const FString Name = S.GetStringField(TEXT("Yield"));
			EYieldType Yield = EYieldType::Num;
			for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I) { if (Name == GetYieldId(static_cast<EYieldType>(I))) { Yield = static_cast<EYieldType>(I); } }
			if (!Civ || Yield == EYieldType::Num) { Run.Fail(Index, TEXT("bad Civ or Yield in Treasury")); return true; }
			XWHoldings::Set(Run.World, FHolder::Treasury(Run.CivList[CivIndex]), Yield, static_cast<float>(S.GetNumberField(TEXT("Value"))), TEXT("Scenario"));
		}
		else if (Do == TEXT("SetFaith"))
		{
			// 直接改信：{"Do":"SetFaith","Who":"甲","Civ":1}（-1 = 没信仰）；
			// 写了 "Degree" 就只把对那个文明主神的信仰度加减到这个数（走 AddFaith：到 50 而且最高照样改信）
			FPerson* P = Run.World.GetEntities().FindPerson(Run.Get(Who));
			const int32 CivIndex = static_cast<int32>(S.GetNumberField(TEXT("Civ")));
			const FCivilization* FC = CivIndex >= 0 && Run.CivList.IsValidIndex(CivIndex) ? Run.World.GetEntities().FindCivilization(Run.CivList[CivIndex]) : nullptr;
			if (!P) { Run.Fail(Index, Who + TEXT(" is gone")); return true; }
			double Degree = 0.0;
			if (FC && S.TryGetNumberField(TEXT("Degree"), Degree))
			{
				XWStances::AddFaith(Run.World, Run.Get(Who), FC->PrimaryGod, static_cast<float>(Degree) - XWStances::GetFaith(Run.World, Run.Get(Who), FC->PrimaryGod), TEXT("Scenario"));
				return true;
			}
			XWStances::SetBelief(Run.World, Run.Get(Who), FC ? FC->PrimaryGod : FGodHandle(), TEXT("Scenario"));   // 走立场入口
		}
		else if (Do == TEXT("Preach"))
		{
			// 开始传教：{"Do":"Preach","Who":"甲","City":"乙城","Expect":"Ok"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FString Want = TEXT("Ok");
			S.TryGetStringField(TEXT("Expect"), Want);
			static const TCHAR* Names[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NotEligible"), TEXT("NotUnlocked"), TEXT("NoCity"), TEXT("NotAdjacent"), TEXT("AlreadyActed") };
			static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EPreachResult::Num), "EPreachResult name table must change together with the enum");
			const EPreachResult Got = XWMissionary::Start(Run.World, Run.Get(Who), City ? *City : FCityHandle());
			if (Want != Names[static_cast<int32>(Got)]) { Run.Fail(Index, FString::Printf(TEXT("preach: expected %s, got %s"), *Want, Names[static_cast<int32>(Got)])); }
		}
		else if (Do == TEXT("Food"))
		{
			// 直接写存粮（饥饿会死人，缺粮的场景先给够粮）：{"Do":"Food","City":"甲城","Value":999}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return true; }
			C->FoodStockpile = static_cast<float>(S.GetNumberField(TEXT("Value")));
		}
		else if (Do == TEXT("BaseHousing"))
		{
			// 直接写城心自带的住房（搬家：让一座城住满）：{"Do":"BaseHousing","City":"甲城","Value":4}；住房下一回合重算
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return true; }
			C->BaseHousing = static_cast<float>(S.GetNumberField(TEXT("Value")));
			C->Housing = XWCityGrowth::ComputeCityHousing(Run.World, *City);
		}
		else if (Do == TEXT("Governor"))
		{
			// 指定城主：{"Do":"Governor","City":"甲城","Who":"乙"}
			const FCityHandle* City = Run.Cities.Find(S.GetStringField(TEXT("City")));
			FCity* C = City ? Run.World.GetCities().Find(*City) : nullptr;
			if (!C) { Run.Fail(Index, TEXT("no such city")); return true; }
			XWGovernor::SetGovernor(Run.World, *City, Run.Get(Who), TEXT("Scenario"));
		}
		else { return false; }
		return true;
	}

	/** 犹格开局、亚当的第一个孩子、巢穴、劫掠；认领了返回 true */
	static bool RunOpeningSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("YogStart"))
		{
			// 开局选首都：{"Do":"YogStart","Tile":[列,行] 或 "推荐"（推荐城址的第一个）,"Name":"城名","As":"主角的 Id","Expect":"可以"}；
			// 成了的话犹格文明接在文明序号最后、城按城名记
			const FString Name = S.GetStringField(TEXT("Name"));
			int32 Tile = TileAt(Run, S, TEXT("Tile"));
			FString TileText;
			if (S.TryGetStringField(TEXT("Tile"), TileText) && TileText == TEXT("Recommended"))
			{
				TArray<int32> Sites;
				XWYogStart::RecommendSites(Run.World, 1, Sites);
				Tile = Sites.Num() > 0 ? Sites[0] : INDEX_NONE;
			}
			FCivilizationHandle Civ;
			const EYogStartResult Got = XWYogStart::Found(Run.World, Tile, Name, &Civ);
			FString Expect = GetYogStartResultId(EYogStartResult::Ok);
			S.TryGetStringField(TEXT("Expect"), Expect);
			if (Expect != GetYogStartResultId(Got)) { Run.Fail(Index, FString::Printf(TEXT("found capital expected '%s', got '%s'"), *Expect, GetYogStartResultName(Got))); return true; }
			if (Got != EYogStartResult::Ok) { return true; }
			Run.CivList.Add(Civ);
			Run.Cities.Add(Name, Run.World.GetCities().GetCapitalOf(Civ));
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, XWGovernor::GetMonarch(Run.World, Civ)); }
		}
		else if (Do == TEXT("YogChild"))
		{
			// 亚当在建首都时生下的第一人（开局自动生）：{"Do":"YogChild","As":"Id"}
			const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(Run.World);
			FPersonHandle Child;
			Run.World.GetEntities().ForEachPerson([&Child, Yog, &Run](FPersonHandle H, const FPerson& P) { if (!Child.IsSet() && P.Civilization == Yog && XWKin::IsAdamChild(Run.World, H)) { Child = H; } });
			if (!Child.IsSet() && !Run.World.Adam.IsSet())   // 不是真开局就没有亚当这个人，认不出父母：取犹格之国开局时除主角外唯一的那个人
			{
				Run.World.GetEntities().ForEachPerson([&Child, Yog](FPersonHandle H, const FPerson& P) { if (!Child.IsSet() && P.Civilization == Yog && !P.bProtagonist) { Child = H; } });
			}
			if (!Child.IsSet()) { Run.Fail(Index, TEXT("Adam bore nobody when the capital was founded")); return true; }
			FString As;
			if (S.TryGetStringField(TEXT("As"), As)) { Run.People.Add(As, Child); }
		}
		else if (Do == TEXT("Nest"))
		{
			// 在一格直接建巢穴：{"Do":"Nest","Tile":[列,行],"Mother":"母","Scout":"探"}（后两项给巢母、斥候起场景名）
			const int32 N = XWMonsters::CreateNest(Run.World, TileAt(Run, S, TEXT("Tile")));
			if (N == INDEX_NONE) { Run.Fail(Index, TEXT("nest cannot be built")); return true; }
			FString Name;
			if (S.TryGetStringField(TEXT("Mother"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Mother); }
			if (S.TryGetStringField(TEXT("Scout"), Name)) { Run.People.Add(Name, Run.World.MonsterNests[N].Scout); }
		}
		else if (Do == TEXT("SeedNests"))
		{
			// 按规则刷巢穴（看不见的格、离城、离别的巢）：Count；Expect = 应刷出几个（不写 = Count）
			const int32 Count = static_cast<int32>(S.GetNumberField(TEXT("Count")));
			int32 Want = Count;
			S.TryGetNumberField(TEXT("Expect"), Want);
			const int32 Got = XWMonsters::SpawnNests(Run.World, Count);
			if (Got != Want) { Run.Fail(Index, FString::Printf(TEXT("spawn nests: expected %d, got %d"), Want, Got)); }
		}
		else if (Do == TEXT("Pillage"))
		{
			// 直接把一格的改良标成已破坏
			if (!XWImprove::Pillage(Run.World, TileAt(Run, S, TEXT("Tile")))) { Run.Fail(Index, TEXT("this tile has no intact improvement to pillage")); }
		}
		else { return false; }
		return true;
	}

	/** 记数、存读档、落叶、沙盘读数、结束回合；认领了返回 true */
	static bool RunRunControlSteps(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (Do == TEXT("Mark"))
		{
			// 记下所有人此刻的神性，之后 Divinity 检查可以写 BelowMark / AboveMark
			for (const TPair<FString, FPersonHandle>& P : Run.People)
			{
				if (const FPerson* Person = Run.World.GetEntities().FindPerson(P.Value)) { Run.Marks.Add(P.Key, Person->GetHeldDivinity()); }
			}
			// 顺带记下各城产出、成长所需食物、两两之间的商路金币
			for (const TPair<FString, FCityHandle>& C : Run.Cities)
			{
				const FYields Y = XWCityYields::ComputeCityYields(Run.World, C.Value);
				for (int32 I = 0; I < static_cast<int32>(EYieldType::Num); ++I) { Run.Marks.Add(FString::Printf(TEXT("#CityYield%s%s"), *C.Key, GetYieldId(static_cast<EYieldType>(I))), Y.Values[I]); }
				Run.Marks.Add(TEXT("#Growth") + C.Key, FoodToGrow(Run, C.Value));
				for (const TCHAR* Stat : CityStatNames()) { Run.Marks.Add(FString::Printf(TEXT("#City%s%s"), Stat, *C.Key), CityStat(Run, C.Value, Stat)); }
				for (const TPair<FString, FCityHandle>& D : Run.Cities)
				{
					if (D.Value != C.Value) { Run.Marks.Add(FString::Printf(TEXT("#Route%s>%s"), *C.Key, *D.Key), XWTrade::GetRouteGold(Run.World, C.Value, D.Value)); }
				}
			}
			for (const TPair<FString, FPersonHandle>& Pp : Run.People)   // 人的几项数
			{
				if (!Run.World.GetEntities().FindPerson(Pp.Value)) { continue; }
				for (const TCHAR* Stat : PersonStatNames()) { Run.Marks.Add(FString(TEXT("#Person")) + Stat + Pp.Key, PersonStat(Run, Pp.Value, Stat)); }
			}
			// 顺带记下各文明国库（Treasury 检查用）
			for (int32 C = 0; C < Run.CivList.Num(); ++C)
			{
				const FCivilization* Civ = Run.World.GetEntities().FindCivilization(Run.CivList[C]);
				if (!Civ) { continue; }
				for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { Run.Marks.Add(FString::Printf(TEXT("#Treasury%d%s"), C, GetYieldId(static_cast<EYieldType>(Y))), XWHoldings::Get(Run.World, FHolder::Treasury(Run.CivList[C]), static_cast<EYieldType>(Y))); }
			}
		}
		else if (Do == TEXT("SaveLoad"))
		{
			// 存档读回：写进内存、清掉术式状态、再读回来
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			if (!Run.World.SerializeState(Writer)) { Run.Fail(Index, TEXT("save failed")); return true; }
			Run.World.Effects.Reset();
			FMemoryReader Reader(Bytes);
			if (!Run.World.SerializeState(Reader) || Reader.IsError()) { Run.Fail(Index, TEXT("load failed")); }
		}
		else if (Do == TEXT("LeafDrop"))
		{
			XWExploration::DropLeaves(Run.World);   // 理性之树当场落一批
		}
		else if (Do == TEXT("Report"))
		{
			Report(Run, Index);
		}
		else if (Do == TEXT("EndTurn"))
		{
			int32 Times = 1, Every = 0;
			S.TryGetNumberField(TEXT("Times"), Times);
			S.TryGetNumberField(TEXT("ReportEvery"), Every);   // 沙盘：每过几年打一次读数（数值统一调）
			for (int32 I = 0; I < Times; ++I)
			{
				Run.World.AdvanceTurn();
				if (Every > 0 && (I + 1) % Every == 0) { Report(Run, Index); }
			}
		}
		else { return false; }
		return true;
	}

	/** RunStep 的一步：地形与格子、劳作、国库、信仰与布道、粮食与住房、总督、犹格开局、巢穴、劫掠、记数、存读档、落叶、打印、过回合；认领了返回 true */
	bool RunTurnActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who)
	{
		if (RunTileEditSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunCivEditSteps(Run, Index, S, Do, Check, Who)) { return true; }
		if (RunOpeningSteps(Run, Index, S, Do, Check, Who)) { return true; }
		return RunRunControlSteps(Run, Index, S, Do, Check, Who);
	}
}
