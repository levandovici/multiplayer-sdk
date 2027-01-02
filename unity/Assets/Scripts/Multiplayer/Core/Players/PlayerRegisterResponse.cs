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
    [System.Serializable]
    public class PlayerRegisterResponse : ApiResponse<EPlayerRegisterError>
    {
        /// <summary>
        /// The unique ID assigned to the newly registered player.
        /// </summary>
        public int player_id;

        /// <summary>
        /// The private key token used for player authentication.
        /// Keep this secure as it's required for all player-specific operations.
        /// </summary>
        public string private_key;

        /// <summary>
        /// The player's display name.
        /// </summary>
        public string player_name;

        /// <summary>
        /// The ID of the game the player was registered to.
        /// </summary>
        public int game_id;

        /// <summary>
        /// How the account was authenticated: "steam" or "guest".
        /// </summary>
        public string auth;

        /// <summary>
        /// Whether this call created a new account ("created"), logged into an
        /// existing one ("existing"), or bound the SteamID to an existing
        /// account passed via player token ("linked").
        /// </summary>
        public string account;

        /// <summary>
        /// The verified SteamID64 when auth is "steam", otherwise null.
        /// </summary>
        public string steam_id;

        /// <summary>
        /// The verified Play Games player_id when auth is "google_play", otherwise null.
        /// </summary>
        public string google_player_id;

        /// <summary>
        /// The player's public friend tag in display form ("#XXXXXXXX").
        /// </summary>
        public string player_tag;
    }
}
