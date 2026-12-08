// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWEdictSheet.h"

#include "UI/C3/SXWCourtHub.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWGodWarTeam.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/LifeStage.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Authority.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Rules.h"
#include "World/ErrandPlans.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Holdings.h"
#include "World/Memorials.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/GodWar.h"
#include "Entity/GodTypes.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3EdictImpl
{
	using XWC3Edict::EReason;

	// --- 状态（界面自己的；规则层只在「下达」时动）---
	FXWCommand& Draft() { static FXWCommand V; return V; }
	FName& EdictId() { static FName V; return V; }
	int32& Step() { static int32 V = 1; return V; }          // 0 简版 · 1 ~ 4 完整版
	FName& Gate() { static FName V; return V; }
	int32& GateCursor() { static int32 V = 0; return V; }   // 第一步键盘选门的光标（看得出选的是哪一门）
	FName& HoverEdict() { static FName V; return V; }   // 第二步悬停的那张种类卡（看得出选中哪张）
	int32& CandPick() { static int32 V = INDEX_NONE; return V; }   // 开拓类挑的是候选清单第几条
	bool& Secret() { static bool bValue = false; return bValue; }
	EReason& Why() { static EReason V = EReason::Self; return V; }
	int32& Thread() { static int32 V = INDEX_NONE; return V; }
	FString& Err() { static FString V; return V; }
	bool& Accept() { static bool bValue = true; return bValue; }        // 承办人开的条件：答应（默认答应）
	bool& AnswerOnly() { static bool bValue = false; return bValue; }   // 只答记着的条件（不重下、不重判）
	bool& More() { static bool bValue = false; return bValue; }         // 第三屏「更多条件」展开
	bool& Overlay() { static bool bValue = false; return bValue; }      // 卡片层开着
	bool& SecretPage() { static bool bValue = false; return bValue; }   // 密令段的页在
	const FName GodWar(TEXT("GodWar"));
	const FName ShubExpedition(TEXT("ShubExpedition"));

	const FLinearColor& Silver() { static const FLinearColor C = FLinearColor::FromSRGBColor(FColor(0xd4, 0xd8, 0xe0)); return C; }
	const FLinearColor& SilverDim() { static const FLinearColor C = FLinearColor::FromSRGBColor(FColor(0x8a, 0x90, 0x9a)); return C; }
	const FLinearColor& Ok() { static const FLinearColor C = FLinearColor::FromSRGBColor(FColor(0x6f, 0xc0, 0x6a)); return C; }

	/** 纸上的字色：正常卷是墨色，密令卷是银字 */
	FLinearColor InkCol() { return Secret() ? Silver() : XWTheme::WoodDark; }
	FLinearColor InkDim() { return Secret() ? SilverDim() : XWTheme::WoodText; }

	const FEdictDef* Def() { return EdictId().IsNone() ? nullptr : XWEdicts::Find(EdictId()); }

	FText EdictName(const FEdictDef& D)
	{
		const FString Key = TEXT("Edicts.") + D.Id.ToString() + TEXT(".Name");
		return XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromString(D.DisplayName);
	}
	FText KindName(FName Kind) { return XWText::Get(*(TEXT("EdictKinds.") + Kind.ToString() + TEXT(".Name"))); }
	FText GateName(FName G) { return XWText::Get(*(TEXT("EdictGates.") + G.ToString() + TEXT(".Name"))); }
	/** 「门类 · 种类 · 敕令」一行：相邻同名的只写一次（「营造 · 建城 · 建城」→「营造 · 建城」） */
	FString GateLine(const FText& Gate, const FText& Kind, const FText& Edict)
	{
		TArray<FString> Parts;
		for (const FText& T : { Gate, Kind, Edict }) { const FString S = T.ToString(); if (!S.IsEmpty() && (Parts.Num() == 0 || Parts.Last() != S)) { Parts.Add(S); } }
		return FString::Join(Parts, TEXT(" · "));
	}
	FText InstName(FName Inst) { return XWText::Get(*(TEXT("Institutions.") + Inst.ToString() + TEXT(".Name"))); }
	FText PersonName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		return W && P.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W, P)) : FText::GetEmpty();
	}
	FText OfficeName(FPersonHandle P)
	{
		const FXWWorld* W = XWC3Court::World();
		const FOfficeDef* O = W && P.IsSet() ? XWOffices::GetOffice(*W, P) : nullptr;
		return O ? XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))) : FText::GetEmpty();
	}
	FText CityName(FCityHandle C)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* P = W && C.IsSet() ? W->GetCities().Find(C) : nullptr;
		return P ? FText::FromString(P->Name) : FText::GetEmpty();
	}
	FText CivName(FCivilizationHandle C)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCivilization* P = W && C.IsSet() ? W->GetEntities().FindCivilization(C) : nullptr;
		return P ? FText::FromString(P->Name) : FText::GetEmpty();
	}

	/** 八门（规格 E6 的次序）与借来的图标（八门图标贴图随观感一起出）；Pad = 圆托 100 里图标留的边：
	 *  各图标贴图自带的留白不一样（图形占贴图 0.68 ~ 0.91），按占比换算，让八门的图形看着一样大（约 44）。钱粮用钱币（「欠饷」那张像电源键） */
	struct FGateDef { const TCHAR* Id; const TCHAR* Icon; float Pad; };
	const FGateDef Gates[] = {
		{ TEXT("Gate.Policy"), TEXT("icon/ic-crown"), 18.5f }, { TEXT("Gate.Office"), TEXT("icon/ic-person"), 18.f }, { TEXT("Gate.Treasury"), TEXT("city/y-gold"), 19.f }, { TEXT("Gate.Rites"), TEXT("icon/g-summon"), 26.f },
		{ TEXT("Gate.Military"), TEXT("alert/war"), 17.5f }, { TEXT("Gate.Justice"), TEXT("icon/ic-chain"), 22.5f }, { TEXT("Gate.Works"), TEXT("deco/w-site"), 19.f }, { TEXT("Gate.Watch"), TEXT("icon/g-secret"), 26.f } };

	/** 谕令单列这一道吗：路是 Edict / Free（准奏、交办、入口、删的不列）；密令只列 bSecret 的 */
	bool Listed(const FEdictDef& D)
	{
		if (D.Route != FName(TEXT("Edict")) && D.Route != FName(TEXT("Free"))) { return false; }
		return !Secret() || D.bSecret;
	}
	/** 世上有没有这道敕令要的对象：神战看地上有没有能打的神、献祭看手上有没有要献祭的神谕（这两条要读外神与神谕，放界面层，规则层敕令不往上调），其余照 `XWEdicts::HasObject` */
	bool HasObject(const FXWWorld& W, const FEdictDef& D)
	{
		if (D.Id == FName(TEXT("GodWar")))
		{
			TArray<FGodHandle> All;
			W.GetGods().GetAllGods(All);
			for (FGodHandle H : All)
			{
				const FGod* G = W.GetGods().Find(H);
				if (G && G->IsAlive() && !G->bIsPlayerGod && G->Presence == EGodPresence::Earth && G->EarthTile != INDEX_NONE && !XWGodWar::GetUnitOf(W, H).IsNone()) { return true; }
			}
			return false;
		}
		if (D.Id == FName(TEXT("Sacrifice")))   // 手上有一张算数的项里要「献祭」的神谕牌
		{
			TArray<const FOracleCard*> Cards;
			XWOracles::GetActiveCards(W, Cards);
			for (const FOracleCard* Card : Cards)
			{
				TArray<const FOracleItemDef*> Items;
				XWOracles::GetCardItems(W, *Card, Items);
				for (const FOracleItemDef* I : Items) { for (const FString& Done : I->Done) { if (Done.StartsWith(TEXT("Edict:Sacrifice"))) { return true; } } }
			}
			return false;
		}
		return XWEdicts::HasObject(W, XWC3Court::YogCiv(), D.Id);
	}
	// 眼下一个对象都没有的敕令不列（先查对象，再查制度、冷却）；bAll 连没对象的也列
	void EdictsOfKind(FName Kind, TArray<const FEdictDef*>& Out, bool bAll = false)
	{
		Out.Reset();
		const FXWWorld* W = XWC3Court::World();
		for (const FEdictDef& D : XWEdicts::GetAll())
		{
			if (D.Kind != Kind || !Listed(D)) { continue; }
			if (!bAll && W && !HasObject(*W, D)) { continue; }
			Out.Add(&D);
		}
	}
	// 一种里一道都不列就整种藏
	void KindsOfGate(FName G, TArray<const FEdictKindDef*>& Out, bool bAll = false)
	{
		Out.Reset();
		TArray<const FEdictDef*> Es;
		for (const FEdictKindDef& K : XWEdicts::GetKinds()) { if (K.Gate == G) { EdictsOfKind(K.Id, Es, bAll); if (Es.Num() > 0) { Out.Add(&K); } } }
	}
	bool KindOpen(const FEdictKindDef& K)
	{
		const FXWWorld* W = XWC3Court::World();
		TArray<const FEdictDef*> Es;
		EdictsOfKind(K.Id, Es);
		for (const FEdictDef* D : Es) { if (W && XWEdicts::IsUnlocked(*W, XWC3Court::YogCiv(), *D)) { return true; } }
		return false;
	}

	/** 差事类（有承办人）：结算是差事，或派人出门的（不是一个人的事） */
	bool NeedsActor(const FEdictDef& D) { return XWEdicts::NeedsActor(D); }
	const FName AmountField(TEXT("Amount"));
	bool HasMoney(const FEdictDef& D) { return D.Fields.Contains(AmountField) || D.Gold > 0.0f || D.Kind == FName(TEXT("Kind.Grant")) || D.Kind == FName(TEXT("Kind.Purchase")) || Draft().Amount > 0.0f; }

	/** 照草稿拼出要下的指令（包旧指令的手法下原指令） */
	FXWCommand Build()
	{
		const FEdictDef* D = Def();
		const FXWWorld* W = XWC3Court::World();
		if (!D || !W) { return Draft(); }
		return XWEdicts::MakeCommand(*W, *D, Draft());
	}

	FCommandResult CheckNow()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !Def()) { FCommandResult R; R.Text = XWText::Str(TEXT("UI.Edict.NoTarget")); return R; }
		if (!AnswerOnly() && !XWCourtDay::IsInCourt(*W)) { FCommandResult R; R.Code = TEXT("EdictNotInCourt"); R.Text = XWText::Str(TEXT("Command.EdictNotInCourt")); return R; }   // 谕令单是临世里的事（王只有临世与召见两个入口）：年里打开（神谕浮层「去办」）整张灰着，不占次数的任官、指派专人也一样
		return XWCommand::Check(*W, Build());
	}

	/** 承办人的灯：听令照下这道敕令判（Obey 愿意 · Bargain 有条件 · Delay 拖延 · Refuse 拒绝） */
	FObedienceVerdict Judge(FPersonHandle Actor)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !Actor.IsSet() || !Def()) { return FObedienceVerdict(); }
		return XWObedience::Judge(*W, Actor, ECommandVerb::IssueEdict, XWEdicts::GetDanger(EdictId()), Draft().Target);
	}
	FText VerdictWord(EObedience A)
	{
		switch (A)
		{
		case EObedience::Bargain: return XWText::Get(TEXT("UI.Edict.Bargain"));
		case EObedience::Delay: return XWText::Get(TEXT("UI.Edict.Delay"));
		case EObedience::Refuse: return XWText::Get(TEXT("UI.Edict.Refuse"));
		default: return XWText::Get(TEXT("UI.Edict.Obey"));
		}
	}
	FLinearColor VerdictColor(EObedience A) { return A == EObedience::Refuse ? XWTheme::Red : A == EObedience::Delay ? XWTheme::Gold : Ok(); }

	int32 EdictsLeft()
	{
		const FXWWorld* W = XWC3Court::World();
		return W ? FMath::Max(0, XWParams::Get<FEdictParams>().CourtUses - W->Court.EdictsUsed) : 0;
	}
	bool Uses()
	{
		const FXWWorld* W = XWC3Court::World();
		const FEdictDef* D = Def();
		return W && D && XWEdicts::UsesCourt(*W, *D, Build());
	}
	FText UsesLine() { return Uses() ? XWTheme::Fmt(TEXT("UI.Edict.Uses"), TEXT("N"), XWText::Int(EdictsLeft())) : XWText::Get(TEXT("UI.Edict.NoUse")); }

	/** 会不会被圣印院封还（密令不经圣印院；没立圣印院 NeedsReview 是 false） */
	bool WillBeSealed(FEdictReviewResult* Out = nullptr)
	{
		const FXWWorld* W = XWC3Court::World();
		const FEdictDef* D = Def();
		if (!W || !D || Secret() || D->bSecret) { return false; }
		const FXWCommand C = Build();
		if (!XWEdicts::NeedsReview(*W, *D, C)) { return false; }
		const FEdictReviewResult R = XWEdicts::Review(*W, XWC3Court::YogCiv(), *D, C);
		if (Out) { *Out = R; }
		return !R.bPassed;
	}

	void Refresh();
	void Close();

	// --- 开拓类的候选：建城、出征、探查、探索、闯神迹的目标从派人树列的候选清单里挑 ---

	bool IsExpandEdict(FName Id)
	{
		return Id == FName(TEXT("SendExplore")) || Id == FName(TEXT("Explore")) || Id == FName(TEXT("SendFoundCity")) || Id == FName(TEXT("SendExpedition")) || Id == FName(TEXT("SendTrial"));
	}

	/** 这一道的候选（探查、探索都在 SendExplore 那张清单里，按 Edict 分开）；同一个世界、同一回合、同一道只列一次 */
	const TArray<XWRules::FExpandCandidate>& Candidates()
	{
		static TArray<XWRules::FExpandCandidate> List;
		static const FXWWorld* ForWorld = nullptr;
		static FName ForEdict;
		static int32 ForTurn = INDEX_NONE;
		FXWWorld* W = XWC3Court::WorldMutable();
		if (!W) { List.Reset(); ForWorld = nullptr; return List; }
		if (ForWorld != W || ForEdict != EdictId() || ForTurn != W->GetCurrentTurn())
		{
			ForWorld = W;
			ForEdict = EdictId();
			ForTurn = W->GetCurrentTurn();
			List.Reset();
			if (IsExpandEdict(EdictId()))
			{
				const bool bExplore = EdictId() == FName(TEXT("Explore"));
				TArray<XWRules::FExpandCandidate> All;
				XWRules::ListExpandCandidates(*W, XWC3Court::YogCiv(), bExplore ? FName(TEXT("SendExplore")) : EdictId(), All, true);   // 只列不派；玩家只看硬条件
				for (XWRules::FExpandCandidate& X : All) { if (X.Edict == EdictId() && X.Team.Num() > 0) { List.Add(MoveTemp(X)); } }
			}
		}
		return List;
	}
	/** 一道开拓敕令现在有几条候选（第二步的卡灰不灰）；没有时 OutWhy 写规则层给的原因 */
	int32 ExpandCount(FName Id, FString& OutWhy)
	{
		FXWWorld* W = XWC3Court::WorldMutable();
		if (!W) { return 0; }
		const bool bExplore = Id == FName(TEXT("Explore"));
		TArray<XWRules::FExpandCandidate> All;
		XWRules::ListExpandCandidates(*W, XWC3Court::YogCiv(), bExplore ? FName(TEXT("SendExplore")) : Id, All, true);
		int32 N = 0;
		for (const XWRules::FExpandCandidate& X : All) { if (X.Edict == Id && X.Team.Num() > 0) { ++N; } }
		if (N == 0) { OutWhy = XWRules::GetExpandBlockReason(*W, XWC3Court::YogCiv(), Id); }
		return N;
	}

	/** 照第 I 条候选填草稿：领头的当承办人，其余同去；探索点一格写 Tile，别的照各人的格 */
	void ApplyCandidate(int32 I)
	{
		const TArray<XWRules::FExpandCandidate>& L = Candidates();
		if (!L.IsValidIndex(I)) { return; }
		const XWRules::FExpandCandidate& X = L[I];
		FXWCommand& C = Draft();
		C.Actor = X.Team[0];
		C.People.Reset();
		for (int32 K = 1; K < X.Team.Num(); ++K) { C.People.Add(X.Team[K]); }
		C.Tiles.Reset();
		C.Tile = INDEX_NONE;
		if (X.Edict == FName(TEXT("Explore"))) { C.Tile = X.Tiles.Num() > 0 ? X.Tiles[0] : INDEX_NONE; }
		else { C.Tiles = X.Tiles; }
		C.City = X.Home;
		C.TargetCity = X.TargetCity;
		C.Ids.Reset();
		if (!X.Id.IsNone()) { C.Ids.Add(X.Id); }
		C.Reason = X.Why;
		CandPick() = I;
		Accept() = true;
		Err().Reset();
	}

	/** 选定一道手法：草稿换成这一道的默认（承办人默认执事长推荐的第一位） */
	void Select(FName Id, bool bKeepDraft)
	{
		EdictId() = Id;
		Err().Reset();
		Accept() = true;
		const FEdictDef* D = Def();
		const FXWWorld* W = XWC3Court::World();
		if (!bKeepDraft) { Draft() = FXWCommand(); }
		if (!bKeepDraft && XWC3GodWar::IsTeamEdict(Id)) { XWC3GodWar::InitDraft(Draft(), Id, false); }   // 神战先选一位神、远征先放化身与亚当
		if (!bKeepDraft && D && W && !XWC3GodWar::IsTeamEdict(Id) && !IsExpandEdict(Id))   // 先填一组下得成的（对象、各栏、承办人），王再改
		{
			FXWCommand Legal;
			if (XWEdicts::FindLegalDraft(*W, XWC3Court::YogCiv(), *D, &Legal, nullptr)) { Draft() = Legal; }
		}
		if (D && W && NeedsActor(*D) && !Draft().Actor.IsSet())
		{
			TArray<XWEdicts::FEdictCandidate> Cands;
			XWEdicts::GetCandidates(*W, XWC3Court::YogCiv(), *D, Cands);
			if (Cands.Num() > 0) { Draft().Actor = Cands[0].Person; }
		}
		if (D) { Gate() = XWEdicts::FindKind(D->Kind) ? XWEdicts::FindKind(D->Kind)->Gate : Gate(); }
		if (!bKeepDraft) { CandPick() = INDEX_NONE; }
		if (!bKeepDraft && IsExpandEdict(Id) && Candidates().Num() > 0) { ApplyCandidate(0); }   // 开拓类默认清单推荐的第一条
	}

	/** 下达：先发 IssueEdict；承办人开条件（返回 Bargain）就照「答应 / 不答应」发 AnswerBargain */
	void Issue()
	{
		const FXWWorld* W = XWC3Court::World();
		const FEdictDef* D = Def();
		if (!W || !D) { return; }
		if (AnswerOnly())   // 条件记在这一回合的 PendingBargains 里，照选的答；过了这一回合就没了
		{
			if (!W->PendingBargains.Contains(Draft().Actor)) { Err() = XWText::Str(TEXT("UI.Edict.BargainExpired")); Refresh(); return; }
			FXWCommand A;
			A.Verb = ECommandVerb::AnswerBargain;
			A.Target = Draft().Actor;
			A.bFlag = Accept();
			const FCommandResult R = XWC3Court::Issue(A);
			UE_LOG(LogXW, Log, TEXT("[XW.UI] bargain answer (pending) %d: %s %s"), Accept() ? 1 : 0, *R.Code, *R.Text);
			if (!R.bOk) { Err() = R.Text; Refresh(); return; }
			Close();
			return;
		}
		if (!XWCourtDay::IsInCourt(*W)) { Err() = XWText::Str(TEXT("Command.EdictNotInCourt")); Refresh(); return; }   // 年里不下（原来这里会当场开一次临世、外壳却没开，界面卡死）
		FXWCommand C = Build();
		if (WillBeSealed()) { C.Review = static_cast<uint8>(EEdictReviewMode::Force); }   // 强行下达
		FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] edict %s: %s %s"), *D->Id.ToString(), *R.Code, *R.Text);
		if (R.Code == TEXT("Bargain") && C.Actor.IsSet())
		{
			FXWCommand A;
			A.Verb = ECommandVerb::AnswerBargain;
			A.Target = C.Actor;
			A.bFlag = Accept();
			R = XWC3Court::Issue(A);
			UE_LOG(LogXW, Log, TEXT("[XW.UI] bargain answer %d: %s %s"), Accept() ? 1 : 0, *R.Code, *R.Text);
		}
		if (!R.bOk) { Err() = R.Text; Refresh(); return; }
		Close();
	}

	// --- 小部件：灯、卷轴、数字框 ---

	/** 承办人右边的一个灯（愿意绿 · 拖延金 · 拒绝红） */
	class SLamp : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLamp) {}
			SLATE_ARGUMENT(FLinearColor, Color)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Brush = FSlateRoundedBoxBrush(A._Color, 8.f, XWTheme::Ink, 2.f); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16.0, 16.0); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(), &Brush, ESlateDrawEffect::None, Brush.TintColor.GetSpecifiedColor());
			return Layer;
		}
	private:
		FSlateRoundedBoxBrush Brush = FSlateRoundedBoxBrush(FLinearColor::White, 8.f);
	};

	TSharedRef<SWidget> Fill(const FLinearColor& Col, float W = 0.f, float H = 0.f)
	{
		return SNew(SBox).WidthOverride(W > 0.f ? FOptionalSize(W) : FOptionalSize()).HeightOverride(H > 0.f ? FOptionalSize(H) : FOptionalSize())
			[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))];
	}

	/** 步骤条的带圈序号（样张 08 .flow4 .s i：22 圆、1.5 描边；现在这一步红底、走过的暗红底、没到的只描边） */
	class SStepDot : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SStepDot) {}
			SLATE_ARGUMENT(FLinearColor, Fill)
			SLATE_ARGUMENT(FLinearColor, Edge)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Brush = FSlateRoundedBoxBrush(A._Fill, 11.f, A._Edge, 1.5f); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(22.0, 22.0); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(), &Brush, ESlateDrawEffect::None, Brush.TintColor.GetSpecifiedColor());
			return Layer;
		}
	private:
		FSlateRoundedBoxBrush Brush = FSlateRoundedBoxBrush(FLinearColor::White, 11.f);
	};

	/** 步骤名去掉表里写在前面的序号（「1 选择门类」→「选择门类」；序号画进圆里） */
	FText StripStepNo(const FText& In)
	{
		const FString S = In.ToString();
		int32 I = 0;
		while (I < S.Len() && FChar::IsDigit(S[I])) { ++I; }
		return I > 0 && I < S.Len() && S[I] == TEXT(' ') ? FText::FromString(S.Mid(I + 1)) : In;
	}

	/** 一步：圆里序号 + 名字（State：-1 走过、0 现在、1 没到） */
	TSharedRef<SWidget> StepItem(int32 N, const FText& Name, int32 State, bool bSilver)
	{
		using namespace XWTheme;
		const FLinearColor Line5 = FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a));
		const FLinearColor DoneC = FLinearColor::FromSRGBColor(FColor(0x7d, 0x2a, 0x33));
		const FLinearColor DotFill = State == 0 ? (bSilver ? FLinearColor::FromSRGBColor(FColor(0x6a, 0x70, 0x7a)) : Red) : State < 0 ? DoneC : FLinearColor::Transparent;
		const FLinearColor DotEdge = State == 0 ? DotFill : State < 0 ? DoneC : Line5;
		const FLinearColor TextC = State == 0 ? Cream : State < 0 ? XWTheme::Text : Dim;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SStepDot).Fill(DotFill).Edge(DotEdge)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[XWC3::Label(XWText::Int(N), Sans(ESize::S, true), State == 0 ? Cream : TextC)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[XWC3::Label(Name, Kai(ESize::L, State == 0), TextC)];
	}

	/** 数字框：−、数、+（金额步长 50，期限步长 1） */
	TSharedRef<SWidget> Number(TFunction<float()> Get, TFunction<void(float)> Set, float Step, const FLinearColor& Col)
	{
		using namespace XWTheme;
		using namespace XWC3;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SButtonC3).Kind(EButton::PaperLine).Width(40.f).Text(FText::FromString(TEXT("-"))).OnClicked(FSimpleDelegate::CreateLambda([Get, Set, Step]() { Set(FMath::Max(0.f, Get() - Step)); Refresh(); }))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
			[SNew(SBox).MinDesiredWidth(56.f)[SNew(STextBlock).Font(Sans(ESize::B, true)).ColorAndOpacity(FSlateColor(Col)).Justification(ETextJustify::Center).Text_Lambda([Get]() { return XWText::Int(FMath::RoundToInt(Get())); })]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SButtonC3).Kind(EButton::PaperLine).Width(40.f).Text(FText::FromString(TEXT("+"))).OnClicked(FSimpleDelegate::CreateLambda([Get, Set, Step]() { Set(Get() + Step); Refresh(); }))];
	}

	// --- 候选：对象、承办人 ---

	using FChoice = FEdictChoice;
	const FName DeceasedField(TEXT("Deceased"));

	/** 对象候选（规则层列：本国站得住的成年人、有官的在前；别国的人、故人看这一道的栏） */
	void TargetChoices(const FEdictDef& D, TArray<FChoice>& Out, int32 Max)
	{
		Out.Reset();
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return; }
		XWEdicts::ListTargets(*W, XWC3Court::YogCiv(), D, Out);
		if (Max > 0 && Out.Num() > Max) { Out.SetNum(Max); }
		XWEdicts::MarkBlockedTargets(*W, XWC3Court::YogCiv(), D, Out);   // 对这一位下不成的灰着写原因（W1：对象列表里做不了的人要标出来）
	}
	bool HasTargetColumn(const FEdictDef& D) { return D.Target != EEdictTarget::None || D.Fields.Contains(DeceasedField); }
	/** 要挑的栏（金额在更多条件里、别国的人与全体官员不用挑、故人就是对象） */
	void PickFields(const FEdictDef& D, TArray<FName>& Out)
	{
		for (FName F : D.Fields) { if (F != AmountField && F != FName(TEXT("Foreign")) && F != FName(TEXT("Officials")) && F != DeceasedField) { Out.Add(F); } }
	}
	bool FieldsSet(const FEdictDef& D)
	{
		for (FName F : D.Fields) { if (!XWEdicts::IsFieldSet(D, F, Draft())) { return false; } }
		return true;
	}

	bool TargetSet(const FEdictDef& D)
	{
		const FXWCommand& C = Draft();
		if (D.Fields.Contains(DeceasedField)) { return C.Target.IsSet(); }
		switch (D.Target)
		{
		case EEdictTarget::Person: return C.Target.IsSet();
		case EEdictTarget::City: return C.TargetCity.IsSet();
		case EEdictTarget::Civ: return C.TargetCiv.IsSet();
		case EEdictTarget::PersonOrCiv: return C.Target.IsSet() || C.TargetCiv.IsSet();
		default: return true;
		}
	}
	FText TargetText(const FEdictDef& D)
	{
		const FXWCommand& C = Draft();
		if (C.Target.IsSet()) { return PersonName(C.Target); }
		if (C.TargetCity.IsSet()) { return CityName(C.TargetCity); }
		if (C.TargetCiv.IsSet()) { return CivName(C.TargetCiv); }
		return XWText::Get(TEXT("UI.Edict.NoTarget"));
	}
	void SetTarget(const FChoice& Ch)
	{
		if (const FEdictDef* D = Def()) { XWEdicts::ApplyTarget(*D, Ch, Draft()); }
		Err().Reset();
	}

	/** 「修改」：出一张候选菜单（右键菜单那一套，至多 10 项；多出的末尾写「另有 N 项」，去完整谕令单挑） */
	void ShowChoiceMenu(const FText& Head, const TArray<FChoice>& Choices, TFunction<void(const FChoice&)> OnPick)
	{
		using namespace XWC3;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (!Host.IsValid()) { return; }
		TArray<FMenuItem> Items;
		constexpr int32 MaxListed = 10;
		for (const FChoice& Ch : Choices)
		{
			if (Items.Num() >= MaxListed) { break; }
			FMenuItem M;
			M.Icon = Ch.Person.IsSet() ? TEXT("person") : TEXT("locate");
			M.Text = Ch.Name;
			M.Note = Ch.Sub;
			M.bEnabled = Ch.Blocked.IsEmpty();   // 下不成的灰着写原因（同完整谕令单的对象列表）
			if (!M.bEnabled) { M.Note = Ch.Blocked; }
			M.OnClicked = FSimpleDelegate::CreateLambda([Ch, OnPick]() { OnPick(Ch); Refresh(); });
			Items.Add(M);
		}
		if (Choices.Num() > MaxListed)   // 原来只截前 7 项、不说还有：写出还有几项、去哪挑
		{
			FMenuItem More;
			More.Icon = TEXT("locate");
			More.Text = XWTheme::Fmt(TEXT("UI.Edict.MoreChoices"), TEXT("N"), XWText::Int(Choices.Num() - MaxListed));
			More.bEnabled = false;
			More.bSeparatorBefore = true;
			Items.Add(More);
		}
		Host->ShowMenu(ContextMenu(Label(Head, XWTheme::Sans(XWTheme::ESize::S), XWTheme::Cream, true, 252.f), Items, 280.f), FSlateApplication::Get().GetCursorPos());
	}

	void ShowTargetMenu()
	{
		const FEdictDef* D = Def();
		if (!D) { return; }
		TArray<FChoice> Cs;
		TargetChoices(*D, Cs, 40);
		ShowChoiceMenu(XWText::Get(TEXT("UI.Edict.FieldTarget")), Cs, [](const FChoice& Ch) { SetTarget(Ch); });
	}
	void ShowActorMenu()
	{
		const FXWWorld* W = XWC3Court::World();
		const FEdictDef* D = Def();
		if (!W || !D) { return; }
		TArray<XWEdicts::FEdictCandidate> Cands;
		XWEdicts::GetCandidates(*W, XWC3Court::YogCiv(), *D, Cands);
		TArray<FChoice> Cs;
		for (const XWEdicts::FEdictCandidate& E : Cands)
		{
			FChoice C; C.Person = E.Person; C.Name = PersonName(E.Person);
			const FObedienceVerdict V = Judge(E.Person);
			C.Sub = VerdictWord(V.Answer);
			Cs.Add(C);
		}
		ShowChoiceMenu(XWText::Get(TEXT("UI.Edict.FieldActor")), Cs, [](const FChoice& Ch) { Draft().Actor = Ch.Person; Accept() = true; Err().Reset(); });
	}

	/** 修改后批准能换成的：同一种里的别的敕令（规则层 CheckAmend 只准同种互换；种是空的不换） */
	void AmendSiblings(TArray<const FEdictDef*>& Out)
	{
		Out.Reset();
		const FEdictDef* D = Def();
		if (!D || D->Kind.IsNone() || Draft().Amends == INDEX_NONE) { return; }
		for (const FEdictDef& E : XWEdicts::GetAll()) { if (E.Kind == D->Kind && E.Route != FName(TEXT("Delete"))) { Out.Add(&E); } }
	}
	void ShowSwitchMenu()
	{
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (!W || !Host.IsValid()) { return; }
		TArray<const FEdictDef*> Es;
		AmendSiblings(Es);
		TArray<FMenuItem> Items;
		for (const FEdictDef* E : Es)
		{
			if (Items.Num() >= 7) { break; }
			const FCommandResult R = XWCommand::Check(*W, XWEdicts::MakeCommand(*W, *E, Draft()));
			FMenuItem M;
			M.Icon = TEXT("locate");
			M.Text = EdictName(*E);
			M.bEnabled = R.bOk;
			M.Note = R.bOk ? FText::GetEmpty() : FText::FromString(R.Text);
			const FName Id = E->Id;
			M.OnClicked = FSimpleDelegate::CreateLambda([Id]() { Select(Id, true); Refresh(); });
			Items.Add(M);
		}
		Host->ShowMenu(ContextMenu(Label(XWText::Get(TEXT("UI.Edict.FieldAmendTo")), XWTheme::Sans(XWTheme::ESize::S), XWTheme::Cream, true, 432.f), Items, 460.f), FSlateApplication::Get().GetCursorPos());   // 下不了的写原因，宽一些免得把敕令名挤掉
	}

	// --- 预计（规格 E12）---

	TSharedRef<SVerticalBox> EstimateRows(const FLinearColor& Col, const FLinearColor& DimCol)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		const FXWWorld* W = XWC3Court::World();
		if (!W || !Def()) { return V; }
		const XWEdicts::FEdictEstimate E = XWEdicts::Estimate(*W, XWC3Court::YogCiv(), Build());
		// 派人去办的（建城、探查、远征……）下令当场生效的只是「派出」，事要等人走到才办成：不写「立即生效」
		const bool bDispatch = Def()->Class == EEdictClass::Dispatch;
		FText When = E.bInstant ? XWText::Get(bDispatch ? TEXT("UI.Edict.Dispatched") : TEXT("UI.Edict.Instant")) : XWTheme::Fmt(TEXT("UI.Edict.Turns"), TEXT("N"), XWText::Int(FMath::Max(1, E.Turns)));
		V->AddSlot().AutoHeight()[Label(When, Sans(ESize::M, true), Col)];
		if (!E.Budget.IsNone())
		{
			const FString B = E.Budget.ToString();
			const FLinearColor BC = B == TEXT("Short") ? WarnMajor : B == TEXT("Tight") ? WarnMinor : Col;   // 钱不够重要、偏紧次要
			V->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(XWText::Get(*(TEXT("UI.Edict.Budget") + B)), Sans(ESize::M), BC)];
		}
		if (E.bInstant && E.City.IsSet() && E.Amount > 0.f)
		{
			V->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.Landing"), TEXT("City"), CityName(E.City), TEXT("Amount"), XWText::Int(FMath::RoundToInt(E.Amount)), TEXT("A"), XWText::Int(FMath::RoundToInt(E.GoldBefore)), TEXT("B"), XWText::Int(FMath::RoundToInt(E.GoldAfter))), Sans(ESize::M), Col)];
		}
		if (!E.Effect.IsEmpty()) { V->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(FText::FromString(E.Effect), Sans(ESize::M), Col, true, 360.f)]; }   // 对对象的效果写出数
		V->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Edict.Approx")), Sans(ESize::ExtraSmall), DimCol)];
		return V;
	}

	float Treasury()
	{
		const FXWWorld* W = XWC3Court::World();
		return W ? XWHoldings::Get(*W, FHolder::Treasury(XWC3Court::YogCiv()), EYieldType::Gold) : 0.f;
	}

	FText ReasonLine()
	{
		const FXWWorld* W = XWC3Court::World();
		switch (Why())
		{
		case EReason::Case:
		{
			const FDocCase* C = W && Thread() != INDEX_NONE ? XWDocs::FindCase(*W, Thread()) : nullptr;
			if (C) { return XWTheme::Fmt(TEXT("UI.Edict.ReasonCase"), TEXT("Name"), XWC3Court::ShortName(*C), TEXT("Who"), XWC3Court::WhoAsks(*C)); }
			return XWText::Get(TEXT("UI.Edict.ReasonSelf"));
		}
		case EReason::Council: return XWText::Get(TEXT("UI.Edict.ReasonCouncil"));
		case EReason::Oracle: return XWText::Get(TEXT("UI.Edict.ReasonOracle"));
		default: return XWText::Get(TEXT("UI.Edict.ReasonSelf"));
		}
	}

	/** 纸上的一栏：名字 · 值 · 右边一个小钮（修改 / 更换 / 添加） */
	TSharedRef<SWidget> FieldRow(const FText& Name, const TSharedRef<SWidget>& Value, const FText& Btn, FSimpleDelegate OnBtn, float NameW = 110.f)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(NameW)[Label(Name, Kai(ESize::M), InkDim())]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Value];
		if (!Btn.IsEmpty()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::PaperLine).Width(84.f).Text(Btn).OnClicked(OnBtn)]; }
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f)[H]
			+ SVerticalBox::Slot().AutoHeight()[Fill(InkDim().CopyWithNewOpacity(0.35f), 0.f, 1.f)];
	}
	TSharedRef<SWidget> ValueText(const FText& T, bool bStrong = true) { return XWC3::Label(T, XWTheme::Kai(XWTheme::ESize::L, bStrong), InkCol()); }

	// --- 整张单子 ---

	class SSheet : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSheet) {}
			SLATE_ARGUMENT(bool, bOverlay)
		SLATE_END_ARGS()
		static TWeakPtr<SSheet>& Live() { static TWeakPtr<SSheet> V; return V; }
		void Construct(const FArguments& A)
		{
			bOverlay = A._bOverlay;
			ChildSlot[SAssignNew(Body, SBox)];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override { return XWC3Edict::OnKey(E); }
		/** 点在哪一张上，刷新就重画哪一张（开发命令重开临世后可能留着两张，点了屏上这张却重画了另一张，看着「点了进不去」） */
		virtual FReply OnPreviewMouseButtonDown(const FGeometry&, const FPointerEvent&) override { Live() = StaticCastSharedRef<SSheet>(AsShared()); return FReply::Unhandled(); }
		void Rebuild()
		{
			Body->SetContent(Step() == 0 ? MakeBrief() : MakeFull());
		}
	private:
		bool bOverlay = true;
		TSharedPtr<SBox> Body;

		TSharedRef<SWidget> Dimmed(const TSharedRef<SWidget>& Inner, bool bTop = false) const
		{
			if (!bOverlay) { return Inner; }
			using namespace XWTheme;
			// 键位：画在压暗层之上、面板正下方居中（外壳自己的键位行这时收起）；第一步方向键选门，第二、三步左键选，第四步与简版 Enter 下达
			TArray<XWC3::FKeyHint> K;
			if (Step() == 1) { K.Add({ FText::FromString(TEXT("↑ ↓")), XWText::Get(TEXT("UI.Court.KeySelect")) }); K.Add({ FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Court.KeyEnter")) }); }
			if (Step() == 0 || Step() == 4) { K.Add({ FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Edict.KeyIssue")) }); K.Add({ XWText::Get(TEXT("UI.Edict.KeyEdit")), XWText::Get(TEXT("UI.Edict.KeyEditDo")) }); }
			K.Add({ FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Edict.KeyEsc")) });
			return SNew(SOverlay)
				// 背后压暗、点了不关；比通用的 Dark 再深一档，竖屏下底下入口页的字不透出来
				+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([]() { return FReply::Handled(); })[Fill(FLinearColor(0.012f, 0.008f, 0.016f, 0.84f))]]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(bTop ? VAlign_Top : VAlign_Center).Padding(FMargin(0.f, bTop ? 70.f : 0.f, 0.f, 0.f))[Inner]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 18.f))[XWC3::Keys(K)];   // 居中：左下是外壳压暗了的「看地图」「敕令」，叠在一起看不清
		}

		// 简版（规格第一屏）
		TSharedRef<SWidget> MakeBrief()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FEdictDef* D = Def();
			if (!D) { return SNullWidget::NullWidget; }
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			V->AddSlot().AutoHeight().HAlign(HAlign_Center)[RibbonTitle(XWTheme::Fmt(TEXT("UI.Edict.TitleWith"), TEXT("Kind"), XWText::Get(Secret() ? TEXT("UI.Edict.TitleSecret") : TEXT("UI.Edict.Title")), TEXT("Name"), EdictName(*D)), false)];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 10.f)[Label(ReasonLine(), Sans(ESize::S), InkDim())];
			{
				TArray<const FEdictDef*> Siblings;
				AmendSiblings(Siblings);
				if (Siblings.Num() > 1) { V->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldAmendTo")), ValueText(EdictName(*D)), XWText::Get(TEXT("UI.Edict.Swap")), FSimpleDelegate::CreateStatic(&ShowSwitchMenu))]; }
			}
			if (D->Target != EEdictTarget::None)
			{
				const TCHAR* Key = D->Target == EEdictTarget::City ? TEXT("UI.Edict.FieldCity") : TEXT("UI.Edict.FieldTarget");
				V->AddSlot().AutoHeight()[FieldRow(XWText::Get(Key), ValueText(TargetText(*D)), XWText::Get(TEXT("UI.Edict.Change")), FSimpleDelegate::CreateStatic(&ShowTargetMenu))];
			}
			if (NeedsActor(*D))
			{
				const FObedienceVerdict Vd = Judge(Draft().Actor);
				TSharedRef<SWidget> Val = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ValueText(Draft().Actor.IsSet() ? PersonName(Draft().Actor) : XWText::Get(TEXT("UI.Edict.NoTarget")))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 6.f, 0.f)[SNew(SLamp).Color(VerdictColor(Vd.Answer))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(VerdictWord(Vd.Answer), Sans(ESize::S), InkDim())];
				V->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldActor")), Val, XWText::Get(TEXT("UI.Edict.Swap")), FSimpleDelegate::CreateStatic(&ShowActorMenu))];
			}
			if (HasMoney(*D))
			{
				TSharedRef<SWidget> Val = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Number([]() { return Draft().Amount; }, [](float X) { Draft().Amount = X; }, 50.f, InkCol())]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.Treasury"), TEXT("N"), XWText::Int(FMath::RoundToInt(Treasury()))), Sans(ESize::S), InkDim())];
				V->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldAmount")), Val, FText::GetEmpty(), FSimpleDelegate())];
			}
			V->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldResult")), EstimateRows(InkCol(), InkDim()), FText::GetEmpty(), FSimpleDelegate())];
			V->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f).HAlign(HAlign_Center)[IssueButtons(true)];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, CheckNow().bOk ? 8.f : 30.f, 0.f, 0.f)[Label(UsesLine(), Sans(ESize::S), InkDim())];   // 下达钮灰着时原因画在钮下方、不占行高：让出这一行
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)[Label(FText::FromString(Err()), Sans(ESize::S), RedDeep, true, 520.f)];
			return Dimmed(XWC3::Scroll(V, 620.f, Secret()));
		}

		/** 下达 · 展开 · 取消（简版）；上一步 · 下达（第四屏） */
		TSharedRef<SWidget> IssueButtons(bool bBrief)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FCommandResult R = CheckNow();
			const bool bSealed = WillBeSealed();
			const FText Why = R.bOk ? FText::GetEmpty() : FText::FromString(R.Text);
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
			if (!bBrief) { H->AddSlot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Edict.Back"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 3; Refresh(); }))]; }
			H->AddSlot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(200.f).Text(XWText::Get(bSealed ? TEXT("UI.Edict.Force") : TEXT("UI.Edict.Issue"))).bEnabled(R.bOk).Why(Why).OnClicked(FSimpleDelegate::CreateStatic(&Issue))];
			if (bBrief)
			{
				H->AddSlot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(140.f).Text(XWText::Get(TEXT("UI.Edict.Expand"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 4; Refresh(); }))];
				H->AddSlot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(140.f).Text(XWText::Get(TEXT("UI.Edict.Cancel"))).OnClicked(FSimpleDelegate::CreateStatic(&Close))];
			}
			return H;
		}

		// 完整版：标题、步骤条、事由行 + 这一屏
		TSharedRef<SWidget> MakeFull()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FEdictDef* D = Def();
			const FText Title = D && Step() >= 3
				? XWTheme::Fmt(TEXT("UI.Edict.TitleWith"), TEXT("Kind"), XWText::Get(Secret() ? TEXT("UI.Edict.TitleSecret") : TEXT("UI.Edict.Title")), TEXT("Name"), EdictName(*D))
				: XWText::Get(Secret() ? TEXT("UI.Edict.TitleSecret") : TEXT("UI.Edict.Title"));
			TSharedRef<SHorizontalBox> Steps = SNew(SHorizontalBox);
			const TCHAR* Keys4[] = { TEXT("UI.Edict.Step1"), TEXT("UI.Edict.Step2"), TEXT("UI.Edict.Step3"), TEXT("UI.Edict.Step4") };
			for (int32 I = 0; I < 4; ++I)   // 带圈序号、中间一道短线（照样张 08 .flow4）
			{
				const int32 N = I + 1;
				if (I > 0) { Steps->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[Fill(FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a)), 34.f, 1.f)]; }
				Steps->AddSlot().AutoWidth().VAlign(VAlign_Center)[StepItem(N, StripStepNo(XWText::Get(Keys4[I])), N < Step() ? -1 : N == Step() ? 0 : 1, Secret())];
			}
			TSharedRef<SWidget> Screen = Step() == 1 ? GateScreen() : Step() == 2 ? KindScreen() : Step() == 3 ? WhoScreen() : IssueScreen();
			TSharedRef<SWidget> Inner = SNew(SBox).WidthOverride(1240.f).HeightOverride(bOverlay ? 700.f : 650.f)   // 弹层收进顶条与底栏之间（760 会伸进底栏、角花压「敕令」钮）；密令页在切换条下面，矮一些
				[
					SNew(SPanelC3).Kind(EPanel::Big).Padding(FMargin(34.f, 46.f, 34.f, 22.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[RibbonTitle(Title, false)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)[Steps]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 14.f)
						[Label(FText::Format(FText::FromString(TEXT("{0} · {1}")), ReasonLine(), XWTheme::Fmt(TEXT("UI.Edict.Left"), TEXT("N"), XWText::Int(EdictsLeft()))), Sans(ESize::S), Dim)]
						+ SVerticalBox::Slot().FillHeight(1.f)[Screen]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(FText::FromString(Err()), Sans(ESize::S), Bad, true, 900.f)]
					]
				];
			return Dimmed(Inner, true);
		}

		// ① 选择门类（八门圆托，悬停：这一门有哪些种 + 一句说明）
		TSharedRef<SWidget> GateScreen()
		{
			using namespace XWTheme;
			using namespace XWC3;
			TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).PreferredSize(1120.f).UseAllottedSize(false);
			int32 GateIndex = -1;
			for (const FGateDef& G : Gates)
			{
				++GateIndex;
				const FName Id(G.Id);
				TArray<const FEdictKindDef*> Kinds;
				KindsOfGate(Id, Kinds);
				int32 NOpen = 0;
				FText LockKind, LockNeed;   // 「某种 需要：设立某院」拆成两行各自居中（一行会折出「官会」且左对齐）
				for (const FEdictKindDef* K : Kinds) { if (KindOpen(*K)) { ++NOpen; } else if (LockNeed.IsEmpty() && !K->Unlock.IsNone()) { LockKind = KindName(K->Id); LockNeed = XWTheme::Fmt(TEXT("UI.Edict.NeedInst"), TEXT("Inst"), InstName(K->Unlock)); } }
				const bool bOn = NOpen > 0;
				int32 NEdicts = 0;   // 卡上写几道（和第二步列的同一个数，不写几种）
				{ TArray<const FEdictDef*> Es; for (const FEdictKindDef* K : Kinds) { EdictsOfKind(K->Id, Es); NEdicts += Es.Num(); } }
				if (NOpen == 0 && Kinds.Num() > 0 && !Kinds[0]->Unlock.IsNone()) { LockKind = FText::GetEmpty(); LockNeed = XWTheme::Fmt(TEXT("UI.Edict.NeedInst"), TEXT("Inst"), InstName(Kinds[0]->Unlock)); }
				if (Secret()) { TArray<const FEdictKindDef*> AllKinds; KindsOfGate(Id, AllKinds, true); if (AllKinds.Num() == 0) { continue; } }   // 密令只画有密令手法的门
				const bool bIdle = Kinds.Num() == 0;   // 门常驻：一道能列的都没有时灰着写「眼下无事可办」
				FString Names;
				for (const FEdictKindDef* K : Kinds) { Names += (Names.IsEmpty() ? TEXT("") : TEXT(" · ")) + KindName(K->Id).ToString(); }
				TSharedPtr<SButton> GateButton;
				const int32 Me = GateIndex;
				TSharedRef<SWidget> Disc = SNew(SBox).WidthOverride(250.f).HeightOverride(250.f).Padding(8.f)   // 最底一行红字「需要：设立某院」不压格子底边
					[
						// 每门一格带框；悬停或键盘光标停在这一门：金边（样张 08）
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(2.f)
						.BorderBackgroundColor_Lambda([Me]() { return FSlateColor(GateCursor() == Me ? Gold : Line2); })
						[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Panel2).Padding(FMargin(6.f, 10.f))
						[
						SAssignNew(GateButton, SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsEnabled(bOn)
						.OnHovered_Lambda([Me]() { GateCursor() = Me; })
						.OnClicked_Lambda([Id, Me]() { GateCursor() = Me; Gate() = Id; Step() = 2; Err().Reset(); Refresh(); return FReply::Handled(); })
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SBox).WidthOverride(100.f).HeightOverride(100.f).RenderOpacity(bOn ? 1.f : 0.45f)
								[
									SNew(SOverlay)
									+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))]
									+ SOverlay::Slot().Padding(G.Pad)[SNew(SImage).Image(Image(G.Icon)).ColorAndOpacity(FSlateColor(Secret() ? Silver() : Cream))]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)[Label(GateName(Id), Kai(ESize::ExtraLarge, true), bOn ? (Secret() ? Silver() : Cream) : OffText)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(bIdle ? XWText::Get(TEXT("UI.Edict.NothingNow")) : XWTheme::Fmt(TEXT("UI.Edict.Count"), TEXT("N"), XWText::Int(NEdicts)), Sans(ESize::S), Dim)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 0.f)
							[SNew(STextBlock).Visibility(LockKind.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible).Text(LockKind).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(Dim)).Justification(ETextJustify::Center)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[SNew(STextBlock).Visibility(LockNeed.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible).Text(LockNeed).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(Bad))   /* 缺前置一律红字：门开着、只是其中一种要机构时也要一眼看出来 */.Justification(ETextJustify::Center).AutoWrapText(true)]
						]
						]
						]
					];
				const FText Desc = XWText::Get(*(TEXT("EdictGates.") + Id.ToString() + TEXT(".Desc")));
				const FText NamesT = Names.IsEmpty() ? XWText::Get(TEXT("UI.Edict.NothingNow")) : FText::FromString(Names);
				const FText Head = GateName(Id);
				Wrap->AddSlot()[WithTip(Disc, [Head, NamesT, Desc](int32) { FTipContent C; C.Title = Head; C.Rows.Add(Label(NamesT, Sans(ESize::M), XWTheme::Text, true)); C.Flavor = Desc; return C; })];
			}
			return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Wrap];
		}

		// ② 选择种类：卡直接列手法，按种分组
		TSharedRef<SWidget> KindScreen()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			TArray<const FEdictKindDef*> Kinds;
			KindsOfGate(Gate(), Kinds);
			for (const FEdictKindDef* K : Kinds)
			{
				TArray<const FEdictDef*> Es;
				EdictsOfKind(K->Id, Es);
				const bool bKindOpen = KindOpen(*K);
				TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(KindName(K->Id), Kai(ESize::ExtraLarge, true), Secret() ? Silver() : Gold)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.Count"), TEXT("N"), XWText::Int(Es.Num())), Sans(ESize::S), Dim)];
				if (!bKindOpen && !K->Unlock.IsNone()) { Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.NeedInst"), TEXT("Inst"), InstName(K->Unlock)), Sans(ESize::S), Bad)]; }
				V->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 6.f)[Head];
				TSharedRef<SWrapBox> Row = SNew(SWrapBox).PreferredSize(1150.f).UseAllottedSize(false);
				for (const FEdictDef* E : Es)
				{
					FText Why;
					bool bOn = W && XWEdicts::IsUnlocked(*W, XWC3Court::YogCiv(), *E);
					if (!bOn)   // 没解锁：写要立的机构（这一道自己写了机构的照它，不然照种）
					{
						const FName Need = !E->Unlock.IsNone() ? E->Unlock : K->Unlock;
						Why = !Need.IsNone() ? XWTheme::Fmt(TEXT("UI.Edict.NeedInst"), TEXT("Inst"), InstName(Need)) : XWText::Get(TEXT("UI.Edict.NoTarget"));
					}
					const int32 Cool = W ? XWEdicts::GetCooldownLeft(*W, XWC3Court::YogCiv(), *E) : 0;
					if (bOn && Cool > 0) { bOn = false; Why = XWTheme::Fmt(TEXT("UI.Edict.Cooldown"), TEXT("N"), XWText::Int(Cool)); }
					if (bOn && W && !XWCourtDay::IsInCourt(*W)) { bOn = false; Why = XWText::Get(TEXT("Command.EdictNotInCourt")); }   // 年里整张灰（不占次数的任官、指派专人也一样，同下达那一关）
					FText TeamSub;   // 神战、远征：卡上写地上的神几位 / 花多少国库神性，前提不满足灰着写「需要：……」
					if (bOn && XWC3GodWar::IsTeamEdict(E->Id)) { bOn = XWC3GodWar::CardState(E->Id, TeamSub); Why = TeamSub; }
					if (bOn && !XWC3GodWar::IsTeamEdict(E->Id))   // 现在有没有能下的对象（开拓类看候选清单）：没有就灰着写原因
					{
						FString NoWhy;
						if (IsExpandEdict(E->Id)) { bOn = ExpandCount(E->Id, NoWhy) > 0; }
						else { bOn = XWEdicts::FindLegalDraft(*W, XWC3Court::YogCiv(), *E, nullptr, &NoWhy); }
						if (!bOn) { Why = FText::FromString(NoWhy); }
					}
					const FName Id = E->Id;
					const FText Sub = !bOn ? Why : !TeamSub.IsEmpty() ? TeamSub : E->Gold > 0.f ? XWTheme::Fmt(TEXT("UI.Edict.Treasury"), TEXT("N"), XWText::Int(FMath::RoundToInt(E->Gold))) : FText::GetEmpty();
					Row->AddSlot().Padding(0.f, 0.f, 12.f, 12.f)
					[
						SNew(SBox).WidthOverride(214.f).MinDesiredHeight(78.f)   // 灰卡的原因长就往下长，不出卡底
						[
							SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsEnabled(bOn)
							.OnHovered_Lambda([Id]() { HoverEdict() = Id; })
							.OnUnhovered_Lambda([Id]() { if (HoverEdict() == Id) { HoverEdict() = NAME_None; } })
							.OnClicked_Lambda([Id]() { Select(Id, false); Step() = 3; Refresh(); return FReply::Handled(); })
							[
								SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(1.5f)
									.BorderBackgroundColor_Lambda([Id]() { return FSlateColor(HoverEdict() == Id || EdictId() == Id ? Gold : Line2); })
									[Fill(bOn ? Panel2 : OffFill)]]
								+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bOn ? (Secret() ? Silver() : Gold) : Line2, 3.f, 0.f)]
								+ SOverlay::Slot().Padding(FMargin(16.f, 10.f, 10.f, 8.f))
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[Label(EdictName(*E), Kai(ESize::L, true), bOn ? Cream : OffText)]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Label(Sub, Sans(ESize::ExtraSmall), bOn ? Dim : Bad, true, 186.f)]
								]
							]
						]
					];
				}
				V->AddSlot().AutoHeight()[Row];
			}
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[V]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 8.f, 0.f, 0.f)
				[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Edict.Back"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 1; Refresh(); }))];
		}

		/** 顶上一排已选的签：门类 · 种类 · 手法 · 目标 */
		TSharedRef<SWidget> Chips()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FEdictDef* D = Def();
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
			auto Chip = [&H](const FText& T)
			{
				H->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[Fill(Panel2)]
					+ SOverlay::Slot().Padding(FMargin(12.f, 4.f))[Label(T, Sans(ESize::S, true), Cream)]
				];
			};
			if (!D) { return H; }
			Chip(GateName(Gate()));
			Chip(KindName(D->Kind));
			Chip(EdictName(*D));
			if (D->Target != EEdictTarget::None && TargetSet(*D)) { Chip(TargetText(*D)); }
			return H;
		}

		// ③ 开拓类：候选清单一列（挑了一条，承办人与同去的人照它填）
		void AddCandidateColumn(TSharedRef<SHorizontalBox> Cols)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const TArray<XWRules::FExpandCandidate>& Cs = Candidates();
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			if (Cs.Num() == 0)   // 说清是哪一道拦的（人口不够、没人能派、附近没有城址……）
			{
				FXWWorld* Wm = XWC3Court::WorldMutable();
				const FText Why = Wm ? FText::FromString(XWRules::GetExpandBlockReason(*Wm, XWC3Court::YogCiv(), EdictId())) : XWText::Get(TEXT("UI.Edict.NoCandidate"));
				L->AddSlot().AutoHeight().Padding(0.f, 6.f)[Label(Why, Sans(ESize::M), Dim, true, 520.f)];
			}
			for (int32 I = 0; I < Cs.Num(); ++I)
			{
				const XWRules::FExpandCandidate& X = Cs[I];
				const bool bPicked = I == CandPick();
				const FText Team = XWTheme::Fmt(TEXT("UI.Edict.CandTeam"), TEXT("Who"), PersonName(X.Team[0]), TEXT("N"), XWText::Int(X.Team.Num()));
				L->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([I]() { ApplyCandidate(I); Refresh(); return FReply::Handled(); })
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[Fill(bPicked ? RedTab : Panel2)]
						+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bPicked ? Gold : Line2, 3.f, 0.f)]
						+ SOverlay::Slot().Padding(FMargin(14.f, 6.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(FText::FromString(X.Why), Kai(ESize::L, true), bPicked ? GoldLight : Cream, true, 520.f)]
							+ SVerticalBox::Slot().AutoHeight()[Label(I == 0 ? FText::Format(FText::FromString(TEXT("{0} · {1}")), Team, XWText::Get(TEXT("UI.Edict.Recommended"))) : Team, Sans(ESize::ExtraSmall), Dim)]
						]
					]
				];
			}
			Cols->AddSlot().FillWidth(0.42f).Padding(0.f, 0.f, 24.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(XWText::Get(TEXT("UI.Edict.FieldCandidate")), Kai(ESize::ExtraLarge, true), Gold)]
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[L]]
			];
		}

		// ③ 目标一列：一行一个
		void AddTargetColumn(const FEdictDef* D, TSharedRef<SHorizontalBox> Cols)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TArray<FChoice> Cs;
			TargetChoices(*D, Cs, 40);
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			for (const FChoice& Ch : Cs)
			{
				const bool bPicked = (Ch.Person.IsSet() && Ch.Person == Draft().Target) || (Ch.City.IsSet() && Ch.City == Draft().TargetCity) || (Ch.Civ.IsSet() && Ch.Civ == Draft().TargetCiv);
				const bool bBlocked = !Ch.Blocked.IsEmpty() && !bPicked;   // 下不成的灰着写原因、点不了（已挑的照常显示）
				L->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsEnabled(!bBlocked).OnClicked_Lambda([Ch]() { SetTarget(Ch); Refresh(); return FReply::Handled(); })
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[Fill(bPicked ? RedTab : Panel2)]
						+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bPicked ? Gold : Line2, 3.f, 0.f)]
						+ SOverlay::Slot().Padding(FMargin(14.f, 6.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Ch.Name, Kai(ESize::L, true), bBlocked ? Dim : bPicked ? GoldLight : Cream)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(bBlocked ? Ch.Blocked : Ch.Sub, Sans(ESize::ExtraSmall), bBlocked ? Bad : Dim, bBlocked, 180.f)]
						]
					]
				];
			}
			Cols->AddSlot().FillWidth(0.42f).Padding(0.f, 0.f, 24.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(D->Fields.Contains(DeceasedField) ? XWText::Get(TEXT("Edict.Field.Name.Deceased")) : XWText::Get(D->Target == EEdictTarget::City ? TEXT("UI.Edict.FieldCity") : TEXT("UI.Edict.FieldTarget")), Kai(ESize::ExtraLarge, true), Gold)]
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[L]]
			];
		}

		// ③ 一栏（官职、职守、国策、另一个人……）：候选照规则层列，一行一个
		void AddFieldColumn(const FEdictDef* D, FName Field, TSharedRef<SHorizontalBox> Cols)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			TArray<FChoice> Cs;
			if (W) { XWEdicts::ListFieldChoices(*W, XWC3Court::YogCiv(), *D, Field, Draft(), Cs); }
			const FText Title = XWText::Get(*(TEXT("Edict.Field.Name.") + Field.ToString()));
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			if (Cs.Num() == 0) { L->AddSlot().AutoHeight().Padding(0.f, 6.f)[Label(XWTheme::Fmt(TEXT("Edict.Field.NoChoice"), TEXT("Field"), Title), Sans(ESize::M), Dim, true, 300.f)]; }
			for (const FChoice& Ch : Cs)
			{
				const bool bPicked = XWEdicts::IsPicked(*D, Field, Ch, Draft());
				const bool bBlocked = !Ch.Blocked.IsEmpty();   // 照挑了的对象判挑不了：灰着写原因（和下达时的检查一致）
				L->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).IsEnabled(!bBlocked).OnClicked_Lambda([Field, Ch]()
					{
						if (const FEdictDef* Dd = Def()) { XWEdicts::ApplyField(*Dd, Field, Ch, Draft()); }
						Err().Reset();
						Refresh();
						return FReply::Handled();
					})
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[Fill(bPicked ? RedTab : Panel2)]
						+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bPicked ? Gold : Line2, 3.f, 0.f)]
						+ SOverlay::Slot().Padding(FMargin(14.f, 6.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Ch.Name, Kai(ESize::L, true), bBlocked ? Dim : bPicked ? GoldLight : Cream, true, 220.f)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(bBlocked ? Ch.Blocked : Ch.Sub, Sans(ESize::ExtraSmall), bBlocked ? Bad : Dim, bBlocked, 150.f)]
						]
					]
				];
			}
			Cols->AddSlot().FillWidth(0.34f).Padding(0.f, 0.f, 24.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(Title, Kai(ESize::ExtraLarge, true), Gold)]
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[L]]
			];
		}

		// ③ 承办人一列：按合适程度排，第一位挂「执事长推荐」
		void AddActorColumn(const FXWWorld* W, const FEdictDef* D, TSharedRef<SHorizontalBox> Cols)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TArray<XWEdicts::FEdictCandidate> Cands;
			XWEdicts::GetCandidates(*W, XWC3Court::YogCiv(), *D, Cands);
			if (Cands.Num() > 12) { Cands.SetNum(12); }
			TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
			for (int32 I = 0; I < Cands.Num(); ++I)
			{
				const XWEdicts::FEdictCandidate E = Cands[I];
				const bool bPicked = E.Person == Draft().Actor;
				const FObedienceVerdict Vd = Judge(E.Person);
				TSharedRef<SHorizontalBox> Tags = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Label(OfficeName(E.Person), Sans(ESize::ExtraSmall), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(10.f, 0.f, 0.f, 0.f)[Label(E.Busy > 0 ? XWTheme::Fmt(TEXT("UI.Edict.Busy"), TEXT("N"), XWText::Int(E.Busy)) : XWText::Get(TEXT("UI.Edict.NotBusy")), Sans(ESize::ExtraSmall), E.Busy > 0 ? Bad : Good)];
				if (I == 0) { Tags->AddSlot().AutoWidth().Padding(10.f, 0.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Edict.Recommended")), Sans(ESize::ExtraSmall, true), Gold)]; }
				L->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([P = E.Person]() { Draft().Actor = P; Accept() = true; Err().Reset(); Refresh(); return FReply::Handled(); })
					[
						SNew(SOverlay).RenderOpacity(E.Busy > 0 ? 0.7f : 1.f)
						+ SOverlay::Slot()[Fill(bPicked ? RedTab : Panel2)]
						+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(bPicked ? Gold : Line2, 3.f, 0.f)]
						+ SOverlay::Slot().Padding(FMargin(14.f, 6.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[Label(PersonName(E.Person), Kai(ESize::L, true), bPicked ? GoldLight : Cream)]
								+ SVerticalBox::Slot().AutoHeight()[Tags]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Bar(FMath::Clamp(E.Attr / 100.f, 0.f, 1.f), Gold, 120.f)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Bar(FMath::Clamp(E.Grace / 100.f, 0.f, 1.f), God, 120.f)]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 6.f, 0.f)[SNew(SLamp).Color(VerdictColor(Vd.Answer))]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56.f)[Label(VerdictWord(Vd.Answer), Sans(ESize::S), Dim)]]
						]
					]
				];
			}
			Cols->AddSlot().FillWidth(0.58f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Label(XWText::Get(TEXT("UI.Edict.FieldActor")), Kai(ESize::ExtraLarge, true), Gold)]
				+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[L]]
			];
		}

		// ③ 更多条件：预算、期限、方式（做法：差事规划网第一段）
		void AddMoreConditions(const FEdictDef* D, TSharedRef<SVerticalBox> MoreBox)
		{
			using namespace XWTheme;
			using namespace XWC3;
			if (HasMoney(*D)) { MoreBox->AddSlot().AutoHeight().Padding(0.f, 3.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80.f)[Label(XWText::Get(TEXT("UI.Edict.FieldBudget")), Sans(ESize::M), Dim)]] + SHorizontalBox::Slot().AutoWidth()[Number([]() { return Draft().Amount; }, [](float X) { Draft().Amount = X; }, 50.f, Cream)]]; }
			if (NeedsActor(*D))
			{
				MoreBox->AddSlot().AutoHeight().Padding(0.f, 3.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80.f)[Label(XWText::Get(TEXT("UI.Edict.FieldDeadline")), Sans(ESize::M), Dim)]] + SHorizontalBox::Slot().AutoWidth()[Number([]() { return static_cast<float>(Draft().Deadline); }, [](float X) { Draft().Deadline = FMath::RoundToInt(X); }, 1.f, Cream)]];
				const FErrandPlanDef* Plan = D->PlanKind.IsNone() ? nullptr : XWErrandPlans::Find(D->PlanKind);
				if (Plan && Plan->Nodes.Num() > 0)
				{
					TSharedRef<SHorizontalBox> Ms = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80.f)[Label(XWText::Get(TEXT("UI.Edict.FieldMethod")), Sans(ESize::M), Dim)]];
					Ms->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(Draft().Method.IsNone() ? EButton::Paper : EButton::PaperLine).Width(150.f).Text(XWText::Get(TEXT("UI.Edict.ByActor"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Draft().Method = NAME_None; Refresh(); }))];
					for (const FErrandMethodDef& M : Plan->Nodes[0].Methods)
					{
						const FName MId = M.Id;
						Ms->AddSlot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[SNew(SButtonC3).Kind(Draft().Method == MId ? EButton::Paper : EButton::PaperLine).Width(130.f).Text(FText::FromString(M.DisplayName)).OnClicked(FSimpleDelegate::CreateLambda([MId]() { Draft().Method = MId; Refresh(); }))];
					}
					MoreBox->AddSlot().AutoHeight().Padding(0.f, 3.f)[Ms];
				}
			}
		}

		// ③ 对象与承办人
		TSharedRef<SWidget> WhoScreen()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			const FEdictDef* D = Def();
			if (!W || !D) { return SNullWidget::NullWidget; }
			if (XWC3GodWar::IsTeamEdict(D->Id))   // 神战、远征的第三步是对象与编队
			{
				return XWC3GodWar::TeamScreen(Draft(), D->Id, FSimpleDelegate::CreateStatic(&Refresh),
					FSimpleDelegate::CreateLambda([]() { Step() = 2; Refresh(); }), FSimpleDelegate::CreateLambda([]() { Step() = 4; Err().Reset(); Refresh(); }));
			}
			TSharedRef<SHorizontalBox> Cols = SNew(SHorizontalBox);
			const bool bExpand = IsExpandEdict(D->Id);
			if (bExpand)   // 候选：派人树照它的挑法列的目标与人，一行一条；挑了一条，承办人与同去的人照它填
			{
				AddCandidateColumn(Cols);
			}
			if (!bExpand && HasTargetColumn(*D))   // 目标：一行一个（去地图上点归局内主界面）
			{
				AddTargetColumn(D, Cols);
			}
			TArray<FName> Fields;
			PickFields(*D, Fields);
			for (FName F : Fields) { AddFieldColumn(D, F, Cols); }   // 官职、职守、国策、另一个人……
			if (NeedsActor(*D))   // 承办人：按合适程度排，第一位挂「执事长推荐」
			{
				AddActorColumn(W, D, Cols);
			}
			// 更多条件：预算、期限、方式（做法：差事规划网第一段）
			TSharedRef<SVerticalBox> MoreBox = SNew(SVerticalBox);
			if (More())
			{
				AddMoreConditions(D, MoreBox);
			}
			else if (D->Fields.Contains(AmountField))   // 金额是这一道必填的：不收在更多条件里
			{
				MoreBox->AddSlot().AutoHeight().Padding(0.f, 3.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80.f)[Label(XWText::Get(TEXT("UI.Edict.FieldBudget")), Sans(ESize::M), Dim)]] + SHorizontalBox::Slot().AutoWidth()[Number([]() { return Draft().Amount; }, [](float X) { Draft().Amount = X; }, 50.f, Cream)]];
			}
			const bool bReady = TargetSet(*D) && FieldsSet(*D) && (!NeedsActor(*D) || Draft().Actor.IsSet()) && (!bExpand || Candidates().IsValidIndex(CandPick()));
			// 已选：对象 · 各栏挑的（圣职、职守……）· 承办人，原来只写人，看着像栏没选上
			TArray<FText> PickedParts;
			if (D->Target != EEdictTarget::None && TargetSet(*D)) { PickedParts.Add(TargetText(*D)); }
			if (const FXWWorld* PW = XWC3Court::World())
			{
				TArray<FName> Fs;
				PickFields(*D, Fs);
				for (FName F : Fs)
				{
					TArray<FChoice> Cs;
					XWEdicts::ListFieldChoices(*PW, XWC3Court::YogCiv(), *D, F, Draft(), Cs);
					for (const FChoice& Ch : Cs) { if (XWEdicts::IsPicked(*D, F, Ch, Draft())) { PickedParts.Add(Ch.Name); break; } }
				}
			}
			if (NeedsActor(*D) && Draft().Actor.IsSet()) { PickedParts.Add(XWTheme::Fmt(TEXT("UI.Edict.PickedActor"), TEXT("Who"), PersonName(Draft().Actor))); }
			FText Picked = FText::GetEmpty();
			if (PickedParts.Num() > 0)
			{
				FString Joined;
				for (const FText& Pt : PickedParts) { Joined += (Joined.IsEmpty() ? TEXT("") : TEXT(" · ")) + Pt.ToString(); }
				Picked = XWTheme::Fmt(TEXT("UI.Edict.Picked"), TEXT("Who"), FText::FromString(Joined));
			}
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Chips()]
				+ SVerticalBox::Slot().FillHeight(1.f)[Cols]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[MoreBox]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Edict.Back"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 2; Refresh(); }))]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(20.f, 0.f)[Label(Picked, Kai(ESize::L), Cream)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 14.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Edict.More"))).OnClicked(FSimpleDelegate::CreateLambda([]() { More() = !More(); Refresh(); }))]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(220.f).Text(XWText::Get(TEXT("UI.Edict.Next"))).bEnabled(bReady).Why(XWText::Get(TEXT("UI.Edict.NoTarget"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 4; Err().Reset(); Refresh(); }))]
				];
		}

		/** 第四屏右边的一块（P1 小） */
		TSharedRef<SWidget> Block(const FText& Title, const TSharedRef<SWidget>& Content)
		{
			using namespace XWTheme;
			using namespace XWC3;
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(Title, Kai(ESize::L, true), Secret() ? Silver() : Gold)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 10.f)[Content]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[Fill(Line2, 0.f, 1.f)];
		}

		// ④ 右边「承办人态度」一块：开条件的写条件，旁边答应 / 不答应
		void AddAttitudeBlock(const FXWWorld* W, TSharedRef<SVerticalBox> Right)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FObedienceVerdict Vd = Judge(Draft().Actor);
			const FPendingBargain* Pending = AnswerOnly() ? W->PendingBargains.Find(Draft().Actor) : nullptr;   // 只答时照记着的条件写，不另算
			const EObedience Shown = Pending ? EObedience::Bargain : Vd.Answer;   // 记着条件的就是「有条件」，不照重判的写成拖延
			TSharedRef<SVerticalBox> A = SNew(SVerticalBox);
			A->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[SNew(SLamp).Color(VerdictColor(Shown))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.Edict.AttitudeLine"), TEXT("Who"), PersonName(Draft().Actor), TEXT("Word"), VerdictWord(Shown)), Sans(ESize::M), Cream)]
			];
			// 规则层的说明句凡不是拒绝都写成「拖延未动」：开条件时只写条件那句，不和拖延叠着（P-122）
			if (!Vd.Text.IsEmpty() && Vd.Answer != EObedience::Obey && Shown != EObedience::Bargain) { A->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(FText::FromString(Vd.Text), Sans(ESize::S), Dim, true, 400.f)]; }
			if (Vd.Answer == EObedience::Bargain || Pending)
			{
				TArray<FBargainTerm> Terms;
				FString Said;
				if (Pending) { Said = Pending->Text; } else { XWObedience::MakeBargain(*W, Draft().Actor, Vd, Terms, Said); }
				if (!Said.IsEmpty()) { A->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[Label(FText::FromString(Said), Sans(ESize::S), XWTheme::Text, true, 400.f)]; }
				A->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[SNew(SButtonC3).Kind(Accept() ? EButton::Main : EButton::Second).Width(150.f).Text(XWText::Get(TEXT("UI.Edict.AcceptTerms"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Accept() = true; Refresh(); }))]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(Accept() ? EButton::Second : EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.Edict.RejectTerms"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Accept() = false; Refresh(); }))]
				];
			}
			Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Attitude")), A)];
		}

		// ④ 下达：左一卷写好的敕令，右五块
		TSharedRef<SWidget> IssueScreen()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			const FEdictDef* D = Def();
			if (!W || !D) { return SNullWidget::NullWidget; }
			auto Back = [](int32 To) { return FSimpleDelegate::CreateLambda([To]() { Step() = To; Refresh(); }); };
			TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
			Left->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(Secret() ? TEXT("UI.Edict.TitleSecret") : TEXT("UI.Edict.Title")), Kai(ESize::Heading3, true), InkCol())];
			Left->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 8.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.Sub"), TEXT("N"), XWText::Int(W->Court.CourtNo)), Sans(ESize::S), InkDim())];
			Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldGate")), ValueText(FText::FromString(GateLine(GateName(Gate()), KindName(D->Kind), EdictName(*D)))), XWText::Get(TEXT("UI.Edict.Change")), Back(2))];
			const bool bTeam = XWC3GodWar::IsTeamEdict(D->Id);
			if (bTeam)   // 目标 · 编队 · 期限 · 花费
			{
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldTarget")), ValueText(XWC3GodWar::TargetValue(Draft(), D->Id)), XWText::Get(TEXT("UI.Edict.Change")), Back(3))];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.GodWar.FieldTeam")), ValueText(XWC3GodWar::TeamValue(Draft())), XWText::Get(TEXT("UI.Edict.Change")), Back(3))];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldDeadline")), ValueText(XWC3GodWar::TermValue(), false), FText::GetEmpty(), FSimpleDelegate())];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.GodWar.FieldCost")), ValueText(XWC3GodWar::CostValue(D->Id), false), FText::GetEmpty(), FSimpleDelegate())];
			}
			if (!bTeam && D->Target != EEdictTarget::None) { Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(D->Target == EEdictTarget::City ? TEXT("UI.Edict.FieldCity") : TEXT("UI.Edict.FieldTarget")), ValueText(TargetText(*D)), XWText::Get(TEXT("UI.Edict.Change")), Back(3))]; }
			for (FName Field : bTeam ? TArray<FName>() : D->Fields)   // 第三步挑的栏（官职、职守、国策……）也写上卷；金额在预算栏，全体官员、别国、故人不用挑
			{
				if (Field == FName(TEXT("Amount")) || Field == FName(TEXT("Officials")) || Field == FName(TEXT("Foreign")) || Field == FName(TEXT("Deceased"))) { continue; }
				TArray<FChoice> Cs;
				XWEdicts::ListFieldChoices(*W, XWC3Court::YogCiv(), *D, Field, Draft(), Cs);
				const FChoice* Picked = Cs.FindByPredicate([D, Field](const FChoice& C) { return XWEdicts::IsPicked(*D, Field, C, Draft()); });
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(*(TEXT("Edict.Field.Name.") + Field.ToString())), ValueText(Picked ? Picked->Name : XWText::Get(TEXT("UI.Edict.FieldUnset")), Picked != nullptr), XWText::Get(TEXT("UI.Edict.Change")), Back(3))];
			}
			if (!bTeam && IsExpandEdict(D->Id) && Candidates().IsValidIndex(CandPick()))   // 开拓类挑的那条候选
			{
				const XWRules::FExpandCandidate& X = Candidates()[CandPick()];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldCandidate")), ValueText(FText::FromString(X.Why)), XWText::Get(TEXT("UI.Edict.Change")), Back(3))];
				if (X.Team.Num() > 1) { Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldWith")), ValueText(XWTheme::Fmt(TEXT("UI.Edict.WithN"), TEXT("N"), XWText::Int(X.Team.Num() - 1)), false), FText::GetEmpty(), FSimpleDelegate())]; }
			}
			if (!bTeam && NeedsActor(*D))
			{
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldActor")), ValueText(PersonName(Draft().Actor)), XWText::Get(TEXT("UI.Edict.Swap")), Back(3))];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldDeadline")), ValueText(Draft().Deadline > 0 ? XWTheme::Fmt(TEXT("UI.Edict.Turns"), TEXT("N"), XWText::Int(Draft().Deadline)) : XWText::Get(TEXT("UI.Edict.ByActor")), false), XWText::Get(TEXT("UI.Edict.Change")), FSimpleDelegate::CreateLambda([]() { Step() = 3; More() = true; Refresh(); }))];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldMethod")), ValueText(Draft().Method.IsNone() ? XWText::Get(TEXT("UI.Edict.ByActor")) : FText::FromName(Draft().Method), false), XWText::Get(TEXT("UI.Edict.Change")), FSimpleDelegate::CreateLambda([]() { Step() = 3; More() = true; Refresh(); }))];
			}
			if (!bTeam && HasMoney(*D))
			{
				TSharedRef<SWidget> Val = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Number([]() { return Draft().Amount; }, [](float X) { Draft().Amount = X; }, 50.f, InkCol())]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Edict.Treasury"), TEXT("N"), XWText::Int(FMath::RoundToInt(Treasury()))), Sans(ESize::S), InkDim())];
				Left->AddSlot().AutoHeight()[FieldRow(XWText::Get(TEXT("UI.Edict.FieldBudget")), Val, FText::GetEmpty(), FSimpleDelegate())];
			}

			// 右边五块
			TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
			if (bTeam)   // 预计（形势一词）· 击败之后 · 未能击败
			{
				Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Estimate")), XWC3GodWar::Forecast(Draft(), D->Id))];
				Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.GodWar.IfWin")), XWC3GodWar::IfWin(Draft(), D->Id))];
				Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.GodWar.IfLose")), XWC3GodWar::IfLose(Draft(), D->Id))];
			}
			else { Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Estimate")), EstimateRows(Cream, Dim))]; }
			if (NeedsActor(*D) && Draft().Actor.IsSet())   // 承办人态度（开条件的写条件，旁边答应 / 不答应）
			{
				AddAttitudeBlock(W, Right);
			}
			{   // 圣印院
				FEdictReviewResult R;
				const bool bSealed = WillBeSealed(&R);
				const bool bReviewed = !Secret() && !D->bSecret && XWEdicts::NeedsReview(*W, *D, Build());
				if (Secret() || D->bSecret) { Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Review")), Label(XWText::Get(TEXT("UI.Edict.NoReview")), Sans(ESize::M), Silver()))]; }
				else if (bReviewed)
				{
					const FText Who = R.Votes.Num() > 0 ? PersonName(R.Votes[0].Person) : FText::GetEmpty();
					const FText Said1 = bSealed ? XWTheme::Fmt(TEXT("UI.Edict.ReviewFail"), TEXT("N"), XWText::Int(FMath::RoundToInt(XWParams::Get<FEdictParams>().ForceRespect))) : Who.IsEmpty() ? XWText::Get(TEXT("UI.Edict.ReviewPassVacant")) : XWTheme::Fmt(TEXT("UI.Edict.ReviewPass"), TEXT("Who"), Who);   // 主事空着写「主事空缺」，不留空名
					Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Review")), Label(Said1, Sans(ESize::M), bSealed ? Bad : Cream, true, 400.f))];
				}
			}
			if (const FOracleCard* Card = XWOracles::GetCurrentCard(*W))   // 神谕：算不算完成手上的牌
			{
				const FOracleItemDef* Item = XWOracles::WouldCompleteEdict(*W, D->Id, XWEdicts::GetDetail(*W, *D, Build()));
				const FText CardName = XWText::Get(*(TEXT("OracleArcana.") + Card->Arcana.ToString() + TEXT(".Name")));
				const FText Said1 = Item
					? XWTheme::Fmt(TEXT("UI.Edict.OracleDone"), TEXT("Card"), CardName, TEXT("Suit"), XWText::Get(*(TEXT("UI.Oracle.Suit.") + Item->Suit.ToString())), TEXT("Item"), FText::FromString(Item->DisplayName))
					: XWText::Get(TEXT("UI.Edict.OracleNo"));
				Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Oracle")), Label(Said1, Sans(ESize::M), Item ? GodLight : Dim, true, 400.f))];
			}
			Right->AddSlot().AutoHeight()[Block(XWText::Get(TEXT("UI.Edict.Uses2")), Label(UsesLine(), Sans(ESize::M), Cream))];

			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[XWC3::Scroll(Left, 600.f, Secret())]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(30.f, 0.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 8.f, 0.f, 0.f)[IssueButtons(false)];
		}
	};

	void Refresh()
	{
		if (TSharedPtr<SSheet> S = SSheet::Live().Pin()) { S->Rebuild(); }
	}

	void Close()
	{
		AnswerOnly() = false;   // Close
		Err().Reset();
		if (Overlay())
		{
			Overlay() = false;
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Remove(SXWLayerHost::ELayer::Card, SSheet::Live().Pin()); }   // 只关自己（栈顶可能是别人的卡）
			SSheet::Live().Reset();
		}
		else if (SecretPage())   // 密令段：回到第一步，单子留在段里
		{
			Step() = 1; EdictId() = NAME_None; Draft() = FXWCommand();
			Refresh();
		}
	}

	void Open()
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (Overlay()) { Host->Remove(SXWLayerHost::ELayer::Card, SSheet::Live().Pin()); }
		Overlay() = true;
		TSharedRef<SSheet> S = SNew(SSheet).bOverlay(true);
		SSheet::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Card, S);
	}

	/** 改：这一份里带敕令提议、能改的那一本（照准的提议拼草稿） */
	int32 AmendableMemorial(int32 InThread, FXWCommand& Out, FName* OutEdict = nullptr)
	{
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* C = W && InThread != INDEX_NONE ? XWDocs::FindCase(*W, InThread) : nullptr;
		if (!C) { return INDEX_NONE; }
		for (int32 M : C->Memorials)
		{
			FXWCommand P;
			if (!XWMemorials::GetProposal(*W, M, EMemorialVerdict::Approve, P)) { continue; }
			const FEdictDef* D = P.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(P.Id) : XWEdicts::FindByVerb(P.Verb);
			if (!D) { continue; }
			FString Why;   // 只挑还能改的那一本（同一卷里以前批过、作罢的也带提议）；挑不上的记一行，查「无可修改的敕令」用
			if (!XWMemorials::CanRescript(*W, XWC3Court::YogCiv(), M, EMemorialVerdict::Amend, &Why))
			{
				const FMemorial* Mem = XWMemorials::Find(*W, M);
				UE_LOG(LogXW, Log, TEXT("[XW.UI] amend thread %d memorial %d (%s, status %s) refused: %s"), InThread, M, Mem ? *Mem->Cause.ToString() : TEXT("-"), Mem ? GetMemorialStatusId(Mem->Status) : TEXT("-"), *Why);
				continue;
			}
			Out = P;   // 包原指令的敕令（荐人的任命官职）Id 是栏里挑的官职，留着；敕令本身另交出去
			if (OutEdict) { *OutEdict = D->Id; }
			return M;
		}
		return INDEX_NONE;
	}
}

