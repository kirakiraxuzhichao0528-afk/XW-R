// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/ExperienceTypes.h"

class FXWWorld;
struct FExperienceDef;

/**
 * ============================================================================
 * 角色档案
 * ============================================================================
 *
 * 每个人一生的大事记成一条条（记在人身上的一生记录里，和经历一份）（经历的新一段、`DossierEvents.csv` 列的世界事件：成婚、结仇、被俘、抗旨……两个人的事两边都记），
 * 进存档。存的是种类、回合、对方与城的名字，不存句子：句子用到时才拼（`Describe`，文字表 `Dossier.csv`）——给大模型一律中文、带「第 N 年」；
 * 人物面板的生平按当前语言、不带年份（面板按年分组）。发给大模型时按两项挑几条：重要（表里的 × `ImportanceWeight`）+ 最近（每回合 × `RecencyDecay` 衰减，× `RecencyWeight`）。
 * 不影响规则；每局可导出（开发命令 `XW.Dossier export`）。
 * ============================================================================
 */

struct FDossierParams
{
	/** 每人最多留几条：满了丢分最低的（重要 × 最近） */
	int32 MaxEntries = 30;
	/** 发给模型时挑几条 */
	int32 Shown = 5;
	float ImportanceWeight = 2.0f;
	float RecencyWeight = 0.5f;
	float RecencyDecay = 0.99f;
	/** 表里没写的事（经历）多重要 */
	float DefaultImportance = 0.4f;
};

/** 句子 `FDossierEntry` 存在人身上的一生记录里（`FPerson::Experiences.Notes`） */
namespace XWDossier
{
	/** 记一条（满了丢分最低的）；Other、City 是名字快照，空的不写进句子 */
	XWCORE_API void Add(FXWWorld& World, FPersonHandle Person, FName Kind, bool bOtherSide, const FString& Other, const FString& City, float Importance);
	/** 经历记了新的一段（经历账本叫）：也进档案 */
	XWCORE_API void OnExperience(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City);
	/** 挑给模型看的几条（重要与最近），按分从高到低 */
	XWCORE_API void Select(const FXWWorld& World, FPersonHandle Person, TArray<const FDossierEntry*>& Out);
	/** 一条拼成一句话：Prompt = 给大模型（中文，句首「第 N 年：」）；Life = 生平（当前语言，不带年份） */
	enum class EUse : uint8 { Prompt, Life };
	XWCORE_API FString Describe(const FDossierEntry& Entry, EUse Use);
	/** 全部档案写成 JSON（导出） */
	XWCORE_API FString ExportJson(const FXWWorld& World);
}
