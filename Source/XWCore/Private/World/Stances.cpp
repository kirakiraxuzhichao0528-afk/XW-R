// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Stances.h"
#include "World/WorldEvents.h"

#include "Core/XWParams.h"
#include "World/Bonds.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/XWWorld.h"

namespace
{
	const FStancesParams& StanceParams() { return XWParams::Get<FStancesParams>(); }

	const FName FaithKind(TEXT("Faith"));
	const FName IdentityKind(TEXT("Identification"));
	const FName LoyaltyKind(TEXT("Loyalty"));
	const FName CitizenKind(TEXT("Citizen"));
	constexpr int32 StanceMergeAlways = 1 << 20;

	/** 活着、不是怪物的人 */
	const FPerson* StancePerson(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() ? P : nullptr;
	}

	/** 他对各位神的信仰（有值的），按神排序 */
	void CollectFaith(const FXWWorld& World, FNetNode Me, TArray<TPair<FNetNode, float>>& Out)
	{
		Out.Reset();
		if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind != ENetNodeKind::God) { continue; }
				const float V = Tie.Get(FaithKind);
				if (V > 0.0f) { Out.Add({ Tie.Target, V }); }
			}
		}
		Out.Sort([](const TPair<FNetNode, float>& A, const TPair<FNetNode, float>& B) { return A.Key < B.Key; });
	}

	void SetFaith(FXWWorld& World, FNetNode Me, FNetNode God, float Value, FName Reason, int32 MergeTurns = -1, FNetNode By = FNetNode())
	{
		FRelationWriteOptions Options;
		Options.Reason = Reason;
		Options.MergeTurns = MergeTurns;
		Options.By = By;
		XWNetwork::Add(World, Me, FaithKind, God, FMath::Clamp(Value, 0.0f, 100.0f) - XWNetwork::Get(World, Me, FaithKind, God), Options);
	}

	/** 信仰：正信的那位 +2 到 100，别的神回落 5% */
	void TickFaith(FXWWorld& World, FPersonHandle H)
	{
		const FStancesParams& P = StanceParams();
		const FNetNode Me = FNetNode::Of(H);
		const FGodHandle Main = XWStances::GetMainGod(World, H);
		TArray<TPair<FNetNode, float>> Faiths;
		CollectFaith(World, Me, Faiths);
		for (const TPair<FNetNode, float>& F : Faiths)
		{
			if (F.Key.AsGod() == Main) { continue; }
			const float Delta = -F.Value * P.FaithCoolingPercent / 100.0f;
			if (Delta <= -0.01f) { SetFaith(World, Me, F.Key, F.Value + Delta, TEXT("Cooling"), StanceMergeAlways); }
		}
		if (Main.IsSet())
		{
			const FNetNode God = FNetNode::Of(Main);
			const float Now = XWNetwork::Get(World, Me, FaithKind, God);
			if (Now < P.FaithMax) { SetFaith(World, Me, God, FMath::Min(P.FaithMax, Now + P.FaithDevotionPerYear), TEXT("Devotion"), StanceMergeAlways); }
		}
	}

	/** 认同：还不是这国的「国民」就入籍（认同至少 50，1e-2c-2 起看身份，不看有没有认同值）；是了就每年 +2 到 80 */
	void TickIdentity(FXWWorld& World, FPersonHandle H, const FPerson& Person)
	{
		if (!Person.Civilization.IsSet()) { return; }
		const FStancesParams& P = StanceParams();
		const FNetNode Me = FNetNode::Of(H), Civ = FNetNode::Of(Person.Civilization);
		if (!XWNetwork::HasLabel(World, Me, CitizenKind, Civ))
		{
			XWStances::Naturalize(World, H, Person.Civilization, P.IdentityStart, TEXT("Belong"));
			return;
		}
		FRelationWriteOptions Options;
		Options.MergeTurns = StanceMergeAlways;
		const float Now = XWNetwork::Get(World, Me, IdentityKind, Civ);
		if (Now < P.IdentityMax)
		{
			Options.Reason = TEXT("Belonging");
			XWNetwork::Add(World, Me, IdentityKind, Civ, FMath::Min(P.IdentityPerYear, P.IdentityMax - Now), Options);
		}
	}

	/** 认同的信仰来源（1e-2a）：主信的神不是本国主神，对本国 −；那位神是别国的主神，对那国 + */
	void TickIdentityFaith(FXWWorld& World, FPersonHandle H, const FPerson& Person)
	{
		const FGodHandle Main = XWStances::GetMainGod(World, H);
		if (!Person.Civilization.IsSet() || !Main.IsSet()) { return; }
		const FCivilization* Own = World.GetEntities().FindCivilization(Person.Civilization);
		if (!Own || Own->PrimaryGod == Main) { return; }
		const FStancesParams& P = StanceParams();
		const FNetNode Me = FNetNode::Of(H);
		FRelationWriteOptions Options;
		Options.MergeTurns = StanceMergeAlways;
		Options.Reason = TEXT("OtherFaith");
		XWNetwork::Add(World, Me, IdentityKind, FNetNode::Of(Person.Civilization), -P.IdentityOtherFaithPerYear, Options);
		const FGod* God = World.GetGods().Find(Main);
		if (God && God->PrimaryBeliever.IsSet() && God->PrimaryBeliever != Person.Civilization)
		{
			Options.Reason = TEXT("SharedFaith");
			XWNetwork::Add(World, Me, IdentityKind, FNetNode::Of(God->PrimaryBeliever), P.IdentitySharedFaithPerYear, Options);
		}
	}

	/** 对不是本国的文明的认同：过去一年里没有新来源（回落本身不算）就回落（1e-2a，用户定甲） */
	void TickIdentityCooling(FXWWorld& World, FPersonHandle H, const FPerson& Person)
	{
		const FNetNode Me = FNetNode::Of(H);
		const FRelationBook* Book = XWNetwork::FindBook(World, Me);
		if (!Book) { return; }
		const FStancesParams& P = StanceParams();
		const FName Cooling(TEXT("Cooling"));
		const int32 Since = World.GetCurrentTurn() - World.AgingParams.TurnsPerYear;
		TArray<TPair<FNetNode, float>> Cool;   // 先收齐再写：写会动这本账
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind != ENetNodeKind::Civilization || Tie.Target.AsCivilization() == Person.Civilization) { continue; }
			const float V = Tie.Get(IdentityKind);
			if (V <= 0.0f) { continue; }
			const bool bFed = Tie.Recent.ContainsByPredicate([Since, &Cooling](const FRelationSource& S)
				{ return S.Kind == IdentityKind && S.Reason != Cooling && S.Turn >= Since; });
			if (!bFed) { Cool.Add({ Tie.Target, FMath::Min(V, P.IdentityCoolingPerYear) }); }
		}
		FRelationWriteOptions Options;
		Options.Reason = Cooling;
		Options.MergeTurns = StanceMergeAlways;
		for (const TPair<FNetNode, float>& C : Cool)
		{
			XWNetwork::Add(World, Me, IdentityKind, C.Key, -C.Value, Options);
		}
	}

	/** 忠诚：往目标靠近；第一次对这位君主直接取目标值 */
	void TickLoyaltyToward(FXWWorld& World, FPersonHandle H, FPersonHandle Ruler)
	{
		if (!Ruler.IsSet() || Ruler == H || !StancePerson(World, Ruler)) { return; }
		const FStancesParams& P = StanceParams();
		const FNetNode Me = FNetNode::Of(H), Them = FNetNode::Of(Ruler);
		const float Target = XWStances::GetLoyaltyTarget(World, H, Ruler);
		const FRelationTie* Tie = XWNetwork::FindTie(World, Me, Them);
		const bool bHas = Tie && Tie->Values.ContainsByPredicate([](const FRelationValue& V) { return V.Kind == LoyaltyKind; });
		FRelationWriteOptions Options;
		Options.MergeTurns = StanceMergeAlways;
		if (!bHas)
		{
			Options.Reason = TEXT("NewRuler");
			if (Target > 0.0f) { XWNetwork::Add(World, Me, LoyaltyKind, Them, Target, Options); }
			return;
		}
		const float Delta = (Target - Tie->Get(LoyaltyKind)) * P.LoyaltyApproach;
		if (FMath::Abs(Delta) >= 0.01f)
		{
			Options.Reason = TEXT("Drift");
			XWNetwork::Add(World, Me, LoyaltyKind, Them, Delta, Options);
		}
	}
}

