// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Items.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/AppeasementTypes.h"
#include "World/Gathering.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

namespace XWItems
{

// ---------------------------------------------------------------------------
// ⭐ 造与毁
// ---------------------------------------------------------------------------

FItemHandle Create(FXWWorld& World, FName DefId, const FItemLocation& Where)
{
	const FItemDef* Def = FindDef(DefId);

	// ⚠️ 内容表里没有这一行 —— ⭐ 那是内容缺失，不是"没有限制"。
	//    ⚠️ 悄悄造一件出来会让它永远查不到能力位。
	if (!Def)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] ⚠️ 想造一件「%s」，⭐ 但道具内容表里没有这一行。"),
			*DefId.ToString());
		return FItemHandle();
	}

	FItemInstance Instance;
	Instance.DefId = DefId;
	Instance.Where = Where;

	return World.Items.Add(MoveTemp(Instance));
}


FItemHandle PlaceInstance(FXWWorld& World, FItemInstance&& Instance,
	const FItemLocation& Where)
{
	Instance.Where = Where;
	return World.Items.Add(MoveTemp(Instance));
}

bool Destroy(FXWWorld& World, FItemHandle Handle)
{
	FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return false; }

	// --- ⚠️⚠️ 凝固的理性**要还给犹格** ---
	//
	//   ⭐ 这是**唯一正确**的销毁路径。⚠️ 直接从注册表抹掉 = 凭空毁理性，
	//      ⭐ 而守恒审计会当场抓到（M7.6 之前那个 50 点的洞就是这么来的）。
	if (Item->StoredReason > 0.0f)
	{
		World.GetReasonPool().Deposit(Item->StoredReason);
		Item->StoredReason = 0.0f;
	}

	return World.Items.Remove(Handle);
}

// ---------------------------------------------------------------------------
// ⭐⭐ 搬运
// ---------------------------------------------------------------------------

bool CanMoveTo(const FXWWorld& World, FItemHandle Handle, const FItemLocation& To)
{
	const FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return false; }

	const FItemDef* Def = FindDef(Item->DefId);
	if (!Def) { return false; }

	// ⭐ 原地不动永远成立 —— ⚠️ 别把它判成"放不下"
	if (Item->Where == To) { return true; }

	switch (To.Place)
	{
	case EItemPlace::Nowhere:
		return true;

	case EItemPlace::Person:
		if (!Def->bCarryable) { return false; }
		if (!World.GetEntities().FindPerson(To.Person)) { return false; }
		break;

	case EItemPlace::Contained:
		// ⭐⭐ 「容纳」不是谁都能做的 —— ⚠️ 只有 `bContainable` 的东西能到这儿
		if (!Def->bContainable) { return false; }
		if (!World.GetEntities().FindPerson(To.Person)) { return false; }
		break;

	case EItemPlace::City:
		if (!Def->bStorable) { return false; }
		if (!World.GetCities().Find(To.City)) { return false; }
		break;

	case EItemPlace::Tile:
		if (!Def->bDroppable) { return false; }
		if (!World.GetGrid().IsValidIndex(To.Tile)) { return false; }
		break;

	default:
		return false;
	}

	// --- ⭐ 容量 ---
	//
	//   ⚠️ 只有"有上限"的位置才查（⭐ 地上与 Nowhere 不限）。
	const int32 Capacity = GetCapacity(World, To);
	if (Capacity >= 0)
	{
		if (GetUsedSlots(World, To) + Def->SlotCost > Capacity) { return false; }
	}

	return true;
}

bool MoveTo(FXWWorld& World, FItemHandle Handle, const FItemLocation& To)
{
	if (!CanMoveTo(World, Handle, To)) { return false; }

	FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return false; }

	Item->Where = To;
	return true;
}

// ---------------------------------------------------------------------------
// ⭐ 查询 —— ⚠️ 一律按注册表槽位序
// ---------------------------------------------------------------------------

void ForEach(const FXWWorld& World,
	TFunctionRef<void(FItemHandle, const FItemInstance&)> Fn)
{
	World.Items.ForEach(Fn);
}

void GetAt(const FXWWorld& World, const FItemLocation& Where, TArray<FItemHandle>& Out)
{
	Out.Reset();
	World.Items.ForEach(
		[&Out, &Where](FItemHandle Handle, const FItemInstance& Item)
		{
			if (Item.Where == Where) { Out.Add(Handle); }
		});
}

void GetCarriedBy(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::OnPerson(Who), Out);
}

void GetContainedBy(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::ContainedBy(Who), Out);
}

void GetStoredIn(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::InCity(City), Out);
}

