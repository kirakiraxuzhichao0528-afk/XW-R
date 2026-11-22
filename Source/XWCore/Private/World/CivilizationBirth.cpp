// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CivilizationBirth.h"
#include "World/Stances.h"
#include "World/Network.h"
#include "World/Governor.h"
#include "World/WorldMap.h"
#include "World/BattleState.h"
#include "Vision/CivilizationKnowledge.h"
#include "Entity/AppearanceTypes.h"

#include "Entity/PersonTemplate.h"
#include "Entity/CityRegistry.h"
#include "World/Chronicle.h"
#include "World/Combat.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonFactory.h"
#include "Entity/PersonTypes.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/DivinityFlow.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "World/CityDefense.h"
#include "World/WorldMovement.h"
#include "World/Pantheon.h"
#include "World/OuterGods.h"
#include "World/ResourceTypes.h"
#include "World/YieldTypes.h"
#include "Entity/GodTypes.h"
#include "Hex/HexGrid.h"
#include "Movement/HexPathfinder.h"
#include "World/WorldEvents.h"
#include "Core/XWText.h"
#include "World/Adam.h"
#include "World/Kin.h"
#include "Core/XWParams.h"
#include "Core/XWLog.h"

const TCHAR* GetCivBirthSeedName(ECivBirthSeed Seed)
{
	switch (Seed)
	{
	case ECivBirthSeed::Wildland:      return XWText::Ptr(TEXT("Enum.ECivBirthSeed.Wildland"));
	default:                           return XWText::Ptr(TEXT("Enum.ECivBirthSeed.Default"));
	}
}


namespace XWCivBirth
{

// ---------------------------------------------------------------------------
// ⚠️ 灭
// ---------------------------------------------------------------------------

bool IsCivilizationDefunct(FCivilizationHandle Civ, const FXWWorld& World)
{
	const FCivilization* Civilization = World.GetEntities().FindCivilization(Civ);
	if (!Civilization) { return false; }

	// ⭐⭐ **人死完** = 文明覆灭（2026-09-05 用户重新界定）。
	//
	// ⚠️⚠️ 早先这里还要求「而且没有城」—— ⭐ 于是**有城就永远不解散**，
	//    生产代码里一座无主之城都产生不出来。
	//    ⚠️ 这是第 12 次「系统不报错地关着」：`DisbandCivilization`
	//       写好了、测过了，可判据让它**永远不触发**。
	return Civilization->People.Num() == 0;
}

void GetUnclaimedCities(const FXWWorld& World, TArray<FCityHandle>& OutCities)
{
	OutCities.Reset();

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);

	for (FCityHandle Handle : All)   // ⚠️ 按槽位顺序 —— 确定性
	{
		const FCity* City = World.GetCities().Find(Handle);
		if (City && City->bUnclaimed) { OutCities.Add(Handle); }
	}
}

void GetFaithlessCities(const FXWWorld& World, TArray<FCityHandle>& OutCities)
{
	OutCities.Reset();

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);

	for (FCityHandle Handle : All)
	{
		const FCity* City = World.GetCities().Find(Handle);
		if (City && City->bFaithless) { OutCities.Add(Handle); }
	}
}

bool DisbandCivilization(FCivilizationHandle Civ, FXWWorld& World)
{
	const FCivilization* Read = World.GetEntities().FindCivilization(Civ);
	if (!Read) { return false; }

	const FString Name = Read->Name;

	// --- ⭐⭐ 它的城变成**无主之城** ---
	//
	//   ⚠️ 必须在删文明**之前**做：删掉之后就找不到"哪些城是它的"了。
	//   ⭐ 城不删 —— 用户原话：「人死完文明覆灭**城不灭**」。
	int32 Orphaned = 0;
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);

		for (FCityHandle Handle : Cities)
		{
			FCity* City = World.GetCities().Find(Handle);
			if (!City) { continue; }

			City->bUnclaimed = true;
			City->bFaithless = false;   // ⚠️ 两种状态互斥

			// ⚠️ 首都的身份留着 —— ⭐ 将来占领它的人接手的还是那座城，
			//    而"这座城曾经是谁的首都"是有叙事分量的。
			++Orphaned;
		}
	}

	// --- ⭐ 它的神进入**无主** ---
	//
	//   ⚠️ 神本身**不删**：它是一等实体，文明只是容器（L1-0）。
	//   ⭐ 用户的说法更具体：它**在天空游荡，等着被新的人来信仰**。
	World.GetGods().OnCivilizationLost(Civ);

	// --- ⚠️ 保险：万一还有人挂着，把理性还回池子 ---
	//
	//   ⭐ 正常路径上人已经死光了（那正是解散的判据）。
	//   ⚠️ 但直接 `RemoveCivilization` 会把残留者持有的理性**凭空销毁**，
	//      守恒当场就破，而且不报错 —— 所以这里补一道。
	{
		TArray<FPersonHandle> Doomed = World.GetEntities().FindCivilization(Civ)->People;
		for (FPersonHandle Person : Doomed)
		{
			World.KillPerson(Person);
		}
	}

	// --- ⚠️⚠️ 国库里的**神性**要有归宿（2026-09-08 补的守恒洞）---
	//
	//   ⭐⭐ 上面那道保险只补了**理性**（走 `KillPerson`）——
	//      ⚠️ 而 `RemoveCivilization` 会把这个文明的**国库**一起删掉，
	//      ⭐ 国库里的神性就此**凭空消失**，⚠️⚠️ 神性守恒当场破。
	//
	//   ⭐ 实测：长跑第 598 回合「文明4 人死完了」，
	//      ⚠️ 守恒误差 **525.876** —— 正是它国库里的神性。
	//
	//   ⭐⭐ 这个洞**一直都在**，只是在此之前**没有文明带着神性解散过** ——
	//      ⚠️ 又是「路径没被触达，洞就不存在」。
	//
	//   ⏳ 归宿定为**散逸**：⭐ 文明没了、城也没了，神性无处可去。
	//      ⚠️ 与「神陨落时释放神性」不同 —— 那里有弑神者和原文明可以分，
	//      ⭐ 这里两者都不存在了。
	{
		const FCivilization* Dying = World.GetEntities().FindCivilization(Civ);
		const float Left = Dying
			? XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Divinity) : 0.0f;

		if (Left > 0.0f)
		{
			UE_LOG(LogXWCore, Warning,
				TEXT("[XW.CivilizationBirth] Civilization %s dissolved; %.1f divinity in the treasury dissipates (no city or person to take it)."),
				*Name, Left);
		}
	}

	// 犹格文明人死完不再直接结束游戏：主角死了才是灭亡结局（第一版落地 L2d，听死亡通知在 `YogStart`）
	const bool bRemoved = World.GetEntities().RemoveCivilization(Civ);

	UE_LOG(LogXWCore, Log,
		TEXT("[XW.CivilizationBirth] Civilization %s has no people left: %d unclaimed cities remain, and its god starts wandering the sky."),
		*Name, Orphaned);

	// ⚠️ M8.5：进编年史 —— ⭐ 名字已经在 `Name` 里快照过了
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CivilizationFell;
		Entry.SubjectName = Name;
		Entry.Count = Orphaned;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	return bRemoved;
}

