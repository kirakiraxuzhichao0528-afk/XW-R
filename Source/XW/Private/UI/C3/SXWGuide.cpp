// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWGuide.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Algo/Find.h"
#include "Containers/Ticker.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"

namespace XWC3GuideImpl
{
	/** 教学表的一行（`Content/XW/Data/Tutorial.csv`） */
	struct FStep
	{
		FName Id;
		FName Group;    // Must 必走（压暗、点完才能动）· Hint 第一次碰到才出（不压暗、不拦操作）
		int32 Order = 0;
		FName Text;     // 文字键
		FName Target;   // 亮哪一项（外壳登记的控件 Id）
		FName When;     // Start 外壳打开时 · Hub 走到入口页 · NextSegment 走到下一段 · Hover 第一次悬停那一项
	};

	TArray<FStep>& Steps() { static TArray<FStep> A; return A; }
	bool& Loaded() { static bool bValue = false; return bValue; }

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FStep> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("Tutorial.csv"), { TEXT("Id"), TEXT("Group"), TEXT("Order"), TEXT("Text"), TEXT("Target"), TEXT("When") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FStep& S = Out.AddDefaulted_GetRef();
				S.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				S.Group = FName(T.Get(Row, T.FindColumn(TEXT("Group"))));
				S.Order = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Order"))));
				S.Text = FName(T.Get(Row, T.FindColumn(TEXT("Text"))));
				S.Target = FName(T.Get(Row, T.FindColumn(TEXT("Target"))));
				S.When = FName(T.Get(Row, T.FindColumn(TEXT("When"))));
				if (S.Group != FName(TEXT("Must")) && S.Group != FName(TEXT("Hint"))) { OutErrors.Add(T.Where(Row, TEXT("Group")) + TEXT(" must be Must or Hint")); }
				static const FName Whens[] = { FName(TEXT("Start")), FName(TEXT("Hub")), FName(TEXT("NextSegment")), FName(TEXT("Hover")) };
				if (!Algo::Find(Whens, S.When)) { OutErrors.Add(T.Where(Row, TEXT("When")) + TEXT(" must be Start, Hub, NextSegment or Hover")); }
				if (!XWText::Has(*S.Text.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Text")) + TEXT(" text key not found")); }
			}
			Out.StableSort([](const FStep& A, const FStep& B) { return A.Group != B.Group ? A.Group.LexicalLess(B.Group) : A.Order < B.Order; });
		}
		Steps() = MoveTemp(Out);
		Loaded() = true;
	}
	FXWDataTableRegistrar GTable(TEXT("Tutorial"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const TArray<FStep>& All()
	{
		if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("Tutorial"), E); }
		return Steps();
	}

	TAutoConsoleVariable<int32> CVarGuide(TEXT("xw.ui.guide"), 1, TEXT("C3 new-player guide (first court tutorial): 1 = on, 0 = off (the settings page hooks it up in C3 step 23)"));

