// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SpecialistTypes.h"

#include "Entity/DistrictTypes.h"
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

	case ED::Encampment:                                                     // 指挥官（军事学院 → 生产力 2）
		Out.Set(EY::Production, 1.0f);
		Out.Set(EY::Gold, 2.0f);
		break;

	// ⚠️ 2026-09-26：剧院广场 / 商业中心 / 工业区 / 港口 / 神性回廊（承神者）随区域清场删除。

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

} // namespace XWSpecialist
