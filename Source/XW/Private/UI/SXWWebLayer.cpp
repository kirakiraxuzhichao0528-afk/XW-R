// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWWebLayer.h"
#include "UI/XWWebBridge.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/FileManager.h"
#include "IWebBrowserSchemeHandler.h"
#include "IWebBrowserSingleton.h"
#include "IWebBrowserWindow.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "SWebBrowserView.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "WebBrowserModule.h"

// ---------------------------------------------------------------------------
// JS 桥
// ---------------------------------------------------------------------------

void UXWWebBridge::SetHover(bool bOverUI)
{
	if (OnHover) { OnHover(bOverUI); }
}

void UXWWebBridge::Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("[XW.Web] page: %s"), *Text);
}

// ---------------------------------------------------------------------------
// https://xwui.local/<路径> → RawAssets/UIProto/<路径>
// ---------------------------------------------------------------------------

namespace
{
	const TCHAR* XWWebDomain = TEXT("xwui.local");

	FString GetWebRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("RawAssets/UIProto")); }

	// 只能给纯类型（CEF 的 SetMimeType 不认「; charset=」，带了就当纯文本）；网页的编码靠 <meta charset>，ES 模块按规范一律 UTF-8
	const TCHAR* GetMimeType(const FString& Path)
	{
		const FString Ext = FPaths::GetExtension(Path).ToLower();
		if (Ext == TEXT("html")) { return TEXT("text/html"); }
		if (Ext == TEXT("js") || Ext == TEXT("mjs")) { return TEXT("text/javascript"); }
		if (Ext == TEXT("css")) { return TEXT("text/css"); }
		if (Ext == TEXT("json")) { return TEXT("application/json"); }
		if (Ext == TEXT("svg")) { return TEXT("image/svg+xml"); }
		if (Ext == TEXT("png")) { return TEXT("image/png"); }
		if (Ext == TEXT("jpg") || Ext == TEXT("jpeg")) { return TEXT("image/jpeg"); }
		if (Ext == TEXT("webp")) { return TEXT("image/webp"); }
		if (Ext == TEXT("glb")) { return TEXT("model/gltf-binary"); }
		if (Ext == TEXT("ogg")) { return TEXT("audio/ogg"); }
		if (Ext == TEXT("mp3")) { return TEXT("audio/mpeg"); }
		if (Ext == TEXT("wav")) { return TEXT("audio/wav"); }
		if (Ext == TEXT("woff2")) { return TEXT("font/woff2"); }
		if (Ext == TEXT("ttf")) { return TEXT("font/ttf"); }
		return TEXT("application/octet-stream");
	}

	class FXWWebFileHandler : public IWebBrowserSchemeHandler
	{
	public:
		virtual bool ProcessRequest(const FString& Verb, const FString& Url, const FSimpleDelegate& OnHeadersReady) override
		{
			// https://xwui.local/index.html?ingame#x → index.html；不许出根目录
			FString Path = Url;
			int32 Cut = INDEX_NONE;
			if (Path.FindChar(TEXT('?'), Cut)) { Path.LeftInline(Cut); }
			if (Path.FindChar(TEXT('#'), Cut)) { Path.LeftInline(Cut); }
			const FString Prefix = FString::Printf(TEXT("https://%s/"), XWWebDomain);
			Path = Path.StartsWith(Prefix) ? Path.RightChop(Prefix.Len()) : FString();
			Path = FGenericPlatformHttp::UrlDecode(Path);
			if (Path.IsEmpty()) { Path = TEXT("index.html"); }
			File = GetWebRoot() / Path;
			FPaths::CollapseRelativeDirectories(File);
			bOk = !Path.Contains(TEXT("..")) && File.StartsWith(GetWebRoot()) && FFileHelper::LoadFileToArray(Data, *File, FILEREAD_Silent);
			if (bOk && File.EndsWith(TEXT(".html")))
			{
				// 样张 index.html 是 Artifact 的写法（没有文档头），补上，免得进怪异模式、中文乱码
				const FUTF8ToTCHAR Head(reinterpret_cast<const ANSICHAR*>(Data.GetData()), FMath::Min(Data.Num(), 64));
				if (!FString(Head.Length(), Head.Get()).TrimStart().StartsWith(TEXT("<!doctype"), ESearchCase::IgnoreCase))
				{
					const FTCHARToUTF8 Prefix8(TEXT("<!doctype html>\n<meta charset=\"utf-8\">\n"));
					Data.Insert(reinterpret_cast<const uint8*>(Prefix8.Get()), Prefix8.Length(), 0);
				}
			}
			if (!bOk) { UE_LOG(LogTemp, Warning, TEXT("[XW.Web] 404 %s"), *Url); }
			OnHeadersReady.ExecuteIfBound();
			return true;
		}

		virtual void GetResponseHeaders(IHeaders& OutHeaders) override
		{
			OutHeaders.SetStatusCode(bOk ? 200 : 404);
			OutHeaders.SetMimeType(GetMimeType(File));
			OutHeaders.SetContentLength(bOk ? Data.Num() : 0);
			OutHeaders.SetHeader(TEXT("Access-Control-Allow-Origin"), TEXT("*"));
			OutHeaders.SetHeader(TEXT("Cache-Control"), TEXT("no-cache"));
		}

		virtual bool ReadResponse(uint8* OutBytes, int32 BytesToRead, int32& BytesRead, const FSimpleDelegate& OnMoreDataReady) override
		{
			BytesRead = bOk ? FMath::Min(BytesToRead, Data.Num() - Offset) : 0;
			if (BytesRead > 0)
			{
				FMemory::Memcpy(OutBytes, Data.GetData() + Offset, BytesRead);
				Offset += BytesRead;
			}
			return BytesRead > 0;
		}

		virtual void Cancel() override {}

	private:
		FString File;
		TArray<uint8> Data;
		int32 Offset = 0;
		bool bOk = false;
	};

	class FXWWebFileHandlerFactory : public IWebBrowserSchemeHandlerFactory
	{
	public:
		virtual TUniquePtr<IWebBrowserSchemeHandler> Create(FString Verb, FString Url) override { return MakeUnique<FXWWebFileHandler>(); }
	};

	FXWWebFileHandlerFactory GXWWebFactory;
	TSharedPtr<SXWWebLayer> GXWWebLayer;

	/** 鼠标在地图上时网页层不在命中路径里，收不到移动：在这里截一份转给它（不吃掉） */
	class FXWWebMoveForwarder : public IInputProcessor
	{
	public:
		explicit FXWWebMoveForwarder(TWeakPtr<SXWWebLayer> InLayer) : Layer(InLayer) {}
		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
		virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			if (TSharedPtr<SXWWebLayer> L = Layer.Pin()) { if (!L->IsOverUI()) { L->ForwardMouseMove(MouseEvent); } }
			return false;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("XWWebMoveForwarder"); }
	private:
		TWeakPtr<SXWWebLayer> Layer;
	};
}

