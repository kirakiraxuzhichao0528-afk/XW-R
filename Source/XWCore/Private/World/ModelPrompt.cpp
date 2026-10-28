// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ModelPrompt.h"
#include "Entity/Personality.h"

#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "Misc/FileHelper.h"
#include "Progress/ProgressTree.h"
#include "Progress/ProgressTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/AIRules.h"
#include "World/AITactics.h"
#include "World/BattleZones.h"
#include "World/Relations.h"
#include "World/BehaviorTree.h"
#include "World/DistrictAdjacency.h"
#include "World/EquipmentTypes.h"
#include "World/Observation.h"
#include "World/ResourceTypes.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "World/ModelDesk.h"
#include "Core/XWText.h"

namespace XWModelPrompt
{

namespace
{
	// ---- 提示词数据（AI/Prompt_System.md、AI/Prompt_World.md、AI/Gods.csv） ----

	struct FPromptData
	{
		FString SystemTemplate;
		FString World;
		/** 途径 → 呓语 */
		TMap<FName, TArray<FString>> Murmurs;
		bool bLoaded = false;
	};

	FPromptData& Data() { static FPromptData D; return D; }

	/** 读一个文本文件，取 `---` 那行以下的部分（上面是给人看的说明） */
	FString ReadBody(const TCHAR* File, TArray<FString>& OutErrors)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(XWData::GetDataDir() / File))) { OutErrors.Add(FString::Printf(TEXT("%s cannot be read"), File)); return FString(); }
		Text.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
		const int32 Sep = Text.Find(TEXT("\n---\n"));
		if (Sep == INDEX_NONE) { OutErrors.Add(FString::Printf(TEXT("%s missing the \"---\" separator line (only the part below it is sent to the model)"), File)); return FString(); }
		return Text.Mid(Sep + 5).TrimStartAndEnd();
	}

	void Load(TArray<FString>& OutErrors)
	{
		FPromptData Out;
		Out.bLoaded = true;
		Out.SystemTemplate = ReadBody(TEXT("AI/Prompt_System.md"), OutErrors);
		Out.World = ReadBody(TEXT("AI/Prompt_World.md"), OutErrors);
		static const TArray<FString> Required = { TEXT("Pathway"), TEXT("Murmurs") };
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("AI/Gods.csv"), Required, T, OutErrors))
		{
			const int32 PathCol = T.FindColumn(TEXT("Pathway"));
			const int32 MurCol = T.FindColumn(TEXT("Murmurs"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				TArray<FString> Lines;
				XWData::SplitList(T.Get(Row, MurCol), Lines);
				Out.Murmurs.Add(FName(*T.Get(Row, PathCol).TrimStartAndEnd()), Lines);
			}
		}
		Data() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GTable(TEXT("AIPrompt"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const FPromptData& Get()
	{
		if (!Data().bLoaded)
		{
			TArray<FString> Errors;
			Load(Errors);
			XWData::LogErrors(TEXT("AIPrompt"), Errors);
		}
		return Data();
	}

	// ---- 局面 JSON → Markdown 摘要 ----

	bool IsScalar(const TSharedPtr<FJsonValue>& V)
	{
		return V.IsValid() && (V->Type == EJson::String || V->Type == EJson::Number || V->Type == EJson::Boolean);
	}

	FString Scalar(const TSharedPtr<FJsonValue>& V)
	{
		switch (V->Type)
		{
		case EJson::String: return V->AsString();
		case EJson::Boolean: return XWText::Str(V->AsBool() ? TEXT("Prompt.Old.Yes") : TEXT("Prompt.Old.No"));
		case EJson::Number:
		{
			const double D = V->AsNumber();
			return FMath::IsNearlyEqual(D, FMath::RoundToDouble(D)) ? FString::Printf(TEXT("%lld"), (int64)FMath::RoundToDouble(D)) : FString::Printf(TEXT("%.1f"), D);
		}
		default: return FString();
		}
	}

	bool AllScalarFields(const TSharedPtr<FJsonObject>& O)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : O->Values) { if (!IsScalar(P.Value)) { return false; } }
		return true;
	}

	FString InlineObject(const TSharedPtr<FJsonObject>& O)
	{
		TArray<FString> Parts;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : O->Values) { Parts.Add(P.Key + XWText::Str(TEXT("Prompt.Old.Colon")) + Scalar(P.Value)); }
		return FString::Join(Parts, *XWText::Str(TEXT("Prompt.Old.Semi")));
	}

	/** 对象逐字段写成缩进的列表；全是标量的小对象写成一行；`Skip` 里的字段不写（候选、格子等另外列或太长） */
	void RenderObject(const TSharedPtr<FJsonObject>& O, int32 Depth, const TSet<FString>& Skip, FString& Out)
	{
		const FString Indent = FString::ChrN(Depth * 2, TEXT(' '));
		const FString Colon = XWText::Str(TEXT("Prompt.Old.Colon"));
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : O->Values)
		{
			const TSharedPtr<FJsonValue>& V = P.Value;
			if (Skip.Contains(P.Key) || !V.IsValid() || V->Type == EJson::Null) { continue; }
			if (IsScalar(V)) { Out += Indent + TEXT("- ") + P.Key + Colon + Scalar(V) + TEXT("\n"); continue; }
			if (V->Type == EJson::Object)
			{
				const TSharedPtr<FJsonObject> Child = V->AsObject();
				if (!Child.IsValid() || Child->Values.Num() == 0) { continue; }
				if (AllScalarFields(Child)) { Out += Indent + TEXT("- ") + P.Key + Colon + InlineObject(Child) + TEXT("\n"); }
				else { Out += Indent + TEXT("- ") + P.Key + Colon + TEXT("\n"); RenderObject(Child, Depth + 1, Skip, Out); }
				continue;
			}
			if (V->Type != EJson::Array) { continue; }
			const TArray<TSharedPtr<FJsonValue>>& Arr = V->AsArray();
			if (Arr.Num() == 0) { continue; }
			bool bAllScalar = true;
			for (const TSharedPtr<FJsonValue>& E : Arr) { bAllScalar &= IsScalar(E); }
			if (bAllScalar)
			{
				TArray<FString> Items;
				for (const TSharedPtr<FJsonValue>& E : Arr) { Items.Add(Scalar(E)); }
				Out += Indent + TEXT("- ") + P.Key + Colon + FString::Join(Items, *XWText::Str(TEXT("Prompt.Desk.ListSep"))) + TEXT("\n");
				continue;
			}
			Out += Indent + TEXT("- ") + P.Key + Colon + TEXT("\n");
			for (const TSharedPtr<FJsonValue>& E : Arr)
			{
				if (IsScalar(E)) { Out += Indent + TEXT("  - ") + Scalar(E) + TEXT("\n"); continue; }
				const TSharedPtr<FJsonObject> EO = E.IsValid() && E->Type == EJson::Object ? E->AsObject() : nullptr;
				if (!EO.IsValid()) { continue; }
				if (AllScalarFields(EO)) { Out += Indent + TEXT("  - ") + InlineObject(EO) + TEXT("\n"); }
				else { Out += Indent + TEXT("  -\n"); RenderObject(EO, Depth + 2, Skip, Out); }
			}
		}
	}

	FString JsonToMarkdown(const FString& Json, const TSet<FString>& Skip)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { return XWText::Str(TEXT("Prompt.Old.Unreadable")) + TEXT("\n"); }
		FString Out;
		RenderObject(Root, 0, Skip, Out);
		return Out;
	}

	// ---- 人设 ----

	/** 人设；`Shown` 非空时同一个请求里每人的记忆只写一次（王同时是首都城主，两段都会有他） */
	FString Persona(const FXWWorld& World, FPersonHandle H, const FString& GodName, TSet<FPersonHandle>* Shown = nullptr)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return XWText::Str(TEXT("Prompt.Old.Gone")); }
		FString Out = XWText::StrF(TEXT("Prompt.Old.Persona"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(P->Name) }, { TEXT("Gender"), FText::FromString(GetGenderName(P->Gender)) },
			{ TEXT("Age"), XWText::Int(P->Age) }, { TEXT("Rank"), FText::FromString(GetSequenceRankName(P->Rank)) }, { TEXT("God"), FText::FromString(GodName) },
			{ TEXT("Personality"), FText::FromString(XWPersonality::DescribeForPrompt(P->Personality)) } });   // 性格：十六型、功能栈与两句描述（重做落地 0c）
		if (const TArray<FModelMemory>* Memory = World.ModelMemory.Find(H); Memory && Memory->Num() > 0)   // 记忆（g6c）
		{
			if (Shown && Shown->Contains(H)) { return Out + TEXT("\n") + XWText::Str(TEXT("Prompt.Old.MemorySeeAbove")); }
			if (Shown) { Shown->Add(H); }
			Out += TEXT("\n") + XWText::Str(TEXT("Prompt.Old.MemoryHeader"));
			for (const FModelMemory& M : *Memory)
			{
				Out += TEXT("\n") + XWText::StrF(TEXT("Prompt.Old.MemoryLine"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(M.Turn) },
					{ TEXT("Did"), FText::FromString(M.Did) }, { TEXT("Reason"), FText::FromString(M.Reason) }, { TEXT("Monologue"), FText::FromString(M.Monologue) } });
			}
		}
		return Out;
	}

	FString CivName(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C ? C->Name : TEXT("?");
	}

	/** 称呼：「领头·人名」这类，同名的第二个起加序号 */
	FString WhoLabel(const TCHAR* Key, const FString& Name, int32 Count)
	{
		const FString Label = XWText::StrF(Key, FFormatNamedArguments{ { TEXT("Name"), FText::FromString(Name) } });
		return Count == 1 ? Label : XWText::StrF(TEXT("Prompt.Old.WhoNumbered"), FFormatNamedArguments{ { TEXT("Label"), FText::FromString(Label) }, { TEXT("N"), XWText::Int(Count) } });
	}

	// ---- 候选 ----

	/** 往请求里加候选，统一编号 */
	struct FBuilder
	{
		FModelRequest& Request;
		int32 Next = 1;
		/** 这个请求里已经写过记忆的人（g6c） */
		TSet<FPersonHandle> MemoryShown;

		/** 加一个候选，返回「A5 说明」 */
		FString Add(FModelCandidate C)
		{
			C.Id = FString::Printf(TEXT("A%d"), Next++);
			const FString Line = C.Id + TEXT(" ") + C.Text;
			Request.Candidates.Add(MoveTemp(C));
			return Line;
		}
	};

	FModelCandidate Whole(const FString& Who, const FString& Decision, const FXWCommand& Command, const FString& Text)
	{
		FModelCandidate C;
		C.Who = Who;
		C.Decision = Decision;
		C.Part = FModelCandidate::EPart::Whole;
		C.Command = Command;
		C.Text = Text;
		return C;
	}

	FModelCandidate PartOf(const FString& Who, const FString& Decision, FModelCandidate::EPart Part, const FXWCommand& Template, const FString& Text)
	{
		FModelCandidate C = Whole(Who, Decision, Template, Text);
		C.Part = Part;
		return C;
	}

	/** 一个决策点的标题和候选行；没候选返回空串 */
	FString DecisionBlock(const XWAITree::FDecisionInfo& D, const TArray<FString>& Lines)
	{
		if (Lines.Num() == 0) { return FString(); }
		FString Out = XWText::StrF(TEXT("Prompt.Old.Decision"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(D.Name) }, { TEXT("Note"), FText::FromString(D.Note) } }) + TEXT("\n");
		for (const FString& L : Lines) { Out += L + TEXT("\n"); }
		return Out + TEXT("\n");
	}
}

