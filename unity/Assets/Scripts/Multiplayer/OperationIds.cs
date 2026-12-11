using System;
using System.Security.Cryptography;

namespace Michitai.Multiplayer
{
    /// <summary>
    /// Operation IDs — scoped exactly-once mutation keys.
    ///
    /// Receipted mutations (registration, room create/join, matchmaking lifecycle,
    /// join requests, room actions/updates, realtime session claims) carry an
    /// operation_id the server binds to the canonical request contents. Retrying
    /// the same logical operation with the same ID replays the committed outcome
    /// instead of duplicating the mutation.
    ///
    /// The SDK generates a fresh cryptographically random ID per call. To retry a
    /// logical operation across separate calls (after a timeout, process restart
    /// or user retry), pass your own stable operationId — reuse means replay,
    /// a new ID means a new logical operation.
    ///
    /// Server rules: 8-64 chars from [A-Za-z0-9_-] for player-scoped operations,
    /// 32-64 for registration. Generated IDs are 48 chars, valid for both. Treat
    /// registration operation IDs as replay capabilities: keep them out of logs.
    /// </summary>
    public static class OperationIds
    {
        private const string Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

        /// <summary>
        /// Length of generated operation IDs (48 chars — valid for both
        /// player-scoped operations and registration).
        /// </summary>
        public const int OperationIdLength = 48;

        /// <summary>
        /// Generates a cryptographically random operation ID (48 chars, [A-Za-z0-9_-]).
        /// </summary>
        public static string Generate()
        {
            var bytes = new byte[OperationIdLength];
            using (var rng = RandomNumberGenerator.Create())
            {
                rng.GetBytes(bytes);
            }
            var chars = new char[OperationIdLength];
            for (var i = 0; i < chars.Length; i++)
            {
                // 256 is a multiple of 64, so byte % 64 is uniform over the alphabet.
                chars[i] = Alphabet[bytes[i] % 64];
            }
            return new string(chars);
        }

        /// <summary>
        /// Resolves the operation ID for a mutation call: explicit value or a fresh one.
        /// </summary>
        public static string Resolve(string operationId)
            => operationId ?? Generate();
    }
}
