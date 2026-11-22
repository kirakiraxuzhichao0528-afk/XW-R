// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Items.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/AppeasementTypes.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWDiag.h"
#include "Core/XWLog.h"

namespace XWItems
{

namespace
{
	uint32& PlacementVersion() { static uint32 V = 1; return V; }
}

uint32 GetPlacementVersion() { return PlacementVersion(); }
void TouchPlacement() { ++PlacementVersion(); }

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
		UE_LOG(LogXWCore, Warning,
			TEXT("[XW.Items] Tried to make \"%s\" but the item table has no such row."),
			*DefId.ToString());
		return FItemHandle();
	}

	FItemInstance Instance;
	Instance.DefId = DefId;
	Instance.Where = Where;

	TouchPlacement();
	return World.Items.Add(MoveTemp(Instance));
}


namespace
{
	/** 条件链通查（用户 11-16 第 59 问）：理性之叶按品级记「造出 / 没了」，记在哪国、在哪一段计时里发生的；只在长跑诊断里打，不进存档 */
	void NoteLeaf(const FXWWorld& World, const FItemInstance& It, const TCHAR* Flow)
	{
		if (!XWDiag::IsOn()) { return; }
		const FItemDef* Def = FindDef(It.DefId);
		if (!Def || Def->Category != GetAppeasementCategory()) { return; }
		int32 Civ = INDEX_NONE;
		if (It.Where.Place == EItemPlace::City) { if (const FCity* C = World.GetCities().Find(It.Where.City)) { Civ = C->Civilization.Index; } }
		else if (It.Where.Person.IsSet()) { if (const FPerson* P = World.GetEntities().FindPerson(It.Where.Person)) { Civ = P->Civilization.Index; } }
		const TCHAR* Scope = XWDiag::CurrentScopeRef();
		XWDiag::Count(TEXT("Leaf"), FName(*FString::Printf(TEXT("%s.T%d.%s"), Flow, (int32)It.Tier, Scope ? Scope : TEXT("-"))), Civ);
	}
}

FItemHandle PlaceInstance(FXWWorld& World, FItemInstance&& Instance,
	const FItemLocation& Where)
{
	Instance.Where = Where;
	NoteLeaf(World, Instance, TEXT("Made"));
	TouchPlacement();
	return World.Items.Add(MoveTemp(Instance));
}

bool Destroy(FXWWorld& World, FItemHandle Handle)
{
	FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return false; }
	NoteLeaf(World, *Item, TEXT("Gone"));

	// --- ⚠️⚠️ 凝固的理性**要还给犹格** ---
	//
	//   ⭐ 这是**唯一正确**的销毁路径。⚠️ 直接从注册表抹掉 = 凭空毁理性，
	//      ⭐ 而守恒审计会当场抓到（M7.6 之前那个 50 点的洞就是这么来的）。
	if (Item->StoredReason > 0.0f)
	{
		World.GetReasonPool().Deposit(Item->StoredReason);
		Item->StoredReason = 0.0f;
	}

	TouchPlacement();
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

	case EItemPlace::Contained:
		// ⭐⭐ 「容纳」不是谁都能做的 —— ⚠️ 只有 `bContainable` 的东西能到这儿
		if (!Def->bContainable) { return false; }
		if (!World.GetEntities().FindPerson(To.Person)) { return false; }
		break;

	case EItemPlace::City:
	{
		if (!Def->bStorable) { return false; }
		const FCity* Dest = World.GetCities().Find(To.City);
		if (!Dest) { return false; }

		// ⭐⭐ **特质只能存首都**（2026-09-22 用户定）——
		//    ⚠️ 别的城能储物，⭐ 但特质不行。
		if (Def->Category == GetTraitCategory() && !Dest->bIsCapital)
		{
			return false;
		}
		break;
	}

	case EItemPlace::Tile:
		if (!Def->bDroppable) { return false; }
		if (!World.GetGrid().IsValidIndex(To.Tile)) { return false; }
		break;

	case EItemPlace::Equipped:
		// 穿戴规则（槽位、搭配、品级上限）在 `World/Equipping.h`，这里只查「是装备、人还在」
		if (Def->Category != GetEquipmentCategory()) { return false; }
		if (!World.GetEntities().FindPerson(To.Person)) { return false; }
		break;

	case EItemPlace::Held:   // 个人持有（补完 C3b-0）：只有安抚物、装备；图纸抄本也能（L9c T1：拍卖、集市用自己的钱买）
		if (Def->Category != GetEquipmentCategory() && Def->Category != GetAppeasementCategory() && Def->Category != FName(TEXT("BlueprintCopy"))) { return false; }
		if (!World.GetEntities().FindPerson(To.Person)) { return false; }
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
	TouchPlacement();
	if (To.Place == EItemPlace::Held) { Item->Owner = To.Person; }   // 主人跟着位置走；穿上时不动（补完 C3b-0）
	else if (To.Place != EItemPlace::Equipped) { Item->Owner = FPersonHandle(); }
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

