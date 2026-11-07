// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 文明的生与灭（L1-0，M6.6-4 / M6.6-R）
 * ============================================================================
 *
 * 【⭐⭐ 为什么这一步非做不可】
 *
 *   L1-0 那条循环是这么写的：
 *
 * ```
 * 文明灭亡  →  神失去信徒，进入无主  →  ⭐ 诞生新文明重新信仰它
 * ```
 *
 *   ⚠️⚠️ 而在这一步之前，这条循环**两头都是断的**：
 *
 * ```
 * `RemoveCivilization`  ⚠️ 只有测试在调 —— 生产代码里文明**不会死**
 * `AddCivilization`     ⚠️ 只在世界初始化时调过 —— 文明也**不会生**
 * ```
 *
 *   ⭐ 这就是这个项目反复栽的那种「系统不报错地关着」——
 *      两个函数都好好地存在着，看代码完全看不出这条循环没在跑。
 *
 * 【⭐⭐ 两种失去归属的城】（2026-09-05 用户重新界定）
 *
 *   分界线：**「主」= 人，「信仰」= 神。**
 *
 * ```
 * 人死完  →  文明覆灭，⭐ 城不灭  →  **无主之城**（空城）
 *            神没人信了，在天空游荡，等新的人来信仰
 *            出路：⭐ 被别的文明 / 别的人**占领**
 *
 * 神死了  →  文明覆灭，⚠️ **人不死**，城不灭  →  **无信仰之城**
 *            人变成**无归属的人**，还在那儿
 *            出路：⭐ 找一位新的神信仰 → **成为新文明**
 * ```
 *
 *   ⚠️⚠️ 我最初把这两件事混成了一个 `bUnclaimed`，而且判据还写错了：
 *      解散的条件是「0 人**且** 0 城」—— ⭐ **有城就永远不解散**，
 *      于是生产代码里一座无主之城都产生不出来。
 *
 * 【⚠️⚠️ 新文明要一位**无主之神**】
 *
 *   ⭐ 文明与神是 1:1 绑定（L5-1）—— 没有神的文明不是这个世界里的文明。
 *   ⭐⭐ 于是「场上有多少无主之神」就是**新文明的供给量**：
 *      ⚠️ 一位神都不空着的时候，世界不会再多出文明来。
 *
 *   ⭐ 这条约束顺带解释了外神为什么值得放进来 ——
 *      **多一位神就是多一个未来文明的位置**。
 *
 * 【⭐⭐ 人从哪来：亚当】（M6.6-R，世界观文档 四）
 *
 *   > 「亚当通过自我交合，将理性再度分化，诞生了**人类**。」
 *
 *   ⭐ 真开局里地球上什么都没有，只有犹格与**亚当**。
 *      人类由亚当一点点生出来，⚠️ 在第一位外神被信仰之前，
 *      他们只是**无归属的人** —— 不建城、不成文明。
 * ============================================================================
 */

