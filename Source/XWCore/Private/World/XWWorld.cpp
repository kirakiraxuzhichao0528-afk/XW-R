// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "World/GodKingdom.h"

#include "World/BuildingTiles.h"
#include "World/Relocation.h"
#include "World/Era.h"
#include "World/Abyss.h"
#include "Entity/SequenceTable.h"

#include "Core/XWDiag.h"
#include "World/Errands.h"
#include "World/Entry.h"
#include "World/Experience.h"
#include "World/PersonaTags.h"
#include "World/Interests.h"
#include "World/Domains.h"
#include "World/Family.h"
#include "World/Gaze.h"
#include "World/Stances.h"
#include "World/CombatStats.h"
#include "World/BattleState.h"
#include "World/Bonds.h"
#include "World/YogStart.h"
#include "World/MoveOrders.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"

#include "World/CityDefense.h"

#include "Core/XWParams.h"

#include "Algo/StableSort.h"

#include "Entity/PersonTemplate.h"
#include "Entity/PersonFactory.h"
#include "World/AppeasementTypes.h"
#include "MapGen/MapGenContext.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "Entity/GodTypes.h"
#include "World/DivineState.h"
#include "World/Loyalty.h"
#include "World/Modifiers.h"
#include "World/BuildingPosts.h"
#include "World/Pantheon.h"
#include "World/Governor.h"
#include "World/Projects.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/Equipping.h"
#include "World/Wonders.h"
#include "World/TradeRoutes.h"
#include "World/Regime.h"
#include "World/Offices.h"
#include "World/Institutions.h"
#include "World/Policies.h"
#include "World/Factions.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Assassination.h"
#include "World/CityPlans.h"
#include "Entity/BuildingTypes.h"
#include "World/ResourceTypes.h"
#include "Progress/ProgressTree.h"
#include "Core/XWText.h"
#include "World/YogAbilities.h"
#include "World/HomeTerrain.h"

FXWWorld::FXWWorld()
{
	// 规则数值从 `Params.csv` 拷一份（ER-6-10D D-6）；之后测试 / 命令改的是世界自己这一份
	MovementParams = XWParams::Get<FMovementCostParams>();
	VisionParams = XWParams::Get<FVisionParams>();
	CityParams = XWParams::Get<FCityFoundingParams>();
	BorderParams = XWParams::Get<FBorderParams>();
	GrowthParams = XWParams::Get<FCityGrowthParams>();
	DistrictParams = XWParams::Get<FDistrictParams>();
	UnitActionParams = XWParams::Get<FUnitActionParams>();
	RegimeParams = XWParams::Get<FRegimeParams>();
	TradeParams = XWParams::Get<FTradeParams>();
	WonderParams = XWParams::Get<FWonderParams>();
	SkillResearchParams = XWParams::Get<FSkillResearchParams>();
	EquipmentParams = XWParams::Get<FEquipmentParams>();
	CraftingParams = XWParams::Get<FCraftingParams>();
	PromotionParams = XWParams::Get<FPromotionParams>();
	LandmarkParams = XWParams::Get<FLandmarkParams>();
	DiplomacyParams = XWParams::Get<FDiplomacyParams>();
	PersonMovementParams = XWParams::Get<FPersonMovementParams>();
	AIParams = XWParams::Get<FAIParams>();
	ExperienceParams = XWParams::Get<FExperienceParams>();
	AgingParams = XWParams::Get<FAgingParams>();
	YogStartParams = XWParams::Get<FYogStartParams>();
	LoyaltyParams = XWParams::Get<FLoyaltyParams>();
	SerenityParams = XWParams::Get<FSerenityParams>();
	CivBirthParams = XWParams::Get<FCivBirthParams>();
	CombatParams = XWParams::Get<FCombatParams>();
	MonsterParams = XWParams::Get<FMonsterParams>();
	FaithParams = XWParams::Get<FFaithParams>();

	BindTurnHooks();
}

void FXWWorld::Reset()
{
	GenResult = FWorldGenResult();
	TradeRoutes.Reset();
	Errands.Walks.Reset();
	PendingBargains.Reset();
	Network.Reset();
	AIRecords = FWorldAIRecords();   // 规则兜底的决策记录与个人目标的记账（L8c3、L8c4）
	PenetrationLedger.Reset();
	Entities.Reset();
	Cities.Reset();
	Districts.Reset();
	Gods.Reset();
	YogBarrier.Reset();   // ⭐ 屏障重新立起来（M6.6-R）
	Adam = FPersonHandle();   // ⭐ 亚当只在真开局才有（M6.6-R）
	AdamState = FWorldAdam();   // 2.0 落地 B1-8
	Nyarlathotep = FNyarlathotepState();   // 2.0 落地 B1-10
	LastCityFoundedTurn = -1000;   // ⭐ AI 建城的冷却（M6.8）
	BattleZones.Reset();
	bAdvancingBattleZones = false;
	MonsterNests.Reset();
	NextNestTurn = INDEX_NONE;
	Effects.Reset();
	Items.Reset();
	XWItems::TouchPlacement();   // 按城库存的缓存作废（2.0 落地 B10）
	TurnManager.Reset();
	Occupancy.Reset();
	Knowledge.Reset();
	ReasonPool.Initialize(XWParams::Get<FReasonPoolParams>().Total);
	WorldSeed = 0;
	ReseedRandom(0);
}

void FXWWorld::ReseedRandom(int32 Turn)
{
	for (int32 P = 0; P < (int32)EXWRandom::Num; ++P)
	{
		RandomStreams[P].Initialize(XWRandom::Seed(WorldSeed, (uint32)P, (uint32)Turn));
	}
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
			TEXT("[XW] World generation validation failed: %s"), *GenCheck.Reason);
		return;
	}

	// ⭐⭐ 订阅地块变更，维护魅力度的增量失效（M5.4）。
	//
	// ⚠️⚠️ **必须在这里绑，不能在 BindTurnHooks 里**：
	//    Reset() 会整个换掉 GenResult（连同里面的 FWorldMap），
	//    委托跟着一起没了；而 bHooksBound 已经是 true，重绑会被跳过。
	//    ⭐ 症状是"建了矿山却没有任何格子被标脏" —— 不报错，只是不生效。
	GenResult.Map.OnTileChanged().AddRaw(this, &FXWWorld::OnTileChangedForAdjacency);

	const FHexGrid& Grid = GetGrid();
	const int32 Width = Grid.GetWidth();
	const int32 Height = Grid.GetHeight();

	// 结算用的随机流与地图种子挂钩，保证整局可复现
	WorldSeed = Context.GetParams().Seed ^ 0x5EED5EED;
	ReseedRandom(0);
	XWStoryEngine::Reset(*this, Context.GetParams().Seed);   // 碎片剧情：清空，随机流按地图种子定（A-3f1）
	ReasonPool.Initialize(XWParams::Get<FReasonPoolParams>().Total);

	// 每个起始点建一个文明，并在附近放几个人
	FRandomStream Stream(Context.GetParams().Seed);

	for (int32 CivIndex = 0; CivIndex < GenResult.StartPositions.Num(); ++CivIndex)
	{
		const int32 StartTile = GenResult.StartPositions[CivIndex];

		FCivilization Civ;
		Civ.Name = XWText::Fmt(TEXT("Name.DefaultCiv"), TEXT("Index"), XWText::Int(CivIndex + 1));
		Civ.StartTile = StartTile;

		const FCivilizationHandle CivHandle = Entities.AddCivilization(MoveTemp(Civ));
		XWHoldings::Set(*this, FHolder::Treasury(CivHandle), EYieldType::Gold, InitialTreasuryGold, TEXT("Start"));
		Knowledge.InitializeCivilization(CivHandle, Width, Height);

		// 在起始点周围找可站的格子放人：由内向外一圈圈找，前两圈顺序不变；山湖多、两圈放不下时再往外，最远 8 圈（L9c 地图 M2 起场景小图上出生点会挤在小块陆地上）
		TArray<int32> Spiral;
		Grid.GetSpiral(StartTile, 8, Spiral);

		int32 Placed = 0;
		for (int32 TileIndex : Spiral)
		{
			if (Placed >= PeoplePerCivilization)
			{
				break;
			}
			if (!XWMovement::IsStandable(GetMap(), TileIndex, MovementParams))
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
			TEXT("[XW] World generation validation failed: %s"), *GenCheck.Reason);
		return;
	}

	// ⚠️ 与直开局同一个理由：Reset 换掉了 GenResult，委托要重新绑
	GenResult.Map.OnTileChanged().AddRaw(this, &FXWWorld::OnTileChangedForAdjacency);

	WorldSeed = Context.GetParams().Seed ^ 0x5EED5EED;
	ReseedRandom(0);
	XWStoryEngine::Reset(*this, Context.GetParams().Seed);   // 碎片剧情：清空，随机流按地图种子定（A-3f1）
	ReasonPool.Initialize(XWParams::Get<FReasonPoolParams>().Total);

	// ⭐⭐ 造神谱 —— ⚠️ **不绑任何文明**（开局本来就没有文明）。
	//    ⭐ 于是所有神都在场外，只有犹格在场。
	CreatePantheon(/*bBindToCivilizations*/ false);

	// 犹格不投呓语圈（玩家介入 A-2b，2026-10-08 用户定）：犹格文明只能由玩家操控，只从开局玩家选首都来（A-4），
	// 世界里不会有人因为听犹格的呓语去建犹格文明；无头长跑里因此没有犹格文明。犹格这位神照旧在（清醒度、理性池、响动）

	// --- 亚当：囚在树根，两位看护者（2.0 落地 B1-8，`SpawnAdam`）---
	SpawnAdam();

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
		if (XWMovement::IsStandable(GetMap(), TileIndex, MovementParams))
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
		if (XWText::IsTextOf(AdamNameKey, Character.Name))   // 出生池的名字是捏人时的语言，任一语言的「亚当」都认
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
		TEXT("[XW] Birth pool filled with %d people | authored Adam: %s"),
		BirthPool.Num(),
		AuthoredAdam.IsSet() ? TEXT("yes") : TEXT("no (rolled at start)"));

	if (ExtraAdams > 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] The list has %d extra \"%s\"; dropped, only the first is used."),
			ExtraAdams, *XWText::Str(AdamNameKey));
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
					TEXT("[XW] All %d people of the birth pool are born; random generation from now on."),
					BirthPool.Num());
			}
			else
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[XW] The birth pool is empty (no list loaded); everyone Adam places is rolled at random."));
			}
		}
		return false;
	}

	const FAuthoredCharacter& Authored = BirthPool[BirthPoolCursor++];

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
	OutPerson = Authored.ToPerson(Template.AttributeBase, Template.MortalMovement);
	OutPerson.BoundReason = XWPersonTemplates::RollMortalDivinity(GetRandom(EXWRandom::Birth));
	OutAppearance = Authored.Appearance;

	return true;
}

