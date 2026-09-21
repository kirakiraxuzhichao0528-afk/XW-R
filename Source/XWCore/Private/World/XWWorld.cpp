// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"

#include "Algo/StableSort.h"

#include "Entity/PersonTemplate.h"
#include "Entity/PersonFactory.h"
#include "World/DivinitySuppression.h"
#include "World/AppeasementTypes.h"
#include "MapGen/MapGenContext.h"
#include "Progress/BoostDetector.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "Entity/GodTypes.h"
#include "World/DivineState.h"
#include "World/Loyalty.h"
#include "World/Pantheon.h"
#include "World/Governor.h"
#include "World/TileAppeal.h"
#include "World/TradeRoutes.h"
#include "World/Wandering.h"
#include "Progress/PolicyContent.h"
#include "World/ResourceTypes.h"
#include "Progress/ProgressTree.h"

FXWWorld::FXWWorld()
{
	BindTurnHooks();
}

void FXWWorld::Reset()
{
	GenResult = FWorldGenResult();
	GatherCooldowns.Reset();
	ImprovementWorks.Reset();
	TradeRoutes.Reset();
	PenetrationLedger.Reset();
	LastLoyaltyReport.Reset();
	DirtyAppealTiles.Reset();
	Entities.Reset();
	Cities.Reset();
	Districts.Reset();
	Gods.Reset();
	Clamor.Reset();
	YogPower.Reset();     // ⭐ 犹格之力整局九次（M6.6）
	YogBarrier.Reset();   // ⭐ 屏障重新立起来（M6.6-R）
	Adam = FPersonHandle();   // ⭐ 亚当只在真开局才有（M6.6-R）
	LastCityFoundedTurn = -1000;   // ⭐ AI 建城的冷却（M6.8）
	DivinityLedger.Reset();       // ⭐ 神性总账（M6.7）
	ScatteredDivinity.Reset();    // ⭐ 散落在地图上的神性（M6.7）
	QueuedLeaks.Reset();          // ⭐ 等着结算的外泄事件（M6.8）
	Items.Reset();
	TurnManager.Reset();
	Occupancy.Reset();
	Knowledge.Reset();
	ReasonPool.Initialize(InitialTotalReason);
	SimulationStream.Initialize(0);
}

void FXWWorld::BindTurnHooks()
{
	if (bHooksBound)
	{
		return;
	}

	TurnManager.OnPhase(ETurnPhase::TurnBegin).AddRaw(this, &FXWWorld::OnTurnBegin);
	TurnManager.OnPhase(ETurnPhase::CivilizationResolution)
		.AddRaw(this, &FXWWorld::OnCivilizationResolution);
	bHooksBound = true;
}

void FXWWorld::InitializeFromGeneration(const FMapGenContext& Context,
	int32 PeoplePerCivilization)
{
	Reset();
	BindTurnHooks();

	XWWorldMapBuilder::Build(Context, GenResult);

	// ⭐ 校验开局约束。⚠️ 失败时把原因喊出来 —— 静默 return 的症状是
	//    「少了一个文明」，不报错、极难定位。
	const FWorldGenValidation GenCheck = GenResult.Validate();
	if (!GenCheck.bOk)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[XW] ⚠️⚠️ 世界生成校验未通过：%s"), *GenCheck.Reason);
		return;
	}

	// ⭐⭐ 订阅地块变更，维护魅力度的增量失效（M5.4）。
	//
	// ⚠️⚠️ **必须在这里绑，不能在 BindTurnHooks 里**：
	//    Reset() 会整个换掉 GenResult（连同里面的 FWorldMap），
	//    委托跟着一起没了；而 bHooksBound 已经是 true，重绑会被跳过。
	//    ⭐ 症状是"建了矿山却没有任何格子被标脏" —— 不报错，只是不生效。
	GenResult.Map.OnTileChanged().AddRaw(this, &FXWWorld::OnTileChangedForAppeal);

	const FHexGrid& Grid = GetGrid();
	const int32 Width = Grid.GetWidth();
	const int32 Height = Grid.GetHeight();

	// 结算用的随机流与地图种子挂钩，保证整局可复现
	SimulationStream.Initialize(Context.GetParams().Seed ^ 0x5EED5EED);
	ReasonPool.Initialize(InitialTotalReason);

	// 每个起始点建一个文明，并在附近放几个人
	FRandomStream Stream(Context.GetParams().Seed);

	for (int32 CivIndex = 0; CivIndex < GenResult.StartPositions.Num(); ++CivIndex)
	{
		const int32 StartTile = GenResult.StartPositions[CivIndex];

		FCivilization Civ;
		Civ.Name = FString::Printf(TEXT("文明%d"), CivIndex + 1);
		Civ.StartTile = StartTile;

		Civ.Treasury.Set(EYieldType::Gold, InitialTreasuryGold);

		const FCivilizationHandle CivHandle = Entities.AddCivilization(MoveTemp(Civ));
		Knowledge.InitializeCivilization(CivHandle, Width, Height);

		// 在起始点周围找可站的格子放人
		TArray<int32> Spiral;
		Grid.GetSpiral(StartTile, 2, Spiral);

		int32 Placed = 0;
		for (int32 TileIndex : Spiral)
		{
			if (Placed >= PeoplePerCivilization)
			{
				break;
			}
			if (!XWMovement::IsPassable(GetMap().GetTile(TileIndex), MovementParams))
			{
				continue;
			}

			// ⭐ 造人唯一入口（2026-09-19）
			FPerson Person = XWPersonTemplates::RollDefault(Stream);
			Person.State = EPersonState::OnMap;
			Person.TileIndex = TileIndex;
			Person.MovementLeft = Person.MaxMovement;

			const FPersonHandle Handle = Entities.AddPerson(CivHandle, MoveTemp(Person));
			if (Handle.IsSet())
			{
				Occupancy.OnPersonMoved(Handle, INDEX_NONE, TileIndex);

				// ⭐ 从犹格池划走容量 —— ⚠️ 不能凭空生成，否则守恒破掉
				if (FPerson* Spawned = Entities.FindPerson(Handle))
				{
					XWReason::DrawCapacityFromPool(*Spawned, ReasonPool);
				}
				++Placed;
			}
		}
	}

	// ⚠️⚠️ **这里刻意不给文明建城**（M8.6-4，2026-09-09 试过又回滚）。
	//
	//   ⭐ 「有了城才称得上文明」是用户定的规则，⚠️ 于是我一度在这里
	//      给每个直开局的文明当场种一座城。
	//   ⚠️⚠️ 实测：**73 个测试当场变红** —— ⭐ 它们全都假设直开局给的是
	//      「4 个人在地图上、一座城都没有」，好让测试自己去建城。
	//      建城会吃掉 3 个人（他们变成市民离开地图），⭐⭐ 于是
	//      「人不在地图上」「建不了城」「测试要自己把首都种出来」一起红。
	//
	//   ⭐ 改法见 `FCivilization::bEverHadCity`：⚠️ 「丢光城就解散」的判据
	//      改成**曾经有过城**。⭐⭐ 那本来就更准 ——
	//      「**战败**」的定义是「曾经有、现在没了」，不是「没有」。
	//   ⏳ 直开局是测试用的作弊入口，它造出来的文明处在一个
	//      「还没建城」的过渡态，⚠️ 不是战败。

	// ⭐⭐ 造神并绑给文明（M6.1）。
	// ⚠️ 必须在文明都建好之后 —— 绑定是双向的。
	CreatePantheon(/*bBindToCivilizations*/ true);

	// ⭐⭐ 记下神性基准 —— ⚠️ 必须在造完神谱之后（M6.7）
	XWDivinityLedger::EstablishBaseline(*this);

	RefreshAllKnowledge();
}

/**
 * ⭐⭐ **真开局**（M6.6-R4）—— 地球上什么都没有。
 *
 * ⚠️ 与 `InitializeFromGeneration` 的差别只有三处，⭐ 但每一处都是设定：
 *
 * ```
 * ① 不造文明、不造人   ⭐ 「开局什么都没有」
 * ② 神全在场外         ⭐ 「只有犹格在地球上」
 * ③ 造亚当 + 开人类涌现 ⭐ 「第一批人类都是亚当生的」
 * ```
 */
void FXWWorld::InitializeNewGame(const FMapGenContext& Context)
{
	Reset();
	BindTurnHooks();

	XWWorldMapBuilder::Build(Context, GenResult);

	// ⭐ 校验开局约束。⚠️ 失败时把原因喊出来 —— 静默 return 的症状是
	//    「少了一个文明」，不报错、极难定位。
	// ⭐ MF.4（2026-09-16 用户定）：真开局不查起始点 —— 回合 0 没有文明；改查「亚当有地方降生」
	const FWorldGenValidation GenCheck = GenResult.ValidateForNewGame(MovementParams);
	if (!GenCheck.bOk)
	{
		UE_LOG(LogTemp, Error,
			TEXT("[XW] ⚠️⚠️ 世界生成校验未通过：%s"), *GenCheck.Reason);
		return;
	}

	// ⚠️ 与直开局同一个理由：Reset 换掉了 GenResult，委托要重新绑
	GenResult.Map.OnTileChanged().AddRaw(this, &FXWWorld::OnTileChangedForAppeal);

	SimulationStream.Initialize(Context.GetParams().Seed ^ 0x5EED5EED);
	ReasonPool.Initialize(InitialTotalReason);

	// ⭐⭐ 造神谱 —— ⚠️ **不绑任何文明**（开局本来就没有文明）。
	//    ⭐ 于是所有神都在场外，只有犹格在场。
	CreatePantheon(/*bBindToCivilizations*/ false);

	// ⭐⭐ 记下神性基准 —— ⚠️ 必须在造完神谱之后（M6.7）
	XWDivinityLedger::EstablishBaseline(*this);

	// ⭐⭐ H-93（2026-09-21 用户定）：**犹格开局就有投影** ——「他本来就在」。
	//
	//   ⚠️⚠️ XY-7 之后文明**只能**从呓语来，⭐ 而犹格从不走降临流程
	//      （开局就钉在星图原点）—— 不给他投影的话，他**永远没有信徒、永远没有文明**。
	//      ⭐ 以前他的文明来自已删除的「每回合 4%」路径（按顺序他排第一）。
	//   ⭐ 选址规则与外神**完全一样**；⭐ 他第一个投影，所以拿到陆地最多的位置，
	//      后来的神都得避开他（不重叠）。
	XWOuterGods::ProjectGod(Gods.FindPlayerGod(), *this);

	// --- ⭐⭐ 亚当 ---
	//
	//   世界观文档 四：犹格介入造物主与黑山羊的交合，促成了
	//   **天使之王·亚当（黑山羊特质）**的降生；⭐ 人类是亚当分化理性生的。
	//
	//   ⚠️ 他**不属于任何文明** —— 开局根本没有文明。
	//   ⏳ 途径用占位 `Path.Shub`（用户定：莎布本体之后再设计）。
	{
		// ⭐⭐ **深海海底的囚笼**（用户 2026-09-19 定）——
		//    ⚠️ 不再是「第一块站得住的地」。
		const int32 Site = FindAdamCageTile();
		if (Site == INDEX_NONE)
		{
			// ⚠️ 用 Error：⭐ 一张没有深海的地图是生成器出了问题，
			//    而"亚当没落地"的症状是**一局里永远不会有人类**。
			UE_LOG(LogTemp, Error,
				TEXT("[XW] 真开局：地图上找不到深海 —— 亚当的囚笼无处安放，他未降生。"));
		}
		else
		{
			// --- ⭐⭐ 有作者版就用作者版（用户 2026-09-20 定）---
			//
			//   ⚠️ 工坊里捏的那条「亚当」是**特意配过的**，
			//      ⭐ 不用它的话那份配置就只是个摆设。
			//   ⚠️⚠️ 仍然要走 `RollDefault` 打底再覆盖 ——
			//      ⭐ `ToPerson` 只填出生参数，⚠️ 而 `FPerson` 上还有一堆
			//      运行时字段（状态、神性、污染…），⭐⭐ 少填一个的后果
			//      是"亚当身上某个数是 0"，而那不报错。
			FPerson AdamPerson = XWPersonTemplates::RollDefault(SimulationStream);

			if (AuthoredAdam.IsSet())
			{
				const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
				const FPerson Authored = AuthoredAdam->ToPerson(
					Template.AttributeBase, Template.MortalMovement);

				AdamPerson.Gender = Authored.Gender;
				AdamPerson.Age = Authored.Age;
				AdamPerson.Height = Authored.Height;
				AdamPerson.Weight = Authored.Weight;
				AdamPerson.Personality = Authored.Personality;
				AdamPerson.Attributes = Authored.Attributes;

				// ⚠️⚠️ 容量只是**申请额** —— ⭐ 下面 `DrawCapacityFromPool`
				//    会按池子实付回写，守恒不破。
				AdamPerson.ReasonCapacity = Authored.ReasonCapacity;

				UE_LOG(LogTemp, Display,
					TEXT("[XW] ⭐ 亚当用工坊里那条：理性容量 %.0f｜成长 %.2f/%.2f/%.2f/%.2f"),
					AdamPerson.ReasonCapacity,
					AdamPerson.Attributes.Growth[0], AdamPerson.Attributes.Growth[1],
					AdamPerson.Attributes.Growth[2], AdamPerson.Attributes.Growth[3]);
			}

			AdamPerson.Name = AdamName;
			AdamPerson.Rank = ESequenceRank::AngelKing;
			AdamPerson.AssignedPathway = CivBirthParams.AdamPathway;
			AdamPerson.State = EPersonState::OnMap;
			AdamPerson.TileIndex = Site;

			// --- ⭐⭐ 囚笼 = **移动力 0** ---
			//
			//   ⚠️ 用户定：他被囚禁在那里，一直生孩子。
			//   ⭐ 不新造「囚禁」状态 —— ⚠️ 新造一个状态意味着每一处
			//      判断「这个人能不能动」的地方都要多认识一种情况，
			//      ⭐⭐ 而移动力 0 是**现有系统本来就懂**的表达。
			//   ⏳ 真要做「打破囚笼」那种剧情时再回来换。
			AdamPerson.MaxMovement = 0.0f;
			AdamPerson.MovementLeft = 0.0f;

			// ⭐ 无归属 —— ⚠️ 名额也不查：名额是按文明算的，他没有文明
			Adam = Entities.AddUnaffiliatedPerson(MoveTemp(AdamPerson));

			if (Adam.IsSet())
			{
				PlacePersonAt(Adam, Site);

				if (FPerson* Spawned = Entities.FindPerson(Adam))
				{
					XWReason::DrawCapacityFromPool(*Spawned, ReasonPool);
				}

				// ⭐⭐ 外观也用作者版 —— ⚠️ 不写进去的话
				//    `GetOrRollAppearance` 会给他另滚一张脸。
				if (AuthoredAdam.IsSet())
				{
					Appearances.Add(Adam, AuthoredAdam->Appearance);
				}

				// ⚠️⚠️ 亚当在水面**之下** —— ⭐ 画面上很可能根本看不见他。
				//    ⭐⭐ 一个永远看不见的东西和不存在长得一样，
				//    所以**把坐标打出来**：验证"他到底在不在"只能靠这一行。
				UE_LOG(LogTemp, Display,
					TEXT("[XW] ⭐ 亚当降生于深海囚笼：地块 %d（%d, %d），移动力 0。"),
					Site, Site % GetGrid().GetWidth(), Site / GetGrid().GetWidth());
			}
		}
	}

	// ⭐ 亚当开始生人 —— ⚠️ 直开局里这个开关是关着的
	CivBirthParams.bHumanEmergence = true;

	RefreshAllKnowledge();
}

/** ⭐ 地图上第一块站得住的地 —— ⚠️ 只在真开局给亚当找落脚点时用 */
int32 FXWWorld::FindFirstPassableTile() const
{
	const FHexGrid& Grid = GetGrid();
	const int32 TileCount = Grid.GetWidth() * Grid.GetHeight();

	// ⚠️⚠️ **不能写 `TileCount / 2`**（2026-09-20 实机查出）——
	//
	//   ⭐ 60x40 的图上 `TileCount / 2 = 1200`，而 `1200 % 60 == 0`：
	//      ⚠️⚠️ 那是**左边缘的中点**，不是地图中心。
	//   ⭐⭐ 这一行旁边本来就写着「从地图中心往外找」——
	//      那个意图**从来没实现过**，而且不报错。
	const int32 Center = (Grid.GetHeight() / 2) * Grid.GetWidth() + Grid.GetWidth() / 2;

	TArray<int32> Spiral;
	Grid.GetSpiral(Center, FMath::Max(Grid.GetWidth(), Grid.GetHeight()), Spiral);

	for (int32 TileIndex : Spiral)
	{
		if (TileIndex < 0 || TileIndex >= TileCount) { continue; }
		if (XWMovement::IsPassable(GetMap().GetTile(TileIndex), MovementParams))
		{
			return TileIndex;
		}
	}

	return INDEX_NONE;
}

