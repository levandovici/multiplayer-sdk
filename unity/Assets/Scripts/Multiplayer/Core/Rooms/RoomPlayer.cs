using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using UnityEngine;
using static Michitai.Multiplayer.Core.Time.Time;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Information about a player in a game room.
    /// Contains player details and connection status.
    /// Uses Unity's JsonUtility for deserialization of player data.
    /// </summary>
    /// <typeparam name="T">The type to deserialize player data into.</typeparam>
    [System.Serializable]
    public class RoomPlayer<T> where T : class, new()
    {
        [SerializeField]
        private string last_heartbeat;
        [SerializeField]
        private string player_data_json;    //Unity mode

        /// <summary>
        /// The player's unique ID.
        /// </summary>
        public int player_id;

        /// <summary>
        /// Whether this player is the local player.
        /// </summary>
        public bool is_local;

        /// <summary>
        /// The player's display name.
        /// </summary>
        public string player_name;

        /// <summary>
        /// The player's public friend tag in display form ("#XXXXXXXX"), or null.
        /// </summary>
        public string player_tag;

        /// <summary>
        /// Whether the player is the room host.
        /// </summary>
        public bool is_host;

        /// <summary>
        /// Whether the player is currently online.
        /// </summary>
        public bool is_online;

        /// <summary>
        /// The player's custom data deserialized into the specified type.
        /// </summary>
        public T PlayerData
        {
            get
            {
                return string.IsNullOrEmpty(player_data_json) ? null : JsonUtility.FromJson<T>(player_data_json);
            }
        }

        /// <summary>
        /// Sets the serialized player data payload (e.g. for locally constructed players).
        /// </summary>
        public void SetPlayerDataJson(string json)
        {
            player_data_json = json;
        }

        /// <summary>
        /// Timestamp of the player's last heartbeat.
        /// </summary>
        public DateTimeOffset? LastHeartbeat
        {
            get
            {
                return ParseUtc(last_heartbeat);
            }
        }
    }
}