/** 造亚当（2.0 落地 B1-8；原来写在 `InitializeNewGame` 里，挪出来给场景也能调） */
void FXWWorld::SpawnAdam()
{
	if (Entities.FindPerson(Adam)) { return; }
	// --- ⭐⭐ 亚当 ---
	//
	//   世界观文档 四：犹格介入造物主与黑山羊的交合，促成了
	//   **准神·亚当（黑山羊特质）**的降生；⭐ 人类是亚当分化理性生的。
	//
	//   ⚠️ 他**不属于任何文明** —— 开局根本没有文明。
	//   ⏳ 途径用占位 `Path.Shub`（用户定：莎布本体之后再设计）。
	{
		// 囚笼 = 理性之树投影正中那一格（2.0 落地 B1-8；原深海海底，用户 2026-09-19 定的那版换掉了）
		const int32 Site = XWAdam::FindTreeRootTile(*this);
		if (Site == INDEX_NONE)
		{
			// ⚠️ 用 Error：⭐ 一张没有深海的地图是生成器出了问题，
			//    而"亚当没落地"的症状是**一局里永远不会有人类**。
			UE_LOG(LogTemp, Error,
				TEXT("[XW] World start: no tree root tile; Adam has no prison and was not born."));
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
			FPerson AdamPerson = XWPersonTemplates::RollDefault(GetRandom(EXWRandom::Birth));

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
					TEXT("[XW] Adam uses the authored entry: reason capacity %.0f | growth %.2f/%.2f/%.2f/%.2f"),
					AdamPerson.ReasonCapacity,
					AdamPerson.Attributes.Growth[0], AdamPerson.Attributes.Growth[1],
					AdamPerson.Attributes.Growth[2], AdamPerson.Attributes.Growth[3]);
			}

			AdamPerson.Name = XWText::Str(AdamNameKey);
			AdamPerson.Rank = ESequenceRank::QuasiGod;
			AdamPerson.BoundReason = GetDivinityThreshold(ESequenceRank::QuasiGod);   // 准神的神性（救主角时从这里出，B1-8）
			AdamPerson.DivinityCap = AdamPerson.BoundReason;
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

				// 把坐标打出来：验证「他到底在不在」靠这一行
				UE_LOG(LogTemp, Display,
					TEXT("[XW] Adam born in the prison at the tree root: tile %d (%d, %d), movement 0."),
					Site, Site % GetGrid().GetWidth(), Site / GetGrid().GetWidth());
			}
		}
	}

	XWAdam::SeedGuardians(*this);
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
		//   ⭐⭐ 2026-09-20 起途径表里**真的有** `Path.Yog` 了（犹格·索托斯），
		//      ⚠️⚠️ 所以这个挡现在是**唯一**挡住第二个犹格的东西，
		//      ⭐ 并且它**每局都会真的走到** —— 不是一条预防性的死分支。
		if (Pathway.Id == TEXT("Path.Yog"))
		{
			continue;
		}
		if (Pathway.bNoGod) { continue; }   // 表里标了不生成神的途径（2.0 落地 B1-1）

		FGod God;
		God.Name = Pathway.GodName;
		God.Pathway = Pathway.Id;
		God.State = EGodState::Outer;   // ⏳ 开局都还是旧日

			// 真开局：六位旧日开局就在天上（两层屏障之间，2.0 落地 B1-11，世界构造第五节）；直开局一律从场外起步，下面绑定时才把几位拉上天
		God.Presence = EGodPresence::Star;   // 旧日都在天上（直开局也一样；旧的「从场外逼近」B9-4 删了）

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
		// ⭐⭐⭐ **2026-09-20 起逐神取值**（🔗 旧 H-54）——
		//    ⚠️⚠️ 原先八位神共用一个 `InitialGodDivinity = 1000`，
		//    ⭐ 而准神的持有上限是 **2800** ——
		//       **神比准神还弱**，而且是静默的。
		//    ⭐⭐ 现在走内容表：弱 6000 / 中 6300 / 强 6600，
		//       ⚠️ 极差只有 1.10（用户定「外神应该是差不多的区间」）。
		God.Divinity = XWPantheonContent::GetGodDivinity(Pathway.Id);
		God.BaseCap = God.Divinity;   // 出生上限（L5a-2）

		// ⭐⭐ 四维（🔗 旧 H-54）—— ⚠️ 在这之前 `FGod` **根本没有这个字段**，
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
		Yog.Name = XWText::Str(TEXT("God.Yog.God"));
		Yog.Pathway = TEXT("Path.Yog");
		Yog.State = EGodState::Elder;   // ⭐ 玩家的神是能对话的
		Yog.Presence = EGodPresence::Star;

		// ⭐⭐⭐ **犹格是三柱神**（2026-09-20 用户定）——
		//    ⚠️ 神性 9000，⭐ 比外神中档 6300 高 **1.43 倍**：
		//       高一档，但**同一量级** —— 用户原话「比他们高但是也差不多」。
		Yog.Divinity = XWPantheonContent::GetGodDivinity(Yog.Pathway);
		Yog.BaseCap = Yog.Divinity;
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
		//   ⚠️⚠️ 犹格有没有理智看他的理性到没到理智线（`IsLucid`，2026-11-07 起），
		//      所以这一栏必须真的等于池子，不能留在 0。
		//
		//   ⭐⭐ 做法是让这一栏**真的等于池子** ——
		//      `SyncPlayerGodReason()` 每回合同步。
		//      ⚠️ 不会双重记账：`FReasonPool::Audit` 本来就跳过犹格。
		Yog.bIsPlayerGod = true;
		Gods.AddGod(MoveTemp(Yog));
	}

	// 外层外的外神（2.0 落地 B9-3，`OuterGodsBeyond.csv`）：开局在场外，不挂途径、不给信徒、理性不从池子取（不进池子）；
	// 神性 = 强度 × `OuterGods.DivinityPerStrength`；外层开口后按星空谱远近排队来（B9-4）
	TArray<FGodHandle> BeyondOuter;
	for (const FOuterGodDef& Def : XWOuterGods::GetBeyondDefs())
	{
		FGod God;
		FString Short = Def.Id.ToString();
		Short.RemoveFromStart(TEXT("Outer."));
		God.Name = XWText::Str(*FString::Printf(TEXT("OuterGods.%s.Name"), *Short));
		God.State = EGodState::Outer;
		God.Presence = EGodPresence::Beyond;
		God.Divinity = Def.Strength * XWParams::Get<FOuterArrivalParams>().DivinityPerStrength;
		God.BaseCap = God.Divinity;
		God.OuterId = Def.Id;
		God.OuterRound = 1;
		BeyondOuter.Add(Gods.AddGod(MoveTemp(God)));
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
	// 真开局：六位旧日开局就在天上（上面造的时候已是 Star），只摆位置、不绑信仰

	// ⭐ 摆星图。⚠️ 用模拟流 —— 同种子必出同一张
	XWPantheon::Layout(Gods, GetRandom(EXWRandom::Setup), PantheonParams);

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
		TArray<FGodHandle> Candidates = All;
		Candidates.Append(BeyondOuter);   // 外层外的外神也摆到星图之外（B9-3：离得近的先来）
		for (FGodHandle Handle : Candidates)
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
			const int32 Swap = GetRandom(EXWRandom::Setup).RandRange(0, Index);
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
				? GetRandom(EXWRandom::Setup).FRandRange(
					OuterGodParams.NearBandMinDistance,
					OuterGodParams.NearBandMaxDistance)
				: GetRandom(EXWRandom::Setup).FRandRange(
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
		TEXT("[XW] Pantheon ready: %d gods, %d in play (+Yog), %d outside."),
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
	// ER-6-11d d3-0（用户定）：所有城的市中心格都不能路过。终点放行——走进目的地城算进城、不算路过；
	//   战斗单位能不能停在那儿由 `CanStandAt` 另管（⚠️ 不能按「是不是商人」放行：派商人时先寻路，那时商路还没登记）
	Request.IsBlocked.BindLambda(
		[this, PersonHandle, bAvoidBlocked, GoalTile](int32 TileIndex)
		{
			if (TileIndex != GoalTile && IsCityCenter(TileIndex)) { return true; }
			if (!XWDiplomacy::MayEnterTerritory(*this, PersonHandle, TileIndex)) { return true; }   // 边界不让进（外交 w5），寻路一律绕开
			return bAvoidBlocked && !CanStandAt(PersonHandle, TileIndex);
		});

	// ⭐⭐ M7.4-R 配套：**非战斗人员不受控制区约束**。
	//
	//   ⚠️⚠️ 守军站到城市中心格上之后，每一座有守军的城都开始施加 ZoC ——
	//      ⭐ 于是**商人被困在外国城里出不来**（`XW.Trade.Route` 变红：
	//         第 7 回合到达，⚠️ 走了 40 回合没回到家，超时）。
	//   ⭐ 与「商人不被攻击」「商人不占格」是同一条原则：
	//      ⚠️ 他不是战斗单位，就不该受战斗单位的规则约束。
	//   🔗 L6 外交上线后三条豁免一并重做。
	if (XWBattleState::IsNonCombatant(*this, PersonHandle))
	{
		Request.IsInEnemyZoC.BindLambda([](int32) { return false; });
		return Pathfinder.FindPath(Request);
	}

	// 控制区按**敌对**判定（`XWPeople::AreHostile`，ER-6-11d d1-c）—— 自己人不构成阻挡
	Request.IsInEnemyZoC.BindLambda(
		[this, PersonHandle](int32 TileIndex)
		{
			const FPerson* Viewer = Entities.FindPerson(PersonHandle);
			return Viewer && XWMoveOrders::IsInHostileZoneOfControl(*this, TileIndex, *Viewer);   // 含哨堡（L2a-5b）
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
	XWMissionary::Interrupt(*this, PersonHandle, TEXT("Moved"));   // 传教中一动就打断（ER-6-11e b）
	if (XWAbyss::SweepIfAbyss(*this, PersonHandle)) { return true; }   // 走进吞舟渊：只卷走他一个，跟着的人留下（内容审核第 9 批）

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
				&& XWMovement::IsStandable(GetMap(), GoalTile, GetMovementParamsFor(PersonHandle))
				&& XWMovement::CanCrossTerrace(GetMap(), Person->TileIndex, GoalTile,
					GetMovementParamsFor(PersonHandle)))   // 2026-09-26：断崖不能硬跨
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
	// ⭐ 2026-09-26（6-d）：进水格耗尽本回合剩余移动力（寻路已保证水格只会是这一步的终点）
	if (XWMovement::StopsOnEnter(GetMap().GetTile(GoalTile), GetMovementParamsFor(PersonHandle)))   // 克苏鲁的人在海上不停（2.0 落地 B2-12）
	{
		Person->MovementLeft = 0.0f;
	}
	// 攀岩（L2a-3）：最后一步跨了断崖，同样耗尽（寻路已保证攀岩只会是这一步的终点）
	if (Path.Tiles.Num() >= 2 && XWMovement::IsClimbStep(GetMap(), Path.Tiles[Path.Tiles.Num() - 2], GoalTile, GetMovementParamsFor(PersonHandle)))
	{
		Person->MovementLeft = 0.0f;
	}
	// 控制区（文明6，ER-6-11d d1-c）：走进敌方控制区（含哨堡，L2a-5b），剩余移动力清零；非战斗人员（跑商的商人）不受
	if (!XWBattleState::IsNonCombatant(*this, PersonHandle)
		&& XWMoveOrders::IsInHostileZoneOfControl(*this, GoalTile, *Person))
	{
		Person->MovementLeft = 0.0f;
	}
	Occupancy.OnPersonMoved(PersonHandle, FromTile, GoalTile);

	// 移动后视野会变，立刻刷新这个文明的认知。
	// ⚠️ 只刷新它自己 —— 别的文明看不看得见他，取决于**它们**下次刷新时的视野，
	//    在这里顺手刷别人等于给了它们免费的即时情报。
	RefreshKnowledge(Person->Civilization);

	return true;
}

FMovementCostParams FXWWorld::GetBaseMovementParams() const
{
	FMovementCostParams Out = MovementParams;
	XWMovement::ApplyRoadEra(Out, (int32)XWEra::GetEra(*this));
	return Out;
}

FMovementCostParams FXWWorld::GetMovementParamsFor(FPersonHandle PersonHandle) const
{
	FMovementCostParams Out = GetBaseMovementParams();   // 路按世界时代（内容审核第 9 批）
	const FMovementCostParams Base = Out;

	// ⭐⭐ **天使长出翅膀就能飞**（M6.5，用户定：丙）——
	//    无视地形消耗 + 能跨水域。
	//    ⚠️ 这是 M6 唯一伸进 M1 移动层的地方。
	if (const FPerson* Person = Entities.FindPerson(PersonHandle))
	{
		Out.bFlying = (Person->Rank >= ESequenceRank::Angel);
		Out.bAbyssEnterable = !Person->IsMonster();   // 吞舟渊人走得进去、怪物不进（内容审核第 9 批）

		// --- 道路与桥：路的级跟世界时代（`GetBaseMovementParams`），本国的星（骑乘术）再往下减 ---
		if (const FCivilization* Civ = Entities.FindCivilization(Person->Civilization))
		{
			const FModifierTarget OfCiv = FModifierTarget::OfCiv(Person->Civilization);
			// 骑乘术叠在路的级上（用户 11-12 定乙）：进格不低于 0.1，桥不低于这一级的进格
			Out.RoadCost = FMath::Max(0.1f, XWModifiers::Apply(*this, OfCiv, TEXT("RoadCost"), Base.RoadCost));
			if (Out.bRoadBridge) { Out.RoadRiverCrossingCost = FMath::Max(Out.RoadCost, XWModifiers::Apply(*this, OfCiv, TEXT("RoadRiverCrossingCost"), Base.RoadRiverCrossingCost)); }

			// ⭐ 航海（星「航海」，能力 CoastalWading；2.0 落地 B2 起所有没结冰的水格都能走）
			Out.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"),
				Civ->Progress, GetTrees());
			// 攀岩（L2a-3 · 星「攀崖者」）
			Out.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, GetTrees());
		}

		// 学会下水（3d-6）：在船坞熟练到熟手的人没点亮也按航海走；从有船坞的城出发跑商路的商人也能
		if (!Out.bCoastalWading)
		{
			Out.bCoastalWading = XWInterests::IsAdept(*this, PersonHandle, TEXT("Craft.Seafaring"))
				|| TradeRoutes.ContainsByPredicate([this, PersonHandle](const FTradeRoute& R) { return R.Merchant == PersonHandle && Districts.CityHasBuildingTag(R.HomeCity, TEXT("WaterWork")); });
		}

		// 各神的地形特色（2.0 落地 B2-12）：偏爱的地形不减速；克苏鲁的海、哈斯塔的山放开（要在近海涉水之后填：克苏鲁看它）
		XWHomeTerrain::FillMovement(*this, Person->Civilization, Out);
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

FString FXWWorld::GetDistrictName(const FDistrict& District) const
{
	const FBuildingDef* Def = XWBuilding::Find(District.Building);
	return Def ? Def->DisplayName : District.Building.ToString();
}

FString FXWWorld::DescribeProduction(FCityHandle City, const FProductionItem& Item) const
{
	return Item.Describe();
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
	if (const FGod* Believed = Gods.Find(Person->MainGod))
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

bool FXWWorld::CanStandAt(FPersonHandle PersonHandle, int32 TileIndex) const
{
	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person || !GetGrid().IsValidIndex(TileIndex)) { return false; }

	// ⭐ 已经站在那儿了 —— ⚠️ 别把"原地不动"判成越界
	if (Person->IsOnMap() && Person->TileIndex == TileIndex) { return true; }

	// 边界不让进（外交 w5）：站在里面的由每回合结算传送出境
	if (!XWDiplomacy::MayEnterTerritory(*this, PersonHandle, TileIndex)) { return false; }

	// ⭐⭐ **守军编队与 1UPT 无关**（M7.4-R，2026-09-08 用户定）——
	//    ⚠️ 「每个编队三个人，但编队没有上限，可以把所有人都上上去」。
	// ⭐⭐ M7.4-R 配套：**非战斗人员不参与 1UPT** ——
	//    ⚠️⚠️ 守军站到中心格上之后，异文明的商人就再也走不进对方的城了
	//       （`XW.Trade.Route` / `XW.Trade.Penetration` 当场变红）——
	//    ⭐ 而「商人要走进对方城里」是贸易 / 情报 / 渗透三条线的前提。
	//    ⭐⭐ 与 M7.4 那条「商人不被攻击」的豁免是同一个思路：
	//       ⚠️ 他不是战斗单位，就不该参与战斗单位的占格规则。
	//    🔗 L6 外交上线后与那条豁免一并重做。
	if (XWBattleState::IsNonCombatant(*this, PersonHandle)) { return true; }

	// ER-6-11d d3-0（用户定）：所有城的市中心格都不能停（出城落在城周围一格）
	if (IsCityCenter(TileIndex)) { return false; }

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

		//   ⚠️⚠️ `MainGod` 必须**真的有** —— ⭐ 两个「什么都不信」的
		//      流浪者是**陌生人**，不是同道。
		//      ⚠️ 只比 `==` 的话，两个空句柄会相等，⭐ 陌生人就结成队了。
		const bool bSameFaith = !Person->Civilization.IsSet()
			&& !OtherPerson->Civilization.IsSet()
			&& Person->MainGod.IsSet()
			&& Person->MainGod == OtherPerson->MainGod;

		const bool bSameSide = bSameCiv || bSameFaith;

		// ⭐ 挡路的若是非战斗人员，⚠️ 他也不挡人
		if (XWBattleState::IsNonCombatant(*this, Other)) { continue; }

		if (!bSameSide) { return false; }

		// ⭐⭐ 同文明的**守军不占名额** —— ⚠️ 否则第 4 个守军就上不去了，
		//    而且一支路过的援军会被守军挤在城外。

		++SameSide;
	}

	// ⭐ 守军自己不受 3 人上限约束；⚠️ 普通编队仍然最多 3 个
	// ⚠️ 2026-09-26：「守军不占名额 / 不受上限」的例外随旧城防删除
	return SameSide < CombatParams.TileStackLimit;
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
// 出城 / 进城（2026-09-26）
// ---------------------------------------------------------------------------
//
//   人有两种形态：城中（市民名单里，不占格——干活、专家、守军、继承人选、人口都只看这里）
//   与城外（站在地图上，像文明6 的单位）。两边只走这两个函数换。

const TCHAR* GetCityPassResultName(ECityPassResult Result)
{
	switch (Result)
	{
	case ECityPassResult::Ok:            return XWText::Ptr(TEXT("Enum.ECityPassResult.Ok"));
	case ECityPassResult::NoPerson:      return XWText::Ptr(TEXT("Enum.ECityPassResult.NoPerson"));
	case ECityPassResult::Incapacitated: return XWText::Ptr(TEXT("Enum.ECityPassResult.Incapacitated"));
	case ECityPassResult::NotInCity:     return XWText::Ptr(TEXT("Enum.ECityPassResult.NotInCity"));
	case ECityPassResult::NotOnMap:      return XWText::Ptr(TEXT("Enum.ECityPassResult.NotOnMap"));
	case ECityPassResult::NotAtOwnCity:  return XWText::Ptr(TEXT("Enum.ECityPassResult.NotAtOwnCity"));
	case ECityPassResult::CenterFull:    return XWText::Ptr(TEXT("Enum.ECityPassResult.CenterFull"));
	case ECityPassResult::BadTile:       return XWText::Ptr(TEXT("Enum.ECityPassResult.BadTile"));
	default:                             return XWText::Ptr(TEXT("Enum.ECityPassResult.Default"));
	}
}

FPersonHandle FXWWorld::GetKingOf(FCivilizationHandle Civ) const
{
	return XWGovernor::GetMonarch(*this, Civ);
}

FPersonHandle FXWWorld::GetRulerOf(FCivilizationHandle Civ) const
{
	if (!Civ.IsSet()) { return FPersonHandle(); }
	const FPersonHandle King = GetKingOf(Civ);
	if (King.IsSet()) { return King; }
	if (const FCity* Capital = Cities.Find(Cities.GetCapitalOf(Civ)))   // 律令前：首都的开国者
	{
		const FPerson* Founder = Entities.FindPerson(Capital->Founder);
		if (Founder && Founder->Civilization == Civ && !Founder->IsMonster()) { return Capital->Founder; }
	}
	const FCivilization* C = Entities.FindCivilization(Civ);
	if (!C) { return FPersonHandle(); }
	FPersonHandle Best;
	ESequenceRank BestRank = ESequenceRank::Mortal;
	float BestIdentity = -1.0f;
	for (FPersonHandle H : C->People)   // 注册表序：同分取先登记的
	{
		const FPerson* P = Entities.FindPerson(H);
		if (!P || P->IsMonster()) { continue; }
		const float Identity = XWNetwork::Get(*this, FNetNode::Of(H), TEXT("Identification"), FNetNode::Of(Civ));
		if (!Best.IsSet() || P->Rank > BestRank || (P->Rank == BestRank && Identity > BestIdentity))
		{
			Best = H;
			BestRank = P->Rank;
			BestIdentity = Identity;
		}
	}
	return Best;
}

FPersonHandle FXWWorld::GetProtagonist() const
{
	FPersonHandle Found;
	Entities.ForEachPerson([&Found](FPersonHandle H, const FPerson& P)
	{
		if (P.bProtagonist && !Found.IsSet()) { Found = H; }
	});
	return Found;
}

bool FXWWorld::IsPlayerControlled(FCivilizationHandle Civ) const
{
	const FCivilization* Data = Entities.FindCivilization(Civ);
	const FGod* God = Data ? Gods.Find(Data->PrimaryGod) : nullptr;
	return God && God->bIsPlayerGod;
}

bool FXWWorld::IsCityCenter(int32 TileIndex) const
{
	const FCity* City = Cities.Find(Cities.GetTileOwner(TileIndex));
	return City && City->CenterTile == TileIndex;
}

ECityPassResult FXWWorld::CanLeaveCity(FPersonHandle PersonHandle, int32 PreferredTile, int32* OutTile) const
{
	if (OutTile) { *OutTile = INDEX_NONE; }
	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person) { return ECityPassResult::NoPerson; }
	if (Person->IsIncapacitated()) { return ECityPassResult::Incapacitated; }

	const FCityHandle CityHandle = Cities.GetCityOf(PersonHandle);
	const FCity* City = Cities.Find(CityHandle);
	if (!City) { return ECityPassResult::NotInCity; }

	// 出城站到城周围一格（ER-6-11d d3-0：市中心格不站人）；能站、地形能站的才行
	const int32 Center = City->CenterTile;
	const FMovementCostParams Move = GetMovementParamsFor(PersonHandle);
	const int32 Reach = 1;   // 城周围一格（万门城墙「两格内」2026-11-08 随神的特色删，D3-1）
	auto CanUse = [this, Center, PersonHandle, &Move, Reach](int32 Tile)
	{
		const int32 Distance = GetGrid().IsValidIndex(Tile) ? GetGrid().GetDistance(Center, Tile) : 0;
		return Distance >= 1 && Distance <= Reach
			&& XWMovement::IsStandable(GetMap(), Tile, Move) && CanStandAt(PersonHandle, Tile);
	};
	int32 Tile = INDEX_NONE;
	if (PreferredTile != INDEX_NONE)
	{
		if (!CanUse(PreferredTile)) { return ECityPassResult::BadTile; }
		Tile = PreferredTile;
	}
	else
	{
		TArray<int32> Around;
		GetGrid().GetNeighbors(Center, Around);
		for (int32 T : Around) { if (CanUse(T)) { Tile = T; break; } }
		// 周围一圈都站不了：非战斗人员（商人）可以站市中心
		if (Tile == INDEX_NONE && XWBattleState::IsNonCombatant(*this, PersonHandle) && CanStandAt(PersonHandle, Center)) { Tile = Center; }
	}
	if (Tile == INDEX_NONE) { return ECityPassResult::CenterFull; }
	if (OutTile) { *OutTile = Tile; }
	return ECityPassResult::Ok;
}

ECityPassResult FXWWorld::LeaveCity(FPersonHandle PersonHandle, int32 PreferredTile)
{
	int32 Tile = INDEX_NONE;
	const ECityPassResult Result = CanLeaveCity(PersonHandle, PreferredTile, &Tile);
	if (Result != ECityPassResult::Ok) { return Result; }
	const FCityHandle CityHandle = Cities.GetCityOf(PersonHandle);

	// 2026-09-26：出城连专家岗一起撤（原先只摘市民名单，专家名单里会留着他）
	const FDistrictHandle Post = Districts.GetSpecialistDistrict(PersonHandle);
	if (Post.IsSet()) { Districts.RemoveSpecialist(Post, PersonHandle, Entities); }

	Cities.RemoveCitizen(CityHandle, PersonHandle);
	PlacePersonAt(PersonHandle, Tile);   // CanLeaveCity 已问过 CanStandAt
	if (FPerson* Left = Entities.FindPerson(PersonHandle))
	{
		Left->FromCity = CityHandle;   // 出发城（D-2c）：献祭归这座城的城主定
		// 第一场战斗加成（第 4 步 4d-2）：出发城给的「第一场战斗造成伤害 %」大于 0 就挂标记，脱离交战或回城去掉
		Effects.Remove([PersonHandle](const FEffectInstance& E) { return E.Owner == PersonHandle && E.Tags.Contains(FName(TEXT("Mark.FirstBattle"))); });
		if (XWModifiers::Get(*this, FModifierTarget::OfPerson(PersonHandle), TEXT("FirstBattleDamagePct")).Percent > 0.0f)
		{
			FEffectInstance Mark;
			Mark.Source = Mark.Owner = PersonHandle;
			Mark.Category = EEffectCategory::Marker;
			Mark.Tags.Add(TEXT("Mark.FirstBattle"));
			Mark.bBeneficial = true;
			Mark.RemainingRounds = -1;                 // 不按回合掉
			Mark.ExpireAnchor = EExpireAnchor::RoundEnd;   // 不跟「维持到脱离交战」那一路（没交战就会被清）；脱离交战时战斗另外清
			Effects.Apply(MoveTemp(Mark));
		}
		if (!Left->bEverLeftCity)
		{
			Left->bEverLeftCity = true;
			XWEvents::Signal(*this, TEXT("FirstOut"), PersonHandle);   // 碎片剧情（A-3f1）
		}
	}
	return ECityPassResult::Ok;
}

ECityPassResult FXWWorld::CanEnterCity(FPersonHandle PersonHandle, FCityHandle* OutCity, bool* bOutCapture) const
{
	if (OutCity) { *OutCity = FCityHandle(); }
	if (bOutCapture) { *bOutCapture = false; }
	const FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person) { return ECityPassResult::NoPerson; }
	if (!Person->IsOnMap()) { return ECityPassResult::NotOnMap; }

	// 站在本文明的城周围一格（或市中心）
	const int32 Tile = Person->TileIndex;
	FCityHandle CityHandle;
	bool bCapture = false;
	{
		TArray<FCityHandle> Own;
		Cities.GetCitiesOf(Person->Civilization, Own);
		for (FCityHandle H : Own)   // 注册表序：挨着好几座就进先登记的
		{
			const FCity* C = Cities.Find(H);
			if (C && GetGrid().GetDistance(C->CenterTile, Tile) <= 1) { CityHandle = H; break; }
		}
		// 挨着的是别人的城、城防已空：进城就是占城（ER-6-11d d3-d；商人、失控者不能占）
		if (!CityHandle.IsSet() && Person->Civilization.IsSet() && !XWBattleState::IsNonCombatant(*this, PersonHandle))
		{
			TArray<FCityHandle> All;
			Cities.GetAllCities(All);
			for (FCityHandle H : All)
			{
				const FCity* C = Cities.Find(H);
				if (!C || C->Civilization == Person->Civilization || GetGrid().GetDistance(C->CenterTile, Tile) > 1) { continue; }
				if (C->Civilization.IsSet() && !XWRelations::IsAtWar(Entities, Person->Civilization, C->Civilization)) { continue; }   // 外交 w1：只占交战国的城
				if (XWCityDefense::GetDefender(*this, H).IsSet()) { continue; }
				CityHandle = H;
				bCapture = true;
				break;
			}
		}
	}
	if (!Cities.Find(CityHandle) || !Person->Civilization.IsSet()) { return ECityPassResult::NotAtOwnCity; }
	if (OutCity) { *OutCity = CityHandle; }
	if (bOutCapture) { *bOutCapture = bCapture; }
	return ECityPassResult::Ok;
}

