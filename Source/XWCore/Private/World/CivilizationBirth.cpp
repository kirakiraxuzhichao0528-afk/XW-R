// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CivilizationBirth.h"
#include "Entity/AppearanceTypes.h"

#include "Entity/PersonTemplate.h"
#include "Entity/CityRegistry.h"
#include "World/Chronicle.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonFactory.h"
#include "Entity/PersonTypes.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/DivinityLedger.h"
#include "World/DivinityTypes.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

const TCHAR* GetCivBirthSeedName(ECivBirthSeed Seed)
{
	switch (Seed)
	{
	case ECivBirthSeed::Wildland:      return TEXT("无主之地");
	case ECivBirthSeed::FaithlessCity: return TEXT("无信仰之城");
	default:                           return TEXT("未知种子");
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
			? Dying->GetTreasury(EYieldType::Divinity) : 0.0f;

		if (Left > 0.0f)
		{
			XWDivinityLedger::Dissipate(World, Left);

			UE_LOG(LogTemp, Warning,
				TEXT("[XW] ⚠️ 文明「%s」解散，国库里 %.1f 神性**散逸**"
					 "（⭐ 没有城、没有人可以接手）。"),
				*Name, Left);
		}
	}

	const bool bRemoved = World.GetEntities().RemoveCivilization(Civ);

	UE_LOG(LogTemp, Log,
		TEXT("[XW] 文明「%s」**人死完了** —— ⭐ 留下 %d 座无主之城，"
			 "它的神开始在天空游荡。"),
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
		XWDivinityLedger::ReleaseOnFall(GodHandle, World);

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

		UE_LOG(LogTemp, Log,
			TEXT("[XW] ⚠️ %s 陨落 —— 文明「%s」覆灭，⭐ %d 个人活了下来（无归属），"
				 "%d 座城变成**无信仰之城**。"),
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
	if (Unclaimed.Num() == 0) { return 0; }

	int32 Changed = 0;

	for (FCityHandle Handle : Unclaimed)   // ⚠️ 按槽位顺序 —— 确定性
	{
		const FCity* Read = World.GetCities().Find(Handle);
		if (!Read || Read->CenterTile == INDEX_NONE) { continue; }

		const TConstArrayView<FPersonHandle> Standing =
			World.GetOccupancy().GetPeopleAt(Read->CenterTile);
		if (Standing.Num() == 0) { continue; }

		// ⚠️ 按站位顺序取第一个 —— ⭐ 确定性优先于"随便挑一个"
		FCivilizationHandle NewOwner;
		bool bAnyoneAtAll = false;

		for (FPersonHandle PersonHandle : Standing)
		{
			const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
			if (!Person) { continue; }

			bAnyoneAtAll = true;

			if (Person->Civilization.IsSet())
			{
				NewOwner = Person->Civilization;
				break;
			}
		}

		if (!bAnyoneAtAll) { continue; }

		FCity* City = World.GetCities().Find(Handle);

		if (NewOwner.IsSet())
		{
			// --- ⭐ 有文明的人走进去 → 城归那个文明 ---
			City->Civilization = NewOwner;
			City->bUnclaimed = false;
			City->bFaithless = false;
			City->Loyalty = 100.0f;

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

			const FCivilization* Civ = World.GetEntities().FindCivilization(NewOwner);
			UE_LOG(LogTemp, Log,
				TEXT("[XW] ⭐ 无主之城「%s」被「%s」占领了。"),
				*City->Name, Civ ? *Civ->Name : TEXT("？"));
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

			UE_LOG(LogTemp, Log,
				TEXT("[XW] ⭐ 一批无归属的人走进了无主之城「%s」—— "
					 "它现在是**无信仰之城**，缺一位神。"),
				*City->Name);
		}

		++Changed;
	}

	return Changed;
}

// ---------------------------------------------------------------------------
// ⭐ 生
// ---------------------------------------------------------------------------

void GetUnaffiliatedMortals(const FXWWorld& World, TArray<FPersonHandle>& OutPeople)
{
	OutPeople.Reset();

	World.GetEntities().ForEachPerson(
		[&OutPeople](FPersonHandle Handle, const FPerson& Person)
		{
			if (Person.Civilization.IsSet()) { return; }

			// ⚠️⚠️ **只收凡人** —— ⭐ 无归属的还有两种东西不能算进来：
			//    亚当（天使之王）与谈崩的外神化身（`Rank = God`）。
			//    ⚠️ 把它们当成"可收编的人口"会很荒唐，而且不会报错。
			if (Person.Rank != ESequenceRank::Mortal) { return; }

			OutPeople.Add(Handle);
		});
}

/** ⭐ 给新文明起个名 —— ⏳ 占位命名，⚠️ 但要看得出它是新生的 */
static FString MakeNewCivilizationName(const FGod& God, ECivBirthSeed Seed)
{
	return FString::Printf(TEXT("%s之民（%s）"),
		*God.Name, GetCivBirthSeedName(Seed));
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
	Civ.Treasury.Set(EYieldType::Gold, World.InitialTreasuryGold);

	const FCivilizationHandle Handle =
		World.GetEntities().AddCivilization(MoveTemp(Civ));
	if (!Handle.IsSet()) { return Handle; }

	World.GetKnowledgeSystemMutable().InitializeCivilization(Handle,
		World.GetGrid().GetWidth(), World.GetGrid().GetHeight());

	// ⭐⭐ 绑神 —— ⚠️ 这一步做完，「无主之神被重新信奉」那条循环才闭合。
	//    ⚠️⚠️ 绑定要维护**五个字段**（XY-1）：`FCivilization::PrimaryGod` /
	//       `Gods` / `UnlockedPathways` 与 `FGod::PrimaryBeliever`，
	//       ⭐ 全由 `BindPrimaryFaith` 一处写，别在这里手写其中任何一半。
	World.GetGods().BindPrimaryFaith(GodHandle, Handle, World.GetEntities());

	return Handle;
}

/** ⭐ 这位神现在能被信奉吗 */
static bool CanBeBelieved(const FGod* God)
{
	// ⚠️ 场外的神信不了 —— ⭐ 它还没到。
	//    ⚠️ 犹格也不算无主（它是玩家自己）—— 那条挡在 `IsUnclaimed()` 里。
	return God && God->IsUnclaimed() && God->Presence != EGodPresence::Beyond;
}

/**
 * ⭐ 把某一格附近的无归属凡人收编给新文明。
 *
 * ⚠️ **收编，不新生** —— ⭐ 新生要额外从理性池取，
 *    而这些人本来就带着理性；⚠️ 那份差额会让守恒慢慢漂。
 */
static int32 RecruitNearby(FCivilizationHandle Civ, int32 CenterTile,
	int32 Radius, int32 MaxCount, FXWWorld& World)
{
	TArray<FPersonHandle> Candidates;
	GetUnaffiliatedMortals(World, Candidates);
	if (Candidates.Num() == 0) { return 0; }

	const FHexGrid& Grid = World.GetGrid();

	int32 Recruited = 0;
	for (FPersonHandle Handle : Candidates)   // ⚠️ 按槽位顺序 —— 确定性
	{
		if (Recruited >= MaxCount) { break; }

		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->TileIndex == INDEX_NONE) { continue; }

		if (Grid.GetDistance(Person->TileIndex, CenterTile) > Radius) { continue; }

		if (World.GetEntities().ReassignPerson(Handle, Civ)) { ++Recruited; }
	}

	return Recruited;
}

bool FoundFromFaithlessCity(FCityHandle CityHandle, FGodHandle GodHandle,
	FXWWorld& World, FCivBirthResult& OutResult)
{
	OutResult = FCivBirthResult();

	const FCity* Read = World.GetCities().Find(CityHandle);
	if (!Read || !Read->bFaithless) { return false; }

	const FGod* God = World.GetGods().Find(GodHandle);
	if (!CanBeBelieved(God)) { return false; }

	const int32 CenterTile = Read->CenterTile;
	const FString CityName = Read->Name;

	const FCivilizationHandle Civ = MakeCivilizationFor(GodHandle,
		ECivBirthSeed::FaithlessCity, CenterTile, World);
	if (!Civ.IsSet()) { return false; }

	// --- ⭐⭐ 城改换门庭 ---
	{
		FCity* City = World.GetCities().Find(CityHandle);
		City->Civilization = Civ;
		City->bFaithless = false;
		City->bUnclaimed = false;

		// ⭐ 一个文明的第一座城就是它的首都（用户 2026-09-04 定：
		//    「文明有城就肯定有首都」）—— ⚠️ 不设的话，这个文明的古神
		//    会因为找不到落脚点而永远降临不了，且只有一行 Error 提示。
		City->bIsCapital = true;
		City->Loyalty = 100.0f;
	}

	// --- ⭐⭐ **收编原住民** ---
	//
	//   ⚠️ 按新界定，神死的时候人是**活着的** —— 他们变成了无归属的人，
	//      ⭐ 新文明接手的是**他们**，不是另生一批。
	//
	// ⚠️⚠️ **先收城里的市民，再收地图上的** ——
	//    ⭐ 城里的市民 `TileIndex` 是 `INDEX_NONE`（他们不在地图上，
	//       在城里工作），⚠️ 按"离城中心多远"去筛的话**一个都筛不到**，
	//       结果就是"新文明接手了一座空城"，而且不报错。
	//       ⏳ 实测踩到过：收编数为 0。
	{
		const FCity* Occupied = World.GetCities().Find(CityHandle);
		TArray<FPersonHandle> Citizens = Occupied ? Occupied->Citizens : TArray<FPersonHandle>();

		for (FPersonHandle Handle : Citizens)   // ⚠️ 按名单顺序 —— 确定性
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || Person->Civilization.IsSet()) { continue; }
			if (Person->Rank != ESequenceRank::Mortal) { continue; }

			if (World.GetEntities().ReassignPerson(Handle, Civ))
			{
				++OutResult.Recruited;
			}
		}
	}

	// ⭐ 再把城外附近还在游荡的也收进来
	const int32 Radius = FMath::Max(1, World.CityParams.WorkRadius);
	OutResult.Recruited += RecruitNearby(Civ, CenterTile, Radius,
		/*MaxCount*/ TNumericLimits<int32>::Max(), World);

	OutResult.Civilization = Civ;
	OutResult.God = GodHandle;
	OutResult.City = CityHandle;
	OutResult.Seed = ECivBirthSeed::FaithlessCity;

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐ 无信仰之城「%s」信奉了 %s —— 新文明诞生，收编了 %d 个人。"),
		*CityName, *God->Name, OutResult.Recruited);

	// ⭐ M8.5：进编年史
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CivilizationBorn;
		Entry.Civ = OutResult.Civilization;
		Entry.God = GodHandle;
		Entry.OtherName = God->Name;
		Entry.Count = OutResult.Recruited;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	return true;
}

