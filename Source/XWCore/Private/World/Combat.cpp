// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Combat.h"
#include "World/BattleState.h"
#include "World/Experience.h"
#include "World/WorldEvents.h"
#include "World/Relations.h"

#include "World/Equipping.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/Creeds.h"
#include "World/SequencePromotion.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWCombat
{

/** 倒下到期不死的豁免（解耦 J8）：定义在文件末尾「怪物钩子」那一节 */
bool IsExemptFromDownedDeath(const FXWWorld& World, FPersonHandle Person);

// ---------------------------------------------------------------------------
// ⭐ 小工具
// ---------------------------------------------------------------------------

/**
 * ⭐ 这一格上**还站着**的人（⚠️ 重伤的不算）。
 *
 * ⚠️ 按句柄槽位排序 —— ⭐ `GetPeopleAt` 的顺序是移动史的产物，
 *    不排的话同一个局面算两遍可能出手顺序不同，⚠️ 而可复现是这个项目的底线。
 */
static void GatherStanding(const FXWWorld& World, int32 TileIndex,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();

	if (!World.GetGrid().IsValidIndex(TileIndex)) { return; }

	for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(TileIndex))
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsStanding())
		{
			Out.Add(Handle);
		}
	}

	Out.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });
}

/** ⭐ 这一格上**躺着**的人 */
static void GatherFallen(const FXWWorld& World, int32 TileIndex,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();

	if (!World.GetGrid().IsValidIndex(TileIndex)) { return; }

	for (FPersonHandle Handle : World.GetOccupancy().GetPeopleAt(TileIndex))
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsIncapacitated())
		{
			Out.Add(Handle);
		}
	}

	Out.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });
}

/** ⭐ 这个人打一场仗灌多少响动 */
static float ClamorOf(const FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐ 「**神话形态会比较多**」（用户定）——
	//    ⚠️ 它盖过序列那一档，不是叠加：⭐ 展开形态的那一下才是响的源头。
	if (Person.bMythicFormActive)
	{
		return GetMythicFormClamor();
	}

	// ⭐ 响动分档是**序列的属性**，表在 `Entity/SequenceTable.h`
	(void)Params;
	return GetSequenceClamor(Person.Rank);
}


// ---------------------------------------------------------------------------
// ⭐ 血量
// ---------------------------------------------------------------------------

void EnsureHealth(FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐⭐ 这个函数**几乎不剩什么了**（2026-09-20 R31，🔗 旧 H-52）。
	//
	//   ⚠️ 它原本干两件事：① 把 `CurrentHealth` 从 0 补满；② 夹上限。
	//      ⭐ ① 随 `CurrentHealth` 一起没了 —— **神性天生就有值**（出生带 10），
	//         ⚠️⚠️ 不存在「还没初始化」那个状态，也就没有那个
	//         「0 到底是没初始化还是真没血」的老坑。
	//   ⭐ ② 还得留：`MaxHealth` 是派生的（序列 / 失控 / 神话形态都会改它），
	//      ⚠️ 收形态时要把超额的神性夹回去。
	const FCombatStats Stats = XWCombatStats::GetStatsFor(Person, Params);
	if (Stats.MaxHealth <= 0.0f) { return; }

	if (Person.GetHeldDivinity() > Stats.MaxHealth)
	{
		Person.BoundReason = Stats.MaxHealth;
	}
}

float RollBaseDamage(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;
	if (World.DebugFixedDamageRoll >= 0.0f) { return World.DebugFixedDamageRoll; }   // 场景测试用

	const int32 Steps = FMath::Max(1, Params.BaseDamageRollSteps);
	if (Steps == 1) { return Params.BaseDamageRollMin; }

	// ⚠️⚠️ 必须走世界随机流 —— 🔗 旧 H-48
	const int32 Pick = World.GetRandom(EXWRandom::Combat).RandRange(0, Steps - 1);

	const float Span = Params.BaseDamageRollMax - Params.BaseDamageRollMin;
	return Params.BaseDamageRollMin + Span * ((float)Pick / (float)(Steps - 1));
}

float GetHealth(const FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐ 血 = 神性 —— ⚠️ 只剩一个数，不再有「0 = 没初始化」那套约定。
	(void)Params;
	return FMath::Max(0.0f, Person.GetHeldDivinity());
}

