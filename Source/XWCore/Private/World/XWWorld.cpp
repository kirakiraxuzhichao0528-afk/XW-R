// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "Core/XWLog.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/PersonTemplate.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/WorldMapBuilder.h"
#include "Movement/MovementRules.h"
#include "Progress/ProgressTree.h"
#include "Story/StoryEngine.h"
#include "World/Adam.h"
#include "World/Chronicle.h"
#include "World/Experience.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Pantheon.h"
#include "World/ReasonPool.h"
#include "World/Rules.h"
#include "World/Sequence.h"
#include "World/WorldEvents.h"
#include "World/WorldVision.h"

FXWWorld::FXWWorld()
{
	// 规则数值从 `Params.csv` 拷一份；之后测试 / 命令改的是世界自己这一份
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
	AIRecords = FWorldAIRecords();   // 规则兜底的决策记录与个人目标的记账
	Entities.Reset();
	Cities.Reset();
	Districts.Reset();
	Gods.Reset();
	YogBarrier.Reset();   // 屏障重新立起来
	Adam = FPersonHandle();   // 亚当只在真开局才有
	AdamState = FWorldAdam();
	Nyarlathotep = FNyarlathotepState();
	LastCityFoundedTurn = -1000;   // AI 建城的冷却
	BattleZones.Reset();
	bAdvancingBattleZones = false;
	MonsterNests.Reset();
	NextNestTurn = INDEX_NONE;
	Effects.Reset();
	Items.Reset();
	XWItems::TouchPlacement();   // 按城库存的缓存作废
	TurnManager.Reset();
	Occupancy.Reset();
	Knowledge.Reset();
	ReasonPool.Initialize(XWParams::Get<FReasonPoolParams>().Total);
	WorldSeed = 0;
	ReseedRandom(0);
}

void FXWWorld::ReseedRandom(int32 Turn)
{
	for (int32 P = 0; P < static_cast<int32>(EXWRandom::Num); ++P)
	{
		RandomStreams[P].Initialize(XWRandom::Seed(WorldSeed, static_cast<uint32>(P), static_cast<uint32>(Turn)));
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

	// 校验开局约束。失败时把原因喊出来 —— 静默 return 的症状是
	//    「少了一个文明」，不报错、极难定位。
	const FWorldGenValidation GenCheck = GenResult.Validate();
	if (!GenCheck.bOk)
	{
		UE_LOG(LogXWCore, Error,
			TEXT("[XW.World] World generation validation failed: %s"), *GenCheck.Reason);
		return;
	}

	const FHexGrid& Grid = GetGrid();
	const int32 Width = Grid.GetWidth();
	const int32 Height = Grid.GetHeight();

	// 结算用的随机流与地图种子挂钩，保证整局可复现
	WorldSeed = Context.GetParams().Seed ^ 0x5EED5EED;
	ReseedRandom(0);
	XWStoryEngine::Reset(*this, Context.GetParams().Seed);   // 碎片剧情：清空，随机流按地图种子定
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

		// 在起始点周围找可站的格子放人：由内向外一圈圈找，前两圈顺序不变；山湖多、两圈放不下时再往外，最远 8 圈（场景小图上出生点会挤在小块陆地上）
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

			// 造人唯一入口
			FPerson Person = XWPersonTemplates::RollDefault(Stream);
			Person.State = EPersonState::OnMap;
			Person.TileIndex = TileIndex;
			Person.MovementLeft = Person.MaxMovement;

			const FPersonHandle Handle = Entities.AddPerson(CivHandle, MoveTemp(Person));
			if (Handle.IsSet())
			{
				Occupancy.OnPersonMoved(Handle, INDEX_NONE, TileIndex);

				// ⚠️ 从犹格池划走容量 —— 不能凭空生成，否则守恒破掉
				if (FPerson* Spawned = Entities.FindPerson(Handle))
				{
					XWReason::DrawCapacityFromPool(*Spawned, ReasonPool);
				}
				++Placed;
			}
		}
	}

	// **这里刻意不给文明建城**：测试都假设直开局给的是「4 个人在地图上、一座城都没有」，好让测试自己去建城。
	//   「丢光城就解散」的判据是**曾经有过城**（`FCivilization::bEverHadCity`）——
	//      「**战败**」的定义是「曾经有、现在没了」，不是「没有」。
	//   ⏳ 直开局是测试用的作弊入口，它造出来的文明处在一个
	//      「还没建城」的过渡态，不是战败。

	// 造神并绑给文明。
	// ⚠️ 必须在文明都建好之后 —— 绑定是双向的。
	XWPantheon::CreatePantheon(*this, /*bBindToCivilizations*/ true);

	XWVision::RefreshAllKnowledge(*this);
}

