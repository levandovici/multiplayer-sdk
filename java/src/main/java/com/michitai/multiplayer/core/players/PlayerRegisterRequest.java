package com.michitai.multiplayer.core.players;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for registering a new player.
 */
public class PlayerRegisterRequest {
    @JsonProperty("player_name")
    private String playerName;

    @JsonProperty("player_data")
    private String playerData;

    @JsonProperty("steam_ticket")
    private String steamTicket;

    @JsonProperty("steam_identity")
    private String steamIdentity;

    @JsonProperty("google_auth_code")
    private String googleAuthCode;

    @JsonProperty("google_integrity_token")
    private String googleIntegrityToken;

    @JsonProperty("restore")
    private boolean restore;
    @JsonProperty("operation_id")
    private String operationId;

    public PlayerRegisterRequest(String playerName, String playerData) {
        this(playerName, playerData, null, null);
    }

    public PlayerRegisterRequest(String playerName, String playerData, String steamTicket, String steamIdentity) {
        this(playerName, playerData, steamTicket, steamIdentity, null, null);
    }

    public PlayerRegisterRequest(String playerName, String playerData, String steamTicket, String steamIdentity,
            String googleAuthCode, String googleIntegrityToken) {
        this(playerName, playerData, steamTicket, steamIdentity, googleAuthCode, googleIntegrityToken, false);
    }

    public PlayerRegisterRequest(String playerName, String playerData, String steamTicket, String steamIdentity,
            String googleAuthCode, String googleIntegrityToken, boolean restore) {
        this(playerName, playerData, steamTicket, steamIdentity, googleAuthCode, googleIntegrityToken, restore, null);
    }

    public PlayerRegisterRequest(String playerName, String playerData, String steamTicket, String steamIdentity,
            String googleAuthCode, String googleIntegrityToken, boolean restore, String operationId) {
        this.playerName = playerName;
        this.playerData = playerData;
        this.steamTicket = steamTicket;
        this.steamIdentity = steamIdentity;
        this.googleAuthCode = googleAuthCode;
        this.googleIntegrityToken = googleIntegrityToken;
        this.restore = restore;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getPlayerName() {
        return playerName;
    }

    public void setPlayerName(String playerName) {
        this.playerName = playerName;
    }

    public String getPlayerData() {
        return playerData;
    }

    public void setPlayerData(String playerData) {
        this.playerData = playerData;
    }

    public String getSteamTicket() {
        return steamTicket;
    }

    public void setSteamTicket(String steamTicket) {
        this.steamTicket = steamTicket;
    }

    public String getSteamIdentity() {
        return steamIdentity;
    }

    public void setSteamIdentity(String steamIdentity) {
        this.steamIdentity = steamIdentity;
    }

    public String getGoogleAuthCode() {
        return googleAuthCode;
    }

    public void setGoogleAuthCode(String googleAuthCode) {
        this.googleAuthCode = googleAuthCode;
    }

    public String getGoogleIntegrityToken() {
        return googleIntegrityToken;
    }

    public void setGoogleIntegrityToken(String googleIntegrityToken) {
        this.googleIntegrityToken = googleIntegrityToken;
    }

    public boolean isRestore() {
        return restore;
    }

    public void setRestore(boolean restore) {
        this.restore = restore;
    }

    /**
     * Gets the exactly-once operation key. A fresh random ID is generated at
     * construction, so retrying with the same object replays the committed
     * outcome instead of duplicating the mutation.
     */
    public String getOperationId() {
        return operationId;
    }

    /**
     * Sets an explicit exactly-once operation key — use a stable value to
     * retry the same logical operation across object instances.
     */
    public void setOperationId(String operationId) {
        this.operationId = operationId;
    }
}