// ---------------------------------------------------------------------------
// 网页层
// ---------------------------------------------------------------------------

void SXWWebLayer::Construct(const FArguments& InArgs)
{
	TWeakPtr<SXWWebLayer> WeakSelf = SharedThis(this);
	Bridge.Reset(NewObject<UXWWebBridge>());
	Bridge->OnHover = [WeakSelf](bool bOver)
	{
		auto Apply = [WeakSelf, bOver]()
		{
			TSharedPtr<SXWWebLayer> Self = WeakSelf.Pin();
			if (!Self.IsValid() || !Self->View.IsValid()) { return; }
			Self->bOverUI = bOver;
			// 在界面上网页自己接鼠标；在地图上不接，这一层把移动转给网页、其余冒泡给游戏
			Self->View->SetVisibility(bOver ? EVisibility::Visible : EVisibility::HitTestInvisible);
		};
		if (IsInGameThread()) { Apply(); } else { AsyncTask(ENamedThreads::GameThread, MoveTemp(Apply)); }
	};

	ChildSlot
	[
		SAssignNew(View, SWebBrowserView)
		.ParentWindow(GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr)
		.InitialURL(InArgs._Url)
		.ShowErrorMessage(true)
		.SupportsTransparency(true)
		.BackgroundColor(FColor(0, 0, 0, 0))
		.BrowserFrameRate(60)
		.OnConsoleMessage_Lambda([](const FString& Message, const FString& Source, int32 Line, EWebBrowserConsoleLogSeverity Severity)
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] console: %s (%s:%d)"), *Message, *FPaths::GetCleanFilename(Source), Line);
		})
	];
	SetVisibility(EVisibility::SelfHitTestInvisible);
	View->SetVisibility(EVisibility::HitTestInvisible);
	View->BindUObject(TEXT("xw"), Bridge.Get(), /*bIsPermanent=*/true);
	MoveForwarder = MakeShared<FXWWebMoveForwarder>(WeakSelf);
	FSlateApplication::Get().RegisterInputPreProcessor(MoveForwarder);
}

