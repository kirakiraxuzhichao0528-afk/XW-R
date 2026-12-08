// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Commands.h"
#include "Core/XWDiag.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "Core/XWParams.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Authority.h"
#include "World/Tastes.h"
#include "World/Modifiers.h"
#include "Entity/BuildingTypes.h"
#include "Entity/LifeStage.h"
#include "World/Family.h"
#include "World/Obedience.h"
#include "World/BattleState.h"
#include "Story/StoryEngine.h"
#include "World/Chronicle.h"
#include "World/AIRules.h"
#include "World/Rules.h"
#include "World/MoveOrders.h"
#include "World/CityYields.h"
#include "Movement/MovementRules.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Entity/DistrictRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/Regime.h"
#include "World/Offices.h"
#include "World/SkillResearch.h"
#include "World/Commerce.h"
#include "Entity/DistrictTypes.h"
#include "World/BuildingTiles.h"
#include "World/BattleZones.h"
#include "World/CityBorders.h"
#include "World/CityDefense.h"
#include "World/Loyalty.h"
#include "World/Crafting.h"
#include "World/ProductionItem.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/TradeRoutes.h"
#include "World/Wonders.h"
#include "World/Combat.h"
#include "World/Pacts.h"
#include "World/Captives.h"
#include "World/Market.h"
#include "World/Dialogue.h"
#include "World/Diplomacy.h"
#include "World/Equipping.h"
#include "World/Improving.h"
#include "World/CityGrowth.h"
#include "World/GodWar.h"
#include "World/Ultimates.h"
#include "World/Governor.h"
#include "World/Oracles.h"
#include "World/PlayerEvents.h"
#include "World/Missionary.h"
#include "World/Sequence.h"
#include "World/SkillSlots.h"
#include "World/Exploration.h"
#include "World/UnitActions.h"
#include "Entity/NameTable.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"
#include "World/CivilizationBirth.h"
#include "World/WorldMovement.h"
#include "World/Edicts.h"
#include "World/Policies.h"
#include "World/Memorials.h"
#include "World/YogAbilities.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

/** 英文 Id：指令日志 JSON、场景里写它 */
const TCHAR* GetCommandRoleId(ECommandRole Role)
{
	switch (Role)
	{
	case ECommandRole::Person:       return TEXT("Person");
	case ECommandRole::City:         return TEXT("City");
	case ECommandRole::Civilization: return TEXT("Civilization");
	default:                         return TEXT("?");
	}
}

const TCHAR* GetCommandRoleName(ECommandRole Role)
{
	switch (Role)
	{
	case ECommandRole::Person:       return XWText::Ptr(TEXT("Enum.ECommandRole.Person"));
	case ECommandRole::City:         return XWText::Ptr(TEXT("Enum.ECommandRole.City"));
	case ECommandRole::Civilization: return XWText::Ptr(TEXT("Enum.ECommandRole.Civilization"));
	default:                         return TEXT("?");
	}
}

const TCHAR* GetCommandSourceName(ECommandSource Source)
{
	switch (Source)
	{
	case ECommandSource::Rule:     return XWText::Ptr(TEXT("Enum.ECommandSource.Rule"));
	case ECommandSource::Model:    return XWText::Ptr(TEXT("Enum.ECommandSource.Model"));
	case ECommandSource::Player:   return XWText::Ptr(TEXT("Enum.ECommandSource.Player"));
	case ECommandSource::Scenario: return XWText::Ptr(TEXT("Enum.ECommandSource.Scenario"));
	case ECommandSource::Dev:      return XWText::Ptr(TEXT("Enum.ECommandSource.Dev"));
	default:                       return TEXT("?");
	}
}

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetCommandSourceName */
const TCHAR* GetCommandSourceId(ECommandSource Value)
{
	switch (Value)
	{
	case ECommandSource::Rule: return TEXT("Rule");
	case ECommandSource::Model: return TEXT("Model");
	case ECommandSource::Player: return TEXT("Player");
	case ECommandSource::Scenario: return TEXT("Scenario");
	case ECommandSource::Dev: return TEXT("Dev");
	default: return TEXT("?");
	}
}

const TCHAR* GetCommandVerbName(ECommandVerb Verb)
{
	switch (Verb)
	{
	case ECommandVerb::Move:                return XWText::Ptr(TEXT("Enum.ECommandVerb.Move"));
	case ECommandVerb::LeaveCity:           return XWText::Ptr(TEXT("Enum.ECommandVerb.LeaveCity"));
	case ECommandVerb::EnterCity:           return XWText::Ptr(TEXT("Enum.ECommandVerb.EnterCity"));
	case ECommandVerb::Attack:              return XWText::Ptr(TEXT("Enum.ECommandVerb.Attack"));
	case ECommandVerb::Pass:                return XWText::Ptr(TEXT("Enum.ECommandVerb.Pass"));
	case ECommandVerb::ExecuteFallen:       return XWText::Ptr(TEXT("Enum.ECommandVerb.ExecuteFallen"));
	case ECommandVerb::CaptureFallen:       return XWText::Ptr(TEXT("Enum.ECommandVerb.CaptureFallen"));
	case ECommandVerb::MarketBuy:           return XWText::Ptr(TEXT("Enum.ECommandVerb.MarketBuy"));
	case ECommandVerb::MarketSell:          return XWText::Ptr(TEXT("Enum.ECommandVerb.MarketSell"));
	case ECommandVerb::AuctionSubmit:       return XWText::Ptr(TEXT("Enum.ECommandVerb.AuctionSubmit"));
	case ECommandVerb::AuctionBid:          return XWText::Ptr(TEXT("Enum.ECommandVerb.AuctionBid"));
	case ECommandVerb::MarketConsign:       return XWText::Ptr(TEXT("Enum.ECommandVerb.MarketConsign"));
	case ECommandVerb::Speak:               return XWText::Ptr(TEXT("Enum.ECommandVerb.Speak"));
	case ECommandVerb::DialogueReply:       return XWText::Ptr(TEXT("Enum.ECommandVerb.DialogueReply"));
	case ECommandVerb::RescueFallen:        return XWText::Ptr(TEXT("Enum.ECommandVerb.RescueFallen"));
	case ECommandVerb::Improve:             return XWText::Ptr(TEXT("Enum.ECommandVerb.Improve"));
	case ECommandVerb::TileAction:          return XWText::Ptr(TEXT("Enum.ECommandVerb.TileAction"));
	case ECommandVerb::Explore:             return XWText::Ptr(TEXT("Enum.ECommandVerb.Explore"));
	case ECommandVerb::ExploreSite:         return XWText::Ptr(TEXT("Enum.ECommandVerb.ExploreSite"));
	case ECommandVerb::Preach:              return XWText::Ptr(TEXT("Enum.ECommandVerb.Preach"));
	case ECommandVerb::StopPreach:          return XWText::Ptr(TEXT("Enum.ECommandVerb.StopPreach"));
	case ECommandVerb::Promote:             return XWText::Ptr(TEXT("Enum.ECommandVerb.Promote"));
	case ECommandVerb::Equip:               return XWText::Ptr(TEXT("Enum.ECommandVerb.Equip"));
	case ECommandVerb::Unequip:             return XWText::Ptr(TEXT("Enum.ECommandVerb.Unequip"));
	case ECommandVerb::SlotSkill:           return XWText::Ptr(TEXT("Enum.ECommandVerb.SlotSkill"));
	case ECommandVerb::UnslotSkill:         return XWText::Ptr(TEXT("Enum.ECommandVerb.UnslotSkill"));
	case ECommandVerb::FoundCity:           return XWText::Ptr(TEXT("Enum.ECommandVerb.FoundCity"));
	case ECommandVerb::EnqueueBuilding:     return XWText::Ptr(TEXT("Enum.ECommandVerb.EnqueueBuilding"));
	case ECommandVerb::EnqueueWonder:       return XWText::Ptr(TEXT("Enum.ECommandVerb.EnqueueWonder"));
	case ECommandVerb::Purchase:            return XWText::Ptr(TEXT("Enum.ECommandVerb.Purchase"));
	case ECommandVerb::StartProject:        return XWText::Ptr(TEXT("Enum.ECommandVerb.StartProject"));
	case ECommandVerb::StopProject:         return XWText::Ptr(TEXT("Enum.ECommandVerb.StopProject"));
	case ECommandVerb::CityAttack:          return XWText::Ptr(TEXT("Enum.ECommandVerb.CityAttack"));
	case ECommandVerb::Raze:                return XWText::Ptr(TEXT("Enum.ECommandVerb.Raze"));
	case ECommandVerb::Liberate:            return XWText::Ptr(TEXT("Enum.ECommandVerb.Liberate"));
	case ECommandVerb::OpenTradeRoute:      return XWText::Ptr(TEXT("Enum.ECommandVerb.OpenTradeRoute"));
	case ECommandVerb::SetResearch:         return XWText::Ptr(TEXT("Enum.ECommandVerb.SetResearch"));
	case ECommandVerb::Guard:               return XWText::Ptr(TEXT("Enum.ECommandVerb.Guard"));
	case ECommandVerb::LiftGuard:           return XWText::Ptr(TEXT("Enum.ECommandVerb.LiftGuard"));
	case ECommandVerb::FormalWar:           return XWText::Ptr(TEXT("Enum.ECommandVerb.FormalWar"));
	case ECommandVerb::SurpriseWar:         return XWText::Ptr(TEXT("Enum.ECommandVerb.SurpriseWar"));
	case ECommandVerb::HolyWar:             return XWText::Ptr(TEXT("Enum.ECommandVerb.HolyWar"));
	case ECommandVerb::ProposePeace:        return XWText::Ptr(TEXT("Enum.ECommandVerb.ProposePeace"));
	case ECommandVerb::AcceptPeace:         return XWText::Ptr(TEXT("Enum.ECommandVerb.AcceptPeace"));
	case ECommandVerb::RejectPeace:         return XWText::Ptr(TEXT("Enum.ECommandVerb.RejectPeace"));
	case ECommandVerb::SendDelegation:      return XWText::Ptr(TEXT("Enum.ECommandVerb.SendDelegation"));
	case ECommandVerb::ProposeDeal:         return XWText::Ptr(TEXT("Enum.ECommandVerb.ProposeDeal"));
	case ECommandVerb::AnswerDeal:          return XWText::Ptr(TEXT("Enum.ECommandVerb.AnswerDeal"));
	case ECommandVerb::ChooseStory:         return XWText::Ptr(TEXT("Enum.ECommandVerb.ChooseStory"));
	case ECommandVerb::GoTo:                return XWText::Ptr(TEXT("Enum.ECommandVerb.GoTo"));
	case ECommandVerb::Standby:             return XWText::Ptr(TEXT("Enum.ECommandVerb.Standby"));
	case ECommandVerb::Delegate:            return XWText::Ptr(TEXT("Enum.ECommandVerb.Delegate"));
	case ECommandVerb::Starve:              return XWText::Ptr(TEXT("Enum.ECommandVerb.Starve"));
	case ECommandVerb::PutOff:              return XWText::Ptr(TEXT("Enum.ECommandVerb.PutOff"));
	case ECommandVerb::Sacrifice:           return XWText::Ptr(TEXT("Enum.ECommandVerb.Sacrifice"));
	case ECommandVerb::CityPass:            return XWText::Ptr(TEXT("Enum.ECommandVerb.CityPass"));
	case ECommandVerb::WorkTile:            return XWText::Ptr(TEXT("Enum.ECommandVerb.WorkTile"));
	case ECommandVerb::AnswerBargain:       return XWText::Ptr(TEXT("Enum.ECommandVerb.AnswerBargain"));
	case ECommandVerb::ArrangeMarriage:     return XWText::Ptr(TEXT("Enum.ECommandVerb.ArrangeMarriage"));
	case ECommandVerb::ReplaceOfficer:      return XWText::Ptr(TEXT("Enum.ECommandVerb.ReplaceOfficer"));
	case ECommandVerb::PacifyCity:          return XWText::Ptr(TEXT("Enum.ECommandVerb.PacifyCity"));
	case ECommandVerb::Gift:                return XWText::Ptr(TEXT("Enum.ECommandVerb.Gift"));
	case ECommandVerb::IssueEdict:          return XWText::Ptr(TEXT("Enum.ECommandVerb.IssueEdict"));
	case ECommandVerb::OpenScheme:          return XWText::Ptr(TEXT("Enum.ECommandVerb.OpenScheme"));
	case ECommandVerb::CloseScheme:         return XWText::Ptr(TEXT("Enum.ECommandVerb.CloseScheme"));
	case ECommandVerb::Rescript:            return XWText::Ptr(TEXT("Enum.ECommandVerb.Rescript"));
	case ECommandVerb::ReadInner:           return XWText::Ptr(TEXT("Enum.ECommandVerb.ReadInner"));
	case ECommandVerb::DelegateRescript:    return XWText::Ptr(TEXT("Enum.ECommandVerb.DelegateRescript"));
	case ECommandVerb::AppointOffice:       return XWText::Ptr(TEXT("Enum.ECommandVerb.AppointOffice"));
	case ECommandVerb::EnactPolicy:         return XWText::Ptr(TEXT("Enum.ECommandVerb.EnactPolicy"));
	case ECommandVerb::RevokePolicy:        return XWText::Ptr(TEXT("Enum.ECommandVerb.RevokePolicy"));
	case ECommandVerb::NameHeir:            return XWText::Ptr(TEXT("Enum.ECommandVerb.NameHeir"));
	case ECommandVerb::ExploreChoose:       return XWText::Ptr(TEXT("Enum.ECommandVerb.ExploreChoose"));
	case ECommandVerb::YogPanel:            return XWText::Ptr(TEXT("Enum.ECommandVerb.YogPanel"));
	case ECommandVerb::YogPresence:         return XWText::Ptr(TEXT("Enum.ECommandVerb.YogPresence"));
	case ECommandVerb::YogFate:             return XWText::Ptr(TEXT("Enum.ECommandVerb.YogFate"));
	case ECommandVerb::Grant:               return XWText::Ptr(TEXT("Enum.ECommandVerb.Grant"));
	case ECommandVerb::LockPost:            return XWText::Ptr(TEXT("Enum.ECommandVerb.LockPost"));
	case ECommandVerb::YogOmnipresence:     return XWText::Ptr(TEXT("Enum.ECommandVerb.YogOmnipresence"));
	case ECommandVerb::HandleCase:          return XWText::Ptr(TEXT("Enum.ECommandVerb.HandleCase"));
	case ECommandVerb::Talk:                return XWText::Ptr(TEXT("Enum.ECommandVerb.Talk"));
	case ECommandVerb::SwapOracle:          return XWText::Ptr(TEXT("Enum.ECommandVerb.SwapOracle"));
	case ECommandVerb::YogLook:             return XWText::Ptr(TEXT("Enum.ECommandVerb.YogLook"));
	case ECommandVerb::EndCourt:            return XWText::Ptr(TEXT("Enum.ECommandVerb.EndCourt"));
	case ECommandVerb::CourtNext:           return XWText::Ptr(TEXT("Enum.ECommandVerb.CourtNext"));
	case ECommandVerb::CourtGoTo:           return XWText::Ptr(TEXT("Enum.ECommandVerb.CourtGoTo"));
	case ECommandVerb::CourtBegin:          return XWText::Ptr(TEXT("Enum.ECommandVerb.CourtBegin"));
	case ECommandVerb::RenameCity:          return XWText::Ptr(TEXT("Enum.ECommandVerb.RenameCity"));
	case ECommandVerb::GodWar:              return XWText::Ptr(TEXT("Enum.ECommandVerb.GodWar"));
	case ECommandVerb::ShubExpedition:      return XWText::Ptr(TEXT("Enum.ECommandVerb.ShubExpedition"));
	case ECommandVerb::Ultimate:            return XWText::Ptr(TEXT("Enum.ECommandVerb.Ultimate"));
	default:                                return TEXT("?");
	}
}

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetCommandVerbName */
const TCHAR* GetCommandVerbId(ECommandVerb Value)
{
	switch (Value)
	{
	case ECommandVerb::Move: return TEXT("Move");
	case ECommandVerb::LeaveCity: return TEXT("LeaveCity");
	case ECommandVerb::EnterCity: return TEXT("EnterCity");
	case ECommandVerb::Attack: return TEXT("Attack");
	case ECommandVerb::Pass: return TEXT("Pass");
	case ECommandVerb::ExecuteFallen: return TEXT("ExecuteFallen");
	case ECommandVerb::CaptureFallen: return TEXT("CaptureFallen");
	case ECommandVerb::MarketBuy: return TEXT("MarketBuy");
	case ECommandVerb::MarketSell: return TEXT("MarketSell");
	case ECommandVerb::AuctionSubmit: return TEXT("AuctionSubmit");
	case ECommandVerb::AuctionBid: return TEXT("AuctionBid");
	case ECommandVerb::MarketConsign: return TEXT("MarketConsign");
	case ECommandVerb::Speak: return TEXT("Speak");
	case ECommandVerb::DialogueReply: return TEXT("DialogueReply");
	case ECommandVerb::RescueFallen: return TEXT("RescueFallen");
	case ECommandVerb::Improve: return TEXT("Improve");
	case ECommandVerb::TileAction: return TEXT("TileAction");
	case ECommandVerb::Explore: return TEXT("Explore");
	case ECommandVerb::ExploreSite: return TEXT("ExploreSite");
	case ECommandVerb::Preach: return TEXT("Preach");
	case ECommandVerb::StopPreach: return TEXT("StopPreach");
	case ECommandVerb::Promote: return TEXT("Promote");
	case ECommandVerb::Equip: return TEXT("Equip");
	case ECommandVerb::Unequip: return TEXT("Unequip");
	case ECommandVerb::SlotSkill: return TEXT("SlotSkill");
	case ECommandVerb::UnslotSkill: return TEXT("UnslotSkill");
	case ECommandVerb::FoundCity: return TEXT("FoundCity");
	case ECommandVerb::EnqueueBuilding: return TEXT("EnqueueBuilding");
	case ECommandVerb::EnqueueWonder: return TEXT("EnqueueWonder");
	case ECommandVerb::Purchase: return TEXT("Purchase");
	case ECommandVerb::StartProject: return TEXT("StartProject");
	case ECommandVerb::StopProject: return TEXT("StopProject");
	case ECommandVerb::CityAttack: return TEXT("CityAttack");
	case ECommandVerb::Raze: return TEXT("Raze");
	case ECommandVerb::Liberate: return TEXT("Liberate");
	case ECommandVerb::OpenTradeRoute: return TEXT("OpenTradeRoute");
	case ECommandVerb::SetResearch: return TEXT("SetResearch");
	case ECommandVerb::Guard: return TEXT("Guard");
	case ECommandVerb::LiftGuard: return TEXT("LiftGuard");
	case ECommandVerb::FormalWar: return TEXT("FormalWar");
	case ECommandVerb::SurpriseWar: return TEXT("SurpriseWar");
	case ECommandVerb::HolyWar: return TEXT("HolyWar");
	case ECommandVerb::ProposePeace: return TEXT("ProposePeace");
	case ECommandVerb::AcceptPeace: return TEXT("AcceptPeace");
	case ECommandVerb::RejectPeace: return TEXT("RejectPeace");
	case ECommandVerb::SendDelegation: return TEXT("SendDelegation");
	case ECommandVerb::ProposeDeal: return TEXT("ProposeDeal");
	case ECommandVerb::AnswerDeal: return TEXT("AnswerDeal");
	case ECommandVerb::ChooseStory: return TEXT("ChooseStory");
	case ECommandVerb::GoTo: return TEXT("GoTo");
	case ECommandVerb::Standby: return TEXT("Standby");
	case ECommandVerb::Delegate: return TEXT("Delegate");
	case ECommandVerb::CityPass: return TEXT("CityPass");
	case ECommandVerb::Starve: return TEXT("Starve");
	case ECommandVerb::PutOff: return TEXT("PutOff");
	case ECommandVerb::Sacrifice: return TEXT("Sacrifice");
	case ECommandVerb::WorkTile: return TEXT("WorkTile");
	case ECommandVerb::AnswerBargain: return TEXT("AnswerBargain");
	case ECommandVerb::ArrangeMarriage: return TEXT("ArrangeMarriage");
	case ECommandVerb::ReplaceOfficer: return TEXT("ReplaceOfficer");
	case ECommandVerb::PacifyCity: return TEXT("PacifyCity");
	case ECommandVerb::Gift: return TEXT("Gift");
	case ECommandVerb::IssueEdict: return TEXT("IssueEdict");
	case ECommandVerb::OpenScheme: return TEXT("OpenScheme");
	case ECommandVerb::CloseScheme: return TEXT("CloseScheme");
	case ECommandVerb::Rescript: return TEXT("Rescript");
	case ECommandVerb::ReadInner: return TEXT("ReadInner");
	case ECommandVerb::DelegateRescript: return TEXT("DelegateRescript");
	case ECommandVerb::AppointOffice: return TEXT("AppointOffice");
	case ECommandVerb::EnactPolicy: return TEXT("EnactPolicy");
	case ECommandVerb::RevokePolicy: return TEXT("RevokePolicy");
	case ECommandVerb::NameHeir: return TEXT("NameHeir");
	case ECommandVerb::ExploreChoose: return TEXT("ExploreChoose");
	case ECommandVerb::YogPanel: return TEXT("YogPanel");
	case ECommandVerb::YogPresence: return TEXT("YogPresence");
	case ECommandVerb::YogFate: return TEXT("YogFate");
	case ECommandVerb::Grant: return TEXT("Grant");
	case ECommandVerb::LockPost: return TEXT("LockPost");
	case ECommandVerb::YogOmnipresence: return TEXT("YogOmnipresence");
	case ECommandVerb::HandleCase: return TEXT("HandleCase");
	case ECommandVerb::Talk: return TEXT("Talk");
	case ECommandVerb::SwapOracle: return TEXT("SwapOracle");
	case ECommandVerb::YogLook: return TEXT("YogLook");
	case ECommandVerb::EndCourt: return TEXT("EndCourt");
	case ECommandVerb::CourtNext: return TEXT("CourtNext");
	case ECommandVerb::CourtGoTo: return TEXT("CourtGoTo");
	case ECommandVerb::CourtBegin: return TEXT("CourtBegin");
	case ECommandVerb::RenameCity: return TEXT("RenameCity");
	case ECommandVerb::GodWar: return TEXT("GodWar");
	case ECommandVerb::ShubExpedition: return TEXT("ShubExpedition");
	case ECommandVerb::Ultimate: return TEXT("Ultimate");
	default: return TEXT("?");
	}
}

