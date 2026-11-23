// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "CharacterMaker2D/XWCM2DTypes.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/AuthoredCharacter.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "Entity/RollDistribution.h"
#include "UObject/GCObject.h"

class UXWCM2DCharacterComponent;
class UTexture2D;
class SBox;
class SHorizontalBox;
class SEditableTextBox;
class SWrapBox;
struct FPersonTemplate;

/**
 * ============================================================================
 * 捏人面板
 * ============================================================================
 *
 * 【两页，统一布局】
 *   ```
 *   一 数值   姓名 / 性别 / 年龄 / 身高 / 体重 / 理性容量 / 四维成长
 *   二 外观   分类 → 部件缩略图 → 换装
 *   ```
 *   两页**都是**「左侧一条（宽 520）+ 右边露 3D」——
 *      角色全程可见，且与开局向导美术页同一个布局，不另造第三种。
 *
 * 【两种模式】
 *   ```
 *   随机生成   走 XWPersonTemplates::Roll，**按分布来**（理性 2800 还是 1%）
 *              一次滚 10 个列出来，点一个进详情
 *   自由设定   **完全自由**，滑块想拉多高拉多高
 *   ```
 *   这个分法解掉的是「捏数值会把稀缺性当场作废」那个问题：
 *      **随机生成那条路的分布是权威的**，自由设定是作者特权。
 *
 * 【每个数值旁边显示百分位】
 *   一个自由拖的滑块上，2800 和 800 看起来只是"右一点"，
 *      而实际上前者百里挑一、后者遍地都是。
 *   「高于 99.2% 的人」这一行，是**让稀缺性看得见**的唯一办法。
 *
 * 【缩略图按需加载】一个分类最多 76 张（Helmet），切分类时才加载那一批。
 *   加载出来的 `UTexture2D` 必须**保住引用**，否则会被 GC 掉、笔刷变空白 ——
 *   所以本类继承 `FGCObject`。
 * ============================================================================
 */
class XW_API SXWCharacterMakerPanel : public SCompoundWidget, public FGCObject
{
public:
	DECLARE_DELEGATE_TwoParams(FOnSaveCharacter, const FString& /*Name*/, FString& /*OutError*/);

	/**
	 * 面板宽度（像素）—— **镜头也要读它**。
	 *
	 * ⚠️ 不提到头文件里的话，它就成了两份数：
	 *    一份在 Slate 里决定面板多宽，
	 *    一份在 `AXWCharacterOrbitPawn::UIPanelWidthPx` 里决定镜头偏多少。
	 *    改了一边忘了另一边，**不会报错**——
	 *       只会表现为“角色又偏了”，而那时谁也想不起来是因为改过面板宽。
	 */
	static constexpr float PanelWidthPx = 520.0f;

	SLATE_BEGIN_ARGS(SXWCharacterMakerPanel) {}
		/** 正在捏的角色组件 */
		SLATE_ARGUMENT(UXWCM2DCharacterComponent*, Character)
		/** 点保存时回调，由 GameMode 落盘 */
		SLATE_EVENT(FOnSaveCharacter, OnSave)
		/** 已存角色数 */
		SLATE_ATTRIBUTE(int32, SavedCount)
		/** 返回主菜单 */
		SLATE_EVENT(FSimpleDelegate, OnBack)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SXWCharacterMakerPanel"); }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	/** 当前捏出来的人 —— GameMode 保存时要读它 */
	const FPerson& GetWorkingPerson() const { return Working; }

private:
	enum class EPage : uint8 { Stats, Personality, Appearance, Saved };
	enum class EMode : uint8 { Batch, Freehand };

	// --- 外框 ---
	TSharedRef<SWidget> BuildTabs();
	void ShowPage(EPage NewPage);

	// --- 数值页 ---
	TSharedRef<SWidget> BuildStatsPage();
	TSharedRef<SWidget> BuildBatchList();
	TSharedRef<SWidget> BuildFields();
	TSharedRef<SWidget> BuildGenderRow();
	TSharedRef<SWidget> BuildModeBar();
	TSharedRef<SWidget> BuildNameRow();

