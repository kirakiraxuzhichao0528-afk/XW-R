// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCraftPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementTypes.h"
#include "World/Crafting.h"
#include "World/EquipmentTypes.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Observation.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


FString FXWCraftData::Signature() const
{
	FString S = Title + Need + Strategic + Preview + Why + FString::Printf(TEXT("%d%d%.3f"), bCanStart ? 1 : 0, OpenSlot, Chance);
	for (const FXWCraftCard& C : Cards) { S += C.Title + (C.bSelected ? TEXT("*") : TEXT("")) + (C.bReady ? TEXT("") : TEXT("x")); }
	for (const TArray<FXWCraftItemRow>* List : { &Picks, &Options }) { for (const FXWCraftItemRow& R : *List) { S += R.Label + TEXT("|"); } }
	for (const FXWCraftLuxury& L : Luxuries) { S += L.Label + (L.bSelected ? TEXT("*") : TEXT("")); }
	return S;
}

namespace
{
	/** 安抚物的种类名（种类表中文名）；不是安抚物返回空 */
	FString CraftKindOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FAppeasementKindDef* K = It ? XWAppeasementKinds::Find(It->DefId) : nullptr;
		return K ? K->Name : FString();
	}

	/** 同上，种类 Id（比对用） */
	FName CraftKindIdOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FAppeasementKindDef* K = It ? XWAppeasementKinds::Find(It->DefId) : nullptr;
		return K ? K->Id : NAME_None;
	}

	/** 首都库里能顶第 Slot 件的：种类对得上、品级是保底或高一档、别的件没挑的；保底的在前 */
	void CraftCandidates(const FXWWorld& World, const FCraftParts& Parts, const FEquipmentDef& Def, const TArray<FItemHandle>& Picks, int32 Slot, TArray<FItemHandle>& Out)
	{
		Out.Reset();
		if (!Def.AppeasementKindIds.IsValidIndex(Slot)) { return; }
		for (FItemHandle H : Parts.Appeasements)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (!It || CraftKindIdOf(World, H) != Def.AppeasementKindIds[Slot]) { continue; }
			const int32 Over = (int32)It->Tier - Parts.BaseTier;
			if (Over < 0 || Over > 1) { continue; }
			if (Picks.Contains(H) && Picks.IndexOfByKey(H) != Slot) { continue; }
			Out.Add(H);
		}
		Out.StableSort([&World](const FItemHandle& A, const FItemHandle& B) { return World.Items.Find(A)->Tier < World.Items.Find(B)->Tier; });
	}

	EAttribute CraftTopAttribute(const FEquipmentDef& Def)
	{
		int32 Best = 0;
		for (int32 A = 1; A < (int32)EAttribute::Num; ++A) { if (Def.Bonus[A] > Def.Bonus[Best]) { Best = A; } }
		return (EAttribute)Best;
	}

	FString CraftResourceName(FName Id)
	{
		const FResourceDefinition* R = XWResources::Find(Id);
		return R ? R->DisplayName : Id.ToString();
	}

	/** 默认的单子：安抚物按种类挑保底品级的，奇珍挑偏向对得上的、没有就存量最多的（同 AI，`Rules.cpp` 打造） */
	void CraftDefaultOrder(const FXWWorld& World, const FCraftParts& Parts, const FCivilization& Civ, const FEquipmentDef& Def, TArray<FItemHandle>& OutPicks, FName& OutLuxury)
	{
		OutPicks.Reset();
		OutPicks.SetNum(Def.AppeasementKinds.Num());
		for (int32 Slot = 0; Slot < OutPicks.Num(); ++Slot)
		{
			TArray<FItemHandle> Can;
			CraftCandidates(World, Parts, Def, OutPicks, Slot, Can);
			for (FItemHandle H : Can)
			{
				if ((int32)World.Items.Find(H)->Tier == Parts.BaseTier && !OutPicks.Contains(H)) { OutPicks[Slot] = H; break; }
			}
		}
		const EAttribute Top = CraftTopAttribute(Def);
		OutLuxury = NAME_None;
		bool bMatch = false;
		float Stock = -1.0f;
		for (FName L : Parts.Luxuries)
		{
			const float Have = Civ.GetStockpile(L);
			if (Have < Def.LuxuryUnits) { continue; }
			const FEquipmentSetDef* Set = XWEquipment::FindSetForResource(L);
			const bool bThis = Set && Set->BiasAttribute == Top;
			if (OutLuxury.IsNone() || (bThis && !bMatch) || (bThis == bMatch && Have > Stock)) { OutLuxury = L; bMatch = bThis; Stock = Have; }
		}
	}

	FCraftOrder CraftOrderOf(FName Equipment, const TArray<FItemHandle>& Picks, FName Luxury)
	{
		FCraftOrder Order;
		Order.Equipment = Equipment;
		Order.Appeasements = Picks;
		Order.Luxury = Luxury;
		return Order;
	}
}