	// 「已经看过」记在本机设置，不进存档
	const TCHAR* const Section = TEXT("XW.C3Guide");
	bool Seen(FName Id) { bool bSeen = false; GConfig->GetBool(Section, *Id.ToString(), bSeen, GGameUserSettingsIni); return bSeen; }
	void MarkSeen(FName Id) { GConfig->SetBool(Section, *Id.ToString(), true, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }

	TMap<FName, TWeakPtr<SWidget>>& Marks() { static TMap<FName, TWeakPtr<SWidget>> M; return M; }

	struct FSession
	{
		bool bActive = false;      // 这次临世在走教学（第一次临世，或开发命令强开）
		bool bForced = false;      // 强开：不看「已经看过」
		TArray<int32> Queue;       // 等着出的必走步（Steps 的下标）
		int32 Showing = INDEX_NONE;
		TSharedPtr<SWidget> Overlay;
		TSharedPtr<SWidget> HintCard;
		TSet<FName> DoneThisSession;
		FTSTicker::FDelegateHandle Ticker;
	};
	FSession& Session() { static FSession S; return S; }

	int32 MustCount() { int32 N = 0; for (const FStep& S : All()) { if (S.Group == FName(TEXT("Must"))) { ++N; } } return N; }
	int32 MustIndex(int32 StepIndex) { int32 N = 0; for (int32 I = 0; I < All().Num(); ++I) { if (All()[I].Group == FName(TEXT("Must"))) { ++N; if (I == StepIndex) { return N; } } } return N; }

	bool Done(const FStep& S) { return Session().DoneThisSession.Contains(S.Id) || (!Session().bForced && Seen(S.Id)); }

	/** 话条里的头像：犹格的眼 */
	TSharedRef<SWidget> YogFace(float Size)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(XWTheme::Image(TEXT("deco/yog")))];
	}

	constexpr float BarWidth = 1000.f;

	/** 必走的一步：压暗别处、只亮那一项（外面一圈金虚线框 + 一支箭），屏幕下方一条犹格的话，「下一步」 */
	class SMustOverlay : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMustOverlay) {}
			SLATE_ARGUMENT(int32, Step)
		SLATE_END_ARGS()
		void Construct(const FArguments& A);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }   // 点完才能动
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override;
		virtual bool SupportsKeyboardFocus() const override { return true; }
	private:
		int32 Step = 0;
		TSharedPtr<SWidget> Bar;
		bool TargetRect(const FGeometry& Geo, FVector2f& OutPos, FVector2f& OutSize) const;
		/** 话条平时贴屏幕下方；亮的那一项被它压住（左下的「敕令」这类）就挪到上方 */
		FMargin BarPadding() const;
	};

	void Advance();

	/** 话条：紫框、犹格的眼、名签、一句话、占位小字、第几步、「下一步」 */
	TSharedRef<SWidget> SayBar(int32 StepIndex)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FStep& S = All()[StepIndex];
		FSlateFontInfo WhoF = Kai(ESize::B, true);
		WhoF.LetterSpacing = 200;
		const int32 N = MustIndex(StepIndex), Total = MustCount();
		TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
		for (int32 I = 1; I <= Total; ++I)
		{
			Dots->AddSlot().AutoWidth().Padding(3.f, 0.f)[SNew(SBox).WidthOverride(7.f).HeightOverride(7.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(I == N ? Gold : I < N ? RedDeep : Line3))]];
		}
		TSharedRef<SWidget> Body = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x5a, 0x3a, 0x9a))).Padding(2.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x1a, 0x10, 0x22))).Padding(FMargin(26.f, 24.f, 30.f, 20.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, -6.f, 22.f, 0.f)[YogFace(100.f)]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(*S.Text.ToString()), Kai(ESize::Heading3), Cream, true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Tutorial.Placeholder")), Sans(ESize::S), Dim)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(20.f, 0.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Label(XWTheme::Fmt(TEXT("UI.Tutorial.StepOf"), TEXT("N"), XWText::Int(N), TEXT("Total"), XWText::Int(Total)), Sans(ESize::S), Dim)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 6.f, 0.f, 8.f)[Dots]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.Tutorial.Next"))).OnClicked(FSimpleDelegate::CreateStatic(&Advance))]
				]
			]
		];
		return SNew(SOverlay)
			+ SOverlay::Slot().Padding(FMargin(0.f, 16.f, 0.f, 0.f))[Body]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(150.f, 0.f, 0.f, 0.f))
			[
				SNew(SBox).HeightOverride(30.f).MinDesiredWidth(170.f)
				[SNew(SBorder).BorderImage(Ribbon(TEXT("ribbon/who"))).Padding(FMargin(22.f, 0.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Tutorial.Who")), WhoF, Cream)]]
			];
	}

	void SMustOverlay::Construct(const FArguments& A)
	{
		Step = A._Step;
		Bar = SNew(SBox).WidthOverride(BarWidth)[SayBar(Step)];
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(TAttribute<FMargin>::CreateSP(this, &SMustOverlay::BarPadding))[Bar.ToSharedRef()]
		];
	}

	FMargin SMustOverlay::BarPadding() const
	{
		const FGeometry& Mine = GetTickSpaceGeometry();
		const FVector2f S = FVector2f(Mine.GetLocalSize());
		const float Bottom = FMath::Max(0.f, S.Y - 26.f - static_cast<float>(Bar.IsValid() ? Bar->GetDesiredSize().Y : 0.0));
		FVector2f P, Z;
		if (TargetRect(Mine, P, Z))
		{
			const float L = (S.X - BarWidth) * 0.5f, R = L + BarWidth;
			if (P.X < R && P.X + Z.X > L && P.Y + Z.Y > Bottom) { return FMargin(0.f, 90.f, 0.f, 0.f); }
		}
		return FMargin(0.f, Bottom, 0.f, 0.f);
	}

	bool SMustOverlay::TargetRect(const FGeometry& Geo, FVector2f& OutPos, FVector2f& OutSize) const
	{
		const TWeakPtr<SWidget>* W = Marks().Find(All()[Step].Target);
		const TSharedPtr<SWidget> T = W ? W->Pin() : nullptr;
		if (!T.IsValid()) { return false; }
		// 两边都用 tick 空间（桌面坐标）换算：画的时候的 Geo 是窗口坐标，差一个窗口的位置
		const FGeometry& G = T->GetTickSpaceGeometry();
		const FGeometry& Mine = GetTickSpaceGeometry();
		const FVector2f A = FVector2f(Mine.AbsoluteToLocal(G.LocalToAbsolute(FVector2D::ZeroVector)));
		const FVector2f B = FVector2f(Mine.AbsoluteToLocal(G.LocalToAbsolute(G.GetLocalSize())));
		OutPos = A - FVector2f(8.f, 6.f);
		OutSize = (B - A) + FVector2f(16.f, 12.f);
		return OutSize.X > 4.f && OutSize.Y > 4.f;
	}

	int32 SMustOverlay::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		const FLinearColor Dim(0.02f, 0.01f, 0.03f, 0.78f);
		FVector2f P, Z;
		if (TargetRect(Geo, P, Z))   // 四块压暗，中间留出那一项
		{
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, FVector2f(S.X, P.Y), Dim);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, P.Y + Z.Y), FVector2f(S.X, S.Y - P.Y - Z.Y), Dim);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, P.Y), FVector2f(P.X, Z.Y), Dim);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(P.X + Z.X, P.Y), FVector2f(S.X - P.X - Z.X, Z.Y), Dim);
			XWC3::PaintDashedRect(Out, Layer + 1, Geo, P, Z, XWTheme::Gold, 6.f);
			XWC3::PaintDashedRect(Out, Layer + 1, Geo, P + FVector2f(1.f, 1.f), Z - FVector2f(2.f, 2.f), XWTheme::Gold, 6.f);
			// 箭头：在上半屏的项从下面指上去，在下半屏的从上面指下来
			const bool bUp = P.Y + Z.Y * 0.5f < S.Y * 0.5f;
			const float Cx = P.X + Z.X * 0.5f;
			const float Tip = bUp ? P.Y + Z.Y + 10.f : P.Y - 10.f, Tail = bUp ? Tip + 50.f : Tip - 50.f, Sg = bUp ? 1.f : -1.f;
			TArray<FVector2f> Shaft{ FVector2f(Cx, Tip + Sg * 4.f), FVector2f(Cx, Tail) };
			FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Shaft, ESlateDrawEffect::None, XWTheme::Gold, true, 4.f);
			TArray<FVector2f> Head{ FVector2f(Cx - 14.f, Tip + Sg * 16.f), FVector2f(Cx, Tip), FVector2f(Cx + 14.f, Tip + Sg * 16.f) };
			FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Head, ESlateDrawEffect::None, XWTheme::Gold, true, 4.f);
		}
		else
		{
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, Dim);
		}
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
	}

	FReply SMustOverlay::OnKeyDown(const FGeometry&, const FKeyEvent& E)
	{
		if (E.GetKey() == EKeys::Enter) { Advance(); }
		return FReply::Handled();   // 不能中途跳（Esc 也不关）
	}

	void CloseOverlay()
	{
		FSession& S = Session();
		if (S.Overlay.IsValid())
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Remove(SXWLayerHost::ELayer::Card, S.Overlay); }   // 只拿掉自己那张，不误关别人的弹卡
			S.Overlay.Reset();
		}
		S.Showing = INDEX_NONE;
	}

	void ShowNext()
	{
		FSession& S = Session();
		if (S.Showing != INDEX_NONE || S.Queue.Num() == 0) { return; }
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid() || H->HasAny(SXWLayerHost::ELayer::Modal)) { return; }   // 布告卡这类模态开着：等它关了再出（TickGuide 接着试），不叠在一起
		S.Showing = S.Queue[0];
		S.Queue.RemoveAt(0);
		S.Overlay = SNew(SMustOverlay).Step(S.Showing);
		H->Push(SXWLayerHost::ELayer::Card, S.Overlay.ToSharedRef());
	}

	void Advance()
	{
		FSession& S = Session();
		if (S.Showing == INDEX_NONE) { return; }
		const FStep& St = All()[S.Showing];
		S.DoneThisSession.Add(St.Id);
		MarkSeen(St.Id);
		CloseOverlay();
		ShowNext();
	}

	void Enqueue(FName When)
	{
		FSession& S = Session();
		if (!S.bActive) { return; }
		for (int32 I = 0; I < All().Num(); ++I)
		{
			const FStep& St = All()[I];
			if (St.Group == FName(TEXT("Must")) && St.When == When && !Done(St) && !S.Queue.Contains(I) && S.Showing != I) { S.Queue.Add(I); }
		}
		ShowNext();
	}

	/** 第一次碰到才出的提示：那一项旁边一张小卡（不压暗、不拦操作），「知道了」之后不再出 */
	void ShowHint(const FStep& St)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FSession& S = Session();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		const TWeakPtr<SWidget>* W = Marks().Find(St.Target);
		const TSharedPtr<SWidget> Target = W ? W->Pin() : nullptr;
		if (!H.IsValid() || !Target.IsValid() || S.HintCard.IsValid() || S.Showing != INDEX_NONE) { return; }
		S.DoneThisSession.Add(St.Id);
		const FName Id = St.Id;
		auto Ack = [Id]()
		{
			MarkSeen(Id);
			FSession& Ss = Session();
			if (Ss.HintCard.IsValid()) { if (TSharedPtr<SXWLayerHost> Hh = SXWLayerHost::Get(false)) { Hh->CloseTips(1); Hh->CloseMenu(); Hh->Remove(SXWLayerHost::ELayer::Card, Ss.HintCard); } }
			Ss.HintCard.Reset();
		};
		TSharedRef<SWidget> Card = SNew(SBox).WidthOverride(372.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x6a, 0x4a, 0xb0))).Padding(2.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x1a, 0x10, 0x22))).Padding(FMargin(18.f, 16.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 14.f, 0.f)[YogFace(42.f)]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(*St.Text.ToString()), Sans(ESize::B, true), Cream, true)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 8.f)[Label(XWText::Get(TEXT("UI.Tutorial.PlaceholderShort")), Sans(ESize::ExtraSmall), Dim)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(SButtonC3).Kind(EButton::Second).Width(96.f).Text(XWText::Get(TEXT("UI.Tutorial.GotIt"))).OnClicked(FSimpleDelegate::CreateLambda(Ack))]
					]
				]
			]
		];
		// 放在那一项上面（放不下就下面），左右夹在屏里
		const FGeometry& G = Target->GetTickSpaceGeometry();
		Card->SlatePrepass(1.f);
		const FVector2D Sz = Card->GetDesiredSize();
		TSharedRef<SCanvas> Canvas = SNew(SCanvas).Visibility(EVisibility::SelfHitTestInvisible);
		S.HintCard = SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible)[Canvas];
		H->Push(SXWLayerHost::ELayer::Card, S.HintCard.ToSharedRef(), /*bDim*/ false);   // 教学表：提示卡不压暗
		H->SetKeyPassThrough(S.HintCard.ToSharedRef());   // 不拦操作：键照样给下面那一页
		const FGeometry& CG = Canvas->GetTickSpaceGeometry();
		FVector2D Top = CG.AbsoluteToLocal(G.LocalToAbsolute(FVector2D(0.0, 0.0)));
		FVector2D Bottom = CG.AbsoluteToLocal(G.LocalToAbsolute(FVector2D(0.0, G.GetLocalSize().Y)));
		if (CG.GetLocalSize().X < 1.0)   // 刚挂上还没排过版：按设计分辨率估（宿主把短边缩到 900）
		{
			const TSharedPtr<SXWLayerHost> Hh = SXWLayerHost::Get(false);
			const FGeometry& HG = Hh->GetTickSpaceGeometry();
			const float K = HG.GetLocalSize().Y > 1.f ? 900.f / HG.GetLocalSize().Y : 1.f;
			Top = HG.AbsoluteToLocal(G.LocalToAbsolute(FVector2D(0.0, 0.0))) * K;
			Bottom = HG.AbsoluteToLocal(G.LocalToAbsolute(FVector2D(0.0, G.GetLocalSize().Y))) * K;
		}
		FVector2D Pos(Top.X, Top.Y - Sz.Y - 14.0);
		if (Pos.Y < 64.0) { Pos.Y = Bottom.Y + 14.0; }
		Pos.X = FMath::Max(8.0, Pos.X);
		Canvas->AddSlot().Position(Pos).Size(Sz)[Card];
	}

	void Hint(FName When, FName Target = NAME_None)
	{
		FSession& S = Session();
		if (!S.bActive) { return; }
		for (const FStep& St : All())
		{
			if (St.Group == FName(TEXT("Hint")) && St.When == When && (Target.IsNone() || St.Target == Target) && !Done(St)) { ShowHint(St); return; }
		}
	}

	/** 每帧：悬停提示看登记的控件；临世散了就收摊 */
	bool TickGuide(float)
	{
		FSession& S = Session();
		const FXWWorld* W = XWC3Court::World();
		const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (S.HintCard.IsValid() && !(H.IsValid() && H->Contains(SXWLayerHost::ELayer::Card, S.HintCard))) { S.HintCard.Reset(); }   // 小卡被清屏拿掉了
		if (S.Showing != INDEX_NONE && !(H.IsValid() && H->Contains(SXWLayerHost::ELayer::Card, S.Overlay)))   // 压暗层被清屏拿掉了（外壳重开）：这一步放回队首重出
		{
			const int32 Step = S.Showing;
			S.Overlay.Reset();
			S.Showing = INDEX_NONE;
			if (S.bActive) { S.Queue.Insert(Step, 0); ShowNext(); }
		}
		if (!S.bActive) { return true; }
		if (!W || !XWCourtDay::IsInCourt(*W))
		{
			CloseOverlay();
			S.bActive = false;
			S.Queue.Reset();
			return true;
		}
		if (S.Showing == INDEX_NONE && S.Queue.Num() > 0) { ShowNext(); }   // 等模态关了的那一步
		for (const FStep& St : All())
		{
			if (St.Group != FName(TEXT("Hint")) || St.When != FName(TEXT("Hover")) || Done(St)) { continue; }
			const TWeakPtr<SWidget>* M = Marks().Find(St.Target);
			const TSharedPtr<SWidget> T = M ? M->Pin() : nullptr;
			if (T.IsValid() && T->IsHovered()) { ShowHint(St); break; }
		}
		return true;
	}
}

