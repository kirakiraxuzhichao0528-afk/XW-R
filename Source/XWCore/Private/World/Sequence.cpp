// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Sequence.h"
#include "World/Wonders.h"
#include "World/Mutations.h"
#include "World/Modifiers.h"
#include "Entity/GodTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/BuildingTypes.h"
#include "Core/XWParams.h"
#include "Entity/SequenceTable.h"
#include "World/WorldEvents.h"

#include "Entity/EntityRegistry.h"
#include "World/Chronicle.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/GodRegistry.h"
#include "World/DivineState.h"
#include "World/PathwayTraining.h"
#include "World/DivinityFlow.h"
#include "World/Items.h"
#include "World/Holdings.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/AppeasementKinds.h"
#include "World/SequencePromotion.h"
#include "World/SignatureSkills.h"
#include "World/SkillSlots.h"
#include "World/SkillEffects.h"
#include "World/Network.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

ETrial GetRequiredTrial(ESequenceRank Rank)
{
	// ⭐ 只有高序列需要试炼（L5-1）——
	//    ⚠️ 而试炼**就是神谕任务的一种**（用户 2026-09-04 定）：
	//       ⏳ 任务本体在 M11，难度由**神的态度**决定（M10 的 LLM）。
	//    ⭐ 呼应 M6.2 的任务性质三档：同一个试炼，
	//       跟旧日走是"去杀"，跟古神走是权衡过的 —— **难度完全不同**。
	switch (Rank)
	{
	case ESequenceRank::Bishop:    return ETrial::Num;   // 主教看神注视，不再要试炼（重做落地 3c-2c）
	case ESequenceRank::Angel:     return ETrial::Num;   // 天使看构筑神迹，不要试炼（新设计；6c 漏改，6d 场景测出来：试炼从没做过，谁也升不了天使）
	case ESequenceRank::QuasiGod: return ETrial::QuasiGod;
	default:                       return ETrial::Num;
	}
}

const TCHAR* GetBreakthroughResultName(EBreakthroughResult Result)
{
	switch (Result)
	{
	case EBreakthroughResult::Ok:                return XWText::Ptr(TEXT("Enum.EBreakthroughResult.Ok"));
	case EBreakthroughResult::InvalidPerson:     return XWText::Ptr(TEXT("Enum.EBreakthroughResult.InvalidPerson"));
	case EBreakthroughResult::NoPathway:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NoPathway"));
	case EBreakthroughResult::AtMaxRank:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.AtMaxRank"));
	case EBreakthroughResult::NotEnoughDivinity: return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotEnoughDivinity"));
	case EBreakthroughResult::NotEnoughReason:   return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotEnoughReason"));
	case EBreakthroughResult::TrialNotPassed:    return XWText::Ptr(TEXT("Enum.EBreakthroughResult.TrialNotPassed"));
	case EBreakthroughResult::QuotaFull:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.QuotaFull"));
	case EBreakthroughResult::NeedsTrait:        return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NeedsTrait"));
	case EBreakthroughResult::NoTraitAvailable:  return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NoTraitAvailable"));
	case EBreakthroughResult::NotOpenYet:        return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotOpenYet"));
	case EBreakthroughResult::NoFaith:           return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NoFaith"));
	case EBreakthroughResult::NotAtShrine:       return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotAtShrine"));
	case EBreakthroughResult::WrongAppeasementCount: return XWText::Ptr(TEXT("Enum.EBreakthroughResult.WrongAppeasementCount"));
	case EBreakthroughResult::BadAppeasement:    return XWText::Ptr(TEXT("Enum.EBreakthroughResult.BadAppeasement"));
	case EBreakthroughResult::WrongAppeasementTier: return XWText::Ptr(TEXT("Enum.EBreakthroughResult.WrongAppeasementTier"));
	case EBreakthroughResult::WrongAppeasementKind: return XWText::Ptr(TEXT("Enum.EBreakthroughResult.WrongAppeasementKind"));
	case EBreakthroughResult::PromotionFailed:   return XWText::Ptr(TEXT("Enum.EBreakthroughResult.PromotionFailed"));
	case EBreakthroughResult::WrongGodSkill:     return XWText::Ptr(TEXT("Enum.EBreakthroughResult.WrongGodSkill"));
	case EBreakthroughResult::GodSkillTaken:     return XWText::Ptr(TEXT("Enum.EBreakthroughResult.GodSkillTaken"));
	case EBreakthroughResult::NoWonder:          return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NoWonder"));
	case EBreakthroughResult::NotServed:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotServed"));
	case EBreakthroughResult::NotGazed:          return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotGazed"));
	case EBreakthroughResult::GazerNotBelieved:  return XWText::Ptr(TEXT("Enum.EBreakthroughResult.GazerNotBelieved"));
	default:                                     return XWText::Ptr(TEXT("Enum.EBreakthroughResult.Default"));
	}
}

namespace XWSequence
{

int32 CountRankOnPathway(const FXWWorld& World, FName Pathway, ESequenceRank Rank)
{
	// ⚠️⚠️ **按途径数，不是按文明数**（2026-09-04 用户定：
	//    「要按途径，确实按照途径更准确一些」）。
	//
	//   ⭐ 目前 神:文明 = 1:1，两者数出来一样；
	//   ⚠️ 但 M9 玩家能给**个人**指派途径之后就会分叉 ——
	//      ⭐ 现在就按途径数，省得到时候再改一遍并且漏掉某处。
	if (Pathway.IsNone()) { return 0; }

	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count, &World, Pathway, Rank](FPersonHandle Handle, const FPerson& Person)
		{
			// 主角（犹格·索托斯的特质）还没到准神也占着这条途径的准神名额（玩家介入 C-1a）
			const bool bReserved = Rank == ESequenceRank::QuasiGod && Person.bProtagonist && Person.Rank < Rank;
			if ((Person.Rank >= Rank || bReserved) && Person.Rank < ESequenceRank::God && World.GetPathwayOf(Handle) == Pathway)   // 本阶及以上合计（重做落地 3b）
			{
				++Count;
			}
		});
	return Count;
}

bool HasQuotaOnPathway(const FXWWorld& World, FName Pathway, ESequenceRank Rank)
{
	const int32 Quota = GetSequenceQuota(Rank);
	if (Quota <= 0) { return true; }   // 该序列不限名额

	return CountRankOnPathway(World, Pathway, Rank) < Quota;
}

