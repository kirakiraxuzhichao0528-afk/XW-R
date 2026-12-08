// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWGodWarTeam.h"

#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "World/Adam.h"
#include "World/CombatStats.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/GodWar.h"
#include "World/Holdings.h"
#include "World/XWWorld.h"

namespace XWC3GodWarImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const FName GodWarId(TEXT("GodWar"));
	const FName ShubId(TEXT("ShubExpedition"));

	const FXWWorld* W() { return XWC3Court::World(); }
	FCivilizationHandle Me() { return XWC3Court::YogCiv(); }
	bool IsShub(FName Id) { return Id == ShubId; }
	const FStarBattleParams& SP() { return XWParams::Get<FStarBattleParams>(); }
	const FExpeditionParams& EP() { return XWParams::Get<FExpeditionParams>(); }
	int32 MaxTeam(FName Id) { return IsShub(Id) ? EP().MaxTeam : SP().MaxTeam; }
	FText Year(int32 Turn) { return W() ? XWText::Int(XWCourtDay::GetCalendarOfTurn(*W(), Turn).Year) : FText::GetEmpty(); }
	FText Num(float V) { return XWText::Int(FMath::RoundToInt(V)); }
	FText PersonName(FPersonHandle P) { return W() && P.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W(), P)) : FText::GetEmpty(); }

	/** 能打的、在地上的神（同 `XWGodWar::Check` 的头一条） */
	void EarthGods(TArray<FGodHandle>& Out)
	{
		Out.Reset();
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		TArray<FGodHandle> All;
		Wd->GetGods().GetAllGods(All);
		for (FGodHandle H : All)
		{
			const FGod* G = Wd->GetGods().Find(H);
			if (G && G->IsAlive() && !G->bIsPlayerGod && G->Presence == EGodPresence::Earth && G->EarthTile != INDEX_NONE && !XWGodWar::GetUnitOf(*Wd, H).IsNone()) { Out.Add(H); }
		}
	}
	FGodHandle GodOf(const FXWCommand& D) { return W() ? XWGodWar::FindGodAt(*W(), D.Tile) : FGodHandle(); }
	FText GodName(FGodHandle H) { const FGod* G = W() ? W()->GetGods().Find(H) : nullptr; return G ? FText::FromString(G->Name) : FText::GetEmpty(); }
	FText GodKind(FGodHandle H) { const FGod* G = W() ? W()->GetGods().Find(H) : nullptr; return XWText::Get(G && G->IsBeyondOuter() ? TEXT("UI.GodWar.Outer") : TEXT("UI.GodWar.OldOne")); }
	/** 别国的编队在打它 */
	FCivilizationHandle BusyBy(FGodHandle H)
	{
		if (!W()) { return FCivilizationHandle(); }
		for (const FGodWar& Gw : W()->GodWars.Active) { if (Gw.God == H) { return Gw.Civ; } }
		return FCivilizationHandle();
	}
	FText CivName(FCivilizationHandle C) { const FCivilization* X = W() ? W()->GetEntities().FindCivilization(C) : nullptr; return X ? FText::FromString(X->Name) : FText::GetEmpty(); }

	/** 落在哪：最近的城「某城外」（同人物面板的拼法），没有城写格号 */
	FText WhereOf(int32 Tile)
	{
		const FXWWorld* Wd = W();
		if (!Wd || Tile == INDEX_NONE) { return FText::GetEmpty(); }
		const FCity* Best = nullptr;
		int32 BestD = MAX_int32;
		Wd->GetCities().ForEachCity([&](FCityHandle, const FCity& C)
		{
			if (C.CenterTile == INDEX_NONE) { return; }
			const int32 D = Wd->GetGrid().GetDistance(C.CenterTile, Tile);
			if (D < BestD) { BestD = D; Best = &C; }
		});
		if (Best && BestD == 0) { return FText::FromString(Best->Name); }
		return Best ? Fmt(TEXT("UI.GodWar.OutsideCity"), TEXT("City"), FText::FromString(Best->Name)) : Fmt(TEXT("UI.GodWar.AtTile"), TEXT("N"), XWText::Int(Tile));
	}

	float TargetBlood(const FXWCommand& D, FName Id) { return W() ? XWGodWar::GetBlood(*W(), IsShub(Id) ? FGodHandle() : GodOf(D)) : 0.f; }
	float TeamBlood(const FXWCommand& D) { return W() ? XWGodWar::GetTeamBlood(*W(), D.People) : 0.f; }
	float Treasury() { return W() ? XWHoldings::Get(*W(), FHolder::Treasury(Me()), EYieldType::Divinity) : 0.f; }

	FText ResultText(EGodWarResult R) { return XWText::Get(*(FString(TEXT("UI.GodWar.Result.")) + GetGodWarResultId(R))); }

	EGodWarResult CheckAll(const FXWCommand& D, FName Id)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return EGodWarResult::NoTeam; }
		return IsShub(Id) ? XWGodWar::CheckExpedition(*Wd, Me(), D.People) : XWGodWar::Check(*Wd, Me(), GodOf(D), D.People);
	}

	/** 化身、亚当（远征锁着的两格） */
	bool Locked(FName Id, FPersonHandle P) { return IsShub(Id) && W() && (P == W()->GetProtagonist() || P == W()->Adam); }

	/** 编队按神性从高到低，远征的两格锁在最前 */
	void SortTeam(FXWCommand& D, FName Id)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		D.People.StableSort([Wd, Id](const FPersonHandle& A, const FPersonHandle& B)
		{
			const bool bLockedA = Locked(Id, A), bLockedB = Locked(Id, B);
			if (bLockedA != bLockedB) { return bLockedA; }
			if (bLockedA && bLockedB) { return A == Wd->GetProtagonist(); }
			const FPerson* PA = Wd->GetEntities().FindPerson(A);
			const FPerson* PB = Wd->GetEntities().FindPerson(B);
			return (PA ? PA->GetHeldDivinity() : 0.f) > (PB ? PB->GetHeldDivinity() : 0.f);
		});
	}

	/** 可编入的人：本国（远征加上亚当）每人一条，能编的按神性排，不能编的只列有序列的人 */
	void Candidates(FName Id, TArray<FPersonHandle>& Ok, TArray<TPair<FPersonHandle, EGodWarResult>>& No)
	{
		Ok.Reset(); No.Reset();
		const FXWWorld* Wd = W();
		const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(Me()) : nullptr;
		if (!C) { return; }
		TArray<FPersonHandle> All = C->People;
		if (IsShub(Id) && Wd->Adam.IsSet()) { All.AddUnique(Wd->Adam); }
		for (FPersonHandle H : All)
		{
			const FPerson* P = Wd->GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			const EGodWarResult R = XWGodWar::CheckMember(*Wd, Me(), H, IsShub(Id));
			if (R == EGodWarResult::Ok) { Ok.Add(H); }
			else if (P->Rank != ESequenceRank::Mortal || P->bProtagonist) { No.Add(TPair<FPersonHandle, EGodWarResult>(H, R)); }
		}
		auto Blood = [Wd](FPersonHandle H) { const FPerson* P = Wd->GetEntities().FindPerson(H); return P ? P->GetHeldDivinity() : 0.f; };
		Ok.StableSort([&Blood](const FPersonHandle& A, const FPersonHandle& B) { return Blood(A) > Blood(B); });
		No.StableSort([&Blood](const TPair<FPersonHandle, EGodWarResult>& A, const TPair<FPersonHandle, EGodWarResult>& B) { return Blood(A.Key) > Blood(B.Key); });
	}

	bool& ShowNo() { static bool bValue = false; return bValue; }

	TSharedRef<SWidget> Fill(const FLinearColor& Col, float Wd = 0.f, float H = 0.f)
	{
		return SNew(SBox).WidthOverride(Wd > 0.f ? Wd : FOptionalSize()).HeightOverride(H > 0.f ? H : FOptionalSize())[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))];
	}
	TSharedRef<SWidget> Press(const TSharedRef<SWidget>& Content, FSimpleDelegate OnClick, bool bEnabled = true)
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() { OnClick.ExecuteIfBound(); return FReply::Handled(); })[Content];
	}
	/** 一行的底：选中红底金边，否则深底灰边 */
	TSharedRef<SWidget> RowBox(const TSharedRef<SWidget>& Content, bool bPicked, bool bDim = false)
	{
		return SNew(SOverlay).RenderOpacity(bDim ? 0.55f : 1.f)
			+ SOverlay::Slot()[Fill(bPicked ? RedTab : Panel2)]
			+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bPicked ? Gold : Line2, 3.f, 0.f)]
			+ SOverlay::Slot().Padding(FMargin(14.f, 6.f))[Content];
	}

	/** 一人一行（F4、F8） */
	TSharedRef<SWidget> PersonRow(FXWCommand* D, FName Id, FPersonHandle H, EGodWarResult Why, FSimpleDelegate OnChanged)
	{
		const FXWWorld* Wd = W();
		const FPerson* P = Wd ? Wd->GetEntities().FindPerson(H) : nullptr;
		if (!P) { return SNullWidget::NullWidget; }
		const bool bIn = D->People.Contains(H);
		const bool bOk = Why == EGodWarResult::Ok;
		FText Sub = Fmt(TEXT("UI.GodWar.PersonSub"), TEXT("Rank"), FText::FromString(GetSequenceRankName(P->Rank)), TEXT("N"), Num(P->GetHeldDivinity()));
		if (P->bProtagonist) { Sub = Fmt(TEXT("UI.GodWar.HeroSub"), TEXT("N"), Num(P->GetHeldDivinity())); }
		else if (Wd->Adam == H) { Sub = Fmt(TEXT("UI.GodWar.AdamSub"), TEXT("Year"), Year(Wd->AdamState.FreedTurn), TEXT("N"), Num(P->GetHeldDivinity())); }
		FText State;
		FLinearColor StateCol = Dim;
		if (!bOk) { State = ResultText(Why); StateCol = Bad; }
		else if (Locked(Id, H)) { State = XWText::Get(TEXT("UI.GodWar.Locked")); StateCol = Gold; }
		else if (bIn) { State = XWText::Get(TEXT("UI.GodWar.Picked")); StateCol = Gold; }
		else if (D->People.Num() >= MaxTeam(Id)) { State = ResultText(EGodWarResult::TooMany); StateCol = Bad; }
		else { State = XWText::Get(TEXT("UI.GodWar.ClickAdd")); }
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Label(State, Sans(ESize::S, true), StateCol)];
		if (bOk && Wd && XWErrands::IsBusy(*Wd, H)) { Right->AddSlot().AutoHeight().HAlign(HAlign_Right)[Label(XWText::Get(TEXT("UI.GodWar.OnErrand")), Sans(ESize::ExtraSmall), Dim)]; }   // 在办差事的照样能编入
		TSharedRef<SWidget> Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[XWC3Portrait::Make(H, TEXT("pframe"), Dim, 40.f)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(PersonName(H), Kai(ESize::B, true), bIn ? GoldLight : Cream)]
				+ SVerticalBox::Slot().AutoHeight()[Label(Sub, Sans(ESize::ExtraSmall), Dim)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Right];
		const bool bCanToggle = bOk && !Locked(Id, H) && (bIn || D->People.Num() < MaxTeam(Id));
		return Press(RowBox(Body, bIn, !bOk), FSimpleDelegate::CreateLambda([D, Id, H, OnChanged]()
		{
			if (D->People.Contains(H)) { D->People.Remove(H); } else { D->People.Add(H); }
			SortTeam(*D, Id);
			OnChanged.ExecuteIfBound();
		}), bCanToggle);
	}

	/** 编队槽（F3、F8）：头像 + 名；左键移出；远征前两格带锁 */
	TSharedRef<SWidget> Slots(FXWCommand* D, FName Id, FSimpleDelegate OnChanged)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		const int32 Max = MaxTeam(Id);
		for (int32 I = 0; I < Max; ++I)
		{
			const FPersonHandle H = D->People.IsValidIndex(I) ? D->People[I] : FPersonHandle();
			TSharedRef<SWidget> Cell = SNew(SBox).WidthOverride(84.f).HeightOverride(96.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[Fill(H.IsSet() ? Panel2 : Ink2)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 6.f, 0.f, 0.f)[H.IsSet() ? XWC3Portrait::Make(H, TEXT("pframe"), Dim, 52.f) : Label(FText::FromString(TEXT("+")), Kai(ESize::ExtraLarge), Line3)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(2.f, 0.f, 2.f, 6.f)[Label(H.IsSet() ? PersonName(H) : FText::GetEmpty(), Sans(ESize::ExtraSmall), Cream)]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 2.f, 4.f, 0.f)[Label(Locked(Id, H) ? XWText::Get(TEXT("UI.GodWar.LockMark")) : FText::GetEmpty(), Sans(ESize::ExtraSmall, true), Gold)]
			];
			if (H.IsSet() && Locked(Id, H))
			{
				const bool bHero = W() && H == W()->GetProtagonist();
				const FText Why = XWText::Get(bHero ? TEXT("UI.GodWar.LockHero") : TEXT("UI.GodWar.LockAdam"));
				Cell = WithTip(Cell, [Why](int32) { FTipContent C; C.Title = XWText::Get(TEXT("UI.GodWar.Locked")); C.Rows.Add(Label(Why, Sans(ESize::M), XWTheme::Text, true, 260.f)); return C; });
			}
			else if (H.IsSet())
			{
				Cell = Press(Cell, FSimpleDelegate::CreateLambda([D, Id, H, OnChanged]() { D->People.Remove(H); SortTeam(*D, Id); OnChanged.ExecuteIfBound(); }));
			}
			Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Cell];
		}
		return Row;
	}

	/** 一位地上的神一行（F2） */
	TSharedRef<SWidget> GodRow(FXWCommand* D, FGodHandle H, FSimpleDelegate OnChanged)
	{
		const FXWWorld* Wd = W();
		const FGod* G = Wd ? Wd->GetGods().Find(H) : nullptr;
		if (!G) { return SNullWidget::NullWidget; }
		const bool bPicked = GodOf(*D) == H;
		const FCivilizationHandle Busy = BusyBy(H);
		const int32 Landed = XWGodWar::GetLandedTurn(*Wd, H);
		const int32 Tile = G->EarthTile;
		TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(GodName(H), Kai(ESize::L, true), bPicked ? GoldLight : Cream)]
			+ SVerticalBox::Slot().AutoHeight()[Label(Fmt(TEXT("UI.GodWar.GodSub"), TEXT("Kind"), GodKind(H), TEXT("N"), Num(XWGodWar::GetBlood(*Wd, H))), Sans(ESize::ExtraSmall), Dim)]
			+ SVerticalBox::Slot().AutoHeight()[Label(Landed != INDEX_NONE ? Fmt(TEXT("UI.GodWar.Landed"), TEXT("Year"), Year(Landed), TEXT("Where"), WhereOf(Tile)) : WhereOf(Tile), Sans(ESize::ExtraSmall), Dim)];
		if (Busy.IsSet()) { Lines->AddSlot().AutoHeight()[Label(Fmt(TEXT("UI.GodWar.BusyBy"), TEXT("Civ"), CivName(Busy)), Sans(ESize::ExtraSmall, true), Bad)]; }
		TSharedRef<SWidget> Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Lines]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SLink).Text(XWText::Get(TEXT("UI.GodWar.ShowOnMap"))).Font(Sans(ESize::ExtraSmall)).OnClicked(FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); }))];
		return Press(RowBox(Body, bPicked, Busy.IsSet()), FSimpleDelegate::CreateLambda([D, Tile, OnChanged]() { D->Tile = Tile; OnChanged.ExecuteIfBound(); }), !Busy.IsSet());
	}

	FText PowerWord(float Ratio) { return XWText::Get(Ratio >= 1.2f ? TEXT("UI.GodWar.Ahead") : Ratio >= 0.8f ? TEXT("UI.GodWar.Even") : TEXT("UI.GodWar.Behind")); }
}

