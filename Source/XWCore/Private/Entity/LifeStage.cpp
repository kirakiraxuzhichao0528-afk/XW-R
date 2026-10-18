// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/LifeStage.h"

#include "Core/XWParams.h"
#include "Entity/PersonTypes.h"

namespace XWLifeStage
{

int32 GetAdultAge()
{
	return XWParams::Get<FLifeStageParams>().AdultAge;
}

bool IsAdult(const FPerson& Person)
{
	return Person.IsMonster() || Person.Age >= GetAdultAge();
}

} // namespace XWLifeStage