ECommandRole GetCommandVerbRole(ECommandVerb Verb)
{
	if (Verb <= ECommandVerb::FoundCity || Verb == ECommandVerb::GoTo || Verb == ECommandVerb::Standby || Verb == ECommandVerb::Delegate || Verb == ECommandVerb::WorkTile || Verb == ECommandVerb::Gift || Verb == ECommandVerb::CaptureFallen
		|| Verb == ECommandVerb::MarketBuy || Verb == ECommandVerb::MarketSell
		|| Verb == ECommandVerb::AuctionSubmit || Verb == ECommandVerb::AuctionBid || Verb == ECommandVerb::MarketConsign || Verb == ECommandVerb::Ultimate) { return ECommandRole::Person; }   // 买卖、拍卖会   // 前往、待命、托管、耕这一格排在最后，也是个人的
	if (Verb <= ECommandVerb::OpenTradeRoute || Verb == ECommandVerb::CityPass || Verb == ECommandVerb::Starve || Verb == ECommandVerb::PacifyCity) { return ECommandRole::City; }   // 撤下、城空过、饿死排在最后，也是城的
	return ECommandRole::Civilization;
}

namespace XWCommand
{

namespace
{
	FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	FCommandResult Fail(const TCHAR* Code, const FString& Text) { return Make(false, Code, Text); }
	FCommandResult Ok() { return Make(true, TEXT("Ok"), XWText::Str(TEXT("Command.Ok"))); }

	/** 群聊里的改旨：照敕令「召回」那一道下 */
	FXWCommand MakeAmendRecall(const FXWCommand& C)
	{
		FXWCommand X;
		X.Verb = ECommandVerb::IssueEdict;
		X.Issuer = C.Issuer;
		X.Source = C.Source;
		X.Id = TEXT("Recall");
		X.Target = C.Target;
		X.Reason = C.Reason;
		return X;
	}

	/** 大招的结果 → 指令结果 */
	FCommandResult FromUltimate(EUltimateResult R) { return R == EUltimateResult::Ok ? Ok() : Fail(GetUltimateResultId(R), XWText::Str(R == EUltimateResult::NoDivinity ? TEXT("Command.EdictNoDivinity") : TEXT("Command.UltimateRefused"))); }   // 国库神性不足

	/** 神战的结果 → 指令结果（码 = 英文 Id） */
	FCommandResult FromGodWar(EGodWarResult R) { return R == EGodWarResult::Ok ? Ok() : Fail(GetGodWarResultId(R), XWText::Str(R == EGodWarResult::NoDivinity ? TEXT("Command.EdictNoDivinity") : TEXT("Command.GodWarRefused"))); }   // 国库神性不足

	/** 国策的结果 → 指令结果（码 = 英文 Id） */
	FCommandResult FromPolicy(EPolicyResult R) { return R == EPolicyResult::Ok ? Ok() : Fail(GetPolicyResultId(R), GetPolicyResultName(R)); }

	FPersonHandle ActorOf(const FXWCommand& C) { return C.Actor.IsSet() ? C.Actor : C.Issuer; }

	/** 权限：个人的只有本人；城的归城主，城主空缺时王代下；文明的归王（剧情选择例外：本文明的人都能下） */
	FCommandResult CheckPermission(const FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
		if (!Issuer) { return Fail(TEXT("NoIssuer"), XWText::Str(TEXT("Command.NoIssuer"))); }
		switch (GetCommandVerbRole(C.Verb))
		{
		case ECommandRole::Person:
			if (C.Source == ECommandSource::Player && C.Issuer != World.GetProtagonist() && !XWCommand::IsGranted(World, C.Issuer)) { return Fail(TEXT("UseDispatch"), XWText::Str(TEXT("Command.UseDispatch"))); }   // 玩家只直接控制主角，别的人托管、要他做事下派遣
			if (ActorOf(C) != C.Issuer) { return Fail(TEXT("NotYours"), XWText::Str(TEXT("Command.NotYours2"))); }
			if (!XWLifeStage::IsAdult(*Issuer)) { return Fail(TEXT("Minor"), XWText::Str(TEXT("Command.Minor"))); }   // 未成年不接个人指令
			for (FPersonHandle Mate : C.People)   // 闯关的同伴也要成年
			{
				const FPerson* M = World.GetEntities().FindPerson(Mate);
				if (M && !XWLifeStage::IsAdult(*M)) { return Fail(TEXT("Minor"), XWText::Str(TEXT("Command.Minor"))); }
			}
			return Ok();
		case ECommandRole::City:
		{
			const FCity* City = World.GetCities().Find(C.City);
			if (!City) { return Fail(TEXT("NoCity"), XWText::Str(TEXT("Command.NoCity"))); }
			const bool bPresent = XWGovernor::IsGovernorPresent(C.City, World);   // 城主出城不算在任（主角例外）
			if (bPresent && XWGovernor::GetGovernor(World, *City) == C.Issuer) { return Ok(); }
			if (!bPresent && City->Civilization.IsSet() && XWGovernor::GetMonarch(World, City->Civilization) == C.Issuer) { return Ok(); }   // 城主空缺或出城：王代下
			return Fail(TEXT("NotYours"), XWText::Str(TEXT("Command.NotYours3")));
		}
		case ECommandRole::Civilization:
		{
			// 剧情选择：本文明的人都能下——律令之前没有政体、没有王，剧情照样要选得了；是不是这个文明的剧情由 CheckChoice 查
			if (C.Verb == ECommandVerb::ChooseStory) { return Issuer->Civilization.IsSet() ? Ok() : Fail(TEXT("NoCivilization"), XWText::Str(TEXT("Command.NoCivilization"))); }
			const FPersonHandle King = XWGovernor::GetMonarch(World, Issuer->Civilization);
			if (!King.IsSet() || !World.GetEntities().FindPerson(King)) { return Fail(TEXT("NoKing"), XWText::Str(TEXT("Command.NoKing"))); }
			if (King != C.Issuer) { return Fail(TEXT("NotYours"), XWText::Str(TEXT("Command.NotYours4"))); }
			return Ok();
		}
		default:
			return Fail(TEXT("BadVerb"), XWText::Str(TEXT("Command.BadVerb")));
		}
	}

	// --- 移动 ---

