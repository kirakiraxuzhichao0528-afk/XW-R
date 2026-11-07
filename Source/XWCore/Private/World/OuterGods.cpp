// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/OuterGods.h"
#include "Core/XWParams.h"
#include "World/ReasonPool.h"
#include "World/Era.h"
#include "World/Serenity.h"
#include "World/Stances.h"
#include "World/WorldMap.h"
#include "World/CombatStats.h"

#include "World/CivilizationBirth.h"
#include "World/Chronicle.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
// ⚠️ `Movement/MapOccupancy.h` 与 `Movement/MovementRules.h` 已移除
//    （2026-09-19）：只有找谈崩落脚点那段用得到，⭐ 而那段随化身删了。
#include "World/Pantheon.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetBarrierLiftReasonId(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return TEXT("None");
	case EBarrierLiftReason::Time:          return TEXT("Time");
	case EBarrierLiftReason::YogMadness:    return TEXT("YogMadness");
	default:                                return TEXT("Unknown");
	}
}

const TCHAR* GetBarrierLiftReasonName(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.None"));
	case EBarrierLiftReason::Time:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Time"));
	case EBarrierLiftReason::YogMadness:    return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.YogMadness"));
	default:                                return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Default"));
	}
}

namespace XWOuterGods
{

int32 CountQuasiGods(const FXWWorld& World)
{
	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count](FPersonHandle, const FPerson& Person)
		{
			if (Person.Rank == ESequenceRank::QuasiGod) { ++Count; }
		});
	return Count;
}

bool IsUnlocked(EExpulsion Kind, const FXWWorld& World)
{
	const FOuterGodParams& Params = World.OuterGodParams;

	switch (Kind)
	{
	case EExpulsion::Banish:
		// ⭐⭐ 驱逐**一开始就有** —— 用户定：前期只有主角一位不完整的
		//    准神，⚠️ 而它能做的只有驱逐。
		//    ⭐ 所以驱逐不看准神数量，只看犹格之力还剩几次。
		return true;

	case EExpulsion::Intercept:
		return CountQuasiGods(World) >= Params.QuasiGodsToIntercept;

	default:
		return false;
	}
}

/**
 * ⭐⭐ 刚进星辰态的神**挑一块投影地**（XY-4）。
 *
 * ⚠️⚠️ 提成一个函数是因为 `Arrive` 有**两条**通向 `Star` 的路
 *    （屏障挡住 / 交涉完），⭐ 两条都得投影 ——
 *    ⚠️ 只在其中一条里写的话，另一条来的神会**永远不发呓语**，
 *    ⭐⭐ 而那和"它还没到"长得一模一样，不报任何错。
 */
bool ProjectGod(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return false; }
	if (God->HasProjection()) { return true; }

	const int32 Site = ChooseProjectionTile(World, GodHandle);
	if (Site == INDEX_NONE)
	{
		// ⚠️⚠️ **必须出声。** ⭐ 静默的话症状是「这位神永远没人信」，
		//    而那与「它还没到」在画面上和日志里**完全一样**。
		//    ⏳ 下一回合它还在 Star，会再试一次。
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] %s arrived, but no spot on the map avoids overlapping existing murmurs; no projection or murmur this turn (retry next turn)."),
			*God->Name);
		return false;
	}

	God->ProjectionTile = Site;

	const FHexGrid& Grid = World.GetGrid();
	UE_LOG(LogTemp, Log,
		TEXT("[XW] %s murmur placed at tile %d (%d, %d): core %d tiles, murmur radius %d."),
		*God->Name, Site,
		Site % Grid.GetWidth(), Site / Grid.GetWidth(),
		1 + 3 * World.OuterGodParams.WhisperCoreRadius
			* (World.OuterGodParams.WhisperCoreRadius + 1),
		GetScaledWhisperRadius(World));
	return true;
}

bool Arrive(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->Presence != EGodPresence::Beyond) { return false; }

	// 屏障立着、撤了都只挂到天上（用户定：神不落地）；交涉 2026-11-07 删（D1-3，世界构造第十三节）
	God->Presence = EGodPresence::Star;
	ProjectGod(GodHandle, World);
	return true;
}



// ---------------------------------------------------------------------------
// ⭐⭐ 犹格的屏障（M6.6-R）
// ---------------------------------------------------------------------------

bool IsBarrierUp(const FXWWorld& World)
{
	return World.YogBarrier.bActive;
}

