// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWOraclePanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementTypes.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/ResourceTypes.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Oracles.h"
#include "World/Rituals.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWOraclePanel"

FString FXWOraclePanelData::Signature() const
{
	FString S = Header + Notice + FString::Join(OracleLines, TEXT("/")) + FString::Join(RunLines, TEXT("/"));
	for (const FXWOracleVictim& V : Victims)
	{
		S += V.Title + FString::Join(V.HostNames, TEXT(",")) + FString::FromInt(V.HostIndex);
		for (const FXWOracleOption& O : V.Options) { S += O.Label + O.Detail + O.Why + (O.bEnabled ? TEXT("1") : TEXT("0")) + (O.bOracle ? TEXT("@") : TEXT("")); }
	}
	for (const FXWOracleLuxury& L : Luxuries) { S += L.Id.ToString() + FString::FromInt(L.Count) + (L.bChecked ? TEXT("+") : TEXT("-")) + (L.bEnabled ? TEXT("1") : TEXT("0")); }
	return S;
}

namespace
{
	FString PersonNameOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : FString(TEXT("?"));
	}

	FString ItemNameOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (!It) { return TEXT("?"); }
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		const FString Name = Def ? Def->DisplayName : It->DefId.ToString();
		if (Def && Def->Category == XWItems::GetAppeasementCategory()) { return FString::Printf(TEXT("%s（%s）"), *Name, GetAppeasementTierName((EAppeasementTier)It->Tier)); }
		return Name;
	}

	/** 能主持的人：本文明、有信仰、站着、没在主持别的仪式 */
	bool CanHost(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->Civilization == Civ && P->BelievedGod.IsSet() && P->IsStanding() && !P->bRogue && !P->IsMonster() && !XWRituals::IsHost(World, H);
	}

	FCityHandle NearestOwnCity(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		FCityHandle Best;
		int32 BestD = MAX_int32;
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			const int32 D = City && Tile != INDEX_NONE ? World.GetGrid().GetDistance(City->CenterTile, Tile) : 0;
			if (City && D < BestD) { BestD = D; Best = H; }
		}
		return Best;
	}

	/** 一行祭品的仪式按钮：每种能献这一类的仪式一个（祈愿三个）；按默认主持者算花费、检查能不能下 */
	void AddOptions(const FXWWorld& World, FCivilizationHandle Civ, FXWOracleVictim& V, ERitualVictim Kind, FCityHandle PrayerCity, const TArray<FName>& Luxuries)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (const FRitualDef& Def : XWRituals::GetAll())
		{
			if (!Def.Victims.Contains(Kind)) { continue; }
			const int32 Variants = Def.Reward == ERitualReward::Prayer ? (int32)EPrayerKind::Num : 1;
			for (int32 K = 0; K < Variants; ++K)
			{
				FXWOracleOption O;
				O.Ritual = Def.Id;
				O.Label = Def.Name;
				FXWCommand Cmd;
				Cmd.Verb = ECommandVerb::Sacrifice;
				Cmd.Source = ECommandSource::Player;
				Cmd.Id = Def.Id;
				Cmd.Target = V.Target;
				Cmd.Item = V.Item;
				Cmd.Ids = Luxuries;
				const float Mult = Def.RewardCoefficient + Luxuries.Num() * World.RitualParams.LuxuryBonus;
				if (Def.Reward == ERitualReward::Prayer)
				{
					O.Slot = K;
					O.TargetCity = PrayerCity;
					O.Label += FString(TEXT("·")) + GetPrayerKindName((EPrayerKind)K);
					Cmd.Slot = K;
					Cmd.TargetCity = PrayerCity;
				}
				// 花费与得到什么
				int32 Turns = 0;
				float PerTurn = 0.0f;
				XWRituals::EstimateCost(World, Cmd, Turns, PerTurn);
				FString Gain;
				if (V.Item.IsSet())
				{
					const FItemInstance* It = World.Items.Find(V.Item);
					const float Reason = It ? It->StoredReason : 0.0f;
					Gain = FString::Printf(TEXT("理性 %.0f 归神 · 国库神性 +%.0f"), Reason, Reason * Mult);
				}
				else if (Def.Reward == ERitualReward::Prayer)
				{
					const float D = XWRituals::GetVictimDivinity(World, V.Target);
					const FRitualParams& P = World.RitualParams;
					const int32 Lasts = FMath::Max(1, FMath::RoundToInt((FMath::RoundToInt(P.PrayerBaseTurns) + FMath::CeilToInt(D / FMath::Max(1.0f, P.PrayerTurnsPerDivinity))) * Mult));
					const FCity* City = World.GetCities().Find(PrayerCity);
					Gain = FString::Printf(TEXT("「%s」%s %d 回合"), City ? *City->Name : TEXT("?"), GetPrayerKindName((EPrayerKind)K), Lasts);
				}
				else
				{
					const float D = XWRituals::GetVictimDivinity(World, V.Target);
					Gain = FString::Printf(TEXT("神性 %.0f 给神 · 回国库 %.0f"), D * Def.GodDivinityShare, D * (1.0f - Def.GodDivinityShare) * Mult);
				}
				O.Detail = FString::Printf(TEXT("%d 回合 · 共 %.0f 神性 · %s"), Turns, Turns * PerTurn, *Gain);
				O.bOracle = XWOracles::WouldAdvance(World, Civ, Cmd);
				// 能不能下：按默认主持者问一遍指令层（D-6b 按钮先全灰，只把原因写出来）
				if (C && !C->Progress.HasResearched(Def.Unlock))
				{
					const FString Node = Def.Unlock.ToString();
					O.Why = FString::Printf(TEXT("还没研究出「%s」"), *Node);
				}
				else if (!V.Hosts.IsValidIndex(V.HostIndex)) { O.Why = TEXT("没有能主持的人"); }
				else
				{
					Cmd.Actor = V.Hosts[V.HostIndex];
					Cmd.Issuer = XWRituals::GetOrderer(World, Cmd.Actor);
					if (!Cmd.Issuer.IsSet()) { O.Why = TEXT("律令之后才有王和城主下令"); }
					else
					{
						const FCommandResult R = XWCommand::Check(World, Cmd);
						if (!R.bOk) { O.Why = R.Text; }
						else { O.bEnabled = true; }
					}
				}
				V.Options.Add(O);
			}
		}
	}
}

