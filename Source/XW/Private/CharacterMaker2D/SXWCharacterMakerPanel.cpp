// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/SXWCharacterMakerPanel.h"

#include "CharacterMaker2D/XWAuthoredCharacterIO.h"
#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Misc/DefaultValueHelper.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Entity/NameTable.h"
#include "Entity/PersonTemplate.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"
#include "Game/XWGameLog.h"


namespace
{
	/** 左侧条的宽度 —— 与开局向导美术页**同一个数**，不另造第二种 */
	// 单一信源在头文件 —— ⚠️ 镜头要读同一个值
	constexpr float StripWidth = SXWCharacterMakerPanel::PanelWidthPx;

	constexpr float ThumbSize = 56.0f;
	constexpr int32 BatchSize = 10;   // 一次滚 10 个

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
		case EXWCM2DUICategory::Hair:      return XWText::Get(TEXT("CharacterMaker.CatHair"));
		case EXWCM2DUICategory::Eye:       return XWText::Get(TEXT("CharacterMaker.CatEye"));
		case EXWCM2DUICategory::Beard:     return XWText::Get(TEXT("CharacterMaker.CatBeard"));
		case EXWCM2DUICategory::Skin:      return XWText::Get(TEXT("CharacterMaker.CatSkin"));
		case EXWCM2DUICategory::Helmet:    return XWText::Get(TEXT("CharacterMaker.CatHelmet"));
		case EXWCM2DUICategory::Chest:     return XWText::Get(TEXT("CharacterMaker.CatChest"));
		case EXWCM2DUICategory::HandRight: return XWText::Get(TEXT("CharacterMaker.CatHandR"));
		case EXWCM2DUICategory::HandLeft:  return XWText::Get(TEXT("CharacterMaker.CatHandL"));
		default:                           return XWText::Get(TEXT("CharacterMaker.CatNone"));
		}
	}

	/**
	 * 把百分位说成人话。
	 *
	 * 光给一个「87.3%」，玩家要在脑子里换算成"这算好还是不好"。
	 *    给一句形容词，稀缺性才真的传达得到。
	 */
	FText PercentileText(float Pct)
	{
		const float P = Pct * 100.0f;

		if (P >= 99.0f)
		{
			return FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PctTop")),
				TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(P * 10.0f) / 10.0f));
		}
		if (P >= 90.0f)
		{
			return FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PctHigh")),
				TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(P)));
		}
		if (P >= 40.0f)
		{
			return FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PctMid")),
				TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(P)));
		}
		return FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PctLow")),
			TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(P)));
	}

	/** 按小数位四舍五入 —— ⚠️ 只读和可填两条路要用**同一个**取整 */
	float RoundTo(float Value, int32 Decimals)
	{
		const float Scale = FMath::Pow(10.0f, static_cast<float>(Decimals));
		return FMath::RoundToFloat(Value * Scale) / Scale;
	}

	FSlateColor PercentileColor(float Pct)
	{
		if (Pct >= 0.99f) { return XWColors::CinnabarHi; }
		if (Pct >= 0.90f) { return XWColors::GoldHi; }
		return XWColors::PaperDim;
	}
}


void SXWCharacterMakerPanel::Construct(const FArguments& InArgs)
{
	Character = InArgs._Character;
	OnSave = InArgs._OnSave;
	SavedCount = InArgs._SavedCount;
	OnBack = InArgs._OnBack;

	// ⚠️ 用时间播种 —— 捏人台不需要可复现，而固定种子会让每次进来
	//    第一批人一模一样，那看着像坏了。
	Stream.Initialize(FPlatformTime::Cycles());

	// 一进来就先滚一批，否则右边是个空列表，看着像没加载出来
	RollBatch();
	if (Batch.Num() > 0)
	{
		ApplyBatchPick(0);
	}

	ChildSlot
	[
		SNew(SHorizontalBox)

		// --- 左侧一条 ---
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBox)
			.WidthOverride(StripWidth)
			[
				SNew(SXWPanel)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight()[ BuildTabs() ]

					+ SVerticalBox::Slot().AutoHeight()
					.Padding(0.0f, 12.0f)[ XWMakeDivider() ]

					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SAssignNew(PageHost, SBox)
					]

					+ SVerticalBox::Slot().AutoHeight()
					.Padding(0.0f, 12.0f, 0.0f, 0.0f)[ XWMakeDivider() ]

					+ SVerticalBox::Slot().AutoHeight()
					.Padding(0.0f, 12.0f, 0.0f, 0.0f)[ BuildSaveBar() ]
				]
			]
		]

		// 右边留空 —— 3D 舞台从这里透上来
		+ SHorizontalBox::Slot().FillWidth(1.0f)[ SNullWidget::NullWidget ]
	];

	ShowPage(EPage::Stats);
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildTabs()
{
	// 四个页签按文字宽度排一行；「返回」放在标题行右边（五个按钮挤一行放不下日语）
	auto Tab = [this](const TCHAR* Key, EPage Target) -> TSharedRef<SWidget>
	{
		return SNew(SXWButton)
			.Text(XWText::Get(Key))
			.Kind(EXWButtonKind::ListItem)
			.bSelected_Lambda([this, Target]() { return Page == Target; })
			.OnClicked_Lambda([this, Target]() { ShowPage(Target); });
	};

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(XWText::Get(TEXT("CharacterMaker.Title")))
				.Font(FXWStyle::Font(EXWFontSize::Title, /*bBold*/ true))
				.ColorAndOpacity(XWColors::Gold)
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("CharacterMaker.Back")))
				.MinWidth(90.0f)
				.OnClicked_Lambda([this]() { OnBack.ExecuteIfBound(); })
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Tab(TEXT("CharacterMaker.TabStats"), EPage::Stats) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)[ Tab(TEXT("CharacterMaker.TabPersonality"), EPage::Personality) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)[ Tab(TEXT("CharacterMaker.TabLook"), EPage::Appearance) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)[ Tab(TEXT("CharacterMaker.TabSaved"), EPage::Saved) ]
		];
}


void SXWCharacterMakerPanel::ShowPage(EPage NewPage)
{
	Page = NewPage;
	if (!PageHost.IsValid()) { return; }

	switch (NewPage)
	{
	case EPage::Appearance: PageHost->SetContent(BuildAppearancePage()); break;
	case EPage::Personality: PageHost->SetContent(BuildPersonalityPage()); break;
	case EPage::Saved:      RefreshSavedList();
	                        PageHost->SetContent(BuildSavedPage()); break;
	default:                PageHost->SetContent(BuildStatsPage()); break;
	}

	// ⚠️ 外观页的网格要在**内容挂上去之后**才填 —— 之前 `PartGrid` 还是空的
	if (NewPage == EPage::Appearance)
	{
		RefreshPartGrid();
	}
}


// ---------------------------------------------------------------------------
// 数值页
// ---------------------------------------------------------------------------

void SXWCharacterMakerPanel::RollBatch()
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	Batch.Reset();
	BatchAppearances.Reset();
	BatchPicked = INDEX_NONE;

	for (int32 Index = 0; Index < BatchSize; ++Index)
	{
		const FPerson& Rolled = Batch.Add_GetRef(XWPersonTemplates::Roll(Template, Stream));

		// 外观**要一起滚**，否则点进详情时那个人是没脸的。
		//    ⚠️ 两个数组必须配对 —— 分开滚就会出现"选了 3 号却换上 5 号的脸"。
		//    性别跟着**刚滚出来的这个人**走 —— ⚠️ 否则女性会长胡子。
		BatchAppearances.Add(XWAppearance::Roll(Stream, Rolled.Gender));
	}
}