namespace
{
	FString TileText(const FXWWorld& World, int32 Tile)
	{
		if (!World.GetGrid().IsValidIndex(Tile)) { return TEXT("[?]"); }
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		return FString::Printf(TEXT("[%d, %d]"), O.Col, O.Row);
	}

	/** 一个战场（g6a）：领头的人设、本国在场的人、看得见的敌人、最近的本国城；决策点「战术」= 姿态 + 集火目标 */
	FString BattleSection(const FXWWorld& World, FCivilizationHandle Civ, const FModelBattleAsk& Ask, const FString& Who, const FString& GodName, FBuilder& B)
	{
		TArray<XWAITree::FDecisionInfo> Decisions;
		XWAITree::GetDecisions(EAITreeKind::Battle, Decisions);
		const FPerson* Leader = World.GetEntities().FindPerson(Ask.Leader);
		if (!Leader || Decisions.Num() == 0) { return FString(); }
		const XWAITree::FDecisionInfo& D = Decisions[0];

		// 本国在场的人
		TArray<FString> Own;
		for (FPersonHandle H : Ask.Members)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			Own.Add(XWText::StrF(TEXT("Prompt.Old.BattleOwn"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(P->Name) }, { TEXT("Rank"), FText::FromString(GetSequenceRankName(P->Rank)) },
				{ TEXT("Divinity"), XWText::Num(P->GetHeldDivinity()) }, { TEXT("Ceiling"), XWText::Num(P->GetDivinityCeiling()) }, { TEXT("Tile"), FText::FromString(TileText(World, P->TileIndex)) } }));
		}
		// 看得见的敌人（按领头的眼睛：情报不够的序列、神性不写）
		const FPersonObservation Obs = XWObserve::ObservePerson(World, Ask.Leader);
		TArray<const FObservedPerson*> Enemies;
		for (const FObservedPerson& O : Obs.People) { if (O.bHostile && !O.bDowned) { Enemies.Add(&O); } }
		TArray<FString> EnemyText;
		for (const FObservedPerson* O : Enemies)
		{
			const FString Side = O->bMonster ? XWText::Str(TEXT("Prompt.Old.EnemyMonster")) : XWText::StrF(TEXT("Prompt.Old.EnemyCiv"), FFormatNamedArguments{ { TEXT("Civ"), FText::FromString(CivName(World, O->Civilization)) } });
			const FString Rank = O->bRankKnown ? XWText::StrF(TEXT("Prompt.Old.EnemyRank"), FFormatNamedArguments{ { TEXT("Rank"), FText::FromString(GetSequenceRankName(O->Rank)) } }) : FString();
			const FString Divinity = O->bDivinityKnown ? XWText::StrF(TEXT("Prompt.Old.EnemyDivinity"), FFormatNamedArguments{ { TEXT("Divinity"), XWText::Num(O->Divinity) } }) : FString();
			EnemyText.Add(XWText::StrF(TEXT("Prompt.Old.Enemy"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(O->Name) }, { TEXT("Side"), FText::FromString(Side) },
				{ TEXT("Rank"), FText::FromString(Rank) }, { TEXT("Divinity"), FText::FromString(Divinity) }, { TEXT("Tile"), FText::FromString(TileText(World, O->Tile)) },
				{ TEXT("Distance"), XWText::Int(World.GetGrid().GetDistance(Leader->TileIndex, O->Tile)) } }));
		}
		// 最近的本国城
		FString Nearest = XWText::Str(TEXT("Prompt.Old.None"));
		int32 NearestDist = MAX_int32;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || City->CenterTile == INDEX_NONE) { continue; }
			const int32 Dist = World.GetGrid().GetDistance(Leader->TileIndex, City->CenterTile);
			if (Dist < NearestDist) { NearestDist = Dist; Nearest = XWText::StrF(TEXT("Prompt.Old.NearestCity"), FFormatNamedArguments{ { TEXT("City"), FText::FromString(City->Name) }, { TEXT("Distance"), XWText::Int(Dist) } }); }
		}

		TArray<FString> Lines;
		FXWCommand Template;
		Template.Issuer = Ask.Leader;
		for (const XWAITactics::FTacticDef& T : XWAITactics::GetTactics())
		{
			FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::Tactic, Template, XWText::StrF(TEXT("Prompt.Old.Tactic"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(T.Name) }, { TEXT("Note"), FText::FromString(T.Note) } }));
			C.PartId = T.Id;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		for (const FObservedPerson* O : Enemies)
		{
			FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::Focus, Template, XWText::StrF(TEXT("Prompt.Old.Focus"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(O->Name) } }));
			C.PartPerson = O->Handle;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		const FString Key = XWRules::ModelAnswerKey(EAITreeKind::Battle, Ask.Leader, D.Name);
		B.Request.Questions.Add(Who + TEXT("|") + D.Name, Key);
		B.Request.Battles.Add(Key, Ask);
		B.Request.WhoAliases.FindOrAdd(Leader->Name).AddUnique(Who);
		B.Request.WhoPerson.Add(Who, Ask.Leader);
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		return XWText::StrF(TEXT("Prompt.Old.Battle"), FFormatNamedArguments{ { TEXT("Who"), FText::FromString(Who) }, { TEXT("Persona"), FText::FromString(Persona(World, Ask.Leader, GodName, &B.MemoryShown)) },
			{ TEXT("Count"), XWText::Int(Own.Num()) }, { TEXT("Own"), FText::FromString(FString::Join(Own, *Sep)) },
			{ TEXT("Enemies"), FText::FromString(EnemyText.Num() > 0 ? FString::Join(EnemyText, *Sep) : XWText::Str(TEXT("Prompt.Old.Unseen"))) },
			{ TEXT("Nearest"), FText::FromString(Nearest) }, { TEXT("Block"), FText::FromString(DecisionBlock(D, Lines)) } });
	}
}

