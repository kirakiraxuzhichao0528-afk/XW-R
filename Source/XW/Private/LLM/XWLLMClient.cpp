// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWLLMClient.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Core/XWText.h"

namespace XWLLM
{

namespace
{
	const TCHAR* File = TEXT("LLM.csv");
	const TCHAR* KeyEnv = TEXT("XW_LLM_API_KEY");

	FXWLLMConfig& Storage() { static FXWLLMConfig Config; return Config; }
	bool& Loaded() { static bool b = false; return b; }
	FXWLLMUserOptions& UserOptions() { static FXWLLMUserOptions O; return O; }
	/** 表里的地址（玩家设置的地址空着时用它） */
	FString& CsvEndpoint() { static FString S; return S; }
	FString& CsvLocalEndpoint() { static FString S; return S; }

	void ApplyEndpoints()
	{
		Storage().Endpoint = UserOptions().OnlineEndpoint.IsEmpty() ? CsvEndpoint() : UserOptions().OnlineEndpoint;
		Storage().LocalEndpoint = UserOptions().LocalEndpoint.IsEmpty() ? CsvLocalEndpoint() : UserOptions().LocalEndpoint;
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Key"), TEXT("Value") };
		FXWCsvTable T;
		const int32 ErrorsBefore = OutErrors.Num();
		XWData::LoadCsv(File, Required, T, OutErrors);
		const int32 KeyCol = T.FindColumn(TEXT("Key"));
		const int32 ValueCol = T.FindColumn(TEXT("Value"));
		FXWLLMConfig Out;
		TSet<FString> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Key = T.Get(Row, KeyCol);
			const FString Value = T.Get(Row, ValueCol).TrimStartAndEnd();
			if (Seen.Contains(Key)) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" duplicate: ") + Key); continue; }
			Seen.Add(Key);
			if (Key == TEXT("Endpoint")) { Out.Endpoint = Value; }
			else if (Key == TEXT("Model")) { Out.Model = Value; }
			else if (Key == TEXT("TimeoutSeconds")) { XWData::ParseFloat(T, Row, ValueCol, Out.TimeoutSeconds, OutErrors); }
			else if (Key == TEXT("MaxConcurrent")) { XWData::ParseInt(T, Row, ValueCol, Out.MaxConcurrent, OutErrors); }
			else if (Key == TEXT("WaitBudgetSeconds")) { XWData::ParseFloat(T, Row, ValueCol, Out.WaitBudgetSeconds, OutErrors); }
			else if (Key == TEXT("LocalEndpoint")) { Out.LocalEndpoint = Value; }
			else if (Key == TEXT("LocalModel")) { Out.LocalModel = Value; }
			else if (Key == TEXT("LocalMaxConcurrent")) { XWData::ParseInt(T, Row, ValueCol, Out.LocalMaxConcurrent, OutErrors); }
			else if (Key == TEXT("LocalTimeoutSeconds")) { XWData::ParseFloat(T, Row, ValueCol, Out.LocalTimeoutSeconds, OutErrors); }
			else if (Key == TEXT("EmbedModel")) { Out.EmbedModel = Value; }
			else if (Key == TEXT("LocalUserSuffix")) { Out.LocalUserSuffix = Value; }
			else if (Key == TEXT("OverflowQueue")) { XWData::ParseInt(T, Row, ValueCol, Out.OverflowQueue, OutErrors); }
			else { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" unknown setting: ") + Key); }
		}
		for (const TCHAR* Key : { TEXT("Endpoint"), TEXT("Model"), TEXT("TimeoutSeconds"), TEXT("MaxConcurrent"), TEXT("WaitBudgetSeconds"),
			TEXT("LocalEndpoint"), TEXT("LocalModel"), TEXT("LocalMaxConcurrent"), TEXT("LocalTimeoutSeconds"), TEXT("EmbedModel"), TEXT("OverflowQueue") })
		{
			if (!Seen.Contains(Key)) { OutErrors.Add(FString::Printf(TEXT("%s missing setting %s"), File, Key)); }
		}
		if (Out.TimeoutSeconds <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s TimeoutSeconds must be > 0"), File)); }
		if (Out.MaxConcurrent < 1) { OutErrors.Add(FString::Printf(TEXT("%s MaxConcurrent must be >= 1"), File)); }
		if (Out.WaitBudgetSeconds <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s WaitBudgetSeconds must be > 0"), File)); }
		if (Out.LocalMaxConcurrent < 1 || Out.LocalTimeoutSeconds <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s LocalMaxConcurrent must be >= 1 and LocalTimeoutSeconds > 0"), File)); }
		Out.bValid = OutErrors.Num() == ErrorsBefore;
		Storage() = MoveTemp(Out);
		CsvEndpoint() = Storage().Endpoint;
		CsvLocalEndpoint() = Storage().LocalEndpoint;
		ApplyEndpoints();
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("LLM"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	/** 排队中的一次调用：Body 里的 model 发出时按实际走的那边填（L8b-1） */
	struct FPending
	{
		TSharedPtr<FJsonObject> Body;
		/** `/chat/completions` 或 `/embeddings` */
		FString Path = TEXT("/chat/completions");
		EXWModelBackend Backend = EXWModelBackend::Online;
		/** 联网连不上时还能不能交给本地（交过一次就不再交） */
		bool bMayFallBack = true;
		TFunction<void(const FXWLLMReply&)> OnDone;
		double EnqueuedAt = 0.0;
	};

	TArray<FPending>& QueueOf(EXWModelBackend B) { static TArray<FPending> Q[(int32)EXWModelBackend::Num]; return Q[(int32)B]; }
	int32& InFlightOf(EXWModelBackend B) { static int32 N[(int32)EXWModelBackend::Num] = {}; return N[(int32)B]; }
	EXWModelBackend Other(EXWModelBackend B) { return B == EXWModelBackend::Online ? EXWModelBackend::Local : EXWModelBackend::Online; }

	FString ToJsonString(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	/** 回复太长时只留开头（报错用） */
	FString Clip(const FString& Text, int32 Max = 300)
	{
		return Text.Len() <= Max ? Text : Text.Left(Max) + TEXT("…");
	}

	/** 解析 200 的回复体：choices[0].message 的文字、思考、工具调用，finish_reason，usage */
	void ParseBody(const FString& Body, FXWLLMReply& Reply)
	{
		Reply.RawBody = Body;
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { Reply.Error = TEXT("reply is not JSON: ") + Clip(Body); return; }
		const TArray<TSharedPtr<FJsonValue>>* Choices = nullptr;
		if (!Root->TryGetArrayField(TEXT("choices"), Choices) || Choices->Num() == 0 || !(*Choices)[0]->AsObject().IsValid())
		{
			Reply.Error = TEXT("no choices in the reply: ") + Clip(Body);
			return;
		}
		const TSharedPtr<FJsonObject> Choice = (*Choices)[0]->AsObject();
		Choice->TryGetStringField(TEXT("finish_reason"), Reply.FinishReason);
		const TSharedPtr<FJsonObject>* Message = nullptr;
		if (!Choice->TryGetObjectField(TEXT("message"), Message)) { Reply.Error = TEXT("no message in the reply: ") + Clip(Body); return; }
		(*Message)->TryGetStringField(TEXT("content"), Reply.Content);
		(*Message)->TryGetStringField(TEXT("reasoning_content"), Reply.Reasoning);
		const TArray<TSharedPtr<FJsonValue>>* Calls = nullptr;
		if ((*Message)->TryGetArrayField(TEXT("tool_calls"), Calls))
		{
			for (const TSharedPtr<FJsonValue>& V : *Calls)
			{
				const TSharedPtr<FJsonObject> C = V->AsObject();
				if (!C.IsValid()) { continue; }
				FXWLLMToolCall Call;
				C->TryGetStringField(TEXT("id"), Call.Id);
				const TSharedPtr<FJsonObject>* Fn = nullptr;
				if (C->TryGetObjectField(TEXT("function"), Fn))
				{
					(*Fn)->TryGetStringField(TEXT("name"), Call.Name);
					const TSharedPtr<FJsonObject>* ArgsObject = nullptr;
					if (!(*Fn)->TryGetStringField(TEXT("arguments"), Call.Arguments) && (*Fn)->TryGetObjectField(TEXT("arguments"), ArgsObject))
					{
						Call.Arguments = ToJsonString(ArgsObject->ToSharedRef());   // 有的实现给的是对象不是字符串
					}
				}
				Reply.ToolCalls.Add(MoveTemp(Call));
			}
		}
		const TSharedPtr<FJsonObject>* Usage = nullptr;
		if (Root->TryGetObjectField(TEXT("usage"), Usage))
		{
			(*Usage)->TryGetNumberField(TEXT("prompt_tokens"), Reply.PromptTokens);
			(*Usage)->TryGetNumberField(TEXT("completion_tokens"), Reply.CompletionTokens);
		}
		Reply.bOk = true;
	}

	void Pump();
	void Enqueue(FPending&& Pending, bool bUrgent);

	/** 这边的地址、模型、并发、超时 */
	FString EndpointOf(EXWModelBackend B) { return B == EXWModelBackend::Local ? GetConfig().LocalEndpoint : GetConfig().Endpoint; }
	int32 MaxConcurrentOf(EXWModelBackend B) { return FMath::Max(1, B == EXWModelBackend::Local ? GetConfig().LocalMaxConcurrent : GetConfig().MaxConcurrent); }

	/** 真正发出一次（已经出队） */
	void Start(FPending Pending)
	{
		const FXWLLMConfig& Config = GetConfig();
		const EXWModelBackend B = Pending.Backend;
		FString Where;
		const FString Key = B == EXWModelBackend::Online ? FindApiKey(Where) : FString();
		const double Now = FPlatformTime::Seconds();
		if (B == EXWModelBackend::Online && Key.IsEmpty())   // 排队期间密钥被删了
		{
			FXWLLMReply Reply;
			Reply.Error = TEXT("no API key configured");
			Reply.QueuedSeconds = Now - Pending.EnqueuedAt;
			Reply.Backend = B;
			Pending.OnDone(Reply);
			return;
		}
		if (Pending.Path == TEXT("/chat/completions")) { Pending.Body->SetStringField(TEXT("model"), B == EXWModelBackend::Local ? Config.LocalModel : Config.Model); }
		++InFlightOf(B);
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
		FString Url = EndpointOf(B);
		Url.RemoveFromEnd(TEXT("/"));
		Request->SetURL(Url + Pending.Path);
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		if (!Key.IsEmpty()) { Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Key); }
		TSharedRef<FJsonObject> SendBody = Pending.Body.ToSharedRef();
		if (B == EXWModelBackend::Local && Pending.Path == TEXT("/chat/completions") && !Config.LocalUserSuffix.IsEmpty())   // 本地模型：最后一条用户消息末尾加一句（qwen3 的 /no_think 关掉长思考）
		{
			TArray<TSharedPtr<FJsonValue>> Messages = Pending.Body->GetArrayField(TEXT("messages"));
			for (int32 I = Messages.Num() - 1; I >= 0; --I)
			{
				const TSharedPtr<FJsonObject> M = Messages[I].IsValid() ? Messages[I]->AsObject() : nullptr;
				if (!M.IsValid() || M->GetStringField(TEXT("role")) != TEXT("user")) { continue; }
				const TSharedRef<FJsonObject> Copy = MakeShared<FJsonObject>(*M);
				Copy->SetStringField(TEXT("content"), M->GetStringField(TEXT("content")) + TEXT("\n") + Config.LocalUserSuffix);
				Messages[I] = MakeShared<FJsonValueObject>(Copy);
				break;
			}
			SendBody = MakeShared<FJsonObject>(*Pending.Body);
			SendBody->SetArrayField(TEXT("messages"), Messages);
		}
		FString Constrained;   // 换成了格式约束的那个工具名
		const TArray<TSharedPtr<FJsonValue>>* Tools = nullptr;
		if (B == EXWModelBackend::Local && Pending.Path == TEXT("/chat/completions") && SendBody->TryGetArrayField(TEXT("tools"), Tools) && Tools->Num() == 1)
		{
			// 本地模型：不让它选调不调工具，直接照工具参数的格式约束生成（Ollama 的 json_schema；L8b 手工测：qwen3 常写成散文或别的形状）
			const TSharedPtr<FJsonObject> Tool = (*Tools)[0]->AsObject();
			const TSharedPtr<FJsonObject>* Fn = nullptr;
			const TSharedPtr<FJsonObject>* Params = nullptr;
			if (Tool.IsValid() && Tool->TryGetObjectField(TEXT("function"), Fn) && (*Fn)->TryGetObjectField(TEXT("parameters"), Params))
			{
				Constrained = (*Fn)->GetStringField(TEXT("name"));
				const TSharedRef<FJsonObject> Schema = MakeShared<FJsonObject>();
				Schema->SetStringField(TEXT("name"), Constrained);
				Schema->SetObjectField(TEXT("schema"), *Params);
				Schema->SetBoolField(TEXT("strict"), true);
				const TSharedRef<FJsonObject> Format = MakeShared<FJsonObject>();
				Format->SetStringField(TEXT("type"), TEXT("json_schema"));
				Format->SetObjectField(TEXT("json_schema"), Schema);
				if (SendBody == Pending.Body.ToSharedRef()) { SendBody = MakeShared<FJsonObject>(*Pending.Body); }
				SendBody->RemoveField(TEXT("tools"));
				SendBody->SetObjectField(TEXT("response_format"), Format);
			}
		}
		Request->SetContentAsString(ToJsonString(SendBody));
		const float Timeout = B == EXWModelBackend::Local ? Config.LocalTimeoutSeconds : Config.TimeoutSeconds;
		Request->SetTimeout(Timeout);
		Request->SetActivityTimeout(Timeout);   // UE 默认 30 秒没收到字节就断（BaseEngine.ini HttpActivityTimeout）：模型不流式、想得久时会被当成连接错误（L8b 手工测）
		const double QueuedSeconds = Now - Pending.EnqueuedAt;
		Request->OnProcessRequestComplete().BindLambda(
			[Pending = MoveTemp(Pending), Now, QueuedSeconds, Constrained](FHttpRequestPtr Req, FHttpResponsePtr Response, bool bConnected) mutable
			{
				const EXWModelBackend B = Pending.Backend;
				--InFlightOf(B);
				if ((!bConnected || !Response.IsValid()) && B == EXWModelBackend::Online && Pending.bMayFallBack && IsBackendAvailable(EXWModelBackend::Local))
				{
					UE_LOG(LogTemp, Warning, TEXT("[XW.LLM] online backend unreachable, handing the request to the local model"));   // 联网断了交给本地（N8 乙）
					Pending.Backend = EXWModelBackend::Local;
					Pending.bMayFallBack = false;
					Enqueue(MoveTemp(Pending), /*bUrgent*/ true);
					Pump();
					return;
				}
				FXWLLMReply Reply;
				Reply.Backend = B;
				Reply.Seconds = FPlatformTime::Seconds() - Now;
				Reply.QueuedSeconds = QueuedSeconds;
				if (!bConnected || !Response.IsValid())
				{
					Reply.Error = FString::Printf(TEXT("no reply (%s)"), Req.IsValid() ? LexToString(Req->GetFailureReason()) : TEXT("?"));
				}
				else
				{
					Reply.HttpCode = Response->GetResponseCode();
					if (Reply.HttpCode != 200) { Reply.Error = FString::Printf(TEXT("HTTP %d: %s"), Reply.HttpCode, *Clip(Response->GetContentAsString())); }
					else if (Pending.Path == TEXT("/chat/completions"))
					{
						ParseBody(Response->GetContentAsString(), Reply);
						if (Reply.bOk && !Constrained.IsEmpty() && Reply.ToolCalls.Num() == 0 && !Reply.Content.IsEmpty())   // 格式约束的回答在正文里：当成那个工具的调用
						{
							FXWLLMToolCall& Call = Reply.ToolCalls.AddDefaulted_GetRef();
							Call.Name = Constrained;
							Call.Arguments = Reply.Content;
						}
					}
					else { Reply.RawBody = Response->GetContentAsString(); Reply.bOk = true; }   // 嵌入：调用方自己解析
				}
				Pump();
				Pending.OnDone(Reply);
			});
		Request->ProcessRequest();
	}

	void Enqueue(FPending&& Pending, bool bUrgent)
	{
		TArray<FPending>& Q = QueueOf(Pending.Backend);
		if (bUrgent) { Q.Insert(MoveTemp(Pending), 0); } else { Q.Add(MoveTemp(Pending)); }
	}

	/** 有空位就从队头发（两边各自） */
	void Pump()
	{
		for (int32 I = 0; I < (int32)EXWModelBackend::Num; ++I)
		{
			const EXWModelBackend B = (EXWModelBackend)I;
			while (QueueOf(B).Num() > 0 && InFlightOf(B) < MaxConcurrentOf(B))
			{
				FPending Next = MoveTemp(QueueOf(B)[0]);
				QueueOf(B).RemoveAt(0);
				Start(MoveTemp(Next));
			}
		}
	}

	/** 实际走哪边：想走的那边不能用就换；排队到 OverflowQueue、另一边更空就挪（N8 乙） */
	bool Route(EXWModelBackend Preferred, EXWModelBackend& Out)
	{
		const EXWModelBackend Alt = Other(Preferred);
		if (!IsBackendAvailable(Preferred))
		{
			if (Preferred == EXWModelBackend::Local && !UserOptions().bLocalToOnline) { return false; }   // 没有本地模型：个人的事交给规则兜底（L8b-8 玩家设置）
			Out = Alt;
			return IsBackendAvailable(Alt);
		}
		Out = Preferred;
		const int32 Mine = QueueOf(Preferred).Num() + InFlightOf(Preferred) - MaxConcurrentOf(Preferred);
		const int32 Theirs = QueueOf(Alt).Num() + InFlightOf(Alt) - MaxConcurrentOf(Alt);
		if (Mine >= GetConfig().OverflowQueue && Theirs < Mine && IsBackendAvailable(Alt)) { Out = Alt; }
		return true;
	}
}

const FXWLLMConfig& GetConfig()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("LLM"), Errors);
	}
	return Storage();
}

