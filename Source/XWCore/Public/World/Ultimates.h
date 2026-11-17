// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 准神的大招（2.0 落地 B9-6 ~ B9-8；系统卡 YOG.OuterGods，世界构造第十四节「神的差异第二轮」）。
 * 一位准神一招（`Ultimates.csv`，按途径）：半径 3 内按顺序做几样原子操作，永久改地图；花放的人身上的神性上限；不能挡；
 * 用完全世界每一国对放的那一国记一笔大怨。别国的准神照性格用（`TickYear`）。万门归一：两片地对调（用户 11-10 定乙）。
 */

/** 一招（`Ultimates.csv` 一行） */
struct FUltimateDef
{
	FName Id;
	FName Path;
	int32 Radius = 3;
	float Cost = 2000.0f;
	TArray<FName> Ops;
	float Grievance = 60.0f;
	bool bMythic = true;
};

/** 参数（`Params.csv` 的 Ultimate 段） */
struct FUltimateParams
{
	/** 黄印：范围里几成的人自相残杀而死（百分数），其余恐惧到顶 */
	float MaddenDeathPct = 50.0f;
	/** 规则兜底：倾向「野心」到这么多（0 ~ 100，八维算，不加劣势失控）的准神会主动对开战的国用 */
	float AmbitionLine = 70.0f;
	/** 谨慎的准神只在亡国关头用：本国只剩首都，且首都几格内站着开战国的人 */
	int32 BesiegeRadius = 2;
	/** 心境「绝望」「恐惧」「愤怒」任一到这么多算疯乱（同规则兜底的 `GripMoodLine`），疯乱的准神也会主动放 */
	float FrenzyMoodLine = 60.0f;
};

/** 放大招的结果 */
enum class EUltimateResult : uint8
{
	Ok = 0,
	NotQuasiGod,   // 不是准神
	NoUltimate,    // 他的途径没有大招
	Sealed,        // 主角的禁制还没解开
	NoDivinity,    // 神性上限不够
	BadTile,       // 目标格不对
	BadTarget,     // 万门归一：另一片不对（出了地图、在带子里、和这一片重叠）

	Num
};

XWCORE_API const TCHAR* GetUltimateResultId(EUltimateResult Result);

/** 大招的世界状态（存档一段 `Ultimates`）：今年开了神话形态的人（第二年关） */
struct FUltimateState
{
	TArray<FPersonHandle> Mythic;
	friend FArchive& operator<<(FArchive& Ar, FUltimateState& S) { Ar << S.Mythic; return Ar; }
};

namespace XWUltimates
{
	XWCORE_API const TArray<FUltimateDef>& GetAll();
	XWCORE_API const FUltimateDef* FindForPath(FName Path);

	/** Target：万门归一要的另一片的中心（别的大招不用） */
	XWCORE_API EUltimateResult Check(const FXWWorld& World, FPersonHandle Caster, int32 Tile, int32 Target = INDEX_NONE);
	/** 不看格，现在能不能放（只看准神、途径、禁制、国库；C3 第 11 步权能栏灰着的原因，只读） */
	XWCORE_API EUltimateResult CheckReady(const FXWWorld& World, FPersonHandle Caster);

	/** 万门归一的对调预览（只读，C3 第 11 步预览卡）：两片各自的陆地 / 海格数、城、站在地上的人、在地上的神 */
	struct FSwapSide
	{
		int32 Land = 0;
		int32 Sea = 0;
		int32 People = 0;
		TArray<FCityHandle> Cities;
		TArray<FGodHandle> Gods;
	};
	struct FSwapPreview
	{
		FSwapSide A;
		FSwapSide B;
		/** 记怨的国数（世界上别的文明）、记多少；国库前后 */
		int32 GrievanceCivs = 0;
		float Grievance = 0.0f;
		float DivinityBefore = 0.0f;
		float DivinityAfter = 0.0f;
		bool bMythic = false;
	};
	XWCORE_API bool PreviewSwap(const FXWWorld& World, FPersonHandle Caster, int32 TileA, int32 TileB, FSwapPreview& Out);

	/** 放：扣神性上限、按顺序做原子操作、全世界记怨、编年史 */
	XWCORE_API EUltimateResult Cast(FXWWorld& World, FPersonHandle Caster, int32 Tile, int32 Target = INDEX_NONE);
	/** 放了一次大招时通知（神谕「万门归一」登记它，内容审核第 3 批；大招不往神谕调） */
	using FCastListener = void (*)(FXWWorld& World, FPersonHandle Caster);
	XWCORE_API void SetCastListener(FCastListener Listener);

	/** 每年：去年开的神话形态关掉；别国的准神照性格判一次要不要放（B9-8） */
	XWCORE_API void TickYear(FXWWorld& World);
}
