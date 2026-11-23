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
#include "Core/XWLog.h"

namespace XWSkillResearch
{

const FName ResearchPointId(TEXT("SkillResearch"));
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

	/** 星解锁的术式研究品级要认得 */
	bool SkillGradeExistsForProgress(FName Id) { ESkillGrade Grade = ESkillGrade::D; return XWData::FindEnumByName(Id.ToString(), &GetSkillGradeId, Grade); }
	FXWUnlockTargetRegistrar GSkillGradeUnlockTarget(EUnlockType::SkillGrade, &SkillGradeExistsForProgress);

	// --- 图纸抄本这一类道具（序号 5）：一种，抄的是哪条记在实例的 Subject ---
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

void GetCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, ESkillGrade Grade, TArray<FName>& Out)
{
	Out.Reset();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	if (!XWProgress::IsUnlocked(EUnlockType::SkillGrade, FName(GetSkillGradeId(Grade)), Civ->Progress, World.GetTrees())) { return; }   // 星解锁的品级

	const bool bUnique = static_cast<int32>(Grade) >= static_cast<int32>(GlobalUniqueFrom(World.SkillResearchParams));
	TArray<FCivilizationHandle> AllCivs;
	World.GetEntities().GetAllCivilizations(AllCivs);

	TSet<FName> WonderSkills;   // 建图时留给神迹的只能探神迹拿到
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks) { WonderSkills.Append(Inst.RewardSkills); }

	for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
	{
		if (Def.Grade != Grade || !Def.IsConverted()) { continue; }
		if (HasBlueprint(*Civ, Def.Id) || WonderSkills.Contains(Def.Id)) { continue; }
		if (bUnique && AllCivs.ContainsByPredicate([&World, &Def](FCivilizationHandle H)
			{
				const FCivilization* Other = World.GetEntities().FindCivilization(H);
				return Other && HasBlueprint(*Other, Def.Id);
			})) { continue; }
		Out.Add(Def.Id);
	}
}

ESkillGrade GetResearchGrade(const FXWWorld& World, FCivilizationHandle Civ)
{
	TArray<FName> Candidates;
	for (int32 G = static_cast<int32>(ESkillGrade::Num) - 1; G >= 0; --G)
	{
		GetCandidates(World, Civ, static_cast<ESkillGrade>(G), Candidates);
		if (Candidates.Num() > 0) { return static_cast<ESkillGrade>(G); }
	}
	return ESkillGrade::Num;
}

void TickCivilization(FXWWorld& World, FCivilizationHandle CivHandle, TArray<FName>& OutGained)
{
	OutGained.Reset();

	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }

	// --- 各城藏书室这条线的点数入库 ---
	TArray<FCityHandle> OwnedCities;
	World.GetCities().GetCitiesOf(CivHandle, OwnedCities);
	for (FCityHandle City : OwnedCities)
	{
		// 效果「术式研究点数」（走效果骨架）
		if (const float Gain = XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("SkillResearchPoints"), 0.0f); Gain > 0.0f)
		{
			Civ->Points.FindOrAdd(ResearchPointId) += Gain;
		}
	}

	// --- 够本级的价钱就随机得一条 ---
	float* Stock = Civ->Points.Find(ResearchPointId);
	if (!Stock) { return; }

	TArray<FName> Candidates;
	while (true)
	{
		const ESkillGrade Grade = GetResearchGrade(World, CivHandle);
		if (Grade == ESkillGrade::Num) { break; }
		const float Cost = World.SkillResearchParams.UnlockCost[static_cast<int32>(Grade)];
		if (*Stock < Cost) { break; }
		GetCandidates(World, CivHandle, Grade, Candidates);
		const FName Skill = Candidates[World.GetRandom(EXWRandom::Research).RandRange(0, Candidates.Num() - 1)];
		*Stock -= Cost;
		AddBlueprint(*Civ, Skill);
		OutGained.Add(Skill);
		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
		UE_LOG(LogXWCore, Log, TEXT("[XW.SkillResearch] %s researched skill %s (grade %s, %.0f points, %d candidates)"),
			*Civ->Name, Def ? *Def->Name : *Skill.ToString(), GetSkillGradeName(Grade), Cost, Candidates.Num());
	}
}

bool AddBlueprint(FCivilization& Civ, FName Skill)
{
	if (Skill.IsNone() || HasBlueprint(Civ, Skill)) { return false; }
	FSkillBlueprint& Blueprint = Civ.SkillBlueprints.AddDefaulted_GetRef();
	Blueprint.Skill = Skill;
	return true;
}

bool HasBlueprint(const FCivilization& Civ, FName Skill)
{
	return Civ.SkillBlueprints.ContainsByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
}

bool Knows(const FCivilization& Civ, FName Skill)
{
	return HasBlueprint(Civ, Skill);   // 拿到就会
}

int32 GetGradeIndex(FName Skill)
{
	const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
	return Def ? static_cast<int32>(Def->Grade) : INDEX_NONE;
}

bool IsUniqueGrade(const FXWWorld& World, FName Skill)
{
	const int32 Grade = GetGradeIndex(Skill);
	return Grade != INDEX_NONE && Grade >= static_cast<int32>(GlobalUniqueFrom(World.SkillResearchParams));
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
	It.Tier = static_cast<uint8>(Grade);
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
	AddBlueprint(*Civ, Skill);   // 直接会
	Civ->SkillBlueprints.Last().bFromCopy = true;
	XWItems::Destroy(World, Item);   // 抄本不凝固理性，销毁不动池子
	UE_LOG(LogXWCore, Log, TEXT("[XW.SkillResearch] %s used a blueprint copy of %s"), *Civ->Name, *Skill.ToString());
	return true;
}

} // namespace XWSkillResearch
