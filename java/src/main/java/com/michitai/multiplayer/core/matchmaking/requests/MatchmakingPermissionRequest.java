package com.michitai.multiplayer.core.matchmaking.requests;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for responding to a matchmaking join request with approve/reject action.
 */
public class MatchmakingPermissionRequest {
    @JsonProperty("action")
    private String action;
    @JsonProperty("operation_id")
    private String operationId;

    public MatchmakingPermissionRequest(String action) {
        this(action, null);
    }

    public MatchmakingPermissionRequest(String action, String operationId) {
        this.action = action;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getAction() {
        return action;
    }

    public void setAction(String action) {
        this.action = action;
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
