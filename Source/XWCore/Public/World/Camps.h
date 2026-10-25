// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Network.h"

class FXWWorld;

/**
 * ============================================================================
 * 族群与营地（第一版落地 L5c，2026-10-25 取代游荡；卡 `DevDocs/2-Systems/GODS/文明诞生.md`「开局：先知与族群」）
 * ============================================================================
 *
 * 亚当开局按族群投人：每群 3 ~ 12 人站在一片格上，就是营地（不游荡）。族群是关系网络的组织（种类 `Clan`，人 → 组织「族人」）。
 * 每位外神从自己呓语圈里的族群挑一个先知，当场改信、记神选；信仰之后沿感情在族群里传（立场的人传人）。
 * 一位神没入籍的信徒够 3 个就建国（文明诞生的开国者那一步），先知当开国者、一个人走到城址建城，
 * 其余信徒排进这座城的入城队列（关系网络的身份「排队入城」人 → 城，按排进去的回合先后），城长一口人进一个。
 * 没转过来的人留在营地：对哪国的认同 ≥ 50 就排进那国首都的队列；犹格文明可以下敕令「收留」。
 * ============================================================================
 */

/** 族群与营地的数（`Params.csv` 的 Camps 段） */
struct FCampParams
{
	/** 一个族群最少、最多几人 */
	int32 ClanMin = 3;
	int32 ClanMax = 12;
	/** 族群的中心之间至少隔几格 */
	int32 ClanSpacing = 4;
	/** 营地每人每回合要吃多少食物（营地占的格的食物产出合起来够就不饿） */
	float FoodPerPerson = 2.0f;
	/** 营地不够吃：每人每回合掉多少神性（不饿死，最少留 1） */
	float HungerDivinity = 1.0f;
	/** 没转过来的人对哪国的认同到这里就排进那国首都的队列 */
	float JoinIdentity = 50.0f;
	/** 敕令「收留」：族人对犹格文明的认同到这里才来 */
	float ShelterIdentity = 20.0f;
	/** 先知：开局他的神对他的注视度（让他留在神选的位置上） */
	float ProphetGaze = 40.0f;
};

namespace XWCamps
{
	XWCORE_API const FCampParams& GetParams();

	/** 这个人的族群（没有返回空节点） */
	XWCORE_API FNetNode GetClan(const FXWWorld& World, FPersonHandle Person);
	/** 族群里还活着的人（注册表序） */
	XWCORE_API void GetMembers(const FXWWorld& World, FNetNode Clan, TArray<FPersonHandle>& Out);
	/** 两个人是不是同一个族群 */
	XWCORE_API bool SameClan(const FXWWorld& World, FPersonHandle A, FPersonHandle B);

	/**
	 * 亚当开局投人（文明诞生 `TickHumanEmergence` 调）：Wanted 人分成族群投下（出生池先用），建族群组织；
	 * 投完给每位外神挑先知。返回投了几个人
	 */
	XWCORE_API int32 SeedClans(FXWWorld& World, int32 Wanted);
	/** 每位外神（有投影、活着、不是犹格、还没先知的）挑一个先知：呓语圈里的族群，没有就离投影最近的；一个族群只出一个 */
	XWCORE_API int32 PickProphets(FXWWorld& World);
	/** 这位神的先知（神选里第一个还没入籍的；没有返回空） */
	XWCORE_API FPersonHandle GetProphet(const FXWWorld& World, FGodHandle God);

	/** 排进这座城的入城队列：离开地图，记下站的那格（队散了放回去） */
	XWCORE_API bool Enqueue(FXWWorld& World, FPersonHandle Person, FCityHandle City);
	/** 城长一口人时从队首取一个还有效的人（人还在、没入籍、城的国信他的神或他认同那国）；取到就出队 */
	XWCORE_API FPersonHandle PopImmigrant(FXWWorld& World, FCityHandle City);
	/** 他排在哪座城（没排返回空） */
	XWCORE_API FCityHandle GetQueuedCity(const FXWWorld& World, FPersonHandle Person);
	// 保留：L9a 城市面板显示排队入城的人数
	/** 这座城队里有几个人 */
	XWCORE_API int32 CountQueued(const FXWWorld& World, FCityHandle City);

	/** 敕令「收留」：这个人所在的族群里，对 Civ 认同 ≥ `ShelterIdentity` 的人排进 Civ 首都的队列。返回排进去几个 */
	XWCORE_API int32 Shelter(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Member);

	/** 朝目标走一段（整条路规划、绕开站不上的格，走到移动力用完） */
	XWCORE_API bool WalkToward(FPersonHandle Person, int32 GoalTile, FXWWorld& World);

	/**
	 * 每回合（原游荡的位置）：队散了的放回地图 → 开国者走向城址 → 有文明信他的神的信徒、认同够了的人排进队列 → 营地吃饭。
	 * 返回这回合走了的人数
	 */
	XWCORE_API int32 TickCamps(FXWWorld& World);
}