namespace XWStances
{
void SetBelief(FXWWorld& World, FPersonHandle Person, FGodHandle God, FName Reason)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return; }
	const FGodHandle Before = P->MainGod;
	P->MainGod = God;   // 主信的缓存：只有这里写（1c-b，用户定乙）
	if (P->IsMonster()) { return; }
	if (Before != God)   // 改信了：谁关心谁听（序列：主教以上改信掉回司祭，3c-2c）
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::BeliefChanged;
		E.Person = Person;
		E.God = God;
		XWEvents::Note(World, MoveTemp(E));
		P = World.GetEntities().FindPerson(Person);
		if (!P) { return; }
	}

	const FStancesParams& Params = StanceParams();
	const FNetNode Me = FNetNode::Of(Person);
	TArray<TPair<FNetNode, float>> Faiths;
	CollectFaith(World, Me, Faiths);
	if (!God.IsSet())
	{
		// 不再信任何神：过线的都压到线下
		for (const TPair<FNetNode, float>& F : Faiths)
		{
			if (F.Value >= XWParams::Get<FStancesParams>().FaithLine) { SetFaith(World, Me, F.Key, XWParams::Get<FStancesParams>().FaithDropTo, Reason); }
		}
		return;
	}
	const FNetNode New = FNetNode::Of(God);
	const float NewFaith = FMath::Max(XWNetwork::Get(World, Me, FaithKind, New), Params.FaithOnConvert);
	for (const TPair<FNetNode, float>& F : Faiths)   // 别的神里不低于新神的，压到它减 10：新神一定最高
	{
		if (F.Key != New && F.Value >= NewFaith) { SetFaith(World, Me, F.Key, NewFaith - 10.0f, Reason); }
	}
	SetFaith(World, Me, New, NewFaith, Reason);
}