/** ⭐ 下一级是哪一级 */
static ESequenceRank NextRank(ESequenceRank Rank)
{
	return (ESequenceRank)((int32)Rank + 1);
}

EBreakthroughResult CanBreakThrough(FPersonHandle Handle, const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return EBreakthroughResult::InvalidPerson; }

	const FName Pathway = World.GetPathwayOf(Handle);
	if (Pathway.IsNone()) { return EBreakthroughResult::NoPathway; }

	// ⚠️ 准神已经是这条路的顶了（再上去是"神"，那不由此路晋升）
	if (Person->Rank >= ESequenceRank::QuasiGod)
	{
		return EBreakthroughResult::AtMaxRank;
	}

	// ⭐⭐ 2026-09-21：这里原本有一道门 —— 「必须先在特色区域**沐浴神恩**」。
	//    ⚠️ 养成整套废除后它没了，⭐ 晋升现在只剩下面两条硬判据。
	//    ⏳ 用户定「现在先不做阻塞」，新条件（收集素材 → 调配药品 → 服下）待设计。

	const ESequenceRank Target = NextRank(Person->Rank);

	// --- ⭐⭐ 门槛 = 上一级的持有上限（2026-09-19 阶段 1）---
	//
	//   ⭐ 晋升门槛与「持有上限」**是同一个数**：
	//      ⭐⭐ 「装满了才换得起更大的盒子」。
	const float Threshold = GetDivinityThreshold(Target);

	// ⚠️⚠️ **两条判据的性质完全不同，所以顺序改了**（原来神性在前）：
	//
	//   ```
	//   容量不够  →  ⭐⭐ **终身判决** —— 他这辈子都升不上去
	//   神性不够  →  ⭐   暂时的 —— 再喂一阵就够了
	//   ```
	//
	//   ⭐ 先报终身那条：⚠️ 否则 AI 会年复一年地给一个**永远够不着**的人
	//      喂神性，⚠️⚠️ 而症状只是"这个文明的圣徒一直没出来"，**不报错**。
	//
	//   ⭐ 容量 2100 才当得上准神，而天生够的只有 1% ——
	//      ⚠️ 差的那一截要靠安抚物补（🔗 挂起 旧 H-6，那条链目前断着）。
	if (Person->ReasonCapacity < Threshold)
	{
		return EBreakthroughResult::NotEnoughReason;
	}
	if (Person->GetHeldDivinity() < Threshold)
	{
		return EBreakthroughResult::NotEnoughDivinity;
	}

	// ⏳ 试炼 —— ⚠️ 它是神谕任务的一种，任务本体在 M11
	const ETrial Trial = GetRequiredTrial(Target);
	if (Trial != ETrial::Num && !Person->PassedTrials.Contains((uint8)Trial))
	{
		return EBreakthroughResult::TrialNotPassed;
	}

	// ⚠️ 名额 —— ⭐ 按**途径**数
	if (!HasQuotaOnPathway(World, Pathway, Target))
	{
		return EBreakthroughResult::QuotaFull;
	}

	// ⭐⭐ 准神必须容纳一份特质 —— ⚠️ 而特质只在旧日→古神那一刻分化。
	//    ⭐ 于是「没有古神就没有准神」是**机制上成立的**，不是一句设定。
	if (Target == ESequenceRank::QuasiGod)
	{
		// ⭐⭐ M7.5：问的不再是「世上有没有一份没人要的」，
		//    ⚠️ 而是「**这个人够不够得着**」—— 在他手上，或在他文明的城里。
		//    ⭐ 否则特质是个全局公共池，⚠️ 「抢它」没有任何意义。
		if (!FindReachableTrait(Handle, World).IsSet())
		{
			return EBreakthroughResult::NoTraitAvailable;
		}

		// ⚠️ 走 `BreakThrough` 不指定特质的话，在这里挡住 ——
		//    ⭐ 准神必须**明确**容纳哪一份（那决定了他的形状）
		return EBreakthroughResult::NeedsTrait;
	}

	return EBreakthroughResult::Ok;
}

/** 晋升要花掉的神性：目标门槛 × `PromotionDivinityCostRatio`（完美晋升失败也照扣；ER-6-11g b 拆出来） */
static void SpendPromotionDivinity(FPerson& Person, ESequenceRank Target, const FSequenceParams& Params)
{
	const float Cost = FMath::Min(
		GetDivinityThreshold(Target) * Params.PromotionDivinityCostRatio,
		Person.BoundReason);
	Person.BoundReason -= Cost;
}