ECityPassResult FXWWorld::EnterCity(FPersonHandle PersonHandle)
{
	FCityHandle CityHandle;
	bool bCapture = false;
	const ECityPassResult Result = CanEnterCity(PersonHandle, &CityHandle, &bCapture);
	if (Result != ECityPassResult::Ok) { return Result; }
	if (bCapture && !XWCityDefense::Capture(*this, CityHandle, Entities.FindPerson(PersonHandle)->Civilization, /*bConquest*/ true, /*bLiberation*/ false, PersonHandle))
	{
		return ECityPassResult::NotAtOwnCity;
	}

	const FCivilizationHandle Civ = Entities.FindPerson(PersonHandle)->Civilization;
	const FCityHandle From = Entities.FindPerson(PersonHandle)->FromCity;
	TakePersonOffMap(PersonHandle);
	Cities.AddCitizen(CityHandle, PersonHandle, Entities);
	Effects.Remove([PersonHandle](const FEffectInstance& E) { return E.Owner == PersonHandle && E.Tags.Contains(FName(TEXT("Mark.FirstBattle"))); });   // 回城：第一场战斗标记去掉（4d-2）
	RefreshKnowledge(Civ);
	return ECityPassResult::Ok;
}

/** 各城的视野加成（效果骨架 `VisionRadius`：格赫罗斯像，3d-7）；只记不为 0 的；Civ 不空时只算这个文明的城 */
static TMap<FCityHandle, int32> GatherCitySight(const FXWWorld& World, FCivilizationHandle Civ = FCivilizationHandle())
{
	TMap<FCityHandle, int32> Out;
	World.GetCities().ForEachCity([&World, &Out, Civ](FCityHandle Handle, const FCity& City)
	{
		if (Civ.IsSet() && City.Civilization != Civ) { return; }
		const int32 Extra = FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(Handle), TEXT("VisionRadius")).Apply(0.0f));
		if (Extra != 0) { Out.Add(Handle, Extra); }
	});
	return Out;
}

void FXWWorld::GetVisibleTiles(FCivilizationHandle Civ, TSet<int32>& OutTiles) const
{
	const TMap<FCityHandle, int32> Sight = GatherCitySight(*this, Civ);
	FKnowledgeSystem::ComputeVisibleTiles(
		Civ, Entities, GetMap(), GetGrid(), VisionParams, OutTiles, &Cities, &Sight);
	XWDiplomacy::AddEnvoySight(*this, Civ, OutTiles);   // 使节常驻的首都（2.0 落地 B8-5）
	XWYogAbilities::AddPresenceSight(*this, Civ, OutTiles);   // 亲临：这一回合那一片全开（L5f）
}

