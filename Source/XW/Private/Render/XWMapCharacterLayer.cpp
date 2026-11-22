// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapCharacterLayer.h"

#include "Camera/PlayerCameraManager.h"
#include "CharacterMaker2D/XWCM2DAnimAsset.h"
#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Game/XWGameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Movement/HexPathfinder.h"
#include "Render/XWMapRenderer.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/WorldAppearance.h"
#include "World/WorldMovement.h"
#include "Vision/CivilizationKnowledge.h"
#include "Game/XWGameLog.h"

namespace
{
	// 包里的片段名（Layer Lab 2D Minimal - Character Maker 的 16 个，用到的这几个）
	const FName WalkClip(TEXT("Walk"));
	const FName RunClip(TEXT("Run"));
	const FName AttackClip(TEXT("Attack"));
	const FName DoubleAttackClip(TEXT("Double Attack"));
	const FName SkillClip(TEXT("Skill"));
	const FName StunClip(TEXT("Stun"));
	const FName RollClip(TEXT("Roll"));
	const FName DefeatClip(TEXT("Defeat"));
	const FName VictoryClip(TEXT("Victory"));
	const FName DanceClip(TEXT("Dance"));
	const FName DeadClips[] = { FName(TEXT("Dead1")), FName(TEXT("Dead2")), FName(TEXT("Dead3")) };

	/** 死了以后留多久再收回（片段播完之后） */
	constexpr float DeadLinger = 0.6f;
}

