// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPromotePanel.h"
#include "World/Mutations.h"
#include "World/ProjectTypes.h"
#include "Entity/CityTypes.h"
#include "World/Market.h"
#include "World/Wonders.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/AppeasementTypes.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/NeutralSkillPool.h"
#include "World/Domains.h"
#include "World/Sequence.h"
#include "World/SequencePromotion.h"
#include "World/SignatureSkills.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"
#include "World/Family.h"


FString FXWPromoteData::Signature() const
{
	FString S = Title + Need + Preview + Why + FString::Printf(TEXT("%d%d%.3f"), bCanPromote ? 1 : 0, OpenSlot, Chance) + FString::Join(Gates, TEXT("/"));
	for (const TArray<FXWPromoteItemRow>* List : { &Picks, &Options }) { for (const FXWPromoteItemRow& R : *List) { S += R.Label + TEXT("|"); } }
	for (const FXWPromoteSkillCard& C : Skills) { S += C.Title + (C.bSelected ? TEXT("*") : TEXT("")); }
	return S;
}

namespace
{
	/** 在哪座城晋升：城里的人就是他的城；站在地图上的看脚下那格归谁 */
	FCityHandle PromoteCityOf(const FXWWorld& World, const FPerson& P, FPersonHandle H)
	{
		if (!P.IsOnMap()) { return World.GetCities().GetCityOf(H); }
		return P.TileIndex != INDEX_NONE ? World.GetCities().GetTileOwner(P.TileIndex) : FCityHandle();
	}

	/** 本途径的主属性写成一串（「力量 / 智力」），标签说明用（重做落地 3c） */
	FString PrimaryText(FName Pathway)
	{
		TArray<EAttribute> Primary;
		XWSequence::GetPathwayPrimaryAttributes(Pathway, Primary);
		TArray<FString> Names;
		for (EAttribute A : Primary) { Names.Add(GetAttributeName(A)); }
		return FString::Join(Names, TEXT(" / "));
	}

	/** 首都库里能顶第 Slot 件的：首项属性是本途径主属性、别的件没用的种类、品级正好或高一档、别的件没挑的（重做落地 3c 按标签） */
	void Candidates(const FXWWorld& World, const FPerson& P, FName Pathway, const FSequencePromotionDef& Cost,
		const FXWPromoteState& State, int32 Slot, TArray<FItemHandle>& Out)
	{
		Out.Reset();
		TArray<FItemHandle> Stored;
		XWItems::GetAvailableTo(World, State.Person, Stored);   // 自己身上带的在前，再是首都国库（补完 C3b-0）
		TSet<FName> OtherKinds;
		for (int32 I = 0; I < State.Picks.Num(); ++I)
		{
			if (I == Slot) { continue; }
			if (const FItemInstance* It = World.Items.Find(State.Picks[I])) { OtherKinds.Add(It->DefId); }
		}
		for (FItemHandle H : Stored)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def || Def->Category != XWItems::GetAppeasementCategory()) { continue; }
			const int32 Over = (int32)It->Tier - (int32)Cost.Tier;
			if (Over < 0 || Over > 1) { continue; }
			if (!XWSequence::FitsPathway(Pathway, It->DefId) || OtherKinds.Contains(It->DefId)) { continue; }
			if (State.Picks.Contains(H) && State.Picks.IndexOfByKey(H) != Slot) { continue; }
			Out.Add(H);
		}
		Out.StableSort([&World](const FItemHandle& A, const FItemHandle& B) { return World.Items.Find(A)->Tier < World.Items.Find(B)->Tier; });   // 正好的在前
	}
}

