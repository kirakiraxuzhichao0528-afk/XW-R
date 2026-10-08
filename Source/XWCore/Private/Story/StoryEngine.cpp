// Copyright Epic Games, Inc. All Rights Reserved.

#include "Story/StoryEngine.h"

#include "Entity/CityRegistry.h"
#include "Story/StoryTable.h"
#include "World/Chronicle.h"
#include "World/Diplomacy.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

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
	Ar << State.Records << State.Pending << State.Acquaintances;
	if (Ar.IsLoading()) { State.RebuildIndex(); }
	return Ar;
}

namespace XWStoryEngine
{
namespace
{
	const TCHAR* TurnStart = TEXT("回合开始");
	const TCHAR* MetCivilization = TEXT("认识新文明");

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

	/** AI 走一遍：每次抉择选第一个能看到的选项，顺着跳页走到底。返回每次抉择选的第几项（从 1 数） */
	TArray<int32> PlayAsAI(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding)
	{
		TArray<int32> Choices;
		int32 Page = 0;
		for (int32 Guard = 0; Guard < 64 && Story.Pages.IsValidIndex(Page); ++Guard)
		{
			TArray<int32> Visible;
			XWStory::GetVisibleOptions(World, Story.Pages[Page], Binding, Visible);
			if (Visible.Num() == 0) { ++Page; continue; }
			const FStoryOption& Option = Story.Pages[Page].Options[Visible[0]];
			Choices.Add(Visible[0] + 1);
			for (const FStoryEffect& Effect : Option.Effects)
			{
				UE_LOG(LogTemp, Verbose, TEXT("[XW.Story] 「%s」后果「%s」到 A-3g 才执行"), *Story.Id, *Effect.Text);
			}
			if (Option.Action == TEXT("关闭") || Option.Action == TEXT("跳过开场")) { break; }
			const int32 Target = XWStory::FindPage(Story, Option.Goto);
			Page = Target != INDEX_NONE ? Target : Page + 1;
		}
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
		Record.Summary = XWStory::FormatText(World, Story.Summary.IsEmpty() ? (Story.Pages.Num() > 0 ? Story.Pages[0].Text : FString()) : Story.Summary, Binding);
		Record.Choices = PlayAsAI(World, Story, Binding);   // 玩家这一边在 A-3f2
		World.StoryState.RecordIndex.Add(Record.Id, World.StoryState.Records.Num());
		UE_LOG(LogTemp, Log, TEXT("[XW.Story] 第 %d 回合「%s」发生：%s"), Record.Turn, *Record.Id, *Record.Summary);
		World.StoryState.Records.Add(MoveTemp(Record));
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
		bool bNew = false;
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
				if (Before && !Before->Known.Contains(Other)) { bNew = true; }   // 文明刚出现那一回合不算（没有「以前」可比）
			}
		}
		World.StoryState.Acquaintances = MoveTemp(Next);
		if (bNew) { Note(World, MetCivilization, FPersonHandle()); }
	}
}

void Reset(FXWWorld& World, int32 Seed)
{
	World.StoryState = FStoryState();
	World.StoryState.Stream.Initialize(Seed ^ 0x5701A1);
}

void Note(FXWWorld& World, const FString& Trigger, FPersonHandle Subject, FPersonHandle Other, FCityHandle City)
{
	if (!HasStoriesOn(Trigger)) { return; }   // 没有剧情挂在上面：不记（长跑表里没有碎片剧情时什么都不攒）
	FStoryPendingTrigger& Item = World.StoryState.Pending.AddDefaulted_GetRef();
	Item.Trigger = Trigger;
	Item.Subject = Subject;
	Item.Other = Other;
	Item.City = City;
	Item.Turn = World.GetCurrentTurn();
}

