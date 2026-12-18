// Transport isolation for the Michitai Multiplayer adapter. The subsystem
// speaks to this interface only; the production implementation uses
// FHttpModule, and tests can substitute a stub without a network. Every
// completion callback is marshalled to the game thread by the
// implementation, and Shutdown() cancels in-flight requests without
// delivering further callbacks (used from subsystem teardown).

#pragma once

#include "CoreMinimal.h"

/** One outgoing REST call. Credentials travel as headers, never in the URL. */
struct MULTIPLAYER_API FMultiplayerRequest
{
	FString Verb = TEXT("GET");
	FString Url;
	FString BodyJson;
	FString ApiToken;
	FString PlayerToken;
	/** Extra headers such as If-None-Match for cache-aware reads. */
	TMap<FString, FString> Headers;
};

/** Transport-level outcome of one REST call. */
struct MULTIPLAYER_API FMultiplayerResponse
{
	/** HTTP status when a response arrived, 0 on transport failure. */
	int32 HttpStatus = 0;
	FString Body;
	bool bTransportError = false;
	FString TransportError;
	/** Response headers, lowercase names (needed for ETag cache validation). */
	TMap<FString, FString> Headers;
};

using FMultiplayerResponseCallback = TFunction<void(const FMultiplayerResponse&)>;

class MULTIPLAYER_API IMultiplayerTransport
{
public:
	virtual ~IMultiplayerTransport() = default;

	/** Sends one request. The callback fires exactly once on the game thread,
	 *  unless Shutdown() runs first — then it never fires. */
	virtual void Send(const FMultiplayerRequest& Request, FMultiplayerResponseCallback OnComplete) = 0;

	/** Cancels every in-flight request and drops their callbacks. */
	virtual void Shutdown() = 0;
};

/** Production transport backed by FHttpModule (desktop-first, engine TLS). */
MULTIPLAYER_API TSharedPtr<IMultiplayerTransport> CreateMultiplayerHttpTransport();
