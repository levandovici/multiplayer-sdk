// JSON serialization and parsing for the Michitai Multiplayer REST contract.
// Kept independent of HTTP so the wire shapes are testable in isolation and
// reusable from any transport. Wire field names are snake_case exactly as the
// server expects; parsing mirrors the C++ SDK's null-tolerant field reads.

#pragma once

#include "CoreMinimal.h"
#include "MultiplayerTypes.h"

namespace MichitaiMultiplayerJson
{
	/** Body of POST /api/core/game_players.php/register for a guest registration. */
	MULTIPLAYER_API FString SerializeRegisterRequest(const FString& PlayerName);

	/**
	 * Body of POST /api/module/analytics/batch. Events are capped at 25 per batch by
	 * the server; the caller owns batching. Returns an empty string when the
	 * event array is empty or exceeds the cap.
	 */
	MULTIPLAYER_API FString SerializeAnalyticsBatch(const TArray<FMultiplayerAnalyticsEvent>& Events, const FString& BatchId);

	/** Parses a register response body; HttpStatus is stamped onto the result. */
	MULTIPLAYER_API FMultiplayerRegisterResult ParseRegisterResponse(const FString& Body, int32 HttpStatus);

	/** Parses a PUT login response body. */
	MULTIPLAYER_API FMultiplayerAuthResult ParseAuthResponse(const FString& Body, int32 HttpStatus);

	/** Parses a heartbeat (or similarly shaped success/message) response. */
	MULTIPLAYER_API FMultiplayerSimpleResult ParseSimpleResponse(const FString& Body, int32 HttpStatus);

	/** Parses a core/time.php response. */
	MULTIPLAYER_API FMultiplayerTimeResult ParseTimeResponse(const FString& Body, int32 HttpStatus);

	/** Parses the 202 durable batch receipt. */
	MULTIPLAYER_API FMultiplayerBatchReceipt ParseBatchReceipt(const FString& Body, int32 HttpStatus);
}
