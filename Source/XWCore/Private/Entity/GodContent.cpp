// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/GodTypes.h"

// ⚠️ 只为 `(uint8)EBattleEvent::X` —— ⭐ `FEffectOp::ListenEvent` 存 uint8，
//    是为了不让 `Entity/SkillOps.h` 反向依赖 `World/`。
#include "World/BattleEffects.h"

// ⭐ 状态定义表 —— ⚠️ 加载校验要拿它挡住表外的状态名
#include "Entity/StatusTable.h"

#include <initializer_list>


const TCHAR* GetGodStateName(EGodState State)
{
	switch (State)
	{
	case EGodState::Outer:  return TEXT("外神/旧日");
	case EGodState::Elder:  return TEXT("古神");
	case EGodState::Fallen: return TEXT("已陨落");
	default:                return TEXT("未知状态");
	}
}

FString GetTraitNameFor(FName Pathway, int32 Index)
{
	// ⭐⭐ 特质的名字 —— ⚠️ 它是这位神的**身份**，不是内容细节。
	//
	// ⚠️⚠️ 2026-09-20 **整张表换过**：原来是两字（梦寐 / 黄印 / 潮汐…），
	//    ⭐ 用户定新规矩「**长可以六个字八个字，是复合的**」，九条全部重取。
	//
	// ⭐⭐⭐ 特质名**同时就是准神的称号**（见 `GetSequenceTitle`）——
	//    ⚠️ 所以改这里等于改准神叫什么，不要当成一句风味文案随手动。
	//
	// ⭐ 每位神只有**一份**特质（用户改：2 → 1），所以 Index 正常总是 0。
	//    ⚠️ 留着编号只是为了将来某位神真的分出多份时不至于重名。
	//    ⭐⭐ 一份特质对一个准神名额（`GetSequenceQuota(AngelKing) == 1`）—— 自洽。
	struct FEntry { const TCHAR* Path; const TCHAR* Name; };
	static const FEntry Table[] = {
		// 犹格索托斯 —— 没有开头也没有尽头，万门共一枢
		{ TEXT("Path.Yog"),     TEXT("无始无终·万门同枢") },
		// 克苏鲁 —— 它睡着的时候，梦是真的
		{ TEXT("Path.Slumber"), TEXT("长眠不醒·万梦归真") },
		// 哈斯塔 —— 读过它名字的人会不停重复它
		{ TEXT("Path.Yellow"),  TEXT("读之不忘·印随言生") },
		// 达贡 —— 血里涨落着不属于自己的海
		{ TEXT("Path.Deep"),    TEXT("潮起不落·万血归海") },
		// 伊塔库亚 —— 走过的地方留不下脚印
		{ TEXT("Path.Wind"),    TEXT("行无踪迹·至处即终") },
		// 克图格亚 —— 熄灭之后仍然在烧
		{ TEXT("Path.Ember"),   TEXT("熄而不灭·烬中重燃") },
		// 察陶古亚 —— 停下来的那段时间不算时间
		{ TEXT("Path.Torpor"),  TEXT("蛰而不死·时不我行") },
		// 伊格 —— 舍掉一层自己才能往前
		{ TEXT("Path.Scale"),   TEXT("舍身不死·蜕尽还生") },
		// 格赫罗斯 —— 被它看着的东西会慢下来
		{ TEXT("Path.Gaze"),    TEXT("目及即止·视之成石") },
	};

	for (const FEntry& Entry : Table)
	{
		if (Pathway == FName(Entry.Path))
		{
			return Index == 0
				? FString(Entry.Name)
				: FString::Printf(TEXT("%s·其%d"), Entry.Name, Index + 1);
		}
	}

	// ⚠️ 表里没有的途径（将来新加的神）——
	//    ⭐ 退回一个**看得出是没配名字**的串，别静悄悄地给个漂亮名字。
	return FString::Printf(TEXT("⏳未命名特质(%s)"), *Pathway.ToString());
}

FString GetSequenceTitle(const FPathwayDef& Pathway, ESequenceRank Rank)
{
	// ⭐⭐ 称号 = **全局前缀/后缀 + 途径填的那三个字段**（途径模板 §1.1）。
	//
	//   ⚠️⚠️ 不要在内容表里把六个称号一个一个写死 ——
	//      ⭐ 那样「所有途径的天使阶都叫 X 天使」就变成了取名时的自觉，
	//         ⚠️ 而自觉迟早会漏。这里让它成为**结构保证**。
	switch (Rank)
	{
	case ESequenceRank::LowExtraordinary:
		return FString::Printf(TEXT("初阶%s"), *Pathway.PathwayWord);
	case ESequenceRank::MidExtraordinary:
		return FString::Printf(TEXT("中阶%s"), *Pathway.PathwayWord);
	case ESequenceRank::HighExtraordinary:
		return FString::Printf(TEXT("高阶%s"), *Pathway.PathwayWord);
	case ESequenceRank::Saint:
		return Pathway.SaintTitle;
	case ESequenceRank::Angel:
		return FString::Printf(TEXT("%s天使"), *Pathway.AngelWord);

	case ESequenceRank::AngelKing:
		// ⭐⭐⭐ 准神**没有固定称号** —— 它 = 所容纳特质的名字，因人而异。
		//    ⚠️ 一旦填成常量，「特质是你的形状」这条设定就退回成
		//       一张晋升门票。
		return GetTraitNameFor(Pathway.Id, 0);

	case ESequenceRank::Mortal: return TEXT("凡人");
	case ESequenceRank::God:    return Pathway.GodName;
	default:                    return FString();
	}
}

EGodState GetGodStateForTier(int32 Tier)
{
	// ⭐ 只有一条分界：**它成为古神了没有**。
	//    ⚠️ 细粒度全在九档上，状态这一层不再切中间态（用户 2026-09-04 更正）。
	return (Tier >= GetEraCount() - 1) ? EGodState::Elder : EGodState::Outer;
}

const TCHAR* GetGodPresenceName(EGodPresence Presence)
{
	switch (Presence)
	{
	case EGodPresence::Beyond:  return TEXT("场外");
	case EGodPresence::Star:    return TEXT("寄居天空");
	default:                    return TEXT("未知位置");
	}
}

const TCHAR* GetGodSpeechName(EGodSpeech Speech)
{
	switch (Speech)
	{
	case EGodSpeech::Roar:          return TEXT("嘶吼");
	case EGodSpeech::Glyphs:        return TEXT("字符般的话语");
	case EGodSpeech::Words:         return TEXT("几个单词");
	case EGodSpeech::ShortSentence: return TEXT("短句");
	case EGodSpeech::Conversation:  return TEXT("像正常人类");
	default:                        return TEXT("未知");
	}
}

EGodSpeech GetGodSpeechForTier(int32 Tier)
{
	// ⭐⭐ 「神的理性程度 = 它的语言能力」（L5-3）。
	//    这个函数就是那条设计的技术出口：
	//    ⚠️ **前四阶都不需要 LLM**，推理成本只在最后一阶才上来。
	//
	// ⏳ 这张表是**可调的**（2026-09-04 用户定五阶，档位归属由我拟）：
	//    九档摊到五阶，2 / 2 / 2 / 2 / 1。
	const int32 Clamped = FMath::Clamp(Tier, 0, GetEraCount() - 1);

	if (Clamped >= 8) { return EGodSpeech::Conversation; }
	if (Clamped >= 6) { return EGodSpeech::ShortSentence; }
	if (Clamped >= 4) { return EGodSpeech::Words; }
	if (Clamped >= 2) { return EGodSpeech::Glyphs; }
	return EGodSpeech::Roar;
}

const TCHAR* GetOracleDispositionName(EOracleDisposition Disposition)
{
	switch (Disposition)
	{
	case EOracleDisposition::Primal:     return TEXT("原始");
	case EOracleDisposition::Restrained: return TEXT("收敛");
	case EOracleDisposition::Deliberate: return TEXT("权衡");
	default:                             return TEXT("未知");
	}
}

EOracleDisposition GetOracleDispositionForTier(int32 Tier)
{
	// ⚠️ 只有三档 —— 用户原话：「三档挺好的，要不任务系统太复杂」。
	//    ⭐ 语言分九档、任务性质分三档，是两个维度，别合并。
	//
	// ⭐⭐ 每档**正好覆盖三个时代**（用户定）：
	//      档 0–2 原始 ← 远古/古典/中世纪
	//      档 3–5 收敛 ← 文艺复兴/工业/现代
	//      档 6–8 权衡 ← 原子/信息/未来
	const int32 Clamped = FMath::Clamp(Tier, 0, GetEraCount() - 1);

	if (Clamped >= 6) { return EOracleDisposition::Deliberate; }
	if (Clamped >= 3) { return EOracleDisposition::Restrained; }
	return EOracleDisposition::Primal;
}

int32 FGod::GetLucidityTier() const
{
	// ⭐⭐ 比值 1.0 = 古神 = 顶档（用户定：理性等于神性时成为古神）。
	//    ⚠️ 顶档以下**八等分**，于是恰好九档，与九个时代同刻度。
	const float Lucidity = GetLucidity();
	const int32 TopTier = GetEraCount() - 1;   // 8

	if (Lucidity >= 1.0f) { return TopTier; }

	// ⚠️ 只在 [0, 1) 上分 8 档 —— 用 TopTier 而不是 GetEraCount()，
	//    ⭐ 否则 0.99 会落到第 8 档，古神线就形同虚设了。
	const int32 Tier = (int32)FMath::FloorToInt(Lucidity * (float)TopTier);
	return FMath::Clamp(Tier, 0, TopTier - 1);
}