void FXWWorld::SetBirthPool(TArray<FAuthoredCharacter>&& Characters)
{
	BirthPool.Reset();
	BirthPool.Reserve(Characters.Num());
	BirthPoolCursor = 0;
	bBirthPoolExhaustedLogged = false;
	AuthoredAdam.Reset();

	// --- ⚠️⚠️ 把「亚当」从名单里**挑出来** ---
	//
	//   ⭐ 用户 2026-09-20：「亚当是开局就有的，不是放进去的」。
	//   ⚠️⚠️ 不挑的话他会排在出生池里，被亚当自己**生出来** ——
	//      ⭐⭐ 世界上就有两个亚当，而这件事**不报错**。
	//
	//   ⭐ 名字表里早就挡掉了「亚当」（生成脚本里有断言），
	//      ⚠️ 但挡不住玩家在工坊里自己捏一个。
	int32 ExtraAdams = 0;

	for (FAuthoredCharacter& Character : Characters)
	{
		if (Character.Name == AdamName)
		{
			if (!AuthoredAdam.IsSet())
			{
				AuthoredAdam = MoveTemp(Character);
			}
			else
			{
				// ⚠️ 捏了好几个亚当 —— ⭐ 用第一个，其余丢掉并出声。
				++ExtraAdams;
			}
			continue;
		}

		BirthPool.Add(MoveTemp(Character));
	}

	UE_LOG(LogTemp, Display,
		TEXT("[XW] ⭐ 出生池灌入 %d 个角色｜作者版亚当：%s"),
		BirthPool.Num(),
		AuthoredAdam.IsSet() ? TEXT("有") : TEXT("无（开局随机滚）"));

	if (ExtraAdams > 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] ⚠️ 名单里有 %d 个多余的「%s」—— 已丢弃，只用第一个。"),
			ExtraAdams, AdamName);
	}
}


bool FXWWorld::TakeFromBirthPool(FPerson& OutPerson, FAppearance& OutAppearance)
{
	if (BirthPoolCursor >= BirthPool.Num())
	{
		// ⚠️ 只打一次 —— ⭐ 每回合刷一行没有意义，
		//    ⭐⭐ 但**这一行必须有**：从"设计好的人"切到"随机滚的人"
		//    是玩家看得出来的变化，日志里不说的话没人知道是什么时候切的。
		if (!bBirthPoolExhaustedLogged)
		{
			bBirthPoolExhaustedLogged = true;

			if (BirthPool.Num() > 0)
			{
				UE_LOG(LogTemp, Display,
					TEXT("[XW] ⭐ 出生池的 %d 个角色已全部降生 —— 之后回退到随机生成。"),
					BirthPool.Num());
			}
			else
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[XW] ⚠️ 出生池是空的（没有灌过名单）—— 亚当生的人全部随机滚。"));
			}
		}
		return false;
	}

	const FAuthoredCharacter& Authored = BirthPool[BirthPoolCursor++];

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
	OutPerson = Authored.ToPerson(Template.AttributeBase, Template.MortalMovement);
	OutAppearance = Authored.Appearance;

	return true;
}


int32 FXWWorld::FindAdamCageTile() const
{
	const FHexGrid& Grid = GetGrid();
	const int32 TileCount = Grid.GetWidth() * Grid.GetHeight();
	if (TileCount <= 0) { return INDEX_NONE; }

	// ⚠️ 从地图中心往外找 —— ⭐ 与找陆地那条用同一个起点。
	//    ⚠️⚠️ 同样**不能写 `TileCount / 2`**：那个值落在左边缘上。
	const int32 Center = (Grid.GetHeight() / 2) * Grid.GetWidth() + Grid.GetWidth() / 2;

	TArray<int32> Spiral;
	Grid.GetSpiral(Center, FMath::Max(Grid.GetWidth(), Grid.GetHeight()), Spiral);

	int32 AnyOcean = INDEX_NONE;
	TArray<int32> Neighbors;

	for (int32 TileIndex : Spiral)   // ⚠️ 螺旋顺序固定 —— 确定性
	{
		if (TileIndex < 0 || TileIndex >= TileCount) { continue; }
		if (GetMap().GetTile(TileIndex).Terrain != ETerrainType::Ocean) { continue; }

		// ⭐ 记下第一块大洋作为兜底
		if (AnyOcean == INDEX_NONE) { AnyOcean = TileIndex; }

		// ⭐⭐ 优先要**四周全是水**的 —— ⚠️ 贴着岸的那种不叫深海，
		//    而且亚当坐在沙滩边上和"深海囚笼"完全不是一回事。
		Grid.GetNeighbors(TileIndex, Neighbors);

		bool bSurroundedByWater = true;
		for (int32 Neighbor : Neighbors)
		{
			if (Neighbor < 0 || Neighbor >= TileCount) { continue; }
			if (!GetMap().GetTile(Neighbor).IsWater())
			{
				bSurroundedByWater = false;
				break;
			}
		}

		if (bSurroundedByWater) { return TileIndex; }
	}

	// ⚠️ 整张图没有一块"四周全水"的大洋 —— ⭐ 退回任意一块大洋。
	//    ⏳ 小地图 / 高陆地占比时会走到这里。
	if (AnyOcean != INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] ⚠️ 找不到四周全是水的深海 —— 亚当的囚笼退到地块 %d（贴岸）。"),
			AnyOcean);
	}
	return AnyOcean;
}

/**
 * ⭐⭐ 开局造出这一局的神谱（M6.1）。
 *
 * ⚠️ 神是**一等实体**：这里造的是神，不是"文明的一个属性"。
 *    ⭐ 文明灭亡后它们**还在**，只是变成无主 ——
 *       而那正是"后期始终有新变量入场"的唯一来源（L1-0）。
 *
 * ⭐ 用**模拟流**撒星图：同种子必出同一张星图。
 */
void FXWWorld::CreatePantheon(bool bBindToCivilizations)
{
	const TArray<FPathwayDef>& Pathways = XWPantheonContent::GetPathways();

	TArray<FCivilizationHandle> Civs;
	Entities.GetAllCivilizations(Civs);

	// ⭐⭐ **所有内容表里的神都从宇宙来**（M6.6-R，2026-09-05 用户定）。
	//
	// > 用户原话：「八位起始神是在宇宙中啊，他们会按顺序靠近地球，
	// >   然后被阻挡在屏障外，**只有犹格在"地球上"**」
	//
	// ⚠️⚠️ 于是「起始神」这个词退休了 —— 那八位不是起始的，
	//    是**最先到的八位**。
	//
	// ⚠️ `bBindToCivilizations` 是给**测试用的直开局**留的口子：
	//    ⭐ 真开局（`InitializeNewGame`）传 false，全员场外；
	//       ⏳ 旧入口 `InitializeFromGeneration` 传 true，把前 N 位拉到
	//          天上绑给已有的文明 —— ⚠️ 否则 159 条测试会因为
	//          "文明没有神"大批变红，而那些红与这次改动毫无关系。
	TArray<FGodHandle> All;
	for (const FPathwayDef& Pathway : Pathways)
	{
		// --- ⚠️⚠️ 途径表里如果出现 `Path.Yog`，**跳过** ---
		//
		//   ⭐ 犹格在下面单独造，而且故意 `Reason = 0`
		//      （他的理性**就是池子本身**）。
		//   ⚠️⚠️ 不挡的话，谁往途径表里加一行 `Path.Yog`，
		//      就会凭空多出**第二个犹格**，⭐ 而且这一个会
		//      `ReasonPool.Withdraw(InitialGodReason)` 从池子里划走一份理性 ——
		//      ⭐⭐ **守恒当场就破**，而画面上只是“神谱里多了一位神”。
		//
		//   ⭐⭐ 2026-09-20 起途径表里**真的有** `Path.Yog` 了（门之钥），
		//      ⚠️⚠️ 所以这个挡现在是**唯一**挡住第二个犹格的东西，
		//      ⭐ 并且它**每局都会真的走到** —— 不是一条预防性的死分支。
		if (Pathway.Id == TEXT("Path.Yog"))
		{
			continue;
		}

		FGod God;
		God.Name = Pathway.GodName;
		God.Pathway = Pathway.Id;
		God.State = EGodState::Outer;   // ⏳ 开局都还是旧日

		// ⭐⭐ 一律从场外起步 —— ⚠️ 下面绑定时才会有几位被拉上天。
		God.Presence = EGodPresence::Beyond;

		// ⚠️⚠️ 神的理性**必须从池子里取**（M6.2-3 起神进了守恒账本）。
		//    ⭐ 早先这里是直接写 `= InitialGodReason` —— 凭空造理性。
		//       在 M6.1 里没人发现，因为**账本还不认识神**；
		//       ⚠️ 账本一认它，开局就会当场差 800 点。
		God.Reason = ReasonPool.Withdraw(InitialGodReason);

		// ⚠️⚠️ **神性必须给** —— 清醒度是 `理性 / 神性`（M6.2-2）。
		//    ⭐ 早先这个字段从来没被赋过值，一直是 0；
		//       比值一上线，除以 0 → **每位神开局直接就是古神**，
		//       而且**不会报任何错**。
		//
		// ⭐⭐⭐ **2026-09-20 起逐神取值**（🔗 H-54）——
		//    ⚠️⚠️ 原先八位神共用一个 `InitialGodDivinity = 1000`，
		//    ⭐ 而天使之王的持有上限是 **2800** ——
		//       **神比准神还弱**，而且是静默的。
		//    ⭐⭐ 现在走内容表：弱 6000 / 中 6300 / 强 6600，
		//       ⚠️ 极差只有 1.10（用户定「外神应该是差不多的区间」）。
		God.Divinity = XWPantheonContent::GetGodDivinity(Pathway.Id);

		// ⭐⭐ 四维（🔗 H-54）—— ⚠️ 在这之前 `FGod` **根本没有这个字段**，
		//    于是 `OuterGods` 造的替身四维全 0：**零伤害的靶子**。
		//    ⭐ 八位外神**同预算、不同分配** —— 强弱在神性上，四维只管「擅长什么」。
		God.Attributes = XWPantheonContent::GetGodAttributes(
			Pathway.Id, GetOuterGodAttributeTier());

		All.Add(Gods.AddGod(MoveTemp(God)));
	}

	// ⭐⭐ 犹格 —— **玩家自己**，钉在星图原点，与所有神都相邻（L4-3）。
	//    ⚠️ 它是**唯一**开局就在场的神。
	{
		FGod Yog;
		Yog.Name = TEXT("犹格索托斯");
		Yog.Pathway = TEXT("Path.Yog");
		Yog.State = EGodState::Elder;   // ⭐ 玩家的神是能对话的
		Yog.Presence = EGodPresence::Star;

		// ⭐⭐⭐ **犹格是三柱神**（2026-09-20 用户定）——
		//    ⚠️ 神性 9000，⭐ 比外神中档 6300 高 **1.43 倍**：
		//       高一档，但**同一量级** —— 用户原话「比他们高但是也差不多」。
		Yog.Divinity = XWPantheonContent::GetGodDivinity(Yog.Pathway);
		Yog.Attributes = XWPantheonContent::GetGodAttributes(
			Yog.Pathway, GetPillarGodAttributeTier());

		// ⚠️⚠️ **犹格不另开一本理性账** —— 它的理性**就是池子本身**。
		//    ⭐ 给它一个 `Reason = 100` 是重复记账：
		//       那 100 点会同时出现在池子里和它身上，守恒当场就破。
		//
		// ⭐⭐⭐ **但这一栏不能留在 0 了**（2026-09-20）——
		//
		//   > 用户：「尤格的理性要**远超神性**要不他很容易就疯了」
		//
		//   ⚠️⚠️ 在发神性之前，犹格能当古神纯粹是靠 `GetLucidity()` 里
		//      「神性为 0 按完全清醒算」那条**兜底** —— ⭐ 一给他发 9000 神性，
		//      兜底就失效，`GetLucidityTier()` 当场掉到档 0（嘶吼）。
		//
		//   ⭐⭐ 改法不是特判清醒度，是让这一栏**真的等于池子** ——
		//      `SyncPlayerGodReason()` 每回合同步。
		//      ⚠️ 不会双重记账：`FReasonPool::Audit` 本来就跳过犹格。
		Yog.bIsPlayerGod = true;
		Gods.AddGod(MoveTemp(Yog));
	}

	// ⏳ 直开局：把前 N 位拉到天上并绑给文明（⚠️ 只服务于测试与调试）
	int32 OnField = 0;
	if (bBindToCivilizations)
	{
		for (int32 Index = 0; Index < Civs.Num() && Index < All.Num(); ++Index)
		{
			if (FGod* God = Gods.Find(All[Index]))
			{
				God->Presence = EGodPresence::Star;
			}
			Gods.BindPrimaryFaith(All[Index], Civs[Index], Entities);
			++OnField;
		}
	}

	// ⭐ 摆星图。⚠️ 用模拟流 —— 同种子必出同一张
	XWPantheon::Layout(Gods, SimulationStream, PantheonParams);

	// ⭐⭐ 把还在场外的神**推到星图之外**。
	//
	// ⚠️ 布局器把所有神都撒在半径 Radius 的球里 —— ⭐ 对场外那批来说
	//    那等于"一开局就快到了"。这里保留布局给的**方向**，只改**距离**。
	//
	// ⭐⭐ 距离每局随机 —— ⚠️ 全固定的话，每一局外神到达的顺序都一样，
	//    那正是 M6.1 判过死刑的「星图退化成背景图」。
	//
	// ⭐⭐ 但**开场几位刻意近一些**（2026-09-05 用户定）——
	//    ⚠️ 否则第一个文明诞生后要等很久才有第二个，前期只有一个文明。
	//    ⭐ 谁进近档是**随机抽**的，不是按内容表顺序：
	//       按顺序的话每局最先到的都是克苏鲁，星图又退化成背景图了。
	{
		TArray<FGodHandle> Offstage;
		for (FGodHandle Handle : All)
		{
			const FGod* God = Gods.Find(Handle);
			if (God && God->Presence == EGodPresence::Beyond)
			{
				Offstage.Add(Handle);
			}
		}

		// ⚠️ 用模拟流洗牌 —— ⭐ 同种子必出同一局
		for (int32 Index = Offstage.Num() - 1; Index > 0; --Index)
		{
			const int32 Swap = SimulationStream.RandRange(0, Index);
			Offstage.Swap(Index, Swap);
		}

		const int32 NearCount = FMath::Min(
			OuterGodParams.NearBandCount, Offstage.Num());

		for (int32 Index = 0; Index < Offstage.Num(); ++Index)
		{
			FGod* God = Gods.Find(Offstage[Index]);
			if (!God) { continue; }

			const bool bNear = (Index < NearCount);

			const float Target = bNear
				? SimulationStream.FRandRange(
					OuterGodParams.NearBandMinDistance,
					OuterGodParams.NearBandMaxDistance)
				: SimulationStream.FRandRange(
					OuterGodParams.OffstageMinStartDistance,
					OuterGodParams.OffstageMaxStartDistance);

			const float Current = God->GetPantheonDistance();
			if (Current > KINDA_SMALL_NUMBER)
			{
				God->PantheonPosition *= (Target / Current);
			}
			else
			{
				// ⚠️ 正好落在原点上 —— ⭐ 给个确定的方向，别留零向量：
				//    零向量的距离恒为 0，⚠️ 它会**开局立刻降临**。
				God->PantheonPosition = FVector(Target, 0.0f, 0.0f);
			}
		}
	}

	// ⭐⭐ 开局先同步一次 —— ⚠️ 不同步的话回合 0 的犹格清醒度是
	//    `0 / 9000 = 0`（档 0 嘶吼），⭐ 而他开局就该是最清醒的那位。
	SyncPlayerGodReason();

	UE_LOG(LogTemp, Log,
		TEXT("[XW] 神谱就位：共 %d 位，⭐ 场上 %d 位（+犹格），场外 %d 位。"),
		Gods.Num(), OnField, All.Num() - OnField);
}

/**
 * ⭐⭐⭐ 犹格的理性 = 理性池余额（2026-09-20，见头文件里的长注释）。
 */
