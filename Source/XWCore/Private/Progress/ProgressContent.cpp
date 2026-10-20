// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"

/**
 * ============================================================================
 * 星位图 · 远古（2026-09-26，ER-6-3）
 * ============================================================================
 *
 * 内容照 `docs/基地/1-规格/附表/星位图-远古.md`：根 1 · 知识 11 · 社会 7 · 非凡 4。
 *
 * ⭐ 2026-09-26（ER-6-10D D-1）起数据驱动：节点在 `Content/XW/Data/ProgressTree.json`，`XW.Data.Reload` 重读。
 *    这个文件只剩读表、校验与开局清单。
 * 旧的 41 个节点（科技 22 / 市政 10 / 神学 9）整个删除，后面时代按星位图再做。
 *
 * 【内部 id】能对上文明6 的沿用原来的 id，只改显示名（例：Tech.Pottery → 制陶）；
 *          文明6 没有的（根、非凡四个）新起 id。
 *
 * 【解锁条目里还没有系统接住的】建筑（除王庭、旧日方尖碑）、项目、构筑神迹、
 *   装备图纸、大部分能力、政体「部族」与新政令 —— 先写进数据，对应系统落地时自然生效
 *   （步骤见 `3-计划/时代推进.md` ER-6）。
 *
 * 【尤里卡 / 鼓舞】沿用旧节点上已有的几条，没按星位图重核。
 * ============================================================================
 */

namespace XWProgress
{

FName GetRootNodeId()
{
	static const FName Root(TEXT("Root.PrimalWorship"));
	return Root;
}

namespace
{
	// ⭐ 星位图的根「原始崇拜」开局点亮（2026-09-26）—— 实体表加文明时叫（解耦 J4）
	void LightRootOnCivilizationAdded(FCivilization& Civilization)
	{
		Civilization.Progress.Researched.Add(GetRootNodeId());
	}

	FXWCivilizationInitRegistrar GLightRoot(&LightRootOnCivilizationAdded);
}

namespace
{
	/** 各类型解锁物「表里有没有」的判定，由被解锁的系统登记（解耦 J5） */
	FUnlockTargetExists* UnlockTargetChecks()
	{
		static FUnlockTargetExists Checks[(int32)EUnlockType::Num] = {};
		return Checks;
	}
}

void AddUnlockTargetCheck(EUnlockType Type, FUnlockTargetExists Exists)
{
	if (Exists && (int32)Type < (int32)EUnlockType::Num) { UnlockTargetChecks()[(int32)Type] = Exists; }
}

namespace
{
	FIsLaterTier* LaterTierChecks()
	{
		static FIsLaterTier Checks[(int32)EUnlockType::Num] = {};
		return Checks;
	}
}

void AddLaterTierCheck(EUnlockType Type, FIsLaterTier Check)
{
	if (Check && (int32)Type < (int32)EUnlockType::Num) { LaterTierChecks()[(int32)Type] = Check; }
}

bool IsLaterTier(EUnlockType Type, FName Id)
{
	const FIsLaterTier Check = (int32)Type < (int32)EUnlockType::Num ? LaterTierChecks()[(int32)Type] : nullptr;
	return Check && Check(Id);
}

namespace
{
	FGetReplaced* ReplacedLookups()
	{
		static FGetReplaced Lookups[(int32)EUnlockType::Num] = {};
		return Lookups;
	}
}

void AddReplacedLookup(EUnlockType Type, FGetReplaced Lookup)
{
	if (Lookup && (int32)Type < (int32)EUnlockType::Num) { ReplacedLookups()[(int32)Type] = Lookup; }
}

FName GetReplaced(EUnlockType Type, FName Id)
{
	const FGetReplaced Lookup = (int32)Type < (int32)EUnlockType::Num ? ReplacedLookups()[(int32)Type] : nullptr;
	return Lookup ? Lookup(Id) : FName();
}

namespace
{
	const TCHAR* ProgressFile = TEXT("ProgressTree.json");

	FProgressTreeSet& TreeStorage()
	{
		static FProgressTreeSet Trees;
		return Trees;
	}

	bool& TreeLoaded()
	{
		static bool bLoaded = false;
		return bLoaded;
	}

	/** 标了 `pending`（在等某个系统）的解锁：照常进树，跨表校验跳过 */
	TSet<FProgressUnlock>& PendingUnlocks()
	{
		static TSet<FProgressUnlock> Pending;
		return Pending;
	}

