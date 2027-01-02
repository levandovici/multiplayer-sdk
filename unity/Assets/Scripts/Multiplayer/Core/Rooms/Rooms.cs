using System;
using System.Collections.Generic;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Core.Rooms
{
    /// <summary>
    /// Provides methods for game room management including creation, joining,
    /// player management, actions, updates, and administrative operations in Unity.
    /// </summary>
    public class Rooms
    {
        /// <summary>
        /// Creates a new game room with specified configuration.
        /// </summary>
        /// <typeparam name="TPlayerData">The type of player data for the host.</typeparam>
        /// <typeparam name="TRules">The type of game rules for the room.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The host's player token.</param>
        /// <param name="roomName">The name of the game room.</param>
        /// <param name="password">Optional password for the room.</param>
        /// <param name="maxPlayers">Maximum number of players allowed.</param>
        /// <param name="playerData">Optional player data for the host.</param>
        /// <param name="rules">Optional game rules for the room.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the created room ID.</returns>
        public static Task<RoomCreateResponse> CreateRoomAsync<TPlayerData, TRules>(Client client, string playerToken, string roomName, string password, int maxPlayers,
           bool hostSwitch = false, bool realtime = false, TPlayerData playerData = null, TRules rules = null, string operationId = null, CancellationToken ct = default) where TPlayerData : class, new() where TRules : class, new()
           => client.Send<RoomCreateResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomCreate),
               new RoomCreateRequest(roomName, password, maxPlayers, hostSwitch, realtime, JsonUtility.ToJson(playerData), JsonUtility.ToJson(rules), operationId), ct, playerToken: playerToken);

        /// <summary>
        /// Retrieves a list of available game rooms.
        /// </summary>
        /// <typeparam name="T">The type to deserialize room rules into.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="search">Optional search term to filter rooms.</param>
        /// <param name="limit">Optional limit on the number of results.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the list of game rooms.</returns>
        public static Task<RoomListResponse<T>> GetRoomsAsync<T>(Client client, string search = null, int limit = 20, CancellationToken ct = default) where T : class, new()
            => client.Send<RoomListResponse<T>>(HttpMethod.Post, client.Url(Endpoints.GameRoomList), new RoomListRequest { search = search, limit = limit }, ct);

        /// <summary>
        /// Joins an existing game room.
        /// </summary>
        /// <typeparam name="T">The type of player data.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="roomId">The ID of the room to join.</param>
        /// <param name="password">Optional password if the room is password-protected.</param>
        /// <param name="playerData">Optional player data to include when joining.</param>
        /// <param name="joinToken">Optional invite join token — bypasses the password.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the player joined the room.</returns>
        public static Task<RoomJoinResponse> JoinRoomAsync<T>(Client client, string playerToken, string roomId, string password = null, T playerData = null, string joinToken = null, string operationId = null, CancellationToken ct = default) where T : class, new()
            => client.Send<RoomJoinResponse>(HttpMethod.Post, client.Url(string.Format(Endpoints.GameRoomJoin, roomId)),
                new RoomJoinRequest(password, playerData != null ? JsonUtility.ToJson(playerData) : null, joinToken, operationId), ct, playerToken: playerToken);

        /// <summary>
        /// Leaves the current game room.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the player left the room.</returns>
        public static Task<RoomLeaveResponse> LeaveRoomAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<RoomLeaveResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomLeave), null, ct, playerToken: playerToken);

        /// <summary>
        /// Gets the list of players in the current game room.
        /// </summary>
        /// <typeparam name="T">The type to deserialize player data into.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing the list of players in the room.</returns>
        public static Task<RoomPlayersResponse<T>> GetRoomPlayersAsync<T>(Client client, string playerToken, CancellationToken ct = default) where T : class, new()
            => client.Send<RoomPlayersResponse<T>>(HttpMethod.Get, client.Url(Endpoints.GameRoomPlayers), null, ct, playerToken: playerToken);

        /// <summary>
        /// Sends a heartbeat to maintain the player's presence in the game room.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the heartbeat was received.</returns>
        public static Task<HeartbeatResponse> SendRoomHeartbeatAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<HeartbeatResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomHeartbeat), null, ct, playerToken: playerToken);

        /// <summary>
        /// Gets comprehensive information about the current game room including players and pending actions.
        /// </summary>
        /// <typeparam name="T">The type to deserialize room rules into.</typeparam>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response containing detailed room information.</returns>
        public static Task<CurrentRoomResponse<T>> GetCurrentRoomAsync<T>(Client client, string playerToken, CancellationToken ct = default) where T : class, new()
            => client.Send<CurrentRoomResponse<T>>(HttpMethod.Get, client.Url(Endpoints.GameRoomCurrent), null, ct, playerToken: playerToken);

        /// <summary>
        /// Stops the current game room and removes all associated data (host only).
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The host's authentication token.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Success response confirming the room was stopped.</returns>
        public static Task<SuccessResponse> StopRoomAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<SuccessResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomStop), null, ct, playerToken: playerToken);

        /// <summary>
        /// Kicks a player from the game room (host only).
        /// Cannot kick yourself.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The host's authentication token.</param>
        /// <param name="playerId">The ID of the player to kick.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Response confirming the player was kicked.</returns>
        public static Task<RoomKickResponse> KickPlayerAsync(Client client, string playerToken, int playerId, CancellationToken ct = default)
            => client.Send<RoomKickResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomKick), new RoomKickRequest { player_id = playerId }, ct, playerToken: playerToken);

        /// <summary>
        /// Writes the latest durable authoritative game-state checkpoint for
        /// the current room (host only). The payload is opaque to the platform,
        /// must serialize to at most 64 KiB of canonical JSON, and is written
        /// through a required exactly-once operation receipt. Pass the last
        /// durable sequence as expectedSeq for optimistic concurrency; use zero
        /// when the room must not already have a checkpoint. Retrying the same
        /// logical write requires the same operationId and replays the original
        /// sequence/hash instead of writing twice.
        /// </summary>
        public static Task<RoomStateCheckpointWriteResponse> SaveRoomStateCheckpointAsync<T>(Client client, string playerToken, T state,
            long? expectedSeq = null, string operationId = null, CancellationToken ct = default) where T : class, new()
        {
            if (state == null) throw new ArgumentNullException(nameof(state));
            return client.Send<RoomStateCheckpointWriteResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomStateCheckpoint),
                new RoomStateCheckpointWriteRequest(JsonUtility.ToJson(state), operationId, expectedSeq), ct, playerToken: playerToken);
        }

        /// <summary>
        /// Reads the latest durable game-state checkpoint for the current
        /// room. Every room member may read it after reconnect/recovery; only
        /// the host may write it. In-flight realtime traffic around a transport
        /// close is not replayed, so this checkpoint is the authoritative
        /// resynchronization point.
        /// </summary>
        public static Task<RoomStateCheckpointResponse> GetRoomStateCheckpointAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<RoomStateCheckpointResponse>(HttpMethod.Get, client.Url(Endpoints.GameRoomStateCheckpoint), null, ct, playerToken: playerToken);

        public static Task<Client.JsonResponse> GetRoomStateCheckpointJsonAsync(Client client, string playerToken, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Get, client.Url(Endpoints.GameRoomStateCheckpoint), ct: ct, playerToken: playerToken);

        public static Task<Client.JsonResponse> SaveRoomStateCheckpointJsonAsync(Client client, string playerToken, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomStateCheckpoint), ct: ct, playerToken: playerToken, rawJson: json);

        /// <summary>
        /// Updates the password for the game room (host only).
        /// Use empty string to remove the password.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The host's authentication token.</param>
        /// <param name="password">New password, or null to remove the password.</param>
        /// <param name="ct">Cancellation token for the async operation.</param>
        /// <returns>Success response confirming the password was updated.</returns>
        public static Task<SuccessResponse> UpdateRoomPasswordAsync(Client client, string playerToken, string password = null, CancellationToken ct = default)
            => client.Send<SuccessResponse>(HttpMethod.Post, client.Url(Endpoints.GameRoomPassword), new RoomPasswordUpdateRequest(password), ct, playerToken: playerToken);
    }
}
