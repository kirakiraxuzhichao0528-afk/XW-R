// Copyright Epic Games, Inc. All Rights Reserved.

#include "SWorldDebugPanel.h"

#include "AI/Utility.h"
#include "AI/Strategy.h"
#include "World/Chronicle.h"
#include "Engine/Texture2D.h"
#include "MapGen/MapGenerator.h"
#include "Render/HexRaster.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SComboBox.h"
#include "AI/Labor.h"
#include "Entity/UnitQuery.h"
#include "World/CityBorders.h"
#include "Framework/Application/SlateApplication.h"
#include "Progress/BoostDetector.h"
#include "Progress/PolicyContent.h"
#include "Progress/PolicySystem.h"
#include "World/Gathering.h"
#include "World/ImprovementTypes.h"
#include "World/ImprovePlanner.h"
#include "World/Improving.h"
#include "World/Clamor.h"
#include "World/DivinityLedger.h"
#include "World/OuterGods.h"
#include "World/Loyalty.h"
#include "World/PathwayTraining.h"
#include "World/ResourceTypes.h"
#include "World/TileAppeal.h"
#include "World/TradeRoutes.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "World/DistrictAdjacency.h"
#include "World/DivinityOverflow.h"
#include "World/ProductionQueue.h"
#include "World/TilePalette.h"

#define LOCTEXT_NAMESPACE "XWWorldDebug"

const FName SWorldDebugPanel::TabId(TEXT("XWWorldDebugPanel"));

namespace
{
	/** 背景色。与光栅化器的缝隙色一致 */
	const FColor GapColor(15, 15, 20, 255);

	/** 按文明编号取一个稳定的标识色 */
	FColor GetCivilizationColor(FCivilizationHandle Handle)
	{
		const uint32 Hash = static_cast<uint32>(Handle.Index + 1) * 2654435761u;
		return FColor(
			static_cast<uint8>(110 + (Hash & 0x7F)),
			static_cast<uint8>(110 + ((Hash >> 8) & 0x7F)),
			static_cast<uint8>(110 + ((Hash >> 16) & 0x7F)),
			255);
	}

	/**
	 * 可点击的图片。
	 *
	 * SImage 本身不接收鼠标事件，所以派生一个覆写 OnMouseButtonDown。
	 * 图片按原始尺寸摆放（外面套固定大小的 SBox），
	 * 于是控件局部坐标 == 图片像素坐标，点击换算不用做缩放。
	 */
	class SClickableImage : public SImage
	{
	public:
		DECLARE_DELEGATE_TwoParams(FOnPixelClicked, float, float);
		FOnPixelClicked OnPixelClicked;

		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry,
			const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				const FVector2D Local =
					MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
				OnPixelClicked.ExecuteIfBound(
					static_cast<float>(Local.X), static_cast<float>(Local.Y));
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
	};
}

// ---------------------------------------------------------------------------

void SWorldDebugPanel::Construct(const FArguments& InArgs)
{
	MapBrush = MakeShared<FSlateBrush>();

	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f)
		[
			MakeToolbar()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SSeparator)
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox).WidthOverride(270.0f)
				.Visibility_Lambda([this]()
				{
					return bShowUnitColumn ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					MakePeoplePanel()
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SSeparator).Orientation(Orient_Vertical)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox).WidthOverride(380.0f)
				.Visibility_Lambda([this]()
				{
					return bShowCityColumn ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					MakeCityColumn()
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SSeparator).Orientation(Orient_Vertical)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox).WidthOverride(430.0f)
				.Visibility_Lambda([this]()
				{
					return bShowObserverColumn ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					MakeCityPanel()
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SSeparator).Orientation(Orient_Vertical)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				MakeMapPanel()
			]
		]
	];

	RegenerateWorld();
}

TSharedRef<SWidget> SWorldDebugPanel::MakeToolbar()
{
	return SNew(SHorizontalBox)

		// --- 子界面开关 ---
		//
		// 用户 2026-09-10：「除了主观测面板，其他都做成可以点开关闭的子界面比较好」。
		// 地图与中间的观测页常驻，这两栏可以收起来给地图腾地方。
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(12.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.Text_Lambda([this]()
			{
				return FText::FromString(bShowUnitColumn
					? TEXT("单位栏 开") : TEXT("单位栏 关"));
			})
			.OnClicked_Lambda([this]()
			{
				bShowUnitColumn = !bShowUnitColumn;
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.Text_Lambda([this]()
			{
				return FText::FromString(bShowCityColumn
					? TEXT("城市栏 开") : TEXT("城市栏 关"));
			})
			.OnClicked_Lambda([this]()
			{
				bShowCityColumn = !bShowCityColumn;
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.Text_Lambda([this]()
			{
				return FText::FromString(bShowObserverColumn
					? TEXT("观测栏 开") : TEXT("观测栏 关"));
			})
			.OnClicked_Lambda([this]()
			{
				bShowObserverColumn = !bShowObserverColumn;
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(STextBlock).Text(LOCTEXT("SeedLabel", "种子"))
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 10.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(110.0f)
			[
				SNew(SSpinBox<int32>)
				.MinValue(0).MaxValue(1000000)
				.Value_Lambda([this]() { return Seed; })
				.OnValueChanged_Lambda([this](int32 NewValue) { Seed = NewValue; })
			]
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("NewWorld", "新建世界"))
			.OnClicked_Lambda([this]()
			{
				RegenerateWorld();
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 14.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("AdvanceTurn", "推进回合"))
			.OnClicked_Lambda([this]()
			{
				AdvanceTurn();
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("FoundCity", "建城"))
			.ToolTipText(LOCTEXT("FoundCityTip",
				"把选中者所属文明的三个人聚到他脚下一起建城。调试便利，真正的建城要靠走过去。"))
			.IsEnabled_Lambda([this]()
			{
				return World.GetEntities().FindPerson(SelectedPerson) != nullptr;
			})
			.OnClicked_Lambda([this]()
			{
				FoundCityFromPanel();
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SBox).WidthOverride(70.0f)
			[
				SNew(SSpinBox<float>)
				.MinValue(0.5f).MaxValue(40.0f)
				.Value_Lambda([this]() { return InjectAmount; })
				.OnValueChanged_Lambda([this](float NewValue) { InjectAmount = NewValue; })
			]
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 14.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("InjectDivinity", "灌神性"))
			.ToolTipText(LOCTEXT("InjectTip",
				"往选中的人身上灌一口神性。神性的真实来源要到 M6 才有 —— 在那之前这是让失控系统跑起来的唯一入口。"))
			.IsEnabled_Lambda([this]()
			{
				return World.GetEntities().FindPerson(SelectedPerson) != nullptr;
			})
			.OnClicked_Lambda([this]()
			{
				InjectDivinity();
				return FReply::Handled();
			})
		]

		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SAssignNew(StatusText, STextBlock)
		];
}

TSharedRef<SWidget> SWorldDebugPanel::MakePeoplePanel()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 6.0f, 6.0f, 2.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("PeopleTitle", "单位（点选后点地图移动，Shift 点地图看寻路）"))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(4.0f)
		[
			SAssignNew(PeopleListView, SListView<TSharedPtr<FPersonRow>>)
			.ListItemsSource(&PeopleRows)
			.OnGenerateRow_Lambda(
				[](TSharedPtr<FPersonRow> Row,
					const TSharedRef<STableViewBase>& OwnerTable)
				{
					return SNew(STableRow<TSharedPtr<FPersonRow>>, OwnerTable)
						[
							SNew(STextBlock).Text(FText::FromString(Row->Display))
						];
				})
			.OnSelectionChanged_Lambda(
				[this](TSharedPtr<FPersonRow> Row, ESelectInfo::Type)
				{
					SelectedPerson = Row.IsValid() ? Row->Handle : FPersonHandle();
					RefreshStatus();
					RefreshCityView();
				})
		]

		// --- 单位指令 ---
		//
		// 用户 2026-09-10：「面板上的单位页签怎么给这些单位下指令？」
		// 指令原先散在中间那一栏的工具栏里，离选中的人很远。
		// 这里只接**已有的接口**，不发明新的游戏行为。
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f, 2.0f)
		[
			SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f))

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("UnitLeaveCity", "出城"))
				.ToolTipText(LOCTEXT("UnitLeaveCityTip",
					"把选中的市民放到城市中心格上。走的是 AI 派人出去的同一条路："
					"先解除劳力占用，再 RemoveCitizen，再 PlacePersonAt。"))
				.IsEnabled_Lambda([this]() { return CanSelectedLeaveCity(); })
				.OnClicked(this, &SWorldDebugPanel::OnUnitLeaveCityClicked)
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("UnitEnterCity", "进城"))
				.ToolTipText(LOCTEXT("UnitEnterCityTip",
					"把选中的人并入脚下那座城。脚下没有自家城市时不可用。"))
				.IsEnabled_Lambda([this]() { return CanSelectedEnterCity(); })
				.OnClicked(this, &SWorldDebugPanel::OnUnitEnterCityClicked)
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("UnitWalkPreview", "走向预览目标"))
				.ToolTipText(LOCTEXT("UnitWalkPreviewTip",
					"按当前移动力朝 Shift 点出来的目标走一段。"
					"移动力不够就走到哪算哪，下回合再点一次。"))
				.IsEnabled_Lambda([this]()
				{
					return PathPreviewGoal != INDEX_NONE && SelectedPerson.IsSet();
				})
				.OnClicked(this, &SWorldDebugPanel::OnUnitWalkPreviewClicked)
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("UnitClearPreview", "清除预览"))
				.IsEnabled_Lambda([this]() { return PathPreviewGoal != INDEX_NONE; })
				.OnClicked_Lambda([this]()
				{
					PathPreviewGoal = INDEX_NONE;
					RefreshCityView();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text_Lambda([this]()
				{
					return FText::FromString(bShowUnitDetail
						? TEXT("收起详情") : TEXT("展开详情"));
				})
				.ToolTipText(LOCTEXT("UnitDetailTip",
					"在中间那一栏的「单位」页展开选中单位的全部属性。"))
				.OnClicked_Lambda([this]()
				{
					bShowUnitDetail = !bShowUnitDetail;
					CurrentPage = EDebugPage::Units;
					RefreshCityView();
					return FReply::Handled();
				})
			]
		];
}


// ---------------------------------------------------------------------------
// 单位指令
//
// 全部只调已有的接口，不新增规则。
// 出城 / 进城走的正是 AI 派人出去、收人回来的同一条路 ——
// 面板另开一条后门的话，两边行为会慢慢分岔，而那种分岔不报错。
// ---------------------------------------------------------------------------

bool SWorldDebugPanel::CanSelectedLeaveCity() const
{
	if (!World.IsValid() || !SelectedPerson.IsSet()) { return false; }

	const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
	if (!Person || Person->IsOnMap()) { return false; }

	return World.GetCities().GetCityOf(SelectedPerson).IsSet();
}

bool SWorldDebugPanel::CanSelectedEnterCity() const
{
	if (!World.IsValid() || !SelectedPerson.IsSet()) { return false; }

	const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
	if (!Person || !Person->IsOnMap()) { return false; }

	// 脚下得有一座自家的城
	const FCityHandle City = World.GetCities().GetTileOwner(Person->TileIndex);
	if (!City.IsSet()) { return false; }

	const FCity* CityData = World.GetCities().Find(City);
	return CityData && CityData->Civilization == Person->Civilization;
}

FReply SWorldDebugPanel::OnUnitLeaveCityClicked()
{
	if (!CanSelectedLeaveCity())
	{
		LastActionMessage = TEXT("这个人不在城里");
		RefreshCityView();
		return FReply::Handled();
	}

	const FCityHandle City = World.GetCities().GetCityOf(SelectedPerson);
	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		return FReply::Handled();
	}

	const int32 Where = CityData->CenterTile;

	// 先解除劳力占用 —— 不解的话账本里会留一条指向已出城的人的悬空占用。
	// 只解真正登记过的：GetHolding 会给在城里的市民合成一条 "Citizen"，
	// 那一条并不在账本里，不能拿去 Release。
	if (const FLaborHolding* Held = World.GetLaborLedger().Find(SelectedPerson))
	{
		XWLabor::Release(World, SelectedPerson, Held->Holder);
	}

	if (!World.GetCities().RemoveCitizen(City, SelectedPerson))
	{
		LastActionMessage = TEXT("从城里摘不下来");
		RefreshCityView();
		return FReply::Handled();
	}

	if (!World.PlacePersonAt(SelectedPerson, Where))
	{
		// 放不下就放回去 —— 与 AI 派人失败时的处理一致
		World.GetCities().AddCitizen(City, SelectedPerson, World.GetEntities());
		LastActionMessage = TEXT("城市中心格站不下了（同格最多 3 人）");
	}
	else
	{
		LastActionMessage = TEXT("已出城，站在城市中心格上");
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
	return FReply::Handled();
}

