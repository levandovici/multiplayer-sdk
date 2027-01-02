package com.michitai.multiplayer.core.rooms.actions;

import com.michitai.multiplayer.OperationIds;

/**
 * Request parameters for submitting an action to players in a room.
 * Allows targeting specific players with typed action data.
 *
 * @param <T> The type of request data.
 */
public class SubmitAction<T> {
    private ERoomTargetPlayers targetPlayers;
    private int[] targetPlayersIds;
    private String actionType;
    private T requestData;
    private String operationId;

    public SubmitAction(ERoomTargetPlayers targetPlayers, String actionType, T requestData, int[] targetPlayersIds) {
        this(targetPlayers, actionType, requestData, targetPlayersIds, null);
    }

    public SubmitAction(ERoomTargetPlayers targetPlayers, String actionType, T requestData, int[] targetPlayersIds, String operationId) {
        this.targetPlayers = targetPlayers;
        this.targetPlayersIds = targetPlayersIds;
        this.actionType = actionType;
        this.requestData = requestData;
        this.operationId = OperationIds.resolve(operationId);
    }

    public SubmitAction(ERoomTargetPlayers targetPlayers, String actionType, T requestData) {
        this(targetPlayers, actionType, requestData, null);
    }

    public ERoomTargetPlayers getTargetPlayers() {
        return targetPlayers;
    }

    public void setTargetPlayers(ERoomTargetPlayers targetPlayers) {
        this.targetPlayers = targetPlayers;
    }

    public int[] getTargetPlayersIds() {
        return targetPlayersIds;
    }

    public void setTargetPlayersIds(int[] targetPlayersIds) {
        this.targetPlayersIds = targetPlayersIds;
    }

    public String getActionType() {
        return actionType;
    }

    public void setActionType(String actionType) {
        this.actionType = actionType;
    }

    public T getRequestData() {
        return requestData;
    }

    public void setRequestData(T requestData) {
        this.requestData = requestData;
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
