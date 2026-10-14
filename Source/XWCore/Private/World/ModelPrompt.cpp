// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ModelPrompt.h"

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
#include "Progress/PolicyContent.h"
#include "Progress/PolicySystem.h"
#include "Progress/ProgressTree.h"
#include "Progress/ProgressTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/AIRules.h"
#include "World/AITactics.h"
#include "World/BattleZones.h"
#include "World/Diplomacy.h"
#include "World/BehaviorTree.h"
#include "World/DistrictAdjacency.h"
#include "World/EquipmentTypes.h"
#include "World/Observation.h"
#include "World/ResourceTypes.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"

namespace XWModelPrompt
{

namespace
{
	/** 「打造」这个决策点按部件拆（装备 / 安抚物 / 奇珍），别的含「挂项目」的决策点不列打造项目 */
	const TCHAR* CraftDecision = TEXT("Craft");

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
		case EJson::Boolean: return V->AsBool() ? TEXT("是") : TEXT("否");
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
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : O->Values) { Parts.Add(P.Key + TEXT("：") + Scalar(P.Value)); }
		return FString::Join(Parts, TEXT("；"));
	}

	/** 对象逐字段写成缩进的列表；全是标量的小对象写成一行；`Skip` 里的字段不写（候选、格子等另外列或太长） */
	void RenderObject(const TSharedPtr<FJsonObject>& O, int32 Depth, const TSet<FString>& Skip, FString& Out)
	{
		const FString Indent = FString::ChrN(Depth * 2, TEXT(' '));
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : O->Values)
		{
			const TSharedPtr<FJsonValue>& V = P.Value;
			if (Skip.Contains(P.Key) || !V.IsValid() || V->Type == EJson::Null) { continue; }
			if (IsScalar(V)) { Out += Indent + TEXT("- ") + P.Key + TEXT("：") + Scalar(V) + TEXT("\n"); continue; }
			if (V->Type == EJson::Object)
			{
				const TSharedPtr<FJsonObject> Child = V->AsObject();
				if (!Child.IsValid() || Child->Values.Num() == 0) { continue; }
				if (AllScalarFields(Child)) { Out += Indent + TEXT("- ") + P.Key + TEXT("：") + InlineObject(Child) + TEXT("\n"); }
				else { Out += Indent + TEXT("- ") + P.Key + TEXT("：\n"); RenderObject(Child, Depth + 1, Skip, Out); }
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
				Out += Indent + TEXT("- ") + P.Key + TEXT("：") + FString::Join(Items, TEXT("、")) + TEXT("\n");
				continue;
			}
			Out += Indent + TEXT("- ") + P.Key + TEXT("：\n");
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
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { return TEXT("（局面读不出来）\n"); }
		FString Out;
		RenderObject(Root, 0, Skip, Out);
		return Out;
	}

	// ---- 人设 ----

	/** 由现有四根性格轴推出的四个字母（临时；人格模拟等用户按荣格八维重定） */
	FString Letters(const FPersonality& P)
	{
		FString S;
		S += P.Get(EPersonalityAxis::ExtraversionIntroversion) > 0.0f ? TEXT("E") : TEXT("I");
		S += P.Get(EPersonalityAxis::SensingIntuition) > 0.0f ? TEXT("N") : TEXT("S");
		S += P.Get(EPersonalityAxis::ThinkingFeeling) > 0.0f ? TEXT("F") : TEXT("T");
		S += P.Get(EPersonalityAxis::JudgingPerceiving) > 0.0f ? TEXT("P") : TEXT("J");
		return S;
	}

	/** 人设；`Shown` 非空时同一个请求里每人的记忆只写一次（王同时是首都城主，两段都会有他） */
	FString Persona(const FXWWorld& World, FPersonHandle H, const FString& GodName, TSet<FPersonHandle>* Shown = nullptr)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return TEXT("（这个人不在了）"); }
		FString Out = FString::Printf(TEXT("%s，%s，%d 岁，%s，信奉%s。性格（临时，只有四个字母，人格模拟待重定）：%s"),
			*P->Name, GetGenderName(P->Gender), P->Age, GetSequenceRankName(P->Rank), *GodName, *Letters(P->Personality));
		if (const TArray<FModelMemory>* Memory = World.ModelMemory.Find(H); Memory && Memory->Num() > 0)   // 记忆（g6c）
		{
			if (Shown && Shown->Contains(H)) { return Out + TEXT("\n你最近的决定：见上面这个人的那一段"); }
			if (Shown) { Shown->Add(H); }
			Out += TEXT("\n你最近的决定（旧的在前）：");
			for (const FModelMemory& M : *Memory)
			{
				Out += FString::Printf(TEXT("\n- 第 %d 回合：%s；理由：%s；当时在想：%s"), M.Turn, *M.Did, *M.Reason, *M.Monologue);
			}
		}
		return Out;
	}

	FString CivName(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C ? C->Name : TEXT("?");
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
		FString Out = FString::Printf(TEXT("#### 决策点「%s」：%s\n"), *D.Name, *D.Note);
		for (const FString& L : Lines) { Out += L + TEXT("\n"); }
		return Out + TEXT("\n");
	}

	/** 王：研究、外交、信条（决策表里王的决策点） */
	FString KingSection(const FXWWorld& World, FCivilizationHandle Civ, const TSet<FString>& Asked, const FString& GodName, FBuilder& B)
	{
		const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
		if (!Obs.Issuer.IsSet()) { return FString(); }
		const FString Who = TEXT("王");
		TArray<XWAITree::FDecisionInfo> Decisions;
		XWAITree::GetDecisions(EAITreeKind::King, Decisions);
		// 方针候选按「文明 + 回合」打乱（g5d 补，用户 2026-10-06 定甲：模型总挑排在前面的）；用自己的随机数，不动世界的随机流
		TArray<const FXWCommand*> Actions, DirectionActions;
		for (const FXWCommand& C : Obs.Actions) { (C.Verb == ECommandVerb::SetDirection ? DirectionActions : Actions).Add(&C); }
		FRandomStream Shuffle((int32)HashCombine(GetTypeHash(Civ.Index), GetTypeHash(World.GetCurrentTurn())));
		for (int32 I = DirectionActions.Num() - 1; I > 0; --I) { DirectionActions.Swap(I, Shuffle.RandRange(0, I)); }
		Actions.Append(DirectionActions);

		FString Body;
		for (const XWAITree::FDecisionInfo& D : Decisions)
		{
			if (!Asked.Contains(D.Name)) { continue; }
			TArray<FString> Lines;
			for (const FXWCommand* Action : Actions)
			{
				const FXWCommand& C = *Action;
				if (!D.Verbs.Contains(C.Verb) || C.Verb == ECommandVerb::ProposeDeal) { continue; }
				if (C.Verb == ECommandVerb::SetDirection)   // 方针（g5d）：每条一个部件，写清调什么；现在定着的标出来
				{
					const FName Id = C.Ids.IsValidIndex(0) ? C.Ids[0] : NAME_None;
					const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(Id);
					if (!Def) { continue; }
					FModelCandidate P = PartOf(Who, D.Name, FModelCandidate::EPart::Direction, C, FString::Printf(TEXT("%s（%s）：%s。调整：%s%s"),
						*Def->Name, *Id.ToString(), *Def->Note, *Def->AdjustText, Obs.Directions.Contains(Id) ? TEXT("【现在定着】") : TEXT("")));
					P.PartId = Id;
					Lines.Add(TEXT("- ") + B.Add(MoveTemp(P)));
					continue;
				}
				if (C.Verb == ECommandVerb::SetResearch)   // 研究只列空着的那棵树（g5c 补：有选择才问）
				{
					const FProgressNode* Node = World.GetTrees().FindNode(C.Id);
					if (Node && Obs.Research.IsValidIndex((int32)Node->Tree) && !Obs.Research[(int32)Node->Tree].IsNone()) { continue; }
				}
				Lines.Add(TEXT("- ") + B.Add(Whole(Who, D.Name, C, XWObserve::DescribeCommand(World, C))));
			}
			if (D.Verbs.Contains(ECommandVerb::ProposeDeal))
			{
				for (const FDealParts& Parts : Obs.DealParts)
				{
					if (Parts.CanGive.Num() == 0 && Parts.CanAsk.Num() == 0) { continue; }
					const FString Partner = CivName(World, Parts.Partner);
					FXWCommand T;
					T.Verb = ECommandVerb::ProposeDeal;
					T.Issuer = Obs.Issuer;
					T.TargetCiv = Parts.Partner;
					Lines.Add(FString::Printf(TEXT("- 对「%s」提交易（给什么、要什么都从这一组里选）："), *Partner));
					for (const FDealItem& Item : Parts.CanGive)
					{
						FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::DealGive, T, TEXT("给：") + XWObserve::DescribeDealItem(World, Item));
						C.DealItem = Item;
						Lines.Add(TEXT("  - ") + B.Add(MoveTemp(C)));
					}
					for (const FDealItem& Item : Parts.CanAsk)
					{
						FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::DealWant, T, TEXT("要：") + XWObserve::DescribeDealItem(World, Item));
						C.DealItem = Item;
						Lines.Add(TEXT("  - ") + B.Add(MoveTemp(C)));
					}
				}
			}
			if (D.Verbs.Contains(ECommandVerb::SlotPolicy))   // 政令（2026-10-07）：每个槽 × 能换上的卡（「对应系统还没有」的卡不列）
			{
				const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
				TArray<FString> PolicyLines;
				for (const FPolicySlotParts& Parts : Obs.PolicyParts)
				{
					if (!CivData || !CivData->Policies.Slots.IsValidIndex(Parts.Slot)) { continue; }
					const FPolicySlot& Slot = CivData->Policies.Slots[Parts.Slot];
					const FPolicyCardDef* Now = XWPolicy::FindCard(Slot.Card);
					TArray<FString> CardLines;
					for (FName CardId : Parts.Cards)
					{
						const FPolicyCardDef* Card = XWPolicy::FindCard(CardId);
						if (!Card || Card->bAwaitingSystem) { continue; }
						FXWCommand T;
						T.Verb = ECommandVerb::SlotPolicy;
						T.Issuer = Obs.Issuer;
						T.Id = CardId;
						T.Slot = Parts.Slot;
						CardLines.Add(TEXT("  - ") + B.Add(Whole(Who, D.Name, T, FString::Printf(TEXT("%s：%s"), *Card->DisplayName, *Card->Effect))));
					}
					if (CardLines.Num() == 0) { continue; }
					PolicyLines.Add(FString::Printf(TEXT("- %s槽 %d，现在插着「%s」%s，可以换成："), GetPolicySlotTypeName(Slot.Type), Parts.Slot + 1,
						Now ? *Now->DisplayName : TEXT("空"), Now ? *FString::Printf(TEXT("（%s）"), *Now->Effect) : TEXT("")));
					PolicyLines.Append(CardLines);
				}
				if (PolicyLines.Num() > 0 && CivData)
				{
					FCivilizationPolicies NoFree = CivData->Policies;
					NoFree.bFreeSwapWindow = false;
					const float Paid = XWPolicy::GetSwapCost(NoFree, CivData->Progress, World.PolicyParams, false);
					Lines.Add(FString::Printf(TEXT("（%s；不免费时每换一张 %g 金币，现有金币 %g）"),
						CivData->Policies.bFreeSwapWindow ? TEXT("这一回合刚解锁了新政体或政令，换卡免费") : TEXT("这一回合换卡不免费"), Paid, CivData->Treasury.Values[(int32)EYieldType::Gold]));
					Lines.Append(PolicyLines);
				}
			}
			const FString Block = DecisionBlock(D, Lines);
			if (Block.IsEmpty()) { continue; }
			B.Request.Questions.Add(Who + TEXT("|") + D.Name, XWRules::ModelAnswerKey(EAITreeKind::King, Civ, D.Name));
			Body += Block;
		}
		if (Body.IsEmpty()) { return FString(); }
		const FPerson* King = World.GetEntities().FindPerson(Obs.Issuer);
		if (King) { B.Request.WhoAliases.FindOrAdd(King->Name).AddUnique(Who); }
		B.Request.WhoPerson.Add(Who, Obs.Issuer);
		return FString::Printf(TEXT("### %s · %s（回答时 who 写「%s」）\n人设：%s\n\n%s"), *Who, King ? *King->Name : TEXT("?"), *Who, *Persona(World, Obs.Issuer, GodName, &B.MemoryShown), *Body);
	}

	/** 城主：排产、购买、项目、买地、开商路、打造（决策表里城主的决策点） */
	FString GovernorSection(const FXWWorld& World, FCityHandle CityHandle, const TSet<FString>& Asked, const FString& Who, const FString& GodName, FBuilder& B)
	{
		const FCityObservation Obs = XWObserve::ObserveCity(World, CityHandle);
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!City || !Civ || !Obs.Issuer.IsSet()) { return FString(); }
		const int32 MaxTiles = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("CandidateTileCap")));
		const bool bCraft = Obs.Craft.bListed;

		TArray<XWAITree::FDecisionInfo> Decisions;
		XWAITree::GetDecisions(EAITreeKind::Governor, Decisions);
		FString Body;
		for (const XWAITree::FDecisionInfo& D : Decisions)
		{
			if (!Asked.Contains(D.Name)) { continue; }
			TArray<FString> Lines;
			const bool bCraftDecision = D.Name == CraftDecision;
			if (!bCraftDecision)
			{
				for (int32 I = 0; I < Obs.Actions.Num(); ++I)
				{
					const FXWCommand& C = Obs.Actions[I];
					if (!D.Verbs.Contains(C.Verb)) { continue; }
					if (C.Verb == ECommandVerb::EnqueueDistrict || C.Verb == ECommandVerb::EnqueueWonder) { continue; }   // 按格子另外列
					if (C.Verb == ECommandVerb::StartProject && bCraft && C.Id == Obs.Craft.Project) { continue; }   // 打造另外列
					FString Text = XWObserve::DescribeCommand(World, C);
					if (const float* Cost = Obs.ActionCosts.Find(I)) { Text += FString::Printf(TEXT("（要 %g）"), *Cost); }
					Lines.Add(TEXT("- ") + B.Add(Whole(Who, D.Name, C, Text)));
				}
			}
			// 排区域：每种区域挑相邻加成高的几格
			if (D.Verbs.Contains(ECommandVerb::EnqueueDistrict))
			{
				for (const FPlacementParts& Parts : Obs.DistrictSites)
				{
					struct FSite { int32 Tile; FYields Adj; float Value; };
					TArray<FSite> Sites;
					for (int32 Tile : Parts.Tiles)
					{
						FDistrict Probe;
						Probe.Type = Parts.DistrictType;
						Probe.TileIndex = Tile;
						Probe.City = CityHandle;
						const FYields Adj = XWAdjacency::Compute(Probe, World.GetMap(), World.GetGrid(), World.GetDistricts());
						Sites.Add({ Tile, Adj, XWAIRules::WeightedYield(Adj, World.GetEntities().FindCivilization(City->Civilization)) });
					}
					Sites.Sort([](const FSite& A, const FSite& Bb) { return A.Value != Bb.Value ? A.Value > Bb.Value : A.Tile < Bb.Tile; });
					for (int32 S = 0; S < Sites.Num() && S < MaxTiles; ++S)
					{
						FXWCommand C;
						C.Verb = ECommandVerb::EnqueueDistrict;
						C.Issuer = Obs.Issuer;
						C.City = CityHandle;
						C.Id = FName(GetDistrictTypeId(Parts.DistrictType));
						C.Tile = Sites[S].Tile;
						const FString AdjText = XWData::FormatYields(Sites[S].Adj);
						Lines.Add(TEXT("- ") + B.Add(Whole(Who, D.Name, C, FString::Printf(TEXT("%s %s，相邻加成：%s"), *XWObserve::DescribeCommand(World, C),
							GetDistrictTypeName(Parts.DistrictType), AdjText.IsEmpty() ? TEXT("无") : *AdjText))));
					}
				}
			}
			// 排构筑神迹：每个神迹列几格
			if (D.Verbs.Contains(ECommandVerb::EnqueueWonder))
			{
				for (const FPlacementParts& Parts : Obs.WonderSites)
				{
					TArray<int32> Tiles = Parts.Tiles;
					Tiles.Sort();
					const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
					for (int32 S = 0; S < Tiles.Num() && S < MaxTiles; ++S)
					{
						FXWCommand C;
						C.Verb = ECommandVerb::EnqueueWonder;
						C.Issuer = Obs.Issuer;
						C.City = CityHandle;
						C.Id = Parts.Wonder;
						C.Tile = Tiles[S];
						Lines.Add(TEXT("- ") + B.Add(Whole(Who, D.Name, C, FString::Printf(TEXT("%s %s"), *XWObserve::DescribeCommand(World, C), Def ? *Def->DisplayName : *Parts.Wonder.ToString()))));
					}
				}
			}
			// 打造：装备 / 安抚物 / 奇珍三种部件
			if (bCraftDecision && bCraft && Obs.Craft.Equipment.Num() > 0)
			{
				FXWCommand T;
				T.Verb = ECommandVerb::StartProject;
				T.Issuer = Obs.Issuer;
				T.City = CityHandle;
				T.Id = Obs.Craft.Project;
				Lines.Add(TEXT("- 装备（选 1 个）："));
				for (FName Id : Obs.Craft.Equipment)
				{
					const FEquipmentDef* Def = XWEquipment::Find(Id);
					if (!Def) { continue; }
					FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::CraftEquipment, T, FString::Printf(TEXT("%s：要安抚物「%s」共 %d 件，奇珍 %d 份，金币 %g"),
						*Def->Name, *FString::Join(Def->AppeasementKinds, TEXT("、")), Def->Appeasements, Def->LuxuryUnits, Def->GoldCost));
					C.PartId = Id;
					Lines.Add(TEXT("  - ") + B.Add(MoveTemp(C)));
				}
				Lines.Add(TEXT("- 安抚物（按装备要的种类和件数选）："));
				for (FItemHandle H : Obs.Craft.Appeasements)
				{
					FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::CraftAppeasement, T, XWObserve::DescribeItem(World, H));
					C.PartItem = H;
					Lines.Add(TEXT("  - ") + B.Add(MoveTemp(C)));
				}
				Lines.Add(TEXT("- 奇珍（选 1 个）："));
				for (FName L : Obs.Craft.Luxuries)
				{
					const FResourceDefinition* Res = XWResources::Find(L);
					FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::CraftLuxury, T, FString::Printf(TEXT("%s（存 %g 份）"), Res ? *Res->DisplayName : *L.ToString(), Civ->GetStockpile(L)));
					C.PartId = L;
					Lines.Add(TEXT("  - ") + B.Add(MoveTemp(C)));
				}
			}
			const FString Block = DecisionBlock(D, Lines);
			if (Block.IsEmpty()) { continue; }
			B.Request.Questions.Add(Who + TEXT("|") + D.Name, XWRules::ModelAnswerKey(EAITreeKind::Governor, CityHandle, D.Name));
			Body += Block;
		}
		if (Body.IsEmpty()) { return FString(); }
		static const TSet<FString> CitySkip = { TEXT("tiles"), TEXT("people"), TEXT("cities"), TEXT("actions"), TEXT("unavailable"), TEXT("districtSites"),
			TEXT("wonderSites"), TEXT("craft"), TEXT("citizens") };
		const FString CityText = JsonToMarkdown(XWObserve::ToJson(World, Obs), CitySkip);
		const FPerson* Governor = World.GetEntities().FindPerson(Obs.Issuer);
		if (Governor) { B.Request.WhoAliases.FindOrAdd(Governor->Name).AddUnique(Who); }
		B.Request.WhoPerson.Add(Who, Obs.Issuer);
		B.Request.WhoAliases.FindOrAdd(City->Name).AddUnique(Who);
		return FString::Printf(TEXT("### %s · %s%s（回答时 who 写「%s」）\n人设：%s\n\n本城局面：\n%s\n%s"), *Who, Governor ? *Governor->Name : TEXT("?"),
			Obs.bIssuerIsKing ? TEXT("，没有城主，王代管") : TEXT(""), *Who, *Persona(World, Obs.Issuer, GodName, &B.MemoryShown), *CityText, *Body);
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
			Own.Add(FString::Printf(TEXT("%s（%s，神性 %.0f / 上限 %.0f，%s）"), *P->Name, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->GetDivinityCeiling(), *TileText(World, P->TileIndex)));
		}
		// 看得见的敌人（按领头的眼睛：情报不够的序列、神性不写）
		const FPersonObservation Obs = XWObserve::ObservePerson(World, Ask.Leader);
		TArray<const FObservedPerson*> Enemies;
		for (const FObservedPerson& O : Obs.People) { if (O.bHostile && !O.bDowned) { Enemies.Add(&O); } }
		TArray<FString> EnemyText;
		for (const FObservedPerson* O : Enemies)
		{
			FString T = O->Name + TEXT("（") + (O->bMonster ? FString(TEXT("怪物")) : TEXT("「") + CivName(World, O->Civilization) + TEXT("」"));
			if (O->bRankKnown) { T += TEXT("，") + FString(GetSequenceRankName(O->Rank)); }
			if (O->bDivinityKnown) { T += FString::Printf(TEXT("，神性 %.0f"), O->Divinity); }
			T += FString::Printf(TEXT("，%s，离领头的 %d 格）"), *TileText(World, O->Tile), World.GetGrid().GetDistance(Leader->TileIndex, O->Tile));
			EnemyText.Add(T);
		}
		// 最近的本国城
		FString Nearest = TEXT("没有");
		int32 NearestDist = MAX_int32;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || City->CenterTile == INDEX_NONE) { continue; }
			const int32 Dist = World.GetGrid().GetDistance(Leader->TileIndex, City->CenterTile);
			if (Dist < NearestDist) { NearestDist = Dist; Nearest = FString::Printf(TEXT("%s（离领头的 %d 格）"), *City->Name, Dist); }
		}

		TArray<FString> Lines;
		FXWCommand Template;
		Template.Issuer = Ask.Leader;
		for (const XWAITactics::FTacticDef& T : XWAITactics::GetTactics())
		{
			FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::Tactic, Template, FString::Printf(TEXT("姿态「%s」：%s"), *T.Name, *T.Note));
			C.PartId = T.Id;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		for (const FObservedPerson* O : Enemies)
		{
			FModelCandidate C = PartOf(Who, D.Name, FModelCandidate::EPart::Focus, Template, TEXT("集火：") + O->Name);
			C.PartPerson = O->Handle;
			Lines.Add(TEXT("- ") + B.Add(MoveTemp(C)));
		}
		const FString Key = XWRules::ModelAnswerKey(EAITreeKind::Battle, Ask.Leader, D.Name);
		B.Request.Questions.Add(Who + TEXT("|") + D.Name, Key);
		B.Request.Battles.Add(Key, Ask);
		B.Request.WhoAliases.FindOrAdd(Leader->Name).AddUnique(Who);
		B.Request.WhoPerson.Add(Who, Ask.Leader);
		return FString::Printf(TEXT("### %s（回答时 who 写「%s」）\n人设：%s\n\n战场：本国在场 %d 人：%s。\n看得见的敌人：%s。\n最近的本国城：%s。\n\n%s"),
			*Who, *Who, *Persona(World, Ask.Leader, GodName, &B.MemoryShown), Own.Num(), *FString::Join(Own, TEXT("、")),
			EnemyText.Num() > 0 ? *FString::Join(EnemyText, TEXT("、")) : TEXT("看不见"), *Nearest, *DecisionBlock(D, Lines));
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
		return FString::Printf(TEXT("### %s（回答时 who 写「%s」）\n人设：%s\n\n现在：在「%s」，%s，神性 %.0f / 上限 %.0f，%s。\n\n%s"),
			*Who, *Who, *Persona(World, Elite, GodName, &B.MemoryShown), *City->Name, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->GetDivinityCeiling(),
			*FString::Join(Attrs, TEXT("、")), *DecisionBlock(*D, Lines));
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
			if (!Text.IsEmpty()) { Pages.Add(TEXT("> ") + (Speaker.IsEmpty() ? Text : Speaker + TEXT("：") + Text)); }
		}
		TArray<FString> Lines;
		FXWCommand Template;
		Template.Issuer = Main;
		for (const FStoryRoute& R : Routes)
		{
			FModelCandidate C = PartOf(Who, D->Name, FModelCandidate::EPart::StoryRoute, Template, TEXT("路线：") + R.Text);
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
		return FString::Printf(TEXT("### %s（回答时 who 写「%s」）\n人设：%s\n\n第 %d 回合发生的事：%s\n%s\n\n%s"),
			*Who, *Who, *Persona(World, Main, GodName, &B.MemoryShown), Record.Turn, *Record.Summary, *FString::Join(Pages, TEXT("\n")), *DecisionBlock(*D, Lines));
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
			Parts.Add(Zone.Order[I].ToString() + (P->IsStanding() ? TEXT("") : TEXT("倒")));
			if (P->Civilization == Civ && !P->bRogue && !P->IsMonster())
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
			if (P && Leader && P->IsStanding() && XWDiplomacy::AreHostile(World, *Leader, *P)) { bEnemy = true; break; }
		}
		if (Ask.Members.Num() == 0 || !bEnemy) { continue; }
		Parts.Sort();
		Ask.Signature = FString::Join(Parts, TEXT(","));
		Out.Add(MoveTemp(Ask));
	}
}