FString GetKeyFilePath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("LLM.ini")));
}

FString SaveApiKey(const FString& Key)
{
	const FString Clean = Key.TrimStartAndEnd();
	if (Clean.IsEmpty()) { return XWText::Str(TEXT("Settings.KeyEmpty")); }
	if (Clean.Contains(TEXT("\n")) || Clean.Contains(TEXT("\r"))) { return XWText::Str(TEXT("Settings.KeyNewline")); }
	const FString Path = GetKeyFilePath();
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *Path);   // 没有文件就从空的开始
	bool bWritten = false;
	for (FString& Raw : Lines)
	{
		const FString Line = Raw.TrimStartAndEnd();
		if (Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#"))) { continue; }
		FString Name, Value;
		if (!Line.Split(TEXT("="), &Name, &Value) || Name.TrimStartAndEnd() != TEXT("ApiKey")) { continue; }
		Raw = bWritten ? FString() : TEXT("ApiKey=") + Clean;   // 只留一行，FindApiKey 认第一行
		bWritten = true;
	}
	if (!bWritten) { Lines.Add(TEXT("ApiKey=") + Clean); }
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), /*Tree*/ true);
	if (!FFileHelper::SaveStringArrayToFile(Lines, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { return XWText::Str(TEXT("Settings.KeyWriteFailed")); }
	UE_LOG(LogTemp, Display, TEXT("[XW.LLM] Key written to %s (content not printed)"), *Path);
	return FString();
}

bool IsEnvKeySource(const FString& Where)
{
	return Where == KeyEnv;
}

FString FindApiKey(FString& OutWhere)
{
	OutWhere.Reset();
	const FString FromEnv = FPlatformMisc::GetEnvironmentVariable(KeyEnv).TrimStartAndEnd();
	if (!FromEnv.IsEmpty())
	{
		OutWhere = KeyEnv;   // 来源 = 环境变量名（IsEnvKeySource 认它）
		return FromEnv;
	}
	// 每次现读：改了文件不用重开编辑器（环境变量要重开才看得到）
	const FString Path = GetKeyFilePath();
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) { return FString(); }
	for (const FString& Raw : Lines)
	{
		const FString Line = Raw.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#"))) { continue; }
		FString Name, Value;
		if (!Line.Split(TEXT("="), &Name, &Value)) { continue; }
		if (Name.TrimStartAndEnd() == TEXT("ApiKey") && !Value.TrimStartAndEnd().IsEmpty())
		{
			OutWhere = Path;
			return Value.TrimStartAndEnd();
		}
	}
	return FString();
}

