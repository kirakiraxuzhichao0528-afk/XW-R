// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/EntityRegistry.h"
#include "Core/XWText.h"

const TCHAR* GetSequenceRankName(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Mortal:            return XWText::Ptr(TEXT("Enum.ESequenceRank.Mortal"));
	case ESequenceRank::LowExtraordinary:  return XWText::Ptr(TEXT("Enum.ESequenceRank.LowExtraordinary"));
	case ESequenceRank::MidExtraordinary:  return XWText::Ptr(TEXT("Enum.ESequenceRank.MidExtraordinary"));
	case ESequenceRank::HighExtraordinary: return XWText::Ptr(TEXT("Enum.ESequenceRank.HighExtraordinary"));
	case ESequenceRank::Saint:             return XWText::Ptr(TEXT("Enum.ESequenceRank.Saint"));
	case ESequenceRank::Angel:             return XWText::Ptr(TEXT("Enum.ESequenceRank.Angel"));
	case ESequenceRank::QuasiGod:          return XWText::Ptr(TEXT("Enum.ESequenceRank.QuasiGod"));   // 途径模板.md §1.1；旧名「天使之王」2026-09-27 改完（旧 H-107）
	case ESequenceRank::God:               return XWText::Ptr(TEXT("Enum.ESequenceRank.God"));
	default:                               return XWText::Ptr(TEXT("Enum.ESequenceRank.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetSequenceRankName */
const TCHAR* GetSequenceRankId(ESequenceRank Value)
{
	switch (Value)
	{
	case ESequenceRank::Mortal: return TEXT("Mortal");
	case ESequenceRank::LowExtraordinary: return TEXT("LowExtraordinary");
	case ESequenceRank::MidExtraordinary: return TEXT("MidExtraordinary");
	case ESequenceRank::HighExtraordinary: return TEXT("HighExtraordinary");
	case ESequenceRank::Saint: return TEXT("Saint");
	case ESequenceRank::Angel: return TEXT("Angel");
	case ESequenceRank::QuasiGod: return TEXT("QuasiGod");
	case ESequenceRank::God: return TEXT("God");
	default: return TEXT("?");
	}
}

const TCHAR* GetPersonalityAxisName(EPersonalityAxis Axis)
{
	// ⚠️ 占位：当前用 MBTI 八维（四条有符号轴）。真实维度待设计。
	switch (Axis)
	{
	case EPersonalityAxis::ExtraversionIntroversion: return XWText::Ptr(TEXT("Enum.EPersonalityAxis.ExtraversionIntroversion"));
	case EPersonalityAxis::SensingIntuition:         return XWText::Ptr(TEXT("Enum.EPersonalityAxis.SensingIntuition"));
	case EPersonalityAxis::ThinkingFeeling:          return XWText::Ptr(TEXT("Enum.EPersonalityAxis.ThinkingFeeling"));
	case EPersonalityAxis::JudgingPerceiving:        return XWText::Ptr(TEXT("Enum.EPersonalityAxis.JudgingPerceiving"));
	default:                                         return XWText::Ptr(TEXT("Enum.EPersonalityAxis.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetPersonalityAxisName */
const TCHAR* GetPersonalityAxisId(EPersonalityAxis Value)
{
	switch (Value)
	{
	case EPersonalityAxis::ExtraversionIntroversion: return TEXT("ExtraversionIntroversion");
	case EPersonalityAxis::SensingIntuition: return TEXT("SensingIntuition");
	case EPersonalityAxis::ThinkingFeeling: return TEXT("ThinkingFeeling");
	case EPersonalityAxis::JudgingPerceiving: return TEXT("JudgingPerceiving");
	default: return TEXT("?");
	}
}

// ---------------------------------------------------------------------------

void FEntityRegistry::Reset()
{
	Civilizations.Reset();
	People.Reset();
}

// --- 文明 -------------------------------------------------------------------

namespace
{
	TArray<FEntityRegistry::FCivilizationInit>& CivilizationInits() { static TArray<FEntityRegistry::FCivilizationInit> List; return List; }
}

void FEntityRegistry::AddCivilizationInit(FCivilizationInit Init)
{
	if (Init) { CivilizationInits().Add(Init); }
}

FCivilizationHandle FEntityRegistry::AddCivilization(FCivilization&& Civilization)
{
	// 所有文明都从这一个口子生成；星位图在这里点亮根「原始崇拜」（登记在 `ProgressContent.cpp`，解耦 J4）
	for (FCivilizationInit Init : CivilizationInits()) { Init(Civilization); }
	return Civilizations.Add(MoveTemp(Civilization));
}

bool FEntityRegistry::RemoveCivilization(FCivilizationHandle Handle)
{
	FCivilization* Civilization = Civilizations.Find(Handle);
	if (!Civilization)
	{
		return false;
	}

	// --- ⚠️⚠️⚠️ 走到这儿时名单**应该已经空了**（M8.6-5 加的护栏）---
	//
	//   ⭐ 两个合法的调用方都会先把人处理掉：
	//      ⚠️ `DisbandCivilization`（人死完了）先 `KillPerson` 掉所有人；
	//      ⭐ 「丢光城 → 变回个人信徒」先 `ReassignPerson` 到无归属。
	//
	//   ⚠️⚠️ 而这个函数原本是直接 `People.Remove(...)` —— ⭐ **连理性都不还**。
	//      ⭐⭐ 它一直是安全的，但那是**靠调用方自觉**，不是靠接口本身；
	//      ⚠️ M8.6-5 加了第二个调用方，⭐ 于是这条风险从"记着"变成"真的存在"。
	//
	//   ⭐ **契约不变**（「文明灭亡时它的人一起没了」）—— ⚠️ 但**出声**：
	//      ⭐⭐ 名单非空说明调用方漏了一步，⚠️ 而那一步漏掉的是**理性的归还**。
	//   ⏳ 我一度改成「摘下来不删掉」（更安全）—— ⚠️ 那是**改契约**，
	//      ⭐ 不该在一个修阻塞的步骤里顺手做。🔗 要改得单独核对。
	//   ⭐ 真正的网仍然是**每回合的理性守恒审计** —— 真漏了它会当场变红。
	if (Civilization->People.Num() > 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] Removing civilization %s while its roster still has %d people: they are removed too, and their reason is NOT returned to Yog. Callers should KillPerson or ReassignPerson first."),
			*Civilization->Name, Civilization->People.Num());
	}

	// 文明灭亡时，它的人一起没了。
	// 先拷一份名单再删 —— RemovePerson 会改动原名单。
	TArray<FPersonHandle> Doomed = Civilization->People;
	for (FPersonHandle PersonHandle : Doomed)
	{
		People.Remove(PersonHandle);
	}

	return Civilizations.Remove(Handle);
}

FCivilization* FEntityRegistry::FindCivilization(FCivilizationHandle Handle)
{
	return Civilizations.Find(Handle);
}

const FCivilization* FEntityRegistry::FindCivilization(FCivilizationHandle Handle) const
{
	return Civilizations.Find(Handle);
}

// --- 人 ---------------------------------------------------------------------

FPersonHandle FEntityRegistry::AddPerson(FCivilizationHandle CivilizationHandle, FPerson&& Person)
{
	FCivilization* Civilization = Civilizations.Find(CivilizationHandle);
	if (!Civilization)
	{
		return FPersonHandle();
	}

	// 名额约束：造人时也要查，不能只在晋升时查。
	// 否则可以直接"生"出一个准神来绕过限制。
	if (IsSequenceQuotaLimited(Person.Rank)
		&& !CanPromoteTo(CivilizationHandle, Person.Rank))
	{
		return FPersonHandle();
	}

	Person.Civilization = CivilizationHandle;

	const FPersonHandle Handle = People.Add(MoveTemp(Person));
	Civilization->People.Add(Handle);
	return Handle;
}


FPersonHandle FEntityRegistry::AddUnaffiliatedPerson(FPerson&& Person)
{
	// ⚠️ 显式清空 —— ⭐ 调用方可能从一个模板拷贝过来，
	//    带着别人的文明句柄进来会让 RemovePerson 去动一份不相干的名单。
	Person.Civilization = FCivilizationHandle();

	// ⚠️ 名额不查：名额是**按文明**算的，无归属的人不占谁的名额。
	return People.Add(MoveTemp(Person));
}


bool FEntityRegistry::ReassignPerson(FPersonHandle Handle,
	FCivilizationHandle NewCivilization)
{
	FPerson* Person = People.Find(Handle);
	if (!Person) { return false; }

	if (Person->Civilization == NewCivilization) { return true; }

	// ⚠️ 先从旧名单摘掉 —— ⭐ 顺序反了会在旧文明里留一个死句柄
	if (FCivilization* Old = Civilizations.Find(Person->Civilization))
	{
		Old->People.Remove(Handle);
	}

	if (NewCivilization.IsSet())
	{
		FCivilization* New = Civilizations.Find(NewCivilization);
		if (!New)
		{
			// ⚠️ 目标文明不存在 —— ⭐ 那就让他变成无归属，别悄悄挂到一个死句柄上
			Person->Civilization = FCivilizationHandle();
			return false;
		}

		New->People.Add(Handle);
		Person->Civilization = NewCivilization;
	}
	else
	{
		// ⭐ 变成无归属的人
		Person->Civilization = FCivilizationHandle();
	}

	return true;
}

bool FEntityRegistry::RemovePerson(FPersonHandle Handle)
{
	const FPerson* Person = People.Find(Handle);
	if (!Person)
	{
		return false;
	}

	// 先从文明的名单里摘掉，再销毁 —— 双向引用的一致性由这里保证
	if (FCivilization* Civilization = Civilizations.Find(Person->Civilization))
	{
		Civilization->People.Remove(Handle);
	}

	return People.Remove(Handle);
}

FPerson* FEntityRegistry::FindPerson(FPersonHandle Handle)
{
	return People.Find(Handle);
}

const FPerson* FEntityRegistry::FindPerson(FPersonHandle Handle) const
{
	return People.Find(Handle);
}

// --- 序列与名额 -------------------------------------------------------------

int32 FEntityRegistry::CountRankInCivilization(
	FCivilizationHandle CivilizationHandle, ESequenceRank Rank) const
{
	const FCivilization* Civilization = Civilizations.Find(CivilizationHandle);
	if (!Civilization)
	{
		return 0;
	}

	int32 Count = 0;
	for (FPersonHandle PersonHandle : Civilization->People)
	{
		if (const FPerson* Person = People.Find(PersonHandle))
		{
			if (Person->Rank == Rank)
			{
				++Count;
			}
		}
	}
	return Count;
}

bool FEntityRegistry::CanPromoteTo(
	FCivilizationHandle CivilizationHandle, ESequenceRank Rank) const
{
	if (!Civilizations.IsValid(CivilizationHandle))
	{
		return false;
	}

	const int32 Quota = GetSequenceQuota(Rank);
	if (Quota <= 0)
	{
		return true;   // 该序列不限名额
	}

	return CountRankInCivilization(CivilizationHandle, Rank) < Quota;
}

bool FEntityRegistry::PromotePerson(FPersonHandle Handle, ESequenceRank NewRank)
{
	FPerson* Person = People.Find(Handle);
	if (!Person || NewRank == ESequenceRank::Num)
	{
		return false;
	}

	if (Person->Rank == NewRank)
	{
		return true;   // 已经是这个序列了
	}

	if (!CanPromoteTo(Person->Civilization, NewRank))
	{
		return false;   // ★ 名额已满，拒绝。不会悄悄超额。
	}

	Person->Rank = NewRank;
	if (FCivilization* Civ = Civilizations.Find(Person->Civilization); Civ && NewRank > Civ->PeakRank && NewRank < ESequenceRank::God)
	{
		Civ->PeakRank = NewRank;   // 信条层 2~7 的解锁（ER-6-11g d）
	}
	return true;
}