/**
 * ⭐ 找一块能建城的无主之地，⚠️ 而且**附近要有够数的无归属的人**。
 *
 * ⭐⭐ 顺序是「先找人，再看地」而不是反过来 ——
 *    ⚠️ 反过来的话会先挑一块风水宝地，再发现方圆几十格一个人也没有。
 */
static int32 FindWildlandSiteNearPeople(const FXWWorld& World, int32 RequiredFounders)
{
	TArray<FPersonHandle> People;
	GetUnaffiliatedMortals(World, People);
	if (People.Num() < RequiredFounders) { return INDEX_NONE; }

	const FHexGrid& Grid = World.GetGrid();
	const int32 MinDistance = World.CivBirthParams.MinDistanceFromExistingCity;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 以每个人所在格为候选中心 —— ⭐ 人在哪，城就在哪附近
	for (FPersonHandle Handle : People)   // ⚠️ 按槽位顺序 —— 确定性
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->TileIndex == INDEX_NONE) { continue; }

		const int32 TileIndex = Person->TileIndex;

		if (World.GetCities().GetTileOwner(TileIndex).IsSet()) { continue; }
		if (!XWMovement::IsPassable(World.GetMap().GetTile(TileIndex),
			World.MovementParams))
		{
			continue;
		}

		bool bTooClose = false;
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City || City->CenterTile == INDEX_NONE) { continue; }

			if (Grid.GetDistance(TileIndex, City->CenterTile) < MinDistance)
			{
				bTooClose = true;
				break;
			}
		}
		if (bTooClose) { continue; }

		// ⭐ 这一格附近够不够人
		int32 Nearby = 0;
		for (FPersonHandle Other : People)
		{
			const FPerson* OtherPerson = World.GetEntities().FindPerson(Other);
			if (!OtherPerson || OtherPerson->TileIndex == INDEX_NONE) { continue; }

			if (Grid.GetDistance(OtherPerson->TileIndex, TileIndex)
				<= World.CityParams.WorkRadius)
			{
				++Nearby;
			}
		}

		if (Nearby >= RequiredFounders) { return TileIndex; }
	}

	return INDEX_NONE;
}

