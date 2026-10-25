// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Camps.h"

#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/PersonTemplate.h"
#include "Movement/MapOccupancy.h"
#include "Entity/PersonTypes.h"
#include "Hex/HexGrid.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "World/Kin.h"
#include "World/OuterGods.h"
#include "World/ReasonPool.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

namespace
{
	const FName ClanKind(TEXT("Clan"));
	const FName ClanMemberKind(TEXT("ClanMember"));
	const FName ImmigrantKind(TEXT("Immigrant"));
	const FName ChosenKind(TEXT("Chosen"));
	const FName GazeKind(TEXT("Gaze"));
	const FName IdentityKind(TEXT("Identification"));

	bool PlaceNear(FPersonHandle Handle, int32 Center, FXWWorld& World, int32 Radius = 6)
	{
		if (!World.GetGrid().IsValidIndex(Center)) { return false; }
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(Center, Radius, Spiral);
		for (int32 Tile : Spiral)
		{
			if (!World.GetGrid().IsValidIndex(Tile) || !XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { continue; }
			if (World.PlacePersonAt(Handle, Tile)) { return true; }
		}
		return false;
	}

	/** 这座城收不收他：城的国信他的神，或他认同那国够收留的线 */
	bool CityAccepts(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Handle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!Civ || !Person) { return false; }
		if (Person->MainGod.IsSet() && Civ->BelievesIn(Person->MainGod)) { return true; }
		return XWStances::GetIdentity(World, Handle, City->Civilization) >= XWCamps::GetParams().ShelterIdentity;
	}

	/** 队散了（城没了、易主了不收他）：摘掉身份，放回地图 */
	void ReleaseStale(FXWWorld& World)
	{
		TArray<FPersonHandle> Queued;
		World.GetEntities().ForEachPerson([&World, &Queued](FPersonHandle H, const FPerson& P)
		{
			if (!P.Civilization.IsSet() && !P.IsOnMap() && XWCamps::GetQueuedCity(World, H).IsSet()) { Queued.Add(H); }
		});
		for (FPersonHandle H : Queued)
		{
			const FCityHandle CityHandle = XWCamps::GetQueuedCity(World, H);
			if (CityAccepts(World, CityHandle, H)) { continue; }
			FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			const FCity* City = World.GetCities().Find(CityHandle);
			const int32 Back = City ? City->CenterTile : P->QueueReturnTile;
			XWNetwork::SetLabel(World, FNetNode::Of(H), ImmigrantKind, FNetNode::Of(CityHandle), false, TEXT("QueueBroke"));
			P->QueueReturnTile = INDEX_NONE;
			const FString Name = P->Name;
			if (!PlaceNear(H, Back, World)) { UE_LOG(LogTemp, Warning, TEXT("[XW] The queue of %s broke up, but there is no tile nearby to put them back."), *Name); }
		}
	}

	/** 开国者朝城址走（城址有人站着：走到旁边等，让路与等待在文明诞生那一步） */
	bool WalkFounder(FPersonHandle Handle, FXWWorld& World)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->FounderSite == INDEX_NONE) { return false; }
		int32 Goal = Person->FounderSite;
		if (Person->TileIndex != Goal && !World.CanStandAt(Handle, Goal))
		{
			const FHexGrid& G = World.GetGrid();
			if (G.GetDistance(Person->TileIndex, Goal) <= 1) { return false; }
			TArray<int32> Around;
			G.GetNeighbors(Goal, Around);
			const FMovementCostParams Cost = World.GetMovementParamsFor(Handle);
			int32 Best = INDEX_NONE, BestDistance = MAX_int32;
			for (int32 Tile : Around)   // 网格邻格序 —— 确定性
			{
				if (!XWMovement::IsStandable(World.GetMap(), Tile, Cost) || !World.CanStandAt(Handle, Tile)) { continue; }
				const int32 D = G.GetDistance(Person->TileIndex, Tile);
				if (D < BestDistance) { BestDistance = D; Best = Tile; }
			}
			if (Best == INDEX_NONE) { return false; }
			Goal = Best;
		}
		return Person->TileIndex != Goal && XWCamps::WalkToward(Handle, Goal, World);
	}

	/** 离他最近的、这国的城 */
	FCityHandle NearestCityOf(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		FCityHandle Best;
		int32 BestD = MAX_int32;
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, Tile) : MAX_int32;
			if (D < BestD) { BestD = D; Best = H; }
		}
		return Best;
	}

	/** 他最认同、又到了线的那国（没有返回空） */
	FCivilizationHandle MostIdentified(const FXWWorld& World, FPersonHandle H, float Line)
	{
		FCivilizationHandle Best;
		float BestV = Line - KINDA_SMALL_NUMBER;
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& T : Book->Ties)
			{
				const FCivilizationHandle C = T.Target.AsCivilization();
				const float V = T.Get(IdentityKind);
				if (C.IsSet() && World.GetEntities().FindCivilization(C) && V > BestV) { BestV = V; Best = C; }
			}
		}
		return Best;
	}
}