/** 各国使节常驻的首都那一片（2.0 落地 B8-5）；只记有的 */
static TMap<FCivilizationHandle, TSet<int32>> GatherEnvoySight(const FXWWorld& World)
{
	TMap<FCivilizationHandle, TSet<int32>> Out;
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		TSet<int32> Tiles;
		XWDiplomacy::AddEnvoySight(World, Civ, Tiles);
		if (Tiles.Num() > 0) { Out.Add(Civ, MoveTemp(Tiles)); }
	}
	return Out;
}

/** 亲临（L5f）：主角的文明这一回合多看一片，照常刷一遍后再把那一片并进去 */
static void RefreshPresenceSight(const FXWWorld& World, FKnowledgeSystem& Knowledge, const FMapOccupancy& Occupancy, FCivilizationHandle Civ, int32 Turn)
{
	TSet<int32> Extra;
	XWYogAbilities::AddPresenceSight(World, Civ, Extra);
	FCivilizationKnowledge* K = Extra.Num() > 0 ? Knowledge.Find(Civ) : nullptr;
	if (!K) { return; }
	TSet<int32> Tiles;
	World.GetVisibleTiles(Civ, Tiles);
	K->RefreshFromVisibility(Tiles, World.GetMap(), World.GetEntities(), Occupancy, Turn);
}

void FXWWorld::RefreshKnowledge(FCivilizationHandle Civ)
{
	const TMap<FCityHandle, int32> Sight = GatherCitySight(*this, Civ);
	TSet<int32> Envoys;
	XWDiplomacy::AddEnvoySight(*this, Civ, Envoys);
	Knowledge.RefreshCivilization(Civ, Entities, GetMap(), Occupancy, GetGrid(),
		VisionParams, TurnManager.GetCurrentTurn(), &Cities, &Sight, &Envoys);
	RefreshPresenceSight(*this, Knowledge, Occupancy, Civ, TurnManager.GetCurrentTurn());
}

void FXWWorld::RefreshAllKnowledge()
{
	const TMap<FCityHandle, int32> Sight = GatherCitySight(*this);
	const TMap<FCivilizationHandle, TSet<int32>> Envoys = GatherEnvoySight(*this);
	Knowledge.RefreshAll(Entities, GetMap(), Occupancy, GetGrid(),
		VisionParams, TurnManager.GetCurrentTurn(), &Cities, &Sight, &Envoys);
	const FPerson* Hero = Entities.FindPerson(GetProtagonist());
	if (Hero) { RefreshPresenceSight(*this, Knowledge, Occupancy, Hero->Civilization, TurnManager.GetCurrentTurn()); }
}

// ---------------------------------------------------------------------------
// 回合
// ---------------------------------------------------------------------------

void FXWWorld::StartGame()
{
	BindTurnHooks();
	TurnManager.StartGame();
}

void FXWWorld::RunHeldRules(const FRuleSkip& Skip)
{
	if (!bRuleAIPending) { return; }
	bRuleAIPending = false;
	XWRules::RunTurn(*this, Skip);
	XWStoryEngine::ApplyModelAnswers(*this, Skip);   // 大模型答回来的剧情选择（A-3i）：先于新剧情生效
	bModelPicksStories = Skip.bModelStories;   // 这回合开着大模型：新发生的剧情等它下回合选（A-3i）
	XWStoryEngine::Resolve(*this, /*bTurnStart*/ true);   // 碎片剧情：补跑完规则那一刻结算（A-3f1）
	bModelPicksStories = false;
}

void FXWWorld::AdvanceTurn()
{
	if (!TurnManager.IsGameStarted())
	{
		StartGame();
		return;
	}

	// 上回合停下的规则兜底还没补跑就推进：先补上（谁都不跳过），免得这回合少了规则那一步（g2 兜底，正常流程不会走到）
	if (bRuleAIPending)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW] Turn %d advanced before the held rules ran; running them first"), TurnManager.GetCurrentTurn());
		RunHeldRules(FRuleSkip());
	}

	XWStoryEngine::AutoChooseAwaiting(*this);   // 碎片剧情：玩家还没选的，替选第一项（A-3f2）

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
		if (!Tile.GetWorkingImprovement().IsValid())   // 被破坏的不算（d4-c）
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

float FXWWorld::ComputeCityHousing(FCityHandle CityHandle) const
{
	const FCity* CityData = Cities.Find(CityHandle);
	if (!CityData) { return 0.0f; }
	// ⚠️ 宫殿的住房也在建筑那一份里 —— 别再单独加一次
	float Housing = CityData->BaseHousing
		+ XWModifiers::Apply(*this, FModifierTarget::OfCity(CityHandle), TEXT("Housing"), 0.0f)   // 建筑（3d-3 起走效果骨架）
		+ GetCityImprovementHousing(CityHandle);   // 构筑神迹的住房 6a 起走效果骨架（上面那一项）

	return Housing;
}

bool FXWWorld::IsCityByWater(FCityHandle CityHandle) const
{
	const FCity* CityData = Cities.Find(CityHandle);
	if (!CityData || !GetGrid().IsValidIndex(CityData->CenterTile)) { return false; }
	if (GetMap().GetTile(CityData->CenterTile).IsAdjacentToRiver()) { return true; }
	TArray<int32> Around;
	GetGrid().GetNeighbors(CityData->CenterTile, Around);
	for (int32 T : Around)
	{
		const ETerrainType Terrain = GetMap().GetTile(T).Terrain;
		if (Terrain == ETerrainType::Coast || Terrain == ETerrainType::Lake) { return true; }
	}
	return false;
}

void FXWWorld::ReassignCitizensNow(FCityHandle City)
{
	TSet<FPersonHandle> Away;   // 在办历练的人不耕地（2026-10-26）
	XWErrands::GetOccupied(*this, Away);
	XWOffices::GetSeated(*this, Away);   // 当官的人不耕地：当官就是他今年的工作（2.0 落地 B7-3）
	TSet<int32> HomeWorkable;   // 哈斯塔的人能耕本国的山（2.0 落地 B5 接 B2-14）
	XWBuildingTiles::GetHomeWorkable(*this, City, HomeWorkable);
	XWCityYields::AutoAssignCitizens(City, Cities, Entities, GetMap(), GetGrid(), CityParams,
		FYieldTable::GetPlaceholder(), GrowthParams, &Districts, &Away, &HomeWorkable);
}