int32 ReapFallenGods(FXWWorld& World)
{
	// ⚠️ 先收集再处理 —— ⭐ 下面会删文明、改人的归属
	TArray<FGodHandle> Fallen;
	World.GetGods().ForEachGod(
		[&Fallen](FGodHandle Handle, const FGod& God)
		{
			if (God.State == EGodState::Fallen && God.PrimaryBeliever.IsSet())
			{
				Fallen.Add(Handle);
			}
		});

	int32 Reaped = 0;

	for (FGodHandle GodHandle : Fallen)
	{
		FGod* God = World.GetGods().Find(GodHandle);
		if (!God) { continue; }

		const FCivilizationHandle Civ = God->PrimaryBeliever;
		const FCivilization* Read = World.GetEntities().FindCivilization(Civ);
		if (!Read)
		{
			// ⚠️ 文明已经没了，只是绑定没解 —— ⭐ 补一刀解绑
			God->PrimaryBeliever = FCivilizationHandle();
			continue;
		}

		const FString CivName = Read->Name;
		const FString GodName = God->Name;

		// --- ⭐⭐ ⓪ 释放它的神性（M6.7-3）---
		//
		//   ⚠️ 必须在删文明**之前**：⭐ 其中 1/3 要留给原文明的国库。
		//   ⏳ 弑神者暂时传空 —— 🔗 战斗在 M7，那时才知道是谁动的手。
		XWDivinityFlow::ReleaseOnFall(GodHandle, World);

		// --- ⭐⭐ ① 它的人**变成无归属的人**（⚠️ 不是死掉）---
		//
		//   > 用户原话：「神死文明覆灭，**人不死**城不灭」
		//
		//   ⏳ 用户补充：「神死也会带来一系列负面效果，可能会死一部分的人」
		//      —— 🔗 后续细化，这一步先让人全都活着。
		int32 Orphans = 0;
		{
			TArray<FPersonHandle> People = Read->People;
			for (FPersonHandle Person : People)
			{
				if (World.GetEntities().ReassignPerson(Person, FCivilizationHandle()))
				{
					++Orphans;
				}
			}
		}

		// --- ⭐⭐ ② 它的城变成**无信仰之城** ---
		int32 Faithless = 0;
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);

			for (FCityHandle Handle : Cities)
			{
				FCity* City = World.GetCities().Find(Handle);
				if (!City) { continue; }

				City->bFaithless = true;
				City->bUnclaimed = false;   // ⚠️ 它有人，不是空城
				++Faithless;
			}
		}

		// --- ⚠️ ③ 文明这个壳删掉 ---
		//
		//   ⭐ 人已经摘干净了，所以这里不会连带杀人。
		World.GetGods().OnCivilizationLost(Civ);
		World.GetEntities().RemoveCivilization(Civ);

		++Reaped;

		UE_LOG(LogXWCore, Log,
			TEXT("[XW.CivilizationBirth] %s fell: civilization %s is destroyed, %d people survive (unaffiliated), %d cities become faithless."),
			*GodName, *CivName, Orphans, Faithless);
	}

	return Reaped;
}

// ---------------------------------------------------------------------------
// ⭐ 占领
// ---------------------------------------------------------------------------

int32 TickOccupation(FXWWorld& World)
{
	TArray<FCityHandle> Unclaimed;
	GetUnclaimedCities(World, Unclaimed);
	{
		// 无信仰之城也能被占（2026-10-02 用户定）：原来它没有任何出路
		TArray<FCityHandle> Faithless;
		GetFaithlessCities(World, Faithless);
		Unclaimed.Append(Faithless);
	}
	if (Unclaimed.Num() == 0) { return 0; }

	int32 Changed = 0;

	for (FCityHandle Handle : Unclaimed)   // ⚠️ 按槽位顺序 —— 确定性
	{
		const FCity* Read = World.GetCities().Find(Handle);
		if (!Read || Read->CenterTile == INDEX_NONE) { continue; }

		// ER-6-11d d3-0：市中心不能站了，改看城周围一格（方向顺序，每格站位顺序）
		TArray<FPersonHandle> Standing;
		{
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(Read->CenterTile, Around);
			Around.Insert(Read->CenterTile, 0);   // 旧存档里还站在市中心的人照样算
			for (int32 T : Around) { Standing.Append(World.GetOccupancy().GetPeopleAt(T)); }
		}
		if (Standing.Num() == 0) { continue; }

		// ⚠️ 按站位顺序取第一个 —— ⭐ 确定性优先于"随便挑一个"
		FCivilizationHandle NewOwner;
		FPersonHandle Comer;
		bool bAnyoneAtAll = false;

		for (FPersonHandle PersonHandle : Standing)
		{
			const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
			if (!Person) { continue; }

			bAnyoneAtAll = true;

			if (Person->Civilization.IsSet())
			{
				NewOwner = Person->Civilization;
				Comer = PersonHandle;
				break;
			}
		}

		if (!bAnyoneAtAll) { continue; }

		FCity* City = World.GetCities().Find(Handle);
		if (!NewOwner.IsSet() && City->bFaithless) { continue; }   // 已经是无信仰之城：只有有文明的人能占

		// 城里有人：看他们对来者的态度（重做落地 1e-2c-2，`C0-13`）——（对来者那国认同 + 对来者好感）÷ 2 的平均，够了才接纳
		TArray<FPersonHandle> Residents;
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && !P->Civilization.IsSet()) { Residents.Add(H); }
		}
		if (NewOwner.IsSet() && Residents.Num() > 0)
		{
			float Sum = 0.0f;
			for (FPersonHandle H : Residents)
			{
				const FNetNode Me = FNetNode::Of(H);
				Sum += 0.5f * (XWNetwork::Get(World, Me, TEXT("Identification"), FNetNode::Of(NewOwner))
					+ XWNetwork::Get(World, Me, TEXT("Affection"), FNetNode::Of(Comer)));
			}
			if (Sum / (float)Residents.Num() < World.CivBirthParams.ShelterAttitude) { continue; }   // 不接纳：要打下来才行
		}

		if (NewOwner.IsSet())
		{
			for (FPersonHandle H : Residents)   // 接纳：城里的人入籍
			{
				World.GetEntities().ReassignPerson(H, NewOwner);
				XWStances::Naturalize(World, H, NewOwner, World.CivBirthParams.ShelterIdentity, TEXT("Sheltered"));
			}
			if (Residents.Num() > 0)
			{
				FWorldEvent E;
				E.Kind = EWorldEventKind::Sheltered;
				E.City = Handle;
				E.Civ = NewOwner;
				E.Person = Comer;
				XWEvents::Note(World, MoveTemp(E));
			}
			City = World.GetCities().Find(Handle);
			// --- ⭐ 有文明的人走进去 → 城归那个文明 ---
			City->Civilization = NewOwner;
			City->bUnclaimed = false;
			City->bFaithless = false;

			// ⚠️ 它不该顶着"首都"的身份进别人家 —— ⭐ 除非那个文明还没有首都
			bool bOwnerHasCapital = false;
			{
				TArray<FCityHandle> Owned;
				World.GetCities().GetCitiesOf(NewOwner, Owned);
				for (FCityHandle Other : Owned)
				{
					const FCity* OtherCity = World.GetCities().Find(Other);
					if (Other != Handle && OtherCity && OtherCity->bIsCapital)
					{
						bOwnerHasCapital = true;
						break;
					}
				}
			}
			City->bIsCapital = !bOwnerHasCapital;
			XWGovernor::SyncMonarch(World, NewOwner);   // 君主坐镇首都（5b）

			const FCivilization* Civ = World.GetEntities().FindCivilization(NewOwner);
			UE_LOG(LogXWCore, Log,
				TEXT("[XW.CivilizationBirth] Unclaimed / faithless city %s was taken by %s."),
				*City->Name, Civ ? *Civ->Name : TEXT("?"));
		}
		else
		{
			// --- ⭐⭐ 只有无归属的人走进去 → 空城变成**无信仰之城** ---
			//
			//   ⚠️ 这一条是我从用户那句「其他文明**其他人**」推的。
			//   ⭐ 它把两种城串成一条链：
			//      空城 → 有人无神 → 找到神 → 新文明。
			City->bUnclaimed = false;
			City->bFaithless = true;

			UE_LOG(LogXWCore, Log,
				TEXT("[XW.CivilizationBirth] Unaffiliated people moved into unclaimed city %s; it is now a faithless city that lacks a god."),
				*City->Name);
		}

		++Changed;
	}

	return Changed;
}