FReply SWorldDebugPanel::OnUnitEnterCityClicked()
{
	if (!CanSelectedEnterCity())
	{
		LastActionMessage = TEXT("脚下没有自家的城");
		RefreshCityView();
		return FReply::Handled();
	}

	const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
	const FCityHandle City = World.GetCities().GetTileOwner(Person->TileIndex);

	// 先记下格子 —— AddCitizen 会把 TileIndex 置成 INDEX_NONE，
	// 之后再去读就拿不到他原来站在哪了。
	const int32 FromTile = Person->TileIndex;
	const FCivilizationHandle Civ = Person->Civilization;

	if (World.GetCities().AddCitizen(City, SelectedPerson, World.GetEntities()))
	{
		// AddCitizen 会把 State 置回 InCity、TileIndex 置 INDEX_NONE，
		// 但占位索引要单独摘 —— 否则那一格上会永远留着一个看不见的人。
		World.GetOccupancyMutable().OnPersonRemoved(SelectedPerson, FromTile);

		// 人进城了，视野跟着缩 —— 不刷的话他站过的地方会一直是「可见」
		World.RefreshKnowledge(Civ);
		LastActionMessage = TEXT("已进城");
	}
	else
	{
		LastActionMessage = TEXT("进城失败");
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
	return FReply::Handled();
}

FReply SWorldDebugPanel::OnUnitWalkPreviewClicked()
{
	if (PathPreviewGoal == INDEX_NONE || !SelectedPerson.IsSet())
	{
		return FReply::Handled();
	}

	// 就是普通移动，受移动力约束。预览是「能走到哪」，这个按钮是「真的走」。
	const bool bMoved = World.MovePersonTo(SelectedPerson, PathPreviewGoal);

	const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
	if (Person && Person->TileIndex == PathPreviewGoal)
	{
		LastActionMessage = TEXT("已走到预览目标");
		PathPreviewGoal = INDEX_NONE;
	}
	else
	{
		LastActionMessage = bMoved
			? TEXT("移动力用完了，停在半路。下回合再点一次")
			: TEXT("走不动（重伤、无路可达、或目标站不下）");
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
	return FReply::Handled();
}


// ---------------------------------------------------------------------------
// 城市视图
// ---------------------------------------------------------------------------


// ---------------------------------------------------------------------------
// 城市栏
//
// 与单位栏并列的独立窗口：城市选择 + 该城详情 + 城市相关按钮。
//
// ⚠️⚠️ 搬过来的同时解决了一个更要紧的问题：这些按钮原先全调 GetSelectedCity()，
//    永远作用于注册表里的第一座城，而面板上没有任何地方说明那是哪一座 ——
//    你以为在验第二座城，实际改的是第一座，且不报错。
// ---------------------------------------------------------------------------

FCityHandle SWorldDebugPanel::GetSelectedCity() const
{
	// 选中的那座还在就用它；被摧毁或还没选时退回第一座
	if (SelectedCity.IsSet() && World.GetCities().Find(SelectedCity))
	{
		return SelectedCity;
	}

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	return All.Num() > 0 ? All[0] : FCityHandle();
}

FReply SWorldDebugPanel::OnCycleCityClicked()
{
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);   // 注册表槽位序 —— 确定性
	if (All.Num() == 0)
	{
		return FReply::Handled();
	}

	const int32 Current = All.IndexOfByKey(GetSelectedCity());
	SelectedCity = All[(Current + 1) % All.Num()];

	RefreshCityView();
	RefreshMapTexture();
	return FReply::Handled();
}

TSharedRef<SWidget> SWorldDebugPanel::MakeCityColumn()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 6.0f, 6.0f, 2.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				// 当前作用于哪一座城 —— 十二个按钮全都作用于它
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					const FCity* City = World.GetCities().Find(GetSelectedCity());
					if (!City)
					{
						return FText::FromString(TEXT("城市（还没有城）"));
					}

					TArray<FCityHandle> All;
					World.GetCities().GetAllCities(All);
					return FText::FromString(FString::Printf(
						TEXT("城市 %d/%d：%s"),
						All.IndexOfByKey(GetSelectedCity()) + 1, All.Num(),
						*City->Name));
				})
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("CycleCity", "下一座"))
				.ToolTipText(LOCTEXT("CycleCityTip",
					"切换这一栏作用于哪座城。下面所有按钮都作用于选中的那一座。"))
				.OnClicked(this, &SWorldDebugPanel::OnCycleCityClicked)
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 4.0f)
		[
			MakeButtonGroupTabs(true)
		]
		// --- 排队：划区域 / 盖楼 ---
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 4.0f)
		[
			SNew(SWrapBox)
			// 只在这一组被点开时显示 —— 25 个按钮全平铺会把面板堆满
			.Visibility_Lambda([this]()
			{
				return CurrentButtonGroup == EButtonGroup::Queue
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f))

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("GroupQueue", "排队"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuildCampus", "学院"))
				.ToolTipText(LOCTEXT("BuildCampusTip",
					"排一个学院进生产队列。⚠️ 要先研出「书写」。"))
				.OnClicked_Lambda([this]()
				{
					QueueDistrict(EDistrictType::Campus, EBuildTrack::Normal);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuildHolySite", "圣地"))
				.ToolTipText(LOCTEXT("BuildHolySiteTip",
					"信仰的唯一入口。⚠️ 要先研出科技树的「占星术」——"
					"挂在神学树上会形成「圣地←神学树←信仰←圣地」的死锁。"))
				.OnClicked_Lambda([this]()
				{
					QueueDistrict(EDistrictType::HolySite, EBuildTrack::Normal);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuildLibrary", "图书馆"))
				.ToolTipText(LOCTEXT("BuildLibraryTip",
					"盖在学院上。没有学院时会报「不能建在这种区域上」。"))
				.OnClicked_Lambda([this]()
				{
					QueueBuilding(TEXT("Library"));
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuildCloister", "神性回廊 神迹"))
				.ToolTipText(LOCTEXT("BuildCloisterTip",
					"信仰→神性的转换器兼仓库。只有神迹轨，会占用神性载量。"
					"⚠️ 要先研出神学树的「神迹建造」。"))
				.OnClicked_Lambda([this]()
				{
					QueueDistrict(
						EDistrictType::DivineCloister, EBuildTrack::Miracle);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuildVault", "神性仓库 神迹"))
				.ToolTipText(LOCTEXT("BuildVaultTip",
					"盖在神性回廊上。⚠️ 载量不够时强行建会直接开始外泄。"))
				.OnClicked_Lambda([this]()
				{
					QueueBuilding(TEXT("DivineVault"));
					return FReply::Handled();
				})
			]
		]

		// --- 城市：推进 / 拆 / 破坏 ---
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 4.0f)
		[
			SNew(SWrapBox)
			// 只在这一组被点开时显示 —— 25 个按钮全平铺会把面板堆满
			.Visibility_Lambda([this]()
			{
				return CurrentButtonGroup == EButtonGroup::City
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f))

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("GroupCity", "城市"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("RushProduction", "推进生产"))
				.ToolTipText(LOCTEXT("RushProductionTip",
					"灌一大笔生产力把队首推完。"
					"⚠️ 走的是和每回合结算完全相同的路径，不是白送一栋楼。"))
				.OnClicked_Lambda([this]()
				{
					RushProduction();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("BuyTile", "购地"))
				.ToolTipText(LOCTEXT("BuyTileTip",
					"用金币买下三环内评分最高、且与本城领土相邻的一格（M2.6）。"
					"走的是与文明6 一致的规则：越远越贵、随时代涨价。"
					"AI 不买地，这是唯一的手动入口。"))
				.OnClicked(this, &SWorldDebugPanel::OnBuyTileClicked)
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("Specialist", "专家上岗/撤岗"))
				.ToolTipText(LOCTEXT("SpecialistTip",
					"把一个闲着的市民派进区域当专家，再点一次撤下来。"
					"⭐ 专家位来自建筑，光有区域是 0 个位；每种专家最多 3 个。"
					"⚠️ 只有特色区域（神赠予的那个）的专家岗才培养途径。"))
				.OnClicked_Lambda([this]()
				{
					ToggleSpecialist();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("Demolish", "拆掉区域"))
				.ToolTipText(LOCTEXT("DemolishTip",
					"拆掉最后建的那个区域，腾一个区域名额出来。"
					"⚠️ 区域名额是 ceil(人口/3)，名额满了就什么都排不进去。"))
				.OnClicked_Lambda([this]()
				{
					DemolishLastDistrict();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("ClearAppeasement", "拿掉安抚物"))
				.ToolTipText(LOCTEXT("ClearAppeasementTip",
					"载量归零 —— 用来看已建的神迹设施怎么溢出、外泄、失效。"))
				.OnClicked_Lambda([this]()
				{
					ClearAppeasementsFromPanel();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				// ⭐ AI 自动建造的开关（2026-09-01 用户定：面板里默认关）
				SNew(SCheckBox)
				.IsChecked_Lambda([this]()
				{
					return bAutoBuild ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
				{
					bAutoBuild = (NewState == ECheckBoxState::Checked);
					World.bAIBuildPlanning = bAutoBuild;
					LastActionMessage = bAutoBuild
						? TEXT("AI 自动建造：开 —— 它会自己抢区域名额")
						: TEXT("AI 自动建造：关 —— 名额留给你手动排");
					RefreshCityView();
				})
				.ToolTipText(LOCTEXT("AutoBuildTip",
					"AI 会自己往生产队列里下单（M3.7）。"
					"⚠️ 面板里默认**关**：开着的话它会把区域名额抢光，"
					"你研出占星术想手动建圣地时就没位置了。"))
				[
					SNew(STextBlock).Text(LOCTEXT("AutoBuild", "AI 自动建造"))
				]
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(6.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(CityDetailText, STextBlock)
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SWidget> SWorldDebugPanel::MakeCityPanel()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("CityHeader", "世界观测台"))
		]

		// ⭐⭐ 页签（M6.8）—— ⚠️ 中间这一栏以前是一大坨，滚半天才看得完
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 4.0f)
		[
			MakePageTabs()
		]

		// 指令组切换 —— 25 个按钮不再全部平铺
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 4.0f)
		[
			MakeButtonGroupTabs(false)
		]


		// ⚠️ 用 SWrapBox 而不是 SHorizontalBox。
		//    横排不换行的话，十来个按钮的最小宽度会把 430px 的城市栏顶开，
		//    右边的地图跟着被挤掉 —— 2026-09-01 用户在验收时反馈的。
		//
		// ⭐ 顺带按用途分成三组，每组一个前缀标签。
		//    十个按钮平铺在一起时，哪个属于哪条链根本看不出来。

		// --- 进步：三棵树 / 政策卡 / 衰落 ---
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 6.0f)
		[
			// ⭐ 进步系统的手动驱动（M4.6）——
			//    三棵树推得很慢，光按回合看不到任何变化。
			SNew(SWrapBox)
			// 只在这一组被点开时显示 —— 25 个按钮全平铺会把面板堆满
			.Visibility_Lambda([this]()
			{
				return CurrentButtonGroup == EButtonGroup::Progress
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f))

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("GroupProgress", "推进"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("RushTech", "科技"))
				.ToolTipText(LOCTEXT("RushTechTip",
					"把当前科技项一次研完。⚠️ 走的是和每回合相同的 InvestFuel。"))
				.OnClicked_Lambda([this]()
				{
					RushResearch(EProgressTree::Technology);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("RushCivic", "市政"))
				.ToolTipText(LOCTEXT("RushCivicTip",
					"文化是市政树唯一的燃料。政体与插槽都从这棵树上来。"))
				.OnClicked_Lambda([this]()
				{
					RushResearch(EProgressTree::Civic);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("RushTheology", "神学"))
				.ToolTipText(LOCTEXT("RushTheologyTip",
					"⚠️ 整棵树要先由市政的「神秘主义」解锁，"
					"而且烧的是国库里的信仰。"))
				.OnClicked_Lambda([this]()
				{
					RushResearch(EProgressTree::Theology);
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("CycleCard", "换一张卡"))
				.ToolTipText(LOCTEXT("CycleCardTip",
					"把第一个插着卡的槽换成下一张可用的卡。"
					"⚠️ 会真的扣钱/扣信仰，扣不起时报出具体原因。"))
				.OnClicked_Lambda([this]()
				{
					CycleFirstPolicyCard();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("Decline", "制造衰落"))
				.ToolTipText(LOCTEXT("DeclineTip2",
					"剥夺神学树最后一个已研节点 —— 看时代倒退、神迹轨被锁。"))
				.OnClicked_Lambda([this]()
				{
					InflictDecline();
					return FReply::Handled();
				})
			]
		]

		// --- ⭐ M5：采集 / 改良 / 商路 / 坚定度 ---
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f, 0.0f, 6.0f, 6.0f)
		[
			SNew(SWrapBox)
			// 只在这一组被点开时显示 —— 25 个按钮全平铺会把面板堆满
			.Visibility_Lambda([this]()
			{
				return CurrentButtonGroup == EButtonGroup::Realm
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f))

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("GroupM5", "M5"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("Gather", "采集"))
				.ToolTipText(LOCTEXT("GatherTip",
					"让**选中的人**在脚下采一件安抚物。"
					"⚠️ 要站在采集点上、文明要研出市政的「手工业」、地块不在冷却中。"
					"⭐ 采到的东西凝固的理性会当场从犹格池里扣掉。"))
				.OnClicked_Lambda([this]()
				{
					GatherFromPanel();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("ClearFeature", "砍伐 / 排干"))
				.ToolTipText(LOCTEXT("ClearFeatureTip",
					"让**选中的人**清掉脚下的森林 / 雨林 / 沼泽。"
					"⚠️ 三者各要一个科技：采矿 / 青铜铸造 / 灌溉。"
					"⭐ 清掉会给**最近的自家城**一笔一次性产出，且**越晚砍给得越多**。"))
				.OnClicked_Lambda([this]()
				{
					ClearFeatureFromPanel();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("Improve", "开工改良"))
				.ToolTipText(LOCTEXT("ImproveTip",
					"让**选中的人**在脚下开工建改良设施（系统自己挑建哪种）。"
					"⚠️ 人走开就停，但进度留在地块上。"))
				.OnClicked_Lambda([this]()
				{
					ImproveFromPanel();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("OpenTrade", "开商路"))
				.ToolTipText(LOCTEXT("OpenTradeTip",
					"从第一座城派一个商队出去（优先国际路线）。"
					"⚠️ 会真的从城里抽走一个人，而且他在城外可能死。"))
				.OnClicked_Lambda([this]()
				{
					OpenTradeRouteFromPanel();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("PressLoyalty", "压坚定度"))
				.ToolTipText(LOCTEXT("PressLoyaltyTip",
					"直接把坚定度压低 20 —— 用来看叛离/崩解。"
					"⭐ 真正压垮一座城要靠疯狂/匮乏/煽动慢慢来，那才是玩家的主干道。"))
				.OnClicked_Lambda([this]()
				{
					PressLoyaltyFromPanel();
					return FReply::Handled();
				})
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(6.0f, 0.0f, 6.0f, 6.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(CityText, STextBlock)
				.AutoWrapText(true)
			]
		];
}


/**
 * ⭐ 页签那一排（M6.8）。
 *
 * ⚠️ 当前页那个按钮要**看得出来是按下去的** —— ⭐ 否则翻了页也不知道在哪一页。
 */
TSharedRef<SWidget> SWorldDebugPanel::MakePageTabs()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

	for (int32 Index = 0; Index < (int32)EDebugPage::Num; ++Index)
	{
		const EDebugPage Page = (EDebugPage)Index;

		Row->AddSlot()
			.AutoWidth()
			.Padding(1.0f, 0.0f)
			[
				SNew(SButton)
				.Text_Lambda([this, Page]()
				{
					// ⭐ 当前页加个记号 —— ⚠️ 光靠颜色在这个面板里看不清
					return FText::FromString(FString::Printf(
						TEXT("%s%s"),
						CurrentPage == Page ? TEXT("> ") : TEXT("  "),
						GetPageName(Page)));
				})
				.OnClicked_Lambda([this, Page]()
				{
					CurrentPage = Page;
					RefreshCityView();
					return FReply::Handled();
				})
			];
	}

	return Row;
}

void SWorldDebugPanel::RefreshCityView()
{
	if (!CityText.IsValid())
	{
		return;
	}


	TArray<FString> Lines;

	// ⭐ 上一次操作的结果 —— 面板上"点了没反应"是最难受的
	if (!LastActionMessage.IsEmpty())
	{
		Lines.Add(FString::Printf(TEXT("> %s"), *LastActionMessage));
		Lines.Add(TEXT(""));
	}

	// --- ⭐⭐ 分页（M6.8）——
	//
	//   ⚠️ 在此之前这里是**一大坨**：犹格池 + 响动 + 外泄 + 进步 + M5 +
	//      每一座城的全部细节，⭐ 全塞进同一个 `Lines`。
	//   ⭐ 现在按页取数：⚠️ **只动"怎么摆"，不动"算什么"**。
	Lines.Add(FString::Printf(TEXT("== %s =="), GetPageName(CurrentPage)));
	Lines.Add(TEXT(""));

	switch (CurrentPage)
	{
	case EDebugPage::World:    AppendWorldLines(Lines);      break;
	case EDebugPage::Pantheon: AppendPantheonLines(Lines);   break;
	case EDebugPage::Cities:   AppendCityLines(Lines);       break;
	case EDebugPage::Progress: AppendProgressLines(Lines);   break;
	case EDebugPage::Realm:    AppendM5Lines(Lines);         break;
	case EDebugPage::Battlefield: AppendBattlefieldLines(Lines); break;
	case EDebugPage::Decisions: AppendDecisionLines(Lines);   break;
	case EDebugPage::Chronicle: AppendChronicleLines(Lines); break;
	case EDebugPage::Units:    AppendUnitLines(Lines);       break;
	default: break;
	}

	CityText->SetText(FText::FromString(FString::Join(Lines, TEXT("\n"))));

	// 城市栏是独立窗口，内容单独刷 —— 它只显示**选中的那一座城**，
	// 而观测栏的页是全局视图。
	if (CityDetailText.IsValid())
	{
		TArray<FString> CityLines;
		AppendCityLines(CityLines);
		CityDetailText->SetText(
			FText::FromString(FString::Join(CityLines, TEXT("\n"))));
	}
}


const TCHAR* SWorldDebugPanel::GetButtonGroupName(EButtonGroup Group)
{
	switch (Group)
	{
	case EButtonGroup::Queue:    return TEXT("排队");
	case EButtonGroup::City:     return TEXT("城市");
	case EButtonGroup::Progress: return TEXT("推进");
	case EButtonGroup::Realm:    return TEXT("疆域");
	default:                     return TEXT("？");
	}
}

TSharedRef<SWidget> SWorldDebugPanel::MakeButtonGroupTabs(bool bCityGroups)
{
	// 一排组名按钮：点哪组展开哪组，再点一次收起。默认全收。
	TSharedRef<SWrapBox> Row = SNew(SWrapBox)
		.UseAllottedSize(true)
		.InnerSlotPadding(FVector2D(4.0f, 4.0f));

	Row->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("CommandLabel", "指令"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];

	// 城市栏只列城市相关的两组，观测栏列另外两组 ——
	// 按钮跟着它作用的对象走，不再堆在同一处。
	const EButtonGroup CityOnes[] = { EButtonGroup::Queue, EButtonGroup::City };
	const EButtonGroup OtherOnes[] = { EButtonGroup::Progress, EButtonGroup::Realm };

	for (const EButtonGroup Group : bCityGroups
		? TArrayView<const EButtonGroup>(CityOnes)
		: TArrayView<const EButtonGroup>(OtherOnes))
	{

		Row->AddSlot()
			[
				SNew(SButton)
				.Text_Lambda([this, Group]()
				{
					return FText::FromString(FString::Printf(
						TEXT("%s%s"),
						CurrentButtonGroup == Group ? TEXT("> ") : TEXT("  "),
						GetButtonGroupName(Group)));
				})
				.OnClicked_Lambda([this, Group]()
				{
					// 再点一次收起 —— 不然点开就没法关掉
					CurrentButtonGroup =
						(CurrentButtonGroup == Group) ? EButtonGroup::None : Group;
					return FReply::Handled();
				})
			];
	}

	return Row;
}

const TCHAR* SWorldDebugPanel::GetPageName(EDebugPage Page)
{
	switch (Page)
	{
	case EDebugPage::World:    return TEXT("世界");
	case EDebugPage::Pantheon: return TEXT("神谱");
	case EDebugPage::Cities:   return TEXT("城市");
	case EDebugPage::Progress: return TEXT("进步");
	case EDebugPage::Realm:    return TEXT("疆域");
	case EDebugPage::Battlefield: return TEXT("战场");
	case EDebugPage::Decisions: return TEXT("决策");
	case EDebugPage::Chronicle: return TEXT("编年史");
	case EDebugPage::Units:    return TEXT("单位");
	default:                   return TEXT("？");
	}
}

void SWorldDebugPanel::AppendWorldLines(TArray<FString>& Lines) const
{
	// --- ⭐ 犹格的理性池：全局压力表 ---------------------------------
	// --- ⭐⭐ 响动 —— 本作最核心的原创机制（L1-4，M6.4）---
	//
	//   ⚠️⚠️ **来源分解必须列出来。** L1-4 的原话是
	//      「玩家能看出**是谁在吵醒祂**，从而有针对性地介入」——
	//      ⭐ 没有分解，响动就只是一个**没法应对**的数字：
	//         玩家知道自己要死了，却不知道该拦谁。
	{
		const FClamor& Clamor = World.Clamor;
		const FClamorParams& Params = World.ClamorParams;

		Lines.Add(FString::Printf(
			TEXT("【响动】%.1f / %.1f（%s）  地板 %.1f  峰值 %.1f%s"),
			Clamor.GetLevel(), Params.Threshold,
			GetThresholdBandName(Clamor.Level.GetBand()),
			Clamor.GetFloor(Params), Clamor.PeakLevel,
			Clamor.Level.IsOver()
				? *FString::Printf(TEXT("   已越界 %d/%d 回合"),
					Clamor.SustainedTurns, Params.SustainedTurnsToSignal)
				: TEXT("")));

		if (Clamor.bAwakeningSignal)
		{
			// ⏳ 只发信号，不做事（2026-09-04 用户定）——
			//    ⚠️ 外神降临 M6.6，阿撒托斯苏醒是结局 M12
			Lines.Add(TEXT("      **苏醒信号已发出**（谁来接是 M6.6 / M12）"));
		}

		// ⭐ 是谁在吵
		FString Who;
		for (int32 Index = 0; Index < (int32)EClamorSource::Num; ++Index)
		{
			const EClamorSource Source = (EClamorSource)Index;
			const float Value = Clamor.BySource[Index];

			// ⚠️ 读 0 的来源**也列出来**，并标"还没接" ——
			//    ⭐ 摆在面板上的 0 是"还没接"，不摆就是"没人记得有这回事"。
			Who += FString::Printf(TEXT("%s %.1f%s   "),
				GetClamorSourceName(Source), Value,
				IsClamorSourceLive(Source) ? TEXT("") : TEXT("未接"));
		}
		Lines.Add(FString::Printf(TEXT("      %s"), *Who));

		// ⚠️ 玩家最容易误解的一点，写在这儿
		Lines.Add(TEXT("      水位由**当前世界的存量**决定（神迹/神/失控者）——"
			"⭐ 等是等不降的，得真去拆神迹、救失控者"));
	}

	{
		const FReasonPool& Pool = World.GetReasonPool();
		Lines.Add(FString::Printf(
			TEXT("【犹格】剩余理性 %.1f / %.1f（已被占用 %.2f%%）"),
			Pool.GetAvailable(), Pool.GetTotalReason(),
			Pool.GetDrainedRatio() * 100.0f));

		// 守恒随时可查 —— 它是这套系统的立身之本，出问题要第一时间看得见
		Lines.Add(FString::Printf(TEXT("      守恒误差 %.5f（容差 %.4f）"),
			Pool.AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items),
			Pool.GetConservationTolerance()));
	}

	// --- 上一回合的外泄总账 -------------------------------------------
	{
		const FDivinityTurnReport& Report = World.GetLastLeakReport();
		if (Report.LeakCount > 0 || Report.GetTotalNewRogues() > 0
			|| Report.Suppression.RogueCount > 0)
		{
			Lines.Add(TEXT(""));
			Lines.Add(FString::Printf(
				TEXT("【上回合外泄】%d 次 共 %.1f｜被接住 %.1f｜散逸 %.1f｜安抚物吸收 %.1f"),
				Report.LeakCount, Report.TotalLeaked, Report.TotalDelivered,
				Report.TotalDissipated, Report.TotalAbsorbedByAppeasement));
			Lines.Add(FString::Printf(
				TEXT("      新失控：慢性 %d 人 / 连锁 %d 人｜恢复 %d 人｜烧掉理性 %.1f"),
				Report.RogueByStrain.Num(), Report.RogueByChain.Num(),
				Report.Suppression.Recovered.Num(), Report.TotalReasonBurned));

			if (Report.Suppression.UnappeasedInTerritory > 0)
			{
				Lines.Add(FString::Printf(
					TEXT("      领土内有 %d 个失控者没分到安抚物"),
					Report.Suppression.UnappeasedInTerritory));
			}
		}
	}

}


/**
 * ⭐⭐ 神谱页（M6.8-2）—— M6 做的东西终于有地方看了。
 *
 * ⚠️ 在此之前，M6 的成果（神的清醒度、屏障、犹格之力、外神逼近、神性账本）
 *    **一个都没有出现在面板上** —— ⭐ 只能靠读测试日志。
 */
void SWorldDebugPanel::AppendPantheonLines(TArray<FString>& Lines) const
{
	// --- ⭐⭐ 犹格的屏障（M6.6-R）---
	{
		const FYogBarrier& Barrier = World.YogBarrier;
		Lines.Add(FString::Printf(
			TEXT("【屏障】%s%s   兜底时代：%s"),
			Barrier.bActive ? TEXT("立着（新手保护期）") : TEXT("已撤去"),
			Barrier.bLifted
				? *FString::Printf(TEXT("（第 %d 回合撤的）"), Barrier.LiftedTurn)
				: TEXT(""),
			GetEraName(Barrier.FallbackEra)));

		if (Barrier.bActive)
		{
			Lines.Add(TEXT("      到达的外神一律被挡在天上，不走交涉"));
		}
	}

	// --- ⭐⭐ 犹格之力：整局九次的总账（M6.6-R）---
	{
		const FYogPower& Power = World.YogPower;
		Lines.Add(FString::Printf(
			TEXT("【犹格之力】已用 %d / %d   这是**一本总账**，不只驱逐在扣"),
			Power.Used, Power.MaxUses));
	}

	// --- ⭐⭐ 神性账本（M6.7）---
	{
		const FDivinityAudit Audit = XWDivinityLedger::Audit(World);
		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(TEXT("【神性账本】%s"), *Audit.ToString()));

		// ⚠️ 这个数应当恒为 0 —— ⭐ 不是 0 就说明有一条路在凭空造神性
		if (Audit.Created > 0.0f)
		{
			Lines.Add(FString::Printf(
				TEXT("      **凭空造出 %.1f** —— 神迹的神性闸门漏了"),
				Audit.Created));
		}
	}

	Lines.Add(TEXT(""));

	// --- ⭐⭐ 神列表 ---
	//
	//   ⚠️ 「在哪儿」与「清醒到什么程度」是**两个维度**（M6.6）——
	//      ⭐ 所以两栏都要列，别只显示一个"状态"。
	{
		int32 Beyond = 0;
		int32 Star = 0;
		int32 Elders = 0;

		TArray<FString> Rows;

		World.GetGods().ForEachGod(
			[&](FGodHandle Handle, const FGod& God)
			{
				// ⚠️ 原先还有一栏「行走于大地」，2026-09-19 随化身删除
				switch (God.Presence)
				{
				case EGodPresence::Beyond:  ++Beyond; break;
				default:                    ++Star;   break;
				}
				if (God.State == EGodState::Elder) { ++Elders; }

				// ⏳ 场外那一大批只汇总，不逐个列 —— ⚠️ 十几行没人看
				if (God.Presence == EGodPresence::Beyond) { return; }

				FString Believer = TEXT("无主");
				if (const FCivilization* Civ =
					World.GetEntities().FindCivilization(God.BelieverCivilization))
				{
					Believer = Civ->Name;
				}

				Rows.Add(FString::Printf(
					TEXT("  %-10s %s／%s  途径 %-12s  信徒 %-16s  "
						 "神性 %7.1f  理性 %6.1f  清醒 %.2f（档 %d·%s）"),
					*God.Name,
					GetGodStateName(God.State), GetGodPresenceName(God.Presence),
					*God.Pathway.ToString(), *Believer,
					God.Divinity, God.Reason,
					God.GetLucidity(), God.GetLucidityTier(),
					GetGodSpeechName(GetGodSpeechForTier(God.GetLucidityTier()))));
			});

		Lines.Add(FString::Printf(
			TEXT("【神】共 %d 位：古神 %d｜寄居天空 %d｜场外 %d"),
			World.GetGods().Num(), Elders, Star, Beyond));
		Lines.Append(Rows);
	}

	Lines.Add(TEXT(""));

	// --- ⭐ 外神逼近（M6.6）---
	//
	//   ⚠️ 星图距离**就是**"还有多久到"（M6.1 钉过：别造第二套距离）。
	{
		struct FComing { FString Name; float Distance; };
		TArray<FComing> Coming;

		World.GetGods().ForEachGod(
			[&Coming](FGodHandle, const FGod& God)
			{
				if (God.Presence == EGodPresence::Beyond && God.IsAlive())
				{
					Coming.Add({ God.Name, God.GetPantheonDistance() });
				}
			});

		// ⭐ 最近的排前面 —— ⚠️ 面板上最要紧的是"下一个是谁"
		Coming.Sort([](const FComing& A, const FComing& B)
			{ return A.Distance < B.Distance; });

		Lines.Add(FString::Printf(TEXT("【外神逼近】%d 位在路上（到达线 %.0f）"),
			Coming.Num(), World.OuterGodParams.ArrivalDistance));

		const int32 Show = FMath::Min(5, Coming.Num());
		for (int32 Index = 0; Index < Show; ++Index)
		{
			Lines.Add(FString::Printf(TEXT("  %s  距离 %.1f%s"),
				*Coming[Index].Name, Coming[Index].Distance,
				Index == 0 ? TEXT("   下一个") : TEXT("")));
		}
		if (Coming.Num() > Show)
		{
			Lines.Add(FString::Printf(TEXT("  …还有 %d 位"), Coming.Num() - Show));
		}
	}

	// --- ⭐ 散落在地图上的神性（M6.7）---
	{
		const float Scattered = XWDivinityLedger::GetTotalScattered(World);
		if (Scattered > 0.0f)
		{
			Lines.Add(TEXT(""));
			Lines.Add(FString::Printf(
				TEXT("【散落的神性】%d 格共 %.1f —— "
					 "⚠️ 站上去的人会吸它，接不住就会疯"),
				World.ScatteredDivinity.Num(), Scattered));
		}
	}

	// --- ⭐ 序列名额（L5-1）---
	{
		int32 Saints = 0;
		int32 Angels = 0;
		int32 Kings = 0;

		World.GetEntities().ForEachPerson(
			[&](FPersonHandle, const FPerson& Person)
			{
				switch (Person.Rank)
				{
				case ESequenceRank::Saint:     ++Saints; break;
				case ESequenceRank::Angel:     ++Angels; break;
				case ESequenceRank::AngelKing: ++Kings;  break;
				default: break;
				}
			});

		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(
			TEXT("【序列】圣者 %d｜天使 %d｜天使之王 %d（全球上限 %d = 在场活着的神）"),
			Saints, Angels, Kings, World.GetGods().CountLivingGods()));

		if (Kings == 0)
		{
			// ⚠️ 一个读 0 的数摆在面板上，比它不存在要好
			Lines.Add(TEXT("      一位天使之王都没有 —— "
				"⭐ 它要先有古神分化出特质（M6.5）"));
		}
	}
}

void SWorldDebugPanel::AppendCityLines(TArray<FString>& Lines) const
{
	// --- 各城市 ---------------------------------------------------------
	TArray<FCityHandle> AllCities;
	World.GetCities().GetAllCities(AllCities);

	if (AllCities.Num() == 0)
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("（还没有城市。选中一个人，按「建城」——"));
		Lines.Add(TEXT("  会把他所属文明的三个人聚到他脚下一起建城）"));
	}

	for (FCityHandle CityHandle : AllCities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		const FYields Yields = World.ComputeCityYields(CityHandle);
		const FHexOffset Offset = World.GetGrid().ToOffset(City->CenterTile);

		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(TEXT("━━ %s （%d,%d）"),
			*City->Name, Offset.Col, Offset.Row));

		// 人口与住房 —— 住房是硬上限，顶到就不长了，必须一眼看见
		const int32 Population = City->GetPopulation();
		Lines.Add(FString::Printf(
			TEXT("   人口 %d / 住房 %.0f%s   存粮 %.1f / %.1f"),
			Population, City->Housing,
			Population >= FMath::FloorToInt(City->Housing)
				? TEXT("  已到上限") : TEXT(""),
			City->FoodStockpile,
			XWCityGrowth::GetFoodRequiredForNextPop(Population, World.GrowthParams)));

		// 食物收支 —— 净值为负是最容易被忽视的死法
		{
			const float Produced = Yields.Get(EYieldType::Food);
			const float Consumed = Population * World.GrowthParams.FoodPerCitizen;
			Lines.Add(FString::Printf(
				TEXT("   食物 产 %.1f − 耗 %.1f = %+.1f%s"),
				Produced, Consumed, Produced - Consumed,
				(Produced - Consumed) < 0.0f ? TEXT("  在饿死") : TEXT("")));
		}

		Lines.Add(FString::Printf(
			TEXT("   产出 %s"), *Yields.ToString()));
		Lines.Add(FString::Printf(
			TEXT("   领土 %d 格   安抚物 %d 件"),
			City->OwnedTiles.Num(), XWItems::CountStoredIn(World, CityHandle)));

		// --- 边界扩张（M2.6）与罢工（M2.7）-------------------------------
		//
		// 这两条是同日新加的机制。面板上看不见的话就没法人工验收 ——
		// 今天已经栽过一次：认知系统每回合照常刷新，而 AI 一次都没读过它。
		{
			const float CultureCost = XWBorders::GetCultureCost(World, CityHandle);
			const int32 NextTile = XWBorders::FindNextCultureTile(World, CityHandle);

			FString NextWhere = TEXT("无处可扩");
			if (NextTile != INDEX_NONE)
			{
				const FHexOffset At = World.GetGrid().ToOffset(NextTile);
				NextWhere = FString::Printf(TEXT("(%d,%d)"), At.Col, At.Row);
			}

			Lines.Add(FString::Printf(
				TEXT("   文化 %.1f / %.1f  →  下一格 %s   已由文化取得 %d 格"),
				City->CultureStockpile, CultureCost, *NextWhere,
				City->CultureTilesGained));

			// 购地：只报价，不自动买。AI 不买地（用户 2026-09-10 定）
			const int32 BuyTile = XWBorders::FindBestPurchasableTile(World, CityHandle);
			if (BuyTile != INDEX_NONE)
			{
				const FHexOffset At = World.GetGrid().ToOffset(BuyTile);
				const float Price = XWBorders::GetTileGoldCost(World, CityHandle, BuyTile);

				float Gold = 0.0f;
				if (const FCivilization* Owner =
					World.GetEntities().FindCivilization(City->Civilization))
				{
					Gold = Owner->GetTreasury(EYieldType::Gold);
				}

				Lines.Add(FString::Printf(
					TEXT("   可购 (%d,%d) 价 %.0f 金   国库 %.0f%s"),
					At.Col, At.Row, Price, Gold,
					Gold >= Price ? TEXT("") : TEXT("  钱不够")));
			}

			// 罢工：只在真的有人罢工时才占一行
			int32 Striking = 0;
			for (FPersonHandle Citizen : City->Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(Citizen);
				if (Person && Person->bOnStrike) { ++Striking; }
			}
			if (Striking > 0)
			{
				Lines.Add(FString::Printf(
					TEXT("   缺粮罢工 %d 人（不工作也不吃粮，粮食回正后序列高的先复工）"),
					Striking));
			}
		}

		// --- ⭐ 神性水位（系统 A）---------------------------------------
		{
			const FCityDivinityStatus Status = XWDivinityOverflow::GetStatus(
				CityHandle, World.GetCities(), World.GetDistricts(), &World);

			// ⚠️ 两条水位线都要标出来：溢出模型里"有没有过线"才是关键，
			//    水位本身高不高不重要（没过线一滴都不泄）。
			Lines.Add(FString::Printf(
				TEXT("   神性存量 %.0f / %.0f%s      神性载量 %.0f / %.0f%s"),
				Status.StoredDivinity, Status.StorageCapacity,
				Status.GetStorageOverflow() > 0.0f
					? *FString::Printf(TEXT("  溢出 %.0f"), Status.GetStorageOverflow())
					: TEXT(""),
				Status.FacilityLoad, Status.LoadCapacity,
				Status.GetLoadOverflow() > 0.0f
					? *FString::Printf(TEXT("  超编 %.0f"), Status.GetLoadOverflow())
					: TEXT("")));
		}

		// --- 生产队列 -----------------------------------------------------
		if (City->ProductionQueue.Num() > 0)
		{
			Lines.Add(TEXT("   ── 生产队列 ──"));
			for (int32 Index = 0; Index < City->ProductionQueue.Num(); ++Index)
			{
				const FProductionItem& Item = City->ProductionQueue[Index];
				Lines.Add(FString::Printf(TEXT("   %d. %s  %.0f/%.0f"),
					Index + 1, *Item.Describe(),
					Item.AccumulatedProduction, Item.ProductionCost));
			}
		}

		// --- ⭐ 区域：相邻加成要能展开看明细 ------------------------------
		{
			TArray<FDistrictHandle> Handles;
			World.GetDistricts().GetDistrictsOf(CityHandle, Handles);

			Lines.Add(FString::Printf(TEXT("   ── 区域 %d / %d ──"),
				World.GetDistricts().GetDistrictCount(CityHandle),
				World.GetDistricts().GetDistrictLimit(
					CityHandle, World.GetCities(), World.DistrictParams)));

			for (FDistrictHandle Handle : Handles)
			{
				const FDistrict* District = World.GetDistricts().Find(Handle);
				if (!District) { continue; }

				const FHexOffset Where = World.GetGrid().ToOffset(District->TileIndex);
				Lines.Add(FString::Printf(TEXT("   · %s%s （%d,%d）%s"),
					GetBuildTrackName(District->Track),
					GetDistrictTypeName(District->Type),
					Where.Col, Where.Row,
					District->IsUniqueDistrict()
						? *FString::Printf(TEXT("  特色·途径 %s"),
							*District->Pathway.ToString())
						: TEXT("")));

				// ⭐⭐ 明细必须能展开 —— 「+3」不够，
				//     要能看到这 3 点从哪来的，否则相邻系统根本没法调。
				TArray<FAdjacencyBreakdownEntry> Breakdown;
				XWAdjacency::Compute(*District, World.GetMap(), World.GetGrid(),
					World.GetDistricts(), &Breakdown);

				if (Breakdown.Num() > 0)
				{
					for (const FAdjacencyBreakdownEntry& Entry : Breakdown)
					{
						Lines.Add(FString::Printf(TEXT("       相邻 %s ×%d → %s +%.1f"),
							GetAdjacencySourceName(Entry.Source), Entry.Count,
							GetYieldName(Entry.Yield), Entry.Amount));
					}
				}

				// 建筑（含失效标记）
				for (const FDistrictBuilding& Building : District->Buildings)
				{
					const FBuildingDef* Def = XWBuilding::Find(Building.Id);
					Lines.Add(FString::Printf(TEXT("       建筑 %s%s"),
						Def ? *Def->DisplayName : *Building.Id.ToString(),
						Building.bActive
							? TEXT("")
							: TEXT("   失效（不产出，照收维护费、照占载量）")));
				}

				// 专家
				for (FPersonHandle Specialist : District->Specialists)
				{
					if (const FPerson* Person = World.GetEntities().FindPerson(Specialist))
					{
						Lines.Add(FString::Printf(TEXT("       专家 %s%s"),
							*Person->Name,
							Person->TrainingPathway.IsNone()
								? TEXT("")
								: *FString::Printf(TEXT("  培养途径 %s"),
									*Person->TrainingPathway.ToString())));
					}
				}
			}
		}

		// --- 市民逐个列出 ---
		Lines.Add(TEXT("   ── 市民 ──"));
		for (FPersonHandle Citizen : City->Citizens)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Citizen);
			if (!Person) { continue; }

			FString Work = TEXT("闲置");
			if (const int32* Tile = City->WorkAssignments.Find(Citizen))
			{
				const FHexOffset WorkOffset = World.GetGrid().ToOffset(*Tile);
				const FYields TileYields =
					FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap().GetTile(*Tile));
				Work = FString::Printf(TEXT("(%d,%d) %s"),
					WorkOffset.Col, WorkOffset.Row, *TileYields.ToString());
			}

			Lines.Add(FString::Printf(TEXT("   · %s  %s"), *Person->Name, *Work));
			Lines.Add(FString::Printf(
				TEXT("     理性 %.1f+%.1f/%.1f  载荷 %.0f%%  压力 %s %.0f%%%s"),
				Person->CurrentReason, Person->BoundReason, Person->ReasonCapacity,
				Person->GetDivinityLoadRatio() * 100.0f,
				GetThresholdBandName(Person->DivinityStrain.GetBand()),
				Person->DivinityStrain.GetRatio() * 100.0f,
				Person->bRogue ? TEXT("   失控中") : TEXT("")));

			// --- ⭐ 途径 / 养成 / 沐浴神恩 / 半疯（M6.3）---
			//
			// ⚠️⚠️ **半疯必须在这里看得见。**
			//    ⏳ 它在 M10 接上 LLM 人格之前**没有任何机械后果** ——
			//    ⭐ 一个既看不见、又没后果的状态，就是个埋雷：
			//       它可能早就判错了，而没有任何东西会告诉你。
			{
				const FName Pathway = World.GetPathwayOf(Citizen);
				const FPathwayDef* Def = XWPantheonContent::FindPathway(Pathway);

				TArray<FPathwaySkill> Known;
				XWPathway::GetKnownSkills(Citizen, World, Known);

				Lines.Add(FString::Printf(
					TEXT("     途径 %s  序列 %s  养成 %.0f/%.0f%s  技能 %d%s"),
					Def ? *Def->DisplayName : TEXT("（无主，没有途径）"),
					GetSequenceRankName(Person->Rank),
					Person->PathwayProgress,
					World.PathwayTrainingParams.GraceThreshold,
					Person->bBathedInGrace ? TEXT("  已沐浴神恩") : TEXT(""),
					Known.Num(),
					Person->bMaddened
						? *FString::Printf(TEXT("   半疯（因 %s）"),
							*Person->MaddenedBy.ToString())
						: TEXT("")));
			}
		}
	}
}

// ---------------------------------------------------------------------------
// 手动驱动
// ---------------------------------------------------------------------------

void SWorldDebugPanel::FoundCityFromPanel()
{
	const FPerson* Selected = World.GetEntities().FindPerson(SelectedPerson);
	if (!Selected || !Selected->IsOnMap())
	{
		return;
	}

	const FCivilizationHandle CivHandle = Selected->Civilization;
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		return;
	}

	// ⚠️ 建城要**三个人站在同一格**（FCityFoundingParams::RequiredFounders）。
	//    面板上手动一个个走过去太折磨，所以这里直接把同文明的另外两个人瞬移过来。
	//    这是调试便利，不是游戏规则 —— 真正的建城要靠移动。
	const int32 Site = Selected->TileIndex;

	int32 Gathered = 1;
	for (FPersonHandle Handle : Civ->People)
	{
		if (Gathered >= World.CityParams.RequiredFounders)
		{
			break;
		}
		if (Handle == SelectedPerson)
		{
			continue;
		}

		const FPerson* Other = World.GetEntities().FindPerson(Handle);
		if (!Other || !Other->IsOnMap())
		{
			continue;
		}

		if (World.PlacePersonAt(Handle, Site))
		{
			++Gathered;
		}
	}

	World.FoundCityAt(Site, CivHandle,
		FString::Printf(TEXT("%s之城"), *Civ->Name));

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}


// ---------------------------------------------------------------------------
// 建区域 / 建建筑 —— ⭐ 都走生产队列
// ---------------------------------------------------------------------------

void SWorldDebugPanel::QueueDistrict(EDistrictType Type, EBuildTrack Track)
{
	const FCityHandle City = GetSelectedCity();
	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	// ⚠️ 挑第一块合法的地。调试便利 ——
	//    真正的选址是玩家在地图上点的，而"哪一格"恰恰是区域系统里
	//    最要紧的决策（相邻加成全看它）。⏳ 等有真 UI 再做点选。
	EDistrictPlacementResult LastReason = EDistrictPlacementResult::InvalidCity;

	for (int32 TileIndex : CityData->OwnedTiles)
	{
		const EDistrictPlacementResult Reason =
			World.CanPlaceDistrict(City, TileIndex, Type, Track);

		if (Reason == EDistrictPlacementResult::Ok)
		{
			const FProductionItem Item =
				XWProduction::MakeDistrictItem(Type, TileIndex, Track);

			const EProductionResult Queued = XWProduction::Enqueue(City, Item,
				World.GetCities(), World.GetDistricts(),
				World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees());

			LastActionMessage = FString::Printf(TEXT("排队：%s%s —— %s"),
				GetBuildTrackName(Track), GetDistrictTypeName(Type),
				GetProductionResultName(Queued));

			RefreshCityView();
			RefreshStatus();
			return;
		}

		// ⭐ 记住"最有信息量"的那个原因。
		//    整城都不行的原因（名额满、已有同种区域）比
		//    "这一格不行"（地形、已被占）更值得报给玩家。
		if (Reason == EDistrictPlacementResult::PopulationTooLow
			|| Reason == EDistrictPlacementResult::CityAlreadyHasThisDistrict
			|| Reason == EDistrictPlacementResult::TrackNotAllowed
			|| Reason == EDistrictPlacementResult::AlreadyHasOnePerCivilization)
		{
			LastReason = Reason;
		}
		else if (LastReason == EDistrictPlacementResult::InvalidCity)
		{
			LastReason = Reason;
		}
	}

	LastActionMessage = FString::Printf(TEXT("建不了 %s%s —— %s"),
		GetBuildTrackName(Track), GetDistrictTypeName(Type),
		GetPlacementResultName(LastReason));

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::QueueBuilding(FName BuildingId)
{
	const FCityHandle City = GetSelectedCity();

	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetDistrictsOf(City, Handles);

	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	const FString Name = Def ? Def->DisplayName : BuildingId.ToString();

	EBuildingPlacementResult LastReason = EBuildingPlacementResult::InvalidDistrict;

	for (FDistrictHandle Handle : Handles)
	{
		const EBuildingPlacementResult Reason =
			World.GetDistricts().CanAddBuilding(Handle, BuildingId);

		if (Reason == EBuildingPlacementResult::Ok)
		{
			const FProductionItem Item =
				XWProduction::MakeBuildingItem(BuildingId, Handle);

			const EProductionResult Queued = XWProduction::Enqueue(City, Item,
				World.GetCities(), World.GetDistricts(),
				World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees());

			LastActionMessage = FString::Printf(TEXT("排队：%s —— %s"),
				*Name, GetProductionResultName(Queued));

			RefreshCityView();
			RefreshStatus();
			return;
		}

		// 缺前置比"没有合适的区域"更有信息量
		if (Reason == EBuildingPlacementResult::MissingPrerequisite
			|| Reason == EBuildingPlacementResult::AlreadyBuilt)
		{
			LastReason = Reason;
		}
		else if (LastReason == EBuildingPlacementResult::InvalidDistrict)
		{
			LastReason = Reason;
		}
	}

	LastActionMessage = FString::Printf(TEXT("建不了 %s —— %s"),
		*Name, GetBuildingResultName(LastReason));

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::RushProduction()
{
	const FCityHandle City = GetSelectedCity();
	if (!World.GetCities().Find(City))
	{
		return;
	}

	// ⚠️ 调试用：直接灌一大笔生产力把队首推完。
	//    ⭐ 它走的是**和每回合结算完全相同**的那条路径（TickProduction），
	//       不是"白送一栋楼" —— 否则队列、前置链、目标失效这些
	//       在面板上就永远走不到。
	const FProductionTickResult Result = XWProduction::TickProduction(City, 500.0f,
		World.GetCities(), World.GetDistricts(),
		World.GetMap(), World.GetGrid(), World.DistrictParams);

	if (Result.CompletedCount > 0)
	{
		LastActionMessage = FString::Printf(TEXT("完成：%s"),
			*FString::Join(Result.CompletedDescriptions, TEXT("、")));
	}
	else if (Result.InvalidatedCount > 0)
	{
		LastActionMessage = TEXT("队首完成时目标已失效，作废（投进去的生产力不退）");
	}
	else
	{
		LastActionMessage = TEXT("队列是空的");
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}

void SWorldDebugPanel::ClearAppeasementsFromPanel()
{
	const FCityHandle City = GetSelectedCity();
	FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		return;
	}

	// ⭐ 拿掉安抚物 = 拿掉神性载量。
	//    用来手动重现「强行建神迹设施」那条路径：
	//    载量归零之后，已建的神迹设施会开始溢出、外泄、失效。
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, City, Stock);
	for (FItemHandle Each : Stock) { XWItems::Destroy(World, Each); }
	LastActionMessage = TEXT("已拿掉全部安抚物 —— 神性载量归零");

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::InjectDivinity()
{
	FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
	if (!Person)
	{
		return;
	}

	// ⭐ 神性的真实来源要到 M4（神的播撒、神迹）才有。
	//    在那之前，这个按钮是**唯一能让系统 B 跑起来的东西** ——
	//    没有它就只能干看着一套永远不会被触发的失控/外泄/连锁系统。
	// ⚠️ 走世界层的封装 —— 它会把 1:1.25 的什一税送到该去的神那里（M6.2-3）。
	//    ⭐ 直接调 XWDivinity::AbsorbDivinity 会把税额丢掉，守恒当场变红。
	float Overflow = 0.0f;
	World.AbsorbDivinityFor(SelectedPerson, InjectAmount, Overflow);

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}
TSharedRef<SWidget> SWorldDebugPanel::MakeMapPanel()
{
	TSharedRef<SClickableImage> Image = SNew(SClickableImage)
		.Image_Lambda([this]() { return MapBrush.Get(); });
	Image->SetVisibility(EVisibility::Visible);
	Image->OnPixelClicked.BindSP(this, &SWorldDebugPanel::OnMapClicked);

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f)
		[
			// ⚠️ 同样用 SWrapBox —— 窄栏位下不换行会把地图挤出去
			SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(6.0f, 4.0f))

			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ViewpointLabel", "视角"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("TruthView", "真实世界"))
				.OnClicked_Lambda([this]()
				{
					bViewingTruth = true;
					RefreshMapTexture();
					RefreshStatus();
					return FReply::Handled();
				})
			]

			+ SWrapBox::Slot()
			[
				SNew(SButton)
				.Text(LOCTEXT("CycleCiv", "下一个文明"))
				.ToolTipText(LOCTEXT("CycleCivTip",
					"看这个文明**以为**的世界：未探索为黑，过时的记忆为暗色"))
				.OnClicked_Lambda([this]()
				{
					TArray<FCivilizationHandle> Civs;
					World.GetEntities().GetAllCivilizations(Civs);
					if (Civs.Num() == 0)
					{
						return FReply::Handled();
					}

					int32 Current = Civs.IndexOfByKey(Viewpoint);
					if (bViewingTruth || Current == INDEX_NONE)
					{
						Current = -1;
					}
					Viewpoint = Civs[(Current + 1) % Civs.Num()];
					bViewingTruth = false;

					RefreshMapTexture();
					RefreshStatus();
					return FReply::Handled();
				})
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(6.0f)
		[
			SNew(SScrollBox)
			.Orientation(Orient_Vertical)
			+ SScrollBox::Slot()
			[
				SNew(SScrollBox)
				.Orientation(Orient_Horizontal)
				+ SScrollBox::Slot()
				[
					// 按原始像素尺寸摆放 —— 于是控件局部坐标 == 图片像素坐标，
					// 点击换算不用做缩放
					SAssignNew(MapBox, SBox)
					[
						Image
					]
				]
			]
		];
}

// ---------------------------------------------------------------------------
// 操作
// ---------------------------------------------------------------------------

void SWorldDebugPanel::RegenerateWorld()
{
	FMapGenParams Params;
	Params.Seed = Seed;
	Params.HexWidth = 48;
	Params.HexHeight = 32;
	Params.ResolutionMultiplier = 3;
	Params.CivilizationCount = 4;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);

	World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 3);
	World.StartGame();

	// ⭐ 面板默认**关掉 AI 建造**（2026-09-01 用户定）。
	//    面板存在的意义就是手动驱动 —— AI 一直在抢区域名额（ceil(人口/3)）的话，
	//    等你研出占星术想手动建圣地时，名额早就被它填满了。
	//    ⚠️ 每次重建世界都要重新应用：World 那边的默认是**开**。
	World.bAIBuildPlanning = bAutoBuild;

	SelectedPerson = FPersonHandle();
	bViewingTruth = true;
	Viewpoint = FCivilizationHandle();

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}

void SWorldDebugPanel::AdvanceTurn()
{

	World.AdvanceTurn();

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}

void SWorldDebugPanel::OnMapClicked(float LocalX, float LocalY)
{
	if (!World.IsValid() || !SelectedPerson.IsSet())
	{
		return;
	}

	const int32 TileIndex = XWHexRaster::HexFromPixel(LocalX, LocalY,
		World.GetGrid().GetWidth(), World.GetGrid().GetHeight(), CellPixels);

	if (TileIndex == INDEX_NONE)
	{
		return;
	}

	// Shift + 点击 = 只设寻路预览目标，不移动。
	// 移动力 2.0 一次只走一两格，看不出稍远的自动寻路对不对，
	// 所以给一条「只看不动」的路径预览，规则一点没改。
	if (FSlateApplication::Get().GetModifierKeys().IsShiftDown())
	{
		PathPreviewGoal = TileIndex;
	}
	else
	{
		World.MovePersonTo(SelectedPerson, TileIndex);
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
}

// ---------------------------------------------------------------------------
// 刷新
// ---------------------------------------------------------------------------

void SWorldDebugPanel::RefreshPeopleList()
{
	PeopleRows.Reset();


	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	for (FCivilizationHandle CivHandle : Civs)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { continue; }

		for (FPersonHandle Handle : Civ->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person) { continue; }

			// ⚠️⚠️ 在城里的人 TileIndex 是 INDEX_NONE，**不能拿去转坐标**。
			//    2026-09-10 之前 ToOffset 对非法索引静默返回 (0,0)，
			//    于是面板把每一个市民都显示在 (0,0) —— ⭐ 那是地图左上角一个
			//    **真实存在的格子**，看面板的人会以为他们都站在那儿。
			//    加了 check 之后当场炸出来，才发现这条一直是错的。
			const bool bOnMap = Person->IsOnMap();
			const FString Where = bOnMap
				? [&]()
					{
						const FHexOffset Offset = World.GetGrid().ToOffset(Person->TileIndex);
						return FString::Printf(TEXT("(%d,%d)"), Offset.Col, Offset.Row);
					}()
				: FString(TEXT("在城里"));

			TSharedPtr<FPersonRow> Row = MakeShared<FPersonRow>();
			Row->Handle = Handle;
			// ⭐ 理性与失控直接列在行里 —— 它们是这个阶段最要紧的状态，
			//    放进详情面板就得点一下才看得见，而调试时要的是一眼扫过全场。
			Row->Display = FString::Printf(
				TEXT("[%s] %s · %s · %s · 移动 %.1f/%.1f · "
					 "理性 %.1f+%.1f/%.1f · 载荷 %.0f%% · 压力 %s%s%s"),
				*Civ->Name, *Person->Name,
				GetSequenceRankName(Person->Rank),
				*Where,
				Person->MovementLeft, Person->MaxMovement,
				Person->CurrentReason, Person->BoundReason, Person->ReasonCapacity,
				Person->GetDivinityLoadRatio() * 100.0f,
				GetThresholdBandName(Person->DivinityStrain.GetBand()),
				Person->bRogue ? TEXT(" 失控中") : TEXT(""),
				Person->bOnStrike ? TEXT(" 缺粮罢工") : TEXT(""));

			PeopleRows.Add(Row);
		}
	}

	if (PeopleListView.IsValid())
	{
		PeopleListView->RequestListRefresh();
	}
}



void SWorldDebugPanel::ToggleSpecialist()
{
	// ⭐ 「通过安排区域与专家岗影响一个人的培养路线」是 M6.3 的验收项之一 ——
	//    ⚠️ 没有这个按钮，那条在人工验收时**看不见也点不到**。
	const FCityHandle City = GetSelectedCity();
	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	// --- 已经在岗的话，先撤下来（同一个按钮来回切）---
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District || District->Specialists.Num() == 0) { continue; }

			const FPersonHandle Who = District->Specialists.Last();
			const FString Where = World.GetDistrictNameFor(
				CityData->Civilization, District->Type);

			World.GetDistricts().RemoveSpecialist(Handle, Who, World.GetEntities());

			LastActionMessage = FString::Printf(TEXT("把一个人从「%s」的%s岗上撤了下来"),
				*Where, XWSpecialist::GetSpecialistName(District->Type));
			RefreshCityView();
			RefreshPeopleList();
			RefreshStatus();
			return;
		}
	}

	// --- 没人在岗 → 找个空位派上去 ---
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District || !XWSpecialist::AcceptsSpecialists(District->Type)) { continue; }
			if (World.GetDistricts().GetFreeSpecialistSlots(Handle) <= 0) { continue; }

			for (FPersonHandle Citizen : CityData->Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(Citizen);
				if (!Person || Person->State != EPersonState::InCity) { continue; }
				if (World.GetDistricts().GetSpecialistDistrict(Citizen).IsSet()) { continue; }

				if (World.GetDistricts().AssignSpecialist(Handle, Citizen, World.GetEntities()))
				{
					const FString Where = World.GetDistrictNameFor(
						CityData->Civilization, District->Type);

					LastActionMessage = FString::Printf(
						TEXT("把「%s」派到「%s」当%s%s"),
						*Person->Name, *Where,
						XWSpecialist::GetSpecialistName(District->Type),
						District->IsUniqueDistrict()
							? TEXT("（特色区域，会培养途径）") : TEXT(""));

					RefreshCityView();
					RefreshPeopleList();
					RefreshStatus();
					return;
				}
			}
		}
	}

	// ⚠️ 说清楚为什么没成 —— 「点了没反应」是最糟的反馈
	LastActionMessage =
		TEXT("派不上去：没有空的专家位（位子来自建筑），或者城里没有闲着的市民");
	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::DemolishLastDistrict()
{
	const FCityHandle City = GetSelectedCity();
	if (!World.GetCities().Find(City))
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetDistrictsOf(City, Handles);

	// ⚠️ 倒着找 —— 拆**最后建的**那个。
	//    拆先建的会很反直觉：城市中心排在最前面，而它是拆不得的。
	for (int32 Index = Handles.Num() - 1; Index >= 0; --Index)
	{
		const FDistrict* District = World.GetDistricts().Find(Handles[Index]);
		if (!District || District->Type == EDistrictType::CityCenter)
		{
			continue;   // ⚠️ 城市中心不能拆
		}

		const FString Name = GetDistrictTypeName(District->Type);
		World.GetDistricts().RemoveDistrict(Handles[Index]);

		const int32 Used = World.GetDistricts().GetDistrictCount(City);
		const int32 Limit = World.GetDistricts().GetDistrictLimit(City,
			World.GetCities(), World.DistrictParams);

		LastActionMessage = FString::Printf(
			TEXT("拆掉了「%s」｜区域名额 %d / %d"), *Name, Used, Limit);

		RefreshCityView();
		RefreshMapTexture();
		RefreshStatus();
		return;
	}

	LastActionMessage = TEXT("除了城市中心没有别的区域可拆");
	RefreshCityView();
}