/** ⏳ 文明生灭的可调参数 —— 全是占位数值 */
struct FCivBirthParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 CivBirth 段（ER-6-10D D-6），这里只有字段与说明；「真开局」开关 bHumanEmergence 不是可调数值，默认值留在这里

	// ⚠️⚠️ XY-7（2026-09-21）删掉了三个参数：
	//    `ChancePerTurn`（每回合 4% 诞生）、`bAllowFaithlessCityBirth`（无信仰之城那条路）、
	//    `MinDistanceFromExistingCity = 6`。
	//    ⭐ 用户定：文明**只有**「呓语信徒 → 附近找合适的地方建城」这一条路。
	//    ⭐ 最小城距改用建城本身那个 `FCityFoundingParams::MinDistanceBetweenCities = 4`
	//       （用户定照抄文明6）—— ⚠️ 原先两个参数管同一件事、值还不一样（6 与 4）。

	/** ⭐ 关掉「开国者建城」这条路（⏳ 调试用）—— ⚠️ 关掉之后世界上不会再诞生任何文明 */
	bool bAllowWildlandBirth;

	/** 开国者以自己为中心、几格以内找城址（2.0 落地 B1-11：始祖和投影无关，单独撒开，世界构造第五节） */
	int32 FounderSearchRadius = 6;

	/** 亚当生始祖时撒开：离已有的城、始祖、树根至少这么远就够散了，再远不加分（格） */
	int32 FounderSpreadCap = 12;

	/** 生始祖的落脚处：周围两圈里每有一格那位神偏爱的地形（`Pathways.csv` 的 `FounderTerrain`）加几分（和「离得远」的分同一把尺） */
	float FounderTerrainBonus = 1.0f;

	/** 城址被外人占着时，开国者最多等几回合再重选（ER-6-11d d1-a；同一边的人会让路，不用等） */
	int32 FounderWaitTurns;

	/**
	 * ⭐⭐ 城址打分的权重 —— **照抄文明6** `AiFavoredItems` 表的 `StandardSettlePlot`。
	 *
	 * ⚠️⚠️ **公开的只有权重，不是公式**（每一项怎么算在引擎 DLL 里）——
	 *    ⭐ 所以每一项的**计算口径是本作自定的**，写在 `XWCivBirth::ScoreCitySite` 里。
	 *    ⚠️ 别把那些口径当成「文明6 就是这么算的」去引用。
	 *
	 * ⭐ 没搬的：马/铁/硝石（本作资源内容不同）、死海（无此地貌）、
	 *    异大陆与最近友城（⚠️ 都是给**扩张第二座城**用的，开国者没有「本国」）。
	 */
	struct FSiteWeights
	{
		// Total Yield（REGIONAL YIELD）—— 生产 2，其余 1（⚠️ 原表没有金币）
		float RegionalProduction;
		float RegionalFood;
		float RegionalScience;
		float RegionalCulture;

		// Inner Ring Yield —— 食物 2、生产 2，其余 1
		float InnerFood;
		float InnerProduction;
		float InnerScience;
		float InnerCulture;

		float FreshWater;
		float Coastal;
		float NewResource;
		float StrategicResource;  // ⭐ 本作的「神性载体材料」
		float Ice;

		/** ⏳ 本作自定：「区域」= 半径 3（= 城市工作范围 37 格） */
		int32 RegionalRadius;
		/** ⏳ 本作自定：「内环」= 半径 1（7 格） */
		int32 InnerRadius;
	};

	FSiteWeights SiteWeights;

	// --- ⭐⭐ 人类涌现（M6.6-R4）------------------------------------------

	/**
	 * ⭐ 亚当在不在生人。
	 *
	 * ⚠️ **默认关**：只有真开局（`InitializeNewGame`）才打开 ——
	 *    ⭐ 测试用的直开局一上来就有文明有人，再涌现只会把长跑数据搅乱。
	 */
	bool bHumanEmergence = false;


	/**
	 * 地图放大的基准陆地格数（2026-10-07 用户定乙）：放大倍数 k = 本局陆地（非水）格数 ÷ 这个数，只放大不缩小（k ≥ 1）。
	 * 0 = 不放大
	 */
	float ScaleReferenceLand;

	/** ⏳ 亚当那条占位途径 —— ⚠️ 莎布本体之后再设计（用户定） */
	FName AdamPathway;

	/** 占领无信仰之城（重做落地 1e-2c-2）：城里的人对来者的态度（对来者那国认同 + 对来者好感）÷ 2 的平均到这个才接纳 */
	float ShelterAttitude;

	/** 接纳后入籍，对新国的认同至少这么多 */
	float ShelterIdentity;

};


/** ⭐ 新文明是从哪种种子里长出来的 —— ⚠️ 面板要分得清 */
enum class ECivBirthSeed : uint8
{
	/** ⭐ 无主之地：一群无归属的人信了一位神，在没人要的地方建了城 */
	Wildland = 0,

	/** ⭐⭐ 无信仰之城：神死了，人和城都还在，城信了新的神 */
	FaithlessCity,

	Num
};

XWCORE_API const TCHAR* GetCivBirthSeedName(ECivBirthSeed Seed);


/** ⭐ 一次诞生的结果 —— ⚠️ 把是谁、在哪、信谁都带出来 */
struct FCivBirthResult
{
	FCivilizationHandle Civilization;
	FGodHandle God;
	FCityHandle City;
	ECivBirthSeed Seed = ECivBirthSeed::Wildland;

	/** ⭐ 收编了几个无归属的人 */
	int32 Recruited = 0;

