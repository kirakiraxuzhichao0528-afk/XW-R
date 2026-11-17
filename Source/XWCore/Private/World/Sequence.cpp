// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Sequence.h"
#include "World/GodKingdom.h"
#include "World/Wonders.h"
#include "World/Mutations.h"
#include "World/Modifiers.h"
#include "Entity/GodTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/BuildingTypes.h"
#include "Core/XWParams.h"
#include "Core/XWDiag.h"
#include "Entity/SequenceTable.h"
#include "World/WorldEvents.h"

#include "Entity/EntityRegistry.h"
#include "World/Chronicle.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/GodRegistry.h"
#include "World/DivineState.h"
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
#include "World/Exploration.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"
#include "Progress/CivilizationProgress.h"
#include "Core/XWText.h"
#include "Progress/ProgressTree.h"
#include "World/AppeasementRoll.h"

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
	case EBreakthroughResult::QuotaFull:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.QuotaFull"));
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
	case EBreakthroughResult::RiteNotOpen:       return XWText::Ptr(TEXT("Enum.EBreakthroughResult.RiteNotOpen"));
	case EBreakthroughResult::NotChosen:         return XWText::Ptr(TEXT("Enum.EBreakthroughResult.NotChosen"));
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
			// 主角开局就是门之钥准神（2.0 落地 B1-4），照常算进去，不再另留名额
			if (Person.Rank >= Rank && Person.Rank < ESequenceRank::God && World.GetPathwayOf(Handle) == Pathway)   // 本阶及以上合计（重做落地 3b）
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
		const float Rate = 1.0f;   // 梦殿的侍奉加速 2026-11-08 随神的特色删（D3-1）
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
			const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
			if (!Def || !Def->Tags.Contains(TEXT("Serve"))) { continue; }   // 侍奉：在带「侍奉」的楼里工作（祈祷殿、大圣堂；2.0 落地 B5：原圣地区域）
			const int32 Step = ServeStep(CityHandle);
			for (FPersonHandle H : D->Workers)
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
		if (World.GetDistricts().CityHasBuildingTag(Capital, TEXT("Serve"))) { XWNetwork::AddCount(World, FNetNode::Of(King), FNetNode::Of(P->MainGod), SeqServedCounter, ServeStep(Capital)); }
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
			if (!D || !D->Workers.Contains(Person)) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(D->Building);
			if (Def && Def->Tags.Contains(TEXT("Serve"))) { Best = FMath::Max(Best, P.ServeCondense); }
			if (Def && Def->Tags.Contains(Cultivate)) { Best = FMath::Max(Best, P.CultivateCondense); }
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
		const float Pct = XWModifiers::Get(World, FModifierTarget::OfPerson(Handle), TEXT("DivinityCondensePct")).Percent;   // 独登绝顶：司祭以下变慢（内容审核第 5 批）
		return FMath::Max(0.0f, (Pray + GetPostCondense(World, Handle) + GetCityAuraCondense(World, Handle, AuraCache)
			+ XWModifiers::Apply(World, FModifierTarget::OfPerson(Handle), TEXT("DivinityCondense"), 0.0f)) * FMath::Max(0.0f, 1.0f + Pct / 100.0f));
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
		if (!P || XWGodKingdom::IsKingdomGod(World, H)) { continue; }   // 准神不再凝聚：他的神性就是国库（神国，用户 11-11）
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

