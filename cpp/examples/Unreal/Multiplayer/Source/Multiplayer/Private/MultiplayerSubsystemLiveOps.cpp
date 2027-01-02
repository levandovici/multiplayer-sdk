// LiveOps and growth subsystem methods. Split from MultiplayerSubsystem.cpp
// purely for file size; same class, same transport seam. The cache-aware
// reads work on the raw response so the stored copy is the exact server
// document rather than a lossy typed round-trip.

#include "MultiplayerSubsystem.h"

#include "MultiplayerLiveOpsJson.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace
{
	FString LiveOpsUrlEncode(const FString& Value)
	{
		static const TCHAR* Hex = TEXT("0123456789ABCDEF");
		FString Out;
		const FTCHARToUTF8 Converted(*Value);
		const char* Bytes = Converted.Get();
		const int32 Count = Converted.Length();
		for (int32 i = 0; i < Count; i++)
		{
			const uint8 Byte = static_cast<uint8>(Bytes[i]);
			const bool Unreserved = (Byte >= 'a' && Byte <= 'z') || (Byte >= 'A' && Byte <= 'Z') || (Byte >= '0' && Byte <= '9')
				|| Byte == '-' || Byte == '_' || Byte == '.' || Byte == '~';
			if (Unreserved)
			{
				Out.AppendChar(static_cast<TCHAR>(Byte));
			}
			else
			{
				Out.AppendChar('%');
				Out.AppendChar(Hex[(Byte >> 4) & 0xf]);
				Out.AppendChar(Hex[Byte & 0xf]);
			}
		}
		return Out;
	}

	/** Builds the conditional-read endpoint shared by config and events. */
	FString LiveOpsReadEndpoint(const FString& Resource, const FString& Environment, int32 Revision)
	{
		FString Endpoint = Resource + TEXT("?environment=") + LiveOpsUrlEncode(Environment);
		if (Revision >= 0)
		{
			Endpoint += TEXT("&revision=") + FString::FromInt(Revision);
		}
		return Endpoint;
	}

	FString ResponseEtag(const FMultiplayerResponse& Response)
	{
		if (const FString* Found = Response.Headers.Find(TEXT("etag"))) return *Found;
		return FString();
	}
}

FString UMultiplayerSubsystem::LiveOpsEnvironment(const FString& Environment)
{
	return Environment.IsEmpty() ? TEXT("production") : Environment;
}

FString UMultiplayerSubsystem::LiveOpsCacheKey(const FString& Resource, const FString& Environment)
{
	return Resource + TEXT(":") + LiveOpsEnvironment(Environment);
}

int64 UMultiplayerSubsystem::NowMs()
{
	return FDateTime::UtcNow().GetTicks() / ETimespan::TicksPerMillisecond;
}

void UMultiplayerSubsystem::SendWithHeaders(const FString& Verb, const FString& Endpoint, const FString& BodyJson,
	const FString& PlayerToken, const TMap<FString, FString>& Headers, TFunction<void(const FMultiplayerResponse&)> OnComplete)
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
	Request.Headers = Headers;
	Transport->Send(Request, MoveTemp(OnComplete));
}

void UMultiplayerSubsystem::FetchLiveOpsConfig(const FString& Environment, int32 Revision, const FString& Etag,
	TFunction<void(const FMultiplayerLiveOpsConfigResult&)> OnComplete)
{
	TMap<FString, FString> Headers;
	if (!Etag.IsEmpty())
	{
		Headers.Add(TEXT("If-None-Match"), Etag);
	}
	SendWithHeaders(TEXT("GET"), LiveOpsReadEndpoint(TEXT("/api/module/liveops/config"), LiveOpsEnvironment(Environment), Revision),
		FString(), FString(), Headers,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerLiveOpsConfigResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(Response.Body, Response.HttpStatus, ResponseEtag(Response)));
		});
}

