// Sample usage of UMultiplayerSubsystem from game code. Replace the placeholder
// credential with your game's public key (never the private key — owner
// endpoints are for server-side tooling and are not exposed by this plugin).

#include "MultiplayerSampleActor.h"

#include "Engine/GameInstance.h"
#include "MultiplayerSubsystem.h"

void AMultiplayerSampleActor::BeginPlay()
{
	Super::BeginPlay();

	UMultiplayerSubsystem* Multiplayer = GetGameInstance()->GetSubsystem<UMultiplayerSubsystem>();
	if (!Multiplayer) return;

	// One-time setup. The base url can be omitted for production use.
	Multiplayer->Configure(TEXT("YOUR-GAME-PUBLIC-KEY"), TEXT("https://api.michitai.com/api"));

	// Register a guest, then keep the returned token in your own save data.
	// On later launches prefer AuthenticatePlayer with the stored token.
	Multiplayer->RegisterPlayer(TEXT("SamplePlayer"), [this](const FMultiplayerRegisterResult& Result)
	{
		if (!Result.bSuccess)
		{
			UE_LOG(LogTemp, Warning, TEXT("Multiplayer register failed: %s"), *Result.Error);
			return;
		}
		PlayerToken = Result.PlayerToken;
		SessionId = MichitaiMultiplayer::NewV4Guid();
		SendSessionEvent(EMultiplayerEventName::SessionStarted);
	});
}

void AMultiplayerSampleActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SendSessionEvent(EMultiplayerEventName::SessionEnded);
	Super::EndPlay(EndPlayReason);
}

void AMultiplayerSampleActor::SendSessionEvent(EMultiplayerEventName Name)
{
	UMultiplayerSubsystem* Multiplayer = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSubsystem>() : nullptr;
	if (!Multiplayer || PlayerToken.IsEmpty() || SessionId.IsEmpty()) return;

	// Each retry must reuse the same batch/event ids — the server deduplicates
	// committed replays. Durable offline queueing is the game's responsibility
	// in this preview; persist the serialized batch before dropping it.
	FMultiplayerAnalyticsEvent Event;
	Event.Name = Name;
	Event.SessionId = SessionId;
	Event.EventId = MichitaiMultiplayer::NewV4Guid();
	Event.OccurredAt = FDateTime::UtcNow();

	Multiplayer->SubmitAnalyticsBatch(PlayerToken, { Event }, MichitaiMultiplayer::NewV4Guid(),
		[](const FMultiplayerBatchReceipt& Receipt)
		{
			if (!Receipt.bSuccess)
			{
				UE_LOG(LogTemp, Warning, TEXT("analytics batch not accepted (HTTP %d): %s"), Receipt.HttpStatus, *Receipt.Error);
				return;
			}
			UE_LOG(LogTemp, Log, TEXT("analytics batch committed: accepted=%d duplicates=%d receipt=%s"),
				Receipt.Accepted, Receipt.Duplicates, *Receipt.RequestId);
		});
}
