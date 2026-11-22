// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/GodTypes.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "World/Items.h"
#include "World/ItemTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Disasters.h"
#include "World/TileTypes.h"

// 神与途径的内容（2026-10-23 从代码搬进数据表）：
//   `Pathways.csv`          途径 Id、四维份额、主属性个数、开局神性
//   `PantheonRelations.csv` 神谱上设计好的相邻 / 拉远关系
//   名字类文字在文字表，键 `God.<Id 去掉 Path.>.<字段>`（Name / God / Trait / AncientCiv）

const TCHAR* GetHomeWalkScopeId(EHomeWalkScope Scope)
{
	switch (Scope)
	{
	case EHomeWalkScope::None:           return TEXT("None");
	case EHomeWalkScope::OwnTerritory:   return TEXT("OwnTerritory");
	case EHomeWalkScope::OwnUntilWading: return TEXT("OwnUntilWading");
	default:                             return TEXT("");
	}
}

namespace
{
	const TCHAR* PathwayFile = TEXT("Pathways.csv");
	const TCHAR* RelationFile = TEXT("PantheonRelations.csv");

	struct FPathwayStore
	{
		TArray<FPathwayDef> Defs;
		TMap<FName, int32> Index;   // 派生索引，不进存档
		TMap<FName, float> Divinity;   // 没填的不在这里 = 三柱神档
		bool bLoaded = false;
	};

	FPathwayStore& Store() { static FPathwayStore S; return S; }

	TArray<FPantheonRelation>& Relations() { static TArray<FPantheonRelation> Table; return Table; }
	bool& RelationsLoaded() { static bool b = false; return b; }

	/** `Path.Slumber` → `Slumber`：文字表的键段 */
	FString TextIdOf(FName Pathway)
	{
		FString Id = Pathway.ToString();
		Id.RemoveFromStart(TEXT("Path."));
		return Id;
	}

	void FillTexts(FPathwayDef& D, TArray<FString>* OutErrors)
	{
		const FString Id = TextIdOf(D.Id);
		D.DisplayName = XWData::Text(TEXT("God"), Id, TEXT("Name"), OutErrors);
		D.GodName = XWData::Text(TEXT("God"), Id, TEXT("God"), OutErrors);
		XWData::Text(TEXT("God"), Id, TEXT("Trait"), OutErrors);        // 读的时候现查（`GetTraitNameFor`），这里只校验有没有
		XWData::Text(TEXT("God"), Id, TEXT("AncientCiv"), OutErrors);   // 同上（`GetAncientCivilizationName`）
	}