// ---------------------------------------------------------------------------
// ⭐ 生
// ---------------------------------------------------------------------------

/** ⭐ 给新文明起个名 —— ⏳ 占位命名，⚠️ 但要看得出它是新生的 */
static FString MakeNewCivilizationName(const FGod& God, ECivBirthSeed Seed)
{
	// ⭐⭐ XY-8：神话古文明名（克苏鲁 → 拉莱耶 ……，用户 2026-09-21 定）
	const FString Ancient = XWPantheonContent::GetAncientCivilizationName(God.Pathway);
	if (!Ancient.IsEmpty()) { return Ancient; }

	// ⚠️⚠️ 表里没配 —— **出声**，并给一个一眼看得出是占位的名字。
	//    ⭐ 给个漂亮的默认名的话，新加的神会一直没人发现漏配了。
	UE_LOG(LogXWCore, Warning,
		TEXT("[XW.CivilizationBirth] %s (%s) has no ancient civilization name; using a placeholder."),
		*God.Name, *God.Pathway.ToString());
	return XWText::Fmt(TEXT("Name.PeopleOf"), TEXT("God"), FText::FromString(God.Name), TEXT("Seed"), FText::FromString(GetCivBirthSeedName(Seed)));
}

/** ⭐ 建一个空文明并绑上那位无主之神 */
static FCivilizationHandle MakeCivilizationFor(FGodHandle GodHandle,
	ECivBirthSeed Seed, int32 StartTile, FXWWorld& World)
{
	const FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return FCivilizationHandle(); }

	FCivilization Civ;
	Civ.Name = MakeNewCivilizationName(*God, Seed);
	Civ.StartTile = StartTile;

	const FCivilizationHandle Handle =
		World.GetEntities().AddCivilization(MoveTemp(Civ));
	if (!Handle.IsSet()) { return Handle; }
	XWHoldings::Set(World, FHolder::Treasury(Handle), EYieldType::Gold, World.InitialTreasuryGold, TEXT("Start"));

	World.GetKnowledgeSystemMutable().InitializeCivilization(Handle,
		World.GetGrid().GetWidth(), World.GetGrid().GetHeight());

	// ⭐⭐ 绑神 —— ⚠️ 这一步做完，「无主之神被重新信奉」那条循环才闭合。
	//    ⚠️⚠️ 绑定要维护**五个字段**（XY-1）：`FCivilization::PrimaryGod` /
	//       `Gods` 与 `FGod::PrimaryBeliever`，
	//       ⭐ 全由 `BindPrimaryFaith` 一处写，别在这里手写其中任何一半。
	World.GetGods().BindPrimaryFaith(GodHandle, Handle, World.GetEntities());

	// 开局不设政体：2.0 定线性制度、不换政体（原 ER-6-4 的「律令解锁部族」与「无冠」都删了）。

	return Handle;
}

/** ⭐ 这位神现在能被信奉吗 */
static bool CanBeBelieved(const FGod* God)
{
	// ⚠️ 场外的神信不了 —— ⭐ 它还没到。
	//    ⚠️ 犹格也不算无主（它是玩家自己）—— 那条挡在 `IsUnclaimed()` 里。
	return God && God->IsUnclaimed() && God->Presence != EGodPresence::Beyond && !God->IsBeyondOuter();   // 外层外的外神没有信徒（B9-3）
}

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 开国者选址建城（XY-7，2026-09-21）
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ 这里原先是三个函数：`RecruitNearby`、`FoundFromFaithlessCity`、`FoundInWildland`
//      （加上 `FindWildlandSiteNearPeople`）。⭐ 它们组成那条「每回合 4%」的路：
//      神按槽位挑、城址按槽位挑、附近的人**当场改信** —— 呓语完全没参与。
//   整条删掉，换成下面这些：文明只有「亚当生的始祖走到附近合适的地方建城」这一条路（2.0 落地 B1-11 起；原来是呓语信徒建城，呓语删了）。

/** ⭐ 半径内逐格基础产出按权重求和 */
static float SumWeightedYields(int32 Center, int32 Radius, const FXWWorld& World,
	float Food, float Production, float Science, float Culture,
	const FCivilizationKnowledge* Knowledge = nullptr, const FCivilizationProgress* Progress = nullptr)
{
	const FHexGrid& Grid = World.GetGrid();
	const FYieldTable& Table = FYieldTable::GetPlaceholder();   // ⭐ 与城市算产出同一张表

	TArray<int32> Disk;
	Grid.GetSpiral(Center, Radius, Disk);

	float Sum = 0.0f;
	for (int32 Cell : Disk)
	{
		if (!Grid.IsValidIndex(Cell)) { continue; }
		if (Knowledge && !Knowledge->IsExplored(Cell)) { continue; }   // 按认知看：没见过的格不计分（AI d3）
		// 资源显示（2026-09-26）：选址时还没有文明，谁也没研究过——看不见的资源当作不存在
		static const FCivilizationProgress NoProgress;
		const FYields Y = Knowledge
			? Table.ComputeTileYields(Knowledge->GetBelievedMap(), Cell, Progress ? Progress : &NoProgress)
			: Table.ComputeTileYields(World.GetMap(), Cell, &NoProgress);
		Sum += Food * Y.Get(EYieldType::Food)
			+ Production * Y.Get(EYieldType::Production)
			+ Science * Y.Get(EYieldType::Science)
			+ Culture * Y.Get(EYieldType::Culture);   // 信仰那一项 2026-11-08 随信仰产出删（D4-9）
	}
	return Sum;
}