void FXWWorld::SyncPlayerGodReason()
{
	TArray<FGodHandle> Handles;
	Gods.GetAllGods(Handles);

	for (FGodHandle Handle : Handles)
	{
		FGod* God = Gods.Find(Handle);
		if (!God || !God->bIsPlayerGod) { continue; }

		// ⭐ 这不是「发一笔理性给他」—— ⚠️ 一个字都没从池子里划走，
		//    ⭐⭐ 只是把**池子此刻还剩多少**照抄到他那一栏上。
		//    ⚠️ `Audit` 跳过犹格，所以照抄不会让账多出一份。
		God->Reason = ReasonPool.GetAvailable();
	}
}


// ---------------------------------------------------------------------------
// 移动
// ---------------------------------------------------------------------------

FPathResult FXWWorld::PlanPath(FPersonHandle PersonHandle, int32 GoalTile,
	bool bRespectMovementBudget, bool bAvoidBlocked) const
{
	FPathResult Empty;

	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap())
	{
		return Empty;
	}

	const FHexPathfinder Pathfinder(GetGrid(), GetMap());

	FPathRequest Request;
	Request.StartTile = Person->TileIndex;
	Request.GoalTile = GoalTile;
	// ⭐ 按**这个人**取参数 —— ⚠️ 天使会飞（M6.5）
	Request.CostParams = GetMovementParamsFor(PersonHandle);

	if (bRespectMovementBudget)
	{
		Request.MaxCost = Person->MovementLeft;
	}

	// ⭐ XY-6：绕开被挡的格子。⚠️ 判据就是 `CanStandAt` ——
	//    与游戏里其他地方同一套（同格上限、异信仰不同格），不另立一套规则。
	//    ⚠️ 必须放在下面「非战斗人员提前返回」**之前**，否则商人那条分支会漏绑。
	if (bAvoidBlocked)
	{
		Request.IsBlocked.BindLambda(
			[this, PersonHandle](int32 TileIndex)
			{
				return !CanStandAt(PersonHandle, TileIndex);
			});
	}

	// ⭐⭐ M7.4-R 配套：**非战斗人员不受控制区约束**。
	//
	//   ⚠️⚠️ 守军站到城市中心格上之后，每一座有守军的城都开始施加 ZoC ——
	//      ⭐ 于是**商人被困在外国城里出不来**（`XW.Trade.Route` 变红：
	//         第 7 回合到达，⚠️ 走了 40 回合没回到家，超时）。
	//   ⭐ 与「商人不被攻击」「商人不占格」是同一条原则：
	//      ⚠️ 他不是战斗单位，就不该受战斗单位的规则约束。
	//   🔗 L6 外交上线后三条豁免一并重做。
	if (XWCombat::IsNonCombatant(*this, PersonHandle))
	{
		Request.IsInEnemyZoC.BindLambda([](int32) { return false; });
		return Pathfinder.FindPath(Request);
	}

	// 控制区按**这个人的文明**来判定 —— 自己人不构成阻挡
	const FCivilizationHandle Viewer = Person->Civilization;
	Request.IsInEnemyZoC.BindLambda(
		[this, Viewer](int32 TileIndex)
		{
			return Occupancy.IsInForeignZoneOfControl(
				TileIndex, Viewer, Entities, GetGrid());
		});

	return Pathfinder.FindPath(Request);
}

void FXWWorld::CarryFallenAlong(int32 FromTile, int32 ToTile,
	FCivilizationHandle Civ)
{
	if (FromTile == ToTile || !GetGrid().IsValidIndex(ToTile)) { return; }

	// ⚠️ 名单要先拷一份 —— ⭐ 下面会改占位索引，边遍历边改会出事
	TArray<FPersonHandle> AtTile(GetOccupancy().GetPeopleAt(FromTile));

	// ⚠️ 按句柄排序 —— ⭐ 确定性（`GetPeopleAt` 的顺序是移动史的产物）
	AtTile.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });

	for (FPersonHandle Handle : AtTile)
	{
		FPerson* Fallen = Entities.FindPerson(Handle);

		// ⭐ 只带**自己文明**的、**躺着**的人
		if (!Fallen || !Fallen->IsOnMap()) { continue; }
		if (!Fallen->IsIncapacitated()) { continue; }
		if (Fallen->Civilization != Civ) { continue; }

		// ⚠️ 不判 `CanStandAt` —— ⭐ 重伤者**不占格**（用户 2026-09-06 定），
		//    所以带多少个都不会撑破 1UPT。
		Fallen->TileIndex = ToTile;
		Occupancy.OnPersonMoved(Handle, FromTile, ToTile);
	}
}

bool FXWWorld::MovePersonTo(FPersonHandle PersonHandle, int32 GoalTile)
{
	// --- ⭐⭐ 跟随移动：**把同格的伤员一起带走**（2026-09-19 阶段 5）---
	//
	//   > 用户原话：「赢了的，重伤的人**跟随队伍移动**（回城恢复伤兵和脱离重伤）；
	//   >   输了的也就是全重伤，那就是等待被处置（伤兵不会恢复，
	//   >   **可以带回城救助**脱离重伤）；平局，那就是重伤的人跟随队伍移动」
	//
	//   ⭐⭐ 这条解掉了一个死锁：⚠️ 重伤者自己不能移动，
	//      而恢复又只在城里 —— ⚠️⚠️ 不带的话**躺在野外的人永远回不了城**。
	//
	//   ⭐ 全队重伤时没人带得动，他们就躺在原地等处置 ——
	//      ⚠️ 但别的队伍走过来仍然会把他们捎上（「可以带回城救助」）。
	//
	//   ⚠️⚠️ 包在最外层而不是塞进各条 `return true` 的路径里 ——
	//      ⭐ 里面有两处独立的成功出口，⚠️ 漏掉一处**不会报错**。
	const FPerson* Before = Entities.FindPerson(PersonHandle);
	if (!Before) { return false; }

	const int32 StartTile = Before->TileIndex;
	const FCivilizationHandle Civ = Before->Civilization;

	if (!MovePersonToInternal(PersonHandle, GoalTile)) { return false; }

	if (const FPerson* After = Entities.FindPerson(PersonHandle))
	{
		CarryFallenAlong(StartTile, After->TileIndex, Civ);
	}

	return true;
}

bool FXWWorld::MovePersonToInternal(FPersonHandle PersonHandle, int32 GoalTile)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap() || !GetGrid().IsValidIndex(GoalTile))
	{
		return false;
	}

	// --- ⭐⭐ **重伤的人不能移动**（M7.3，2026-09-06 用户定）---
	//
	//   ⚠️ 他还在那一格上、还能被打（处决）—— ⭐ 只是走不动了（⚠️ 但不占格）。
	//      ⚠️⚠️ 挡在这一层而不是各个调用方：⭐ AI 建城、聚人、改良、
	//         贸易全都走 `MovePersonTo`，⚠️ 一处一处去加判断迟早漏一个，
	//         而漏掉的那一处**不会报错**，只会让躺着的人自己爬走。
	if (Person->IsIncapacitated()) { return false; }

	if (Person->TileIndex == GoalTile)
	{
		return false;
	}

	// --- ⭐⭐ **1UPT / 3 人同格**（L5-2，M7.2）---
	//
	//   ⚠️⚠️ 在此之前**一格上想站几个站几个** —— 1UPT 从来没被约束过。
	//   ⭐ 同文明最多 3 个（一支队伍），⚠️ 异文明一个都不行。
	//
	//   ⚠️ 挡在寻路**之前**：⭐ 目标格站不下的话，算出一条路来也没用。
	//      ⏳ 真正该做的是让寻路本身避开站不下的格子 —— 🔗 那要动 M1 的
	//         寻路层，留到 M7.3 演算器需要"绕过友军"时一起做。
	if (!CanStandAt(PersonHandle, GoalTile)) { return false; }

	const FPathResult Path = PlanPath(PersonHandle, GoalTile, /*bRespectMovementBudget*/ true);
	if (!Path.bSuccess || Path.GetStepCount() == 0)
	{
		// ⭐⭐ 文明系的通行规则：**只要还有移动力，至少能走一格**。
		//
		// ⚠️⚠️ 2026-09-01 补 —— 这是 M5.2 派人去改良时暴露出来的 M1 层 bug：
		//
		//    移动力上限是 2.0，而丘陵(2.0) + 森林(1.0) = 3.0。
		//    没有这条规则时，**任何单步消耗大于移动力上限的地形都是
		//    永久不可通行的** —— 寻路说"走得到"（不看预算），
		//    实际移动却每回合都失败，人就永远停在原地。
		//
		//    ⭐ 症状是"AI 派了人出去却什么都没建成"，
		//       看起来像 AI 有问题，其实是移动层缺了一条规则。
		//       ⚠️ 这个洞同样会咬到 M7 的单位。
		if (Person->MovementLeft > 0.0f)
		{
			TArray<int32> Neighbors;
			GetGrid().GetNeighbors(Person->TileIndex, Neighbors);

			if (Neighbors.Contains(GoalTile)
				&& XWMovement::IsPassable(GetMap().GetTile(GoalTile),
					GetMovementParamsFor(PersonHandle)))
			{
				const int32 FromTile = Person->TileIndex;

				Person->TileIndex = GoalTile;
				Person->MovementLeft = 0.0f;   // ⚠️ 走这一步把移动力全用光
				Occupancy.OnPersonMoved(PersonHandle, FromTile, GoalTile);
				RefreshKnowledge(Person->Civilization);
				return true;
			}
		}

		return false;
	}

	const int32 FromTile = Person->TileIndex;

	// 跨系统操作收在一处：位置、占位索引、移动力，一个都不能漏。
	// 漏掉占位索引的症状是"控制区失效"，漏掉视野刷新是"看到了不该看到的" ——
	// 两者都极难追查。
	Person->TileIndex = GoalTile;
	Person->MovementLeft = FMath::Max(0.0f, Person->MovementLeft - Path.TotalCost);
	Occupancy.OnPersonMoved(PersonHandle, FromTile, GoalTile);

	// 移动后视野会变，立刻刷新这个文明的认知。
	// ⚠️ 只刷新它自己 —— 别的文明看不看得见他，取决于**它们**下次刷新时的视野，
	//    在这里顺手刷别人等于给了它们免费的即时情报。
	RefreshKnowledge(Person->Civilization);

	return true;
}

FMovementCostParams FXWWorld::GetMovementParamsFor(FPersonHandle PersonHandle) const
{
	FMovementCostParams Out = MovementParams;

	// ⭐⭐ **天使长出翅膀就能飞**（M6.5，用户定：丙）——
	//    无视地形消耗 + 能跨水域。
	//    ⚠️ 这是 M6 唯一伸进 M1 移动层的地方。
	if (const FPerson* Person = Entities.FindPerson(PersonHandle))
	{
		Out.bFlying = (Person->Rank >= ESequenceRank::Angel);

		// --- ⭐⭐ 道路按**时代**分档（2026-09-11，文明6 真数据）---
		//
		// ```
		// 古代   每格 1     ⚠️ 渡河 3 —— 没有桥
		// 古典   每格 1     ⭐ **加桥**，渡河降到 1
		// 工业   每格 0.75
		// 现代   每格 0.5
		// ```
		//
		// ⚠️⚠️ 在此之前 `RoadCost` 恒为 0.5 —— ⭐ 也就是**开局就是现代路面**，
		//    而「道路会升级」这件事在本作里根本不存在。
		//
		// ⭐ 真正值钱的是**桥**：单格从 1 降到 0.5 在移动力只有 2 的尺度上
		//    几乎看不出来，⚠️ 而渡河从 3 降到 1 是实打实的地形解锁。
		if (const FCivilization* Civ = Entities.FindCivilization(Person->Civilization))
		{
			const int32 Era = Civ->Progress.Era;

			Out.RoadCost =
				(Era >= 5) ? 0.50f :      // 现代
				(Era >= 4) ? 0.75f :      // 工业
				1.00f;                    // 古代 / 古典

			// ⭐ 桥从**古典**开始有
			Out.RoadRiverCrossingCost = (Era >= 1) ? 1.0f : 3.0f;
		}
	}

	return Out;
}

FGodHandle FXWWorld::FindGodOf(FCivilizationHandle Civilization) const
{
	FGodHandle Result;
	if (!Civilization.IsSet()) { return Result; }

	// ⚠️ 按槽位顺序找第一个 —— 确定性。神:文明 = 1:1，不会有第二个
	Gods.ForEachGod(
		[&Result, Civilization](FGodHandle Handle, const FGod& God)
		{
			if (!Result.IsSet() && God.PrimaryBeliever == Civilization)
			{
				Result = Handle;
			}
		});
	return Result;
}

/** ⭐ 这个文明信的神的途径定义 —— 特色区域的数据都挂在那儿 */
static const FPathwayDef* FindPathwayDefOf(const FXWWorld& World,
	FCivilizationHandle Civilization)
{
	const FGod* God = World.GetGods().Find(World.FindGodOf(Civilization));
	return God ? XWPantheonContent::FindPathway(God->Pathway) : nullptr;
}

EDistrictType FXWWorld::GetUniqueDistrictTypeOf(FCivilizationHandle Civilization) const
{
	const FPathwayDef* Def = FindPathwayDefOf(*this, Civilization);

	// ⚠️ 没神 / 没配特色区域 —— 都是合法状态
	return (Def && !Def->UniqueDistrictName.IsEmpty())
		? Def->ReplacesDistrict : EDistrictType::Num;
}

FString FXWWorld::GetDistrictNameFor(FCivilizationHandle Civilization,
	EDistrictType Type) const
{
	const FPathwayDef* Def = FindPathwayDefOf(*this, Civilization);
	if (Def && !Def->UniqueDistrictName.IsEmpty() && Def->ReplacesDistrict == Type)
	{
		return Def->UniqueDistrictName;
	}
	return GetDistrictTypeName(Type);
}

float FXWWorld::GetDistrictCostFor(FCivilizationHandle Civilization,
	EDistrictType Type, EBuildTrack Track) const
{
	// ⚠️⚠️ 占位基准成本 —— 与 `XWProduction::MakeDistrictItem` 保持一致。
	//    ⏳ 文明6 的区域成本随时代与已建区域数增长，那一层还没做。
	float Cost = 60.0f;

	// ⭐ 神迹轨更贵（M3.5）
	if (Track == EBuildTrack::Miracle) { Cost *= 1.5f; }

	// ⭐⭐ **特色区域成本减半** —— 真文明6 规则（拉夫拉 27 vs 圣地 54）
	if (GetUniqueDistrictTypeOf(Civilization) == Type) { Cost *= 0.5f; }

	return Cost;
}

int32 FXWWorld::StampUniqueDistricts()
{
	int32 Stamped = 0;

	TArray<FDistrictHandle> Handles;
	Districts.GetAllDistricts(Handles);

	for (FDistrictHandle Handle : Handles)   // ⚠️ 按槽位顺序 —— 确定性
	{
		FDistrict* District = Districts.Find(Handle);
		if (!District || District->IsUniqueDistrict()) { continue; }

		const FCity* City = Cities.Find(District->City);
		if (!City) { continue; }

		if (GetUniqueDistrictTypeOf(City->Civilization) != District->Type) { continue; }

		const FGod* God = Gods.Find(FindGodOf(City->Civilization));
		if (!God) { continue; }

		// ⭐ 盖上途径 —— 从此 `IsUniqueDistrict()` 为真，
		//    ⭐ 而「只有特色区域的专家岗才影响途径培养」那条规则（M3.1 定的）
		//       第一次真的能生效。
		District->Pathway = God->Pathway;
		++Stamped;
	}

	return Stamped;
}

