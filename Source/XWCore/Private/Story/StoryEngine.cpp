// Copyright Epic Games, Inc. All Rights Reserved.

#include "Story/StoryEngine.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Entity/CityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Bonds.h"
#include "World/Era.h"
#include "World/Errands.h"
#include "World/Experience.h"
#include "World/Exploration.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/OuterGods.h"
#include "World/Relations.h"
#include "World/ResourceTypes.h"
#include "World/YogAbilities.h"
#include "World/YogStart.h"
#include "Story/StoryTable.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

const TCHAR* GetStoryChoiceResultName(EStoryChoiceResult Result)
{
	switch (Result)
	{
	case EStoryChoiceResult::Ok:           return XWText::Ptr(TEXT("Enum.EStoryChoiceResult.Ok"));
	case EStoryChoiceResult::NoStory:      return XWText::Ptr(TEXT("Enum.EStoryChoiceResult.NoStory"));
	case EStoryChoiceResult::NotAwaiting:  return XWText::Ptr(TEXT("Enum.EStoryChoiceResult.NotAwaiting"));
	case EStoryChoiceResult::NotYourStory: return XWText::Ptr(TEXT("Enum.EStoryChoiceResult.NotYourStory"));
	case EStoryChoiceResult::BadPath:      return XWText::Ptr(TEXT("Enum.EStoryChoiceResult.BadPath"));
	default:                               return TEXT("?");
	}
}

void FStoryState::RebuildIndex()
{
	RecordIndex.Reset();
	for (int32 I = 0; I < Records.Num(); ++I) { RecordIndex.Add(Records[I].Id, I); }
}

FArchive& operator<<(FArchive& Ar, FStoryState& State)
{
	// FRandomStream 的内部种子没有 setter：存「当前种子」，读回来重新初始化（同世界的随机流）
	int32 Seed = State.Stream.GetCurrentSeed();
	Ar << Seed;
	if (Ar.IsLoading()) { State.Stream.Initialize(Seed); }
	Ar << State.Records << State.Pending << State.Scheduled << State.Tags << State.ReignHistory << State.EndingCause;
	if (Ar.IsLoading()) { State.RebuildIndex(); }
	return Ar;
}

namespace XWStoryEngine
{
namespace
{
	const TCHAR* TurnStart = TEXT("TurnStart");

	const FStoryParams& Params() { return XWParams::Get<FStoryParams>(); }

	/** 讲故事者的一个候选：一段碎片和当时选好的角色 */
	struct FCandidate
	{
		const FStoryDef* Story = nullptr;
		FStoryBinding Binding;
		/** 主角色的文明（讲故事者按文明各挑各的） */
		FCivilizationHandle Civ;
	};

	bool HasStoriesOn(const FString& Trigger)
	{
		for (const FStoryDef& S : XWStory::GetStories()) { if (S.Trigger == Trigger && S.Kind != EStoryKind::Notice) { return true; } }
		return false;
	}

	bool IsCastable(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster();
	}

	/** 「挑」：活着的、非怪物、还没演别的角色的人里，条件不是「不满足」的，用剧情的随机流抽一个。CivFilter 设了只挑这个文明的人 */
	FPersonHandle PickFor(FXWWorld& World, const FStoryRole& Role, const FStoryBinding& Binding, FCivilizationHandle CivFilter)
	{
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		TArray<FPersonHandle> Candidates;
		for (FPersonHandle H : People)
		{
			if (!IsCastable(World, H) || Binding.Roles.FindKey(H)) { continue; }
			if (CivFilter.IsSet() && World.GetEntities().FindPerson(H)->Civilization != CivFilter) { continue; }
			FStoryBinding Try = Binding;
			Try.Roles.Add(Role.Name, H);
			if (XWStory::Evaluate(World, Role.Condition, Try) != EStoryTruth::False) { Candidates.Add(H); }
		}
		if (Candidates.Num() == 0) { return FPersonHandle(); }
		return Candidates[World.StoryState.Stream.RandRange(0, Candidates.Num() - 1)];
	}

	/** 选角：都绑上了返回 true */
	bool Cast(FXWWorld& World, const FStoryDef& Story, const FStoryPendingTrigger& Item, FStoryBinding& OutBinding)
	{
		OutBinding = FStoryBinding();
		OutBinding.MainRole = Story.Roles.Num() > 0 ? Story.Roles[0].Name : FString();
		OutBinding.TriggerCity = Item.City;
		OutBinding.TriggerCiv = Item.Civ;
		OutBinding.TriggerOtherCiv = Item.OtherCiv;
		OutBinding.TriggerId = Item.Id;
		OutBinding.TriggerCount = Item.Count;
		for (const FStoryRole& Role : Story.Roles)
		{
			FPersonHandle Person;
			switch (Role.Source)
			{
			case EStoryRoleSource::Trigger:      Person = Item.Subject; break;
			case EStoryRoleSource::TriggerOther: Person = Item.Other; break;
			case EStoryRoleSource::Pick:         Person = PickFor(World, Role, OutBinding, FCivilizationHandle()); break;
			case EStoryRoleSource::Story:
			{
				const FStoryRecord* Record = World.StoryState.Find(Role.SourceStory);
				const FStoryRoleRecord* From = Record ? Record->FindRole(Role.SourceRole) : nullptr;
				if (!From) { return false; }   // 前一段没发生，接不了
				if (IsCastable(World, From->Person) && !OutBinding.Roles.FindKey(From->Person)) { Person = From->Person; }
				else if (Role.IfGone == EStoryIfGone::SameCiv) { Person = From->Civ.IsSet() ? PickFor(World, Role, OutBinding, From->Civ) : FPersonHandle(); }
				else if (Role.IfGone == EStoryIfGone::Anyone) { Person = PickFor(World, Role, OutBinding, FCivilizationHandle()); }
				break;
			}
			default: break;
			}
			if (!Person.IsSet() || !IsCastable(World, Person) || OutBinding.Roles.FindKey(Person)) { return false; }
			OutBinding.Roles.Add(Role.Name, Person);
			if (XWStory::Evaluate(World, Role.Condition, OutBinding) == EStoryTruth::False) { return false; }
		}
		// 都绑上了：所有角色的条件和整段的条件再查一遍，必须都满足
		for (const FStoryRole& Role : Story.Roles)
		{
			if (XWStory::Evaluate(World, Role.Condition, OutBinding) != EStoryTruth::True) { return false; }
		}
		return XWStory::Evaluate(World, Story.Condition, OutBinding) == EStoryTruth::True;
	}

	FStoryRecord* FindMutable(FXWWorld& World, const FString& Id)
	{
		const int32* I = World.StoryState.RecordIndex.Find(Id);
		return I ? &World.StoryState.Records[*I] : nullptr;
	}

	float ParseSigned(const FString& Text) { return FCString::Atof(Text.StartsWith(TEXT("+")) ? *Text.RightChop(1) : *Text); }

