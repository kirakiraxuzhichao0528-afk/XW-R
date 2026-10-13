// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWMapGenPage.h"

#include "Async/Async.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformTime.h"
#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenParamTable.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"


namespace
{
	/** 改完停多久才发起生成（秒） */
	constexpr double RegenerateDelay = 0.25;

	constexpr float ParamColumnWidth = 470.0f;
	constexpr float SpinBoxWidth = 150.0f;
}

void SXWMapGenPage::Construct(const FArguments& InArgs)
{
	Params = InArgs._Params;
	check(Params);

	PreviewBrush = MakeShared<FSlateBrush>();
	PreviewBrush->DrawAs = ESlateBrushDrawType::Image;

	const TArray<FMapGenParamGroup>& Groups = XWMapGenParams::GetGroups();
	GroupExpanded.Reset();
	for (const FMapGenParamGroup& Group : Groups)
	{
		GroupExpanded.Add(Group.bExpandedByDefault);
	}

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 28.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(ParamColumnWidth)
			[
				BuildParamColumn()
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			BuildPreviewColumn()
		]
	];

	// 进页就按当前参数生成一次
	MarkDirty();
	LastChangeTime = 0.0;
}

SXWMapGenPage::~SXWMapGenPage()
{
	// 后台任务只持有弱指针，回到游戏线程时发现控件没了就什么都不做
}

// ---------------------------------------------------------------------------
// 左：参数
// ---------------------------------------------------------------------------

TSharedRef<SWidget> SXWMapGenPage::BuildParamColumn()
{
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	const TArray<FMapGenParamGroup>& Groups = XWMapGenParams::GetGroups();

	for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
	{
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		for (int32 EntryIndex = 0; EntryIndex < Groups[GroupIndex].Entries.Num(); ++EntryIndex)
		{
			Body->AddSlot().AutoHeight().Padding(18.0f, 3.0f, 8.0f, 3.0f)
			[
				MakeParamRow(GroupIndex, EntryIndex)
			];
		}

		const FText Title = Groups[GroupIndex].Title;
		Scroll->AddSlot()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				// 分组标题：点一下展开 / 折叠
				SNew(SXWButton)
				.Kind(EXWButtonKind::ListItem)
				.HAlign(HAlign_Left)
				.FontSize(EXWFontSize::Subtitle)
				.Text_Lambda([this, GroupIndex, Title]()
				{
					return FText::FormatNamed(XWText::Get(TEXT("MapGenPage.GroupFmt")),
						TEXT("Arrow"), FText::FromString(GroupExpanded[GroupIndex] ? TEXT("▾") : TEXT("▸")),
						TEXT("Title"), Title);
				})
				.OnClicked_Lambda([this, GroupIndex]()
				{
					GroupExpanded[GroupIndex] = !GroupExpanded[GroupIndex];
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.Visibility_Lambda([this, GroupIndex]()
				{
					return GroupExpanded[GroupIndex] ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					Body
				]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 12.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("MapGenPage.RandomSeed")))
				.OnClicked_Lambda([this]()
				{
					// 种子输入框的上限是 100000，随机值也落在里面
					Params->Seed = FMath::RandRange(0, 100000);
					MarkDirty();
				})
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("MapGenPage.Regenerate")))
				.OnClicked_Lambda([this]()
				{
					MarkDirty();
					LastChangeTime = 0.0;   // 手动点的不用等
				})
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("MapGenPage.ResetDefaults")))
				.OnClicked_Lambda([this]()
				{
					// MF.6：只恢复本页（地图参数），种子也回到默认的 0（照抄默认值）
					*Params = FMapGenParams();
					MarkDirty();
					LastChangeTime = 0.0;
				})
			]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			Scroll
		];
}

TSharedRef<SWidget> SXWMapGenPage::MakeParamRow(int32 GroupIndex, int32 EntryIndex)
{
	const FMapGenParamEntry& Entry = XWMapGenParams::GetGroups()[GroupIndex].Entries[EntryIndex];
	const bool bIsInteger = Entry.bIsInteger;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Entry.Label)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::Paper)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(SpinBoxWidth)
			[
				SNew(SSpinBox<float>)
				.Style(&FXWStyle::Get().GetWidgetStyle<FSpinBoxStyle>(FXWStyle::SpinBox))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.MinValue(Entry.Min)
				.MaxValue(Entry.Max)
				.MinSliderValue(Entry.Min)
				.MaxSliderValue(Entry.Max)
				.Delta(bIsInteger ? 1.0f : 0.0f)
				.MinFractionalDigits(bIsInteger ? 0 : 3)
				.MaxFractionalDigits(bIsInteger ? 0 : 4)
				.Justification(ETextJustify::Right)
				.Value_Lambda([this, GroupIndex, EntryIndex]()
				{
					return XWMapGenParams::GetGroups()[GroupIndex].Entries[EntryIndex].Get(*Params);
				})
				.OnValueChanged_Lambda([this, GroupIndex, EntryIndex](float NewValue)
				{
					const FMapGenParamEntry& E = XWMapGenParams::GetGroups()[GroupIndex].Entries[EntryIndex];
					if (!FMath::IsNearlyEqual(E.Get(*Params), NewValue))
					{
						E.Set(*Params, NewValue);
						MarkDirty();
					}
				})
			]
		];
}