FString XWPromotePanel::CanOpen(const FXWWorld& World, FPersonHandle H, bool& OutShow)
{
	OutShow = false;
	const FPerson* P = World.GetEntities().FindPerson(H);
	if (!P) { return XWText::Str(TEXT("PromotePanel.NoPerson")); }
	const FName Pathway = World.GetPathwayOf(H);
	if (Pathway.IsNone() || P->Rank >= ESequenceRank::Bishop || !XWSequencePromotion::FindFor(P->Rank)) { return XWText::Str(TEXT("PromotePanel.NotOpen")); }   // 现在开放到主教（3c-2c）
	OutShow = true;
	const EBreakthroughResult R = XWSequence::CanPromote(World, H, PromoteCityOf(World, *P, H), NAME_None, TArray<FItemHandle>());
	if (R == EBreakthroughResult::NotAtShrine) { return XWText::Str(TEXT("PromotePanel.NeedShrine")); }
	if (R == EBreakthroughResult::NoFaith || R == EBreakthroughResult::NotServed || R == EBreakthroughResult::NotGazed || R == EBreakthroughResult::GazerNotBelieved) { return GetBreakthroughResultName(R); }   // 每阶背后的系统没过（3c-2c）
	return FString();
}

void XWPromotePanel::AutoPick(const FXWWorld& World, FXWPromoteState& State)
{
	const FPerson* P = World.GetEntities().FindPerson(State.Person);
	const FName Pathway = World.GetPathwayOf(State.Person);
	const FSequencePromotionDef* Cost = P ? XWSequencePromotion::FindFor(P->Rank) : nullptr;
	State.Picks.Reset();
	if (!Cost) { return; }
	State.Picks.SetNum(Cost->Count);
	for (int32 Slot = 0; Slot < Cost->Count; ++Slot)
	{
		TArray<FItemHandle> Can;
		Candidates(World, *P, Pathway, *Cost, State, Slot, Can);
		for (FItemHandle H : Can)   // 只自动挑品级正好的；完美晋升要玩家自己换（用户定）
		{
			if ((int32)World.Items.Find(H)->Tier == (int32)Cost->Tier) { State.Picks[Slot] = H; break; }
		}
	}
}

FXWCommand XWPromotePanel::MakeCommand(const FXWPromoteState& State, FCityHandle City)
{
	FXWCommand C;
	C.Verb = ECommandVerb::Promote;
	C.Issuer = State.Person;
	C.City = City;
	C.Id = State.GodSkill;
	C.Items = State.Picks;
	return C;
}

