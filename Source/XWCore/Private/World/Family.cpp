// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Family.h"
#include "Core/XWText.h"
#include "World/Stances.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/PersonTemplate.h"
#include "Entity/LifeStage.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "World/Kin.h"
#include "World/Bonds.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Romance.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"
#include "World/WorldAppearance.h"
#include "Core/XWLog.h"

namespace
{
	const FFamilyParams& FamParams() { return XWParams::Get<FFamilyParams>(); }

	float FamGet(const FXWWorld& World, FPersonHandle From, const TCHAR* Kind, FPersonHandle To)
	{
		return XWNetwork::Get(World, FNetNode::Of(From), FName(Kind), FNetNode::Of(To));
	}

	/** 能参加自动配对：活着、不是怪物、不是主角、没失控 */
	bool FamCanAutoPair(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && !P->bProtagonist;
	}

	/** 一个人自己的结婚线：基准 ÷ 他的「顺从」（0.8 ~ 1.25；2026-10-19 用户定） */
	float FamPersonalLine(const FXWWorld& World, FPersonHandle H, float Base)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const float Deference = P ? XWPersonality::GetTrait(P->Personality, ETendency::Deference) : 1.0f;
		return Base / FMath::Max(Deference, 0.01f);
	}

	struct FFamCandidate
	{
		FPersonHandle A, B;
		int32 Priority = 1;   // 0 恋人、1 搭伙
		float Score = 0.0f;
	};

	const FName FamMemberKind(TEXT("FamilyMember"));
	const FName FamHeadKind(TEXT("FamilyHead"));

	/** 年龄（实体没了算 -1，排不上族长） */
	int32 FamAge(const FXWWorld& World, FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return P ? P->Age : -1; }

	/** 活着、不是怪物、成年 */
	bool FamLivingAdult(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && XWLifeStage::IsAdult(*P);
	}

	/** 成员里最年长的成年活人（一样大按句柄） */
	FPersonHandle FamEldestAdult(const FXWWorld& World, const TArray<FPersonHandle>& People)
	{
		FPersonHandle Best;
		for (FPersonHandle H : People)
		{
			if (!FamLivingAdult(World, H)) { continue; }
			if (!Best.IsSet() || FamAge(World, H) > FamAge(World, Best) || (FamAge(World, H) == FamAge(World, Best) && H.Index < Best.Index)) { Best = H; }
		}
		return Best;
	}

	void FamNote(FXWWorld& World, EWorldEventKind Kind, FPersonHandle A, FPersonHandle B, int32 Count)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = A;
		E.Other = B;
		E.Count = Count;
		XWEvents::Note(World, MoveTemp(E));
	}

	const FName FamAffairCounter(TEXT("AffairFound"));

	/**
	 * 配偶发现婚外情（2026-10-19 用户定）：Betrayed 发现配偶 Cheater 和 Rival 有了关系。
	 * Count 1 = 有了恋人、2 = 婚外生了孩子；反应写在人际事件表（Cheated、RivalFound），计数记在 Betrayed → Rival 上
	 */
	void FamAffairFound(FXWWorld& World, FPersonHandle Betrayed, FPersonHandle Cheater, FPersonHandle Rival, int32 Count)
	{
		XWNetwork::AddCount(World, FNetNode::Of(Betrayed), FNetNode::Of(Rival), FamAffairCounter);
		FamNote(World, EWorldEventKind::Cheated, Betrayed, Cheater, Count);
		FamNote(World, EWorldEventKind::RivalFound, Betrayed, Rival, Count);
		const FPerson* B = World.GetEntities().FindPerson(Betrayed);
		const FPerson* C = World.GetEntities().FindPerson(Cheater);
		const FPerson* R = World.GetEntities().FindPerson(Rival);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Family] %s found out %s and %s (%s)"), B ? *B->Name : TEXT("?"), C ? *C->Name : TEXT("?"), R ? *R->Name : TEXT("?"),
			Count == 2 ? TEXT("a child") : TEXT("lovers"));
	}
}