bool ApplyDamage(FPerson& Person, float Damage, const FCombatParams& Params, bool bByYog)
{
	if (Damage <= 0.0f || Person.IsIncapacitated()) { return false; }

	// 开国者受犹格索托斯注视（用户 2026-10-07 定）：选定城址、还没建国时，神性最多打到 1，不会倒下；
	// 犹格文明的人出手不受这条限制（玩家介入 B-a）
	if (Person.FounderSite != INDEX_NONE && !Person.Civilization.IsSet() && !bByYog)
	{
		const float Floor = 1.0f;
		const float Allowed = FMath::Max(0.0f, Person.GetHeldDivinity() - Floor);
		if (Damage > Allowed)
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] Yog-Sothoth watches over founder %s: %.1f damage reduced to %.1f, he does not fall"), *Person.Name, Damage, Allowed);
			Damage = Allowed;
		}
		if (Damage <= 0.0f) { return false; }
	}

	EnsureHealth(Person, Params);

	// ⚠️ 只算**真的掉下去的那部分** —— ⭐ 打过头的溢出不该进伤兵池
	const float Lost = FMath::Min(Damage, FMath::Max(0.0f, Person.GetHeldDivinity()));

	// ⭐⭐⭐ 掉的是**神性本身** —— ⚠️ 神性 = 兵力 = 血，只有这一个数。
	//    ⚠️⚠️ 这不破守恒：⭐ 神性来自阿撒托斯，**整个不守恒**（决策记录 CB-2/CB-3）；
	//       真正守恒的是理性，而这里一点理性都不动。
	Person.BoundReason = FMath::Max(0.0f, Person.BoundReason - Damage);

	// --- ⭐⭐ 掉的血分成两份（2026-09-19 阶段 5）---
	//
	//   ```
	//   Lost × WoundedRatio   →  伤兵池   ⭐ 回城能捞回来
	//   其余                  →  ⚠️ 当场阵亡，捞不回来
	//   ```
	//
	//   ⚠️⚠️ 阵亡那份要**征兵（喂神性）**才补得回来 ——
	//      ⭐ 而征兵链断着（🔗 旧 H-49）。⚠️ 所以现在它就是永久的缺口，
	//         **那是中间状态，不是设计**。
	Person.WoundedTroops += Lost * FMath::Clamp(Params.WoundedRatio, 0.0f, 1.0f);

	if (Person.GetHeldDivinity() > 0.0f) { return false; }

	// --- ⭐⭐ 倒下了 —— ⚠️⚠️ **不是死** ---
	//
	//   > 用户 2026-09-06：「一般来说是**重伤 可以被处置，
	//   >   但是不是实际上死亡**」
	//
	//   ⚠️⚠️ 这里**绝不能调 KillPerson**。
	//      ⭐ 他还活着 —— 理性和神性都还在他身上，两条守恒照旧算他。
	//      ⭐ 真正动账的是 Execute，🔗 那是另一个人做的决定。
	Person.BoundReason = 0.0f;
	Person.bIncapacitated = true;

	return true;
}


// ⚠️ 2026-09-27（ER-6-11d d1-d）：旧 3v3 演算器（`World/Battle.cpp`）与两个适配器 `ResolveBattleBetween` / `ResolveBattle` 退役删除；
//    交战改走 `Attack`（地图上单向一次，见下）。靠 Git 兜底。


// ---------------------------------------------------------------------------
// ⭐ 重伤的两条出路
// ---------------------------------------------------------------------------

bool Execute(FXWWorld& World, FPersonHandle Handle, FPersonHandle Slayer)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);

	// ⚠️ 只对**重伤**的人生效 —— ⭐ 站着的人不能被处决，那是战斗的事
	if (!Person || !Person->IsIncapacitated()) { return false; }

	if (Person->IsMonster())   // 倒下的怪物（D-2a）：走「怪物死了」，掉落给处决者的文明
	{
		XWExperience::OnMonsterSlain(World, Handle, Slayer);
		MonsterSlain(World, Handle, Slayer);
		return true;
	}

	// ⭐⭐ 走现成的 KillPerson：⚠️ 理性回归犹格、体内神性散在原地，
	//    ⭐ 两条守恒都不破 —— 这一条路 M6.7 已经修对了，别另写一遍。
	// ⭐⭐ `Slayer` 会顺手拿走他身上的**特质**（M7.5）——
	//    ⚠️ 那正是「杀掉对方的准神来抢特质」的落点。
	return World.KillPerson(Handle, Slayer);
}

// ⚠️ 2026-09-27（ER-6-11d d1-e）：原占位 `Rescue(Person, Amount)`（零调用方）换成下面的 `RescueFallen`。

namespace
{
	/** 两个人动手前的共同检查：动手的人站在地图上、站着、有次数；倒下的人在地图上、倒着、同一格 */
	EFallenActionResult CheckFallenAction(const FXWWorld& World, FPersonHandle ActorHandle, FPersonHandle FallenHandle)
	{
		const FPerson* Actor = World.GetEntities().FindPerson(ActorHandle);
		if (!Actor) { return EFallenActionResult::NoActor; }
		if (!Actor->IsOnMap()) { return EFallenActionResult::NotOnMap; }
		if (!Actor->IsStanding()) { return EFallenActionResult::ActorDown; }
		if (!XWBattle::IsTurnOf(World, ActorHandle)) { return EFallenActionResult::NotYourTurn; }
		if (Actor->AttacksLeft <= 0) { return EFallenActionResult::NoAttacksLeft; }
		const FPerson* Fallen = World.GetEntities().FindPerson(FallenHandle);
		if (!Fallen) { return EFallenActionResult::NoFallen; }
		if (!Fallen->IsIncapacitated()) { return EFallenActionResult::NotDowned; }
		if (!Fallen->IsOnMap() || Fallen->TileIndex != Actor->TileIndex) { return EFallenActionResult::NotSameTile; }
		return EFallenActionResult::Ok;
	}