FYields FXWWorld::ComputeCityYields(FCityHandle City) const
{
	// ⚠️ 非 const：相邻加成走缓存，读一次可能要重算并写回。
	//    这是"逻辑上只读、物理上会改缓存"的典型场景。
	FDistrictRegistry& MutableDistricts = const_cast<FDistrictRegistry&>(Districts);

	// 资源显示（2026-09-26）：地块产出按这座城所属文明看得见的资源算
	const FCivilizationProgress* Viewer = nullptr;
	if (const FCity* Owner = Cities.Find(City))
	{
		if (const FCivilization* OwnerCiv = Entities.FindCivilization(Owner->Civilization))
		{
			Viewer = &OwnerCiv->Progress;
		}
	}

	FYields Total = XWCityYields::ComputeCityYields(
		City, Cities, GetMap(), FYieldTable::GetPlaceholder(), GrowthParams, Viewer);

	// --- 城心：每座城的基础金币（2.0 落地 B5：原区域表 CityCenter 一行；楼的基础产出写在楼表 Effects 里）---
	Total.Values[(int32)EYieldType::Gold] += DistrictParams.CityCenterGold;

	// --- 建筑（3d-3 起走效果骨架：`Buildings.csv` 的 Effects，含旧日方尖碑「全城不分心 +1 文化」）---
	Total += XWModifiers::GetYields(*this, FModifierTarget::OfCity(City));

	// --- 在楼里工作的人：每人加这一级楼的 `WorkerYields`（2.0 落地 B5-3、B5-11）---
	{
		int32 Working = 0;   // 在楼里工作的人（不超过工作位）
		TArray<FDistrictHandle> Ds;
		Districts.GetDistrictsOf(City, Ds);
		for (FDistrictHandle D : Ds)
		{
			const FDistrict* District = Districts.Find(D);
			const FBuildingDef* Def = District ? XWBuilding::Find(District->Building) : nullptr;
			if (!Def) { continue; }
			const int32 Here = FMath::Min(District->Workers.Num(), Def->WorkerSlots);
			for (int32 I = 0; I < Here; ++I) { Total += Def->WorkerYields; }
			Working += Here;
		}
		for (int32 Y = 0; Working > 0 && Y < (int32)EYieldType::Num; ++Y)   // 效果骨架：每个专家的产出（教义 · 梦见石城的匠人，5c）
		{
			Total.Values[Y] += Working * XWModifiers::Apply(*this, FModifierTarget::OfCity(City), FName(*(FString(TEXT("SpecialistYield.")) + GetYieldId((EYieldType)Y))), 0.0f);
		}
	}

	// --- 有人干活的格从效果骨架拿的格产出（5c：本神教义「海岸、湖泊格 +食物」这类，提供方是体制的方略与教义）---
	//   地块自己的产出（地形、改良、改良表的 Effects）在 `FYieldTable::ComputeTileYields` 里已经算了；这里只加提供方给格的条目
	if (const FCity* WorkedCity = Cities.Find(City))
	{
		for (const TPair<FPersonHandle, int32>& Assignment : WorkedCity->WorkAssignments)   // 有人干活的格（名单序，确定性）
		{
			if (!GetGrid().IsValidIndex(Assignment.Value)) { continue; }
			for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
			{
				Total.Values[Axis] += XWModifiers::Apply(*this, FModifierTarget::OfTile(Assignment.Value),
					FName(*(FString(TEXT("TileYield.")) + GetYieldId((EYieldType)Axis))), 0.0f);
			}
		}
	}

	// --- 产出百分比（效果 `YieldPct.<产出>`：神谕反噬、怀柔、神迹……；Q-160）：加法各项算完以后，同一种产出的百分比相加、整体乘一次，最小 0；
	//     在金币折算与民心倍率之前（产出卡「修正的先后」、效果卡「叠加」）---
	{
		const FYields Pct = XWModifiers::GetYieldPercents(*this, FModifierTarget::OfCity(City));
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { if (Pct.Values[Y] != 0.0f) { Total.Values[Y] = FMath::Max(0.0f, Total.Values[Y] * (1.0f + Pct.Values[Y] / 100.0f)); } }
	}

	// --- 金币产出 × `Revenue.GoldYieldScale`（L9c 交易第二轮：个人收入分走一部分，补回国库；在安宁度修正之前）---
	Total.Values[(int32)EYieldType::Gold] *= XWParams::Get<FRevenueParams>().GoldYieldScale;

	// --- ⭐⭐ 安宁度的产出修正（旧 H-98 步骤 2b）---
	//
	//   ⚠️⚠️ **必须放在最后** —— ⭐ 它是个**百分比**，乘的是上面所有来源的总和。
	//      放中间就只乘到一部分，而那种错在读数上看不出来。
	//
	//   ⚠️ 两种修正的**形态不同**，不能合成一个数：
	//      ⭐ 太平 / 安宁加的是**所有产出**（含食物）；
	//      ⭐⭐ 不安以下扣的是**非食物产出** —— 食物那一侧由**增长**修正管。
	//
	//   `bEffectsEnabled` 关着时安宁度照算、读数照打，但一个数都不动（玩家介入 B-a 起打开）。见 `Serenity.h`。
	if (SerenityParams.bEffectsEnabled)
	{
		const FSerenityEffect Effect = GetSerenityEffect(XWSerenity::ComputeCityMorale(City, *this).Level);   // 民心分档（1e-1）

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

	// --- ⭐⭐ 忠诚度的产出惩罚（旧 H-98 步骤 5）---
	//
	if (const FCity* LoyaltyCity = Cities.Find(City))
	{
		// 抵抗（重做落地 1e-2c）：全部产出 ×（1 − 系数 × 抵抗者占比）。⚠️ 触碰 C0-14：效果系统第 4 步接得了城一级的加成后搬过去
		if (const float Resist = XWLoyalty::GetGarrison(City, *this).GetResistShare(); Resist > 0.0f)
		{
			for (float& Value : Total.Values) { Value *= FMath::Max(0.0f, 1.0f - LoyaltyParams.ResistYieldPenalty * Resist); }
		}

	}

	return Total;
}

// 一座城的产出按来源拆开（C3 第 13 步城市面板，只读）：放在这里挨着 ComputeCityYields，两边的次序一起改
void XWCityYields::Explain(const FXWWorld& World, FCityHandle CityHandle, TArray<FCityYieldSource>& Out)
{
	// 照 FXWWorld::ComputeCityYields 的次序一段一段记；那边改了这里跟着改
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	FYields Total;
	auto Add = [&Out, &Total](FName Kind, FName Id, const FString& Name, int32 Count, const FYields& V)
	{
		FCityYieldSource* S = Out.FindByPredicate([Kind, Id](const FCityYieldSource& X) { return X.Kind == Kind && X.Id == Id; });
		if (!S) { S = &Out.AddDefaulted_GetRef(); S->Kind = Kind; S->Id = Id; S->Name = Name; }
		S->Count += Count;
		S->Values += V;
		Total += V;
	};
	// 耕地与市中心（地块自己的产出，按本国看得见的资源）
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	Add(TEXT("Tiles"), NAME_None, FString(), City->WorkAssignments.Num(),
		ComputeCityYields(CityHandle, World.GetCities(), World.GetMap(), FYieldTable::GetPlaceholder(), World.GrowthParams, Civ ? &Civ->Progress : nullptr));
	// 城心金币
	{
		FYields V;
		V.Set(EYieldType::Gold, World.DistrictParams.CityCenterGold);
		Add(TEXT("Center"), NAME_None, FString(), 0, V);
	}
	// 效果骨架：点数类一笔一笔记到来源上，百分比类合起来的那一截记 Other
	const FModifierTarget Target = FModifierTarget::OfCity(CityHandle);
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		const FName Effect(*(FString(TEXT("Yield.")) + GetYieldId((EYieldType)Y)));
		const float Truth = XWModifiers::Get(World, Target, Effect).Apply(0.0f);
		const FModifierEffectDef* Def = XWModifiers::FindEffect(Effect);
		float Listed = 0.0f;
		if (Def && Def->Stack == EModifierStack::Flat)
		{
			TArray<FModifierHit> Hits;
			XWModifiers::GetActiveHits(World, Target, Effect, Hits);
			for (const FModifierHit& H : Hits)
			{
				FYields V;
				V.Set((EYieldType)Y, H.Entry.Value);
				Add(H.SourceKind, H.SourceId, H.SourceName, 0, V);
				Listed += H.Entry.Value;
			}
		}
		if (!FMath::IsNearlyEqual(Truth, Listed, 0.001f)) { FYields V; V.Set((EYieldType)Y, Truth - Listed); Add(TEXT("Other"), NAME_None, FString(), 0, V); }
	}
	// 在楼里工作的人（不超过工作位），每人另加的
	int32 Working = 0;
	{
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
		for (FDistrictHandle D : Ds)
		{
			const FDistrict* District = World.GetDistricts().Find(D);
			const FBuildingDef* Def = District ? XWBuilding::Find(District->Building) : nullptr;
			if (!Def) { continue; }
			const int32 Here = FMath::Min(District->Workers.Num(), Def->WorkerSlots);
			FYields V;
			for (int32 I = 0; I < Here; ++I) { V += Def->WorkerYields; }
			Add(TEXT("Building"), Def->Id, Def->DisplayName, Here, V);
			Working += Here;
		}
		FYields V;
		for (int32 Y = 0; Working > 0 && Y < (int32)EYieldType::Num; ++Y)
		{
			V.Values[Y] = Working * XWModifiers::Apply(World, Target, FName(*(FString(TEXT("SpecialistYield.")) + GetYieldId((EYieldType)Y))), 0.0f);
		}
		if (!V.IsZero()) { Add(TEXT("Specialist"), NAME_None, FString(), Working, V); }
	}
	// 有人耕的格从加成拿的格产出
	{
		FYields V;
		for (const TPair<FPersonHandle, int32>& A : City->WorkAssignments)
		{
			if (!World.GetGrid().IsValidIndex(A.Value)) { continue; }
			for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
			{
				V.Values[Y] += XWModifiers::Apply(World, FModifierTarget::OfTile(A.Value), FName(*(FString(TEXT("TileYield.")) + GetYieldId((EYieldType)Y))), 0.0f);
			}
		}
		if (!V.IsZero()) { Add(TEXT("TileBonus"), NAME_None, FString(), 0, V); }
	}
	// 产出百分比（Q-160）：让总数变了多少，记进 Other（百分比类合起来的那一截）
	{
		const FYields Pct = XWModifiers::GetYieldPercents(World, FModifierTarget::OfCity(CityHandle));
		FYields V;
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { if (Pct.Values[Y] != 0.0f) { V.Values[Y] = FMath::Max(0.0f, Total.Values[Y] * (1.0f + Pct.Values[Y] / 100.0f)) - Total.Values[Y]; } }
		if (!V.IsZero()) { Add(TEXT("Other"), NAME_None, FString(), 0, V); }
	}
	// 金币折算、民心那一档、抵抗：记它们让总数变了多少
	{
		FYields V;
		V.Set(EYieldType::Gold, Total.Get(EYieldType::Gold) * (XWParams::Get<FRevenueParams>().GoldYieldScale - 1.0f));
		if (!V.IsZero()) { Add(TEXT("GoldScale"), NAME_None, FString(), 0, V); }
	}
	if (World.SerenityParams.bEffectsEnabled)
	{
		const ESerenityLevel Level = XWSerenity::ComputeCityMorale(CityHandle, World).Level;
		const FSerenityEffect Fx = GetSerenityEffect(Level);
		FYields V;
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
		{
			const float M = Fx.AllYieldMultiplier * ((EYieldType)Y != EYieldType::Food ? Fx.NonFoodMultiplier : 1.0f);
			V.Values[Y] = Total.Values[Y] * (M - 1.0f);
		}
		if (!V.IsZero()) { Add(TEXT("Morale"), FName(GetSerenityLevelId(Level)), FString(), 0, V); }
	}
	if (const float Resist = XWLoyalty::GetGarrison(CityHandle, World).GetResistShare(); Resist > 0.0f)
	{
		const float M = FMath::Max(0.0f, 1.0f - World.LoyaltyParams.ResistYieldPenalty * Resist);
		FYields V;
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { V.Values[Y] = Total.Values[Y] * (M - 1.0f); }
		if (!V.IsZero()) { Add(TEXT("Resist"), NAME_None, FString(), 0, V); }
	}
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

FCityHandle FXWWorld::FoundCityAt(int32 TileIndex, FCivilizationHandle Civ,
	const FString& CityName, FPersonHandle Founder)
{
	// --- ⭐⭐⭐ 政体的建城闸（2026-09-21，🔗 Q-064）---
	//
	//   > 用户：「这个政体是**不允许再建城**的，所以之后解锁了后续政体才能建立新城」
	//
	//   ⭐ 2026-09-26 改（ER-6-4）：律令之前不能建第二座城 —— 查社会树「律令」上的
	//      「FoundMoreCities」解锁。**第一座城永远放行**（开国者建首都时文明已经存在）。
	{
		TArray<FCityHandle> Existing;
		Cities.GetCitiesOf(Civ, Existing);

		if (Existing.Num() > 0)
		{
			const FCivilization* CivData = Entities.FindCivilization(Civ);
			if (!CivData || !XWProgress::IsUnlocked(EUnlockType::Other,
				TEXT("FoundMoreCities"), CivData->Progress, GetTrees()))
			{
				UE_LOG(LogTemp, Log,
					TEXT("[XW] %s has not researched Code of Laws; cannot found more cities (has %d)."),
					CivData ? *CivData->Name : TEXT("?"), Existing.Num());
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

		// --- ⭐⭐ 建城的人就是第一任城主（Q-064）---
		//
		//   ⚠️ 必须在这里设，⭐ 不要留给调用方 —— 城主是城的固有属性，
		//      ⭐⭐ 后续开拓者建城走的也是这一条，不该有第二处写法。
		if (FCity* NewCity = Cities.Find(City))
		{
			NewCity->FoundedTurn = GetCurrentTurn();
		}

		if (Founder.IsSet())
		{
			if (FCity* NewCity = Cities.Find(City))
			{
				// 建城的人当场就是城主（2.0 落地 D2-7：政体固定一套，没有「律令前没有城主」了）
				XWGovernor::SetGovernor(*this, City, Founder, TEXT("Founded"));
			}
			if (FPerson* F = Entities.FindPerson(Founder); F && !F->BirthCity.IsSet()) { F->BirthCity = City; }   // 建城的人没有出生的城就记这座（2.0 落地 B3-6）
		}

		// ⚠️ 2026-10-01（ER-6-11g pre-1）：新城不再自带安抚物（原来那 6 件只是测试用，用户定）

		// 建城者离开了地图，视野随之改变
		RefreshKnowledge(Civ);

		{
			FChronicleEntry Entry;   // 编年史（C1）：不再转 AI 事件，下面已经有「建城」事件
			Entry.Kind = EChronicleKind::CityFounded;
			Entry.City = City;
			Entry.Civ = Civ;
			Entry.Person = Founder;
			Entry.SubjectName = CityName;
			if (const FPerson* F = Entities.FindPerson(Founder)) { Entry.OtherName = F->Name; }
			if (const FCity* C = Cities.Find(City)) { Entry.Tile = C->CenterTile; }
			XWChronicle::Note(*this, MoveTemp(Entry), false);
		}

		FWorldEvent Founded;   // 最近发生的事（AI b5）
		Founded.Kind = EWorldEventKind::CityFounded;
		Founded.City = City;
		Founded.Civ = Civ;
		Founded.Person = Founder;
		Founded.SubjectName = CityName;
		XWEvents::Note(*this, MoveTemp(Founded));
	}

	return City;
}

bool FXWWorld::KillPerson(FPersonHandle PersonHandle, FPersonHandle Slayer, FName Cause)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person)
	{
		return false;
	}

	XWExperience::OnDying(*this, PersonHandle, Cause);   // 故人：重要的人的一生记录永久留（2.0 落地 B3-12；在编年史记这次死之前判「上过编年史」）
	XWChronicle::NotePersonDied(*this, PersonHandle, Slayer);   // 编年史：王、城主、初阶及以上（C1），要在移除之前记
	XWEvents::NoteDeath(*this, PersonHandle, Slayer, Cause);     // 死亡通知（人际听：怀念、仇恨、血仇；重做落地 1b），也在移除之前

	Effects.RemoveAllOn(PersonHandle);   // 身上的术式状态跟着人一起没（ER-6-11d d2-c）

	// 特质道具转给杀死者 2.0 落地 B6-7 删：准神靠神挑与容纳仪式，特质只是称号（世界构造第五节「死去的神没有留下特质」）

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

	// 理性之树（第一版落地 L5a-1，世界观总纲第五节）：有主信的神，灵魂走得到那位神的所在，理性按 `Reason.SoulToGodShare`（0.3）被它吸收、其余回到树上；
	// 主信是犹格（犹格的理性就是池子）、没有主信、那位神已陨落的，理性回到树上。体内的神性消散（不散落，归于阿撒托斯）。
	// 顺序要紧：先把理性交出去，再移除实体，否则那份理性就永远丢了、守恒悄悄破掉
	{
		FGod* Receiver = Gods.Find(Person->MainGod);
		const bool bToGod = Receiver && !Receiver->bIsPlayerGod && Receiver->IsAlive();
		const float ReasonBefore = bToGod ? Receiver->Reason : 0.0f;
		XWReason::ReturnAllReason(*Person, ReasonPool, bToGod ? &Receiver->Reason : nullptr, XWParams::Get<FReasonPoolParams>().SoulToGodShare);   // 灵魂上天：一部分给神，其余回池
		if (bToGod && Person->Civilization.IsSet() && IsPlayerControlled(Person->Civilization)) { Receiver->ReasonFromYog += Receiver->Reason - ReasonBefore; }   // 扶持别的神（L5c）
	}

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
	XWNetwork::PruneDead(*this, FNetNode::Of(PersonHandle));   // 死人的关系簿只留家谱（2.0 落地 B3-12；放在最后：继承、悼念、隔代恩怨都读完了）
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
	// ⚠️⚠️ **没有战略层** —— 🔗 旧 H-53。

	// 顺序确定：按注册表槽位遍历，不按哈希 —— 保证模拟可复现
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);

	TSet<FPersonHandle> Away;   // 在办历练的人不耕地（2026-10-26）
	XW_TICK(XWErrands::GetOccupied(*this, Away));
	XW_TICK(XWOffices::GetSeated(*this, Away));   // 当官的人不耕地（2.0 落地 B7-3）
	for (FCityHandle CityHandle : AllCities)
	{
		XW_DIAG_SCOPE("Cities: each city");   // 长跑的分阶段计时（L8c1-3）
		// ① 先给闲置市民派工，否则新长出来的人白站着
		TSet<int32> HomeWorkable;   // 哈斯塔的人能耕本国的山（2.0 落地 B5 接 B2-14）
		XWBuildingTiles::GetHomeWorkable(*this, CityHandle, HomeWorkable);
		XWCityYields::AutoAssignCitizens(CityHandle, Cities, Entities, GetMap(),
			GetGrid(), CityParams, Table, GrowthParams, &Districts, &Away, &HomeWorkable);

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
				CityData->Housing = ComputeCityHousing(CityHandle);
		}

		// ③ 算产出（含区域相邻加成与建筑）
		const FYields CityYields = ComputeCityYields(CityHandle);

		// ⭐ AI 下单（M3.7）—— ⚠️ 必须在 ④ **之前**：
		//    刚建完一项的城市，这一回合就该接上下一项，
		//    否则每两项之间会白白空一回合。
		// 特色区域盖途径挪到城市循环前后各一次（神的专属区域：原来每座城扫一遍全部区域）

		// ⚠️⚠️ **没人造建筑、没人上专家岗**（🔗 旧 H-53）。
		//    ⭐ 「上专家岗」那条尤其要记住：途径养成靠它 ——
		//       ⚠️ 没有它**一个人都不会积累养成进度**。

		// ④ 生产队列（生产力只投给队首）
		const FProductionTickResult BuildResult =
			XWProduction::TickProduction(CityHandle, CityYields.Get(EYieldType::Production),
				Cities, Districts, GetMap(), GetGrid(), DistrictParams,
				XWModifiers::Get(*this, FModifierTarget::OfCity(CityHandle), TEXT("WonderProductionPct")).Percent);

		for (const FProductionItem& Built : BuildResult.FinishedBuildings)   // 楼：新建或原地升级（2.0 落地 B5）
		{
			if (XWBuildingTiles::CanBuild(*this, CityHandle, Built.TargetTile, Built.BuildingId) == EDistrictPlacementResult::Ok)
			{
				XWBuildingTiles::Build(*this, CityHandle, Built.TargetTile, Built.BuildingId);
			}
		}

		// ⭐ 构筑神迹投满了：交回世界层落地（全世界唯一、撤别城在建的、扩边）—— 2026-09-26，ER-6-9
		for (const FProductionItem& Wonder : BuildResult.FinishedWonders)
		{
			XW_TICK(XWWonder::OnProductionFinished(*this, CityHandle, Wonder));
		}

		// --- ⭐⭐ 产能总账：投产那一侧（M8.3-8）---
		//
		//   ⚠️ `TickProduction` 认不得总账（它只拿 registry）——
		//      ⭐ 所以它把投向**带回来**，记账在这儿做。
		//      ⭐⭐ 与上面那段「神迹神性从神身上扣」是同一个套路。
		for (const FProductionTickResult::FInvestment& Note : BuildResult.Investments)
		{
			ProductionLedger.NoteInvested(Note.Id, Note.Invested);

			if (Note.bCompleted)
			{
				FWorldEvent Done;   // 最近发生的事（AI b5）
				Done.Kind = EWorldEventKind::Built;
				Done.City = CityHandle;
				Done.Id = Note.Id;
				Done.Count = Note.EnqueuedTurn;   // 哪回合排进队列的（静守神谕只算接下以后开工的，L9c 神谕过期）
				XW_TICK(XWEvents::Note(*this, MoveTemp(Done)));

				// ⏳ 没盖过戳的（测试直接塞进队列的项）当 0 算 —— ⚠️ 别记成负数
				const int32 Wait = (Note.EnqueuedTurn == INDEX_NONE)
					? 0 : (GetCurrentTurn() - Note.EnqueuedTurn);
				ProductionLedger.NoteCompleted(Note.Id, Wait);
			}
		}

		// ⑤ 边界扩张（M2.6）——⚠️ 放在增长**之前**：
		//    这一回合刚扩到的格子，下一回合才会被市民工作，
		//    所以先扩后长与先长后扩在数值上没有差别；
		//    ⭐ 但放在前面能保证「人口涨了却没地可种」时至少先多一格。
		if (XWBorders::TickBorderGrowth(*this, CityHandle,
			CityYields.Get(EYieldType::Culture)))
		{
			FWorldEvent Grew;   // 最近发生的事（AI b5）
			Grew.Kind = EWorldEventKind::BorderGrew;
			Grew.City = CityHandle;
			XW_TICK(XWEvents::Note(*this, MoveTemp(Grew)));
		}

		// ⑥ 增长（可能诞生新的人，并从全局池取理性）：夫妻生孩子 → 亚当（重做落地 2c、2.0 落地 B1-12）；一年多生，每位母亲一年最多一个（B5-8）
		FPersonHandle BirthFather, BirthMother;
		TArray<FPersonHandle> MothersThisYear;
		auto BearChild = [this, CityHandle, &BirthFather, &BirthMother, &MothersThisYear](FPerson& OutChild) -> bool
		{
			if (!XWFamily::PickParents(*this, CityHandle, BirthFather, BirthMother, &MothersThisYear)) { return false; }
			MothersThisYear.Add(BirthMother);
			XW_TICK(XWFamily::MakeChild(*this, BirthFather, BirthMother, GetRandom(EXWRandom::Birth), OutChild));
			return true;
		};

		// 亚当生一个人（2.0 落地 B1-12）：没有能生的夫妻、亚当还在生时；出生池先用
		bool bAdamFromPool = false;
		FAppearance AdamAppearance;
		auto AdamBear = [this, CityHandle, &bAdamFromPool, &AdamAppearance](FPerson& Out) -> bool
		{
			return XWAdam::BearForCity(*this, CityHandle, Out, bAdamFromPool, AdamAppearance);
		};

		// ⭐ 外部的增长修正 = **安宁度 × 忠诚度**
		//    ⚠️ 安宁度那一半受开关管（关着时是 1.0），⭐ 忠诚度那一半一直生效
		//       —— ⚠️ 但实测忠诚度都在 100（忠诚档），所以当下也是 1.0。
		float ExternalGrowth = 1.0f;
		if (SerenityParams.bEffectsEnabled)
		{
			ExternalGrowth *= GetSerenityEffect(XWSerenity::ComputeCityMorale(CityHandle, *this).Level).GrowthMultiplier;   // 民心分档（1e-1）
		}

		const int32 PopBefore = Cities.Find(CityHandle) ? Cities.Find(CityHandle)->GetPopulation() : 0;
		auto OnBorn = [this, CityHandle, &BirthFather, &BirthMother, &bAdamFromPool, &AdamAppearance](FPersonHandle Newborn, bool bAdamBorn)
		{
			if (FPerson* Born = Entities.FindPerson(Newborn)) { Born->BirthCity = CityHandle; }   // 出生的城（2.0 落地 B3-6）
			if (bAdamBorn)   // 亚当生的（B1-12）：记亚当为父、对王信任忠诚小 +；出生池里的人带作者版外观
			{
				if (bAdamFromPool) { Appearances.Add(Newborn, AdamAppearance); }
				XW_TICK(XWAdam::OnBornForCity(*this, Newborn, CityHandle));
				const FPerson* Joined = Entities.FindPerson(Newborn);
				UE_LOG(LogTemp, Log, TEXT("[XW] Adam bore %s into %s"), Joined ? *Joined->Name : TEXT("?"), Cities.Find(CityHandle) ? *Cities.Find(CityHandle)->Name : TEXT("?"));
			}
			else   // 孩子落地（2c）：记父母、继承信仰度、混外观
			{
				XW_TICK(XWFamily::OnChildBorn(*this, Newborn, BirthFather, BirthMother, GetRandom(EXWRandom::Birth)));
				const FPerson* Kid = Entities.FindPerson(Newborn);
				UE_LOG(LogTemp, Log, TEXT("[XW] %s was born in %s"), Kid ? *Kid->Name : TEXT("?"), Cities.Find(CityHandle) ? *Cities.Find(CityHandle)->Name : TEXT("?"));
			}
			XWAdam::NoteCivPeople(*this, CityHandle);   // 这一国活人到了 N，亚当不再给它生（2.0 落地 B10，用户 11-11 定丙）
			XWEvents::Signal(*this, TEXT("Born"), Newborn);   // 碎片剧情（A-3f1）；在记父母之后发（神注视读父母，3c-2a）
		};
		XWCityGrowth::TickCityGrowth(CityHandle, CityYields, Cities, Entities,
			ReasonPool, GetRandom(EXWRandom::Birth), GrowthParams, ReasonParams,
			ExternalGrowth,
			XWModifiers::Get(*this, FModifierTarget::OfCity(CityHandle), TEXT("GrowthFoodPct")).Percent,   // 效果骨架：家宅 −10%（3d-4）、教义 · 新生（5c）
			0.0f,   // 长人后留粮（蛇巢粮仓 2026-11-08 随神的特色删，D3-1）
			BearChild, AdamBear, OnBorn);
		if (FCity* Hungry = Cities.Find(CityHandle); Hungry && Hungry->bStarving)   // 饿肚子（玩家介入 B-d）
		{
			const FPersonHandle Victim = XWCityGrowth::PickStarveVictim(*this, CityHandle);
			if (!Victim.IsSet()) { Hungry->bStarving = false; }   // 只剩王：没人可饿死
			else if (!IsPlayerControlled(Hungry->Civilization))   // 犹格的城留着，等玩家选谁（挡回合的「饿肚子」）
			{
				Hungry->bStarving = false;
				const FPerson* Dying = Entities.FindPerson(Victim);
				UE_LOG(LogTemp, Log, TEXT("[XW] %s ran out of food; %s starved"), *Hungry->Name, Dying ? *Dying->Name : TEXT("?"));
				KillPerson(Victim);
			}
		}
		if (const FCity* Grown = Cities.Find(CityHandle); Grown && Grown->GetPopulation() != PopBefore)
		{
			FWorldEvent Pop;   // 最近发生的事（AI b5）
			Pop.Kind = EWorldEventKind::PopulationChanged;
			Pop.City = CityHandle;
			Pop.Count = Grown->GetPopulation() - PopBefore;
			XW_TICK(XWEvents::Note(*this, MoveTemp(Pop)));
		}
	}

	// ⚠️ 2026-09-26（ER-6-5 3-b）：旧城防的每回合结算（守军上位、城墙修复）随 `CityDefense` 删除。

	// 一年打几轮（2.0 落地 B8-9）：上一回合排好的第一轮打完，再接着打 `BattleRoundsPerYear` − 1 轮。
	//   每轮：收尾（没出手的空过）→ 按还在交战的人重排区域 → 交战的人攻击次数、移动力补满，城能再出手 → 规则兜底出手。
	//   回合的其余结算（持续效果、术式状态、倒下计时）仍一年一次
	for (int32 Round = 1; Round < FMath::Max(1, CombatParams.BattleRoundsPerYear); ++Round)
	{
		XW_TICK(XWBattle::FinishRound(*this));
		XW_TICK(XWBattle::BeginRound(*this));
		if (BattleZones.Num() == 0) { break; }
		for (const FBattleZone& Zone : BattleZones)
		{
			for (int32 I = 0; I < Zone.Order.Num(); ++I)
			{
				if (const FCityHandle C = Zone.CityAt(I); C.IsSet())
				{
					if (FCity* City = Cities.Find(C)) { City->LastShotTurn = INDEX_NONE; }
					continue;
				}
				if (FPerson* P = Entities.FindPerson(Zone.Order[I])) { P->AttacksLeft = CombatParams.AttacksPerTurn; P->MovementLeft = P->MaxMovement; }
			}
		}
		XW_TICK(XWBattle::BeginRound(*this));   // 补满以后重排一次：城能出手了要排进队列
		XW_TICK(XWRules::ContinueBattles(*this));
	}

	// 这一轮各战斗区域里没轮到的人走完（失控者自动行动，其他人空过），再结算战斗（ER-6-11d d2-a）
	XW_TICK(XWBattle::FinishRound(*this));
	XW_TICK(XWCombat::TickCombat(*this));
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：准神交战掉的神性从国库扣、再对齐国库（用户 11-11）
	XW_TICK(XWCombat::TickPeriodic(*this));   // 持续效果跳一次：动摇掉神性、休整回兵（d2-d）
	XW_TICK(XWCombat::DispatchRoundEnd(*this));   // 回合结束：交战中的人身上监听它的触发器跑（ER-6-11g c6，雪刃近身）
	XW_TICK(XWCombat::ExpireDisengaged(*this));   // 维持到脱离交战的效果：脱离了就移除（ER-6-11g c3c）
	XW_TICK(Effects.TickRounds());   // 术式状态过一个世界回合（ER-6-11d d2-c）
	XW_TICK(XWMonsters::TickNests(*this));   // 巢穴：开局 / 定期刷、补斥候、袭击放怪（ER-6-11d d4-d）
	XW_TICK(XWSequence::TickServe(*this));   // 侍奉：圣地的专家对主信的神 +1（司祭的晋升条件，3c-2c）
	XW_TICK(XWBuildingPosts::TickTurn(*this));   // 建筑岗位：在岗的人加熟练、静修（3d-4；拜师挪到入门 B3-5）
	XW_TICK(XWSequence::TickCondense(*this));   // 凝聚：人的神性上限慢慢往上提，花他那座城的库里的神性（第一版落地 L5a-3）
	XW_TICK(XWDivinityFlow::TickGods(*this));   // 神自己恢复神性、信徒供奉；神性 0 的陨落（第一版落地 L5a-2）
	XW_TICK(XWGaze::TickTurn(*this));   // 神注视：按神所爱的原始欲望积累注视度、到线就注视（重做落地 3c-2a）
	XW_TICK(XWSequence::TickGodPick(*this));   // 神挑：旧日挑本途径注视最深的天使，被挑中的结了果实、带够叶子就容纳成准神（2.0 落地 B6-7）
	XW_TICK(XWMissionary::TickPreaching(*this));   // 传教进度 +1、满了判定（ER-6-11e b；在战斗之后，这回合进入战斗的会被打断）
	XW_TICK(XWCityDefense::TickSieges(*this));   // 城里的人脱战了、城还在手里 → 守住了城（补完 C3c）

	XW_TICK(XWSequence::TickMythicForms(*this));   // 准神神话形态烧理性（响动 2026-11-07 删，D1-1）
	XW_TICK(XWDisasters::TickTurn(*this));   // 灾害：洪水、旱灾、瘟疫的判定与传（回合 ② 全体结算，第一版落地 L7c）

	// 外神（2.0 落地 B9-4）：外层开口后排队落地，在地上的（含降临的旧日）每年祸害周围的城
	XW_TICK(XWOuterGods::TickArrivals(*this));
	XW_TICK(XWOuterGods::TickHarm(*this));
	XW_TICK(XWUltimates::TickYear(*this));   // 大招：去年的神话形态关掉、别国准神照性格判要不要放（2.0 落地 B9-7、B9-8）
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：进神战前对齐国库（用户 11-11）
	XW_TICK(XWGodWar::TickYear(*this));   // 神战：结算每一场、别国照规则兜底组队（2.0 落地 B9-5）
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：神战里神挨的打从国库扣（用户 11-11）

	// 族群与营地（第一版落地 L5c，取代游荡）：队散了的放回地图、开国者走向城址、信徒与认同够了的人排进入城队列、营地吃饭

	// ⭐⭐ 呓语（XY-5）—— ⚠️ 放在逼近**之后**：
	//    ⭐ 这一回合刚降临、刚投影的神，当回合就开始发呓语。
	//    ⚠️ 放在前面的话，每位神都会白白少影响一回合 ——
	//       ⭐⭐ 而那点差别**看不出来**，只会让"满 10 回合"变成 11。
	//    ⚠️ 也在文明诞生**之前**：满 10 回合的人这一回合就该能去建城（XY-7）。

	// ⭐⭐ 文明的生与灭（M6.6-4，L1-0）——
	//    ⚠️ 放在外神逼近**之后**：这一回合刚降临的神有可能立刻被信奉。
	//
	// ⭐⭐ 这一行接上的是 L1-0 那条循环的**最后一段**：
	//    「文明灭亡 → 神无主 → ⭐ **诞生新文明重新信仰它**」——
	//    ⚠️ 在此之前 `AddCivilization` 只在世界初始化时被调过，
	//       那条循环一直是断的，⭐ 而断得**不报错**。
	// 年龄与寿命（玩家介入 A-3h）：长岁、老死。放在文明的生与灭之前：老死空了的文明这回合就解散
	XW_TICK(XWEntry::TickYear(*this));   // 入门：去年满 12 岁、今年刚开始工作的人拜师（2.0 落地 B3-5；在长岁之前）
	XW_TICK(XWAging::Tick(*this));
	XW_TICK(XWPersonaTags::TickYear(*this));   // 角色词条：满 12 岁的抽出身与随机、后天的到了就得（2.0 落地 B3-9；长岁之后）
	if (XWAging::IsNewYear(*this))   // 每年结算的唯一入口（关系网络卡「模块分工」）；放在衰老之后，老死的人已经送走
	{
		XW_TICK(XWBonds::TickYearTogether(*this));   // 人际：相处、爱慕
		XW_TICK(XWLoyalty::TickYearPressure(*this));   // 倒戈：驻军压服（畏惧在立场算忠诚之前写进去，1e-2c）
		XW_TICK(XWAuthority::TickYear(*this));   // 名分：本国人对王的尊敬或轻蔑（L3a-2；同样在立场算忠诚之前）
		XW_TICK(XWMissionary::TickKinFaith(*this));   // 人传人：同城、同族群里在乎的人的信仰（第一版落地 L5c；立场的年度结算之前）
		XW_TICK(XWDivineState::TickYearSameFront(*this));   // 同一阵线：主信古神的人对犹格文明认同 +（L5c）
		XW_TICK(XWStances::TickYear(*this));   // 立场：信仰、认同、忠诚的漂移
		XW_TICK(XWSerenity::TickYear(*this));   // 民心：设施来源给市民喜悦、民心档对认同的加减（1e-1）
		XW_TICK(XWLoyalty::TickYearJudge(*this));   // 倒戈：邻国吸引、本国照料写进认同，再抵抗、投票、倒戈、散伙（1e-2）
		XW_TICK(XWNetwork::TickFade(*this));   // 关系网络：淡忘（所有种类）
		XW_TICK(XWNetwork::TrimAcquaintances(*this));   // 熟人圈：每人约 50 个活人，超出的清最淡的（2.0 落地 B4-1）
		XW_TICK(XWGaze::RefreshBoons(*this));   // 神注视：注视度回落了的收回恩赐（3c-2b）
		XW_TICK(XWGaze::TickGifts(*this));   // 神的恩赐：被注视的人神性上限 +（第一版落地 L5a-3）
		XW_TICK(XWPacts::TickYear(*this));   // 盟约：朝贡、藩属的人心与独立、借贷还款、被威胁的王找盟友（第一版落地 L7a）
		XW_TICK(XWCaptives::TickYear(*this));   // 囚：原国关系值、规则兜底招降（第一版落地 L7b）
		XW_TICK(XWRomance::TickYear(*this));   // 情爱：恋人同伴的年数、仰慕、情欲、结义、被冷落、嫉妒、殉情、禁忌之恋、收养（第一版落地 L6；身份线之前：挚爱读恋人的年数）
		XW_TICK(XWBonds::TickYearBonds(*this));   // 人际：身份线
		XW_TICK(XWFamily::TickYear(*this));   // 家族：配对、离婚（第 2 步 2b；身份线之后：今年刚成的恋人今年就能配）
		XW_TICK(XWBuildingPosts::TickYear(*this));   // 建筑岗位：朝见、方尖碑信仰场所（3d-4）
		XW_TICK(XWOffices::TickYear(*this));   // 官职：告老、补缺（2.0 落地 B7-3）
		XW_TICK(XWInstitutions::TickYear(*this));   // 机构每年办事：审计院巡察……（B7-4）
		XW_TICK(XWFactions::TickYear(*this));   // 派系：谁入、头领、空了的散（L3d-5；职位之后）
		XW_TICK(XWLoyalty::TickYearPacify(*this));   // 攻下的城：怀柔、教化在管的结算（5k）
		XW_TICK(XWRevenue::TickYear(*this));   // 上交：档的人心、年账翻页并发「年账」（L4；奏章之前，年终奏报读它）
		XW_TICK(XWGodKingdom::SyncAll(*this, true));   // 神国：年账之后对齐国库、国库回正的扶起来、灭国的陨落（用户 11-11）
		XW_TICK(XWMemorials::TickYear(*this));   // 奏章：年终奏报、请安、弹劾、告老、请愿、情爱（L3c；年头别的结算之后）
		XW_TICK(XWOracles::TickYear(*this));   // 神谕：犹格对主角的不满回落、满了反噬（模板神谕 2026-11-07 删，D1-7）
	}

	XW_TICK(XWCivBirth::TickCivilizationBirth(*this));

	// ⭐⭐ AI 建城（M6.8）——
	//    ⚠️⚠️ 在此之前**没有任何东西让已有的文明去建城**，
	//       ⭐ 600 回合长跑跑出「城市数峰值 = 0」才发现（第 13 次不报错地关着）。
	//    ⚠️ 放在文明诞生**之后**：这一回合刚诞生的文明也该轮到它建城。
	// ⚠️⚠️ **没有任何东西会去建城** —— 🔗 旧 H-53。

	// ⭐ 途径养成推进（M6.3-3）——
	//    ⚠️ 放在城市结算**之后**：这一回合刚上岗的人应该算数。
	// ⭐⭐ 2026-09-21：原本每回合推进途径养成进度 —— 养成整套已废除。

	// ⚠️⚠️ **没人承载神性、没人晋升** —— ⭐ 国库的神性堆着没人接，
	//    也没有人去突破。🔗 旧 H-53。

	// ⭐ 采集冷却推进（M5.1）。
	// ⚠️ 放在城市结算**之后**：这一回合刚采过的地块要从下一回合才开始倒数，
	//    否则冷却会白白少一回合。

	// 改良：派人去修是一桩差事（第一版落地 L2a-5b），在下面国库之后、差事推进之前查修的人还在不在那一格

	// ⚠️⚠️ **没人采集安抚物、没人捡地上的道具、没人救伤员** —— 🔗 旧 H-53。

	// ⭐ 贸易路线（M5.3）：商人走路、停留产出、踩出道路、渗透、回家
	if (bAITradePlanning && !AIParams.bRuleAI)   // 规则兜底开着时由城主下令开商路（AI c3）
	{
		XW_TICK(XWTrade::TickTradePlanning(*this));
	}
	XW_TICK(XWTrade::TickTradeRoutes(*this));

	// ⭐ 补城主（2026-09-26 接上 —— 在此之前 `TickSuccession` 从来没被调用过，
	//    城主死了就一直空着）。⚠️ 放在忠诚度之前：忠诚度要读城主。
	XW_TICK(XWGovernor::TickSuccession(*this));
	XW_TICK(XWInstitutions::TickTurn(*this));   // 机构：星亮了衙门建成、立机构，新旧交替（2.0 落地 B7-2）
	XW_TICK(XWOffices::TickTurn(*this));   // 城主的职位对上（5g：长老补职位、禅让制君王派武将谋臣）
	XW_TICK(XWLoyalty::TickTurnPacify(*this));   // 攻下的城：AI 按城主性格下令怀柔 / 镇压 / 教化（5k）

	// ⭐ 区域项目与皈依（2026-09-26，ER-6-6）：祭祀换神性、有结果型项目走一回合；
	//    祭坛上没有信仰的专家每回合对本文明的神信仰度 +，到 50 改信（重做落地 1h 挪进传教）
	XW_TICK(XWProject::TickProjects(*this));
	XW_TICK(XWSkillResearch::TickCopies(*this));   // 图纸抄本：进了没有这张图纸的国就用掉（第一版落地 L9c T1；项目之后：这回合抄出来的、上一回合买进来的都算）
	XW_TICK(XWCommerce::TickTurn(*this));   // 供需系数年头回落；到了回合开拍卖会（L9c T2、T5；规则兜底这回合开头出的价算数）

	// 术式槽（ER-6-11a d）：升了初阶、换了文明、表里删了的术式统一卸下
	XW_TICK(XWSkillSlots::TickValidate(*this));
	XW_TICK(XWAptitude::TickTurn(*this));   // 穿着装备的人重算加值（途径变了主属性打折跟着变；B6-23 删神赐定型）

	// 地上的东西（死者掉的装备等）：有文明的人站上去就捡，传回他文明最近的城（ER-6-11c d）
	XW_TICK(XWEquip::TickPickup(*this));
	XW_TICK(XWResources::TickGroundLoot(*this));   // 地上的资源堆（D-2a；L5b 从献祭挪来）

	// 探索（第一版落地 L5d，合并原挖宝与神迹闯关）：开局放探索点、走近发现、落叶之地探查与再落、各队的章节
	XW_TICK(XWExploration::TickTurn(*this));

	// 外交（w2）：议和提议过期、停战期到点回和平、厌战涨落
	XW_TICK(XWDiplomacy::TickDiplomacy(*this));
	XW_TICK(XWPacts::TickTurn(*this));   // 盟约：施压三段、召集到期、议和条款跟着提议（第一版落地 L7a）
	XW_TICK(XWMorale::TickTurn(*this));   // 心气：崩溃到期、战斗加的恐惧退一截、振奋到期（第一版落地 L7b）
	XW_TICK(XWCaptives::TickTurn(*this));   // 城破处置（规则兜底挑劫掠、屠城）、逃犯往国境外走（L7b）
	XW_TICK(XWAssassins::TickTurn(*this));   // 刺客走向目标、到了动手（L7b；在差事推进之前）

	// ⭐⭐ 犹格的理性 = 池子余额 —— ⚠️ **必须在状态推进之前**：
	//    ⭐ 下一行读的就是清醒度，而清醒度的分子正是这一栏。
	//    ⭐⭐ 人生出来 / 死掉都会动池子，所以这一栏**每回合都在变**。
	XW_TICK(SyncPlayerGodReason());

	// ⭐⭐ 神的状态推进（M6.2）—— 旧日 → 有限理性 → 古神，
	//    ⚠️ 而**特质在成为古神那一刻分化出来**。
	XW_TICK(XWDivineState::TickGodStates(*this));

	// ⭐⭐ 屏障（M6.6-R）——
	//    ⚠️ 紧跟在神的状态推进**之后**：首位古神就是在上一行诞生的。
	//    ⭐ 措辞是**撤去**不是破碎 —— 犹格的主动决策，堵不如疏。
	XW_TICK(XWOuterGods::TickBarrier(*this));
	XW_TICK(XWOuterGods::TickEndings(*this));   // 世界尽头：犹格失智、阿撒托斯苏醒（2.0 落地 B0-5、B0-7）
	XW_TICK(XWStoryEngine::OnWorldEnd(*this));   // 世界尽头的三种结局也拼本朝史（用户 11-15 第 49 问甲；终结莎布在前面神战结算里定）
	XW_TICK(XWAdam::TickYear(*this));   // 亚当在囚：往主角个人账透神性（2.0 落地 B1-8）
	XW_TICK(XWNyarlathotep::TickYear(*this));   // 奈亚附身：到年份挑一个关系紧张的国的王附几年，他的国对那一国记大怨（2.0 落地 B8-12）
	XW_TICK(XWYogAbilities::TickUnseal(*this));   // 主角的禁制：别国出了准神、亚当已救出就解开（2.0 落地 B1-5）
	XW_TICK(XWEra::TickGods(*this));   // 众神时代：同时活着的准神凑够就进（2.0 落地 B9-1；在解封之后，解封那一年就进）

	// ⑥ 国库累积与维护费 —— ⚠️ 金币/信仰/科技/文化/神性是文明级的，
	//    食物与生产力是城市级的，不进国库。
	XW_TICK(TickTreasuries());
	XW_TICK(XWRevenue::TickTurn(*this));   // 减免倒数、规则兜底的王给负了的城拨款（第一版落地 L4）
	XW_TICK(XWCityPlans::TickTurn(*this));   // 建城规划：建好的拿掉、排空了发事件（营建献策，L4-8）
	XW_TICK(XWImprove::TickTileWorks(*this));   // 修改良、砍伐的人离开那一格就放弃（L2a-5b）
	XW_TICK(XWErrands::TickTurn(*this));   // 差事往前推一截：进度、败露、到期（第一版落地 L1b；回合卡「各文明结算」）
	XW_TICK(XWRomance::TickTurn(*this));   // 美人计派去的人弄假成真（第一版落地 L6）
	XW_TICK(XWRules::TickJobErrands(*this));   // 传教、出征的差事跟外派工作对一遍（L3b-6）
	XW_TICK(XWEdicts::TickTurn(*this));   // 敕令：许诺到期、谋划判定、年号（第一版落地 L3b）
	XW_TICK(XWDialogue::TickTurn(*this));   // 对话：这回合开的关掉，还在等回答的照规则那一档（L8b-5）
	XW_TICK(XWPolicies::TickTurn(*this));   // 国策：分阶段推的那一条重算票、换政体作废（L3d-2）
	XW_TICK(XWFactions::TickTurn(*this));   // 派系：攒不满、递联名上书、反扑到期（L3d-5）
	XW_TICK(XWRules::TickDelegatedRescripts(*this));   // 代批的人批他那几组奏章（L3c-7）
	XW_TICK(XWMemorials::TickTurn(*this));   // 奏章：外交来书、留中失望、过期、学者献策（L3c）
	XW_TICK(XWAuthority::TickTurn(*this));   // 王：劳累与累死、精力补满、名分初值、传颂点数入账（第一版落地 L3a）
	XW_TICK(XWYogAbilities::TickTurn(*this));   // 犹格·索托斯的能力：这一回合的面板、预兆、亲临清掉（第一版落地 L5f）

	// ⑦ 🗑️ **「每回合恢复理性」这一步已摘除**（2026-09-19 语义反转）。
	//
	//   ⚠️⚠️ 旧模型：理性是燃料，每回合按天赋从全局池汲取；
	//      池空了就恢复不了 —— 犹格疯到极点，人类再也承载不住神性。
	//   ⭐⭐ 新模型：理性是**盒子**，出生时一次性划走，中间不增不减。
	//      ⭐ 「池空了人就接不住神性」这条**没有消失**，只是换了发生的时刻：
	//         ⚠️ 池子干了的时候，**后来出生的人盒子就真的小**
	//         （见 `XWReason::DrawCapacityFromPool`）。
}

