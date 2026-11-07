// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWWebUI.h"
#include "UI/SXWWebLayer.h"
#include "UI/XWWebBridge.h"

#include "Containers/Ticker.h"
#include "Core/XWText.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/SViewport.h"
#include "World/Commands.h"
#include "World/XWWorld.h"

namespace
{
	TMap<FName, FXWWebTopic>& WebTopics()
	{
		static TMap<FName, FXWWebTopic> Map;
		return Map;
	}

	TWeakPtr<FXWWebUI> GActive;

	FString WebToJson(const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Obj, W);
		return Out;
	}

	/** JS 字符串字面量（带引号） */
	FString WebQuote(const FString& S)
	{
		FString Out = S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT("\\n")).Replace(TEXT("\r"), TEXT(""));
		return TEXT("\"") + Out + TEXT("\"");
	}

	bool ReadWebRects(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TArray<FSlateRect>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root.IsValid() || !Root->TryGetArrayField(Field, List)) { return false; }
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& N = V->AsArray();
			if (N.Num() < 4) { continue; }
			const float X = N[0]->AsNumber(), Y = N[1]->AsNumber(), W = N[2]->AsNumber(), H = N[3]->AsNumber();
			if (W > 0.0f && H > 0.0f) { Out.Add(FSlateRect(X, Y, X + W, Y + H)); }
		}
		return true;
	}
}

void FXWWebUI::RegisterTopic(FName Name, FXWWebTopic Topic)
{
	WebTopics().Add(Name, MoveTemp(Topic));
}

TSharedPtr<FXWWebUI> FXWWebUI::GetActive()
{
	return GActive.Pin();
}

FString FXWWebUI::GetParam(FName Name)
{
	const TSharedPtr<FXWWebUI> UI = GActive.Pin();
	const FString* V = UI.IsValid() ? UI->Params.Find(Name) : nullptr;
	return V ? *V : FString();
}

void FXWWebUI::Start(int32 ZOrder, const FString& Page)
{
	if (Layer.IsValid() || !GEngine || !GEngine->GameViewport) { return; }
	Layer = SNew(SXWWebLayer).Url(SXWWebLayer::MakeUrl(Page));
	TWeakPtr<FXWWebUI> Weak = AsShared();
	if (UXWWebBridge* B = Layer->GetBridge())
	{
		B->OnHello = [Weak]() { if (TSharedPtr<FXWWebUI> S = Weak.Pin()) { S->HandleHello(); } };
		B->OnSubscribe = [Weak](const FString& T, bool bOn) { if (TSharedPtr<FXWWebUI> S = Weak.Pin()) { S->HandleSubscribe(T, bOn); } };
		B->OnText = [Weak](const FString& K) { if (TSharedPtr<FXWWebUI> S = Weak.Pin()) { S->HandleText(K); } };
		B->OnCommand = [Weak](const FString& J, const FString& Tag) { if (TSharedPtr<FXWWebUI> S = Weak.Pin()) { S->HandleCommand(J, Tag); } };
		B->OnRects = [Weak](const FString& J) { if (TSharedPtr<FXWWebUI> S = Weak.Pin()) { S->HandleRects(J); } };
		B->OnAction = [Weak](const FString& N, const FString& A)
		{
			TSharedPtr<FXWWebUI> S = Weak.Pin();
			if (!S.IsValid()) { return; }
			if (N == TEXT("param"))   // 参数归数据桥自己管，话题按它算
			{
				FString Key, Value;
				if (A.Split(TEXT("|"), &Key, &Value)) { S->Params.Add(FName(*Key), Value); S->RefreshSoon(); }
				return;
			}
			if (N == TEXT("focus")) { if (S->Layer.IsValid()) { S->Layer->FocusView(); } return; }   // 带输入框的卡打开了：键盘给网页（L9a-15）
			if (S->Hooks.Action) { S->Hooks.Action(N, A); S->RefreshSoon(); }
		};
	}
	GEngine->GameViewport->AddViewportWidgetContent(Layer.ToSharedRef(), ZOrder);
	GActive = AsShared();
}

