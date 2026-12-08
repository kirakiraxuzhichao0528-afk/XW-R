// Copyright Epic Games, Inc. All Rights Reserved.

// 呈报：递一本奏章（人、瞒意、层层上递），各批事由共用

#include "World/MemorialsShared.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Commands.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Factions.h"
#include "World/Policies.h"
#include "World/Holdings.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/CityPlans.h"
#include "Entity/SequenceTable.h"
#include "World/Disasters.h"
#include "World/Chronicle.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "World/Captives.h"
#include "World/Diplomacy.h"
#include "World/Kin.h"
#include "World/Relations.h"
#include "Entity/LifeStage.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"

namespace XWMemorials
{
namespace Shared
{
	// --- 人 -----------------------------------------------------------------------

	/** 玩家的文明（主角所在的那一国；外交来书、学者献策只递给它） */
	FCivilizationHandle PlayerCiv(const FXWWorld& World)
	{
		const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
		return Hero ? Hero->Civilization : FCivilizationHandle();
	}

	const FPerson* Alive(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() ? P : nullptr;
	}

	/** 首辅：本国第一个二级职位的人；没有就首都城主（例行的上奏、外交来书由他递） */
	FPersonHandle Minister(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (const FPersonHandle Chamberlain = XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain")); Chamberlain.IsSet() && Chamberlain != King) { return Chamberlain; }   // 宫务大臣府办事的人
		if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
		{
			for (FPersonHandle H : C->People)
			{
				if (H != King && Alive(World, H) && XWOffices::IsHighOfficial(World, H)) { return H; }
			}
		}
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		const FPersonHandle Gov = Capital ? XWGovernor::GetGovernor(World, *Capital) : FPersonHandle();
		return Gov != King ? Gov : FPersonHandle();
	}

	FPersonHandle GovernorOf(const FXWWorld& World, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		return C ? XWGovernor::GetGovernor(World, *C) : FPersonHandle();
	}

	/** 往上一层：三级职位 → 他侍奉的二级；城里的人 → 城主；二级、城主 → 王 */
	static FPersonHandle NextUp(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (XWOffices::GetOffice(World, H)) { return King; }   // 官直接递给王（没有主从三级）
		const FCityHandle City = World.GetCities().GetCityOf(H);
		const FPersonHandle Gov = GovernorOf(World, City);
		if (Gov.IsSet() && Gov != H && Alive(World, Gov)) { return Gov; }
		return King;
	}

	/** 他自己的瞒意（C0-04：不掷骰） */
	static float ConcealWill(const FXWWorld& World, FPersonHandle Author, FCivilizationHandle Civ, float Badness)
	{
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FKingRegard R = XWAuthority::GetRegard(World, Author, King);
		const int32 Flattery = FMath::Min(P.FlatteryMax, XWNetwork::GetCount(World, FNetNode::Of(Author), FNetNode::Of(King), TEXT("FlatteryPaid")));
		const bool bLeverage = XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Leverage"), FNetNode::Of(Author));
		return Badness + R.Hate - R.Grace + P.FlatteryStep * Flattery - (bLeverage ? P.ConcealLeverage : 0.0f);
	}

	/** 这本说的这件事牵不牵连他（他就是这件事说的人，或者是那人的上级、城主） */
	static bool Involves(const FXWWorld& World, const FMemorial& M, FPersonHandle H)
	{
		if (!M.Subject.IsSet()) { return false; }
		return M.Subject == H;
	}

	FMemorial* FindMutable(FXWWorld& World, int32 Id)
	{
		return World.Memorials.List.FindByPredicate([Id](const FMemorial& M) { return M.Id == Id; });
	}

	/** 外交来书谁递：首辅；没有首辅（律令前）就直接到主角这里，主角是王也照收 */
	void ForeignCourier(const FXWWorld& World, FCivilizationHandle Civ, FDraft& D)
	{
		D.Author = Minister(World, Civ);
		if (D.Author.IsSet()) { return; }
		D.Author = World.GetProtagonist();
		D.bDirect = true;
	}

	/** 奏章的文书：说出口的话与心声；瞒就把说出口的值往好里改，贪的那份藏着 */
	static FDocument BuildMemorialDocument(const FXWWorld& World, const FDraft& D, const FMemorialCauseDef* Cause, FCivilizationHandle Civ, FPersonHandle King, const FMemorialParams& P)
	{
		FDocument Doc;
		Doc.Kind = TEXT("Memorial");
		Doc.Speaker = FNetNode::Of(D.Author);
		Doc.Audience.Add(FNetNode::Of(King));
		FDocFact Fact;
		Fact.Key = TEXT("Amount");
		Fact.About = D.Subject.IsSet() ? FNetNode::Of(D.Subject) : FNetNode::Of(D.Author);
		Fact.TrueValue = D.Amount;
		Fact.StatedValue = D.Amount;
		const bool bConceal = !D.bNoLie && Cause->Badness > 0.0f && ConcealWill(World, D.Author, Civ, Cause->Badness) >= P.ConcealLine;
		if (D.bForceLie)
		{
			Fact.StatedValue = D.Stated;
			Fact.Status = EFactStatus::Concealed;
		}
		else if (bConceal)
		{
			Fact.StatedValue = D.Amount * (1.0f - P.ConcealShare);
			Fact.Status = EFactStatus::Concealed;
		}
		Doc.Facts.Add(Fact);
		if (D.Hidden > 0.0f)
		{
			FDocFact Graft;
			Graft.Key = TEXT("Graft");
			Graft.About = FNetNode::Of(D.Author);
			Graft.TrueValue = D.Hidden;
			Graft.StatedValue = 0.0f;
			Graft.Status = EFactStatus::Concealed;
			Doc.Facts.Add(Graft);
		}
		const FString Base = FString::Printf(TEXT("Memo.%s"), *D.Cause.ToString());
		Doc.Said.Source = EWordingSource::Template;
		Doc.Said.Key = XWDocs::PickTemplateKey(Doc, *(Base + TEXT(".Said")));
		Doc.Said.Args = D.Args;
		Doc.Inner.Source = EWordingSource::Template;
		Doc.Inner.Key = XWDocs::PickTemplateKey(Doc, *(Base + TEXT(".Inner")));
		Doc.Inner.Args = D.Args;
		Doc.bPinned = true;
		return Doc;
	}

	/** 密折直达（耳目多了会漏给他上级），或层层上递（牵连自己的压下或改写） */
	static void RouteMemorial(FXWWorld& World, const FDraft& D, FMemorial& M, FCivilizationHandle Civ, FPersonHandle King, const FMemorialParams& P)
	{
		M.bSecret = XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(D.Author)) || XWOffices::ServesIn(World, D.Author, TEXT("Inst.Audit"));   // 审计院的官不用另外特许
		if (M.bSecret)
		{
			int32 Eyes = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Eyes")) && Alive(World, T.Target.AsPerson())) { ++Eyes; } } }
			const float Leak = FMath::Max(0, Eyes - 1) * P.EyesLeakPct;
			const uint32 Hash = HashCombine(GetTypeHash(D.Author), ::GetTypeHash(M.Id * 2654435761u));
			const FPersonHandle Up = NextUp(World, Civ, D.Author);
			if (Leak > 0.0f && Up != King && (Hash % 10000u) / 100.0f < Leak) { XWNetwork::Add(World, FNetNode::Of(Up), TEXT("Hatred"), FNetNode::Of(D.Author), P.EyesLeakHatred, TEXT("SecretMemorialLeaked")); }
		}
		else
		{
			// 层层上递：牵连到自己、心里又不向着王的压下；牵连自己但还向着王的改写成「一切如常」
			FPersonHandle H = NextUp(World, Civ, D.Author);
			for (int32 Guard = 0; Guard < 6 && H.IsSet() && H != King; ++Guard)
			{
				if (Involves(World, M, H))
				{
					if (XWAuthority::GetWill(World, H, Civ) < 0.0f)   // 他心里的王（王的威望卡那一份公式）
					{
						M.Status = EMemorialStatus::Suppressed;
						M.Holder = H;
						break;
					}
					TArray<FDocFact> Changes;
					FDocFact Change;
					Change.Key = TEXT("Amount");
					Change.StatedValue = 0.0f;   // 坏消息整个不提
					Changes.Add(Change);
					FDocText Said;
					Said.Source = EWordingSource::Template;
					Said.Key = TEXT("Memo.AllWell.Said");
					FDocText EditorInner;
					EditorInner.Source = EWordingSource::Template;
					EditorInner.Key = TEXT("Memo.AllWell.EditorInner");
					const int32 Altered = XWDocs::Alter(World, M.Document, H, Changes, Said, EditorInner);
					if (Altered != INDEX_NONE) { M.Document = Altered; }
				}
				H = NextUp(World, Civ, H);
			}
		}
	}