/** ⭐ 真正执行晋升的那几步 —— 消耗、改级、授予技能 */
static void ApplyBreakthrough(FPersonHandle Handle, ESequenceRank Target,
	FXWWorld& World)
{
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	const FSequenceParams& Params = World.SequenceParams;

	// --- ⭐⭐ 消耗神性 —— **神性第一次真的被花出去** ---
	//
	//   ⚠️⚠️ M3.4 定了「神性 → 提升单位的层级」这个购买域，
	//      ⭐ 但神性至今没有任何花出去的地方。这里是第一次。
	//
	//   ⚠️⚠️ **这里绝不能 `ReasonPool.Deposit(Cost)`** —— ⭐ `BoundReason`
	//      **就是神性**，一点理性都不绑，⭐⭐ 存进理性池就是**凭空造理性**。
	//      ⚠️ 守恒测试会逮到它，但读数是「跳变 1 / 5 / 10 / 20」，
	//         ⭐ 看上去像别的毛病。
	//   ⚠️⚠️ **2026-09-19 阶段 1 改**：代价不再查表，而是
	//      **本级门槛 × `PromotionDivinityCostRatio`**（用户定「消耗一部分」）。
	//      ⭐ 于是刚晋升的人**带着一半神性上路** ——
	//      ⚠️ 而神性 = 当前兵力，所以那一半就是他的虚弱期。
	SpendPromotionDivinity(*Person, Target, Params);

	// ⚠️⚠️ **神性那一侧也要记账**（M6.8 补）。
	//
	//   ⭐ 上面那行只把**理性**还给了犹格；⚠️ 与它绑在一起的那份
	//      **神性**却是就地消失的 —— `GetHeldDivinity()` 恒等于 `BoundReason`，
	//      ⭐ 扣掉它就等于神性凭空少了一块。
	//
	//   ⚠️ 这个漏从 M6.5 就潜伏着，⭐ 直到 M6.8 接上「AI 会去突破」
	//      才第一次现形 —— 在那之前**没有任何生产代码调过 `BreakThrough`**。
	//
	//   ⭐⭐ 它不是"亏掉"，是"花掉"：那份神性变成了这个人的**层级**。
	//      ⚠️ 所以单记一栏，别和散逸混在一起。

	// --- ⭐ 改级 ---
	//
	//   ⚠️ 走注册表的 `PromotePerson` —— 它还会做一次**按文明**的名额检查。
	//      ⭐ 那是**后备闸**：真正权威的是上面按途径数的那次。
	//      ⏳ 目前 神:文明 = 1:1，两者一致；M9 之后可能分叉，
	//         ⚠️ 到时严的那个会赢（拒绝晋升），是安全的方向。
	World.GetEntities().PromotePerson(Handle, Target);

	// 编年史：晋升到信徒及以上（准神也在这里，编年史重构 C1）
	if (const FPerson* After = World.GetEntities().FindPerson(Handle); After && After->Rank == Target && Target >= ESequenceRank::Believer)
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::Promoted;
		Entry.Person = Handle;
		Entry.Civ = After->Civilization;
		Entry.SubjectName = After->Name;
		Entry.Count = (int32)Target;
		Entry.Tile = After->IsOnMap() ? After->TileIndex : INDEX_NONE;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	// ⚠️ 2026-09-27（ER-6-11a d）：原来这里按途径表发主技能 / 领域（`GrantSkillsForRank`），随 `FPerson::Skills` 作废删除。
	//    升成初阶后凡人槽 1 里的构筑术式由 `XWSkillSlots::TickValidate` 卸下；神赐术式等 旧 H-121。

	// ⚠️ 2026-09-21：这里原本要把「沐浴神恩」那道门用掉（下一级重新沐浴）。
	//    ⭐ 门已随养成废除，此处无事可做。
}

EBreakthroughResult BreakThrough(FPersonHandle Handle, FXWWorld& World)
{
	const EBreakthroughResult Why = CanBreakThrough(Handle, World);
	if (Why != EBreakthroughResult::Ok) { return Why; }

	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	ApplyBreakthrough(Handle, NextRank(Person->Rank), World);
	return EBreakthroughResult::Ok;
}

void GetPathwayPrimaryAttributes(FName Pathway, TArray<EAttribute>& Out)
{
	Out.Reset();
	const FPathwayDef* Def = XWPantheonContent::FindPathway(Pathway);
	if (!Def) { return; }
	TArray<int32> Order;   // 占比从高到低，一样高按属性序
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Order.Add(A); }
	Order.StableSort([Def](int32 X, int32 Y) { return Def->AttributeShares[X] > Def->AttributeShares[Y]; });
	for (int32 I = 0; I < FMath::Min(Def->PrimaryAttributeCount, Order.Num()); ++I) { Out.Add((EAttribute)Order[I]); }
}

bool FitsPromotion(FName Pathway, const FSequencePromotionDef& Cost, const FItemInstance& Item)
{
	return (int32)Item.Tier >= (int32)Cost.Tier && (Cost.bAnyAttribute || FitsPathway(Pathway, Item.DefId));
}

bool FitsPathway(FName Pathway, FName AppeasementKind)
{
	const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(AppeasementKind);
	if (!Kind || Kind->Attributes.Num() == 0) { return false; }
	TArray<EAttribute> Primary;
	GetPathwayPrimaryAttributes(Pathway, Primary);
	return Primary.Contains(Kind->Attributes[0]);
}

namespace
{
	const FName SeqServedCounter(TEXT("Served"));
	const FName SeqOrdainedKind(TEXT("Ordained"));
}

int32 GetServedTurns(const FXWWorld& World, FPersonHandle Person)
{
	int32 Sum = 0;
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::God) { Sum += Tie.GetCount(SeqServedCounter); } }
	}
	return Sum;
}

void TickServe(FXWWorld& World)
{
	// 侍奉的时间按百分比加快（梦殿 1.5 倍，L9b）：按回合摊开，第 N 回合累计到 N × (1 + %)，计数是整数
	auto ServeStep = [&World](FCityHandle CityHandle)
	{
		const float Rate = 1.0f + XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("ServeRatePct")).Percent / 100.0f;
		const int32 Turn = World.GetCurrentTurn();
		return FMath::Max(1, FMath::FloorToInt(Turn * Rate + 1e-4f) - FMath::FloorToInt((Turn - 1) * Rate + 1e-4f));
	};
	TSet<FPersonHandle> Served;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)   // 注册表序：确定
	{
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D || D->Type != EDistrictType::HolySite) { continue; }
			const int32 Step = ServeStep(CityHandle);
			for (FPersonHandle H : D->Specialists)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && P->MainGod.IsSet()) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(P->MainGod), SeqServedCounter, Step); Served.Add(H); }
			}
		}
	}
	// 王主持祭礼算侍奉（L9c 神性与理性，2026-10-31 用户定甲；参照法老、罗马大祭司长）：首都有圣堂区，王每回合照首都的速度攒，不占专家岗
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		const FPerson* P = World.GetEntities().FindPerson(King);
		if (!P || !P->MainGod.IsSet() || !Capital.IsSet() || Served.Contains(King)) { continue; }
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(Capital, Districts);
		const bool bHolySite = Districts.ContainsByPredicate([&World](FDistrictHandle DH) { const FDistrict* D = World.GetDistricts().Find(DH); return D && D->Type == EDistrictType::HolySite; });
		if (bHolySite) { XWNetwork::AddCount(World, FNetNode::Of(King), FNetNode::Of(P->MainGod), SeqServedCounter, ServeStep(Capital)); }
	}
}

