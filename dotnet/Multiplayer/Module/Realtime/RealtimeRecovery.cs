using System;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Opt-in bounded realtime transport recovery configuration.
    ///
    /// Provide either the built-in scoped module/realtime.php/resume exchange
    /// (client, player token and resume token) or a custom callback receiving
    /// RealtimeRecoveryContext. The first attempt is immediate; later attempts
    /// use exponential backoff bounded by MaxDelayMs. Credential, conflict and
    /// malformed-response failures are terminal, while transport and temporary
    /// handoff failures consume the retry budget.
    /// </summary>
    public sealed class RealtimeRecovery
    {
        public const int DefaultMaxAttempts = 5;
        public const int DefaultBaseDelayMs = 500;
        public const int DefaultMaxDelayMs = 5000;

        private readonly Client? _client;
        private readonly Func<RealtimeRecoveryContext, CancellationToken, Task<TokenResponse>>? _resumeCallback;

        /// <summary>Player token used by the built-in scoped resume exchange.</summary>
        public string? PlayerToken { get; }

        /// <summary>Current scoped realtime resume credential. Successful same-secret resume responses refresh it when supplied.</summary>
        public string? ResumeToken { get; private set; }

        /// <summary>Maximum combined resume/connect attempts.</summary>
        public int MaxAttempts { get; }

        /// <summary>Base exponential backoff in milliseconds.</summary>
        public int BaseDelayMs { get; }

        /// <summary>Maximum per-attempt backoff in milliseconds.</summary>
        public int MaxDelayMs { get; }

        /// <summary>Whether to try one UDP rebind after the replacement session is ready.</summary>
        public bool RebindUdp { get; }

        /// <summary>Create recovery backed by the built-in scoped module/realtime.php/resume exchange.</summary>
        public RealtimeRecovery(Client client, string playerToken, string resumeToken,
            int maxAttempts = DefaultMaxAttempts, int baseDelayMs = DefaultBaseDelayMs,
            int maxDelayMs = DefaultMaxDelayMs, bool rebindUdp = true)
            : this(maxAttempts, baseDelayMs, maxDelayMs, rebindUdp)
        {
            _client = client ?? throw new ArgumentNullException(nameof(client));
            if (string.IsNullOrWhiteSpace(playerToken)) throw new ArgumentException("Player token is required", nameof(playerToken));
            if (string.IsNullOrWhiteSpace(resumeToken)) throw new ArgumentException("Resume token is required", nameof(resumeToken));
            PlayerToken = playerToken;
            ResumeToken = resumeToken;
        }

        /// <summary>Create recovery backed by an application-supplied resume callback.</summary>
        public RealtimeRecovery(Func<RealtimeRecoveryContext, CancellationToken, Task<TokenResponse>> resumeCallback,
            int maxAttempts = DefaultMaxAttempts, int baseDelayMs = DefaultBaseDelayMs,
            int maxDelayMs = DefaultMaxDelayMs, bool rebindUdp = true)
            : this(maxAttempts, baseDelayMs, maxDelayMs, rebindUdp)
        {
            _resumeCallback = resumeCallback ?? throw new ArgumentNullException(nameof(resumeCallback));
        }

        private RealtimeRecovery(int maxAttempts, int baseDelayMs, int maxDelayMs, bool rebindUdp)
        {
            if (maxAttempts < 1 || maxAttempts > 20) throw new ArgumentOutOfRangeException(nameof(maxAttempts), "Max attempts must be from 1 through 20");
            if (baseDelayMs < 0 || baseDelayMs > 10000) throw new ArgumentOutOfRangeException(nameof(baseDelayMs), "Base delay must be from 0 through 10000 milliseconds");
            if (maxDelayMs < 0 || maxDelayMs > 60000) throw new ArgumentOutOfRangeException(nameof(maxDelayMs), "Maximum delay must be from 0 through 60000 milliseconds");
            if (maxDelayMs < baseDelayMs) throw new ArgumentOutOfRangeException(nameof(maxDelayMs), "Maximum delay must be at least the base delay");
            MaxAttempts = maxAttempts;
            BaseDelayMs = baseDelayMs;
            MaxDelayMs = maxDelayMs;
            RebindUdp = rebindUdp;
        }

        internal async Task<TokenResponse> ResumeAsync(RealtimeRecoveryContext context, CancellationToken cancellationToken)
        {
            if (_resumeCallback != null)
            {
                return await _resumeCallback(context, cancellationToken).ConfigureAwait(false);
            }
            return await Realtime.ResumeAsync(_client!, PlayerToken!, ResumeToken!, cancellationToken).ConfigureAwait(false);
        }

        internal void Adopt(TokenResponse response)
        {
            if (!string.IsNullOrEmpty(response.resume_token))
            {
                ResumeToken = response.resume_token;
            }
        }
    }
}