namespace
{
	/** 一个精英（g6b）：人设、状态、决策点「接下来做什么」= `XWRules::ListEliteOptions` 的每一件 */
	FString EliteSection(const FXWWorld& World, FPersonHandle Elite, const FString& Who, const FString& GodName, FBuilder& B)
	{
		TArray<XWAITree::FDecisionInfo> Decisions;
		XWAITree::GetDecisions(EAITreeKind::Dispatch, Decisions);
		const XWAITree::FDecisionInfo* D = Decisions.FindByPredicate([](const XWAITree::FDecisionInfo& X) { return X.When == TEXT("Idle"); });
		const FPerson* P = World.GetEntities().FindPerson(Elite);
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Elite));
		if (!D || !P || !City) { return FString(); }
		TArray<FEliteOption> Options;
		XWRules::ListEliteOptions(World, Elite, Options);
		if (Options.Num() == 0) { return FString(); }

		TArray<FString> Attrs;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Attrs.Add(FString::Printf(TEXT("%s %.0f"), GetAttributeName((EAttribute)A), P->GetEffectiveAttribute((EAttribute)A))); }
		TArray<FString> Lines;
		FXWCommand Template;
		Template.Issuer = Elite;
		for (const FEliteOption& O : Options)
		{
			FModelCandidate C = PartOf(Who, D->Name, FModelCandidate::EPart::Elite, Template, O.Text);
			C.PartPerson = Elite;
			C.PartElite = O;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		const FString Key = XWRules::ModelAnswerKey(EAITreeKind::Dispatch, Elite, D->Name);
		B.Request.Questions.Add(Who + TEXT("|") + D->Name, Key);
		B.Request.Elites.Add(Key, Elite);
		B.Request.WhoAliases.FindOrAdd(P->Name).AddUnique(Who);
		B.Request.WhoPerson.Add(Who, Elite);
		return XWText::StrF(TEXT("Prompt.Old.Elite"), FFormatNamedArguments{ { TEXT("Who"), FText::FromString(Who) }, { TEXT("Persona"), FText::FromString(Persona(World, Elite, GodName, &B.MemoryShown)) },
			{ TEXT("City"), FText::FromString(City->Name) }, { TEXT("Rank"), FText::FromString(GetSequenceRankName(P->Rank)) }, { TEXT("Divinity"), XWText::Num(P->GetHeldDivinity()) },
			{ TEXT("Ceiling"), XWText::Num(P->GetDivinityCeiling()) }, { TEXT("Attributes"), FText::FromString(FString::Join(Attrs, *XWText::Str(TEXT("Prompt.Desk.ListSep")))) },
			{ TEXT("Block"), FText::FromString(DecisionBlock(*D, Lines)) } });
	}

	/**
	 * 一段等大模型选的剧情（玩家介入 A-3i）：由主角色本人答。摘要、各页文字（说话人：文字），
	 * 决策点「剧情抉择」的候选是整条路线（`XWStoryEngine::ListRoutes`）。路线不到两条就不问（结算时替选第一项）
	 */
	FString StorySection(const FXWWorld& World, const FStoryRecord& Record, const FString& Who, const FString& GodName, FBuilder& B)
	{
		TArray<XWAITree::FDecisionInfo> Decisions;
		XWAITree::GetDecisions(EAITreeKind::Person, Decisions);
		const XWAITree::FDecisionInfo* D = Decisions.FindByPredicate([](const XWAITree::FDecisionInfo& X) { return X.When == TEXT("HasStory"); });
		const FStoryDef* Story = XWStory::FindStory(Record.Id);
		const FPersonHandle Main = Record.Roles.Num() > 0 ? Record.Roles[0].Person : FPersonHandle();
		const FPerson* P = World.GetEntities().FindPerson(Main);
		if (!D || !Story || !P) { return FString(); }
		const FStoryBinding Binding = XWStoryEngine::MakeBinding(World, Record);
		TArray<FStoryRoute> Routes;
		XWStoryEngine::ListRoutes(World, *Story, Binding, FMath::Max(2, (int32)XWAIRules::GetThreshold(TEXT("MaxStoryRoutes"))), Routes);
		if (Routes.Num() < 2) { return FString(); }

		TArray<FString> Pages;
		for (const FStoryPage& Page : Story->Pages)
		{
			const FString Speaker = XWStory::GetSpeakerName(World, *Story, Page, Binding);
			const FString Text = XWStory::FormatText(World, Page.Text, Binding);
			if (!Text.IsEmpty()) { Pages.Add(TEXT("> ") + (Speaker.IsEmpty() ? Text : Speaker + XWText::Str(TEXT("Prompt.Old.Colon")) + Text)); }
		}
		TArray<FString> Lines;
		FXWCommand Template;
		Template.Issuer = Main;
		for (const FStoryRoute& R : Routes)
		{
			FModelCandidate C = PartOf(Who, D->Name, FModelCandidate::EPart::StoryRoute, Template, XWText::StrF(TEXT("Prompt.Old.Route"), FFormatNamedArguments{ { TEXT("Text"), FText::FromString(R.Text) } }));
			C.PartPerson = Main;
			C.PartStory = Record.Id;
			C.PartPath = R.Path;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		const FString Key = XWRules::ModelAnswerKey(EAITreeKind::Person, Main, D->Name + TEXT("/") + Record.Id);
		B.Request.Questions.Add(Who + TEXT("|") + D->Name, Key);
		B.Request.Stories.Add(Key, Record.Id);
		B.Request.WhoAliases.FindOrAdd(P->Name).AddUnique(Who);
		B.Request.WhoPerson.Add(Who, Main);
		return XWText::StrF(TEXT("Prompt.Old.Story"), FFormatNamedArguments{ { TEXT("Who"), FText::FromString(Who) }, { TEXT("Persona"), FText::FromString(Persona(World, Main, GodName, &B.MemoryShown)) },
			{ TEXT("Turn"), XWText::Int(Record.Turn) }, { TEXT("Summary"), FText::FromString(Record.Summary) }, { TEXT("Pages"), FText::FromString(FString::Join(Pages, TEXT("\n"))) },
			{ TEXT("Block"), FText::FromString(DecisionBlock(*D, Lines)) } });
	}
}

