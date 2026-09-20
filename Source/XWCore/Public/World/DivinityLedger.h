// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 神性守恒（L1-0，M6.7）
 * ============================================================================
 *
 * > **神性与理性一样是守恒的，神死了神性不灭。这是这个世界的物理定律。**
 *
 * 【⭐ 一半已经在跑了】
 *
 *   M6.2-3 / M6.3-2c 把「神性不是凭空长出来的」立住了：
 *   国库收入、神迹建筑、散给信徒，⭐ 全都从**对应的那位神身上扣**。
 *
 *   ⚠️ 缺的是另一半：**没有人在核对它到底守不守恒。**
 *
 * 【⭐⭐ 账本长这样】
 *
 * ```
 * 神性总量 = Σ神持有 + Σ人持有 + Σ国库 + Σ城储备 + Σ设施载荷
 *          + Σ散落在地图上 + ⭐ **累计散逸**
 * ```
 *
 * 【⚠️⚠️ 为什么「散逸」也要记一栏】
 *
 *   > 2026-09-05 用户定：「神性在根源上是源自阿撒托斯，
 *   >   所以**散逸也是 ok 的，不需要全局池子**。」
 *
 *   ⭐ 于是散逸有了名字：**它流回了阿撒托斯。**
 *
 *   ⚠️⚠️ 但审计仍然要认它 —— 不记这一栏的话，
 *      「散逸掉了」与「记账写漏了」**长得一模一样**。
 *      ⭐ 记了，审计才分得出"它去了该去的地方"和"它不见了"。
 *
 * 【⭐ 为什么值得做这一层】
 *
 *   理性守恒（M2）已经证明这类审计能抓到几乎所有记账错误 ——
 *   ⚠️ 而且在 M6.6 这一轮里它**真的抓到过两次**：
 *      犹格被当成无主之神发给了 AI 文明、文明解散时人死了不还理性。
 *   ⭐ 两次都是"看代码看不出来、跑长跑才炸"的那种。
 * ============================================================================
 */

/**
 * ⭐⭐ 神性总账。
 *
 * ⚠️ 它**不持有**神性 —— 神性存在神、人、国库、城、设施、地块上。
 *    ⭐ 这里只记两个数：**应该有多少**，和**已经流走多少**。
 */
struct FDivinityLedger
{
	/**
	 * ⭐ 这一局的神性总量 —— ⚠️ 开局造完神谱之后记下来当基准。
	 *
	 * ⭐ 与 `FReasonPool::TotalReason` 同一路子：⚠️ 没有基准，审计无从谈起。
	 */
	float TotalDivinity = 0.0f;

	/**
	 * ⭐⭐ **累计散逸** —— 流回阿撒托斯的那一份。
	 *
	 * ⚠️ 只增不减。⭐ 它是账本上的一个**终点**，不是一个池子：
	 *    散出去的神性不会再回来（用户定：不需要全局池子）。
	 */
	float Dissipated = 0.0f;

	/**
	 * ⭐⭐ **凝入序列的**：突破时烧掉的那份神性（M6.8）。
	 *
	 * ⚠️⚠️ 又一个被审计逼出来的：`BreakThrough` 会从体内扣掉 `DivinityCost`，
	 *    ⭐ 而那份神性**不再是可流通的神性** —— 它变成了这个人的**层级**。
	 *
	 * ⭐ 它和「散逸」一样是账本上的**终点**，⚠️ 但含义完全相反：
	 *    散逸是神性白白流回阿撒托斯，⭐ **凝入序列是文明真的变强了**。
	 *    ⚠️ 两者混在一栏的话，面板上就分不出"亏掉的"和"花掉的"。
	 */
	float ConsumedByRank = 0.0f;

