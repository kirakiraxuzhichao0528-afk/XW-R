// Copyright Epic Games, Inc. All Rights Reserved.

// 武器擅长与配装（规则见 Aptitude.h）

#include "World/Aptitude.h"
#include "Core/XWDiag.h"

#include "Core/XWParams.h"
#include "Entity/EntityRegistry.h"
#include "World/Equipping.h"
#include "World/ItemTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/Sequence.h"
#include "World/XWWorld.h"

namespace
{
	const FAptitudeParams& AptP() { return XWParams::Get<FAptitudeParams>(); }

	/** 每一类的属性权重：照装备表那一类各件的标签取平均（读一次） */
	const TArray<TArray<float>>& ClassWeights()
	{
		static TArray<TArray<float>> W;
		static bool bBuilt = false;
		if (bBuilt) { return W; }
		bBuilt = true;
		W.SetNum(static_cast<int32>(EGearClass::Num));
		TArray<int32> Count;
		Count.SetNumZeroed(static_cast<int32>(EGearClass::Num));
		for (TArray<float>& V : W) { V.SetNumZeroed(static_cast<int32>(EAttribute::Num)); }
		for (const FEquipmentDef& D : XWEquipment::GetAll())
		{
			const int32 C = static_cast<int32>(D.GearClass);
			if (C < 0 || C >= static_cast<int32>(EGearClass::Num) || D.Tags.Num() == 0) { continue; }
			const float Lead = D.Tags.Num() == 1 ? 1.0f : AptP().TagLead;
			W[C][static_cast<int32>(D.Tags[0])] += Lead;
			if (D.Tags.Num() > 1) { W[C][static_cast<int32>(D.Tags[1])] += 1.0f - Lead; }
			++Count[C];
		}
		for (int32 C = 0; C < static_cast<int32>(EGearClass::Num); ++C) { if (Count[C] > 1) { for (float& V : W[C]) { V /= Count[C]; } } }
		return W;
	}

	/** 分：只看四维成长 */
	float BaseScore(const FPerson& P, EGearClass Class)
	{
		float Sum = 0.0f, Mean = 0.0f;
		const TArray<float>& W = ClassWeights()[static_cast<int32>(Class)];
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			const float G = P.Attributes.GetGrowth(static_cast<EAttribute>(A));
			Sum += W[A] * G;
			Mean += G;
		}
		Mean /= static_cast<float>(EAttribute::Num);
		return Mean > 0.0f ? Sum / Mean : 1.0f;
	}

	EAptitudeGrade GradeOf(float Score)
	{
		const FAptitudeParams& P = AptP();
		return Score >= P.GradeS ? EAptitudeGrade::S : Score >= P.GradeA ? EAptitudeGrade::A : Score >= P.GradeB ? EAptitudeGrade::B : EAptitudeGrade::C;
	}
}

const TCHAR* GetAptitudeGradeId(EAptitudeGrade Grade)
{
	switch (Grade)
	{
	case EAptitudeGrade::S: return TEXT("S");
	case EAptitudeGrade::A: return TEXT("A");
	case EAptitudeGrade::B: return TEXT("B");
	case EAptitudeGrade::C: return TEXT("C");
	default:                return TEXT("?");
	}
}

namespace XWAptitude
{

const FAptitudeParams& GetParams() { return AptP(); }

float GetScore(const FXWWorld& World, FPersonHandle Person, EGearClass Class)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && Class < EGearClass::Num ? BaseScore(*P, Class) : 0.0f;
}

EAptitudeGrade GetGrade(const FXWWorld& World, FPersonHandle Person, EGearClass Class)
{
	if (Class >= EGearClass::Num) { return EAptitudeGrade::A; }   // 防具不分
	return GradeOf(GetScore(World, Person, Class));
}

float GetGearMultiplier(const FXWWorld& World, FPersonHandle Person, const FItemInstance& Item)
{
	XW_DIAG_SCOPE("GetGearMultiplier");   // 性能取样
	const FEquipmentDef* Def = XWEquipment::Find(Item.DefId);
	if (!Def) { return 1.0f; }
	const FAptitudeParams& P = AptP();
	float M = 1.0f;
	switch (GetGrade(World, Person, Def->GearClass))
	{
	case EAptitudeGrade::S: M = P.MultS; break;
	case EAptitudeGrade::A: M = P.MultA; break;
	case EAptitudeGrade::B: M = P.MultB; break;
	default:                M = P.MultC; break;
	}
	const FName Pathway = XWSequence::GetPathwayOf(World, Person);
	if (!Pathway.IsNone())   // 装备主属性对不上途径主属性的再打折（凡人没有途径，不打）
	{
		TArray<EAttribute> Primary;
		XWSequence::GetPathwayPrimaryAttributes(Pathway, Primary);
		if (Primary.Num() > 0 && !Primary.Contains(XWEquipment::GetMainAttribute(*Def))) { M *= P.PathwayMismatch; }
	}
	return M;
}

EGearClass GetBestWeaponClass(const FXWWorld& World, FPersonHandle Person)
{
	EGearClass Best = EGearClass::Num;
	int32 BestGrade = 99;
	float BestScore = -1.0f;
	for (int32 C = 0; C < static_cast<int32>(EGearClass::Num); ++C)
	{
		const int32 G = static_cast<int32>(GetGrade(World, Person, static_cast<EGearClass>(C)));
		const float S = GetScore(World, Person, static_cast<EGearClass>(C));
		if (G < BestGrade || (G == BestGrade && S > BestScore)) { Best = static_cast<EGearClass>(C); BestGrade = G; BestScore = S; }
	}
	return Best;
}

FName GetWeaponSchool(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FItemInstance* It = P ? World.Items.Find(P->EquipSlots[static_cast<int32>(EEquipSlot::Weapon)]) : nullptr;
	const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
	return Def ? Def->School : NAME_None;
}

float GetSchoolMatch(const FXWWorld& World, FPersonHandle Person, FName SkillId)
{
	if (SkillId.IsNone()) { return 1.0f; }
	const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(SkillId);
	if (!Skill || Skill->School.IsNone()) { return 1.0f; }
	const FName School = GetWeaponSchool(World, Person);
	return !School.IsNone() && School == Skill->School ? 1.0f + AptP().SchoolMatch : 1.0f;
}

void TickTurn(FXWWorld& World)
{
	TArray<FPersonHandle> Recompute;
	World.GetEntities().ForEachPerson([&Recompute](FPersonHandle H, const FPerson& P)
	{
		if (P.IsMonster()) { return; }
		for (FItemHandle Worn : P.EquipSlots) { if (Worn.IsSet()) { Recompute.Add(H); break; } }
	});
	for (FPersonHandle H : Recompute) { XWEquip::RecomputeBonus(World, H); }   // 途径变了，主属性打折跟着变
}

} // namespace XWAptitude