void Naturalize(FXWWorld& World, FPersonHandle Person, FCivilizationHandle CivHandle, float MinIdentity, FName Reason)
{
	const FPerson* P = StancePerson(World, Person);
	if (!P || !CivHandle.IsSet()) { return; }
	const FNetNode Me = FNetNode::Of(Person), Civ = FNetNode::Of(CivHandle);
	XWNetwork::SetLabel(World, Me, CitizenKind, Civ, true, Reason);
	const float Now = XWNetwork::Get(World, Me, IdentityKind, Civ);
	if (Now < MinIdentity)
	{
		FRelationWriteOptions Options;
		Options.Reason = Reason;
		Options.MergeTurns = StanceMergeAlways;
		XWNetwork::Add(World, Me, IdentityKind, Civ, MinIdentity - Now, Options);
	}
}

float GetFaith(const FXWWorld& World, FPersonHandle Person, FGodHandle God)
{
	return God.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Person), FaithKind, FNetNode::Of(God)) : 0.0f;
}

float GetIdentity(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
{
	return Civ.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Person), IdentityKind, FNetNode::Of(Civ)) : 0.0f;
}

float AddFaith(FXWWorld& World, FPersonHandle Person, FGodHandle God, float Delta, FName Reason, FPersonHandle By)
{
	const FPerson* P = StancePerson(World, Person);
	if (!P || !God.IsSet()) { return 0.0f; }
	const FNetNode Me = FNetNode::Of(Person), Target = FNetNode::Of(God);
	const float Now = XWNetwork::Get(World, Me, FaithKind, Target);
	if (Delta != 0.0f) { SetFaith(World, Me, Target, FMath::Min(StanceParams().FaithMax, Now + Delta), Reason, StanceMergeAlways, FNetNode::Of(By)); }
	const FGodHandle ByFaith = GetMainGodByFaith(World, Person);
	if (ByFaith != P->MainGod) { SetBelief(World, Person, ByFaith, Reason); }   // 主信变了：仍由唯一入口改信
	return XWNetwork::Get(World, Me, FaithKind, Target);
}

FGodHandle GetMainGod(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P ? P->MainGod : FGodHandle();
}

FGodHandle GetCityMajorityGod(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FGodHandle(); }
	TArray<TPair<FGodHandle, float>> Counts;   // 按信仰度加总（重做落地 1h，C0-13）：只算主信这位神的人
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->MainGod.IsSet()) { continue; }
		const float Faith = GetFaith(World, H, P->MainGod);
		bool bFound = false;
		for (TPair<FGodHandle, float>& C : Counts) { if (C.Key == P->MainGod) { C.Value += Faith; bFound = true; break; } }
		if (!bFound) { Counts.Emplace(P->MainGod, Faith); }
	}
	FGodHandle Best;
	float BestCount = 0.0f;
	bool bTie = false;
	for (const TPair<FGodHandle, float>& C : Counts)
	{
		if (C.Value > BestCount) { Best = C.Key; BestCount = C.Value; bTie = false; }
		else if (C.Value == BestCount) { bTie = true; }
	}
	return bTie ? FGodHandle() : Best;
}