void FXWWebUI::Shutdown()
{
	if (Layer.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Layer.ToSharedRef()); }
	Layer.Reset();
	Subscribed.Reset();
	LastSent.Reset();
	if (GActive.Pin().Get() == this) { GActive.Reset(); }
}

void FXWWebUI::Tick(float DeltaTime)
{
	if (!Layer.IsValid() || Subscribed.Num() == 0) { return; }
	Countdown -= DeltaTime;
	if (Countdown > 0.0f) { return; }
	Countdown = RefreshSeconds;
	PushTopics(false);
}

void FXWWebUI::Call(const FString& Fn, const FString& Args)
{
	if (Layer.IsValid()) { Layer->ExecuteJavascript(FString::Printf(TEXT("window.__xw&&window.__xw.%s&&window.__xw.%s(%s)"), *Fn, *Fn, *Args)); }
}

void FXWWebUI::Reload()
{
	Subscribed.Reset();
	LastSent.Reset();
	if (Layer.IsValid()) { Layer->SetRects({}, {}); Layer->Reload(); }
}

void FXWWebUI::HandleHello()
{
	// 页面（重新）起来了：之前推过的都作废，订阅由页面自己重报
	Subscribed.Reset();
	LastSent.Reset();
	HandleSubscribe(TEXT("meta"), true);
}

void FXWWebUI::HandleSubscribe(const FString& Topic, bool bOn)
{
	const FName Name(*Topic);
	if (!WebTopics().Contains(Name) && !LocalTopics.Contains(Name)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Web] unknown topic %s"), *Topic); return; }
	if (bOn) { Subscribed.Add(Name); LastSent.Remove(Name); RefreshSoon(); }
	else { Subscribed.Remove(Name); LastSent.Remove(Name); }
}

void FXWWebUI::PushTopics(bool bForce)
{
	const FXWWorld* World = Hooks.GetWorld ? Hooks.GetWorld() : nullptr;
	const FCivilizationHandle Civ = Hooks.GetCiv ? Hooks.GetCiv() : FCivilizationHandle();
	const bool bHaveCiv = World && Civ.IsSet();
	const bool bStamped = (bool)Hooks.GetStamp;
	const uint32 Stamp = bStamped ? HashCombine(Hooks.GetStamp(), GetTypeHash(Nonce)) : 0;
	for (const FName& Name : Subscribed)
	{
		if (!bHaveCiv && !AlwaysTopics.Contains(Name)) { continue; }   // 玩家文明建起来之前只推不等文明的（L9a-15）
		if (bStamped && !bForce && !LiveTopics.Contains(Name) && LastSent.Contains(Name))   // 世界没变、界面也没动：不重算（2026-11-02）
		{
			if (const uint32* Built = BuiltStamp.Find(Name); Built && *Built == Stamp) { continue; }
		}
		BuiltStamp.Add(Name, Stamp);
		const FXWWebTopic* Fn = WebTopics().Find(Name);
		const TFunction<TSharedPtr<FJsonObject>()>* Local = LocalTopics.Find(Name);
		const TSharedPtr<FJsonObject> Obj = Local ? (*Local)() : Fn ? (*Fn)(*World, Civ) : nullptr;
		if (!Obj.IsValid()) { continue; }
		const FString Json = WebToJson(Obj.ToSharedRef());
		FString& Last = LastSent.FindOrAdd(Name);
		if (!bForce && Last == Json) { continue; }
		Last = Json;
		Call(TEXT("receive"), WebQuote(Name.ToString()) + TEXT(",") + Json);
	}
}

void FXWWebUI::HandleText(const FString& KeysJson)
{
	TArray<TSharedPtr<FJsonValue>> Keys;
	const TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(KeysJson);
	if (!FJsonSerializer::Deserialize(R, Keys)) { return; }
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (const TSharedPtr<FJsonValue>& K : Keys)
	{
		const FString Key = K->AsString();
		// 没有的键照原样回去（网页上看得出漏了哪条）
		Out->SetStringField(Key, XWText::Has(*Key) ? XWText::Str(*Key) : Key);
	}
	Call(TEXT("text"), WebToJson(Out));
}

