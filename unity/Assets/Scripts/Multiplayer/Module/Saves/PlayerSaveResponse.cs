using System;

namespace Michitai.Multiplayer.Module.Saves
{
    /// <summary>One conditional player-save read or write result.</summary>
    [Serializable]
    public class PlayerSaveResponse : ApiResponse
    {
        public int version;
        public string code;
        public string request_id;

        /// <summary>
        /// Exact save-document JSON on reads. The substring is sliced from the
        /// response bytes rather than reserialized, preserving oversized integers.
        /// </summary>
        public string PayloadJson => Michitai.Multiplayer.Module.LiveOps.LiveOpsJsonUtil.ExtractValue(raw_json, "payload") ?? "{}";

        /// <summary>True when HTTP 412 rejected the create/update precondition.</summary>
        public bool IsVersionConflict => HttpStatusCode == 412 || error == "save_version_conflict" || code == "save_version_conflict";
    }
}
