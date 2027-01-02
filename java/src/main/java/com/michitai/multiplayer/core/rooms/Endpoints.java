package com.michitai.multiplayer.core.rooms;

/**
 * Internal class containing API endpoint constants for room-related operations.
 */
public class Endpoints {
    public static final String GAME_ROOM_CREATE = "core/game_room.php/create";
    public static final String GAME_ROOM_LIST = "core/game_room.php/list";
    public static final String GAME_ROOM_JOIN = "core/game_room.php/%s/join";
    public static final String GAME_ROOM_LEAVE = "core/game_room.php/leave";
    public static final String GAME_ROOM_PLAYERS = "core/game_room.php/players";
    public static final String GAME_ROOM_HEARTBEAT = "core/game_room.php/heartbeat";
    public static final String GAME_ROOM_CURRENT = "core/game_room.php/current";
    public static final String GAME_ROOM_STOP = "core/game_room.php/stop";
    public static final String GAME_ROOM_KICK = "core/game_room.php/kick";
    public static final String GAME_ROOM_PASSWORD = "core/game_room.php/password";
}