/**
 * **真开局**—— 地球上什么都没有。
 *
 * ⚠️ 与 `InitializeFromGeneration` 的差别只有三处，但每一处都是设定：
 *
 * ```
 * ① 不造文明、不造人   「开局什么都没有」
 * ② 神全在场外         「只有犹格在地球上」
 * ③ 造亚当 + 开人类涌现 「第一批人类都是亚当生的」
 * ```
 */
void FXWWorld::InitializeNewGame(const FMapGenContext& Context)
{
	Reset();
	BindTurnHooks();

	XWWorldMapBuilder::Build(Context, GenResult);

	// 校验开局约束。失败时把原因喊出来 —— 静默 return 的症状是
	//    「少了一个文明」，不报错、极难定位。
	// ：真开局不查起始点 —— 回合 0 没有文明；改查「亚当有地方降生」
	const FWorldGenValidation GenCheck = GenResult.ValidateForNewGame(MovementParams);
	if (!GenCheck.bOk)
	{
		UE_LOG(LogXWCore, Error,
			TEXT("[XW.World] World generation validation failed: %s"), *GenCheck.Reason);
		return;
	}


	WorldSeed = Context.GetParams().Seed ^ 0x5EED5EED;
	ReseedRandom(0);
	XWStoryEngine::Reset(*this, Context.GetParams().Seed);   // 碎片剧情：清空，随机流按地图种子定
	ReasonPool.Initialize(XWParams::Get<FReasonPoolParams>().Total);

	// 造神谱 —— **不绑任何文明**（开局本来就没有文明）。
	//    于是所有神都在场外，只有犹格在场。
	XWPantheon::CreatePantheon(*this, /*bBindToCivilizations*/ false);

	// 犹格不投呓语圈：犹格文明只能由玩家操控，只从开局玩家选首都来，
	// 世界里不会有人因为听犹格的呓语去建犹格文明；无头长跑里因此没有犹格文明。犹格这位神照旧在（理性、理智线、响动）

	// --- 亚当：囚在树根，两位看护者（`SpawnAdam`）---
	XWAdam::SpawnAdam(*this);

	// 亚当开始生人 —— 直开局里这个开关是关着的
	CivBirthParams.bHumanEmergence = true;

	XWVision::RefreshAllKnowledge(*this);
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
	XWStoryEngine::Resolve(*this, /*bTurnStart*/ true);   // 碎片剧情：补跑完规则那一刻结算
}

