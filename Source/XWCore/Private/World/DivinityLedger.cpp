// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityLedger.h"

#include "World/DivinityLeak.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Movement/MapOccupancy.h"
#include "World/XWWorld.h"

FString FDivinityAudit::ToString() const
{
	return FString::Printf(
		TEXT("神 %.1f｜人 %.1f｜国库 %.1f｜城 %.1f｜设施 %.1f｜"
			 "散落 %.1f｜在途 %.1f｜散逸 %.1f｜⭐凝入序列 %.1f"
			 "  =  %.1f（应为 %.1f，误差 %.4f）%s"),
		HeldByGods, HeldByPeople, InTreasuries, InCities, InFacilities,
		Scattered, InTransit, Dissipated, ConsumedByRank,
		Total, Expected, GetError(),
		Created > 0.0f
			? *FString::Printf(TEXT("  ⚠️ 其中凭空造出 %.1f"), Created)
			: TEXT(""));
}


namespace XWDivinityLedger
{

void EstablishBaseline(FXWWorld& World)
{
	// ⭐ 基准 = 开局所有神持有的神性之和。
	//
	// ⚠️ 必须在 `CreatePantheon` **之后**调 —— ⭐ 那时神性才刚发下去；
	//    ⚠️ 在那之前调会记下一个 0，然后**每一回合审计都红**。
	float Total = 0.0f;
	World.GetGods().ForEachGod(
		[&Total](FGodHandle, const FGod& God) { Total += God.Divinity; });

	World.DivinityLedger.TotalDivinity = Total;
	World.DivinityLedger.Dissipated = 0.0f;
	World.DivinityLedger.ConsumedByRank = 0.0f;
	World.DivinityLedger.Created = 0.0f;
}

FDivinityAudit Audit(const FXWWorld& World)
{
	FDivinityAudit Result;

	// --- ⭐ 神持有 ---
	World.GetGods().ForEachGod(
		[&Result](FGodHandle, const FGod& God)
		{
			Result.HeldByGods += God.Divinity;
		});

	// --- ⭐ 人体内承载的 ---
	//
	//   ⚠️ `GetHeldDivinity()` **恒等于 `BoundReason`** —— 承载 N 点神性
	//      就绑住 N 点理性。⭐ 所以这一栏在理性账本里也有一份对应，
	//      两边同时对得上才说明记账没错。
	World.GetEntities().ForEachPerson(
		[&Result](FPersonHandle, const FPerson& Person)
		{
			Result.HeldByPeople += Person.GetHeldDivinity();
		});

	// --- ⭐ 文明国库 ---
	World.GetEntities().ForEachCivilization(
		[&Result](FCivilizationHandle, const FCivilization& Civ)
		{
			Result.InTreasuries += Civ.Treasury.Get(EYieldType::Divinity);
		});

	// --- ⭐ 城里的储备 + 设施占的 ---
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);

		for (FCityHandle Handle : Cities)   // ⚠️ 按槽位顺序 —— 确定性
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (!City) { continue; }

			Result.InCities += City->StoredDivinity;

