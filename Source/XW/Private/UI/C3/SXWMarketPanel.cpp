// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWMarketPanel.h"

#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Game/XWDemoPlayerController.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/AppeasementTypes.h"
#include "World/Chronicle.h"
#include "World/Commerce.h"
#include "World/CourtDay.h"
#include "World/EffectHost.h"
#include "World/EquipmentTypes.h"
#include "World/Exploration.h"
#include "World/Family.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Market.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/Tastes.h"
#include "World/TradeRoutes.h"
#include "World/XWWorld.h"

namespace XWC3MarketImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const TCHAR* Section = TEXT("XW.C3.Market");
	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText I(int32 N) { return XWText::Int(N); }
	FText N0(float V) { return XWText::Num(V); }
	int32 YearOf(const FXWWorld& W, int32 Turn) { return XWCourtDay::GetCalendarOfTurn(W, Turn).Year; }
	TSharedRef<SWidget> Fill(const FLinearColor& C) { return SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(C)); }
	TSharedRef<SWidget> HLine() { return SNew(SBox).HeightOverride(1.f)[Fill(Line3)]; }
	TSharedRef<SWidget> Dot(bool bOn) { return SNew(SBox).WidthOverride(10.f).HeightOverride(10.f).Visibility(bOn ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Fill(Red)]; }

	FTipFactory TipOf(const FText& Title, const TArray<FText>& Lines)
	{
		return [Title, Lines](int32) { FTipContent C; C.Title = Title; for (const FText& L : Lines) { C.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 300.f)); } return C; };
	}
	/** 直达编年史（集市一类的记录） */
	TSharedRef<SWidget> ChronicleJump(const FText& InText)
	{
		return SNew(SLink).Text(InText).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateLambda([]() { XWC3Chronicle::Open(XWC3Chronicle::EFilter::All); }));
	}

	void SelectPerson(FPersonHandle P)
	{
		XWC3Person::Open(P);   // 开人物面板（叠在这一页上面，看得见）
	}
	TSharedRef<SWidget> PersonLink(const FXWWorld& W, FPersonHandle P)
	{
		if (!W.GetEntities().FindPerson(P)) { return Label(T(TEXT("UI.Market.Nobody")), Sans(ESize::M), Dim); }
		return SNew(SLink).Text(FText::FromString(XWFamily::GetDisplayName(W, P))).OnClicked(FSimpleDelegate::CreateLambda([P]() { SelectPerson(P); }));
	}
	/** 城名链接：左键开城市面板；悬停这座城的商路一句 */
	TSharedRef<SWidget> CityLink(const FXWWorld& W, FCityHandle C)
	{
		const FCity* X = W.GetCities().Find(C);
		if (!X) { return Label(T(TEXT("UI.Market.Nobody")), Sans(ESize::M), Dim); }
		int32 Routes = 0;
		TArray<FString> To;
		for (const FTradeRoute& R : W.TradeRoutes)
		{
			if (R.HomeCity != C) { continue; }
			++Routes;
			if (const FCity* Tc = W.GetCities().Find(R.TargetCity)) { To.AddUnique(Tc->Name); }
		}
		const FText RouteLine = Routes > 0 ? XWTheme::Fmt(TEXT("UI.Market.RoutesLine"), TEXT("N"), I(Routes), TEXT("To"), FText::FromString(FString::Join(To, *XWText::Str(TEXT("Common.ListSep"))))) : T(TEXT("UI.Market.NoRoutes"));
		return WithTip(SNew(SLink).Text(FText::FromString(X->Name)).OnClicked(FSimpleDelegate::CreateLambda([C]() { XWC3City::Open(C); })), TipOf(FText::FromString(X->Name), { RouteLine }));
	}

	/** 道具名（品级）：理性之叶六档、装备三档 */
	FText ItemName(const FXWWorld& W, FItemHandle H)
	{
		const FItemInstance* It = W.Items.Find(H);
		const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
		if (!It || !D) { return T(TEXT("UI.Market.Nobody")); }
		FString Tier;
		if (D->Category == XWItems::GetAppeasementCategory()) { Tier = GetAppeasementTierName(static_cast<EAppeasementTier>(FMath::Min<uint8>(It->Tier, static_cast<uint8>(EAppeasementTier::Num) - 1))); }
		else if (D->Category == XWItems::GetEquipmentCategory()) { Tier = GetGearTierName(static_cast<EGearTier>(FMath::Min<uint8>(It->Tier, static_cast<uint8>(EGearTier::Num) - 1))); }
		const FText Base = Tier.IsEmpty() ? FText::FromString(D->DisplayName) : XWTheme::Fmt(TEXT("UI.Market.NameTier"), TEXT("Name"), FText::FromString(D->DisplayName), TEXT("Tier"), FText::FromString(Tier));
		// 图纸抄本：抄的是哪一条术式（Subject）写在后面，不然几件同名分不清（P-90）
		const FNeutralSkillDef* Skill = It->Subject.IsNone() ? nullptr : XWEffectHost::FindSkill(It->Subject);
		return Skill ? XWTheme::Fmt(TEXT("UI.Market.NameSubject"), TEXT("Name"), Base, TEXT("Subject"), FText::FromString(Skill->Name)) : Base;
	}

	/** 货单的组：0 装备 · 1 理性之叶 · 2 宝图与图纸抄本 · 3 奇珍 · 4 战略资源（其余道具并进装备组之后的「其他」不出：集市只挂这几类） */
	int32 GroupOf(const FXWWorld& W, FItemHandle H)
	{
		const FItemInstance* It = W.Items.Find(H);
		const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
		if (!It || !D) { return INDEX_NONE; }
		if (It->DefId == XWExploration::GetMapDefId() || !It->Subject.IsNone()) { return 2; }
		if (D->Category == XWItems::GetAppeasementCategory()) { return 1; }
		return 0;
	}

	/** 供需一词（系数离 1 不到 0.05 平稳） */
	FText SupplyWord(float F, FLinearColor& OutCol)
	{
		if (F >= 1.05f) { OutCol = Bad; return T(TEXT("UI.Market.Tight")); }
		if (F <= 0.95f) { OutCol = Good; return T(TEXT("UI.Market.Loose")); }
		OutCol = Dim;
		return T(TEXT("UI.Market.Steady"));
	}

	TSet<FName>& Opened() { static TSet<FName> V; return V; }
	bool& Loaded() { static bool bValue = false; return bValue; }
	void LoadSettings()
	{
		if (Loaded()) { return; }
		Loaded() = true;
		FString S;
		if (GConfig && GConfig->GetString(Section, TEXT("Open"), S, GGameUserSettingsIni))
		{
			TArray<FString> Parts;
			S.ParseIntoArray(Parts, TEXT(","));
			for (const FString& X : Parts) { Opened().Add(FName(*X)); }
		}
		else { Opened().Add(TEXT("Goods.0")); Opened().Add(TEXT("Lots.0")); Opened().Add(TEXT("Bid")); }   // 第一次只展开装备
	}
	void SaveSettings()
	{
		if (!GConfig) { return; }
		TArray<FString> Parts;
		for (FName N : Opened()) { Parts.Add(N.ToString()); }
		Parts.Sort();
		GConfig->SetString(Section, TEXT("Open"), *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	/** 折叠的组 / 块（同城市面板的块头：36 高、金三角、名、结论、红点；展开 RedTab 底 + 左 3px 朱） */
	class SGroup : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGroup) : _bDot(false) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(FName, Id)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(bool, bDot)
			SLATE_ARGUMENT(TSharedPtr<SWidget>, Summary)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			Id = A._Id;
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
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(176.f)[Label(A._Title, Kai(ESize::B, true), Cream)]]   // 组名列按最长的组名（宝图与图纸抄本）定宽：各组结论在同一条竖线上
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[A._Summary.IsValid() ? A._Summary.ToSharedRef() : SNullWidget::NullWidget]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(SBox).Padding(FMargin(14.f, 8.f, 14.f, 10.f)).Visibility_Lambda([this]() { return IsOpen() ? EVisibility::Visible : EVisibility::Collapsed; })[A._Content.Widget]]
			];
		}
		bool IsOpen() const { return Opened().Contains(Id); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const bool bOpen = IsOpen();
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, Ink2);
			PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(S.X - 3.f, 36.f), bOpen ? RedTab : XWTheme::Panel2);
			if (bOpen) { PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(3.f, 36.f), Red); }
			PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Line2, 2.f, FLinearColor::Transparent, 0.f);   // 2px：竖屏缩到 0.56 时 1.5px 的底边会被取整吃掉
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

	/** 表格一行：各格宽度（0 = 填满） */
	TSharedRef<SWidget> TableRow(const TArray<TSharedRef<SWidget>>& Cells, const TArray<float>& Widths, bool bHead)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 K = 0; K < Cells.Num(); ++K)
		{
			const float Wd = Widths.IsValidIndex(K) ? Widths[K] : 0.f;
			if (Wd > 0.f) { Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(Wd)[Cells[K]]]; }
			else { Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Cells[K]]; }
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(6.f, bHead ? 2.f : 5.f))[Row]
			+ SVerticalBox::Slot().AutoHeight()[HLine()];
	}

	/** 一栏的框：Line2 细框 + 凹底（拍卖会两栏同一种底框、顶对齐） */
	TSharedRef<SWidget> Framed(const TSharedRef<SWidget>& Content)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Line2)).Padding(1.5f)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(10.f, 8.f))[Content]];
	}

	/** 一件拍品的名字（品级）；奇珍写「名 × 份」 */
	FText LotName(const FXWWorld& W, const FAuctionLot& L)
	{
		if (L.Kind == EAuctionLotKind::Luxury)
		{
			const FResourceDefinition* R = XWResources::Find(L.Thing);
			return XWTheme::Fmt(TEXT("UI.Market.LuxuryUnits"), TEXT("Name"), FText::FromString(R ? R->DisplayName : L.Thing.ToString()), TEXT("N"), I(L.Units));
		}
		return ItemName(W, L.Item);
	}
	/** 拍品列不列：交上来后道具已没了的不列（开拍时规则也跳过）；列表和分页小牌数同一个判断 */
	bool LotShown(const FXWWorld& W, const FAuctionLot& L) { return L.Kind != EAuctionLotKind::Item || W.Items.Find(L.Item) != nullptr; }
	int32 CountShownLots(const FXWWorld& W) { int32 N = 0; for (const FAuctionLot& L : W.Commerce.Lots) { if (LotShown(W, L)) { ++N; } } return N; }

	/** 拍品的组：0 装备 · 1 理性之叶 · 2 奇珍 · 3 宝图 · 4 图纸抄本 */
	int32 LotGroup(const FXWWorld& W, const FAuctionLot& L)
	{
		if (L.Kind == EAuctionLotKind::Luxury) { return 2; }
		const FItemInstance* It = W.Items.Find(L.Item);
		if (It && It->DefId == XWExploration::GetMapDefId()) { return 3; }
		if (It && !It->Subject.IsNone()) { return 4; }
		const int32 G = GroupOf(W, L.Item);
		return G == 1 ? 1 : 0;
	}

	class SMarket : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMarket) {}
		SLATE_END_ARGS()
		static TWeakPtr<SMarket>& Live() { static TWeakPtr<SMarket> V; return V; }
		int32 Page = 0;
		int32 Lot = INDEX_NONE;

		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { Close(); return FReply::Handled(); })[Fill(Dark)]]
				+ SOverlay::Slot()[SAssignNew(Root, SBox)]   // 只读面板框统一用 ReadPane：缎带在框内左上、关闭收进页头行、键位在框外左下
			];
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left || E.GetKey() == EKeys::Right) { Page = 1 - Page; Rebuild(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
			Live().Reset();
		}
		void Rebuild();
	private:
		TSharedPtr<SBox> Root;
		TSharedRef<SWidget> Goods(const FXWWorld& W);
		TSharedRef<SWidget> Auction(const FXWWorld& W, bool& bOutbid);
	};

	TSharedRef<SWidget> SMarket::Goods(const FXWWorld& W)
	{
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		const FPersonHandle Ruler = W.GetRulerOf(Civ);   // 卖价按王算（临世下「采买」实付的价）
		TArray<FCityHandle> Cities;
		W.GetCities().GetCitiesOf(Civ, Cities);
		struct FRow { FItemHandle Item; FCityHandle City; float Price = 0.f; bool bNeed = false; };
		TArray<FRow> Groups[3];
		int32 HeldBack = 0;
		for (FCityHandle C : Cities)
		{
			TArray<FItemHandle> L, All;
			XWMarket::GetListed(W, C, L);
			XWMarket::GetListedIgnoringHoldBack(W, C, All);
			for (FItemHandle H : All) { if (!L.Contains(H) && GroupOf(W, H) == 1) { ++HeldBack; } }
			for (FItemHandle H : L)
			{
				const int32 G = GroupOf(W, H);
				if (G == INDEX_NONE) { continue; }
				FRow R;
				R.Item = H; R.City = C; R.Price = XWMarket::GetPrice(W, C, H, Ruler); R.bNeed = XWTastes::IsNeededInCiv(W, Civ, H);
				Groups[G].Add(R);
			}
		}
		for (TArray<FRow>& G : Groups) { G.StableSort([](const FRow& A, const FRow& B) { return A.bNeed != B.bNeed ? A.bNeed : A.Price < B.Price; }); }   // 本国有人缺的在前，其余按价钱（U7）

		const TArray<float> Wd = { 0.f, 150.f, 220.f, 130.f, 110.f };
		auto Head = [&Wd]() -> TSharedRef<SWidget> { return TableRow({ Label(T(TEXT("UI.Market.ColName")), Sans(ESize::S), Dim), Label(T(TEXT("UI.Market.ColCity")), Sans(ESize::S), Dim), Label(T(TEXT("UI.Market.ColConsign")), Sans(ESize::S), Dim), Label(T(TEXT("UI.Market.ColPrice")), Sans(ESize::S), Dim), Label(T(TEXT("UI.Market.ColSupply")), Sans(ESize::S), Dim) }, Wd, true); };
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		const TCHAR* Names[] = { TEXT("UI.Market.GroupGear"), TEXT("UI.Market.GroupLeaf"), TEXT("UI.Market.GroupMaps") };
		for (int32 G = 0; G < 3; ++G)
		{
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			Rows->AddSlot().AutoHeight()[Head()];
			int32 Need = 0;
			float Low = 0.f;
			for (const FRow& R : Groups[G])
			{
				if (R.bNeed) { ++Need; }
				Low = Low <= 0.f ? R.Price : FMath::Min(Low, R.Price);
				const FCity* C = W.GetCities().Find(R.City);
				const float F = XWCommerce::GetFactor(W, R.City, XWCommerce::GetGoodsKey(W, R.Item));
				FLinearColor SupCol;
				const FText Sup = SupplyWord(F, SupCol);
				FPersonHandle Seller;
				for (const FConsignment& Cn : W.Commerce.Consignments) { if (Cn.Item == R.Item) { Seller = Cn.Seller; break; } }
				TSharedRef<SHorizontalBox> NameCell = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(ItemName(W, R.Item), Sans(ESize::M), Cream)];
				if (R.bNeed) { NameCell->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(RedDark)).Padding(FMargin(6.f, 1.f))[Label(T(TEXT("UI.Market.Needed")), Sans(ESize::ExtraSmall), Cream)]]; }
				TSharedRef<SWidget> ConsignCell = Label(FText::FromString(TEXT("—")), Sans(ESize::M), Dim);   // 城里自己的货，不是谁寄卖的：写横线，不留空格（看着像没加载出来）
				if (Seller.IsSet())
				{
					ConsignCell = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(T(TEXT("UI.Market.Consigned")), Sans(ESize::M), Dim)] + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[PersonLink(W, Seller)];
				}
				const float Value = XWMarket::GetValue(W, R.City, R.Item);
				TArray<FText> PriceTip = { XWTheme::Fmt(TEXT("UI.Market.PriceTip"), TEXT("Value"), N0(Value), TEXT("Supply"), Sup), XWTheme::Fmt(TEXT("UI.Market.Buyback"), TEXT("N"), N0(XWMarket::GetBuyback(W, R.City, R.Item))) };
				Rows->AddSlot().AutoHeight()[TableRow({
					NameCell,
					CityLink(W, R.City),
					ConsignCell,
					WithTip(Label(XWTheme::Fmt(TEXT("UI.Market.Gold"), TEXT("N"), N0(R.Price)), Sans(ESize::M, true), Cream), TipOf(T(TEXT("UI.Market.ColPrice")), PriceTip)),
					WithTip(Label(Sup, Sans(ESize::M), SupCol), TipOf(T(TEXT("UI.Market.ColSupply")), { XWTheme::Fmt(TEXT("UI.Market.Factor"), TEXT("N"), XWText::Num(F, 2)) }))
				}, Wd, false)];
				(void)C;
			}
			if (Groups[G].Num() == 0) { Rows->AddSlot().AutoHeight().Padding(6.f, 4.f)[Label(T(TEXT("UI.Market.Empty")), Sans(ESize::M), Dim)]; }
			FText Sum = Groups[G].Num() == 0 ? T(TEXT("UI.Market.Empty"))
				: XWTheme::Fmt(TEXT("UI.Market.GroupSummary"), TEXT("Need"), I(Need), TEXT("N"), I(Groups[G].Num()), TEXT("Low"), N0(Low));
			TSharedRef<SHorizontalBox> SumBox = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(Sum, Sans(ESize::M), Dim)];
			if (G == 1 && HeldBack > 0) { SumBox->AddSlot().AutoWidth().Padding(14.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Market.HeldBack"), TEXT("N"), I(HeldBack)), Sans(ESize::M), Dim)]; }
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[SNew(SGroup).Id(FName(*FString::Printf(TEXT("Goods.%d"), G))).Title(T(Names[G])).Summary(SumBox)[Rows]];
		}
		// 奇珍、战略资源：首都在售的份数与一份的价
		const FCityHandle Cap = W.GetCities().GetCapitalOf(Civ);
		for (int32 G = 3; G < 5; ++G)
		{
			const EResourceClass Want = G == 3 ? EResourceClass::Luxury : EResourceClass::Strategic;
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			TArray<FString> Have;
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				if (R.Class != Want) { continue; }
				const int32 N = Cap.IsSet() ? XWMarket::GetLuxuryOnSale(W, Cap, R.Name) : 0;
				if (N <= 0) { continue; }
				const float Price = Want == EResourceClass::Luxury ? XWMarket::GetLuxuryPrice(W, Cap, R.Name, Ruler) : XWMarket::GetStrategicPrice(W, Cap, R.Name, Ruler);
				Have.Add(FString::Printf(TEXT("%s %d"), *R.DisplayName, N));
				Rows->AddSlot().AutoHeight()[TableRow({ Label(FText::FromString(R.DisplayName), Sans(ESize::M), Cream), CityLink(W, Cap), Label(XWTheme::Fmt(TEXT("UI.Market.Units"), TEXT("N"), I(N)), Sans(ESize::M), XWTheme::Text),
					Label(XWTheme::Fmt(TEXT("UI.Market.PerUnit"), TEXT("N"), N0(Price)), Sans(ESize::M, true), Cream), Label(FText::GetEmpty(), Sans(ESize::M), Dim) }, Wd, false)];
			}
			if (Have.Num() == 0) { Rows->AddSlot().AutoHeight().Padding(6.f, 4.f)[Label(T(TEXT("UI.Market.Empty")), Sans(ESize::M), Dim)]; }
			const FText Sum = Have.Num() == 0 ? T(TEXT("UI.Market.Empty")) : XWTheme::Fmt(TEXT("UI.Market.CapitalHas"), TEXT("List"), FText::FromString(FString::Join(Have, *XWText::Str(TEXT("Common.ListSep")))));
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[SNew(SGroup).Id(FName(*FString::Printf(TEXT("Goods.%d"), G))).Title(T(G == 3 ? TEXT("UI.Market.GroupLuxury") : TEXT("UI.Market.GroupStrategic"))).Summary(Label(Sum, Sans(ESize::M), Dim))[Rows]];
		}
		List->AddSlot().AutoHeight().Padding(6.f, 6.f, 6.f, 10.f)[Label(T(TEXT("UI.Market.Footer")), Sans(ESize::S), Dim)];
		return SNew(SScrollBox) + SScrollBox::Slot()[List];
	}

	/** 拍卖会右栏的「上一场」：编年史最近一条拍卖 */
	static void AddLastAuction(const TSharedRef<SVerticalBox>& Right, const FXWWorld& W)
	{
		const TArray<FChronicleEntry>& Es = W.GetChronicle().GetEntries();
		const FChronicleEntry* Last = nullptr;
		for (int32 K = Es.Num() - 1; K >= 0; --K) { if (Es[K].Kind == EChronicleKind::Auction) { Last = &Es[K]; break; } }
		const FText Sum = Last ? XWTheme::Fmt(TEXT("UI.Market.LastSummary"), TEXT("Item"), FText::FromString(Last->OtherName), TEXT("N"), I(YearOf(W, Last->Turn))) : T(TEXT("UI.Market.LastNone"));
		TArray<FText> Tip;
		if (Last) { Tip = { XWTheme::Fmt(TEXT("UI.Market.LastTip"), TEXT("Venue"), FText::FromString(Last->SubjectName), TEXT("Y"), I(YearOf(W, Last->Turn)), TEXT("N"), I(Last->Count), TEXT("Gold"), N0(Last->Amount)), T(TEXT("UI.Market.OursBoughtUnknown")) }; }
		Right->AddSlot().AutoHeight()[SNew(SGroup).Id(TEXT("Last")).Title(T(TEXT("UI.Market.Last"))).Summary(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[Last ? WithTip(Label(Sum, Sans(ESize::M), Dim), TipOf(T(TEXT("UI.Market.Last")), Tip)) : Label(Sum, Sans(ESize::M), Dim)]
			+ SHorizontalBox::Slot().AutoWidth()[ChronicleJump(T(TEXT("UI.Market.JumpChronicle")))])[SNullWidget::NullWidget]];
	}

	TSharedRef<SWidget> SMarket::Auction(const FXWWorld& W, bool& bOutbid)
	{
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		bOutbid = false;
		// 左栏：拍品按种类折叠；本国被压过的那件排第一、挂红点
		TArray<const FAuctionLot*> Lots;
		for (const FAuctionLot& L : W.Commerce.Lots)
		{
			if (!LotShown(W, L)) { continue; }   // 交上来后道具已没了（打造用掉、晋升吃掉……）：开拍时也会跳过，这里不列
			Lots.Add(&L);
		}
		auto Beaten = [&W, Civ](const FAuctionLot& L) { const FAuctionBid* B = XWCommerce::GetBidOf(W, L.Id, Civ); return B && B->Amount < XWCommerce::GetTopBid(W, L.Id); };
		Lots.StableSort([&Beaten](const FAuctionLot& A, const FAuctionLot& B) { return Beaten(A) && !Beaten(B); });
		if (Lot == INDEX_NONE && Lots.Num() > 0) { Lot = Lots[0]->Id; }
		const TCHAR* GNames[] = { TEXT("UI.Market.GroupGear"), TEXT("UI.Market.GroupLeaf"), TEXT("UI.Market.GroupLuxury"), TEXT("UI.Market.LotMaps"), TEXT("UI.Market.LotCopies") };
		TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
		for (int32 G = 0; G < 5; ++G)
		{
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			int32 N = 0, NBeaten = 0;
			for (const FAuctionLot* L : Lots)
			{
				if (LotGroup(W, *L) != G) { continue; }
				++N;
				const bool bB = Beaten(*L);
				if (bB) { ++NBeaten; bOutbid = true; }
				const float Top = XWCommerce::GetTopBid(W, L->Id);
				const int32 Id = L->Id;
				TWeakPtr<SMarket> Self = StaticCastSharedRef<SMarket>(AsShared());
				Rows->AddSlot().AutoHeight()
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(6.f, 5.f))
					.OnClicked_Lambda([Self, Id]() { if (TSharedPtr<SMarket> S = Self.Pin()) { S->Lot = Id; S->Rebuild(); } return FReply::Handled(); })
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Id == Lot ? RedTab : FLinearColor::Transparent)).Padding(FMargin(6.f, 4.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Dot(bB)] + SHorizontalBox::Slot().FillWidth(1.f)[Label(LotName(W, *L), Sans(ESize::M, true), Cream)]]
							+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Market.LotLine"), TEXT("Seller"), FText::FromString(XWFamily::GetDisplayName(W, L->Seller)), TEXT("Value"), N0(XWCommerce::GetLotValue(W, *L)),
								TEXT("Top"), Top > 0.f ? N0(Top) : T(TEXT("UI.Market.NoBid"))), Sans(ESize::S), Dim, true)]   // 按栏宽自动折行（原来定 340 比左栏宽，行尾被框切掉）
						]
					]
				];
			}
			if (N == 0) { continue; }
			const FText Sum = NBeaten > 0 ? XWTheme::Fmt(TEXT("UI.Market.LotsBeaten"), TEXT("N"), I(NBeaten)) : XWTheme::Fmt(TEXT("UI.Market.LotsN"), TEXT("N"), I(N));
			Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[SNew(SGroup).Id(FName(*FString::Printf(TEXT("Lots.%d"), G))).Title(T(GNames[G])).bDot(NBeaten > 0).Summary(Label(Sum, Sans(ESize::S), NBeaten > 0 ? Bad : Dim))[Rows]];
		}
		if (Lots.Num() == 0) { Left->AddSlot().AutoHeight().Padding(6.f)[Label(T(TEXT("UI.Market.NoLots")), Sans(ESize::M), Dim)]; }
		Left->AddSlot().AutoHeight().Padding(6.f, 6.f)[Label(T(TEXT("UI.Market.LotFooter")), Sans(ESize::S), Dim, true)];

		// 右栏：选中那件
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
		const FAuctionLot* Sel = XWCommerce::FindLot(W, Lot);
		const int32 AuctionYear = YearOf(W, XWCommerce::GetAuctionTurn(W));
		if (Sel)
		{
			const FCivilization* SC = W.GetEntities().FindCivilization(Sel->Civ);
			Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Label(LotName(W, *Sel), Kai(ESize::Heading3, true), Cream)];
			Right->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Label(T(TEXT("UI.Market.Seller")), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[PersonLink(W, Sel->Seller)]
				+ SHorizontalBox::Slot().AutoWidth()[Label(FText::Format(FText::FromString(TEXT("· {0} · {1}")), SC ? FText::FromString(SC->Name) : FText::GetEmpty(), T(Sel->Purse == EAuctionPurse::City ? TEXT("UI.Market.FromTreasury") : TEXT("UI.Market.FromOwn"))), Sans(ESize::M), Dim)]
			];
			Right->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Market.VenueLine"), TEXT("Venue"), FText::FromString(XWCommerce::GetVenue(W)), TEXT("N"), I(AuctionYear)), Sans(ESize::M), Dim)];
			// 出价
			const float Value = XWCommerce::GetLotValue(W, *Sel), Reserve = XWCommerce::GetReserve(W, *Sel), Top = XWCommerce::GetTopBid(W, Sel->Id);
			const FAuctionBid* Mine = XWCommerce::GetBidOf(W, Sel->Id, Civ);
			const TCHAR* State = !Mine ? TEXT("UI.Market.BidNone") : Mine->Amount >= Top ? TEXT("UI.Market.BidTop") : TEXT("UI.Market.BidBelow");
			const float Max = FMath::Max3(Value, Top, Reserve) * 1.15f;
			auto Tick = [Max](float V, const FLinearColor& C, const FText& Name) -> TSharedRef<SWidget>
			{
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(90.f)[Label(Name, Sans(ESize::S), Dim)]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(Max > 0.f ? V / Max : 0.f, C, 360.f)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Label(XWText::Num(V), Sans(ESize::M, true), Cream)];
			};
			TSharedRef<SVerticalBox> BidBody = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Tick(Reserve, Dim, T(TEXT("UI.Market.Reserve")))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Tick(Value, Gold, T(TEXT("UI.Market.Value")))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Tick(Top, GoldLight, T(TEXT("UI.Market.Top")))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Tick(Mine ? Mine->Amount : 0.f, Red, T(TEXT("UI.Market.Ours")))];
			Right->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 5.f)[SNew(SGroup).Id(TEXT("Bid")).Title(T(TEXT("UI.Market.Bid"))).bDot(Mine && Mine->Amount < Top).Summary(Label(T(State), Sans(ESize::M), Mine && Mine->Amount < Top ? Bad : Dim))[BidBody]];
			// 本国出价来源（不写出自哪道敕令、不链差事）
			if (Mine)
			{
				const bool bKing = Mine->Bidder == W.GetRulerOf(Civ);
				const TCHAR* Src = Mine->Purse == EAuctionPurse::Own ? TEXT("UI.Market.SrcOwn") : bKing ? TEXT("UI.Market.SrcTreasury") : TEXT("UI.Market.SrcCity");
				Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[SNew(SGroup).Id(TEXT("BidSource")).Title(T(TEXT("UI.Market.BidSource"))).Summary(Label(T(Src), Sans(ESize::M), Dim))
					[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(T(TEXT("UI.Market.Bidder")), Sans(ESize::M), Dim)] + SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[PersonLink(W, Mine->Bidder)]]];
			}
		}
		else { Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Framed(Label(T(TEXT("UI.Market.PickLot")), Sans(ESize::M), Dim))]; }   // 左栏已写「还没有拍品」，右栏不重复；和下面「上一场」留 10
		// 上一场（编年史最近一条拍卖；本国购得的写「无记录」）
		AddLastAuction(Right, W);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(400.f)[SNew(SScrollBox) + SScrollBox::Slot()[Framed(Left)]]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(18.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]];
	}

	void SMarket::Rebuild()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { Root->SetContent(SNullWidget::NullWidget); return; }
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		int32 OnSale = 0;
		TArray<FCityHandle> Cities;
		W->GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle C : Cities) { TArray<FItemHandle> L; XWMarket::GetListed(*W, C, L); OnSale += L.Num(); }
		bool bOutbid = false;
		TSharedRef<SWidget> Content = Page == 0 ? Goods(*W) : Auction(*W, bOutbid);
		if (Page == 0) { for (const FAuctionLot& L : W->Commerce.Lots) { const FAuctionBid* B = XWCommerce::GetBidOf(*W, L.Id, Civ); if (B && B->Amount < XWCommerce::GetTopBid(*W, L.Id)) { bOutbid = true; } } }
		TWeakPtr<SMarket> Self = StaticCastSharedRef<SMarket>(AsShared());

		// 只读面板框：缎带「集市」在框内左上、氛围句同一行；读数格带圆章图标；页签带图标与数目小牌（数目不拼进页签名）
		FReadPaneArgs Pane;
		Pane.Title = T(TEXT("UI.Market.Title"));
		Pane.Sub = T(TEXT("UI.Market.Flavor"));
		FIconCell Sale;
		Sale.Icon = TEXT("nav/market");
		Sale.Label = T(TEXT("UI.Market.OnSale"));
		Sale.Value = XWTheme::Fmt(TEXT("UI.Market.Pieces"), TEXT("N"), I(OnSale));
		Pane.Reads.Add(IconCell(Sale));
		FIconCell Next;
		Next.Icon = TEXT("alert/outbid");   // 没有锤子图标：借警报的「被压价」图标（拍卖）
		Next.Label = T(TEXT("UI.Market.NextAuction"));
		Next.Value = XWTheme::Fmt(TEXT("UI.Market.YearHead"), TEXT("N"), I(YearOf(*W, XWCommerce::GetAuctionTurn(*W))));
		Pane.Reads.Add(IconCell(Next));
		Pane.Tabs = { T(TEXT("UI.Market.TabGoodsName")), T(TEXT("UI.Market.TabAuctionName")) };
		Pane.TabIcons = { TEXT("nav/market"), TEXT("alert/outbid") };   // 没有篮子 / 锤子图标：借导航「集市」与警报「被压价」
		Pane.TabCounts = { I(OnSale), I(CountShownLots(*W)) };
		Pane.TabCountRed = { false, bOutbid };
		Pane.TabDots = { false, bOutbid };
		Pane.Tab = Page;
		Pane.OnTab = [Self](int32 P) { if (TSharedPtr<SMarket> S = Self.Pin()) { S->Page = P; S->Rebuild(); } };
		Pane.OnClose = FSimpleDelegate::CreateStatic(&SMarket::Close);
		Pane.Body = Content;
		if (Page == 0)
		{
			Pane.KeyRow = { { FText::FromString(TEXT("← →")), T(TEXT("UI.Market.KeyPage")) }, { T(TEXT("UI.Market.KeyHover")), T(TEXT("UI.Market.KeyHoverDo")) }, { T(TEXT("UI.Market.KeyLeft")), T(TEXT("UI.Market.KeyCity")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Market.Close")) } };
		}
		else
		{
			Pane.KeyRow = { { FText::FromString(TEXT("← →")), T(TEXT("UI.Market.KeyPage")) }, { T(TEXT("UI.Market.KeyLeft")), T(TEXT("UI.Market.KeyLot")) }, { T(TEXT("UI.Market.KeyLeft")), T(TEXT("UI.Market.KeyPerson")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Market.Close")) } };
		}
		Root->SetContent(ReadPane(Pane));
	}
}

namespace XWC3Market
{
	using namespace XWC3MarketImpl;

	void Open(int32 Page, int32 Lot)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid() || !XWC3Court::World()) { return; }
		LoadSettings();
		if (SMarket::Live().IsValid()) { SMarket::Close(); }
		TSharedRef<SMarket> S = SNew(SMarket);
		S->Page = FMath::Clamp(Page, 0, 1);
		S->Lot = Lot;
		S->Rebuild();
		SMarket::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Panel, S);
	}
}