TSharedPtr<FJsonValue> MakeMessage(const FString& Role, const FString& Content)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("role"), Role);
	O->SetStringField(TEXT("content"), Content);
	return MakeShared<FJsonValueObject>(O);
}

TSharedPtr<FJsonValue> MakeTool(const FString& Name, const FString& Description, const TSharedRef<FJsonObject>& Parameters)
{
	const TSharedRef<FJsonObject> Fn = MakeShared<FJsonObject>();
	Fn->SetStringField(TEXT("name"), Name);
	Fn->SetStringField(TEXT("description"), Description);
	Fn->SetObjectField(TEXT("parameters"), Parameters);
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("type"), TEXT("function"));
	O->SetObjectField(TEXT("function"), Fn);
	return MakeShared<FJsonValueObject>(O);
}

void SendChat(const TArray<TSharedPtr<FJsonValue>>& Messages, const TArray<TSharedPtr<FJsonValue>>& Tools, TFunction<void(const FXWLLMReply&)> OnDone)
{
	SendChatVia(EXWModelBackend::Online, /*bUrgent*/ false, Messages, Tools, MoveTemp(OnDone));
}

void SetUserOptions(const FXWLLMUserOptions& Options)
{
	GetConfig();   // 先读表，表里的地址才在
	UserOptions() = Options;
	ApplyEndpoints();
}

