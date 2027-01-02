using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Players
{
    internal static class Endpoints
    {
        public const string GamePlayersRegister = "core/game_players.php/register";
        public const string GamePlayersLogin = "core/game_players.php/login";
        public const string GamePlayersHeartbeat = "core/game_players.php/heartbeat";
        public const string GamePlayersLogout = "core/game_players.php/logout";
        public const string GamePlayersRename = "core/game_players.php/rename";
        public const string GamePlayersBan = "core/game_players.php/ban";
        public const string GamePlayersUnban = "core/game_players.php/unban";
        public const string GamePlayersRotate = "core/game_players.php/rotate";
        public const string GamePlayersDelete = "core/game_players.php/delete";
        public const string GamePlayersRestore = "core/game_players.php/restore";

        public const string GameDataPlayerGet = "core/game_data.php/player/get";
        public const string GameDataPlayerUpdate = "core/game_data.php/player/update";
    }
}

