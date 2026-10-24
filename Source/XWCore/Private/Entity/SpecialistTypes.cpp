// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SpecialistTypes.h"

#include "Entity/DistrictTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Core/XWText.h"

namespace XWSpecialist
{

FYields GetYieldPerSpecialist(EDistrictType District)
{
	// 每位专家的产出在区域表 `Districts.csv` 的 `SpecialistYields` 列（L2a-5a，原写死在这里；数照搬文明6 的量级）；空 = 这种区域不收专家
	return XWDistrict::GetSpecialistYields(District);
}

const TCHAR* GetSpecialistName(EDistrictType District)
{
	// ⭐ 名字照文明6 的默认叫法（用户 2026-09-04：「专家名一般可以用默认的」）
	switch (District)
	{
	case EDistrictType::Campus:         return XWText::Ptr(TEXT("Enum.Specialist.Campus"));
	case EDistrictType::HolySite:       return XWText::Ptr(TEXT("Enum.Specialist.HolySite"));
	case EDistrictType::Encampment:     return XWText::Ptr(TEXT("Enum.Specialist.Encampment"));
	case EDistrictType::Commercial:     return XWText::Ptr(TEXT("Enum.Specialist.Commercial"));
	case EDistrictType::Harbor:         return XWText::Ptr(TEXT("Enum.Specialist.Harbor"));
	case EDistrictType::Workshop:       return XWText::Ptr(TEXT("Enum.Specialist.Workshop"));
	case EDistrictType::Arena:          return XWText::Ptr(TEXT("Enum.Specialist.Arena"));
	case EDistrictType::BardPlaza:      return XWText::Ptr(TEXT("Enum.Specialist.BardPlaza"));
	case EDistrictType::EnvoyQuarter:   return XWText::Ptr(TEXT("Enum.Specialist.EnvoyQuarter"));
	case EDistrictType::CityCenter:     return XWText::Ptr(TEXT("Enum.Specialist.CityCenter"));
	case EDistrictType::Preserve:       return XWText::Ptr(TEXT("Enum.Specialist.Preserve"));

	default:                            return XWText::Ptr(TEXT("Enum.Specialist.Default"));
	}
}

bool AcceptsSpecialists(EDistrictType District)
{
	// ⚠️ 判据就是「有没有产出」—— ⭐ 两者必须同源，
	//    否则会出现"能派人上岗但什么都不给"或者反过来，
	//    而那两种错都**不报错**。
	return !GetYieldPerSpecialist(District).IsZero();
}

FYields GetCityYields(const FDistrictRegistry& Districts, FCityHandle City,
	const FSpecialistParams& Params)
{
	// ⚠️⚠️ **补债**（M6.3-2a）：专家岗从 M3.3 就在，
	//    但在这之前产出结算里**一次都没出现过它** ——
	//    ⭐ 上岗是纯亏：占着一个人，什么都不给，而且不报错。
	FYields Total;

	TArray<FDistrictHandle> Handles;
	Districts.GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (!District || District->Specialists.Num() == 0) { continue; }

		const FYields Each = GetYieldPerSpecialist(District->Type);

		// ⚠️ 在岗人数不能超过槽位 —— 槽位会因为拆楼而缩水，
		//    ⭐ 按**较小值**算，别让拆了楼的城继续吃满产出。
		const int32 Working =
			FMath::Min(District->Specialists.Num(), Districts.GetSpecialistSlots(Handle));

		for (int32 Index = 0; Index < Working; ++Index)
		{
			Total += Each;

			// ⭐ 本作独有：每个专家额外给信仰 —— 顶替伟人点数的位置（用户定）
			Total.Add(EYieldType::Faith, Params.FaithPerSpecialist);
		}
	}

	return Total;
}

} // namespace XWSpecialist