FModelRequest Build(const FXWWorld& World, FCivilizationHandle Civ, const TSet<FString>& KingDecisions, const TArray<FModelGovernorAsk>& Governors,
	const TArray<FModelBattleAsk>& Battles, const TArray<FPersonHandle>& Elites, int32 MaxGovernors, int32 MaxQuestions, const TArray<FString>& Stories)
{
	FModelRequest R;
	R.Civ = Civ;
	R.Turn = World.GetCurrentTurn();
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return R; }
	const FPromptData& P = Get();

	// 主神：名字、呓语
	FString GodName = TEXT("（没有主神）");
	FString Murmurs;
	if (const FGod* God = World.GetGods().Find(C->PrimaryGod))
	{
		GodName = God->Name;
		if (const TArray<FString>* Lines = P.Murmurs.Find(God->Pathway)) { for (const FString& L : *Lines) { Murmurs += TEXT("「") + L + TEXT("」\n"); } }
	}

	R.System = P.SystemTemplate;
	R.System.ReplaceInline(TEXT("{文明}"), *C->Name);
	R.System.ReplaceInline(TEXT("{世界观}"), *P.World);
	R.System.ReplaceInline(TEXT("{神名}"), *GodName);
	R.System.ReplaceInline(TEXT("{呓语}"), *Murmurs.TrimEnd());
	R.System.ReplaceInline(TEXT("{独白字数}"), *FString::FromInt((int32)XWAIRules::GetThreshold(TEXT("ThoughtMaxChars"))));

	FBuilder B{ R };
	FString People;
	if (KingDecisions.Num() > 0) { People += KingSection(World, Civ, KingDecisions, GodName, B); }
	// 城主的称呼：「城主·城名」，同名城加序号
	TMap<FString, int32> SeenNames;
	for (const FModelGovernorAsk& Ask : Governors)
	{
		if (R.GovernorsAsked.Num() >= MaxGovernors || R.Questions.Num() >= MaxQuestions) { break; }   // 只算真有题目的城；决策点到上限就留给下一个请求（2026-10-07）
		const FCityHandle CityHandle = Ask.City;
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		const FString Name = City->Name;
		const int32 Seen = SeenNames.FindRef(Name) + 1;
		const FString Who = Seen == 1 ? FString::Printf(TEXT("城主·%s"), *Name) : FString::Printf(TEXT("城主·%s（%d）"), *Name, Seen);
		const FString Section = GovernorSection(World, CityHandle, Ask.Decisions, Who, GodName, B);
		if (Section.IsEmpty()) { continue; }   // 这座城这回合没候选：不占名额
		SeenNames.Add(Name, Seen);
		People += Section;
		R.GovernorsAsked.Add(CityHandle);
	}
	// 战场（g6a）：领头的称呼「领头·人名」，同名加序号
	for (const FModelBattleAsk& Ask : Battles)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FPerson* Leader = World.GetEntities().FindPerson(Ask.Leader);
		if (!Leader) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("领头·") + Leader->Name);
		++Count;
		const FString Who = Count == 1 ? TEXT("领头·") + Leader->Name : FString::Printf(TEXT("领头·%s（%d）"), *Leader->Name, Count);
		People += BattleSection(World, Civ, Ask, Who, GodName, B);
	}
	// 精英（g6b）：称呼「精英·人名」，同名加序号
	for (FPersonHandle Elite : Elites)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FPerson* Person = World.GetEntities().FindPerson(Elite);
		if (!Person) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("精英·") + Person->Name);
		++Count;
		const FString Who = Count == 1 ? TEXT("精英·") + Person->Name : FString::Printf(TEXT("精英·%s（%d）"), *Person->Name, Count);
		People += EliteSection(World, Elite, Who, GodName, B);
	}
	// 剧情（A-3i）：主角色本人答，称呼「剧情·人名」，同名加序号（同一个人两段剧情也分开）
	for (const FString& Id : Stories)
	{
		if (R.Questions.Num() >= MaxQuestions) { break; }
		const FStoryRecord* Record = XWStoryEngine::FindRecord(World, Id);
		const FPerson* Person = Record && Record->Roles.Num() > 0 ? World.GetEntities().FindPerson(Record->Roles[0].Person) : nullptr;
		if (!Person || !Record->bAwaitingModel) { continue; }
		int32& Count = SeenNames.FindOrAdd(TEXT("剧情·") + Person->Name);
		++Count;
		const FString Who = Count == 1 ? TEXT("剧情·") + Person->Name : FString::Printf(TEXT("剧情·%s（%d）"), *Person->Name, Count);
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
		if (Lines.Num() > 0) { Digest = TEXT("\n## 本国最近的大事\n") + FString::Join(Lines, TEXT("\n")) + TEXT("\n"); }
	}
	R.User = FString::Printf(TEXT("# 第 %d 回合 · %s\n\n## 本国局面\n%s%s\n## 这回合要你决定的\n\n%s"), R.Turn, *C->Name, *CivText, *Digest, *People);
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
			What = FString::Printf(TEXT("姿态「%s」%s"), T ? *T->Name : *A.Tactic.ToString(), F ? *(TEXT("，集火") + F->Name) : TEXT(""));
		}
		else if (A.Commands.Num() > 0)
		{
			TArray<FString> Parts;
			for (const FXWCommand& C : A.Commands) { Parts.Add(XWObserve::DescribeCommand(World, C)); }
			What = FString::Join(Parts, TEXT("、"));
		}
		else { What = TEXT("这回合不做"); }
		M.Did += (M.Did.IsEmpty() ? TEXT("") : TEXT("；")) + A.Decision + TEXT("：") + What;
		FString Reason = A.Reason.TrimStartAndEnd();
		while (Reason.EndsWith(TEXT("。")) || Reason.EndsWith(TEXT("."))) { Reason.LeftChopInline(1); }   // 句号去掉，免得和分隔的「；」挤在一起
		if (!Reason.IsEmpty()) { M.Reason += (M.Reason.IsEmpty() ? TEXT("") : TEXT("；")) + Reason; }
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
	return TEXT("一次答完所有人的所有决策点：每个人一条，写清是谁、这个人此刻的心理活动、他每个决策点选了哪些候选编号（可以不选）和理由");
}