float FXWWorld::ComputeMaxMovement(const FPerson& Person) const
{
	if (Person.IsMonster()) { return Person.MaxMovement; }
	const FPersonMovementParams& P = PersonMovementParams;
	const float Agility = Person.GetEffectiveAttribute(EAttribute::Agility);
	int32 Raw = 1;
	for (float Threshold : P.AgilityThresholds) { if (Agility >= Threshold) { ++Raw; } }
	float Move = (float)Raw;   // 只看敏捷（重做落地 3b：去掉序列范围，用户定）
	if (CanSequenceFly(Person.Rank)) { Move += P.FlyingBonus; }   // 会飞（序列表；与 GetMovementParamsFor 同一条线）
	return Move;
}

float FXWWorld::ComputeYearlyMovement(const FPerson& Person) const
{
	if (Person.IsMonster()) { return Person.MaxMovement; }
	const FPersonMovementParams& P = PersonMovementParams;
	const float Agility = Person.GetEffectiveAttribute(EAttribute::Agility);
	float Move = P.YearlyBase;
	for (float Threshold : P.YearlyAgilityThresholds) { if (Agility >= Threshold) { Move += P.YearlyStep; } }
	return Move;   // 会飞的平时不多走（用户 2026-11-08 照甲）
}

float FXWWorld::GetTurnMovement(FPersonHandle Handle) const
{
	const FPerson* Person = Entities.FindPerson(Handle);
	if (!Person) { return 0.0f; }
	if (Person->IsMonster()) { return Person->MaxMovement; }
	const bool bEngaged = XWBattleState::FindZoneOf(*this, Handle) != INDEX_NONE;   // 交战里一回合打几轮照旧按战斗移动力（B8 再定）
	const float Base = bEngaged || Person->MaxMovement <= 0.0f ? Person->MaxMovement : ComputeYearlyMovement(*Person);
	return Base + XWModifiers::Get(*this, FModifierTarget::OfPerson(Handle), TEXT("Movement")).Apply(0.0f);
}

