#include "MultiplayerLiveOpsJson.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace
{
	FString SerializeObject(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ParseObject(const FString& Body)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
		{
			return nullptr;
		}
		return Object;
	}

	FString OptString(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return FString();
		FString Out;
		if (Object->TryGetStringField(Field, Out)) return Out;
		return FString();
	}

	/** Re-serializes a nested object field back to a condensed JSON string so
	 *  opaque server documents survive the typed mapping without loss. */
	FString OptNestedJson(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return FString();
		const TSharedPtr<FJsonObject>* Nested = nullptr;
		if (!Object->TryGetObjectField(Field, Nested) || Nested == nullptr || !Nested->IsValid())
		{
			return FString();
		}
		return SerializeObject(*Nested);
	}

	bool OptBool(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return false;
		bool Out = false;
		Object->TryGetBoolField(Field, Out);
		return Out;
	}

	int64 OptInt64(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return 0;
		double Number = 0.0;
		if (Object->TryGetNumberField(Field, Number)) return static_cast<int64>(Number);
		return 0;
	}

	void FillError(bool& bSuccess, FString& Error, const TSharedPtr<FJsonObject>& Object)
	{
		bSuccess = false;
		Error.Reset();
		if (!Object.IsValid())
		{
			Error = TEXT("invalid response");
			return;
		}
		Object->TryGetBoolField(TEXT("success"), bSuccess);
		FString ParsedError;
		if (Object->TryGetStringField(TEXT("error"), ParsedError))
		{
			Error = ParsedError;
		}
	}

	FString EnvironmentOrDefault(const FString& Environment)
	{
		return Environment.IsEmpty() ? TEXT("production") : Environment;
	}
}

