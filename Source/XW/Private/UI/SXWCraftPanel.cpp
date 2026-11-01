// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCraftPanel.h"

#include "UI/XWStyle.h"
#include "World/YieldTypes.h"
#include "Entity/PersonTypes.h"
#include "World/Holdings.h"
#include "World/Family.h"
#include "World/AIRules.h"
#include "World/Rules.h"
#include "World/Aptitude.h"
#include "UI/XWWidgets.h"

#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementTypes.h"
#include "World/Crafting.h"
#include "World/SkillEffects.h"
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
	FString S = Title + Need + Strategic + Preview + Why + FString::Printf(TEXT("%d%d"), bCanStart ? 1 : 0, OpenSlot);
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

	/** 第 Slot 件要什么（第 4 步 4c：按标签——「首项属性为力量的安抚物」） */
	FString CraftNeedOf(const FEquipmentDef& Def, int32 Slot)
	{
		return XWText::Fmt(TEXT("CraftPanel.LeadAttr"), TEXT("Attr"), FText::FromString(GetAttributeName(XWEquipment::GetPieceAttribute(Def, Slot))));
	}

	EGearTier GearOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		return It ? GetGearTierOf((EAppeasementTier)It->Tier) : EGearTier::Num;
	}

	/** 首都库里能顶第 Slot 件的：首项属性对得上、别的件没挑的（各档都列，低的在前）；Gear 不是 Num 时只要那一档 */
	void CraftCandidates(const FXWWorld& World, const FCraftParts& Parts, const FEquipmentDef& Def, const TArray<FItemHandle>& Picks, int32 Slot, TArray<FItemHandle>& Out, EGearTier Gear = EGearTier::Num)
	{
		Out.Reset();
		if (Slot < 0 || Slot >= Def.Appeasements) { return; }
		const EAttribute Want = XWEquipment::GetPieceAttribute(Def, Slot);
		for (FItemHandle H : Parts.Appeasements)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (!It || XWEquipment::GetLeadAttribute(It->DefId) != Want) { continue; }
			if (Gear != EGearTier::Num && GearOf(World, H) != Gear) { continue; }
			if (Picks.Contains(H) && Picks.IndexOfByKey(H) != Slot) { continue; }
			Out.Add(H);
		}
		Out.StableSort([&World](const FItemHandle& A, const FItemHandle& B) { return World.Items.Find(A)->Tier < World.Items.Find(B)->Tier; });
	}

	/** 别的几件按 Gear 那一档重挑（档里最低的；已经在这一档的不动） */
	void CraftFillTier(const FXWWorld& World, const FCraftParts& Parts, const FEquipmentDef& Def, TArray<FItemHandle>& Picks, EGearTier Gear, int32 Keep)
	{
		for (int32 Slot = 0; Slot < Picks.Num(); ++Slot)
		{
			if (Slot == Keep || (Picks[Slot].IsSet() && GearOf(World, Picks[Slot]) == Gear)) { continue; }
			Picks[Slot] = FItemHandle();
			TArray<FItemHandle> Can;
			CraftCandidates(World, Parts, Def, Picks, Slot, Can, Gear);
			if (Can.Num() > 0) { Picks[Slot] = Can[0]; }
		}
	}

	FString CraftResourceName(FName Id)
	{
		const FResourceDefinition* R = XWResources::Find(Id);
		return R ? R->DisplayName : Id.ToString();
	}

	/** 默认的单子：安抚物从低档起，第一档凑得齐的、档里先用低的；奇珍挑存量最多的 */
	void CraftDefaultOrder(const FXWWorld& World, const FCraftParts& Parts, const FCivilization& Civ, const FEquipmentDef& Def, TArray<FItemHandle>& OutPicks, FName& OutLuxury)
	{
		OutPicks.Reset();
		OutPicks.SetNum(Def.Appeasements);
		for (int32 Gear = 0; Gear < (int32)EGearTier::Num; ++Gear)
		{
			TArray<FItemHandle> Try;
			Try.SetNum(Def.Appeasements);
			CraftFillTier(World, Parts, Def, Try, (EGearTier)Gear, INDEX_NONE);
			if (!Try.Contains(FItemHandle())) { OutPicks = Try; break; }
		}
		OutLuxury = NAME_None;
		float Stock = -1.0f;
		for (FName L : Parts.Luxuries)
		{
			const float Have = Civ.GetStockpile(L);
			if (Have < Def.LuxuryUnits) { continue; }
			if (OutLuxury.IsNone() || Have > Stock) { OutLuxury = L; Stock = Have; }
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

void XWCraftPanel::PickOption(const FXWWorld& World, FXWCraftState& State, FItemHandle Item)
{
	if (!State.Picks.IsValidIndex(State.OpenSlot)) { return; }
	const int32 Slot = State.OpenSlot;
	State.Picks[Slot] = Item;
	State.OpenSlot = INDEX_NONE;
	const FEquipmentDef* Def = XWEquipment::Find(State.Equipment);
	if (!Def) { return; }
	const FCityObservation Obs = XWObserve::ObserveCity(World, State.City);
	CraftFillTier(World, Obs.Craft, *Def, State.Picks, GearOf(World, Item), Slot);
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
	Out.Title = XWText::Fmt(TEXT("CraftPanel.Title"), TEXT("City"), FText::FromString(City->Name), TEXT("Turns"), XWText::Int(Project ? XWProject::GetTurns(World, State.City, *Project) : 0));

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
			TEXT("Kinds"), FText::FromString(XWEquipment::DescribePieces(*Def, XWText::Str(TEXT("Common.ListSep")))), TEXT("Luxury"), XWText::Int(Def->LuxuryUnits), TEXT("Strategic"), XWText::Int(Def->StrategicUnits), TEXT("Gold"), XWText::Num(XWCrafting::GetGoldCost(Id)));
		TArray<FItemHandle> Picks;
		FName Luxury;
		CraftDefaultOrder(World, Parts, *Civ, *Def, Picks, Luxury);
		TArray<FString> Missing;   // 凑不出先说缺什么：哪种安抚物、奇珍
		for (int32 Slot = 0; Slot < Picks.Num(); ++Slot) { if (!Picks[Slot].IsSet()) { Missing.AddUnique(XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(CraftNeedOf(*Def, Slot)))); } }
		if (Missing.Num() > 0) { Card.Why = XWText::Fmt(TEXT("CraftPanel.MissingKinds"), TEXT("Kinds"), FText::FromString(FString::Join(Missing, *XWText::Str(TEXT("Common.ListSep"))))); }
		else if (Luxury.IsNone()) { Card.Why = XWText::Fmt(TEXT("CraftPanel.NoLuxurySet"), TEXT("Units"), XWText::Int(Def->LuxuryUnits)); }
		else
		{
			const ECraftCheck Check = XWCrafting::Check(World, State.City, District, CraftOrderOf(Id, Picks, Luxury));
			Card.Why = Check == ECraftCheck::Ok ? FString() : FString(XWCrafting::GetCheckName(Check));
		}
		Card.bReady = Card.Why.IsEmpty();
		if (State.Patron.IsSet())   // 个人出钱：他对这一类的适性档，不合身（倍数 < 1）的灰着（L9c 配装）
		{
			const EAptitudeGrade G = XWAptitude::GetGrade(World, State.Patron, Def->GearClass);
			Card.Fit = XWText::Fmt(TEXT("CraftPanel.Fit"), TEXT("Class"), FText::FromString(GetGearClassName(Def->GearClass)), TEXT("Grade"), FText::FromString(GetAptitudeGradeId(G)));
			Card.bUnfit = G == EAptitudeGrade::B || G == EAptitudeGrade::C;
		}
		Out.Cards.Add(Card);
	}
	const FEquipmentDef* Def = XWEquipment::Find(State.Equipment);
	if (!Def) { Out.Why = Out.Cards.Num() > 0 ? XWText::Str(TEXT("CraftPanel.PickEquipment")) : XWText::Str(TEXT("CraftPanel.NoBlueprint")); return; }

	// 安抚物
	Out.Need = XWText::Fmt(TEXT("CraftPanel.Need"), TEXT("Count"), XWText::Int(Def->Appeasements), TEXT("Kinds"), FText::FromString(XWEquipment::DescribePieces(*Def, XWText::Str(TEXT("Common.ListSep")))));
	auto RowLabel = [&World](FItemHandle H, int32 Count)
	{
		const FItemInstance* It = World.Items.Find(H);
		return XWText::Fmt(TEXT("CraftPanel.PickRow"), TEXT("Kind"), FText::FromString(CraftKindOf(World, H)), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier)),
			TEXT("Gear"), FText::FromString(GetGearTierName(GearOf(World, H))), TEXT("Count"), FText::FromString(Count > 1 ? FString::Printf(TEXT(" ×%d"), Count) : FString()));
	};
	for (int32 Slot = 0; Slot < State.Picks.Num(); ++Slot)
	{
		FXWCraftItemRow Row;
		Row.Item = State.Picks[Slot];
		if (World.Items.Find(Row.Item)) { Row.Label = RowLabel(Row.Item, 1); }
		else { Row.Label = XWText::Fmt(TEXT("CraftPanel.EmptyPick"), TEXT("Kind"), FText::FromString(CraftNeedOf(*Def, Slot))); }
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
			Out.Options.Add(Row);
			Counts.Add(1);
		}
		for (int32 I = 0; I < Out.Options.Num(); ++I)
		{
			FXWCraftItemRow& Row = Out.Options[I];
			Row.Label = RowLabel(Row.Item, Counts[I]);
		}
		// 留给晋升的件（L9c）：和规则兜底同一套挑法，只给接下来要升的几个人留；灰着写留给谁
		const TMap<FItemHandle, FPersonHandle> Reserved = XWRules::GetPromotionReservations(World, City->Civilization, Can, (int32)XWAIRules::GetThreshold(TEXT("CraftPromoteReserve")));
		for (FXWCraftItemRow& Row : Out.Options)
		{
			if (const FPersonHandle* Who = Reserved.Find(Row.Item)) { Row.Reserved = XWText::Fmt(TEXT("CraftPanel.Reserved"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, *Who))); }
		}
	}

	// 奇珍：存量够的每种一项
	for (FName L : Parts.Luxuries)
	{
		const float Have = Civ->GetStockpile(L);
		if (Have < Def->LuxuryUnits) { continue; }
		FXWCraftLuxury Lux;
		Lux.Id = L;
		Lux.bSelected = L == State.Luxury;
		Lux.Label = XWText::Fmt(TEXT("CraftPanel.LuxuryRow"), TEXT("Resource"), FText::FromString(CraftResourceName(L)), TEXT("Stock"), XWText::Num(Have));
		Out.Luxuries.Add(Lux);
	}

	// 战略资源：从存量最多的依次扣
	TArray<FString> Stocks;
	for (FName S : Parts.Strategics) { Stocks.Add(FString::Printf(TEXT("%s %.0f"), *CraftResourceName(S), Civ->GetStockpile(S))); }
	Out.Strategic = Def->StrategicUnits > 0 ? XWText::Fmt(TEXT("CraftPanel.Strategic"), TEXT("Units"), XWText::Int(Def->StrategicUnits), TEXT("Stocks"), FText::FromString(Stocks.Num() > 0 ? FString::Join(Stocks, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("CraftPanel.None"))))
		: XWText::Str(TEXT("CraftPanel.StrategicNone"));

	// 预计：品级、四维（含铁匠加成）、金币
	const FCraftOrder Order = CraftOrderOf(State.Equipment, State.Picks, State.Luxury);
	if (!State.Picks.Contains(FItemHandle()))
	{
		float Bonus[(int32)EAttribute::Num];
		XWCrafting::ComputeBonus(World, District, Order, Bonus);
		FString Attrs;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (Bonus[A] != 0.0f) { Attrs += FString::Printf(TEXT("%s%s %.1f"), Attrs.IsEmpty() ? TEXT("") : TEXT(" · "), GetAttributeName((EAttribute)A), Bonus[A]); }
		}
		const EGearTier Tier = XWCrafting::GetGearTier(World, Order);
		Out.Preview = XWText::Fmt(TEXT("CraftPanel.PreviewLine"), TEXT("Tier"), FText::FromString(GetGearTierName(Tier)),
			TEXT("Bonus"), FText::FromString(Attrs), TEXT("Smith"), XWText::Num(XWCrafting::GetSmithBonus(World, District)), TEXT("Gold"), XWText::Num(XWCrafting::GetGoldCost(State.Equipment)));
		// 词条池（6g-2 / 6e）：完美从二级池抽一条，神话再从三级池抽一条
		auto PoolText = [](const TArray<FName>& Pool)
		{
			TArray<FString> Parts;
			for (FName Id : Pool) { Parts.Add(XWSkillEffects::GetAffixText(Id)); }
			return FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep")));
		};
		if (Tier >= EGearTier::Perfect && Tier != EGearTier::Num) { Out.Preview += TEXT("\n") + XWText::Fmt(TEXT("CraftPanel.AffixPool2"), TEXT("Pool"), FText::FromString(PoolText(Def->AffixPool2))); }
		if (Tier == EGearTier::Mythic) { Out.Preview += TEXT("\n") + XWText::Fmt(TEXT("CraftPanel.AffixPool3"), TEXT("Pool"), FText::FromString(PoolText(Def->AffixPool3))); }
	}

	// 谁出钱（L9c 个人出钱打造）：城库，或主角、神授的人自己出（料照首都集市当场买）
	{
		FXWCraftPatron& CityRow = Out.Patrons.AddDefaulted_GetRef();
		CityRow.Label = XWText::Str(TEXT("CraftPanel.PatronCity"));
		CityRow.bSelected = !State.Patron.IsSet();
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !(P->bProtagonist || P->bGranted)) { continue; }
			FXWCraftPatron& Row = Out.Patrons.AddDefaulted_GetRef();
			Row.Person = H;
			Row.bSelected = H == State.Patron;
			Row.Label = XWText::Fmt(TEXT("CraftPanel.PatronRow"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, H)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold))));
		}
	}
	if (State.Patron.IsSet() && !State.Picks.Contains(FItemHandle()))
	{
		FCraftOrder PatronOrder = Order;
		PatronOrder.Patron = State.Patron;
		const float Buy = XWCrafting::GetPatronPurchaseCost(World, State.City, PatronOrder);
		const float Gold = XWCrafting::GetGoldCost(State.Equipment);
		Out.PatronCost = XWText::Fmt(TEXT("CraftPanel.PatronCost"), TEXT("Buy"), XWText::Int(FMath::RoundToInt(Buy)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Gold)), TEXT("Total"), XWText::Int(FMath::RoundToInt(Buy + Gold)),
			TEXT("Have"), XWText::Int(FMath::RoundToInt(XWHoldings::Get(World, FHolder::OfPerson(State.Patron), EYieldType::Gold))));
	}

	// 挂上：走「挂区域项目」，带单子
	Out.Command.Verb = ECommandVerb::StartProject;
	Out.Command.Issuer = Obs.Issuer;
	Out.Command.City = State.City;
	Out.Command.Id = Parts.Project;
	Out.Command.Ids = { State.Equipment, State.Luxury };
	Out.Command.Items = State.Picks;
	Out.Command.Target = State.Patron;   // 个人出钱（空 = 城库）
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
					.ColorAndOpacity(R.Item.IsSet() ? XWColors::Paper : XWColors::PaperDim).AutoWrapText(true)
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
		Line(D->Preview, XWColors::Paper, EXWFontSize::Body);
	}
	if (!D->Why.IsEmpty()) { Line(D->Why, XWColors::CinnabarHi); }
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		Button(XWText::Get(TEXT("CraftPanel.Start")), 10, 0, D->bCanStart, false, EXWButtonKind::Primary, D->Why)
	];
}