void GetOnTile(const FXWWorld& World, int32 Tile, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::OnTile(Tile), Out);
}

int32 CountStoredIn(const FXWWorld& World, FCityHandle City)
{
	TArray<FItemHandle> Out;
	GetStoredIn(World, City, Out);
	return Out.Num();
}

int32 CountCarriedBy(const FXWWorld& World, FPersonHandle Who)
{
	TArray<FItemHandle> Out;
	GetCarriedBy(World, Who, Out);
	return Out.Num();
}

// ---------------------------------------------------------------------------
// ⭐ 效果
// ---------------------------------------------------------------------------


// ---------------------------------------------------------------------------
// ⭐ 特质（⚠️ 类别查询，不是类型查询）
// ---------------------------------------------------------------------------

bool IsTrait(const FXWWorld& World, FItemHandle Handle)
{
	const FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return false; }

	const FItemDef* Def = FindDef(Item->DefId);
	return Def && Def->Category == GetTraitCategory();
}

void GetTraitsOf(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	Out.Reset();
	World.Items.ForEach(
		[&](FItemHandle Handle, const FItemInstance& Item)
		{
			// ⭐ 容纳的与揣着的都算 —— ⚠️ 「拿到 ≠ 容纳」，但两者都在他身上
			const bool bOnHim =
				(Item.Where.Place == EItemPlace::Contained && Item.Where.Person == Who)
				|| (Item.Where.Place == EItemPlace::Person && Item.Where.Person == Who);

			if (bOnHim && IsTrait(World, Handle)) { Out.Add(Handle); }
		});
}

void GetLooseTraits(const FXWWorld& World, TArray<FItemHandle>& Out)
{
	Out.Reset();
	World.Items.ForEach(
		[&](FItemHandle Handle, const FItemInstance& Item)
		{
			if (Item.Where.IsUnowned() && IsTrait(World, Handle)) { Out.Add(Handle); }
		});
}

void GetAllTraits(const FXWWorld& World, TArray<FItemHandle>& Out)
{
	Out.Reset();
	World.Items.ForEach(
		[&](FItemHandle Handle, const FItemInstance&)
		{
			if (IsTrait(World, Handle)) { Out.Add(Handle); }
		});
}

int32 CountTraits(const FXWWorld& World)
{
	TArray<FItemHandle> All;
	GetAllTraits(World, All);
	return All.Num();
}

float GetEffect(const FXWWorld& World, FItemHandle Handle, EItemEffect Effect)
{
	const FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return 0.0f; }

	float Total = 0.0f;

	// ⭐ def 的固定效果
	if (const FItemDef* Def = FindDef(Item->DefId))
	{
		for (const FItemEffect& Each : Def->Effects)
		{
			if (Each.Type == Effect) { Total += Each.Magnitude; }
		}
	}

	// ⭐ 这一件自己的（⚠️ 随机词条掷出来的）
	for (const FItemEffect& Each : Item->Effects)
	{
		if (Each.Type == Effect) { Total += Each.Magnitude; }
	}

	return Total;
}

static float SumEffectAt(const FXWWorld& World, const FItemLocation& Where,
	EItemEffect Effect)
{
	float Total = 0.0f;
	World.Items.ForEach(
		[&](FItemHandle Handle, const FItemInstance& Item)
		{
			if (Item.Where == Where) { Total += GetEffect(World, Handle, Effect); }
		});
	return Total;
}

float SumEffectOn(const FXWWorld& World, FPersonHandle Who, EItemEffect Effect)
{
	return SumEffectAt(World, FItemLocation::OnPerson(Who), Effect);
}

// ---------------------------------------------------------------------------
// ⭐ 容量 —— ⚠️ 「人的携带上限」和「城的宫殿格子」统一成一个问题
// ---------------------------------------------------------------------------

int32 GetCapacity(const FXWWorld& World, const FItemLocation& Where)
{
	switch (Where.Place)
	{
	case EItemPlace::Person:
		// ⭐ 沿用采集那边定的携带上限 —— ⚠️ 没有第二个数
		return World.GatheringParams.CarryLimit;

	case EItemPlace::City:
		// ⭐⭐ **仓库容量**，⚠️ 不是宫殿格子数（2026-09-12 拆开）。
		//
		//   ⭐ 宫殿格子管的是「其中前几件算数」—— 撑城市神性载量的那几件，
		//      在 `GetCityDivinityCapacity` 里取前 N 件。
		//   ⚠️ 两者原先是同一个数（8），⭐ 而采集链的回程一接上，
		//      一队人同时卸货就会把仓库挤爆、东西卸不下。
		return World.CityParams.CityStorageCapacity;

	default:
		// ⚠️ -1 = **不限** —— ⭐ 地上堆多少都行，容纳也不占格
		return -1;
	}
}