	void SpendAction(FXWWorld& World, FPersonHandle ActorHandle)
	{
		if (FPerson* Actor = World.GetEntities().FindPerson(ActorHandle))
		{
			--Actor->AttacksLeft;
			Actor->MovementLeft = 0.0f;
		}
	}
}

const TCHAR* GetFallenActionResultName(EFallenActionResult Result)
{
	switch (Result)
	{
	case EFallenActionResult::Ok:            return XWText::Ptr(TEXT("Enum.EFallenActionResult.Ok"));
	case EFallenActionResult::NoActor:       return XWText::Ptr(TEXT("Enum.EFallenActionResult.NoActor"));
	case EFallenActionResult::NotOnMap:      return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotOnMap"));
	case EFallenActionResult::ActorDown:     return XWText::Ptr(TEXT("Enum.EFallenActionResult.ActorDown"));
	case EFallenActionResult::NoAttacksLeft: return XWText::Ptr(TEXT("Enum.EFallenActionResult.NoAttacksLeft"));
	case EFallenActionResult::NoFallen:      return XWText::Ptr(TEXT("Enum.EFallenActionResult.NoFallen"));
	case EFallenActionResult::NotDowned:     return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotDowned"));
	case EFallenActionResult::NotSameTile:   return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotSameTile"));
	case EFallenActionResult::NotHostile:    return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotHostile"));
	case EFallenActionResult::NotFriendly:   return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotFriendly"));
	case EFallenActionResult::NoCity:        return XWText::Ptr(TEXT("Enum.EFallenActionResult.NoCity"));
	case EFallenActionResult::NotEnoughAppeasement: return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotEnoughAppeasement"));
	case EFallenActionResult::NotYourTurn:   return XWText::Ptr(TEXT("Enum.EFallenActionResult.NotYourTurn"));
	default:                                 return XWText::Ptr(TEXT("Enum.EFallenActionResult.Default"));
	}
}

EFallenActionResult CanExecuteFallen(const FXWWorld& World, FPersonHandle ExecutionerHandle, FPersonHandle FallenHandle)
{
	const EFallenActionResult Check = CheckFallenAction(World, ExecutionerHandle, FallenHandle);
	if (Check != EFallenActionResult::Ok) { return Check; }
	const FPerson* Me = World.GetEntities().FindPerson(ExecutionerHandle);
	const FPerson* Fallen = World.GetEntities().FindPerson(FallenHandle);
	return AreHostile(World, *Me, *Fallen) ? EFallenActionResult::Ok : EFallenActionResult::NotHostile;
}

EFallenActionResult ExecuteFallen(FXWWorld& World, FPersonHandle ExecutionerHandle, FPersonHandle FallenHandle)
{
	if (const EFallenActionResult Check = CanExecuteFallen(World, ExecutionerHandle, FallenHandle); Check != EFallenActionResult::Ok) { return Check; }
	const FPerson* Me = World.GetEntities().FindPerson(ExecutionerHandle);
	const FPerson* Fallen = World.GetEntities().FindPerson(FallenHandle);

	const FString MeName = Me->Name, FallenName = Fallen->Name;
	{
		FWorldEvent E;   // 先记（名字、格子当场快照），再处决
		E.Kind = EWorldEventKind::Executed;
		E.Person = FallenHandle;
		E.Other = ExecutionerHandle;
		XWEvents::Note(World, MoveTemp(E));
	}
	SpendAction(World, ExecutionerHandle);
	Execute(World, FallenHandle, ExecutionerHandle);   // 走 KillPerson：理性回犹格、装备掉原地、特质归处决者
	UE_LOG(LogTemp, Log, TEXT("[XW] %s executed %s"), *MeName, *FallenName);
	XWBattle::AdvanceAll(World);
	return EFallenActionResult::Ok;
}

int32 GetRogueRescueCost(ESequenceRank Rank, EAppeasementTier& OutTier)
{
	const FSequencePromotionDef* Def = XWSequencePromotion::FindFor(Rank);
	if (!Def) { OutTier = EAppeasementTier::Common; return 0; }
	OutTier = Def->Tier;
	return (Def->Count + 1) / 2;   // 一半，向上取整
}

/** 从这个文明的首都库挑出救失控者要付的安抚物：品级够格就行，先挑最低的（同品级按库里的顺序） */
static bool PickRogueRescuePayment(const FXWWorld& World, FCivilizationHandle Civ, ESequenceRank Rank, TArray<FItemHandle>& Out)
{
	Out.Reset();
	EAppeasementTier MinTier;
	const int32 Need = GetRogueRescueCost(Rank, MinTier);
	if (Need <= 0) { return false; }

	TArray<FItemHandle> Stored;
	XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Stored);
	TArray<FItemHandle> Fit;
	for (FItemHandle H : Stored)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		if (Def && Def->Category == XWItems::GetAppeasementCategory() && (int32)It->Tier >= (int32)MinTier) { Fit.Add(H); }
	}
	Algo::StableSortBy(Fit, [&World](FItemHandle H) { return (int32)World.Items.Find(H)->Tier; });
	if (Fit.Num() < Need) { return false; }
	Out.Append(Fit.GetData(), Need);
	return true;
}