void FindBattles(const FXWWorld& World, FCivilizationHandle Civ, TArray<FModelBattleAsk>& Out)
{
	for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
	{
		const FBattleZone& Zone = World.BattleZones[Z];
		FModelBattleAsk Ask;
		Ask.Zone = Z;
		TArray<FString> Parts;
		bool bEnemy = false;
		float BestCeiling = -1.0f;
		for (int32 I = 0; I < Zone.Order.Num(); ++I)
		{
			if (const FCityHandle CityHandle = Zone.CityAt(I); CityHandle.IsSet())
			{
				Parts.Add(TEXT("C") + CityHandle.ToString());
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
			if (!P) { continue; }
			Parts.Add(Zone.Order[I].ToString() + (P->IsStanding() ? TEXT("") : TEXT("x")));   // 倒下的记个 x（只拿来比对在场名单）
			if (P->Civilization == Civ && !P->IsMonster())
			{
				if (!P->IsStanding() || !P->IsOnMap()) { continue; }
				Ask.Members.Add(Zone.Order[I]);
				if (P->GetDivinityCeiling() > BestCeiling) { BestCeiling = P->GetDivinityCeiling(); Ask.Leader = Zone.Order[I]; }
			}
		}
		for (FPersonHandle H : Zone.Order)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FPerson* Leader = World.GetEntities().FindPerson(Ask.Leader);
			if (P && Leader && P->IsStanding() && XWRelations::AreHostile(World, *Leader, *P)) { bEnemy = true; break; }
		}
		if (Ask.Members.Num() == 0 || !bEnemy) { continue; }
		Parts.Sort();
		Ask.Signature = FString::Join(Parts, TEXT(","));
		Out.Add(MoveTemp(Ask));
	}
}

