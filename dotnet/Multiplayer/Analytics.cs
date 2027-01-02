using System;
using System.Collections.Generic;
using System.Globalization;
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer
{
    public enum TrackResult
    {
        Disabled, Paused, InvalidEvent, InvalidSession, InvalidTime, Full, TooLarge, Queued
    }

    public enum FlushStatus
    {
        Disabled, Paused, Busy, Empty, Expired, Accepted, PlayerCap, OwnerQuota, Throttled,
        Rejected, Unavailable, RefreshHome
    }

    /// <summary>Status of one deliberate flush attempt. RetryAfter is in seconds.</summary>
    public sealed class AnalyticsFlushResult
    {
        public FlushStatus Status { get; }
        public int HttpStatusCode { get; }
        public string Code { get; }
        public string RequestId { get; }
        public int RetryAfter { get; }
        public int Accepted { get; }
        public int Duplicates { get; }

        internal AnalyticsFlushResult(FlushStatus status, AnalyticsReceipt? receipt = null)
        {
            Status = status;
            HttpStatusCode = receipt?.HttpStatusCode ?? 0;
            Code = receipt?.Code ?? string.Empty;
            RequestId = receipt?.RequestId ?? string.Empty;
            RetryAfter = Math.Max(0, receipt?.RetryAfter ?? 0);
            if (status == FlushStatus.Accepted && receipt != null)
            {
                Accepted = receipt.Accepted;
                Duplicates = receipt.Duplicates;
            }
        }
    }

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
        public int MaxEvents => AnalyticsEnabled ? Math.Min(Analytics.BatchMaxEvents, Features!.AnalyticsBatch!.Limits!.MaxEvents) : 0;

        [JsonIgnore]
        public int MaxBatchBytes => AnalyticsEnabled ? Math.Min(Analytics.BatchMaxBytes, Features!.AnalyticsBatch!.Limits!.MaxBatchBytes) : 0;

        [JsonIgnore]
        public bool LogicEnabled => Success && HttpStatusCode == 200 && Schema == 1
            && Features?.Logic?.Schema == 1 && Features.Logic.Available && Features.Logic.Contract > 0;

        [JsonIgnore]
        public int LogicContract => Features?.Logic?.Contract ?? 0;

        [JsonIgnore]
        public string LogicAccessMode => !string.IsNullOrEmpty(Features?.Logic?.AccessMode)
            ? Features!.Logic!.AccessMode! : "direct";
    }

    internal sealed class AnalyticsReceipt : ApiResponse
    {
        [JsonPropertyName("accepted")] public int Accepted { get; set; }
        [JsonPropertyName("duplicates")] public int Duplicates { get; set; }
        [JsonPropertyName("request_id")] public string? RequestId { get; set; }
        [JsonPropertyName("code")] public string? Code { get; set; }
        [JsonPropertyName("retry_after")] public int RetryAfter { get; set; }
    }

    /// <summary>
    /// Explicit memory-only schema-1 analytics queue for one signed-in player.
    /// There is no disk persistence, background worker or automatic retry. After an
    /// ambiguous flush failure the exact batch and event identifiers are retained so
    /// the game can deliberately replay the same payload.
    /// </summary>
    public sealed class Analytics
    {
        public const int BatchMaxBytes = 65536;
        public const int BatchMaxEvents = 25;
        private static readonly string[] EventNames =
        {
            "session_started", "session_ended", "tutorial_started", "tutorial_completed",
            "level_started", "level_completed", "room_joined", "room_left",
            "match_started", "match_ended"
        };
        private static readonly HashSet<string> EventNameSet = new(EventNames, StringComparer.Ordinal);

        public static IReadOnlyCollection<string> ClientEvents { get; } = Array.AsReadOnly(EventNames);

        internal sealed class WireProperties
        {
            [JsonPropertyName("platform")] public string Platform { get; set; } = "desktop";
        }

        internal sealed class WireEvent
        {
            [JsonPropertyName("event_id")] public string EventId { get; set; } = string.Empty;
            [JsonPropertyName("session_id")] public string SessionId { get; set; } = string.Empty;
            [JsonPropertyName("name")] public string Name { get; set; } = string.Empty;
            [JsonPropertyName("occurred_at")] public string OccurredAt { get; set; } = string.Empty;
            [JsonPropertyName("properties")] public WireProperties Properties { get; set; } = new();
            [JsonIgnore] public long Timestamp { get; set; }
        }

        internal sealed class WireBatch
        {
            [JsonPropertyName("schema")] public int Schema { get; set; } = 1;
            [JsonPropertyName("batch_id")] public string BatchId { get; set; } = string.Empty;
            [JsonPropertyName("events")] public WireEvent[] Events { get; set; } = Array.Empty<WireEvent>();
        }

        private readonly Client _client;
        private readonly Func<Guid> _nextId;
        private readonly Func<DateTimeOffset> _clock;
        private readonly object _sync = new();
        private readonly List<WireEvent> _events = new();
        private WireBatch? _pending;
        private string? _playerToken;
        private int _capacity;
        private int _maxBytes;
        private bool _paused;
        private bool _active;
        private int _generation;

        internal Analytics(Client client, Func<Guid>? nextId = null, Func<DateTimeOffset>? clock = null)
        {
            _client = client;
            _nextId = nextId ?? Guid.NewGuid;
            _clock = clock ?? (() => DateTimeOffset.UtcNow);
        }

        public bool Enabled
        {
            get { lock (_sync) return _playerToken != null; }
        }

        public int Count
        {
            get { lock (_sync) return _events.Count; }
        }

        /// <summary>Probe optional home features. A missing older route is simply unsuccessful.</summary>
        public Task<GameCapabilities> ProbeCapabilitiesAsync(CancellationToken ct = default)
            => _client.GetCapabilitiesAsync(ct);

        /// <summary>Enable collection only after explicit permission and a schema-1 capability.</summary>
        public async Task<bool> InitializeAsync(string playerToken, bool permission, CancellationToken ct = default)
        {
            var generation = ResetState();
            ct.ThrowIfCancellationRequested();
            if (!permission || string.IsNullOrWhiteSpace(playerToken)) return false;
            GameCapabilities capabilities;
            try
            {
                capabilities = await ProbeCapabilitiesAsync(ct);
            }
            catch (HttpRequestException)
            {
                return false;
            }
            catch (OperationCanceledException) when (!ct.IsCancellationRequested)
            {
                return false;
            }
            if (!capabilities.AnalyticsEnabled) return false;
            lock (_sync)
            {
                if (generation != _generation) return false;
                _capacity = capabilities.MaxEvents;
                _maxBytes = capabilities.MaxBatchBytes;
                _playerToken = playerToken;
            }
            return true;
        }

        private static bool ValidUuidV4(Guid value)
        {
            var id = value.ToString("D");
            return id.Length == 36 && id[14] == '4' && "89ab".IndexOf(id[19]) >= 0;
        }

        private int SerializedEventsSize()
        {
            var probe = new WireBatch
            {
                BatchId = Guid.Empty.ToString("D"),
                Events = _events.ToArray()
            };
            return Encoding.UTF8.GetByteCount(JsonSerializer.Serialize(probe, Client.JsonOptions));
        }

        /// <summary>Queue one allowlisted gameplay event with the fixed schema-1 desktop properties.</summary>
        public TrackResult Track(string name, Guid? sessionId = null, DateTimeOffset? occurredAt = null)
        {
            lock (_sync)
            {
                if (!Enabled) return TrackResult.Disabled;
                if (_paused) return TrackResult.Paused;
                if (_events.Count >= _capacity) return TrackResult.Full;
                if (!EventNameSet.Contains(name)) return TrackResult.InvalidEvent;

                var session = sessionId ?? _nextId();
                if (!ValidUuidV4(session)) return TrackResult.InvalidSession;
                var eventId = _nextId();
                if (!ValidUuidV4(eventId)) return TrackResult.InvalidEvent;

                var moment = occurredAt ?? _clock();
                var utc = moment.UtcDateTime;
                var wire = new WireEvent
                {
                    EventId = eventId.ToString("D"),
                    SessionId = session.ToString("D"),
                    Name = name,
                    OccurredAt = utc.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture),
                    Timestamp = moment.ToUnixTimeSeconds()
                };
                _events.Add(wire);
                if (SerializedEventsSize() <= _maxBytes) return TrackResult.Queued;
                _events.RemoveAt(_events.Count - 1);
                return TrackResult.TooLarge;
            }
        }

        public TrackResult TrackSessionStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("session_started", sessionId, occurredAt);
        public TrackResult TrackSessionEnded(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("session_ended", sessionId, occurredAt);
        public TrackResult TrackTutorialStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("tutorial_started", sessionId, occurredAt);
        public TrackResult TrackTutorialCompleted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("tutorial_completed", sessionId, occurredAt);
        public TrackResult TrackLevelStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("level_started", sessionId, occurredAt);
        public TrackResult TrackLevelCompleted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("level_completed", sessionId, occurredAt);
        public TrackResult TrackRoomJoined(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("room_joined", sessionId, occurredAt);
        public TrackResult TrackRoomLeft(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("room_left", sessionId, occurredAt);
        public TrackResult TrackMatchStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("match_started", sessionId, occurredAt);
        public TrackResult TrackMatchEnded(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("match_ended", sessionId, occurredAt);

        private void RemoveBatchLocked(WireBatch batch)
        {
            if (!ReferenceEquals(_pending, batch)) return;
            _events.RemoveRange(0, batch.Events.Length);
            _pending = null;
        }

        private static bool Expired(WireEvent item, long now)
            => item.Timestamp < now - 86400 || item.Timestamp > now + 300;

        /// <summary>Attempt one batch. Ambiguous failures retain identical contents and IDs.</summary>
        public async Task<AnalyticsFlushResult> FlushAsync(CancellationToken ct = default)
        {
            ct.ThrowIfCancellationRequested();
            WireBatch batch;
            string playerToken;
            int generation;
            lock (_sync)
            {
                if (!Enabled) return new AnalyticsFlushResult(FlushStatus.Disabled);
                if (_paused) return new AnalyticsFlushResult(FlushStatus.Paused);
                if (_active) return new AnalyticsFlushResult(FlushStatus.Busy);
                if (_events.Count == 0) return new AnalyticsFlushResult(FlushStatus.Empty);

                var now = _clock().ToUnixTimeSeconds();
                if (_pending != null)
                {
                    if (Array.Exists(_pending.Events, item => Expired(item, now)))
                    {
                        RemoveBatchLocked(_pending);
                        return new AnalyticsFlushResult(FlushStatus.Expired);
                    }
                }
                else
                {
                    if (_events.RemoveAll(item => Expired(item, now)) > 0)
                    {
                        return new AnalyticsFlushResult(FlushStatus.Expired);
                    }
                    if (_events.Count == 0) return new AnalyticsFlushResult(FlushStatus.Empty);
                    var batchId = _nextId();
                    if (!ValidUuidV4(batchId)) return new AnalyticsFlushResult(FlushStatus.Unavailable);
                    _pending = new WireBatch
                    {
                        BatchId = batchId.ToString("D"),
                        Events = _events.ToArray()
                    };
                }

                batch = _pending!;
                playerToken = _playerToken!;
                generation = _generation;
                _active = true;
            }

            AnalyticsReceipt response;
            var responseReceived = false;
            try
            {
                response = await _client.Send<AnalyticsReceipt>(HttpMethod.Post, _client.Url("/api/module/analytics/batch"),
                    batch, ct, playerToken: playerToken);
                responseReceived = true;
            }
            catch (HttpRequestException)
            {
                return new AnalyticsFlushResult(FlushStatus.Unavailable);
            }
            catch (OperationCanceledException) when (!ct.IsCancellationRequested)
            {
                return new AnalyticsFlushResult(FlushStatus.Unavailable);
            }
            finally
            {
                if (!responseReceived)
                {
                    lock (_sync) _active = false;
                }
            }

            lock (_sync)
            {
                AnalyticsFlushResult outcome;
                if (generation != _generation || !ReferenceEquals(_pending, batch))
                {
                    outcome = new AnalyticsFlushResult(FlushStatus.Unavailable, response);
                }
                else
                {
                    outcome = HandleLocked(response, batch);
                }
                _active = false;
                return outcome;
            }
        }

        private static bool ValidRequestId(string? value)
        {
            if (value == null || value.Length != 32) return false;
            foreach (var c in value)
            {
                if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
            }
            return true;
        }

        private AnalyticsFlushResult HandleLocked(AnalyticsReceipt response, WireBatch batch)
        {
            var status = FlushStatus.Unavailable;
            switch (response.HttpStatusCode)
            {
                case 202:
                    if (response.Success && response.Accepted >= 0 && response.Duplicates >= 0
                        && (long)response.Accepted + response.Duplicates == batch.Events.Length
                        && ValidRequestId(response.RequestId))
                    {
                        RemoveBatchLocked(batch);
                        status = FlushStatus.Accepted;
                    }
                    break;
                case 429:
                    status = response.Code == "player_token_cap" ? FlushStatus.PlayerCap
                        : response.Code == "token_quota_exceeded" ? FlushStatus.OwnerQuota : FlushStatus.Throttled;
                    break;
                case 401:
                case 421:
                case 403:
                case 404:
                    status = response.HttpStatusCode == 401 || response.HttpStatusCode == 421
                        ? FlushStatus.RefreshHome : FlushStatus.Disabled;
                    Shutdown();
                    break;
                case 400:
                case 413:
                case 422:
                    RemoveBatchLocked(batch);
                    status = FlushStatus.Rejected;
                    break;
                case 409 when response.Code == "batch_conflict" || response.Code == "event_conflict":
                    RemoveBatchLocked(batch);
                    status = FlushStatus.Rejected;
                    break;
            }
            return new AnalyticsFlushResult(status, response);
        }

        /// <summary>Pause local collection and flushing. An already active network call still settles.</summary>
        public void Pause()
        {
            lock (_sync) _paused = true;
        }

        public void Resume()
        {
            lock (_sync) _paused = false;
        }

        private int ResetState()
        {
            lock (_sync)
            {
                _events.Clear();
                _pending = null;
                _playerToken = null;
                _paused = false;
                return ++_generation;
            }
        }

        /// <summary>Forget the identity and queued data immediately.</summary>
        public void Shutdown() => ResetState();
    }
}
