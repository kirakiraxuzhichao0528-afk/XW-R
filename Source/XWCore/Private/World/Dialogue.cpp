// Copyright Epic Games, Inc. All Rights Reserved.

// 群聊工作台（规则见 Dialogue.h）

#include "World/Dialogue.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "World/Authority.h"
#include "World/Cases.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Factions.h"
#include "World/Institutions.h"
#include "World/Memorials.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/Romance.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"
#include "World/YogAbilities.h"

const TCHAR* GetTalkStanceId(ETalkStance Stance)
{
	switch (Stance)
	{
	case ETalkStance::Oppose:  return TEXT("Oppose");
	case ETalkStance::Watch:   return TEXT("Watch");
	case ETalkStance::Support: return TEXT("Support");
	default:                   return TEXT("Unknown");
	}
}

const TCHAR* GetTalkTrustId(ETalkTrust Trust)
{
	switch (Trust)
	{
	case ETalkTrust::Unverified: return TEXT("Unverified");
	case ETalkTrust::Verified:   return TEXT("Verified");
	case ETalkTrust::False:      return TEXT("False");
	default:                     return TEXT("Unknown");
	}
}

const TCHAR* GetTalkVerdictId(ETalkVerdict Verdict)
{
	switch (Verdict)
	{
	case ETalkVerdict::Irrelevant:    return TEXT("Irrelevant");
	case ETalkVerdict::Contradiction: return TEXT("Contradiction");
	case ETalkVerdict::OwnWords:      return TEXT("OwnWords");
	case ETalkVerdict::Leak:          return TEXT("Leak");
	case ETalkVerdict::Backfire:      return TEXT("Backfire");
	default:                          return TEXT("Unknown");
	}
}

const FTalkSeat* FDialogue::FindSeat(FPersonHandle Person) const
{
	return Seats.FindByPredicate([Person](const FTalkSeat& S) { return S.Person == Person; });
}

namespace
{
	XWDialogue::FTendencyReader DialogueTendencyReader = nullptr;

	// --- 表 -------------------------------------------------------------------

	/** 一种意图（`DialogueIntents.csv`）：看哪一项倾向（Sign 正 = 越高越肯），三档各写进关系网络什么 */
	struct FIntentDef
	{
		FName Id;
		ETendency Tendency = ETendency::Deference;
		float Sign = 1.0f;
		TArray<TPair<FName, float>> Effects[3];
	};

	TArray<FIntentDef>& Intents() { static TArray<FIntentDef> A; return A; }
	TArray<FTalkKindDef>& Kinds() { static TArray<FTalkKindDef> A; return A; }
	TArray<FTalkFaceDef>& Faces() { static TArray<FTalkFaceDef> A; return A; }
	TArray<FTalkWritebackDef>& Writebacks() { static TArray<FTalkWritebackDef> A; return A; }
	bool& Loaded() { static bool bValue = false; return bValue; }

