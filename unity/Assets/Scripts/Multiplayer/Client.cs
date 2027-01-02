using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;
using Michitai.Multiplayer.Errors;

namespace Michitai.Multiplayer
{
    /// <summary>
    /// Main HTTP client for communicating with the Michitai Multiplayer API in Unity.
    /// Handles authentication, serialization with JsonUtility, and HTTP requests with comprehensive error handling.
    /// Supports Unity-specific JSON formatting for compatibility with Unity's serialization system.
    /// </summary>
    public class Client
    {
        /// <summary>Read raw_json for the full wire document, including nested JSON.</summary>
        [Serializable]
        public sealed class JsonResponse : ApiResponse { }

        // Game home. Omit the player token only for lookup_manifest.
        public Task<JsonResponse> DvsAsync(string json, string playerToken = null, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/dvs"), ct: ct, playerToken: playerToken, rawJson: json);

        public Task<JsonResponse> GetRoomStateCheckpointAsync(string playerToken, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Get, Url("core/game_room.php/state/checkpoint"), ct: ct, playerToken: playerToken);

        public Task<JsonResponse> SaveRoomStateCheckpointAsync(string playerToken, string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("core/game_room.php/state/checkpoint"), ct: ct, playerToken: playerToken, rawJson: json);

        public Task<JsonResponse> CreateMreRoomAsync(string playerToken, string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("module/net.php/create"), ct: ct, playerToken: playerToken, rawJson: json);

        public Task<JsonResponse> JoinMreRoomAsync(string playerToken, string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("module/net.php/join"), ct: ct, playerToken: playerToken, rawJson: json);

        public Task<JsonResponse> IssueMreConnectTicketAsync(string playerToken, string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("module/net.php/ticket"), ct: ct, playerToken: playerToken, rawJson: json);

        // Publisher tools only. Use central for manifests and the game home for LiveOps and growth.
        public Task<JsonResponse> ManageDvsManifestAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/dvs/manifest"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> CreateGrowthProgramAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/growth/programs"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> ListGrowthProgramsAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/growth/programs/list"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> CreateLiveOpsCampaignAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/campaigns"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> ListLiveOpsCampaignsAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/campaigns/list"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> CompareLiveOpsCampaignOutcomesAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/campaigns/outcomes"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> TransitionLiveOpsCampaignAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/campaigns/transition"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> UpdateLiveOpsCampaignAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/campaigns/update"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> CreateLiveOpsDraftAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/config/draft"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> PreviewLiveOpsConfigAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/config/preview"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> PublishLiveOpsConfigAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/config/publish"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> ListLiveOpsRevisionsAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/config/revisions"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> RollbackLiveOpsConfigAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/config/rollback"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> CreateLiveOpsRewardAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/rewards"), ct: ct, includePrivateToken: true, rawJson: json);

        public Task<JsonResponse> ListLiveOpsRewardsAsync(string json, CancellationToken ct = default)
            => Send<JsonResponse>(HttpMethod.Post, Url("/api/module/liveops/rewards/list"), ct: ct, includePrivateToken: true, rawJson: json);

        private readonly string _apiToken;
        private readonly string _apiPrivateToken;
        private readonly string _baseUrl;
        private readonly HttpClient _http;
        private readonly Errors.ILogger _logger;
        private readonly bool _useUnityFormat;
        private readonly bool _debugLogging;

        /// <summary>Best-effort local token budget mirror updated from every response.</summary>
        public readonly TokenBudget TokenBudget = new TokenBudget();

        /// <summary>Optional, memory-only schema-1 gameplay events. Disabled until explicitly initialized.</summary>
        public SessionAnalytics Analytics { get; }

        /// <summary>Probe the current home. Older homes may return 404.</summary>
        public Task<GameCapabilities> GetCapabilitiesAsync(CancellationToken ct = default)
            => Send<GameCapabilities>(HttpMethod.Get, Url("core/capabilities.php"), ct: ct);