int32 FXWWorld::TickSpecialistStaffing(FCityHandle CityHandle)
{
	// ⏳⏳ **占位的 AI 派人上岗**（M6.3-2a）。
	//
	//   ⚠️⚠️ 在这之前，`AssignSpecialist` **只被测试调过** ——
	//      游戏里没有任何东西会往岗位上派人。⭐ 于是整个专家岗系统
	//      从 M3.3 起就**一次都没运转过**，而且不报错。
	//
	//   ⏳ 真正的取舍（上岗 vs 种地，哪个产出高）等 M8 的效用评估。
	//   ⚠️ 这里只保证**它真的会转**，规则刻意保守。

	const FCity* City = Cities.Find(CityHandle);
	if (!City) { return 0; }

	// ⚠️ 留够种地的人 —— ⭐ 一股脑全派上岗会让城市产出塌掉，
	//    而那种塌法看起来像"专家系统有问题"，其实是派人策略太贪。
	const int32 Spare = City->GetPopulation() - MinimumTileWorkers;
	if (Spare <= 0) { return 0; }

	// ⚠️ 一回合最多派一个 —— ⭐ 慢一点，但每一步都看得清楚
	TArray<FDistrictHandle> Handles;
	Districts.GetDistrictsOf(CityHandle, Handles);

	// --- ⭐⭐ **特色区域优先**（M6.8，2026-09-06 补）---
	//
	//   ⚠️⚠️ 这一条不接上，整条晋升链就到不了头：
	//      ⭐ 「沐浴神恩**必须在特色区域**」（用户 2026-09-04 定），
	//         而沐浴又是突破的前置。
	//      ⚠️ AI 以前只会"找个空岗就塞人"，⭐ 于是 600 回合下来
	//         专家 30 个、非凡者 **0** 个 —— 没有一个站对了地方。
	//
	//   ⭐ 特色区域是**那位神赠予的**（M6.3-2b）：它替换某个标准区域，
	//      所以这里问的是「这座城的这个区域，是不是我信的那位神的那一个」。
	{
		const EDistrictType UniqueType = GetUniqueDistrictTypeOf(City->Civilization);

		Algo::StableSortBy(Handles,
			[this, UniqueType](FDistrictHandle Handle)
			{
				const FDistrict* District = Districts.Find(Handle);
				// ⚠️ 排序键越小越靠前 —— ⭐ 特色区域排 0
				return (District && District->Type == UniqueType) ? 0 : 1;
			});
	}

	for (FDistrictHandle Handle : Handles)   // ⚠️ 稳定排序后仍是确定的
	{
		const FDistrict* District = Districts.Find(Handle);
		if (!District || !XWSpecialist::AcceptsSpecialists(District->Type)) { continue; }
		if (Districts.GetFreeSpecialistSlots(Handle) <= 0) { continue; }

		// 找一个**还在城里、还没当专家**的市民
		for (FPersonHandle Citizen : City->Citizens)
		{
			const FPerson* Person = Entities.FindPerson(Citizen);
			if (!Person || Person->State != EPersonState::InCity) { continue; }

			// ⭐⭐ **重伤的人不能上岗**（M7.3，2026-09-06 用户定）——
			//    ⚠️ 他倒在城里，⭐ 但**还可以被喂神性**（用户明确定的，
			//       与"不能上岗"相反）—— 那一条在 `XWAscension` 那边，
			//       ⚠️ 别顺手把两者写成同一个判断。
			if (Person->IsIncapacitated()) { continue; }
			if (Districts.GetSpecialistDistrict(Citizen).IsSet()) { continue; }

			if (Districts.AssignSpecialist(Handle, Citizen, Entities))
			{
				return 1;
			}
		}
	}

	return 0;
}

FName FXWWorld::GetPathwayOf(FPersonHandle PersonHandle) const
{
	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person) { return NAME_None; }

	// ⏳ 玩家单独指派过就用指派的（M9 玩家进场才写得进来）
	if (!Person->AssignedPathway.IsNone())
	{
		return Person->AssignedPathway;
	}

	// --- ⭐⭐⭐ **他自己信的那位神**（M8.6-2；⚠️⚠️ XY-2 于 2026-09-21 提到这里）---
	//
	//   ⚠️⚠️ **这一条原先排在"文明的神"后面**，而那个顺序是
	//      单信仰时代的产物：那时文明只有一位神，个人信仰只在
	//      「还没建城 / 城被打光」时才问得着。
	//
	//   ⭐⭐ 多信仰之后那个顺序**会把整件事架空**：
	//      文明解锁了三条途径，`GetPathwayOf` 却仍然一律回答主神那条 ——
	//      ⚠️ 同文明的人照旧全员同途径，**组队还是三人同主技能同领域**，
	//      ⭐ 而且编译、测试都不会有任何反应。
	//
	//   > 用户 2026-09-21 定：「**人仍单途径，跟他自己信的那位神走**」
	//
	//   ⭐ 于是「一个人修哪条路」与「他的文明能建哪些特色区域」
	//      变成了两件事 —— ⭐⭐ **BD 的空间就是这么长出来的**。
	//
	// ⚠️ 这里**不校验**他信的神在不在文明的 `Gods` 里。
	//    ⭐ 因为合法情况就包括"他信的神文明并不信"：
	//       被呓语影响过、后来迁进别家城市的人（XY-9）正是这种。
	//    ⏳ 真要管，那是"异端"的设计，不在本线。
	if (const FGod* Believed = Gods.Find(Person->BelievedGod))
	{
		return Believed->Pathway;
	}

	// --- ⭐ 兜底：跟着他的文明**主神**走 ---
	//
	//   ⚠️ 只剩"他自己什么都不信"时才走到这里 —— ⭐ 城市增长生出来的人
	//      就是这种（他没被任何呓语影响过，是文明自己长出来的）。
	//   ⭐⭐ 没有这一档的话那批人**问不出途径**，
	//      ⚠️ 既不能修炼也不能上阵，是一批什么都做不了的活死人 ——
	//      而那正是 M8.6-2 当年加个人信仰要解决的病，别在反转时又造一遍。
	if (const FGod* God = Gods.Find(FindGodOf(Person->Civilization)))
	{
		return God->Pathway;
	}

	// ⚠️ 谁也不信 —— 这是合法状态（外神还没靠近过他），不是错误
	return NAME_None;
}

EDivinityAbsorbResult FXWWorld::AbsorbDivinityFor(FPersonHandle PersonHandle,
	float Amount, float& OutOverflow)
{
	OutOverflow = 0.0f;

	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person)
	{
		OutOverflow = Amount;
		return EDivinityAbsorbResult::Ignored;
	}

	const EDivinityAbsorbResult Outcome =
		XWDivinity::AbsorbDivinity(*Person, Amount, RogueParams, OutOverflow);

	// --- ⭐⭐ **接不住的那一份要泄出去**（M6.8，用户指出）---
	//
	//   ⚠️⚠️ `AbsorbDivinity` 接不住时把量原样弹回，
	//      ⭐ 而 `BoundReason` **一点没加** —— 那份神性压根没进过身体。
	//   ⚠️ 于是「失控外泄」也接不到它：外泄泄的是**体内已有的**神性。
	//      ⭐⭐ 结果是"人疯了，而让他疯的那份神性自己蒸发了"。
	//
	//   ⭐ 现在它变成一次真正的外泄：在他脚下爆开、按半径传播、能连锁。
	//      ⚠️ 攒进队列而不是立刻结算 —— 与「先收齐再统一结算」同一个理由。
	if (OutOverflow > 0.0f)
	{
		const int32 SourceTile =
			XWDivinityLeak::GetPersonEffectiveTile(PersonHandle, Entities, Cities);

		if (GetGrid().IsValidIndex(SourceTile))
		{
			FDivinityLeak& Leak = QueuedLeaks.AddDefaulted_GetRef();
			Leak.SourceTile = SourceTile;
			Leak.Amount = OutOverflow;
			Leak.Source = PersonHandle;
		}
		else
		{
			// ⚠️ 这个人不在地图上也不在城里（不该发生）——
			//    ⭐ 那就只能散逸，**不能凭空丢掉**。
			XWDivinityLedger::Dissipate(*this, OutOverflow);
		}
	}

	return Outcome;
}

float FXWWorld::GrantDivinityFromGod(FGodHandle GodHandle, FPersonHandle PersonHandle,
	float Amount)
{
	if (Amount <= 0.0f) { return 0.0f; }

	FGod* God = Gods.Find(GodHandle);
	if (!God) { return 0.0f; }

	// ⚠️ 神只能分出它**真有**的那么多
	const float Granted = FMath::Min(Amount, God->Divinity);
	if (Granted <= 0.0f) { return 0.0f; }

	float Overflow = 0.0f;
	AbsorbDivinityFor(PersonHandle, Granted, Overflow);

	// ⭐⭐ **神性真的离开了神** —— 这是「散出去才换来清醒」的落点。
	//
	//   ⚠️ 连接不住而散逸的那部分也要扣：它确实离开了神，
	//      ⭐ 只是没进到人身上。神不会因为信徒太弱就把神性收回去。
	God->Divinity = FMath::Max(0.0f, God->Divinity - Granted);

	// ⭐ 接不住的那一份**已经在 `AbsorbDivinityFor` 里变成一次外泄了**
	//    （M6.8，用户指出）—— ⚠️ 这里不用再记，⭐ 记了就是记两次。

	return Granted - Overflow;
}

float FXWWorld::ReturnDivinityToGod(FPersonHandle PersonHandle, FGodHandle GodHandle,
	float Amount)
{
	if (Amount <= 0.0f) { return 0.0f; }

	FPerson* Person = Entities.FindPerson(PersonHandle);
	FGod* God = Gods.Find(GodHandle);
	if (!Person || !God) { return 0.0f; }

	// 人身上有多少神性就只能还多少（体内神性 ≡ BoundReason）
	const float Returned = FMath::Min(Amount, Person->BoundReason);
	if (Returned <= 0.0f) { return 0.0f; }

	Person->BoundReason -= Returned;
	God->Divinity += Returned;

	// ⚠️⚠️ **这里绝不能 `ReasonPool.Deposit(Returned)`** —— ⭐ `BoundReason`
	//    **就是神性**，存进理性池等于凭空造理性。
	//    ⭐ 神性已经还给了神（上面那行），⚠️ 理性池一个字都不该动。

	return Returned;
}


/**
 * ⭐⭐ 这个人是不是**这一格上那座城的守军**（M7.4-R）。
 *
 * ⚠️ 只认「中心格 = 这一格」的那座城 —— ⭐ 守军站的就是自家中心格。
 */
static bool IsGarrisonOfCityAt(const FCityRegistry& Cities,
	FPersonHandle PersonHandle, int32 TileIndex)
{
	bool bFound = false;
	Cities.ForEachCity([&](FCityHandle, const FCity& City)
	{
		if (!bFound && City.CenterTile == TileIndex
			&& City.Garrison.Contains(PersonHandle))
		{
			bFound = true;
		}
	});
	return bFound;
}

bool FXWWorld::CanStandAt(FPersonHandle PersonHandle, int32 TileIndex) const
{
	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !GetGrid().IsValidIndex(TileIndex)) { return false; }

	// ⭐ 已经站在那儿了 —— ⚠️ 别把"原地不动"判成越界
	if (Person->IsOnMap() && Person->TileIndex == TileIndex) { return true; }

	// ⭐⭐ **守军编队与 1UPT 无关**（M7.4-R，2026-09-08 用户定）——
	//    ⚠️ 「每个编队三个人，但编队没有上限，可以把所有人都上上去」。
	// ⭐⭐ M7.4-R 配套：**非战斗人员不参与 1UPT** ——
	//    ⚠️⚠️ 守军站到中心格上之后，异文明的商人就再也走不进对方的城了
	//       （`XW.Trade.Route` / `XW.Trade.Penetration` 当场变红）——
	//    ⭐ 而「商人要走进对方城里」是贸易 / 情报 / 渗透三条线的前提。
	//    ⭐⭐ 与 M7.4 那条「商人不被攻击」的豁免是同一个思路：
	//       ⚠️ 他不是战斗单位，就不该参与战斗单位的占格规则。
	//    🔗 L6 外交上线后与那条豁免一并重做。
	if (XWCombat::IsNonCombatant(*this, PersonHandle)) { return true; }

	const bool bMoverIsGarrison =
		IsGarrisonOfCityAt(Cities, PersonHandle, TileIndex);

	const TConstArrayView<FPersonHandle> Standing = Occupancy.GetPeopleAt(TileIndex);

	int32 SameSide = 0;
	for (FPersonHandle Other : Standing)
	{
		if (Other == PersonHandle) { continue; }

		const FPerson* OtherPerson = Entities.FindPerson(Other);
		if (!OtherPerson) { continue; }

		// --- ⭐⭐ **躺着的人不占格**（M7.3，2026-09-06 用户定）---
		//
		//   ⚠️⚠️ 这一条**放宽**了 M7.2 刚加上的 1UPT：
		//      ⭐ 一格上可以是「3 个站着的人 + N 个躺着的人」，
		//      ⚠️ **异文明也能同格** —— 只要对方全躺着。
		//
		//   ⭐⭐ 而那正是要的：「不占格」和「打赢占格」是**配套**的 ——
		//      正因为倒下的人不再占名额，赢家才走得进来，
		//      ⭐ 于是**「走到倒下的人身上」就是补刀的动作**。
		if (!OtherPerson->IsStanding()) { continue; }

		// ⚠️⚠️ **异文明一个都不行** —— ⭐ 这才是 1UPT 的本意。
		//
		//   ⭐⭐ M7.4-R：**守军也照此挡住敌人** —— ⚠️ 这正是
		//      「守军倒光之前进不去、倒光了就进得去」的全部实现：
		//      ⭐ 守军全部重伤 → 他们不再"站着" → 这一条自动放行。
		// ⭐⭐⭐ M8.6-2：**信同一位神的个人信徒也算同一边**。
		//
		//   ⚠️⚠️ 这一条以前是缺的：`Person->Civilization.IsSet()` 对
		//      **无归属的人**恒为 false —— ⭐ 于是两个个人信徒
		//      **永远站不到同一格**。
		//   ⭐⭐ 而「个人信仰旧日 → **然后聚集** → 建城有文明」
		//      （2026-09-09 用户定）的第二步**就是要他们站到同一格**。
		//   ⚠️ 少了这一条，真开局里第一个文明**永远诞生不了**，而且不报错。
		//
		//   ⏳ 判据：⭐ 有文明就比文明；⚠️ 都没有文明就比**信的神** ——
		//      信同一位神的人不会互相为敌。
		const bool bSameCiv = Person->Civilization.IsSet()
			&& OtherPerson->Civilization == Person->Civilization;

		//   ⚠️⚠️ `BelievedGod` 必须**真的有** —— ⭐ 两个「什么都不信」的
		//      流浪者是**陌生人**，不是同道。
		//      ⚠️ 只比 `==` 的话，两个空句柄会相等，⭐ 陌生人就结成队了。
		const bool bSameFaith = !Person->Civilization.IsSet()
			&& !OtherPerson->Civilization.IsSet()
			&& Person->BelievedGod.IsSet()
			&& Person->BelievedGod == OtherPerson->BelievedGod;

		const bool bSameSide = bSameCiv || bSameFaith;

		// ⭐ 挡路的若是非战斗人员，⚠️ 他也不挡人
		if (XWCombat::IsNonCombatant(*this, Other)) { continue; }

		if (!bSameSide) { return false; }

		// ⭐⭐ 同文明的**守军不占名额** —— ⚠️ 否则第 4 个守军就上不去了，
		//    而且一支路过的援军会被守军挤在城外。
		if (IsGarrisonOfCityAt(Cities, Other, TileIndex)) { continue; }

		++SameSide;
	}

	// ⭐ 守军自己不受 3 人上限约束；⚠️ 普通编队仍然最多 3 个
	return bMoverIsGarrison || SameSide < CombatParams.TileStackLimit;
}

bool FXWWorld::TakePersonOffMap(FPersonHandle PersonHandle)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !Person->IsOnMap()) { return false; }

	const int32 FromTile = Person->TileIndex;
	Person->TileIndex = INDEX_NONE;
	Occupancy.OnPersonRemoved(PersonHandle, FromTile);
	return true;
}

bool FXWWorld::PlacePersonAt(FPersonHandle PersonHandle, int32 TileIndex)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !GetGrid().IsValidIndex(TileIndex))
	{
		return false;
	}

	// --- ⭐⭐ **1UPT / 3 人同格**（L5-2，M7.2）---
	//
	//   ⚠️⚠️ 在此之前**一格上想站几个站几个** —— 1UPT 从来没被约束过。
	//   ⭐ 同文明最多 3 个（一支队伍），⚠️ 异文明一个都不行。
	if (!CanStandAt(PersonHandle, TileIndex)) { return false; }

	const int32 FromTile = Person->IsOnMap() ? Person->TileIndex : INDEX_NONE;

	Person->State = EPersonState::OnMap;
	Person->TileIndex = TileIndex;
	Occupancy.OnPersonMoved(PersonHandle, FromTile, TileIndex);

	RefreshKnowledge(Person->Civilization);
	return true;
}

// ---------------------------------------------------------------------------
// 视野
// ---------------------------------------------------------------------------

void FXWWorld::GetVisibleTiles(FCivilizationHandle Civ, TSet<int32>& OutTiles) const
{
	FKnowledgeSystem::ComputeVisibleTiles(
		Civ, Entities, GetMap(), GetGrid(), VisionParams, OutTiles);
}

void FXWWorld::RefreshKnowledge(FCivilizationHandle Civ)
{
	Knowledge.RefreshCivilization(Civ, Entities, GetMap(), Occupancy, GetGrid(),
		VisionParams, TurnManager.GetCurrentTurn());
}

void FXWWorld::RefreshAllKnowledge()
{
	Knowledge.RefreshAll(Entities, GetMap(), Occupancy, GetGrid(),
		VisionParams, TurnManager.GetCurrentTurn());
}

