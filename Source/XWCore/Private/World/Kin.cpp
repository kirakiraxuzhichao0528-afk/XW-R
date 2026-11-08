// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Kin.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FName KinFatherKind(TEXT("Father"));
	const FName KinMotherKind(TEXT("Mother"));
	const FName KinSpouseKind(TEXT("Spouse"));
	const FName KinExSpouseKind(TEXT("ExSpouse"));
	const FName KinWidowedCounter(TEXT("Widowed"));      // 前配偶里丧偶的那几位（2.0 落地 B4-6：亡配偶并进前配偶，离还是丧记在计数上）
	const FName KinPoliticalCounter(TEXT("Political"));  // 政治联姻（B4-6：不另存身份，记成这段婚姻的来由）
	const FName KinAdoptiveKind(TEXT("Adoptive"));

	/** 他对谁有这个标签（第一个；排他的种类最多一个）。亚当跳过：亚当之子的父母只算名分（第一版落地 L5c，亲属卡「亚当之子」） */
	FPersonHandle KinFirstLabeled(const FXWWorld& World, FPersonHandle Person, FName Kind)
	{
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(Kind) && Tie.Target.AsPerson() != World.Adam) { return Tie.Target.AsPerson(); }
			}
		}
		return FPersonHandle();
	}

	/** 他对哪些人有这个标签，按句柄排序 */
	void KinAllLabeled(const FXWWorld& World, FPersonHandle Person, FName Kind, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(Kind)) { Out.Add(Tie.Target.AsPerson()); }
			}
		}
		Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	}

	void KinAddUnique(TArray<FPersonHandle>& Out, FPersonHandle H) { if (H.IsSet()) { Out.AddUnique(H); } }

	void KinSortHandles(TArray<FPersonHandle>& Out) { Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; }); }

	/** 自己、父母、祖父母（近亲判定用） */
	void KinLineage(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		KinAddUnique(Out, Person);
		TArray<FPersonHandle> Parents = { XWKin::GetFather(World, Person), XWKin::GetMother(World, Person) };
		XWKin::GetAdoptiveParents(World, Person, Parents);   // 养父母推算照亲生（L6）
		for (FPersonHandle Parent : Parents)
		{
			if (!Parent.IsSet()) { continue; }
			KinAddUnique(Out, Parent);
			KinAddUnique(Out, XWKin::GetFather(World, Parent));
			KinAddUnique(Out, XWKin::GetMother(World, Parent));
		}
	}

	/** 丧偶（听死亡事件）：活着的一方把配偶改成前配偶，记一笔「丧偶」（2.0 落地 B4-6） */
	void OnKinDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle /*Slayer*/, FName /*Cause*/)
	{
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Dead);
		if (!Spouse.IsSet()) { return; }
		const FNetNode Survivor = FNetNode::Of(Spouse), Late = FNetNode::Of(Dead);
		XWNetwork::SetLabel(World, Survivor, KinSpouseKind, Late, false, TEXT("Widowed"));   // 对称：两边一起撤
		XWNetwork::SetLabel(World, Survivor, KinExSpouseKind, Late, true, TEXT("Widowed"));
		XWNetwork::AddCount(World, Survivor, Late, KinWidowedCounter);
	}

	FXWEventListenerRegistrar GKinListener(nullptr, nullptr, &OnKinDeath);
}

namespace XWKin
{

FPersonHandle GetFather(const FXWWorld& World, FPersonHandle Person) { return KinFirstLabeled(World, Person, KinFatherKind); }

bool IsAdamChild(const FXWWorld& World, FPersonHandle Person)
{
	return World.Adam.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(Person), KinFatherKind, FNetNode::Of(World.Adam));
}

void SetAdamAsParent(FXWWorld& World, FPersonHandle Child)
{
	if (!World.Adam.IsSet() || !Child.IsSet()) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Child), KinFatherKind, FNetNode::Of(World.Adam), true, TEXT("AdamChild"));   // 雌雄同体：父亲、母亲都记亚当
	XWNetwork::SetLabel(World, FNetNode::Of(Child), KinMotherKind, FNetNode::Of(World.Adam), true, TEXT("AdamChild"));
}
FPersonHandle GetMother(const FXWWorld& World, FPersonHandle Person) { return KinFirstLabeled(World, Person, KinMotherKind); }

void GetChildren(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	if (Person.IsSet() && Person == World.Adam) { return; }   // 亚当这一层只算名分：他的孩子不算他的子女（L5c）
	TArray<FNetNode> Subjects;
	for (FName Kind : { KinFatherKind, KinMotherKind, KinAdoptiveKind })   // 养子女照亲生算（L6）
	{
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Person), Kind, Subjects);
		for (const FNetNode& N : Subjects) { KinAddUnique(Out, N.AsPerson()); }
	}
	KinSortHandles(Out);
}

