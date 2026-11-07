// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Items.h"

#include "Entity/GodTypes.h"
#include "Entity/GodRegistry.h"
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
 *   ⭐ 在它自己的 cpp 里用 `FXWItemKindRegistrar` 登记一段（手写几行、或从别的表生成），⚠️ 别的什么都不用动。
 * ============================================================================
 */

namespace XWItems
{

FName GetAppeasementCategory() { return FName(TEXT("Appeasement")); }
FName GetTraitCategory()       { return FName(TEXT("Trait")); }
FName GetEquipmentCategory()   { return FName(TEXT("Equipment")); }

/** ⭐ 每位神最多分化几份特质 —— ⚠️ 与 `FDivineStateParams::TraitsPerGod` 对齐 */
static constexpr int32 GTraitDefsPerPathway = 4;

namespace
{
	struct FKind { int32 Order; FItemDefsAppender Append; };
	TArray<FKind>& ItemKinds() { static TArray<FKind> List; return List; }
	TArray<FItemDescriber>& ItemDescribers() { static TArray<FItemDescriber> List; return List; }

	void AppendGeneric(TArray<FItemDef>& Out)
	{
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
	}

	void AppendTraits(TArray<FItemDef>& Out)
	{
		// --- ⭐⭐ 特质：一条途径 × 几份 ---
		//
		//   ⚠️ 特质是**唯一且稀缺**的，⭐ 而且它是唯一能被「容纳」的东西。
		for (const FPathwayDef& Pathway : XWPantheonContent::GetPathways())
		{
			if (Pathway.bNoGod) { continue; }   // 不生成神的途径没有特质（2.0 落地 B1-1）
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
	}

	void AppendTreasureMap(TArray<FItemDef>& Out)
	{
		// --- 秘藏神启（宝图，2026-09-26 ER-6-7；第一版落地 L5d 起指向一处落叶之地）---
		//
		//   图要能交易，所以是实体道具。它不凝固理性（StoredReason 0），
		//   指向哪一处记在 `FWorldExploration::Leaves` 上。Id 仍叫 TreasureMap（数据键，不给人看）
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
	}

	// 安抚物种类（序号 1）在 `AppeasementKinds.cpp`，装备（序号 2）在 `EquipmentTypes.cpp` 登记（解耦 J4）
	FXWItemKindRegistrar GGenericItems(0, &AppendGeneric);
	FXWItemKindRegistrar GTraitItems(3, &AppendTraits);
	FXWItemKindRegistrar GTreasureMapItems(4, &AppendTreasureMap);
}

void AddKind(int32 Order, FItemDefsAppender Append)
{
	if (Append) { ItemKinds().Add({ Order, Append }); }
}

void AddDescriber(FItemDescriber Describe)
{
	if (Describe) { ItemDescribers().Add(Describe); }
}

bool DescribeByKind(const FXWWorld& World, const FItemInstance& Item, const FItemDef& Def, FString& Out)
{
	for (FItemDescriber Describe : ItemDescribers())
	{
		if (Describe(World, Item, Def, Out)) { return true; }
	}
	return false;
}

const TArray<FItemDef>& GetAllDefs()
{
	static const TArray<FItemDef> Table = []()
	{
		TArray<FItemDef> Out;

		// 按序号接上；同号按登记顺序（StableSort）
		TArray<FKind> Sorted = ItemKinds();
		Sorted.StableSort([](const FKind& A, const FKind& B) { return A.Order < B.Order; });
		for (const FKind& Kind : Sorted) { Kind.Append(Out); }

		// 🔗 加一类新道具：在它自己的 cpp 里用 `FXWItemKindRegistrar` 登记一段，别的什么都不用动。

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

FXWItemKindRegistrar::FXWItemKindRegistrar(int32 Order, XWItems::FItemDefsAppender Append, XWItems::FItemDescriber Describe)
{
	XWItems::AddKind(Order, Append);
	XWItems::AddDescriber(Describe);
}
