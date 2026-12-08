// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令：新敕令的对象检查与出差的人手检查

#include "World/Edicts.h"
#include "Progress/CivilizationProgress.h"
#include "World/EdictsShared.h"
#include "World/EdictActionsShared.h"
#include "World/Edicts.h"
#include "World/YogStart.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/BuildingTypes.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Diplomacy.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Market.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Oracles.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Captives.h"
#include "World/Bonds.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/CityPlans.h"
#include "World/Improving.h"
#include "World/Disasters.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWDiag.h"

namespace XWEdicts
{
namespace Shared
{
	// --- 新敕令：对象检查 --------------------------------------------------------

	// 赏罚的对象：本国的人、不是主角，再按每一道各自的条件
	static FCommandResult CheckRewardTarget(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, FPersonHandle King, const FEdictParams& P, const FPerson* Own, FName Id)
	{
		if (!Own || Own->bProtagonist) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		if (Id == TEXT("Reward"))
		{
			const float Gold = C.Slot == 1 ? P.RewardLarge : P.RewardSmall;
			if (XWHoldings::Get(World, PayerOf(World, Civ, C), EYieldType::Gold) < Gold) { return Fail(TEXT("NotEnoughGold"), C.bFlag ? TEXT("Command.EdictNoPrivyGold") : TEXT("Command.EdictNoGold")); }
		}
		if (Id == TEXT("GrantAppeasement"))   // 赐物：首都库里的安抚物或装备
		{
			const FItemInstance* It = World.Items.Find(C.Item);
			const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
			const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
			const bool bGiftable = ItemDef && (ItemDef->Category == XWItems::GetAppeasementCategory() || ItemDef->Category == XWItems::GetEquipmentCategory() || ItemDef->Tags.Contains(FName(TEXT("Giftable"))));   // 神谕的新道具带 Giftable
			if (!bGiftable || !(It->Where == FItemLocation::InCity(Capital))) { return Fail(TEXT("NoItem"), TEXT("Command.EdictNoAppeasement")); }
		}
		if (Id == TEXT("DockPay") && XWRevenue::GetSalary(World, C.Target) <= 0.0f) { return Fail(TEXT("NoSalary"), TEXT("Command.EdictNoSalary")); }   // 罚俸：他领着俸
		if (Id == TEXT("Recover") && XWRevenue::GetExposed(World, C.Target) <= 0.0f) { return Fail(TEXT("NothingExposed"), TEXT("Command.EdictNothingExposed")); }   // 追缴：巡查查出过他贪
		if (Id == TEXT("Favor"))
		{
			if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyFavorite"), TEXT("Command.EdictAlreadyFavorite")); }
			if (C.Target == King) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
			if (CountFavorites(World, King) >= P.FavoriteMax) { return Fail(TEXT("FavoriteFull"), TEXT("Command.EdictFavoriteFull")); }
		}
		if (Id == TEXT("Unfavor") && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(C.Target))) { return Fail(TEXT("NotFavorite"), TEXT("Command.EdictNotFavorite")); }
		if (Id == TEXT("Demote") || Id == TEXT("Dismiss"))   // 罢官同降职：他得有官
		{
			const FOfficeDef* Office = XWOffices::GetOffice(World, C.Target);
			if (!Office) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); }
		}
		if (Id == TEXT("Execute") && C.Target == King) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		if ((Id == TEXT("PromotePeer") || Id == TEXT("DemotePeer")) && !XWOffices::CanChangePeerage(World, Civ, C.Target, Id == TEXT("PromotePeer") ? 1 : -1)) { return Fail(TEXT("NoPeerage"), TEXT("Command.EdictNoPeerage")); }   // 晋爵、削爵
		if (Id == TEXT("Enfeoff") && !XWOffices::CanEnfeoffTo(World, C.TargetCity, C.Target)) { return Fail(TEXT("CannotEnfeoff"), TEXT("Command.EdictCannotEnfeoff")); }   // 分封
		if (Id == TEXT("GrantHereditary"))   // 准世袭：他有爵、还不世袭
		{
			if (XWOffices::GetTitleRank(World, C.Target) <= 0) { return Fail(TEXT("NotPeer"), TEXT("Command.EdictNotPeer")); }
			if (XWOffices::IsHereditary(World, C.Target)) { return Fail(TEXT("AlreadyHereditary"), TEXT("Command.EdictAlreadyHereditary")); }
		}
		if ((Id == TEXT("ConfirmFiefHeir") || Id == TEXT("ReassignFief")) && !XWOffices::CanInheritFief(World, C.TargetCity, C.Target)) { return Fail(TEXT("CannotInherit"), TEXT("Command.EdictCannotInherit")); }   // 袭爵（袭爵与封地上限）
		if (Id == TEXT("GrantSecretMemorial"))   // 特许密折：同时最多几个耳目
		{
			if (XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyEyes"), TEXT("Command.EdictAlreadyEyes")); }
			int32 Eyes = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Eyes")) && World.GetEntities().FindPerson(T.Target.AsPerson())) { ++Eyes; } } }
			if (Eyes >= XWParams::Get<FMemorialParams>().EyesMax) { return Fail(TEXT("EyesFull"), TEXT("Command.EdictEyesFull")); }
		}
		return Ok();
	}

	// 成全与拆散：另一个也是本国的人，再按每一道各自的条件
	static FCommandResult CheckPairTarget(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle Civ, const FEdictParams& P, FName Id)
	{
		const FPersonHandle B = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
		const FPerson* Other = OwnPerson(World, Civ, B);
		if (!Other || Other->bProtagonist || B == C.Target) { return Fail(TEXT("NotOurs"), TEXT("Command.EdictNotOurs")); }
		const bool bLovers = XWNetwork::HasLabel(World, FNetNode::Of(C.Target), TEXT("Lover"), FNetNode::Of(B));
		if (Id == TEXT("PermitMarriage"))   // 准婚：婚俗挡着的恋人，别的都能结
		{
			FName Why;
			if (!bLovers) { return Fail(TEXT("NotLovers"), TEXT("Command.EdictNotLovers")); }
			if (XWRomance::CustomAllows(World, C.Target, B)) { return Fail(TEXT("NotForbidden"), TEXT("Command.EdictNotForbidden")); }
			if (!XWFamily::CanMarry(World, C.Target, B, &Why, /*bIgnoreCustom*/ true)) { return FailText(TEXT("CannotMarry"), XWText::Str(*(FString(TEXT("Command.Marry")) + Why.ToString()))); }
		}
		if (Id == TEXT("ForbidMarriage") && XWNetwork::HasLabel(World, FNetNode::Of(C.Target), TEXT("MarriageBanned"), FNetNode::Of(B))) { return Fail(TEXT("AlreadyBanned"), TEXT("Command.EdictAlreadyBanned")); }
		if (Id == TEXT("Mediate"))   // 调解：两人之间有一边的仇恨或怨恨到线
		{
			auto Feud = [&World](FPersonHandle X, FPersonHandle Y) { return XWBonds::GetHate(World, X, Y); };   // 恨他多少
			if (FMath::Max(Feud(C.Target, B), Feud(B, C.Target)) < P.MediateFeud) { return Fail(TEXT("NoFeud"), TEXT("Command.EdictNoFeud")); }
		}
		if (Id == TEXT("Separate"))   // 拆散：Slot 0 流放、1 贬斥对象（另一方不动）
		{
			if (!bLovers) { return Fail(TEXT("NotLovers"), TEXT("Command.EdictNotLovers")); }
			if (C.Slot == 1 && !XWOffices::GetOffice(World, C.Target)) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); }
			if (C.Slot != 1 && !ExileCity(World, Civ, C.Target, B).IsSet()) { return Fail(TEXT("NoExile"), TEXT("Command.EdictNoExileCity")); }
		}
		return Ok();
	}

	FCommandResult CheckTarget(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FEdictParams& P = Params();
		const FPerson* Target = World.GetEntities().FindPerson(C.Target);
		const FPerson* Own = OwnPerson(World, Civ, C.Target);
		const FName Id = Def.Id;
		if (Def.Target == EEdictTarget::Person && !Target) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (Def.Target == EEdictTarget::City && !World.GetCities().Find(C.TargetCity)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (Def.Target == EEdictTarget::PersonOrCiv && !Target && !World.GetEntities().FindCivilization(C.TargetCiv)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }

		// 赏罚：对象是本国的人，不是主角
		if (Def.Class == EEdictClass::Reward)
		{
			if (const FCommandResult R = CheckRewardTarget(World, C, Civ, King, P, Own, Id); !R.bOk) { return R; }
		}
		if (IsPairEdict(Id))   // 成全与拆散：另一个也是本国的人
		{
			if (const FCommandResult R = CheckPairTarget(World, C, Civ, P, Id); !R.bOk) { return R; }
		}
		if (Id == TEXT("ReleaseHostage") && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Hostage"), FNetNode::Of(C.Target))) { return Fail(TEXT("NotHostage"), TEXT("Command.EdictNotHostage")); }   // 放了人质
		if (XWPacts::Handles(Id)) { return XWPacts::Check(World, Id, C, Civ); }   // 外交的盟约：对方的王当场按估价答
		if (XWCaptives::Handles(Id)) { return XWCaptives::Check(World, Id, C, Civ); }   // 囚的处置、下狱、劫掠、屠城
		if (Id == TEXT("AdoptPlan") && !XWCityPlans::FindProposed(World, C.TargetCity)) { return Fail(TEXT("NoProposal"), TEXT("Command.EdictNoPlanProposal")); }   // 采纳营建献策
		if (Id == TEXT("Construct"))   // 营建：本国分城的规划插一项到最前（Slot 种类 0 区域 · 1 建筑 · 2 神迹 · 3 改良，Ids[0] 是什么，Tile 哪一格）
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ || City->bIsCapital) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			const FCityPlanItem Item = PlanItemOf(C);
			if (!XWCityPlans::IsKnown(Item)) { return Fail(TEXT("BadPlanItem"), TEXT("Command.EdictBadPlanItem")); }
			const FCivilization* Owner = World.GetEntities().FindCivilization(Civ);
			if ((Item.Kind == ECityPlanKind::Building || Item.Kind == ECityPlanKind::District) && (!Owner || !XWProgress::IsUnlocked(EUnlockType::Building, Item.Id, Owner->Progress, World.GetTrees())))   // 楼没解锁（星位图没点亮）
			{
				return Fail(TEXT("BadPlanItem"), TEXT("Command.EdictBadPlanItem"));
			}
			// 改良（王点名修堤坝、水渠、林场等）：那一格要在这座城的领土上、现在就能修这种改良
			if (Item.Kind == ECityPlanKind::Improvement && (!City->OwnedTiles.Contains(Item.Tile) || XWImprove::CanBuildAt(World, Civ, Item.Tile, Item.Id) != EImproveResult::Ok))
			{
				return Fail(TEXT("BadPlanItem"), TEXT("Command.EdictBadPlanItem"));
			}
		}
		if (Id == TEXT("Remission") && !XWRevenue::CanGrantRemission(World, Civ, C.TargetCity)) { return Fail(TEXT("CannotRemit"), TEXT("Command.EdictCannotRemit")); }   // 减免
		if (Id == TEXT("AssignDuty")) { return CheckAssignDuty(World, Civ, C); }   // 指派专人：不占次数
		if (Id == TEXT("MoveFief") && !XWOffices::CanMoveFief(World, Civ, C.Target, C.TargetCity)) { return Fail(TEXT("CannotMoveFief"), TEXT("Command.EdictCannotMoveFief")); }   // 改封
		if (Id == TEXT("PosthumousPeer"))   // 追授爵位：本国的故人，Slot = 几等，比追授过的高
		{
			const FDeceasedRecord* R = OwnDeceased(World, Civ, C.Target);
			if (!R) { return Fail(TEXT("NotDeceased"), TEXT("Command.EdictNotDeceased")); }
			if (C.Slot < 1 || C.Slot > 5 || C.Slot <= static_cast<int32>(R->PosthumousRank)) { return Fail(TEXT("BadRank"), TEXT("Command.EdictBadRank")); }
		}
		if (Id == TEXT("Funeral"))   // 赐葬礼：这一次临世期间（上次临世以后）死的本国人，没赐过
		{
			const FDeceasedRecord* R = OwnDeceased(World, Civ, C.Target);
			if (!R) { return Fail(TEXT("NotDeceased"), TEXT("Command.EdictNotDeceased")); }
			if (R->bFuneral) { return Fail(TEXT("AlreadyBuried"), TEXT("Command.EdictAlreadyBuried")); }
			if (R->DiedTurn <= World.GetCurrentTurn() - FMath::Max(1, World.AgingParams.TurnsPerCourt)) { return Fail(TEXT("DiedLongAgo"), TEXT("Command.EdictDiedLongAgo")); }
		}
		if (Id == TEXT("PromoteFirst"))   // 优先晋升：本国人、还没到天使；同时点名的没满
		{
			const FPerson* T = OwnPerson(World, Civ, C.Target);
			if (!T || static_cast<int32>(T->Rank) >= static_cast<int32>(ESequenceRank::Angel)) { return Fail(TEXT("CannotRise"), TEXT("Command.EdictCannotRise")); }
			if (XWNetwork::HasLabel(World, FNetNode::Of(King), PromoteFirstKind, FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyFirst"), TEXT("Command.EdictAlreadyFirst")); }
			int32 Named = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T2 : Book->Ties) { if (T2.HasLabel(PromoteFirstKind) && World.GetEntities().FindPerson(T2.Target.AsPerson())) { ++Named; } } }
			if (Named >= P.PromoteFirstMax) { return Fail(TEXT("FirstFull"), TEXT("Command.EdictFirstFull")); }
		}
		if (Id == TEXT("Evaluate"))   // 考绩：点的人（People）都是本国有官职的；Ids 与 People 一一对上时是王改的档（Up / Keep / Dismiss）
		{
			if (C.People.Num() == 0) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			for (FPersonHandle H : C.People) { if (!OwnPerson(World, Civ, H) || !XWOffices::GetOffice(World, H)) { return Fail(TEXT("NoOffice"), TEXT("Command.EdictNoOffice")); } }
		}
		if (Id == TEXT("Release") && !IsOwnPrisoner(World, Civ, C.Target)) { return Fail(TEXT("NotPrisoner"), TEXT("Command.EdictNotPrisoner")); }   // 释放：黯影地牢里的本国人
		if (Id == TEXT("Pardon") && !IsOwnPrisoner(World, Civ, C.Target) && !XWRevenue::IsDocked(World, C.Target) && XWRevenue::GetExposed(World, C.Target) <= 0.0f) { return Fail(TEXT("NothingToPardon"), TEXT("Command.EdictNothingToPardon")); }   // 特赦：在押、在罚俸或有追缴
		if (Id == TEXT("RestorePeer") && XWOffices::GetPeerLost(World, Civ, C.Target) <= 0) { return Fail(TEXT("NeverStripped"), TEXT("Command.EdictNeverStripped")); }   // 恢复爵位：被削过
		if (Id == TEXT("Amnesty") && C.TargetCity.IsSet())   // 大赦一座城：本国的城
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		// 欺瞒神谕：bFlag true = 谎报完成，false = 拖着
		if (Id == TEXT("Subsidize") || Id == TEXT("PrivyGrant"))   // 拨款（国库 → 本国一座分城）、拨内帑（国库 → 王的个人持有）
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (Id == TEXT("Subsidize") && (!City || City->Civilization != Civ || City->bIsCapital)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.Amount <= 0.0f) { return Fail(TEXT("NeedAmount"), TEXT("Command.EdictNeedAmount")); }
			if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
		}
		return Ok();
	}

	/** 差事的承办人与小队：本国、成年、不是主角、没在办别的差事；仇人、情敌不肯同队 */
	FCommandResult CheckTeam(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C)
	{
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		const FPerson* Leader = OwnPerson(World, Civ, C.Actor);
		if (!Leader || Leader->bProtagonist || !XWLifeStage::IsAdult(*Leader)) { return Fail(TEXT("NoLeader"), TEXT("Command.EdictNoLeader")); }
		if (XWErrands::IsBusy(World, C.Actor)) { return Fail(TEXT("LeaderBusy"), TEXT("Command.EdictLeaderBusy")); }
		const FErrandKindDef* Kind = XWErrands::FindKind(Def.ErrandKind);
		if (Kind && Kind->bWalks && Def.ErrandKind != TEXT("Oracle") && Def.ErrandKind != TEXT("Explore") && (!Leader->IsOnMap() || !Leader->IsStanding())) { return Fail(TEXT("NotOnMap"), TEXT("Command.EdictLeaderNotOnMap")); }   // 要走路的（传教）：先站到地图上；神谕的小队在城里也能派
		for (FPersonHandle M : C.People)
		{
			const FPerson* Member = OwnPerson(World, Civ, M);
			if (!Member || Member->bProtagonist || M == C.Actor || XWErrands::IsBusy(World, M)) { return Fail(TEXT("BadMember"), TEXT("Command.EdictBadMember")); }
			if (XWNetwork::Get(World, FNetNode::Of(M), TEXT("Hatred"), FNetNode::Of(C.Actor)) >= XWParams::Get<FEdictParams>().TeamRefuseLine)
			{
				return Fail(TEXT("WontJoin"), TEXT("Command.EdictWontJoin"));
			}
		}
		if (Def.Id == TEXT("Bribe") && C.Amount < Params().BribeMinGold) { return FailText(TEXT("NeedGold"), XWText::Fmt(TEXT("Command.EdictBribeGold"), TEXT("Gold"), XWText::Int(FMath::CeilToInt(Params().BribeMinGold)))); }
		if (C.Amount > 0.0f && Def.Id == TEXT("Bribe") && XWHoldings::Get(World, PayerOf(World, Civ, C), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), C.bFlag ? TEXT("Command.EdictNoPrivyGold") : TEXT("Command.EdictNoGold")); }
		if (Def.Id == TEXT("Training") && C.Amount > 0.0f && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Divinity) < C.Amount) { return Fail(TEXT("NotEnoughDivinity"), TEXT("Command.EdictNoDivinity")); }
		if (Def.Id == TEXT("Preach") && !World.GetCities().Find(C.TargetCity)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }   // 本国、别国的城都能去
		if (Def.Id == TEXT("SowDiscord"))
		{
			const FPerson* Minister = World.GetEntities().FindPerson(C.Target);
			if (!Minister || Minister->Civilization == Civ || World.GetRulerOf(Minister->Civilization) == C.Target || !World.GetRulerOf(Minister->Civilization).IsSet()) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Inspect"))   // 巡查本国一座城
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization != Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Watch"))   // 监视本国一个人（不是王、不是承办人自己）
		{
			const FPerson* T = OwnPerson(World, Civ, C.Target);
			if (!T || C.Target == World.GetRulerOf(Civ) || C.Target == C.Actor) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Proxy"))   // 扶植别国一个人（不是那国的王，还没在派系里）
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			if (!T || T->IsMonster() || !T->Civilization.IsSet() || T->Civilization == Civ || World.GetRulerOf(T->Civilization) == C.Target || XWFactions::FindFactionOf(World, C.Target) != INDEX_NONE) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		if (Def.Id == TEXT("Assassinate"))   // 刺杀：别国的一个人；承办人 + 至多 1 个队员
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			if (!T || T->IsMonster() || T->Civilization == Civ || XWCaptives::IsCaptive(World, C.Target)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.People.Num() > 1) { return Fail(TEXT("TooMany"), TEXT("Command.AssassinTooMany")); }
		}
		if (Def.Id == TEXT("Honeytrap"))   // 美人计：别国的王或二级职位的人，要被承办人吸引
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			const FOfficeDef* Office = T ? XWOffices::GetOffice(World, C.Target) : nullptr;
			if (!T || T->IsMonster() || !T->Civilization.IsSet() || T->Civilization == Civ || !(World.GetRulerOf(T->Civilization) == C.Target || (Office && XWOffices::IsKingLevel(*Office)))) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (!XWBonds::IsAttracted(World, C.Target, C.Actor)) { return Fail(TEXT("NotAttracted"), TEXT("Command.EdictNotAttracted")); }
		}
		if (Def.Id == TEXT("Hostage"))   // 以情为质：他最在乎的人在本国城里
		{
			const FPerson* T = World.GetEntities().FindPerson(C.Target);
			const FPersonHandle Held = T ? XWRomance::GetMostCherished(World, C.Target) : FPersonHandle();
			const FCity* Where = World.GetCities().Find(World.GetCities().GetCityOf(Held));
			if (!T || T->IsMonster() || C.Target == World.GetRulerOf(Civ) || C.Target == C.Actor) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (!Held.IsSet() || !Where || Where->Civilization != Civ) { return Fail(TEXT("NoHostage"), TEXT("Command.EdictNoHostage")); }
			if (XWNetwork::HasLabel(World, FNetNode::Of(World.GetRulerOf(Civ)), TEXT("Hostage"), FNetNode::Of(C.Target))) { return Fail(TEXT("AlreadyHostage"), TEXT("Command.EdictAlreadyHostage")); }
		}
		if (Def.Id == TEXT("Relief") || Def.Id == TEXT("Purchase"))   // 赈灾、采买：本国（采买可以别国）的一座城，带国库的钱
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || (Def.Id == TEXT("Relief") && City->Civilization != Civ)) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
			if (C.Amount <= 0.0f) { return Fail(TEXT("NeedAmount"), TEXT("Command.EdictNeedAmount")); }
			if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < C.Amount) { return Fail(TEXT("NotEnoughGold"), TEXT("Command.EdictNoGold")); }
			if (Def.Id == TEXT("Purchase") && (C.Ids.Num() == 0 || C.Ids[0].IsNone())) { return Fail(TEXT("NoGoods"), TEXT("Command.EdictNoGoods")); }   // 买什么：道具种类（Appeasement / Equipment）或奇珍、战略资源的 Id
		}
		if (Def.Id == TEXT("InspectCase"))   // 巡察一事：本国一卷开着的、还没查过的案（Slot = 案号）
		{
			const FDocCase* Case = World.Documents.Cases.FindByPredicate([&C](const FDocCase& X) { return X.Thread == C.Slot; });
			if (!Case || Case->Civ != Civ || !Case->IsOpen()) { return Fail(TEXT("NoCase"), TEXT("Command.EdictNoCase")); }
			if (Case->InspectedTurn != INDEX_NONE) { return Fail(TEXT("CaseInspected"), TEXT("Command.EdictCaseInspected")); }
		}
		if (Def.Id == TEXT("Incite"))
		{
			const FCity* City = World.GetCities().Find(C.TargetCity);
			if (!City || City->Civilization == Civ) { return Fail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		}
		return Ok();
	}
}
	bool HasObject(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
	{
		using namespace Shared;
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FEntityRegistry& Ents = World.GetEntities();
		// 本国在世的人（不算化身）里有没有一个满足 Pred 的
		auto AnyOwn = [&World, &Ents, Civ](TFunctionRef<bool(FPersonHandle, const FPerson&)> Pred)
		{
			bool bAny = false;
			Ents.ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (!bAny && P.Civilization == Civ && !P.bProtagonist && Pred(H, P)) { bAny = true; } });
			return bAny;
		};
		// 本国的人对本国另一个人有没有某种关系（恋人、仇怨到线）
		auto AnyOwnPair = [&](TFunctionRef<bool(FPersonHandle, FPersonHandle, const FRelationTie&)> Pred)
		{
			return AnyOwn([&](FPersonHandle H, const FPerson&)
			{
				const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
				if (!Book) { return false; }
				for (const FRelationTie& T : Book->Ties)
				{
					const FPersonHandle O = T.Target.AsPerson();
					const FPerson* Other = O.IsSet() ? Ents.FindPerson(O) : nullptr;
					if (Other && Other->Civilization == Civ && !Other->bProtagonist && O != H && Pred(H, O, T)) { return true; }
				}
				return false;
			});
		};
		TArray<FCivilizationHandle> Known;
		XWDiplomacy::GetKnownCivilizations(World, Civ, Known);
		auto AnyKnown = [&Known](TFunctionRef<bool(FCivilizationHandle)> Pred) { for (FCivilizationHandle O : Known) { if (Pred(O)) { return true; } } return false; };
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		auto HasLords = [&]() { return AnyOwn([&World](FPersonHandle H, const FPerson&) { return XWOffices::GetTitleRank(World, H) > 0; }); };

		// 圣职与恩宠
		if (Id == TEXT("Demote") || Id == TEXT("Dismiss") || Id == TEXT("Evaluate") || Id == TEXT("Appoint")) { return AnyOwn([&World](FPersonHandle H, const FPerson&) { return XWOffices::GetOffice(World, H) != nullptr; }); }
		if (Id == TEXT("Unfavor")) { return AnyOwn([&World, King](FPersonHandle H, const FPerson&) { return XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(H)); }); }
		// 爵位与封地
		if (Id == TEXT("PromotePeer") || Id == TEXT("DemotePeer")) { return HasLords(); }
		if (Id == TEXT("GrantHereditary")) { return AnyOwn([&World](FPersonHandle H, const FPerson&) { return XWOffices::GetTitleRank(World, H) > 0 && !XWOffices::IsHereditary(World, H); }); }
		if (Id == TEXT("RestorePeer")) { return AnyOwn([&World, Civ](FPersonHandle H, const FPerson&) { return XWOffices::GetPeerLost(World, Civ, H) > 0; }); }
		if (Id == TEXT("Enfeoff") || Id == TEXT("Subsidize")) { return Cities.Num() > 1; }   // 首都以外有城
		if (Id == TEXT("ReassignFief")) { for (FCityHandle C : Cities) { if (XWOffices::IsFiefAwaitingHeir(World, C)) { return true; } } return false; }
		if (Id == TEXT("Construct"))   // 分城里还有能升的楼
		{
			for (FCityHandle C : Cities)
			{
				const FCity* City = World.GetCities().Find(C);
				if (!City || City->bIsCapital) { continue; }
				TArray<FDistrictHandle> Ds;
				World.GetDistricts().GetDistrictsOf(C, Ds);
				const FCivilization* Owner = World.GetEntities().FindCivilization(Civ);
				for (FDistrictHandle H : Ds)
				{
					const FDistrict* D = World.GetDistricts().Find(H);
					const FBuildingDef* Next = D ? XWBuilding::FindNext(D->Building) : nullptr;
					if (Next && Owner && XWProgress::IsUnlocked(EUnlockType::Building, Next->Id, Owner->Progress, World.GetTrees())) { return true; }   // 解锁了的下一级
				}
				TArray<FCityPlanItem> Suggested;   // 献策能列的新区域、神迹（谕令单的营建项同这一份）
				XWCityPlans::Suggest(World, C, Suggested);
				if (Suggested.Num() > 0) { return true; }
			}
			return false;
		}
		if (Id == TEXT("AssignDuty")) { for (FName Duty : GetDutyKinds()) { if (!XWInstitutions::IsDutyTakenOver(World, Civ, Duty)) { return true; } } return false; }
		if (Id == TEXT("MoveFief")) { return Cities.Num() > 1 && HasLords(); }
		// 俸禄、贪污、牢狱
		if (Id == TEXT("DockPay")) { return AnyOwn([&World](FPersonHandle H, const FPerson&) { return XWRevenue::GetSalary(World, H) > 0.0f; }); }
		if (Id == TEXT("Recover")) { return AnyOwn([&World](FPersonHandle H, const FPerson&) { return XWRevenue::GetExposed(World, H) > 0.0f; }); }
		if (Id == TEXT("Release")) { return AnyOwn([&World, Civ](FPersonHandle H, const FPerson&) { return IsOwnPrisoner(World, Civ, H); }); }
		if (Id == TEXT("Pardon")) { return AnyOwn([&World, Civ](FPersonHandle H, const FPerson&) { return IsOwnPrisoner(World, Civ, H) || XWRevenue::IsDocked(World, H) || XWRevenue::GetExposed(World, H) > 0.0f; }); }
		// 婚事
		if (Id == TEXT("Separate")) { return AnyOwnPair([](FPersonHandle, FPersonHandle, const FRelationTie& T) { return T.HasLabel(TEXT("Lover")); }); }
		if (Id == TEXT("Mediate"))
		{
			const float Line = Params().MediateFeud;
			return AnyOwnPair([&World, Line](FPersonHandle A, FPersonHandle B, const FRelationTie&) { return XWBonds::GetHate(World, A, B) >= Line; });
		}
		// 故人
		if (Id == TEXT("PosthumousPeer") || Id == TEXT("Funeral"))
		{
			const bool bFuneral = Id == TEXT("Funeral");
			const int32 Since = World.GetCurrentTurn() - FMath::Max(1, World.AgingParams.TurnsPerCourt);
			for (const TPair<FPersonHandle, FDeceasedRecord>& D : World.Deceased)
			{
				if (D.Value.Civ != Civ || Ents.FindPerson(D.Key)) { continue; }
				if (!bFuneral || (!D.Value.bFuneral && D.Value.DiedTurn > Since)) { return true; }
			}
			return false;
		}
		// 国策
		if (Id == TEXT("RevokePolicy")) { TArray<const FPolicyDef*> On; XWPolicies::GetEnacted(World, Civ, On); return On.Num() > 0; }
		// 别国：盟友、附庸、交战、认识
		if (Id == TEXT("BreakAlliance")) { return AnyKnown([&World, Civ](FCivilizationHandle O) { return XWPacts::AreAllies(World, Civ, O); }); }
		if (Id == TEXT("ReleaseVassal")) { return AnyKnown([&World, Civ](FCivilizationHandle O) { return XWPacts::GetSuzerain(World, O) == Civ; }); }
		if (Id == TEXT("MakePeace")) { return AnyKnown([&Ents, Civ](FCivilizationHandle O) { return XWRelations::IsAtWar(Ents, Civ, O); }); }
		if (Id == TEXT("AidAlly"))
		{
			return AnyKnown([&](FCivilizationHandle Ally)
			{
				if (!XWPacts::AreAllies(World, Civ, Ally)) { return false; }
				TArray<FCivilizationHandle> All;
				Ents.GetAllCivilizations(All);
				for (FCivilizationHandle X : All) { if (X != Civ && X != Ally && XWRelations::IsAtWar(Ents, Ally, X)) { return true; } }
				return false;
			});
		}
		if (Id == TEXT("DeclareWar") || Id == TEXT("SurpriseWar") || Id == TEXT("HolyWar"))   // 对象清单只列接触过的国（ListTargets 同一条线）
		{
			const FEdictDef* Def = Find(Id);
			TArray<FEdictChoice> Targets;
			if (Def) { ListTargets(World, Civ, *Def, Targets); }
			return !Def || Targets.Num() > 0;
		}
		if (Id == TEXT("MarriageAlliance")
			|| Id == TEXT("SowDiscord") || Id == TEXT("Proxy") || Id == TEXT("Assassinate") || Id == TEXT("Honeytrap") || Id == TEXT("Incite"))
		{
			return Known.Num() > 0;   // 一国都没接触过：没有可下的对象
		}
		// 神与神谕
		if (Id == TEXT("ShubExpedition")) { return World.GetEntities().FindPerson(World.Adam) != nullptr; }   // 亚当死了就再也去不成
		// 物品、祈愿：看那一栏的候选（候选表本身是全的，不受「试前 24 个」的限制）
		if (Id == TEXT("GiftLuxury") || Id == TEXT("GrantAppeasement") || Id == TEXT("InspectCase"))
		{
			const FEdictDef* Def = Find(Id);
			if (!Def) { return true; }
			const FName Field = Id == TEXT("GiftLuxury") ? FName(TEXT("Luxury")) : Id == TEXT("GrantAppeasement") ? FName(TEXT("Item")) : FName(TEXT("Case"));
			TArray<FEdictChoice> Choices;
			FXWCommand Draft;
			Draft.Issuer = King;
			ListFieldChoices(World, Civ, *Def, Field, Draft, Choices);
			return Choices.Num() > 0;
		}
		return true;   // 别的敕令不看有没有对象（只灰不藏）
	}
} // namespace XWEdicts