void LiftBarriers(FXWWorld& World, EBarrierLiftReason Reason, bool bBoth)
{
	FYogBarrier& Barrier = World.YogBarrier;
	const bool bInnerNow = Barrier.bActive;
	const bool bOuterNow = bBoth && !Barrier.bOuterLifted;
	if (!bInnerNow && !bOuterNow) { return; }
	const int32 Turn = World.GetTurnManager().GetCurrentTurn();
	if (bInnerNow)
	{
		Barrier.bActive = false;
		Barrier.bLifted = true;
		Barrier.LiftedTurn = Turn;
		Barrier.bOuterOpen = true;   // 内层撤去的那一刻外层开一道口
	}
	if (bOuterNow) { Barrier.bOuterLifted = true; }
	// 措辞是撤去，不是破碎：犹格的主动决策（失智那一次除外，日志照样写撤去）
	UE_LOG(LogTemp, Log, TEXT("[XW] Turn %d: Yog lifted the %s barrier (%s)."), Turn, bOuterNow ? TEXT("inner and outer") : TEXT("inner"), GetBarrierLiftReasonId(Reason));
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::BarrierLifted;
	Entry.SubjectName = GetBarrierLiftReasonName(Reason);
	Entry.Count = bOuterNow ? 2 : 1;   // 撤了几层
	XWChronicle::Note(World, MoveTemp(Entry));
}

bool TickBarrier(FXWWorld& World)
{
	// 两层屏障（2.0 落地 B0-6）：到第 InnerBarrierLiftYear 年（一回合一年）内层撤去、外层开一道口；原「首位准神诞生就撤」删了（主角开局就是准神）
	if (!World.YogBarrier.bActive) { return false; }
	if (World.GetTurnManager().GetCurrentTurn() < XWParams::Get<FReasonPoolParams>().InnerBarrierLiftYear) { return false; }
	LiftBarriers(World, EBarrierLiftReason::Time, false);
	return true;
}

int32 CountAwakeOnEarth(const FXWWorld& World)
{
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	int32 N = 0;
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (God && !God->bIsPlayerGod && God->Presence == EGodPresence::Earth && God->State == EGodState::Outer) { ++N; }
	}
	return N;
}

void TickEndings(FXWWorld& World)
{
	if (World.bGameOver) { return; }
	const FReasonPoolParams& P = XWParams::Get<FReasonPoolParams>();
	auto End = [&World](FName Cause, EChronicleKind Kind, const FString& Who)
	{
		World.bGameOver = true;
		World.EndingCause = Cause;
		World.EndingWho = Who;
		World.EndingSlayer.Reset();
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.SubjectName = Who;
		XWChronicle::Note(World, MoveTemp(Entry));
		UE_LOG(LogTemp, Display, TEXT("[XW] World's end: %s; game over"), *Cause.ToString());
	};
	// B0-5 犹格失智：理性（就是池子余额，`SyncPlayerGodReason` 刚同步过）低于理智线；不显示犹格理性的数（用户定）
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (!God || !God->bIsPlayerGod || God->IsLucid(P.SanityLine)) { continue; }
		LiftBarriers(World, EBarrierLiftReason::YogMadness, true);
		End(TEXT("YogMadness"), EChronicleKind::YogMadness, God->Name);
		return;
	}
	// B0-7 阿撒托斯苏醒：同时活在地上的外神到 WakeCount 位（消灭的、古神不算）
	if (P.WakeCount > 0 && CountAwakeOnEarth(World) >= P.WakeCount)
	{
		End(TEXT("AzathothWakes"), EChronicleKind::AzathothWakes, FString());
	}
}
// ---------------------------------------------------------------------------
// ⭐⭐ 呓语（XY-4 / XY-5，2026-09-21）
// ---------------------------------------------------------------------------

int32 GetWhisperRadius(const FOuterGodParams& Params)
{
	return FMath::Max(0, Params.WhisperCoreRadius)
		+ FMath::Max(0, Params.WhisperExtraRings);
}

int32 GetScaledWhisperRadius(const FXWWorld& World)
{
	const int32 Base = GetWhisperRadius(World.OuterGodParams);
	return FMath::Max(Base, FMath::RoundToInt(Base * FMath::Sqrt(XWWorldMap::GetMapScale(World))));
}

