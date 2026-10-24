// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/BoostDetector.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "World/Chronicle.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	/** 一件事算哪一国的：返回 false = 不算任何一国 */
	using FStoryCiv = bool (*)(const FXWWorld& World, const FWorldEvent& Event, FCivilizationHandle& OutCiv);

	FCivilizationHandle BoostCivOfPerson(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Civilization : FCivilizationHandle();
	}

	bool BoostEventCiv(const FXWWorld&, const FWorldEvent& Event, FCivilizationHandle& OutCiv) { OutCiv = Event.Civ; return OutCiv.IsSet(); }

	bool BoostPersonCiv(const FXWWorld& World, const FWorldEvent& Event, FCivilizationHandle& OutCiv) { OutCiv = BoostCivOfPerson(World, Event.Person); return OutCiv.IsSet(); }

	/** 结婚：两个人都是本国的 */
	bool BoostBothSpouses(const FXWWorld& World, const FWorldEvent& Event, FCivilizationHandle& OutCiv)
	{
		OutCiv = BoostCivOfPerson(World, Event.Person);
		return OutCiv.IsSet() && OutCiv == BoostCivOfPerson(World, Event.Other);
	}

	/** 神谕完成：是本国主神的神谕 */
	bool BoostOwnGodOracle(const FXWWorld& World, const FWorldEvent& Event, FCivilizationHandle& OutCiv)
	{
		OutCiv = Event.Civ;
		const FCivilization* Civ = World.GetEntities().FindCivilization(OutCiv);
		return Civ && Civ->PrimaryGod.IsSet() && Civ->PrimaryGod == Event.God;
	}

	struct FBoostStory
	{
		const TCHAR* Key;
		EWorldEventKind Kind;
		/** Kind = Chronicle 时看哪种编年史 */
		EChronicleKind Chronicle;
		FStoryCiv CivOf;
	};

	/** 故事表（L2a-4）：键 · 哪件世界事件 · 算哪一国。说法在文字表 `Boost.Event.<键>` */
	const FBoostStory BoostStories[] =
	{
		{ TEXT("Married"),                  EWorldEventKind::Married,            EChronicleKind::Num,             &BoostBothSpouses },
		{ TEXT("CivMet"),                   EWorldEventKind::CivMet,             EChronicleKind::Num,             &BoostEventCiv },
		{ TEXT("GovernorAppointed"),        EWorldEventKind::GovernorAppointed,  EChronicleKind::Num,             &BoostEventCiv },
		{ TEXT("DelegationArrived"),        EWorldEventKind::DelegationArrived,  EChronicleKind::Num,             &BoostEventCiv },
		{ TEXT("GodGazed"),                 EWorldEventKind::GodGazed,           EChronicleKind::Num,             &BoostEventCiv },
		{ TEXT("PickedUp"),                 EWorldEventKind::PickedUp,           EChronicleKind::Num,             &BoostPersonCiv },
		{ TEXT("Chronicle.CityHeld"),       EWorldEventKind::Chronicle,          EChronicleKind::CityHeld,        &BoostEventCiv },
		{ TEXT("Chronicle.OracleFulfilled"), EWorldEventKind::Chronicle,         EChronicleKind::OracleFulfilled, &BoostOwnGodOracle },
		{ TEXT("MemorialSeenThrough"),      EWorldEventKind::MemorialSeenThrough, EChronicleKind::Num,            &BoostEventCiv },   // 第一次用心声看穿一本不实的奏章（王的耳目，第一版落地 L3c）
		{ TEXT("DefiedForLove"),            EWorldEventKind::DefiedForLove,      EChronicleKind::Num,             &BoostEventCiv },   // 第一次有人为情抗旨（夜莺，第一版落地 L3d-4）
	};

	/** 听世界事件：本国第一次发生某件事，等它的那几颗星记下灵感（研完的、已经有了的不再记；按星表顺序，确定性） */
	void BoostOnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		for (const FBoostStory& Story : BoostStories)
		{
			if (Story.Kind != Event.Kind) { continue; }
			if (Event.Kind == EWorldEventKind::Chronicle && (uint8)Story.Chronicle != Event.ChronicleKind) { continue; }
			FCivilizationHandle CivHandle;
			if (!Story.CivOf(World, Event, CivHandle)) { continue; }
			FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
			if (!Civ) { continue; }
			const FName Key(Story.Key);
			for (const FProgressNode& Node : World.GetTrees().GetAllNodes())
			{
				if (Node.Boost.Type != EBoostConditionType::FirstEvent || Node.Boost.TargetId != Key) { continue; }
				if (Civ->Progress.HasResearched(Node.Id) || Civ->Progress.HasBoost(Node.Id)) { continue; }
				Civ->Progress.AchievedBoosts.Add(Node.Id);
			}
		}
	}

	FXWEventListenerRegistrar GBoostListener(&BoostOnEvent, nullptr);
}

namespace XWBoost
{

bool IsKnownStory(FName Key)
{
	for (const FBoostStory& Story : BoostStories)
	{
		if (Key == FName(Story.Key)) { return true; }
	}
	return false;
}

} // namespace XWBoost
