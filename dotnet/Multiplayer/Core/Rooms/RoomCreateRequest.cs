using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.Json.Serialization;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Request data for creating a new game room.
    /// Contains room configuration and optional player data and rules.
    /// </summary>
    /// <typeparam name="TPlayerData">The type of player data to include.</typeparam>
    /// <typeparam name="TRules">The type of room rules to include.</typeparam>
    public class RoomCreateRequest<TPlayerData, TRules>
    where TPlayerData : class, new() where TRules : class, new()
    {
        [JsonInclude]
        private string Room_name { get; set; } = string.Empty;
        [JsonInclude]
        private string? Password { get; set; }
        [JsonInclude]
        private int Max_players { get; set; }
        [JsonInclude]
        private bool Host_switch { get; set; }
        [JsonInclude]
        private bool Realtime { get; set; }
        [JsonInclude]
        private TPlayerData? Player_data { get; set; }
        [JsonInclude]
        private TRules? Rules { get; set; }
        [JsonInclude]
        private string Operation_id { get; set; } = string.Empty;

        /// <summary>
        /// Initializes a new RoomCreateRequest.
        /// </summary>
        /// <param name="room_name">The name for the room.</param>
        /// <param name="max_players">Maximum number of players allowed.</param>
        /// <param name="password">Optional password for the room.</param>
        /// <param name="hostSwitch">Whether host switching is allowed.</param>
        /// <param name="realtime">Whether the room supports realtime communication.</param>
        /// <param name="playerData">Optional player data to include.</param>
        /// <param name="rules">Optional room rules to include.</param>
        public RoomCreateRequest(string room_name, int max_players, string? password = null,
            bool hostSwitch = false, bool realtime = false, TPlayerData? playerData = null, TRules? rules = null, string? operationId = null)
        {
            Room_name = room_name;
            Password = password;
            Max_players = max_players;
            Host_switch = hostSwitch;
            Realtime = realtime;
            Player_data = playerData;
            Rules = rules;
            Operation_id = OperationIds.Resolve(operationId);
        }
    }
}