namespace XWC3Edict
{
	using namespace XWC3EdictImpl;

	void OpenFull()
	{
		AnswerOnly() = false;   // OpenFull
		Secret() = false; SecretPage() = false;
		Step() = 1; EdictId() = NAME_None; Gate() = NAME_None; Draft() = FXWCommand();
		Why() = EReason::Self; Thread() = INDEX_NONE; Err().Reset(); More() = false;
		Open();
	}

	void OpenBrief(FName Id, const FXWCommand& InDraft, EReason Reason, int32 InThread)
	{
		Secret() = false; SecretPage() = false;
		Draft() = InDraft;
		const FEdictDef* Def = XWEdicts::Find(Id);
		if (!Def || Def->Verb == ECommandVerb::Num) { Draft().Id = NAME_None; }   // 包原指令的（任命官职等）Id 是栏里挑的（官职），带进来的要留着
		Why() = Reason; Thread() = InThread; More() = false; AnswerOnly() = false;
		Select(Id, true);
		Step() = 0;
		Open();
	}

	void OpenBargainAnswer(FName Id, const FXWCommand& InDraft, int32 InThread)
	{
		OpenBrief(Id, InDraft, EReason::Case, InThread);
		AnswerOnly() = true;
		Accept() = true;
		Step() = 4;
		Refresh();
	}

