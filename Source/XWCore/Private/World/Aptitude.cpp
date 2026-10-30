// Copyright Epic Games, Inc. All Rights Reserved.

// 装备适性（第一版落地 L9c 装备适性与术式搭配 G1、G2；规则见 Aptitude.h）

#include "World/Aptitude.h"
#include "Core/XWDiag.h"

#include "Core/XWParams.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/Equipping.h"
#include "World/ItemTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/Sequence.h"
#include "World/SignatureSkills.h"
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
		W.SetNum((int32)EGearClass::Num);
		TArray<int32> Count;
		Count.SetNumZeroed((int32)EGearClass::Num);
		for (TArray<float>& V : W) { V.SetNumZeroed((int32)EAttribute::Num); }
		for (const FEquipmentDef& D : XWEquipment::GetAll())
		{
			const int32 C = (int32)D.GearClass;
			if (C < 0 || C >= (int32)EGearClass::Num || D.Tags.Num() == 0) { continue; }
			const float Lead = D.Tags.Num() == 1 ? 1.0f : AptP().TagLead;
			W[C][(int32)D.Tags[0]] += Lead;
			if (D.Tags.Num() > 1) { W[C][(int32)D.Tags[1]] += 1.0f - Lead; }
			++Count[C];
		}
		for (int32 C = 0; C < (int32)EGearClass::Num; ++C) { if (Count[C] > 1) { for (float& V : W[C]) { V /= Count[C]; } } }
		return W;
	}

	/** 术式类别对上哪两类（追击 → 刀剑、弓弩；主动 → 法器、长兵；被动 → 盾、重甲；领域 → 法器、中甲） */
	void ClassesOfKind(ESkillKind Kind, EGearClass& A, EGearClass& B)
	{
		switch (Kind)
		{
		case ESkillKind::Pursuit: A = EGearClass::Blade; B = EGearClass::Bow; break;
		case ESkillKind::Active:  A = EGearClass::Focus; B = EGearClass::Polearm; break;
		case ESkillKind::Passive: A = EGearClass::Shield; B = EGearClass::Heavy; break;
		default:                  A = EGearClass::Focus; B = EGearClass::Medium; break;   // 领域
		}
	}

	/** 底分（四维成长）+ 构筑术式；不含神赐 */
	float BaseScore(const FXWWorld& World, const FPerson& P, EGearClass Class)
	{
		float Sum = 0.0f, Mean = 0.0f;
		const TArray<float>& W = ClassWeights()[(int32)Class];
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			const float G = P.Attributes.GetGrowth((EAttribute)A);
			Sum += W[A] * G;
			Mean += G;
		}
		Mean /= (float)EAttribute::Num;
		float Score = Mean > 0.0f ? Sum / Mean : 1.0f;
		for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)   // 装着的构筑术式（神赐的另算）
		{
			const FName Id = P.SkillSlots[S];
			if (Id.IsNone() || !XWSignatureSkills::GetGodSkillPathway(Id).IsNone()) { continue; }
			const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(Id);
			if (!Def) { continue; }
			EGearClass A, B;
			ClassesOfKind(Def->Kind, A, B);
			if (Class == A || Class == B) { Score += AptP().SkillBonus; }
		}
		return Score;
	}

	EAptitudeGrade GradeOf(float Score)
	{
		const FAptitudeParams& P = AptP();
		return Score >= P.GradeS ? EAptitudeGrade::S : Score >= P.GradeA ? EAptitudeGrade::A : Score >= P.GradeB ? EAptitudeGrade::B : EAptitudeGrade::C;
	}

	const FFrozenAptitude* FindFrozen(const FXWWorld& World, FPersonHandle Person)
	{
		return World.Aptitudes.Frozen.FindByPredicate([Person](const FFrozenAptitude& F) { return F.Person == Person; });
	}

	/** 神赐那一类：神赐术式的类别对上两类，挑途径主属性权重大的那类（一样大取前一类） */
	EGearClass GodClass(const FXWWorld& World, FPersonHandle H, const FPerson& P, bool& bFound)
	{
		bFound = false;
		for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
		{
			const FName Id = P.SkillSlots[S];
			if (Id.IsNone() || XWSignatureSkills::GetGodSkillPathway(Id).IsNone()) { continue; }
			const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(Id);
			if (!Def) { continue; }
			EGearClass A, B;
			ClassesOfKind(Def->Kind, A, B);
			TArray<EAttribute> Primary;
			XWSequence::GetPathwayPrimaryAttributes(World.GetPathwayOf(H), Primary);
			float WA = 0.0f, WB = 0.0f;
			for (EAttribute X : Primary) { WA += ClassWeights()[(int32)A][(int32)X]; WB += ClassWeights()[(int32)B][(int32)X]; }
			bFound = true;
			return WB > WA ? B : A;
		}
		return EGearClass::Blade;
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
	return P && Class < EGearClass::Num ? BaseScore(World, *P, Class) : 0.0f;
}