void SXWCharacterMakerPanel::ApplyBatchPick(int32 Index)
{
	if (!Batch.IsValidIndex(Index)) { return; }

	BatchPicked = Index;
	Working = Batch[Index];
	WorkingAppearance = BatchAppearances[Index];

	PushAppearanceToCharacter();

	if (NameBox.IsValid())
	{
		NameBox->SetText(FText::FromString(Working.Name));
	}
	if (FieldHost.IsValid())
	{
		FieldHost->SetContent(BuildFields());
	}
	if (BatchHost.IsValid())
	{
		BatchHost->SetContent(BuildBatchList());
	}
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildBatchList()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	for (int32 Index = 0; Index < Batch.Num(); ++Index)
	{
		const FPerson& P = Batch[Index];

		// 一行摘要：性别 · 理性容量（带百分位）· 最高的那一维
		const float Pct = Template.ReasonCapacity.GetPercentile(P.ReasonCapacity);

		int32 BestAxis = 0;
		for (int32 Axis = 1; Axis < static_cast<int32>(EAttribute::Num); ++Axis)
		{
			if (P.Attributes.Growth[Axis] > P.Attributes.Growth[BestAxis]) { BestAxis = Axis; }
		}

		const FText Summary = FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.BatchRow")),
			TEXT("Name"), FText::FromString(P.Name),
			TEXT("Gender"), FText::FromString(GetGenderName(P.Gender)),
			TEXT("Reason"), FText::AsNumber(FMath::RoundToInt(P.ReasonCapacity)),
			TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(Pct * 100.0f)),
			TEXT("Attribute"), FText::FromString(GetAttributeName(static_cast<EAttribute>(BestAxis))),
			TEXT("Growth"), FText::AsNumber(FMath::RoundToInt(P.Attributes.Growth[BestAxis] * 100.0f) / 100.0f),
			TEXT("Type"), FText::FromString(P.Personality.GetLetters()));

		const int32 Captured = Index;
		List->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SXWButton)
			.Text(Summary)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.HAlign(HAlign_Left)
			.bSelected_Lambda([this, Captured]() { return BatchPicked == Captured; })
			.OnClicked_Lambda([this, Captured]() { ApplyBatchPick(Captured); })
		];
	}

	return List;
}


TSharedRef<SWidget> SXWCharacterMakerPanel::MakeStatRow(const FText& Label,
	TFunction<float()> Get, TFunction<void(float)> Set,
	const FRollDistribution* Dist, int32 Decimals, float Step)
{
	// 只有「自由设定」能改 —— 随机生成那条路的分布是权威的，
	//    改了它就等于把稀缺性绕过去了。
	const bool bEditable = (Mode == EMode::Freehand);

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(90.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::Paper)
			]
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(80.0f)
			[
				MakeStatValueCell(Get, Set, Decimals, bEditable)
			]
		];

	// 加减按钮（自由设定时才有）
	if (bEditable)
	{
		AddStatStepButtons(Row, Get, Set, Step);
	}

	// --- 百分位 —— 这一行是让稀缺性看得见的全部理由 ---
	if (Dist)
	{
		const float Pct = Dist->GetPercentile(Get());
		Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)
		.Padding(12.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(PercentileText(Pct))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(PercentileColor(Pct))
		];
	}

	return SNew(SBox).Padding(0.0f, 5.0f)[ Row ];
}


/** 数值格：自由设定时是可手填的输入框，随机生成时是只读的数 */
TSharedRef<SWidget> SXWCharacterMakerPanel::MakeStatValueCell(TFunction<float()> Get, TFunction<void(float)> Set, int32 Decimals, bool bEditable)
{
	return bEditable
		// --- 自由设定：**能直接手填** ---
		//
		//   只有加减按钮的话，把理性容量从 450 调到 2400
		//      要按七十多下 —— 而自由设定本来就是"想拉多高拉多高"那条路。
		//
		//   ⚠️ `.Text` 必须是**建这一次算出来的定值，不能是 `Text_Lambda`** ——
		//      绑了 lambda 的话，每帧都会把玩家正在输入的内容覆盖回旧值，
		//      表现是"输入框里打不进字"，而那看着像输入法的问题。
		? StaticCastSharedRef<SWidget>(
			SNew(SEditableTextBox)
			.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(
				FXWStyle::EditableTextBox))
			// ⚠️ 输入框里**不能用 `FText::AsNumber`** ——
			//    它会加千分位：理性容量 2400 显示成 `2,400`，
			//    而那个字串**自己解析不回去** —— 玩家什么都没改、
			//       只是点进去又点出来，值就被当成非法输入还原了。
			//    用 printf 按小数位打，出来的东西能原样解析回去。
			.Text(FText::FromString(
				FString::Printf(TEXT("%.*f"), Decimals, Get())))
			.Font(FXWStyle::Font(EXWFontSize::Body, /*bBold*/ true))
			.SelectAllTextWhenFocused(true)
			.OnTextCommitted_Lambda(
				[this, Get, Set](const FText& NewText, ETextCommit::Type CommitType)
				{
					// 按 Esc 撤销 —— 不管它的话，
					//    玩家改到一半按 Esc 会把半截数字当成确认值。
					if (CommitType == ETextCommit::OnCleared)
					{
						if (FieldHost.IsValid()) { FieldHost->SetContent(BuildFields()); }
						return;
					}

					// ⚠️ **解析不出来就还原，绝不当成 0** ——
					//    手滑打个逗号就把理性容量清零，
					//    而画面上只会显示一个 0，看不出发生过什么。
					double Parsed = 0.0;
					const FString Text = NewText.ToString().TrimStartAndEnd();

					if (!Text.IsEmpty() && FDefaultValueHelper::ParseDouble(Text, Parsed))
					{
						// `Set` 自己会夹范围 —— 夹完之后重建这一行，
						//    玩家会看见数字跳回边界值，那就是"超范围了"的反馈。
						Set(static_cast<float>(Parsed));
					}

					if (FieldHost.IsValid()) { FieldHost->SetContent(BuildFields()); }
				})
		)
		: StaticCastSharedRef<SWidget>(
			SNew(STextBlock)
			.Text_Lambda([Get, Decimals]()
			{
				return FText::AsNumber(RoundTo(Get(), Decimals));
			})
			.Font(FXWStyle::Font(EXWFontSize::Body, /*bBold*/ true))
			.ColorAndOpacity(XWColors::GoldHi)
		);
}


