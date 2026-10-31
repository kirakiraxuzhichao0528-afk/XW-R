// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/BoostDetector.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/AIRules.h"
#include "World/Modifiers.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

/**
 * ============================================================================
 * 星位图 · 星座版（第一版落地 L2a，2026-10-24）
 * ============================================================================
 *
 * 内容照 `DevDocs/2-Systems/GROWTH/星位图-附表-远古古典.md`：第一颗星 1 · 远古 30 · 古典 27，
 * 三片星河（贤者 / 王冠 / 秘仪 = Technology / Civic / Extraordinary）、十个星座。
 * 数据在 `Content/XW/Data/ProgressTree.json`，`XW.Data.Reload` 重读；这个文件只剩读表、校验与解锁标签的登记。
 * 旧的 23 个远古节点（矿业、律令……）整个换掉，靠 Git 兜底（`git show aa8fce9f:Content/XW/Data/ProgressTree.json`）。
 *
 * 【一切解锁挂星】区域、建筑、改良按解锁标签（内容表里写 `Unlock.*`），其余按 Id；没有星解锁的锁着。
 *   开局能用的挂在第一颗星上。敕令（Edict）先写进数据（pending），L3b 有了敕令再接校验。
 *
 * 【灵感】沿用旧节点上的几条挂到对应的星上，L2a-4 照附表「灵感」重做。
 * ============================================================================
 */

namespace XWProgress
{

FName GetRootNodeId()
{
	static const FName Root(TEXT("Star.First"));
	return Root;
}

namespace
{
	// ⭐ 第一颗星开局点亮 —— 实体表加文明时叫（解耦 J4）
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
	/** 按解锁标签解锁的内容：各自登记（L2a，解耦 J5 同一个做法） */
	struct FUnlockTagSource
	{
		FGetContentTags GetTags = nullptr;
		FListContentIds ListIds = nullptr;
	};

