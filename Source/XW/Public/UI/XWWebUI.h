// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;
class SXWWebLayer;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 网页界面的数据桥（第一版落地 L9a-1，2026-10-29；界面卡 UI.WebLayer）
 * ============================================================================
 *
 * 局内常驻一层网页（`SXWWebLayer`，页面 `Content/XW/Web/index.html`）。这里管游戏和网页之间的数据：
 *
 * | 方向 | 规则 |
 * | --- | --- |
 * | 游戏 → 网页 | 按「话题」推 JSON 快照（`RegisterTopic`）：网页订阅了哪个话题，每隔 `RefreshSeconds` 看一次，世界戳变了（或 `RefreshSoon`）才重算，和上次推的不一样才推；常驻话题每次都算 |
 * | 网页 → 游戏 | 只有指令（照 `XW.Cmd` 的 JSON，走指令层，和 Slate 按钮一样进指令日志、重放一致）；结果推回去 |
 * | 文字 | 网页报它要的文字键，这里按当前语言查文字表推回去；界面上不写死字 |
 * | 可点区域、模糊 | 网页报矩形，交给 `SXWWebLayer` 同步判断穿透、垫模糊 |
 *
 * 界面只读观察层与文书（已有的规矩）：话题只读世界，不改。
 */

/** 一个话题：读世界、拼 JSON（玩家的文明；没有就不推） */
using FXWWebTopic = TFunction<TSharedPtr<FJsonObject>(const FXWWorld& World, FCivilizationHandle Civ)>;

/** 控制器交给数据桥的几样东西 */
struct FXWWebUIHooks
{
	TFunction<const FXWWorld*()> GetWorld;
	TFunction<FCivilizationHandle()> GetCiv;
	/** 下一条玩家指令（控制器负责提示条、刷新 Slate 界面） */
	TFunction<FCommandResult(const FXWCommand&)> Issue;
	/** 只改界面的动作（开 Slate 面板、点通知、结束回合按钮……，L9a-2 起） */
	TFunction<void(const FString& Name, const FString& Arg)> Action;
	/**
	 * 世界戳（2026-11-02 用户定：面板只在世界变了时重算）：回合、指令条数、选中的东西等拼成一个数。
	 * 戳没变、也没人叫 `RefreshSoon`，除了常驻话题（`MarkLive`）别的话题不重算；不给就照旧每次都算
	 */
	TFunction<uint32()> GetStamp;
};

class XW_API FXWWebUI : public TSharedFromThis<FXWWebUI>
{
public:
	/** 登记一个话题（各话题在 `XWWebTopics.cpp` 里用 `FXWWebTopicRegistrar` 登记） */
	static void RegisterTopic(FName Name, FXWWebTopic Topic);

	/** 现在开着的那一个（开发命令用） */
	static TSharedPtr<FXWWebUI> GetActive();

	/** 网页报来的参数（如拟着的敕令；`action('param', '名字|JSON')`），话题按它算（L9a-4 起） */
	static FString GetParam(FName Name);

	explicit FXWWebUI(FXWWebUIHooks InHooks) : Hooks(MoveTemp(InHooks)) {}

	/**
	 * 只这一局界面有的话题（数据在控制器手里，如通知栏、回合按钮的字；L9a-2 起）。
	 * bAlways：没有世界、没有玩家文明时也推（开局的剧情、选首都、亚当之子在犹格文明建起来之前；L9a-15）；其余的等玩家文明有了才推。
	 */
	void SetLocalTopic(FName Name, TFunction<TSharedPtr<FJsonObject>()> Topic, bool bAlways = false) { LocalTopics.Add(Name, MoveTemp(Topic)); if (bAlways) { AlwaysTopics.Add(Name); } }

	/** 加到游戏视口；`ZOrder` 要压在 Slate 界面之上、布告与暂停菜单之下。Page：前台主菜单用 `front.html?ingame`、开局向导用 `setup.html?ingame`（L9a-15） */
	void Start(int32 ZOrder, const FString& Page = TEXT("index.html?ingame"));
	void Shutdown();
	void Tick(float DeltaTime);

	/** 调网页里的 `window.__xw.<Fn>(…)`；Args 原样拼进去（JSON 或带引号的字符串） */
	void Call(const FString& Fn, const FString& Args);
	void Reload();
	/** 下一帧就重算全部订阅的话题（下了指令、切了回合、界面上点了什么） */
	void RefreshSoon() { Countdown = 0.0f; ++Nonce; }
	/** 常驻话题：数据跟着时间或控制器的临时状态走（顶栏、提示条、布告卡……），每次都算，不看世界戳 */
	void MarkLive(FName Name) { LiveTopics.Add(Name); }

	TSharedPtr<SXWWebLayer> GetLayer() const { return Layer; }
	const TSet<FName>& GetSubscribed() const { return Subscribed; }

	static constexpr float RefreshSeconds = 0.5f;

private:
	void HandleHello();
	void HandleSubscribe(const FString& Topic, bool bOn);
	void HandleText(const FString& KeysJson);
	void HandleCommand(const FString& Json, const FString& Tag);
	void HandleRects(const FString& Json);
	FString WithIssuer(const FXWWorld& World, const FString& Json) const;
	void PushTopics(bool bForce);

	FXWWebUIHooks Hooks;
	TSharedPtr<SXWWebLayer> Layer;
	TSet<FName> Subscribed;
	TMap<FName, FString> LastSent;
	TMap<FName, TFunction<TSharedPtr<FJsonObject>()>> LocalTopics;
	TSet<FName> AlwaysTopics;
	TSet<FName> LiveTopics;
	/** 每个话题上次是按哪个戳算的 */
	TMap<FName, uint32> BuiltStamp;
	uint32 Nonce = 0;
	TMap<FName, FString> Params;
	float Countdown = 0.0f;
};

/** 话题登记口：`static FXWWebTopicRegistrar GReg(TEXT("memorials"), &BuildMemorials);` */
struct XW_API FXWWebTopicRegistrar
{
	FXWWebTopicRegistrar(const TCHAR* Name, FXWWebTopic Topic) { FXWWebUI::RegisterTopic(FName(Name), MoveTemp(Topic)); }
};
