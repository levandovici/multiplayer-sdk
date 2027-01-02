package com.michitai.multiplayer.core.players;

import com.fasterxml.jackson.databind.ObjectMapper;
import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.OperationIds;
import com.michitai.multiplayer.SuccessResponse;

import java.io.IOException;

/**
 * Provides methods for player management including registration, authentication,
 * data management, and administrative operations like banning.
 */
public class Players {
    private static final ObjectMapper objectMapper = Client.JSON_MAPPER;

    /**
     * Registers a new player with the game.
     *
     * @param client The API client instance.
     * @param name The player's display name.
     * @param playerData Optional initial player data.
     * @return Response containing the player ID and private key token.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayer(Client client, String name, Object playerData) throws IOException {
        return registerPlayer(client, name, playerData, null);
    }

    /**
     * Registers a new player with the game, binding an explicit exactly-once
     * operation ID. A fresh random ID is generated when {@code operationId}
     * is null; pass a stable value to retry the same logical registration
     * across timeouts or restarts — the replay returns the original account
     * instead of creating a duplicate.
     *
     * @param client The API client instance.
     * @param name The player's display name.
     * @param playerData Optional initial player data.
     * @param operationId Exactly-once operation key (32-64 chars from [A-Za-z0-9_-]
     *                    for registration; keep it out of logs — it is a replay capability).
     * @return Response containing the player ID and private key token.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayer(Client client, String name, Object playerData, String operationId) throws IOException {
        String dataJson = playerData != null ? objectMapper.writeValueAsString(playerData) : null;
        PlayerRegisterRequest request = new PlayerRegisterRequest(name, dataJson, null, null, null, null, false, operationId);
        return client.post(client.url(Endpoints.GAME_PLAYERS_REGISTER), request, PlayerRegisterResponse.class);
    }

    /**
     * Registers or logs in a player via a Steam auth ticket. Requires the
     * project to enable Steam accounts in the API cabinet. The ticket comes
     * from ISteamUser::GetAuthTicketForWebApi, hex-encoded, and is
     * single-use — request a fresh one for every login. The same call
     * creates the account on first use and logs the player in afterwards,
     * so the account survives reinstalls via the SteamID.
     * <p>
     * Ticket minting is out of scope for this SDK (server-side tooling and
     * tests): Java game clients should use a Steamworks binding such as
     * steamworks4j — {@code SteamUser.getAuthTicketForWebApi(identity)} —
     * or the built-in Steam helpers in the unity/.NET/C++ SDKs.
     *
     * @param client The API client instance.
     * @param steamTicket Hex-encoded ticket from GetAuthTicketForWebApi.
     * @param steamIdentity Identity string passed to GetAuthTicketForWebApi (pass null if none was used).
     * @param name Optional display name; the server generates one from the SteamID when null.
     * @param playerData Optional initial player data.
     * @return Response containing the player ID, private key token and steam ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithSteam(Client client, String steamTicket,
            String steamIdentity, String name, Object playerData) throws IOException {
        return registerPlayerWithSteam(client, steamTicket, steamIdentity, name, playerData, null);
    }

    /**
     * Registers or logs in a player via a Steam auth ticket, optionally
     * linking the verified SteamID to an existing account. When
     * {@code playerToken} identifies a player of this game, the server binds
     * the SteamID to that row instead of creating a second account
     * (account="linked") — name, tag, friends and progress survive.
     *
     * @param client The API client instance.
     * @param steamTicket Hex-encoded ticket from GetAuthTicketForWebApi.
     * @param steamIdentity Identity string passed to GetAuthTicketForWebApi (pass null if none was used).
     * @param name Optional display name; the server generates one from the SteamID when null.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the SteamID to.
     * @return Response containing the player ID, private key token and steam ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithSteam(Client client, String steamTicket,
            String steamIdentity, String name, Object playerData, String playerToken) throws IOException {
        return registerPlayerWithSteam(client, steamTicket, steamIdentity, name, playerData, playerToken, false);
    }

    /**
     * Registers or logs in a player via a Steam auth ticket, optionally
     * restoring a pending-deletion account after explicit user confirmation.
     * The fresh provider ticket proves identity even after a reinstall;
     * {@code restore} must never be set automatically.
     *
     * @param client The API client instance.
     * @param steamTicket Hex-encoded ticket from GetAuthTicketForWebApi.
     * @param steamIdentity Identity string passed to GetAuthTicketForWebApi (pass null if none was used).
     * @param name Optional display name; the server generates one from the SteamID when null.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the SteamID to.
     * @param restore Explicit user consent to cancel a pending account deletion.
     * @return Response containing the player ID, private key token and steam ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithSteam(Client client, String steamTicket,
            String steamIdentity, String name, Object playerData, String playerToken, boolean restore) throws IOException {
        return registerPlayerWithSteam(client, steamTicket, steamIdentity, name, playerData, playerToken, restore, null);
    }

    /**
     * Registers or logs in a player via a Steam auth ticket with an explicit
     * exactly-once operation ID. See {@link #registerPlayer(Client, String, Object, String)}.
     *
     * @param client The API client instance.
     * @param steamTicket Hex-encoded ticket from GetAuthTicketForWebApi.
     * @param steamIdentity Identity string passed to GetAuthTicketForWebApi (pass null if none was used).
     * @param name Optional display name; the server generates one from the SteamID when null.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the SteamID to.
     * @param restore Explicit user consent to cancel a pending account deletion.
     * @param operationId Exactly-once operation key — a fresh random ID is generated when null.
     * @return Response containing the player ID, private key token and steam ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithSteam(Client client, String steamTicket,
            String steamIdentity, String name, Object playerData, String playerToken, boolean restore, String operationId) throws IOException {
        String dataJson = playerData != null ? objectMapper.writeValueAsString(playerData) : null;
        PlayerRegisterRequest request = new PlayerRegisterRequest(name, dataJson, steamTicket, steamIdentity,
            null, null, restore, operationId);
        return client.send("POST", client.url(Endpoints.GAME_PLAYERS_REGISTER), request,
            PlayerRegisterResponse.class, playerToken, false);
    }

    /**
     * Registers or logs in a player via a Steam auth ticket with defaults.
     * See {@link #registerPlayerWithSteam(Client, String, String, String, Object)}.
     *
     * @param client The API client instance.
     * @param steamTicket Hex-encoded ticket from GetAuthTicketForWebApi.
     * @return Response containing the player ID, private key token and steam ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithSteam(Client client, String steamTicket) throws IOException {
        return registerPlayerWithSteam(client, steamTicket, null, null, null);
    }

    /**
     * Registers or logs in a player via a Google Play Games Services server
     * auth code. Requires the project to enable Google Play accounts in the
     * API cabinet. The code comes from
     * GamesSignInClient.requestServerSideAccess (minted for the project's
     * OAuth web credential) and is single-use — request a fresh one for
     * every login. The same call creates the account on first use and logs
     * the player in afterwards, so the account survives reinstalls via the
     * Play Games player_id.
     *
     * @param client The API client instance.
     * @param googleAuthCode Server auth code from requestServerSideAccess.
     * @param googleIntegrityToken Play Integrity token — required when the project enables the ownership check (null otherwise).
     * @param name Optional display name; the server generates one from the player_id when null.
     * @param playerData Optional initial player data.
     * @return Response containing the player ID, private key token and google player ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithGoogle(Client client, String googleAuthCode,
            String googleIntegrityToken, String name, Object playerData) throws IOException {
        return registerPlayerWithGoogle(client, googleAuthCode, googleIntegrityToken, name, playerData, null);
    }

    /**
     * Registers or logs in a player via a Google Play server auth code,
     * optionally linking the verified player_id to an existing account. When
     * {@code playerToken} identifies a player of this game, the server binds
     * the player_id to that row instead of creating a second account
     * (account="linked") — name, tag, friends and progress survive.
     *
     * @param client The API client instance.
     * @param googleAuthCode Server auth code from requestServerSideAccess.
     * @param googleIntegrityToken Play Integrity token — required when the project enables the ownership check (null otherwise).
     * @param name Optional display name; the server generates one from the player_id when null.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the player_id to.
     * @return Response containing the player ID, private key token and google player ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithGoogle(Client client, String googleAuthCode,
            String googleIntegrityToken, String name, Object playerData, String playerToken) throws IOException {
        return registerPlayerWithGoogle(client, googleAuthCode, googleIntegrityToken, name, playerData, playerToken, false);
    }

    /**
     * Registers or logs in a player via a Google Play server auth code,
     * optionally restoring a pending-deletion account after explicit user
     * confirmation. The fresh provider credential proves identity even after
     * a reinstall; {@code restore} must never be set automatically.
     *
     * @param client The API client instance.
     * @param googleAuthCode Server auth code from requestServerSideAccess.
     * @param googleIntegrityToken Play Integrity token — required when the project enables the ownership check (null otherwise).
     * @param name Optional display name; the server generates one from the player_id when null.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the player_id to.
     * @param restore Explicit user consent to cancel a pending account deletion.
     * @return Response containing the player ID, private key token and google player ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithGoogle(Client client, String googleAuthCode,
            String googleIntegrityToken, String name, Object playerData, String playerToken, boolean restore) throws IOException {
        return registerPlayerWithGoogle(client, googleAuthCode, googleIntegrityToken, name, playerData, playerToken, restore, null);
    }

    /**
     * Registers or logs in a player via a Google Play server auth code with an
     * explicit exactly-once operation ID. See {@link #registerPlayer(Client, String, Object, String)}.
     *
     * @param client The API client instance.
     * @param googleAuthCode Server auth code from Google Play Games Services.
     * @param googleIntegrityToken Optional Play Integrity token.
     * @param name Optional display name.
     * @param playerData Optional initial player data.
     * @param playerToken Optional existing player token to link the Google account to.
     * @param restore Explicit user consent to cancel a pending account deletion.
     * @param operationId Exactly-once operation key — a fresh random ID is generated when null.
     * @return Response containing the player ID, private key token and Google player ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithGoogle(Client client, String googleAuthCode,
            String googleIntegrityToken, String name, Object playerData, String playerToken, boolean restore, String operationId) throws IOException {
        String dataJson = playerData != null ? objectMapper.writeValueAsString(playerData) : null;
        PlayerRegisterRequest request = new PlayerRegisterRequest(name, dataJson, null, null,
            googleAuthCode, googleIntegrityToken, restore, operationId);
        return client.send("POST", client.url(Endpoints.GAME_PLAYERS_REGISTER), request,
            PlayerRegisterResponse.class, playerToken, false);
    }

    /**
     * Registers or logs in a player via a Google Play server auth code with defaults.
     * See {@link #registerPlayerWithGoogle(Client, String, String, String, Object)}.
     *
     * @param client The API client instance.
     * @param googleAuthCode Server auth code from requestServerSideAccess.
     * @return Response containing the player ID, private key token and google player ID.
     * @throws IOException if the request fails.
     */
    public static PlayerRegisterResponse registerPlayerWithGoogle(Client client, String googleAuthCode) throws IOException {
        return registerPlayerWithGoogle(client, googleAuthCode, null, null, null);
    }