	FCommandResult CheckMove(const FXWWorld& World, FPersonHandle Actor, int32 Tile)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!World.GetGrid().IsValidIndex(Tile)) { return Fail(TEXT("BadTile"), XWText::Str(TEXT("Command.BadTile"))); }
		if (!P->IsOnMap()) { return Fail(TEXT("NotOnMap"), XWText::Str(TEXT("Command.NotOnMap"))); }
		if (P->IsIncapacitated()) { return Fail(TEXT("Incapacitated"), XWText::Str(TEXT("Command.Incapacitated"))); }
		if (P->TileIndex == Tile) { return Fail(TEXT("SameTile"), XWText::Str(TEXT("Command.SameTile"))); }
		if (!XWMovement::CanStandAt(World, Actor, Tile)) { return Fail(TEXT("Blocked"), XWText::Str(TEXT("Command.Blocked"))); }
		const FPathResult Path = XWMovement::PlanPath(World, Actor, Tile, /*bRespectMovementBudget*/ true);
		if (Path.bSuccess && Path.GetStepCount() > 0) { return Ok(); }
		TArray<int32> Neighbors;   // 挨着的一格、还有移动力：`MovePersonTo` 允许硬走一步——同口径：那一格站得住、不跨断崖
		World.GetGrid().GetNeighbors(P->TileIndex, Neighbors);
		const FMovementCostParams Move = XWMovement::GetMovementParamsFor(World, Actor);
		if (P->MovementLeft > 0.0f && Neighbors.Contains(Tile)
			&& XWMovement::IsStandable(World.GetMap(), Tile, Move) && XWMovement::CanCrossTerrace(World.GetMap(), P->TileIndex, Tile, Move))
		{
			return Ok();
		}
		return Fail(TEXT("Unreachable"), XWText::Str(TEXT("Command.Unreachable")));
	}

	// --- 各系统结果 → 指令结果：Code 用英文标识（名字表和枚举一起改），Text 用各系统自己的中文说明 ---

	template <typename TEnum, int32 N>
	FCommandResult FromEnum(TEnum Result, const TCHAR* const (&Codes)[N], const TCHAR* Text)
	{
		static_assert(N == static_cast<int32>(TEnum::Num), "the name table must change together with the enum");
		const int32 I = static_cast<int32>(Result);
		return Make(Result == (TEnum)0, (I >= 0 && I < N) ? Codes[I] : TEXT("?"), Text);
	}

	const TCHAR* const CityPassCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("Incapacitated"), TEXT("NotInCity"), TEXT("NotOnMap"), TEXT("NotAtOwnCity"), TEXT("CenterFull"), TEXT("BadTile") };
	const TCHAR* const AttackCodes[] = { TEXT("Ok"), TEXT("NoAttacker"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NoAttacksLeft"), TEXT("NoTarget"), TEXT("NotHostile"), TEXT("OutOfRange"), TEXT("CliffBlocked"), TEXT("NotYourTurn"), TEXT("NothingToDo"), TEXT("CityDefenseEmpty"), TEXT("CityCannotShoot") };
	const TCHAR* const FallenCodes[] = { TEXT("Ok"), TEXT("NoActor"), TEXT("NotOnMap"), TEXT("ActorDown"), TEXT("NoAttacksLeft"), TEXT("NoFallen"), TEXT("NotDowned"), TEXT("NotSameTile"), TEXT("NotHostile"), TEXT("NotFriendly"), TEXT("NoCity"), TEXT("NotYourTurn") };
	const TCHAR* const ImproveCodes[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NotOnMap"), TEXT("OutsideTerritory"), TEXT("UnknownImprovement"), TEXT("NotUnlocked"), TEXT("WrongTerrain"), TEXT("AlreadyImproved"), TEXT("OccupiedByDistrict"), TEXT("TileReserved"), TEXT("NotEnoughGold"), TEXT("BadPlacement"), TEXT("Busy"), TEXT("TileBeingWorked") };
	const TCHAR* const UnitActionCodes[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NotOnMap"), TEXT("NotUnlocked"), TEXT("WrongTileHere"), TEXT("NotInTerritory"), TEXT("NoMovementLeft"), TEXT("Busy"), TEXT("TileBeingWorked") };
	const TCHAR* const ExploreCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotAMap"), TEXT("NotYourMap"), TEXT("NotOnSite"), TEXT("AlreadyExploring") };
	const TCHAR* const ExploreSiteCodes[] = { TEXT("Ok"), TEXT("NoSite"), TEXT("Unknown"), TEXT("Done"), TEXT("Busy"), TEXT("NoPeople"), TEXT("InvalidPerson"), TEXT("NotSameCivilization"), TEXT("Unreachable") };
	const TCHAR* const PreachCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotOnMap"), TEXT("Incapacitated"), TEXT("NotEligible"), TEXT("NotUnlocked"), TEXT("NoCity"), TEXT("NotAdjacent"), TEXT("AlreadyActed") };
	const TCHAR* const PromoteCodes[] = { TEXT("Ok"), TEXT("InvalidPerson"), TEXT("NoPathway"), TEXT("AtMaxRank"), TEXT("NotEnoughDivinity"), TEXT("NotEnoughReason"), TEXT("QuotaFull"), TEXT("NotOpenYet"), TEXT("NoFaith"), TEXT("NotAtShrine"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("WrongAppeasementTier"), TEXT("WrongAppeasementKind"), TEXT("PromotionFailed"), TEXT("WrongGodSkill"), TEXT("NotServed"), TEXT("NotGazed"), TEXT("GazerNotBelieved"), TEXT("GodSkillTaken"), TEXT("NoWonder"), TEXT("RiteNotOpen"), TEXT("NotChosen") };
	const TCHAR* const EquipCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NoCivilization"), TEXT("NotInOwnCity"), TEXT("NoItem"), TEXT("NotEquipment"), TEXT("NotInVault") };
	const TCHAR* const SkillSlotCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NoCivilization"), TEXT("BadSlot"), TEXT("SlotClosed"), TEXT("NotMortal"), TEXT("UnknownSkill"), TEXT("NotUnlocked"), TEXT("EmptySlot"), TEXT("DomainNeedsBishop"), TEXT("Sealed") };

	FCommandResult FromCityPass(ECityPassResult R) { return FromEnum(R, CityPassCodes, GetCityPassResultName(R)); }
	FCommandResult FromAttack(EAttackResult R) { return FromEnum(R, AttackCodes, XWCombat::GetAttackResultName(R)); }
	const TCHAR* const GiftCodes[] = { TEXT("Ok"), TEXT("NoGiver"), TEXT("NoRecipient"), TEXT("SamePerson"), TEXT("NotMet"), TEXT("NoLuxury"), TEXT("NotInVault"), TEXT("NotGiftable"), TEXT("NotRuler"), TEXT("Nothing") };
	FCommandResult FromGift(EGiftResult R) { return FromEnum(R, GiftCodes, GetGiftResultName(R)); }
	FCommandResult FromFallen(EFallenActionResult R) { return FromEnum(R, FallenCodes, XWCombat::GetFallenActionResultName(R)); }
	const TCHAR* const CaptureCodes[] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotStanding"), TEXT("NotCapturable"), TEXT("TooFar"), TEXT("NotHostile"), TEXT("NoCity"), TEXT("NoAttacks") };
	FCommandResult FromCapture(ECaptureResult R) { return FromEnum(R, CaptureCodes, GetCaptureResultName(R)); }   // 俘获
	FCommandResult FromImprove(EImproveResult R) { return FromEnum(R, ImproveCodes, GetImproveResultName(R)); }
	const TCHAR* const PacifyCodes[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("NotCaptured"), TEXT("AlreadyChosen"), TEXT("BadKind"), TEXT("EdifyForbidden") };
	FCommandResult FromPacify(EPacifyResult R) { return FromEnum(R, PacifyCodes, GetPacifyResultName(R)); }
	const TCHAR* const ReplaceOfficerCodes[] = { TEXT("Ok"), TEXT("NoOffice"), TEXT("BadPerson"), TEXT("NotInCity") };
	FCommandResult FromReplaceOfficer(EReplaceOfficerResult R) { return FromEnum(R, ReplaceOfficerCodes, GetReplaceOfficerResultName(R)); }
	const TCHAR* const AppointOfficeCodes[] = { TEXT("Ok"), TEXT("NoOffice"), TEXT("Locked"), TEXT("Full"), TEXT("BadPerson"), TEXT("NotInCapital"), TEXT("NotAdult"), TEXT("OtherCiv"), TEXT("IsRuler"), TEXT("AlreadyHolds"), TEXT("TooOld") };
	FCommandResult FromAppointOffice(EAppointOfficeResult R) { return FromEnum(R, AppointOfficeCodes, GetAppointOfficeResultName(R)); }
	FCommandResult FromUnitAction(EUnitActionResult R) { return FromEnum(R, UnitActionCodes, GetUnitActionResultName(R)); }
	FCommandResult FromExplore(EExploreResult R) { return FromEnum(R, ExploreCodes, GetExploreResultName(R)); }
	FCommandResult FromExploreSite(EExploreSiteResult R) { return FromEnum(R, ExploreSiteCodes, GetExploreSiteResultName(R)); }

	/** 探索指令指的那一处：Tile 上的探索点，或 Id 写的神迹 */
	int32 ExploreSiteOf(const FXWWorld& World, const FXWCommand& C)
	{
		const FExploreSite* S = C.Tile != INDEX_NONE ? XWExploration::FindSiteAt(World, C.Tile) : XWExploration::FindWonderSite(World, C.Id);
		return S ? S->Id : INDEX_NONE;
	}
	FCommandResult FromPreach(EPreachResult R) { return FromEnum(R, PreachCodes, GetPreachResultName(R)); }
	FCommandResult FromPromote(EBreakthroughResult R) { return FromEnum(R, PromoteCodes, GetBreakthroughResultName(R)); }
	FCommandResult FromEquip(EEquipResult R) { return FromEnum(R, EquipCodes, XWEquip::GetResultName(R)); }
	FCommandResult FromSkillSlot(ESkillSlotResult R) { return FromEnum(R, SkillSlotCodes, XWSkillSlots::GetResultName(R)); }

	const TCHAR* const ProductionCodes[] = { TEXT("Ok"), TEXT("InvalidCity"), TEXT("InvalidItem"), TEXT("ItemNotBuildable"), TEXT("AlreadyQueued"), TEXT("WrongCurrency"), TEXT("NotEnoughCurrency"), TEXT("NotUnlocked"), TEXT("TileReserved") };
	const TCHAR* const WonderCodes[] = { TEXT("Ok"), TEXT("UnknownWonder"), TEXT("InvalidCity"), TEXT("WrongPathway"), TEXT("NotUnlocked"), TEXT("AlreadyBuilt"), TEXT("AlreadyQueued"), TEXT("TooFarFromCenter"), TEXT("NotOwnedByCity"), TEXT("TileOccupied"), TEXT("TerrainNotAllowed") };
	const TCHAR* const ProjectCodes[] = { TEXT("Ok"), TEXT("InvalidCity"), TEXT("UnknownProject"), TEXT("NotUnlocked"), TEXT("NoDistrict"), TEXT("MissingBuilding"), TEXT("DistrictBusy"), TEXT("BadCraftOrder"), TEXT("BadCopyOrder"), TEXT("NoHost") };
	const TCHAR* const RazeCodes[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("Capital"), TEXT("NotJustCaptured") };
	const TCHAR* const StoryChoiceCodes[] = { TEXT("Ok"), TEXT("NoStory"), TEXT("NotAwaiting"), TEXT("NotYourStory"), TEXT("BadPath") };
	const TCHAR* const LiberateCodes[] = { TEXT("Ok"), TEXT("NoCity"), TEXT("NotJustCaptured"), TEXT("NoOriginalOwner") };
	const TCHAR* const TradeCodes[] = { TEXT("Ok"), TEXT("InvalidCity"), TEXT("NotUnlocked"), TEXT("SameCity"), TEXT("AlreadyHasRoute"), TEXT("TooManyRoutes"), TEXT("NoCitizenToSend"), TEXT("Unreachable"), TEXT("Guarded"), TEXT("Closed"), TEXT("Embargoed") };
	const TCHAR* const CraftCodes[] = { TEXT("Ok"), TEXT("UnknownEquipment"), TEXT("NotUnlocked"), TEXT("NoCraftBuilding"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("MixedTiers"), TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic"), TEXT("NoSmith") };

	FCommandResult FromProduction(EProductionResult R) { return FromEnum(R, ProductionCodes, GetProductionResultName(R)); }
	FCommandResult FromWonder(EWonderResult R) { return FromEnum(R, WonderCodes, XWWonder::GetResultName(R)); }
	FCommandResult FromProject(EProjectResult R) { return FromEnum(R, ProjectCodes, XWProject::GetResultName(R)); }
	FCommandResult FromRaze(XWCityDefense::ERazeResult R) { return FromEnum(R, RazeCodes, XWCityDefense::GetRazeResultName(R)); }
	FCommandResult FromStoryChoice(EStoryChoiceResult R) { return FromEnum(R, StoryChoiceCodes, GetStoryChoiceResultName(R)); }

	/** 剧情选择的路径：Ids 里写的数 */
	TArray<int32> StoryPath(const FXWCommand& C)
	{
		TArray<int32> Path;
		for (FName N : C.Ids) { Path.Add(FCString::Atoi(*N.ToString())); }
		return Path;
	}
	FCommandResult FromLiberate(XWCityDefense::ELiberateResult R) { return FromEnum(R, LiberateCodes, XWCityDefense::GetLiberateResultName(R)); }
	FCommandResult FromTrade(ETradeResult R) { return FromEnum(R, TradeCodes, GetTradeResultName(R)); }
	FCommandResult FromCraft(ECraftCheck R) { return FromEnum(R, CraftCodes, XWCrafting::GetCheckName(R)); }
	const TCHAR* const ResearchCodes[] = { TEXT("Ok"), TEXT("UnknownNode"), TEXT("AlreadyResearched"), TEXT("MissingPrerequisite") };
	const TCHAR* const ResearchTexts[] = { TEXT("Command.Ok"), TEXT("Command.UnknownNode"), TEXT("Command.AlreadyResearched"), TEXT("Command.MissingPrerequisite") };

	FCommandResult FromResearch(EResearchResult R)
	{
		static_assert(UE_ARRAY_COUNT(ResearchTexts) == static_cast<int32>(EResearchResult::Num), "the name table must change together with the enum");
		return FromEnum(R, ResearchCodes, XWText::Ptr(ResearchTexts[static_cast<int32>(R)]));
	}
	FCommandResult FromDiplo(EDiploOrderResult R)   // 下不了写具体是哪一条（文字表 Enum.EDiploOrderResult.<码>），没有那一条才写笼统的
	{
		if (R == EDiploOrderResult::Ok) { return Make(true, GetDiploOrderResultName(R), XWText::Str(TEXT("Command.Ok"))); }
		const FString Key = FString(TEXT("Enum.EDiploOrderResult.")) + GetDiploOrderResultName(R);
		return Make(false, GetDiploOrderResultName(R), XWText::Str(XWText::Has(*Key) ? *Key : TEXT("Command.DiploFailed")));
	}
	FCommandResult FromDeal(EDealResult R) { return Make(R == EDealResult::Ok, GetDealResultName(R), XWText::Str(R == EDealResult::Ok ? TEXT("Command.Ok") : TEXT("Command.DealFailed"))); }

	/** 外交动词 → 王的外交指令 */
	bool IsWarOrder(EDiploOrder Order) { return Order == EDiploOrder::FormalWar || Order == EDiploOrder::SurpriseWar || Order == EDiploOrder::HolyWar; }

	bool ToDiploOrder(ECommandVerb Verb, EDiploOrder& Out)
	{
		switch (Verb)
		{
		case ECommandVerb::Guard:          Out = EDiploOrder::Guard;          return true;
		case ECommandVerb::LiftGuard:      Out = EDiploOrder::LiftGuard;      return true;
		case ECommandVerb::FormalWar:      Out = EDiploOrder::FormalWar;      return true;
		case ECommandVerb::SurpriseWar:    Out = EDiploOrder::SurpriseWar;    return true;
		case ECommandVerb::HolyWar:        Out = EDiploOrder::HolyWar;        return true;
		case ECommandVerb::ProposePeace:   Out = EDiploOrder::ProposePeace;   return true;
		case ECommandVerb::AcceptPeace:    Out = EDiploOrder::AcceptPeace;    return true;
		case ECommandVerb::RejectPeace:    Out = EDiploOrder::RejectPeace;    return true;
		case ECommandVerb::SendDelegation: Out = EDiploOrder::SendDelegation; return true;
		default:                           return false;
		}
	}

	FCivilizationHandle CivOf(const FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Issuer);
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 玩家准一卷案之前先试：每本还没批的奏章的提议下不下得成；下不成返回那一条的原因（不再暗中改成驳） */
	FString ApproveBlockedWhy(const FXWWorld& World, const FXWCommand& C, int32 Thread)
	{
		const FDocCase* Case = XWDocs::FindCase(World, Thread);
		if (!Case) { return FString(); }
		TArray<FPersonHandle> Nominees;   // 人选之争：只试挑中的那一位（没挑取第一位），没挑中的会驳回
		FName Contested;
		XWCases::GetNominees(World, *Case, Nominees, &Contested);
		const FPersonHandle Picked = Nominees.Num() == 0 ? FPersonHandle() : Nominees.Contains(C.Target) ? C.Target : Nominees[0];
		for (int32 Id : Case->Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			if (Cause && Cause->bReadOnly) { continue; }
			if (Picked.IsSet() && M->Proposal.Verb == ECommandVerb::AppointOffice && M->Proposal.Id == Contested && M->Proposal.Target != Picked) { continue; }
			FXWCommand R;
			R.Verb = ECommandVerb::Rescript;
			R.Slot = Id;
			R.Id = GetMemorialVerdictId(EMemorialVerdict::Approve);
			R.Issuer = C.Issuer;
			R.Source = C.Source;
			const FCommandResult Res = XWCommand::Check(World, R);
			if (!Res.bOk) { return Res.Text; }
		}
		return FString();
	}

	/** 案的提议下不下得成（`XWCases` 的建议与印架用）：照这一国的王以玩家身份试朱批「准」 */
	FString CheckCaseProposal(const FXWWorld& World, int32 Thread)
	{
		const FDocCase* Case = XWDocs::FindCase(World, Thread);
		if (!Case) { return FString(); }
		FXWCommand C;
		C.Issuer = Case->Civ == XWYogStart::FindYogCivilization(World) ? World.GetProtagonist() : World.GetRulerOf(Case->Civ);   // 玩家国照界面上盖印的人（化身）
		C.Source = ECommandSource::Player;
		return ApproveBlockedWhy(World, C, Thread);
	}
	struct FProposalCheckerRegistrar { FProposalCheckerRegistrar() { XWCases::SetProposalChecker(&CheckCaseProposal); } } GProposalChecker;

	/** 处理一卷案：这卷里还没批的奏章一本本朱批；交办的由负责人照代批的心思定；搁置、不理的案不结 */
	void RunCaseAction(FXWWorld& World, const FXWCommand& C, int32 Thread, FName Action, FPersonHandle Delegate = FPersonHandle())
	{
		const FDocCase* Case = XWDocs::FindCase(World, Thread);
		if (!Case || !Case->IsOpen() || Action == FName(TEXT("Act.Ignore"))) { return; }
		const FPersonHandle Owner = Delegate.IsSet() ? Delegate : Case->Owner;   // 交办：吾神挑的人代批，没挑是负责人
		TArray<FPersonHandle> Nominees;   // 人选之争：准这一卷只准挑中的那一位（没挑取第一位），同一个官的其余本子驳回
		FName Contested;
		if (Action == FName(TEXT("Act.Approve"))) { XWCases::GetNominees(World, *Case, Nominees, &Contested); }
		const FPersonHandle Picked = Nominees.Num() == 0 ? FPersonHandle() : C.Verb == ECommandVerb::HandleCase && Nominees.Contains(C.Target) ? C.Target : Nominees[0];
		const TArray<int32> Ids = Case->Memorials;
		for (int32 Id : Ids)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			const bool bReadOnly = Cause && Cause->bReadOnly;
			EMemorialVerdict V = EMemorialVerdict::Hold;
			if (Action == FName(TEXT("Act.Approve"))) { V = bReadOnly ? EMemorialVerdict::Read : EMemorialVerdict::Approve; }
			if (Picked.IsSet() && M->Proposal.Verb == ECommandVerb::AppointOffice && M->Proposal.Id == Contested && M->Proposal.Target != Picked) { V = EMemorialVerdict::Reject; }   // 人选之争没挑中的
			else if (Action == FName(TEXT("Act.Reject"))) { V = bReadOnly ? EMemorialVerdict::Read : EMemorialVerdict::Reject; }
			else if (Action == FName(TEXT("Act.Delegate"))) { V = bReadOnly ? EMemorialVerdict::Read : Owner.IsSet() ? XWMemorials::DecideDelegated(World, *M, Owner, true) : EMemorialVerdict::Hold; }
			FXWCommand R;
			R.Verb = ECommandVerb::Rescript;
			R.Slot = Id;
			R.Id = GetMemorialVerdictId(V);
			R.Issuer = C.Issuer;
			R.Source = C.Source;
			if (!XWCommand::Issue(World, R).bOk && V != EMemorialVerdict::Hold)   // 提议下不成（对象没了）：当驳
			{
				R.Id = GetMemorialVerdictId(bReadOnly ? EMemorialVerdict::Read : EMemorialVerdict::Reject);
				XWCommand::Issue(World, R);
			}
		}
		if (Action == FName(TEXT("Act.Delegate"))) { XWCases::NoteDelegated(World, Thread, Owner); }   // 机构的权势 +1
		if (Action != FName(TEXT("Act.Shelve"))) { XWCases::Close(World, Thread, Action, false); }
	}

	/** 临世结束按默认走向「请求定夺」：负责人照自己的心思办（以王的名义下提议里的令） */
	void OwnerDecides(FXWWorld& World, int32 Thread)
	{
		const FDocCase* Case = XWDocs::FindCase(World, Thread);
		if (!Case) { return; }
		FXWCommand C;
		C.Issuer = World.GetRulerOf(Case->Civ);
		C.Source = ECommandSource::Rule;
		RunCaseAction(World, C, Thread, TEXT("Act.Delegate"));
	}

	struct FCaseDeciderRegistrar { FCaseDeciderRegistrar() { XWCases::SetOwnerDecider(&OwnerDecides); } } GCaseDecider;

	/** 敕令「现在下不下得成」用指令层的检查（敕令不回头调指令层） */
	FCommandResult CheckForEdictDraft(const FXWWorld& World, const FXWCommand& C) { return XWCommand::Check(World, C); }
	struct FEdictCheckerRegistrar { FEdictCheckerRegistrar() { XWEdicts::SetCommandChecker(&CheckForEdictDraft); } } GEdictChecker;

	/** 神战、远征现在下不下得成：有一位能打、没人在打的在地上的神（编队在单子上再挑）；远征照化身与亚当这一队判 */
	bool CheckGodWarList(const FXWWorld& World, FCivilizationHandle Civ, FName EdictId, FString* OutWhy)
	{
		EGodWarResult R = EGodWarResult::NoGod;
		if (EdictId == FName(TEXT("ShubExpedition")))
		{
			TArray<FPersonHandle> Team;
			if (World.GetEntities().FindPerson(World.GetProtagonist())) { Team.Add(World.GetProtagonist()); }
			if (World.GetEntities().FindPerson(World.Adam)) { Team.AddUnique(World.Adam); }
			R = XWGodWar::CheckExpedition(World, Civ, Team);
		}
		else
		{
			TArray<FGodHandle> Gods;
			World.GetGods().GetAllGods(Gods);
			for (FGodHandle G : Gods)
			{
				const EGodWarResult One = XWGodWar::Check(World, Civ, G, TArray<FPersonHandle>());
				if (One == EGodWarResult::NoTeam) { R = EGodWarResult::Ok; break; }   // 神在、没人在打：编队留给单子
				if (R == EGodWarResult::NoGod) { R = One; }
			}
		}
		if (R != EGodWarResult::Ok && OutWhy) { *OutWhy = XWText::Str(*(FString(TEXT("UI.GodWar.Result.")) + GetGodWarResultId(R))); }
		return R == EGodWarResult::Ok;
	}

	/** 开拓类照派人树列候选（只列不派），有一队带人的就算下得成；神战、远征另判 */
	bool CheckListEdict(const FXWWorld& World, FCivilizationHandle Civ, FName EdictId, FString* OutWhy)
	{
		if (EdictId == FName(TEXT("GodWar")) || EdictId == FName(TEXT("ShubExpedition"))) { return CheckGodWarList(World, Civ, EdictId, OutWhy); }
		FXWWorld& Listing = const_cast<FXWWorld&>(World);   // 列候选模式不派人、不改世界（Rules.h ListExpandCandidates）
		const FName List = EdictId == FName(TEXT("Explore")) ? FName(TEXT("SendExplore")) : EdictId;
		TArray<XWRules::FExpandCandidate> All;
		XWRules::ListExpandCandidates(Listing, Civ, List, All, true);
		for (const XWRules::FExpandCandidate& X : All) { if (X.Edict == EdictId && X.Team.Num() > 0) { return true; } }
		if (OutWhy) { *OutWhy = XWRules::GetExpandBlockReason(Listing, Civ, EdictId); }
		return false;
	}
	struct FListCheckerRegistrar { FListCheckerRegistrar() { XWEdicts::SetListChecker(&CheckListEdict); } } GListChecker;

	/** 排楼 / 买楼共用：Id 是楼，Tile 是那一格（空格 = 新建第一级，有这条线 = 原地升一级） */
	FProductionItem MakeProductionItem(const FXWWorld& World, FCityHandle City, FName Id, int32 Tile)
	{
		// 用生产队列自己的构造：成本从表里来（自己拼的话成本是 0，排进去下回合就完工、买也不花钱）
		return XWProduction::MakeBuildingItem(Id, Tile);
	}

	FCraftOrder MakeCraftOrder(const FXWCommand& C)
	{
		FCraftOrder Order;
		Order.Equipment = C.Ids.IsValidIndex(0) ? C.Ids[0] : NAME_None;
		Order.Luxury = C.Ids.IsValidIndex(1) ? C.Ids[1] : NAME_None;
		for (int32 I = 2; I < C.Ids.Num(); ++I) { Order.Strategics.Add(C.Ids[I]); }
		Order.Appeasements = C.Items;
		Order.Patron = C.Target;   // 个人出钱
		return Order;
	}

	/** 先问排产（解锁、同格重复、在建占格），再问楼格要看世界的条件（地形、位置条件、首都与封地、人数） */
	FCommandResult CheckCanEnqueue(const FXWWorld& World, FCityHandle City, const FProductionItem& Item)
	{
		const FCommandResult R = FromProduction(XWProduction::CanEnqueue(City, Item, World.GetCities(), World.GetDistricts(), World.GetMap(), World.GetGrid(),
			World.DistrictParams, World.GetEntities(), World.GetTrees()));
		if (Item.Type == EProductionItemType::Building && (R.bOk || R.Code == TEXT("ItemNotBuildable")))
		{
			const EDistrictPlacementResult Place = XWBuildingTiles::CanBuild(World, City, Item.TargetTile, Item.BuildingId);
			if (Place != EDistrictPlacementResult::Ok) { return Fail(TEXT("ItemNotBuildable"), GetPlacementResultName(Place)); }
		}
		return R;
	}

	/** 城队列里排着的这座构筑神迹；Tile 不写 = 任意格 */
	int32 FindQueuedWonder(const FCity& City, FName Id, int32 Tile)
	{
		return City.ProductionQueue.IndexOfByPredicate([Id, Tile](const FProductionItem& Q)
		{
			return Q.Type == EProductionItemType::Wonder && Q.BuildingId == Id && (Tile == INDEX_NONE || Q.TargetTile == Tile);
		});
	}

	FCommandResult CheckPurchase(const FXWWorld& World, const FXWCommand& C)
	{
		if (C.Slot != static_cast<int32>(EPurchaseCurrency::Gold)) { return Fail(TEXT("BadCurrency"), XWText::Str(TEXT("Command.BadCurrency"))); }
		const EPurchaseCurrency Currency = static_cast<EPurchaseCurrency>(C.Slot);
		if (XWWonder::Find(C.Id))   // 构筑神迹（全部文明）：只能买排进队列、选好格子的那座
		{
			const FCity* City = World.GetCities().Find(C.City);
			const int32 At = City ? FindQueuedWonder(*City, C.Id, C.Tile) : INDEX_NONE;
			if (At == INDEX_NONE) { return Fail(TEXT("NotQueued"), XWText::Str(TEXT("Command.NotQueued"))); }
			const FProductionItem& Item = City->ProductionQueue[At];
			if (!XWProduction::IsPurchasableWith(Item, Currency)) { return FromProduction(EProductionResult::WrongCurrency); }
			const EWonderResult Place = XWWonder::CanPlace(World, C.City, Item.BuildingId, Item.TargetTile);
			if (Place != EWonderResult::Ok) { return Fail(TEXT("CannotPlace"), XWWonder::GetResultName(Place)); }
			const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
			const EYieldType Yield = EYieldType::Gold;
			const float Price = XWProduction::GetPurchasePrice(Item, Currency, World.DistrictParams);
			if (!Civ || XWHoldings::Get(World, FHolder::OfCity(C.City), Yield) < Price) { return Fail(TEXT("NotEnoughCurrency"), XWText::Fmt(TEXT("Command.NotEnoughCurrency"), TEXT("Yield"), FText::FromString(GetYieldName(Yield)), TEXT("Price"), XWText::Num(Price), TEXT("Have"), XWText::Num(Civ ? XWHoldings::Get(World, FHolder::Treasury(City->Civilization), Yield) : 0.0f))); }
			return Ok();
		}
		if (const EDistrictPlacementResult Place = XWBuildingTiles::CanBuild(World, C.City, C.Tile, C.Id); Place != EDistrictPlacementResult::Ok) { return Fail(TEXT("ItemNotBuildable"), GetPlacementResultName(Place)); }   // 楼格要看世界的条件
		const FCity* Buyer = World.GetCities().Find(C.City);
		const EYieldType Funds = EYieldType::Gold;
		return FromProduction(XWProduction::CanPurchase(C.City, MakeProductionItem(World, C.City, C.Id, C.Tile), Currency,
			World.GetCities(), World.GetDistricts(), World.GetEntities(), World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetTrees(),
			Buyer ? XWHoldings::Get(World, FHolder::OfCity(C.City), Funds) : 0.0f));
	}

	FCommandResult CheckStartProject(const FXWWorld& World, const FXWCommand& C)
	{
		FDistrictHandle District;
		const FCommandResult R = FromProject(XWProject::CanStart(World, C.City, C.Id, &District));
		const FProjectDef* Def = XWProject::Find(C.Id);
		if (R.bOk && Def && Def->ResultId == XWSkillResearch::CopyResultId)   // 抄录图纸：Ids[0] 写抄哪一张
		{
			return FromProject(XWProject::CheckCopy(World, C.City, C.Ids.IsValidIndex(0) ? C.Ids[0] : NAME_None));
		}
		if (!R.bOk || !Def || Def->ResultId != XWCrafting::EquipmentResultId) { return R; }
		if (C.Ids.Num() == 0) { return FromProject(EProjectResult::BadCraftOrder); }   // 打造要带单子（同 `XWProject::Start`）
		return FromCraft(XWCrafting::Check(World, C.City, District, MakeCraftOrder(C)));   // 打造：单子也要合规
	}

	/** 地块动作：Id 写动作的英文 Id（ClearWoods…） */
	bool ParseUnitAction(FName Id, EUnitAction& Out)
	{
		return XWData::FindEnumByName(Id.ToString(), &GetUnitActionId, Out);
	}

	XWCombat::FActOrder MakeActOrder(const FXWCommand& C)
	{
		XWCombat::FActOrder Order;
		Order.AttackTile = C.Tile;
		Order.SkillTiles = C.Tiles;
		return Order;
	}

	XWCombat::FActOrder MakeCityActOrder(const FXWCommand& C)
	{
		XWCombat::FActOrder Order = MakeActOrder(C);
		Order.AsCity = C.City;
		return Order;
	}

	FCommandResult FromSpecialist(EAssignSpecialistResult R)
	{
		switch (R)
		{
		case EAssignSpecialistResult::Ok:          return Ok();
		case EAssignSpecialistResult::NoDistrict:  return Fail(TEXT("NoDistrict"), XWText::Str(TEXT("Command.NoDistrict")));
		case EAssignSpecialistResult::NoSlot:      return Fail(TEXT("NoSlot"), XWText::Str(TEXT("Command.NoSlot")));
		case EAssignSpecialistResult::AlreadyHere: return Fail(TEXT("AlreadyHere"), XWText::Str(TEXT("Command.AlreadyHere")));
		}
		return Fail(TEXT("?"), TEXT("?"));
	}

	/** 通用检查（没有现成「只检查」函数的动词用；细的原因要真执行时才知道） */
	FCommandResult CheckOnMapStanding(const FPerson& P)
	{
		if (!P.IsOnMap()) { return Fail(TEXT("NotOnMap"), XWText::Str(TEXT("Command.NotOnMap2"))); }
		if (P.IsIncapacitated()) { return Fail(TEXT("Incapacitated"), XWText::Str(TEXT("Command.Incapacitated"))); }
		return Ok();
	}

	// --- 建城 ---

	FString MakeCityName(const FXWWorld& World, FCivilizationHandle Civ)
	{
		// 「文明名 + 序号」，比如「拉莱耶二城」；重名就往后数。数字和格式都在 Content.csv（Name.*）
		static const TCHAR* const Digits[] = { TEXT("Name.Digit0"), TEXT("Name.Digit1"), TEXT("Name.Digit2"), TEXT("Name.Digit3"), TEXT("Name.Digit4"), TEXT("Name.Digit5"), TEXT("Name.Digit6"), TEXT("Name.Digit7"), TEXT("Name.Digit8"), TEXT("Name.Digit9") };
		auto Chinese = [](int32 N)
		{
			if (N < 10) { return XWText::Str(Digits[N]); }
			const int32 Tens = N / 10, Ones = N % 10;
			return (Tens == 1 ? FString() : XWText::Str(Digits[Tens])) + XWText::Str(TEXT("Name.Ten")) + (Ones == 0 ? FString() : XWText::Str(Digits[Ones]));
		};
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FString Base = C ? C->Name : XWText::Str(TEXT("Name.NewCityBase"));
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		auto Taken = [&World, &All](const FString& Name) { return All.ContainsByPredicate([&World, &Name](FCityHandle H) { const FCity* X = World.GetCities().Find(H); return X && X->Name == Name; }); };
		for (const FString& Name : XWNames::GetCityNames()) { if (!Taken(Name)) { return Name; } }   // 先用城名池（表序，西幻风格）；用完再退回「国名 + 序号」
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(Civ, Mine);
		for (int32 N = Mine.Num() + 1; N < 100; ++N)
		{
			const FString Name = XWText::Fmt(TEXT("Name.CityNumbered"), TEXT("Civ"), FText::FromString(Base), TEXT("Number"), FText::FromString(Chinese(N)));
			const bool bTaken = All.ContainsByPredicate([&World, &Name](FCityHandle H) { const FCity* X = World.GetCities().Find(H); return X && X->Name == Name; });
			if (!bTaken) { return Name; }
		}
		return XWText::Fmt(TEXT("Name.CityNew"), TEXT("Civ"), FText::FromString(Base));
	}

	FCommandResult CheckFoundCity(const FXWWorld& World, const FPerson& P)
	{
		const FCommandResult Base = CheckOnMapStanding(P);
		if (!Base.bOk) { return Base; }
		if (!P.Civilization.IsSet() || P.IsMonster()) { return Fail(TEXT("NoCivilization"), XWText::Str(TEXT("Command.NoCivilization2"))); }
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(P.Civilization, Mine);
		const FCivilization* Civ = World.GetEntities().FindCivilization(P.Civilization);
		if (Mine.Num() > 0 && (!Civ || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FoundMoreCities"), Civ->Progress, World.GetTrees())))
		{
			return Fail(TEXT("NotUnlocked"), XWText::Str(TEXT("Command.NotUnlocked")));
		}
		const int32 Tile = P.TileIndex;
		if (World.GetCities().GetTileOwner(Tile).IsSet()) { return Fail(TEXT("InTerritory"), XWText::Str(TEXT("Command.InTerritory"))); }
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && World.GetGrid().GetDistance(Tile, C->CenterTile) < World.CityParams.MinDistanceBetweenCities)
			{
				return Fail(TEXT("TooClose"), XWText::Fmt(TEXT("Command.TooClose"), TEXT("City"), FText::FromString(C->Name), TEXT("Distance"), XWText::Int(World.CityParams.MinDistanceBetweenCities)));
			}
		}
		if (!World.GetCities().IsValidCitySite(Tile, World.GetMap(), World.GetGrid(), World.CityParams))
		{
			return Fail(TEXT("BadSite"), XWText::Str(TEXT("Command.BadSite")));
		}
		return Ok();
	}
	FCommandResult CheckVerb(const FXWWorld& World, const FXWCommand& C);
	FCommandResult Execute(FXWWorld& World, const FXWCommand& C);

	FCommandResult CheckVerbGrant(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		const FPerson* T = World.GetEntities().FindPerson(C.Target);
		if (!P.bProtagonist || !T || T->bProtagonist || T->IsMonster() || T->Civilization != P.Civilization || !XWLifeStage::IsAdult(*T)) { return Fail(TEXT("CannotGrant"), XWText::Str(TEXT("Command.CannotGrant"))); }
		if (C.Verb == ECommandVerb::LockPost && C.bFlag && !World.GetDistricts().GetSpecialistDistrict(C.Target).IsSet()
			&& !(World.GetCities().Find(World.GetCities().GetCityOf(C.Target)) && World.GetCities().Find(World.GetCities().GetCityOf(C.Target))->WorkAssignments.Contains(C.Target)))
		{
			return Fail(TEXT("NoPost"), XWText::Str(TEXT("Command.NoPost")));
		}
		return Ok();
	}

	FCommandResult CheckVerbWorkTile(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		const FCityHandle Home = World.GetCities().GetCityOf(A);
		if (P.IsOnMap() || !Home.IsSet()) { return Fail(TEXT("NotInCity"), XWText::Str(TEXT("Command.NotInCity"))); }
		if (XWErrands::IsOccupied(World, A)) { return Fail(TEXT("OnErrand"), XWText::Str(TEXT("Command.OccupiedByErrand"))); }   // 在办历练
		const FCity* HomeCity = World.GetCities().Find(Home);
		if (C.Issuer != A && World.GetCities().GetCityOf(C.Issuer) != Home && (!HomeCity || XWGovernor::GetMonarch(World, HomeCity->Civilization) != C.Issuer))
		{
			return Fail(TEXT("NotYourCity"), XWText::Str(TEXT("Command.NotYourCity")));   // 只收这座城的人、王下的
		}
		if (const FDistrictHandle Post = World.GetDistricts().GetDistrictAt(C.Tile); Post.IsSet())
		{
			if (World.GetCities().GetTileOwner(C.Tile) != Home) { return Fail(TEXT("NoDistrict"), XWText::Str(TEXT("Command.NoDistrict"))); }
			return FromSpecialist(World.GetDistricts().CanAssignSpecialist(Post, A));
		}
		const FCity* City = World.GetCities().Find(Home);
		if (const int32* Now = City ? City->WorkAssignments.Find(A) : nullptr; Now && *Now == C.Tile) { return Fail(TEXT("AlreadyHere"), XWText::Str(TEXT("Command.AlreadyHere2"))); }
		TSet<int32> HomeWorkable;   // 哈斯塔的人能耕本国的山
		XWBuildingTiles::GetHomeWorkable(World, Home, HomeWorkable);
		const FString Why = XWCityYields::CheckWorkTile(Home, C.Tile, World.GetCities(), World.GetMap(), World.GetGrid(), World.CityParams, World.GetDistricts(), &HomeWorkable);
		return Why.IsEmpty() ? Ok() : Fail(TEXT("CannotWork"), Why);
	}

	FCommandResult CheckVerbAnswerBargain(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		const FPendingBargain* B = World.PendingBargains.Find(C.Target);
		const FPerson* Who = World.GetEntities().FindPerson(C.Target);
		if (!B || !Who || B->Turn != World.GetCurrentTurn() || Who->Civilization != CivOf(World, C)) { return Fail(TEXT("NoBargain"), XWText::Str(TEXT("Command.NoBargain"))); }
		if (!C.bFlag) { return Ok(); }
		if (!XWObedience::CanPay(World, C.Target, B->Terms)) { return Fail(TEXT("NotEnoughDivinity"), XWText::Str(TEXT("Command.NotEnoughDivinity"))); }
		if (!XWObedience::CanStillGive(World, C.Target, B->Terms)) { return Fail(TEXT("GiftGone"), XWText::Str(TEXT("Command.GiftGone"))); }
		FXWCommand Original;
		FString Error;
		if (!FromJson(World, B->Command, Original, Error)) { return Fail(TEXT("NoBargain"), XWText::Str(TEXT("Command.NoBargain"))); }
		return CheckVerb(World, Original);
	}

	FCommandResult CheckVerbRescript(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		EMemorialVerdict V = EMemorialVerdict::Num;
		FString Why;
		if (!XWData::FindEnumByName(C.Id.ToString(), &GetMemorialVerdictId, V) || !XWMemorials::CanRescript(World, CivOf(World, C), C.Slot, V, &Why)) { return Fail(TEXT("CannotRescript"), Why.IsEmpty() ? XWText::Str(TEXT("Command.NoMemorial")) : Why); }
		if (V == EMemorialVerdict::Approve)   // 令拟案拟回来的一组：准了占一道，这次临世的次数用完就准不了
		{
			const FMemorial* M = XWMemorials::Find(World, C.Slot);
			if (M && M->Cause == FName(TEXT("DraftOrder")) && World.Court.EdictsUsed >= XWParams::Get<FEdictParams>().CourtUses) { return Fail(TEXT("EdictUsesOut"), XWText::Str(TEXT("Command.EdictUsesOut"))); }
		}
		FXWCommand Proposal;
		if ((V == EMemorialVerdict::Approve || V == EMemorialVerdict::Amend) && XWMemorials::GetProposal(World, C.Slot, V, Proposal))
		{
			if (V == EMemorialVerdict::Amend) { if (C.Target.IsSet()) { Proposal.Target = C.Target; } if (C.Amount != 0.0f) { Proposal.Amount = C.Amount; } }
			Proposal.Source = C.Source;
			return Check(World, Proposal);
		}
		return Ok();
	}

	FCommandResult CheckVerbArrangeMarriage(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		const FPersonHandle Other = C.People.Num() > 0 ? C.People[0] : FPersonHandle();
		const FPerson* Groom = World.GetEntities().FindPerson(C.Target);
		const FPerson* Bride = World.GetEntities().FindPerson(Other);
		if (!Groom || !Bride || Groom->Civilization != CivOf(World, C) || Bride->Civilization != CivOf(World, C)) { return Fail(TEXT("NotOwnPeople"), XWText::Str(TEXT("Command.MarryNotOwnPeople"))); }
		FName Why;
		if (!XWFamily::CanMarry(World, C.Target, Other, &Why)) { return Fail(TEXT("CannotMarry"), XWText::Str(*(FString(TEXT("Command.Marry")) + Why.ToString()))); }
		return Ok();
	}

	FCommandResult CheckVerbDelegate(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		if (C.Id.IsNone()) { return World.Errands.Walks.Contains(A) ? Ok() : Fail(TEXT("NotDelegated"), XWText::Str(TEXT("Command.NotDelegated"))); }
		const FCommandResult R = CheckOnMapStanding(P);
		if (!R.bOk) { return R; }
		if (XWBattleState::FindZoneOf(World, A) != INDEX_NONE) { return Fail(TEXT("InBattle"), XWText::Str(TEXT("Command.InBattle2"))); }
		EPersonJobKind Kind = EPersonJobKind::Num;
		if (!XWData::FindEnumByName(C.Id.ToString(), &GetPersonJobKindId, Kind)) { return Fail(TEXT("UnknownJob"), XWText::Str(TEXT("Command.UnknownJob"))); }
		if (C.Item.IsSet() && Kind != EPersonJobKind::Explore) { return Fail(TEXT("MapOnlyForExplore"), XWText::Str(TEXT("Command.MapOnlyForExplore"))); }
		const FString Why = XWRules::CheckDelegate(World, A, Kind, C.Item);
		return Why.IsEmpty() ? Ok() : Fail(TEXT("CannotDelegate"), Why);
	}

	FCommandResult CheckVerbExploreChoose(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		const FExploreSite* S = XWExploration::FindSite(World, FMath::RoundToInt(C.Amount));
		const FErrand* E = S ? XWErrands::Find(World, S->Errand) : nullptr;
		const FPerson* L = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		if (!L || L->Civilization != CivOf(World, C)) { return Fail(TEXT("NoRun"), XWText::Str(TEXT("Command.ExploreNoRun"))); }
		if (C.Id != TEXT("Withdraw")) { return Fail(TEXT("NoSuchChoice"), XWText::Str(TEXT("Command.ExploreNoSuchChoice"))); }
		return Ok();
	}


	/** 文明的动词（王已在 CheckPermission 查过）；外交令与没接上的落在 default */
	FCommandResult CheckCivVerb(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		switch (C.Verb)
		{
		case ECommandVerb::SetResearch:
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(CivOf(World, C));
			return FromResearch(XWProgress::CanResearch(C.Id, Civ->Progress, World.GetTrees()));   // 能研的都能挑
		}
		case ECommandVerb::ProposeDeal: return FromDeal(XWDiplomacy::CanProposeDeal(World, CivOf(World, C), C.TargetCiv, C.Gives, C.Wants, C.bFlag));
		case ECommandVerb::AnswerDeal:  return FromDeal(XWDiplomacy::CanAnswerDeal(World, CivOf(World, C), C.TargetCiv, C.bFlag));
		case ECommandVerb::EnactPolicy: return FromPolicy(XWPolicies::CanEnact(World, CivOf(World, C), C.Id));
		case ECommandVerb::RevokePolicy: return FromPolicy(XWPolicies::CanRevoke(World, CivOf(World, C), C.Id));
		case ECommandVerb::NameHeir: return XWOffices::CanNameHeir(World, CivOf(World, C), C.Target) ? Ok() : Fail(TEXT("BadPerson"), XWText::Str(TEXT("Command.BadHeir")));
		case ECommandVerb::GodWar: return FromGodWar(XWGodWar::Check(World, CivOf(World, C), XWGodWar::FindGodAt(World, C.Tile), C.People));
		case ECommandVerb::Ultimate: return FromUltimate(XWUltimates::Check(World, ActorOf(C), C.Tile, C.Tiles.Num() > 0 ? C.Tiles[0] : INDEX_NONE));
		case ECommandVerb::ShubExpedition: return C.Issuer == World.GetProtagonist() ? FromGodWar(XWGodWar::CheckExpedition(World, CivOf(World, C), C.People)) : FromGodWar(EGodWarResult::NoHero);
		case ECommandVerb::ExploreChoose:   // 只能撤回本国那一队（不分章，只有 Withdraw）
			return CheckVerbExploreChoose(World, C, A, P);
		case ECommandVerb::ChooseStory:  return FromStoryChoice(XWStoryEngine::CheckChoice(World, CivOf(World, C), C.Id.ToString(), StoryPath(C)));
		case ECommandVerb::GoTo:
		{
			const FString Why = XWMoveOrders::CheckGoTo(World, A, C.Tile);
			return Why.IsEmpty() ? Ok() : Fail(TEXT("Unreachable"), Why);
		}
		default:
		{
			EDiploOrder Order;
			if (ToDiploOrder(C.Verb, Order))
			{
				const FCommandResult R = FromDiplo(XWDiplomacy::CanIssue(World, CivOf(World, C), C.TargetCiv, Order));
				FWarRecord Goal;   // 宣战带目标：给了就要提得出来
				if (R.bOk && IsWarOrder(Order) && XWPacts::ReadGoal(World, C, CivOf(World, C), Goal) && !XWPacts::IsGoalValid(World, Goal)) { return Fail(TEXT("BadGoal"), XWText::Str(TEXT("Command.BadWarGoal"))); }
				return R;
			}
			return Fail(TEXT("NotImplemented"), XWText::Fmt(TEXT("Command.NotWired"), TEXT("Verb"), FText::FromString(GetCommandVerbName(C.Verb))));
		}
		}
	}

	/** 城的动词（城存在、权限已在 CheckPermission 查过）；别的交给文明的动词 */
	FCommandResult CheckCityVerb(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		switch (C.Verb)
		{
		case ECommandVerb::EnqueueBuilding:
			if (!XWBuilding::Find(C.Id)) { return Fail(TEXT("UnknownBuilding"), XWText::Str(TEXT("Command.UnknownBuilding"))); }
			return CheckCanEnqueue(World, C.City, MakeProductionItem(World, C.City, C.Id, C.Tile));
		case ECommandVerb::EnqueueWonder:  return FromWonder(XWWonder::CanEnqueue(World, C.City, C.Id, C.Tile));
		case ECommandVerb::Purchase:     return CheckPurchase(World, C);
		case ECommandVerb::StartProject: return CheckStartProject(World, C);
		case ECommandVerb::StopProject:
		{
			if (!XWProject::Find(C.Id)) { return FromProject(EProjectResult::UnknownProject); }
			const FCity* City = World.GetCities().Find(C.City);
			const bool bRunning = City && City->Projects.ContainsByPredicate([&C](const FActiveProject& P) { return P.ProjectId == C.Id; });
			return bRunning ? Ok() : Fail(TEXT("NotRunning"), XWText::Str(TEXT("Command.NotRunning")));
		}
		case ECommandVerb::CityAttack:
		{
			const FPersonHandle Shooter = XWCityDefense::GetShooter(World, C.City);
			if (!Shooter.IsSet()) { return Fail(TEXT("NoShooter"), XWText::Str(TEXT("Command.NoShooter"))); }
			return FromAttack(XWCombat::CanAct(World, Shooter, MakeCityActOrder(C)));
		}
		case ECommandVerb::Raze:         return FromRaze(XWCityDefense::CanRaze(World, C.City));
		case ECommandVerb::Liberate:     return FromLiberate(XWCityDefense::CanLiberate(World, C.City));
		case ECommandVerb::OpenTradeRoute: return FromTrade(XWTrade::CanEstablish(C.City, C.TargetCity, World));
		default: return CheckCivVerb(World, C, A, P);
		}
	}

	/** 个人在外面做的事（处决、俘获、集市、对话、救人、改良、探索、传教、晋升、装备、术式、建城）；别的交给城的动词 */
	FCommandResult CheckFieldVerb(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		switch (C.Verb)
		{
		case ECommandVerb::ExecuteFallen: return FromFallen(XWCombat::CanExecuteFallen(World, A, C.Target));
		case ECommandVerb::CaptureFallen: return FromCapture(XWCaptives::CanCapture(World, A, C.Target));
		case ECommandVerb::MarketBuy:  return C.Id.IsNone() ? XWMarket::CheckBuy(World, A, C.Item, C.Slot == 1) : XWMarket::CheckBuyLuxury(World, A, C.City, C.Id, FMath::RoundToInt(C.Amount), C.Slot == 1);   // 三级交易；奇珍按份
		case ECommandVerb::MarketConsign: return XWMarket::CheckConsign(World, A, C.Item, C.City, C.bFlag);
		case ECommandVerb::MarketSell: return XWMarket::CheckSell(World, A, C.Item);
		case ECommandVerb::AuctionSubmit: return XWCommerce::CheckSubmit(World, A, static_cast<EAuctionPurse>(FMath::Clamp(C.Slot, 0, 1)), C.Item, C.Id, FMath::RoundToInt(C.Amount));   // 拍卖会
		case ECommandVerb::AuctionBid:    return XWCommerce::CheckBid(World, A, C.Slot, static_cast<EAuctionPurse>(FMath::Clamp(C.Tile, 0, 1)), C.Amount, C.Target);
		case ECommandVerb::Speak:      return XWDialogue::CheckSpeak(World, C);   // 对话
		case ECommandVerb::Talk:   // 群聊工作台；改旨再查敕令「召回」
		{
			const FCommandResult R = XWDialogue::CheckTalk(World, C);
			if (!R.bOk || C.Id != FName(TEXT("Amend"))) { return R; }
			return XWEdicts::Check(World, MakeAmendRecall(C));
		}
		case ECommandVerb::DialogueReply: return XWDialogue::CheckReply(World, C);
		case ECommandVerb::RescueFallen:  return FromFallen(XWCombat::CanRescueFallen(World, A, C.Target));
		case ECommandVerb::Improve:    return FromImprove(XWImprove::CanStart(A, C.Id, World));
		case ECommandVerb::TileAction:
		{
			EUnitAction Action;
			if (!ParseUnitAction(C.Id, Action)) { return Fail(TEXT("UnknownAction"), XWText::Str(TEXT("Command.UnknownAction"))); }
			return FromUnitAction(XWUnitAction::CanDo(A, Action, World));
		}
		case ECommandVerb::Explore:     return FromExplore(XWExploration::CanStartLeaf(World, A, C.Item));
		case ECommandVerb::ExploreSite: return FromExploreSite(XWExploration::CanStart(World, ExploreSiteOf(World, C), A, C.People));
		case ECommandVerb::Preach:     return FromPreach(XWMissionary::CanStart(World, A, C.City));
		case ECommandVerb::StopPreach: return P.PreachCity.IsSet() ? Ok() : Fail(TEXT("NotPreaching"), XWText::Str(TEXT("Command.NotPreaching")));
		case ECommandVerb::Promote:    return FromPromote(XWSequence::CanPromote(World, A, C.City, C.Id, C.Items));
		case ECommandVerb::Equip:      return FromEquip(XWEquip::CanEquip(World, A, C.Item));
		case ECommandVerb::Unequip:
			if (C.Slot < 0 || C.Slot >= static_cast<int32>(EEquipSlot::Num)) { return Fail(TEXT("BadSlot"), XWText::Str(TEXT("Command.BadSlot"))); }
			return FromEquip(XWEquip::CanUnequip(World, A, static_cast<EEquipSlot>(C.Slot)));
		case ECommandVerb::SlotSkill:  return FromSkillSlot(XWSkillSlots::CanEquip(World, A, C.Slot, C.Id));
		case ECommandVerb::UnslotSkill: return FromSkillSlot(XWSkillSlots::CanUnequip(World, A, C.Slot));
		case ECommandVerb::FoundCity:  return CheckFoundCity(World, P);
		default: return CheckCityVerb(World, C, A, P);
		}
	}

	/** 个人的动词（走、打、神授、朝政、敕令、赐婚、托管……）；别的交给外面做的事 */
	FCommandResult CheckPersonVerb(const FXWWorld& World, const FXWCommand& C, FPersonHandle A, const FPerson& P)
	{
		switch (C.Verb)
		{
		case ECommandVerb::Move:       return CheckMove(World, A, C.Tile);
		case ECommandVerb::LeaveCity:  return FromCityPass(XWMovement::CanLeaveCity(World, A, C.Tile));
		case ECommandVerb::EnterCity:
		{
			const FCommandResult R = CheckOnMapStanding(P);
			return R.bOk ? FromCityPass(XWMovement::CanEnterCity(World, A)) : R;
		}
		case ECommandVerb::Attack:     return FromAttack(XWCombat::CanAct(World, A, MakeActOrder(C)));
		case ECommandVerb::Pass:
			if (XWBattleState::FindZoneOf(World, A) == INDEX_NONE) { return Fail(TEXT("NotInBattle"), XWText::Str(TEXT("Command.NotInBattle"))); }
			return XWBattle::IsTurnOf(World, A) ? Ok() : FromAttack(EAttackResult::NotYourTurn);
		case ECommandVerb::Sacrifice: return XWOracles::CheckOffer(World, C);   // 献上（王下，当场完成）
		case ECommandVerb::YogPanel: case ECommandVerb::YogPresence: case ECommandVerb::YogFate: case ECommandVerb::YogOmnipresence: case ECommandVerb::YogLook:
			return XWYogAbilities::Check(World, C);   // 犹格·索托斯的能力：只有主角、按序列开放、冷却
		case ECommandVerb::Grant: case ECommandVerb::LockPost:   // 神授、锁岗：主角对本国成年人
			return CheckVerbGrant(World, C, A, P);
		case ECommandVerb::Gift: return FromGift(XWTastes::CanGive(World, A, C.Target, C.Id, C.Item));   // 送礼
		case ECommandVerb::Standby:   // 待命
		{
			const FCommandResult R = CheckOnMapStanding(P);
			if (!R.bOk) { return R; }
			if (XWBattleState::FindZoneOf(World, A) != INDEX_NONE) { return Fail(TEXT("InBattle"), XWText::Str(TEXT("Command.InBattle"))); }
			return P.bStandby ? Fail(TEXT("AlreadyStandby"), XWText::Str(TEXT("Command.AlreadyStandby"))) : Ok();
		}
		case ECommandVerb::WorkTile:   // 在这一格工作：城里的人；格是本城的楼 = 进楼，地 = 耕地（条件同自动分配）
			return CheckVerbWorkTile(World, C, A, P);
		case ECommandVerb::CityPass:   // 城空过：正轮到这座城出手
			return World.BattleZones.ContainsByPredicate([&C](const FBattleZone& Z) { return Z.CityAt(Z.Cursor) == C.City; })
				? Ok() : Fail(TEXT("NotYourTurn"), XWText::Str(TEXT("Command.NotYourTurn")));
		case ECommandVerb::Starve:   // 饿肚子选谁死
		{
			const FCity* City = World.GetCities().Find(C.City);
			if (!City || !City->bStarving) { return Fail(TEXT("NotStarving"), XWText::Str(TEXT("Command.NotStarving"))); }
			if (!City->Citizens.Contains(C.Target)) { return Fail(TEXT("NotHere"), XWText::Str(TEXT("Command.NotHere"))); }
			return XWCityGrowth::CanStarve(World, C.City, C.Target) ? Ok() : Fail(TEXT("King"), XWText::Str(TEXT("Command.King")));
		}
		case ECommandVerb::AnswerBargain:   // 答复条件：这回合他开过条件、是本国的人；答应的话付得起、原指令还做得了
			return CheckVerbAnswerBargain(World, C, A, P);
		case ECommandVerb::PacifyCity: return FromPacify(XWLoyalty::CanPacify(World, C.City, C.Id));   // 怀柔 / 镇压 / 教化
		case ECommandVerb::ReplaceOfficer: return FromReplaceOfficer(XWOffices::CanReplace(World, C.People.Num() > 0 ? C.People[0] : FPersonHandle(), C.Target));   // 手动任命
		case ECommandVerb::Rescript:   // 朱批：奏章在王手里没批完；准、改的提议本身要过得了检查
			return CheckVerbRescript(World, C, A, P);
		case ECommandVerb::ReadInner: { const FMemorial* M = XWMemorials::Find(World, C.Slot); return M && M->Civ == CivOf(World, C) ? Ok() : Fail(TEXT("NoMemorial"), XWText::Str(TEXT("Command.NoMemorial"))); }
		case ECommandVerb::DelegateRescript: { FString Why; return XWMemorials::CanDelegate(World, CivOf(World, C), C.Id, C.Target, &Why) ? Ok() : Fail(TEXT("CannotDelegate"), Why); }
		case ECommandVerb::HandleCase:   // 处理案；玩家准之前先试提议下不下得成，下不成说原因、案留着（可以改或驳）
		{
			FString Why;
			if (!XWCases::CanHandle(World, CivOf(World, C), C.Slot, C.Id, &Why, C.Id == FName(TEXT("Act.Delegate")) ? C.Target : FPersonHandle())) { return Fail(TEXT("CannotHandleCase"), Why); }
			if (C.Id == FName(TEXT("Act.Approve")) && C.Target.IsSet())   // 人选之争挑的那一位要是卷里荐的
			{
				const FDocCase* Case = XWDocs::FindCase(World, C.Slot);
				TArray<FPersonHandle> Nominees;
				if (Case) { XWCases::GetNominees(World, *Case, Nominees); }
				if (!Nominees.Contains(C.Target)) { return Fail(TEXT("BadNominee"), XWText::Str(TEXT("Command.CaseBadNominee"))); }
			}
			if (C.Source == ECommandSource::Player && C.Id == FName(TEXT("Act.Approve")))
			{
				const FString Blocked = ApproveBlockedWhy(World, C, C.Slot);
				if (!Blocked.IsEmpty()) { return Fail(TEXT("ProposalBlocked"), XWText::Fmt(TEXT("Command.CaseProposalBlocked"), TEXT("Why"), FText::FromString(Blocked))); }
			}
			return Ok();
		}
		case ECommandVerb::EndCourt: return C.Issuer == World.GetProtagonist() && XWCourtDay::IsInCourt(World) ? Ok() : Fail(TEXT("NotInCourt"), XWText::Str(TEXT("Command.EdictNotInCourt")));   // 结束临世
		case ECommandVerb::SwapOracle: { FString Why; return C.Issuer == World.GetProtagonist() && XWOracles::CanSwap(World, &Why) ? Ok() : Fail(TEXT("CannotSwapOracle"), Why); }   // 换神谕牌
		case ECommandVerb::CourtNext:   // 临世走到下一段
		{
			FString Why;
			if (C.Issuer != World.GetProtagonist()) { return Fail(TEXT("NotInCourt"), XWText::Str(TEXT("Command.EdictNotInCourt"))); }
			return XWCourtDay::CanNext(World, &Why) ? Ok() : Fail(TEXT("CannotCourtNext"), Why);
		}
		case ECommandVerb::RenameCity:   // 改城名：本国的城，新名字不空、不超长、不和任何一座城重名
		{
			constexpr int32 MaxCityNameLength = 12;
			const FCity* City = World.GetCities().Find(C.City);
			if (!City || City->Civilization != CivOf(World, C)) { return Fail(TEXT("NotOwnCity"), XWText::Str(TEXT("Command.RenameNotOwn"))); }
			const FString Name = C.Reason.TrimStartAndEnd();
			if (Name.IsEmpty()) { return Fail(TEXT("EmptyName"), XWText::Str(TEXT("Command.RenameEmpty"))); }
			if (Name.Len() > MaxCityNameLength) { return Fail(TEXT("NameTooLong"), XWText::Fmt(TEXT("Command.RenameTooLong"), TEXT("N"), XWText::Int(MaxCityNameLength))); }
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);
			const bool bTaken = All.ContainsByPredicate([&World, &Name, &C](FCityHandle H) { const FCity* X = World.GetCities().Find(H); return H != C.City && X && X->Name == Name; });
			return bTaken ? Fail(TEXT("NameTaken"), XWText::Str(TEXT("Command.RenameTaken"))) : Ok();
		}
		case ECommandVerb::CourtBegin:   // 开临世
			if (C.Issuer != World.GetProtagonist()) { return Fail(TEXT("NotInCourt"), XWText::Str(TEXT("Command.EdictNotInCourt"))); }
			return XWCourtDay::IsCourtDue(World) ? Ok() : Fail(TEXT("CourtNotDue"), XWText::Str(TEXT("Command.CourtNotDue")));
		case ECommandVerb::CourtGoTo:   // 临世去一样可选的段
		{
			FString Why;
			if (C.Issuer != World.GetProtagonist()) { return Fail(TEXT("NotInCourt"), XWText::Str(TEXT("Command.EdictNotInCourt"))); }
			return XWCourtDay::CanGoTo(World, C.Id, &Why) ? Ok() : Fail(TEXT("CannotCourtGoTo"), Why);
		}
		case ECommandVerb::AppointOffice: return FromAppointOffice(XWOffices::CanAppointOffice(World, CivOf(World, C), C.Target, C.Id));   // 王点名近臣、监察
		case ECommandVerb::IssueEdict: return XWEdicts::Check(World, C);   // 下敕令
		case ECommandVerb::OpenScheme: return XWEdicts::CheckOpenScheme(World, C);   // 开谋划
		case ECommandVerb::CloseScheme:
		{
			const FScheme* S = World.Edicts.Schemes.FindByPredicate([&](const FScheme& X) { return X.Id == C.Slot; });
			return S && S->Status == ESchemeStatus::Active && S->Civ == CivOf(World, C) ? Ok() : Fail(TEXT("NoScheme"), XWText::Str(TEXT("Command.NoScheme")));
		}
		case ECommandVerb::ArrangeMarriage:   // 赐婚：两个都是本国的人、能结婚（成年、都未婚、不是近亲）
			return CheckVerbArrangeMarriage(World, C, A, P);
		case ECommandVerb::PutOff:   // 先不管
			return XWPlayerEvents::CanPutOff(World, CivOf(World, C), C.Id.ToString()) ? Ok() : Fail(TEXT("NothingToPutOff"), XWText::Str(TEXT("Command.NothingToPutOff")));
		case ECommandVerb::Delegate:   // 托管
			return CheckVerbDelegate(World, C, A, P);
		default: return CheckFieldVerb(World, C, A, P);
		}
	}

	/** 动词本身的检查（权限已过） */
	FCommandResult CheckVerb(const FXWWorld& World, const FXWCommand& C)
	{
		const FPersonHandle A = ActorOf(C);
		const FPerson& P = *World.GetEntities().FindPerson(A);
		// 玩家不直接排产、不买：营建、拨款走敕令
		if (C.Source == ECommandSource::Player && (C.Verb == ECommandVerb::EnqueueBuilding || C.Verb == ECommandVerb::EnqueueWonder || C.Verb == ECommandVerb::Purchase))
		{
			return Fail(TEXT("UseEdict"), XWText::Str(TEXT("Command.UseEdict")));
		}
		// 玩家的首都一次只排一项，造完再选；别的城（城主排）、AI 的城照旧能排多项
		if (C.Verb == ECommandVerb::EnqueueBuilding || C.Verb == ECommandVerb::EnqueueWonder)
		{
			const FCity* City = World.GetCities().Find(C.City);
			if (City && City->bIsCapital && World.IsPlayerControlled(City->Civilization) && City->ProductionQueue.Num() > 0) { return Fail(TEXT("OneAtATime"), XWText::Str(TEXT("Command.OneAtATime"))); }
		}
		return CheckPersonVerb(World, C, A, P);
	}

	FCommandResult ExecuteGrant(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		FPerson* T = World.GetEntities().FindPerson(C.Target);
		if (!T) { return Fail(TEXT("CannotGrant"), XWText::Str(TEXT("Command.CannotGrant"))); }
		if (C.Verb == ECommandVerb::Grant) { T->bGranted = C.bFlag; if (!C.bFlag) { T->bPostLocked = false; } }
		else { T->bPostLocked = C.bFlag; if (C.bFlag) { T->bGranted = true; } }   // 锁岗也是神授
		return Ok();
	}

	FCommandResult ExecuteWorkTile(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		const FCityHandle Home = World.GetCities().GetCityOf(A);
		FCity* City = World.GetCities().Find(Home);
		if (!City) { return Fail(TEXT("NotInCity"), XWText::Str(TEXT("Command.NotInCity"))); }
		// 一人一处：进楼就不耕地，耕地就离开楼
		const FDistrictHandle Was = World.GetDistricts().GetSpecialistDistrict(A);
		if (const FDistrictHandle Post = World.GetDistricts().GetDistrictAt(C.Tile); Post.IsSet())
		{
			if (!World.GetDistricts().AssignSpecialist(Post, A, World.GetEntities())) { return FromSpecialist(World.GetDistricts().CanAssignSpecialist(Post, A)); }
			XWCityYields::UnassignCitizen(Home, A, World.GetCities());
			XWCityYields::ReassignCitizensNow(World, Home);
			return Ok();
		}
		if (Was.IsSet()) { World.GetDistricts().RemoveSpecialist(Was, A, World.GetEntities()); }
		const int32* Old = City->WorkAssignments.Find(A);
		const int32 OldTile = Old ? *Old : INDEX_NONE;
		FPersonHandle Other;
		for (const TPair<FPersonHandle, int32>& W : City->WorkAssignments) { if (W.Value == C.Tile && W.Key != A) { Other = W.Key; break; } }
		City->WorkAssignments.Add(A, C.Tile);
		if (Other.IsSet())
		{
			if (OldTile != INDEX_NONE) { City->WorkAssignments.Add(Other, OldTile); }
			else { City->WorkAssignments.Remove(Other); }
		}
		XWCityYields::ReassignCitizensNow(World, Home);
		return Ok();
	}

	FCommandResult ExecuteStarve(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		FCity* City = World.GetCities().Find(C.City);
		const FPerson* Dying = World.GetEntities().FindPerson(C.Target);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Commands] %s ran out of food; chose %s to starve"), City ? *City->Name : TEXT("?"), Dying ? *Dying->Name : TEXT("?"));
		if (City) { City->bStarving = false; }
		World.KillPerson(C.Target);   // 理性回犹格
		return Ok();
	}

	FCommandResult ExecuteRescript(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		EMemorialVerdict V = EMemorialVerdict::Num;
		XWData::FindEnumByName(C.Id.ToString(), &GetMemorialVerdictId, V);
		FXWCommand P;
		bool bWorks = false;
		if (XWMemorials::GetProposal(World, C.Slot, V == EMemorialVerdict::Reject ? EMemorialVerdict::Approve : V, P)) { P.Source = C.Source; bWorks = Check(World, P).bOk; }
		if (V != EMemorialVerdict::Hold && V != EMemorialVerdict::Read && XWMemorials::GetProposal(World, C.Slot, V, P))
		{
			if (V == EMemorialVerdict::Amend) { if (C.Target.IsSet()) { P.Target = C.Target; } if (C.Amount != 0.0f) { P.Amount = C.Amount; } }
			P.Source = C.Source;
			const FCommandResult R = Issue(World, P);
			if (!R.bOk && V != EMemorialVerdict::Reject) { return R; }
		}
		TArray<FXWCommand> Bundle;   // 谋划的献策：准了一组敕令逐道下，下不成的跳过；令拟案拟回来的一组只占一道
		if (V == EMemorialVerdict::Approve && XWMemorials::GetBundle(World, C.Slot, Bundle))
		{
			const FMemorial* M = XWMemorials::Find(World, C.Slot);
			const bool bDraft = M && M->Cause == FName(TEXT("DraftOrder"));
			const int32 Thread = M ? M->Case : INDEX_NONE;
			int32 Issued = 0;
			for (FXWCommand& B : Bundle)
			{
				if (C.Source != ECommandSource::Player) { B.Source = C.Source; }
				B.Case = Thread;   // 差事禀报归回这一卷
				B.bRescripted |= bDraft;
				if (Issue(World, B).bOk) { ++Issued; }
			}
			if (bDraft && Issued > 0 && XWCourtDay::IsInCourt(World)) { ++World.Court.EdictsUsed; }
			bWorks = true;
		}
		XWMemorials::Rescript(World, C.Slot, V, C.Issuer, bWorks);
		return Ok();
	}

	FCommandResult ExecuteHandleCase(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		if (C.Id == FName(TEXT("Act.ApproveAll")))
		{
			TArray<const FDocCase*> Book;
			XWCases::GetBook(World, CivOf(World, C), Book);
			TArray<TPair<int32, FName>> Todo;
			for (const FDocCase* Case : Book) { if (Case->Suggest != FName(TEXT("Act.Ignore")) && !Case->Suggest.IsNone()) { Todo.Emplace(Case->Thread, Case->Suggest); } }
			for (const TPair<int32, FName>& T : Todo) { RunCaseAction(World, C, T.Key, T.Value); }
			return Ok();
		}
		if (C.Id == FName(TEXT("Act.Draft")))   // 令拟案：律典庭当场拟一组，递进这一卷
		{
			return XWCases::Draft(World, C.Slot) != INDEX_NONE ? Ok() : Fail(TEXT("CaseDraftEmpty"), XWText::Str(TEXT("Command.CaseDraftEmpty")));
		}
		RunCaseAction(World, C, C.Slot, C.Id, C.Id == FName(TEXT("Act.Delegate")) ? C.Target : FPersonHandle());
		return Ok();
	}

	FCommandResult ExecuteAnswerBargain(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		const FPendingBargain B = World.PendingBargains.FindChecked(C.Target);
		World.PendingBargains.Remove(C.Target);
		if (!C.bFlag)
		{
			FObedienceVerdict Refused;
			Refused.Answer = EObedience::Refuse;
			XWObedience::NoteDisobeyed(World, C.Target, Refused);
			return Ok();
		}
		XWObedience::ApplyTerms(World, C.Target, B.Terms);
		FXWCommand Original;
		FString Error;
		FromJson(World, B.Command, Original, Error);
		return Execute(World, Original);
	}

	FCommandResult ExecuteDelegate(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		World.Errands.Walks.Remove(A);
		EPersonJobKind Kind = EPersonJobKind::Num;
		if (!C.Id.IsNone() && XWData::FindEnumByName(C.Id.ToString(), &GetPersonJobKindId, Kind)) { XWRules::Delegate(World, A, Kind, C.Item); }
		return Ok();
	}

	FCommandResult ExecuteTalk(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		if (C.Id == FName(TEXT("Decide")))
		{
			const FDialogue* D = XWDialogue::Find(World, C.Slot);
			const FCommandResult R = XWDialogue::Talk(World, C);
			if (!R.bOk || !D) { return R; }
			const int32 Thread = D->Case;
			RunCaseAction(World, C, Thread, C.Ids[0]);
			XWDialogue::MarkDecided(World, C.Slot, C.Ids[0]);
			return R;
		}
		if (C.Id == FName(TEXT("Amend")))   // 改旨：照敕令「召回」办（本来就不占次数），再记一句
		{
			const FCommandResult Recall = XWEdicts::Execute(World, MakeAmendRecall(C));
			if (!Recall.bOk) { return Recall; }
		}
		return XWDialogue::Talk(World, C);
	}

	FCommandResult ExecuteExploreSite(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		const int32 Site = ExploreSiteOf(World, C);
		const FCommandResult R = FromExploreSite(XWExploration::CanStart(World, Site, A, C.People));
		if (!R.bOk) { return R; }
		return XWExploration::Start(World, Site, A, C.People, FNetNode::Of(A)) != INDEX_NONE ? Ok() : Fail(TEXT("CannotStart"), XWText::Str(TEXT("Command.ExploreCannotStart")));
	}

	FCommandResult ExecuteEnqueueBuilding(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		const bool bNew = !World.GetDistricts().HasDistrictAt(C.Tile);
		const EProductionResult R = XWProduction::Enqueue(C.City, MakeProductionItem(World, C.City, C.Id, C.Tile),
			World.GetCities(), World.GetDistricts(), World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees());
		// 在建占格：新楼一排进去，目标格上原有的改良当场拆掉（撤掉排队也不回来）
		if (R == EProductionResult::Ok && bNew && World.GetGrid().IsValidIndex(C.Tile)
			&& World.GetMap().GetTile(C.Tile).Improvement.IsValid())
		{
			World.GetMapMutable().SetImprovement(C.Tile, FImprovementId());
		}
		// 产出从排的那一刻就停：耕着这一格的人当场收回、改派
		if (R == EProductionResult::Ok && bNew) { XWCityYields::ReassignCitizensNow(World, C.City); }
		return FromProduction(R);
	}

	/** 文明的动词（研究、交易、国策、外交……）；外交令与没实现的落在 default */
	FCommandResult ExecuteCivVerb(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		switch (C.Verb)
		{
		case ECommandVerb::SetResearch:
		{
			FCivilizationProgress& Progress = World.GetEntities().FindCivilization(CivOf(World, C))->Progress;
			return FromResearch(XWProgress::SetResearch(C.Id, Progress, World.GetTrees()));
		}
		case ECommandVerb::ProposeDeal: return FromDeal(XWDiplomacy::ProposeDeal(World, CivOf(World, C), C.TargetCiv, C.Gives, C.Wants, C.bFlag));
		case ECommandVerb::AnswerDeal:  return FromDeal(XWDiplomacy::AnswerDeal(World, CivOf(World, C), C.TargetCiv, C.bFlag));
		case ECommandVerb::ChooseStory:  return FromStoryChoice(XWStoryEngine::Choose(World, CivOf(World, C), C.Id.ToString(), StoryPath(C)));
		case ECommandVerb::GoTo:         return XWMoveOrders::GoTo(World, A, C.Tile) ? Ok() : Fail(TEXT("Unreachable"), XWText::Str(TEXT("Command.Unreachable2")));
		case ECommandVerb::EnactPolicy:   // 主角下的（玩家、场景）分阶段推，规则兜底与大模型当场立
			return FromPolicy(XWPolicies::Enact(World, CivOf(World, C), C.Id, C.Issuer == World.GetProtagonist() && (C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario)));
		case ECommandVerb::RevokePolicy: return FromPolicy(XWPolicies::Revoke(World, CivOf(World, C), C.Id));
		case ECommandVerb::NameHeir: return XWOffices::NameHeir(World, CivOf(World, C), C.Target) ? Ok() : Fail(TEXT("BadPerson"), XWText::Str(TEXT("Command.BadHeir")));
		case ECommandVerb::GodWar: return FromGodWar(XWGodWar::Start(World, CivOf(World, C), XWGodWar::FindGodAt(World, C.Tile), C.People));
		case ECommandVerb::Ultimate: return FromUltimate(XWUltimates::Cast(World, ActorOf(C), C.Tile, C.Tiles.Num() > 0 ? C.Tiles[0] : INDEX_NONE));
		case ECommandVerb::ShubExpedition: return C.Issuer == World.GetProtagonist() ? FromGodWar(XWGodWar::StartExpedition(World, CivOf(World, C), C.People)) : FromGodWar(EGodWarResult::NoHero);
		case ECommandVerb::ExploreChoose:   // 撤回
			return XWExploration::Withdraw(World, FMath::RoundToInt(C.Amount)) ? Ok() : Fail(TEXT("NoRun"), XWText::Str(TEXT("Command.ExploreNoRun")));
		default:
		{
			EDiploOrder Order;
			if (ToDiploOrder(C.Verb, Order))
			{
				const FCivilizationHandle By = CivOf(World, C);
				FWarRecord Goal;
				const bool bGoal = IsWarOrder(Order) && XWDiplomacy::CanIssue(World, By, C.TargetCiv, Order) == EDiploOrderResult::Ok
					&& (XWPacts::ReadGoal(World, C, By, Goal) || XWPacts::PickGoal(World, By, C.TargetCiv, TArray<EWarGoalKind>(), Goal));   // 宣战定目标：没给就按估价挑一个
				if (bGoal && XWPacts::YieldsToGoal(World, By, C.TargetCiv))   // 对方打不过：看到目标就照给、不打（施压的「照办」也走这里）
				{
					XWPacts::YieldGoal(World, Goal);   // 照给留痕：记怨、记编年史
					return Ok();
				}
				const FCommandResult R = FromDiplo(XWDiplomacy::Issue(World, By, C.TargetCiv, Order));
				if (R.bOk && bGoal) { XWPacts::SetWarGoal(World, Goal); }
				return R;
			}
			return Fail(TEXT("NotImplemented"), XWText::Str(TEXT("Command.NotImplemented")));
		}
		}
	}

	/** 城的动词（排产、购买、项目、城出手……）；别的交给文明的动词 */
	FCommandResult ExecuteCityVerb(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		switch (C.Verb)
		{
		case ECommandVerb::EnqueueBuilding:
			return ExecuteEnqueueBuilding(World, C, A);
		case ECommandVerb::EnqueueWonder:
		{
			const EWonderResult R = XWWonder::Enqueue(World, C.City, C.Id, C.Tile);
			if (R == EWonderResult::Ok) { XWCityYields::ReassignCitizensNow(World, C.City); }   // 在建占格：耕着这一格的人当场收回、改派
			return FromWonder(R);
		}
		case ECommandVerb::Purchase:
			if (XWWonder::Find(C.Id))   // 买构筑神迹：扣钱、从队列拿掉、交给神迹建成的那条路（全世界唯一、别城在建的照规则退）
			{
				FCity* City = World.GetCities().Find(C.City);
				const int32 At = City ? FindQueuedWonder(*City, C.Id, C.Tile) : INDEX_NONE;
				if (At == INDEX_NONE) { return Fail(TEXT("NotQueued"), XWText::Str(TEXT("Command.NotQueued"))); }
				FProductionItem Item = City->ProductionQueue[At];
				const EPurchaseCurrency Currency = static_cast<EPurchaseCurrency>(C.Slot);
				const EYieldType Yield = EYieldType::Gold;
				const float Price = XWProduction::GetPurchasePrice(Item, Currency, World.DistrictParams);
				City->ProductionQueue.RemoveAt(At);
				Item.AccumulatedProduction = Item.ProductionCost;
				if (!XWWonder::OnProductionFinished(World, C.City, Item)) { return Fail(TEXT("CannotPlace"), XWText::Str(TEXT("Command.CannotPlace"))); }   // 检查过能放，正常到不了这里
				if (const FCivilizationHandle Owner = World.GetCities().Find(C.City)->Civilization; World.GetEntities().FindCivilization(Owner)) { XWHoldings::Spend(World, FHolder::OfCity(C.City), Yield, Price, TEXT("Purchase")); }
				return Ok();
			}
			{
				const FProductionItem Item = MakeProductionItem(World, C.City, C.Id, C.Tile);
				const EPurchaseCurrency Currency = static_cast<EPurchaseCurrency>(C.Slot);
				const EYieldType Yield = EYieldType::Gold;
				const float Price = XWProduction::GetPurchasePrice(Item, Currency, World.DistrictParams);
				const FCity* Buyer = World.GetCities().Find(C.City);
				const FCivilizationHandle Owner = Buyer ? Buyer->Civilization : FCivilizationHandle();
				const EProductionResult Bought = XWProduction::Purchase(C.City, Item, Currency,
					World.GetCities(), World.GetDistricts(), World.GetEntities(), World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetTrees(),
					XWHoldings::Get(World, FHolder::OfCity(C.City), Yield));
				if (Bought == EProductionResult::Ok)   // 扣钱放在成功之后：失败了不能白扣
				{
					XWHoldings::Spend(World, FHolder::OfCity(C.City), Yield, Price, TEXT("Purchase"));
					XWBuildingTiles::Build(World, C.City, C.Tile, C.Id);   // 买下的楼当场建成（新建或原地升级）
				}
				return FromProduction(Bought);
			}
		case ECommandVerb::StartProject:
		{
			const FCraftOrder Order = MakeCraftOrder(C);
			return FromProject(XWProject::Start(World, C.City, C.Id, C.Ids.Num() > 0 ? &Order : nullptr));
		}
		case ECommandVerb::StopProject:
			return XWProject::Stop(World, C.City, C.Id) ? Ok() : Fail(TEXT("NotRunning"), XWText::Str(TEXT("Command.NotRunning")));
		case ECommandVerb::CityAttack:     return FromAttack(XWCombat::Act(World, XWCityDefense::GetShooter(World, C.City), MakeCityActOrder(C)));
		case ECommandVerb::Raze:           return FromRaze(XWCityDefense::Raze(World, C.City));
		case ECommandVerb::Liberate:       return FromLiberate(XWCityDefense::Liberate(World, C.City));
		case ECommandVerb::OpenTradeRoute: return FromTrade(XWTrade::Establish(C.City, C.TargetCity, World));
		default: return ExecuteCivVerb(World, C, A);
		}
	}

	/** 个人的动词（走、打、朝政、对话、探索……）；别的交给城的动词 */
	FCommandResult ExecutePersonVerb(FXWWorld& World, const FXWCommand& C, FPersonHandle A)
	{
		switch (C.Verb)
		{
		case ECommandVerb::Move:
			return XWMovement::MovePersonTo(World, A, C.Tile) ? Ok() : Fail(TEXT("Unreachable"), XWText::Str(TEXT("Command.Unreachable")));
		case ECommandVerb::LeaveCity:  return FromCityPass(XWMovement::LeaveCity(World, A, C.Tile));
		case ECommandVerb::EnterCity:  return FromCityPass(XWMovement::EnterCity(World, A));
		case ECommandVerb::Attack:     return FromAttack(XWCombat::Act(World, A, MakeActOrder(C)));
		case ECommandVerb::Pass:
			return XWBattle::Pass(World, A) ? Ok() : FromAttack(EAttackResult::NotYourTurn);
		case ECommandVerb::Standby:
			if (FPerson* P = World.GetEntities().FindPerson(A)) { P->bStandby = true; }
			return Ok();
		case ECommandVerb::Sacrifice: return XWOracles::Offer(World, C);
		case ECommandVerb::YogPanel: case ECommandVerb::YogPresence: case ECommandVerb::YogFate: case ECommandVerb::YogOmnipresence: case ECommandVerb::YogLook:
			return XWYogAbilities::Execute(World, C);
		case ECommandVerb::Grant: case ECommandVerb::LockPost:
			return ExecuteGrant(World, C, A);
		case ECommandVerb::Gift: return FromGift(XWTastes::Give(World, A, C.Target, C.Id, C.Item));
		case ECommandVerb::CityPass:
			return XWBattle::PassCity(World, C.City) ? Ok() : Fail(TEXT("NotYourTurn"), XWText::Str(TEXT("Command.NotYourTurn")));
		case ECommandVerb::WorkTile:   // 耕这一格：那一格有人就两人对调；他原来闲着，那人当场重新自动派地
			return ExecuteWorkTile(World, C, A);
		case ECommandVerb::Starve:
			return ExecuteStarve(World, C, A);
		case ECommandVerb::PutOff:
			XWPlayerEvents::PutOff(World, CivOf(World, C), C.Id.ToString());
			return Ok();
		case ECommandVerb::PacifyCity: return FromPacify(XWLoyalty::Pacify(World, C.City, C.Id));   // 怀柔 / 镇压 / 教化
		case ECommandVerb::ReplaceOfficer: return FromReplaceOfficer(XWOffices::Replace(World, C.People.Num() > 0 ? C.People[0] : FPersonHandle(), C.Target));   // 手动任命
		case ECommandVerb::Rescript:   // 朱批：准 / 改 / 驳（外交来书驳了也要答复）先下附带的那道令，再记朱批
			return ExecuteRescript(World, C, A);
		case ECommandVerb::ReadInner: XWMemorials::ReadInner(World, C.Slot); return Ok();
		case ECommandVerb::DelegateRescript: XWMemorials::SetDelegate(World, C.Id, C.Target); return Ok();
		case ECommandVerb::SwapOracle: XWOracles::Swap(World); return Ok();   // 换神谕牌
		case ECommandVerb::EndCourt: XWCourtDay::Finish(World); return Ok();   // 结束临世
		case ECommandVerb::CourtNext: XWCourtDay::Next(World); return Ok();
		case ECommandVerb::CourtGoTo: XWCourtDay::GoTo(World, C.Id); return Ok();
		case ECommandVerb::CourtBegin: return XWCourtDay::Begin(World) ? Ok() : Fail(TEXT("CourtNotDue"), XWText::Str(TEXT("Command.CourtNotDue")));
		case ECommandVerb::RenameCity:   // 改城名：存进城本身，编年史、奏章、谕令单都按城读这个名字
		{
			FCity* City = World.GetCities().Find(C.City);
			if (!City) { return Fail(TEXT("NotOwnCity"), XWText::Str(TEXT("Command.RenameNotOwn"))); }
			UE_LOG(LogXWCore, Log, TEXT("[XW.World] turn %d: city %s renamed to %s"), World.GetCurrentTurn(), *City->Name, *C.Reason.TrimStartAndEnd());
			City->Name = C.Reason.TrimStartAndEnd();
			return Ok();
		}
		case ECommandVerb::HandleCase:   // 处理案：一并批准照呈册的建议，其余照这一种
			return ExecuteHandleCase(World, C, A);
		case ECommandVerb::AppointOffice: return FromAppointOffice(XWOffices::AppointOffice(World, CivOf(World, C), C.Target, C.Id));
		case ECommandVerb::IssueEdict: return XWEdicts::Execute(World, C);   // 下敕令
		case ECommandVerb::OpenScheme: return XWEdicts::OpenScheme(World, C) != INDEX_NONE ? Ok() : Fail(TEXT("NoScheme"), XWText::Str(TEXT("Command.NoScheme")));
		case ECommandVerb::CloseScheme: return XWEdicts::CloseScheme(World, CivOf(World, C), C.Slot) ? Ok() : Fail(TEXT("NoScheme"), XWText::Str(TEXT("Command.NoScheme")));
		case ECommandVerb::ArrangeMarriage:   // 赐婚：算政治联姻
			XWFamily::Wed(World, C.Target, C.People[0], true, TEXT("Arranged"));
			return Ok();
		case ECommandVerb::AnswerBargain:   // 答复条件：答应 → 付出或记下、照原指令执行（不再判听令）；不答应 → 按拒绝算
			return ExecuteAnswerBargain(World, C, A);
		case ECommandVerb::Delegate:
			return ExecuteDelegate(World, C, A);
		case ECommandVerb::ExecuteFallen: return FromFallen(XWCombat::ExecuteFallen(World, A, C.Target));
		case ECommandVerb::CaptureFallen: return FromCapture(XWCaptives::Capture(World, A, C.Target));
		case ECommandVerb::MarketBuy:  return C.Id.IsNone() ? XWMarket::Buy(World, A, C.Item, C.Slot == 1) : XWMarket::BuyLuxury(World, A, C.City, C.Id, FMath::RoundToInt(C.Amount), C.Slot == 1);
		case ECommandVerb::MarketConsign: return XWMarket::Consign(World, A, C.Item, C.City, C.bFlag);
		case ECommandVerb::MarketSell: return XWMarket::Sell(World, A, C.Item);
		case ECommandVerb::AuctionSubmit: return XWCommerce::Submit(World, A, static_cast<EAuctionPurse>(FMath::Clamp(C.Slot, 0, 1)), C.Item, C.Id, FMath::RoundToInt(C.Amount));
		case ECommandVerb::AuctionBid:    return XWCommerce::Bid(World, A, C.Slot, static_cast<EAuctionPurse>(FMath::Clamp(C.Tile, 0, 1)), C.Amount, C.Target);
		case ECommandVerb::Speak:      return XWDialogue::Speak(World, C);
		case ECommandVerb::Talk:   // 群聊工作台：「定下来」照这一种处理这卷案，再记进这一场
			return ExecuteTalk(World, C, A);
		case ECommandVerb::DialogueReply: return XWDialogue::Reply(World, C);
		case ECommandVerb::RescueFallen:  return FromFallen(XWCombat::RescueFallen(World, A, C.Target));
		case ECommandVerb::Improve:    return FromImprove(XWImprove::Start(A, C.Id, World));
		case ECommandVerb::TileAction:
		{
			EUnitAction Action;
			ParseUnitAction(C.Id, Action);
			return FromUnitAction(XWUnitAction::Perform(A, Action, World).Result);
		}
		case ECommandVerb::Explore:     return FromExplore(XWExploration::StartLeaf(World, A, C.Item));
		case ECommandVerb::ExploreSite:
			return ExecuteExploreSite(World, C, A);
		case ECommandVerb::Preach:     return FromPreach(XWMissionary::Start(World, A, C.City));
		case ECommandVerb::StopPreach:
			return XWMissionary::Interrupt(World, A, TEXT("SelfStopped")) ? Ok() : Fail(TEXT("NotPreaching"), XWText::Str(TEXT("Command.NotPreaching")));
		case ECommandVerb::Promote:    return FromPromote(XWSequence::Promote(World, A, C.City, C.Id, C.Items));
		case ECommandVerb::Equip:      return FromEquip(XWEquip::Equip(World, A, C.Item));
		case ECommandVerb::Unequip:    return FromEquip(XWEquip::Unequip(World, A, static_cast<EEquipSlot>(C.Slot)));
		case ECommandVerb::SlotSkill:  return FromSkillSlot(XWSkillSlots::Equip(World, A, C.Slot, C.Id));
		case ECommandVerb::UnslotSkill:
			return XWSkillSlots::Unequip(World, A, C.Slot) ? Ok() : FromSkillSlot(XWSkillSlots::CanUnequip(World, A, C.Slot));
		case ECommandVerb::FoundCity:
		{
			const FPerson* P = World.GetEntities().FindPerson(A);
			const FCityHandle City = XWCivBirth::FoundCityAt(World, P->TileIndex, P->Civilization, MakeCityName(World, P->Civilization), A);
			if (const FErrand* E = City.IsSet() ? XWErrands::FindActiveOf(World, A) : nullptr; E && E->Kind == FName(TEXT("FoundCity"))) { XWErrands::Finish(World, E->Id, true); }   // 城立起来当下就结掉建城差事（原来等下一次过年判，中间一年面板还写进行中）
			return City.IsSet() ? Ok() : Fail(TEXT("BadSite"), XWText::Str(TEXT("Command.BadSite2")));
		}
		default: return ExecuteCityVerb(World, C, A);
		}
	}

	FCommandResult Execute(FXWWorld& World, const FXWCommand& C)
	{
		return ExecutePersonVerb(World, C, ActorOf(C));
	}

	// --- JSON ---

	FString HandleText(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	template <typename THandle>
	FString HandleText(THandle H) { return HandleText(H.Index, H.Generation); }

	/** "下标.代数" → 句柄 */
	template <typename THandle>
	bool ParseHandleText(const FString& Text, THandle& Out)
	{
		FString A, B;
		if (!Text.Split(TEXT("."), &A, &B) || !A.IsNumeric() || !B.IsNumeric()) { return false; }
		Out = THandle(FCString::Atoi(*A), FCString::Atoi(*B));
		return true;
	}

}

/** 下面三个公开（`Commands.h`）：开发命令与 JSON 指令共用一套解析 */
	bool ParsePerson(const FXWWorld& World, const FString& Text, FPersonHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Name == Text) { Out = H; return true; }
		}
		return false;
	}

	bool ParseCity(const FXWWorld& World, const FString& Text, FCityHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && C->Name == Text) { Out = H; return true; }
		}
		return false;
	}

	bool ParseCiv(const FXWWorld& World, const FString& Text, FCivilizationHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(H);
			if (C && C->Name == Text) { Out = H; return true; }
		}
		return false;
	}