	void LoadPathways(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility"), TEXT("PrimaryCount"), TEXT("Divinity"), TEXT("NoGod"), TEXT("FounderTerrain"),
			TEXT("HomeTerrains"), TEXT("HomeFeatures"), TEXT("HomeElevations"), TEXT("WalkOn"), TEXT("WalkScope"), TEXT("YieldBonus"), TEXT("DisasterHalf"), TEXT("Succession") };
		static const EAttribute ShareOrder[] = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
		static const TCHAR* ShareColumns[] = { TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility") };

		FPathwayStore Out;
		FXWCsvTable T;
		XWData::LoadCsv(PathwayFile, Required, T, OutErrors);
		auto Cell = [&T](int32 Row, const TCHAR* Name) { return T.Get(Row, T.FindColumn(Name)).TrimStartAndEnd(); };

		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FPathwayDef D;
			D.Id = FName(*Cell(Row, TEXT("Id")));
			if (D.Id.IsNone() || !D.Id.ToString().StartsWith(TEXT("Path.")) || Out.Index.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty, duplicate or not Path.*")); }

			float Sum = 0.0f;
			for (int32 I = 0; I < UE_ARRAY_COUNT(ShareColumns); ++I)
			{
				const FString V = Cell(Row, ShareColumns[I]);
				if (!V.IsNumeric() || FCString::Atof(*V) < 0.0f) { OutErrors.Add(T.Where(Row, ShareColumns[I]) + TEXT(" must be a number >= 0")); continue; }
				D.AttributeShares[(int32)ShareOrder[I]] = FCString::Atof(*V);
				Sum += D.AttributeShares[(int32)ShareOrder[I]];
			}
			if (!FMath::IsNearlyEqual(Sum, 1.0f, 0.001f)) { OutErrors.Add(T.Where(Row, TEXT("Strength")) + FString::Printf(TEXT(" shares must add up to 1 (now %.3f)"), Sum)); }

			const FString Primary = Cell(Row, TEXT("PrimaryCount"));
			D.PrimaryAttributeCount = FCString::Atoi(*Primary);
			if (!Primary.IsNumeric() || D.PrimaryAttributeCount < 1 || D.PrimaryAttributeCount > (int32)EAttribute::Num) { OutErrors.Add(T.Where(Row, TEXT("PrimaryCount")) + TEXT(" must be 1 ~ 4")); }

			const FString Divinity = Cell(Row, TEXT("Divinity"));
			if (!Divinity.IsEmpty() && (!Divinity.IsNumeric() || FCString::Atof(*Divinity) <= 0.0f)) { OutErrors.Add(T.Where(Row, TEXT("Divinity")) + TEXT(" must be empty or a number > 0")); }

			const FString NoGod = Cell(Row, TEXT("NoGod"));
			if (!NoGod.IsEmpty() && NoGod != TEXT("Yes")) { OutErrors.Add(T.Where(Row, TEXT("NoGod")) + TEXT(" must be empty or Yes")); }
			D.bNoGod = NoGod == TEXT("Yes");
			D.Succession = FName(*Cell(Row, TEXT("Succession")));
			if (!(D.Succession == TEXT("Hereditary") || D.Succession == TEXT("Abdication") || D.Succession == TEXT("Election") || D.Succession == TEXT("Divine") || D.Succession == TEXT("Protagonist"))) { OutErrors.Add(T.Where(Row, TEXT("Succession")) + TEXT(" must be Hereditary, Abdication, Election, Divine or Protagonist")); }
			TArray<FString> Favored;
			Cell(Row, TEXT("FounderTerrain")).ParseIntoArray(Favored, TEXT("|"));
			for (FString& F : Favored)
			{
				F.TrimStartAndEndInline();
				bool bKnown = false;
				for (int32 I = 0; I < (int32)ETerrainType::Num; ++I) { if (F == GetTerrainId((ETerrainType)I)) { bKnown = true; } }
				for (int32 I = 0; I < (int32)EFeatureType::Num; ++I) { if (F == GetFeatureId((EFeatureType)I)) { bKnown = true; } }
				if (!bKnown) { OutErrors.Add(T.Where(Row, TEXT("FounderTerrain")) + TEXT(" unknown terrain or feature: ") + F); continue; }
				D.FounderTerrain.Add(FName(*F));
			}

			// 地形特色（2.0 落地 B2-10）
			XWData::ParseEnumList(T, Row, TEXT("HomeTerrains"), &GetTerrainId, D.HomeTerrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("HomeFeatures"), &GetFeatureId, D.HomeFeatures, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("HomeElevations"), &GetElevationId, D.HomeElevations, OutErrors);
			TArray<FString> Walk;
			Cell(Row, TEXT("WalkOn")).ParseIntoArray(Walk, TEXT("|"));
			for (FString& W : Walk)
			{
				W.TrimStartAndEndInline();
				ETerrainType Terrain;
				EElevationType Elevation;
				if (XWData::FindEnumByName(W, &GetTerrainId, Terrain)) { D.WalkTerrains.Add(Terrain); }
				else if (XWData::FindEnumByName(W, &GetElevationId, Elevation)) { D.WalkElevations.Add(Elevation); }
				else { OutErrors.Add(T.Where(Row, TEXT("WalkOn")) + TEXT(" unknown terrain or elevation: ") + W); }
			}
			XWData::ParseEnumCell(T, Row, TEXT("WalkScope"), &GetHomeWalkScopeId, D.WalkScope, OutErrors, true, EHomeWalkScope::None);
			if ((D.WalkTerrains.Num() + D.WalkElevations.Num() > 0) != (D.WalkScope != EHomeWalkScope::None)) { OutErrors.Add(T.Where(Row, TEXT("WalkScope")) + TEXT(" must be set exactly when WalkOn is set")); }
			XWData::ParseEnumCell(T, Row, TEXT("YieldBonus"), &GetYieldId, D.HomeYield, OutErrors, true, EYieldType::Num);
			const FString Disaster = Cell(Row, TEXT("DisasterHalf"));
			EDisasterKind DisasterKind;
			if (!Disaster.IsEmpty())
			{
				if (XWData::FindEnumByName(Disaster, &GetDisasterKindId, DisasterKind)) { D.HomeDisaster = FName(*Disaster); }
				else { OutErrors.Add(T.Where(Row, TEXT("DisasterHalf")) + TEXT(" unknown disaster: ") + Disaster); }
			}

			FillTexts(D, &OutErrors);
			if (OutErrors.Num() == Before)
			{
				if (!Divinity.IsEmpty()) { Out.Divinity.Add(D.Id, FCString::Atof(*Divinity)); }
				Out.Index.Add(D.Id, Out.Defs.Num());
				Out.Defs.Add(MoveTemp(D));
			}
		}
		Out.bLoaded = true;
		Store() = MoveTemp(Out);
	}

