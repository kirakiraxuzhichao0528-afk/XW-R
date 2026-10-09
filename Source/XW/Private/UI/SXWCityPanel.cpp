// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCityPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/BuildingTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "World/CityGrowth.h"
#include "World/Improving.h"
#include "World/Observation.h"
#include "World/ProductionQueue.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWCityPanel"

FString FXWCityPanelData::EntrySignature() const
{
	FString S = City.ToString();
	for (const FXWCityPanelEntry& E : Entries) { S += FString::Printf(TEXT("|%s:%s:%d:%s"), *E.Group, *E.Label, E.bEnabled ? 1 : 0, *E.Reason); }
	for (const FString& N : Notes) { S += TEXT("|") + N; }
	return S;
}

// ---------------------------------------------------------------------------
// 现算面板
// ---------------------------------------------------------------------------

void XWCityPanel::Build(const FXWWorld& World, FCityHandle Handle, FCivilizationHandle Viewer, FXWCityPanelData& Out)
{
	Out = FXWCityPanelData();
	const FCity* City = World.GetCities().Find(Handle);
	if (!City || !Viewer.IsSet() || City->Civilization != Viewer) { return; }   // 别国城不出面板（用户 2026-10-09 定甲）
	const FCityObservation Obs = XWObserve::ObserveCity(World, Handle);
	Out.bValid = true;
	Out.City = Handle;
	Out.Name = City->Name;
	Out.Population = Obs.Population;
	Out.bCapital = City->bIsCapital;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		Out.Yields += FString::Printf(TEXT("%s%s %.0f"), Out.Yields.IsEmpty() ? TEXT("") : TEXT(" · "), GetYieldName((EYieldType)Y), Obs.Yields.Get((EYieldType)Y));
	}
	const float Production = Obs.Yields.Get(EYieldType::Production);

	// 长人：余粮 = 食物 − 人口 × 每人吃的，有余粮再乘住房倍率（安宁度、忠诚度的倍率不算，所以写「约」）
	float Surplus = Obs.Yields.Get(EYieldType::Food) - Obs.Population * World.GrowthParams.FoodPerCitizen;
	if (Surplus > 0.0f) { Surplus *= XWCityGrowth::GetHousingGrowthMultiplier(Obs.Population, Obs.Housing, World.GrowthParams); }
	Out.Growth = FString::Printf(TEXT("食物 %.0f / %.0f · 每回合 %+.1f"), Obs.Food, Obs.FoodNeeded, Surplus);
	Out.Growth += Surplus > 0.0f ? FString::Printf(TEXT(" · 约 %d 回合长一人"), FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, Obs.FoodNeeded - Obs.Food) / Surplus)))
		: Surplus < 0.0f ? FString(TEXT(" · 存粮在减少")) : FString(TEXT(" · 不长人"));
	Out.Housing = FString::Printf(TEXT("住房 %.0f · 人口 %d"), Obs.Housing, Obs.Population);

	auto TurnsText = [Production](float Remaining)
	{
		return Production > 0.0f ? FString::Printf(TEXT("%d 回合"), FMath::Max(1, FMath::CeilToInt(Remaining / Production))) : FString(TEXT("生产力为 0"));
	};

	// 在建（队首）与撤下
	if (Obs.Queue.Num() > 0)
	{
		const FProductionItem& Item = Obs.Queue[0];
		Out.Current = FString::Printf(TEXT("在建：%s（%.0f / %.0f）· 还要 %s"), *Item.Describe(), Item.AccumulatedProduction, Item.ProductionCost, *TurnsText(Item.GetRemaining()));
		Out.CurrentProgress = Item.ProductionCost > 0.0f ? FMath::Clamp(Item.AccumulatedProduction / Item.ProductionCost, 0.0f, 1.0f) : 0.0f;
		FXWCityPanelEntry& Dequeue = Out.Entries.AddDefaulted_GetRef();
		Dequeue.Group = TEXT("在建");
		Dequeue.Label = TEXT("撤下（进度存着，以后再排接着造）");
		Dequeue.bHasCommand = true;
		Dequeue.Command.Verb = ECommandVerb::Dequeue;
		Dequeue.Command.Issuer = Obs.Issuer;
		Dequeue.Command.City = Handle;
		Dequeue.Command.Slot = 0;
		const FCommandResult Check = XWCommand::Check(World, Dequeue.Command);
		Dequeue.bEnabled = Check.bOk;
		Dequeue.Reason = Check.bOk ? FString() : Check.Text;
	}
	else { Out.Current = TEXT("没有在建的"); }

	// 可建列表：区域（放置在 A-8b）
	for (const FPlacementParts& Parts : Obs.DistrictSites)
	{
		if (Parts.Tiles.Num() == 0) { continue; }
		const FProductionItem Item = XWProduction::MakeDistrictItem(Parts.DistrictType, Parts.Tiles[0]);
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		E.Group = TEXT("区域");
		E.Label = FString::Printf(TEXT("%s · %.0f · %s"), GetDistrictTypeName(Parts.DistrictType), Item.ProductionCost, *TurnsText(Item.ProductionCost));
		E.bEnabled = true;
		E.bPlace = true;   // 点了进入放置模式（A-8b）
		E.PlaceDistrict = Parts.DistrictType;
		E.PlaceTiles = Parts.Tiles;
		E.Command.Verb = ECommandVerb::EnqueueDistrict;
		E.Command.Issuer = Obs.Issuer;
		E.Command.City = Handle;
		E.Command.Id = FName(GetDistrictTypeId(Parts.DistrictType));
		E.Hint = FString::Printf(TEXT("能放 %d 格"), Parts.Tiles.Num());
	}
	// 建筑、修复：直接排
	for (const FXWCommand& C : Obs.Actions)
	{
		if (C.Verb == ECommandVerb::EnqueueBuilding)
		{
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			const FProductionItem Item = XWProduction::MakeBuildingItem(C.Id, World.GetDistricts().GetDistrictAt(C.Tile));
			const float Saved = XWProduction::GetShelvedProgress(*City, Item);
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Group = TEXT("建筑");
			E.Label = FString::Printf(TEXT("%s · %.0f · %s%s"), Def ? *Def->DisplayName : *C.Id.ToString(), Item.ProductionCost, *TurnsText(Item.ProductionCost - Saved),
				Saved > 0.0f ? *FString::Printf(TEXT("（存着 %.0f）"), Saved) : TEXT(""));
			E.bEnabled = true;
			E.bHasCommand = true;
			E.Command = C;
		}
		else if (C.Verb == ECommandVerb::EnqueueRepair)
		{
			const float Cost = XWImprove::GetRepairCost(World, Handle);
			const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Group = TEXT("修复");
			E.Label = FString::Printf(TEXT("修 [%d, %d] 的改良 · %.0f · %s"), O.Col, O.Row, Cost, *TurnsText(Cost));
			E.bEnabled = true;
			E.bHasCommand = true;
			E.Command = C;
		}
	}
	// 构筑神迹（放置在 A-8b）
	for (const FPlacementParts& Parts : Obs.WonderSites)
	{
		const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
		if (!Def || Parts.Tiles.Num() == 0) { continue; }
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		E.Group = TEXT("构筑神迹");
		E.Label = FString::Printf(TEXT("%s · %.0f · %s"), *Def->DisplayName, Def->ProductionCost, *TurnsText(Def->ProductionCost));
		E.bEnabled = true;
		E.bPlace = true;   // 点了进入放置模式（A-8b）
		E.PlaceWonder = Parts.Wonder;
		E.PlaceTiles = Parts.Tiles;
		E.Command.Verb = ECommandVerb::EnqueueWonder;
		E.Command.Issuer = Obs.Issuer;
		E.Command.City = Handle;
		E.Command.Id = Parts.Wonder;
		E.Hint = FString::Printf(TEXT("能放 %d 格"), Parts.Tiles.Num());
	}
	// 购买页（A-8c）：本城每个区域上的建筑 + 队列里排着的构筑神迹，× 购买域里的货币；买得起的亮，买不起的灰着写差多少（用户定甲），
	// 别的原因（已建、缺前置）不列。价格同指令层：建筑按整项，排着的构筑神迹按剩余
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		Out.Treasury = Civ ? FString::Printf(TEXT("国库：金币 %.0f · 信仰 %.0f"), Civ->GetTreasury(EYieldType::Gold), Civ->GetTreasury(EYieldType::Faith)) : FString();
		struct FBuyRef { FName Id; int32 Tile; FProductionItem Item; FString Name; };
		TArray<FBuyRef> Refs;
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(Handle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D) { continue; }
			for (const FBuildingDef& Def : XWBuilding::GetAll())
			{
				if (Def.RequiredDistrict == D->Type) { Refs.Add({ Def.Id, D->TileIndex, XWProduction::MakeBuildingItem(Def.Id, DH), Def.DisplayName }); }
			}
		}
		for (const FProductionItem& Q : City->ProductionQueue)
		{
			if (Q.Type != EProductionItemType::Wonder) { continue; }
			const FWonderDef* Def = XWWonder::Find(Q.BuildingId);
			Refs.Add({ Q.BuildingId, Q.TargetTile, Q, Def ? Def->DisplayName : Q.BuildingId.ToString() });
		}
		for (const EPurchaseCurrency Currency : { EPurchaseCurrency::Gold, EPurchaseCurrency::Faith })
		{
			for (const FBuyRef& R : Refs)
			{
				if (!XWProduction::IsPurchasableWith(R.Item, Currency)) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Purchase;
				C.Issuer = Obs.Issuer;
				C.City = Handle;
				C.Id = R.Id;
				C.Tile = R.Tile;
				C.Slot = (int32)Currency;
				const FCommandResult Check = XWCommand::Check(World, C);
				if (!Check.bOk && Check.Code != TEXT("NotEnoughCurrency")) { continue; }
				const float Price = XWProduction::GetPurchasePrice(R.Item, Currency, World.DistrictParams);
				const EYieldType Yield = Currency == EPurchaseCurrency::Gold ? EYieldType::Gold : EYieldType::Faith;
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				E.bBuy = true;
				E.Group = GetYieldName(Yield);
				E.Label = FString::Printf(TEXT("%s · %s %.0f"), *R.Name, GetYieldName(Yield), Price);
				E.bEnabled = Check.bOk;
				E.Reason = Check.bOk ? FString() : FString::Printf(TEXT("还差 %.0f %s"), Price - (Civ ? Civ->GetTreasury(Yield) : 0.0f), GetYieldName(Yield));
				E.bHasCommand = true;
				E.Command = C;
			}
		}
	}

	// 排不了的原因（比如「一次只排一项」）
	for (const FObservedUnavailable& U : Obs.Unavailable)
	{
		if (U.Verb == ECommandVerb::EnqueueDistrict || U.Verb == ECommandVerb::EnqueueBuilding || U.Verb == ECommandVerb::EnqueueWonder || U.Verb == ECommandVerb::EnqueueRepair)
		{
			Out.Notes.AddUnique(U.Text);
		}
	}
}

