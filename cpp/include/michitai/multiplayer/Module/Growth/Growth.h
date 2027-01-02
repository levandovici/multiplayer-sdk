#pragma once

#include <nlohmann/json.hpp>
#include "../../Client.h"

namespace michitai {
namespace multiplayer {
namespace module {
namespace growth {

/// Publisher tools only (requires private API token).
inline Client::JsonResponse createProgram(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/growth/programs"), body, "", true);
}

inline Client::JsonResponse listPrograms(Client& client, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("/api/module/growth/programs/list"), body, "", true);
}

} // namespace growth
} // namespace module
} // namespace multiplayer
} // namespace michitai
