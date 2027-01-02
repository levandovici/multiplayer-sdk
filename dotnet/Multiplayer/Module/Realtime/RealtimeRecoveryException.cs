using System;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Classified realtime recovery failure. Terminal failures must not be
    /// retried; transient failures consume the bounded recovery budget.
    /// </summary>
    public sealed class RealtimeRecoveryException : Exception
    {
        /// <summary>Machine-readable failure code, or empty for a transport failure.</summary>
        public string Code { get; }

        /// <summary>HTTP status observed for a failed resume exchange, or zero for transport/malformed evidence.</summary>
        public int HttpStatus { get; }

        /// <summary>Server-requested retry delay in seconds, or zero when absent.</summary>
        public double RetryAfter { get; }

        /// <summary>True when retrying cannot succeed with these credentials or room state.</summary>
        public bool Terminal { get; }

        public RealtimeRecoveryException(string message, string code = "", int httpStatus = 0,
            double retryAfter = 0, bool terminal = false, Exception? innerException = null)
            : base(message, innerException)
        {
            Code = code;
            HttpStatus = httpStatus;
            RetryAfter = retryAfter;
            Terminal = terminal;
        }
    }
}
