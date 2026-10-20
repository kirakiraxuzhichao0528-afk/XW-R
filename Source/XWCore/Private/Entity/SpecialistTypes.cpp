// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SpecialistTypes.h"

#include "Entity/DistrictTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Core/XWText.h"

namespace XWSpecialist
{

FYields GetYieldPerSpecialist(EDistrictType District)
{
	using ED = EDistrictType;
	using EY = EYieldType;

	FYields Out;

	// ⭐⭐ **真文明6 的专家产出**（已核实，非记忆）。
	//    ⚠️ 括号里是 GS 区域建满后的升级值 —— ⏳ 那一层我们还没做，先用基础值。
	switch (District)
	{
	case ED::Campus:         Out.Set(EY::Science, 2.0f); break;              // 科学家（研究实验室 → 3）
	case ED::HolySite:       Out.Set(EY::Faith, 2.0f); break;                // 祭司（三级信仰建筑 → 3）

	case ED::Encampment:                                                     // 教官（4d 起改名；原指挥官）
		Out.Set(EY::Production, 1.0f);
		Out.Set(EY::Gold, 2.0f);
		break;

	case ED::Commercial:     Out.Set(EY::Gold, 2.0f); break;                 // 商人（3d-6，占位）
	case ED::Harbor:         Out.Set(EY::Food, 2.0f); break;                 // 水手（3d-6，占位）
	case ED::Workshop:       Out.Set(EY::Production, 2.0f); break;           // 工匠（4d，占位）

	// ⚠️ 2026-09-26：剧院广场 / 工业区 / 神性回廊（承神者）随区域清场删除。

	default: break;   // ⚠️ 其余区域不收专家
	}

	return Out;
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
