// Copyright Epic Games, Inc. All Rights Reserved.

// 星位图（规格-18）。星图自绘（OnPaint 画线、点、进度环），右栏用只读面板的折叠块；数据现拼，样子从 XWTheme / XWC3Widgets 取。

#include "UI/C3/XWC3Stars.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Fold.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Progress/ProgressTypes.h"
#include "Progress/UnlockTexts.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"
#include "World/YieldTypes.h"
#include "Game/XWGameLog.h"

namespace XWC3StarsImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const FXWWorld* W() { return XWC3Court::World(); }
	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText S(const FString& Str) { return FText::FromString(Str); }
	FText Join(const TArray<FText>& Parts, const TCHAR* Sep = TEXT(" · "))
	{
		FString Out;
		for (int32 I = 0; I < Parts.Num(); ++I) { if (I > 0) { Out += Sep; } Out += Parts[I].ToString(); }
		return S(Out);
	}
	TSharedRef<SWidget> Txt(const FText& X, ESize Size = ESize::M, const FLinearColor& Col = XWTheme::Text, bool bBold = false) { return Label(X, Sans(Size, bBold), Col); }
	TSharedRef<SWidget> Row(std::initializer_list<TSharedRef<SWidget>> Parts, float Spacing = 8.f)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		int32 I = 0;
		for (const TSharedRef<SWidget>& P : Parts) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(I++ > 0 ? Spacing : 0.f, 0.f, 0.f, 0.f)[P]; }
		return H;
	}
	TSharedRef<SWidget> TermKey(const TCHAR* Name)
	{
		const FString Base = FString(TEXT("UI.Stars.Term.")) + Name;
		const FText Word = XWText::Get(*Base), Tip = XWText::Get(*(Base + TEXT(".Tip")));
		return SNew(STerm).Text(Word).Tip([Word, Tip](int32) { FTipContent C; C.Title = Word; C.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 300.f)); return C; });
	}
	FText RankName(FName RankId)
	{
		const FString Key = TEXT("Enum.ESequenceRank.") + RankId.ToString();
		return XWText::Has(*Key) ? XWText::Get(*Key) : S(RankId.ToString());
	}
	FText NodeName(const FProgressNode* N) { return N ? S(N->DisplayName) : FText::GetEmpty(); }
	FText EraName(FName Era)
	{
		if (Era == FName(TEXT("Forbidden"))) { return T(TEXT("UI.Stars.Era.Forbidden")); }
		const FString Key = TEXT("Enum.EEra.") + Era.ToString();
		return XWText::Has(*Key) ? XWText::Get(*Key) : S(Era.ToString());
	}
	FText FuelName(EProgressTree Tree) { return T(Tree == EProgressTree::Technology ? TEXT("UI.Stars.Fuel.Technology") : TEXT("UI.Stars.Fuel.Civic")); }
	FText KindName(const FProgressNode& N)
	{
		const FString Key = FString::Printf(TEXT("UI.Stars.Kind.%s%s"), N.Tree == EProgressTree::Technology ? TEXT("Technology") : TEXT("Civic"),
			N.Kind == EProgressNodeKind::Trunk ? TEXT("Trunk") : N.Kind == EProgressNodeKind::Fruit ? TEXT("Fruit") : TEXT("Leaf"));
		return XWText::Get(*Key);
	}

	const FCivilization* Civ()
	{
		const FXWWorld* Wd = W();
		return Wd ? Wd->GetEntities().FindCivilization(XWC3Court::YogCiv()) : nullptr;
	}

	enum class EStar : uint8 { Lit, Current, Open, Locked };
	EStar StateOf(const FXWWorld& Wd, const FCivilizationProgress& P, const FProgressNode& N)
	{
		if (P.HasResearched(N.Id)) { return EStar::Lit; }
		if (P.GetCurrentResearch(N.Tree) == N.Id) { return EStar::Current; }
		return XWProgress::CanResearch(N.Id, P, Wd.GetTrees()) == EResearchResult::Ok ? EStar::Open : EStar::Locked;
	}
	FText StateName(EStar S0) { return T(S0 == EStar::Lit ? TEXT("UI.Stars.Lit") : S0 == EStar::Current ? TEXT("UI.Stars.Current") : S0 == EStar::Open ? TEXT("UI.Stars.Open") : TEXT("UI.Stars.Locked")); }
	float PerYear(const FXWWorld& Wd, EProgressTree Tree) { return XWCityYields::ComputeCivilizationYields(Wd, XWC3Court::YogCiv()).Get(GetTreeFuel(Tree)); }
	/** 约几年（每年为 0 返回 −1） */
	int32 YearsLeft(const FXWWorld& Wd, const FCivilizationProgress& P, const FProgressNode& N)
	{
		const float Y = PerYear(Wd, N.Tree);
		return Y > 0.f ? FMath::CeilToInt(FMath::Max(0.f, N.Cost - P.GetInvested(N.Id)) / Y) : -1;
	}
	/** 第一颗没点亮的前置 */
	const FProgressNode* MissingPrereq(const FXWWorld& Wd, const FCivilizationProgress& P, const FProgressNode& N)
	{
		for (FName Id : N.Prerequisites) { if (!P.HasResearched(Id)) { return Wd.GetTrees().FindNode(Id); } }
		return nullptr;
	}

	// ------------------------------------------------------------------ 选中（界面自己记）

	struct FSel
	{
		FName Star;
		FName Fruit;   // 阶的英文 Id
		TMap<FName, TSharedRef<bool>> Open;
	};
	FSel& Sel() { static FSel V; return V; }
	bool* Flag(FName Id, bool bDefault)
	{
		if (TSharedRef<bool>* F = Sel().Open.Find(Id)) { return &F->Get(); }
		return &Sel().Open.Add(Id, MakeShared<bool>(bDefault)).Get();
	}
	void Refresh();
	void SelectStar(FName Id) { Sel().Star = Id; Sel().Fruit = NAME_None; Refresh(); }
	void SelectFruit(FName Rank) { Sel().Fruit = Rank; Sel().Star = NAME_None; Refresh(); }

	// ------------------------------------------------------------------ 星图的布局（代码现算）

	struct FLayout
	{
		TMap<FName, FVector2f> Pos;
		TArray<FName> Trunk[2];          // 两条树干从下往上
		TArray<TPair<FName, FVector2f>> Fruits;   // 下 → 上：信徒 · 司祭 · 主教 · 天使 · 准神
		TArray<TPair<FText, FVector2f>> Bands;    // 时代段名与它的上沿 y、下沿 y（存在 X、Y 里）
	};

	int32 BandOf(FName Era)
	{
		if (Era == FName(TEXT("Ancient"))) { return 0; }
		if (Era == FName(TEXT("Classical"))) { return 1; }
		if (Era == FName(TEXT("Steam"))) { return 2; }
		return 3;   // 禁忌之学与众神并一段（照样张）
	}

	FLayout MakeLayout(const FProgressTreeSet& Trees, const FVector2f& Size)
	{
		FLayout L;
		const float Top = 22.f, Bottom = Size.Y - 34.f;
		const float X[2] = { Size.X * 0.32f, Size.X * 0.68f }, Mid = Size.X * 0.5f;
		const TArray<FProgressNode>& All = Trees.GetAllNodes();
		// 树干：按前置一颗接一颗（第一个前置是挂点）
		TMap<FName, int32> Depth;
		TFunction<int32(FName, int32)> DepthOf = [&](FName Id, int32 Guard) -> int32
		{
			if (const int32* D = Depth.Find(Id)) { return *D; }
			const FProgressNode* N = Trees.FindNode(Id);
			int32 D = 0;
			if (N && Guard < 64 && N->Prerequisites.Num() > 0) { D = DepthOf(N->Prerequisites[0], Guard + 1) + 1; }
			Depth.Add(Id, D);
			return D;
		};
		int32 PerBand[4][2] = {};
		for (const FProgressNode& N : All)
		{
			if (N.Kind != EProgressNodeKind::Trunk) { continue; }
			const int32 Tr = N.Tree == EProgressTree::Technology ? 0 : 1;
			L.Trunk[Tr].Add(N.Id);
			++PerBand[BandOf(N.Era)][Tr];
		}
		for (int32 Tr = 0; Tr < 2; ++Tr)
		{
			L.Trunk[Tr].StableSort([&](FName A, FName B)
			{
				const FProgressNode* NA = Trees.FindNode(A);
				const FProgressNode* NB = Trees.FindNode(B);
				const int32 BA = BandOf(NA->Era), BB = BandOf(NB->Era);
				return BA != BB ? BA < BB : DepthOf(A, 0) < DepthOf(B, 0);
			});
		}
		// 时代带：按各段颗数分高
		int32 Count[4];
		int32 Total = 0;
		for (int32 B = 0; B < 4; ++B) { Count[B] = FMath::Max(1, FMath::Max(PerBand[B][0], PerBand[B][1])); Total += Count[B]; }
		float BandLow[4], BandHigh[4];
		float Y = Bottom;
		const FName BandEra[4] = { TEXT("Ancient"), TEXT("Classical"), TEXT("Steam"), TEXT("Forbidden") };
		for (int32 B = 0; B < 4; ++B)
		{
			const float H = (Bottom - Top) * Count[B] / FMath::Max(1, Total);
			BandLow[B] = Y;
			BandHigh[B] = Y - H;
			Y -= H;
			const FText Name = B == 3 ? Join({ EraName(TEXT("Forbidden")), EraName(TEXT("Gods")) }) : EraName(BandEra[B]);
			L.Bands.Add({ Name, FVector2f(BandHigh[B], BandLow[B]) });
		}
		for (int32 Tr = 0; Tr < 2; ++Tr)
		{
			int32 Seen[4] = {};
			for (FName Id : L.Trunk[Tr])
			{
				const int32 B = BandOf(Trees.FindNode(Id)->Era);
				const int32 I = Seen[B]++;
				const float H = BandLow[B] - BandHigh[B];
				L.Pos.Add(Id, FVector2f(X[Tr], BandLow[B] - (I + 0.5f) * H / Count[B]));
			}
		}
		// 树枝：贴挂点，树叶树枝往外、果实树枝往中间，同一挂点的一根接一根往外排、上下交替
		TMap<FName, int32> Used;   // 挂点 → 这一侧已挂几根（外侧 / 内侧分开记）
		for (int32 Pass = 0; Pass < 8; ++Pass)
		{
			bool bAny = false;
			for (const FProgressNode& N : All)
			{
				if (N.Kind == EProgressNodeKind::Trunk || L.Pos.Contains(N.Id) || N.Prerequisites.Num() == 0) { continue; }
				const FVector2f* A = L.Pos.Find(N.Prerequisites[0]);
				if (!A) { continue; }
				const int32 Tr = N.Tree == EProgressTree::Technology ? 0 : 1;
				const float Out = Tr == 0 ? -1.f : 1.f;
				const float Side = N.Kind == EProgressNodeKind::Fruit ? -Out : Out;
				const FName Key(*FString::Printf(TEXT("%s.%d"), *N.Prerequisites[0].ToString(), Side > 0.f ? 1 : 0));
				const int32 K = Used.FindOrAdd(Key)++;
				// 朝果实一列伸的树枝：截到果实列外缘再留 10（果实列半宽 45），放不下就换一层；同一挂点上下交替错开 9、19……
				const bool bInward = (Side > 0.f) == (A->X < Mid);
				const float Room = bInward ? FMath::Abs(Mid - A->X) - 55.f - 30.f : 1000.f;
				const int32 PerRow = FMath::Max(1, FMath::FloorToInt(Room / 22.f) + 1);
				const int32 Col = K % PerRow, Layer0 = K / PerRow;
				const float DY = (K % 2 == 0 ? -1.f : 1.f) * (9.f + 10.f * Layer0);
				const FVector2f P = *A + FVector2f(Side * (30.f + 22.f * Col), DY);
				L.Pos.Add(N.Id, FVector2f(FMath::Clamp(P.X, 12.f, Size.X - 12.f), P.Y));
				bAny = true;
			}
			if (!bAny) { break; }
		}
		// 果实一列
		const TArray<FProgressFruit>& Fr = Trees.GetFruits();
		for (int32 I = 0; I < Fr.Num(); ++I)
		{
			const float FY = Bottom - (I + 0.5f) * (Bottom - Top) / FMath::Max(1, Fr.Num());
			L.Fruits.Add({ Fr[I].Rank, FVector2f(Mid, FY) });
		}
		return L;
	}

	// ------------------------------------------------------------------ 小图（星图、图例、抬头共用；照 25 页的符号画，不另出贴图）

	void PaintDiscAt(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float R, const FLinearColor& Col)
	{
		TArray<FVector2f> Pts;
		for (int32 I = 0; I < 20; ++I) { const float A = 2.f * PI * I / 20.f; Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
		XWC3::PaintPolygon(Out, Layer, Geo, Pts, Col);
	}
	/** 圆环：Frac < 1 画一段弧（从正上方顺时针）；bDashed 虚线 */
	void PaintRingAt(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float R, const FLinearColor& Col, float Thick, float Frac, bool bDashed)
	{
		const int32 Seg = 24;
		const int32 N = FMath::Max(1, FMath::RoundToInt(Seg * Frac));
		for (int32 I = 0; I < N; ++I)
		{
			if (bDashed && I % 2 == 1) { continue; }
			const float A0 = -PI * 0.5f + 2.f * PI * I / Seg, A1 = -PI * 0.5f + 2.f * PI * (I + 1) / Seg;
			TArray<FVector2f> Ln = { C + FVector2f(FMath::Cos(A0), FMath::Sin(A0)) * R, C + FVector2f(FMath::Cos(A1), FMath::Sin(A1)) * R };
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, Col, true, Thick);
		}
	}
	/** 果实（样张 25 .fr：40 × 46 的果形 + 果柄）：C 是果身中心，Scale 1 = 原大；结了红身金边绿柄，没结暗身灰边 */
	void PaintFruit(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float Scale, bool bRipe)
	{
		const FLinearColor Edge = bRipe ? Gold : FLinearColor::FromSRGBColor(FColor(0x5b, 0x50, 0x60));
		const FLinearColor Body = bRipe ? RedDeep : XWTheme::Slot;
		const FLinearColor Stem = bRipe ? FLinearColor::FromSRGBColor(FColor(0x8f, 0xbf, 0x6a)) : Edge;
		auto Shape = [&C, Scale](float Grow)
		{
			TArray<FVector2f> Pts;
			for (int32 I = 0; I < 24; ++I)
			{
				const float A = 2.f * PI * I / 24.f, Sn = FMath::Sin(A);
				const float Narrow = Sn < 0.f ? 1.f + 0.22f * Sn : 1.f;   // 上头收窄
				Pts.Add(C + FVector2f((16.f + Grow) * FMath::Cos(A) * Narrow, (17.f + Grow) * Sn) * Scale);
			}
			return Pts;
		};
		XWC3::PaintPolygon(Out, Layer, Geo, Shape(2.2f), Edge);
		XWC3::PaintPolygon(Out, Layer + 1, Geo, Shape(0.f), Body);
		const FVector2f Top = C + FVector2f(0.f, -17.f) * Scale;
		TArray<FVector2f> Ln = { Top, Top + FVector2f(2.f, -5.f) * Scale, Top + FVector2f(8.f, -8.f) * Scale };
		FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, Stem, true, 2.4f * Scale);
	}

	/** 图例与抬头的小图 */
	enum class EGlyph : uint8 { Trunk, Leaf, FruitBranch, Lit, Current, OpenStar, Locked, FruitRipe, FruitUnripe };
	class SGlyph : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGlyph) : _Glyph(EGlyph::Lit), _Size(14.f), _Tint(FLinearColor::White), _bMedal(false) {}
			SLATE_ARGUMENT(EGlyph, Glyph)
			SLATE_ARGUMENT(float, Size)
			SLATE_ARGUMENT(FLinearColor, Tint)   // 种类图（树干、树枝）的颜色
			SLATE_ARGUMENT(bool, bMedal)         // 抬头：金边圆托里画一个大的（样张 25 .hd .m）
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Glyph = A._Glyph; Sz = A._Size; Tint = A._Tint; bMedal = A._bMedal; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Sz, Sz); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const float K = static_cast<float>(Geo.GetLocalSize().X) / 20.f;   // 样张图例 viewBox 20
			const FVector2f C(10.f * K, 10.f * K);
			if (bMedal)
			{
				if (const FSlateBrush* RingBrush = Image(TEXT("seal/medring"))) { FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(), RingBrush); }
				const float M = K * 0.42f;   // 圆托里的图形占一半
				switch (Glyph)
				{
				case EGlyph::Trunk:
				{
					TArray<FVector2f> Star;
					for (int32 I = 0; I < 8; ++I) { const float A = -PI * 0.5f + PI * I / 4.f; const float R = (I % 2 == 0 ? 18.f : 6.f) * M; Star.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
					{ const FVector2f First_ = Star[0]; Star.Add(First_); }
					FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Star, ESlateDrawEffect::None, Tint, true, 2.4f * M);
					break;
				}
				case EGlyph::Leaf:
					PaintRingAt(Out, Layer + 1, Geo, C, 13.f * M, Tint, 2.4f * M, 1.f, false);
					PaintDiscAt(Out, Layer + 1, Geo, C, 5.f * M, Tint);
					break;
				case EGlyph::FruitBranch:
				{
					TArray<FVector2f> D = { C + FVector2f(0.f, -16.f) * M, C + FVector2f(16.f, 0.f) * M, C + FVector2f(0.f, 16.f) * M, C + FVector2f(-16.f, 0.f) * M, C + FVector2f(0.f, -16.f) * M };
					FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), D, ESlateDrawEffect::None, Tint, true, 2.4f * M);
					break;
				}
				default:
					PaintFruit(Out, Layer + 1, Geo, C + FVector2f(0.f, 1.5f) * K, K * 0.32f, Glyph == EGlyph::FruitRipe);
					break;
				}
				return Layer + 3;
			}
			switch (Glyph)
			{
			case EGlyph::Trunk: PaintDiscAt(Out, Layer, Geo, C, 7.f * K, Tint); break;   // 与星图同：树干大点、树叶树枝小点、果实树枝菱形
			case EGlyph::Leaf: PaintDiscAt(Out, Layer, Geo, C, 4.5f * K, Tint); break;
			case EGlyph::FruitBranch: XWC3::PaintPolygon(Out, Layer, Geo, { C + FVector2f(0.f, -6.f) * K, C + FVector2f(6.f, 0.f) * K, C + FVector2f(0.f, 6.f) * K, C + FVector2f(-6.f, 0.f) * K }, Tint); break;
			case EGlyph::Lit: PaintDiscAt(Out, Layer, Geo, C, 6.f * K, Gold); break;
			case EGlyph::Current:
				PaintDiscAt(Out, Layer, Geo, C, 4.5f * K, Red);
				PaintRingAt(Out, Layer + 1, Geo, C, 8.f * K, XWTheme::Line, 1.5f, 1.f, false);
				PaintRingAt(Out, Layer + 1, Geo, C, 8.f * K, Red, 1.5f, 0.6f, false);
				break;
			case EGlyph::OpenStar:
				PaintDiscAt(Out, Layer, Geo, C, 4.5f * K, XWTheme::Panel);
				PaintRingAt(Out, Layer + 1, Geo, C, 7.5f * K, Gold, 1.2f, 1.f, true);
				break;
			case EGlyph::Locked:
				PaintDiscAt(Out, Layer, Geo, C, 5.f * K, XWTheme::Slot);
				PaintRingAt(Out, Layer + 1, Geo, C, 6.f * K, XWTheme::Line, 1.5f, 1.f, false);
				break;
			default: PaintFruit(Out, Layer, Geo, C, K * 0.4f, Glyph == EGlyph::FruitRipe); break;
			}
			return Layer + 2;
		}
	private:
		EGlyph Glyph = EGlyph::Lit;
		float Sz = 14.f;
		FLinearColor Tint = FLinearColor::White;
		bool bMedal = false;
	};

	/** 抬头（X8，样张 25 .hd）：凹底细框，左 70 图标，右边名（Kai 24）、一行小字、一行暗色说明（Kai） */
	TSharedRef<SWidget> HeadBox(const TSharedRef<SWidget>& Icon70, const FText& Name, const FText& Meta, const FText& Desc)
	{
		FSlateFontInfo TF = Kai(ESize::Heading3, true);
		TF.LetterSpacing = 125;
		TSharedRef<SVerticalBox> Tx = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(Name, TF, Cream)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(Meta, Sans(ESize::S), Dim, true, 380.f)];
		if (!Desc.IsEmpty()) { Tx->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(Desc, Kai(ESize::S), OffText, true, 380.f)]; }
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(14.f, 12.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[Icon70]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Tx]
				]
			];
	}

	// ------------------------------------------------------------------ 星图控件

	class SStarMap : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SStarMap) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(780.0, 560.0); }

		/** OnPaint 的一步：画线（树干一颗接一颗；树枝连挂点） */
		void PaintLinks(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FCivilizationProgress& P, const FProgressTreeSet& Trees) const
		{
			auto V = [this](const FVector2f& Pt) { return Pt * Zoom + Pan; };
			// 线：树干一颗接一颗；树枝连挂点
			for (int32 Tr = 0; Tr < 2; ++Tr)
			{
				for (int32 I = 1; I < Lay.Trunk[Tr].Num(); ++I)
				{
					const bool bLit = P.HasResearched(Lay.Trunk[Tr][I]);
					TArray<FVector2f> Ln = { V(Lay.Pos[Lay.Trunk[Tr][I - 1]]), V(Lay.Pos[Lay.Trunk[Tr][I]]) };
					FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, bLit ? Gold : XWTheme::Line, true, bLit ? 3.f : 2.f);
				}
			}
			for (const FProgressNode& N : Trees.GetAllNodes())
			{
				if (N.Kind == EProgressNodeKind::Trunk || N.Prerequisites.Num() == 0) { continue; }
				const FVector2f* A = Lay.Pos.Find(N.Prerequisites[0]);
				const FVector2f* B = Lay.Pos.Find(N.Id);
				if (!A || !B) { continue; }
				TArray<FVector2f> Ln = { V(*A), V(*B) };
				FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, P.HasResearched(N.Id) ? Gold * FLinearColor(1.f, 1.f, 1.f, 0.7f) : Line2, true, 1.5f);
			}
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FXWWorld* Wd = W();
			const FCivilization* C = Civ();
			const FVector2f Size = FVector2f(Geo.GetLocalSize());
			PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, Size, Ink2);
			PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, Size, Line2, 1.5f, FLinearColor::Transparent, 0.f);
			if (!Wd || !C) { return Layer + 1; }
			const FCivilizationProgress& P = C->Progress;
			const FProgressTreeSet& Trees = Wd->GetTrees();
			if (CachedSize != Size || CachedCount != Trees.GetNodeCount()) { Lay = MakeLayout(Trees, Size); CachedSize = Size; CachedCount = Trees.GetNodeCount(); }
			auto V = [this](const FVector2f& Pt) { return Pt * Zoom + Pan; };
			const FSlateFontInfo Small = Sans(ESize::ExtraSmall), Name = Kai(ESize::S, true);
			auto DrawText = [&](int32 L0, const FVector2f& At, const FText& X, const FSlateFontInfo& F, const FLinearColor& Col)
			{
				FSlateDrawElement::MakeText(Out, L0, Geo.ToPaintGeometry(FVector2f(220.f, 20.f), FSlateLayoutTransform(At)), X, F, ESlateDrawEffect::None, Col);
			};
			// 时代带（虚线分隔与段名）
			for (const TPair<FText, FVector2f>& B : Lay.Bands)
			{
				const float Y = V(FVector2f(0.f, B.Value.X)).Y;
				TArray<FVector2f> Ln;
				for (float X0 = 6.f; X0 < Size.X - 6.f; X0 += 12.f) { Ln = { FVector2f(X0, Y), FVector2f(FMath::Min(X0 + 6.f, Size.X - 6.f), Y) }; FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, Line2, true, 1.f); }
				DrawText(Layer + 1, FVector2f(10.f, Y + 4.f), B.Key, Small, Dim);
			}
			PaintLinks(Out, Layer, Geo, P, Trees);
			// 星
			for (const FProgressNode& N : Trees.GetAllNodes())
			{
				const FVector2f* At = Lay.Pos.Find(N.Id);
				if (!At) { continue; }
				const FVector2f Q = V(*At);
				const EStar St = StateOf(*Wd, P, N);
				const float R = (N.Kind == EProgressNodeKind::Trunk ? 7.f : 4.5f) * FMath::Sqrt(Zoom);
				const FLinearColor Fill = St == EStar::Lit ? Gold : St == EStar::Current ? Red : St == EStar::Open ? XWTheme::Panel : XWTheme::Slot;
				if (N.Kind == EProgressNodeKind::Fruit)   // 果实树枝：菱形
				{
					XWC3::PaintPolygon(Out, Layer + 3, Geo, { Q + FVector2f(0.f, -R - 1.f), Q + FVector2f(R + 1.f, 0.f), Q + FVector2f(0.f, R + 1.f), Q + FVector2f(-R - 1.f, 0.f) }, Fill);
				}
				else { Disc(Out, Layer + 3, Geo, Q, R, Fill); }
				if (St == EStar::Open) { Ring(Out, Layer + 4, Geo, Q, R + 2.5f, Gold, 1.f, 1.f, true); }
				if (St == EStar::Locked) { Ring(Out, Layer + 4, Geo, Q, R + 1.f, XWTheme::Line, 1.5f, 1.f, false); }   // 未解锁：暗点加一圈轮廓
				if (St == EStar::Current)
				{
					Ring(Out, Layer + 4, Geo, Q, R + 4.f, XWTheme::Line, 2.f, 1.f, false);
					Ring(Out, Layer + 4, Geo, Q, R + 4.f, Red, 2.f, FMath::Clamp(P.GetInvested(N.Id) / FMath::Max(1.f, N.Cost), 0.f, 1.f), false);
					DrawText(Layer + 5, Q + FVector2f(R + 8.f, -9.f), NodeName(&N), Name, Cream);
				}
				if (N.Id == Sel().Star) { Ring(Out, Layer + 4, Geo, Q, R + 7.f, RedLight, 2.f, 1.f, false); }
			}
			// 果实一列
			for (const TPair<FName, FVector2f>& F : Lay.Fruits)
			{
				const FVector2f Q = V(F.Value);
				const bool bRipe = XWProgress::IsFruitRipe(F.Key, P, Trees);
				const FProgressFruit* Def = Trees.FindFruit(F.Key);
				int32 Have = 0;
				if (Def) { for (FName B : Def->Branches) { Have += P.HasResearched(B) ? 1 : 0; } }
				const bool bSelFruit = F.Key == Sel().Fruit;
				if (bSelFruit) { Disc(Out, Layer + 3, Geo, Q + FVector2f(0.f, 2.f), 19.f, RedLight * FLinearColor(1.f, 1.f, 1.f, 0.35f)); }   // 选中：红光
				PaintFruit(Out, Layer + 4, Geo, Q, 0.75f, bRipe);
				DrawText(Layer + 5, Q + FVector2f(-20.f, 19.f), RankName(F.Key), Name, bSelFruit || bRipe ? Cream : XWTheme::Text);
				DrawText(Layer + 5, Q + FVector2f(-20.f, 35.f), bRipe ? T(TEXT("UI.Stars.Ripe")) : XWTheme::Fmt(TEXT("UI.Stars.Branches"), TEXT("N"), XWText::Int(Have), TEXT("M"), XWText::Int(Def ? Def->Branches.Num() : 0)), Small, bRipe ? Gold : Dim);
			}
			// 树干名
			DrawText(Layer + 5, FVector2f(V(FVector2f(Size.X * 0.32f, 0.f)).X - 14.f, Size.Y - 24.f), FuelName(EProgressTree::Technology), Kai(ESize::M, true), Gold);
			DrawText(Layer + 5, FVector2f(V(FVector2f(Size.X * 0.68f, 0.f)).X - 14.f, Size.Y - 24.f), FuelName(EProgressTree::Civic), Kai(ESize::M, true), Gold);
			// 悬停一颗星：一个小框（星名 · 种类 · 时代 / 状态 · 花费 / 点亮后一句）
			if (!Hover.IsNone())
			{
				if (const FProgressNode* N = Trees.FindNode(Hover))
				{
					const FVector2f Q = V(Lay.Pos[Hover]);
					TArray<FText> Lines = {
						Join({ NodeName(N), KindName(*N), EraName(N->Era) }),
						Join({ StateName(StateOf(*Wd, P, *N)), XWTheme::Fmt(TEXT("UI.Stars.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(N->Cost)), TEXT("Fuel"), FuelName(N->Tree)) }),
						XWTheme::Fmt(TEXT("UI.Stars.AfterLine"), TEXT("X"), S(XWProgress::DescribeUnlocksLine(*Wd, N->Id))) };
					const FVector2f Box(300.f, 70.f);
					FVector2f At = Q + FVector2f(14.f, 10.f);
					if (At.X + Box.X > Size.X) { At.X = Q.X - Box.X - 14.f; }
					if (At.Y + Box.Y > Size.Y) { At.Y = Q.Y - Box.Y - 10.f; }
					PaintRect(Out, Layer + 8, Geo, At, Box, XWTheme::Panel);
					PaintFrame(Out, Layer + 8, Geo, At, Box, Ink, 2.f, XWTheme::Line, 1.f);
					for (int32 I = 0; I < Lines.Num(); ++I) { DrawText(Layer + 9, At + FVector2f(10.f, 6.f + 20.f * I), Lines[I], I == 0 ? Sans(ESize::S, true) : Small, I == 0 ? Cream : XWTheme::Text); }
				}
			}
			return Layer + 10;
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			const FVector2f M = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
			if (E.GetEffectingButton() == EKeys::RightMouseButton && Zoom > 1.01f) { bDrag = true; DragFrom = M; return FReply::Handled().CaptureMouse(SharedThis(this)); }
			if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
			for (const TPair<FName, FVector2f>& F : Lay.Fruits) { if (FVector2f::Distance(F.Value * Zoom + Pan, M) < 18.f) { SelectFruit(F.Key); return FReply::Handled(); } }
			const FName Hit = HitStar(M);
			if (!Hit.IsNone()) { SelectStar(Hit); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (bDrag && E.GetEffectingButton() == EKeys::RightMouseButton) { bDrag = false; return FReply::Handled().ReleaseMouseCapture(); }
			return FReply::Unhandled();
		}
		virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override
		{
			const FVector2f M = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
			if (bDrag) { Pan += M - DragFrom; DragFrom = M; ClampPan(FVector2f(Geo.GetLocalSize())); return FReply::Handled(); }
			Hover = HitStar(M);
			return FReply::Unhandled();
		}
		virtual void OnMouseLeave(const FPointerEvent& E) override { SLeafWidget::OnMouseLeave(E); Hover = NAME_None; }
		virtual FReply OnMouseWheel(const FGeometry& Geo, const FPointerEvent& E) override
		{
			const FVector2f M = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
			const float Z2 = FMath::Clamp(Zoom * (E.GetWheelDelta() > 0.f ? 1.15f : 1.f / 1.15f), 1.f, 2.f);
			Pan = M - (M - Pan) * (Z2 / Zoom);   // 以鼠标处为中心
			Zoom = Z2;
			ClampPan(FVector2f(Geo.GetLocalSize()));
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(Hover.IsNone() ? EMouseCursor::Default : EMouseCursor::Hand); }

	private:
		mutable FLayout Lay;
		mutable FVector2f CachedSize = FVector2f::ZeroVector;
		mutable int32 CachedCount = -1;
		float Zoom = 1.f;
		FVector2f Pan = FVector2f::ZeroVector;
		bool bDrag = false;
		FVector2f DragFrom;
		FName Hover;

		void ClampPan(const FVector2f& Size)
		{
			Pan.X = FMath::Clamp(Pan.X, Size.X - Size.X * Zoom, 0.f);
			Pan.Y = FMath::Clamp(Pan.Y, Size.Y - Size.Y * Zoom, 0.f);
		}
		FName HitStar(const FVector2f& M) const
		{
			FName Best;
			float BestD = 11.f;
			for (const TPair<FName, FVector2f>& P : Lay.Pos)
			{
				const float D = FVector2f::Distance(P.Value * Zoom + Pan, M);
				if (D < BestD) { BestD = D; Best = P.Key; }
			}
			return Best;
		}
		static void Disc(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float R, const FLinearColor& Col)
		{
			TArray<FVector2f> Pts;
			for (int32 I = 0; I < 16; ++I) { const float A = 2.f * PI * I / 16.f; Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
			XWC3::PaintPolygon(Out, Layer, Geo, Pts, Col);
		}
		/** 圆环（Frac < 1 画一段弧，从正上方顺时针）；bDashed 画虚线 */
		static void Ring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float R, const FLinearColor& Col, float Thick, float Frac, bool bDashed)
		{
			const int32 Seg = 28;
			const int32 N = FMath::Max(1, FMath::RoundToInt(Seg * Frac));
			for (int32 I = 0; I < N; ++I)
			{
				if (bDashed && I % 2 == 1) { continue; }
				const float A0 = -PI * 0.5f + 2.f * PI * I / Seg, A1 = -PI * 0.5f + 2.f * PI * (I + 1) / Seg;
				TArray<FVector2f> Ln = { C + FVector2f(FMath::Cos(A0), FMath::Sin(A0)) * R, C + FVector2f(FMath::Cos(A1), FMath::Sin(A1)) * R };
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Ln, ESlateDrawEffect::None, Col, true, Thick);
			}
		}
	};

	// ------------------------------------------------------------------ 图例

	TSharedRef<SWidget> Legend()
	{
		// 每项前一个 14 的小图，画法与星图上一致（样张 25 .lgd）
		auto G = [](EGlyph Gl) -> TSharedRef<SWidget> { return SNew(SGlyph).Glyph(Gl).Size(14.f).Tint(XWTheme::Text); };
		auto Dot = [&G](EGlyph Gl, const TCHAR* Key) { return Row({ G(Gl), Txt(XWText::Get(Key), ESize::ExtraSmall, Dim) }, 5.f); };
		return Row({ Row({ G(EGlyph::Trunk), TermKey(TEXT("Trunk")) }, 5.f), Row({ G(EGlyph::Leaf), TermKey(TEXT("LeafBranch")) }, 5.f), Row({ G(EGlyph::FruitBranch), TermKey(TEXT("FruitBranch")) }, 5.f),
			Dot(EGlyph::Lit, TEXT("UI.Stars.Lit")), Dot(EGlyph::Current, TEXT("UI.Stars.Current")), Dot(EGlyph::OpenStar, TEXT("UI.Stars.Open")), Dot(EGlyph::Locked, TEXT("UI.Stars.Locked")) }, 14.f);
	}

	// ------------------------------------------------------------------ 右栏：选中一颗星

	TSharedRef<SWidget> StarDetail(const FXWWorld& Wd, const FCivilizationProgress& P, const FProgressNode& N)
	{
		const EStar St = StateOf(Wd, P, N);
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		// X8 抬头：凹底框 + 按种类与树干的 70 图标（六种：科技金、文化紫）+ 名 + 一行小字 + 暗色说明
		{
			const EGlyph Gl = N.Kind == EProgressNodeKind::Trunk ? EGlyph::Trunk : N.Kind == EProgressNodeKind::Fruit ? EGlyph::FruitBranch : EGlyph::Leaf;
			const FLinearColor Tn = N.Tree == EProgressTree::Technology ? Gold : GodLight;
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[HeadBox(SNew(SGlyph).Glyph(Gl).Size(70.f).Tint(Tn).bMedal(true), NodeName(&N),
				Join({ KindName(N), EraName(N.Era), XWTheme::Fmt(TEXT("UI.Stars.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(N.Cost)), TEXT("Fuel"), FuelName(N.Tree)) }), S(N.Description))];
		}
		// X9 设为研究（只在临世里；平时写一行在哪定）
		if (!XWCourtDay::IsInCourt(Wd) && St != EStar::Lit)
		{
			V->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)[Label(T(TEXT("UI.Stars.SetInCourt")), Sans(ESize::S), Dim, true, 480.f)];
		}
		if (XWCourtDay::IsInCourt(Wd) && St != EStar::Lit)
		{
			const FProgressNode* Miss = MissingPrereq(Wd, P, N);
			const FName Id = N.Id;
			V->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)
			[
				SNew(SButtonC3).Kind(EButton::Main).Text(T(St == EStar::Current ? TEXT("UI.Stars.Researching") : TEXT("UI.Stars.SetResearch"))).bEnabled(St == EStar::Open)
				.Why(St == EStar::Locked && Miss ? XWTheme::Fmt(TEXT("UI.Stars.NeedStar"), TEXT("X"), NodeName(Miss)) : FText::GetEmpty())
				.OnClicked_Lambda([Id]()
				{
					FXWCommand C; C.Verb = ECommandVerb::SetResearch; C.Id = Id;
					const FCommandResult R = XWC3Court::Issue(C);
					UE_LOG(LogXW, Log, TEXT("[XW.UI] SetResearch %s: %s"), *Id.ToString(), *R.Code);
					Refresh();
				})
			];
		}
		// X10 研究进度
		{
			const float Inv = St == EStar::Lit ? N.Cost : P.GetInvested(N.Id), Year = PerYear(Wd, N.Tree);   // 点亮的算满（研完投入不留）
			FText Concl;
			if (St == EStar::Lit) { Concl = T(TEXT("UI.Stars.Lit")); }
			else if (St == EStar::Current) { const int32 Y = YearsLeft(Wd, P, N); Concl = Y < 0 ? T(TEXT("UI.Stars.NoProgress")) : XWTheme::Fmt(TEXT("UI.Stars.AboutYears"), TEXT("N"), XWText::Int(Y)); }
			else if (Inv > 0.f) { Concl = XWTheme::Fmt(TEXT("UI.Stars.InvestedN"), TEXT("N"), XWText::Int(FMath::RoundToInt(Inv))); }
			else { Concl = T(TEXT("UI.Stars.NotStarted")); }
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Row({ Bar(FMath::Clamp(Inv / FMath::Max(1.f, N.Cost), 0.f, 1.f), Red, 300.f), Txt(XWTheme::Fmt(TEXT("UI.Stars.Of"), TEXT("A"), XWText::Int(FMath::RoundToInt(Inv)), TEXT("B"), XWText::Int(FMath::RoundToInt(N.Cost)))) }, 10.f)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Txt(XWTheme::Fmt(TEXT("UI.Stars.PerYear"), TEXT("P"), XWText::Int(FMath::RoundToInt(100.f * Inv / FMath::Max(1.f, N.Cost))), TEXT("N"), XWText::Signed(Year)), ESize::S, Dim)];
			if (St != EStar::Current && Inv > 0.f && St != EStar::Lit) { B->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Txt(T(TEXT("UI.Stars.Kept")), ESize::S, Dim)]; }
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[SNew(SConclusionFold).Title(T(TEXT("UI.Stars.Progress"))).Conclusion(Concl).OpenFlag(Flag(TEXT("Progress"), true))[B]];
		}
		// X11 点亮后
		{
			TArray<FUnlockLine> Lines;
			XWProgress::DescribeUnlocks(Wd, N.Id, Lines);
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (const FUnlockLine& L : Lines)
			{
				B->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row({ Txt(S(L.Name), ESize::M, Cream), Label(S(L.Text), Sans(ESize::S), Dim, true, 360.f) }, 10.f)];
			}
			if (Lines.Num() == 0) { B->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Stars.Nothing")), ESize::M, Dim)]; }
			const FText Concl = Lines.Num() == 0 ? T(TEXT("UI.Stars.Nothing")) : Lines.Num() == 1 ? XWTheme::Fmt(TEXT("UI.Stars.Unlocks1"), TEXT("X"), S(Lines[0].Name))
				: XWTheme::Fmt(TEXT("UI.Stars.UnlocksN"), TEXT("X"), S(Lines[0].Name), TEXT("N"), XWText::Int(Lines.Num()));
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[SNew(SConclusionFold).Title(T(TEXT("UI.Stars.After"))).Conclusion(Concl).OpenFlag(Flag(TEXT("After"), false))[B]];
		}
		// X12 前置与之后
		{
			TSharedRef<SWrapBox> Pre = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 4.0));
			Pre->AddSlot()[Txt(T(TEXT("UI.Stars.Prereq")), ESize::S, Dim)];
			int32 Missing = 0;
			for (FName Id : N.Prerequisites)
			{
				const FProgressNode* X = Wd.GetTrees().FindNode(Id);
				if (!X) { continue; }
				const bool bLit = P.HasResearched(Id);
				Missing += bLit ? 0 : 1;
				Pre->AddSlot()[SNew(SLink).Text(NodeName(X)).Font(Sans(ESize::M)).OnClicked_Lambda([Id]() { SelectStar(Id); })];
			}
			if (N.Prerequisites.Num() == 0) { Pre->AddSlot()[Txt(T(TEXT("UI.Stars.NoPrereq")), ESize::M, Dim)]; }
			TArray<const FProgressNode*> Next;
			for (const FProgressNode& X : Wd.GetTrees().GetAllNodes()) { if (X.Prerequisites.Contains(N.Id)) { Next.Add(&X); } }
			TSharedRef<SWrapBox> After = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 4.0));
			After->AddSlot()[Txt(XWTheme::Fmt(TEXT("UI.Stars.NextN"), TEXT("N"), XWText::Int(Next.Num())), ESize::S, Dim)];
			for (const FProgressNode* X : Next) { const FName Id = X->Id; After->AddSlot()[SNew(SLink).Text(NodeName(X)).Font(Sans(ESize::M)).OnClicked_Lambda([Id]() { SelectStar(Id); })]; }
			const FText Concl = Missing == 0 ? T(TEXT("UI.Stars.PrereqDone")) : XWTheme::Fmt(TEXT("UI.Stars.PrereqMissing"), TEXT("N"), XWText::Int(Missing));
			V->AddSlot().AutoHeight()[SNew(SConclusionFold).Title(T(TEXT("UI.Stars.PrereqAfter"))).Conclusion(Concl).bDanger(Missing > 0)
				.OpenFlag(Flag(TEXT("Prereq"), false))[SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Pre] + SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[After]]];
		}
		return V;
	}

	// ------------------------------------------------------------------ 右栏：选中一颗果实

	/** X16 本国各阶人数：每阶一格，悬停列名字；结论写果实那一阶有几人 */
	void AddRankCounts(const FXWWorld& Wd, const FProgressFruit& F, const TSharedRef<SVerticalBox>& V)
	{
		const ESequenceRank Show[] = { ESequenceRank::Believer, ESequenceRank::Priest, ESequenceRank::Bishop, ESequenceRank::Angel };
		TArray<FPersonHandle> By[4];
		const FCivilizationHandle Yog = XWC3Court::YogCiv();
		Wd.GetEntities().ForEachPerson([&By, &Show, Yog](FPersonHandle H, const FPerson& X)
		{
			if (X.IsMonster() || X.Civilization != Yog) { return; }
			for (int32 I = 0; I < 4; ++I) { if (X.Rank == Show[I]) { By[I].Add(H); } }
		});
		TSharedRef<SHorizontalBox> Cells = SNew(SHorizontalBox);
		FText Concl;
		ESequenceRank FruitRank = ESequenceRank::Num;
		for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R) { if (F.Rank == FName(GetSequenceRankId(static_cast<ESequenceRank>(R)))) { FruitRank = static_cast<ESequenceRank>(R); } }
		for (int32 I = 0; I < 4; ++I)
		{
			const FText Rk = S(GetSequenceRankName(Show[I]));
			TArray<FPersonHandle> Names = By[I];
			TSharedRef<SWidget> Cell = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(XWTheme::Panel2).Padding(FMargin(12.f, 6.f))
				[Row({ Txt(Rk, ESize::S, Dim), Label(XWText::Int(Names.Num()), Sans(ESize::L, true), Cream) }, 6.f)];
			Cells->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				WithTip(Cell, [Rk, Names](int32)
				{
					FTipContent C;
					C.Title = Rk;
					for (int32 K = 0; K < FMath::Min(8, Names.Num()); ++K) { C.Rows.Add(XWC3Person::NameLink(Names[K], Sans(ESize::M))); }
					if (Names.Num() == 0) { C.Rows.Add(Label(XWText::Get(TEXT("UI.Stars.Nobody")), Sans(ESize::M), Dim)); }
					return C;
				})
			];
			if (Show[I] == FruitRank) { Concl = Names.Num() == 0 ? XWTheme::Fmt(TEXT("UI.Stars.NoneOfRank"), TEXT("Rank"), Rk) : XWTheme::Fmt(TEXT("UI.Stars.RankN"), TEXT("Rank"), Rk, TEXT("N"), XWText::Int(Names.Num())); }
		}
		V->AddSlot().AutoHeight()[SNew(SConclusionFold).Title(T(TEXT("UI.Stars.People"))).Conclusion(Concl).OpenFlag(Flag(TEXT("People"), false))[Cells]];
	}

	TSharedRef<SWidget> FruitDetail(const FXWWorld& Wd, const FCivilizationProgress& P, const FProgressFruit& F)
	{
		const bool bRipe = XWProgress::IsFruitRipe(F.Rank, P, Wd.GetTrees());
		int32 Have = 0, Open = 0, Locked = 0;
		for (FName B : F.Branches)
		{
			const FProgressNode* N = Wd.GetTrees().FindNode(B);
			if (!N) { continue; }
			const EStar St = StateOf(Wd, P, *N);
			Have += St == EStar::Lit ? 1 : 0;
			Open += St == EStar::Open || St == EStar::Current ? 1 : 0;
			Locked += St == EStar::Locked ? 1 : 0;
		}
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[HeadBox(SNew(SGlyph).Glyph(bRipe ? EGlyph::FruitRipe : EGlyph::FruitUnripe).Size(70.f).bMedal(true), XWTheme::Fmt(TEXT("UI.Stars.FruitName"), TEXT("Rank"), RankName(F.Rank)),
			Join({ T(TEXT("UI.Stars.Fruit")), XWTheme::Fmt(TEXT("UI.Stars.Branches"), TEXT("N"), XWText::Int(Have), TEXT("M"), XWText::Int(F.Branches.Num())), T(bRipe ? TEXT("UI.Stars.Ripe") : TEXT("UI.Stars.Unripe")) }),
			XWTheme::Fmt(TEXT("UI.Stars.FruitLine"), TEXT("Rank"), RankName(F.Rank)))];
		// X14 需要的树枝：可研究 > 需要前置 > 已点亮（U7）
		{
			TArray<const FProgressNode*> Rows;
			for (FName B : F.Branches) { if (const FProgressNode* N = Wd.GetTrees().FindNode(B)) { Rows.Add(N); } }
			auto Order = [&Wd, &P](const FProgressNode* N) { const EStar S0 = StateOf(Wd, P, *N); return S0 == EStar::Current ? 0 : S0 == EStar::Open ? 1 : S0 == EStar::Locked ? 2 : 3; };
			Rows.StableSort([&Order](const FProgressNode& A, const FProgressNode& B) { return Order(&A) < Order(&B); });
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			for (const FProgressNode* N : Rows)
			{
				const EStar St = StateOf(Wd, P, *N);
				const FProgressNode* Anchor = N->Prerequisites.Num() > 0 ? Wd.GetTrees().FindNode(N->Prerequisites[0]) : nullptr;
				const FProgressNode* Miss = St == EStar::Locked ? MissingPrereq(Wd, P, *N) : nullptr;
				const FName Id = N->Id;
				const FText Tag = Miss ? XWTheme::Fmt(TEXT("UI.Stars.NeedStar"), TEXT("X"), NodeName(Miss)) : StateName(St);
				B->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(XWTheme::Panel2).Padding(FMargin(10.f, 5.f))
					.OnMouseButtonDown_Lambda([Id](const FGeometry&, const FPointerEvent& E) { if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); } SelectStar(Id); return FReply::Handled(); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120.f)[Label(NodeName(N), Kai(ESize::M, true), Cream)]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Join({ Anchor ? XWTheme::Fmt(TEXT("UI.Stars.At"), TEXT("X"), NodeName(Anchor)) : FText::GetEmpty(), XWTheme::Fmt(TEXT("UI.Stars.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(N->Cost)), TEXT("Fuel"), FuelName(N->Tree)) }), Sans(ESize::S), Dim, /*bWrap*/ true)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Txt(Tag, ESize::S, St == EStar::Lit ? Gold : St == EStar::Locked ? Bad : Cream)]   // 留空（不留的话「花费 2需要：…」挤成一串）
					]
				];
			}
			for (FName Req : F.Requires)   // 前一颗果实还没结
			{
				if (!XWProgress::IsFruitRipe(Req, P, Wd.GetTrees())) { B->AddSlot().AutoHeight().Padding(0.f, 4.f)[Txt(XWTheme::Fmt(TEXT("UI.Stars.NeedFruit"), TEXT("Rank"), RankName(Req)), ESize::S, Bad)]; }
			}
			const int32 Left = F.Branches.Num() - Have;
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SConclusionFold).Title(T(TEXT("UI.Stars.NeedBranches"))).Conclusion(Left > 0 ? XWTheme::Fmt(TEXT("UI.Stars.BranchesLeft"), TEXT("N"), XWText::Int(Left)) : T(TEXT("UI.Stars.AllLit")))
				.Summary(XWTheme::Fmt(TEXT("UI.Stars.BranchesSum"), TEXT("A"), XWText::Int(Have), TEXT("B"), XWText::Int(F.Branches.Num()), TEXT("O"), XWText::Int(Open), TEXT("L"), XWText::Int(Locked)))
				.OpenFlag(Flag(TEXT("Branches"), true))[B]
			];
		}
		// X15 晋升还需（这一阶考的 + 神性门槛，不写门槛数）
		{
			ESequenceRank Rank = ESequenceRank::Num;
			for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R) { if (F.Rank == FName(GetSequenceRankId(static_cast<ESequenceRank>(R)))) { Rank = static_cast<ESequenceRank>(R); } }
			TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
			FText Concl;
			if (Rank == ESequenceRank::QuasiGod)
			{
				Concl = T(TEXT("UI.Stars.NeedQuasi"));
				B->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Stars.NeedQuasiLine")))];
			}
			else if (Rank != ESequenceRank::Num)
			{
				const ESequencePromoteNeed Need = GetSequencePromoteNeed(Rank);
				const TCHAR* NeedId = Need == ESequencePromoteNeed::Faith ? TEXT("Faith") : Need == ESequencePromoteNeed::Serve ? TEXT("Serve") : Need == ESequencePromoteNeed::Gazed ? TEXT("Gazed") : Need == ESequencePromoteNeed::Wonder ? TEXT("Wonder") : TEXT("None");
				Concl = XWText::Get(*(FString(TEXT("UI.Stars.NeedShort.")) + NeedId));
				if (Need == ESequencePromoteNeed::Gazed) { B->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row({ TermKey(TEXT("Gaze")), Txt(XWText::Get(TEXT("UI.Stars.Need.Gazed")), ESize::M) })]; }
				else if (Need != ESequencePromoteNeed::None) { B->AddSlot().AutoHeight().Padding(0.f, 2.f)[Txt(XWText::Get(*(FString(TEXT("UI.Stars.Need.")) + NeedId)), ESize::M)]; }
				B->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row({ TermKey(TEXT("Threshold")), Txt(T(TEXT("UI.Stars.Need.Divinity")), ESize::M) })];
			}
			V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[SNew(SConclusionFold).Title(T(TEXT("UI.Stars.PromoteNeed"))).Conclusion(Concl).OpenFlag(Flag(TEXT("PromoteNeed"), false))[B]];
		}
		// X16 本国各阶人数（每格悬停列名字，最多 8 个，名字开人物面板；「人物 ›」先不做）
		AddRankCounts(Wd, F, V);
		return V;
	}

	// ------------------------------------------------------------------ 整页

	TWeakPtr<SBox>& RootBox() { static TWeakPtr<SBox> P; return P; }

	TSharedRef<SWidget> BuildPage()
	{
		const FXWWorld* Wd = W();
		const FCivilization* C = Civ();
		FReadPaneArgs A;
		A.Title = T(TEXT("UI.Stars.Title"));
		A.Sub = T(TEXT("UI.Stars.Flavor"));
		A.OnClose = FSimpleDelegate::CreateLambda([]() { if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->Pop(SXWLayerHost::ELayer::Panel); } });
		if (!Wd || !C) { A.Body = Txt(T(TEXT("UI.Stars.NoWorld")), ESize::M, Dim); return ReadPane(A); }
		const FCivilizationProgress& P = C->Progress;
		const FProgressTreeSet& Trees = Wd->GetTrees();
		// X1 页头读数：在研（悬停两条树干各一行与「将选」）· 已点亮
		TArray<FText> Cur;
		TArray<FText> CurTip;
		for (EProgressTree Tr : { EProgressTree::Technology, EProgressTree::Civic })
		{
			const FProgressNode* N = Trees.FindNode(P.GetCurrentResearch(Tr));
			Cur.Add(N ? NodeName(N) : T(TEXT("UI.Stars.None")));
			if (N) { const int32 Y = YearsLeft(*Wd, P, *N); CurTip.Add(Join({ FuelName(Tr), NodeName(N), Y < 0 ? T(TEXT("UI.Stars.NoProgress")) : XWTheme::Fmt(TEXT("UI.Stars.AboutYears"), TEXT("N"), XWText::Int(Y)) })); }
			else
			{
				const FProgressNode* Pick = Trees.FindNode(XWProgress::PickNextResearch(Tr, P, Trees));
				CurTip.Add(Join({ FuelName(Tr), T(TEXT("UI.Stars.None")), Pick ? XWTheme::Fmt(TEXT("UI.Stars.WillPick"), TEXT("X"), NodeName(Pick)) : FText::GetEmpty() }));
			}
		}
		CurTip.Add(T(TEXT("UI.Stars.AutoPick")));
		{
			FIconCell Rc;   // 读数格：图标 + 名词虚线
			Rc.Icon = TEXT("nav/stars");
			Rc.Label = T(TEXT("UI.Stars.Researching"));
			Rc.Value = Join(Cur);
			Rc.Tip = [CurTip](int32)
			{
				FTipContent Tc;
				Tc.Title = XWText::Get(TEXT("UI.Stars.Researching"));
				for (const FText& L : CurTip) { Tc.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 300.f)); }
				return Tc;
			};
			A.Reads.Add(IconCell(Rc));
			FIconCell Lc;
			Lc.Icon = TEXT("oracle/g-div");
			Lc.Label = T(TEXT("UI.Stars.LitCount"));
			Lc.Value = XWTheme::Fmt(TEXT("UI.Stars.Of"), TEXT("A"), XWText::Int(P.Researched.Num()), TEXT("B"), XWText::Int(Trees.GetNodeCount()));
			A.Reads.Add(IconCell(Lc));
		}
		// 选中：没选时科技在研 → 文化在研 → 第一颗可研究
		FSel& Sl = Sel();
		if (Sl.Star.IsNone() && Sl.Fruit.IsNone())
		{
			Sl.Star = P.GetCurrentResearch(EProgressTree::Technology);
			if (Sl.Star.IsNone()) { Sl.Star = P.GetCurrentResearch(EProgressTree::Civic); }
			if (Sl.Star.IsNone()) { for (const FProgressNode& N : Trees.GetAllNodes()) { if (XWProgress::CanResearch(N.Id, P, Trees) == EResearchResult::Ok) { Sl.Star = N.Id; break; } } }
		}
		TSharedRef<SWidget> Right = SNullWidget::NullWidget;
		if (const FProgressFruit* F = Sl.Fruit.IsNone() ? nullptr : Trees.FindFruit(Sl.Fruit)) { Right = FruitDetail(*Wd, P, *F); }
		else if (const FProgressNode* N = Trees.FindNode(Sl.Star)) { Right = StarDetail(*Wd, P, *N); }
		const bool bFruit = !Sl.Fruit.IsNone();
		// 同一个键只出一颗键帽：没选果实时「星、果实：查看」并一组；选了果实时左键在树枝上另有动作，分两组
		TArray<FKeyHint> K;
		if (bFruit) { K.Add({ T(TEXT("UI.Stars.KeyLeft")), T(TEXT("UI.Stars.KeyBranch")) }); K.Add({ T(TEXT("UI.Stars.KeyLeft")), T(TEXT("UI.Stars.KeyFruit")) }); }
		else { K.Add({ T(TEXT("UI.Stars.KeyLeft")), T(TEXT("UI.Stars.KeyStarFruit")) }); }
		K.Append({
			{ T(TEXT("UI.Stars.KeyWheel")), T(TEXT("UI.Stars.KeyZoom")) },
			{ T(TEXT("UI.Stars.KeyHover")), T(TEXT("UI.Stars.KeyTerm")) },
			{ T(TEXT("UI.Stars.KeyEsc")), T(TEXT("UI.Stars.KeyClose")) } });
		A.KeyRow = K;   // 键位行在框外左下
		A.Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(780.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SStarMap)]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 0.f, 0.f)[Legend()]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16.f, 0.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]]
			];
		return ReadPane(A);
	}

	void Refresh()
	{
		if (TSharedPtr<SBox> B = RootBox().Pin()) { B->SetContent(BuildPage()); }
	}
}

namespace XWC3Stars
{
	using namespace XWC3StarsImpl;

	void Open(FName Star, FName FruitRank)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		Sel().Star = Star;
		Sel().Fruit = FruitRank;
		if (Star.IsNone() && !FruitRank.IsNone()) { Sel().Star = NAME_None; }
		TSharedRef<SBox> Root = SNew(SBox);
		RootBox() = Root;
		Root->SetContent(BuildPage());
		Host->Push(SXWLayerHost::ELayer::Panel, Root);
	}

	bool DevShow(const TArray<FString>& Args)
	{
		if (Args.Num() == 0) { return false; }
		const bool bStars = Args[0].Equals(TEXT("Stars"), ESearchCase::IgnoreCase), bCourt = Args[0].Equals(TEXT("StarsCourt"), ESearchCase::IgnoreCase);
		if (!bStars && !bCourt) { return false; }
		if (bCourt) { XWC3Court::EnsureCourt(); }
		FName Star, Fruit;
		if (Args.Num() > 1)
		{
			const FName A = FName(*Args[1]);
			const FXWWorld* Wd = W();
			if (Wd && Wd->GetTrees().FindFruit(A)) { Fruit = A; }
			else { Star = A; }
		}
		Open(Star, Fruit);
		return true;
	}
}
