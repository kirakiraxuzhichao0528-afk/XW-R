// Copyright Epic Games, Inc. All Rights Reserved.

#include "SMapGenDebugPanel.h"

#include "MapGen/MapGenBatchStats.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenDebugImage.h"
#include "MapGen/MapGenerator.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopedSlowTask.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWMapGenDebug"

const FName SMapGenDebugPanel::TabId(TEXT("XWMapGenDebugPanel"));

void SMapGenDebugPanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.0f)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text(LOCTEXT("MovedNote",
				"调参与预览已迁到游戏开局向导第一页（MF.4）。这里只保留批量统计：用生成器默认参数，第 i 张用「起始种子 + i」。"))
		]

		// ★ 批量统计 —— M0 的验收标准：地图好不好，靠统计不靠肉眼
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.0f, 0.0f, 8.0f, 8.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(STextBlock).Text(LOCTEXT("BatchCountLabel", "张数"))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.3f)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SSpinBox<int32>)
				.MinValue(1)
				.MaxValue(100000)
				.MinSliderValue(10)
				.MaxSliderValue(10000)
				.Value_Lambda([this]() { return BatchCount; })
				.OnValueChanged_Lambda([this](int32 V) { BatchCount = V; })
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(STextBlock).Text(LOCTEXT("BaseSeedLabel", "起始种子"))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.3f)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SSpinBox<int32>)
				.MinValue(0)
				.MaxValue(100000)
				.Value_Lambda([this]() { return BaseSeed; })
				.OnValueChanged_Lambda([this](int32 V) { BaseSeed = V; })
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.4f)
			[
				SNew(SButton)
				.Text(LOCTEXT("BatchStats", "批量统计"))
				.HAlign(HAlign_Center)
				.ToolTipText(LOCTEXT("BatchStatsTip",
					"连续生成 N 张图并输出统计报告（陆地分布、群系占比、河流、"
					"神迹硬约束满足率、起始点满足率与评分方差、语义地标存在率）。"
					"报告同时写到 Saved/MapGenDebug/。可中途取消。"))
				.OnClicked(this, &SMapGenDebugPanel::OnBatchStatsClicked)
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(8.0f, 0.0f, 8.0f, 8.0f)
		[
			SNew(SBorder)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						return LastBatchReport.IsEmpty()
							? LOCTEXT("NoReport", "（还没有报告）")
							: FText::FromString(LastBatchReport);
					})
				]
			]
		]
	];
}

FReply SMapGenDebugPanel::OnBatchStatsClicked()
{
	const int32 Count = FMath::Max(1, BatchCount);

	// ⭐ 用生成器默认参数，只换种子（用户 2026-09-16 定）——
	//    量的是「默认参数下的分布」
	FMapGenParams BatchParams;
	const FMapGenerator Generator;

	FMapGenBatchStats Stats;
	FMapGenContext BatchContext;

	// ⚠️ 一万张要十几分钟。没有进度条和取消，这个按钮就是在冻结编辑器。
	FScopedSlowTask Task((float)Count,
		FText::Format(LOCTEXT("BatchProgress", "批量生成 {0} 张地图…"),
			FText::AsNumber(Count)));
	Task.MakeDialog(true);

	int32 Done = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		if (Task.ShouldCancel())
		{
			break;
		}
		Task.EnterProgressFrame(1.0f);

		BatchParams.Seed = BaseSeed + i;

		const double StartTime = FPlatformTime::Seconds();
		Generator.Generate(BatchParams, BatchContext);
		const double ElapsedMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;

		XWMapGenBatch::Accumulate(BatchContext, ElapsedMs, Stats);
		++Done;
	}

	LastBatchReport = Stats.ToReport();
	if (Done < Count)
	{
		LastBatchReport = FString::Printf(
			TEXT("中途取消：只跑了 %d / %d 张\n\n"), Done, Count) + LastBatchReport;
	}

	// 写一份到磁盘 —— 这东西是要留档比对的
	const FString Directory = XWMapGenDebug::GetDefaultDebugDirectory();
	const FString FilePath = Directory / FString::Printf(
		TEXT("BatchStats_%s_%d.txt"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), Done);

	if (FFileHelper::SaveStringToFile(LastBatchReport, *FilePath,
		FFileHelper::EEncodingOptions::ForceUTF8))
	{
		LastBatchReport += FString::Printf(TEXT("\n报告已写入：%s\n"), *FilePath);
	}

	UE_LOG(LogTemp, Log, TEXT("\n%s"), *LastBatchReport);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