// ---------------------------------------------------------------------------
// ⭐ 进步系统（M4.6）
// ---------------------------------------------------------------------------

/** 面板上一切进步相关的操作都作用于第一座城所属的文明 */
static FCivilizationHandle GetPanelCivilization(const FXWWorld& World, FCityHandle City)
{
	if (const FCity* CityData = World.GetCities().Find(City))
	{
		return CityData->Civilization;
	}

	// ⚠️⚠️ **没有城也要能看**（2026-09-11 用户实机发现）。
	//
	//   ⭐ 进步、政体、插槽全都是**文明级**的东西 —— 它们与"有没有城"无关。
	//   ⚠️ 而这里原先只认城：没城 → 拿不到文明 → 进步页**整页空白**，
	//      ⭐⭐ 而且**不说为什么** —— 看起来像"这个系统没做"。
	//
	//   ⭐ 真开局（`InitializeNewGame`）一上来就没有城，
	//      ⚠️ 于是这一页在最该看它的时候恰好是瞎的。
	//
	//   退而取注册表里的第一个文明 —— ⚠️ 按槽位序，确定性。
	FCivilizationHandle First;
	World.GetEntities().ForEachCivilization(
		[&First](FCivilizationHandle Handle, const FCivilization&)
		{
			if (!First.IsSet()) { First = Handle; }
		});

	return First;
}