bool FoundInWildland(FGodHandle GodHandle, FXWWorld& World,
	FCivBirthResult& OutResult)
{
	OutResult = FCivBirthResult();

	const FGod* God = World.GetGods().Find(GodHandle);
	if (!CanBeBelieved(God)) { return false; }

	const int32 Required = World.CityParams.RequiredFounders;
	const int32 Site = FindWildlandSiteNearPeople(World, Required);
	if (Site == INDEX_NONE) { return false; }

	// --- ⭐⭐⭐ **先信仰、再聚集、建成城才有文明**（M8.6-3，2026-09-09 用户定）---
	//
	//   > 用户原话：「只有三人口建城以后，⭐ **有了城才称得上文明**，
	//   >   前期是**个人信仰旧日**，然后聚集，然后建城有文明」
	//
	//   ⚠️⚠️ 这一段以前是反着写的：⭐ 先 `MakeCivilizationFor` 造出文明，
	//      再去聚人建城 —— ⚠️ 聚不够就留下一个**没有城的文明**
	//      （M6.6-R 的「这批人就在野地里站着」）。
	//   ⭐⭐ 而那批人的神晋升古神时**化身永远无法降临**，
	//      长跑里就一直挂着一条 Warning。
	//
	//   ⭐ 现在的顺序：**信仰落到人身上 → 聚集 → 建城 → 这一刻文明才诞生。**

	// --- ⭐ ① 附近的无归属者**逐个信奉这位神**（个人信仰，还没有文明）---
	TArray<FPersonHandle> Believers;
	{
		TArray<FPersonHandle> Candidates;
		GetUnaffiliatedMortals(World, Candidates);

		const FHexGrid& Grid = World.GetGrid();
		for (FPersonHandle Handle : Candidates)   // ⚠️ 按槽位顺序 —— 确定性
		{
			FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || Person->TileIndex == INDEX_NONE) { continue; }
			if (Grid.GetDistance(Person->TileIndex, Site) > World.CityParams.WorkRadius)
			{
				continue;
			}

			// ⚠️ 已经信了别的神的人不改信 —— 🔗 改信是另一套机制（M5 信仰坚定度）
			if (Person->BelievedGod.IsSet() && Person->BelievedGod != GodHandle)
			{
				continue;
			}

			Person->BelievedGod = GodHandle;
			Believers.Add(Handle);
		}
	}

	// --- ⭐ ② 聚集：把信同一位神的人挪到同一格 ---
	//
	//   ⚠️ 走**和别人一样的建城规则**（三人同格）——
	//      ⭐ 开一条"凭空生成城市"的捷径的话，
	//         「建城需要三个人」这条规则就有了一个没人记得的例外。
	int32 Gathered = 0;
	for (FPersonHandle Handle : Believers)
	{
		if (Gathered >= Required) { break; }
		if (World.PlacePersonAt(Handle, Site)) { ++Gathered; }
	}

	if (Gathered < Required)
	{
		// ⭐ 聚不够 —— ⚠️ **不造文明**。信仰已经落到人身上了，
		//    ⭐⭐ 他们是一批**个人信徒**，下回合还可以再聚。
		UE_LOG(LogTemp, Verbose,
			TEXT("[XW] %d 个人信了 %s，⏳ 但同格只聚了 %d（要 %d）—— "
				 "⭐ 他们仍是个人信徒，文明还没诞生。"),
			Believers.Num(), *God->Name, Gathered, Required);
		return false;
	}

	// --- ⭐⭐⭐ ③ 建成城的这一刻，文明才诞生 ---
	const FCivilizationHandle Civ = MakeCivilizationFor(GodHandle,
		ECivBirthSeed::Wildland, Site, World);
	if (!Civ.IsSet()) { return false; }

	OutResult.Recruited = RecruitNearby(Civ, Site,
		World.CityParams.WorkRadius,
		/*MaxCount*/ TNumericLimits<int32>::Max(), World);

	OutResult.City = World.FoundCityAt(Site, Civ,
		FString::Printf(TEXT("%s之城"), *God->Name));

	if (!OutResult.City.IsSet())
	{
		// ⚠️⚠️ 三人已经站在同一格上却建不成 —— ⭐ 那是选址判定与建城判定不一致，
		//    ⚠️ 不该悄悄留下一个无城文明。⭐ 出声，并把文明撤掉。
		UE_LOG(LogTemp, Error,
			TEXT("[XW] ⚠️⚠️ 三人已聚齐却建不成城（格 %d）—— "
				 "⭐ 选址判定与建城判定不一致。已撤销该文明。"), Site);

		TArray<FPersonHandle> Undo =
			World.GetEntities().FindCivilization(Civ)->People;
		for (FPersonHandle Handle : Undo)
		{
			World.GetEntities().ReassignPerson(Handle, FCivilizationHandle());
		}
		// ⚠️⚠️ XY-1：解绑走注册表，**不再手写** ——
		//    ⭐ 手写只清得掉 `PrimaryBeliever`，
		//       ⚠️ 而这个文明可能还被别的神记在 `SecondaryBelievers` 里，
		//       ⭐⭐ 漏掉就是**悬挂引用**：一位神的次信徒里留着一个
		//          已经不存在的文明，⚠️ 到有人按那个句柄查文明才炸。
		World.GetGods().OnCivilizationLost(Civ);
		World.GetEntities().RemoveCivilization(Civ);
		return false;
	}

	OutResult.Civilization = Civ;
	OutResult.God = GodHandle;
	OutResult.Seed = ECivBirthSeed::Wildland;

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐ 无主之地上诞生了信奉 %s 的新文明，收编 %d 人。"),
		*God->Name, OutResult.Recruited);

	// ⭐ M8.5：进编年史
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CivilizationBorn;
		Entry.Civ = OutResult.Civilization;
		Entry.God = GodHandle;
		Entry.OtherName = God->Name;
		Entry.Count = OutResult.Recruited;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	return true;
}