			// ⭐⭐ 设施**真的持有**神性：建神迹时扣的那一笔
			//    正好等于 `Def.DivinityLoad`（见 `ProductionQueue.cpp`）——
			//    ⚠️ 所以它是一栏账，不是一个"压力指标"。
			//
			// ⚠️⚠️ 必须走 `GetCityDivinityHeld` 而**不是** `GetCityDivinityLoad`：
			//    ⭐ 后者 2026-09-11 起只算还在运转的设施（那是"占不占位置"），
			//       ⚠️ 而**停摆的楼里那笔神性还在** —— 用错一个，
			//       审计会把一栋失效的神性仓库报成"凭空消失 2.0"。
			Result.InFacilities += World.GetDistricts().GetCityDivinityHeld(Handle);
		}
	}

	// --- ⭐ 散落在地图上的 ---
	Result.Scattered = GetTotalScattered(World);

	// --- ⭐⭐ 在路上的外泄（M6.8）---
	//
	//   ⚠️ 人接不住的那份神性变成一次外泄事件，⭐ 而外泄攒到回合结算
	//      才统一处理 —— 在那之前它既不在神身上、也不在人身上。
	for (const FDivinityLeak& Leak : World.QueuedLeaks)
	{
		Result.InTransit += Leak.Amount;
	}

	// --- ⭐⭐ 累计散逸 —— 流回阿撒托斯 ---
	Result.Dissipated = World.DivinityLedger.Dissipated;
	Result.ConsumedByRank = World.DivinityLedger.ConsumedByRank;

	Result.Total = Result.HeldByGods + Result.HeldByPeople + Result.InTreasuries
		+ Result.InCities + Result.InFacilities + Result.Scattered
		+ Result.InTransit + Result.Dissipated + Result.ConsumedByRank;

	Result.Created = World.DivinityLedger.Created;

	// ⚠️ 凭空造出来的算在**应该有多少**那一侧 ——
	//    ⭐ 于是审计不会因为一个已知缺口而变红，⚠️ 但那个数字看得见。
	Result.Expected = World.DivinityLedger.TotalDivinity + Result.Created;

	return Result;
}

float AuditConservation(const FXWWorld& World)
{
	return Audit(World).GetError();
}

void Dissipate(FXWWorld& World, float Amount)
{
	if (Amount <= 0.0f) { return; }
	World.DivinityLedger.Dissipated += Amount;
}

void NoteConsumedByRank(FXWWorld& World, float Amount)
{
	if (Amount <= 0.0f) { return; }
	World.DivinityLedger.ConsumedByRank += Amount;
}

void NoteInjected(FXWWorld& World, float Amount)
{
	if (Amount <= 0.0f) { return; }
	World.DivinityLedger.TotalDivinity += Amount;
}

// ---------------------------------------------------------------------------
// ⭐ 散落在地图上的神性
// ---------------------------------------------------------------------------

void Scatter(FXWWorld& World, int32 TileIndex, float Amount)
{
	if (Amount <= 0.0f) { return; }

	if (TileIndex == INDEX_NONE)
	{
		// ⚠️ 没有落脚点 —— ⭐ 那就只能散逸，**不能凭空丢掉**
		Dissipate(World, Amount);
		return;
	}

	World.ScatteredDivinity.FindOrAdd(TileIndex) += Amount;
}

float GetScatteredAt(const FXWWorld& World, int32 TileIndex)
{
	const float* Found = World.ScatteredDivinity.Find(TileIndex);
	return Found ? *Found : 0.0f;
}

float GetTotalScattered(const FXWWorld& World)
{
	float Total = 0.0f;
	for (const TPair<int32, float>& Pair : World.ScatteredDivinity)
	{
		Total += Pair.Value;
	}
	return Total;
}

float TakeScatteredAt(FXWWorld& World, int32 TileIndex, float Amount)
{
	float* Found = World.ScatteredDivinity.Find(TileIndex);
	if (!Found || Amount <= 0.0f) { return 0.0f; }

	const float Taken = FMath::Min(Amount, *Found);
	*Found -= Taken;

	// ⚠️ 取空了就把这一格从表里摘掉 —— ⭐ 否则一局跑下来这张表会长满全图
	if (*Found <= KINDA_SMALL_NUMBER)
	{
		World.ScatteredDivinity.Remove(TileIndex);
	}

	return Taken;
}