	void ParseEffects(const FString& Cell, TArray<TPair<FName, float>>& Out, const FString& Where, TArray<FString>& OutErrors)
	{
		TArray<FString> Items;
		XWData::SplitList(Cell.Replace(TEXT(";"), TEXT("|")), Items);
		for (const FString& I : Items)
		{
			FString Kind, Value;
			if (!I.TrimStartAndEnd().Split(TEXT(" "), &Kind, &Value)) { OutErrors.Add(Where + TEXT(" bad effect: ") + I); continue; }
			Out.Add({ FName(Kind.TrimStartAndEnd()), FCString::Atof(*Value.TrimStartAndEnd()) });
		}
	}

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FIntentDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("DialogueIntents.csv"), { TEXT("Id"), TEXT("Tendency"), TEXT("Sign"), TEXT("Good"), TEXT("Neutral"), TEXT("Bad") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FIntentDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				if (!XWData::FindEnumByName(T.Get(Row, T.FindColumn(TEXT("Tendency"))), &GetTendencyId, D.Tendency)) { OutErrors.Add(T.Where(Row, TEXT("Tendency")) + TEXT(" unknown tendency")); }
				D.Sign = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Sign")))) >= 0.0f ? 1.0f : -1.0f;
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Bad"))), D.Effects[0], T.Where(Row, TEXT("Bad")), OutErrors);
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Neutral"))), D.Effects[1], T.Where(Row, TEXT("Neutral")), OutErrors);
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Good"))), D.Effects[2], T.Where(Row, TEXT("Good")), OutErrors);
			}
		}
		Intents() = MoveTemp(Out);

		TArray<FTalkKindDef> OutKinds;
		FXWCsvTable K;
		if (XWData::LoadCsv(TEXT("TalkKinds.csv"), { TEXT("Id"), TEXT("Seats"), TEXT("Public"), TEXT("Decide"), TEXT("Segment") }, K, OutErrors))
		{
			for (int32 Row = 0; Row < K.Rows.Num(); ++Row)
			{
				FTalkKindDef& D = OutKinds.AddDefaulted_GetRef();
				D.Id = FName(K.Get(Row, K.FindColumn(TEXT("Id"))));
				D.Seats = FMath::Max(1, FCString::Atoi(*K.Get(Row, K.FindColumn(TEXT("Seats")))));
				D.bPublic = K.Get(Row, K.FindColumn(TEXT("Public"))).Equals(TEXT("Yes"), ESearchCase::IgnoreCase);
				const FString Decide = K.Get(Row, K.FindColumn(TEXT("Decide"))).TrimStartAndEnd();
				D.Decide = Decide.IsEmpty() ? NAME_None : FName(*Decide);
				const FString Seg = K.Get(Row, K.FindColumn(TEXT("Segment"))).TrimStartAndEnd();
				D.Segment = Seg.IsEmpty() ? NAME_None : FName(*Seg);
			}
		}
		Kinds() = MoveTemp(OutKinds);

		TArray<FTalkFaceDef> OutFaces;
		FXWCsvTable F;
		if (XWData::LoadCsv(TEXT("TalkFaces.csv"), { TEXT("Id"), TEXT("Wind"), TEXT("Self"), TEXT("Public") }, F, OutErrors))
		{
			for (int32 Row = 0; Row < F.Rows.Num(); ++Row)
			{
				FTalkFaceDef& D = OutFaces.AddDefaulted_GetRef();
				D.Id = FName(F.Get(Row, F.FindColumn(TEXT("Id"))));
				D.Wind = FMath::Clamp(FCString::Atoi(*F.Get(Row, F.FindColumn(TEXT("Wind")))), -1, 1);
				D.Self = FName(F.Get(Row, F.FindColumn(TEXT("Self"))).TrimStartAndEnd());
				if (D.Self != TEXT("Keep") && D.Self != TEXT("Hedge") && D.Self != TEXT("Recant")) { OutErrors.Add(F.Where(Row, TEXT("Self")) + TEXT(" must be Keep, Hedge or Recant")); }
				const FString Pub = F.Get(Row, F.FindColumn(TEXT("Public"))).TrimStartAndEnd();
				D.Public = Pub.IsEmpty() ? NAME_None : FName(*Pub);
			}
		}
		Faces() = MoveTemp(OutFaces);

		TArray<FTalkWritebackDef> OutBacks;
		FXWCsvTable W;
		if (XWData::LoadCsv(TEXT("TalkWritebacks.csv"), { TEXT("Id"), TEXT("Self"), TEXT("Peers"), TEXT("Counter") }, W, OutErrors))
		{
			for (int32 Row = 0; Row < W.Rows.Num(); ++Row)
			{
				FTalkWritebackDef& D = OutBacks.AddDefaulted_GetRef();
				D.Id = FName(W.Get(Row, W.FindColumn(TEXT("Id"))));
				ParseEffects(W.Get(Row, W.FindColumn(TEXT("Self"))), D.Self, W.Where(Row, TEXT("Self")), OutErrors);
				ParseEffects(W.Get(Row, W.FindColumn(TEXT("Peers"))), D.Peers, W.Where(Row, TEXT("Peers")), OutErrors);
				const FString Counter = W.Get(Row, W.FindColumn(TEXT("Counter"))).TrimStartAndEnd();
				D.Counter = Counter.IsEmpty() ? NAME_None : FName(*Counter);
				if (!D.Counter.IsNone() && !XWNetwork::FindCounter(D.Counter)) { OutErrors.Add(W.Where(Row, TEXT("Counter")) + TEXT(" unknown counter")); }
				for (const TPair<FName, float>& E : D.Self) { if (!XWNetwork::FindKind(E.Key)) { OutErrors.Add(W.Where(Row, TEXT("Self")) + TEXT(" unknown relation ") + E.Key.ToString()); } }
				for (const TPair<FName, float>& E : D.Peers) { if (!XWNetwork::FindKind(E.Key)) { OutErrors.Add(W.Where(Row, TEXT("Peers")) + TEXT(" unknown relation ") + E.Key.ToString()); } }
			}
		}
		Writebacks() = MoveTemp(OutBacks);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("DialogueIntents"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	void EnsureLoaded()
	{
		if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("DialogueIntents"), E); }
	}

	/** 利用痴情这一种意图（只对正在暗恋某人的人能用） */
	const FName ExploitCrushIntent(TEXT("ExploitCrush"));

	const FIntentDef* FindIntent(FName Id)
	{
		EnsureLoaded();
		return Intents().FindByPredicate([Id](const FIntentDef& D) { return D.Id == Id; });
	}

	const FDialogueParams& DP() { return XWParams::Get<FDialogueParams>(); }

	// --- 小工具 ---------------------------------------------------------------

	FDialogue* FindMutable(FXWWorld& World, int32 Id) { return World.Dialogues.List.FindByPredicate([Id](const FDialogue& D) { return D.Id == Id; }); }
	FTalkSeat* FindSeatMutable(FDialogue& D, FPersonHandle P) { return D.Seats.FindByPredicate([P](const FTalkSeat& S) { return S.Person == P; }); }

	FCommandResult Result(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}
	FCommandResult Ok() { return Result(true, TEXT("Ok"), TEXT("Command.Ok")); }

	float Tend(const FXWWorld& World, FPersonHandle P, ETendency T) { return DialogueTendencyReader ? DialogueTendencyReader(World, P, T) : 50.0f; }

	/** 爱看风向：顺从 − 胆量 ≥ FollowLine；硬骨头（胆量更高）不跟 */
	bool IsFollower(const FXWWorld& World, FPersonHandle P) { return Tend(World, P, ETendency::Deference) - Tend(World, P, ETendency::Boldness) >= DP().FollowLine; }

	ETalkStance Opposite(ETalkStance S) { return S == ETalkStance::Support ? ETalkStance::Oppose : S == ETalkStance::Oppose ? ETalkStance::Support : ETalkStance::Watch; }

	/** 这一句说出来时的立场：喜怒不形于色时爱看风向的人不敢站队 */
	ETalkStance SpokenStance(const FXWWorld& World, const FDialogue& D, const FTalkSeat& Seat, bool* bOutVague = nullptr)
	{
		const bool bVague = D.bPokerFace && IsFollower(World, Seat.Person);
		if (bOutVague) { *bOutVague = bVague; }
		return bVague ? ETalkStance::Watch : Seat.Stance;
	}

	FDocArg NodeArg(const TCHAR* Name, FNetNode Node) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Node; A.Node = Node; return A; }
	FDocArg KeyArg(const TCHAR* Name, FName Key) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::TextKey; A.Key = Key; return A; }
	FDocArg RawArg(const TCHAR* Name, const FString& Raw) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Raw; A.Raw = Raw; return A; }

	/** 一句话的写法 */
	struct FLineDraft
	{
		FPersonHandle Speaker;   // 空 = 旁白（冷场、出示无关）
		FName Act;
		ETalkStance Stance = ETalkStance::Watch;
		int32 Quote = INDEX_NONE;
		FName SaidKey;
		FName InnerKey;
		FString SaidText;        // 大模型或王自己的话
		FString InnerText;
		TArray<FDocArg> Args;
		TArray<FDocFact> Facts;
		FName Proposal;
	};

	/** 写一句：一份文书，加进这一场 */
	int32 AddLine(FXWWorld& World, FDialogue& D, FLineDraft&& L)
	{
		FDocument Doc;
		Doc.Kind = TEXT("DialogueLine");
		if (L.Speaker.IsSet()) { Doc.Speaker = FNetNode::Of(L.Speaker); }
		Doc.Audience.Add(FNetNode::Of(D.Host));
		for (const FTalkSeat& S : D.Seats) { if (S.Person != L.Speaker) { Doc.Audience.AddUnique(FNetNode::Of(S.Person)); } }
		Doc.Facts = MoveTemp(L.Facts);
		Doc.Said.Source = L.SaidText.IsEmpty() ? EWordingSource::Template : EWordingSource::Model;
		Doc.Said.Key = L.SaidKey;
		Doc.Said.ModelText = L.SaidText;
		Doc.Said.Args = L.Args;
		if (!L.InnerKey.IsNone() || !L.InnerText.IsEmpty())
		{
			Doc.Inner.Source = L.InnerText.IsEmpty() ? EWordingSource::Template : EWordingSource::Model;
			Doc.Inner.Key = L.InnerKey;
			Doc.Inner.ModelText = L.InnerText;
			Doc.Inner.Args = L.Args;
		}
		const int32 DocId = XWDocs::Write(World, MoveTemp(Doc));
		FDialogueLine& Line = D.Lines.AddDefaulted_GetRef();
		Line.Speaker = L.Speaker;
		Line.Document = DocId;
		Line.Quote = L.Quote;
		Line.Stance = L.Stance;
		Line.Act = L.Act;
		Line.Proposal = L.Proposal;
		if (L.Speaker.IsSet() && L.Speaker != D.Host) { ++D.TopicLines; }
		return D.Lines.Num() - 1;
	}

	/**
	 * 写回（`TalkWritebacks.csv`，量是占位）：主体 → 另一方（空 = 王）写 Self（心境写给自己）、在场别人 → 主体写 Peers、
	 * 主体 → 另一方记一笔计数（人格偏移的事件，偏移本身在数值统一调）。bOnce：这一场同一件事、同一对人只写一次
	 */
	void Writeback(FXWWorld& World, FDialogue& D, FName Event, FPersonHandle Subject, FPersonHandle Other = FPersonHandle(), bool bOnce = false)
	{
		if (!Other.IsSet()) { Other = D.Host; }
		if (!Subject.IsSet() || Subject == Other || !World.GetEntities().FindPerson(Subject)) { return; }
		if (bOnce)
		{
			const FTalkMark Mark{ Event, Subject, Other };
			if (D.Marks.Contains(Mark)) { return; }
			D.Marks.Add(Mark);
		}
		const FTalkWritebackDef* Def = XWDialogue::FindWriteback(Event);
		if (!Def) { return; }
		const FNetNode Who = FNetNode::Of(Subject);
		for (const TPair<FName, float>& E : Def->Self)
		{
			const FRelationKindDef* K = XWNetwork::FindKind(E.Key);
			const FNetNode To = K && K->Target == ENetNodeKind::Self ? FNetNode::MakeSelf() : FNetNode::Of(Other);
			XWNetwork::Add(World, Who, E.Key, To, E.Value, TEXT("Talk"));
		}
		if (Def->Peers.Num() > 0)
		{
			for (const FTalkSeat& S : D.Seats)
			{
				if (S.Person == Subject || !World.GetEntities().FindPerson(S.Person)) { continue; }
				for (const TPair<FName, float>& E : Def->Peers) { XWNetwork::Add(World, FNetNode::Of(S.Person), E.Key, Who, E.Value, TEXT("Talk")); }
			}
		}
		if (!Def->Counter.IsNone()) { XWNetwork::AddCount(World, Who, FNetNode::Of(Other), Def->Counter); }
	}

	/** 最后一句臣子说的话（不含王、旁白） */
	int32 LastGuestLine(const FDialogue& D)
	{
		for (int32 I = D.Lines.Num() - 1; I >= 0; --I) { if (D.Lines[I].Speaker.IsSet() && D.Lines[I].Speaker != D.Host) { return I; } }
		return INDEX_NONE;
	}

	/** 谈这卷案时他这句带的事实：递的人照奏章原样；附和的照说出口的数；反对的说真数；观望的不带 */
	void CaseFacts(const FXWWorld& World, const FDialogue& D, FPersonHandle Speaker, ETalkStance Stance, TArray<FDocFact>& Out)
	{
		const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
		if (!Case) { return; }
		for (int32 MemoId : Case->Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, MemoId);
			const FDocument* Doc = M ? XWDocs::Find(World, M->Document) : nullptr;
			if (!Doc) { continue; }
			const bool bAuthor = Doc->Speaker == FNetNode::Of(Speaker);
			for (FDocFact F : Doc->Facts)
			{
				if (bAuthor) { Out.Add(F); continue; }
				if (Stance == ETalkStance::Support)
				{
					F.Status = (F.StatedValue == F.TrueValue && F.StatedId == F.TrueId) ? EFactStatus::True : EFactStatus::Deceived;
					Out.Add(F);
				}
				else if (Stance == ETalkStance::Oppose)
				{
					F.StatedValue = F.TrueValue;
					F.StatedId = F.TrueId;
					F.Status = EFactStatus::True;
					Out.Add(F);
				}
			}
		}
	}

	/** 这一场有没有要定的事：议题那一卷开着、还有等着批又不是只阅的本子（召见不设议题、议题只是请安这类只阅的，就没有） */
	bool HasDecision(const FXWWorld& World, const FDialogue& D)
	{
		const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
		if (!Case || !Case->IsOpen()) { return false; }
		for (int32 Id : Case->Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			if (!(Cause && Cause->bReadOnly)) { return true; }
		}
		return false;
	}

	/** 他接着说一句：接上一句臣子的话（同立场附和、反立场反驳），带上议题的事实；没有要定的事就只说恭候垂询 */
	void SayOne(FXWWorld& World, FDialogue& D, FPersonHandle P)
	{
		const FTalkSeat* Seat = D.FindSeat(P);
		if (!Seat || Seat->bMuted || !World.GetEntities().FindPerson(P)) { return; }
		bool bVague = false;
		const bool bDecision = HasDecision(World, D);
		const ETalkStance Stance = bDecision ? SpokenStance(World, D, *Seat, &bVague) : ETalkStance::Watch;
		FLineDraft L;
		L.Speaker = P;
		L.Stance = Stance;
		L.Act = TEXT("Say");
		const int32 Last = LastGuestLine(D);
		if (Last != INDEX_NONE && D.Lines[Last].Speaker != P && Stance != ETalkStance::Watch && D.Lines[Last].Stance != ETalkStance::Watch)
		{
			L.Quote = Last;
			L.Act = D.Lines[Last].Stance == Stance ? FName(TEXT("Agree")) : FName(TEXT("Rebut"));
			L.Args.Add(NodeArg(TEXT("Who"), FNetNode::Of(D.Lines[Last].Speaker)));
		}
		const FString Base = !bDecision ? FString(TEXT("Talk.Say.NoTopic")) : L.Act == TEXT("Say") ? FString::Printf(TEXT("Talk.Say.%s"), bVague ? TEXT("Vague") : GetTalkStanceId(Stance)) : FString::Printf(TEXT("Talk.%s"), *L.Act.ToString());
		L.SaidKey = FName(*(Base + TEXT(".Said")));
		L.InnerKey = FName(*(Base + TEXT(".Inner")));
		const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
		if (Case && Case->Owner.IsSet()) { L.Args.Add(NodeArg(TEXT("Owner"), FNetNode::Of(Case->Owner))); }
		if (Stance != ETalkStance::Watch) { CaseFacts(World, D, P, Stance, L.Facts); }
		const FName Act = L.Act;
		const FPersonHandle Quoted = L.Quote != INDEX_NONE ? D.Lines[L.Quote].Speaker : FPersonHandle();
		AddLine(World, D, MoveTemp(L));
		if (Act != TEXT("Say")) { Writeback(World, D, Act, Quoted, P, true); }   // 被反驳的 → 驳他的人厌恶、被附和的 → 附和的人好感（一对人一次）
	}

	/** 写一句冷场（这一段王还没动之前只写一次） */
	void Hush(FXWWorld& World, FDialogue& D)
	{
		if (D.Lines.Num() > 0 && D.Lines.Last().Act == TEXT("Hush")) { return; }
		FLineDraft L;
		L.Act = TEXT("Hush");
		L.SaidKey = TEXT("Talk.Hush.Said");
		AddLine(World, D, MoveTemp(L));
	}

	/** 王一个动作之后谁接着说：被点名 → 被引用 → 对立方 → 爱出头的，至多 FollowUps 人；冷场后只有前两种 */
	void FollowUp(FXWWorld& World, FDialogue& D, FPersonHandle Named, FPersonHandle Quoted, FPersonHandle Just = FPersonHandle())   // Just：刚答完王的人，这一轮不再开口（一问只回一句）
	{
		const bool bHushed = D.TopicLines >= DP().TopicLines;
		auto Can = [&D, &World](FPersonHandle P)
		{
			const FTalkSeat* S = D.FindSeat(P);
			return S && !S->bMuted && World.GetEntities().FindPerson(P) != nullptr;
		};
		TArray<FPersonHandle> Order;
		if (Named.IsSet() && Can(Named)) { Order.AddUnique(Named); }
		if (Quoted.IsSet() && Quoted != Just && Can(Quoted)) { Order.AddUnique(Quoted); }
		const int32 Cap = FMath::Max(1, DP().FollowUps);
		if (!bHushed)
		{
			// 爱出头：外向 + 胆量，最近三句里说过的往后排
			auto Eager = [&](FPersonHandle P)
			{
				int32 Recent = 0;
				for (int32 I = D.Lines.Num() - 1, N = 0; I >= 0 && N < 3; --I)
				{
					if (!D.Lines[I].Speaker.IsSet() || D.Lines[I].Speaker == D.Host) { continue; }
					++N;
					if (D.Lines[I].Speaker == P) { ++Recent; }
				}
				return Tend(World, P, ETendency::Extraversion) + Tend(World, P, ETendency::Boldness) - 30.0f * Recent;
			};
			auto Pick = [&](TFunctionRef<bool(const FTalkSeat&)> Filter)
			{
				FPersonHandle Best;
				float BestScore = -MAX_flt;
				for (const FTalkSeat& S : D.Seats)
				{
					if (Order.Contains(S.Person) || S.Person == Just || !Can(S.Person) || !Filter(S)) { continue; }
					const float Score = Eager(S.Person);
					if (Score > BestScore) { BestScore = Score; Best = S.Person; }   // 同分取座次在前的：确定
				}
				return Best;
			};
			// 对立方：和最后一个要说话的人（或上一句臣子）立场相反的
			ETalkStance Ref = ETalkStance::Watch;
			if (Order.Num() > 0) { if (const FTalkSeat* S = D.FindSeat(Order.Last())) { Ref = SpokenStance(World, D, *S); } }
			else if (const int32 Last = LastGuestLine(D); Last != INDEX_NONE) { Ref = D.Lines[Last].Stance; }
			if (Order.Num() < Cap && Ref != ETalkStance::Watch)
			{
				const ETalkStance Want = Opposite(Ref);
				const FPersonHandle Opp = Pick([&](const FTalkSeat& S) { return SpokenStance(World, D, S) == Want; });
				if (Opp.IsSet()) { Order.Add(Opp); }
			}
			if (Order.Num() < Cap)
			{
				const FPersonHandle E = Pick([](const FTalkSeat&) { return true; });
				if (E.IsSet()) { Order.Add(E); }
			}
		}
		if (Order.Num() > Cap) { Order.SetNum(Cap); }
		for (FPersonHandle P : Order) { SayOne(World, D, P); }
		if (D.TopicLines >= DP().TopicLines) { Hush(World, D); }
	}

	/** 他回答王的一问：这一档的效果写进关系网络（他 → 王），写一句他的回答，再排人接着说 */
	void Answer(FXWWorld& World, FDialogue& D, FPersonHandle Guest, FName Intent, int32 Tier, const FString& Said, const FString& Inner, FPersonHandle Quoted, bool bFollow)
	{
		const FIntentDef* Def = FindIntent(Intent);
		Tier = FMath::Clamp(Tier, 0, 2);
		if (Def)
		{
			for (const TPair<FName, float>& E : Def->Effects[Tier])
			{
				if (E.Key == TEXT("FavorOwed")) { XWNetwork::AddCount(World, FNetNode::Of(Guest), FNetNode::Of(D.Host), TEXT("FavorOwed"), FMath::RoundToInt(E.Value)); continue; }   // 许诺：王欠他一笔人情
				XWNetwork::Add(World, FNetNode::Of(Guest), E.Key, FNetNode::Of(D.Host), E.Value, TEXT("Dialogue"));
			}
		}
		if (Intent == ExploitCrushIntent)   // 利用痴情：他暗恋的人在场，就知道王拿自己说事
		{
			const FPersonHandle Crush = XWDialogue::FindCrushOf(World, Guest);
			if (Crush.IsSet() && D.FindSeat(Crush)) { XWNetwork::Add(World, FNetNode::Of(Crush), TEXT("Dislike"), FNetNode::Of(D.Host), XWParams::Get<FDialogueParams>().ExploitCrushDislike, TEXT("Dialogue")); }
		}
		const FString Base = FString::Printf(TEXT("Dialogue.Reply.%s.%d"), *Intent.ToString(), Tier);
		FLineDraft L;
		L.Speaker = Guest;
		L.Act = TEXT("Answer");
		if (const FTalkSeat* S = D.FindSeat(Guest)) { L.Stance = SpokenStance(World, D, *S); }
		L.Quote = D.Lines.Num() - 1;   // 回的是王那一句
		L.SaidKey = FName(*(Base + TEXT(".Said")));
		L.InnerKey = FName(*(Base + TEXT(".Inner")));
		L.SaidText = Said;
		L.InnerText = Inner;
		AddLine(World, D, MoveTemp(L));
		D.Waiting = FPersonHandle();
		D.WaitingIntent = NAME_None;
		if (bFollow) { FollowUp(World, D, FPersonHandle(), Quoted, Guest); }
	}

	/** 王那一边一句旁白式的话（禁言、逐出、传人、公告、出示……） */
	void KingLine(FXWWorld& World, FDialogue& D, FName Act, FPersonHandle Who, int32 Quote, const FString& Raw = FString())
	{
		FLineDraft L;
		L.Speaker = D.Host;
		L.Act = Act;
		L.Quote = Quote;
		L.SaidKey = FName(*FString::Printf(TEXT("Talk.King.%s.Said"), *Act.ToString()));
		if (Who.IsSet()) { L.Args.Add(NodeArg(TEXT("Who"), FNetNode::Of(Who))); }
		if (!Raw.IsEmpty()) { L.Args.Add(RawArg(TEXT("Text"), Raw)); }
		AddLine(World, D, MoveTemp(L));
	}

	/** 群文件：王看过的才能放（他是听的人或读过） */
	bool KingHasSeen(const FDocument& Doc, FPersonHandle King)
	{
		const FNetNode K = FNetNode::Of(King);
		return Doc.Speaker == K || Doc.Audience.Contains(K) || Doc.SeenBy.Contains(K);
	}

	void AddFile(FDialogue& D, int32 Document, ETalkTrust Trust)
	{
		if (Document == INDEX_NONE) { return; }
		if (FTalkFile* F = D.Files.FindByPredicate([Document](const FTalkFile& X) { return X.Document == Document; }))
		{
			if (Trust != ETalkTrust::Unverified) { F->Trust = Trust; }
			return;
		}
		D.Files.Add({ Document, Trust });
	}

	/** 开场时的群文件：这卷案递上来的奏章、宫务大臣写的那一段 */
	void SeedFiles(const FXWWorld& World, FDialogue& D)
	{
		const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
		if (!Case) { return; }
		for (int32 MemoId : Case->Memorials) { if (const FMemorial* M = XWMemorials::Find(World, MemoId)) { AddFile(D, M->Document, ETalkTrust::Unverified); } }
		AddFile(D, Case->Brief, ETalkTrust::Unverified);
	}

	FCivilizationHandle CivOfHost(const FXWWorld& World, const FDialogue& D)
	{
		const FPerson* P = World.GetEntities().FindPerson(D.Host);
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 开一场：定在场的人与各自的立场、放群文件、关掉王别的开着的场 */
	FDialogue& OpenSession(FXWWorld& World, FPersonHandle Host, FName Kind, int32 CaseThread, const TArray<FPersonHandle>& People)
	{
		for (FDialogue& Old : World.Dialogues.List) { if (Old.bOpen && Old.Host == Host) { Old.bOpen = false; } }   // 一次只开一场：上一场留着（这卷案没定）
		FDialogue& D = World.Dialogues.List.AddDefaulted_GetRef();
		D.Id = World.Dialogues.NextId++;
		D.Kind = Kind;
		D.Case = CaseThread;
		D.Host = Host;
		D.Turn = World.GetCurrentTurn();
		const FTalkKindDef* K = XWDialogue::FindKind(Kind);
		const int32 Cap = K ? K->Seats : 3;
		for (FPersonHandle P : People)
		{
			if (D.Seats.Num() >= Cap) { break; }
			if (!P.IsSet() || P == Host || D.IsHere(P) || !World.GetEntities().FindPerson(P)) { continue; }
			FTalkSeat& S = D.Seats.AddDefaulted_GetRef();
			S.Person = P;
		}
		for (FTalkSeat& S : D.Seats) { S.Stance = XWDialogue::GetStance(World, D, S.Person); }
		SeedFiles(World, D);
		return D;
	}

	/** 他牵扯的第一卷开着的突发案（负责人、主题、递的人、奏章里说的人）；没有返回 INDEX_NONE */
	int32 SuddenCaseOf(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who)
	{
		for (const FDocCase& Case : World.Documents.Cases)
		{
			if (!Case.IsOpen() || !Case.bSudden || Case.bWithheld || Case.Civ != Civ) { continue; }
			if (Case.Owner == Who || Case.Subject == FNetNode::Of(Who)) { return Case.Thread; }
			for (int32 Id : Case.Memorials) { if (const FMemorial* M = XWMemorials::Find(World, Id); M && (M->Author == Who || M->Subject == Who)) { return Case.Thread; } }
		}
		return INDEX_NONE;
	}

	/** 召见（主角下的敕令）：临世里开一场召见；临世之间开小空间（宫里，一起召见的同在一场）。Slot 是开着的案就以它为议题，临世之间没写就取他牵扯的突发案 */
	void OnSummon(FXWWorld& World, const FXWCommand& C)
	{
		if (C.Issuer != World.GetProtagonist()) { return; }   // 别国的王召见不开对话（只有玩家这边有对话）
		TArray<FPersonHandle> People;
		People.Add(C.Target);
		People.Append(C.People);
		const bool bCourt = XWCourtDay::IsInCourt(World);
		const FDocCase* Case = C.Slot != INDEX_NONE ? XWDocs::FindCase(World, C.Slot) : nullptr;
		int32 Topic = Case && Case->IsOpen() ? C.Slot : INDEX_NONE;
		if (Topic == INDEX_NONE && !bCourt)
		{
			const FPerson* Host = World.GetEntities().FindPerson(C.Issuer);
			Topic = Host ? SuddenCaseOf(World, Host->Civilization, C.Target) : INDEX_NONE;
		}
		OpenSession(World, C.Issuer, bCourt ? FName(TEXT("Summons")) : FName(TEXT("Space")), Topic, People);
	}

	struct FSummonHook { FSummonHook() { XWEdicts::SetAfterExecute(TEXT("Summon"), &OnSummon); } } GSummonHook;

	/** 矛盾成立后他怎么回应：胆大 → 狡辩（恨王多于恩 → 反咬）；顺从 → 请罪；否则改口。铁证不能狡辩 */
	FName Respond(const FXWWorld& World, FPersonHandle Who, FPersonHandle King, bool bIronclad)
	{
		const float Bold = Tend(World, Who, ETendency::Boldness);
		if (!bIronclad && Bold >= DP().QuibbleLine)
		{
			const FKingRegard R = XWAuthority::GetRegard(World, Who, King);
			return R.Hate > R.Grace ? FName(TEXT("Counter")) : FName(TEXT("Quibble"));
		}
		return Tend(World, Who, ETendency::Deference) >= DP().PleadLine ? FName(TEXT("Plead")) : FName(TEXT("Recant"));
	}

	int32 BestGrade(const FXWWorld& World, FPersonHandle P)
	{
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(World, P, Offices);
		int32 Best = MAX_int32;
		for (const FOfficeDef* O : Offices) { if (O) { Best = FMath::Min(Best, O->Grade); } }
		return Best;
	}
}