// ---------------------------------------------------------------------------
// 右：预览
// ---------------------------------------------------------------------------

TSharedRef<SWidget> SXWMapGenPage::BuildPreviewColumn()
{
	return SNew(SVerticalBox)

		// 视图切换 ……… 状态
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(FText::FromString(TEXT("‹")))
				.MinWidth(44.0f)
				.OnClicked_Lambda([this]() { CycleView(-1); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(220.0f)
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return XWMapGenDebug::GetViewDisplayName(CurrentView); })
					.Font(FXWStyle::Font(EXWFontSize::Subtitle))
					.ColorAndOpacity(XWColors::GoldHi)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(FText::FromString(TEXT("›")))
				.MinWidth(44.0f)
				.OnClicked_Lambda([this]() { CycleView(+1); })
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::PaperDim)
				.Text_Lambda([this]()
				{
					if (bGenerating || Revision != LaunchedRevision)
					{
						return XWText::Get(TEXT("MapGenPage.Generating"));
					}
					return FText::FormatNamed(XWText::Get(TEXT("MapGenPage.GenMs")),
						TEXT("Width"), FText::AsNumber(Params->HexWidth),
						TEXT("Height"), FText::AsNumber(Params->HexHeight),
						TEXT("Ms"), FText::AsNumber(FMath::RoundToInt(Latest.Milliseconds)));
				})
			]
		]

		// 预览图
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
			.Padding(6.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SScaleBox)
					.Stretch(EStretch::ScaleToFit)
					[
						SNew(SImage)
						.Image_Lambda([this]() { return PreviewBrush.Get(); })
						.Visibility_Lambda([this]() { return bHasResult ? EVisibility::Visible : EVisibility::Hidden; })
					]
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("MapGenPage.FirstGen")))
					.Font(FXWStyle::Font(EXWFontSize::Subtitle))
					.ColorAndOpacity(XWColors::PaperDim)
					.Visibility_Lambda([this]() { return bHasResult ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				]
			]
		]

		// 统计
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
			.Text_Lambda([this]() { return bHasResult ? FText::FromString(Latest.Stats) : FText::GetEmpty(); })
		]

		// 开局校验
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(FXWStyle::Font(EXWFontSize::Body, true))
			.AutoWrapText(true)
			.ColorAndOpacity_Lambda([this]()
			{
				return IsValidForStart() ? FSlateColor(XWColors::GoldHi) : FSlateColor(XWColors::CinnabarHi);
			})
			.Text_Lambda([this]()
			{
				return IsValidForStart() ? XWText::Get(TEXT("MapGenPage.ValidOk")) : GetBlockReason();
			})
		];
}

void SXWMapGenPage::CycleView(int32 Delta)
{
	const int32 Count = (int32)XWMapGenDebug::EMapGenDebugView::Num;
	CurrentView = (XWMapGenDebug::EMapGenDebugView)(((int32)CurrentView + Delta + Count) % Count);
	RefreshPreview();
}

void SXWMapGenPage::RefreshPreview()
{
	if (!bHasResult || !Latest.Context.IsValid())
	{
		return;
	}

	TArray<XWMapGenDebug::FDebugColor> Pixels;
	int32 Width = 0;
	int32 Height = 0;
	if (!XWMapGenDebug::BuildViewPixels(*Latest.Context, CurrentView, Pixels, Width, Height)
		|| Width <= 0 || Height <= 0)
	{
		return;
	}

	// 尺寸变了就重建贴图（换地图尺寸、换视图都会变）
	if (!PreviewTexture.IsValid()
		|| PreviewTexture->GetSizeX() != Width || PreviewTexture->GetSizeY() != Height)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Texture)
		{
			return;
		}
		Texture->SRGB = true;
		Texture->Filter = TF_Nearest;   // 最近邻，保住六边形的边缘
		Texture->CompressionSettings = TC_VectorDisplacementmap;
		PreviewTexture.Reset(Texture);
	}

	FTexture2DMipMap& Mip = PreviewTexture->GetPlatformData()->Mips[0];
	FColor* Dest = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Index = 0; Index < Width * Height; ++Index)
	{
		Dest[Index] = FColor(Pixels[Index].R, Pixels[Index].G, Pixels[Index].B, 255);
	}
	Mip.BulkData.Unlock();
	PreviewTexture->UpdateResource();

	PreviewBrush->SetResourceObject(PreviewTexture.Get());
	PreviewBrush->ImageSize = FVector2f((float)Width, (float)Height);
}