EAptitudeGrade GetGrade(const FXWWorld& World, FPersonHandle Person, EGearClass Class)
{
	if (Class >= EGearClass::Num) { return EAptitudeGrade::A; }
	if (const FFrozenAptitude* F = FindFrozen(World, Person)) { return (EAptitudeGrade)F->Grades[(int32)Class]; }
	return GradeOf(GetScore(World, Person, Class));
}

bool IsFrozen(const FXWWorld& World, FPersonHandle Person) { return FindFrozen(World, Person) != nullptr; }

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
	const FName Pathway = World.GetPathwayOf(Person);
	if (!Pathway.IsNone())   // 装备主属性对不上途径主属性的再打折（凡人没有途径，不打）
	{
		TArray<EAttribute> Primary;
		XWSequence::GetPathwayPrimaryAttributes(Pathway, Primary);
		if (Primary.Num() > 0 && !Primary.Contains(XWEquipment::GetMainAttribute(*Def))) { M *= P.PathwayMismatch; }
	}
	return M;
}

EGearClass GetBestClass(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot)
{
	EGearClass Best = EGearClass::Num;
	int32 BestGrade = 99;
	float BestScore = -1.0f;
	for (int32 C = 0; C < (int32)EGearClass::Num; ++C)
	{
		if (IsArmorClass((EGearClass)C) != (Slot == EEquipSlot::Armor)) { continue; }
		const int32 G = (int32)GetGrade(World, Person, (EGearClass)C);
		const float S = GetScore(World, Person, (EGearClass)C);
		if (G < BestGrade || (G == BestGrade && S > BestScore)) { Best = (EGearClass)C; BestGrade = G; BestScore = S; }
	}
	return Best;
}

namespace
{
	/** 他穿着的武器的类别，适性 ≥ A 才算（不合身的没有搭配加成）；没穿返回 Num */
	EGearClass FitWeapon(const FXWWorld& World, FPersonHandle Person)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FItemInstance* It = P ? World.Items.Find(P->EquipSlots[(int32)EEquipSlot::Weapon]) : nullptr;
		const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
		if (!Def || XWAptitude::GetGrade(World, Person, Def->GearClass) > EAptitudeGrade::A) { return EGearClass::Num; }
		return Def->GearClass;
	}
}

float GetSynergyDealt(const FXWWorld& World, FPersonHandle Person, bool bPursuit, bool bActive)
{
	if (!bPursuit && !bActive) { return 1.0f; }
	const EGearClass W = FitWeapon(World, Person);
	if (bPursuit && W == EGearClass::Bow) { return 1.0f + AptP().SynergyBowPursuit; }
	if (bActive && W == EGearClass::Focus) { return 1.0f + AptP().SynergyFocusActive; }
	return 1.0f;
}

float GetSynergyChance(const FXWWorld& World, FPersonHandle Person, ESkillKind Kind)
{
	const EGearClass W = FitWeapon(World, Person);
	if (Kind == ESkillKind::Pursuit && W == EGearClass::Blade) { return AptP().SynergyBladeChance; }
	if (Kind == ESkillKind::Active && W == EGearClass::Polearm) { return AptP().SynergyPolearmChance; }
	return 0.0f;
}

float GetSynergyTaken(const FXWWorld& World, FPersonHandle Person)
{
	if (FitWeapon(World, Person) != EGearClass::Shield) { return 1.0f; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	for (int32 S = 0; P && S < FPerson::SkillSlotCount; ++S)   // 装着被动术式（构筑的、神赐的都算）
	{
		const FNeutralSkillDef* Def = P->SkillSlots[S].IsNone() ? nullptr : XWNeutralSkills::FindAny(P->SkillSlots[S]);
		if (Def && Def->Kind == ESkillKind::Passive) { return FMath::Max(0.0f, 1.0f - AptP().SynergyShieldTaken); }
	}
	return 1.0f;
}

void TickTurn(FXWWorld& World)
{
	TArray<FPersonHandle> Recompute;
	World.GetEntities().ForEachPerson([&World, &Recompute](FPersonHandle H, const FPerson& P)
	{
		if (P.IsMonster()) { return; }
		if ((int32)P.Rank >= (int32)ESequenceRank::Bishop && !FindFrozen(World, H))   // 神赐定型（用户定 2 甲）
		{
			bool bGod = false;
			const EGearClass God = GodClass(World, H, P, bGod);
			if (bGod)
			{
				FFrozenAptitude F;
				F.Person = H;
				for (int32 C = 0; C < (int32)EGearClass::Num; ++C)
				{
					const float S = BaseScore(World, P, (EGearClass)C) + ((EGearClass)C == God ? AptP().GodBonus : 0.0f);
					F.Grades[C] = (uint8)GradeOf(S);
				}
				World.Aptitudes.Frozen.Add(F);
			}
		}
		for (FItemHandle Worn : P.EquipSlots) { if (Worn.IsSet()) { Recompute.Add(H); break; } }
	});
	for (FPersonHandle H : Recompute) { XWEquip::RecomputeBonus(World, H); }   // 适性随术式、定型变，装备加值跟着重算
	World.Aptitudes.Frozen.RemoveAll([&World](const FFrozenAptitude& F) { return !World.GetEntities().FindPerson(F.Person); });
}

} // namespace XWAptitude