namespace XWCamps
{

const FCampParams& GetParams() { return XWParams::Get<FCampParams>(); }

FNetNode GetClan(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return FNetNode(); }
	for (const FRelationTie& T : Book->Ties)
	{
		if (T.HasLabel(ClanMemberKind) && T.Target.Kind == ENetNodeKind::Organization) { return T.Target; }
	}
	return FNetNode();
}

void GetMembers(const FXWWorld& World, FNetNode Clan, TArray<FPersonHandle>& Out)
{
	TArray<FNetNode> Subjects;
	XWNetwork::FindSubjectsToward(World, Clan, ClanMemberKind, Subjects);
	for (const FNetNode& N : Subjects)
	{
		const FPersonHandle H = N.AsPerson();
		if (World.GetEntities().FindPerson(H) && XWNetwork::HasLabel(World, N, ClanMemberKind, Clan)) { Out.Add(H); }
	}
	Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });   // 注册表序：确定
}

bool SameClan(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	const FNetNode CA = GetClan(World, A);
	return CA.IsSet() && CA == GetClan(World, B);
}

int32 SeedClans(FXWWorld& World, int32 Wanted)
{
	const FCampParams& P = GetParams();
	const FHexGrid& Grid = World.GetGrid();
	FRandomStream& Rand = World.GetRandom(EXWRandom::Birth);
	TArray<int32> Candidates;   // 全图空着、站得上的格（下标升序：确定）
	for (int32 Tile = 0; Tile < Grid.GetTileCount(); ++Tile)
	{
		if (!World.GetOccupancy().IsOccupied(Tile) && XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { Candidates.Add(Tile); }
	}
	if (Candidates.Num() == 0) { UE_LOG(LogTemp, Warning, TEXT("[XW] Adam cannot place anyone: no free passable tile on the map.")); return 0; }

	TArray<int32> Centers;
	int32 Born = 0, Tries = 0;
	while (Born < Wanted && Candidates.Num() > 0 && Tries++ < 10000)
	{
		const int32 Pick = Rand.RandRange(0, Candidates.Num() - 1);
		const int32 Center = Candidates[Pick];
		Candidates.RemoveAtSwap(Pick, 1, EAllowShrinking::No);
		if (Centers.ContainsByPredicate([&Grid, Center, &P](int32 C) { return Grid.GetDistance(C, Center) < P.ClanSpacing; })) { continue; }
		Centers.Add(Center);
		const int32 Size = FMath::Min(Wanted - Born, Rand.RandRange(P.ClanMin, P.ClanMax));
		FNetNode Clan;
		TArray<int32> Spiral;
		Grid.GetSpiral(Center, 3, Spiral);
		int32 Placed = 0;
		for (int32 Tile : Spiral)
		{
			if (Placed >= Size) { break; }
			if (!Grid.IsValidIndex(Tile) || World.GetOccupancy().IsOccupied(Tile) || !XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { continue; }
			// 出生池先用（照它的顺序），用完了随机生成（同原来的亚当投放）
			FPerson Person;
			FAppearance Authored;
			const bool bFromPool = World.TakeFromBirthPool(Person, Authored);
			if (!bFromPool) { Person = XWPersonTemplates::RollDefault(Rand); }
			Person.State = EPersonState::OnMap;
			Person.TileIndex = Tile;
			Person.MovementLeft = Person.MaxMovement;
			const FPersonHandle Handle = World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Person));
			if (!Handle.IsSet()) { continue; }
			XWEvents::Signal(World, TEXT("Born"), Handle);
			World.PlacePersonAt(Handle, Tile);
			if (bFromPool) { World.Appearances.Add(Handle, Authored); }
			if (FPerson* Spawned = World.GetEntities().FindPerson(Handle)) { XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool()); }   // 理性从池子里取（守恒）
			if (!Clan.IsSet())
			{
				const FPerson* First = World.GetEntities().FindPerson(Handle);
				Clan = XWNetwork::CreateOrganization(World, ClanKind, XWText::Fmt(TEXT("Clan.Name"), TEXT("Name"), FText::FromString(First ? First->Name : FString())), Handle);
			}
			XWNetwork::SetLabel(World, FNetNode::Of(Handle), ClanMemberKind, Clan, true, TEXT("Born"));
			XWKin::SetAdamAsParent(World, Handle);   // 他们都是亚当的孩子（亲属记亚当为父母、推算时跳过）
			++Placed;
			++Born;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[XW] Adam placed %d people in %d clans (wanted %d); he will not place more."), Born, Centers.Num(), Wanted);
	PickProphets(World);
	return Born;
}

int32 PickProphets(FXWWorld& World)
{
	const FCampParams& P = GetParams();
	const int32 Radius = XWOuterGods::GetWhisperRadius(World);
	// 现有的族群：中心取第一个族人站的格
	TArray<TPair<FNetNode, int32>> Clans;
	for (int32 Id = 0; Id < World.Network.Organizations.Num(); ++Id)
	{
		const FNetOrganization& O = World.Network.Organizations[Id];
		if (O.Kind != ClanKind || O.bEnded) { continue; }
		TArray<FPersonHandle> Members;
		GetMembers(World, FNetNode::OfOrganization(Id), Members);
		const FPerson* First = Members.Num() > 0 ? World.GetEntities().FindPerson(Members[0]) : nullptr;
		if (First && First->IsOnMap() && !First->Civilization.IsSet()) { Clans.Emplace(FNetNode::OfOrganization(Id), First->TileIndex); }
	}
	TSet<FNetNode> Used;
	int32 Picked = 0;
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle GodHandle : Gods)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God || God->bIsPlayerGod || !God->IsAlive() || !God->HasProjection() || GetProphet(World, GodHandle).IsSet()) { continue; }
		// 呓语圈里的族群（离投影最近的），没有就全图离投影最近的
		int32 Best = INDEX_NONE, BestD = MAX_int32;
		bool bBestInside = false;
		for (int32 I = 0; I < Clans.Num(); ++I)
		{
			if (Used.Contains(Clans[I].Key)) { continue; }
			const int32 D = World.GetGrid().GetDistance(God->ProjectionTile, Clans[I].Value);
			const bool bInside = D <= Radius;
			if ((bInside && !bBestInside) || (bInside == bBestInside && D < BestD)) { Best = I; BestD = D; bBestInside = bInside; }
		}
		if (Best == INDEX_NONE) { continue; }
		Used.Add(Clans[Best].Key);
		TArray<FPersonHandle> Members;
		GetMembers(World, Clans[Best].Key, Members);
		const FPersonHandle Prophet = Members.Num() > 0 ? Members[0] : FPersonHandle();
		if (!Prophet.IsSet()) { continue; }
		XWStances::SetBelief(World, Prophet, GodHandle, TEXT("Prophet"));
		XWNetwork::SetLabel(World, FNetNode::Of(GodHandle), ChosenKind, FNetNode::Of(Prophet), true, TEXT("Prophet"));
		XWNetwork::SetValue(World, FNetNode::Of(GodHandle), GazeKind, FNetNode::Of(Prophet), P.ProphetGaze, TEXT("Prophet"));
		++Picked;
		UE_LOG(LogTemp, Log, TEXT("[XW] %s chooses %s as prophet (%s the murmur circle)."), *God->Name, *XWNetwork::GetNodeName(World, FNetNode::Of(Prophet)), bBestInside ? TEXT("inside") : TEXT("outside"));
	}
	return Picked;
}

