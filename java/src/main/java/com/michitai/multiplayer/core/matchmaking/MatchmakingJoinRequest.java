package com.michitai.multiplayer.core.matchmaking;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for joining a matchmaking lobby (direct join or join request).
 * Serializes to { password, player_data } — the shape the backend expects.
 */
public class MatchmakingJoinRequest {
    @JsonProperty("password")
    private String password;

    @JsonProperty("player_data")
    private String playerData;

    @JsonProperty("join_token")
    private String joinToken;
    @JsonProperty("operation_id")
    private String operationId;

    public MatchmakingJoinRequest(String password, String playerData) {
        this(password, playerData, null);
    }

    public MatchmakingJoinRequest(String password, String playerData, String joinToken) {
        this(password, playerData, joinToken, null);
    }

    public MatchmakingJoinRequest(String password, String playerData, String joinToken, String operationId) {
        this.password = password;
        this.playerData = playerData;
        this.joinToken = joinToken;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getPassword() {
        return password;
    }

    public void setPassword(String password) {
        this.password = password;
    }

    public String getPlayerData() {
        return playerData;
    }

    public void setPlayerData(String playerData) {
        this.playerData = playerData;
    }

    /**
     * Invite join token — bypasses the password and join_by_requests approval.
     */
    public String getJoinToken() {
        return joinToken;
    }

    public void setJoinToken(String joinToken) {
        this.joinToken = joinToken;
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
