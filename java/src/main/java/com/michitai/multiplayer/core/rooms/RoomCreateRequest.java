package com.michitai.multiplayer.core.rooms;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.OperationIds;

/**
 * Request for creating a new game room.
 */
public class RoomCreateRequest {
    @JsonProperty("room_name")
    private String roomName;

    @JsonProperty("password")
    private String password;

    @JsonProperty("max_players")
    private int maxPlayers;

    @JsonProperty("host_switch")
    private boolean hostSwitch;

    @JsonProperty("realtime")
    private boolean realtime;

    @JsonProperty("player_data")
    private String playerData;

    @JsonProperty("rules")
    private String rules;
    @JsonProperty("operation_id")
    private String operationId;

    public RoomCreateRequest(String roomName, String password, int maxPlayers, boolean hostSwitch, boolean realtime, String playerData, String rules) {
        this(roomName, password, maxPlayers, hostSwitch, realtime, playerData, rules, null);
    }

    public RoomCreateRequest(String roomName, String password, int maxPlayers, boolean hostSwitch, boolean realtime, String playerData, String rules, String operationId) {
        this.roomName = roomName;
        this.password = password;
        this.maxPlayers = maxPlayers;
        this.hostSwitch = hostSwitch;
        this.realtime = realtime;
        this.playerData = playerData;
        this.rules = rules;
        this.operationId = OperationIds.resolve(operationId);
    }

    public String getRoomName() {
        return roomName;
    }

    public void setRoomName(String roomName) {
        this.roomName = roomName;
    }

    public String getPassword() {
        return password;
    }

    public void setPassword(String password) {
        this.password = password;
    }

    public int getMaxPlayers() {
        return maxPlayers;
    }

    public void setMaxPlayers(int maxPlayers) {
        this.maxPlayers = maxPlayers;
    }

    public boolean isHostSwitch() {
        return hostSwitch;
    }

    public void setHostSwitch(boolean hostSwitch) {
        this.hostSwitch = hostSwitch;
    }

    public boolean isRealtime() {
        return realtime;
    }

    public void setRealtime(boolean realtime) {
        this.realtime = realtime;
    }

    public String getPlayerData() {
        return playerData;
    }

    public void setPlayerData(String playerData) {
        this.playerData = playerData;
    }

    public String getRules() {
        return rules;
    }

    public void setRules(String rules) {
        this.rules = rules;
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
