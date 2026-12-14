using System;
using System.Collections.Generic;
using System.Net.Http;

namespace Michitai.Multiplayer
{
    /// <summary>
    /// Best-effort local mirror of token-budget response headers. The server
    /// remains authoritative; use this for live UI/telemetry only.
    /// </summary>
    public sealed class TokenBudget
    {
        public long? Remaining { get; set; }
        public long? Reset { get; set; }
        public long? PlayerDailyRemaining { get; set; }
        public long? PlayerMonthlyRemaining { get; set; }
        public long? PlayerReset { get; set; }

        public TokenBudget Clone() => new()
        {
            Remaining = Remaining,
            Reset = Reset,
            PlayerDailyRemaining = PlayerDailyRemaining,
            PlayerMonthlyRemaining = PlayerMonthlyRemaining,
            PlayerReset = PlayerReset,
        };

        private static long? ParseHeader(HttpResponseMessage response, string name)
        {
            if (!response.Headers.TryGetValues(name, out IEnumerable<string>? values)) return null;
            foreach (string value in values)
            {
                if (long.TryParse(value, out long parsed)) return parsed;
            }
            return null;
        }

        public static TokenBudget FromHeaders(HttpResponseMessage response)
        {
            var budget = new TokenBudget();
            budget.UpdateFromHeaders(response);
            return budget;
        }

        public TokenBudget UpdateFromHeaders(HttpResponseMessage response)
        {
            long? remaining = ParseHeader(response, "X-Token-Remaining");
            long? reset = ParseHeader(response, "X-Token-Reset");
            long? daily = ParseHeader(response, "X-Player-Token-Daily-Remaining");
            long? monthly = ParseHeader(response, "X-Player-Token-Monthly-Remaining");
            long? playerReset = ParseHeader(response, "X-Player-Token-Reset");
            if (remaining.HasValue) Remaining = remaining;
            if (reset.HasValue) Reset = reset;
            if (daily.HasValue) PlayerDailyRemaining = daily;
            if (monthly.HasValue) PlayerMonthlyRemaining = monthly;
            if (playerReset.HasValue) PlayerReset = playerReset;
            return this;
        }

        /// Optimistically record local cost; the next server response overwrites it.
        public TokenBudget Record(long cost = 1)
        {
            long amount = Math.Max(0, cost);
            if (Remaining.HasValue) Remaining = Math.Max(0, Remaining.Value - amount);
            if (PlayerDailyRemaining.HasValue) PlayerDailyRemaining = Math.Max(0, PlayerDailyRemaining.Value - amount);
            if (PlayerMonthlyRemaining.HasValue) PlayerMonthlyRemaining = Math.Max(0, PlayerMonthlyRemaining.Value - amount);
            return this;
        }
    }
}
