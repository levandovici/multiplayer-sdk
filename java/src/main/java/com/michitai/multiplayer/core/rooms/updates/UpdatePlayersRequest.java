package com.michitai.multiplayer.core.rooms.updates;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;
import com.michitai.multiplayer.core.rooms.actions.ERoomTargetPlayers;

/**
 * Request for sending updates to target players.
 */
public class UpdatePlayersRequest {
    @JsonProperty("target_players")
    private String targetPlayers;

    @JsonProperty("type")
    private String type;

    @JsonProperty("data")
    private String data;

    @JsonProperty("target_players_ids")
    private int[] targetPlayersIds;
    @JsonProperty("operation_id")
    private String operationId;

    public UpdatePlayersRequest(ERoomTargetPlayers targetPlayers, String type, String data, int[] targetPlayersIds) {
        this(targetPlayers, type, data, targetPlayersIds, null);
    }

    public UpdatePlayersRequest(ERoomTargetPlayers targetPlayers, String type, String data, int[] targetPlayersIds, String operationId) {
        this.targetPlayers = targetPlayers.name().toLowerCase();
        this.type = type;
        this.data = data;
        this.targetPlayersIds = targetPlayersIds;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getTargetPlayers() {
        return targetPlayers;
    }

    public void setTargetPlayers(String targetPlayers) {
        this.targetPlayers = targetPlayers;
    }

    public String getType() {
        return type;
    }

    public void setType(String type) {
        this.type = type;
    }

    public String getData() {
        return data;
    }

    public void setData(String data) {
        this.data = data;
    }

    public int[] getTargetPlayersIds() {
        return targetPlayersIds;
    }

    public void setTargetPlayersIds(int[] targetPlayersIds) {
        this.targetPlayersIds = targetPlayersIds;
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
