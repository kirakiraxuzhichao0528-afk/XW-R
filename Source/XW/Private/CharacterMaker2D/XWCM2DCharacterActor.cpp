// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWCM2DCharacterActor.h"

#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "CharacterMaker2D/XWCM2DAnimAsset.h"
#include "CharacterMaker2D/XWCM2DRigAsset.h"
#include "Engine/DataTable.h"
#include "UObject/ConstructorHelpers.h"

AXWCM2DCharacterActor::AXWCM2DCharacterActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Character = CreateDefaultSubobject<UXWCM2DCharacterComponent>(TEXT("Character"));
	RootComponent = Character;

	// 三个数据资产在这里就指好，拖进关卡即可直接点「Build Rig」。
	// ⚠️ 路径写死在代码里：CM2D 的数据全工程只有这一份，不会有第二套；
	// 资产要是搬家了，这里跟着改（找不到时构造期会打警告，不会崩）。
	static ConstructorHelpers::FObjectFinder<UXWCM2DRigAsset> RigAsset(
		TEXT("/Game/XW/CharacterMaker2D/Data/DA_CM2D_Rig.DA_CM2D_Rig"));
	static ConstructorHelpers::FObjectFinder<UDataTable> PartsAsset(
		TEXT("/Game/XW/CharacterMaker2D/Data/DT_CM2D_Parts.DT_CM2D_Parts"));
	static ConstructorHelpers::FObjectFinder<UDataTable> PresetsAsset(
		TEXT("/Game/XW/CharacterMaker2D/Data/DT_CM2D_Presets.DT_CM2D_Presets"));
	static ConstructorHelpers::FObjectFinder<UXWCM2DAnimSetAsset> AnimsAsset(
		TEXT("/Game/XW/CharacterMaker2D/Data/DA_CM2D_Anims.DA_CM2D_Anims"));

	if (RigAsset.Succeeded())
	{
		Character->Rig = RigAsset.Object;
	}
	if (PartsAsset.Succeeded())
	{
		Character->PartsTable = PartsAsset.Object;
	}
	if (PresetsAsset.Succeeded())
	{
		Character->PresetsTable = PresetsAsset.Object;
	}
	if (AnimsAsset.Succeeded())
	{
		Character->AnimSet = AnimsAsset.Object;
	}
}

void AXWCM2DCharacterActor::BeginPlay()
{
	Super::BeginPlay();

	if (!Character)
	{
		return;
	}
	if (bBuildOnBeginPlay && !Character->IsBuilt())
	{
		Character->BuildRig();
	}
	if (!AutoPlayClip.IsNone())
	{
		Character->PlayAnimation(AutoPlayClip);
	}
}
