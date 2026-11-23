// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/ItemTypes.h"
#include "Entity/GodTypes.h"
#include "Entity/AttributeTypes.h"
#include "Entity/SequenceTable.h"
#include "World/SequenceParams.h"

class FXWWorld;
struct FSequencePromotionDef;
struct FItemInstance;

/**
 * ============================================================================
 * 序列晋升 · 神挑与容纳 · 侍奉与凝聚
 * ============================================================================
 *
 * | 升到 | 怎么升 |
 * | --- | --- |
 * | 信徒、司祭、主教、天使 | 吃理性之叶（安抚物）晋升：`CanPromote` / `Promote`；每阶另考什么看序列表 `PromoteNeed`，件数与品级看 `SequencePromotion.csv` |
 * | 准神 | 本途径的神每年挑一位天使（`TickGodPick`），被挑中的办容纳仪式（`CanContain` / `TryContain`） |
 *
 * 名额按途径数（本阶及以上合计），不按文明数。
 * 升主教时选一条本途径的神赐术式、受封于主信的神；升天使时绑一座本途径的构筑神迹、长出异化（`XWMutation`）；
 * 主教以上改信别的神就掉回司祭。
 * ============================================================================
 */

/** 晋升不成的原因：每一条都要说得出人话 */
enum class EBreakthroughResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NoPathway,
	AtMaxRank,
	NotEnoughDivinity,  // 体内神性不够
	NotEnoughReason,    // 理性不够
	QuotaFull,          // 这条途径的这一级名额满了
	NotOpenYet,         // 这一阶不走这条路（准神走容纳仪式），或晋升表里没有这一阶
	NoFaith,            // 没有主信的神（晋升信徒要有信仰）
	NotAtShrine,        // 人不是本国这座城的市民
	WrongAppeasementCount,
	BadAppeasement,     // 不是本文明首都库里的安抚物，或重复
	WrongAppeasementTier,
	WrongAppeasementKind,
	PromotionFailed,    // 完美晋升掷失败：安抚物没了（理性还给犹格）、神性照扣、人不升
	WrongGodSkill,      // 没选神赐术式，或选的不是本途径的
	NotServed,          // 侍奉不够：在带「侍奉」标签的楼里工作的累计回合不到序列表写的数（司祭）
	NotGazed,           // 没被主信的神注视过（主教）
	GazerNotBelieved,   // 被别的神注视过，但主信的不是那位：要先改信（主教）
	GodSkillTaken,      // 这条神赐已经有人持有（同途径的主教及以上一人一条）
	NoWonder,           // 本国没有本途径、没人绑的构筑神迹（天使）
	RiteNotOpen,        // 本国还没结这一阶的果实，晋升仪式没开放
	NotChosen,          // 准神：没被本途径的神挑中

	Num
};

XWCORE_API const TCHAR* GetBreakthroughResultName(EBreakthroughResult Result);

namespace XWSequence
{
	/** 这条途径上本阶及以上有几个人（按途径数，不按文明；神不算） */
	XWCORE_API int32 CountRankOnPathway(const FXWWorld& World, FName Pathway,
		ESequenceRank Rank);

	/** 这条途径的这一级还有没有名额 */
	XWCORE_API bool HasQuotaOnPathway(const FXWWorld& World, FName Pathway,
		ESequenceRank Rank);

	

	

	/** 途径的主属性：占比最高的 PrimaryAttributeCount 个（一样高按属性序） */
	XWCORE_API void GetPathwayPrimaryAttributes(FName Pathway, TArray<EAttribute>& Out);

	/** 这种安抚物配不配这条途径晋升（按标签，C0-12）：它的首项属性是途径主属性之一 */
	XWCORE_API bool FitsPathway(FName Pathway, FName AppeasementKind);
	/** 这件安抚物能不能用来晋升这一阶：品级不低于配方要的；配方不看属性时任何种类都行，否则首项属性要是途径的主属性 */
	XWCORE_API bool FitsPromotion(FName Pathway, const FSequencePromotionDef& Cost, const FItemInstance& Item);