// ---------------------------------------------------------------------------
// ⭐⭐ 亚当生人
// ---------------------------------------------------------------------------

int32 TickHumanEmergence(FXWWorld& World)
{
	const FCivBirthParams& Params = World.CivBirthParams;
	if (!Params.bHumanEmergence) { return 0; }

	const FPerson* Adam = World.GetEntities().FindPerson(World.Adam);
	if (!Adam || Adam->TileIndex == INDEX_NONE)
	{
		// ⚠️ 亚当不在了 —— ⭐ 人类就没有来源了。
		//    ⏳ 「亚当死了会怎样」是个大问题，🔗 留给 M9 / 剧情。
		return 0;
	}

	// --- ⭐⭐ **只投一次**（用户 2026-09-20 定）---
	//
	//   > 「亚当第一回合会投放进世界 20 个角色……然后剩下所有的角色
	//   >  都是通过**城市的人口增长**投放的」
	//
	//   ⚠️⚠️ 这条把人口模型整个换了：⭐ 亚当不再是持续的人口来源，
	//      他只点一次火。⭐⭐ 之后人口**全部来自城市增长**。
	//
	//   ⚠️ 原来那个「无归属者上限 40」的保护**连同参数一起删了** ——
	//      ⭐ 它防的是"亚当一直生下去把理性池抽干"，
	//      而亚当现在根本不会一直生。
	if (World.bAdamSeeded) { return 0; }

	const int32 Wanted = FMath::Max(0, Params.FirstTurnHumanCount);
	if (Wanted <= 0)
	{
		// ⚠️ 配成 0 也算"投过了" —— ⭐ 否则每回合都会白跑一遍这个函数
		World.bAdamSeeded = true;
		return 0;
	}

	// --- ⭐⭐ **投放到世界各处**（用户 2026-09-19 定）---
	//
	//   ⚠️⚠️ 原来是在亚当周围 `EmergenceRadius` 格螺旋找地方 ——
	//      ⭐ 而亚当现在关在**深海海底**，他周围全是水，
	//      ⭐⭐ 照旧的话每一格都会被 `IsPassable` 跳过，
	//      **一个人都生不出来，而且不报任何错**。
	//
	//   ⭐ 现在：全图收候选，再从候选里随机取。
	//      ⚠️ 遍历顺序固定（按下标升序）、随机只走 `SimulationStream` ——
	//      确定性靠这两条，不靠螺旋。
	TArray<int32> Candidates;
	{
		const int32 TileCount = World.GetGrid().GetTileCount();
		Candidates.Reserve(TileCount / 4);

		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			if (World.GetOccupancy().IsOccupied(TileIndex)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(TileIndex),
				World.MovementParams))
			{
				continue;
			}
			Candidates.Add(TileIndex);
		}
	}

	if (Candidates.Num() == 0)
	{
		// ⚠️ 整张图没有一块空的可通行地 —— ⭐ 要出声：
		//    ⚠️⚠️ 静默返回的话，"人口不涨了"会被当成别的系统的问题。
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] ⚠️ 亚当生不出人：全图没有一块空着的可通行地块。"));
		return 0;
	}

	int32 Born = 0;
	while (Born < Wanted && Candidates.Num() > 0)
	{
		// ⭐ 抽一个就**从候选里拿掉** —— ⚠️ 不拿掉的话同一格会被抽第二次，
		//    而那一次会被 1UPT 挡掉，表现为"这回合少生了几个"。
		const int32 Pick = World.GetSimulationStream().RandRange(0, Candidates.Num() - 1);
		const int32 TileIndex = Candidates[Pick];
		Candidates.RemoveAtSwap(Pick, 1, EAllowShrinking::No);

		// --- ⭐⭐ 先从**出生池**取（S5，2026-09-20）---
		//
		//   ⭐ 用户设定：先在工坊做好一批角色，亚当生的就是他们；
		//      这批用完之后**回退到随机生成**（用户 2026-09-20 定）。
		//   ⚠️ 池子从来没灌过（测试路径、没有那个文件）时也走这条回退 ——
		//      ⭐ `TakeFromBirthPool` 里会出声说明是哪一种情况。
		FPerson Person;
		FAppearance Authored;
		const bool bFromPool = World.TakeFromBirthPool(Person, Authored);

		if (!bFromPool)
		{
			// ⭐ 造人唯一入口（2026-09-19）
			Person = XWPersonTemplates::RollDefault(World.GetSimulationStream());
		}

		XWDivinity::InitStrain(Person, World.StrainParams);
		Person.State = EPersonState::OnMap;
		Person.TileIndex = TileIndex;
		Person.MovementLeft = Person.MaxMovement;

		// ⭐⭐ 生出来的是**无归属的人** —— ⚠️ 在第一位外神被信仰之前，
		//    他们不建城、不成文明。
		const FPersonHandle Handle =
			World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Person));
		if (!Handle.IsSet()) { continue; }

		World.PlacePersonAt(Handle, TileIndex);

		// ⭐⭐ 池子里的人**带着自己的脸** —— ⚠️ 不写进去的话
		//    `GetOrRollAppearance` 会给他另滚一张，
		//    ⭐ 于是"我在工坊里捏的那个人"进游戏之后完全不是那个样子。
		//    ⚠️ 外观旁表的注释里早就写了这条路：「捏过的人直接往 `Appearances` 里写」。
		if (bFromPool)
		{
			World.Appearances.Add(Handle, Authored);
		}

		// ⚠️⚠️ 理性**必须从池子里取**。
		//    ⭐ 世界观里这份理性是**亚当分化出来的**，而亚当那份来自犹格 ——
		//       ⏳ 池子就是犹格，所以数值上等价，只是少了亚当这一环。
		if (FPerson* Spawned = World.GetEntities().FindPerson(Handle))
		{
			XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool());
		}

		++Born;
	}

	// ⭐⭐ **无论投够没投够都置位** —— ⚠️ 只在"投够了"时置位的话，
	//    地图太挤 / 候选不足的那一局，亚当会**每回合再试一次**，
	//    ⭐ 于是"只投一次"这条规则就有了一个没人记得的例外。
	World.bAdamSeeded = true;

	UE_LOG(LogTemp, Display,
		TEXT("[XW] ⭐⭐ 亚当投放了 %d 个角色到世界各处（要 %d 个）—— 他不会再生人了。"),
		Born, Wanted);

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

			const FString CivName = Read->Name;
			const FGodHandle GodHandle = World.FindGodOf(Civ);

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
					if (FPerson* Person = World.GetEntities().FindPerson(Handle))
					{
						Person->BelievedGod = GodHandle;   // ⭐ 信仰不断
					}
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
			{
				const FCivilization* Dying = World.GetEntities().FindCivilization(Civ);
				const float Left = Dying
					? Dying->GetTreasury(EYieldType::Divinity) : 0.0f;
				if (Left > 0.0f)
				{
					XWDivinityLedger::Dissipate(World, Left);
				}
			}

			// --- ⭐ ③ 神解绑 —— ⚠️ 它重新变成无主之神，可以再被信奉 ---
			//
			// ⚠️⚠️ XY-1：改走注册表。⭐ 这个文明**丢光城之前可能已经信了好几位神**，
			//    手写只解得开主信仰那一条，⚠️ 次信仰那几位神身上会留下
			//    指向它的悬挂条目 —— ⭐ `OnCivilizationLost` 两边一起清。
			World.GetGods().OnCivilizationLost(Civ);

			World.GetEntities().RemoveCivilization(Civ);

			UE_LOG(LogTemp, Log,
				TEXT("[XW] ⭐ 文明「%s」**最后一座城没了** —— "
					 "%d 个人变回个人信徒，⚠️ 信仰还在，可以重新聚集建城。"),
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

	// --- ⭐⭐ ④ 亚当生人 ---
	TickHumanEmergence(World);

	// --- ⭐ ⑤ 诞生新文明 ---
	//
	//   ⭐⭐ 「场上有多少无主之神」就是**新文明的供给量** ——
	//      ⚠️ 一位神都不空着的时候，世界不会再多出文明来。
	TArray<FGodHandle> Unclaimed;
	World.GetGods().GetUnclaimedGods(Unclaimed);

	// ⚠️ 场外的神信不了 —— ⭐ 它还没到
	Unclaimed.RemoveAll(
		[&World](FGodHandle Handle)
		{
			return !CanBeBelieved(World.GetGods().Find(Handle));
		});

	if (Unclaimed.Num() == 0) { return 0; }

	if (World.GetSimulationStream().GetFraction() >= Params.ChancePerTurn)
	{
		return 0;
	}

	// ⚠️ 按槽位顺序取第一位 —— ⭐ 确定性优先于"随便挑一个"
	const FGodHandle God = Unclaimed[0];

	FCivBirthResult Result;

	// --- ⭐⭐ 无信仰之城优先 ---
	//
	//   ⭐ 有城可接的时候接城，是因为那条路**更有故事**：
	//      一座空城重新亮起灯，比荒野上凭空多出一群人更像这个世界会发生的事。
	if (Params.bAllowFaithlessCityBirth)
	{
		TArray<FCityHandle> Cities;
		GetFaithlessCities(World, Cities);

		if (Cities.Num() > 0
			&& FoundFromFaithlessCity(Cities[0], God, World, Result))
		{
			return 1;
		}
	}

	// --- ⭐ 无主之地 ---
	if (Params.bAllowWildlandBirth && FoundInWildland(God, World, Result))
	{
		return 1;
	}

	return 0;
}

} // namespace XWCivBirth