	/** 递一本：写文书、上奏的人自己瞒不瞒、层层上递（压下 / 改写 / 照递）、密折直达 */
	int32 Submit(FXWWorld& World, const FDraft& D)
	{
		const FMemorialCauseDef* Cause = FindCause(D.Cause);
		if (!ensureMsgf(Cause, TEXT("[XW.Memorials] unknown memorial cause %s"), *D.Cause.ToString())) { return INDEX_NONE; }
		const FPerson* Author = Alive(World, D.Author);
		const FCivilizationHandle Civ = Author ? Author->Civilization : FCivilizationHandle();   // 递给上奏的人自己那一国的王
		if (Cause && Civ.IsSet() && !Cause->bAI && !World.IsPlayerControlled(Civ)) { return INDEX_NONE; }   // 别国只递要王拍板的
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!Cause || !Civ.IsSet() || !King.IsSet() || !Author || Author->Civilization != Civ || (D.Author == King && !D.bDirect)) { return INDEX_NONE; }
		const FMemorialParams& P = Params();

		// 文书：说出口的话与心声；瞒就把说出口的值往好里改
		FDocument Doc = BuildMemorialDocument(World, D, Cause, Civ, King, P);

		FMemorial M;
		M.Id = World.Memorials.NextId++;
		M.Cause = D.Cause;
		M.Form = Cause->Form;
		M.Civ = Civ;
		M.Author = D.Author;
		M.Subject = D.Subject;
		M.bUrgent = Cause->bUrgent;
		M.Turn = World.GetCurrentTurn();
		M.Deadline = Cause->Turns > 0 ? M.Turn + Cause->Turns : 0;
		M.Proposal = D.Proposal;
		M.OnReject = D.OnReject;
		M.Scheme = D.Scheme;
		M.Bundle = D.Bundle;
		M.Original = XWDocs::Write(World, MoveTemp(Doc));
		M.Document = M.Original;
		M.Holder = King;