/** 加减按钮（自由设定时才有） */
void SXWCharacterMakerPanel::AddStatStepButtons(const TSharedRef<SHorizontalBox>& Row, TFunction<float()> Get, TFunction<void(float)> Set, float Step)
{
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(SXWButton)
		.Text(XWText::Get(TEXT("CharacterMaker.Minus")))
		.MinWidth(30.0f)
		.OnClicked_Lambda([this, Get, Set, Step]()
		{
			Set(Get() - Step);
			if (FieldHost.IsValid()) { FieldHost->SetContent(BuildFields()); }
		})
	];
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 0.0f, 0.0f)
	[
		SNew(SXWButton)
		.Text(XWText::Get(TEXT("CharacterMaker.Plus")))
		.MinWidth(30.0f)
		.OnClicked_Lambda([this, Get, Set, Step]()
		{
			Set(Get() + Step);
			if (FieldHost.IsValid()) { FieldHost->SetContent(BuildFields()); }
		})
	];
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildFields()
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
	const int32 G = static_cast<int32>(Working.Gender);

	TSharedRef<SVerticalBox> Fields = SNew(SVerticalBox);

	// --- 性别 ---
	Fields->AddSlot().AutoHeight().Padding(0.0f, 5.0f)
	[
		BuildGenderRow()
	];

	Fields->AddSlot().AutoHeight()
	[
		MakeStatRow(XWText::Get(TEXT("CharacterMaker.Age")),
			[this]() { return static_cast<float>(Working.Age); },
			[this](float V) { Working.Age = FMath::Clamp(FMath::RoundToInt(V), 1, 200); },
			nullptr, 0, 1.0f)
	];

	Fields->AddSlot().AutoHeight()
	[
		MakeStatRow(XWText::Get(TEXT("CharacterMaker.Height")),
			[this]() { return Working.Height; },
			[this](float V) { Working.Height = FMath::Clamp(V, 120.0f, 230.0f); },
			&Template.Height[G], 0, 1.0f)
	];

	Fields->AddSlot().AutoHeight()
	[
		MakeStatRow(XWText::Get(TEXT("CharacterMaker.Weight")),
			[this]() { return Working.Weight; },
			[this](float V) { Working.Weight = FMath::Clamp(V, 25.0f, 200.0f); },
			nullptr, 0, 1.0f)   // 体重从身高推（体型指数分布），不显示百分位
	];

	Fields->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)[ XWMakeDivider() ];

	Fields->AddSlot().AutoHeight()
	[
		MakeStatRow(XWText::Get(TEXT("CharacterMaker.ReasonCap")),
			[this]() { return Working.ReasonCapacity; },
			[this](float V) { Working.ReasonCapacity = FMath::Clamp(V, 0.0f, 5000.0f); },
			&Template.ReasonCapacity, 0, 25.0f)
	];

	Fields->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)[ XWMakeDivider() ];

	// --- 四维成长 ---
	for (int32 Axis = 0; Axis < static_cast<int32>(EAttribute::Num); ++Axis)
	{
		const EAttribute A = static_cast<EAttribute>(Axis);
		Fields->AddSlot().AutoHeight()
		[
			MakeStatRow(
				FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.GrowthOf")),
					TEXT("Attribute"), FText::FromString(GetAttributeName(A))),
				[this, Axis]() { return Working.Attributes.Growth[Axis]; },
				[this, Axis](float V)
				{
					Working.Attributes.Growth[Axis] = FMath::Clamp(V, 0.1f, 3.5f);
					// ⚠️ 成长一改，**初始值要跟着重算** ——
					//    「初始值 = 基准 × 成长」是结构保证的，
					//    这里不重算的话那条保证就只在出生时成立。
					Working.Attributes.InitFromGrowth(
						XWPersonTemplates::GetDefault().AttributeBase);
				},
				&Template.AttributeGrowth, 2, 0.05f)
		];
	}

	// --- 初始四维（只读，由成长算出来）---
	{
		TArray<FString> Parts;
		for (int32 Axis = 0; Axis < static_cast<int32>(EAttribute::Num); ++Axis)
		{
			Parts.Add(FString::Printf(TEXT("%s %.0f"),
				GetAttributeName(static_cast<EAttribute>(Axis)), Working.Attributes.Values[Axis]));
		}

		Fields->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.InitAttrs")),
				TEXT("Values"), FText::FromString(FString::Join(Parts, *XWText::Str(TEXT("CharacterMaker.AttrSeparator"))))))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		];
	}

	return Fields;
}


/** 性别一行：自由设定时可切换，切换时重滚身高体重 */
TSharedRef<SWidget> SXWCharacterMakerPanel::BuildGenderRow()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(90.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(XWText::Get(TEXT("CharacterMaker.Gender")))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::Paper)
			]
		]

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton)
			.Text_Lambda([this]() { return FText::FromString(GetGenderName(Working.Gender)); })
			.MinWidth(80.0f)
			.IsEnabled(Mode == EMode::Freehand)
			.OnClicked_Lambda([this]()
			{
				// ⚠️ 换性别要**重滚身高体重** —— 两套分布不一样，
				//    不重滚的话会留下一个"按男性分布长出来的女性"。
				Working.Gender = (Working.Gender == EGender::Male)
					? EGender::Female : EGender::Male;

				const FPersonTemplate& T = XWPersonTemplates::GetDefault();
				const int32 NewG = static_cast<int32>(Working.Gender);
				Working.Height = T.Height[NewG].Roll(Stream);
				const float HeightM = Working.Height / 100.0f;
				Working.Weight = FMath::RoundToFloat(T.Bmi[NewG].Roll(Stream) * HeightM * HeightM);   // 体重从身高推

				if (FieldHost.IsValid()) { FieldHost->SetContent(BuildFields()); }
			})
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		.Padding(12.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(XWText::Get(TEXT("CharacterMaker.GenderNote")))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.Visibility(Mode == EMode::Freehand ? EVisibility::Visible : EVisibility::Collapsed)
		];
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildStatsPage()
{
	return SNew(SVerticalBox)

		// --- 模式切换 ---
		+ SVerticalBox::Slot().AutoHeight()
		[
			BuildModeBar()
		]

		// --- 两种模式的差别说清楚 ---
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				return Mode == EMode::Batch
					? XWText::Get(TEXT("CharacterMaker.BatchNote"))
					: XWText::Get(TEXT("CharacterMaker.FreeNote"));
			})
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		]

		// --- 批量列表 ---
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SAssignNew(BatchHost, SBox)
			.Visibility(Mode == EMode::Batch ? EVisibility::Visible : EVisibility::Collapsed)
			[
				BuildBatchList()
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f)
		[
			XWMakeDivider()
		]

		// --- 姓名 ---
		+ SVerticalBox::Slot().AutoHeight()
		[
			BuildNameRow()
		]

		// --- 各项数值 ---
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(FieldHost, SBox)[ BuildFields() ]
			]
		];
}


/** 姓名一行：输入框 + 随机起名 */
TSharedRef<SWidget> SXWCharacterMakerPanel::BuildNameRow()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(90.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(XWText::Get(TEXT("CharacterMaker.Name")))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::Paper)
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SAssignNew(NameBox, SEditableTextBox)
			.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(
				FXWStyle::EditableTextBox))
			.Text(FText::FromString(Working.Name))
			.OnTextChanged_Lambda([this](const FText& T)
			{
				Working.Name = T.ToString();
			})
		]

		+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.RollName")))
			.MinWidth(90.0f)
			.OnClicked_Lambda([this]()
			{
				Working.Name = XWNames::Roll(Stream);
				if (NameBox.IsValid())
				{
					NameBox->SetText(FText::FromString(Working.Name));
				}
			})
		];
}


/** 模式切换：随机生成 / 自由设定，随机生成时带「重滚」 */
TSharedRef<SWidget> SXWCharacterMakerPanel::BuildModeBar()
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.ModeBatch")))
			.Kind(EXWButtonKind::ListItem)
			.MinWidth(110.0f)
			.bSelected_Lambda([this]() { return Mode == EMode::Batch; })
			.OnClicked_Lambda([this]() { Mode = EMode::Batch; ShowPage(EPage::Stats); })
		]

		+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.ModeFree")))
			.Kind(EXWButtonKind::ListItem)
			.MinWidth(110.0f)
			.bSelected_Lambda([this]() { return Mode == EMode::Freehand; })
			.OnClicked_Lambda([this]() { Mode = EMode::Freehand; ShowPage(EPage::Stats); })
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Right)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.Reroll")))
			.MinWidth(100.0f)
			.Visibility(Mode == EMode::Batch ? EVisibility::Visible : EVisibility::Collapsed)
			.OnClicked_Lambda([this]()
			{
				RollBatch();
				if (Batch.Num() > 0) { ApplyBatchPick(0); }
			})
		];
}


// ---------------------------------------------------------------------------
// 性格页
// ---------------------------------------------------------------------------

namespace
{
	constexpr float FunctionBarWidth = 200.0f;