	/** 执行一条后果。人不在了跳过并记一行 */
	void ApplyEffect(FXWWorld& World, const FStoryDef& Story, const FStoryEffect& E, const FStoryBinding& Binding)
	{
		const TArray<FString>& A = E.Args;
		UE_LOG(LogXWCore, Log, TEXT("[XW.Story] %s effect: %s"), *Story.Id, *E.Text);
		if (E.Name == TEXT("ScheduleStory"))
		{
			FStoryScheduled& S = World.StoryState.Scheduled.AddDefaulted_GetRef();
			S.Id = A[0];
			S.Turn = World.GetCurrentTurn() + FMath::Max(0, FCString::Atoi(*A[1]));
			return;
		}
		if (E.Name == TEXT("RevealSite"))   // 让犹格文明看见这一种的探索点（海渊等）
		{
			const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(World);
			EExploreSiteKind Kind;
			if (!Yog.IsSet() || !XWData::FindEnumByName(A[0], &GetExploreSiteKindId, Kind)) { return; }
			TArray<int32> Ids;
			for (const FExploreSite& Site : World.Exploration.Sites) { if (Site.Kind == Kind) { Ids.Add(Site.Id); } }
			for (int32 Id : Ids) { XWExploration::Reveal(World, Id, Yog); }
			return;
		}
		const FPersonHandle Who = Binding.Roles.FindRef(E.Who);
		FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] %s effect \"%s\": %s is gone, skipped"), *Story.Id, *E.Text, *E.Who); return; }
		FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		if (E.Name == TEXT("AddExperience"))
		{
			const FExperienceDef* Def = XWExperience::FindById(FName(*A[0]));
			if (ensureMsgf(Def, TEXT("[XW.Story] %s effect \"%s\": experience %s is not in the table (checked at load)"), *Story.Id, *E.Text, *A[0])) { XWExperience::Record(World, Who, *Def, FPersonHandle(), FCityHandle(), P->Civilization); }
		}
		else if (E.Name == TEXT("ModifyAttribute"))
		{
			for (int32 I = 0; I < static_cast<int32>(EAttribute::Num); ++I) { if (A[0] == GetAttributeId(static_cast<EAttribute>(I))) { P->Attributes.AddBonus(static_cast<EAttribute>(I), ParseSigned(A[1])); } }
		}
		else if (E.Name == TEXT("GiveGold"))
		{
			if (Civ) { XWHoldings::Earn(World, FHolder::Treasury(P->Civilization), EYieldType::Gold, ParseSigned(A[0]), TEXT("Story")); }
		}
		else if (E.Name == TEXT("GiveResource"))
		{
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				if (Civ && R.Name.ToString() == A[0]) { float& Have = Civ->ResourceStockpile.FindOrAdd(R.Name); Have = FMath::Max(0.0f, Have + ParseSigned(A[1])); }
			}
		}
		else if (E.Name == TEXT("ModifyOpinion"))
		{
			const FPerson* Other = World.GetEntities().FindPerson(Binding.Roles.FindRef(A[0]));
			if (Other) { XWDiplomacy::AddStoryOpinion(World, P->Civilization, Other->Civilization, ParseSigned(A[1])); }
		}
		else if (E.Name == TEXT("JoinErrandOf"))   // 跟着去办差（讨价还价答应「带上恋人」就真带上）：<角色> 正在办的那桩差事收他当队员
		{
			const FPersonHandle Holder = Binding.Roles.FindRef(A[0]);
			const FErrand* Errand = XWErrands::FindActiveOf(World, Holder);
			const FPerson* H = World.GetEntities().FindPerson(Holder);
			const FCityHandle HerCity = World.GetCities().GetCityOf(Who);
			const bool bSameCity = H && HerCity.IsSet() && (World.GetCities().GetCityOf(Holder) == HerCity || H->FromCity == HerCity);   // 同城（他已出城就看他出发的城）
			if (!Errand || !bSameCity || !XWErrands::AddMember(World, Errand->Id, Who)) { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] %s effect \"%s\": not in the same city or already busy, skipped"), *Story.Id, *E.Text); }
		}
		else if (E.Name == TEXT("SetTag"))   // 贴标签（序幕里主角最初的反应）
		{
			AddTag(World, Who, FName(*A[0]));
		}
		else if (E.Name == TEXT("AddRelation"))   // 关系网络：<种类> <对象> <+-n>；对象 = 角色 / Self 自己（心境）/ Protagonist 主角 / King 本国的王 / Civ 本国 / God 主信的神
		{
			const FName Kind(*A[0]);
			const FString& To = A[1];
			FNetNode Target;
			if (To == TEXT("Self")) { Target = FNetNode::Of(Who); }
			else if (To == TEXT("Protagonist")) { Target = FNetNode::Of(World.GetProtagonist()); }
			else if (To == TEXT("King")) { Target = FNetNode::Of(World.GetRulerOf(P->Civilization)); }
			else if (To == TEXT("Civ")) { Target = FNetNode::Of(P->Civilization); }
			else if (To == TEXT("God")) { Target = FNetNode::Of(P->MainGod); }
			else { Target = FNetNode::Of(Binding.Roles.FindRef(To)); }
			const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
			const bool bSelf = Target == FNetNode::Of(Who);
			if (!Def || !Target.IsSet() || bSelf != (Def->Target == ENetNodeKind::Self)) { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] %s effect \"%s\": no fitting target, skipped"), *Story.Id, *E.Text); return; }
			if (Def->bLabel) { XWNetwork::SetLabel(World, FNetNode::Of(Who), Kind, Target, ParseSigned(A[2]) > 0.0f, FName(TEXT("Story"))); }
			else { XWNetwork::Add(World, FNetNode::Of(Who), Kind, Target, ParseSigned(A[2]), FName(TEXT("Story"))); }
		}
	}

	/**
	 * 别国的抉择（照 CK3 ai_chance）：这一页看得见的选项里有写了 AIWeight / AIConsiders 的，就按权抽：
	 * 权 = AIWeight × 各条考量（「他」= 主角色，候选对象 = 第二个绑上的角色），去掉权 0 和低于最好那个 KeepRatio 的，加权抽签；
	 * 随机按（世界种子、回合、剧情 Id、页）开子流，不碰世界和剧情自己的随机流。都没写或权全是 0：取第一个看得见的
	 */
	int32 PickForAI(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, int32 Page, const TArray<int32>& Visible)
	{
		const FStoryPage& StoryPage = Story.Pages[Page];
		if (!Visible.ContainsByPredicate([&StoryPage](int32 I) { return StoryPage.Options[I].bAIWeighted; })) { return Visible[0]; }
		const FPersonHandle Main = Binding.Roles.FindRef(Binding.MainRole.IsEmpty() && Story.Roles.Num() > 0 ? Story.Roles[0].Name : Binding.MainRole);
		FPersonHandle Target;
		for (const FStoryRole& Role : Story.Roles)
		{
			const FPersonHandle H = Binding.Roles.FindRef(Role.Name);
			if (H.IsSet() && H != Main && World.GetEntities().FindPerson(H)) { Target = H; break; }
		}
		const XWStoryEngine::FAIReaders& Readers = XWStoryEngine::GetAIReaders();
		TArray<float> Weights;
		float Best = 0.0f;
		for (int32 I : Visible)
		{
			const FStoryOption& Option = StoryPage.Options[I];
			float W = FMath::Max(0.0f, Option.AIWeight);
			for (const FName& Id : Option.AIConsiders) { W *= Main.IsSet() && Readers.Consider ? Readers.Consider(World, Main, Target, Id) : 1.0f; }
			Weights.Add(W);
			Best = FMath::Max(Best, W);
		}
		if (Best <= 0.0f) { return Visible[0]; }
		const float Floor = Best * (Readers.KeepRatio ? Readers.KeepRatio() : 0.5f);
		float Total = 0.0f;
		for (float W : Weights) { if (W > 0.0f && W >= Floor) { Total += W; } }
		FRandomStream Stream(XWRandom::Seed(World.GetWorldSeed(), static_cast<uint32>(World.GetCurrentTurn()), GetTypeHash(Story.Id), static_cast<uint32>(Page)));   // FString 的哈希按字串算，开进程不变
		float Roll = Stream.GetFraction() * Total;
		int32 Last = Visible[0];
		for (int32 K = 0; K < Visible.Num(); ++K)
		{
			if (Weights[K] <= 0.0f || Weights[K] < Floor) { continue; }
			Last = Visible[K];
			Roll -= Weights[K];
			if (Roll <= 0.0f) { return Visible[K]; }
		}
		return Last;
	}

	/**
	 * 顺着跳页走一遍：每次抉择用 Path 里的下一个（从 1 数，按表里的先后）；Path 为空指针 = AI：bWeighted 时按选项的 AI 权抽（PickForAI），否则选第一个能看到的。
	 * 走得通返回 true，OutChoices 是走过的每次抉择；玩家的路径要正好用完、每次都是看得到的选项
	 */
	bool Walk(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, const TArray<int32>* Path, TArray<int32>& OutChoices, FXWWorld* ApplyTo = nullptr, bool bWeighted = false)
	{
		OutChoices.Reset();
		int32 Page = 0;
		for (int32 Guard = 0; Guard < 64 && Story.Pages.IsValidIndex(Page); ++Guard)
		{
			TArray<int32> Visible;
			XWStory::GetVisibleOptions(World, Story.Pages[Page], Binding, Visible);
			if (Visible.Num() == 0) { ++Page; continue; }
			int32 Pick = !Path && bWeighted ? PickForAI(World, Story, Binding, Page, Visible) : Visible[0];
			if (Path)
			{
				if (!Path->IsValidIndex(OutChoices.Num())) { return false; }   // 少了一次抉择
				Pick = (*Path)[OutChoices.Num()] - 1;
				if (!Visible.Contains(Pick)) { return false; }   // 选了看不到的
			}
			const FStoryOption& Option = Story.Pages[Page].Options[Pick];
			OutChoices.Add(Pick + 1);
			if (ApplyTo) { for (const FStoryEffect& Effect : Option.Effects) { ApplyEffect(*ApplyTo, Story, Effect, Binding); } }   // 后果
			if (Option.Action == TEXT("Close") || Option.Action == TEXT("SkipOpening")) { break; }
			const int32 Target = XWStory::FindPage(Story, Option.Goto);
			Page = Target != INDEX_NONE ? Target : Page + 1;
		}
		return !Path || OutChoices.Num() == Path->Num();   // 多了也不行
	}

	/** AI 走一遍并执行后果；bWeighted = 别国自己的剧情，按选项的 AI 权抽；玩家没选、回合推进替选的仍取第一个看得见的 */
	TArray<int32> PlayAsAI(FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, bool bWeighted)
	{
		TArray<int32> Choices;
		Walk(World, Story, Binding, nullptr, Choices, &World, bWeighted);
		return Choices;
	}



	void Happen(FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding)
	{
		FStoryRecord Record;
		Record.Id = Story.Id;
		Record.Turn = World.GetCurrentTurn();
		for (const FStoryRole& Role : Story.Roles)
		{
			const FPersonHandle H = Binding.Roles.FindRef(Role.Name);
			const FPerson* P = World.GetEntities().FindPerson(H);
			FStoryRoleRecord& R = Record.Roles.AddDefaulted_GetRef();
			R.Role = Role.Name;
			R.Person = H;
			R.Name = P ? P->Name : FString();
			R.Civ = P ? P->Civilization : FCivilizationHandle();
		}
		Record.Civ = Record.Roles.Num() > 0 ? Record.Roles[0].Civ : FCivilizationHandle();
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Record.Civ)) { Record.CivName = Civ->Name; }
		Record.TriggerCity = Binding.TriggerCity;
		Record.TriggerCiv = Binding.TriggerCiv;
		Record.TriggerOtherCiv = Binding.TriggerOtherCiv;
		Record.TriggerId = Binding.TriggerId;
		Record.TriggerCount = Binding.TriggerCount;
		Record.Tension = Story.Layer == EStoryLayer::Fragment ? Story.Tension : 0;
		Record.Summary = XWStory::FormatText(World, Story.Summary.IsEmpty() ? (Story.Pages.Num() > 0 ? Story.Pages[0].Text : FString()) : Story.Summary, Binding);
		const bool bPlayer = World.IsPlayerControlled(Record.Civ);
		if (bPlayer) { Record.bAwaitingPlayer = true; }   // 玩家的：等玩家选，回合推进时还没选就替选第一项
		// 别国的剧情不等大模型选，一律当场照 AI 的走法
		const FString Id = Record.Id;
		World.StoryState.RecordIndex.Add(Record.Id, World.StoryState.Records.Num());
		UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Turn %d %s happened: %s"), Record.Turn, *Record.Id, *Record.Summary);
		World.StoryState.Records.Add(MoveTemp(Record));
		if (bPlayer) { return; }
		// 先记下（算发生过）再走：后果里可能安排后续剧情
		const TArray<int32> Choices = PlayAsAI(World, Story, Binding, true);   // 别国：按选项的 AI 权抽
		if (FStoryRecord* Added = FindMutable(World, Id)) { Added->Choices = Choices; }
	}

	/**
	 * 一个触发：这个触发点上还没发生过的剧情按表里的先后一段段试。主干、提示、结局满足就发生；
	 * 碎片在 Candidates 给了时只收成候选（同一段只收一次），等讲故事者挑
	 */
	void Process(FXWWorld& World, const FStoryPendingTrigger& Item, TArray<FCandidate>* Candidates)
	{
		TArray<const FStoryDef*> Stories;
		XWStory::GetStoriesByTrigger(Item.Trigger, Stories);
		TArray<FString> Ids;
		for (const FStoryDef* S : Stories) { if (S->Kind != EStoryKind::Notice) { Ids.Add(S->Id); } }
		for (const FString& Id : Ids)
		{
			const FStoryDef* Story = XWStory::FindStory(Id);
			if (!ensureMsgf(Story, TEXT("[XW.Story] story %s listed on trigger %s is not in the story table"), *Id, *Item.Trigger)) { continue; }
			if (World.StoryState.Find(Id)) { continue; }   // 剧情都是唯一的
			const bool bFragment = Candidates && Story->Layer == EStoryLayer::Fragment;
			if (bFragment && Candidates->ContainsByPredicate([&Id](const FCandidate& C) { return C.Story->Id == Id; })) { continue; }
			FStoryBinding Binding;
			if (!Cast(World, *Story, Item, Binding)) { continue; }
			if (!bFragment) { Happen(World, *Story, Binding); continue; }
			FCandidate& C = Candidates->AddDefaulted_GetRef();
			C.Story = Story;
			C.Binding = MoveTemp(Binding);
			const FPerson* Main = Story->Roles.Num() > 0 ? World.GetEntities().FindPerson(C.Binding.Roles.FindRef(Story->Roles[0].Name)) : nullptr;
			C.Civ = Main ? Main->Civilization : Item.Civ;
		}
	}

	/** 这一类碎片最近一次发生的回合（没有 = INDEX_NONE） */
	int32 LastTurnOfCategory(const FXWWorld& World, const FString& Category)
	{
		for (int32 I = World.StoryState.Records.Num() - 1; I >= 0; --I)
		{
			const FStoryDef* Def = XWStory::FindStory(World.StoryState.Records[I].Id);
			if (Def && Def->Layer == EStoryLayer::Fragment && Def->Category == Category) { return World.StoryState.Records[I].Turn; }
		}
		return INDEX_NONE;
	}

	/**
	 * 讲故事者（参照 RimWorld 的 Cassandra）：候选按主角色的文明分组，每组按这个文明要加压还是放松筛（张力为 0 的总能挑），
	 * 去掉同一类还在冷却的，按权重用剧情的随机流抽，至多 `MaxFragmentsPerTurn` 段；没抽中的这一轮作罢。开不开大模型挑法一样（C0-04）
	 */
	void PickFragments(FXWWorld& World, TArray<FCandidate>& Candidates)
	{
		TArray<FCivilizationHandle> Civs;
		for (const FCandidate& C : Candidates) { Civs.AddUnique(C.Civ); }   // 候选的先后：确定
		const FStoryParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		for (FCivilizationHandle Civ : Civs)
		{
			const int32 Want = Civ.IsSet() ? GetWantedDirection(World, Civ) : 0;
			TArray<const FCandidate*> Pool;
			for (const FCandidate& C : Candidates)
			{
				if (C.Civ != Civ) { continue; }
				const int32 T = C.Story->Tension;
				if ((Want > 0 && T < 0) || (Want < 0 && T > 0)) { continue; }
				const int32 Last = C.Story->Category.IsEmpty() ? INDEX_NONE : LastTurnOfCategory(World, C.Story->Category);
				if (Last != INDEX_NONE && Turn - Last < P.CategoryCooldown) { continue; }
				Pool.Add(&C);
			}
			int32 Picked = 0;   // 这一回合这个文明已经发生过的碎片也算（一回合里可能结算几次：开发命令、读档后的回溯）
			for (const FStoryRecord& R : World.StoryState.Records) { if (R.Turn == Turn && R.Civ == Civ && XWStory::FindStory(R.Id) && XWStory::FindStory(R.Id)->Layer == EStoryLayer::Fragment) { ++Picked; } }
			for (; Picked < P.MaxFragmentsPerTurn && Pool.Num() > 0; ++Picked)
			{
				float Total = 0.0f;
				for (const FCandidate* C : Pool) { Total += FMath::Max(0.0f, C->Story->Weight); }
				int32 Index = 0;
				if (Total > 0.0f)
				{
					float Roll = World.StoryState.Stream.FRandRange(0.0f, Total);
					for (Index = 0; Index < Pool.Num() - 1; ++Index)
					{
						Roll -= FMath::Max(0.0f, Pool[Index]->Story->Weight);
						if (Roll < 0.0f) { break; }
					}
				}
				const FCandidate* Chosen = Pool[Index];
				const FString Category = Chosen->Story->Category;
				bool bStillThere = !World.StoryState.Find(Chosen->Story->Id);
				for (const TPair<FString, FPersonHandle>& Role : Chosen->Binding.Roles) { bStillThere = bStillThere && IsCastable(World, Role.Value); }   // 前面发生的剧情的后果可能动了人
				if (bStillThere)
				{
					UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Teller picked %s (tension %d, wanted %d) out of %d"), *Chosen->Story->Id, Chosen->Story->Tension, Want, Pool.Num());
					Happen(World, *Chosen->Story, Chosen->Binding);
				}
				Pool.RemoveAll([&Category, Chosen](const FCandidate* C) { return C == Chosen || (!Category.IsEmpty() && C->Story->Category == Category); });
			}
		}
	}
}