	FUnlockTagSource* UnlockTagSources()
	{
		static FUnlockTagSource Sources[(int32)EUnlockType::Num] = {};
		return Sources;
	}
}

void AddUnlockTagSource(EUnlockType Type, FGetContentTags GetTags, FListContentIds ListIds)
{
	if (GetTags && ListIds && (int32)Type < (int32)EUnlockType::Num) { UnlockTagSources()[(int32)Type] = { GetTags, ListIds }; }
}

bool IsUnlockTag(FName Tag)
{
	return Tag.ToString().StartsWith(TEXT("Unlock."), ESearchCase::CaseSensitive);
}

bool UsesUnlockTags(EUnlockType Type)
{
	return (int32)Type < (int32)EUnlockType::Num && UnlockTagSources()[(int32)Type].GetTags != nullptr;
}

const TArray<FName>* GetContentTags(EUnlockType Type, FName Id)
{
	return UsesUnlockTags(Type) ? UnlockTagSources()[(int32)Type].GetTags(Id) : nullptr;
}

void GetTaggedContent(FName Tag, TArray<FProgressUnlock>& Out)
{
	Out.Reset();
	for (int32 T = 0; T < (int32)EUnlockType::Num; ++T)
	{
		const FUnlockTagSource& Source = UnlockTagSources()[T];
		if (!Source.ListIds) { continue; }
		TArray<FName> Ids;
		Source.ListIds(Ids);
		for (FName Id : Ids)
		{
			const TArray<FName>* Tags = Source.GetTags(Id);
			if (Tags && Tags->Contains(Tag)) { Out.Add(FProgressUnlock((EUnlockType)T, Id)); }
		}
	}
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

		// 星座（L2a）：Id 与所在星河
		const TArray<TSharedPtr<FJsonValue>>* Constellations = nullptr;
		if (Root->TryGetArrayField(TEXT("constellations"), Constellations))
		{
			for (const TSharedPtr<FJsonValue>& V : *Constellations)
			{
				const TSharedPtr<FJsonObject>* CO = nullptr;
				FString Id, Tree;
				FProgressConstellation C;
				if (!V->TryGetObject(CO) || !(*CO)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty() || !(*CO)->TryGetStringField(TEXT("tree"), Tree)
					|| !ParseName<EProgressTree>(Tree, (int32)EProgressTree::Num, &GetProgressTreeId, C.Tree))
				{
					OutErrors.Add(FString::Printf(TEXT("%s bad constellation (id \"%s\" tree \"%s\")"), ProgressFile, *Id, *Tree));
					continue;
				}
				C.Id = FName(*Id);
				if (Set.FindConstellation(C.Id)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate constellation \"%s\""), ProgressFile, *Id)); continue; }
				C.DisplayName = XWData::Text(TEXT("Constellations"), Id, TEXT("Name"), &OutErrors);
				Set.AddConstellation(C);
			}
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
			if (O.TryGetStringField(TEXT("constellation"), Text) && !Text.IsEmpty())
			{
				Node.Constellation = FName(*Text);
				const FProgressConstellation* C = Set.FindConstellation(Node.Constellation);
				if (!C) { OutErrors.Add(Where() + FString::Printf(TEXT(" constellation \"%s\" is not in constellations"), *Text)); }
				else if (C->Tree != Node.Tree) { OutErrors.Add(Where() + FString::Printf(TEXT(" tree must match its constellation \"%s\" (%s)"), *Text, GetProgressTreeId(C->Tree))); }
			}
			double Number = 0.0;
			if (O.TryGetNumberField(TEXT("layer"), Number)) { Node.Layer = (int32)Number; }
			else { OutErrors.Add(Where() + TEXT(" no layer")); }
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

			if (O.TryGetStringField(TEXT("effects"), Text) && !Text.IsEmpty())   // 星的效果（L2a-3），写法同各表的 Effects 列
			{
				FString Error;
				if (!XWModifiers::ParseEntries(Text, Node.Effects, Error)) { OutErrors.Add(Where() + TEXT(" effects: ") + Error); }
				Node.EffectsText = Text;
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
				if (Node.Boost.Type == EBoostConditionType::FirstEvent && !XWBoost::IsKnownStory(Node.Boost.TargetId))
				{
					OutErrors.Add(Where() + FString::Printf(TEXT(" boost.target \"%s\" is not a story XWBoost knows (world event Id or Chronicle.<kind>)"), *Target));
				}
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

	/** 效果骨架的提供方「星」（L2a-3）：对象所属文明点亮的每颗星，交出它的效果。按星表的顺序，确定性 */
	void ProvideStarEffects(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Stars");   // 性能取样（L9c 加成提速）
		FCivilizationHandle Civ;
		switch (Target.Scope)
		{
		case EModifierScope::Tile:
			if (const FCity* C = World.GetCities().Find(World.GetCities().GetTileOwner(Target.Tile))) { Civ = C->Civilization; }
			break;
		case EModifierScope::City:   if (const FCity* C = World.GetCities().Find(Target.City)) { Civ = C->Civilization; } break;
		case EModifierScope::Civ:    Civ = Target.Civ; break;
		case EModifierScope::Person: if (const FPerson* P = World.GetEntities().FindPerson(Target.Person); P && !P->IsMonster()) { Civ = P->Civilization; } break;
		default: return;
		}
		const FCivilization* C = Civ.IsSet() ? World.GetEntities().FindCivilization(Civ) : nullptr;
		if (!C) { return; }
		for (const FProgressNode& Node : World.GetTrees().GetAllNodes())
		{
			if (Node.Effects.Num() == 0 || !C->Progress.HasResearched(Node.Id)) { continue; }
			for (const FModifierEntry& E : Node.Effects)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Target.Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Star");
				Hit.SourceId = Node.Id;
				if (Query.bNames) { Hit.SourceName = Node.DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	FXWModifierProviderRegistrar GStarEffectProvider(&ProvideStarEffects);

	FXWDataTableRegistrar GTreeTable(TEXT("ProgressTree"), [](TArray<FString>& OutErrors) { LoadTrees(OutErrors); });
	FXWTextRefreshRegistrar GTreeText([]()
	{
		for (FProgressNode& N : TreeStorage().GetAllNodesForText()) { N.DisplayName = XWData::Text(TEXT("ProgressTree"), N.Id.ToString(), TEXT("Name")); }
		for (FProgressConstellation& C : TreeStorage().GetConstellationsForText()) { C.DisplayName = XWData::Text(TEXT("Constellations"), C.Id.ToString(), TEXT("Name")); }
	});   // 切语言时重填显示文字（日语版 T-7）

	/** 跨表校验：解锁的东西、鼓舞的目标要在各自的表里存在（没有表的类型——单位 / 序列 / 规则或能力——不查；装备图纸 2026-09-27 起查 `Equipment.csv`）。
	 *  区域、建筑在这里直接查；其余类型查各系统登记的判定（`FXWUnlockTargetRegistrar`，解耦 J5） */
	void CheckTreeReferences(TArray<FString>& OutErrors)
	{
		for (const FProgressNode& Node : TreeStorage().GetAllNodes())
		{
			for (const FProgressUnlock& U : Node.Unlocks)
			{
				if (PendingUnlocks().Contains(U)) { continue; }   // 在等系统，先不查
				bool bOk = true;
				switch (U.Type)
				{
				case EUnlockType::Tag:
				{
					TArray<FProgressUnlock> Tagged;
					GetTaggedContent(U.Id, Tagged);
					bOk = IsUnlockTag(U.Id) && Tagged.Num() > 0;   // 解锁标签要以 Unlock. 开头、至少有一行内容带它
					break;
				}
				case EUnlockType::District:
				case EUnlockType::Building:
				case EUnlockType::Improvement:
					// L2a 起区域、建筑、改良只按解锁标签：星上直接点名的不算数
					OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" names %s \"%s\" directly; unlock a Tag (Unlock.*) and put that tag on the row"),
						ProgressFile, *Node.Id.ToString(), GetUnlockTypeId(U.Type), *U.Id.ToString()));
					continue;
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
		}

		// 反过来：内容表里写的解锁标签要有星解锁（没写解锁标签的是后面时代的内容，还没有星，锁着）
		for (int32 T = 0; T < (int32)EUnlockType::Num; ++T)
		{
			const FUnlockTagSource& Source = UnlockTagSources()[T];
			if (!Source.ListIds) { continue; }
			TArray<FName> Ids;
			Source.ListIds(Ids);
			for (FName Id : Ids)
			{
				const TArray<FName>* Tags = Source.GetTags(Id);
				if (!Tags) { continue; }
				for (FName Tag : *Tags)
				{
					if (IsUnlockTag(Tag) && TreeStorage().FindUnlockingNode(EUnlockType::Tag, Tag).IsNone())
					{
						OutErrors.Add(FString::Printf(TEXT("%s \"%s\" tag \"%s\" is not unlocked by any star (%s)"),
							GetUnlockTypeId((EUnlockType)T), *Id.ToString(), *Tag.ToString(), ProgressFile));
					}
				}
			}
		}
	}

	struct FTreeCheckRegistrar
	{
		FTreeCheckRegistrar() { XWData::RegisterCheck(TEXT("ProgressTree references"), &CheckTreeReferences); }
	} GTreeCheck;

	/** 跨表校验：资源表的 RevealedBy 要是存在的星，或 Later（后面时代，还没有星；第一版落地 L2c）。资源表不回头调星位图 */
	struct FResourceRevealCheckRegistrar
	{
		FResourceRevealCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Resources RevealedBy"), [](TArray<FString>& OutErrors)
			{
				for (const FResourceDefinition& R : XWResources::GetAll())
				{
					if (R.RevealedBy.IsNone() || R.RevealedBy == XWResources::GetLaterRevealId()) { continue; }
					if (!TreeStorage().FindNode(R.RevealedBy))
					{
						OutErrors.Add(FString::Printf(TEXT("Resources.csv \"%s\" RevealedBy \"%s\" is not a star in %s (write a star Id, or Later for a later era)"),
							*R.Name.ToString(), *R.RevealedBy.ToString(), ProgressFile));
					}
				}
			});
		}
	} GResourceRevealCheck;

	/** 跨表校验：AIRules 的 ResearchEffect 键是 Default 或效果目录里的 Id（星的效果估分，L2a-3；AIRules 不回头调效果骨架） */
	struct FResearchEffectCheckRegistrar
	{
		FResearchEffectCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("AIRules ResearchEffect"), [](TArray<FString>& OutErrors)
			{
				TArray<FName> Keys;
				XWAIRules::GetKeys(TEXT("ResearchEffect"), Keys);
				for (FName Key : Keys)
				{
					if (Key != TEXT("Default") && !XWModifiers::FindEffect(Key))
					{
						OutErrors.Add(FString::Printf(TEXT("AIRules.csv ResearchEffect %s: write Default or an effect Id in ModifierEffects.csv"), *Key.ToString()));
					}
				}
			});
		}
	} GResearchEffectCheck;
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

} // namespace XWProgress
