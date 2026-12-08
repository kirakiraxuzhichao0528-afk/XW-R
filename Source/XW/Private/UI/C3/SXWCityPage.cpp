// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWCityPage.h"

#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWErrandsPanel.h"
#include "UI/C3/SXWMarketPanel.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/SXWTileCard.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "Game/XWDemoPlayerController.h"
#include "Progress/ProgressTypes.h"
#include "Vision/VisionTypes.h"
#include "Misc/ConfigCacheIni.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/BuildingModifiers.h"
#include "World/Captives.h"
#include "World/Cases.h"
#include "World/Chronicle.h"
#include "World/CityBorders.h"
#include "World/CityDefense.h"
#include "World/CityGrowth.h"
#include "World/CityPlans.h"
#include "World/CityYields.h"
#include "World/CourtDay.h"
#include "World/Diplomacy.h"
#include "World/Disasters.h"
#include "World/Documents.h"
#include "World/EquipmentTypes.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Loyalty.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Monsters.h"
#include "World/Offices.h"
#include "World/ProductionItem.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "World/Revenue.h"
#include "World/Serenity.h"
#include "World/TradeRoutes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3CityImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const TCHAR* Section = TEXT("XW.C3.City");   // 本机界面设置：上次停哪页、每页展开了哪几块
	const int32 PageCount = 3;
	const TCHAR* PageKeys[] = { TEXT("UI.City.TabYield"), TEXT("UI.City.TabPeople"), TEXT("UI.City.TabDefense") };
	const TCHAR* PageIcons[] = { TEXT("city/y-prod"), TEXT("city/i-pop"), TEXT("icon/ic-shield") };   // 页签的图标
	const TCHAR* YieldIcons[] = { TEXT("city/y-food"), TEXT("city/y-prod"), TEXT("city/y-gold"), TEXT("city/y-sci"), TEXT("city/y-cul"), TEXT("city/y-div") };

	// --- 本机界面设置 -------------------------------------------------------------

	int32& LastPage() { static int32 V = INDEX_NONE; return V; }
	TSet<FName>& Opened() { static TSet<FName> V; return V; }
	bool& Loaded() { static bool bValue = false; return bValue; }

	void LoadSettings()
	{
		if (Loaded()) { return; }
		Loaded() = true;
		int32 P = 0;
		if (GConfig && GConfig->GetInt(Section, TEXT("Page"), P, GGameUserSettingsIni)) { LastPage() = FMath::Clamp(P, 0, PageCount - 1); }
		FString S;
		if (GConfig && GConfig->GetString(Section, TEXT("Open"), S, GGameUserSettingsIni))
		{
			TArray<FString> Parts;
			S.ParseIntoArray(Parts, TEXT(","));
			for (const FString& X : Parts) { Opened().Add(FName(*X)); }
		}
		else { for (const TCHAR* Id : { TEXT("Sources"), TEXT("Work"), TEXT("Captives"), TEXT("Disasters") }) { Opened().Add(Id); } }   // 默认展开照样张说明
	}

	void SaveSettings()
	{
		if (!GConfig) { return; }
		TArray<FString> Parts;
		for (FName N : Opened()) { Parts.Add(N.ToString()); }
		Parts.Sort();
		GConfig->SetInt(Section, TEXT("Page"), FMath::Max(0, LastPage()), GGameUserSettingsIni);
		GConfig->SetString(Section, TEXT("Open"), *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	// --- 小工具 -------------------------------------------------------------------

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText I(int32 N) { return XWText::Int(N); }
	FText N0(float V) { return XWText::Num(V); }
	FText Sg(float V) { return XWText::Signed(V); }
	int32 YearOf(const FXWWorld& W, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(W, Turn).Year; }
	int32 TurnsPerYear() { return FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear); }

	FText PersonName(const FXWWorld& W, FPersonHandle P) { return W.GetEntities().FindPerson(P) ? FText::FromString(XWFamily::GetDisplayName(W, P)) : T(TEXT("UI.City.Nobody")); }
	FText CityName(const FXWWorld& W, FCityHandle C) { const FCity* X = W.GetCities().Find(C); return X ? FText::FromString(X->Name) : T(TEXT("UI.City.Nobody")); }
	FText CivName(const FXWWorld& W, FCivilizationHandle C) { const FCivilization* X = W.GetEntities().FindCivilization(C); return X ? FText::FromString(X->Name) : T(TEXT("UI.City.Nobody")); }

	/** 1 ~ 9 写成汉字（位阶「四阶」）；别的写数字 */
	FText Numeral(int32 N)
	{
		const FString Key = FString::Printf(TEXT("UI.City.Numeral.%d"), N);
		return XWText::Has(*Key) ? XWText::Get(*Key) : I(N);
	}

	TSharedRef<SWidget> Fill(const FLinearColor& C) { return SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(C)); }
	TSharedRef<SWidget> HLine() { return SNew(SBox).HeightOverride(1.f)[Fill(Line2)]; }
	TSharedRef<SWidget> Icon(const FString& Name, float Size, const FLinearColor& Tint)
	{
		const FSlateBrush* B = Image(Name);
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[B ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(B).ColorAndOpacity(FSlateColor(Tint))) : SNullWidget::NullWidget];
	}
	TSharedRef<SWidget> Dot(bool bOn)
	{
		return SNew(SBox).WidthOverride(10.f).HeightOverride(10.f).Visibility(bOn ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Fill(Red)];
	}
	/** 一行字（正文、Sans M） */
	TSharedRef<SWidget> Para(const FText& InText, const FLinearColor& Col = XWTheme::Text, bool bBold = false) { return Label(InText, Sans(ESize::M, bBold), Col, true, 1240.f); }
	FTipFactory TipOf(const FText& Title, const TArray<FText>& Lines, const FText& Flavor = FText::GetEmpty())
	{
		return [Title, Lines, Flavor](int32)
		{
			FTipContent C;
			C.Title = Title;
			for (const FText& L : Lines) { C.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 300.f)); }
			C.Flavor = Flavor;
			return C;
		};
	}
	/** 直达链接：点了开对应的面板（集市、教廷、外交、差事、编年史） */
	TSharedRef<SWidget> GoJump(const FText& InText, FSimpleDelegate Go)
	{
		return SNew(SLink).Text(InText).Font(Sans(ESize::S)).OnClicked(Go);
	}

	// --- 右键菜单（界面风格卡「右键菜单」；权能项灰着，悬停写「第 11 步」） --------------------

	/** 点人名：开人物面板（叠在城市面板上面，看得见） */
	void SelectPerson(FPersonHandle P)
	{
		XWC3Person::Open(P);
	}

	void FocusCity(FCityHandle C)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* X = W ? W->GetCities().Find(C) : nullptr;
		if (X) { XWC3Court::FocusTile(X->CenterTile); }
	}

	FMenuItem Item(const TCHAR* Icon, const FText& InText, const FText& Note, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click = FSimpleDelegate())
	{
		FMenuItem M;
		M.Icon = Icon; M.Text = InText; M.Note = Note; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
		return M;
	}

	TSharedRef<SWidget> MenuHead(const FText& Name, const FText& Sub)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(Name, Kai(ESize::B, true), Cream)]
			+ SVerticalBox::Slot().AutoHeight()[Label(Sub, Sans(ESize::ExtraSmall), Dim)];
	}

	/** 人的右键菜单：全游戏同一张（人物面板那一张：查看、听心声、召见、权能……） */
	TSharedRef<SWidget> PersonMenu(FPersonHandle P)
	{
		return XWC3Person::MakeMenu(P);
	}

	TSharedRef<SWidget> CityMenu(FCityHandle C);
	void OpenRename(FCityHandle City);
	TSharedRef<SWidget> TileMenu(int32 Tile, const FText& Name, const FText& Sub);
	TSharedRef<SWidget> CivMenu(FCivilizationHandle Civ);

	/** 任意一块：左键做 Click，右键在鼠标处出 Menu */
	TSharedRef<SWidget> Clickable(const TSharedRef<SWidget>& Content, FSimpleDelegate Click, TFunction<TSharedRef<SWidget>()> Menu)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(0.f).Cursor(EMouseCursor::Hand)
			.OnMouseButtonDown_Lambda([Click, Menu](const FGeometry&, const FPointerEvent& E)
			{
				if (E.GetEffectingButton() == EKeys::LeftMouseButton) { Click.ExecuteIfBound(); return FReply::Handled(); }
				if (E.GetEffectingButton() == EKeys::RightMouseButton && Menu)
				{
					if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(Menu(), E.GetScreenSpacePosition()); }
					return FReply::Handled();
				}
				return FReply::Unhandled();
			})
			[Content];
	}

	TSharedRef<SWidget> PersonLink(const FXWWorld& W, FPersonHandle P, const FSlateFontInfo& Font = Sans(ESize::M))
	{
		if (!W.GetEntities().FindPerson(P)) { return Label(T(TEXT("UI.City.Nobody")), Font, Dim); }
		return SNew(SLink).Text(PersonName(W, P)).Font(Font).OnClicked(FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); })).Menu([P]() { return PersonMenu(P); });
	}

	TSharedRef<SWidget> CityLink(const FXWWorld& W, FCityHandle C, const FSlateFontInfo& Font = Sans(ESize::M))
	{
		if (!W.GetCities().Find(C)) { return Label(T(TEXT("UI.City.Nobody")), Font, Dim); }
		return SNew(SLink).Text(CityName(W, C)).Font(Font).OnClicked(FSimpleDelegate::CreateLambda([C]() { XWC3City::Open(C); })).Menu([C]() { return CityMenu(C); });
	}

	TSharedRef<SWidget> CivLink(const FXWWorld& W, FCivilizationHandle C, const FSlateFontInfo& Font = Sans(ESize::M))
	{
		if (!W.GetEntities().FindCivilization(C)) { return Label(T(TEXT("UI.City.Nobody")), Font, Dim); }
		return SNew(SLink).Text(CivName(W, C)).Font(Font).Menu([C]() { return CivMenu(C); });
	}

	TSharedRef<SWidget> TileLink(int32 Tile, const FText& Name, const FText& Sub)
	{
		return SNew(SLink).Text(Name).Font(Sans(ESize::M)).OnClicked(FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); }))
			.Menu([Tile, Name, Sub]() { return TileMenu(Tile, Name, Sub); });
	}

	TSharedRef<SWidget> CityMenu(FCityHandle C)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* X = W ? W->GetCities().Find(C) : nullptr;
		const bool bOurs = X && X->Civilization == XWC3Court::YogCiv();
		TArray<FMenuItem> Items;
		Items.Add(Item(TEXT("person"), T(TEXT("UI.City.Menu.ViewCity")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([C]() { XWC3City::Open(C); })));
		const int32 Center = X ? X->CenterTile : INDEX_NONE;
		Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.TileInfo")), FText::GetEmpty(), false, Center != INDEX_NONE, true, FSimpleDelegate::CreateLambda([Center]() { XWC3Tile::Open(Center); })));
		Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.Locate")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([C]() { FocusCity(C); })));
		if (bOurs) { Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.Rename")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([C]() { OpenRename(C); }))); }   // 改城名（P-89）：只本国的城
		return ContextMenu(MenuHead(W ? CityName(*W, C) : FText::GetEmpty(), T(bOurs ? TEXT("UI.City.Menu.OurCity") : TEXT("UI.City.Menu.TheirCity"))), Items);
	}

	/** 改城名（P-89，照文明 6）：输入框 + 确定 / 取消；Enter 确定、Esc 取消；下不成就在框下写规则给的原因 */
	void OpenRename(FCityHandle City)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* X = W ? W->GetCities().Find(City) : nullptr;
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (!X || !H.IsValid()) { return; }
		TSharedRef<FText> Why = MakeShared<FText>();
		TSharedRef<FString> Name = MakeShared<FString>(X->Name);
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		auto Commit = [City, Why, Name, Close]()
		{
			const FXWWorld* W2 = XWC3Court::World();
			if (!W2) { return; }
			FXWCommand C;
			C.Verb = ECommandVerb::RenameCity;
			C.Issuer = W2->GetProtagonist();
			C.City = City;
			C.Reason = *Name;
			const FCommandResult R = XWCommand::Check(*W2, C);
			if (!R.bOk) { *Why = FText::FromString(R.Text); return; }
			XWC3Court::Issue(C);
			Close();
		};
		TSharedRef<SEditableTextBox> Box = SNew(SEditableTextBox).Text(FText::FromString(X->Name)).Font(Sans(ESize::L)).SelectAllTextWhenFocused(true)
			.OnTextChanged_Lambda([Name, Why](const FText& V) { *Name = V.ToString(); *Why = FText::GetEmpty(); })
			.OnTextCommitted_Lambda([Commit](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) { Commit(); } });
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(520.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.City.Rename.Title")))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 4.f)[Label(T(TEXT("UI.City.Rename.Hint")), Sans(ESize::S), Dim, true, 440.f)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[Box]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 14.f)[SNew(STextBlock).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(Bad)).AutoWrapText(true).Text_Lambda([Why]() { return *Why; })]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(180.f).Text(T(TEXT("UI.City.Rename.Ok"))).OnClicked(FSimpleDelegate::CreateLambda(Commit))]
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Common.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
						]
					]
				]
			]);
		FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::SetDirectly);
	}

	TSharedRef<SWidget> TileMenu(int32 Tile, const FText& Name, const FText& Sub)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCityHandle Owner = W ? W->GetCities().GetTileOwner(Tile) : FCityHandle();
		TArray<FMenuItem> Items;
		Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.TileInfo")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([Tile]() { XWC3Tile::Open(Tile); })));
		if (Owner.IsSet()) { Items.Add(Item(TEXT("person"), T(TEXT("UI.City.Menu.ViewCity")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([Owner]() { XWC3City::Open(Owner); }))); }
		Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.Locate")), FText::GetEmpty(), false, true, !Owner.IsSet(), FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); })));
		return ContextMenu(MenuHead(Name, Sub), Items);
	}

	TSharedRef<SWidget> CivMenu(FCivilizationHandle Civ)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCityHandle Capital = W ? W->GetCities().GetCapitalOf(Civ) : FCityHandle();
		TArray<FMenuItem> Items;
		Items.Add(Item(TEXT("person"), T(TEXT("UI.City.Menu.ViewCiv")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([Civ]() { XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Nations, Civ); })));
		if (Capital.IsSet()) { Items.Add(Item(TEXT("locate"), T(TEXT("UI.City.Menu.LocateCapital")), FText::GetEmpty(), false, true, true, FSimpleDelegate::CreateLambda([Capital]() { FocusCity(Capital); }))); }   // 没有首都不列
		Items.Add(Item(TEXT("person"), T(TEXT("UI.City.Menu.Chronicle")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([Civ]() { XWC3Chronicle::FFocus F; F.CivA = Civ; XWC3Chronicle::Open(XWC3Chronicle::EFilter::Civ, F); })));
		return ContextMenu(MenuHead(W ? CivName(*W, Civ) : FText::GetEmpty(), FText::GetEmpty()), Items);
	}

	// --- 折叠块（P8 照规格的样子：块头 36 高、金三角、块名 Kai、结论 · 摘要、直达链接；展开的块头 RedTab 底 + 左 3px 朱） --------

	class SBlock : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBlock) : _bDot(false) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(FName, Id)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(bool, bDot)
			SLATE_ARGUMENT(TSharedPtr<SWidget>, Summary)
			SLATE_ARGUMENT(TSharedPtr<SWidget>, Jump)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			Id = A._Id;
			FSlateFontInfo F = Kai(ESize::B, true);
			F.LetterSpacing = 125;
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(FMargin(34.f, 0.f, 14.f, 0.f)).Cursor(EMouseCursor::Hand)
					.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
					{
						if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
						if (IsOpen()) { Opened().Remove(Id); } else { Opened().Add(Id); }
						SaveSettings();
						Invalidate(EInvalidateWidgetReason::Layout);
						return FReply::Handled();
					})
					[
						SNew(SBox).HeightOverride(36.f).VAlign(VAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Dot(A._bDot)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(118.f)[Label(A._Title, F, Cream)]]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[A._Summary.IsValid() ? A._Summary.ToSharedRef() : SNullWidget::NullWidget]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[A._Jump.IsValid() ? A._Jump.ToSharedRef() : SNullWidget::NullWidget]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).Padding(FMargin(16.f, 10.f, 16.f, 12.f)).Visibility_Lambda([this]() { return IsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
					[A._Content.Widget]
				]
			];
		}
		bool IsOpen() const { return Opened().Contains(Id); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const bool bOpen = IsOpen();
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, Ink2);
			PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(S.X - 3.f, 36.f), bOpen ? RedTab : XWTheme::Panel2);
			if (bOpen)
			{
				PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(3.f, 36.f), Red);
				PaintRect(Out, Layer, Geo, FVector2f(1.5f, 37.5f), FVector2f(S.X - 3.f, 1.f), XWTheme::Line);
			}
			PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Line2, 1.5f, FLinearColor::Transparent, 0.f);
			const FVector2f C(20.f, 19.5f);
			TArray<FVector2f> Tri = bOpen
				? TArray<FVector2f>{ C + FVector2f(-6.f, -4.5f), C + FVector2f(6.f, -4.5f), C + FVector2f(0.f, 4.5f) }
				: TArray<FVector2f>{ C + FVector2f(-4.5f, -6.f), C + FVector2f(4.5f, 0.f), C + FVector2f(-4.5f, 6.f) };
			XWC3::PaintPolygon(Out, Layer + 1, Geo, Tri, Gold);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
	private:
		FName Id;
	};

	/** 产出条的一格：凹底细框，悬停金框（样张 21 .yd / .yd.hov） */
	class SYieldCell : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYieldCell) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot.Padding(FMargin(6.f, 4.f))[A._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, Ink2);
			PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, IsHovered() ? Gold : Line2, 1.5f, FLinearColor::Transparent, 0.f);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
		}
	};

	/** 来源一行前面的小图标（样张 21 .row svg）：按来源种类 */
	FString SourceIcon(const FCityYieldSource& S)
	{
		const FString K = S.Kind.ToString();
		if (K == TEXT("Tiles")) { return TEXT("menu/locate"); }
		if (K == TEXT("Building")) { return TEXT("city/crest"); }
		if (K == TEXT("Morale")) { return TEXT("city/i-mood"); }
		if (K == TEXT("Disaster")) { return TEXT("city/i-") + S.Id.ToString().ToLower(); }   // 灾后余效：火、洪水、旱、地震各用自己的图标
		return TEXT("city/i-pop");
	}

	// --- 产出拆分 -------------------------------------------------------------------

	FText SourceName(const FCityYieldSource& S)
	{
		const FString K = S.Kind.ToString();
		if (K == TEXT("Tiles")) { return S.Count > 0 ? XWTheme::Fmt(TEXT("UI.City.Src.Tiles"), TEXT("N"), I(S.Count)) : XWText::Get(TEXT("UI.City.Src.TilesCenterOnly")); }   // 0 格只写市中心地块；城心固定金币另一行「市中心基础金币」
		if (K == TEXT("Morale")) { return XWTheme::Fmt(TEXT("UI.City.Src.Morale"), TEXT("Level"), XWText::Get(*(TEXT("Enum.ESerenityLevel.") + S.Id.ToString()))); }
		if (K == TEXT("Disaster"))   // 灾后余效：写成什么效果（火烧过的沃土加粮），不只写灾名（「火灾 · 粮食 +4」读着像灾害送粮）
		{
			const FString DKey = TEXT("UI.City.Src.Disaster.") + S.Id.ToString();
			if (XWText::Has(*DKey)) { return XWText::Get(*DKey); }
		}
		const FString Key = TEXT("UI.City.Src.") + K;
		if (K != TEXT("Building") && XWText::Has(*Key)) { return XWText::Get(*Key); }
		return FText::FromString(S.Name.IsEmpty() ? S.Id.ToString() : S.Name);
	}

	/** A1 一格的悬停：这种产出按来源列正负 + 一句用途 + 味道句 */
	FTipFactory YieldTip(const TArray<FCityYieldSource>& Src, EYieldType Y, float Total)
	{
		return [Src, Y, Total](int32)
		{
			FTipContent C;
			C.Title = FText::Format(FText::FromString(TEXT("{0} {1}")), FText::FromString(GetYieldName(Y)), N0(Total));
			for (const FCityYieldSource& S : Src)
			{
				const float V = S.Values.Get(Y);
				if (FMath::Abs(V) < 0.05f) { continue; }
				C.Rows.Add(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(SourceName(S), Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth()[Label(XWText::Signed(V, FMath::Abs(V) < 1.f ? 1 : 0), Sans(ESize::M, true), V >= 0.f ? Good : Bad)]);
			}
			C.Rows.Add(Label(XWText::Get(*(FString(TEXT("UI.City.YieldUse.")) + GetYieldId(Y))), Sans(ESize::S), Dim, true, 280.f));
			C.Flavor = XWText::Get(*(FString(TEXT("UI.City.YieldFlavor.")) + GetYieldId(Y)));
			return C;
		};
	}

	// --- 城市面板 -------------------------------------------------------------------

	class SCityPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCityPage) {}
			SLATE_ARGUMENT(FCityHandle, City)
		SLATE_END_ARGS()
		static TArray<TWeakPtr<SCityPage>>& Live() { static TArray<TWeakPtr<SCityPage>> V; return V; }

		void Construct(const FArguments& A)
		{
			City = A._City;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()   // 压暗；点面板外关
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([]() { Close(); return FReply::Handled(); })
					[Fill(Dark)]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(112.f, 134.f, 0.f, 0.f))
				[
					SNew(SBox).WidthOverride(1366.f).HeightOverride(712.f)   // 同只读面板框：底到 846，键位行在框外
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SPanelC3).bDash(true).Padding(FMargin(0.f, 0.f, 0.f, 0.f))[SAssignNew(Body, SBox)]]   // 关闭钮收进页头行右端，不压角花
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(142.f, 0.f, 0.f, 4.f))   // 让开左下角花
				[
					Keys({ { FText::FromString(TEXT("← →")), T(TEXT("UI.City.KeyPage")) }, { T(TEXT("UI.City.KeyLeft")), T(TEXT("UI.City.KeyFold")) },
						{ T(TEXT("UI.City.KeyLeft")), T(TEXT("UI.City.KeyOpen")) }, { T(TEXT("UI.City.KeyRight")), T(TEXT("UI.City.KeyMenu")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.City.Close")) } })
				]
			];
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left) { SetPage((Page + PageCount - 1) % PageCount); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Right) { SetPage((Page + 1) % PageCount); return FReply::Handled(); }
			return FReply::Unhandled();
		}

		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
			if (Live().Num() > 0) { Live().Pop(); }
		}

		void SetPage(int32 P)
		{
			Page = FMath::Clamp(P, 0, PageCount - 1);
			LastPage() = Page;
			SaveSettings();
			Rebuild();
		}

		int32 Page = 0;
		FCityHandle City;

		void Rebuild();

	private:
		TSharedPtr<SBox> Body;
		bool bInside = true;   // 本国的城，或情报到 L3 内政（看不到的写「未知」）

		TSharedRef<SWidget> Unknown() const { return Para(T(TEXT("UI.City.Unknown")), Dim); }
		TSharedRef<SWidget> Header(const FXWWorld& W, const FCity& C);
		TSharedRef<SWidget> Tabs(const bool bDots[PageCount]);
		TSharedRef<SWidget> YieldStrip(const FXWWorld& W, const TArray<FCityYieldSource>& Src);
		TSharedRef<SWidget> Sources(const FXWWorld& W, const FCity& C, const TArray<FCityYieldSource>& Src, bool& bAlarm);
		TSharedRef<SWidget> Ledger(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Improvements(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Buildings(const FXWWorld& W, const FCity& C);
		TSharedRef<SWidget> Morale(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Work(const FXWWorld& W, const FCity& C);
		TSharedRef<SWidget> Food(const FXWWorld& W, const FCity& C, const TArray<FCityYieldSource>& Src, bool& bAlarm);
		TSharedRef<SWidget> Captives(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Disasters(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Defense(const FXWWorld& W, const FCity& C, bool& bAlarm);
		TSharedRef<SWidget> Captured(const FXWWorld& W, const FCity& C, bool& bShow);
		FText Flavor(const FXWWorld& W, const FCity& C) const;
	};

	/** 页头 C2 归属一行：本国 / 别国与情报层、首都 / 封地、离首都几格 */
	static TSharedRef<SHorizontalBox> OwnerRow(const FXWWorld& W, const FCity& C, FCityHandle City, FCivilizationHandle Yog, bool bOurs)
	{
		TSharedRef<SHorizontalBox> Own = SNew(SHorizontalBox);
		auto AddOwn = [&Own](const TSharedRef<SWidget>& Wd) { Own->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Wd]; };
		auto Sep = [&AddOwn]() { AddOwn(Label(FText::FromString(TEXT("·")), Sans(ESize::S), Dim)); };
		if (C.bUnclaimed) { AddOwn(Label(T(TEXT("UI.City.Unclaimed")), Sans(ESize::S), Bad)); }
		else if (C.bFaithless) { AddOwn(Label(T(TEXT("UI.City.Faithless")), Sans(ESize::S), Bad)); }
		else if (bOurs) { AddOwn(Label(T(TEXT("UI.City.Ours")), Sans(ESize::S), XWTheme::Text)); }
		else
		{
			AddOwn(CivLink(W, C.Civilization, Sans(ESize::S)));
			Sep();
			AddOwn(Label(FText::FromString(GetIntelLayerName(XWDiplomacy::GetIntelLevel(W, Yog, C.Civilization))), Sans(ESize::S), Dim));
		}
		if (C.bIsCapital) { Sep(); AddOwn(Label(T(TEXT("UI.City.Capital")), Sans(ESize::S), Gold)); }
		else if (XWOffices::IsFiefSeat(W, City))
		{
			Sep();
			AddOwn(Label(T(TEXT("UI.City.FiefOf")), Sans(ESize::S), XWTheme::Text));
			AddOwn(PersonLink(W, XWOffices::GetFiefLord(W, City), Sans(ESize::S)));
		}
		else if (bOurs) { Sep(); AddOwn(Label(T(TEXT("UI.City.NotFief")), Sans(ESize::S), Dim)); }
		if (!C.bIsCapital)
		{
			const FCityHandle Cap = W.GetCities().GetCapitalOf(C.Civilization);
			const FCity* CapC = W.GetCities().Find(Cap);
			if (CapC && W.GetGrid().IsValidIndex(CapC->CenterTile) && W.GetGrid().IsValidIndex(C.CenterTile))
			{
				Sep();
				AddOwn(Label(XWTheme::Fmt(TEXT("UI.City.FromCapital"), TEXT("N"), I(W.GetGrid().GetDistance(C.CenterTile, CapC->CenterTile))), Sans(ESize::S), Dim));
			}
		}
		return Own;
	}

	/** 页头 C3 城主一行（不在城 Dim，空缺 Bad）；G 带回城主 */
	static TSharedRef<SHorizontalBox> GovernorRow(const FXWWorld& W, FCityHandle City, FPersonHandle& G)
	{
		TSharedRef<SHorizontalBox> Gov = SNew(SHorizontalBox);
		G = XWGovernor::GetGovernor(W, City);
		if (!G.IsSet()) { Gov->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.City.Vacant")), Sans(ESize::S, true), Bad)]; }
		else
		{
			Gov->AddSlot().AutoWidth().VAlign(VAlign_Center)[PersonLink(W, G, Sans(ESize::S))];
			if (const FOfficeDef* O = XWOffices::GetOffice(W, G))
			{
				const FText Grade = XWTheme::Fmt(O->bJunior ? TEXT("UI.City.GradeJunior") : TEXT("UI.City.Grade"), TEXT("N"), Numeral(O->Grade));
				TArray<FText> Tip;
				if (const int32 Rank = XWOffices::GetPeerRank(W, G); Rank > 0)
				{
					if (const FPeerageDef* Peer = XWOffices::FindPeerage(Rank))
					{
						FString Id = Peer->Id.ToString();
						Id.RemoveFromStart(TEXT("Peer."));
						Tip.Add(XWTheme::Fmt(TEXT("UI.City.PeerLine"), TEXT("Peer"), XWText::Get(*(TEXT("UI.City.Peer.") + Id)), TEXT("Pct"), N0(Peer->SharePct)));
					}
				}
				TSharedRef<SWidget> Off = Label(FText::Format(FText::FromString(TEXT(" {0} · {1}")), FText::FromString(O->DisplayName), Grade), Sans(ESize::S), XWTheme::Text);
				Gov->AddSlot().AutoWidth().VAlign(VAlign_Center)[Tip.Num() > 0 ? WithTip(Off, TipOf(FText::FromString(O->DisplayName), Tip)) : Off];
			}
			if (!XWGovernor::IsGovernorPresent(City, W)) { Gov->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[Label(T(TEXT("UI.City.Away")), Sans(ESize::S), Dim)]; }
		}
		return Gov;
	}

	/** 页头 C4 读数：人口与住房、民心、城库，两列排 */
	static TSharedRef<SVerticalBox> ReadsGrid(const FXWWorld& W, const FCity& C, FCityHandle City, bool bInside)
	{
		const int32 Pop = C.GetPopulation();
		const FCityMorale M = XWSerenity::ComputeCityMorale(City, W);
		const FText Level = FText::FromString(GetSerenityLevelName(M.Level));
		const FHolder Purse = XWHoldings::OfCity(W, City);
		const float GoldAmt = XWHoldings::Get(W, Purse, EYieldType::Gold);
		const float Div = XWHoldings::Get(W, Purse, EYieldType::Divinity);
		auto Readout = [](const FString& Ic, const FText& Name, const FText& Value, const FLinearColor& Col, FTipFactory Tip)
		{
			TSharedRef<SWidget> R = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(10.f, 5.f))
				[
					SNew(SBox).MinDesiredWidth(176.f)   // 最小宽、读数长了就撑开（定宽时竖屏下「1 / 18」会被截成「1 / 1」）
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Icon(Ic, 24.f, Gold)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Name, Sans(ESize::S), Dim)]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Value, Sans(ESize::L), Col)]
					]
				];
			return WithTip(R, Tip);
		};
		// 读数两列排（样张 21 .reads：grid 2 x 196）
		TArray<TSharedRef<SWidget>> ReadList;
		if (bInside)
		{
			ReadList.Add(Readout(TEXT("city/i-pop"), T(TEXT("UI.City.PopHousing")), FText::Format(FText::FromString(TEXT("{0} / {1}")), I(Pop), N0(C.Housing)),
				Pop >= C.Housing ? Bad : Cream, TipOf(T(TEXT("UI.City.PopHousing")), { XWTheme::Fmt(TEXT("UI.City.HousingTip"), TEXT("Base"), N0(C.BaseHousing), TEXT("More"), N0(C.Housing - C.BaseHousing)) })));
			ReadList.Add(Readout(TEXT("city/i-mood"), T(TEXT("UI.City.Morale")), FText::Format(FText::FromString(TEXT("{0} {1}")), Level, N0(M.Value)),
				M.Level >= ESerenityLevel::Turmoil ? WarnMajor : M.Level == ESerenityLevel::Uneasy ? WarnMinor : Cream, TipOf(T(TEXT("UI.City.Morale")), { XWTheme::Fmt(TEXT("UI.City.MoraleTip"), TEXT("Stances"), Sg(M.FromStances), TEXT("Moods"), Sg(M.FromMoods)) })));
			ReadList.Add(Readout(TEXT("city/y-gold"), T(C.bIsCapital ? TEXT("UI.City.Treasury") : TEXT("UI.City.Purse")), N0(GoldAmt), Cream,
				TipOf(T(C.bIsCapital ? TEXT("UI.City.Treasury") : TEXT("UI.City.Purse")), { XWTheme::Fmt(TEXT("UI.City.PurseGold"), TEXT("N"), N0(GoldAmt)), XWTheme::Fmt(TEXT("UI.City.PurseDivinity"), TEXT("N"), N0(Div)) })));
		}
		else
		{
			ReadList.Add(Readout(TEXT("city/i-pop"), T(TEXT("UI.City.Pop")), I(Pop), Cream, TipOf(T(TEXT("UI.City.Pop")), { T(TEXT("UI.City.UnknownTip")) })));
		}
		TSharedRef<SVerticalBox> Reads = SNew(SVerticalBox);
		for (int32 R0 = 0; R0 < ReadList.Num(); R0 += 2)
		{
			TSharedRef<SHorizontalBox> RRow = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ReadList[R0]];
			if (ReadList.IsValidIndex(R0 + 1)) { RRow->AddSlot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)[ReadList[R0 + 1]]; }
			Reads->AddSlot().AutoHeight().Padding(0.f, R0 > 0 ? 6.f : 0.f, 0.f, 0.f)[RRow];
		}
		return Reads;
	}

	// --- 页头 C1 ~ C4 -----------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Header(const FXWWorld& W, const FCity& C)
	{
		const FCivilizationHandle Yog = XWC3Court::YogCiv();
		const bool bOurs = C.Civilization == Yog;
		// C2 归属一行
		TSharedRef<SHorizontalBox> Own = OwnerRow(W, C, City, Yog, bOurs);

		// C3 城主一行：不在城 Dim，空缺 Bad
		FPersonHandle G;
		TSharedRef<SHorizontalBox> Gov = GovernorRow(W, City, G);

		// C4 三个读数
		TSharedRef<SVerticalBox> Reads = ReadsGrid(W, C, City, bInside);

		// 页头照样张 21 .hd：金圈圆徽、红色名牌、城主头像卡、两列读数；关闭钮收进这一行右端
		const FSlateBrush* WhiteB = FCoreStyle::Get().GetBrush("WhiteBrush");
		FSlateFontInfo NameFont = Kai(ESize::Heading2, true);
		NameFont.LetterSpacing = 150;
		TSharedRef<SWidget> Plate = SNew(SBox).HeightOverride(50.f).MinDesiredWidth(160.f)
			[
				SNew(SBorder).BorderImage(Ribbon(TEXT("ribbon/title_red"))).Padding(FMargin(26.f, 0.f, 46.f, 0.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)
				[Label(FText::FromString(C.Name), NameFont, Cream)]
			];
		if (C.Civilization == XWC3Court::YogCiv())   // 本国的城：左键城名改名（照文明 6），右键出城的菜单（含「改名」）
		{
			const FCityHandle Here = City;
			Plate = WithTip(Clickable(Plate, FSimpleDelegate::CreateLambda([Here]() { OpenRename(Here); }), [Here]() { return CityMenu(Here); }),
				[](int32) { FTipContent Tp; Tp.Title = T(TEXT("UI.City.Rename.Tip")); return Tp; });
		}
		TSharedRef<SWidget> LordCard = SNew(SBorder).BorderImage(WhiteB).BorderBackgroundColor(FSlateColor(Line2)).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(WhiteB).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(8.f, 6.f, 18.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
					[
						G.IsSet() ? Clickable(XWC3Portrait::Make(G, TEXT("pframe"), Dim, 52.f), FSimpleDelegate::CreateLambda([G]() { SelectPerson(G); }), [G]() { return PersonMenu(G); })
						: Portrait(TEXT("pframedim"), Line3, 52.f)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(T(TEXT("UI.City.Governor")), Sans(ESize::ExtraSmall), Dim)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Gov]
					]
				]
			];
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[IconDisc(TEXT("city/crest"), 84.f, FLinearColor::White)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Clickable(Plate, FSimpleDelegate::CreateLambda([H = City]() { FocusCity(H); }), [H = City]() { return CityMenu(H); })]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Own]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)[LordCard]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(12.f, 0.f, 14.f, 0.f)[Reads]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[CloseButton(FSimpleDelegate::CreateStatic(&SCityPage::Close))];
	}

	TSharedRef<SWidget> SCityPage::Tabs(const bool bDots[PageCount])
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 P = 0; P < PageCount; ++P)
		{
			TWeakPtr<SCityPage> Self = StaticCastSharedRef<SCityPage>(AsShared());
			Row->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, P + 1 < PageCount ? 6.f : 0.f, 0.f)
			[
				SNew(STab).Text(T(PageKeys[P])).bOn(P == Page).bDot(bDots[P]).Icon(PageIcons[P])
				.OnClicked(FSimpleDelegate::CreateLambda([Self, P]() { if (TSharedPtr<SCityPage> S = Self.Pin()) { S->SetPage(P); } }))
			];
		}
		return Row;
	}

	// --- A1 产出条 ------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::YieldStrip(const FXWWorld& W, const TArray<FCityYieldSource>& Src)
	{
		const FYields Total = XWCityYields::ComputeCityYields(W, City);
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
		{
			const EYieldType Yt = static_cast<EYieldType>(Y);
			// 样张 21 .yd：「图标 · 数 · 名」一行居中；神性用紫托、紫字
			const bool bDiv = Yt == EYieldType::Divinity;
			TSharedRef<SWidget> Cell = SNew(SYieldCell)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[IconDisc(YieldIcons[Y], 38.f, bDiv ? GodLight : Gold, bDiv ? TEXT("seal/medgod") : TEXT("city/medring"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(bInside ? N0(Total.Get(Yt)) : T(TEXT("UI.City.UnknownShort")), Sans(ESize::ExtraLarge, true), bDiv ? GodLight : Cream)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FText::FromString(GetYieldName(Yt)), Sans(ESize::S), Dim)]
					+ SHorizontalBox::Slot().FillWidth(1.f)
				];
			Row->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, Y + 1 < static_cast<int32>(EYieldType::Num) ? 6.f : 0.f, 0.f)[bInside ? WithTip(Cell, YieldTip(Src, Yt, Total.Get(Yt))) : Cell];
		}
		return Row;
	}

	// --- A2 来源 ---------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Sources(const FXWWorld& W, const FCity& C, const TArray<FCityYieldSource>& Src, bool& bAlarm)
	{
		bAlarm = false;
		int32 Buildings = 0;
		for (const FCityYieldSource& S : Src) { if (S.Kind == FName(TEXT("Building"))) { ++Buildings; } }
		int32 RoutesOut = 0, RoutesIn = 0;
		for (const FTradeRoute& R : W.TradeRoutes) { if (R.HomeCity == City) { ++RoutesOut; } else if (R.TargetCity == City) { ++RoutesIn; } }
		const FSerenityEffect Fx = GetSerenityEffect(XWSerenity::ComputeCityMorale(City, W).Level);
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (Fx.NonFoodMultiplier < 0.999f)
		{
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[Label(XWTheme::Fmt(TEXT("UI.City.SrcMoralePenalty"), TEXT("Level"), FText::FromString(GetSerenityLevelName(XWSerenity::ComputeCityMorale(City, W).Level)), TEXT("Pct"), N0((1.f - Fx.NonFoodMultiplier) * 100.f)), Sans(ESize::M), Bad)];
		}
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.SrcSummary"), TEXT("Tiles"), I(C.WorkAssignments.Num()), TEXT("Buildings"), I(Buildings), TEXT("Routes"), I(RoutesOut + RoutesIn)), Sans(ESize::M), Dim)];

		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		if (!bInside) { List->AddSlot().AutoHeight()[Unknown()]; }
		else
		{
			// 表头：来源 · 六种产出
			// 样张 21 .row：一行前面来源小图标，各数前面产出小图标；列宽固定，各行对齐
			auto RowOf = [](const TSharedRef<SWidget>& Name, const TArray<FText>& Vals, bool bHead, const FString& RowIcon) -> TSharedRef<SWidget>
			{
				TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox);
				if (!RowIcon.IsEmpty()) { R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Icon(RowIcon, 18.f, Dim)]; }
				R->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
				for (int32 Vi = 0; Vi < Vals.Num(); ++Vi)
				{
					const bool bNone = !bHead && Vals[Vi].ToString() == TEXT("\u2014");
					R->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(92.f).HAlign(HAlign_Right)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
							[bNone ? SNullWidget::NullWidget : Icon(YieldIcons[FMath::Clamp(Vi, 0, 5)], bHead ? 16.f : 14.f, bHead ? Gold : Dim)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Vals[Vi], Sans(bHead ? ESize::S : ESize::M), bHead ? Dim : XWTheme::Text)]
						]
					];
				}
				return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 3.f))[R] + SVerticalBox::Slot().AutoHeight()[HLine()];
			};
			TArray<FText> Head;
			for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { Head.Add(FText::FromString(GetYieldName(static_cast<EYieldType>(Y)))); }
			List->AddSlot().AutoHeight()[RowOf(Label(T(TEXT("UI.City.SrcHead")), Sans(ESize::S), Dim), Head, true, FString())];
			for (const FCityYieldSource& S : Src)
			{
				if (S.Values.IsZero()) { continue; }
				TArray<FText> Vals;
				for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { const float V = S.Values.Values[Y]; Vals.Add(FMath::Abs(V) < 0.05f ? FText::FromString(TEXT("—")) : XWText::Signed(V, FMath::Abs(V) < 1.f ? 1 : 0)); }
				FText Name = SourceName(S);
				if (S.Kind == FName(TEXT("Building")) && S.Count > 0) { Name = XWTheme::Fmt(TEXT("UI.City.SrcBuildingWorkers"), TEXT("Name"), Name, TEXT("N"), I(S.Count)); }
				List->AddSlot().AutoHeight()[RowOf(Label(Name, Sans(ESize::M), XWTheme::Text), Vals, false, SourceIcon(S))];
			}
			// 商路（金币进城库那一笔，不在城产出里，单列）
			for (const FTradeRoute& R : W.TradeRoutes)
			{
				if (R.HomeCity != City && R.TargetCity != City) { continue; }
				const bool bOut = R.HomeCity == City;
				const FCityHandle Other = bOut ? R.TargetCity : R.HomeCity;
				List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(bOut ? TEXT("UI.City.RouteOut") : TEXT("UI.City.RouteIn")), Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[CityLink(W, Other)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.RouteGold"), TEXT("N"), N0(XWTrade::GetRouteGold(W, R.HomeCity, R.TargetCity))), Sans(ESize::M), Dim)]
				];
			}
			// 文化扩边
			const float Need = FMath::Max(0.f, XWBorders::GetCultureCost(W, City) - C.CultureStockpile);
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f))[Para(XWTheme::Fmt(TEXT("UI.City.CultureNext"), TEXT("N"), N0(Need)))];
		}
		return SNew(SBlock).Id(TEXT("Sources")).Title(T(TEXT("UI.City.BlockSources"))).bDot(false).Summary(Sum).Jump(GoJump(T(TEXT("UI.City.JumpMarket")), FSimpleDelegate::CreateLambda([]() { XWC3Market::Open(); })))[List];
	}

	/** 年账表下面有才出的几行：欠俸、这座城的祈愿、减免与大赦、封地抽成、城里存的东西 */
	static void AddLedgerExtras(const TSharedRef<SVerticalBox>& List, const FXWWorld& W, FCityHandle City, const FCityRevenue& Rv,
		const TArray<TPair<FPersonHandle, int32>>& Arrears, const TArray<const FDocCase*>& Cases, int32 Now)
	{
		for (const TPair<FPersonHandle, int32>& A : Arrears)
		{
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.City.Arrears")), Sans(ESize::M), Bad)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[PersonLink(W, A.Key)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.ArrearsYears"), TEXT("N"), I(A.Value)), Sans(ESize::M), XWTheme::Text)]
			];
		}
		for (const FDocCase* Cs : Cases)
		{
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))[Para(XWTheme::Fmt(TEXT("UI.City.CaseLine"), TEXT("Name"), XWC3Court::ShortName(*Cs)), Bad)];
		}
		if (Rv.ReliefUntil > Now) { List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))[Para(XWTheme::Fmt(TEXT("UI.City.ReliefUntil"), TEXT("N"), I(YearOf(W, Rv.ReliefUntil))))]; }
		if (Rv.AmnestyUntil > Now) { List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))[Para(XWTheme::Fmt(TEXT("UI.City.AmnestyUntil"), TEXT("N"), I(YearOf(W, Rv.AmnestyUntil))))]; }
		if (Rv.FiefSkim > 0.f)
		{
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.City.FiefSkim")), Sans(ESize::M), XWTheme::Text)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[PersonLink(W, Rv.FiefSkimmer)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(N0(Rv.FiefSkim), Sans(ESize::M), XWTheme::Text)]
			];
		}
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(W, City, Stored);
		if (Stored.Num() > 0)
		{
			TArray<FString> Names;
			for (int32 K = 0; K < FMath::Min(3, Stored.Num()); ++K) { Names.Add(XWItems::Describe(W, Stored[K])); }
			FText More = Stored.Num() > 3 ? XWTheme::Fmt(TEXT("UI.City.AndMore"), TEXT("N"), I(Stored.Num() - 3)) : FText::GetEmpty();
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Para(XWTheme::Fmt(TEXT("UI.City.Stored"), TEXT("N"), I(Stored.Num()), TEXT("List"), FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")))), TEXT("More"), More))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[GoJump(T(TEXT("UI.City.JumpMarket")), FSimpleDelegate::CreateLambda([]() { XWC3Market::Open(); }))]
			];
		}
	}

	// --- A3 城库与年账 -------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Ledger(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		const FCityRevenue* R = XWRevenue::Find(W, City);
		const int32 Now = W.GetCurrentTurn();
		const int32 Year = YearOf(W, Now);
		// 欠俸的人：城主与本城的人
		TArray<TPair<FPersonHandle, int32>> Arrears;
		{
			TArray<FPersonHandle> People = C.Citizens;
			const FPersonHandle G = XWGovernor::GetGovernor(W, City);
			if (G.IsSet()) { People.AddUnique(G); }
			for (FPersonHandle P : People) { if (const int32 N = XWRevenue::GetArrears(W, P, City); N > 0) { Arrears.Emplace(P, N); } }
		}
		// 这座城的祈愿（请拨等：主题是这座城、开着的）
		TArray<const FDocCase*> Cases;
		{
			TArray<const FDocCase*> Open;
			XWCases::GetOpen(W, XWC3Court::YogCiv(), Open);
			for (const FDocCase* Cs : Open) { if (Cs && Cs->Subject == FNetNode::Of(City)) { Cases.Add(Cs); } }
		}
		bAlarm = bInside && (Arrears.Num() > 0 || Cases.Num() > 0);
		const FHolder Purse = XWHoldings::OfCity(W, City);
		const float Withheld = R ? R->Withheld.Get(EYieldType::Gold) : 0.f;

		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (bInside)
		{
			if (Arrears.Num() > 0) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.ArrearsCount"), TEXT("N"), I(Arrears.Num())), Sans(ESize::M), Bad)]; }
			if (Cases.Num() > 0) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.CasesOpen"), TEXT("N"), I(Cases.Num())), Sans(ESize::M), Bad)]; }
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.LedgerSummary"), TEXT("Gold"), N0(XWHoldings::Get(W, Purse, EYieldType::Gold)), TEXT("Div"), N0(XWHoldings::Get(W, Purse, EYieldType::Divinity)), TEXT("Withheld"), N0(Withheld)), Sans(ESize::M), Dim)];
		}
		const FCityHandle Cap = W.GetCities().GetCapitalOf(XWC3Court::YogCiv());
		const float Treasury = XWHoldings::Get(W, XWHoldings::OfCity(W, Cap), EYieldType::Gold);
		TSharedRef<SWidget> Jump = GoJump(XWTheme::Fmt(TEXT("UI.City.JumpChurch"), TEXT("N"), N0(Treasury)), FSimpleDelegate::CreateLambda([]() { XWC3Regime::Open(); }));

		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		if (!bInside) { List->AddSlot().AutoHeight()[Unknown()]; }
		else
		{
			const TArray<float> Wd = { 220.f, 130.f, 130.f, 130.f, 0.f };
			auto Row = [&Wd](const TArray<TSharedRef<SWidget>>& Cells, bool bHead) -> TSharedRef<SWidget>
			{
				TSharedRef<SHorizontalBox> Hb = SNew(SHorizontalBox);
				for (int32 K = 0; K < Cells.Num(); ++K)
				{
					if (Wd[K] > 0.f) { Hb->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Wd[K])[Cells[K]]]; }
					else { Hb->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Cells[K]]; }
				}
				return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, bHead ? 2.f : 4.f))[Hb] + SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[Fill(Line3)]];
			};
			auto H = [](const TCHAR* K) -> TSharedRef<SWidget> { return Label(XWText::Get(K), Sans(ESize::S), Dim); };
			auto V = [](float X) -> TSharedRef<SWidget> { return Label(XWText::Num(X), Sans(ESize::M), XWTheme::Text); };
			List->AddSlot().AutoHeight()[Row({ H(TEXT("UI.City.LedgerYear")), H(TEXT("UI.City.LedgerDue")), H(TEXT("UI.City.LedgerPaid")), H(TEXT("UI.City.LedgerWithheld")), H(TEXT("UI.City.LedgerGraft")) }, true)];
			auto GraftCell = [&W](float Gr, FPersonHandle Who) -> TSharedRef<SWidget>
			{
				if (Gr <= 0.f) { return Label(XWText::Num(0.f), Sans(ESize::M), XWTheme::Text); }
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Num(Gr), Sans(ESize::M), Bad)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[PersonLink(W, Who)];
			};
			const FYields Zero;
			const FCityRevenue Empty;
			const FCityRevenue& Rv = R ? *R : Empty;
			TArray<FText> TipLines;
			TipLines.Add(XWTheme::Fmt(TEXT("UI.City.TaxRate"), TEXT("Pct"), N0(XWRevenue::GetTaxRate(W, City) * 100.f)));
			if (XWRevenue::IsCutOff(W, City)) { TipLines.Add(T(TEXT("UI.City.CutOff"))); }
			if (const FPersonHandle G = XWGovernor::GetGovernor(W, City); G.IsSet())
			{
				TipLines.Add(XWTheme::Fmt(TEXT("UI.City.GovRates"), TEXT("Withhold"), N0(XWRevenue::GetWithholdRate(W, G) * 100.f), TEXT("Graft"), N0(XWRevenue::GetGraftRate(W, G) * 100.f)));
			}
			TipLines.Add(XWTheme::Fmt(TEXT("UI.City.Upkeep"), TEXT("N"), N0(W.GetDistricts().GetCityGoldMaintenance(City))));   // 维护费进年账悬停
			List->AddSlot().AutoHeight()[WithTip(Row({ Label(XWTheme::Fmt(TEXT("UI.City.LedgerThisYear"), TEXT("N"), I(Year)), Sans(ESize::M), Cream), V(Rv.Due.Get(EYieldType::Gold)), V(Rv.Paid.Get(EYieldType::Gold)), V(Rv.Withheld.Get(EYieldType::Gold)), GraftCell(Rv.Graft.Get(EYieldType::Gold), Rv.Grafter) }, false),
				TipOf(T(TEXT("UI.City.BlockLedger")), TipLines))];
			List->AddSlot().AutoHeight()[Row({ Label(XWTheme::Fmt(TEXT("UI.City.LedgerLastYear"), TEXT("N"), I(FMath::Max(1, Year - 1))), Sans(ESize::M), XWTheme::Text), V(Rv.LastDue.Get(EYieldType::Gold)), V(Rv.LastPaid.Get(EYieldType::Gold)), V(Rv.LastWithheld.Get(EYieldType::Gold)), GraftCell(Rv.LastGraft.Get(EYieldType::Gold), Rv.LastGrafter) }, false)];
			// 下面几行（有才出）
			AddLedgerExtras(List, W, City, Rv, Arrears, Cases, Now);
		}
		return SNew(SBlock).Id(TEXT("Ledger")).Title(T(TEXT("UI.City.BlockLedger"))).bDot(bAlarm).Summary(Sum).Jump(Jump)[List];
	}

	// --- A4 改良 ---------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Improvements(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		TMap<FImprovementId, int32> Count;
		TArray<FImprovementId> Order;
		TArray<int32> Ruined;
		for (int32 Tile : C.OwnedTiles)
		{
			if (!W.GetGrid().IsValidIndex(Tile)) { continue; }
			const FTile& Tl = W.GetMap().GetTile(Tile);
			if (!Tl.Improvement.IsValid()) { continue; }
			if (!Count.Contains(Tl.Improvement)) { Order.Add(Tl.Improvement); }
			++Count.FindOrAdd(Tl.Improvement);
			if (Tl.bImprovementPillaged) { Ruined.Add(Tile); }
		}
		int32 Fixing = 0;
		for (int32 Tile : Ruined) { if (XWImprove::IsTileBeingWorked(W, Tile)) { ++Fixing; } }
		bAlarm = Ruined.Num() > 0;
		TArray<FString> Parts;
		for (FImprovementId Id : Order) { const FImprovementDef* D = XWImprovements::Find(Id); Parts.Add(FString::Printf(TEXT("%s %d"), D ? *D->DisplayName : TEXT("?"), Count[Id])); }
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (Ruined.Num() > 0) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.Ruined"), TEXT("N"), I(Ruined.Num()), TEXT("Fixing"), I(Fixing)), Sans(ESize::M), Bad)]; }
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Parts.Num() > 0 ? FText::FromString(FString::Join(Parts, TEXT(" · "))) : T(TEXT("UI.City.None")), Sans(ESize::M), Dim)];
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (FImprovementId Id : Order)
		{
			const FImprovementDef* D = XWImprovements::Find(Id);
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(160.f)[Label(FText::Format(FText::FromString(TEXT("{0} {1}")), FText::FromString(D ? D->DisplayName : FString()), I(Count[Id])), Sans(ESize::M), XWTheme::Text)]];
			for (int32 Tile : Ruined)
			{
				if (W.GetMap().GetTile(Tile).Improvement != Id) { continue; }
				const bool bFix = XWImprove::IsTileBeingWorked(W, Tile);
				const FText Nm = XWTheme::Fmt(TEXT("UI.City.TileNo"), TEXT("N"), I(Tile));
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[TileLink(Tile, Nm, FText::FromString(D ? D->DisplayName : FString()))];
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[Label(T(bFix ? TEXT("UI.City.Fixing") : TEXT("UI.City.RuinedOne")), Sans(ESize::S), bFix ? Dim : Bad)];
			}
			List->AddSlot().AutoHeight().Padding(FMargin(4.f, 3.f))[R];
		}
		if (Order.Num() == 0) { List->AddSlot().AutoHeight()[Para(T(TEXT("UI.City.None")), Dim)]; }
		return SNew(SBlock).Id(TEXT("Improvements")).Title(T(TEXT("UI.City.BlockImprovements"))).bDot(bAlarm).Summary(Sum)[List];
	}

	/** 楼卡里下一级要的星点：名字链到星图，点亮打勾、没亮打叉 */
	static TSharedRef<SWidget> BuildingStar(const FProgressTreeSet& Trees, const FCivilization* Civ, FName Id)
	{
		const FName Node = Trees.FindUnlockingNode(EUnlockType::Building, Id);
		const FProgressNode* N = Node.IsNone() ? nullptr : Trees.FindNode(Node);
		if (!N) { return SNullWidget::NullWidget; }
		const bool bLit = Civ && Civ->Progress.HasResearched(Node);
		const FBuildingDef* B = XWBuilding::Find(Id);
		TSharedRef<SWidget> L = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SLink).Text(FText::FromString(N->DisplayName)).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[Label(FText::FromString(bLit ? TEXT("✓") : TEXT("✗")), Sans(ESize::S, true), bLit ? Good : Bad)];
		return WithTip(L, TipOf(FText::FromString(N->DisplayName), { T(bLit ? TEXT("UI.City.StarLit") : TEXT("UI.City.StarDark")), XWTheme::Fmt(TEXT("UI.City.StarUnlocks"), TEXT("Name"), FText::FromString(B ? B->DisplayName : Id.ToString())), T(TEXT("UI.City.StarClick")) }));
	}

	/** 楼格下面：在打造的装备各一行、城市规划的下一项一行 */
	static void AddCraftAndPlanRows(const TSharedRef<SVerticalBox>& Below, const FXWWorld& W, const FCity& C, FCityHandle City, int32& Crafts, FText& PlanName)
	{
		for (const FActiveProject& A : C.Projects)
		{
			const FProjectDef* Def = XWProject::Find(A.ProjectId);
			if (!Def || A.Target.IsNone()) { continue; }
			++Crafts;
			const FEquipmentDef* Eq = XWEquipment::Find(A.Target);
			const FDistrict* Where = W.GetDistricts().Find(A.District);
			const FBuildingDef* WhereDef = Where ? XWBuilding::Find(Where->Building) : nullptr;
			const int32 Left = FMath::Max(0, XWProject::GetTurns(W, City, *Def) - A.TurnsDone);
			Below->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.Craft"), TEXT("Item"), FText::FromString(Eq ? Eq->Name : A.Target.ToString()), TEXT("Where"), FText::FromString(WhereDef ? WhereDef->DisplayName : FString())), Sans(ESize::M), XWTheme::Text)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 4.f, 0.f)[Label(T(TEXT("UI.City.Patron")), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[PersonLink(W, A.Patron)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.AboutYears"), TEXT("N"), I(FMath::Max(1, FMath::CeilToInt(static_cast<float>(Left) / TurnsPerYear())))), Sans(ESize::M), Dim)]
			];
		}
		if (const FCityPlan* Plan = XWCityPlans::Find(W, City))
		{
			for (const FCityPlanItem& It : Plan->Items) { if (!XWCityPlans::IsDone(W, City, It)) { PlanName = FText::FromString(XWCityPlans::Describe(It)); break; } }
		}
		if (!PlanName.IsEmpty())
		{
			const FPersonHandle G = XWGovernor::GetGovernor(W, City);
			const bool bProposed = XWCityPlans::FindProposed(W, City) != nullptr;
			Below->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.PlanNext"), TEXT("Name"), PlanName), Sans(ESize::M), XWTheme::Text)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 4.f, 0.f)[bProposed && G.IsSet() ? Label(T(TEXT("UI.City.PlanBy")), Sans(ESize::M), Dim) : SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[bProposed && G.IsSet() ? PersonLink(W, G) : SNullWidget::NullWidget]
			];
		}
	}

	/** 楼格下面的「未建」一行：这座城还没有的线的第一级，按星点亮没亮分 */
	static void AddUnbuiltRow(const TSharedRef<SVerticalBox>& Below, const FXWWorld& W, const FCity& C, FCityHandle City, const FCivilization* Civ,
		const FProgressTreeSet& Trees, const TSet<FName>& Lines, TArray<FText>& CanNames, TArray<FText>& LockNames)
	{
		for (const FBuildingDef& B : XWBuilding::GetAll())
		{
			if (B.Level != 1 || Lines.Contains(B.Line)) { continue; }
			if (B.Only == FName(TEXT("Capital")) && !C.bIsCapital) { continue; }
			if (B.Only == FName(TEXT("FiefSeat")) && !XWOffices::IsFiefSeat(W, City)) { continue; }
			if (B.Line == FName(TEXT("Throne"))) { continue; }
			const bool bOk = Civ && XWProgress::IsUnlocked(EUnlockType::Building, B.Id, Civ->Progress, Trees);
			(bOk ? CanNames : LockNames).Add(FText::FromString(B.DisplayName));
		}
		TArray<FText> UnbuiltTip;
		if (CanNames.Num() > 0) { UnbuiltTip.Add(FText::Join(XWText::Get(TEXT("Common.ListSep")), CanNames)); }
		if (LockNames.Num() > 0) { UnbuiltTip.Add(XWTheme::Fmt(TEXT("UI.City.LockedList"), TEXT("List"), FText::Join(XWText::Get(TEXT("Common.ListSep")), LockNames))); }
		UnbuiltTip.Add(XWTheme::Fmt(TEXT("UI.City.Upkeep"), TEXT("N"), N0(W.GetDistricts().GetCityGoldMaintenance(City))));
		Below->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f, 4.f, 0.f))
			[WithTip(Para(XWTheme::Fmt(TEXT("UI.City.Unbuilt"), TEXT("Can"), I(CanNames.Num()), TEXT("Locked"), I(LockNames.Num())), Dim), TipOf(T(TEXT("UI.City.UnbuiltTitle")), UnbuiltTip))];
	}

	// --- A5 楼 ---------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Buildings(const FXWWorld& W, const FCity& C)
	{
		const FCivilization* Civ = W.GetEntities().FindCivilization(C.Civilization);
		const FProgressTreeSet& Trees = W.GetTrees();
		const int32 Pop = C.GetPopulation();
		TArray<FDistrictHandle> Ds;
		W.GetDistricts().GetDistrictsOf(City, Ds);
		const FProductionItem* Building = C.ProductionQueue.Num() > 0 ? &C.ProductionQueue[0] : nullptr;
		int32 CanUp = 0, InBuild = 0;
		TSet<FName> Lines;
		TSharedRef<SWrapBox> Grid = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
		for (FDistrictHandle DH : Ds)
		{
			const FDistrict* D = W.GetDistricts().Find(DH);
			const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
			if (!Def) { continue; }
			Lines.Add(Def->Line);
			const FBuildingDef* First = XWBuilding::FindLevel(Def->Line, 1);
			const FBuildingDef* Next = XWBuilding::FindNext(Def->Id);
			const bool bNextOk = Next && Pop >= Next->MinPop && Civ && XWProgress::IsUnlocked(EUnlockType::Building, Next->Id, Civ->Progress, Trees);
			if (bNextOk) { ++CanUp; }
			const bool bHere = Building && Building->Type == EProductionItemType::Building && Building->TargetTile == D->TileIndex;
			if (bHere) { ++InBuild; }
			FString Fx = XWModifiers::DescribeEntries(XWBuildingModifiers::GetEntries(Def->Id), TEXT(" · "));
			if (!Def->WorkerYields.IsZero())
			{
				TArray<FString> Wy;
				for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { if (Def->WorkerYields.Values[Y] != 0.f) { Wy.Add(FString::Printf(TEXT("%s %+g"), GetYieldName(static_cast<EYieldType>(Y)), Def->WorkerYields.Values[Y])); } }
				Fx += (Fx.IsEmpty() ? FString() : FString(TEXT("\n"))) + XWText::Fmt(TEXT("UI.City.PerWorker"), TEXT("List"), FText::FromString(FString::Join(Wy, TEXT(" · "))));
			}
			const int32 Slots = W.GetDistricts().GetSpecialistSlots(DH);
			TSharedRef<SVerticalBox> Cell = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Icon(TEXT("city/line-") + Def->Line.ToString(), 28.f, Gold)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(First ? First->DisplayName : Def->Line.ToString()), Sans(ESize::ExtraSmall), Dim)]
						+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(Def->DisplayName), Kai(ESize::B, true), Cream)]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[Slots > 0 ? Label(FText::Format(FText::FromString(TEXT("{0}/{1}")), I(D->Workers.Num()), I(Slots)), Sans(ESize::S), Dim) : SNullWidget::NullWidget]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(FText::FromString(Fx), Sans(ESize::ExtraSmall), XWTheme::Text, true, 180.f)];
			if (bHere)
			{
				Cell->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.Building"), TEXT("Done"), N0(Building->AccumulatedProduction), TEXT("Cost"), N0(Building->ProductionCost)), Sans(ESize::S, true), RedLight)];
			}
			if (Next)
			{
				const bool bPopOk = Pop >= Next->MinPop;
				Cell->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Label(XWTheme::Fmt(TEXT("UI.City.NextLevel"), TEXT("Name"), FText::FromString(Next->DisplayName), TEXT("N"), I(Next->MinPop)), Sans(ESize::S), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[Label(FText::FromString(bPopOk ? TEXT("✓") : TEXT("✗")), Sans(ESize::S, true), bPopOk ? Good : Bad)]
				];
				Cell->AddSlot().AutoHeight()[BuildingStar(Trees, Civ, Next->Id)];
			}
			Grid->AddSlot()
			[
				SNew(SBox).WidthOverride(196.f).MinDesiredHeight(150.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bHere ? RedTab : Ink2)).Padding(FMargin(8.f, 8.f))[Cell]
				]
			];
		}
		// 格下几行：打造、规划、未建
		TSharedRef<SVerticalBox> Below = SNew(SVerticalBox);
		int32 Crafts = 0;
		FText PlanName;
		AddCraftAndPlanRows(Below, W, C, City, Crafts, PlanName);
		// 未建：这座城还没有的线的第一级（只在首都 / 封地主城的照条件），按星点没点亮分
		TArray<FText> CanNames, LockNames;
		AddUnbuiltRow(Below, W, C, City, Civ, Trees, Lines, CanNames, LockNames);

		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.BuildingsHead"), TEXT("Up"), I(CanUp), TEXT("Busy"), I(InBuild)), Sans(ESize::M), Cream)];
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.BuildingsSummary"), TEXT("Crafts"), I(Crafts), TEXT("Plan"), PlanName.IsEmpty() ? T(TEXT("UI.City.None")) : PlanName, TEXT("Unbuilt"), I(CanNames.Num() + LockNames.Num())), Sans(ESize::M), Dim)];

		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		if (!bInside) { BodyBox->AddSlot().AutoHeight()[Unknown()]; }
		else
		{
			BodyBox->AddSlot().AutoHeight()[Grid];
			BodyBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Below];
		}
		TSharedRef<SWidget> Jump = SNew(SLink).Text(T(TEXT("UI.City.JumpStars"))).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart));
		return SNew(SBlock).Id(TEXT("Buildings")).Title(T(TEXT("UI.City.BlockBuildings"))).bDot(false).Summary(Sum).Jump(Jump)[BodyBox];
	}

	/** 民心块的四格后果：非粮产出、增长、认同、倒戈线 */
	static void AddMoraleEffects(const TSharedRef<SVerticalBox>& BodyBox, const FXWWorld& W, FCityHandle City, const FCityMorale& M, const FSerenityEffect& Fx,
		const FLoyaltyParams& LP, float DefectLine)
	{
		const FCitySerenity Am = XWSerenity::ComputeCitySerenity(City, W);
		auto Effect = [](const TCHAR* NameKey, const FText& Value, bool bBad, const TArray<FText>& Tip)
		{
			TSharedRef<SWidget> Wd = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(10.f, 6.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(NameKey), Sans(ESize::S), Dim)]
					+ SVerticalBox::Slot().AutoHeight()[Label(Value, Sans(ESize::L, true), bBad ? Bad : Cream)]
				];
			return WithTip(Wd, TipOf(XWText::Get(NameKey), Tip));
		};
		const FText Back = T(TEXT("UI.City.EffectBack"));
		const FText JoyLine = XWTheme::Fmt(TEXT("UI.City.JoyLine"), TEXT("Total"), XWText::Num(Am.GetTotal(), 1), TEXT("Required"), XWText::Num(Am.Required, 1));
		auto Pct = [](float Mul) { return FMath::IsNearlyEqual(Mul, 1.f) ? FText::FromString(TEXT("—")) : XWTheme::Fmt(TEXT("UI.City.Pct"), TEXT("N"), XWText::Signed((Mul - 1.f) * 100.f)); };
		BodyBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)[Effect(TEXT("UI.City.EffNonFood"), Pct(Fx.NonFoodMultiplier * Fx.AllYieldMultiplier), Fx.NonFoodMultiplier < 1.f, { T(TEXT("UI.City.EffNonFoodTip")), Back, JoyLine })]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)[Effect(TEXT("UI.City.EffGrowth"), Pct(Fx.GrowthMultiplier), Fx.GrowthMultiplier < 1.f, { T(TEXT("UI.City.EffGrowthTip")), Back, JoyLine })]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)[Effect(TEXT("UI.City.EffIdentity"), Fx.IdentityPerYear == 0.f ? FText::FromString(TEXT("—")) : XWTheme::Fmt(TEXT("UI.City.PerYear"), TEXT("N"), XWText::Signed(Fx.IdentityPerYear, 1)), Fx.IdentityPerYear < 0.f, { T(TEXT("UI.City.EffIdentityTip")), Back })]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Effect(TEXT("UI.City.EffDefect"), XWTheme::Fmt(TEXT("UI.City.Pct"), TEXT("N"), N0(DefectLine * 100.f)), LP.DefectLineByMorale[FMath::Clamp(static_cast<int32>(M.Level), 0, 4)] < 1.f, { T(TEXT("UI.City.EffDefectTip")), Back })]
		];
	}

	// --- B1 民心 ---------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Morale(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		const FCityMorale M = XWSerenity::ComputeCityMorale(City, W);
		const FSerenityEffect Fx = GetSerenityEffect(M.Level);
		const FCityYearSnapshot* Last = W.Memorials.LastYear.Find(City);
		const FDefectionPoll Poll = XWLoyalty::Poll(City, W);
		const FLoyaltyParams& LP = W.LoyaltyParams;
		const float DefectLine = LP.DefectThreshold * LP.DefectLineByMorale[FMath::Clamp(static_cast<int32>(M.Level), 0, 4)];
		// 倒戈风险一词——没人倒向别国「无」；票占比过了倒戈线「高」；不到「低」
		const TCHAR* RiskKey = !Poll.LeaningTo.IsSet() ? TEXT("UI.City.RiskNone") : Poll.Share > DefectLine ? TEXT("UI.City.RiskHigh") : TEXT("UI.City.RiskLow");
		bAlarm = bInside && (M.Level >= ESerenityLevel::Turmoil || (Poll.LeaningTo.IsSet() && Poll.Share > DefectLine));

		// 民心较去年：年终快照只存了民心档（0 ~ 4，越大越乱），所以按档比，写好转 / 恶化几档，不写数值差
		auto Change = [](int32 Now, int32 Then) { const int32 D = Now - Then; return D < 0 ? XWTheme::Fmt(TEXT("UI.City.MoraleBetter"), TEXT("N"), XWText::Int(-D)) : D > 0 ? XWTheme::Fmt(TEXT("UI.City.MoraleWorse"), TEXT("N"), XWText::Int(D)) : XWText::Get(TEXT("UI.City.MoraleSame")); };
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		{
			const FText Arrow = FText::GetEmpty();   // 升降写在括号里（按档），不另画箭头
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[Label(Last ? XWTheme::Fmt(TEXT("UI.City.MoraleHead"), TEXT("Level"), FText::FromString(GetSerenityLevelName(M.Level)), TEXT("N"), N0(M.Value), TEXT("Arrow"), Arrow, TEXT("Last"), I(Last->Morale), TEXT("Delta"), Change(static_cast<int32>(M.Level), Last->Morale))
					: FText::Format(FText::FromString(TEXT("{0} {1}")), FText::FromString(GetSerenityLevelName(M.Level)), N0(M.Value)), Sans(ESize::M), M.Level >= ESerenityLevel::Turmoil ? WarnMajor : M.Level == ESerenityLevel::Uneasy ? WarnMinor : Cream)];
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[Label(XWTheme::Fmt(TEXT("UI.City.MoraleSummary"), TEXT("Civ"), Poll.LeaningTo.IsSet() ? CivName(W, Poll.LeaningTo) : T(TEXT("UI.City.None")), TEXT("Risk"), T(RiskKey), TEXT("Cult"), I(Last ? Last->CultPct : 0)), Sans(ESize::M), Dim)];
		}
		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		if (!bInside) { BodyBox->AddSlot().AutoHeight()[Unknown()]; return SNew(SBlock).Id(TEXT("Morale")).Title(T(TEXT("UI.City.BlockMorale"))).Summary(Sum)[BodyBox]; }

		// 五档小刻度（太平在右）
		TSharedRef<SHorizontalBox> Scale = SNew(SHorizontalBox);
		for (int32 K = static_cast<int32>(ESerenityLevel::Frenzy); K >= 0; --K)
		{
			const bool bOn = K == static_cast<int32>(M.Level);
			Scale->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bOn ? RedTab : Ink2)).Padding(FMargin(0.f, 5.f)).HAlign(HAlign_Center)
				[Label(FText::FromString(GetSerenityLevelName(static_cast<ESerenityLevel>(K))), Sans(ESize::M, bOn), bOn ? Cream : Dim)]
			];
		}
		BodyBox->AddSlot().AutoHeight()[SNew(SBox).WidthOverride(560.f)[Scale]];
		// 四格后果
		AddMoraleEffects(BodyBox, W, City, M, Fx, LP, DefectLine);
		// 倒戈一行（P10 对比条：票占比 对 倒戈线）
		{
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.City.Defect")), Sans(ESize::M), Dim)];
			if (Poll.LeaningTo.IsSet())
			{
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 4.f, 0.f)[Label(T(TEXT("UI.City.Leaning")), Sans(ESize::M), Dim)];
				R->AddSlot().AutoWidth().VAlign(VAlign_Center)[CivLink(W, Poll.LeaningTo)];
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f)
					[CompareBar(T(TEXT("UI.City.Votes")), T(TEXT("UI.City.DefectLine")), FMath::Clamp(DefectLine > 0.f ? Poll.Share / DefectLine * 0.5f : 0.f, 0.f, 1.f), T(RiskKey),
						XWTheme::Fmt(TEXT("UI.City.VotesApprox"), TEXT("Share"), N0(Poll.Share * 100.f), TEXT("Line"), N0(DefectLine * 100.f)), 220.f)];
				if (Poll.Cities > 1) { R->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.PollTerritory"), TEXT("N"), I(Poll.Cities)), Sans(ESize::S), Dim)]; }
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[GoJump(XWTheme::Fmt(TEXT("UI.City.JumpDiplo"), TEXT("Civ"), CivName(W, Poll.LeaningTo)), FSimpleDelegate::CreateLambda([Civ = Poll.LeaningTo]() { XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Nations, Civ); }))];
			}
			else { R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(T(TEXT("UI.City.RiskNone")), Sans(ESize::M), XWTheme::Text)]; }
			BodyBox->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[R];
		}
		// 信奉其他神的人（去年）
		BodyBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.CultLine"), TEXT("N"), I(Last ? Last->CultPct : 0)), Sans(ESize::M), XWTheme::Text)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[GoJump(T(TEXT("UI.City.JumpFaith")), FSimpleDelegate::CreateLambda([C = City]() { XWC3Chronicle::FFocus F; F.City = C; XWC3Chronicle::Open(XWC3Chronicle::EFilter::All, F); }))]   // 做好后开编年史、带筛选「神」
		];
		// 心气最低三人
		{
			TArray<TPair<float, FPersonHandle>> Low;
			for (FPersonHandle H : C.Citizens)
			{
				const FPerson* P = W.GetEntities().FindPerson(H);
				if (P && !P->IsMonster()) { Low.Emplace(XWSerenity::GetPersonMorale(W, H), H); }
			}
			Low.StableSort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key < B.Key; });
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(T(TEXT("UI.City.LowestMorale")), Sans(ESize::M), Dim)];
			for (int32 K = 0; K < FMath::Min(3, Low.Num()); ++K)
			{
				R->AddSlot().AutoWidth().VAlign(VAlign_Center)[PersonLink(W, Low[K].Value)];
				R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 14.f, 0.f)[Label(N0(Low[K].Key), Sans(ESize::M), Bad)];
			}
			BodyBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[R];
		}
		return SNew(SBlock).Id(TEXT("Morale")).Title(T(TEXT("UI.City.BlockMorale"))).bDot(bAlarm).Summary(Sum)[BodyBox];
	}

	// --- B2 今年的工作 ----------------------------------------------------------------

	/** 头像 + 名字（左键人物面板、右键人的菜单） */
	TSharedRef<SWidget> Face(const FXWWorld& W, FPersonHandle P, const FString& Frame, const FText& Sub = FText::GetEmpty())
	{
		// 重名的人显示名带括号：名字一行，括号那段另起一行暗字，不在括号中间折行
		const FPerson* X = W.GetEntities().FindPerson(P);
		const FString Full = PersonName(W, P).ToString();
		const bool bSplit = X && !X->Name.IsEmpty() && Full.Len() > X->Name.Len() && Full.StartsWith(X->Name);
		const FText Main = bSplit ? FText::FromString(X->Name) : FText::FromString(Full);
		FString Qual = bSplit ? Full.RightChop(X->Name.Len()) : FString();
		Qual.TrimStartAndEndInline();
		if (Qual.StartsWith(TEXT("\uFF08")) && Qual.EndsWith(TEXT("\uFF09"))) { Qual = Qual.Mid(1, Qual.Len() - 2); }   // 第二行本来就是附注：去掉全角括号，「投山仙人家」五个字放得下一行
		return Clickable(
			SNew(SBox).WidthOverride(88.f)   // 76 → 88：家名五个字一行放下，不在词中间断
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[XWC3Portrait::Make(P, Frame, Dim, 52.f)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Main, Sans(ESize::ExtraSmall), Cream, true, 86.f)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Qual.IsEmpty() ? SNullWidget::NullWidget : Label(FText::FromString(Qual), Sans(ESize::ExtraSmall), Dim, true, 86.f)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Sub.IsEmpty() ? SNullWidget::NullWidget : Label(Sub, Sans(ESize::ExtraSmall), Dim, true, 86.f)]
			],
			FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }), [P]() { return PersonMenu(P); });
	}

	TSharedRef<SWidget> SCityPage::Work(const FXWWorld& W, const FCity& C)
	{
		TArray<FPersonHandle> Farm, InBuilding, Errand, Idle, Minor;
		TMap<FPersonHandle, FName> BuildingOf;
		{
			TArray<FDistrictHandle> Ds;
			W.GetDistricts().GetDistrictsOf(City, Ds);
			for (FDistrictHandle DH : Ds)
			{
				const FDistrict* D = W.GetDistricts().Find(DH);
				if (!D) { continue; }
				for (FPersonHandle P : D->Workers) { BuildingOf.Add(P, D->Building); }
			}
		}
		for (FPersonHandle H : C.Citizens)
		{
			const FPerson* P = W.GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			if (!XWLifeStage::IsAdult(*P)) { Minor.Add(H); }
			else if (BuildingOf.Contains(H)) { InBuilding.Add(H); }
			else if (C.WorkAssignments.Contains(H)) { Farm.Add(H); }
			else if (XWErrands::FindActiveOf(W, H)) { Errand.Add(H); }
			else { Idle.Add(H); }
		}
		// 今年迁入 / 迁出：今年开的「搬家」差事里目标是 / 出发自这座城的（迁出读差事的 FromCity）
		const int32 Year = YearOf(W, W.GetCurrentTurn());
		int32 Arrived = 0, Departed = 0;
		for (const FErrand& E : W.Errands.List)
		{
			if (E.Kind != FName(TEXT("Relocate")) || YearOf(W, E.StartTurn) != Year) { continue; }
			if (E.Target == FNetNode::Of(City)) { ++Arrived; }
			if (E.FromCity == City) { ++Departed; }
		}
		const int32 Total = Farm.Num() + InBuilding.Num() + Errand.Num() + Idle.Num() + Minor.Num();
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(Idle.Num() > 0 ? XWTheme::Fmt(TEXT("UI.City.IdleN"), TEXT("N"), I(Idle.Num())) : T(TEXT("UI.City.NoIdle")), Sans(ESize::M), Idle.Num() > 0 ? Bad : Cream)];
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.WorkSummary"), TEXT("N"), I(Total), TEXT("In"), I(Arrived), TEXT("Out"), I(Departed)), Sans(ESize::M), Dim)];

		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		if (!bInside) { BodyBox->AddSlot().AutoHeight()[Unknown()]; return SNew(SBlock).Id(TEXT("Work")).Title(T(TEXT("UI.City.BlockWork"))).Summary(Sum)[BodyBox]; }
		auto Group = [&W, &BodyBox](const TCHAR* NameKey, const TArray<FPersonHandle>& People, TFunction<FText(FPersonHandle)> SubOf, const FString& Frame, TSharedPtr<SWidget> Jump)
		{
			TSharedRef<SWrapBox> Faces = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
			for (FPersonHandle P : People) { Faces->AddSlot()[Face(W, P, Frame, SubOf ? SubOf(P) : FText::GetEmpty())]; }
			BodyBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(10.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(NameKey), Sans(ESize::B), Gold)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[Label(XWText::Int(People.Num()), Sans(ESize::ExtraLarge), Cream)]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)[Jump.IsValid() ? Jump.ToSharedRef() : SNullWidget::NullWidget]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[People.Num() > 0 ? StaticCastSharedRef<SWidget>(Faces) : Label(XWText::Get(TEXT("UI.City.None")), Sans(ESize::M), Dim)]
				]
			];
		};
		const FXWWorld* WP = &W;
		const FCity* CP = &C;
		Group(TEXT("UI.City.GroupFarm"), Farm, [WP, CP](FPersonHandle P)
		{
			const int32* Tile = CP->WorkAssignments.Find(P);
			const FImprovementId Id = Tile && WP->GetGrid().IsValidIndex(*Tile) ? WP->GetMap().GetTile(*Tile).Improvement : FImprovementId();
			const FImprovementDef* D = Id.IsValid() ? XWImprovements::Find(Id) : nullptr;
			return D ? FText::FromString(D->DisplayName) : FText::GetEmpty();
		}, TEXT("pframe"), nullptr);
		Group(TEXT("UI.City.GroupBuilding"), InBuilding, [&BuildingOf](FPersonHandle P)
		{
			const FBuildingDef* B = BuildingOf.Contains(P) ? XWBuilding::Find(BuildingOf[P]) : nullptr;
			return B ? FText::FromString(B->DisplayName) : FText::GetEmpty();
		}, TEXT("pframe"), nullptr);
		Group(TEXT("UI.City.GroupErrand"), Errand, [WP](FPersonHandle P)
		{
			const FErrand* E = XWErrands::FindActiveOf(*WP, P);
			const FErrandKindDef* K = E ? XWErrands::FindKind(E->Kind) : nullptr;
			return K ? FText::FromString(K->DisplayName) : FText::GetEmpty();
		}, TEXT("pframe"), GoJump(T(TEXT("UI.City.JumpErrands")), FSimpleDelegate::CreateLambda([]() { XWC3Errands::Open(); })));
		TArray<FPersonHandle> Rest = Idle;
		Rest.Append(Minor);
		Group(TEXT("UI.City.GroupIdle"), Rest, [WP, &Minor](FPersonHandle P)
		{
			const FPerson* X = WP->GetEntities().FindPerson(P);
			return Minor.Contains(P) && X ? XWTheme::Fmt(TEXT("UI.City.AgeN"), TEXT("N"), XWText::Int(X->Age)) : XWText::Get(TEXT("UI.City.Idle"));
		}, TEXT("pframedim"), nullptr);
		return SNew(SBlock).Id(TEXT("Work")).Title(T(TEXT("UI.City.BlockWork"))).bDot(false).Summary(Sum)[BodyBox];
	}

	// --- B3 粮食与增长 ----------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Food(const FXWWorld& W, const FCity& C, const TArray<FCityYieldSource>& Src, bool& bAlarm)
	{
		const int32 Pop = C.GetPopulation();
		const float FoodYield = XWCityYields::ComputeCityYields(W, City).Get(EYieldType::Food);
		const float Eat = Pop * W.GrowthParams.FoodPerCitizen;
		const float HouseMul = XWCityGrowth::GetHousingGrowthMultiplier(Pop, C.Housing, W.GrowthParams);
		float Surplus = FoodYield - Eat;
		if (Surplus > 0.f) { Surplus *= HouseMul; }
		const float Need = XWCityGrowth::GetFoodRequiredForNextPop(Pop, W.GrowthParams);
		// 今年出生：生在这座城、还没过年头的（Age 0）；亚当生的另计
		int32 Born = 0, AdamBorn = 0;
		{
			TArray<FPersonHandle> All;
			W.GetEntities().GetAllPeople(All);
			for (FPersonHandle H : All)
			{
				const FPerson* P = W.GetEntities().FindPerson(H);
				if (!P || P->IsMonster() || P->BirthCity != City || P->Age != 0) { continue; }
				++Born;
				if (XWKin::IsAdamChild(W, H)) { ++AdamBorn; }
			}
		}
		bAlarm = bInside && (C.bStarving || Surplus < 0.f);
		FText Years;
		if (Surplus > 0.f)
		{
			const int32 Turns = FMath::Max(1, FMath::CeilToInt(FMath::Max(0.f, Need - C.FoodStockpile) / Surplus));
			Years = XWTheme::Fmt(TEXT("UI.City.GrowYears"), TEXT("N"), I(FMath::Max(1, FMath::CeilToInt(static_cast<float>(Turns) / TurnsPerYear()))));
		}
		else { Years = T(Surplus < 0.f ? TEXT("UI.City.Shrinking") : TEXT("UI.City.NoGrowth")); }
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (bInside)
		{
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(bAlarm ? T(TEXT("UI.City.Starving")) : XWTheme::Fmt(TEXT("UI.City.Surplus"), TEXT("N"), XWText::Signed(Surplus, 1)), Sans(ESize::M), bAlarm ? Bad : Cream)];
			const FCivilization* Civ = W.GetEntities().FindCivilization(C.Civilization);
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[WithTip(Label(XWTheme::Fmt(TEXT("UI.City.FoodSummary"), TEXT("Food"), N0(C.FoodStockpile), TEXT("Need"), N0(Need), TEXT("Years"), Years, TEXT("Born"), I(Born)), Sans(ESize::M), Dim),
					TipOf(T(TEXT("UI.City.BornTitle")), { XWTheme::Fmt(TEXT("UI.City.BornAdam"), TEXT("N"), I(AdamBorn)), T(Civ && !Civ->bAdamDone ? TEXT("UI.City.AdamStill") : TEXT("UI.City.AdamDone")) }))];
		}
		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		if (!bInside) { BodyBox->AddSlot().AutoHeight()[Unknown()]; }
		else
		{
			for (const FCityYieldSource& S : Src)
			{
				const float V = S.Values.Get(EYieldType::Food);
				if (FMath::Abs(V) < 0.05f) { continue; }
				BodyBox->AddSlot().AutoHeight().Padding(FMargin(4.f, 2.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(300.f)[Label(SourceName(S), Sans(ESize::M), XWTheme::Text)]]
					+ SHorizontalBox::Slot().AutoWidth()[Label(XWText::Signed(V, FMath::Abs(V) < 1.f ? 1 : 0), Sans(ESize::M), V >= 0.f ? Good : Bad)]
				];
			}
			BodyBox->AddSlot().AutoHeight().Padding(FMargin(4.f, 2.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(300.f)[Label(XWTheme::Fmt(TEXT("UI.City.Eat"), TEXT("N"), I(Pop)), Sans(ESize::M), XWTheme::Text)]]
				+ SHorizontalBox::Slot().AutoWidth()[Label(XWText::Signed(-Eat, 1), Sans(ESize::M), Bad)]
			];
			if (HouseMul < 0.999f) { BodyBox->AddSlot().AutoHeight().Padding(FMargin(4.f, 4.f))[Para(XWTheme::Fmt(TEXT("UI.City.HousingSlow"), TEXT("Pct"), N0((1.f - HouseMul) * 100.f)), Bad)]; }
		}
		return SNew(SBlock).Id(TEXT("Food")).Title(T(TEXT("UI.City.BlockFood"))).bDot(bAlarm).Summary(Sum)[BodyBox];
	}

	// --- D1 关押的人 ------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Captives(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		TArray<FPersonHandle> List;
		XWCaptives::GetCaptivesIn(W, City, List);
		TArray<const FDocCase*> Open;
		XWCases::GetOpen(W, XWC3Court::YogCiv(), Open);
		auto CaseOf = [&Open](FPersonHandle P) -> const FDocCase* { for (const FDocCase* Cs : Open) { if (Cs && Cs->Subject == FNetNode::Of(P)) { return Cs; } } return nullptr; };
		int32 Pending = 0;
		for (FPersonHandle P : List) { if (CaseOf(P)) { ++Pending; } }
		bAlarm = bInside && Pending > 0;
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(List.Num() > 0 ? XWTheme::Fmt(TEXT("UI.City.CaptivesN"), TEXT("N"), I(List.Num())) : T(TEXT("UI.City.None")), Sans(ESize::M), Cream)];
		if (Pending > 0) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.City.CaptivePending")), Sans(ESize::M), Bad)]; }
		TSharedRef<SWrapBox> Cards = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 8.f));
		for (FPersonHandle P : List)
		{
			const FPerson* X = W.GetEntities().FindPerson(P);
			int32 Turn = INDEX_NONE;
			FPersonHandle By;
			FName Why;
			const bool bRec = XWCaptives::GetCaptureRecord(W, P, Turn, By, Why);
			TSharedRef<SVerticalBox> Info = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[PersonLink(W, P, Kai(ESize::B, true))]
				+ SVerticalBox::Slot().AutoHeight()[X ? CivLink(W, X->Civilization, Sans(ESize::S)) : SNullWidget::NullWidget];
			if (bRec)
			{
				TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.CapturedYear"), TEXT("N"), I(YearOf(W, Turn))), Sans(ESize::S), Dim)];
				if (By.IsSet()) { R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)[Label(T(TEXT("UI.City.CapturedBy")), Sans(ESize::S), Dim)]; R->AddSlot().AutoWidth().VAlign(VAlign_Center)[PersonLink(W, By, Sans(ESize::S))]; }
				Info->AddSlot().AutoHeight()[R];
			}
			if (const FDocCase* Cs = CaseOf(P)) { Info->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.City.CaseLine"), TEXT("Name"), XWC3Court::ShortName(*Cs)), Sans(ESize::S), Bad)]; }
			Cards->AddSlot()
			[
				SNew(SBox).WidthOverride(380.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(8.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 10.f, 0.f)[Clickable(XWC3Portrait::Make(P, TEXT("pframered"), Dim, 60.f), FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }), [P]() { return PersonMenu(P); })]
						+ SHorizontalBox::Slot().FillWidth(1.f)[Info]
					]
				]
			];
		}
		TSharedRef<SWidget> Jump = WithTip(Label(T(TEXT("UI.City.JumpPetition")), Sans(ESize::S), Dim), TipOf(T(TEXT("UI.City.JumpPetition")), { T(TEXT("UI.City.PetitionLater")) }));
		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		if (List.Num() == 0) { BodyBox->AddSlot().AutoHeight()[Para(T(TEXT("UI.City.None")), Dim)]; } else { BodyBox->AddSlot().AutoHeight()[Cards]; }
		return SNew(SBlock).Id(TEXT("Captives")).Title(T(TEXT("UI.City.BlockCaptives"))).bDot(bAlarm).Summary(Sum).Jump(Jump)[BodyBox];
	}

	// --- D2 灾害 -------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Disasters(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		const TCHAR* Icons[] = { TEXT("city/i-flood"), TEXT("city/i-drought"), TEXT("city/i-volcano"), TEXT("city/i-quake"), TEXT("city/i-fire") };
		const FCityDisaster* St = XWDisasters::Find(W, City);
		const int32 Now = W.GetCurrentTurn();
		int32 Possible = 0;
		FText ActiveLine;
		bAlarm = false;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		// 城里有的楼、领土里的改良：减灾的那几条（效果名里带这一种灾害）
		TArray<FDistrictHandle> Ds;
		W.GetDistricts().GetDistrictsOf(City, Ds);
		for (int32 K = 0; K < static_cast<int32>(EDisasterKind::Num); ++K)
		{
			const EDisasterKind Kind = static_cast<EDisasterKind>(K);
			const FString KindId = GetDisasterKindId(Kind);
			const FDisasterOutlook O = XWDisasters::Describe(W, City, Kind);
			if (O.bEligible) { ++Possible; }
			bool bActive = false;
			if (Kind == EDisasterKind::Drought) { bActive = XWDisasters::IsDrought(W, City); }
			if (Kind == EDisasterKind::Volcano && O.Tile != INDEX_NONE) { bActive = XWDisasters::IsVolcanoActive(W, O.Tile); }
			if (bActive)
			{
				bAlarm = true;
				ActiveLine = XWTheme::Fmt(TEXT("UI.City.DisasterActive"), TEXT("Kind"), XWText::Get(*(TEXT("Disasters.") + KindId + TEXT(".Name"))));
			}
			TArray<FString> Mit;
			for (FDistrictHandle DH : Ds)
			{
				const FDistrict* D = W.GetDistricts().Find(DH);
				const FBuildingDef* B = D ? XWBuilding::Find(D->Building) : nullptr;
				if (!B) { continue; }
				TArray<FModifierEntry> Hits;
				for (const FModifierEntry& E : XWBuildingModifiers::GetEntries(B->Id)) { if (E.Effect.ToString().Contains(KindId)) { Hits.Add(E); } }
				if (Hits.Num() > 0) { Mit.Add(B->DisplayName + TEXT(" ") + XWModifiers::DescribeEntries(Hits, TEXT(" · "))); }
			}
			TMap<FString, int32> Guards;
			for (int32 Tile : C.OwnedTiles)
			{
				if (!W.GetGrid().IsValidIndex(Tile)) { continue; }
				const FImprovementId Id = W.GetMap().GetTile(Tile).GetWorkingImprovement();
				const FImprovementDef* D = Id.IsValid() ? XWImprovements::Find(Id) : nullptr;
				if (!D) { continue; }
				for (const FModifierEntry& E : D->Mitigation) { if (E.Effect.ToString().Contains(KindId)) { ++Guards.FindOrAdd(D->DisplayName); break; } }
			}
			for (const TPair<FString, int32>& G : Guards) { Mit.Add(XWText::Fmt(TEXT("UI.City.GuardCount"), TEXT("Name"), FText::FromString(G.Key), TEXT("N"), XWText::Int(G.Value))); }
			const FText Name = XWText::Get(*(TEXT("Disasters.") + KindId + TEXT(".Name")));
			TSharedRef<SVerticalBox> Card = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Icon(Icons[K], 46.f, bActive ? Red : Gold)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Name, Kai(ESize::ExtraLarge, true), Cream)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(O.bEligible ? FLinearColor(0.227f, 0.102f, 0.133f) : FLinearColor(0.102f, 0.086f, 0.11f))).Padding(FMargin(8.f, 2.f))
					[Label(T(bActive ? TEXT("UI.City.Active") : O.bEligible ? TEXT("UI.City.MayHappen") : TEXT("UI.City.WontHappen")), Sans(ESize::S), O.bEligible ? FLinearColor(1.f, 0.7f, 0.733f) : Dim)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Label(FText::Format(FText::FromString(TEXT("{0}{1}")), XWText::Get(*(TEXT("UI.City.Why.") + O.Reason.ToString())),
					O.bEligible ? XWTheme::Fmt(TEXT("UI.City.Likely"), TEXT("Word"), T(O.bHigh ? TEXT("UI.City.High") : TEXT("UI.City.Low"))) : FText::GetEmpty()), Sans(ESize::ExtraSmall), Dim, true, 220.f)]
				+ SVerticalBox::Slot().AutoHeight()[HLine()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(Mit.Num() > 0 ? FText::FromString(FString::Join(Mit, TEXT("\n"))) : T(TEXT("UI.City.NoMitigation")), Sans(ESize::ExtraSmall), XWTheme::Text, true, 220.f)];
			if (Kind == EDisasterKind::Volcano && O.Tile != INDEX_NONE)
			{
				Card->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[TileLink(O.Tile, XWTheme::Fmt(TEXT("UI.City.VolcanoAt"), TEXT("N"), I(O.Tile)), T(bActive ? TEXT("UI.City.Active") : TEXT("UI.City.MayHappen")))];
			}
			Row->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, K + 1 < static_cast<int32>(EDisasterKind::Num) ? 6.f : 0.f, 0.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bActive ? RedDark : Ink2)).Padding(FMargin(8.f)).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, O.bEligible ? 1.f : 0.55f))[Card]
			];
		}
		// 灾后、近年
		TArray<FText> After;
		if (St)
		{
			if (St->FertileUntil > Now) { After.Add(XWTheme::Fmt(TEXT("UI.City.AfterFertile"), TEXT("N"), I(YearOf(W, St->FertileUntil)))); }
			if (St->BurntUntil > Now) { After.Add(XWTheme::Fmt(TEXT("UI.City.AfterBurnt"), TEXT("N"), I(YearOf(W, St->BurntUntil)))); }
			if (St->OreUntil > Now) { After.Add(XWTheme::Fmt(TEXT("UI.City.AfterOre"), TEXT("N"), I(YearOf(W, St->OreUntil)))); }
		}
		TArray<FString> Recent;
		const TArray<FChronicleEntry>& Entries = W.GetChronicle().GetEntries();
		for (int32 K = Entries.Num() - 1; K >= 0 && Recent.Num() < 3; --K)
		{
			const FChronicleEntry& E = Entries[K];
			if (E.Kind != EChronicleKind::Disaster || E.City != City || !XWChronicle::IsVisibleTo(E, XWC3Court::YogCiv())) { continue; }
			Recent.Add(XWText::Fmt(TEXT("UI.City.RecentLine"), TEXT("N"), XWText::Int(YearOf(W, E.Turn)), TEXT("Text"), FText::FromString(XWChronicle::Describe(E))));
		}
		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row]
			+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 4.f, 0.f)[Para(XWTheme::Fmt(TEXT("UI.City.AfterLine"), TEXT("List"), After.Num() > 0 ? FText::Join(XWText::Get(TEXT("Common.ListSep")), After) : T(TEXT("UI.City.None"))))]
			+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 4.f, 4.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Para(XWTheme::Fmt(TEXT("UI.City.RecentHead"), TEXT("List"), Recent.Num() > 0 ? FText::FromString(FString::Join(Recent, *XWText::Str(TEXT("Common.ListSep")))) : T(TEXT("UI.City.None"))))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[GoJump(T(TEXT("UI.City.JumpChronicle")), FSimpleDelegate::CreateLambda([C = City]() { XWC3Chronicle::FFocus F; F.City = C; XWC3Chronicle::Open(XWC3Chronicle::EFilter::All, F); }))]
			];
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (!ActiveLine.IsEmpty()) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(ActiveLine, Sans(ESize::M), Bad)]; }
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.DisasterSummary"), TEXT("N"), I(Possible)), Sans(ESize::M), Dim)];
		return SNew(SBlock).Id(TEXT("Disasters")).Title(T(TEXT("UI.City.BlockDisasters"))).bDot(bAlarm).Summary(Sum)[BodyBox];
	}

	// --- D3 城防 -------------------------------------------------------------------

	TSharedRef<SWidget> SCityPage::Defense(const FXWWorld& W, const FCity& C, bool& bAlarm)
	{
		const bool bEngaged = XWCityDefense::IsEngaged(W, City);
		const bool bSurrounded = XWCityDefense::IsSurrounded(W, City);
		bAlarm = bEngaged || bSurrounded;
		const float Wall = XWCityDefense::GetWallReduction(W, City);
		const float Militia = XWCityDefense::GetMilitiaReduction(W, City);
		const FPersonHandle Def = XWCityDefense::GetDefender(W, City);
		const FPersonHandle Sho = XWCityDefense::GetShooter(W, City);
		TArray<const FMonsterNest*> Nests;
		for (const FMonsterNest& N : W.MonsterNests) { if (N.Target == City) { Nests.Add(&N); } }

		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		if (bSurrounded && C.SiegeStartTurn != INDEX_NONE)
		{
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.City.Sieged"), TEXT("N"), I(YearOf(W, C.SiegeStartTurn))), Sans(ESize::M), Bad)];
			Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[CivLink(W, C.SiegeAttacker)];
		}
		else { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(T(bEngaged ? TEXT("UI.City.Engaged") : TEXT("UI.City.NotSieged")), Sans(ESize::M), bEngaged ? Bad : Cream)]; }
		if (Nests.Num() > 0) { Sum->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[Label(T(TEXT("UI.City.NestNear")), Sans(ESize::M), Bad)]; }
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.WallSummary"), TEXT("Pct"), N0((Wall + Militia) * 100.f)), Sans(ESize::M), Dim)];

		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		{
			TArray<FText> Tip = { XWTheme::Fmt(TEXT("UI.City.WallPart"), TEXT("N"), N0(Wall * 100.f)), XWTheme::Fmt(TEXT("UI.City.MilitiaPart"), TEXT("N"), N0(Militia * 100.f)) };
			BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)[WithTip(Para(XWTheme::Fmt(TEXT("UI.City.WallLine"), TEXT("Pct"), N0((Wall + Militia) * 100.f))), TipOf(T(TEXT("UI.City.WallTitle")), Tip))];
		}
		auto Who = [&W, &BodyBox](const TCHAR* Key, FPersonHandle P, const FText& Tail)
		{
			BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(XWText::Get(Key), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[P.IsSet() ? PersonLink(W, P) : Label(XWText::Get(TEXT("UI.City.None")), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(Tail, Sans(ESize::M), Dim)]
			];
		};
		Who(TEXT("UI.City.Defender"), Def, T(bEngaged ? TEXT("UI.City.Engaged") : TEXT("UI.City.NotEngaged")));
		Who(TEXT("UI.City.Shooter"), Sho, T(XWCityDefense::CanShoot(W, City) ? TEXT("UI.City.CanShoot") : TEXT("UI.City.CannotShoot")));
		if (C.LastShotTurn != INDEX_NONE) { BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)[Para(XWTheme::Fmt(TEXT("UI.City.LastShot"), TEXT("N"), I(YearOf(W, C.LastShotTurn))), Dim)]; }
		for (const FMonsterNest* N : Nests)
		{
			BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[TileLink(N->Tile, XWTheme::Fmt(TEXT("UI.City.NestAt"), TEXT("N"), I(N->Tile)), T(TEXT("UI.City.Nest")))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[Label(T(N->bRaiding ? TEXT("UI.City.Raiding") : TEXT("UI.City.Watching")), Sans(ESize::M), N->bRaiding ? Bad : Dim)]   // 没有年份
			];
		}
		TSharedRef<SWidget> Jump = SNew(SLink).Text(T(TEXT("UI.City.JumpStars"))).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart));
		return SNew(SBlock).Id(TEXT("Defense")).Title(T(TEXT("UI.City.BlockDefense"))).bDot(bAlarm).Summary(Sum).Jump(Jump)[BodyBox];
	}

	// --- D4 攻占后的处置（只读，攻下的城在窗口期或令还管着时出现在城中人与民心页最上） --------

	TSharedRef<SWidget> SCityPage::Captured(const FXWWorld& W, const FCity& C, bool& bShow)
	{
		const int32 Open = XWLoyalty::GetPacifyTurnsLeft(W, City);
		const int32 Left = C.PacifyKind.IsNone() ? 0 : C.PacifyUntil - W.GetCurrentTurn();
		bShow = C.CapturedTurn != INDEX_NONE && (Open > 0 || Left > 0);
		if (!bShow) { return SNullWidget::NullWidget; }
		const FDefectionPoll Poll = XWLoyalty::Poll(City, W);
		const FCityGarrison G = XWLoyalty::GetGarrison(City, W);
		TSharedRef<SHorizontalBox> Sum = SNew(SHorizontalBox);
		Sum->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Left > 0
			? XWTheme::Fmt(TEXT("UI.City.PacifyActive"), TEXT("Kind"), XWText::Get(*(TEXT("Pacify.") + C.PacifyKind.ToString())), TEXT("N"), I(FMath::Max(1, FMath::CeilToInt(static_cast<float>(Left) / TurnsPerYear()))))
			: T(TEXT("UI.City.PacifyPending")), Sans(ESize::M), Left > 0 ? Cream : Bad)];
		TSharedRef<SVerticalBox> BodyBox = SNew(SVerticalBox);
		BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.City.CapturedIn"), TEXT("N"), I(YearOf(W, C.CapturedTurn))), Sans(ESize::M), XWTheme::Text)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[CivLink(W, C.CapturedFrom)]
		];
		if (Poll.Cities > 1) { BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)[Para(XWTheme::Fmt(TEXT("UI.City.PollTerritory"), TEXT("N"), I(Poll.Cities)))]; }
		BodyBox->AddSlot().AutoHeight().Padding(4.f, 2.f)[Para(XWTheme::Fmt(TEXT("UI.City.GarrisonLine"), TEXT("People"), I(G.People), TEXT("Leaning"), I(G.Leaning), TEXT("Resisters"), I(G.Resisters)))];
		return SNew(SBlock).Id(TEXT("Captured")).Title(T(TEXT("UI.City.BlockCaptured"))).bDot(Open > 0 && Left <= 0).Summary(Sum)[BodyBox];
	}

	// --- 底行味道句（占位，定稿前只写中文） ----------------------------------------

	FText SCityPage::Flavor(const FXWWorld& W, const FCity& C) const
	{
		if (Page == 0) { return T(C.bStarving ? TEXT("UI.City.FlavorHungry") : TEXT("UI.City.FlavorYield")); }
		if (Page == 1) { return T(XWSerenity::ComputeCityMorale(City, W).Level >= ESerenityLevel::Uneasy ? TEXT("UI.City.FlavorUneasy") : TEXT("UI.City.FlavorPeople")); }
		return T(XWCityDefense::IsSurrounded(W, City) ? TEXT("UI.City.FlavorSiege") : TEXT("UI.City.FlavorDefense"));
	}

	// --- 拼一页 ---------------------------------------------------------------------

	void SCityPage::Rebuild()
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* C = W ? W->GetCities().Find(City) : nullptr;
		if (!W || !C) { Body->SetContent(Label(T(TEXT("UI.City.NoCity")), Sans(ESize::L), Dim)); return; }
		const FCivilizationHandle Yog = XWC3Court::YogCiv();
		bInside = C->Civilization == Yog || C->HasOwner() == false || static_cast<int32>(XWDiplomacy::GetIntelLevel(*W, Yog, C->Civilization)) >= static_cast<int32>(EIntelLayer::Domestic);
		TArray<FCityYieldSource> Src;
		if (bInside) { XWCityYields::Explain(*W, City, Src); }

		// 三页的块；块次序照「有警报 > 有期限 > 其余」（U7），同档照规格次序
		struct FB { TSharedRef<SWidget> W; int32 Rank; };
		TArray<FB> P0, P1, P2;
		bool bA = false;
		{
			TSharedRef<SWidget> X = Sources(*W, *C, Src, bA); P0.Add({ X, bA ? 0 : 2 });
			X = Ledger(*W, *C, bA); P0.Add({ X, bA ? 0 : 2 });
			X = Improvements(*W, *C, bA); P0.Add({ X, bA ? 0 : 2 });
			X = Buildings(*W, *C); P0.Add({ X, (C->ProductionQueue.Num() > 0) ? 1 : 2 });
		}
		{
			bool bShow = false;
			TSharedRef<SWidget> Cap = Captured(*W, *C, bShow);
			if (bShow) { P1.Add({ Cap, -1 }); }
			TSharedRef<SWidget> X = Morale(*W, *C, bA); P1.Add({ X, bA ? 0 : 2 });
			X = Work(*W, *C); P1.Add({ X, 2 });
			X = Food(*W, *C, Src, bA); P1.Add({ X, bA ? 0 : 2 });
		}
		{
			TSharedRef<SWidget> X = Captives(*W, *C, bA); P2.Add({ X, bA ? 0 : 2 });
			X = Disasters(*W, *C, bA); P2.Add({ X, bA ? 0 : 2 });
			X = Defense(*W, *C, bA); P2.Add({ X, bA ? 0 : 2 });
		}
		bool bDots[PageCount];
		TArray<FB>* Pages[PageCount] = { &P0, &P1, &P2 };
		for (int32 K = 0; K < PageCount; ++K)
		{
			Pages[K]->StableSort([](const FB& A, const FB& B) { return A.Rank < B.Rank; });
			bDots[K] = Pages[K]->ContainsByPredicate([](const FB& B) { return B.Rank == 0; });
		}
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		if (Page == 0) { List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[YieldStrip(*W, Src)]; }
		for (const FB& B : *Pages[Page]) { List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[B.W]; }

		FText Hint = Flavor(*W, *C);
		const FText Foot = Page == 0 ? T(TEXT("UI.City.FootReadOnly")) : Page == 1 ? T(TEXT("UI.City.FootPeople")) : FText::GetEmpty();
		// 「只读：排产由城主安排」说的是楼的排产：楼那块展开时才出；城中人页另有一句
		const int32 PageNow = Page;
		TSharedRef<SWidget> FootW = SNew(SBox).Visibility_Lambda([PageNow]() { return PageNow != 0 || Opened().Contains(FName(TEXT("Buildings"))) ? EVisibility::Visible : EVisibility::Collapsed; })
			[Label(Foot, Sans(ESize::S), Dim)];
		// 三颗分页圆点（样张 .pager：当前页朱、其余暗）
		TSharedRef<SHorizontalBox> Pager = SNew(SHorizontalBox);
		for (int32 K = 0; K < PageCount; ++K)
		{
			Pager->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(K > 0 ? 6.f : 0.f, 0.f, 0.f, 0.f)
			[SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(K == Page ? XWTheme::Red : Line3))]];
		}
		Body->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(34.f, 14.f, 34.f, 6.f))[Header(*W, *C)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(30.f, 4.f, 30.f, 0.f))[Tabs(bDots)]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(30.f, 8.f, 30.f, 6.f))[SNew(SScrollBox) + SScrollBox::Slot()[List]]
			+ SVerticalBox::Slot().AutoHeight()[HLine()]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(34.f, 6.f, 56.f, 14.f))   // 右边多让 22：「关闭」缎带不贴右下角花
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Hint, Kai(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f)[FootW]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[Pager]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(T(TEXT("UI.City.Close"))).OnClicked(FSimpleDelegate::CreateStatic(&SCityPage::Close))]
			]);
	}
}