void SWorldDebugPanel::AppendProgressLines(TArray<FString>& Lines) const
{
	const FCityHandle City = GetSelectedCity();
	const FCivilizationHandle CivHandle = GetPanelCivilization(World, City);
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		// ⚠️ 空页不能什么都不说 —— ⭐ "没做"和"这局还没有文明"长得一模一样。
		Lines.Add(TEXT("世界上还没有任何文明 —— 进步、政体、插槽都无从谈起。"));
		Lines.Add(TEXT("⭐ 真开局要等第一位外神降临才会形成文明；"));
		Lines.Add(TEXT("   调试的话在单位栏选三个同文明的人，点「建城」。"));
		return;
	}

	const FProgressTreeSet& Trees = World.GetTrees();
	const FCivilizationProgress& Progress = Civ->Progress;

	Lines.Add(TEXT(""));
	Lines.Add(FString::Printf(TEXT("【进步】%s｜时代 %d"), *Civ->Name, Progress.Era));

	// --- 三棵树 ---
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		const EProgressTree Tree = (EProgressTree)TreeIndex;

		TArray<FName> Ids;
		Trees.GetNodesOf(Tree, Ids);

		const int32 Done = Progress.CountResearched(Tree, Trees);

		FString Current = TEXT("（空闲）");
		const FName CurrentId = Progress.GetCurrentResearch(Tree);
		if (const FProgressNode* Node = Trees.FindNode(CurrentId))
		{
			const float Cost =
				XWProgress::GetEffectiveCost(*Node, Progress, World.ProgressParams);
			Current = FString::Printf(TEXT("%s %.0f/%.0f%s"),
				*Node->DisplayName, Progress.GetInvested(CurrentId), Cost,
				Progress.HasBoost(CurrentId) ? TEXT("（已尤里卡）") : TEXT(""));
		}

		// ⚠️ 神学树可能整棵还锁着 —— 不说明白的话面板上只会看到"空闲"，
		//    而"空闲"和"锁着"是完全不同的两回事。
		FString Locked;
		if (Tree == EProgressTree::Theology
			&& !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("TheologyTree"),
				Progress, Trees))
		{
			Locked = TEXT("  整棵树还锁着（要先研市政的「神秘主义」）");
		}

		Lines.Add(FString::Printf(TEXT("  %s %d/%d｜燃料 %s（%s）｜在研：%s%s"),
			GetProgressTreeName(Tree), Done, Ids.Num(),
			GetYieldName(GetTreeFuel(Tree)),
			IsTreeFuelStored(Tree) ? TEXT("国库支取") : TEXT("直接烧"),
			*Current, *Locked));
	}

	// --- ⭐ 这个文明最近想干什么（喂给 LLM 的那句话）---
	{
		TArray<FString> Motivations;
		XWBoost::DescribeCurrentMotivations(CivHandle, World, Progress, Trees,
			Motivations);

		if (Motivations.Num() > 0)
		{
			Lines.Add(TEXT("  最近想干什么（这几句会喂给 LLM）："));
			for (const FString& Line : Motivations)
			{
				Lines.Add(FString::Printf(TEXT("      %s"), *Line));
			}
		}
	}

	// --- ⭐ 神迹轨开着没有 ---
	{
		const bool bMiracle = XWProgress::IsUnlocked(EUnlockType::BuildTrack,
			TEXT("Miracle"), Progress, Trees);
		Lines.Add(FString::Printf(TEXT("  神迹轨：%s"),
			bMiracle ? TEXT("开着") : TEXT("锁着（要研神学树的「神迹建造」）")));
	}

	// --- ⭐ 政体与插槽 ---
	{
		const FCivilizationPolicies& Policies = Civ->Policies;

		const FGovernmentDef* Gov = XWPolicy::FindGovernment(Policies.Government);
		Lines.Add(FString::Printf(
			TEXT("  政体：%s｜免费换卡 世俗 %d / 神学 %d｜换一次 %.0f"),
			Gov ? *Gov->DisplayName : TEXT("（还没有）"),
			Policies.FreeSwaps[(int32)EPolicyDomain::Secular],
			Policies.FreeSwaps[(int32)EPolicyDomain::Theological],
			XWPolicy::GetSwapCost(EPolicyDomain::Secular, Policies, Progress,
				World.PolicyParams, /*bSlotIsEmpty*/ false)));

		auto AppendSlots = [&Lines](const TCHAR* Label,
			const TArray<FPolicySlot>& Slots)
		{
			if (Slots.Num() == 0)
			{
				Lines.Add(FString::Printf(TEXT("  %s：（一个位都没有）"), Label));
				return;
			}

			FString Line;
			for (const FPolicySlot& Slot : Slots)
			{
				const FPolicyCardDef* Card = XWPolicy::FindCard(Slot.Card);
				Line += FString::Printf(TEXT("[%s:%s] "),
					GetPolicySlotTypeName(Slot.Type),
					Card ? *Card->DisplayName : TEXT("空"));
			}
			Lines.Add(FString::Printf(TEXT("  %s：%s"), Label, *Line));
		};

		AppendSlots(TEXT("世俗插槽"), Policies.SecularSlots);
		AppendSlots(TEXT("神学信条"), Policies.TheologySlots);

		// --- ⭐⭐ 这些卡与政体**合计给了什么**（2026-09-11）---
		//
		// ⚠️⚠️ 加这一段是为了人工验收：⭐ 政策层刚从"占位字符串"改成真生效，
		//    而"生效了没有"这件事在面板上原先**一个字都看不见** ——
		//    看得见的只有插着哪张卡，⚠️ 那正是改之前也看得见的东西。
		{
			struct FShow { EPolicyEffectType Type; const TCHAR* Label; };
			static const FShow Rows[] = {
				{ EPolicyEffectType::CapitalAllYields,            TEXT("首都全产出") },
				{ EPolicyEffectType::ProductionAllCities,         TEXT("各城生产力") },
				{ EPolicyEffectType::TradeRouteGold,              TEXT("每条商路金币") },
				{ EPolicyEffectType::ImproveSpeedPercent,         TEXT("改良提速%") },
				{ EPolicyEffectType::UnitUpkeepReduction,         TEXT("单位维护费减") },
				{ EPolicyEffectType::GarrisonLoyalty,             TEXT("驻军坚定度") },
				{ EPolicyEffectType::DivinityCapacityWithDistrict,TEXT("有区域城市载量") },
				{ EPolicyEffectType::TheologyFuelPercent,         TEXT("神学燃料%") },
			};

			FString Line;
			for (const FShow& Row : Rows)
			{
				const float Value = XWPolicy::SumEffect(Policies, Row.Type);
				if (Value != 0.0f)
				{
					Line += FString::Printf(TEXT("%s +%.0f  "), Row.Label, Value);
				}
			}

			// ⚠️ 首都那两轴单独列 —— 它按产出轴分，合计成一个数没意义
			for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
			{
				const float Value = XWPolicy::SumEffect(Policies,
					EPolicyEffectType::CapitalYield, (EYieldType)Axis);
				if (Value != 0.0f)
				{
					Line += FString::Printf(TEXT("首都%s +%.0f  "),
						GetYieldName((EYieldType)Axis), Value);
				}
			}

			Lines.Add(FString::Printf(TEXT("  ⭐ 合计效果：%s"),
				Line.IsEmpty() ? TEXT("（一条都没有）") : *Line));

			// ⭐ 古典共和那一条要连**代价**一起看：容量是冻结理性换来的
			if (Policies.FrozenReason > 0.0f)
			{
				Lines.Add(FString::Printf(
					TEXT("  ⚠️ 为此从犹格冻结了 %.1f 理性（换政体时还回去）"),
					Policies.FrozenReason));
			}
		}
	}
}