int32 GetWhisperRadius(const FXWWorld& World)
{
	const int32 Base = GetWhisperRadius(World.OuterGodParams);
	const int32 Scaled = GetScaledWhisperRadius(World);
	if (Scaled <= Base) { return Base; }
	TArray<int32> Tiles;
	World.GetGods().ForEachGod([&Tiles](FGodHandle, const FGod& G) { if (G.HasProjection() && G.IsAlive()) { Tiles.Add(G.ProjectionTile); } });
	int32 Closest = MAX_int32;
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		for (int32 J = I + 1; J < Tiles.Num(); ++J) { Closest = FMath::Min(Closest, World.GetGrid().GetDistance(Tiles[I], Tiles[J])); }
	}
	const int32 Cap = Closest == MAX_int32 ? Scaled : (Closest - 1) / 2;   // 两圈不共用格子：2R + 1 ≤ 距离
	return FMath::Max(Base, FMath::Min(Scaled, Cap));
}

int32 ChooseProjectionTile(const FXWWorld& World, FGodHandle Self)
{
	const FHexGrid& Grid = World.GetGrid();
	const int32 TileCount = Grid.GetTileCount();
	if (TileCount <= 0) { return INDEX_NONE; }

	const int32 Radius = GetScaledWhisperRadius(World);   // 大地图放大后的半径（2026-10-07）：投影点按它隔开

	// ⭐⭐ 不重叠的最小间距。两个圈各占半径 R，圆心距 2R 时**边界相切**，
	//    ⚠️ 相切就已经共用一圈格子了 —— ⭐ 所以要 2R + 1。
	const int32 MinSeparation = 2 * Radius + 1;

	// ⭐ 先收齐**已经投影**的神的位置（⚠️ 排除自己）
	TArray<int32> Taken;
	World.GetGods().ForEachGod(
		[&Taken, Self](FGodHandle Handle, const FGod& Other)
		{
			if (Handle == Self) { return; }
			if (Other.HasProjection()) { Taken.Add(Other.ProjectionTile); }
		});

	// ⭐ 每个合格候选记下三样：它是哪格、圈里多少陆地、离最近的已投影神多远
	struct FCandidate { int32 Tile = INDEX_NONE; int32 Land = 0; int32 NearestGod = 0; };
	TArray<FCandidate> Candidates;
	int32 BestLand = -1;

	TArray<int32> Disk;

	// ⚠️ 按下标升序扫全图 —— ⭐ 确定性，不依赖任何随机源。
	//    ⚠️⚠️ 开销是 O(格数 × 圈内格数) ≈ 2400 × 61 ≈ 15 万，
	//    ⭐ 但它**只在一位神降临时算一次**，不是每回合。
	for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
	{
		// --- ⭐ 硬条件：与所有已投影的神都不重叠 ---
		int32 Nearest = TNumericLimits<int32>::Max();
		for (int32 Other : Taken)
		{
			Nearest = FMath::Min(Nearest, Grid.GetDistance(TileIndex, Other));
		}
		if (Nearest < MinSeparation) { continue; }

		// --- ⭐ 呓语区里有多少格陆地 ---
		//
		//   ⭐ 为什么数陆地：呓语含水域，但**人只站在陆地上** ——
		//      ⚠️ 落在大洋正中央的神一个人也罩不到，那一局它就白来了。
		Grid.GetSpiral(TileIndex, Radius, Disk);

		int32 Land = 0;
		for (int32 Cell : Disk)
		{
			if (!Grid.IsValidIndex(Cell)) { continue; }
			if (!World.GetMap().GetTile(Cell).IsWater()) { ++Land; }
		}

		Candidates.Add({ TileIndex, Land, Nearest });
		BestLand = FMath::Max(BestLand, Land);
	}

	if (Candidates.Num() == 0) { return INDEX_NONE; }

	// --- ⭐⭐ 两级排序（旧 H-91，2026-09-21 用户定）---
	//
	//   ① 陆地数 ≥ 最优 × 容差 的都算「够好」      ⭐ 用户定「优先陆地多」
	//   ② 在「够好」里挑**离已有投影最远**的         ⭐ 用户定「离已有的神远一点」
	//   ③ 再平手：陆地多的；再平手：下标小的        ⭐ 确定性
	//
	//   ⚠️⚠️ 陆地仍是**排序依据不是过滤器**：「够好」的门槛是**相对最优候选**的，
	//      ⭐ 所以地形再差也总有候选入选 —— 不会出现「明明有地方可落却一个都挑不出」。
	//
	//   ⚠️ 第一位降临的神没有「已有投影」可比，`NearestGod` 全是 int 上限，
	//      ⭐ ② 对它不起作用，自然退化成「挑陆地最多的」。
	const float Tolerance = FMath::Clamp(World.OuterGodParams.ProjectionLandTolerance, 0.0f, 1.0f);
	const int32 LandFloor = FMath::CeilToInt(BestLand * Tolerance);

	const FCandidate* Best = nullptr;
	for (const FCandidate& C : Candidates)   // ⚠️ 已按下标升序 —— 严格比较即「平手取下标小」
	{
		if (C.Land < LandFloor) { continue; }

		if (!Best
			|| C.NearestGod > Best->NearestGod
			|| (C.NearestGod == Best->NearestGod && C.Land > Best->Land))
		{
			Best = &C;
		}
	}

	return Best ? Best->Tile : INDEX_NONE;
}

