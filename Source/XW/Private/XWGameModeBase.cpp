// Copyright Epic Games, Inc. All Rights Reserved.

#include "XWGameModeBase.h"

#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

#include "MapGen/MapGenerator.h"
#include "Render/XWMapCameraPawn.h"
#include "Render/XWMapRenderer.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

AXWGameModeBase::AXWGameModeBase()
{
	DefaultPawnClass = AXWMapCameraPawn::StaticClass();

	// ⚠️ GameMode 默认不 Tick —— ⭐ 而观察者模式的全部意义就是它自己会跑
	PrimaryActorTick.bCanEverTick = true;
}

// ⭐ 空析构，但**必须在这里** —— ⚠️ 见头文件里那段为什么
AXWGameModeBase::~AXWGameModeBase() = default;

void AXWGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	// --- ⭐⭐ 造这一局的世界 ---
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = MapWidth;
		Params.HexHeight = MapHeight;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = CivilizationCount;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		World = MakeUnique<FXWWorld>();
		World->InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World->StartGame();
	}

	// --- ⭐⭐⭐ **把这个世界交给渲染器画** ---
	//
	//   ⚠️⚠️ 关键的一步：⭐ 渲染器原本会 `RegenerateFromStoredParams()`
	//      **自己再生成一张地图** —— ⭐⭐ 那张图和模拟跑的**不是同一个世界**。
	//   ⚠️ 于是「城建在哪」「人走到哪」会画在一张对不上的地图上，
	//      ⭐ 而且看起来毫无破绽（两张图都是合法地图）。
	for (TActorIterator<AXWMapRenderer> It(GetWorld()); It; ++It)
	{
		Renderer = *It;
		break;
	}

	if (!Renderer)
	{
		// ⚠️ 关卡里没摆渲染器 —— ⭐ 自己生一个，别让 PIE 变成空场景
		Renderer = GetWorld()->SpawnActor<AXWMapRenderer>();
	}

	if (Renderer)
	{
		Renderer->BuildFromWorld(World->GetGenResult());
		Renderer->RefreshMarkers(*World);
	}
	else
	{
		UE_LOG(LogTemp, Error,
			TEXT("[XW] ⚠️⚠️ 观察者模式：**没有渲染器** —— 地图画不出来。"));
	}

	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐ 观察者模式开跑：种子 %d｜%dx%d｜文明 %d｜每秒 %.1f 回合。"
			 "⭐ 空格暂停 · →单步 · +/- 调速 · 1234 切图层 · H 隐藏文字"),
		Seed, MapWidth, MapHeight, CivilizationCount, TurnsPerSecond);
}

void AXWGameModeBase::StepOnce()
{
	if (!World.IsValid()) { return; }
	if (StopAtTurn > 0 && World->GetCurrentTurn() >= StopAtTurn) { return; }

	World->AdvanceTurn();

	if (Renderer)
	{
		Renderer->RefreshMarkers(*World);
	}
}

void AXWGameModeBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	PollHotkeys();

	if (!bPaused && World.IsValid())
	{
		// ⚠️ 用累加器而不是「每帧一回合」—— ⭐ 否则速度跟着帧率走，
		//    ⭐⭐ 而这个 demo 要的是**看得清**，不是跑得快。
		Accumulator += DeltaSeconds * FMath::Max(0.1f, TurnsPerSecond);

		// ⚠️ 一帧最多补 8 回合 —— ⭐ 卡了一下之后别一口气跳一百回合
		int32 Guard = 0;
		while (Accumulator >= 1.0f && Guard < 8)
		{
			Accumulator -= 1.0f;
			++Guard;
			StepOnce();
		}
	}

	if (bShowText)
	{
		DrawOverlay();
	}
}

