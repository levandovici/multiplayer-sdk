using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Logic
{
    /// <summary>Response envelope for POST /logic/{query,command,status}.</summary>
    public sealed class LogicResponse : ApiResponse
    {
        [JsonPropertyName("code")] public string? Code { get; set; }
        [JsonPropertyName("name")] public string? Name { get; set; }
        [JsonPropertyName("operation_id")] public string? OperationId { get; set; }
        [JsonPropertyName("status")] public string? Status { get; set; }
        [JsonPropertyName("contract")] public int Contract { get; set; }
        [JsonPropertyName("generation")] public int Generation { get; set; }
        [JsonPropertyName("release_id")] public string? ReleaseId { get; set; }
        [JsonPropertyName("versions")] public Dictionary<string, int>? Versions { get; set; }
        [JsonPropertyName("data")] public Dictionary<string, JsonElement>? Data { get; set; }
        [JsonPropertyName("replayed")] public bool Replayed { get; set; }
        [JsonPropertyName("charged")] public bool Charged { get; set; }
        [JsonPropertyName("charge_units")] public int ChargeUnits { get; set; }
        [JsonPropertyName("charge_period")] public string? ChargePeriod { get; set; }
        [JsonPropertyName("retry_after")] public int RetryAfter { get; set; }

        [JsonIgnore] public bool IsStaleContract => HttpStatusCode == 409 && (Code == "stale_contract" || Error == "stale_contract");
        [JsonIgnore] public bool IsVersionConflict => HttpStatusCode == 409 && (Code == "version_conflict" || Error == "version_conflict");
        [JsonIgnore] public bool IsDirectAccessDisabled => HttpStatusCode == 403 && (Code == "direct_access_disabled" || Error == "direct_access_disabled");
        [JsonIgnore] public bool IsWrongHome => HttpStatusCode == 421 || Code == "wrong_home" || Error == "wrong_home";
        [JsonIgnore] public bool ShouldBackoff => HttpStatusCode == 429 || HttpStatusCode == 503;
    }

    /// <summary>Minimal participant-scoped status returned by POST /api/module/dvs action=platform_status.</summary>
    public sealed class PlatformDvsStatusResponse : ApiResponse
    {
        [JsonPropertyName("code")] public string? Code { get; set; }
        [JsonPropertyName("match_id")] public string? MatchId { get; set; }
        [JsonPropertyName("status")] public string? Status { get; set; }
        [JsonPropertyName("reason")] public string? Reason { get; set; }
        [JsonPropertyName("decided_ms")] public long? DecidedMs { get; set; }
        [JsonPropertyName("dispatch_state")] public string? DispatchState { get; set; }
        [JsonPropertyName("effect_state")] public string? EffectState { get; set; }
        [JsonPropertyName("protected_writes")] public int ProtectedWrites { get; set; }
    }

    /// <summary>
    /// Backend Logic gameplay helper (API 5.08 / 5.11).
    /// Never transmits X-Api-Private-Token or runner credentials.
    /// </summary>
    public sealed class LogicClient
    {
        private readonly Client _client;

        public LogicClient(Client client)
        {
            _client = client ?? throw new ArgumentNullException(nameof(client));
        }

        public Task<GameCapabilities> GetCapabilitiesAsync(CancellationToken ct = default)
            => _client.GetCapabilitiesAsync(ct);

        public Task<LogicResponse> QueryAsync(string playerToken, string name, int contract, object? input = null, CancellationToken ct = default)
            => _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/query"), new
            {
                name,
                contract,
                input = input ?? new { }
            }, ct, playerToken);

        public Task<LogicResponse> CommandAsync(
            string playerToken,
            string name,
            int contract,
            string? operationId = null,
            Dictionary<string, int>? expected = null,
            object? input = null,
            CancellationToken ct = default)
        {
            var body = new Dictionary<string, object>
            {
                ["name"] = name,
                ["contract"] = contract,
                ["operation_id"] = OperationIds.Resolve(operationId),
                ["input"] = input ?? new { }
            };
            if (expected != null)
            {
                body["expected"] = expected;
            }
            return _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/command"), body, ct, playerToken);
        }

        public Task<LogicResponse> StatusAsync(string playerToken, string operationId, CancellationToken ct = default)
            => _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/status"), new
            {
                operation_id = operationId
            }, ct, playerToken);

        public Task<PlatformDvsStatusResponse> GetPlatformDvsStatusAsync(
            string playerToken,
            string matchId,
            string environment = "production",
            CancellationToken ct = default)
            => _client.Send<PlatformDvsStatusResponse>(HttpMethod.Post, _client.Url("/api/module/dvs"), new
            {
                action = "platform_status",
                match_id = matchId,
                environment = string.IsNullOrEmpty(environment) ? "production" : environment
            }, ct, playerToken);
    }
}