FString XWOraclePanel::TopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleHand* Hand = World.OracleHands.Find(Civ);
	const FOracleDef* Def = Hand ? XWOracles::Find(Hand->Card) : nullptr;
	if (!Def) { return TEXT("神谕"); }
	return FString::Printf(TEXT("神谕：%s · 还剩 %d 回合"), *Def->Name, FMath::Max(0, Hand->Deadline - World.GetCurrentTurn() + 1));
}

FXWCommand XWOraclePanel::MakeCommand(const FXWWorld& World, const FXWOracleVictim& Victim, const FXWOracleOption& Option, const TArray<FName>& Luxuries)
{
	FXWCommand C;
	C.Verb = ECommandVerb::Sacrifice;
	C.Source = ECommandSource::Player;
	C.Actor = Victim.Hosts.IsValidIndex(Victim.HostIndex) ? Victim.Hosts[Victim.HostIndex] : FPersonHandle();
	C.Issuer = XWRituals::GetOrderer(World, C.Actor);
	C.City = XWRituals::GetDeciderCity(World, C.Actor);
	C.Id = Option.Ritual;
	C.Target = Victim.Target;
	C.Item = Victim.Item;
	C.Slot = Option.Slot;
	C.TargetCity = Option.TargetCity;
	C.Ids = Luxuries;
	return C;
}

