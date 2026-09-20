// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "CharacterMaker2D/XWCM2DTypes.h"
#include "UObject/GCObject.h"

class UXWCM2DCharacterComponent;
class UTexture2D;
class SEditableTextBox;
class STextBlock;
class SWrapBox;

/**
 * ============================================================================
 * 捏人面板（CM2D.S5b 首版）
 * ============================================================================
 *
 * 左栏八个分类 → 中栏该类的部件缩略图 → 点一下换装 → 起名保存。
 *
 * 【首版范围】用户 2026-09-18 定：预览 + 分类 + 部件列表 + 换装 + **保存**。
 *   ⚠️ 染色、预设翻页、动画切换**不在首版**，放第二批。
 *
 * 【美术全部来自原包】分类图标 `Icon_*`、槽位底 `parts_slot_bg_*`、
 *   选中框 `parts_slot_item_select_frame` —— S1 已经导进来了，不必重画。
 *   ⚠️ 原包的 UI **代码**用不了（Unity uGUI + C#），界面是照着它的设计用 Slate 重写的。
 *
 * 【⚠️ 缩略图按需加载】部件表里的缩略图是软引用。一个分类最多 76 张（Helmet），
 *   切分类时才加载那一批 —— 一次把 401 张全拉进来正是当初用软引用要避免的事。
 *   ⭐ 加载出来的 UTexture2D 必须**保住引用**，否则会被 GC 掉、笔刷变空白，
 *   所以 `LoadedThumbnails` 是 UPROPERTY。
 * ============================================================================
 */
class XW_API SXWCM2DMakerPanel : public SCompoundWidget, public FGCObject
{
public:
	DECLARE_DELEGATE_TwoParams(FOnSaveCharacter, const FString& /*Name*/, FString& /*OutError*/);

	SLATE_BEGIN_ARGS(SXWCM2DMakerPanel) {}
		/** 正在捏的角色组件。 */
		SLATE_ARGUMENT(UXWCM2DCharacterComponent*, Character)
		/** 点保存时回调，由 GameMode 负责落盘。 */
		SLATE_EVENT(FOnSaveCharacter, OnSave)
		/** 已存角色数，显示在保存栏旁边。 */
		SLATE_ATTRIBUTE(int32, SavedCount)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SXWCM2DMakerPanel"); }

private:
	/** 左栏：八个分类按钮。 */
	TSharedRef<SWidget> MakeCategoryBar();
	/** 中栏：当前分类的部件网格。 */
	void RefreshPartGrid();
	/** 底部：起名 + 保存。 */
	TSharedRef<SWidget> MakeSaveBar();

	FReply OnCategoryClicked(EXWCM2DUICategory Category);
	FReply OnPartClicked(EXWCM2DPartsType Type, int32 Index);
	FReply OnUnequipClicked();
	FReply OnSaveClicked();

	/** 分类 → 该类在部件表里的类型（HandRight 有八种武器）。 */
	TArray<EXWCM2DPartsType> TypesOf(EXWCM2DUICategory Category) const;

	/** 分类图标的笔刷，来自原包的 `Icon_*`。 */
	const FSlateBrush* CategoryIcon(EXWCM2DUICategory Category) const;

	UXWCM2DCharacterComponent* Character = nullptr;
	FOnSaveCharacter OnSave;
	TAttribute<int32> SavedCount;

	EXWCM2DUICategory Current = EXWCM2DUICategory::Hair;

	TSharedPtr<SWrapBox> PartGrid;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<STextBlock> StatusText;

	/**
	 * 本次显示用到的缩略图与它们的笔刷。
	 * ⚠️ 两者都要活着：纹理被 GC 掉笔刷就画空白，笔刷被销毁 Slate 会拿到野指针。
	 */
	TArray<TObjectPtr<UTexture2D>> LoadedThumbnails;
	TArray<TSharedPtr<FSlateBrush>> ThumbnailBrushes;
	TMap<EXWCM2DUICategory, TSharedPtr<FSlateBrush>> IconBrushes;
	TArray<TObjectPtr<UTexture2D>> IconTextures;
};