namespace XWDialogue
{

void SetTendencyReader(FTendencyReader Reader) { DialogueTendencyReader = Reader; }

const FTalkKindDef* FindKind(FName Id)
{
	EnsureLoaded();
	return Kinds().FindByPredicate([Id](const FTalkKindDef& D) { return D.Id == Id; });
}

const FTalkFaceDef* FindFace(FName Id)
{
	EnsureLoaded();
	return Faces().FindByPredicate([Id](const FTalkFaceDef& D) { return D.Id == Id; });
}

const FTalkWritebackDef* FindWriteback(FName Id)
{
	EnsureLoaded();
	return Writebacks().FindByPredicate([Id](const FTalkWritebackDef& D) { return D.Id == Id; });
}

const FDialogue* Find(const FXWWorld& World, int32 Id) { return World.Dialogues.List.FindByPredicate([Id](const FDialogue& D) { return D.Id == Id; }); }

const FDialogue* FindOpenOf(const FXWWorld& World, FPersonHandle Host)
{
	for (int32 I = World.Dialogues.List.Num() - 1; I >= 0; --I)
	{
		const FDialogue& D = World.Dialogues.List[I];
		if (D.bOpen && D.Host == Host) { return &D; }
	}
	return nullptr;
}

bool IsIntent(FName Intent) { return FindIntent(Intent) != nullptr; }

FPersonHandle FindCrushOf(const FXWWorld& World, FPersonHandle Guest)
{
	FPersonHandle Best;
	float BestLove = 0.0f;
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Guest)))
	{
		for (const FRelationTie& Tie : Book->Ties)   // 按第一次交集的先后，同值取先来的
		{
			const FPersonHandle Other = Tie.Target.AsPerson();
			if (Other.IsSet() && Tie.Get(TEXT("Love")) > BestLove && XWRomance::HasCrush(World, Guest, Other)) { Best = Other; BestLove = Tie.Get(TEXT("Love")); }
		}
	}
	return Best;
}

