using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.Json.Serialization;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Request data for joining a game room.
    /// </summary>
    /// <typeparam name="T">The type of optional player data to include.</typeparam>
    public class RoomJoinRequest<T> where T : class, new()
    {
        [JsonInclude]
        private string? Password { get; set; }
        [JsonInclude]
        private T? Player_data { get; set; }
        [JsonInclude]
        private string? Join_token { get; set; }
        [JsonInclude]
        private string Operation_id { get; set; } = string.Empty;

        /// <summary>
        /// Initializes a new RoomJoinRequest.
        /// </summary>
        /// <param name="password">Optional password for the room.</param>
        /// <param name="playerData">Optional player data to include.</param>
        /// <param name="joinToken">Optional invite join token — bypasses the password.</param>
        public RoomJoinRequest(string? password = null, T? playerData = null, string? joinToken = null, string? operationId = null)
        {
            this.Password = password;
            this.Player_data = playerData;
            this.Join_token = joinToken;
            this.Operation_id = OperationIds.Resolve(operationId);
        }
    }
}
