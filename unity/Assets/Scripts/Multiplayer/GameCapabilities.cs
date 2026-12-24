using System;

namespace Michitai.Multiplayer
{
    /// <summary>Optional features explicitly advertised by the authenticated game home.</summary>
    [Serializable]
    public sealed class GameCapabilities : ApiResponse
    {
        [Serializable] public sealed class Limits { public int max_events, max_batch_bytes; }
        [Serializable] public sealed class Feature { public int schema; public Limits limits; }
        [Serializable] public sealed class Features { public Feature analytics_batch; public MreFeature mre; }
        [Serializable] public sealed class MreFeature { public int schema; public int[] protocols; public string[] modes, regions; }

        public bool SupportsPrivateMre(string region)
        {
            var m = features?.mre;
            return success && HttpStatusCode == 200 && schema == 1 && m?.schema == 1
                && !string.IsNullOrWhiteSpace(region) && m.protocols != null && Array.IndexOf(m.protocols, 1) >= 0
                && m.modes != null && Array.IndexOf(m.modes, "private") >= 0
                && m.regions != null && Array.IndexOf(m.regions, region) >= 0;
        }

        public int schema;
        public Features features;

        public bool AnalyticsEnabled => success && HttpStatusCode == 200 && schema == 1
            && features?.analytics_batch?.schema == 1 && features.analytics_batch.limits != null
            && features.analytics_batch.limits.max_events > 0 && features.analytics_batch.limits.max_batch_bytes > 0;
        public int MaxEvents => AnalyticsEnabled ? Math.Min(25, features.analytics_batch.limits.max_events) : 0;
        public int MaxBatchBytes => AnalyticsEnabled ? Math.Min(65536, features.analytics_batch.limits.max_batch_bytes) : 0;
    }
}
