using System;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Restore provenance passed to a game-state restore callback. The
    /// sequence/hash identify the durable checkpoint; migration evidence is
    /// transport evidence and never implies replay of in-flight messages.
    /// </summary>
    public sealed class GameStateRestoreContext
    {
        public bool HasCheckpoint { get; internal set; }
        public long StateSeq { get; internal set; }
        public string StateHash { get; internal set; }
        public int AuthorPlayerId { get; internal set; }
        public bool AutomaticRecovery { get; internal set; }
        public int RecoveryAttempt { get; internal set; }
        public bool OwnershipMigrated { get; internal set; }
        public int? PlacementEpochBefore { get; internal set; }
        public int? PlacementEpochAfter { get; internal set; }
    }
}
