package com.michitai.multiplayer.core.rooms;

import com.fasterxml.jackson.databind.ObjectMapper;
import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.SuccessResponse;

import java.io.IOException;

/**
 * Provides methods for game room management including creation, joining,
 * player management, actions, updates, and administrative operations.
 */
public class Rooms {
    private static final ObjectMapper objectMapper = Client.JSON_MAPPER;

    /**
     * Creates a new game room with specified configuration.
     *
     * @param client The API client instance.
     * @param playerToken The host's player token.
     * @param roomName The name of the game room.
     * @param maxPlayers Maximum number of players allowed.
     * @param password Optional password for the room.
     * @param hostSwitch Whether host can switch.
     * @param canLeaveRoom Whether players can leave.
     * @param realtime Whether room supports realtime.
     * @param playerData Optional player data for the host.
     * @param rules Optional game rules for the room.
     * @return Response containing the created room ID.
     * @throws IOException if the request fails.
     */
    public static RoomCreateResponse createRoom(Client client, String playerToken, String roomName, int maxPlayers,
            String password, boolean hostSwitch, boolean canLeaveRoom, boolean realtime, Object playerData, Object rules) throws IOException {
        return createRoom(client, playerToken, roomName, maxPlayers, password, hostSwitch, canLeaveRoom, realtime, playerData, rules, null);
    }

    /**
     * Creates a new room with an explicit exactly-once operation ID. A fresh
     * random ID is generated when {@code operationId} is null; pass a stable
     * value to retry the same logical creation across timeouts or restarts —
     * the replay returns the original room instead of creating a duplicate.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param roomName Display name for the room.
     * @param maxPlayers Maximum number of players.
     * @param password Optional room password.
     * @param hostSwitch Whether host migration is enabled.
     * @param canLeaveRoom Whether players can leave freely.
     * @param realtime Whether the room uses the realtime service.
     * @param playerData Optional initial player data for the host.
     * @param rules Optional room rules.
     * @param operationId Exactly-once operation key — a fresh random ID is generated when null.
     * @return Response containing the room ID.
     * @throws IOException if the request fails.
     */
    public static RoomCreateResponse createRoom(Client client, String playerToken, String roomName, int maxPlayers,
            String password, boolean hostSwitch, boolean canLeaveRoom, boolean realtime, Object playerData, Object rules, String operationId) throws IOException {
        String playerDataJson = playerData != null ? objectMapper.writeValueAsString(playerData) : null;
        String rulesJson = rules != null ? objectMapper.writeValueAsString(rules) : null;
        
        RoomCreateRequest request = new RoomCreateRequest(roomName, password, maxPlayers, hostSwitch, realtime, playerDataJson, rulesJson, operationId);
        return client.send("POST",client.url(Endpoints.GAME_ROOM_CREATE), request, RoomCreateResponse.class, playerToken, false);
    }

    /**
     * Retrieves a list of available game rooms.
     *
     * @param client The API client instance.
     * @param search Optional search term to filter rooms.
     * @param limit Optional limit on the number of results.
     * @return Response containing the list of game rooms.
     * @throws IOException if the request fails.
     */
    public static RoomListResponse<?> getRooms(Client client, String search, Integer limit) throws IOException {
        return getRooms(client, search, limit, Object.class);
    }

    /**
     * Retrieves a list of available game rooms.
     *
     * @param <T> The type to deserialize room rules into.
     * @param client The API client instance.
     * @param search Optional search term to filter rooms.
     * @param limit Optional limit on the number of results.
     * @param rulesType The class to deserialize room rules into.
     * @return Response containing the list of game rooms with typed rules.
     * @throws IOException if the request fails.
     */
    public static <T> RoomListResponse<T> getRooms(Client client, String search, Integer limit, Class<T> rulesType) throws IOException {
        RoomListRequest request = new RoomListRequest(search, limit);
        return client.post(client.url(Endpoints.GAME_ROOM_LIST), request,
            client.parametricType(RoomListResponse.class, rulesType));
    }

    /**
     * Joins an existing game room.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @param roomId The ID of the room to join.
     * @param password Optional password if the room is password-protected.
     * @param playerData Optional player data to include when joining.
     * @return Response confirming the player joined the room.
     * @throws IOException if the request fails.
     */
    public static RoomJoinResponse joinRoom(Client client, String playerToken, String roomId, String password, Object playerData) throws IOException {
        return joinRoom(client, playerToken, roomId, password, playerData, null);
    }

    /**
     * Joins an existing game room. A valid invite join token bypasses the
     * room password.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @param roomId The ID of the room to join.
     * @param password Optional password if the room is password-protected.
     * @param playerData Optional player data to include when joining.
     * @param joinToken Optional invite join token from a friend invite or Steam connect string.
     * @return Response confirming the player joined the room.
     * @throws IOException if the request fails.
     */
    public static RoomJoinResponse joinRoom(Client client, String playerToken, String roomId, String password, Object playerData, String joinToken) throws IOException {
        return joinRoom(client, playerToken, roomId, password, playerData, joinToken, null);
    }

