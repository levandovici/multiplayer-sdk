#pragma once

#include <optional>
#include <random>
#include <string>

namespace michitai {
namespace multiplayer {

/// Operation IDs — scoped exactly-once mutation keys.
///
/// Receipted mutations (registration, room create/join, matchmaking lifecycle,
/// join requests, room actions/updates, realtime session claims) carry an
/// operation_id the server binds to the canonical request contents. Retrying
/// the same logical operation with the same ID replays the committed outcome
/// instead of duplicating the mutation.
///
/// The SDK generates a fresh random ID per call. To retry a logical operation
/// across separate calls (after a timeout, process restart or user retry),
/// pass your own stable operationId — reuse means replay, a new ID means a
/// new logical operation.
///
/// Server rules: 8-64 chars from [A-Za-z0-9_-] for player-scoped operations,
/// 32-64 for registration. Generated IDs are 48 chars, valid for both. Treat
/// registration operation IDs as replay capabilities: keep them out of logs.
class OperationIds {
public:
    /// Length of generated operation IDs (48 chars — valid for both
    /// player-scoped operations and registration).
    static constexpr size_t OPERATION_ID_LENGTH = 48;

    /// Generates a random operation ID (48 chars, [A-Za-z0-9_-]) using the
    /// platform cryptographic random device.
    static std::string generate() {
        static constexpr char ALPHABET[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        static constexpr size_t ALPHABET_SIZE = 64;

        std::random_device rd;
        std::string result;
        result.reserve(OPERATION_ID_LENGTH);
        // 256 is a multiple of 64, so byte % 64 is uniform over the alphabet.
        for (size_t i = 0; i < OPERATION_ID_LENGTH; i += 4) {
            const unsigned int chunk = rd();
            for (size_t k = 0; k < 4 && i + k < OPERATION_ID_LENGTH; ++k) {
                const unsigned char byte = static_cast<unsigned char>((chunk >> (k * 8)) & 0xFF);
                result += ALPHABET[byte % ALPHABET_SIZE];
            }
        }
        return result;
    }

    /// Resolves the operation ID for a mutation call: explicit value or a fresh one.
    static std::string resolve(const std::optional<std::string>& operationId) {
        return operationId.has_value() ? operationId.value() : generate();
    }
};

} // namespace multiplayer
} // namespace michitai