	/**
	 * ⚠️⚠️ **凭空造出来的** —— ⭐ 一个看得见的已知缺口。
	 *
	 * ⏳ 现在只有一个来源：神迹建成时，神、城、国库**三处都空了**，
	 *    而设施还是持有了那份神性。
	 *
	 * ⭐ 记在这里、并算进"应该有多少"那一侧 —— ⚠️ 于是审计不会因此变红，
	 *    但**这个数字摆在面板上**，谁都看得见它涨了多少。
	 *    ⚠️ 让它悄悄污染守恒误差才是最坏的做法：那会让审计失去意义。
	 */
	float Created = 0.0f;

	void Reset()
	{
		TotalDivinity = 0.0f;
		Dissipated = 0.0f;
		ConsumedByRank = 0.0f;
		Created = 0.0f;
	}

	friend FArchive& operator<<(FArchive& Ar, FDivinityLedger& Ledger)
	{
		Ar << Ledger.TotalDivinity;
		Ar << Ledger.Dissipated;
		Ar << Ledger.ConsumedByRank;
		Ar << Ledger.Created;
		return Ar;
	}
};



/** ⏳ 散落神性的可调参数 —— 全是占位数值 */
struct FScatteredDivinityParams
{
	/**
	 * ⭐ 站在上面的人每回合吸收多少（⏳ 占位）。
	 *
	 * ⚠️ 这个数决定了"神死过的地方"有多毒：
	 *    ⭐ 太小就只是块背景板，⚠️ 太大则谁路过谁当场失控。
	 */
	float AbsorbPerTurn = 2.0f;
};


/** ⏳ 登临神位的可调参数（M6.7-4）—— 全是占位数值 */
struct FApotheosisParams
{
	/**
	 * ⭐⭐ 登位那一刻的清醒度（用户定：**0.5**，中度理性的旧日）。
	 *
	 * ⚠️ 清醒度 = 理性 / 神性，所以带上去 R 点理性就要吞 R/0.5 = 2R 的神性。
	 * ⭐ 这个数就是「成神的瞬间会汲取**大量**神性」里那个"大量"的定义。
	 */
	float TargetLucidity = 0.5f;

	/** ⭐ 从脚下往外几环收散落的神性 */
	int32 DrawRadius = 3;

	/**
	 * ⚠️ 至少要汲取到目标的几成才登得上去（⏳ 占位）。
	 *
	 * ⭐ 这是一道**真实的门槛**：地上得先躺着一位神的遗产。
	 *    ⚠️ 设成 0 的话，登临神位就变成"随时想上就上"。
	 */
	float MinDrawRatio = 1.0f;
};

/** ⭐ 审计时的分栏结果 —— ⚠️ 只给一个误差数，出了事没人知道该查哪儿 */
struct FDivinityAudit
{
	float HeldByGods = 0.0f;
	float HeldByPeople = 0.0f;
	float InTreasuries = 0.0f;
	float InCities = 0.0f;
	float InFacilities = 0.0f;

	/** ⭐ 散落在地图上的 */
	float Scattered = 0.0f;

	/**
	 * ⭐⭐ **在路上的**：已经离开源头、还没结算的外泄（M6.8）。
	 *
	 * ⚠️⚠️ 这一栏是被审计逼出来的：人接不住的那份神性变成一次外泄事件，
	 *    ⭐ 而外泄是**攒到回合结算时才统一处理**的 ——
	 *    ⚠️ 在那之前它既不在神身上、也不在人身上，
	 *       ⭐ 不列一栏的话，审计会说它"消失了"。
	 */
	float InTransit = 0.0f;

	/** ⭐⭐ 累计散逸 —— 流回阿撒托斯 */
	float Dissipated = 0.0f;

	/** ⭐ 累计凝入序列 —— ⚠️ 与散逸并列的第二个终点，但它是好事 */
	float ConsumedByRank = 0.0f;

	/** ⚠️ 凭空造出来的（已知缺口）—— ⭐ 算在"应该有多少"那一侧 */
	float Created = 0.0f;

	float Total = 0.0f;
	float Expected = 0.0f;

	float GetError() const { return FMath::Abs(Total - Expected); }

