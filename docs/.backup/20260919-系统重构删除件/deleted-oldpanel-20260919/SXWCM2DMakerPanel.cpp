// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/SXWCM2DMakerPanel.h"

#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "UI/XWStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWCM2DMaker"

namespace
{
	const TCHAR* UIRoot = TEXT("/Game/XW/CharacterMaker2D/Textures/Common/UI/");

	/** 八个分类，左栏按这个顺序排。 */
	const TArray<EXWCM2DUICategory>& AllCategories()
	{
		static const TArray<EXWCM2DUICategory> Categories = {
			EXWCM2DUICategory::Hair,   EXWCM2DUICategory::Eye,
			EXWCM2DUICategory::Beard,  EXWCM2DUICategory::Skin,
			EXWCM2DUICategory::Helmet, EXWCM2DUICategory::Chest,
			EXWCM2DUICategory::HandRight, EXWCM2DUICategory::HandLeft,
		};
		return Categories;
	}

	FText CategoryLabel(EXWCM2DUICategory Category)
	{
		switch (Category)
		{
		case EXWCM2DUICategory::Hair:      return LOCTEXT("CatHair", "头发");
		case EXWCM2DUICategory::Eye:       return LOCTEXT("CatEye", "眼睛");
		case EXWCM2DUICategory::Beard:     return LOCTEXT("CatBeard", "胡子");
		case EXWCM2DUICategory::Skin:      return LOCTEXT("CatSkin", "肤色");
		case EXWCM2DUICategory::Helmet:    return LOCTEXT("CatHelmet", "头盔");
		case EXWCM2DUICategory::Chest:     return LOCTEXT("CatChest", "衣甲");
		case EXWCM2DUICategory::HandRight: return LOCTEXT("CatHandR", "右手");
		case EXWCM2DUICategory::HandLeft:  return LOCTEXT("CatHandL", "左手");
		default:                           return LOCTEXT("CatNone", "—");
		}
	}

	/** 原包的分类图标文件名。 */
	const TCHAR* CategoryIconName(EXWCM2DUICategory Category)
	{
		switch (Category)
		{
		case EXWCM2DUICategory::Hair:      return TEXT("T_CM2D_Icon_Hair");
		case EXWCM2DUICategory::Eye:       return TEXT("T_CM2D_Icon_Eye");
		case EXWCM2DUICategory::Beard:     return TEXT("T_CM2D_Icon_Beard");
		case EXWCM2DUICategory::Skin:      return TEXT("T_CM2D_Icon_Skin");
		case EXWCM2DUICategory::Helmet:    return TEXT("T_CM2D_Icon_Helmet");
		case EXWCM2DUICategory::Chest:     return TEXT("T_CM2D_Icon_Chest");
		case EXWCM2DUICategory::HandRight: return TEXT("T_CM2D_Icon_HandRight");
		case EXWCM2DUICategory::HandLeft:  return TEXT("T_CM2D_Icon_HandLeft");
		default:                           return nullptr;
		}
	}

	constexpr float ThumbSize = 64.0f;
	constexpr float IconSize = 48.0f;
}

void SXWCM2DMakerPanel::Construct(const FArguments& InArgs)
{
	Character = InArgs._Character;
	OnSave = InArgs._OnSave;
	SavedCount = InArgs._SavedCount;

	// ⚠️ 布局必须给角色留出中间那块空地：面板铺在 3D 画面之上，
	// 哪一格用了 FillHeight，哪一格就会把角色盖掉。
	// 部件网格压在顶部并限高，保存栏贴底，中间整片留空。
	ChildSlot
	[
		SNew(SHorizontalBox)

		// 左栏：分类，只占自己那点宽度
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(8.0f)
		[
			MakeCategoryBar()
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(8.0f)
		[
			SNew(SVerticalBox)

			// 顶部：部件网格。限高 + 滚动 —— Helmet 有 76 件，不限的话能铺满整屏。
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.MaxDesiredHeight(260.0f)
				[
					SNew(SBorder)
					.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
					.Padding(8.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(PartGrid, SWrapBox)
							.UseAllottedSize(true)
						]
					]
				]
			]

			// 中间：留白，角色从这里露出来。不要放任何有背景的东西。
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SNullWidget::NullWidget
			]

			// 底部：起名 + 保存
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.Padding(8.0f)
				[
					MakeSaveBar()
				]
			]
		]
	];

	RefreshPartGrid();
}