// ---------------------------------------------------------------------------
// 回合
// ---------------------------------------------------------------------------

void FXWWorld::StartGame()
{
	BindTurnHooks();
	TurnManager.StartGame();
}

void FXWWorld::AdvanceTurn()
{
	if (!TurnManager.IsGameStarted())
	{
		StartGame();
		return;
	}

	// M1 还没有玩家操作要提交，直接放行
	TurnManager.SubmitPlayerActions();

	const int32 StartTurn = TurnManager.GetCurrentTurn();
	int32 Guard = 0;
	while (TurnManager.GetCurrentTurn() == StartTurn && Guard < 64)
	{
		if (!TurnManager.AdvancePhase())
		{
			TurnManager.SubmitPlayerActions();
			if (!TurnManager.AdvancePhase())
			{
				break;
			}
		}
		++Guard;
	}
}

// ---------------------------------------------------------------------------
// 城市与产出
// ---------------------------------------------------------------------------

float FXWWorld::GetCityImprovementHousing(FCityHandle City) const
{
	const FCity* CityData = Cities.Find(City);
	if (!CityData)
	{
		return 0.0f;
	}

	float Total = 0.0f;
	for (int32 TileIndex : CityData->OwnedTiles)
	{
		const FTile& Tile = GetMap().GetTile(TileIndex);
		if (!Tile.Improvement.IsValid())
		{
			continue;
		}
		if (const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement))
		{
			Total += Def->Housing;
		}
	}
	return Total;
}

FYields FXWWorld::ComputeCityYields(FCityHandle City) const
{
	// ⚠️ 非 const：相邻加成走缓存，读一次可能要重算并写回。
	//    这是"逻辑上只读、物理上会改缓存"的典型场景。
	FDistrictRegistry& MutableDistricts = const_cast<FDistrictRegistry&>(Districts);

	FYields Total = XWCityYields::ComputeCityYields(
		City, Cities, GetMap(), FYieldTable::GetPlaceholder(), GrowthParams);

	// --- 区域：基础产出 + 相邻加成 ---
	{
		TArray<FDistrictHandle> Handles;
		Districts.GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			if (const FDistrict* District = Districts.Find(Handle))
			{
				Total += XWDistrict::GetBaseYields(District->Type, District->Track);
				Total += MutableDistricts.GetAdjacency(Handle, GetMap(), GetGrid());
			}
		}
	}

	// --- 建筑 ---
	Total += Districts.GetCityBuildingYields(City);

	// --- ⭐⭐ 别的城投射过来的产出（BD-1-3）---
	//
	//   ⚠️ 与上一行**是两件事**：那一行只算本城的楼，这一行扫全图找
	//      覆盖得到这里的楼（文明6 的工厂 6 格、水族馆 9 格那一类）。
	//   ⏳ BD-1 阶段全表 `EffectRange = 0`，这一行恒加 0。
	Total += Districts.GetRangedYieldsFor(City, Cities, GetGrid());

	// --- ⭐⭐ 专家（M6.3-2a 补债）---
	//
	//   ⚠️⚠️ 在这一行之前，专家岗**从来没有产出过** ——
	//      `SpecialistSlots` / `Specialists` / `AssignSpecialist` 从 M3.3 就都在，
	//      ⭐ 但产出结算里一次都没提到它，上岗是**纯亏**。
	//      ⚠️ 而这种错**不报错**：只是"派人上岗好像没什么用"。
	Total += Districts.GetCitySpecialistYields(City, SpecialistParams);

	// --- ⭐⭐ 政策卡与政体（M4.5 接上，2026-09-11）---
	//
	//   ⚠️⚠️ 在这一行之前，**整个政策层对产出零影响** ——
	//      卡的 `Effect` 与政体的 `Legacy` 都是占位**字符串**，全库没人读过。
	//      ⭐ 十张卡、五个政体、插槽重建、AI 自动填位，全是一套**空转的账**。
	//
	//   ⭐ 现在走 `XWPolicy::SumEffect` 这一个出口 ——
	//      ⚠️ 于是「某张卡到底生不生效」只有一个答案。
	if (const FCity* CityData = Cities.Find(City))
	{
		if (const FCivilization* Civ = Entities.FindCivilization(CityData->Civilization))
		{
			const FCivilizationPolicies& P = Civ->Policies;

			// 城市规划：所有城市 +1 生产力
			Total.Values[(int32)EYieldType::Production] +=
				XWPolicy::SumEffect(P, EPolicyEffectType::ProductionAllCities);

			// ⭐ 首都专属的两条 —— 天赋王权（指定轴）与独裁政体（所有轴）
			if (CityData->bIsCapital)
			{
				for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
				{
					Total.Values[Axis] += XWPolicy::SumEffect(P,
						EPolicyEffectType::CapitalYield, (EYieldType)Axis);
				}

				const float All =
					XWPolicy::SumEffect(P, EPolicyEffectType::CapitalAllYields);
				for (float& Value : Total.Values) { Value += All; }
			}
		}
	}

	// --- ⭐⭐ 安宁度的产出修正（H-98 步骤 2b）---
	//
	//   ⚠️⚠️ **必须放在最后** —— ⭐ 它是个**百分比**，乘的是上面所有来源的总和。
	//      放中间就只乘到一部分，而那种错在读数上看不出来。
	//
	//   ⚠️ 两种修正的**形态不同**，不能合成一个数：
	//      ⭐ 太平 / 安宁加的是**所有产出**（含食物）；
	//      ⭐⭐ 不安以下扣的是**非食物产出** —— 食物那一侧由**增长**修正管。
	//
	//   ⚠️⚠️ `bEffectsEnabled` **默认是关的**（用户 2026-09-21 定）——
	//      ⭐ 关着时安宁度照算、读数照打，但**一个数都不动**。见 `Serenity.h`。
	if (SerenityParams.bEffectsEnabled)
	{
		const FCitySerenity Serenity = XWSerenity::ComputeCitySerenity(City, *this);
		const FSerenityEffect Effect = GetSerenityEffect(Serenity.GetLevel());

		for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
		{
			float Multiplier = Effect.AllYieldMultiplier;
			if ((EYieldType)Axis != EYieldType::Food)
			{
				Multiplier *= Effect.NonFoodMultiplier;
			}
			Total.Values[Axis] *= Multiplier;
		}
	}

	// --- ⭐⭐ 忠诚度的产出惩罚（H-98 步骤 5）---
	//
	//   ⚠️⚠️ 与安宁度那一段**形态不同**：⭐ 这四档扣的是**所有产出**（含食物），
	//      ⭐⭐ 而且失序档是 **×0** —— 城市完全瘫痪。
	//   ⚠️ 放在安宁度**之后** —— ⭐ 两者是**相乘**的：
	//      安宁度差导致忠诚度掉，忠诚度掉又再扣一层，这是文明6 的本意。
	//   ⭐ 现在不挂开关：⚠️ 实测忠诚度都在 100（忠诚档，无惩罚），
	//      ⭐⭐ 所以接上去**当下不改变任何数** —— 等它真掉下来才生效。
	if (const FCity* LoyaltyCity = Cities.Find(City))
	{
		const FLoyaltyEffect Effect =
			GetLoyaltyEffect(GetLoyaltyLevel(LoyaltyCity->Loyalty));

		if (Effect.YieldMultiplier != 1.0f)
		{
			for (float& Value : Total.Values) { Value *= Effect.YieldMultiplier; }
		}
	}

	return Total;
}

int32 FXWWorld::GetWorldEra() const
{
	TArray<int32> Eras;

	// ⚠️ 按注册表槽位遍历 —— 确定性，不按哈希
	Entities.ForEachCivilization(
		[&Eras](FCivilizationHandle, const FCivilization& Civ)
		{
			Eras.Add(Civ.Progress.Era);
		});

	if (Eras.Num() == 0)
	{
		return 0;
	}

	Eras.Sort();

	// ⚠️ 偶数个时取**靠下**的那一个（下中位数）——
	//    ⭐ 只要是确定的规则就行，但必须写死一个，否则重放会抖。
	return Eras[(Eras.Num() - 1) / 2];
}

FYields FXWWorld::ComputeCivilizationYields(FCivilizationHandle Civ) const
{
	FYields Total;

	TArray<FCityHandle> CivCities;
	Cities.GetCitiesOf(Civ, CivCities);
	for (FCityHandle City : CivCities)
	{
		Total += ComputeCityYields(City);
	}

	return Total;
}


// ---------------------------------------------------------------------------
// 区域
// ---------------------------------------------------------------------------

EDistrictPlacementResult FXWWorld::CanPlaceDistrict(FCityHandle City, int32 TileIndex,
	EDistrictType Type, EBuildTrack Track) const
{
	return Districts.CanPlaceDistrict(City, TileIndex, Type, Track,
		Cities, GetMap(), GetGrid(), DistrictParams);
}

FDistrictHandle FXWWorld::PlaceDistrict(FCityHandle City, int32 TileIndex,
	EDistrictType Type, EBuildTrack Track)
{
	return Districts.PlaceDistrict(City, TileIndex, Type, Track,
		Cities, GetMap(), GetGrid(), DistrictParams);
}

FCityHandle FXWWorld::FoundCityAt(int32 TileIndex, FCivilizationHandle Civ,
	const FString& CityName, FPersonHandle Founder)
{
	// --- ⭐⭐⭐ 政体的建城闸（2026-09-21，🔗 H-99）---
	//
	//   > 用户：「这个政体是**不允许再建城**的，所以之后解锁了后续政体才能建立新城」
	//
	//   ⚠️⚠️ **第一座城永远放行** —— ⭐ 否则文明连首都都建不起来：
	//      开国者建城时文明**已经创建好了**（先 `MakeCivilizationFor` 再 `FoundCityAt`），
	//      ⭐⭐ 所以此刻它已经是「无冠」，闸会把首都一起挡掉。
	//   ⭐ 判据用「**这个文明已经有城了没有**」，语义也更直白：
	//      **无冠政体的文明只能有一座城**。
	{
		TArray<FCityHandle> Existing;
		Cities.GetCitiesOf(Civ, Existing);

		if (Existing.Num() > 0)
		{
			const FCivilization* CivData = Entities.FindCivilization(Civ);
			const FGovernmentDef* Gov = CivData
				? XWPolicy::FindGovernment(CivData->Policies.Government) : nullptr;

			if (Gov && !Gov->bAllowsNewCities)
			{
				UE_LOG(LogTemp, Log,
					TEXT("[XW] ⚠️ 「%s」在「%s」政体下不能再建城 —— 已有 %d 座。"),
					CivData ? *CivData->Name : TEXT("?"), *Gov->DisplayName, Existing.Num());
				return FCityHandle();
			}
		}
	}

	const FCityHandle City = Cities.FoundCity(TileIndex, Civ, Entities, Occupancy,
		GetMap(), GetGrid(), CityParams, CityName);

	if (City.IsSet())
	{
		// ⚠️ 占位：新城自带几件安抚物。
		//
		//    ⭐ 必须在**这一层**发，不能在 FCityRegistry 里发 ——
		//       安抚物凝固的理性要从犹格全局池划走，而注册表拿不到池子。
		//       在那边发的话，理性会凭空出现，守恒静默地破掉。
		GrantCityCenterAndPalace(City);

		// --- ⭐⭐ 建城的人就是第一任城主（H-99）---
		//
		//   ⚠️ 必须在这里设，⭐ 不要留给调用方 —— 城主是城的固有属性，
		//      ⭐⭐ 后续开拓者建城走的也是这一条，不该有第二处写法。
		if (Founder.IsSet())
		{
			if (FCity* NewCity = Cities.Find(City))
			{
				NewCity->Governor = Founder;
			}
		}

		if (FCity* NewCity = Cities.Find(City))
		{
			// --- ⚠️⚠️ **不能全发吸收型**（M8.8-4，2026-09-09 查出）---
			//
			//   ⭐ 以前这里一律发 `MakeAbsorber` —— ⚠️ 而它只给
			//      `DivinityAbsorption`，⭐⭐ **没有 `ReasonCapacity`**。
			//
			//   ⚠️⚠️ 而「带着安抚物就能承载更多神性」读的是 `ReasonCapacity` ——
			//      ⭐ 于是新城送的那几件对晋升链**一点用都没有**，
			//      ⭐⭐ 实测：5 个沐浴过神恩的人**背包全是 0 件**，
			//      因为发放逻辑挑的正是「有理性容量加成的」，一件都挑不到。
			//
			//   ⭐ 现在**一半吸收型、一半扩容型**：⚠️ 吸收型撑城（压住外泄），
			//      ⭐⭐ 扩容型进人的背包（撑晋升）—— 两条线各有各的货。
			for (int32 Index = 0; Index < CityParams.BaseAppeasementCount; ++Index)
			{
				// ⭐ 三件里两件是**给人的**（`ReasonCapacity`）——
				//    ⚠️ 晋升链要的是这一种，⭐ 而它以前一件都没有。
				FItemInstance Item = (Index % 3 == 0)
					? XWAppeasement::MakeAbsorber(1.5f)
					: XWAppeasement::MakeExpander(AppeasementRollParams.BaseEffect);

				XWItems::PlaceInstance(*this, MoveTemp(Item),
					FItemLocation::InCity(City));
			}
		}

		// 建城者离开了地图，视野随之改变
		RefreshKnowledge(Civ);
	}

	return City;
}

bool FXWWorld::KillPerson(FPersonHandle PersonHandle, FPersonHandle Slayer)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person)
	{
		return false;
	}

	// --- ⭐⭐⭐ 他身上的**特质**有去处（M7.5，2026-09-07 用户定）---
	//
	//   ⚠️⚠️ 这一段在 M7.5 之前**完全不存在** —— ⭐ 于是杀掉一位天使之王，
	//      他的特质**永远锁在一个死人的句柄上**，`IsAvailable()` 恒为 false，
	//      ⚠️ 那份特质从世界上**消失了**。
	//   ⭐⭐ 而 M6.5 的注释白纸黑字写着「杀掉对方的天使之王来抢特质，
	//      天使之王因此变成全场最高价值的目标」——
	//      ⚠️⚠️ **那句话到 M7.5 之前一直是假的**（第 ⑱ 次不报错地关着，
	//      ⭐ 而这一次它关掉的是 **M7 整场战争的动机**）。
	//
	//   ⭐ 有杀死者 → 转进他的**道具栏**（⚠️ 拿到 ≠ 容纳）；没有 → 回到可抢。
	//   ⚠️ 必须在移除实体**之前** —— ⭐ 人没了就找不到他持有的东西了。
	XWSequence::TransferTraitsTo(PersonHandle, Slayer, *this);

	// --- ⭐⭐⭐ 他身上的**道具**有去处（M7.6）---
	//
	//   ⚠️⚠️ 在此之前 `KillPerson` **完全不管身上的安抚物** ——
	//      ⭐ 它们随人一起消失，⚠️ 而它们凝固的理性**永远离开了账本**。
	//      ⭐⭐ 探针实测：死之前守恒误差 0，死之后 **50**。
	//
	//   ⭐ 现在（2026-09-07 用户定：③甲）：
	//      能被容纳的（特质）→ 转给杀死者；其余 → **掉在他死的那一格**；
	//      ⚠️ 不在地图上就销毁，⭐ 而销毁会把理性还给犹格。
	XWItems::DropAllOnDeath(*this, PersonHandle, Slayer);


	// --- ⭐⭐ 先处置他体内的**神性**（M6.7）---
	//
	//   ⚠️⚠️ 这一步以前**是漏的**：`GetHeldDivinity()` 恒等于 `BoundReason`，
	//      ⭐ 所以下面那行"把理性还给犹格"会顺手把神性也一起抹掉 ——
	//         理性守恒看上去好好的，⚠️ 而神性凭空少了一块，没人会发现。
	//
	//   ⭐ 设定上说得通：人死了，他承载的那份神性**散在原地**。
	//      ⚠️ 不在地图上（在城里工作、还没落地）就只能散逸 —— 流回阿撒托斯。
	{
		const float Held = Person->GetHeldDivinity();
		if (Held > 0.0f)
		{
			XWDivinityLedger::Scatter(*this,
				Person->IsOnMap() ? Person->TileIndex : INDEX_NONE, Held);
		}
	}

	// ⚠️ 顺序要紧：先把理性还给犹格，再移除实体。
	//    反过来的话那份理性就永远丢了，守恒会悄悄破掉 ——
	//    而守恒一破，要么犹格永远不疯、要么凭空变疯，两者都是灾难。
	XWReason::ReturnAllReason(*Person, ReasonPool);

	const FCivilizationHandle Civ = Person->Civilization;

	if (Person->IsOnMap())
	{
		Occupancy.OnPersonRemoved(PersonHandle, Person->TileIndex);
	}

	if (const FCityHandle City = Cities.GetCityOf(PersonHandle); City.IsSet())
	{
		Cities.RemoveCitizen(City, PersonHandle);
	}

	const bool bRemoved = Entities.RemovePerson(PersonHandle);
	if (bRemoved)
	{
		RefreshKnowledge(Civ);
	}
	return bRemoved;
}