void GetContainedBy(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::ContainedBy(Who), Out);
}

void GetStoredIn(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out)
{
	// 按摆放版本缓存（2.0 落地 B10 性能）：版本或世界一变就整份作废，结果和现扫一样
	struct FStoredCache { const FXWWorld* World = nullptr; uint32 Version = 0; TMap<FCityHandle, TArray<FItemHandle>> ByCity; };
	static FStoredCache Cache;
	if (Cache.World != &World || Cache.Version != PlacementVersion()) { Cache.World = &World; Cache.Version = PlacementVersion(); Cache.ByCity.Reset(); }
	if (const TArray<FItemHandle>* Hit = Cache.ByCity.Find(City)) { Out = *Hit; return; }
	GetAt(World, FItemLocation::InCity(City), Out);
	Cache.ByCity.Add(City, Out);
}

void GetHeldBy(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	GetAt(World, FItemLocation::HeldBy(Who), Out);
}

void GetAvailableTo(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
{
	Out.Reset();
	GetHeldBy(World, Who, Out);   // 只有自己身上带的（L9c 交易第二轮，用户定 1 甲）：首都国库的要王赐或在集市买
}

bool IsAvailableTo(const FXWWorld& World, FItemHandle Item, FPersonHandle Who)
{
	const FItemInstance* It = World.Items.Find(Item);
	return It && It->Where.Place == EItemPlace::Held && It->Where.Person == Who;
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
			// ⚠️ 2026-09-22：背包删了，⭐ 「揣着」这一路没有了 —— 只剩容纳
			const bool bOnHim =
				(Item.Where.Place == EItemPlace::Contained && Item.Where.Person == Who);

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

// ---------------------------------------------------------------------------
// ⭐ 容量 —— ⚠️ 「人的携带上限」和「城的宫殿格子」统一成一个问题
// ---------------------------------------------------------------------------

int32 GetCapacity(const FXWWorld& World, const FItemLocation& Where)
{
	switch (Where.Place)
	{
	case EItemPlace::City:
		// ⭐⭐ 城市储物 = **基础格** + **建筑给的储物格**（2026-09-22 合回一个数）。
		//
		//   ⚠️⚠️ 2026-09-12 曾把「仓库容量」与「宫殿格子」拆成两个数，
		//      ⭐ 理由是「采集队同时卸货会把仓库挤爆」—— ⭐⭐ 采集已删，
		//      ⚠️ 拆开的理由没了，于是合回去。
		//   ⚠️ 而「宫殿格子」原先的用途（前 N 件撑城市神性载量）随 BD-7
		//      删神性载量时就已经**零消费方**了 —— ⭐ 现在它重新有意义：
		//      ⭐⭐ 王庭的**秘藏储物室**就是文明库的那 80 格。
		// ⚠️ 2026-09-27（ER-6-11c d）：用户定「库先不设置上限」—— 城市库（文明库）暂不限格。
		//    基础格参数已删（冗余审计 S2-E19）；仓库上限以后要做归 Q-068
		return -1;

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
	// ⚠️ 2026-09-22：背包已删 —— ⭐ 身上只剩**容纳**着的那一类（特质）
	TArray<FItemHandle> Mine;
	GetContainedBy(World, Who, Mine);

	int32 Handled = 0;

	// --- 穿着的装备：掉在原地（ER-6-11c d，用户定）；死在城里就掉在市中心格 ---
	//   之后有文明的人站上这一格就捡起来，传回他文明最近的城（`XWEquip::TickPickup`）
	{
		int32 DropTile = DeathTile;
		if (DropTile == INDEX_NONE)
		{
			if (const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(Who))) { DropTile = Home->CenterTile; }
		}
		TArray<FItemHandle> Worn;
		World.Items.ForEach([&Worn, Who](FItemHandle H, const FItemInstance& It)
		{
			if (It.Where.Place == EItemPlace::Equipped && It.Where.Person == Who) { Worn.Add(H); }
		});
		for (FItemHandle Handle : Worn)
		{
			if (DropTile != INDEX_NONE && MoveTo(World, Handle, FItemLocation::OnTile(DropTile))) { ++Handled; continue; }
			if (Destroy(World, Handle)) { ++Handled; }
		}
	}

	// --- 带在身上的（个人持有，补完 C3b-0）：死在地图上掉在原地；死在城里的继承已经在死亡通知里做了（家族），剩下的销毁、理性还回去 ---
	{
		TArray<FItemHandle> Held;
		GetHeldBy(World, Who, Held);
		for (FItemHandle Handle : Held)
		{
			if (DeathTile != INDEX_NONE && MoveTo(World, Handle, FItemLocation::OnTile(DeathTile))) { ++Handled; continue; }
			if (Destroy(World, Handle)) { ++Handled; }
		}
	}

	for (FItemHandle Handle : Mine)
	{
		const FItemInstance* Item = World.Items.Find(Handle);
		if (!Item) { continue; }

		const FItemDef* Def = FindDef(Item->DefId);

		// --- ⭐⭐ 能被容纳的（特质）→ **进杀死者文明的库**（M7.5 用户定：乙）---
		//
		//   ⚠️⚠️ **不是**转成容纳 —— ⭐ 「拿到 ≠ 容纳」这条照旧：
		//      杀死者不必是准神，⭐⭐ 他只要拿得走那件东西。
		//   ⚠️ 2026-09-22 背包删了，⭐ 于是「拿走」的落点从他的道具栏
		//      改成**他文明的库**（= 首都国库，⭐⭐ 特质只能存首都）。
		//   ⚠️ 杀死者没有文明（野人 / 神）→ 走下面那条，掉在他死的那一格。
		if (Def && Def->bContainable && bSlayerExists)
		{
			const FPerson* Taker = World.GetEntities().FindPerson(Slayer);
			const FCityHandle Vault = (Taker && Taker->Civilization.IsSet())
				? World.GetCities().GetCapitalOf(Taker->Civilization)
				: FCityHandle();

			if (Vault.IsSet()
				&& MoveTo(World, Handle, FItemLocation::InCity(Vault)))
			{
				++Handled;
				continue;
			}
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

/** 在 ItemContent.cpp：按登记顺序问各类的描述 */
bool DescribeByKind(const FXWWorld& World, const FItemInstance& Item, const FItemDef& Def, FString& Out);

FString Describe(const FXWWorld& World, FItemHandle Handle)
{
	const FItemInstance* Item = World.Items.Find(Handle);
	if (!Item) { return XWText::Str(TEXT("Item.Missing")); }

	const FItemDef* Def = FindDef(Item->DefId);
	const FString Name = Def ? Def->DisplayName : Item->DefId.ToString();

	// 别的系统登记过描述的那一类（装备，解耦 J4）交给它写
	if (Def)
	{
		FString Out;
		if (DescribeByKind(World, *Item, *Def, Out)) { return Out; }
	}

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
		Result += XWText::Fmt(TEXT("PersonPanel.SlotNote"), TEXT("Note"), FText::FromString(Affixes));
	}

	return Result;
}

} // namespace XWItems