int32 GetRuleTier(const FXWWorld& World, FPersonHandle Guest, FPersonHandle Host, FName Intent)
{
	const FIntentDef* Def = FindIntent(Intent);
	const FKingRegard R = XWAuthority::GetRegard(World, Guest, Host);
	const float Lean = Def ? Def->Sign * (Tend(World, Guest, Def->Tendency) - 50.0f) : 0.0f;
	const float Score = R.Grace - R.Hate + DP().TendencyWeight * Lean;
	return Score >= DP().GoodLine ? 2 : Score <= DP().BadLine ? 0 : 1;
}

void GetCouncilMembers(const FXWWorld& World, FCivilizationHandle Civ, int32 CaseThread, int32 Seats, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return; }
	const FPersonHandle King = World.GetRulerOf(Civ);
	auto Add = [&](FPersonHandle P)
	{
		const FPerson* X = World.GetEntities().FindPerson(P);
		if (Out.Num() < Seats && X && P != King && X->Civilization == Civ) { Out.AddUnique(P); }
	};
	const FDocCase* Case = CaseThread != INDEX_NONE ? XWDocs::FindCase(World, CaseThread) : nullptr;
	TSet<FName> Institutions;
	if (Case)
	{
		Add(Case->Owner);
		if (Case->Subject.IsSet() && Case->Subject.Kind == ENetNodeKind::Person) { Add(Case->Subject.AsPerson()); }
		for (int32 MemoId : Case->Memorials) { if (const FMemorial* M = XWMemorials::Find(World, MemoId)) { Add(M->Author); } }
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(World, Case->Owner, Offices);
		for (const FOfficeDef* O : Offices) { if (O && !O->Institution.IsNone()) { Institutions.Add(O->Institution); } }
	}
	// 同一机构的官、再按品补（一品最高；同品照国里的名单序：确定）
	TArray<TPair<FPersonHandle, int32>> Officials;
	for (FPersonHandle P : C->People)
	{
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(World, P, Offices);
		if (Offices.Num() == 0) { continue; }
		bool bSame = false;
		for (const FOfficeDef* O : Offices) { if (O && Institutions.Contains(O->Institution)) { bSame = true; } }
		Officials.Emplace(P, BestGrade(World, P) - (bSame ? 100 : 0));
	}
	Officials.StableSort([](const TPair<FPersonHandle, int32>& A, const TPair<FPersonHandle, int32>& B) { return A.Value < B.Value; });
	for (const TPair<FPersonHandle, int32>& O : Officials) { Add(O.Key); }
}