namespace
{
	/** 城址分：Knowledge 为空 = 读真实地图（无文明的人建国）；不为空 = 按这个文明的认知看（AI d3） */
	float ScoreSiteImpl(int32 Site, const FXWWorld& World, const FCivilizationKnowledge* Knowledge, const FCivilizationProgress* Progress)
	{
	const FCivBirthParams::FSiteWeights& W = World.CivBirthParams.SiteWeights;
	const FHexGrid& Grid = World.GetGrid();
	const FWorldMap& Map = Knowledge ? Knowledge->GetBelievedMap() : World.GetMap();
	if (!Grid.IsValidIndex(Site)) { return 0.0f; }

	float Score = 0.0f;

	Score += SumWeightedYields(Site, W.RegionalRadius, World,
		W.RegionalFood, W.RegionalProduction, W.RegionalScience,
		W.RegionalCulture, Knowledge, Progress);
	Score += SumWeightedYields(Site, W.InnerRadius, World,
		W.InnerFood, W.InnerProduction, W.InnerScience,
		W.InnerCulture, Knowledge, Progress);

	if (FCityRegistry::HasFreshWaterAt(Site, Map, Grid)) { Score += W.FreshWater; }
	if (FCityRegistry::IsCoastalAt(Site, Map, Grid))     { Score += W.Coastal; }

	TArray<int32> Disk;
	Grid.GetSpiral(Site, W.RegionalRadius, Disk);
	for (int32 Cell : Disk)
	{
		if (!Grid.IsValidIndex(Cell)) { continue; }
		if (Knowledge && !Knowledge->IsExplored(Cell)) { continue; }
		const FTile& Tile = Map.GetTile(Cell);

		if (Tile.Feature == EFeatureType::Ice) { Score += W.Ice; }

		// 按认知看时只算认得出的资源
		const FResourceDefinition* Def = Knowledge
			? Knowledge->GetPerceivedResource(Cell, *Progress)
			: (Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr);
		if (!Knowledge && !Tile.Resource.IsValid()) { continue; }
		if (Knowledge && !Def) { continue; }

		// ⏳ 本作自定：「新资源」= 还没被任何城占有的资源格
		if (!World.GetCities().GetTileOwner(Cell).IsSet()) { Score += W.NewResource; }

		if (Def && Def->Class == EResourceClass::Strategic) { Score += W.StrategicResource; }
	}

	return Score;
	}
}

float ScoreCitySite(int32 Site, const FXWWorld& World)
{
	return ScoreSiteImpl(Site, World, nullptr, nullptr);
}

float ScoreCitySiteSeenBy(int32 Site, const FXWWorld& World, FCivilizationHandle Viewer)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(Viewer);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewer);
	if (!Civ || !Knowledge) { return 0.0f; }
	return ScoreSiteImpl(Site, World, Knowledge, &Civ->Progress);
}

int32 ChooseFounderSite(FPersonHandle FounderHandle, FXWWorld& World, bool bSkipOccupied)
{
	const FPerson* Founder = World.GetEntities().FindPerson(FounderHandle);
	if (!Founder || !Founder->IsOnMap()) { return INDEX_NONE; }

	const FHexGrid& Grid = World.GetGrid();
	const int32 Range = FMath::Max(1, World.CivBirthParams.FounderSearchRadius);   // 以他自己为中心（2.0 落地 B1-11）

	struct FCandidate { int32 Tile = INDEX_NONE; float Score = 0.0f; int32 Distance = 0; };
	TArray<FCandidate> Candidates;

	// 近处没有合法城址（海边、小岛）就把圈放大一倍再找，最多两次（2.0 落地 B1-11：始祖不再落在投影附近，落脚处可能偏）
	TArray<int32> Disk;
	for (int32 Grow = 0; Grow < 3 && Candidates.Num() == 0; ++Grow)
	{
	Grid.GetSpiral(Founder->TileIndex, Range << Grow, Disk);
	for (int32 Cell : Disk)
	{
		// ⭐⭐ 与建城**同一个**合法判定 —— ⚠️ 选址与建城各判一套的话，
		//    会出现「城址选得出来、走到了却建不成」（旧代码里专门有一条 Error 防这个）。
		if (!World.GetCities().IsValidCitySite(Cell, World.GetMap(), Grid, World.CityParams) || World.GetGenResult().TreeRootTiles.Contains(Cell))   // 树根不建城（2.0 落地 B1-11；B2 做成浮空地块）
		{
			continue;
		}
		// 等外人让出城址等超时了才会跳过有人的格；平时照评分挑最合适的（用户 2026-09-27 定）
		if (bSkipOccupied && Cell != Founder->TileIndex && !XWMovement::CanStandAt(World, FounderHandle, Cell)) { continue; }
		Candidates.Add({ Cell, ScoreCitySite(Cell, World),
			Grid.GetDistance(Founder->TileIndex, Cell) });
	}
	}

	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			if (A.Score != B.Score) { return A.Score > B.Score; }
			if (A.Distance != B.Distance) { return A.Distance < B.Distance; }
			return A.Tile < B.Tile;
		});

	// ⚠️ 从高分往下试，取第一个**走得到**的 —— ⭐ 另一块岛上的高分城址对他没用。
	//    ⚠️ 只试前 10 个：每试一个就是一次全图寻路，而 217 个候选全试一遍不值得。
	for (int32 Index = 0; Index < FMath::Min(40, Candidates.Num()); ++Index)   // 2.0 落地 B1-11：始祖偏爱海边，前十个常隔着水，多试几个
	{
		const int32 Tile = Candidates[Index].Tile;
		if (Tile == Founder->TileIndex) { return Tile; }

		const FPathResult Path = XWMovement::PlanPath(World, FounderHandle, Tile,
			/*bRespectMovementBudget*/ false);
		if (Path.bSuccess) { return Tile; }
	}

	return INDEX_NONE;
}

/** ⭐ 开国者站到城址上了：造文明、改挂人、建城。⚠️ 建不成就整个撤回 */
static bool FoundCivilizationAt(FPersonHandle FounderHandle, FXWWorld& World)
{
	FPerson* Founder = World.GetEntities().FindPerson(FounderHandle);
	if (!Founder) { return false; }

	const int32 Site = Founder->FounderSite;
	const FGodHandle GodHandle = Founder->MainGod;
	const FString FounderName = Founder->Name;

	const FCivilizationHandle Civ = MakeCivilizationFor(GodHandle,
		ECivBirthSeed::Wildland, Site, World);
	if (!Civ.IsSet()) { return false; }

	const FString CivName = World.GetEntities().FindCivilization(Civ)->Name;

	World.GetEntities().ReassignPerson(FounderHandle, Civ);
	{
		// 这位神别的没入籍的信徒跟着入籍（灭国后的幸存者回到重建的国，2.0 落地 B1-14）
		TArray<FPersonHandle> Followers;
		World.GetEntities().ForEachPerson([&Followers, GodHandle](FPersonHandle H, const FPerson& P) { if (!P.IsMonster() && !P.Civilization.IsSet() && P.MainGod == GodHandle) { Followers.Add(H); } });
		for (FPersonHandle H : Followers) { World.GetEntities().ReassignPerson(H, Civ); }
	}

	// ⭐ 用户定：**首都与文明同名**（拉莱耶文明的首都就叫拉莱耶）
	// ⭐⭐ 开国者本人就是这座城的第一任城主（Q-064）
	const FCityHandle City = XWCivBirth::FoundCityAt(World, Site, Civ, CivName, FounderHandle);

	if (!City.IsSet())
	{
		// ⚠️⚠️ 选址用的是建城同一个合法判定，走到这里说明两者之间**有别的条件不一致**
		//    （比如人数判定）—— ⭐ 出声，并把文明撤掉，别留一个无城文明。
		UE_LOG(LogXWCore, Error,
			TEXT("[XW.CivilizationBirth] Founder %s reached the site (tile %d) but could not found a city; civilization %s revoked."),
			*FounderName, Site, *CivName);

		World.GetEntities().ReassignPerson(FounderHandle, FCivilizationHandle());
		World.GetGods().OnCivilizationLost(Civ);
		World.GetEntities().RemoveCivilization(Civ);

		if (FPerson* Again = World.GetEntities().FindPerson(FounderHandle))
		{
			Again->FounderSite = INDEX_NONE;   // ⭐ 下回合重选
		}
		return false;
	}

	if (FPerson* Again = World.GetEntities().FindPerson(FounderHandle))
	{
		Again->FounderSite = INDEX_NONE;
	}

	const FGod* God = World.GetGods().Find(GodHandle);
	const FHexGrid& Grid = World.GetGrid();
	UE_LOG(LogXWCore, Log,
		TEXT("[XW.CivilizationBirth] %s at (%d, %d) founded %s; a civilization of %s is born."),
		*FounderName, Site % Grid.GetWidth(), Site / Grid.GetWidth(),
		*CivName, God ? *God->Name : TEXT("an unknown god"));

	// 新文明诞生不进编年史（2026-10-06 编年史重构 C1，用户定：不用了）

	return true;
}