const FXWLLMUserOptions& GetUserOptions() { return UserOptions(); }

bool IsBackendAvailable(EXWModelBackend Backend)
{
	const FXWLLMConfig& Config = GetConfig();
	if (!Config.bValid) { return false; }
	if (Backend == EXWModelBackend::Local && UserOptions().Use == EXWModelUse::OnlineOnly) { return false; }
	if (Backend == EXWModelBackend::Online && UserOptions().Use == EXWModelUse::LocalOnly) { return false; }
	if (Backend == EXWModelBackend::Local) { return !Config.LocalEndpoint.IsEmpty() && !Config.LocalModel.IsEmpty(); }
	FString Where;
	return !Config.Endpoint.IsEmpty() && !FindApiKey(Where).IsEmpty();
}

void SendChatVia(EXWModelBackend Preferred, bool bUrgent, const TArray<TSharedPtr<FJsonValue>>& Messages, const TArray<TSharedPtr<FJsonValue>>& Tools, TFunction<void(const FXWLLMReply&)> OnDone)
{
	const FXWLLMConfig& Config = GetConfig();
	FXWLLMReply Fail;
	if (!Config.bValid) { Fail.Error = FString::Printf(TEXT("%s has errors; see the Error lines in the log"), File); OnDone(Fail); return; }
	EXWModelBackend B;
	if (!Route(Preferred, B)) { Fail.Error = TEXT("No model backend available (no API key and no local endpoint)"); OnDone(Fail); return; }

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetArrayField(TEXT("messages"), Messages);
	if (Tools.Num() > 0) { Body->SetArrayField(TEXT("tools"), Tools); }

	FPending Pending;
	Pending.Body = Body;
	Pending.Backend = B;
	Pending.OnDone = MoveTemp(OnDone);
	Pending.EnqueuedAt = FPlatformTime::Seconds();
	Enqueue(MoveTemp(Pending), bUrgent);
	Pump();
}