namespace XWFamily
{

bool IsAdult(const FXWWorld& World, FPersonHandle Person)
{
	// 婚配读它：情爱与生育 18 岁起（2.0 落地 B1-12）
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && XWLifeStage::IsRomanceAge(*P);
}

bool CanMarry(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy, bool bIgnoreCustom)
{
	auto Fail = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = FName(Why); } return false; };
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	if (!PA || !PB || PA->IsMonster() || PB->IsMonster()) { return Fail(TEXT("Gone")); }
	if (A == B) { return Fail(TEXT("SamePerson")); }
	if (!IsAdult(World, A) || !IsAdult(World, B)) { return Fail(TEXT("NotAdult")); }
	if (XWKin::GetSpouse(World, A).IsSet() || XWKin::GetSpouse(World, B).IsSet()) { return Fail(TEXT("Married")); }
	if (XWKin::IsCloseKin(World, A, B)) { return Fail(TEXT("CloseKin")); }
	if (!bIgnoreCustom && !XWRomance::CustomAllows(World, A, B, OutWhy)) { return false; }   // 婚俗：同性婚姻、信的神、禁婚（L6）
	return true;
}

bool Wed(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bArranged, FName Reason)
{
	if (!XWKin::Marry(World, A, B, bArranged, Reason)) { return false; }
	FamNote(World, EWorldEventKind::Married, A, B, bArranged ? 1 : 0);
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Family] %s and %s married%s"), *PA->Name, *PB->Name, bArranged ? TEXT(" (arranged)") : TEXT(""));
	return true;
}

