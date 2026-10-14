// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
class FEntityRegistry;
struct FPerson;
struct FDiplomaticTie;

/** 两个文明之间的一档关系，记在双方的 `FCivilization::Relations` 里（没记 = 和平）。规则见 `World/Diplomacy.h` 开头 */
enum class EDiplomaticState : uint8
{
	Peace = 0,   // 和平
	Guarded,     // 戒备
	War,         // 交战

	Num
};

/** 关系值的来源（w3 / w4）。前 8 项是记账（存在 `FOpinionMemory`，顺序别动），后 4 项是现状（每次现算） */
enum class EOpinionSource : uint8
{
	WarOnUs = 0,     // 对我宣战
	WarOnOthers,     // 对别国宣战
	TookOurCities,   // 占了我的城
	MadePeace,       // 和我议和
	TradedWithUs,    // 和我做过交易（w4）
	BrokeDeal,       // 对我违约（w4）
	DemandedFromUs,  // 向我索要（w4）
	RejectedDemand,  // 拒绝我的索要（w4）
	LiberatedOurCity, // 解放了我的城（玩家介入 A-1）
	Story,           // 剧情的后果「改关系值」（玩家介入 A-3g）

	AtWar,           // 正在交战
	Delegation,      // 在我这里有代表团
	TradeRoutes,     // 通往我城的商路
	FaithFriction,   // 我对它的信仰摩擦

	Num
};

/**
 * 文明关系（解耦 J3，L2）：「两个文明是什么关系、两个人是不是敌对」的只读查询，和关系值的记账。
 * 改关系（宣战、议和、交易、关系值怎么算）是外交的规则，在 `XWDiplomacy`；这里不调用规则。
 */
namespace XWRelations
{
	/** 两个文明之间的关系；同一个文明或有一方无效 → 和平 */
	XWCORE_API EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);
	XWCORE_API EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);

	/** A 那一侧记的这条关系；和平（没记）→ nullptr */
	XWCORE_API const FDiplomaticTie* FindTie(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	XWCORE_API bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	/** 两个人是不是敌对（能不能打、能不能处决、术式算不算敌方）：怪物、失控者、无文明的人不看关系，不同文明看是否交战 */
	XWCORE_API bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B);
	XWCORE_API bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B);

	/** Other 的控制区挡不挡 Viewer：敌对的挡，戒备的也挡 */
	XWCORE_API bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other);

	/** From 对 Toward 的关系值记一笔（w3）：记账项（前 10 项），夹在 ± `OpinionLimit` 里 */
	XWCORE_API void AddOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind, float Value);

	/** 城被打下来易手（不含叛离、迁徙让出）：Loser 对 Conqueror 记「占了我的城」（w3） */
	XWCORE_API void OnCityConquered(FXWWorld& World, FCivilizationHandle Conqueror, FCivilizationHandle Loser);

	/** 解放（玩家介入 A-1）：原主对解放者记一笔「解放了我的城」 */
	XWCORE_API void OnCityLiberated(FXWWorld& World, FCivilizationHandle Liberator, FCivilizationHandle Receiver);
}
