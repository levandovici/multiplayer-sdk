using System;
using System.Collections.Generic;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>Published remote-config document, or a cache-served copy.</summary>
    public class LiveOpsConfigResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("revision")] public int Revision { get; set; }
        [JsonPropertyName("revision_hash")] public string? RevisionHash { get; set; }
        [JsonPropertyName("default")] public bool Default { get; set; }
        [JsonPropertyName("client_revision")] public int? ClientRevision { get; set; }
        [JsonPropertyName("stale")] public bool Stale { get; set; }
        [JsonPropertyName("config")] public JsonElement Config { get; set; }
        [JsonIgnore] public bool CacheHit { get; set; }
        [JsonIgnore] public bool OfflineFallback { get; set; }
        [JsonIgnore] public string? CacheError { get; set; }
    }

    /// <summary>Typed schedule state for one LiveOps event. Payload remains endpoint JSON.</summary>
    public class LiveOpsEventState
    {
        [JsonPropertyName("id")] public string Id { get; set; } = string.Empty;
        [JsonPropertyName("name")] public string Name { get; set; } = string.Empty;
        [JsonPropertyName("starts_at")] public string StartsAt { get; set; } = string.Empty;
        [JsonPropertyName("ends_at")] public string EndsAt { get; set; } = string.Empty;
        [JsonPropertyName("starts_ms")] public long StartsMs { get; set; }
        [JsonPropertyName("ends_ms")] public long EndsMs { get; set; }
        [JsonPropertyName("state")] public string State { get; set; } = string.Empty;
        [JsonPropertyName("payload")] public JsonElement Payload { get; set; }
    }

    /// <summary>Scheduled and active LiveOps events, or a cache-served copy.</summary>
    public class LiveOpsEventsResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("revision")] public int Revision { get; set; }
        [JsonPropertyName("revision_hash")] public string? RevisionHash { get; set; }
        [JsonPropertyName("default")] public bool Default { get; set; }
        [JsonPropertyName("events")] public List<LiveOpsEventState> Events { get; set; } = new();
        [JsonIgnore] public bool CacheHit { get; set; }
        [JsonIgnore] public bool OfflineFallback { get; set; }
        [JsonIgnore] public string? CacheError { get; set; }
    }

    /// <summary>Player-visible campaign payload and trigger metadata.</summary>
    public class PlayerCampaign
    {
        [JsonPropertyName("campaign_id")] public string CampaignId { get; set; } = string.Empty;
        [JsonPropertyName("name")] public string Name { get; set; } = string.Empty;
        [JsonPropertyName("payload")] public JsonElement Payload { get; set; }
        [JsonPropertyName("trigger_event")] public string? TriggerEvent { get; set; }
        [JsonPropertyName("starts_at")] public string StartsAt { get; set; } = string.Empty;
        [JsonPropertyName("ends_at")] public string EndsAt { get; set; } = string.Empty;
    }

    public class PlayerCampaignsResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("campaigns")] public List<PlayerCampaign> Campaigns { get; set; } = new();
        [JsonPropertyName("opted_out")] public bool OptedOut { get; set; }
    }

    public class CampaignTriggerResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("campaign_id")] public string CampaignId { get; set; } = string.Empty;
        [JsonPropertyName("trigger_event")] public string? TriggerEvent { get; set; }
        [JsonPropertyName("recorded")] public bool Recorded { get; set; }
        [JsonPropertyName("first_triggered_at")] public string? FirstTriggeredAt { get; set; }
    }

    public class CampaignOptOutResponse : ApiResponse
    {
        [JsonPropertyName("opted_out")] public bool OptedOut { get; set; }
    }

    public class RewardClaimResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("reward_id")] public string RewardId { get; set; } = string.Empty;
        [JsonPropertyName("period_index")] public long PeriodIndex { get; set; }
        [JsonPropertyName("items")] public JsonElement Items { get; set; }
        [JsonPropertyName("already_claimed")] public bool AlreadyClaimed { get; set; }
        [JsonPropertyName("claimed_at")] public string ClaimedAt { get; set; } = string.Empty;
    }

    public class ReferralCodeResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("program_id")] public string ProgramId { get; set; } = string.Empty;
        [JsonPropertyName("code")] public string Code { get; set; } = string.Empty;
        [JsonPropertyName("created_at")] public string CreatedAt { get; set; } = string.Empty;
        [JsonPropertyName("minted")] public bool Minted { get; set; }
    }

    public class ReferralClaimResponse : ApiResponse
    {
        [JsonPropertyName("environment")] public string Environment { get; set; } = string.Empty;
        [JsonPropertyName("program_id")] public string ProgramId { get; set; } = string.Empty;
        [JsonPropertyName("state")] public string State { get; set; } = string.Empty;
        [JsonPropertyName("qualified")] public bool Qualified { get; set; }
        [JsonPropertyName("inviter_player_id")] public int InviterPlayerId { get; set; }
        [JsonPropertyName("milestone_achievement")] public string? MilestoneAchievement { get; set; }
        [JsonPropertyName("attributed_at")] public string AttributedAt { get; set; } = string.Empty;
        [JsonPropertyName("qualified_at")] public string? QualifiedAt { get; set; }
    }
}