/** 救助的检查：送回哪个文明的哪座城、失控者要付哪几件安抚物（AI b2 抽出，`RescueFallen` / `CanRescueFallen` 共用） */
static EFallenActionResult CheckRescue(const FXWWorld& World, FPersonHandle RescuerHandle, FPersonHandle FallenHandle,
	FCivilizationHandle& OutCiv, FCityHandle& OutNearest, TArray<FItemHandle>& OutPay)
{
	const EFallenActionResult Check = CheckFallenAction(World, RescuerHandle, FallenHandle);
	if (Check != EFallenActionResult::Ok) { return Check; }
	const FPerson* Me = World.GetEntities().FindPerson(RescuerHandle);
	const FPerson* Fallen = World.GetEntities().FindPerson(FallenHandle);
	const bool bRogue = Fallen->bRogue;   // 失控者谁都能救（d1-g）
	if (!bRogue && AreHostile(World, *Me, *Fallen)) { return EFallenActionResult::NotFriendly; }
	// 送回哪个文明：自己人 = 他的文明；没文明的人 = 他信的神的文明；失控者 = 救助者的文明
	FCivilizationHandle Civ = bRogue ? Me->Civilization : Fallen->Civilization;
	if (!bRogue && !Civ.IsSet())
	{
		if (const FGod* God = World.GetGods().Find(Fallen->BelievedGod)) { Civ = God->PrimaryBeliever; }
	}
	TArray<FCityHandle> Cities;
	if (Civ.IsSet()) { World.GetCities().GetCitiesOf(Civ, Cities); }
	FCityHandle Nearest; int32 Best = MAX_int32;
	for (FCityHandle C : Cities)   // ⚠️ 注册表序 —— 同距离取先登记的
	{
		const FCity* City = World.GetCities().Find(C);
		const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, Fallen->TileIndex) : MAX_int32;
		if (D < Best) { Best = D; Nearest = C; }
	}
	if (!Nearest.IsSet()) { return EFallenActionResult::NoCity; }
	OutPay.Reset();
	if (bRogue && !PickRogueRescuePayment(World, Civ, Fallen->Rank, OutPay)) { return EFallenActionResult::NotEnoughAppeasement; }
	OutCiv = Civ;
	OutNearest = Nearest;
	return EFallenActionResult::Ok;
}

EFallenActionResult CanRescueFallen(const FXWWorld& World, FPersonHandle RescuerHandle, FPersonHandle FallenHandle)
{
	FCivilizationHandle Civ;
	FCityHandle Nearest;
	TArray<FItemHandle> Pay;
	return CheckRescue(World, RescuerHandle, FallenHandle, Civ, Nearest, Pay);
}

EFallenActionResult RescueFallen(FXWWorld& World, FPersonHandle RescuerHandle, FPersonHandle FallenHandle, FCityHandle* OutCity)
{
	if (OutCity) { *OutCity = FCityHandle(); }
	FCivilizationHandle Civ;
	FCityHandle Nearest;
	TArray<FItemHandle> Pay;
	if (const EFallenActionResult Check = CheckRescue(World, RescuerHandle, FallenHandle, Civ, Nearest, Pay); Check != EFallenActionResult::Ok) { return Check; }
	const FPerson* Me = World.GetEntities().FindPerson(RescuerHandle);
	const FPerson* Fallen = World.GetEntities().FindPerson(FallenHandle);
	const bool bRogue = Fallen->bRogue;

	const FString MeName = Me->Name, FallenName = Fallen->Name;
	SpendAction(World, RescuerHandle);
	for (FItemHandle H : Pay) { XWItems::Destroy(World, H); }   // 安抚物里的理性还给犹格
	if (World.GetEntities().FindPerson(FallenHandle)->Civilization != Civ)
	{
		World.GetEntities().ReassignPerson(FallenHandle, Civ);   // 没文明的人、别家的失控者入籍
	}
	World.TakePersonOffMap(FallenHandle);   // ⚠️ 先清占格再入籍（同 EnterCity）
	World.GetCities().AddCitizen(Nearest, FallenHandle, World.GetEntities());

	FPerson* Saved = World.GetEntities().FindPerson(FallenHandle);
	Saved->bIncapacitated = false;   // 救回城就算得救（用户定甲）
	Saved->DownedTurn = INDEX_NONE;
	Saved->BoundReason = FMath::Max(Saved->BoundReason, 1.0f);   // 当场站起来，神性至少 1；之后按城里的恢复规则回血
	Saved->bRogue = false;   // 救回来就解除失控
	World.RefreshKnowledge(Civ);

	UE_LOG(LogTemp, Log, TEXT("[XW] %s carried the downed %s back to %s%s"), *MeName, *FallenName, *World.GetCities().Find(Nearest)->Name,
		bRogue ? *FString::Printf(TEXT(" (rogue, cost %d appeasements)"), Pay.Num()) : TEXT(""));
	if (OutCity) { *OutCity = Nearest; }
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::Rescued;
		E.Person = FallenHandle;
		E.Other = RescuerHandle;
		E.City = Nearest;
		XWEvents::Note(World, MoveTemp(E));
	}
	XWBattle::AdvanceAll(World);
	return EFallenActionResult::Ok;
}