    /**
     * Authenticates a player using their private token and retrieves their data.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response containing the authenticated player information.
     * @throws IOException if the request fails.
     */
    public static PlayerAuthResponse<?> authenticatePlayer(Client client, String playerToken) throws IOException {
        return authenticatePlayer(client, playerToken, Object.class);
    }

    /**
     * Authenticates a player using their private token and retrieves their data.
     *
     * @param <T> The type to deserialize player data into.
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param dataType The class to deserialize player data into.
     * @return Response containing the authenticated player information with typed player data.
     * @throws IOException if the request fails.
     */
    public static <T> PlayerAuthResponse<T> authenticatePlayer(Client client, String playerToken, Class<T> dataType) throws IOException {
        return client.send("PUT",client.url(Endpoints.GAME_PLAYERS_LOGIN), null,
            client.parametricType(PlayerAuthResponse.class, dataType), playerToken, false);
    }

    /**
     * Sends a heartbeat to maintain the player's online status.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response confirming the heartbeat was received.
     * @throws IOException if the request fails.
     */
    public static PlayerHeartbeatResponse sendPlayerHeartbeat(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_HEARTBEAT), null, PlayerHeartbeatResponse.class, playerToken, false);
    }

    /**
     * Logs out a player from the game.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response confirming the logout.
     * @throws IOException if the request fails.
     */
    public static PlayerLogoutResponse logoutPlayer(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_LOGOUT), null, PlayerLogoutResponse.class, playerToken, false);
    }

    /**
     * Renames a player to a new name (2-50 characters).
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param newName The new name for the player.
     * @return Response confirming the name change.
     * @throws IOException if the request fails.
     */
    public static PlayerRenameResponse renamePlayer(Client client, String playerToken, String newName) throws IOException {
        PlayerRenameRequest request = new PlayerRenameRequest(newName);
        return client.send("PUT",client.url(Endpoints.GAME_PLAYERS_RENAME), request, PlayerRenameResponse.class, playerToken, false);
    }

    /**
     * Rotates the player's private key. The current token authenticates the
     * request and is invalidated; persist the returned new key.
     *
     * @param client The API client instance.
     * @param playerToken The player's current private authentication token.
     * @return Response containing the new private key token.
     * @throws IOException if the request fails.
     */
    public static PlayerRotateResponse rotatePlayerKey(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_ROTATE), null, PlayerRotateResponse.class, playerToken, false);
    }

    /**
     * Schedules deletion of the player's own account (store/data-rights
     * compliance). Authenticated by the current token only — banned
     * players can still delete their account. The account freezes immediately
     * and is permanently purged after the grace window unless restored. Keep
     * the credential during the window so the player can restore;
     * provider-linked accounts can also restore through a fresh provider
     * sign-in with the explicit restore flag after a reinstall.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response confirming the deletion.
     * @throws IOException if the request fails.
     */
    public static PlayerDeleteResponse deleteAccount(Client client, String playerToken) throws IOException {
        return client.send("DELETE",client.url(Endpoints.GAME_PLAYERS_DELETE), null, PlayerDeleteResponse.class, playerToken, false);
    }

    /**
     * Cancels a pending account deletion inside the grace window.
     * Authenticated by the player token — always a deliberate user action,
     * never automatic, so background logins and heartbeats cannot silently
     * undo a deletion the player actually wants.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response confirming the restoration.
     * @throws IOException if the request fails.
     */
    public static PlayerRestoreResponse restoreAccount(Client client, String playerToken) throws IOException {
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_RESTORE), null, PlayerRestoreResponse.class, playerToken, false);
    }

    /**
     * Bans a player from the game with a specified duration.
     * Requires the private API token for authentication.
     *
     * @param client The API client instance.
     * @param playerId The ID of the player to ban.
     * @param banDuration The duration of the ban (HOUR, DAY, WEEK, MONTH, QUARTER, YEAR, FOREVER).
     * @param banReason Optional reason for the ban.
     * @return Response containing the ban details.
     * @throws IOException if the request fails.
     */
    public static PlayerBanResponse banPlayer(Client client, int playerId, String banDuration, String banReason) throws IOException {
        PlayerBanRequest request = new PlayerBanRequest(playerId, banDuration, banReason);
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_BAN), request, PlayerBanResponse.class, null, true);
    }

    /**
     * Bans a player from the game with a specified duration.
     * Requires the private API token for authentication.
     *
     * @param client The API client instance.
     * @param playerId The ID of the player to ban.
     * @param banDuration The duration of the ban.
     * @param banReason Optional reason for the ban.
     * @return Response containing the ban details.
     * @throws IOException if the request fails.
     */
    public static PlayerBanResponse banPlayer(Client client, int playerId, EBanTime banDuration, String banReason) throws IOException {
        return banPlayer(client, playerId, banDuration.name().toLowerCase(), banReason);
    }

    /**
     * Unbans a previously banned player.
     * Requires the private API token for authentication.
     *
     * @param client The API client instance.
     * @param playerId The ID of the player to unban.
     * @return Response confirming the player was unbanned.
     * @throws IOException if the request fails.
     */
    public static PlayerUnbanResponse unbanPlayer(Client client, int playerId) throws IOException {
        PlayerUnbanRequest request = new PlayerUnbanRequest(playerId);
        return client.send("POST",client.url(Endpoints.GAME_PLAYERS_UNBAN), request, PlayerUnbanResponse.class, null, true);
    }

    /**
     * Retrieves a player's data with typed deserialization support.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @return Response containing the player's data.
     * @throws IOException if the request fails.
     */
    public static PlayerDataResponse<?> getPlayerData(Client client, String playerToken) throws IOException {
        return getPlayerData(client, playerToken, Object.class);
    }

    /**
     * Retrieves a player's data with typed deserialization support.
     *
     * @param <T> The type to deserialize player data into.
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param dataType The class to deserialize player data into.
     * @return Response containing the player's data.
     * @throws IOException if the request fails.
     */
    public static <T> PlayerDataResponse<T> getPlayerData(Client client, String playerToken, Class<T> dataType) throws IOException {
        return client.send("GET",client.url(Endpoints.GAME_DATA_PLAYER_GET), null,
            client.parametricType(PlayerDataResponse.class, dataType), playerToken, false);
    }

    /**
     * Updates a player's data with the provided object.
     *
     * @param client The API client instance.
     * @param playerToken The player's private authentication token.
     * @param data The player data object to update.
     * @return Success response confirming the update.
     * @throws IOException if the request fails.
     */
    public static SuccessResponse updatePlayerData(Client client, String playerToken, Object data) throws IOException {
        return client.send("PUT",client.url(Endpoints.GAME_DATA_PLAYER_UPDATE), data, SuccessResponse.class, playerToken, false);
    }
}