        /// <summary>
        /// Initializes a new instance of the Client class for Unity.
        /// </summary>
        /// <param name="apiToken">Public API token for game identification.</param>
        /// <param name="apiPrivateToken">Private API token for admin operations (optional — omit it
        /// in shipped/game clients; admin endpoints then throw InvalidOperationException).</param>
        /// <param name="baseUrl">Base URL for the API (default: https://api.michitai.com/api).</param>
        /// <param name="logger">Optional logger for debugging and error tracking (default: ConsoleLogger).</param>
        /// <param name="httpClient">Optional custom HTTP client. Disable redirects on its handler to protect game and player headers.</param>
        /// <param name="useUnityFormat">Whether to use Unity-specific JSON formatting (default: true).</param>
        /// <param name="debugLogging">Log full request/response bodies (default: false — responses can contain credentials, keep off in builds).</param>
        /// <exception cref="ArgumentNullException">Thrown when apiToken is null.</exception>
        public Client(string apiToken, string apiPrivateToken = "", string baseUrl = "https://api.michitai.com/api",
                       Errors.ILogger logger = null, HttpClient httpClient = null, bool useUnityFormat = true,
                       bool debugLogging = false)
        {
            _apiToken = apiToken ?? throw new ArgumentNullException(nameof(apiToken));
            _apiPrivateToken = apiPrivateToken ?? throw new ArgumentNullException(nameof(apiPrivateToken));
            _baseUrl = baseUrl.EndsWith("/") ? baseUrl : baseUrl + "/";
            _logger = logger ?? new ConsoleLogger();
            _http = httpClient ?? new HttpClient(new HttpClientHandler { AllowAutoRedirect = false })
                { Timeout = TimeSpan.FromSeconds(30) };
            Analytics = new SessionAnalytics(this, Guid.NewGuid, () => DateTimeOffset.UtcNow);
            _useUnityFormat = useUnityFormat;
            _debugLogging = debugLogging;
        }

        /// <summary>
        /// Generates a URL for an API endpoint with Unity format support.
        /// Credentials are never placed in the URL — they are sent as headers by <see cref="Send{T}"/>.
        /// </summary>
        /// <param name="endpoint">The API endpoint path.</param>
        /// <param name="extra">Additional query parameters, with or without a leading '?' or '&amp;'.</param>
        /// <returns>Complete URL with format parameter, without credentials.</returns>
        internal string Url(string endpoint, string extra = "")
        {
            string format = _useUnityFormat ? "unity" : "json";
            string normalized = extra.StartsWith("?") || extra.StartsWith("&")
                ? extra.Substring(1)
                : extra;
            string target = endpoint.StartsWith("/")
                ? (_baseUrl.EndsWith("/api/") ? _baseUrl.Substring(0, _baseUrl.Length - 5) : _baseUrl.TrimEnd('/')) + endpoint
                : _baseUrl + endpoint;
            return $"{target}?format={format}{(normalized.Length > 0 ? "&" + normalized : "")}";
        }

        private static string SerializeBody(object body)
        {
            if (body is string scalar)
            {
                return SerializeJsonString(scalar);
            }
            return JsonUtility.ToJson(body);
        }

        private static string SerializeJsonString(string value)
        {
            const char backslash = (char)92;
            var json = new StringBuilder(value.Length + 2);
            json.Append('"');
            foreach (var ch in value)
            {
                if (ch == '"')
                {
                    json.Append(backslash).Append('"');
                }
                else if (ch == backslash)
                {
                    json.Append(backslash).Append(backslash);
                }
                else if (ch == (char)8)
                {
                    json.Append(backslash).Append('b');
                }
                else if (ch == (char)12)
                {
                    json.Append(backslash).Append('f');
                }
                else if (ch == (char)10)
                {
                    json.Append(backslash).Append('n');
                }
                else if (ch == (char)13)
                {
                    json.Append(backslash).Append('r');
                }
                else if (ch == (char)9)
                {
                    json.Append(backslash).Append('t');
                }
                else if (ch < ' ')
                {
                    json.Append(backslash).Append('u').Append(((int)ch).ToString("x4"));
                }
                else
                {
                    json.Append(ch);
                }
            }
            json.Append('"');
            return json.ToString();
        }

