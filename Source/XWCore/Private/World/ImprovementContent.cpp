// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ImprovementTypes.h"
#include "Entity/GodTypes.h"

#include "Core/XWData.h"
#include "World/ResourceTypes.h"
#include "World/ProductionItem.h"
#include "Progress/ProgressTree.h"
#include "World/Modifiers.h"
#include "World/XWWorld.h"

namespace XWImprovements
{

// ⚠️⚠️ 数值是**文明6 真数据**（2026-09-01、2026-09-11 两次上网查证），改 `Improvements.csv` 前先看这几条：
//    · 农场在文明6 里不需要任何科技 —— 所以星位图里不挂任何节点
//    · 种植园、营地给**金币 +2**
//    · 硝石归矿山；伐木场只在森林上（取原版 +1 生产力，风云变幻才是 +2）
//    · 渔船与海上的油井现在建不了：水域对陆地上的人不可通行，登船归海军那一块
//    · 「一种资源只配一种改良」是硬约束，所以海岸上的石油暂时够不着（文明6 那边是海上钻井平台）
namespace
{
	const TCHAR* ImprovementFile = TEXT("Improvements.csv");

	TArray<FImprovementDef>& ImprovementStorage() { static TArray<FImprovementDef> T; return T; }
	bool& ImprovementLoaded() { static bool b = false; return b; }

	/** 读 `Improvements.csv`（2026-09-27 起数据驱动，ER-6-10D D-5；原来写死在这个文件里，靠 Git 兜底） */
	void LoadImprovements(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Yields"), TEXT("Housing"),
			TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("TerrainOverrideFeatures"), TEXT("RequiresResource"),
			TEXT("ImprovedResources"), TEXT("PowerOutput"), TEXT("RequiresWater"),
			TEXT("DamageTakenPct"), TEXT("MountainPass"), TEXT("Effects"), TEXT("Tags"),
			TEXT("UniqueTo"), TEXT("Replaces"), TEXT("Doctrine"), TEXT("Placement"), TEXT("Nudge"),
			TEXT("Tier"), TEXT("SameNeighborYields"), TEXT("HaltsEnemies"), TEXT("Specials") };

