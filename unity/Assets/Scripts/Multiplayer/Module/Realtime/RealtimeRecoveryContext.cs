namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Context passed to a custom realtime recovery resume callback.
    /// Attempt is one-based; close evidence describes the unexpected socket
    /// close that started recovery when the transport supplied it.
    /// </summary>
    public sealed class RealtimeRecoveryContext
    {
        /// <summary>One-based bounded recovery attempt number.</summary>
        public int Attempt { get; }

        /// <summary>Player token bound to the built-in resume exchange, when configured.</summary>
        public string PlayerToken { get; }

        /// <summary>Current scoped realtime resume credential, when configured.</summary>
        public string ResumeToken { get; }

        /// <summary>WebSocket close status code as an integer, or negative when unavailable.</summary>
        public int CloseCode { get; }

        /// <summary>WebSocket close reason, or null when unavailable.</summary>
        public string CloseReason { get; }

        public RealtimeRecoveryContext(int attempt, string playerToken, string resumeToken, int closeCode, string closeReason)
        {
            Attempt = attempt;
            PlayerToken = playerToken;
            ResumeToken = resumeToken;
            CloseCode = closeCode;
            CloseReason = closeReason;
        }
    }
}