	void LoadRelations(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("A"), TEXT("B"), TEXT("Near"), TEXT("Reason") };
		TArray<FPantheonRelation> Out;
		FXWCsvTable T;
		XWData::LoadCsv(RelationFile, Required, T, OutErrors);
		auto Cell = [&T](int32 Row, const TCHAR* Name) { return T.Get(Row, T.FindColumn(Name)).TrimStartAndEnd(); };
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FPantheonRelation R;
			R.A = Cell(Row, TEXT("A"));
			R.B = Cell(Row, TEXT("B"));
			const FString Near = Cell(Row, TEXT("Near"));
			R.Reason = Cell(Row, TEXT("Reason"));
			if (Near != TEXT("0") && Near != TEXT("1")) { OutErrors.Add(T.Where(Row, TEXT("Near")) + TEXT(" must be 0 or 1")); continue; }
			if (R.A.IsEmpty() || R.B.IsEmpty() || R.A == R.B) { OutErrors.Add(T.Where(Row, TEXT("A")) + TEXT(" A and B must be two different pathways")); continue; }
			R.bNear = Near == TEXT("1");
			Out.Add(MoveTemp(R));
		}
		Relations() = MoveTemp(Out);
		RelationsLoaded() = true;
	}

	/**
	 * 别的表读的时候就要查途径（术式打法、神的特色……），而重读按表名排序，轮不到这张先读 ——
	 * 没读过就先读一遍（错误由登记的那次重读报）
	 */
	const FPathwayStore& EnsurePathways()
	{
		if (!Store().bLoaded) { TArray<FString> Ignored; LoadPathways(Ignored); }
		return Store();
	}

	FXWDataTableRegistrar GPathways(TEXT("Pathways"), [](TArray<FString>& OutErrors) { LoadPathways(OutErrors); });
	FXWDataTableRegistrar GRelations(TEXT("PantheonRelations"), [](TArray<FString>& OutErrors) { LoadRelations(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FPathwayDef& D : Store().Defs) { FillTexts(D, nullptr); } });

	/** 跨表：关系两头都要是途径表里的途径 */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("Pantheon relations"), [](TArray<FString>& OutErrors)
			{
				for (const FPantheonRelation& R : XWPantheonContent::GetRelations())
				{
					for (const FString& Side : { R.A, R.B })
					{
						if (!XWPantheonContent::FindPathway(FName(*Side))) { OutErrors.Add(FString::Printf(TEXT("PantheonRelations.csv \"%s\" is not in Pathways.csv"), *Side)); }
					}
				}
			});
		}
	} GCheck;
}

FString GetTraitNameFor(FName Pathway, int32 Index)
{
	// 特质名同时就是准神的称号；每位神只有一份特质，Index 正常总是 0（留着编号只为将来分出多份时不重名）
	if (!XWPantheonContent::FindPathway(Pathway))
	{
		// 表外的途径：退回一个看得出没配名字的串，别静悄悄给个漂亮名字
		return FString::Printf(TEXT("Unnamed trait (%s)"), *Pathway.ToString());
	}
	const FString Name = XWData::Text(TEXT("God"), TextIdOf(Pathway), TEXT("Trait"));
	return Index == 0
		? Name
		: XWText::Fmt(TEXT("God.TraitNumbered"), TEXT("Name"), FText::FromString(Name), TEXT("Index"), XWText::Int(Index + 1));
}