void FXWWebUI::HandleCommand(const FString& Json, const FString& Tag)
{
	const FXWWorld* World = Hooks.GetWorld ? Hooks.GetWorld() : nullptr;
	const TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
	FXWCommand Command;
	FString Error;
	if (!World || !Hooks.Issue) { Error = TEXT("NoWorld"); }
	else if (XWCommand::FromJson(*World, WithIssuer(*World, Json), Command, Error))
	{
		Command.Source = ECommandSource::Player;
		if (!Command.Issuer.IsSet() && Hooks.GetCiv) { Command.Issuer = World->GetRulerOf(Hooks.GetCiv()); }
		const FCommandResult R = Hooks.Issue(Command);
		Res->SetBoolField(TEXT("ok"), R.bOk);
		Res->SetStringField(TEXT("code"), R.Code);
		Res->SetStringField(TEXT("text"), R.Text);
	}
	if (!Error.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.Web] bad command %s: %s"), *Json, *Error);
		Res->SetBoolField(TEXT("ok"), false);
		Res->SetStringField(TEXT("code"), TEXT("BadCommand"));
		Res->SetStringField(TEXT("text"), Error);
	}
	Call(TEXT("result"), WebQuote(Tag) + TEXT(",") + WebToJson(Res));
	RefreshSoon();
}

FString FXWWebUI::WithIssuer(const FXWWorld& World, const FString& Json) const
{
	// 网页不写下令的人：默认是王（指令层的 JSON 必须带 Issuer）
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(R, Obj) || !Obj.IsValid() || Obj->HasField(TEXT("Issuer")) || !Hooks.GetCiv) { return Json; }
	const FPersonHandle Ruler = World.GetRulerOf(Hooks.GetCiv());
	if (!Ruler.IsSet()) { return Json; }
	Obj->SetStringField(TEXT("Issuer"), FString::Printf(TEXT("%d.%d"), Ruler.Index, Ruler.Generation));
	return WebToJson(Obj.ToSharedRef());
}

void FXWWebUI::HandleRects(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(R, Root) || !Layer.IsValid()) { return; }
	TArray<FSlateRect> Hit, Blur;
	ReadWebRects(Root, TEXT("hit"), Hit);
	ReadWebRects(Root, TEXT("blur"), Blur);
	Layer->SetRects(Hit, Blur);
}

// ---------------------------------------------------------------------------
// 开发命令 XW.Web：查网页层、开关试样面板、测帧率、合成鼠标键盘；proto 打开网页样张（L9a 试验那一套）
// ---------------------------------------------------------------------------

namespace
{
	TSharedPtr<SXWWebLayer> GProtoLayer;

	SXWWebLayer* CurrentWebLayer()
	{
		if (GProtoLayer.IsValid()) { return GProtoLayer.Get(); }
		const TSharedPtr<FXWWebUI> UI = FXWWebUI::GetActive();
		return UI.IsValid() ? UI->GetLayer().Get() : nullptr;
	}