FName FreeWonderOfCiv(const FXWWorld& World, FCivilizationHandle Civ, FName Pathway)
{
	if (!Civ.IsSet()) { return NAME_None; }
	for (const FWonderDef& Def : XWWonder::GetAll())   // 表序：确定
	{
		if (Def.Pathway != Pathway) { continue; }
		const FCity* Owner = World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id));
		if (!Owner || Owner->Civilization != Civ) { continue; }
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
	if (!P || P->bSkillsSealed) { return NAME_None; }   // 术式被封的不选神赐（2.0 落地 B1-4）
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
	if (Target > ESequenceRank::Angel) { return EBreakthroughResult::NotOpenYet; }   // 准神不走吃叶子晋升，走神挑与容纳仪式（`CanContain`，2.0 落地 B6-7）
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(Person->Rank);
	if (!Cost) { return EBreakthroughResult::NotOpenYet; }

	// --- 果实：本国结了这一阶的果实，晋升仪式才开放（2.0 落地 B6-5，D7-6；读星位图的果实，`IsUnlocked(SequenceRank)`） ---
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
		if (!Civ || !XWProgress::IsUnlocked(EUnlockType::SequenceRank, FName(GetSequenceRankId(Target)), Civ->Progress, World.GetTrees())) { return EBreakthroughResult::RiteNotOpen; }
	}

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
	case ESequencePromoteNeed::Wonder:   // 天使（6c）：本国有一座本途径、没人绑的构筑神迹（哪座城都行；用户 11-15 第 55 问甲，原来要住在那座城）
		if (FreeWonderOfCiv(World, Person->Civilization, Pathway).IsNone()) { return EBreakthroughResult::NoWonder; }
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
	{
		TArray<FItemHandle> Held;   // 稳定的理性之叶（神谕的新道具，内容审核第 3 批）：带在身上就算进理性容量，晋升时不吃掉（它的类别不是理性之叶，挑不进上面那几件）
		XWItems::GetHeldBy(World, Handle, Held);
		for (FItemHandle H : Held)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (D && D->Category == FName(TEXT("StableLeaf"))) { Stored += It->StoredReason; }
		}
	}
	const float Threshold = GetDivinityThreshold(Target);
	if (Person->ReasonCapacity + Stored < Threshold) { return EBreakthroughResult::NotEnoughReason; }
	if (Person->GetHeldDivinity() < Threshold) { return EBreakthroughResult::NotEnoughDivinity; }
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
	OutRaw[(int32)EAttribute::Strength] += XWModifiers::Apply(World, FModifierTarget::OfPerson(Handle), TEXT("PromotionAttr.Strength"), 0.0f);   // 骑士学院设立令（内容审核第 5 批）
	OutRaw[(int32)EAttribute::Agility] += XWModifiers::Apply(World, FModifierTarget::OfPerson(Handle), TEXT("PromotionAttr.Agility"), 0.0f);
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
			{ XW_DIAG_SCOPE("Leaf: PromoteFailed"); for (FItemHandle H : Appeasements) { XWItems::Destroy(World, H); } }
			FPerson* Person = World.GetEntities().FindPerson(Handle);
			SpendPromotionDivinity(*Person, NextRank(Person->Rank), World.SequenceParams);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s failed a perfect promotion (success %.1f%%): appeasements lost, divinity left %.0f"),
				*Person->Name, Chance * 100.0f, Person->GetHeldDivinity());
			return EBreakthroughResult::PromotionFailed;
		}
	}

	// --- 吃掉：凝固的理性从物搬进人的理性容量（池子不动，守恒） ---
	{
		XW_DIAG_SCOPE("Leaf: Promote");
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
	if (Target == ESequenceRank::Angel)   // 天使（6c）：绑本国表序第一座本途径、没人绑的构筑神迹（用户 11-15 第 55 问甲）
	{
		const FName Wonder = FreeWonderOfCiv(World, Person->Civilization, World.GetPathwayOf(Handle));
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

void TickMythicForms(FXWWorld& World)
{
	const FSequenceParams& Params = World.SequenceParams;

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

			// ⚠️ 理性烧光了就撑不住了 —— ⭐ 自动收起形态。
			if (Person.ReasonCapacity <= 0.0f) { Person.bMythicFormActive = false; }
		});
}

namespace
{
	const FName SeqChosenKind(TEXT("Chosen"));
	const FName SeqGazeKind(TEXT("Gaze"));
}

FPersonHandle GetChosenOf(const FXWWorld& World, FGodHandle God)
{
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God)))
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(SeqChosenKind) && World.GetEntities().FindPerson(Tie.Target.AsPerson())) { return Tie.Target.AsPerson(); }
		}
	}
	return FPersonHandle();
}