TSharedRef<SWidget> SXWCM2DMakerPanel::MakeCategoryBar()
{
	TSharedRef<SVerticalBox> Bar = SNew(SVerticalBox);

	for (EXWCM2DUICategory Category : AllCategories())
	{
		Bar->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SButton)
			.ButtonStyle(&FXWStyle::Get().GetWidgetStyle<FButtonStyle>(FXWStyle::ButtonListItem))
			.OnClicked(this, &SXWCM2DMakerPanel::OnCategoryClicked, Category)
			.ToolTipText(CategoryLabel(Category))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SImage)
					.Image(CategoryIcon(Category))
					.DesiredSizeOverride(FVector2D(IconSize, IconSize))
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				.Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Font(FXWStyle::Font(EXWFontSize::Body))
					.Text(CategoryLabel(Category))
				]
			]
		];
	}
	return Bar;
}

const FSlateBrush* SXWCM2DMakerPanel::CategoryIcon(EXWCM2DUICategory Category) const
{
	if (const TSharedPtr<FSlateBrush>* Found = IconBrushes.Find(Category))
	{
		return Found->Get();
	}

	const TCHAR* Name = CategoryIconName(Category);
	if (!Name)
	{
		return nullptr;
	}
	UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *(FString(UIRoot) + Name));
	if (!Tex)
	{
		return nullptr;
	}

	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Tex);
	Brush->ImageSize = FVector2D(IconSize, IconSize);

	SXWCM2DMakerPanel* Mutable = const_cast<SXWCM2DMakerPanel*>(this);
	Mutable->IconTextures.Add(Tex);
	Mutable->IconBrushes.Add(Category, Brush);
	return Brush.Get();
}

TArray<EXWCM2DPartsType> SXWCM2DMakerPanel::TypesOf(EXWCM2DUICategory Category) const
{
	TArray<EXWCM2DPartsType> Out;
	if (!Character || !Character->PartsTable)
	{
		return Out;
	}
	Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D TypesOf"),
		[Category, &Out](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			if (Row.UICategory == Category)
			{
				Out.Add(Row.Type);
			}
		});
	Out.Sort([](EXWCM2DPartsType A, EXWCM2DPartsType B)
	{
		return static_cast<uint8>(A) < static_cast<uint8>(B);
	});
	return Out;
}

void SXWCM2DMakerPanel::RefreshPartGrid()
{
	if (!PartGrid.IsValid())
	{
		return;
	}
	PartGrid->ClearChildren();

	// 换一批缩略图：旧的放掉，让 GC 回收 —— 401 张全留着正是软引用要避免的。
	LoadedThumbnails.Reset();
	ThumbnailBrushes.Reset();

	if (!Character || !Character->PartsTable)
	{
		return;
	}

	// 「脱下」按钮，只对能卸的类别给（Skin 和 Eye 摘不掉）。
	bool bAnyToggleable = false;
	for (EXWCM2DPartsType Type : TypesOf(Current))
	{
		const FXWCM2DPartCategoryRow* Row = nullptr;
		Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D Grid"),
			[Type, &Row](const FName&, const FXWCM2DPartCategoryRow& R)
			{
				if (R.Type == Type) { Row = &R; }
			});
		if (!Row)
		{
			continue;
		}
		bAnyToggleable |= Row->bCanToggle;

		for (int32 Index = 0; Index < Row->PartCount; ++Index)
		{
			// 缩略图与部件同下标；Arrow 那一类在源包里缩略图是坏的，已经在 S2 丢掉了，
			// 所以这里可能没有图 —— 没有就只显示序号。
			UTexture2D* Thumb = Row->Thumbnails.IsValidIndex(Index)
				? Row->Thumbnails[Index].LoadSynchronous() : nullptr;

			TSharedPtr<FSlateBrush> Brush;
			if (Thumb)
			{
				Brush = MakeShared<FSlateBrush>();
				Brush->SetResourceObject(Thumb);
				Brush->ImageSize = FVector2D(ThumbSize, ThumbSize);
				LoadedThumbnails.Add(Thumb);
				ThumbnailBrushes.Add(Brush);
			}

			PartGrid->AddSlot().Padding(3.0f)
			[
				SNew(SButton)
				.OnClicked(this, &SXWCM2DMakerPanel::OnPartClicked, Type, Index)
				.ContentPadding(2.0f)
				[
					Brush.IsValid()
					? StaticCastSharedRef<SWidget>(
						SNew(SImage).Image(Brush.Get())
						.DesiredSizeOverride(FVector2D(ThumbSize, ThumbSize)))
					: StaticCastSharedRef<SWidget>(
						SNew(STextBlock).Text(FText::AsNumber(Index)))
				]
			];
		}
	}

	if (bAnyToggleable)
	{
		PartGrid->AddSlot().Padding(3.0f)
		[
			SNew(SButton)
			.ButtonStyle(&FXWStyle::Get().GetWidgetStyle<FButtonStyle>(FXWStyle::ButtonSecondary))
			.TextStyle(&FXWStyle::Get().GetWidgetStyle<FTextBlockStyle>("XW.Text.Body"))
			.Text(LOCTEXT("Unequip", "脱下"))
			.OnClicked(this, &SXWCM2DMakerPanel::OnUnequipClicked)
		];
	}
}