	/** 一根横条：底色 + 按比例填的一段 */
	TSharedRef<SWidget> MakeRatioBar(float Ratio, float Width, const FLinearColor& Color)
	{
		const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);
		return SNew(SBox)
			.WidthOverride(Width)
			.HeightOverride(6.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::GoldFaint)
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				[
					SNew(SBox)
					.WidthOverride(FMath::Clamp(Ratio, 0.0f, 1.0f) * Width)
					[
						SNew(SBorder).BorderImage(White).BorderBackgroundColor(Color)
					]
				]
			];
	}

	/** 小字一行；bWrap 时自动换行（放在 AutoWidth 槽里的别开：头一帧宽度是 0，会被折成一字一行） */
	TSharedRef<SWidget> MakeCaption(const FText& Text, const FSlateColor& Color, bool bWrap = true)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(Color)
			.AutoWrapText(bWrap);
	}

	FText TierName(EPersonalityTier Tier)
	{
		return XWText::Get(*FString::Printf(TEXT("Personality.Tier.%s"), GetPersonalityTierId(Tier)));
	}

	/** 八维里的一行：功能名、比例条、数值、在功能栈里的位置 */
	TSharedRef<SWidget> MakeFunctionRow(const FPersonality& P, int32 F, int32 Role, const FLinearColor& BarColor, ECognitiveFunction Function)
	{
		return SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(130.0f)
				[
					MakeCaption(FText::FromString(FString::Printf(TEXT("%s %s"),
						GetCognitiveFunctionName(Function), GetCognitiveFunctionId(Function))),
						Role != INDEX_NONE ? XWColors::Paper : XWColors::PaperDim, /*bWrap*/ false)
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeRatioBar(P.Functions[F] / 100.0f, FunctionBarWidth, BarColor)
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(30.0f)
				[
					MakeCaption(FText::AsNumber(FMath::RoundToInt(P.Functions[F])), XWColors::Paper, /*bWrap*/ false)
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeCaption(Role != INDEX_NONE ? XWText::Get(*FString::Printf(TEXT("Personality.Role.%d"), Role)) : FText::GetEmpty(),
					Role == 0 ? XWColors::CinnabarHi : XWColors::Gold, /*bWrap*/ false)
			];
	}

	/** 性格页头：类型名；有类型时再加功能栈与主导功能的两句描述 */
	void AddPersonalityHeader(const TSharedRef<SVerticalBox>& Box, const FPersonality& P, const FPersonalityTypeDef* Type)
	{
		Box->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(Type
				? FText::FormatNamed(XWText::Get(TEXT("Personality.TypeName")), TEXT("Type"), FText::FromName(Type->Id))
				: XWText::Get(TEXT("CharacterMaker.PersonalityNone")))
			.Font(FXWStyle::Font(EXWFontSize::Title, /*bBold*/ true))
			.ColorAndOpacity(XWColors::GoldHi)
		];
		if (Type)
		{
			Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				MakeCaption(FText::FormatNamed(XWText::Get(TEXT("Personality.Stack")),
					TEXT("Stack"), FText::FromString(XWPersonality::DescribeStack(P))), XWColors::PaperDim)
			];
			Box->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FormatNamed(XWText::Get(TEXT("Personality.Trait")),
					TEXT("Text"), FText::FromString(XWPersonality::DescribeDominant(P, false))))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::Paper)
				.AutoWrapText(true)
			];
			Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FormatNamed(XWText::Get(TEXT("Personality.Stress")),
					TEXT("Text"), FText::FromString(XWPersonality::DescribeDominant(P, true))))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::PaperDim)
				.AutoWrapText(true)
			];
		}
	}
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildPersonalityPage()
{
	if (IsQuizActive()) { return BuildQuizView(); }

	const FPersonality& P = Working.Personality;
	const FPersonalityTypeDef* Type = XWPersonality::FindType(P.Type);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// --- 类型、功能栈、主导功能的两句描述 ---
	AddPersonalityHeader(Box, P, Type);

	Box->AddSlot().AutoHeight().Padding(0.0f, 12.0f)[ XWMakeDivider() ];

	// --- 八维：按功能顺序列，功能栈里的四个标出位置（主导用朱砂，其余三个用金） ---
	for (int32 F = 0; F < static_cast<int32>(ECognitiveFunction::Num); ++F)
	{
		int32 Role = INDEX_NONE;
		for (int32 I = 0; Type && I < 4; ++I)
		{
			if (static_cast<int32>(Type->Stack[I]) == F) { Role = I; }
		}
		const FLinearColor BarColor = Role == 0 ? XWColors::CinnabarHi : (Role != INDEX_NONE ? XWColors::Gold : XWColors::PaperDim);
		const ECognitiveFunction Function = static_cast<ECognitiveFunction>(F);

		Box->AddSlot().AutoHeight().Padding(0.0f, 3.0f)
		[
			MakeFunctionRow(P, F, Role, BarColor, Function)
		];
	}

	Box->AddSlot().AutoHeight().Padding(0.0f, 12.0f)[ XWMakeDivider() ];

	// --- 随机；下一行三档题库 ---
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	Buttons->AddSlot().AutoWidth()
	[
		SNew(SXWButton)
		.Text(XWText::Get(TEXT("CharacterMaker.PersonalityRandom")))
		.OnClicked_Lambda([this]()
		{
			Working.Personality = XWPersonality::Roll(Stream);
			PersonalityMessage = FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PersonalityRolled")),
				TEXT("Type"), FText::FromString(Working.Personality.GetLetters()));
			RefreshPersonalityPage();
		})
	];
	Box->AddSlot().AutoHeight()[ Buttons ];

	// 三档题库另起一行：和「随机」挤一行放不下日语
	TSharedRef<SHorizontalBox> Tiers = SNew(SHorizontalBox);
	for (int32 T = 0; T < static_cast<int32>(EPersonalityTier::Num); ++T)
	{
		const EPersonalityTier Tier = static_cast<EPersonalityTier>(T);
		TArray<const FPersonalityQuestion*> Questions;
		XWPersonality::GetQuestions(Tier, Questions);
		Tiers->AddSlot().AutoWidth().Padding(T > 0 ? 6.0f : 0.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PersonalityTier")),
				TEXT("Tier"), TierName(Tier), TEXT("Count"), FText::AsNumber(Questions.Num())))
			.OnClicked_Lambda([this, Tier]() { StartQuiz(Tier); })
		];
	}
	Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)[ Tiers ];

	Box->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
	[
		MakeCaption(XWText::Get(TEXT("CharacterMaker.PersonalityNote")), XWColors::PaperDim)
	];
	Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
	[
		MakeCaption(PersonalityMessage, XWColors::GoldHi)
	];

	return SNew(SScrollBox) + SScrollBox::Slot()[ Box ];
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildQuizView()
{
	const int32 Count = QuizQuestions.Num();
	const FPersonalityQuestion& Question = *QuizQuestions[QuizIndex];
	const int32 Answer = QuizAnswers[QuizIndex];
	int32 Done = 0;
	for (const int32 A : QuizAnswers) { Done += A >= 0 ? 1 : 0; }
	const bool bLast = QuizIndex == Count - 1;

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	// --- 进度 ---
	Box->AddSlot().AutoHeight()
	[
		MakeCaption(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.QuizProgress")),
			TEXT("Tier"), TierName(QuizTier), TEXT("Index"), FText::AsNumber(QuizIndex + 1), TEXT("Count"), FText::AsNumber(Count)),
			XWColors::PaperDim)
	];
	Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
	[
		MakeRatioBar(Count > 0 ? static_cast<float>(Done) / Count : 0.0f, PanelWidthPx - 64.0f, XWColors::Gold)
	];

	// --- 题目 ---
	Box->AddSlot().AutoHeight().Padding(0.0f, 18.0f, 0.0f, 14.0f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Question.Prompt))
		.Font(FXWStyle::Font(EXWFontSize::Subtitle))
		.ColorAndOpacity(XWColors::Paper)
		.AutoWrapText(true)
	];

	// --- 五档 ---
	for (int32 I = 0; I < 5; ++I)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SXWButton)
			.Text(FText::FromString(FString::Printf(TEXT("%d   %s"), I + 1,
				*XWText::Str(*FString::Printf(TEXT("CharacterMaker.QuizAnswer%d"), I)))))
			.Kind(EXWButtonKind::ListItem)
			.HAlign(HAlign_Left)
			.bSelected(Answer == I)
			.OnClicked_Lambda([this, I]() { AnswerQuiz(I); })
		];
	}

	// --- 上一题 / 取消 · 下一题或完成 ---
	Box->AddSlot().AutoHeight().Padding(0.0f, 16.0f, 0.0f, 0.0f)
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.QuizPrev")))
			.MinWidth(90.0f)
			.Visibility(QuizIndex > 0 ? EVisibility::Visible : EVisibility::Hidden)
			.OnClicked_Lambda([this]() { StepQuiz(-1); })
		]

		+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.QuizCancel")))
			.MinWidth(90.0f)
			.OnClicked_Lambda([this]() { CancelQuiz(); })
		]

		+ SHorizontalBox::Slot().FillWidth(1.0f).HAlign(HAlign_Right)
		[
			SNew(SXWButton)
			.Text(XWText::Get(bLast ? TEXT("CharacterMaker.QuizFinish") : TEXT("CharacterMaker.QuizNext")))
			.Kind(bLast ? EXWButtonKind::Primary : EXWButtonKind::Secondary)
			.MinWidth(100.0f)
			.OnClicked_Lambda([this]() { StepQuiz(1); })
		]
	];

	if (bLast && Done < Count)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			MakeCaption(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.QuizUnanswered")),
				TEXT("Count"), FText::AsNumber(Count - Done)), XWColors::CinnabarHi)
		];
	}

	Box->AddSlot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 0.0f)
	[
		MakeCaption(XWText::Get(TEXT("CharacterMaker.QuizHint")), XWColors::PaperDim)
	];

	return Box;
}


