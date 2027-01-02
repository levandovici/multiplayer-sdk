package com.michitai.multiplayer.core.rooms.actions;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for completing an action with a response.
 */
public class ActionCompleteRequest {
    @JsonProperty("status")
    private String status;

    @JsonProperty("response_data")
    private String responseData;
    @JsonProperty("operation_id")
    private String operationId;

    public ActionCompleteRequest(String status, String responseData) {
        this(status, responseData, null);
    }

    public ActionCompleteRequest(String status, String responseData, String operationId) {
        this.status = status;
        this.responseData = responseData;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getStatus() {
        return status;
    }

    public void setStatus(String status) {
        this.status = status;
    }

    public String getResponseData() {
        return responseData;
    }

    public void setResponseData(String responseData) {
        this.responseData = responseData;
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
