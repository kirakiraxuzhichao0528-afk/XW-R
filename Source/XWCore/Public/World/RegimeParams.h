// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 体制的数值（`Params.csv` 的 Regime 段） */
struct FRegimeParams
{
	/** 降等袭爵制（内容审核第 5 批）：每次袭爵继承的人对王恨加多少（占位） */
	float InheritDropHatred = 5.0f;
	/** 「新占的城」算几年（异族归化令不许世袭；占位） */
	int32 NewCityYears = 20;
	/** 禅让（王位按禅让接的国）：王到这个岁数就把王位传给最信任的成年人，主角不让（`XWOffices`；5g 用户定 60） */
	int32 AbdicateAge;
	/** 丢城（L3d-7）：本国二级职位的人对守城的城主轻蔑 +；王亲自守的对王 + */
	float LostCityContempt = 10.0f;
	float LostCityKingContempt = 5.0f;
	/** 推恩：分到城的子女与长子对王感恩 +（第一版落地 L3d-2） */
	float PartitionGratitude = 5.0f;
	/** 官职与机构（2.0 落地 B7）：品 ≤ 这个由王任免；岁数到寿命的这么多就告老；一个机构都没立时的集权；开局几个国策槽 */
	int32 KingGradeLine;
	float RetireLifeShare;
	float BaseCentralization;
	int32 PolicyBaseSlots;
	/** 补缺的上限：本国在任的官（总督不算）不超过本国成年人的这么多（人少的时候不把干活的人都拉去当官；占位） */
	float OfficialShare;
	/** 国策（2.0 落地 B7 国策重做）：立的时候得利的人对王好感 +、记恨的人对王恨 +；撤的时候反过来 */
	float PolicyGainerAffection;
	float PolicyLoserHatred;
};
