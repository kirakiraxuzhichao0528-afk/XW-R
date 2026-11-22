// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "Core/XWLog.h"
#include "Core/XWParams.h"
#include "Progress/CivilizationProgress.h"
#include "World/CityYields.h"
#include "World/CombatStats.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/ImprovementTypes.h"
#include "World/Modifiers.h"
#include "World/Regime.h"
#include "World/ResourceTypes.h"
#include "World/Revenue.h"
#include "World/SkillResearch.h"
#include "World/WorldEvents.h"

static void TickResearch(FXWWorld& World, FCivilizationHandle CivHandle, const FYields& CivYields);

// ---------------------------------------------------------------------------
// 国库
// ---------------------------------------------------------------------------

void XWHoldings::TickTreasuries(FXWWorld& World)
{
	// ⚠️⚠️ 照文明6 的**存储语义**，三类产出去向完全不同：
	//
	//     食物 / 生产力     **城市级**  存粮推增长、生产力推队列，不进国库
	//     科技 / 文化       ⭐ **不存储**  每回合直接流进对应的树
	//     金币 / 信仰 / 神性  进国库     跨城通用
	//
	// ⚠️ 曾经把科技与文化也存进国库，那是错的 —— 文明6 里它们不是货币，
	//    是直接烧掉的燃料。存起来会得到"攒了两百科技可以一口气买断科技树"。
	//
	// ⭐ 信仰是唯一**又存又烧**的：进国库，而神学研究从国库支取 ——
	//    于是**推神学树与买神迹建筑抢的是同一笔钱**。
	static const EYieldType TreasuryYields[] = {
		EYieldType::Gold, EYieldType::Divinity };

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	XWHoldings::MergeCapitals(World);   // 刚成为首都的城：余额并进国库（L4-1）

	for (FCivilizationHandle CivHandle : Civs)
	{
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ)
		{
			continue;
		}

		const FYields CivYields = XWCityYields::ComputeCivilizationYields(World, CivHandle);

		// 每座城的产出进这座城的库（首都 = 国库，第一版落地 L4-1）；神性不从神身上抽（L5a-2）
		TArray<FCityHandle> YieldCities;
		World.GetCities().GetCitiesOf(CivHandle, YieldCities);
		TMap<FCityHandle, FYields> Earned;   // 这回合每座城实际进账多少（上交按它，L4-2）
		for (FCityHandle YieldCity : YieldCities)
		{
		const FYields CityYields = XWCityYields::ComputeCityYields(World, YieldCity);
		for (EYieldType Yield : TreasuryYields)
		{
			float Amount = CityYields.Get(Yield);

			// 城的神性产出直接来自阿撒托斯，不扣任何神（第一版落地 L5a-2，用户定；原来从本国主神身上抽、神给不出就少进）

			XWHoldings::Earn(World, FHolder::OfCity(YieldCity), Yield, Amount, TEXT("CityYield"));
			Earned.FindOrAdd(YieldCity).Add(Yield, Amount);
		}
		}

		// --- ⭐ 战略资源存量（L0-4 的存量积累制，M5.1）---
		//
		// ⚠️ 只算**城市领土内**的地块 —— 地图上有一块铁不等于你能用。
		// ⏳ 文明6 里还要改良才算接入，那一条等 M5.2。
		{
			TArray<FCityHandle> OwnedCities;
			World.GetCities().GetCitiesOf(CivHandle, OwnedCities);

			for (FCityHandle CityHandle : OwnedCities)
			{
				const FCity* CityData = World.GetCities().Find(CityHandle);
				if (!CityData) { continue; }

				for (int32 TileIndex : CityData->OwnedTiles)
				{
					const FTile& Tile = World.GetMap().GetTile(TileIndex);
					if (!Tile.Resource.IsValid()) { continue; }

					const FResourceDefinition* Res = XWResources::Find(Tile.Resource);
					if (!Res || Res->StockpilePerTurn <= 0.0f) { continue; }

					// 资源显示（2026-09-26）：还看不见的资源不进存量
					if (!XWResources::IsVisibleTo(*Res, &Civ->Progress)) { continue; }

					// ⭐ 文明6：战略资源**改良之后才开始进存量**；奇珍同样（2026-09-27 ER-6-11c b）。
					// ⚠️ 地图上有一块铁 ≠ 你能用它 —— 得先派人去建矿山。
					const FImprovementDef* Imp = Tile.GetWorkingImprovement().IsValid()   // 被破坏的不入库（d4-c）
						? XWImprovements::Find(Tile.Improvement) : nullptr;
					if (!Imp || !Imp->Improves(Res->Name)) { continue; }

					Civ->ResourceStockpile.FindOrAdd(Res->Name)
						+= Res->StockpilePerTurn;
				}
			}
		}

		// --- 建筑点数入库 + 攒满得术式（ER-6-11a；B6-19 改一步）---
		{
			TArray<FName> Gained;
			XWSkillResearch::TickCivilization(World, CivHandle, Gained);
		}

		// --- ⭐ 三棵树的研究（M4）---
		TickResearch(World, CivHandle, CivYields);

		// --- ⭐ 维护费（L3-2）---
		//
		// ⚠️ 金币耗尽时强制拆建筑。经济压力是真实约束，
		//    也是玩家介入的杠杆 —— **搞垮敌国的经济**。
		// L4-1：楼与区域的维护从本城的库扣；人的维护从他所在（在地图上 = 出发）的城扣，没有城的从国库扣
		TArray<FCityHandle> CivCities;
		World.GetCities().GetCitiesOf(CivHandle, CivCities);
		for (FCityHandle City : CivCities)
		{
			XWHoldings::Spend(World, FHolder::OfCity(City), EYieldType::Gold, World.GetDistricts().GetCityGoldMaintenance(City), TEXT("Maintenance"));
		}

		// --- ⭐⭐ **人口维护费**（M7.1，2026-09-06 用户定）---
		//
		//   > 「需要用金币维护，**每个人都需要一定的维护费**，
		//   >   **序列越高维护费越高**」
		//
		//   ⭐ 这条解掉了「本作没有单位，那单位维护费挂谁身上」那个悬案：
		//      **挂在人身上，因为人就是单位。**
		//
		//   ⚠️⚠️ 于是「多养几个天使」第一次有了**经济代价** ——
		//      ⭐ 一个准神抵六百个凡人。
		//      ⏳ 与 L3-2 那次事故（金币归零 → 建筑被逐个拆光）在同一条线上。
		{
			for (FPersonHandle PersonHandle : Civ->People)   // ⚠️ 按名单顺序 —— 确定性
			{
				if (const FPerson* Person = World.GetEntities().FindPerson(PersonHandle))
				{
					FCityHandle Home = World.GetCities().GetCityOf(PersonHandle);
					if (!Home.IsSet()) { Home = Person->FromCity; }
					const FCity* HomeCity = World.GetCities().Find(Home);
					const FHolder Payer = HomeCity && HomeCity->Civilization == CivHandle ? FHolder::OfCity(Home) : FHolder::Treasury(CivHandle);
					const float UpkeepPct = XWModifiers::Get(World, FModifierTarget::OfPerson(PersonHandle), TEXT("UpkeepPct")).Percent;   // 人人可登的阶梯（内容审核第 5 批）
					XWHoldings::Spend(World, Payer, EYieldType::Gold, XWCombatStats::GetUpkeepFor(*Person, World.CombatParams) * FMath::Max(0.0f, 1.0f + UpkeepPct / 100.0f), TEXT("Upkeep"));
					// 差事工钱（L9c 货物流通收拢 G10）：在外办差事、外派工作的人每回合另拿一份；城里市民的工钱在城的结账里发。
					// 不再凭空发（内容审核第 8 批，D7-4 第三节）：从这桩差事的受益人转给他（王下的是国库），没写受益人的从本国国库；付不出照样转、库成负数算欠饷
					const float ErrandWage = XWParams::Get<FRevenueParams>().ErrandWage;
					if (ErrandWage > 0.0f && !Person->IsMonster() && XWErrands::IsOccupied(World, PersonHandle))
					{
						const FErrand* Job = XWErrands::FindActiveOf(World, PersonHandle);
						const FHolder WagePayer = Job && Job->Beneficiary.IsSet() ? Job->Beneficiary : FHolder::Treasury(CivHandle);
						XWHoldings::Transfer(World, WagePayer, FHolder::OfPerson(PersonHandle), EYieldType::Gold, ErrandWage, TEXT("ErrandWage"));
					}
				}
			}
		}

		// 城结完账：发俸、上交（截留、贪）、城库负了几回合（第一版落地 L4）
		for (FCityHandle City : CivCities)
		{
			const FYields* E = Earned.Find(City);
			XWRevenue::SettleCity(World, City, E ? *E : FYields());
		}

		// --- ⚠️⚠️⚠️ **强拆已关闭**（M8.7-R，2026-09-09 用户定）---
		//
		//   > 用户原话：「把拆建筑取消，⭐ 先让 AI 不能拆建筑，
		//   >   ⏳ 之后具体算模型的时候再优化」
		//
		//   ⭐ 关掉的理由是实测出来的：600 回合里**纪念碑完成了 69 次、
		//      强拆 191 栋** —— ⚠️ 「建了拆、拆了建」的稳定震荡。
		//   ⭐⭐ 而拆掉的楼带走的是**专家岗位**（岗位来自建筑），
		//      ⚠️ 那正是「特色区域上岗 = 0」的上游：晋升链的第一道门。
		//
		//   【⚠️ 关掉它的代价，说清楚】
		//
		//     ⭐ 强拆是**唯一的止损阀** —— 关掉之后国库会一直往负数走。
		//     ⚠️ 建造侧的防震荡闸看的是**净金币流**（收入 − 维护），
		//        ⭐ 那本来就已经 ≤ 0 了，所以闸的行为**不变** ——
		//        ⭐⭐ 变的只是「楼不再消失」。
		//     ⚠️⚠️ 负债**不偷偷抹平**：⭐ 一个越来越负的国库摆在面板上，
		//        比一个悄悄拆楼的世界诚实得多。
		//
		//   🔗 真正的解法是经济模型（收入 / 维护费 / 该不该建）—— 归 M8.8。
		if (XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Gold) < 0.0f)
		{
			// ⚠️ 只记一次「第一次欠债」，⭐ 免得每回合刷屏
			if (!Civ->bInGoldDebt)
			{
				Civ->bInGoldDebt = true;
				UE_LOG(LogXWCore, Log,
					TEXT("[XW.World] Civilization %s is in debt (treasury %.1f gold); forced demolition is off, so buildings stay, but the debt cannot be repaid yet."),
					*Civ->Name, XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Gold));
			}
		}
		else
		{
			Civ->bInGoldDebt = false;
		}
	}
}