FString XWCraftPanel::CanOpen(const FXWWorld& World, FCityHandle City)
{
	const FCityObservation Obs = XWObserve::ObserveCity(World, City);
	return Obs.Craft.bListed ? FString() : XWText::Str(TEXT("CraftPanel.CannotCraft"));
}

void XWCraftPanel::SelectEquipment(const FXWWorld& World, FXWCraftState& State, FName Equipment)
{
	State.Equipment = Equipment;
	State.OpenSlot = INDEX_NONE;
	State.Picks.Reset();
	State.Luxury = NAME_None;
	const FCity* City = World.GetCities().Find(State.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	const FEquipmentDef* Def = XWEquipment::Find(Equipment);
	if (!Civ || !Def) { return; }
	const FCityObservation Obs = XWObserve::ObserveCity(World, State.City);
	CraftDefaultOrder(World, Obs.Craft, *Civ, *Def, State.Picks, State.Luxury);
}

void XWCraftPanel::Build(const FXWWorld& World, const FXWCraftState& State, FXWCraftData& Out)
{
	Out = FXWCraftData();
	const FCity* City = World.GetCities().Find(State.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!Civ) { return; }
	const FCityObservation Obs = XWObserve::ObserveCity(World, State.City);
	const FCraftParts& Parts = Obs.Craft;
	if (!Parts.bListed) { return; }
	Out.bValid = true;
	FDistrictHandle District;
	XWProject::CanStart(World, State.City, Parts.Project, &District);
	const FProjectDef* Project = XWProject::Find(Parts.Project);
	const FString TierName = GetAppeasementTierName((EAppeasementTier)FMath::Max(0, Parts.BaseTier));
	Out.Title = XWText::Fmt(TEXT("CraftPanel.Title"), TEXT("City"), FText::FromString(City->Name), TEXT("Tier"), FText::FromString(TierName), TEXT("Turns"), XWText::Int(Project ? Project->Turns : 0));

	// 装备卡：解锁了的图纸，按默认挑法凑一张单子检查，凑不出的灰着写原因
	for (FName Id : Parts.Equipment)
	{
		const FEquipmentDef* Def = XWEquipment::Find(Id);
		if (!Def) { continue; }
		FXWCraftCard Card;
		Card.Id = Id;
		Card.bSelected = Id == State.Equipment;
		Card.Title = FString::Printf(TEXT("%s · %s"), *Def->Name, GetEquipSlotName(Def->Slot));
		FString Bonus;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (Def->Bonus[A] != 0.0f) { Bonus += FString::Printf(TEXT("%s%s %.1f"), Bonus.IsEmpty() ? TEXT("") : TEXT(" "), GetAttributeName((EAttribute)A), Def->Bonus[A]); }
		}
		Card.Detail = XWText::Fmt(TEXT("CraftPanel.CardDetail"), TEXT("Bonus"), FText::FromString(Bonus), TEXT("Appeasements"), XWText::Int(Def->Appeasements),
			TEXT("Kinds"), FText::FromString(FString::Join(Def->AppeasementKinds, *XWText::Str(TEXT("Common.ListSep")))), TEXT("Luxury"), XWText::Int(Def->LuxuryUnits), TEXT("Strategic"), XWText::Int(Def->StrategicUnits), TEXT("Gold"), XWText::Num(XWCrafting::GetGoldCost(Id)));
		TArray<FItemHandle> Picks;
		FName Luxury;
		CraftDefaultOrder(World, Parts, *Civ, *Def, Picks, Luxury);
		TArray<FString> Missing;   // 凑不出先说缺什么：哪种安抚物、奇珍
		for (int32 Slot = 0; Slot < Picks.Num(); ++Slot) { if (!Picks[Slot].IsSet() && Def->AppeasementKinds.IsValidIndex(Slot)) { Missing.AddUnique(XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(Def->AppeasementKinds[Slot]))); } }
		if (Missing.Num() > 0) { Card.Why = XWText::Fmt(TEXT("CraftPanel.MissingKinds"), TEXT("Kinds"), FText::FromString(FString::Join(Missing, *XWText::Str(TEXT("Common.ListSep")))), TEXT("Tier"), FText::FromString(TierName)); }
		else if (Luxury.IsNone()) { Card.Why = XWText::Fmt(TEXT("CraftPanel.NoLuxurySet"), TEXT("Units"), XWText::Int(Def->LuxuryUnits)); }
		else
		{
			const ECraftCheck Check = XWCrafting::Check(World, State.City, District, CraftOrderOf(Id, Picks, Luxury));
			Card.Why = Check == ECraftCheck::Ok ? FString() : FString(XWCrafting::GetCheckName(Check));
		}
		Card.bReady = Card.Why.IsEmpty();
		Out.Cards.Add(Card);
	}
	const FEquipmentDef* Def = XWEquipment::Find(State.Equipment);
	if (!Def) { Out.Why = Out.Cards.Num() > 0 ? XWText::Str(TEXT("CraftPanel.PickEquipment")) : XWText::Str(TEXT("CraftPanel.NoBlueprint")); return; }

	// 安抚物
	Out.Need = XWText::Fmt(TEXT("CraftPanel.Need"), TEXT("Count"), XWText::Int(Def->Appeasements), TEXT("Kinds"), FText::FromString(FString::Join(Def->AppeasementKinds, *XWText::Str(TEXT("Common.ListSep")))), TEXT("Tier"), FText::FromString(TierName));
	int32 Over = 0;
	for (int32 Slot = 0; Slot < State.Picks.Num(); ++Slot)
	{
		FXWCraftItemRow Row;
		Row.Item = State.Picks[Slot];
		if (const FItemInstance* It = World.Items.Find(Row.Item))
		{
			Row.bOvertier = (int32)It->Tier > Parts.BaseTier;
			Over += Row.bOvertier ? 1 : 0;
			Row.Label = XWText::Fmt(TEXT("CraftPanel.PickRow"), TEXT("Kind"), FText::FromString(CraftKindOf(World, Row.Item)), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier)), TEXT("Count"), FText::GetEmpty(), TEXT("Over"), FText::FromString(Row.bOvertier ? TEXT(" · ") + XWText::Str(TEXT("CraftPanel.Overtier")) : FString()));
		}
		else { Row.Label = XWText::Fmt(TEXT("CraftPanel.EmptyPick"), TEXT("Kind"), FText::FromString(Def->AppeasementKinds.IsValidIndex(Slot) ? Def->AppeasementKinds[Slot] : FString(TEXT("?"))), TEXT("Tier"), FText::FromString(TierName)); }
		Out.Picks.Add(Row);
	}
	Out.OpenSlot = State.Picks.IsValidIndex(State.OpenSlot) ? State.OpenSlot : INDEX_NONE;
	if (Out.OpenSlot != INDEX_NONE)
	{
		TArray<FItemHandle> Can;
		CraftCandidates(World, Parts, *Def, State.Picks, Out.OpenSlot, Can);
		TArray<int32> Counts;   // 同种同品级合成一行写 ×n；这一件挑的就在里面时用它（好标「已选」）
		for (FItemHandle H : Can)
		{
			const FItemInstance* It = World.Items.Find(H);
			const int32 Same = Out.Options.IndexOfByPredicate([&World, It](const FXWCraftItemRow& R)
				{ const FItemInstance* O = World.Items.Find(R.Item); return O->DefId == It->DefId && O->Tier == It->Tier; });
			if (Same != INDEX_NONE)
			{
				++Counts[Same];
				if (H == State.Picks[Out.OpenSlot]) { Out.Options[Same].Item = H; }
				continue;
			}
			FXWCraftItemRow Row;
			Row.Item = H;
			Row.bOvertier = (int32)It->Tier > Parts.BaseTier;
			Out.Options.Add(Row);
			Counts.Add(1);
		}
		for (int32 I = 0; I < Out.Options.Num(); ++I)
		{
			FXWCraftItemRow& Row = Out.Options[I];
			const FItemInstance* It = World.Items.Find(Row.Item);
			Row.Label = XWText::Fmt(TEXT("CraftPanel.PickRow"), TEXT("Kind"), FText::FromString(CraftKindOf(World, Row.Item)), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier)),
				TEXT("Count"), FText::FromString(Counts[I] > 1 ? FString::Printf(TEXT(" ×%d"), Counts[I]) : FString()), TEXT("Over"), FText::FromString(Row.bOvertier ? TEXT(" · ") + XWText::Str(TEXT("CraftPanel.Overtier")) : FString()));
		}
	}

	// 奇珍：存量够的每种一项
	for (FName L : Parts.Luxuries)
	{
		const float Have = Civ->GetStockpile(L);
		if (Have < Def->LuxuryUnits) { continue; }
		const FEquipmentSetDef* Set = XWEquipment::FindSetForResource(L);
		FXWCraftLuxury Lux;
		Lux.Id = L;
		Lux.bSelected = L == State.Luxury;
		Lux.Label = XWText::Fmt(TEXT("CraftPanel.LuxuryRow"), TEXT("Resource"), FText::FromString(CraftResourceName(L)), TEXT("Set"), FText::FromString(Set ? Set->Name : FString(TEXT("?"))),
			TEXT("Bias"), FText::FromString(Set && Set->BiasAttribute != EAttribute::Num ? XWText::Fmt(TEXT("CraftPanel.Bias"), TEXT("Attribute"), FText::FromString(GetAttributeName(Set->BiasAttribute)), TEXT("Percent"), XWText::Num(Set->BiasPercent)) : XWText::Str(TEXT("CraftPanel.NoBias"))), TEXT("Stock"), XWText::Num(Have));
		Out.Luxuries.Add(Lux);
	}

	// 战略资源：从存量最多的依次扣
	TArray<FString> Stocks;
	for (FName S : Parts.Strategics) { Stocks.Add(FString::Printf(TEXT("%s %.0f"), *CraftResourceName(S), Civ->GetStockpile(S))); }
	Out.Strategic = Def->StrategicUnits > 0 ? XWText::Fmt(TEXT("CraftPanel.Strategic"), TEXT("Units"), XWText::Int(Def->StrategicUnits), TEXT("Stocks"), FText::FromString(Stocks.Num() > 0 ? FString::Join(Stocks, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("CraftPanel.None"))))
		: XWText::Str(TEXT("CraftPanel.StrategicNone"));

	// 预计：成功率、各维加值范围、金币
	const FCraftOrder Order = CraftOrderOf(State.Equipment, State.Picks, State.Luxury);
	Out.Chance = XWCrafting::GetSuccessChance(World, District, Order);
	const FEquipmentSetDef* Set = XWEquipment::FindSetForResource(State.Luxury);
	const float TierMult = World.EquipmentParams.TierMultiplier[FMath::Clamp(Parts.BaseTier, 0, (int32)UE_ARRAY_COUNT(World.EquipmentParams.TierMultiplier) - 1)];
	const float OverMult = 1.0f + World.CraftingParams.OvertierBonusPerPiece * Over;
	const float Spread = Set ? Set->SpreadPercent * 0.01f : 0.0f;
	FString Range;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		if (Def->Bonus[A] == 0.0f) { continue; }
		const float Bias = Set && (int32)Set->BiasAttribute == A ? Set->BiasPercent * 0.01f : 0.0f;
		const float Mid = Def->Bonus[A] * TierMult * (1.0f + Bias) * OverMult;
		Range += FString::Printf(TEXT("%s%s %.1f~%.1f"), Range.IsEmpty() ? TEXT("") : TEXT(" · "), GetAttributeName((EAttribute)A), Mid * (1.0f - Spread), Mid * (1.0f + Spread));
	}
	Out.Preview = XWText::Fmt(TEXT("CraftPanel.PreviewLine"), TEXT("Tier"), FText::FromString(TierName),
		TEXT("Chance"), FText::FromString(Out.Chance >= 1.0f ? XWText::Str(TEXT("CraftPanel.Certain")) : FString::Printf(TEXT("%.0f%%"), Out.Chance * 100.0f)), TEXT("Range"), FText::FromString(Range), TEXT("Gold"), XWText::Num(XWCrafting::GetGoldCost(State.Equipment)));

	// 挂上：走「挂区域项目」，带单子
	Out.Command.Verb = ECommandVerb::StartProject;
	Out.Command.Issuer = Obs.Issuer;
	Out.Command.City = State.City;
	Out.Command.Id = Parts.Project;
	Out.Command.Ids = { State.Equipment, State.Luxury };
	Out.Command.Items = State.Picks;
	if (State.Picks.Contains(FItemHandle())) { Out.Why = XWText::Str(TEXT("CraftPanel.PicksIncomplete")); return; }
	if (State.Luxury.IsNone()) { Out.Why = XWText::Str(TEXT("CraftPanel.NoLuxury")); return; }
	const FCommandResult Check = XWCommand::Check(World, Out.Command);
	Out.bCanStart = Check.bOk;
	Out.Why = Check.bOk ? FString() : Check.Text;
}

