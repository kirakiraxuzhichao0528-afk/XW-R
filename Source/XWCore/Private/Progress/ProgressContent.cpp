// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"

#include "Algo/Find.h"
#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/AIRules.h"
#include "World/Modifiers.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

/**
 * ============================================================================
 * 星位图 · 两条树干
 * ============================================================================
 *
 * 科技树干（12 颗 + 禁忌之学 5 颗）、文化树干（12 阶机构 + 众神 3 颗）；树枝挂在树干上：果实树枝点完一阶，
 * 这一阶的晋升仪式开放（`fruits`）；树叶树枝给楼、改良、装备、能力。数据在 `Content/XW/Data/ProgressTree.json`。
 *
 * 【一切解锁挂星】楼、改良按解锁标签（内容表里写 `Unlock.*`），其余按 Id；没有星解锁的锁着。
 *   开局能用的挂在文化树干第 1 颗「宫务大臣府」上，它开局就亮。
 * ============================================================================
 */

namespace XWProgress
{

FName GetRootNodeId()
{
	static const FName Root(TEXT("Star.Inst.Chamberlain"));   // 文化树干第 1 颗「宫务大臣府」
	return Root;
}

namespace
{
	// 开局就亮的那颗星：实体表加文明时叫
	void LightRootOnCivilizationAdded(FCivilization& Civilization)
	{
		Civilization.Progress.Researched.Add(GetRootNodeId());
	}

	FXWCivilizationInitRegistrar GLightRoot(&LightRootOnCivilizationAdded);
}

namespace
{
	/** 各类型解锁物「表里有没有」的判定，由被解锁的系统登记 */
	FUnlockTargetExists* UnlockTargetChecks()
	{
		static FUnlockTargetExists Checks[static_cast<int32>(EUnlockType::Num)] = {};
		return Checks;
	}
	FUnlockTargetName* UnlockTargetNames()
	{
		static FUnlockTargetName Names[static_cast<int32>(EUnlockType::Num)] = {};
		return Names;
	}
}

void AddUnlockTargetCheck(EUnlockType Type, FUnlockTargetExists Exists)
{
	if (Exists && static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num)) { UnlockTargetChecks()[static_cast<int32>(Type)] = Exists; }
}

void AddUnlockTargetName(EUnlockType Type, FUnlockTargetName Name)
{
	if (Name && static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num)) { UnlockTargetNames()[static_cast<int32>(Type)] = Name; }
}

FString GetUnlockTargetName(EUnlockType Type, FName Id)
{
	const FUnlockTargetName Name = static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num) ? UnlockTargetNames()[static_cast<int32>(Type)] : nullptr;
	return Name ? Name(Id) : FString();
}

namespace
{
	/** 按解锁标签解锁的内容：各自登记 */
	struct FUnlockTagSource
	{
		FGetContentTags GetTags = nullptr;
		FListContentIds ListIds = nullptr;
	};

	FUnlockTagSource* UnlockTagSources()
	{
		static FUnlockTagSource Sources[static_cast<int32>(EUnlockType::Num)] = {};
		return Sources;
	}
}

void AddUnlockTagSource(EUnlockType Type, FGetContentTags GetTags, FListContentIds ListIds)
{
	if (GetTags && ListIds && static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num)) { UnlockTagSources()[static_cast<int32>(Type)] = { GetTags, ListIds }; }
}

bool IsUnlockTag(FName Tag)
{
	return Tag.ToString().StartsWith(TEXT("Unlock."), ESearchCase::CaseSensitive);
}

bool UsesUnlockTags(EUnlockType Type)
{
	return static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num) && UnlockTagSources()[static_cast<int32>(Type)].GetTags != nullptr;
}

const TArray<FName>* GetContentTags(EUnlockType Type, FName Id)
{
	return UsesUnlockTags(Type) ? UnlockTagSources()[static_cast<int32>(Type)].GetTags(Id) : nullptr;
}

void GetTaggedContent(FName Tag, TArray<FProgressUnlock>& Out)
{
	Out.Reset();
	for (int32 T = 0; T < static_cast<int32>(EUnlockType::Num); ++T)
	{
		const FUnlockTagSource& Source = UnlockTagSources()[T];
		if (!Source.ListIds) { continue; }
		TArray<FName> Ids;
		Source.ListIds(Ids);
		for (FName Id : Ids)
		{
			const TArray<FName>* Tags = Source.GetTags(Id);
			if (Tags && Tags->Contains(Tag)) { Out.Add(FProgressUnlock(static_cast<EUnlockType>(T), Id)); }
		}
	}
}

namespace
{
	FGetReplaced* ReplacedLookups()
	{
		static FGetReplaced Lookups[static_cast<int32>(EUnlockType::Num)] = {};
		return Lookups;
	}
}

void AddReplacedLookup(EUnlockType Type, FGetReplaced Lookup)
{
	if (Lookup && static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num)) { ReplacedLookups()[static_cast<int32>(Type)] = Lookup; }
}

