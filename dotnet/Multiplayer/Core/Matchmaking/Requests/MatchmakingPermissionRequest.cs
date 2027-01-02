using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.Json.Serialization;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Matchmaking.Requests
{
    /// <summary>
    /// Request data for responding to a matchmaking join request with approve/reject action.
    /// </summary>
    public class MatchmakingPermissionRequest
    {
        [JsonInclude]
        private string Action { get; set; } = EMatchmakingRequestAction.Approve.ToString().ToLower();
        [JsonInclude]
        private string Operation_id { get; set; } = string.Empty;

        /// <summary>
        /// Initializes a new MatchmakingPermissionRequest.
        /// </summary>
        /// <param name="action">The action to take (Approve or Reject).</param>
        public MatchmakingPermissionRequest(EMatchmakingRequestAction action, string? operationId = null)
        {
            Action = action.ToString().ToLower();
            Operation_id = OperationIds.Resolve(operationId);
        }
    }
}