void Reset(FXWWorld& World, int32 Seed)
{
	World.StoryState = FStoryState();
	World.StoryState.Stream.Initialize(Seed ^ 0x5701A1);
}

void Note(FXWWorld& World, const FString& Trigger, FPersonHandle Subject, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ, FCivilizationHandle OtherCiv, FName Id, int32 Count)
{
	if (!World.bStoryEngine || !HasStoriesOn(Trigger)) { return; }   // 场景测试默认关；没有剧情挂在上面：不记（长跑表里没有碎片剧情时什么都不攒）
	FStoryPendingTrigger& Item = World.StoryState.Pending.AddDefaulted_GetRef();
	Item.Trigger = Trigger;
	Item.Subject = Subject;
	Item.Other = Other;
	Item.City = City;
	Item.Civ = Civ;
	Item.OtherCiv = OtherCiv;
	Item.Turn = World.GetCurrentTurn();
	Item.Id = Id;
	Item.Count = Count;
}

void OnEvent(FXWWorld& World, const FWorldEvent& Event)
{
	switch (Event.Kind)
	{
	case EWorldEventKind::Downed:
		Note(World, TEXT("Downed"), Event.Person, Event.Other);
		Note(World, TEXT("Felled"), Event.Other, Event.Person);
		break;
	case EWorldEventKind::Rescued:
		Note(World, TEXT("Rescued"), Event.Person, Event.Other);
		break;
	case EWorldEventKind::Promoted:
		Note(World, TEXT("Promoted"), Event.Person);
		break;
	case EWorldEventKind::TrialDone:
		if (Event.Count == 2) { Note(World, TEXT("TrialCleared"), Event.Person); }
		break;
	case EWorldEventKind::CityAttacked:
	{
		const bool bAlready = World.StoryState.Pending.ContainsByPredicate([&Event](const FStoryPendingTrigger& P)
		{
			return P.Trigger == TEXT("CityAttacked") && P.City == Event.City && P.Turn == Event.Turn;
		});
		const FCity* Hit = World.GetCities().Find(Event.City);
		if (!bAlready) { Note(World, TEXT("CityAttacked"), FPersonHandle(), FPersonHandle(), Event.City, Hit ? Hit->Civilization : FCivilizationHandle()); }   // 同一座城每回合只算一次
		break;
	}
	case EWorldEventKind::CityFounded:   // 编年史的「建城」不转世界事件（世界事件另记了一条「建城」）：从这里报
		Note(World, FString(TEXT("Chronicle.")) + GetChronicleKindId(EChronicleKind::CityFounded), Event.Person, FPersonHandle(), Event.City, Event.Civ);
		break;
	case EWorldEventKind::Chronicle:
	{
		const EChronicleKind Kind = static_cast<EChronicleKind>(Event.ChronicleKind);
		Note(World, FString(TEXT("Chronicle.")) + GetChronicleKindId(Kind), Event.Person, FPersonHandle(), Event.City, Event.Civ, Event.OtherCiv, Event.Id, Event.Count);
		if (Kind == EChronicleKind::CityCaptured) { Note(World, TEXT("CityCaptured"), FPersonHandle(), FPersonHandle(), Event.City, Event.Civ, Event.OtherCiv); }
		break;
	}
	case EWorldEventKind::CivMet:   // 认识新文明：听关系网络的「认识」（不自己比情报层）
		Note(World, TEXT("CivMet"), FPersonHandle(), FPersonHandle(), FCityHandle(), Event.Civ, Event.OtherCiv);
		break;
	default:
		break;
	}
	// 每种世界事件都能直接当触发点：`Event.<事件 Id>`（结婚、结义、敕令、奏章……；当事人 = Person，对方 = Other）
	if (Event.Kind != EWorldEventKind::Chronicle)
	{
		Note(World, FString(TEXT("Event.")) + GetWorldEventKindId(Event.Kind), Event.Person, Event.Other, Event.City, Event.Civ, Event.OtherCiv, Event.Id, Event.Count);
	}
}