	/** 侍奉了多少回合：对每位神的「侍奉」计数加起来（关系网络：人 → 神，在带「侍奉」标签的楼里工作时按当时主信的神每回合 +1） */
	XWCORE_API int32 GetServedTurns(const FXWWorld& World, FPersonHandle Person);

	/** 每回合：在带「侍奉」标签的楼里工作的人对自己主信的神侍奉 +1（没有主信的不计）；首都有这种楼的王也 +1 */
	XWCORE_API void TickServe(FXWWorld& World);

	/** 这个人这回合凝聚多快（还没扣花费、还没管上限）：祈祷 + 岗位（侍奉 / 修行取高）+ 城里的神性浓度 + 人的效果 `DivinityCondense`，再乘人的效果 `DivinityCondensePct` */
	XWCORE_API float GetCondenseRate(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 每回合凝聚：每个人的神性上限往上提 `GetCondenseRate`，最多到 `GetCondenseLimit`（这一阶的凝聚天花板与理性容量取小）；
	 * 每涨 1 点从他那座城的库（在地图上的看出发的城，首都 = 国库）扣 `CondenseCost` 点神性，库里不够就只涨付得起的（凝聚花国库，恢复不花）；
	 * 没有本国城的人不凝聚；准神不凝聚（他的神性就是国库）
	 */
	XWCORE_API void TickCondense(FXWWorld& World);

	/** 受封于哪位神（主教起绑定；关系网络「受封」身份，排他）；没有返回空 */
	XWCORE_API FGodHandle GetOrdainedGod(const FXWWorld& World, FPersonHandle Person);

	/** 规则 AI 替他挑一条神赐（按四维）：本途径 9 条（含领域）里没人持有的，按这条吃的属性（内层指令也数，伤害攻击吃力量、策略吃智力）取他的有效值最高的；什么都不吃的按四维平均；一样按弹窗顺序；术式被封的不挑 */
	XWCORE_API FName PickGodSkillFor(const FXWWorld& World, FPersonHandle Person, FName Pathway);

	/**
	 * 谁持有这条神赐（神赐一人一条）：活着的、序列主教及以上、槽里有这一条的人；没有返回空。
	 * 每条途径主教及以上合计 9 人、神赐正好 9 条，所以总有空着的；持有人死了或改信掉回司祭（卸下神赐）就空出来
	 */
	XWCORE_API FPersonHandle GetGodSkillHolder(const FXWWorld& World, FName GodSkill);

	/** 绑着这座构筑神迹的天使（活着、序列天使及以上）；没有返回空（一名天使对应一座） */
	XWCORE_API FPersonHandle GetWonderAngel(const FXWWorld& World, FName Wonder);

	/** 这座城里一座本途径、没有天使绑着的构筑神迹（表序第一座）；没有返回 NAME_None */
	XWCORE_API FName FreeWonderIn(const FXWWorld& World, FCityHandle City, FName Pathway);
	/** 这一国（任何一座城）本途径、没人绑的构筑神迹，表序第一座；没有返回 None（天使晋升要它） */
	XWCORE_API FName FreeWonderOfCiv(const FXWWorld& World, FCivilizationHandle Civ, FName Pathway);

	/**
	 * 吃安抚物晋升能不能做：信徒到天使走这条；准神走神挑与容纳仪式（报 NotOpenYet）。
	 *   果实     本国结了这一阶的果实，晋升仪式才开放
	 *   在哪     人是本国这座城的市民
	 *   考什么   序列表 PromoteNeed：信徒 有主信的神 · 司祭 侍奉够回合 · 主教 被主信的神注视过 · 天使 本国有本途径、没人绑的构筑神迹
	 *   吃什么   自己身上带的或首都国库的安抚物，件数与品级看 `SequencePromotion.csv`；按标签：首项属性是本途径的主属性（表里不看属性的除外），种类各不相同；
	 *            品级不低于表里写的，高于的算完美晋升（最多 `OvertierMaxPieces` 件）
	 *   两道闸   理性容量 + 这几件凝固的理性（再加身上稳定的理性之叶）≥ 门槛；持有神性 ≥ 门槛；名额
	 *   神赐术式 主教时选：传了就要是本途径的、没人持有的；传空时这一项不查（真晋升 `Promote` 时主教必须选）
	 */
	XWCORE_API EBreakthroughResult CanPromote(const FXWWorld& World, FPersonHandle Person, FCityHandle City,
		FName GodSkill, const TArray<FItemHandle>& Appeasements);

	/** 这几件里有几件比配方高一档（完美晋升） */
	XWCORE_API int32 CountPromotionOvertier(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements);

	/** 成功率：1 − 每件降的 × 高一档件数；全是配方品级 = 1（必成，不掷） */
	XWCORE_API float GetPromotionChance(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements);

	/** 吃这几件成功后会给多少四维（原始值，按 EAttribute 下标，已乘完美晋升加成；加到人身上时 × 成长） */
	XWCORE_API void GetPromotionBonus(const FXWWorld& World, FPersonHandle Person, const TArray<FItemHandle>& Appeasements,
		float OutRaw[static_cast<int32>(EAttribute::Num)]);

	/**
	 * 吃安抚物晋升：凝固的理性转进理性容量（守恒）、安抚物销毁、照常晋升（扣一半门槛神性、改级）、
	 * 再按 `GetPromotionBonus` 加四维（走 `AddBonus`，乘成长）。
	 * 有高一档的（完美晋升）先按 `GetPromotionChance` 掷：失败 → 安抚物销毁（理性还给犹格）、神性照扣，返回 `PromotionFailed`。
	 */
	XWCORE_API EBreakthroughResult Promote(FXWWorld& World, FPersonHandle Person, FCityHandle City,
		FName GodSkill, const TArray<FItemHandle>& Appeasements);

	/**
	 * 神挑：每年每位没陨落的神（不含犹格：门之钥的准神只有主角）在本途径的天使里
	 * 挑被它注视最深的那位（关系网络里「注视度」最高，同样高按登记序），写进关系网络「被挑中」（神 → 人，一位神一个）；
	 * 这条途径的准神名额满了就不挑。挑完试一次容纳仪式（`TryContain`）
	 */
	XWCORE_API void TickGodPick(FXWWorld& World);

	/** 这位神现在挑中的人（没有 → 空） */
	XWCORE_API FPersonHandle GetChosenOf(const FXWWorld& World, FGodHandle God);

	/**
	 * 容纳仪式能不能办：他是天使、被本途径的神挑中、本国结了准神的果实、名额没满、
	 * 身上带的或首都国库里有晋升表天使那一行要的安抚物（神话 2 件，种类不同）。OutLeaves 填要吃的那几件（按道具登记序挑）
	 */
	XWCORE_API EBreakthroughResult CanContain(const FXWWorld& World, FPersonHandle Person, TArray<FItemHandle>* OutLeaves = nullptr);

	/** 办容纳仪式：吃掉那几件（凝固的理性转进理性容量，守恒）、升准神；称号是途径的特质名（人物词条现算显示） */
	XWCORE_API EBreakthroughResult TryContain(FXWWorld& World, FPersonHandle Person);

	

	/** 每回合结算神话形态的代价：开着形态的人烧理性回犹格的池子，烧光自动收起 */
	XWCORE_API void TickMythicForms(FXWWorld& World);

	

	

	

	

	/** 晋升面板的一项（人物面板「晋升」块；只读，判断照 CanPromote 同一套） */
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

	/**
	 * 这个人实际走的是哪条途径：① 单独指派的（`FPerson::AssignedPathway`）② 他自己主信的神 ③ 他文明的主神（他谁也不信时兜底）。
	 *
	 * ⚠️ 要问途径就用这个函数，别去读 `FPerson::AssignedPathway`：那个字段绝大多数时候是空的，直接读会把几乎所有人读成「没有途径」，
	 *    而且不会报错，看起来只是某条玩法「没触发」。
	 * 做成推导而不是出生时写死：人改信、文明换神时途径自动跟着变，不用写同步代码，也就没有「忘了同步」这种 bug。
	 *
	 * @return 途径 id；谁也不信、文明也没有主神的人返回 `NAME_None`（合法状态）
	 */
	XWCORE_API FName GetPathwayOf(const FXWWorld& World, FPersonHandle Person);
}
