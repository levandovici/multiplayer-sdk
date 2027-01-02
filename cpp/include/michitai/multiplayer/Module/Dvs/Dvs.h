#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "../../Client.h"

namespace michitai {
namespace multiplayer {
namespace module {
namespace dvs {

/// Raw JSON helpers for the DVS coordinator and manifest administration endpoints.
inline Client::JsonResponse send(Client& client, const nlohmann::json& body, const std::string& playerToken = "") {
    return client.post<Client::JsonResponse>(client.url("/api/module/dvs"), body, playerToken);
}

/// Publisher tools only (requires private API token).
inline Client::JsonResponse manageManifest(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/dvs/manifest"), body, "", true);
}

} // namespace dvs
} // namespace module
} // namespace multiplayer
} // namespace michitai
