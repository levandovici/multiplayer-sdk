// Blueprint async action nodes for the LiveOps and growth surface, mirroring
// the analytics nodes one-for-one. Each node completes exactly once on the
// game thread; owner/private-key operations are deliberately absent.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "MultiplayerLiveOpsTypes.h"
#include "MultiplayerLiveOpsAsyncNodes.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerLiveOpsConfigPin, const FMultiplayerLiveOpsConfigResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerLiveOpsEventsPin, const FMultiplayerLiveOpsEventsResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerCampaignsPin, const FMultiplayerCampaignsResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerCampaignTriggerPin, const FMultiplayerCampaignTriggerResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOptOutPin, const FMultiplayerOptOutResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRewardClaimPin, const FMultiplayerRewardClaimResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerReferralCodePin, const FMultiplayerReferralCodeResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerReferralClaimPin, const FMultiplayerReferralClaimResult&, Result);

/** Cache-aware published config read with last-good offline fallback. */
UCLASS()
class MULTIPLAYER_API UMultiplayerGetLiveOpsConfigAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Get LiveOps Config"))
	static UMultiplayerGetLiveOpsConfigAction* GetLiveOpsConfig(UObject* WorldContextObject, const FString& Environment, bool bUseCache);

	UPROPERTY(BlueprintAssignable) FMultiplayerLiveOpsConfigPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString Environment;
	bool bUseCache = true;
};

/** Cache-aware event schedule read with last-good offline fallback. */
UCLASS()
class MULTIPLAYER_API UMultiplayerGetLiveOpsEventsAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Get LiveOps Events"))
	static UMultiplayerGetLiveOpsEventsAction* GetLiveOpsEvents(UObject* WorldContextObject, const FString& Environment, bool bUseCache);

	UPROPERTY(BlueprintAssignable) FMultiplayerLiveOpsEventsPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString Environment;
	bool bUseCache = true;
};

/** Fetches eligible active campaigns. Records exposure server-side — cache
 *  the result in game code rather than polling. */
UCLASS()
class MULTIPLAYER_API UMultiplayerGetCampaignsAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Get Player Campaigns"))
	static UMultiplayerGetCampaignsAction* GetPlayerCampaigns(UObject* WorldContextObject, const FString& PlayerToken, const FString& Environment);

	UPROPERTY(BlueprintAssignable) FMultiplayerCampaignsPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString Environment;
};

/** Reports one campaign trigger; replays are deduplicated server-side. */
UCLASS()
class MULTIPLAYER_API UMultiplayerTriggerCampaignAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Trigger Campaign"))
	static UMultiplayerTriggerCampaignAction* TriggerCampaign(UObject* WorldContextObject, const FString& PlayerToken, const FString& CampaignId, const FString& Environment);

	UPROPERTY(BlueprintAssignable) FMultiplayerCampaignTriggerPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString CampaignId;
	FString Environment;
};

/** Sets or clears the player's all-campaign opt-out. */
UCLASS()
class MULTIPLAYER_API UMultiplayerSetOptOutAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Set Campaign Opt Out"))
	static UMultiplayerSetOptOutAction* SetCampaignOptOut(UObject* WorldContextObject, const FString& PlayerToken, bool bOptOut);

	UPROPERTY(BlueprintAssignable) FMultiplayerOptOutPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	bool bOptOut = false;
};

/** Claims one reward; same-period replay never grants twice. */
UCLASS()
class MULTIPLAYER_API UMultiplayerClaimRewardAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Claim Reward"))
	static UMultiplayerClaimRewardAction* ClaimReward(UObject* WorldContextObject, const FString& PlayerToken, const FString& RewardId, const FString& Environment);

	UPROPERTY(BlueprintAssignable) FMultiplayerRewardClaimPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString RewardId;
	FString Environment;
};

/** Mints or returns the player's stable referral code for one program. */
UCLASS()
class MULTIPLAYER_API UMultiplayerMintReferralCodeAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Mint Referral Code"))
	static UMultiplayerMintReferralCodeAction* MintReferralCode(UObject* WorldContextObject, const FString& PlayerToken, const FString& ProgramId, const FString& Environment);

	UPROPERTY(BlueprintAssignable) FMultiplayerReferralCodePin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString ProgramId;
	FString Environment;
};

/** Records one referral attribution; replays preserve the original. */
UCLASS()
class MULTIPLAYER_API UMultiplayerClaimReferralAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Claim Referral"))
	static UMultiplayerClaimReferralAction* ClaimReferral(UObject* WorldContextObject, const FString& PlayerToken, const FString& Code, const FString& Environment);

	UPROPERTY(BlueprintAssignable) FMultiplayerReferralClaimPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString Code;
	FString Environment;
};
