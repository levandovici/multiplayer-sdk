// Typed payloads for the LiveOps and growth REST contract, mirroring the C++
// SDK's liveops namespace field for field. Arbitrary nested JSON the server
// allows (config documents, event payloads, reward items) stays a raw JSON
// string so games do not lose data through lossy typed mapping. Owner and
// private-key operations are deliberately absent — they are server-side
// tooling and must never ship inside a game client.

#pragma once

#include "CoreMinimal.h"
#include "MultiplayerLiveOpsTypes.generated.h"

/** Published remote-config document, or a cache-served copy. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerLiveOpsConfigResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 Revision = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString RevisionHash;
	/** True when the server has no published revision and serves safe defaults. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bIsDefault = false;
	/** Echo of the requested revision when the server honors revision pinning. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 ClientRevision = -1;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bStale = false;
	/** Raw config JSON document. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString ConfigJson;
	/** Validator for the next conditional read; empty when the server sent none. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Etag;
	/** True when this copy came from the local cache rather than the network. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bCacheHit = false;
	/** True when a failed network read fell back to the last good cached copy. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bOfflineFallback = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString CacheError;
};

/** Typed schedule state for one LiveOps event window. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerLiveOpsEventState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString StartsAt;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString EndsAt;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int64 StartsMs = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int64 EndsMs = 0;
	/** Server-computed schedule state such as scheduled/active/ended. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString State;
	/** Raw event payload JSON document. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString PayloadJson;
};

/** Scheduled and active LiveOps events, or a cache-served copy. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerLiveOpsEventsResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 Revision = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString RevisionHash;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bIsDefault = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") TArray<FMultiplayerLiveOpsEventState> Events;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Etag;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bCacheHit = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bOfflineFallback = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString CacheError;
};

/** Player-visible campaign payload and trigger metadata. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerPlayerCampaign
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString CampaignId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Name;
	/** Raw campaign payload JSON document. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString PayloadJson;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString TriggerEvent;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString StartsAt;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString EndsAt;
};

/** Eligible active campaigns. Fetching records exposure server-side, so games
 *  should cache the result rather than poll. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerCampaignsResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") TArray<FMultiplayerPlayerCampaign> Campaigns;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bOptedOut = false;
};

/** Result of reporting a campaign trigger; replays are deduplicated server-side. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerCampaignTriggerResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString CampaignId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString TriggerEvent;
	/** False when this exact trigger was already recorded for the player. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bRecorded = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString FirstTriggeredAt;
};

/** Result of setting the player's all-campaign opt-out. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerOptOutResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bOptedOut = false;
};

/** Result of claiming a reward; same-period replay never grants twice. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRewardClaimResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString RewardId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int64 PeriodIndex = 0;
	/** Raw granted-items JSON document. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString ItemsJson;
	/** True when the unique ledger entry already existed; no second grant happened. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bAlreadyClaimed = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString ClaimedAt;
};

/** The player's stable referral code for one program. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerReferralCodeResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString ProgramId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Code;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString CreatedAt;
	/** False when the code already existed and was simply returned. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bMinted = false;
};

/** Result of recording one referral attribution. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerReferralClaimResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString Environment;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString ProgramId;
	/** Attribution state such as attributed/qualified/rejected. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString State;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") bool bQualified = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") int32 InviterPlayerId = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString MilestoneAchievement;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString AttributedAt;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer|LiveOps") FString QualifiedAt;
};