/**
 * 城址上站着人、开国者上不去（2026-09-27 ER-6-11d d1-a：每格 1 人之后才会出现）。开国者先走到城址旁边（`Wandering`），挨着了：
 *   同一边（同文明，或都没文明但信同一位神）→ 让路：挪到旁边能站的空格，开国者**当场**走上城址（城址不变）
 *   外人 → 开国者挨着等，等满 `FounderWaitTurns` 回合再重选（跳过有人的格）
 * @return 城址现在空出来了（或本来就空）
 */
static bool ClearFounderSite(FPersonHandle FounderHandle, FXWWorld& World)
{
	FPerson* Founder = World.GetEntities().FindPerson(FounderHandle);
	if (!Founder || Founder->TileIndex == Founder->FounderSite) { return true; }
	if (XWMovement::CanStandAt(World, FounderHandle, Founder->FounderSite)) { Founder->FounderWaitTurns = 0; return true; }
	if (World.GetGrid().GetDistance(Founder->TileIndex, Founder->FounderSite) > 1) { return false; }   // 还没走到跟前

	// 站在城址上、挡着他的人
	TArray<FPersonHandle> Blockers;
	for (FPersonHandle Other : World.GetOccupancy().GetPeopleAt(Founder->FounderSite))
	{
		const FPerson* O = World.GetEntities().FindPerson(Other);
		if (Other != FounderHandle && O && O->IsStanding() && !XWBattleState::IsNonCombatant(World, Other)) { Blockers.Add(Other); }
	}

	const auto SameSide = [Founder](const FPerson& O)
	{
		if (Founder->Civilization.IsSet()) { return O.Civilization == Founder->Civilization; }
		return !O.Civilization.IsSet() && Founder->MainGod.IsSet() && O.MainGod == Founder->MainGod;
	};

	bool bAllFriendly = Blockers.Num() > 0;
	for (FPersonHandle Other : Blockers)
	{
		const FPerson* O = World.GetEntities().FindPerson(Other);
		if (!O || !SameSide(*O)) { bAllFriendly = false; }
	}

	if (bAllFriendly)
	{
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Founder->FounderSite, Neighbors);
		for (FPersonHandle Other : Blockers)
		{
			const FMovementCostParams Cost = XWMovement::GetMovementParamsFor(World, Other);
			for (int32 Tile : Neighbors)   // ⚠️ 网格邻格序 —— 确定性
			{
				if (!XWMovement::IsStandable(World.GetMap(), Tile, Cost) || !XWMovement::CanStandAt(World, Other, Tile)) { continue; }
				if (XWMovement::PlacePersonAt(World, Other, Tile))
				{
					UE_LOG(LogXWCore, Log, TEXT("[XW.CivilizationBirth] %s yields the site to founder %s, moving to tile %d"),
						*World.GetEntities().FindPerson(Other)->Name, *Founder->Name, Tile);
					break;
				}
			}
		}
		Founder = World.GetEntities().FindPerson(FounderHandle);
		if (Founder && XWMovement::PlacePersonAt(World, FounderHandle, Founder->FounderSite))   // 让开的同时就走上去，不留空档
		{
			Founder = World.GetEntities().FindPerson(FounderHandle);
			Founder->FounderWaitTurns = 0;
			return true;
		}
		return false;   // 邻格都满了：下回合再让
	}

	// 外人占着：等
	++Founder->FounderWaitTurns;
	if (Founder->FounderWaitTurns < World.CivBirthParams.FounderWaitTurns) { return false; }

	const int32 Old = Founder->FounderSite;
	const int32 New = ChooseFounderSite(FounderHandle, World, /*bSkipOccupied*/ true);
	Founder = World.GetEntities().FindPerson(FounderHandle);
	if (!Founder) { return false; }
	Founder->FounderSite = New;
	Founder->FounderWaitTurns = 0;
	UE_LOG(LogXWCore, Log, TEXT("[XW.CivilizationBirth] Founder %s site %d occupied by outsiders for %d turns: %s"), *Founder->Name, Old,
		World.CivBirthParams.FounderWaitTurns, New == INDEX_NONE ? TEXT("no valid site in range, wandering for now") : TEXT("site re-chosen"));
	return false;
}

// ---------------------------------------------------------------------------
// 始祖（2.0 落地 B1-11、B1-14）
// ---------------------------------------------------------------------------

namespace
{
	/** 挡在这一格上的人让一步（只有信同一位神、没入籍、站着的人让；外人不让） */
	bool FounderMakeWay(FXWWorld& World, FPersonHandle Walker, int32 Tile)
	{
		const FPerson* W = World.GetEntities().FindPerson(Walker);
		if (!W) { return false; }
		const TArray<FPersonHandle> Blockers(World.GetOccupancy().GetPeopleAt(Tile));
		for (FPersonHandle Other : Blockers)
		{
			if (Other == Walker) { continue; }
			const FPerson* O = World.GetEntities().FindPerson(Other);
			if (!O || O->Civilization.IsSet() || !O->IsStanding() || !W->MainGod.IsSet() || O->MainGod != W->MainGod) { return false; }
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(Tile, Around);
			const FMovementCostParams Cost = XWMovement::GetMovementParamsFor(World, Other);
			bool bStepped = false;
			for (int32 T : Around)   // 网格邻格序 —— 确定性
			{
				if (T == W->TileIndex || !XWMovement::IsStandable(World.GetMap(), T, Cost) || !XWMovement::CanStandAt(World, Other, T)) { continue; }
				if (XWMovement::PlacePersonAt(World, Other, T)) { bStepped = true; break; }
			}
			if (!bStepped) { return false; }
		}
		return true;
	}