namespace
{
	TSharedRef<FJsonValue> TileValue(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		TArray<TSharedPtr<FJsonValue>> A;
		A.Add(MakeShared<FJsonValueNumber>(O.Col));
		A.Add(MakeShared<FJsonValueNumber>(O.Row));
		return MakeShared<FJsonValueArray>(A);
	}

	bool ParseTile(const FXWWorld& World, const TSharedPtr<FJsonValue>& V, int32& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!V.IsValid() || !V->TryGetArray(A) || A->Num() != 2) { return false; }
		Out = World.GetGrid().ToIndex(FHexOffset(static_cast<int32>((*A)[0]->AsNumber()), static_cast<int32>((*A)[1]->AsNumber())));
		return World.GetGrid().IsValidIndex(Out);
	}

	TSharedRef<FJsonObject> DealItemToJson(const FDealItem& D)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("Kind"), GetDealItemKindId(static_cast<EDealItemKind>(D.Kind)));
		if (D.Amount != 0.0f) { O->SetNumberField(TEXT("Amount"), D.Amount); }
		if (!D.Id.IsNone()) { O->SetStringField(TEXT("Id"), D.Id.ToString()); }
		if (D.Item.IsSet()) { O->SetStringField(TEXT("Item"), HandleText(D.Item)); }
		if (D.City.IsSet()) { O->SetStringField(TEXT("City"), HandleText(D.City)); }
		if (D.Stay.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (FPersonHandle P : D.Stay) { A.Add(MakeShared<FJsonValueString>(HandleText(P))); }
			O->SetArrayField(TEXT("Stay"), A);
		}
		return O;
	}

	bool DealItemFromJson(const FXWWorld& World, const FJsonObject& O, FDealItem& D, FString& Error)
	{
		EDealItemKind Kind = EDealItemKind::Num;
		if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindId, Kind)) { Error = TEXT("unknown deal item Kind"); return false; }
		D.Kind = static_cast<uint8>(Kind);
		double Amount = 0.0;
		O.TryGetNumberField(TEXT("Amount"), Amount);
		D.Amount = static_cast<float>(Amount);
		FString Text;
		if (O.TryGetStringField(TEXT("Id"), Text)) { D.Id = FName(*Text); }
		if (O.TryGetStringField(TEXT("Item"), Text) && !ParseHandleText(Text, D.Item)) { Error = TEXT("deal item Item must be index.generation"); return false; }
		if (O.TryGetStringField(TEXT("City"), Text) && !ParseCity(World, Text, D.City)) { Error = TEXT("unknown deal item city: ") + Text; return false; }
		const TArray<TSharedPtr<FJsonValue>>* Stay = nullptr;
		if (O.TryGetArrayField(TEXT("Stay"), Stay))
		{
			for (const TSharedPtr<FJsonValue>& V : *Stay)
			{
				FPersonHandle P;
				if (!ParsePerson(World, V->AsString(), P)) { Error = TEXT("unknown deal item person: ") + V->AsString(); return false; }
				D.Stay.Add(P);
			}
		}
		return true;
	}

	FString Serialize(const TSharedRef<FJsonObject>& O)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(O, Writer);
		return Out;
	}
}

