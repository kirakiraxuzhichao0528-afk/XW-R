// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWC3ReadPanel.h"

#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Game/XWDemoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"

namespace XWC3Read
{
	using namespace XWTheme;
	using namespace XWC3;

	TSharedRef<SWidget> Frame(const FText& Title, const TSharedRef<SWidget>& Content, FSimpleDelegate OnClose)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark)).Visibility(EVisibility::HitTestInvisible)]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(112.f, 134.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(1366.f).HeightOverride(740.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SPanelC3).Title(Title).Padding(FMargin(26.f, 34.f, 26.f, 16.f))[Content]]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -14.f, -14.f, 0.f))[CloseButton(OnClose)]
				]
			];
	}

	FText PersonName(const FXWWorld& World, FPersonHandle Person)
	{
		if (!World.GetEntities().FindPerson(Person)) { return XWText::Get(TEXT("UI.Read.None")); }
		return FText::FromString(XWFamily::GetDisplayName(World, Person));
	}

	FText CityName(const FXWWorld& World, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		return C ? FText::FromString(C->Name) : XWText::Get(TEXT("UI.Read.None"));
	}

	int32 YearOf(const FXWWorld& World, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(World, Turn).Year; }

	void SelectPerson(FPersonHandle Person)
	{
		UWorld* W = GWorld;
		if (AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr) { PC->SelectPerson(Person); }
	}

	void SelectCity(FCityHandle City)
	{
		XWC3City::Open(City);   // 第 13 步的新城市面板（压一层，Esc 回原处）
	}

	namespace
	{
		void AddItem(TArray<FMenuItem>& Items, const TCHAR* Icon, const FText& InText, const FText& Note, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M;
			M.Icon = Icon; M.Text = InText; M.Note = Note; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
			Items.Add(M);
		}
	}

	TSharedRef<SWidget> PersonMenu(FPersonHandle Person)
	{
		return XWC3Person::MakeMenu(Person);   // C3 第 12 步：人的菜单只有一张（规格-12 第四节）
	}

	TSharedRef<SWidget> CityMenu(FCityHandle City)
	{
		const FXWWorld* W = XWC3Court::World();
		TArray<FMenuItem> Items;
		const FCityHandle C = City;
		AddItem(Items, TEXT("person"), XWText::Get(TEXT("UI.Read.Menu.ViewCity")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([C]() { SelectCity(C); }));
		const FPersonHandle Gov = W ? XWGovernor::GetGovernor(*W, City) : FPersonHandle();
		AddItem(Items, TEXT("person"), XWText::Get(TEXT("UI.Read.Menu.ViewGovernor")), Gov.IsSet() ? FText::GetEmpty() : XWText::Get(TEXT("UI.Read.Menu.NoGovernor")), false, Gov.IsSet(), false,
			FSimpleDelegate::CreateLambda([Gov]() { SelectPerson(Gov); }));
		AddItem(Items, TEXT("locate"), XWText::Get(TEXT("UI.Read.Menu.Locate")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([C]()
		{
			const FXWWorld* W2 = XWC3Court::World();
			const FCity* Ci = W2 ? W2->GetCities().Find(C) : nullptr;
			if (Ci) { XWC3Court::FocusTile(Ci->CenterTile); }
		}));
		return ContextMenu(Label(W ? CityName(*W, City) : FText::GetEmpty(), Sans(ESize::S), Cream), Items);
	}

	TSharedRef<SWidget> PersonLink(FPersonHandle Person, const FSlateFontInfo& Font)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !W->GetEntities().FindPerson(Person)) { return Label(XWText::Get(TEXT("UI.Read.None")), Font, Dim); }
		const FPersonHandle P = Person;
		return SNew(SLink).Text(PersonName(*W, Person)).Font(Font)
			.OnClicked(FSimpleDelegate::CreateLambda([P]() { XWC3Person::Open(P); }))   // C3 第 12 步：开新人物面板
			.Menu([P]() { return PersonMenu(P); });
	}

	TSharedRef<SWidget> CityLink(FCityHandle City, const FSlateFontInfo& Font)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !W->GetCities().Find(City)) { return Label(XWText::Get(TEXT("UI.Read.None")), Font, Dim); }
		const FCityHandle C = City;
		return SNew(SLink).Text(CityName(*W, City)).Font(Font)
			.OnClicked(FSimpleDelegate::CreateLambda([C]() { SelectCity(C); }))
			.Menu([C]() { return CityMenu(C); });
	}

	TSharedRef<SWidget> Dot(bool bOn)
	{
		return SNew(SBox).WidthOverride(bOn ? 9.f : 0.f).HeightOverride(9.f).Visibility(bOn ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Red))];
	}

	FTipFactory Tip(const FText& Title, const TArray<FText>& Lines, const FText& Flavor)
	{
		return [Title, Lines, Flavor](int32)
		{
			FTipContent C;
			C.Title = Title;
			for (const FText& L : Lines) { C.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 280.f)); }
			C.Flavor = Flavor;
			return C;
		};
	}

	TSharedRef<SWidget> TableRow(const TArray<TSharedRef<SWidget>>& Cells, const TArray<float>& Widths, bool bHead)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			const float Wd = Widths.IsValidIndex(I) ? Widths[I] : 0.f;
			if (Wd > 0.f) { Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Wd)[Cells[I]]]; }
			else { Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Cells[I]]; }
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(6.f, bHead ? 2.f : 4.f))[Row]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line3))]];
	}

	TSharedRef<SWidget> Plain(const FText& Txt, const FLinearColor& Color, bool bBold)
	{
		return Label(Txt, Sans(ESize::M, bBold), Color);
	}
}
