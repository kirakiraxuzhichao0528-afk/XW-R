// Copyright Epic Games, Inc. All Rights Reserved.

#include "Story/StoryEngine.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Experience.h"
#include "World/Items.h"
#include "World/ResourceTypes.h"
#include "Story/StoryTable.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/Rules.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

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
	Ar << State.Records << State.Pending << State.Scheduled << State.Acquaintances;
	if (Ar.IsLoading()) { State.RebuildIndex(); }
	return Ar;
}

namespace XWStoryEngine
{
namespace
{
	const TCHAR* TurnStart = TEXT("TurnStart");
	const TCHAR* MetCivilization = TEXT("MetCiv");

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

	/** 执行一条后果（A-3g）。人不在了跳过并记一行 */
	void ApplyEffect(FXWWorld& World, const FStoryDef& Story, const FStoryEffect& E, const FStoryBinding& Binding)
	{
		const TArray<FString>& A = E.Args;
		UE_LOG(LogTemp, Log, TEXT("[XW.Story] %s effect: %s"), *Story.Id, *E.Text);
		if (E.Name == TEXT("AddClamor")) { World.PendingStoryClamor += FCString::Atof(*A[0]); return; }
		if (E.Name == TEXT("ScheduleStory"))
		{
			FStoryScheduled& S = World.StoryState.Scheduled.AddDefaulted_GetRef();
			S.Id = A[0];
			S.Turn = World.GetCurrentTurn() + FMath::Max(0, FCString::Atoi(*A[1]));
			return;
		}
		const FPersonHandle Who = Binding.Roles.FindRef(E.Who);
		FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { UE_LOG(LogTemp, Log, TEXT("[XW.Story] %s effect \"%s\": %s is gone, skipped"), *Story.Id, *E.Text, *E.Who); return; }
		FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		if (E.Name == TEXT("AddExperience"))
		{
			if (const FExperienceDef* Def = XWExperience::FindById(FName(*A[0]))) { XWExperience::Record(World, Who, *Def, FPersonHandle(), FCityHandle(), P->Civilization); }
		}
		else if (E.Name == TEXT("ModifyAttribute"))
		{
			for (int32 I = 0; I < (int32)EAttribute::Num; ++I) { if (A[0] == GetAttributeId((EAttribute)I)) { P->Attributes.AddBonus((EAttribute)I, ParseSigned(A[1])); } }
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
		else if (E.Name == TEXT("GiveAppeasement"))
		{
			EAppeasementTier Tier = EAppeasementTier::Common;
			const FCityHandle Capital = World.GetCities().GetCapitalOf(P->Civilization);
			const FAppeasementKindDef* Kind = A.IsValidIndex(1) ? XWAppeasementKinds::Find(FName(*A[1])) : nullptr;
			if (!Kind && XWAppeasementKinds::GetAll().Num() > 0) { Kind = &XWAppeasementKinds::GetAll()[0]; }
			const bool bRoll = A[0] == TEXT("Roll");   // 按难度 1 那一行的权重投（第一版落地 L5d；原按当前时代）
			if (bRoll) { Tier = XWAppeasement::RollTier(1, World.GetRandom(EXWRandom::Exploration)); }
			if (Capital.IsSet() && Kind && (bRoll || XWData::FindEnumByName(A[0], &GetAppeasementTierId, Tier)))
			{
				FItemInstance Item = XWAppeasement::MakeAtTier(Kind->Id, Tier);
				Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);   // 理性从犹格池划（同开发命令发放）
				XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::InCity(Capital));
			}
		}
		else if (E.Name == TEXT("ModifyOpinion"))
		{
			const FPerson* Other = World.GetEntities().FindPerson(Binding.Roles.FindRef(A[0]));
			if (Other) { XWDiplomacy::AddStoryOpinion(World, P->Civilization, Other->Civilization, ParseSigned(A[1])); }
		}
	}

