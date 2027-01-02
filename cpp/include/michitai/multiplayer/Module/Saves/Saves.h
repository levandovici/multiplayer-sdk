#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <nlohmann/json.hpp>
#include "../../Client.h"

namespace michitai {
namespace multiplayer {
namespace saves {
namespace detail {

inline std::size_t skipWhitespace(const std::string& text, std::size_t pos) {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n')) ++pos;
    return pos;
}

inline bool consumeJsonString(const std::string& text, std::size_t& pos) {
    if (pos >= text.size() || text[pos] != '"') return false;
    ++pos;
    bool escaped = false;
    while (pos < text.size()) {
        const char c = text[pos++];
        if (escaped) {
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '"') {
            return true;
        }
    }
    return false;
}

inline bool consumeCompositeJson(const std::string& text, std::size_t& pos) {
    if (pos >= text.size() || (text[pos] != '{' && text[pos] != '[')) return false;
    int depth = 0;
    while (pos < text.size()) {
        const char c = text[pos];
        if (c == '"') {
            if (!consumeJsonString(text, pos)) return false;
            continue;
        }
        ++pos;
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') {
            --depth;
            if (depth == 0) return true;
            if (depth < 0) return false;
        }
    }
    return false;
}

inline bool consumeJsonValue(const std::string& text, std::size_t& pos) {
    pos = skipWhitespace(text, pos);
    if (pos >= text.size()) return false;
    if (text[pos] == '"') return consumeJsonString(text, pos);
    if (text[pos] == '{' || text[pos] == '[') return consumeCompositeJson(text, pos);
    const std::size_t start = pos;
    while (pos < text.size() && text[pos] != ',' && text[pos] != '}' && text[pos] != ']' &&
           text[pos] != ' ' && text[pos] != '\t' && text[pos] != '\r' && text[pos] != '\n') {
        ++pos;
    }
    return pos > start;
}

/// Extracts one top-level JSON value without reserializing it. This keeps
/// oversized integers and object member ordering byte-for-byte observable.
inline std::optional<std::string> extractTopLevelValue(const std::string& text, const std::string& wantedKey) {
    std::size_t pos = skipWhitespace(text, 0);
    if (pos >= text.size() || text[pos] != '{') return std::nullopt;
    ++pos;
    const std::string wantedToken = "\"" + wantedKey + "\"";
    while (true) {
        pos = skipWhitespace(text, pos);
        if (pos >= text.size() || text[pos] == '}') return std::nullopt;
        if (text[pos] != '"') return std::nullopt;
        const std::size_t keyStart = pos;
        if (!consumeJsonString(text, pos)) return std::nullopt;
        const bool matched = text.substr(keyStart, pos - keyStart) == wantedToken;
        pos = skipWhitespace(text, pos);
        if (pos >= text.size() || text[pos] != ':') return std::nullopt;
        ++pos;
        pos = skipWhitespace(text, pos);
        const std::size_t valueStart = pos;
        if (!consumeJsonValue(text, pos)) return std::nullopt;
        if (matched) return text.substr(valueStart, pos - valueStart);
        pos = skipWhitespace(text, pos);
        if (pos < text.size() && text[pos] == ',') {
            ++pos;
            continue;
        }
        return std::nullopt;
    }
}

} // namespace detail

/// One conditional player-save read or write result. PayloadJson is sliced
/// from the exact response bytes rather than reserialized.
struct PlayerSaveResponse : public ApiResponse {
    int version = 0;
    std::string payloadJson;
    std::string code;
    std::string requestId;
    std::string rawJson;

    static PlayerSaveResponse fromJson(const nlohmann::json& j) {
        PlayerSaveResponse response;
        response.success = j.value("success", false);
        response.error = j.value("error", "");
        response.version = j.value("version", 0);
        response.code = j.value("code", "");
        response.requestId = j.value("request_id", "");
        return response;
    }

    /// Transport hook invoked by Client when a response exposes exact text.
    void setRawJson(const std::string& raw) {
        rawJson = raw;
        payloadJson = detail::extractTopLevelValue(raw, "payload").value_or("");
    }