namespace
{
	/** 这个人在哪种岗位上：圣堂区的专家（侍奉）、带「修行」标签的楼所在区域的专家（大圣堂、林中隐所）；两样都占取高 */
	float GetPostCondense(const FXWWorld& World, FPersonHandle Person)
	{
		const FCityHandle City = World.GetCities().GetCityOf(Person);
		if (!City.IsSet()) { return 0.0f; }
		const FDivinityFlowParams& P = XWDivinityFlow::GetParams();
		static const FName Cultivate(TEXT("Cultivate"));
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(City, Districts);
		float Best = 0.0f;
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D || !D->Specialists.Contains(Person)) { continue; }
			if (D->Type == EDistrictType::HolySite) { Best = FMath::Max(Best, P.ServeCondense); }
			for (const FDistrictBuilding& B : D->Buildings)
			{
				const FBuildingDef* Def = XWBuilding::Find(B.Id);
				if (Def && Def->Tags.Contains(Cultivate)) { Best = FMath::Max(Best, P.CultivateCondense); }
			}
		}
		return Best;
	}
}

namespace
{
	/**
	 * 城里的神性浓度（L9c 第三轮，参照修仙的灵气浓度）：城里的市民每回合另凝 本城神性产出 ÷ 市民数 × `CityAuraCondense`，
	 * 最多 `CityAuraCondenseMax`；不要求有主信的神。Cache：一回合里同一座城只算一次产出
	 */
	float GetCityAuraCondense(const FXWWorld& World, FPersonHandle Handle, TMap<FCityHandle, float>* Cache)
	{
		const FDivinityFlowParams& Params = XWDivinityFlow::GetParams();
		const FCityHandle CityHandle = World.GetCities().GetCityOf(Handle);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || Params.CityAuraCondense <= 0.0f || !City->Citizens.Contains(Handle)) { return 0.0f; }
		const float* Known = Cache ? Cache->Find(CityHandle) : nullptr;
		const float Yield = Known ? *Known : World.ComputeCityYields(CityHandle).Get(EYieldType::Divinity);
		if (Cache && !Known) { Cache->Add(CityHandle, Yield); }
		return FMath::Clamp(Yield / FMath::Max(1, City->Citizens.Num()) * Params.CityAuraCondense, 0.0f, Params.CityAuraCondenseMax);
	}

	float CondenseRate(const FXWWorld& World, FPersonHandle Handle, TMap<FCityHandle, float>* AuraCache)
	{
		const FPerson* P = World.GetEntities().FindPerson(Handle);
		if (!P || P->IsMonster()) { return 0.0f; }
		const FDivinityFlowParams& Params = XWDivinityFlow::GetParams();
		const float Pray = P->MainGod.IsSet() ? Params.PrayCondense : 0.0f;   // 有主信的神：祈祷
		return FMath::Max(0.0f, Pray + GetPostCondense(World, Handle) + GetCityAuraCondense(World, Handle, AuraCache)
			+ XWModifiers::Apply(World, FModifierTarget::OfPerson(Handle), TEXT("DivinityCondense"), 0.0f));
	}
}

float GetCondenseRate(const FXWWorld& World, FPersonHandle Handle)
{
	return CondenseRate(World, Handle, nullptr);
}

void TickCondense(FXWWorld& World)
{
	const float Cost = FMath::Max(0.0f, XWDivinityFlow::GetParams().CondenseCost);
	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&People](FPersonHandle H, const FPerson& P) { if (!P.IsMonster() && P.Civilization.IsSet()) { People.Add(H); } });
	TMap<FCityHandle, float> AuraCache;   // 城的神性产出：凝聚只扣库存、不改产出，一回合算一次
	for (FPersonHandle H : People)   // 注册表序：确定
	{
		FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		const float Room = P->GetCondenseLimit() - P->DivinityCap;
		if (Room <= 0.0f) { continue; }
		float Gain = FMath::Min(Room, CondenseRate(World, H, &AuraCache));
		if (Gain <= 0.0f) { continue; }
		const FCityHandle Home = World.GetCities().GetCityOf(H).IsSet() ? World.GetCities().GetCityOf(H) : P->FromCity;
		const FCity* HomeCity = World.GetCities().Find(Home);
		if (!HomeCity || HomeCity->Civilization != P->Civilization) { continue; }   // 没有本国的城付不了
		const FHolder Purse = XWHoldings::OfCity(World, Home);
		if (Cost > 0.0f)
		{
			const float Stock = FMath::Max(0.0f, XWHoldings::Get(World, Purse, EYieldType::Divinity));
			Gain = FMath::Min(Gain, Stock / Cost);
			if (Gain <= 0.0f) { continue; }
			XWHoldings::Spend(World, Purse, EYieldType::Divinity, Gain * Cost, TEXT("Condense"));
		}
		P = World.GetEntities().FindPerson(H);
		P->DivinityCap += Gain;
	}
}

FGodHandle GetOrdainedGod(const FXWWorld& World, FPersonHandle Person)
{
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::God && Tie.HasLabel(SeqOrdainedKind)) { return Tie.Target.AsGod(); } }
	}
	return FGodHandle();
}

namespace
{
	/**
	 * 一条神赐吃哪项属性（第 4 步 4e-3 用户定乙）：内层指令（挑人后、触发后……）也数；写了 `Scaling` 的照它，
	 * 没写的伤害按类型（攻击吃力量、策略吃智力）；数得最多的那项，一样多取靠前的；什么都没有 = None
	 */
	void CountEatenAttributes(const TArray<FEffectOp>& Ops, int32 (&Counts)[(int32)EScalingAttribute::Num])
	{
		for (const FEffectOp& Op : Ops)
		{
			if (Op.Scaling != EScalingAttribute::None) { ++Counts[(int32)Op.Scaling]; }
			else if (Op.Verb == EEffectVerb::Damage || Op.Verb == EEffectVerb::BasicAttack || Op.Verb == EEffectVerb::AllyAttack)
			{
				++Counts[(int32)((Op.Flags & EOpFlags::IsStrategy) != 0 ? EScalingAttribute::Intelligence : EScalingAttribute::Strength)];
			}
			CountEatenAttributes(Op.SubOps, Counts);
		}
	}

	EScalingAttribute EatenAttribute(FName SkillId)
	{
		const FSkillEffectDef* Fx = XWSkillEffects::Find(SkillId);
		if (!Fx) { return EScalingAttribute::None; }
		int32 Counts[(int32)EScalingAttribute::Num] = {};
		CountEatenAttributes(Fx->Ops, Counts);
		EScalingAttribute Best = EScalingAttribute::None;
		for (int32 A = 1; A < (int32)EScalingAttribute::Num; ++A)
		{
			if (Counts[A] > 0 && (Best == EScalingAttribute::None || Counts[A] > Counts[(int32)Best])) { Best = (EScalingAttribute)A; }
		}
		return Best;
	}
}