AXWMapCharacterLayer::AXWMapCharacterLayer()
{
	// 走路、排着的动作要按帧推（2026-11-02 起）；没人在动时 Tick 几乎什么都不做
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AXWMapCharacterLayer::RefreshFromWorld(FXWWorld& InWorld, const AXWMapRenderer& InRenderer)
{
	if (!InWorld.IsValid())
	{
		ReleaseAll();
		return false;
	}

	const UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
	const bool bQuick = Settings && Settings->IsQuickAnimations();
	const bool bNewWorld = &InWorld != LastWorld;   // 读档、重开：人直接摆好，现有的事件当看过
	LastWorld = &InWorld;

	// ⚠️ 这一轮看见的人 —— ⭐ 没看见的在最后统一收回池子
	TSet<FPersonHandle> Seen;
	Seen.Reserve(ActiveByPerson.Num());

	int32 Walking = 0;      // 这一轮开始走路的人数（动作日志用）
	int32 OnMapCount = 0;   // 地图上的人**总数**（含超过上限没画的）
	int32 PlacedCount = 0;
	bool bAcquireFailed = false;

	const FCivilizationKnowledge* FogKnowledge = FogViewer.IsSet() ? InWorld.GetKnowledge(FogViewer) : nullptr;   // 战争迷雾（E-5）
	const FHexPathfinder Pathfinder(InWorld.GetGrid(), InWorld.GetMap());
	InWorld.GetEntities().ForEachPerson(
		[&](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Person.IsOnMap() || Person.TileIndex == INDEX_NONE || InWorld.GetMap().IsArenaTile(Person.TileIndex)) { return; }   // 在隐藏带子里打神迹的人不画（镜头切过去看那一层以后再做，B8c / B2-7）
			if (FogKnowledge && Person.Civilization != FogViewer && !FogKnowledge->IsVisible(Person.TileIndex)) { return; }   // 迷雾里的别人不画

			++OnMapCount;

			// ⚠️ 上限之外的人这一轮不画 —— ⭐ 但白膜层会保持开着，他们不会消失
			if (PlacedCount >= MaxCharacters) { return; }

			FShown* Shown = ActiveByPerson.Find(Handle);

			if (!Shown || !IsValid(Shown->Actor))
			{
				AXWCM2DCharacterActor* Actor = Acquire();
				if (!Actor)
				{
					bAcquireFailed = true;
					return;
				}

				// ⭐⭐ 外观只在**第一次接手这个人**时套一遍 ——
				//    ⚠️ 每回合重套一次是纯浪费：一个人的长相不会变。
				//    ⚠️⚠️ 解析不到的部件在桥那一层会出声（Warning），这里不吞。
				XWCM2DAppearance::ApplyToCharacter(
					Actor->Character, XWAppearance::GetOrRollAppearance(InWorld, Handle));

				FShown Fresh;
				Fresh.Actor = Actor;
				Shown = &ActiveByPerson.Add(Handle, Fresh);
			}

			Seen.Add(Handle);
			Shown->bDowned = Person.IsIncapacitated();
			if (!Shown->bDowned && Shown->Acts.RemoveAll([](const FAct& A) { return A.bHold; }) > 0) { Shown->bActStarted = false; }   // 救回来了：不再倒着

			// ⚠️ 没挪窝就别再设一次变换 —— ⭐ 一次 `SetActorLocation` 要推着
			//    43 个组件重算，51 个人每回合白推一遍是实打实的开销。
			if (Shown->Tile != Person.TileIndex)
			{
				// ⭐ 水域站海床、陆地站顶面 —— ⚠️ 这条判断在渲染器里，白膜层共用同一条
				const int32 From = Shown->Tile;
				const FTile& Under = InWorld.GetMap().GetTile(Person.TileIndex);
				const FVector Anchor = InRenderer.GetTileStandAnchor(Person.TileIndex, Under.IsWater());
				const bool bWalk = !bQuick && !bNewWorld && From != INDEX_NONE;
				if (!bWalk || Shown->FootOffset == 0.0f)
				{
					PlaceOnTile(Shown->Actor, Anchor, Shown->FootOffset);   // 第一次见到、快速动画、读档：直接到位（也顺便量脚底）
				}
				if (bWalk)
				{
					// 沿路走过去：照规则那边的走法求一条路（含门扉互通的一步），求不到就直线
					FPathRequest Request;
					Request.StartTile = From;
					Request.GoalTile = Person.TileIndex;
					Request.CostParams = XWMovement::GetMovementParamsFor(InWorld, Handle);
					Request.bAllowBlockedGoal = true;
					FPathResult Route = Pathfinder.FindPath(Request);
					if (!Route.bSuccess || Route.Tiles.Num() < 2) { Route.Tiles = { From, Person.TileIndex }; }
					const float Scale = FMath::Max(CharacterScale, 0.01f);
					Shown->Path.Reset();
					Shown->Path.Add(Shown->Actor->GetActorLocation());
					for (int32 I = 1; I < Route.Tiles.Num(); ++I)
					{
						const int32 T = Route.Tiles[I];
						Shown->Path.Add(InRenderer.GetTileStandAnchor(T, InWorld.GetMap().GetTile(T).IsWater()) + FVector(0.0f, 0.0f, Shown->FootOffset * Scale));
					}
					const int32 Steps = Shown->Path.Num() - 1;
					Shown->PathTime = 0.0f;
					Shown->PathSeconds = FMath::Min(MaxMoveSeconds, SecondsPerTile * Steps);
					Shown->Acts.Reset();   // 上一段没播完的不要了：新的一段从走开始
					Shown->bActStarted = false;
					Play(*Shown, Steps > RunAboveTiles ? RunClip : WalkClip);
					++Walking;
					FaceToward(*Shown, Shown->Path.Last() - Shown->Path[0]);
				}
				Shown->Tile = Person.TileIndex;
			}

			if (Shown->Path.Num() == 0 && Shown->Acts.Num() == 0) { Rest(*Shown); }

			++PlacedCount;
		});

	// --- 这一轮新发生的事：给看得见的人排动作 ---
	if (bNewWorld)
	{
		SeenEvents.Reset();
		for (const FWorldEvent& E : InWorld.RecentEvents)
		{
			SeenEvents.Add(FString::Printf(TEXT("%d|%d|%s|%s|%d|%s"), E.Turn, (int32)E.Kind, *E.Person.ToString(), *E.Other.ToString(), E.Count, *E.Id.ToString()));
		}
	}
	else
	{
		QueueEvents(InWorld, bQuick);
	}

	const int32 DyingBefore = Dying.Num();

	// --- ⭐ 这一轮没看见的人：进城了、死了、或者被上限挤掉了 —— 收回池子；死了的先在原地播死亡 ---
	for (auto It = ActiveByPerson.CreateIterator(); It; ++It)
	{
		if (Seen.Contains(It.Key())) { continue; }
		FShown& Gone = It.Value();
		const bool bDead = !bNewWorld && !InWorld.GetEntities().FindPerson(It.Key());   // 人从注册表里没了 = 死了（规则侧不另记事件，用户定）
		const FName DeadClip = DeadClips[FMath::Abs(It.Key().Index + It.Key().Generation) % UE_ARRAY_COUNT(DeadClips)];
		if (bDead && IsValid(Gone.Actor) && Play(Gone, DeadClip))
		{
			if (Gone.Path.Num() > 0) { Gone.Actor->SetActorLocation(Gone.Path.Last()); }
			Dying.Add({ Gone.Actor, ClipSeconds(Gone, DeadClip) + DeadLinger });
		}
		else
		{
			Release(Gone.Actor);
		}
		It.RemoveCurrent();
	}

	// 这一轮排了什么动作（有动静才出声；进游戏核对动画用，2026-11-02）
	int32 Queued = 0;
	for (const auto& Pair : ActiveByPerson) { Queued += Pair.Value.Acts.Num(); }
	if (Walking > 0 || Queued > 0 || Dying.Num() > DyingBefore)
	{
		UE_LOG(LogXW, Log, TEXT("[XW.MapCharacterLayer] animate: %d walking, %d actions queued, %d dying%s"),
			Walking, Queued, Dying.Num() - DyingBefore, bQuick ? TEXT(" (quick animations)") : TEXT(""));
	}

	// ⚠️ 上限撞上了要出声 —— ⭐ 否则"有些人没有脸"看起来像 bug
	if (OnMapCount > PlacedCount && !bWarnedCapped)
	{
		bWarnedCapped = true;
		UE_LOG(LogXW, Warning,
			TEXT("[XW.MapCharacterLayer] %d people on the map, over the cap %d; ")
			TEXT("the extra ones are drawn as placeholder cones this round. Raise MaxCharacters to draw all (measure frame time first)"),
			OnMapCount, MaxCharacters);
	}

	// ⚠️ 人数变了才出声 —— ⭐ 每回合刷一行会把日志淹掉，
	//    ⭐⭐ 但「摆了几个」必须查得到：这正是用户看不见人时第一个要问的数。
	if (PlacedCount != LastLoggedCount)
	{
		LastLoggedCount = PlacedCount;
		UE_LOG(LogXW, Log,
			TEXT("[XW.MapCharacterLayer] %d paper dolls (%d people on the map | %d idle in the pool)"),
			PlacedCount, OnMapCount, FreePool.Num());
	}

	// ⭐⭐ 只有「该画的都画出来了」才敢让调用方关掉白膜层
	return !bAcquireFailed && PlacedCount >= OnMapCount;
}