FString XWCityPanel::Describe(const FXWCityPanelData& D)
{
	if (!D.bValid) { return TEXT("没有选中本国的城"); }
	FString S = FString::Printf(TEXT("%s｜人口 %d%s\n  %s\n  %s\n  %s\n  %s\n  %s"), *D.Name, D.Population, D.bCapital ? TEXT("｜首都") : TEXT(""), *D.Yields, *D.Growth, *D.Housing, *D.Current, *D.Treasury);
	for (int32 I = 0; I < D.Entries.Num(); ++I)
	{
		const FXWCityPanelEntry& E = D.Entries[I];
		S += FString::Printf(TEXT("\n  %d %s[%s][%s] %s%s%s"), I, E.bBuy ? TEXT("购买") : TEXT(""), *E.Group, E.bEnabled ? TEXT("亮") : TEXT("灰"), *E.Label, E.bEnabled ? TEXT("") : *(TEXT("：") + E.Reason),
			E.bPlace ? *FString::Printf(TEXT("（选格：%s）"), *FString::JoinBy(E.PlaceTiles, TEXT(" "), [](int32 T) { return FString::FromInt(T); })) : TEXT(""));
	}
	for (const FString& N : D.Notes) { S += TEXT("\n  · ") + N; }
	return S;
}

// ---------------------------------------------------------------------------
// 界面
// ---------------------------------------------------------------------------

