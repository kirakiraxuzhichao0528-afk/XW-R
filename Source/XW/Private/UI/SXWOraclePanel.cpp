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
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"
#include "World/Family.h"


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
	FString ItemNameOf(const FXWWorld& World, FItemHandle H)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (!It) { return TEXT("?"); }
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		const FString Name = Def ? Def->DisplayName : It->DefId.ToString();
		if (Def && Def->Category == XWItems::GetAppeasementCategory()) { return XWText::Fmt(TEXT("OraclePanel.ItemTier"), TEXT("Name"), FText::FromString(Name), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier))); }
		return Name;
	}

	const FName OfferAction(TEXT("Offer"));
}

// 第一版落地 L5b 起：面板只是最小改动（左栏手上的神谕、右栏「摆着的三条」与「能献上的」两种行，各一个按钮）；
// 三选一与神谕面板的样子以后照界面卡重做（神谕卡「呈现需求」），这里不再加东西

FString XWOraclePanel::TopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	(void)World; (void)Civ;
	return XWText::Str(TEXT("OraclePanel.TopOracle"));   // 模板神谕 2026-11-07 删（D1-7）；神谕牌 C1 再接
}

FXWCommand XWOraclePanel::MakeCommand(const FXWWorld& World, const FXWOracleVictim& Victim, const FXWOracleOption& Option, const TArray<FName>& Luxuries)
{
	FXWCommand C;
	C.Source = ECommandSource::Player;
	C.Issuer = World.GetProtagonist();
	C.Verb = ECommandVerb::Sacrifice;
	C.Target = Victim.Target;
	C.Item = Victim.Item;
	return C;
}

void XWOraclePanel::Build(const FXWWorld& World, FCivilizationHandle CivHandle, const FXWOracleSelection& Sel, FXWOraclePanelData& Out)
{
	Out = FXWOraclePanelData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	const FYields PerTurn = World.ComputeCivilizationYields(CivHandle);
	Out.Header = XWText::Fmt(TEXT("OraclePanel.Header"), TEXT("Divinity"), XWText::Num(XWHoldings::Get(World, FHolder::Treasury(CivHandle), EYieldType::Divinity)), TEXT("PerTurn"), XWText::Signed(PerTurn.Get(EYieldType::Divinity)));
	Out.TopBarText = TopBarText(World, CivHandle);

	// 左栏：手上的神谕；右栏：能献上的。模板神谕 2026-11-07 删（D1-7），献上要神谕牌要（C1），这一版都空着
	Out.OracleLines.Add(XWText::Fmt(TEXT("OraclePanel.NoOracle"), TEXT("Turn"), XWText::Int(0)));
	if (Out.Victims.Num() == 0) { Out.Notice = XWText::Str(TEXT("OraclePanel.NoVictim")); }
}