FPersonHandle GetWonderAngel(const FXWWorld& World, FName Wonder)
{
	FPersonHandle Found;
	if (Wonder.IsNone()) { return Found; }
	World.GetEntities().ForEachPerson([&Found, Wonder](FPersonHandle H, const FPerson& P)
	{
		if (!Found.IsSet() && P.Rank >= ESequenceRank::Angel && P.BoundWonder == Wonder) { Found = H; }
	});
	return Found;
}

FName FreeWonderIn(const FXWWorld& World, FCityHandle City, FName Pathway)
{
	for (const FWonderDef& Def : XWWonder::GetAll())   // 表序：确定
	{
		if (Def.Pathway != Pathway || XWWonder::GetOwnerCity(World, Def.Id) != City) { continue; }
		if (!GetWonderAngel(World, Def.Id).IsSet()) { return Def.Id; }
	}
	return NAME_None;
}

FPersonHandle GetGodSkillHolder(const FXWWorld& World, FName GodSkill)
{
	FPersonHandle Found;
	if (GodSkill.IsNone()) { return Found; }
	World.GetEntities().ForEachPerson([&Found, GodSkill](FPersonHandle H, const FPerson& P)
	{
		if (!Found.IsSet() && P.Rank >= ESequenceRank::Bishop)
		{
			for (int32 S = 0; S < FPerson::SkillSlotCount; ++S) { if (P.SkillSlots[S] == GodSkill) { Found = H; break; } }
		}
	});
	return Found;
}

FName PickGodSkillFor(const FXWWorld& World, FPersonHandle Person, FName Pathway)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return NAME_None; }
	TArray<const FNeutralSkillDef*> Skills;
	XWSignatureSkills::GetGodSkills(Pathway, Skills);   // 9 选 1，含领域（第 4 步 4e-3）
	FName Best;
	float BestScore = -1.0f;
	for (const FNeutralSkillDef* S : Skills)
	{
		const FPersonHandle Holder = GetGodSkillHolder(World, S->Id);
		if (Holder.IsSet() && Holder != Person) { continue; }   // 有人持有的不挑（5j）
		float Score = 0.0f;   // 吃的那项属性的有效值；什么都不吃的按四维平均
		const EScalingAttribute Scale = EatenAttribute(S->Id);
		if (Scale != EScalingAttribute::None) { Score = P->GetEffectiveAttribute((EAttribute)((int32)Scale - 1)); }
		else { for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Score += P->GetEffectiveAttribute((EAttribute)A) / (float)EAttribute::Num; } }
		if (Best.IsNone() || Score > BestScore) { Best = S->Id; BestScore = Score; }   // 第 4 步 4c 起术式不看武器
	}
	return Best;
}

EBreakthroughResult CanPromote(const FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle,
	FName GodSkill, const TArray<FItemHandle>& Appeasements)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return EBreakthroughResult::InvalidPerson; }
	const FName Pathway = World.GetPathwayOf(Handle);
	if (Pathway.IsNone()) { return EBreakthroughResult::NoPathway; }
	if (Person->Rank >= ESequenceRank::QuasiGod) { return EBreakthroughResult::AtMaxRank; }
	const ESequenceRank Target = NextRank(Person->Rank);
	if (Target > ESequenceRank::Angel) { return EBreakthroughResult::NotOpenYet; }   // 准神还没开放（天使第 6 步 6c 开放）
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(Person->Rank);
	if (!Cost) { return EBreakthroughResult::NotOpenYet; }

	// --- 在哪：这个人是这座城的市民，城里有序列表写的那栋楼 / 那个区域的一级建筑（重做落地 3c） ---
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->Civilization != Person->Civilization || World.GetCities().GetCityOf(Handle) != CityHandle) { return EBreakthroughResult::NotAtShrine; }

	// --- 考什么：每阶背后的系统（序列表 PromoteNeed；重做落地 3c-2c） ---
	switch (GetSequencePromoteNeed(Target))
	{
	case ESequencePromoteNeed::Faith:
		if (!Person->MainGod.IsSet()) { return EBreakthroughResult::NoFaith; }
		break;
	case ESequencePromoteNeed::Serve:
		if (GetServedTurns(World, Handle) < GetSequencePromoteServeTurns(Target)) { return EBreakthroughResult::NotServed; }
		break;
	case ESequencePromoteNeed::Gazed:
	{
		if (!Person->MainGod.IsSet()) { return EBreakthroughResult::NoFaith; }
		// 读关系网络「被注视」身份（神 → 人；C0-13，不调神注视）
		auto Gazed = [&World, Handle](FGodHandle G) { return XWNetwork::HasLabel(World, FNetNode::Of(G), TEXT("Gazed"), FNetNode::Of(Handle)); };
		if (!Gazed(Person->MainGod))   // 被别的神注视过：要先改信那位（用户定甲）
		{
			bool bOther = false;
			World.GetGods().ForEachGod([&Gazed, &bOther](FGodHandle G, const FGod&) { bOther |= Gazed(G); });
			return bOther ? EBreakthroughResult::GazerNotBelieved : EBreakthroughResult::NotGazed;
		}
		break;
	}
	case ESequencePromoteNeed::Wonder:   // 天使（6c）：就在这座城有一座本途径、没人绑的构筑神迹
		if (FreeWonderIn(World, CityHandle, Pathway).IsNone()) { return EBreakthroughResult::NoWonder; }
		break;
	default:
		break;
	}

	// --- 吃什么：自己身上带的或首都国库的、不重复、品级对；按标签：首项属性是本途径的主属性，种类各不相同 ---
	if (Appeasements.Num() != Cost->Count) { return EBreakthroughResult::WrongAppeasementCount; }
	TSet<FItemHandle> Seen;
	TSet<FName> Kinds;
	float Stored = 0.0f;
	int32 Overtier = 0;
	for (FItemHandle H : Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		if (!It || !Def || Def->Category != XWItems::GetAppeasementCategory() || Seen.Contains(H)
			|| !XWItems::IsAvailableTo(World, H, Handle))   // 自己身上带的或首都国库的（补完 C3b-0）
		{
			return EBreakthroughResult::BadAppeasement;
		}
		Seen.Add(H);
		const int32 Over = (int32)It->Tier - (int32)Cost->Tier;   // 不低于要的都能顶（L9c-1c）；高于的算完美晋升的一件
		if (Over < 0) { return EBreakthroughResult::WrongAppeasementTier; }
		Overtier += Over > 0 ? 1 : 0;
		if ((!Cost->bAnyAttribute && !FitsPathway(Pathway, It->DefId)) || Kinds.Contains(It->DefId)) { return EBreakthroughResult::WrongAppeasementKind; }
		Kinds.Add(It->DefId);
		Stored += It->StoredReason;
	}
	if (Overtier > World.PromotionParams.OvertierMaxPieces) { return EBreakthroughResult::WrongAppeasementTier; }

	// --- 两道闸：容量算上这几件凝固的理性 ---
	const float Threshold = GetDivinityThreshold(Target);
	if (Person->ReasonCapacity + Stored < Threshold) { return EBreakthroughResult::NotEnoughReason; }
	if (Person->GetHeldDivinity() < Threshold) { return EBreakthroughResult::NotEnoughDivinity; }
	const ETrial Trial = GetRequiredTrial(Target);
	if (Trial != ETrial::Num && !Person->PassedTrials.Contains((uint8)Trial)) { return EBreakthroughResult::TrialNotPassed; }
	if (!HasQuotaOnPathway(World, Pathway, Target)) { return EBreakthroughResult::QuotaFull; }
	if (Target == ESequenceRank::Bishop && !GodSkill.IsNone() && XWSignatureSkills::GetGodSkillPathway(GodSkill) != Pathway) { return EBreakthroughResult::WrongGodSkill; }   // 主教时选本途径的（3c-2c）；别的阶传了也不看
	if (Target == ESequenceRank::Bishop && !GodSkill.IsNone() && GetGodSkillHolder(World, GodSkill).IsSet()) { return EBreakthroughResult::GodSkillTaken; }   // 一人一条（5j）
	return EBreakthroughResult::Ok;
}

