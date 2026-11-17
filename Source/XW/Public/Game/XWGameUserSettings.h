// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "XWGameUserSettings.generated.h"

/**
 * ============================================================================
 * 玩家设置（MF.3）
 * ============================================================================
 *
 * 引擎自带的那部分（分辨率 / 窗口模式 / 画质 / 垂直同步）照用 UGameUserSettings；
 * 这里只加本作自己的几项：
 *
 *   界面缩放        75% / 90% / 100% / 110% / 125% / 150%，默认 100%
 *   自动存档间隔    关闭 / 每 1 / 2 / 5 / 10 回合，⭐ 默认每 5 回合（玩家介入 E-8a 用户定；原默认 10，已存过的设置不动）
 *   大模型          开 / 关，默认关（E-8a）：进游戏关卡时照这个开关大模型；控制台 XW.LLM.On 照旧能临时切
 *   自动存档保留数  ⭐ 默认 5（用户定）；⏳ 界面上暂不开放，MF.8 真正存档时用
 *   语言            zh-Hans / ja，默认 zh-Hans（日语版 JP-1）
 *
 * 【注册】DefaultEngine.ini → [/Script/Engine.Engine] GameUserSettingsClassName。
 *    存到 Saved/Config/<平台>/GameUserSettings.ini，下次启动读回。
 *
 * 【⚠️ 界面缩放怎么生效】写 UUserInterfaceSettings::ApplicationScale ——
 *    游戏视口的 DPI 缩放 = 分辨率曲线 × ApplicationScale，所有 Slate 界面一起变。
 *    ⚠️ 它是 CDO 上的值，编辑器 PIE 里改了会留在编辑器进程里：
 *    所以编辑器内退出游戏时要调 RestoreEditorUIScale() 还原。
 *
 * 【⚠️ 语言怎么生效】界面文字切 XWText 的当前语言（文字表，日语版 T-3 起不用 locres）；
 *    打包版另外切 FInternationalization 的当前语言（数字、日期格式），编辑器内不切 —— 会把编辑器本身也切掉。
 *    XWText 的语言是进程里的全局状态，编辑器内退出游戏时要调 RestoreEditorLanguage() 切回原文语言。
 * ============================================================================
 */
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class XW_API UXWGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UXWGameUserSettings(const FObjectInitializer& ObjectInitializer);

	/** 引擎当前的设置对象；类没注册上时返回 nullptr */
	static UXWGameUserSettings* Get();

	static TConstArrayView<float> GetUIScaleSteps();
	static TConstArrayView<int32> GetAutosaveIntervalSteps();
	/** 可选语言（文化名），第一项是默认 */
	static TConstArrayView<const TCHAR*> GetLanguageOptions();

	float GetUIScale() const { return UIScale; }
	/** 吸附到最近的一档 */
	void SetUIScale(float Value);

	int32 GetAutosaveIntervalTurns() const { return AutosaveIntervalTurns; }
	/** 吸附到最近的一档；≤ 0 = 关闭 */
	void SetAutosaveIntervalTurns(int32 Value);

	int32 GetAutosaveKeepCount() const { return AutosaveKeepCount; }

	const FString& GetLanguage() const { return Language; }

	/** 大模型开没开（E-8a）：存进设置文件；生效靠 `XWLLM::SetEnabled`（进关卡时、设置面板「应用」时） */
	bool IsLLMEnabled() const { return bLLMEnabled; }
	void SetLLMEnabled(bool bOn) { bLLMEnabled = bOn; }
	/** 大模型的另几项（L8b-8）：用哪边、没有本地模型时个人的事走哪、地址；生效靠 `ApplyLLM` */
	struct FXWLLMUserOptions GetLLMOptions() const;
	void SetLLMOptions(const struct FXWLLMUserOptions& Options);
	/** 开关与另几项一起交给大模型调用骨架（进关卡、点「应用」时） */
	void ApplyLLM() const;
	/** 不在可选范围内的值落回默认 */
	void SetLanguage(const FString& Value);

	/**
	 * 设置新三项（第一版落地 L9a-15，批三样张、用户定 3b 乙）：
	 * 减少动态（网页界面不放动效）、心声气泡（0 = 按 V 时飘一阵；1 = 一直挂着，每回合换一次）、
	 * 大模型说话用哪种语言（空 = 跟界面；`zh-Hans` / `ja`）。前两项界面自己读；第三项要规则侧的提示词读（交给主线，见设置卡）
	 */
	bool IsReduceMotion() const { return bReduceMotion; }
	void SetReduceMotion(bool bOn) { bReduceMotion = bOn; }
	/** 快速动画（2026-11-02 用户定）：地图上的人不走路、不播出手与喜事，直接到位；只留倒下、死亡（地图纸娃娃层读） */
	bool IsQuickAnimations() const { return bQuickAnimations; }
	void SetQuickAnimations(bool bOn) { bQuickAnimations = bOn; }
	int32 GetVoiceBubbleMode() const { return VoiceBubbleMode; }
	void SetVoiceBubbleMode(int32 Mode) { VoiceBubbleMode = FMath::Clamp(Mode, 0, 1); }
	const FString& GetLLMAnswerLanguage() const { return LLMAnswerLanguage; }
	/** 新手指引（C3 第 23 步，23-10 甲）：本机一份，C3 教学读控制台变量 `xw.ui.guide`，设置「应用」时同步，新开的局跟着它 */
	bool IsTutorialOn() const { return bTutorialOn; }
	void SetTutorialOn(bool bOn) { bTutorialOn = bOn; }
	/** 不是空、也不在语言选项里的落回空（跟界面） */
	void SetLLMAnswerLanguage(const FString& Value);

	/** 把界面缩放写进 UUserInterfaceSettings（进入关卡时由 PlayerController 调） */
	void ApplyUIScale() const;

	/** 编辑器内退出游戏时把 ApplicationScale 还原成 1 */
	static void RestoreEditorUIScale();

	/** 把语言设置生效（进入关卡时由 GameMode / PlayerController 调，点「应用」时也会调） */
	void ApplyLanguage() const;

	/** 编辑器内退出游戏时把 XWText 切回原文语言 */
	static void RestoreEditorLanguage();

	// --- UGameUserSettings ---------------------------------------------------
	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
	virtual void ApplyNonResolutionSettings() override;

private:
	UPROPERTY(config)
	float UIScale = 1.0f;

	UPROPERTY(config)
	int32 AutosaveIntervalTurns = 10;

	UPROPERTY(config)
	int32 AutosaveKeepCount = 5;

	UPROPERTY(config)
	FString Language = TEXT("zh-Hans");

	UPROPERTY(config)
	bool bLLMEnabled = false;

	UPROPERTY(config)
	FString LLMOnlineEndpoint;

	UPROPERTY(config)
	bool bReduceMotion = false;

	UPROPERTY(config)
	bool bQuickAnimations = false;

	UPROPERTY(config)
	int32 VoiceBubbleMode = 0;

	UPROPERTY(config)
	FString LLMAnswerLanguage;

	UPROPERTY(config)
	bool bTutorialOn = true;

	void SetXWDefaults();
	void SanitizeXW();
};