void SWorldDebugPanel::RushResearch(EProgressTree Tree)
{
	const FCityHandle City = GetSelectedCity();
	const FCivilizationHandle CivHandle = GetPanelCivilization(World, City);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	const FProgressTreeSet& Trees = World.GetTrees();

	// 没在研任何东西就先挑一个
	if (Civ->Progress.GetCurrentResearch(Tree).IsNone())
	{
		const FName Next = XWProgress::PickNextResearch(Tree, Civ->Progress, Trees);
		if (Next.IsNone())
		{
			LastActionMessage = FString::Printf(
				TEXT("%s：没有可研的节点了（整棵树可能还锁着）"),
				GetProgressTreeName(Tree));
			RefreshCityView();
			return;
		}
		XWProgress::SetResearch(Next, Civ->Progress, Trees);
	}

	const FName Target = Civ->Progress.GetCurrentResearch(Tree);
	const FProgressNode* Node = Trees.FindNode(Target);

	// ⚠️ 走的是与每回合完全相同的 InvestFuel —— 不是"白送一个科技"。
	//    白送的话前置链、尤里卡折扣、研完清账在面板上永远走不到。
	FName Completed;
	const float Cost = Node
		? XWProgress::GetEffectiveCost(*Node, Civ->Progress, World.ProgressParams)
		: 0.0f;

	XWProgress::InvestFuel(Tree, Cost + 1.0f, Civ->Progress, Trees,
		World.ProgressParams, Completed);

	if (!Completed.IsNone())
	{
		XWPolicy::GrantFreeSwapForCompletedNode(Tree, Civ->Policies);

		const FProgressNode* Done = Trees.FindNode(Completed);
		LastActionMessage = FString::Printf(TEXT("研完了「%s」"),
			Done ? *Done->DisplayName : *Completed.ToString());
	}
	else
	{
		LastActionMessage = FString::Printf(TEXT("%s 没能研完 —— 大概是没在研东西"),
			GetProgressTreeName(Tree));
	}

	// ⭐ 时代与插槽都可能因此变化
	if (XWProgress::RecomputeEra(Civ->Progress, Trees, World.ProgressParams))
	{
		LastActionMessage += FString::Printf(TEXT("｜时代变成 %d"), Civ->Progress.Era);
	}

	const FName Wanted = XWPolicy::PickBestGovernment(Civ->Progress, Trees);
	if (!Wanted.IsNone() && Wanted != Civ->Policies.Government)
	{
		XWPolicy::AdoptGovernment(Wanted, Civ->Policies, Civ->Progress, Trees,
			World.PolicyParams);
		if (const FGovernmentDef* Gov = XWPolicy::FindGovernment(Wanted))
		{
			LastActionMessage += FString::Printf(TEXT("｜改用「%s」"), *Gov->DisplayName);
		}
	}
	XWPolicy::RebuildSlots(Civ->Policies, Civ->Progress, Trees, World.PolicyParams);
	XWPolicy::AutoFillSlots(Civ->Policies, Civ->Progress, Trees);

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::CycleFirstPolicyCard()
{
	const FCityHandle City = GetSelectedCity();
	const FCivilizationHandle CivHandle = GetPanelCivilization(World, City);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	FCivilizationPolicies& Policies = Civ->Policies;

	// 找第一个**插着卡**的槽 —— 空槽是免费填的，换不出费用来
	EPolicyDomain Domain = EPolicyDomain::Secular;
	int32 SlotIndex = INDEX_NONE;

	for (int32 DomainIndex = 0; DomainIndex < (int32)EPolicyDomain::Num; ++DomainIndex)
	{
		const TArray<FPolicySlot>& Slots = Policies.GetSlots((EPolicyDomain)DomainIndex);
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (!Slots[Index].Card.IsNone())
			{
				Domain = (EPolicyDomain)DomainIndex;
				SlotIndex = Index;
				break;
			}
		}
		if (SlotIndex != INDEX_NONE) { break; }
	}

	if (SlotIndex == INDEX_NONE)
	{
		LastActionMessage = TEXT("没有插着卡的插槽（先推进市政树开出插槽）");
		RefreshCityView();
		return;
	}

	const FPolicySlot& Slot = Policies.GetSlots(Domain)[SlotIndex];

	// 找下一张能插进这个槽、且还没插着的卡
	FName Wanted;
	for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
	{
		if (Policies.IsCardSlotted(Card.Id))
		{
			continue;
		}
		if (XWPolicy::CanSlotCard(Card.Id, Domain, SlotIndex, Policies, Civ->Progress,
			World.GetTrees(), Civ->Treasury, World.PolicyParams)
			== EPolicyChangeResult::Ok)
		{
			Wanted = Card.Id;
			break;
		}
	}

	if (Wanted.IsNone())
	{
		// ⭐ 说清楚为什么换不了 —— 面板上"点了没反应"是最难受的。
		//    随便挑一张没插的卡，把它的失败原因报出来。
		for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
		{
			if (Policies.IsCardSlotted(Card.Id)) { continue; }

			const EPolicyChangeResult Why = XWPolicy::CanSlotCard(Card.Id, Domain,
				SlotIndex, Policies, Civ->Progress, World.GetTrees(),
				Civ->Treasury, World.PolicyParams);
			LastActionMessage = FString::Printf(TEXT("换不了：「%s」%s"),
				*Card.DisplayName, GetPolicyChangeResultName(Why));
			break;
		}
		if (LastActionMessage.IsEmpty())
		{
			LastActionMessage = TEXT("没有别的卡可换了");
		}
		RefreshCityView();
		return;
	}

	const FPolicyCardDef* OldCard = XWPolicy::FindCard(Slot.Card);
	const EYieldType Currency = GetDomainCurrency(Domain);
	const float Before = Civ->Treasury.Get(Currency);

	const EPolicyChangeResult Result = XWPolicy::SlotCard(Wanted, Domain, SlotIndex,
		Policies, Civ->Progress, World.GetTrees(), Civ->Treasury, World.PolicyParams);

	const float Spent = Before - Civ->Treasury.Get(Currency);

	LastActionMessage = FString::Printf(TEXT("%s：「%s」→「%s」，花了 %.0f %s"),
		GetPolicyChangeResultName(Result),
		OldCard ? *OldCard->DisplayName : TEXT("空"),
		*XWPolicy::FindCard(Wanted)->DisplayName,
		Spent, GetYieldName(Currency));

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::InflictDecline()
{
	const FCityHandle City = GetSelectedCity();
	const FCivilizationHandle CivHandle = GetPanelCivilization(World, City);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	const FProgressTreeSet& Trees = World.GetTrees();

	// ⚠️ 从**神学树的末尾**往回剥 —— 那里才有「神迹建造」，
	//    剥掉它才能看到"失去建神迹的资格"这件事。
	TArray<FName> Ids;
	Trees.GetNodesOf(EProgressTree::Theology, Ids);

	FName Stripped;
	for (int32 Index = Ids.Num() - 1; Index >= 0; --Index)
	{
		if (Civ->Progress.Researched.Contains(Ids[Index]))
		{
			Stripped = Ids[Index];
			Civ->Progress.Researched.Remove(Stripped);
			break;
		}
	}

	if (Stripped.IsNone())
	{
		LastActionMessage = TEXT("神学树上没有已研的节点可剥夺了");
		RefreshCityView();
		return;
	}

	const int32 EraBefore = Civ->Progress.Era;
	XWProgress::RecomputeEra(Civ->Progress, Trees, World.ProgressParams);

	// ⭐ 插槽也要跟着退 —— 神学位是按已研神学节点数算的
	XWPolicy::RebuildSlots(Civ->Policies, Civ->Progress, Trees, World.PolicyParams);

	const bool bMiracle = XWProgress::IsUnlocked(EUnlockType::BuildTrack,
		TEXT("Miracle"), Civ->Progress, Trees);

	const FProgressNode* Node = Trees.FindNode(Stripped);
	LastActionMessage = FString::Printf(
		TEXT("剥夺了「%s」｜时代 %d → %d｜神迹轨%s"),
		Node ? *Node->DisplayName : *Stripped.ToString(),
		EraBefore, Civ->Progress.Era,
		bMiracle ? TEXT("仍开着") : TEXT("**已锁上**"));

	RefreshCityView();
	RefreshStatus();
}


// ---------------------------------------------------------------------------
// ⭐ M5：资源 / 改良 / 贸易 / 信仰坚定度
// ---------------------------------------------------------------------------

void SWorldDebugPanel::AppendM5Lines(TArray<FString>& Lines) const
{
	const FCityHandle City = GetSelectedCity();
	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		return;
	}

	// --- ⭐⭐ 信仰坚定度：八条压力源逐条列出 ---
	//
	// ⚠️ 必须**逐条**。八条里有三条恒为 0，不列出来的话，
	//    "坚定度不动"到底是平衡问题还是接线问题根本分不清。
	{
		Lines.Add(TEXT(""));

		if (CityData->bImmuneToLoyalty)
		{
			Lines.Add(FString::Printf(
				TEXT("【信仰坚定度】%.1f  免疫（玩家的城，L2-7）"),
				CityData->Loyalty));
		}
		else
		{
			const FLoyaltyBreakdown Breakdown = XWLoyalty::Compute(City, World);

			Lines.Add(FString::Printf(TEXT("【信仰坚定度】%.1f / %.0f｜净变化 %+.2f/回合"),
				CityData->Loyalty, World.LoyaltyParams.MaxLoyalty, Breakdown.GetNet()));

			for (int32 Index = 0; Index < (int32)ELoyaltyPressure::Num; ++Index)
			{
				const ELoyaltyPressure Pressure = (ELoyaltyPressure)Index;
				const bool bReady = IsPressureImplemented(Pressure);

				Lines.Add(FString::Printf(TEXT("      %s %+.2f%s"),
					GetLoyaltyPressureName(Pressure),
					Breakdown.Contributions[Index],
					bReady ? TEXT("") : TEXT("   尚无系统支撑，恒为 0")));
			}

			if (Breakdown.StrongestForeignPresser.IsSet())
			{
				const FCivilization* Presser = World.GetEntities()
					.FindCivilization(Breakdown.StrongestForeignPresser);
				Lines.Add(FString::Printf(
					TEXT("      归零时这座城会归「%s」（施压 %.2f）"),
					Presser ? *Presser->Name : TEXT("?"),
					Breakdown.StrongestForeignPressure));
			}
			else
			{
				Lines.Add(TEXT("      没有邻国施压 —— 归零时这座城会**崩解**"));
			}
		}
	}

	// --- ⭐ 魅力度 ---
	{
		const float Average =
			XWAppeal::ComputeAverage(CityData->OwnedTiles, World.GetMap());

		int32 Bands[(int32)EAppealBand::Num] = {};
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			++Bands[(int32)GetAppealBand(World.GetMap().GetTile(TileIndex).Appeal)];
		}

		FString Line;
		for (int32 Index = (int32)EAppealBand::Num - 1; Index >= 0; --Index)
		{
			if (Bands[Index] == 0) { continue; }
			Line += FString::Printf(TEXT("%s×%d "),
				GetAppealBandName((EAppealBand)Index), Bands[Index]);
		}

		Lines.Add(FString::Printf(TEXT("   魅力度 平均 %+.2f｜%s"),
			Average, Line.IsEmpty() ? TEXT("（无）") : *Line));
	}

	// --- ⭐ 资源与改良 ---
	{
		int32 ResourceTiles = 0;
		int32 ImprovedTiles = 0;
		int32 GatherPoints = 0;
		int32 OnCooldown = 0;

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (Tile.Improvement.IsValid()) { ++ImprovedTiles; }
			if (!Tile.Resource.IsValid()) { continue; }

			++ResourceTiles;
			const FResourceDefinition* Def = XWResources::Find(Tile.Resource);
			if (Def && Def->Class == EResourceClass::Luxury)
			{
				++GatherPoints;
				if (World.GetGatherCooldown(TileIndex) > 0) { ++OnCooldown; }
			}
		}

		Lines.Add(FString::Printf(
			TEXT("   资源 %d 块（其中采集点 %d，冷却中 %d）｜已改良 %d 块｜在建 %d 处"),
			ResourceTiles, GatherPoints, OnCooldown, ImprovedTiles,
			World.ImprovementWorks.Num()));
	}

	// --- ⭐ 战略资源存量 ---
	{
		const FCivilization* Civ =
			World.GetEntities().FindCivilization(CityData->Civilization);
		if (Civ && Civ->StrategicStockpile.Num() > 0)
		{
			TArray<FName> Keys;
			Civ->StrategicStockpile.GetKeys(Keys);
			Keys.Sort([](FName A, FName B) { return A.LexicalLess(B); });

			FString Line;
			for (FName Key : Keys)
			{
				const FResourceDefinition* Def = XWResources::Find(Key);
				Line += FString::Printf(TEXT("%s %.0f  "),
					Def ? *Def->DisplayName : *Key.ToString(),
					Civ->StrategicStockpile[Key]);
			}
			Lines.Add(FString::Printf(TEXT("   战略存量：%s"), *Line));
		}
	}

	// --- ⭐ 派出去的人（改良工人 / 商队）---
	{
		int32 Workers = 0;
		for (const TPair<FPersonHandle, FWorkerAssignment>& Pair
			: World.WorkerAssignments)
		{
			if (Pair.Value.HomeCity == City) { ++Workers; }
		}

		Lines.Add(FString::Printf(TEXT("   派出去的人：改良工 %d｜商队 %d"),
			Workers, World.TradeRoutes.Num()));

		// ⚠️ 商队要逐条列 —— 他们是**有名有姓的人**，而且随时可能死
		for (const FTradeRoute& Route : World.TradeRoutes)
		{
			const FPerson* Merchant = World.GetEntities().FindPerson(Route.Merchant);
			const FCity* Target = World.GetCities().Find(Route.TargetCity);

			Lines.Add(FString::Printf(
				TEXT("      商队「%s」→ %s｜%s｜带回 %s%s"),
				Merchant ? *Merchant->Name : TEXT("(已故)"),
				Target ? *Target->Name : TEXT("?"),
				GetTradeLegStateName(Route.State),
				*Route.TotalYielded.ToString(),
				Route.bPenetrate ? TEXT("｜在渗透") : TEXT("")));
		}
	}

	// --- ⭐ 道路 ---
	{
		int32 RoadTiles = 0;
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.GetMap().GetTile(TileIndex).bHasRoad != 0) { ++RoadTiles; }
		}
		if (RoadTiles > 0)
		{
			Lines.Add(FString::Printf(TEXT("   道路 %d 格（商队踩出来的）"), RoadTiles));
		}
	}
}