void XWPromotePanel::Build(const FXWWorld& World, const FXWPromoteState& State, FXWPromoteData& Out)
{
	Out = FXWPromoteData();
	const FPerson* P = World.GetEntities().FindPerson(State.Person);
	const FName Pathway = World.GetPathwayOf(State.Person);
	const FSequencePromotionDef* Cost = P ? XWSequencePromotion::FindFor(P->Rank) : nullptr;
	if (!P || !Cost) { return; }
	Out.bValid = true;
	const ESequenceRank Target = (ESequenceRank)FMath::Min((int32)P->Rank + 1, (int32)ESequenceRank::QuasiGod);
	Out.City = PromoteCityOf(World, *P, State.Person);
	const FCity* City = World.GetCities().Find(Out.City);
	Out.Title = XWText::Fmt(TEXT("PromotePanel.Title"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, State.Person)), TEXT("From"), FText::FromString(GetSequenceRankName(P->Rank)), TEXT("To"), FText::FromString(GetSequenceRankName(Target)),
		TEXT("Where"), FText::FromString(City ? XWText::Fmt(TEXT("PromotePanel.InCity"), TEXT("City"), FText::FromString(City->Name)) : FString()));

	// 两道闸 + 名额：容量算上挑好的这几件凝固的理性
	float Stored = 0.0f;
	TArray<FItemHandle> Valid;
	for (FItemHandle H : State.Picks) { if (const FItemInstance* It = World.Items.Find(H)) { Stored += It->StoredReason; Valid.Add(H); } }
	const float Threshold = GetDivinityThreshold(Target);
	const bool bReason = P->ReasonCapacity + Stored >= Threshold;
	Out.Gates.Add(XWText::Fmt(TEXT("PromotePanel.GateReason"), TEXT("Have"), XWText::Num(P->ReasonCapacity), TEXT("Stored"), XWText::Num(Stored), TEXT("Total"), XWText::Num(P->ReasonCapacity + Stored), TEXT("Threshold"), XWText::Num(Threshold),
		TEXT("Lack"), FText::FromString(bReason ? FString() : XWText::Str(TEXT("PromotePanel.GateReasonLack")))));
	Out.GateOk.Add(bReason);
	const bool bDivinity = P->GetHeldDivinity() >= Threshold;
	Out.Gates.Add(XWText::Fmt(TEXT("PromotePanel.GateDivinity"), TEXT("Have"), XWText::Num(P->GetHeldDivinity()), TEXT("Threshold"), XWText::Num(Threshold), TEXT("Lack"), FText::FromString(bDivinity ? FString() : XWText::Str(TEXT("PromotePanel.GateDivinityLack")))));
	Out.GateOk.Add(bDivinity);
	const bool bQuota = XWSequence::HasQuotaOnPathway(World, Pathway, Target);
	Out.Gates.Add(bQuota ? XWText::Str(TEXT("PromotePanel.QuotaOk")) : XWText::Str(TEXT("PromotePanel.QuotaFull")));
	Out.GateOk.Add(bQuota);
	if (Target == ESequenceRank::Angel)   // 天使（6c / 6e）：这座城里要有本途径、没人绑着的构筑神迹
	{
		const FWonderDef* Wonder = XWWonder::Find(XWSequence::FreeWonderIn(World, Out.City, Pathway));
		Out.Gates.Add(Wonder ? XWText::Fmt(TEXT("PromotePanel.GateWonder"), TEXT("Wonder"), FText::FromString(Wonder->DisplayName)) : FString(GetBreakthroughResultName(EBreakthroughResult::NoWonder)));
		Out.GateOk.Add(Wonder != nullptr);
	}

	// 安抚物
	const FString Primary = PrimaryText(Pathway);
	Out.Need = XWText::Fmt(TEXT("PromotePanel.Need"), TEXT("Count"), XWText::Int(Cost->Count), TEXT("Tier"), FText::FromString(GetAppeasementTierName(Cost->Tier)),
		TEXT("Kinds"), FText::FromString(Primary));
	for (int32 Slot = 0; Slot < State.Picks.Num(); ++Slot)
	{
		FXWPromoteItemRow Row;
		Row.Item = State.Picks[Slot];
		if (const FItemInstance* It = World.Items.Find(Row.Item))
		{
			Row.bOvertier = (int32)It->Tier > (int32)Cost->Tier;
			Row.Label = XWItems::Describe(World, Row.Item) + (Row.bOvertier ? XWText::Str(TEXT("PromotePanel.Perfect")) : FString());
		}
		else
		{
			Row.Label = XWText::Fmt(TEXT("PromotePanel.EmptyPick"), TEXT("Kind"), FText::FromString(Primary), TEXT("Tier"), FText::FromString(GetAppeasementTierName(Cost->Tier)));
		}
		Out.Picks.Add(Row);
	}
	Out.OpenSlot = State.Picks.IsValidIndex(State.OpenSlot) ? State.OpenSlot : INDEX_NONE;
	if (Out.OpenSlot != INDEX_NONE)
	{
		TArray<FItemHandle> Can;
		Candidates(World, *P, Pathway, *Cost, State, Out.OpenSlot, Can);
		TArray<int32> Counts;   // 同种同品级合成一行写 ×n；这一件挑的就在里面时用它（好标「已选」）
		for (FItemHandle H : Can)
		{
			const FItemInstance* It = World.Items.Find(H);
			const int32 Same = Out.Options.IndexOfByPredicate([&World, It](const FXWPromoteItemRow& R)
				{ const FItemInstance* O = World.Items.Find(R.Item); return O->DefId == It->DefId && O->Tier == It->Tier; });
			if (Same != INDEX_NONE)
			{
				++Counts[Same];
				if (H == State.Picks[Out.OpenSlot]) { Out.Options[Same].Item = H; }
				continue;
			}
			FXWPromoteItemRow Row;
			Row.Item = H;
			Row.bOvertier = (int32)It->Tier > (int32)Cost->Tier;
			Out.Options.Add(Row);
			Counts.Add(1);
		}
		for (int32 I = 0; I < Out.Options.Num(); ++I)
		{
			FXWPromoteItemRow& Row = Out.Options[I];
			Row.Label = XWItems::Describe(World, Row.Item) + (Counts[I] > 1 ? FString::Printf(TEXT(" ×%d"), Counts[I]) : FString())
				+ (Row.bOvertier ? XWText::Str(TEXT("PromotePanel.Perfect")) : FString());
			Row.Source = XWText::Str(TEXT("PromotePanel.FromSelf"));
		}
	}

	// 身上不够时从哪来（L9c 界面统一更新 B5）：首都库（王能赐）、在凝的城、集市上挂着的
	{
		auto Fits = [&World, &Pathway, Cost](FItemHandle H)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
			const int32 Over = It ? (int32)It->Tier - (int32)Cost->Tier : -1;
			return ItemDef && ItemDef->Category == XWItems::GetAppeasementCategory() && Over >= 0 && Over <= 1 && XWSequence::FitsPathway(Pathway, It->DefId);
		};
		TArray<FItemHandle> Vault;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P->Civilization), Vault);
		int32 InVault = 0;
		for (FItemHandle H : Vault) { if (Fits(H)) { ++InVault; } }
		int32 Condensing = 0;
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(P->Civilization, Mine);
		for (FCityHandle C : Mine)
		{
			const FCity* Ci = World.GetCities().Find(C);
			if (Ci && Ci->Projects.ContainsByPredicate([](const FActiveProject& A) { return A.ProjectId == FName(TEXT("CondenseReason")); })) { ++Condensing; }
		}
		Out.Stock = XWText::Fmt(TEXT("PromotePanel.Stock"), TEXT("Vault"), XWText::Int(InVault), TEXT("Condensing"), XWText::Int(Condensing));
		TArray<FCityHandle> Markets;
		XWMarket::GetMarketsFor(World, State.Person, Markets);
		int32 OnSale = 0;
		float Lowest = 0.0f;
		for (FCityHandle M : Markets)
		{
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, M, Listed);
			for (FItemHandle H : Listed)
			{
				if (!Fits(H)) { continue; }
				const float Price = XWMarket::GetPrice(World, M, H, State.Person);
				Lowest = OnSale == 0 ? Price : FMath::Min(Lowest, Price);
				++OnSale;
			}
		}
		Out.Market = OnSale > 0 ? XWText::Fmt(TEXT("PromotePanel.Market"), TEXT("Count"), XWText::Int(OnSale), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Lowest))) : XWText::Str(TEXT("PromotePanel.MarketNone"));
	}

	// 神赐：主教时 9 选 1（3c-2；第 4 步 4e-3 起含领域，按打法分组）；信徒、司祭不选。神赐不分品级，标题写种类与距离
	TArray<const FNeutralSkillDef*> GodSkills;
	if (Target == ESequenceRank::Bishop) { XWSignatureSkills::GetGodSkills(Pathway, GodSkills); }   // 只有升主教时选（天使不选，6e）
	for (const FNeutralSkillDef* S : GodSkills)
	{
		FXWPromoteSkillCard Card;
		Card.Id = S->Id;
		Card.Group = XWSignatureSkills::GetPlaystyleName(XWSignatureSkills::GetGodSkillPlaystyle(S->Id));
		FString Kind = GetSkillKindName(S->Kind);
		const int32 Rounds = S->Kind == ESkillKind::Domain ? XWDomains::GetMaxRounds(World, *S) : INDEX_NONE;
		if (S->Range != INDEX_NONE) { Kind = XWText::Fmt(TEXT("PromotePanel.KindRange"), TEXT("Kind"), FText::FromString(Kind), TEXT("Range"), XWText::Int(S->Range)); }
		if (Rounds != INDEX_NONE) { Kind = XWText::Fmt(TEXT("PromotePanel.KindRounds"), TEXT("Kind"), FText::FromString(Kind), TEXT("Rounds"), XWText::Int(Rounds)); }
		Card.Title = XWText::Fmt(TEXT("PromotePanel.SkillTitle"), TEXT("Skill"), FText::FromString(S->Name), TEXT("Kind"), FText::FromString(Kind));
		Card.Detail = S->Effect;
		Card.bSelected = S->Id == State.GodSkill;
		const FPersonHandle HolderHandle = XWSequence::GetGodSkillHolder(World, S->Id);
		if (World.GetEntities().FindPerson(HolderHandle))   // 一人一条（5j）
		{
			Card.bTaken = true;
			Card.Holder = XWFamily::GetDisplayName(World, HolderHandle);
		}
		Out.Skills.Add(Card);
	}

	// 预览与能不能晋升
	Out.Chance = XWSequence::GetPromotionChance(World, State.Person, Valid);
	float Raw[(int32)EAttribute::Num] = {};
	XWSequence::GetPromotionBonus(World, State.Person, Valid, Raw);
	TArray<FString> Bonus;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		const float V = Raw[A] * P->Attributes.GetGrowth((EAttribute)A);
		if (V > 0.0f) { Bonus.Add(FString::Printf(TEXT("%s +%.1f"), GetAttributeName((EAttribute)A), V)); }
	}
	Out.Preview = XWText::Fmt(TEXT("PromotePanel.PreviewLine"), TEXT("Chance"), FText::FromString(Out.Chance >= 1.0f ? XWText::Str(TEXT("CraftPanel.Certain")) : FString::Printf(TEXT("%.0f%%"), Out.Chance * 100.0f)),
		TEXT("Bonus"), FText::FromString(Bonus.Num() > 0 ? FString::Join(Bonus, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("PromotePanel.BonusLater"))));
	if (Target == ESequenceRank::Angel)   // 会长出的异化（6d / 6e）
	{
		if (const FMutationDef* Mutation = XWMutation::Find(Pathway)) { Out.Preview += TEXT("\n") + XWText::Fmt(TEXT("PromotePanel.Mutation"), TEXT("Mutation"), FText::FromString(XWMutation::Describe(*Mutation))); }
	}
	if (Valid.Num() < State.Picks.Num()) { Out.Why = XWText::Str(TEXT("CraftPanel.PicksIncomplete")); return; }
	if (Target == ESequenceRank::Bishop && State.GodSkill.IsNone()) { Out.Why = XWText::Str(TEXT("PromotePanel.PickGodSkill")); return; }
	const EBreakthroughResult R = XWSequence::CanPromote(World, State.Person, Out.City, State.GodSkill, State.Picks);
	Out.bCanPromote = R == EBreakthroughResult::Ok;
	Out.Why = Out.bCanPromote ? FString() : GetBreakthroughResultName(R);
}