void TickYear(FXWWorld& World)
{
	TickFamilies(World);   // 家族组织（2d）：入族、开家族、补族长
	const FFamilyParams& P = FamParams();

	// ① 配对：每座城（注册表序），城里能配的市民两两看（句柄序）
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		TArray<FPersonHandle> Pool;
		for (FPersonHandle H : City->Citizens) { if (FamCanAutoPair(World, H) && IsAdult(World, H) && !XWKin::GetSpouse(World, H).IsSet()) { Pool.Add(H); } }
		Pool.Sort([](const FPersonHandle& X, const FPersonHandle& Y) { return X.Index < Y.Index; });
		TArray<FFamCandidate> Pairs;
		for (int32 I = 0; I < Pool.Num(); ++I)
		{
			for (int32 J = I + 1; J < Pool.Num(); ++J)
			{
				const FPersonHandle A = Pool[I], B = Pool[J];
				if (!CanMarry(World, A, B)) { continue; }
				FFamCandidate C{ A, B };
				if (XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("Lover"), FNetNode::Of(B)))
				{
					// 恋人不一定结婚：彼此信任都要过自己的线（基准 ÷ 顺从；2026-10-19 用户定）
					if (FamGet(World, A, TEXT("Trust"), B) < FamPersonalLine(World, A, P.LoverMarryTrust)
						|| FamGet(World, B, TEXT("Trust"), A) < FamPersonalLine(World, B, P.LoverMarryTrust)) { continue; }
					C.Priority = 0;
					C.Score = FMath::Min(FamGet(World, A, TEXT("Love"), B), FamGet(World, B, TEXT("Love"), A));
				}
				else
				{
					if (FamGet(World, A, TEXT("Affection"), B) < FamPersonalLine(World, A, P.MarryAffectionLine)
						|| FamGet(World, B, TEXT("Affection"), A) < FamPersonalLine(World, B, P.MarryAffectionLine)) { continue; }
					C.Score = FMath::Min(FamGet(World, A, TEXT("Affection"), B), FamGet(World, B, TEXT("Affection"), A));
				}
				Pairs.Add(C);
			}
		}
		Pairs.StableSort([](const FFamCandidate& X, const FFamCandidate& Y) { return X.Priority != Y.Priority ? X.Priority < Y.Priority : X.Score > Y.Score; });
		TSet<FPersonHandle> Taken;
		for (const FFamCandidate& C : Pairs)
		{
			if (Taken.Contains(C.A) || Taken.Contains(C.B)) { continue; }
			if (Wed(World, C.A, C.B, false, C.Priority == 0 ? FName(TEXT("Love")) : FName(TEXT("Match"))))
			{
				Taken.Add(C.A);
				Taken.Add(C.B);
			}
		}
	}

	// ①b 发现婚外情：已婚的人有了别的恋人，配偶跟他同城就发现（每个第三者只发现一次；用户定乙）
	TArray<FPersonHandle> Everyone;
	World.GetEntities().GetAllPeople(Everyone);
	for (FPersonHandle H : Everyone)
	{
		const FPerson* Me = World.GetEntities().FindPerson(H);
		const FPersonHandle S = Me && !Me->IsMonster() ? XWKin::GetSpouse(World, H) : FPersonHandle();
		const FCityHandle Home = S.IsSet() ? World.GetCities().GetCityOf(H) : FCityHandle();
		if (!Home.IsSet() || World.GetCities().GetCityOf(S) != Home) { continue; }
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		if (!Book) { continue; }
		TArray<FPersonHandle> Lovers;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle L = Tie.Target.AsPerson();
			if (L.IsSet() && L != S && Tie.HasLabel(TEXT("Lover"))) { Lovers.Add(L); }
		}
		for (FPersonHandle L : Lovers)
		{
			if (XWNetwork::GetCount(World, FNetNode::Of(S), FNetNode::Of(L), FamAffairCounter) == 0) { FamAffairFound(World, S, H, L, 1); }
		}
	}

	// ② 离婚：任一方好感低、并且厌恶或仇恨过线（每对看一次：句柄小的那方起头）
	TArray<TPair<FPersonHandle, FPersonHandle>> Splits;
	World.GetEntities().ForEachPerson([&World, &P, &Splits](FPersonHandle H, const FPerson& Person)
	{
		if (Person.IsMonster()) { return; }
		const FPersonHandle S = XWKin::GetSpouse(World, H);
		if (!S.IsSet() || S.Index < H.Index) { return; }
		auto Sour = [&World, &P](FPersonHandle From, FPersonHandle To)
		{
			return FamGet(World, From, TEXT("Affection"), To) < P.DivorceAffectionBelow
				&& (FamGet(World, From, TEXT("Dislike"), To) >= P.DivorceDislikeLine || FamGet(World, From, TEXT("Hatred"), To) >= P.DivorceHatredLine);
		};
		if (Sour(H, S) || Sour(S, H)) { Splits.Emplace(H, S); }
	});
	for (const TPair<FPersonHandle, FPersonHandle>& Pair : Splits)
	{
		if (XWKin::Divorce(World, Pair.Key, TEXT("Sour")))
		{
			FamNote(World, EWorldEventKind::Divorced, Pair.Key, Pair.Value, 0);
			UE_LOG(LogXWCore, Log, TEXT("[XW.Family] %s and %s divorced"), *World.GetEntities().FindPerson(Pair.Key)->Name, *World.GetEntities().FindPerson(Pair.Value)->Name);
		}
	}
}

