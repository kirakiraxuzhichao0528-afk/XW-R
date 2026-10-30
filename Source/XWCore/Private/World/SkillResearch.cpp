// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillResearch.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/BuildingTypes.h"
#include "World/Modifiers.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Items.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWSkillResearch
{

const FName ResearchPointId(TEXT("SkillResearch"));
const FName BlueprintResultId(TEXT("SkillBlueprint"));
const FName CopyResultId(TEXT("BlueprintCopy"));

namespace
{
	/** 从哪一级起全局唯一；没填对 = 都不唯一（开局检查会报） */
	ESkillGrade GlobalUniqueFrom(const FSkillResearchParams& Params)
	{
		ESkillGrade Grade = ESkillGrade::Num;
		XWData::FindEnumByName(Params.GlobalUniqueFrom.ToString(), &GetSkillGradeId, Grade);
		return Grade;
	}

	struct FSkillResearchCheck
	{
		FSkillResearchCheck()
		{
			XWData::RegisterCheck(TEXT("SkillResearch parameters"), [](TArray<FString>& OutErrors)
			{
				if (GlobalUniqueFrom(XWParams::Get<FSkillResearchParams>()) == ESkillGrade::Num)
				{
					OutErrors.Add(FString::Printf(TEXT("Params.csv SkillResearch.GlobalUniqueFrom must be D / C / B / A / S, got \"%s\""),
						*XWParams::Get<FSkillResearchParams>().GlobalUniqueFrom.ToString()));
				}
			});
		}
	} GSkillResearchCheck;

	/** 星解锁的术式研究品级要认得（第一版落地 L2a，原在时代表） */
	bool SkillGradeExistsForProgress(FName Id) { ESkillGrade Grade = ESkillGrade::D; return XWData::FindEnumByName(Id.ToString(), &GetSkillGradeId, Grade); }
	FXWUnlockTargetRegistrar GSkillGradeUnlockTarget(EUnlockType::SkillGrade, &SkillGradeExistsForProgress);

	// --- 图纸抄本这一类道具（序号 5，第一版落地 L9c T1）：一种，抄的是哪条记在实例的 Subject ---
	void AppendCopies(TArray<FItemDef>& Out)
	{
		FItemDef& Def = Out.AddDefaulted_GetRef();
		Def.Id = CopyResultId;
		Def.DisplayName = XWText::Str(TEXT("Item.BlueprintCopy"));
		Def.Category = CopyResultId;
		Def.bStorable = true;
		Def.bDroppable = true;
		Def.SlotCost = 1;
	}

	bool DescribeCopy(const FXWWorld& World, const FItemInstance& Item, const FItemDef& Def, FString& Out)
	{
		if (Def.Id != CopyResultId) { return false; }
		const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Item.Subject);
		Out = XWText::Fmt(TEXT("Item.BlueprintCopy.Of"), TEXT("Grade"), FText::FromString(Skill ? GetSkillGradeName(Skill->Grade) : TEXT("?")),
			TEXT("Name"), FText::FromString(Skill ? Skill->Name : Item.Subject.ToString()));
		return true;
	}

	FXWItemKindRegistrar GCopyItems(5, &AppendCopies, &DescribeCopy);

	/** 这个人身上带着的抄本 */
	void GetHeldCopies(const FXWWorld& World, FPersonHandle Who, TArray<FItemHandle>& Out)
	{
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, Who, Held);
		Held.Sort();
		for (FItemHandle H : Held) { if (IsCopy(World, H)) { Out.Add(H); } }
	}
}

void GetDrawCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, FDistrictHandle Campus, TArray<FName>& Out)
{
	Out.Reset();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FDistrict* District = World.GetDistricts().Find(Campus);
	if (!Civ || !District) { return; }

	// 能抽哪几级 = 本国点亮的星解锁了的品级（第一版落地 L2a；原由时代表按时代开放）
	bool bGrade[(int32)ESkillGrade::Num] = {};
	for (int32 G = 0; G < (int32)ESkillGrade::Num; ++G)
	{
		bGrade[G] = XWProgress::IsUnlocked(EUnlockType::SkillGrade, FName(GetSkillGradeId((ESkillGrade)G)), Civ->Progress, World.GetTrees());
	}

	const ESkillGrade UniqueFrom = GlobalUniqueFrom(World.SkillResearchParams);
	TArray<FCivilizationHandle> AllCivs;
	World.GetEntities().GetAllCivilizations(AllCivs);

	TSet<FName> WonderSkills;   // 建图时分给神迹的只能探神迹拿到，研究抽不到（第一版落地 L5d）
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks) { WonderSkills.Append(Inst.RewardSkills); }

	TSet<FName> CopiesHere;   // 本国库里、身上已经有抄本的（下一次结算就用掉）不再抽（L9c T1）
	{
		TArray<FItemHandle> Copies;
		GetStoredCopies(World, CivHandle, Copies);
		for (FPersonHandle H : Civ->People) { GetHeldCopies(World, H, Copies); }
		for (FItemHandle H : Copies) { FName S; if (IsCopy(World, H, &S)) { CopiesHere.Add(S); } }
	}

	for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
	{
		if (!Def.IsConverted() || !bGrade[(int32)Def.Grade]) { continue; }
		if (HasBlueprint(*Civ, Def.Id) || WonderSkills.Contains(Def.Id) || CopiesHere.Contains(Def.Id)) { continue; }

		if ((int32)Def.Grade >= (int32)UniqueFrom)
		{
			const bool bTaken = AllCivs.ContainsByPredicate([&World, &Def](FCivilizationHandle H)
			{
				const FCivilization* Other = World.GetEntities().FindCivilization(H);
				return Other && HasBlueprint(*Other, Def.Id);
			});
			if (bTaken) { continue; }
		}
		Out.Add(Def.Id);
	}
}

FName DrawBlueprint(FXWWorld& World, FCivilizationHandle CivHandle, FDistrictHandle Campus)
{
	TArray<FName> Candidates;
	GetDrawCandidates(World, CivHandle, Campus, Candidates);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || Candidates.Num() == 0) { return NAME_None; }

	const FName Skill = Candidates[World.GetRandom(EXWRandom::Research).RandRange(0, Candidates.Num() - 1)];
	AddBlueprint(*Civ, Skill);

	const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s drew skill blueprint %s (grade %s, %d candidates)"),
		*Civ->Name, Def ? *Def->Name : *Skill.ToString(), Def ? GetSkillGradeName(Def->Grade) : TEXT("?"), Candidates.Num());
	return Skill;
}

void TickCivilization(FXWWorld& World, FCivilizationHandle CivHandle, TArray<FName>& OutUnlocked)
{
	OutUnlocked.Reset();

	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }

	// --- 各城建筑的每回合点数入库 ---
	TArray<FCityHandle> OwnedCities;
	World.GetCities().GetCitiesOf(CivHandle, OwnedCities);
	for (FCityHandle City : OwnedCities)
	{
		// 效果「术式研究点数」（3d-3 起走效果骨架；原建筑表 Points 列）
		if (const float Gain = XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("SkillResearchPoints"), 0.0f); Gain > 0.0f)
		{
			Civ->Points.FindOrAdd(ResearchPointId) += Gain;
		}
	}

	// --- 按顺序解开：够就解，不够就停（不跳着解便宜的） ---
	float* Stock = Civ->Points.Find(ResearchPointId);
	if (!Stock) { return; }

	for (FSkillBlueprint& Blueprint : Civ->SkillBlueprints)
	{
		if (Blueprint.bUnlocked) { continue; }

		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Blueprint.Skill);
		if (!Def) { continue; }   // 表里已经没有了：跳过，不堵后面的

		const float Cost = World.SkillResearchParams.UnlockCost[(int32)Def->Grade];
		if (*Stock < Cost) { break; }

		*Stock -= Cost;
		Blueprint.bUnlocked = true;
		OutUnlocked.Add(Blueprint.Skill);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s unlocked skill %s (grade %s, %.0f points)"),
			*Civ->Name, *Def->Name, GetSkillGradeName(Def->Grade), Cost);
	}
}

bool AddBlueprint(FCivilization& Civ, FName Skill)
{
	if (Skill.IsNone() || HasBlueprint(Civ, Skill)) { return false; }
	FSkillBlueprint& Blueprint = Civ.SkillBlueprints.AddDefaulted_GetRef();
	Blueprint.Skill = Skill;
	return true;
}

bool MoveToFront(FCivilization& Civ, FName Skill)
{
	const int32 From = Civ.SkillBlueprints.IndexOfByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
	if (From == INDEX_NONE || Civ.SkillBlueprints[From].bUnlocked) { return false; }

	const int32 To = Civ.SkillBlueprints.IndexOfByPredicate(
		[](const FSkillBlueprint& B) { return !B.bUnlocked; });

	const FSkillBlueprint Moving = Civ.SkillBlueprints[From];
	Civ.SkillBlueprints.RemoveAt(From);
	Civ.SkillBlueprints.Insert(Moving, To);   // To ≤ From，删掉 From 不影响 To
	return true;
}

