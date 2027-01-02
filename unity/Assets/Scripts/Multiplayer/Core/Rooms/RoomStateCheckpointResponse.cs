using System;
using UnityEngine;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Latest durable application checkpoint for the current room. The state
    /// payload is opaque game data; every room member may read it, while only
    /// the room host may write a new checkpoint.
    /// </summary>
    [Serializable]
    public class RoomStateCheckpointResponse : ApiResponse
    {
        public string room_id;
        public bool has_checkpoint;
        public long state_seq;
        public string state_hash;
        public int author_player_id;
        public string created_at;
        public string updated_at;
        public string code;

        [SerializeField]
        private string state_json;

        /// <summary>The opaque checkpoint payload decoded as the game's state type.</summary>
        public T State<T>() where T : class, new()
        {
            if (string.IsNullOrEmpty(state_json))
            {
                return null;
            }
            return JsonUtility.FromJson<T>(state_json);
        }

        /// <summary>The canonical checkpoint JSON exactly as stored by the server.</summary>
        public string StateJson => state_json;
    }
}
