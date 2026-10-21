// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Governor.h"
#include "World/Network.h"
#include "Entity/LifeStage.h"

#include "World/Chronicle.h"
#include "World/WorldEvents.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/PolicyContent.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWGovernor
{

namespace
{
	/** 关系种类：人 → 城「城主」（职守模块，5a） */
	const TCHAR* GovernsKind = TEXT("Governs");
}

FPersonHandle GetGovernor(const FXWWorld& World, FCityHandle City)
{
	return XWNetwork::FindHolder(World, GovernsKind, FNetNode::Of(City)).AsPerson();
}

FPersonHandle GetGovernor(const FXWWorld& World, const FCity& City)
{
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All) { if (World.GetCities().Find(H) == &City) { return GetGovernor(World, H); } }
	return FPersonHandle();
}

void SetGovernor(FXWWorld& World, FCityHandle City, FPersonHandle Person, FName Reason)
{
	const FPersonHandle Current = GetGovernor(World, City);
	if (Current == Person) { return; }
	if (!Person.IsSet())
	{
		XWNetwork::SetLabel(World, FNetNode::Of(Current), GovernsKind, FNetNode::Of(City), false, Reason);
		return;
	}
	XWNetwork::SetLabel(World, FNetNode::Of(Person), GovernsKind, FNetNode::Of(City), true, Reason);   // 前任由职守的「一个对象一位」撤掉
}

const FGovernmentDef* GetGovernmentOf(FCivilizationHandle Civ, const FXWWorld& World)
{
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	return CivData ? XWPolicy::FindGovernment(CivData->Policies.Government) : nullptr;
}

bool IsGovernorPresent(FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FPerson* Lord = City && XWGovernor::GetGovernor(World, *City).IsSet() ? World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City)) : nullptr;
	if (!Lord) { return false; }
	return Lord->bProtagonist || City->Citizens.Contains(XWGovernor::GetGovernor(World, *City));   // 主角出城照样在任（C-1b）
}

float GetLordScale(FCityHandle CityHandle, EScalingAttribute ScaleBy, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !IsGovernorPresent(CityHandle, World))
	{
		return 0.0f;   // ⭐ 空缺 = 拿不到（用户 2026-09-26 定）；城主出城也拿不到（C-1b）
	}

	const FPerson* Lord = World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City));
	if (!Lord)
	{
		return 0.0f;
	}

	return XWCombatStats::GetAttributeScale(Lord->Attributes, ScaleBy, World.CombatParams);
}

namespace
{
	float SumMatching(const TArray<FPolicyEffect>& Effects, EPolicyEffectType Type,
		EYieldType Yield, FCityHandle ScaleCity, const FXWWorld& World)
	{
		float Total = 0.0f;
		for (const FPolicyEffect& Effect : Effects)
		{
			if (Effect.Type != Type) { continue; }
			if (Yield != EYieldType::Num && Effect.Yield != Yield) { continue; }
			Total += Effect.Value * GetLordScale(ScaleCity, Effect.ScaleBy, World);
		}
		return Total;
	}

	/** 插着的、真的生效的政令里，这一种槽的效果之和 */
	float SumSlotted(const FCivilizationPolicies& Policies, EPolicySlotType SlotType,
		EPolicyEffectType Type, EYieldType Yield, FCityHandle ScaleCity, const FXWWorld& World)
	{
		float Total = 0.0f;
		for (const FPolicySlot& Slot : Policies.Slots)
		{
			if (Slot.Type != SlotType || Slot.Card.IsNone()) { continue; }

			const FPolicyCardDef* Card = XWPolicy::FindCard(Slot.Card);
			if (!Card || Card->bAwaitingSystem) { continue; }   // 对应系统还没有：插着也不生效

			Total += SumMatching(Card->Effects, Type, Yield, ScaleCity, World);
		}
		return Total;
	}

	/** 扶持新城：新城建成后前 N 回合城主加成翻倍 */
	bool IsLordBonusDoubled(const FCity& City, const FXWWorld& World)
	{
		const float Turns = SumCivEffect(City.Civilization,
			EPolicyEffectType::NewCityLordBonusDouble, World);
		return Turns > 0.0f
			&& (float)(World.GetCurrentTurn() - City.FoundedTurn) < Turns;
	}
}

float SumCityEffect(FCityHandle CityHandle, EPolicyEffectType Type,
	const FXWWorld& World, EYieldType Yield)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	const FGovernmentDef* Gov = Civ ? XWPolicy::FindGovernment(Civ->Policies.Government) : nullptr;
	if (!Gov)
	{
		return 0.0f;   // 律令之前：没有政体，也就没有城主加成与政令
	}

	float Total = 0.0f;

	// ① 城主加成：首都城主拿首都那一份，其他城城主拿其他那一份。
	//    神权政体（E-3a）：只有城主是主角、而且他人在城里时才有（大巫）
	const FPerson* LordPerson = XWGovernor::GetGovernor(World, *City).IsSet() ? World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City)) : nullptr;
	if (!Gov->bTheocracy || (LordPerson && LordPerson->bProtagonist && City->Citizens.Contains(XWGovernor::GetGovernor(World, *City))))
	{
		const TArray<FPolicyEffect>& LordEffects =
			City->bIsCapital ? Gov->CapitalLordEffects : Gov->OtherLordEffects;
		const float Doubling = IsLordBonusDoubled(*City, World) ? 2.0f : 1.0f;
		Total += Doubling * SumMatching(LordEffects, Type, Yield, CityHandle, World);
	}

	// ② 王令：全国生效，按首都城主缩放
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	if (Capital.IsSet())
	{
		Total += SumSlotted(Civ->Policies, EPolicySlotType::Royal, Type, Yield, Capital, World);
	}

	// ③ 城令：每座城各自生效，按本城城主缩放
	Total += SumSlotted(Civ->Policies, EPolicySlotType::City, Type, Yield, CityHandle, World);

	return Total;
}

