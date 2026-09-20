// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SpecialistTypes.h"

#include "Entity/DistrictTypes.h"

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
	case ED::TheaterSquare:  Out.Set(EY::Culture, 2.0f); break;              // 艺术家（广播中心 → 3）
	case ED::CommercialHub:  Out.Set(EY::Gold, 4.0f); break;                 // 商人
	case ED::IndustrialZone: Out.Set(EY::Production, 2.0f); break;           // 工程师（电厂 → 3）

	case ED::Harbor:                                                         // 船长（海港 → 食物 2）
		Out.Set(EY::Food, 1.0f);
		Out.Set(EY::Gold, 2.0f);
		break;

	case ED::Encampment:                                                     // 指挥官（军事学院 → 生产力 2）
		Out.Set(EY::Production, 1.0f);
		Out.Set(EY::Gold, 2.0f);
		break;

	// ⭐⭐ **神性回廊 —— 本作独有，文明6 没有对应物**（2026-09-04 用户核对）。
	//
	//   ⚠️ 数值是**按文明6 的惯例推的**（专家给 +2 该区主产出），不是抄的。
	//   ⭐ 而这 2 点神性**不是凭空生成的** —— 它从对应的神身上扣（M6.3-2c）。
	//      区域的定位本来就写着：「信仰（人→神）→ 神性回廊 → 神性（神→人）」，
	//      ⭐ 它是**一台转换装置，不是产出装置**。
	case ED::DivineCloister: Out.Set(EY::Divinity, 2.0f); break;             // 承神者

	default: break;   // ⚠️ 其余区域不收专家
	}

	return Out;
}

const TCHAR* GetSpecialistName(EDistrictType District)
{
	// ⭐ 名字照文明6 的默认叫法（用户 2026-09-04：「专家名一般可以用默认的」）
	switch (District)
	{
	case EDistrictType::Campus:         return TEXT("科学家");
	case EDistrictType::HolySite:       return TEXT("祭司");
	case EDistrictType::TheaterSquare:  return TEXT("艺术家");
	case EDistrictType::CommercialHub:  return TEXT("商人");
	case EDistrictType::Harbor:         return TEXT("船长");
	case EDistrictType::IndustrialZone: return TEXT("工程师");
	case EDistrictType::Encampment:     return TEXT("指挥官");

	// ⭐ 只有这个没有文明6 对应物 —— 名字是新取的，呼应「承载神性」
	case EDistrictType::DivineCloister: return TEXT("承神者");

	default:                            return TEXT("（不收专家）");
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