void TickDowned(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	const float Decay = FMath::Clamp(World.CombatParams.WoundedDecayPerTurn, 0.0f, 1.0f);
	const int32 Limit = FMath::Max(1, World.CombatParams.DownedDeathTurns);

	TArray<FPersonHandle> Dying;
	World.GetEntities().ForEachPersonMutable([Turn, Decay, Limit, &Dying](FPersonHandle Handle, FPerson& Person)
	{
		if (!Person.IsIncapacitated()) { Person.DownedTurn = INDEX_NONE; return; }
		if (!Person.IsOnMap()) { return; }   // 城里的人不算（救回城就算得救）
		if (Person.DownedTurn == INDEX_NONE) { Person.DownedTurn = Turn; }
		Person.WoundedTroops *= Decay;   // 倒下期间伤兵一直减少（率土式），不看交战状态
		if (Turn - Person.DownedTurn >= Limit) { Dying.Add(Handle); }
	});
	Dying.RemoveAll([&World](FPersonHandle H) { return IsExemptFromDownedDeath(World, H); });   // 正被献祭的不死（D-2a；献祭登记，解耦 J8）
	for (FPersonHandle Handle : Dying)   // ⚠️ 注册表序
	{
		const FPerson* P = World.GetEntities().FindPerson(Handle);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s was down for %d turns and died"), P ? *P->Name : TEXT("?"), Limit);
		if (P && P->IsMonster()) { MonsterSlain(World, Handle, FPersonHandle()); continue; }   // 怪物：掉落留在那一格，谁先站上去归谁（D-2a）
		World.KillPerson(Handle);   // 没有杀死者；装备照死亡规则掉在原地
	}
}


// ---------------------------------------------------------------------------
// ⭐ 每回合
// ---------------------------------------------------------------------------

/**
 * 这个人此刻在自己文明的哪座城里（2026-09-26 由 `IsInOwnCity` 改成返回是哪座城）。
 * 城里的市民算；站在自家市中心格上的也算。不在就返回无效句柄。
 */
static FCityHandle GetOwnCityOf(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person)
{
	if (Person.State == EPersonState::InCity)
	{
		return World.GetCities().GetCityOf(Handle);
	}
	if (!Person.IsOnMap()) { return FCityHandle(); }

	const FCityHandle Owner = World.GetCities().GetTileOwner(Person.TileIndex);
	const FCity* City = World.GetCities().Find(Owner);

	return (City && City->CenterTile == Person.TileIndex
		&& City->Civilization == Person.Civilization) ? Owner : FCityHandle();
}

/**
 * 这座城的征兵速度：城里英灵场上最好那栋密修所的 `DivinityRecoveryBonus`（远古密修所 20）。
 * 0 = 这座城没有英灵场或没有密修所 —— 伤兵不回、也不征兵（用户 2026-09-26 定）。
 */
static float GetRecruitRate(const FXWWorld& World, FCityHandle CityHandle)
{
	float Best = 0.0f;
	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetDistrictsOf(CityHandle, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = World.GetDistricts().Find(Handle);
		if (!District || District->Type != EDistrictType::Encampment) { continue; }

		for (const FDistrictBuilding& Building : District->Buildings)
		{
			if (const FBuildingDef* Def = XWBuilding::Find(Building.Id))
			{
				Best = FMath::Max(Best, Def->DivinityRecoveryBonus);
			}
		}
	}
	return Best;
}

