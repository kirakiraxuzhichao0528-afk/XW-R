// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/CivBirthParams.h"

class FXWWorld;

/**
 * ============================================================================
 * 文明的生与灭
 * ============================================================================
 *
 * 循环：
 *
 * ```
 * 文明灭亡  →  神失去信徒，进入无主  →  诞生新文明重新信仰它
 * ```
 *
 * 【两种失去归属的城】
 *
 *   分界线：「主」= 人，「信仰」= 神。
 *
 * ```
 * 人死完  →  文明覆灭，城不灭  →  无主之城（空城）
 *            神没人信了，在天空游荡，等新的人来信仰
 *            出路：被别的文明 / 别的人占领
 *
 * 神死了  →  文明覆灭，人不死，城不灭  →  无信仰之城
 *            人变成无归属的人，还在那儿
 *            出路：找一位新的神信仰 → 成为新文明
 * ```
 *
 *   两件事分开判：解散只看人死完没有，有城也解散，否则一座无主之城都产生不出来。
 *
 * 【新文明要一位无主之神】
 *
 *   文明与神是 1:1 绑定 —— 没有神的文明不是这个世界里的文明。
 *   于是「场上有多少无主之神」就是新文明的供给量：
 *      一位神都不空着的时候，世界不会再多出文明来。
 *
 *   这条约束顺带解释了外神为什么值得放进来 ——
 *      多一位神就是多一个未来文明的位置。
 *
 * 【人从哪来：亚当】（世界观文档 四）
 *
 *   > 「亚当通过自我交合，将理性再度分化，诞生了人类。」
 *
 *   真开局里地球上什么都没有，只有犹格与亚当。
 *      人类由亚当一点点生出来，在第一位外神被信仰之前，
 *      他们只是无归属的人 —— 不建城、不成文明。
 * ============================================================================
 */


/** 新文明是从哪种种子里长出来的 —— 面板要分得清 */
enum class ECivBirthSeed : uint8
{
	/** 无主之地：一群无归属的人信了一位神，在没人要的地方建了城 */
	Wildland = 0,

	Num
};

XWCORE_API const TCHAR* GetCivBirthSeedName(ECivBirthSeed Seed);


/** 一次诞生的结果 —— 把是谁、在哪、信谁都带出来 */
struct FCivBirthResult
{
	FCivilizationHandle Civilization;
	FGodHandle God;
	FCityHandle City;
	ECivBirthSeed Seed = ECivBirthSeed::Wildland;

	/** 收编了几个无归属的人 */
	int32 Recruited = 0;

	bool IsValid() const { return Civilization.IsSet(); }
};


namespace XWCivBirth
{

	// --- 灭 -----------------------------------------------------------

	/**
	 * 这个文明的人死完了没有（解散判据）。
	 *
	 * 不看有没有城：有城也算，否则一座无主之城都产生不出来。
	 */
	XWCORE_API bool IsCivilizationDefunct(FCivilizationHandle Civ, const FXWWorld& World);

	/**
	 * 人死完 → 文明覆灭，城变无主之城。
	 *
	 * ```
	 * ① 它的神 → 无主（神本身不删，它在天空游荡等新信徒）
	 * ② 它的城 → 无主之城（城也不删 —— 「人死完文明覆灭城不灭」）
	 * ③ 它的人 → 本来就没有了
	 * ```
	 */
	XWCORE_API bool DisbandCivilization(FCivilizationHandle Civ, FXWWorld& World);

	/**
	 * 神死了 → 文明覆灭，但人不死。
	 *
	 * ```
	 * ① 它的人 → 变成无归属的人（不是死掉）
	 * ② 它的城 → 无信仰之城 —— 有人，没神，在等新的神
	 * ③ 文明   → 删掉（那只是个壳）
	 * ```
	 *
	 * 用每回合扫一遍而不是在陨落处挂回调：神变 `Fallen` 的地方
	 *    有两处（神性降到 0、神战消灭），以后可能更多 ——
	 *    漏挂一处的症状是"有个文明在信一位死神"，而那不报错。
	 *
	 * 神死时人全都活着。
	 *
	 * @return 这一回合收拾了几位死神
	 */
	XWCORE_API int32 ReapFallenGods(FXWWorld& World);

	// --- 两种失去归属的城 ------------------------------------------------

	/** 无主之城：人死完的空城，等着被占领 */
	XWCORE_API void GetUnclaimedCities(const FXWWorld& World,
		TArray<FCityHandle>& OutCities);

	/** 无信仰之城：神死了，人还在，等着一位新神 */
	XWCORE_API void GetFaithlessCities(const FXWWorld& World,
		TArray<FCityHandle>& OutCities);

	/**
	 * 有人走进无主之城 → 城易主（有人走进去就归他）。
	 *
	 * ```
	 * 有文明的人走进去    →  城归那个文明
	 * 无归属的人走进去    →  城从无主变成无信仰 —— 有人了，缺神
	 * ```
	 *
	 * 第二条把两种城串成一条链：空城 → 有人无神 → 找到神 → 新文明。
	 *
	 * 不含军事占领（打进去）。
	 *
	 * @return 这一回合有几座城易主
	 */
	XWCORE_API int32 TickOccupation(FXWWorld& World);