void TickGodPick(FXWWorld& World)
{
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);   // 登记序：确定
	for (FGodHandle G : Gods)
	{
		const FGod* God = World.GetGods().Find(G);
		if (!God || God->bIsPlayerGod || God->State == EGodState::Fallen || God->Pathway.IsNone()) { continue; }   // 犹格：门之钥的准神只有主角
		if (!HasQuotaOnPathway(World, God->Pathway, ESequenceRank::QuasiGod)) { continue; }
		FPersonHandle Best;
		float BestGaze = 0.0f;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)   // 登记序：同样深取先登记的
		{
			if (P.IsMonster() || P.Rank != ESequenceRank::Angel || World.GetPathwayOf(H) != God->Pathway) { return; }
			const float Gaze = XWNetwork::Get(World, FNetNode::Of(G), SeqGazeKind, FNetNode::Of(H));
			if (Gaze > BestGaze) { BestGaze = Gaze; Best = H; }
		});
		const FPersonHandle Was = GetChosenOf(World, G);
		if (Best.IsSet() && Best != Was)
		{
			if (Was.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(G), SeqChosenKind, FNetNode::Of(Was), false, TEXT("GodPick")); }
			XWNetwork::SetLabel(World, FNetNode::Of(G), SeqChosenKind, FNetNode::Of(Best), true, TEXT("GodPick"));
			if (const FPerson* P = World.GetEntities().FindPerson(Best)) { UE_LOG(LogTemp, Log, TEXT("[XW] %s chose %s (gaze %.0f) to contain its trait"), *God->Name, *P->Name, BestGaze); }
		}
		const FPersonHandle Chosen = GetChosenOf(World, G);
		if (!Chosen.IsSet()) { continue; }
		const EBreakthroughResult ContainWhy = TryContain(World, Chosen);
		if (const FPerson* CP = World.GetEntities().FindPerson(Chosen); CP && CP->Civilization.IsSet())   // 长跑诊断：被挑中的天使容纳卡在哪（每国 `Rule AI <国> angel wonder:` 一行，数值统一调 11-13）
		{
			XWDiag::Count(TEXT("AngelWonder"), FName(*(FString(TEXT("Contain.")) + GetBreakthroughResultName(ContainWhy))), CP->Civilization.Index);
		}
		if (ContainWhy == EBreakthroughResult::WrongAppeasementCount)   // 神话叶子的保底（数值统一调，用户 11-13 定）：只差叶子满 WaitYears 年，在他城旁投一处落叶之地；没挖成（那一处没了）下一年再投
		{
			const FPerson* CP = World.GetEntities().FindPerson(Chosen);   // 按神 → 他的国计：古神挑的天使会换人，等的年数不跟着清零
			const FNetNode Nation = CP && CP->Civilization.IsSet() ? FNetNode::Of(CP->Civilization) : FNetNode();
			if (Nation.IsSet()) { XWNetwork::AddCount(World, FNetNode::Of(G), Nation, TEXT("MythicWait"), 1); }
			if (Nation.IsSet() && XWNetwork::GetCount(World, FNetNode::Of(G), Nation, TEXT("MythicWait")) >= XWParams::Get<FMythicGiftParams>().WaitYears && !XWExploration::HasMythicGift(World, God->Pathway))
			{
				XWExploration::PlaceMythicGift(World, Chosen, God->Pathway);
			}
		}
	}
}

EBreakthroughResult CanContain(const FXWWorld& World, FPersonHandle Handle, TArray<FItemHandle>* OutLeaves)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Person->IsMonster()) { return EBreakthroughResult::InvalidPerson; }
	if (Person->Rank >= ESequenceRank::QuasiGod) { return EBreakthroughResult::AtMaxRank; }
	if (Person->Rank != ESequenceRank::Angel) { return EBreakthroughResult::NotOpenYet; }
	const FName Pathway = World.GetPathwayOf(Handle);
	if (Pathway.IsNone()) { return EBreakthroughResult::NoPathway; }
	bool bChosen = false;
	World.GetGods().ForEachGod([&](FGodHandle G, const FGod& God) { bChosen |= God.Pathway == Pathway && XWNetwork::HasLabel(World, FNetNode::Of(G), SeqChosenKind, FNetNode::Of(Handle)); });
	if (!bChosen) { return EBreakthroughResult::NotChosen; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::SequenceRank, FName(GetSequenceRankId(ESequenceRank::QuasiGod)), Civ->Progress, World.GetTrees())) { return EBreakthroughResult::RiteNotOpen; }
	if (!HasQuotaOnPathway(World, Pathway, ESequenceRank::QuasiGod)) { return EBreakthroughResult::QuotaFull; }
	if (XWGodKingdom::HasKingdomGod(World, Person->Civilization, Handle)) { return EBreakthroughResult::QuotaFull; }   // 一国一位准神（神国，用户 11-11；亚当不算）
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
	if (!Cost) { return EBreakthroughResult::NotOpenYet; }
	// 吃什么：身上带的或首都国库的，品级不低于表里写的，种类各不相同（不看首项属性的照表）；按道具登记序挑够件数
	TArray<FItemHandle> Leaves;
	TSet<FName> Kinds;
	World.Items.ForEach([&](FItemHandle H, const FItemInstance& It)
	{
		if (Leaves.Num() >= Cost->Count) { return; }
		const FItemDef* Def = XWItems::FindDef(It.DefId);
		if (!Def || Def->Category != XWItems::GetAppeasementCategory() || (int32)It.Tier < (int32)Cost->Tier || Kinds.Contains(It.DefId)) { return; }
		if ((!Cost->bAnyAttribute && !FitsPathway(Pathway, It.DefId)) || !XWItems::IsAvailableTo(World, H, Handle)) { return; }
		Leaves.Add(H);
		Kinds.Add(It.DefId);
	});
	if (Leaves.Num() < Cost->Count) { return EBreakthroughResult::WrongAppeasementCount; }
	if (OutLeaves) { *OutLeaves = Leaves; }
	return EBreakthroughResult::Ok;
}

