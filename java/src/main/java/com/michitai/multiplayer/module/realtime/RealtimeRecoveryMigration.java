package com.michitai.multiplayer.module.realtime;

/**
 * Migration evidence for a completed bounded realtime recovery. An
 * incremented ownership epoch proves the room migrated to another worker
 * while in-flight traffic in the close/migration window was dropped;
 * applications must resynchronize authoritative game state after every
 * recovery regardless, because even a same-owner close loses in-flight
 * messages.
 */
public final class RealtimeRecoveryMigration {
    private final Integer epochBefore;
    private final Integer epochAfter;
    private final boolean migrated;

    public RealtimeRecoveryMigration(Integer epochBefore, Integer epochAfter, boolean migrated) {
        this.epochBefore = epochBefore;
        this.epochAfter = epochAfter;
        this.migrated = migrated;
    }

    /** Ownership epoch of the session that dropped, or null for legacy unplaced rooms. */
    public Integer getEpochBefore() {
        return epochBefore;
    }

    /** Ownership epoch of the replacement session, or null for legacy unplaced rooms. */
    public Integer getEpochAfter() {
        return epochAfter;
    }

    /** True when the ownership epoch changed across recovery. */
    public boolean isMigrated() {
        return migrated;
    }
}
