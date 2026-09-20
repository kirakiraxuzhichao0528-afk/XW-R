// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 3 —— 温度
 *
 * 纬度基础温度 − 海拔递减。
 * 纬度曲线用指数控制形状：指数 >1 时中纬度保持温和、寒冷集中在两极，更像地球。
 *
 * 【产出】Context.Temperature（[0,1]，1 = 最热）
 */
class XWCORE_API FTemperaturePass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("03_Temperature"); }
	virtual int32 GetPassIndex() const override { return 3; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 4 —— 风带
 *
 * 照搬地球的三环流圈：
 *   低纬 (0~33°)   信风带     —— 东风，吹向**西**
 *   中纬 (33~66°)  西风带     —— 西风，吹向**东**
 *   高纬 (66~90°)  极地东风   —— 东风，吹向**西**
 *
 * 【为什么风向这么重要】
 *   风向决定了雨影长在山的哪一侧。同一条南北走向的山脉，
 *   在信风带里西侧干、在西风带里东侧干。
 *   **地球上主要沙漠的位置，本质上就是由这三个带决定的。**
 *
 * 只做纬向（东西）风。现实中造成雨影的主力也是纬向风
 * （安第斯山之于阿塔卡马、落基山之于大盆地）。
 *
 * 【产出】Context.WindZonal（正 = 吹向东，负 = 吹向西，绝对值为风力）
 */
class XWCORE_API FWindPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("04_Wind"); }
	virtual int32 GetPassIndex() const override { return 4; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 5 —— 降水  ★ 整条管线里最关键的一步
 *
 * 湿度输送模型：空气沿风向前进，一路蒸发、一路降雨。
 *
 *   ① 经过水面 → 蒸发补充湿度（水越暖蒸发越多）
 *   ② 经过陆地 → 降下基础雨
 *   ③ **爬坡时被迫大量降雨**  ← 雨影的成因
 *   ④ 空气变冷时持水量下降，多余的水凝结成雨
 *
 * 【雨影】空气爬山时把水都下光了，翻过山脊后已经干透，
 *   于是背风坡成为沙漠。**现实中的大沙漠几乎都在大山脉的背风侧。**
 *   少了这一步，沙漠会随机乱撒，地图一眼就假。
 *
 * 【为什么要绕地球两圈】
 *   X 轴环绕，空气是循环的。只跑一圈的话起点处湿度为 0（凭空出现的干燥空气），
 *   会在地图上留下一条人为的干燥带。多跑一圈让湿度先稳定下来，只记录最后一圈。
 *
 * 【产出】Context.Rainfall（[0,1]）
 */
class XWCORE_API FRainfallPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("05_Rainfall"); }
	virtual int32 GetPassIndex() const override { return 5; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * 降采样 —— 从高分辨率方形栅格落到六边形网格
 *
 * 到这一步为止，所有连续场都在 336×216 的方形栅格上算（方形好算噪声、好做输送）。
 * 从这里开始，数据落到 84×54 的六边形网格上，后续的离散决策（地形、河流、
 * 资源、神迹）都在 hex 上做。
 *
 * 【高度必须偏向取最大值，不能纯平均】
 *   一条 12 栅格宽的山脊降到 hex 上只占 3 格，纯平均会被周围低地抹平 ——
 *   山就没了。所以按 HeightDownsampleMaxBias 在平均值与最大值之间插值。
 *
 * 【产出】Context.HexHeight / HexTemperature / HexRainfall / HexElevation
 */
class XWCORE_API FDownsampleToHexPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("06_DownsampleToHex"); }
	virtual int32 GetPassIndex() const override { return 6; }
	virtual void Execute(FMapGenContext& Context) override;
};
