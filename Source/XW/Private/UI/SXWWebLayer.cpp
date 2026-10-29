// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWWebLayer.h"
#include "UI/XWWebBridge.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "IWebBrowserSchemeHandler.h"
#include "IWebBrowserSingleton.h"
#include "IWebBrowserWindow.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SWebBrowserView.h"
#include "WebBrowserModule.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"

// ---------------------------------------------------------------------------
// JS 桥：只转给拥有者（`XWWebUI`）；网页从别的线程调进来时挪回游戏线程
// ---------------------------------------------------------------------------

namespace
{
	void WebOnGameThread(TFunction<void()>&& Fn)
	{
		if (IsInGameThread()) { Fn(); } else { AsyncTask(ENamedThreads::GameThread, MoveTemp(Fn)); }
	}
}

void UXWWebBridge::Hello() { WebOnGameThread([this]() { if (OnHello) { OnHello(); } }); }
void UXWWebBridge::Subscribe(const FString& Topic) { WebOnGameThread([this, Topic]() { if (OnSubscribe) { OnSubscribe(Topic, true); } }); }
void UXWWebBridge::Unsubscribe(const FString& Topic) { WebOnGameThread([this, Topic]() { if (OnSubscribe) { OnSubscribe(Topic, false); } }); }
void UXWWebBridge::Text(const FString& Keys) { WebOnGameThread([this, Keys]() { if (OnText) { OnText(Keys); } }); }
void UXWWebBridge::Command(const FString& Json, const FString& Tag) { WebOnGameThread([this, Json, Tag]() { if (OnCommand) { OnCommand(Json, Tag); } }); }
void UXWWebBridge::Rects(const FString& Json) { WebOnGameThread([this, Json]() { if (OnRects) { OnRects(Json); } }); }
void UXWWebBridge::Action(const FString& Name, const FString& Arg) { WebOnGameThread([this, Name, Arg]() { if (OnAction) { OnAction(Name, Arg); } }); }
void UXWWebBridge::Log(const FString& Text) { UE_LOG(LogTemp, Display, TEXT("[XW.Web] page: %s"), *Text); }
void UXWWebBridge::SetHover(bool bOverUI) { WebOnGameThread([this, bOverUI]() { if (OnHover) { OnHover(bOverUI); } }); }

// ---------------------------------------------------------------------------
// https://xwui.local/<路径> → Content/XW/Web/<路径>；/proto/<路径> → RawAssets/UIProto/<路径>
// ---------------------------------------------------------------------------

namespace
{
	const TCHAR* XWWebDomain = TEXT("xwui.local");
	const TCHAR* XWProtoPrefix = TEXT("proto/");

	FString GetWebRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW/Web")); }
	FString GetProtoRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("RawAssets/UIProto")); }
	/** /story/<路径> → Content/XW/Text/Story/<路径>：剧情的图与立绘（L9a-13） */
	const TCHAR* XWStoryPrefix = TEXT("story/");
	FString GetStoryRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW/Text/Story")); }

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
		if (Ext == TEXT("otf")) { return TEXT("font/otf"); }
		return TEXT("application/octet-stream");
	}

	class FXWWebFileHandler : public IWebBrowserSchemeHandler
	{
	public:
		virtual bool ProcessRequest(const FString& Verb, const FString& Url, const FSimpleDelegate& OnHeadersReady) override
		{
			// https://xwui.local/index.html?x#y → index.html；不许出根目录
			FString Path = Url;
			int32 Cut = INDEX_NONE;
			if (Path.FindChar(TEXT('?'), Cut)) { Path.LeftInline(Cut); }
			if (Path.FindChar(TEXT('#'), Cut)) { Path.LeftInline(Cut); }
			const FString Prefix = FString::Printf(TEXT("https://%s/"), XWWebDomain);
			Path = Path.StartsWith(Prefix) ? Path.RightChop(Prefix.Len()) : FString();
			Path = FGenericPlatformHttp::UrlDecode(Path);
			FString Root = GetWebRoot();
			if (Path.StartsWith(XWProtoPrefix)) { Root = GetProtoRoot(); Path.RightChopInline(FCString::Strlen(XWProtoPrefix)); }
			else if (Path.StartsWith(XWStoryPrefix)) { Root = GetStoryRoot(); Path.RightChopInline(FCString::Strlen(XWStoryPrefix)); }
			if (Path.IsEmpty()) { Path = TEXT("index.html"); }
			File = Root / Path;
			FPaths::CollapseRelativeDirectories(File);
			bOk = !Path.Contains(TEXT("..")) && File.StartsWith(Root) && FFileHelper::LoadFileToArray(Data, *File, FILEREAD_Silent);
			if (bOk && File.EndsWith(TEXT(".html")))
			{
				// 样张是 Artifact 的写法（没有文档头），补上，免得进怪异模式、中文乱码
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

	/** 鼠标移动先过这里（不吃掉）：网页层按可点区域同步切换接不接鼠标，并把地图上的移动转给网页 */
	class FXWWebMoveForwarder : public IInputProcessor
	{
	public:
		explicit FXWWebMoveForwarder(TWeakPtr<SXWWebLayer> InLayer) : Layer(InLayer) {}
		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
		virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			if (TSharedPtr<SXWWebLayer> L = Layer.Pin()) { L->HandleMouseMove(MouseEvent); }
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

bool SXWWebLayer::RegisterScheme()
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = IWebBrowserModule::Get().GetSingleton()->RegisterSchemeHandlerFactory(TEXT("https"), XWWebDomain, &GXWWebFactory);
		UE_LOG(LogTemp, Display, TEXT("[XW.Web] scheme %s (root %s)"), bRegistered ? TEXT("ok") : TEXT("FAILED"), *GetWebRoot());
	}
	return bRegistered;
}

FString SXWWebLayer::MakeUrl(const FString& Page)
{
	return FString::Printf(TEXT("https://%s/%s"), XWWebDomain, *Page);
}

void SXWWebLayer::Construct(const FArguments& InArgs)
{
	RegisterScheme();
	bLegacyHover = InArgs._LegacyHover;
	TWeakPtr<SXWWebLayer> WeakSelf = SharedThis(this);
	Bridge.Reset(NewObject<UXWWebBridge>());
	if (bLegacyHover)
	{
		Bridge->OnHover = [WeakSelf](bool bOver) { if (TSharedPtr<SXWWebLayer> Self = WeakSelf.Pin()) { Self->SetOverUI(bOver); } };
	}

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(BlurCanvas, SCanvas).Visibility(EVisibility::HitTestInvisible)
		]
		+ SOverlay::Slot()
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
		]
	];
	SetVisibility(EVisibility::SelfHitTestInvisible);
	View->SetVisibility(EVisibility::HitTestInvisible);
	View->BindUObject(TEXT("xw"), Bridge.Get(), /*bIsPermanent=*/true);
	MoveForwarder = MakeShared<FXWWebMoveForwarder>(WeakSelf);
	// 排在最前：别的预处理吃掉移动时这里也要先看到（L9a-1 游戏里验收时鼠标在面板上仍判成地图）
	FSlateApplication::Get().RegisterInputPreProcessor(MoveForwarder, 0);
}