void Embed(const TArray<FString>& Texts, TFunction<void(bool bOk, const TArray<TArray<float>>& Vectors)> OnDone)
{
	const FXWLLMConfig& Config = GetConfig();
	if (!Config.bValid || Config.EmbedModel.IsEmpty() || Config.LocalEndpoint.IsEmpty() || Texts.Num() == 0) { OnDone(false, {}); return; }
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("model"), Config.EmbedModel);
	TArray<TSharedPtr<FJsonValue>> Input;
	for (const FString& T : Texts) { Input.Add(MakeShared<FJsonValueString>(T)); }
	Body->SetArrayField(TEXT("input"), Input);
	FPending Pending;
	Pending.Body = Body;
	Pending.Path = TEXT("/embeddings");
	Pending.Backend = EXWModelBackend::Local;
	Pending.bMayFallBack = false;
	Pending.EnqueuedAt = FPlatformTime::Seconds();
	const int32 Count = Texts.Num();
	Pending.OnDone = [OnDone = MoveTemp(OnDone), Count](const FXWLLMReply& Reply)
	{
		TArray<TArray<float>> Vectors;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Data = nullptr;
		if (Reply.bOk && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply.RawBody), Root) && Root.IsValid() && Root->TryGetArrayField(TEXT("data"), Data))
		{
			for (const TSharedPtr<FJsonValue>& D : *Data)
			{
				const TSharedPtr<FJsonObject> O = D->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* E = nullptr;
				if (!O.IsValid() || !O->TryGetArrayField(TEXT("embedding"), E)) { continue; }
				TArray<float>& V = Vectors.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& X : *E) { V.Add((float)X->AsNumber()); }
			}
		}
		const bool bOk = Vectors.Num() == Count;
		if (!bOk && Reply.bOk) { UE_LOG(LogTemp, Warning, TEXT("[XW.LLM] embeddings reply had %d vectors for %d texts"), Vectors.Num(), Count); }
		OnDone(bOk, bOk ? Vectors : TArray<TArray<float>>());
	};
	Enqueue(MoveTemp(Pending), /*bUrgent*/ false);
	Pump();
}