namespace XWPantheonContent
{

using ER = ESequenceRank;

const TArray<FPathwayDef>& GetPathways()
{
	// =======================================================================
	// ⚠️⚠️⚠️ 这张表 2026-09-20 **整个换过**（R18 换形状，R19 补内容）。
	// =======================================================================
	//
	// ⭐ 原来是八条**占位**途径，每条 8 阶 × 3 个只有名字的技能。
	//    ⚠️ 用户 2026-09-20：「占位不用了旧途径也不要了」「连那 8 位神一起删」。
	//
	// ⭐⭐ 现在这九条全部照
	//    `docs/进行中/系统重构/途径模板.md` 的模板填，
	//    正文与取舍经过在 `docs/进行中/系统重构/途径-八条量产稿.md`。
	//
	// ⚠️⚠️ **主技能与领域全部照搬率土之滨，一条都不是自己编的。**
	//    ⭐ 规格（品质 / 类型 / 距离 / 目标群体 / 发动几率）逐条核对过
	//       `docs/进行中/系统重构/参照数据/率土战法库.json`，全部 S 级。
	//    ⚠️ 三处硬冲突已按本作规则改掉（士气 / 大营 / 概率 >100%），
	//       ⭐ 每一处都在下面那条术式的注释里写了。
	//
	// ⚠️ `XWWorld.cpp` 里那个「途径表出现 `Path.Yog` 就跳过」的挡**必须留着** ——
	//    ⭐⭐ 犹格是玩家自己，在下面单独造；不挡就会凭空多出第二个，
	//       而那一个会 `ReasonPool.Withdraw()` 划走一份理性，**守恒当场就破**。
	static const TArray<FPathwayDef> Table = []()
	{
		using namespace XWOps;

		TArray<FPathwayDef> Out;

		// --- ⭐ 造一条术式 ---------------------------------------------------
		auto Skill = [](const TCHAR* Id, const TCHAR* Name, ESkillType Type,
			int32 Range, ETargetGroup Target, float Probability,
			EScalingAttribute Scaling, const TCHAR* Effect) -> FSkillDef
		{
			FSkillDef S;
			S.Id = Id;
			S.Name = Name;
			S.Type = Type;
			S.Range = Range;
			S.TargetGroup = Target;
			S.Probability = Probability;
			S.ScalingAttribute = Scaling;
			S.Effect = Effect;
			return S;
		};

		// --- ⭐ 造一条词条 ---------------------------------------------------
		auto Entry = [](const TCHAR* Name, const TCHAR* Effect,
			EScalingAttribute Scaling = EScalingAttribute::None) -> FMutationEntry
		{
			FMutationEntry E;
			E.Name = Name;
			E.Effect = Effect;
			E.ScalingAttribute = Scaling;
			return E;
		};

		// --- ⭐⭐ 开一条途径 --------------------------------------------------
		//
		//   ⚠️ 称号**不在这里一个一个写** —— ⭐ 只填三个字段，
		//      六个称号由 `GetSequenceTitle()` 生成。
		//      ⭐⭐ 于是「所有途径的天使阶都叫 X 天使」是**结构保证**的。
		auto Add = [&Out](const TCHAR* Id, const TCHAR* Name, const TCHAR* God,
			const TCHAR* Flavor,
			const TCHAR* PathwayWord, const TCHAR* SaintTitle, const TCHAR* AngelWord,
			const TCHAR* WingName, const TCHAR* WingDesc,
			float ShareStr, float ShareEnd, float ShareInt, float ShareAgi,
			int32 PrimaryCount) -> FPathwayDef&
		{
			FPathwayDef& D = Out.AddDefaulted_GetRef();
			D.Id = Id;
			D.DisplayName = Name;
			D.GodName = God;
			D.Flavor = Flavor;

			D.PathwayWord = PathwayWord;
			D.SaintTitle  = SaintTitle;
			D.AngelWord   = AngelWord;

			D.AngelWingName = WingName;
			D.AngelWingDesc = WingDesc;

			D.AttributeShares[(int32)EAttribute::Strength]     = ShareStr;
			D.AttributeShares[(int32)EAttribute::Endurance]    = ShareEnd;
			D.AttributeShares[(int32)EAttribute::Intelligence] = ShareInt;
			D.AttributeShares[(int32)EAttribute::Agility]      = ShareAgi;
			D.PrimaryAttributeCount = PrimaryCount;

			for (int32 R = (int32)ER::LowExtraordinary; R <= (int32)ER::AngelKing; ++R)
			{
				D.Ranks[PathwayRankIndex((ER)R)].Title = GetSequenceTitle(D, (ER)R);
			}

			// ⏳ 特色区域全部留空 —— 用户 2026-09-20「待定，建筑那里再考虑」。🔗 H-60
			//    ⚠️ 留空就等于「这条途径没有特色区域」，`XWWorld` 读的是
			//       `UniqueDistrictName.IsEmpty()`，不会误建。

			D.bContentStub = false;
			return D;
		};

		// --- ⭐⭐ 六阶的战斗外能力 --------------------------------------------
		//
		//   ⚠️ 种类在**初阶就定死**（用户 2026-09-20：「涅槃就是初阶」）——
		//      ⭐ 后面各阶只改数量与规格。
		//   ⚠️ 天使阶那一格里「飞行 + 双翼」是**全途径通用**的，
		//      ⭐ 只有翅膀的**样式**（`AngelWingName`）按途径走。
		auto Outside = [](FPathwayDef& D, const TCHAR* R1, const TCHAR* R2,
			const TCHAR* R3, const TCHAR* R4, const TCHAR* R5, const TCHAR* R6)
		{
			const TCHAR* All[] = { R1, R2, R3, R4, R5, R6 };
			for (int32 i = 0; i < GetPathwayRankCount(); ++i)
			{
				D.Ranks[i].OutOfCombat = All[i];
			}
		};


		// ===================================================================
		// ⭐⭐⭐ ① Path.Yog · 门之钥 · 犹格索托斯
		// ===================================================================
		//
		//   ⚠️ 这一条是**模板的第一个实例**，其余八条照它的形状填。
		{
			FPathwayDef& D = Add(
				TEXT("Path.Yog"), TEXT("门之钥"), TEXT("犹格索托斯"),
				TEXT("一切门扉的看守者，一切道路的终点，无处不在的门之钥"),
				TEXT("旅行家"), TEXT("记录官"), TEXT("智"),
				TEXT("光翼"), TEXT("两扇由门缝里漏出来的光凝成的翼"),
				0.35f, 0.10f, 0.35f, 0.20f, 2);

			// ⭐ 照搬率土 `奇门遁甲`（id 200279）：A 级 / 主动 / 距 5 /
			//    目标「自己」/ 发动 30%→65%，⚠️ 全文无括注 —— **它不产生数值，只转发**。
			//
			// ⚠️⚠️ **禁同名**（用户 2026-09-20 定）：原文「除自身外」指的是
			//    **这一次施法的人**，不是这条术式 —— ⭐⭐ 两个门之钥对打时
			//    A 能选中 B 的同名主技能，B 那条再选回 A，**无限递归**。
			//    ⚠️ `FBattleEffects::MaxDispatchDepth` 拦得住崩溃，**但那是程序兜底不是规则**。
			//
			// ⏳ 「跳过全部准备回合」现在**无物可跳**（🔗 H-58）。
			//    ⭐ 用户：「之后会有啊术式库里很多」——**留着**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Yog.Signature"), TEXT("无锁之门·汝之所持即吾所持"),
				ESkillType::Active, 5, ETargetGroup::Self, 0.65f,
				EScalingAttribute::None,
				TEXT("使自身随机发动「除自身外的敌我全体所有主动术式」中的 1 个，"
					 "跳过全部准备回合。⚠️ 不能选中与本术式同名的术式。"
					 "【50%】只能取我军的；【75%】敌我皆可；【100%】敌我皆可且跳过准备"));

			// ⭐ 翻成指令（阶段 7b-3）。⚠️ 与上面的 `Effect` 原文**并排读**。
			//    ⚠️⚠️ 池名 `RandomActiveOnField` **按定义就排除同名术式** ——
			//       ⭐ 这是用户 2026-09-20 定的「禁同名」规则，不是实现细节。
			D.SignatureSkill.Ops = {
				Recast(EOpTarget::Self, TEXT("RandomActiveOnField"), EOpFlags::IgnoreRange),
			};

			// ⭐ 照搬率土 `魏武之世`（id 200023）的**「主动战法距离 +1」版本**。
			//    ⚠️ 原页面把两个版本并排放（另一版是「攻击距离 +1」），用户选了这一版。
			//    ⭐ 原始：S / 指挥 / 距 5 / 敌军群体 3 目标 / 发动 `--` / 15% 受谋略影响。
			D.Domain = Skill(
				TEXT("Skill.Yog.Domain"), TEXT("万门之庭"),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("本场战斗中，使敌军全体力量、耐力、智力、敏捷各降低 15%（受智力影响）；"
					 "并使我军全体主动术式距离 +1"));

			D.Domain.Ops = {
				Flag(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("四维"), -0.15f),
					 EOpFlags::PersistToEnd),
				Flag(ModifyRange(EOpTarget::AllyGroup, +1, TEXT("SkillRange")),
					 EOpFlags::PersistToEnd),
			};

			D.SaintMutation.Name = TEXT("黄金瞳");
			D.SaintMutation.Entries[0] = Entry(TEXT("天资"), TEXT("智力属性提高 25%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("颖悟"),
				TEXT("造成的策略伤害无视目标 10% 的智力"));
			D.SaintMutation.Entries[2] = Entry(TEXT("洞见"),
				TEXT("每回合开始时看穿一名敌军的下一次行动：使其本回合造成的伤害降低 20%，"
					 "且我方对其的首次攻击无视规避"),
				EScalingAttribute::Intelligence);

			// ⭐ 翻成指令（R24）。⚠️ 与上面每条 `Effect` 原文并排读。
			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("智力"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `IgnoreAttribute` 的**第一个使用者** —— R23 时它还是零调用。
			D.SaintMutation.Entries[1].Ops = {
				Flag(IgnoreAttribute(EOpTarget::Self, TEXT("智力"), 0.10f,
									 EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⚠️ 「我方对其的首次攻击无视规避」用一个**标记状态**表达 ——
			//    ⭐ 规则写在状态定义里，⏳ 而那张「状态定义表」还没建。
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
				{
					ModifyDamageDealt(EOpTarget::EnemySingle, -0.20f),
					ApplyStatus(EOpTarget::EnemySingle, TEXT("标记.被洞见"), 0.0f, 1),
				}),
			};

			D.MythicForm.Name = TEXT("万门之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：自身攻击距离与术式距离视为全场，且每回合额外行动一次；"
				"敌军全体攻击距离 -1、四维 -12%");
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			// ⭐⭐ 形态的 `Ops` = 「它开着的时候什么是真的」。
			//    ⚠️ 每回合的神性消耗是上面两个字段，**不用再造一个动词**。
			D.MythicForm.Ops = {
				// ⚠️ 「视为全场」是**赋值**不是增减 —— ⭐ 这就是 `SetInsteadOfAdd`
				Flag(ModifyRange(EOpTarget::Self, 5, TEXT("AttackRange")),
					 EOpFlags::SetInsteadOfAdd),
				Flag(ModifyRange(EOpTarget::Self, 5, TEXT("SkillRange")),
					 EOpFlags::SetInsteadOfAdd),
				ExtraAction(EOpTarget::Self, 1, TEXT("FullTurn")),
				ModifyRange(EOpTarget::EnemyGroup, -1, TEXT("AttackRange")),
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("四维"), -0.12f),
			};

			Outside(D,
				TEXT("在地图上留下传送门，最多 2 扇"),
				TEXT("在地图上留下传送门，最多 3 扇"),
				TEXT("在地图上留下传送门，最多 6 扇"),
				TEXT("门可以承载他人通过（此前只能自己走）"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；门之钥的翼是光翼）"),
				TEXT("瞬移到地图上任意可以站单位的位置"));
		}

		// ===================================================================
		// ② Path.Slumber · 沉梦 · 克苏鲁
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Slumber"), TEXT("沉梦"), TEXT("克苏鲁"),
				TEXT("海底的沉眠者，梦境的执笔人，醒来即末日的沉梦之主"),
				TEXT("梦游者"), TEXT("筑梦师"), TEXT("寐"),
				TEXT("梦翼"), TEXT("像水一样晃、看久了会睡着的两扇翼"),
				0.10f, 0.20f, 0.55f, 0.15f, 1);

			// ⭐ 照搬 `奇佐鬼谋`（200692）：S / **自带** / 主动 / 距 5 /
			//    敌军群体 2 目标 / 发动 35%
			// ⚠️ 原先选的是 `浑水摸鱼`，⭐ 2026-09-20 用户定「自带的才能当主技能」，
			//    而那一条是**拆解**出来的 —— 换掉。
			D.SignatureSkill = Skill(
				TEXT("Skill.Slumber.Signature"), TEXT("沉梦式·汝等所见皆非真物"),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.35f,
				EScalingAttribute::Intelligence,
				TEXT("使自身和友军单体智力属性提高 22%；"
					 "并使敌军群体随机陷入混乱、暴走、怯战、犹豫状态中的 1 种，持续 2 回合"));

			// ⚠️ 「随机陷入四种控制之一」用**状态组名**表达（缺口 ②）——
			//    ⭐ `控制组.混乱暴走怯战犹豫` 是一组，执行器从组里随机抽一个。
			D.SignatureSkill.Ops = {
				ModifyAttribute(EOpTarget::Self,       TEXT("智力"), +0.22f),
				ModifyAttribute(EOpTarget::AllySingle, TEXT("智力"), +0.22f),
				ApplyStatus(EOpTarget::EnemyGroup, TEXT("控制组.混乱暴走怯战犹豫"), 0.0f, 2),
			};

			// ⭐ 照搬 `明其虚实`（200737）：S / **自带** / 指挥 / 距 5 /
			//    敌军群体 2 目标 / 不掷
			// ⚠️ 原先选的是 `反计之策`（拆解），同上换掉。
			//    ⭐ 换来的这条**更贴**：它多了「每回合叠加的智力侵蚀」——**越睡越深**。
			D.Domain = Skill(
				TEXT("Skill.Slumber.Domain"), TEXT("无醒之梦"),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("战斗中，使敌军全体智力降低 6%，此效果每回合叠加一次；"
					 "并在前 3 回合使敌军群体陷入犹豫状态，无法发动主动术式"));

			D.Domain.Ops = {
				Flag(Grow(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("智力"), -0.06f),
						  EValueGrowth::PerRound, -0.06f),
					 EOpFlags::PersistToEnd),
				If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("犹豫")),
				   EOpCondition::RoundAtMost, 3.0f),
			};

			D.SaintMutation.Name = TEXT("第三睑");
			D.SaintMutation.Entries[0] = Entry(TEXT("先知"), TEXT("受策略伤害降低 10%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("天资"), TEXT("智力属性提高 25%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("呓语"),
				TEXT("每回合开始时，使一名处于控制状态的敌军额外损失其神性上限 5% 的兵力"),
				EScalingAttribute::Intelligence);

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.10f, EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("智力"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			{
				FEffectOp Bleed = Damage(EOpTarget::EnemySingle, 0.05f);
				Bleed.Source = EMagnitudeSource::PercentOfMaxTroops;
				Bleed = If(Bleed, EOpCondition::TargetHasStatus, 0.0f, TEXT("控制组.任意"));

				D.SaintMutation.Entries[2].Ops = {
					Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin, { Bleed }),
				};
			}

			D.MythicForm.Name = TEXT("旧日之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：敌军全体每回合开始时有 50% 几率陷入混乱；敌军全体智力 -25%");
			D.MythicForm.DivinityUpkeepRatio = 0.08f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("混乱"), 0.0f, 1),
						 EOpCondition::Chance, 0.50f) }),
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("智力"), -0.25f),
			};

			Outside(D,
				TEXT("睡着时可窥视地图上 2 格（无需视野）"),
				TEXT("睡着时可窥视地图上 3 格"),
				TEXT("睡着时可窥视地图上 6 格"),
				TEXT("窥视所见可共享给同文明"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；沉梦的翼是梦翼）"),
				TEXT("可在任一已窥视过的格子上「醒来」"));
		}

		// ===================================================================
		// ③ Path.Yellow · 黄印 · 哈斯塔
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Yellow"), TEXT("黄印"), TEXT("哈斯塔"),
				TEXT("不可名状者的名字，读过一次就再也放不下的黄印之主"),
				TEXT("诵读者"), TEXT("传谕官"), TEXT("黄"),
				TEXT("褴褛之翼"), TEXT("两片破布一样的黄翼，边缘一直在往下掉"),
				0.40f, 0.10f, 0.20f, 0.30f, 2);

			// ⭐ 照搬 `银龙冲阵`（200021）：S / 主动 / 距 5 / 敌军单体 / 发动 50%
			D.SignatureSkill = Skill(
				TEXT("Skill.Yellow.Signature"), TEXT("黄印式·汝之名已被念出"),
				ESkillType::Active, 5, ETargetGroup::EnemySingle, 0.50f,
				EScalingAttribute::Strength,
				TEXT("随机对敌军单体发动 2 次攻击（伤害率 150%），每次目标独立判断；"
					 "并使首次受到攻击的敌军单体受到攻击与策略攻击伤害提高 20%（受力量影响），"
					 "持续至战斗结束，最多叠加 3 次"));

			D.SignatureSkill.Ops = {
				Damage(EOpTarget::EnemySingle, 1.50f, 2, EOpFlags::IndependentTargets),
				Flag(Stacks(ModifyDamageTaken(EOpTarget::AttackTarget, +0.20f), 3),
					 EOpFlags::PersistToEnd),
			};

			// ⭐ 照搬 `其徐如林`（200282）：S / **自带** / 指挥 / 距 5 /
			//    我军全体 / 不掷
			// ⚠️ 原先选的是 `正始之变`，⭐ 但那一条是**兑换**来的，不是自带 —— 换掉。
			//    ⭐⭐ 换来的这条正好补上黄印的另一半：主技能是**叠印**（重复），
			//       领域是**传染**（溢到相邻）——「读过它名字的人会不停重复它，
			//       而且会传给旁边的人」。
			D.Domain = Skill(
				TEXT("Skill.Yellow.Domain"), TEXT("回声不绝"),
				ESkillType::Command, 5, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("我军全体施加的策略伤害在生效时，会对目标相邻的敌军额外造成一次策略伤害"
					 "（伤害率为原伤害率的 15%，受智力影响）；"
					 "此比例每回合结束时额外提升 5%（受智力影响），可叠加，持续至战斗结束"));

			// ⭐ 「我军策略伤害生效时溢到相邻」= 挂一个触发器。
			//    ⚠️ `Filter=Strategy` 就是缺口 ⑦ 要的**事件过滤器**。
			//    ⚠️ 子指令的数值来自**触发它的那次伤害**（缺口：数值来源）。
			{
				FEffectOp Spill = Flag(Damage(EOpTarget::Adjacent, 0.15f),
									   EOpFlags::IsStrategy);
				Spill.Source = EMagnitudeSource::PercentOfTriggerDamage;

				FEffectOp T = Trigger(EOpTarget::AllyGroup,
					(uint8)EBattleEvent::DamageApplied, { Spill },
					ETriggerCountUnit::PerDamageEvent);
				T.Filter = EDamageFilter::Strategy;
				T.Flags |= EOpFlags::PersistToEnd;

				D.Domain.Ops = { Grow(T, EValueGrowth::PerRound, +0.05f) };
			}

			D.SaintMutation.Name = TEXT("复诵之口");
			D.SaintMutation.Entries[0] = Entry(TEXT("亢厉"),
				TEXT("主动及追击主术式伤害提高 10%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("骁锐"), TEXT("力量属性提高 20%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("不可名状"),
				TEXT("自身造成伤害后使目标叠 1 层【印】；每层使其受到的所有伤害 +3%，"
					 "持续至战斗结束，最多 8 层"));

			// ⚠️ 「主动**及**追击」是**两个**过滤器 —— ⭐ 条件不做「或」，
			//    所以**拆成两条 op**（模板 §1.2b 之外的那条同样规矩）。
			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageDealt(EOpTarget::Self, +0.10f, EDamageFilter::ActiveSkill),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
				Flag(ModifyDamageDealt(EOpTarget::Self, +0.10f, EDamageFilter::PursuitSkill),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("力量"), +0.20f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐ 「叠印」—— ⚠️ 目标是**被打的那一个**（`TriggerTarget`），不是来源。
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::DamageApplied,
					{ Flag(Stacks(ModifyDamageTaken(EOpTarget::TriggerTarget, +0.03f), 8),
						   EOpFlags::PersistToEnd) },
					ETriggerCountUnit::PerHitTarget),
			};

			D.MythicForm.Name = TEXT("黄衣之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：自身每次造成伤害后立刻再发动一次同源攻击（每回合最多 3 次）；"
				"自身造成的所有伤害 +30%");
			D.MythicForm.DivinityUpkeepRatio = 0.12f;
			D.MythicForm.AutoReleaseRatio    = 0.25f;

			{
				FEffectOp Echo = Trigger(EOpTarget::Self,
					(uint8)EBattleEvent::DamageApplied,
					{ Recast(EOpTarget::Self, TEXT("Self")) },
					ETriggerCountUnit::PerRound);
				Echo.Count = 3;   // ⭐ 每回合最多 3 次

				D.MythicForm.Ops = {
					Echo,
					ModifyDamageDealt(EOpTarget::Self, +0.30f),
				};
			}

			Outside(D,
				TEXT("在地图上留下【黄印】，最多 2 格；印上的单位持续暴露"),
				TEXT("在地图上留下【黄印】，最多 3 格"),
				TEXT("在地图上留下【黄印】，最多 6 格"),
				TEXT("黄印会自己传染给经过的单位"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；黄印的翼是褴褛之翼）"),
				TEXT("任一带黄印的单位可被强制召唤到身边"));
		}

		// ===================================================================
		// ④ Path.Deep · 潮汐 · 达贡
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Deep"), TEXT("潮汐"), TEXT("达贡"),
				TEXT("深海的父亲，涨落的主人，血里有海的潮汐之神"),
				TEXT("泅水者"), TEXT("引潮官"), TEXT("渊"),
				TEXT("鳍翼"), TEXT("两片半透明、张开时有水流下来的鳍"),
				0.30f, 0.40f, 0.20f, 0.10f, 2);

			// ⭐ 照搬 `自擅江表`（200283）：S / 主动 / 距 5 / 敌我群体 / 发动 50%
			//    ⚠️ 「对友军群体发动攻击」是原文就有的**代价** —— 涨潮先淹自己人。照留。
			D.SignatureSkill = Skill(
				TEXT("Skill.Deep.Signature"), TEXT("涨潮式·万血终归此海"),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.50f,
				EScalingAttribute::Intelligence,
				TEXT("对友军群体发动一次攻击（伤害率 60%）并恢复自身兵力（恢复率 120%，受智力影响）；"
					 "随后对敌军群体发动一次猛烈策略攻击（伤害率 160%，受智力影响），"
					 "每次发动后该策略攻击伤害率 +30%，可叠加至战斗结束"));

			// ⚠️ 第一条**打自己人** —— ⭐ 原文如此（涨潮先淹自己人），不是笔误。
			D.SignatureSkill.Ops = {
				Damage(EOpTarget::AllyGroup, 0.60f),
				Heal(EOpTarget::Self, 1.20f),
				Flag(Grow(Damage(EOpTarget::EnemyGroup, 1.60f),
						  EValueGrowth::PerCast, +0.30f),
					 EOpFlags::IsStrategy | EOpFlags::PersistToEnd),
			};

			// ⭐ 照搬 `洛水佳人`（200015）：S / 指挥 / 距 3 / 我军群体 3 目标 / 不掷
			D.Domain = Skill(
				TEXT("Skill.Deep.Domain"), TEXT("涨潮不退"),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("本场战斗中，我军全体每回合有 80% 几率恢复兵力（恢复率 90%，受智力影响）"));

			{
				FEffectOp H = If(Heal(EOpTarget::AllyGroup, 0.90f),
								 EOpCondition::Chance, 0.80f);
				H.ListenEvent = (uint8)EBattleEvent::RoundBegin;   // ⭐ 缺口 ⑧：说清挂哪个节点
				D.Domain.Ops = { H };
			}

			D.SaintMutation.Name = TEXT("鳃与蹼");
			D.SaintMutation.Entries[0] = Entry(TEXT("稳固"), TEXT("耐力属性提高 25%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("抖擞"), TEXT("自身受到的恢复效果提高 25%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("涨落"),
				TEXT("自身兵力每低于上限 10%，造成的所有伤害 +6%，最多 5 层"));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("耐力"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `ModifyHealingTaken` 的**唯一使用者** —— R24 为它加的动词。
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyHealingTaken(EOpTarget::Self, +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `PerTroopsLostStep` 的**唯一使用者**：每低 10% → +6%，最多 5 层。
			D.SaintMutation.Entries[2].Ops = {
				Flag(GrowByTroops(ModifyDamageDealt(EOpTarget::Self, 0.0f), 0.10f, +0.06f, 5),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};

			// ⭐ 用户 2026-09-20 定「可以给」回复。
			// ⚠️⚠️ 但消耗**必须抬到 15%** —— 回 10% 烧 8% 的话净收益为正，
			//    ⭐⭐ **代价就不成其为代价**，这个形态会变成「开着不下线」。
			//    ⭐ 15% 之后净 -5%/回合，它仍是九条里**撑得最久**的那一个 ——
			//       正合达贡：不是打得猛，是**泡得久**。
			D.MythicForm.Name = TEXT("深潜之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：自身受到的所有伤害 -40%；每次受到伤害后对伤害来源反击（伤害率 150%）；"
				"每回合开始时恢复神性上限 10% 的兵力");
			D.MythicForm.DivinityUpkeepRatio = 0.15f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			{
				FEffectOp Regen = Heal(EOpTarget::Self, 0.10f);
				Regen.Source = EMagnitudeSource::PercentOfMaxTroops;
				Regen.ListenEvent = (uint8)EBattleEvent::RoundBegin;

				D.MythicForm.Ops = {
					ModifyDamageTaken(EOpTarget::Self, -0.40f),
					Trigger(EOpTarget::Self, (uint8)EBattleEvent::DamageApplied,
						{ Damage(EOpTarget::TriggerSource, 1.50f) }),
					Regen,
				};
			}

			Outside(D,
				TEXT("沿水域移动不消耗移动力，每回合最多 2 格"),
				TEXT("沿水域移动不消耗移动力，每回合最多 3 格"),
				TEXT("沿水域移动不消耗移动力，每回合最多 6 格"),
				TEXT("可带整支队伍一起走水路"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；潮汐的翼是鳍翼）"),
				TEXT("可在任意相连水域之间瞬移"));
		}

		// ===================================================================
		// ⑤ Path.Wind · 步风 · 伊塔库亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Wind"), TEXT("步风"), TEXT("伊塔库亚"),
				TEXT("走在风里的猎手，留不下脚印的那一位，追上即终结的步风之主"),
				TEXT("疾行者"), TEXT("追猎官"), TEXT("疾"),
				TEXT("风翼"), TEXT("看不见，只看得见它经过时空气的扭曲"),
				0.25f, 0.10f, 0.15f, 0.50f, 1);

			// ⭐ 照搬 `万军取首`（200292）：S / 追击 / **无距离** / 攻击目标 / 发动 40%
			//    ⚠️ 原文打「敌方**大营**」—— ⭐ 本作站位是前/中/后，映射为**后军位**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Wind.Signature"), TEXT("踏风式·汝逃不出这阵风"),
				ESkillType::Pursuit, 0, ETargetGroup::AttackTarget, 0.40f,
				EScalingAttribute::Agility,
				TEXT("普通攻击后，对攻击目标再次发动猛烈攻击（伤害率 160%）；"
					 "第 4 回合起，额外对 5 距离内敌军单体发动一次攻击（伤害率 100%），"
					 "同时有 50% 几率额外对敌方后军再发动一次猛烈攻击（伤害率 160%）"));

			// ⭐ 第三条用**两个条件**（缺口 ③：与关系）+ **位序目标**（缺口 ④）。
			D.SignatureSkill.Ops = {
				Damage(EOpTarget::AttackTarget, 1.60f),
				If(Damage(EOpTarget::EnemySingle, 1.00f),
				   EOpCondition::RoundAtLeast, 4.0f),
				If(If(Damage(EOpTarget::EnemyBack, 1.60f),
					  EOpCondition::RoundAtLeast, 4.0f),
				   EOpCondition::Chance, 0.50f),
			};

			// ⭐ 照搬 `其疾如风`（200027）：S / 指挥 / 距 3 / 我军群体 3 目标 / 不掷
			// ⚠️ 原文「敏捷 +41」是率土量纲（四维 100~300），本作 1~120 ——
			//    ⭐ 用户 2026-09-20 定重算为 **+12**（约等于凡人中位四维的一倍）。
			D.Domain = Skill(
				TEXT("Skill.Wind.Domain"), TEXT("风起无阻"),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("前 3 回合，我军全体敏捷属性提高 12（受智力影响），"
					 "并使其每回合有 70% 几率可以进行两次普通攻击"));

			D.Domain.Ops = {
				// ⚠️ +12 是**点数**不是百分比 —— ⭐ 所以 `Source = Literal`
				If(ModifyAttribute(EOpTarget::AllyGroup, TEXT("敏捷"), +12.0f,
								   EMagnitudeSource::Literal),
				   EOpCondition::RoundAtMost, 3.0f),
				If(If(ExtraAction(EOpTarget::AllyGroup, 1, TEXT("BasicAttack")),
					  EOpCondition::RoundAtMost, 3.0f),
				   EOpCondition::Chance, 0.70f),
			};

			D.SaintMutation.Name = TEXT("无踵之足");
			D.SaintMutation.Entries[0] = Entry(TEXT("灵动"), TEXT("敏捷属性提高 25%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("穿杨"), TEXT("攻击距离 +1"));
			D.SaintMutation.Entries[2] = Entry(TEXT("不落地"),
				TEXT("自身行动时若敏捷高于场上所有人，则本回合额外行动一次"));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("敏捷"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyRange(EOpTarget::Self, +1, TEXT("AttackRange")),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[2].Ops = {
				If(Trigger(EOpTarget::Self, (uint8)EBattleEvent::ActorTurnBegin,
						   { ExtraAction(EOpTarget::Self, 1, TEXT("FullTurn")) },
						   ETriggerCountUnit::PerAction),
				   EOpCondition::AttributeHighest, 0.0f, TEXT("敏捷")),
			};

			D.MythicForm.Name = TEXT("风行之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：自身每回合额外行动两次；自身普通攻击必定触发追击");
			D.MythicForm.DivinityUpkeepRatio = 0.12f;
			D.MythicForm.AutoReleaseRatio    = 0.25f;

			// ⚠️ 「普攻必定触发追击」是一条**规则改变**，不是数值 ——
			//    ⭐ 用标记状态表达，规则写在状态定义里（⏳ 那张表还没建）。
			D.MythicForm.Ops = {
				ExtraAction(EOpTarget::Self, 2, TEXT("FullTurn")),
				ApplyStatus(EOpTarget::Self, TEXT("标记.追击必定触发"), 0.0f, 1,
							EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};

			Outside(D,
				TEXT("移动力 +2，且无视地形消耗"),
				TEXT("移动力 +3，且无视地形消耗"),
				TEXT("移动力 +6，且无视地形消耗"),
				TEXT("可带一支队伍共享移动力"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；步风的翼是风翼）"),
				TEXT("一回合内可移动到视野内任意位置"));
		}

		// ===================================================================
		// ⑥ Path.Ember · 余烬 · 克图格亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Ember"), TEXT("余烬"), TEXT("克图格亚"),
				TEXT("熄灭之后仍在烧的那一簇，从不回头的余烬之主"),
				TEXT("持炬者"), TEXT("焚书官"), TEXT("炎"),
				TEXT("灰翼"), TEXT("一直在掉灰、掉完又长出来的两扇翼"),
				0.20f, 0.10f, 0.40f, 0.30f, 2);

			// ⭐ 照搬 `烈火焚舟`（200251）：S / 追击 / 无距离 / 攻击目标。
			// ⚠️⚠️ 两处硬冲突：
			//    ① 原文有「使其和相邻的敌军**士气**降低 10.0」——
			//       ⭐ **本作没有士气**（六条自觉偏离之一），**这半句删掉**。
			//    ② 发动几率原值 **120%** —— ⚠️ 本作概率钳在 [0,1]，取 **100%**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Ember.Signature"), TEXT("余烬式·此火自汝骨中起"),
				ESkillType::Pursuit, 0, ETargetGroup::AttackTarget, 1.00f,
				EScalingAttribute::Intelligence,
				TEXT("普通攻击后，使攻击目标陷入燃烧（伤害率 150%，受智力影响），持续 2 回合；"
					 "若目标已处于本术式的燃烧状态，则立即引爆其剩余燃烧伤害，"
					 "并使其与相邻的敌军陷入燃烧（伤害率 270%，受智力影响），持续 1 回合"));

			// ⭐ 「若目标**未**燃烧 → 点燃；**已**燃烧 → 引爆并烧到相邻」
			//    ⚠️ 前一条要**条件取反**（缺口 ⑤ 的 `bNegate`）。
			D.SignatureSkill.Ops = {
				If(ApplyStatus(EOpTarget::AttackTarget, TEXT("燃烧.余烬"), 1.50f, 2),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("燃烧.余烬"), /*bNegate*/ true),

				If(DetonateStatus(EOpTarget::AttackTarget, TEXT("燃烧.余烬")),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("燃烧.余烬")),
				If(ApplyStatus(EOpTarget::AttackTarget, TEXT("燃烧.余烬"), 2.70f, 1),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("燃烧.余烬")),
				If(ApplyStatus(EOpTarget::Adjacent, TEXT("燃烧.余烬"), 2.70f, 1),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("燃烧.余烬")),
			};

			// ⭐ 照搬 `疲兵沮意`（200264）：S / 指挥 / 距 5 / 我军群体 / 不掷
			D.Domain = Skill(
				TEXT("Skill.Ember.Domain"), TEXT("星火不熄"),
				ESkillType::Command, 5, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("每回合开始时为我军群体叠 2 层【避锐】；受到伤害前消耗 1 层令该次伤害降低 10%"
					 "（受智力影响）；避锐生效后有 50% 几率令敌军单体陷入燃烧"
					 "（伤害率 150%，受智力影响）持续 1 回合，"
					 "并使其后续受本领域的燃烧伤害率 +80%，可叠加至战斗结束"));

			// ⭐⭐ 三段：每回合叠避锐 → 受伤前花掉一层减伤 → 花掉那一刻点火。
			//    ⚠️ 第三段监听 `StatusConsumed` —— ⭐ 那正是缺口 ⑥ 加的节点之一。
			{
				FEffectOp Stack = ApplyStatus(EOpTarget::AllyGroup, TEXT("避锐"), 0.0f, 1);
				Stack.Count = 2;
				Stack.ListenEvent = (uint8)EBattleEvent::RoundBegin;

				FEffectOp Soak = Trigger(EOpTarget::AllyGroup,
					(uint8)EBattleEvent::BeforeDamage,
					{
						ConsumeStatus(EOpTarget::Self, TEXT("避锐"), 1),
						ModifyDamageTaken(EOpTarget::Self, -0.10f),
					});
				Soak = If(Soak, EOpCondition::SelfHasStatus, 0.0f, TEXT("避锐"));

				FEffectOp Ignite = Trigger(EOpTarget::Self,
					(uint8)EBattleEvent::StatusConsumed,
					{ ApplyStatus(EOpTarget::EnemySingle, TEXT("燃烧.星火"), 1.50f, 1) });
				Ignite.Tag = TEXT("避锐");
				Ignite = If(Ignite, EOpCondition::Chance, 0.50f);
				Ignite = Grow(Ignite, EValueGrowth::PerCast, +0.80f);

				D.Domain.Ops = { Stack, Soak, Ignite };
			}

			D.SaintMutation.Name = TEXT("焦骨");
			D.SaintMutation.Entries[0] = Entry(TEXT("炎势"), TEXT("燃烧伤害提高 20%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("睚眦"),
				TEXT("恐慌、妖术、燃烧、火攻伤害提高 10%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("回燃"),
				TEXT("自身施加的燃烧每回合首次造成伤害后，自身恢复兵力（恢复率 120%）"));

			// ⚠️ 「燃烧」比 `DamageOverTime` 窄 —— ⭐ 用 `Filter` 定大类、`Tag` 收窄。
			{
				FEffectOp Burn = ModifyDamageDealt(EOpTarget::Self, +0.20f,
												   EDamageFilter::DamageOverTime);
				Burn.Tag = TEXT("燃烧");
				D.SaintMutation.Entries[0].Ops = {
					Flag(Burn, EOpFlags::PersistToEnd | EOpFlags::Beneficial) };
			}
			// ⭐ 这一条正好**就是** `DamageOverTime` 那一整类，不用收窄。
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyDamageDealt(EOpTarget::Self, +0.10f, EDamageFilter::DamageOverTime),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐ 「每回合首次」→ 计数单位 `PerRound`
			{
				FEffectOp Back = Trigger(EOpTarget::Self,
					(uint8)EBattleEvent::DamageApplied,
					{ Heal(EOpTarget::Self, 1.20f) },
					ETriggerCountUnit::PerRound);
				Back.Filter = EDamageFilter::DamageOverTime;
				Back.Tag = TEXT("燃烧");
				D.SaintMutation.Entries[2].Ops = { Back };
			}

			D.MythicForm.Name = TEXT("炽芒之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：敌军全体每回合开始时陷入燃烧（伤害率 200%，受智力影响），"
				"且该燃烧无法被移除");
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ Flag(ApplyStatus(EOpTarget::EnemyGroup, TEXT("燃烧.炽芒"), 2.00f, 1),
						   EOpFlags::Undispellable) }),
			};

			Outside(D,
				TEXT("可点燃地图上 2 格，燃烧数回合，敌人无法通过"),
				TEXT("可点燃地图上 3 格"),
				TEXT("可点燃地图上 6 格"),
				TEXT("火不会自己熄灭，需人为扑灭"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；余烬的翼是灰翼）"),
				TEXT("可把一整座城市点燃"));
		}

		// ===================================================================
		// ⑦ Path.Torpor · 久蛰 · 察陶古亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Torpor"), TEXT("久蛰"), TEXT("察陶古亚"),
				TEXT("停在冰里的那一位，睡着的时间不算时间，久蛰之主"),
				TEXT("蛰伏者"), TEXT("守时官"), TEXT("寒"),
				TEXT("冰翼"), TEXT("不会动，也不需要动的两片冰"),
				0.15f, 0.55f, 0.20f, 0.10f, 1);

			// ⭐ 照搬 `樊渊泅囚`（200769）：S / **自带** / 主动 / 距 5 /
			//    敌军群体 3 目标 / 发动 40%
			// ⚠️ 原先选的是 `十面埋伏`（拆解），⭐ 2026-09-20 换成自带的。
			// ⭐ 「1 回合准备」正是**蛰伏**，⚠️ 而它是**物理**猛攻不是策略 ——
			//    这对久蛰反而合理：耐力专精，冰不是法术，是压上来的重量。
			D.SignatureSkill = Skill(
				TEXT("Skill.Torpor.Signature"), TEXT("久蛰式·汝之下一步已被冻住"),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.40f,
				EScalingAttribute::Endurance,
				TEXT("1 回合准备，对敌军全体发动一次猛攻（伤害率 190%），"
					 "并使其陷入犹豫状态，持续 1 回合"));

			D.SignatureSkill.PrepareRounds = 1;   // ⭐ 1 回合准备 = 蛰伏
			D.SignatureSkill.Ops = {
				Damage(EOpTarget::EnemyGroup, 1.90f),
				ApplyStatus(EOpTarget::EnemyGroup, TEXT("犹豫"), 0.0f, 1),
			};

			// ⭐ 照搬 `白衣渡江`（200648）：S / **自带** / 指挥 / 距 5 /
			//    敌军群体 2 目标 / 不掷
			// ⚠️ 原先选的是 `战必断金`（拆解），同上换掉。
			//    ⭐⭐ 换来的这条**更贴**：冻两回合，解冻那一下**总爆发** ——
			//       冰封之后突然碎裂。
			D.Domain = Skill(
				TEXT("Skill.Torpor.Domain"), TEXT("万物噤声"),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("战斗开始后前 2 回合，使敌军群体无法进行普通攻击；"
					 "此效果结束后，对敌军全体发动一次强力策略攻击"
					 "（伤害率 215%，受智力影响），造成的伤害无视规避"));

			// ⭐ 冻两回合 → 第 3 回合总爆发。⚠️ 爆发那一下**每场只来一次**。
			D.Domain.Ops = {
				// ⚠️⚠️ R23 这里写的是 `无法普攻` —— ⭐ 那是我随手编的同义词。
				//    参照 §4-一 里它有**正名**：**怯战**（无法进行普通攻击）。
				//    ⭐⭐ 2026-09-20 建状态定义表时当场逮到，
				//       现在加载校验会拒绝表外的状态名。
				If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("怯战")),
				   EOpCondition::RoundAtMost, 2.0f),
				If(Flag(Damage(EOpTarget::EnemyGroup, 2.15f),
						EOpFlags::IsStrategy | EOpFlags::IgnoreEvasion | EOpFlags::OncePerBattle),
				   EOpCondition::RoundAtLeast, 3.0f),
			};

			D.SaintMutation.Name = TEXT("霜壳");
			D.SaintMutation.Entries[0] = Entry(TEXT("强韧"), TEXT("受到的普通攻击伤害降低 15%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("安贞"), TEXT("控制状态下受到的伤害降低 15%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("停滞"),
				TEXT("自身施加的控制效果持续时间 +1 回合"));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.15f, EDamageFilter::BasicAttack),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(If(ModifyDamageTaken(EOpTarget::Self, -0.15f),
						EOpCondition::SelfHasStatus, 0.0f, TEXT("控制组.任意")),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `ModifyStatusDuration` 的**唯一使用者** —— R24 为它加的动词。
			D.SaintMutation.Entries[2].Ops = {
				Flag(ModifyStatusDuration(EOpTarget::Self, +1, TEXT("控制组.任意")),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};

			D.MythicForm.Name = TEXT("亘古之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：敌军全体敏捷 -50%；每回合开始时有 40% 几率被跳过行动");
			D.MythicForm.DivinityUpkeepRatio = 0.12f;
			D.MythicForm.AutoReleaseRatio    = 0.25f;

			D.MythicForm.Ops = {
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("敏捷"), -0.50f),
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("标记.跳过行动"), 0.0f, 1),
						 EOpCondition::Chance, 0.40f) }),
			};

			Outside(D,
				TEXT("可冻结地图上 2 格，敌人通过需多花一回合"),
				TEXT("可冻结地图上 3 格"),
				TEXT("可冻结地图上 6 格"),
				TEXT("被冻结格内的单位停止一切行动（含建造）"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；久蛰的翼是冰翼）"),
				TEXT("可让自己蛰伏若干回合，期间不被发现、不消耗维护费"));
		}

		// ===================================================================
		// ⑧ Path.Scale · 褪鳞 · 伊格
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Scale"), TEXT("褪鳞"), TEXT("伊格"),
				TEXT("舍下一层才能往前的那一位，永远在换皮的褪鳞之神"),
				TEXT("蜕皮者"), TEXT("剥皮师"), TEXT("蜕"),
				TEXT("膜翼"), TEXT("半透明、每隔一阵整片换掉的两扇翼"),
				0.20f, 0.35f, 0.15f, 0.30f, 2);

			// ⭐ 照搬 `九锡黄龙`（200030）：S / 主动 / 距 3 / 我军群体 3 目标 / 发动 25%~35%
			//    ⭐ 缩放属性是**无** —— 它既不造伤害也不产生数值，只移除与免疫。
			D.SignatureSkill = Skill(
				TEXT("Skill.Scale.Signature"), TEXT("褪鳞式·舍此一层即可再起"),
				ESkillType::Active, 3, ETargetGroup::AllyGroup, 0.35f,
				EScalingAttribute::None,
				TEXT("移除我军全体有害效果，并使其进入规避状态，免疫接下来受到的 2 次伤害"));

			D.SignatureSkill.Ops = {
				RemoveStatus(EOpTarget::AllyGroup, TEXT("Harmful")),
				ApplyStatus(EOpTarget::AllyGroup, TEXT("规避"), 0.0f, 2),
			};

			// ⭐ 照搬 `皇裔流离`（200016）：S / 指挥 / 距 3 / 我军群体 3 目标 / 不掷
			D.Domain = Skill(
				TEXT("Skill.Scale.Domain"), TEXT("旧皮尽褪"),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("本场战斗中，我军全体受到伤害时有 50% 几率恢复兵力（恢复率 68%，受智力影响）；"
					 "该效果每生效 3 次后，生效几率 +5%，可叠加"));

			// ⚠️ 这一条的 `Grow` 长的是**概率**不是数值（缺口 ⑨）。
			{
				FEffectOp T = Trigger(EOpTarget::AllyGroup,
					(uint8)EBattleEvent::DamageApplied,
					{ Heal(EOpTarget::Self, 0.68f) });
				T = If(T, EOpCondition::Chance, 0.50f);
				T = Grow(T, EValueGrowth::PerNTriggers, +0.05f, 3, EGrowthTarget::Probability);
				T.Flags |= EOpFlags::PersistToEnd;
				D.Domain.Ops = { T };
			}

			D.SaintMutation.Name = TEXT("新鳞");
			D.SaintMutation.Entries[0] = Entry(TEXT("不移"), TEXT("受所有伤害降低 10%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("坚忍"), TEXT("受到的主动术式伤害降低 15%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("蜕"),
				TEXT("每场战斗首次兵力降至上限 30% 以下时，立即移除全部有害效果"
					 "并恢复上限 25% 的兵力（每场一次）"));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.10f, EDamageFilter::All),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.15f, EDamageFilter::ActiveSkill),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			{
				FEffectOp Back = Heal(EOpTarget::Self, 0.25f);
				Back.Source = EMagnitudeSource::PercentOfMaxTroops;

				FEffectOp Shed = Trigger(EOpTarget::Self,
					(uint8)EBattleEvent::DamageApplied,
					{ RemoveStatus(EOpTarget::Self, TEXT("Harmful")), Back });
				Shed = If(Shed, EOpCondition::TroopsBelowRatio, 0.30f);

				D.SaintMutation.Entries[2].Ops = { Flag(Shed, EOpFlags::OncePerBattle) };
			}

			D.MythicForm.Name = TEXT("万蜕之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：自身每回合开始时移除全部有害效果；自身受到的所有伤害 -35%");
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ RemoveStatus(EOpTarget::Self, TEXT("Harmful")) }),
				ModifyDamageTaken(EOpTarget::Self, -0.35f),
			};

			Outside(D,
				TEXT("在地图上被围住时可脱身，每局 2 次"),
				TEXT("在地图上被围住时可脱身，每局 3 次"),
				TEXT("在地图上被围住时可脱身，每局 6 次"),
				TEXT("脱身时可带走相邻的己方单位"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；褪鳞的翼是膜翼）"),
				TEXT("可舍弃当前身体，在任意己方城市重生（⚠️ 保留序列，丢失当前位置与随身物）"));
		}

		// ===================================================================
		// ⑨ Path.Gaze · 石瞳 · 格赫罗斯
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Gaze"), TEXT("石瞳"), TEXT("格赫罗斯"),
				TEXT("不必动手的那一位，被它看着的东西会慢下来，石瞳之主"),
				TEXT("凝视者"), TEXT("监察官"), TEXT("石"),
				TEXT("石翼"), TEXT("沉得飞不起来、但确实在飞的两扇石板"),
				0.10f, 0.30f, 0.40f, 0.20f, 2);

			// ⭐ 照搬 `密谋定蜀`（200693）：S / 主动 / 距 5 / 敌军群体 2 目标 / 发动 35%
			D.SignatureSkill = Skill(
				TEXT("Skill.Gaze.Signature"), TEXT("石瞳式·汝已在吾目中停下"),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.35f,
				EScalingAttribute::Intelligence,
				TEXT("使敌军群体进行攻击和策略攻击的伤害降低 30%（受智力影响），"
					 "并陷入恐慌（伤害率 143%，受智力影响）；"
					 "每当其试图发动追击术式，将额外受到妖术诅咒（伤害率 133%，受智力影响），持续 2 回合；"
					 "每次发动后自身造成的策略攻击伤害提升 5%（受智力影响），可叠加至战斗结束"));

			// ⭐ 第三条监听 `PursuitAttempted` —— ⚠️ 「**试图**发动追击」，
			//    发没发出来都算，⭐ 所以消耗时机是 `OnAttempt`（参照 §3-十三）。
			{
				FEffectOp Curse = Trigger(EOpTarget::EnemyGroup,
					(uint8)EBattleEvent::PursuitAttempted,
					{ Flag(Damage(EOpTarget::TriggerSource, 1.33f), EOpFlags::IsStrategy) });
				Curse.Tag = TEXT("妖术");
				Curse.Count = 2;
				Curse.Consume = ETriggerConsume::OnAttempt;

				D.SignatureSkill.Ops = {
					ModifyDamageDealt(EOpTarget::EnemyGroup, -0.30f),
					ApplyStatus(EOpTarget::EnemyGroup, TEXT("恐慌"), 1.43f, 2),
					Curse,
					Flag(Grow(ModifyDamageDealt(EOpTarget::Self, +0.05f, EDamageFilter::Strategy),
							  EValueGrowth::PerCast, +0.05f),
						 EOpFlags::PersistToEnd),
				};
			}

			// ⭐ 照搬 `缓师徐持`（200246）：S / 指挥 / 距 5 / 目标「自己」/ 不掷
			// ⚠️ 原文「四维各下降 20 点」是率土量纲 ——
			//    ⭐ 用户 2026-09-20 定重算为 **各 6 点**。
			D.Domain = Skill(
				TEXT("Skill.Gaze.Domain"), TEXT("目下无活物"),
				ESkillType::Command, 5, ETargetGroup::Self, 1.0f,
				EScalingAttribute::Intelligence,
				TEXT("战斗中每回合，已行动的敌军群体受到伤害后，有 50% 几率（受智力影响）"
					 "令目标力量、耐力、智力、敏捷各下降 6 点，重复两次，每次概率独立判定，"
					 "可叠加至战斗结束"));

			// ⭐ 「已行动的敌军受伤后」→ 条件 `TargetHasActed`；
			//    「重复两次，每次独立判定」→ `Count = 2`，⚠️ 条件逐次判。
			{
				FEffectOp T = Trigger(EOpTarget::EnemyGroup,
					(uint8)EBattleEvent::DamageApplied,
					// ⚠️⚠️ R23 这里写的是 `TriggerSource`（打人的那一个）——**错的**。
				//    ⭐ 原文是「已行动的敌军受到伤害后，令**目标**属性下降」，
				//       那个「目标」是**挨打的敌人**。⭐⭐ 写成来源的话它会去削自己人。
				//    ⭐ 2026-09-20 翻异化时逮到，同一轮补了 `TriggerTarget`。
				{ ModifyAttribute(EOpTarget::TriggerTarget, TEXT("四维"), -6.0f,
									  EMagnitudeSource::Literal) });
				T = If(T, EOpCondition::Chance, 0.50f);
				T = If(T, EOpCondition::TargetHasActed);
				T.Count = 2;
				T.Flags |= EOpFlags::PersistToEnd;
				D.Domain.Ops = { T };
			}

			D.SaintMutation.Name = TEXT("重瞳");
			D.SaintMutation.Entries[0] = Entry(TEXT("明镜"), TEXT("智力属性提高 20%"));
			D.SaintMutation.Entries[1] = Entry(TEXT("先知"), TEXT("受策略伤害降低 10%"));
			D.SaintMutation.Entries[2] = Entry(TEXT("凝视"),
				TEXT("每回合开始时锁定一名敌军，其本回合敏捷视为 0（最后行动）"));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("智力"), +0.20f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.10f, EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⚠️ 「敏捷**视为** 0」是赋值不是增减 —— ⭐ 又一处 `SetInsteadOfAdd`
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ Flag(ModifyAttribute(EOpTarget::EnemySingle, TEXT("敏捷"), 0.0f,
										   EMagnitudeSource::Literal),
						   EOpFlags::SetInsteadOfAdd) }),
			};

			D.MythicForm.Name = TEXT("石化之相");
			D.MythicForm.Effect = TEXT(
				"展开期间：敌军全体四维每回合开始时各 -8%，可叠加至战斗结束");
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Flag(Grow(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("四维"), -0.08f),
						  EValueGrowth::PerRound, -0.08f),
					 EOpFlags::PersistToEnd),
			};

			Outside(D,
				TEXT("在地图上 2 格布下【注视】，进入的敌方单位移动力减半"),
				TEXT("在地图上 3 格布下【注视】"),
				TEXT("在地图上 6 格布下【注视】"),
				TEXT("注视范围内的敌方单位无法隐藏"),
				TEXT("获得飞行与双翼（⭐ 全途径通用；石瞳的翼是石翼）"),
				TEXT("可将视野内一个敌方单位石化 1 回合（完全无法行动）"));
		}

		// ===================================================================
		// ⭐⭐⭐ 加载时校验 —— ⚠️⚠️ 指令写错就**当场炸**
		// ===================================================================
		//
		//   ⭐ 参照拆解 §3-十三：「全局递归深度限制只能作为**程序保护**，
		//      **不能代替战斗规则**」—— 所以递归在**这儿**挡，
		//      ⚠️ 不等打起来靠 `MaxDispatchDepth` 兜。
		//
		//   ⚠️⚠️ 故意用 `checkf` 而不是“跳过这条继续” ——
		//      ⭐ 跟 H-13 定的「加载失败**硬失败不回退**」是同一条规矩：
		//      ⭐⭐ 一条配错的术式悷悄悄不生效，比当场炸难查得多。
		for (const FPathwayDef& Def : Out)
		{
			FString Why;

			checkf(ValidateEffectOps(Def.SignatureSkill.Ops, Why),
				TEXT("途径 %s 的主技能「%s」指令有误：%s"),
				*Def.Id.ToString(), *Def.SignatureSkill.Name, *Why);

			checkf(ValidateEffectOps(Def.Domain.Ops, Why),
				TEXT("途径 %s 的领域「%s」指令有误：%s"),
				*Def.Id.ToString(), *Def.Domain.Name, *Why);

			// ⭐ R24 起异化与神话形态也翻成了指令，⚠️ 一并校验 ——
			//    不校验的话，那 36 条就是「写了但没人检查」的数据。
			for (int32 E = 0; E < 3; ++E)
			{
				checkf(ValidateEffectOps(Def.SaintMutation.Entries[E].Ops, Why),
					TEXT("途径 %s 的异化「%s」第 %d 条词条「%s」指令有误：%s"),
					*Def.Id.ToString(), *Def.SaintMutation.Name, E,
					*Def.SaintMutation.Entries[E].Name, *Why);
			}

			checkf(ValidateEffectOps(Def.MythicForm.Ops, Why),
				TEXT("途径 %s 的神话形态「%s」指令有误：%s"),
				*Def.Id.ToString(), *Def.MythicForm.Name, *Why);

			// --- ⭐⭐⭐ 第二道：状态名**必须在状态定义表里** ---
			//
			//   ⚠️⚠️ 这一道挡的是「**随手编一个同义词**」那类错误 ——
			//      ⭐ 编译不报错、逻辑也不报错，⚠️ 症状是两条术式各写各的名字，
			//         永远对不上。⭐⭐ 建表当场就逮到一个（`无法普攻` → `怯战`）。
			auto CheckTags = [&](const TArray<FEffectOp>& Ops, const TCHAR* Where)
			{
				FString TagWhy;
				checkf(XWStatusTable::ValidateStatusTags(Ops, TagWhy),
					TEXT("途径 %s 的%s：%s"), *Def.Id.ToString(), Where, *TagWhy);
			};

			CheckTags(Def.SignatureSkill.Ops, TEXT("主技能"));
			CheckTags(Def.Domain.Ops,         TEXT("领域"));
			CheckTags(Def.MythicForm.Ops,     TEXT("神话形态"));
			for (int32 E = 0; E < 3; ++E)
			{
				CheckTags(Def.SaintMutation.Entries[E].Ops, TEXT("异化词条"));
			}
		}

		return Out;
	}();

	return Table;
}