// ---------------------------------------------------------------------------
// 回合钩子
// ---------------------------------------------------------------------------

void FXWWorld::OnCivilizationResolution(int32 Turn, ETurnPhase Phase)
{
	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	LastResearchReport.Reset();

	// --- ⭐⭐ 决策记录（M8.1）-------------------------------------------
	//
	//   ⭐ 先丢掉过期的（留最近 N 回合，2026-09-07 用户定：① 乙），
	//      再摆目标层与战略层 —— ⏳ 战略层现在是占位，🔗 M8.2 换内容。
	//
	//   ⚠️ 战术层（建造）在下面的城市循环里记。
	// ⚠️⚠️ **没有战略层** —— 🔗 H-53。

	// 顺序确定：按注册表槽位遍历，不按哈希 —— 保证模拟可复现
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);

	for (FCityHandle CityHandle : AllCities)
	{
		// ① 先给闲置市民派工，否则新长出来的人白站着
		XWCityYields::AutoAssignCitizens(CityHandle, Cities, Entities, GetMap(),
			GetGrid(), CityParams, Table, GrowthParams);

		// ② 住房：城市中心的基底 + 建筑 + ⭐ 区域 + ⭐ 改良设施。
		//    ⚠️ 每回合重算而不是增量累加 —— 建筑会被拆（维护费还不起时），
		//       增量累加迟早对不上账。
		//
		// ⚠️⚠️ 后两项是 2026-09-11 才接上的，⭐ 在此之前**它们一份都没进账**：
		//    邻里是纯住房区域却给 0，⭐ 于是 AI 为了住房一个接一个地建邻里，
		//    住房纹丝不动，⭐⭐ 一直铺到整片领土没有空地 ——
		//    改良设施连一块可选的地都挑不出来。改良链断掉的真因就在这里。
		//    ⚠️ 农场那 0.5 住房同样从来没被读过，字段在表里摆了很久。
		if (FCity* CityData = Cities.Find(CityHandle))
		{
				// ⚠️ 宫殿的住房也在建筑那一份里 —— 别再单独加一次
				CityData->Housing = CityData->BaseHousing
					+ Districts.GetCityBuildingHousing(CityHandle)
					+ Districts.GetCityDistrictHousing(CityHandle, GetMap())
					+ GetCityImprovementHousing(CityHandle);
		}

		// ③ 算产出（含区域相邻加成与建筑）
		const FYields CityYields = ComputeCityYields(CityHandle);

		// ⭐ AI 下单（M3.7）—— ⚠️ 必须在 ④ **之前**：
		//    刚建完一项的城市，这一回合就该接上下一项，
		//    否则每两项之间会白白空一回合。
		// ⭐ 刚建好的特色区域要**先盖上途径**，再谈派人上岗 ——
		//    ⚠️ 顺序反了的话，这一回合上岗的人会被算成"在普通区域上岗"，
		//       培养就白走一回合（M6.3-2b）。
		StampUniqueDistricts();

		// ⚠️⚠️ **没人造建筑、没人上专家岗**（🔗 H-53）。
		//    ⭐ 「上专家岗」那条尤其要记住：途径养成靠它 ——
		//       ⚠️ 没有它**一个人都不会积累养成进度**。

		// --- ⭐⭐ 这座城现在动得了多少神性（M6.8，用户定：神性不够就建不成神迹）---
		//
		//   ⚠️ 三处依次可取：**对应的那位神 → 城里的储备 → 国库**，
		//      ⭐ 与下面真正扣的时候是同一条链 —— ⚠️ 两边算法不一致的话，
		//         会出现"判断说够、扣的时候不够"，⭐ 那正是 `Created` 缺口的来源。
		float AvailableDivinity = 0.0f;
		{
			if (const FCity* Built = Cities.Find(CityHandle))
			{
				if (const FGod* God = Gods.Find(FindGodOf(Built->Civilization)))
				{
					AvailableDivinity += God->Divinity;
				}
				AvailableDivinity += Built->StoredDivinity;

				if (const FCivilization* Owner =
					Entities.FindCivilization(Built->Civilization))
				{
					AvailableDivinity += Owner->Treasury.Get(EYieldType::Divinity);
				}
			}
		}

		// ④ 生产队列（生产力只投给队首）
		const FProductionTickResult BuildResult =
			XWProduction::TickProduction(CityHandle, CityYields.Get(EYieldType::Production),
				Cities, Districts, GetMap(), GetGrid(), DistrictParams,
				AvailableDivinity);

		// --- ⭐⭐ 产能总账：投产那一侧（M8.3-8）---
		//
		//   ⚠️ `TickProduction` 认不得总账（它只拿 registry）——
		//      ⭐ 所以它把投向**带回来**，记账在这儿做。
		//      ⭐⭐ 与上面那段「神迹神性从神身上扣」是同一个套路。
		for (const FProductionTickResult::FInvestment& Note : BuildResult.Investments)
		{
			ProductionLedger.NoteInvested(Note.Id, Note.Invested);

			if (Note.bStalledByDivinity)
			{
				ProductionLedger.NoteDivinityStall(Note.Id);
			}

			if (Note.bCompleted)
			{
				// ⏳ 没盖过戳的（测试直接塞进队列的项）当 0 算 —— ⚠️ 别记成负数
				const int32 Wait = (Note.EnqueuedTurn == INDEX_NONE)
					? 0 : (GetCurrentTurn() - Note.EnqueuedTurn);
				ProductionLedger.NoteCompleted(Note.Id, Wait);
			}
		}

		// ⏳⏳ **神迹设施占的神性，从对应的神那里扣**
		//    （M6.2-3，2026-09-04 用户定；⭐ 这是**占位途径**，
		//     后续会做很多神性流通的设计）。
		//
		//   ⭐⭐ 这是「神把自己散出去」第一个**真实的游戏内入口** ——
		//      在此之前只有测试在调 `GrantDivinityFromGod`。
		//
		//   ⚠️ 神性从神身上离开 → 它的清醒度（理性/神性）**上升** ——
		//      ⭐ 于是「走神迹路线」同时也在**驯化你信的那位神**。
		//
		//   ⭐⭐ M6.7 补上了后半段：**建成的设施真的持有这份神性**
		//      （`MiracleDivinityDrawn` 正好等于 `Def.DivinityCost`）——
		//      ⚠️ 所以它是账本上的一栏，扣不够就是**凭空造神性**。
		if (BuildResult.MiracleDivinityDrawn > 0.0f)
		{
			if (const FCity* Built = Cities.Find(CityHandle))
			{
				float Need = BuildResult.MiracleDivinityDrawn;

				// --- ① 先从对应的那位神身上扣 ---
				if (FGod* God = Gods.Find(FindGodOf(Built->Civilization)))
				{
					const float Drawn = FMath::Min(Need, God->Divinity);
					God->Divinity -= Drawn;
					Need -= Drawn;
				}

				// --- ⭐ ② 神不够（或无主文明没有神）就动城里的储备 ---
				if (Need > 0.0f)
				{
					if (FCity* City = Cities.Find(CityHandle))
					{
						const float Drawn = FMath::Min(Need, City->StoredDivinity);
						City->StoredDivinity -= Drawn;
						Need -= Drawn;
					}
				}

				// --- ⭐ ③ 再不够就动国库 ---
				if (Need > 0.0f)
				{
					if (FCivilization* Civ =
						Entities.FindCivilization(Built->Civilization))
					{
						float& Stock = Civ->Treasury.Values[(int32)EYieldType::Divinity];
						const float Drawn = FMath::Min(Need, Stock);
						Stock -= Drawn;
						Need -= Drawn;
					}
				}

				// --- ⚠️⚠️ ④ 三处都空了 —— 这份神性是**凭空造出来的** ---
				//
				//   ⭐ 记在 `Ledger.Created` 上，⚠️ 而不是让审计悄悄背锅：
				//      一个**看得见的已知缺口**，比一条对不上的账好得多。
				//   ⏳ 真正的修法是"神性不够就建不成神迹"，
				//      🔗 但那要动生产队列的完成判定，留给后续。
				if (Need > KINDA_SMALL_NUMBER)
				{
					DivinityLedger.Created += Need;
					UE_LOG(LogTemp, Warning,
						TEXT("[XW] ⚠️ 神迹建成时神性缺口 %.1f —— "
							 "神、城、国库都空了，这份神性是凭空来的。"), Need);
				}
			}
		}

		// ⑤ 边界扩张（M2.6）——⚠️ 放在增长**之前**：
		//    这一回合刚扩到的格子，下一回合才会被市民工作，
		//    所以先扩后长与先长后扩在数值上没有差别；
		//    ⭐ 但放在前面能保证「人口涨了却没地可种」时至少先多一格。
		XWBorders::TickBorderGrowth(*this, CityHandle,
			CityYields.Get(EYieldType::Culture));

		// ⑥ 增长（可能诞生新的人，并从全局池取理性）
		FPersonHandle Newborn;
		FAppearance NewbornLook;
		bool bFromPool = false;

		// ⭐⭐ 出生池的取人回调 —— ⚠️ 只在**真的要生**的那一刻才调，
		//    ⭐ 所以没长出人的回合不会白白消耗一个名额。
		auto TakeAuthored = [this](FPerson& OutPerson, FAppearance& OutLook)
		{
			return TakeFromBirthPool(OutPerson, OutLook);
		};

		// ⭐⭐ XY-9：排队的信徒优先 —— 队首取一个**还有效**的人
		auto TakeImmigrant = [this, CityHandle](FPersonHandle& Out) -> bool
		{
			FCity* Q = Cities.Find(CityHandle);
			if (!Q) { return false; }
			const FCivilization* Civ = Entities.FindCivilization(Q->Civilization);

			while (Q->ImmigrantQueue.Num() > 0)
			{
				const FPersonHandle Head = Q->ImmigrantQueue[0];
				Q->ImmigrantQueue.RemoveAt(0);

				FPerson* Person = Entities.FindPerson(Head);
				// ⚠️ 过期的条目（人没了 / 已入了别的文明 / 他记的已经不是这座城）直接丢
				if (!Person || Person->Civilization.IsSet() || Person->ImmigrantCity != CityHandle)
				{
					continue;
				}
				// ⚠️ 这座城的文明已经不信他的神了（易主）—— ⭐ 这种人由游荡那一步的清理放回地图
				if (!Civ || !Civ->BelievesIn(Person->BelievedGod)) { continue; }

				Person->ImmigrantCity = FCityHandle();
				Person->QueueReturnTile = INDEX_NONE;
				Out = Head;
				return true;
			}
			return false;
		};

		// ⭐ 外部的增长修正 = **安宁度 × 忠诚度**
		//    ⚠️ 安宁度那一半受开关管（关着时是 1.0），⭐ 忠诚度那一半一直生效
		//       —— ⚠️ 但实测忠诚度都在 100（忠诚档），所以当下也是 1.0。
		float ExternalGrowth = 1.0f;
		if (SerenityParams.bEffectsEnabled)
		{
			const FCitySerenity Serenity =
				XWSerenity::ComputeCitySerenity(CityHandle, *this);
			ExternalGrowth *= GetSerenityEffect(Serenity.GetLevel()).GrowthMultiplier;
		}
		if (const FCity* LoyaltyCity = Cities.Find(CityHandle))
		{
			ExternalGrowth *=
				GetLoyaltyEffect(GetLoyaltyLevel(LoyaltyCity->Loyalty)).GrowthMultiplier;
		}

		bool bImmigrant = false;
		XWCityGrowth::TickCityGrowth(CityHandle, CityYields, Cities, Entities,
			ReasonPool, SimulationStream, GrowthParams, ReasonParams, RogueParams,
			ExternalGrowth,
			TakeAuthored, TakeImmigrant, Newborn, NewbornLook, bFromPool, bImmigrant);

		if (bImmigrant && Newborn.IsSet())
		{
			const FPerson* Joined = Entities.FindPerson(Newborn);
			const FCity* JoinedCity = Cities.Find(CityHandle);
			UE_LOG(LogTemp, Log, TEXT("[XW] ⭐⭐ 「%s」排队之后入城 —— 成为「%s」的市民。"),
				Joined ? *Joined->Name : TEXT("?"),
				JoinedCity ? *JoinedCity->Name : TEXT("?"));
		}

		// ⭐⭐ 池子里的人**带着自己的脸** —— ⚠️ 不写进去的话
		//    `GetOrRollAppearance` 会给他另滚一张，
		//    ⭐ 于是"我在工坊捏的那个人"进游戏之后完全不是那个样子。
		if (bFromPool && Newborn.IsSet())
		{
			Appearances.Add(Newborn, NewbornLook);
		}
	}

	// ⭐⭐ 响动结算（M6.4，L1-4）——
	//    ⚠️ 放在城市结算之后：这一回合新建的神迹、新失控的人都要算进去。
	//    ⭐ 它本该订阅 `GlobalResolution` 阶段（那个阶段的注释写的就是
	//       「响动累积」），⏳ 但整套回合结算目前都挂在文明结算里，
	//       ⚠️ 单独为它换阶段会把顺序搅乱 —— 留到回合阶段整理时一起做。
	// ⭐⭐ 战斗（M7.3）—— 自愈 → AI 开战 → 失控者无差别攻击。
	//
	//   ⚠️ 放在响动结算**之前**：⭐ 这一回合打的仗、暴走的失控者
	//      要在**同一回合**吵到世界 —— 放后面的话噪声要等下一回合才算数，
	//      ⚠️ 而那会让「一场大战引来了什么」在时间上错开一格，很难查。
	//
	//   ⚠️⚠️ 这里接的是「谁来发起战斗」那个洞（用户定：甲）——
	//      ⭐ 不接的话演算器**一次都不会跑**，
	//         而那正是 M6.8 那四个洞的形状（⑬⑭⑮⑯ 全是写好了没人调）。
	// ⭐⭐ 城防（M7.4）—— 驻防 → 修墙 → 开炮。
	//
	//   ⚠️ 放在战斗**之前**：⭐ 敌人这一回合刚进领土，守军就该上位 ——
	//      否则「发现敌人」和「有人守」之间会白白差一回合，
	//      ⚠️ 而那一回合的差别就是"城破"和"守住"。
	XWCityDefense::TickCityDefense(*this);

	XWCombat::TickCombat(*this);

	// ⭐⭐ AI 去打外神（M7.5）——
	//   ⚠️⚠️ 接上的是「`Expel` 没有任何生产调用方」那个洞：
	//      ⭐ 杀神的唯一路径就是它，⚠️ 不接的话「神死 ≥ 3」永远到不了。
	//   ⚠️ 放在战斗**之后**：⭐ 这一回合刚被打倒的人不该被拉去打神。
	XWOuterGods::TickGodHunt(*this);

	XWClamor::TickClamor(*this);

	// ⭐⭐ 外神逼近（M6.6）——
	//    ⚠️ 放在响动结算**之后**：逼近速度读的就是这一回合的水位。
	//    ⭐ 「世界越吵，外神来得越快」在这里是一条乘法，不是一句设定。
	XWOuterGods::TickApproach(*this);

	// ⭐⭐ 游荡（XY-6）—— ⚠️ 放在逼近之后、呓语计数**之前**：
	//    ⭐ 这回合走进圈里，这回合就开始算。
	XWWandering::TickWandering(*this);

	// ⭐⭐ 呓语（XY-5）—— ⚠️ 放在逼近**之后**：
	//    ⭐ 这一回合刚降临、刚投影的神，当回合就开始发呓语。
	//    ⚠️ 放在前面的话，每位神都会白白少影响一回合 ——
	//       ⭐⭐ 而那点差别**看不出来**，只会让"满 10 回合"变成 11。
	//    ⚠️ 也在文明诞生**之前**：满 10 回合的人这一回合就该能去建城（XY-7）。
	XWOuterGods::TickWhisper(*this);

	// ⭐⭐ 文明的生与灭（M6.6-4，L1-0）——
	//    ⚠️ 放在外神逼近**之后**：这一回合刚降临的神有可能立刻被信奉。
	//
	// ⭐⭐ 这一行接上的是 L1-0 那条循环的**最后一段**：
	//    「文明灭亡 → 神无主 → ⭐ **诞生新文明重新信仰它**」——
	//    ⚠️ 在此之前 `AddCivilization` 只在世界初始化时被调过，
	//       那条循环一直是断的，⭐ 而断得**不报错**。
	XWCivBirth::TickCivilizationBirth(*this);

	// ⭐⭐ AI 建城（M6.8）——
	//    ⚠️⚠️ 在此之前**没有任何东西让已有的文明去建城**，
	//       ⭐ 600 回合长跑跑出「城市数峰值 = 0」才发现（第 13 次不报错地关着）。
	//    ⚠️ 放在文明诞生**之后**：这一回合刚诞生的文明也该轮到它建城。
	// ⚠️⚠️ **没有任何东西会去建城** —— 🔗 H-53。

	// ⭐⭐ 散落在地图上的神性（M6.7）——
	//    ⚠️ 站在上面的人会被动吸收它，接不住就失控（系统 B 现成）。
	//    ⭐⭐ 于是「一位神死过的地方」会变成一片走过去就会疯的土地。
	XWDivinityLedger::TickScatteredAbsorption(*this);

	// ⭐ 途径养成推进（M6.3-3）——
	//    ⚠️ 放在城市结算**之后**：这一回合刚上岗的人应该算数。
	// ⭐⭐ 2026-09-21：原本每回合推进途径养成进度 —— 养成整套已废除。

	// ⚠️⚠️ **没人承载神性、没人晋升** —— ⭐ 国库的神性堆着没人接，
	//    也没有人去突破。🔗 H-53。

	// ⭐ 采集冷却推进（M5.1）。
	// ⚠️ 放在城市结算**之后**：这一回合刚采过的地块要从下一回合才开始倒数，
	//    否则冷却会白白少一回合。
	TickGatherCooldowns();

	// ⭐ AI 派人去改良（M5.2）。
	// ⚠️ 必须在 TickImprovements **之前**：这一回合刚走到目的地的人
	//    要立刻开工，否则每段路程都白白多花一回合。
	// ⚠️⚠️ **没人被派去改良地块** —— ⭐ 下面的工程推进（机制）还在，
	//    ⚠️ 只是再也没有人站在那块地上了。🔗 H-53。

	// ⭐ 改良工程推进（M5.2）。⚠️ 只有还有人站在那块地上才推进。
	XWImprove::TickImprovements(*this);

	// ⚠️⚠️ **没人采集安抚物、没人捡地上的道具、没人救伤员** —— 🔗 H-53。

	// ⭐ 贸易路线（M5.3）：商人走路、停留产出、踩出道路、渗透、回家
	if (bAITradePlanning)
	{
		XWTrade::TickTradePlanning(*this);
	}
	XWTrade::TickTradeRoutes(*this);

	// ⭐ 魅力度增量重算（M5.4）。
	// ⚠️ 放在忠诚度**之前** —— 忠诚度要读它。
	XWAppeal::RecomputeDirty(GetMapMutable(), GetGrid(), Districts,
		AppealParams, DirtyAppealTiles);

	// ⭐⭐ 忠诚度（M5.4）—— 玩家不动兵颠覆一个文明的主干道
	XWLoyalty::TickLoyalty(*this);

	// ⭐⭐ 犹格的理性 = 池子余额 —— ⚠️ **必须在状态推进之前**：
	//    ⭐ 下一行读的就是清醒度，而清醒度的分子正是这一栏。
	//    ⭐⭐ 人生出来 / 死掉都会动池子，所以这一栏**每回合都在变**。
	SyncPlayerGodReason();

	// ⭐⭐ 神的状态推进（M6.2）—— 旧日 → 有限理性 → 古神，
	//    ⚠️ 而**特质在成为古神那一刻分化出来**。
	XWDivineState::TickGodStates(*this);

	// ⭐⭐ 屏障（M6.6-R）——
	//    ⚠️ 紧跟在神的状态推进**之后**：首位古神就是在上一行诞生的。
	//    ⭐ 措辞是**撤去**不是破碎 —— 犹格的主动决策，堵不如疏。
	XWOuterGods::TickBarrier(*this);

	// ⑥ 国库累积与维护费 —— ⚠️ 金币/信仰/科技/文化/神性是文明级的，
	//    食物与生产力是城市级的，不进国库。
	TickTreasuries();

	// ⑦ 🗑️ **「每回合恢复理性」这一步已摘除**（2026-09-19 语义反转）。
	//
	//   ⚠️⚠️ 旧模型：理性是燃料，每回合按天赋从全局池汲取；
	//      池空了就恢复不了 —— 犹格疯到极点，人类再也承载不住神性。
	//   ⭐⭐ 新模型：理性是**盒子**，出生时一次性划走，中间不增不减。
	//      ⭐ 「池空了人就接不住神性」这条**没有消失**，只是换了发生的时刻：
	//         ⚠️ 池子干了的时候，**后来出生的人盒子就真的小**
	//         （见 `XWReason::DrawCapacityFromPool`）。
	//
	//   ⚠️⚠️ **安抚物的容量加成没有接到任何地方** —— ⭐ 硬上限
	//      （`CanAbsorbDivinity`）不认它，⚠️ 于是「带着安抚物就能承载更多
	//      神性」这条设定**不成立**。🔗 H-6

	// ⑧ 神性压力与失控结算。
	//
	// ⏳ 外泄的空间传播与连锁在 M2.4b/c，这里先只结算个体自己的账。
	TickDivinityRogue();
}


