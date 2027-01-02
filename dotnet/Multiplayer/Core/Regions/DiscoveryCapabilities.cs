#nullable enable

using System;
using System.Collections.Generic;
using System.Linq;

namespace Michitai.Multiplayer.Core.Regions
{
    /// <summary>Internal bounded declarative capability normalization.</summary>
    internal static class DiscoveryCapabilities
    {
        public static List<string> Normalize(IEnumerable<string>? capabilities)
        {
            var source = capabilities ?? new[] { "discovery_v2", "route_refresh" };
            var normalized = new List<string>();
            var seen = new HashSet<string>(StringComparer.Ordinal);
            var examined = 0;
            foreach (var raw in source)
            {
                if (examined++ >= 16) break;
                if (string.IsNullOrWhiteSpace(raw)) continue;
                var capability = raw.Trim().ToLowerInvariant();
                if (capability.Length > 40 || !capability.All(IsValidCapabilityChar) || !seen.Add(capability)) continue;
                normalized.Add(capability);
            }
            return normalized;
        }

        private static bool IsValidCapabilityChar(char ch)
            => (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
    }
}