	/** 视口像素 → 桌面坐标（Slate 的绝对坐标就是桌面像素） */
	bool WebViewportToScreen(float X, float Y, FVector2D& Out)
	{
		if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->GetGameViewportWidget().IsValid()) { return false; }
		Out = GEngine->GameViewport->GetGameViewportWidget()->GetTickSpaceGeometry().GetAbsolutePosition() + FVector2D(X, Y);
		return true;
	}

	FVector2D GWebLastSynthPos = FVector2D::ZeroVector;

	void WebSynthMove(const FVector2D& Pos)
	{
		FSlateApplication& App = FSlateApplication::Get();
		FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, GWebLastSynthPos, App.GetPressedMouseButtons(), EKeys::Invalid, 0, App.GetModifierKeys());
		App.ProcessMouseMoveEvent(Ev);
		GWebLastSynthPos = Pos;
	}

	void WebSynthButton(const FVector2D& Pos, const FKey& Button, bool bDown)
	{
		FSlateApplication& App = FSlateApplication::Get();
		TSet<FKey> Pressed;
		if (bDown) { Pressed.Add(Button); }
		FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, Pos, Pressed, Button, 0, App.GetModifierKeys());
		if (bDown) { App.ProcessMouseButtonDownEvent(nullptr, Ev); } else { App.ProcessMouseButtonUpEvent(Ev); }
	}

	FString DescribeWebFocus()
	{
		TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
		return Focus.IsValid() ? Focus->GetTypeAsString() : FString(TEXT("none"));
	}

	void StartWebFrameStats(float Seconds)
	{
		struct FStats { TArray<float> Frame; double Game = 0, Render = 0, Gpu = 0; double Until = 0; };
		TSharedRef<FStats> S = MakeShared<FStats>();
		S->Until = FPlatformTime::Seconds() + Seconds;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float Dt)
		{
			S->Frame.Add(Dt * 1000.0f);
			S->Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
			S->Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			S->Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
			if (FPlatformTime::Seconds() < S->Until) { return true; }
			TArray<float> Sorted = S->Frame;
			Sorted.Sort();
			const int32 N = Sorted.Num();
			double Sum = 0; for (float F : Sorted) { Sum += F; }
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] frames %d | frame ms avg %.2f p50 %.2f p95 %.2f max %.2f | fps %.1f | game %.2f render %.2f gpu %.2f | web layer %s"),
				N, Sum / N, Sorted[N / 2], Sorted[FMath::Min(N - 1, N * 95 / 100)], Sorted.Last(), 1000.0 / (Sum / N),
				S->Game / N, S->Render / N, S->Gpu / N, CurrentWebLayer() ? TEXT("on") : TEXT("off"));
			return false;
		}));
	}

	void WebCommand(const TArray<FString>& Args)
	{
		const FString Sub = Args.Num() > 0 ? Args[0].ToLower() : FString();
		const TSharedPtr<FXWWebUI> UI = FXWWebUI::GetActive();
		if (Sub == TEXT("demo") && Args.Num() > 1)
		{
			// 试样面板（L9a-1：奏章匣列表，能点「准」）；网页里 main.mjs 认这个名字
			const bool bOn = Args.Num() < 3 || Args[2] != TEXT("off");
			if (UI.IsValid()) { UI->Call(TEXT("dev"), FString::Printf(TEXT("\"%s\",%s"), *Args[1], bOn ? TEXT("true") : TEXT("false"))); }
		}
		else if (Sub == TEXT("reload"))
		{
			if (UI.IsValid()) { UI->Reload(); }
		}
		else if (Sub == TEXT("proto"))
		{
			// L9a 试验那一套：整张网页样张叠上来，撤掉游戏原来的 Slate 界面（两套叠着没法看），关掉要重开游戏
			if (!GEngine || !GEngine->GameViewport) { return; }
			const FString Page = Args.Num() > 1 ? Args[1] : FString(TEXT("index.html?ingame"));
			GEngine->GameViewport->RemoveAllViewportWidgets();
			GProtoLayer = SNew(SXWWebLayer).Url(SXWWebLayer::MakeUrl(TEXT("proto/") + Page)).LegacyHover(true);
			GEngine->GameViewport->AddViewportWidgetContent(GProtoLayer.ToSharedRef(), 95);
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] proto: %s"), *Page);
		}
		else if (Sub == TEXT("js") && Args.Num() > 1)
		{
			if (SXWWebLayer* L = CurrentWebLayer()) { L->ExecuteJavascript(FString::Join(TArray<FString>(Args.GetData() + 1, Args.Num() - 1), TEXT(" "))); }
		}
		else if (Sub == TEXT("fps"))
		{
			StartWebFrameStats(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 5.0f);
		}
		else if ((Sub == TEXT("move") || Sub == TEXT("click") || Sub == TEXT("rclick")) && Args.Num() >= 3)
		{
			FVector2D Pos;
			if (!WebViewportToScreen(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Pos)) { return; }
			// 游戏判断「光标在不在地图上」读的是真实光标：把真实鼠标也挪过去
			FSlateApplication::Get().SetCursorPos(Pos);
			WebSynthMove(Pos);
			if (Sub != TEXT("move"))
			{
				const FKey Button = Sub == TEXT("click") ? EKeys::LeftMouseButton : EKeys::RightMouseButton;
				WebSynthButton(Pos, Button, true);
				WebSynthButton(Pos, Button, false);
			}
			SXWWebLayer* L = CurrentWebLayer();
			const FVector2D Cur = L ? L->GetLastCursor() : FVector2D(-1.0, -1.0);
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] %s %s %s -> over UI %s (cursor %.3f, %.3f of the layer), focus %s"), *Sub, *Args[1], *Args[2],
				L && L->IsOverUI() ? TEXT("yes") : TEXT("no"), Cur.X, Cur.Y, *DescribeWebFocus());
		}
		else if (Sub == TEXT("wheel") && Args.Num() >= 4)
		{
			FVector2D Pos;
			if (!WebViewportToScreen(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Pos)) { return; }
			WebSynthMove(Pos);
			FSlateApplication& App = FSlateApplication::Get();
			FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, Pos, TSet<FKey>(), EKeys::MouseWheelAxis, FCString::Atof(*Args[3]), App.GetModifierKeys());
			App.ProcessMouseWheelOrGestureEvent(Ev, nullptr);
		}
		else if (Sub == TEXT("type") && Args.Num() > 1)
		{
			// 直接送字符（不经过输入法的组字）
			FSlateApplication& App = FSlateApplication::Get();
			const FString Text = FString::Join(TArray<FString>(Args.GetData() + 1, Args.Num() - 1), TEXT(" "));
			for (TCHAR Ch : Text) { App.ProcessKeyCharEvent(FCharacterEvent(Ch, App.GetModifierKeys(), App.GetUserIndexForKeyboard(), false)); }
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] typed %d chars, focus %s"), Text.Len(), *DescribeWebFocus());
		}
		else if (Sub == TEXT("key") && Args.Num() > 1)
		{
			FSlateApplication& App = FSlateApplication::Get();
			const FKey Key(*Args[1]);
			const uint32* CharCode = nullptr; const uint32* KeyCode = nullptr;
			FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
			const FKeyEvent Ev(Key, App.GetModifierKeys(), App.GetUserIndexForKeyboard(), false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
			App.ProcessKeyDownEvent(Ev);
			App.ProcessKeyUpEvent(Ev);
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] key %s, focus %s"), *Args[1], *DescribeWebFocus());
		}
		else
		{
			SXWWebLayer* L = CurrentWebLayer();
			FString Subs;
			if (UI.IsValid()) { for (const FName& N : UI->GetSubscribed()) { Subs += N.ToString() + TEXT(" "); } }
			const FVector2D Cur = L ? L->GetLastCursor() : FVector2D(-1.0, -1.0);
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] layer %s%s, hit rects %d, over UI %s (cursor %.3f, %.3f of the layer), topics [%s], focus %s"),
				L ? TEXT("on") : TEXT("off"), GProtoLayer.IsValid() ? TEXT(" (proto)") : TEXT(""), L ? L->CountHitRects() : 0,
				L && L->IsOverUI() ? TEXT("yes") : TEXT("no"), Cur.X, Cur.Y, *Subs.TrimEnd(), *DescribeWebFocus());
		}
	}
}

static FAutoConsoleCommand GXWWebCommand(
	TEXT("XW.Web"),
	TEXT("Web UI layer (L9a-1): no args = state | demo <name> [off] | reload | proto [page=index.html?ingame] (L9a trial, removes the Slate HUD) | js <script> | fps <seconds> | move/click/rclick <x> <y> | wheel <x> <y> <delta> | type <text> | key <Key>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&WebCommand));