void GetSiblings(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out, bool bFullOnly)
{
	Out.Reset();
	const FPersonHandle Father = GetFather(World, Person), Mother = GetMother(World, Person);
	TArray<FPersonHandle> Kids;
	for (FPersonHandle Parent : { Father, Mother })
	{
		if (!Parent.IsSet()) { continue; }
		GetChildren(World, Parent, Kids);
		for (FPersonHandle K : Kids)
		{
			if (K == Person) { continue; }
			if (bFullOnly && !(Father.IsSet() && Mother.IsSet() && GetFather(World, K) == Father && GetMother(World, K) == Mother)) { continue; }
			KinAddUnique(Out, K);
		}
	}
	KinSortHandles(Out);
}

void GetGrandparents(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	for (FPersonHandle Parent : { GetFather(World, Person), GetMother(World, Person) })
	{
		if (!Parent.IsSet()) { continue; }
		KinAddUnique(Out, GetFather(World, Parent));
		KinAddUnique(Out, GetMother(World, Parent));
	}
	KinSortHandles(Out);
}

void GetGrandchildren(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	TArray<FPersonHandle> Kids, GrandKids;
	GetChildren(World, Person, Kids);
	for (FPersonHandle K : Kids)
	{
		GetChildren(World, K, GrandKids);
		for (FPersonHandle G : GrandKids) { KinAddUnique(Out, G); }
	}
	KinSortHandles(Out);
}

FPersonHandle GetSpouse(const FXWWorld& World, FPersonHandle Person) { return KinFirstLabeled(World, Person, KinSpouseKind); }

void GetAdoptiveParents(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& InOut)
{
	TArray<FPersonHandle> Found;
	KinAllLabeled(World, Person, KinAdoptiveKind, Found);
	for (FPersonHandle H : Found) { KinAddUnique(InOut, H); }
}

void GetExSpouses(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
{
	KinAllLabeled(World, Person, KinExSpouseKind, Out);
	Out.RemoveAll([&World, Person](FPersonHandle X) { return XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(X), KinWidowedCounter) > 0; });   // 离了的
}

void GetLateSpouses(const FXWWorld& World, FPersonHandle Person, TArray<FPersonHandle>& Out)
{
	KinAllLabeled(World, Person, KinExSpouseKind, Out);
	Out.RemoveAll([&World, Person](FPersonHandle X) { return XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(X), KinWidowedCounter) <= 0; });   // 丧了的
}

bool IsPoliticalMarriage(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	return XWNetwork::HasLabel(World, FNetNode::Of(A), KinSpouseKind, FNetNode::Of(B)) && XWNetwork::GetCount(World, FNetNode::Of(A), FNetNode::Of(B), KinPoliticalCounter) > 0;   // 这段婚姻的来由（2.0 落地 B4-6）
}

bool IsCloseKin(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	if (!A.IsSet() || !B.IsSet()) { return false; }
	TArray<FPersonHandle> LA, LB;
	KinLineage(World, A, LA);
	KinLineage(World, B, LB);
	return LA.ContainsByPredicate([&LB](FPersonHandle H) { return LB.Contains(H); });
}

bool SetParent(FXWWorld& World, FPersonHandle Child, FPersonHandle Parent, bool bFather, FName Reason)
{
	if (!Child.IsSet() || !Parent.IsSet() || Child == Parent) { return false; }
	return XWNetwork::SetLabel(World, FNetNode::Of(Child), bFather ? KinFatherKind : KinMotherKind, FNetNode::Of(Parent), true, Reason);
}

bool Adopt(FXWWorld& World, FPersonHandle Child, FPersonHandle Parent, FName Reason)
{
	if (!Child.IsSet() || !Parent.IsSet() || Child == Parent) { return false; }
	return XWNetwork::SetLabel(World, FNetNode::Of(Child), KinAdoptiveKind, FNetNode::Of(Parent), true, Reason);
}

bool Marry(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bPolitical, FName Reason)
{
	if (!A.IsSet() || !B.IsSet() || A == B || GetSpouse(World, A).IsSet() || GetSpouse(World, B).IsSet()) { return false; }
	if (!World.GetEntities().FindPerson(A) || !World.GetEntities().FindPerson(B)) { return false; }
	if (!XWNetwork::SetLabel(World, FNetNode::Of(A), KinSpouseKind, FNetNode::Of(B), true, Reason)) { return false; }   // 对称：两边一起写
	if (bPolitical) { XWNetwork::AddCount(World, FNetNode::Of(A), FNetNode::Of(B), KinPoliticalCounter); XWNetwork::AddCount(World, FNetNode::Of(B), FNetNode::Of(A), KinPoliticalCounter); }   // 政治联姻记成来由（B4-6）
	return true;
}

bool Divorce(FXWWorld& World, FPersonHandle Person, FName Reason)
{
	const FPersonHandle Spouse = GetSpouse(World, Person);
	if (!Spouse.IsSet()) { return false; }
	const FNetNode Me = FNetNode::Of(Person), Other = FNetNode::Of(Spouse);
	XWNetwork::SetLabel(World, Me, KinSpouseKind, Other, false, Reason);
	XWNetwork::SetLabel(World, Me, KinExSpouseKind, Other, true, Reason);
	return true;
}

} // namespace XWKin
