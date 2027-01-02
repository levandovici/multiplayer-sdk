using System;
using UnityEngine;



namespace Michitai.Multiplayer.Core.Rooms
{
    internal static class Endpoints
    {
        public const string GameRoomCreate = "core/game_room.php/create";
        public const string GameRoomList = "core/game_room.php/list";
        public const string GameRoomJoin = "core/game_room.php/{0}/join";
        public const string GameRoomLeave = "core/game_room.php/leave";
        public const string GameRoomPlayers = "core/game_room.php/players";
        public const string GameRoomHeartbeat = "core/game_room.php/heartbeat";
        public const string GameRoomCurrent = "core/game_room.php/current";
        public const string GameRoomStop = "core/game_room.php/stop";
        public const string GameRoomKick = "core/game_room.php/kick";
        public const string GameRoomPassword = "core/game_room.php/password";
        public const string GameRoomStateCheckpoint = "core/game_room.php/state/checkpoint";
    }
}