int32 TickWhisper(FXWWorld& World)
{
	// 第一版落地 L5c：呓语只是背景——圈里无归属的凡人每回合对这位外神信仰度 + `WhisperFaithPerTurn`，封顶 `WhisperFaithCap`（30）；
	// 不让人改信（封顶在 50 以下）、不引人走。改信靠先知与人传人（文明诞生、立场）
	struct FWhisperer { FGodHandle Handle; int32 Tile = INDEX_NONE; };
	TArray<FWhisperer> Whisperers;
	World.GetGods().ForEachGod([&Whisperers](FGodHandle Handle, const FGod& God)
	{
		if (!God.HasProjection() || !God.IsAlive()) { return; }   // 陨落的神不发呓语
		Whisperers.Add({ Handle, God.ProjectionTile });
	});
	if (Whisperers.Num() == 0) { return 0; }

	const int32 Radius = GetWhisperRadius(World);
	const FHexGrid& Grid = World.GetGrid();
	const FFaithParams& FP = World.FaithParams;
	TArray<FPersonHandle> Candidates;
	World.GetEntities().ForEachPerson([&Candidates](FPersonHandle Handle, const FPerson& Person)
	{
		// 只影响无归属的凡人（亚当是准神；怪物没有理性；入了文明的人走改信那一套）
		if (Person.Rank != ESequenceRank::Mortal || Person.IsMonster() || Person.Civilization.IsSet() || Person.TileIndex == INDEX_NONE) { return; }
		Candidates.Add(Handle);
	});

	int32 Touched = 0;
	for (FPersonHandle Handle : Candidates)   // 按槽位顺序 —— 确定性
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }
		FGodHandle Hit;   // 呓语圈不重叠：至多命中一位
		for (const FWhisperer& W : Whisperers) { if (Grid.GetDistance(W.Tile, Person->TileIndex) <= Radius) { Hit = W.Handle; break; } }
		if (!Hit.IsSet()) { continue; }
		const float Room = FP.WhisperFaithCap - XWStances::GetFaith(World, Handle, Hit);
		if (Room <= 0.0f) { continue; }
		XWStances::AddFaith(World, Handle, Hit, FMath::Min(Room, FP.WhisperFaithPerTurn / FMath::Max(KINDA_SMALL_NUMBER, XWSerenity::GetResist(World, Handle))), TEXT("Whisper"));   // 心防：心气低的人加得快
		++Touched;
	}
	return Touched;
}

int32 TickApproach(FXWWorld& World)
{
	const FOuterGodParams& Params = World.OuterGodParams;

	const float Speed = Params.BaseApproachPerTurn;   // 响动推速 2026-11-07 删（D1-1）

	// ⚠️ 先收集句柄再处理 —— ⭐ `Arrive` 会造人、会改注册表，
	//    在遍历里改是自找麻烦。⚠️ 按槽位顺序，确定性。
	TArray<FGodHandle> Handles;
	World.GetGods().GetAllGods(Handles);

	TArray<FGodHandle> Arriving;

	for (FGodHandle Handle : Handles)
	{
		FGod* God = World.GetGods().Find(Handle);
		if (!God || God->Presence != EGodPresence::Beyond) { continue; }
		if (!God->IsAlive()) { continue; }

		const float Distance = God->GetPantheonDistance();

		if (Distance <= Params.ArrivalDistance)
		{
			Arriving.Add(Handle);
			continue;
		}

		// ⭐⭐ 「逼近」= **星图坐标朝原点移动** —— ⚠️ 不另造一套距离（M6.1）
		const float NewDistance = FMath::Max(0.0f, Distance - Speed);
		if (Distance > KINDA_SMALL_NUMBER)
		{
			God->PantheonPosition *= (NewDistance / Distance);
		}

		if (NewDistance <= Params.ArrivalDistance)
		{
			Arriving.Add(Handle);
		}
	}

	for (FGodHandle Handle : Arriving)
	{
		Arrive(Handle, World);
	}

	return Arriving.Num();
}


