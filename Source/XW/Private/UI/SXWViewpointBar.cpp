// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWViewpointBar.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "World/XWWorld.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/**
	 * 一个文明在列表上显示成什么。
	 *
	 * ⭐ 带上它信奉的神 —— 文明名和神名是两回事，而用户找的是「犹格那个文明」。
	 * ⚠️ 神可能还没绑（`FCivilization::God` 未设），那就只显示文明名。
	 */
	FText MakeCivLabel(const FXWWorld& World, FCivilizationHandle Handle)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(Handle);
		if (!Civ)
		{
			return XWText::Get(TEXT("Viewpoint.UnknownCiv"));
		}

		const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
		if (!God)
		{
			return FText::FromString(Civ->Name);
		}

		// ⭐ 玩家的神（犹格）单独标一下：用户要找的就是这一行
		return God->bIsPlayerGod
			? FText::FormatNamed(XWText::Get(TEXT("Viewpoint.CivWithPlayerGod")),
				TEXT("Civ"), FText::FromString(Civ->Name),
				TEXT("God"), FText::FromString(God->Name))
			: FText::FormatNamed(XWText::Get(TEXT("Viewpoint.CivWithGod")),
				TEXT("Civ"), FText::FromString(Civ->Name),
				TEXT("God"), FText::FromString(God->Name));
	}
}

void SXWViewpointBar::Construct(const FArguments& InArgs)
{
	WorldGetter = InArgs._WorldGetter;
	TurnGetter  = InArgs._TurnGetter;
	Current     = InArgs._Current;
	OnSelect    = InArgs._OnSelect;

	ChildSlot
	[
		SNew(SXWPanel)
		.Padding(FMargin(14.0f, 12.0f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("Viewpoint.Title")))
					.Font(FXWStyle::Font(EXWFontSize::Subtitle, /*bBold*/ true))
					.ColorAndOpacity(XWColors::Gold)
				]

				// ⭐ 折起来时标题栏顺带显示当前选的是谁——不然收起来就看不出选了谁。
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(8.0f, 0.0f, 8.0f, 0.0f))
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetCurrentLabel(); })
					.Font(FXWStyle::Font(EXWFontSize::Body, /*bBold*/ false))
					.Visibility_Lambda([this]()
					{
						return bCollapsed ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SXWButton)
					.Text_Lambda([this]()
					{
						return bCollapsed ? XWText::Get(TEXT("Viewpoint.Expand")) : XWText::Get(TEXT("Viewpoint.Collapse"));
					})
					.Kind(EXWButtonKind::Secondary)
					.OnClicked_Lambda([this]()
					{
						bCollapsed = !bCollapsed;
					})
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(List, SVerticalBox)
				.Visibility_Lambda([this]()
				{
					return bCollapsed ? EVisibility::Collapsed : EVisibility::Visible;
				})
			]
		]
	];

	Rebuild();
}

void SXWViewpointBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime,
	const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	const FXWWorld* World = WorldGetter ? WorldGetter() : nullptr;
	const int32 Turn = TurnGetter ? TurnGetter() : 0;

	// ⭐ 只在回合推进或换了世界（读档）时才去收名单 —— 每帧收没有意义
	if (World == CachedWorld && Turn == CachedTurn)
	{
		return;
	}
	CachedWorld = World;
	CachedTurn = Turn;

	TArray<FCivilizationHandle> Civs;
	TArray<FText> Labels;
	if (World && World->IsValid())
	{
		World->GetEntities().GetAllCivilizations(Civs);
		Labels.Reserve(Civs.Num());
		for (FCivilizationHandle Handle : Civs)
		{
			Labels.Add(MakeCivLabel(*World, Handle));
		}
	}

	// ⚠️ 句柄相同还不够：文明可以改名，而句柄不变
	bool bSame = (Civs == CachedCivs) && (Labels.Num() == CachedLabels.Num());
	if (bSame)
	{
		for (int32 Index = 0; Index < Labels.Num(); ++Index)
		{
			if (!Labels[Index].EqualTo(CachedLabels[Index]))
			{
				bSame = false;
				break;
			}
		}
	}

	if (!bSame)
	{
		CachedCivs = MoveTemp(Civs);
		CachedLabels = MoveTemp(Labels);
		Rebuild();
	}

	// ⚠️ 当前视角的文明已经不在名单里（灭亡 / 读了别的档）→ 回退自由视角
	const FCivilizationHandle Now = Current.Get(FCivilizationHandle());
	if (Now.IsSet() && !CachedCivs.Contains(Now))
	{
		OnSelect.ExecuteIfBound(FCivilizationHandle());
	}
}

FText SXWViewpointBar::GetCurrentLabel() const
{
	const FCivilizationHandle Now = Current.Get(FCivilizationHandle());
	if (!Now.IsSet())
	{
		return XWText::Get(TEXT("Viewpoint.Free"));
	}

	const int32 Index = CachedCivs.IndexOfByKey(Now);
	return CachedLabels.IsValidIndex(Index) ? CachedLabels[Index] : XWText::Get(TEXT("Viewpoint.UnknownCiv"));
}

void SXWViewpointBar::Rebuild()
{
	if (!List.IsValid())
	{
		return;
	}

	List->ClearChildren();

	auto AddRow = [this](const FText& Label, FCivilizationHandle Handle)
	{
		List->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 1.0f))
			[
				SNew(SXWButton)
				.Text(Label)
				.Kind(EXWButtonKind::ListItem)
				.HAlign(HAlign_Left)
				.MinWidth(180.0f)
				.bSelected_Lambda([this, Handle]()
				{
					return Current.Get(FCivilizationHandle()) == Handle;
				})
				.OnClicked_Lambda([this, Handle]()
				{
					OnSelect.ExecuteIfBound(Handle);
				})
			];
	};

	// ⭐ 自由视角永远在第一行，且**永远在**（世界还没建好时它是唯一一行）
	AddRow(XWText::Get(TEXT("Viewpoint.Free")), FCivilizationHandle());

	for (int32 Index = 0; Index < CachedCivs.Num(); ++Index)
	{
		AddRow(CachedLabels[Index], CachedCivs[Index]);
	}
}