void SXWCharacterMakerPanel::StartQuiz(EPersonalityTier Tier)
{
	QuizTier = Tier;
	XWPersonality::GetQuestions(Tier, QuizQuestions);
	QuizAnswers.Init(-1, QuizQuestions.Num());
	QuizIndex = 0;
	PersonalityMessage = FText::GetEmpty();
	RefreshPersonalityPage();
}


void SXWCharacterMakerPanel::AnswerQuiz(int32 Value)
{
	if (!IsQuizActive()) { return; }
	QuizAnswers[QuizIndex] = Value;
	// 答完自动到下一题；最后一题停住，等点「完成」或回车
	if (QuizIndex < QuizQuestions.Num() - 1) { ++QuizIndex; }
	RefreshPersonalityPage();
}


void SXWCharacterMakerPanel::StepQuiz(int32 Delta)
{
	if (!IsQuizActive()) { return; }
	const int32 Next = QuizIndex + Delta;
	if (Next >= QuizQuestions.Num()) { FinishQuiz(); return; }
	QuizIndex = FMath::Clamp(Next, 0, QuizQuestions.Num() - 1);
	RefreshPersonalityPage();
}


void SXWCharacterMakerPanel::FinishQuiz()
{
	int32 Done = 0;
	for (const int32 A : QuizAnswers) { Done += A >= 0 ? 1 : 0; }

	// 一题没答就当取消：全空的八维比不出像哪一型
	if (Done > 0)
	{
		Working.Personality = XWPersonality::Score(QuizTier, QuizAnswers);
		PersonalityMessage = FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.PersonalityScored")),
			TEXT("Type"), FText::FromString(Working.Personality.GetLetters()),
			TEXT("Done"), FText::AsNumber(Done), TEXT("Count"), FText::AsNumber(QuizQuestions.Num()));
	}
	else
	{
		PersonalityMessage = FText::GetEmpty();
	}

	QuizQuestions.Reset();
	QuizAnswers.Reset();
	QuizIndex = 0;
	RefreshPersonalityPage();
}


void SXWCharacterMakerPanel::CancelQuiz()
{
	QuizQuestions.Reset();
	QuizAnswers.Reset();
	QuizIndex = 0;
	PersonalityMessage = FText::GetEmpty();
	RefreshPersonalityPage();
}


void SXWCharacterMakerPanel::RefreshPersonalityPage()
{
	if (Page == EPage::Personality) { ShowPage(EPage::Personality); }
	// 点过的按钮会拿走焦点，又随整页重建被丢掉；拿回面板，1~5、回车才有人接
	FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::SetDirectly);
}


// ---------------------------------------------------------------------------
// 外观页
// ---------------------------------------------------------------------------

TArray<EXWCM2DPartsType> SXWCharacterMakerPanel::TypesOf(EXWCM2DUICategory Category) const
{
	TArray<EXWCM2DPartsType> Out;
	if (!Character || !Character->PartsTable) { return Out; }

	Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWMaker TypesOf"),
		[Category, &Out](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			if (Row.UICategory == Category) { Out.Add(Row.Type); }
		});

	Out.Sort([](EXWCM2DPartsType A, EXWCM2DPartsType B)
	{
		return static_cast<uint8>(A) < static_cast<uint8>(B);
	});
	return Out;
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildCategoryBar()
{
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);

	for (EXWCM2DUICategory Category : AllCategories())
	{
		Bar->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(CategoryLabel(Category))
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.MinWidth(54.0f)
			.bSelected_Lambda([this, Category]() { return CurrentCategory == Category; })
			.OnClicked_Lambda([this, Category]()
			{
				CurrentCategory = Category;
				RefreshPartGrid();
			})
		];
	}

	return SNew(SScrollBox).Orientation(Orient_Horizontal)
		+ SScrollBox::Slot()[ Bar ];
}


bool SXWCharacterMakerPanel::SplitPartName(FName Full, FName& OutBase, FString& OutVariant)
{
	OutBase = Full;
	OutVariant.Reset();

	if (Full.IsNone()) { return false; }

	const FString Text = Full.ToString();

	TArray<FString> Segments;
	Text.ParseIntoArray(Segments, TEXT("_"), /*InCullEmpty=*/true);

	// 至少三段（`FA_Chest_002`）才谈得上有配色后缀
	if (Segments.Num() < 3) { return false; }

	const FString& Last = Segments.Last();

	// 最后一段是编号（`FA_Hair_012`）就没有配色后缀
	if (Last.IsNumeric()) { return false; }

	OutVariant = Last;
	OutBase = FName(*Text.LeftChop(Last.Len() + 1));   // 连同那个下划线一起砍掉
	return true;
}


TArray<SXWCharacterMakerPanel::FPartBase> SXWCharacterMakerPanel::BasesOf(
	EXWCM2DPartsType Type) const
{
	TArray<FPartBase> Out;
	if (!Character || !Character->PartsTable) { return Out; }

	const FXWCM2DPartCategoryRow* Row = nullptr;
	Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWMaker BasesOf"),
		[Type, &Row](const FName&, const FXWCM2DPartCategoryRow& R)
		{
			if (R.Type == Type) { Row = &R; }
		});
	if (!Row) { return Out; }

	// ⚠️ 用 `TMap` 定位、用数组定序 —— `TMap` 的遍历顺序不稳定，
	//    直接拿它铺界面的话**每次进外观页部件的排列都不一样**。
	TMap<FName, int32> BaseToIndex;

	for (int32 Index = 0; Index < Row->PartCount; ++Index)
	{
		const FName PartName = XWCM2DAppearance::FindPartName(
			Character->PartsTable, static_cast<EAppearanceSlot>(static_cast<int32>(Type)), Index);

		FName Base;
		FString Variant;
		SplitPartName(PartName, Base, Variant);

		// ⚠️ 解析不到名字时用下标兜底自成一款 —— 不能整件丢掉
		if (Base.IsNone())
		{
			Base = FName(*FString::Printf(TEXT("#%d"), Index));
		}

		int32* Slot = BaseToIndex.Find(Base);
		if (!Slot)
		{
			Slot = &BaseToIndex.Add(Base, Out.Num());
			FPartBase& Added = Out.AddDefaulted_GetRef();
			Added.Base = Base;
		}

		Out[*Slot].Variants.Add(Index);
		Out[*Slot].VariantNames.Add(Variant);
	}

	return Out;
}


