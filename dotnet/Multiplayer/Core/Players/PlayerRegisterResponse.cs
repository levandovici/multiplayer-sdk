using Michitai.Multiplayer.Errors;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Players
{
    /// <summary>
    /// Response returned when a new player is successfully registered.
    /// Contains the player's ID, private key for authentication, and game information.
    /// </summary>
    public class PlayerRegisterResponse : ApiResponse<EPlayerRegisterError>
    {
        /// <summary>
        /// The unique ID assigned to the newly registered player.
        /// </summary>
        public int Player_id { get; set; }

        /// <summary>
        /// The private key token used for player authentication.
        /// Keep this secure as it's required for all player-specific operations.
        /// </summary>
        public string Private_key { get; set; } = string.Empty;

        /// <summary>
        /// The player's display name.
        /// </summary>
        public string Player_name { get; set; } = string.Empty;

        /// <summary>
        /// The ID of the game the player was registered to.
        /// </summary>
        public int Game_id { get; set; }

        /// <summary>
        /// How the account was authenticated: "steam" or "guest".
        /// </summary>
        public string Auth { get; set; } = string.Empty;

        /// <summary>
        /// Whether this call created a new account ("created"), logged into an
        /// existing one ("existing"), or bound the SteamID to an existing
        /// account passed via player token ("linked").
        /// </summary>
        public string Account { get; set; } = string.Empty;

        /// <summary>
        /// The verified SteamID64 when auth is "steam", otherwise null.
        /// </summary>
        public string? Steam_id { get; set; }

        /// <summary>
        /// The verified Play Games player_id when auth is "google_play", otherwise null.
        /// </summary>
        public string? Google_player_id { get; set; }

        /// <summary>
        /// The player's public friend tag in display form ("#XXXXXXXX"), or null.
        /// </summary>
        public string? Player_tag { get; set; }
    }
}
