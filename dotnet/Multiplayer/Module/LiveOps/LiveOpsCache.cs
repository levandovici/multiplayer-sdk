using System;
using System.Collections.Generic;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>
    /// Per-client validator cache for published LiveOps config/event reads.
    /// ExportCacheJson() is plain JSON suitable for a file or platform-specific
    /// persistence and can be restored with ImportCacheJson() for offline startup.
    /// </summary>
    public sealed class LiveOpsCache
    {
        private sealed class Entry
        {
            public string Resource { get; set; } = string.Empty;
            public string Environment { get; set; } = "production";
            public string ResponseJson { get; set; } = string.Empty;
            public string? ETag { get; set; }
            public long CachedAtMs { get; set; }
        }

        private sealed class Snapshot
        {
            public int Schema { get; set; } = 1;
            public List<Entry> Entries { get; set; } = new();
        }

        private readonly Client _client;
        private readonly object _gate = new();
        private readonly Dictionary<string, Entry> _entries = new();

        public LiveOpsCache(Client client)
        {
            _client = client ?? throw new ArgumentNullException(nameof(client));
        }

        private static string Key(string resource, string environment) => resource + ":" + environment;

        private void Store(string resource, string environment, ApiResponse response)
        {
            var entry = new Entry
            {
                Resource = resource,
                Environment = environment,
                ResponseJson = JsonSerializer.Serialize(response, response.GetType(), Client.JsonOptions),
                ETag = response.ETag,
                CachedAtMs = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds(),
            };
            lock (_gate) _entries[Key(resource, environment)] = entry;
        }

        private Entry? GetEntry(string resource, string environment)
        {
            lock (_gate) return _entries.TryGetValue(Key(resource, environment), out var entry) ? entry : null;
        }

        private static T Restore<T>(Entry entry, bool offline, string? error, int httpStatus) where T : ApiResponse, new()
        {
            var cached = JsonSerializer.Deserialize<T>(entry.ResponseJson, Client.JsonOptions) ?? new T();
            cached.Success = true;
            cached.HttpStatusCode = httpStatus;
            cached.ETag = entry.ETag;
            if (cached is LiveOpsConfigResponse config)
            {
                config.CacheHit = true;
                config.OfflineFallback = offline;
                config.CacheError = error;
            }
            else if (cached is LiveOpsEventsResponse events)
            {
                events.CacheHit = true;
                events.OfflineFallback = offline;
                events.CacheError = error;
            }
            return cached;
        }

        private async Task<T> CachedGet<T>(string resource, string environment, bool useCache, CancellationToken ct) where T : ApiResponse, new()
        {
            var entry = useCache ? GetEntry(resource, environment) : null;
            int? revision = null;
            if (entry != null)
            {
                using var doc = JsonDocument.Parse(entry.ResponseJson);
                if (doc.RootElement.TryGetProperty("revision", out var rev) && rev.TryGetInt32(out var value)) revision = value;
            }

            T response;
            try
            {
                if (typeof(T) == typeof(LiveOpsConfigResponse))
                {
                    response = (T)(object)await LiveOps.FetchConfigAsync(_client, environment, revision, entry?.ETag, ct);
                }
                else
                {
                    response = (T)(object)await LiveOps.FetchEventsAsync(_client, environment, revision, entry?.ETag, ct);
                }
            }
            catch (Exception ex) when (!(ex is OperationCanceledException))
            {
                if (entry != null) return Restore<T>(entry, true, ex.Message, 0);
                throw;
            }

            if (response.HttpStatusCode == 304 && entry != null)
            {
                return Restore<T>(entry, false, null, 304);
            }
            if (response.Success)
            {
                Store(resource, environment, response);
                return response;
            }
            if (entry != null)
            {
                return Restore<T>(entry, true, response.Error ?? "LiveOps read failed", response.HttpStatusCode);
            }
            return response;
        }

        /// <summary>Cache-aware config read with last-good offline fallback.</summary>
        public Task<LiveOpsConfigResponse> GetConfigAsync(string environment = "production", bool useCache = true, CancellationToken ct = default)
            => CachedGet<LiveOpsConfigResponse>("config", string.IsNullOrEmpty(environment) ? "production" : environment, useCache, ct);

        /// <summary>Cache-aware event read with last-good offline fallback.</summary>
        public Task<LiveOpsEventsResponse> GetEventsAsync(string environment = "production", bool useCache = true, CancellationToken ct = default)
            => CachedGet<LiveOpsEventsResponse>("events", string.IsNullOrEmpty(environment) ? "production" : environment, useCache, ct);

        /// <summary>Export the in-memory cache as JSON for platform persistence.</summary>
        public string ExportCacheJson()
        {
            lock (_gate)
            {
                return JsonSerializer.Serialize(new Snapshot { Entries = new List<Entry>(_entries.Values) }, Client.JsonOptions);
            }
        }

        /// <summary>Replace the in-memory cache from ExportCacheJson(). Returns imported entries.</summary>
        public int ImportCacheJson(string json)
        {
            var snapshot = JsonSerializer.Deserialize<Snapshot>(json, Client.JsonOptions) ?? new Snapshot();
            var next = new Dictionary<string, Entry>();
            foreach (var entry in snapshot.Entries)
            {
                if ((entry.Resource != "config" && entry.Resource != "events") || string.IsNullOrEmpty(entry.ResponseJson)) continue;
                try
                {
                    using var doc = JsonDocument.Parse(entry.ResponseJson);
                    if (!doc.RootElement.TryGetProperty("revision", out _)) continue;
                }
                catch (JsonException)
                {
                    continue;
                }
                entry.Environment = string.IsNullOrEmpty(entry.Environment) ? "production" : entry.Environment;
                next[Key(entry.Resource, entry.Environment)] = entry;
            }
            lock (_gate)
            {
                _entries.Clear();
                foreach (var pair in next) _entries[pair.Key] = pair.Value;
            }
            return next.Count;
        }

        /// <summary>Invalidate one resource/environment or the whole cache when resource is null.</summary>
        public void Invalidate(string? resource = null, string environment = "production")
        {
            lock (_gate)
            {
                if (resource == null) _entries.Clear();
                else _entries.Remove(Key(resource, string.IsNullOrEmpty(environment) ? "production" : environment));
            }
        }
    }
}
