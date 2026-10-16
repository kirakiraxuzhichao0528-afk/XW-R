// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "XWCM2DMakerGameMode.generated.h"

class AXWCM2DCharacterActor;
class ACameraActor;
class SWidget;

/**
 * ============================================================================
 * 捏人关卡 L_XWMaker（CM2D.S5b）
 * ============================================================================
 *
 * 【用途】⭐ 这不是给玩家的捏人器，是**给自己预制角色的工具** ——
 *   用户 2026-09-18 定：「用来建立一些默认存在的角色」。
 *   捏好之后按保存，写进 `RawAssets/.../_parsed/authored_characters.json`，
 *   再由 `Scripts/import_2d_cm_authored.py` 灌进 `DT_CM2D_Authored`。
 *   ⚠️ 走 JSON 而不是直接改资产，是为了跟工程既有的
 *   「解析 → JSON → 导入资产」管线一致，也因为运行时改资产本来就不该做。
 *
 * 【场景】七格六边形平台（中心 + 六个邻居），角色站中心。
 *   ⚠️ 六边形的「九宫格」有两种理解，用户选的是这种花朵排列。
 *   格距沿用地图渲染器的算法：列距 √3·R = 200，行距 1.5·R = 173.2（R = 115.4701）。
 *
 * 【界面】Slate 面板浮在视口上，做法照搬开局向导
 *   （PlayerController 的 AddViewportWidgetContent + ZOrder）。
 *
 * 【⚠️ 与游戏关卡无关】这里不生成世界、不跑回合，只有一个角色和一块地。
 * ============================================================================
 */
UCLASS()
class XW_API AXWCM2DMakerGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AXWCM2DMakerGameMode();

	virtual void BeginPlay() override;

	/** 离开关卡：面板挂在全局视口上，不拿下来就会盖到下一个关卡（主菜单）上 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 平台用的六边形瓦片。默认是 KayKit 的草地块。 */
	UPROPERTY(EditAnywhere, Category = "CM2D|Maker")
	TSoftObjectPtr<UStaticMesh> PlatformTile;

	/** 六边形外接圆半径，与 `AXWMapRenderer::HexRadius` 保持一致。 */
	UPROPERTY(EditAnywhere, Category = "CM2D|Maker")
	float HexRadius = 115.4701f;

	/**
	 * 角色占画面高度的比例，相机距离由它反推。
	 * ⭐ 比直接给距离好：角色戴不戴头盔高度就差三成，写死距离必然时大时小。
	 * 想让角色显得更大就调大这个数。
	 */
	UPROPERTY(EditAnywhere, Category = "CM2D|Maker",
		meta = (ClampMin = "0.1", ClampMax = "0.9"))
	float CharacterScreenFraction = 0.25f;

	/** 相机视野角。 */
	UPROPERTY(EditAnywhere, Category = "CM2D|Maker")
	float CameraFOV = 35.0f;

	/** 相机俯角（负值向下看）。 */
	UPROPERTY(EditAnywhere, Category = "CM2D|Maker")
	float CameraPitch = -12.0f;

	/** 正在捏的角色。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "CM2D|Maker")
	TObjectPtr<AXWCM2DCharacterActor> Character;

	/**
	 * 把当前角色追加进 authored_characters.json。
	 * @param CharacterName 角色名，也是将来 DataTable 的行名。
	 * @return 成功与否；失败原因写进 OutError。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D|Maker")
	bool SaveAuthoredCharacter(const FString& CharacterName, FString& OutError);

	/** 已经存了多少个角色（读文件，不缓存）。 */
	UFUNCTION(BlueprintPure, Category = "CM2D|Maker")
	int32 GetAuthoredCount() const;

	/** authored_characters.json 的绝对路径。 */
	static FString GetAuthoredJsonPath();

protected:
	// ⭐ 四步都开成虚函数（2026-09-19）—— ⚠️ `AXWMakerStageGameMode` 要换掉其中两步
	//    （相机换成环绕相机、平台之外还要加天空与水），
	//    ⭐ 而建平台与生成角色这两步**原样复用** —— 别再抄一份。
	virtual void BuildPlatform();
	virtual void SpawnCharacter();
	virtual void SetupCamera();
	virtual void AttachUI();

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	/** 平台顶面的世界高度，BuildPlatform 算出来给 SpawnCharacter 用。 */
	float PlatformTopZ = 0.0f;

	TSharedPtr<SWidget> MakerPanel;
};