bool HasBlueprint(const FCivilization& Civ, FName Skill)
{
	return Civ.SkillBlueprints.ContainsByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
}

bool Knows(const FCivilization& Civ, FName Skill)
{
	return Civ.SkillBlueprints.ContainsByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill && B.bUnlocked; });
}

int32 GetGradeIndex(FName Skill)
{
	const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
	return Def ? (int32)Def->Grade : INDEX_NONE;
}

bool IsUniqueGrade(const FXWWorld& World, FName Skill)
{
	const int32 Grade = GetGradeIndex(Skill);
	return Grade != INDEX_NONE && Grade >= (int32)GlobalUniqueFrom(World.SkillResearchParams);
}

float GetCopyCost(const FXWWorld& World, FName Skill)
{
	return World.SkillResearchParams.CopyGoldPerGrade * (FMath::Max(0, GetGradeIndex(Skill)) + 1);
}

bool CanCopy(const FXWWorld& World, FCivilizationHandle CivHandle, FName Skill)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	return Civ && GetGradeIndex(Skill) != INDEX_NONE && !IsUniqueGrade(World, Skill) && Knows(*Civ, Skill)
		&& !Civ->SkillBlueprints.ContainsByPredicate([Skill](const FSkillBlueprint& B) { return B.Skill == Skill && B.bFromCopy; });   // 抄本得来的不能再抄
}

void GetCopyable(const FXWWorld& World, FCivilizationHandle CivHandle, TArray<FName>& Out)
{
	Out.Reset();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	for (const FSkillBlueprint& B : Civ->SkillBlueprints) { if (CanCopy(World, CivHandle, B.Skill)) { Out.Add(B.Skill); } }
}

FItemHandle MakeCopy(FXWWorld& World, FCityHandle City, FName Skill)
{
	const int32 Grade = GetGradeIndex(Skill);
	if (Grade == INDEX_NONE || !World.GetCities().Find(City)) { return FItemHandle(); }
	FItemInstance It;
	It.DefId = CopyResultId;
	It.Subject = Skill;
	It.Tier = (uint8)Grade;
	return XWItems::PlaceInstance(World, MoveTemp(It), FItemLocation::InCity(City));
}

bool IsCopy(const FXWWorld& World, FItemHandle Item, FName* OutSkill)
{
	const FItemInstance* It = World.Items.Find(Item);
	if (!It || It->DefId != CopyResultId) { return false; }
	if (OutSkill) { *OutSkill = It->Subject; }
	return true;
}

void GetStoredCopies(const FXWWorld& World, FCivilizationHandle Civ, TArray<FItemHandle>& Out)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle City : Cities)
	{
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, City, Stock);
		Stock.Sort();
		for (FItemHandle H : Stock) { if (IsCopy(World, H)) { Out.Add(H); } }
	}
}

void TickCopies(FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle CivHandle : Civs)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { continue; }
		TArray<FItemHandle> Copies;
		GetStoredCopies(World, CivHandle, Copies);
		for (FPersonHandle H : Civ->People) { GetHeldCopies(World, H, Copies); }
		for (FItemHandle Item : Copies) { UseCopy(World, CivHandle, Item); }
	}
}

bool UseCopy(FXWWorld& World, FCivilizationHandle CivHandle, FItemHandle Item)
{
	FName Skill;
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !IsCopy(World, Item, &Skill) || HasBlueprint(*Civ, Skill)) { return false; }   // 本国已有：留着卖
	AddBlueprint(*Civ, Skill);
	Civ->SkillBlueprints.Last().bFromCopy = true;
	XWItems::Destroy(World, Item);   // 抄本不凝固理性，销毁不动池子
	UE_LOG(LogTemp, Log, TEXT("[XW] %s used a blueprint copy of %s"), *Civ->Name, *Skill.ToString());
	return true;
}

bool TransferOriginal(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To, FName Skill)
{
	FCivilization* G = World.GetEntities().FindCivilization(From);
	FCivilization* R = World.GetEntities().FindCivilization(To);
	if (!G || !R || G == R || !HasBlueprint(*G, Skill) || HasBlueprint(*R, Skill)) { return false; }
	G->SkillBlueprints.RemoveAll([Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
	AddBlueprint(*R, Skill);
	return true;
}

} // namespace XWSkillResearch
