using Michitai.Multiplayer;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Response containing the WebSocket token for realtime communication.
    /// Includes player and server connection information.
    /// </summary>
    public class TokenResponse : ApiResponse
    {
        /// <summary>
        /// The WebSocket authentication token.
        /// </summary>
        public string token { get; set; }

        /// <summary>
        /// Scoped credential used to resume this realtime session after an
        /// unexpected disconnect. Empty when the server does not issue one.
        /// </summary>
        public string resume_token { get; set; } = string.Empty;

        /// <summary>UTC expiry timestamp for the scoped resume credential.</summary>
        public string resume_expires_at { get; set; } = string.Empty;

        /// <summary>Resume credential lifetime in seconds.</summary>
        public int resume_expires_in { get; set; }

        /// <summary>Typed machine-readable failure code returned by resume/token endpoints.</summary>
        public string? code { get; set; }

        /// <summary>Server-requested retry delay in seconds for transient failures.</summary>
        public double retry_after { get; set; }

        /// <summary>
        /// Information about the authenticated player.
        /// </summary>
        public PlayerInfo player_info { get; set; }

        /// <summary>
        /// Information about the realtime WebSocket server.
        /// </summary>
        public RealtimeServerInfo realtime_server { get; set; }
    }
}