// ---------------------------------------------------------------------------
// M5 的手动驱动
// ---------------------------------------------------------------------------

/**
 * ⭐⭐ 选中的人若还在城里当市民，**先把他派出城**。
 *
 * ⚠️ 2026-09-01 试玩时发现：人物列表把**市民**也列了出来，
 *    而市民的 State 是 InCity，`IsOnMap()` 为假 ——
 *    于是点「采集」只会得到一句「这个人不在地图上」，
 *    而玩家根本不知道"他在哪、要怎么才能让他出去"。
 *
 * ⭐ 这不是规则问题，是**面板说不清话**。
 *    出城本来就是玩家会想做的事，那就让按钮替他做了，并说清楚做了什么。
 *
 * @return 现在他在地图上了吗
 */
bool SWorldDebugPanel::EnsureOnMap(FPersonHandle Person, FString& OutNote)
{
	const FPerson* Data = World.GetEntities().FindPerson(Person);
	if (!Data)
	{
		OutNote = TEXT("这个人已经不在了");
		return false;
	}

	if (Data->IsOnMap())
	{
		return true;
	}

	// 他在城里 —— 找到是哪座城，把他放到城市中心
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	for (FCityHandle Handle : Cities)
	{
		const FCity* City = World.GetCities().Find(Handle);
		if (!City || !City->Citizens.Contains(Person)) { continue; }

		const FString CityName = City->Name;
		const int32 Center = City->CenterTile;

		// ⚠️ 出城 = 这座城**真的少一个人干活**（L2-6）
		if (!World.GetCities().RemoveCitizen(Handle, Person)) { break; }
		if (!World.PlacePersonAt(Person, Center))
		{
			World.GetCities().AddCitizen(Handle, Person, World.GetEntities());
			break;
		}

		OutNote = FString::Printf(TEXT("（先把他从「%s」派出城了，那座城少一个人干活）"),
			*CityName);
		return true;
	}

	OutNote = TEXT("他既不在地图上、也不属于任何一座城");
	return false;
}

void SWorldDebugPanel::GatherFromPanel()
{
	if (!SelectedPerson.IsSet())
	{
		LastActionMessage = TEXT("先在左边选一个人");
		RefreshCityView();
		return;
	}

	FString Note;
	if (!EnsureOnMap(SelectedPerson, Note))
	{
		LastActionMessage = FString::Printf(TEXT("采不了：%s"), *Note);
		RefreshPeopleList();
		RefreshCityView();
		return;
	}

	const EGatherResult Result = XWGather::Gather(SelectedPerson, World);

	if (Result == EGatherResult::Ok)
	{
		const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);
		TArray<FItemHandle> Bag;
		XWItems::GetCarriedBy(World, SelectedPerson, Bag);
		const FItemInstance& Item = *World.Items.Find(Bag.Last());

		LastActionMessage = FString::Printf(
			TEXT("采到：%s｜凝固理性 %.1f｜吸收 %.1f 恢复 %.1f 上限 %.1f 载量 %.1f%s"),
			*XWItems::Describe(World, Bag.Last()), Item.StoredReason,
			XWItems::GetEffect(World, Bag.Last(), EItemEffect::DivinityAbsorption),
			XWItems::GetEffect(World, Bag.Last(), EItemEffect::ReasonRecovery),
			XWItems::GetEffect(World, Bag.Last(), EItemEffect::ReasonCapacity),
			XWItems::GetEffect(World, Bag.Last(), EItemEffect::DivinityCapacity), *Note);
	}
	else
	{
		LastActionMessage = FString::Printf(TEXT("采不了：%s%s"),
			GetGatherResultName(Result), *Note);
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::ClearFeatureFromPanel()
{
	if (!SelectedPerson.IsSet())
	{
		LastActionMessage = TEXT("先在左边选一个人");
		RefreshCityView();
		return;
	}

	FString Note;
	if (!EnsureOnMap(SelectedPerson, Note))
	{
		LastActionMessage = FString::Printf(TEXT("清不了：%s"), *Note);
		RefreshPeopleList();
		RefreshCityView();
		return;
	}

	// ⭐ 不在这里判断脚下是林子还是沼泽 —— 问那一层「现在能做哪些」，
	//    ⚠️ 面板自己判一遍的话，两处规则迟早会说法不一。
	TArray<EUnitAction> Available;
	XWUnitAction::GetAvailable(SelectedPerson, World, Available);

	EUnitAction Chosen = EUnitAction::Num;
	for (EUnitAction Action : Available)
	{
		if (Action != EUnitAction::Gather) { Chosen = Action; break; }
	}

	if (Chosen == EUnitAction::Num)
	{
		// ⚠️ 说清楚**为什么**不行 —— 是没林子，还是科技没研出来
		FString Why;
		for (int32 Index = 1; Index < (int32)EUnitAction::Num; ++Index)
		{
			const EUnitAction Action = (EUnitAction)Index;
			Why += FString::Printf(TEXT("%s：%s  "), GetUnitActionName(Action),
				GetUnitActionResultName(
					XWUnitAction::CanDo(SelectedPerson, Action, World)));
		}
		LastActionMessage = FString::Printf(TEXT("清不了 —— %s%s"), *Why, *Note);
		RefreshPeopleList();
		RefreshStatus();
		return;
	}

	const FUnitActionOutcome Outcome =
		XWUnitAction::Perform(SelectedPerson, Chosen, World);

	if (Outcome.IsOk())
	{
		const FCity* Receiver = World.GetCities().Find(Outcome.ReceivingCity);
		LastActionMessage = FString::Printf(
			TEXT("%s：生产力 +%.0f 食物 +%.0f  →  %s%s"),
			GetUnitActionName(Chosen), Outcome.ProductionGranted, Outcome.FoodGranted,
			Receiver ? *Receiver->Name : TEXT("？"), *Note);
	}
	else
	{
		LastActionMessage = FString::Printf(TEXT("%s 失败：%s%s"),
			GetUnitActionName(Chosen),
			GetUnitActionResultName(Outcome.Result), *Note);
	}

	RefreshPeopleList();
	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::ImproveFromPanel()
{
	if (!SelectedPerson.IsSet())
	{
		LastActionMessage = TEXT("先在左边选一个人");
		RefreshCityView();
		return;
	}

	FString Note;
	if (!EnsureOnMap(SelectedPerson, Note))
	{
		LastActionMessage = FString::Printf(TEXT("建不了：%s"), *Note);
		RefreshPeopleList();
		RefreshCityView();
		return;
	}

	const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson);

	// ⭐ 让系统自己挑这块地最该建什么
	const FName Suggested = XWImprove::SuggestImprovement(Person->TileIndex, World);
	if (Suggested.IsNone())
	{
		LastActionMessage = TEXT("这块地上没有值得建的改良设施");
		RefreshCityView();
		return;
	}

	const EImproveResult Result = XWImprove::Start(SelectedPerson, Suggested, World);
	const FImprovementDef* Def = XWImprovements::Find(Suggested);

	if (Result == EImproveResult::Ok)
	{
		const FImprovementWork* Work = World.ImprovementWorks.Find(Person->TileIndex);
		LastActionMessage = FString::Printf(
			TEXT("开工建「%s」，要 %d 回合｜人走开就停%s"),
			Def ? *Def->DisplayName : TEXT("?"),
			Work ? Work->TurnsRequired : 0, *Note);
	}
	else
	{
		LastActionMessage = FString::Printf(TEXT("建不了「%s」：%s%s"),
			Def ? *Def->DisplayName : TEXT("?"), GetImproveResultName(Result), *Note);
	}

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::OpenTradeRouteFromPanel()
{
	const FCityHandle From = GetSelectedCity();

	// 找一座别的城当目的地 —— ⭐ 优先国际路线
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);

	const FCity* FromCity = World.GetCities().Find(From);
	if (!FromCity)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	FCityHandle Best;
	bool bBestInternational = false;
	ETradeResult LastReason = ETradeResult::InvalidCity;

	for (FCityHandle To : All)
	{
		const ETradeResult Check = XWTrade::CanEstablish(From, To, World);
		if (Check != ETradeResult::Ok)
		{
			if (To != From) { LastReason = Check; }
			continue;
		}

		const FCity* ToCity = World.GetCities().Find(To);
		const bool bInternational = ToCity->Civilization != FromCity->Civilization;
		if (!Best.IsSet() || (bInternational && !bBestInternational))
		{
			Best = To;
			bBestInternational = bInternational;
		}
	}

	if (!Best.IsSet())
	{
		LastActionMessage = FString::Printf(TEXT("开不了商路：%s"),
			GetTradeResultName(LastReason));
		RefreshCityView();
		return;
	}

	// ⭐ 面板上直接勾"要渗透" —— ⚠️ 这是**调试**入口。
	//    游戏里玩家只能改 PenetrationTendency 那个权重（架构原则 7）。
	const ETradeResult Result =
		XWTrade::Establish(From, Best, /*bPenetrate*/ bBestInternational, World);

	const FCity* ToCity = World.GetCities().Find(Best);
	LastActionMessage = FString::Printf(TEXT("%s：商队 → %s%s"),
		GetTradeResultName(Result),
		ToCity ? *ToCity->Name : TEXT("?"),
		bBestInternational ? TEXT("（国际·带渗透）") : TEXT("（国内）"));

	RefreshPeopleList();
	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::PressLoyaltyFromPanel()
{
	const FCityHandle City = GetSelectedCity();
	FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return;
	}

	// ⚠️ 直接压低坚定度 —— ⏳ 调试用。
	//    ⭐ 真正压垮一座城要靠疯狂/匮乏/煽动慢慢来，那才是玩家的主干道。
	CityData->Loyalty = FMath::Max(0.0f, CityData->Loyalty - 20.0f);

	const FLoyaltyBreakdown Breakdown = XWLoyalty::Compute(City, World);

	LastActionMessage = FString::Printf(
		TEXT("坚定度压到 %.1f｜归零时%s"),
		CityData->Loyalty,
		Breakdown.StrongestForeignPresser.IsSet()
			? TEXT("这座城会易主") : TEXT("这座城会**崩解**"));

	RefreshCityView();
	RefreshStatus();
}

void SWorldDebugPanel::BuildViewColors(TArray<FColor>& OutColors) const
{
	const int32 TileCount = World.GetMap().GetTileCount();
	OutColors.SetNum(TileCount);

	const FCivilizationKnowledge* Knowledge =
		bViewingTruth ? nullptr : World.GetKnowledge(Viewpoint);

	// --- 地形底色 ---
	if (Knowledge)
	{
		// 看某个文明**以为**的世界：用它的认知地图，并按迷雾压暗
		const FWorldMap& Believed = Knowledge->GetBelievedMap();
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			const bool bExplored = Knowledge->IsExplored(Index);
			const bool bVisible = Knowledge->IsVisible(Index);
			OutColors[Index] = XWTilePalette::ApplyFog(
				XWTilePalette::GetTileColor(Believed.GetTile(Index)), bExplored, bVisible);
		}
	}
	else
	{
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			OutColors[Index] = XWTilePalette::GetTileColor(World.GetMap().GetTile(Index));
		}
	}

	// --- 人的标记 ---
	if (Knowledge)
	{
		// ⭐ 关键：看文明视角时，画的是它**记忆里**的人，不是真实位置。
		//    所以"敌人早就绕走了但标记还在老地方"会直接显示出来 ——
		//    这正是这个面板最想让人看到的东西。
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(Index);
			if (Memory.WasOccupied())
			{
				OutColors[Index] = GetCivilizationColor(Memory.Civilization);
			}
		}
	}
	else
	{
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			TConstArrayView<FPersonHandle> People = World.GetOccupancy().GetPeopleAt(Index);
			if (People.Num() > 0)
			{
				if (const FPerson* Person = World.GetEntities().FindPerson(People[0]))
				{
					OutColors[Index] = GetCivilizationColor(Person->Civilization);
				}
			}
		}
	}

	// --- 选中的人高亮 ---
	if (const FPerson* Selected = World.GetEntities().FindPerson(SelectedPerson))
	{
		if (OutColors.IsValidIndex(Selected->TileIndex))
		{
			OutColors[Selected->TileIndex] = FColor(255, 60, 60, 255);
		}
	}
}

void SWorldDebugPanel::RefreshMapTexture()
{

	TArray<FColor> Colors;
	BuildViewColors(Colors);

	// 河流：真实视角画真相的，文明视角画它认知里的
	const FCivilizationKnowledge* Knowledge =
		bViewingTruth ? nullptr : World.GetKnowledge(Viewpoint);

	TArray<uint8> Rivers;
	{
		const FWorldMap& Source = Knowledge ? Knowledge->GetBelievedMap() : World.GetMap();
		Rivers.SetNum(Source.GetTileCount());
		for (int32 Index = 0; Index < Source.GetTileCount(); ++Index)
		{
			Rivers[Index] = Source.GetTile(Index).RiverEdges;
		}
	}

	TArray<FColor> Pixels;
	int32 Width = 0;
	int32 Height = 0;
	XWHexRaster::Rasterize(World.GetGrid().GetWidth(), World.GetGrid().GetHeight(),
		Colors, &Rivers, CellPixels, Pixels, Width, Height);

	if (Width <= 0 || Height <= 0)
	{
		return;
	}

	if (!MapTexture || MapTexture->GetSizeX() != Width || MapTexture->GetSizeY() != Height)
	{
		MapTexture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!MapTexture)
		{
			return;
		}
		MapTexture->AddToRoot();
		MapTexture->SRGB = true;
		MapTexture->Filter = TF_Nearest;
		MapTexture->CompressionSettings = TC_VectorDisplacementmap;
	}

	FTexture2DMipMap& Mip = MapTexture->GetPlatformData()->Mips[0];
	FColor* Dest = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	FMemory::Memcpy(Dest, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();
	MapTexture->UpdateResource();

	MapBrush->SetResourceObject(MapTexture);
	MapBrush->ImageSize = FVector2D(Width, Height);

	// 按原始尺寸摆放，保证点击换算 1:1
	if (MapBox.IsValid())
	{
		MapBox->SetWidthOverride(static_cast<float>(Width));
		MapBox->SetHeightOverride(static_cast<float>(Height));
	}
}

void SWorldDebugPanel::RefreshStatus()
{
	if (!StatusText.IsValid())
	{
		return;
	}


	FString ViewpointName = TEXT("真实世界");
	FString KnowledgeInfo;

	if (!bViewingTruth)
	{
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Viewpoint))
		{
			ViewpointName = FString::Printf(TEXT("%s 眼中的世界"), *Civ->Name);
		}
		if (const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewpoint))
		{
			const int32 Total = World.GetMap().GetTileCount();
			KnowledgeInfo = FString::Printf(
				TEXT("   已探索 %d/%d (%.1f%%)，此刻可见 %d"),
				Knowledge->GetExploredCount(), Total,
				Total > 0 ? 100.0f * Knowledge->GetExploredCount() / Total : 0.0f,
				Knowledge->GetVisibleCount());
		}
	}

	FString SelectedInfo;
	if (const FPerson* Person = World.GetEntities().FindPerson(SelectedPerson))
	{
		SelectedInfo = FString::Printf(TEXT("   已选：%s（移动力 %.1f）"),
			*Person->Name, Person->MovementLeft);
	}

	StatusText->SetText(FText::FromString(FString::Printf(
		TEXT("第 %d 回合   |   视角：%s%s%s"),
		World.GetCurrentTurn(), *ViewpointName, *KnowledgeInfo, *SelectedInfo)));
}


// ---------------------------------------------------------------------------
// ⭐⭐ 战场页 —— M7 的全部（M7.8）
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ 加这一页的理由不是"好看"：⭐ M7.3 栽过一次 ——
//      战斗系统在跑，⚠️ 而观测层里一栏都没有，
//      ⭐ 长跑报告说「与基线一模一样」，⚠️ 谁也发现不了。
//   ⭐⭐ **「系统关着」和「观测关着」在报告上长得一模一样。**
// ---------------------------------------------------------------------------