int32 CountPromotionOvertier(const FXWWorld& World, FPersonHandle Handle, const TArray<FItemHandle>& Appeasements)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	const FSequencePromotionDef* Cost = Person ? XWSequencePromotion::FindFor(Person->Rank) : nullptr;
	if (!Cost) { return 0; }
	int32 Count = 0;
	for (FItemHandle H : Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (It && (int32)It->Tier > (int32)Cost->Tier) { ++Count; }
	}
	return Count;
}

float GetPromotionChance(const FXWWorld& World, FPersonHandle Handle, const TArray<FItemHandle>& Appeasements)
{
	const int32 Overtier = CountPromotionOvertier(World, Handle, Appeasements);
	return FMath::Clamp(1.0f - World.PromotionParams.OvertierFailPerPiece * Overtier, 0.0f, 1.0f);
}

void GetPromotionBonus(const FXWWorld& World, FPersonHandle Handle, const TArray<FItemHandle>& Appeasements,
	float OutRaw[(int32)EAttribute::Num])
{
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { OutRaw[A] = 0.0f; }
	const FPromotionParams& Params = World.PromotionParams;
	for (FItemHandle H : Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FAppeasementKindDef* Kind = It ? XWAppeasementKinds::Find(It->DefId) : nullptr;
		if (!Kind) { continue; }
		const int32 Tier = FMath::Clamp((int32)It->Tier, 0, (int32)UE_ARRAY_COUNT(Params.TierCoverage) - 1);
		const int32 Cover = FMath::Clamp(FMath::RoundToInt(Params.TierCoverage[Tier]), 0, Kind->Attributes.Num());
		for (int32 K = 0; K < Cover; ++K)
		{
			OutRaw[(int32)Kind->Attributes[K]] += K == 0 ? Params.TierHeadBonus[Tier] : Params.TierOtherBonus[Tier];
		}
	}

	// 完美晋升：每件高一档的让全部加值多乘一截
	const float Mult = (1.0f + Params.OvertierBonusPerPiece * CountPromotionOvertier(World, Handle, Appeasements))
		* FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfPerson(Handle), TEXT("PromotionBonusPct")).Percent / 100.0f);   // 方略 · 人人可登的阶梯（5i）
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { OutRaw[A] *= Mult; }
}