void AXWGameModeBase::PollHotkeys()
{
	// ⭐ 走**轮询**而不是输入绑定 —— ⚠️ GameMode 本身收不到输入，
	//    ⭐⭐ 而为几个快捷键去搭一套 InputComponent 不值得（用户定：不做控件）。
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) { return; }

	if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) { bPaused = !bPaused; }
	if (PC->WasInputKeyJustPressed(EKeys::H))        { bShowText = !bShowText; }

	// ⭐ 单步 —— ⚠️ 暂停时才有意义，⭐ 但不拦着：没暂停时它只是多走一回合
	if (PC->WasInputKeyJustPressed(EKeys::Right)) { StepOnce(); }

	if (PC->WasInputKeyJustPressed(EKeys::Equals)
		|| PC->WasInputKeyJustPressed(EKeys::Add))
	{
		TurnsPerSecond = FMath::Min(TurnsPerSecond * 2.0f, 64.0f);
	}
	if (PC->WasInputKeyJustPressed(EKeys::Hyphen)
		|| PC->WasInputKeyJustPressed(EKeys::Subtract))
	{
		TurnsPerSecond = FMath::Max(TurnsPerSecond * 0.5f, 0.25f);
	}

	if (Renderer)
	{
		if (PC->WasInputKeyJustPressed(EKeys::One))   { Renderer->ToggleLayer(0); }
		if (PC->WasInputKeyJustPressed(EKeys::Two))   { Renderer->ToggleLayer(1); }
		if (PC->WasInputKeyJustPressed(EKeys::Three)) { Renderer->ToggleLayer(2); }
		if (PC->WasInputKeyJustPressed(EKeys::Four))  { Renderer->ToggleLayer(3); }
	}
}

void AXWGameModeBase::DrawOverlay()
{
	if (!GEngine || !World.IsValid()) { return; }

	auto Line = [](int32 Key, const FColor& Colour, const FString& Text)
	{
		GEngine->AddOnScreenDebugMessage(Key, 0.0f, Colour, Text);
	};

	// --- ⭐ 顶上一行：这一局跑到哪了 ---
	Line(1, FColor::White, FString::Printf(
		TEXT("第 %d 回合 / %d    %s    %.1f 回合每秒"),
		World->GetCurrentTurn(), StopAtTurn,
		bPaused ? TEXT("⏸ 暂停") : TEXT("▶ 运行"), TurnsPerSecond));

	// --- ⭐ 世界现在什么样 ---
	{
		int32 Elders = 0;
		int32 Kings = 0;
		World->GetGods().ForEachGod(
			[&Elders](FGodHandle, const FGod& God)
			{
				Elders += (God.State == EGodState::Elder) ? 1 : 0;
			});
		World->GetEntities().ForEachPerson(
			[&Kings](FPersonHandle, const FPerson& Person)
			{
				Kings += (Person.Rank == ESequenceRank::AngelKing) ? 1 : 0;
			});

		TArray<FCityHandle> Cities;
		World->GetCities().GetAllCities(Cities);

		Line(2, FColor::Silver, FString::Printf(
			TEXT("文明 %d ｜ 城 %d ｜ 人 %d ｜ 古神 %d ｜ 天使之王 %d"),
			World->GetEntities().GetCivilizationCount(), Cities.Num(),
			World->GetEntities().GetPersonCount(), Elders, Kings));
	}

	// --- ⭐⭐⭐ 编年史最后几条 —— ⚠️ 这才是这一步的目的 ---
	//
	//   ⭐ 「产出一份可读的历史」在此之前只存在于测试日志里。
	{
		const TArray<FChronicleEntry>& All = World->GetChronicle().GetEntries();
		const int32 Show = 8;

		Line(3, FColor::Yellow, TEXT("── 编年史 ──"));

		for (int32 Index = 0; Index < Show; ++Index)
		{
			const int32 At = All.Num() - Show + Index;
			const FString Text = All.IsValidIndex(At)
				? FString::Printf(TEXT("第 %4d 回合  %s"),
					All[At].Turn, *XWChronicle::Describe(All[At]))
				: FString();

			// ⚠️ 每一行固定一个 Key —— ⭐ 否则屏幕上会越堆越多
			Line(10 + Index, FColor::Yellow, Text);
		}
	}

	Line(30, FColor::Silver,
		TEXT("空格 暂停 · → 单步 · +/- 调速 · 1234 切图层 · H 隐藏"));
}
