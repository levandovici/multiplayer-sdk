namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Migration evidence for a completed bounded realtime recovery.
    /// An incremented ownership epoch proves the room migrated to another
    /// worker while in-flight traffic in the close/migration window was
    /// dropped; applications must resynchronize authoritative game state
    /// after every recovery regardless, because even a same-owner close
    /// loses in-flight messages.
    /// </summary>
    public sealed class RealtimeRecoveryMigration
    {
        /// <summary>Ownership epoch of the session that dropped, or null for legacy unplaced rooms.</summary>
        public int? EpochBefore { get; }

        /// <summary>Ownership epoch of the replacement session, or null for legacy unplaced rooms.</summary>
        public int? EpochAfter { get; }

        /// <summary>True when the ownership epoch changed across recovery.</summary>
        public bool Migrated { get; }

        public RealtimeRecoveryMigration(int? epochBefore, int? epochAfter, bool migrated)
        {
            EpochBefore = epochBefore;
            EpochAfter = epochAfter;
            Migrated = migrated;
        }
    }
}
