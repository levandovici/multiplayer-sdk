using System;

namespace Michitai.Multiplayer
{
    /// <summary>Optional features explicitly advertised by the authenticated game home.</summary>
    [Serializable]
    public sealed class GameCapabilities : ApiResponse
    {
        [Serializable] public sealed class Limits { public int max_events, max_batch_bytes; }
        [Serializable] public sealed class Feature { public int schema; public Limits limits; }
        [Serializable] public sealed class Features { public Feature analytics_batch; }

        public int schema;
        public Features features;

        public bool AnalyticsEnabled => success && HttpStatusCode == 200 && schema == 1
            && features?.analytics_batch?.schema == 1 && features.analytics_batch.limits != null
            && features.analytics_batch.limits.max_events > 0 && features.analytics_batch.limits.max_batch_bytes > 0;
        public int MaxEvents => AnalyticsEnabled ? Math.Min(25, features.analytics_batch.limits.max_events) : 0;
        public int MaxBatchBytes => AnalyticsEnabled ? Math.Min(65536, features.analytics_batch.limits.max_batch_bytes) : 0;
    }
}