bool PickParents(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle& OutFather, FPersonHandle& OutMother, const TArray<FPersonHandle>* SkipMothers)
{
	OutFather = OutMother = FPersonHandle();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	const FFamilyParams& P = FamParams();
	const int32 Adult = XWLifeStage::GetRomanceAge();   // 生孩子 18 岁起（2.0 落地 B1-12）
	int32 BestKids = MAX_int32;
	TArray<FPersonHandle> Kids;
	for (FPersonHandle H : City->Citizens)   // 市民数组序 —— 确定性；母亲那头起
	{
		const FPerson* Mother = World.GetEntities().FindPerson(H);
		if (!Mother || Mother->IsMonster() || Mother->Gender != EGender::Female || Mother->Age < Adult || Mother->Age > P.FertileMotherMax) { continue; }
		if (SkipMothers && SkipMothers->Contains(H)) { continue; }   // 今年生过了（B5-8）
		// 父亲：配偶、恋人，或彼此情欲都到 `Romance.ChildLustLine` 的人里她爱慕最深的（2026-10-19 用户定不结婚也能生；2.0 落地 B1-12 放宽到情欲）；一样深配偶先、再按句柄
		auto CanFather = [&World, City, &P, Adult](FPersonHandle F)
		{
			const FPerson* Father = World.GetEntities().FindPerson(F);
			return Father && !Father->IsMonster() && Father->Gender == EGender::Male && Father->Age >= Adult && Father->Age <= P.FertileFatherMax && City->Citizens.Contains(F);
		};
		const float LustLine = XWParams::Get<FRomanceParams>().ChildLustLine;
		const FPersonHandle Spouse = XWKin::GetSpouse(World, H);
		FPersonHandle Father;
		float FatherLove = -1.0f;
		if (CanFather(Spouse)) { Father = Spouse; FatherLove = FamGet(World, H, TEXT("Love"), Spouse); }
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				const FPersonHandle L = Tie.Target.AsPerson();
				const bool bLust = Tie.Get(TEXT("Lust")) >= LustLine && XWNetwork::Get(World, Tie.Target, TEXT("Lust"), FNetNode::Of(H)) >= LustLine;
				if (!L.IsSet() || L == Spouse || !(Tie.HasLabel(TEXT("Lover")) || bLust) || !CanFather(L)) { continue; }
				const float Love = Tie.Get(TEXT("Love"));
				if (Love > FatherLove || (Love == FatherLove && Father != Spouse && L.Index < Father.Index)) { Father = L; FatherLove = Love; }
			}
		}
		if (!Father.IsSet())   // 兜底（用户 11-16 第 74 问丁）：同城成年男子（18 ~ 60、站着、不是主角），不是她三代以内的近亲、她对他恨意或恐惧没到线；按她对他「好感 + 在乎度」挑，一样高取句柄小的
		{
			const float AvoidLine = XWParams::Get<FRomanceParams>().ChildAvoidLine;
			float Best = -FLT_MAX;
			for (FPersonHandle F : City->Citizens)
			{
				const FPerson* Man = World.GetEntities().FindPerson(F);
				if (!Man || !CanFather(F) || Man->bProtagonist || !Man->IsStanding() || XWKin::IsCloseKin(World, H, F)) { continue; }
				if (FamGet(World, H, TEXT("Hatred"), F) >= AvoidLine || FamGet(World, H, TEXT("Fear"), F) >= AvoidLine) { continue; }
				const float Score = FamGet(World, H, TEXT("Affection"), F) + XWBonds::GetCare(World, H, F);
				if (Score > Best || (Score == Best && Father.IsSet() && F.Index < Father.Index)) { Best = Score; Father = F; }
			}
		}
		if (!Father.IsSet()) { continue; }
		XWKin::GetChildren(World, H, Kids);
		if (Kids.Num() < BestKids || (Kids.Num() == BestKids && H.Index < OutMother.Index))
		{
			BestKids = Kids.Num();
			OutMother = H;
			OutFather = Father;
		}
	}
	return OutMother.IsSet();
}

void MakeChild(const FXWWorld& World, FPersonHandle Father, FPersonHandle Mother, FRandomStream& Stream, FPerson& OutChild)
{
	OutChild = XWPersonTemplates::RollDefault(Stream);   // 性别、名字、性格、凡人神性随机
	OutChild.Age = 0;
	const FPerson* F = World.GetEntities().FindPerson(Father);
	const FPerson* M = World.GetEntities().FindPerson(Mother);
	if (!F || !M) { return; }
	const float Spread = FamParams().ChildAttributeSpread;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		const float Mean = 0.5f * (F->Attributes.Values[A] + M->Attributes.Values[A]);
		OutChild.Attributes.Values[A] = Mean * Stream.FRandRange(1.0f - Spread, 1.0f + Spread);
	}
}