void TickRecovery(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;

	int32 Recovered = 0;

	// --- 神性恢复 = 征兵链（2026-09-26 用户定，ER-6-5 3-c）---
	//
	//   掉的神性照旧分两份：92% 进伤兵池、8% 当场阵亡。回到自己的城、且城里有
	//   **英灵场 + 密修所**时：
	//
	//   ```
	//   ① 伤兵池   一回合全部回来，不花国库
	//   ② 阵亡那份 征兵 —— 每回合从**文明国库**的神性里补，最多补密修所给的量
	//              （远古密修所 20，对应初阶上限 100 → 5 回合补满）；国库不够就只补剩下的
	//   ```
	//   ⚠️ 神性不守恒，这里不记账（用户 2026-09-26：「神性账本本来就不用对上」）。
	//   ⚠️ 重伤者自己走不动 —— 靠**跟随队伍移动**被带回城（见 `FXWWorld::MovePersonTo`）。
	// 单人恢复：Cap = 这一回合最多回多少（伤兵池 + 征兵合计；< 0 不封顶）；返回实际回了多少
	auto RecoverOne = [&World, &Params, &Recovered](FPersonHandle Handle, FPerson& Person, FCityHandle City, float Cap) -> float
	{
		const FCombatStats Stats = XWCombatStats::GetStatsFor(Person, Params);
		if (Stats.MaxHealth <= 0.0f) { return 0.0f; }
		EnsureHealth(Person, Params);
		if (Person.GetHeldDivinity() >= Stats.MaxHealth) { return 0.0f; }

		const float RecruitRate = GetRecruitRate(World, City);
		if (RecruitRate <= 0.0f) { return 0.0f; }
		float Budget = Cap < 0.0f ? FLT_MAX : Cap;
		float Used = 0.0f;

		// ① 伤兵池：一回合回满（交战期间受额度限制）
		const float Healed = FMath::Min3(Person.WoundedTroops, Stats.MaxHealth - Person.GetHeldDivinity(), Budget);
		if (Healed > 0.0f)
		{
			Person.BoundReason += Healed;
			Person.WoundedTroops -= Healed;
			Budget -= Healed;
			Used += Healed;
		}

		// ② 阵亡那份：伤兵池空了才征兵，花文明国库
		const float Missing = Stats.MaxHealth - Person.GetHeldDivinity();
		if (Missing > 0.0f && Person.WoundedTroops <= 0.0f && Budget > 0.0f)
		{
			if (FCivilization* Civ = World.GetEntities().FindCivilization(Person.Civilization))
			{
				float& Stock = Civ->Treasury.Values[(int32)EYieldType::Divinity];
				const float Drawn = FMath::Min(FMath::Min3(RecruitRate, Missing, FMath::Max(0.0f, Stock)), Budget);
				if (Drawn > 0.0f)
				{
					Stock -= Drawn;
					Person.BoundReason += Drawn;
					Used += Drawn;
				}
			}
		}

		// ⭐⭐ 回到线上就**站起来**（用户定：30%）
		if (Person.IsIncapacitated()
			&& Person.GetHeldDivinity() >= Stats.MaxHealth * Params.StandUpRatio)
		{
			Person.bIncapacitated = false;
			++Recovered;
		}
		return Used;
	};

	// ER-6-11d d3-c：被包围的城里的人不回；交战期间的城合计每回合最多回 `CityEngagedRecovery`（先给承受守军，再按市民顺序）
	TSet<FPersonHandle> Done;
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			const bool bSurrounded = XWCityDefense::IsSurrounded(World, CityHandle);
			const bool bEngaged = XWCityDefense::IsEngaged(World, CityHandle);
			if (!bSurrounded && !bEngaged) { continue; }
			TArray<FPersonHandle> Order;
			if (const FPersonHandle Defender = XWCityDefense::GetDefender(World, CityHandle); Defender.IsSet()) { Order.Add(Defender); }
			for (FPersonHandle H : City->Citizens) { Order.AddUnique(H); }
			float Budget = GetCityEngagedRecovery(World, CityHandle);
			for (FPersonHandle H : Order)
			{
				Done.Add(H);
				if (bSurrounded || Budget <= 0.0f) { continue; }
				FPerson* P = World.GetEntities().FindPerson(H);
				if (P && GetOwnCityOf(World, H, *P) == CityHandle) { Budget -= RecoverOne(H, *P, CityHandle, Budget); }
			}
		}
	}

	World.GetEntities().ForEachPersonMutable(
		[&World, &Done, &RecoverOne](FPersonHandle Handle, FPerson& Person)
		{
			if (Done.Contains(Handle)) { return; }
			const FCityHandle City = GetOwnCityOf(World, Handle, Person);
			if (!City.IsSet()) { return; }
			RecoverOne(Handle, Person, City, -1.0f);
		});

	World.LastCombatReport.RecoveredCount += Recovered;
}


bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B)
{
	return XWRelations::AreHostile(World, A, B);   // 口径只有一处（World/Diplomacy.h）
}

const TCHAR* GetAttackResultName(EAttackResult Result)
{
	switch (Result)
	{
	case EAttackResult::Ok:            return XWText::Ptr(TEXT("Enum.EAttackResult.Ok"));
	case EAttackResult::NoAttacker:    return XWText::Ptr(TEXT("Enum.EAttackResult.NoAttacker"));
	case EAttackResult::NotOnMap:      return XWText::Ptr(TEXT("Enum.EAttackResult.NotOnMap"));
	case EAttackResult::Incapacitated: return XWText::Ptr(TEXT("Enum.EAttackResult.Incapacitated"));
	case EAttackResult::NoAttacksLeft: return XWText::Ptr(TEXT("Enum.EAttackResult.NoAttacksLeft"));
	case EAttackResult::NoTarget:      return XWText::Ptr(TEXT("Enum.EAttackResult.NoTarget"));
	case EAttackResult::NotHostile:    return XWText::Ptr(TEXT("Enum.EAttackResult.NotHostile"));
	case EAttackResult::OutOfRange:    return XWText::Ptr(TEXT("Enum.EAttackResult.OutOfRange"));
	case EAttackResult::CliffBlocked:  return XWText::Ptr(TEXT("Enum.EAttackResult.CliffBlocked"));
	case EAttackResult::NotYourTurn:   return XWText::Ptr(TEXT("Enum.EAttackResult.NotYourTurn"));
	case EAttackResult::NothingToDo:   return XWText::Ptr(TEXT("Enum.EAttackResult.NothingToDo"));
	case EAttackResult::CityDefenseEmpty: return XWText::Ptr(TEXT("Enum.EAttackResult.CityDefenseEmpty"));
	case EAttackResult::CityCannotShoot:  return XWText::Ptr(TEXT("Enum.EAttackResult.CityCannotShoot"));
	default:                           return XWText::Ptr(TEXT("Enum.EAttackResult.Default"));
	}
}

