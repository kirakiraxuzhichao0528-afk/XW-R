// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"

class FXWWorld;

/**
 * 时代（重做落地 3a；系统卡 BASE.Era，骨架 BONE.Era「时代表」）：全世界共用一个，只进不退。
 * 世界上第一次有人晋升到时代表写的那一阶（主教 / 天使 / 准神）时进入古典 / 蒸汽 / 众神。
 * 按时代不同的数、按时代开放的东西只写在时代表 `Eras.csv` 里（`C1-15`），系统查 `XWEra::GetRow`。
 */
enum class EEra : uint8
{
	Ancient = 0,   // 远古（开局）
	Classical,     // 古典
	Steam,         // 蒸汽
	Gods,          // 众神

	Num
};

XWCORE_API const TCHAR* GetEraId(EEra Era);     // 英文 Id（表里写这个）
XWCORE_API const TCHAR* GetEraName(EEra Era);   // 显示名（文字表 `Enum.EEra.<Id>`）

/** 时代表的一行（`Eras.csv`） */
struct FEraRow
{
	EEra Era = EEra::Ancient;
	/** 世界上第一次有人升到这一阶就进入这个时代；远古 = 开局（Num） */
	ESequenceRank EntryRank = ESequenceRank::Num;
	/** 城防候选只算非凡者（城市攻防、倒戈的守军） */
	bool bDefendersExtraordinaryOnly = false;
	/** 道路每格的移动消耗 */
	float RoadCost = 1.0f;
	/** 有道路时渡河的移动消耗 */
	float RoadRiverCrossingCost = 3.0f;
	/** 砍伐 / 清除地貌的一次性产出加多少 */
	float ClearYieldBonus = 0.0f;
	/** 屏障的兜底：到这个时代还没人养成古神，屏障也撤 */
	bool bBarrierFalls = false;
	/** 构筑术式这个时代起能研究的品级（品级 Id：D、C……；累计：之前时代开的照旧能研究；3d-5） */
	TArray<FName> ResearchGrades;
	/** 这个时代开放的内容标签（级别标签 Tier.I ~ Tier.IV；内容带的级别标签都开了才能建；累计；3d-5） */
	TArray<FName> OpenTags;
	/** 安抚物掷品级的权重：普通 · 优秀 · 无暇 · 完美 · 传说 · 神话（第 4 步 4d-3：除神迹闯关外的来源都按它投） */
	TArray<float> AppeasementTierWeights;
	/** 刷怪掷档的权重：一档 · 二档 · 三档（4d-3） */
	TArray<float> MonsterTierWeights;
};

/** 世界现在的时代（存档）：当前时代、进入各时代的回合与是谁的晋升带进来的（来源） */
struct FWorldEra
{
	EEra Current = EEra::Ancient;
	int32 EnteredTurn[(int32)EEra::Num] = { 0, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	FPersonHandle EnteredBy[(int32)EEra::Num];
	/** 那个人的名字（人死了也能写编年史） */
	FString EnteredByName[(int32)EEra::Num];

	friend FArchive& operator<<(FArchive& Ar, FWorldEra& E)
	{
		uint8 Raw = (uint8)E.Current;
		Ar << Raw;
		if (Ar.IsLoading()) { E.Current = (EEra)FMath::Min<uint8>(Raw, (uint8)EEra::Num - 1); }
		for (int32 I = 0; I < (int32)EEra::Num; ++I) { Ar << E.EnteredTurn[I] << E.EnteredBy[I] << E.EnteredByName[I]; }
		return Ar;
	}
};

namespace XWEra
{
	/** 世界现在是哪个时代 */
	XWCORE_API EEra GetEra(const FXWWorld& World);

	/** 时代表里这个时代的一行 */
	XWCORE_API const FEraRow& GetRow(EEra Era);

	/** 时代表里现在这个时代的一行 */
	XWCORE_API const FEraRow& GetCurrentRow(const FXWWorld& World);

	// ---- 按时代开放（3d-5，`C1-15`）：从远古到现在这个时代开过的都算开了 ----

	/** 这个标签开没开 */
	XWCORE_API bool IsTagOpen(const FXWWorld& World, FName Tag);
	/** 内容带的级别标签（`Tier.` 开头的）是不是都开了；没带级别标签算开了 */
	XWCORE_API bool AreTiersOpen(const FXWWorld& World, const TArray<FName>& Tags);
	/** 有没有哪个时代开放这个标签（读表时校验内容的级别标签用） */
	XWCORE_API bool IsKnownOpenTag(FName Tag);
	/** 现在能研究的构筑术式品级（品级 Id，累计） */
	XWCORE_API void GetOpenResearchGrades(const FXWWorld& World, TArray<FName>& Out);

	/** 进入时代（只进不退：不比现在晚就不动）；By = 是谁的晋升带进来的（场景、开发命令传空）。发世界事件 EraChanged、记编年史 */
	XWCORE_API bool Enter(FXWWorld& World, EEra Era, FPersonHandle By);
}