void OnChildBorn(FXWWorld& World, FPersonHandle Child, FPersonHandle Father, FPersonHandle Mother, FRandomStream& Stream)
{
	const FPerson* Kid = World.GetEntities().FindPerson(Child);
	if (!Kid) { return; }
	XWKin::SetParent(World, Child, Father, true, TEXT("Born"));
	XWKin::SetParent(World, Child, Mother, false, TEXT("Born"));
	{
		FWorldEvent E;   // 生了孩子（深潮圣所听它，神的专属区域）
		E.Kind = EWorldEventKind::Born;
		E.Person = Child;
		E.Other = Mother;
		E.City = World.GetCities().GetCityOf(Mother);
		XWEvents::Note(World, MoveTemp(E));
	}
	if (XWKin::GetSpouse(World, Mother) != Father) { UE_LOG(LogXWCore, Log, TEXT("[XW.Family] %s was born out of wedlock"), *Kid->Name); }   // 恋人生的（2026-10-19）
	// 婚外生子一定被发现：母亲的配偶、父亲的配偶（不是对方的话）各发现一次（用户定）
	const FPersonHandle MotherSpouse = XWKin::GetSpouse(World, Mother), FatherSpouse = XWKin::GetSpouse(World, Father);
	if (MotherSpouse.IsSet() && MotherSpouse != Father) { FamAffairFound(World, MotherSpouse, Mother, Father, 2); }
	if (FatherSpouse.IsSet() && FatherSpouse != Mother) { FamAffairFound(World, FatherSpouse, Father, Mother, 2); }
	if (const FNetNode Family = GetFamily(World, GetLineParent(World, Child)); Family.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Child), FamMemberKind, Family, true, TEXT("Born")); }   // 随的那一方有家族就入（2d）

	// 信仰度：父母对每位神的平均 × ChildFaithShare（只看父母信过的神）
	TArray<FGodHandle> Gods;
	for (FPersonHandle Parent : { Father, Mother })
	{
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Parent)))
		{
			for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::God) { Gods.AddUnique(Tie.Target.AsGod()); } }
		}
	}
	Gods.Sort([](const FGodHandle& A, const FGodHandle& B) { return A.Index < B.Index; });
	for (FGodHandle God : Gods)
	{
		const float Faith = 0.5f * (XWStances::GetFaith(World, Father, God) + XWStances::GetFaith(World, Mother, God)) * FamParams().ChildFaithShare;
		if (Faith >= FamParams().ChildFaithMin) { XWStances::AddFaith(World, Child, God, Faith, TEXT("Inherited")); }
	}

	// 外观：先随机一套（随性别），肤色、发色、眼色逐项随机取父或母（血统）
	const FAppearance FatherLook = XWAppearance::GetOrRollAppearance(World, Father);
	const FAppearance MotherLook = XWAppearance::GetOrRollAppearance(World, Mother);
	FAppearance Look = XWAppearance::Roll(Stream, World.GetEntities().FindPerson(Child)->Gender);
	for (EAppearanceColor Color : { EAppearanceColor::Skin, EAppearanceColor::Hair, EAppearanceColor::Eye })
	{
		Look.Colors[(int32)Color] = (Stream.FRand() < 0.5f ? FatherLook : MotherLook).GetColor(Color);
	}
	World.Appearances.Add(Child, Look);
}

