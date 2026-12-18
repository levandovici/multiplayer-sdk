#include "MultiplayerJson.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace
{
	FString SerializeObject(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ParseObject(const FString& Body)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
		{
			return nullptr;
		}
		return Object;
	}

	// Null-tolerant scalar reads mirroring the C++ SDK models.
	FString OptString(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return FString();
		FString Out;
		if (Object->TryGetStringField(Field, Out)) return Out;
		return FString();
	}

	void FillError(bool& bSuccess, FString& Error, const TSharedPtr<FJsonObject>& Object)
	{
		bSuccess = false;
		Error.Reset();
		if (!Object.IsValid())
		{
			Error = TEXT("invalid response");
			return;
		}
		Object->TryGetBoolField(TEXT("success"), bSuccess);
		FString ParsedError;
		if (Object->TryGetStringField(TEXT("error"), ParsedError))
		{
			Error = ParsedError;
		}
	}
}

namespace MichitaiMultiplayerJson
{
	FString SerializeRegisterRequest(const FString& PlayerName)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("player_name"), PlayerName);
		return SerializeObject(Object);
	}

	FString SerializeAnalyticsBatch(const TArray<FMultiplayerAnalyticsEvent>& Events, const FString& BatchId)
	{
		if (Events.Num() < 1 || Events.Num() > 25 || !MichitaiMultiplayer::IsValidV4Guid(BatchId))
		{
			return FString();
		}
		TArray<TSharedPtr<FJsonValue>> JsonEvents;
		JsonEvents.Reserve(Events.Num());
		for (const FMultiplayerAnalyticsEvent& Event : Events)
		{
			if (!MichitaiMultiplayer::IsValidV4Guid(Event.EventId) || !MichitaiMultiplayer::IsValidV4Guid(Event.SessionId))
			{
				return FString();
			}
			TSharedPtr<FJsonObject> Properties = MakeShared<FJsonObject>();
			Properties->SetStringField(TEXT("platform"), TEXT("desktop"));

			TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("event_id"), Event.EventId);
			Item->SetStringField(TEXT("session_id"), Event.SessionId);
			Item->SetStringField(TEXT("name"), MichitaiMultiplayer::AnalyticsEventWireName(Event.Name));
			Item->SetStringField(TEXT("occurred_at"), MichitaiMultiplayer::FormatUtcTimestamp(Event.OccurredAt));
			Item->SetObjectField(TEXT("properties"), Properties);
			JsonEvents.Add(MakeShared<FJsonValueObject>(Item));
		}
		TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("schema"), 1);
		Root->SetStringField(TEXT("batch_id"), BatchId);
		Root->SetArrayField(TEXT("events"), JsonEvents);
		return SerializeObject(Root);
	}

	FMultiplayerRegisterResult ParseRegisterResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRegisterResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		bool bSuccess = false;
		FString Error;
		FillError(bSuccess, Error, Object);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
		if (!Object.IsValid()) return Result;

		int32 PlayerId = 0;
		if (Object->TryGetNumberField(TEXT("player_id"), PlayerId)) Result.PlayerId = PlayerId;
		Result.PlayerToken = OptString(Object, TEXT("private_key"));
		Result.PlayerName = OptString(Object, TEXT("player_name"));
		Result.PlayerTag = OptString(Object, TEXT("player_tag"));
		Result.Account = OptString(Object, TEXT("account"));
		Result.Auth = OptString(Object, TEXT("auth"));
		return Result;
	}

	FMultiplayerAuthResult ParseAuthResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerAuthResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		bool bSuccess = false;
		FString Error;
		FillError(bSuccess, Error, Object);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
		if (!Object.IsValid()) return Result;

		const TSharedPtr<FJsonObject>* Player = nullptr;
		if (Object->TryGetObjectField(TEXT("player"), Player) && Player && Player->IsValid())
		{
			const TSharedPtr<FJsonObject>& P = *Player;
			int32 Id = 0;
			if (P->TryGetNumberField(TEXT("id"), Id)) Result.Player.PlayerId = Id;
			int32 GameId = 0;
			if (P->TryGetNumberField(TEXT("game_id"), GameId)) Result.Player.GameId = GameId;
			Result.Player.PlayerName = OptString(P, TEXT("player_name"));
			Result.Player.PlayerTag = OptString(P, TEXT("player_tag"));
			Result.Player.LastLogin = OptString(P, TEXT("last_login"));
			Result.Player.SteamId = OptString(P, TEXT("steam_id"));
			Result.Player.GooglePlayerId = OptString(P, TEXT("google_player_id"));
			bool bOnline = false;
			if (P->TryGetBoolField(TEXT("is_online"), bOnline)) Result.Player.bIsOnline = bOnline;
			const TSharedPtr<FJsonObject>* Data = nullptr;
			if (P->TryGetObjectField(TEXT("player_data"), Data) && Data && Data->IsValid())
			{
				Result.Player.PlayerDataJson = SerializeObject(*Data);
			}
		}
		return Result;
	}

	FMultiplayerSimpleResult ParseSimpleResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerSimpleResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		bool bSuccess = false;
		FString Error;
		FillError(bSuccess, Error, Object);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
		Result.Message = OptString(Object, TEXT("message"));
		return Result;
	}

	FMultiplayerTimeResult ParseTimeResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerTimeResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		bool bSuccess = false;
		FString Error;
		FillError(bSuccess, Error, Object);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
		if (!Object.IsValid()) return Result;

		Result.Utc = OptString(Object, TEXT("utc"));
		Result.Readable = OptString(Object, TEXT("readable"));
		double Timestamp = 0;
		if (Object->TryGetNumberField(TEXT("timestamp"), Timestamp)) Result.Timestamp = static_cast<int64>(Timestamp);
		return Result;
	}

	FMultiplayerBatchReceipt ParseBatchReceipt(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerBatchReceipt Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		bool bSuccess = false;
		FString Error;
		FillError(bSuccess, Error, Object);
		Result.bSuccess = bSuccess;
		Result.Error = Error;
		if (!Object.IsValid()) return Result;

		int32 Accepted = 0;
		if (Object->TryGetNumberField(TEXT("accepted"), Accepted)) Result.Accepted = Accepted;
		int32 Duplicates = 0;
		if (Object->TryGetNumberField(TEXT("duplicates"), Duplicates)) Result.Duplicates = Duplicates;
		Result.RequestId = OptString(Object, TEXT("request_id"));
		return Result;
	}
}
