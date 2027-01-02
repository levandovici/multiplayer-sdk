using System;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>Published remote-config document, or a cache-served copy.</summary>
    [Serializable]
    public class LiveOpsConfigResponse : ApiResponse
    {
        public string environment;
        public int revision;
        public string revision_hash;
        public bool @default;
        public int client_revision;
        public bool stale;
        [NonSerialized] public bool cache_hit;
        [NonSerialized] public bool offline_fallback;
        [NonSerialized] public string cache_error;

        /// <summary>Exact JSON object for the arbitrary game-owned config document.</summary>
        public string ConfigJson => LiveOpsJsonUtil.ExtractValue(raw_json, "config") ?? "{}";
    }

    /// <summary>Typed schedule state for one LiveOps event. Use EventPayloadJson for payload JSON.</summary>
    [Serializable]
    public class LiveOpsEventState
    {
        public string id;
        public string name;
        public string starts_at;
        public string ends_at;
        public long starts_ms;
        public long ends_ms;
        public string state;
    }

    /// <summary>Scheduled and active LiveOps events, or a cache-served copy.</summary>
    [Serializable]
    public class LiveOpsEventsResponse : ApiResponse
    {
        public string environment;
        public int revision;
        public string revision_hash;
        public bool @default;
        public LiveOpsEventState[] events;
        [NonSerialized] public bool cache_hit;
        [NonSerialized] public bool offline_fallback;
        [NonSerialized] public string cache_error;

        public string EventsJson => LiveOpsJsonUtil.ExtractValue(raw_json, "events") ?? "[]";
        public string EventPayloadJson(int index)
        {
            var item = LiveOpsJsonUtil.ExtractArrayElement(EventsJson, index);
            return item == null ? null : LiveOpsJsonUtil.ExtractValue(item, "payload") ?? "{}";
        }
    }

    /// <summary>Player-visible campaign metadata. Use CampaignPayloadJson on the parent response for payload JSON.</summary>
    [Serializable]
    public class PlayerCampaign
    {
        public string campaign_id;
        public string name;
        public string trigger_event;
        public string starts_at;
        public string ends_at;
    }

    [Serializable]
    public class PlayerCampaignsResponse : ApiResponse
    {
        public string environment;
        public PlayerCampaign[] campaigns;
        public bool opted_out;

        public string CampaignPayloadJson(int index)
        {
            var list = LiveOpsJsonUtil.ExtractValue(raw_json, "campaigns");
            var item = LiveOpsJsonUtil.ExtractArrayElement(list, index);
            return item == null ? null : LiveOpsJsonUtil.ExtractValue(item, "payload") ?? "{}";
        }
    }

    [Serializable]
    public class CampaignTriggerResponse : ApiResponse
    {
        public string environment;
        public string campaign_id;
        public string trigger_event;
        public bool recorded;
        public string first_triggered_at;
    }

    [Serializable]
    public class CampaignOptOutResponse : ApiResponse
    {
        public bool opted_out;
    }

    [Serializable]
    public class RewardClaimResponse : ApiResponse
    {
        public string environment;
        public string reward_id;
        public long period_index;
        public bool already_claimed;
        public string claimed_at;

        /// <summary>Exact JSON object for the granted item quantities.</summary>
        public string ItemsJson => LiveOpsJsonUtil.ExtractValue(raw_json, "items") ?? "{}";
    }

    [Serializable]
    public class ReferralCodeResponse : ApiResponse
    {
        public string environment;
        public string program_id;
        public string code;
        public string created_at;
        public bool minted;
    }

    [Serializable]
    public class ReferralClaimResponse : ApiResponse
    {
        public string environment;
        public string program_id;
        public string state;
        public bool qualified;
        public int inviter_player_id;
        public string milestone_achievement;
        public string attributed_at;
        public string qualified_at;
    }
}
