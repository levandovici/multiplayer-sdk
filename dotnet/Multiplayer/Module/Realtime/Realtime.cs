using System;
using System.Collections.Generic;
using System.Net;
using System.Net.Http;
using System.Net.Sockets;
using System.Net.WebSockets;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>
    /// Manages realtime communication in game rooms over two channels:
    /// a reliable WebSocket (TCP) connection for control traffic plus one
    /// optional bound UDP address for high-frequency unreliable traffic
    /// (movement state, inputs). One player may hold one TCP connection
    /// and one UDP binding at the same time — see <see cref="ConnectUdpAsync"/>.
    /// Pass a <see cref="RealtimeRecovery"/> to opt into bounded scoped-credential
    /// reconnects after an unexpected established-session close.
    /// </summary>
    public class Realtime
    {
        /// <summary>Compatibility realtime WebSocket endpoint used when placement coordinates are absent.</summary>
        public const string DefaultRealtimeWebSocketUrl = "wss://realtime.michitai.com";

        private ClientWebSocket? _websocket;
        private string? _token;
        private CancellationTokenSource? _transportCancellationTokenSource;
        private volatile string _realtimeWebSocketUrl;
        private int _sessionEpoch;
        private int _recoveryEpoch;
        private CancellationTokenSource? _recoveryCancellationTokenSource;
        private volatile bool _recovering;
        private TaskCompletionSource<bool>? _connectReady;
        private int? _placementEpoch;

        // UDP companion channel state
        private UdpClient? _udpSocket;
        private CancellationTokenSource? _udpCancellationTokenSource;
        private volatile bool _udpBound;
        private string? _connectionId;
        private int _serverUdpPort;
        private int _udpSeq;

        private readonly RealtimeRecovery? _recovery;

        /// <summary>
        /// Event raised when a message is received (either transport).
        /// </summary>
        public event Action<string, object, SenderInfo>? OnReceive;

        /// <summary>
        /// Event raised when the WebSocket connection is established.
        /// During recovery this also fires for a replacement socket; use
        /// OnRecovered to distinguish a completed bounded recovery cycle.
        /// </summary>
        public event Action? OnConnected;

        /// <summary>
        /// Event raised before each bounded recovery attempt with
        /// (attempt, delayMs, previousError). The first delay is zero.
        /// </summary>
        public event Action<int, int, RealtimeRecoveryException?>? OnReconnecting;

        /// <summary>
        /// Event raised after recovery resumes credentials, opens the
        /// replacement socket and receives its realtime connected payload.
        /// Arguments are (resume response, attempt).
        /// </summary>
        public event Action<TokenResponse, int>? OnRecovered;

        /// <summary>
        /// Event raised when the bounded recovery budget ends. Arguments are
        /// (last error, attempts made).
        /// </summary>
        public event Action<RealtimeRecoveryException, int>? OnRecoveryFailed;

        /// <summary>
        /// Event raised for non-fatal realtime/recovery diagnostics.
        /// Arguments are (message, exception when available).
        /// </summary>
        public event Action<string, Exception?>? OnError;

        /// <summary>The connection id issued by the server, or null before connect.</summary>
        public string? ConnectionId => _connectionId;

        /// <summary>True while the WebSocket transport is open.</summary>
        public bool IsConnected => _websocket?.State == WebSocketState.Open;

        /// <summary>True while a UDP address is bound to this session.</summary>
        public bool IsUdpConnected => _udpBound && _udpSocket != null;

        /// <summary>True while the bounded recovery loop is active.</summary>
        public bool IsRecovering => _recovering;

        /// <summary>
        /// Migration evidence for the last completed recovery, or null before
        /// the first one. Authoritative state must be resynchronized after
        /// every recovery — in-flight traffic during the close/migration
        /// window is not replayed.
        /// </summary>
        public RealtimeRecoveryMigration? LastRecoveryMigration { get; private set; }

        /// <summary>Last measured UDP round-trip time in milliseconds (0 = unknown).</summary>
        public int LastUdpRttMs { get; private set; }

        /// <summary>
        /// Initializes a new Realtime instance.
        /// </summary>
        /// <param name="realtimeWebSocketUrl">The WebSocket server URL (default: wss://realtime.michitai.com).</param>
        /// <param name="recovery">Optional bounded scoped-credential recovery configuration.</param>
        public Realtime(string realtimeWebSocketUrl = DefaultRealtimeWebSocketUrl, RealtimeRecovery? recovery = null)
        {
            _realtimeWebSocketUrl = realtimeWebSocketUrl;
            _recovery = recovery;
        }

        /// <summary>
        /// Retrieves a realtime authentication token for WebSocket connections.
        /// </summary>
        /// <param name="client">The API client instance.</param>
        /// <param name="playerToken">The player's private authentication token.</param>
        /// <param name="operationId">Optional stable exactly-once operation id.</param>
        /// <returns>Response containing the realtime token, resume credential and relay coordinates.</returns>
        public static async Task<TokenResponse> GetTokenAsync(Client client, string playerToken, string? operationId = null)
        {
            var url = client.Url(Endpoints.RealtimeToken);
            return await client.Send<TokenResponse>(HttpMethod.Post, url, new OperationIdRequest(operationId), playerToken: playerToken);
        }

        /// <summary>
        /// Exchanges a scoped realtime resume credential for a fresh connect window.
        /// The player token uses the normal player header while the scoped secret
        /// travels only in X-Realtime-Resume-Token. The exchange is idempotent
        /// and normally returns the same connect/resume secrets with current
        /// placement-aware relay coordinates.
        /// </summary>
        public static async Task<TokenResponse> ResumeAsync(Client client, string playerToken, string resumeToken,
            CancellationToken cancellationToken = default)
        {
            var url = client.Url(Endpoints.RealtimeResume);
            return await client.Send<TokenResponse>(
                HttpMethod.Post,
                url,
                new { },
                ct: cancellationToken,
                playerToken: playerToken,
                extraHeaders: new Dictionary<string, string>
                {
                    ["X-Realtime-Resume-Token"] = resumeToken
                });
        }

        /// <summary>
        /// Builds the WebSocket URL advertised in a token/resume response.
        /// Placement-aware rooms may live on a numbered worker rather than the
        /// compatibility realtime host, so clients should use these coordinates
        /// for the initial connection as well as recovery.
        /// </summary>
        public static string? RealtimeServerUrl(RealtimeServerInfo? server,
            string? fallback = DefaultRealtimeWebSocketUrl)
        {
            if (server == null || string.IsNullOrWhiteSpace(server.host))
            {
                return fallback;
            }
            var protocol = (server.protocol ?? "wss").Trim().ToLowerInvariant();
            if (protocol != "ws" && protocol != "wss")
            {
                protocol = "wss";
            }
            var port = server.port;
            if (port <= 0 || port > 65535)
            {
                port = protocol == "wss" ? 443 : 80;
            }
            return $"{protocol}://{server.host}:{port}";
        }

        /// <summary>
        /// Connects to the realtime WebSocket server using the provided token.
        /// A manual connect is application intervention: it cancels any active
        /// recovery loop and starts a fresh session generation.
        /// </summary>
        /// <param name="realtimeToken">The realtime authentication token.</param>
        /// <returns>True if connection succeeded, false otherwise.</returns>
        public async Task<bool> ConnectAsync(string realtimeToken)
        {
            CancelRecovery();
            await DropTransportAsync();
            var session = Interlocked.Increment(ref _sessionEpoch);
            return await ConnectOnceAsync(realtimeToken, _realtimeWebSocketUrl, session);
        }

        private async Task<bool> ConnectOnceAsync(string realtimeToken, string realtimeWebSocketUrl, int session)
        {
            ClientWebSocket? socket = null;
            try
            {
                _token = realtimeToken;

                // The compatibility host may need a cheap HTTP wake-up. This is
                // deliberately skipped for worker/loopback coordinates and wake
                // failure never makes the realtime connect fail by itself.
                if (ShouldWakeCompatibilityService(realtimeWebSocketUrl))
                {
                    try
                    {
                        using var httpClient = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };
                        await httpClient.GetAsync("https://realtime.michitai.com/");
                    }
                    catch
                    {
                        // Best-effort wake only.
                    }
                }

                var uri = BuildWebSocketUri(realtimeWebSocketUrl);
                socket = new ClientWebSocket();
                socket.Options.SetRequestHeader("X-Realtime-Token", realtimeToken);

                await socket.ConnectAsync(uri, CancellationToken.None);

                if (session != Volatile.Read(ref _sessionEpoch))
                {
                    await CloseSocketQuietlyAsync(socket);
                    return false;
                }

                var transportCts = new CancellationTokenSource();
                _transportCancellationTokenSource = transportCts;
                _websocket = socket;
                _connectionId = null;
                _serverUdpPort = 0;
                _connectReady = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);

                _ = Task.Run(() => ListenForMessagesAsync(socket, session, transportCts.Token));
                _ = Task.Run(() => StartHeartbeatAsync(socket, session, transportCts.Token));

                EmitConnected();

                return true;
            }
            catch (Exception ex)
            {
                Console.WriteLine($"Connection failed: {ex.Message}");
                if (socket != null)
                {
                    await CloseSocketQuietlyAsync(socket);
                }
                return false;
            }
        }

        private static bool ShouldWakeCompatibilityService(string realtimeWebSocketUrl)
        {
            try
            {
                return new Uri(realtimeWebSocketUrl).Host.Equals("realtime.michitai.com", StringComparison.OrdinalIgnoreCase);
            }
            catch
            {
                return false;
            }
        }

        private static Uri BuildWebSocketUri(string realtimeWebSocketUrl)
        {
            var separator = realtimeWebSocketUrl.Contains('?') ? "&" : "?";
            return new Uri($"{realtimeWebSocketUrl}{separator}client=json");
        }

        /// <summary>
        /// Binds a UDP endpoint to this session. Call after ConnectAsync; the
        /// server accepts one UDP binding per connection. Datagrams are
        /// authenticated with the connection id issued on the socket.
        /// </summary>
        /// <param name="udpPort">Override port — defaults to the udp_port
        /// announced in the server's connected payload.</param>
        /// <returns>True when the server acknowledged the binding.</returns>
        public async Task<bool> ConnectUdpAsync(int? udpPort = null)
        {
            if (_websocket?.State != WebSocketState.Open || _connectionId == null) return false;
            if (_udpBound) return true;

            try
            {
                var uri = new Uri(_realtimeWebSocketUrl);
                // The WS port is a proxy port for wss:// — UDP needs the
                // service port announced by the server (3000 by default).
                int port = udpPort ?? (_serverUdpPort > 0 ? _serverUdpPort : 3000);

                _udpSocket = new UdpClient();
                _udpSocket.Connect(uri.Host, port);
                _udpCancellationTokenSource = new CancellationTokenSource();
                _ = Task.Run(ListenUdpAsync);

                // BIND is unreliable — retry once before giving up.
                var bindPacket = RealtimeUdpWire.Encode(RealtimeUdpWire.PacketType.Bind, _connectionId, "{\"v\":1}");
                for (int attempt = 0; attempt < 2 && !_udpBound; attempt++)
                {
                    await _udpSocket.SendAsync(bindPacket, bindPacket.Length);
                    var deadline = DateTime.UtcNow.AddMilliseconds(1500);
                    while (!_udpBound && DateTime.UtcNow < deadline)
                        await Task.Delay(25);
                }
                return _udpBound;
            }
            catch (Exception ex)
            {
                Console.WriteLine($"UDP connect failed: {ex.Message}");
                return false;
            }
        }

        /// <summary>
        /// Sends a message to the specified players via WebSocket.
        /// </summary>
        /// <param name="target">The target players (All, Host, Others, Specific).</param>
        /// <param name="command">The command/type of the message.</param>
        /// <param name="data">Optional data payload to send.</param>
        /// <param name="targetIds">Specific player IDs if target is Specific.</param>
        public async Task SendAsync(ERoomTargetPlayer target, string command, object? data = null, int[]? targetIds = null)
        {
            if (_websocket?.State != WebSocketState.Open) return;

            var message = new
            {
                type = "send",
                command = command,
                data = data,
                target_ids = targetIds ?? new int[0],
                target = target.ToString().ToLower()
            };

            var json = JsonSerializer.Serialize(message);
            var buffer = Encoding.UTF8.GetBytes(json);

            await _websocket.SendAsync(
                new ArraySegment<byte>(buffer),
                WebSocketMessageType.Text,
                true,
                _transportCancellationTokenSource?.Token ?? CancellationToken.None);
        }

        /// <summary>
        /// Sends over the bound UDP channel — unordered, unacknowledged,
        /// latest-wins via <c>seq</c>. Best for movement/state streams.
        /// Falls back to the WebSocket when UDP is not bound.
        /// </summary>
        public async Task SendUnreliableAsync(ERoomTargetPlayer target, string command, object? data = null, int[]? targetIds = null)
        {
            if (!_udpBound || _udpSocket == null || _connectionId == null)
            {
                await SendAsync(target, command, data, targetIds);
                return;
            }

            var json = JsonSerializer.Serialize(new
            {
                type = "send",
                command = command,
                data = data,
                seq = Interlocked.Increment(ref _udpSeq),
                target_ids = targetIds ?? new int[0],
                target = target.ToString().ToLower()
            });
            var packet = RealtimeUdpWire.Encode(RealtimeUdpWire.PacketType.Msg, _connectionId, json);
            await _udpSocket.SendAsync(packet, packet.Length);
        }

        /// <summary>
        /// Disconnects intentionally and cancels any bounded recovery loop.
        /// </summary>
        public async Task DisconnectAsync()
        {
            CancelRecovery();
            Interlocked.Increment(ref _sessionEpoch);
            await DropTransportAsync();
        }

        private void CancelRecovery()
        {
            Interlocked.Increment(ref _recoveryEpoch);
            _recovering = false;
            var recoveryCts = Interlocked.Exchange(ref _recoveryCancellationTokenSource, null);
            recoveryCts?.Cancel();
        }

        private async Task DropTransportAsync()
        {
            _connectReady?.TrySetResult(false);

            var transportCts = Interlocked.Exchange(ref _transportCancellationTokenSource, null);
            transportCts?.Cancel();
            var udpCts = Interlocked.Exchange(ref _udpCancellationTokenSource, null);
            udpCts?.Cancel();
            _udpBound = false;

            var udp = _udpSocket;
            _udpSocket = null;
            udp?.Close();

            var socket = Interlocked.Exchange(ref _websocket, null);
            _connectionId = null;
            _serverUdpPort = 0;
            if (socket != null)
            {
                await CloseSocketQuietlyAsync(socket);
            }
        }

        private static async Task CloseSocketQuietlyAsync(ClientWebSocket socket)
        {
            try
            {
                if (socket.State == WebSocketState.Open || socket.State == WebSocketState.CloseReceived)
                {
                    using var closeTimeout = new CancellationTokenSource(500);
                    await socket.CloseAsync(
                        WebSocketCloseStatus.NormalClosure,
                        "Client disconnecting",
                        closeTimeout.Token);
                }
            }
            catch
            {
                // Transport teardown is best-effort.
            }
            finally
            {
                socket.Dispose();
            }
        }

        private async Task ListenForMessagesAsync(ClientWebSocket socket, int session, CancellationToken cancellationToken)
        {
            var buffer = new byte[4096];
            Exception? listenError = null;

            while (socket.State == WebSocketState.Open && !cancellationToken.IsCancellationRequested)
            {
                WebSocketReceiveResult result;
                try
                {
                    result = await socket.ReceiveAsync(
                        new ArraySegment<byte>(buffer),
                        cancellationToken);
                }
                catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
                {
                    return;
                }
                catch (Exception ex)
                {
                    listenError = ex;
                    break;
                }

                if (result.MessageType == WebSocketMessageType.Close)
                {
                    break;
                }

                if (result.MessageType == WebSocketMessageType.Text && result.Count > 0)
                {
                    try
                    {
                        var messageStr = Encoding.UTF8.GetString(buffer, 0, result.Count);
                        var realtimeMessage = JsonSerializer.Deserialize<RealtimeMessage>(messageStr,
                            new JsonSerializerOptions { PropertyNameCaseInsensitive = true });

                        if (realtimeMessage?.type == "connected")
                        {
                            HandleConnected(realtimeMessage.data, session);
                        }
                        else if (realtimeMessage?.type == "receive" && OnReceive != null)
                        {
                            try
                            {
                                OnReceive.Invoke(realtimeMessage.command ?? string.Empty,
                                    realtimeMessage.data ?? new object(),
                                    realtimeMessage.sender);
                            }
                            catch (Exception callbackError)
                            {
                                EmitError($"Realtime receive callback failed: {callbackError.Message}", callbackError);
                            }
                        }
                    }
                    catch (JsonException)
                    {
                        // Malformed relay payloads are ignored, matching the other SDKs.
                    }
                }
            }

            // A listener for a replaced or intentionally closed generation is
            // stale evidence and must never start a competing recovery loop.
            if (cancellationToken.IsCancellationRequested ||
                session != Volatile.Read(ref _sessionEpoch) ||
                !ReferenceEquals(_websocket, socket))
            {
                return;
            }

            var established = _connectionId != null;
            var restoreUdp = _udpBound || _udpSocket != null;
            var epochBefore = _placementEpoch;
            int? closeCode = socket.CloseStatus.HasValue ? (int)socket.CloseStatus.Value : null;
            var closeReason = socket.CloseStatusDescription;

            Interlocked.Increment(ref _sessionEpoch);
            await DropTransportAsync();

            if (established && _recovery != null)
            {
                StartRecovery(closeCode, closeReason, restoreUdp, epochBefore);
            }
            else if (listenError != null)
            {
                EmitError($"Realtime connection closed: {listenError.Message}", listenError);
            }
        }

        private void HandleConnected(object? data, int? session = null)
        {
            if (session.HasValue && session.Value != Volatile.Read(ref _sessionEpoch))
            {
                return;
            }
            if (data is JsonElement el && el.ValueKind == JsonValueKind.Object)
            {
                if (el.TryGetProperty("connection_id", out var cid))
                    _connectionId = cid.GetString();
                if (el.TryGetProperty("udp_port", out var up) && up.ValueKind == JsonValueKind.Number)
                    _serverUdpPort = up.GetInt32();
                if (el.TryGetProperty("placement_epoch", out var pe) && pe.ValueKind == JsonValueKind.Number)
                    _placementEpoch = pe.GetInt32();
                else
                    _placementEpoch = null;
                _connectReady?.TrySetResult(true);
            }
        }

        private void StartRecovery(int? closeCode, string? closeReason, bool restoreUdp, int? epochBefore = null)
        {
            if (_recovery == null || _recovering)
            {
                return;
            }
            var epoch = Interlocked.Increment(ref _recoveryEpoch);
            var recoveryCts = new CancellationTokenSource();
            _recoveryCancellationTokenSource = recoveryCts;
            _recovering = true;
            _ = Task.Run(() => RecoverAsync(epoch, closeCode, closeReason, restoreUdp, epochBefore, recoveryCts.Token));
        }

        private bool RecoveryIsCurrent(int epoch)
        {
            return epoch == Volatile.Read(ref _recoveryEpoch);
        }

        private async Task<bool> RecoverAsync(int epoch, int? closeCode, string? closeReason,
            bool restoreUdp, int? epochBefore, CancellationToken cancellationToken)
        {
            var recovery = _recovery;
            if (recovery == null)
            {
                return false;
            }

            RealtimeRecoveryException? lastError = null;
            var attemptsMade = 0;
            try
            {
                for (var attempt = 1; attempt <= recovery.MaxAttempts; attempt++)
                {
                    if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                    {
                        return false;
                    }

                    var delayMs = RecoveryDelayMs(attempt, lastError, recovery);
                    EmitReconnecting(attempt, delayMs, lastError);
                    if (delayMs > 0)
                    {
                        await Task.Delay(delayMs, cancellationToken);
                    }
                    if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                    {
                        return false;
                    }
                    attemptsMade = attempt;

                    try
                    {
                        var credentials = await ResumeRecoveryAsync(recovery, attempt, closeCode, closeReason, cancellationToken);
                        if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                        {
                            return false;
                        }

                        var serverUrl = RealtimeServerUrl(credentials.realtime_server, null);
                        if (!string.IsNullOrEmpty(serverUrl))
                        {
                            _realtimeWebSocketUrl = serverUrl;
                        }

                        await DropTransportAsync();
                        var session = Interlocked.Increment(ref _sessionEpoch);
                        var connected = await ConnectOnceAsync(credentials.token, _realtimeWebSocketUrl, session);
                        if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                        {
                            return false;
                        }
                        if (!connected || !IsConnected)
                        {
                            throw new RealtimeRecoveryException("Replacement realtime connection failed");
                        }

                        var ready = await WaitConnectionReadyAsync(session, TimeSpan.FromSeconds(2), cancellationToken);
                        if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                        {
                            return false;
                        }
                        if (!ready)
                        {
                            Interlocked.Increment(ref _sessionEpoch);
                            await DropTransportAsync();
                            throw new RealtimeRecoveryException("Timed out waiting for realtime session recovery");
                        }

                        if (restoreUdp && recovery.RebindUdp)
                        {
                            try
                            {
                                var udpBound = await ConnectUdpAsync();
                                if (!udpBound)
                                {
                                    throw new RealtimeRecoveryException("UDP rebind failed");
                                }
                            }
                            catch (Exception udpError)
                            {
                                if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                                {
                                    return false;
                                }
                                EmitError($"UDP rebind failed: {udpError.Message}", udpError);
                            }
                        }

                        if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                        {
                            return false;
                        }
                        if (!IsConnected)
                        {
                            throw new RealtimeRecoveryException("Recovered realtime connection closed");
                        }
                        // An incremented ownership epoch proves the room migrated
                        // while the migration window dropped in-flight traffic.
                        // Even without migration the close itself loses in-flight
                        // messages, so applications must resync authoritative
                        // state after every recovery.
                        var epochAfter = _placementEpoch;
                        LastRecoveryMigration = new RealtimeRecoveryMigration(
                            epochBefore,
                            epochAfter,
                            epochAfter.HasValue && epochBefore.HasValue && epochAfter.Value != epochBefore.Value);
                        EmitRecovered(credentials, attempt);
                        return true;
                    }
                    catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
                    {
                        return false;
                    }
                    catch (Exception ex)
                    {
                        lastError = AsRecoveryError(ex);
                        if (lastError.Terminal)
                        {
                            break;
                        }
                    }
                }

                if (!RecoveryIsCurrent(epoch) || cancellationToken.IsCancellationRequested)
                {
                    return false;
                }
                EmitRecoveryFailed(lastError ?? new RealtimeRecoveryException("Realtime recovery failed"), attemptsMade);
                return false;
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                return false;
            }
            finally
            {
                if (RecoveryIsCurrent(epoch))
                {
                    _recovering = false;
                    _recoveryCancellationTokenSource = null;
                }
            }
        }

        private static int RecoveryDelayMs(int attempt, RealtimeRecoveryException? lastError, RealtimeRecovery recovery)
        {
            if (attempt <= 1)
            {
                return 0;
            }
            var exponential = recovery.BaseDelayMs * Math.Pow(2, attempt - 2);
            var delay = Math.Min(recovery.MaxDelayMs, (int)Math.Min(int.MaxValue, exponential));
            var retryAfter = lastError?.RetryAfter ?? 0;
            if (retryAfter > 0)
            {
                var retryAfterMs = (int)Math.Ceiling(retryAfter * 1000);
                delay = Math.Max(delay, Math.Min(recovery.MaxDelayMs, retryAfterMs));
            }
            return delay;
        }

        private async Task<TokenResponse> ResumeRecoveryAsync(RealtimeRecovery recovery, int attempt,
            int? closeCode, string? closeReason, CancellationToken cancellationToken)
        {
            var context = new RealtimeRecoveryContext(
                attempt,
                recovery.PlayerToken,
                recovery.ResumeToken,
                closeCode,
                closeReason);

            TokenResponse? response;
            try
            {
                response = await recovery.ResumeAsync(context, cancellationToken);
            }
            catch (RealtimeRecoveryException)
            {
                throw;
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception ex)
            {
                throw new RealtimeRecoveryException($"Realtime resume failed: {ex.Message}", innerException: ex);
            }

            if (response != null && response.Success && !string.IsNullOrEmpty(response.token))
            {
                recovery.Adopt(response);
                return response;
            }

            string code;
            string detail;
            int httpStatus;
            double retryAfter;
            if (response == null)
            {
                code = "invalid_resume_response";
                detail = "Realtime resume did not return a token response";
                httpStatus = 0;
                retryAfter = 0;
            }
            else
            {
                code = response.code ?? (response.Success ? "invalid_resume_response" : "unknown_resume_error");
                detail = response.Error ?? "Realtime resume did not return a connect token";
                httpStatus = response.HttpStatusCode;
                retryAfter = response.retry_after;
            }

            var terminal = code == "invalid_resume_response"
                || code is "invalid_resume_token" or "session_revoked" or "operation_conflict" or "operation_invalid"
                || httpStatus is 400 or 401 or 403 or 404 or 409;
            throw new RealtimeRecoveryException(
                $"Realtime resume failed: {detail}",
                code: code,
                httpStatus: httpStatus,
                retryAfter: retryAfter,
                terminal: terminal);
        }

        private static RealtimeRecoveryException AsRecoveryError(Exception ex)
        {
            if (ex is RealtimeRecoveryException recoveryError)
            {
                return recoveryError;
            }
            return new RealtimeRecoveryException(ex.Message, innerException: ex);
        }

        private async Task<bool> WaitConnectionReadyAsync(int session, TimeSpan timeout, CancellationToken cancellationToken)
        {
            var ready = _connectReady;
            if (ready == null)
            {
                return false;
            }
            var timeoutTask = Task.Delay(timeout, cancellationToken);
            var completed = await Task.WhenAny(ready.Task, timeoutTask);
            cancellationToken.ThrowIfCancellationRequested();
            if (completed != ready.Task || !ready.Task.Result)
            {
                return false;
            }
            return session == Volatile.Read(ref _sessionEpoch) && IsConnected && _connectionId != null;
        }

        private void EmitConnected()
        {
            try { OnConnected?.Invoke(); } catch { }
        }

        private void EmitReconnecting(int attempt, int delayMs, RealtimeRecoveryException? error)
        {
            try { OnReconnecting?.Invoke(attempt, delayMs, error); } catch { }
        }

        private void EmitRecovered(TokenResponse credentials, int attempt)
        {
            try { OnRecovered?.Invoke(credentials, attempt); } catch { }
        }

        private void EmitRecoveryFailed(RealtimeRecoveryException error, int attempts)
        {
            try { OnRecoveryFailed?.Invoke(error, attempts); } catch { }
        }

        private void EmitError(string message, Exception? error)
        {
            try { OnError?.Invoke(message, error); } catch { }
        }

        private async Task ListenUdpAsync()
        {
            while (_udpSocket != null &&
                !(_udpCancellationTokenSource?.Token.IsCancellationRequested ?? true))
            {
                UdpReceiveResult result;
                try
                {
                    result = await _udpSocket.ReceiveAsync(_udpCancellationTokenSource?.Token ?? CancellationToken.None);
                }
                catch (OperationCanceledException) { break; }
                catch (ObjectDisposedException) { break; }
                catch { continue; }

                if (!RealtimeUdpWire.TryDecode(result.Buffer, out var type, out var connId, out var json))
                    continue;
                if (connId != _connectionId) continue;

                switch (type)
                {
                    case RealtimeUdpWire.PacketType.BindAck:
                        try
                        {
                            using var doc = JsonDocument.Parse(json ?? "{}");
                            if (doc.RootElement.TryGetProperty("ok", out var ok) && ok.GetBoolean())
                                _udpBound = true;
                        }
                        catch { }
                        break;

                    case RealtimeUdpWire.PacketType.Msg:
                        try
                        {
                            var msg = JsonSerializer.Deserialize<RealtimeMessage>(json ?? "{}",
                                new JsonSerializerOptions { PropertyNameCaseInsensitive = true });
                            if (msg?.type == "receive" && OnReceive != null)
                            {
                                OnReceive.Invoke(msg.command ?? string.Empty,
                                    msg.data ?? new object(), msg.sender);
                            }
                        }
                        catch { }
                        break;

                    case RealtimeUdpWire.PacketType.Pong:
                        try
                        {
                            using var doc = JsonDocument.Parse(json ?? "{}");
                            if (doc.RootElement.TryGetProperty("t", out var t) &&
                                t.ValueKind == JsonValueKind.Number)
                            {
                                var sent = t.GetInt64();
                                var now = (int)(DateTime.UtcNow.Ticks / TimeSpan.TicksPerMillisecond);
                                LastUdpRttMs = Math.Max(0, now - (int)sent);
                            }
                        }
                        catch { }
                        break;
                }
            }
        }

        private async Task StartHeartbeatAsync(ClientWebSocket socket, int session, CancellationToken cancellationToken)
        {
            while (!cancellationToken.IsCancellationRequested &&
                   ReferenceEquals(_websocket, socket) &&
                   socket.State == WebSocketState.Open)
            {
                try
                {
                    await Task.Delay(TimeSpan.FromSeconds(20), cancellationToken);

                    if (!cancellationToken.IsCancellationRequested &&
                        ReferenceEquals(_websocket, socket) &&
                        socket.State == WebSocketState.Open)
                    {
                        await SendHeartbeatAsync(socket, cancellationToken);
                    }
                }
                catch (OperationCanceledException)
                {
                    break;
                }
                catch (Exception ex)
                {
                    Console.WriteLine($"Heartbeat error: {ex.Message}");
                }
            }
        }

        private async Task SendHeartbeatAsync(ClientWebSocket socket, CancellationToken cancellationToken)
        {
            try
            {
                var message = new
                {
                    type = "heartbeat"
                };

                var json = JsonSerializer.Serialize(message);
                var buffer = Encoding.UTF8.GetBytes(json);

                if (socket.State == WebSocketState.Open)
                {
                    await socket.SendAsync(
                        new ArraySegment<byte>(buffer),
                        WebSocketMessageType.Text,
                        true,
                        cancellationToken);
                }

                // Keep the NAT mapping warm on the UDP channel too.
                if (_udpBound && _udpSocket != null && _connectionId != null)
                {
                    var nowMs = (int)(DateTime.UtcNow.Ticks / TimeSpan.TicksPerMillisecond);
                    var ping = RealtimeUdpWire.Encode(RealtimeUdpWire.PacketType.Ping,
                        _connectionId, $"{{\"t\":{nowMs}}}");
                    await _udpSocket.SendAsync(ping, ping.Length);
                }
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                // Intentional teardown.
            }
            catch (Exception ex)
            {
                Console.WriteLine($"Send heartbeat error: {ex.Message}");
            }
        }
    }

    /// <summary>
    /// MUR1 datagram codec — [4B magic][1B type][16B connection id][JSON].
    /// Shared layout with realtime/src/protocol.js.
    /// </summary>
    internal static class RealtimeUdpWire
    {
        public const int HeaderSize = 21;

        public enum PacketType : byte
        {
            Bind = 1,
            BindAck = 2,
            Msg = 3,
            Ping = 4,
            Pong = 5
        }

        public static byte[] Encode(PacketType type, string connectionId, string? jsonBody)
        {
            byte[] id = Convert.FromHexString(connectionId.Replace("-", ""));
            byte[] body = jsonBody == null ? Array.Empty<byte>() : Encoding.UTF8.GetBytes(jsonBody);
            byte[] buf = new byte[HeaderSize + body.Length];
            buf[0] = (byte)'M'; buf[1] = (byte)'U'; buf[2] = (byte)'R'; buf[3] = (byte)'1';
            buf[4] = (byte)type;
            Buffer.BlockCopy(id, 0, buf, 5, 16);
            Buffer.BlockCopy(body, 0, buf, HeaderSize, body.Length);
            return buf;
        }

        public static bool TryDecode(byte[] datagram, out PacketType type, out string? connectionId, out string? json)
        {
            type = 0;
            connectionId = null;
            json = null;
            if (datagram == null || datagram.Length < HeaderSize) return false;
            if (datagram[0] != 'M' || datagram[1] != 'U' || datagram[2] != 'R' || datagram[3] != '1')
                return false;
            type = (PacketType)datagram[4];
            var hex = Convert.ToHexString(datagram, 5, 16).ToLowerInvariant();
            connectionId = $"{hex.Substring(0, 8)}-{hex.Substring(8, 4)}-{hex.Substring(12, 4)}-{hex.Substring(16, 4)}-{hex.Substring(20)}";
            json = datagram.Length > HeaderSize ? Encoding.UTF8.GetString(datagram, HeaderSize, datagram.Length - HeaderSize) : null;
            return true;
        }
    }
}
