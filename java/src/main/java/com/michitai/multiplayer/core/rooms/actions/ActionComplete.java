package com.michitai.multiplayer.core.rooms.actions;

import com.michitai.multiplayer.OperationIds;

/**
 * Request parameters for completing an action with a response.
 *
 * @param <T> The type of response data.
 */
public class ActionComplete<T> {
    private ERoomCompleteActionStatus status;
    private T responseData;
    private String operationId;

    public ActionComplete(ERoomCompleteActionStatus status, T responseData) {
        this(status, responseData, null);
    }

    public ActionComplete(ERoomCompleteActionStatus status, T responseData, String operationId) {
        this.status = status;
        this.responseData = responseData;
        this.operationId = OperationIds.resolve(operationId);
    }

    public ERoomCompleteActionStatus getStatus() {
        return status;
    }

    public void setStatus(ERoomCompleteActionStatus status) {
        this.status = status;
    }

    public T getResponseData() {
        return responseData;
    }

    public void setResponseData(T responseData) {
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