FPersonHandle GetProphet(const FXWWorld& World, FGodHandle God)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God));
	if (!Book) { return FPersonHandle(); }
	for (const FRelationTie& T : Book->Ties)
	{
		const FPerson* P = World.GetEntities().FindPerson(T.Target.AsPerson());
		if (P && T.HasLabel(ChosenKind) && !P->Civilization.IsSet()) { return T.Target.AsPerson(); }
	}
	return FPersonHandle();
}

bool Enqueue(FXWWorld& World, FPersonHandle Person, FCityHandle City)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->Civilization.IsSet() || !World.GetCities().Find(City)) { return false; }
	if (P->IsOnMap()) { P->QueueReturnTile = P->TileIndex; }
	XWNetwork::SetLabel(World, FNetNode::Of(Person), ImmigrantKind, FNetNode::Of(City), true, TEXT("Queued"));   // 一个人只排一座城（Exclusive）
	if (P->IsOnMap()) { World.TakePersonOffMap(Person); }   // 进了队就从地图上消失（不占格）
	return true;
}

FCityHandle GetQueuedCity(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return FCityHandle(); }
	for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(ImmigrantKind)) { return T.Target.AsCity(); } }
	return FCityHandle();
}

int32 CountQueued(const FXWWorld& World, FCityHandle City)
{
	TArray<FNetNode> Subjects;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(City), ImmigrantKind, Subjects);
	int32 N = 0;
	for (const FNetNode& S : Subjects) { if (XWNetwork::HasLabel(World, S, ImmigrantKind, FNetNode::Of(City))) { ++N; } }
	return N;
}

