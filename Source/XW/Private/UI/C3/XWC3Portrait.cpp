// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWC3Portrait.h"

#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "UI/XWPortraitStudio.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3PortraitImpl
{
	TWeakObjectPtr<AXWPortraitStudio>& StudioRef() { static TWeakObjectPtr<AXWPortraitStudio> V; return V; }

	/** 当前游戏世界里的拍照间；没有就生成一个（换了世界、旧的被回收都重新生成） */
	AXWPortraitStudio* Studio()
	{
		UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		if (!World) { return nullptr; }
		AXWPortraitStudio* S = StudioRef().Get();
		if (S && S->GetWorld() == World) { return S; }
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		S = World->SpawnActor<AXWPortraitStudio>(AXWPortraitStudio::StaticClass(), FTransform::Identity, Params);
		StudioRef() = S;
		return S;
	}
}

namespace XWC3Portrait
{
	const FSlateBrush* Brush(FPersonHandle Person)
	{
		FXWWorld* W = XWC3Court::WorldMutable();
		if (!W || !Person.IsSet()) { return nullptr; }
		const FPerson* P = W->GetEntities().FindPerson(Person);
		if (!P || P->Age < XWLifeStage::GetAdultAge()) { return nullptr; }   // 外观是成人身形：孩子仍画剪影，成年后自然换上
		AXWPortraitStudio* S = XWC3PortraitImpl::Studio();
		return S ? S->GetPortrait(*W, Person) : nullptr;
	}

	TSharedRef<SWidget> Make(FPersonHandle Person, const FString& Frame, const FLinearColor& Face, float Size, bool bDim)
	{
		const FLinearColor Tint = bDim ? FLinearColor(0.45f, 0.45f, 0.45f, 1.f) : FLinearColor::White;
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(XWTheme::Image(TEXT("frame/") + Frame))]
			+ SOverlay::Slot().Padding(Size * 0.16f)
			[
				SNew(SImage).Image(XWTheme::Image(TEXT("frame/bust"))).ColorAndOpacity(FSlateColor(Face))
				.Visibility_Lambda([Person]() { return Brush(Person) ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			]
			+ SOverlay::Slot().Padding(Size * 0.12f)
			[
				SNew(SImage).Image_Lambda([Person]() { return Brush(Person); }).ColorAndOpacity(FSlateColor(Tint))
				.Visibility_Lambda([Person]() { return Brush(Person) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			]
		];
	}

	TSharedRef<SWidget> InRing(FPersonHandle Person, float Size, float IconPad)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot().Padding(IconPad)
			[
				SNew(SImage).Image(XWTheme::Image(TEXT("icon/ic-person"))).ColorAndOpacity(FSlateColor(XWTheme::Cream))
				.Visibility_Lambda([Person]() { return Brush(Person) ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			]
			+ SOverlay::Slot().Padding(Size * 0.12f)   // 头像画成圆，填满圆章内圈
			[
				SNew(SImage).Image_Lambda([Person]() { return Brush(Person); })
				.Visibility_Lambda([Person]() { return Brush(Person) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			];
	}

	FString Describe()
	{
		const AXWPortraitStudio* S = XWC3PortraitImpl::StudioRef().Get();
		return S ? S->Describe() : FString(TEXT("Portraits: no studio yet"));
	}

	FAutoConsoleCommand GXWPortrait(TEXT("XW.Portrait"), TEXT("C3 portraits: how many paper-doll portraits are captured, cached and failed. Usage: XW.Portrait [clear] (clear = drop captured portraits so they are taken again with the current Portrait.csv)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (Args.Num() > 0 && Args[0] == TEXT("clear")) { if (AXWPortraitStudio* S = XWC3PortraitImpl::StudioRef().Get()) { S->ClearCache(); } }
			UE_LOG(LogXW, Display, TEXT("[XW.Portrait] %s"), *Describe());
		}));
}
