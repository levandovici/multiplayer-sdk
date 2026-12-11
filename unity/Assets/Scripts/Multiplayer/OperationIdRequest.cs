using System;

namespace Michitai.Multiplayer
{
    /// <summary>
    /// Wire body for receipted mutations whose legacy contract is otherwise
    /// bodyless (matchmaking start, realtime session claims). Serializable for
    /// Unity's JsonUtility.
    /// </summary>
    [Serializable]
    internal class OperationIdRequest
    {
        /// <summary>
        /// Exactly-once operation key.
        /// </summary>
        public string operation_id;

        /// <summary>
        /// Initializes a new OperationIdRequest.
        /// </summary>
        /// <param name="operationId">Exactly-once operation key — a fresh random
        /// ID is generated when null.</param>
        internal OperationIdRequest(string operationId = null)
        {
            operation_id = OperationIds.Resolve(operationId);
        }
    }
}