namespace
{
	struct FCommandGate { FCommandGateCheck Check = nullptr; FCommandGatePaid Paid = nullptr; };
	TArray<FCommandGate>& Gates() { static TArray<FCommandGate> List; return List; }
}

void AddGate(FCommandGateCheck Check, FCommandGatePaid Paid)
{
	Gates().Add({ Check, Paid });
}

FCommandResult Check(const FXWWorld& World, const FXWCommand& Command)
{
	if (Command.Verb >= ECommandVerb::Num) { return Fail(TEXT("BadVerb"), XWText::Str(TEXT("Command.BadVerb"))); }
	// 玩家不指挥任何一场仗（世界构造第十二节 5）——个人攻击、空过、城出手、城空过只有规则兜底和场景下
	if (Command.Source == ECommandSource::Player && (Command.Verb == ECommandVerb::Attack || Command.Verb == ECommandVerb::Pass
		|| Command.Verb == ECommandVerb::CityAttack || Command.Verb == ECommandVerb::CityPass))
	{
		return Fail(TEXT("AutoBattle"), XWText::Str(TEXT("Command.AutoBattle")));
	}
	const FCommandResult Permission = CheckPermission(World, Command);
	if (!Permission.bOk) { return Permission; }
	FCommandResult Result = CheckVerb(World, Command);
	if (!Result.bOk) { return Result; }
	for (const FCommandGate& G : Gates())   // 登记的关卡（只记账）
	{
		FCommandResult Blocked;
		if (G.Check && !G.Check(World, Command, Blocked)) { Blocked.bOk = false; return Blocked; }
	}
	return Result;
}