EBreakthroughResult Promote(FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle,
	FName GodSkill, const TArray<FItemHandle>& Appeasements)
{
	const EBreakthroughResult Why = CanPromote(World, Handle, CityHandle, GodSkill, Appeasements);
	if (Why != EBreakthroughResult::Ok) { return Why; }
	if (const FPerson* Who = World.GetEntities().FindPerson(Handle); Who && NextRank(Who->Rank) == ESequenceRank::Bishop && GodSkill.IsNone()) { return EBreakthroughResult::WrongGodSkill; }   // 主教必须选神赐术式

	float Raw[(int32)EAttribute::Num];
	GetPromotionBonus(World, Handle, Appeasements, Raw);

	// --- 完美晋升先掷：失败 → 安抚物销毁（理性还给犹格）、神性照扣、人不升 ---
	const float Chance = GetPromotionChance(World, Handle, Appeasements);
	if (Chance < 1.0f)
	{
		const float Roll = World.DebugPromotionRoll >= 0.0f ? World.DebugPromotionRoll : World.GetRandom(EXWRandom::Promotion).FRand();
		if (Roll >= Chance)
		{
			for (FItemHandle H : Appeasements) { XWItems::Destroy(World, H); }
			FPerson* Person = World.GetEntities().FindPerson(Handle);
			SpendPromotionDivinity(*Person, NextRank(Person->Rank), World.SequenceParams);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s failed a perfect promotion (success %.1f%%): appeasements lost, divinity left %.0f"),
				*Person->Name, Chance * 100.0f, Person->GetHeldDivinity());
			return EBreakthroughResult::PromotionFailed;
		}
	}

	// --- 吃掉：凝固的理性从物搬进人的理性容量（池子不动，守恒） ---
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		for (FItemHandle H : Appeasements)
		{
			if (FItemInstance* It = World.Items.Find(H))
			{
				World.GetReasonPool().MoveIntoField(Person->ReasonCapacity, It->StoredReason);   // 舍入差额退回池子（守恒）
				It->StoredReason = 0.0f;
				XWItems::Destroy(World, H);
			}
		}
	}

	const ESequenceRank Target = NextRank(World.GetEntities().FindPerson(Handle)->Rank);
	ApplyBreakthrough(Handle, Target, World);

	// 主教（3c-2c）：神赐术式放进神赐槽（构筑槽之后那一格），受封于主信的神；信徒、司祭只得序列、理性容量和四维加值
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (Target == ESequenceRank::Angel)   // 天使（6c）：绑这座城里那座本途径、没人绑的构筑神迹
	{
		const FName Wonder = FreeWonderIn(World, CityHandle, World.GetPathwayOf(Handle));
		Person->BoundWonder = Wonder;
		if (const FMutationDef* Mutation = XWMutation::Find(World.GetPathwayOf(Handle)))   // 异化（6d）：身上长出本途径那一种
		{
			Person->Mutation = Mutation->Pathway;
			Person->MutationAffixes = { Mutation->Affix2, Mutation->Affix3 };
		}
	}
	if (Target == ESequenceRank::Bishop)
	{
		const int32 GodSlot = FMath::Clamp(GetSequenceConstructSlots(Target), 0, FPerson::SkillSlotCount - 1);
		Person->SkillSlots[GodSlot] = GodSkill;
		const FGodHandle God = Person->MainGod;
		XWNetwork::SetLabel(World, FNetNode::Of(Handle), SeqOrdainedKind, FNetNode::Of(God), true, TEXT("Promoted"));
		Person = World.GetEntities().FindPerson(Handle);
	}
	// --- 途径加值 = 吃下去的安抚物给的四维（× 成长） ---
	FString Gains;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		if (Raw[A] <= 0.0f) { continue; }
		const float Actual = Person->Attributes.AddBonus((EAttribute)A, Raw[A]);
		Gains += FString::Printf(TEXT(" %s+%.1f"), GetAttributeName((EAttribute)A), Actual);
	}
	const FCity* City = World.GetCities().Find(CityHandle);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s promoted at %s to %s: %s"), *Person->Name, City ? *City->Name : TEXT("?"),
		GetSequenceRankName(Target), *Gains);
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::Promoted;
		E.Person = Handle;
		E.City = CityHandle;
		E.Count = (int32)Target;
		XWEvents::Note(World, MoveTemp(E));
	}
	if (Target == ESequenceRank::Angel) { World.RefreshAttributeBonuses(); }   // 异化的四维当场生效（6d）
	return EBreakthroughResult::Ok;
}

EBreakthroughResult BreakThroughToQuasiGod(FPersonHandle Handle, FItemHandle Trait,
	FXWWorld& World)
{
	const EBreakthroughResult Why = CanBreakThrough(Handle, World);

	// ⚠️ `NeedsTrait` 正是这条路要解决的，其余原因照样拦
	if (Why != EBreakthroughResult::Ok && Why != EBreakthroughResult::NeedsTrait)
	{
		return Why;
	}

	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || NextRank(Person->Rank) != ESequenceRank::QuasiGod)
	{
		return EBreakthroughResult::InvalidPerson;
	}

	// --- ⭐⭐ 前置收紧：**这份特质得够得着**（M7.5）---
	//
	//   ⚠️⚠️ M7.5 之前这里只查 `IsAvailable()` —— ⭐ 那等于
	//      「世上有一份没人要的就行」，⚠️ 特质是个**全局公共池**，
	//      ⭐⭐ 于是「抢特质」这条设计**没有任何意义**。
	//
	//   ⭐ 道具化之后（用户 2026-09-07 定）：**在你手上、
	//      或在你文明的城里**，才容纳得了。
	if (!XWSequence::CanReachTrait(Handle, Trait, World))
	{
		return EBreakthroughResult::NoTraitAvailable;
	}

	// --- ⭐⭐ 容纳特质 ---
	// ⭐⭐ 容纳 = 把它搬到 `Contained` —— ⚠️ 那自动把它从仓库/道具栏里取走
	if (!XWItems::MoveTo(World, Trait, FItemLocation::ContainedBy(Handle)))
	{
		return EBreakthroughResult::NoTraitAvailable;
	}

	// ⚠️ 跨得**远**的途径会半疯 —— ⭐ **相邻的不会**（用户 2026-09-04 澄清）。
	//    ⭐ 复用 M6.3-4 的判定，⚠️ 没有第二套距离。
	{
		FItemInstance* Item = World.Items.Find(Trait);
		const FGod* Origin = Item
			? World.GetGods().Find(Item->SourceGod) : nullptr;

		if (Origin)
		{
			Item->bBearerMaddened =
				XWPathway::ContainFrom(Handle, Origin->Pathway, World);
		}
	}

	ApplyBreakthrough(Handle, ESequenceRank::QuasiGod, World);

	// 准神进编年史并进「晋升」（2026-10-06 编年史重构 C1）：`ApplyBreakthrough` 里统一记
	return EBreakthroughResult::Ok;
}

float TickMythicForms(FXWWorld& World)
{
	const FSequenceParams& Params = World.SequenceParams;
	float TotalClamor = 0.0f;

	World.GetEntities().ForEachPersonMutable(
		[&](FPersonHandle, FPerson& Person)
		{
			if (!Person.bMythicFormActive) { return; }

			// ⚠️⚠️ 烧掉的理性**回犹格的池子**，不是凭空消失 ——
			//    ⭐ 理性守恒没有例外（这条已经栽过一次）。
			const float Burn = FMath::Min(Params.MythicFormReasonPerTurn,
				Person.ReasonCapacity);
			World.GetReasonPool().MoveIntoField(Person.ReasonCapacity, -Burn);   // float 减法的舍入差额也退回池子
			World.GetReasonPool().Deposit(Burn);

			TotalClamor += Params.MythicFormClamorPerTurn;

			// ⚠️ 理性烧光了就撑不住了 —— ⭐ 自动收起形态。
			//    ⚠️ 不收的话它会一直白吃响动，而那看起来像"响动无缘无故涨"。
			if (Person.ReasonCapacity <= 0.0f) { Person.bMythicFormActive = false; }
		});

	return TotalClamor;
}

