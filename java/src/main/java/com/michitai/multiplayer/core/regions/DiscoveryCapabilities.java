package com.michitai.multiplayer.core.regions;

import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/** Internal bounded declarative capability normalization. */
final class DiscoveryCapabilities {
    private DiscoveryCapabilities() {
    }

    static List<String> normalize(List<String> capabilities) {
        List<String> source = capabilities != null ? capabilities : List.of("discovery_v2", "route_refresh");
        Set<String> seen = new LinkedHashSet<>();
        int examined = 0;
        for (String raw : source) {
            if (examined++ >= 16) {
                break;
            }
            if (raw == null) {
                continue;
            }
            String capability = raw.trim().toLowerCase(Locale.ROOT);
            if (!capability.matches("[a-z0-9_]{1,40}")) {
                continue;
            }
            seen.add(capability);
        }
        return new ArrayList<>(seen);
    }
}