	/** 一行「标签 + 数值框 + 百分位」*/
	TSharedRef<SWidget> MakeStatRow(const FText& Label,
		TFunction<float()> Get, TFunction<void(float)> Set,
		const FRollDistribution* Dist, int32 Decimals, float Step);
	TSharedRef<SWidget> MakeStatValueCell(TFunction<float()> Get, TFunction<void(float)> Set, int32 Decimals, bool bEditable);
	void AddStatStepButtons(const TSharedRef<SHorizontalBox>& Row, TFunction<float()> Get, TFunction<void(float)> Set, float Step);

	void RollBatch();
	void ApplyBatchPick(int32 Index);

	// --- 性格页 ---
	//   平时：当前类型、功能栈、主导功能的两句描述、八维条形图，下面是「随机」与三档题库。
	//   作答时整页换成一题一屏：五档选项，1~5 键作答（答完自动下一题），回车下一题，退格上一题，Esc 取消。
	TSharedRef<SWidget> BuildPersonalityPage();
	TSharedRef<SWidget> BuildQuizView();
	void StartQuiz(EPersonalityTier Tier);
	void AnswerQuiz(int32 Value);
	void StepQuiz(int32 Delta);
	void FinishQuiz();
	void CancelQuiz();
	bool IsQuizActive() const { return QuizQuestions.Num() > 0; }
	/** 重建性格页并把键盘焦点拿回面板（作答靠按键） */
	void RefreshPersonalityPage();

	// --- 外观页 ---
	TSharedRef<SWidget> BuildAppearancePage();
	TSharedRef<SWidget> BuildCategoryBar();
	void RefreshPartGrid();
	TArray<EXWCM2DPartsType> TypesOf(EXWCM2DUICategory Category) const;

	FReply OnPartClicked(EXWCM2DPartsType Type, int32 Index);
	FReply OnUnequipClicked();

	// -----------------------------------------------------------------
	// 基础款 / 配色 两层
	// -----------------------------------------------------------------
	//
	//   原包的命名本身就是两层的：
	//      ```
	//      FA_Chest_002_Dark / _Gray / _Green / _Purple   ← 同一件的四个配色
	//      ```
	//   摊平成一格一件的话，衣服 57 格、头盔 76 格、副手 52 格 ——
	//      在 520 宽的面板里要滚很久，而且**同一件的四个配色是散落的**。
	//
	//   分层之后：头盔 76 → 40，衣服 57 → 29，副手 52 → 17。
	//
	//   切分做在**界面这一侧** —— `XWCore` 的目录是给模拟层读的，
	//      不该背 UI 的分层；而且切分规则（"最后一段不是数字就是配色名"）
	//      是对**这一套美术的命名**的归纳，不是通用真理。

	/** 一个基础款，以及它的几个配色 */
	struct FPartBase
	{
		/** `FA_Chest_002` */
		FName Base;

		/** 部件下标，与 `VariantNames` 等长 */
		TArray<int32> Variants;

		/** `Dark` / `Gray` / ...；没有配色时是空串 */
		TArray<FString> VariantNames;
	};

	/** 把一个槽的部件按基础款归并。顺序保持目录顺序 */
	TArray<FPartBase> BasesOf(EXWCM2DPartsType Type) const;

	/** 网格里的一格（`RefreshPartGrid` 的一步） */
	void AddBaseCell(const FXWCM2DPartCategoryRow* Row, EXWCM2DPartsType Type, const FPartBase& Base, int32& Added);

	/**
	 * 把 `FA_Chest_002_Dark` 切成 `FA_Chest_002` + `Dark`。
	 *
	 * 规则：至少三段、且**最后一段不是纯数字**时，最后一段算配色名。
	 *    已核对全部 426 件 —— 100 种尾段词**全是颜色 / 材质词**
	 *    （Gray / Wood / Gold / … / Rainbow），零误判。
	 *
	 * @return 有没有配色后缀
	 */
	static bool SplitPartName(FName Full, FName& OutBase, FString& OutVariant);

	/** 点基础款：换上它的第一个配色，并在下面展开配色条 */
	FReply OnBaseClicked(EXWCM2DPartsType Type, FName Base);

	/** 重建配色条。没展开任何款时它是折叠的 */
	void RefreshVariantStrip();

	// -----------------------------------------------------------------
	// 染色（肤 / 发 / 瞳 / 须四个目标）
	// -----------------------------------------------------------------
	//
	//   这与上面的"配色"**是两套机制**，别混在一个控件里：
	//      染色是**给精灵上色**（四个目标，色板在 `XWCore`）；
	//      配色是**换一张图**（装备，每件 2~4 张预制）。
	//      头发 / 胡子 / 盔下发**一个配色变体都没有** —— 它们只走染色。