FString XWCraftPanel::Describe(const FXWCraftData& D)
{
	if (!D.bValid) { return TEXT("craft dialog is not open (or this city cannot craft)"); }
	FString S = D.Title;
	for (int32 I = 0; I < D.Cards.Num(); ++I)
	{
		const FXWCraftCard& C = D.Cards[I];
		S += FString::Printf(TEXT("\nequipment[%d]%s %s: %s%s"), I, C.bSelected ? TEXT("*") : TEXT(""), *C.Title, *C.Detail, C.bReady ? TEXT("") : *(TEXT(" (not ready: ") + C.Why + TEXT(")")));
	}
	if (!D.Need.IsEmpty()) { S += TEXT("\n") + D.Need; }
	for (int32 I = 0; I < D.Picks.Num(); ++I) { S += FString::Printf(TEXT("\npick %d: %s%s"), I, *D.Picks[I].Label, I == D.OpenSlot ? TEXT(" *open") : TEXT("")); }
	for (int32 I = 0; I < D.Options.Num(); ++I) { S += FString::Printf(TEXT("\n    (%d) %s"), I, *D.Options[I].Label); }
	for (int32 I = 0; I < D.Luxuries.Num(); ++I) { S += FString::Printf(TEXT("\nluxury[%d]%s %s"), I, D.Luxuries[I].bSelected ? TEXT("*") : TEXT(""), *D.Luxuries[I].Label); }
	if (!D.Strategic.IsEmpty()) { S += TEXT("\n") + D.Strategic; }
	if (!D.Preview.IsEmpty()) { S += TEXT("\n") + D.Preview; }
	S += D.bCanStart ? FString(TEXT("\nqueue: on")) : TEXT("\nqueue: off: ") + D.Why;
	return S;
}

