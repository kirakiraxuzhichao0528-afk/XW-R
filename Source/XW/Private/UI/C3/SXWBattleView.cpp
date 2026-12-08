// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWBattleView.h"

#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/BattleLog.h"
#include "World/Chronicle.h"
#include "World/CourtDay.h"
#include "World/GodWar.h"
#include "World/Pacts.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3BattleImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const FXWWorld* W() { return XWC3Court::World(); }
	FCivilizationHandle Me() { return XWC3Court::YogCiv(); }
	FText Num(float V) { return XWText::Int(FMath::RoundToInt(V)); }
	/** 观战上写的名字：怪物的 Name 带「·实例编号」（给开发命令认人用），这里只写种名 */
	FString ShownName(const FBattleUnit& U)
	{
		int32 Dot = INDEX_NONE;
		return U.bMonster && U.Name.FindLastChar(TEXT('\u00b7'), Dot) ? U.Name.Left(Dot) : U.Name;
	}
	FText YearOf(int32 Turn) { return W() ? XWText::Int(XWCourtDay::GetCalendarOfTurn(*W(), Turn).Year) : FText::GetEmpty(); }
	FText CivName(FCivilizationHandle C) { const FCivilization* X = W() ? W()->GetEntities().FindCivilization(C) : nullptr; return X ? FText::FromString(X->Name) : FText::GetEmpty(); }
	FText CityName(FCityHandle C) { const FCity* X = W() ? W()->GetCities().Find(C) : nullptr; return X ? FText::FromString(X->Name) : FText::GetEmpty(); }
	FText GodName(FGodHandle H) { const FGod* G = W() ? W()->GetGods().Find(H) : nullptr; return G ? FText::FromString(G->Name) : FText::GetEmpty(); }

	/** 回放的状态：一份记录的拷贝 + 播放头 */
	struct FState
	{
		FBattleRecord Rec;
		int32 RoundIdx = 0;
		int32 ActIdx = 0;      // 这一轮放到第几下（已放的条数）
		bool bPlaying = false;
		bool bFast = false;
		bool bShownResult = false;
		bool bOursOpen = true;
		bool bTheirsOpen = false;
		bool bAllLines = false;
		bool bMoreOurs = false;
		bool bMoreTheirs = false;
	};
	FState& S() { static FState V; return V; }

	FCivilizationHandle OurSide()
	{
		const FBattleRecord& R = S().Rec;
		if (R.CivB == Me()) { return R.CivB; }
		return R.CivA;
	}
	FCivilizationHandle TheirSide() { const FBattleRecord& R = S().Rec; return OurSide() == R.CivA ? R.CivB : R.CivA; }
	bool IsOurs(const FBattleUnit& U) { return !U.bMonster && U.Civ.IsSet() && U.Civ == OurSide(); }

	void ActsOfRound(int32 RoundIdx, TArray<const FBattleAct*>& Out)
	{
		Out.Reset();
		const FBattleRecord& R = S().Rec;
		if (!R.Rounds.IsValidIndex(RoundIdx)) { return; }
		const int32 Round = R.Rounds[RoundIdx].Round;
		for (const FBattleAct& A : R.Acts) { if (A.Round == Round) { Out.Add(&A); } }
	}

	/** 播放头那一刻每人的样子：这一轮开头的快照 + 已放的几下 */
	void UnitsNow(TArray<FBattleUnit>& Out)
	{
		Out.Reset();
		const FBattleRecord& R = S().Rec;
		if (!R.Rounds.IsValidIndex(S().RoundIdx)) { return; }
		Out = R.Rounds[S().RoundIdx].Units;
		TArray<const FBattleAct*> Acts;
		ActsOfRound(S().RoundIdx, Acts);
		for (int32 I = 0; I < FMath::Min(S().ActIdx, Acts.Num()); ++I)
		{
			const FBattleAct& A = *Acts[I];
			for (FBattleUnit& U : Out)
			{
				if (U.Person != A.Target) { continue; }
				switch (A.Kind)
				{
				case EBattleActKind::Hit: U.Health = FMath::Max(0.f, U.Health - A.Amount); break;
				case EBattleActKind::Downed: U.bStanding = false; break;
				case EBattleActKind::Broke: U.Break = EMoraleBreak::Flee; break;
				case EBattleActKind::Inspired: U.bInspired = true; break;
				default: break;
				}
			}
		}
	}
	/** 最后一轮放完的样子（战果卡用） */
	void UnitsEnd(TArray<FBattleUnit>& Out)
	{
		const int32 R0 = S().RoundIdx, A0 = S().ActIdx;
		S().RoundIdx = FMath::Max(0, S().Rec.Rounds.Num() - 1);
		S().ActIdx = MAX_int32;
		UnitsNow(Out);
		S().RoundIdx = R0; S().ActIdx = A0;
	}

	const FBattleAct* LastAct()
	{
		TArray<const FBattleAct*> Acts;
		ActsOfRound(S().RoundIdx, Acts);
		const int32 N = FMath::Min(S().ActIdx, Acts.Num());
		return N > 0 ? Acts[N - 1] : nullptr;
	}

	FString NameOf(FPersonHandle P)
	{
		for (const FBattleRound& R : S().Rec.Rounds) { for (const FBattleUnit& U : R.Units) { if (U.Person == P) { return U.City.IsSet() ? CityName(U.City).ToString() + TEXT(" ") + ShownName(U) : ShownName(U); } } }
		const FPerson* X = W() ? W()->GetEntities().FindPerson(P) : nullptr;
		return X ? X->Name : FString();
	}

	/** 战况的一句（B7） */
	FText ActLine(const FBattleAct& A)
	{
		const FText Who = FText::FromString(NameOf(A.Actor));
		const FText Whom = FText::FromString(NameOf(A.Target));
		switch (A.Kind)
		{
		case EBattleActKind::Hit:      return Fmt(TEXT("UI.Battle.LineHit"), TEXT("R"), XWText::Int(A.Round), TEXT("Who"), Who, TEXT("Whom"), Whom, TEXT("N"), Num(A.Amount));
		case EBattleActKind::Evade:    return Fmt(TEXT("UI.Battle.LineEvade"), TEXT("R"), XWText::Int(A.Round), TEXT("Who"), Who, TEXT("Whom"), Whom);
		case EBattleActKind::Downed:   return Fmt(TEXT("UI.Battle.LineDowned"), TEXT("R"), XWText::Int(A.Round), TEXT("Whom"), Whom);
		case EBattleActKind::Broke:    return Fmt(TEXT("UI.Battle.LineBroke"), TEXT("R"), XWText::Int(A.Round), TEXT("Whom"), Whom);
		case EBattleActKind::Inspired: return Fmt(TEXT("UI.Battle.LineInspired"), TEXT("R"), XWText::Int(A.Round), TEXT("Whom"), Whom);
		case EBattleActKind::Captured: return Fmt(TEXT("UI.Battle.LineCaptured"), TEXT("R"), XWText::Int(A.Round), TEXT("Who"), Who, TEXT("Whom"), Whom);
		default: return FText::GetEmpty();
		}
	}

	FText PlaceText()
	{
		const FBattleRecord& R = S().Rec;
		if (R.bGodWar || R.bShub) { return XWText::Get(TEXT("UI.Battle.Star")); }
		if (R.City.IsSet()) { return CityName(R.City); }
		const FXWWorld* Wd = W();
		const FCity* Best = nullptr;
		int32 BestD = MAX_int32;
		if (Wd && R.Tile != INDEX_NONE)
		{
			Wd->GetCities().ForEachCity([&](FCityHandle, const FCity& C) { if (C.CenterTile == INDEX_NONE) { return; } const int32 D = Wd->GetGrid().GetDistance(C.CenterTile, R.Tile); if (D < BestD) { BestD = D; Best = &C; } });
		}
		return Best ? Fmt(TEXT("UI.GodWar.OutsideCity"), TEXT("City"), FText::FromString(Best->Name)) : XWText::Get(TEXT("UI.Battle.Field"));
	}

	FText SideName(bool bOurs)
	{
		const FBattleRecord& R = S().Rec;
		const FCivilizationHandle C = bOurs ? OurSide() : TheirSide();
		if (C.IsSet()) { return C == Me() ? XWText::Get(TEXT("UI.Battle.Us")) : CivName(C); }
		if (!bOurs && R.bGodWar) { return GodName(R.God); }
		if (!bOurs && R.bShub) { return XWText::Get(TEXT("UI.GodWar.Shub")); }
		return XWText::Get(TEXT("UI.Battle.Monsters"));
	}

	/** 这一侧是野怪（不是哪一国、不是神战）：人数按「只 / 体」计，不按「人」 */
	bool IsMonsterSide(bool bOurs)
	{
		const FBattleRecord& R = S().Rec;
		return !bOurs && !TheirSide().IsSet() && !R.bGodWar && !R.bShub;
	}

	const FGodWar* ActiveGodWar()
	{
		const FBattleRecord& R = S().Rec;
		if (!W() || !(R.bGodWar || R.bShub)) { return nullptr; }
		for (const FGodWar& Gw : W()->GodWars.Active) { if (Gw.Civ == R.CivA && Gw.God == R.God && Gw.bShub == R.bShub) { return &Gw; } }
		return nullptr;
	}

	/** 结果大字与结局一句（B10） */
	void Outcome(FText& Word, FText& OutLine)
	{
		const FBattleRecord& R = S().Rec;
		const FXWWorld* Wd = W();
		Word = FText::GetEmpty(); OutLine = FText::GetEmpty();
		if (!Wd) { return; }
		const FString City = CityName(R.City).ToString();
		const FString GodStr = GodName(R.God).ToString();
		for (const FChronicleEntry& E : Wd->GetChronicle().GetEntries())
		{
			if (E.Turn != R.Turn) { continue; }
			const TCHAR* Key = nullptr;
			if (R.bGodWar && E.SubjectName == GodStr && E.Kind == EChronicleKind::OuterSlain) { Key = TEXT("UI.Battle.Res.GodWon"); }
			else if (R.bGodWar && E.SubjectName == GodStr && E.Kind == EChronicleKind::GodWarFailed) { Key = TEXT("UI.Battle.Res.GodLost"); }
			else if (R.bShub && E.Kind == EChronicleKind::ShubSlain) { Key = TEXT("UI.Battle.Res.ShubWon"); }
			else if (R.bShub && E.Kind == EChronicleKind::ShubExpeditionLost) { Key = TEXT("UI.Battle.Res.ShubLost"); }
			else if (!City.IsEmpty() && E.SubjectName == City && E.Kind == EChronicleKind::CityCaptured) { Key = E.Civ == OurSide() ? TEXT("UI.Battle.Res.Took") : TEXT("UI.Battle.Res.Fell"); }
			else if (!City.IsEmpty() && E.SubjectName == City && E.Kind == EChronicleKind::CityHeld) { Key = E.Civ == OurSide() ? TEXT("UI.Battle.Res.Held") : TEXT("UI.Battle.Res.Repelled"); }
			if (!Key) { continue; }
			Word = XWText::Get(Key);
			TArray<XWChronicle::FPart> Parts;
			XWChronicle::DescribeParts(E, true, Parts);
			FString S1;
			for (const XWChronicle::FPart& P : Parts) { S1 += P.Text; }
			OutLine = FText::FromString(S1);
			return;
		}
		if (R.bGodWar || R.bShub) { Word = XWText::Get(TEXT("UI.Battle.Res.Ongoing")); return; }
		TArray<FBattleUnit> End;
		UnitsEnd(End);
		int32 OurDown = 0, TheirDown = 0;
		for (const FBattleUnit& U : End) { if (!U.bStanding) { (IsOurs(U) ? OurDown : TheirDown)++; } }
		Word = XWText::Get(TheirDown > OurDown ? TEXT("UI.Battle.Res.Upper") : TheirDown < OurDown ? TEXT("UI.Battle.Res.Lower") : TEXT("UI.Battle.Res.Even"));
	}

	TSharedRef<SWidget> Solid(const FLinearColor& Col, float Wd = 0.f, float H = 0.f)
	{
		return SNew(SBox).WidthOverride(Wd > 0.f ? Wd : FOptionalSize()).HeightOverride(H > 0.f ? H : FOptionalSize())[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))];
	}

	/** 小标：振奋 · 崩溃 · 濒死 · 心气低 */
	FText TagOf(const FBattleUnit& U)
	{
		if (!U.bStanding) { return XWText::Get(TEXT("UI.Battle.TagDowned")); }
		if (U.Break != EMoraleBreak::None) { return XWText::Get(TEXT("UI.Battle.TagBroke")); }
		if (U.bInspired) { return XWText::Get(TEXT("UI.Battle.TagInspired")); }
		if (!U.bMonster && U.Morale < 20.f) { return XWText::Get(TEXT("UI.Battle.TagLow")); }
		return FText::GetEmpty();
	}

	/** 战场上一个人（B4）：头像、名、神性条、心气条、小标；轮到的金底 */
	TSharedRef<SWidget> Chip(const FBattleUnit& U, bool bActor, const FText& Float)
	{
		const bool bOurs = IsOurs(U);
		const FText Name = FText::FromString(U.City.IsSet() ? CityName(U.City).ToString() + TEXT(" ") + ShownName(U) : ShownName(U));
		return SNew(SBox).WidthOverride(150.f)
		[
			SNew(SOverlay).RenderOpacity(U.bStanding ? 1.f : 0.5f)
			+ SOverlay::Slot()[Solid(bActor ? RedTab : Panel2)]
			+ SOverlay::Slot().HAlign(HAlign_Left)[Solid(bActor ? Gold : (bOurs ? Line2 : RedDark), 3.f, 0.f)]
			+ SOverlay::Slot().Padding(FMargin(10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[XWC3Portrait::Make(U.Person, bOurs ? TEXT("pframe") : TEXT("pframered"), Dim, 36.f)]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Name, Sans(ESize::ExtraSmall, true), bActor ? GoldLight : Cream)]
						+ SHorizontalBox::Slot().AutoWidth()[Label(Float, Sans(ESize::S, true), Bad)]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Bar(U.MaxHealth > 0.f ? U.Health / U.MaxHealth : 0.f, God, 84.f)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)[U.bMonster ? SNullWidget::NullWidget : Bar(U.Morale / 100.f, Gold, 84.f)]
					+ SVerticalBox::Slot().AutoHeight()[Label(TagOf(U), Sans(ESize::ExtraSmall), U.bInspired ? Gold : Bad)]
				]
			]
		];
	}

	/** 一侧的一块（B5、B6） */
	TSharedRef<SWidget> SideBlock(bool bOurs, const TArray<FBattleUnit>& Units, FSimpleDelegate Refresh)
	{
		TArray<const FBattleUnit*> Mine;
		for (const FBattleUnit& U : Units) { if (IsOurs(U) == bOurs) { Mine.Add(&U); } }
		int32 Standing = 0, Down = 0, Broke = 0;
		for (const FBattleUnit* U : Mine) { if (U->bStanding) { ++Standing; } else { ++Down; } if (U->Break != EMoraleBreak::None) { ++Broke; } }
		const FText Head = bOurs
			? Fmt(TEXT("UI.Battle.OursHead"), TEXT("N"), XWText::Int(Mine.Num()), TEXT("A"), XWText::Int(Standing), TEXT("B"), XWText::Int(Down))
			: Fmt(IsMonsterSide(false) ? TEXT("UI.Battle.TheirsHeadMonster") : TEXT("UI.Battle.TheirsHead"), TEXT("Side"), SideName(false), TEXT("N"), XWText::Int(Mine.Num()), TEXT("A"), XWText::Int(Standing), TEXT("B"), XWText::Int(Broke));
		bool& bOpen = bOurs ? S().bOursOpen : S().bTheirsOpen;
		bool& bMore = bOurs ? S().bMoreOurs : S().bMoreTheirs;
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		// 一方的标题：左栏 300 宽，长了折行（单行链接会把「崩溃 N」截掉）
		Body->AddSlot().AutoHeight()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).Cursor(EMouseCursor::Hand)
			.OnClicked_Lambda([Flag = &bOpen, Refresh]() { *Flag = !*Flag; Refresh.ExecuteIfBound(); return FReply::Handled(); })
			[Label(FText::Format(FText::FromString(TEXT("{0}  {1}")), FText::FromString(bOpen ? TEXT("▼") : TEXT("▶")), Head), Kai(ESize::B, true), Cream, true, 270.f)]];
		if (bOpen)
		{
			const int32 Show = bMore ? Mine.Num() : FMath::Min(4, Mine.Num());
			for (int32 I = 0; I < Show; ++I)
			{
				const FBattleUnit& U = *Mine[I];
				const FText Name = FText::FromString(U.City.IsSet() ? CityName(U.City).ToString() + TEXT(" ") + ShownName(U) : ShownName(U));
				Body->AddSlot().AutoHeight().Padding(0.f, 3.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[XWC3Portrait::Make(U.Person, bOurs ? TEXT("pframe") : TEXT("pframered"), Dim, 30.f)]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(U.City.IsSet() ? Fmt(TEXT("UI.Battle.Garrison"), TEXT("Who"), Name) : Name, Sans(ESize::S, true), Cream)]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(U.MaxHealth > 0.f ? U.Health / U.MaxHealth : 0.f, God, 90.f)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[U.bMonster ? SNullWidget::NullWidget : Bar(U.Morale / 100.f, Gold, 60.f)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(TagOf(U), Sans(ESize::ExtraSmall), U.bInspired ? Gold : Bad)]
						]
					]
				];
			}
			if (Mine.Num() > 4)
			{
				Body->AddSlot().AutoHeight()[SNew(SLink).Text(bMore ? XWText::Get(TEXT("UI.Battle.Fold")) : Fmt(TEXT("UI.Battle.MorePeople"), TEXT("N"), XWText::Int(Mine.Num() - 4))).Font(Sans(ESize::ExtraSmall))
					.OnClicked(FSimpleDelegate::CreateLambda([Flag = &bMore, Refresh]() { *Flag = !*Flag; Refresh.ExecuteIfBound(); }))];
			}
		}
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(12.f, 8.f))[Body];
	}

	class SBattleView;
	void OpenResultCard();

	class SBattleView : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBattleView) {}
		SLATE_END_ARGS()
		static TWeakPtr<SBattleView>& Live() { static TWeakPtr<SBattleView> V; return V; }

		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(60.f, 40.f, 0.f, 0.f))
				[SNew(SBox).WidthOverride(1480.f).HeightOverride(820.f)[SAssignNew(Body, SBox)]]
			];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::SpaceBar) { TogglePlay(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Left) { PrevRound(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Right) { NextRound(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); }
			Live().Reset();
		}
		static void Refresh() { if (TSharedPtr<SBattleView> V = Live().Pin()) { V->Rebuild(); } }

		void TogglePlay()
		{
			S().bPlaying = !S().bPlaying;
			if (S().bPlaying && !Timer.IsValid())
			{
				Timer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SBattleView::StepTimer));
			}
			Rebuild();
		}
		void PrevRound() { S().RoundIdx = FMath::Max(0, S().RoundIdx - 1); S().ActIdx = 0; Rebuild(); }
		void NextRound()
		{
			if (S().RoundIdx + 1 < S().Rec.Rounds.Num()) { ++S().RoundIdx; S().ActIdx = 0; Rebuild(); }
			else { JumpEnd(); }
		}
		void JumpEnd()
		{
			S().RoundIdx = FMath::Max(0, S().Rec.Rounds.Num() - 1);
			S().ActIdx = MAX_int32;
			S().bPlaying = false;
			Rebuild();
			ShowResult();
		}
		void ShowResult() { S().bShownResult = true; OpenResultCard(); }

		/** 一步：这一轮下一下；这一轮放完进下一轮；全部放完停下、出战果卡 */
		EActiveTimerReturnType StepTimer(double Now, float)
		{
			if (!S().bPlaying) { Timer.Reset(); return EActiveTimerReturnType::Stop; }
			const double Every = S().bFast ? 0.35 : 0.7;
			if (Now - LastStep < Every) { return EActiveTimerReturnType::Continue; }
			LastStep = Now;
			TArray<const FBattleAct*> Acts;
			ActsOfRound(S().RoundIdx, Acts);
			if (S().ActIdx < Acts.Num()) { ++S().ActIdx; }
			else if (S().RoundIdx + 1 < S().Rec.Rounds.Num()) { ++S().RoundIdx; S().ActIdx = 0; }
			else
			{
				S().bPlaying = false;
				Timer.Reset();
				Rebuild();
				if (!S().bShownResult) { ShowResult(); }
				return EActiveTimerReturnType::Stop;
			}
			Rebuild();
			return EActiveTimerReturnType::Continue;
		}

		void Rebuild()
		{
			const FXWWorld* Wd = W();
			if (!Wd) { Body->SetContent(SNullWidget::NullWidget); return; }
			const FBattleRecord& R = S().Rec;
			const int32 RoundsPerYear = FMath::Max(1, Wd->CombatParams.BattleRoundsPerYear);
			const int32 Round = R.Rounds.IsValidIndex(S().RoundIdx) ? R.Rounds[S().RoundIdx].Round : 1;
			TArray<FBattleUnit> Units;
			UnitsNow(Units);
			const FBattleAct* Last = LastAct();
			const FSimpleDelegate Re = FSimpleDelegate::CreateStatic(&SBattleView::Refresh);

			// B1 页头
			FText Origin;
			if (R.CivA.IsSet() && R.CivB.IsSet())
			{
				const FWarRecord* War = XWPacts::FindWar(*Wd, R.CivA, R.CivB);
				if (!War) { War = XWPacts::FindWar(*Wd, R.CivB, R.CivA); }
				if (War) { Origin = Fmt(TEXT("UI.Battle.Origin"), TEXT("Civ"), War->By == Me() ? XWText::Get(TEXT("UI.Battle.Us")) : CivName(War->By), TEXT("Year"), YearOf(War->StartTurn)); }
			}
			FText Right = Fmt(TEXT("UI.Battle.YearRound"), TEXT("Year"), YearOf(R.Turn), TEXT("R"), XWText::Int(Round), TEXT("M"), XWText::Int(RoundsPerYear));
			const FGodWar* Gw = ActiveGodWar();
			const int32 MaxYears = XWParams::Get<FStarBattleParams>().FightYearsMax;
			if (Gw) { Right = Fmt(TEXT("UI.Battle.YearRoundGod"), TEXT("Year"), YearOf(R.Turn), TEXT("Y"), XWText::Int(R.Turn - Gw->Since + 1), TEXT("YM"), XWText::Int(MaxYears), TEXT("R"), XWText::Int(Round), TEXT("M"), XWText::Int(RoundsPerYear)); }
			const TCHAR* TitleKey = R.bGodWar ? TEXT("UI.Battle.TitleGod") : R.bShub ? TEXT("UI.Battle.TitleShub") : TEXT("UI.Battle.Title");
			TSharedRef<SVerticalBox> Head = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[Label(Fmt(Origin.IsEmpty() ? TEXT("UI.Battle.HeadLineNoWar") : TEXT("UI.Battle.HeadLine"), TEXT("Place"), PlaceText(), TEXT("A"), SideName(true), TEXT("B"), SideName(false), TEXT("Origin"), Origin), Kai(ESize::L), Cream)]   // 不是两国交战（打怪物、神）就没有「起因」那一截
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f)[Label(Right, Sans(ESize::M, true), Gold)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CloseButton(FSimpleDelegate::CreateStatic(&SBattleView::Close))]
				];
			// B3 大血条
			AddGodBar(Head, Wd, R, Units, Gw, MaxYears);

			// B4 战场：本方左、敌方右；中间这一下
			TSharedRef<SWidget> Field = BattleField(R, Units, Last);

			// B7 战况：放到这里为止，新的在上
			TSharedRef<SVerticalBox> Lines = BattleLogLines(R);

			// B8 出手顺序：这一轮还没出手的，接着下一轮
			TSharedRef<SHorizontalBox> Order = BattleOrderBar(R);

			// B2 播放控制
			TSharedRef<SHorizontalBox> Ctl = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(130.f).Text(XWText::Get(TEXT("UI.Battle.Prev"))).OnClicked(FSimpleDelegate::CreateSP(this, &SBattleView::PrevRound))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(S().bPlaying ? TEXT("UI.Battle.Pause") : TEXT("UI.Battle.Play"))).OnClicked(FSimpleDelegate::CreateSP(this, &SBattleView::TogglePlay))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(S().bFast ? EButton::Main : EButton::Second).Width(90.f).Text(XWText::Get(TEXT("UI.Battle.Fast"))).OnClicked(FSimpleDelegate::CreateLambda([]() { S().bFast = !S().bFast; Refresh(); }))]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(200.f).Text(XWText::Get(TEXT("UI.Battle.Jump"))).OnClicked(FSimpleDelegate::CreateSP(this, &SBattleView::JumpEnd))];

			Body->SetContent(
				SNew(SPanelC3).Title(XWText::Get(TitleKey)).Padding(FMargin(28.f, 46.f, 28.f, 14.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Head]
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 12.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(300.f)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot().Padding(0.f, 0.f, 0.f, 8.f)[SideBlock(true, Units, Re)]
								+ SScrollBox::Slot()[SideBlock(false, Units, Re)]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(14.f, 0.f)[Field]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).WidthOverride(380.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(12.f, 8.f))[SNew(SScrollBox) + SScrollBox::Slot()[Lines]]]]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Order]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[Keys({ { XWText::Get(TEXT("UI.Battle.KeySpace")), XWText::Get(TEXT("UI.Battle.KeySpaceDo")) }, { FText::FromString(TEXT("← →")), XWText::Get(TEXT("UI.Battle.KeyArrowsDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Battle.KeyEscDo")) } })]
						+ SHorizontalBox::Slot().AutoWidth()[Ctl]
					]
				]);
		}
	private:
		// B3 神战、远征的大血条：加在页头下面
		static void AddGodBar(const TSharedRef<SVerticalBox>& Head, const FXWWorld* Wd, const FBattleRecord& R, const TArray<FBattleUnit>& Units, const FGodWar* Gw, int32 MaxYears)
		{
			if (R.bGodWar || R.bShub)
			{
				for (const FBattleUnit& U : Units)
				{
					if (!U.bMonster) { continue; }
					const FText Who = R.bShub ? XWText::Get(TEXT("UI.GodWar.Shub")) : GodName(R.God);
					const int32 Left = Gw ? FMath::Max(0, MaxYears - (Wd->GetCurrentTurn() - Gw->Since)) : 0;
					Head->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(Fmt(TEXT("UI.Battle.GodBar"), TEXT("Who"), Who, TEXT("A"), Num(U.Health), TEXT("B"), Num(U.MaxHealth)), Sans(ESize::M, true), GodLight)]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Bar(U.MaxHealth > 0.f ? U.Health / U.MaxHealth : 0.f, God, 700.f)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(Fmt(TEXT("UI.Battle.GodBarLeft"), TEXT("M"), XWText::Int(MaxYears), TEXT("N"), XWText::Int(Left)), Sans(ESize::S), Dim)]
					];
					break;
				}
			}
		}

		// B4 战场：本方左、敌方右，中间这一下
		static TSharedRef<SWidget> BattleField(const FBattleRecord& R, const TArray<FBattleUnit>& Units, const FBattleAct* Last)
		{
			TSharedRef<SWrapBox> OursW = SNew(SWrapBox).PreferredSize(320.f).UseAllottedSize(true);
			TSharedRef<SWrapBox> TheirsW = SNew(SWrapBox).PreferredSize(320.f).UseAllottedSize(true);
			for (const FBattleUnit& U : Units)
			{
				const bool bActor = Last && Last->Actor == U.Person;
				const FText Float = Last && Last->Target == U.Person && Last->Kind == EBattleActKind::Hit ? FText::Format(FText::FromString(TEXT("−{0}")), Num(Last->Amount)) : FText::GetEmpty();
				(IsOurs(U) ? OursW : TheirsW)->AddSlot().Padding(0.f, 0.f, 8.f, 8.f)[Chip(U, bActor, Float)];
			}
			TSharedRef<SWidget> Field = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor((R.bGodWar || R.bShub) ? FLinearColor(0.03f, 0.02f, 0.08f, 1.f) : Ink2)).Padding(FMargin(14.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[OursW]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f)
				[SNew(SBox).WidthOverride(220.f)[Label(Last ? ActLine(*Last) : XWText::Get(TEXT("UI.Battle.RoundStart")), Kai(ESize::B, true), GoldLight, true, 220.f)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[TheirsW]
			];
			return Field;
		}

		// B7 战况：放到这里为止的几句，新的在上
		static TSharedRef<SVerticalBox> BattleLogLines(const FBattleRecord& R)
		{
			TArray<const FBattleAct*> Done;
			for (int32 Ri = 0; Ri <= S().RoundIdx && Ri < R.Rounds.Num(); ++Ri)
			{
				TArray<const FBattleAct*> Acts;
				ActsOfRound(Ri, Acts);
				const int32 N = Ri < S().RoundIdx ? Acts.Num() : FMath::Min(S().ActIdx, Acts.Num());
				for (int32 I = 0; I < N; ++I) { Done.Add(Acts[I]); }
			}
			TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
			Lines->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Label(Fmt(TEXT("UI.Battle.LogHead"), TEXT("N"), XWText::Int(Done.Num())), Kai(ESize::B, true), Cream)];
			const int32 ShowN = S().bAllLines ? Done.Num() : FMath::Min(4, Done.Num());
			for (int32 I = 0; I < ShowN; ++I) { Lines->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(ActLine(*Done[Done.Num() - 1 - I]), Sans(ESize::S), XWTheme::Text, true, 356.f)]; }
			if (Done.Num() > 4)
			{
				Lines->AddSlot().AutoHeight().Padding(0.f, 4.f)[SNew(SLink).Text(XWText::Get(S().bAllLines ? TEXT("UI.Battle.Fold") : TEXT("UI.Battle.AllLines"))).Font(Sans(ESize::ExtraSmall))
					.OnClicked(FSimpleDelegate::CreateLambda([]() { S().bAllLines = !S().bAllLines; Refresh(); }))];
			}
			return Lines;
		}

		// B8 出手顺序条：这一轮还没出手的，接着下一轮
		static TSharedRef<SHorizontalBox> BattleOrderBar(const FBattleRecord& R)
		{
			TSet<FPersonHandle> Acted;
			{
				TArray<const FBattleAct*> Acts;
				ActsOfRound(S().RoundIdx, Acts);
				for (int32 I = 0; I < FMath::Min(S().ActIdx, Acts.Num()); ++I) { if (Acts[I]->Kind == EBattleActKind::Hit) { Acted.Add(Acts[I]->Actor); } }
			}
			TSharedRef<SHorizontalBox> Order = SNew(SHorizontalBox);
			Order->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(XWText::Get(TEXT("UI.Battle.Order")), Sans(ESize::S, true), Dim)];
			int32 Shown = 0;
			auto AddOrder = [&](const FBattleRound& Rd, bool bSkipActed)
			{
				for (const FBattleUnit& U : Rd.Units)
				{
					if (Shown >= 12) { return; }
					if (bSkipActed && Acted.Contains(U.Person)) { continue; }
					Order->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[XWC3Portrait::Make(U.Person, IsOurs(U) ? TEXT("pframe") : TEXT("pframered"), Dim, 30.f)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(FText::FromString(ShownName(U)), Sans(ESize::ExtraSmall), IsOurs(U) ? Gold : Bad)]
					];
					++Shown;
				}
			};
			if (R.Rounds.IsValidIndex(S().RoundIdx)) { AddOrder(R.Rounds[S().RoundIdx], true); }
			if (R.Rounds.IsValidIndex(S().RoundIdx + 1))
			{
				Order->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 14.f, 0.f)[Label(Fmt(TEXT("UI.Battle.NextRound"), TEXT("R"), XWText::Int(R.Rounds[S().RoundIdx + 1].Round)), Sans(ESize::S, true), Gold)];
				AddOrder(R.Rounds[S().RoundIdx + 1], false);
			}
			return Order;
		}

		TSharedPtr<SBox> Body;
		TSharedPtr<FActiveTimerHandle> Timer;
		double LastStep = 0.0;
	};

	/** 本年战果卡（B10，卡片层） */
	class SResultCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SResultCard) {}
		SLATE_END_ARGS()
		static TWeakPtr<SResultCard>& Live() { static TWeakPtr<SResultCard> V; return V; }
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
			Live().Reset();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter || E.GetKey() == EKeys::Escape) { CloseAll(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void CloseAll() { Close(); SBattleView::Close(); }

		void Construct(const FArguments&)
		{
			const FBattleRecord& R = S().Rec;
			const FXWWorld* Wd = W();
			FText Word, Sentence;
			Outcome(Word, Sentence);
			TArray<FBattleUnit> End;
			UnitsEnd(End);
			auto SideLine = [&End](bool bOurs)
			{
				int32 N = 0, Down = 0, Broke = 0;
				FString Names;
				for (const FBattleUnit& U : End)
				{
					if (IsOurs(U) != bOurs) { continue; }
					++N;
					if (!U.bStanding) { ++Down; if (Names.Len() < 40) { Names += (Names.IsEmpty() ? TEXT("") : TEXT(" ")) + ShownName(U); } }
					if (U.Break != EMoraleBreak::None) { ++Broke; }
				}
				return Fmt(IsMonsterSide(bOurs) ? TEXT("UI.Battle.ResSideMonster") : TEXT("UI.Battle.ResSide"), TEXT("N"), XWText::Int(N), TEXT("Down"), XWText::Int(Down), TEXT("Broke"), XWText::Int(Broke), TEXT("Names"), FText::FromString(Names));
			};
			int32 OursCaught = 0, TheirsCaught = 0, Inspired = 0, Broke = 0;
			for (const FBattleAct& A : R.Acts)
			{
				bool bTargetOurs = false;
				for (const FBattleUnit& U : End) { if (U.Person == A.Target) { bTargetOurs = IsOurs(U); } }
				if (A.Kind == EBattleActKind::Captured) { (bTargetOurs ? OursCaught : TheirsCaught)++; }
				if (A.Kind == EBattleActKind::Inspired && bTargetOurs) { ++Inspired; }
				if (A.Kind == EBattleActKind::Broke && !bTargetOurs) { ++Broke; }
			}
			FText Score = XWText::Get(TEXT("UI.Battle.NoScore"));
			if (R.bScore && Wd && OurSide().IsSet() && TheirSide().IsSet())
			{
				const float Now = XWPacts::GetWarScore(*Wd, OurSide(), TheirSide());
				const float Then = OurSide() == R.CivA ? R.ScoreA : R.ScoreB;
				const float D = Now - Then;
				const FText Delta = FMath::Abs(D) < 0.5f ? XWText::Get(TEXT("UI.Battle.NoChange")) : FText::FromString((D > 0 ? TEXT("+") : TEXT("−")) + FString::FromInt(FMath::RoundToInt(FMath::Abs(D))));
				Score = Fmt(TEXT("UI.Battle.ScoreLine"), TEXT("A"), Num(Now), TEXT("B"), Num(XWPacts::GetWarScore(*Wd, TheirSide(), OurSide())), TEXT("D"), Delta);
			}
			FText Next = XWText::Get(TEXT("UI.Battle.NextNone"));
			if (TheirsCaught > 0) { Next = Fmt(TEXT("UI.Battle.NextCaught"), TEXT("N"), XWText::Int(TheirsCaught)); }
			else if (OursCaught > 0) { Next = Fmt(TEXT("UI.Battle.NextLost"), TEXT("N"), XWText::Int(OursCaught)); }
			const int32 Rounds = R.Rounds.Num();
			auto Row = [](const FText& Name, const FText& Val)
			{
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(90.f)[Label(Name, Sans(ESize::M), Dim)]]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Val, Sans(ESize::M), Cream, true, 440.f)];
			};
			const FCivilizationHandle Enemy = TheirSide();
			const FCivilizationHandle Ours = OurSide();
			XWC3Chronicle::FFocus Pair; Pair.CivA = Ours; Pair.CivB = Enemy;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(700.f)   // 底下一排四颗钮让开左右下角花
					[
						SNew(SPanelC3).Title(XWText::Get(TEXT("UI.Battle.ResultTitle"))).Padding(FMargin(30.f, 48.f, 30.f, 18.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Word, Kai(ESize::Heading2, true), GoldLight)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 4.f)[Label(Fmt(TEXT("UI.Battle.ResLine"), TEXT("Place"), PlaceText(), TEXT("Year"), YearOf(R.Turn), TEXT("R"), XWText::Int(Rounds)), Sans(ESize::S), Dim)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 12.f)[Label(Sentence, Sans(ESize::M), XWTheme::Text, true, 560.f)]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[Row(SideName(true), SideLine(true))]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[Row(SideName(false), SideLine(false))]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[SNew(SBox).Visibility(R.bScore ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)[Row(XWText::Get(TEXT("UI.Battle.Score")), Score)]]   // 不是两国交战（打怪、样例仗）不计战果分：不写这一行
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[Row(XWText::Get(TEXT("UI.Battle.Morale")), Fmt(TEXT("UI.Battle.MoraleLine"), TEXT("A"), XWText::Int(Broke), TEXT("B"), XWText::Int(Inspired)))]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[Row(XWText::Get(TEXT("UI.Battle.Next")), Next)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 16.f, 0.f, 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(110.f).Text(XWText::Get(TEXT("UI.Battle.Replay"))).OnClicked(FSimpleDelegate::CreateLambda([]()
									{ Close(); S().RoundIdx = 0; S().ActIdx = 0; S().bShownResult = false; S().bPlaying = false; if (TSharedPtr<SBattleView> V = SBattleView::Live().Pin()) { V->TogglePlay(); } }))]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(120.f).Text(XWText::Get(TEXT("UI.Battle.ToChronicle"))).OnClicked(FSimpleDelegate::CreateLambda([Pair]()
									{ CloseAll(); XWC3Chronicle::Open(XWC3Chronicle::EFilter::War, Pair); }))]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(XWText::Get(TEXT("UI.Battle.ToWars"))).bEnabled(Enemy.IsSet()).OnClicked(FSimpleDelegate::CreateLambda([Enemy]()
									{ CloseAll(); XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Wars, Enemy); }))]
								+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(120.f).Text(XWText::Get(TEXT("UI.Battle.CloseEnter"))).OnClicked(FSimpleDelegate::CreateStatic(&SResultCard::CloseAll))]
							]
						]
					]
				]
			];
		}
	};

	void OpenResultCard()
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (SResultCard::Live().IsValid()) { SResultCard::Close(); }
		TSharedRef<SResultCard> C = SNew(SResultCard);
		SResultCard::Live() = C;
		Host->Push(SXWLayerHost::ELayer::Card, C, /*bDim*/ false);
		FSlateApplication::Get().SetKeyboardFocus(C);
	}

	bool Start(const FBattleRecord* Rec, bool bResultOnly)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Rec || !Host.IsValid()) { return false; }
		S() = FState();
		S().Rec = *Rec;
		if (!SBattleView::Live().IsValid())
		{
			TSharedRef<SBattleView> V = SNew(SBattleView);
			SBattleView::Live() = V;
			Host->Push(SXWLayerHost::ELayer::Page, V, /*bDim*/ false);
			FSlateApplication::Get().SetKeyboardFocus(V);
		}
		else { SBattleView::Refresh(); }
		if (bResultOnly) { if (TSharedPtr<SBattleView> V = SBattleView::Live().Pin()) { V->JumpEnd(); } }
		return true;
	}

	const FBattleRecord* FindPair(FCivilizationHandle A, FCivilizationHandle B, int32 Turn)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return nullptr; }
		TArray<const FBattleRecord*> All;
		XWBattleLog::GetVisible(*Wd, Me(), Turn, All);
		for (const FBattleRecord* R : All) { if ((R->CivA == A && R->CivB == B) || (R->CivA == B && R->CivB == A)) { return R; } }
		return nullptr;
	}
}