float TickScatteredAbsorption(FXWWorld& World)
{
	if (World.ScatteredDivinity.Num() == 0) { return 0.0f; }

	// ⚠️ 先拷一份格子清单 —— ⭐ 吸收会改这张表
	TArray<int32> Tiles;
	World.ScatteredDivinity.GetKeys(Tiles);
	Tiles.Sort();   // ⚠️ TMap 的顺序不定 —— ⭐ 排一下才可复现

	float TotalAbsorbed = 0.0f;

	for (int32 TileIndex : Tiles)
	{
		const float Available = GetScatteredAt(World, TileIndex);
		if (Available <= 0.0f) { continue; }

		// ⚠️ 拷一份站位名单 —— ⭐ 吸收可能让人失控、可能改动实体
		TArray<FPersonHandle> Standing(World.GetOccupancy().GetPeopleAt(TileIndex));
		if (Standing.Num() == 0) { continue; }

		for (FPersonHandle Handle : Standing)
		{
			const float Left = GetScatteredAt(World, TileIndex);
			if (Left <= 0.0f) { break; }

			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person) { continue; }

			// ⚠️ 神的化身不吸 —— ⭐ 它本来就是神性做的
			if (Person->IsAvatar()) { continue; }

			const float Bite = FMath::Min(Left,
				World.ScatteredDivinityParams.AbsorbPerTurn);

			// ⭐ 先从地上取走，再喂给人 —— ⚠️ 反过来的话，
			//    吸收失败时地上那份已经没了，⭐ 而那是凭空消失。
			const float Taken = TakeScatteredAt(World, TileIndex, Bite);
			if (Taken <= 0.0f) { break; }

			// ⭐⭐ 走世界层的封装 —— ⚠️ 它会判失控、会把接不住的那份泄出去。
			//    ⭐ 于是「一位神死过的地方」真的会变成一片走过去就会疯的土地。
			float Overflow = 0.0f;
			World.AbsorbDivinityFor(Handle, Taken, Overflow);

			TotalAbsorbed += Taken - Overflow;

			// ⭐ 接不住的那部分**已经在 `AbsorbDivinityFor` 里变成一次外泄了**
			//    （M6.8，用户指出）—— ⚠️ 这里不能再记，⭐ 记了就是记两次。
		}
	}

	return TotalAbsorbed;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 陨落释放（M6.7-3）
// ---------------------------------------------------------------------------

/** ⭐ 一位神的神性该散在哪儿 */
static int32 FindReleaseSite(const FGod& God, const FXWWorld& World)
{
	// ⚠️⚠️ 原先的首选是「它化身站过的那一格」——「神死在哪儿，神性就散在哪儿」。
	//    ⭐ 2026-09-19 化身删除，神再也不在地图上，那一档没有来源了。
	//    ⚠️ 于是**首都成了首选** —— ⏳ 等神的新死法定下来，
	//       「神性散在哪儿」多半要跟着一起重定。

	// ⭐ 首选：信徒文明的首都
	if (God.BelieverCivilization.IsSet())
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(God.BelieverCivilization, Cities);
		for (FCityHandle Handle : Cities)
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (City && City->bIsCapital) { return City->CenterTile; }
		}
	}

	// ⚠️ 都没有 —— ⭐ 调用方会把它当散逸处理（`Scatter` 收到 INDEX_NONE 就散逸）
	return INDEX_NONE;
}

float ReleaseOnFall(FGodHandle GodHandle, FXWWorld& World, FPersonHandle Slayer)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return 0.0f; }

	// ⚠️⚠️ 只释放一次 —— ⭐ 没有这道闸，每回合扫到它就再放一遍
	if (God->bDivinityReleased) { return 0.0f; }

	const float Total = God->Divinity;
	if (Total <= 0.0f)
	{
		God->bDivinityReleased = true;
		return 0.0f;
	}

	God->bDivinityReleased = true;
	God->Divinity = 0.0f;

	const int32 Site = FindReleaseSite(*God, World);
	const FCivilizationHandle Civ = God->BelieverCivilization;
	const FString GodName = God->Name;

	// ⭐ 各 1/3（2026-09-01 用户定的占位比例）
	const float Third = Total / 3.0f;

	float ToScatter = Third;
	float ToTreasury = Third;
	float ToSlayer = Total - Third - Third;   // ⚠️ 用减法收尾，别让浮点吃掉零头

	// --- ⭐ 弑神者那一份 ---
	//
	//   ⚠️⚠️ **没有弑神者就并入散落**（2026-09-05 用户定）——
	//      ⭐ 自爆倒计时死的、被拦截在地球外的，都没有弑神者。
	if (Slayer.IsSet() && World.GetEntities().FindPerson(Slayer))
	{
		float Overflow = 0.0f;
		World.AbsorbDivinityFor(Slayer, ToSlayer, Overflow);

		// ⭐ 弑神者接不住的那部分**已经变成一次外泄了**（M6.8）——
		//    ⚠️ 神性砸在一个扛不住的人身上，本来就该炸在他同伴中间。
	}
	else
	{
		ToScatter += ToSlayer;
		ToSlayer = 0.0f;
	}

	// --- ⭐ 留在原文明的国库 ---
	if (FCivilization* Civilization = World.GetEntities().FindCivilization(Civ))
	{
		Civilization->Treasury.Values[(int32)EYieldType::Divinity] += ToTreasury;
	}
	else
	{
		// ⚠️ 文明已经没了 —— ⭐ 那一份也散在地上，不能凭空消失
		ToScatter += ToTreasury;
		ToTreasury = 0.0f;
	}

	// --- ⭐ 散落在地图上 ---
	Scatter(World, Site, ToScatter);

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐⭐ %s 陨落，释放神性 %.1f —— "
			 "散落 %.1f｜留给原文明 %.1f｜弑神者 %.1f"),
		*GodName, Total, ToScatter, ToTreasury, ToSlayer);

	return Total;
}