namespace XWPantheonContent
{

const TArray<FPathwayDef>& GetPathways()
{
	// ⚠️ 犹格那一行在 `XWWorld.cpp` 的造神循环里跳过：犹格是玩家，单独造；不挡就会多出第二个犹格，还从理性池划走一份，守恒当场就破
	return EnsurePathways().Defs;
}

const FPathwayDef* FindPathway(FName Id)
{
	const FPathwayStore& S = EnsurePathways();
	const int32* Found = S.Index.Find(Id);
	return Found ? &S.Defs[*Found] : nullptr;
}

const TArray<FPantheonRelation>& GetRelations()
{
	if (!RelationsLoaded()) { TArray<FString> Ignored; LoadRelations(Ignored); }
	return Relations();
}

float GetGodDivinity(FName Pathway)
{
	const FPathwayStore& S = EnsurePathways();
	if (const float* Divinity = S.Divinity.Find(Pathway)) { return *Divinity; }

	// 表里空着的是三柱神档：值引用神的神性上限，9000 只有一处真值
	if (S.Index.Contains(Pathway)) { return GetGodDivinityCeiling(); }

	// ⚠️ 表外的途径退回外神中档，而不是 0 —— 神性为 0 的神打不了仗
	return 6300.0f;
}

FAttributes GetGodAttributes(FName Pathway, const FGodAttributeTier& Tier)
{
	FAttributes Out;

	// ⚠️ 成长全部置 1.0 —— 成长是出生滚出来的，神没有出生；留在 0 上的话，将来任何 `AddBonus` 都会乘 0 静默失效
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Out.Growth[Index] = 1.0f;
	}

	const FPathwayDef* Def = FindPathway(Pathway);

	// 途径查不到就只给底盘：一个四维平均的神，不是四维全 0 的靶子
	if (!Def)
	{
		for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
		{
			Out.Values[Index] = Tier.Base;
		}
		return Out;
	}

	// 份额走 `GetAttributeWeight()`，它自己会乘主属性乘数（专精 1.00 / 双修 1.15 / 全面 1.10），这里不要再乘
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Out.Values[Index] = Tier.Base + Tier.Budget * Def->GetAttributeWeight((EAttribute)Index);
	}
	return Out;
}

FString GetAncientCivilizationName(FName PathwayId)
{
	// 按神话原典配（XY-8，2026-09-21 用户定稿）；犹格那一行「亚狄斯」是暂用，原典里犹格没有固定居所
	return FindPathway(PathwayId) ? XWData::Text(TEXT("God"), TextIdOf(PathwayId), TEXT("AncientCiv")) : FString();
}

} // namespace XWPantheonContent

namespace
{
	/** ⭐ 每位神最多分化几份特质 —— ⚠️ 与 `FDivineStateParams::TraitsPerGod` 对齐 */
	constexpr int32 TraitDefsPerPathway = 4;

	/** 特质道具（道具表序号 3，解耦 J4）：途径表在神这侧，由这里按表序登记给道具表，道具不回头读途径 */
	void AppendTraits(TArray<FItemDef>& Out)
	{
		// --- ⭐⭐ 特质：一条途径 × 几份 ---
		//
		//   ⚠️ 特质是**唯一且稀缺**的，⭐ 而且它是唯一能被「容纳」的东西。
		for (const FPathwayDef& Pathway : XWPantheonContent::GetPathways())
		{
			if (Pathway.bNoGod) { continue; }   // 不生成神的途径没有特质（2.0 落地 B1-1）
			for (int32 Index = 0; Index < TraitDefsPerPathway; ++Index)
			{
				FItemDef& Def = Out.AddDefaulted_GetRef();
				Def.Id = FName(*FString::Printf(TEXT("Trait.%s.%d"),
					*Pathway.Id.ToString(), Index));
				Def.DisplayName = GetTraitNameFor(Pathway.Id, Index);
				Def.Category = XWItems::GetTraitCategory();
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

	FXWItemKindRegistrar GTraitItems(3, &AppendTraits);
}