FModelRequest Build(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FModelBattleAsk>& Battles, const TArray<FPersonHandle>& Elites,
	int32 MaxQuestions, const TArray<FString>& Stories)
{
	FModelRequest R;
	R.Civ = Civ;
	R.Turn = World.GetCurrentTurn();
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return R; }
	const FPromptData& P = Get();

	// 主神：名字、呓语
	FString GodName = XWText::Str(TEXT("Prompt.Old.NoGod"));
	FString Murmurs;
	if (const FGod* God = World.GetGods().Find(C->PrimaryGod))
	{
		GodName = God->Name;
		if (const TArray<FString>* Lines = P.Murmurs.Find(God->Pathway)) { for (const FString& L : *Lines) { Murmurs += XWText::StrF(TEXT("Prompt.Old.Murmur"), FFormatNamedArguments{ { TEXT("Line"), FText::FromString(L) } }) + TEXT("\n"); } }
	}

	R.System = P.SystemTemplate + XWModelDesk::AnswerLanguageLine();
	R.System.ReplaceInline(TEXT("{Civ}"), *C->Name);
	R.System.ReplaceInline(TEXT("{World}"), *P.World);
	R.System.ReplaceInline(TEXT("{God}"), *GodName);
	R.System.ReplaceInline(TEXT("{Murmurs}"), *Murmurs.TrimEnd());
	R.System.ReplaceInline(TEXT("{MonologueChars}"), *FString::FromInt((int32)XWAIRules::GetThreshold(TEXT("ThoughtMaxChars"))));

	FBuilder B{ R };
	FString People;
	TMap<FString, int32> SeenNames;   // 称呼同名的加序号
	// 战场（g6a）：领头的称呼「领头·人名」，同名加序号
	for (const FModelBattleAsk& Ask : Battles)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FPerson* Leader = World.GetEntities().FindPerson(Ask.Leader);
		if (!Leader) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("Leader|") + Leader->Name);
		++Count;
		const FString Who = WhoLabel(TEXT("Prompt.Old.WhoLeader"), Leader->Name, Count);
		People += BattleSection(World, Civ, Ask, Who, GodName, B);
	}
	// 精英（g6b）：称呼「精英·人名」，同名加序号
	for (FPersonHandle Elite : Elites)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FPerson* Person = World.GetEntities().FindPerson(Elite);
		if (!Person) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("Elite|") + Person->Name);
		++Count;
		const FString Who = WhoLabel(TEXT("Prompt.Old.WhoElite"), Person->Name, Count);
		People += EliteSection(World, Elite, Who, GodName, B);
	}
	// 剧情（A-3i）：主角色本人答，称呼「剧情·人名」，同名加序号（同一个人两段剧情也分开）
	for (const FString& Id : Stories)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FStoryRecord* Record = XWStoryEngine::FindRecord(World, Id);
		const FPerson* Person = Record && Record->Roles.Num() > 0 ? World.GetEntities().FindPerson(Record->Roles[0].Person) : nullptr;
		if (!Person || !Record->bAwaitingModel) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("Story|") + Person->Name);
		++Count;
		const FString Who = WhoLabel(TEXT("Prompt.Old.WhoStory"), Person->Name, Count);
		People += StorySection(World, *Record, Who, GodName, B);
	}

	static const TSet<FString> CivSkip = { TEXT("actions"), TEXT("unavailable"), TEXT("dealParts"), TEXT("policySlots") };
	const FString CivText = JsonToMarkdown(XWObserve::ToJson(World, XWObserve::ObserveCivilization(World, Civ)), CivSkip);
	// 本国最近的大事（g6c，编年史重构 C3）：编年史里本国当事或全世界都知道的、标了进大事记的最近几条
	FString Digest;
	{
		const int32 Max = FMath::Max(0, (int32)XWAIRules::GetThreshold(TEXT("DigestEntries")));
		TArray<FString> Lines;
		const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
		for (int32 I = Entries.Num() - 1; I >= 0 && Lines.Num() < Max; --I)
		{
			const FChronicleEntry& E = Entries[I];
			const XWChronicle::FKindInfo& Info = XWChronicle::GetKindInfo(E.Kind);
			if (!Info.bDigest || !(Info.bWorldWide || E.Civ == Civ || E.OtherCiv == Civ)) { continue; }
			Lines.Insert(TEXT("- ") + XWChronicle::Describe(E), 0);
		}
		if (Lines.Num() > 0) { Digest = TEXT("\n") + XWText::Str(TEXT("Prompt.Old.Digest")) + TEXT("\n") + FString::Join(Lines, TEXT("\n")) + TEXT("\n"); }
	}
	R.User = XWText::StrF(TEXT("Prompt.Old.User"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(R.Turn) }, { TEXT("Civ"), FText::FromString(C->Name) },
		{ TEXT("State"), FText::FromString(CivText) }, { TEXT("Digest"), FText::FromString(Digest) }, { TEXT("People"), FText::FromString(People) } });
	return R;
}

