using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Matchmaking
{
    internal static class Endpoints
    {
        public const string MatchmakingList = "core/matchmaking.php/list";
        public const string MatchmakingCreate = "core/matchmaking.php/create";
        public const string MatchmakingCurrent = "core/matchmaking.php/current";
        public const string MatchmakingJoin = "core/matchmaking.php/{0}/join";
        public const string MatchmakingLeave = "core/matchmaking.php/leave";
        public const string MatchmakingPlayers = "core/matchmaking.php/players";
        public const string MatchmakingHeartbeat = "core/matchmaking.php/heartbeat";
        public const string MatchmakingRemove = "core/matchmaking.php/remove";
        public const string MatchmakingStart = "core/matchmaking.php/start";
        public const string MatchmakingStop = "core/matchmaking.php/stop";
        public const string MatchmakingKick = "core/matchmaking.php/kick";
        public const string MatchmakingPassword = "core/matchmaking.php/password";
    }
}