void FXWWorld::TickDivinityRogue()
{
	LastLeakReport = FDivinityTurnReport();

	// --- ⓪ 这一回合谁享受到安抚物 -------------------------------------
	//
	// ⚠️ 必须在任何人失控**之前**算：安抚物的分配是回合开始时的部署，
	//    不该由"这一回合谁刚好失控"临时改动。否则会出现
	//    "新失控的人立刻抢走库存、原本被照看的人反而被放开"这种抖动。
	TMap<FPersonHandle, FAppeasementEffect> Appeasement;
	XWSuppression::ResolveAppeasement(*this, Appeasement,
		LastLeakReport.Suppression);

	auto EffectFor = [&Appeasement](FPersonHandle Handle)
	{
		const FAppeasementEffect* Found = Appeasement.Find(Handle);
		return Found ? *Found : FAppeasementEffect();
	};

	// --- ① 收齐这一回合所有失控者的外泄 -------------------------------
	//
	// ⚠️ **先收齐再统一结算**，不要边收边结算。
	//    否则"谁先泄"会影响结果：先泄的人把附近的人点着，
	//    后泄的人面对的就是另一批接收者了。那样模拟不可复现。
	// --- ⭐⭐ 城主继承（H-99）---
	//
	//   ⭐ 空出来的动作在 `FCityRegistry::RemoveCitizen`（那是所有死亡路径的必经之地），
	//      ⚠️ 补人在这里 —— 注册表拿不到序列表与政体，那是上层的知识。
	//   ⚠️ 放在失控者结算**之前**：⭐ 这一回合刚死了城主的城，
	//      这一回合就该有人接上，别让它白空一轮。
	XWGovernor::TickSuccession(*this);

	// --- ⭐⭐ 安宁度的失控者（H-98 步骤 2b）---
	//
	//   ⭐ 骚动 / 疯乱两档会让城里的人失控 —— ⚠️ 文明6 那边是"刷出叛军单位"，
	//      ⭐⭐ 本作不另造单位（用户定：**叛军就是失控者**）。
	//
	//   ⚠️ **必须在下面的外泄结算之前** —— ⭐ 这一回合新失控的人，
	//      这一回合就该开始泄；⚠️ 放在后面会让他白白空转一回合。
	//   ⚠️⚠️ 开关关着时它什么都不做。
	XWSerenity::TickSerenityRogues(*this);

	TArray<FDivinityLeak> PendingLeaks;

	// --- ⭐⭐ "接不住而弹回来"的那些，也是外泄（M6.8，用户指出）---
	//
	//   ⚠️ 它们是在**别的阶段**产生的（喂神性、汲取散落的神性…），
	//      ⭐ 攒到这里和失控者的外泄**一起结算** ——
	//      ⚠️ 边产生边结算的话，谁先泄会影响结果，模拟就不可复现了。
	PendingLeaks.Append(QueuedLeaks);
	QueuedLeaks.Reset();

	Entities.ForEachPersonMutable(
		[this, &PendingLeaks, &EffectFor](FPersonHandle Handle, FPerson& Person)
		{
			if (!Person.bRogue)
			{
				return;
			}

			// ⭐⭐ 失控期间烧理性 —— 这是阻止"泄一下就恢复"的唯一机制。
			//     烧的量挂在体内剩余神性上，所以泄空后自然停止。
			LastLeakReport.TotalReasonBurned +=
				XWDivinity::TickRogueReasonBurn(Person, ReasonPool, RogueParams);

			// 神性离体，绑定它的那份理性回归犹格
			const float Leaked =
				XWDivinity::TickRogueLeak(Person, ReasonPool, RogueParams);
			if (Leaked <= 0.0f)
			{
				return;
			}

			LastLeakReport.TotalLeaked += Leaked;

			// ⭐ 安抚物吸收的是**一部分**，不是屏蔽。
			//    剩下的照样传播出去 —— 所以现场有安抚物，旁人也该避开。
			const FAppeasementEffect Effect = EffectFor(Handle);
			const float Absorbed = FMath::Min(Leaked, Effect.DivinityAbsorption);
			const float Remaining = Leaked - Absorbed;

			LastLeakReport.TotalAbsorbedByAppeasement += Absorbed;

			// ⭐⭐ 安抚物**中和**掉的那份神性也要记账（M6.7）。
			//
			// ⚠️⚠️ 这一处是审计上线后抓到的第一个真漏：
			//    ⭐ 安抚物存的是**理性**（凝固的），它吸掉的那份**神性**
			//       并没有进到任何账户里 —— 它就是没了。
			//    ⚠️ 症状是每回合少个零点几，⏳ 实测 45 回合累计差 1.43。
			//
			// ⭐ 设定上说得通：安抚物就是拿来**消解**神性的，
			//    消解掉的那份**流回阿撒托斯** —— 与散逸同一个去处。
			if (Absorbed > 0.0f)
			{
				XWDivinityLedger::Dissipate(*this, Absorbed);
			}

			if (Remaining <= KINDA_SMALL_NUMBER)
			{
				return;
			}

			const int32 SourceTile =
				XWDivinityLeak::GetPersonEffectiveTile(Handle, Entities, Cities);
			if (!GetGrid().IsValidIndex(SourceTile))
			{
				// 无处安放的人（不该发生）：泄出来的东西直接散逸
				LastLeakReport.TotalDissipated += Remaining;

				// ⭐⭐ 记一笔散逸（M6.7）—— ⚠️ 不记的话，「散逸掉了」与
				//    「记账写漏了」在审计里长得一模一样。
				XWDivinityLedger::Dissipate(*this, Remaining);
				return;
			}

			FDivinityLeak& Leak = PendingLeaks.AddDefaulted_GetRef();
			Leak.SourceTile = SourceTile;
			Leak.Amount = Remaining;
			Leak.Radius = RogueParams.RogueLeakRadius;
			Leak.Source = Handle;
		});


	// --- ② 统一结算传播 -----------------------------------------------
	for (const FDivinityLeak& Leak : PendingLeaks)
	{
		const FDivinityLeakResult Result = XWDivinityLeak::ApplyLeak(
			Leak, Entities, Cities, GetGrid(), RogueParams);

		LastLeakReport.LeakCount += 1;
		LastLeakReport.TotalDelivered += Result.Delivered;
		LastLeakReport.TotalDissipated += Result.Dissipated;

		// ⭐⭐ 记一笔散逸（M6.7）—— 它流回了阿撒托斯
		XWDivinityLedger::Dissipate(*this, Result.Dissipated);

		// ⚠️⚠️ **对不上的那一截也要记**（M6.8 补）。
		//
		//   ⭐ `ApplyLeak` 只保证"送到的"与"它认为散掉的"两个数，
		//      ⚠️ 并不保证 `Delivered + Dissipated == Amount` ——
		//      中间那一截（接收者不够、半径内没人…）就这么没了。
		//
		//   ⏳ 实测：设施载量超编把国库抽走 2.0 去外泄，
		//      ⭐ 而实际只有 0.2 记成散逸 —— ⚠️ 剩下的凭空消失，
		//      长跑第 202 回合被神性审计抓了个正着。
		{
			const float Unaccounted =
				Leak.Amount - Result.Delivered - Result.Dissipated;
			if (Unaccounted > 0.0f)
			{
				XWDivinityLedger::Dissipate(*this, Unaccounted);
			}
		}
		LastLeakReport.RogueByChain.Append(Result.NewlyRogue);
	}

	// --- ③ 失控者恢复 --------------------------------------------------
	//
	// ⚠️ 放在外泄**之后**：这一回合刚泄掉的那部分应该算数，
	//    否则救回一个人总要多等一回合 —— 那种"感觉有点慢"的隐性偏差最难查。
	//
	// ⭐ 恢复**不需要安抚物**，条件只有「当前理性 >= 体内神性」一条。
	//    安抚物做的是加快这一刻到来（+恢复速度、+理性上限）。
	Entities.ForEachPersonMutable(
		[this](FPersonHandle Handle, FPerson& Person)
		{
			if (!Person.bRogue)
			{
				return;
			}

			if (XWDivinity::CanRecoverFromRogue(Person))
			{
				XWDivinity::RecoverFromRogue(Person, RogueParams);
				LastLeakReport.Suppression.Recovered.Add(Handle);
			}
		});

	// --- ⚠️⚠️ M8.5：**大规模失控**进编年史（2026-09-08 用户定：④ 甲）---
	//
	//   ⭐ 阈值：**一座城同一回合 ≥ N 人新失控**（⏳ N=3 占位）。
	//
	//   ⚠️⚠️ 不能每次失控都记 —— ⭐ 长跑里失控者暴走 600 回合发生 180 次，
	//      ⭐⭐ 每次都记就成了**流水账**，而那正是用户点名"不记"的那一类。
	//   ⭐ 所以只记「一座城同时疯了一片」这种**看得出来的事**。
	{
		TMap<FCityHandle, int32> ByCity;
		for (FPersonHandle Handle : LastLeakReport.RogueByChain)
		{
			if (const FCityHandle City = Cities.GetCityOf(Handle); City.IsSet())
			{
				ByCity.FindOrAdd(City)++;
			}
		}

		// ⚠️ 按城市槽位顺序 —— ⭐ 确定性
		TArray<FCityHandle> All;
		Cities.GetAllCities(All);
		for (FCityHandle Handle : All)
		{
			// ⚠️⚠️ **每座城都要过一遍**，⭐ 包括这回合一个人都没疯的 ——
			//    ⭐⭐ 因为「掉到阈值下 = 这一轮结束」这个出口就在
			//       `ShouldNoteMassRogue` 里面（M8.5-6，② 甲）。
			//    ⚠️ 只遍历 `ByCity` 的话，一座城从 4 人直接归零就**永远清不掉峰值**，
			//       ⭐ 于是它下一次暴发再也记不进编年史 —— ⚠️ 而且不报错。
			const int32* Found = ByCity.Find(Handle);
			const int32 Count = Found ? *Found : 0;

			int32 PrevPeak = 0;
			if (!XWChronicle::ShouldNoteMassRogue(
					MassRoguePeaks, Handle, Count, MassRogueThreshold, PrevPeak))
			{
				continue;
			}

			const FCity* City = Cities.Find(Handle);
			if (!City) { continue; }

			FChronicleEntry Entry;
			Entry.Kind = EChronicleKind::MassRogue;
			Entry.City = Handle;
			Entry.SubjectName = City->Name;
			Entry.Civ = City->Civilization;
			Entry.Count = Count;
			// ⭐ 上一次的峰值 —— ⚠️ 首发是 0，⭐⭐ 显示层据此分「首发 / 恶化」两句
			Entry.Amount = (float)PrevPeak;
			XWChronicle::Note(*this, MoveTemp(Entry));
		}
	}
}

void FXWWorld::OnTurnBegin(int32 Turn, ETurnPhase Phase)
{
	// 恢复所有人的移动力
	Entities.ForEachPersonMutable(
		[](FPersonHandle, FPerson& Person)
		{
			Person.MovementLeft = Person.MaxMovement;
		});

	// 回合开始统一刷新一次视野。
	// 移动时也会即时刷新，这里是兜底 —— 地形被改变、有人死亡等
	// 不经过移动接口的变化，靠这一次收拢。
	RefreshAllKnowledge();
}

// ---------------------------------------------------------------------------
// 国库
// ---------------------------------------------------------------------------