TSharedRef<FJsonObject> GetToolParameters()
{
	auto Str = [](const TCHAR* Desc)
	{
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
	Choices->SetStringField(TEXT("description"), TEXT("选的候选编号，例如 [\"A3\", \"A7\"]；不选 = 这回合这件事不做"));

	// 一个决策点：决策点名、选的编号、理由
	TSharedRef<FJsonObject> DecisionProps = MakeShared<FJsonObject>();
	DecisionProps->SetObjectField(TEXT("decision"), Str(TEXT("决策点名，照题目里写的，例如「研究」")));
	DecisionProps->SetObjectField(TEXT("choices"), Choices);
	DecisionProps->SetObjectField(TEXT("reason"), Str(TEXT("一句话：为什么这么做")));
	TSharedRef<FJsonObject> DecisionItem = MakeShared<FJsonObject>();
	DecisionItem->SetStringField(TEXT("type"), TEXT("object"));
	DecisionItem->SetObjectField(TEXT("properties"), DecisionProps);
	DecisionItem->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("decision")), MakeShared<FJsonValueString>(TEXT("choices")), MakeShared<FJsonValueString>(TEXT("reason")) });
	TSharedRef<FJsonObject> DecisionsArr = MakeShared<FJsonObject>();
	DecisionsArr->SetStringField(TEXT("type"), TEXT("array"));
	DecisionsArr->SetObjectField(TEXT("items"), DecisionItem);

	// 一个人：谁、心理活动（每人一段，g5c 补）、各决策点
	TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	Props->SetObjectField(TEXT("who"), Str(TEXT("谁：照题目标题里写的称呼，「王」或「城主·城名」，不要写人名")));
	Props->SetObjectField(TEXT("monologue"), Str(TEXT("这个人此刻的心理活动，第一人称，一段，符合人设和世界观")));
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
	 * （王和首都城主常是同一个人，靠决策点分开）
	 */
	FString ResolveWho(const FModelRequest& Request, const FString& Who, const FString& Decision)
	{
		auto Asked = [&Request, &Decision](const FString& Label) { return Request.Questions.Contains(Label + TEXT("|") + Decision); };
		if (Asked(Who)) { return Who; }
		FString Clean = Who;
		for (const TCHAR* Open : { TEXT("（"), TEXT("("), TEXT(" ") })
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
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { OutIssues.Add(TEXT("回答不是 JSON")); return; }
	const TArray<TSharedPtr<FJsonValue>>* Answers = nullptr;
	if (!Root->TryGetArrayField(TEXT("answers"), Answers)) { OutIssues.Add(TEXT("回答里没有 answers")); return; }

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
		if (!A.IsValid()) { OutIssues.Add(TEXT("有一条回答不是对象")); continue; }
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
		if (!Key) { OutIssues.Add(FString::Printf(TEXT("没问过「%s」的「%s」"), *Parsed.Who, *Parsed.Decision)); continue; }
		if (OutAnswers.Answers.Contains(*Key)) { OutIssues.Add(FString::Printf(TEXT("「%s」的「%s」答了不止一次，用第一次的"), *Parsed.Who, *Parsed.Decision)); continue; }

		FModelAnswer Answer;
		Answer.Reason = Parsed.Reason;
		Answer.Monologue = Parsed.Monologue;
		// 打造、提交易的部件先攒起来，最后各拼成一条令
		const FModelCandidate* CraftTemplate = nullptr;
		FName Equipment, Luxury;
		TArray<FItemHandle> Appeasements;
		const FModelCandidate* DealTemplate = nullptr;
		TArray<FDealItem> Gives, Wants;
		const FModelCandidate* DirectionTemplate = nullptr;
		TArray<FName> Directions;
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
				OutIssues.Add(FString::Printf(TEXT("「%s」不是「%s」的「%s」的候选"), *Id, *Parsed.Who, *Parsed.Decision));
				continue;
			}
			switch (C->Part)
			{
			case FModelCandidate::EPart::Whole:
				if (C->Command.Verb == ECommandVerb::SlotPolicy && Answer.Commands.ContainsByPredicate([C](const FXWCommand& X)
					{
						return X.Verb == ECommandVerb::SlotPolicy && (X.Slot == C->Command.Slot || X.Id == C->Command.Id);
					}))
				{
					OutIssues.Add(FString::Printf(TEXT("政令同一个槽或同一张卡选了不止一次，取第一个，「%s」丢掉"), *Id));   // 2026-10-07
					break;
				}
				Answer.Commands.Add(C->Command);
				break;
			case FModelCandidate::EPart::CraftEquipment:
				if (!Equipment.IsNone()) { OutIssues.Add(TEXT("打造选了不止一个装备，用第一个")); break; }
				Equipment = C->PartId; CraftTemplate = C; break;
			case FModelCandidate::EPart::CraftLuxury:
				if (!Luxury.IsNone()) { OutIssues.Add(TEXT("打造选了不止一个奇珍，用第一个")); break; }
				Luxury = C->PartId; CraftTemplate = C; break;
			case FModelCandidate::EPart::CraftAppeasement: Appeasements.Add(C->PartItem); CraftTemplate = C; break;
			case FModelCandidate::EPart::DealGive:
			case FModelCandidate::EPart::DealWant:
				if (DealTemplate && DealTemplate->Command.TargetCiv != C->Command.TargetCiv) { OutIssues.Add(FString::Printf(TEXT("「%s」和前面的不是同一个对象国，丢掉"), *Id)); break; }
				DealTemplate = C;
				(C->Part == FModelCandidate::EPart::DealGive ? Gives : Wants).Add(C->DealItem);
				break;
			case FModelCandidate::EPart::Direction:
				if (Directions.Num() >= (int32)XWAIRules::GetThreshold(TEXT("MaxDirections"))) { OutIssues.Add(FString::Printf(TEXT("方针选多了，只取前面的，「%s」丢掉"), *Id)); break; }   // 用户 2026-10-06 定：选超了取前几条
				DirectionTemplate = C;
				Directions.AddUnique(C->PartId);
				break;
			case FModelCandidate::EPart::Tactic:   // 姿态选 1 个，选多了取第一个（g6a）
				bBattle = true;
				if (!Tactic.IsNone()) { OutIssues.Add(FString::Printf(TEXT("姿态选了不止一个，取第一个，「%s」丢掉"), *Id)); break; }
				Tactic = C->PartId;
				break;
			case FModelCandidate::EPart::Elite:    // 精英选 1 件，选多了取第一件（g6b）
				if (EliteChoice) { OutIssues.Add(FString::Printf(TEXT("精英选了不止一件事，取第一件，「%s」丢掉"), *Id)); break; }
				EliteChoice = C;
				break;
			case FModelCandidate::EPart::StoryRoute:   // 剧情路线选 1 条，选多了取第一条（A-3i）
				if (StoryChoice) { OutIssues.Add(FString::Printf(TEXT("剧情选了不止一条路线，取第一条，「%s」丢掉"), *Id)); break; }
				StoryChoice = C;
				break;
			case FModelCandidate::EPart::Focus:    // 集火目标 0~1 个
				bBattle = true;
				if (Focus.IsSet()) { OutIssues.Add(FString::Printf(TEXT("集火目标选了不止一个，取第一个，「%s」丢掉"), *Id)); break; }
				Focus = C->PartPerson;
				break;
			}
		}
		if (CraftTemplate)
		{
			if (Equipment.IsNone()) { OutIssues.Add(FString::Printf(TEXT("「%s」打造没选装备，不打"), *Parsed.Who)); }
			else
			{
				FXWCommand Craft = CraftTemplate->Command;
				Craft.Ids = { Equipment, Luxury };
				Craft.Items = Appeasements;
				Answer.Commands.Add(Craft);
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
		}
		if (bBattle)
		{
			Answer.Tactic = Tactic.IsNone() ? FName(TEXT("Rule")) : Tactic;   // 只选了集火目标：照规则打、先打他
			Answer.Focus = Focus;
			Parsed.Tactic = Answer.Tactic;
			Parsed.Focus = Focus;
		}
		if (DirectionTemplate)
		{
			FXWCommand Direction = DirectionTemplate->Command;
			Direction.Ids = Directions;
			Answer.Commands.Add(Direction);
		}
		if (DealTemplate)
		{
			FXWCommand Deal = DealTemplate->Command;
			Deal.Gives = Gives;
			Deal.Wants = Wants;
			Answer.Commands.Add(Deal);
		}
		Parsed.Commands = Answer.Commands;
		OutAnswers.Answers.Add(*Key, MoveTemp(Answer));
		OutParsed.Add(MoveTemp(Parsed));
	}
}

} // namespace XWModelPrompt