void UMultiplayerSubsystem::FetchLiveOpsEvents(const FString& Environment, int32 Revision, const FString& Etag,
	TFunction<void(const FMultiplayerLiveOpsEventsResult&)> OnComplete)
{
	TMap<FString, FString> Headers;
	if (!Etag.IsEmpty())
	{
		Headers.Add(TEXT("If-None-Match"), Etag);
	}
	SendWithHeaders(TEXT("GET"), LiveOpsReadEndpoint(TEXT("/liveops/events"), LiveOpsEnvironment(Environment), Revision),
		FString(), FString(), Headers,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerLiveOpsEventsResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseEventsResponse(Response.Body, Response.HttpStatus, ResponseEtag(Response)));
		});
}

void UMultiplayerSubsystem::GetLiveOpsConfig(const FString& Environment, bool bUseCache,
	TFunction<void(const FMultiplayerLiveOpsConfigResult&)> OnComplete)
{
	const FString Env = LiveOpsEnvironment(Environment);
	const FString Key = LiveOpsCacheKey(TEXT("config"), Env);
	const FMultiplayerLiveOpsCacheEntry* Entry = bUseCache ? LiveOpsCache.Find(Key) : nullptr;
	const int32 Revision = Entry ? Entry->Revision : -1;
	const FString Etag = Entry ? Entry->Etag : FString();
	const bool bHasEntry = Entry != nullptr;
	const FString CachedBody = Entry ? Entry->ResponseBody : FString();
	const FString CachedEtag = Entry ? Entry->Etag : FString();

	TMap<FString, FString> Headers;
	if (!Etag.IsEmpty())
	{
		Headers.Add(TEXT("If-None-Match"), Etag);
	}
	SendWithHeaders(TEXT("GET"), LiveOpsReadEndpoint(TEXT("/api/module/liveops/config"), Env, Revision),
		FString(), FString(), Headers,
		[this, Key, bHasEntry, CachedBody, CachedEtag, OnComplete](const FMultiplayerResponse& Response) mutable
		{
			if (!Response.bTransportError && Response.HttpStatus == 304 && bHasEntry)
			{
				FMultiplayerLiveOpsConfigResult Cached =
					MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(CachedBody, 304, CachedEtag);
				Cached.bSuccess = true;
				Cached.Error.Reset();
				Cached.bCacheHit = true;
				if (OnComplete) OnComplete(Cached);
				return;
			}
			FMultiplayerLiveOpsConfigResult Parsed;
			if (Response.bTransportError)
			{
				Parsed.Error = Response.TransportError;
			}
			else
			{
				Parsed = MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(Response.Body, Response.HttpStatus, ResponseEtag(Response));
			}
			if (Parsed.bSuccess)
			{
				FMultiplayerLiveOpsCacheEntry& Store = LiveOpsCache.FindOrAdd(Key);
				Store.ResponseBody = Response.Body;
				Store.Etag = Parsed.Etag;
				Store.Revision = Parsed.Revision;
				Store.CachedAtMs = NowMs();
				if (OnComplete) OnComplete(Parsed);
				return;
			}
			if (bHasEntry)
			{
				FMultiplayerLiveOpsConfigResult Cached =
					MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(CachedBody, Response.HttpStatus, CachedEtag);
				Cached.bSuccess = true;
				Cached.bCacheHit = true;
				Cached.bOfflineFallback = true;
				Cached.CacheError = Parsed.Error.IsEmpty() ? TEXT("LiveOps read failed") : Parsed.Error;
				if (OnComplete) OnComplete(Cached);
				return;
			}
			if (OnComplete) OnComplete(Parsed);
		});
}