FPersonHandle PopImmigrant(FXWWorld& World, FCityHandle City)
{
	TArray<FNetNode> Subjects;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(City), ImmigrantKind, Subjects);
	TArray<TPair<int32, FPersonHandle>> Queue;   // 排进去的回合、人
	for (const FNetNode& S : Subjects)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, S, FNetNode::Of(City));
		if (Tie && Tie->HasLabel(ImmigrantKind)) { Queue.Emplace(Tie->LastTurn, S.AsPerson()); }
	}
	Queue.Sort([](const TPair<int32, FPersonHandle>& A, const TPair<int32, FPersonHandle>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value.Index < B.Value.Index; });
	for (const TPair<int32, FPersonHandle>& Q : Queue)
	{
		const FPerson* P = World.GetEntities().FindPerson(Q.Value);
		if (!P || P->Civilization.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Q.Value), ImmigrantKind, FNetNode::Of(City), false, TEXT("QueueStale")); continue; }
		if (!CityAccepts(World, City, Q.Value)) { continue; }   // 这种人由每回合的清理放回地图
		XWNetwork::SetLabel(World, FNetNode::Of(Q.Value), ImmigrantKind, FNetNode::Of(City), false, TEXT("Immigrated"));
		if (FPerson* M = World.GetEntities().FindPerson(Q.Value)) { M->QueueReturnTile = INDEX_NONE; }
		return Q.Value;
	}
	return FPersonHandle();
}