	bool CanAmend(int32 InThread, FText* OutWhy)
	{
		FXWCommand P;
		if (AmendableMemorial(InThread, P) != INDEX_NONE) { return true; }
		if (OutWhy) { *OutWhy = XWText::Get(TEXT("Command.EdictCannotAmend")); }
		return false;
	}

	bool OpenAmend(int32 InThread, EReason Reason, FText* OutWhy)
	{
		FXWCommand P;
		FName Id;
		const int32 M = AmendableMemorial(InThread, P, &Id);
		if (M == INDEX_NONE) { if (OutWhy) { *OutWhy = XWText::Get(TEXT("Command.EdictCannotAmend")); } return false; }
		P.Verb = ECommandVerb::Num;
		P.Amends = M;
		P.Case = InThread;
		P.bRescripted = false;
		OpenBrief(Id, P, Reason, InThread);
		return true;
	}

	TSharedRef<SWidget> MakeSecretPage(const TWeakPtr<SXWCourtShell>& Shell)
	{
		if (Overlay()) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Remove(SXWLayerHost::ELayer::Card, SSheet::Live().Pin()); } Overlay() = false; }
		if (!SecretPage()) { Step() = 1; EdictId() = NAME_None; Gate() = NAME_None; Draft() = FXWCommand(); }
		Secret() = true; SecretPage() = true;
		Why() = EReason::Self; Thread() = INDEX_NONE; Err().Reset();
		TSharedRef<SSheet> S = SNew(SSheet).bOverlay(false);
		SSheet::Live() = S;
		return SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 150.f, 120.f, 0.f))[S]   // 切换条（底到 146）下面、底栏上面：150 ~ 800（不压切换条，也不压「敕令」钮与「结束临世」）
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(24.f, 72.f, 0.f, 0.f))[XWC3CourtHub::MakeSwitchStrip(Shell, FName(TEXT("Seg.SecretOrder")))];
	}

	/** 卡片层那张单子还在不在：别处把卡片层清掉了（暂停菜单、人物面板、Esc 兜底）就当关了，标志一起清 */
	bool OverlayLive()
	{
		if (!Overlay()) { return false; }
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		const TSharedPtr<SWidget> Sheet = SSheet::Live().Pin();
		if (H.IsValid() && Sheet.IsValid() && H->Contains(SXWLayerHost::ELayer::Card, Sheet)) { return true; }
		Overlay() = false;
		return false;
	}

	bool IsOpen()
	{
		return OverlayLive() || (SecretPage() && SSheet::Live().IsValid());
	}

	bool IsOverlayOpen()
	{
		return OverlayLive();
	}

	FReply OnKey(const FKeyEvent& E)
	{
		if (!IsOpen()) { return FReply::Unhandled(); }
		if (E.GetKey() == EKeys::Enter && (Step() == 0 || Step() == 4)) { if (CheckNow().bOk) { Issue(); } return FReply::Handled(); }
		if (Step() == 1)   // 第一步：方向键移光标，Enter 进这一门（键位行写的「↑ ↓ 选择」）
		{
			const int32 N = UE_ARRAY_COUNT(Gates);
			const FKey K = E.GetKey();
			if (K == EKeys::Up || K == EKeys::Left) { GateCursor() = (GateCursor() + N - 1) % N; Refresh(); return FReply::Handled(); }
			if (K == EKeys::Down || K == EKeys::Right) { GateCursor() = (GateCursor() + 1) % N; Refresh(); return FReply::Handled(); }
			if (K == EKeys::Enter)
			{
				const FName Id(Gates[FMath::Clamp(GateCursor(), 0, N - 1)].Id);
				TArray<const FEdictKindDef*> Kinds;
				KindsOfGate(Id, Kinds);
				bool bOpen = false;
				for (const FEdictKindDef* Kd : Kinds) { if (KindOpen(*Kd)) { bOpen = true; } }
				if (bOpen) { Gate() = Id; Step() = 2; Err().Reset(); Refresh(); }
				return FReply::Handled();
			}
		}
		if (E.GetKey() == EKeys::Escape)
		{
			if (Step() == 0 || Step() == 1) { if (Overlay()) { Close(); return FReply::Handled(); } return FReply::Unhandled(); }   // 密令段第一步：外壳照常回入口
			Step() -= 1; Err().Reset(); Refresh();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	FName EdictOfOracleItem(const TArray<FString>& Done)
	{
		for (const FString& D : Done)
		{
			if (!D.StartsWith(TEXT("Edict:"))) { continue; }
			FString Id = D.RightChop(6);
			int32 At = INDEX_NONE;
			if (Id.FindChar(TEXT('@'), At)) { Id.LeftInline(At); }
			if (XWEdicts::Find(FName(*Id))) { return FName(*Id); }
		}
		return NAME_None;
	}

	void DevStep(int32 InStep)
	{
		if (!IsOpen()) { OpenFull(); }
		if (InStep >= 3 && EdictId().IsNone())   // 没选手法：挑第一道能下的
		{
			const FXWWorld* W = XWC3Court::World();
			for (const FEdictDef& D : XWEdicts::GetAll()) { if (W && Listed(D) && XWEdicts::IsUnlocked(*W, XWC3Court::YogCiv(), D) && D.Id != GodWar && D.Id != ShubExpedition) { Select(D.Id, false); break; } }
		}
		Step() = FMath::Clamp(InStep, 0, 4);
		Refresh();
	}

	void DevGate(FName InGate)
	{
		if (!IsOpen()) { OpenFull(); }
		Gate() = InGate; Step() = 2;
		Refresh();
	}

	void DevGodWar(const FString& God, bool bSend)
	{
		if (!IsOpen()) { OpenFull(); }
		Select(GodWar, false);
		XWC3GodWar::PickGod(Draft(), God);
		if (bSend) { XWC3GodWar::InitDraft(Draft(), GodWar, true); }
		Step() = bSend ? 4 : 3;
		Refresh();
	}

	void DevPick(FName Id)
	{
		if (!IsOpen()) { OpenFull(); }
		Select(Id, false);
		Step() = 3;
		const FEdictDef* D = Def();
		if (D && D->Target != EEdictTarget::None && !TargetSet(*D))   // 截图用：目标先挑候选第一位
		{
			TArray<FChoice> Cs;
			TargetChoices(*D, Cs, 1);
			if (Cs.Num() > 0) { SetTarget(Cs[0]); }
		}
		Refresh();
	}
}
