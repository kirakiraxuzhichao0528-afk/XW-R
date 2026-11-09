// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Entry.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "World/Aging.h"
#include "World/BuildingPosts.h"
#include "World/Errands.h"
#include "World/Interests.h"
#include "World/Network.h"
#include "World/XWWorld.h"

namespace XWEntry
{
namespace
{
	const FName MentorKind(TEXT("Mentor"));
	const FName AffectionKind(TEXT("Affection"));

	/** 这个人所在的城：在城里 = 那座城；在地图上 = 出发的城 */
	FCityHandle HomeCity(const FXWWorld& World, const FPerson& Person, FPersonHandle Handle)
	{
		return Person.IsOnMap() ? Person.FromCity : World.GetCities().GetCityOf(Handle);
	}

	/** 同城、做同一种工作的人（不含他自己），和这一行的技艺（耕地没有技艺） */
	void GetCoworkers(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person, TArray<FPersonHandle>& Out, FName& OutCraft)
	{
		OutCraft = NAME_None;
		const FCityHandle CityHandle = HomeCity(World, Person, Handle);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		// 楼里的岗位：同一栋楼
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D || !D->Workers.Contains(Handle)) { continue; }
			OutCraft = XWBuildingPosts::GetPostCraft(World, DH);
			Out = D->Workers;
			Out.Remove(Handle);
			return;
		}
		// 耕地
		if (City->WorkAssignments.Contains(Handle))
		{
			for (const TPair<FPersonHandle, int32>& W : City->WorkAssignments) { if (W.Key != Handle) { Out.Add(W.Key); } }
			Out.Sort([](FPersonHandle A, FPersonHandle B) { return A.Index < B.Index; });   // 映射的顺序不定，按登记序排
			return;
		}
		// 外派差事：同一种差事、同一座城出发的人
		const FErrand* Mine = XWErrands::FindActiveOf(World, Handle);
		if (!Mine) { return; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		for (FPersonHandle Other : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(Other);
			if (Other == Handle || !P || HomeCity(World, *P, Other) != CityHandle) { continue; }
			const FErrand* E = XWErrands::FindActiveOf(World, Other);
			if (E && E->Kind == Mine->Kind) { Out.Add(Other); }
		}
	}
}

FPersonHandle GetMentor(const FXWWorld& World, FPersonHandle Person)
{
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(MentorKind)) { return Tie.Target.AsPerson(); }
		}
	}
	return FPersonHandle();
}

bool AreTownsfolk(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	return A != B && PA && PB && PA->BirthCity.IsSet() && PA->BirthCity == PB->BirthCity;
}

bool AreCohort(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
{
	// 同一年第一次当官（2.0 落地 B7-8：任官时记「第一次当官的回合 + 1」，一回合一年）
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	if (!PA || !PB || !PA->Civilization.IsSet() || PA->Civilization != PB->Civilization) { return false; }
	const int32 YA = XWNetwork::GetCount(World, FNetNode::Of(A), FNetNode::Of(PA->Civilization), TEXT("FirstOffice"));
	return YA > 0 && YA == XWNetwork::GetCount(World, FNetNode::Of(B), FNetNode::Of(PB->Civilization), TEXT("FirstOffice"));
}

void TickYear(FXWWorld& World)
{
	if (!XWAging::IsNewYear(World)) { return; }
	const FPostsParams& P = XWParams::Get<FPostsParams>();
	const int32 Age = XWLifeStage::GetAdultAge();
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person || Person->IsMonster() || Person->bProtagonist || Person->Age != Age || GetMentor(World, H).IsSet()) { continue; }
		TArray<FPersonHandle> Coworkers;
		FName Craft;
		GetCoworkers(World, H, *Person, Coworkers, Craft);
		FPersonHandle Best;
		int32 BestSkill = -1;
		float BestFond = 0.0f;
		for (FPersonHandle C : Coworkers)
		{
			const FPerson* Cand = World.GetEntities().FindPerson(C);
			if (!Cand || !XWLifeStage::IsAdult(*Cand) || Cand->IsMonster()) { continue; }
			const int32 Skill = Craft.IsNone() ? 0 : XWInterests::GetProficiency(World, C, Craft);
			const float Fond = XWNetwork::Get(World, FNetNode::Of(H), AffectionKind, FNetNode::Of(C));
			if (Skill > BestSkill || (Skill == BestSkill && Fond > BestFond)) { Best = C; BestSkill = Skill; BestFond = Fond; }
		}
		if (!Best.IsSet()) { continue; }   // 找不到就不入门（汇总第 21 条）
		XWNetwork::SetLabel(World, FNetNode::Of(H), MentorKind, FNetNode::Of(Best), true, TEXT("Apprentice"));
		XWNetwork::Add(World, FNetNode::Of(H), AffectionKind, FNetNode::Of(Best), P.MentorAffectionApprentice, TEXT("Apprentice"));
		XWNetwork::Add(World, FNetNode::Of(Best), AffectionKind, FNetNode::Of(H), P.MentorAffectionMentor, TEXT("Apprentice"));
	}
}

} // namespace XWEntry