	/** 朝这一格走（一格一格走，占位、移动力、视野都在 `MovePersonTo` 里） */
	bool FounderWalkToward(FPersonHandle Handle, int32 GoalTile, FXWWorld& World)
	{
		FPathResult Path = XWMovement::PlanPath(World, Handle, GoalTile, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
		const bool bAround = Path.bSuccess && Path.GetStepCount() > 0;
		if (!bAround) { Path = XWMovement::PlanPath(World, Handle, GoalTile, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ false); }
		if (!Path.bSuccess || Path.GetStepCount() == 0) { return false; }
		bool bMoved = false;
		for (int32 Step = 1; Step < Path.Tiles.Num(); ++Step)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || Person->MovementLeft <= 0.0f) { break; }
			if (!XWMovement::MovePersonTo(World, Handle, Path.Tiles[Step]))
			{
				if (bAround || !FounderMakeWay(World, Handle, Path.Tiles[Step]) || !XWMovement::MovePersonTo(World, Handle, Path.Tiles[Step])) { break; }
			}
			bMoved = true;
		}
		return bMoved;
	}

	/** 开国者朝城址走（城址有人站着：走到旁边等，让路与等待在 `ClearFounderSite`） */
	bool WalkFounder(FPersonHandle Handle, FXWWorld& World)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->FounderSite == INDEX_NONE || !Person->IsOnMap()) { return false; }
		int32 Goal = Person->FounderSite;
		if (Person->TileIndex != Goal && !XWMovement::CanStandAt(World, Handle, Goal))
		{
			const FHexGrid& G = World.GetGrid();
			if (G.GetDistance(Person->TileIndex, Goal) <= 1) { return false; }
			TArray<int32> Around;
			G.GetNeighbors(Goal, Around);
			const FMovementCostParams Cost = XWMovement::GetMovementParamsFor(World, Handle);
			int32 Best = INDEX_NONE, BestDistance = MAX_int32;
			for (int32 Tile : Around)
			{
				if (!XWMovement::IsStandable(World.GetMap(), Tile, Cost) || !XWMovement::CanStandAt(World, Handle, Tile)) { continue; }
				const int32 D = G.GetDistance(Person->TileIndex, Tile);
				if (D < BestDistance) { BestDistance = D; Best = Tile; }
			}
			if (Best == INDEX_NONE) { return false; }
			Goal = Best;
		}
		return Person->TileIndex != Goal && FounderWalkToward(Handle, Goal, World);
	}

	/** 这一格是不是这位神偏爱的地形（地形或地貌的 Id 在 `FounderTerrain` 里） */
	bool IsFavoredTile(const FXWWorld& World, int32 Tile, const TArray<FName>& Favored)
	{
		if (Favored.Num() == 0 || !World.GetGrid().IsValidIndex(Tile)) { return false; }
		const FTile& T = World.GetMap().GetTile(Tile);
		return Favored.Contains(FName(GetTerrainId(T.Terrain))) || (T.Feature != EFeatureType::None && Favored.Contains(FName(GetFeatureId(T.Feature))));
	}

	/** 始祖落在哪：离已有的城、始祖、树根越远越好（到 `FounderSpreadCap` 为止），周围两圈偏爱的地形越多越好；平手取格号小的 */
	int32 PickFounderSpawn(const FXWWorld& World, const TArray<FName>& Favored, const TArray<int32>& Anchors)
	{
		const FCivBirthParams& P = World.CivBirthParams;
		const FHexGrid& Grid = World.GetGrid();
		int32 Best = INDEX_NONE;
		float BestScore = -BIG_NUMBER;
		TArray<int32> Ring;
		for (int32 Tile = 0; Tile < Grid.GetTileCount(); ++Tile)
		{
			if (World.GetMap().IsArenaTile(Tile) || World.GetOccupancy().IsOccupied(Tile) || XWCityDefense::IsCityCenter(World, Tile) || !XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { continue; }   // 隐藏带子不落（B8c / B2-7）
			if (World.GetGenResult().TreeRootTiles.Contains(Tile) || !World.GetCities().IsValidCitySite(Tile, World.GetMap(), Grid, World.CityParams)) { continue; }   // 落脚处本身就能建城（最差就地建）；树根不算
			int32 Near = FMath::Max(1, P.FounderSpreadCap);
			for (int32 A : Anchors) { Near = FMath::Min(Near, Grid.GetDistance(A, Tile)); }
			float Score = (float)Near;
			if (Score + 19.0f * P.FounderTerrainBonus <= BestScore) { continue; }   // 地形分最多 19 格，追不上就不数了
			if (Favored.Num() > 0)
			{
				Grid.GetSpiral(Tile, 2, Ring);
				for (int32 T : Ring) { if (IsFavoredTile(World, T, Favored)) { Score += P.FounderTerrainBonus; } }
			}
			if (Score > BestScore) { BestScore = Score; Best = Tile; }
		}
		return Best;
	}
}

