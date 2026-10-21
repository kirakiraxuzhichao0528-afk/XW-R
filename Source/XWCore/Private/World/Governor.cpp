// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Governor.h"
#include "World/Network.h"

#include "World/Chronicle.h"
#include "World/WorldEvents.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Regime.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWGovernor
{

namespace
{
	/** 关系种类：人 → 城「城主」（职守模块，5a） */
	const TCHAR* GovernsKind = TEXT("Governs");
	/** 关系种类：人 → 文明「君主」（职守模块，5b 起写） */
	const TCHAR* RulesKind = TEXT("Rules");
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
	if (!Person.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Current), GovernsKind, FNetNode::Of(City), false, Reason); }
	else { XWNetwork::SetLabel(World, FNetNode::Of(Person), GovernsKind, FNetNode::Of(City), true, Reason); }   // 前任由职守的「一个对象一位」撤掉
	if (const FCity* Data = World.GetCities().Find(City); Data && Data->bIsCapital) { SyncMonarch(World, Data->Civilization); }   // 首都城主就是君主（5b）
}

FPersonHandle GetMonarch(const FXWWorld& World, FCivilizationHandle Civ)
{
	return XWNetwork::FindHolder(World, RulesKind, FNetNode::Of(Civ)).AsPerson();
}

void SyncMonarch(FXWWorld& World, FCivilizationHandle Civ)
{
	if (!Civ.IsSet()) { return; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	const FCity* City = World.GetCities().Find(Capital);
	const FPersonHandle Want = City && City->Civilization == Civ ? GetGovernor(World, Capital) : FPersonHandle();
	const FPersonHandle Now = GetMonarch(World, Civ);
	if (Want == Now) { return; }
	if (!Want.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Now), RulesKind, FNetNode::Of(Civ), false, TEXT("CapitalLost")); return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Want), RulesKind, FNetNode::Of(Civ), true, TEXT("CapitalGovernor"));   // 前任由职守的「一个对象一位」撤掉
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
	float SumMatching(const TArray<FLordEffect>& Effects, ELordEffectType Type,
		EYieldType Yield, FCityHandle ScaleCity, const FXWWorld& World)
	{
		float Total = 0.0f;
		for (const FLordEffect& Effect : Effects)
		{
			if (Effect.Type != Type) { continue; }
			if (Yield != EYieldType::Num && Effect.Yield != Yield) { continue; }
			Total += Effect.Value * GetLordScale(ScaleCity, Effect.ScaleBy, World);
		}
		return Total;
	}
}

float SumCityEffect(FCityHandle CityHandle, ELordEffectType Type,
	const FXWWorld& World, EYieldType Yield)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }

	// 没有政体、或在换政体的冷却里（加成停掉，5b 用户定乙）
	const FRegimeDef* Polity = XWRegime::GetActive(World, City->Civilization, ERegimeKind::Polity);
	if (!Polity) { return 0.0f; }

	// 首都吃君主那一份，其他城吃城主那一份；都按本城城主缩放（城主空缺、不在任 = 0）
	return SumMatching(City->bIsCapital ? Polity->MonarchEffects : Polity->GovernorEffects, Type, Yield, CityHandle, World);
}

FPersonHandle PickSuccessor(FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FPersonHandle(); }

	const FRegimeDef* Polity = XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity);
	if (!Polity) { return FPersonHandle(); }   // 没有政体就没有继承规则

	switch (Polity->Succession)
	{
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
		if (!XWRegime::GetCurrent(World, Reader->Civilization, ERegimeKind::Polity)) { continue; }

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
