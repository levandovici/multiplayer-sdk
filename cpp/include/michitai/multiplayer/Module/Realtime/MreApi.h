#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "../../Client.h"

namespace michitai {
namespace multiplayer {
namespace module {
namespace realtime {

/// Raw JSON helpers for MRE room admission and connect tickets.
inline Client::JsonResponse createMreRoom(Client& client, const std::string& playerToken, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("module/net.php/create"), body, playerToken);
}

inline Client::JsonResponse joinMreRoom(Client& client, const std::string& playerToken, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("module/net.php/join"), body, playerToken);
}

inline Client::JsonResponse issueMreConnectTicket(Client& client, const std::string& playerToken, const nlohmann::json& body) {
    return client.post<Client::JsonResponse>(client.url("module/net.php/ticket"), body, playerToken);
}

} // namespace realtime
} // namespace module
} // namespace multiplayer
} // namespace michitai