ETalkStance GetStance(const FXWWorld& World, const FDialogue& D, FPersonHandle Person)
{
	const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
	const float Line = DP().StanceLine;
	float Score = 0.0f;
	if (Case && Case->Owner.IsSet())
	{
		if (Person == Case->Owner) { return ETalkStance::Support; }
		const FNetNode A = FNetNode::Of(Person), O = FNetNode::Of(Case->Owner);
		Score = XWNetwork::Get(World, A, TEXT("Affection"), O) + XWNetwork::Get(World, A, TEXT("Trust"), O) + XWNetwork::Get(World, A, TEXT("Gratitude"), O)
			- XWNetwork::Get(World, A, TEXT("Hatred"), O) - XWNetwork::Get(World, A, TEXT("Dislike"), O) - XWNetwork::Get(World, A, TEXT("Rivalry"), O);
		const int32 Fa = XWFactions::FindFactionOf(World, Person), Fo = XWFactions::FindFactionOf(World, Case->Owner);
		if (Fa != INDEX_NONE && Fo != INDEX_NONE) { Score += Fa == Fo ? DP().FactionLean : -DP().FactionLean; }
		Score += XWCases::DramaLean(World, *Case, Person);   // 戏码
	}
	else
	{
		const FKingRegard R = XWAuthority::GetRegard(World, Person, D.Host);
		Score = R.Grace - R.Hate;
	}
	return Score >= Line ? ETalkStance::Support : Score <= -Line ? ETalkStance::Oppose : ETalkStance::Watch;
}

bool CanDecide(const FXWWorld& World, const FDialogue& D, FName* OutWhy)
{
	auto No = [OutWhy](const TCHAR* Key) { if (OutWhy) { *OutWhy = Key; } return false; };
	const FTalkKindDef* K = FindKind(D.Kind);
	if (!K || K->Decide.IsNone()) { return No(TEXT("Command.TalkCannotDecide")); }
	if (D.Case == INDEX_NONE) { return No(TEXT("Command.TalkNoCase")); }
	if (K->Decide != TEXT("Yes") && !XWInstitutions::IsFounded(World, CivOfHost(World, D), K->Decide)) { return No(TEXT("Command.TalkNeedsInstitution")); }
	return true;
}

ETalkVerdict Judge(const FXWWorld& World, const FDialogue& D, int32 Line, int32 Document, FPersonHandle* OutExposer)
{
	if (OutExposer) { *OutExposer = FPersonHandle(); }
	if (!D.Lines.IsValidIndex(Line)) { return ETalkVerdict::Irrelevant; }
	const FDialogueLine& L = D.Lines[Line];
	const FDocument* Said = XWDocs::Find(World, L.Document);
	const FDocument* File = XWDocs::Find(World, Document);
	if (!Said || !File) { return ETalkVerdict::Irrelevant; }
	for (const FDocFact& A : Said->Facts)
	{
		for (const FDocFact& B : File->Facts)
		{
			if (A.Key != B.Key || A.About != B.About) { continue; }
			if (FMath::IsNearlyEqual(A.StatedValue, B.StatedValue) && A.StatedId == B.StatedId) { continue; }   // 对得上：不算
			if (B.Status != EFactStatus::True)   // 文件本身是假的：在场知情、胆大的人当场拆穿
			{
				for (const FTalkSeat& S : D.Seats)
				{
					if (S.bMuted) { continue; }
					const bool bKnows = (File->Speaker == FNetNode::Of(S.Person) && B.Status == EFactStatus::Concealed) || B.AlteredBy == S.Person
						|| (S.Person == L.Speaker && FMath::IsNearlyEqual(A.StatedValue, B.TrueValue) && A.StatedId == B.TrueId);
					if (bKnows && File->Speaker != FNetNode::Of(S.Person) && B.AlteredBy != S.Person && Tend(World, S.Person, ETendency::Boldness) >= DP().ExposeLine)
					{
						if (OutExposer) { *OutExposer = S.Person; }
						return ETalkVerdict::Backfire;
					}
				}
			}
			if (File->Speaker == FNetNode::Of(L.Speaker)) { return ETalkVerdict::OwnWords; }
			if (!DP().SecretKind.IsNone() && File->Kind == DP().SecretKind) { return ETalkVerdict::Leak; }
			return ETalkVerdict::Contradiction;
		}
	}
	return ETalkVerdict::Irrelevant;
}

void GetProposalCandidates(const FXWWorld& World, int32 DialogueId, FPersonHandle Who, TArray<FName>& Out)
{
	Out.Reset();
	const FDialogue* D = Find(World, DialogueId);
	if (!D || D->Case == INDEX_NONE) { return; }
	const FTalkSeat* Seat = D->FindSeat(Who);
	if (!Seat || Seat->bMuted) { return; }
	const FCivilizationHandle Civ = CivOfHost(World, *D);
	for (const FCaseActionDef& A : XWCases::GetActions())   // 表序；一并批准不是一卷案的办法
	{
		if (A.Id == TEXT("Act.ApproveAll") || !XWCases::CanHandle(World, Civ, D->Case, A.Id)) { continue; }
		Out.Add(A.Id);
	}
}