EAttackResult Attack(FXWWorld& World, FPersonHandle AttackerHandle, int32 TargetTile, FAttackReport* OutReport)
{
	FActOrder Order;
	Order.AttackTile = TargetTile;
	FActReport Report;
	const EAttackResult Result = Act(World, AttackerHandle, Order, &Report);
	if (OutReport) { *OutReport = Report.Attack; }
	return Result;
}

void TickEngagement(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	const float Decay = FMath::Clamp(World.CombatParams.WoundedDecayPerTurn, 0.0f, 1.0f);
	const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
	World.GetEntities().ForEachPersonMutable([Turn, Decay, Window](FPersonHandle, FPerson& Person)
	{
		// 交手的那回合起算，连续 Window 回合没交手 = 脱战，脱战后不再掉（用户定）
		if (Person.WoundedTroops <= 0.0f || Person.LastEngagedTurn == INDEX_NONE || Person.IsIncapacitated()) { return; }   // 倒下的归 TickDowned
		if (Turn - Person.LastEngagedTurn >= Window) { return; }
		Person.WoundedTroops *= Decay;
	});
}

// ---------------------------------------------------------------------------
// 失控者（ER-6-11d d1-g）
// ---------------------------------------------------------------------------

/** 这个失控者 Radius 格内站着的敌对者所在格，按（距离，格号）排 —— 确定性 */
static void GatherRogueTargets(const FXWWorld& World, FPersonHandle RogueHandle, int32 Radius, TArray<int32>& Out)
{
	Out.Reset();
	const FPerson* Rogue = World.GetEntities().FindPerson(RogueHandle);
	if (!Rogue || Radius <= 0) { return; }
	const FHexGrid& Grid = World.GetGrid();
	TArray<int32> Disk;
	Grid.GetSpiral(Rogue->TileIndex, Radius, Disk);
	for (int32 T : Disk)
	{
		if (T == Rogue->TileIndex) { continue; }
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsStanding() && AreHostile(World, *Rogue, *P) && !XWBattleState::IsNonCombatant(World, H)) { Out.Add(T); break; }
		}
	}
	const int32 From = Rogue->TileIndex;
	Out.Sort([&Grid, From](int32 A, int32 B)
	{
		const int32 DA = Grid.GetDistance(From, A), DB = Grid.GetDistance(From, B);
		return DA != DB ? DA < DB : A < B;
	});
}

/** 射程内挑最近的打一下 */
static bool RogueTryAttack(FXWWorld& World, FPersonHandle RogueHandle)
{
	TArray<int32> Targets;
	GatherRogueTargets(World, RogueHandle, GetAttackRange(World, RogueHandle), Targets);
	for (int32 T : Targets)   // 最近的打不到（断崖）就换下一个
	{
		if (Attack(World, RogueHandle, T) == EAttackResult::Ok)
		{
			++World.LastCombatReport.RampageCount;
			return true;
		}
	}
	return false;
}

