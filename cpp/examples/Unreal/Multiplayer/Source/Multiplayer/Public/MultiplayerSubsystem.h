// UGameInstanceSubsystem entry point for the Michitai Multiplayer adapter.
// C++ callers use the TFunction API directly; Blueprint uses the async action
// nodes in MultiplayerAsyncNodes.h, which forward here. The subsystem owns
// one shared transport and cancels every in-flight request on teardown, so a
// game-instance shutdown never writes back into dead objects.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MultiplayerTypes.h"
#include "MultiplayerLiveOpsTypes.h"
#include "MultiplayerTransport.h"
#include "MultiplayerSubsystem.generated.h"

/** Validator-cache entry for cache-aware LiveOps reads. */
struct MULTIPLAYER_API FMultiplayerLiveOpsCacheEntry
{
	FString ResponseBody;
	FString Etag;
	int32 Revision = 0;
	int64 CachedAtMs = 0;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Sets the game credential and API root. The default base URL is the
	 *  production API; tests point this at a loopback stub instead. */
	UFUNCTION(BlueprintCallable, Category = "Multiplayer")
	void Configure(const FString& InApiToken, const FString& InBaseUrl);

	UFUNCTION(BlueprintPure, Category = "Multiplayer")
	bool IsConfigured() const;

	/** Replaces the transport (test seams). Not exposed to Blueprint. */
	void SetTransportForTesting(TSharedPtr<IMultiplayerTransport> InTransport);

	/** POST /api/game_players.php/register â€” guest registration by name. */
	void RegisterPlayer(const FString& PlayerName, TFunction<void(const FMultiplayerRegisterResult&)> OnComplete);

	/** PUT /api/game_players.php/login â€” authenticate a stored player token. */
	void AuthenticatePlayer(const FString& PlayerToken, TFunction<void(const FMultiplayerAuthResult&)> OnComplete);

	/** POST /api/game_players.php/heartbeat â€” keep the player marked online. */
	void Heartbeat(const FString& PlayerToken, TFunction<void(const FMultiplayerSimpleResult&)> OnComplete);

	/** GET /api/time.php â€” server UTC time. */
	void GetServerTime(TFunction<void(const FMultiplayerTimeResult&)> OnComplete);

	/**
	 * POST /api/events.php/batch â€” submit up to 25 durable analytics events.
	 * The receipt is the committed server outcome: on transport failure the
	 * caller should retry the identical payload (same batch and event ids),
	 * and the replayed receipt never double-counts. Durable offline queueing
	 * is the game's responsibility in this preview â€” see README.md.
	 */
	void SubmitAnalyticsBatch(const FString& PlayerToken, const TArray<FMultiplayerAnalyticsEvent>& Events,
		const FString& BatchId, TFunction<void(const FMultiplayerBatchReceipt&)> OnComplete);

	/** Raw GET /api/liveops.php/config. Revision pins a revision; Etag is sent
	 *  as If-None-Match for conditional reads. No player token — published
	 *  config is game-key-only and never carries secrets. */
	void FetchLiveOpsConfig(const FString& Environment, int32 Revision, const FString& Etag,
		TFunction<void(const FMultiplayerLiveOpsConfigResult&)> OnComplete);

	/** Raw GET /api/liveops.php/events under the same validator rules. */
	void FetchLiveOpsEvents(const FString& Environment, int32 Revision, const FString& Etag,
		TFunction<void(const FMultiplayerLiveOpsEventsResult&)> OnComplete);

	/**
	 * Cache-aware config read with last-good offline fallback. A 304 serves the
	 * cached copy as a cache hit; a failed read with a cached copy serves it as
	 * an offline fallback; without any cache the failure passes through.
	 */
	void GetLiveOpsConfig(const FString& Environment, bool bUseCache,
		TFunction<void(const FMultiplayerLiveOpsConfigResult&)> OnComplete);

	/** Cache-aware event schedule read under the same fallback rules. */
	void GetLiveOpsEvents(const FString& Environment, bool bUseCache,
		TFunction<void(const FMultiplayerLiveOpsEventsResult&)> OnComplete);

	/** Exports the validator cache as a JSON snapshot string for game-side
	 *  persistence (schema matches the other SDKs: entries carry the stored
	 *  response document, etag and retrieval time). */
	FString ExportLiveOpsCache() const;

	/** Replaces the validator cache from an export. Returns imported entries. */
	int32 ImportLiveOpsCache(const FString& SnapshotJson);

	/** Drops one resource/environment ("config"/"events") or everything when empty. */
	void InvalidateLiveOpsCache(const FString& Resource, const FString& Environment);

	/** GET /api/liveops.php/player/campaigns — eligible active campaigns.
	 *  Fetching records exposure server-side; cache the result in game code. */
	void GetPlayerCampaigns(const FString& PlayerToken, const FString& Environment,
		TFunction<void(const FMultiplayerCampaignsResult&)> OnComplete);

	/** POST /api/liveops.php/player/campaigns/trigger — replays deduplicate. */
	void TriggerCampaign(const FString& PlayerToken, const FString& CampaignId, const FString& Environment,
		TFunction<void(const FMultiplayerCampaignTriggerResult&)> OnComplete);

	/** POST /api/liveops.php/player/campaigns/optout. */
	void SetCampaignOptOut(const FString& PlayerToken, bool bOptOut,
		TFunction<void(const FMultiplayerOptOutResult&)> OnComplete);

	/** POST /api/liveops.php/rewards/{rewardId}/claim — same-period replay never grants twice. */
	void ClaimReward(const FString& PlayerToken, const FString& RewardId, const FString& Environment,
		TFunction<void(const FMultiplayerRewardClaimResult&)> OnComplete);

	/** POST /api/growth.php/codes — mint or return the stable referral code. */
	void MintReferralCode(const FString& PlayerToken, const FString& ProgramId, const FString& Environment,
		TFunction<void(const FMultiplayerReferralCodeResult&)> OnComplete);

	/** POST /api/growth.php/referrals — record one attribution; replays preserve the original. */
	void ClaimReferral(const FString& PlayerToken, const FString& Code, const FString& Environment,
		TFunction<void(const FMultiplayerReferralClaimResult&)> OnComplete);

private:
	void Send(const FString& Verb, const FString& Endpoint, const FString& BodyJson, const FString& PlayerToken,
		TFunction<void(const FMultiplayerResponse&)> OnComplete);

	void SendWithHeaders(const FString& Verb, const FString& Endpoint, const FString& BodyJson, const FString& PlayerToken,
		const TMap<FString, FString>& Headers, TFunction<void(const FMultiplayerResponse&)> OnComplete);

	static FString LiveOpsCacheKey(const FString& Resource, const FString& Environment);
	static FString LiveOpsEnvironment(const FString& Environment);
	static int64 NowMs();

	FString ApiToken;
	FString BaseUrl = TEXT("https://api.michitai.com/api");
	TSharedPtr<IMultiplayerTransport> Transport;
	TMap<FString, FMultiplayerLiveOpsCacheEntry> LiveOpsCache;
	bool bShutdown = false;
};