	/** 按中文名找枚举值（名字表由 Get*Name 给） */
	template <typename TEnum>
	bool ParseName(const FString& Text, int32 Count, const TCHAR* (*NameOf)(TEnum), TEnum& Out)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Text == NameOf((TEnum)Index)) { Out = (TEnum)Index; return true; }
		}
		return false;
	}

	/** 读 `ProgressTree.json`（2026-09-26 起数据驱动，ER-6-10D D-1；原来写死在这个文件里，靠 Git 兜底） */
	void LoadTrees(TArray<FString>& OutErrors)
	{
		FProgressTreeSet Set;
		PendingUnlocks().Reset();
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
		if (!XWData::LoadJson(ProgressFile, Root, OutErrors) || !Root->TryGetArrayField(TEXT("nodes"), Nodes))
		{
			if (Root.IsValid()) { OutErrors.Add(FString::Printf(TEXT("%s missing nodes array"), ProgressFile)); }
			TreeStorage() = MoveTemp(Set);
			TreeLoaded() = true;
			return;
		}

		for (int32 Index = 0; Index < Nodes->Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (!(*Nodes)[Index]->TryGetObject(Obj))
			{
				OutErrors.Add(FString::Printf(TEXT("%s node %d is not an object"), ProgressFile, Index + 1));
				continue;
			}
			const FJsonObject& O = **Obj;
			FProgressNode Node;
			FString Text;
			const int32 ErrorsBefore = OutErrors.Num();
			auto Where = [&]() { return FString::Printf(TEXT("%s node #%d \"%s\""), ProgressFile, Index + 1, *Node.Id.ToString()); };

			if (!O.TryGetStringField(TEXT("id"), Text) || Text.IsEmpty())
			{
				OutErrors.Add(FString::Printf(TEXT("%s node %d has no id"), ProgressFile, Index + 1));
				continue;
			}
			Node.Id = FName(*Text);
			if (Set.FindNode(Node.Id)) { OutErrors.Add(Where() + TEXT(" duplicate id")); continue; }

			Node.DisplayName = XWData::Text(TEXT("ProgressTree"), Node.Id.ToString(), TEXT("Name"), &OutErrors);
			if (!O.TryGetStringField(TEXT("tree"), Text)
				|| !ParseName<EProgressTree>(Text, (int32)EProgressTree::Num, &GetProgressTreeId, Node.Tree))
			{
				OutErrors.Add(Where() + FString::Printf(TEXT(" tree must be Technology / Civic / Extraordinary, got \"%s\""), *Text));
			}
			double Number = 0.0;
			if (O.TryGetNumberField(TEXT("era"), Number)) { Node.Era = (int32)Number; }
			else { OutErrors.Add(Where() + TEXT(" no era")); }
			if (O.TryGetNumberField(TEXT("cost"), Number)) { Node.Cost = (float)Number; }
			else { OutErrors.Add(Where() + TEXT(" no cost")); }

			const TArray<TSharedPtr<FJsonValue>>* Prereqs = nullptr;
			if (O.TryGetArrayField(TEXT("prerequisites"), Prereqs))
			{
				for (const TSharedPtr<FJsonValue>& V : *Prereqs) { Node.Prerequisites.Add(FName(*V->AsString())); }
			}

			const TArray<TSharedPtr<FJsonValue>>* Unlocks = nullptr;
			if (O.TryGetArrayField(TEXT("unlocks"), Unlocks))
			{
				for (const TSharedPtr<FJsonValue>& V : *Unlocks)
				{
					const TSharedPtr<FJsonObject>* UO = nullptr;
					FString Type, Id;
					EUnlockType UnlockType = EUnlockType::Other;
					if (!V->TryGetObject(UO) || !(*UO)->TryGetStringField(TEXT("type"), Type) || !(*UO)->TryGetStringField(TEXT("id"), Id)
						|| !ParseName<EUnlockType>(Type, (int32)EUnlockType::Num, &GetUnlockTypeId, UnlockType) || Id.IsEmpty())
					{
						OutErrors.Add(Where() + FString::Printf(TEXT(" bad unlock (type \"%s\" id \"%s\")"), *Type, *Id));
						continue;
					}
					Node.Unlocks.Add({ UnlockType, FName(*Id) });
					FString Pending;
					if ((*UO)->TryGetStringField(TEXT("pending"), Pending) && !Pending.IsEmpty())
					{
						PendingUnlocks().Add(FProgressUnlock(UnlockType, FName(*Id)));
					}
				}
			}

			const TSharedPtr<FJsonObject>* Boost = nullptr;
			if (O.TryGetObjectField(TEXT("boost"), Boost))
			{
				FString Type, Target;
				(*Boost)->TryGetStringField(TEXT("type"), Type);
				(*Boost)->TryGetStringField(TEXT("target"), Target);
				if (!ParseName<EBoostConditionType>(Type, (int32)EBoostConditionType::Num, &GetBoostConditionId, Node.Boost.Type))
				{
					OutErrors.Add(Where() + FString::Printf(TEXT(" bad boost.type \"%s\""), *Type));
				}
				Node.Boost.TargetId = Target.IsEmpty() ? NAME_None : FName(*Target);
				if ((*Boost)->TryGetNumberField(TEXT("count"), Number)) { Node.Boost.Count = (int32)Number; }
			}

			if (OutErrors.Num() == ErrorsBefore) { Set.AddNode(Node); }
		}

		Set.RebuildIndex();
		TArray<FString> Structural;
		Set.Validate(Structural);   // 前置不存在、同一样东西被两个节点解锁、有环
		for (const FString& E : Structural) { OutErrors.Add(FString::Printf(TEXT("%s %s"), ProgressFile, *E)); }

		TreeStorage() = MoveTemp(Set);
		TreeLoaded() = true;
	}

	FXWDataTableRegistrar GTreeTable(TEXT("ProgressTree"), [](TArray<FString>& OutErrors) { LoadTrees(OutErrors); });
	FXWTextRefreshRegistrar GTreeText([]() { for (FProgressNode& N : TreeStorage().GetAllNodesForText()) { N.DisplayName = XWData::Text(TEXT("ProgressTree"), N.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 跨表校验：解锁的东西、鼓舞的目标要在各自的表里存在（没有表的类型——单位 / 序列 / 规则或能力——不查；装备图纸 2026-09-27 起查 `Equipment.csv`）。
	 *  区域、建筑在这里直接查；其余类型查各系统登记的判定（`FXWUnlockTargetRegistrar`，解耦 J5） */
	void CheckTreeReferences(TArray<FString>& OutErrors)
	{
		auto IsDistrictId = [](FName Id)
		{
			for (int32 Index = 0; Index < (int32)EDistrictType::Num; ++Index)
			{
				if (Id == GetDistrictTypeId((EDistrictType)Index)) { return true; }
			}
			return false;
		};

		for (const FProgressNode& Node : TreeStorage().GetAllNodes())
		{
			for (const FProgressUnlock& U : Node.Unlocks)
			{
				if (PendingUnlocks().Contains(U)) { continue; }   // 在等系统，先不查
				bool bOk = true;
				switch (U.Type)
				{
				case EUnlockType::District:    bOk = IsDistrictId(U.Id); break;
				case EUnlockType::Building:    bOk = XWBuilding::Find(U.Id) != nullptr; break;
				default:
					// 改良、政体、政策卡、项目、构筑神迹、装备、神令：由各自的系统登记判定（解耦 J5）
					if ((int32)U.Type < (int32)EUnlockType::Num)
					{
						if (const FUnlockTargetExists Exists = UnlockTargetChecks()[(int32)U.Type]) { bOk = Exists(U.Id); }
					}
					break;
				}
				if (!bOk)
				{
					OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" unlocks %s \"%s\" which does not exist"),
						ProgressFile, *Node.Id.ToString(), GetUnlockTypeName(U.Type), *U.Id.ToString()));
				}
			}
			if (Node.Boost.Type == EBoostConditionType::BuildDistricts && !Node.Boost.TargetId.IsNone() && !IsDistrictId(Node.Boost.TargetId))
			{
				OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" boost district \"%s\" does not exist"), ProgressFile, *Node.Id.ToString(), *Node.Boost.TargetId.ToString()));
			}
			if (Node.Boost.Type == EBoostConditionType::BuildBuildings && !Node.Boost.TargetId.IsNone() && !XWBuilding::Find(Node.Boost.TargetId))
			{
				OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" boost building \"%s\" does not exist"), ProgressFile, *Node.Id.ToString(), *Node.Boost.TargetId.ToString()));
			}
		}
	}

	struct FTreeCheckRegistrar
	{
		FTreeCheckRegistrar() { XWData::RegisterCheck(TEXT("ProgressTree references"), &CheckTreeReferences); }
	} GTreeCheck;
}

const FProgressTreeSet& GetPlaceholderTrees()
{
	if (!TreeLoaded())
	{
		TArray<FString> Errors;
		LoadTrees(Errors);
		XWData::LogErrors(TEXT("ProgressTree"), Errors);
	}
	return TreeStorage();
}

bool IsAvailableFromStart(EUnlockType Type, FName Id)
{
	// ⭐ 开局清单（2026-09-26，星位图-远古）。文明6 开局无前置能造的只有纪念碑，
	//    本作换成旧日方尖碑；市中心与王庭建城自动得到；农场不要任何科技。
	switch (Type)
	{
	case EUnlockType::District:
		return Id == TEXT("CityCenter");
	case EUnlockType::Building:
		return Id == TEXT("Palace") || Id == TEXT("Monument");
	case EUnlockType::Improvement:
		return Id == TEXT("Farm");
	default:
		return false;
	}
}

} // namespace XWProgress
