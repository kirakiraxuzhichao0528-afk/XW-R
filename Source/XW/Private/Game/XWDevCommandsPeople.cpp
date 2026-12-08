// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 朝廷与对话、年报、指令与观察、规则 AI、外交令、怪物、人物、听令、亲族与家族、移动、落叶
#include "Game/XWDevCommands.h"
#include "World/Memorials.h"

namespace
{
	/** 城里这条楼线那一格（Arg 写线 Id，或这条线上任一栋楼的 Id） */
	FDistrictHandle FindDistrictOf(const FXWWorld& World, FCityHandle City, const FString& Arg)
	{
		const FBuildingDef* Def = XWBuilding::Find(FName(*Arg));
		const FDistrictHandle H = World.GetDistricts().FindLine(City, Def ? Def->Line : FName(*Arg));
		if (!H.IsSet()) { XW_DEV_LOG(TEXT("No building line here: %s"), *Arg); }
		return H;
	}

	// --- XW.Court / XW.Report（用开发命令看和操作临世、年报）---------------
	FCommandResult IssueAsHero(FXWWorld& World, FXWCommand C)
	{
		C.Issuer = World.GetProtagonist();
		C.Source = ECommandSource::Dev;
		return XWCommand::Issue(World, C);
	}

	void CourtCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FString Sub = Args.Num() > 0 ? Args[0].ToLower() : FString();
		if (Sub == TEXT("open")) { XWCourtDay::Open(World); }
		else if (Sub == TEXT("next"))   // 走指令层（进指令日志）
		{
			FXWCommand C; C.Verb = ECommandVerb::CourtNext;
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("CourtNext: %s %s"), *R.Code, *R.Text);
		}
		else if (Sub == TEXT("goto") && Args.Num() > 1)
		{
			FXWCommand C; C.Verb = ECommandVerb::CourtGoTo; C.Id = FName(*Args[1]);
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("CourtGoTo %s: %s %s"), *Args[1], *R.Code, *R.Text);
		}
		else if (Sub == TEXT("end"))
		{
			XW_DEV_LOG(TEXT("unhandled cases: %d"), XWCourtDay::CountUnhandled(World));
			FXWCommand C; C.Verb = ECommandVerb::EndCourt;
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("EndCourt: %s %s"), *R.Code, *R.Text);
		}
		else if (Sub == TEXT("handle") && Args.Num() > 2)
		{
			FXWCommand C; C.Verb = ECommandVerb::HandleCase; C.Slot = FCString::Atoi(*Args[1]); C.Id = FName(*Args[2]);
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("HandleCase: %s %s"), *R.Code, *R.Text);
		}
		else if (Sub == TEXT("swap"))
		{
			FXWCommand C; C.Verb = ECommandVerb::SwapOracle;
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("SwapOracle: %s %s"), *R.Code, *R.Text);
		}
		else if (Sub == TEXT("card") && Args.Num() > 2)   // 把这次的牌换成指定的（同场景 OracleCard；截图、核对用）：XW.Court card Tower Wands Cups
		{
			if (!XWOracles::GetCurrentCard(World)) { XW_DEV_LOG(TEXT("no oracle card")); return; }
			FOracleCard& Card = World.Oracles.Cards.Last();
			Card.Arcana = FName(*Args[1]);
			Card.Suits.Reset();
			for (int32 I = 2; I < Args.Num(); ++I) { Card.Suits.Add(FName(*Args[I])); }
		}
		else if (Sub == TEXT("power") && Args.Num() > 1)   // 当作主角用了这种权能（只走神谕消卡那一路：对得上 Power: 的项就完成、当场发恩赐）
		{
			XWOracles::OnPowerUsed(World, FName(*Args[1]));
		}
		else if (!Sub.IsEmpty()) { XW_DEV_LOG(TEXT("Usage: XW.Court [open|next|goto <Seg.Id>|end|handle <thread> <Act.Id>|swap|card <Arcana> <Suit>...|power <Power>]")); return; }

		const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(World);
		XW_DEV_LOG(TEXT("court %d, in court: %s, segment: %s, edicts %d, summons %d, unhandled %d"), World.Court.CourtNo, XWCourtDay::IsInCourt(World) ? TEXT("yes") : TEXT("no"),
			Seg ? *Seg->Id.ToString() : TEXT("-"), World.Court.EdictsUsed, World.Court.SummonsUsed, XWCourtDay::CountUnhandled(World));
		if (const FOracleCard* Card = XWOracles::GetCurrentCard(World))
		{
			TArray<const FOracleItemDef*> Items;
			XWOracles::GetCardItems(World, *Card, Items);
			FString List;
			for (const FOracleItemDef* I : Items) { List += (List.IsEmpty() ? TEXT("") : TEXT(", ")) + I->Id.ToString(); }
			XW_DEV_LOG(TEXT("  card %s (%s%s, settles at court %d): %s"), *Card->Arcana.ToString(), Card->Status == EOracleCardStatus::Done ? TEXT("done") : TEXT("not done"),
				Card->bSwapped ? TEXT(", swapped") : TEXT(""), Card->Court + 1, *List);
		}
		TArray<const FDocCase*> Book;
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		XWCases::GetBook(World, Civ, Book);
		for (const FDocCase* C : Book)
		{
			XW_DEV_LOG(TEXT("  case %d %s%s memorials %d owner %s suggest %s"), C->Thread, *C->Kind.ToString(), C->bSudden ? TEXT(" (sudden)") : TEXT(""), C->Memorials.Num(),
				C->Owner.IsSet() ? *XWNetwork::GetNodeName(World, FNetNode::Of(C->Owner)) : TEXT("-"), *XWCases::SuggestFor(World, *C).ToString());
			for (int32 Id : C->Memorials)   // 一卷里每一本：事由、状态、带的提议、能不能「改」（查修改后批准用）
			{
				const FMemorial* M = XWMemorials::Find(World, Id);
				if (!M) { XW_DEV_LOG(TEXT("    memorial %d missing"), Id); continue; }
				FString Why;
				const bool bAmend = XWMemorials::CanRescript(World, Civ, Id, EMemorialVerdict::Amend, &Why);
				XW_DEV_LOG(TEXT("    memorial %d %s status %s case %d proposal %s bundle %d amend %s"), Id, *M->Cause.ToString(), GetMemorialStatusId(M->Status), M->Case,
					M->Proposal.IsSet() ? (M->Proposal.Id.IsNone() ? GetCommandVerbId(M->Proposal.Verb) : *M->Proposal.Id.ToString()) : TEXT("-"), M->Bundle.Num(), bAmend ? TEXT("ok") : *Why);
			}
		}
	}

	// --- XW.Talk（群聊工作台：用开发命令开场、说、摆脸色、出示、收尾）---------------
	void TalkCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Hero = World.GetProtagonist();
		const FDialogue* Open = XWDialogue::FindOpenOf(World, Hero);
		const FString Sub = Args.Num() > 0 ? Args[0].ToLower() : FString();
		auto Run = [&World](FXWCommand& C, const TCHAR* What)
		{
			const FCommandResult R = IssueAsHero(World, C);
			XW_DEV_LOG(TEXT("%s: %s %s"), What, *R.Code, *R.Text);
		};
		auto Talk = [&](const TCHAR* Act) { FXWCommand C; C.Verb = ECommandVerb::Talk; C.Id = Act; C.Slot = Open ? Open->Id : INDEX_NONE; return C; };
		if (Sub == TEXT("open") && Args.Num() > 1)   // open <Kind> [thread|-] [people...]
		{
			FXWCommand C = Talk(TEXT("Open"));
			C.Ids.Add(FName(*Args[1]));
			C.Slot = Args.Num() > 2 && Args[2] != TEXT("-") ? FCString::Atoi(*Args[2]) : INDEX_NONE;
			for (int32 I = 3; I < Args.Num(); ++I) { const FPersonHandle P = XWDev::ParsePerson(World, Args, I); if (P.IsSet()) { C.People.Add(P); } }
			Run(C, TEXT("Open"));
		}
		else if (Sub == TEXT("say") && Args.Num() > 2)   // say <person> <Intent> [quote line]
		{
			FXWCommand C; C.Verb = ECommandVerb::Speak; C.Slot = Open ? Open->Id : INDEX_NONE; C.Target = XWDev::ParsePerson(World, Args, 1); C.Id = FName(*Args[2]);
			if (Args.Num() > 3) { C.Quote = FCString::Atoi(*Args[3]); }
			Run(C, TEXT("Speak"));
		}
		else if (Sub == TEXT("face") && Args.Num() > 2) { FXWCommand C = Talk(TEXT("Face")); C.Quote = FCString::Atoi(*Args[1]); C.Ids.Add(FName(*Args[2])); Run(C, TEXT("Face")); }
		else if ((Sub == TEXT("mute") || Sub == TEXT("dismiss") || Sub == TEXT("invite") || Sub == TEXT("amend")) && Args.Num() > 1)
		{
			FXWCommand C = Talk(Sub == TEXT("mute") ? TEXT("Mute") : Sub == TEXT("dismiss") ? TEXT("Dismiss") : Sub == TEXT("amend") ? TEXT("Amend") : TEXT("Invite"));
			C.Target = XWDev::ParsePerson(World, Args, 1);
			Run(C, *C.Id.ToString());
		}
		else if (Sub == TEXT("notice") && Args.Num() > 1)
		{
			FXWCommand C = Talk(TEXT("Notice"));
			TArray<FString> Words(Args.GetData() + 1, Args.Num() - 1);
			C.Reason = FString::Join(Words, TEXT(" "));
			Run(C, TEXT("Notice"));
		}
		else if (Sub == TEXT("poker")) { FXWCommand C = Talk(TEXT("PokerFace")); C.bFlag = Args.Num() < 2 || Args[1] != TEXT("off"); Run(C, TEXT("PokerFace")); }
		else if (Sub == TEXT("file") && Args.Num() > 1) { FXWCommand C = Talk(TEXT("File")); C.Doc = FCString::Atoi(*Args[1]); Run(C, TEXT("File")); }
		else if (Sub == TEXT("save") && Args.Num() > 1) { FXWCommand C = Talk(TEXT("Save")); C.Quote = FCString::Atoi(*Args[1]); Run(C, TEXT("Save")); }
		else if (Sub == TEXT("show") && Args.Num() > 2) { FXWCommand C = Talk(TEXT("Show")); C.Quote = FCString::Atoi(*Args[1]); C.Doc = FCString::Atoi(*Args[2]); Run(C, TEXT("Show")); }
		else if (Sub == TEXT("ask")) { FXWCommand C = Talk(TEXT("AskAll")); Run(C, TEXT("AskAll")); }
		else if (Sub == TEXT("decide") && Args.Num() > 1) { FXWCommand C = Talk(TEXT("Decide")); C.Ids.Add(FName(*Args[1])); Run(C, TEXT("Decide")); }
		else if (Sub == TEXT("next")) { FXWCommand C = Talk(TEXT("Next")); Run(C, TEXT("Next")); }
		else if (!Sub.IsEmpty())
		{
			XW_DEV_LOG(TEXT("Usage: XW.Talk [open <Council|SmallCouncil|Space> <thread|-> [people...] | say <person> <Intent> [quote] | face <line> <Praise|Nod|Frown|Grim|Sneer> | mute|dismiss|invite|amend <person> | notice <text> | poker [on|off] | file <doc> | save <line> | show <line> <doc> | ask | decide <Act.Id> | next]"));
			return;
		}

		const FDialogue* D = XWDialogue::FindOpenOf(World, Hero);
		if (!D) { XW_DEV_LOG(TEXT("no open session")); return; }
		XW_DEV_LOG(TEXT("session %d %s, case %d, topic lines %d, poker face %s, notice '%s'"), D->Id, *D->Kind.ToString(), D->Case, D->TopicLines, D->bPokerFace ? TEXT("on") : TEXT("off"), *D->Notice);
		FName Why;
		XW_DEV_LOG(TEXT("  can decide: %s %s"), XWDialogue::CanDecide(World, *D, &Why) ? TEXT("yes") : TEXT("no"), *Why.ToString());
		for (const FTalkSeat& S : D->Seats)
		{
			XW_DEV_LOG(TEXT("  seat %s: %s%s"), *XWNetwork::GetNodeName(World, FNetNode::Of(S.Person)), GetTalkStanceId(S.Stance), S.bMuted ? TEXT(" (muted)") : TEXT(""));
		}
		for (int32 I = 0; I < D->Lines.Num(); ++I)
		{
			const FDialogueLine& L = D->Lines[I];
			const FDocument* Doc = XWDocs::Find(World, L.Document);
			XW_DEV_LOG(TEXT("  [%d] %s (%s, %s%s%s%s): %s | %s"), I, L.Speaker.IsSet() ? *XWNetwork::GetNodeName(World, FNetNode::Of(L.Speaker)) : TEXT("-"), *L.Act.ToString(), GetTalkStanceId(L.Stance),
				L.Quote != INDEX_NONE ? *FString::Printf(TEXT(", quotes %d"), L.Quote) : TEXT(""), L.Face.IsNone() ? TEXT("") : *(TEXT(", face ") + L.Face.ToString()),
				L.Proposal.IsNone() ? TEXT("") : *(TEXT(", proposes ") + L.Proposal.ToString()),
				Doc ? *XWDocs::RenderSaid(World, *Doc) : TEXT(""), Doc ? *XWDocs::RenderInner(World, *Doc) : TEXT(""));
		}
		for (const FTalkFile& F : D->Files)
		{
			const FDocument* Doc = XWDocs::Find(World, F.Document);
			XW_DEV_LOG(TEXT("  file %d %s (%s): %s"), F.Document, Doc ? *Doc->Kind.ToString() : TEXT("-"), GetTalkTrustId(F.Trust), Doc ? *XWDocs::RenderSaid(World, *Doc) : TEXT(""));
		}
	}

	void ReportCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Turn = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : World.GetCurrentTurn() - 1;
		TArray<FYearReportLine> Lines;
		XWYearReport::Build(World, XWYogStart::FindYogCivilization(World), Turn, Lines);
		XW_DEV_LOG(TEXT("year report for turn %d: %d lines"), Turn, Lines.Num());
		for (const FYearReportLine& L : Lines) { XW_DEV_LOG(TEXT("  [%s] %s"), GetYearReportColumnId(L.Column), *L.Text); }
	}

	// --- XW.Cmd / XW.Cmd.Log（指令层）------------------------------
	void CmdCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Cmd {\"Verb\":\"Move\",\"Issuer\":\"name or index.generation\",\"Tile\":[col,row]} (fields in spec 14)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FString Json = FString::Join(Args, TEXT(" "));
		FXWCommand Command;
		FString Error;
		if (!XWCommand::FromJson(World, Json, Command, Error)) { XW_DEV_LOG(TEXT("Error: %s"), *Error); return; }
		Command.Source = ECommandSource::Dev;
		const FCommandResult Result = XWCommand::Issue(World, Command);
		XW_DEV_LOG(TEXT("%s: %s (%s)"), GetCommandVerbName(Command.Verb), *Result.Code, *Result.Text);
	}

	void ObsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs <person> (prints their observation JSON for this turn)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObservePerson(World, Who), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void ObsCityCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs.City <city> (prints this city's observation JSON, as the governor sees it)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObserveCity(World, City), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void ObsCivCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() == 0) { XW_DEV_LOG(TEXT("Usage: XW.Obs.Civ <civ> (prints this civilization's observation JSON, as the king sees it)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWDev::ParseCiv(World, Args, 0);
		if (!Civ.IsSet()) { return; }
		const FString Json = XWObserve::ToJson(World, XWObserve::ObserveCivilization(World, Civ), /*bPretty*/ true);
		TArray<FString> Lines;
		Json.ParseIntoArrayLines(Lines, false);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	void RulesStatsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		TArray<FString> Lines;
		XWRules::DescribeStats(*Mode->GetSimWorldForDev(), Lines);
		for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
	}

	/** 打印规则兜底的行为树：不带参数打全部，带名字（普通人…）只打那一棵；不需要正在跑的一局 */
	void AITreeCmd(const TArray<FString>& Args)
	{
		bool bAny = false;
		for (int32 K = 0; K < static_cast<int32>(EAITreeKind::Num); ++K)
		{
			const EAITreeKind Kind = static_cast<EAITreeKind>(K);
			if (Args.Num() > 0 && Args[0] != GetAITreeKindId(Kind)) { continue; }
			bAny = true;
			TArray<FString> Lines;
			XWAITree::Describe(Kind, Lines);
			for (const FString& Line : Lines) { XW_DEV_LOG(TEXT("%s"), *Line); }
		}
		if (!bAny) { XW_DEV_LOG(TEXT("No tree named %s"), *Args[0]); }
	}

	void CmdLogCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 N = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 10;
		const TArray<FCommandLogEntry>& Log = World.CommandLog;
		XW_DEV_LOG(TEXT("Command log has %d entries, latest %d:"), Log.Num(), FMath::Min(N, Log.Num()));
		for (int32 I = FMath::Max(0, Log.Num() - N); I < Log.Num(); ++I)
		{
			const FCommandLogEntry& E = Log[I];
			XW_DEV_LOG(TEXT("  turn %d #%d %s (%s, %s) %s: %s %s"), E.Turn, E.Seq, *E.IssuerName, GetCommandRoleName(E.Role), GetCommandSourceName(E.Source),
				GetCommandVerbName(E.Verb), *E.Result.Code, E.Result.bOk ? TEXT("") : *E.Result.Text);
		}
	}

	void DiploOrderCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		EDiploOrder Order = EDiploOrder::Num;
		if (Args.Num() < 3 || !XWData::FindEnumByName(Args[2], &GetDiploOrderId, Order))
		{
			XW_DEV_LOG(TEXT("Usage: XW.Diplo.Order <civ> <other civ> <Guard | LiftGuard | FormalWar | SurpriseWar | HolyWar | ProposePeace | AcceptPeace | RejectPeace | SendDelegation> (for Accept / Reject the other civ is the proposer)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = XWDev::ParseCiv(World, Args, 0);
		const FCivilizationHandle Target = XWDev::ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Target.IsSet()) { return; }
		const EDiploOrderResult Result = XWDiplomacy::Issue(World, By, Target, Order);
		XW_DEV_LOG(TEXT("%s: %s, now %s"), GetDiploOrderName(Order), GetDiploOrderResultName(Result), GetDiplomaticStateName(XWRelations::GetState(World, By, Target)));
	}

	void GodSkillsCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.GodSkills <person> (lists the 9 god skills and domains of their pathway by playstyle: kind, chance, wired or not)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FName Pathway = XWSequence::GetPathwayOf(World, Who);
		TArray<const FNeutralSkillDef*> Skills;
		XWSignatureSkills::GetGodSkills(Pathway, Skills);
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("%s (%s) has %d god skills:"), *Person->Name, *Pathway.ToString(), Skills.Num());
		for (const FNeutralSkillDef* S : Skills)
		{
			const FSkillEffectDef* FX = XWSkillEffects::Find(S->Id);
			const FString Wired = !FX ? FString(TEXT("no effects")) : FString(TEXT("wired"));
			XW_DEV_LOG(TEXT("  %s%s | %s | %s %s | chance %s | %s | %s"), Algo::Find(Person->SkillSlots, S->Id) ? TEXT("*") : TEXT(""), *S->Name,
				*XWSignatureSkills::GetGodSkillPlaystyle(S->Id).ToString(), GetSkillGradeName(S->Grade), GetSkillKindName(S->Kind),
				*S->Chance, *Wired, *S->Effect);
		}
	}

	// --- XW.Monster.Spawn / List --------------------------------------
	void MonsterSpawn(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Monster.Spawn <species (name or Id)> <tile> [downed]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FMonsterDef* Def = XWMonsters::Find(FName(*Args[0]));
		if (!Def) { for (const FMonsterDef& M : XWMonsters::GetAll()) { if (M.Name == Args[0]) { Def = &M; break; } } }   // 开发命令也认名字
		if (!Def)
		{
			FString Names;
			for (const FMonsterDef& D : XWMonsters::GetAll()) { Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + D.Name; }
			XW_DEV_LOG(TEXT("No monster species %s (available: %s)"), *Args[0], *Names);
			return;
		}
		FPersonHandle Who;
		if (Args[1].StartsWith(TEXT("near:")))   // 生在这个人旁边的空格
		{
			const FString Name = Args[1].RightChop(5);   // 去掉「near:」
			FPersonHandle Near;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& Q) { if (!Near.IsSet() && Q.Name == Name && Q.IsOnMap()) { Near = H; } });
			const FPerson* NearP = World.GetEntities().FindPerson(Near);
			if (!NearP) { XW_DEV_LOG(TEXT("%s is not on the map"), *Name); return; }
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(NearP->TileIndex, Around);
			for (int32 T : Around) { if (!Who.IsSet()) { Who = XWMonsters::Spawn(World, Def->Id, T); } }
		}
		else { Who = XWMonsters::Spawn(World, Def->Id, FCString::Atoi(*Args[1])); }
		FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { XW_DEV_LOG(TEXT("nothing spawned (tile blocked, occupied, or a city center)")); return; }
		if (Args.Num() >= 3 && Args[2] == TEXT("downed")) { XWCombat::ApplyDamage(*P, 99999.0f, World.CombatParams); }   // 生出来就倒下
		const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Def->Skill);
		XW_DEV_LOG(TEXT("%s appeared at tile %d | tier %d range %d | blood %.0f | skill %s"), *P->Name, P->TileIndex, Def->Tier,
			Def->Range, P->GetHeldDivinity(), Skill ? *Skill->Name : TEXT("none"));
		Mode->RefreshViewForDev();
	}

	void MonsterList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		int32 Count = 0;
		const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsMonster()) { continue; }
			++Count;
			const bool bEngaged = P->LastEngagedTurn != INDEX_NONE && World.GetCurrentTurn() - P->LastEngagedTurn < Window;
			XW_DEV_LOG(TEXT("  %s tile %d | blood %.1f / %.0f | %d attacks | %s%s"), *P->Name, P->TileIndex, P->GetHeldDivinity(), P->MonsterMaxBlood,
				P->AttacksLeft, bEngaged ? TEXT("engaged") : TEXT("disengaged"), P->IsIncapacitated() ? TEXT(" | downed") : TEXT(""));
		}
		XW_DEV_LOG(TEXT("%d monsters"), Count);
	}

	// --- XW.Specialist -----------------------------------------------------------
	void Specialist(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Specialist <city> <building line or building> [person] (without a person, picks a citizen who does not work in a building yet)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();

		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FDistrictHandle District = FindDistrictOf(World, CityHandle, Args[1]);
		if (!District.IsSet()) { return; }

		FPersonHandle Who;
		if (Args.Num() > 2)
		{
			Who = XWDev::ParsePerson(World, Args, 2);
		}
		else
		{
			for (FPersonHandle Citizen : City->Citizens)
			{
				if (!World.GetDistricts().GetSpecialistDistrict(Citizen).IsSet()) { Who = Citizen; break; }
			}
		}
		if (!Who.IsSet()) { XW_DEV_LOG(TEXT("No citizen available")); return; }
		if (World.GetCities().GetCityOf(Who) != CityHandle) { XW_DEV_LOG(TEXT("This person is not a citizen of %s"), *City->Name); return; }

		const bool bOk = World.GetDistricts().AssignSpecialist(District, Who, World.GetEntities());
		if (bOk) { XWCityYields::UnassignCitizen(CityHandle, Who, World.GetCities()); }   // 进建筑工作就不耕地
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		XW_DEV_LOG(TEXT("%s works at %s: %s (%d free slots left)"), Person ? *Person->Name : TEXT("?"),
			*Args[1], bOk ? TEXT("done") : TEXT("failed (slots full?)"),
			World.GetDistricts().GetFreeSpecialistSlots(District));
	}

	// --- XW.Person.List / Hurt / Place --------------------------------------------
	void PersonList(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle CivHandle = XWDev::ParseCiv(World, Args, 0);
		if (!CivHandle.IsSet()) { return; }

		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (int32 Index = 0; Index < People.Num(); ++Index)
		{
			const FPerson* P = World.GetEntities().FindPerson(People[Index]);
			if (!P || P->Civilization != CivHandle) { continue; }
			const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(People[Index]));
			const FNeutralSkillDef* Slot1 = XWNeutralSkills::FindAny(P->SkillSlots[0]);
			FString Attrs;
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
			{
				const float Base = P->Attributes.Get(static_cast<EAttribute>(A)), Gear = P->EquipBonus[A];
				Attrs += Gear != 0.0f ? FString::Printf(TEXT("%s %.1f%+.1f "), GetAttributeName(static_cast<EAttribute>(A)), Base, Gear)
					: FString::Printf(TEXT("%s %.1f "), GetAttributeName(static_cast<EAttribute>(A)), Base);
			}
			FString Gear;
			for (int32 S = 0; S < FPerson::EquipSlotCount; ++S)
			{
				Gear += FString::Printf(TEXT("%s %s "), GetEquipSlotName(static_cast<EEquipSlot>(S)),
					P->EquipSlots[S].IsSet() ? *XWItems::Describe(World, P->EquipSlots[S]) : TEXT("empty"));
			}
			const int32 Turn = World.GetCurrentTurn();
			FString Fight = FString::Printf(TEXT("%d attacks | resist %.2f preach %.1f"), P->AttacksLeft,
				XWMissionary::GetFaithResist(World, People[Index], FGodHandle()), XWMissionary::GetPreach(World, People[Index]));   // 传教：对外神的抵御、传教力
			if (const FCity* Preaching = World.GetCities().Find(P->PreachCity))
			{
				Fight += FString::Printf(TEXT(" | preaching to %s %d/%d turns"), *Preaching->Name, P->PreachTurns, XWMissionary::GetMissionTurns(World, People[Index]));
			}
			if (P->IsIncapacitated() && P->DownedTurn != INDEX_NONE)
			{
				const int32 Left = World.CombatParams.DownedDeathTurns - (Turn - P->DownedTurn);
				Fight += Left > 0 ? FString::Printf(TEXT(" | downed turn %d, %d turns left"), Turn - P->DownedTurn, Left)
					: FString::Printf(TEXT(" | downed turn %d, dies at the end of this turn"), Turn - P->DownedTurn);
			}
			else if (P->IsOnMap() && P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < World.CombatParams.DisengageTurns)
			{
				Fight += FString::Printf(TEXT(" | engaged (last fight turn %d)"), P->LastEngagedTurn);
			}
			// 身上的术式状态：标签（剩余回合）
			FString States;
			for (const FEffectInstance& E : World.Effects.GetAll())
			{
				if (E.Owner != People[Index] || E.Tags.Num() == 0) { continue; }
				const FString Tag = E.Tags[0].ToString();
				States += (States.IsEmpty() ? TEXT("") : TEXT(", ")) + (E.Category == EEffectCategory::AttributeModifier ? FString::Printf(TEXT("%s%+.1f"), *Tag, E.Magnitude) : Tag)
					+ (E.RemainingRounds > 0 ? FString::Printf(TEXT("(%d)"), E.RemainingRounds) : TEXT(""));
			}
			if (!States.IsEmpty()) { Fight += TEXT(" | statuses ") + States; }
			XW_DEV_LOG(TEXT("  #%d %s | %s | divinity %.0f wounded %.0f%s | %s | range %d | %s | %s | slot 1 %s"), Index, *P->Name,
				P->IsOnMap() ? *FString::Printf(TEXT("map tile %d"), P->TileIndex)
					: *FString::Printf(TEXT("in city (%s)"), Home ? *Home->Name : TEXT("?")),
				P->GetHeldDivinity(), P->WoundedTroops, P->IsIncapacitated() ? TEXT(" (badly hurt)") : TEXT(""),
				*Attrs, XWEquip::GetWeaponRange(World, People[Index]), *Gear, *Fight,
				Slot1 ? *Slot1->Name : (P->SkillSlots[0].IsNone() ? TEXT("empty") : *P->SkillSlots[0].ToString()));
		}
	}

	/** 直接让一个人死（走 KillPerson：编年史、死亡通知、特质归杀死者都照常；核对人际用） */
	void PersonKill(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Person.Kill <person> [slayer person | -] [cause, e.g. Sacrifice]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FPersonHandle Slayer = Args.Num() >= 2 && Args[1] != TEXT("-") ? XWDev::ParsePerson(World, Args, 1) : FPersonHandle();
		const FName Cause = Args.Num() >= 3 ? FName(*Args[2]) : NAME_None;
		XW_DEV_LOG(TEXT("Kill: %s"), World.KillPerson(Who, Slayer, Cause) ? TEXT("dead") : TEXT("not killed (protagonist returned, or already gone)"));
	}

	/** 听令：这个人对这种指令听不听（只读诊断，不下令） */
	void ObeyCheck(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Check <person> <command verb Id, e.g. Attack>")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		ECommandVerb Verb;
		if (!Who.IsSet() || !XWData::FindEnumByName(Args[1], &GetCommandVerbId, Verb)) { XW_DEV_LOG(TEXT("Unknown person or verb")); return; }
		const FObedienceVerdict V = XWObedience::Judge(World, Who, Verb);
		static const TCHAR* Answers[] = { TEXT("Obey"), TEXT("Bargain"), TEXT("Delay"), TEXT("Refuse") };
		XW_DEV_LOG(TEXT("Obey %s %s: %s | score %.1f (danger %.0f) | reason %s | %s"), *World.GetEntities().FindPerson(Who)->Name, *Args[1],
			Answers[static_cast<int32>(V.Answer)], V.Score, V.Danger, *V.Reason.ToString(), *V.Text);
	}

	/** 听令：以玩家身份给他下「前往」（会走听令的判定）；讨价还价的话打出条件 */
	void ObeyOrder(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Order <person> <tile | near> (GoTo as the player)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::GoTo;
		C.Issuer = Who;
		C.Tile = FCString::Atoi(*Args[1]);
		if (Args[1] == TEXT("near") && P->IsOnMap())   // 身边能站的一格
		{
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(P->TileIndex, Around);
			for (int32 T : Around) { if (XWMovement::CanStandAt(World, Who, T)) { C.Tile = T; break; } }
		}
		const FCommandResult R = Mode->IssuePlayerCommand(C, P->Civilization);
		XW_DEV_LOG(TEXT("Obey order %s GoTo %d: %s | %s"), *P->Name, C.Tile, *R.Code, *R.Text);
	}

	/** 听令：以玩家身份答复他开的条件 */
	void ObeyAnswer(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Obey.Answer <person> <yes|no>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::AnswerBargain;
		C.Target = Who;
		C.bFlag = Args[1] == TEXT("yes");
		const FCommandResult R = Mode->IssuePlayerCommand(C, P->Civilization);
		XW_DEV_LOG(TEXT("Obey answer %s %s: %s | %s"), *P->Name, *Args[1], *R.Code, *R.Text);
	}

	/** 亲属：父母、配偶、前配偶、亡配偶、子女、兄弟姐妹、祖父母、孙辈 */
	void KinShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Show <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return; }
		auto Name = [&World](FPersonHandle H) { return H.IsSet() ? XWNetwork::GetNodeName(World, FNetNode::Of(H)) : FString(TEXT("-")); };
		auto Names = [&Name](const TArray<FPersonHandle>& List) { TArray<FString> Out; for (FPersonHandle H : List) { Out.Add(Name(H)); } return Out.Num() > 0 ? FString::Join(Out, TEXT(", ")) : FString(TEXT("-")); };
		TArray<FPersonHandle> Kids, Sibs, FullSibs, Grand, GrandKids, Ex, Late;
		XWKin::GetChildren(World, Who, Kids);
		XWKin::GetSiblings(World, Who, Sibs);
		XWKin::GetSiblings(World, Who, FullSibs, true);
		XWKin::GetGrandparents(World, Who, Grand);
		XWKin::GetGrandchildren(World, Who, GrandKids);
		XWKin::GetExSpouses(World, Who, Ex);
		XWKin::GetLateSpouses(World, Who, Late);
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Who);
		XW_DEV_LOG(TEXT("Kin of %s: father %s | mother %s | spouse %s%s | ex %s | late %s | children %s | siblings %s (full %s) | grandparents %s | grandchildren %s"),
			*P->Name, *Name(XWKin::GetFather(World, Who)), *Name(XWKin::GetMother(World, Who)), *Name(Spouse), Spouse.IsSet() && XWKin::IsPoliticalMarriage(World, Who, Spouse) ? TEXT(" (political)") : TEXT(""),
			*Names(Ex), *Names(Late), *Names(Kids), *Names(Sibs), *Names(FullSibs), *Names(Grand), *Names(GrandKids));
	}

	/** 亲属：直接让两人结婚 / 离婚（不走婚配规则，核对用） */
	void KinMarry(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Marry <person> <person | divorce> [political]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = XWDev::ParsePerson(World, Args, 0);
		if (Args[1] == TEXT("divorce")) { XW_DEV_LOG(TEXT("Divorce: %s"), XWKin::Divorce(World, A, TEXT("Dev")) ? TEXT("ok") : TEXT("no spouse")); return; }
		const FPersonHandle B = XWDev::ParsePerson(World, Args, 1);
		const bool bPolitical = Args.Num() >= 3 && Args[2] == TEXT("political");
		XW_DEV_LOG(TEXT("Marry: %s | close kin %s"), XWKin::Marry(World, A, B, bPolitical, TEXT("Dev")) ? TEXT("ok") : TEXT("refused (someone is married, same person or gone)"), XWKin::IsCloseKin(World, A, B) ? TEXT("yes") : TEXT("no"));
	}

	/** 家族组织：他在哪个家族、始祖、族长、成员 */
	void FamilyShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Family.Show <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FNetNode Family = XWFamily::GetFamily(World, Who);
		const FNetOrganization* Org = XWNetwork::FindOrganization(World, Family);
		if (!Org) { XW_DEV_LOG(TEXT("%s has no family (line parent %s)"), *XWNetwork::GetNodeName(World, FNetNode::Of(Who)), *XWNetwork::GetNodeName(World, FNetNode::Of(XWFamily::GetLineParent(World, Who)))); return; }
		TArray<FPersonHandle> Members;
		XWFamily::GetFamilyMembers(World, Family, Members);
		TArray<FString> Names;
		for (FPersonHandle H : Members) { Names.Add(XWNetwork::GetNodeName(World, FNetNode::Of(H)) + (World.GetEntities().FindPerson(H) ? TEXT("") : TEXT("(dead)"))); }
		const FPersonHandle Head = XWFamily::GetFamilyHead(World, Family);
		XW_DEV_LOG(TEXT("Family %s (id %d)%s | founder %s | head %s | members %s"), *Org->Name, Org->Id, Org->bEnded ? TEXT(" ended") : TEXT(""),
			*XWNetwork::GetNodeName(World, FNetNode::Of(Org->Founder)), Head.IsSet() ? *XWNetwork::GetNodeName(World, FNetNode::Of(Head)) : TEXT("-"), *FString::Join(Names, TEXT(", ")));
	}

	/** 家族组织：马上跑一次入族、开家族、补族长（不等年头） */
	void FamilyTick(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		XWFamily::TickFamilies(World);
		XW_DEV_LOG(TEXT("Families: %d organizations"), World.Network.Organizations.Num());
	}

	/** 家族：以玩家身份赐婚（走听令，按被赐婚的第一个人判；算政治联姻） */
	void KinArrange(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Arrange <person> <person>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle A = XWDev::ParsePerson(World, Args, 0), B = XWDev::ParsePerson(World, Args, 1);
		const FPerson* PA = World.GetEntities().FindPerson(A);
		if (!PA) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::ArrangeMarriage;
		C.Target = A;
		C.Actor = A;
		C.People.Add(B);
		const FCommandResult R = Mode->IssuePlayerCommand(C, PA->Civilization);
		XW_DEV_LOG(TEXT("Arrange marriage: %s | %s"), *R.Code, *R.Text);
	}

	/** 亲属：记父或母（看父母的性别：男记父亲、女记母亲；不走生育规则，核对用） */
	void KinParent(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Kin.Parent <child> <parent>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Child = XWDev::ParsePerson(World, Args, 0), Parent = XWDev::ParsePerson(World, Args, 1);
		const FPerson* PP = World.GetEntities().FindPerson(Parent);
		if (!PP) { return; }
		const bool bFather = PP->Gender == EGender::Male;
		XW_DEV_LOG(TEXT("Parent (%s): %s"), bFather ? TEXT("father") : TEXT("mother"), XWKin::SetParent(World, Child, Parent, bFather, TEXT("Dev")) ? TEXT("ok") : TEXT("refused"));
	}

	void PersonHurt(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Hurt <person> <damage> (split by the wounded / killed ratio)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		FPerson* Person = World.GetEntities().FindPerson(XWDev::ParsePerson(World, Args, 0));
		if (!Person) { return; }

		const bool bDown = XWCombat::ApplyDamage(*Person, FCString::Atof(*Args[1]), World.CombatParams);
		XW_DEV_LOG(TEXT("%s divinity %.1f, wounded pool %.1f%s"), *Person->Name, Person->GetHeldDivinity(),
			Person->WoundedTroops, bDown ? TEXT(", downed") : TEXT(""));
	}

	/** 城外的人才能在地图上动；城里的人先 XW.City.Leave */
	bool RequireOnMap(const FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person && Person->IsOnMap()) { return true; }
		XW_DEV_LOG(TEXT("%s is in a city; XW.City.Leave first"), Person ? *Person->Name : TEXT("?"));
		return false;
	}

	void PersonPlace(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Place <person> <tile> (teleport; people outside cities only)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !XWDev::RequireTurn(World, Who)) { return; }

		const int32 Tile = FCString::Atoi(*Args[1]);
		const bool bOk = XWMovement::PlacePersonAt(World, Who, Tile);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Place at tile %d: %s"), Tile, bOk ? TEXT("done") : TEXT("cannot stand there"));
	}

	void PersonMove(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Person.Move <person> <tile> (walks by movement; people outside cities only)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !RequireOnMap(World, Who) || !XWDev::RequireTurn(World, Who)) { return; }

		const bool bMoved = XWMovement::MovePersonTo(World, Who, FCString::Atoi(*Args[1]));
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("%s %s, now at tile %d, movement left %.1f"), *Person->Name,
			bMoved ? TEXT("moved") : TEXT("did not move (no path or not enough movement)"), Person->TileIndex, Person->MovementLeft);
	}

	// --- XW.City.Leave / Enter ----------------------------------------------------
	void CityLeave(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Leave <person> [tile] (leave to a tile next to the city; without a tile, the first free one)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = XWMovement::LeaveCity(World, Who, Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : INDEX_NONE);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Leave city: %s%s"), GetCityPassResultName(Result), Result == ECityPassResult::Ok ? *FString::Printf(TEXT(", at tile %d"), World.GetEntities().FindPerson(Who)->TileIndex) : TEXT(""));
	}

	void CityEnter(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Enter <person> (must stand next to a city of their own civ)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }

		const ECityPassResult Result = XWMovement::EnterCity(World, Who);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Enter city: %s"), GetCityPassResultName(Result));
	}

	// --- XW.Leaf.Give / Show / Explore（落叶之地）---------------
	void LeafGive(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Leaf.Give <city> (issues a hidden oracle without the project)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		const FItemHandle Map = XWExploration::CreateMap(World, City);
		XW_DEV_LOG(TEXT("%s"), Map.IsSet() ? TEXT("Issued a hidden oracle (see XW.Leaf.Show for the place)") : TEXT("Not issued; see the warning above"));
	}

	void LeafShow(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d fallen leaf places (dev view), last yearly drop in year %d:"), World.Exploration.Leaves.Num(), World.Exploration.LastLeafYear);
		for (int32 Index = 0; Index < World.Exploration.Leaves.Num(); ++Index)
		{
			const FLeafSite& Site = World.Exploration.Leaves[Index];
			const FItemInstance* Map = World.Items.Find(Site.Map);
			const FCity* Holder = Map && Map->Where.Place == EItemPlace::City ? World.GetCities().Find(Map->Where.City) : nullptr;
			const FPerson* Explorer = World.GetEntities().FindPerson(Site.Explorer);
			XW_DEV_LOG(TEXT("  #%d tile %d %s difficulty %d | map %s | explorer %s | bonus pieces %d tier %d"), Index, Site.Tile, *Site.Kind.ToString(), Site.Difficulty,
				!Site.Map.IsSet() ? TEXT("none yet") : Holder ? *Holder->Name : TEXT("outside"),
				Explorer ? *Explorer->Name : TEXT("nobody"), Site.BonusPieces, Site.BonusTier);
		}
	}

	void LeafExplore(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Leaf.Explore <person> [place index=0] (puts a person outside cities on that tile and starts searching; needs a map)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		if (!Who.IsSet()) { return; }
		if (!World.Exploration.Leaves.IsValidIndex(Index)) { XW_DEV_LOG(TEXT("No fallen leaf place #%d"), Index); return; }
		if (!RequireOnMap(World, Who)) { return; }
		const FLeafSite Site = World.Exploration.Leaves[Index];
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person->TileIndex != Site.Tile && !XWMovement::PlacePersonAt(World, Who, Site.Tile))
		{
			XW_DEV_LOG(TEXT("Cannot stand on tile %d"), Site.Tile);
			return;
		}
		const EExploreResult Result = XWExploration::StartLeaf(World, Who, Site.Map);
		Mode->RefreshViewForDev();
		XW_DEV_LOG(TEXT("Start searching: %s (resolves this year: entrance by intelligence, then dig; use XW.Turn.Step)"), GetExploreResultId(Result));
	}

	XW_DEV_COMMAND(GXWDevMonsterSpawn, "XW.Monster.Spawn", "Spawns a monster on a tile. Usage: XW.Monster.Spawn <species (name or Id)> <tile | near:person> [downed]", MonsterSpawn)
	XW_DEV_COMMAND(GXWDevMonsterList, "XW.Monster.List", "Lists monsters on the map (blood, battle state)", MonsterList)
	XW_DEV_COMMAND(GXWDevCourt, "XW.Court", "Court (2.0 C1): no args = state, oracle cards, case book. Usage: XW.Court [open|next|goto <Seg.Id>|end|handle <thread> <Act.Id>|swap|card <Arcana> <Suit>...|power <Power>]", CourtCmd)
	XW_DEV_COMMAND(GXWDevTalk, "XW.Talk", "Talk workbench (2.0 C1-7): no args = open session (seats, lines, files). Usage: XW.Talk [open <Kind> <thread|-> [people...]|say <person> <Intent> [quote]|face <line> <Face>|mute|dismiss|invite|amend <person>|notice <text>|poker [on|off]|file <doc>|save <line>|show <line> <doc>|ask|decide <Act.Id>|next]", TalkCmd)
	XW_DEV_COMMAND(GXWDevReport, "XW.Report", "Year report (2.0 C2): prints the report of a year (default: last turn). Usage: XW.Report [turn]", ReportCmd)
	XW_DEV_COMMAND(GXWDevCmd, "XW.Cmd", "Issues a command through the unified entry (source recorded as DevCommand). Usage: XW.Cmd <JSON>", CmdCmd)
	XW_DEV_COMMAND(GXWDevObs, "XW.Obs", "Prints a person's observation this turn (AI observation layer). Usage: XW.Obs <person>", ObsCmd)
	XW_DEV_COMMAND(GXWDevObsCity, "XW.Obs.City", "Prints a city's observation this turn (as the governor sees it). Usage: XW.Obs.City <city>", ObsCityCmd)
	XW_DEV_COMMAND(GXWDevObsCiv, "XW.Obs.Civ", "Prints a civ's observation this turn (as the king sees it). Usage: XW.Obs.Civ <civ>", ObsCivCmd)
	XW_DEV_COMMAND(GXWDevAITree, "XW.AI.Tree", "Prints the fallback rule behavior tree (trees in Content/XW/Data/AI/). Usage: XW.AI.Tree [role]", AITreeCmd)
	XW_DEV_COMMAND(GXWDevRulesStats, "XW.Rules.Stats", "Prints fallback rule stats (commands per civ, observation time)", RulesStatsCmd)
	XW_DEV_COMMAND(GXWDevCmdLog, "XW.Cmd.Log", "Shows the recent command log. Usage: XW.Cmd.Log [count, default 10]", CmdLogCmd)
	XW_DEV_COMMAND(GXWDevDiploOrder, "XW.Diplo.Order", "The king issues a diplomatic order. Usage: XW.Diplo.Order <civ> <other civ> <Guard | LiftGuard | FormalWar | SurpriseWar | HolyWar | ProposePeace | AcceptPeace | RejectPeace | SendDelegation>", DiploOrderCmd)
	XW_DEV_COMMAND(GXWDevGodSkills, "XW.GodSkills", "Lists the god skills of a person's pathway. Usage: XW.GodSkills <person>", GodSkillsCmd)
	XW_DEV_COMMAND(GXWDevSpecialist, "XW.Specialist", "Puts a citizen to work in a building. Usage: XW.Specialist <city> <building line or building> [person]", Specialist)
	XW_DEV_COMMAND(GXWDevPersonList, "XW.Person.List", "Lists a civ's people (index, position, divinity, attributes). Usage: XW.Person.List [civ]", PersonList)
	XW_DEV_COMMAND(GXWDevPersonKill, "XW.Person.Kill", "Kills a person through KillPerson (chronicle, death notice, traits to the slayer as usual). Usage: XW.Person.Kill <person> [slayer person | -] [cause, e.g. Sacrifice]", PersonKill)
	XW_DEV_COMMAND(GXWDevObeyOrder, "XW.Obey.Order", "Orders a person to GoTo a tile as the player (goes through obedience, 1e-3b). Usage: XW.Obey.Order <person> <tile>", ObeyOrder)
	XW_DEV_COMMAND(GXWDevKinShow, "XW.Kin.Show", "Kin (redo step 2a): parents, spouse, ex and late spouses, children, siblings, grandparents, grandchildren. Usage: XW.Kin.Show <person>", KinShow)
	XW_DEV_COMMAND(GXWDevKinMarry, "XW.Kin.Marry", "Kin (2a): marries two people directly, or divorces one. Usage: XW.Kin.Marry <person> <person | divorce> [political]", KinMarry)
	XW_DEV_COMMAND(GXWDevKinParent, "XW.Kin.Parent", "Kin (2a): records a parent (father if the parent is male, else mother). Usage: XW.Kin.Parent <child> <parent>", KinParent)
	XW_DEV_COMMAND(GXWDevKinArrange, "XW.Kin.Arrange", "Family (2b): arranges a marriage as the player (obedience applies to the first person; counts as political). Usage: XW.Kin.Arrange <person> <person>", KinArrange)
	XW_DEV_COMMAND(GXWDevFamilyShow, "XW.Family.Show", "Family (redo 2d): the person's family, founder, head and members. Usage: XW.Family.Show <person>", FamilyShow)
	XW_DEV_COMMAND(GXWDevFamilyTick, "XW.Family.Tick", "Family (2d): runs joining, founding (needs three generations) and head filling now. Usage: XW.Family.Tick", FamilyTick)
	XW_DEV_COMMAND(GXWDevObeyAnswer, "XW.Obey.Answer", "Answers the terms a person asked for, as the player (1e-3b). Usage: XW.Obey.Answer <person> <yes|no>", ObeyAnswer)
	XW_DEV_COMMAND(GXWDevObeyCheck, "XW.Obey.Check", "Shows whether a person would obey a command from the player (1e-3; read-only). Usage: XW.Obey.Check <person> <verb Id>", ObeyCheck)
	XW_DEV_COMMAND(GXWDevPersonHurt, "XW.Person.Hurt", "Reduces a person's divinity. Usage: XW.Person.Hurt <person> <damage>", PersonHurt)
	XW_DEV_COMMAND(GXWDevPersonPlace, "XW.Person.Place", "Teleports a person outside cities to a tile. Usage: XW.Person.Place <person> <tile>", PersonPlace)
	XW_DEV_COMMAND(GXWDevPersonMove, "XW.Person.Move", "Moves a person outside cities by movement. Usage: XW.Person.Move <person> <tile>", PersonMove)
	XW_DEV_COMMAND(GXWDevCityLeave, "XW.City.Leave", "Leaves the city to a tile next to it. Usage: XW.City.Leave <person> [tile]", CityLeave)
	XW_DEV_COMMAND(GXWDevCityEnter, "XW.City.Enter", "Enters a city (standing next to one of the person's own civ). Usage: XW.City.Enter <person>", CityEnter)
	XW_DEV_COMMAND(GXWDevLeafGive, "XW.Leaf.Give", "Issues a hidden oracle at once. Usage: XW.Leaf.Give <city>", LeafGive)
	XW_DEV_COMMAND(GXWDevLeafShow, "XW.Leaf.Show", "Lists fallen leaf places. Usage: XW.Leaf.Show", LeafShow)
	XW_DEV_COMMAND(GXWDevLeafExplore, "XW.Leaf.Explore", "Puts a person on a fallen leaf place and starts searching. Usage: XW.Leaf.Explore <person> [place index]", LeafExplore)
}
