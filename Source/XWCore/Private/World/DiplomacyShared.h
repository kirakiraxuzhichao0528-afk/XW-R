// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 外交的三份 .cpp 共用的几个函数：Diplomacy.cpp（关系、宣战议和、使节、协议与提议的存法、关系值、情报、边界）、
// DiplomacyDeals.cpp（交易：提议、答复、交割、估价与还价）、DiplomacyAcquaintance.cpp（认识与听闻）。

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "World/Diplomacy.h"

class FXWWorld;

namespace XWDiplomacy
{
namespace Shared
{
	/** 记一条协议（同种的旧协议换掉）；定义在 Diplomacy.cpp */
	void AddAgreement(FXWWorld& World, FCivilizationHandle Giver, const FDealAgreement& Ag);

	/** 撤下 Proposer 对 Target 还挂着的那份提议（文书取消钉住）；定义在 Diplomacy.cpp */
	void DropOffer(FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target);

	/** 提议写成一份钉住的文书（每一项一条事实）；定义在 Diplomacy.cpp */
	void WriteOfferDoc(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand);

	/** 有没有王——有就能下外交指令，人在哪、倒没倒下都行；定义在 Diplomacy.cpp */
	EDiploOrderResult CheckKing(const FXWWorld& World, FCivilizationHandle Civ);

	/** 每回合（结算开头）：还不认识的那几对查一遍，认识了记身份「认识」、发世界事件；年头再算听闻；定义在 DiplomacyAcquaintance.cpp */
	void TickAcquaintance(FXWWorld& World, const TArray<FCivilizationHandle>& Civs);
}
}
