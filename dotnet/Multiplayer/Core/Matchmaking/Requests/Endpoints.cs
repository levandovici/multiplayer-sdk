using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Matchmaking.Requests
{
    internal static class Endpoints
    {
        public const string MatchmakingCreate = "core/matchmaking.php/create";
        public const string MatchmakingRequest = "core/matchmaking.php/{0}/request";
        public const string MatchmakingResponse = "core/matchmaking.php/{0}/response";
        public const string MatchmakingRequestStatus = "core/matchmaking.php/{0}/status";
    }
}