	// --- 生 -------------------------------------------------------------

	// 文明只有「亚当生的始祖走到附近合适的地方建城」这一条路。

	/**
	 * 给一个城址打分。条目与权重照抄文明6，计算口径本作自定：
	 *
	 * ```
	 * 区域产出   半径 3 内逐格基础产出 × 权重之和
	 * 内环产出   半径 1 内同上（与区域那一项重复计入内环，是有意的 —— 两项在原表里就是分开的）
	 * 淡水       临河或邻湖（与建城加住房同一个判定）
	 * 临海       邻格有海岸（同上）
	 * 新资源     半径 3 内未被任何城占有的资源格，每处
	 * 资源类别   半径 3 内安抚物 / 战略资源，每处
	 * 冰         半径 3 内每格
	 * ```
	 */
	XWCORE_API float ScoreCitySite(int32 Site, const FXWWorld& World);

	/**
	 * 同上，但按一个文明的认知看：只算它见过的格，地形取认知地图，资源只算它认得出的；
	 * 没见过的格不计分。已有文明的人出去建新城时选址用
	 */
	XWCORE_API float ScoreCitySiteSeenBy(int32 Site, const FXWWorld& World, FCivilizationHandle Viewer);

	/**
	 * 给一位开国者挑城址。
	 *
	 * ```
	 * 范围   离他自己 ≤ FounderSearchRadius
	 * 合法   `FCityRegistry::IsValidCitySite` —— 与建城同一个判定
	 *        （陆地、非山、未被占、离任何城中心 ≥ 4）
	 * 取     分最高的；平手取离他近的；再平手取下标小的
	 * 可达   从高分往下试，第一个走得到的（岛上的高分城址对他没用）
	 * ```
	 *
	 * @return 城址；`INDEX_NONE` = 范围里没有合法且走得到的格子
	 */
	/** @param bSkipOccupied 跳过有人站着的格（只在等外人让出城址超时后用） */
	XWCORE_API int32 ChooseFounderSite(FPersonHandle Founder, FXWWorld& World, bool bSkipOccupied = false);

	/**
	 * 一回合的开国者结算 —— 文明唯一的诞生路径。
	 *
	 * ```
	 * ① 已有开国者：站到城址上 → 建城，文明诞生（首都与文明同名）
	 *              城址失效了   → 重选
	 * ② 某位神没文明、也没开国者 → 从他没入籍的信徒里挑信仰度最高的当开国者，选城址（灭国重建）
	 * ```
	 *
	 * 开国者每年朝城址走一段。
	 *
	 * @return 这一回合诞生了几个文明
	 */
	XWCORE_API int32 TickFounders(FXWWorld& World);

	/**
	 * 亚当生始祖（世界构造第五节、第十三节第 6 条）：真开局里每年看一遍，
	 * 一位旧日（没陨落、不是犹格）没有文明、也没有一个活着的没入籍的信徒，亚当就为他生一位始祖：
	 * 出生池先用、信这位旧日、记亚当为父，撒在离已有的城与始祖远、他偏爱的地形多的地方，自己就近选址、走过去建城。
	 * 第一年六位旧日各一位；之后只在灭国、信徒死光时补（亚当救出以后也照样生）。直开局（没有亚当）不生。
	 * @return 这一年生了几位
	 */
	XWCORE_API int32 TickHumanEmergence(FXWWorld& World);


	/**
	 * 一回合的结算。⚠️ 顺序是有讲究的，改了顺序就变结果：
	 *
	 * ```
	 * ① 收拾死神      → 产出无信仰之城 + 无归属的人
	 * ② 清理空文明    → 产出无主之城
	 * ③ 占领          → 空城被人走进去
	 * ④ 亚当生人      → 补充无归属的人
	 * ⑤ 诞生新文明    → 消化上面所有产物
	 * ```
	 *
	 * ⑤ 放最后：这一回合刚变成无归属的人、刚空出来的神，
	 *    正是这一回合新文明的种子。
	 *
	 * @return 这一回合诞生了几个新文明
	 */
	XWCORE_API int32 TickCivilizationBirth(FXWWorld& World);

	/**
	 * 建城。三个同文明的人站在同一格即可 —— 不消耗任何人。
	 * @return 新城句柄；条件不满足时无效
	 */
	/**
	 * @param Founder 建这座城的那个人 —— 他就是第一任城主（Q-064）。
	 *   第一位建立文明和城市的那个信徒就是城主，
	 *   后续的城则是被指定为开拓者的那个单位。
	 *   留空是允许的（测试与占位路径会这么用），那样城一建起来就是空缺。
	 */
	XWCORE_API FCityHandle FoundCityAt(FXWWorld& World, int32 TileIndex, FCivilizationHandle Civ,
		const FString& CityName, FPersonHandle Founder = FPersonHandle());
}
