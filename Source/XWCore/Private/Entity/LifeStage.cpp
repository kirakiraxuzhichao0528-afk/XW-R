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

int32 GetRomanceAge()
{
	return FMath::Max(GetAdultAge(), XWParams::Get<FLifeStageParams>().RomanceAge);
}

bool IsRomanceAge(const FPerson& Person)
{
	return !Person.IsMonster() && Person.Age >= GetRomanceAge();
}

} // namespace XWLifeStage