		TArray<FImprovementDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(ImprovementFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FImprovementDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("Improvements"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("Yields")), D.Yields, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Housing")), D.Housing, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Terrains"), &GetTerrainId, D.AllowedTerrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Features"), &GetFeatureId, D.AllowedFeatures, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Elevations"), &GetElevationId, D.AllowedElevations, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("TerrainOverrideFeatures"), &GetFeatureId, D.TerrainOverrideFeatures, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("RequiresResource")), D.bRequiresResource, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("ImprovedResources"), D.ImprovedResources);
			XWData::ParseIntOrZero(T, Row, C(TEXT("PowerOutput")), D.PowerOutput, OutErrors);

			XWData::ParseBoolCell(T, Row, C(TEXT("RequiresWater")), D.bRequiresWater, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("DamageTakenPct")), D.DamageTakenPct, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("MountainPass")), D.bMountainPass, OutErrors);

			// 地块经营（第一版落地 L2a-5b）：档、同类相邻、哨堡挡人
			XWData::ParseIntOrZero(T, Row, C(TEXT("Tier")), D.Tier, OutErrors);
			if (D.Tier < 1 || D.Tier > 3) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be 1, 2 or 3")); }
			XWData::ParseYieldsCell(T, Row, C(TEXT("SameNeighborYields")), D.SameNeighborYields, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("HaltsEnemies")), D.bHaltsEnemies, OutErrors);

			XWData::ParseIdList(T, Row, TEXT("Tags"), D.Tags);
			D.UniqueTo = XWData::ParseIdCell(T, Row, TEXT("UniqueTo"));
			D.Replaces = XWData::ParseIdCell(T, Row, TEXT("Replaces"));
			if (D.UniqueTo.IsNone() != D.Replaces.IsNone())
			{
				OutErrors.Add(T.Where(Row, TEXT("Replaces")) + TEXT(" UniqueTo and Replaces must be filled together"));
			}

			// 教义场所（5j）：教义、位置条件、引导
			D.Doctrine = XWData::ParseIdCell(T, Row, TEXT("Doctrine"));
			D.Nudge = T.Get(Row, C(TEXT("Nudge"))).TrimStartAndEnd();
			{
				FString PlaceError;
				if (!XWPlacement::Parse(T.Get(Row, C(TEXT("Placement"))), D.Placement, PlaceError, { TEXT("Spaced") })) { OutErrors.Add(T.Where(Row, TEXT("Placement")) + TEXT(" ") + PlaceError); }
			}

			// 给自己这一格的加成（3d-3b）：效果骨架写法，只看这一格就能算（格产出在假想地图上也要算）
			FString EffectError;
			const FString EffectText = T.Get(Row, C(TEXT("Effects"))).TrimStartAndEnd();
			if (!EffectText.IsEmpty() && (!XWModifiers::ParseEntries(EffectText, D.Effects, EffectError) || !XWModifiers::CheckTileLocal(D.Effects, EffectError)))
			{
				OutErrors.Add(FString::Printf(TEXT("%s %s"), *T.Where(Row, TEXT("Effects")), *EffectError));
			}

			// 神的特色（L9b）：只能用 Tile 范围的词；`NeighborYield.*` 的条件只能写「改良」（在相邻那一格上判断）
			const FString SpecialText = T.Get(Row, C(TEXT("Specials"))).TrimStartAndEnd();
			if (!SpecialText.IsEmpty())
			{
				FString SpecialError;
				if (!XWModifiers::ParseEntries(SpecialText, D.Specials, SpecialError)) { OutErrors.Add(FString::Printf(TEXT("%s %s"), *T.Where(Row, TEXT("Specials")), *SpecialError)); }
				for (const FModifierEntry& E : D.Specials)
				{
					const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
					if (Effect && Effect->Scope != EModifierScope::Tile) { OutErrors.Add(FString::Printf(TEXT("%s %s is not a Tile effect"), *T.Where(Row, TEXT("Specials")), *E.Effect.ToString())); }
					for (const FModifierCondition& Cond : E.Conditions)
					{
						if (Cond.Kind != TEXT("Improvement") || !E.Effect.ToString().StartsWith(TEXT("NeighborYield."))) { OutErrors.Add(FString::Printf(TEXT("%s %s: only NeighborYield.* may have a condition, and only Improvement"), *T.Where(Row, TEXT("Specials")), *E.Effect.ToString())); }
					}
				}
			}

			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		// 神的特色替换的要是通用改良，一条途径同一种只替换一次（3d-7）
		TSet<FString> Replaced;
		for (const FImprovementDef& D : Out)
		{
			if (D.Replaces.IsNone()) { continue; }
			const FImprovementDef* Base = Out.FindByPredicate([&D](const FImprovementDef& B) { return B.Id == D.Replaces; });
			if (!Base || !Base->UniqueTo.IsNone())
			{
				OutErrors.Add(FString::Printf(TEXT("%s improvement \"%s\" replaces \"%s\" which is not a generic improvement"), ImprovementFile, *D.Id.ToString(), *D.Replaces.ToString()));
			}
			bool bAlready = false;
			Replaced.Add(D.UniqueTo.ToString() + TEXT("/") + D.Replaces.ToString(), &bAlready);
			if (bAlready) { OutErrors.Add(FString::Printf(TEXT("%s pathway \"%s\" replaces \"%s\" twice"), ImprovementFile, *D.UniqueTo.ToString(), *D.Replaces.ToString())); }
		}

		ImprovementStorage() = MoveTemp(Out);
		ImprovementLoaded() = true;
	}

	// 改良按解锁标签挂星（第一版落地 L2a）
	const TArray<FName>* ImprovementUnlockTags(FName Id) { const FImprovementDef* D = XWImprovements::Find(Id); return D ? &D->Tags : nullptr; }
	void ImprovementListIds(TArray<FName>& Out) { for (const FImprovementDef& D : XWImprovements::GetAll()) { Out.Add(D.Id); } }
	FXWUnlockTagRegistrar GImprovementUnlockTags(EUnlockType::Improvement, &ImprovementUnlockTags, &ImprovementListIds);

	/** 神的特色跟着被替换的那种解锁（3d-7） */
	FName GetImprovementReplaced(FName Id)
	{
		for (const FImprovementDef& D : ImprovementStorage()) { if (D.Id == Id) { return D.Replaces; } }
		return FName();
	}
	FXWReplacedRegistrar GImprovementReplaced(EUnlockType::Improvement, &GetImprovementReplaced);

	FXWDataTableRegistrar GImprovementTable(TEXT("Improvements"), [](TArray<FString>& OutErrors) { LoadImprovements(OutErrors); });
	FXWTextRefreshRegistrar GImprovementText([]() { for (FImprovementDef& D : ImprovementStorage()) { D.DisplayName = XWData::Text(TEXT("Improvements"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 跨表：配的资源要在资源表里 */
	struct FImprovementCheckRegistrar
	{
		FImprovementCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Improvements references"), [](TArray<FString>& OutErrors)
			{
				for (const FImprovementDef& D : ImprovementStorage())
				{
					if (!D.UniqueTo.IsNone() && !XWPantheonContent::FindPathway(D.UniqueTo))   // 神的特色：UniqueTo 要是途径（3d-7）
					{
						OutErrors.Add(FString::Printf(TEXT("%s improvement \"%s\" UniqueTo \"%s\" is not a pathway"), ImprovementFile, *D.Id.ToString(), *D.UniqueTo.ToString()));
					}
					for (FName Resource : D.ImprovedResources)
					{
						if (!XWResources::Find(Resource))
						{
							OutErrors.Add(FString::Printf(TEXT("%s improvement \"%s\" resource \"%s\" is not in the resource table"), ImprovementFile, *D.Id.ToString(), *Resource.ToString()));
						}
					}
				}
			});
		}
	} GImprovementCheck;
}

const TArray<FImprovementDef>& GetAll()
{
	if (!ImprovementLoaded())
	{
		TArray<FString> Errors;
		LoadImprovements(Errors);
		XWData::LogErrors(TEXT("Improvements"), Errors);
	}
	return ImprovementStorage();
}

const FImprovementDef* Find(FImprovementId Id)
{
	const TArray<FImprovementDef>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

/** 表只有十来行，线性找；⚠️ 不缓存下标——热重载后顺序可能变 */
const FImprovementDef* Find(FName Name)
{
	for (const FImprovementDef& Def : GetAll())
	{
		if (Def.Id == Name) { return &Def; }
	}
	return nullptr;
}

FImprovementId FindId(FName Name)
{
	const TArray<FImprovementDef>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Id == Name)
		{
			return FImprovementId(static_cast<int16>(i));
		}
	}
	return FImprovementId();
}

bool IsKind(const FImprovementDef* Def, FName Kind)
{
	return Def && (Def->Id == Kind || (!Kind.IsNone() && Def->Replaces == Kind));
}

bool IsKind(FImprovementId Id, FName Kind)
{
	return Id.IsValid() && IsKind(Find(Id), Kind);
}

bool IsAvailableTo(FName ImprovementId, FName Pathway)
{
	const FImprovementDef* Def = Find(ImprovementId);
	if (!Def) { return true; }
	if (!Def->UniqueTo.IsNone()) { return Def->UniqueTo == Pathway; }
	if (Pathway.IsNone()) { return true; }
	for (const FImprovementDef& Other : GetAll())
	{
		if (Other.UniqueTo == Pathway && Other.Replaces == ImprovementId) { return false; }
	}
	return true;
}

FName FindImprovementForResource(FName ResourceName)
{
	// ⚠️ 按表的顺序取第一个能配的 —— 确定性，不按哈希。
	//    ⭐ 一种资源配一种通用改良，所以先遇到的就是答案（神的特色不算，3d-7）。
	for (const FImprovementDef& Def : GetAll())
	{
		if (Def.Improves(ResourceName) && Def.Replaces.IsNone())
		{
			return Def.Id;
		}
	}
	return NAME_None;
}

} // namespace XWImprovements


// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调改良
namespace
{
	bool ImprovementExistsForProgress(FName Id) { return XWImprovements::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GImprovementUnlockTarget(EUnlockType::Improvement, &ImprovementExistsForProgress);
}

// 登记给生产项的显示名（解耦 J6）：修复哪种改良，生产不回头调改良
namespace
{
	bool FindImprovementNameForProduction(FName Id, FString& OutName)
	{
		const FImprovementDef* Def = XWImprovements::Find(Id);
		if (!Def) { return false; }
		OutName = Def->DisplayName;
		return true;
	}

	FXWProductionNameRegistrar GRepairProductionName(EProductionItemType::Repair, &FindImprovementNameForProduction);
}

namespace
{
	/** 加成条件「改良」（骨架-效果，2026-10-19）：这一格有起作用的这种改良（被破坏的不算）；由改良登记，骨架不回头调这里 */
	bool ImprovementCondHas(const FXWWorld& World, const FModifierTarget& Subject, FName Name)
	{
		if (Subject.Tile == INDEX_NONE) { return false; }
		return XWImprovements::IsKind(World.GetMap().GetTile(Subject.Tile).GetWorkingImprovement(), Name);   // 神的特色改良也算它替换的那种（5c：教义「矿坑、采石场」）；被破坏的不算
	}

	FXWModifierConditionRegistrar GImprovementCond(TEXT("Improvement"), &ImprovementCondHas, ModifierRangeBit(EModifierScope::Tile), true);
}