FName GetReplaced(EUnlockType Type, FName Id)
{
	const FGetReplaced Lookup = static_cast<int32>(Type) < static_cast<int32>(EUnlockType::Num) ? ReplacedLookups()[static_cast<int32>(Type)] : nullptr;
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

	/** 按英文 Id 找枚举值（Id 由传进来的 Get*Id 给） */
	template <typename TEnum>
	bool ParseName(const FString& Text, int32 Count, const TCHAR* (*NameOf)(TEnum), TEnum& Out)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Text == NameOf(static_cast<TEnum>(Index))) { Out = static_cast<TEnum>(Index); return true; }
		}
		return false;
	}

	/** 读星表里的一颗星（`nodes` 的第 Index 项）：读对了加进 Set，读错的记进 OutErrors */
	void LoadNode(const TSharedPtr<FJsonValue>& Value, int32 Index, FProgressTreeSet& Set, TArray<FString>& OutErrors)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Value->TryGetObject(Obj))
		{
			OutErrors.Add(FString::Printf(TEXT("%s node %d is not an object"), ProgressFile, Index + 1));
			return;
		}
		const FJsonObject& O = **Obj;
		FProgressNode Node;
		FString Text;
		const int32 ErrorsBefore = OutErrors.Num();
		auto Where = [&]() { return FString::Printf(TEXT("%s node #%d \"%s\""), ProgressFile, Index + 1, *Node.Id.ToString()); };

		if (!O.TryGetStringField(TEXT("id"), Text) || Text.IsEmpty())
		{
			OutErrors.Add(FString::Printf(TEXT("%s node %d has no id"), ProgressFile, Index + 1));
			return;
		}
		Node.Id = FName(*Text);
		if (Set.FindNode(Node.Id)) { OutErrors.Add(Where() + TEXT(" duplicate id")); return; }

		Node.DisplayName = XWData::Text(TEXT("ProgressTree"), Node.Id.ToString(), TEXT("Name"), &OutErrors);
		Node.Description = XWData::Text(TEXT("ProgressTree"), Node.Id.ToString(), TEXT("Desc"));   // 说明可以不写
		if (!O.TryGetStringField(TEXT("tree"), Text)
			|| !ParseName<EProgressTree>(Text, static_cast<int32>(EProgressTree::Num), &GetProgressTreeId, Node.Tree))
		{
			OutErrors.Add(Where() + FString::Printf(TEXT(" tree must be Technology / Civic, got \"%s\""), *Text));
		}
		if (!O.TryGetStringField(TEXT("kind"), Text)
			|| !ParseName<EProgressNodeKind>(Text, static_cast<int32>(EProgressNodeKind::Num), &GetProgressNodeKindId, Node.Kind))
		{
			OutErrors.Add(Where() + FString::Printf(TEXT(" kind must be Trunk / Fruit / Leaf, got \"%s\""), *Text));
		}
		static const TCHAR* const Eras[] = { TEXT("Ancient"), TEXT("Classical"), TEXT("Steam"), TEXT("Forbidden"), TEXT("Gods") };
		if (O.TryGetStringField(TEXT("era"), Text) && Algo::Find(Eras, Text) != nullptr) { Node.Era = FName(*Text); }
		else { OutErrors.Add(Where() + FString::Printf(TEXT(" era must be Ancient / Classical / Steam / Forbidden / Gods, got \"%s\""), *Text)); }
		if (O.TryGetStringField(TEXT("fruit"), Text) && !Text.IsEmpty()) { Node.Fruit = FName(*Text); }
		if ((Node.Kind == EProgressNodeKind::Fruit) != !Node.Fruit.IsNone()) { OutErrors.Add(Where() + TEXT(" fruit branches (kind Fruit) and only they name a fruit")); }
		double Number = 0.0;
		if (O.TryGetNumberField(TEXT("cost"), Number)) { Node.Cost = static_cast<float>(Number); }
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
					|| !ParseName<EUnlockType>(Type, static_cast<int32>(EUnlockType::Num), &GetUnlockTypeId, UnlockType) || Id.IsEmpty())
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

		if (O.TryGetStringField(TEXT("effects"), Text) && !Text.IsEmpty())   // 星的效果，写法同各表的 Effects 列
		{
			FString Error;
			if (!XWModifiers::ParseEntries(Text, Node.Effects, Error)) { OutErrors.Add(Where() + TEXT(" effects: ") + Error); }
		}

		if (OutErrors.Num() == ErrorsBefore) { Set.AddNode(Node); }
	}

	/** 读星表的果实（`fruits`）：哪一阶、要哪颗果实先结、要哪几根树枝；再查每根果实树枝的果实都在 */
	void LoadFruits(const FJsonObject& Root, FProgressTreeSet& Set, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* Fruits = nullptr;
		if (Root.TryGetArrayField(TEXT("fruits"), Fruits))
		{
			for (const TSharedPtr<FJsonValue>& V : *Fruits)
			{
				const TSharedPtr<FJsonObject>* FO = nullptr;
				FString Rank;
				ESequenceRank Parsed = ESequenceRank::Mortal;
				if (!V->TryGetObject(FO) || !(*FO)->TryGetStringField(TEXT("rank"), Rank) || !XWData::FindEnumByName(Rank, &GetSequenceRankId, Parsed))
				{
					OutErrors.Add(FString::Printf(TEXT("%s bad fruit (rank \"%s\")"), ProgressFile, *Rank));
					continue;
				}
				FProgressFruit F;
				F.Rank = FName(*Rank);
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if ((*FO)->TryGetArrayField(TEXT("requires"), List)) { for (const TSharedPtr<FJsonValue>& R : *List) { F.Requires.Add(FName(*R->AsString())); } }
				if ((*FO)->TryGetArrayField(TEXT("branches"), List)) { for (const TSharedPtr<FJsonValue>& B : *List) { F.Branches.Add(FName(*B->AsString())); } }
				if (Set.FindFruit(F.Rank)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate fruit %s"), ProgressFile, *Rank)); continue; }
				for (FName B : F.Branches) { if (!Set.FindNode(B)) { OutErrors.Add(FString::Printf(TEXT("%s fruit %s branch \"%s\" is not a star"), ProgressFile, *Rank, *B.ToString())); } }
				for (FName R : F.Requires) { if (!Set.FindFruit(R)) { OutErrors.Add(FString::Printf(TEXT("%s fruit %s requires \"%s\" which is not an earlier fruit"), ProgressFile, *Rank, *R.ToString())); } }
				Set.AddFruit(F);
			}
		}
		for (const FProgressNode& N : Set.GetAllNodes())
		{
			if (N.Kind == EProgressNodeKind::Fruit && !Set.FindFruit(N.Fruit)) { OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" fruit %s is not in fruits"), ProgressFile, *N.Id.ToString(), *N.Fruit.ToString())); }
		}
	}

	/** 读 `ProgressTree.json` */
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
			LoadNode((*Nodes)[Index], Index, Set, OutErrors);
		}

		// 果实：哪一阶、要哪颗果实先结、要哪几根树枝
		LoadFruits(*Root, Set, OutErrors);

		Set.RebuildIndex();
		TArray<FString> Structural;
		Set.Validate(Structural);   // 前置不存在、同一样东西被两个节点解锁、有环
		for (const FString& E : Structural) { OutErrors.Add(FString::Printf(TEXT("%s %s"), ProgressFile, *E)); }

		TreeStorage() = MoveTemp(Set);
		TreeLoaded() = true;
	}

	/** 效果骨架的提供方「星」：对象所属文明点亮的每颗星，交出它的效果。按星表的顺序，确定性 */
	void ProvideStarEffects(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Stars");   // 性能取样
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
		for (FProgressNode& N : TreeStorage().GetAllNodesForText())
		{
			N.DisplayName = XWData::Text(TEXT("ProgressTree"), N.Id.ToString(), TEXT("Name"));
			N.Description = XWData::Text(TEXT("ProgressTree"), N.Id.ToString(), TEXT("Desc"));
		}
	});   // 切语言时重填显示文字

	/** 跨表校验：解锁的东西要在各自的表里存在。解锁标签在这里查（要以 Unlock. 开头、有内容带它）；楼、改良不许被星直接点名；
	 *  其余类型查各系统登记的判定（`FXWUnlockTargetRegistrar`），没人登记的类型不查。反过来，内容表里写的解锁标签要有星解锁 */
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
				case EUnlockType::Building:
				case EUnlockType::Improvement:
					// 楼、改良只按解锁标签：星上直接点名的不算数
					OutErrors.Add(FString::Printf(TEXT("%s node \"%s\" names %s \"%s\" directly; unlock a Tag (Unlock.*) and put that tag on the row"),
						ProgressFile, *Node.Id.ToString(), GetUnlockTypeId(U.Type), *U.Id.ToString()));
					continue;
				default:
					// 其余类型（政体、国策、项目、构筑神迹、装备等）：由各自的系统登记判定
					if (static_cast<int32>(U.Type) < static_cast<int32>(EUnlockType::Num))
					{
						if (const FUnlockTargetExists Exists = UnlockTargetChecks()[static_cast<int32>(U.Type)]) { bOk = Exists(U.Id); }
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
		for (int32 T = 0; T < static_cast<int32>(EUnlockType::Num); ++T)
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
							GetUnlockTypeId(static_cast<EUnlockType>(T)), *Id.ToString(), *Tag.ToString(), ProgressFile));
					}
				}
			}
		}
	}

	struct FTreeCheckRegistrar
	{
		FTreeCheckRegistrar() { XWData::RegisterCheck(TEXT("ProgressTree references"), &CheckTreeReferences); }
	} GTreeCheck;

	/** 跨表校验：资源表的 RevealedBy 要是存在的星，或 Later（后面时代，还没有星）。资源表不回头调星位图 */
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

	/** 跨表校验：AIRules 的 ResearchEffect 键是 Default 或效果目录里的 Id（星的效果估分；AIRules 不回头调效果骨架） */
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
