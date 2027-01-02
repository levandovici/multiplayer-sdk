using Michitai.Multiplayer.Errors;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Response returned when a player successfully leaves a game room.
    /// </summary>
    public class RoomLeaveResponse : ApiResponse<ERoomLeaveError>
    {
        /// <summary>
        /// Confirmation message for leaving the room.
        /// </summary>
        public string Message { get; set; } = string.Empty;
    }
}
