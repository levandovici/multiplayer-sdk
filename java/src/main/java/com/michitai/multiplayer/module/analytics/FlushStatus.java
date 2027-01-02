package com.michitai.multiplayer.module.analytics;

import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.TokenBudget;

public enum FlushStatus {
    DISABLED, PAUSED, BUSY, EMPTY, EXPIRED, ACCEPTED, PLAYER_CAP, OWNER_QUOTA, THROTTLED,
    REJECTED, UNAVAILABLE, REFRESH_HOME
}
