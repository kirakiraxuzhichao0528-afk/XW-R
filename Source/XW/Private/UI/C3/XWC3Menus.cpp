// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWC3Menus.h"

#include "UI/C3/SXWTalkWindow.h"

#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWExplorePanel.h"
#include "UI/C3/SXWTileCard.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "World/Adam.h"
#include "World/CityDefense.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Exploration.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/TileTypes.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"
#include "Game/XWGameLog.h"

namespace XWC3MenusImpl
{
	TFunction<void(FPersonHandle)>& PersonOpener() { static TFunction<void(FPersonHandle)> V = [](FPersonHandle H) { XWC3Person::Open(H); }; return V; }
	TFunction<void(FCityHandle)>& CityOpener() { static TFunction<void(FCityHandle)> V = [](FCityHandle C) { XWC3City::Open(C); }; return V; }
	TMap<FName, TFunction<void(int32)>>& TileOpeners()
	{
		static TMap<FName, TFunction<void(int32)>> V = {
			{ FName(TEXT("Tile")), [](int32 T) { XWC3Tile::Open(T); } },
			{ FName(TEXT("Explore")), [](int32 T)
				{
					const FXWWorld* W = XWC3Court::World();
					const FExploreSite* Site = W ? XWExploration::FindSiteAt(*W, T) : nullptr;
					if (Site) { XWC3Explore::Open(Site->Id); } else { XWC3Explore::OpenLeaf(T); }
				} } };
		return V;
	}
	/** 这一格有没有探索点（神迹或落叶之地） */
	bool HasExplore(int32 Tile)
	{
		const FXWWorld* W = XWC3Court::World();
		return W && (XWExploration::FindSiteAt(*W, Tile) || !XWExploration::GetLeafKindAt(*W, Tile).IsNone());
	}

	FText NodeName(const FXWWorld& W, FNetNode N) { return N.IsSet() ? FText::FromString(XWNetwork::GetNodeName(W, N)) : FText::GetEmpty(); }

	/** 一格的中心（人：站着的那格，城里的取城心） */
	int32 TileOfPerson(const FXWWorld& W, FPersonHandle H)
	{
		const FPerson* P = W.GetEntities().FindPerson(H);
		if (!P) { return INDEX_NONE; }
		if (P->IsOnMap()) { return P->TileIndex; }
		const FCity* C = W.GetCities().Find(W.GetCities().GetCityOf(H));
		return C ? C->CenterTile : INDEX_NONE;
	}

	/** 照指令层检查：能不能、不能时的原因 */
	bool CanIssue(FXWCommand C, FText& Why)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return false; }
		C.Issuer = W->GetProtagonist();
		C.Source = ECommandSource::Player;
		const FCommandResult R = XWCommand::Check(*W, C);
		if (!R.bOk) { Why = FText::FromString(R.Text); }
		return R.bOk;
	}

	XWC3::FMenuItem PowerItem(const TCHAR* NameKey, const FXWCommand& C, const FText& Note, bool bCourtBlocked)
	{
		XWC3::FMenuItem M;
		M.Icon = TEXT("presence");
		M.Text = XWText::Get(NameKey);
		M.bPower = true;
		FText Why;
		M.bEnabled = !bCourtBlocked && CanIssue(C, Why);
		M.Note = bCourtBlocked ? XWText::Get(TEXT("UI.Menu.NeedCourtEnd")) : M.bEnabled ? Note : Why;
		const FXWCommand Cmd = C;
		M.OnClicked = FSimpleDelegate::CreateLambda([Cmd]()
		{
			const FCommandResult R = XWC3Court::Issue(Cmd);
			UE_LOG(LogXW, Log, TEXT("[XW.UI] power %s: %s %s"), GetCommandVerbId(Cmd.Verb), *R.Code, *R.Text);
		});
		return M;
	}

	FText CostNote(EYogAbility A)
	{
		const FXWWorld* W = XWC3Court::World();
		const float Cost = W ? XWYogAbilities::GetCost(*W, A) : 0.f;
		return Cost <= 0.f ? XWText::Get(TEXT("UI.Menu.FirstFree")) : XWTheme::Fmt(TEXT("UI.Menu.Divinity"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost)));
	}

	/** 无所不知、无处不在两项（临世里只亮无所不知） */
	void AddPlacePowers(TArray<XWC3::FMenuItem>& Items, int32 Tile, bool bSeparator)
	{
		const FXWWorld* W = XWC3Court::World();
		const bool bInCourt = W && XWCourtDay::IsInCourt(*W);
		FXWCommand A; A.Verb = ECommandVerb::YogPresence; A.Tile = Tile;
		XWC3::FMenuItem M1 = PowerItem(TEXT("UI.Powers.Omniscience"), A, XWText::Get(TEXT("UI.Menu.PlaceFree")), false);
		M1.bSeparatorBefore = bSeparator;
		Items.Add(M1);
		FXWCommand B; B.Verb = ECommandVerb::YogOmnipresence; B.Tile = Tile;
		Items.Add(PowerItem(TEXT("UI.Powers.Omnipresence"), B, CostNote(EYogAbility::Omnipresence), bInCourt));
	}

	XWC3::FMenuItem OpenItem(const TCHAR* NameKey, const TCHAR* Icon, bool bOn, int32 Step, FSimpleDelegate Do)
	{
		XWC3::FMenuItem M;
		M.Icon = Icon;
		M.Text = XWText::Get(NameKey);
		M.bEnabled = bOn;
		M.Note = bOn ? FText::GetEmpty() : XWTheme::Fmt(TEXT("UI.Hud.NavLater"), TEXT("N"), XWText::Int(Step));
		M.OnClicked = Do;
		return M;
	}

	XWC3::FMenuItem FocusItem(int32 Tile)
	{
		XWC3::FMenuItem M;
		M.Icon = TEXT("locate");
		M.Text = XWText::Get(TEXT("UI.Menu.ShowOnMap"));
		M.bSeparatorBefore = true;
		M.OnClicked = FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); });
		return M;
	}

	void Show(const FText& Head, const TArray<XWC3::FMenuItem>& Items, const FVector2D& At)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		Host->ShowMenu(XWC3::ContextMenu(XWC3::Label(Head, XWTheme::Sans(XWTheme::ESize::S, true), XWTheme::Cream), Items, 280.f), At);
	}

	FText TileHead(const FXWWorld& W, int32 Tile)
	{
		const FText Terrain = FText::FromString(GetTerrainName(W.GetMap().GetTile(Tile).Terrain));
		const FCityHandle Owner = W.GetCities().GetTileOwner(Tile);
		const FCity* C = Owner.IsSet() ? W.GetCities().Find(Owner) : nullptr;
		const FText Whose = C ? NodeName(W, FNetNode::Of(C->Civilization)) : XWText::Get(TEXT("UI.Menu.NoOwner"));
		return FText::Format(FText::FromString(TEXT("{0} · {1}")), Terrain, Whose);
	}
}

