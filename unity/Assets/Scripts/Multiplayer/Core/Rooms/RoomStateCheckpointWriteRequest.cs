using System;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Internal Unity wire body for a receipted room-state checkpoint write.
    /// JsonUtility cannot omit nullable fields, so expected_seq is paired with
    /// use_expected_seq; cross-platform clients may simply omit expected_seq.
    /// </summary>
    [Serializable]
    internal class RoomStateCheckpointWriteRequest
    {
        public string state_json;
        public string operation_id;
        public long expected_seq;
        public bool use_expected_seq;

        public RoomStateCheckpointWriteRequest(string stateJson, string operationId, long? expectedSeq)
        {
            state_json = stateJson;
            operation_id = OperationIds.Resolve(operationId);
            expected_seq = expectedSeq ?? 0;
            use_expected_seq = expectedSeq.HasValue;
        }
    }
}
