// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWRegimePanel.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3ReadPanel.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Progress/ProgressTree.h"
#include "Progress/ProgressTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Alerts.h"
#include "World/Authority.h"
#include "World/Cases.h"
#include "World/Factions.h"
#include "World/Governor.h"
#include "World/Institutions.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"

namespace XWC3RegimeImpl
{
	using namespace XWTheme;
	using namespace XWC3;
	using namespace XWC3Read;

	int32& Page() { static int32 V = 0; return V; }
	FName& Sel() { static FName V; return V; }
	void Refresh();

	const TCHAR* PageKeys[] = { TEXT("UI.Regime.TabInstitutions"), TEXT("UI.Regime.TabPolicies"), TEXT("UI.Regime.TabFactions") };
	const TCHAR* FlavorKeys[] = { TEXT("UI.Regime.Flavor.Institutions"), TEXT("UI.Regime.Flavor.Policies"), TEXT("UI.Regime.Flavor.Factions") };
	const TCHAR* Groups[] = { TEXT("Tax"), TEXT("Army"), TEXT("Teach"), TEXT("Land"), TEXT("Talent"), TEXT("Peerage"), TEXT("Trade"), TEXT("Office"), TEXT("Ascend") };

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText Int(int32 N) { return XWText::Int(N); }
	int32 GoldOf(const FYields& Y) { return FMath::RoundToInt(Y.Get(EYieldType::Gold)); }

	FText InstName(FName Id)
	{
		const FInstitutionDef* D = XWInstitutions::Find(Id);
		return D && !D->DisplayName.IsEmpty() ? FText::FromString(D->DisplayName) : FText::FromName(Id);
	}

	/** 解锁它的那颗星的名字（没有星挂着返回空） */
	FText StarFor(const FXWWorld& W, EUnlockType Type, FName Id)
	{
		const FName Node = W.GetTrees().FindUnlockingNode(Type, Id);
		const FProgressNode* N = Node.IsNone() ? nullptr : W.GetTrees().FindNode(Node);
		return N ? FText::FromString(N->DisplayName) : FText::GetEmpty();
	}

	FText NeedStar(const FXWWorld& W, EUnlockType Type, FName Id)
	{
		const FText Star = StarFor(W, Type, Id);
		return Star.IsEmpty() ? T(TEXT("UI.Regime.Locked")) : XWTheme::Fmt(TEXT("UI.Regime.NeedStar"), TEXT("Star"), Star);
	}

	FText GradeText(const FOfficeDef& O)
	{
		if (O.Grade >= 10) { return T(TEXT("Offices.Grade.Unranked")); }
		return XWTheme::Fmt(O.bJunior ? TEXT("Offices.Grade.Junior") : TEXT("Offices.Grade.Main"), TEXT("N"), Int(O.Grade));
	}

	/** 内部数写成词 */
	FText CentralWord(float C) { return T(C < 0.6667f ? TEXT("UI.Regime.Central.Low") : C < 0.7333f ? TEXT("UI.Regime.Central.Mid") : TEXT("UI.Regime.Central.High")); }
	FText PowerWord(float P) { return T(P < 0.8f ? TEXT("UI.Regime.Power.Mid") : P < 1.0f ? TEXT("UI.Regime.Power.High") : TEXT("UI.Regime.Power.Top")); }
	FText DiscontentWord(float D, bool bNearFull) { return T(bNearFull ? TEXT("UI.Regime.Disc.Near") : D < 25.f ? TEXT("UI.Regime.Disc.Low") : D < 50.f ? TEXT("UI.Regime.Disc.Mid") : TEXT("UI.Regime.Disc.High")); }

	FText StakeName(FName Tok)
	{
		const FString S = Tok.ToString();
		if (S.StartsWith(TEXT("Inst."))) { return InstName(Tok); }
		const FString Key = TEXT("PolicyStakes.") + S + TEXT(".Name");
		return XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromString(S);
	}

	FText StakeList(const TArray<FName>& Toks)
	{
		TArray<FString> Parts;
		for (FName N : Toks) { Parts.Add(StakeName(N).ToString()); }
		return FText::FromString(FString::Join(Parts, TEXT(" · ")));
	}

	FText WhyName(FName Reason)
	{
		const FString Key = TEXT("UI.Regime.Why.") + Reason.ToString();
		return XWText::Has(*Key) ? XWText::Get(*Key) : T(TEXT("UI.Regime.Why.Other"));
	}

	TSharedRef<SWidget> Small(const FText& Txt, const FLinearColor& Col = Dim) { return Label(Txt, Sans(ESize::S), Col, true, 900.f); }
	TSharedRef<SWidget> Body(const FText& Txt, const FLinearColor& Col = XWTheme::Text, bool bBold = false) { return Label(Txt, Sans(ESize::M, bBold), Col, true, 900.f); }
	TSharedRef<SWidget> Gap(float H) { return SNew(SBox).HeightOverride(H); }

	/** 块头结论（右边一句，红的写红） */
	TSharedRef<SWidget> Summary(const FText& Txt, bool bRed = false) { return Label(Txt, Sans(ESize::S, bRed), bRed ? Bad : Dim, true); }   // 放不下就折行（「神官 0 / 2」不被切）

