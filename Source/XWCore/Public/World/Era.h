// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"

class FXWWorld;

/**
 * 时代（重做落地 3a；系统卡 BASE.Era，骨架 BONE.Era「时代表」）：全世界共用一个，只进不退。
 * 世界上有 `Era.EntryCount`（3）个人晋升到序列表 `OpensEra` 写的那一阶（主教 / 天使 / 准神）时进入古典 / 蒸汽 / 众神（第一版落地 L2d）。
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
	// 进入要的序列 EntryRank 第一版落地 L2d 拿掉：改成序列表的 OpensEra，满 `Era.EntryCount` 个人才进
	// 城防只算非凡者、道路、有路渡河、砍伐加成 第一版落地 L2a-3 拿掉：道路、渡河、砍伐挂到星上（效果），城防改成「民兵首领」（城市攻防）
	/** 屏障的兜底：到这个时代还没人养成古神，屏障也撤 */
	bool bBarrierFalls = false;
	/** 安抚物掷品级的权重：普通 · 优秀 · 无暇 · 完美 · 传说 · 神话（第 4 步 4d-3：除神迹闯关外的来源都按它投） */
	TArray<float> AppeasementTierWeights;
	/** 刷怪掷档的权重：一档 · 二档 · 三档（4d-3） */
	TArray<float> MonsterTierWeights;
};

/** 时代的参数（`Params.csv` 的 Era 段；第一版落地 L2d） */
struct FEraParams
{
	/** 世界上有几个人升到那一阶就进那个时代（累计，升过的人死了也算；用户定） */
	int32 EntryCount = 3;
};

/** 世界现在的时代（存档）：当前时代、进入各时代的回合与是谁的晋升带进来的（来源）、各时代已经升到那一阶的人 */
struct FWorldEra
{
	EEra Current = EEra::Ancient;
	int32 EnteredTurn[(int32)EEra::Num] = { 0, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	FPersonHandle EnteredBy[(int32)EEra::Num];
	/** 那个人的名字（人死了也能写编年史） */
	FString EnteredByName[(int32)EEra::Num];
	/** 已经升到这个时代那一阶的人（累计，按晋升先后；L2d） */
	TArray<FPersonHandle> Reached[(int32)EEra::Num];

	friend FArchive& operator<<(FArchive& Ar, FWorldEra& E)
	{
		uint8 Raw = (uint8)E.Current;
		Ar << Raw;
		if (Ar.IsLoading()) { E.Current = (EEra)FMath::Min<uint8>(Raw, (uint8)EEra::Num - 1); }
		for (int32 I = 0; I < (int32)EEra::Num; ++I) { Ar << E.EnteredTurn[I] << E.EnteredBy[I] << E.EnteredByName[I] << E.Reached[I]; }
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

	/** 进这个时代要升到哪一阶（序列表 `OpensEra`）；远古和没写的返回 Num */
	XWCORE_API ESequenceRank GetEntryRank(EEra Era);

	// 按时代开放的内容（OpenTags）、术式研究品级（ResearchGrades）第一版落地 L2a 拿掉：一切解锁挂星

	/** 进入时代（只进不退：不比现在晚就不动）；By = 是谁的晋升带进来的（场景、开发命令传空）。发世界事件 EraChanged、记编年史 */
	XWCORE_API bool Enter(FXWWorld& World, EEra Era, FPersonHandle By);
}