void FXWWorld::TickTreasuries()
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
		EYieldType::Gold, EYieldType::Faith, EYieldType::Divinity };

	TArray<FCivilizationHandle> Civs;
	Entities.GetAllCivilizations(Civs);

	for (FCivilizationHandle CivHandle : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(CivHandle);
		if (!Civ)
		{
			continue;
		}

		const FYields CivYields = ComputeCivilizationYields(CivHandle);

		for (EYieldType Yield : TreasuryYields)
		{
			float Amount = CivYields.Get(Yield);

			// --- ⭐⭐ **神性从对应的那位神身上扣**（M6.3-2c，2026-09-04 用户定）---
			//
			//   > 「点神性从神那里扣，**现在就用这个设定，不要等 M6.7**。」
			//
			//   ⚠️⚠️ 这一条把神性从「每回合凭空长出来」变成了**有限资源**。
			//      ⭐ 神性回廊的定位本来就写着：
			//         「信仰（人→神）→ 神性回廊 → 神性（神→人）」——
			//         ⭐ 它是一台**转换装置**，不是产出装置。
			//
			//   ⭐ 三个后果（用户已确认全部成立）：
			//     1. 引神性下来 = 神身上就少了
			//     2. ⭐ 于是这同时抬高了神的清醒度（理性/神性）——
			//        与造神迹建筑是**同一条因果**
			//     3. ⚠️⚠️ **神散空了，这个文明的神性收入就断了** ——
			//        而那恰好是它快成古神的时候。
			//        ⏳ 用户：「信仰不能换神性了，需要其他途径获取」——
			//        ⭐ 其他途径**后期设计**，在那之前空了就是真的空了。
			if (Yield == EYieldType::Divinity && Amount > 0.0f)
			{
				FGod* God = Gods.Find(FindGodOf(CivHandle));

				// ⚠️ 神给不出这么多，就只进得了这么多 —— ⭐ 不透支
				const float Drawn = God ? FMath::Min(Amount, God->Divinity) : 0.0f;
				if (God) { God->Divinity -= Drawn; }

				Amount = Drawn;
			}

			Civ->Treasury.Values[(int32)Yield] += Amount;
		}

		// --- ⭐ 战略资源存量（L0-4 的存量积累制，M5.1）---
		//
		// ⚠️ 只算**城市领土内**的地块 —— 地图上有一块铁不等于你能用。
		// ⏳ 文明6 里还要改良才算接入，那一条等 M5.2。
		{
			TArray<FCityHandle> OwnedCities;
			Cities.GetCitiesOf(CivHandle, OwnedCities);

			for (FCityHandle CityHandle : OwnedCities)
			{
				const FCity* CityData = Cities.Find(CityHandle);
				if (!CityData) { continue; }

				for (int32 TileIndex : CityData->OwnedTiles)
				{
					const FTile& Tile = GetMap().GetTile(TileIndex);
					if (!Tile.Resource.IsValid()) { continue; }

					const FResourceDefinition* Res = XWResources::Find(Tile.Resource);
					if (!Res || Res->StockpilePerTurn <= 0.0f) { continue; }

					// ⭐ 文明6：战略资源**改良之后才开始进存量**。
					// ⚠️ 地图上有一块铁 ≠ 你能用它 —— 得先派人去建矿山。
					const FImprovementDef* Imp = Tile.Improvement.IsValid()
						? XWImprovements::Find(Tile.Improvement) : nullptr;
					if (!Imp || !Imp->Improves(Res->Name)) { continue; }

					Civ->StrategicStockpile.FindOrAdd(Res->Name)
						+= Res->StockpilePerTurn;
				}
			}
		}

		// --- ⭐ 三棵树的研究（M4）---
		TickResearch(CivHandle, CivYields);

		// --- ⭐ 维护费（L3-2）---
		//
		// ⚠️ 金币耗尽时强制拆建筑。经济压力是真实约束，
		//    也是玩家介入的杠杆 —— **搞垮敌国的经济**。
		float Maintenance = 0.0f;
		TArray<FCityHandle> CivCities;
		Cities.GetCitiesOf(CivHandle, CivCities);
		for (FCityHandle City : CivCities)
		{
			Maintenance += Districts.GetCityGoldMaintenance(City);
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
		//      ⭐ 一个天使之王抵六百个凡人。
		//      ⏳ 与 L3-2 那次事故（金币归零 → 建筑被逐个拆光）在同一条线上。
		//   ⭐ **征兵制**（政策卡）在这里减免：每个人每回合 −N 金币。
		//      ⚠️ 减不到负数 —— ⭐ 一张卡不该让养兵变成**赚钱**。
		{
			const float Relief = XWPolicy::SumEffect(
				Civ->Policies, EPolicyEffectType::UnitUpkeepReduction);

			for (FPersonHandle PersonHandle : Civ->People)   // ⚠️ 按名单顺序 —— 确定性
			{
				if (const FPerson* Person = Entities.FindPerson(PersonHandle))
				{
					Maintenance += FMath::Max(0.0f,
						XWCombat::GetUpkeepFor(*Person, CombatParams) - Relief);
				}
			}
		}

		Civ->Treasury.Values[(int32)EYieldType::Gold] -= Maintenance;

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
		if (Civ->Treasury.Get(EYieldType::Gold) < 0.0f)
		{
			// ⚠️ 只记一次「第一次欠债」，⭐ 免得每回合刷屏
			if (!Civ->bInGoldDebt)
			{
				Civ->bInGoldDebt = true;
				UE_LOG(LogTemp, Log,
					TEXT("[XW] ⚠️ 文明「%s」开始**欠债**（国库 %.1f 金币）—— "
						 "⭐ 强拆已关闭，楼不会再消失，⏳ 但也还不上了。"),
					*Civ->Name, Civ->Treasury.Get(EYieldType::Gold));
			}
		}
		else
		{
			Civ->bInGoldDebt = false;
		}
	}
}

void FXWWorld::GrantCityCenterAndPalace(FCityHandle City)
{
	const FCity* CityData = Cities.Find(City);
	if (!CityData)
	{
		return;
	}

	// ⚠️ 城市中心此前是**隐式**的：产出直接算在城市头上，
	//    地图上并没有一个 FDistrict。但建筑必须挂在区域上，
	//    宫殿又是一栋真实的建筑，所以城市中心得成为一个真的区域。
	//
	// ⚠️ 它不占人口名额（IsSpecialtyDistrict 里就没有它）。
	FDistrict Center;
	Center.Type = EDistrictType::CityCenter;
	Center.Track = EBuildTrack::Normal;
	Center.TileIndex = CityData->CenterTile;
	Center.City = City;

	const FDistrictHandle CenterHandle = Districts.AddPrebuiltDistrict(MoveTemp(Center));
	if (!CenterHandle.IsSet())
	{
		return;
	}

	// ⭐⭐ 首都自动获得宫殿（2026-08-31 用户定：「建城应该也直接有一个首都的宫殿」）。
	//    宫殿带安抚物格子 —— 放进去的安抚物直接提供神性载量。
	if (CityData->bIsCapital)
	{
		Districts.AddBuilding(CenterHandle, TEXT("Palace"));
	}
}

// ---------------------------------------------------------------------------
// 三棵树的研究
// ---------------------------------------------------------------------------

void FXWWorld::TickResearch(FCivilizationHandle CivHandle, const FYields& CivYields)
{
	FCivilization* Civ = Entities.FindCivilization(CivHandle);
	if (!Civ)
	{
		return;
	}

	const FProgressTreeSet& Trees = GetTrees();

	// ⚠️ 按枚举顺序遍历三棵树，不按哈希 —— 保证可复现
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		const EProgressTree Tree = (EProgressTree)TreeIndex;

		// --- 没在研究就自动挑一个 ---
		//
		// ⏳ AI 真正的选择逻辑在 M8（效用评估）。这里只是个确定性的默认，
		//    否则三棵树会一直空着，整个系统在长跑里等于不存在。
		if (Civ->Progress.GetCurrentResearch(Tree).IsNone())
		{
			const FName Next = XWProgress::PickNextResearch(Tree, Civ->Progress, Trees);
			if (!Next.IsNone())
			{
				XWProgress::SetResearch(Next, Civ->Progress, Trees);
			}
		}

		// --- 算这一回合有多少燃料 ---
		float Fuel = 0.0f;

		if (IsTreeFuelStored(Tree))
		{
			// ⭐ 信仰是存储型的：从**国库**里支取一部分。
			//    ⚠️ 剩下的留着买神迹建筑、激活失效建筑、换神学信条 ——
			//       这是一个真实的战略取舍，推树快则建得慢。
			const EYieldType FuelYield = GetTreeFuel(Tree);
			const float Available = Civ->Treasury.Get(FuelYield);
			const float Income = CivYields.Get(FuelYield);

			Fuel = FMath::Min(Available,
				Income * FMath::Clamp(ProgressParams.TheologyFaithShare, 0.0f, 1.0f));
		}
		else
		{
			// 科技与文化**不存储**，每回合的产出直接就是燃料
			Fuel = CivYields.Get(GetTreeFuel(Tree));
		}

		if (Fuel <= 0.0f)
		{
			continue;
		}

		// ⭐⭐ 神权政治：**同样的信仰在神学树上推得更远**（2026-09-11）。
		//
		// ⚠️ 文明6 的原文是「用信仰购买便宜 15%」—— ⭐ 而本作的信仰购买不可达，
		//    信仰**唯一的出口就是这条燃料**，所以「信仰更经花」落在这里。
		//
		// ⚠️⚠️ 放大的是**投进树里的量**，⭐ 而国库扣的是**没放大前**的那一份 ——
		//    倍率要是同时作用在两侧，就成了"白送信仰"，那是另一回事。
		const float Multiplier = 1.0f + 0.01f * XWPolicy::SumEffect(
			Civ->Policies, EPolicyEffectType::TheologyFuelPercent);

		FName Completed;
		const float Spent = XWProgress::InvestFuel(
			Tree, Fuel * Multiplier, Civ->Progress, Trees, ProgressParams, Completed,
			GetWorldEra());

		// 存储型燃料要真的从国库扣掉
		if (IsTreeFuelStored(Tree) && Spent > 0.0f)
		{
			Civ = Entities.FindCivilization(CivHandle);
			// ⚠️ 除回倍率 —— ⭐ 树只吃掉一部分时，真正花掉的信仰也只有那一部分
			Civ->Treasury.Values[(int32)GetTreeFuel(Tree)] -=
				Spent / FMath::Max(KINDA_SMALL_NUMBER, Multiplier);
		}

		if (!Completed.IsNone())
		{
			LastResearchReport.Completed.Add(Completed);

			// ⭐ 研完一项就攒一次免费换卡（文明6 的规则；⚠️ 只有市政与神学给）
			XWPolicy::GrantFreeSwapForCompletedNode(Tree, Civ->Policies);
		}
	}

	// --- ⭐ 尤里卡 / 鼓舞的判定 ---
	//
	// ⚠️ 放在投燃料**之后**：这一回合刚建好的区域应当立刻算数，
	//    否则玩家会觉得"我明明建了却没触发"，而差的只是一个回合。
	{
		TArray<FName> NewlyAchieved;
		Civ = Entities.FindCivilization(CivHandle);
		XWBoost::DetectAchieved(CivHandle, *this, Civ->Progress, Trees, NewlyAchieved);
		LastResearchReport.NewBoosts.Append(NewlyAchieved);
	}

	// --- ⭐ 政体与政策卡（M4.5）---
	//
	// ⚠️ 放在研究**之后**：这一回合刚研完的节点，其解锁的政体与卡
	//    应当立刻可用 —— 与尤里卡放在投燃料之后是同一个理由。
	{
		Civ = Entities.FindCivilization(CivHandle);

		// ⏳ AI 现在只会"挑插槽最多的政体"。真正的取舍在 M8。
		const FName Wanted = XWPolicy::PickBestGovernment(Civ->Progress, Trees);
		if (!Wanted.IsNone() && Wanted != Civ->Policies.Government)
		{
			XWPolicy::AdoptGovernment(Wanted, Civ->Policies, Civ->Progress,
				Trees, PolicyParams);
			LastResearchReport.GovernmentChanged.Add(CivHandle);
		}

		// ⭐ 神学树推进会开出新的信条位 —— 与政体无关，所以每回合都要重算
		XWPolicy::RebuildSlots(Civ->Policies, Civ->Progress, Trees, PolicyParams);

		// ⚠️⚠️ **古典共和的「冻结理性换神性载量」整块已删**（2026-09-21）。
		//
		//   ⭐ 它冻结理性买到的东西是**神性载量**，而载量这个概念已整个删除。
		//   ⚠️ `FPolicyState::FrozenReason` 这一栏**保留**在守恒账本里 ——
		//      ⭐ 它是通用机制（政策向犹格借理性），⏳ 只是眼下没有任何政策在用。

		// ⭐⭐ AI 自己填空位。玩家只能通过 Influence 的权重影响它（原则 7）
		LastResearchReport.CardsSlotted +=
			XWPolicy::AutoFillSlots(Civ->Policies, Civ->Progress, Trees);
	}

	// --- ⭐ 时代由三棵树综合推进，且可逆 ---
	Civ = Entities.FindCivilization(CivHandle);
	if (XWProgress::RecomputeEra(Civ->Progress, Trees, ProgressParams))
	{
		LastResearchReport.EraChanged.Add(CivHandle);
	}
}

/**
 * ⭐ 采集冷却每回合减一（M5.1）。
 *
 * ⚠️ 归零的要**从表里删掉**而不是留个 0 —— 否则这张表会随着游戏进行
 *    只增不减，几百回合后变成一张几千项的死表。
 */
void FXWWorld::TickGatherCooldowns()
{
	if (GatherCooldowns.Num() == 0)
	{
		return;
	}

	TArray<int32> Expired;
	for (TPair<int32, int32>& Pair : GatherCooldowns)
	{
		--Pair.Value;
		if (Pair.Value <= 0)
		{
			Expired.Add(Pair.Key);
		}
	}

	for (int32 TileIndex : Expired)
	{
		GatherCooldowns.Remove(TileIndex);
	}
}

/**
 * ⭐⭐ 地块变了 → 把它和它的邻居的魅力度标脏（M5.4）。
 *
 * ⚠️ 必须连**邻居**一起标：魅力度算的是"周围有什么"，
 *    只标自己的话，建一座矿山**不会让周围变难看** ——
 *    而那恰恰是这条规则的全部意义。
 */
void FXWWorld::MarkAppealDirtyAround(int32 TileIndex)
{
	if (!GetGrid().IsValidIndex(TileIndex))
	{
		return;
	}

	DirtyAppealTiles.Add(TileIndex);

	TArray<int32> Neighbors;
	GetGrid().GetNeighbors(TileIndex, Neighbors);
	for (int32 NeighborIndex : Neighbors)
	{
		DirtyAppealTiles.Add(NeighborIndex);
	}
}

void FXWWorld::OnTileChangedForAppeal(int32 TileIndex, ETileChangeFlags Changes)
{
	// ⚠️ 只关心会影响魅力的那几类。
	//    ⭐ 订阅全部的话，改个归属、铺条路都会把一大片标脏，
	//       增量缓存就退化成了每回合全量。
	static const ETileChangeFlags Relevant =
		ETileChangeFlags::Feature | ETileChangeFlags::Terrain
		| ETileChangeFlags::Elevation | ETileChangeFlags::Improvement;

	if (EnumHasAnyFlags(Changes, Relevant))
	{
		MarkAppealDirtyAround(TileIndex);
	}
}

const FAppearance& FXWWorld::GetOrRollAppearance(FPersonHandle Person)
{
	if (const FAppearance* Found = Appearances.Find(Person))
	{
		return *Found;
	}

	// ⭐⭐ 用「世界种子 + 人的句柄」播种 —— ⚠️ **不要用主模拟流**：
	//    那会让"谁先被显示"改变后续所有随机数，⭐ 而外观是表现层触发的，
	//    ⚠️⚠️ 于是"看了一眼某个人"就会改变整局游戏的走向。
	const int32 Seed = HashCombine(
		GetTypeHash(SimulationStream.GetInitialSeed()), GetTypeHash(Person));

	FRandomStream Stream(Seed);

	// ⚠️⚠️ 性别要**按这个人真实的性别**传 —— ⭐ 否则女性会长胡子。
	//    ⚠️ 查不到人时退回男性：⭐ 那是"这个句柄已经失效"的情况，
	//       此处不该因此崩，但外观本身也就无所谓了。
	const FPerson* Who = Entities.FindPerson(Person);
	const EGender Gender = Who ? Who->Gender : EGender::Male;

	return Appearances.Add(Person, XWAppearance::Roll(Stream, Gender));
}