	/**
	 * 顺着跳页走一遍：每次抉择用 Path 里的下一个（从 1 数，按表里的先后）；Path 为空指针 = AI，选第一个能看到的。
	 * 走得通返回 true，OutChoices 是走过的每次抉择；玩家的路径要正好用完、每次都是看得到的选项
	 */
	bool Walk(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, const TArray<int32>* Path, TArray<int32>& OutChoices, FXWWorld* ApplyTo = nullptr)
	{
		OutChoices.Reset();
		int32 Page = 0;
		for (int32 Guard = 0; Guard < 64 && Story.Pages.IsValidIndex(Page); ++Guard)
		{
			TArray<int32> Visible;
			XWStory::GetVisibleOptions(World, Story.Pages[Page], Binding, Visible);
			if (Visible.Num() == 0) { ++Page; continue; }
			int32 Pick = Visible[0];
			if (Path)
			{
				if (!Path->IsValidIndex(OutChoices.Num())) { return false; }   // 少了一次抉择
				Pick = (*Path)[OutChoices.Num()] - 1;
				if (!Visible.Contains(Pick)) { return false; }   // 选了看不到的
			}
			const FStoryOption& Option = Story.Pages[Page].Options[Pick];
			OutChoices.Add(Pick + 1);
			if (ApplyTo) { for (const FStoryEffect& Effect : Option.Effects) { ApplyEffect(*ApplyTo, Story, Effect, Binding); } }   // 后果（A-3g）
			if (Option.Action == TEXT("Close") || Option.Action == TEXT("SkipOpening")) { break; }
			const int32 Target = XWStory::FindPage(Story, Option.Goto);
			Page = Target != INDEX_NONE ? Target : Page + 1;
		}
		return !Path || OutChoices.Num() == Path->Num();   // 多了也不行
	}

	/** AI 走一遍并执行后果 */
	TArray<int32> PlayAsAI(FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding)
	{
		TArray<int32> Choices;
		Walk(World, Story, Binding, nullptr, Choices, &World);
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
		Record.Summary = XWStory::FormatText(World, Story.Summary.IsEmpty() ? (Story.Pages.Num() > 0 ? Story.Pages[0].Text : FString()) : Story.Summary, Binding);
		const bool bPlayer = World.IsPlayerControlled(Record.Civ);
		if (bPlayer) { Record.bAwaitingPlayer = true; }   // 玩家的：等玩家选（A-3f2），回合推进时还没选就替选第一项
		// 开着大模型（A-3i）：主角色有文明、本人还在，就等下回合由他本人选
		const bool bModelCandidate = !bPlayer && World.bModelPicksStories && Record.Civ.IsSet() && Record.Roles.Num() > 0
			&& World.GetEntities().FindPerson(Record.Roles[0].Person) != nullptr;
		const FString Id = Record.Id;
		World.StoryState.RecordIndex.Add(Record.Id, World.StoryState.Records.Num());
		UE_LOG(LogTemp, Log, TEXT("[XW.Story] Turn %d %s happened: %s"), Record.Turn, *Record.Id, *Record.Summary);
		World.StoryState.Records.Add(MoveTemp(Record));
		if (bPlayer) { return; }
		if (bModelCandidate)   // 只有一条路线（没有真的抉择）就不问
		{
			TArray<FStoryRoute> Routes;
			ListRoutes(World, Story, Binding, 2, Routes);
			if (Routes.Num() >= 2)
			{
				if (FStoryRecord* Added = FindMutable(World, Id)) { Added->bAwaitingModel = true; }
				UE_LOG(LogTemp, Log, TEXT("[XW.Story] %s waits for the model to choose (next turn)"), *Id);
				return;
			}
		}
		// 先记下（算发生过）再走：后果里可能安排后续剧情（A-3g）
		const TArray<int32> Choices = PlayAsAI(World, Story, Binding);
		if (FStoryRecord* Added = FindMutable(World, Id)) { Added->Choices = Choices; }
	}

	/** 等大模型选的、而且是上回合或更早发生的（A-3i）：这一轮还没答上，替它选第一项 */
	void AutoChooseModelOverdue(FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		for (int32 I = 0; I < World.StoryState.Records.Num(); ++I)
		{
			const FStoryRecord& Record = World.StoryState.Records[I];
			if (!Record.bAwaitingModel || Record.Turn >= Turn) { continue; }
			const FString Id = Record.Id;
			World.StoryState.Records[I].bAwaitingModel = false;
			if (const FStoryDef* Story = XWStory::FindStory(Id))
			{
				const TArray<int32> Choices = PlayAsAI(World, *Story, MakeBinding(World, World.StoryState.Records[I]));
				if (FStoryRecord* Again = FindMutable(World, Id)) { Again->Choices = Choices; }
			}
			UE_LOG(LogTemp, Log, TEXT("[XW.Story] %s: the model did not answer; first option chosen"), *Id);
		}
	}