int32 TickFounders(FXWWorld& World)
{
	const FHexGrid& Grid = World.GetGrid();
	int32 Born = 0;

	// ⭐ 已经有开国者在路上的神 —— ⚠️ 一位神同时只要一个开国者
	TSet<FGodHandle> GodsWithFounder;

	// --- ① 已有开国者：到了就建，城址失效就重选 ---
	TArray<FPersonHandle> Founders;
	World.GetEntities().ForEachPerson(
		[&Founders](FPersonHandle Handle, const FPerson& Person)
		{
			if (Person.FounderSite != INDEX_NONE) { Founders.Add(Handle); }
		});

	for (FPersonHandle Handle : Founders)   // ⚠️ 按槽位顺序 —— 确定性
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		const FGod* God = World.GetGods().Find(Person->MainGod);

		// ⚠️ 他的神已经被别人拿去建了文明（主信仰排他）/ 陨落 / 他已入了别的文明 ——
		//    ⭐ 他就只是个普通信徒了，回去游荡
		if (!God || !CanBeBelieved(God) || Person->Civilization.IsSet() || !Person->IsOnMap())
		{
			Person->FounderSite = INDEX_NONE;
			continue;
		}

		// ⚠️ 他在路上的时候，别人在附近先建了城 —— ⭐ 城址失效，**当场**重选
		if (!World.GetCities().IsValidCitySite(Person->FounderSite, World.GetMap(), Grid,
			World.CityParams))
		{
			const int32 Old = Person->FounderSite;
			const int32 New = ChooseFounderSite(Handle, World, /*bSkipOccupied*/ false);
			Person = World.GetEntities().FindPerson(Handle);
			if (!Person) { continue; }
			Person->FounderSite = New;

			UE_LOG(LogXWCore, Log,
				TEXT("[XW.CivilizationBirth] Founder %s site %d invalid (someone founded a city nearby first): %s"),
				*Person->Name, Old,
				New == INDEX_NONE ? TEXT("no valid site in range, wandering for now") : TEXT("site re-chosen"));

			if (New == INDEX_NONE) { continue; }
		}

		// ER-6-11d d3-0：市中心不能路过以后，他在路上时新建的城可能把唯一的路堵死 —— 走不到了就当场重选
		if (Person->TileIndex != Person->FounderSite
			&& !XWMovement::PlanPath(World, Handle, Person->FounderSite, /*bRespectMovementBudget*/ false).bSuccess)
		{
			const int32 Old = Person->FounderSite;
			const int32 New = ChooseFounderSite(Handle, World, /*bSkipOccupied*/ false);
			Person = World.GetEntities().FindPerson(Handle);
			if (!Person) { continue; }
			Person->FounderSite = New;
			UE_LOG(LogXWCore, Log, TEXT("[XW.CivilizationBirth] Founder %s can no longer reach site %d (path blocked by a city): %s"),
				*Person->Name, Old, New == INDEX_NONE ? TEXT("no reachable site in range, wandering for now") : TEXT("site re-chosen"));
			if (New == INDEX_NONE) { continue; }
		}

		GodsWithFounder.Add(Person->MainGod);

		WalkFounder(Handle, World);   // 朝城址走一段（营地 2.0 落地 B1-11 删了，走路挪到这里）
		Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		// 城址有人站着：同一边的让路，外人就等（等久了重选）
		ClearFounderSite(Handle, World);
		Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->FounderSite == INDEX_NONE) { continue; }

		if (Person->TileIndex == Person->FounderSite && FoundCivilizationAt(Handle, World))
		{
			++Born;
		}
	}

	// --- ② 没文明、也没开国者的神 → 从他的信徒里指定一个 ---
	TArray<FPersonHandle> Believers;
	World.GetEntities().ForEachPerson(
		[&Believers](FPersonHandle Handle, const FPerson& Person)
		{
			if (Person.Rank != ESequenceRank::Mortal || Person.IsMonster()) { return; }
			if (Person.Civilization.IsSet()) { return; }
			if (!Person.IsOnMap() || Person.IsIncapacitated()) { return; }
			if (!Person.MainGod.IsSet()) { return; }
			if (Person.FounderSite != INDEX_NONE) { return; }
			Believers.Add(Handle);
		});

	// 灭国重建（2.0 落地 B1-14）：这位神没入籍的信徒里，信仰度最高的带头（一样高按句柄）；不再要凑够几个人、没有先知
	TMap<FGodHandle, FPersonHandle> Pick;
	for (FPersonHandle H : Believers)
	{
		const FPerson* B = World.GetEntities().FindPerson(H);
		if (!B) { continue; }
		FPersonHandle& Chosen = Pick.FindOrAdd(B->MainGod);
		if (!Chosen.IsSet() || XWStances::GetFaith(World, H, B->MainGod) > XWStances::GetFaith(World, Chosen, B->MainGod)) { Chosen = H; }
	}
	Believers.Reset();
	for (const TPair<FGodHandle, FPersonHandle>& P : Pick) { Believers.Add(P.Value); }
	Believers.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });   // 确定性

	for (FPersonHandle Handle : Believers)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		const FGodHandle GodHandle = Person->MainGod;
		if (GodsWithFounder.Contains(GodHandle)) { continue; }

		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God || !CanBeBelieved(God)) { continue; }

		const int32 Site = ChooseFounderSite(Handle, World, /*bSkipOccupied*/ false);
		Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		if (Site == INDEX_NONE)
		{
			// ⚠️ 用 Verbose：⭐ 他下回合还会再试，Log 级会刷屏
			UE_LOG(LogXWCore, Verbose,
				TEXT("[XW.CivilizationBirth] %s now believes in %s, but no valid site nearby; wandering, retry next turn."),
				*Person->Name, *God->Name);
			continue;
		}

		Person->FounderSite = Site;
		GodsWithFounder.Add(GodHandle);

		UE_LOG(LogXWCore, Log,
			TEXT("[XW.CivilizationBirth] %s becomes founder for %s: site (%d, %d), score %.1f, %d tiles away."),
			*Person->Name, *God->Name,
			Site % Grid.GetWidth(), Site / Grid.GetWidth(),
			ScoreCitySite(Site, World), Grid.GetDistance(Person->TileIndex, Site));
	}

	return Born;
}

int32 TickHumanEmergence(FXWWorld& World)
{
	const FCivBirthParams& Params = World.CivBirthParams;
	if (!Params.bHumanEmergence) { return 0; }
	if (!World.GetEntities().FindPerson(World.Adam)) { return 0; }   // 亚当不在（直开局、他死了）：没人生始祖

	// 哪些神已经有人在：活着、没入籍的信徒（灭国后的幸存者由开国者那一步挑头重建）
	TSet<FGodHandle> HasBeliever;
	TArray<int32> Anchors;   // 撒开要躲的：城、始祖、树根
	World.GetEntities().ForEachPerson([&HasBeliever, &Anchors](FPersonHandle, const FPerson& P)
	{
		if (P.IsMonster() || P.Civilization.IsSet() || !P.MainGod.IsSet()) { return; }
		HasBeliever.Add(P.MainGod);
		if (P.IsOnMap()) { Anchors.Add(P.TileIndex); }
	});
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities) { if (const FCity* C = World.GetCities().Find(H)) { Anchors.Add(C->CenterTile); } }
		const int32 Root = XWAdam::FindTreeRootTile(World);
		if (Root != INDEX_NONE) { Anchors.Add(Root); }
	}

	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);   // 槽位序 —— 确定性
	int32 Born = 0;
	FRandomStream& Rand = World.GetRandom(EXWRandom::Birth);
	const FAdamParams& AP = XWParams::Get<FAdamParams>();
	for (FGodHandle GodHandle : Gods)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!CanBeBelieved(God) || God->bIsPlayerGod || !God->IsAlive() || HasBeliever.Contains(GodHandle)) { continue; }   // 有文明的、陨落的、犹格都不在这里（B1-14：神陨落了不重建）
		const FPathwayDef* Path = XWPantheonContent::FindPathway(God->Pathway);
		const int32 Spawn = PickFounderSpawn(World, Path ? Path->FounderTerrain : TArray<FName>(), Anchors);
		if (Spawn == INDEX_NONE) { UE_LOG(LogXWCore, Warning, TEXT("[XW.CivilizationBirth] Adam cannot bear a founder for %s: no free land"), *God->Name); continue; }

		FPerson Person;
		FAppearance Authored;
		const bool bFromPool = XWAdam::TakeFromBirthPool(World, Person, Authored);   // 出生池先用（照它的顺序），用完了随机
		if (!bFromPool) { Person = XWPersonTemplates::RollDefault(Rand); }
		if (Person.Age < AP.BornMinAge) { Person.Age = Rand.RandRange(AP.BornMinAge, FMath::Max(AP.BornMinAge, AP.BornMaxAge)); }
		Person.State = EPersonState::OnMap;
		Person.TileIndex = Spawn;
		Person.MovementLeft = Person.MaxMovement;
		const FPersonHandle Handle = World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Person));
		if (!Handle.IsSet()) { continue; }
		XWMovement::PlacePersonAt(World, Handle, Spawn);
		if (bFromPool) { World.Appearances.Add(Handle, Authored); }
		if (FPerson* Spawned = World.GetEntities().FindPerson(Handle)) { XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool()); }   // 理性从池子里取（守恒）
		XWKin::SetAdamAsParent(World, Handle);
		XWStances::SetBelief(World, Handle, GodHandle, TEXT("Founder"));   // 信这位旧日
		XWEvents::Signal(World, TEXT("Born"), Handle);
		if (FPerson* F = World.GetEntities().FindPerson(Handle)) { F->FounderSite = ChooseFounderSite(Handle, World, /*bSkipOccupied*/ false); }
		Anchors.Add(Spawn);
		HasBeliever.Add(GodHandle);
		++Born;
		const FPerson* F = World.GetEntities().FindPerson(Handle);
		UE_LOG(LogXWCore, Log, TEXT("[XW.CivilizationBirth] Adam bore %s, founder for %s, at tile %d (site %d)"), F ? *F->Name : TEXT("?"), *God->Name, Spawn, F ? F->FounderSite : INDEX_NONE);
	}
	return Born;
}