float SumCivEffect(FCivilizationHandle CivHandle, EPolicyEffectType Type, const FXWWorld& World)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !XWPolicy::FindGovernment(Civ->Policies.Government))
	{
		return 0.0f;
	}

	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
	if (!Capital.IsSet())
	{
		return 0.0f;
	}

	return SumSlotted(Civ->Policies, EPolicySlotType::Royal, Type, EYieldType::Num, Capital, World);
}

FPersonHandle PickSuccessor(FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FPersonHandle(); }

	const FGovernmentDef* Gov = GetGovernmentOf(City->Civilization, World);
	if (!Gov) { return FPersonHandle(); }   // 没有政体就没有继承规则

	switch (Gov->Succession)
	{
	case ESuccessionRule::DivineChoice:
	{
		// ⭐ 巫祝部族「神选」（E-3a）：城里信本国主神、持有神性最高的人；没人信就看全城神性最高的。同分取先入城的
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		const FGodHandle God = Civ ? Civ->PrimaryGod : FGodHandle();
		FPersonHandle Best;
		float BestScore = -1.0f;
		for (int32 Pass = 0; Pass < 2 && !Best.IsSet(); ++Pass)
		{
			for (FPersonHandle Citizen : City->Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(Citizen);
				if (!Person || !XWLifeStage::IsAdult(*Person) || (Pass == 0 && (!God.IsSet() || Person->MainGod != God))) { continue; }   // 未成年不当城主（2c）
				const float Score = Person->GetHeldDivinity();
				if (Score > BestScore) { Best = Citizen; BestScore = Score; }
			}
		}
		return Best;
	}
	case ESuccessionRule::HighestIntellectPlusStrength:
	default:
	{
		// ⭐ 部族：城里智力 + 力量（实际值）最高的人，同分取先入城的，不看序列。
		//    ⚠️ 按 `Citizens` 数组序遍历 —— 既是确定性，也正好是「同分取先入城的」。
		FPersonHandle Best;
		float BestScore = -1.0f;
		for (FPersonHandle Citizen : City->Citizens)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Citizen);
			if (!Person) { continue; }

			const float Score = Person->GetEffectiveAttribute(EAttribute::Intelligence)
				+ Person->GetEffectiveAttribute(EAttribute::Strength);
			if (Score > BestScore)   // 严格大于 —— 同分不换人
			{
				Best = Citizen;
				BestScore = Score;
			}
		}
		return Best;
	}
	}
}

int32 TickSuccession(FXWWorld& World)
{
	int32 Filled = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 按注册表槽位顺序 —— 确定性
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* Reader = World.GetCities().Find(CityHandle);
		if (!Reader) { continue; }

		// 律令之前没有城主
		if (!GetGovernmentOf(Reader->Civilization, World)) { continue; }

		if (XWGovernor::GetGovernor(World, *Reader).IsSet()
			&& World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *Reader)) != nullptr)
		{
			continue;
		}

		// ⭐ 开国者还活着就先由他当（律令那一刻），用过就清掉这个标记
		FPersonHandle Successor;
		if (Reader->Founder.IsSet() && World.GetEntities().FindPerson(Reader->Founder))
		{
			Successor = Reader->Founder;
		}
		else
		{
			Successor = PickSuccessor(CityHandle, World);
		}

		if (FCity* City = World.GetCities().Find(CityHandle))
		{
			City->Founder = FPersonHandle();
			if (Successor.IsSet())
			{
				SetGovernor(World, CityHandle, Successor, TEXT("Succession"));
				++Filled;
				if (World.GetCities().GetCapitalOf(City->Civilization) != CityHandle)   // 首都以外：算王任命的（人际写感恩，2026-10-19）
				{
					FWorldEvent E;
					E.Kind = EWorldEventKind::GovernorAppointed;
					E.Person = Successor;
					E.City = CityHandle;
					E.Civ = City->Civilization;
					XWEvents::Note(World, MoveTemp(E));
					City = World.GetCities().Find(CityHandle);
				}
				if (World.GetCities().GetCapitalOf(City->Civilization) == CityHandle)   // 首都城主就是王：编年史「王更替」（C1）
				{
					FChronicleEntry Entry;
					Entry.Kind = EChronicleKind::KingChanged;
					Entry.Civ = City->Civilization;
					Entry.City = CityHandle;
					Entry.Person = Successor;
					if (const FPerson* King = World.GetEntities().FindPerson(Successor)) { Entry.SubjectName = King->Name; }
					XWChronicle::Note(World, MoveTemp(Entry));
				}
			}
		}
	}

	return Filled;
}

} // namespace XWGovernor
