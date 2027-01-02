using System;
using System.Net.Http;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using UnityEngine;

namespace MICHITAI.MNS
{
    // Main thread only. The vault must atomically replace encrypted state or throw.
    public interface IVault
    {
        string Read(string app);
        void Write(string app, string json);
    }

    public sealed class MnsClient : IDisposable
    {
        [Serializable] sealed class State
        {
            public string id, credential, token, syncedToken, device, challenge, pendingToken;
            public bool enabled, deleting, rewards, dirty, confirming;
            public long expires;
        }

#pragma warning disable CS0649
        [Serializable] sealed class Reply
        {
            public string device_id, challenge_id, installation_token, state, provider, environment;
            public bool proof_dispatched;
            public int preferences_version;
        }
#pragma warning restore CS0649

        [Serializable] sealed class Registration
        {
            public string installation_id, push_token, environment;
            public string platform = "android", provider = "fcm", os_permission = "granted";
            public string app_version = Application.version;
        }

        [Serializable] sealed class Confirmation
        {
            public string installation_id, challenge_id, proof_code;
        }

        readonly IVault vault;
        readonly string app, environment;
        readonly HttpClient http;
        readonly Func<long> now;
        State state;
        bool busy, failedStorage, disposed;
        string proof, proofDevice, proofChallenge;
        long retryAt;
        int failures;
        public event Action<string> Changed;
        public event Action<string> Received;
        public event Action OrchardOpened;
        public bool Enabled => state.enabled && !failedStorage && !disposed;
        public bool DeletionPending => state.deleting;
        public bool Rewards => state.rewards;
        public string Status { get; private set; }

        public MnsClient(string publicAppId, IVault vault, string environment = "sandbox",
                         HttpMessageHandler transport = null, Func<long> clock = null)
        {
            if (!Regex.IsMatch(publicAppId ?? "", @"\Amns_app_[0-9a-f]{24}\z") ||
                (environment != "sandbox" && environment != "production"))
                throw new ArgumentException("Expected a public MNS app ID and environment.");
            app = publicAppId;
            this.environment = environment;
            this.vault = vault;
            now = clock ?? (() => DateTimeOffset.UtcNow.ToUnixTimeSeconds());
            var json = vault.Read(app);
            state = string.IsNullOrEmpty(json) ? new State() :
                JsonUtility.FromJson<State>(json) ?? throw new InvalidOperationException("Vault unavailable");
            Status = state.deleting ? "Deletion pending" : state.enabled ? "Pending" : "Off";
            http = new HttpClient(transport ?? new HttpClientHandler { AllowAutoRedirect = false, UseCookies = false })
            {
                BaseAddress = new Uri("https://api.michitai.com/api/module/mns/v1/devices/"),
                Timeout = TimeSpan.FromSeconds(12)
            };
        }

        void Report(string value)
        {
            if (value == Status || disposed) return;
            Status = value;
            Changed?.Invoke(value);
        }

        void Save()
        {
            try { vault.Write(app, JsonUtility.ToJson(state)); }
            catch
            {
                failedStorage = true;
                Report("Secure storage failed");
                throw new InvalidOperationException("Secure storage failed");
            }
        }

        public void GrantPermission()
        {
            if (state.enabled || state.deleting || failedStorage || disposed) return;
            state = new State { enabled = true, id = Guid.NewGuid().ToString("N"), dirty = true };
            Save();
            Retry();
        }

        public void Withdraw()
        {
            if (!state.enabled) return;
            // Finish an in-flight confirmation before dropping its one-time credential.
            state.enabled = state.rewards = false;
            state.deleting = true;
            state.token = state.syncedToken = state.pendingToken = proof = null;
            Save();
            Retry();
            Report("Deletion pending");
        }

        public void SetRewards(bool value)
        {
            if (!Enabled || state.rewards == value) return;
            state.rewards = value;
            state.dirty = true;
            Save();
        }

        public void TokenChanged(string token)
        {
            if (!Enabled || string.IsNullOrWhiteSpace(token) || token.Length > 4096 || token == state.token) return;
            state.token = token;
            Save();
        }

        public void ReceiveProof(string device, string challenge, string code)
        {
            if (!Enabled || string.IsNullOrEmpty(code) || code.Length > 128) return;
            // FCM may win the race against the registration HTTP response.
            if (!string.IsNullOrEmpty(state.challenge) &&
                (device != state.device || challenge != state.challenge)) return;
            proofDevice = device;
            proofChallenge = challenge;
            proof = code;
        }

        public void Message(string category, string link, bool opened)
        {
            if (!Enabled || string.IsNullOrEmpty(state.credential) || !state.rewards || category != "rewards") return;
            if (!opened) Received?.Invoke(category);
            else if (link == "https://api.michitai.com/orchard") OrchardOpened?.Invoke();
        }

        public void Retry()
        {
            failures = 0;
            retryAt = 0;
        }

        void Fail(bool transient, int delay = 0)
        {
            if (!transient || ++failures >= 5)
            {
                retryAt = long.MaxValue;
                Report("Sync stopped");
                return;
            }
            retryAt = now() + Math.Max(delay, 1 << failures);
            Report("Retry pending");
        }