// ---------------------------------------------------------------------------
// ⭐⭐ 一回合
// ---------------------------------------------------------------------------

int32 TickCivilizationBirth(FXWWorld& World)
{
	const FCivBirthParams& Params = World.CivBirthParams;

	// --- ⭐ ① 收拾死神：文明覆灭、人变无归属、城变无信仰 ---
	ReapFallenGods(World);

	// --- ⚠️ ② 清理人死完的文明：城变无主 ---
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		for (FCivilizationHandle Civ : Civs)   // ⚠️ 按槽位顺序 —— 确定性
		{
			if (IsCivilizationDefunct(Civ, World))
			{
				DisbandCivilization(Civ, World);
			}
		}
	}

	// --- ⭐⭐⭐ ②b **丢光城 = 不再是文明**（M8.6-5，2026-09-09 用户定）---
	//
	//   > 用户原话：「只有三人口建城以后，⭐ **有了城才称得上文明**，
	//   >   前期是个人信仰旧日，然后聚集，然后建城有文明」
	//
	//   ⭐ 「建城才有文明」与「丢光城就不是文明」是同一条规则的两面。
	//   ⚠️⚠️ 这一条**推翻 M6.6-R**「文明与信仰已经成立了：
	//      这批人就在野地里站着」—— 野地里站着的是**个人信徒**，不是文明。
	//
	//   ⚠️⚠️ 与 ② 是**完全不同的一条路**：⭐ ② 是人死完了（走 `KillPerson`），
	//      ⭐⭐ 这里**人不死** —— 他们变回个人信徒，可以重新聚集建城。
	//      ⚠️ 所以**不能复用 `DisbandCivilization`**，那个函数会杀光所有人。
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		for (FCivilizationHandle Civ : Civs)   // ⚠️ 按槽位顺序 —— 确定性
		{
			TArray<FCityHandle> Owned;
			World.GetCities().GetCitiesOf(Civ, Owned);
			if (Owned.Num() > 0) { continue; }

			const FCivilization* Read = World.GetEntities().FindCivilization(Civ);
			if (!Read) { continue; }

			// ⚠️⚠️ **只管「曾经有过城」的** —— ⭐ 「城数 == 0」有两种含义：
			//    ⭐ 战败（曾经有，被打没了）  → 解散
			//    ⏳ 还没建（直开局的过渡态）  → ⚠️ 不该解散
			//    ⭐⭐ 「战败」的定义本来就是「曾经有、现在没了」。
			//
			//    ⚠️ 我一度改成「直开局当场给每个文明一座城」来消掉后一种 ——
			//       ⭐ 实测 **73 个测试当场变红**（它们全都假设直开局给的是
			//       「4 个人在地图上、一座城都没有」）。⭐⭐ 换成这个判据，
			//       既更准，也不用动那 34 个测试文件。
			if (!Read->bEverHadCity) { continue; }

			// ⚠️ 人也死光了的交给 ② 处理 —— ⭐ 那条路要走死亡的账
			if (Read->People.Num() == 0) { continue; }

			// 第一版落地 L2d（用户定）：玩家的犹格文明丢光了城不解散——主角带着非凡者在城外流亡，可以再建城、夺城；主角死了才是灭亡结局
			if (World.IsPlayerControlled(Civ)) { continue; }

			const FString CivName = Read->Name;
			const FGodHandle GodHandle = XWPantheon::FindGodOf(World, Civ);

			// --- ⭐⭐ ① 人变回**个人信徒** —— ⚠️ 信仰跟着人走 ---
			//
			//   ⚠️⚠️ **顺序要紧**：⭐ 先把神记在人身上，再解除文明归属 ——
			//      反过来的话 `FindGodOf` 就问不出那位神了，
			//      ⭐⭐ 而这批人会变成**谁也不信、什么都做不了的活死人**。
			int32 Kept = 0;
			{
				TArray<FPersonHandle> People = Read->People;
				for (FPersonHandle Handle : People)
				{
					XWStances::SetBelief(World, Handle, GodHandle, TEXT("CivFell"));   // ⭐ 信仰不断（立场入口，重做落地 1c）
					if (World.GetEntities().ReassignPerson(Handle, FCivilizationHandle()))
					{
						++Kept;
					}
				}
			}

			// --- ⚠️ ② 国库里的神性散逸 ---
			//
			//   ⭐ 与 `DisbandCivilization` 同一个理由：⚠️ 国库跟着文明一起没了，
			//      不散逸掉就是**凭空消失**，神性守恒当场破。
			//   ⚠️⚠️ 而这条路会比那条**频繁得多** —— ⭐ 今天要「人死完」，
			//      之后是「丢光城」。
			//   ⚠️ 2026-09-26：神性不守恒、不记账，这里什么都不用做。

			// --- ⭐ ③ 神解绑 —— ⚠️ 它重新变成无主之神，可以再被信奉 ---
			//
			// ⚠️⚠️ XY-1：改走注册表。⭐ 这个文明**丢光城之前可能已经信了好几位神**，
			//    手写只解得开主信仰那一条（⚠️ 2026-09-23 次信仰已删，此顾虑作废）
			//    指向它的悬挂条目 —— ⭐ `OnCivilizationLost` 两边一起清。
			World.GetGods().OnCivilizationLost(Civ);

			World.GetEntities().RemoveCivilization(Civ);

			UE_LOG(LogXWCore, Log,
				TEXT("[XW.CivilizationBirth] Civilization %s lost its last city: %d people become individual believers; the faith remains and they can gather to found a city again."),
				*CivName, Kept);

			// ⭐ 进编年史 —— ⚠️ 这是「文明覆灭」的另一种死法
			{
				FChronicleEntry Entry;
				Entry.Kind = EChronicleKind::CivilizationFell;
				Entry.SubjectName = CivName;
				Entry.Count = Kept;
				XWChronicle::Note(World, MoveTemp(Entry));
			}
		}
	}

	// --- ⭐ ③ 占领：有人走进无主之城 ---
	TickOccupation(World);

	// --- ⭐⭐ ④ 亚当生始祖（没文明、没信徒的旧日；2.0 落地 B1-11、B1-14）---
	TickHumanEmergence(World);

	// --- ⭐⭐⭐ ⑤ 诞生新文明：**只有**开国者这一条路（XY-7，2026-09-21）---
	//
	//   ⚠️⚠️ 这里原先是「每回合 4% → 无信仰之城优先 → 否则无主之地」。
	//      ⭐ 文明只有「亚当生的始祖走到附近合适的地方建城」这一条路（2.0 落地 B1-11 起；原来是呓语信徒建城，呓语删了）。
	if (!Params.bAllowWildlandBirth) { return 0; }
	return TickFounders(World);
}

} // namespace XWCivBirth