namespace MichitaiMultiplayerLiveOpsJson
{
	FString SerializeCampaignTrigger(const FString& CampaignId, const FString& Environment)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("environment"), EnvironmentOrDefault(Environment));
		Object->SetStringField(TEXT("campaign_id"), CampaignId);
		return SerializeObject(Object);
	}

	FString SerializeCampaignOptOut(bool bOptOut)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetBoolField(TEXT("opt_out"), bOptOut);
		return SerializeObject(Object);
	}

	FString SerializeEnvironmentOnly(const FString& Environment)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("environment"), EnvironmentOrDefault(Environment));
		return SerializeObject(Object);
	}

	FString SerializeReferralCodeMint(const FString& ProgramId, const FString& Environment)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("environment"), EnvironmentOrDefault(Environment));
		Object->SetStringField(TEXT("program_id"), ProgramId);
		return SerializeObject(Object);
	}

	FString SerializeReferralClaim(const FString& Code, const FString& Environment)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("environment"), EnvironmentOrDefault(Environment));
		Object->SetStringField(TEXT("code"), Code);
		return SerializeObject(Object);
	}

	FMultiplayerLiveOpsConfigResult ParseConfigResponse(const FString& Body, int32 HttpStatus, const FString& Etag)
	{
		FMultiplayerLiveOpsConfigResult Result;
		Result.HttpStatus = HttpStatus;
		Result.Etag = Etag;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.Revision = static_cast<int32>(OptInt64(Object, TEXT("revision")));
		Result.RevisionHash = OptString(Object, TEXT("revision_hash"));
		Result.bIsDefault = OptBool(Object, TEXT("default"));
		Result.bStale = OptBool(Object, TEXT("stale"));
		Result.ConfigJson = OptNestedJson(Object, TEXT("config"));
		if (Object->HasField(TEXT("client_revision")))
		{
			Result.ClientRevision = static_cast<int32>(OptInt64(Object, TEXT("client_revision")));
		}
		return Result;
	}

	FMultiplayerLiveOpsEventsResult ParseEventsResponse(const FString& Body, int32 HttpStatus, const FString& Etag)
	{
		FMultiplayerLiveOpsEventsResult Result;
		Result.HttpStatus = HttpStatus;
		Result.Etag = Etag;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.Revision = static_cast<int32>(OptInt64(Object, TEXT("revision")));
		Result.RevisionHash = OptString(Object, TEXT("revision_hash"));
		Result.bIsDefault = OptBool(Object, TEXT("default"));

		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (Object->TryGetArrayField(TEXT("events"), Items) && Items != nullptr)
		{
			for (const TSharedPtr<FJsonValue>& Item : *Items)
			{
				if (!Item.IsValid()) continue;
				const TSharedPtr<FJsonObject> Event = Item->AsObject();
				if (!Event.IsValid()) continue;
				FMultiplayerLiveOpsEventState State;
				State.Id = OptString(Event, TEXT("id"));
				State.Name = OptString(Event, TEXT("name"));
				State.StartsAt = OptString(Event, TEXT("starts_at"));
				State.EndsAt = OptString(Event, TEXT("ends_at"));
				State.StartsMs = OptInt64(Event, TEXT("starts_ms"));
				State.EndsMs = OptInt64(Event, TEXT("ends_ms"));
				State.State = OptString(Event, TEXT("state"));
				State.PayloadJson = OptNestedJson(Event, TEXT("payload"));
				Result.Events.Add(State);
			}
		}
		return Result;
	}

	FMultiplayerCampaignsResult ParseCampaignsResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerCampaignsResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.bOptedOut = OptBool(Object, TEXT("opted_out"));

		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (Object->TryGetArrayField(TEXT("campaigns"), Items) && Items != nullptr)
		{
			for (const TSharedPtr<FJsonValue>& Item : *Items)
			{
				if (!Item.IsValid()) continue;
				const TSharedPtr<FJsonObject> Campaign = Item->AsObject();
				if (!Campaign.IsValid()) continue;
				FMultiplayerPlayerCampaign Entry;
				Entry.CampaignId = OptString(Campaign, TEXT("campaign_id"));
				Entry.Name = OptString(Campaign, TEXT("name"));
				Entry.PayloadJson = OptNestedJson(Campaign, TEXT("payload"));
				Entry.TriggerEvent = OptString(Campaign, TEXT("trigger_event"));
				Entry.StartsAt = OptString(Campaign, TEXT("starts_at"));
				Entry.EndsAt = OptString(Campaign, TEXT("ends_at"));
				Result.Campaigns.Add(Entry);
			}
		}
		return Result;
	}

	FMultiplayerCampaignTriggerResult ParseCampaignTriggerResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerCampaignTriggerResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.CampaignId = OptString(Object, TEXT("campaign_id"));
		Result.TriggerEvent = OptString(Object, TEXT("trigger_event"));
		Result.bRecorded = OptBool(Object, TEXT("recorded"));
		Result.FirstTriggeredAt = OptString(Object, TEXT("first_triggered_at"));
		return Result;
	}

	FMultiplayerOptOutResult ParseOptOutResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerOptOutResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.bOptedOut = OptBool(Object, TEXT("opted_out"));
		return Result;
	}

	FMultiplayerRewardClaimResult ParseRewardClaimResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRewardClaimResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.RewardId = OptString(Object, TEXT("reward_id"));
		Result.PeriodIndex = OptInt64(Object, TEXT("period_index"));
		Result.ItemsJson = OptNestedJson(Object, TEXT("items"));
		Result.bAlreadyClaimed = OptBool(Object, TEXT("already_claimed"));
		Result.ClaimedAt = OptString(Object, TEXT("claimed_at"));
		return Result;
	}

	FMultiplayerReferralCodeResult ParseReferralCodeResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerReferralCodeResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.ProgramId = OptString(Object, TEXT("program_id"));
		Result.Code = OptString(Object, TEXT("code"));
		Result.CreatedAt = OptString(Object, TEXT("created_at"));
		Result.bMinted = OptBool(Object, TEXT("minted"));
		return Result;
	}

	FMultiplayerReferralClaimResult ParseReferralClaimResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerReferralClaimResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		FillError(Result.bSuccess, Result.Error, Object);
		if (!Object.IsValid()) return Result;

		Result.Environment = OptString(Object, TEXT("environment"));
		Result.ProgramId = OptString(Object, TEXT("program_id"));
		Result.State = OptString(Object, TEXT("state"));
		Result.bQualified = OptBool(Object, TEXT("qualified"));
		Result.InviterPlayerId = static_cast<int32>(OptInt64(Object, TEXT("inviter_player_id")));
		Result.MilestoneAchievement = OptString(Object, TEXT("milestone_achievement"));
		Result.AttributedAt = OptString(Object, TEXT("attributed_at"));
		Result.QualifiedAt = OptString(Object, TEXT("qualified_at"));
		return Result;
	}
}