FString FindToolArguments(const FXWLLMReply& Reply, const FString& ToolName, const FString& RequiredField)
{
	for (const FXWLLMToolCall& Call : Reply.ToolCalls)
	{
		if (Call.Name == ToolName && !Call.Arguments.IsEmpty()) { return Call.Arguments; }
	}
	// 没调用工具：glm-4-flash 常把同样的 JSON 写进正文
	const int32 First = Reply.Content.Find(TEXT("{"));
	const int32 Last = Reply.Content.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	if (First == INDEX_NONE || Last <= First) { return FString(); }
	const FString Text = Reply.Content.Mid(First, Last - First + 1);
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || (!RequiredField.IsEmpty() && !Root->HasField(RequiredField))) { return FString(); }
	return Text;
}

namespace
{
	bool& Enabled() { static bool b = false; return b; }
}

bool IsEnabled() { return Enabled(); }

void SetEnabled(bool bEnabled) { Enabled() = bEnabled; }

int32 NumInFlight() { return InFlightOf(EXWModelBackend::Online) + InFlightOf(EXWModelBackend::Local); }

int32 NumQueued() { return QueueOf(EXWModelBackend::Online).Num() + QueueOf(EXWModelBackend::Local).Num(); }

int32 NumInFlightOf(EXWModelBackend Backend) { return InFlightOf(Backend); }

int32 NumQueuedOf(EXWModelBackend Backend) { return QueueOf(Backend).Num(); }

} // namespace XWLLM