FString XWPromotePanel::Describe(const FXWPromoteData& D)
{
	if (!D.bValid) { return TEXT("promote dialog is not open (or this rank is not open)"); }
	FString S = D.Title;
	for (int32 I = 0; I < D.Gates.Num(); ++I) { S += FString::Printf(TEXT("\n%s %s"), D.GateOk[I] ? TEXT("[ok]") : TEXT("[short]"), *D.Gates[I]); }
	S += TEXT("\n") + D.Need;
	for (int32 I = 0; I < D.Picks.Num(); ++I) { S += FString::Printf(TEXT("\npick %d: %s%s"), I, *D.Picks[I].Label, I == D.OpenSlot ? TEXT(" *open") : TEXT("")); }
	for (int32 I = 0; I < D.Options.Num(); ++I) { S += FString::Printf(TEXT("\n    (%d) %s"), I, *D.Options[I].Label); }
	for (int32 I = 0; I < D.Skills.Num(); ++I) { S += FString::Printf(TEXT("\nskill[%d]%s%s %s: %s"), I, D.Skills[I].bSelected ? TEXT("*") : TEXT(""), D.Skills[I].bTaken ? *(TEXT(" taken by ") + D.Skills[I].Holder) : TEXT(""), *D.Skills[I].Title, *D.Skills[I].Detail); }
	S += TEXT("\n") + D.Preview;
	S += D.bCanPromote ? FString(TEXT("\npromote: on")) : TEXT("\npromote: off: ") + D.Why;
	return S;
}

