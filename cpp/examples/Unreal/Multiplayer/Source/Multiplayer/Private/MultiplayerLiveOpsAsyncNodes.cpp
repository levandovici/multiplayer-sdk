#include "MultiplayerLiveOpsAsyncNodes.h"

#include "Engine/GameInstance.h"
#include "MultiplayerSubsystem.h"

namespace
{
	UMultiplayerSubsystem* ResolveSubsystem(UObject* WorldContextObject)
	{
		if (!WorldContextObject) return nullptr;
		const UWorld* World = WorldContextObject->GetWorld();
		if (!World) return nullptr;
		UGameInstance* GameInstance = World->GetGameInstance();
		if (!GameInstance) return nullptr;
		return GameInstance->GetSubsystem<UMultiplayerSubsystem>();
	}
}

// ---------- liveops config ----------

UMultiplayerGetLiveOpsConfigAction* UMultiplayerGetLiveOpsConfigAction::GetLiveOpsConfig(UObject* WorldContextObject, const FString& Environment, bool bUseCache)
{
	UMultiplayerGetLiveOpsConfigAction* Node = NewObject<UMultiplayerGetLiveOpsConfigAction>();
	Node->WorldContext = WorldContextObject;
	Node->Environment = Environment;
	Node->bUseCache = bUseCache;
	return Node;
}

void UMultiplayerGetLiveOpsConfigAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerLiveOpsConfigResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->GetLiveOpsConfig(Environment, bUseCache, [this](const FMultiplayerLiveOpsConfigResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- liveops events ----------

UMultiplayerGetLiveOpsEventsAction* UMultiplayerGetLiveOpsEventsAction::GetLiveOpsEvents(UObject* WorldContextObject, const FString& Environment, bool bUseCache)
{
	UMultiplayerGetLiveOpsEventsAction* Node = NewObject<UMultiplayerGetLiveOpsEventsAction>();
	Node->WorldContext = WorldContextObject;
	Node->Environment = Environment;
	Node->bUseCache = bUseCache;
	return Node;
}

void UMultiplayerGetLiveOpsEventsAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerLiveOpsEventsResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->GetLiveOpsEvents(Environment, bUseCache, [this](const FMultiplayerLiveOpsEventsResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- campaigns ----------

UMultiplayerGetCampaignsAction* UMultiplayerGetCampaignsAction::GetPlayerCampaigns(UObject* WorldContextObject, const FString& PlayerToken, const FString& Environment)
{
	UMultiplayerGetCampaignsAction* Node = NewObject<UMultiplayerGetCampaignsAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->Environment = Environment;
	return Node;
}

void UMultiplayerGetCampaignsAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerCampaignsResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->GetPlayerCampaigns(PlayerToken, Environment, [this](const FMultiplayerCampaignsResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- campaign trigger ----------

UMultiplayerTriggerCampaignAction* UMultiplayerTriggerCampaignAction::TriggerCampaign(UObject* WorldContextObject, const FString& PlayerToken, const FString& CampaignId, const FString& Environment)
{
	UMultiplayerTriggerCampaignAction* Node = NewObject<UMultiplayerTriggerCampaignAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->CampaignId = CampaignId;
	Node->Environment = Environment;
	return Node;
}

void UMultiplayerTriggerCampaignAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerCampaignTriggerResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->TriggerCampaign(PlayerToken, CampaignId, Environment, [this](const FMultiplayerCampaignTriggerResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- campaign opt-out ----------

UMultiplayerSetOptOutAction* UMultiplayerSetOptOutAction::SetCampaignOptOut(UObject* WorldContextObject, const FString& PlayerToken, bool bOptOut)
{
	UMultiplayerSetOptOutAction* Node = NewObject<UMultiplayerSetOptOutAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->bOptOut = bOptOut;
	return Node;
}

void UMultiplayerSetOptOutAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerOptOutResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->SetCampaignOptOut(PlayerToken, bOptOut, [this](const FMultiplayerOptOutResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- reward claim ----------

UMultiplayerClaimRewardAction* UMultiplayerClaimRewardAction::ClaimReward(UObject* WorldContextObject, const FString& PlayerToken, const FString& RewardId, const FString& Environment)
{
	UMultiplayerClaimRewardAction* Node = NewObject<UMultiplayerClaimRewardAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->RewardId = RewardId;
	Node->Environment = Environment;
	return Node;
}

void UMultiplayerClaimRewardAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRewardClaimResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->ClaimReward(PlayerToken, RewardId, Environment, [this](const FMultiplayerRewardClaimResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- referral code mint ----------

UMultiplayerMintReferralCodeAction* UMultiplayerMintReferralCodeAction::MintReferralCode(UObject* WorldContextObject, const FString& PlayerToken, const FString& ProgramId, const FString& Environment)
{
	UMultiplayerMintReferralCodeAction* Node = NewObject<UMultiplayerMintReferralCodeAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->ProgramId = ProgramId;
	Node->Environment = Environment;
	return Node;
}

void UMultiplayerMintReferralCodeAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerReferralCodeResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->MintReferralCode(PlayerToken, ProgramId, Environment, [this](const FMultiplayerReferralCodeResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- referral claim ----------

UMultiplayerClaimReferralAction* UMultiplayerClaimReferralAction::ClaimReferral(UObject* WorldContextObject, const FString& PlayerToken, const FString& Code, const FString& Environment)
{
	UMultiplayerClaimReferralAction* Node = NewObject<UMultiplayerClaimReferralAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->Code = Code;
	Node->Environment = Environment;
	return Node;
}

void UMultiplayerClaimReferralAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerReferralClaimResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->ClaimReferral(PlayerToken, Code, Environment, [this](const FMultiplayerReferralClaimResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}