	// ⚠️ 要 XWCORE_API —— ⭐ `XW` 侧的面板会跨模块调它。🔗 H-57
	XWCORE_API FString ToString() const;
};


namespace XWDivinityLedger
{
	/** ⚠️ 守恒容差 —— ⭐ 与理性那边同一个量级 */
	inline constexpr float ConservationTolerance = 0.5f;

	/**
	 * ⭐ 开局记下基准：**现在场上所有神持有的神性之和**。
	 *
	 * ⚠️ 要在 `CreatePantheon` **之后**调 —— ⭐ 那时神性才刚发下去。
	 */
	XWCORE_API void EstablishBaseline(FXWWorld& World);

	/** ⭐⭐ 分栏清点 */
	XWCORE_API FDivinityAudit Audit(const FXWWorld& World);

	/** ⭐ 守恒误差 —— ⚠️ 与 `FReasonPool::AuditConservation` 同一个用法 */
	XWCORE_API float AuditConservation(const FXWWorld& World);

	/**
	 * ⭐⭐ 记一笔**散逸** —— 这份神性流回阿撒托斯了。
	 *
	 * ⚠️ 凡是"神性从某处减少、又没有进到别处"的地方**都要走这里** ——
	 *    ⭐ 否则审计只会告诉你"少了 3.7"，说不出少在哪一步。
	 */
	XWCORE_API void Dissipate(FXWWorld& World, float Amount);

	/**
	 * ⭐⭐ 记一笔**凝入序列** —— 突破把这份神性烧成了层级。
	 *
	 * ⚠️ 与 `Dissipate` 分开记：⭐ 一个是亏掉的，一个是花掉的。
	 */
	XWCORE_API void NoteConsumedByRank(FXWWorld& World, float Amount);

	/**
	 * ⭐ 往世界里**凭空加**了一笔神性 —— 把基准跟着抬高。
	 *
	 * ⚠️⚠️ **只给测试与调试用。** 生产代码里神性永远是从某处转来的 ——
	 *    ⭐ 真有一处要凭空造，那要么是设计（走这里，说明白），
	 *       要么是 bug（⚠️ 那就该让审计红）。
	 *
	 * ⭐ 有了它，长跑测试就能一边施压一边保持守恒可查 ——
	 *    ⚠️ 否则测试自己注入的那几点会把审计淹掉，
	 *       ⭐ 而真正的漏就藏在那个噪音里。
	 */
	XWCORE_API void NoteInjected(FXWWorld& World, float Amount);

	// --- ⭐ 散落在地图上的神性 -------------------------------------------

	/**
	 * ⭐⭐ 把神性**撒在一块地上**。
	 *
	 * > 2026-09-05 用户定：「神性散落在地图上**对地图产生影响**」
	 *
	 * ⏳ 现在的影响是：**站在上面的人会被动吸收它** ——
	 *    ⚠️ 而吸收超过自己理性载量就会失控（系统 B 现成）。
	 *    ⭐⭐ 于是「一位神死过的地方」会变成一片**走过去就会疯的土地**。
	 */
	XWCORE_API void Scatter(FXWWorld& World, int32 TileIndex, float Amount);

	/** ⭐ 这块地上散落着多少神性 */
	XWCORE_API float GetScatteredAt(const FXWWorld& World, int32 TileIndex);

	/** ⭐ 全图散落的总量 */
	XWCORE_API float GetTotalScattered(const FXWWorld& World);

	/**
	 * ⭐ 从一块地上取走最多 `Amount` 点散落的神性。
	 * @return 实际取到多少
	 */
	XWCORE_API float TakeScatteredAt(FXWWorld& World, int32 TileIndex, float Amount);

	/**
	 * ⭐⭐ 一回合：让站在散落神性上的人吸收它。
	 *
	 * ⚠️ 走 `FXWWorld::AbsorbDivinityFor` —— ⭐ 承载不住的那部分会溢出、
	 *    会把人推向失控，⭐ 全是现成的系统 B。
	 *
	 * @return 这一回合被吸走的总量
	 */
	XWCORE_API float TickScatteredAbsorption(FXWWorld& World);