void SWorldDebugPanel::AppendBattlefieldLines(TArray<FString>& Lines) const
{
	// --- ⭐ 这一回合打了什么 ---
	{
		const FCombatTurnReport& Combat = World.LastCombatReport;
		const FCityDefenseTurnReport& Defense = World.LastCityDefenseReport;

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("── 这一回合的战斗 ──"));
		Lines.Add(FString::Printf(
			TEXT("   打了 %d 场｜失控者暴走 %d 次｜倒下 %d 人｜处决 %d 人｜站起来 %d 人"),
			Combat.BattleCount, Combat.RampageCount, Combat.DownedCount,
			Combat.ExecutedCount, Combat.RecoveredCount));
		Lines.Add(FString::Printf(
			TEXT("   攻城 %d 次｜城防开炮 %d 次｜城防被打破 %d｜城被攻陷 %d｜派守军 %d"),
			Defense.Assaults, Defense.Shots, Defense.CitiesBroken,
			Defense.CitiesCaptured, Defense.GarrisonAssigned));
	}

	// --- ⭐⭐ 重伤的人（⚠️ 「倒下 ≠ 死」在面板上要看得见）---
	{
		TArray<FString> Fallen;
		World.GetEntities().ForEachPerson(
			[this, &Fallen](FPersonHandle Handle, const FPerson& Person)
			{
				if (!Person.IsIncapacitated()) { return; }

				const FCombatStats Stats =
					XWCombat::GetStatsFor(Person, World.CombatParams);

				Fallen.Add(FString::Printf(TEXT("%s（%s）%.0f/%.0f%s"),
					*Person.Name, GetSequenceRankName(Person.Rank),
					Person.CurrentHealth, Stats.MaxHealth,
					Person.bRogue ? TEXT(" 失控") : TEXT("")));
			});

		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(
			TEXT("── 重伤（%d 人）—— 倒下不是死：能自愈、能被处置 ──"),
			Fallen.Num()));

		for (const FString& Each : Fallen)
		{
			Lines.Add(FString::Printf(TEXT("   %s"), *Each));
		}
		if (Fallen.Num() == 0) { Lines.Add(TEXT("   （没有人倒着）")); }
	}

	// --- ⭐ 各城的城防 ---
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("── 城防 —— 城池血量**就是守军的血**，没有第二条血条 ──"));

		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);

		for (FCityHandle Handle : AllCities)
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (!City) { continue; }

			const FCityDefenseStats Stats = XWCityDefense::GetStats(World, Handle);

			TArray<FPersonHandle> Standing;
			XWCityDefense::GetStandingGarrison(World, Handle, Standing);

			Lines.Add(FString::Printf(
				TEXT("   %-10s 守军 %d/%d｜城防血 %.0f｜墙 %s(%.0f，防×%.1f)｜炮 %s(%.0f)"),
				*City->Name, Standing.Num(), City->Garrison.Num(),
				XWCityDefense::GetDefenseHealth(World, Handle),
				Stats.HasWall() ? *Stats.BestWall.ToString() : TEXT("无"),
				City->WallHealth, Stats.DefenseMultiplier,
				Stats.HasGun() ? *Stats.BestGun.ToString() : TEXT("无"),
				Stats.RangedAttack));
		}
		if (AllCities.Num() == 0) { Lines.Add(TEXT("   （还没有城市）")); }
	}

	// --- ⭐⭐⭐ 全局道具表（M7.6）---
	{
		int32 OnPerson = 0, InCity = 0, OnTile = 0, Contained = 0, Nowhere = 0;
		float TotalReason = 0.0f;

		XWItems::ForEach(World,
			[&](FItemHandle, const FItemInstance& Item)
			{
				TotalReason += Item.StoredReason;
				switch (Item.Where.Place)
				{
				case EItemPlace::Person:    ++OnPerson;  break;
				case EItemPlace::City:      ++InCity;    break;
				case EItemPlace::Tile:      ++OnTile;    break;
				case EItemPlace::Contained: ++Contained; break;
				default:                    ++Nowhere;   break;
				}
			});

		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(
			TEXT("── 全局道具表（%d 件）—— 审计一次遍历就够 ──"),
			World.Items.Num()));
		Lines.Add(FString::Printf(
			TEXT("   道具栏 %d｜城市国库 %d｜掉在地上 %d｜已容纳 %d｜无主 %d"),
			OnPerson, InCity, OnTile, Contained, Nowhere));
		Lines.Add(FString::Printf(
			TEXT("   凝固的理性合计 %.1f  这一栏进守恒审计"), TotalReason));

		// ⭐ 特质单独列 —— ⚠️ 它是有限且可抢的
		TArray<FItemHandle> Traits;
		XWItems::GetAllTraits(World, Traits);

		TArray<FItemHandle> Loose;
		XWItems::GetLooseTraits(World, Loose);

		Lines.Add(FString::Printf(
			TEXT("   特质 %d 份，其中**可抢** %d 份"), Traits.Num(), Loose.Num()));

		for (FItemHandle Each : Traits)
		{
			const FItemInstance* Item = World.Items.Find(Each);
			if (!Item) { continue; }

			FString Where = GetItemPlaceName(Item->Where.Place);
			if (Item->Where.Place == EItemPlace::Contained
				|| Item->Where.Place == EItemPlace::Person)
			{
				if (const FPerson* Who =
					World.GetEntities().FindPerson(Item->Where.Person))
				{
					Where += FString::Printf(TEXT("·%s"), *Who->Name);
				}
			}
			else if (Item->Where.Place == EItemPlace::City)
			{
				if (const FCity* City = World.GetCities().Find(Item->Where.City))
				{
					Where += FString::Printf(TEXT("·%s"), *City->Name);
				}
			}

			Lines.Add(FString::Printf(TEXT("      %s —— %s%s"),
				*XWItems::Describe(World, Each), *Where,
				Item->bBearerMaddened ? TEXT(" 半疯") : TEXT("")));
		}
	}

	// --- ⏳ 人格对抗（M7.7，⚠️ 占位）---
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("── 人格对抗（占位）—— **没有 AI 调用方** ──"));
		Lines.Add(TEXT("   骨架已就位：信仰 / 理性 / 神性 三个数值 +"));
		Lines.Add(TEXT("      诱惑 / 辩论 / 意志压制 三种较量 + 可替换的判定器"));
		Lines.Add(TEXT("   M10 接 LLM 时只换 XWPersona::SetJudge，并接上调用方"));
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 决策页（M8.1-4）—— 效用 AI 的文本决策树
// ---------------------------------------------------------------------------

void SWorldDebugPanel::AppendDecisionLines(TArray<FString>& Lines) const
{

	const FXWWorld& W = World;
	const FDecisionLog& Log = W.GetDecisionLog();

	Lines.Add(TEXT("效用 AI · 决策树（M8.1）"));

	if (Log.Num() == 0)
	{
		// ⚠️⚠️ 空白有两种含义，必须分开说 ——
		//    ⭐ 「还没跑」和「跑了但没记」在面板上长得一模一样。
		Lines.Add(W.bAIBuildPlanning
			? TEXT("  决策记录是空的 —— 还没跑过回合？")
			: TEXT("  AI 建造决策被关掉了（bAIBuildPlanning = false）"));
		return;
	}

	const int32 Latest = Log.GetLatestTurn();
	Lines.Add(FString::Printf(
		TEXT("  记录 %d 条｜留最近 %d 回合｜最新 = 第 %d 回合"),
		Log.Num(), Log.GetTurnsKept(), Latest));
	Lines.Add(TEXT(""));

	TArray<FCivilizationHandle> Civs;
	W.GetEntities().GetAllCivilizations(Civs);

	// ⚠️ 按注册表槽位顺序 —— 确定性
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* CivData = W.GetEntities().FindCivilization(Civ);
		if (!CivData)
		{
			continue;
		}

		TArray<const FUtilityDecision*> Latest2;
		Log.GetDecisionsAt(Civ, Latest, Latest2);

		if (Latest2.Num() == 0)
		{
			Lines.Add(FString::Printf(
				TEXT("▼ %s   这一回合没有决策记录"), *CivData->Name));
			Lines.Add(TEXT(""));
			continue;
		}

		// --- ⭐ 目标层 ---
		FString GoalText = TEXT("？");
		for (const FUtilityDecision* Decision : Latest2)
		{
			if (Decision->Layer == EDecisionLayer::Goal)
			{
				if (const FUtilityOption* Chosen = Decision->GetChosen())
				{
					GoalText = Chosen->Id.ToString();
				}
			}
		}
		Lines.Add(FString::Printf(TEXT("▼ %s          目标：%s"),
			*CivData->Name, *GoalText));

		// --- ⭐⭐ 战略层（M8.2）---
		{
			const FCivStrategyState* Strat = W.GetStrategyStates().Find(Civ);

			for (const FUtilityDecision* Decision : Latest2)
			{
				if (Decision->Layer != EDecisionLayer::Strategy)
				{
					continue;
				}

				const FUtilityOption* Chosen = Decision->GetChosen();
				Lines.Add(FString::Printf(TEXT("  ▼ 战略：%s   %s"),
					Chosen ? *Chosen->Id.ToString() : TEXT("—"),
					*Decision->Note));

				// ⭐ 四条战略各自几分 —— ⚠️ 只在真重算的那一回合有
				if (Decision->Options.Num() > 1)
				{
					for (int32 Index = 0; Index < Decision->Options.Num(); ++Index)
					{
						const FUtilityOption& Option = Decision->Options[Index];
						Lines.Add(FString::Printf(TEXT("      %-22s %.3f%s"),
							*Option.Id.ToString(), Option.Score,
							Index == Decision->ChosenIndex ? TEXT("  ← 采用") : TEXT("")));
						Lines.Add(FString::Printf(TEXT("          「%s」"), *Option.Why));
					}
				}
			}

			// ⭐⭐ 「它变主意了」—— ⚠️ 这一行是这一页新的重点
			if (Strat)
			{
				Lines.Add(FString::Printf(
					TEXT("      当前：%s（第 %d 回合起，已 %d 回合）｜共换过 %d 次"),
					GetStrategyName(Strat->Current), Strat->SinceTurn,
					Latest - Strat->SinceTurn, Strat->ChangeCount));

				if (!Strat->LastChangeReason.IsEmpty())
				{
					Lines.Add(FString::Printf(TEXT("      上次改主意：%s"),
						*Strat->LastChangeReason));
				}
				else
				{
					Lines.Add(TEXT("      还没改过主意"));
				}
			}
		}
		// --- ⭐⭐ 战术层：每座城一棵 ---
		for (const FUtilityDecision* Decision : Latest2)
		{
			if (Decision->Layer != EDecisionLayer::Tactic)
			{
				continue;
			}

			Lines.Add(FString::Printf(TEXT("  ▼ 战术 · %s   [可行 %d / 共 %d]"),
				*Decision->Subject, Decision->CountViable(),
				Decision->Options.Num()));

			if (!Decision->Note.IsEmpty())
			{
				Lines.Add(FString::Printf(TEXT("      %s"), *Decision->Note));
			}

			// ⭐ 先列可行的（含选中项），⚠️ 再列被滤掉的
			int32 Shown = 0;
			for (int32 Index = 0; Index < Decision->Options.Num(); ++Index)
			{
				const FUtilityOption& Option = Decision->Options[Index];
				if (!Option.bViable || Shown >= 6)
				{
					continue;
				}

				Lines.Add(FString::Printf(TEXT("      %-26s %.3f%s"),
					*Option.Id.ToString(), Option.Score,
					Index == Decision->ChosenIndex ? TEXT("  ← 选中") : TEXT("")));
				Lines.Add(FString::Printf(TEXT("          「%s」"), *Option.Why));
				++Shown;
			}

			// ⚠️⚠️ 被过滤掉的 —— ⭐⭐ 这几行才是这一页真正的价值：
			//    「神性回廊一座都建不出来，而且不报错」只有在这里看得见。
			int32 BlockedShown = 0;
			for (const FUtilityOption& Option : Decision->Options)
			{
				if (Option.bViable)
				{
					continue;
				}
				if (BlockedShown >= 8)
				{
					break;
				}

				Lines.Add(FString::Printf(TEXT("      %-24s ——   被过滤：%s"),
					*Option.Id.ToString(), *Option.Why));
				++BlockedShown;
			}

			const int32 BlockedTotal =
				Decision->Options.Num() - Decision->CountViable();
			if (BlockedTotal > BlockedShown)
			{
				Lines.Add(FString::Printf(TEXT("      …… 另有 %d 项被过滤"),
					BlockedTotal - BlockedShown));
			}
		}

		Lines.Add(TEXT(""));
	}

	Lines.Add(TEXT("战略层每 10 回合重算一次，或被五条打断事件提前唤醒"));
	Lines.Add(TEXT("图形化节点窗口 = M8.9 —— 用户点名要的，别忘了"));

	// -----------------------------------------------------------------------
	// ⭐⭐ 产能总账（M8.3-8）—— ⚠️ 并进这一页是刻意的（④ 甲）
	//
	//   ⭐ 决策记录说的是「**这一回合**选了谁」，⚠️ 一回合一张快照；
	//   ⭐⭐ 产能总账说的是「**这一整局**里它到底有没有机会」——
	//      ⚠️ 两者放一起才能对照着看：「选中了 —— 然后呢」。
	// -----------------------------------------------------------------------
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("产能总账（M8.3-8）—— 一整局的累计"));

		TArray<TPair<FName, FBuildAccount>> Rows;
		W.GetProductionLedger().GetSorted(Rows);

		if (Rows.Num() == 0)
		{
			Lines.Add(TEXT("  一次都没打过分 —— 还没跑回合，或者建造 AI 关着"));
			return;
		}

		Lines.Add(TEXT("  「想过」只数真的打过分的回合 ——"
			"⚠️ 队列没空 / 净金币 ≤ 0 那些回合不算"));
		Lines.Add(TEXT(""));
		Lines.Add(FString::Printf(TEXT("  %-22s %7s %7s %6s %9s %6s %6s  %s"),
			TEXT("建造项"), TEXT("想过"), TEXT("可行"), TEXT("选中"),
			TEXT("投入锤"), TEXT("完成"), TEXT("均等"), TEXT("最常见的挡路理由")));

		for (const TPair<FName, FBuildAccount>& Row : Rows)
		{
			const FBuildAccount& A = Row.Value;

			// ⭐ 挡路理由那一栏带上次数 —— ⚠️ 只说是哪一条，说明不了它有多常见
			const EBuildBlockReason Top = A.GetTopBlockReason();
			const FString Blocked = (Top == EBuildBlockReason::None)
				? FString(TEXT("—"))
				: FString::Printf(TEXT("%s ×%d"),
					GetBuildBlockReasonName(Top), A.BlockedBy[(int32)Top]);

			Lines.Add(FString::Printf(
				TEXT("  %-22s %7d %7d %6d %9.0f %6d %6.1f  %s"),
				*Row.Key.ToString(), A.Considered, A.Viable, A.Chosen,
				A.Invested, A.Completed, A.GetAverageWait(), *Blocked));

			// ⚠️⚠️ 卡神性单独一行 —— ⭐ 它是**第四种病**，
			//    ⭐⭐ 而且是唯一一种「锤子明明够了」的
			if (A.DivinityStallTurns > 0)
			{
				Lines.Add(FString::Printf(
					TEXT("      锤子攒够了却卡在等神性：%d 回合"),
					A.DivinityStallTurns));
			}
		}

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("  怎么读这张表（「少了一座」有五种病，长得一模一样）："));
		Lines.Add(TEXT("    可行 ≈ 0，挡路理由是名额  → 名额竞争（加权重无效）"));
		Lines.Add(TEXT("    可行很多但选中 ≈ 0        → 打分竞争（调权重）"));
		Lines.Add(TEXT("    选中了、投入大、完成少     → 产能竞争（调成本/产出）"));
		Lines.Add(TEXT("    卡神性回合数很大           → 神性竞争（调神性产出）"));
		Lines.Add(TEXT("    选中 = 0 而可行很多且排位靠前 → 先查权重的**键对不对得上**"));
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 编年史页（M8.5）—— 一份可读的历史
// ---------------------------------------------------------------------------

void SWorldDebugPanel::AppendChronicleLines(TArray<FString>& Lines) const
{
	const FXWWorld& W = World;
	const FChronicle& Book = W.GetChronicle();

	Lines.Add(TEXT("编年史"));

	if (Book.Num() == 0)
	{
		// ⚠️ 空白有两种含义 —— ⭐ 说清楚是哪一种
		Lines.Add(W.GetCurrentTurn() <= 1
			? TEXT("  世界才刚开始，还没有历史。")
			: TEXT("  一件大事都没发生过 —— 这一局很平淡，或者事件没接上。"));
		return;
	}

	// --- ⭐ 先给一份**总览**：⚠️ 这一局到底发生过什么 ---
	{
		Lines.Add(FString::Printf(TEXT("  共 %d 条（第 1 – %d 回合）"),
			Book.Num(), W.GetCurrentTurn()));

		FString Tally;
		for (int32 Index = 0; Index < (int32)EChronicleKind::Num; ++Index)
		{
			const EChronicleKind Kind = (EChronicleKind)Index;
			const int32 Count = Book.CountOf(Kind);
			if (Count > 0)
			{
				Tally += FString::Printf(TEXT("%s %d｜"),
					GetChronicleKindName(Kind), Count);
			}
		}
		Lines.Add(FString::Printf(TEXT("  %s"), *Tally));
		Lines.Add(TEXT(""));
	}

	// --- ⭐⭐ 正文：⚠️ **倒序** —— 最近的大事在最上面 ---
	//
	//   ⭐ 句子是**这里才拼出来的**（M8.5 存的是参数，不是成品句子）——
	//      🔗 M10 会有另一个拼法：⭐⭐ 让那位神用它自己的语气讲同一件事。
	const TArray<FChronicleEntry>& Entries = Book.GetEntries();

	int32 Shown = 0;
	for (int32 Index = Entries.Num() - 1; Index >= 0 && Shown < 60; --Index)
	{
		const FChronicleEntry& Entry = Entries[Index];
		Lines.Add(FString::Printf(TEXT("  第 %4d 回合  %s"),
			Entry.Turn, *XWChronicle::Describe(Entry)));
		++Shown;
	}

	if (Entries.Num() > Shown)
	{
		Lines.Add(FString::Printf(TEXT("  …… 更早还有 %d 条"),
			Entries.Num() - Shown));
	}
}

// ---------------------------------------------------------------------------
// 单位页
// ---------------------------------------------------------------------------
//
// 人是统一实体：在城里是市民，在地图上是单位。
// ⚠️ 2026-09-19 起神**不再**以化身的形式出现在这里（持久化身已删）。
// 此前没有任何一处能一眼看全「场上有哪些单位、各自什么状态」——
// 左栏人物列表只列文明名下的人，一行只有摘要，而且看不到神。
//
// 本页走 XWUnits 查询层，所以「排除谁」是一个参数而不是一处手写判断。
// ---------------------------------------------------------------------------