int32 Shelter(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Member)
{
	const FNetNode Clan = GetClan(World, Member);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	if (!Clan.IsSet() || !Capital.IsSet()) { return 0; }
	TArray<FPersonHandle> Members;
	GetMembers(World, Clan, Members);
	int32 N = 0;
	for (FPersonHandle H : Members)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->Civilization.IsSet() || GetQueuedCity(World, H).IsSet() || P->FounderSite != INDEX_NONE) { continue; }
		if (XWStances::GetIdentity(World, H, Civ) < GetParams().ShelterIdentity) { continue; }   // 不够的不来
		if (Enqueue(World, H, Capital)) { ++N; }
	}
	return N;
}

/**
 * 挡在这一格上的人让一步（同城址让路的规矩：同族群或信同一位神的无归属的人往旁边的空格挪，外人不让）。
 * 开国者常是营地正中间那一个（先知 = 族群里第一个投下的人），四周都是族人，不让就走不出去。
 */
static bool MakeWay(FXWWorld& World, FPersonHandle Walker, int32 Tile)
{
	const FPerson* W = World.GetEntities().FindPerson(Walker);
	if (!W) { return false; }
	const FNetNode Clan = XWCamps::GetClan(World, Walker);
	const TArray<FPersonHandle> Blockers(World.GetOccupancy().GetPeopleAt(Tile));
	for (FPersonHandle Other : Blockers)
	{
		if (Other == Walker) { continue; }
		const FPerson* O = World.GetEntities().FindPerson(Other);
		if (!O || O->Civilization.IsSet() || !O->IsStanding()) { return false; }
		const bool bSameSide = (Clan.IsSet() && XWCamps::GetClan(World, Other) == Clan) || (W->MainGod.IsSet() && O->MainGod == W->MainGod);
		if (!bSameSide) { return false; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(Tile, Around);
		const FMovementCostParams Cost = World.GetMovementParamsFor(Other);
		bool bStepped = false;
		for (int32 T : Around)   // 网格邻格序 —— 确定性
		{
			if (T == W->TileIndex || !XWMovement::IsStandable(World.GetMap(), T, Cost) || !World.CanStandAt(Other, T)) { continue; }
			if (World.PlacePersonAt(Other, T)) { bStepped = true; break; }
		}
		if (!bStepped) { return false; }
	}
	return true;
}

bool WalkToward(FPersonHandle Handle, int32 GoalTile, FXWWorld& World)
{
	FPathResult Path = World.PlanPath(Handle, GoalTile, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);   // 整条路、绕开站不上的格
	const bool bAround = Path.bSuccess && Path.GetStepCount() > 0;
	if (!bAround) { Path = World.PlanPath(Handle, GoalTile, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ false); }   // 绕不开（被族人围着）：照直走，挡路的同族让开
	if (!Path.bSuccess || Path.GetStepCount() == 0) { return false; }
	bool bMoved = false;
	for (int32 Step = 1; Step < Path.Tiles.Num(); ++Step)   // 一格一格走（占位、移动力、视野都在那一个入口里）
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->MovementLeft <= 0.0f) { break; }
		if (!World.MovePersonTo(Handle, Path.Tiles[Step]))
		{
			if (bAround || !MakeWay(World, Handle, Path.Tiles[Step]) || !World.MovePersonTo(Handle, Path.Tiles[Step])) { break; }
		}
		bMoved = true;
	}
	return bMoved;
}

/**
 * 排进 City 的队：先走到那国的国境里（用户 2026-10-26 定：走到城境再排，地图上看得见人往城里去）。
 * 朝那座城自己的、站得上去的最近一格走；进了那国的领土就排。返回 true = 这回合有着落了（排上了或在路上），不再跟营地一起过
 */