int32 GetUsedSlots(const FXWWorld& World, const FItemLocation& Where)
{
	int32 Used = 0;
	World.Items.ForEach(
		[&](FItemHandle, const FItemInstance& Item)
		{
			if (!(Item.Where == Where)) { return; }
			const FItemDef* Def = FindDef(Item.DefId);
			Used += Def ? Def->SlotCost : 1;
		});
	return Used;
}
// ---------------------------------------------------------------------------
// ⭐⭐ 死亡：身上的东西怎么办（2026-09-07 用户定：③甲）
// ---------------------------------------------------------------------------

int32 DropAllOnDeath(FXWWorld& World, FPersonHandle Who, FPersonHandle Slayer)
{
	const FPerson* Person = World.GetEntities().FindPerson(Who);
	if (!Person) { return 0; }

	// ⭐ 他死在哪儿 —— ⚠️ 不在地图上（在城里工作）就没有"原地"可掉
	const int32 DeathTile = Person->IsOnMap() ? Person->TileIndex : INDEX_NONE;

	const bool bSlayerExists =
		Slayer.IsSet() && World.GetEntities().FindPerson(Slayer) != nullptr;

	// ⚠️ 先收名单再动手 —— ⭐ 边遍历边改注册表是自找麻烦
	TArray<FItemHandle> Mine;
	{
		TArray<FItemHandle> Carried;
		TArray<FItemHandle> Contained;
		GetCarriedBy(World, Who, Carried);
		GetContainedBy(World, Who, Contained);
		Mine.Append(Contained);   // ⭐ 先处理"长在身上的"，⚠️ 那是战利品的大头
		Mine.Append(Carried);
	}

	int32 Handled = 0;

	for (FItemHandle Handle : Mine)
	{
		const FItemInstance* Item = World.Items.Find(Handle);
		if (!Item) { continue; }

		const FItemDef* Def = FindDef(Item->DefId);

		// --- ⭐⭐ 能被容纳的（特质）→ **转给杀死者**（M7.5 用户定：乙）---
		//
		//   ⚠️⚠️ 转成**携带**，不是容纳 —— ⭐ 「拿到 ≠ 容纳」：
		//      杀死者不必是天使之王，⭐⭐ 他只要拿得走那件东西。
		if (Def && Def->bContainable && bSlayerExists
			&& MoveTo(World, Handle, FItemLocation::OnPerson(Slayer)))
		{
			++Handled;
			continue;
		}

		// --- ⭐ 其余：掉在他死的那一格 ---
		//
		//   ⭐ 与「体内神性散在原地」（M6.7）同一条规矩 ——
		//      ⭐⭐ **战场上从此有战利品**。
		if (DeathTile != INDEX_NONE
			&& MoveTo(World, Handle, FItemLocation::OnTile(DeathTile)))
		{
			++Handled;
			continue;
		}

		// --- ⚠️ 不在地图上 → 销毁，⭐ 但**理性要还回去** ---
		//
		//   ⚠️⚠️ 这一支就是那个实测 50 点漏洞的正解：
		//      ⭐ 在 M7.6 之前，这些东西随人一起消失，
		//         而它们凝固的理性**永远离开了账本**。
		if (Destroy(World, Handle)) { ++Handled; }
	}

	return Handled;
}

// ---------------------------------------------------------------------------
// ⭐ 面板
// ---------------------------------------------------------------------------

FString Describe(const FXWWorld& World, FItemHandle Handle)
{
	const FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return TEXT("（没有这件东西）"); }

	const FItemDef* Def = FindDef(Item->DefId);
	const FString Name = Def ? Def->DisplayName : Item->DefId.ToString();

	FString Result;

	// ⭐ 品级（⏳ 0 = 普通，不写出来）
	if (Item->Tier > 0)
	{
		Result += FString::Printf(TEXT("%s·"),
			GetAppeasementTierName((EAppeasementTier)Item->Tier));
	}

	Result += Name;

	if (Item->Affixes.Num() > 0)
	{
		FString Affixes;
		for (int32 Index = 0; Index < Item->Affixes.Num(); ++Index)
		{
			if (Index > 0) { Affixes += TEXT("·"); }
			Affixes += Item->Affixes[Index].ToString();
		}
		Result += FString::Printf(TEXT("（%s）"), *Affixes);
	}

	return Result;
}

} // namespace XWItems
