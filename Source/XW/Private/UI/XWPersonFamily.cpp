// Copyright Epic Games, Inc. All Rights Reserved.

// 人物面板的「家族」页（重做落地 2f）：家族与族长；父母、配偶、子女、兄弟姐妹、祖父母、孙辈。
// 只给本国的人（同关系页）；数据全从亲属（`XWKin`）与家族（`XWFamily`）读，不加规则。活着的本国人能点（选中他）。

#include "UI/SXWPersonPanel.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"
#include "Core/XWText.h"

namespace
{
	/** 一个人那一行：有身份词（父亲、配偶……）写「身份 名 · 年龄」，没有写「名 · 性别 · 年龄」；死了写「（已故）」 */
	FXWFamilyRow FamMakeRow(const FXWWorld& World, FPersonHandle Who, const TCHAR* RoleKey, FPersonHandle Viewer)
	{
		FXWFamilyRow Row;
		Row.Person = Who;
		const FPerson* P = World.GetEntities().FindPerson(Who);
		const FText Name = FText::FromString(XWFamily::GetDisplayName(World, Who));
		const FText Role = RoleKey ? XWText::Get(RoleKey) : FText();
		if (!P)
		{
			Row.Line = RoleKey ? XWText::Fmt(TEXT("PersonPanel.FamRowRoleDead"), TEXT("Role"), Role, TEXT("Name"), Name) : XWText::Fmt(TEXT("PersonPanel.FamRowDead"), TEXT("Name"), Name);
			return Row;
		}
		Row.Line = RoleKey
			? XWText::Fmt(TEXT("PersonPanel.FamRowRole"), TEXT("Role"), Role, TEXT("Name"), Name, TEXT("Age"), XWText::Int(P->Age))
			: XWText::Fmt(TEXT("PersonPanel.FamRow"), TEXT("Name"), Name, TEXT("Gender"), FText::FromString(GetGenderName(P->Gender)), TEXT("Age"), XWText::Int(P->Age));
		const FPerson* V = World.GetEntities().FindPerson(Viewer);
		Row.bCanSelect = V && P->Civilization == V->Civilization && World.IsPlayerControlled(P->Civilization);   // 活着的本国人
		return Row;
	}

	FXWFamilyGroup& FamGroup(FXWPersonPanelData& Out, const TCHAR* TitleKey, const TCHAR* EmptyKey)
	{
		FXWFamilyGroup& G = Out.FamilyGroups.AddDefaulted_GetRef();
		G.Title = XWText::Str(TitleKey);
		G.Empty = XWText::Str(EmptyKey);
		return G;
	}

	void FamAddAll(const FXWWorld& World, FXWFamilyGroup& G, const TArray<FPersonHandle>& People, FPersonHandle Viewer)
	{
		TArray<FPersonHandle> Sorted = People;
		Sorted.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });   // 句柄序 ≈ 出生先后
		for (FPersonHandle H : Sorted) { G.Rows.Add(FamMakeRow(World, H, nullptr, Viewer)); }
	}
}

void XWPersonPanel::BuildFamily(const FXWWorld& World, FPersonHandle Handle, FXWPersonPanelData& Out)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->IsMonster() || !P->Civilization.IsSet() || (!World.IsPlayerControlled(P->Civilization) && !XWYogAbilities::IsRevealed(World, Handle))) { return; }   // 只给本国的人；别国的人看了面板这一回合也给（L9a-6）
	Out.bHasFamily = true;

	// 家族与族长
	const FNetNode Family = XWFamily::GetFamily(World, Handle);
	if (const FNetOrganization* Org = XWNetwork::FindOrganization(World, Family))
	{
		const FPersonHandle Head = XWFamily::GetFamilyHead(World, Family);
		Out.FamilyLine = !Head.IsSet()
			? XWText::Fmt(TEXT("PersonPanel.FamHouseNoHead"), TEXT("Family"), FText::FromString(Org->Name))
			: XWText::Fmt(TEXT("PersonPanel.FamHouse"), TEXT("Family"), FText::FromString(Org->Name), TEXT("Head"), Head == Handle ? XWText::Get(TEXT("PersonPanel.FamSelf")) : FText::FromString(XWFamily::GetDisplayName(World, Head)));
	}
	else
	{
		Out.FamilyLine = XWText::Str(TEXT("PersonPanel.FamNone"));
	}

	// 父母
	{
		FXWFamilyGroup& G = FamGroup(Out, TEXT("PersonPanel.FamParents"), TEXT("PersonPanel.FamUnknown"));
		if (const FPersonHandle F = XWKin::GetFather(World, Handle); F.IsSet()) { G.Rows.Add(FamMakeRow(World, F, TEXT("PersonPanel.FamFather"), Handle)); }
		if (const FPersonHandle M = XWKin::GetMother(World, Handle); M.IsSet()) { G.Rows.Add(FamMakeRow(World, M, TEXT("PersonPanel.FamMother"), Handle)); }
	}
	// 配偶：现任（政治联姻标出）、前配偶、亡配偶
	{
		FXWFamilyGroup& G = FamGroup(Out, TEXT("PersonPanel.FamSpouses"), TEXT("PersonPanel.FamUnmarried"));
		if (const FPersonHandle S = XWKin::GetSpouse(World, Handle); S.IsSet())
		{
			FXWFamilyRow Row = FamMakeRow(World, S, TEXT("PersonPanel.FamSpouse"), Handle);
			if (XWKin::IsPoliticalMarriage(World, Handle, S)) { Row.Line += TEXT(" · ") + XWText::Str(TEXT("PersonPanel.FamPolitical")); }
			G.Rows.Add(Row);
		}
		TArray<FPersonHandle> List;
		XWKin::GetExSpouses(World, Handle, List);
		for (FPersonHandle H : List) { G.Rows.Add(FamMakeRow(World, H, TEXT("PersonPanel.FamExSpouse"), Handle)); }
		XWKin::GetLateSpouses(World, Handle, List);
		for (FPersonHandle H : List) { G.Rows.Add(FamMakeRow(World, H, TEXT("PersonPanel.FamLateSpouse"), Handle)); }
	}
	// 子女、兄弟姐妹
	TArray<FPersonHandle> People;
	XWKin::GetChildren(World, Handle, People);
	FamAddAll(World, FamGroup(Out, TEXT("PersonPanel.FamChildren"), TEXT("PersonPanel.FamNoOne")), People, Handle);
	XWKin::GetSiblings(World, Handle, People);
	FamAddAll(World, FamGroup(Out, TEXT("PersonPanel.FamSiblings"), TEXT("PersonPanel.FamNoOne")), People, Handle);
	// 祖父母、孙辈：有才列（用户定甲）
	XWKin::GetGrandparents(World, Handle, People);
	if (People.Num() > 0) { FamAddAll(World, FamGroup(Out, TEXT("PersonPanel.FamGrandparents"), TEXT("PersonPanel.FamNoOne")), People, Handle); }
	XWKin::GetGrandchildren(World, Handle, People);
	if (People.Num() > 0) { FamAddAll(World, FamGroup(Out, TEXT("PersonPanel.FamGrandchildren"), TEXT("PersonPanel.FamNoOne")), People, Handle); }
}