static bool WalkThenEnqueue(FXWWorld& World, FPersonHandle Handle, FCityHandle City)
{
	const FCity* C = World.GetCities().Find(City);
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!C || !P || !P->IsOnMap()) { return false; }
	auto InBorder = [&World, C](int32 Tile)
	{
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
		return Owner && Owner->Civilization == C->Civilization;
	};
	if (!InBorder(P->TileIndex))
	{
		const FHexGrid& G = World.GetGrid();
		const FMovementCostParams Cost = World.GetMovementParamsFor(Handle);
		int32 Goal = INDEX_NONE, Best = MAX_int32;
		for (int32 Tile : C->OwnedTiles)   // 城自己的格（领土序）—— 确定性
		{
			if (Tile == C->CenterTile || !XWMovement::IsStandable(World.GetMap(), Tile, Cost)) { continue; }
			const int32 D = G.GetDistance(P->TileIndex, Tile);
			if (D < Best) { Best = D; Goal = Tile; }
		}
		if (Goal == INDEX_NONE) { return false; }
		WalkToward(Handle, Goal, World);
		P = World.GetEntities().FindPerson(Handle);
		if (!P || !P->IsOnMap() || !InBorder(P->TileIndex)) { return true; }   // 在路上
	}
	return Enqueue(World, Handle, City);
}

int32 TickCamps(FXWWorld& World)
{
	const FCampParams& P = GetParams();
	ReleaseStale(World);

	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&People](FPersonHandle H, const FPerson& Person)
	{
		// 地图上、无归属、站着的凡人（凡人这一条挡掉了亚当）
		if (Person.Rank != ESequenceRank::Mortal || Person.IsMonster() || Person.Civilization.IsSet() || !Person.IsOnMap() || Person.IsIncapacitated()) { return; }
		People.Add(H);
	});

	int32 Moved = 0;
	TMap<FNetNode, TArray<FPersonHandle>> Camps;
	for (FPersonHandle H : People)   // 槽位序 —— 确定性
	{
		const FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person || !Person->IsOnMap()) { continue; }
		if (Person->FounderSite != INDEX_NONE) { if (WalkFounder(H, World)) { ++Moved; } continue; }   // 开国者一个人走到城址
		// 信的神有了文明：走到那国离他最近的城的国境里再排；没转过来的认同哪国够了，走到那国首都的国境里排
		if (Person->MainGod.IsSet())
		{
			const FGod* God = World.GetGods().Find(Person->MainGod);
			const FCityHandle City = God && God->PrimaryBeliever.IsSet() ? NearestCityOf(World, God->PrimaryBeliever, Person->TileIndex) : FCityHandle();
			if (City.IsSet() && WalkThenEnqueue(World, H, City)) { continue; }
		}
		if (const FCivilizationHandle Civ = MostIdentified(World, H, P.JoinIdentity); Civ.IsSet())
		{
			const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
			if (Capital.IsSet() && WalkThenEnqueue(World, H, Capital)) { continue; }
		}
		if (const FNetNode Clan = GetClan(World, H); Clan.IsSet()) { Camps.FindOrAdd(Clan).Add(H); }
	}

	// 营地吃营地的格：族人站的格和周围一圈的食物合起来，不够每人每回合掉神性（不饿死）
	const FYieldTable& Table = FYieldTable::GetPlaceholder();
	for (const TPair<FNetNode, TArray<FPersonHandle>>& Camp : Camps)
	{
		TSet<int32> Tiles;
		for (FPersonHandle H : Camp.Value)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person) { continue; }
			TArray<int32> Ring;
			World.GetGrid().GetSpiral(Person->TileIndex, 1, Ring);
			for (int32 T : Ring) { if (World.GetGrid().IsValidIndex(T)) { Tiles.Add(T); } }
		}
		float Food = 0.0f;
		for (int32 T : Tiles) { Food += Table.ComputeTileYields(World.GetMap(), T).Get(EYieldType::Food); }
		if (Food >= Camp.Value.Num() * P.FoodPerPerson) { continue; }
		for (FPersonHandle H : Camp.Value)
		{
			if (FPerson* Person = World.GetEntities().FindPerson(H)) { Person->BoundReason = FMath::Max(1.0f, Person->BoundReason - P.HungerDivinity); }
		}
	}
	return Moved;
}

} // namespace XWCamps