void XWOraclePanel::Build(const FXWWorld& World, FCivilizationHandle CivHandle, const FXWOracleSelection& Sel, FXWOraclePanelData& Out)
{
	Out = FXWOraclePanelData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Header = FString::Printf(TEXT("献祭与神谕 · 国库神性 %.0f（每回合 %+.0f）"), Civ->GetTreasury(EYieldType::Divinity), PerTurn.Get(EYieldType::Divinity));
	Out.TopBarText = TopBarText(World, CivHandle);
	const bool bAnyRitual = XWRituals::GetAll().ContainsByPredicate([Civ](const FRitualDef& R) { return Civ->Progress.HasResearched(R.Unlock); });

	// --- 左栏：神谕 ---
	const FOracleHand* Hand = World.OracleHands.Find(CivHandle);
	const FOracleDef* Card = Hand ? XWOracles::Find(Hand->Card) : nullptr;
	if (Card)
	{
		Out.OracleLines.Add(FString::Printf(TEXT("「%s」· %s"), *Card->Name, GetOracleThemeName(Card->Theme)));
		Out.OracleLines.Add(TEXT("要求：") + XWOracles::DescribeRequirement(*Card, Hand->Progress));
		Out.OracleLines.Add(FString::Printf(TEXT("还剩 %d 回合（到第 %d 回合）"), FMath::Max(0, Hand->Deadline - World.GetCurrentTurn() + 1), Hand->Deadline));
		const FString Words = XWOracles::GetWords(World, CivHandle, *Card);
		if (!Words.IsEmpty()) { Out.OracleLines.Add(FString::Printf(TEXT("神的话：「%s」"), *Words)); }
		Out.OracleLines.Add(TEXT("完成：") + XWOracles::DescribeRewards(*Card, World.IsPlayerControlled(CivHandle)));
		Out.OracleLines.Add(FString::Printf(TEXT("背离 %d 次；%s"), Hand->Defiance, *XWOracles::DescribeBacklash(World, CivHandle)));
	}
	else if (!bAnyRitual)
	{
		Out.OracleLines.Add(TEXT("解锁献祭之后，神才会降下神谕"));
	}
	else
	{
		Out.OracleLines.Add(FString::Printf(TEXT("没有神谕：下一张最早第 %d 回合"), Hand ? Hand->NextDealTurn : World.OracleParams.FirstTurn));
		Out.OracleLines.Add(FString::Printf(TEXT("背离 %d 次"), Hand ? Hand->Defiance : 0));
	}

	// --- 中栏：进行中的仪式 ---
	for (const FRitualRun& R : World.Rituals)
	{
		if (R.Civ != CivHandle) { continue; }
		const FRitualDef* Def = XWRituals::Find(R.Ritual);
		const FString What = R.Item.IsSet() ? ItemNameOf(World, R.Item) : PersonNameOf(World, R.Victim);
		Out.RunLines.Add(FString::Printf(TEXT("%s：%s 主持，献 %s · 第 %d / %d 回合 · 每回合国库神性 −%.0f%s"), Def ? *Def->Name : *R.Ritual.ToString(),
			*PersonNameOf(World, R.Host), *What, R.TurnsDone, R.TurnsTotal, R.PerTurn, R.Luxuries.Num() > 0 ? *FString::Printf(TEXT(" · 带奇珍 %d 份"), R.Luxuries.Num()) : TEXT("")));
	}
	if (Out.RunLines.Num() == 0) { Out.RunLines.Add(TEXT("没有进行中的仪式")); }
	Out.RunLines.Add(TEXT("主持者走开或交战、祭品被救走或不在了、供品不在库里、国库付不起，仪式就作废，已花的不退"));

	if (!bAnyRitual) { Out.Notice = TEXT("律令之后才能献祭：契约神谕解锁血饲和供奉，皈依神谕解锁祈愿"); }

	// --- 奇珍（附带，D-6c）：库里有的，按 Id 排；勾的只留还在库里、没超份数的 ---
	TArray<FName> LuxIds;
	Civ->ResourceStockpile.GetKeys(LuxIds);
	LuxIds.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	TArray<FName> Chosen;
	for (const FName& Id : LuxIds)
	{
		const FResourceDefinition* Def = XWResources::Find(Id);
		const int32 Count = FMath::FloorToInt(Civ->GetStockpile(Id));
		if (!Def || Def->Class != EResourceClass::Luxury || Count < 1) { continue; }
		FXWOracleLuxury L;
		L.Id = Id;
		L.Name = Def->DisplayName;
		L.Count = Count;
		L.bChecked = Sel.Luxuries.Contains(Id) && Chosen.Num() < World.RitualParams.LuxuryMaxPieces;
		if (L.bChecked) { Chosen.Add(Id); }
		Out.Luxuries.Add(L);
	}
	for (FXWOracleLuxury& L : Out.Luxuries) { L.bEnabled = L.bChecked || Chosen.Num() < World.RitualParams.LuxuryMaxPieces; }
	auto PickHost = [&Sel](FXWOracleVictim& V)
	{
		const FPersonHandle* Want = Sel.Hosts.Find(V.Key);
		const int32 I = Want ? V.Hosts.IndexOfByKey(*Want) : INDEX_NONE;
		V.HostIndex = I == INDEX_NONE ? 0 : I;
	};
	auto KeyOf = [](const TCHAR* Prefix, int32 Index, int32 Generation) { return FString::Printf(TEXT("%s%d.%d"), Prefix, Index, Generation); };

	// --- 右栏：能献的 ---
	// ① 地图上倒下的别人：身边（同一格或挨着）有本国能主持的人才列
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
	{
		if (!P.IsOnMap() || !P.IsIncapacitated() || XWRituals::IsVictim(World, H)) { return; }
		const ERitualVictim Kind = XWRituals::ClassifyVictim(World, CivHandle, H);
		if (Kind == ERitualVictim::Num || Kind == ERitualVictim::OwnPerson) { return; }
		FXWOracleVictim V;
		V.Target = H;
		TArray<int32> Tiles;
		World.GetGrid().GetNeighbors(P.TileIndex, Tiles);
		Tiles.Insert(P.TileIndex, 0);
		for (int32 T : Tiles)
		{
			for (FPersonHandle Q : World.GetOccupancy().GetPeopleAt(T))
			{
				if (Q != H && CanHost(World, CivHandle, Q)) { V.Hosts.Add(Q); V.HostNames.Add(PersonNameOf(World, Q)); }
			}
		}
		if (V.Hosts.Num() == 0) { return; }
		V.Key = KeyOf(TEXT("P"), H.Index, H.Generation);
		PickHost(V);
		V.Title = FString::Printf(TEXT("%s（%s）"), *P.Name, GetRitualVictimName(Kind));
		AddOptions(World, CivHandle, V, Kind, NearestOwnCity(World, CivHandle, World.GetEntities().FindPerson(V.Hosts[V.HostIndex])->TileIndex), Chosen);
		Out.Victims.Add(MoveTemp(V));
	});

	// ② 城里的本国的人、③ 库里的安抚物和装备
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		TArray<FPersonHandle> CityHosts;
		for (FPersonHandle Q : City->Citizens) { if (CanHost(World, CivHandle, Q)) { CityHosts.Add(Q); } }
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || XWRituals::IsVictim(World, H)) { continue; }
			FXWOracleVictim V;
			V.Target = H;
			for (FPersonHandle Q : CityHosts) { if (Q != H) { V.Hosts.Add(Q); V.HostNames.Add(PersonNameOf(World, Q)); } }
			V.Key = KeyOf(TEXT("P"), H.Index, H.Generation);
			V.bOwnPerson = true;
			V.bProtagonist = P->bProtagonist;
			V.bKing = XWDiplomacy::GetKing(World, CivHandle) == H;
			PickHost(V);
			V.Title = FString::Printf(TEXT("%s（本国的人 · 「%s」· 神性上限 %.0f%s）"), *P->Name, *City->Name, XWRituals::GetVictimDivinity(World, H), P->bProtagonist ? TEXT(" · 主角") : V.bKing ? TEXT(" · 王") : TEXT(""));
			AddOptions(World, CivHandle, V, ERitualVictim::OwnPerson, CityHandle, Chosen);
			Out.Victims.Add(MoveTemp(V));
		}
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, CityHandle, Stored);
		TMap<FString, int32> Seen;   // 同种同品级只列一件，写有几件
		TArray<int32> RowOf;
		for (FItemHandle Item : Stored)
		{
			const ERitualVictim Kind = XWRituals::ClassifyItem(World, Item);
			const FItemInstance* It = World.Items.Find(Item);
			if (Kind == ERitualVictim::Num || !It || XWRituals::IsItemOffered(World, Item)) { continue; }
			const FString Key = FString::Printf(TEXT("%s#%d"), *It->DefId.ToString(), (int32)It->Tier);
			if (int32* Row = Seen.Find(Key)) { ++RowOf[*Row]; continue; }
			FXWOracleVictim V;
			V.Item = Item;
			for (FPersonHandle Q : CityHosts) { V.Hosts.Add(Q); V.HostNames.Add(PersonNameOf(World, Q)); }
			V.Key = KeyOf(TEXT("I"), Item.Index, Item.Generation);
			PickHost(V);
			V.Title = FString::Printf(TEXT("%s（%s · 理性 %.0f）"), *ItemNameOf(World, Item), GetRitualVictimName(Kind), It->StoredReason);
			AddOptions(World, CivHandle, V, Kind, CityHandle, Chosen);
			Seen.Add(Key, Out.Victims.Num());
			RowOf.SetNumZeroed(Out.Victims.Num() + 1);
			RowOf[Out.Victims.Num()] = 1;
			Out.Victims.Add(MoveTemp(V));
		}
		for (int32 I = 0; I < RowOf.Num(); ++I)
		{
			if (RowOf[I] > 1 && Out.Victims.IsValidIndex(I)) { Out.Victims[I].Title += FString::Printf(TEXT(" ×%d"), RowOf[I]); }
		}
	}
	if (Out.Notice.IsEmpty() && Out.Victims.Num() == 0) { Out.Notice = TEXT("现在没有能献的：倒下的人或怪物要有本国的人站在旁边"); }
}