void UMultiplayerSubsystem::GetLiveOpsEvents(const FString& Environment, bool bUseCache,
	TFunction<void(const FMultiplayerLiveOpsEventsResult&)> OnComplete)
{
	const FString Env = LiveOpsEnvironment(Environment);
	const FString Key = LiveOpsCacheKey(TEXT("events"), Env);
	const FMultiplayerLiveOpsCacheEntry* Entry = bUseCache ? LiveOpsCache.Find(Key) : nullptr;
	const int32 Revision = Entry ? Entry->Revision : -1;
	const FString Etag = Entry ? Entry->Etag : FString();
	const bool bHasEntry = Entry != nullptr;
	const FString CachedBody = Entry ? Entry->ResponseBody : FString();
	const FString CachedEtag = Entry ? Entry->Etag : FString();

	TMap<FString, FString> Headers;
	if (!Etag.IsEmpty())
	{
		Headers.Add(TEXT("If-None-Match"), Etag);
	}
	SendWithHeaders(TEXT("GET"), LiveOpsReadEndpoint(TEXT("/liveops/events"), Env, Revision),
		FString(), FString(), Headers,
		[this, Key, bHasEntry, CachedBody, CachedEtag, OnComplete](const FMultiplayerResponse& Response) mutable
		{
			if (!Response.bTransportError && Response.HttpStatus == 304 && bHasEntry)
			{
				FMultiplayerLiveOpsEventsResult Cached =
					MichitaiMultiplayerLiveOpsJson::ParseEventsResponse(CachedBody, 304, CachedEtag);
				Cached.bSuccess = true;
				Cached.Error.Reset();
				Cached.bCacheHit = true;
				if (OnComplete) OnComplete(Cached);
				return;
			}
			FMultiplayerLiveOpsEventsResult Parsed;
			if (Response.bTransportError)
			{
				Parsed.Error = Response.TransportError;
			}
			else
			{
				Parsed = MichitaiMultiplayerLiveOpsJson::ParseEventsResponse(Response.Body, Response.HttpStatus, ResponseEtag(Response));
			}
			if (Parsed.bSuccess)
			{
				FMultiplayerLiveOpsCacheEntry& Store = LiveOpsCache.FindOrAdd(Key);
				Store.ResponseBody = Response.Body;
				Store.Etag = Parsed.Etag;
				Store.Revision = Parsed.Revision;
				Store.CachedAtMs = NowMs();
				if (OnComplete) OnComplete(Parsed);
				return;
			}
			if (bHasEntry)
			{
				FMultiplayerLiveOpsEventsResult Cached =
					MichitaiMultiplayerLiveOpsJson::ParseEventsResponse(CachedBody, Response.HttpStatus, CachedEtag);
				Cached.bSuccess = true;
				Cached.bCacheHit = true;
				Cached.bOfflineFallback = true;
				Cached.CacheError = Parsed.Error.IsEmpty() ? TEXT("LiveOps read failed") : Parsed.Error;
				if (OnComplete) OnComplete(Cached);
				return;
			}
			if (OnComplete) OnComplete(Parsed);
		});
}

FString UMultiplayerSubsystem::ExportLiveOpsCache() const
{
	TArray<TSharedPtr<FJsonValue>> Entries;
	for (const TPair<FString, FMultiplayerLiveOpsCacheEntry>& Pair : LiveOpsCache)
	{
		FString Resource, Environment;
		if (!Pair.Key.Split(TEXT(":"), &Resource, &Environment)) continue;

		TSharedPtr<FJsonObject> ResponseObject;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Pair.Value.ResponseBody);
		if (!FJsonSerializer::Deserialize(Reader, ResponseObject) || !ResponseObject.IsValid()) continue;

		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("resource"), Resource);
		Item->SetStringField(TEXT("environment"), Environment);
		Item->SetObjectField(TEXT("response"), ResponseObject);
		Item->SetStringField(TEXT("etag"), Pair.Value.Etag);
		Item->SetNumberField(TEXT("cached_at_ms"), static_cast<double>(Pair.Value.CachedAtMs));
		Entries.Add(MakeShared<FJsonValueObject>(Item));
	}
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schema"), 1);
	Root->SetArrayField(TEXT("entries"), Entries);
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
	return Out;
}

