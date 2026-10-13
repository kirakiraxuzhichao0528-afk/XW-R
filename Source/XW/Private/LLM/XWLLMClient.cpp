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
			else if (Key == TEXT("RequestsPerTurn")) { XWData::ParseInt(T, Row, ValueCol, Out.RequestsPerTurn, OutErrors); }
			else if (Key == TEXT("GovernorsPerRequest")) { XWData::ParseInt(T, Row, ValueCol, Out.GovernorsPerRequest, OutErrors); }
			else if (Key == TEXT("GovernorInterval")) { XWData::ParseInt(T, Row, ValueCol, Out.GovernorInterval, OutErrors); }
			else if (Key == TEXT("QuestionsPerRequest")) { XWData::ParseInt(T, Row, ValueCol, Out.QuestionsPerRequest, OutErrors); }
			else if (Key == TEXT("RequestsPerCiv")) { XWData::ParseInt(T, Row, ValueCol, Out.RequestsPerCiv, OutErrors); }
			else if (Key == TEXT("RetryEmpty")) { int32 V = 1; XWData::ParseInt(T, Row, ValueCol, V, OutErrors); Out.bRetryEmpty = V != 0; }
			else if (Key == TEXT("DiplomacyPeriod")) { XWData::ParseInt(T, Row, ValueCol, Out.DiplomacyPeriod, OutErrors); }
			else if (Key == TEXT("DiplomacyEvents")) { XWData::SplitList(Value, Out.DiplomacyEvents); }
			else if (Key == TEXT("CityEvents")) { XWData::SplitList(Value, Out.CityEvents); }
			else if (Key == TEXT("DirectionPeriod")) { XWData::ParseInt(T, Row, ValueCol, Out.DirectionPeriod, OutErrors); }
			else if (Key == TEXT("DirectionOffset")) { XWData::ParseInt(T, Row, ValueCol, Out.DirectionOffset, OutErrors); }
			else if (Key == TEXT("WaitBudgetSeconds")) { XWData::ParseFloat(T, Row, ValueCol, Out.WaitBudgetSeconds, OutErrors); }
			else if (Key == TEXT("EstimatedSeconds")) { XWData::ParseFloat(T, Row, ValueCol, Out.EstimatedSeconds, OutErrors); }
			else if (Key == TEXT("BattlesPerRequest")) { XWData::ParseInt(T, Row, ValueCol, Out.BattlesPerRequest, OutErrors); }
			else if (Key == TEXT("EliteIdlePeriod")) { XWData::ParseInt(T, Row, ValueCol, Out.EliteIdlePeriod, OutErrors); }
			else if (Key == TEXT("ElitesPerRequest")) { XWData::ParseInt(T, Row, ValueCol, Out.ElitesPerRequest, OutErrors); }
			else if (Key == TEXT("StoriesPerRequest")) { XWData::ParseInt(T, Row, ValueCol, Out.StoriesPerRequest, OutErrors); }
			else { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" unknown setting: ") + Key); }
		}
		for (const TCHAR* Key : { TEXT("Endpoint"), TEXT("Model"), TEXT("TimeoutSeconds"), TEXT("MaxConcurrent"), TEXT("RequestsPerTurn"), TEXT("GovernorsPerRequest"), TEXT("DiplomacyPeriod"), TEXT("DiplomacyEvents"), TEXT("CityEvents"), TEXT("DirectionPeriod"), TEXT("DirectionOffset"), TEXT("WaitBudgetSeconds"), TEXT("EstimatedSeconds"), TEXT("BattlesPerRequest"), TEXT("EliteIdlePeriod"), TEXT("ElitesPerRequest"), TEXT("GovernorInterval"), TEXT("QuestionsPerRequest"), TEXT("RequestsPerCiv"), TEXT("RetryEmpty") })
		{
			if (!Seen.Contains(Key)) { OutErrors.Add(FString::Printf(TEXT("%s missing setting %s"), File, Key)); }
		}
		if (Out.TimeoutSeconds <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s TimeoutSeconds must be > 0"), File)); }
		if (Out.MaxConcurrent < 1) { OutErrors.Add(FString::Printf(TEXT("%s MaxConcurrent must be >= 1"), File)); }
		if (Out.DiplomacyPeriod < 1) { OutErrors.Add(FString::Printf(TEXT("%s DiplomacyPeriod must be >= 1"), File)); }
		if (Out.DirectionPeriod < 1) { OutErrors.Add(FString::Printf(TEXT("%s DirectionPeriod must be >= 1"), File)); }
		if (Out.WaitBudgetSeconds <= 0.0f || Out.EstimatedSeconds <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s WaitBudgetSeconds and EstimatedSeconds must be > 0"), File)); }
		if (Out.RequestsPerTurn < 1) { OutErrors.Add(FString::Printf(TEXT("%s RequestsPerTurn must be >= 1"), File)); }
		Out.bValid = OutErrors.Num() == ErrorsBefore;
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("LLM"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	/** 排队中的一次调用 */
	struct FPending
	{
		FString Body;
		TFunction<void(const FXWLLMReply&)> OnDone;
		double EnqueuedAt = 0.0;
	};

	TArray<FPending>& Queue() { static TArray<FPending> Q; return Q; }
	int32& InFlight() { static int32 N = 0; return N; }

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

	/** 真正发出一次（已经出队） */
	void Start(FPending Pending)
	{
		const FXWLLMConfig& Config = GetConfig();
		FString Where;
		const FString Key = FindApiKey(Where);
		const double Now = FPlatformTime::Seconds();
		if (Key.IsEmpty())   // 排队期间密钥被删了
		{
			FXWLLMReply Reply;
			Reply.Error = TEXT("no API key configured");
			Reply.QueuedSeconds = Now - Pending.EnqueuedAt;
			Pending.OnDone(Reply);
			return;
		}
		++InFlight();
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
		FString Url = Config.Endpoint;
		Url.RemoveFromEnd(TEXT("/"));
		Request->SetURL(Url + TEXT("/chat/completions"));
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Key);
		Request->SetContentAsString(Pending.Body);
		Request->SetTimeout(Config.TimeoutSeconds);
		const double QueuedSeconds = Now - Pending.EnqueuedAt;
		Request->OnProcessRequestComplete().BindLambda(
			[OnDone = MoveTemp(Pending.OnDone), Now, QueuedSeconds](FHttpRequestPtr Req, FHttpResponsePtr Response, bool bConnected)
			{
				FXWLLMReply Reply;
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
					else { ParseBody(Response->GetContentAsString(), Reply); }
				}
				--InFlight();
				Pump();
				OnDone(Reply);
			});
		Request->ProcessRequest();
	}

	/** 有空位就从队头发 */
	void Pump()
	{
		while (Queue().Num() > 0 && InFlight() < FMath::Max(1, GetConfig().MaxConcurrent))
		{
			FPending Next = MoveTemp(Queue()[0]);
			Queue().RemoveAt(0);
			Start(MoveTemp(Next));
		}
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
	const FXWLLMConfig& Config = GetConfig();
	FXWLLMReply Fail;
	FString Where;
	if (!Config.bValid) { Fail.Error = FString::Printf(TEXT("%s has errors; see the Error lines in the log"), File); OnDone(Fail); return; }
	if (FindApiKey(Where).IsEmpty()) { Fail.Error = TEXT("No API key configured"); OnDone(Fail); return; }

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("model"), Config.Model);
	Body->SetArrayField(TEXT("messages"), Messages);
	if (Tools.Num() > 0) { Body->SetArrayField(TEXT("tools"), Tools); }

	FPending Pending;
	Pending.Body = ToJsonString(Body);
	Pending.OnDone = MoveTemp(OnDone);
	Pending.EnqueuedAt = FPlatformTime::Seconds();
	Queue().Add(MoveTemp(Pending));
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
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->HasField(RequiredField)) { return FString(); }
	return Text;
}

namespace
{
	bool& Enabled() { static bool b = false; return b; }
}

bool IsEnabled() { return Enabled(); }

void SetEnabled(bool bEnabled) { Enabled() = bEnabled; }

int32 NumInFlight() { return InFlight(); }

int32 NumQueued() { return Queue().Num(); }

} // namespace XWLLM