	bool IsValid() const { return Civilization.IsSet(); }
};


namespace XWCivBirth
{
	// 地图放大倍数在地块：`XWWorldMap::GetMapScale`（解耦 J8）

	// --- ⚠️ 灭 -----------------------------------------------------------

	/**
	 * ⚠️ 这个文明的**人死完了没有**（M6.6-R 的解散判据）。
	 *
	 * ⚠️⚠️ 早先这里还要求「而且没有城」—— ⭐ 于是**有城就永远不解散**，
	 *    生产代码里一座无主之城都产生不出来。用户重新界定后才照出这个洞。
	 */
	XWCORE_API bool IsCivilizationDefunct(FCivilizationHandle Civ, const FXWWorld& World);

	/**
	 * ⭐⭐ **人死完** → 文明覆灭，城变**无主之城**。
	 *
	 * ```
	 * ① 它的神 → ⭐ 无主（⚠️ 神本身**不删**，它在天空游荡等新信徒）
	 * ② 它的城 → ⭐⭐ **无主之城**（⚠️ 城也不删 —— 「人死完文明覆灭城不灭」）
	 * ③ 它的人 → 本来就没有了
	 * ```
	 */
	XWCORE_API bool DisbandCivilization(FCivilizationHandle Civ, FXWWorld& World);

	/**
	 * ⭐⭐ **神死了** → 文明覆灭，⚠️ 但**人不死**（2026-09-05 用户定）。
	 *
	 * ```
	 * ① 它的人 → ⭐ 变成**无归属的人**（⚠️ 不是死掉）
	 * ② 它的城 → ⭐⭐ **无信仰之城** —— 有人，没神，在等新的神
	 * ③ 文明   → 删掉（那只是个壳）
	 * ```
	 *
	 * ⚠️ 用**每回合扫一遍**而不是在陨落处挂回调：⭐ 神变 `Fallen` 的地方
	 *    现在有三处（状态机、消灭、拦截），⏳ 以后只会更多 ——
	 *    ⚠️ 漏挂一处的症状是"有个文明在信一位死神"，而那不报错。
	 *
	 * ⏳ 用户补充：「神死也会带来一系列负面效果，**可能会死一部分的人**」——
	 *    🔗 后续细化，这一步先让人全都活着。
	 *
	 * @return 这一回合收拾了几位死神
	 */
	XWCORE_API int32 ReapFallenGods(FXWWorld& World);

	// --- ⭐ 两种失去归属的城 ------------------------------------------------

	/** ⭐ 无主之城：人死完的空城，等着被占领 */
	XWCORE_API void GetUnclaimedCities(const FXWWorld& World,
		TArray<FCityHandle>& OutCities);

	/** ⭐ 无信仰之城：神死了，人还在，等着一位新神 */
	XWCORE_API void GetFaithlessCities(const FXWWorld& World,
		TArray<FCityHandle>& OutCities);

	/**
	 * ⭐⭐ 有人走进无主之城 → 城易主（2026-09-05 用户定：「有人走进去就归他」）。
	 *
	 * ```
	 * ⭐ 有文明的人走进去    →  城**归那个文明**
	 * ⭐⭐ 无归属的人走进去  →  城从**无主**变成**无信仰** —— 有人了，缺神
	 * ```
	 *
	 * ⚠️ 第二条是我从用户那句「其他文明**其他人**」推的 ——
	 *    ⭐ 它正好把两种城串成一条链：空城 → 有人无神 → 找到神 → 新文明。
	 *
	 * ⏳ 军事占领（打进去）🔗 M7。
	 *
	 * @return 这一回合有几座城易主
	 */
	XWCORE_API int32 TickOccupation(FXWWorld& World);

	// --- ⭐ 生 -------------------------------------------------------------

	// ⚠️⚠️ XY-7（2026-09-21）删掉了 `FoundFromFaithlessCity` 与 `FoundInWildland`。
	//    ⭐ 用户定：文明**只有**「呓语信徒 → 附近找合适的地方建城」这一条路。

