#include "MultiplayerSubsystem.h"

#include "MultiplayerJson.h"
#include "Serialization/JsonSerializer.h"

void UMultiplayerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Transport = CreateMultiplayerHttpTransport();
}

void UMultiplayerSubsystem::Deinitialize()
{
	// Cancel every in-flight request before the game instance dies. Transport
	// Shutdown guarantees no callback fires afterwards, so the TFunctions we
	// handed out never write into torn-down objects.
	bShutdown = true;
	if (Transport.IsValid())
	{
		Transport->Shutdown();
		Transport.Reset();
	}
	Super::Deinitialize();
}

bool UMultiplayerSubsystem::IsConfigured() const
{
	return !ApiToken.IsEmpty();
}

void UMultiplayerSubsystem::Configure(const FString& InApiToken, const FString& InBaseUrl)
{
	ApiToken = InApiToken;
	if (!InBaseUrl.IsEmpty())
	{
		BaseUrl = InBaseUrl;
		while (BaseUrl.EndsWith(TEXT("/")))
		{
			BaseUrl.RemoveAt(BaseUrl.Len() - 1);
		}
	}
}

void UMultiplayerSubsystem::SetTransportForTesting(TSharedPtr<IMultiplayerTransport> InTransport)
{
	if (Transport.IsValid())
	{
		Transport->Shutdown();
	}
	Transport = MoveTemp(InTransport);
}

void UMultiplayerSubsystem::Send(const FString& Verb, const FString& Endpoint, const FString& BodyJson,
	const FString& PlayerToken, TFunction<void(const FMultiplayerResponse&)> OnComplete)
{
	if (bShutdown || !Transport.IsValid() || ApiToken.IsEmpty())
	{
		FMultiplayerResponse Failure;
		Failure.bTransportError = true;
		Failure.TransportError = ApiToken.IsEmpty() ? TEXT("subsystem is not configured") : TEXT("subsystem is shut down");
		if (OnComplete) OnComplete(Failure);
		return;
	}

	FMultiplayerRequest Request;
	Request.Verb = Verb;
	FString RootUrl = BaseUrl;
	if (Endpoint.StartsWith(TEXT("/")))
	{
		if (RootUrl.EndsWith(TEXT("/api")))
		{
			RootUrl.LeftChopInline(4);
		}
		Request.Url = RootUrl + Endpoint;
	}
	else
	{
		Request.Url = BaseUrl + TEXT("/") + Endpoint;
	}
	Request.BodyJson = BodyJson;
	Request.ApiToken = ApiToken;
	Request.PlayerToken = PlayerToken;
	Transport->Send(Request, MoveTemp(OnComplete));
}

void UMultiplayerSubsystem::RegisterPlayer(const FString& PlayerName, TFunction<void(const FMultiplayerRegisterResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("core/game_players.php/register"), MichitaiMultiplayerJson::SerializeRegisterRequest(PlayerName), FString(),
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerRegisterResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerJson::ParseRegisterResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::AuthenticatePlayer(const FString& PlayerToken, TFunction<void(const FMultiplayerAuthResult&)> OnComplete)
{
	Send(TEXT("PUT"), TEXT("core/game_players.php/login"), FString(), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerAuthResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerJson::ParseAuthResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::Heartbeat(const FString& PlayerToken, TFunction<void(const FMultiplayerSimpleResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("core/game_players.php/heartbeat"), FString(), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerSimpleResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerJson::ParseSimpleResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::GetServerTime(TFunction<void(const FMultiplayerTimeResult&)> OnComplete)
{
	Send(TEXT("GET"), TEXT("core/time.php"), FString(), FString(),
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerTimeResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerJson::ParseTimeResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::SubmitAnalyticsBatch(const FString& PlayerToken, const TArray<FMultiplayerAnalyticsEvent>& Events,
	const FString& BatchId, TFunction<void(const FMultiplayerBatchReceipt&)> OnComplete)
{
	const FString Body = MichitaiMultiplayerJson::SerializeAnalyticsBatch(Events, BatchId);
	if (Body.IsEmpty())
	{
		FMultiplayerBatchReceipt Result;
		Result.Error = TEXT("invalid batch: needs 1-25 events and v4-shaped batch/event/session ids");
		if (OnComplete) OnComplete(Result);
		return;
	}
	Send(TEXT("POST"), TEXT("/api/module/analytics/batch"), Body, PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerBatchReceipt Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerJson::ParseBatchReceipt(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::GetDvsStatus(const FString& PlayerToken, const FString& MatchId,
    TFunction<void(const FMultiplayerDvsStatus&)> OnComplete)
{
    FGuid Id;
    if (!OnComplete) return;
    if (PlayerToken.IsEmpty() || !FGuid::ParseExact(MatchId, EGuidFormats::DigitsWithHyphens, Id) || !Id.IsValid())
    {
        OnComplete(FMultiplayerDvsStatus{});
        return;
    }
    const FString Body = FString::Printf(TEXT(R"({"action":"status","match":"%s"})"), *Id.ToString(EGuidFormats::DigitsWithHyphensLower));
    Send(TEXT("POST"), TEXT("/api/module/dvs"), Body, PlayerToken, [OnComplete](const FMultiplayerResponse& Response)
    {
        FMultiplayerDvsStatus Result;
        Result.HttpStatus = Response.HttpStatus;
        TSharedPtr<FJsonObject> Json;
        bool bOK = false;
        if (!Response.bTransportError && Response.HttpStatus == 200 &&
            FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response.Body), Json) && Json &&
            Json->HasTypedField<EJson::Boolean>(TEXT("success")) && Json->TryGetBoolField(TEXT("success"), bOK) && bOK &&
            Json->HasTypedField<EJson::String>(TEXT("status")) && Json->TryGetStringField(TEXT("status"), Result.Status) &&
            !Result.Status.IsEmpty())
        {
            Result.bSuccess = !Json->HasField(TEXT("verification_delayed")) ||
                (Json->HasTypedField<EJson::Boolean>(TEXT("verification_delayed")) &&
                 Json->TryGetBoolField(TEXT("verification_delayed"), Result.bVerificationDelayed));
        }
        OnComplete(Result);
    });
}