void ApplyMemory(FXWWorld& World, const TArray<TPair<FPersonHandle, FModelMemory>>& Writes)
{
	const int32 Keep = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("MemoriesPerPerson")));
	for (const TPair<FPersonHandle, FModelMemory>& W : Writes)
	{
		TArray<FModelMemory>& List = World.ModelMemory.FindOrAdd(W.Key);
		List.Add(W.Value);
		if (List.Num() > Keep) { List.RemoveAt(0, List.Num() - Keep); }
	}
	for (auto It = World.ModelMemory.CreateIterator(); It; ++It)   // 已经不在的人：记忆跟着清掉
	{
		if (!World.GetEntities().FindPerson(It.Key())) { It.RemoveCurrent(); }
	}
}

void Remember(FXWWorld& World, const FModelRequest& Request, const TArray<FModelParsedAnswer>& Parsed, TArray<TPair<FPersonHandle, FModelMemory>>* OutWrites)
{
	const int32 Cut = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("MemoryMaxChars")));
	auto Clip = [Cut](const FString& S) { return S.Len() > Cut ? S.Left(Cut) + TEXT("…") : S; };

	// 同一个人这回合的几个决策点合成一条：做了什么用「；」连，理由也连，心理活动取第一段（每人一段）
	TArray<FPersonHandle> Order;
	TMap<FPersonHandle, FModelMemory> ByPerson;
	for (const FModelParsedAnswer& A : Parsed)
	{
		const FPersonHandle* H = Request.WhoPerson.Find(A.Who);
		if (!H || !H->IsSet()) { continue; }
		FModelMemory& M = ByPerson.FindOrAdd(*H);
		if (!Order.Contains(*H)) { Order.Add(*H); M.Turn = Request.Turn; M.Monologue = A.Monologue; }
		FString What;
		if (!A.Action.IsEmpty()) { What = A.Action; }
		else if (!A.Tactic.IsNone())
		{
			const XWAITactics::FTacticDef* T = XWAITactics::FindTactic(A.Tactic);
			const FPerson* F = A.Focus.IsSet() ? World.GetEntities().FindPerson(A.Focus) : nullptr;
			What = XWText::StrF(TEXT("Prompt.Old.MemoryTactic"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(T ? T->Name : A.Tactic.ToString()) },
				{ TEXT("Focus"), FText::FromString(F ? XWText::StrF(TEXT("Prompt.Old.MemoryFocus"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(F->Name) } }) : FString()) } });
		}
		else if (A.Commands.Num() > 0)
		{
			TArray<FString> Parts;
			for (const FXWCommand& C : A.Commands) { Parts.Add(XWObserve::DescribeCommand(World, C)); }
			What = FString::Join(Parts, *XWText::Str(TEXT("Prompt.Desk.ListSep")));
		}
		else { What = XWText::Str(TEXT("Prompt.Old.MemoryNothing")); }
		const FString Semi = XWText::Str(TEXT("Prompt.Old.Semi"));
		M.Did += (M.Did.IsEmpty() ? FString() : Semi) + A.Decision + XWText::Str(TEXT("Prompt.Old.Colon")) + What;
		FString Reason = A.Reason.TrimStartAndEnd();
		while (Reason.EndsWith(TEXT("\x3002")) || Reason.EndsWith(TEXT("."))) { Reason.LeftChopInline(1); }   // 句号（全角、半角）去掉，免得和分隔的分号挤在一起
		if (!Reason.IsEmpty()) { M.Reason += (M.Reason.IsEmpty() ? FString() : Semi) + Reason; }
	}
	TArray<TPair<FPersonHandle, FModelMemory>> Writes;
	for (FPersonHandle H : Order)
	{
		FModelMemory M = ByPerson[H];
		M.Did = Clip(M.Did);
		M.Reason = Clip(M.Reason);
		M.Monologue = Clip(M.Monologue);
		Writes.Add(TPair<FPersonHandle, FModelMemory>(H, MoveTemp(M)));
	}
	ApplyMemory(World, Writes);
	if (OutWrites) { OutWrites->Append(Writes); }   // g7：跟着这回合的答案一起记进回放日志
}

const TCHAR* GetToolName()
{
	return TEXT("issue_orders");
}

FString GetToolDescription()
{
	return XWText::Str(TEXT("Prompt.Old.Tool"));
}