FGodHandle GetMainGodByFaith(const FXWWorld& World, FPersonHandle Person)
{
	TArray<TPair<FNetNode, float>> Faiths;
	CollectFaith(World, FNetNode::Of(Person), Faiths);   // 按神排序：打平时取排在前面的（SetBelief 保证不会打平）
	FGodHandle Best;
	float BestValue = XWParams::Get<FStancesParams>().FaithLine - KINDA_SMALL_NUMBER;   // 信仰线（L9c 第三轮 3-3 从写死的 50 改读参数）
	for (const TPair<FNetNode, float>& F : Faiths)
	{
		if (F.Value > BestValue) { BestValue = F.Value; Best = F.Key.AsGod(); }
	}
	return Best;
}

int32 CountBeliefMismatches(const FXWWorld& World, TArray<FString>& OutLines)
{
	int32 Bad = 0;
	World.GetEntities().ForEachPerson([&World, &Bad, &OutLines](FPersonHandle H, const FPerson& P)
	{
		if (P.IsMonster()) { return; }
		const FGodHandle ByFaith = GetMainGodByFaith(World, H);
		if (ByFaith == P.MainGod) { return; }
		if (++Bad <= 5)
		{
			const FGod* A = World.GetGods().Find(P.MainGod);
			const FGod* B = World.GetGods().Find(ByFaith);
			OutLines.Add(FString::Printf(TEXT("belief mismatch: %s MainGod %s, faith says %s"), *P.Name, A ? *A->Name : TEXT("-"), B ? *B->Name : TEXT("-")));
		}
	});
	return Bad;
}

float GetLoyaltyTarget(const FXWWorld& World, FPersonHandle Person, FPersonHandle Ruler)
{
	const FStancesParams& P = StanceParams();
	auto Feel = [&World, Person, Ruler](const TCHAR* Kind) { return XWBonds::GetEffective(World, Person, FName(Kind), Ruler); };
	const float Target = P.LoyaltyBase
		+ P.LoyaltyRespect * Feel(TEXT("Respect")) + P.LoyaltyAffection * Feel(TEXT("Affection"))
		+ P.LoyaltyTrust * Feel(TEXT("Trust")) + P.LoyaltyFear * Feel(TEXT("Fear"))
		+ P.LoyaltyResentment * Feel(TEXT("Resentment")) + P.LoyaltyHatred * Feel(TEXT("Hatred"));
	const FPerson* Me = World.GetEntities().FindPerson(Person);
	const float Bonus = Me && Me->Civilization.IsSet() && World.GetRulerOf(Me->Civilization) == Ruler
		? XWModifiers::Apply(World, FModifierTarget::OfPerson(Person), TEXT("LoyaltyTarget"), 0.0f) : 0.0f;   // 只加对本国君主的（效果骨架：教义 · 黄色印记，5c）
	return FMath::Clamp(Target + Bonus, 0.0f, 100.0f);
}

void TickYear(FXWWorld& World)
{
	TMap<FCivilizationHandle, FPersonHandle> Rulers;   // 这国的头（1e-2c-4）：年初定一次，这一年里认同的变化不影响谁是头
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* Person = StancePerson(World, H);
		if (!Person) { continue; }
		const FCivilizationHandle Civ = Person->Civilization;
		TickFaith(World, H);
		TickIdentity(World, H, *Person);
		TickIdentityFaith(World, H, *Person);
		TickIdentityCooling(World, H, *Person);
		const FPersonHandle* Cached = Civ.IsSet() ? Rulers.Find(Civ) : nullptr;
		const FPersonHandle King = Cached ? *Cached : (Civ.IsSet() ? Rulers.Add(Civ, World.GetRulerOf(Civ)) : FPersonHandle());   // 这国的头：有王是王，没有是领头人
		TickLoyaltyToward(World, H, King);
		const FCityHandle Home = World.GetCities().GetCityOf(H);
		const FCity* City = World.GetCities().Find(Home);
		const FPersonHandle Gov = City ? XWNetwork::FindHolder(World, TEXT("Governs"), FNetNode::Of(Home)).AsPerson() : FPersonHandle();   // 城主在关系网络（2026-10-26 拆环：不调城主）
		if (City && City->Civilization == Civ && Gov != King) { TickLoyaltyToward(World, H, Gov); }   // 头兼城主只算一次
	}
}
}