// ---------------------------------------------------------------------------

void SXWCraftPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnAction = InArgs._OnAction;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SBox).WidthOverride(760.0f).MaxDesiredHeight(700.0f)
				[
					SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
				]
			]
		]
	];
	Rebuild();
}

void SXWCraftPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWCraftData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWCraftPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWCraftPanel::Rebuild()
{
	if (!Body.IsValid()) { return; }
	Body->ClearChildren();
	const FXWCraftData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [this](const FString& Text, const FLinearColor& Color, EXWFontSize Size = EXWFontSize::Caption)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(Size)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	auto Section = [this](const FText& Title)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock).Text(Title).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
		];
	};
	auto Button = [this](const FText& Label, int32 Code, int32 Index, bool bEnabled, bool bSelected, EXWButtonKind Kind, const FString& Why = FString()) -> TSharedRef<SWidget>
	{
		return SNew(SXWButton).Kind(Kind).FontSize(EXWFontSize::Caption).Text(Label).IsEnabled(bEnabled).bSelected(bSelected).DisabledReason(FText::FromString(Why))
			.OnClicked_Lambda([this, Code, Index]() { OnAction.ExecuteIfBound(Code, Index); });
	};

	Body->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(D->Title)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::GoldHi).AutoWrapText(true)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("CraftPanel.Cancel"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
		]
	];

	Section(XWText::Get(TEXT("CraftPanel.Equipment")));
	for (int32 I = 0; I < D->Cards.Num(); ++I)
	{
		const FXWCraftCard& C = D->Cards[I];
		Body->AddSlot().AutoHeight().Padding(0.0f, 3.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).BorderBackgroundColor(C.bSelected ? XWColors::Gold : FLinearColor::White).Padding(FMargin(10.0f, 6.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(C.bSelected ? XWColors::GoldHi : C.bReady ? XWColors::Paper : XWColors::PaperDim) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.bReady ? C.Detail : C.Detail + TEXT("\n") + XWText::Fmt(TEXT("CraftPanel.NotReady"), TEXT("Reason"), FText::FromString(C.Why)))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ Button(C.bSelected ? XWText::Get(TEXT("CraftPanel.Picked")) : XWText::Get(TEXT("CraftPanel.Pick")), 0, I, true, C.bSelected, EXWButtonKind::ListItem) ]
			]
		];
	}
	if (D->Cards.Num() == 0) { Line(XWText::Str(TEXT("CraftPanel.NoBlueprintHint")), XWColors::PaperDim); }

	if (!D->Need.IsEmpty())
	{
		Section(XWText::Get(TEXT("CraftPanel.Appeasements")));
		Line(D->Need, XWColors::PaperDim);
		for (int32 I = 0; I < D->Picks.Num(); ++I)
		{
			const FXWCraftItemRow& R = D->Picks[I];
			Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(XWText::Fmt(TEXT("CraftPanel.PickNumbered"), TEXT("Index"), XWText::Int(I + 1), TEXT("Label"), FText::FromString(R.Label)))).Font(FXWStyle::Font(EXWFontSize::Body))
					.ColorAndOpacity(R.Item.IsSet() ? (R.bOvertier ? XWColors::GoldHi : XWColors::Paper) : XWColors::PaperDim).AutoWrapText(true)
				]
				+ SHorizontalBox::Slot().AutoWidth() [ Button(XWText::Get(TEXT("CraftPanel.Swap")), 1, I, true, D->OpenSlot == I, EXWButtonKind::ListItem) ]
			];
			if (D->OpenSlot == I)
			{
				TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
				if (D->Options.Num() == 0) { List->AddSlot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(TEXT("CraftPanel.NoOption"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim) ]; }
				for (int32 O = 0; O < D->Options.Num(); ++O)
				{
					List->AddSlot().AutoHeight().Padding(0.0f, 1.0f).HAlign(HAlign_Left) [ Button(FText::FromString(D->Options[O].Label), 2, O, true, D->Options[O].Item == R.Item, EXWButtonKind::ListItem) ];
				}
				Body->AddSlot().AutoHeight().Padding(16.0f, 2.0f, 0.0f, 4.0f)
				[
					SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(8.0f, 6.0f)) [ List ]
				];
			}
		}

		Section(XWText::Get(TEXT("CraftPanel.Luxury")));
		for (int32 I = 0; I < D->Luxuries.Num(); ++I)
		{
			const FXWCraftLuxury& L = D->Luxuries[I];
			Body->AddSlot().AutoHeight().Padding(0.0f, 1.0f).HAlign(HAlign_Left) [ Button(FText::FromString(L.Label), 3, I, true, L.bSelected, EXWButtonKind::ListItem) ];
		}
		if (D->Luxuries.Num() == 0) { Line(XWText::Str(TEXT("CraftPanel.NoLuxury")), XWColors::CinnabarHi); }
		Line(D->Strategic, XWColors::PaperDim);

		Section(XWText::Get(TEXT("CraftPanel.Preview")));
		Line(D->Preview, D->Chance < 1.0f ? XWColors::GoldHi : XWColors::Paper, EXWFontSize::Body);
	}
	if (!D->Why.IsEmpty()) { Line(D->Why, XWColors::CinnabarHi); }
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		Button(XWText::Get(TEXT("CraftPanel.Start")), 10, 0, D->bCanStart, false, EXWButtonKind::Primary, D->Why)
	];
}