namespace
{
	void OnStorySignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject) { Note(World, Signal, Subject); }

	/**
	 * 主角死了：细分死因、拼本朝史（不管剧情引擎开没开），开着时当场演结局那一段（触发点 `Ending`，层「结局」）。
	 * 死者这时还在注册表里；灭亡结局本身由犹格开局设（`bGameOver`），这里不管
	 */
	/** 被很多人在乎的人死了进编年史（编年史 5g「重要人物加被很多人在乎」） */
	void NoteCherished(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer)
	{
		const FPerson* P = World.GetEntities().FindPerson(Dead);
		if (!P || P->IsMonster()) { return; }
		const FStoryParams& Pa = Params();
		int32 Count = 0;
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* Q = World.GetEntities().FindPerson(H);
			if (Q && H != Dead && !Q->IsMonster() && XWBonds::GetCare(World, H, Dead) >= Pa.CherishedCareLine) { ++Count; }
		}
		if (Count < Pa.CherishedCount) { return; }
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::Cherished;
		Entry.Person = Dead;
		Entry.Civ = P->Civilization;
		Entry.Count = Count;
		if (const FPerson* K = World.GetEntities().FindPerson(Slayer)) { Entry.OtherName = K->Name; }
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	void OnStoryDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		NoteCherished(World, Dead, Slayer);
		const FPerson* Hero = World.GetEntities().FindPerson(Dead);
		if (!Hero || !Hero->bProtagonist || World.StoryState.ReignHistory.Num() > 0) { return; }
		const FName Ending = ClassifyEnding(World, Dead, Slayer, Cause);
		World.StoryState.EndingCause = Ending;
		BuildReignHistory(World, Dead, Ending, World.StoryState.ReignHistory);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Ending %s: reign history %d paragraphs"), *Ending.ToString(), World.StoryState.ReignHistory.Num());
		if (!World.bStoryEngine) { return; }
		FStoryPendingTrigger Item;
		Item.Trigger = TEXT("Ending");
		Item.Subject = Dead;
		Item.Other = Slayer;
		Item.Civ = Hero->Civilization;
		Item.Turn = World.GetCurrentTurn();
		Item.Id = Ending;
		Process(World, Item, nullptr);   // 结局按表里的先后，满足的就演（死因互斥，一局只演一段）
	}

	/** 世界事件与信号由 `XWEvents` 转来：低层不直接调剧情引擎 */
	FXWEventListenerRegistrar GStoryListener(&OnEvent, &OnStorySignal, &OnStoryDeath);

}