	/**
	 * ⭐⭐ 给一个城址打分（XY-7）。条目与权重照抄文明6，⚠️ **计算口径本作自定**：
	 *
	 * ```
	 * 区域产出   半径 3 内逐格基础产出 × 权重之和
	 * 内环产出   半径 1 内同上（⚠️ 与区域那一项**重复计入**内环，是有意的 —— 两项在原表里就是分开的）
	 * 淡水       临河或邻湖（与建城加住房同一个判定）
	 * 临海       邻格有海岸（同上）
	 * 新资源     半径 3 内**未被任何城占有**的资源格，每处
	 * 资源类别   半径 3 内安抚物 / 战略资源，每处
	 * 冰         半径 3 内每格
	 * ```
	 */
	XWCORE_API float ScoreCitySite(int32 Site, const FXWWorld& World);

	/**
	 * 同上，但按一个文明的认知看（AI 第 d3 步）：只算它见过的格，地形取认知地图，资源只算它认得出的；
	 * 没见过的格不计分。已有文明的人出去建新城时选址用
	 */
	XWCORE_API float ScoreCitySiteSeenBy(int32 Site, const FXWWorld& World, FCivilizationHandle Viewer);

	/**
	 * ⭐⭐ 给一位开国者挑城址（XY-7）。
	 *
	 * ```
	 * 范围   离他自己 ≤ FounderSearchRadius（2.0 落地 B1-11；原来以神的投影为中心）
	 * 合法   `FCityRegistry::IsValidCitySite` —— ⭐ 与建城**同一个**判定
	 *        （陆地、非山、未被占、离任何城中心 ≥ 4）
	 * 取     分最高的；平手取离他近的；再平手取下标小的
	 * 可达   ⚠️ 从高分往下试，第一个**走得到**的（岛上的高分城址对他没用）
	 * ```
	 *
	 * @return 城址；⚠️ `INDEX_NONE` = 范围里没有合法且走得到的格子
	 */
	/** @param bSkipOccupied 跳过有人站着的格（只在等外人让出城址超时后用） */
	XWCORE_API int32 ChooseFounderSite(FPersonHandle Founder, FXWWorld& World, bool bSkipOccupied = false);

	/**
	 * ⭐⭐⭐ 一回合的开国者结算（XY-7）—— ⭐ **文明唯一的诞生路径**。
	 *
	 * ```
	 * ① 已有开国者：站到城址上 → 建城，文明诞生（首都与文明同名，用户定）
	 *              城址失效了   → 重选
	 * ② 某位神没文明、也没开国者 → 从他没入籍的信徒里挑信仰度最高的当开国者，选城址（灭国重建，B1-14）
	 * ```
	 *
	 * 开国者每年朝城址走一段（营地 2.0 落地 B1-11 删了，走路挪到这里）。
	 *
	 * @return 这一回合诞生了几个文明
	 */
	XWCORE_API int32 TickFounders(FXWWorld& World);

	/**
	 * 亚当生始祖（2.0 落地 B1-11、B1-14，世界构造第五节、第十三节第 6 条）：真开局里每年看一遍，
	 * 一位旧日（没陨落、不是犹格）没有文明、也没有一个活着的没入籍的信徒，亚当就为他生一位始祖：
	 * 出生池先用、信这位旧日、记亚当为父，撒在离已有的城与始祖远、他偏爱的地形多的地方，自己就近选址、走过去建城。
	 * 第一年六位旧日各一位；之后只在灭国、信徒死光时补（亚当救出以后也照样生）。直开局（没有亚当）不生。
	 * @return 这一年生了几位
	 */
	XWCORE_API int32 TickHumanEmergence(FXWWorld& World);


	/**
	 * ⭐⭐ 一回合的结算。⚠️ 顺序是有讲究的：
	 *
	 * ```
	 * ① 收拾死神      → ⭐ 产出无信仰之城 + 无归属的人
	 * ② 清理空文明    → ⭐ 产出无主之城
	 * ③ 占领          → ⭐ 空城被人走进去
	 * ④ 亚当生人      → ⭐ 补充无归属的人
	 * ⑤ 诞生新文明    → ⭐ 消化上面所有产物
	 * ```
	 *
	 * ⚠️ ⑤ 放最后：这一回合刚变成无归属的人、刚空出来的神，
	 *    ⭐ 正是这一回合新文明的种子。
	 *
	 * @return 这一回合诞生了几个新文明
	 */
	XWCORE_API int32 TickCivilizationBirth(FXWWorld& World);
}