void SXWCharacterMakerPanel::RefreshPartGrid()
{
	if (!PartGrid.IsValid()) { return; }
	PartGrid->ClearChildren();

	// 换一批缩略图：旧的放掉让 GC 回收 —— 426 张全留着正是软引用要避免的
	LoadedThumbnails.Reset();
	ThumbnailBrushes.Reset();

	// 切分类就收起配色条 —— 否则会留着上一个分类那一款的配色
	ExpandedBase = NAME_None;

	RefreshTintStrip();
	RefreshVariantStrip();

	if (!Character || !Character->PartsTable) { return; }

	bool bAnyToggleable = false;
	int32 Added = 0;

	for (EXWCM2DPartsType Type : TypesOf(CurrentCategory))
	{
		const FXWCM2DPartCategoryRow* Row = nullptr;
		Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWMaker Grid"),
			[Type, &Row](const FName&, const FXWCM2DPartCategoryRow& R)
			{
				if (R.Type == Type) { Row = &R; }
			});
		if (!Row) { continue; }

		bAnyToggleable |= Row->bCanToggle;

		// --- 一格一个**基础款**，不是一格一件 ---
		for (const FPartBase& Base : BasesOf(Type))
		{
			if (Base.Variants.Num() == 0) { continue; }

			AddBaseCell(Row, Type, Base, Added);
		}
	}

	// --- 一个**空白的分类**比什么都不显示更让人困惑 ---
	//
	//   肤色就是这种情况：这套美术的 Skin **没有任何部件图**
	//      （`XWCM2DTypes.h`：「Skin 是 0 —— 皮肤不换图，只换色」）。
	//   空白的话看上去像没做完，而实际上是**没有东西可显示**。两者得分得开。
	if (Added == 0)
	{
		PartGrid->AddSlot().Padding(3.0f)
		[
			SNew(SBox).WidthOverride(StripWidth - 60.0f)
			[
				SNew(STextBlock)
				.Text(CurrentCategory == EXWCM2DUICategory::Skin
					? XWText::Get(TEXT("CharacterMaker.SkinNoParts"))
					: XWText::Get(TEXT("CharacterMaker.CatNoParts")))
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::PaperDim)
				.AutoWrapText(true)
			]
		];
	}

	if (bAnyToggleable)
	{
		PartGrid->AddSlot().Padding(3.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.Unequip")))
			.MinWidth(ThumbSize)
			.OnClicked_Lambda([this]() { OnUnequipClicked(); })
		];
	}
}


/** 网格里的一格：一个基础款的缩略图（没有就写序号），右下角标配色数 */
void SXWCharacterMakerPanel::AddBaseCell(const FXWCM2DPartCategoryRow* Row, EXWCM2DPartsType Type, const FPartBase& Base, int32& Added)
{
	const int32 First = Base.Variants[0];

	// 缩略图与部件同下标；Arrow 那一类在源包里缩略图是坏的，
	//    没有就只显示序号。
	UTexture2D* Thumb = Row->Thumbnails.IsValidIndex(First)
		? Row->Thumbnails[First].LoadSynchronous() : nullptr;

	TSharedPtr<FSlateBrush> Brush;
	if (Thumb)
	{
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Thumb);
		Brush->ImageSize = FVector2D(ThumbSize, ThumbSize);
		LoadedThumbnails.Add(Thumb);
		ThumbnailBrushes.Add(Brush);
	}

	const FName CapturedBase = Base.Base;
	const int32 VariantCount = Base.Variants.Num();

	++Added;
	PartGrid->AddSlot().Padding(3.0f)
	[
		SNew(SButton)
		.OnClicked(this, &SXWCharacterMakerPanel::OnBaseClicked, Type, CapturedBase)
		.ContentPadding(2.0f)
		.ToolTipText(VariantCount > 1
			? FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.BaseTip")),
				TEXT("Base"), FText::FromName(CapturedBase),
				TEXT("Count"), FText::AsNumber(VariantCount))
			: FText::FromName(CapturedBase))
		[
			SNew(SOverlay)

			+ SOverlay::Slot()
			[
				Brush.IsValid()
				? StaticCastSharedRef<SWidget>(
					SNew(SImage).Image(Brush.Get())
					.DesiredSizeOverride(FVector2D(ThumbSize, ThumbSize)))
				: StaticCastSharedRef<SWidget>(
					SNew(SBox).WidthOverride(ThumbSize).HeightOverride(ThumbSize)
					[
						SNew(STextBlock).Text(FText::AsNumber(First))
					])
			]

			// --- 右下角标一个配色数 ---
			//
			//   不标的话，**"这件还有三个颜色"这件事完全不可见** ——
			//      玩家看到的是一格图，不会想到点下去下面会展开一排。
			+ SOverlay::Slot()
			.HAlign(HAlign_Right).VAlign(VAlign_Bottom)
			[
				SNew(STextBlock)
				.Visibility(VariantCount > 1
					? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				.Text(FText::AsNumber(VariantCount))
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::GoldHi)
			]
		]
	];
}


// ---------------------------------------------------------------------------
// 配色条 —— 点中一款之后展开
// ---------------------------------------------------------------------------

FReply SXWCharacterMakerPanel::OnBaseClicked(EXWCM2DPartsType Type, FName Base)
{
	ExpandedType = Type;
	ExpandedBase = Base;

	// 点基础款就**先换上它的第一个配色** —— 只展开不换的话，
	//    单配色的款（三成左右）要点两下才穿得上，而那两下看起来是一样的。
	for (const FPartBase& Candidate : BasesOf(Type))
	{
		if (Candidate.Base == Base && Candidate.Variants.Num() > 0)
		{
			OnPartClicked(Type, Candidate.Variants[0]);
			break;
		}
	}

	RefreshVariantStrip();
	return FReply::Handled();
}


void SXWCharacterMakerPanel::RefreshVariantStrip()
{
	if (!VariantHost.IsValid()) { return; }

	VariantThumbnails.Reset();
	VariantBrushes.Reset();

	if (ExpandedBase.IsNone() || !Character || !Character->PartsTable)
	{
		VariantHost->SetContent(SNullWidget::NullWidget);
		VariantHost->SetVisibility(EVisibility::Collapsed);
		return;
	}

	const FPartBase* Found = nullptr;
	const TArray<FPartBase> Bases = BasesOf(ExpandedType);
	for (const FPartBase& Candidate : Bases)
	{
		if (Candidate.Base == ExpandedBase) { Found = &Candidate; break; }
	}

	// 只有一个配色就不用展开 —— 一排里只躺一格，纯占地方
	if (!Found || Found->Variants.Num() <= 1)
	{
		VariantHost->SetContent(SNullWidget::NullWidget);
		VariantHost->SetVisibility(EVisibility::Collapsed);
		return;
	}

	const FXWCM2DPartCategoryRow* Row = nullptr;
	Character->PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWMaker Variants"),
		[this, &Row](const FName&, const FXWCM2DPartCategoryRow& R)
		{
			if (R.Type == ExpandedType) { Row = &R; }
		});

	TSharedRef<SWrapBox> Strip = SNew(SWrapBox).UseAllottedSize(true);

	for (int32 Slot = 0; Slot < Found->Variants.Num(); ++Slot)
	{
		const int32 PartIndex = Found->Variants[Slot];

		UTexture2D* Thumb = (Row && Row->Thumbnails.IsValidIndex(PartIndex))
			? Row->Thumbnails[PartIndex].LoadSynchronous() : nullptr;

		TSharedPtr<FSlateBrush> Brush;
		if (Thumb)
		{
			Brush = MakeShared<FSlateBrush>();
			Brush->SetResourceObject(Thumb);
			Brush->ImageSize = FVector2D(ThumbSize, ThumbSize);
			VariantThumbnails.Add(Thumb);
			VariantBrushes.Add(Brush);
		}

		const FString& VariantName = Found->VariantNames[Slot];

		Strip->AddSlot().Padding(3.0f)
		[
			SNew(SButton)
			.OnClicked(this, &SXWCharacterMakerPanel::OnPartClicked, ExpandedType, PartIndex)
			.ContentPadding(2.0f)
			.ToolTipText(FText::FromString(VariantName))
			[
				Brush.IsValid()
				? StaticCastSharedRef<SWidget>(
					SNew(SImage).Image(Brush.Get())
					.DesiredSizeOverride(FVector2D(ThumbSize, ThumbSize)))
				: StaticCastSharedRef<SWidget>(
					SNew(STextBlock).Text(FText::FromString(VariantName)))
			]
		];
	}

	VariantHost->SetVisibility(EVisibility::Visible);
	VariantHost->SetContent(
		SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.VariantsOf")),
				TEXT("Base"), FText::FromName(ExpandedBase)))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::GoldDim)
		]

		+ SVerticalBox::Slot().AutoHeight()
		[
			Strip
		]);
}


// ---------------------------------------------------------------------------
// 染色条 —— 与"配色"是两套机制
// ---------------------------------------------------------------------------

