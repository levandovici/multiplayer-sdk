package com.michitai.multiplayer.core.rooms.actions;

/**
 * Internal class containing API endpoint constants for room actions operations.
 */
public class Endpoints {
    public static final String GAME_ROOM_ACTIONS = "core/game_room.php/actions";
    public static final String GAME_ROOM_ACTIONS_POLL = "core/game_room.php/actions/poll";
    public static final String GAME_ROOM_ACTIONS_PENDING = "core/game_room.php/actions/pending";
    public static final String GAME_ROOM_ACTION_COMPLETE = "core/game_room.php/actions/%s/complete";
}