// ---------------------------------------------------------------------------
// 三棵树的研究
// ---------------------------------------------------------------------------

/** ⭐ 三棵树的研究推进（M4） */
static void TickResearch(FXWWorld& World, FCivilizationHandle CivHandle, const FYields& CivYields)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		return;
	}

	const FProgressTreeSet& Trees = World.GetTrees();

	// ⚠️ 按枚举顺序遍历三棵树，不按哈希 —— 保证可复现
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		const EProgressTree Tree = (EProgressTree)TreeIndex;

		// --- 没在研究就自动挑一个 ---
		//
		// ⏳ AI 真正的选择逻辑在 M8（效用评估）。这里只是个确定性的默认，
		//    否则三棵树会一直空着，整个系统在长跑里等于不存在。
		// 规则兜底开着、有王：研究由王下令（AI c2），这里不再替他挑
		// 犹格之国（玩家操控）在临世交给王之前也由这里代选，研究不再空着停下（2.0 落地 B6-16，C1 再交给王）
		const bool bKingDecides = World.AIParams.bRuleAI && World.GetEntities().FindPerson(XWGovernor::GetMonarch(World, CivHandle)) && !World.IsPlayerControlled(CivHandle);
		if (!bKingDecides && Civ->Progress.GetCurrentResearch(Tree).IsNone())
		{
			const FName Next = XWProgress::PickNextResearch(Tree, Civ->Progress, Trees);
			if (!Next.IsNone())
			{
				XWProgress::SetResearch(Next, Civ->Progress, Trees);
			}
		}

		// --- 算这一回合有多少燃料 ---
		//
		// ⭐ 2026-09-26：三条树都只看**每回合的产出**，不从国库支取。
		//    神性不再推研究（秘仪星河 2.0 落地 B6-15 并掉）。
		const float Fuel = CivYields.Get(GetTreeFuel(Tree));

		if (Fuel <= 0.0f)
		{
			continue;
		}

		FName Completed;
		const FProgressNode* Current = Trees.FindNode(Civ->Progress.GetCurrentResearch(Tree));
		const float Cost = Current ? Current->Cost : 0.0f;   // 灵感、传播 2.0 落地 B6-14 删
		XWProgress::InvestFuel(
			Tree, Fuel, Civ->Progress, Trees, Cost, Completed);

		if (!Completed.IsNone())
		{
			FWorldEvent Done;   // 最近发生的事（AI b5）
			Done.Kind = EWorldEventKind::ResearchDone;
			Done.Civ = CivHandle;
			Done.Id = Completed;
			XWEvents::Note(World, MoveTemp(Done));
			Civ = World.GetEntities().FindCivilization(CivHandle);
		}
	}

	// --- 体制 ---（2.0 落地 D2-7：政体固定一套，不选不换；这里只补建体制的组织）
	XWRegime::EnsureOrganization(World, CivHandle);

	// 时代不再由星位图推进（重做落地 3a：全世界共用，由晋升推进，`XWEra`）
}
