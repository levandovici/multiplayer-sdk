package com.michitai.multiplayer.core.matchmaking;

/**
 * Internal class containing API endpoint constants for matchmaking-related operations.
 */
public class Endpoints {
    public static final String MATCHMAKING_LIST = "core/matchmaking.php/list";
    public static final String MATCHMAKING_CREATE = "core/matchmaking.php/create";
    public static final String MATCHMAKING_CURRENT = "core/matchmaking.php/current";
    public static final String MATCHMAKING_JOIN = "core/matchmaking.php/%s/join";
    public static final String MATCHMAKING_LEAVE = "core/matchmaking.php/leave";
    public static final String MATCHMAKING_PLAYERS = "core/matchmaking.php/players";
    public static final String MATCHMAKING_HEARTBEAT = "core/matchmaking.php/heartbeat";
    public static final String MATCHMAKING_REMOVE = "core/matchmaking.php/remove";
    public static final String MATCHMAKING_START = "core/matchmaking.php/start";
    public static final String MATCHMAKING_STOP = "core/matchmaking.php/stop";
    public static final String MATCHMAKING_KICK = "core/matchmaking.php/kick";
    public static final String MATCHMAKING_PASSWORD = "core/matchmaking.php/password";
}