SXWWebLayer::~SXWWebLayer()
{
	if (Bridge.IsValid()) { Bridge->OnHover = nullptr; }
	if (MoveForwarder.IsValid() && FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(MoveForwarder); }
}

void SXWWebLayer::ForwardMouseMove(const FPointerEvent& MouseEvent)
{
	if (View.IsValid() && View->GetBrowserWindow().IsValid())
	{
		View->GetBrowserWindow()->OnMouseMove(View->GetTickSpaceGeometry(), MouseEvent, false);
	}
}

void SXWWebLayer::ExecuteJavascript(const FString& Script)
{
	if (View.IsValid()) { View->ExecuteJavascript(Script); }
}

// ---------------------------------------------------------------------------
// 开发命令 XW.Web（试验用）
// ---------------------------------------------------------------------------

namespace
{
	/** 视口像素 → 桌面坐标（Slate 的绝对坐标就是桌面像素） */
	bool ViewportToScreen(float X, float Y, FVector2D& Out)
	{
		if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->GetGameViewportWidget().IsValid()) { return false; }
		Out = GEngine->GameViewport->GetGameViewportWidget()->GetTickSpaceGeometry().GetAbsolutePosition() + FVector2D(X, Y);
		return true;
	}

	FVector2D GLastSynthPos = FVector2D::ZeroVector;

	void SynthMove(const FVector2D& Pos)
	{
		FSlateApplication& App = FSlateApplication::Get();
		FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, GLastSynthPos, App.GetPressedMouseButtons(), EKeys::Invalid, 0, App.GetModifierKeys());
		App.ProcessMouseMoveEvent(Ev);
		GLastSynthPos = Pos;
	}

	void SynthButton(const FVector2D& Pos, const FKey& Button, bool bDown)
	{
		FSlateApplication& App = FSlateApplication::Get();
		TSet<FKey> Pressed;
		if (bDown) { Pressed.Add(Button); }
		FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, Pos, Pressed, Button, 0, App.GetModifierKeys());
		if (bDown) { App.ProcessMouseButtonDownEvent(nullptr, Ev); } else { App.ProcessMouseButtonUpEvent(Ev); }
	}

	FString DescribeFocus()
	{
		TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
		return Focus.IsValid() ? Focus->GetTypeAsString() : FString(TEXT("none"));
	}

	void StartFrameStats(float Seconds)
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
				S->Game / N, S->Render / N, S->Gpu / N, GXWWebLayer.IsValid() ? TEXT("on") : TEXT("off"));
			return false;
		}));
	}

	void WebCommand(const TArray<FString>& Args)
	{
		const FString Sub = Args.Num() > 0 ? Args[0].ToLower() : FString();
		if (Sub == TEXT("on"))
		{
			if (!GEngine || !GEngine->GameViewport) { return; }
			static bool bRegistered = false;
			if (!bRegistered)
			{
				bRegistered = IWebBrowserModule::Get().GetSingleton()->RegisterSchemeHandlerFactory(TEXT("https"), XWWebDomain, &GXWWebFactory);
			}
			const FString Page = Args.Num() > 1 ? Args[1] : FString(TEXT("index.html?ingame"));
			// 同级的 Slate 控件收不到冒泡的点击，撤掉游戏原来的界面（地图上的城名牌、产出图标一起）
			GEngine->GameViewport->RemoveAllViewportWidgets();
			GXWWebLayer = SNew(SXWWebLayer).Url(FString::Printf(TEXT("https://%s/%s"), XWWebDomain, *Page));
			GEngine->GameViewport->AddViewportWidgetContent(GXWWebLayer.ToSharedRef(), 95);
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] on: %s (scheme %s, root %s)"), *Page, bRegistered ? TEXT("ok") : TEXT("FAILED"), *GetWebRoot());
		}
		else if (Sub == TEXT("off"))
		{
			if (GXWWebLayer.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(GXWWebLayer.ToSharedRef()); }
			GXWWebLayer.Reset();
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] off (the Slate HUD stays removed until the game restarts)"));
		}
		else if (Sub == TEXT("js") && Args.Num() > 1 && GXWWebLayer.IsValid())
		{
			GXWWebLayer->ExecuteJavascript(FString::Join(TArray<FString>(Args.GetData() + 1, Args.Num() - 1), TEXT(" ")));
		}
		else if (Sub == TEXT("fps"))
		{
			StartFrameStats(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 5.0f);
		}
		else if ((Sub == TEXT("move") || Sub == TEXT("click") || Sub == TEXT("rclick")) && Args.Num() >= 3)
		{
			FVector2D Pos;
			if (!ViewportToScreen(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Pos)) { return; }
			// 游戏判断「光标在不在地图上」读的是真实光标：试验时把真实鼠标也挪过去
			FSlateApplication::Get().SetCursorPos(Pos);
			SynthMove(Pos);
			if (Sub != TEXT("move"))
			{
				const FKey Button = Sub == TEXT("click") ? EKeys::LeftMouseButton : EKeys::RightMouseButton;
				SynthButton(Pos, Button, true);
				SynthButton(Pos, Button, false);
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] %s %s %s -> over UI %s, focus %s"), *Sub, *Args[1], *Args[2],
				GXWWebLayer.IsValid() && GXWWebLayer->IsOverUI() ? TEXT("yes") : TEXT("no"), *DescribeFocus());
		}
		else if (Sub == TEXT("wheel") && Args.Num() >= 4)
		{
			FVector2D Pos;
			if (!ViewportToScreen(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Pos)) { return; }
			SynthMove(Pos);
			FSlateApplication& App = FSlateApplication::Get();
			FPointerEvent Ev(App.GetUserIndexForMouse(), FSlateApplicationBase::CursorPointerIndex, Pos, Pos, TSet<FKey>(), EKeys::MouseWheelAxis, FCString::Atof(*Args[3]), App.GetModifierKeys());
			App.ProcessMouseWheelOrGestureEvent(Ev, nullptr);
		}
		else if (Sub == TEXT("type") && Args.Num() > 1)
		{
			// 直接送字符（不经过输入法的组字）：测网页能不能收中日文字符
			FSlateApplication& App = FSlateApplication::Get();
			const FString Text = FString::Join(TArray<FString>(Args.GetData() + 1, Args.Num() - 1), TEXT(" "));
			for (TCHAR Ch : Text) { App.ProcessKeyCharEvent(FCharacterEvent(Ch, App.GetModifierKeys(), App.GetUserIndexForKeyboard(), false)); }
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] typed %d chars, focus %s"), Text.Len(), *DescribeFocus());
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
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] key %s, focus %s"), *Args[1], *DescribeFocus());
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.Web] layer %s, over UI %s, focus %s"), GXWWebLayer.IsValid() ? TEXT("on") : TEXT("off"),
				GXWWebLayer.IsValid() && GXWWebLayer->IsOverUI() ? TEXT("yes") : TEXT("no"), *DescribeFocus());
		}
	}
}

static FAutoConsoleCommand GXWWebCommand(
	TEXT("XW.Web"),
	TEXT("Web UI layer (L9a trial): on [page=index.html?ingame] (removes the Slate HUD) | off | js <script> | fps <seconds> | move/click/rclick <x> <y> | wheel <x> <y> <delta> | type <text> | key <Key> | no args = state"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&WebCommand));