// ---------------------------------------------------------------------------
// 生成
// ---------------------------------------------------------------------------

void SXWMapGenPage::MarkDirty()
{
	++Revision;
	LastChangeTime = FPlatformTime::Seconds();

	if (!RegenTimer.IsValid())
	{
		RegenTimer = RegisterActiveTimer(0.05f,
			FWidgetActiveTimerDelegate::CreateSP(this, &SXWMapGenPage::TickRegenerate)).ToSharedPtr();
	}
}

EActiveTimerReturnType SXWMapGenPage::TickRegenerate(double InCurrentTime, float InDeltaTime)
{
	if (Revision == LaunchedRevision)
	{
		RegenTimer.Reset();
		return EActiveTimerReturnType::Stop;
	}

	// 上一轮还没回来就先等；参数还在变也先等
	if (!bGenerating && FPlatformTime::Seconds() - LastChangeTime >= RegenerateDelay)
	{
		LaunchGeneration();
	}
	return EActiveTimerReturnType::Continue;
}

void SXWMapGenPage::LaunchGeneration()
{
	bGenerating = true;
	LaunchedRevision = Revision;

	const FMapGenParams Snapshot = *Params;
	const int32 ThisRevision = Revision;
	TWeakPtr<SXWMapGenPage> WeakSelf = StaticCastSharedRef<SXWMapGenPage>(AsShared());

	Async(EAsyncExecution::ThreadPool, [Snapshot, ThisRevision, WeakSelf]()
	{
		// ⭐ 生成器与建图器都是纯 XWCore、无可变静态量，可以放后台线程
		FGenResult Result;
		Result.Revision = ThisRevision;
		Result.Context = MakeShared<FMapGenContext>();

		const double Start = FPlatformTime::Seconds();
		const FMapGenerator Generator;
		Generator.Generate(Snapshot, *Result.Context);
		Result.Milliseconds = (FPlatformTime::Seconds() - Start) * 1000.0;

		FWorldGenResult World;
		XWWorldMapBuilder::Build(*Result.Context, World);
		// ⭐ 真开局的约束：不查起始点，只查地图成形 + 有地方让亚当降生
		const FWorldGenValidation Check = World.ValidateForNewGame();
		Result.bValid = Check.bOk;
		Result.Reason = Check.Reason;
		Result.Stats = XWMapGenParams::BuildStatsSummary(*Result.Context, Result.Milliseconds);

		AsyncTask(ENamedThreads::GameThread, [WeakSelf, Result]()
		{
			if (TSharedPtr<SXWMapGenPage> Self = WeakSelf.Pin())
			{
				Self->OnGenerationFinished(Result);
			}
		});
	});
}

void SXWMapGenPage::OnGenerationFinished(const FGenResult& Result)
{
	bGenerating = false;

	// ⭐ 过期结果丢掉：生成期间参数又改过，定时器会再发起一轮
	if (Result.Revision != Revision)
	{
		return;
	}

	Latest = Result;
	bHasResult = true;
	RefreshPreview();
}

bool SXWMapGenPage::IsValidForStart() const
{
	return bHasResult && !bGenerating && Revision == Latest.Revision && Latest.bValid;
}

FText SXWMapGenPage::GetBlockReason() const
{
	if (!bHasResult || bGenerating || Revision != Latest.Revision)
	{
		return XWText::Get(TEXT("MapGenPage.BlockGenerating"));
	}
	if (!Latest.bValid)
	{
		return FText::FormatNamed(XWText::Get(TEXT("MapGenPage.BlockInvalid")), TEXT("Reason"), FText::FromString(Latest.Reason));
	}
	return FText::GetEmpty();
}


void SXWMapGenPage::FlushPendingGeneration()
{
	if (!bGenerating && Revision != LaunchedRevision)
	{
		LaunchGeneration();
	}
}
