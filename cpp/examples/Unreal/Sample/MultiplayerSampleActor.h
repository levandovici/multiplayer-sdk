// Sample gameplay actor demonstrating the intended integration shape:
// configure the subsystem once, register or authenticate, then emit durable
// analytics events with stable session/event ids. Copy into your game module
// and adapt — this file is documentation-grade sample code, not a component
// you must ship. It lives outside the plugin because sample code belongs to
// the game, and it is excluded from Shipping-editor tooling concerns entirely.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MultiplayerTypes.h"
#include "MultiplayerSampleActor.generated.h"

UCLASS()
class AMultiplayerSampleActor : public AActor
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void SendSessionEvent(EMultiplayerEventName Name);

	FString PlayerToken;
	FString SessionId;
};