// ---------------------------------------------------------------------------

void SXWPromotePanel::Construct(const FArguments& InArgs)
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
				SNew(SBox).WidthOverride(720.0f).MaxDesiredHeight(680.0f)
				[
					SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
				]
			]
		]
	];
	Rebuild();
}

void SXWPromotePanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWPromoteData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWPromotePanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWPromotePanel::Rebuild()
{
	if (!Body.IsValid()) { return; }
	Body->ClearChildren();
	const FXWPromoteData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [this](const FString& Text, const FLinearColor& Color, EXWFontSize Size = EXWFontSize::Caption, bool bBold = false)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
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
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("PromotePanel.Cancel"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
		]
	];
	Section(XWText::Get(TEXT("PromotePanel.Gates")));
	for (int32 I = 0; I < D->Gates.Num(); ++I) { Line((D->GateOk[I] ? XWText::Str(TEXT("PromotePanel.GateOk")) : XWText::Str(TEXT("PromotePanel.GateShort"))) + TEXT(" · ") + D->Gates[I], D->GateOk[I] ? XWColors::Paper : XWColors::CinnabarHi); }

	Section(XWText::Get(TEXT("PromotePanel.Appeasements")));
	Line(D->Need, XWColors::PaperDim);
	for (int32 I = 0; I < D->Picks.Num(); ++I)
	{
		const FXWPromoteItemRow& R = D->Picks[I];
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(XWText::Fmt(TEXT("CraftPanel.PickNumbered"), TEXT("Index"), XWText::Int(I + 1), TEXT("Label"), FText::FromString(R.Label)))).Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(R.Item.IsSet() ? (R.bOvertier ? XWColors::GoldHi : XWColors::Paper) : XWColors::PaperDim).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth() [ Button(XWText::Get(TEXT("PromotePanel.Swap")), 0, I, true, D->OpenSlot == I, EXWButtonKind::ListItem) ]
		];
		if (D->OpenSlot == I)
		{
			TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			if (D->Options.Num() == 0) { List->AddSlot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(TEXT("PromotePanel.NoOption"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim) ]; }
			for (int32 O = 0; O < D->Options.Num(); ++O)
			{
				List->AddSlot().AutoHeight().Padding(0.0f, 1.0f).HAlign(HAlign_Left) [ Button(FText::FromString(D->Options[O].Label), 1, O, true, D->Options[O].Item == R.Item, EXWButtonKind::ListItem) ];
			}
			Body->AddSlot().AutoHeight().Padding(16.0f, 2.0f, 0.0f, 4.0f)
			[
				SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(8.0f, 6.0f)) [ List ]
			];
		}
	}

	Section(XWText::Get(TEXT("PromotePanel.GodSkill")));
	for (int32 I = 0; I < D->Skills.Num(); ++I)
	{
		const FXWPromoteSkillCard& C = D->Skills[I];
		if (I == 0 || D->Skills[I - 1].Group != C.Group)   // 打法分组（第 4 步 4e-3）
		{
			Body->AddSlot().AutoHeight().Padding(0.0f, I == 0 ? 2.0f : 8.0f, 0.0f, 1.0f)
			[
				SNew(STextBlock).Text(FText::FromString(XWText::Fmt(TEXT("PromotePanel.Playstyle"), TEXT("Name"), FText::FromString(C.Group)))).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(XWColors::GoldHi)
			];
		}
		Body->AddSlot().AutoHeight().Padding(0.0f, 3.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).BorderBackgroundColor(C.bSelected ? XWColors::Gold : FLinearColor::White).Padding(FMargin(10.0f, 6.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(C.bSelected ? XWColors::GoldHi : C.bTaken ? XWColors::PaperDim : XWColors::Paper) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.Detail)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ Button(C.bSelected ? XWText::Get(TEXT("PromotePanel.Picked")) : XWText::Get(TEXT("PromotePanel.Pick")), 2, I, !C.bTaken, C.bSelected, EXWButtonKind::ListItem,
					C.bTaken ? XWText::Fmt(TEXT("PromotePanel.TakenBy"), TEXT("Holder"), FText::FromString(C.Holder)) : FString()) ]
			]
		];
	}

	Section(XWText::Get(TEXT("PromotePanel.Preview")));
	Line(D->Preview, D->Chance < 1.0f ? XWColors::GoldHi : XWColors::Paper, EXWFontSize::Body);
	if (!D->Why.IsEmpty()) { Line(D->Why, XWColors::CinnabarHi); }
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		Button(XWText::Get(TEXT("PromotePanel.Promote")), 10, 0, D->bCanPromote, false, EXWButtonKind::Primary, D->Why)
	];
}

