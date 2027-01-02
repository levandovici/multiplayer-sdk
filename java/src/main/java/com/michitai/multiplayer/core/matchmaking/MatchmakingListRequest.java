package com.michitai.multiplayer.core.matchmaking;

import com.fasterxml.jackson.annotation.JsonProperty;

/**
 * Request for listing available matchmaking lobbies.
 */
public class MatchmakingListRequest {
    @JsonProperty("search")
    private String search;

    @JsonProperty("limit")
    private Integer limit;

    public MatchmakingListRequest(String search, Integer limit) {
        this.search = search;
        this.limit = limit;
    }

    public String getSearch() {
        return search;
    }

    public void setSearch(String search) {
        this.search = search;
    }

    public Integer getLimit() {
        return limit;
    }

    public void setLimit(Integer limit) {
        this.limit = limit;
    }
}