TSharedRef<FJsonObject> GetToolParameters()
{
	auto Str = [](const TCHAR* Key)
	{
		const FString Desc = XWText::Str(Key);
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("type"), TEXT("string"));
		O->SetStringField(TEXT("description"), Desc);
		return O;
	};
	TSharedRef<FJsonObject> ChoiceItem = MakeShared<FJsonObject>();
	ChoiceItem->SetStringField(TEXT("type"), TEXT("string"));
	TSharedRef<FJsonObject> Choices = MakeShared<FJsonObject>();
	Choices->SetStringField(TEXT("type"), TEXT("array"));
	Choices->SetObjectField(TEXT("items"), ChoiceItem);
	Choices->SetStringField(TEXT("description"), XWText::Str(TEXT("Prompt.Old.ToolChoices")));

	// 一个决策点：决策点名、选的编号、理由
	TSharedRef<FJsonObject> DecisionProps = MakeShared<FJsonObject>();
	DecisionProps->SetObjectField(TEXT("decision"), Str(TEXT("Prompt.Old.ToolDecision")));
	DecisionProps->SetObjectField(TEXT("choices"), Choices);
	DecisionProps->SetObjectField(TEXT("reason"), Str(TEXT("Prompt.Old.ToolReason")));
	TSharedRef<FJsonObject> DecisionItem = MakeShared<FJsonObject>();
	DecisionItem->SetStringField(TEXT("type"), TEXT("object"));
	DecisionItem->SetObjectField(TEXT("properties"), DecisionProps);
	DecisionItem->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("decision")), MakeShared<FJsonValueString>(TEXT("choices")), MakeShared<FJsonValueString>(TEXT("reason")) });
	TSharedRef<FJsonObject> DecisionsArr = MakeShared<FJsonObject>();
	DecisionsArr->SetStringField(TEXT("type"), TEXT("array"));
	DecisionsArr->SetObjectField(TEXT("items"), DecisionItem);

	// 一个人：谁、心理活动（每人一段，g5c 补）、各决策点
	TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	Props->SetObjectField(TEXT("who"), Str(TEXT("Prompt.Old.ToolWho")));
	Props->SetObjectField(TEXT("monologue"), Str(TEXT("Prompt.Old.ToolMonologue")));
	Props->SetObjectField(TEXT("decisions"), DecisionsArr);
	TSharedRef<FJsonObject> Answer = MakeShared<FJsonObject>();
	Answer->SetStringField(TEXT("type"), TEXT("object"));
	Answer->SetObjectField(TEXT("properties"), Props);
	Answer->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("who")), MakeShared<FJsonValueString>(TEXT("monologue")), MakeShared<FJsonValueString>(TEXT("decisions")) });

	TSharedRef<FJsonObject> Answers = MakeShared<FJsonObject>();
	Answers->SetStringField(TEXT("type"), TEXT("array"));
	Answers->SetObjectField(TEXT("items"), Answer);
	TSharedRef<FJsonObject> RootProps = MakeShared<FJsonObject>();
	RootProps->SetObjectField(TEXT("answers"), Answers);
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("type"), TEXT("object"));
	Root->SetObjectField(TEXT("properties"), RootProps);
	Root->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("answers")) });
	return Root;
}

namespace
{
	/**
	 * 把回答里的 who 认回称呼：原样对得上就用；去掉括号说明再对；是人名 / 城名就按别名找，取这个决策点被问过的那个称呼
	 * （同一个人可能有几种称呼，靠决策点分开）
	 */
	FString ResolveWho(const FModelRequest& Request, const FString& Who, const FString& Decision)
	{
		auto Asked = [&Request, &Decision](const FString& Label) { return Request.Questions.Contains(Label + TEXT("|") + Decision); };
		if (Asked(Who)) { return Who; }
		FString Clean = Who;
		for (const TCHAR* Open : { TEXT("\xFF08"), TEXT("("), TEXT(" ") })   // 全角括号、半角括号、空格
		{
			const int32 At = Clean.Find(Open);
			if (At > 0) { Clean = Clean.Left(At); }
		}
		Clean.TrimStartAndEndInline();
		if (Asked(Clean)) { return Clean; }
		for (const TPair<FString, TArray<FString>>& Alias : Request.WhoAliases)
		{
			if (Clean != Alias.Key && !Who.Contains(Alias.Key)) { continue; }
			for (const FString& Label : Alias.Value) { if (Asked(Label)) { return Label; } }
		}
		return Who;
	}
}

