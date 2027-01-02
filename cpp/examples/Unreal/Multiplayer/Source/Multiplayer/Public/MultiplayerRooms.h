// Room REST surface for the pilot-critical operations: create, join, leave,
// current state, action send and action poll. Field names mirror the wire
// contract exactly; request_data payloads stay raw JSON strings so games do
// not lose shape through typed mapping. Operation ids are the server-side
// idempotency keys: retrying an ambiguous mutation must reuse the identical
// key and body, never mint a fresh one.

#pragma once

#include "CoreMinimal.h"
#include "MultiplayerRooms.generated.h"

UENUM(BlueprintType)
enum class EMultiplayerRoomTarget : uint8
{
	All UMETA(DisplayName = "all"),
	Host UMETA(DisplayName = "host"),
	Others UMETA(DisplayName = "others"),
	Specific UMETA(DisplayName = "specific")
};

/** Result of POST /api/core/game_room.php/create. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomCreateResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RoomId;
	/** Invite token — players joining by token bypass the password. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString JoinToken;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bIsHost = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bRealtime = false;
};

/** Result of POST /api/core/game_room.php/{roomId}/join. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomJoinResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RoomId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bIsHost = false;
};

/** Result of POST /api/core/game_room.php/leave and similarly shaped calls. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomLeaveResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
};

/** Result of GET /api/core/game_room.php/current — the room object stays raw JSON. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerCurrentRoomResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bInRoom = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RoomId;
	/** Raw room JSON document as returned by the server. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RoomJson;
};

/** One player update delivered by POST /api/core/game_room.php/updates/poll. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomUpdate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString UpdateId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Type;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 FromPlayerId = 0;
	/** Raw data JSON document the sender submitted (re-serialized losslessly). */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString DataJson;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString CreatedAt;
};

/** Result of POST /api/core/game_room.php/updates. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomUpdatesResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 UpdatesSent = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") TArray<FString> UpdateIds;
	/** Player ids the update was delivered to. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") TArray<int32> TargetPlayerIds;
};

/** Result of POST /api/core/game_room.php/updates/poll. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRoomPollResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") TArray<FMultiplayerRoomUpdate> Updates;
	/** Cursor to pass as last_update on the next poll. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString LastUpdate;
};

namespace MichitaiMultiplayerRooms
{
	MULTIPLAYER_API FString SerializeRoomCreate(const FString& RoomName, int32 MaxPlayers, bool bRealtime, bool bHostSwitch, const FString& OperationId);
	MULTIPLAYER_API FString SerializeRoomJoin(const FString& JoinToken, const FString& OperationId);
	MULTIPLAYER_API FString SerializeUpdateSend(const FString& Type, const FString& DataJson,
		const FString& TargetPlayers, const FString& OperationId);
	MULTIPLAYER_API FString SerializeUpdatePoll(const FString& FromPlayers, const FString& LastUpdate);
	MULTIPLAYER_API FString TargetToString(EMultiplayerRoomTarget Target);

	MULTIPLAYER_API FMultiplayerRoomCreateResult ParseRoomCreateResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FMultiplayerRoomJoinResult ParseRoomJoinResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FMultiplayerRoomLeaveResult ParseRoomLeaveResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FMultiplayerCurrentRoomResult ParseCurrentRoomResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FMultiplayerRoomUpdatesResult ParseUpdatesSendResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FMultiplayerRoomPollResult ParseRoomPollResponse(const FString& Body, int32 HttpStatus);
}
