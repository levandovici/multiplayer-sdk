// JSON serialization and parsing for the LiveOps and growth REST contract.
// Wire field names are snake_case exactly as the server expects, mirroring
// the C++ SDK's liveops namespace. Nested documents the server treats as
// opaque (config, payload, items) round-trip as raw JSON strings.

#pragma once

#include "CoreMinimal.h"
#include "MultiplayerLiveOpsTypes.h"

namespace MichitaiMultiplayerLiveOpsJson
{
	/** Body of POST /api/module/liveops/player/campaigns/trigger. */
	MULTIPLAYER_API FString SerializeCampaignTrigger(const FString& CampaignId, const FString& Environment);

	/** Body of POST /api/module/liveops/player/campaigns/optout. */
	MULTIPLAYER_API FString SerializeCampaignOptOut(bool bOptOut);

	/** Body of POST /api/module/liveops/rewards/{rewardId}/claim. */
	MULTIPLAYER_API FString SerializeEnvironmentOnly(const FString& Environment);

	/** Body of POST /api/module/growth/codes. */
	MULTIPLAYER_API FString SerializeReferralCodeMint(const FString& ProgramId, const FString& Environment);

	/** Body of POST /api/module/growth/referrals. */
	MULTIPLAYER_API FString SerializeReferralClaim(const FString& Code, const FString& Environment);

	/** Parses a liveops.php/config response. Etag comes from response headers. */
	MULTIPLAYER_API FMultiplayerLiveOpsConfigResult ParseConfigResponse(const FString& Body, int32 HttpStatus, const FString& Etag);

	/** Parses a liveops.php/events response. Etag comes from response headers. */
	MULTIPLAYER_API FMultiplayerLiveOpsEventsResult ParseEventsResponse(const FString& Body, int32 HttpStatus, const FString& Etag);

	/** Parses a liveops.php/player/campaigns response. */
	MULTIPLAYER_API FMultiplayerCampaignsResult ParseCampaignsResponse(const FString& Body, int32 HttpStatus);

	/** Parses a campaign trigger response. */
	MULTIPLAYER_API FMultiplayerCampaignTriggerResult ParseCampaignTriggerResponse(const FString& Body, int32 HttpStatus);

	/** Parses a campaign opt-out response. */
	MULTIPLAYER_API FMultiplayerOptOutResult ParseOptOutResponse(const FString& Body, int32 HttpStatus);

	/** Parses a reward claim response. */
	MULTIPLAYER_API FMultiplayerRewardClaimResult ParseRewardClaimResponse(const FString& Body, int32 HttpStatus);

	/** Parses a growth.php/codes response. */
	MULTIPLAYER_API FMultiplayerReferralCodeResult ParseReferralCodeResponse(const FString& Body, int32 HttpStatus);

	/** Parses a growth.php/referrals response. */
	MULTIPLAYER_API FMultiplayerReferralClaimResult ParseReferralClaimResponse(const FString& Body, int32 HttpStatus);
}
