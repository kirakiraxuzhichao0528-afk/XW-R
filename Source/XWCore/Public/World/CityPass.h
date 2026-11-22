// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 出城 / 进城的结果（2026-09-26） */
enum class ECityPassResult : uint8
{
	Ok = 0,
	NoPerson,          // 人不存在
	Incapacitated,     // 重伤走不了（出城）
	NotInCity,         // 不在任何城里（出城）
	NotOnMap,          // 不在地图上（进城）
	NotAtOwnCity,      // 没站在自家文明的城周围一格（进城）
	CenterFull,        // 城周围一格都站不了（出城；名字沿用旧的「市中心满了」）
	BadTile,           // 指定的出城格不在城周围一格或站不了（出城）

	Num
};

XWCORE_API const TCHAR* GetCityPassResultName(ECityPassResult Result);
