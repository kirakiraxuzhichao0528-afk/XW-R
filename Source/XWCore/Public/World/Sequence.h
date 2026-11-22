// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/ItemTypes.h"
#include "Entity/GodTypes.h"
#include "Entity/AttributeTypes.h"

class FXWWorld;
struct FSequencePromotionDef;
struct FItemInstance;

/**
 * ============================================================================
 * 序列晋升 · 突破 · 圣徒（L5-1，M6.5）
 * ============================================================================
 *
 * ⚠️⚠️ **第九个休眠件**：`ESequenceRank` 与名额表 **M1 就写好了**，
 *    但 `FPerson::Rank` **从来没被改过** —— 所有人恒为凡人，
 *    ⭐ `PromotePerson` 至今**只被测试调过**。
 *    整把尺子立在那儿快六个里程碑，**没有一个人往上爬过一格**。
 *
 * 【⭐ M6.3-3 已经把地基铺到门口】
 *
 * ```
 * 养成进度 → 在特色区域**沐浴神恩** → `CanBreakThrough()` 说够了
 *                                   → ⭐ **推门的那只手就是这里**
 * ```
 *
 * 【⭐⭐ 三次形态跃迁】（2026-09-04 用户补）
 *
 *     圣徒      ⚠️ **外形异化** + 由外形长出的**神赐天赋** —— 彻底脱离凡人
 *     天使      ⭐ **重归人类外表** + 翼 —— 可以飞行
 *     准神  ⭐⭐ 六翼 + **神话生物形态**（半神）
 *
 *   ⭐ 真正的断层在**圣徒**：初/中/高阶与凡人差距还没那么大。
 *
 * 【⭐⭐ 转途径 = 一次对别人的攻击】（2026-09-04 用户更正）
 *
 *   ⚠️ 我原先写成「在献祭窗口里转」—— 错了。用户定的是：
 *
 * ```
 * 沐浴神恩时 + 献祭一个「目标途径 × 同序列等级」的人 → 转过去
 * ```
 *
 *   ⭐ 代价是**具体的、有主的**：要转去黄衣，就得杀一个黄衣的同阶者，
 *      ⚠️ 而同阶者本来就稀缺（圣徒 4 / 天使 2 / 准神 1）。
 *   ⭐⭐ 于是转途径**不是一次自我修行，是一次对别人的攻击**。
 * ============================================================================
 */

/** 突破失败的原因 —— ⭐ 每一条都要说得出人话 */
enum class EBreakthroughResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NoPathway,
	AtMaxRank,
	NotEnoughDivinity,  // ⚠️ 体内神性不够
	NotEnoughReason,    // ⚠️ 理性不够
	QuotaFull,          // ⚠️ 这条途径的这一级名额满了
	NotOpenYet,         // 这一阶的晋升还没开放（配方表里没有；远古只有凡人 → 初阶）
	NoFaith,            // 没有主信的神（晋升信徒要有信仰；重做落地 3c-2c）
	NotAtShrine,        // 人不是这座城的市民，也不在祭坛所在区域的格上
	WrongAppeasementCount,
	BadAppeasement,     // 不是本文明首都库里的安抚物，或重复
	WrongAppeasementTier,
	WrongAppeasementKind,
	PromotionFailed,    // 完美晋升掷失败：安抚物没了（理性还给犹格）、神性照扣、人不升
	WrongGodSkill,      // 没选神赐术式，或选的不是本途径的（ER-6-11g c1）
	NotServed,          // 侍奉不够：在圣地当专家的累计回合不到序列表写的数（司祭，3c-2c）
	NotGazed,           // 没被主信的神注视过（主教，3c-2c）
	GazerNotBelieved,   // 被别的神注视过，但主信的不是那位：要先改信（主教，3c-2c）
	GodSkillTaken,      // 这条神赐已经有人持有（同途径的主教及以上一人一条，第 5 步 5j 用户定）
	NoWonder,           // 这座城没有本途径、没人绑的构筑神迹（天使，第 6 步 6c）
	RiteNotOpen,        // 本国还没结这一阶的果实，晋升仪式没开放（2.0 落地 B6-5）
	NotChosen,          // 准神：没被本途径的神挑中（2.0 落地 B6-7）

	Num
};

XWCORE_API const TCHAR* GetBreakthroughResultName(EBreakthroughResult Result);

