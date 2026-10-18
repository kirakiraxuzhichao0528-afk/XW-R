// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AuthoredCharacter.h"

/**
 * ============================================================================
 * 捏好的角色的读写（WS.3，2026-09-19）
 * ============================================================================
 *
 * 【⭐ 存哪】`Saved/XW/Characters.json` —— **玩家的存档目录**。
 *
 *   ⚠️⚠️ **不走 `RawAssets` + Python 那条路**（用户 2026-09-19 定）：
 *      ⭐ 那是**开发期的作者管线**（解析 → JSON → 脚本导入 DataTable），
 *      ⚠️ 而玩家在游戏里捏完点保存，不可能去跑 Python。
 *
 *   ⚠️ 旧的 `AXWCM2DMakerGameMode::SaveAuthoredCharacter` 写的是
 *      `RawAssets/.../authored_characters.json`，⭐ 而且**只存了换装下标**，
 *      没有数值 —— 本轮已被这里取代。
 *
 * 【⭐ 为什么 JSON 读写在 `XW` 而结构体在 `XWCore`】
 *   ⚠️ `XWCore` **不依赖 `Json` 模块**（数据外置那条整体挂在重构日志 旧 H-13）。
 *   ⭐ 而 `XW` 侧本来就在用 Json（`XWNewGameConfigIO` / `XWSaveFile`）——
 *      ⭐⭐ 结构体放 `XWCore` 是为了**将来生人时读得到**，
 *      读写放这儿只是"谁会解析 JSON"的问题，两件事不冲突。
 *
 * 【⚠️ 容错】文件没有 / 版本不对 → 当成空列表，**不报错也不崩**；
 *    ⭐ 单条坏了只跳过那一条并出声，⚠️ 不因为一条坏数据丢掉整份。
 * ============================================================================
 */
namespace XWAuthoredCharacterIO
{
	/** 当前格式版本；⚠️ 不兼容的改动要 +1 */
	inline constexpr int32 FormatVersion = 1;

	/** `Saved/XW/Characters.json` 的绝对路径（测试设了覆盖路径时返回覆盖路径） */
	XW_API FString GetFilePath();

	/**
	 * 只给测试用：把读写指向另一个文件，传空串撤销（旧 H-146）。
	 * ⚠️ 测试不能碰真的 `Characters.json` —— 它是长跑的出生池，内容或顺序一变世界就分叉。
	 */
	XW_API void SetFilePathOverrideForTests(const FString& Path);

	/** ⭐ 读出全部。⚠️ 文件不存在时返回空数组（合法：还没捏过） */
	XW_API TArray<FAuthoredCharacter> LoadAll();

	/**
	 * ⭐ 存一个 —— **同名覆盖**。
	 *
	 * ⚠️ 覆盖而不是追加：⭐ 捏了三版不该在列表里留下三条同名的。
	 *
	 * @return 成功与否；失败原因写进 `OutError`
	 */
	XW_API bool SaveOne(const FAuthoredCharacter& Character, FString& OutError);

	/** ⭐ 删一个。⚠️ 找不到也算成功（结果是一样的） */
	XW_API bool DeleteOne(const FString& Id, FString& OutError);

	/** 已经存了几个（读文件，不缓存） */
	/**
	 * ⭐⭐ 批量生成 `Count` 个角色，**一次性写盘**（S4，2026-09-20）。
	 *
	 * ⚠️ 不能拿 `SaveOne` 循环 300 次：⭐ 它每存一个都把整份文件
	 *    读一遍再写一遍，300 个就是 300 次读写。
	 *
	 * ⚠️⚠️ **Id 用序号，不用名字** —— ⭐ 名字池再大也会撞，
	 *    而 `SaveOne` 是**同名覆盖**：⭐⭐ 拿名字当 Id 的话，
	 *    生 300 个只会剩下一百来个，而那个差额**不会报错**。
	 *    名字重复在显示时由 `XWFamily::GetDisplayName` 加括号区分（重做落地 2f）。
	 *
	 * ⚠️ **追加**到已有文件后面，不清空。
	 *
	 * @return 真的写进去几个；⚠️ 0 表示失败，原因在 `OutError`
	 */
	XW_API int32 GenerateBatch(int32 Count, int32 Seed, FString& OutError);

	/**
	 * 整份读进来再原样写回（顺序不变）。旧格式的人在读的时候已经补齐（比如性格按 Id 重新随机，重做落地 0b），
	 * 写回去以后文件就是新格式。⚠️ 出生池是长跑的输入：只在格式升级时用。
	 * @return 写回了几个；-1 表示失败，原因在 `OutError`
	 */
	XW_API int32 RewriteAll(FString& OutError);

	XW_API int32 Count();
}
