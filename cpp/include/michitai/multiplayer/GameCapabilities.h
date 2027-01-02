#pragma once

#include <algorithm>
#include <string>
#include <nlohmann/json.hpp>
#include "ApiResponse.h"

namespace michitai {
namespace multiplayer {

/// Optional features explicitly advertised by the authenticated game home.
struct GameCapabilities : public ApiResponse {
    int schema = 0;
    bool analyticsPresent = false;
    int analyticsSchema = 0;
    int maxEvents = 0;
    int maxBatchBytes = 0;
    bool logicPresent = false;
    int logicSchema = 0;
    bool logicAvailable = false;
    int logicContract = 0;
    std::string logicAccessMode = "direct";

    static GameCapabilities fromJson(const nlohmann::json& j);
    bool analyticsEnabled() const;
    bool logicEnabled() const;
    int effectiveMaxEvents() const;
    int effectiveMaxBatchBytes() const;
};

} // namespace multiplayer
} // namespace michitai
