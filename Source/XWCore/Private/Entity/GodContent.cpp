// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/GodTypes.h"

// ⚠️ 只为 `(uint8)EBattleEvent::X` —— ⭐ `FEffectOp::ListenEvent` 存 uint8，
//    是为了不让 `Entity/SkillOps.h` 反向依赖 `World/`。
#include "World/BattleEffects.h"

// ⭐ 状态定义表 —— ⚠️ 加载校验要拿它挡住表外的状态名
#include "Entity/StatusTable.h"

#include <initializer_list>
#include "Core/XWText.h"


const TCHAR* GetGodStateName(EGodState State)
{
	switch (State)
	{
	case EGodState::Outer:  return XWText::Ptr(TEXT("Enum.EGodState.Outer"));
	case EGodState::Elder:  return XWText::Ptr(TEXT("Enum.EGodState.Elder"));
	case EGodState::Fallen: return XWText::Ptr(TEXT("Enum.EGodState.Fallen"));
	default:                return XWText::Ptr(TEXT("Enum.EGodState.Default"));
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
	//    ⭐⭐ 一份特质对一个准神名额（`GetSequenceQuota(QuasiGod) == 1`）—— 自洽。
	struct FEntry { const TCHAR* Path; const TCHAR* Key; };
	static const FEntry Table[] = {
		// 犹格索托斯 —— 没有开头也没有尽头，万门共一枢
		{ TEXT("Path.Yog"),     TEXT("God.Yog.Trait") },
		// 克苏鲁 —— 它睡着的时候，梦是真的
		{ TEXT("Path.Slumber"), TEXT("God.Slumber.Trait") },
		// 哈斯塔 —— 读过它名字的人会不停重复它
		{ TEXT("Path.Yellow"),  TEXT("God.Yellow.Trait") },
		// 达贡 —— 血里涨落着不属于自己的海
		{ TEXT("Path.Deep"),    TEXT("God.Deep.Trait") },
		// 伊塔库亚 —— 走过的地方留不下脚印
		{ TEXT("Path.Wind"),    TEXT("God.Wind.Trait") },
		// 克图格亚 —— 熄灭之后仍然在烧
		{ TEXT("Path.Ember"),   TEXT("God.Ember.Trait") },
		// 察陶古亚 —— 停下来的那段时间不算时间
		{ TEXT("Path.Torpor"),  TEXT("God.Torpor.Trait") },
		// 伊格 —— 舍掉一层自己才能往前
		{ TEXT("Path.Scale"),   TEXT("God.Scale.Trait") },
		// 格赫罗斯 —— 被它看着的东西会慢下来
		{ TEXT("Path.Gaze"),    TEXT("God.Gaze.Trait") },
	};

	for (const FEntry& Entry : Table)
	{
		if (Pathway == FName(Entry.Path))
		{
			const FString Name = XWText::Str(Entry.Key);
			return Index == 0
				? Name
				: XWText::Fmt(TEXT("God.TraitNumbered"), TEXT("Name"), FText::FromString(Name), TEXT("Index"), XWText::Int(Index + 1));
		}
	}

	// ⚠️ 表里没有的途径（将来新加的神）——
	//    ⭐ 退回一个**看得出是没配名字**的串，别静悄悄地给个漂亮名字。
	return FString::Printf(TEXT("Unnamed trait (%s)"), *Pathway.ToString());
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
		return XWText::Fmt(TEXT("God.Title.Low"), TEXT("Word"), FText::FromString(Pathway.PathwayWord));
	case ESequenceRank::MidExtraordinary:
		return XWText::Fmt(TEXT("God.Title.Mid"), TEXT("Word"), FText::FromString(Pathway.PathwayWord));
	case ESequenceRank::HighExtraordinary:
		return XWText::Fmt(TEXT("God.Title.High"), TEXT("Word"), FText::FromString(Pathway.PathwayWord));
	case ESequenceRank::Saint:
		return Pathway.SaintTitle;
	case ESequenceRank::Angel:
		return XWText::Fmt(TEXT("God.Title.Angel"), TEXT("Word"), FText::FromString(Pathway.AngelWord));

	case ESequenceRank::QuasiGod:
		// ⭐⭐⭐ 准神**没有固定称号** —— 它 = 所容纳特质的名字，因人而异。
		//    ⚠️ 一旦填成常量，「特质是你的形状」这条设定就退回成
		//       一张晋升门票。
		return GetTraitNameFor(Pathway.Id, 0);

	case ESequenceRank::Mortal: return XWText::Str(TEXT("Enum.ESequenceRank.Mortal"));
	case ESequenceRank::God:    return Pathway.GodName;
	default:                    return FString();
	}
}