FPersonHandle GetLineParent(const FXWWorld& World, FPersonHandle Person)
{
	const FPersonHandle Father = XWKin::GetFather(World, Person), Mother = XWKin::GetMother(World, Person);
	if (!Father.IsSet() || !Mother.IsSet()) { return Father.IsSet() ? Father : Mother; }
	const FPerson* F = World.GetEntities().FindPerson(Father);
	const FPerson* M = World.GetEntities().FindPerson(Mother);
	const int32 RankF = F ? (int32)F->Rank : 0, RankM = M ? (int32)M->Rank : 0;   // 去世的人实体没了，按凡人算
	return RankM > RankF ? Mother : Father;
}

FNetNode GetFamily(const FXWWorld& World, FPersonHandle Person)
{
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind == ENetNodeKind::Organization && Tie.HasLabel(FamMemberKind)) { return Tie.Target; }
		}
	}
	return FNetNode();
}

FPersonHandle GetFamilyHead(const FXWWorld& World, FNetNode Family)
{
	TArray<FNetNode> Heads;
	XWNetwork::FindSubjectsToward(World, Family, FamHeadKind, Heads);
	for (const FNetNode& N : Heads) { if (World.GetEntities().FindPerson(N.AsPerson())) { return N.AsPerson(); } }   // 活着的那位
	return FPersonHandle();
}

void GetFamilyMembers(const FXWWorld& World, FNetNode Family, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, Family, FamMemberKind, Nodes);
	for (const FNetNode& N : Nodes) { Out.Add(N.AsPerson()); }
	Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
}

namespace
{
	void FamJoin(FXWWorld& World, FPersonHandle Person, FNetNode Family, FName Reason)
	{
		XWNetwork::SetLabel(World, FNetNode::Of(Person), FamMemberKind, Family, true, Reason);
	}

	/** 没有活着的族长就由最年长的成年成员当；一个活人都没有就断绝 */
	void FamEnsureHead(FXWWorld& World, FNetNode Family, FPersonHandle Former)
	{
		FNetOrganization* Org = XWNetwork::FindOrganizationMutable(World, Family);
		if (!Org || Org->bEnded || GetFamilyHead(World, Family).IsSet()) { return; }
		TArray<FPersonHandle> Members;
		GetFamilyMembers(World, Family, Members);
		Members.Remove(Former);   // 死亡事件触发时去世的族长还在实体表里，不能让他接自己（第 2 步收尾场景 k-2 查出）
		const FPersonHandle Next = FamEldestAdult(World, Members);
		if (Next.IsSet())
		{
			XWNetwork::SetLabel(World, FNetNode::Of(Next), FamHeadKind, Family, true, TEXT("Succeeded"));
			FamNote(World, EWorldEventKind::FamilyHeadChanged, Next, Former, Org->Id);
			return;
		}
		if (!Members.ContainsByPredicate([&World](FPersonHandle H) { return World.GetEntities().FindPerson(H) != nullptr; }))
		{
			Org->bEnded = true;
			UE_LOG(LogXWCore, Log, TEXT("[XW.Family] Family %s ended"), *Org->Name);
		}
	}