        // At most one request per pump. Desired state is coalesced, never a queue of stale tokens.
        public async Task SyncAsync(bool online)
        {
            if (busy || disposed || failedStorage || (!state.enabled && !state.deleting)) return;
            if (state.confirming)
            {
                Report("Confirmation uncertain");
                return;
            }
            if (state.deleting && string.IsNullOrEmpty(state.credential))
            {
                state = new State();
                Save();
                Report("Off");
                return;
            }
            if (retryAt == long.MaxValue) return;
            if (!online) { Report("Offline"); return; }
            if (now() < retryAt) return;
            busy = true;
            try { await Step(); }
            catch (HttpRequestException) { Fail(!state.confirming); }
            catch (OperationCanceledException) { Fail(!state.confirming); }
            catch (ArgumentException) { Fail(false); }
            finally { busy = false; }
        }

        async Task Step()
        {
            var token = state.token;
            var rewards = state.rewards;
            bool authenticated = !string.IsNullOrEmpty(state.credential);
            string route, body;
            var method = HttpMethod.Post;
            if (state.deleting)
            {
                route = "me";
                method = HttpMethod.Delete;
                body = null;
            }
            else if (authenticated && state.dirty)
            {
                route = "preferences";
                method = HttpMethod.Put;
                body = "{\"categories\":{\"rewards\":" + (rewards ? "true" : "false") + "}}";
            }
            else if (string.IsNullOrEmpty(token)) { Report("Waiting for token"); return; }
            else if (authenticated && token == state.syncedToken) { Report("Synced"); return; }
            else if (!authenticated && !string.IsNullOrEmpty(state.challenge) && now() < state.expires)
            {
                if (proof == null || proofDevice != state.device || proofChallenge != state.challenge)
                {
                    Report("Waiting for proof");
                    return;
                }
                route = "confirm";
                body = JsonUtility.ToJson(new Confirmation {
                    installation_id = state.id, challenge_id = state.challenge, proof_code = proof
                });
            }
            else
            {
                if (!authenticated && failures >= 5) { Fail(false); return; }
                state.challenge = null;
                route = "register";
                body = JsonUtility.ToJson(new Registration {
                    installation_id = state.id, push_token = token, environment = environment
                });
            }

            using var request = new HttpRequestMessage(method, route);
            request.Headers.Add(authenticated ? "X-MNS-Installation" : "X-MNS-App",
                                authenticated ? state.credential : app);
            if (body != null) request.Content = new StringContent(body, Encoding.UTF8, "application/json");
            if (route == "confirm")
            {
                // A lost one-time response cannot safely be replayed or called a deletion.
                state.confirming = true;
                Save();
            }
            using var response = await http.SendAsync(request);
            int status = (int)response.StatusCode;
            if (state.deleting && route != "me" && route != "confirm") return;
            if (status != (route == "me" ? 204 : route == "register" && !authenticated ? 202 : 200))
            {
                if (route == "confirm" && status >= 400 && status < 500 && status != 408)
                {
                    state.confirming = false;
                    if (status != 429) state.challenge = proof = null;
                    Save();
                }
                Fail(status == 408 || status == 429 || status >= 500,
                     (int)(response.Headers.RetryAfter?.Delta?.TotalSeconds ?? 0));
                return;
            }
            if (route == "me") state = new State();
            else
            {
                var result = JsonUtility.FromJson<Reply>(await response.Content.ReadAsStringAsync());
                if (result == null || string.IsNullOrEmpty(result.device_id) ||
                    ((authenticated || route == "confirm") && result.device_id != state.device))
                { Fail(false); return; }

                if (route == "preferences")
                {
                    if (result.preferences_version < 1) { Fail(false); return; }
                    state.dirty = rewards != state.rewards;
                }
                else if (route == "register" && !authenticated)
                {
                    if (!result.proof_dispatched || result.state != "pending" || string.IsNullOrEmpty(result.challenge_id))
                    { Fail(true); return; }
                    state.device = result.device_id;
                    state.challenge = result.challenge_id;
                    state.pendingToken = token;
                    state.expires = now() + 290;
                    failures++;
                    Save();
                    Report("Waiting for proof");
                    return;
                }
                else
                {
                    if (result.state != "active" || result.provider != "fcm" || result.environment != environment)
                    { Fail(false); return; }
                    if (route == "confirm")
                    {
                        if (!Regex.IsMatch(result.installation_token ?? "", @"\Amns_inst_[0-9a-f]{48}\z"))
                        { Fail(false); return; }
                        state.credential = result.installation_token;
                        state.confirming = false;
                        state.syncedToken = state.pendingToken;
                        state.challenge = state.pendingToken = proof = null;
                    }
                    else state.syncedToken = token;
                }
            }
            Save();
            Retry();
            Report(route == "me" ? "Deleted" : state.deleting ? "Deletion pending" : "Pending");
        }

        public void Dispose()
        {
            disposed = true;
            http.Dispose();
        }
    }
}