void AXWMapCharacterLayer::QueueEvents(FXWWorld& InWorld, bool bQuick)
{
	auto Push = [this, bQuick](FPersonHandle Who, FName Clip, float Seconds = 0.0f, bool bHold = false)
	{
		FShown* S = ActiveByPerson.Find(Who);
		if (!S || (bQuick && !bHold)) { return; }   // 快速动画只留倒下（死亡在收回时播）
		for (const FAct& A : S->Acts) { if (A.Clip == Clip) { return; } }   // 同一回合同种动作并成一次
		S->Acts.Add({ Clip, Seconds, bHold });
	};
	for (const FWorldEvent& E : InWorld.RecentEvents)
	{
		const FString Key = FString::Printf(TEXT("%d|%d|%s|%s|%d|%s"), E.Turn, (int32)E.Kind, *E.Person.ToString(), *E.Other.ToString(), E.Count, *E.Id.ToString());
		if (SeenEvents.Contains(Key)) { continue; }
		SeenEvents.Add(Key);
		switch (E.Kind)
		{
		case EWorldEventKind::Attacked:
			if (FShown* A = ActiveByPerson.Find(E.Other); A && !bQuick)   // 出手的朝向挨打的人
			{
				if (const FShown* T = ActiveByPerson.Find(E.Person); T && IsValid(T->Actor) && IsValid(A->Actor)) { FaceToward(*A, T->Actor->GetActorLocation() - A->Actor->GetActorLocation()); }
			}
			Push(E.Other, E.Count >= 2 ? DoubleAttackClip : AttackClip);
			Push(E.Person, StunClip, HitSeconds);
			break;
		case EWorldEventKind::Evaded:          Push(E.Person, RollClip); break;
		case EWorldEventKind::DomainDeployed:  Push(E.Person, SkillClip); break;
		case EWorldEventKind::Downed:          Push(E.Person, DefeatClip, 0.0f, true); break;
		case EWorldEventKind::LeftBattle:      if (const FPerson* P = InWorld.GetEntities().FindPerson(E.Person); P && !P->IsIncapacitated()) { Push(E.Person, VictoryClip); } break;
		case EWorldEventKind::Promoted:        Push(E.Person, VictoryClip); break;
		case EWorldEventKind::Married:         Push(E.Person, DanceClip); Push(E.Other, DanceClip); break;
		default: break;
		}
	}
	// 走着的人走到了再播；站着的这就开始
	for (auto& Pair : ActiveByPerson)
	{
		FShown& S = Pair.Value;
		if (S.Path.Num() == 0 && S.Acts.Num() > 0 && !S.bActStarted)
		{
			S.ActTime = 0.0f;
			S.bActStarted = true;
			if (!Play(S, S.Acts[0].Clip)) { S.Acts.RemoveAt(0); S.bActStarted = false; }
		}
	}
	if (SeenEvents.Num() > 4096) { SeenEvents.Reset(); for (const FWorldEvent& E : InWorld.RecentEvents) { SeenEvents.Add(FString::Printf(TEXT("%d|%d|%s|%s|%d|%s"), E.Turn, (int32)E.Kind, *E.Person.ToString(), *E.Other.ToString(), E.Count, *E.Id.ToString())); } }   // 事件只留最近几回合，见过的表别越攒越大
}

void AXWMapCharacterLayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	for (auto& Pair : ActiveByPerson)
	{
		FShown& S = Pair.Value;
		if (!IsValid(S.Actor)) { continue; }

		// 走路：沿站点匀速插值
		if (S.Path.Num() > 0)
		{
			S.PathTime += DeltaSeconds;
			const int32 Segments = S.Path.Num() - 1;
			const float Alpha = S.PathSeconds > 0.0f ? FMath::Clamp(S.PathTime / S.PathSeconds, 0.0f, 1.0f) : 1.0f;
			const float Along = Alpha * Segments;
			const int32 Seg = FMath::Min(FMath::FloorToInt(Along), Segments - 1);
			if (Segments > 0) { S.Actor->SetActorLocation(FMath::Lerp(S.Path[Seg], S.Path[Seg + 1], Along - Seg)); }
			if (Alpha >= 1.0f)
			{
				S.Actor->SetActorLocation(S.Path.Last());
				S.Path.Reset();
				S.bActStarted = false;
			}
			else
			{
				continue;
			}
		}

		// 排着的动作：一个播完接下一个；倒下停在最后一帧
		if (S.Acts.Num() > 0)
		{
			if (!S.bActStarted)
			{
				S.ActTime = 0.0f;
				S.bActStarted = true;
				if (!Play(S, S.Acts[0].Clip)) { S.Acts.RemoveAt(0); S.bActStarted = false; continue; }
			}
			S.ActTime += DeltaSeconds;
			const FAct& Act = S.Acts[0];
			const float Length = Act.Seconds > 0.0f ? Act.Seconds : ClipSeconds(S, Act.Clip);
			if (Act.bHold || S.ActTime < Length) { if (Act.bHold && S.Acts.Num() > 1 && S.ActTime >= Length) { S.Acts.RemoveAt(0); S.bActStarted = false; } continue; }
			S.Acts.RemoveAt(0);
			S.bActStarted = false;
			if (S.Acts.Num() > 0) { continue; }
		}
		Rest(S);
	}

	for (int32 I = Dying.Num() - 1; I >= 0; --I)
	{
		Dying[I].Left -= DeltaSeconds;
		if (Dying[I].Left <= 0.0f)
		{
			Release(Dying[I].Actor);
			Dying.RemoveAtSwap(I);
		}
	}
}

bool AXWMapCharacterLayer::Play(FShown& Shown, FName Clip)
{
	if (!IsValid(Shown.Actor) || !Shown.Actor->Character || Clip.IsNone()) { return false; }
	if (Shown.Playing == Clip) { return true; }
	if (!Shown.Actor->Character->PlayAnimation(Clip)) { return false; }
	Shown.Playing = Clip;
	return true;
}

float AXWMapCharacterLayer::ClipSeconds(const FShown& Shown, FName Clip) const
{
	const UXWCM2DAnimSetAsset* Set = IsValid(Shown.Actor) && Shown.Actor->Character ? Shown.Actor->Character->AnimSet.Get() : nullptr;
	const FXWCM2DAnimClip* Found = Set ? Set->FindClip(Clip) : nullptr;
	return Found ? Found->Duration : 0.0f;
}

void AXWMapCharacterLayer::Rest(FShown& Shown)
{
	if (Shown.bDowned) { Play(Shown, DefeatClip); return; }
	Play(Shown, IdleClip);
}

void AXWMapCharacterLayer::FaceToward(FShown& Shown, const FVector& Delta) const
{
	if (!IsValid(Shown.Actor) || !Shown.Actor->Character || Delta.IsNearlyZero()) { return; }
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector Right = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector) : FVector::RightVector;
	const float Side = FVector::DotProduct(Delta, Right);
	if (!FMath::IsNearlyZero(Side)) { Shown.Actor->Character->SetFacingRight(Side > 0.0f); }
}