const FPathwayDef* FindPathway(FName Id)
{
	// ⚠️ 派生索引，不进存档
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FPathwayDef>& All = GetPathways();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetPathways()[*Found] : nullptr;
}

const TArray<FPantheonRelation>& GetRelations()
{
	// ⭐⭐ **设计好的**神谱关系 —— 固定，不随局变。
	//
	// ⚠️ 而绝对坐标**每局随机**（2026-09-01 用户定）：
	//    位置全固定的话，每一局外神到达的顺序都一样，
	//    ⭐ 那张星图就退化成一张背景图。
	//
	// ⚠️ 这张表按**神名**匹配（`FindRelation` 比的是 `FGod::Name`）——
	//    ⭐ 所以它跟着途径表走：途径表里没有的神，这里写了也永远匹配不上。
	static const TArray<FPantheonRelation> Table = {
		{ TEXT("克苏鲁"),   TEXT("达贡"),       true,
		  TEXT("达贡是克苏鲁的臣属，同属海渊") },
		{ TEXT("克苏鲁"),   TEXT("格赫罗斯"),   true,
		  TEXT("格赫罗斯是克苏鲁之子") },
		{ TEXT("哈斯塔"),   TEXT("伊塔库亚"),   true,
		  TEXT("同属风与天空") },
		{ TEXT("察陶古亚"), TEXT("伊格"),       true,
		  TEXT("同属地底与爬行之物") },

		// ⚠️ 刻意拉远的
		{ TEXT("哈斯塔"),   TEXT("克苏鲁"),     false,
		  TEXT("神话里的宿敌") },
		{ TEXT("克图格亚"), TEXT("察陶古亚"),   false,
		  TEXT("活火与湿泥") },
	};

	return Table;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 神的属性（2026-09-20 用户定，🔗 H-54）
// ---------------------------------------------------------------------------

float GetGodDivinity(FName Pathway)
{
	// ⭐⭐⭐ **三档，不是八个数** —— ⚠️ 这是用户的原话落地：
	//
	//   > 「外神应该是**差不多的区间**，三柱神比他们高但是也差不多」
	//
	//   ⭐ 写成三档而不是逐神一个数，是为了让「外神就是差不多」
	//      **在表里一眼看得出来** —— ⚠️ 八个数摆在那儿，
	//      读的人得先比一遍才知道它们是同级的。
	//
	// 【⭐⭐ 6300 是怎么来的】
	//
	//   ⚠️ 不是拍的 —— 它是**满编天使之王 ×3**（2100 × 3），
	//      ⭐ 正好对上 2026-09-07 用户给的标定靶子：
	//         「旧日的战力大概是差不多**三个天使之王组队能打赢**的程度」。
	//
	//   ⚠️⚠️ 锚点是 **2100 不是 2800** —— ⭐ 这里极容易记错（我自己就记错过）：
	//      2800 是**成神门槛**（阶梯的下一格），而
	//      `GetDivinityCeilingForRank(AngelKing)` 走 `Rank >= AngelKing`
	//      短路回自己的门槛 **2100**。
	//      ⚠️⚠️ 也就是说 **没有任何人装得到 2800** —— 它是一条线，不是一个容量。
	//
	// ⏳ 用户 2026-09-20：「最后所有系统落地再做平衡」——
	//    ⚠️ 这几个数是**有依据的占位**，不是最终平衡值。
	struct FEntry { const TCHAR* Path; float Divinity; };
	static const FEntry Table[] = {
		// ⭐ 强 —— 神话里最重的两位
		{ TEXT("Path.Slumber"), 6600.0f },   // 克苏鲁：醒来即末日
		{ TEXT("Path.Yellow"),  6600.0f },   // 哈斯塔

		// ⭐ 中 —— ⚠️ 6300 = 3 × 2100，标定靶子本身
		{ TEXT("Path.Wind"),    6300.0f },   // 伊塔库亚
		{ TEXT("Path.Ember"),   6300.0f },   // 克图格亚
		{ TEXT("Path.Torpor"),  6300.0f },   // 察陶古亚

		// ⭐ 弱 —— ⚠️ 仍然远在成神门槛 2800 之上
		{ TEXT("Path.Deep"),    6000.0f },   // 达贡
		{ TEXT("Path.Scale"),   6000.0f },   // 伊格
		{ TEXT("Path.Gaze"),    6000.0f },   // 格赫罗斯

		// ⭐⭐ 三柱神 —— ⚠️ 9000 / 6300 = **1.43**，高一档但同一量级。
		//    ⭐ 设定上是必然的：外神都是莎布生的（世界观 §3），
		//       三柱神是阿撒托斯梦境最初诞生的 —— **差一辈，不差一个数量级**。
		//    ⏳ 莎布与奈亚本体未落地（🔗 H-82），现在只有犹格用这一档。
		//    ⚠️ 值引用 `GetGodDivinityCeiling()` —— ⭐ 9000 只有**一处真值**：
		//       它同时是神档的血上限，⚠️ 两边各写一个迟早对不上。
		{ TEXT("Path.Yog"),     GetGodDivinityCeiling() },
	};

	for (const FEntry& Entry : Table)
	{
		if (Pathway == FName(Entry.Path)) { return Entry.Divinity; }
	}

	// ⚠️⚠️ 表外的途径退回**外神中档**，⭐ 而不是 0 ——
	//    神性为 0 会让 `GetLucidity()` 判它**完全清醒**（当场就是古神），
	//    ⚠️ 而且**不报任何错**。这个坑 M6.2-2 已经踩过一次。
	return 6300.0f;
}

FAttributes GetGodAttributes(FName Pathway, const FGodAttributeTier& Tier)
{
	FAttributes Out;

	// ⚠️⚠️ **成长全部置 1.0** —— ⭐ 成长是**出生滚**出来的东西，神没有出生。
	//    ⚠️ 留在默认的 0 上的话，将来任何 `AddBonus` 都会乘 0
	//       **静默失效** —— 症状是「给神加了值但面板没动」。
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Out.Growth[Index] = 1.0f;
	}

	const FPathwayDef* Def = FindPathway(Pathway);

	// ⚠️ 途径查不到就只给底盘 —— ⭐ 一个**四维平均**的神，
	//    不是一个四维全 0 的靶子（🔗 H-54 就是这么来的）。
	if (!Def)
	{
		for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
		{
			Out.Values[Index] = Tier.Base;
		}
		return Out;
	}

	// ⭐⭐ 份额走途径**已有**的 `GetAttributeWeight()` ——
	//    ⚠️ 它自己会乘上主属性乘数（专精 1.00 / 双修 1.15 / 全面 1.10），
	//    ⭐ 所以这里**不要再乘一次**。
	//
	// ⚠️ 于是双修途径的四维合计会比专精高 15%（172 vs 160）——
	//    ⭐⭐ 那是 `GetAttributeShareMultiplier` 的既有设计（用户定的次序），
	//       **不是这里算漏了**。
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		const EAttribute Attribute = (EAttribute)Index;
		Out.Values[Index] =
			Tier.Base + Tier.Budget * Def->GetAttributeWeight(Attribute);
	}

	return Out;
}