    /**
     * Joins a room with an explicit exactly-once operation ID. A fresh random
     * ID is generated when {@code operationId} is null; pass a stable value to
     * retry the same logical join across timeouts or restarts — the replay
     * returns the original outcome instead of double-joining.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param roomId The room ID to join.
     * @param password Optional room password.
     * @param playerData Optional player data.
     * @param joinToken Optional invite join token — bypasses the password.
     * @param operationId Exactly-once operation key — a fresh random ID is generated when null.
     * @return Response confirming the join.
     * @throws IOException if the request fails.
     */
    public static RoomJoinResponse joinRoom(Client client, String playerToken, String roomId, String password, Object playerData, String joinToken, String operationId) throws IOException {
        String playerDataJson = playerData != null ? objectMapper.writeValueAsString(playerData) : null;
        String endpoint = String.format(Endpoints.GAME_ROOM_JOIN, roomId);

        RoomJoinRequest request = new RoomJoinRequest(password, playerDataJson, joinToken, operationId);

        return client.send("POST",client.url(endpoint), request, RoomJoinResponse.class, playerToken, false);
    }

    /**
     * Leaves the current game room.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @return Response confirming the player left the room.
     * @throws IOException if the request fails.
     */
    public static RoomLeaveResponse leaveRoom(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_ROOM_LEAVE), null, RoomLeaveResponse.class, playerToken, false);
    }

    /** Gets the latest durable room-state checkpoint as raw JSON. */
    public static Client.JsonResponse getRoomStateCheckpointJson(Client client, String playerToken) throws IOException {
        return client.send("GET", client.url("core/game_room.php/state/checkpoint"), null, Client.JsonResponse.class, playerToken, false);
    }

    /** Writes the latest durable room-state checkpoint as raw JSON. */
    public static Client.JsonResponse saveRoomStateCheckpointJson(Client client, String playerToken, Object body) throws IOException {
        return client.send("POST", client.url("core/game_room.php/state/checkpoint"), body, Client.JsonResponse.class, playerToken, false);
    }

    /**
     * Gets the list of players in the current game room.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @return Response containing the list of players in the room.
     * @throws IOException if the request fails.
     */
    public static RoomPlayersResponse<?> getRoomPlayers(Client client, String playerToken) throws IOException {
        return getRoomPlayers(client, playerToken, Object.class);
    }

    /**
     * Gets the list of players in the current game room.
     *
     * @param <T> The type to deserialize player data into.
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @param dataType The class to deserialize player data into.
     * @return Response containing the list of players in the room with typed player data.
     * @throws IOException if the request fails.
     */
    public static <T> RoomPlayersResponse<T> getRoomPlayers(Client client, String playerToken, Class<T> dataType) throws IOException {
        return client.send("GET",client.url(Endpoints.GAME_ROOM_PLAYERS), null,
            client.parametricType(RoomPlayersResponse.class, dataType), playerToken, false);
    }

    /**
     * Sends a heartbeat to maintain the player's presence in the game room.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @return Response confirming the heartbeat was received.
     * @throws IOException if the request fails.
     */
    public static HeartbeatResponse sendRoomHeartbeat(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_ROOM_HEARTBEAT), null, HeartbeatResponse.class, playerToken, false);
    }

    /**
     * Gets comprehensive information about the current game room including players and pending actions.
     *
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @return Response containing detailed room information.
     * @throws IOException if the request fails.
     */
    public static CurrentRoomResponse<?> getCurrentRoom(Client client, String playerToken) throws IOException {
        return getCurrentRoom(client, playerToken, Object.class);
    }

    /**
     * Gets comprehensive information about the current game room including players and pending actions.
     *
     * @param <T> The type to deserialize room rules into.
     * @param client The API client instance.
     * @param playerToken The player's authentication token.
     * @param rulesType The class to deserialize room rules into.
     * @return Response containing detailed room information with typed rules.
     * @throws IOException if the request fails.
     */
    public static <T> CurrentRoomResponse<T> getCurrentRoom(Client client, String playerToken, Class<T> rulesType) throws IOException {
        return client.send("GET",client.url(Endpoints.GAME_ROOM_CURRENT), null,
            client.parametricType(CurrentRoomResponse.class, rulesType), playerToken, false);
    }

    /**
     * Stops the current game room and removes all associated data (host only).
     *
     * @param client The API client instance.
     * @param playerToken The host's authentication token.
     * @return Success response confirming the room was stopped.
     * @throws IOException if the request fails.
     */
    public static SuccessResponse stopRoom(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_ROOM_STOP), null, SuccessResponse.class, playerToken, false);
    }

    /**
     * Kicks a player from the game room (host only).
     * Cannot kick yourself.
     *
     * @param client The API client instance.
     * @param playerToken The host's authentication token.
     * @param playerId The ID of the player to kick.
     * @return Response confirming the player was kicked.
     * @throws IOException if the request fails.
     */
    public static RoomKickResponse kickPlayer(Client client, String playerToken, int playerId) throws IOException {
        RoomKickRequest request = new RoomKickRequest(playerId);
        return client.send("POST",client.url(Endpoints.GAME_ROOM_KICK), request, RoomKickResponse.class, playerToken, false);
    }

    /**
     * Updates the password for the game room (host only).
     * Use empty string to remove the password.
     *
     * @param client The API client instance.
     * @param playerToken The host's authentication token.
     * @param password New password, or null to remove the password.
     * @return Success response confirming the password was updated.
     * @throws IOException if the request fails.
     */
    public static SuccessResponse updateRoomPassword(Client client, String playerToken, String password) throws IOException {
        RoomPasswordUpdateRequest request = new RoomPasswordUpdateRequest(password);
        return client.send("POST",client.url(Endpoints.GAME_ROOM_PASSWORD), request, SuccessResponse.class, playerToken, false);
    }
}
