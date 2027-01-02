package com.michitai.multiplayer.core.rooms.updates;

import com.michitai.multiplayer.OperationIds;
import com.michitai.multiplayer.core.rooms.actions.ERoomTargetPlayers;

/**
 * Request parameters for sending updates to players in a room.
 * Allows targeting specific players with typed data.
 *
 * @param <T> The type of update data.
 */
public class UpdatePlayers<T> {
    private ERoomTargetPlayers targetPlayers;
    private int[] targetPlayersIds;
    private String type;
    private T data;
    private String operationId;

    public UpdatePlayers(ERoomTargetPlayers targetPlayers, String type, T data, int[] targetPlayersIds) {
        this(targetPlayers, type, data, targetPlayersIds, null);
    }

    public UpdatePlayers(ERoomTargetPlayers targetPlayers, String type, T data, int[] targetPlayersIds, String operationId) {
        this.targetPlayers = targetPlayers;
        this.targetPlayersIds = targetPlayersIds;
        this.type = type;
        this.data = data;
        this.operationId = OperationIds.resolve(operationId);
    }

    public UpdatePlayers(ERoomTargetPlayers targetPlayers, String type, T data) {
        this(targetPlayers, type, data, null);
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

    public String getType() {
        return type;
    }

    public void setType(String type) {
        this.type = type;
    }

    public T getData() {
        return data;
    }

    public void setData(T data) {
        this.data = data;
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
