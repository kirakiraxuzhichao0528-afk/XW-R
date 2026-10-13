// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapCharacterLayer.h"

#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Render/XWMapRenderer.h"
#include "World/XWWorld.h"
#include "Vision/CivilizationKnowledge.h"

AXWMapCharacterLayer::AXWMapCharacterLayer()
{
	// ⭐ 这个 Actor 自己不需要 Tick —— ⚠️ 动的是每个角色组件（billboard + 动画）
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AXWMapCharacterLayer::RefreshFromWorld(FXWWorld& InWorld, const AXWMapRenderer& InRenderer)
{
	if (!InWorld.IsValid())
	{
		ReleaseAll();
		return false;
	}

	// ⚠️ 这一轮看见的人 —— ⭐ 没看见的在最后统一收回池子
	TSet<FPersonHandle> Seen;
	Seen.Reserve(ActiveByPerson.Num());

	int32 OnMapCount = 0;   // 地图上的人**总数**（含超过上限没画的）
	int32 PlacedCount = 0;
	bool bAcquireFailed = false;

	const FCivilizationKnowledge* FogKnowledge = FogViewer.IsSet() ? InWorld.GetKnowledge(FogViewer) : nullptr;   // 战争迷雾（E-5）
	InWorld.GetEntities().ForEachPerson(
		[&](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Person.IsOnMap() || Person.TileIndex == INDEX_NONE) { return; }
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
					Actor->Character, InWorld.GetOrRollAppearance(Handle));

				if (!IdleClip.IsNone() && Actor->Character)
				{
					Actor->Character->PlayAnimation(IdleClip);
				}

				FShown Fresh;
				Fresh.Actor = Actor;
				Shown = &ActiveByPerson.Add(Handle, Fresh);
			}

			Seen.Add(Handle);

			// ⚠️ 没挪窝就别再设一次变换 —— ⭐ 一次 `SetActorLocation` 要推着
			//    43 个组件重算，51 个人每回合白推一遍是实打实的开销。
			if (Shown->Tile != Person.TileIndex)
			{
				// ⭐ 水域站海床、陆地站顶面 —— ⚠️ 这条判断在渲染器里，白膜层共用同一条
				const FTile& Under = InWorld.GetMap().GetTile(Person.TileIndex);
				PlaceOnTile(Shown->Actor,
					InRenderer.GetTileStandAnchor(Person.TileIndex, Under.IsWater()),
					Shown->FootOffset);
				Shown->Tile = Person.TileIndex;
			}

			++PlacedCount;
		});

	// --- ⭐ 这一轮没看见的人：进城了、死了、或者被上限挤掉了 —— 收回池子 ---
	for (auto It = ActiveByPerson.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			Release(It.Value().Actor);
			It.RemoveCurrent();
		}
	}

	// ⚠️ 上限撞上了要出声 —— ⭐ 否则"有些人没有脸"看起来像 bug
	if (OnMapCount > PlacedCount && !bWarnedCapped)
	{
		bWarnedCapped = true;
		UE_LOG(LogTemp, Warning,
			TEXT("[XWMapCharacterLayer] %d people on the map, over the cap %d; ")
			TEXT("the extra ones are drawn as placeholder cones this round. Raise MaxCharacters to draw all (measure frame time first)"),
			OnMapCount, MaxCharacters);
	}

	// ⚠️ 人数变了才出声 —— ⭐ 每回合刷一行会把日志淹掉，
	//    ⭐⭐ 但「摆了几个」必须查得到：这正是用户看不见人时第一个要问的数。
	if (PlacedCount != LastLoggedCount)
	{
		LastLoggedCount = PlacedCount;
		UE_LOG(LogTemp, Log,
			TEXT("[XWMapCharacterLayer] %d paper dolls (%d people on the map | %d idle in the pool)"),
			PlacedCount, OnMapCount, FreePool.Num());
	}

	// ⭐⭐ 只有「该画的都画出来了」才敢让调用方关掉白膜层
	return !bAcquireFailed && PlacedCount >= OnMapCount;
}

void AXWMapCharacterLayer::ReleaseAll()
{
	for (auto& Pair : ActiveByPerson)
	{
		Release(Pair.Value.Actor);
	}
	ActiveByPerson.Reset();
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
			UE_LOG(LogTemp, Warning,
				TEXT("[XWMapCharacterLayer] CM2D rig cannot be built (missing data asset?);")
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