void FXWWorld::RefreshAttributeBonuses()
{
	TArray<FPersonHandle> People;
	Entities.GetAllPeople(People);
	for (FPersonHandle H : People)
	{
		FPerson* P = Entities.FindPerson(H);
		if (!P) { continue; }
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			P->ModifierAttrBonus[A] = P->IsMonster() ? 0.0f
				: XWModifiers::Apply(*this, FModifierTarget::OfPerson(H), FName(*(FString(TEXT("Attr.")) + GetAttributeId((EAttribute)A))), 0.0f);
		}
	}
}

void FXWWorld::OnTurnBegin(int32 Turn, ETurnPhase Phase)
{
	ReseedRandom(Turn);   // 每条随机流按「世界种子 + 用途 + 回合」重新播种：上一回合谁多掷少掷，影响不到这一回合
	XW_TICK(RefreshAttributeBonuses());   // 效果骨架给的四维加值（5d-1）：一回合定一次
	PendingBargains.Reset();   // 讨价还价只在开条件的那一回合有效（1e-3b）

	XW_TICK(XWEvents::Prune(*this, AIParams.EventKeepTurns));   // 最近发生的事只留几回合（AI b5）

	// ⭐ 平地疾行（2026-09-26，ER-6-8 6-e · 星位图「造车」）：哪些文明会，先查一遍
	TSet<FCivilizationHandle> FlatlandDashCivs;
	Entities.ForEachCivilization(
		[this, &FlatlandDashCivs](FCivilizationHandle Handle, const FCivilization& Civ)
		{
			if (XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FlatlandDash"), Civ.Progress, GetTrees()))
			{
				FlatlandDashCivs.Add(Handle);
			}
		});

	// 恢复所有人的移动力
	Entities.ForEachPersonMutable(
		[this, &FlatlandDashCivs](FPersonHandle Handle, FPerson& Person)
		{
			// 移动力上限按序列与有效敏捷重算（2026-10-03）；怪物、亚当（不能动）保持原样
			if (!Person.IsMonster() && !XWAdam::IsImmobile(*this, Handle)) { Person.MaxMovement = ComputeMaxMovement(Person); }   // 在囚的亚当、看护者不动（2.0 落地 B1-8）

			// 平时一年 4 ~ 20 格、交战里按战斗移动力（2.0 落地 B5）；都加效果骨架 `Movement`
			Person.MovementLeft = GetTurnMovement(Handle);
			Person.AttacksLeft = CombatParams.AttacksPerTurn;   // ER-6-11d d1-b

			if (!Person.IsOnMap() || Person.Rank >= ESequenceRank::Angel) { return; }   // 城里的人、飞行的不管
			const FTile& Tile = GetMap().GetTile(Person.TileIndex);
			// 回合开始人在水上移动力只有 1 的规则 2.0 落地 B2 删了（航海：在海上畅行无阻）
			if (Tile.IsWater()) { return; }

			// ⭐ 2026-09-26（6-e）：站在平地（起伏分类，不看真实坡度）、脚下没有树林 / 雨林 → 本回合 +1。
			//    沼泽算平地（规则原文只排除树林、雨林、丘陵）
			if (Tile.Elevation == EElevationType::Flat
				&& Tile.Feature != EFeatureType::Forest && Tile.Feature != EFeatureType::Rainforest
				&& FlatlandDashCivs.Contains(Person.Civilization))
			{
				Person.MovementLeft += 1.0f;
			}
		});

	XW_TICK(XWExploration::HoldLost(*this));   // 落叶之地迷了路的：这一年回不了城（2.0 落地 B6-11）

	// 重置之后分战斗区域、排出手队列：玩家在「回合开始」之后、结算之前行动（`RunTurns` 停在下一回合的回合开始）；
	// 队首的失控者与自由的失控者这时就动手（ER-6-11d d2-a）
	XW_TICK(XWDomains::BeginRound(*this));   // 领域：到回合数的收起、常驻效果按站位重算（第 4 步 4e-2a）
	XW_TICK(XWCombat::DispatchRoundBegin(*this));   // 每回合开始的触发器跑（4e-2a）
	XW_TICK(XWBattle::BeginRound(*this));

	// 回合开始统一刷新一次视野。
	// 移动时也会即时刷新，这里是兜底 —— 地形被改变、有人死亡等
	// 不经过移动接口的变化，靠这一次收拢。
	RefreshAllKnowledge();

	// 「前往」的人接着走（玩家介入 A-6a）：移动力已重置、视野已刷新，在规则之前（玩家下令的那个时间点）
	XW_TICK(XWMoveOrders::TickGoals(*this));
	XW_TICK(XWRelocation::TickTurn(*this));
	XW_TICK(XWAbyss::TickAdrift(*this));   // 漂流：被吞舟渊卷到海上的人往陆地漂、挨到了上岸（内容审核第 9 批）   // 搬家：路上的人到了进城；新的一年住不下、没活干的人搬去本国有空的城（2.0 落地 B5-7；同样在规则之前）
	XW_TICK(XWMorale::FollowLeaders(*this));   // 小队的队员跟到队长身边（第一版落地 L7b）

	// 规则兜底（AI 第 c 步）：和玩家行动同一个窗口——移动力重置、交战排好、视野刷新之后，结算之前。
	// 开着大模型时先停在这里，等大模型下完令由表现层调 `RunHeldRules` 补跑（g2）
	if (bHoldRuleAI) { bRuleAIPending = true; }
	else
	{
		XW_TICK(XWRules::RunTurn(*this));
		XW_TICK(XWStoryEngine::Resolve(*this, /*bTurnStart*/ true));   // 碎片剧情：规则兜底跑完那一刻结算（A-3f1）
	}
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
		EYieldType::Gold, EYieldType::Divinity };

	TArray<FCivilizationHandle> Civs;
	Entities.GetAllCivilizations(Civs);
	XWHoldings::MergeCapitals(*this);   // 刚成为首都的城：余额并进国库（L4-1）

	for (FCivilizationHandle CivHandle : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(CivHandle);
		if (!Civ)
		{
			continue;
		}

		const FYields CivYields = ComputeCivilizationYields(CivHandle);

		// 每座城的产出进这座城的库（首都 = 国库，第一版落地 L4-1）；神性不从神身上抽（L5a-2）
		TArray<FCityHandle> YieldCities;
		Cities.GetCitiesOf(CivHandle, YieldCities);
		TMap<FCityHandle, FYields> Earned;   // 这回合每座城实际进账多少（上交按它，L4-2）
		for (FCityHandle YieldCity : YieldCities)
		{
		const FYields CityYields = ComputeCityYields(YieldCity);
		for (EYieldType Yield : TreasuryYields)
		{
			float Amount = CityYields.Get(Yield);

			// 城的神性产出直接来自阿撒托斯，不扣任何神（第一版落地 L5a-2，用户定；原来从本国主神身上抽、神给不出就少进）

			XWHoldings::Earn(*this, FHolder::OfCity(YieldCity), Yield, Amount, TEXT("CityYield"));
			Earned.FindOrAdd(YieldCity).Add(Yield, Amount);
		}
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
			XWSkillResearch::TickCivilization(*this, CivHandle, Gained);
		}

		// --- ⭐ 三棵树的研究（M4）---
		TickResearch(CivHandle, CivYields);

		// --- ⭐ 维护费（L3-2）---
		//
		// ⚠️ 金币耗尽时强制拆建筑。经济压力是真实约束，
		//    也是玩家介入的杠杆 —— **搞垮敌国的经济**。
		// L4-1：楼与区域的维护从本城的库扣；人的维护从他所在（在地图上 = 出发）的城扣，没有城的从国库扣
		TArray<FCityHandle> CivCities;
		Cities.GetCitiesOf(CivHandle, CivCities);
		for (FCityHandle City : CivCities)
		{
			XWHoldings::Spend(*this, FHolder::OfCity(City), EYieldType::Gold, Districts.GetCityGoldMaintenance(City), TEXT("Maintenance"));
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
				if (const FPerson* Person = Entities.FindPerson(PersonHandle))
				{
					FCityHandle Home = Cities.GetCityOf(PersonHandle);
					if (!Home.IsSet()) { Home = Person->FromCity; }
					const FCity* HomeCity = Cities.Find(Home);
					const FHolder Payer = HomeCity && HomeCity->Civilization == CivHandle ? FHolder::OfCity(Home) : FHolder::Treasury(CivHandle);
					const float UpkeepPct = XWModifiers::Get(*this, FModifierTarget::OfPerson(PersonHandle), TEXT("UpkeepPct")).Percent;   // 人人可登的阶梯（内容审核第 5 批）
					XWHoldings::Spend(*this, Payer, EYieldType::Gold, XWCombatStats::GetUpkeepFor(*Person, CombatParams) * FMath::Max(0.0f, 1.0f + UpkeepPct / 100.0f), TEXT("Upkeep"));
					// 差事工钱（L9c 货物流通收拢 G10）：在外办差事、外派工作的人每回合另拿一份；城里市民的工钱在城的结账里发。
					// 不再凭空发（内容审核第 8 批，D7-4 第三节）：从这桩差事的受益人转给他（王下的是国库），没写受益人的从本国国库；付不出照样转、库成负数算欠饷
					const float ErrandWage = XWParams::Get<FRevenueParams>().ErrandWage;
					if (ErrandWage > 0.0f && !Person->IsMonster() && XWErrands::IsOccupied(*this, PersonHandle))
					{
						const FErrand* Job = XWErrands::FindActiveOf(*this, PersonHandle);
						const FHolder WagePayer = Job && Job->Beneficiary.IsSet() ? Job->Beneficiary : FHolder::Treasury(CivHandle);
						XWHoldings::Transfer(*this, WagePayer, FHolder::OfPerson(PersonHandle), EYieldType::Gold, ErrandWage, TEXT("ErrandWage"));
					}
				}
			}
		}

		// 城结完账：发俸、上交（截留、贪）、城库负了几回合（第一版落地 L4）
		for (FCityHandle City : CivCities)
		{
			const FYields* E = Earned.Find(City);
			XWRevenue::SettleCity(*this, City, E ? *E : FYields());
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
		if (XWHoldings::Get(*this, FHolder::Treasury(CivHandle), EYieldType::Gold) < 0.0f)
		{
			// ⚠️ 只记一次「第一次欠债」，⭐ 免得每回合刷屏
			if (!Civ->bInGoldDebt)
			{
				Civ->bInGoldDebt = true;
				UE_LOG(LogTemp, Log,
					TEXT("[XW] Civilization %s is in debt (treasury %.1f gold); forced demolition is off, so buildings stay, but the debt cannot be repaid yet."),
					*Civ->Name, XWHoldings::Get(*this, FHolder::Treasury(CivHandle), EYieldType::Gold));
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
	// 城心不再记一格楼（2.0 落地 B5）：王座是首都本身（`XWBuildingTiles::CityHasBuilding`、`BuildingModifiers` 认首都），
	// 这里只把城心原来的地貌清掉（用户 2026-10-23 定）
	const FCity* CityData = Cities.Find(City);
	if (CityData && GetMap().GetTile(CityData->CenterTile).Feature != EFeatureType::None && GetMap().GetTile(CityData->CenterTile).Feature != EFeatureType::Volcano)
	{
		GetMapMutable().SetFeature(CityData->CenterTile, EFeatureType::None);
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
		// 规则兜底开着、有王：研究由王下令（AI c2），这里不再替他挑
		// 犹格之国（玩家操控）在临世交给王之前也由这里代选，研究不再空着停下（2.0 落地 B6-16，C1 再交给王）
		const bool bKingDecides = AIParams.bRuleAI && Entities.FindPerson(GetKingOf(CivHandle)) && !IsPlayerControlled(CivHandle);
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
			LastResearchReport.Completed.Add(Completed);
			FWorldEvent Done;   // 最近发生的事（AI b5）
			Done.Kind = EWorldEventKind::ResearchDone;
			Done.Civ = CivHandle;
			Done.Id = Completed;
			XWEvents::Note(*this, MoveTemp(Done));
			Civ = Entities.FindCivilization(CivHandle);
		}
	}

	// --- 体制 ---（2.0 落地 D2-7：政体固定一套，不选不换；这里只补建体制的组织）
	XWRegime::EnsureOrganization(*this, CivHandle);

	// 时代不再由星位图推进（重做落地 3a：全世界共用，由晋升推进，`XWEra`）
}

/** 地块变了 → 周围的区域相邻加成标脏（魅力 L2a-5a 删了，这里只剩相邻加成） */
void FXWWorld::OnTileChangedForAdjacency(int32 TileIndex, ETileChangeFlags Changes)
{
	// 区域相邻加成删了（D3-3），楼格没有相邻缓存（2.0 落地 B5）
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
		GetTypeHash(WorldSeed), GetTypeHash(Person));

	FRandomStream Stream(Seed);

	// ⚠️⚠️ 性别要**按这个人真实的性别**传 —— ⭐ 否则女性会长胡子。
	//    ⚠️ 查不到人时退回男性：⭐ 那是"这个句柄已经失效"的情况，
	//       此处不该因此崩，但外观本身也就无所谓了。
	const FPerson* Who = Entities.FindPerson(Person);
	const EGender Gender = Who ? Who->Gender : EGender::Male;

	return Appearances.Add(Person, XWAppearance::Roll(Stream, Gender));
}
