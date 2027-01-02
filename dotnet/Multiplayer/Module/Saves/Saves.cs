using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Saves
{
    /// <summary>
    /// Conditional per-player cloud-save helpers. Writes are deliberately split
    /// into create and update so one device cannot overwrite another silently.
    /// </summary>
    public static class Saves
    {
        private const string Endpoint = "/api/module/saves";

        private static int Slot(int slot)
        {
            if (slot < 0 || slot > 7) throw new ArgumentOutOfRangeException(nameof(slot), "save slot must be an integer from 0 through 7");
            return slot;
        }

        private static string Document(object payload)
        {
            if (payload == null) throw new ArgumentNullException(nameof(payload));
            string json = payload as string ?? JsonSerializer.Serialize(payload, Client.JsonOptions);
            try
            {
                using var document = JsonDocument.Parse(json);
                if (document.RootElement.ValueKind != JsonValueKind.Object)
                {
                    throw new ArgumentException("save payload must be one valid JSON object", nameof(payload));
                }
            }
            catch (JsonException ex)
            {
                throw new ArgumentException("save payload must be one valid JSON object", nameof(payload), ex);
            }
            return json;
        }

        private static string ETag(string etag)
        {
            if (string.IsNullOrEmpty(etag) || etag.Length < 2 || !etag.StartsWith('"') || !etag.EndsWith('"'))
            {
                throw new ArgumentException("update requires the complete quoted ETag returned by the server", nameof(etag));
            }
            return etag;
        }

        /// <summary>Read one slot. An absent save is HTTP 404, not an exception.</summary>
        public static Task<PlayerSaveResponse> GetAsync(Client client, string playerToken, int slot, CancellationToken ct = default)
        {
            return client.Send<PlayerSaveResponse>(HttpMethod.Get, client.Url(Endpoint + "/" + Slot(slot)), null, ct, playerToken: playerToken);
        }

        /// <summary>
        /// Create a slot only while it is absent (If-None-Match: *). Pass an exact
        /// JSON object string for integers outside the range of .NET numeric types;
        /// other objects are serialized normally.
        /// </summary>
        public static Task<PlayerSaveResponse> CreateAsync(Client client, string playerToken, int slot, object payload, CancellationToken ct = default)
        {
            return Write(client, playerToken, slot, payload, new Dictionary<string, string> { ["If-None-Match"] = "*" }, ct);
        }

        /// <summary>
        /// Replace a slot only when the complete quoted ETag is still current.
        /// HTTP 412 sets IsVersionConflict; read and reconcile before retrying.
        /// </summary>
        public static Task<PlayerSaveResponse> UpdateAsync(Client client, string playerToken, int slot, object payload, string etag, CancellationToken ct = default)
        {
            return Write(client, playerToken, slot, payload, new Dictionary<string, string> { ["If-Match"] = ETag(etag) }, ct);
        }

        private static Task<PlayerSaveResponse> Write(Client client, string playerToken, int slot, object payload,
            IReadOnlyDictionary<string, string> precondition, CancellationToken ct)
        {
            return client.Send<PlayerSaveResponse>(HttpMethod.Put, client.Url(Endpoint + "/" + Slot(slot)), null, ct,
                playerToken: playerToken, extraHeaders: precondition, rawJson: Document(payload));
        }
    }
}