// ⚠️ 2026-09-27（ER-6-11d d1-d）：`SlayGod`（拿旧 3v3 演算器打神的临时替身）删除。打神挂起（Q-044）：
//    以后做一张星空地图，照地面战斗的准则打，不设特别规则（用户定）。靠 Git 兜底。

EExpulsionResult Expel(FGodHandle GodHandle, EExpulsion Kind, FXWWorld& World,
	const TArray<FPersonHandle>& Attackers)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return EExpulsionResult::NoSuchGod; }

	if (!IsUnlocked(Kind, World)) { return EExpulsionResult::NotUnlocked; }

	const FOuterGodParams& Params = World.OuterGodParams;

	switch (Kind)
	{
	case EExpulsion::Banish:
	{
		// ⚠️⚠️ **原先驱逐的是"站在地上"的神**，天上的星辰不必赶 ——
		//    ⭐ 2026-09-19 神不再落地，"站在地上"这个条件**没有了对象**。
		//
		//   ⏳ 用户 2026-09-19：「驱逐这个先不管」——
		//      ⚠️ 所以这里**没有重新设计**，只做了最小改动：把条件改判**星辰**，
		//         也就是"它已经到了"。⭐ 否则这个分支会永远返回「位置不对」，
		//         而它花的是「犹格之力整局九次」——⚠️⚠️ 一条主线机制
		//         就那样**不报错地关掉**了，正是这个项目栽过很多次的坑。
		//   ⚠️ 真正该定的是「神只能在天上时，驱逐还意味着什么」。
		if (God->Presence != EGodPresence::Star)
		{
			return EExpulsionResult::WrongPresence;
		}

		// 犹格之力（整局九次）2026-10-25 删了（Q-043：犹格不再直接动手）；驱逐降临以后怎么走以后和外神降临一起重做

		// ⭐⭐ 推回场外 —— ⚠️⚠️ **它会回来**（2026-09-05 用户定）。
		//    这不是驱逐失败，是这个机制的形状：
		//    ⭐ 前期你赶得走它一次，但赶不掉它。
		God->Presence = EGodPresence::Beyond;
		++God->BanishCount;

		const float Distance = God->GetPantheonDistance();
		if (Distance > KINDA_SMALL_NUMBER)
		{
			God->PantheonPosition *= (Params.BanishDistance / Distance);
		}
		else
		{
			// ⚠️ 正好落在原点上 —— ⭐ 给一个确定的方向，别留个零向量
			//    （零向量会让它**永远到达**，每回合触发一次降临）
			God->PantheonPosition = FVector(Params.BanishDistance, 0.0f, 0.0f);
		}

		return EExpulsionResult::Done;
	}

	// ⚠️⚠️ **没有「杀死一位神」这个手段** —— ⭐ 驱逐赶得走它，但赶不掉它。
	//    ⏳ 神会死，但会是另一套设计。🔗 已关的挂起

	case EExpulsion::Intercept:
	{
		// ⭐⭐ 拦截 = **在地球外解决** —— ⚠️ 所以它必须还在场外
		if (God->Presence != EGodPresence::Beyond)
		{
			return EExpulsionResult::WrongPresence;
		}

		if (Attackers.Num() == 0) { return EExpulsionResult::NoAttackers; }

		// ⚠️ 2026-09-27（ER-6-11d d1-d）：打神挂起（Q-044）—— 旧的「临时场外替身 + 3v3 演算器」随演算器退役删除；
		//    以后做星空地图，照地面战斗的准则打（用户定）。现在拦截不开打。
		(void)GodHandle;
		UE_LOG(LogTemp, Log, TEXT("[XW] Intercepted %s: god fights on hold (Q-044, waiting for the star map); no fight this time"), *God->Name);
		return EExpulsionResult::Suspended;
	}

	default:
		return EExpulsionResult::WrongPresence;
	}
}



} // namespace XWOuterGods