namespace XWC3Guide
{
	using namespace XWC3GuideImpl;

	void Mark(FName Id, const TSharedRef<SWidget>& Widget)
	{
		Marks().Add(Id, Widget);
	}

	TSharedPtr<SWidget> FindMark(FName Id)
	{
		const TWeakPtr<SWidget>* W = Marks().Find(Id);
		return W ? W->Pin() : TSharedPtr<SWidget>();
	}

	void Start(bool bForce)
	{
		FSession& S = Session();
		const FXWWorld* W = XWC3Court::World();
		// 外壳每次打开都从头算：上一回留下的必走步、小卡一律作废（外壳打开时清过屏，它们已不在屏上）
		CloseOverlay();
		S.HintCard.Reset();
		S.Queue.Reset();
		S.bActive = false;
		if (CVarGuide.GetValueOnGameThread() == 0 || !W || (!bForce && !XWCourtDay::IsTutorial(*W))) { return; }
		S.bActive = true;
		S.bForced = bForce;
		S.DoneThisSession.Reset();
		if (!S.Ticker.IsValid()) { S.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickGuide), 0.1f); }
		// 外壳刚挂上、还没排版：下一帧再出第一步（要量那一项的位置）
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { Enqueue(TEXT("Start")); return false; }), 0.05f);
	}

	void OnHub() { Enqueue(TEXT("Hub")); }
	void OnNextSegment() { Hint(TEXT("NextSegment")); }
	bool IsBlocking()
	{
		const FSession& S = Session();
		const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		return S.Showing != INDEX_NONE && H.IsValid() && H->Contains(SXWLayerHost::ELayer::Card, S.Overlay);   // 只认真在屏上的那一步
	}

	FString DescribeState()
	{
		const FSession& S = Session();
		const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		const bool bOnScreen = S.Showing != INDEX_NONE && H.IsValid() && H->Contains(SXWLayerHost::ELayer::Card, S.Overlay);
		return FString::Printf(TEXT("guide active %d, showing %s (on screen %d), queue %d, hint card %d"), S.bActive ? 1 : 0,
			S.Showing != INDEX_NONE ? *All()[S.Showing].Id.ToString() : TEXT("-"), bOnScreen ? 1 : 0, S.Queue.Num(), S.HintCard.IsValid() ? 1 : 0);
	}
}