/** 序列晋升的可调参数。⏳ 全是占位数值 */
struct FSequenceParams
{
	// --- ⭐⭐ 晋升门槛（2026-09-19 重做，战斗与途径系统阶段 1）-------------
	//
	//   ⭐ 门槛表在 `Entity/SequenceTable.h` 的 `GetDivinityThreshold()`。
	//
	//   ⭐⭐ 一张表两个用途：**晋升门槛 = 上一级的持有上限**，
	//      ⚠️ 于是「装满了才换得起更大的盒子」是结构保证的，不靠两处数字对齐。
	//
	//   阶梯、名额、寿命等已收进序列表 `Sequences.csv`（`XWSequenceTable`）。

	/**
	 * ⭐⭐ 晋升时**消耗掉**本级门槛的多少（⏳ 占位 0.5）。
	 *
	 * > 用户 2026-09-19 定：晋升「**消耗一部分**」神性。
	 *
	 * ⚠️⚠️ 神性 = **当前兵力**（战斗系统照搬率土之滨），
	 *    ⭐ 所以这个数直接决定**刚晋升的人有多虚弱**：
	 *
	 *   ```
	 *   初阶   持有 100 → 扣 50   → 剩 50，上限抬到 300
	 *   中阶   持有 300 → 扣 150  → 剩 150，上限抬到 600
	 *   ```
	 *
	 * ⭐ 调大 → 晋升后的虚弱期更长；⚠️ 调到 1.0 就是"晋升即空壳"（用户否掉了那个）。
	 */
	float PromotionDivinityCostRatio = 0.5f;

	// --- ⭐⭐ 准神的神话生物形态（M6.5，用户定：可切换 + 有代价）------

	/**
	 * ⚠️ 展开神话形态每回合烧掉多少**他自己的理性**（⏳ 占位）。
	 *
	 * ⚠️⚠️ 烧掉的理性**回犹格的池子**，不是凭空消失 ——
	 *    ⭐ 理性守恒没有例外（这条已经栽过一次：神的开局理性曾是凭空写的）。
	 *
	 * ⭐ 于是半神形态是一台**同时烧两样东西**的机器：
	 *    烧响动（全世界一起承担）+ 烧他自己的理性（理性一空就撑不住神性了）。
	 */
	float MythicFormReasonPerTurn = 4.0f;
};

/** 晋升吃安抚物给的四维（ER-6-11g a，数值在 `Params.csv` 的 Promotion 段；规则见资源表 §三） */
struct FPromotionParams
{
	/** 吃一件安抚物给它四维排序的前几项：普通 | 优秀 | 无暇 | 完美 | 传说 | 神话 */
	float TierCoverage[6];
	/** 安抚物各品级凝固的理性：普通 | 优秀 | 无暇 | 完美 | 传说 | 神话（第一版落地 L9c-E1 从 AppeasementRoll.cpp 挪来） */
	float TierStoredReason[6] = { 10.0f, 20.0f, 40.0f, 80.0f, 160.0f, 320.0f };

	/** 首项给多少（原始值，加到人身上时 × 成长） */
	float TierHeadBonus[6];

	/** 其余每项给多少（原始值） */
	float TierOtherBonus[6];

	/** 完美晋升：每件高一档的安抚物让成功率降多少 */
	float OvertierFailPerPiece;

	/** 完美晋升成功：每件高一档的让这次的全部四维加值多乘多少 */
	float OvertierBonusPerPiece;

	/** 高一档的最多几件 */
	int32 OvertierMaxPieces;
};

namespace XWSequence
{
	/** ⭐ 这条途径上有几个这一级的人 —— ⚠️ **按途径数，不是按文明**（用户定） */
	XWCORE_API int32 CountRankOnPathway(const FXWWorld& World, FName Pathway,
		ESequenceRank Rank);

	/** ⭐ 这条途径的这一级还有没有名额 */
	XWCORE_API bool HasQuotaOnPathway(const FXWWorld& World, FName Pathway,
		ESequenceRank Rank);

	

	

	/** 途径的主属性：占比最高的 PrimaryAttributeCount 个（一样高按属性序） */
	XWCORE_API void GetPathwayPrimaryAttributes(FName Pathway, TArray<EAttribute>& Out);

