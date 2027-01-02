// Typed payloads for the Michitai Multiplayer REST contract.
// Field names mirror the C++ SDK models (snake_case wire names documented
// per field); arbitrary nested JSON the server allows (player_data) stays a
// raw JSON string so games do not lose data through lossy typed mapping.
// GUIDs are lowercase hyphenated RFC-4122 v4 strings — FGuid is not reflected
// to Blueprint and its raw bits do not guarantee the v4 shape the server
// requires, so generation goes through MichitaiMultiplayer::NewV4Guid().

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MultiplayerTypes.generated.h"

/** Analytics event names accepted by POST /api/module/analytics/batch. */
UENUM(BlueprintType)
enum class EMultiplayerEventName : uint8
{
	SessionStarted UMETA(DisplayName = "session_started"),
	SessionEnded UMETA(DisplayName = "session_ended"),
	TutorialStarted UMETA(DisplayName = "tutorial_started"),
	TutorialCompleted UMETA(DisplayName = "tutorial_completed"),
	LevelStarted UMETA(DisplayName = "level_started"),
	LevelCompleted UMETA(DisplayName = "level_completed"),
	RoomJoined UMETA(DisplayName = "room_joined"),
	RoomLeft UMETA(DisplayName = "room_left"),
	MatchStarted UMETA(DisplayName = "match_started"),
	MatchEnded UMETA(DisplayName = "match_ended")
};

/** One durable analytics event. IDs are v4-shaped lowercase hyphenated GUIDs. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerAnalyticsEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Multiplayer")
	EMultiplayerEventName Name = EMultiplayerEventName::SessionStarted;

	/** UTC time of the event. The server accepts at most 24h late / 5min future. */
	UPROPERTY(BlueprintReadWrite, Category = "Multiplayer")
	FDateTime OccurredAt;

	/** Stable per game session; reuse one value for every event of a session. */
	UPROPERTY(BlueprintReadWrite, Category = "Multiplayer")
	FString SessionId;

	/** Unique per event; retries of the same event reuse the same id. */
	UPROPERTY(BlueprintReadWrite, Category = "Multiplayer")
	FString EventId;
};

/** Player record as returned inside authentication and similar responses. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerPlayerInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 PlayerId = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerName;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 GameId = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bIsOnline = false;
	/** Public friend tag ("#XXXXXXXX"). */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerTag;
	/** Raw player_data JSON document; empty when the player has none. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerDataJson;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString LastLogin;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString SteamId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString GooglePlayerId;
};

/** Result of guest player registration. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRegisterResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 PlayerId = 0;
	/** X-Game-Player-Token — store it for later player calls. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerToken;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerName;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString PlayerTag;
	/** "created" or "existing". */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Account;
	/** "guest", "steam" or "google_play". */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Auth;
};

/** Result of authenticating a stored player token. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerAuthResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FMultiplayerPlayerInfo Player;
};

/** Result of a player heartbeat or similarly shaped success-only call. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerSimpleResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Message;
};

/** Result of the server time read. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerTimeResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Utc;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int64 Timestamp = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Readable;
};

/** Committed receipt of a durable analytics batch (HTTP 202). */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerBatchReceipt
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 Accepted = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 Duplicates = 0;
	/** 32-hex receipt id; replaying the batch must return the same receipt. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RequestId;
};

namespace MichitaiMultiplayer
{
	/** Fresh lowercase hyphenated GUID with RFC-4122 v4 version/variant bits
	 *  forced, matching the server batch pattern. */
	MULTIPLAYER_API FString NewV4Guid();

	/** True when the value matches the server GUID shape exactly. */
	MULTIPLAYER_API bool IsValidV4Guid(const FString& Value);

	/** RFC-3339 UTC second-precision timestamp ("YYYY-MM-DDTHH:MM:SSZ"). */
	MULTIPLAYER_API FString FormatUtcTimestamp(const FDateTime& Timestamp);

	/** Wire name for an analytics event enum value. */
	MULTIPLAYER_API const TCHAR* AnalyticsEventWireName(EMultiplayerEventName Name);
}

/** ID and event construction helpers for Blueprint and C++ callers. */
UCLASS()
class MULTIPLAYER_API UMultiplayerLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Fresh v4-shaped GUID acceptable as batch, session or event id. */
	UFUNCTION(BlueprintPure, Category = "Multiplayer", DisplayName = "Multiplayer New GUID")
	static FString NewV4Guid();

	/** True when the value matches the server GUID shape exactly. */
	UFUNCTION(BlueprintPure, Category = "Multiplayer")
	static bool IsValidGuid(const FString& Value);

	/** Analytics event with a fresh event id and the current UTC time. */
	UFUNCTION(BlueprintPure, Category = "Multiplayer")
	static FMultiplayerAnalyticsEvent MakeAnalyticsEvent(EMultiplayerEventName Name, const FString& SessionId);
};
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerDvsStatus
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Multiplayer|DVS")
    bool bSuccess = false;
    UPROPERTY(BlueprintReadOnly, Category="Multiplayer|DVS")
    int32 HttpStatus = 0;
    UPROPERTY(BlueprintReadOnly, Category="Multiplayer|DVS")
    FString Status;
    UPROPERTY(BlueprintReadOnly, Category="Multiplayer|DVS")
    bool bVerificationDelayed = false;
};