namespace XWC3City
{
	using namespace XWC3CityImpl;

	TSharedRef<SWidget> MakeMenu(FCityHandle City) { return CityMenu(City); }

	void Open(FCityHandle City, int32 InPage)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W || !Host.IsValid()) { return; }
		LoadSettings();
		if (!City.IsSet()) { City = W->GetCities().GetCapitalOf(XWC3Court::YogCiv()); }
		if (!W->GetCities().Find(City)) { UE_LOG(LogXW, Display, TEXT("[XW.UI] city panel: no such city")); return; }
		TSharedRef<SCityPage> S = SNew(SCityPage).City(City);
		S->Page = InPage != INDEX_NONE ? FMath::Clamp(InPage, 0, PageCount - 1) : FMath::Max(0, LastPage());
		LastPage() = S->Page;
		S->Rebuild();
		SCityPage::Live().Add(S);
		Host->Push(SXWLayerHost::ELayer::Panel, S);
	}

	void OpenIndex(int32 CityIndex, int32 InPage)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return; }
		FCityHandle City;
		if (CityIndex != INDEX_NONE)
		{
			TArray<FCityHandle> All;
			W->GetCities().GetAllCities(All);
			if (!All.IsValidIndex(CityIndex)) { UE_LOG(LogXW, Display, TEXT("[XW.UI] bad city index %d (%d cities)"), CityIndex, All.Num()); return; }
			City = All[CityIndex];
		}
		Open(City, InPage == INDEX_NONE ? INDEX_NONE : InPage - 1);
	}

	void DevBlock(const FString& Block)
	{
		LoadSettings();
		Opened().Reset();
		Opened().Add(FName(*Block));
		TArray<TWeakPtr<SCityPage>>& L = SCityPage::Live();
		if (L.Num() > 0) { if (TSharedPtr<SCityPage> S = L.Last().Pin()) { S->Rebuild(); } }
	}
}