void SWorldDebugPanel::AppendUnitLines(TArray<FString>& Lines) const
{
	if (!World.IsValid())
	{
		Lines.Add(TEXT("世界还没开局"));
		return;
	}

	const FEntityRegistry& Entities = World.GetEntities();

	// --- 总览 ---
	{
		XWUnits::FUnitFilter All;

		XWUnits::FUnitFilter Mortals;
		Mortals.bExcludeAvatars = true;

		// ⚠️ 持久化身已删（2026-09-19）——⭐ 这一栏现在只会在「拦截」
		//    那一瞬间不为 0（临时场外替身）。⚠️ 留着是为了**看得见**它，
		//    万一哪次替身没撤干净，这里会挂着一个 1。
		XWUnits::FUnitFilter Avatars;
		Avatars.bAvatarsOnly = true;

		XWUnits::FUnitFilter OnMap;
		OnMap.bOnMapOnly = true;

		XWUnits::FUnitFilter Rogue;
		Rogue.bRogueOnly = true;

		Lines.Add(FString::Printf(
			TEXT("总计 %d ｜ 凡人 %d ｜ 神格替身 %d ｜ 在地图上 %d ｜ 失控 %d"),
			XWUnits::Count(Entities, All),
			XWUnits::Count(Entities, Mortals),
			XWUnits::Count(Entities, Avatars),
			XWUnits::Count(Entities, OnMap),
			XWUnits::Count(Entities, Rogue)));
		Lines.Add(TEXT(""));
	}

	// --- 按文明分组列出 ---
	TArray<FCivilizationHandle> Civs;
	Entities.GetAllCivilizations(Civs);

	for (FCivilizationHandle CivHandle : Civs)
	{
		const FCivilization* Civ = Entities.FindCivilization(CivHandle);
		if (!Civ) { continue; }

		XWUnits::FUnitFilter Filter;
		Filter.Civilization = CivHandle;

		TArray<FPersonHandle> Handles;
		XWUnits::Collect(Entities, Filter, Handles);

		Lines.Add(FString::Printf(TEXT("[%s]  %d 个单位"), *Civ->Name, Handles.Num()));

		for (FPersonHandle Handle : Handles)
		{
			const FPerson* Person = Entities.FindPerson(Handle);
			if (!Person) { continue; }

			// 在城里的人没有格子索引，不能拿去转坐标（见 M1.5-R）
			FString Where;
			if (Person->IsOnMap())
			{
				const FHexOffset Offset = World.GetGrid().ToOffset(Person->TileIndex);
				Where = FString::Printf(TEXT("(%d,%d)"), Offset.Col, Offset.Row);
			}
			else
			{
				Where = TEXT("在城里");
			}

			Lines.Add(FString::Printf(
				TEXT("  %s%s %s ｜ %s ｜ %s ｜ 移动 %.1f/%.1f%s%s"),
				Handle == SelectedPerson ? TEXT("> ") : TEXT("  "),
				Person->IsAvatar() ? TEXT("[神]") : TEXT("     "),
				*Person->Name,
				GetSequenceRankName(Person->Rank),
				*Where,
				Person->MovementLeft, Person->MaxMovement,
				Person->IsIncapacitated() ? TEXT(" ｜ 重伤") : TEXT(""),
				Person->bRogue ? TEXT(" ｜ 失控") : TEXT("")));
		}

		Lines.Add(TEXT(""));
	}

	// --- 选中单位的完整属性 ---
	const FPerson* Selected = Entities.FindPerson(SelectedPerson);
	if (!Selected)
	{
		Lines.Add(TEXT("左栏点一个人可以看完整属性与寻路预览"));
		return;
	}

	Lines.Add(TEXT("== 选中单位 =="));
	Lines.Add(FString::Printf(TEXT("%s ｜ %s ｜ 出身 %s"),
		*Selected->Name, GetSequenceRankName(Selected->Rank), *Selected->Origin));

	if (Selected->IsAvatar())
	{
		Lines.Add(TEXT("⚠️ 这是一个神格替身（拦截用的临时场外实体，打完就撤）。"));
		Lines.Add(TEXT("住房、工作地块、途径进度对它没有意义；战斗与人格照常适用。"));
		Lines.Add(TEXT("⚠️ 平时这一条不该出现 —— 出现了说明有替身没撤干净。"));
	}

	Lines.Add(FString::Printf(
		TEXT("理性 %.1f + 绑定 %.1f / 上限 %.1f ｜ 载荷 %.0f%%"),
		Selected->CurrentReason, Selected->BoundReason, Selected->ReasonCapacity,
		Selected->GetDivinityLoadRatio() * 100.0f));

	Lines.Add(FString::Printf(TEXT("生命 %.1f ｜ 移动 %.1f/%.1f ｜ 状态 %s"),
		Selected->CurrentHealth, Selected->MovementLeft, Selected->MaxMovement,
		Selected->IsIncapacitated() ? TEXT("重伤") : TEXT("正常")));

	{
		const FName Pathway = World.GetPathwayOf(SelectedPerson);
		Lines.Add(FString::Printf(TEXT("途径 %s ｜ 进度 %.1f ｜ 技能 %d 项"),
			Pathway.IsNone() ? TEXT("无") : *Pathway.ToString(),
			Selected->PathwayProgress, Selected->Skills.Num()));
	}

	// 选中单位所在处的文字描述，详情里也要用
	FString SelectedWhere = TEXT("在城里");
	if (Selected->IsOnMap())
	{
		const FHexOffset At = World.GetGrid().ToOffset(Selected->TileIndex);
		SelectedWhere = FString::Printf(TEXT("(%d,%d)"), At.Col, At.Row);
	}

	// --- 完整属性（点「展开详情」才显示）---
	//
	// 用户 2026-09-10：「FPerson 已累积到 38 个字段……但是现在的面板里
	// 只显示移动力和位置名字文明，做的太简单了，我需要你把这些信息都展示出来」。
	//
	// 默认收起：38 个字段平铺会把上面的单位列表整个挤出可视区 ——
	// 这正是同日批量统计报告踩过的那个坑（见踩坑日志第九节）。
	if (bShowUnitDetail)
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 身份 --"));
		Lines.Add(FString::Printf(TEXT("名字 %s ｜ 出身 %s"),
			*Selected->Name, *Selected->Origin));
		{
			const FCivilization* OwnerCiv =
				Entities.FindCivilization(Selected->Civilization);
			Lines.Add(FString::Printf(TEXT("文明 %s ｜ 序列 %s%s"),
				OwnerCiv ? *OwnerCiv->Name : TEXT("无主"),
				GetSequenceRankName(Selected->Rank),
				Selected->IsAvatar() ? TEXT("（神格替身）") : TEXT("")));
		}

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 途径与修行 --"));
		{
			const FName Pathway = World.GetPathwayOf(SelectedPerson);
			Lines.Add(FString::Printf(TEXT("途径 %s ｜ 指派 %s ｜ 培养中 %s"),
				Pathway.IsNone() ? TEXT("无") : *Pathway.ToString(),
				Selected->AssignedPathway.IsNone()
					? TEXT("跟文明走") : *Selected->AssignedPathway.ToString(),
				Selected->TrainingPathway.IsNone()
					? TEXT("无") : *Selected->TrainingPathway.ToString()));
			Lines.Add(FString::Printf(TEXT("进度 %.2f ｜ 已过试炼 %d ｜ 途径履历 %d 条"),
				Selected->PathwayProgress, Selected->PassedTrials.Num(),
				Selected->PathwayHistory.Num()));

			FString SkillList;
			for (const FName& Skill : Selected->Skills)
			{
				if (!SkillList.IsEmpty()) { SkillList += TEXT("、"); }
				SkillList += Skill.ToString();
			}
			Lines.Add(FString::Printf(TEXT("技能 %d 项%s%s"),
				Selected->Skills.Num(),
				SkillList.IsEmpty() ? TEXT("") : TEXT("："), *SkillList));
		}

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 人格 --"));
		{
			FString Axes;
			for (int32 i = 0; i < (int32)EPersonalityAxis::Num; ++i)
			{
				if (!Axes.IsEmpty()) { Axes += TEXT("  "); }
				Axes += FString::Printf(TEXT("%s %+.2f"),
					GetPersonalityAxisName((EPersonalityAxis)i),
					Selected->Personality.Get((EPersonalityAxis)i));
			}
			Lines.Add(Axes);
		}

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 理性与神性 --"));
		Lines.Add(FString::Printf(
			TEXT("当前理性 %.2f ｜ 绑定 %.2f ｜ 合计持有 %.2f ｜ 上限 %.2f"),
			Selected->CurrentReason, Selected->BoundReason,
			Selected->GetTotalReasonHeld(), Selected->ReasonCapacity));
		Lines.Add(FString::Printf(
			TEXT("恢复率 %.2f/回合 ｜ 承载神性 %.2f ｜ 载荷 %.0f%%"),
			Selected->ReasonRecoveryRate, Selected->GetHeldDivinity(),
			Selected->GetDivinityLoadRatio() * 100.0f));
		Lines.Add(FString::Printf(TEXT("神性压力 %s（水位 %.0f%%）"),
			GetThresholdBandName(Selected->DivinityStrain.GetBand()),
			Selected->DivinityStrain.GetRatio() * 100.0f));

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 状态 --"));
		Lines.Add(FString::Printf(TEXT("失控 %s ｜ 半疯 %s%s ｜ 沐浴恩典 %s ｜ 神话形态 %s"),
			Selected->bRogue ? TEXT("是") : TEXT("否"),
			Selected->bMaddened ? TEXT("是") : TEXT("否"),
			Selected->bMaddened && !Selected->MaddenedBy.IsNone()
				? *FString::Printf(TEXT("（%s）"), *Selected->MaddenedBy.ToString())
				: TEXT(""),
			Selected->bBathedInGrace ? TEXT("是") : TEXT("否"),
			Selected->bMythicFormActive ? TEXT("是") : TEXT("否")));
		{
			const FGod* BelievedGod = World.GetGods().Find(Selected->BelievedGod);
			Lines.Add(FString::Printf(TEXT("所信之神 %s"),
				BelievedGod ? *BelievedGod->Name : TEXT("无")));
		}

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 战斗与移动 --"));
		Lines.Add(FString::Printf(TEXT("生命 %.1f ｜ %s ｜ 移动 %.1f / %.1f"),
			Selected->CurrentHealth,
			Selected->IsIncapacitated() ? TEXT("重伤倒地") : TEXT("能站着"),
			Selected->MovementLeft, Selected->MaxMovement));
		Lines.Add(FString::Printf(TEXT("状态 %s ｜ 位置 %s"),
			Selected->IsOnMap() ? TEXT("在地图上") : TEXT("在城里"),
			*SelectedWhere));

		Lines.Add(TEXT(""));
		Lines.Add(TEXT("-- 归属 --"));
		{
			const FCityHandle City = World.GetCities().GetCityOf(SelectedPerson);
			const FCity* CityData = World.GetCities().Find(City);
			const FLaborHolding* Held = World.GetLaborLedger().Find(SelectedPerson);
			Lines.Add(FString::Printf(TEXT("所属城市 %s ｜ 劳力占用 %s"),
				CityData ? *CityData->Name : TEXT("无"),
				Held ? *Held->Holder.ToString() : TEXT("空闲")));
			if (Held && !Held->Reason.IsEmpty())
			{
				Lines.Add(FString::Printf(TEXT("占用理由 %s"), *Held->Reason));
			}
		}

		// --- ⭐ 脚下这一格（2026-09-11）---
		//
		// ⚠️ 加这一段是为了**人工验收砍伐与道路** —— 站在哪种地貌上、
		//    有没有路、旁边有没有河，面板上原先一个字都看不到。
		if (Selected->IsOnMap())
		{
			const FTile& Here = World.GetMap().GetTile(Selected->TileIndex);

			Lines.Add(TEXT(""));
			Lines.Add(TEXT("-- 脚下这一格 --"));
			// ⚠️ 地形名在 `MapGenBatchStats.cpp` 里是文件内的静态函数，导不出来 ——
			//    ⭐ 面板自带一份短表，够用就行。
			auto TerrainName = [](ETerrainType T) -> const TCHAR*
			{
				switch (T)
				{
				case ETerrainType::Grassland: return TEXT("草原");
				case ETerrainType::Plains:    return TEXT("平原");
				case ETerrainType::Desert:    return TEXT("沙漠");
				case ETerrainType::Tundra:    return TEXT("苔原");
				case ETerrainType::Snow:      return TEXT("雪原");
				case ETerrainType::Coast:     return TEXT("海岸");
				case ETerrainType::Ocean:     return TEXT("大洋");
				case ETerrainType::Lake:      return TEXT("湖泊");
				default:                      return TEXT("？");
				}
			};
			auto FeatureName = [](EFeatureType F) -> const TCHAR*
			{
				switch (F)
				{
				case EFeatureType::None:        return TEXT("无地貌");
				case EFeatureType::Forest:      return TEXT("森林");
				case EFeatureType::Rainforest:  return TEXT("雨林");
				case EFeatureType::Marsh:       return TEXT("沼泽");
				case EFeatureType::Oasis:       return TEXT("绿洲");
				case EFeatureType::Ice:         return TEXT("冰");
				case EFeatureType::Floodplains: return TEXT("泛滥平原");
				case EFeatureType::Reef:        return TEXT("礁石");
				default:                        return TEXT("？");
				}
			};
			auto ElevationName = [](EElevationType E) -> const TCHAR*
			{
				switch (E)
				{
				case EElevationType::Flat:      return TEXT("平地");
				case EElevationType::Hills:     return TEXT("丘陵");
				case EElevationType::Mountains: return TEXT("山脉");
				default:                        return TEXT("？");
				}
			};

			Lines.Add(FString::Printf(
				TEXT("%s ｜ %s ｜ %s ｜ 道路 %s ｜ 临河 %s ｜ 改良 %s"),
				TerrainName(Here.Terrain),
				ElevationName(Here.Elevation),
				FeatureName(Here.Feature),
				Here.bHasRoad != 0 ? TEXT("有") : TEXT("无"),
				Here.IsAdjacentToRiver() ? TEXT("是") : TEXT("否"),
				Here.Improvement.IsValid()
					? (XWImprovements::Find(Here.Improvement)
						? *XWImprovements::Find(Here.Improvement)->DisplayName
						: TEXT("?"))
					: TEXT("无")));

			// ⭐ 「现在能做哪些动作」—— 直接问单位动作层，面板不自己判
			TArray<EUnitAction> Actions;
			XWUnitAction::GetAvailable(SelectedPerson, World, Actions);

			FString Available;
			for (EUnitAction Action : Actions)
			{
				Available += FString::Printf(TEXT("%s "), GetUnitActionName(Action));
			}
			Lines.Add(FString::Printf(TEXT("能做的动作：%s"),
				Actions.Num() > 0 ? *Available : TEXT("（没有）")));
		}
	}

	// --- 寻路预览 ---
	//
	// 用户 2026-09-10：「移动力只有 2.0，每次移动一个格子就耗尽了，
	// 无法手动验证稍远一些的自动寻路」。
	//
	// 所以这里**不受移动力预算限制**地算一条完整路线出来给人看 ——
	// 只显示不移动，游戏规则一点没改。点地图选目标格。
	if (Selected->IsOnMap() && PathPreviewGoal != INDEX_NONE
		&& World.GetGrid().IsValidIndex(PathPreviewGoal))
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("== 寻路预览（只看不动）=="));

		const FHexOffset GoalOffset = World.GetGrid().ToOffset(PathPreviewGoal);
		const int32 Straight = World.GetGrid().GetDistance(
			Selected->TileIndex, PathPreviewGoal);

		const FPathResult Full = World.PlanPath(SelectedPerson, PathPreviewGoal,
			/*bRespectMovementBudget*/ false);
		const FPathResult Budgeted = World.PlanPath(SelectedPerson, PathPreviewGoal,
			/*bRespectMovementBudget*/ true);

		Lines.Add(FString::Printf(TEXT("目标 (%d,%d) ｜ 直线距离 %d 格"),
			GoalOffset.Col, GoalOffset.Row, Straight));

		if (Full.bSuccess)
		{
			Lines.Add(FString::Printf(
				TEXT("完整路线 %d 步 ｜ 总消耗 %.1f ｜ 绕路 %+d 格"),
				Full.GetStepCount(), Full.TotalCost,
				Full.GetStepCount() - Straight));

			// 逐格列出，最多前 20 格 —— 再多这一栏就没法看了
			FString Route;
			const int32 Shown = FMath::Min(Full.Tiles.Num(), 20);
			for (int32 i = 0; i < Shown; ++i)
			{
				const FHexOffset Step = World.GetGrid().ToOffset(Full.Tiles[i]);
				Route += FString::Printf(TEXT("(%d,%d)"), Step.Col, Step.Row);
				if (i + 1 < Shown) { Route += TEXT(" -> "); }
			}
			if (Full.Tiles.Num() > Shown)
			{
				Route += FString::Printf(TEXT(" ... 共 %d 格"), Full.Tiles.Num());
			}
			Lines.Add(Route);
		}
		else
		{
			Lines.Add(TEXT("走不到 —— 目标不可通行，或被地形完全隔开"));
		}

		Lines.Add(FString::Printf(TEXT("本回合能走到第 %d 步（移动力 %.1f）"),
			Budgeted.bSuccess ? Budgeted.GetStepCount() : 0,
			Selected->MovementLeft));
	}
	else if (Selected->IsOnMap())
	{
		Lines.Add(TEXT(""));
		Lines.Add(TEXT("在地图上按住 Shift 点一格，这里会给出到那一格的完整路线"));
	}
}


FReply SWorldDebugPanel::OnBuyTileClicked()
{
	const FCityHandle City = GetSelectedCity();
	if (!World.GetCities().Find(City))
	{
		LastActionMessage = TEXT("还没有城市");
		RefreshCityView();
		return FReply::Handled();
	}

	const int32 Tile = XWBorders::FindBestPurchasableTile(World, City);
	if (Tile == INDEX_NONE)
	{
		LastActionMessage = TEXT("没有可购的地块（三环内都有主了，或都不相邻）");
		RefreshCityView();
		return FReply::Handled();
	}

	const float Price = XWBorders::GetTileGoldCost(World, City, Tile);
	const XWBorders::EPurchaseResult Result =
		XWBorders::PurchaseTile(World, City, Tile);

	const FHexOffset At = World.GetGrid().ToOffset(Tile);
	LastActionMessage = FString::Printf(TEXT("购地 (%d,%d) 价 %.0f 金：%s"),
		At.Col, At.Row, Price, XWBorders::GetPurchaseResultName(Result));

	RefreshCityView();
	RefreshMapTexture();
	RefreshStatus();
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