namespace
{
	constexpr float CityPanelWidth = 400.0f;

	TSharedRef<SWidget> CityPanelLine(TFunction<FString()> Text, EXWFontSize Size, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text_Lambda([Text]() { return FText::FromString(Text()); })
			.Font(FXWStyle::Font(Size))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}
}

void SXWCityPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnEntry = InArgs._OnEntry;
	TFunction<const FXWCityPanelData*()> Get = DataGetter;
	auto Field = [Get](TFunction<FString(const FXWCityPanelData&)> F) { return [Get, F]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return D && D->bValid ? F(*D) : FString(); }; };
	auto MakeTab = [this](const FText& Label, int32 Index, const FText& Why) -> TSharedRef<SWidget>
	{
		const bool bReady = Index >= 0;   // 还没做的页 Index = -1：灰着写在哪一步做
		return SNew(SXWButton)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Text(Label)
			.bSelected_Lambda([this, Index]() { return Tab == Index; })
			.IsEnabled(bReady)
			.DisabledReason(Why)
			.OnClicked_Lambda([this, Index]() { if (Index >= 0 && Tab != Index) { Tab = Index; RebuildEntries(); } });
	};
	const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(CityPanelWidth)
		[
			SNew(SXWPanel)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SVerticalBox)
				// 头部：城名 · 人口 · 首都
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
					[
						SNew(STextBlock)
						.Text_Lambda([F = Field([](const FXWCityPanelData& D) { return D.Name; })]() { return FText::FromString(F()); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10.0f, 0.0f, 0.0f, 3.0f)
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return FString::Printf(TEXT("人口 %d%s"), D.Population, D.bCapital ? TEXT(" · 首都") : TEXT("")); }), EXWFontSize::Caption, XWColors::PaperDim)
					]
				]
				// 页签：这一步只有「产出」
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(LOCTEXT("TabYield", "产出"), 0, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(LOCTEXT("TabBuy", "购买"), 1, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(LOCTEXT("TabPeople", "人"), -1, LOCTEXT("TabPeopleLater", "人这一页在 A-8d 做")) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeTab(LOCTEXT("TabDefense", "城防"), -1, LOCTEXT("TabDefenseLater", "城防页在 A-8e 做")) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				// 购买页：国库（A-8c）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.Visibility_Lambda([this]() { return Tab == 1 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Treasury; }), EXWFontSize::Body, XWColors::GoldHi)
					]
				]
				// 产出、长人、住房（产出页）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return Tab == 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight() [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Yields; }), EXWFontSize::Caption, XWColors::Paper) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Growth; }), EXWFontSize::Caption, XWColors::Paper) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Housing; }), EXWFontSize::Caption, XWColors::PaperDim) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				]
				// 在建与进度条（两页都看得到：买东西时也要知道在造什么）
				+ SVerticalBox::Slot().AutoHeight() [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Current; }), EXWFontSize::Body, XWColors::GoldHi) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.HeightOverride(5.0f)
					.Visibility_Lambda([Get]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return D && D->CurrentProgress >= 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SOverlay)
						+ SOverlay::Slot() [ SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::GoldFaint) ]
						+ SOverlay::Slot().HAlign(HAlign_Left)
						[
							SNew(SBox)
							.WidthOverride_Lambda([Get]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return FOptionalSize(D ? FMath::Clamp(D->CurrentProgress, 0.0f, 1.0f) * (CityPanelWidth - 32.0f) : 0.0f); })
							[
								SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::Gold)
							]
						]
					]
				]
				// 撤下与可建列表（分组，换了才重建）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.MaxDesiredHeight(380.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(EntryBox, SVerticalBox)
						]
					]
				]
			]
		]
	];
	RebuildEntries();
}

void SXWCityPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWCityPanelData* D = DataGetter ? DataGetter() : nullptr;
	const FString Signature = D && D->bValid ? D->EntrySignature() : FString();
	if (Signature != BuiltSignature) { RebuildEntries(); }
}

void SXWCityPanel::RebuildEntries()
{
	if (!EntryBox.IsValid()) { return; }
	EntryBox->ClearChildren();
	const FXWCityPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D && D->bValid ? D->EntrySignature() : FString();
	if (!D || !D->bValid) { return; }
	TSharedPtr<SWrapBox> Row;
	FString Group;
	for (int32 I = 0; I < D->Entries.Num(); ++I)
	{
		const FXWCityPanelEntry& E = D->Entries[I];
		if (E.bBuy != (Tab == 1)) { continue; }   // 只画当前页的项（A-8c）
		if (!Row.IsValid() || E.Group != Group)
		{
			Group = E.Group;
			if (Group != TEXT("在建"))   // 撤下紧跟在在建那一行下面，不另起标题
			{
				EntryBox->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 2.0f)
				[
					SNew(STextBlock).Text(FText::FromString(Group)).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(XWColors::Gold)
				];
			}
			EntryBox->AddSlot().AutoHeight()
			[
				SAssignNew(Row, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 6.0f))
			];
		}
		Row->AddSlot()
		[
			SNew(SXWButton)
			.Kind(EXWButtonKind::Secondary)
			.FontSize(EXWFontSize::Caption)
			.Text(FText::FromString(E.Label))
			.IsEnabled(E.bEnabled)
			.DisabledReason(FText::FromString(E.Reason))
			.OnClicked_Lambda([this, I]() { OnEntry.ExecuteIfBound(I); })
		];
	}
	if (Tab == 1 && !D->Entries.ContainsByPredicate([](const FXWCityPanelEntry& E) { return E.bBuy; }))
	{
		EntryBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock).Text(LOCTEXT("NothingToBuy", "没有能买的（区域不能买；构筑神迹要先排进队列）")).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
		];
	}
	for (const FString& N : (Tab == 0 ? D->Notes : TArray<FString>()))
	{
		EntryBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock).Text(FText::FromString(N)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
		];
	}
}

#undef LOCTEXT_NAMESPACE