void Resolve(FXWWorld& World, bool bTurnStart)
{
	if (!World.bStoryEngine) { return; }
	TArray<FCandidate> Candidates;   // 碎片的候选：最后由讲故事者挑
	if (bTurnStart && HasStoriesOn(TurnStart))
	{
		FStoryPendingTrigger Start;
		Start.Trigger = TurnStart;
		Start.Turn = World.GetCurrentTurn();
		Process(World, Start, &Candidates);
	}
	// 每轮只处理开始时攒下的；这一轮里新报的（后果引起的）留到下一次结算
	const TArray<FStoryPendingTrigger> Items = MoveTemp(World.StoryState.Pending);
	World.StoryState.Pending.Reset();
	for (const FStoryPendingTrigger& Item : Items) { Process(World, Item, &Candidates); }

	// 「安排剧情」到期的：直接试那一段（不看它的触发点），这回合不满足就作废
	if (bTurnStart)
	{
		TArray<FStoryScheduled> Due;
		for (int32 I = World.StoryState.Scheduled.Num() - 1; I >= 0; --I)
		{
			if (World.StoryState.Scheduled[I].Turn <= World.GetCurrentTurn()) { Due.Insert(World.StoryState.Scheduled[I], 0); World.StoryState.Scheduled.RemoveAt(I); }
		}
		for (const FStoryScheduled& S : Due)
		{
			const FStoryDef* Story = XWStory::FindStory(S.Id);
			if (!Story || World.StoryState.Find(S.Id)) { continue; }
			FStoryPendingTrigger Item;
			Item.Trigger = Story->Trigger;
			Item.Turn = World.GetCurrentTurn();
			FStoryBinding Binding;
			if (Cast(World, *Story, Item, Binding)) { Happen(World, *Story, Binding); }   // 安排下的是前一段的后续：不经讲故事者
			else { UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Scheduled %s: conditions not met when due, dropped"), *S.Id); }
		}
	}
	PickFragments(World, Candidates);
}

FStoryBinding MakeBinding(const FXWWorld& World, const FStoryRecord& Record)
{
	FStoryBinding Binding;
	Binding.MainRole = Record.Roles.Num() > 0 ? Record.Roles[0].Role : FString();
	for (const FStoryRoleRecord& R : Record.Roles)
	{
		if (World.GetEntities().FindPerson(R.Person)) { Binding.Roles.Add(R.Role, R.Person); }
	}
	Binding.TriggerCity = Record.TriggerCity;
	Binding.TriggerCiv = Record.TriggerCiv;
	Binding.TriggerOtherCiv = Record.TriggerOtherCiv;
	Binding.TriggerId = Record.TriggerId;
	Binding.TriggerCount = Record.TriggerCount;
	return Binding;
}

void GetAwaiting(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FStoryRecord*>& Out)
{
	Out.Reset();
	for (const FStoryRecord& R : World.StoryState.Records) { if (R.bAwaitingPlayer && R.Civ == Civ) { Out.Add(&R); } }
}

EStoryChoiceResult CheckChoice(const FXWWorld& World, FCivilizationHandle Civ, const FString& Id, const TArray<int32>& Path)
{
	const FStoryRecord* Record = World.StoryState.Find(Id);
	const FStoryDef* Story = XWStory::FindStory(Id);
	if (!Record || !Story) { return EStoryChoiceResult::NoStory; }
	if (!Record->bAwaitingPlayer) { return EStoryChoiceResult::NotAwaiting; }
	if (Record->Civ != Civ) { return EStoryChoiceResult::NotYourStory; }
	TArray<int32> Choices;
	return Walk(World, *Story, MakeBinding(World, *Record), &Path, Choices) ? EStoryChoiceResult::Ok : EStoryChoiceResult::BadPath;
}

EStoryChoiceResult Choose(FXWWorld& World, FCivilizationHandle Civ, const FString& Id, const TArray<int32>& Path)
{
	const EStoryChoiceResult Check = CheckChoice(World, Civ, Id, Path);
	if (Check != EStoryChoiceResult::Ok) { return Check; }
	FStoryRecord* Record = FindMutable(World, Id);
	Record->Choices = Path;
	Record->bByPlayer = true;
	Record->bAwaitingPlayer = false;
	const FStoryBinding Binding = MakeBinding(World, *Record);
	TArray<int32> Walked;
	Walk(World, *XWStory::FindStory(Id), Binding, &Path, Walked, &World);   // 后果
	UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Player choices for %s: %d"), *Id, Path.Num());
	return EStoryChoiceResult::Ok;
}

void AutoChooseAwaiting(FXWWorld& World)
{
	for (FStoryRecord& Record : World.StoryState.Records)
	{
		if (!Record.bAwaitingPlayer) { continue; }
		Record.bAwaitingPlayer = false;
		if (const FStoryDef* Story = XWStory::FindStory(Record.Id))
		{
			const TArray<int32> Choices = PlayAsAI(World, *Story, MakeBinding(World, Record), false);   // 后果在这里执行
			if (FStoryRecord* Again = FindMutable(World, Record.Id)) { Again->Choices = Choices; }
		}
		UE_LOG(LogXWCore, Log, TEXT("[XW.Story] %s: player did not choose; first option chosen on turn advance"), *Record.Id);
	}
}

void ListRoutes(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, int32 Max, TArray<FStoryRoute>& Out)
{
	Out.Reset();
	// 深搜：(页, 已选的路径, 已选的原文)；同 Walk 的走法
	struct FStep { int32 Page; TArray<int32> Path; TArray<FString> Texts; };
	TArray<FStep> Stack;
	Stack.Add({ 0, {}, {} });
	while (Stack.Num() > 0 && Out.Num() < Max)
	{
		FStep Step = Stack.Pop();
		int32 Page = Step.Page;
		TArray<int32> Visible;
		for (int32 Guard = 0; Guard < 64 && Story.Pages.IsValidIndex(Page); ++Guard)
		{
			XWStory::GetVisibleOptions(World, Story.Pages[Page], Binding, Visible);
			if (Visible.Num() > 0) { break; }
			++Page;
		}
		if (!Story.Pages.IsValidIndex(Page) || Visible.Num() == 0 || Step.Path.Num() >= 64)   // 走到头了
		{
			Out.Add({ Step.Path, FString::Join(Step.Texts, TEXT(" → ")) });
			continue;
		}
		for (int32 V = Visible.Num() - 1; V >= 0; --V)   // 倒着压栈：先出来的是表里靠前的
		{
			const FStoryOption& Option = Story.Pages[Page].Options[Visible[V]];
			FStep Next;
			Next.Path = Step.Path;
			Next.Path.Add(Visible[V] + 1);
			Next.Texts = Step.Texts;
			Next.Texts.Add(XWStory::FormatText(World, Option.Text, Binding));
			if (Option.Action == TEXT("Close") || Option.Action == TEXT("SkipOpening")) { Next.Page = INDEX_NONE; }
			else
			{
				const int32 Target = XWStory::FindPage(Story, Option.Goto);
				Next.Page = Target != INDEX_NONE ? Target : Page + 1;
			}
			Stack.Add(MoveTemp(Next));
		}
	}
}

FString DescribeChoices(const FXWWorld& World, const FStoryRecord& Record)
{
	const FStoryDef* Story = XWStory::FindStory(Record.Id);
	if (!Story || Record.Choices.Num() == 0) { return FString(); }
	const FStoryBinding Binding = MakeBinding(World, Record);
	TArray<FString> Texts;
	int32 Page = 0;
	for (int32 Guard = 0; Guard < 64 && Story->Pages.IsValidIndex(Page) && Texts.Num() < Record.Choices.Num(); ++Guard)   // 同 Walk：跟着记下的路径走
	{
		const FStoryPage& P = Story->Pages[Page];
		if (P.Options.Num() == 0) { ++Page; continue; }
		const int32 Pick = Record.Choices[Texts.Num()] - 1;
		if (!P.Options.IsValidIndex(Pick)) { break; }   // 剧情表改过，对不上了
		const FStoryOption& Option = P.Options[Pick];
		Texts.Add(XWStory::FormatText(World, Option.Text, Binding));
		if (Option.Action == TEXT("Close") || Option.Action == TEXT("SkipOpening")) { break; }
		const int32 Target = XWStory::FindPage(*Story, Option.Goto);
		Page = Target != INDEX_NONE ? Target : Page + 1;
	}
	return FString::Join(Texts, TEXT(" → "));
}

const FStoryRecord* FindRecord(const FXWWorld& World, const FString& Id)
{
	return World.StoryState.Find(Id);
}

void DescribeRecords(const FXWWorld& World, int32 Count, TArray<FString>& OutLines)
{
	const TArray<FStoryRecord>& Records = World.StoryState.Records;
	OutLines.Add(FString::Printf(TEXT("Story records: %d (pending triggers %d)"), Records.Num(), World.StoryState.Pending.Num()));
	for (int32 I = FMath::Max(0, Records.Num() - FMath::Max(1, Count)); I < Records.Num(); ++I)
	{
		const FStoryRecord& R = Records[I];
		TArray<FString> Roles;
		for (const FStoryRoleRecord& Role : R.Roles) { Roles.Add(FString::Printf(TEXT("%s=%s"), *Role.Role, *Role.Name)); }
		TArray<FString> Choices;
		for (int32 C : R.Choices) { Choices.Add(FString::FromInt(C)); }
		const FCivilization* Civ = World.GetEntities().FindCivilization(R.Civ);
		const FString Chosen = R.bAwaitingPlayer ? FString(TEXT("(waiting for the player)"))
			: FString::Printf(TEXT("%s%s"), Choices.Num() > 0 ? *FString::Join(Choices, TEXT(" -> ")) : TEXT("(no choice)"), R.bByPlayer ? TEXT(" (player)") : TEXT(""));
		OutLines.Add(FString::Printf(TEXT("  turn %d %s%s | %s | chose %s | %s"), R.Turn, *R.Id, Civ ? *FString::Printf(TEXT(" (%s)"), *Civ->Name) : TEXT(""),
			Roles.Num() > 0 ? *FString::Join(Roles, TEXT(", ")) : TEXT("no roles"), *Chosen, *R.Summary));
	}
}

// --- 讲故事者 -------------------------------------------------

namespace
{
	/** 处境的那一截：窗口里本国死了几个重要人物、丢了几座城、现在打不打仗 */
	float GetSituation(const FXWWorld& World, FCivilizationHandle Civ, int32 From, FString* OutWhy = nullptr)
	{
		const FStoryParams& P = Params();
		int32 Deaths = 0, Lost = 0;
		const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
		for (int32 I = Entries.Num() - 1; I >= 0 && Entries[I].Turn >= From; --I)
		{
			const FChronicleEntry& E = Entries[I];
			if (E.Kind == EChronicleKind::NotableDied && E.Civ == Civ) { ++Deaths; }
			if (E.Kind == EChronicleKind::CityCaptured && E.OtherCiv == Civ) { ++Lost; }
		}
		bool bWar = false;
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Other : Civs) { bWar = bWar || (Other != Civ && XWRelations::IsAtWar(World.GetEntities(), Civ, Other)); }
		float T = FMath::Min(Deaths * P.DeathTension, P.DeathTensionMax) + Lost * P.LostCityTension + (bWar ? P.WarTension : 0.0f);
		if (Deaths == 0 && Lost == 0 && !bWar) { T += P.CalmTension; }
		if (OutWhy) { *OutWhy = FString::Printf(TEXT("deaths %d, cities lost %d, at war %d"), Deaths, Lost, bWar ? 1 : 0); }
		return T;
	}

	/** 窗口里这个文明发生过的碎片的张力之和（记录里抄下的张力） */
	float GetFragmentTension(const FXWWorld& World, FCivilizationHandle Civ, int32 From)
	{
		float T = 0.0f;
		for (int32 I = World.StoryState.Records.Num() - 1; I >= 0 && World.StoryState.Records[I].Turn >= From; --I)
		{
			if (World.StoryState.Records[I].Civ == Civ) { T += World.StoryState.Records[I].Tension; }
		}
		return T;
	}
}