        /// <summary>
        /// Sends an HTTP request to the API and deserializes the response using JsonUtility.
        /// </summary>
        /// <typeparam name="T">The response type, must inherit from ApiResponse.</typeparam>
        /// <param name="method">The HTTP method (GET, POST, PUT, DELETE).</param>
        /// <param name="url">The complete URL to send the request to.</param>
        /// <param name="body">Optional request body to serialize as JSON.</param>
        /// <param name="ct">Cancellation token for async operation.</param>
        /// <param name="playerToken">Optional player token for player-scoped endpoints (sent as X-Game-Player-Token).</param>
        /// <param name="includePrivateToken">Send the admin X-Api-Private-Token header (admin endpoints only).</param>
        /// <param name="extraHeaders">Endpoint-specific headers. Credentials must use headers, never URL parameters.</param>
        /// <param name="rawJson">Exact JSON document to send instead of serializing <paramref name="body"/>.</param>
        /// <returns>Deserialized API response of type T.</returns>
        internal async Task<T> Send<T>(HttpMethod method, string url, object body = null,
            CancellationToken ct = default, string playerToken = null, bool includePrivateToken = false,
            System.Collections.Generic.IReadOnlyDictionary<string, string> extraHeaders = null, string rawJson = null) where T : ApiResponse, new()
        {
            var req = new HttpRequestMessage(method, url);
            req.Headers.TryAddWithoutValidation("X-Api-Token", _apiToken);
            if (playerToken != null)
            {
                req.Headers.TryAddWithoutValidation("X-Game-Player-Token", playerToken);
            }
            if (extraHeaders != null)
            {
                foreach (var header in extraHeaders)
                {
                    req.Headers.TryAddWithoutValidation(header.Key, header.Value);
                }
            }
            if (includePrivateToken)
            {
                if (string.IsNullOrEmpty(_apiPrivateToken))
                {
                    throw new InvalidOperationException(
                        "Admin operations require apiPrivateToken — construct Client with the private key (server-side tooling only).");
                }
                req.Headers.TryAddWithoutValidation("X-Api-Private-Token", _apiPrivateToken);
            }

            if (rawJson != null)
            {
                req.Content = new StringContent(rawJson, Encoding.UTF8, "application/json");
            }
            else if (body != null)
            {
                string jsonBody = SerializeBody(body);
                req.Content = new StringContent(jsonBody, Encoding.UTF8, "application/json");
            }

            var res = await _http.SendAsync(req, ct);
            string responseText = await res.Content.ReadAsStringAsync();

            if (_debugLogging)
            {
                _logger.Log($"API Response: {responseText}");
            }

            try
            {
                var response = string.IsNullOrEmpty(responseText) ? new T() : (JsonUtility.FromJson<T>(responseText) ?? new T());
                response.HttpStatusCode = (int)res.StatusCode;
                response.raw_json = responseText;
                if (res.Headers.TryGetValues("ETag", out var etagValues))
                {
                    response.etag = System.Linq.Enumerable.FirstOrDefault(etagValues);
                }
                TokenBudget.UpdateFromHeaders(res);
                response.token_budget = TokenBudget.Clone();

                if (!response.success && !string.IsNullOrEmpty(responseText))
                {
                    _logger.Error($"API Error: {response.error ?? "Unknown error"}");
                    // Don't throw exception - let caller handle the typed error
                }

                return response;
            }
            catch (Exception ex)
            {
                _logger.Warn(_debugLogging
                    ? $"JSON Deserialization Error. Raw: {responseText}. Exception: {ex.Message}"
                    : $"JSON Deserialization Error. Exception: {ex.Message}");

                // Return a default error response instead of throwing
                var errorResponse = new T();
                errorResponse.HttpStatusCode = (int)res.StatusCode;
                errorResponse.raw_json = responseText;
                if (res.Headers.TryGetValues("ETag", out var errorEtagValues))
                {
                    errorResponse.etag = System.Linq.Enumerable.FirstOrDefault(errorEtagValues);
                }
                errorResponse.success = false;
                errorResponse.error = "Failed to deserialize response";
                return errorResponse;
            }
        }
    }
}
