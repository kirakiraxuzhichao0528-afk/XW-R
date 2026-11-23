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

/** 关系值的来源。`AtWar` 之前的是记账（存在关系网络的国际关系模块），从 `AtWar` 起是现状（每次现算） */
enum class EOpinionSource : uint8
{
	WarOnUs = 0,     // 对我宣战
	WarOnOthers,     // 对别国宣战
	TookOurCities,   // 占了我的城
	MadePeace,       // 和我议和
	TradedWithUs,    // 和我做过交易
	BrokeDeal,       // 对我违约
	DemandedFromUs,  // 向我索要
	RejectedDemand,  // 拒绝我的索要
	LiberatedOurCity, // 解放了我的城
	Story,           // 剧情的后果「改关系值」
	GiftedUs,        // 送过礼给我的头
	Slandered,       // 散布谣言抹黑它（敕令「散布谣言」）：认识它的国家记在它身上
	PlotExposed,     // 对我搞的阴谋败露了（敕令密谕泄露）
	BetrayedAlliance, // 背盟（召集不来）
	MarriageTie,     // 联姻
	Aided,           // 援助过我
	Taught,          // 传授过我
	Embargoed,       // 对我禁运
	LoanUnpaid,      // 欠我的债不还
	HeldCaptives,    // 扣着我的人（囚）
	Pillaged,        // 劫掠了我的城
	Massacred,       // 屠城：原主记，认识攻方的国也记一笔
	ForcedYield,     // 逼我让步：对我宣战、我实力不到一半不战照给了它的目标
	Ultimate,        // 放了大招：全世界每一国对放的那一国记一笔大怨

	AtWar,           // 正在交战
	Delegation,      // 在我这里有代表团
	TradeRoutes,     // 通往我城的商路
	FaithFriction,   // 我对它的信仰摩擦
	Covenant,        // 盟约：它的效果 OpinionOfUs 让别国对它更有好感（来源：国策「朝贡册封」 +10）
	SameFront,       // 同一阵线：我主信的神已是古神，对犹格文明
	BorderTension,   // 边境摩擦：它的城离我的城很近
	RegimeClash,     // 政体不同：政体只有一套，现在一直是 0
	GodFeud,         // 神谱宿怨：两国主信的神在神谱上是死敌

	Num
};

/**
 * 文明关系（L2）：「两个文明是什么关系、两个人是不是敌对」的只读查询，和关系值的记账。
 * 改关系（宣战、议和、交易、关系值怎么算）是外交的规则，在 `XWDiplomacy`；这里不调用规则。
 */
namespace XWRelations
{
	/** 两个文明之间的关系；同一个文明或有一方无效 → 和平 */
	XWCORE_API EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	/** 关系值来源的英文 Id（数据表、JSON、关系网络的事由都认这个）；全工程只有这一份，`::GetOpinionSourceId` 转调它 */
	XWCORE_API const TCHAR* GetOpinionSourceId(EOpinionSource Source);
	XWCORE_API EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);

	/** A 那一侧记的这条关系；和平（没记）→ nullptr */
	XWCORE_API const FDiplomaticTie* FindTie(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	XWCORE_API bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	/** 两个人是不是敌对（能不能打、能不能处决、术式算不算敌方）：怪物、无文明的人不看关系，不同文明看是否交战 */
	XWCORE_API bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B);
	XWCORE_API bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B);

	/** Other 的控制区挡不挡 Viewer：敌对的挡，戒备的也挡 */
	XWCORE_API bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other);

	/**
	 * From 对 Toward 的关系值记一笔：记账项（`AtWar` 之前），写进关系网络的国际关系模块。
	 * 国与国的账只有恩（`Goodwill`）、怨（`Grievance`）两个数，各夹在 0 ~ `OpinionLimit`；
	 * 正的记恩、负的记怨（存绝对值），来源记在关系网络的事由里（`WarOnUs`、`MadePeace`……），和平时每年回落
	 */
	XWCORE_API void AddOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind, float Value);

	/** From 对 Toward 的恩、怨（都是非负数） */
	XWCORE_API float GetGoodwill(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);
	XWCORE_API float GetGrievance(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);
}