float GetTension(const FXWWorld& World, FCivilizationHandle Civ)
{
	const int32 From = World.GetCurrentTurn() - FMath::Max(1, Params().TensionWindow) + 1;
	return GetFragmentTension(World, Civ, From) + GetSituation(World, Civ, From);
}

float GetTargetTension(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FStoryParams& P = Params();
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	const float Amplitude = FMath::Clamp(P.AmplitudeBase + P.AmplitudePerCity * FMath::Max(0, Cities.Num() - 1), 0.0f, P.AmplitudeMax);
	return Amplitude * FMath::Sin(2.0f * PI * World.GetCurrentTurn() / static_cast<float>(FMath::Max(1, P.Period)));
}

int32 GetWantedDirection(const FXWWorld& World, FCivilizationHandle Civ)
{
	const float Gap = GetTargetTension(World, Civ) - GetTension(World, Civ);
	const float Deadband = Params().Deadband;
	return Gap > Deadband ? 1 : Gap < -Deadband ? -1 : 0;
}

void DescribeTeller(const FXWWorld& World, FCivilizationHandle Civ, TArray<FString>& OutLines)
{
	const FStoryParams& P = Params();
	const int32 From = World.GetCurrentTurn() - FMath::Max(1, P.TensionWindow) + 1;
	FString Why;
	const float Situation = GetSituation(World, Civ, From, &Why);
	const float Fragments = GetFragmentTension(World, Civ, From);
	const int32 Want = GetWantedDirection(World, Civ);
	OutLines.Add(FString::Printf(TEXT("Storyteller turn %d: tension %.1f (fragments %.1f + situation %.1f: %s), target %.1f, wants %s"), World.GetCurrentTurn(),
		Fragments + Situation, Fragments, Situation, *Why, GetTargetTension(World, Civ), Want > 0 ? TEXT("pressure") : Want < 0 ? TEXT("relief") : TEXT("either")));
	for (int32 I = World.StoryState.Records.Num() - 1; I >= 0 && World.StoryState.Records[I].Turn >= From; --I)
	{
		const FStoryRecord& R = World.StoryState.Records[I];
		if (R.Civ == Civ && R.Tension != 0) { OutLines.Add(FString::Printf(TEXT("  turn %d %s tension %+d"), R.Turn, *R.Id, R.Tension)); }
	}
}