void FXWWorld::AdvanceTurn()
{
	if (!TurnManager.IsGameStarted())
	{
		StartGame();
		return;
	}

	// 上回合停下的规则兜底还没补跑就推进：先补上（谁都不跳过），免得这回合少了规则那一步（兜底，正常流程不会走到）
	if (bRuleAIPending)
	{
		UE_LOG(LogXWCore, Warning, TEXT("[XW.World] Turn %d advanced before the held rules ran; running them first"), TurnManager.GetCurrentTurn());
		RunHeldRules(FRuleSkip());
	}

	XWStoryEngine::AutoChooseAwaiting(*this);   // 碎片剧情：玩家还没选的，替选第一项

	// 没有玩家操作要提交，直接放行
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

bool FXWWorld::KillPerson(FPersonHandle PersonHandle, FPersonHandle Slayer, FName Cause)
{
	FPerson* Person = Entities.FindPerson(PersonHandle);
	if (!Person)
	{
		return false;
	}

	XWExperience::OnDying(*this, PersonHandle, Cause);   // 故人：重要的人的一生记录永久留（在编年史记这次死之前判「上过编年史」）
	XWChronicle::NotePersonDied(*this, PersonHandle, Slayer);   // 编年史：王、城主、初阶及以上（C1），要在移除之前记
	XWEvents::NoteDeath(*this, PersonHandle, Slayer, Cause);     // 死亡通知（人际听：怀念、仇恨、血仇），也在移除之前

	Effects.RemoveAllOn(PersonHandle);   // 身上的术式状态跟着人一起没

	// 特质道具不转给杀死者：准神靠神挑与容纳仪式，特质只是称号（世界构造第五节「死去的神没有留下特质」）

	// --- 他身上的**道具**有去处 ---
	//
	//   ⚠️ 不处理的话安抚物随人消失，它们凝固的理性**离开账本**，守恒审计对不上。
	//   能被容纳的（特质）→ 转给杀死者；其余 → **掉在他死的那一格**；
	//      不在地图上就销毁，而销毁会把理性还给犹格。
	XWItems::DropAllOnDeath(*this, PersonHandle, Slayer);

	// 理性之树（世界观总纲第五节）：有主信的神，灵魂走得到那位神的所在，理性按 `Reason.SoulToGodShare`（0.3）被它吸收、其余回到树上；
	// 主信是犹格（犹格的理性就是池子）、没有主信、那位神已陨落的，理性回到树上。体内的神性消散（不散落，归于阿撒托斯）。
	// 顺序要紧：先把理性交出去，再移除实体，否则那份理性就永远丢了、守恒悄悄破掉
	{
		FGod* Receiver = Gods.Find(Person->MainGod);
		const bool bToGod = Receiver && !Receiver->bIsPlayerGod && Receiver->IsAlive();
		XWReason::ReturnAllReason(*Person, ReasonPool, bToGod ? &Receiver->Reason : nullptr, XWParams::Get<FReasonPoolParams>().SoulToGodShare);   // 灵魂上天：一部分给神，其余回池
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
		XWVision::RefreshKnowledge(*this, Civ);
	}
	XWNetwork::PruneDead(*this, FNetNode::Of(PersonHandle));   // 死人的关系簿只留家谱（放在最后：继承、悼念、隔代恩怨都读完了）
	return bRemoved;
}

FPersonHandle FXWWorld::GetRulerOf(FCivilizationHandle Civ) const
{
	if (!Civ.IsSet()) { return FPersonHandle(); }
	const FPersonHandle King = XWGovernor::GetMonarch(*this, Civ);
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

const FProgressTreeSet& FXWWorld::GetTrees() const
{
	return XWProgress::GetPlaceholderTrees();
}

FGodHandle XWPantheon::FindGodOf(const FXWWorld& World, FCivilizationHandle Civilization)
{
	FGodHandle Result;
	if (!Civilization.IsSet()) { return Result; }

	// ⚠️ 按槽位顺序找第一个 —— 确定性。神:文明 = 1:1，不会有第二个
	World.GetGods().ForEachGod(
		[&Result, Civilization](FGodHandle Handle, const FGod& God)
		{
			if (!Result.IsSet() && God.PrimaryBeliever == Civilization)
			{
				Result = Handle;
			}
		});
	return Result;
}

FName XWSequence::GetPathwayOf(const FXWWorld& World, FPersonHandle PersonHandle)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return NAME_None; }

	// 玩家单独指派过就用指派的
	if (!Person->AssignedPathway.IsNone())
	{
		return Person->AssignedPathway;
	}

	// --- **他自己信的那位神** ---
	//
	//   ⚠️ 这一条要排在「文明的神」**前面**：一个文明信几位神，排在后面的话
	//      `GetPathwayOf` 一律回答主神那条，同文明的人全员同途径，编译、测试都没反应。
	//   人仍单途径，跟他自己信的那位神走；「一个人修哪条路」与「他的文明能建哪些特色区域」是两件事。
	//
	// 这里**不校验**他信的神在不在文明的 `Gods` 里。
	//    因为合法情况就包括"他信的神文明并不信"：
	//       被呓语影响过、后来迁进别家城市的人正是这种。
	if (const FGod* Believed = World.GetGods().Find(Person->MainGod))
	{
		return Believed->Pathway;
	}

	// --- 兜底：跟着他的文明**主神**走 ---
	//
	//   只剩"他自己什么都不信"时才走到这里 —— 城市增长生出来的人
	//      就是这种（他没被任何呓语影响过，是文明自己长出来的）。
	//   没有这一档的话那批人**问不出途径**，
	//      ⚠️ 既不能修炼也不能上阵，是一批什么都做不了的活死人。
	if (const FGod* God = World.GetGods().Find(XWPantheon::FindGodOf(World, Person->Civilization)))
	{
		return God->Pathway;
	}

	// 谁也不信 —— 这是合法状态（外神还没靠近过他），不是错误
	return NAME_None;
}