namespace
{
	/** 听令：王给本国的人下大事，判他听不听；不听就把 Result 改成没下成（讨价还价、拖延、拒绝） */
	void JudgeObedience(FXWWorld& World, const FXWCommand& Command, FCommandResult& Result)
	{
		if (Result.bOk && XWObedience::IsJudged(World, Command))   // 听令：王给本国的人下大事，他听不听（别国的王派人也判）
		{
			const FPersonHandle Actor = Command.Actor.IsSet() ? Command.Actor : Command.Issuer;
			const FEdictDef* EdictDef = Command.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(Command.Id) : nullptr;
			const FPersonHandle Harmed = EdictDef && EdictDef->bHarms ? Command.Target : FPersonHandle();   // 对对象是坏事的敕令：承办人在乎那个人就更不肯
			// 不肯同队：派去探索的队里有互相仇恨、情敌的两人，危险度加一截；本来肯去、只因为这个才不肯的，理由写「不和他一起去」
			const bool bExplore = Command.Verb == ECommandVerb::ExploreSite || (EdictDef && EdictDef->Id == TEXT("Explore"));
			const float Feud = bExplore ? XWExploration::GetFeudDanger(World, Actor, Command.People) : 0.0f;
			const float BaseDanger = EdictDef ? XWEdicts::GetDanger(Command.Id) : XWObedience::GetDanger(Command.Verb);
			FObedienceVerdict Verdict = XWObedience::Judge(World, Actor, Command.Verb, EdictDef || Feud > 0.0f ? FMath::Max(0.0f, BaseDanger) + Feud : -1.0f, Harmed);   // 敕令的危险度读敕令表
			if (IsGrantedSolo(World, Command)) { Verdict.Answer = EObedience::Obey; }   // 神授的人：玩家直接操控，不判听令
			else if (EdictDef && EdictDef->Class == EEdictClass::Dispatch && !EdictDef->bSecret && EdictDef->Settle == EEdictSettle::Instant && BaseDanger <= 0.0f && Verdict.Answer != EObedience::Refuse)
			{
				Verdict.Answer = EObedience::Obey;   // 日常的派遣（修改良、派去格上工作、驻守、改令：公开、立刻、危险度 0）照办，只有恨到抗旨的不办
			}
			if (Feud > 0.0f && Verdict.Answer != EObedience::Obey && XWObedience::Judge(World, Actor, Command.Verb, FMath::Max(0.0f, BaseDanger), Harmed).Answer == EObedience::Obey)
			{
				Verdict.Reason = TEXT("Feud");
				const FPerson* Who = World.GetEntities().FindPerson(Actor);
				Verdict.Text = XWText::Fmt(Verdict.Answer == EObedience::Refuse ? TEXT("Obedience.Refuse") : TEXT("Obedience.Delay"), TEXT("Name"), FText::FromString(Who ? Who->Name : FString()), TEXT("Reason"), XWText::Get(TEXT("Obedience.Reason.Feud")));
			}
			TArray<FBargainTerm> Terms;
			FString BargainText;
			const bool bRuleKing = Command.Source != ECommandSource::Player || Command.Delegate.IsSet();   // 别国的王：讨价还价当场由规则兜底答；机构经手的（犹格之国也一样）由主事以王的授权照同一条规则答，条件由国库出
			if (Verdict.Answer == EObedience::Bargain && bRuleKing && Command.Delegate.IsSet()) { XWDiag::Count(TEXT("Duty"), FName(*(Command.Id.ToString() + TEXT(".BargainByHead"))), 0); }
			if (Verdict.Answer == EObedience::Bargain && bRuleKing && XWObedience::MakeBargain(World, Actor, Verdict, Terms, BargainText))
			{
				if (XWObedience::AnswerByRule(World, Actor, Command, Terms)) { XWObedience::ApplyTerms(World, Actor, Terms); }
				else
				{
					FObedienceVerdict Refused = Verdict;
					Refused.Answer = EObedience::Refuse;
					XWObedience::NoteDisobeyed(World, Actor, Refused);
					Result.bOk = false;
					Result.Code = TEXT("BargainRefused");
					Result.Text = BargainText;
				}
			}
			else if (Verdict.Answer == EObedience::Bargain && XWObedience::MakeBargain(World, Actor, Verdict, Terms, BargainText))   // 讨价还价：开条件，等「答复条件」
			{
				FPendingBargain& B = World.PendingBargains.Add(Actor);
				B.Turn = World.GetCurrentTurn();
				B.Command = ToJson(World, Command);
				B.Terms = MoveTemp(Terms);
				B.Text = BargainText;
				Result.bOk = false;
				Result.Code = TEXT("Bargain");
				Result.Text = BargainText;
			}
			else if (Verdict.Answer != EObedience::Obey)   // 条件开不出来（国库不够、没有同伴可带）也按拖延
			{
				XWObedience::NoteDisobeyed(World, Actor, Verdict);
				Result.bOk = false;
				Result.Code = Verdict.Answer == EObedience::Refuse ? TEXT("Refused") : TEXT("Delayed");
				Result.Text = Verdict.Text;
			}
		}
	}

