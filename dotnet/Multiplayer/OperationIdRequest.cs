using System.Text.Json.Serialization;

namespace Michitai.Multiplayer
{
    /// <summary>
    /// Wire body for receipted mutations whose legacy contract is otherwise
    /// bodyless (matchmaking start, realtime session claims).
    /// </summary>
    internal class OperationIdRequest
    {
        [JsonInclude]
        internal string Operation_id { get; set; }

        /// <summary>
        /// Initializes a new OperationIdRequest.
        /// </summary>
        /// <param name="operationId">Exactly-once operation key — a fresh random
        /// ID is generated when null.</param>
        internal OperationIdRequest(string? operationId = null)
        {
            Operation_id = OperationIds.Resolve(operationId);
        }
    }
}