	/** 开家族：以 Founder 为始祖，把他和沿「随的那一方」往下的子孙（还没有家族的）编进去 */
	FNetNode FamFound(FXWWorld& World, FPersonHandle Founder)
	{
		const FString FounderName = XWNetwork::GetNodeName(World, FNetNode::Of(Founder));
		const FNetNode Family = XWNetwork::CreateOrganization(World, TEXT("Family"), XWText::Fmt(TEXT("Family.Name"), TEXT("Founder"), FText::FromString(FounderName)), Founder);
		FamJoin(World, Founder, Family, TEXT("Founded"));
		TArray<FPersonHandle> Queue = { Founder };
		TArray<FPersonHandle> Kids;
		for (int32 I = 0; I < Queue.Num(); ++I)
		{
			XWKin::GetChildren(World, Queue[I], Kids);
			for (FPersonHandle K : Kids)
			{
				if (GetFamily(World, K).IsSet() || GetLineParent(World, K) != Queue[I]) { continue; }
				FamJoin(World, K, Family, TEXT("Founded"));
				Queue.Add(K);
			}
		}
		const FNetOrganization* Org = XWNetwork::FindOrganization(World, Family);
		FamNote(World, EWorldEventKind::FamilyFounded, Founder, FPersonHandle(), Org ? Org->Id : 0);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Family] Family %s founded (%d members)"), Org ? *Org->Name : TEXT("?"), Queue.Num());
		if (FamLivingAdult(World, Founder)) { XWNetwork::SetLabel(World, FNetNode::Of(Founder), FamHeadKind, Family, true, TEXT("Founded")); }
		FamEnsureHead(World, Family, FPersonHandle());
		return Family;
	}

	/** 族长去世（听死亡事件）：最年长的成年子女（本家族的）接，不分男女；没有就最年长的成年成员；再没有就断绝 */
	/**
	 * 个人持有的东西给继承人（补完 C3b-0，用户定）：死在地图上的不管（照旧掉在原地）；死在城里给配偶 → 子女（年长的先）→ 父母，
	 * 都没有进本国首都国库。在「死亡通知」里做，赶在道具清点（`XWItems::DropAllOnDeath`）之前
	 */
	void InheritItems(FXWWorld& World, FPersonHandle Dead)
	{
		const FPerson* P = World.GetEntities().FindPerson(Dead);
		if (!P || P->IsOnMap()) { return; }
		TArray<FItemHandle> Mine;
		World.Items.ForEach([&Mine, Dead](FItemHandle H, const FItemInstance& It)   // 槽位序：确定性
		{
			if (It.Owner == Dead && (It.Where.Place == EItemPlace::Held || It.Where.Place == EItemPlace::Equipped)) { Mine.Add(H); }
		});
		if (Mine.Num() == 0) { return; }
		auto Alive = [&World, Dead](FPersonHandle H) { const FPerson* Q = World.GetEntities().FindPerson(H); return H.IsSet() && H != Dead && Q && !Q->IsMonster(); };
		FPersonHandle Heir = XWKin::GetSpouse(World, Dead);
		if (!Alive(Heir))
		{
			TArray<FPersonHandle> Kids;
			XWKin::GetChildren(World, Dead, Kids);
			Kids = Kids.FilterByPredicate(Alive);
			Kids.StableSort([&World](FPersonHandle A, FPersonHandle B) { return World.GetEntities().FindPerson(A)->Age > World.GetEntities().FindPerson(B)->Age; });
			Heir = Kids.Num() > 0 ? Kids[0] : FPersonHandle();
		}
		if (!Alive(Heir)) { Heir = XWKin::GetFather(World, Dead); }
		if (!Alive(Heir)) { Heir = XWKin::GetMother(World, Dead); }
		const FCityHandle Vault = P->Civilization.IsSet() ? World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();
		for (FItemHandle H : Mine)
		{
			if (Alive(Heir) && XWItems::MoveTo(World, H, FItemLocation::HeldBy(Heir))) { continue; }
			if (Vault.IsSet()) { XWItems::MoveTo(World, H, FItemLocation::InCity(Vault)); }   // 都放不下的留给道具清点照旧处理
		}
	}

	void OnFamilyDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle /*Slayer*/, FName /*Cause*/)
	{
		InheritItems(World, Dead);
		const FNetNode Family = GetFamily(World, Dead);
		if (!Family.IsSet() || !XWNetwork::HasLabel(World, FNetNode::Of(Dead), FamHeadKind, Family)) { return; }
		XWNetwork::SetLabel(World, FNetNode::Of(Dead), FamHeadKind, Family, false, TEXT("Died"));
		TArray<FPersonHandle> Kids, Heirs;
		XWKin::GetChildren(World, Dead, Kids);
		for (FPersonHandle K : Kids) { if (K != Dead && GetFamily(World, K) == Family) { Heirs.Add(K); } }
		const FPersonHandle Heir = FamEldestAdult(World, Heirs.FilterByPredicate([Dead](FPersonHandle H) { return H != Dead; }));
		if (Heir.IsSet())
		{
			XWNetwork::SetLabel(World, FNetNode::Of(Heir), FamHeadKind, Family, true, TEXT("Inherited"));
			const FNetOrganization* Org = XWNetwork::FindOrganization(World, Family);
			FamNote(World, EWorldEventKind::FamilyHeadChanged, Heir, Dead, Org ? Org->Id : 0);
			return;
		}
		FamEnsureHead(World, Family, Dead);
	}

	FXWEventListenerRegistrar GFamilyListener(nullptr, nullptr, &OnFamilyDeath);
}