	/** 记进指令日志（派遣挑的做法在这里落到差事上） */
	void LogCommand(FXWWorld& World, const FXWCommand& Command, const FCommandResult& Result)
	{
		FCommandLogEntry Entry;
		Entry.Turn = World.GetCurrentTurn();
		Entry.Seq = World.NextCommandSeq++;
		Entry.Issuer = Command.Issuer;
		const FPerson* Issuer = World.GetEntities().FindPerson(Command.Issuer);
		Entry.IssuerName = Issuer ? Issuer->Name : FString();
		Entry.Role = Command.Verb < ECommandVerb::Num ? GetCommandVerbRole(Command.Verb) : ECommandRole::Person;
		Entry.Source = Command.Source;
		if (Result.bOk && Command.Verb == ECommandVerb::IssueEdict && !Command.Method.IsNone() && Command.Actor.IsSet())   // 派遣挑的做法：差事开起来了就用它走第一段
		{
			if (const FErrand* E = XWErrands::FindActiveOf(World, Command.Actor); E && XWErrands::NeedsMethod(World, E->Id)) { XWErrands::SetMethod(World, E->Id, Command.Method); }
		}
		Entry.Verb = Command.Verb;
		Entry.Command = ToJson(World, Command);
		Entry.Reason = Command.Reason;
		Entry.Result = Result;
		World.CommandLog.Add(MoveTemp(Entry));
	}