// ---------------------------------------------------------------------------
// ⭐⭐ 登临神位（M6.7-4）
// ---------------------------------------------------------------------------

const TCHAR* GetApotheosisResultName(EApotheosisResult Result)
{
	switch (Result)
	{
	case EApotheosisResult::Done:                 return TEXT("登临神位");
	case EApotheosisResult::NotAngelKing:         return TEXT("不是天使之王");
	case EApotheosisResult::NoPathway:            return TEXT("没有途径");
	case EApotheosisResult::PathwayGodStillAlive: return TEXT("那条途径的神还活着");
	case EApotheosisResult::NotEnoughDivinity:    return TEXT("汲取不到足够的神性");
	default:                                      return TEXT("未知结果");
	}
}

/** ⭐ 这条途径现在的神（⚠️ 可能已经陨落） */
static FGodHandle FindGodOfPathway(const FXWWorld& World, FName Pathway)
{
	FGodHandle Result;
	World.GetGods().ForEachGod(
		[&Result, Pathway](FGodHandle Handle, const FGod& God)
		{
			// ⚠️ 只认**活着**的那位 —— ⭐ 一条途径上可以躺着好几位死神
			//    （旧神死了、新神登位、新神又死了…）
			if (!Result.IsSet() && God.Pathway == Pathway && God.IsAlive())
			{
				Result = Handle;
			}
		});
	return Result;
}

/** ⭐ 从人脚下与四周把散落的神性收上来 */
static float DrawScatteredAround(FXWWorld& World, int32 CenterTile,
	int32 Radius, float Wanted)
{
	if (Wanted <= 0.0f || CenterTile == INDEX_NONE) { return 0.0f; }

	TArray<int32> Spiral;
	World.GetGrid().GetSpiral(CenterTile, FMath::Max(0, Radius), Spiral);

	float Got = 0.0f;
	for (int32 TileIndex : Spiral)   // ⚠️ 螺旋顺序固定 —— 确定性
	{
		if (Got >= Wanted) { break; }
		Got += TakeScatteredAt(World, TileIndex, Wanted - Got);
	}
	return Got;
}

