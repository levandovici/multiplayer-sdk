#pragma once

#include "../../Client.h"
#include "../../ApiResponse.h"
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

namespace michitai {
namespace multiplayer {
namespace liveops {

inline std::string environmentOrDefault(const std::string& environment) {
    return environment.empty() ? "production" : environment;
}

inline std::string urlEncode(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

inline void readBase(ApiResponse& response, const nlohmann::json& j) {
    response.success = j.value("success", false);
    response.error = j.value("error", "");
}

/// Published remote-config document, or a cache-served copy.
struct LiveOpsConfigResponse : public ApiResponse {
    std::string environment;
    int revision = 0;
    std::string revisionHash;
    bool isDefault = false;
    std::optional<int> clientRevision;
    bool stale = false;
    nlohmann::json config = nlohmann::json::object();
    bool cacheHit = false;
    bool offlineFallback = false;
    std::string cacheError;

    static LiveOpsConfigResponse fromJson(const nlohmann::json& j) {
        LiveOpsConfigResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.revision = j.value("revision", 0);
        r.revisionHash = j.value("revision_hash", "");
        r.isDefault = j.value("default", false);
        if (j.contains("client_revision") && j["client_revision"].is_number_integer()) r.clientRevision = j["client_revision"].get<int>();
        r.stale = j.value("stale", false);
        if (j.contains("config") && j["config"].is_object()) r.config = j["config"];
        return r;
    }

    nlohmann::json toJson() const {
        nlohmann::json j = {{"success", success}, {"environment", environment}, {"revision", revision},
            {"revision_hash", revisionHash}, {"default", isDefault}, {"stale", stale}, {"config", config}};
        if (!error.empty()) j["error"] = error;
        if (clientRevision) j["client_revision"] = *clientRevision;
        return j;
    }
};

/// Typed schedule state for one LiveOps event.
struct LiveOpsEventState {
    std::string id;
    std::string name;
    std::string startsAt;
    std::string endsAt;
    long long startsMs = 0;
    long long endsMs = 0;
    std::string state;
    nlohmann::json payload = nlohmann::json::object();

    static LiveOpsEventState fromJson(const nlohmann::json& j) {
        LiveOpsEventState e;
        e.id = j.value("id", "");
        e.name = j.value("name", "");
        e.startsAt = j.value("starts_at", "");
        e.endsAt = j.value("ends_at", "");
        e.startsMs = j.value("starts_ms", 0LL);
        e.endsMs = j.value("ends_ms", 0LL);
        e.state = j.value("state", "");
        if (j.contains("payload") && j["payload"].is_object()) e.payload = j["payload"];
        return e;
    }

    nlohmann::json toJson() const {
        return {{"id", id}, {"name", name}, {"starts_at", startsAt}, {"ends_at", endsAt},
            {"starts_ms", startsMs}, {"ends_ms", endsMs}, {"state", state}, {"payload", payload}};
    }
};

/// Scheduled and active LiveOps events, or a cache-served copy.
struct LiveOpsEventsResponse : public ApiResponse {
    std::string environment;
    int revision = 0;
    std::string revisionHash;
    bool isDefault = false;
    std::vector<LiveOpsEventState> events;
    bool cacheHit = false;
    bool offlineFallback = false;
    std::string cacheError;

    static LiveOpsEventsResponse fromJson(const nlohmann::json& j) {
        LiveOpsEventsResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.revision = j.value("revision", 0);
        r.revisionHash = j.value("revision_hash", "");
        r.isDefault = j.value("default", false);
        if (j.contains("events") && j["events"].is_array()) {
            for (const auto& item : j["events"]) r.events.push_back(LiveOpsEventState::fromJson(item));
        }
        return r;
    }

    nlohmann::json toJson() const {
        nlohmann::json j = {{"success", success}, {"environment", environment}, {"revision", revision},
            {"revision_hash", revisionHash}, {"default", isDefault}, {"events", nlohmann::json::array()}};
        if (!error.empty()) j["error"] = error;
        for (const auto& event : events) j["events"].push_back(event.toJson());
        return j;
    }
};

/// Player-visible campaign payload and trigger metadata.
struct PlayerCampaign {
    std::string campaignId;
    std::string name;
    nlohmann::json payload = nlohmann::json::object();
    std::string triggerEvent;
    std::string startsAt;
    std::string endsAt;

    static PlayerCampaign fromJson(const nlohmann::json& j) {
        PlayerCampaign c;
        c.campaignId = j.value("campaign_id", "");
        c.name = j.value("name", "");
        if (j.contains("payload") && j["payload"].is_object()) c.payload = j["payload"];
        c.triggerEvent = j.value("trigger_event", "");
        c.startsAt = j.value("starts_at", "");
        c.endsAt = j.value("ends_at", "");
        return c;
    }
};

struct PlayerCampaignsResponse : public ApiResponse {
    std::string environment;
    std::vector<PlayerCampaign> campaigns;
    bool optedOut = false;

    static PlayerCampaignsResponse fromJson(const nlohmann::json& j) {
        PlayerCampaignsResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.optedOut = j.value("opted_out", false);
        if (j.contains("campaigns") && j["campaigns"].is_array()) {
            for (const auto& item : j["campaigns"]) r.campaigns.push_back(PlayerCampaign::fromJson(item));
        }
        return r;
    }
};

struct CampaignTriggerResponse : public ApiResponse {
    std::string environment;
    std::string campaignId;
    std::string triggerEvent;
    bool recorded = false;
    std::string firstTriggeredAt;

    static CampaignTriggerResponse fromJson(const nlohmann::json& j) {
        CampaignTriggerResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.campaignId = j.value("campaign_id", "");
        r.triggerEvent = j.value("trigger_event", "");
        r.recorded = j.value("recorded", false);
        r.firstTriggeredAt = j.value("first_triggered_at", "");
        return r;
    }
};

struct CampaignOptOutResponse : public ApiResponse {
    bool optedOut = false;

    static CampaignOptOutResponse fromJson(const nlohmann::json& j) {
        CampaignOptOutResponse r;
        readBase(r, j);
        r.optedOut = j.value("opted_out", false);
        return r;
    }
};

struct RewardClaimResponse : public ApiResponse {
    std::string environment;
    std::string rewardId;
    long long periodIndex = 0;
    nlohmann::json items = nlohmann::json::object();
    bool alreadyClaimed = false;
    std::string claimedAt;

    static RewardClaimResponse fromJson(const nlohmann::json& j) {
        RewardClaimResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.rewardId = j.value("reward_id", "");
        r.periodIndex = j.value("period_index", 0LL);
        if (j.contains("items") && j["items"].is_object()) r.items = j["items"];
        r.alreadyClaimed = j.value("already_claimed", false);
        r.claimedAt = j.value("claimed_at", "");
        return r;
    }
};

struct ReferralCodeResponse : public ApiResponse {
    std::string environment;
    std::string programId;
    std::string code;
    std::string createdAt;
    bool minted = false;

    static ReferralCodeResponse fromJson(const nlohmann::json& j) {
        ReferralCodeResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.programId = j.value("program_id", "");
        r.code = j.value("code", "");
        r.createdAt = j.value("created_at", "");
        r.minted = j.value("minted", false);
        return r;
    }
};

struct ReferralClaimResponse : public ApiResponse {
    std::string environment;
    std::string programId;
    std::string state;
    bool qualified = false;
    int inviterPlayerId = 0;
    std::string milestoneAchievement;
    std::string attributedAt;
    std::string qualifiedAt;

    static ReferralClaimResponse fromJson(const nlohmann::json& j) {
        ReferralClaimResponse r;
        readBase(r, j);
        r.environment = j.value("environment", "");
        r.programId = j.value("program_id", "");
        r.state = j.value("state", "");
        r.qualified = j.value("qualified", false);
        r.inviterPlayerId = j.value("inviter_player_id", 0);
        r.milestoneAchievement = j.value("milestone_achievement", "");
        r.attributedAt = j.value("attributed_at", "");
        r.qualifiedAt = j.value("qualified_at", "");
        return r;
    }
};

/// Player-safe LiveOps API helpers. Owner/private-key automation is available
/// in the JavaScript and Python server-side SDKs; shipped game clients should
/// never contain the private key.
class LiveOps {
public:
    /// Raw published config read. etag is sent as If-None-Match.
    static LiveOpsConfigResponse fetchConfig(Client& client, const std::string& environment = "production",
                                             int revision = -1, const std::string& etag = "") {
        std::string query = "&environment=" + urlEncode(environmentOrDefault(environment));
        if (revision >= 0) query += "&revision=" + std::to_string(revision);
        std::map<std::string, std::string> headers;
        if (!etag.empty()) headers["If-None-Match"] = etag;
        return client.get<LiveOpsConfigResponse>(client.url("/api/module/liveops/config", query), "", false, headers);
    }

    /// Raw event schedule read. Event ETags cover schedule state.
    static LiveOpsEventsResponse fetchEvents(Client& client, const std::string& environment = "production",
                                             int revision = -1, const std::string& etag = "") {
        std::string query = "&environment=" + urlEncode(environmentOrDefault(environment));
        if (revision >= 0) query += "&revision=" + std::to_string(revision);
        std::map<std::string, std::string> headers;
        if (!etag.empty()) headers["If-None-Match"] = etag;
        return client.get<LiveOpsEventsResponse>(client.url("/liveops/events", query), "", false, headers);
    }

    /// Fetch eligible active campaigns. Fetching records exposure, so cache the result in game code.
    static PlayerCampaignsResponse playerCampaigns(Client& client, const std::string& playerToken,
                                                   const std::string& environment = "production") {
        return client.get<PlayerCampaignsResponse>(
            client.url("/api/module/liveops/player/campaigns", "&environment=" + urlEncode(environmentOrDefault(environment))), playerToken);
    }

    /// Report a campaign trigger; replays are deduplicated server-side.
    static CampaignTriggerResponse triggerCampaign(Client& client, const std::string& playerToken,
                                                   const std::string& campaignId, const std::string& environment = "production") {
        nlohmann::json body = {{"environment", environmentOrDefault(environment)}, {"campaign_id", campaignId}};
        return client.post<CampaignTriggerResponse>(client.url("/api/module/liveops/player/campaigns/trigger"), body, playerToken);
    }

    /// Set or clear the player's all-campaign opt-out.
    static CampaignOptOutResponse setCampaignOptOut(Client& client, const std::string& playerToken, bool optOut) {
        nlohmann::json body = {{"opt_out", optOut}};
        return client.post<CampaignOptOutResponse>(client.url("/api/module/liveops/player/campaigns/optout"), body, playerToken);
    }

    /// Claim a reward; same-period replay never grants twice.
    static RewardClaimResponse claimReward(Client& client, const std::string& playerToken,
                                           const std::string& rewardId, const std::string& environment = "production") {
        nlohmann::json body = {{"environment", environmentOrDefault(environment)}};
        return client.post<RewardClaimResponse>(client.url("/api/module/liveops/rewards/" + urlEncode(rewardId) + "/claim"), body, playerToken);
    }
};

/// Player-safe growth referral helpers.
class Growth {
public:
    /// Mint or return the player's stable referral code for a program.
    static ReferralCodeResponse mintCode(Client& client, const std::string& playerToken,
                                         const std::string& programId, const std::string& environment = "production") {
        nlohmann::json body = {{"environment", environmentOrDefault(environment)}, {"program_id", programId}};
        return client.post<ReferralCodeResponse>(client.url("/api/module/growth/codes"), body, playerToken);
    }

    /// Record one referral attribution. Replays preserve the original attribution.
    static ReferralClaimResponse claimReferral(Client& client, const std::string& playerToken,
                                               const std::string& code, const std::string& environment = "production") {
        nlohmann::json body = {{"environment", environmentOrDefault(environment)}, {"code", code}};
        return client.post<ReferralClaimResponse>(client.url("/api/module/growth/referrals"), body, playerToken);
    }
};

/// Per-client validator cache for published LiveOps config/event reads.
/// exportCacheJson() is plain JSON suitable for platform persistence and can
/// be restored with importCacheJson() for offline startup.
class LiveOpsCache {
public:
    explicit LiveOpsCache(Client& client) : client_(client) {}

    /// Cache-aware config read with last-good offline fallback.
    LiveOpsConfigResponse getConfig(const std::string& environment = "production", bool useCache = true) {
        return cachedGet<LiveOpsConfigResponse>("config", environmentOrDefault(environment), useCache);
    }

    /// Cache-aware event read with last-good offline fallback.
    LiveOpsEventsResponse getEvents(const std::string& environment = "production", bool useCache = true) {
        return cachedGet<LiveOpsEventsResponse>("events", environmentOrDefault(environment), useCache);
    }

    /// Export the in-memory cache as JSON for platform persistence.
    std::string exportCacheJson() const {
        nlohmann::json snapshot = {{"schema", 1}, {"entries", nlohmann::json::array()}};
        for (const auto& pair : entries_) {
            const Entry& entry = pair.second;
            snapshot["entries"].push_back({{"resource", entry.resource}, {"environment", entry.environment},
                {"response", entry.response}, {"etag", entry.etag}, {"cached_at_ms", entry.cachedAtMs}});
        }
        return snapshot.dump();
    }

    /// Replace the in-memory cache from exportCacheJson(). Returns imported entries.
    int importCacheJson(const std::string& jsonText) {
        nlohmann::json snapshot;
        try {
            snapshot = nlohmann::json::parse(jsonText);
        } catch (const nlohmann::json::exception&) {
            return 0;
        }
        std::map<std::string, Entry> next;
        if (snapshot.contains("entries") && snapshot["entries"].is_array()) {
            for (const auto& item : snapshot["entries"]) {
                const std::string resource = item.value("resource", "");
                if ((resource != "config" && resource != "events") || !item.contains("response") || !item["response"].is_object()) continue;
                if (!item["response"].contains("revision") || !item["response"]["revision"].is_number_integer()) continue;
                Entry entry;
                entry.resource = resource;
                entry.environment = environmentOrDefault(item.value("environment", "production"));
                entry.response = item["response"];
                entry.etag = item.value("etag", "");
                entry.cachedAtMs = item.value("cached_at_ms", 0LL);
                next[key(resource, entry.environment)] = entry;
            }
        }
        entries_ = next;
        return static_cast<int>(next.size());
    }

    /// Invalidate one resource/environment or the whole cache when resource is empty.
    void invalidate(const std::string& resource = "", const std::string& environment = "production") {
        if (resource.empty()) entries_.clear();
        else entries_.erase(key(resource, environmentOrDefault(environment)));
    }

private:
    struct Entry {
        std::string resource;
        std::string environment;
        nlohmann::json response;
        std::string etag;
        long long cachedAtMs = 0;
    };

    Client& client_;
    std::map<std::string, Entry> entries_;

    static std::string key(const std::string& resource, const std::string& environment) {
        return resource + ":" + environment;
    }

    static long long nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    template<typename T>
    void store(const std::string& resource, const std::string& environment, const T& response) {
        Entry entry;
        entry.resource = resource;
        entry.environment = environment;
        entry.response = response.toJson();
        entry.etag = response.etag.value_or("");
        entry.cachedAtMs = nowMs();
        entries_[key(resource, environment)] = entry;
    }

    template<typename T>
    static T restore(const Entry& entry, bool offline, const std::string& error, long httpStatus) {
        T cached = T::fromJson(entry.response);
        cached.success = true;
        cached.cacheHit = true;
        cached.offlineFallback = offline;
        cached.cacheError = error;
        cached.httpStatus = httpStatus;
        if (!entry.etag.empty()) cached.etag = entry.etag;
        return cached;
    }

    template<typename T>
    T cachedGet(const std::string& resource, const std::string& environment, bool useCache) {
        auto it = entries_.find(key(resource, environment));
        const bool hasEntry = useCache && it != entries_.end();
        const int revision = hasEntry && it->second.response.contains("revision")
            ? it->second.response["revision"].get<int>() : -1;
        const std::string etag = hasEntry ? it->second.etag : "";
        T response;
        if constexpr (std::is_same<T, LiveOpsConfigResponse>::value) {
            response = LiveOps::fetchConfig(client_, environment, revision, etag);
        } else {
            response = LiveOps::fetchEvents(client_, environment, revision, etag);
        }

        if (response.httpStatus == 304 && hasEntry) {
            return restore<T>(it->second, false, "", 304);
        }
        if (response.success) {
            store(resource, environment, response);
            return response;
        }
        if (hasEntry) {
            return restore<T>(it->second, true, response.error.empty() ? "LiveOps read failed" : response.error, response.httpStatus);
        }
        return response;
    }
};

// Publisher tools only (requires private API token).
inline Client::JsonResponse createCampaign(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/campaigns"), body, "", true);
}

inline Client::JsonResponse listCampaigns(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/campaigns/list"), body, "", true);
}

inline Client::JsonResponse compareCampaignOutcomes(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/campaigns/outcomes"), body, "", true);
}

inline Client::JsonResponse transitionCampaign(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/campaigns/transition"), body, "", true);
}

inline Client::JsonResponse updateCampaign(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/campaigns/update"), body, "", true);
}

inline Client::JsonResponse createDraft(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/config/draft"), body, "", true);
}

inline Client::JsonResponse previewConfig(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/config/preview"), body, "", true);
}

inline Client::JsonResponse publishConfig(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/config/publish"), body, "", true);
}

inline Client::JsonResponse listRevisions(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/config/revisions"), body, "", true);
}

inline Client::JsonResponse rollbackConfig(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/config/rollback"), body, "", true);
}

inline Client::JsonResponse createReward(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/rewards"), body, "", true);
}

inline Client::JsonResponse listRewards(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/liveops/rewards/list"), body, "", true);
}

} // namespace liveops
} // namespace multiplayer
} // namespace michitai