FCommandResult CheckSpeak(const FXWWorld& World, const FXWCommand& C)
{
	const FDialogue* D = Find(World, C.Slot);
	if (!D || !D->bOpen || D->Host != C.Issuer) { return Result(false, TEXT("NoDialogue"), TEXT("Command.DialogueNone")); }
	if (D->Waiting.IsSet()) { return Result(false, TEXT("Waiting"), TEXT("Command.DialogueWaiting")); }
	const FTalkSeat* Seat = D->FindSeat(C.Target);
	if (!Seat || !World.GetEntities().FindPerson(C.Target)) { return Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere")); }
	if (Seat->bMuted) { return Result(false, TEXT("Muted"), TEXT("Command.TalkMuted")); }
	if (C.Quote != INDEX_NONE && !D->Lines.IsValidIndex(C.Quote)) { return Result(false, TEXT("BadLine"), TEXT("Command.TalkBadLine")); }
	if (!IsIntent(C.Id)) { return Result(false, TEXT("BadIntent"), TEXT("Command.DialogueBadIntent")); }
	if (C.Id == ExploitCrushIntent && !FindCrushOf(World, C.Target).IsSet()) { return Result(false, TEXT("NoCrush"), TEXT("Command.DialogueNoCrush")); }   // 利用痴情只对正在暗恋某人的人
	return Ok();
}

FCommandResult Speak(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckSpeak(World, C);
	if (!R.bOk) { return R; }
	FDialogue* D = FindMutable(World, C.Slot);
	FLineDraft L;
	L.Speaker = C.Issuer;
	L.Act = TEXT("King");
	L.Quote = C.Quote;
	L.SaidKey = FName(*FString::Printf(TEXT("Dialogue.Ask.%s%s"), *C.Id.ToString(), D->Case == INDEX_NONE && C.Id == TEXT("Persuade") ? TEXT(".Free") : TEXT("")));   // 没议题：劝说换一句不指代「这件事」的
	L.SaidText = C.Reason;
	L.Args.Add(NodeArg(TEXT("Who"), FNetNode::Of(C.Target)));
	AddLine(World, *D, MoveTemp(L));
	D->RuleTier = GetRuleTier(World, C.Target, D->Host, C.Id);
	const FPersonHandle Quoted = C.Quote != INDEX_NONE ? D->Lines[C.Quote].Speaker : FPersonHandle();
	if (C.bFlag)   // 开着大模型：等它回答（`DialogueReply`）
	{
		D->Waiting = C.Target;
		D->WaitingIntent = C.Id;
		return R;
	}
	Answer(World, *D, C.Target, C.Id, D->RuleTier, FString(), FString(), Quoted, true);   // 没开：照规则那一档、模板句
	return R;
}

FCommandResult CheckReply(const FXWWorld& World, const FXWCommand& C)
{
	const FDialogue* D = Find(World, C.Slot);
	if (!D || !D->bOpen || D->Host != C.Issuer || !D->Waiting.IsSet() || D->Waiting != C.Target) { return Result(false, TEXT("NotWaiting"), TEXT("Command.DialogueNotWaiting")); }
	return Ok();
}

FCommandResult Reply(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckReply(World, C);
	if (!R.bOk) { return R; }
	FDialogue* D = FindMutable(World, C.Slot);
	const int32 Tier = FMath::Clamp(FMath::RoundToInt(C.Amount), D->RuleTier - 1, D->RuleTier + 1);   // 模型只能在规则那一档上下一档以内
	FString Said, Inner;
	if (!C.Reason.Split(TEXT("\n---\n"), &Said, &Inner)) { Said = C.Reason; }
	Answer(World, *D, C.Target, D->WaitingIntent, Tier, Said.TrimStartAndEnd(), Inner.TrimStartAndEnd(), FPersonHandle(), true);
	return R;
}

// 检查「开场」：种类、时段、议题与在场的人
static FCommandResult CheckTalkOpen(const FXWWorld& World, const FXWCommand& C)
{
	const FName Kind = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
	const FTalkKindDef* K = FindKind(Kind);
	if (!K || Kind == TEXT("Summons")) { return Result(false, TEXT("BadKind"), TEXT("Command.TalkBadKind")); }   // 召见走敕令「召见」
	if (Kind == TEXT("Space"))   // 现身处当面召见：不占名额、只限那一片里的人；宫里的小空间走敕令「召见」
	{
		if (XWCourtDay::IsInCourt(World)) { return Result(false, TEXT("NotNow"), TEXT("Command.TalkNotNow")); }
		if (C.People.Num() == 0) { return Result(false, TEXT("NoOne"), TEXT("Command.TalkNoOne")); }
		if (C.People.Num() > K->Seats) { return Result(false, TEXT("Full"), TEXT("Command.TalkFull")); }
		for (FPersonHandle P : C.People) { if (!XWYogAbilities::IsInAppearance(World, P)) { return Result(false, TEXT("NotAppeared"), TEXT("Command.TalkNotAppeared")); } }
	}
	if (!K->Segment.IsNone())
	{
		const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(World);
		if (!Seg || Seg->Id != K->Segment) { return Result(false, TEXT("NotNow"), TEXT("Command.TalkNotNow")); }
	}
	const FPerson* Host = World.GetEntities().FindPerson(C.Issuer);
	if (C.Slot != INDEX_NONE)
	{
		const FDocCase* Case = XWDocs::FindCase(World, C.Slot);
		if (!Case || !Case->IsOpen() || !Host || Case->Civ != Host->Civilization) { return Result(false, TEXT("NoCase"), TEXT("Command.TalkNoCase")); }
	}
	else if (Kind == TEXT("Council")) { return Result(false, TEXT("NoCase"), TEXT("Command.TalkNoCase")); }   // 议事会一个议题一场
	if (Kind != TEXT("Council"))
	{
		if (C.People.Num() == 0) { return Result(false, TEXT("NoOne"), TEXT("Command.TalkNoOne")); }
		for (FPersonHandle P : C.People)
		{
			const FPerson* X = World.GetEntities().FindPerson(P);
			if (!X || !Host || X->Civilization != Host->Civilization || P == C.Issuer) { return Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere")); }
		}
	}
	return Ok();
}

// 王摆脸色：写回、风向带人改立场、这句的人照表里的反应接话
static void TalkFace(FXWWorld& World, const FXWCommand& C, FDialogue& D)
{
	const FTalkFaceDef* F = FindFace(C.Ids[0]);
	FDialogueLine& L = D.Lines[C.Quote];
	L.Face = F->Id;
	const FPersonHandle Who = L.Speaker;
	const ETalkStance Was = L.Stance;
	// 写回：一人一议题只算一次；全场听得到的场里还算当众斥责或当众夸
	const FTalkKindDef* K = FindKind(D.Kind);
	Writeback(World, D, FName(*(TEXT("Face.") + F->Id.ToString())), Who, FPersonHandle(), true);
	if (K && K->bPublic && !F->Public.IsNone()) { Writeback(World, D, F->Public, Who, FPersonHandle(), true); }
	if (F->Wind != 0 && Was != ETalkStance::Watch)   // 风向：爱看风向的人跟着改立场，硬骨头不动
	{
		const ETalkStance Dir = F->Wind > 0 ? Was : Opposite(Was);
		for (FTalkSeat& S : D.Seats) { if (S.Person != Who && IsFollower(World, S.Person)) { S.Stance = Dir; } }
	}
	if (F->Self == TEXT("Keep")) { SayOne(World, D, Who); }
	else
	{
		if (FTalkSeat* S = FindSeatMutable(D, Who)) { S->Stance = ETalkStance::Watch; }
		FLineDraft Line;
		Line.Speaker = Who;
		Line.Act = FName(*(TEXT("Face.") + F->Self.ToString()));
		Line.Quote = C.Quote;
		Line.SaidKey = FName(*FString::Printf(TEXT("Talk.Face.%s.Said"), *F->Self.ToString()));
		Line.InnerKey = FName(*FString::Printf(TEXT("Talk.Face.%s.Inner"), *F->Self.ToString()));
		AddLine(World, D, MoveTemp(Line));
	}
	FollowUp(World, D, FPersonHandle(), FPersonHandle());
}

// 引用一句 + 出示一份群文件：判定、写回、这句的人或拆穿的人接话
static ETalkVerdict TalkShow(FXWWorld& World, const FXWCommand& C, FDialogue& D)
{
	const FPersonHandle Who = D.Lines[C.Quote].Speaker;
	FPersonHandle Exposer;
	const ETalkVerdict V = Judge(World, D, C.Quote, C.Doc, &Exposer);
	KingLine(World, D, TEXT("Show"), Who, C.Quote);
	FTalkFile* File = D.Files.FindByPredicate([&C](const FTalkFile& F) { return F.Document == C.Doc; });
	FLineDraft L;
	L.Quote = C.Quote;
	L.Act = FName(*(FString(TEXT("Show.")) + GetTalkVerdictId(V)));
	L.Args.Add(NodeArg(TEXT("Who"), FNetNode::Of(Who)));
	if (V == ETalkVerdict::Irrelevant)   // 全场沉默
	{
		L.SaidKey = TEXT("Talk.Show.Irrelevant.Said");
		AddLine(World, D, MoveTemp(L));
	}
	else if (V == ETalkVerdict::Backfire)   // 文件是假的，被当场拆穿：王被反打脸
	{
		if (File) { File->Trust = ETalkTrust::False; }
		if (const FTalkWritebackDef* Def = FindWriteback(TEXT("Backfire")))   // 王的威小降：在场的人 → 王
		{
			for (const FTalkSeat& S : D.Seats) { for (const TPair<FName, float>& E : Def->Peers) { XWNetwork::Add(World, FNetNode::Of(S.Person), E.Key, FNetNode::Of(D.Host), E.Value, TEXT("Talk")); } }
		}
		L.Speaker = Exposer;
		if (const FTalkSeat* S = D.FindSeat(Exposer)) { L.Stance = S->Stance; }
		L.SaidKey = TEXT("Talk.Show.Backfire.Said");
		L.InnerKey = TEXT("Talk.Show.Backfire.Inner");
		AddLine(World, D, MoveTemp(L));
	}
	else
	{
		if (File) { File->Trust = ETalkTrust::Verified; }
		const FDocument* Shown = XWDocs::Find(World, C.Doc);
		const FPersonHandle Source = Shown ? Shown->Speaker.AsPerson() : FPersonHandle();
		if (V == ETalkVerdict::Leak)   // 密报：来源曝光，全场知道有人在盯
		{
			FLineDraft Leak;
			Leak.Act = TEXT("Show.Leak");
			Leak.SaidKey = TEXT("Talk.Show.Leak.Said");
			AddLine(World, D, MoveTemp(Leak));
			Writeback(World, D, TEXT("LeakSource"), Source);   // 线人危险：在场的人 → 线人
			TArray<FPersonHandle> Here;
			for (const FTalkSeat& S : D.Seats) { Here.Add(S.Person); }
			for (FPersonHandle P : Here) { Writeback(World, D, TEXT("LeakFear"), P); }   // 人人自危
		}
		if (V == ETalkVerdict::OwnWords) { Writeback(World, D, TEXT("OwnWords"), Who); }
		else
		{
			Writeback(World, D, TEXT("Slapped"), Who);
			if (Source.IsSet() && Source != Who) { Writeback(World, D, TEXT("SlappedSource"), Who, Source); }   // 他 → 打脸的证据来源
		}
		const FName How = Respond(World, Who, D.Host, V == ETalkVerdict::OwnWords);
		L.Speaker = Who;
		L.Act = FName(*(TEXT("Show.") + How.ToString()));
		L.SaidKey = FName(*FString::Printf(TEXT("Talk.Show.%s.Said"), *How.ToString()));
		L.InnerKey = FName(*FString::Printf(TEXT("Talk.Show.%s.Inner"), *How.ToString()));
		if (FTalkSeat* S = FindSeatMutable(D, Who))
		{
			if (How == TEXT("Plead") || How == TEXT("Recant")) { S->Stance = ETalkStance::Watch; }   // 认了：不再坚持
			L.Stance = S->Stance;
		}
		AddLine(World, D, MoveTemp(L));
	}
	FollowUp(World, D, FPersonHandle(), FPersonHandle());
	return V;
}

// 问大家怎么办：负责人提呈册的建议，反对的人里品最高的提另一种
static void TalkAskAll(FXWWorld& World, FDialogue& D)
{
	KingLine(World, D, TEXT("AskAll"), FPersonHandle(), INDEX_NONE);
	if (const FTalkKindDef* SegKind = FindKind(D.Kind); SegKind && !SegKind->Segment.IsNone() && !CanDecide(World, D)) { XWOracles::OnSegmentDone(World, SegKind->Segment); }   // 还不能定的场问过大家就算（神谕「密室小议」）
	const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
	if (!Case) { FollowUp(World, D, FPersonHandle(), FPersonHandle()); return; }
	auto Propose = [&](FPersonHandle Who, FName Action)
	{
		FLineDraft L;
		L.Speaker = Who;
		L.Act = TEXT("Propose");
		L.Proposal = Action;
		if (const FTalkSeat* S = D.FindSeat(Who)) { L.Stance = S->Stance; }
		L.SaidKey = TEXT("Talk.Propose.Said");
		L.InnerKey = TEXT("Talk.Propose.Inner");
		L.Args.Add(KeyArg(TEXT("Action"), FName(*FString::Printf(TEXT("Case.Suggest.%s"), *Action.ToString()))));
		AddLine(World, D, MoveTemp(L));
	};
	const FName Suggest = Case->Suggest.IsNone() ? XWCases::SuggestFor(World, *Case) : Case->Suggest;
	const FTalkSeat* OwnerSeat = Case->Owner.IsSet() ? D.FindSeat(Case->Owner) : nullptr;
	if (OwnerSeat && !OwnerSeat->bMuted && !Suggest.IsNone()) { Propose(Case->Owner, Suggest); }
	FPersonHandle Opp;
	int32 OppGrade = MAX_int32;
	for (const FTalkSeat& S : D.Seats)
	{
		if (S.bMuted || S.Stance != ETalkStance::Oppose || !World.GetEntities().FindPerson(S.Person)) { continue; }
		const int32 G = BestGrade(World, S.Person);
		if (G < OppGrade) { OppGrade = G; Opp = S.Person; }
	}
	if (Opp.IsSet())
	{
		TArray<FName> Candidates;   // 和大模型改挑（Repropose）用同一份候选
		GetProposalCandidates(World, D.Id, Opp, Candidates);
		for (FName Option : Candidates)
		{
			if (Option == Suggest) { continue; }
			Propose(Opp, Option);
			break;
		}
	}
}

FCommandResult CheckTalk(const FXWWorld& World, const FXWCommand& C)
{
	if (C.Issuer != World.GetProtagonist()) { return Result(false, TEXT("NotYog"), TEXT("Command.TalkNotYog")); }
	const FName Act = C.Id;
	if (Act == TEXT("Open")) { return CheckTalkOpen(World, C); }
	const FDialogue* D = Find(World, C.Slot);
	if (!D || !D->bOpen || D->Host != C.Issuer) { return Result(false, TEXT("NoDialogue"), TEXT("Command.DialogueNone")); }
	auto NeedLine = [&]() { return D->Lines.IsValidIndex(C.Quote); };
	auto GuestLine = [&]() { return NeedLine() && D->IsHere(D->Lines[C.Quote].Speaker); };
	if (Act == TEXT("Face"))
	{
		if (D->bPokerFace) { return Result(false, TEXT("PokerFace"), TEXT("Command.TalkPokerFace")); }
		if (!FindFace(C.Ids.Num() > 0 ? C.Ids[0] : NAME_None)) { return Result(false, TEXT("BadFace"), TEXT("Command.TalkBadFace")); }
		if (!GuestLine()) { return Result(false, TEXT("BadLine"), TEXT("Command.TalkBadLine")); }
		return Ok();
	}
	if (Act == TEXT("Mute") || Act == TEXT("Dismiss"))
	{
		return D->IsHere(C.Target) ? Ok() : Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere"));
	}
	if (Act == TEXT("Invite"))
	{
		const FTalkKindDef* K = FindKind(D->Kind);
		const FPerson* X = World.GetEntities().FindPerson(C.Target);
		const FPerson* Host = World.GetEntities().FindPerson(C.Issuer);
		if (!X || !Host || X->Civilization != Host->Civilization || C.Target == C.Issuer || D->IsHere(C.Target)) { return Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere")); }
		if (K && D->Seats.Num() >= K->Seats) { return Result(false, TEXT("Full"), TEXT("Command.TalkFull")); }
		return Ok();
	}
	if (Act == TEXT("Notice") || Act == TEXT("PokerFace") || Act == TEXT("Next") || Act == TEXT("AskAll")) { return Ok(); }
	if (Act == TEXT("Amend"))   // 改旨：召回在场的人手上的敕令差事（召见、小空间；敕令那一半由指令层查）
	{
		if (D->Kind != TEXT("Summons") && D->Kind != TEXT("Space")) { return Result(false, TEXT("BadKind"), TEXT("Command.TalkBadKind")); }
		return D->IsHere(C.Target) ? Ok() : Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere"));
	}
	if (Act == TEXT("File"))
	{
		const FDocument* Doc = XWDocs::Find(World, C.Doc);
		return Doc && KingHasSeen(*Doc, C.Issuer) ? Ok() : Result(false, TEXT("NotSeen"), TEXT("Command.TalkNotSeen"));
	}
	if (Act == TEXT("Save")) { return GuestLine() ? Ok() : Result(false, TEXT("BadLine"), TEXT("Command.TalkBadLine")); }
	if (Act == TEXT("Show"))
	{
		if (!GuestLine()) { return Result(false, TEXT("BadLine"), TEXT("Command.TalkBadLine")); }
		if (!D->Files.ContainsByPredicate([&C](const FTalkFile& F) { return F.Document == C.Doc; })) { return Result(false, TEXT("NoFile"), TEXT("Command.TalkNoFile")); }
		return Ok();
	}
	if (Act == TEXT("Decide"))
	{
		FName Why;
		if (!CanDecide(World, *D, &Why)) { return Result(false, TEXT("CannotDecide"), *Why.ToString()); }
		FString CaseWhy;
		if (!XWCases::CanHandle(World, CivOfHost(World, *D), D->Case, C.Ids.Num() > 0 ? C.Ids[0] : NAME_None, &CaseWhy)) { FCommandResult R; R.bOk = false; R.Code = TEXT("CannotHandleCase"); R.Text = CaseWhy; return R; }
		return Ok();
	}
	if (Act == TEXT("Repropose"))   // 给方案：大模型以提办法的人的身份改挑一种、写理由与心声
	{
		if (C.Source != ECommandSource::Model) { return Result(false, TEXT("ModelOnly"), TEXT("Command.TalkModelOnly")); }
		if (!NeedLine()) { return Result(false, TEXT("BadLine"), TEXT("Command.TalkBadLine")); }
		const FDialogueLine& L = D->Lines[C.Quote];
		if (L.Act != TEXT("Propose")) { return Result(false, TEXT("NotProposal"), TEXT("Command.TalkNotProposal")); }
		const FTalkSeat* Seat = D->FindSeat(L.Speaker);
		if (!Seat || !World.GetEntities().FindPerson(L.Speaker)) { return Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere")); }
		if (Seat->bMuted) { return Result(false, TEXT("Muted"), TEXT("Command.TalkMuted")); }
		const FDocument* Doc = XWDocs::Find(World, L.Document);
		if (!Doc || Doc->Said.Source != EWordingSource::Template) { return Result(false, TEXT("Reproposed"), TEXT("Command.TalkReproposed")); }   // 一句只改一次
		TArray<FName> Candidates;
		GetProposalCandidates(World, D->Id, L.Speaker, Candidates);
		if (C.Ids.Num() == 0 || !Candidates.Contains(C.Ids[0])) { return Result(false, TEXT("BadProposal"), TEXT("Command.TalkBadProposal")); }
		FString Said, Inner;
		if (!C.Reason.Split(TEXT("\n---\n"), &Said, &Inner)) { Said = C.Reason; }
		if (Said.TrimStartAndEnd().IsEmpty() || Inner.TrimStartAndEnd().IsEmpty()) { return Result(false, TEXT("NoWords"), TEXT("Command.TalkNoWords")); }   // 两层话都要有：改了办法，模板句就对不上了
		return Ok();
	}
	return Result(false, TEXT("BadTalk"), TEXT("Command.TalkBadAct"));
}

FCommandResult Talk(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckTalk(World, C);
	if (!R.bOk) { return R; }
	const FName Act = C.Id;
	if (Act == TEXT("Open"))
	{
		const FName Kind = C.Ids[0];
		TArray<FPersonHandle> People;
		const FPerson* Host = World.GetEntities().FindPerson(C.Issuer);
		const FTalkKindDef* K = FindKind(Kind);
		if (Kind == TEXT("Council")) { GetCouncilMembers(World, Host->Civilization, C.Slot, K->Seats, People); }
		else { People = C.People; }
		FDialogue& D = OpenSession(World, C.Issuer, Kind, C.Slot, People);
		const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr;
		FollowUp(World, D, Case ? Case->Owner : FPersonHandle(), FPersonHandle());   // 负责人先说
		R.Text = FString::FromInt(D.Id);
		return R;
	}
	if (Act == TEXT("Decide")) { return R; }   // 指令层处理案后调 MarkDecided
	FDialogue& D = *FindMutable(World, C.Slot);
	if (Act == TEXT("Face"))
	{
		TalkFace(World, C, D);
		return R;
	}
	if (Act == TEXT("Mute"))
	{
		FindSeatMutable(D, C.Target)->bMuted = true;
		KingLine(World, D, TEXT("Mute"), C.Target, INDEX_NONE);
		return R;
	}
	if (Act == TEXT("Dismiss"))
	{
		KingLine(World, D, TEXT("Dismiss"), C.Target, INDEX_NONE);
		D.Seats.RemoveAll([&C](const FTalkSeat& S) { return S.Person == C.Target; });
		return R;
	}
	if (Act == TEXT("Invite"))
	{
		FTalkSeat& S = D.Seats.AddDefaulted_GetRef();
		S.Person = C.Target;
		S.Stance = GetStance(World, D, C.Target);
		KingLine(World, D, TEXT("Invite"), C.Target, INDEX_NONE);
		FollowUp(World, D, C.Target, FPersonHandle());   // 上殿的人先说
		return R;
	}
	if (Act == TEXT("Notice"))
	{
		D.Notice = C.Reason;
		KingLine(World, D, TEXT("Notice"), FPersonHandle(), INDEX_NONE, C.Reason);
		return R;
	}
	if (Act == TEXT("PokerFace")) { D.bPokerFace = C.bFlag; return R; }
	if (Act == TEXT("File")) { AddFile(D, C.Doc, ETalkTrust::Unverified); return R; }
	if (Act == TEXT("Save")) { AddFile(D, D.Lines[C.Quote].Document, ETalkTrust::Verified); return R; }   // 「某人亲口说过」
	if (Act == TEXT("Show"))
	{
		const ETalkVerdict V = TalkShow(World, C, D);
		R.Text = GetTalkVerdictId(V);
		return R;
	}
	if (Act == TEXT("AskAll"))   // 问大家怎么办：负责人提呈册的建议，反对的人里品最高的提另一种
	{
		TalkAskAll(World, D);
		return R;
	}
	if (Act == TEXT("Repropose"))   // 给方案：改那一句提的办法，写进模型的两层话；不另起一句、不排人接着说
	{
		FDialogueLine& L = D.Lines[C.Quote];
		L.Proposal = C.Ids[0];
		FString Said, Inner;
		if (!C.Reason.Split(TEXT("\n---\n"), &Said, &Inner)) { Said = C.Reason; }
		XWDocs::SetModelText(World, L.Document, false, Said.TrimStartAndEnd());   // 检查已保证两层都不空
		XWDocs::SetModelText(World, L.Document, true, Inner.TrimStartAndEnd());
		return R;
	}
	if (Act == TEXT("Next"))   // 下一场：不定就关，这卷留着，上奏的人失望
	{
		if (const FDocCase* Case = D.Case != INDEX_NONE ? XWDocs::FindCase(World, D.Case) : nullptr; Case && Case->IsOpen())
		{
			TArray<FPersonHandle> Authors;
			for (int32 MemoId : Case->Memorials) { if (const FMemorial* M = XWMemorials::Find(World, MemoId)) { Authors.AddUnique(M->Author); } }
			for (FPersonHandle A : Authors) { Writeback(World, D, TEXT("Shelved"), A); }
		}
		D.bOpen = false;
		return R;
	}
	if (Act == TEXT("Amend")) { KingLine(World, D, TEXT("Amend"), C.Target, INDEX_NONE); return R; }   // 敕令「召回」由指令层先办
	return R;
}

void MarkDecided(FXWWorld& World, int32 Dialogue, FName Action)
{
	FDialogue* D = FindMutable(World, Dialogue);
	if (!D) { return; }
	// 采纳了谁的办法：他 → 王信任；提了别的办法的人 → 他厌恶
	TArray<FPersonHandle> Adopted, Others;
	for (const FDialogueLine& L : D->Lines)
	{
		if (L.Act != TEXT("Propose") || !L.Speaker.IsSet()) { continue; }
		(L.Proposal == Action ? Adopted : Others).AddUnique(L.Speaker);
	}
	for (FPersonHandle P : Adopted)
	{
		Writeback(World, *D, TEXT("Adopted"), P, FPersonHandle(), true);
		for (FPersonHandle O : Others) { if (O != P) { Writeback(World, *D, TEXT("AdoptedRival"), O, P, true); } }
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Dialogue] dialogue %d decided %s: adopted %d, other proposers %d"), Dialogue, *Action.ToString(), Adopted.Num(), Others.Num());   // 采纳了几位的办法（写回）、提了别的办法的几位
	D->bOpen = false;
	if (const FTalkKindDef* SegKind = FindKind(D->Kind); SegKind && !SegKind->Segment.IsNone()) { XWOracles::OnSegmentDone(World, SegKind->Segment); }   // 在这一段定下来了（神谕「议事会上裁决」）
}

void TickTurn(FXWWorld& World)
{
	for (FDialogue& D : World.Dialogues.List)
	{
		if (!D.bOpen) { continue; }
		if (D.Waiting.IsSet() && World.GetEntities().FindPerson(D.Waiting)) { Answer(World, D, D.Waiting, D.WaitingIntent, D.RuleTier, FString(), FString(), FPersonHandle(), false); }   // 还在等：照规则那一档
		D.bOpen = false;
	}
	const int32 Keep = FMath::Max(1, DP().KeepClosed);   // 关了的只留最近几场（文书还在文书里）
	int32 Closed = 0;
	for (int32 I = World.Dialogues.List.Num() - 1; I >= 0; --I)
	{
		if (World.Dialogues.List[I].bOpen) { continue; }
		if (++Closed > Keep) { World.Dialogues.List.RemoveAt(I); }
	}
}

} // namespace XWDialogue
