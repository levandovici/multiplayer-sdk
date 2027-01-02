using System;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Committed outcome of a durable room-state checkpoint write. Replaying
    /// the same operation_id returns the original sequence and hash instead of
    /// writing a second checkpoint.
    /// </summary>
    [Serializable]
    public class RoomStateCheckpointWriteResponse : ApiResponse
    {
        public string room_id;
        public long state_seq;
        public string state_hash;
        public int author_player_id;
        public string created_at;
        public string updated_at;
        public string code;
        public long current_seq;
        public string current_hash;
    }
}
