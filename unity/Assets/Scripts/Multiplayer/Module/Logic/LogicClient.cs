using System;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Logic
{
    /// <summary>Response envelope for POST /logic/{query,command,status}.</summary>
    [Serializable]
    public sealed class LogicResponse : ApiResponse
    {
        public string code;
        public string name;
        public string operation_id;
        public string status;
        public int contract;
        public int generation;
        public string release_id;
        public bool replayed;
        public bool charged;
        public int charge_units;
        public string charge_period;
        public int retry_after;

        public bool IsStaleContract => HttpStatusCode == 409 && (code == "stale_contract" || error == "stale_contract");
        public bool IsVersionConflict => HttpStatusCode == 409 && (code == "version_conflict" || error == "version_conflict");
        public bool IsDirectAccessDisabled => HttpStatusCode == 403 && (code == "direct_access_disabled" || error == "direct_access_disabled");
        public bool IsWrongHome => HttpStatusCode == 421 || code == "wrong_home" || error == "wrong_home";
        public bool ShouldBackoff => HttpStatusCode == 429 || HttpStatusCode == 503;
    }

    /// <summary>Minimal participant-scoped status returned by POST /api/module/dvs action=platform_status.</summary>
    [Serializable]
    public sealed class PlatformDvsStatusResponse : ApiResponse
    {
        public string code;
        public string match_id;
        public string status;
        public string reason;
        public long decided_ms;
        public string dispatch_state;
        public string effect_state;
        public int protected_writes;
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

        public Task<LogicResponse> QueryAsync(string playerToken, string name, int contract, string inputJson = "{}", CancellationToken ct = default)
        {
            var body = "{\"name\":" + Quote(name) + ",\"contract\":" + contract + ",\"input\":" + (string.IsNullOrWhiteSpace(inputJson) ? "{}" : inputJson) + "}";
            return _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/query"), ct: ct, playerToken: playerToken, rawJson: body);
        }

        public Task<LogicResponse> CommandAsync(string playerToken, string name, int contract, string operationId = null, string expectedJson = null, string inputJson = "{}", CancellationToken ct = default)
        {
            var opId = OperationIds.Resolve(operationId);
            var body = "{\"name\":" + Quote(name) + ",\"contract\":" + contract + ",\"operation_id\":" + Quote(opId) + ",\"input\":" + (string.IsNullOrWhiteSpace(inputJson) ? "{}" : inputJson);
            if (!string.IsNullOrWhiteSpace(expectedJson))
            {
                body += ",\"expected\":" + expectedJson;
            }
            body += "}";
            return _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/command"), ct: ct, playerToken: playerToken, rawJson: body);
        }

        public Task<LogicResponse> StatusAsync(string playerToken, string operationId, CancellationToken ct = default)
        {
            var body = "{\"operation_id\":" + Quote(operationId) + "}";
            return _client.Send<LogicResponse>(HttpMethod.Post, _client.Url("/api/module/logic/status"), ct: ct, playerToken: playerToken, rawJson: body);
        }

        public Task<PlatformDvsStatusResponse> GetPlatformDvsStatusAsync(string playerToken, string matchId, string environment = "production", CancellationToken ct = default)
        {
            var body = "{\"action\":\"platform_status\",\"match_id\":" + Quote(matchId) + ",\"environment\":" + Quote(string.IsNullOrEmpty(environment) ? "production" : environment) + "}";
            return _client.Send<PlatformDvsStatusResponse>(HttpMethod.Post, _client.Url("/api/module/dvs"), ct: ct, playerToken: playerToken, rawJson: body);
        }

        private static string Quote(string value)
        {
            if (value == null) return "null";
            return "\"" + value.Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("\n", "\\n").Replace("\r", "\\r").Replace("\t", "\\t") + "\"";
        }
    }
}