bool RogueAct(FXWWorld& World, FPersonHandle RogueHandle)
{
	const FPerson* Rogue = World.GetEntities().FindPerson(RogueHandle);
	if (!Rogue || !Rogue->bRogue || !Rogue->IsOnMap() || !Rogue->IsStanding()) { return false; }

	if (RogueTryAttack(World, RogueHandle)) { return true; }

	// 射程内没人：朝追击半径内最近的人走（走到他旁边能站的格，按离自己的距离挑），一格一格按移动力走
	const FHexGrid& Grid = World.GetGrid();
	TArray<int32> Targets;
	GatherRogueTargets(World, RogueHandle, World.CombatParams.RogueChaseRadius, Targets);
	const FMovementCostParams Move = World.GetMovementParamsFor(RogueHandle);
	for (int32 TargetTile : Targets)
	{
		const int32 From = World.GetEntities().FindPerson(RogueHandle)->TileIndex;
		TArray<int32> Around;
		Grid.GetNeighbors(TargetTile, Around);
		Around.RemoveAll([&World, RogueHandle, &Move](int32 T)
		{
			return !XWMovement::IsStandable(World.GetMap(), T, Move) || !World.CanStandAt(RogueHandle, T);
		});
		Around.Sort([&Grid, From](int32 A, int32 B)
		{
			const int32 DA = Grid.GetDistance(From, A), DB = Grid.GetDistance(From, B);
			return DA != DB ? DA < DB : A < B;
		});
		for (int32 Goal : Around)
		{
			const FPathResult Path = World.PlanPath(RogueHandle, Goal, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
			if (!Path.bSuccess || Path.GetStepCount() == 0) { continue; }
			bool bMoved = false;
			for (int32 Step = 1; Step < Path.Tiles.Num(); ++Step)
			{
				if (!World.MovePersonTo(RogueHandle, Path.Tiles[Step])) { break; }
				bMoved = true;
				if (World.GetEntities().FindPerson(RogueHandle)->MovementLeft <= 0.0f) { break; }
			}
			if (bMoved)
			{
				RogueTryAttack(World, RogueHandle);
				return true;
			}
		}
	}
	return false;
}

float GetCityEngagedRecovery(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const float Bonus = City ? XWCreeds::GetEffect(World, City->Civilization, TEXT("EngagedRecoveryBonus")) : 0.0f;
	return FMath::Max(0.0f, World.CombatParams.CityEngagedRecovery + Bonus);
}

/**
 * 神迹回血（ER-4-5c）：相邻休整满血（静海 · 眠眼湖）与到过就能回复（回春泉）。
 * 神性不在理性守恒的账里，直接回，不扣国库（用户 2026-10-02 定）。倒下的人不算。
 */
static void TickLandmarkHealing(FXWWorld& World)
{
	const FCombatParams& Params = World.CombatParams;
	const float VisitRecovery = World.LandmarkParams.VisitRecoveryPerTurn;
	const FWorldMap& Map = World.GetMap();
	const FHexGrid& Grid = World.GetGrid();
	World.GetEntities().ForEachPersonMutable(
		[&](FPersonHandle Handle, FPerson& Person)
		{
			if (Person.IsIncapacitated()) { return; }
			const bool bOnMap = Person.IsOnMap();
			if (bOnMap && XWLandmarks::IsNextTo(Map, Grid, Person.TileIndex, ELandmarkEffect::HealAnywhereOnVisit, /*bIncludeSelf*/ true))
			{
				Person.bLandmarkRecovery = true;
			}
			const FCombatStats Stats = XWCombatStats::GetStatsFor(Person, Params);
			if (Stats.MaxHealth <= 0.0f) { return; }
			EnsureHealth(Person, Params);
			const float Missing = Stats.MaxHealth - Person.GetHeldDivinity();
			if (Missing <= 0.0f) { return; }
			auto Heal = [&Person](float Amount)
			{
				Person.BoundReason += Amount;
				Person.WoundedTroops = FMath::Max(0.0f, Person.WoundedTroops - Amount);
			};
			// 相邻休整满血：这回合没动（移动力没少）也没打（攻击次数没少）
			if (bOnMap && Person.MovementLeft >= Person.MaxMovement && Person.AttacksLeft >= Params.AttacksPerTurn
				&& XWLandmarks::IsNextTo(Map, Grid, Person.TileIndex, ELandmarkEffect::FullHealAdjacent, /*bIncludeSelf*/ false))
			{
				Heal(Missing);
				return;
			}
			// 到过就能回复：在任何文明的城的领土里（城里也算）
			if (Person.bLandmarkRecovery && VisitRecovery > 0.0f)
			{
				const bool bInTerritory = bOnMap ? World.GetCities().GetTileOwner(Person.TileIndex).IsSet() : World.GetCities().GetCityOf(Handle).IsSet();
				if (bInTerritory) { Heal(FMath::Min(VisitRecovery, Missing)); }
			}
		});
}

void TickCombat(FXWWorld& World)
{
	World.LastCombatReport.Reset();

	// 顺序：自愈在最前（这一回合刚站起来的人应该能动手）
	TickRecovery(World);
	MonsterTickRecovery(World);   // 怪物脱战后原地休整（ER-6-11d d4-a）
	TickLandmarkHealing(World);        // 神迹回血（ER-4-5c）
	// ⚠️ 没有开战决策（旧 H-53）
	// 失控者不在这里动：交战中的按出手队列轮到时自动行动，自由的在结算末尾 `XWBattle::BeginRound` 里行动（d2-a）
	TickEngagement(World);   // 交战状态下伤兵池衰减（ER-6-11d d1-b）
	TickDowned(World);       // 倒下满 5 回合直接死（ER-6-11d d1-e）
}

// ---------------------------------------------------------------------------
// 怪物钩子（解耦 J7）：怪物在 `Monsters.cpp` 登记
// ---------------------------------------------------------------------------

namespace
{
	FCombatMonsterHooks& CombatMonsterHooks() { static FCombatMonsterHooks Hooks; return Hooks; }
	TArray<FDownedDeathExemption>& DownedDeathExemptions() { static TArray<FDownedDeathExemption> List; return List; }
}

void AddDownedDeathExemption(FDownedDeathExemption Exemption)
{
	if (Exemption) { DownedDeathExemptions().Add(Exemption); }
}

bool IsExemptFromDownedDeath(const FXWWorld& World, FPersonHandle Person)
{
	for (FDownedDeathExemption Exemption : DownedDeathExemptions())
	{
		if (Exemption(World, Person)) { return true; }
	}
	return false;
}

void SetMonsterHooks(const FCombatMonsterHooks& Hooks)
{
	CombatMonsterHooks() = Hooks;
}

void MonsterAct(FXWWorld& World, FPersonHandle Monster)
{
	if (CombatMonsterHooks().Act) { CombatMonsterHooks().Act(World, Monster); }
}

void MonsterSlain(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer)
{
	if (CombatMonsterHooks().Slay) { CombatMonsterHooks().Slay(World, Monster, Killer); }
}

void MonsterTickRecovery(FXWWorld& World)
{
	if (CombatMonsterHooks().TickRecovery) { CombatMonsterHooks().TickRecovery(World); }
}

void ResolveMonsterDeaths(FXWWorld& World)
{
	if (CombatMonsterHooks().ResolveDeaths) { CombatMonsterHooks().ResolveDeaths(World); }
}

} // namespace XWCombat