	/** 这种安抚物配不配这条途径晋升（重做落地 3c，按标签 C0-12）：它的首项属性是途径主属性之一 */
	XWCORE_API bool FitsPathway(FName Pathway, FName AppeasementKind);
	/** 这件安抚物能不能用来晋升这一阶（第一版落地 L9c-1c / 1d）：品级不低于配方要的；配方不看属性时任何种类都行，否则首项属性要是途径的主属性 */
	XWCORE_API bool FitsPromotion(FName Pathway, const FSequencePromotionDef& Cost, const FItemInstance& Item);

	/** 侍奉了多少回合：对每位神的「侍奉」计数加起来（关系网络：人 → 神，在圣地当专家时按当时主信的神每回合 +1；3c-2c） */
	XWCORE_API int32 GetServedTurns(const FXWWorld& World, FPersonHandle Person);

	/** 每回合：圣地的专家对自己主信的神侍奉 +1（没有主信的不计） */
	XWCORE_API void TickServe(FXWWorld& World);

	/** 这个人这回合凝聚多快（还没扣花费、还没管上限）：祈祷 + 岗位（侍奉 / 修行取高）+ 城里的神性浓度（L9c 第三轮）+ 人的效果 `DivinityCondense`（第一版落地 L5a-3） */
	XWCORE_API float GetCondenseRate(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 每回合凝聚（第一版落地 L5a-3）：每个人的神性上限往上提 `GetCondenseRate`，最多到 `GetCondenseLimit`（这一阶的凝聚天花板与理性容量取小）；
	 * 每涨 1 点从他那座城的库（在地图上的看出发的城，首都 = 国库）扣 `CondenseCost` 点神性，库里不够就只涨付得起的（用户定：凝聚花国库，恢复不花）；没有城的人不凝聚
	 */
	XWCORE_API void TickCondense(FXWWorld& World);

	/** 受封于哪位神（主教起绑定；关系网络「受封」身份，排他）；没有返回空 */
	XWCORE_API FGodHandle GetOrdainedGod(const FXWWorld& World, FPersonHandle Person);

	/** 规则 AI 替他挑一条神赐（用户定乙：按四维）：本途径 9 条（含领域，4e-3）里，按这条吃的属性（内层指令也数，伤害攻击吃力量、策略吃智力；4e-3 用户定乙）取他的有效值最高的；什么都不吃的按四维平均；一样按弹窗顺序 */
	XWCORE_API FName PickGodSkillFor(const FXWWorld& World, FPersonHandle Person, FName Pathway);

	/**
	 * 谁持有这条神赐（第 5 步 5j 用户定：神赐一人一条）：活着的、序列主教及以上、槽里有这一条的人；没有返回空。
	 * 每条途径主教及以上合计 9 人、神赐正好 9 条，所以总有空着的；持有人死了或改信掉回司祭（卸下神赐）就空出来
	 */
	XWCORE_API FPersonHandle GetGodSkillHolder(const FXWWorld& World, FName GodSkill);

	/** 绑着这座构筑神迹的天使（活着、序列天使及以上）；没有返回空（第 6 步 6c：一名天使对应一座） */
	XWCORE_API FPersonHandle GetWonderAngel(const FXWWorld& World, FName Wonder);

	/** 这座城里一座本途径、没有天使绑着的构筑神迹（表序第一座）；没有返回 NAME_None（天使晋升要它，6c） */
	XWCORE_API FName FreeWonderIn(const FXWWorld& World, FCityHandle City, FName Pathway);
	/** 这一国（任何一座城）本途径、没人绑的构筑神迹，表序第一座；没有返回 None（天使晋升，用户 11-15 第 55 问甲） */
	XWCORE_API FName FreeWonderOfCiv(const FXWWorld& World, FCivilizationHandle Civ, FName Pathway);

	/**
	 * 吃安抚物晋升能不能做（重做落地 3c / 3c-2c）。现在开放到主教；天使、准神挂到第 6 步以后（报 NotOpenYet）。
	 *   在哪     人是本文明这座城的市民
	 *   考什么   序列表 PromoteNeed：信徒 有主信的神 · 司祭 侍奉够回合 · 主教 被主信的神注视过（3c-2c）
	 *   吃什么   本文明首都库里的安抚物，件数与品级看 `SequencePromotion.csv`；按标签：首项属性是本途径的主属性，种类各不相同；
	 *            品级正好，或高一档（完美晋升，最多 `OvertierMaxPieces` 件）
	 *   两道闸   理性容量 + 这几件凝固的理性 ≥ 门槛；持有神性 ≥ 门槛；名额
	 *   神赐术式 主教时选：传了就要是本途径的；传空时这一项不查（真晋升 `Promote` 时主教必须选）
	 */
	XWCORE_API EBreakthroughResult CanPromote(const FXWWorld& World, FPersonHandle Person, FCityHandle City,
		FName GodSkill, const TArray<FItemHandle>& Appeasements);

	/** 这几件里有几件比配方高一档（完美晋升） */
	XWCORE_API int32 CountPromotionOvertier(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements);

	/** 成功率：1 − 每件降的 × 高一档件数；全是配方品级 = 1（必成，不掷） */
	XWCORE_API float GetPromotionChance(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements);

	/** 吃这几件成功后会给多少四维（原始值，按 EAttribute 下标，已乘完美晋升加成；加到人身上时 × 成长） */
	XWCORE_API void GetPromotionBonus(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements,
		float OutRaw[(int32)EAttribute::Num]);

	/**
	 * 吃安抚物晋升：凝固的理性转进理性容量（守恒）、安抚物销毁、照常晋升（扣一半门槛神性、改级）、
	 * 再按 `GetPromotionBonus` 加四维（走 `AddBonus`，乘成长）。
	 * 有高一档的（完美晋升）先按 `GetPromotionChance` 掷：失败 → 安抚物销毁（理性还给犹格）、神性照扣，返回 `PromotionFailed`。
	 */
	XWCORE_API EBreakthroughResult Promote(FXWWorld& World, FPersonHandle Person, FCityHandle City,
		FName GodSkill, const TArray<FItemHandle>& Appeasements);

	/**
	 * 神挑（2.0 落地 B6-7，世界构造第十节第 6 条、第十五节第 6 条）：每年每位旧日（不含犹格：门之钥的准神只有主角）在本途径的天使里
	 * 挑被它注视最深的那位（关系网络里「注视度」最高，同样高按登记序），写进关系网络「被挑中」（神 → 人，一位神一个）；
	 * 这条途径的准神名额满了就不挑。挑完试一次容纳仪式（`TryContain`）
	 */
	XWCORE_API void TickGodPick(FXWWorld& World);

	/** 这位神现在挑中的人（没有 → 空） */
	XWCORE_API FPersonHandle GetChosenOf(const FXWWorld& World, FGodHandle God);

	/**
	 * 容纳仪式能不能办（2.0 落地 B6-7）：他是天使、被本途径的神挑中、本国结了准神的果实、名额没满、
	 * 身上带的或首都国库里有晋升表天使那一行要的安抚物（神话 2 件，种类不同）。OutLeaves 填要吃的那几件（按道具登记序挑）
	 */
	XWCORE_API EBreakthroughResult CanContain(const FXWWorld& World, FPersonHandle Person, TArray<FItemHandle>* OutLeaves = nullptr);

	/** 办容纳仪式：吃掉那几件（凝固的理性转进理性容量，守恒）、升准神；称号是途径的特质名（人物词条现算显示） */
	XWCORE_API EBreakthroughResult TryContain(FXWWorld& World, FPersonHandle Person);

	

	/** ⭐ 每回合结算神话形态的代价 */
	XWCORE_API void TickMythicForms(FXWWorld& World);

	

	

	

	

	/** 晋升面板的一项（C3 第 12 步人物面板「晋升」块；只读，判断照 CanPromote 同一套） */
	struct FPromotionGate
	{
		FName Id;               // Fruit · Faith · Serve · Gazed · Wonder · Divinity · Reason · Quota（理性之叶还差几件是人身上的需求，界面读 XWTastes::GetNeeds）
		bool bMet = false;
		int32 Missing = 0;      // Serve：还差几回合
		float Years = 0.0f;     // Divinity：再凝聚约几年（只是估计；凝聚不动时 −1）
		FGodHandle God;         // Gazed：主信的神
	};
	/** 下一阶要查的每一项满足没有、缺什么（人物面板用，不能在界面里重写 CanPromote）；返回下一阶，没有下一阶（天使以上、怪物）返回 Num */
	XWCORE_API ESequenceRank GetPromotionGates(const FXWWorld& World, FPersonHandle Person, TArray<FPromotionGate>& Out);

}