	/** 玩家这边下成的令：盖掉原来的「前往」「待命」与托管，交战里 AI 的人接着推 */
	void AfterPlayerCommand(FXWWorld& World, const FXWCommand& Command, const FCommandResult& Result)
	{
		// 玩家（犹格文明）这边下的令（玩家、开发命令、场景）成功了：交战里 AI 的人接着推。规则、大模型下的令不推（它们本来就在推的那一圈里）
		if (Result.bOk && Command.Source != ECommandSource::Rule && Command.Source != ECommandSource::Model)
		{
			if (Command.Amends != INDEX_NONE)   // 修改后批准：吾神开着的那场群聊正议着这一卷，就算这一场定下来了（采纳了谁的办法写回、神谕「议事会上裁决」），同裁决
			{
				const FMemorial* M = XWMemorials::Find(World, Command.Amends);
				const FDialogue* D = M ? XWDialogue::FindOpenOf(World, Command.Issuer) : nullptr;
				if (D && D->Case != INDEX_NONE && D->Case == M->Case) { XWDialogue::MarkDecided(World, D->Id, FName(TEXT("Act.Amend"))); }
			}
			// 给这个人下了别的个人指令：原来的「前往」「待命」作废（新命令盖旧命令）
			if (GetCommandVerbRole(Command.Verb) == ECommandRole::Person && Command.Verb != ECommandVerb::Gift)   // 送礼不打断他手上的事
			{
				if (FPerson* Actor = World.GetEntities().FindPerson(Command.Actor.IsSet() ? Command.Actor : Command.Issuer))
				{
					if (Command.Verb != ECommandVerb::GoTo) { Actor->MoveGoal = INDEX_NONE; }
					if (Command.Verb != ECommandVerb::Standby) { Actor->bStandby = false; }
					// 玩家的人下了别的个人指令：托管解除。AI 的人的工作不在这里动
					if (Command.Verb != ECommandVerb::Delegate && Actor->Civilization.IsSet() && World.IsPlayerControlled(Actor->Civilization)) { World.Errands.Walks.Remove(Command.Actor.IsSet() ? Command.Actor : Command.Issuer); }
				}
				if (Command.Verb == ECommandVerb::Delegate && !Command.Id.IsNone()) { XWRules::RunDelegatedNow(World, Command.Actor.IsSet() ? Command.Actor : Command.Issuer); }   // 托管了就立刻做这一回合的那一段
			}
			const FPerson* After = World.GetEntities().FindPerson(Command.Issuer);
			if (After && After->Civilization.IsSet() && World.IsPlayerControlled(After->Civilization)) { XWRules::ContinueBattles(World); }
		}
	}
}

FCommandResult Issue(FXWWorld& World, const FXWCommand& Command)
{
	// 令执行完集市清单（缓存）可能变了：在集市买只作废挂着那件的城与买家本国的首都，出价什么都不动，别的令全部作废（性能：不然每买一件就全国重算）
	struct FListedStale
	{
		bool bAll = true;
		FCityHandle Cities[2];
		~FListedStale()
		{
			if (bAll || Cities[0].IsSet() || Cities[1].IsSet()) { XWTastes::InvalidateNeedCache(); XWModifiers::InvalidateGetCache(); }   // 谁需要什么、加成跟着买卖、穿戴变（出价不变）
			if (bAll) { XWMarket::InvalidateListedCache(); return; }
			for (FCityHandle C : Cities) { if (C.IsSet()) { XWMarket::InvalidateListedCacheOf(C); } }
		}
	} ListedStale;
	if (Command.Verb == ECommandVerb::AuctionBid) { ListedStale.bAll = false; }
	else if (Command.Verb == ECommandVerb::MarketBuy)
	{
		ListedStale.bAll = false;
		ListedStale.Cities[0] = Command.Item.IsSet() ? XWMarket::GetListingCity(World, Command.Item) : Command.City;
		const FPerson* Buyer = World.GetEntities().FindPerson(Command.Issuer);
		ListedStale.Cities[1] = Buyer && Buyer->Civilization.IsSet() ? World.GetCities().GetCapitalOf(Buyer->Civilization) : FCityHandle();
	}
	FCommandResult Result = Check(World, Command);
	JudgeObedience(World, Command, Result);
	if (Result.bOk) { Result = Execute(World, Command); }
	if (Result.bOk) { for (const FCommandGate& G : Gates()) { if (G.Paid) { G.Paid(World, Command); } } }   // 关卡记账
	LogCommand(World, Command, Result);

	AfterPlayerCommand(World, Command, Result);
	return Result;
}

bool IsGrantedSolo(const FXWWorld& World, const FXWCommand& Command)
{
	if (Command.Verb != ECommandVerb::IssueEdict || Command.Source != ECommandSource::Player) { return false; }
	const FEdictDef* Def = XWEdicts::Find(Command.Id);
	return Def && Def->bSolo && IsGranted(World, Command.Actor);
}

bool IsGranted(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && P->bGranted && !World.bRulesRunPlayerCiv && P->Civilization.IsSet() && World.IsPlayerControlled(P->Civilization);
}

namespace
{
}

FString ToJson(const FXWWorld& World, const FXWCommand& C)
{
	return Serialize(ToJsonObject(World, C));
}

TSharedRef<FJsonObject> ToJsonObject(const FXWWorld& World, const FXWCommand& C)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("Verb"), GetCommandVerbId(C.Verb));
	O->SetStringField(TEXT("Issuer"), HandleText(C.Issuer));
	if (C.Actor.IsSet()) { O->SetStringField(TEXT("Actor"), HandleText(C.Actor)); }
	O->SetStringField(TEXT("Source"), GetCommandSourceId(C.Source));
	if (World.GetGrid().IsValidIndex(C.Tile)) { O->SetField(TEXT("Tile"), TileValue(World, C.Tile)); }
	if (C.Tiles.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (int32 T : C.Tiles) { A.Add(World.GetGrid().IsValidIndex(T) ? TileValue(World, T) : MakeShared<FJsonValueNull>()); }   // 没有目标格（寻访邻国）写 null，和 People 一一对得上
		O->SetArrayField(TEXT("Tiles"), A);
	}
	if (C.Target.IsSet()) { O->SetStringField(TEXT("Target"), HandleText(C.Target)); }
	if (C.People.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FPersonHandle P : C.People) { A.Add(MakeShared<FJsonValueString>(HandleText(P))); }
		O->SetArrayField(TEXT("People"), A);
	}
	if (C.City.IsSet()) { O->SetStringField(TEXT("City"), HandleText(C.City)); }
	if (C.TargetCity.IsSet()) { O->SetStringField(TEXT("TargetCity"), HandleText(C.TargetCity)); }
	if (C.TargetCiv.IsSet()) { O->SetStringField(TEXT("TargetCiv"), HandleText(C.TargetCiv)); }
	if (C.Item.IsSet()) { O->SetStringField(TEXT("Item"), HandleText(C.Item)); }
	if (C.Items.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FItemHandle I : C.Items) { A.Add(MakeShared<FJsonValueString>(HandleText(I))); }
		O->SetArrayField(TEXT("Items"), A);
	}
	if (!C.Id.IsNone()) { O->SetStringField(TEXT("Id"), C.Id.ToString()); }
	if (C.Ids.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FName N : C.Ids) { A.Add(MakeShared<FJsonValueString>(N.ToString())); }
		O->SetArrayField(TEXT("Ids"), A);
	}
	if (C.Slot != INDEX_NONE) { O->SetNumberField(TEXT("Slot"), C.Slot); }
	if (C.Amount != 0.0f) { O->SetNumberField(TEXT("Amount"), C.Amount); }
	if (C.bFlag) { O->SetBoolField(TEXT("Flag"), true); }
	for (const TPair<const TCHAR*, const TArray<FDealItem>*>& Side : { TPair<const TCHAR*, const TArray<FDealItem>*>(TEXT("Gives"), &C.Gives), TPair<const TCHAR*, const TArray<FDealItem>*>(TEXT("Wants"), &C.Wants) })
	{
		if (Side.Value->Num() == 0) { continue; }
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FDealItem& D : *Side.Value) { A.Add(MakeShared<FJsonValueObject>(DealItemToJson(D))); }
		O->SetArrayField(Side.Key, A);
	}
	if (C.Review != 0) { O->SetNumberField(TEXT("Review"), C.Review); }
	if (C.Promises.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FPersonHandle P : C.Promises) { A.Add(MakeShared<FJsonValueString>(HandleText(P))); }
		O->SetArrayField(TEXT("Promises"), A);
	}
	if (C.Scheme != INDEX_NONE) { O->SetNumberField(TEXT("Scheme"), C.Scheme); }
	if (C.Case != INDEX_NONE) { O->SetNumberField(TEXT("Case"), C.Case); }
	if (C.Amends != INDEX_NONE) { O->SetNumberField(TEXT("Amends"), C.Amends); }
	if (C.Quote != INDEX_NONE) { O->SetNumberField(TEXT("Quote"), C.Quote); }
	if (C.Doc != INDEX_NONE) { O->SetNumberField(TEXT("Doc"), C.Doc); }
	if (!C.Method.IsNone()) { O->SetStringField(TEXT("Method"), C.Method.ToString()); }
	if (C.Delegate.IsSet()) { O->SetStringField(TEXT("Delegate"), HandleText(C.Delegate)); }
	if (C.bRescripted) { O->SetBoolField(TEXT("Rescripted"), true); }
	if (!C.Reason.IsEmpty()) { O->SetStringField(TEXT("Reason"), C.Reason); }
	return O;
}

bool FromJson(const FXWWorld& World, const FString& Json, FXWCommand& Out, FString& OutError)
{
	TSharedPtr<FJsonObject> O;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, O) || !O.IsValid()) { OutError = TEXT("not valid JSON"); return false; }

	Out = FXWCommand();
	FString Text;
	if (!O->TryGetStringField(TEXT("Verb"), Text) || !XWData::FindEnumByName(Text, &GetCommandVerbId, Out.Verb)) { OutError = TEXT("unknown Verb: ") + Text; return false; }
	if (!O->TryGetStringField(TEXT("Issuer"), Text) || !ParsePerson(World, Text, Out.Issuer)) { OutError = TEXT("unknown Issuer: ") + Text; return false; }
	if (O->TryGetStringField(TEXT("Actor"), Text) && !ParsePerson(World, Text, Out.Actor)) { OutError = TEXT("unknown Actor: ") + Text; return false; }
	if (O->TryGetStringField(TEXT("Source"), Text) && !XWData::FindEnumByName(Text, &GetCommandSourceId, Out.Source)) { OutError = TEXT("unknown Source: ") + Text; return false; }
	if (O->HasField(TEXT("Tile")) && !ParseTile(World, O->TryGetField(TEXT("Tile")), Out.Tile)) { OutError = TEXT("Tile must be [col, row]"); return false; }
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (O->TryGetArrayField(TEXT("Tiles"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			int32 T = INDEX_NONE;
			if (V.IsValid() && V->IsNull()) { Out.Tiles.Add(INDEX_NONE); continue; }   // 没有目标格
			if (!ParseTile(World, V, T)) { OutError = TEXT("each Tiles item must be [col, row] or null"); return false; }
			Out.Tiles.Add(T);
		}
	}
	if (O->TryGetStringField(TEXT("Target"), Text) && !ParsePerson(World, Text, Out.Target)) { OutError = TEXT("unknown Target: ") + Text; return false; }
	if (O->TryGetArrayField(TEXT("People"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FPersonHandle P;
			if (!ParsePerson(World, V->AsString(), P)) { OutError = TEXT("unknown person in People: ") + V->AsString(); return false; }
			Out.People.Add(P);
		}
	}
	if (O->TryGetStringField(TEXT("City"), Text) && !ParseCity(World, Text, Out.City)) { OutError = TEXT("unknown City: ") + Text; return false; }
	if (O->TryGetStringField(TEXT("TargetCity"), Text) && !ParseCity(World, Text, Out.TargetCity)) { OutError = TEXT("unknown TargetCity: ") + Text; return false; }
	if (O->TryGetStringField(TEXT("TargetCiv"), Text) && !ParseCiv(World, Text, Out.TargetCiv)) { OutError = TEXT("unknown TargetCiv: ") + Text; return false; }
	if (O->TryGetStringField(TEXT("Item"), Text) && !ParseHandleText(Text, Out.Item)) { OutError = TEXT("Item must be index.generation"); return false; }
	if (O->TryGetArrayField(TEXT("Items"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FItemHandle I;
			if (!ParseHandleText(V->AsString(), I)) { OutError = TEXT("each Items item must be index.generation"); return false; }
			Out.Items.Add(I);
		}
	}
	if (O->TryGetStringField(TEXT("Id"), Text)) { Out.Id = FName(*Text); }
	if (O->TryGetArrayField(TEXT("Ids"), A)) { for (const TSharedPtr<FJsonValue>& V : *A) { Out.Ids.Add(FName(*V->AsString())); } }
	double Number = 0.0;
	if (O->TryGetNumberField(TEXT("Slot"), Number)) { Out.Slot = static_cast<int32>(Number); }
	if (O->TryGetNumberField(TEXT("Amount"), Number)) { Out.Amount = static_cast<float>(Number); }
	O->TryGetBoolField(TEXT("Flag"), Out.bFlag);
	for (const TPair<const TCHAR*, TArray<FDealItem>*>& Side : { TPair<const TCHAR*, TArray<FDealItem>*>(TEXT("Gives"), &Out.Gives), TPair<const TCHAR*, TArray<FDealItem>*>(TEXT("Wants"), &Out.Wants) })
	{
		if (!O->TryGetArrayField(Side.Key, A)) { continue; }
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FDealItem D;
			if (!V->AsObject().IsValid() || !DealItemFromJson(World, *V->AsObject(), D, OutError)) { if (OutError.IsEmpty()) { OutError = TEXT("deal item must be an object"); } return false; }
			Side.Value->Add(MoveTemp(D));
		}
	}
	if (O->TryGetNumberField(TEXT("Review"), Number)) { Out.Review = static_cast<uint8>(FMath::Clamp(static_cast<int32>(Number), 0, 2)); }
	if (O->TryGetArrayField(TEXT("Promises"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FPersonHandle P;
			if (!ParsePerson(World, V->AsString(), P)) { OutError = TEXT("unknown person in Promises: ") + V->AsString(); return false; }
			Out.Promises.Add(P);
		}
	}
	if (O->TryGetNumberField(TEXT("Scheme"), Number)) { Out.Scheme = static_cast<int32>(Number); }
	if (O->TryGetNumberField(TEXT("Case"), Number)) { Out.Case = static_cast<int32>(Number); }
	if (O->TryGetNumberField(TEXT("Amends"), Number)) { Out.Amends = static_cast<int32>(Number); }
	if (O->TryGetNumberField(TEXT("Quote"), Number)) { Out.Quote = static_cast<int32>(Number); }
	if (O->TryGetNumberField(TEXT("Doc"), Number)) { Out.Doc = static_cast<int32>(Number); }
	if (O->TryGetStringField(TEXT("Method"), Text)) { Out.Method = FName(*Text); }
	if (O->TryGetStringField(TEXT("Delegate"), Text) && !ParsePerson(World, Text, Out.Delegate)) { OutError = TEXT("unknown person in Delegate: ") + Text; return false; }
	O->TryGetBoolField(TEXT("Rescripted"), Out.bRescripted);
	O->TryGetStringField(TEXT("Reason"), Out.Reason);
	return true;
}

FString LogEntryToJson(const FCommandLogEntry& E)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("Turn"), E.Turn);
	O->SetNumberField(TEXT("Seq"), E.Seq);
	O->SetStringField(TEXT("Issuer"), HandleText(E.Issuer));
	O->SetStringField(TEXT("IssuerName"), E.IssuerName);
	O->SetStringField(TEXT("Role"), GetCommandRoleId(E.Role));
	O->SetStringField(TEXT("Source"), GetCommandSourceId(E.Source));
	O->SetStringField(TEXT("Verb"), GetCommandVerbId(E.Verb));
	TSharedPtr<FJsonObject> Command;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(E.Command);
	if (FJsonSerializer::Deserialize(Reader, Command) && Command.IsValid()) { O->SetObjectField(TEXT("Command"), Command); }
	O->SetBoolField(TEXT("Ok"), E.Result.bOk);
	O->SetStringField(TEXT("Code"), E.Result.Code);
	O->SetStringField(TEXT("Text"), E.Result.Text);
	return Serialize(O);
}

} // namespace XWCommand