	// --- ⭐⭐ 陨落释放与登临神位（M6.7-3 / M6.7-4）------------------------

	/**
	 * ⭐⭐ 一位神陨落 → **神性释放**（M6.7-3）。
	 *
	 * > 「神死了神性不灭。」
	 *
	 * ⭐ 2026-09-01 用户定的占位比例：**各 1/3**
	 *
	 * ```
	 * 1/3  散落在地图上        ⭐ 落在它化身站过的地方 / 信徒文明的首都
	 * 1/3  留在原文明的国库
	 * 1/3  ⭐ 弑神者获得
	 * ```
	 *
	 * ⚠️⚠️ **没有弑神者时那 1/3 并入散落地图**（2026-09-05 用户定）——
	 *    ⭐ 自爆倒计时死的、被拦截在地球外的，都没有弑神者。
	 *
	 * ⚠️ 一位神只释放一次 —— ⭐ `bDivinityReleased` 挡住重复释放：
	 *    没有这道闸，`ReapFallenGods` 每回合扫到它就再放一次，
	 *    ⚠️ 而那是每回合凭空造神性。
	 *
	 * @return 释放了多少
	 */
	XWCORE_API float ReleaseOnFall(FGodHandle God, FXWWorld& World,
		FPersonHandle Slayer = FPersonHandle());

	/** ⚠️ 登临神位为什么没成 —— ⭐ 一个 false 说明不了任何事 */
	enum class EApotheosisResult : uint8
	{
		Done = 0,

		/** ⚠️ 不是天使之王 —— ⭐ 只有容纳了特质的人才登得上去 */
		NotAngelKing,

		/** ⚠️ 他没有途径，判不了继承谁 */
		NoPathway,

		/** ⚠️⚠️ **那条途径原来的神还活着**（用户定的硬前提） */
		PathwayGodStillAlive,

		/** ⚠️ 附近汲取不到足够的神性 */
		NotEnoughDivinity,

		Num
	};

	XWCORE_API const TCHAR* GetApotheosisResultName(EApotheosisResult Result);

	/**
	 * ⭐⭐ **登临神位** —— 天使之王成为**旧日**（M6.7-4，2026-09-05 用户定）。
	 *
	 * > 用户原话：「天使之王登临神位后是**成为旧日**，因为天使之王是有特质的，
	 * >   天使之王成神的瞬间会**汲取大量神性**，会变成只有中度理性，
	 * >   也就是 **0.5 状态**的旧日，而且天使之王成为旧日，
	 * >   **必须该途径原来的古神已经死了**。」
	 *
	 * ```
	 * 天使之王（纯理性 + 一份特质）
	 *   →  ⭐ 汲取大量神性  →  清醒度掉到 0.5（档 4）
	 *   →  ⚠️ 成为**旧日**，不是古神
	 *   →  ⭐ 从此重新走「被信仰 → 追平 → 古神」那条路
	 * ```
	 *
	 * ⭐⭐ 这条比"直接成古神"好得多：**登临神位不是终点，是重新回到起点。**
	 *    ⚠️ 一位刚登位的新神是**疯的** —— 它得再被人驯化一遍。
	 *
	 * ⭐ 新神**继承同一条途径**（用户定：甲）——
	 *    ⏳ 「新神带来新途径」是特殊剧情，待做。
	 *
	 * ⚠️⚠️ 那个 `FPerson` 会**从世界上消失**（旧日不在地上），
	 *    ⭐ 但他的理性是**转给新神**的，**不走 `KillPerson`** ——
	 *    走了的话理性会还回犹格的池子，⚠️ 新神一出生就是零理性。
	 */
	XWCORE_API EApotheosisResult AscendToGodhood(FPersonHandle Person,
		FXWWorld& World, FGodHandle& OutNewGod);
}