	/** 一个触发：这个触发点上还没发生过的剧情按表里的先后一段段试 */
	void Process(FXWWorld& World, const FStoryPendingTrigger& Item)
	{
		TArray<const FStoryDef*> Stories;
		XWStory::GetStoriesByTrigger(Item.Trigger, Stories);
		TArray<FString> Ids;
		for (const FStoryDef* S : Stories) { if (S->Kind != EStoryKind::Notice) { Ids.Add(S->Id); } }
		for (const FString& Id : Ids)
		{
			const FStoryDef* Story = XWStory::FindStory(Id);
			if (!Story || World.StoryState.Find(Id)) { continue; }   // 剧情都是唯一的
			FStoryBinding Binding;
			if (Cast(World, *Story, Item, Binding)) { Happen(World, *Story, Binding); }
		}
	}

	/** 各文明认识的文明（情报到 L1 以上）有没有新增：有就报「认识新文明」，主角色从世界里挑 */
	void CheckAcquaintances(FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		TArray<FStoryAcquaintance> Next;
		TArray<TPair<FCivilizationHandle, FCivilizationHandle>> NewPairs;
		for (FCivilizationHandle Civ : Civs)
		{
			FStoryAcquaintance& Now = Next.AddDefaulted_GetRef();
			Now.Civ = Civ;
			for (FCivilizationHandle Other : Civs)
			{
				if (Other != Civ && XWDiplomacy::GetIntelLevel(World, Civ, Other) > EIntelLayer::Geography) { Now.Known.Add(Other); }
			}
			const FStoryAcquaintance* Before = World.StoryState.Acquaintances.FindByPredicate([Civ](const FStoryAcquaintance& A) { return A.Civ == Civ; });
			for (FCivilizationHandle Other : Now.Known)
			{
				if (Before && !Before->Known.Contains(Other)) { NewPairs.Emplace(Civ, Other); }   // 文明刚出现那一回合不算（没有「以前」可比）
			}
		}
		World.StoryState.Acquaintances = MoveTemp(Next);
		for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : NewPairs)   // 每认识一对报一次（A-3g：带上双方文明）
		{
			Note(World, MetCivilization, FPersonHandle(), FPersonHandle(), FCityHandle(), Pair.Key, Pair.Value);
		}
	}
}

void Reset(FXWWorld& World, int32 Seed)
{
	World.StoryState = FStoryState();
	World.StoryState.Stream.Initialize(Seed ^ 0x5701A1);
}

void Note(FXWWorld& World, const FString& Trigger, FPersonHandle Subject, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ, FCivilizationHandle OtherCiv)
{
	if (!World.bStoryEngine || !HasStoriesOn(Trigger)) { return; }   // 场景测试默认关（A-3g2）   // 没有剧情挂在上面：不记（长跑表里没有碎片剧情时什么都不攒）
	FStoryPendingTrigger& Item = World.StoryState.Pending.AddDefaulted_GetRef();
	Item.Trigger = Trigger;
	Item.Subject = Subject;
	Item.Other = Other;
	Item.City = City;
	Item.Civ = Civ;
	Item.OtherCiv = OtherCiv;
	Item.Turn = World.GetCurrentTurn();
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
	case EWorldEventKind::CityFounded:   // 编年史的「建城」不转世界事件（世界事件另记了一条「建城」）：从这里报（A-3g2 补）
		Note(World, FString(TEXT("Chronicle.")) + GetChronicleKindId(EChronicleKind::CityFounded), Event.Person, FPersonHandle(), Event.City, Event.Civ);
		break;
	case EWorldEventKind::Chronicle:
	{
		const EChronicleKind Kind = (EChronicleKind)Event.ChronicleKind;
		Note(World, FString(TEXT("Chronicle.")) + GetChronicleKindId(Kind), Event.Person, FPersonHandle(), Event.City, Event.Civ, Event.OtherCiv);
		if (Kind == EChronicleKind::CityCaptured) { Note(World, TEXT("CityCaptured"), FPersonHandle(), FPersonHandle(), Event.City, Event.Civ, Event.OtherCiv); }
		break;
	}
	default:
		break;
	}
}

namespace
{
	void OnStorySignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject) { Note(World, Signal, Subject); }

	/** 世界事件与信号由 `XWEvents` 转来（解耦 J2）：低层不直接调剧情引擎 */
	FXWEventListenerRegistrar GStoryListener(&OnEvent, &OnStorySignal);
}

