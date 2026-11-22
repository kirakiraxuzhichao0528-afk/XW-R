// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 观察层拆文件后（代码规范 B1），Observation.cpp 调 ObservationActions.cpp 里列候选的三个入口；只给这两个文件用。

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;
struct FCity;
struct FCivilization;
struct FPersonObservation;
struct FCityObservation;
struct FCivObservation;

namespace XWObserve
{
	/** 一个人这回合能做的事：可下的令进 Out.Actions，下不了的原因进 Out.Unavailable */
	void ListPersonActions(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, FPersonObservation& Out);
	/** 城主（Out.Issuer）替这座城能下的令 */
	void ListCityActions(const FXWWorld& World, const FCity& City, FCityObservation& Out);
	/** 王（Out.Issuer）能下的令：研究、信条、图纸、交易答复、外交 */
	void ListCivActions(const FXWWorld& World, const FCivilization& Civ, FCivObservation& Out);
}