	/** 标题前带红点的折叠块；摘要紧跟标题（样张 .bh .sm，与人物面板一致），标题前可带图标 */
	TSharedRef<SWidget> Fold(const FText& Title, const FText& Sum, bool bRed, bool bOpen, const TSharedRef<SWidget>& Content, const TCHAR* Icon = nullptr)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SFold).Title(Title).Summary(Summary(Sum, bRed)).bSummaryLeft(true).Icon(Icon ? FString(Icon) : FString()).bOpen(bOpen)[Content]]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(-4.f, -4.f, 0.f, 0.f))[Dot(bRed)]
			];
	}

	// --- 读数 ---------------------------------------------------------------

	struct FLegitAgg { float Sum = 0.f; int32 Turn = 0; };

	/** 正统性的来源：本国人对王「尊敬」最近几笔，按事由汇总后按人数平均；楼每年给的单列 */
	TArray<FText> LegitimacySources(const FXWWorld& W, FCivilizationHandle Civ)
	{
		TArray<FText> Out;
		const FPersonHandle King = W.GetRulerOf(Civ);
		const FCivilization* C = W.GetEntities().FindCivilization(Civ);
		if (!King.IsSet() || !C) { return Out; }
		TMap<FName, FLegitAgg> By;
		int32 People = 0;
		const FNetNode KingNode = FNetNode::Of(King);
		for (FPersonHandle H : C->People)
		{
			if (H == King) { continue; }
			++People;
			const FRelationBook* Book = XWNetwork::FindBook(W, FNetNode::Of(H));
			if (!Book) { continue; }
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target != KingNode) { continue; }
				for (const FRelationSource& S : Tie.Recent)
				{
					if (S.Kind != FName(TEXT("Respect"))) { continue; }
					FLegitAgg& A = By.FindOrAdd(S.Reason);
					A.Sum += S.Delta;
					A.Turn = FMath::Max(A.Turn, S.Turn);
				}
			}
		}
		TArray<FName> Keys;
		By.GetKeys(Keys);
		Keys.Sort([&By](const FName& A, const FName& B) { return By[A].Turn > By[B].Turn; });
		for (int32 I = 0; I < FMath::Min(5, Keys.Num()); ++I)
		{
			const FLegitAgg& Agg = By[Keys[I]];
			const float Avg = People > 0 ? Agg.Sum / People : 0.f;
			const int32 N = FMath::RoundToInt(Avg * 10.f);
			const FString Num = N >= 0 ? FString::Printf(TEXT("+%.1f"), N / 10.f) : FString::Printf(TEXT("-%.1f"), -N / 10.f);
			Out.Add(XWTheme::Fmt(TEXT("UI.Regime.LegitSource"), TEXT("Year"), Int(YearOf(W, Agg.Turn)), TEXT("Why"), WhyName(Keys[I]), TEXT("Delta"), FText::FromString(Num)));
		}
		TArray<FCityHandle> Cities;
		W.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const float Per = XWModifiers::Apply(W, FModifierTarget::OfCity(CH), TEXT("KingRespectPerYear"), 0.f);
			if (Per > 0.f) { Out.Add(XWTheme::Fmt(TEXT("UI.Regime.LegitBuilding"), TEXT("City"), CityName(W, CH), TEXT("N"), Int(FMath::RoundToInt(Per)))); }
		}
		return Out;
	}

	TSharedRef<SWidget> Readouts(const FXWWorld& W, FCivilizationHandle Civ)
	{
		const float Legit = XWAuthority::GetLegitimacy(W, Civ);
		const FKingRegard R = XWAuthority::GetAverageRegard(W, Civ);
		const float Central = XWRegime::GetCentralization(W, Civ);
		int32 Used = 0, Cap = 0;
		XWOffices::GetOfficialCount(W, Civ, Used, Cap);

		TArray<FText> Lines = { T(TEXT("UI.Regime.LegitWhat")) };
		Lines.Append(LegitimacySources(W, Civ));
		// 读数格：圆章图标 + 名词虚线，悬停名字出来由
		auto Read = [](const TCHAR* Icon, const TCHAR* LabelKey, const FText& Value, FTipFactory TipF)
		{
			FIconCell C;
			C.Icon = Icon;
			C.Label = T(LabelKey);
			C.Value = Value;
			C.Tip = MoveTemp(TipF);
			return IconCell(C);
		};
		TSharedRef<SWidget> L = Read(TEXT("icon/ic-crown"), TEXT("UI.Regime.Legitimacy"), Int(FMath::RoundToInt(Legit)), Tip(T(TEXT("UI.Regime.Legitimacy")), Lines, T(TEXT("UI.Regime.LegitFlavor"))));
		TSharedRef<SWidget> G = Read(TEXT("city/i-mood"), TEXT("UI.Regime.Regard"), XWTheme::Fmt(TEXT("UI.Regime.RegardValue"), TEXT("G"), Int(FMath::RoundToInt(R.Grace)), TEXT("D"), Int(FMath::RoundToInt(R.Dread)), TEXT("H"), Int(FMath::RoundToInt(R.Hate))),
			Tip(T(TEXT("UI.Regime.Regard")), { T(TEXT("UI.Regime.RegardWhat")) }));
		const FString Approx = FString::Printf(TEXT("%.2f"), Central);
		TSharedRef<SWidget> Ce = Read(TEXT("nav/church"), TEXT("UI.Regime.Central"), CentralWord(Central),
			Tip(T(TEXT("UI.Regime.Central")), { XWTheme::Fmt(TEXT("UI.Regime.CentralApprox"), TEXT("N"), FText::FromString(Approx)), T(TEXT("UI.Regime.CentralReaders")) }));
		TSharedRef<SWidget> O = Read(TEXT("icon/ic-person"), TEXT("UI.Regime.Offices"), XWTheme::Fmt(TEXT("UI.Regime.UsedCap"), TEXT("Used"), Int(Used), TEXT("Cap"), Int(Cap)),
			Tip(T(TEXT("UI.Regime.Offices")), { T(TEXT("UI.Regime.OfficesWhat")) }));
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[L]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[G]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[Ce]
			+ SHorizontalBox::Slot().AutoWidth()[O];
	}

	// --- 页一 · 机构与神官 ---------------------------------------------------

	bool HeadVacant(const FXWWorld& W, FCivilizationHandle Civ, FName Inst)
	{
		return XWInstitutions::IsFounded(W, Civ, Inst) && !XWOffices::GetHead(W, Civ, Inst).IsSet();
	}

	/** 立着的机构里没人的圣职数（空缺） */
	int32 CountVacancies(const FXWWorld& W, FCivilizationHandle Civ, FName OnlyInst, bool bCourt)
	{
		int32 N = 0;
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (bCourt ? !O.Institution.IsNone() : (O.Institution.IsNone() || (!OnlyInst.IsNone() && O.Institution != OnlyInst))) { continue; }
			if (!bCourt && !XWInstitutions::IsFounded(W, Civ, O.Institution)) { continue; }
			if (!XWOffices::IsOfficeOpen(W, Civ, O)) { continue; }
			TArray<FPersonHandle> H;
			XWOffices::GetHolders(W, Civ, O.Id, H);
			N += FMath::Max(0, XWOffices::GetSeatLimit(W, Civ, O) - H.Num());
		}
		return N;
	}

	FName MergedInto(const FXWWorld& W, FCivilizationHandle Civ, FName Id)
	{
		for (const FInstitutionDef& D : XWInstitutions::GetAll()) { if (D.Replaces.Contains(Id) && XWInstitutions::IsFounded(W, Civ, D.Id)) { return D.Id; } }
		return NAME_None;
	}

	TSharedRef<SWidget> InstitutionMenu(FName Id)
	{
		const FXWWorld* W = XWC3Court::World();
		TArray<FMenuItem> Items;
		FMenuItem View; View.Icon = TEXT("person"); View.Text = T(TEXT("UI.Regime.Menu.ViewInst")); View.OnClicked = FSimpleDelegate::CreateLambda([Id]() { Sel() = Id; Refresh(); });
		Items.Add(View);
		const FPersonHandle Head = W ? XWOffices::GetHead(*W, XWC3Court::YogCiv(), Id) : FPersonHandle();
		const FPersonHandle Doer = W ? XWInstitutions::GetDoer(*W, XWC3Court::YogCiv(), Id) : FPersonHandle();
		const FPersonHandle Who = Head.IsSet() ? Head : Doer;
		FMenuItem H; H.Icon = TEXT("person"); H.Text = T(TEXT("UI.Regime.Menu.ViewHead"));
		H.bEnabled = Who.IsSet();
		H.Note = !Who.IsSet() ? T(TEXT("UI.Regime.Menu.NeedHead")) : Head.IsSet() ? FText::GetEmpty() : T(TEXT("UI.Regime.Acting"));
		H.OnClicked = FSimpleDelegate::CreateLambda([Who]() { SelectPerson(Who); });
		Items.Add(H);
		return ContextMenu(Label(InstName(Id), Sans(ESize::S), Cream), Items);
	}

	/** 机构徽章（没有逐个机构的徽章贴图，暂用教廷图标）：已设立金环 · 已并入暗 · 明年设立金虚线环 · 未解锁锁；选中红环 */
	TSharedRef<SWidget> Badge(bool bFounded, bool bMerged, bool bNext, bool bSel, float Size)
	{
		if (!bFounded && !bMerged && !bNext) { return Picture(TEXT("seal/medlock"), Size); }
		const FString Ring = bSel ? TEXT("seal/medal") : bNext ? TEXT("seal/mednext") : TEXT("seal/medring");
		TSharedRef<SWidget> D = IconDisc(TEXT("nav/church"), Size, bNext ? Gold : Cream, Ring);
		return bMerged ? StaticCastSharedRef<SWidget>(SNew(SBox).RenderOpacity(0.45f)[D]) : D;
	}

	/** 阶梯里的一枚：已设立（实）· 已并入（暗）· 明年设立（金虚线）· 未解锁（灰） */
	class SInstChip : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SInstChip) {}
			SLATE_ARGUMENT(FName, Id)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs)
		{
			Id = InArgs._Id;
			const FXWWorld* W = XWC3Court::World();
			const FCivilizationHandle Civ = XWC3Court::YogCiv();
			const FInstitutionDef* D = XWInstitutions::Find(Id);
			if (!W || !D) { ChildSlot[SNullWidget::NullWidget]; return; }
			bFounded = XWInstitutions::IsFounded(*W, Civ, Id);
			const FName Into = bFounded ? NAME_None : MergedInto(*W, Civ, Id);
			bMerged = !bFounded && XWInstitutions::WasFounded(*W, Civ, Id);
			bNext = !bFounded && !bMerged && XWInstitutions::IsUnlocked(*W, Civ, *D);
			FText Sub;
			FLinearColor Col = OffText;
			if (bFounded) { Col = Cream; }
			else if (bMerged) { Col = Dim; Sub = Into.IsNone() ? T(TEXT("UI.Regime.Merged")) : XWTheme::Fmt(TEXT("UI.Regime.MergedInto"), TEXT("Inst"), InstName(Into)); }
			else if (bNext) { Col = Gold; Sub = T(TEXT("UI.Regime.NextYear")); }
			else { Sub = T(TEXT("UI.Regime.NotUnlocked")); }
			const bool bSel = Sel() == Id;
			TSharedRef<SWidget> Inner = SNew(SBox).WidthOverride(138.f)   // 五字机构名不折行
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bSel ? RedTab : Panel2).Padding(FMargin(4.f, 3.f, 6.f, 3.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[Badge(bFounded, bMerged, bNext, bSel, 30.f)]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(InstName(Id), Sans(ESize::S, bFounded), bSel ? GoldLight : Col, true)]
							+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(Sub.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Sub, Sans(ESize::ExtraSmall), bNext ? Gold : Dim, true)]]
						]
					]
				];
			if (!bFounded && !bMerged)
			{
				const FText Need = NeedStar(*W, EUnlockType::Institution, D->Unlock);
				Inner = WithTip(Inner, Tip(InstName(Id), { bNext ? T(TEXT("UI.Regime.NextYearWhat")) : Need }));
			}
			ChildSlot[Inner];
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton && (bFounded || bMerged)) { Sel() = Id; Refresh(); return FReply::Handled(); }
			if (E.GetEffectingButton() == EKeys::RightMouseButton)
			{
				if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(InstitutionMenu(Id), E.GetScreenSpacePosition()); }
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(bFounded || bMerged ? EMouseCursor::Hand : EMouseCursor::Default); }
	private:
		FName Id;
		bool bFounded = false, bMerged = false, bNext = false;
	};

	TSharedRef<SWidget> Ladder(const FXWWorld& W)
	{
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		int32 TopTier = 0;   // 立到第几阶：竖轨这一段以上画金、以下画暗
		for (const FInstitutionDef& D : XWInstitutions::GetAll()) { if (XWInstitutions::WasFounded(W, Civ, D.Id)) { TopTier = FMath::Max(TopTier, D.Tier); } }
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (int32 Tier = 1; Tier <= 12; ++Tier)
		{
			// 一排两枚（第七阶四个排成 2 × 2，样张 R8）
			TSharedRef<SWrapBox> Row = SNew(SWrapBox).PreferredSize(290.f).InnerSlotPadding(FVector2D(4.f, 4.f));
			int32 N = 0;
			for (const FInstitutionDef& D : XWInstitutions::GetAll())
			{
				if (D.Tier != Tier) { continue; }
				Row->AddSlot()[SNew(SInstChip).Id(D.Id)];
				++N;
			}
			if (N == 0) { continue; }
			const FLinearColor RailCol = Tier <= TopTier ? Gold : Line2;
			Box->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 8.f, 0.f)   // 竖轨：一阶一段，连成一条
				[SNew(SBox).WidthOverride(4.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(RailCol))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[SNew(SBox).WidthOverride(58.f)[Label(XWTheme::Fmt(TEXT("UI.Regime.Tier"), TEXT("N"), Int(Tier)), Sans(ESize::ExtraSmall), Tier <= TopTier ? Gold : Dim)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 2.f)[Row]
			];
		}
		// 图例：四种状态各一个小徽章
		auto Item = [](const TSharedRef<SWidget>& Mark, const TCHAR* Key) -> TSharedRef<SWidget>
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[Mark]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(Key), Sans(ESize::ExtraSmall), Dim)];
		};
		TSharedRef<SWrapBox> Legend = SNew(SWrapBox).PreferredSize(320.f).InnerSlotPadding(FVector2D(12.f, 4.f));
		Legend->AddSlot()[Item(Picture(TEXT("seal/medring"), 16.f), TEXT("UI.Regime.LegendFounded"))];
		Legend->AddSlot()[Item(SNew(SBox).RenderOpacity(0.45f)[Picture(TEXT("seal/medring"), 16.f)], TEXT("UI.Regime.Merged"))];
		Legend->AddSlot()[Item(Picture(TEXT("seal/mednext"), 16.f), TEXT("UI.Regime.NextYear"))];
		Legend->AddSlot()[Item(Picture(TEXT("seal/medlock"), 16.f), TEXT("UI.Regime.NotUnlocked"))];
		Box->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 12.f)[Legend];   // 底下留白：滚到底不被键位行切
		return Box;
	}

	/** 一个圣职一行：圣职名（悬停俸）· 位阶 · 现任 / 空缺 */
	TSharedRef<SWidget> OfficeRow(const FXWWorld& W, FCivilizationHandle Civ, const FOfficeDef& O)
	{
		TArray<FPersonHandle> Holders;
		XWOffices::GetHolders(W, Civ, O.Id, Holders);
		const int32 Seats = XWOffices::GetSeatLimit(W, Civ, O);
		TSharedRef<SWrapBox> Who = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 2.f));
		for (FPersonHandle H : Holders)
		{
			Who->AddSlot()[PersonLink(H, Sans(ESize::M))];
			if (XWRevenue::IsDocked(W, H)) { Who->AddSlot()[Label(T(TEXT("UI.Regime.Docked")), Sans(ESize::S), Bad)]; }
		}
		if (Holders.Num() < Seats)
		{
			Who->AddSlot()[Label(XWOffices::IsKingLevel(O) ? T(TEXT("UI.Regime.WaitCourt")) : T(TEXT("UI.Regime.Vacant")), Sans(ESize::M), Bad)];
		}
		const FText Name = O.DisplayName.IsEmpty() ? FText::FromName(O.Id) : FText::FromString(O.DisplayName);
		TArray<FText> Pay;
		if (Holders.Num() > 0)
		{
			Pay.Add(XWTheme::Fmt(TEXT("UI.Regime.Salary"), TEXT("Gold"), Int(FMath::RoundToInt(XWRevenue::GetSalary(W, Holders[0]))), TEXT("Div"), Int(FMath::RoundToInt(XWRevenue::GetSalaryDivinity(W, Holders[0])))));
		}
		Pay.Add(XWTheme::Fmt(TEXT("UI.Regime.Seats"), TEXT("Used"), Int(Holders.Num()), TEXT("Cap"), Int(Seats)));
		return TableRow({ WithTip(Plain(Name, XWTheme::Text, O.bHead), Tip(Name, Pay)), Plain(GradeText(O), Dim), Who }, { 200.f, 110.f, 0.f });
	}

	/** 年度职责里「对账」下面的小表（R15） */
	TSharedRef<SWidget> Accounts(const FXWWorld& W, FCivilizationHandle Civ)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		const TArray<float> Wd = { 150.f, 90.f, 90.f, 90.f, 0.f };
		Box->AddSlot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.AccCity")), Dim), Plain(T(TEXT("UI.Regime.AccDue")), Dim), Plain(T(TEXT("UI.Regime.AccPaid")), Dim), Plain(T(TEXT("UI.Regime.AccWithheld")), Dim), Plain(T(TEXT("UI.Regime.AccGraft")), Dim) }, Wd, true)];
		TArray<FCityHandle> Cities;
		W.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const FCityRevenue* R = XWRevenue::Find(W, CH);
			if (!R) { continue; }
			const int32 Graft = GoldOf(R->Graft);
			TSharedRef<SHorizontalBox> GraftCell = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Plain(Int(Graft), Graft > 0 ? Bad : XWTheme::Text, Graft > 0)];
			if (Graft > 0 && R->Grafter.IsSet()) { GraftCell->AddSlot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)[PersonLink(R->Grafter, Sans(ESize::S))]; }
			const int32 Now = W.GetCurrentTurn();
			if (R->AmnestyUntil != INDEX_NONE && R->AmnestyUntil > Now) { GraftCell->AddSlot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Regime.AmnestyUntil"), TEXT("N"), Int(YearOf(W, R->AmnestyUntil))), Sans(ESize::S), Gold)]; }
			if (R->ReliefUntil != INDEX_NONE && R->ReliefUntil > Now) { GraftCell->AddSlot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Regime.ReliefUntil"), TEXT("N"), Int(YearOf(W, R->ReliefUntil))), Sans(ESize::S), Gold)]; }
			TArray<FText> Lines;
			Lines.Add(XWTheme::Fmt(TEXT("UI.Regime.AccTax"), TEXT("N"), Int(FMath::RoundToInt(XWRevenue::GetTaxRate(W, CH) * 100.f))));
			if (XWRevenue::IsCutOff(W, CH)) { Lines.Add(T(TEXT("UI.Regime.AccCutOff"))); }
			const FPersonHandle Gov = XWGovernor::GetGovernor(W, CH);
			if (Gov.IsSet())
			{
				const float Wr = XWRevenue::GetWithholdRate(W, Gov), Gr = XWRevenue::GetGraftRate(W, Gov);
				Lines.Add(XWTheme::Fmt(TEXT("UI.Regime.AccGovRates"), TEXT("W"), T(Wr <= 0.f ? TEXT("UI.Regime.Rate.None") : Wr < 0.15f ? TEXT("UI.Regime.Rate.Low") : TEXT("UI.Regime.Rate.High")),
					TEXT("G"), T(Gr <= 0.f ? TEXT("UI.Regime.Rate.None") : Gr < 0.15f ? TEXT("UI.Regime.Rate.Low") : TEXT("UI.Regime.Rate.High"))));
			}
			if (R->FiefSkim > 0.f) { Lines.Add(XWTheme::Fmt(TEXT("UI.Regime.AccFiefSkim"), TEXT("N"), Int(FMath::RoundToInt(R->FiefSkim)), TEXT("Who"), PersonName(W, R->FiefSkimmer))); }
			Lines.Add(XWTheme::Fmt(TEXT("UI.Regime.AccLastYear"), TEXT("Due"), Int(GoldOf(R->LastDue)), TEXT("Paid"), Int(GoldOf(R->LastPaid)), TEXT("Withheld"), Int(GoldOf(R->LastWithheld)), TEXT("Graft"), Int(GoldOf(R->LastGraft))));
			Box->AddSlot().AutoHeight()[WithTip(TableRow({ CityLink(CH, Sans(ESize::M)), Plain(Int(GoldOf(R->Due)), XWTheme::Text), Plain(Int(GoldOf(R->Paid)), XWTheme::Text), Plain(Int(GoldOf(R->Withheld)), XWTheme::Text), GraftCell }, Wd),
				Tip(CityName(W, CH), Lines))];
		}
		for (const TPair<FPersonHandle, float>& P : W.Revenue.Exposed)
		{
			const FPerson* Who = W.GetEntities().FindPerson(P.Key);
			if (!Who || Who->Civilization != Civ || P.Value <= 0.f) { continue; }
			Box->AddSlot().AutoHeight().Padding(6.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Label(T(TEXT("UI.Regime.Exposed")), Sans(ESize::S, true), Bad)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[PersonLink(P.Key, Sans(ESize::S))]
				+ SHorizontalBox::Slot().AutoWidth()[Label(XWTheme::Fmt(TEXT("UI.Regime.ExposedGold"), TEXT("N"), Int(FMath::RoundToInt(P.Value))), Sans(ESize::S), Dim)]
			];
		}
		return Box;
	}

	bool AnyGraft(const FXWWorld& W, FCivilizationHandle Civ, FCityHandle& OutCity)
	{
		TArray<FCityHandle> Cities;
		W.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities) { const FCityRevenue* R = XWRevenue::Find(W, CH); if (R && R->Graft.Get(EYieldType::Gold) > 0.f) { OutCity = CH; return true; } }
		for (const TPair<FPersonHandle, float>& P : W.Revenue.Exposed) { const FPerson* Who = W.GetEntities().FindPerson(P.Key); if (Who && Who->Civilization == Civ && P.Value > 0.f) { return true; } }
		return false;
	}

	TSharedRef<SWidget> Duties(const FXWWorld& W, FCivilizationHandle Civ, FName Inst, const TArray<FAlertLine>& Alerts, FText& OutSummary, bool& bOutRed)
	{
		TArray<FName> List;
		XWInstitutions::GetDuties(Inst, List);
		const FPersonHandle Head = XWOffices::GetHead(W, Civ, Inst);
		const FPersonHandle Doer = XWInstitutions::GetDoer(W, Civ, Inst);
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		TArray<FString> Names;
		FCityHandle GraftCity;
		bOutRed = AnyGraft(W, Civ, GraftCity) && List.Contains(FName(TEXT("Duty.Accounts")));
		for (FName Duty : List)
		{
			const FString Key = TEXT("InstitutionDuties.") + Duty.ToString();
			const FText Name = XWText::Get(*(Key + TEXT(".Name")));
			Names.Add(Name.ToString());
			const FText Desc = XWText::Has(*(Key + TEXT(".Desc"))) ? XWText::Get(*(Key + TEXT(".Desc"))) : FText::GetEmpty();
			TSharedRef<SHorizontalBox> Who = SNew(SHorizontalBox);
			if (Doer.IsSet())
			{
				Who->AddSlot().AutoWidth()[PersonLink(Doer, Sans(ESize::M))];
				if (Doer != Head) { Who->AddSlot().AutoWidth().Padding(6.f, 0.f)[Label(T(TEXT("UI.Regime.Acting")), Sans(ESize::S), Gold)]; }
			}
			else { Who->AddSlot().AutoWidth()[Label(T(TEXT("UI.Regime.NoDoer")), Sans(ESize::M), Bad)]; }
			if (Duty == FName(TEXT("Duty.PaySalaries")))
			{
				TSet<FPersonHandle> OwedSet;
				for (const FAlertLine& L : Alerts) { if (L.Kind == FName(TEXT("Arrears"))) { for (const FAlertItem& I : L.Items) { OwedSet.Add(I.Person); } } }
				TArray<FText> Owed;
				for (FPersonHandle P : OwedSet) { Owed.Add(PersonName(W, P)); }
				if (Owed.Num() > 0) { Who->AddSlot().AutoWidth().Padding(10.f, 0.f)[WithTip(Label(XWTheme::Fmt(TEXT("UI.Regime.Arrears"), TEXT("N"), Int(Owed.Num())), Sans(ESize::S, true), Bad), Tip(T(TEXT("UI.Regime.ArrearsTitle")), Owed))]; }
			}
			Box->AddSlot().AutoHeight()[TableRow({ Plain(Name, XWTheme::Text, true), Label(Desc, Sans(ESize::S), Dim, true, 230.f), Who }, { 120.f, 240.f, 0.f })];
			if (Duty == FName(TEXT("Duty.Accounts"))) { Box->AddSlot().AutoHeight().Padding(24.f, 2.f, 0.f, 8.f)[Accounts(W, Civ)]; }
		}
		if (List.Num() == 0) { Box->AddSlot().AutoHeight()[Small(T(TEXT("UI.Regime.NoDuties")))]; }
		OutSummary = bOutRed && GraftCity.IsSet() ? XWTheme::Fmt(TEXT("UI.Regime.GraftLine"), TEXT("City"), CityName(W, GraftCity))
			: bOutRed ? T(TEXT("UI.Regime.ExposedLine")) : FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep"))));
		return Box;
	}

	/** R9 抬头：左 72 徽章，右机构名、几阶与设立年份、管哪几类案 */
	static void AddInstitutionHead(const FXWWorld& W, FCivilizationHandle Civ, const FInstitutionDef* D, TSharedRef<SVerticalBox> HeadBox)
	{
		const int32 Org = XWInstitutions::GetOrganization(W, Civ, D->Id);
		const FNetOrganization* O = Org != INDEX_NONE ? XWNetwork::FindOrganization(W, FNetNode::OfOrganization(Org)) : nullptr;
		FText HeadLine = XWTheme::Fmt(TEXT("UI.Regime.InstHeadTier"), TEXT("N"), Int(D->Tier));
		if (O) { HeadLine = XWTheme::Fmt(TEXT("UI.Regime.InstHeadFounded"), TEXT("N"), Int(D->Tier), TEXT("Year"), Int(YearOf(W, O->FoundedTurn)), TEXT("City"), CityName(W, W.GetCities().GetCapitalOf(Civ))); }
		TArray<FString> Kinds;
		for (const FCaseKindDef& K : XWCases::GetKinds()) { if (K.Owners.Contains(D->Id)) { Kinds.Add(K.DisplayName.IsEmpty() ? K.Id.ToString() : K.DisplayName); } }
		// R9 抬头：左 72 徽章，右名与一行说明（样张 .hd）
		const bool bF = XWInstitutions::IsFounded(W, Civ, D->Id);
		const bool bM = !bF && XWInstitutions::WasFounded(W, Civ, D->Id);
		TSharedRef<SVerticalBox> HeadText = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(InstName(D->Id), Kai(ESize::Heading3, true), Cream)]
			+ SVerticalBox::Slot().AutoHeight()[Small(HeadLine)];
		if (Kinds.Num() > 0) { HeadText->AddSlot().AutoHeight()[Small(XWTheme::Fmt(TEXT("UI.Regime.InstCases"), TEXT("Kinds"), FText::FromString(FString::Join(Kinds, *XWText::Str(TEXT("Common.ListSep"))))), XWTheme::Text)]; }
		HeadBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(14.f, 10.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[Badge(bF, bM, !bF && !bM && XWInstitutions::IsUnlocked(W, Civ, *D), false, 72.f)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[HeadText]
				]
			]
		];
	}

	TSharedRef<SWidget> InstitutionPage(const FXWWorld& W, FCivilizationHandle Civ, const TArray<FAlertLine>& Alerts)
	{
		const FInstitutionDef* D = XWInstitutions::Find(Sel());
		TSharedRef<SVerticalBox> HeadBox = SNew(SVerticalBox);    // 抬头（跨两列）
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);   // 左列：设立效果、本机构神官、王庭、各城城主
		TSharedRef<SVerticalBox> Duty = SNew(SVerticalBox);    // 右列：年度职责（展开）
		if (D)
		{
			AddInstitutionHead(W, Civ, D, HeadBox);

			// R10 设立效果
			{
				TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
				TArray<FString> Parts;
				if (D->CentralizationAdd > 0.f) { Parts.Add(T(TEXT("UI.Regime.EffCentral")).ToString()); B->AddSlot().AutoHeight()[WithTip(Body(T(TEXT("UI.Regime.EffCentral"))), Tip(T(TEXT("UI.Regime.Central")), { FText::FromString(FString::Printf(TEXT("+%.2f"), D->CentralizationAdd)) }))]; }
				if (D->PolicySlots > 0) { const FText S = XWTheme::Fmt(TEXT("UI.Regime.EffSlots"), TEXT("N"), Int(D->PolicySlots)); Parts.Add(S.ToString()); B->AddSlot().AutoHeight()[Body(S)]; }
				for (FName R : D->Replaces) { const FText S = XWTheme::Fmt(TEXT("UI.Regime.EffReplaces"), TEXT("Inst"), InstName(R)); Parts.Add(S.ToString()); B->AddSlot().AutoHeight()[Body(S)]; }
				for (FName Seg : D->CourtSegments)
				{
					const FString Key = TEXT("CourtSegments.") + Seg.ToString() + TEXT(".Name");
					B->AddSlot().AutoHeight()[Body(XWTheme::Fmt(TEXT("UI.Regime.EffSegment"), TEXT("Seg"), XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromName(Seg)))];
				}
				if (Parts.Num() == 0) { B->AddSlot().AutoHeight()[Small(T(TEXT("UI.Regime.EffNone")))]; }
				Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.BlockEffects")), FText::FromString(FString::Join(Parts, TEXT(" · "))), false, false, B, TEXT("city/y-div"))];
			}
			// R11 本机构神官
			{
				TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
				int32 Used = 0, Cap = 0;
				for (const FOfficeDef& Of : XWOffices::GetAll())
				{
					if (Of.Institution != D->Id) { continue; }
					B->AddSlot().AutoHeight()[OfficeRow(W, Civ, Of)];
					TArray<FPersonHandle> H; XWOffices::GetHolders(W, Civ, Of.Id, H);
					Used += H.Num(); Cap += XWOffices::GetSeatLimit(W, Civ, Of);
				}
				const bool bVacant = HeadVacant(W, Civ, D->Id);
				const FPersonHandle Head = XWOffices::GetHead(W, Civ, D->Id);
				const FPersonHandle Doer = XWInstitutions::GetDoer(W, Civ, D->Id);
				const FText Sum = bVacant
					? XWTheme::Fmt(TEXT("UI.Regime.StaffVacant"), TEXT("Who"), PersonName(W, Doer), TEXT("Used"), Int(Used), TEXT("Cap"), Int(Cap))
					: XWTheme::Fmt(TEXT("UI.Regime.StaffHead"), TEXT("Who"), PersonName(W, Head), TEXT("Used"), Int(Used), TEXT("Cap"), Int(Cap));
				Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.BlockStaff")), Sum, bVacant, bVacant, B, TEXT("icon/ic-person"))];
			}
		}
		// R12 王庭
		{
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			int32 N = 0;
			for (const FOfficeDef& Of : XWOffices::GetAll()) { if (Of.Institution.IsNone() && XWOffices::IsOfficeOpen(W, Civ, Of)) { B->AddSlot().AutoHeight()[OfficeRow(W, Civ, Of)]; ++N; } }
			Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.BlockCourt")), XWTheme::Fmt(TEXT("UI.Regime.CourtSum"), TEXT("Vacant"), Int(CountVacancies(W, Civ, FName(), true)), TEXT("N"), Int(N)), false, false, B, TEXT("icon/ic-crown"))];
		}
		// R13 各城城主
		{
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			TArray<FCityHandle> Cities;
			W.GetCities().GetCitiesOf(Civ, Cities);
			int32 Away = 0;
			for (FCityHandle CH : Cities)
			{
				const FPersonHandle G = XWGovernor::GetGovernor(W, CH);
				const bool bHere = !G.IsSet() || XWGovernor::IsGovernorPresent(CH, W);
				Away += !bHere;
				B->AddSlot().AutoHeight()[TableRow({ CityLink(CH, Sans(ESize::M)), PersonLink(G, Sans(ESize::M)), Plain(bHere ? FText::GetEmpty() : T(TEXT("UI.Regime.NotInCity")), Bad, true) }, { 200.f, 220.f, 0.f })];
			}
			Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.BlockGovernors")), Away > 0 ? XWTheme::Fmt(TEXT("UI.Regime.GovAway"), TEXT("N"), Int(Away)) : T(TEXT("UI.Regime.GovAllHere")), Away > 0, false, B, TEXT("city/line-Domain"))];
		}
		// R14 年度职责
		if (D)
		{
			FText Sum; bool bRed = false;
			TSharedRef<SWidget> B = Duties(W, Civ, D->Id, Alerts, Sum, bRed);
			Duty->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.BlockDuties")), Sum, bRed, true, B, TEXT("nav/errands"))];
		}

		// 正文分两列（样张 R9：左 440 放四块，右边放展开的年度职责）
		TSharedRef<SHorizontalBox> Cols = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(D ? 440.f : 900.f)[Right]];
		if (D) { Cols->AddSlot().FillWidth(1.f).Padding(14.f, 0.f, 0.f, 0.f)[Duty]; }
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(375.f)[SNew(SScrollBox) + SScrollBox::Slot()[Ladder(W)]]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(18.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[HeadBox] + SVerticalBox::Slot().AutoHeight()[Cols]]];
	}

	// --- 页二 · 国策 ---------------------------------------------------------

	/** 空槽的虚线卡（样张 .pol.empty：虚线 Line 色框、半透明凹底） */
	class SDashedCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDashedCard) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs) { ChildSlot[InArgs._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f Sz = FVector2f(Geo.GetLocalSize());
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, Sz, FLinearColor(Ink2.R, Ink2.G, Ink2.B, 0.6f));
			PaintDashedRect(Out, Layer + 1, Geo, FVector2f(1.5f, 1.5f), Sz - FVector2f(3.f, 3.f), XWTheme::Line, 6.f);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
	};

	TSharedRef<SWidget> PolicySlot(const FXWWorld& W, FCivilizationHandle Civ, const FPolicyHold* Hold, FName Pushing, int32 Stage, int32 Blocked)
	{
		TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
		if (Hold)
		{
			const FPolicyDef* D = XWPolicies::Find(Hold->Id);
			const int32 Years = FMath::Max(0, YearOf(W, W.GetCurrentTurn()) - YearOf(W, Hold->Turn));
			const EPolicyResult R = XWPolicies::CanRevoke(W, Civ, Hold->Id);
			const FText Age = R == EPolicyResult::TooSoon && D
				? XWTheme::Fmt(TEXT("UI.Regime.HeldMin"), TEXT("N"), Int(Years), TEXT("Min"), Int(FMath::CeilToInt(D->MinYears)))
				: XWTheme::Fmt(TEXT("UI.Regime.HeldFree"), TEXT("N"), Int(Years));
			B->AddSlot().AutoHeight()[Label(D ? FText::FromString(D->DisplayName) : FText::FromName(Hold->Id), Kai(ESize::L, true), Cream)];
			B->AddSlot().AutoHeight()[Small(Age, Gold)];
			if (D)
			{
				B->AddSlot().AutoHeight().Padding(0.f, 4.f)[Label(FText::FromString(D->Description), Sans(ESize::S), XWTheme::Text, true, 210.f)];
				if (D->Gainers.Num() > 0) { B->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Regime.Gainers"), TEXT("Who"), StakeList(D->Gainers)), Sans(ESize::S), Good, true, 210.f)]; }
				if (D->Losers.Num() > 0) { B->AddSlot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Regime.Losers"), TEXT("Who"), StakeList(D->Losers)), Sans(ESize::S), Bad, true, 210.f)]; }
			}
		}
		else if (!Pushing.IsNone())
		{
			const FPolicyDef* D = XWPolicies::Find(Pushing);
			B->AddSlot().AutoHeight()[Label(T(TEXT("UI.Regime.Pushing")), Sans(ESize::S, true), Gold)];
			B->AddSlot().AutoHeight()[Label(D ? FText::FromString(D->DisplayName) : FText::FromName(Pushing), Kai(ESize::L, true), Cream)];
			B->AddSlot().AutoHeight()[Small(XWTheme::Fmt(TEXT("UI.Regime.PushProgress"), TEXT("Stage"), Int(Stage), TEXT("Blocked"), Int(Blocked)))];
		}
		else
		{
			TSharedRef<SVerticalBox> E = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(T(TEXT("UI.Regime.EmptySlot")), Kai(ESize::ExtraLarge, true), Dim)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
				[SNew(STextBlock).Text(T(TEXT("UI.Regime.EmptySlotHow"))).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(Dim)).WrapTextAt(220.f).Justification(ETextJustify::Center)];
			return SNew(SBox).WidthOverride(250.f).HeightOverride(200.f)[SNew(SDashedCard)[SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[E]]];
		}
		return SNew(SBox).WidthOverride(250.f).MinDesiredHeight(200.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink).Padding(2.f)
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel2).Padding(FMargin(14.f, 12.f)).HAlign(HAlign_Center)[B]]
			];
	}

	TSharedRef<SWidget> PolicyPage(const FXWWorld& W, FCivilizationHandle Civ)
	{
		const FCivilization* C = W.GetEntities().FindCivilization(Civ);
		const int32 Slots = XWRegime::GetPolicySlots(W, Civ);
		int32 Stage = 0, Blocked = 0;
		const FName Pushing = XWPolicies::GetPushing(W, Civ, &Stage, &Blocked);
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(12.f, 8.f));
		int32 Used = 0;
		bool bPushShown = Pushing.IsNone();
		for (int32 I = 0; I < Slots; ++I)
		{
			const FPolicyHold* Hold = C && C->Regimes.Policies.IsValidIndex(I) ? &C->Regimes.Policies[I] : nullptr;
			if (Hold) { ++Used; Row->AddSlot()[PolicySlot(W, Civ, Hold, NAME_None, 0, 0)]; continue; }
			if (!bPushShown) { bPushShown = true; Row->AddSlot()[PolicySlot(W, Civ, nullptr, Pushing, Stage, Blocked)]; continue; }
			Row->AddSlot()[PolicySlot(W, Civ, nullptr, NAME_None, 0, 0)];
		}
		// 槽的悬停：基础 · 机构 · 效果；谋划名额（R21）
		const int32 Base = W.RegimeParams.PolicyBaseSlots;
		TArray<FText> SlotLines = { XWTheme::Fmt(TEXT("UI.Regime.SlotBase"), TEXT("N"), Int(Base)) };
		int32 FromInst = 0;
		for (const FInstitutionDef& D : XWInstitutions::GetAll())
		{
			if (D.PolicySlots <= 0 || !XWInstitutions::WasFounded(W, Civ, D.Id)) { continue; }
			FromInst += D.PolicySlots;
			SlotLines.Add(XWTheme::Fmt(TEXT("UI.Regime.SlotInst"), TEXT("Inst"), InstName(D.Id), TEXT("N"), Int(D.PolicySlots)));
		}
		if (Slots - Base - FromInst != 0) { SlotLines.Add(XWTheme::Fmt(TEXT("UI.Regime.SlotEffects"), TEXT("N"), Int(Slots - Base - FromInst))); }
		SlotLines.Add(XWTheme::Fmt(TEXT("UI.Regime.SchemeSlots"), TEXT("N"), Int(XWRegime::GetSchemeSlots(W, Civ))));

		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()[WithTip(Label(XWTheme::Fmt(TEXT("UI.Regime.SlotsTitle"), TEXT("Used"), Int(Used), TEXT("Cap"), Int(Slots)), Kai(ESize::L, true), Cream), Tip(T(TEXT("UI.Regime.SlotsName")), SlotLines))];
		Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 12.f)[Row];

		bool bFirstOpen = true;
		TSharedRef<SVerticalBox> GCols[3] = { SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox) };
		int32 GI = 0;
		for (const TCHAR* G : Groups)
		{
			const FName Group(G);
			TArray<const FPolicyDef*> In;
			for (const FPolicyDef& D : XWPolicies::GetAll()) { if (D.Group == Group) { In.Add(&D); } }
			if (In.Num() == 0) { continue; }
			const FPolicyDef* Held = nullptr;
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (const FPolicyDef* D : In)
			{
				const bool bHeld = C && C->Regimes.Policies.ContainsByPredicate([D](const FPolicyHold& H) { return H.Id == D->Id; });
				if (bHeld) { Held = D; }
				FText Tag; FLinearColor Col = Dim;
				if (bHeld) { Tag = T(TEXT("UI.Regime.TagEnacted")); Col = Good; }
				else if (D->Id == Pushing) { Tag = T(TEXT("UI.Regime.Pushing")); Col = Gold; }
				else if (!XWPolicies::IsUnlocked(W, Civ, *D)) { Tag = NeedStar(W, EUnlockType::Policy, D->Id); Col = OffText; }
				else if (XWPolicies::CanEnact(W, Civ, D->Id) == EPolicyResult::GroupTaken) { Tag = T(TEXT("UI.Regime.TagGroupTaken")); }
				TArray<FText> Lines = { FText::FromString(D->Description) };
				if (D->Gainers.Num() > 0 || D->Losers.Num() > 0) { Lines.Add(XWTheme::Fmt(TEXT("UI.Regime.StakesLine"), TEXT("Gain"), StakeList(D->Gainers), TEXT("Lose"), StakeList(D->Losers))); }
				const FText Name = FText::FromString(D->DisplayName);
				B->AddSlot().AutoHeight()[WithTip(TableRow({ Plain(Name, bHeld ? Cream : XWTheme::Text, bHeld), Plain(Tag, Col) }, { 150.f, 0.f }), Tip(Name, Lines))];
			}
			const FText GName = XWText::Get(*(FString(TEXT("PolicyGroups.")) + G + TEXT(".Name")));
			const FText Sum = Held ? XWTheme::Fmt(TEXT("UI.Regime.GroupHeld"), TEXT("Name"), FText::FromString(Held->DisplayName), TEXT("N"), Int(In.Num()))
				: XWTheme::Fmt(TEXT("UI.Regime.GroupNone"), TEXT("N"), Int(In.Num()));
			const bool bOpen = Held && bFirstOpen;
			if (bOpen) { bFirstOpen = false; }
			GCols[GI % 3]->AddSlot().AutoHeight()[Fold(GName, Sum, false, bOpen, B, TEXT("icon/g-docs"))];
			++GI;
		}
		TSharedRef<SHorizontalBox> Grid = SNew(SHorizontalBox);
		for (int32 K = 0; K < 3; ++K) { Grid->AddSlot().FillWidth(1.f).Padding(K > 0 ? 12.f : 0.f, 0.f, 0.f, 0.f)[GCols[K]]; }
		Box->AddSlot().AutoHeight()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(10.f, 10.f, 10.f, 4.f))[Grid]]
		];
		return SNew(SScrollBox) + SScrollBox::Slot()[Box];
	}

	// --- 页三 · 朋党与领主 ---------------------------------------------------

	/** R31 朋党：不满高的在前，一党一个折叠块 */
	static TSharedRef<SVerticalBox> FactionsColumn(const FXWWorld& W, FCivilizationHandle Civ, const TSet<int32>& NearFull)
	{
		TArray<const FFactionState*> Mine;
		for (const FFactionState& F : W.Factions.List) { if (F.Civ == Civ) { Mine.Add(&F); } }
		Mine.Sort([&W](const FFactionState& A, const FFactionState& B) { return XWFactions::GetDiscontent(W, A.Org) > XWFactions::GetDiscontent(W, B.Org); });
		TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
		Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[GoldHeading(T(TEXT("UI.Regime.FactionsTitle")))];
		for (int32 I = 0; I < Mine.Num(); ++I)
		{
			const FFactionState& F = *Mine[I];
			const FNetOrganization* O = XWNetwork::FindOrganization(W, FNetNode::OfOrganization(F.Org));
			const float Disc = XWFactions::GetDiscontent(W, F.Org);
			const bool bNear = NearFull.Contains(F.Org) || F.Petition != INDEX_NONE;
			TArray<FPersonHandle> Members;
			XWFactions::GetMembers(W, F.Org, Members);
			TArray<FText> AllNames;
			for (FPersonHandle M : Members) { AllNames.Add(PersonName(W, M)); }
			TSharedRef<SWrapBox> Few = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8.f, 2.f));   // 名字带家名时一行放不下三个，整名折到下一行（原来横排被栏宽切掉）
			for (int32 K = 0; K < FMath::Min(3, Members.Num()); ++K) { Few->AddSlot()[PersonLink(Members[K], Sans(ESize::M))]; }
			if (Members.Num() > 3) { Few->AddSlot()[WithTip(Label(XWTheme::Fmt(TEXT("UI.Regime.AndMore"), TEXT("N"), Int(Members.Num())), Sans(ESize::S), Dim), Tip(T(TEXT("UI.Regime.Members")), AllNames))]; }
			const FText Word = DiscontentWord(Disc, NearFull.Contains(F.Org));
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.FHead")), Dim), PersonLink(XWFactions::GetHead(W, F.Org), Sans(ESize::M)) }, { 90.f, 0.f })]
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.Members")), Dim), Few }, { 90.f, 0.f })]
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.Discontent")), Dim),
					WithTip(SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(Disc / 100.f, bNear ? Red : Gold, 200.f)] + SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Plain(Word, bNear ? Bad : XWTheme::Text, bNear)],
						Tip(T(TEXT("UI.Regime.Discontent")), { XWTheme::Fmt(TEXT("UI.Regime.DiscApprox"), TEXT("N"), Int(FMath::RoundToInt(Disc))), T(TEXT("UI.Regime.DiscWhat")) })) }, { 90.f, 0.f })]
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.Claimant")), Dim), F.Claimant.IsSet() ? PersonLink(F.Claimant, Sans(ESize::M)) : Plain(T(TEXT("UI.Regime.ClaimantNone")), Dim) }, { 90.f, 0.f })]
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.Petition")), Dim), Plain(T(F.Petition != INDEX_NONE ? TEXT("UI.Regime.PetitionSent") : TEXT("UI.Regime.PetitionNone")), F.Petition != INDEX_NONE ? Bad : XWTheme::Text) }, { 90.f, 0.f })]
				+ SVerticalBox::Slot().AutoHeight()[TableRow({ Plain(T(TEXT("UI.Regime.Backlash")), Dim),
					Plain(F.BacklashUntil != INDEX_NONE && F.BacklashUntil > W.GetCurrentTurn() ? XWTheme::Fmt(TEXT("UI.Regime.UntilYear"), TEXT("N"), Int(YearOf(W, F.BacklashUntil))) : T(TEXT("UI.Regime.None")), XWTheme::Text) }, { 90.f, 0.f })];
			const FText Name = O ? FText::FromString(O->Name) : FText::GetEmpty();
			const FText Sum = XWTheme::Fmt(TEXT("UI.Regime.FactionSum"), TEXT("State"), bNear ? T(TEXT("UI.Regime.FactionNear")) : T(TEXT("UI.Regime.FactionCalm")), TEXT("N"), Int(Members.Num()), TEXT("Power"), PowerWord(XWFactions::GetPower(W, F.Org)));
			Left->AddSlot().AutoHeight()[Fold(Name, Sum, bNear, I == 0, B, TEXT("alert/faction"))];
		}
		if (Mine.Num() == 0) { Left->AddSlot().AutoHeight()[Small(T(TEXT("UI.Regime.NoFactions")))]; }
		return Left;
	}

	TSharedRef<SWidget> FactionsPage(const FXWWorld& W, FCivilizationHandle Civ, const TArray<FAlertLine>& Alerts)
	{
		TSet<int32> NearFull;
		for (const FAlertLine& L : Alerts) { if (L.Kind == FName(TEXT("FactionDiscontent"))) { for (const FAlertItem& I : L.Items) { NearFull.Add(I.Org); } } }

		// R30 王与储君
		const FPersonHandle King = XWGovernor::GetMonarch(W, Civ);
		const FPersonHandle Heir = XWNetwork::FindHolder(W, FName(TEXT("Heir")), FNetNode::Of(Civ)).AsPerson();
		TSharedRef<SWidget> TopRow = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.Regime.King")), Sans(ESize::M), Dim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 24.f, 0.f)[PersonLink(King, Kai(ESize::L, true))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(T(TEXT("UI.Regime.Heir")), Sans(ESize::M), Dim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
			[Heir.IsSet() ? PersonLink(Heir, Kai(ESize::L, true)) : Label(T(TEXT("UI.Regime.HeirNone")), Kai(ESize::L), Dim)];
		TSharedRef<SWidget> Top = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(14.f, 8.f))[TopRow]];

		// R31 朋党：不满高的在前
		TSharedRef<SVerticalBox> Left = FactionsColumn(W, Civ, NearFull);

		// R33 领主：封地的城 → 封君
		TArray<FCityHandle> Cities;
		W.GetCities().GetCitiesOf(Civ, Cities);
		TMap<FPersonHandle, TArray<FCityHandle>> Fiefs;
		for (FCityHandle CH : Cities) { const FPersonHandle L = XWOffices::GetFiefLord(W, CH); if (L.IsSet()) { Fiefs.FindOrAdd(L).Add(CH); } }
		TSet<FPersonHandle> Seated;
		XWOffices::GetSeated(W, Seated);
		TSharedRef<SVerticalBox> Warn = SNew(SVerticalBox), Rest = SNew(SVerticalBox);
		int32 NWarn = 0, NRest = 0, Skim = 0;
		TArray<TPair<FPersonHandle, TArray<FCityHandle>>> Lords;
		for (const TPair<FPersonHandle, TArray<FCityHandle>>& P : Fiefs) { Lords.Add(P); }
		Lords.Sort([&W](const TPair<FPersonHandle, TArray<FCityHandle>>& A, const TPair<FPersonHandle, TArray<FCityHandle>>& B) { return XWOffices::GetPeerRank(W, A.Key) > XWOffices::GetPeerRank(W, B.Key); });
		for (const TPair<FPersonHandle, TArray<FCityHandle>>& P : Lords)
		{
			const int32 Rank = XWOffices::GetPeerRank(W, P.Key);
			const FPeerageDef* Pe = XWOffices::FindPeerage(Rank);
			const FText Peer = Pe ? XWText::Get(*(TEXT("Peerages.") + Pe->Id.ToString() + TEXT(".Name"))) : T(TEXT("UI.Regime.None"));
			int32 LordSkim = 0;
			TSharedRef<SHorizontalBox> FiefCells = SNew(SHorizontalBox);
			for (FCityHandle CH : P.Value)
			{
				FiefCells->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[CityLink(CH, Sans(ESize::M))];
				if (const FCityRevenue* R = XWRevenue::Find(W, CH)) { LordSkim += FMath::RoundToInt(R->FiefSkim); }
			}
			const bool bSeated = Seated.Contains(P.Key);
			Skim += LordSkim;
			TArray<TSharedRef<SWidget>> Cells = { PersonLink(P.Key, Sans(ESize::M)), Plain(Peer, XWTheme::Text), FiefCells,
				Plain(Pe ? FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Pe->SharePct))) : FText::GetEmpty(), Dim),
				Plain(T(bSeated ? TEXT("UI.Regime.Seated") : TEXT("UI.Regime.Unseated")), bSeated ? Dim : Bad, !bSeated),
				Plain(LordSkim > 0 ? XWTheme::Fmt(TEXT("UI.Regime.Skim"), TEXT("N"), Int(LordSkim)) : FText::GetEmpty(), Bad),
				Plain(T(XWOffices::IsHereditary(W, P.Key) ? TEXT("UI.Regime.Hereditary") : TEXT("UI.Regime.NotHereditary")), Dim) };
			const TArray<float> Wd = { 120.f, 60.f, 150.f, 50.f, 60.f, 80.f, 0.f };
			if (!bSeated || LordSkim > 0) { Warn->AddSlot().AutoHeight()[TableRow(Cells, Wd)]; ++NWarn; }
			else { Rest->AddSlot().AutoHeight()[TableRow(Cells, Wd)]; ++NRest; }
		}
		int32 Lost = 0;
		if (const FCivilization* C = W.GetEntities().FindCivilization(Civ)) { for (FPersonHandle H : C->People) { Lost += XWOffices::GetPeerLost(W, Civ, H) > 0; } }
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
		Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[GoldHeading(T(TEXT("UI.Regime.LordsTitle")))];
		if (NWarn == 0) { Warn->AddSlot().AutoHeight()[Small(T(TEXT("UI.Regime.NoRecord")))]; }   // 0 人：写「没有记录」、默认收起
		if (NRest == 0) { Rest->AddSlot().AutoHeight()[Small(T(TEXT("UI.Regime.NoRecord")))]; }
		Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.LordsWarn")), NWarn == 0 ? T(TEXT("UI.Regime.NoRecord")) : XWTheme::Fmt(TEXT("UI.Regime.LordsWarnSum"), TEXT("N"), Int(NWarn), TEXT("Skim"), Int(Skim)), NWarn > 0, NWarn > 0, Warn, TEXT("city/line-Domain"))];
		Right->AddSlot().AutoHeight()[Fold(T(TEXT("UI.Regime.LordsRest")), NRest == 0 ? T(TEXT("UI.Regime.NoRecord")) : XWTheme::Fmt(TEXT("UI.Regime.LordsRestSum"), TEXT("N"), Int(NRest)), false, NRest > 0, Rest, TEXT("city/line-Domain"))];
		Right->AddSlot().AutoHeight().Padding(0.f, 4.f)[Small(XWTheme::Fmt(TEXT("UI.Regime.PeerLost"), TEXT("N"), Int(Lost)))];

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Top]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.45f)[SNew(SScrollBox) + SScrollBox::Slot()[Left]]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(18.f)]
				+ SHorizontalBox::Slot().FillWidth(0.55f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]]
			];
	}

	// --- 面板 ----------------------------------------------------------------

	class SRegime : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRegime) {}
		SLATE_END_ARGS()
		static TWeakPtr<SRegime>& Live() { static TWeakPtr<SRegime> V; return V; }
		void Construct(const FArguments&)
		{
			ChildSlot[SAssignNew(Root, SBox)];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left) { Page() = (Page() + 2) % 3; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Right) { Page() = (Page() + 1) % 3; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape) { XWC3Regime::Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		void Rebuild()
		{
			const FXWWorld* W = XWC3Court::World();
			const FCivilizationHandle Civ = XWC3Court::YogCiv();
			if (!W) { Root->SetContent(SNullWidget::NullWidget); return; }
			TArray<FAlertLine> Alerts;
			XWAlerts::Collect(*W, Civ, Alerts);

			// 页签结论（R6）
			int32 Founded = 0;
			bool bInstDot = false;
			for (const FInstitutionDef& D : XWInstitutions::GetAll()) { if (XWInstitutions::IsFounded(*W, Civ, D.Id)) { ++Founded; bInstDot |= HeadVacant(*W, Civ, D.Id); } }
			FCityHandle GraftCity;
			bInstDot |= AnyGraft(*W, Civ, GraftCity);
			int32 Factions = 0; bool bFacDot = false;
			for (const FFactionState& F : W->Factions.List) { if (F.Civ == Civ) { ++Factions; bFacDot |= F.Petition != INDEX_NONE; } }
			for (const FAlertLine& L : Alerts) { bFacDot |= L.Kind == FName(TEXT("FactionDiscontent")); }
			TArray<FCityHandle> Cities;
			W->GetCities().GetCitiesOf(Civ, Cities);
			TSet<FPersonHandle> Lords;
			for (FCityHandle CH : Cities) { const FPersonHandle L = XWOffices::GetFiefLord(*W, CH); if (L.IsSet()) { Lords.Add(L); } }
			const FText Sums[3] = {
				XWTheme::Fmt(TEXT("UI.Regime.TabInstSum"), TEXT("Founded"), Int(Founded), TEXT("Vacant"), Int(CountVacancies(*W, Civ, FName(), false) + CountVacancies(*W, Civ, FName(), true))),   // 王庭的空缺也算（否则页签 0、王庭块 4 对不上）
				XWTheme::Fmt(TEXT("UI.Regime.UsedCap"), TEXT("Used"), Int(XWPolicies::CountUsed(*W, Civ)), TEXT("Cap"), Int(XWRegime::GetPolicySlots(*W, Civ))),
				XWTheme::Fmt(TEXT("UI.Regime.TabFacSum"), TEXT("N"), Int(Factions), TEXT("Lords"), Int(Lords.Num())) };
			const bool bDots[3] = { bInstDot, false, bFacDot };
			FReadPaneArgs Pane;   // 只读面板框统一用 ReadPane
			Pane.Title = T(TEXT("UI.Regime.Title"));
			Pane.Sub = T(FlavorKeys[Page()]);
			Pane.Reads.Add(Readouts(*W, Civ));
			const TCHAR* TabIcons[3] = { TEXT("nav/church"), TEXT("icon/g-docs"), TEXT("icon/ic-chain") };
			for (int32 P = 0; P < 3; ++P)
			{
				Pane.Tabs.Add(T(PageKeys[P]));
				Pane.TabCounts.Add(Sums[P]);   // 结论写进小牌，不套页签名的宽字距
				Pane.TabIcons.Add(TabIcons[P]);
				Pane.TabDots.Add(bDots[P]);
			}
			Pane.Tab = Page();
			Pane.OnTab = [](int32 P) { Page() = P; Refresh(); };
			Pane.OnClose = FSimpleDelegate::CreateStatic(&XWC3Regime::Close);

			TSharedRef<SWidget> Content = Page() == 0 ? InstitutionPage(*W, Civ, Alerts) : Page() == 1 ? PolicyPage(*W, Civ) : FactionsPage(*W, Civ, Alerts);
			const TArray<FKeyHint> KeyRow = {
				{ FText::FromString(TEXT("← →")), T(TEXT("UI.Regime.KeySwitch")) },
				{ T(TEXT("UI.Regime.KeyLeft")), T(Page() == 0 ? TEXT("UI.Regime.KeyLeftInst") : TEXT("UI.Regime.KeyLeftFold")) },
				{ T(TEXT("UI.Regime.KeyRight")), T(TEXT("UI.Regime.KeyRightDo")) },
				{ T(TEXT("UI.Regime.KeyHover")), T(TEXT("UI.Regime.KeyHoverDo")) },
				{ FText::FromString(TEXT("Esc")), T(TEXT("UI.Regime.KeyClose")) } };

			Pane.Body = Content;
			Pane.KeyRow = KeyRow;   // 键位行在框外左下（只读面板框统一）
			Root->SetContent(ReadPane(Pane));
		}
	private:
		TSharedPtr<SBox> Root;
	};

	void Refresh()
	{
		if (TSharedPtr<SRegime> S = SRegime::Live().Pin()) { S->Rebuild(); }
	}
}

namespace XWC3Regime
{
	using namespace XWC3RegimeImpl;

	void Open(int32 InPage, FName Institution)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W || !Host.IsValid()) { return; }
		Page() = FMath::Clamp(InPage, 0, 2);
		Sel() = Institution;
		if (Sel().IsNone() || !XWInstitutions::Find(Sel()))   // 默认选内殿执事院；没立就选第一个立着的
		{
			Sel() = FName(TEXT("Inst.Chamberlain"));
			if (!XWInstitutions::IsFounded(*W, XWC3Court::YogCiv(), Sel()))
			{
				for (const FInstitutionDef& D : XWInstitutions::GetAll()) { if (XWInstitutions::IsFounded(*W, XWC3Court::YogCiv(), D.Id)) { Sel() = D.Id; break; } }
			}
		}
		if (SRegime::Live().IsValid()) { Close(); }
		TSharedRef<SRegime> S = SNew(SRegime);
		SRegime::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Panel, S);
	}

	void Close()
	{
		if (SRegime::Live().IsValid())
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
		}
		SRegime::Live().Reset();
	}
}