void AXWMapCharacterLayer::ReleaseAll()
{
	for (auto& Pair : ActiveByPerson)
	{
		Release(Pair.Value.Actor);
	}
	ActiveByPerson.Reset();
	for (const FDying& D : Dying) { Release(D.Actor); }
	Dying.Reset();
}

AXWCM2DCharacterActor* AXWMapCharacterLayer::Acquire()
{
	// --- ⭐ 先翻池子 ---
	while (FreePool.Num() > 0)
	{
		AXWCM2DCharacterActor* Reused = FreePool.Pop();
		if (!IsValid(Reused)) { continue; }

		Reused->SetActorHiddenInGame(false);
		if (Reused->Character)
		{
			Reused->Character->SetComponentTickEnabled(true);
			Reused->Character->StopAnimation();   // 上一个人播到一半的（死亡、倒地）归位
		}
		return Reused;
	}

	UWorld* World = GetWorld();
	if (!World) { return nullptr; }

	FActorSpawnParameters Params;
	Params.Owner = this;
	// ⚠️ 不往关卡里留痕迹 —— ⭐ 这些 Actor 是**表现层**的，存档里没有它们
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AXWCM2DCharacterActor* Spawned = World->SpawnActor<AXWCM2DCharacterActor>(
		AXWCM2DCharacterActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);

	if (!Spawned || !Spawned->Character)
	{
		return nullptr;
	}

	// ⚠️ `BeginPlay` 里已经建过一次（`bBuildOnBeginPlay`）；⭐ 这里是兜底。
	if (!Spawned->Character->IsBuilt())
	{
		Spawned->Character->BuildRig();
	}

	// ⚠️⚠️ 建不出来 = 数据资产（Rig / Parts / Presets）或精灵缺失 ——
	//    ⭐ 出声一次，把这个 Actor 丢掉，整层退回白膜。
	//    ⚠️ 静默失败的话，症状是"地图上一个人都没有"，查起来要命。
	if (!Spawned->Character->IsBuilt())
	{
		if (!bWarnedNoAssets)
		{
			bWarnedNoAssets = true;
			UE_LOG(LogXW, Warning,
				TEXT("[XW.MapCharacterLayer] CM2D rig cannot be built (missing data asset?);")
				TEXT(" people on the map fall back to placeholder cones. Run Scripts/import_2d_charactermaker.py first"));
		}
		Spawned->Destroy();
		return nullptr;
	}

	// ⭐ 俯视角下必须 billboard —— ⚠️ 这套美术每个部件只有一套图，没有背面
	Spawned->Character->bBillboard = true;

	AllSpawned.Add(Spawned);
	return Spawned;
}

void AXWMapCharacterLayer::Release(AXWCM2DCharacterActor* Actor)
{
	if (!IsValid(Actor)) { return; }

	Actor->SetActorHiddenInGame(true);

	// ⚠️ 藏起来还在 Tick 的话，池子里躺着的角色仍然每帧对相机转身 —— ⭐ 白烧
	if (Actor->Character)
	{
		Actor->Character->SetComponentTickEnabled(false);
	}

	FreePool.Add(Actor);
}

void AXWMapCharacterLayer::PlaceOnTile(AXWCM2DCharacterActor* Actor,
	const FVector& StandAnchor, float& InOutFootOffset)
{
	if (!IsValid(Actor)) { return; }

	const float Scale = FMath::Max(CharacterScale, 0.01f);
	Actor->SetActorScale3D(FVector(Scale));

	// ⚠️⚠️ 原点**不是脚底** —— ⭐ 原点在影子那一层，脚还在它下面一截，
	//    对齐原点就会浮空（捏人关卡 2026-09-18 踩过，那里也是这么补的）。
	if (InOutFootOffset == 0.0f)
	{
		// ⚠️ 用 `GetVisibleBoundsWorldZ` 而不是 `GetActorBounds`：⭐ 后者把**藏着的**
		//    武器和 Dead 组也算进去，实测能把 100 uu 撑到 145 uu。
		//    ⭐⭐ 只量这一次：先把原点对上，量出脚底差多少，⚠️ 之后每回合直接加。
		Actor->SetActorLocation(StandAnchor);

		float MinZ = 0.0f;
		float MaxZ = 0.0f;
		if (Actor->Character && Actor->Character->GetVisibleBoundsWorldZ(MinZ, MaxZ))
		{
			// ⭐ 存的是**缩放 1 时**的量 —— ⚠️ 缩放改了这个数才好跟着缩
			InOutFootOffset = (StandAnchor.Z - MinZ) / Scale;
		}
	}

	Actor->SetActorLocation(
		StandAnchor + FVector(0.0f, 0.0f, InOutFootOffset * Scale));
}