int32 UMultiplayerSubsystem::ImportLiveOpsCache(const FString& SnapshotJson)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(SnapshotJson);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return 0;

	TMap<FString, FMultiplayerLiveOpsCacheEntry> Next;
	const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
	if (Root->TryGetArrayField(TEXT("entries"), Entries) && Entries != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Entries)
		{
			if (!Value.IsValid()) continue;
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			if (!Item.IsValid()) continue;
			FString Resource, Environment, Etag;
			Item->TryGetStringField(TEXT("resource"), Resource);
			Item->TryGetStringField(TEXT("environment"), Environment);
			Item->TryGetStringField(TEXT("etag"), Etag);
			if (Resource != TEXT("config") && Resource != TEXT("events")) continue;
			if (Environment.IsEmpty()) Environment = TEXT("production");

			const TSharedPtr<FJsonObject>* ResponseObject = nullptr;
			if (!Item->TryGetObjectField(TEXT("response"), ResponseObject) || ResponseObject == nullptr || !(*ResponseObject).IsValid()) continue;
			double Revision = -1.0;
			if (!(*ResponseObject)->TryGetNumberField(TEXT("revision"), Revision)) continue;

			FString BodyText;
			const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
				TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&BodyText);
			FJsonSerializer::Serialize((*ResponseObject).ToSharedRef(), Writer);

			FMultiplayerLiveOpsCacheEntry Entry;
			Entry.ResponseBody = BodyText;
			Entry.Etag = Etag;
			Entry.Revision = static_cast<int32>(Revision);
			double CachedAt = 0.0;
			Item->TryGetNumberField(TEXT("cached_at_ms"), CachedAt);
			Entry.CachedAtMs = static_cast<int64>(CachedAt);
			Next.Add(LiveOpsCacheKey(Resource, Environment), Entry);
		}
	}
	LiveOpsCache = MoveTemp(Next);
	return LiveOpsCache.Num();
}

void UMultiplayerSubsystem::InvalidateLiveOpsCache(const FString& Resource, const FString& Environment)
{
	if (Resource.IsEmpty())
	{
		LiveOpsCache.Reset();
		return;
	}
	LiveOpsCache.Remove(LiveOpsCacheKey(Resource, Environment));
}

void UMultiplayerSubsystem::GetPlayerCampaigns(const FString& PlayerToken, const FString& Environment,
	TFunction<void(const FMultiplayerCampaignsResult&)> OnComplete)
{
	const FString Endpoint = TEXT("/api/module/liveops/player/campaigns?environment=") + LiveOpsUrlEncode(LiveOpsEnvironment(Environment));
	Send(TEXT("GET"), Endpoint, FString(), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerCampaignsResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseCampaignsResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::TriggerCampaign(const FString& PlayerToken, const FString& CampaignId, const FString& Environment,
	TFunction<void(const FMultiplayerCampaignTriggerResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("/api/module/liveops/player/campaigns/trigger"),
		MichitaiMultiplayerLiveOpsJson::SerializeCampaignTrigger(CampaignId, Environment), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerCampaignTriggerResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseCampaignTriggerResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::SetCampaignOptOut(const FString& PlayerToken, bool bOptOut,
	TFunction<void(const FMultiplayerOptOutResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("/api/module/liveops/player/campaigns/optout"),
		MichitaiMultiplayerLiveOpsJson::SerializeCampaignOptOut(bOptOut), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerOptOutResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseOptOutResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::ClaimReward(const FString& PlayerToken, const FString& RewardId, const FString& Environment,
	TFunction<void(const FMultiplayerRewardClaimResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("/api/module/liveops/rewards/") + LiveOpsUrlEncode(RewardId) + TEXT("/claim"),
		MichitaiMultiplayerLiveOpsJson::SerializeEnvironmentOnly(Environment), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerRewardClaimResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseRewardClaimResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::MintReferralCode(const FString& PlayerToken, const FString& ProgramId, const FString& Environment,
	TFunction<void(const FMultiplayerReferralCodeResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("/api/module/growth/codes"),
		MichitaiMultiplayerLiveOpsJson::SerializeReferralCodeMint(ProgramId, Environment), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerReferralCodeResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseReferralCodeResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::ClaimReferral(const FString& PlayerToken, const FString& Code, const FString& Environment,
	TFunction<void(const FMultiplayerReferralClaimResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("/api/module/growth/referrals"),
		MichitaiMultiplayerLiveOpsJson::SerializeReferralClaim(Code, Environment), PlayerToken,
		[OnComplete](const FMultiplayerResponse& Response)
		{
			if (Response.bTransportError)
			{
				FMultiplayerReferralClaimResult Result;
				Result.Error = Response.TransportError;
				if (OnComplete) OnComplete(Result);
				return;
			}
			if (OnComplete) OnComplete(MichitaiMultiplayerLiveOpsJson::ParseReferralClaimResponse(Response.Body, Response.HttpStatus));
		});
}