void OnEvent(FXWWorld& World, const FWorldEvent& Event)
{
	switch (Event.Kind)
	{
	case EWorldEventKind::Downed:
		Note(World, TEXT("倒下"), Event.Person, Event.Other);
		Note(World, TEXT("打倒敌人"), Event.Other, Event.Person);
		break;
	case EWorldEventKind::Rescued:
		Note(World, TEXT("被救起"), Event.Person, Event.Other);
		break;
	case EWorldEventKind::Promoted:
		Note(World, TEXT("晋升"), Event.Person);
		break;
	case EWorldEventKind::TrialDone:
		if (Event.Count == 2) { Note(World, TEXT("通关神迹"), Event.Person); }
		break;
	case EWorldEventKind::CityAttacked:
	{
		const bool bAlready = World.StoryState.Pending.ContainsByPredicate([&Event](const FStoryPendingTrigger& P)
		{
			return P.Trigger == TEXT("城挨打") && P.City == Event.City && P.Turn == Event.Turn;
		});
		if (!bAlready) { Note(World, TEXT("城挨打"), FPersonHandle(), FPersonHandle(), Event.City); }   // 同一座城每回合只算一次
		break;
	}
	case EWorldEventKind::Chronicle:
	{
		const EChronicleKind Kind = (EChronicleKind)Event.ChronicleKind;
		Note(World, FString(TEXT("编年史.")) + GetChronicleKindName(Kind), Event.Person, FPersonHandle(), Event.City);
		if (Kind == EChronicleKind::CityCaptured) { Note(World, TEXT("城易主"), FPersonHandle(), FPersonHandle(), Event.City); }
		break;
	}
	default:
		break;
	}
}

void Resolve(FXWWorld& World, bool bTurnStart)
{
	CheckAcquaintances(World);
	if (bTurnStart && HasStoriesOn(TurnStart))
	{
		FStoryPendingTrigger Start;
		Start.Trigger = TurnStart;
		Start.Turn = World.GetCurrentTurn();
		Process(World, Start);
	}
	// 结算中途发生的剧情不会再报触发（后果在 A-3g）；保险起见每轮只处理开始时攒下的
	const TArray<FStoryPendingTrigger> Items = MoveTemp(World.StoryState.Pending);
	World.StoryState.Pending.Reset();
	for (const FStoryPendingTrigger& Item : Items) { Process(World, Item); }
}

const FStoryRecord* FindRecord(const FXWWorld& World, const FString& Id)
{
	return World.StoryState.Find(Id);
}

void DescribeRecords(const FXWWorld& World, int32 Count, TArray<FString>& OutLines)
{
	const TArray<FStoryRecord>& Records = World.StoryState.Records;
	OutLines.Add(FString::Printf(TEXT("剧情记录：共 %d 段（待结算的触发 %d 个）"), Records.Num(), World.StoryState.Pending.Num()));
	for (int32 I = FMath::Max(0, Records.Num() - FMath::Max(1, Count)); I < Records.Num(); ++I)
	{
		const FStoryRecord& R = Records[I];
		TArray<FString> Roles;
		for (const FStoryRoleRecord& Role : R.Roles) { Roles.Add(FString::Printf(TEXT("%s=%s"), *Role.Role, *Role.Name)); }
		TArray<FString> Choices;
		for (int32 C : R.Choices) { Choices.Add(FString::FromInt(C)); }
		const FCivilization* Civ = World.GetEntities().FindCivilization(R.Civ);
		OutLines.Add(FString::Printf(TEXT("  第 %d 回合「%s」%s｜%s｜选了 %s｜%s"), R.Turn, *R.Id, Civ ? *FString::Printf(TEXT("（%s）"), *Civ->Name) : TEXT(""),
			Roles.Num() > 0 ? *FString::Join(Roles, TEXT("、")) : TEXT("无角色"), Choices.Num() > 0 ? *FString::Join(Choices, TEXT(" → ")) : TEXT("（没有抉择）"), *R.Summary));
	}
}

} // namespace XWStoryEngine