void Resolve(FXWWorld& World, bool bTurnStart)
{
	if (!World.bStoryEngine) { return; }
	if (bTurnStart) { AutoChooseModelOverdue(World); }   // A-3i：上回合等大模型的，这回合没答上
	CheckAcquaintances(World);
	if (bTurnStart && HasStoriesOn(TurnStart))
	{
		FStoryPendingTrigger Start;
		Start.Trigger = TurnStart;
		Start.Turn = World.GetCurrentTurn();
		Process(World, Start);
	}
	// 每轮只处理开始时攒下的；这一轮里新报的（后果引起的）留到下一次结算
	const TArray<FStoryPendingTrigger> Items = MoveTemp(World.StoryState.Pending);
	World.StoryState.Pending.Reset();
	for (const FStoryPendingTrigger& Item : Items) { Process(World, Item); }

	// 「安排剧情」到期的（A-3g）：直接试那一段（不看它的触发点），这回合不满足就作废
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
			if (Cast(World, *Story, Item, Binding)) { Happen(World, *Story, Binding); }
			else { UE_LOG(LogTemp, Log, TEXT("[XW.Story] Scheduled %s: conditions not met when due, dropped"), *S.Id); }
		}
	}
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
	Walk(World, *XWStory::FindStory(Id), Binding, &Path, Walked, &World);   // 后果（A-3g）
	UE_LOG(LogTemp, Log, TEXT("[XW.Story] Player choices for %s: %d"), *Id, Path.Num());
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
			const TArray<int32> Choices = PlayAsAI(World, *Story, MakeBinding(World, Record));   // 后果在这里执行（A-3g）
			if (FStoryRecord* Again = FindMutable(World, Record.Id)) { Again->Choices = Choices; }
		}
		UE_LOG(LogTemp, Log, TEXT("[XW.Story] %s: player did not choose; first option chosen on turn advance"), *Record.Id);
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

void GetAwaitingModel(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FStoryRecord*>& Out)
{
	Out.Reset();
	for (const FStoryRecord& R : World.StoryState.Records) { if (R.bAwaitingModel && R.Civ == Civ) { Out.Add(&R); } }
}

void ApplyModelAnswers(FXWWorld& World, const FRuleSkip& Skip)
{
	for (const TPair<FString, FModelAnswer>& A : Skip.Answers)   // 插入的先后：确定
	{
		if (!A.Value.bStory) { continue; }
		const FString Id = A.Value.StoryId;
		FStoryRecord* Record = FindMutable(World, Id);
		const FStoryDef* Story = XWStory::FindStory(Id);
		if (!Record || !Story || !Record->bAwaitingModel) { continue; }
		Record->bAwaitingModel = false;
		const FStoryBinding Binding = MakeBinding(World, *Record);
		TArray<int32> Choices;
		const bool bOk = Walk(World, *Story, Binding, &A.Value.StoryPath, Choices);   // 先干走一遍：局面变了走不通就替选第一项
		if (bOk) { Walk(World, *Story, Binding, &A.Value.StoryPath, Choices, &World); }   // 后果
		else
		{
			Choices = PlayAsAI(World, *Story, Binding);
			UE_LOG(LogTemp, Log, TEXT("[XW.Story] Route chosen by the model for %s no longer works; first option chosen"), *Id);
		}
		if (FStoryRecord* Again = FindMutable(World, Id))
		{
			Again->Choices = Choices;
			Again->bByModel = bOk;
			Again->ModelReason = bOk ? A.Value.Reason : FString();
		}
		if (bOk) { UE_LOG(LogTemp, Log, TEXT("[XW.Story] Model choices for %s: %d (%s)"), *Id, Choices.Num(), *A.Value.Reason); }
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
		const FString Chosen = R.bAwaitingPlayer ? FString(TEXT("(waiting for the player)")) : R.bAwaitingModel ? FString(TEXT("(waiting for the model)"))
			: FString::Printf(TEXT("%s%s"), Choices.Num() > 0 ? *FString::Join(Choices, TEXT(" -> ")) : TEXT("(no choice)"), R.bByPlayer ? TEXT(" (player)") : R.bByModel ? TEXT(" (model)") : TEXT(""));
		OutLines.Add(FString::Printf(TEXT("  turn %d %s%s | %s | chose %s | %s"), R.Turn, *R.Id, Civ ? *FString::Printf(TEXT(" (%s)"), *Civ->Name) : TEXT(""),
			Roles.Num() > 0 ? *FString::Join(Roles, TEXT(", ")) : TEXT("no roles"), *Chosen, *R.Summary));
	}
}

} // namespace XWStoryEngine