void Parse(const FXWWorld& World, const FModelRequest& Request, const FString& ArgumentsJson,
	FRuleSkip& OutAnswers, TArray<FModelParsedAnswer>& OutParsed, TArray<FString>& OutIssues)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ArgumentsJson);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { OutIssues.Add(TEXT("The answer is not JSON")); return; }
	const TArray<TSharedPtr<FJsonValue>>* Answers = nullptr;
	if (!Root->TryGetArrayField(TEXT("answers"), Answers)) { OutIssues.Add(TEXT("The answer has no answers field")); return; }

	// 每个人一条 {who, monologue, decisions: [{decision, choices, reason}]}（g5c 补）；也认旧的平铺写法 {who, decision, choices, reason, monologue}
	struct FFlat
	{
		TSharedPtr<FJsonObject> Decision;
		FString Who;
		FString Monologue;
	};
	TArray<FFlat> Flat;
	for (const TSharedPtr<FJsonValue>& V : *Answers)
	{
		const TSharedPtr<FJsonObject> A = V.IsValid() ? V->AsObject() : nullptr;
		if (!A.IsValid()) { OutIssues.Add(TEXT("An answer entry is not an object")); continue; }
		FString Who, Monologue;
		A->TryGetStringField(TEXT("who"), Who);
		A->TryGetStringField(TEXT("monologue"), Monologue);
		const TArray<TSharedPtr<FJsonValue>>* Decisions = nullptr;
		if (A->TryGetArrayField(TEXT("decisions"), Decisions))
		{
			for (const TSharedPtr<FJsonValue>& D : *Decisions)
			{
				const TSharedPtr<FJsonObject> DO = D.IsValid() ? D->AsObject() : nullptr;
				if (DO.IsValid()) { Flat.Add({ DO, Who, Monologue }); }
			}
		}
		else { Flat.Add({ A, Who, Monologue }); }
	}

	for (const FFlat& F : Flat)
	{
		const TSharedPtr<FJsonObject>& A = F.Decision;
		FModelParsedAnswer Parsed;
		Parsed.Who = F.Who;
		Parsed.Monologue = F.Monologue;
		A->TryGetStringField(TEXT("decision"), Parsed.Decision);
		A->TryGetStringField(TEXT("reason"), Parsed.Reason);
		if (Parsed.Monologue.IsEmpty()) { A->TryGetStringField(TEXT("monologue"), Parsed.Monologue); }
		Parsed.Who.TrimStartAndEndInline();
		Parsed.Decision.TrimStartAndEndInline();
		Parsed.Who = ResolveWho(Request, Parsed.Who, Parsed.Decision);
		const TArray<TSharedPtr<FJsonValue>>* Choices = nullptr;
		if (A->TryGetArrayField(TEXT("choices"), Choices))
		{
			for (const TSharedPtr<FJsonValue>& C : *Choices)
			{
				if (!C.IsValid()) { continue; }
				// 只取开头的「A数字」：大模型有时把整行候选连说明一起抄过来（2026-10-06 实测）
				const FString Raw = C->AsString().TrimStartAndEnd();
				int32 End = 0;
				if (Raw.Len() > 0 && (Raw[0] == TEXT('A') || Raw[0] == TEXT('a'))) { End = 1; while (End < Raw.Len() && FChar::IsDigit(Raw[End])) { ++End; } }
				Parsed.Choices.Add(End > 1 ? TEXT("A") + Raw.Mid(1, End - 1) : Raw);
			}
		}

		// 「谁 + 决策点」对不上（大模型把决策点写成动词，如王的「提交易」）：按选的编号反推是谁的哪个决策点
		if (!Request.Questions.Contains(Parsed.Who + TEXT("|") + Parsed.Decision))
		{
			bool bKnownWho = false;   // who 是不是某个被问的人
			for (const TPair<FString, FString>& Q : Request.Questions) { if (Q.Key.StartsWith(Parsed.Who + TEXT("|"))) { bKnownWho = true; break; } }
			for (const FString& Id : Parsed.Choices)
			{
				const FModelCandidate* C = Request.Candidates.FindByPredicate([&Id](const FModelCandidate& X) { return X.Id == Id; });
				if (C && (C->Who == Parsed.Who || !bKnownWho))   // 只在同一个人里改决策点；认不出是谁时才按编号认人
				{
					Parsed.Who = C->Who;
					Parsed.Decision = C->Decision;
					break;
				}
			}
		}

		const FString* Key = Request.Questions.Find(Parsed.Who + TEXT("|") + Parsed.Decision);
		if (!Key && Parsed.Choices.Num() == 0) { continue; }   // 自己多编的决策点、什么都没选：不算对不上，直接忽略
		if (!Key) { OutIssues.Add(FString::Printf(TEXT("Not asked: %s / %s"), *Parsed.Who, *Parsed.Decision)); continue; }
		if (OutAnswers.Answers.Contains(*Key)) { OutIssues.Add(FString::Printf(TEXT("%s / %s answered more than once; using the first"), *Parsed.Who, *Parsed.Decision)); continue; }

		FModelAnswer Answer;
		Answer.Reason = Parsed.Reason;
		Answer.Monologue = Parsed.Monologue;
		bool bBattle = false;
		FName Tactic;
		FPersonHandle Focus;
		const FModelCandidate* EliteChoice = nullptr;
		const FModelCandidate* StoryChoice = nullptr;
		for (const FString& Id : Parsed.Choices)
		{
			const FModelCandidate* C = Request.Candidates.FindByPredicate([&Id](const FModelCandidate& X) { return X.Id == Id; });
			if (!C || C->Who != Parsed.Who || C->Decision != Parsed.Decision)
			{
				OutIssues.Add(FString::Printf(TEXT("%s is not a candidate of %s / %s"), *Id, *Parsed.Who, *Parsed.Decision));
				continue;
			}
			switch (C->Part)
			{
			case FModelCandidate::EPart::Whole:
				Answer.Commands.Add(C->Command);
				break;
			case FModelCandidate::EPart::Tactic:   // 姿态选 1 个，选多了取第一个（g6a）
				bBattle = true;
				if (!Tactic.IsNone()) { OutIssues.Add(FString::Printf(TEXT("More than one stance chosen; keeping the first, dropping %s"), *Id)); break; }
				Tactic = C->PartId;
				break;
			case FModelCandidate::EPart::Elite:    // 精英选 1 件，选多了取第一件（g6b）
				if (EliteChoice) { OutIssues.Add(FString::Printf(TEXT("More than one elite job chosen; keeping the first, dropping %s"), *Id)); break; }
				EliteChoice = C;
				break;
			case FModelCandidate::EPart::StoryRoute:   // 剧情路线选 1 条，选多了取第一条（A-3i）
				if (StoryChoice) { OutIssues.Add(FString::Printf(TEXT("More than one story route chosen; keeping the first, dropping %s"), *Id)); break; }
				StoryChoice = C;
				break;
			case FModelCandidate::EPart::Focus:    // 集火目标 0~1 个
				bBattle = true;
				if (Focus.IsSet()) { OutIssues.Add(FString::Printf(TEXT("More than one focus target chosen; keeping the first, dropping %s"), *Id)); break; }
				Focus = C->PartPerson;
				break;
			}
		}
		if (EliteChoice)
		{
			Answer.bElite = true;
			Answer.Elite = EliteChoice->PartPerson;
			Answer.EliteChoice = EliteChoice->PartElite;
			Parsed.Action = EliteChoice->PartElite.Text;
		}
		if (StoryChoice)
		{
			Answer.bStory = true;
			Answer.StoryId = StoryChoice->PartStory;
			Answer.StoryPath = StoryChoice->PartPath;
			Parsed.Action = StoryChoice->Text;
			Parsed.bStory = true;
		}
		if (bBattle)
		{
			Answer.Tactic = Tactic.IsNone() ? FName(TEXT("Rule")) : Tactic;   // 只选了集火目标：照规则打、先打他
			Answer.Focus = Focus;
			Parsed.Tactic = Answer.Tactic;
			Parsed.Focus = Focus;
		}
		Parsed.Commands = Answer.Commands;
		OutAnswers.Answers.Add(*Key, MoveTemp(Answer));
		OutParsed.Add(MoveTemp(Parsed));
	}
}

} // namespace XWModelPrompt