TSharedRef<SWidget> SXWCM2DMakerPanel::MakeSaveBar()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.Text(LOCTEXT("NameLabel", "角色名"))
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		.Padding(6.0f, 0.0f)
		[
			SAssignNew(NameBox, SEditableTextBox)
			.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(FXWStyle::EditableTextBox))
			.HintText(LOCTEXT("NameHint", "例如 Villager_01"))
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(&FXWStyle::Get().GetWidgetStyle<FButtonStyle>(FXWStyle::ButtonPrimary))
			.Text(LOCTEXT("Save", "保存角色"))
			.OnClicked(this, &SXWCM2DMakerPanel::OnSaveClicked)
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		.Padding(10.0f, 0.0f, 0.0f, 0.0f)
		[
			SAssignNew(StatusText, STextBlock)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.Text(LOCTEXT("SaveIdle", ""))
		];
}

FReply SXWCM2DMakerPanel::OnCategoryClicked(EXWCM2DUICategory Category)
{
	Current = Category;
	RefreshPartGrid();
	return FReply::Handled();
}

FReply SXWCM2DMakerPanel::OnPartClicked(EXWCM2DPartsType Type, int32 Index)
{
	if (Character)
	{
		// 走 EquipFromGroup 而不是 EquipPart：右手八种武器互斥，
		// 点了剑就该把斧头收起来（S3 把这条做进了组件）。
		Character->EquipFromGroup(Current, Type, Index);
	}
	return FReply::Handled();
}

FReply SXWCM2DMakerPanel::OnUnequipClicked()
{
	if (Character)
	{
		for (EXWCM2DPartsType Type : TypesOf(Current))
		{
			Character->UnequipPart(Type);
		}
	}
	return FReply::Handled();
}

FReply SXWCM2DMakerPanel::OnSaveClicked()
{
	if (!OnSave.IsBound())
	{
		return FReply::Handled();
	}
	const FString Name = NameBox.IsValid() ? NameBox->GetText().ToString().TrimStartAndEnd()
		: FString();
	FString Error;
	if (Name.IsEmpty())
	{
		Error = TEXT("请先起个名字");
	}
	else
	{
		OnSave.Execute(Name, Error);
	}

	if (StatusText.IsValid())
	{
		StatusText->SetText(Error.IsEmpty()
			? FText::Format(LOCTEXT("SaveOk", "已保存「{0}」，共 {1} 个"),
				FText::FromString(Name), FText::AsNumber(SavedCount.Get(0)))
			: FText::FromString(Error));
	}
	return FReply::Handled();
}

void SXWCM2DMakerPanel::AddReferencedObjects(FReferenceCollector& Collector)
{
	// 笔刷只持有裸指针，纹理被 GC 掉的话画出来就是空白。
	for (TObjectPtr<UTexture2D>& Tex : LoadedThumbnails)
	{
		Collector.AddReferencedObject(Tex);
	}
	for (TObjectPtr<UTexture2D>& Tex : IconTextures)
	{
		Collector.AddReferencedObject(Tex);
	}
}

#undef LOCTEXT_NAMESPACE