		// 密折：耳目直达；耳目越多越不密（每多一位，他上级知道的几率 +10%，知道了怨恨他）
		RouteMemorial(World, D, M, Civ, King, P);
		const int32 Id = M.Id;
		const bool bArrived = M.Status == EMemorialStatus::Pending;
		if (bArrived) { if (D.Case != INDEX_NONE) { XWCases::Append(World, M, D.Case); } else { XWCases::File(World, M, D.Ref); } }   // 递到王手里的归卷（压下的不进；令拟案的直接进那一卷）
		World.Memorials.List.Add(MoveTemp(M));
		if (bArrived)
		{
			FWorldEvent E;
			E.Kind = EWorldEventKind::MemorialSubmitted;
			E.Civ = Civ;
			E.Person = D.Author;
			E.Other = D.Subject;
			E.Id = D.Cause;
			E.Count = Id;
			XWEvents::Note(World, MoveTemp(E));
		}
		if (bArrived && Cause->bReadOnly && Cause->Form == EMemorialForm::Memo && World.IsPlayerControlled(Civ))   // 只阅的表（问候、谢恩、贺表）：递上来就由王阅掉、不进册，年报合成一行（用户 12-08 定；呈册时再扫一遍兜底）
		{
			Rescript(World, Id, EMemorialVerdict::Read, King, true);
		}
		return Id;
	}

	/** 这一回合同一事由、同一个人已经递过（同一回合挨了几下只递一本） */
	static bool SubmittedThisTurn(const FXWWorld& World, FName Cause, FPersonHandle Author, FPersonHandle Subject)
	{
		const int32 Turn = World.GetCurrentTurn();
		const FPerson* A = World.GetEntities().FindPerson(Author);
		const FCivilizationHandle Civ = A ? A->Civilization : FCivilizationHandle();   // 换了国的不算
		return World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Turn == Turn && M.Cause == Cause && M.Author == Author && M.Subject == Subject && M.Civ == Civ; });
	}

	/** 这个事由同一个人在他现在那一国还有一本没批完（换了国的不算：别国也收奏章） */
	/** 弹劾上限：同一朝（两次临世之间，`XWCourtDay` 的朝号；各国同一本历）里这两人之间（不分谁告谁）递过就不再递；本国这一朝递满 `Memorials.ImpeachPerCourt` 本也不再递 */
	bool CanImpeach(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Author, FPersonHandle Subject)
	{
		const int32 Court = XWCourtDay::GetCalendarOfTurn(World, World.GetCurrentTurn()).CourtNo;
		int32 Count = 0;
		for (const FMemorial& M : World.Memorials.List)
		{
			if (M.Cause != TEXT("Impeach") || M.Civ != Civ || XWCourtDay::GetCalendarOfTurn(World, M.Turn).CourtNo != Court) { continue; }
			if ((M.Author == Author && M.Subject == Subject) || (M.Author == Subject && M.Subject == Author)) { return false; }
			++Count;
		}
		return Count < Params().ImpeachPerCourt;
	}

	bool HasOpen(const FXWWorld& World, FName Cause, FPersonHandle Author, FPersonHandle Subject)
	{
		const FPerson* A = World.GetEntities().FindPerson(Author);
		const FCivilizationHandle Civ = A ? A->Civilization : FCivilizationHandle();
		return World.Memorials.List.ContainsByPredicate([&](const FMemorial& M)
			{ return M.Cause == Cause && M.Author == Author && M.Subject == Subject && M.Civ == Civ && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); });
	}

	void TrySubmit(FXWWorld& World, FDraft&& D)
	{
		if (!D.Author.IsSet() || SubmittedThisTurn(World, D.Cause, D.Author, D.Subject)) { return; }
		Submit(World, D);
	}

	/** 同上，返回奏章 Id（没递返回 INDEX_NONE；递了才记的计数用它） */
	int32 TrySubmitId(FXWWorld& World, FDraft&& D)
	{
		if (!D.Author.IsSet() || SubmittedThisTurn(World, D.Cause, D.Author, D.Subject)) { return INDEX_NONE; }
		return Submit(World, D);
	}

	/** 附带的提议：下一道敕令 */
	FMemorialProposal EdictProposal(FName Edict, FPersonHandle Target)
	{
		FMemorialProposal P;
		P.Verb = ECommandVerb::IssueEdict;
		P.Id = Edict;
		P.Target = Target;
		return P;
	}
}
} // namespace XWMemorials