EApotheosisResult AscendToGodhood(FPersonHandle PersonHandle, FXWWorld& World,
	FGodHandle& OutNewGod)
{
	OutNewGod = FGodHandle();

	const FPerson* Read = World.GetEntities().FindPerson(PersonHandle);
	if (!Read) { return EApotheosisResult::NotAngelKing; }

	// ⚠️ 只有天使之王登得上去 —— ⭐ 因为**只有他容纳了一份特质**
	if (Read->Rank != ESequenceRank::AngelKing)
	{
		return EApotheosisResult::NotAngelKing;
	}

	const FName Pathway = World.GetPathwayOf(PersonHandle);
	if (Pathway.IsNone()) { return EApotheosisResult::NoPathway; }

	// ⚠️⚠️ **该途径原来的神必须已经死了**（2026-09-05 用户定的硬前提）。
	//    ⭐ 神 : 途径 = 1 : 1（L5-1）—— 这条前提就是那个 1:1 的守卫。
	if (FindGodOfPathway(World, Pathway).IsSet())
	{
		return EApotheosisResult::PathwayGodStillAlive;
	}

	// --- ⭐⭐ 汲取大量神性，把清醒度压到 0.5 ---
	//
	//   ⭐ 清醒度 = 理性 / 神性。他带上去的理性是 R，
	//      ⚠️ 要落在 0.5，就得吞下 **2R** 的神性。
	const float Reason = Read->ReasonCapacity;
	const float Already = Read->GetHeldDivinity();
	const float Wanted = Reason / FMath::Max(KINDA_SMALL_NUMBER,
		World.ApotheosisParams.TargetLucidity);

	const float Need = Wanted - Already;

	float Drawn = Already;
	if (Need > 0.0f)
	{
		Drawn += DrawScatteredAround(World, Read->TileIndex,
			World.ApotheosisParams.DrawRadius, Need);
	}

	// ⚠️ 汲取不够就登不上去 —— ⭐ 这是一道**真实的门槛**，
	//    不是走个过场：地上得先躺着一位神的遗产。
	if (Drawn < Wanted * World.ApotheosisParams.MinDrawRatio)
	{
		// ⚠️ 已经从地上拿起来的要**放回去**，别停在半空
		Scatter(World, Read->TileIndex, Drawn - Already);
		return EApotheosisResult::NotEnoughDivinity;
	}

	const FString Name = Read->Name;
	const FVector OldPosition = FVector::ZeroVector;

	// --- ⭐ 造新神 ---
	FGod NewGod;
	NewGod.Name = FString::Printf(TEXT("%s（登神）"), *Name);
	NewGod.Pathway = Pathway;   // ⭐ **继承同一条途径**（用户定：甲）

	// ⚠️⚠️ 他带上去的理性**转给新神**，⭐ 不还给犹格的池子 ——
	//    还回去的话新神一出生就是零理性，⚠️ 而那与"中度理性的旧日"正相反。
	NewGod.Reason = Reason;
	NewGod.Divinity = Drawn;

	// ⭐⭐ 成为**旧日**，不是古神（用户定）——
	//    ⚠️ 一位刚登位的新神是**疯的**，它得再被人驯化一遍。
	NewGod.State = EGodState::Outer;

	// ⭐ 旧日不在地上 —— 它挂在天空
	NewGod.Presence = EGodPresence::Star;
	NewGod.PantheonPosition = OldPosition;

	OutNewGod = World.GetGods().AddGod(MoveTemp(NewGod));

	// --- ⚠️⚠️ 那个人从世界上消失 ---
	//
	//   ⭐ **不能走 `KillPerson`** —— 那会把理性还回犹格的池子，
	//      而这份理性已经转给新神了，⚠️ 会被记两次，守恒当场破。
	{
		if (FPerson* Mutable = World.GetEntities().FindPerson(PersonHandle))
		{
			// ⭐ 手工清账：理性与绑定的神性都已经过户给新神了
			Mutable->ReasonCapacity = 0.0f;
			Mutable->BoundReason = 0.0f;

			if (Mutable->IsOnMap())
			{
				World.GetOccupancyMutable().OnPersonRemoved(
					PersonHandle, Mutable->TileIndex);
			}
		}
		World.GetEntities().RemovePerson(PersonHandle);
	}

	// ⭐ 摆到星图上 —— ⚠️ 零向量的距离恒为 0，会被当成"已经到了原点"
	if (FGod* Placed = World.GetGods().Find(OutNewGod))
	{
		if (Placed->PantheonPosition.IsNearlyZero())
		{
			Placed->PantheonPosition =
				FVector(World.PantheonParams.NearDistance, 0.0f, 0.0f);
		}
	}

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐⭐ 天使之王「%s」**登临神位** —— 汲取神性 %.1f，"
			 "理性 %.1f，清醒度 %.2f（⚠️ 成为**旧日**，不是古神）。"),
		*Name, Drawn, Reason, Drawn > 0.0f ? Reason / Drawn : 1.0f);

	return EApotheosisResult::Done;
}

} // namespace XWDivinityLedger