namespace XWC3Menus
{
	using namespace XWC3MenusImpl;

	void SetPersonOpener(TFunction<void(FPersonHandle)> Open) { PersonOpener() = MoveTemp(Open); }
	void SetCityOpener(TFunction<void(FCityHandle)> Open) { CityOpener() = MoveTemp(Open); }
	void SetTileOpener(FName Kind, TFunction<void(int32)> Open) { TileOpeners().Add(Kind, MoveTemp(Open)); }

	void ShowPerson(FPersonHandle H, const FVector2D& At)
	{
		const FXWWorld* W = XWC3Court::World();
		const FPerson* P = W ? W->GetEntities().FindPerson(H) : nullptr;
		if (!P) { return; }
		const FOfficeDef* O = XWOffices::GetOffice(*W, H);
		FText Head = FText::Format(FText::FromString(TEXT("{0} · {1}")), NodeName(*W, FNetNode::Of(H)), NodeName(*W, FNetNode::Of(P->Civilization)));
		if (O) { Head = FText::Format(FText::FromString(TEXT("{0} · {1}")), Head, XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name")))); }
		const int32 Tile = TileOfPerson(*W, H);
		const bool bInCourt = XWCourtDay::IsInCourt(*W);
		TArray<XWC3::FMenuItem> Items;
		const TFunction<void(FPersonHandle)> Opener = PersonOpener();
		Items.Add(OpenItem(TEXT("UI.Menu.ViewPerson"), TEXT("person"), static_cast<bool>(Opener), 12, FSimpleDelegate::CreateLambda([Opener, H]() { if (Opener) { Opener(H); } })));
		// 听心声：亚当在囚走万子同感（不花），否则看这个人（加价）
		const bool bKin = XWAdam::IsCaged(*W);
		FXWCommand L; L.Verb = bKin ? ECommandVerb::YogPanel : ECommandVerb::YogLook; L.Target = H;
		XWC3::FMenuItem Listen = PowerItem(TEXT("UI.Menu.Listen"), L, bKin ? XWText::Get(TEXT("UI.Menu.AdamLent")) : CostNote(EYogAbility::LookPerson), false);
		Listen.Icon = TEXT("listen");
		Listen.bSeparatorBefore = true;
		Items.Add(Listen);
		// 召见：临世里去召见段；年里召见和突发案有关的人（规则照每年名额与有没有关系判，不行写原因）
		XWC3::FMenuItem Summon;
		Summon.Icon = TEXT("summon");
		Summon.Text = XWText::Get(TEXT("UI.Menu.Summon"));
		const bool bOwnPerson = P->Civilization == XWC3Court::YogCiv();
		FText YearWhy;
		const bool bYear = !bInCourt && bOwnPerson && XWC3Talk::CanSummonInYear(H, YearWhy);
		Summon.bEnabled = bInCourt || bYear;
		Summon.Note = Summon.bEnabled ? FText::GetEmpty() : YearWhy;
		Summon.OnClicked = FSimpleDelegate::CreateLambda([H, bInCourt]()
		{
			if (!bInCourt) { XWC3Talk::SummonInYear(H); return; }
			if (TSharedPtr<SXWCourtShell> S = SXWCourtShell::Current().Pin()) { S->EnterSegment(TEXT("Seg.Summons")); }
		});
		if (bOwnPerson && (bInCourt || XWC3Talk::AnySuddenCase())) { Items.Add(Summon); }   // 别国的人、年里一份突发祈愿都没有时不列
		if (Tile != INDEX_NONE)
		{
			FXWCommand B; B.Verb = ECommandVerb::YogOmnipresence; B.Tile = Tile;
			Items.Add(PowerItem(TEXT("UI.Powers.Omnipresence"), B, CostNote(EYogAbility::Omnipresence), bInCourt));
			Items.Add(FocusItem(Tile));
		}
		Show(Head, Items, At);
	}

	void ShowCity(FCityHandle CH, const FVector2D& At)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCity* C = W ? W->GetCities().Find(CH) : nullptr;
		if (!C) { return; }
		const FPersonHandle Lord = XWGovernor::GetGovernor(*W, CH);
		FText Head = FText::Format(FText::FromString(TEXT("{0} · {1}")), FText::FromString(C->Name), C->Civilization == XWC3Court::YogCiv() ? XWText::Get(TEXT("UI.Menu.OwnCiv")) : NodeName(*W, FNetNode::Of(C->Civilization)));
		if (Lord.IsSet()) { Head = FText::Format(FText::FromString(TEXT("{0} · {1}")), Head, XWTheme::Fmt(TEXT("UI.Menu.Lord"), TEXT("Who"), NodeName(*W, FNetNode::Of(Lord)))); }
		TArray<XWC3::FMenuItem> Items;
		const TFunction<void(FCityHandle)> Opener = CityOpener();
		Items.Add(OpenItem(TEXT("UI.Menu.ViewCity"), TEXT("locate"), static_cast<bool>(Opener), 13, FSimpleDelegate::CreateLambda([Opener, CH]() { if (Opener) { Opener(CH); } })));
		AddPlacePowers(Items, C->CenterTile, true);
		const TFunction<void(int32)>* TileOpen = TileOpeners().Find(TEXT("Tile"));
		const int32 Tile = C->CenterTile;
		XWC3::FMenuItem Info = OpenItem(TEXT("UI.Menu.TileInfo"), TEXT("locate"), TileOpen != nullptr, 20, FSimpleDelegate::CreateLambda([Tile]() { if (const TFunction<void(int32)>* F = TileOpeners().Find(TEXT("Tile"))) { (*F)(Tile); } }));
		Info.bSeparatorBefore = true;
		Items.Add(Info);
		XWC3::FMenuItem Focus = FocusItem(Tile);
		Focus.bSeparatorBefore = false;
		Items.Add(Focus);
		Show(Head, Items, At);
	}

	void ShowForTile(int32 Tile, const FVector2D& At)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || !W->GetGrid().IsValidIndex(Tile)) { return; }
		FPersonHandle Here;
		W->GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (!Here.IsSet() && P.IsOnMap() && P.TileIndex == Tile && !P.IsMonster()) { Here = H; } });
		if (Here.IsSet()) { ShowPerson(Here, At); return; }   // 人 > 城 > 地块
		const FCityHandle City = XWCityDefense::GetCityAtCenter(*W, Tile);
		if (City.IsSet()) { ShowCity(City, At); return; }
		TArray<XWC3::FMenuItem> Items;
		const TFunction<void(int32)>* TileOpen = TileOpeners().Find(TEXT("Tile"));
		Items.Add(OpenItem(TEXT("UI.Menu.TileInfo"), TEXT("locate"), TileOpen != nullptr, 20, FSimpleDelegate::CreateLambda([Tile]() { if (const TFunction<void(int32)>* F = TileOpeners().Find(TEXT("Tile"))) { (*F)(Tile); } })));
		AddPlacePowers(Items, Tile, true);
		const FCityHandle Owner = W->GetCities().GetTileOwner(Tile);
		const TFunction<void(FCityHandle)> Opener = CityOpener();
		if (Owner.IsSet())
		{
			XWC3::FMenuItem M = OpenItem(TEXT("UI.Menu.ViewCity"), TEXT("locate"), static_cast<bool>(Opener), 13, FSimpleDelegate::CreateLambda([Opener, Owner]() { if (Opener) { Opener(Owner); } }));
			M.bSeparatorBefore = true;
			Items.Add(M);
		}
		if (const TFunction<void(int32)>* Ex = HasExplore(Tile) ? TileOpeners().Find(TEXT("Explore")) : nullptr)
		{
			const TFunction<void(int32)> F = *Ex;
			XWC3::FMenuItem M = OpenItem(TEXT("UI.Menu.ViewExplore"), TEXT("locate"), true, 20, FSimpleDelegate::CreateLambda([F, Tile]() { F(Tile); }));
			M.bSeparatorBefore = !Owner.IsSet();
			Items.Add(M);
		}
		Show(TileHead(*W, Tile), Items, At);
	}
}
