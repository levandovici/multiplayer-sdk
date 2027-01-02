using Michitai.Multiplayer;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Core.Players
{
    /// <summary>
    /// Provides methods for player management including registration, authentication,
    /// data management, and administrative operations like banning in Unity.
    /// </summary>
    public class Players
    {
        /// <summary>
        /// Registers a new player with the game.
        /// </summary>
        /// <typeparam name="T">The type of optional player data to include.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="name">The player's display name.</param>
        /// <param name="playerData">Optional initial player data.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the player ID and private key token.</returns>
        public static Task<PlayerRegisterResponse> RegisterPlayer<T>(Client client, string name, T playerData = null, string operationId = null, CancellationToken ct = default) where T : class, new()
            => client.Send<PlayerRegisterResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersRegister), new PlayerRegisterRequest(name, JsonUtility.ToJson(playerData), operationId: operationId), ct);

        /// <summary>
        /// Registers or logs in a player via a Steam auth ticket. Requires the
        /// project to enable Steam accounts in the API cabinet. The ticket comes
        /// from ISteamUser::GetAuthTicketForWebApi, hex-encoded, and is
        /// single-use — request a fresh one for every login. The same call
        /// creates the account on first use and logs the player in afterwards,
        /// so the account survives reinstalls via the SteamID.
        /// </summary>
        /// <typeparam name="T">The type of optional player data to include.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="steamTicket">Hex-encoded ticket from GetAuthTicketForWebApi.</param>
        /// <param name="steamIdentity">Identity string passed to GetAuthTicketForWebApi (omit if none was used).</param>
        /// <param name="name">Optional display name; the server generates one from the SteamID when omitted.</param>
        /// <param name="playerData">Optional initial player data.</param>
        /// <param name="playerToken">Optional existing player token; sent alongside the ticket the
        /// server links the verified SteamID to that account (account="linked") instead of
        /// creating a second one — name, tag, friends and progress survive.</param>
        /// <param name="restore">Explicit user consent to cancel a pending account deletion.
        /// Set only after the client showed the restore prompt and the player confirmed;
        /// the fresh provider ticket proves identity even after a reinstall. Never set automatically.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the player ID, private key token and steam_id.</returns>
        public static Task<PlayerRegisterResponse> RegisterPlayerWithSteam<T>(Client client, string steamTicket, string steamIdentity = null, string name = null, T playerData = null, string playerToken = null, bool restore = false, string operationId = null, CancellationToken ct = default) where T : class, new()
            => client.Send<PlayerRegisterResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersRegister), new PlayerRegisterRequest(name, JsonUtility.ToJson(playerData), steamTicket, steamIdentity, restore: restore, operationId: operationId), ct, playerToken: playerToken);

        /// <summary>
        /// Registers or logs in a player via a Google Play Games Services
        /// server auth code. Requires the project to enable Google Play
        /// accounts in the API cabinet. The code comes from
        /// GamesSignInClient.requestServerSideAccess (minted for the project's
        /// OAuth web credential) and is single-use — request a fresh one for
        /// every login. The same call creates the account on first use and
        /// logs the player in afterwards, so the account survives reinstalls
        /// via the Play Games player_id.
        /// </summary>
        /// <typeparam name="T">The type of optional player data to include.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="googleAuthCode">Server auth code from requestServerSideAccess.</param>
        /// <param name="googleIntegrityToken">Play Integrity token — required when the project enables the ownership check.</param>
        /// <param name="name">Optional display name; the server generates one from the player_id when omitted.</param>
        /// <param name="playerData">Optional initial player data.</param>
        /// <param name="playerToken">Optional existing player token; sent alongside the code the
        /// server links the verified player_id to that account (account="linked") instead of
        /// creating a second one — name, tag, friends and progress survive.</param>
        /// <param name="restore">Explicit user consent to cancel a pending account deletion.
        /// Set only after the client showed the restore prompt and the player confirmed;
        /// the fresh provider ticket proves identity even after a reinstall. Never set automatically.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the player ID, private key token and google_player_id.</returns>
        public static Task<PlayerRegisterResponse> RegisterPlayerWithGoogle<T>(Client client, string googleAuthCode, string googleIntegrityToken = null, string name = null, T playerData = null, string playerToken = null, bool restore = false, string operationId = null, CancellationToken ct = default) where T : class, new()
            => client.Send<PlayerRegisterResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersRegister), new PlayerRegisterRequest(name, JsonUtility.ToJson(playerData), null, null, googleAuthCode, googleIntegrityToken, restore, operationId), ct, playerToken: playerToken);

        /// <summary>
        /// Authenticates a player using their private token and retrieves their data.
        /// </summary>
        /// <typeparam name="T">The type to deserialize player data into.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the authenticated player information and typed data.</returns>
        public static Task<PlayerAuthResponse<T>> AuthenticatePlayer<T>(Client client, string playerToken, CancellationToken ct = default) where T : class, new()
            => client.Send<PlayerAuthResponse<T>>(HttpMethod.Put, client.Url(Endpoints.GamePlayersLogin), null, ct, playerToken: playerToken);

        /// <summary>
        /// Sends a heartbeat to maintain the player's online status.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the heartbeat was received.</returns>
        public static Task<PlayerHeartbeatResponse> SendPlayerHeartbeatAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<PlayerHeartbeatResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersHeartbeat), null, ct, playerToken: playerToken);

        /// <summary>
        /// Logs out a player from the game.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the logout.</returns>
        public static Task<PlayerLogoutResponse> LogoutPlayerAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<PlayerLogoutResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersLogout), null, ct, playerToken: playerToken);

        /// <summary>
        /// Renames a player to a new name (2-50 characters).
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="newName">The new name for the player.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the name change.</returns>
        public static Task<PlayerRenameResponse> RenamePlayerAsync(Client client, string playerToken, string newName, CancellationToken ct = default)
            => client.Send<PlayerRenameResponse>(HttpMethod.Put, client.Url(Endpoints.GamePlayersRename), new PlayerRenameRequest(newName), ct, playerToken: playerToken);

        /// <summary>
        /// Schedules deletion of the player's own account (store/data-rights
        /// compliance). Authenticated by the current token only — banned
        /// players can still delete their account. The account freezes
        /// immediately and is permanently purged after the grace window unless
        /// restored. Keep the credential during the window so the player can
        /// restore; provider-linked accounts can also restore through a fresh
        /// provider sign-in with the explicit restore flag after a reinstall.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the deletion.</returns>
        public static Task<PlayerDeleteResponse> DeleteAccountAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<PlayerDeleteResponse>(HttpMethod.Delete, client.Url(Endpoints.GamePlayersDelete), null, ct, playerToken: playerToken);

        /// <summary>
        /// Cancels a pending account deletion inside the grace window.
        /// Authenticated by the player token — always a deliberate user
        /// action, never automatic, so background logins and heartbeats
        /// cannot silently undo a deletion the player actually wants.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the restoration.</returns>
        public static Task<PlayerRestoreResponse> RestoreAccountAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<PlayerRestoreResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersRestore), null, ct, playerToken: playerToken);

        /// <summary>
        /// Bans a player from the game with a specified duration.
        /// Requires the private API token for authentication.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerId">The ID of the player to ban.</param>
        /// <param name="banDuration">The duration of the ban (Hour, Day, Week, Month, Quarter, Year, Forever).</param>
        /// <param name="banReason">Optional reason for the ban.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the ban details.</returns>
        public static Task<PlayerBanResponse> BanPlayerAsync(Client client, int playerId, EBanTime banDuration, string banReason = null, CancellationToken ct = default)
            => client.Send<PlayerBanResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersBan), new PlayerBanRequest(playerId, banDuration, banReason), ct, includePrivateToken: true);

        /// <summary>
        /// Unbans a previously banned player.
        /// Requires the private API token for authentication.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerId">The ID of the player to unban.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the player was unbanned.</returns>
        public static Task<PlayerUnbanResponse> UnbanPlayerAsync(Client client, int playerId, CancellationToken ct = default)
            => client.Send<PlayerUnbanResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersUnban), new PlayerUnbanRequest(playerId), ct, includePrivateToken: true);


        /// <summary>
        /// Rotates the player's private key. The current token authenticates the
        /// request and is invalidated; persist the returned new key.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's current private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the new private key token.</returns>
        public static Task<PlayerRotateResponse> RotatePlayerKeyAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<PlayerRotateResponse>(HttpMethod.Post, client.Url(Endpoints.GamePlayersRotate), null, ct, playerToken: playerToken);

        /// <summary>
        /// Retrieves a player's data with typed deserialization support.
        /// </summary>
        /// <typeparam name="T">The type to deserialize player data into.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the player's data deserialized into the specified type.</returns>
        public static Task<PlayerDataResponse<T>> GetPlayerData<T>(Client client, string playerToken, CancellationToken ct = default) where T : class, new()
            => client.Send<PlayerDataResponse<T>>(HttpMethod.Get, client.Url(Endpoints.GameDataPlayerGet), null, ct, playerToken: playerToken);

        /// <summary>
        /// Updates a player's data with the provided object.
        /// </summary>
        /// <typeparam name="T">The type of the player data object.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="data">The player data object to update.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Success response confirming the update.</returns>
        public static Task<SuccessResponse> UpdatePlayerData<T>(Client client, string playerToken, T data, CancellationToken ct = default) where T : class, new()
            => client.Send<SuccessResponse>(HttpMethod.Put, client.Url(Endpoints.GameDataPlayerUpdate), data, ct, playerToken: playerToken);
    }
}
