#include "MultiplayerRooms.h"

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

	// Embed a raw caller-supplied JSON document as a nested object without
	// re-shaping it. Returns false when the document does not parse as an object.
	bool SetRawObjectField(const TSharedPtr<FJsonObject>& Object, const FString& Field, const FString& RawJson)
	{
		if (RawJson.IsEmpty())
		{
			Object->SetObjectField(Field, MakeShared<FJsonObject>());
			return true;
		}
		const TSharedPtr<FJsonObject> Nested = ParseObject(RawJson);
		if (!Nested.IsValid()) return false;
		Object->SetObjectField(Field, Nested);
		return true;
	}
}

namespace MichitaiMultiplayerRooms
{
	FString TargetToString(EMultiplayerRoomTarget Target)
	{
		switch (Target)
		{
		case EMultiplayerRoomTarget::Host: return TEXT("host");
		case EMultiplayerRoomTarget::Others: return TEXT("others");
		case EMultiplayerRoomTarget::Specific: return TEXT("specific");
		case EMultiplayerRoomTarget::All:
		default: return TEXT("all");
		}
	}

	FString SerializeRoomCreate(const FString& RoomName, int32 MaxPlayers, bool bRealtime, bool bHostSwitch, const FString& OperationId)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("room_name"), RoomName);
		Object->SetNumberField(TEXT("max_players"), MaxPlayers);
		Object->SetBoolField(TEXT("realtime"), bRealtime);
		Object->SetBoolField(TEXT("host_switch"), bHostSwitch);
		if (!OperationId.IsEmpty())
		{
			Object->SetStringField(TEXT("operation_id"), OperationId);
		}
		return SerializeObject(Object);
	}

	FString SerializeRoomJoin(const FString& JoinToken, const FString& OperationId)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		if (!JoinToken.IsEmpty())
		{
			Object->SetStringField(TEXT("join_token"), JoinToken);
		}
		if (!OperationId.IsEmpty())
		{
			Object->SetStringField(TEXT("operation_id"), OperationId);
		}
		return SerializeObject(Object);
	}

	FString SerializeUpdateSend(const FString& Type, const FString& DataJson,
		const FString& TargetPlayers, const FString& OperationId)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("type"), Type);
		// The json (non-unity) contract carries data as a nested object.
		if (!SetRawObjectField(Object, TEXT("data"), DataJson))
		{
			return FString();
		}
		Object->SetStringField(TEXT("target_players"), TargetPlayers.IsEmpty() ? TEXT("all") : TargetPlayers);
		if (!OperationId.IsEmpty())
		{
			Object->SetStringField(TEXT("operation_id"), OperationId);
		}
		return SerializeObject(Object);
	}

	FString SerializeUpdatePoll(const FString& FromPlayers, const FString& LastUpdate)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("from_players"), FromPlayers.IsEmpty() ? TEXT("all") : FromPlayers);
		if (!LastUpdate.IsEmpty())
		{
			Object->SetStringField(TEXT("last_update"), LastUpdate);
		}
		return SerializeObject(Object);
	}

	FMultiplayerRoomCreateResult ParseRoomCreateResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRoomCreateResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;
		Result.RoomId = OptString(Object, TEXT("room_id"));
		Result.JoinToken = OptString(Object, TEXT("join_token"));
		Object->TryGetBoolField(TEXT("is_host"), Result.bIsHost);
		Object->TryGetBoolField(TEXT("realtime"), Result.bRealtime);
		return Result;
	}

	FMultiplayerRoomJoinResult ParseRoomJoinResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRoomJoinResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;
		Result.RoomId = OptString(Object, TEXT("room_id"));
		Object->TryGetBoolField(TEXT("is_host"), Result.bIsHost);
		return Result;
	}

	FMultiplayerRoomLeaveResult ParseRoomLeaveResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRoomLeaveResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		return Result;
	}

	FMultiplayerCurrentRoomResult ParseCurrentRoomResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerCurrentRoomResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;
		const TSharedPtr<FJsonObject>* Room = nullptr;
		if (Object->TryGetObjectField(TEXT("room"), Room) && Room != nullptr && (*Room).IsValid())
		{
			Result.bInRoom = true;
			Result.RoomId = OptString(*Room, TEXT("room_id"));
			Result.RoomJson = SerializeObject(*Room);
		}
		return Result;
	}

	FMultiplayerRoomUpdatesResult ParseUpdatesSendResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRoomUpdatesResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;
		double Sent = 0.0;
		if (Object->TryGetNumberField(TEXT("updates_sent"), Sent))
		{
			Result.UpdatesSent = static_cast<int32>(Sent);
		}
		const TArray<TSharedPtr<FJsonValue>>* Ids = nullptr;
		if (Object->TryGetArrayField(TEXT("update_ids"), Ids) && Ids != nullptr)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Ids)
			{
				if (Value.IsValid() && Value->Type == EJson::String)
				{
					Result.UpdateIds.Add(Value->AsString());
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Targets = nullptr;
		if (Object->TryGetArrayField(TEXT("target_players_ids"), Targets) && Targets != nullptr)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Targets)
			{
				if (Value.IsValid() && Value->Type == EJson::Number)
				{
					Result.TargetPlayerIds.Add(static_cast<int32>(Value->AsNumber()));
				}
			}
		}
		return Result;
	}

	FMultiplayerRoomPollResult ParseRoomPollResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRoomPollResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;
		Result.LastUpdate = OptString(Object, TEXT("last_update"));
		const TArray<TSharedPtr<FJsonValue>>* Updates = nullptr;
		if (!Object->TryGetArrayField(TEXT("updates"), Updates) || Updates == nullptr) return Result;
		for (const TSharedPtr<FJsonValue>& Value : *Updates)
		{
			if (!Value.IsValid() || Value->Type != EJson::Object) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			FMultiplayerRoomUpdate Update;
			Update.UpdateId = OptString(Item, TEXT("update_id"));
			Update.Type = OptString(Item, TEXT("type"));
			double FromId = 0.0;
			if (Item->TryGetNumberField(TEXT("from_player_id"), FromId))
			{
				Update.FromPlayerId = static_cast<int32>(FromId);
			}
			Update.CreatedAt = OptString(Item, TEXT("created_at"));
			const TSharedPtr<FJsonObject>* Data = nullptr;
			if (Item->TryGetObjectField(TEXT("data"), Data) && Data != nullptr && (*Data).IsValid())
			{
				Update.DataJson = SerializeObject(*Data);
			}
			Result.Updates.Add(Update);
		}
		return Result;
	}
}
