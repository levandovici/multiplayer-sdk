using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Rooms.Actions
{
    internal static class Endpoints
    {
        public const string GameRoomActions = "core/game_room.php/actions";
        public const string GameRoomActionsPoll = "core/game_room.php/actions/poll";
        public const string GameRoomActionsPending = "core/game_room.php/actions/pending";
        public const string GameRoomActionComplete = "core/game_room.php/actions/{0}/complete";
    }
}