namespace XWC3GodWar
{
	using namespace XWC3GodWarImpl;

	bool IsTeamEdict(FName EdictId) { return EdictId == GodWarId || EdictId == ShubId; }

	bool CardState(FName EdictId, FText& OutSub)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return false; }
		if (EdictId == GodWarId)
		{
			TArray<FGodHandle> Gods;
			EarthGods(Gods);
			OutSub = Gods.Num() > 0 ? Fmt(TEXT("UI.GodWar.CardGods"), TEXT("N"), XWText::Int(Gods.Num())) : XWText::Get(TEXT("UI.GodWar.CardNoGod"));
			return Gods.Num() > 0;
		}
		const FPerson* Hero = Wd->GetEntities().FindPerson(Wd->GetProtagonist());
		if (!Hero || Hero->bSkillsSealed) { OutSub = XWText::Get(TEXT("UI.GodWar.NeedUnseal")); return false; }
		if (!Wd->AdamState.bFreed || !Wd->GetEntities().FindPerson(Wd->Adam)) { OutSub = XWText::Get(TEXT("UI.GodWar.NeedAdam")); return false; }
		if (Treasury() < EP().ShubCost) { OutSub = Fmt(TEXT("UI.GodWar.NeedTreasury"), TEXT("N"), Num(EP().ShubCost)); return false; }
		OutSub = Fmt(TEXT("UI.GodWar.CardCost"), TEXT("N"), Num(EP().ShubCost));
		return true;
	}

	void InitDraft(FXWCommand& Draft, FName EdictId, bool bAuto)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		Draft.People.Reset();
		if (IsShub(EdictId))
		{
			if (Wd->GetEntities().FindPerson(Wd->GetProtagonist())) { Draft.People.Add(Wd->GetProtagonist()); }
			if (Wd->AdamState.bFreed && Wd->GetEntities().FindPerson(Wd->Adam)) { Draft.People.AddUnique(Wd->Adam); }
		}
		else if (Draft.Tile == INDEX_NONE || !GodOf(Draft).IsSet())
		{
			TArray<FGodHandle> Gods;
			EarthGods(Gods);
			for (FGodHandle G : Gods) { if (!BusyBy(G).IsSet()) { Draft.Tile = Wd->GetGods().Find(G)->EarthTile; break; } }
		}
		if (bAuto)   // 照规则兜底的挑法：能编的按神性从高到低凑满
		{
			TArray<FPersonHandle> Ok;
			TArray<TPair<FPersonHandle, EGodWarResult>> No;
			Candidates(EdictId, Ok, No);
			for (FPersonHandle H : Ok) { if (Draft.People.Num() >= MaxTeam(EdictId)) { break; } Draft.People.AddUnique(H); }
		}
		SortTeam(Draft, EdictId);
	}

	void PickGod(FXWCommand& Draft, const FString& Which)
	{
		TArray<FGodHandle> Gods;
		EarthGods(Gods);
		for (FGodHandle H : Gods)
		{
			const FGod* G = W()->GetGods().Find(H);
			if (Which.IsEmpty() || G->Name == Which || G->OuterId.ToString() == Which) { Draft.Tile = G->EarthTile; return; }
		}
	}

	bool CanProceed(const FXWCommand& Draft, FName EdictId, FText* OutWhy)
	{
		const EGodWarResult R = CheckAll(Draft, EdictId);
		if (OutWhy) { *OutWhy = ResultText(R); }
		return R == EGodWarResult::Ok;
	}

	TSharedRef<SWidget> TeamScreen(FXWCommand& Draft, FName EdictId, FSimpleDelegate OnChanged, FSimpleDelegate OnBack, FSimpleDelegate OnNext)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return SNullWidget::NullWidget; }
		FXWCommand* D = &Draft;
		const bool bShub = IsShub(EdictId);
		const float Target = TargetBlood(Draft, EdictId);
		const float Team = TeamBlood(Draft);

		// 左：地上的神（F2）；远征是莎布一张与红字（F8）
		TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
		if (!bShub)
		{
			TArray<FGodHandle> Gods;
			EarthGods(Gods);
			L->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(Fmt(TEXT("UI.GodWar.EarthGods"), TEXT("N"), XWText::Int(Gods.Num())), Kai(ESize::ExtraLarge, true), Gold)];
			if (Gods.Num() == 0) { L->AddSlot().AutoHeight()[Label(XWText::Get(TEXT("UI.GodWar.CardNoGod")), Sans(ESize::M), Dim)]; }
			for (FGodHandle H : Gods) { L->AddSlot().AutoHeight().Padding(0.f, 2.f)[GodRow(D, H, OnChanged)]; }
		}
		else
		{
			const float Tr = Treasury();
			L->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(XWText::Get(TEXT("UI.GodWar.ShubTarget")), Kai(ESize::ExtraLarge, true), Gold)];
			L->AddSlot().AutoHeight()[RowBox(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(TEXT("UI.GodWar.Shub")), Kai(ESize::L, true), GoldLight)]
				+ SVerticalBox::Slot().AutoHeight()[Label(Fmt(TEXT("UI.GodWar.GodSub"), TEXT("Kind"), XWText::Get(TEXT("UI.GodWar.Outer")), TEXT("N"), Num(Target)), Sans(ESize::ExtraSmall), Dim)], true)];
			L->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[Label(Fmt(TEXT("UI.GodWar.ShubWarn"), TEXT("N"), Num(EP().ShubCost), TEXT("A"), Num(Tr), TEXT("B"), Num(Tr - EP().ShubCost)), Sans(ESize::M), Bad, true, 420.f)];
		}

		// 右：编队（F3）与可编入的人（F4）
		TArray<FPersonHandle> Ok;
		TArray<TPair<FPersonHandle, EGodWarResult>> No;
		Candidates(EdictId, Ok, No);
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (FPersonHandle H : Ok) { List->AddSlot().AutoHeight().Padding(0.f, 2.f)[PersonRow(D, EdictId, H, EGodWarResult::Ok, OnChanged)]; }
		if (No.Num() > 0)
		{
			List->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)
			[SNew(SLink).Text(Fmt(ShowNo() ? TEXT("UI.GodWar.HideNo") : TEXT("UI.GodWar.ShowNo"), TEXT("N"), XWText::Int(No.Num()))).Font(Sans(ESize::S))
				.OnClicked(FSimpleDelegate::CreateLambda([OnChanged]() { ShowNo() = !ShowNo(); OnChanged.ExecuteIfBound(); }))];
			if (ShowNo()) { for (const TPair<FPersonHandle, EGodWarResult>& P : No) { List->AddSlot().AutoHeight().Padding(0.f, 2.f)[PersonRow(D, EdictId, P.Key, P.Value, OnChanged)]; } }
		}
		const FText TargetName = bShub ? XWText::Get(TEXT("UI.GodWar.Shub")) : GodName(GodOf(Draft));
		const float Share = Team + Target > 0.f ? Team / (Team + Target) : 0.5f;
		TSharedRef<SVerticalBox> R = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Label(Fmt(TEXT("UI.GodWar.TeamTitle"), TEXT("N"), XWText::Int(Draft.People.Num()), TEXT("M"), XWText::Int(MaxTeam(EdictId))), Kai(ESize::ExtraLarge, true), Gold)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(12.f, 0.f, 0.f, 2.f)[Label(XWText::Get(TEXT("UI.GodWar.TeamHint")), Sans(ESize::S), Dim)]
			]
			+ SVerticalBox::Slot().AutoHeight()[Slots(D, EdictId, OnChanged)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 10.f)
			[CompareBar(Fmt(TEXT("UI.GodWar.TeamSum"), TEXT("N"), Num(Team)), Fmt(TEXT("UI.GodWar.TargetSum"), TEXT("Who"), TargetName, TEXT("N"), Num(Target)), Share, FText::GetEmpty(), FText::GetEmpty(), 520.f)]   // 右栏内宽放得下（560 时右端数字压框）
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Label(XWText::Get(bShub ? TEXT("UI.GodWar.CandTitleShub") : TEXT("UI.GodWar.CandTitle")), Kai(ESize::L, true), Gold)]
			+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]];

		FText Why;
		const bool bReady = CanProceed(Draft, EdictId, &Why);
		const FText Picked = Fmt(TEXT("UI.GodWar.Tray"), TEXT("Who"), TargetName.IsEmpty() ? XWText::Get(TEXT("UI.GodWar.NoTarget")) : TargetName, TEXT("N"), XWText::Int(Draft.People.Num()));
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.38f).Padding(0.f, 0.f, 24.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[L]]
				+ SHorizontalBox::Slot().FillWidth(0.62f)[R]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Edict.Back"))).OnClicked(OnBack)]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(20.f, 0.f)[Label(Picked, Kai(ESize::L), Cream)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(220.f).Text(XWText::Get(TEXT("UI.GodWar.NextIssue"))).bEnabled(bReady).Why(Why).OnClicked(OnNext)]
			];
	}

	FText TargetValue(const FXWCommand& Draft, FName EdictId)
	{
		if (IsShub(EdictId)) { return XWText::Get(TEXT("UI.GodWar.ShubTarget")); }
		const FGodHandle G = GodOf(Draft);
		const FGod* Gd = W() ? W()->GetGods().Find(G) : nullptr;
		return Gd ? Fmt(TEXT("UI.GodWar.TargetLine"), TEXT("God"), GodName(G), TEXT("Kind"), GodKind(G), TEXT("Where"), WhereOf(Gd->EarthTile)) : XWText::Get(TEXT("UI.GodWar.NoTarget"));
	}

	FText TeamValue(const FXWCommand& Draft)
	{
		if (Draft.People.Num() == 0) { return XWText::Get(TEXT("UI.GodWar.NoTeam")); }
		return Fmt(TEXT("UI.GodWar.TeamLine"), TEXT("Who"), PersonName(Draft.People[0]), TEXT("N"), XWText::Int(Draft.People.Num()), TEXT("Sum"), Num(TeamBlood(Draft)));
	}

	FText TermValue() { return Fmt(TEXT("UI.GodWar.Term"), TEXT("N"), XWText::Int(SP().FightYearsMax)); }

	FText CostValue(FName EdictId)
	{
		if (!IsShub(EdictId)) { return XWText::Get(TEXT("UI.GodWar.NoCost")); }
		const float Tr = Treasury();
		return Fmt(TEXT("UI.GodWar.Cost"), TEXT("N"), Num(EP().ShubCost), TEXT("A"), Num(Tr), TEXT("B"), Num(Tr - EP().ShubCost));
	}

	TSharedRef<SWidget> Forecast(const FXWCommand& Draft, FName EdictId)
	{
		const float Target = TargetBlood(Draft, EdictId);
		const float Ratio = Target > 0.f ? TeamBlood(Draft) / Target : 0.f;
		const FText Word = PowerWord(Ratio);
		const FText Approx = Fmt(TEXT("UI.GodWar.Approx"), TEXT("X"), FText::AsNumber(FMath::RoundToFloat(Ratio * 10.f) / 10.f));
		const int32 Rounds = W() ? FMath::Max(1, W()->CombatParams.BattleRoundsPerYear) : 3;
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[WithTip(Label(Fmt(TEXT("UI.GodWar.Situation"), TEXT("Word"), Word), Sans(ESize::M, true), Cream), [Approx](int32)
				{ FTipContent C; C.Title = XWText::Get(TEXT("UI.GodWar.SituationTitle")); C.Rows.Add(Label(Approx, Sans(ESize::M), XWTheme::Text, true, 260.f)); return C; })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(Fmt(TEXT("UI.GodWar.Rounds"), TEXT("R"), XWText::Int(Rounds), TEXT("N"), XWText::Int(SP().FightYearsMax)), Sans(ESize::M), Cream)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.GodWar.OnlyEstimate")), Sans(ESize::S), Dim)];
	}

	TSharedRef<SWidget> IfWin(const FXWCommand& Draft, FName EdictId)
	{
		const FText T = IsShub(EdictId) ? XWText::Get(TEXT("UI.GodWar.ShubWin")) : Fmt(TEXT("UI.GodWar.Win"), TEXT("God"), GodName(GodOf(Draft)), TEXT("N"), XWText::Int(SP().ReturnRadius));
		return Label(T, Sans(ESize::M), Cream, true, 400.f);
	}

	TSharedRef<SWidget> IfLose(const FXWCommand& Draft, FName EdictId)
	{
		const FText T = IsShub(EdictId) ? XWText::Get(TEXT("UI.GodWar.ShubLose")) : Fmt(TEXT("UI.GodWar.Lose"), TEXT("God"), GodName(GodOf(Draft)), TEXT("N"), XWText::Int(SP().FightYearsMax));
		return Label(T, Sans(ESize::M), IsShub(EdictId) ? Bad : Cream, true, 400.f);
	}
}