void TickFamilies(FXWWorld& World)
{
	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&People](FPersonHandle H, const FPerson& P) { if (!P.IsMonster()) { People.Add(H); } });   // 槽位序 —— 确定性
	// ① 入族：随的那一方有家族就入（父辈先入了，子辈下一轮跟上）
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		bool bAny = false;
		for (FPersonHandle H : People)
		{
			if (GetFamily(World, H).IsSet()) { continue; }
			const FNetNode Family = GetFamily(World, GetLineParent(World, H));
			if (Family.IsSet()) { FamJoin(World, H, Family, TEXT("Born")); bAny = true; }
		}
		if (!bAny) { break; }
	}
	// ② 开家族：有了孙辈才开（用户定）
	for (FPersonHandle H : People)
	{
		if (GetFamily(World, H).IsSet()) { continue; }
		const FPersonHandle Parent = GetLineParent(World, H);
		const FPersonHandle Grand = Parent.IsSet() ? GetLineParent(World, Parent) : FPersonHandle();
		if (!Grand.IsSet() || GetFamily(World, Parent).IsSet() || GetFamily(World, Grand).IsSet()) { continue; }
		FamFound(World, Grand);
	}
	// ③ 补族长
	for (int32 Id = 0; Id < World.Network.Organizations.Num(); ++Id)
	{
		if (World.Network.Organizations[Id].Kind == FName(TEXT("Family"))) { FamEnsureHead(World, FNetNode::OfOrganization(Id), FPersonHandle()); }
	}
}

FString GetDisplayName(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return XWNetwork::GetNodeName(World, FNetNode::Of(Person)); }
	bool bSame = false;
	World.GetEntities().ForEachPerson([&bSame, Person, P](FPersonHandle H, const FPerson& Other) { if (H != Person && Other.Name == P->Name) { bSame = true; } });
	if (!bSame) { return P->Name; }
	const FText Name = FText::FromString(P->Name);
	if (const FNetOrganization* Org = XWNetwork::FindOrganization(World, GetFamily(World, Person)))
	{
		return XWText::Fmt(TEXT("Name.WithFamily"), TEXT("Name"), Name, TEXT("Family"), FText::FromString(Org->Name));
	}
	if (const FPersonHandle Father = XWKin::GetFather(World, Person); Father.IsSet())
	{
		return XWText::Fmt(P->Gender == EGender::Female ? TEXT("Name.DaughterOf") : TEXT("Name.SonOf"), TEXT("Name"), Name, TEXT("Father"), FText::FromString(XWNetwork::GetNodeName(World, FNetNode::Of(Father))));
	}
	FString Place;
	if (const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Person))) { Place = City->Name; }
	else if (const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization)) { Place = Civ->Name; }
	return Place.IsEmpty() ? P->Name : XWText::Fmt(TEXT("Name.InPlace"), TEXT("Name"), Name, TEXT("Place"), FText::FromString(Place));
}

} // namespace XWFamily

namespace
{
	FXWChronicleNameRegistrar GChronicleName(&XWFamily::GetDisplayName);   // 编年史记事用显示名（重名加括号）
}