// --- 标签 -----------------------------------------------------------------------

bool HasTag(const FXWWorld& World, FPersonHandle Person, FName Tag)
{
	return World.StoryState.Tags.ContainsByPredicate([Person, Tag](const FStoryTag& T) { return T.Person == Person && T.Tag == Tag; });
}

void GetTags(const FXWWorld& World, FPersonHandle Person, TArray<FName>& Out)
{
	Out.Reset();
	for (const FStoryTag& T : World.StoryState.Tags) { if (T.Person == Person) { Out.Add(T.Tag); } }
}

void AddTag(FXWWorld& World, FPersonHandle Person, FName Tag)
{
	if (!Person.IsSet() || Tag.IsNone() || HasTag(World, Person, Tag)) { return; }
	FStoryTag& T = World.StoryState.Tags.AddDefaulted_GetRef();
	T.Person = Person;
	T.Tag = Tag;
}

// --- 结局与本朝史 -----------------------------------------------------------------

FName ClassifyEnding(const FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
{
	if (Cause == TEXT("SacrificeWilling")) { return TEXT("Sacrifice"); }   // 心甘情愿被献上也是献祭
	if (!Cause.IsNone()) { return Cause; }   // 老死、献祭、被刺杀、被篡位：杀他的地方自己写了
	const FPerson* Hero = World.GetEntities().FindPerson(Dead);
	const FPerson* Killer = World.GetEntities().FindPerson(Slayer);
	if (!Killer) { return TEXT("Other"); }
	const bool bWar = Killer->IsMonster() || (Hero && Hero->Civilization.IsSet() && Killer->Civilization.IsSet()
		&& XWRelations::IsAtWar(World.GetEntities(), Hero->Civilization, Killer->Civilization));
	return bWar ? FName(TEXT("Battle")) : FName(TEXT("Slain"));   // 战死：死在交战里（怪物、交战国的人）
}

namespace
{
	/** 世界尽头的结局（不是主角死）：卷首语、终局段、收尾按它换 */
	bool IsWorldEnd(FName Cause)
	{
		return Cause == FName(TEXT("YogMadness")) || Cause == FName(TEXT("AzathothWakes")) || Cause == FName(TEXT("ShubSlain"));
	}
}

void OnWorldEnd(FXWWorld& World)
{
	if (!World.bGameOver || !IsWorldEnd(World.EndingCause) || World.StoryState.ReignHistory.Num() > 0) { return; }
	World.StoryState.EndingCause = World.EndingCause;
	BuildReignHistory(World, World.GetProtagonist(), World.EndingCause, World.StoryState.ReignHistory);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Ending %s: reign history %d paragraphs"), *World.EndingCause.ToString(), World.StoryState.ReignHistory.Num());
}

namespace
{
	/** 一个时代留哪几件大事（按先后排）：分量高的先进；装不下的那一档在这一时代里均匀挑，同分量不只取最早的几条 */
	void PickEraLines(const TArray<FChronicleEntry>& Entries, int32 Limit, TArray<int32>& Lines)
	{
		Limit = FMath::Max(1, Limit);
		if (Lines.Num() > Limit)
		{
			TArray<int32> ByWeight = Lines;
			ByWeight.StableSort([&Entries](int32 A, int32 B) { return XWChronicle::GetImportance(Entries[A]) > XWChronicle::GetImportance(Entries[B]); });
			const int32 Cut = XWChronicle::GetImportance(Entries[ByWeight[Limit - 1]]);
			TArray<int32> Keep, Tier;
			for (int32 I : Lines)
			{
				const int32 W = XWChronicle::GetImportance(Entries[I]);
				if (W > Cut) { Keep.Add(I); } else if (W == Cut) { Tier.Add(I); }
			}
			const int32 Room = Limit - Keep.Num();
			for (int32 K = 0; K < Room; ++K) { Keep.Add(Tier[Room == 1 ? 0 : K * (Tier.Num() - 1) / (Room - 1)]); }
			Lines = MoveTemp(Keep);
		}
		Lines.Sort();
	}
}

void GetReignRows(const FXWWorld& World, FCivilizationHandle Civ, TArray<FReignRow>& Out)
{
	Out.Reset();
	const FStoryParams& P = Params();
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	auto Flush = [&](int32 Era, TArray<int32>& Lines)
	{
		if (Lines.Num() == 0) { return; }
		PickEraLines(Entries, P.HistoryLinesPerEra, Lines);
		for (int32 I : Lines) { FReignRow R; R.Entry = I; R.Era = Era; R.bMajor = XWChronicle::GetImportance(Entries[I]) >= 3; Out.Add(R); }
		Lines.Reset();
	};
	int32 Era = 0;
	TArray<int32> Lines;
	for (int32 I = 0; I < Entries.Num(); ++I)
	{
		const FChronicleEntry& E = Entries[I];
		if (E.Kind == EChronicleKind::EraChanged) { Flush(Era, Lines); Era = E.Count; continue; }
		if (!XWChronicle::GetKindInfo(E.Kind).bDigest || !XWChronicle::IsVisibleTo(E, Civ)) { continue; }
		if (XWChronicle::GetImportance(E) >= 2 || E.Civ == Civ) { Lines.Add(I); }
	}
	Flush(Era, Lines);
}

void GetWorldSummary(const FXWWorld& World, FCivilizationHandle Civ, FWorldSummary& Out)
{
	Out = FWorldSummary();
	const FChronicle& C = World.GetChronicle();
	Out.InnerLiftedTurn = World.YogBarrier.bLifted ? World.YogBarrier.LiftedTurn : INDEX_NONE;
	Out.bOuterOpen = World.YogBarrier.bOuterOpen;
	for (const FChronicleEntry& E : C.GetEntries())
	{
		if (E.Kind == EChronicleKind::YogMadness && World.YogBarrier.bOuterLifted) { Out.OuterLiftedTurn = E.Turn; }
		if (E.Kind == EChronicleKind::Promoted && E.Count == static_cast<int32>(ESequenceRank::QuasiGod)) { ++Out.QuasiEver; Out.QuasiOurs += E.Civ == Civ; }
	}
	Out.OuterLanded = C.CountOf(EChronicleKind::OuterLanded);
	Out.OuterSlain = C.CountOf(EChronicleKind::OuterSlain);
	Out.OldOneBound = C.CountOf(EChronicleKind::OldOneBound);
	Out.QuasiLive = XWEra::CountLiveQuasiGods(World);
	Out.GodWars = C.CountOf(EChronicleKind::OuterSlain) + C.CountOf(EChronicleKind::GodWarFailed) + C.CountOf(EChronicleKind::ShubSlain) + C.CountOf(EChronicleKind::ShubExpeditionLost);
	Out.CivsFell = C.CountOf(EChronicleKind::CivilizationFell);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	Out.OurCities = Cities.Num();
	if (const FCivilization* CivData = World.GetEntities().FindCivilization(Civ)) { Out.OurPeople = CivData->People.Num(); }
}

/** 本朝史一段：主角身边的人（在乎他最深的几个，活着的） */
static void AppendCloseCircle(const FXWWorld& World, FPersonHandle Hero, const FStoryParams& P, TArray<FString>& OutParagraphs)
{
	if (Hero.IsSet())
	{
		TArray<TPair<float, FPersonHandle>> Close;
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* Q = World.GetEntities().FindPerson(H);
			if (!Q || H == Hero || Q->IsMonster()) { continue; }
			const float Care = XWBonds::GetCare(World, H, Hero);
			if (Care > 0.0f) { Close.Emplace(Care, H); }
		}
		Close.StableSort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key > B.Key; });
		if (Close.Num() > 0)
		{
			FString Text = XWText::Str(TEXT("Reign.CloseHead"));
			for (int32 I = 0; I < FMath::Min(Close.Num(), P.HistoryClosePeople); ++I)
			{
				const FPerson* Q = World.GetEntities().FindPerson(Close[I].Value);
				Text += TEXT("\n") + XWText::Fmt(TEXT("Reign.Close"), TEXT("Name"), FText::FromString(Q->Name), TEXT("Rank"), FText::FromString(GetSequenceRankName(Q->Rank)),
					TEXT("Age"), XWText::Int(Q->Age), TEXT("Care"), XWText::Int(FMath::RoundToInt(Close[I].Key)));
			}
			OutParagraphs.Add(Text);
		}
	}
}