// ---------------------------------------------------------------------------

void SXWOraclePanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnHost = InArgs._OnHost;
	OnLuxury = InArgs._OnLuxury;
	OnIssue = InArgs._OnIssue;
	TFunction<const FXWOraclePanelData*()> Get = DataGetter;
	auto Column = [](const FText& Title, TSharedPtr<SVerticalBox>& Box, float Width) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(Width)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(STextBlock).Text(Title).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Box, SVerticalBox) ]
			]
		];
	};

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([Get]() { const FXWOraclePanelData* D = Get ? Get() : nullptr; return D ? FText::FromString(D->Header) : FText::GetEmpty(); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Close", "关闭（Esc）")).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f) [ Column(LOCTEXT("Oracle", "神谕"), OracleBox, 300.0f) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f) [ Column(LOCTEXT("Runs", "进行中的仪式"), RunBox, 280.0f) ]
					+ SHorizontalBox::Slot().AutoWidth() [ Column(LOCTEXT("Victims", "能献的"), VictimBox, 520.0f) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f) [ SAssignNew(LuxuryBox, SVerticalBox) ]
			]
		]
	];
	Rebuild();
}

void SXWOraclePanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWOraclePanelData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWOraclePanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWOraclePanel::Rebuild()
{
	if (!OracleBox.IsValid() || !RunBox.IsValid() || !VictimBox.IsValid() || !LuxuryBox.IsValid()) { return; }
	LuxuryBox->ClearChildren();
	OracleBox->ClearChildren();
	RunBox->ClearChildren();
	VictimBox->ClearChildren();
	const FXWOraclePanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [](TSharedPtr<SVerticalBox>& Box, const FString& Text, const FLinearColor& Color, bool bBold = false)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	for (int32 I = 0; I < D->OracleLines.Num(); ++I) { Line(OracleBox, D->OracleLines[I], I == 0 ? XWColors::GoldHi : XWColors::Paper, I == 0); }
	for (const FString& L : D->RunLines) { Line(RunBox, L, XWColors::Paper); }
	if (!D->Notice.IsEmpty()) { Line(VictimBox, D->Notice, XWColors::PaperDim); }
	for (int32 VI = 0; VI < D->Victims.Num(); ++VI)
	{
		const FXWOracleVictim& V = D->Victims[VI];
		TSharedRef<SWrapBox> HostRow = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 2.0f));
		HostRow->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(V.HostNames.Num() > 0 ? TEXT("主持：") : TEXT("主持：没有能主持的人"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
		];
		for (int32 HI = 0; HI < V.HostNames.Num(); ++HI)   // 玩家选主持者（D-6c）：一人一个按钮，选中的高亮
		{
			const FString Key = V.Key;
			HostRow->AddSlot()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(FText::FromString(V.HostNames[HI])).bSelected(HI == V.HostIndex)
				.OnClicked_Lambda([this, Key, HI]() { OnHost.ExecuteIfBound(Key, HI); })
			];
		}
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(V.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f) [ HostRow ];
		for (int32 OI = 0; OI < V.Options.Num(); ++OI)
		{
			const FXWOracleOption& O = V.Options[OI];
			const FString Text = FString::Printf(TEXT("%s · %s%s"), *O.Label, *O.Detail, O.bOracle ? TEXT(" · 合神谕") : TEXT(""));
			Card->AddSlot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(FText::FromString(Text)).IsEnabled(O.bEnabled)
				.DisabledReason(FText::FromString(O.Why))
				.OnClicked_Lambda([this, VI, OI]() { OnIssue.ExecuteIfBound(VI, OI); })
			];
			if (!O.Why.IsEmpty())
			{
				Card->AddSlot().AutoHeight().Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock).Text(FText::FromString(O.Why)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
				];
			}
		}
		VictimBox->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(10.0f, 8.0f)) [ Card ]
		];
	}

	// 奇珍（D-6c）：勾了的随下一次献祭一起献上
	if (D->Luxuries.Num() > 0)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 4.0f));
		Row->AddSlot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(LOCTEXT("LuxHint", "附带奇珍（每份回报 +0.5，最多 3 种、不能同种；开始时扣，作废不退）：")).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
		];
		for (const FXWOracleLuxury& L : D->Luxuries)
		{
			const FName Id = L.Id;
			Row->AddSlot()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption)
				.Text(FText::FromString(FString::Printf(TEXT("%s%s ×%d"), L.bChecked ? TEXT("已选 · ") : TEXT(""), *L.Name, L.Count)))
				.bSelected(L.bChecked).IsEnabled(L.bEnabled)
				.OnClicked_Lambda([this, Id]() { OnLuxury.ExecuteIfBound(Id); })
			];
		}
		LuxuryBox->AddSlot().AutoHeight() [ Row ];
	}
}

#undef LOCTEXT_NAMESPACE