int32 ReleaseTraitsOf(FPersonHandle Handle, FXWWorld& World)
{
	// ⭐⭐ 他容纳的特质**回到"可抢"**（2026-09-04 用户定）。
	//
	//   ⭐ 于是「**杀掉对方的准神来抢特质**」成立了 ——
	//      ⚠️ 准神因此变成全场最高价值的目标。
	//
	// ⭐ M7.6：特质是**道具** —— ⚠️ 「放下」就是把位置置空，
	//    ⭐ 不必再手工清三个字段。
	TArray<FItemHandle> Mine;
	XWItems::GetTraitsOf(World, Handle, Mine);

	int32 Released = 0;
	for (FItemHandle Each : Mine)
	{
		if (FItemInstance* Item = World.Items.Find(Each))
		{
			Item->bBearerMaddened = false;
		}

		if (XWItems::MoveTo(World, Each, FItemLocation())) { ++Released; }
	}
	return Released;
}


int32 TransferTraitsTo(FPersonHandle From, FPersonHandle To, FXWWorld& World)
{
	// ⚠️ 拿不到东西的杀死者（比如被拦截在地球外的神）—— ⭐ 那就回到可抢
	if (!To.IsSet() || !World.GetEntities().FindPerson(To))
	{
		return ReleaseTraitsOf(From, World);
	}

	TArray<FItemHandle> Mine;
	XWItems::GetTraitsOf(World, From, Mine);

	int32 Moved = 0;
	for (FItemHandle Each : Mine)
	{
		if (FItemInstance* Item = World.Items.Find(Each))
		{
			Item->bBearerMaddened = false;
		}

		// --- ⭐⭐ 转给杀死者（2026-09-07 用户定：乙）---
		//
		//   ⚠️⚠️ 落到**他文明的库**（首都国库），不是 `Contained`（容纳）——
		//      ⭐ 杀死者不必是准神，⭐⭐ 他只要拿得走那件东西。
		//   ⚠️ 2026-09-22 背包删了，⭐ 落点从他的道具栏改成文明库。
		//   ⚠️⚠️ 拿不进去（没有文明 / 一座城都没有）→ **回到可抢**，
		//      ⭐ 与上面那个「拿不到东西的杀死者」是同一条规矩。
		const FPerson* Taker = World.GetEntities().FindPerson(To);
		const FCityHandle Vault = (Taker && Taker->Civilization.IsSet())
			? World.GetCities().GetCapitalOf(Taker->Civilization)
			: FCityHandle();

		const bool bTaken = Vault.IsSet()
			&& XWItems::MoveTo(World, Each, FItemLocation::InCity(Vault));

		if (bTaken) { ++Moved; }
		else { XWItems::MoveTo(World, Each, FItemLocation()); }
	}

	if (Moved > 0)
	{
		const FPerson* Taker = World.GetEntities().FindPerson(To);
		UE_LOG(LogTemp, Log,
			TEXT("[XW] %s took %d traits from the corpse; holding them is not containing them."),
			Taker ? *Taker->Name : TEXT("?"), Moved);
	}

	return Moved;
}

bool CanReachTrait(FPersonHandle Handle, FItemHandle Trait, const FXWWorld& World)
{
	const FItemInstance* Item = World.Items.Find(Trait);
	if (!Item || !XWItems::IsTrait(World, Trait)) { return false; }

	// ⚠️ 已经有人容纳着 —— ⭐ 想要就去杀他
	if (Item->Where.Place == EItemPlace::Contained) { return false; }

	// ⚠️ 2026-09-22：背包已删 —— ⭐ 「在他自己手上」这一路没有了
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return false; }

	// ⭐ 在他文明的某座城里
	if (Item->Where.Place == EItemPlace::City)
	{
		const FCity* City = World.GetCities().Find(Item->Where.City);
		return City && Person->Civilization.IsSet()
			&& City->Civilization == Person->Civilization;
	}

	// ⭐ 完全无主 / 掉在地上 —— ⏳ 够得着（「捡起来」的动作还没有，🔗 M8）
	return true;
}

FItemHandle FindReachableTrait(FPersonHandle Handle, const FXWWorld& World)
{
	// ⚠️ 按注册表槽位序 —— ⭐ 确定性
	FItemHandle Found;
	World.Items.ForEach(
		[&](FItemHandle Each, const FItemInstance&)
		{
			if (Found.IsSet()) { return; }
			if (CanReachTrait(Handle, Each, World)) { Found = Each; }
		});
	return Found;
}

namespace
{
	/** 主教以上改信：新主信不是受封的那位 → 掉回司祭，卸下神赐术式，撤掉受封（用户定乙；神性不扣，用户定甲） */
	void OnSeqEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::BeliefChanged) { return; }
		FPerson* P = World.GetEntities().FindPerson(Event.Person);
		if (!P || P->Rank < ESequenceRank::Bishop || P->Rank >= ESequenceRank::God) { return; }
		const FGodHandle Bound = GetOrdainedGod(World, Event.Person);
		if (Bound.IsSet() && Bound == Event.God) { return; }
		const ESequenceRank Old = P->Rank;
		P->Rank = ESequenceRank::Priest;
		P->BoundWonder = NAME_None;   // 天使掉阶：构筑神迹空出来（6c）
		const bool bHadMutation = !P->Mutation.IsNone();
		P->Mutation = NAME_None;      // 异化也没了（6d）
		P->MutationAffixes.Reset();
		for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
		{
			if (!XWSignatureSkills::GetGodSkillPathway(P->SkillSlots[S]).IsNone()) { P->SkillSlots[S] = NAME_None; }
		}
		const FString Name = P->Name;
		const FCivilizationHandle Civ = P->Civilization;
		if (Bound.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Event.Person), SeqOrdainedKind, FNetNode::Of(Bound), false, TEXT("Converted")); }
		const FGod* G = World.GetGods().Find(Bound);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s converted and fell from %s back to Priest"), *Name, GetSequenceRankId(Old));
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::Defrocked;
		Entry.Person = Event.Person;
		Entry.Civ = Civ;
		Entry.God = Bound;
		Entry.SubjectName = Name;
		Entry.OtherName = G ? G->Name : FString();
		Entry.Count = (int32)Old;
		XWChronicle::Note(World, MoveTemp(Entry));
		if (bHadMutation) { World.RefreshAttributeBonuses(); }
	}

	FXWEventListenerRegistrar GSeqListener(&OnSeqEvent, nullptr);
}

} // namespace XWSequence