	/** 这个分类对应哪个染色目标。不对应时返回 false */
	static bool TintTargetOf(EXWCM2DUICategory Category, EAppearanceColor& Out);

	/** 染色条。分类没有染色目标时折叠 */
	TSharedRef<SWidget> BuildTintStrip();
	void RefreshTintStrip();
	FReply OnTintClicked(EAppearanceColor Target, FColor Color);

	/**
	 * 打开完整色轮（只给头发）。
	 *
	 * 只给**发色** —— 肤色只给几个基础色，
	 *    因为"皮肤颜色有限"，给色轮会放出荧光绿皮肤。
	 */
	FReply OnOpenColorWheel(EAppearanceColor Target);

	/** 色轮里拖动时实时回调 */
	void OnWheelColorChanged(FLinearColor NewColor, EAppearanceColor Target);

	// --- 保存与读取 ---
	TSharedRef<SWidget> BuildSaveBar();
	FReply OnSaveClicked();

	/** 第三页：存过的角色列表，点一个读回来 */
	TSharedRef<SWidget> BuildSavedPage();
	void RefreshSavedList();
	void LoadSaved(int32 Index);
	void DeleteSaved(int32 Index);

	/** 把 `Working` 的外观推到 3D 角色上 —— 改了外观就要调 */
	void PushAppearanceToCharacter();

	// --- 状态 ---
	UXWCM2DCharacterComponent* Character = nullptr;

	EPage Page = EPage::Stats;
	EMode Mode = EMode::Batch;

	/** 正在捏的这个人 */
	FPerson Working;

	/** 正在捏的外观（与 `Working` 分开存，因为 `FPerson` 上没有外观字段）*/
	FAppearance WorkingAppearance;

	/** 随机生成的一批（人 + 外观，两者要配对，不能只存人）*/
	TArray<FPerson> Batch;
	TArray<FAppearance> BatchAppearances;
	int32 BatchPicked = INDEX_NONE;

	/** 捏人界面自己的随机流 —— ⚠️ 不碰世界的模拟流 */
	FRandomStream Stream;

	EXWCM2DUICategory CurrentCategory = EXWCM2DUICategory::Hair;

	TSharedPtr<SBox> PageHost;
	TSharedPtr<SBox> FieldHost;
	TSharedPtr<SBox> BatchHost;
	TSharedPtr<SWrapBox> PartGrid;

	/** 正在展开配色的那一款；`ExpandedBase` 为 None 表示没展开 */
	EXWCM2DPartsType ExpandedType = EXWCM2DPartsType::Eye;
	FName ExpandedBase;
	TSharedPtr<SBox> VariantHost;
	TSharedPtr<SBox> TintHost;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SEditableTextBox> SaveNameBox;

	FText SaveMessage;

	/** 存过的角色（进第三页时读一次，不缓存到别处）*/
	TArray<FAuthoredCharacter> Saved;

	/** 作答中的题（空 = 没在作答）、各题的答案（0~4，-1 没答）、正在第几题、哪一档 */
	TArray<const FPersonalityQuestion*> QuizQuestions;
	TArray<int32> QuizAnswers;
	int32 QuizIndex = 0;
	EPersonalityTier QuizTier = EPersonalityTier::Quick;

	/** 性格页底下的一句提示（作答结果、随机结果） */
	FText PersonalityMessage;

	/** 最近读回来的那条存档里存的名字（捏人那一刻的语言）：显示换成当前语言，存回去时认回这条 */
	FString LoadedName;
	TSharedPtr<SBox> SavedHost;

	// ⚠️ 缩略图与图标要保住引用，否则会被 GC 掉、笔刷变空白
	TArray<TObjectPtr<UTexture2D>> LoadedThumbnails;
	TArray<TSharedPtr<FSlateBrush>> ThumbnailBrushes;

	// ⚠️ 配色条**另开一组** —— 与网格共用的话，
	//    重建网格时 `Reset()` 会把配色条正在用的笔刷一起清掉，
	//    表现是"展开的那一排图突然变空白"。
	TArray<TObjectPtr<UTexture2D>> VariantThumbnails;
	TArray<TSharedPtr<FSlateBrush>> VariantBrushes;

	FOnSaveCharacter OnSave;
	TAttribute<int32> SavedCount;
	FSimpleDelegate OnBack;
};