bool SXWCharacterMakerPanel::TintTargetOf(EXWCM2DUICategory Category, EAppearanceColor& Out)
{
	switch (Category)
	{
	case EXWCM2DUICategory::Skin:  Out = EAppearanceColor::Skin;  return true;
	case EXWCM2DUICategory::Hair:  Out = EAppearanceColor::Hair;  return true;

	// --- 瞳色**停用** ---
	//
	//   20 个瞳孔预设本来就各自带颜色，再叠一层染色是多的；
	//      源包里 Eye 的 `canChangeColor` 本来就是 0。
	//   除了这里返回 false，`BuildColorTargets` 也不出瞳色 ——
	//      ⚠️ 只藏界面不断链路的话，存档里还会躺着一个不起作用的瞳色。
	case EXWCM2DUICategory::Eye:
	//
	// --- 须色**不单独给** ---
	//
	//   它跟着发色走（`RollColors` 与 `OnTintClicked` 两处同一条规则）。
	//      给它独立控件的话，玩家改完会发现头发也变了 ——
	//      那看着像 bug，而实际上是规则。
	case EXWCM2DUICategory::Beard:
	default:                                                      return false;
	}
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildTintStrip()
{
	return SAssignNew(TintHost, SBox).Visibility(EVisibility::Collapsed);
}


void SXWCharacterMakerPanel::RefreshTintStrip()
{
	if (!TintHost.IsValid()) { return; }

	EAppearanceColor Target = EAppearanceColor::Skin;
	if (!TintTargetOf(CurrentCategory, Target))
	{
		TintHost->SetContent(SNullWidget::NullWidget);
		TintHost->SetVisibility(EVisibility::Collapsed);
		return;
	}

	// 色板**从 `XWCore` 读** —— ⚠️ 界面自己再列一张就是两份数，
	//    而两份对不上的表现是"随机生成的人和我手调的不是一个色系"。
	const TArrayView<const FColor> Palette = XWAppearance::GetColorPalette(Target);

	// 空表 = 这个目标已停用 —— 别画一排点了没反应的色块
	if (Palette.Num() == 0)
	{
		TintHost->SetContent(SNullWidget::NullWidget);
		TintHost->SetVisibility(EVisibility::Collapsed);
		return;
	}

	TSharedRef<SWrapBox> Strip = SNew(SWrapBox).UseAllottedSize(true);

	for (const FColor& Color : Palette)
	{
		const FColor Captured = Color;

		Strip->AddSlot().Padding(3.0f)
		[
			SNew(SButton)
			.ContentPadding(2.0f)
			.OnClicked(this, &SXWCharacterMakerPanel::OnTintClicked, Target, Captured)
			[
				SNew(SBox).WidthOverride(28.0f).HeightOverride(28.0f)
				[
					SNew(SImage)
					.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
					.ColorAndOpacity(FLinearColor(Captured))
				]
			]
		];
	}

	// --- 发色再给一个**完整色轮** ---
	//
	//   只给发色 —— 肤色"颜色有限"，给色轮会放出
	//      荧光绿皮肤请回来；而头发染成什么色都说得过去。
	//
	//   色块**不撤**：它们是随机生成用的那张表，点一下就中，
	//      比开色轮快；色轮是"这几个都不够"时的出口。
	if (Target == EAppearanceColor::Hair)
	{
		Strip->AddSlot().Padding(3.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("CharacterMaker.MoreColors")))
			.FontSize(EXWFontSize::Caption)
			.MinWidth(46.0f)
			.OnClicked_Lambda([this]() { OnOpenColorWheel(EAppearanceColor::Hair); })
		];
	}

	TintHost->SetVisibility(EVisibility::Visible);
	TintHost->SetContent(
		SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.TintOf")),
				TEXT("Target"), FText::FromString(GetAppearanceColorName(Target))))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::GoldDim)
		]

		+ SVerticalBox::Slot().AutoHeight()
		[
			Strip
		]);
}


FReply SXWCharacterMakerPanel::OnOpenColorWheel(EAppearanceColor Target)
{
	FColorPickerArgs Args;

	// ⚠️ **不要模态、不要另开一个操作系统窗口** ——
	//    这是游戏内界面，弹出一个独立 OS 窗口在全屏下会直接看不见。
	//    `bOpenAsMenu` 让它作为菜单浮在本窗口里。
	Args.bIsModal = false;
	Args.bOpenAsMenu = true;
	Args.ParentWidget = SharedThis(this);

	// 不要 alpha —— ⚠️ 精灵的 alpha 是动画在用的（淡入淡出），
	//    让玩家调它会把角色调成半透明。
	Args.bUseAlpha = false;

	// 实时预览：拖动时角色就跟着变 —— 只在松手时刷新的话，
	//    玩家得反复试才知道自己调到哪儿了。
	Args.bOnlyRefreshOnMouseUp = false;
	Args.bOnlyRefreshOnOk = false;

	Args.InitialColor = FLinearColor(WorkingAppearance.Colors[static_cast<int32>(Target)]);
	Args.OnColorCommitted = FOnLinearColorValueChanged::CreateSP(
		this, &SXWCharacterMakerPanel::OnWheelColorChanged, Target);

	OpenColorPicker(Args);
	return FReply::Handled();
}


void SXWCharacterMakerPanel::OnWheelColorChanged(FLinearColor NewColor, EAppearanceColor Target)
{
	// 复用同一条路 —— 须色跟随发色那条规则只该写一遍
	OnTintClicked(Target, NewColor.ToFColor(/*bSRGB=*/true));
}


FReply SXWCharacterMakerPanel::OnTintClicked(EAppearanceColor Target, FColor Color)
{
	WorkingAppearance.Colors[static_cast<int32>(Target)] = Color;

	// 须色跟着发色走 —— ⚠️ 与 `XWAppearance::RollColors` 同一条规则。
	//    不跟的话，手调完发色会得到一个黑发金胡子的人，
	//       而随机生成**永远不会**生出那种组合，两条路就对不上了。
	if (Target == EAppearanceColor::Hair)
	{
		WorkingAppearance.Colors[static_cast<int32>(EAppearanceColor::Beard)] = Color;
	}

	PushAppearanceToCharacter();
	return FReply::Handled();
}


FReply SXWCharacterMakerPanel::OnPartClicked(EXWCM2DPartsType Type, int32 Index)
{
	if (!Character) { return FReply::Handled(); }

	// 先改 3D，⚠️ 再把名字抄回 `WorkingAppearance` ——
	//    保存时存的是**名字**（`XWCore` 读得懂的那份），不是下标。
	Character->EquipFromGroup(CurrentCategory, Type, Index);

	const FName PartName = XWCM2DAppearance::FindPartName(
		Character->PartsTable, static_cast<EAppearanceSlot>(static_cast<int32>(Type)), Index);

	if (PartName.IsNone())
	{
		// ⚠️ 解析不到就**出声** —— 静默的话这件装备存不进去，
		//    而画面上看着明明穿上了。
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Maker] Part name not resolved (slot %d index %d); it will be lost on save."),
			static_cast<int32>(Type), Index);
	}

	// ⚠️ 同组的其他槽要清掉 —— `EquipFromGroup` 在 3D 上已经这么做了，
	//    这里要让数据跟上，否则存下来会是"同时拿着剑和斧"。
	for (EXWCM2DPartsType Other : TypesOf(CurrentCategory))
	{
		WorkingAppearance.Set(static_cast<EAppearanceSlot>(static_cast<int32>(Other)), NAME_None);
	}
	WorkingAppearance.Set(static_cast<EAppearanceSlot>(static_cast<int32>(Type)), PartName);

	return FReply::Handled();
}


FReply SXWCharacterMakerPanel::OnUnequipClicked()
{
	if (!Character) { return FReply::Handled(); }

	for (EXWCM2DPartsType Type : TypesOf(CurrentCategory))
	{
		Character->UnequipPart(Type);
		WorkingAppearance.Set(static_cast<EAppearanceSlot>(static_cast<int32>(Type)), NAME_None);
	}
	return FReply::Handled();
}


