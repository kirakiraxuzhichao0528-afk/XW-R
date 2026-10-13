// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Items.h"

#include "Entity/GodTypes.h"
#include "Entity/GodRegistry.h"
#include "World/EquipmentTypes.h"
#include "World/AppeasementKinds.h"
#include "World/ResourceTypes.h"
#include "Core/XWText.h"

/**
 * ============================================================================
 * ⭐ 道具内容表（M7.6）
 * ============================================================================
 *
 * 【⭐ 两类道具的 def 都是**生成**的，不是手写的】
 *
 *   ⚠️ 安抚物的 id 是**它采自哪种资源**（掷点时 `Id = SourceId`），
 *      ⭐ 所以 def 直接从资源表长出来 —— ⚠️ 手抄一份迟早和资源表飘开。
 *   ⚠️ 特质的 id 是「途径 + 序号」，⭐ 同样从途径表长出来。
 *
 * 【⚠️ 加一类新道具怎么办】
 *   ⭐ 在下面**加一段**（手写几行、或从别的表生成），⚠️ 别的什么都不用动。
 * ============================================================================
 */

namespace XWItems
{

FName GetAppeasementCategory() { return FName(TEXT("Appeasement")); }
FName GetTraitCategory()       { return FName(TEXT("Trait")); }
FName GetEquipmentCategory()   { return FName(TEXT("Equipment")); }

/** ⭐ 每位神最多分化几份特质 —— ⚠️ 与 `FDivineStateParams::TraitsPerGod` 对齐 */
static constexpr int32 GTraitDefsPerPathway = 4;

const TArray<FItemDef>& GetAllDefs()
{
	static const TArray<FItemDef> Table = []()
	{
		TArray<FItemDef> Out;

		// --- ⭐ 通用安抚物 ---
		//
		//   ⚠️ 采集掷出来的安抚物 def 是**它采自哪种资源**，
		//      ⭐ 但测试与占位构造（`XWAppeasement::MakeGeneric`）
		//         需要一个"就是一件安抚物"的 def。
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = FName(TEXT("Appeasement.Generic"));
			Def.DisplayName = XWText::Str(TEXT("Item.Appeasement.Generic"));
			Def.Category = GetAppeasementCategory();
			Def.Tags.Add(FName(TEXT("Lootable")));
			Def.SlotCost = 1;
		}

		// --- ⭐ 采集得到的资源：一种资源一行 ---
		//
		//   ⚠️ 能力位对所有安抚物都一样 —— ⭐ 真正的差别在**实例**上
		//      （品级、词条、凝固的理性、效果），因为它是**掷出来**的。
		//
		// ⚠️⚠️ **这个循环遍历的是全部资源**，包括奖励与战略那两类 ——
		//    ⭐ 它们并不会真的变成道具（`Gather` 不收它们），
		//    ⏳ 但 def 照样生成了。这是既有行为，本轮**没有改**。
		// ⭐ 2026-10-01（ER-6-11g pre-1）：安抚物不上地图了，种类改由 `AppeasementKinds.csv` 定义，一种一行
		for (const FAppeasementKindDef& Kind : XWAppeasementKinds::GetAll())
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Kind.Id;
			Def.DisplayName = Kind.Name;
			Def.Category = GetAppeasementCategory();
			Def.Tags.Add(FName(TEXT("Lootable")));

			Def.bStorable = true;
			Def.bDroppable = true;
			Def.bContainable = false;   // ⚠️ 安抚物不能被"容纳"
			Def.bUnique = false;
			Def.SlotCost = 1;           // ⭐ 宫殿格子按件算
		}

		// --- 装备：一件一行，从 `Equipment.csv` 长出来（ER-6-11c）---
		for (const FEquipmentDef& Equipment : XWEquipment::GetAll())
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Equipment.Id;
			Def.DisplayName = Equipment.Name;
			Def.Category = GetEquipmentCategory();
			Def.bStorable = true;
			Def.bDroppable = true;
			Def.bContainable = false;
			Def.bUnique = false;
			Def.SlotCost = 1;
		}

		// --- ⭐⭐ 特质：一条途径 × 几份 ---
		//
		//   ⚠️ 特质是**唯一且稀缺**的，⭐ 而且它是唯一能被「容纳」的东西。
		for (const FPathwayDef& Pathway : XWPantheonContent::GetPathways())
		{
			for (int32 Index = 0; Index < GTraitDefsPerPathway; ++Index)
			{
				FItemDef& Def = Out.AddDefaulted_GetRef();
				Def.Id = FName(*FString::Printf(TEXT("Trait.%s.%d"),
					*Pathway.Id.ToString(), Index));
				Def.DisplayName = GetTraitNameFor(Pathway.Id, Index);
				Def.Category = GetTraitCategory();
				Def.Tags.Add(FName(TEXT("Divine")));
				Def.Tags.Add(FName(TEXT("Unique")));
				Def.Tags.Add(FName(TEXT("Lootable")));

				// ⚠️ 2026-09-22：`bCarryable` 随背包删除 —— ⭐ 「揣着」这一路没有了
				Def.bStorable = true;       // ⭐⭐ 而且**只能**放进首都国库
				Def.bDroppable = true;
				Def.bContainable = true;    // ⭐⭐ **只有它能被容纳**
				Def.bUnique = true;
				Def.SlotCost = 0;           // ⚠️ 不占宫殿的安抚物格子
			}
		}

		// --- 秘藏神谕（藏宝图，2026-09-26 ER-6-7）---
		//
		//   图要能交易，所以是实体道具。它不凝固理性（StoredReason 0），
		//   指向哪一格记在 `FXWWorld::TreasureSites` 上。
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = FName(TEXT("TreasureMap"));
			Def.DisplayName = XWText::Str(TEXT("Item.TreasureMap"));
			Def.Category = FName(TEXT("TreasureMap"));
			Def.bStorable = true;
			Def.bDroppable = true;
			Def.bContainable = false;
			Def.SlotCost = 1;
		}

		// 🔗 加一类新道具：**在这里加一段**，别的什么都不用动。

		return Out;
	}();

	return Table;
}

const FItemDef* FindDef(FName DefId)
{
	if (DefId.IsNone()) { return nullptr; }

	// ⚠️ 建一次反向索引 —— ⭐ 这是热路径（每次造/搬/求效果都要查）
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FItemDef>& All = GetAllDefs();
		for (int32 I = 0; I < All.Num(); ++I) { Map.Add(All[I].Id, I); }
		return Map;
	}();

	const int32* Found = Index.Find(DefId);
	return Found ? &GetAllDefs()[*Found] : nullptr;
}

void GetDefsByCategory(FName Category, TArray<FName>& Out)
{
	Out.Reset();
	for (const FItemDef& Def : GetAllDefs())
	{
		if (Def.Category == Category) { Out.Add(Def.Id); }
	}
}

void GetDefsByTag(FName Tag, TArray<FName>& Out)
{
	Out.Reset();
	for (const FItemDef& Def : GetAllDefs())
	{
		if (Def.HasTag(Tag)) { Out.Add(Def.Id); }
	}
}

} // namespace XWItems
