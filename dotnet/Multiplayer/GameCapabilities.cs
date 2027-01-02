using System;
using System.Text.Json.Serialization;

namespace Michitai.Multiplayer
{
    /// <summary>Optional features explicitly advertised by the authenticated game home.</summary>
    public sealed class GameCapabilities : ApiResponse
    {
        public sealed class AnalyticsLimits
        {
            [JsonPropertyName("max_events")] public int MaxEvents { get; set; }
            [JsonPropertyName("max_batch_bytes")] public int MaxBatchBytes { get; set; }
        }

        public sealed class AnalyticsFeature
        {
            [JsonPropertyName("schema")] public int Schema { get; set; }
            [JsonPropertyName("limits")] public AnalyticsLimits? Limits { get; set; }
        }

        public sealed class LogicLimits
        {
            [JsonPropertyName("max_request_bytes")] public int MaxRequestBytes { get; set; }
            [JsonPropertyName("reply_window_seconds")] public int ReplyWindowSeconds { get; set; }
        }

        public sealed class LogicFeature
        {
            [JsonPropertyName("schema")] public int Schema { get; set; }
            [JsonPropertyName("version")] public string? Version { get; set; }
            [JsonPropertyName("access_mode")] public string? AccessMode { get; set; }
            [JsonPropertyName("contract")] public int Contract { get; set; }
            [JsonPropertyName("available")] public bool Available { get; set; }
            [JsonPropertyName("status")] public string? Status { get; set; }
            [JsonPropertyName("endpoints")] public string[]? Endpoints { get; set; }
            [JsonPropertyName("limits")] public LogicLimits? Limits { get; set; }
        }

        public sealed class FeatureSet
        {
            [JsonPropertyName("analytics_batch")] public AnalyticsFeature? AnalyticsBatch { get; set; }
            [JsonPropertyName("logic")] public LogicFeature? Logic { get; set; }
        }

        [JsonPropertyName("schema")] public int Schema { get; set; }
        [JsonPropertyName("features")] public FeatureSet? Features { get; set; }

        [JsonIgnore]
        public bool AnalyticsEnabled => Success && HttpStatusCode == 200 && Schema == 1
            && Features?.AnalyticsBatch?.Schema == 1 && Features.AnalyticsBatch.Limits != null
            && Features.AnalyticsBatch.Limits.MaxEvents > 0 && Features.AnalyticsBatch.Limits.MaxBatchBytes > 0;

        [JsonIgnore]
        public int MaxEvents => AnalyticsEnabled ? Math.Min(25, Features!.AnalyticsBatch!.Limits!.MaxEvents) : 0;

        [JsonIgnore]
        public int MaxBatchBytes => AnalyticsEnabled ? Math.Min(65536, Features!.AnalyticsBatch!.Limits!.MaxBatchBytes) : 0;

        [JsonIgnore]
        public bool LogicEnabled => Success && HttpStatusCode == 200 && Schema == 1
            && Features?.Logic?.Schema == 1 && Features.Logic.Available && Features.Logic.Contract > 0;

        [JsonIgnore]
        public int LogicContract => Features?.Logic?.Contract ?? 0;

        [JsonIgnore]
        public string LogicAccessMode => !string.IsNullOrEmpty(Features?.Logic?.AccessMode)
            ? Features!.Logic!.AccessMode! : "direct";
    }
}
