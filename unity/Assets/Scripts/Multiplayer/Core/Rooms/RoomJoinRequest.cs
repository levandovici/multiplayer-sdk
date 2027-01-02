using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Internal request data for joining a game room in Unity.
    /// Uses serialized JSON string for player data.
    /// </summary>
    [System.Serializable]
    internal class RoomJoinRequest
    {
        /// <summary>
        /// The password for the room.
        /// </summary>
        public string password;

        /// <summary>
        /// Serialized JSON string of player data (Unity mode).
        /// </summary>
        public string player_data_json;

        /// <summary>
        /// Invite join token — bypasses the room password.
        /// </summary>
        public string join_token;
        public string operation_id;

        /// <summary>
        /// Initializes a new RoomJoinRequest.
        /// </summary>
        /// <param name="password">The password for the room.</param>
        /// <param name="playerData">Serialized JSON string of player data.</param>
        /// <param name="joinToken">Optional invite join token.</param>
        public RoomJoinRequest(string password, string playerData, string joinToken = null, string operationId = null)
        {
            this.password = password;
            this.player_data_json = playerData;
            this.join_token = joinToken;
            this.operation_id = OperationIds.Resolve(operationId);
        }
    }
}