EBreakthroughResult TryContain(FXWWorld& World, FPersonHandle Handle)
{
	TArray<FItemHandle> Leaves;
	const EBreakthroughResult Why = CanContain(World, Handle, &Leaves);
	if (Why != EBreakthroughResult::Ok) { return Why; }
	{
		XW_DIAG_SCOPE("Leaf: Contain");
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		for (FItemHandle H : Leaves)
		{
			if (FItemInstance* It = World.Items.Find(H))
			{
				World.GetReasonPool().MoveIntoField(Person->ReasonCapacity, It->StoredReason);   // 舍入差额退回池子（守恒）
				It->StoredReason = 0.0f;
				XWItems::Destroy(World, H);
			}
		}
	}
	ApplyBreakthrough(Handle, ESequenceRank::QuasiGod, World);
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s contained the trait and became a quasi-god (%d leaves eaten)"), Person ? *Person->Name : TEXT("?"), Leaves.Num());
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::Promoted;
		E.Person = Handle;
		E.City = World.GetCities().GetCityOf(Handle);
		E.Count = (int32)ESequenceRank::QuasiGod;
		XWEvents::Note(World, MoveTemp(E));
	}
	return EBreakthroughResult::Ok;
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


// ---- C3 第 12 步人物面板的只读口（只读，不改规则） ----

namespace XWSequence
{
	ESequenceRank GetPromotionGates(const FXWWorld& World, FPersonHandle Handle, TArray<FPromotionGate>& Out)
	{
		Out.Reset();
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->IsMonster() || Person->Rank >= ESequenceRank::Angel) { return ESequenceRank::Num; }   // 准神不走这一套（神挑与容纳仪式）
		const ESequenceRank Target = (ESequenceRank)((int32)Person->Rank + 1);
		auto Add = [&Out](FName Id, bool bMet) -> FPromotionGate& { FPromotionGate& G = Out.AddDefaulted_GetRef(); G.Id = Id; G.bMet = bMet; return G; };

		// 果实（同 CanPromote：本国结了这一阶的果实）
		const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
		Add(TEXT("Fruit"), Civ && XWProgress::IsUnlocked(EUnlockType::SequenceRank, FName(GetSequenceRankId(Target)), Civ->Progress, World.GetTrees()));

		// 这一阶考的（序列表 PromoteNeed）
		switch (GetSequencePromoteNeed(Target))
		{
		case ESequencePromoteNeed::Faith:
			Add(TEXT("Faith"), Person->MainGod.IsSet());
			break;
		case ESequencePromoteNeed::Serve:
		{
			const int32 Need = GetSequencePromoteServeTurns(Target), Have = GetServedTurns(World, Handle);
			Add(TEXT("Serve"), Have >= Need).Missing = FMath::Max(0, Need - Have);
			break;
		}
		case ESequencePromoteNeed::Gazed:
		{
			const bool bGazed = Person->MainGod.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(Person->MainGod), TEXT("Gazed"), FNetNode::Of(Handle));
			Add(TEXT("Gazed"), bGazed).God = Person->MainGod;
			break;
		}
		case ESequencePromoteNeed::Wonder:
			Add(TEXT("Wonder"), !FreeWonderOfCiv(World, Person->Civilization, World.GetPathwayOf(Handle)).IsNone());
			break;
		default:
			break;
		}

		// 神性：持有到门槛；上限不到门槛时要先凝聚，按现在的凝聚速度估几年（只是估计）
		const float Threshold = GetDivinityThreshold(Target);
		{
			FPromotionGate& G = Add(TEXT("Divinity"), Person->GetHeldDivinity() >= Threshold);
			if (!G.bMet)
			{
				const float Gap = Threshold - FMath::Max(Person->GetDivinityCeiling(), Person->GetHeldDivinity());
				const float Rate = GetCondenseRate(World, Handle);
				G.Years = Gap <= 0.0f ? 0.0f : Rate > 0.0f ? Gap / Rate : -1.0f;
			}
		}

		// 理性容量（终身）：容量 + 吃下去的理性之叶 ≥ 门槛；这里按配方件数的标准品级估
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(Person->Rank);
		const float Leaves = Cost ? Cost->Count * XWAppeasement::GetTierStoredReason(Cost->Tier) : 0.0f;
		Add(TEXT("Reason"), Person->ReasonCapacity + Leaves >= Threshold);

		// 名额
		Add(TEXT("Quota"), HasQuotaOnPathway(World, World.GetPathwayOf(Handle), Target));
		return Target;
	}
}