    /// True when HTTP 412 rejected the create/update precondition.
    bool isVersionConflict() const {
        return httpStatus == 412 || error == "save_version_conflict" || code == "save_version_conflict";
    }
};

/// Conditional per-player cloud-save helpers. Writes are deliberately split
/// into create and update so one device cannot overwrite another silently.
class Saves {
public:
    /// Read one slot. An absent save is HTTP 404.
    static PlayerSaveResponse get(Client& client, const std::string& playerToken, int slot) {
        return client.get<PlayerSaveResponse>(client.url(endpoint(slot)), playerToken);
    }

    /// Create a slot only while it is absent (If-None-Match: *), preserving exact JSON bytes.
    static PlayerSaveResponse create(Client& client, const std::string& playerToken, int slot, const std::string& payloadJson) {
        return writeRaw(client, playerToken, slot, validateDocument(payloadJson), {{"If-None-Match", "*"}});
    }

    static PlayerSaveResponse create(Client& client, const std::string& playerToken, int slot, const char* payloadJson) {
        if (payloadJson == nullptr) throw std::invalid_argument("save payload must be one valid JSON object");
        return create(client, playerToken, slot, std::string(payloadJson));
    }

    /// Create a slot from a JSON object. Use the string overload when exact
    /// large-integer representation must be preserved end to end.
    static PlayerSaveResponse create(Client& client, const std::string& playerToken, int slot, const nlohmann::json& payload) {
        validateDocument(payload);
        return writeRaw(client, playerToken, slot, payload.dump(), {{"If-None-Match", "*"}});
    }

    /// Replace a slot only when the complete quoted ETag is still current.
    static PlayerSaveResponse update(Client& client, const std::string& playerToken, int slot,
                                     const std::string& payloadJson, const std::string& etag) {
        return writeRaw(client, playerToken, slot, validateDocument(payloadJson), {{"If-Match", validateEtag(etag)}});
    }

    static PlayerSaveResponse update(Client& client, const std::string& playerToken, int slot,
                                     const char* payloadJson, const std::string& etag) {
        if (payloadJson == nullptr) throw std::invalid_argument("save payload must be one valid JSON object");
        return update(client, playerToken, slot, std::string(payloadJson), etag);
    }

    /// Replace a slot from a JSON object. HTTP 412 sets isVersionConflict;
    /// read and reconcile before retrying.
    static PlayerSaveResponse update(Client& client, const std::string& playerToken, int slot,
                                     const nlohmann::json& payload, const std::string& etag) {
        validateDocument(payload);
        return writeRaw(client, playerToken, slot, payload.dump(), {{"If-Match", validateEtag(etag)}});
    }

private:
    static std::string endpoint(int slot) {
        validateSlot(slot);
        return "/api/module/saves/" + std::to_string(slot);
    }

    static void validateSlot(int slot) {
        if (slot < 0 || slot > 7) throw std::invalid_argument("save slot must be an integer from 0 through 7");
    }

    static const std::string& validateDocument(const std::string& payloadJson) {
        nlohmann::json parsed;
        try {
            parsed = nlohmann::json::parse(payloadJson);
        } catch (const nlohmann::json::exception&) {
            throw std::invalid_argument("save payload must be one valid JSON object");
        }
        validateDocument(parsed);
        return payloadJson;
    }

    static void validateDocument(const nlohmann::json& payload) {
        if (!payload.is_object()) throw std::invalid_argument("save payload must be one valid JSON object");
    }

    static const std::string& validateEtag(const std::string& etag) {
        if (etag.size() < 2 || etag.front() != '"' || etag.back() != '"') {
            throw std::invalid_argument("update requires the complete quoted ETag returned by the server");
        }
        return etag;
    }

    static PlayerSaveResponse writeRaw(Client& client, const std::string& playerToken, int slot,
                                       const std::string& payloadJson,
                                       const std::map<std::string, std::string>& precondition) {
        return client.putRaw<PlayerSaveResponse>(client.url(endpoint(slot)), payloadJson, playerToken, false, precondition);
    }
};

} // namespace saves
} // namespace multiplayer
} // namespace michitai
