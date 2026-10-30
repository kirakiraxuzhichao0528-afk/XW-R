// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 9 —— 大陆标记
 *
 * 连通分量标记：把相连的陆地归成一块大陆。
 *
 * 单独做一个 Pass 而不是各自算，是因为有三个下游都要它：
 *   神迹的「每大陆至少一个」、起始点的公平分配、语义地标的「最大的大陆」。
 *
 * 【产出】Context.HexContinentId / ContinentSizes
 */
class XWCORE_API FContinentLabelPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("09_ContinentLabel"); }
	virtual int32 GetPassIndex() const override { return 9; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 10 —— 资源投放
 *
 * 按地形/地貌/起伏筛选出每种资源的合法格，再按密度与权重投放，同类之间保持间距。
 *
 * ⚠️ **当前用的是占位资源表**（见 World/ResourceTypes.h）。
 *    真实资源内容待设计，这一步做的是**投放框架**：
 *    资源定义换成真实的表之后，算法一行都不用改。
 *
 * 【产出】Context.HexResource
 */
class XWCORE_API FResourcePass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("10_Resource"); }
	virtual int32 GetPassIndex() const override { return 10; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 11 —— 神迹投放（硬约束）
 *
 * 设计文档 L0-5 定了：生成器**强制保证**神迹的数量与分布，失败则重试。
 * 因为剧情事件要靠语义地标引用神迹，约束不满足事件就会哑火。
 *
 * 【约束】
 *   - 总数达标
 *   - 彼此间距不小于阈值
 *   - **每块够大的大陆至少一个**
 *
 * 【失败处理】局部重试 —— 放不下就换位置再试，试满上限才放弃。
 *   重试次数记录在 Context.LandmarkPlacementRetries，作为验收指标。
 *
 * 【产出】Context.LandmarkTiles，以及对 FTile 的 Landmark 引用（M0.3f 转写时）
 */
class XWCORE_API FLandmarkPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("11_Landmark"); }
	virtual int32 GetPassIndex() const override { return 11; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 11b —— 内容兜底（L9c 地图 M2，2026-10-30 用户定：缩图以后所有资源与神迹都要出现）
 *
 * 神迹放完以后（神迹会清掉它格上的资源）：每种奇珍、战略、加成资源不够 GuaranteeLuxuryMin / StrategicMin / BonusMin 处的，
 * 先在合条件的空格上补，还不够就在陆地空格上改成它的第一条放置条件再补（水上的资源不改）。神迹的就地改在神迹那道工序里。
 *
 * 【产出】Context.HexResource、Context.ResourceTopUps / ResourceCarvedTiles
 */
class XWCORE_API FContentGuaranteePass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("11b_ContentGuarantee"); }
	virtual int32 GetPassIndex() const override { return 16; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 12 —— 起始点评分与分配
 *
 * 设计文档 L0-6 定了**纯公平分配**（文明本身没有任何差异，
 * 差异全部来自信奉的神，所以不需要按神性亲和去分配地形）。
 *
 * 【公平怎么实现】
 *   不是事后去改地形补偿弱起始点（文明6 的做法），
 *   而是**把候选限制在评分高于某分位的优质区间内**，
 *   各起始点的评分自然接近。简单，且不会在地图上留下人工痕迹。
 *
 * 【评分】以该格 3 环工作范围（37 格）为单位，综合食物、生产力、淡水、资源。
 *
 * 【产出】Context.StartPositions / HexStartScore
 */
class XWCORE_API FStartPositionPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("12_StartPosition"); }
	virtual int32 GetPassIndex() const override { return 12; }
	virtual void Execute(FMapGenContext& Context) override;
};


/**
 * Pass 13 —— 语义地标
 *
 * 跑一组标签规则，给地图贴上"有意义的名字"，供剧情事件引用。
 * 详见 MapGen/SemanticTags.h 的说明。
 *
 * 【产出】Context.SemanticTags
 */
class XWCORE_API FSemanticTagPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("13_SemanticTags"); }
	virtual int32 GetPassIndex() const override { return 13; }
	virtual void Execute(FMapGenContext& Context) override;
};