namespace XWC3Battle
{
	using namespace XWC3BattleImpl;

	bool Open(int32 Index)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return false; }
		TArray<const FBattleRecord*> All;
		XWBattleLog::GetVisible(*Wd, Me(), INDEX_NONE, All);
		if (!All.IsValidIndex(Index)) { UE_LOG(LogXW, Display, TEXT("[XW.UI] no visible battle #%d this year (%d recorded)"), Index, All.Num()); return false; }
		return Start(All[Index], false);
	}

	bool OpenPair(FCivilizationHandle A, FCivilizationHandle B, int32 Turn) { return Start(FindPair(A, B, Turn), false); }
	bool HasPair(FCivilizationHandle A, FCivilizationHandle B, int32 Turn) { return FindPair(A, B, Turn) != nullptr; }
	bool IsOpen() { return SBattleView::Live().IsValid(); }

	bool OpenResult(int32 Index)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return false; }
		TArray<const FBattleRecord*> All;
		XWBattleLog::GetVisible(*Wd, Me(), INDEX_NONE, All);
		if (!All.IsValidIndex(Index)) { UE_LOG(LogXW, Display, TEXT("[XW.UI] no visible battle #%d this year (%d recorded)"), Index, All.Num()); return false; }
		return Start(All[Index], true);
	}
}