SXWWebLayer::~SXWWebLayer()
{
	if (Bridge.IsValid())
	{
		Bridge->OnHello = nullptr; Bridge->OnSubscribe = nullptr; Bridge->OnText = nullptr;
		Bridge->OnCommand = nullptr; Bridge->OnRects = nullptr; Bridge->OnHover = nullptr; Bridge->OnAction = nullptr;
	}
	if (MoveForwarder.IsValid() && FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(MoveForwarder); }
}

void SXWWebLayer::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	LastGeometry = AllottedGeometry;
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (bBlurDirty || !Size.Equals(BlurBuiltFor, 0.5)) { RebuildBlur(Size); }
	// 每帧再按真实光标判一次（预处理漏掉移动、布局变了光标没动时也对）
	if (!bLegacyHover && FSlateApplication::IsInitialized()) { UpdateHover(AllottedGeometry, FSlateApplication::Get().GetCursorPos()); }
}

void SXWWebLayer::SetOverUI(bool bOver)
{
	if (bOver == bOverUI || !View.IsValid()) { return; }
	bOverUI = bOver;
	// 在界面上网页自己接鼠标；在地图上不接（命中路径里没有它，下面的地图与 Slate 界面照常收）
	View->SetVisibility(bOver ? EVisibility::Visible : EVisibility::HitTestInvisible);
}

void SXWWebLayer::HandleMouseMove(const FPointerEvent& MouseEvent)
{
	if (!View.IsValid()) { return; }
	if (!bLegacyHover) { UpdateHover(LastGeometry, MouseEvent.GetScreenSpacePosition()); }
	// 在界面上时网页控件自己收移动；在地图上时转一份（悬停效果、离开界面的判断要用）
	if (!bOverUI && View->GetBrowserWindow().IsValid())
	{
		View->GetBrowserWindow()->OnMouseMove(View->GetTickSpaceGeometry(), MouseEvent, false);
	}
}

void SXWWebLayer::UpdateHover(const FGeometry& Geo, const FVector2D& ScreenPos)
{
	const FVector2D Size = Geo.GetLocalSize();
	if (Size.X <= 1.0 || Size.Y <= 1.0) { return; }
	LastCursor = Geo.AbsoluteToLocal(ScreenPos) / Size;
	bool bOver = false;
	for (const FSlateRect& R : HitRects)
	{
		if (LastCursor.X >= R.Left && LastCursor.X <= R.Right && LastCursor.Y >= R.Top && LastCursor.Y <= R.Bottom) { bOver = true; break; }
	}
	SetOverUI(bOver);
}

void SXWWebLayer::SetRects(const TArray<FSlateRect>& InHit, const TArray<FSlateRect>& InBlur)
{
	HitRects = InHit;
	if (InBlur != BlurRects) { BlurRects = InBlur; bBlurDirty = true; }
	if (HitRects.Num() == 0) { SetOverUI(false); }
}

void SXWWebLayer::RebuildBlur(const FVector2D& Size)
{
	bBlurDirty = false;
	BlurBuiltFor = Size;
	if (!BlurCanvas.IsValid()) { return; }
	BlurCanvas->ClearChildren();
	for (const FSlateRect& R : BlurRects)
	{
		BlurCanvas->AddSlot()
			.Position(FVector2D(R.Left * Size.X, R.Top * Size.Y))
			.Size(FVector2D((R.Right - R.Left) * Size.X, (R.Bottom - R.Top) * Size.Y))
			[
				// 网页样张的 backdrop-filter: blur(14px)；面板自己的墨紫半透明底仍由网页画
				SNew(SBackgroundBlur).BlurStrength(10.0f)
			];
	}
}

void SXWWebLayer::ExecuteJavascript(const FString& Script)
{
	if (View.IsValid()) { View->ExecuteJavascript(Script); }
}

void SXWWebLayer::Reload()
{
	if (View.IsValid()) { View->Reload(); }
}

void SXWWebLayer::FocusView()
{
	if (View.IsValid()) { FSlateApplication::Get().SetKeyboardFocus(View, EFocusCause::SetDirectly); }
}
