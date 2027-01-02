package com.michitai.multiplayer.core.rooms.actions;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for submitting an action to target players.
 */
public class ActionSubmitRequest {
    @JsonProperty("target_players")
    private String targetPlayers;

    @JsonProperty("action_type")
    private String actionType;

    @JsonProperty("request_data")
    private String requestData;

    @JsonProperty("target_players_ids")
    private int[] targetPlayersIds;
    @JsonProperty("operation_id")
    private String operationId;

    public ActionSubmitRequest(ERoomTargetPlayers targetPlayers, String actionType, String requestData, int[] targetPlayersIds) {
        this(targetPlayers, actionType, requestData, targetPlayersIds, null);
    }

    public ActionSubmitRequest(ERoomTargetPlayers targetPlayers, String actionType, String requestData, int[] targetPlayersIds, String operationId) {
        this.targetPlayers = targetPlayers.name().toLowerCase();
        this.actionType = actionType;
        this.requestData = requestData;
        this.targetPlayersIds = targetPlayersIds;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getTargetPlayers() {
        return targetPlayers;
    }

    public void setTargetPlayers(String targetPlayers) {
        this.targetPlayers = targetPlayers;
    }

    public String getActionType() {
        return actionType;
    }

    public void setActionType(String actionType) {
        this.actionType = actionType;
    }

    public String getRequestData() {
        return requestData;
    }

    public void setRequestData(String requestData) {
        this.requestData = requestData;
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
