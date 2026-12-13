using System;
using UnityEngine;



namespace Michitai.Multiplayer.Rooms
{
    internal static class Endpoints
    {
        public const string GameRoomCreate = "game_room.php/create";
        public const string GameRoomList = "game_room.php/list";
        public const string GameRoomJoin = "game_room.php/{0}/join";
        public const string GameRoomLeave = "game_room.php/leave";
        public const string GameRoomPlayers = "game_room.php/players";
        public const string GameRoomHeartbeat = "game_room.php/heartbeat";
        public const string GameRoomCurrent = "game_room.php/current";
        public const string GameRoomStop = "game_room.php/stop";
        public const string GameRoomKick = "game_room.php/kick";
        public const string GameRoomPassword = "game_room.php/password";
        public const string GameRoomStateCheckpoint = "game_room.php/state/checkpoint";
    }
}