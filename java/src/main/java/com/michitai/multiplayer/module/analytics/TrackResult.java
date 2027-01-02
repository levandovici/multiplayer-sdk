package com.michitai.multiplayer.module.analytics;

import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.TokenBudget;

public enum TrackResult {
    DISABLED, PAUSED, INVALID_EVENT, INVALID_SESSION, INVALID_TIME, FULL, TOO_LARGE, QUEUED
}
