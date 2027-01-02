using System.Text.Json;
using System.Text.Json.Serialization;

namespace Michitai.Multiplayer.Module.Saves
{
    /// <summary>One conditional player-save read or write result.</summary>
    public class PlayerSaveResponse : ApiResponse
    {
        [JsonPropertyName("version")] public int Version { get; set; }

        /// <summary>Save document on reads. JsonElement preserves the raw numeric representation.</summary>
        [JsonPropertyName("payload")] public JsonElement Payload { get; set; }

        [JsonPropertyName("code")] public string? Code { get; set; }
        [JsonPropertyName("request_id")] public string? RequestId { get; set; }

        /// <summary>True when HTTP 412 rejected the create/update precondition.</summary>
        [JsonIgnore]
        public bool IsVersionConflict => HttpStatusCode == 412 || Error == "save_version_conflict";
    }
}