/** 本朝史末段：留下的世界（各国、诸神）；世界归于虚无时补一句再没有人记史 */
static void AppendWorldLeft(const FXWWorld& World, bool bLast, TArray<FString>& OutParagraphs)
{
	FString Text = XWText::Str(bLast ? TEXT("Reign.WorldHeadLast") : TEXT("Reign.WorldHead"));
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle C : Civs)
	{
		const FCivilization* Data = World.GetEntities().FindCivilization(C);
		if (!Data) { continue; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(C, Cities);
		const FPerson* Ruler = World.GetEntities().FindPerson(World.GetRulerOf(C));
		const FGod* God = World.GetGods().Find(Data->PrimaryGod);
		Text += TEXT("\n") + XWText::Fmt(TEXT("Reign.WorldCiv"), TEXT("Civ"), FText::FromString(Data->Name), TEXT("Cities"), XWText::Int(Cities.Num()),
			TEXT("Ruler"), FText::FromString(Ruler && !Ruler->bProtagonist ? Ruler->Name : XWText::Str(TEXT("Reign.NoRuler"))),
			TEXT("God"), FText::FromString(God ? God->Name : XWText::Str(TEXT("Reign.NoGod"))));
	}
	TArray<FString> Elders;
	World.GetGods().ForEachGod([&Elders](FGodHandle, const FGod& G) { if (G.State == EGodState::Elder) { Elders.Add(G.Name); } });
	Text += TEXT("\n") + (Elders.Num() > 0 ? XWText::Fmt(TEXT("Reign.Elders"), TEXT("Gods"), FText::FromString(FString::Join(Elders, *XWText::Str(TEXT("Common.ListSep"))))) : XWText::Str(TEXT("Reign.NoElders")));
	OutParagraphs.Add(Text);
	if (bLast) { OutParagraphs.Add(XWText::Str(TEXT("Reign.NoMoreHistory"))); }
}

void BuildReignHistory(const FXWWorld& World, FPersonHandle Hero, FName Cause, TArray<FString>& OutParagraphs)
{
	const bool bWorldEnd = IsWorldEnd(Cause);
	const bool bLast = Cause == FName(TEXT("YogMadness")) || Cause == FName(TEXT("AzathothWakes"));   // 世界归于虚无：此后再没有人记史
	OutParagraphs.Reset();
	const FStoryParams& P = Params();
	const FPerson* HeroPerson = World.GetEntities().FindPerson(Hero);
	const FCivilizationHandle Civ = HeroPerson ? HeroPerson->Civilization : XWYogStart::FindYogCivilization(World);
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	const FString HeroName = HeroPerson ? HeroPerson->Name : FString();
	const FString CivName = CivData ? CivData->Name : FString();
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();

	OutParagraphs.Add(XWText::Fmt(TEXT("Reign.Title"), TEXT("Civ"), FText::FromString(CivName)));
	OutParagraphs.Add(XWText::Str(*(FString(TEXT("Reign.Opening.")) + (bWorldEnd ? Cause.ToString() : FString(TEXT("HeroDeath"))))));   // 卷首语

	// 开国
	const FChronicleEntry* Founding = Entries.FindByPredicate([Civ](const FChronicleEntry& E) { return E.Kind == EChronicleKind::CityFounded && E.Civ == Civ; });
	OutParagraphs.Add(Founding
		? XWText::Fmt(TEXT("Reign.Founding"), TEXT("Year"), XWText::Int(Founding->Turn / FMath::Max(1, World.AgingParams.TurnsPerYear)), TEXT("Hero"), FText::FromString(HeroName), TEXT("City"), FText::FromString(Founding->SubjectName), TEXT("Civ"), FText::FromString(CivName))
		: XWText::Fmt(TEXT("Reign.FoundingUnknown"), TEXT("Hero"), FText::FromString(HeroName), TEXT("Civ"), FText::FromString(CivName)));

	// 每个时代的大事：进大事记、本国看得到的；重要度 2 以上，或本国自己的事。按重要度留前几件，再按先后排
	auto FlushEra = [&](int32 Era, TArray<int32>& Lines)
	{
		if (Lines.Num() == 0) { return; }
		PickEraLines(Entries, P.HistoryLinesPerEra, Lines);
		FString Text = XWText::Fmt(TEXT("Reign.Era"), TEXT("Era"), FText::FromString(GetEraName(static_cast<EEra>(FMath::Clamp(Era, 0, static_cast<int32>(EEra::Num) - 1)))));
		for (int32 I : Lines) { Text += TEXT("\n") + XWChronicle::Describe(Entries[I]); }
		OutParagraphs.Add(Text);
		Lines.Reset();
	};
	int32 Era = 0;
	TArray<int32> Lines;
	for (int32 I = 0; I < Entries.Num(); ++I)
	{
		const FChronicleEntry& E = Entries[I];
		if (E.Kind == EChronicleKind::EraChanged) { FlushEra(Era, Lines); Era = E.Count; continue; }
		if (!XWChronicle::GetKindInfo(E.Kind).bDigest || !XWChronicle::IsVisibleTo(E, Civ)) { continue; }
		if (XWChronicle::GetImportance(E) >= 2 || E.Civ == Civ) { Lines.Add(I); }
	}
	FlushEra(Era, Lines);

	AppendCloseCircle(World, Hero, P, OutParagraphs);

	// 终局：主角死按死因；世界尽头按结局
	const int32 Year = World.GetCurrentTurn() / FMath::Max(1, World.AgingParams.TurnsPerYear);
	const FString EndKey = (bWorldEnd ? FString(TEXT("Reign.End.")) : FString(TEXT("Reign.Death."))) + Cause.ToString();
	OutParagraphs.Add(XWText::Fmt(XWText::Has(*EndKey) ? *EndKey : TEXT("Reign.Death.Other"), TEXT("Hero"), FText::FromString(HeroName), TEXT("Year"), XWText::Int(Year),
		TEXT("Count"), XWText::Int(XWOuterGods::CountAwakeOnEarth(World))));

	AppendWorldLeft(World, bLast, OutParagraphs);
}

} // namespace XWStoryEngine

namespace XWStoryEngine
{
	namespace { FAIReaders& Readers() { static FAIReaders R; return R; } }
	void SetAIReaders(const FAIReaders& In) { Readers() = In; }
	const FAIReaders& GetAIReaders() { return Readers(); }
}