FString GetAncientCivilizationName(FName PathwayId)
{
	// ⭐ 按神话原典配（XY-8，2026-09-21 用户定稿）
	static const TMap<FName, FString> Names = []()
	{
		TMap<FName, FString> Out;
		Out.Add(TEXT("Path.Yog"),     TEXT("亚狄斯"));             // ⏳ 暂用 —— 原典里犹格没有固定居所
		Out.Add(TEXT("Path.Slumber"), TEXT("拉莱耶"));             // 克苏鲁沉睡的海底之城（用户点名）
		Out.Add(TEXT("Path.Yellow"),  TEXT("卡尔克萨"));           // 黄衣之王的城
		Out.Add(TEXT("Path.Deep"),    TEXT("伊哈·恩斯雷"));        // 深潜者的海底之城
		Out.Add(TEXT("Path.Wind"),    TEXT("波瑞亚"));             // 伊塔库亚行走的极北之地
		Out.Add(TEXT("Path.Ember"),   TEXT("福马尔哈特"));         // 克图格亚居住的那颗星
		Out.Add(TEXT("Path.Torpor"),  TEXT("恩盖伊"));             // 察陶古亚栖身的黑暗地窟
		Out.Add(TEXT("Path.Scale"),   TEXT("瓦卢西亚"));           // 伊格：蛇人的古国
		Out.Add(TEXT("Path.Gaze"),    TEXT("斯特雷戈伊卡瓦尔"));   // 格赫罗斯：供奉它的黑石之地
		return Out;
	}();

	const FString* Found = Names.Find(PathwayId);
	return Found ? *Found : FString();
}

} // namespace XWPantheonContent