const TCHAR* GetGodPresenceName(EGodPresence Presence)
{
	switch (Presence)
	{
	case EGodPresence::Beyond:  return XWText::Ptr(TEXT("Enum.EGodPresence.Beyond"));
	case EGodPresence::Star:    return XWText::Ptr(TEXT("Enum.EGodPresence.Star"));
	default:                    return XWText::Ptr(TEXT("Enum.EGodPresence.Default"));
	}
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

			for (int32 R = (int32)ER::LowExtraordinary; R <= (int32)ER::QuasiGod; ++R)
			{
				D.Ranks[PathwayRankIndex((ER)R)].Title = GetSequenceTitle(D, (ER)R);
			}

			// ⏳ 特色区域全部留空 —— 用户 2026-09-20「待定，建筑那里再考虑」。🔗 Q-020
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
				TEXT("Path.Yog"), XWText::Ptr(TEXT("God.Yog.Name")), XWText::Ptr(TEXT("God.Yog.God")),
				XWText::Ptr(TEXT("God.Yog.Flavor")),
				XWText::Ptr(TEXT("God.Yog.PathwayWord")), XWText::Ptr(TEXT("God.Yog.SaintTitle")), XWText::Ptr(TEXT("God.Yog.AngelWord")),
				XWText::Ptr(TEXT("God.Yog.WingName")), XWText::Ptr(TEXT("God.Yog.WingDesc")),
				0.35f, 0.10f, 0.35f, 0.20f, 2);

			// ⭐ 照搬率土 `奇门遁甲`（id 200279）：A 级 / 主动 / 距 5 /
			//    目标「自己」/ 发动 30%→65%，⚠️ 全文无括注 —— **它不产生数值，只转发**。
			//
			// ⚠️⚠️ **禁同名**（用户 2026-09-20 定）：原文「除自身外」指的是
			//    **这一次施法的人**，不是这条术式 —— ⭐⭐ 两个门之钥对打时
			//    A 能选中 B 的同名主技能，B 那条再选回 A，**无限递归**。
			//    ⚠️ `FBattleEffects::MaxDispatchDepth` 拦得住崩溃，**但那是程序兜底不是规则**。
			//
			// ⏳ 「跳过全部准备回合」现在**无物可跳**（🔗 旧 H-58）。
			//    ⭐ 用户：「之后会有啊术式库里很多」——**留着**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Yog.Signature"), XWText::Ptr(TEXT("God.Yog.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::Self, 0.65f,
				EScalingAttribute::None,
				XWText::Ptr(TEXT("God.Yog.Signature.Effect")));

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
				TEXT("Skill.Yog.Domain"), XWText::Ptr(TEXT("God.Yog.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Yog.Domain.Effect")));

			D.Domain.Ops = {
				Flag(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("AllAttributes"), -0.15f),
					 EOpFlags::PersistToEnd),
				Flag(ModifyRange(EOpTarget::AllyGroup, +1, TEXT("SkillRange")),
					 EOpFlags::PersistToEnd),
			};

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Yog.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Yog.Saint1.Name")), XWText::Ptr(TEXT("God.Yog.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Yog.Saint2.Name")),
				XWText::Ptr(TEXT("God.Yog.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Yog.Saint3.Name")),
				XWText::Ptr(TEXT("God.Yog.Saint3.Effect")),
				EScalingAttribute::Intelligence);

			// ⭐ 翻成指令（R24）。⚠️ 与上面每条 `Effect` 原文并排读。
			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Intelligence"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `IgnoreAttribute` 的**第一个使用者** —— R23 时它还是零调用。
			D.SaintMutation.Entries[1].Ops = {
				Flag(IgnoreAttribute(EOpTarget::Self, TEXT("Intelligence"), 0.10f,
									 EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⚠️ 「我方对其的首次攻击无视规避」用一个**标记状态**表达 ——
			//    ⭐ 规则写在状态定义里，⏳ 而那张「状态定义表」还没建。
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
				{
					ModifyDamageDealt(EOpTarget::EnemySingle, -0.20f),
					ApplyStatus(EOpTarget::EnemySingle, TEXT("Mark.Exposed"), 0.0f, 1),
				}),
			};

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Yog.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Yog.Mythic.Effect"));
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
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("AllAttributes"), -0.12f),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Yog.Outside1")),
				XWText::Ptr(TEXT("God.Yog.Outside2")),
				XWText::Ptr(TEXT("God.Yog.Outside3")),
				XWText::Ptr(TEXT("God.Yog.Outside4")),
				XWText::Ptr(TEXT("God.Yog.Outside5")),
				XWText::Ptr(TEXT("God.Yog.Outside6")));
		}

		// ===================================================================
		// ② Path.Slumber · 沉梦 · 克苏鲁
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Slumber"), XWText::Ptr(TEXT("God.Slumber.Name")), XWText::Ptr(TEXT("God.Slumber.God")),
				XWText::Ptr(TEXT("God.Slumber.Flavor")),
				XWText::Ptr(TEXT("God.Slumber.PathwayWord")), XWText::Ptr(TEXT("God.Slumber.SaintTitle")), XWText::Ptr(TEXT("God.Slumber.AngelWord")),
				XWText::Ptr(TEXT("God.Slumber.WingName")), XWText::Ptr(TEXT("God.Slumber.WingDesc")),
				0.10f, 0.20f, 0.55f, 0.15f, 1);

			// ⭐ 照搬 `奇佐鬼谋`（200692）：S / **自带** / 主动 / 距 5 /
			//    敌军群体 2 目标 / 发动 35%
			// ⚠️ 原先选的是 `浑水摸鱼`，⭐ 2026-09-20 用户定「自带的才能当主技能」，
			//    而那一条是**拆解**出来的 —— 换掉。
			D.SignatureSkill = Skill(
				TEXT("Skill.Slumber.Signature"), XWText::Ptr(TEXT("God.Slumber.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.35f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Slumber.Signature.Effect")));

			// ⚠️ 「随机陷入四种控制之一」用**状态组名**表达（缺口 ②）——
			//    ⭐ `控制组.混乱暴走怯战犹豫` 是一组，执行器从组里随机抽一个。
			D.SignatureSkill.Ops = {
				ModifyAttribute(EOpTarget::Self,       TEXT("Intelligence"), +0.22f),
				ModifyAttribute(EOpTarget::AllySingle, TEXT("Intelligence"), +0.22f),
				ApplyStatus(EOpTarget::EnemyGroup, TEXT("ControlGroup.ConfusionRampageCowedHesitate"), 0.0f, 2),
			};

			// ⭐ 照搬 `明其虚实`（200737）：S / **自带** / 指挥 / 距 5 /
			//    敌军群体 2 目标 / 不掷
			// ⚠️ 原先选的是 `反计之策`（拆解），同上换掉。
			//    ⭐ 换来的这条**更贴**：它多了「每回合叠加的智力侵蚀」——**越睡越深**。
			D.Domain = Skill(
				TEXT("Skill.Slumber.Domain"), XWText::Ptr(TEXT("God.Slumber.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Slumber.Domain.Effect")));

			D.Domain.Ops = {
				Flag(Grow(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("Intelligence"), -0.06f),
						  EValueGrowth::PerRound, -0.06f),
					 EOpFlags::PersistToEnd),
				If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("Hesitate")),
				   EOpCondition::RoundAtMost, 3.0f),
			};

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Slumber.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Slumber.Saint1.Name")), XWText::Ptr(TEXT("God.Slumber.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Slumber.Saint2.Name")), XWText::Ptr(TEXT("God.Slumber.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Slumber.Saint3.Name")),
				XWText::Ptr(TEXT("God.Slumber.Saint3.Effect")),
				EScalingAttribute::Intelligence);

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.10f, EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Intelligence"), +0.25f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			{
				FEffectOp Bleed = Damage(EOpTarget::EnemySingle, 0.05f);
				Bleed.Source = EMagnitudeSource::PercentOfMaxTroops;
				Bleed = If(Bleed, EOpCondition::TargetHasStatus, 0.0f, TEXT("ControlGroup.Any"));

				D.SaintMutation.Entries[2].Ops = {
					Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin, { Bleed }),
				};
			}

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Slumber.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Slumber.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.08f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("Confusion"), 0.0f, 1),
						 EOpCondition::Chance, 0.50f) }),
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("Intelligence"), -0.25f),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Slumber.Outside1")),
				XWText::Ptr(TEXT("God.Slumber.Outside2")),
				XWText::Ptr(TEXT("God.Slumber.Outside3")),
				XWText::Ptr(TEXT("God.Slumber.Outside4")),
				XWText::Ptr(TEXT("God.Slumber.Outside5")),
				XWText::Ptr(TEXT("God.Slumber.Outside6")));
		}

		// ===================================================================
		// ③ Path.Yellow · 黄印 · 哈斯塔
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Yellow"), XWText::Ptr(TEXT("God.Yellow.Name")), XWText::Ptr(TEXT("God.Yellow.God")),
				XWText::Ptr(TEXT("God.Yellow.Flavor")),
				XWText::Ptr(TEXT("God.Yellow.PathwayWord")), XWText::Ptr(TEXT("God.Yellow.SaintTitle")), XWText::Ptr(TEXT("God.Yellow.AngelWord")),
				XWText::Ptr(TEXT("God.Yellow.WingName")), XWText::Ptr(TEXT("God.Yellow.WingDesc")),
				0.40f, 0.10f, 0.20f, 0.30f, 2);

			// ⭐ 照搬 `银龙冲阵`（200021）：S / 主动 / 距 5 / 敌军单体 / 发动 50%
			D.SignatureSkill = Skill(
				TEXT("Skill.Yellow.Signature"), XWText::Ptr(TEXT("God.Yellow.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::EnemySingle, 0.50f,
				EScalingAttribute::Strength,
				XWText::Ptr(TEXT("God.Yellow.Signature.Effect")));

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
				TEXT("Skill.Yellow.Domain"), XWText::Ptr(TEXT("God.Yellow.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Yellow.Domain.Effect")));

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

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Yellow.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Yellow.Saint1.Name")),
				XWText::Ptr(TEXT("God.Yellow.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Yellow.Saint2.Name")), XWText::Ptr(TEXT("God.Yellow.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Yellow.Saint3.Name")),
				XWText::Ptr(TEXT("God.Yellow.Saint3.Effect")));

			// ⚠️ 「主动**及**追击」是**两个**过滤器 —— ⭐ 条件不做「或」，
			//    所以**拆成两条 op**（模板 §1.2b 之外的那条同样规矩）。
			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageDealt(EOpTarget::Self, +0.10f, EDamageFilter::ActiveSkill),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
				Flag(ModifyDamageDealt(EOpTarget::Self, +0.10f, EDamageFilter::PursuitSkill),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Strength"), +0.20f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐ 「叠印」—— ⚠️ 目标是**被打的那一个**（`TriggerTarget`），不是来源。
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::DamageApplied,
					{ Flag(Stacks(ModifyDamageTaken(EOpTarget::TriggerTarget, +0.03f), 8),
						   EOpFlags::PersistToEnd) },
					ETriggerCountUnit::PerHitTarget),
			};

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Yellow.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Yellow.Mythic.Effect"));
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
				XWText::Ptr(TEXT("God.Yellow.Outside1")),
				XWText::Ptr(TEXT("God.Yellow.Outside2")),
				XWText::Ptr(TEXT("God.Yellow.Outside3")),
				XWText::Ptr(TEXT("God.Yellow.Outside4")),
				XWText::Ptr(TEXT("God.Yellow.Outside5")),
				XWText::Ptr(TEXT("God.Yellow.Outside6")));
		}

		// ===================================================================
		// ④ Path.Deep · 潮汐 · 达贡
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Deep"), XWText::Ptr(TEXT("God.Deep.Name")), XWText::Ptr(TEXT("God.Deep.God")),
				XWText::Ptr(TEXT("God.Deep.Flavor")),
				XWText::Ptr(TEXT("God.Deep.PathwayWord")), XWText::Ptr(TEXT("God.Deep.SaintTitle")), XWText::Ptr(TEXT("God.Deep.AngelWord")),
				XWText::Ptr(TEXT("God.Deep.WingName")), XWText::Ptr(TEXT("God.Deep.WingDesc")),
				0.30f, 0.40f, 0.20f, 0.10f, 2);

			// ⭐ 照搬 `自擅江表`（200283）：S / 主动 / 距 5 / 敌我群体 / 发动 50%
			//    ⚠️ 「对友军群体发动攻击」是原文就有的**代价** —— 涨潮先淹自己人。照留。
			D.SignatureSkill = Skill(
				TEXT("Skill.Deep.Signature"), XWText::Ptr(TEXT("God.Deep.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.50f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Deep.Signature.Effect")));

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
				TEXT("Skill.Deep.Domain"), XWText::Ptr(TEXT("God.Deep.Domain.Name")),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Deep.Domain.Effect")));

			{
				FEffectOp H = If(Heal(EOpTarget::AllyGroup, 0.90f),
								 EOpCondition::Chance, 0.80f);
				H.ListenEvent = (uint8)EBattleEvent::RoundBegin;   // ⭐ 缺口 ⑧：说清挂哪个节点
				D.Domain.Ops = { H };
			}

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Deep.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Deep.Saint1.Name")), XWText::Ptr(TEXT("God.Deep.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Deep.Saint2.Name")), XWText::Ptr(TEXT("God.Deep.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Deep.Saint3.Name")),
				XWText::Ptr(TEXT("God.Deep.Saint3.Effect")));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Endurance"), +0.25f),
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
			D.MythicForm.Name = XWText::Ptr(TEXT("God.Deep.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Deep.Mythic.Effect"));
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
				XWText::Ptr(TEXT("God.Deep.Outside1")),
				XWText::Ptr(TEXT("God.Deep.Outside2")),
				XWText::Ptr(TEXT("God.Deep.Outside3")),
				XWText::Ptr(TEXT("God.Deep.Outside4")),
				XWText::Ptr(TEXT("God.Deep.Outside5")),
				XWText::Ptr(TEXT("God.Deep.Outside6")));
		}

		// ===================================================================
		// ⑤ Path.Wind · 步风 · 伊塔库亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Wind"), XWText::Ptr(TEXT("God.Wind.Name")), XWText::Ptr(TEXT("God.Wind.God")),
				XWText::Ptr(TEXT("God.Wind.Flavor")),
				XWText::Ptr(TEXT("God.Wind.PathwayWord")), XWText::Ptr(TEXT("God.Wind.SaintTitle")), XWText::Ptr(TEXT("God.Wind.AngelWord")),
				XWText::Ptr(TEXT("God.Wind.WingName")), XWText::Ptr(TEXT("God.Wind.WingDesc")),
				0.25f, 0.10f, 0.15f, 0.50f, 1);

			// ⭐ 照搬 `万军取首`（200292）：S / 追击 / **无距离** / 攻击目标 / 发动 40%
			//    ⚠️ 原文打「敌方**大营**」—— ⭐ 本作站位是前/中/后，映射为**后军位**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Wind.Signature"), XWText::Ptr(TEXT("God.Wind.Signature.Name")),
				ESkillType::Pursuit, 0, ETargetGroup::AttackTarget, 0.40f,
				EScalingAttribute::Agility,
				XWText::Ptr(TEXT("God.Wind.Signature.Effect")));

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
				TEXT("Skill.Wind.Domain"), XWText::Ptr(TEXT("God.Wind.Domain.Name")),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Wind.Domain.Effect")));

			D.Domain.Ops = {
				// ⚠️ +12 是**点数**不是百分比 —— ⭐ 所以 `Source = Literal`
				If(ModifyAttribute(EOpTarget::AllyGroup, TEXT("Agility"), +12.0f,
								   EMagnitudeSource::Literal),
				   EOpCondition::RoundAtMost, 3.0f),
				If(If(ExtraAction(EOpTarget::AllyGroup, 1, TEXT("BasicAttack")),
					  EOpCondition::RoundAtMost, 3.0f),
				   EOpCondition::Chance, 0.70f),
			};

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Wind.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Wind.Saint1.Name")), XWText::Ptr(TEXT("God.Wind.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Wind.Saint2.Name")), XWText::Ptr(TEXT("God.Wind.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Wind.Saint3.Name")),
				XWText::Ptr(TEXT("God.Wind.Saint3.Effect")));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Agility"), +0.25f),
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
				   EOpCondition::AttributeHighest, 0.0f, TEXT("Agility")),
			};

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Wind.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Wind.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.12f;
			D.MythicForm.AutoReleaseRatio    = 0.25f;

			// ⚠️ 「普攻必定触发追击」是一条**规则改变**，不是数值 ——
			//    ⭐ 用标记状态表达，规则写在状态定义里（⏳ 那张表还没建）。
			D.MythicForm.Ops = {
				ExtraAction(EOpTarget::Self, 2, TEXT("FullTurn")),
				ApplyStatus(EOpTarget::Self, TEXT("Mark.PursuitCertain"), 0.0f, 1,
							EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Wind.Outside1")),
				XWText::Ptr(TEXT("God.Wind.Outside2")),
				XWText::Ptr(TEXT("God.Wind.Outside3")),
				XWText::Ptr(TEXT("God.Wind.Outside4")),
				XWText::Ptr(TEXT("God.Wind.Outside5")),
				XWText::Ptr(TEXT("God.Wind.Outside6")));
		}

		// ===================================================================
		// ⑥ Path.Ember · 余烬 · 克图格亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Ember"), XWText::Ptr(TEXT("God.Ember.Name")), XWText::Ptr(TEXT("God.Ember.God")),
				XWText::Ptr(TEXT("God.Ember.Flavor")),
				XWText::Ptr(TEXT("God.Ember.PathwayWord")), XWText::Ptr(TEXT("God.Ember.SaintTitle")), XWText::Ptr(TEXT("God.Ember.AngelWord")),
				XWText::Ptr(TEXT("God.Ember.WingName")), XWText::Ptr(TEXT("God.Ember.WingDesc")),
				0.20f, 0.10f, 0.40f, 0.30f, 2);

			// ⭐ 照搬 `烈火焚舟`（200251）：S / 追击 / 无距离 / 攻击目标。
			// ⚠️⚠️ 两处硬冲突：
			//    ① 原文有「使其和相邻的敌军**士气**降低 10.0」——
			//       ⭐ **本作没有士气**（六条自觉偏离之一），**这半句删掉**。
			//    ② 发动几率原值 **120%** —— ⚠️ 本作概率钳在 [0,1]，取 **100%**。
			D.SignatureSkill = Skill(
				TEXT("Skill.Ember.Signature"), XWText::Ptr(TEXT("God.Ember.Signature.Name")),
				ESkillType::Pursuit, 0, ETargetGroup::AttackTarget, 1.00f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Ember.Signature.Effect")));

			// ⭐ 「若目标**未**燃烧 → 点燃；**已**燃烧 → 引爆并烧到相邻」
			//    ⚠️ 前一条要**条件取反**（缺口 ⑤ 的 `bNegate`）。
			D.SignatureSkill.Ops = {
				If(ApplyStatus(EOpTarget::AttackTarget, TEXT("Burn.Ember"), 1.50f, 2),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("Burn.Ember"), /*bNegate*/ true),

				If(DetonateStatus(EOpTarget::AttackTarget, TEXT("Burn.Ember")),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("Burn.Ember")),
				If(ApplyStatus(EOpTarget::AttackTarget, TEXT("Burn.Ember"), 2.70f, 1),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("Burn.Ember")),
				If(ApplyStatus(EOpTarget::Adjacent, TEXT("Burn.Ember"), 2.70f, 1),
				   EOpCondition::TargetHasStatus, 0.0f, TEXT("Burn.Ember")),
			};

			// ⭐ 照搬 `疲兵沮意`（200264）：S / 指挥 / 距 5 / 我军群体 / 不掷
			D.Domain = Skill(
				TEXT("Skill.Ember.Domain"), XWText::Ptr(TEXT("God.Ember.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Ember.Domain.Effect")));

			// ⭐⭐ 三段：每回合叠避锐 → 受伤前花掉一层减伤 → 花掉那一刻点火。
			//    ⚠️ 第三段监听 `StatusConsumed` —— ⭐ 那正是缺口 ⑥ 加的节点之一。
			{
				FEffectOp Stack = ApplyStatus(EOpTarget::AllyGroup, TEXT("Sidestep"), 0.0f, 1);
				Stack.Count = 2;
				Stack.ListenEvent = (uint8)EBattleEvent::RoundBegin;

				FEffectOp Soak = Trigger(EOpTarget::AllyGroup,
					(uint8)EBattleEvent::BeforeDamage,
					{
						ConsumeStatus(EOpTarget::Self, TEXT("Sidestep"), 1),
						ModifyDamageTaken(EOpTarget::Self, -0.10f),
					});
				Soak = If(Soak, EOpCondition::SelfHasStatus, 0.0f, TEXT("Sidestep"));

				FEffectOp Ignite = Trigger(EOpTarget::Self,
					(uint8)EBattleEvent::StatusConsumed,
					{ ApplyStatus(EOpTarget::EnemySingle, TEXT("Burn.Spark"), 1.50f, 1) });
				Ignite.Tag = TEXT("Sidestep");
				Ignite = If(Ignite, EOpCondition::Chance, 0.50f);
				Ignite = Grow(Ignite, EValueGrowth::PerCast, +0.80f);

				D.Domain.Ops = { Stack, Soak, Ignite };
			}

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Ember.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Ember.Saint1.Name")), XWText::Ptr(TEXT("God.Ember.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Ember.Saint2.Name")),
				XWText::Ptr(TEXT("God.Ember.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Ember.Saint3.Name")),
				XWText::Ptr(TEXT("God.Ember.Saint3.Effect")));

			// ⚠️ 「燃烧」比 `DamageOverTime` 窄 —— ⭐ 用 `Filter` 定大类、`Tag` 收窄。
			{
				FEffectOp Burn = ModifyDamageDealt(EOpTarget::Self, +0.20f,
												   EDamageFilter::DamageOverTime);
				Burn.Tag = TEXT("Burn");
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
				Back.Tag = TEXT("Burn");
				D.SaintMutation.Entries[2].Ops = { Back };
			}

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Ember.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Ember.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ Flag(ApplyStatus(EOpTarget::EnemyGroup, TEXT("Burn.Blaze"), 2.00f, 1),
						   EOpFlags::Undispellable) }),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Ember.Outside1")),
				XWText::Ptr(TEXT("God.Ember.Outside2")),
				XWText::Ptr(TEXT("God.Ember.Outside3")),
				XWText::Ptr(TEXT("God.Ember.Outside4")),
				XWText::Ptr(TEXT("God.Ember.Outside5")),
				XWText::Ptr(TEXT("God.Ember.Outside6")));
		}

		// ===================================================================
		// ⑦ Path.Torpor · 久蛰 · 察陶古亚
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Torpor"), XWText::Ptr(TEXT("God.Torpor.Name")), XWText::Ptr(TEXT("God.Torpor.God")),
				XWText::Ptr(TEXT("God.Torpor.Flavor")),
				XWText::Ptr(TEXT("God.Torpor.PathwayWord")), XWText::Ptr(TEXT("God.Torpor.SaintTitle")), XWText::Ptr(TEXT("God.Torpor.AngelWord")),
				XWText::Ptr(TEXT("God.Torpor.WingName")), XWText::Ptr(TEXT("God.Torpor.WingDesc")),
				0.15f, 0.55f, 0.20f, 0.10f, 1);

			// ⭐ 照搬 `樊渊泅囚`（200769）：S / **自带** / 主动 / 距 5 /
			//    敌军群体 3 目标 / 发动 40%
			// ⚠️ 原先选的是 `十面埋伏`（拆解），⭐ 2026-09-20 换成自带的。
			// ⭐ 「1 回合准备」正是**蛰伏**，⚠️ 而它是**物理**猛攻不是策略 ——
			//    这对久蛰反而合理：耐力专精，冰不是法术，是压上来的重量。
			D.SignatureSkill = Skill(
				TEXT("Skill.Torpor.Signature"), XWText::Ptr(TEXT("God.Torpor.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.40f,
				EScalingAttribute::Endurance,
				XWText::Ptr(TEXT("God.Torpor.Signature.Effect")));

			D.SignatureSkill.PrepareRounds = 1;   // ⭐ 1 回合准备 = 蛰伏
			D.SignatureSkill.Ops = {
				Damage(EOpTarget::EnemyGroup, 1.90f),
				ApplyStatus(EOpTarget::EnemyGroup, TEXT("Hesitate"), 0.0f, 1),
			};

			// ⭐ 照搬 `白衣渡江`（200648）：S / **自带** / 指挥 / 距 5 /
			//    敌军群体 2 目标 / 不掷
			// ⚠️ 原先选的是 `战必断金`（拆解），同上换掉。
			//    ⭐⭐ 换来的这条**更贴**：冻两回合，解冻那一下**总爆发** ——
			//       冰封之后突然碎裂。
			D.Domain = Skill(
				TEXT("Skill.Torpor.Domain"), XWText::Ptr(TEXT("God.Torpor.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::EnemyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Torpor.Domain.Effect")));

			// ⭐ 冻两回合 → 第 3 回合总爆发。⚠️ 爆发那一下**每场只来一次**。
			D.Domain.Ops = {
				// ⚠️⚠️ R23 这里写的是 `无法普攻` —— ⭐ 那是我随手编的同义词。
				//    参照 §4-一 里它有**正名**：**怯战**（无法进行普通攻击）。
				//    ⭐⭐ 2026-09-20 建状态定义表时当场逮到，
				//       现在加载校验会拒绝表外的状态名。
				If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("Cowed")),
				   EOpCondition::RoundAtMost, 2.0f),
				If(Flag(Damage(EOpTarget::EnemyGroup, 2.15f),
						EOpFlags::IsStrategy | EOpFlags::IgnoreEvasion | EOpFlags::OncePerBattle),
				   EOpCondition::RoundAtLeast, 3.0f),
			};

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Torpor.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Torpor.Saint1.Name")), XWText::Ptr(TEXT("God.Torpor.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Torpor.Saint2.Name")), XWText::Ptr(TEXT("God.Torpor.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Torpor.Saint3.Name")),
				XWText::Ptr(TEXT("God.Torpor.Saint3.Effect")));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.15f, EDamageFilter::BasicAttack),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(If(ModifyDamageTaken(EOpTarget::Self, -0.15f),
						EOpCondition::SelfHasStatus, 0.0f, TEXT("ControlGroup.Any")),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⭐⭐ `ModifyStatusDuration` 的**唯一使用者** —— R24 为它加的动词。
			D.SaintMutation.Entries[2].Ops = {
				Flag(ModifyStatusDuration(EOpTarget::Self, +1, TEXT("ControlGroup.Any")),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Torpor.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Torpor.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.12f;
			D.MythicForm.AutoReleaseRatio    = 0.25f;

			D.MythicForm.Ops = {
				ModifyAttribute(EOpTarget::EnemyGroup, TEXT("Agility"), -0.50f),
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ If(ApplyStatus(EOpTarget::EnemyGroup, TEXT("Mark.SkipTurn"), 0.0f, 1),
						 EOpCondition::Chance, 0.40f) }),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Torpor.Outside1")),
				XWText::Ptr(TEXT("God.Torpor.Outside2")),
				XWText::Ptr(TEXT("God.Torpor.Outside3")),
				XWText::Ptr(TEXT("God.Torpor.Outside4")),
				XWText::Ptr(TEXT("God.Torpor.Outside5")),
				XWText::Ptr(TEXT("God.Torpor.Outside6")));
		}

		// ===================================================================
		// ⑧ Path.Scale · 褪鳞 · 伊格
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Scale"), XWText::Ptr(TEXT("God.Scale.Name")), XWText::Ptr(TEXT("God.Scale.God")),
				XWText::Ptr(TEXT("God.Scale.Flavor")),
				XWText::Ptr(TEXT("God.Scale.PathwayWord")), XWText::Ptr(TEXT("God.Scale.SaintTitle")), XWText::Ptr(TEXT("God.Scale.AngelWord")),
				XWText::Ptr(TEXT("God.Scale.WingName")), XWText::Ptr(TEXT("God.Scale.WingDesc")),
				0.20f, 0.35f, 0.15f, 0.30f, 2);

			// ⭐ 照搬 `九锡黄龙`（200030）：S / 主动 / 距 3 / 我军群体 3 目标 / 发动 25%~35%
			//    ⭐ 缩放属性是**无** —— 它既不造伤害也不产生数值，只移除与免疫。
			D.SignatureSkill = Skill(
				TEXT("Skill.Scale.Signature"), XWText::Ptr(TEXT("God.Scale.Signature.Name")),
				ESkillType::Active, 3, ETargetGroup::AllyGroup, 0.35f,
				EScalingAttribute::None,
				XWText::Ptr(TEXT("God.Scale.Signature.Effect")));

			D.SignatureSkill.Ops = {
				RemoveStatus(EOpTarget::AllyGroup, TEXT("Harmful")),
				ApplyStatus(EOpTarget::AllyGroup, TEXT("Evade"), 0.0f, 2),
			};

			// ⭐ 照搬 `皇裔流离`（200016）：S / 指挥 / 距 3 / 我军群体 3 目标 / 不掷
			D.Domain = Skill(
				TEXT("Skill.Scale.Domain"), XWText::Ptr(TEXT("God.Scale.Domain.Name")),
				ESkillType::Command, 3, ETargetGroup::AllyGroup, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Scale.Domain.Effect")));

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

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Scale.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Scale.Saint1.Name")), XWText::Ptr(TEXT("God.Scale.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Scale.Saint2.Name")), XWText::Ptr(TEXT("God.Scale.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Scale.Saint3.Name")),
				XWText::Ptr(TEXT("God.Scale.Saint3.Effect")));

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

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Scale.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Scale.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ RemoveStatus(EOpTarget::Self, TEXT("Harmful")) }),
				ModifyDamageTaken(EOpTarget::Self, -0.35f),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Scale.Outside1")),
				XWText::Ptr(TEXT("God.Scale.Outside2")),
				XWText::Ptr(TEXT("God.Scale.Outside3")),
				XWText::Ptr(TEXT("God.Scale.Outside4")),
				XWText::Ptr(TEXT("God.Scale.Outside5")),
				XWText::Ptr(TEXT("God.Scale.Outside6")));
		}

		// ===================================================================
		// ⑨ Path.Gaze · 石瞳 · 格赫罗斯
		// ===================================================================
		{
			FPathwayDef& D = Add(
				TEXT("Path.Gaze"), XWText::Ptr(TEXT("God.Gaze.Name")), XWText::Ptr(TEXT("God.Gaze.God")),
				XWText::Ptr(TEXT("God.Gaze.Flavor")),
				XWText::Ptr(TEXT("God.Gaze.PathwayWord")), XWText::Ptr(TEXT("God.Gaze.SaintTitle")), XWText::Ptr(TEXT("God.Gaze.AngelWord")),
				XWText::Ptr(TEXT("God.Gaze.WingName")), XWText::Ptr(TEXT("God.Gaze.WingDesc")),
				0.10f, 0.30f, 0.40f, 0.20f, 2);

			// ⭐ 照搬 `密谋定蜀`（200693）：S / 主动 / 距 5 / 敌军群体 2 目标 / 发动 35%
			D.SignatureSkill = Skill(
				TEXT("Skill.Gaze.Signature"), XWText::Ptr(TEXT("God.Gaze.Signature.Name")),
				ESkillType::Active, 5, ETargetGroup::EnemyGroup, 0.35f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Gaze.Signature.Effect")));

			// ⭐ 第三条监听 `PursuitAttempted` —— ⚠️ 「**试图**发动追击」，
			//    发没发出来都算，⭐ 所以消耗时机是 `OnAttempt`（参照 §3-十三）。
			{
				FEffectOp Curse = Trigger(EOpTarget::EnemyGroup,
					(uint8)EBattleEvent::PursuitAttempted,
					{ Flag(Damage(EOpTarget::TriggerSource, 1.33f), EOpFlags::IsStrategy) });
				Curse.Tag = TEXT("Hex");
				Curse.Count = 2;
				Curse.Consume = ETriggerConsume::OnAttempt;

				D.SignatureSkill.Ops = {
					ModifyDamageDealt(EOpTarget::EnemyGroup, -0.30f),
					ApplyStatus(EOpTarget::EnemyGroup, TEXT("Panic"), 1.43f, 2),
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
				TEXT("Skill.Gaze.Domain"), XWText::Ptr(TEXT("God.Gaze.Domain.Name")),
				ESkillType::Command, 5, ETargetGroup::Self, 1.0f,
				EScalingAttribute::Intelligence,
				XWText::Ptr(TEXT("God.Gaze.Domain.Effect")));

			// ⭐ 「已行动的敌军受伤后」→ 条件 `TargetHasActed`；
			//    「重复两次，每次独立判定」→ `Count = 2`，⚠️ 条件逐次判。
			{
				FEffectOp T = Trigger(EOpTarget::EnemyGroup,
					(uint8)EBattleEvent::DamageApplied,
					// ⚠️⚠️ R23 这里写的是 `TriggerSource`（打人的那一个）——**错的**。
				//    ⭐ 原文是「已行动的敌军受到伤害后，令**目标**属性下降」，
				//       那个「目标」是**挨打的敌人**。⭐⭐ 写成来源的话它会去削自己人。
				//    ⭐ 2026-09-20 翻异化时逮到，同一轮补了 `TriggerTarget`。
				{ ModifyAttribute(EOpTarget::TriggerTarget, TEXT("AllAttributes"), -6.0f,
									  EMagnitudeSource::Literal) });
				T = If(T, EOpCondition::Chance, 0.50f);
				T = If(T, EOpCondition::TargetHasActed);
				T.Count = 2;
				T.Flags |= EOpFlags::PersistToEnd;
				D.Domain.Ops = { T };
			}

			D.SaintMutation.Name = XWText::Ptr(TEXT("God.Gaze.Saint.Name"));
			D.SaintMutation.Entries[0] = Entry(XWText::Ptr(TEXT("God.Gaze.Saint1.Name")), XWText::Ptr(TEXT("God.Gaze.Saint1.Effect")));
			D.SaintMutation.Entries[1] = Entry(XWText::Ptr(TEXT("God.Gaze.Saint2.Name")), XWText::Ptr(TEXT("God.Gaze.Saint2.Effect")));
			D.SaintMutation.Entries[2] = Entry(XWText::Ptr(TEXT("God.Gaze.Saint3.Name")),
				XWText::Ptr(TEXT("God.Gaze.Saint3.Effect")));

			D.SaintMutation.Entries[0].Ops = {
				Flag(ModifyAttribute(EOpTarget::Self, TEXT("Intelligence"), +0.20f),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			D.SaintMutation.Entries[1].Ops = {
				Flag(ModifyDamageTaken(EOpTarget::Self, -0.10f, EDamageFilter::Strategy),
					 EOpFlags::PersistToEnd | EOpFlags::Beneficial),
			};
			// ⚠️ 「敏捷**视为** 0」是赋值不是增减 —— ⭐ 又一处 `SetInsteadOfAdd`
			D.SaintMutation.Entries[2].Ops = {
				Trigger(EOpTarget::Self, (uint8)EBattleEvent::RoundBegin,
					{ Flag(ModifyAttribute(EOpTarget::EnemySingle, TEXT("Agility"), 0.0f,
										   EMagnitudeSource::Literal),
						   EOpFlags::SetInsteadOfAdd) }),
			};

			D.MythicForm.Name = XWText::Ptr(TEXT("God.Gaze.Mythic.Name"));
			D.MythicForm.Effect = XWText::Ptr(TEXT("God.Gaze.Mythic.Effect"));
			D.MythicForm.DivinityUpkeepRatio = 0.10f;
			D.MythicForm.AutoReleaseRatio    = 0.20f;

			D.MythicForm.Ops = {
				Flag(Grow(ModifyAttribute(EOpTarget::EnemyGroup, TEXT("AllAttributes"), -0.08f),
						  EValueGrowth::PerRound, -0.08f),
					 EOpFlags::PersistToEnd),
			};

			Outside(D,
				XWText::Ptr(TEXT("God.Gaze.Outside1")),
				XWText::Ptr(TEXT("God.Gaze.Outside2")),
				XWText::Ptr(TEXT("God.Gaze.Outside3")),
				XWText::Ptr(TEXT("God.Gaze.Outside4")),
				XWText::Ptr(TEXT("God.Gaze.Outside5")),
				XWText::Ptr(TEXT("God.Gaze.Outside6")));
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
		//      ⭐ 跟 旧 H-13 定的「加载失败**硬失败不回退**」是同一条规矩：
		//      ⭐⭐ 一条配错的术式悷悄悄不生效，比当场炸难查得多。
		for (const FPathwayDef& Def : Out)
		{
			FString Why;

			checkf(ValidateEffectOps(Def.SignatureSkill.Ops, Why),
				TEXT("pathway %s main skill \"%s\" has bad ops: %s"),
				*Def.Id.ToString(), *Def.SignatureSkill.Name, *Why);

			checkf(ValidateEffectOps(Def.Domain.Ops, Why),
				TEXT("pathway %s domain \"%s\" has bad ops: %s"),
				*Def.Id.ToString(), *Def.Domain.Name, *Why);

			// ⭐ R24 起异化与神话形态也翻成了指令，⚠️ 一并校验 ——
			//    不校验的话，那 36 条就是「写了但没人检查」的数据。
			for (int32 E = 0; E < 3; ++E)
			{
				checkf(ValidateEffectOps(Def.SaintMutation.Entries[E].Ops, Why),
					TEXT("pathway %s mutation \"%s\" entry %d \"%s\" has bad ops: %s"),
					*Def.Id.ToString(), *Def.SaintMutation.Name, E,
					*Def.SaintMutation.Entries[E].Name, *Why);
			}

			checkf(ValidateEffectOps(Def.MythicForm.Ops, Why),
				TEXT("pathway %s mythic form \"%s\" has bad ops: %s"),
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
					TEXT("pathway %s %s: %s"), *Def.Id.ToString(), Where, *TagWhy);
			};

			CheckTags(Def.SignatureSkill.Ops, TEXT("signature"));
			CheckTags(Def.Domain.Ops,         TEXT("domain"));
			CheckTags(Def.MythicForm.Ops,     TEXT("mythic form"));
			for (int32 E = 0; E < 3; ++E)
			{
				CheckTags(Def.SaintMutation.Entries[E].Ops, TEXT("mutation entry"));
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
	// ⚠️ 这张表按**途径 Id** 匹配（`FindRelation` 比的是 `FGod::Pathway`）——
	//    ⭐ 神名会随语言变，Id 不会。途径表里没有的神，这里写了也永远匹配不上。
	static const TArray<FPantheonRelation> Table = {
		{ TEXT("Path.Slumber"),   TEXT("Path.Deep"),       true,
		  TEXT("Dagon serves Cthulhu; both of the deep sea") },
		{ TEXT("Path.Slumber"),   TEXT("Path.Gaze"),   true,
		  TEXT("Ghroth is a child of Cthulhu") },
		{ TEXT("Path.Yellow"),   TEXT("Path.Wind"),   true,
		  TEXT("both of wind and sky") },
		{ TEXT("Path.Torpor"), TEXT("Path.Scale"),       true,
		  TEXT("both of the underground and crawling things") },

		// ⚠️ 刻意拉远的
		{ TEXT("Path.Yellow"),   TEXT("Path.Slumber"),     false,
		  TEXT("sworn enemies in the mythos") },
		{ TEXT("Path.Ember"), TEXT("Path.Torpor"),   false,
		  TEXT("living fire against wet mud") },
	};

	return Table;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 神的属性（2026-09-20 用户定，🔗 旧 H-54）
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
	//   ⚠️ 不是拍的 —— 它是**满编准神 ×3**（2100 × 3），
	//      ⭐ 正好对上 2026-09-07 用户给的标定靶子：
	//         「旧日的战力大概是差不多**三个准神组队能打赢**的程度」。
	//
	//   ⚠️⚠️ 锚点是 **2100 不是 2800** —— ⭐ 这里极容易记错（我自己就记错过）：
	//      2800 是**成神门槛**（阶梯的下一格），而
	//      `GetDivinityCeilingForRank(QuasiGod)` 走 `Rank >= QuasiGod`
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
		//    ⏳ 莎布与奈亚本体未落地（🔗 Q-033），现在只有犹格用这一档。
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
	//    不是一个四维全 0 的靶子（🔗 旧 H-54 就是这么来的）。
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
	static const TMap<FName, const TCHAR*> Names = []()
	{
		TMap<FName, const TCHAR*> Out;
		Out.Add(TEXT("Path.Yog"),     TEXT("God.Yog.AncientCiv"));             // ⏳ 暂用 —— 原典里犹格没有固定居所
		Out.Add(TEXT("Path.Slumber"), TEXT("God.Slumber.AncientCiv"));             // 克苏鲁沉睡的海底之城（用户点名）
		Out.Add(TEXT("Path.Yellow"),  TEXT("God.Yellow.AncientCiv"));           // 黄衣之王的城
		Out.Add(TEXT("Path.Deep"),    TEXT("God.Deep.AncientCiv"));        // 深潜者的海底之城
		Out.Add(TEXT("Path.Wind"),    TEXT("God.Wind.AncientCiv"));             // 伊塔库亚行走的极北之地
		Out.Add(TEXT("Path.Ember"),   TEXT("God.Ember.AncientCiv"));         // 克图格亚居住的那颗星
		Out.Add(TEXT("Path.Torpor"),  TEXT("God.Torpor.AncientCiv"));             // 察陶古亚栖身的黑暗地窟
		Out.Add(TEXT("Path.Scale"),   TEXT("God.Scale.AncientCiv"));           // 伊格：蛇人的古国
		Out.Add(TEXT("Path.Gaze"),    TEXT("God.Gaze.AncientCiv"));   // 格赫罗斯：供奉它的黑石之地
		return Out;
	}();

	const TCHAR* const* Found = Names.Find(PathwayId);
	return Found ? XWText::Str(*Found) : FString();
}

} // namespace XWPantheonContent