void SXWCharacterMakerPanel::PushAppearanceToCharacter()
{
	if (!Character) { return; }

	const int32 Unresolved =
		XWCM2DAppearance::ApplyToCharacter(Character, WorkingAppearance);

	if (Unresolved > 0)
	{
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Maker] %d parts not resolved; are the catalog and the asset table out of sync?"),
			Unresolved);
	}
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildAppearancePage()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight()
		[
			BuildCategoryBar()
		]

		// --- 染色条（肤 / 发 / 瞳 / 须才有）---
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			BuildTintStrip()
		]

		// --- 部件网格：一格一个**基础款** ---
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(PartGrid, SWrapBox)
				.UseAllottedSize(true)
			]
		]

		// --- 配色条：点中一款之后在**底部固定**展开 ---
		//
		//   放在滚动区里面的话，点中靠上的那一款之后
		//      展开的配色条会被挤到看不见的地方，而玩家不知道要往下滚。
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SAssignNew(VariantHost, SBox)
			.Visibility(EVisibility::Collapsed)
		];
}


// ---------------------------------------------------------------------------
// 保存
// ---------------------------------------------------------------------------

TSharedRef<SWidget> SXWCharacterMakerPanel::BuildSaveBar()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SAssignNew(SaveNameBox, SEditableTextBox)
				.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(
					FXWStyle::EditableTextBox))
				.HintText(XWText::Get(TEXT("CharacterMaker.SaveHint")))
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("CharacterMaker.Save")))
				.Kind(EXWButtonKind::Primary)
				.MinWidth(100.0f)
				.OnClicked_Lambda([this]() { OnSaveClicked(); })
			]
		]

		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				if (!SaveMessage.IsEmpty()) { return SaveMessage; }
				return FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.SavedCount")),
					TEXT("Count"), FText::AsNumber(XWAuthoredCharacterIO::Count()));
			})
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		];
}


FReply SXWCharacterMakerPanel::OnSaveClicked()
{
	FString Name = SaveNameBox.IsValid() ? SaveNameBox->GetText().ToString() : FString();
	Name.TrimStartAndEndInline();

	// 没填就用角色自己的名字 —— 比弹一个"请输入名字"少一步
	if (Name.IsEmpty()) { Name = Working.Name; }

	// 读回来的人名字显示成了当前语言；没改名就存回原来那条，不另起一条
	if (!LoadedName.IsEmpty() && Name == XWNames::Localize(LoadedName)) { Name = LoadedName; }

	if (Name.IsEmpty())
	{
		SaveMessage = XWText::Get(TEXT("CharacterMaker.SaveNoName"));
		return FReply::Handled();
	}

	// 存的是**出生参数 + 外观**，不是一个 `FPerson` ——
	//    见 `FAuthoredCharacter` 的注释：运行时字段对一个还没出生的人没有意义。
	const FAuthoredCharacter Entry =
		FAuthoredCharacter::FromPerson(Working, WorkingAppearance, Name);

	FString Error;
	const bool bOk = XWAuthoredCharacterIO::SaveOne(Entry, Error);

	// 作者预设管线（写 RawAssets + 跑 Python 导 DataTable）也调一下 ——
	//    它只存换装下标，留着是为了不打断已有的资产流程。
	if (bOk && OnSave.IsBound())
	{
		FString Ignored;
		OnSave.Execute(Name, Ignored);
	}

	SaveMessage = bOk
		? FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.SaveOk")), TEXT("Name"), FText::FromString(XWNames::Localize(Name)))
		: FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.SaveFail")), TEXT("Error"), FText::FromString(Error));

	return FReply::Handled();
}


void SXWCharacterMakerPanel::RefreshSavedList()
{
	Saved = XWAuthoredCharacterIO::LoadAll();
}


void SXWCharacterMakerPanel::LoadSaved(int32 Index)
{
	if (!Saved.IsValidIndex(Index)) { return; }

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	// 读回来是**造一个人**，不是把一个 `FPerson` 反序列化回来 ——
	//    出生固定项由 `ToPerson` 补齐，与滚出来的人同一套约定。
	Working = Saved[Index].ToPerson(Template.AttributeBase, Template.MortalMovement);
	WorkingAppearance = Saved[Index].Appearance;

	PushAppearanceToCharacter();

	LoadedName = Saved[Index].Name;
	if (SaveNameBox.IsValid())
	{
		SaveNameBox->SetText(FText::FromString(Working.Name));   // ToPerson 已换成当前语言
	}

	SaveMessage = FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.Loaded")),
		TEXT("Name"), FText::FromString(Working.Name));

	// 读回来之后**切到自由设定** —— 否则回到数值页会看到随机生成的列表，
	//    而那一批跟刚读回来的人毫无关系。
	Mode = EMode::Freehand;
	ShowPage(EPage::Stats);
}


void SXWCharacterMakerPanel::DeleteSaved(int32 Index)
{
	if (!Saved.IsValidIndex(Index)) { return; }

	FString Error;
	if (!XWAuthoredCharacterIO::DeleteOne(Saved[Index].Id, Error))
	{
		SaveMessage = FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.DelFail")),
			TEXT("Error"), FText::FromString(Error));
		return;
	}

	ShowPage(EPage::Saved);
}


TSharedRef<SWidget> SXWCharacterMakerPanel::BuildSavedPage()
{
	if (Saved.Num() == 0)
	{
		return SNew(STextBlock)
			.Text(XWText::Get(TEXT("CharacterMaker.NoSaved")))
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true);
	}

	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	for (int32 Index = 0; Index < Saved.Num(); ++Index)
	{
		const FAuthoredCharacter& C = Saved[Index];
		const float Pct = Template.ReasonCapacity.GetPercentile(C.ReasonCapacity);

		const int32 Captured = Index;
		List->AddSlot().AutoHeight().Padding(0.0f, 3.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SXWButton)
				.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.SavedRow")),
					TEXT("Name"), FText::FromString(XWNames::Localize(C.Name)),
					TEXT("Gender"), FText::FromString(GetGenderName(C.Gender)),
					TEXT("Age"), FText::AsNumber(C.Age),
					TEXT("Reason"), FText::AsNumber(FMath::RoundToInt(C.ReasonCapacity)),
					TEXT("Percent"), FText::AsNumber(FMath::FloorToInt(Pct * 100.0f))))
				.Kind(EXWButtonKind::ListItem)
				.FontSize(EXWFontSize::Caption)
				.HAlign(HAlign_Left)
				.OnClicked_Lambda([this, Captured]() { LoadSaved(Captured); })
			]

			+ SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("CharacterMaker.Delete")))
				.MinWidth(44.0f)
				.FontSize(EXWFontSize::Caption)
				.OnClicked_Lambda([this, Captured]() { DeleteSaved(Captured); })
			]
		];
	}

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FormatNamed(XWText::Get(TEXT("CharacterMaker.SavedHint")),
				TEXT("Path"), FText::FromString(XWAuthoredCharacterIO::GetFilePath())))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		]

		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0.0f, 12.0f, 0.0f, 0.0f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[ List ]
		];
}


void SXWCharacterMakerPanel::AddReferencedObjects(FReferenceCollector& Collector)
{
	// ⚠️ 缩略图必须保住引用 —— 否则会被 GC 掉、笔刷变空白
	Collector.AddReferencedObjects(LoadedThumbnails);
}


FReply SXWCharacterMakerPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// 作答中：1~5 选一档，回车下一题，退格上一题，Esc 只取消作答、不退出工坊
	if (Page == EPage::Personality && IsQuizActive())
	{
		const FKey Key = InKeyEvent.GetKey();
		static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		static const FKey Pads[] = { EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour, EKeys::NumPadFive };
		for (int32 I = 0; I < 5; ++I)
		{
			if (Key == Digits[I] || Key == Pads[I]) { AnswerQuiz(I); return FReply::Handled(); }
		}
		if (Key == EKeys::Enter) { StepQuiz(1); return FReply::Handled(); }
		if (Key == EKeys::BackSpace) { StepQuiz(-1); return FReply::Handled(); }
		if (Key == EKeys::Escape) { CancelQuiz(); return FReply::Handled(); }
	}

	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnBack.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

