// Copyright Epic Games, Inc. All Rights Reserved.

// 王的决定：外交、王树（送礼、研究、信条等叶子）。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/**
	 * 外交第一版（用户 2026-10-04 定）：不宣战、不戒备；交战中厌战过线就提议和；
	 * 对方提议和：不是自己宣的仗就同意，自己宣的厌战过线才同意，否则拒绝；
	 * 外交与宗教部没立时王自己派使节（立了由部里每年补，2.0 落地 B8-5）；交易不主动提，别人提的按估价答（玩家介入 E-4a：收到 − 给出够门槛就同意，索要一律拒绝）。
	 */
	/** 我对它宣的那一场，战果到了目标要的线（2.0 落地 B8-8） */
	bool GoalReached(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		const FWarRecord* W = XWPacts::FindWar(World, By, Target);
		const FWarGoalDef* D = W && W->Kind < (uint8)EWarGoalKind::Num ? XWPacts::FindGoalDef((EWarGoalKind)W->Kind) : nullptr;
		return D && XWPacts::GetWarScore(World, By, Target) >= D->Score;
	}

	void DecideDiplomacy(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Line = XWAIRules::GetThreshold(TEXT("PeaceWarWeariness"));
		const bool bWeary = Obs.WarWeariness >= Line;   // 本国的人悲痛 + 绝望的平均（重做落地 1g-2）
		for (const FObservedCiv& Other : Obs.Others)
		{
			if (Other.bTheyOfferPeace)
			{
				// 按战果议和（2.0 落地 B8-8）：它对我宣的仗有目标、战果 > 0，议和就要按战果给——厌战到线、或它的战果到 WarScoreYield 才认；我宣的仗目标到手也收
				const FWarRecord* Theirs = XWPacts::FindWar(World, Other.Handle, Obs.Civ);
				const bool bTerms = Theirs && Theirs->Kind < (uint8)EWarGoalKind::Num && XWPacts::GetWarScore(World, Other.Handle, Obs.Civ) > 0.0f;
				const bool bYield = bTerms && XWPacts::GetWarScore(World, Other.Handle, Obs.Civ) >= XWAIRules::GetThreshold(TEXT("WarScoreYield"));
				const bool bAccept = bTerms ? (bWeary || bYield) : (!Other.bWeDeclared || bWeary || GoalReached(World, Obs.Civ, Other.Handle));
				if (const FXWCommand* C = FindAction(Obs.Actions, bAccept ? ECommandVerb::AcceptPeace : ECommandVerb::RejectPeace, Other.Handle))
				{
					Order(Out, *C, bAccept ? (Other.bWeDeclared ? XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)) : XWText::Str(TEXT("Rule.Why.NotOurWar")))
						: XWText::Fmt(TEXT("Rule.Why.OurWarNotWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1), TEXT("Line"), XWText::Num(Line, 1)));
				}
			}
			else if ((bWeary || (XWAIRules::GetThreshold(TEXT("PeaceGoalTaken")) > 0.0f && GoalReached(World, Obs.Civ, Other.Handle))) && !Other.bWeOfferPeace)
			{
				if (const FXWCommand* C = FindAction(Obs.Actions, ECommandVerb::ProposePeace, Other.Handle))
				{
					Order(Out, *C, bWeary ? XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)) : XWText::Str(TEXT("Rule.Why.GoalReached")));
				}
			}
		}

		// 使节：外交与宗教部没立时王按候选顺序派（一回合一位，挑人见官职补缺）
		if (!XWInstitutions::IsFounded(World, Obs.Civ, TEXT("Inst.ForeignFaith")))
		{
			if (const FXWCommand* C = Obs.Actions.FindByPredicate([](const FXWCommand& X) { return X.Verb == ECommandVerb::SendDelegation; }))
			{
				Order(Out, *C, XWText::Str(TEXT("Rule.Why.Delegation")));
			}
		}

		// 交易：别人提的按估价答（E-4a）
		for (const TPair<FCivilizationHandle, FDealOffer>& Offer : Obs.OffersToMe)
		{
			const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Obs.Civ, Offer.Key, Offer.Value.Gives, Offer.Value.Wants, Offer.Value.bDemand);
			const FXWCommand* C = Obs.Actions.FindByPredicate([&](const FXWCommand& X) { return X.Verb == ECommandVerb::AnswerDeal && X.TargetCiv == Offer.Key && X.bFlag == V.bAccept; });
			if (!C && V.bAccept) { C = Obs.Actions.FindByPredicate([&](const FXWCommand& X) { return X.Verb == ECommandVerb::AnswerDeal && X.TargetCiv == Offer.Key && !X.bFlag; }); }   // 同意过不了检查就拒绝
			if (C) { Order(Out, *C, V.Why); }
		}
	}
}

// ---------------- 城主（c3） ----------------

FCivilizationHandle Obs_Civ(const FXWWorld& World, const FCityObservation& Obs)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	return City ? City->Civilization : FCivilizationHandle();
}

namespace
{
	// ---- 王那棵树的叶子（AI g3d：原来 DecideKing 依次调的 3 段，顺序由 Content/XW/Data/AI/King.json 定） ----

