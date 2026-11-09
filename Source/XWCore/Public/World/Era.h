// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"

class FXWWorld;

/**
 * 时代（重做落地 3a；系统卡 BASE.Era，骨架 BONE.Era「时代表」）：全世界共用一个，只进不退。
 * 世界上有 `Era.EntryCount`（3）个人晋升到序列表 `OpensEra` 写的那一阶（主教 / 天使）时进入古典 / 蒸汽（第一版落地 L2d）；
 * 众神时代看世界上同时活着几位准神（`Era.GodsQuasiCount` 3；主角禁制解开后算、亚当救出后算，2.0 落地 B9-1）。
 * 时代不卡任何东西，按时代变的数挂在星位图的星上（`C1-15`）；时代表 `Eras.csv` 第一版落地 L5d 删了（最后两列拿掉，见时代卡）。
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

/** 时代的参数（`Params.csv` 的 Era 段；第一版落地 L2d） */
struct FEraParams
{
	/** 世界上有几个人升到那一阶就进那个时代（累计，升过的人死了也算；用户定） */
	int32 EntryCount = 3;
	/** 世界上同时活着几位准神就进众神时代（主角禁制解开后算、亚当救出后算；2.0 落地 B9-1） */
	int32 GodsQuasiCount = 3;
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

	/** 进这个时代要升到哪一阶（序列表 `OpensEra`）；众神时代是准神（看同时活着几位，不看累计，B9-1）；远古返回 Num */
	XWCORE_API ESequenceRank GetEntryRank(EEra Era);

	// 按时代开放的内容（OpenTags）、术式研究品级（ResearchGrades）第一版落地 L2a 拿掉：一切解锁挂星

	/** 进入时代（只进不退：不比现在晚就不动）；By = 是谁的晋升带进来的（场景、开发命令传空）。发世界事件 EraChanged、记编年史 */
	XWCORE_API bool Enter(FXWWorld& World, EEra Era, FPersonHandle By);

	/** 进入一个时代时的布告要写的（时代的呈现，补完 C8 / 第一版落地 L9b；全屏布告读它） */
	struct FEraArrival
	{
		EEra Era = EEra::Ancient;
		/** 进入的回合；还没进 = INDEX_NONE */
		int32 Turn = INDEX_NONE;
		/** 进这个时代要升到的那一阶（序列表 `OpensEra`） */
		ESequenceRank Rank = ESequenceRank::Num;
		/** 让世界进了这个时代的人（最先升到那一阶的 `Era.EntryCount` 个，按晋升先后；人死了照样有名字） */
		TArray<FString> Heralds;
		/** 下一个时代：要升到哪一阶（没有下一个 = Num） */
		ESequenceRank NextRank = ESequenceRank::Num;
	};

	/** 这个时代的布告内容；还没进这个时代返回 false */
	XWCORE_API bool GetArrival(const FXWWorld& World, EEra Era, FEraArrival& Out);

	/** 世界上同时活着、算数的准神：主角禁制解开后算、亚当救出后算（B9-1） */
	XWCORE_API int32 CountLiveQuasiGods(const FXWWorld& World, TArray<FPersonHandle>* OutWho = nullptr);

	/** 每回合：同时活着的准神凑够 `Era.GodsQuasiCount` 就进众神时代（B9-1；前面的时代没进也直接进） */
	XWCORE_API void TickGods(FXWWorld& World);

	/** 到下一个时代还差几人（顶栏的提示读它）：下一个时代、已经升到那一阶的人数（众神时代是同时活着的准神）、要几人；已是最后一个时代返回 false */
	XWCORE_API bool GetNextProgress(const FXWWorld& World, EEra& OutNext, int32& OutHave, int32& OutNeed);
}