	/** 王树的上下文：一个文明这回合 */
	struct FKingTreeContext
	{
		const FXWWorld& World;
		const FCivObservation& Obs;
		const FCivilization& Civ;
		TArray<FXWCommand>& Out;
	};

	/**
	 * 王每年送一次礼（补完 C3b-1，用户定）：本国城主、有职位的人里对王忠诚最低、且低于 `Tastes.AiGiftLoyaltyBelow` 的那个，
	 * 先送他喜欢的、国库有 `AiGiftLuxuryKeep` 份以上的奇珍，没有就送能补上他需求的东西；都没有不送
	 */
	void DecideGift(const FXWWorld& World, FCivilizationHandle CivHandle, TArray<FXWCommand>& Out)
	{
		if (!XWAging::IsNewYear(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!King.IsSet() || !Civ) { return; }
		if (const FPerson* K = World.GetEntities().FindPerson(King); !K || !XWLifeStage::IsAdult(*K)) { return; }   // 年幼的王不能亲手赠礼（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
		const FTasteParams& P = XWParams::Get<FTasteParams>();
		TArray<FPersonHandle> Candidates;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle C : Cities) { if (const FCity* City = World.GetCities().Find(C)) { Candidates.AddUnique(XWGovernor::GetGovernor(World, *City)); } }
		for (FPersonHandle H : Civ->People) { if (XWOffices::GetOffice(World, H)) { Candidates.AddUnique(H); } }   // 人员表序：确定性
		FPersonHandle Target;
		float Lowest = P.AiGiftLoyaltyBelow;
		for (FPersonHandle H : Candidates)
		{
			const FPerson* Q = World.GetEntities().FindPerson(H);
			if (!H.IsSet() || H == King || !Q || Q->IsMonster()) { continue; }
			const float Loyalty = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Loyalty"), FNetNode::Of(King));
			if (Loyalty < Lowest) { Lowest = Loyalty; Target = H; }
		}
		if (!Target.IsSet()) { return; }
		TArray<FGiftOption> Options;
		XWTastes::GetGiftOptions(World, King, Target, Options);
		const FGiftOption* Pick = Options.FindByPredicate([&P, Civ](const FGiftOption& O)
		{
			return !O.Luxury.IsNone() && (O.Tier == ETasteTier::Like || O.Tier == ETasteTier::Love) && Civ->ResourceStockpile.FindRef(O.Luxury) >= P.AiGiftLuxuryKeep;
		});
		if (!Pick) { Pick = Options.FindByPredicate([](const FGiftOption& O) { return O.Luxury.IsNone() && O.bFillsNeed; }); }
		if (!Pick) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::Gift;
		C.Issuer = King;
		C.Target = Target;
		C.Id = Pick->Luxury;
		C.Item = Pick->Item;
		C.Reason = XWText::Fmt(TEXT("Rule.Why.Gift"), TEXT("Loyalty"), XWText::Num(Lowest));
		Out.Add(C);
	}

	/** 王树的叶子：外交、信条是原来那一段原样调用；研究 L8c4 起走效用选择节点（`XWAIDecisions`，方针 D2-2 删了）；「做成」= 这一步多出了要下的令 */
	struct FKingLeaves
	{
		FKingLeaves()
		{
			auto Add = [](const TCHAR* Name, TFunction<void(FKingTreeContext&)> Fn, const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::King, Name, EAITreeNodeType::Action, [Fn = MoveTemp(Fn)](void* C)
				{
					FKingTreeContext& X = *static_cast<FKingTreeContext*>(C);
					const int32 Before = X.Out.Num();
					Fn(X);
					return X.Out.Num() > Before;
				}, Note);
			};
			Add(TEXT("Diplomacy"), [](FKingTreeContext& X) { DecideDiplomacy(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.King.Diplomacy"));
			Add(TEXT("Gift"), [](FKingTreeContext& X) { DecideGift(X.World, X.Obs.Civ, X.Out); }, TEXT("AITree.King.Gift"));
		}
	};
	FKingLeaves GKingLeaves;

	/** 王树的效用选择节点（第一版落地 L8c4）：研究按游戏设计总纲重做，在 `XWAIDecisions` */
	struct FKingUtility
	{
		FKingUtility()
		{
			XWAITree::RegisterUtilityHandler(EAITreeKind::King, [](void* C, const FString& Decision)
			{
				FKingTreeContext& X = *static_cast<FKingTreeContext*>(C);
				return XWAIDecisions::RunKing(X.World, X.Obs, X.Civ, Decision, X.Out);
			});
		}
	};
	FKingUtility GKingUtility;
}

void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(Observation.Civ);
	if (!Civ) { return; }
	// 跑王那棵树（g3d，Content/XW/Data/AI/King.json）。
	// 政体、政令：系统自动处理（PickBestGovernment + AutoFillSlots），王不管（用户 2026-10-04 定甲）；
	// 图纸提前：不动，按系统原来的顺序研究（用户 2026-10-04 定：c2 乙、e 甲）
	FKingTreeContext Context{ World, Observation, *Civ, OutOrders };
	XWAITree::Run(EAITreeKind::King, &Context);
}

} // namespace XWRules
